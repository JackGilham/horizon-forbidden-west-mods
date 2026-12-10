#include "../WeaponTechniquesPerAmmoType/WeaponTechniquesPerAmmoType.c"
#include "../WeaponTechniquesPerAmmoType/Preferences.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

/* Exercise wheel input, preview, real file persistence and the handoff to
   the stock combat update. Only the engine-owned objects are fixtures. */
static BYTE player[0x80], actor[0x400], other_actor[0x400], wheel[0x120];
static BYTE weapon[0x100], item[0x100], inventory[0x60], slots[0x70], slot_rows[3][0x40];
static BYTE live[0x90], wieldable[0xc0], running[0x50], cached[0x30], settings[0x50];
static BYTE handle[0x20], stream[0x30], item_def[0x50];
static BYTE triple[0x50], knockdown[0x50], different_knockdown[0x50], triple_ui[0x20], kd_ui[0x20];
static BYTE ammo[3][0x60], names[3][0x20], another_advanced[0x60], same_name[0x20];
static Object weapons[] = { weapon }, options[] = { triple, knockdown };
static struct AbilityList *const list = (void *)(settings + 0x28);
static BOOL has_skill = TRUE, accept_change, busy;
static Object wanted_choice, expect_preview;
static int updates;

static void link_field(Object obj, size_t offset, void *value) { memcpy(obj + offset, &value, sizeof value); }
static Object get_player(int n) { assert(n == 0); return player; }
static bool check_fact(Object manager, Object id, Object fact)
{
    assert(manager == actor && id == actor + 8 && fact == kd_ui);
    return has_skill;
}
static Object find(Object components, Object type)
{
    if (components == actor + 0xa0 && type == game + player_weapon_controller) return wheel;
    if (components != weapon + 0xa0) return NULL;
    if (type == game + inventory_item_component) return inventory;
    if (type == game + wieldable_component) return wieldable;
    if (type == game + ammo_slots_component) return slots;
    if (type == game + ability_component) return live;
    return NULL;
}
static Object current(Object owner)
{
    assert(owner == item);
    if (!ref_at(item, 0x88)) return ref_at(cached, 0x20);
    Object pending = ref_at(live, 0x50);
    return pending ? pending : ref_at(running, 0x30);
}
static struct AbilityList *available(Object owner) { assert(owner == item); return list; }
static Object runtime_data(Object owner) { assert(owner == item); return cached; }

static void cycle(Object controller, Object controls)
{
    assert(controller == wheel && controls == NULL);
    Object displayed = wheel_selection(item, current(item), TRUE);
    assert(displayed == expect_preview);
    if (!accept_change) return;
    assert(input->list == list && wanted_choice != displayed);
    input->passed_weapon_check = TRUE; /* native changed-choice branch */
    if (ref_at(item, 0x88))
        link_field(live, 0x50, wanted_choice == ref_at(running, 0x30) ? NULL : wanted_choice);
    else
        link_field(cached, 0x20, wanted_choice);
}

static void tick(Object ability, Object message)
{
    assert(ability == live && message == player);
    ++updates;
    Object pending = ref_at(live, 0x50);
    if (pending && !busy) {
        link_field(running, 0x30, pending);
        link_field(live, 0x50, NULL);
    }
}

static void setup(void)
{
    game = VirtualAlloc(NULL, 0x8980000, MEM_RESERVE, PAGE_NOACCESS);
    assert(game && VirtualAlloc(game + 0x897a000, 4096, MEM_COMMIT, PAGE_READWRITE));
    link_field(game, 0x897a600, actor);
    find_component = find; local_player = get_player; fact_is_set = check_fact;
    supported_abilities = available; stock_selected = current; cached_ability_data = runtime_data;
    stock_input = cycle; stock_update = tick;
    link_field(player, 0x48, actor); link_field(item, 0x58, actor); link_field(wheel, 0x48, actor);
    link_field(wheel, 0xc0, weapons); *(int *)(wheel + 0xb8) = 1;
    link_field(item, 0x48, handle); link_field(handle, 0, stream); link_field(stream, 0x20, item_def);
    *(uint64_t *)(handle + 8) = UINT64_C(0x80) << 52;
    link_field(item, 0x88, weapon); link_field(inventory, 0x50, item);
    link_field(wieldable, 0xb8, actor); link_field(live, 0x48, weapon);
    link_field(live, 0x30, settings); link_field(live, 0x58, running); link_field(running, 0x30, triple);
    link_field(slots, 0x60, slot_rows); *(int *)(slots + 0x58) = 3;
    *list = (struct AbilityList){2, 2, options};
    triple_ui[8] = 0xa1; kd_ui[8] = 0xa2;
    link_field(triple, 0x20, triple_ui); link_field(knockdown, 0x20, kd_ui);
    link_field(different_knockdown, 0x20, kd_ui);
    link_field(knockdown, 0x28, kd_ui); link_field(different_knockdown, 0x28, kd_ui);
    for (int i = 0; i < 3; ++i) {
        ammo[i][8] = (BYTE)(20 + i); names[i][8] = (BYTE)(10 + i);
        link_field(ammo[i], 0x48, names[i]); link_field(slot_rows[i], 0x30, ammo[i]);
    }
    ready = 1;
}

static void expect_slot(int index, Object expected)
{
    *(int *)(wheel + 0x90) = index;
    assert(wheel_selection(item, current(item), FALSE) == expected);
}

static void edit_slot(int index, Object before, Object after, BOOL accept)
{
    *(int *)(wheel + 0x90) = index;
    accept_change = accept; expect_preview = before; wanted_choice = after;
    handle_input(wheel, NULL);
    assert(input == NULL);
}

static void first_session(void)
{
    assert(!any_preferences());
    edit_slot(2, triple, knockdown, FALSE);
    assert(!any_preferences());
    edit_slot(2, triple, knockdown, TRUE); /* Fire remains equipped. */
    assert(any_preferences() && current(item) == triple && choices.count == 3);
    expect_slot(0, triple); expect_slot(1, triple); expect_slot(2, knockdown);
    /* Accepting the physically active technique while previewing a different
       saved choice is a real edit even though the physical pointer is equal. */
    edit_slot(2, knockdown, triple, TRUE);
    expect_slot(2, triple);
    edit_slot(2, triple, knockdown, TRUE);
    expect_slot(2, knockdown);
    *(int *)(slots + 0x50) = 2;
    busy = TRUE; update_weapon(live, player);
    assert(ref_at(live, 0x50) == knockdown && ref_at(running, 0x30) == triple);
    busy = FALSE; update_weapon(live, player); assert(current(item) == knockdown);
    *(int *)(slots + 0x50) = 1; update_weapon(live, player); assert(current(item) == triple);
    /* An unapplied, stowed inventory entry has a separate native backing. */
    link_field(item, 0x88, NULL); link_field(cached, 0x20, triple);
    edit_slot(2, knockdown, triple, TRUE);
    edit_slot(2, triple, knockdown, TRUE);
    assert(current(item) == triple); expect_slot(2, knockdown);
    assert(updates == 3);
}

static void next_session(void)
{
    assert(choices.count == 3);
    /* Different bow/ammo asset/ability instance, same named ammo and
       technique. Resolve against the second bow's supported resources. */
    another_advanced[8] = 0xe1;
    memcpy(same_name + 8, names[2] + 8, 16);
    link_field(another_advanced, 0x48, same_name); link_field(slot_rows[2], 0x30, another_advanced);
    options[1] = different_knockdown;
    *(int *)(slots + 0x50) = 2;
    update_weapon(live, player); assert(current(item) == different_knockdown);
    expect_slot(0, triple); expect_slot(1, triple); expect_slot(2, different_knockdown);
    link_field(running, 0x30, triple);
    has_skill = FALSE;
    update_weapon(live, player); assert(current(item) == triple); expect_slot(2, triple);
    has_skill = TRUE; list->length = 1;
    update_weapon(live, player); assert(current(item) == triple); expect_slot(2, triple);
    list->length = 2; link_field(wieldable, 0xb8, other_actor);
    update_weapon(live, player); assert(current(item) == triple);
    link_field(wieldable, 0xb8, actor); *(int *)(slots + 0x50) = -1;
    update_weapon(live, player); assert(current(item) == triple);
    assert(updates == 5);
}

static void verify_hooks(const char *filename)
{
    HANDLE file = CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(mapping);
    BYTE *image = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    assert(image);
    game = VirtualAlloc(NULL, 0x1480000, MEM_RESERVE, PAGE_NOACCESS);
    assert(game);
    const int pages[] = {0x1227000,0x12e3000,0x12e8000,0x1472000};
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        assert(VirtualAlloc(game + pages[i], 4096, MEM_COMMIT, PAGE_READWRITE));
        memcpy(game + pages[i], image + pages[i], 4096);
    }
    game[0x1227ca9] ^= 1;
    assert(!install());
    game[0x1227ca9] ^= 1;
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        DWORD old;
        assert(VirtualProtect(game + pages[i], 4096, PAGE_EXECUTE_READ, &old));
    }
    /* Install production hooks on private copies. No game code is executed. */
    assert(install() && stock_input && stock_selected && stock_settings && stock_update);
    assert(MH_Uninitialize() == MH_OK);
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i)
        assert(!memcmp(game + pages[i], image + pages[i], 4096));
    VirtualFree(game, 0, MEM_RELEASE); UnmapViewOfFile(image);
    CloseHandle(mapping); CloseHandle(file);
}

static void persistence_edges(void)
{
    struct Selection edit = {0};
    ItemId outside_choice = {{0x19}}, found;
    edit.ammo.bytes[0] = 1; edit.technique.bytes[0] = 2;
    edit.previous_technique.bytes[0] = 3; edit.sibling_count = 1;
    edit.siblings[0].bytes[0] = 4;
    /* A different game session explicitly chose for a sibling after we
       loaded. Its explicit value wins over our proposed inherited value. */
    wchar_t key[33], value[33];
    encode(&edit.siblings[0], key); encode(&outside_choice, value);
    assert(WritePrivateProfileStringW(section, key, value, path));
    remember_selection(&edit);
    assert(preference_for(&edit.siblings[0], &found) && !memcmp(&found, &outside_choice, sizeof found));
    /* A malformed disk edit prevents saving; the in-memory choice survives
       and the next successful write includes the original changed row. */
    assert(WritePrivateProfileStringW(section, L"invalid", L"broken", path));
    edit.technique.bytes[0] = 5;
    remember_selection(&edit);
    assert(preference_for(&edit.ammo, &found) && found.bytes[0] == 5);
    assert(WritePrivateProfileStringW(section, L"invalid", NULL, path));
    edit.ammo.bytes[0] = 6;
    remember_selection(&edit);
    load_choices();
    assert(choices.count == 3);
    edit.ammo.bytes[0] = 1;
    assert(preference_for(&edit.ammo, &found) && found.bytes[0] == 5);
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    assert(MultiByteToWideChar(CP_UTF8, 0, argv[2], -1, path, ARRAYSIZE(path)));
    load_choices();
    if (!strcmp(argv[3], "invalid")) {
        assert(!choices.count && !*path);
    } else if (!strcmp(argv[3], "storage")) {
        persistence_edges();
    } else {
        verify_hooks(argv[1]);
        setup();
        if (!strcmp(argv[3], "write")) first_session();
        else { assert(!strcmp(argv[3], "reload")); next_session(); }
        VirtualFree(game, 0, MEM_RELEASE);
    }
    printf("Weapon Techniques per Ammo Type %s fixture passed.\n", argv[3]);
    return 0;
}
