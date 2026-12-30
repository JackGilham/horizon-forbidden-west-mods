#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "../BetterCrafting/BetterCrafting.c"

static BYTE player[0x300], merchant[0x60], inventory[0x70], stash[0x70], component[0x60], item[0xe0];
static BYTE handle[0x10], resource[0x28], stored[0x60], second[0x60], carried[0x60];
static BYTE hud[0x58], hud_settings[0xc0], obtained, channel;
static int receipts, received, pouch_count;
static bool missing_hud;
static InventorySlot slots[2], pouch_slot;
static InventoryMap *const stash_map = (void *)(stash + 0x58), *const pouch_map = (void *)(inventory + 0x60);
static Object recipe_context;
static int free_slots, ingredients, yield_count, surplus, crafts, checks, bench_checks, transfers;
static bool stash_open, stalled, bench_denied, menu_denied, transfer_failed, owner_changed;
static float stock_time;

static Object lookup(Object components, Object type)
{
    assert(components == player + 0xa0);
    if (type == game + 0x21e41d0) return inventory;
    if (type == game + 0x21a1a80) return missing_hud ? NULL : hud;
    assert(type == game + 0x21e3620);
    return stash;
}

static int capacity(Object bag, Object resource)
{
    assert(bag == inventory && resource == item);
    return free_slots;
}

static int slot_for(const InventoryMap *map, const ItemId *key)
{
    assert(map == stash_map || map == pouch_map);
    assert(key == resource_key(item));
    for (int i = 0; i < map->capacity; ++i)
        if (map->slots[i].hash && !memcmp(&map->slots[i].key, key, sizeof *key)) return i;
    return -1;
}

static void stock_ammo(int count, int extra)
{
    *stash_map = (InventoryMap){slots, extra ? 2 : 1, 2};
    slots[0] = (InventorySlot){*resource_key(item), stored, 1, 0};
    slots[1] = (InventorySlot){*resource_key(item), second, extra ? 1u : 0u, 0};
    *(int *)(stored + 0x50) = count;
    *(int *)(second + 0x50) = extra;
}

static void take_stack(Object storage, Object stack, int quantity)
{
    assert(storage == stash && stack == slots[0].item && item[CATEGORY] == AMMO && !crafts);
    int *available = (int *)(stack + 0x50);
    assert(quantity > 0 && quantity == min(free_slots, *available));
    ++transfers;
    if (transfer_failed) return;
    *available -= quantity;
    free_slots -= quantity;
    *(int *)(carried + 0x50) += quantity;
    *pouch_map = (InventoryMap){&pouch_slot, 1, 1};
    if (!*available) {
        /* The native operation can invalidate both stack and map position. */
        *(Object *)(stack + 0x48) = NULL;
        slots[0] = slots[1];
        slots[1] = (InventorySlot){0};
        --stash_map->used;
    }
    if (owner_changed) *(Object *)(component + 0x48) = merchant;
}

static BYTE eligible(Object owner, Object resource, Object context, void *requirements)
{
    assert(owner == component && resource == item && !requirements);
    if (context == player) {
        ++checks;
        if (menu_denied) return 2;
    } else {
        assert(context == recipe_context && (context == merchant || !context));
        assert(++bench_checks == checks);
        if (bench_denied) return 3;
    }
    return ingredients ? 0 : 3;
}

static bool stash_allowed(Object storage, Object resource)
{
    assert(storage == stash && resource == item);
    return stash_open;
}

static Object recipe(Object resource)
{
    assert(resource == item);
    return item;
}

static int amount(Object settings, Object actor)
{
    assert(settings == item && actor == player);
    return yield_count;
}

static int make_batch(Object owner, Object resource, Object context)
{
    assert(owner == component && resource == item && context == recipe_context);
    assert(ingredients > 0 && free_slots > 0);
    if (checks || crafts) assert(checks == crafts + (resource[CATEGORY] == AMMO));
    assert(bench_checks == (context != player ? checks : 0));
    ++crafts;
    --ingredients;
    if (stalled) return yield_count;
    int held = min(free_slots, yield_count);
    free_slots -= held;
    if (!stash_open) return held;
    surplus += yield_count - held;
    return yield_count;
}

static float time_for(Object owner, Object resource, int consecutive)
{
    assert(owner == component && resource == item);
    return consecutive ? stock_time * 0.5f : stock_time;
}

static const char **display_name(Object stack, const char **out, BYTE style, BYTE formatted)
{
    assert((stack == carried || stack == second) && !style && formatted == 1);
    *out = "Hunter Arrows";
    return out;
}

static void append_source(const char **name, const char *bytes, int length)
{
    static char label[64];
    assert(!strcmp(*name, "Hunter Arrows") && length == (int)strlen(bytes));
    assert(snprintf(label, sizeof label, "%s%.*s", *name, length, bytes) < (int)sizeof label);
    *name = label;
}

static void notify(Object owner, Object stack, Object notification, Object group, int count, int held)
{
    assert(owner == hud && stack == carried && notification == &obtained && group == &channel);
    assert(transfers && !crafts && count > 0 && held == *(int *)(carried + 0x50));
    assert(!receipts++ && receipt_stack == carried);
    received = count;
    pouch_count = held;
    /* Only this HUD call on this stack may consume the source label. */
    const char *text;
    Object caller = game + 0xf3c06d;
    assert(!strcmp(*name_from(second, &text, 0, 1, caller), "Hunter Arrows"));
    assert(!strcmp(*name_from(stack, &text, 0, 1, caller + 1), "Hunter Arrows"));
    assert(!strcmp(*name_from(stack, &text, 0, 1, caller), "Hunter Arrows from stash"));
    assert(!strcmp(*name_from(stack, &text, 0, 1, caller), "Hunter Arrows"));
}

static void setup(BYTE category, int room, int batch, int affordable)
{
    assert(!receipt_stack);
    receipts = received = pouch_count = 0;
    missing_hud = false;
    *(Object *)hud = game + 0x1927b10;
    *(Object *)(hud + 0x48) = player;
    hud[0x50] = 0;
    *(Object *)(hud + 0x30) = hud_settings;
    *(Object *)(hud_settings + 0x70) = &obtained;
    *(Object *)(hud_settings + 0xb8) = &channel;
    recipe_context = player;
    item[CATEGORY] = category;
    item[STACKABLE] = 1;
    *(Object *)(component + 0x48) = *(Object *)(inventory + 0x48) = *(Object *)(stash + 0x48) = player;
    *(Object *)(item + 0x20) = handle;
    *(Object *)handle = resource;
    *(uint64_t *)(handle + 8) = UINT64_C(1) << 59;
    resource[0x10] = 0x71;
    *(Object *)(resource + 0x20) = item;
    *(Object *)(stored + 0x48) = *(Object *)(second + 0x48) = *(Object *)(carried + 0x48) = handle;
    *(Object *)(carried + 0x58) = player;
    *(int *)(carried + 0x50) = 0;
    *stash_map = *pouch_map = (InventoryMap){0};
    pouch_slot = (InventorySlot){*resource_key(item), carried, 1, 0};
    free_slots = room;
    yield_count = batch;
    ingredients = affordable;
    surplus = crafts = checks = bench_checks = transfers = 0;
    transfer_failed = owner_changed = false;
    stalled = bench_denied = menu_denied = false;
    stash_open = true;
}

static void test_batches(void)
{
    Object wheel = game + 0x12271c0, quick_tools = game + 0x157b194;
    setup(AMMO, 17, 8, 5);
    assert(craft_from(component, item, player, wheel) == 24);
    assert(crafts == 3 && !free_slots && surplus == 7 && ingredients == 2);
    setup(AMMO, 6, 2, 2);
    assert(craft_from(component, item, player, wheel) == 4);
    assert(free_slots == 2 && !ingredients && !surplus && checks == 3);
    setup(TOOLS, 3, 1, 8);
    assert(craft_from(component, item, player, quick_tools) == 3);
    assert(crafts == 3 && !free_slots && !surplus);
    setup(AMMO, 2, 5, 1);
    assert(craft_from(component, item, player, wheel) == 5);
    assert(surplus == 3 && crafts == 1 && checks == 1);
    setup(AMMO, 7, 5, 3);
    stash_open = false;
    assert(craft_from(component, item, player, wheel) == 5);
    assert(free_slots == 2 && ingredients == 2 && !surplus);
    setup(TOOLS, 4, 1, 5);
    stalled = true;
    assert(craft_from(component, item, player, quick_tools) == 1 && crafts == 1);
    setup(AMMO, INT_MAX, 1, 100);
    assert(craft_from(component, item, player, wheel) == 1 && crafts == 1);
    setup(AMMO, 1000, 1, 1000);
    assert(craft_from(component, item, player, wheel) == MAX_BATCHES);

    setup(AMMO, 20, 5, 4);
    assert(craft_from(component, item, player, game + 0x15941d6) == 5 && crafts == 1);
    setup(AMMO, 20, 5, 4);
    recipe_context = merchant;
    assert(craft_from(component, item, merchant, wheel) == 5 && crafts == 1);
    setup(2, 6, 1, 6); /* Food shares the quick-use controller. */
    assert(craft_from(component, item, player, quick_tools) == 1 && crafts == 1);
    ammo.fill = false;
    setup(AMMO, 20, 5, 4);
    assert(craft_from(component, item, player, wheel) == 5 && crafts == 1);
    setup(TOOLS, 4, 1, 4);
    assert(craft_from(component, item, player, quick_tools) == 4);
    tools.fill = false;
    setup(TOOLS, 4, 1, 4);
    assert(craft_from(component, item, player, quick_tools) == 1 && crafts == 1);
    ammo.fill = tools.fill = true;
}

static void test_workbench_batches(void)
{
    Object bench = game + 0x15941d5;
    ammo.fill = tools.fill = false;
    setup(AMMO, 17, 8, 5);
    recipe_context = merchant;
    assert(craft_from(component, item, merchant, bench) == 24);
    assert(crafts == 3 && !free_slots && surplus == 7 && ingredients == 2 && bench_checks == 3);
    setup(TOOLS, 4, 1, 2);
    recipe_context = merchant;
    assert(craft_from(component, item, merchant, bench) == 2);
    assert(free_slots == 2 && !ingredients && !surplus && checks == 2 && bench_checks == 1);
    setup(AMMO, 10, 5, 3);
    recipe_context = merchant;
    menu_denied = true;
    assert(craft_from(component, item, merchant, bench) == 0);
    assert(ingredients == 3 && checks == 1 && !bench_checks);
    setup(AMMO, 10, 5, 3);
    recipe_context = merchant;
    bench_denied = true;
    assert(craft_from(component, item, merchant, bench) == 0);
    assert(ingredients == 3 && checks == 1 && bench_checks == 1);
    setup(AMMO, 10, 5, 3);
    recipe_context = NULL;
    assert(craft_from(component, item, NULL, bench) == 10 && bench_checks == 2);
    setup(TOOLS, 3, 2, 2);
    recipe_context = merchant;
    stash_open = false;
    assert(craft_from(component, item, merchant, bench) == 2);
    assert(free_slots == 1 && ingredients == 1 && !surplus);
    setup(2, 4, 1, 4);
    recipe_context = merchant;
    assert(craft_from(component, item, merchant, bench) == 1 && crafts == 1);

    workbench.fill = false;
    ammo.fill = tools.fill = true;
    setup(AMMO, 10, 5, 3);
    recipe_context = merchant;
    assert(craft_from(component, item, merchant, bench) == 5 && !checks);
    setup(TOOLS, 4, 1, 4);
    recipe_context = merchant;
    assert(craft_from(component, item, merchant, bench) == 1 && !checks);
    setup(AMMO, 10, 5, 3);
    assert(craft_from(component, item, player, game + 0x12271c0) == 10);
    setup(TOOLS, 4, 1, 4);
    assert(craft_from(component, item, player, game + 0x157b194) == 4);
    workbench.fill = true;
}

static void test_stash(void)
{
    Object wheel = game + 0x12271c0, bench = game + 0x15941d5;
    setup(AMMO, 7, 5, 3);
    stock_ammo(12, 0);
    assert(craft_from(component, item, player, wheel) == 7);
    assert(!free_slots && *(int *)(stored + 0x50) == 5 && transfers == 1 && !crafts && ingredients == 3);
    assert(receipts == 1 && received == 7 && pouch_count == 7);

    setup(AMMO, 12, 5, 3);
    *(int *)(carried + 0x50) = 8;
    *pouch_map = (InventoryMap){&pouch_slot, 1, 1};
    stock_ammo(3, 0);
    assert(craft_from(component, item, player, wheel) == 13);
    assert(!free_slots && transfers == 1 && crafts == 2 && ingredients == 1 && surplus == 1);
    assert(receipts == 1 && received == 3 && pouch_count == 11);
    setup(AMMO, 12, 5, 1);
    stock_ammo(2, 3);
    recipe_context = merchant;
    assert(craft_from(component, item, merchant, bench) == 10);
    assert(free_slots == 2 && transfers == 2 && crafts == 1 && !ingredients && bench_checks == 1);
    assert(receipts == 1 && received == 5 && pouch_count == 5);
    setup(AMMO, 7, 5, 3);
    stock_ammo(5, 0);
    stash_open = false;
    assert(craft_from(component, item, player, wheel) == 5);
    assert(free_slots == 2 && !crafts && ingredients == 3);
    setup(AMMO, 7, 5, 3);
    stock_ammo(2, 0);
    recipe_context = merchant;
    bench_denied = true;
    assert(craft_from(component, item, merchant, bench) == 2);
    assert(free_slots == 5 && bench_checks == 1 && ingredients == 3);
    setup(AMMO, 7, 5, 0);
    stock_ammo(2, 0);
    recipe_context = NULL;
    assert(craft_from(component, item, NULL, bench) == 2 && !crafts && free_slots == 5);
    setup(AMMO, 7, 5, 3);
    stock_ammo(10, 0);
    slots[0].key.bytes[0] ^= 1; /* A different ammo type. */
    assert(craft_from(component, item, player, wheel) == 10 && !transfers && crafts == 2);
    setup(AMMO, 1000, 1, 1000);
    stock_ammo(2, 0);
    assert(craft_from(component, item, player, wheel) == MAX_BATCHES + 2 && crafts == MAX_BATCHES);

    setup(AMMO, 7, 5, 3);
    stock_ammo(5, 0);
    transfer_failed = true;
    assert(!craft_from(component, item, player, wheel) && transfers == 1 && !crafts);
    assert(!receipts);
    setup(AMMO, 7, 5, 3);
    stock_ammo(5, 0);
    owner_changed = true;
    assert(!craft_from(component, item, player, wheel) && transfers == 1 && !crafts);
    assert(!receipts);
    setup(AMMO, 7, 5, 3);
    stock_ammo(5, 0);
    *(Object *)(stored + 0x48) = NULL;
    assert(!craft_from(component, item, player, wheel) && !transfers && !crafts);
    setup(AMMO, 7, 5, 3);
    stock_ammo(5, 0);
    *pouch_map = (InventoryMap){&pouch_slot, 1, 1};
    *(Object *)(carried + 0x48) = NULL;
    assert(!craft_from(component, item, player, wheel) && !transfers && !crafts);
    setup(AMMO, 7, 5, 3);
    stock_ammo(5, 0);
    *(Object *)(inventory + 0x48) = NULL;
    assert(!craft_from(component, item, player, wheel) && !transfers && !crafts);
    setup(AMMO, 7, 5, 3);
    stock_ammo(5, 0);
    stash_map->capacity = 3;
    assert(!craft_from(component, item, player, wheel) && !transfers && !crafts);

    setup(TOOLS, 3, 1, 3);
    stock_ammo(3, 0);
    assert(craft_from(component, item, player, game + 0x157b194) == 3 && !transfers && crafts == 3);
    setup(AMMO, 7, 5, 3);
    stock_ammo(7, 0);
    ammo.fill = false;
    assert(craft_from(component, item, player, wheel) == 5 && !transfers);
    ammo.fill = true;
    workbench.fill = false;
    setup(AMMO, 7, 5, 3);
    stock_ammo(7, 0);
    recipe_context = merchant;
    assert(craft_from(component, item, merchant, bench) == 5 && !transfers);
    workbench.fill = true;
}

static void test_receipt_fallback(void)
{
    Object wheel = game + 0x12271c0;
    for (int i = 0; i < 8; ++i) {
        setup(AMMO, 7, 5, 1);
        stock_ammo(2, 0);
        switch (i) {
            case 0: missing_hud = true; break;
            case 1: hud[0x50] = 1; break;
            case 2: *(Object *)(hud + 0x48) = merchant; break;
            case 3: *(Object *)(hud + 0x30) = NULL; break;
            case 4: *(Object *)(hud_settings + 0x70) = NULL; break;
            case 5: *(Object *)(carried + 0x58) = merchant; break;
            case 6: *(Object *)hud = NULL; break;
            case 7: show_item = NULL; break;
        }
        assert(craft_from(component, item, player, wheel) == 7);
        assert(!receipts && transfers == 1 && crafts == 1 && !free_slots && !receipt_stack);
        show_item = notify;
    }
}

static BYTE menu_result;
static int requirements_seen;

static BYTE menu_check(Object owner, Object resource, Object context, void *requirements)
{
    assert(owner == component && resource == item && (context == player || context == merchant));
    if (requirements) ++*(int *)requirements;
    return menu_result;
}

static void test_stash_only_hold(void)
{
    setup(AMMO, 7, 5, 0);
    stock_ammo(4, 0);
    can_craft = menu_check;
    menu_result = MISSING_INGREDIENTS;
    for (size_t i = 0; i < ARRAYSIZE(wheel_sites); ++i)
        assert(!eligible_from(component, item, player, NULL, game + wheel_sites[i]));
    for (size_t i = 0; i < ARRAYSIZE(bench_sites); ++i)
        assert(!eligible_from(component, item, player, &requirements_seen, game + bench_sites[i]));
    assert(requirements_seen == ARRAYSIZE(bench_sites) && !transfers && !crafts && !receipts && free_slots == 7);
    Object start_hold = game + 0x1225f4f, select_bench = game + 0x158a6ad;
    assert(eligible_from(component, item, merchant, NULL, start_hold) == 3);
    assert(eligible_from(component, item, player, NULL, start_hold + 1) == 3);
    ammo.fill = false;
    assert(eligible_from(component, item, player, NULL, start_hold) == 3);
    assert(!eligible_from(component, item, player, NULL, select_bench));
    ammo.fill = true;
    workbench.fill = false;
    assert(eligible_from(component, item, player, NULL, select_bench) == 3);
    workbench.fill = true;
    for (BYTE reason = 0; reason <= 4; ++reason) {
        if (reason == MISSING_INGREDIENTS) continue;
        menu_result = reason;
        assert(eligible_from(component, item, player, NULL, start_hold) == reason);
    }
    menu_result = MISSING_INGREDIENTS;
    item[CATEGORY] = TOOLS;
    assert(eligible_from(component, item, player, NULL, select_bench) == 3);
    item[CATEGORY] = AMMO;
    free_slots = 0;
    assert(eligible_from(component, item, player, NULL, start_hold) == 3);
    free_slots = INT_MAX;
    assert(eligible_from(component, item, player, NULL, start_hold) == 3);
    free_slots = 7;
    assert(!eligible_from(component, item, player, NULL, start_hold));
    can_craft = eligible;
    assert(craft_from(component, item, player, game + 0x12271c0) == 4);
    assert(transfers == 1 && !crafts && free_slots == 3 && !ingredients);
    assert(receipts == 1 && received == 4 && pouch_count == 4);
    can_craft = menu_check;
    assert(eligible_from(component, item, player, NULL, start_hold) == 3);
    stock_ammo(7, 0);
    *(Object *)(stored + 0x48) = handle;
    assert(!eligible_from(component, item, player, NULL, select_bench));
    *stash_map = (InventoryMap){0}; /* Stash emptied while the button was held. */
    can_craft = eligible;
    recipe_context = merchant;
    assert(!craft_from(component, item, merchant, game + 0x15941d5) && !crafts && transfers == 1);
    assert(receipts == 1 && !receipt_stack);
}

/* Mirror the dispatcher's by-value copy, then deliver to the stock callback
   on demand. The real controller may queue two completions before HUD update. */
typedef struct {
    WheelMethod method;
    WheelPair pair;
    int amount;
} QueuedResult;
static QueuedResult queued_result;
static BYTE controller[0x180];
static char wheel_text[64];
static int success_count, success_amount;
static WheelPair success_slots;

static const char **copy_label(const char **out, const char *text)
{
    assert(strlen(text) < sizeof wheel_text);
    strcpy(wheel_text, text);
    *out = wheel_text;
    return out;
}

static const char **normal_format(const char **out, const char **pattern, Object arguments)
{
    assert(!pattern && !arguments);
    *out = "stock";
    return out;
}

static void success_message(Object owner, const WheelPair *slots, int total)
{
    assert(owner == player);
    success_slots = *slots;
    success_amount = total;
    ++success_count;
    const char *label;
    Object site = game + 0x146edd7;
    assert(!strcmp(*format_from(&label, NULL, NULL, site + 1), "stock"));
    format_from(&label, NULL, NULL, site);
    if (strcmp(label, "stock")) assert(label == wheel_text);
    assert(!strcmp(*format_from(&label, NULL, NULL, site), "stock"));
}

static void queue_result(Object source, const WheelMethod *method, const WheelPair *pair, const int *amount)
{
    assert(source == controller);
    queued_result = (QueuedResult){*method, *pair, *amount};
}

static QueuedResult wheel_result(int expected, int slot)
{
    int total = craft_from(component, item, player, game + 0x12271c0);
    assert(total == expected);
    WheelMethod method = {success_message, 0, 0};
    WheelPair slots = {slot, 2};
    queued_result = (QueuedResult){0};
    dispatch_from(controller, &method, &slots, &total, game + 0x1227232);
    assert(queued_result.method.send && total == expected && slots.first == slot && slots.second == 2);
    return queued_result;
}

static void deliver(QueuedResult event, int total, int slot, const char *expected)
{
    wheel_text[0] = 0;
    success_count = 0;
    event.method.send(player, &event.pair, event.amount);
    assert(success_count == 1 && success_amount == total);
    assert(success_slots.first == slot && success_slots.second == 2);
    assert(!strcmp(wheel_text, expected));
    assert(!display_wheel.crafted && !display_wheel.taken);
}

static void test_wheel_results(void)
{
    stock_dispatch = queue_result;
    stock_success = success_message;
    stock_format = normal_format;
    make_label = copy_label;
    wheel_labels = true;
    *(Object *)(controller + 0x48) = player;
    *(Object *)(controller + 0x168) = item;

    setup(AMMO, 36, 12, 3);
    stock_ammo(50, 0);
    QueuedResult stored_only = wheel_result(36, 6);
    assert(!crafts && ingredients == 3 && received == 36 && receipts == 1);
    setup(AMMO, 7, 5, 3);
    stock_ammo(3, 0);
    QueuedResult mixed = wheel_result(8, 4);
    assert(!free_slots && crafts == 1 && ingredients == 2 && surplus == 1 && received == 3);
    deliver(mixed, 8, 4, "+5 Crafted, +3 from stash");
    deliver(stored_only, 36, 6, "+36 from stash");

    setup(AMMO, 17, 8, 4);
    deliver(wheel_result(24, 0), 24, 0, "+24 Crafted");
    assert(crafts == 3 && ingredients == 1 && surplus == 7 && !receipts);
    setup(AMMO, 2, 5, 1);
    stash_open = false;
    deliver(wheel_result(2, 1), 2, 1, "+2 Crafted");
    assert(!surplus && crafts == 1);
    setup(AMMO, 18, 5, 1);
    stock_ammo(2, 3);
    deliver(wheel_result(10, 3), 10, 3, "+5 Crafted, +5 from stash");
    assert(free_slots == 8 && transfers == 2 && crafts == 1);
    setup(AMMO, 7, 5, 0);
    stock_ammo(3, 0);
    show_item = NULL;
    deliver(wheel_result(3, 0), 3, 0, "+3 from stash");
    assert(!receipts && !crafts && transfers == 1);
    show_item = notify;
    setup(AMMO, 7, 5, 3);
    stock_ammo(4, 0);
    transfer_failed = true;
    deliver(wheel_result(0, 3), 0, 3, "");
    assert(!receipts && !crafts);
    setup(AMMO, 7, 5, 3);
    stock_ammo(7, 0);
    deliver(wheel_result(7, 65536), 7, 65536, "");
    setup(AMMO, 7, 5, 3);
    stock_ammo(7, 0);
    wheel_labels = false;
    deliver(wheel_result(7, 2), 7, 2, "");
    assert(received == 7 && !crafts);
    wheel_labels = true;
}

static void test_fill_options(void)
{
    CraftOptions saved_ammo = ammo, saved_bench = workbench;
    for (int bench = 0; bench <= 1; ++bench) {
        for (int fill = 0; fill <= 1; ++fill) {
            for (int use = 0; use <= 1; ++use) {
                ammo = (CraftOptions){2, bench ? !fill : fill, bench ? !use : use};
                workbench = (CraftOptions){2, bench ? fill : !fill, bench ? use : !use};
                bool pull = fill && use;
                Object context = bench ? merchant : player;
                Object check = game + (bench ? bench_sites[0] : wheel_sites[0]);
                setup(AMMO, 12, 5, 0);
                stock_ammo(12, 0);
                can_craft = menu_check;
                menu_result = MISSING_INGREDIENTS;
                assert(eligible_from(component, item, context, NULL, check) == (pull ? 0 : MISSING_INGREDIENTS));
                can_craft = eligible;
                assert(!transfers && !crafts);
                setup(AMMO, 12, 5, 3);
                stock_ammo(12, 0);
                recipe_context = context;
                int total = pull ? 12 : fill ? 15 : 5;
                if (bench)
                    assert(craft_from(component, item, context, game + 0x15941d5) == total);
                else
                    deliver(wheel_result(total, 1), total, 1, pull ? "+12 from stash" : fill ? "+15 Crafted" : "");
                assert(transfers == pull && receipts == pull);
                assert(crafts == (pull ? 0 : fill ? 3 : 1) && ingredients == 3 - crafts);
                assert(surplus == (fill && !use ? 3 : 0));
                assert(*(int *)(stored + 0x50) == (pull ? 0 : 12));
            }
        }
    }
    ammo = saved_ammo;
    workbench = saved_bench;
}

static void set_hold(Object hold, const void *value)
{
    *(int *)(hold + 0x58) = *(const int *)value;
}

static void test_workbench_duration(void)
{
    static const BYTE ids[][16] = {
        {0x4e,0x63,0x92,0x81,0xf7,0xb5,0x4f,0x81,0xa8,0xd7,0xf6,0x6c,0x81,0xd8,0x31,0xa4},
        {0x59,0x83,0x2b,0xc8,0x33,0xbb,0x4c,0x24,0xb8,0x13,0x9a,0x1e,0x7d,0x51,0x6a,0xd5},
        {0x92,0x46,0x1f,0x3f,0x4a,0x77,0x4a,0x64,0x8e,0x29,0x07,0x8d,0x77,0x13,0xcf,0x1b},
        {0xb7,0x60,0x4a,0x91,0x95,0x81,0x4d,0xcd,0xb8,0x31,0x52,0x77,0x9d,0x3f,0xf7,0x7e} /* UpgradeItem */
    };
    BYTE hold[0x68] = {0}, binding[0x18] = {0};
    int *ms = (int *)(hold + 0x58);
    const int normal = 1500, zero = 0;
    CraftOptions saved = workbench;
    *(Object *)(binding + 0) = game + 0x183e998;
    *(Object *)(hold + 0x60) = binding;
    for (size_t i = 0; i < ARRAYSIZE(ids); ++i) {
        memcpy(binding + 8, ids[i], 16);
        workbench_hold(hold, &normal);
        assert(*ms == (i == 3 ? normal : 750));
        workbench_hold(hold, &normal);
        assert(*ms == (i == 3 ? normal : 750));
    }
    memcpy(binding + 8, ids[0], 16);
    workbench = (CraftOptions){3, false, false};
    workbench_hold(hold, &normal);
    assert(*ms == 500 && ammo.speed == 2 && tools.speed == 2);
    workbench_hold(hold, &zero);
    assert(*ms == 0);
    workbench.speed = 10000;
    workbench_hold(hold, &normal);
    assert(*ms == 1);
    workbench.speed = 1e-12f;
    workbench_hold(hold, &normal);
    assert(*ms == normal);
    workbench = saved;
    *(Object *)binding = NULL;
    workbench_hold(hold, &normal);
    assert(*ms == normal);
    *(Object *)(hold + 0x60) = NULL;
    workbench_hold(hold, &normal);
    assert(*ms == normal);
}

static void test_duration(void)
{
    /* Stock Shredder, rope and canister times before player modifiers. */
    const float times[] = {1.5f, 1.25f, 0.75f, 2.5f};
    item[CATEGORY] = AMMO;
    for (size_t i = 0; i < ARRAYSIZE(times); ++i) {
        stock_time = times[i];
        assert(duration(component, item, 0) == stock_time / 2);
        assert(duration(component, item, 1) == stock_time / 4);
    }
    tools.speed = 4;
    item[CATEGORY] = TOOLS;
    assert(duration(component, item, 0) == stock_time / 4);
    tools.speed = 2;
    item[CATEGORY] = 2;
    assert(duration(component, item, 0) == stock_time);
    item[CATEGORY] = AMMO;
    stock_time = -1;
    assert(duration(component, item, 0) == -1);
    stock_time = 0;
    assert(duration(component, item, 0) == 0);
}

int main(int argc, char **argv)
{
    ammo = read_options(L"Ammo");
    tools = read_options(L"Tools");
    workbench = read_workbench();
    if (argc == 6 && !strcmp(argv[1], "--options")) {
        assert(ammo.fill == !!atoi(argv[2]) && ammo.use_stash == !!atoi(argv[3]));
        assert(workbench.fill == !!atoi(argv[4]) && workbench.use_stash == !!atoi(argv[5]));
        assert(!tools.use_stash);
        puts("Passed Ammo and Workbench INI options.");
        return 0;
    }
    assert(ammo.speed == 2 && tools.speed == 2 && ammo.fill && tools.fill);
    assert(!read_options(L"Missing").fill);
    if (argc == 3) { /* Check an alternate INI beside the fixture. */
        assert(workbench.speed == atof(argv[1]) && workbench.fill == (atoi(argv[2]) != 0));
        puts("Passed independent workbench INI fixture.");
        return 0;
    }
    assert(argc == 2);
    assert(workbench.speed == 2 && workbench.fill);
    assert(pulls_ammo(ammo) && pulls_ammo(workbench) && !tools.use_stash);
    wchar_t path[MAX_PATH];
    assert(MultiByteToWideChar(CP_UTF8, 0, argv[1], -1, path, ARRAYSIZE(path)) && supported_game(path));
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE map = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE, 0, 0, NULL);
    assert(map);
    game = MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
    assert(game && matching_sites(game, true, true, true));
    /* Check that MinHook can relocate all entries without enabling hooks
       or executing game code. All gameplay calls below use fixtures. */
    assert(MH_Initialize() == MH_OK);
    assert(MH_CreateHook(game + 0x104b6e0, duration, (void **)&stock_duration) == MH_OK);
    assert(MH_CreateHook(game + 0x392e40, workbench_hold, (void **)&stock_hold) == MH_OK);
    assert(MH_CreateHook(game + 0x104b2b0, craft, (void **)&stock_craft) == MH_OK);
    assert(MH_CreateHook(game + 0x104b590, eligible_for_hold, (void **)&can_craft) == MH_OK);
    assert(prepare_receipts() && show_item && append_string && stock_item_name);
    assert(prepare_wheel() && stock_dispatch && stock_success && stock_format && make_label);
    assert(MH_Uninitialize() == MH_OK);

    *(Object *)(component + 0x48) = player;
    stock_duration = time_for;
    stock_hold = set_hold;
    stock_craft = make_batch;
    can_craft = eligible;
    find_component = lookup;
    find_slot = slot_for;
    take_ammo = take_stack;
    show_item = notify;
    stock_item_name = display_name;
    append_string = append_source;
    InitializeCriticalSection((void *)(player + 0x298));
    room_for = capacity;
    can_stash = stash_allowed;
    craft_settings = recipe;
    batch_size = amount;
    test_duration();
    test_workbench_duration();
    test_batches();
    test_workbench_batches();
    test_stash();
    test_receipt_fallback();
    test_stash_only_hold();
    test_wheel_results();
    test_fill_options();
    DeleteCriticalSection((void *)(player + 0x298));
    UnmapViewOfFile(game);
    CloseHandle(map);
    CloseHandle(file);
    puts("Passed Steam image, hook relocation, INI, timing, stash, HUD receipts, eligibility, batch, surplus, wheel counts and stash settings fixtures.");
    return 0;
}
