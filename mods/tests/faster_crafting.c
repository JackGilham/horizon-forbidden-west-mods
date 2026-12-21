#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "../FasterCrafting/FasterCrafting.c"

static BYTE player[0x100], merchant[0x60], inventory[0x60], stash[0x70], component[0x60], item[0xe0];
static Object recipe_context;
static int free_slots, ingredients, yield_count, surplus, crafts, checks, bench_checks;
static bool stash_open, stalled, bench_denied, menu_denied;
static float stock_time;

static Object lookup(Object components, Object type)
{
    assert(components == player + 0xa0);
    if (type == game + 0x21e41d0) return inventory;
    assert(type == game + 0x21e3620);
    return stash;
}

static int capacity(Object bag, Object resource)
{
    assert(bag == inventory && resource == item);
    return free_slots;
}

static BYTE eligible(Object owner, Object resource, Object context, void *requirements)
{
    assert(owner == component && resource == item && !requirements);
    if (context == player) {
        ++checks;
        if (menu_denied) return 2;
    } else {
        assert(context == merchant && recipe_context == merchant);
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
    assert(crafts == checks);
    assert(bench_checks == (context == merchant ? crafts : 0));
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

static void setup(BYTE category, int room, int batch, int affordable)
{
    recipe_context = player;
    item[CATEGORY] = category;
    free_slots = room;
    yield_count = batch;
    ingredients = affordable;
    surplus = crafts = checks = bench_checks = 0;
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
    assert(free_slots == 2 && !ingredients && !surplus && checks == 2);
    setup(TOOLS, 3, 1, 8);
    assert(craft_from(component, item, player, quick_tools) == 3);
    assert(crafts == 3 && !free_slots && !surplus);
    setup(AMMO, 2, 5, 1);
    assert(craft_from(component, item, player, wheel) == 5);
    assert(surplus == 3 && crafts == 1 && !checks);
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
    assert(crafts == 3 && !free_slots && surplus == 7 && ingredients == 2 && bench_checks == 2);
    setup(TOOLS, 4, 1, 2);
    recipe_context = merchant;
    assert(craft_from(component, item, merchant, bench) == 2);
    assert(free_slots == 2 && !ingredients && !surplus && checks == 2 && bench_checks == 1);
    setup(AMMO, 10, 5, 3);
    recipe_context = merchant;
    menu_denied = true;
    assert(craft_from(component, item, merchant, bench) == 5);
    assert(ingredients == 2 && checks == 1 && !bench_checks);
    setup(AMMO, 10, 5, 3);
    recipe_context = merchant;
    bench_denied = true;
    assert(craft_from(component, item, merchant, bench) == 5);
    assert(ingredients == 2 && checks == 1 && bench_checks == 1);
    setup(AMMO, 10, 5, 3);
    recipe_context = NULL;
    assert(craft_from(component, item, NULL, bench) == 5 && !checks);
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
    workbench = (CraftOptions){3, false};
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
    assert(ammo.speed == 2 && tools.speed == 2 && ammo.fill && tools.fill);
    assert(!read_options(L"Missing").fill);
    if (argc == 3) { /* Check an alternate INI beside the fixture. */
        assert(workbench.speed == atof(argv[1]) && workbench.fill == (atoi(argv[2]) != 0));
        puts("Passed independent workbench INI fixture.");
        return 0;
    }
    assert(argc == 2);
    assert(workbench.speed == 2 && workbench.fill);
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
    assert(MH_Uninitialize() == MH_OK);

    *(Object *)(component + 0x48) = player;
    stock_duration = time_for;
    stock_hold = set_hold;
    stock_craft = make_batch;
    can_craft = eligible;
    find_component = lookup;
    room_for = capacity;
    can_stash = stash_allowed;
    craft_settings = recipe;
    batch_size = amount;
    test_duration();
    test_workbench_duration();
    test_batches();
    test_workbench_batches();
    UnmapViewOfFile(game);
    CloseHandle(map);
    CloseHandle(file);
    puts("Passed Steam image, hook relocation, INI, field and workbench timing, batch and surplus fixtures.");
    return 0;
}
