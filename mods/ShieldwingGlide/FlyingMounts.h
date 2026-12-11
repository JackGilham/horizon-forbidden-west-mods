#pragma once
#include <stdatomic.h>
#include <stdbool.h>

/* Steam 1.5.80.0. RiddenMountInAirState's glide (0) and hover (1) solvers
   read the mover's velocity each tick. Both write the next movement request
   to state+0xe0. Convert at both ends so the boost is applied once. */
typedef struct { float x, y, z, w; } FlightVelocity;
typedef struct { float forward, dive, hover; } FlightSpeeds;
typedef FlightVelocity *(*GetVelocity)(void *, FlightVelocity *);
typedef void (*FlightUpdate)(BYTE *, float);
static FlightSpeeds flight_speeds;
static FlightUpdate stock_glide_update, stock_hover_update;
static void *flight_resource_vtable;
static atomic_bool flight_ready;

static float flight_factor(const wchar_t *key)
{
    float percent = read_finite_setting(L"ShieldwingGlide.ini", L"FlyingMounts", key, 25);
    if (percent < 0 || percent > 200)
        percent = 25;
    return 1.0f + percent / 100.0f;
}

static bool player_flight(const BYTE *state)
{
    static const BYTE sunwing[16] = {
        0xdb,0xaf,0x90,0x52,0x2f,0x23,0x41,0x21,0x86,0x93,0xc9,0x6f,0x98,0x4b,0xb1,0xd6
    };
    static const BYTE waterwing[16] = {
        0x53,0xf1,0x31,0xf0,0x73,0x59,0x48,0x96,0x8a,0xe1,0x55,0xd2,0xc4,0x23,0xfd,0xec
    };
    if (!atomic_load_explicit(&flight_ready, memory_order_acquire) || state[0xf0] > 1)
        return false;
    const BYTE *resource = *(BYTE *const *)(state + 0x30);
    return resource && *(void *const *)resource == flight_resource_vtable &&
           (!memcmp(resource + 8, sunwing, sizeof sunwing) ||
            !memcmp(resource + 8, waterwing, sizeof waterwing));
}

static float flight_component(float value, float drift, float factor, bool to_game_units)
{
    if (factor == 1.0f)
        return value;
    float relative = value - drift;
    return drift + (to_game_units ? relative / factor : relative * factor);
}

static void convert_flight(const BYTE *state, FlightVelocity *v, bool to_game_units)
{
    if (!player_flight(state))
        return;
    bool hover = state[0xf0] == 1;
    /* Glide subtracts this external velocity before integration and adds it
       back after limiting. The hover solver clears it on entry. */
    FlightVelocity drift = {0};
    if (!hover)
        memcpy(&drift, state + 0x2b0, sizeof drift);
    float horizontal = hover ? flight_speeds.hover : flight_speeds.forward;
    float vertical = hover ? flight_speeds.hover : (v->z < drift.z ? flight_speeds.dive : 1.0f);
    v->x = flight_component(v->x, drift.x, horizontal, to_game_units);
    v->y = flight_component(v->y, drift.y, horizontal, to_game_units);
    v->z = flight_component(v->z, drift.z, vertical, to_game_units);
}

static FlightVelocity *read_flight_velocity(BYTE *state, FlightVelocity *out)
{
    BYTE *actor = *(BYTE **)(state + 0x48);
    void *mover = *(void **)(actor + 0xc0);
    GetVelocity get = (*(GetVelocity **)mover)[0xc8 / sizeof(void *)];
    get(mover, out);
    convert_flight(state, out, true);
    return out;
}

static void update_flight(BYTE *state, float seconds)
{
    bool hover = state[0xf0] == 1;
    (hover ? stock_hover_update : stock_glide_update)(state, seconds);
    /* At a normal mode change, publish in the new mode's units. Its first
       read then recovers the native handoff speed and transition thresholds. */
    convert_flight(state, (FlightVelocity *)(state + 0xe0), false);
}

/* These two complete instruction sequences run before the native glide and
   hover integrations. RBX holds the state. Preserve the original output
   argument (glide) and the actor transform in R14 (hover). Both calls use
   the existing Windows x64 stack frame and shadow space. */
static const BYTE glide_read[] = {
    0x48,0x8b,0x89,0xc0,0,0,0, 0x48,0x8d,0x55,0x90, 0x48,0x8b,0x01, 0xff,0x90,0xc8,0,0,0
};
static const BYTE hover_read[] = {
    0x48,0x8b,0x88,0xc0,0,0,0, 0x4c,0x8d,0xb0,0xd8,0,0,0, 0x48,0x8b,0x01, 0xff,0x90,0xc8,0,0,0
};

static bool restore_flight_page(void *address, size_t size, DWORD protection)
{
    DWORD ignored;
    return VirtualProtect(address, size, protection, &ignored) ||
           VirtualProtect(address, size, protection, &ignored);
}

static const BYTE flight_cases[] = {
    0xc5,0xf8,0x28,0xcf,0x48,0x8b,0xcf,0xe8,0xc5,0x02,0,0,0xe9,0x1d,0x01,0,0,
    0xc5,0xf8,0x28,0xcf,0x48,0x8b,0xcf,0xe8,0x54,0x18,0,0,0xe9,0x0c,0x01,0,0
};

static void install_flight(BYTE *image)
{
    FlightSpeeds speeds = {flight_factor(L"ForwardSpeedPercent"), flight_factor(L"DiveSpeedPercent"),
                           flight_factor(L"HoverSpeedPercent")};
    if (speeds.forward == 1 && speeds.dive == 1 && speeds.hover == 1)
        return;
    BYTE *glide = image + 0x103188e, *hover = image + 0x1032e0a;
    BYTE *dispatch = image + 0x103151f;
    if (*(void **)(image + 0x193ab10) != image + 0x102f200 ||
        memcmp(glide, glide_read, sizeof glide_read) || memcmp(hover, hover_read, sizeof hover_read) ||
        memcmp(dispatch, flight_cases, sizeof flight_cases) ||
        memcmp(image + 0x10317c8, "\x1f\x15\x03\x01\x30\x15\x03\x01", 8) ||
        memcmp(image + 0x1035781, "\xc4\xc1\x78\x10\x86\xe0\0\0\0\xc5\xf8\x11\x46\x50", 14))
        return;

    /* Install together in the loader's pre-WinMain callback. Until the final
       publication even an installed callback simply forwards stock values. */
    BYTE glide_call[sizeof glide_read] = {0x48,0x8d,0x55,0x90, 0x48,0x89,0xd9, 0x48,0xb8};
    BYTE hover_call[sizeof hover_read] = {0x4c,0x8d,0xb0,0xd8,0,0,0, 0x48,0x89,0xd9, 0x48,0xb8};
    uintptr_t read = (uintptr_t)read_flight_velocity;
    const BYTE tail[] = {0xff,0xd0,0x90}; /* call rax; nop */
    memcpy(glide_call + 9, &read, sizeof read);
    memcpy(hover_call + 12, &read, sizeof read);
    memcpy(glide_call + 17, tail, sizeof tail);
    memcpy(hover_call + 20, tail, sizeof tail);
    /* The two adjacent switch cases have identical arguments and continuation.
       Keep both original entry points and the final stock jump. */
    BYTE dispatch_call[sizeof flight_cases] = {
        0xc5,0xf8,0x28,0xcf,0x48,0x8b,0xcf,       /* xmm1 = elapsed; rcx = state */
        0xff,0x15,0x07,0,0,0, 0xeb,0x0e,0x90,0x90, /* call [20]; jump to 29 */
        0xeb,0xed,0x90,                            /* hover enters at 17; jump to 0 */
        0,0,0,0,0,0,0,0,0x90, 0xe9,0x0c,0x01,0,0
    };
    uintptr_t update = (uintptr_t)update_flight;
    memcpy(dispatch_call + 20, &update, sizeof update);

    struct { BYTE *address; const BYTE *original, *replacement; size_t size; DWORD protection; } sites[] = {
        {glide, glide_read, glide_call, sizeof glide_read, 0},
        {hover, hover_read, hover_call, sizeof hover_read, 0},
        {dispatch, flight_cases, dispatch_call, sizeof flight_cases, 0}
    };
    size_t writable = 0;
    for (; writable < ARRAYSIZE(sites); ++writable) {
        if (!VirtualProtect(sites[writable].address, sites[writable].size,
                            PAGE_EXECUTE_READWRITE | PAGE_TARGETS_NO_UPDATE, &sites[writable].protection))
            break;
    }
    bool installed = writable == ARRAYSIZE(sites);
    if (installed) {
        stock_glide_update = (FlightUpdate)(image + 0x10317f0);
        stock_hover_update = (FlightUpdate)(image + 0x1032d90);
        flight_resource_vtable = image + 0x193ab10;
        flight_speeds = speeds;
        for (size_t i = 0; i < writable; ++i)
            memcpy(sites[i].address, sites[i].replacement, sites[i].size);
        for (size_t i = 0; i < writable; ++i)
            if (!FlushInstructionCache(GetCurrentProcess(), sites[i].address, sites[i].size))
                installed = false;
        if (!installed) {
            for (size_t i = 0; i < writable; ++i) {
                memcpy(sites[i].address, sites[i].original, sites[i].size);
                FlushInstructionCache(GetCurrentProcess(), sites[i].address, sites[i].size);
            }
        }
    }
    while (writable) {
        --writable;
        if (!restore_flight_page(sites[writable].address, sites[writable].size,
                                 sites[writable].protection | PAGE_TARGETS_NO_UPDATE))
            installed = false;
    }
    atomic_store_explicit(&flight_ready, installed, memory_order_release);
}
