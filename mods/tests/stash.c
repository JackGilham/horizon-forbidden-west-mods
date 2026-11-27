#undef NDEBUG
#include <assert.h>
#include "../GameBuild.h"

static SHORT shift_state;
static SHORT test_key_state(int key) { assert(key == VK_SHIFT); return shift_state; }
#define GetAsyncKeyState test_key_state
#include "../SmartStashRestock/SmartStashRestock.c"
#undef GetAsyncKeyState

static BYTE menu[512], menu_settings[256], pouch[256], stash[256], potion[256], food[256];
static BYTE item[128], other_item[128], handle[32], other_handle[32], entry[64], other_entry[64];
static BYTE entityref[16], entity[48], tag[16];
static Object tags[] = {tag};
static InventorySlot slots[2];
static int held, stock, room, manual;
static unsigned refills;
static void refill_action(Object target, signed char category)
{
    assert(target == menu);
    ++refills;
    if (category == -1)
        restock_item(stash, item, 0);
}

static void test_remember_and_reload(void)
{
    wchar_t dir[MAX_PATH];
    assert(GetTempPathW(MAX_PATH, dir) && GetTempFileNameW(dir, L"hfs", 0, mix_path));
    assert(wcslen(mix_path) + 4 < MAX_PATH);
    wcscpy(temp_path, mix_path);
    wcscat(temp_path, L".tmp");
    refill = refill_action;
    shift_state = (SHORT)0x8000;
    held = 4; stock = 9; room = 3;
    restock_menu(menu, -1);
    assert(refills == 0 && held == 4 && stock == 9);
    assert(saved.version == 1 && saved.count == 1 && saved.entries[0].target == 4);
    PotionMix recorded = saved;
    memset(&saved, 0, sizeof saved);
    load_mix();
    assert(!memcmp(&recorded, &saved, sizeof saved));

    held = 2;
    restock_menu(menu, 0); /* Shift + category restock uses the game's command. */
    assert(refills == 1 && saved.entries[0].target == 4);
    shift_state = 0;
    restock_menu(menu, -1);
    assert(refills == 2 && held == 4 && stock == 7);

    shift_state = (SHORT)0x8000;
    slots[0].item = NULL; /* Failed capture must preserve the saved mix. */
    restock_menu(menu, -1);
    slots[0].item = item;
    assert(refills == 2 && !memcmp(&recorded, &saved, sizeof saved));
    *(InventoryMap *)(pouch + 0x60) = (InventoryMap){0};
    restock_menu(menu, -1); /* An intentionally empty potion mix survives restart. */
    saved = recorded;
    load_mix();
    assert(saved.version == 1 && saved.count == 0 && refills == 2);
    assert(DeleteFileW(mix_path));
}
static void point(Object obj, size_t offset, void *value) { memcpy(obj + offset, &value, sizeof value); }
static int total(Object inv, const ItemId *key)
{
    assert(inv == pouch && !memcmp(key, entity + 0x10, 16));
    return held;
}
static void move(Object overflow, Object stack, int quantity)
{
    assert(overflow == stash);
    if (stack == other_item) { ++manual; return; }
    assert(stack == item);
    int take_count = quantity > 0 && quantity < stock ? quantity : stock;
    if (take_count > room) take_count = room;
    held += take_count;
    room -= take_count;
    stock -= take_count;
}
int main(void)
{
    point(menu, 0x50, menu_settings); point(menu, 0x120, stash + 0x20); point(menu, 0x140, pouch + 0x20);
    point(menu_settings, 0x68, tag); point(item, 0x48, handle); point(handle, 0, entry);
    *(uint64_t *)(handle + 8) = UINT64_C(0x80) << 52; point(entry, 0x20, potion);
    point(other_item, 0x48, other_handle); point(other_handle, 0, other_entry);
    *(uint64_t *)(other_handle + 8) = UINT64_C(0x80) << 52; point(other_entry, 0x20, food);
    point(potion, 0x20, entityref); point(entityref, 0, entity); entity[0x10] = 42;
    *(int *)(potion + 0xd8) = 1; point(potion, 0xe0, tags);
    slots[0].key.bytes[0] = 42; slots[0].hash = 1; slots[0].item = item;
    slots[1].hash = 2; slots[1].item = other_item;
    *(InventoryMap *)(pouch + 0x60) = (InventoryMap){slots, 2, 2};
    held = 7; carried_count = total; take = move;
    assert(capture_mix(pouch, menu_settings, &saved) && valid_mix(&saved));
    assert(saved.count == 1 && saved.entries[0].target == 7);
    active_menu = menu; held = 3; stock = 9; room = 8; restock_item(stash, item, 0);
    assert(held == 7 && stock == 5); restock_item(stash, item, 0); assert(stock == 5);
    held = 0; stock = 2; room = 9; restock_item(stash, item, 0); assert(held == 2 && !stock);
    held = 2; stock = 9; room = 1; restock_item(stash, item, 0); assert(held == 3 && stock == 8);
    restock_item(stash, other_item, 0); assert(manual == 1);
    saved.count = 0; restock_item(stash, item, 0); assert(held == 3);
    active_menu = NULL; room = 9; restock_item(stash, item, 2); assert(held == 5 && stock == 6);
    test_remember_and_reload();
    return 0;
}
