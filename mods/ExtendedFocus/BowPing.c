#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <MinHook.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "../Inventory.h"

/* Steam 1.5.80.0. The Focus permission query and the Concentration button
   use separate native input paths. The small adapters below run at their
   respective call sites, before control returns to the game's own branches. */
typedef BYTE *Obj;
static Obj image;
static Obj (*active_item)(Obj actor);
static Obj (*find_component)(Obj components, Obj type);
static Obj (*local_player)(int);
static bool (*using_keyboard)(void *, int player_index);
static bool (*just_pressed)(Obj input, Obj action);
static bool (*stock_aim)(Obj humanoid);
static bool (*can_concentrate)(Obj bullet_time);
static void (*weapon_operating)(Obj weapon, Obj message);
static void (*dispatch)(Obj listeners, Obj lock, Obj message, int);
static bool (*script_listens)(Obj listeners, Obj lock, Obj type);
static void (*send_script)(void *, Obj script, Obj message);
static void (*set_focus_state)(Obj focus, BYTE state);
static void (*repeat_pulse)(Obj focus);

static Obj ptr(Obj p, size_t n) { return *(Obj *)(p + n); }

static bool local_actor(Obj actor)
{
    Obj player = local_player(0);
    return player && actor && ptr(player, 0x48) == actor;
}

/* Native gameplay messages first visit registered script listeners, then
   the actor's components. Keep this order for both permission queries. */
static void send_to(Obj entity, Obj type, Obj message)
{
    Obj script = ptr(entity, 0x70);
    if (script && !(*(DWORD *)(script + 0x1a8) & (1u << 26)) && image[0x1e638c0] &&
        script_listens(script + 0x200, ptr(script, 0x78) + 0x298, type))
        send_script(NULL, script, message);
    dispatch(entity + 0x2c0, entity + 0x298, message, 0);
}

static bool supports_aimed_ping(Obj weapon)
{
    if (!weapon) return false;
    Obj (*type)(Obj) = (void *)ptr(ptr(weapon, 0), 0);
    if (type(weapon) != image + 0x21f0d90 || !weapon[0x34d]) return false;
    Obj component = find_component(weapon + 0xa0, image + 0x21e3570);
    if (!component) return false;
    /* The equipped weapon can have no component template. MsgEntityInit
       (0x12129b4) gets its family tags from the live inventory item instead. */
    Obj item = ptr(component, 0x50);
    Obj resource = item ? item_resource(item) : ptr(component, 0x30);
    if (!resource) return false;
    Obj tag_array = resource + (item ? 0xd8 : 0xa0);
    const int *tags = (const int *)tag_array;
    Obj *items = (Obj *)ptr(tag_array, 8);
    if (!items || tags[0] < 1 || tags[0] > tags[1] || tags[0] > 64) return false;
    /* Family tags for Hunter, Warrior and Sharpshot bows and Spike Throwers. */
    static const BYTE families[][16] = {
        {0x43,0x07,0x17,0xe0,0x58,0xa8,0x45,0x6c,0xb3,0x0b,0x6e,0xc0,0x6f,0xd7,0x4b,0x4f},
        {0x28,0x5e,0xb5,0x84,0x43,0x14,0x4e,0xed,0xbe,0x4f,0x96,0x77,0x6c,0x7b,0xb0,0x10},
        {0x5d,0x14,0x51,0x6f,0x6c,0x3c,0x46,0xeb,0x8f,0xbf,0x34,0x98,0x1a,0x15,0xd7,0xe1},
        {0x55,0x7f,0x7e,0xce,0xfb,0xc9,0x48,0x8f,0x87,0xc1,0xcb,0xd1,0xc0,0xc7,0x97,0xec}
    };
    for (int i = 0; i < tags[0]; ++i)
        for (size_t j = 0; items[i] && j < ARRAYSIZE(families); ++j)
            if (!memcmp(items[i] + 8, families[j], 16)) return true;
    return false;
}

static __attribute__((used)) bool focus_aim_gate(Obj humanoid, Obj permission, Obj actor)
{
    bool blocked = stock_aim(humanoid);
    BYTE activation = permission[0x18];
    if ((activation == 0 && blocked) || (activation == 1 && !blocked) || activation > 1)
        return blocked;
    /* Same current-weapon reference used by the stock aim predicate. The
       weapon can still be aimed briefly after the input request ends. */
    Obj wield = ptr(humanoid, 0x1f0);
    if (wield && supports_aimed_ping(ptr(wield, 0x38)) && local_actor(actor))
        return activation == 0;
    return blocked;
}

/* Identify this exact synchronous MsgIsOperating instance. Other callers
   and other recipients continue to report operating state normally. */
struct DrawQuery { Obj message, weapon, actor; };
static _Thread_local struct DrawQuery draw_query;

static __attribute__((used)) void focus_weapon_query(Obj weapon, Obj operation, Obj permission, Obj actor)
{
    struct DrawQuery previous = draw_query;
    draw_query = (struct DrawQuery){operation,
        permission[0x18] == 1 && local_actor(actor) && supports_aimed_ping(weapon) ? weapon : NULL, actor};
    dispatch(weapon + 0x2c0, weapon + 0x298, operation, 0);
    draw_query = previous;
}

/* RangedWeaponMode::IsOperating, strict part/effect checks (0x1309e46).
   A manual WeaponCharge reports busy while an arrow or spike is held.
   Only the charging and ready-to-fire states qualify for an aimed ping. */
static bool other_mode_operation(Obj mode)
{
    int count = *(int *)(mode + 0x298);
    Obj parts = ptr(mode, 0x2a0);
    if (count < 0 || count > *(int *)(mode + 0x29c) || count > 128 || (count && !parts)) return true;
    for (int i = 0; i < count; ++i) {
        Obj link = ptr(parts, i * 0x20);
        if (!link) continue;
        Obj part = link - 0x20, vtable = ptr(part, 0);
        if (vtable == image + 0x1976300) {
            int state = *(int *)(part + 0x58);
            if (state == 1 || state == 3) continue;
        }
        bool (*busy)(Obj, bool) = (void *)ptr(vtable, 0xa8);
        if (busy(part, true)) return true;
    }
    Obj effect = ptr(mode, 0x590);
    return (mode[0x4e0] & 0xfb) || (effect && ptr(effect, 0x20));
}

static bool holding_projectile(Obj mode)
{
    Obj ejector = ptr(mode, 0x100);
    Obj settings = ejector ? ptr(ejector, 0x10) : NULL;
    /* Single Shot on Release also reports operating for the previous frame's
       held trigger. The native update clears the current trigger every tick. */
    return mode[0x365] || (mode[0x371] && (mode[0x370] & 2)) ||
           (mode[0x361] && settings && *(int *)(settings + 0x6c) == 2);
}

static bool input_overridden(Obj actor, Obj weapon)
{
    struct InputOverride {
        Obj vtable;
        BYTE handled, reserved[7];
        Obj weapon;
        BYTE override, trigger, tail[6];
    } query = {.vtable = image + 0x1918f40, .weapon = weapon};
    _Static_assert(offsetof(struct InputOverride, override) == 0x18, "Weapon input override offset");
    send_to(actor, image + 0x21871e0, (Obj)&query);
    if (!query.handled) send_to(weapon, image + 0x21871e0, (Obj)&query);
    return query.override != 0;
}

static void query_operation(Obj weapon, Obj message)
{
    if (message != draw_query.message || weapon != draw_query.weapon || *(int *)(message + 0x10) != 1) {
        weapon_operating(weapon, message);
        return;
    }
    Obj mode = ptr(weapon, 0x330);
    if (!mode || ptr(ptr(mode, 0), 0x80) != image + 0x1309de0 ||
        ptr(mode, 0x48) != weapon || ptr(mode, 0x60) != draw_query.actor + 0x20 ||
        !holding_projectile(mode) || input_overridden(draw_query.actor, weapon)) {
        weapon_operating(weapon, message);
        return;
    }
    if ((mode[0x371] && (mode[0x370] & ~2u)) || other_mode_operation(mode) ||
        mode != ptr(weapon, 0x338) || *(float *)(weapon + 0x340) > 0) {
        message[0x14] = message[8] = 1;
    }
}

/* Same MsgIsFocusAllowed(Pulse) delivery, veto flags, cooldown and state
   transition as the normal Focus action at 0x106cdfb. No input flags are
   synthesized or consumed. A Concentration click may also arrive while its
   own meter is empty; the Focus pulse has its own eligibility and cooldown. */
static void request_pulse(Obj actor, Obj focus)
{
    if (!focus || focus[0x164] > 1 || !(0.0f >= *(float *)(focus + 0x1b0))) return;
    struct FocusPermission {
        Obj vtable;
        BYTE handled, reserved[7], has_component, disallow, padding[6], activation, tail[7];
    } query = {.vtable = image + 0x193ec98, .activation = 1};
    _Static_assert(offsetof(struct FocusPermission, activation) == 0x18, "Focus activation offset");
    send_to(actor, image + 0x21be5d0, (Obj)&query);
    if (query.has_component && !query.disallow) {
        if (focus[0x164] == 1) repeat_pulse(focus);
        else if (!focus[0x164]) set_focus_state(focus, 1);
    }
}

static __attribute__((used)) bool concentration_click(Obj bullet_time, Obj input, Obj action)
{
    bool result = can_concentrate(bullet_time);
    Obj actor = ptr(bullet_time, 0x48);
    if (local_actor(actor) && !using_keyboard(NULL, 0) && just_pressed(input, action) &&
        supports_aimed_ping(active_item(actor)))
        request_pulse(actor, find_component(actor + 0xa0, image + 0x21bc370));
    return result;
}

/* Each site already has aligned Win64 shadow space for the replaced call.
   No volatile values survive it except the callee's result. */
static Obj __attribute__((used)) after_aim, after_operation, after_click;
static __attribute__((naked)) void aim_site(void)
{
    __asm__("mov %rdi, %rcx\n mov %rbx, %rdx\n mov %rbp, %r8\n"
            "call focus_aim_gate\n jmp *after_aim(%rip)");
}
static __attribute__((naked)) void operation_site(void)
{
    __asm__("mov %rdi, %rcx\n lea 32(%rsp), %rdx\n mov %rbx, %r8\n mov %rbp, %r9\n"
            "call focus_weapon_query\n jmp *after_operation(%rip)");
}
static __attribute__((naked)) void click_site(void)
{
    __asm__("mov %rbx, %rcx\n mov %rsi, %rdx\n mov %rbp, %r8\n"
            "call concentration_click\n jmp *after_click(%rip)");
}

void install_bow_ping(Obj game)
{
    if (weapon_operating) return;
    struct Site { unsigned rva; const char *bytes; size_t length; void *hook; };
    const struct Site sites[] = {
        {0x1071a0e, "\x48\x8b\xcf\xe8\x0a\xd7\x13\x00\x84\xc0", 10, aim_site},
        {0x1071b52, "\x4c\x8d\x44\x24\x20\xe8\x84\xe0\x90\xff\x80\x7c\x24\x34\x00", 15, operation_site},
        {0xee17d1, "\x48\x8b\xcb\xe8\x47\xfc\xff\xff\x84\xc0", 10, click_site},
        {0x128b870, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10", 10, query_operation}
    };
    if (ptr(game + 0x197ac88, 0x80) != game + 0x1309de0 ||
        ptr(game + 0x1976300, 0xa8) != game + 0x12ab1b0 ||
        memcmp(game + 0x1309e46, "\x33\xff\x39\xbb\x98\x02\x00\x00", 8)) return;
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i)
        if (memcmp(game + sites[i].rva, sites[i].bytes, sites[i].length)) return;

    image = game;
    active_item = (void *)(game + 0x1345a20);
    find_component = (void *)(game + 0x8fa230);
    local_player = (void *)(game + 0x9164b0);
    using_keyboard = (void *)(game + 0xd36e00);
    just_pressed = (void *)(game + 0x1363c80);
    stock_aim = (void *)(game + 0x11af120);
    can_concentrate = (void *)(game + 0xee1420);
    dispatch = (void *)(game + 0x97fbe0);
    script_listens = (void *)(game + 0x97faf0);
    send_script = (void *)(game + 0xa97af0);
    set_focus_state = (void *)(game + 0x106ac70);
    repeat_pulse = (void *)(game + 0x106b140);
    after_aim = game + 0x1071a16;
    after_operation = game + 0x1071b5c;
    after_click = game + 0xee17d9;
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return;
    size_t count = 0;
    for (; count < ARRAYSIZE(sites); ++count) {
        void **original = sites[count].hook == query_operation ? (void **)&weapon_operating : NULL;
        if (MH_CreateHook(game + sites[count].rva, sites[count].hook, original) != MH_OK) break;
    }
    if (count == ARRAYSIZE(sites)) {
        size_t i = 0;
        for (; i < count; ++i)
            if (MH_QueueEnableHook(game + sites[i].rva) != MH_OK) break;
        if (i == count && MH_ApplyQueued() == MH_OK) return;
    }
    while (count) MH_RemoveHook(game + sites[--count].rva);
    weapon_operating = NULL;
}
