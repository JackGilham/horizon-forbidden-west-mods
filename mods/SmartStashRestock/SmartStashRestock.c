#include "../GameBuild.h"
#include <stdint.h>
#include <shlobj.h>
#include <MinHook.h>

#include "../Inventory.h"
typedef struct { ItemId item; int target; } Target;
typedef struct { DWORD version; unsigned count; Target entries[64]; } PotionMix;
static void (*refill)(Object menu, signed char category);
static void (*take)(Object overflow, Object item, int quantity);
static int (*carried_count)(Object inventory, const ItemId *key);
static __thread Object active_menu;
static PotionMix saved;
static wchar_t mix_path[MAX_PATH], temp_path[MAX_PATH];

static BOOL is_potion(Object resource, Object menu_resource)
{
    Object tag = ref_at(menu_resource, 0x68);
    int count = *(int *)(resource + 0xd8);
    Object *tags = *(Object **)(resource + 0xe0);
    if (!tag || !tags || count < 0 || count > 4096)
        return FALSE;
    for (int i = 0; i < count; ++i)
        if (tags[i] == tag)
            return TRUE;
    return FALSE;
}

static unsigned find_target(const PotionMix *mix, const ItemId *key)
{
    for (unsigned i = 0; i < mix->count; ++i)
        if (!memcmp(&mix->entries[i].item, key, sizeof *key))
            return i;
    return mix->count;
}

static BOOL valid_mix(const PotionMix *mix)
{
    if (mix->version != 1 || mix->count > 64)
        return FALSE;
    for (unsigned i = 0; i < mix->count; ++i)
        if (mix->entries[i].target < 1 || find_target(mix, &mix->entries[i].item) != i)
            return FALSE;
    return TRUE;
}

static BOOL capture_mix(Object inventory, Object menu_resource, PotionMix *result)
{
    const InventoryMap *map = (const InventoryMap *)(inventory + 0x60);
    if (map->used < 0 || map->capacity < map->used || map->capacity > 65536 ||
        (map->capacity && !map->slots) || !ref_at(menu_resource, 0x68))
        return FALSE;
    result->version = 1;
    int seen = 0;
    for (int i = 0; i < map->capacity; ++i) {
        const InventorySlot *slot = &map->slots[i];
        if (!slot->hash)
            continue;
        ++seen;
        if (!slot->item)
            return FALSE;
        Object res = item_resource(slot->item);
        if (!res)
            return FALSE;
        if (!is_potion(res, menu_resource))
            continue;
        const ItemId *key = resource_key(res);
        if (!key || memcmp(key, &slot->key, sizeof *key))
            return FALSE;
        if (find_target(result, key) < result->count)
            continue;
        if (result->count == 64)
            return FALSE;
        int total = carried_count(inventory, key);
        if (total < 1)
            return FALSE;
        result->entries[result->count++] = (Target){*key, total};
    }
    return seen == map->used;
}

static BOOL save_mix(const PotionMix *next)
{
    HANDLE file = CreateFileW(temp_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    DWORD written = 0;
    BOOL ok = WriteFile(file, next, sizeof *next, &written, NULL) &&
              written == sizeof *next && FlushFileBuffers(file);
    if (!CloseHandle(file) || !ok || !MoveFileExW(temp_path, mix_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return FALSE;
    saved = *next;
    return TRUE;
}

static void load_mix(void)
{
    HANDLE file = CreateFileW(mix_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return;
    PotionMix disk;
    DWORD n;
    LARGE_INTEGER size;
    if (GetFileSizeEx(file, &size) && size.QuadPart == sizeof disk &&
        ReadFile(file, &disk, sizeof disk, &n, NULL) && n == sizeof disk && valid_mix(&disk))
        saved = disk;
    CloseHandle(file);
}

static void restock_item(Object overflow, Object item, int quantity)
{
    Object menu = active_menu;
    if (menu && item && ref_at(menu, 0x120) == overflow + 0x20 && quantity == 0) {
        Object res = item_resource(item);
        Object menu_resource = ref_at(menu, 0x50);
        if (res && menu_resource && is_potion(res, menu_resource)) {
            const ItemId *key = resource_key(res);
            unsigned i = key ? find_target(&saved, key) : saved.count;
            if (i == saved.count)
                return;
            int held = carried_count(ref_at(menu, 0x140) - 0x20, key);
            if (held < 0 || held >= saved.entries[i].target)
                return;
            quantity = saved.entries[i].target - held;
        }
    }
    take(overflow, item, quantity);
}

static void restock_menu(Object menu, signed char category)
{
    if (category != -1 || !menu || !ref_at(menu, 0x140) || !ref_at(menu, 0x120) || !ref_at(menu, 0x50)) {
        refill(menu, category);
        return;
    }
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) {
        PotionMix next = {0};
        if (capture_mix(ref_at(menu, 0x140) - 0x20, ref_at(menu, 0x50), &next))
            save_mix(&next);
        return;
    }
    Object previous = active_menu;
    active_menu = saved.version ? menu : NULL;
    refill(menu, category);
    active_menu = previous;
}

static void start(void)
{
    Object game = supported_image();
    if (!game)
        return;
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, mix_path) != S_OK ||
        wcslen(mix_path) + 48 >= MAX_PATH)
        return;
    wcscat(mix_path, L"\\HFW-SmartStashRestock.mix");
    wcscpy(temp_path, mix_path);
    wcscat(temp_path, L".tmp");
    load_mix();
    Object menu = game + 0x15814f0, transfer = game + 0x120dd80;
    if (memcmp(menu, "\x48\x85\xc9\x0f\x84\xa5\x00\x00\x00\x53\x48\x83", 12) ||
        memcmp(transfer, "\x40\x53\x56\x41\x56\x48\x83\xec\x70\x45\x8b\xf0", 12)) {
        return;
    }
    carried_count = (void *)(game + 0x1206a30);
    if (MH_Initialize() != MH_OK ||
        MH_CreateHook(transfer, restock_item, (void **)&take) != MH_OK ||
        MH_CreateHook(menu, restock_menu, (void **)&refill) != MH_OK ||
        MH_EnableHook(transfer) != MH_OK || MH_EnableHook(menu) != MH_OK) {
        MH_Uninitialize();
    }
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks)
        callbacks->on_win_main = start;
}
