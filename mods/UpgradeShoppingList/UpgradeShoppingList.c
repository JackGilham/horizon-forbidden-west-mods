#include "../GameBuild.h"
#include "../Inventory.h"
#include "../FloatSetting.h"
#include <MinHook.h>
#include <stdlib.h>

enum { MAX_MATERIALS = 512, MAX_JOBS = 4096, PAGE_SIZE = 9, NAME_LENGTH = 120 };
enum { TRADING_JOB = 1, UPGRADE_JOB = 2, OVERRIDE_TIER = -1 };
typedef struct { ItemId quest; Object handle; ItemId price; unsigned hash, padding; } TradeSlot;
typedef struct { TradeSlot *slots; int used, capacity; } TradeMap;
typedef struct { const TradeMap *map; int index; } TradeIterator;
_Static_assert(sizeof(TradeSlot) == 48 && sizeof(TradeMap) == 16 && sizeof(TradeIterator) == 16,
               "Steam trading job map layout");
typedef struct { ItemId key; Object resource; long long needed; int last_requirement; } Ingredient;
typedef enum { ANIMAL, MACHINE, MISC } MaterialGroup;
typedef struct { wchar_t name[NAME_LENGTH]; long long total, owned; MaterialGroup group; } DisplayRow;
typedef struct { int material; long long amount; } PinRequirement;
typedef struct { wchar_t name[NAME_LENGTH]; int first, count; } PinnedUpgrade;
typedef struct {
    int jobs, count, requirement_count, capacity;
    BOOL partial, pins_partial;
    DisplayRow rows[MAX_MATERIALS];
    PinnedUpgrade pins[MAX_JOBS];
    PinRequirement *requirements;
} ShoppingList;

static Object image;
static Object (*local_player)(int);
static Object (*component)(Object, Object);
static Object (*upgrade_settings)(Object);
static int (*find_slot)(const InventoryMap *, const ItemId *);
static TradeIterator *(*find_trade)(const TradeMap *, TradeIterator *, const ItemId *);
static unsigned char (*type_is_a)(Object, Object);
static int (*stock_in_stash)(Object, Object);
static int (*stock_in_pouch)(Object, const ItemId *);
static void (*display_name)(char **, Object, unsigned char);
static void (*release_name)(char **);
static void (*update_module)(Object);
static SRWLOCK list_lock = SRWLOCK_INIT;
/* Each thread owns its working list until it exchanges it with the published
   one under list_lock. This keeps recipe storage reusable and sorting private. */
static ShoppingList buffers[3];
static ShoppingList *collecting = &buffers[0], *published = &buffers[1], *panel_list = &buffers[2];
static uint64_t list_revision;
static volatile LONG visible, refreshing;
static ULONGLONG next_read;
static BOOL show_all_parts;

static BOOL read_show_all_parts(void)
{
    wchar_t value[16];
    return read_setting_text(L"UpgradeShoppingList.ini", L"Display", L"ShowAllParts", value, ARRAYSIZE(value))
        && !wcscmp(value, L"1");
}

static MaterialGroup material_group(Object resource)
{
    /* Stock InventoryItemTags shared by wildlife and machine drops, including Burning Shores.
       The Steam inventory reader at 0x1233194 walks Array<Ref<InventoryItemTag>> by pointer.
       ObjectUUID bytes are independent of the current language and inventory stack key. */
    static const ItemId wildlife = {{0x99,0xa6,0x58,0xcf,0x97,0x0a,0x4a,0xe3,0x98,0x40,0xd9,0x90,0xc0,0xfd,0x02,0xee}};
    static const ItemId machine = {{0xf3,0x66,0x62,0xff,0x85,0x9e,0x4c,0x48,0xba,0x08,0xe2,0xc5,0x27,0xbc,0x03,0xa3}};
    int count = *(int *)(resource + 0xd8);
    int capacity = *(int *)(resource + 0xdc);
    Object *tags = *(Object **)(resource + 0xe0);
    if (!tags || count <= 0 || count > capacity || count > 4096)
        return MISC;
    for (int i = 0; i < count; ++i) {
        if (!tags[i]) continue;
        if (!memcmp(tags[i] + 8, &wildlife, sizeof wildlife)) return ANIMAL;
        if (!memcmp(tags[i] + 8, &machine, sizeof machine)) return MACHINE;
    }
    return MISC;
}

static Object job_resource(Object manager, Object job)
{
    /* The game restores upgrade jobs through this quest-ID to resource-handle map.
       Pouches can have an active upgrade without a matching weapon/outfit inventory slot. */
    const InventoryMap *map = (const InventoryMap *)(manager + 0x50);
    const ItemId *quest_id = (const ItemId *)(job + 0x10);
    if (!map->slots || map->capacity <= 0 || map->capacity > 65536 ||
        (map->capacity & (map->capacity - 1)) || map->used < 0 || map->used > map->capacity)
        return NULL;
    int index = find_slot(map, quest_id);
    if (index < 0 || index >= map->capacity) return NULL;
    const InventorySlot *slot = &map->slots[index];
    if (!slot->hash || memcmp(&slot->key, quest_id, sizeof *quest_id)) return NULL;
    Object res = loaded_item_resource(slot->item);
    return res && !memcmp(res + 8, job + 0x90, sizeof(ItemId)) ? res : NULL;
}

static Object override_service(Object manager, Object job)
{
    /* The trading-job restore path at 0x13e4d07 looks up QuestUUID in its own
       map. The loaded handle contains the service, whose UUID is TargetUUID. */
    const TradeMap *map = (const TradeMap *)(manager + 0x70);
    const ItemId *quest = (const ItemId *)(job + 0x10);
    if (!map->slots || map->capacity <= 0 || map->capacity > 65536 ||
        (map->capacity & (map->capacity - 1)) || map->used <= 0 || map->used > map->capacity)
        return NULL;
    TradeIterator it;
    find_trade(map, &it, quest);
    if (it.map != map || it.index < 0 || it.index >= map->capacity) return NULL;
    const TradeSlot *slot = &map->slots[it.index];
    if (!slot->hash || memcmp(&slot->quest, quest, sizeof *quest)) return NULL;
    Object service = loaded_item_resource(slot->handle);
    return service && ref_at(service, 0) == image + 0x19884a8 &&
           !memcmp(service + 8, job + 0x90, sizeof(ItemId)) ? service : NULL;
}

static BOOL item_requirement(Object row)
{
    Object methods = row ? ref_at(row, 0) : NULL;
    if (!methods) return FALSE;
    /* The workbench accepts TransactionItemRequirement and its subclasses. */
    if (methods == image + 0x19624e8) return TRUE;
    Object (*row_type)(Object) = *(Object (**)(Object))methods;
    return row_type && type_is_a(row_type(row), image + 0x21e4280);
}

static BOOL copy_game_name(char *text, wchar_t name[NAME_LENGTH])
{
    BOOL found = text && *text && MultiByteToWideChar(CP_UTF8, 0, text, -1, name, NAME_LENGTH);
    if (!found && text && *text && GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
        int bytes = NAME_LENGTH - 1;
        while (bytes > 0 && ((unsigned char)text[bytes] & 0xc0) == 0x80) --bytes;
        int length = MultiByteToWideChar(CP_UTF8, 0, text, bytes, name, NAME_LENGTH - 1);
        name[length] = L'\0';
        found = length > 0;
    }
    if (text) release_name(&text);
    return found;
}

static BOOL read_name(Object resource, wchar_t name[NAME_LENGTH])
{
    if (!resource || !ref_at(resource, 0x48)) return FALSE;
    char *text = NULL;
    display_name(&text, resource, 1);
    return copy_game_name(text, name);
}

static BOOL read_override_name(Object service, wchar_t name[NAME_LENGTH])
{
    /* MerchantServiceTradingDefinition uses UIDescriptionResource.LocalizedName. */
    Object description = ref_at(service, 0x58);
    Object label = description ? ref_at(description, 0x20) : NULL;
    Object methods = label ? ref_at(label, 0) : NULL;
    char **(*localized)(Object, char **) = methods ? (void *)ref_at(methods, 0x20) : NULL;
    if (!localized) return FALSE;
    char *text = NULL;
    localized(label, &text);
    return copy_game_name(text, name);
}

static BOOL reserve_requirements(ShoppingList *list, int count)
{
    int wanted = list->requirement_count + count;
    if (wanted <= list->capacity) return TRUE;
    /* At most MAX_JOBS recipes, each with at most MAX_MATERIALS rows. */
    int capacity = min(MAX_JOBS * MAX_MATERIALS, max(wanted, max(32, list->capacity * 2)));
    PinRequirement *entries = realloc(list->requirements, (size_t)capacity * sizeof *entries);
    if (!entries) return FALSE;
    list->requirements = entries;
    list->capacity = capacity;
    return TRUE;
}

static Object upgrade_recipe(Object resource, int next)
{
    Object settings = upgrade_settings(resource);
    int levels = settings ? *(int *)(settings + 0x30) : 0;
    Object *definitions = settings ? *(Object **)(settings + 0x38) : NULL;
    return next >= 0 && next < levels && levels <= 1024 && definitions && definitions[next]
        ? ref_at(definitions[next], 0x20) : NULL;
}

static void add_recipe(Object resource, int tier, Ingredient *materials, ShoppingList *list)
{
    BOOL override = tier == OVERRIDE_TIER;
    Object recipe = override ? ref_at(resource, 0x50) : upgrade_recipe(resource, tier);
    if (!recipe) {
        list->partial = TRUE;
        return;
    }
    int count = *(int *)(recipe + 0x20);
    Object *rows = *(Object **)(recipe + 0x28);
    if (count < 0 || count > MAX_MATERIALS || (count && !rows)) {
        list->partial = TRUE;
        return;
    }
    PinnedUpgrade *pin = &list->pins[list->jobs++];
    pin->first = list->requirement_count;
    pin->count = 0;
    BOOL named = override ? read_override_name(resource, pin->name) : read_name(resource, pin->name);
    if (!named)
        swprintf(pin->name, ARRAYSIZE(pin->name), L"%ls %d", override ? L"Machine override" : L"Upgrade", list->jobs);
    BOOL record_pin = reserve_requirements(list, count);
    if (!record_pin) list->pins_partial = TRUE;
    for (int i = 0; i < count; ++i) {
        Object row = rows[i];
        if (!item_requirement(row)) {
            list->partial = TRUE;
            continue;
        }
        Object material = ref_at(row, 0x30);
        const ItemId *key = material ? resource_key(material) : NULL;
        int amount = *(int *)(row + 0x20);
        if (!key || amount < 0) {
            list->partial = TRUE;
            continue;
        }
        int j = 0;
        while (j < list->count && memcmp(&materials[j].key, key, sizeof *key))
            ++j;
        if (j == MAX_MATERIALS) {
            list->partial = TRUE;
            continue;
        }
        if (j == list->count) {
            ++list->count;
            materials[j] = (Ingredient){.key = *key, .resource = material, .last_requirement = -1};
        }
        Ingredient *ingredient = &materials[j];
        ingredient->needed += amount;
        if (record_pin) {
            if (ingredient->last_requirement < pin->first) {
                ingredient->last_requirement = list->requirement_count++;
                list->requirements[ingredient->last_requirement] = (PinRequirement){.material = j};
                ++pin->count;
            }
            list->requirements[ingredient->last_requirement].amount += amount;
        }
    }
}

static void read_recipes(ShoppingList *list, Object actor, Object manager)
{
    Object carried = component(actor + 0xa0, image + 0x21e41d0);
    Object stash = component(actor + 0xa0, image + 0x21e3620);
    if (!carried || !stash)
        return;
    int jobs = *(int *)(manager + 0x30);
    Object *entries = *(Object **)(manager + 0x38);
    if (jobs < 0 || jobs > MAX_JOBS || (jobs && !entries)) {
        list->partial = TRUE;
        return;
    }
    /* after_game_update serializes collection. Initialize each used slot on insertion. */
    static Ingredient materials[MAX_MATERIALS];
    static struct { ItemId item; int tier; } seen[MAX_JOBS];
    int seen_count = 0;
    /* The game selects the override job text by comparing the saved additional
       category with QuestGenerationSettings.OverrideQuestCategory (0x13e7071). */
    Object generation = ref_at(manager, 0x18);
    Object override_category = generation ? ref_at(generation, 0x80) : NULL;
    for (int i = 0; i < jobs; ++i) {
        Object job = entries[i];
        if (!job) continue;
        BOOL override = job[0xe0] == TRADING_JOB && override_category &&
                        !memcmp(job + 0xd0, override_category + 8, sizeof(ItemId));
        if (job[0xe0] != UPGRADE_JOB && !override)
            continue;
        const BYTE *uuid = job + 0x90;
        int tier = override ? OVERRIDE_TIER : *(int *)(job + 0xe4);
        if (!override && (tier < 0 || tier > 1024)) {
            list->partial = TRUE;
            continue;
        }
        int j = 0;
        while (j < seen_count && (seen[j].tier != tier || memcmp(&seen[j].item, uuid, sizeof(ItemId))))
            ++j;
        if (j < seen_count)
            continue;
        Object resource = override ? override_service(manager, job) : job_resource(manager, job);
        if (!resource) {
            list->partial = TRUE;
            continue;
        }
        memcpy(&seen[seen_count].item, uuid, sizeof(ItemId));
        seen[seen_count++].tier = tier;
        add_recipe(resource, tier, materials, list);
    }
    for (int i = 0; i < list->count; ++i) {
        DisplayRow *row = &list->rows[i];
        const Ingredient *material = &materials[i];
        row->group = material_group(material->resource);
        row->total = material->needed;
        row->owned = (long long)stock_in_pouch(carried, &material->key) + stock_in_stash(stash, material->resource);
        if (!read_name(material->resource, row->name))
            wcscpy(row->name, L"Unnamed material");
    }
}

static BOOL read_list(ShoppingList *list)
{
    Object player = local_player(0);
    Object actor = player ? ref_at(player, 0x48) : NULL;
    Object quests = ref_at(image, 0x8983278);
    Object manager = quests ? ref_at(quests, 0x48) : NULL;
    if (!actor || !manager)
        return TRUE;
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(actor + 0x298);
    if (!TryEnterCriticalSection(lock))
        return FALSE;
    read_recipes(list, actor, manager);
    LeaveCriticalSection(lock);
    return TRUE;
}

static void reset_list(ShoppingList *list)
{
    list->jobs = list->count = list->requirement_count = 0;
    list->partial = list->pins_partial = FALSE;
}

static void exchange_published(ShoppingList **working)
{
    ShoppingList *previous = published;
    published = *working;
    *working = previous;
}

static void publish_collected(void)
{
    AcquireSRWLockExclusive(&list_lock);
    exchange_published(&collecting);
    ++list_revision;
    ReleaseSRWLockExclusive(&list_lock);
}

static void after_game_update(Object module)
{
    update_module(module);
    if (!InterlockedCompareExchange(&visible, 0, 0) || InterlockedCompareExchange(&refreshing, 1, 0))
        return;
    ULONGLONG now = GetTickCount64();
    if (now >= next_read) {
        reset_list(collecting);
        /* The native IsGameInLoadingState command checks this same field. */
        if (*(int *)(module + 0x4b4) || read_list(collecting)) {
            publish_collected();
            next_read = now + 400;
        }
    }
    InterlockedExchange(&refreshing, 0);
}

#include "Overlay.h"

static void start(void)
{
    image = supported_image();
    if (!image)
        return;
    Object update = image + 0xd64aa0;
    if (ref_at(image, 0x18fb8b0 + 6 * sizeof(void *)) != update ||
        memcmp(update, "\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18\x48\x89\x74\x24\x20", 15))
        return;
    local_player = (void *)(image + 0x9164b0);
    component = (void *)(image + 0x8fa230);
    upgrade_settings = (void *)(image + 0xe8b0a0);
    find_slot = (void *)(image + 0x348c40);
    find_trade = (void *)(image + 0xea7fc0);
    type_is_a = (void *)(image + 0x208a70);
    stock_in_stash = (void *)(image + 0x120d2c0);
    stock_in_pouch = (void *)(image + 0x1206a30);
    display_name = (void *)(image + 0x1209b50);
    release_name = (void *)(image + 0x107850);
    show_all_parts = read_show_all_parts();
    if (MH_Initialize() != MH_OK ||
        MH_CreateHook(update, after_game_update, (void **)&update_module) != MH_OK ||
        MH_EnableHook(update) != MH_OK) {
        MH_Uninitialize();
        return;
    }
    HANDLE worker = CreateThread(NULL, 0, overlay_thread, NULL, 0, NULL);
    if (!worker) {
        MH_Uninitialize();
        return;
    }
    CloseHandle(worker);
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks)
        callbacks->on_win_main = start;
}
