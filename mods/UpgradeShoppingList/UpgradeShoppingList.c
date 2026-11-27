#include "../GameBuild.h"
#include "../Inventory.h"
#include <MinHook.h>
#include <stddef.h>
#include <stdlib.h>

enum { MAX_MATERIALS = 512, MAX_JOBS = 4096, PAGE_SIZE = 9 };
typedef struct { ItemId key; Object resource; long long needed; } Ingredient;
typedef enum { ANIMAL, MACHINE, MISC } MaterialGroup;
typedef struct { wchar_t name[120]; long long total, owned; MaterialGroup group; } DisplayRow;
typedef struct { int jobs, count; BOOL partial; DisplayRow rows[MAX_MATERIALS]; } ShoppingList;

static Object image;
static Object (*local_player)(int);
static Object (*component)(Object, Object);
static Object (*upgrade_settings)(Object);
static int (*find_slot)(const InventoryMap *, const ItemId *);
static unsigned char (*type_is_a)(Object, Object);
static int (*stock_in_stash)(Object, Object);
static int (*stock_in_pouch)(Object, const ItemId *);
static void (*display_name)(char **, Object, unsigned char);
static void (*release_name)(char **);
static void (*update_module)(Object);
static SRWLOCK list_lock = SRWLOCK_INIT;
static ShoppingList latest;
static uint64_t list_revision;
static volatile LONG visible, refreshing;
static ULONGLONG next_read;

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

static BOOL item_requirement(Object row)
{
    Object methods = row ? ref_at(row, 0) : NULL;
    if (!methods) return FALSE;
    /* The workbench accepts TransactionItemRequirement and its subclasses. */
    if (methods == image + 0x19624e8) return TRUE;
    Object (*row_type)(Object) = *(Object (**)(Object))methods;
    return row_type && type_is_a(row_type(row), image + 0x21e4280);
}

static void add_recipe(Object resource, int next, Ingredient *materials, ShoppingList *list)
{
    Object settings = upgrade_settings(resource);
    int levels = settings ? *(int *)(settings + 0x30) : 0;
    Object *definitions = settings ? *(Object **)(settings + 0x38) : NULL;
    Object recipe = next >= 0 && next < levels && levels <= 1024 && definitions && definitions[next]
        ? ref_at(definitions[next], 0x20) : NULL;
    if (!recipe) {
        list->partial = TRUE;
        return;
    }
    int count = *(int *)(recipe + 0x20);
    Object *rows = *(Object **)(recipe + 0x28);
    if (count < 0 || count > 512 || (count && !rows)) {
        list->partial = TRUE;
        return;
    }
    ++list->jobs;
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
            materials[j] = (Ingredient){.key = *key, .resource = material};
        }
        materials[j].needed += amount;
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
    for (int i = 0; i < jobs; ++i) {
        Object job = entries[i];
        if (!job || job[0xe0] != 2)
            continue;
        const BYTE *uuid = job + 0x90;
        int tier = *(int *)(job + 0xe4);
        if (tier < 0 || tier > 1024) {
            list->partial = TRUE;
            continue;
        }
        int j = 0;
        while (j < seen_count && (seen[j].tier != tier || memcmp(&seen[j].item, uuid, sizeof(ItemId))))
            ++j;
        if (j < seen_count)
            continue;
        Object resource = job_resource(manager, job);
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
        char *name = NULL;
        display_name(&name, material->resource, 1);
        if (!name || !MultiByteToWideChar(CP_UTF8, 0, name, -1, row->name, 120))
            wcscpy(row->name, L"Unnamed material");
        if (name)
            release_name(&name);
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

static void after_game_update(Object module)
{
    update_module(module);
    if (!InterlockedCompareExchange(&visible, 0, 0) || InterlockedCompareExchange(&refreshing, 1, 0))
        return;
    ULONGLONG now = GetTickCount64();
    if (now >= next_read) {
        static ShoppingList next;
        memset(&next, 0, offsetof(ShoppingList, rows));
        /* The native IsGameInLoadingState command checks this same field. */
        if (*(int *)(module + 0x4b4) || read_list(&next)) {
            AcquireSRWLockExclusive(&list_lock);
            memcpy(&latest, &next, offsetof(ShoppingList, rows) + (size_t)next.count * sizeof next.rows[0]);
            ++list_revision;
            ReleaseSRWLockExclusive(&list_lock);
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
    type_is_a = (void *)(image + 0x208a70);
    stock_in_stash = (void *)(image + 0x120d2c0);
    stock_in_pouch = (void *)(image + 0x1206a30);
    display_name = (void *)(image + 0x1209b50);
    release_name = (void *)(image + 0x107850);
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
