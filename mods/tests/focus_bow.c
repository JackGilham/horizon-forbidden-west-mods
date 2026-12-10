#include "../ExtendedFocus/BowPing.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

static BYTE actor[0x400], player[0x50], bullet[0x60], focus[0x200], weapon[0x400];
static BYTE mode[0x600], component[0x58], definition[0xc0], tag[0x20], type_table[8];
static BYTE item[0x50], handle[0x10], entry[0x28], item_definition[0xe8];
static BYTE mode_table[0x90], holder[0x20], operation_settings[0x80];
static BYTE wield[0x50];
static BYTE charge[0x70], charge_settings[0x40], parts[0x20];
static Obj tags[] = {tag};
static bool aiming = true, keyboard, meter, veto, operating, tool_override;
static bool new_press = true;
static int pulses, fallbacks;
static void put(Obj p, size_t n, void *v) { memcpy(p+n, &v, sizeof v); }
static Obj weapon_type(Obj w) { assert(w == weapon); return image + 0x21f0d90; }
static Obj equipped(Obj a) { assert(a == actor); return weapon; }
static Obj player_at(int index) { assert(!index); return player; }
static bool input_device(void *unused, int i) { assert(!unused && !i); return keyboard; }
static bool pressed(Obj input, Obj action) { assert(input == player && action == bullet); return new_press; }
static bool click(void) { return concentration_click(bullet, player, bullet); }
static bool aim(Obj h) { assert(h == actor); return aiming; }
static bool concentration(Obj b) { assert(b == bullet); return meter; }
static Obj component_at(Obj owner, Obj type)
{
    if (owner == weapon + 0xa0 && type == image + 0x21e3570) return component;
    assert(owner == actor + 0xa0 && type == image + 0x21bc370);
    return focus;
}
static void stock_operation(Obj w, Obj msg)
{
    assert(w == weapon);
    ++fallbacks;
    if (operating) msg[8] = msg[0x14] = 1;
}
static void message(Obj listeners, Obj lock, Obj msg, int flags)
{
    assert(!flags);
    if (ptr(msg, 0) == image + 0x1918f40) {
        assert(ptr(msg, 0x10) == weapon);
        assert(listeners == actor + 0x2c0 || listeners == weapon + 0x2c0);
        if (tool_override && listeners == weapon + 0x2c0) msg[8] = msg[0x18] = 1;
        return;
    }
    if (listeners == weapon + 0x2c0) {
        assert(lock == weapon + 0x298);
        query_operation(weapon, msg);
        return;
    }
    assert(listeners == actor + 0x2c0 && lock == actor + 0x298);
    assert(ptr(msg, 0) == image + 0x193ec98 && msg[0x18] == 1);
    msg[0x10] = 1;
    BYTE op[32] = {0};
    *(int *)(op + 0x10) = 1;
    focus_weapon_query(weapon, op, msg, actor);
    msg[0x11] = veto || op[0x14] || focus_aim_gate(actor, msg, actor);
}
static void fire(Obj f) { assert(f == focus); ++pulses; *(float *)(f + 0x1b0) = 1; }
static void enter(Obj f, BYTE state) { assert(state == 1); f[0x164] = state; fire(f); }

/* Use private copies of the installed game's sites to verify instruction
   boundaries and MinHook relocation. The stock WeaponCharge predicate runs
   against fixture objects; no game process or save is used. */
static void load_sites(const char *path)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(mapping);
    Obj stock = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    assert(stock);
    image = VirtualAlloc(NULL, 0x2300000, MEM_RESERVE, PAGE_NOACCESS);
    const unsigned code[] = {0xee1000, 0x1071000, 0x128b000, 0x12ab000, 0x1309000};
    const unsigned pages[] = {0xee1000, 0x1071000, 0x128b000, 0x12ab000, 0x1309000, 0x197a000, 0x1976000};
    for (size_t i = 0; i < ARRAYSIZE(pages); ++i) {
        Obj page = image + pages[i];
        assert(VirtualAlloc(page, 4096, MEM_COMMIT, PAGE_READWRITE));
        memcpy(page, stock + pages[i], 4096);
    }
    /* The executable's on-disk vtable stores the preferred image base. */
    IMAGE_DOS_HEADER *dos = (void *)stock;
    IMAGE_NT_HEADERS64 *pe = (void *)(stock + dos->e_lfanew);
    assert((UINT_PTR)ptr(stock, 0x197ac88 + 0x80) == pe->OptionalHeader.ImageBase + 0x1309de0 ||
           ptr(stock, 0x197ac88 + 0x80) == stock + 0x1309de0);
    put(image, 0x197ac88 + 0x80, image + 0x1309de0);
    assert((UINT_PTR)ptr(stock, 0x1976300 + 0xa8) == pe->OptionalHeader.ImageBase + 0x12ab1b0 ||
           ptr(stock, 0x1976300 + 0xa8) == stock + 0x12ab1b0);
    put(image, 0x1976300 + 0xa8, image + 0x12ab1b0);
    image[0xee17d1] ^= 1;
    install_bow_ping(image);
    assert(!weapon_operating);
    image[0xee17d1] ^= 1;
    for (size_t i = 0; i < ARRAYSIZE(code); ++i) {
        DWORD old;
        assert(VirtualProtect(image + code[i], 4096, PAGE_EXECUTE_READ, &old));
    }
    install_bow_ping(image);
    assert(weapon_operating && MH_Uninitialize() == MH_OK);
    for (size_t i = 0; i < ARRAYSIZE(code); ++i)
        assert(!memcmp(image + code[i], stock + code[i], 4096));
    UnmapViewOfFile(stock);
    CloseHandle(mapping);
    CloseHandle(file);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    load_sites(argv[1]);
    local_player = player_at;
    using_keyboard = input_device;
    just_pressed = pressed;
    active_item = equipped;
    find_component = component_at;
    stock_aim = aim;
    can_concentrate = concentration;
    weapon_operating = stock_operation;
    dispatch = message;
    set_focus_state = enter;
    repeat_pulse = fire;
    put(weapon, 0, type_table);
    put(type_table, 0, weapon_type);
    /* The failed in-game case had a null component template and an equipped
       inventory item with a resolved streaming handle. */
    put(component, 0x50, item);
    put(item, 0x48, handle);
    put(handle, 0, entry);
    *(uint64_t *)(handle + 8) = UINT64_C(1) << 59;
    put(entry, 0x20, item_definition);
    put(item_definition, 0xe0, tags);
    *(int *)(item_definition + 0xd8) = *(int *)(item_definition + 0xdc) = 1;
    const BYTE family[][16] = {
        {0x43,7,0x17,0xe0,0x58,0xa8,0x45,0x6c,0xb3,0x0b,0x6e,0xc0,0x6f,0xd7,0x4b,0x4f},
        {0x28,0x5e,0xb5,0x84,0x43,0x14,0x4e,0xed,0xbe,0x4f,0x96,0x77,0x6c,0x7b,0xb0,0x10},
        {0x5d,0x14,0x51,0x6f,0x6c,0x3c,0x46,0xeb,0x8f,0xbf,0x34,0x98,0x1a,0x15,0xd7,0xe1}
    };
    put(bullet, 0x48, actor);
    put(actor, 0x1f0, wield);
    put(wield, 0x38, weapon);
    put(player, 0x48, actor);
    put(weapon, 0x330, mode);
    put(weapon, 0x338, mode);
    put(mode, 0, mode_table);
    put(mode_table, 0x80, image + 0x1309de0);
    put(mode, 0x48, weapon);
    put(mode, 0x60, actor + 0x20);
    put(mode, 0x100, holder);
    put(holder, 0x10, operation_settings);
    weapon[0x34d] = 1;
    for (size_t i = 0; i < ARRAYSIZE(family); ++i) {
        memcpy(tag + 8, family[i], 16);
        assert(supports_aimed_ping(weapon));
    }
    put(component, 0x30, definition);
    put(definition, 0xa8, tags);
    *(int *)(definition + 0xa0) = *(int *)(definition + 0xa4) = 1;
    *(uint64_t *)(handle + 8) = 0;
    assert(!supports_aimed_ping(weapon)); /* unresolved item, even with a bow template */
    put(component, 0x50, NULL);
    assert(supports_aimed_ping(weapon)); /* template-only weapon */
    put(component, 0x30, NULL);
    assert(!supports_aimed_ping(weapon));
    put(component, 0x50, item);
    *(uint64_t *)(handle + 8) = UINT64_C(1) << 59;
    BYTE permission[32] = {0};
    assert(focus_aim_gate(actor, permission, actor)); /* full Focus */
    aiming = false;
    assert(focus_aim_gate(actor, permission, actor)); /* bow still aimed during release */
    aiming = true;
    permission[0x18] = 1;
    assert(!focus_aim_gate(actor, permission, actor));
    assert(focus_aim_gate(actor, permission, bullet)); /* different actor */
    tag[8] ^= 1;
    assert(focus_aim_gate(actor, permission, actor) && !click() && !pulses);
    tag[8] ^= 1;
    operating = true;
    mode[0x371] = 1;
    mode[0x370] = 2; /* charge */
    put(mode, 0x2a0, parts);
    *(int *)(mode + 0x298) = *(int *)(mode + 0x29c) = 1;
    put(parts, 0, charge + 0x20);
    put(charge, 0, image + 0x1976300);
    put(charge, 0x30, charge_settings);
    *(int *)(charge + 0x58) = 1; /* drawing */
    assert(!click() && pulses == 1); /* empty Concentration meter */
    meter = true;
    assert(click() && pulses == 1); /* Focus cooldown */
    *(float *)(focus + 0x1b0) = 0;
    new_press = false;
    assert(click() && pulses == 1); /* never repeat on a held click */
    new_press = true;
    *(int *)(charge + 0x58) = 5;
    assert(click() && pulses == 1); /* shot already underway */
    *(int *)(charge + 0x58) = 3; /* fully drawn */
    /* Keyboard Focus delivers this permission query directly, without going
       through Concentration. A loaded inventory bow must pass both gates. */
    BYTE keyboard_pulse[32] = {0};
    put(keyboard_pulse, 0, image + 0x193ec98);
    keyboard_pulse[0x18] = 1;
    message(actor + 0x2c0, actor + 0x298, keyboard_pulse, 0);
    assert(keyboard_pulse[0x10] && !keyboard_pulse[0x11]);
    veto = true;
    assert(click() && pulses == 1);
    veto = false;
    mode[0x370] |= 4;
    assert(click() && pulses == 1); /* another operation */
    mode[0x370] = 2;
    mode[0x4e0] = 1;
    assert(click() && pulses == 1); /* stock native tail veto */
    mode[0x4e0] = 0;
    put(weapon, 0x338, NULL);
    assert(click() && pulses == 1); /* switching modes */
    put(weapon, 0x338, mode);
    mode[0x371] = mode[0x370] = 0;
    mode[0x361] = 1;
    *(int *)(operation_settings + 0x6c) = 2; /* arrow held across ticks */
    tool_override = true;
    assert(click() && pulses == 1 && fallbacks == 1);
    tool_override = false;
    keyboard = true;
    assert(click() && pulses == 1);
    keyboard = false;
    focus[0x164] = 4;
    assert(click() && pulses == 1);
    focus[0x164] = 1;
    assert(click() && pulses == 2);
    BYTE op[32] = {0};
    query_operation(weapon, op);
    assert(op[0x14] && fallbacks == 2 && !draw_query.message);

    /* Spinthorn uses the Spike Thrower family (1:668) and a Single Shot on
       Release ejector. Exercise both input paths with a readied spike. */
    memcpy(tag + 8, "\x55\x7f\x7e\xce\xfb\xc9\x48\x8f\x87\xc1\xcb\xd1\xc0\xc7\x97\xec", 16);
    focus[0x164] = 0;
    *(float *)(focus + 0x1b0) = 0;
    permission[0x18] = 0;
    assert(focus_aim_gate(actor, permission, actor));
    keyboard = true;
    message(actor + 0x2c0, actor + 0x298, keyboard_pulse, 0);
    assert(keyboard_pulse[0x10] && !keyboard_pulse[0x11]);
    keyboard = false;
    assert(click() && pulses == 3);
    assert(click() && pulses == 3); /* same pulse cooldown */
    *(float *)(focus + 0x1b0) = 0;
    *(int *)(charge + 0x58) = 5;
    assert(click() && pulses == 3); /* throw already in progress */
    *(int *)(charge + 0x58) = 3;
    weapon[0x34d] = 0;
    assert(click() && pulses == 3); /* lowered Spike Thrower */
    weapon[0x34d] = 1;
    memcpy(tag + 8, "\x42\xf2\x9a\xcf\x18\x20\x41\xc8\xb7\xbc\x09\x4d\x22\xf6\xe2\x2c", 16);
    assert(click() && pulses == 3); /* secondary tag shared by other weapons */
    assert(VirtualFree(image, 0, MEM_RELEASE));
    puts("Bow and Spike Thrower aiming, native operation checks, Focus vetoes, Concentration and hook sites passed.");
    return 0;
}
