#pragma once

typedef Velocity *(*GetVelocity)(BYTE *, Velocity *);
typedef void (*MovementInput)(BYTE *, BYTE *);
static MovementInput stock_air_input, stock_swim_input;
static atomic_bool air_ready, swim_ready;

static const FlightSpeeds *flight_profile(BYTE *state, bool underwater)
{
    static const BYTE sunwing[16] = {
        0xdb,0xaf,0x90,0x52,0x2f,0x23,0x41,0x21,0x86,0x93,0xc9,0x6f,0x98,0x4b,0xb1,0xd6
    };
    static const BYTE waterwing[16] = {
        0x53,0xf1,0x31,0xf0,0x73,0x59,0x48,0x96,0x8a,0xe1,0x55,0xd2,0xc4,0x23,0xfd,0xec
    };
    static const BYTE swimming[16] = {
        0xc0,0x67,0x82,0x0c,0x57,0x25,0x4f,0x01,0xb6,0x39,0xd2,0xbe,0x80,0x9e,0x01,0x62
    };
    BYTE *resource = ref(state, 0x30);
    if (underwater) {
        if (ref(resource, 0) == game + 0x193b0a8 && !memcmp(resource + 8, swimming, 16))
            return &speeds.swim;
    } else if (ref(resource, 0) == game + 0x193ab10) {
        if (!memcmp(resource + 8, sunwing, 16)) return &speeds.sunwing;
        if (!memcmp(resource + 8, waterwing, 16)) return &speeds.waterwing;
    }
    return NULL;
}

static float flight_component(float value, float drift, float factor, bool to_game_units)
{
    if (factor == 1)
        return value;
    float relative = value - drift;
    return drift + (to_game_units ? relative / factor : relative * factor);
}

/* Both solvers read last tick's physical velocity. Undo the multiplier on
   that read, then apply it once to the final movement request. The stock
   state keeps its native speed for steering, animation and mode changes. */
static void convert_flight(BYTE *state, Velocity *v, bool underwater, bool to_game_units)
{
    if (!atomic_load_explicit(underwater ? &swim_ready : &air_ready, memory_order_acquire))
        return;
    BYTE mode = state[underwater ? 0x78 : 0xf0];
    if (mode > 1) /* scripted movement, takeoff and landing */
        return;
    const FlightSpeeds *profile = flight_profile(state, underwater);
    if (!profile || !player_riding(state))
        return;
    bool hover = mode == (underwater ? 0 : 1);
    Velocity drift = {0};
    /* Both glides add an external velocity after limiting. Hover clears it. */
    if (!hover)
        memcpy(&drift, state + (underwater ? 0xa0 : 0x2b0), sizeof drift);
    float horizontal = hover ? profile->hover : profile->forward;
    float vertical = hover ? profile->hover : (v->z < drift.z ? profile->dive : profile->climb);
    if (!to_game_units) {
        bool sunwing = profile == &speeds.sunwing;
        note_mode((underwater ? 23 : sunwing ? 16 : 21) + hover,
                  underwater ? (hover ? "Waterwing underwater hover" : "Waterwing swim") :
                  sunwing ? (hover ? "Sunwing hover" : "Sunwing flight") :
                            (hover ? "Waterwing hover" : "Waterwing flight"), horizontal);
    }
    v->x = flight_component(v->x, drift.x, horizontal, to_game_units);
    v->y = flight_component(v->y, drift.y, horizontal, to_game_units);
    v->z = flight_component(v->z, drift.z, vertical, to_game_units);
}

static Velocity *read_velocity(BYTE *state, Velocity *out, bool underwater)
{
    BYTE *mover = ref(ref(state, 0x48), 0xc0);
    GetVelocity get = (*(GetVelocity **)mover)[0xc8 / sizeof(void *)];
    get(mover, out);
    convert_flight(state, out, underwater, true);
    return out;
}

static Velocity *air_velocity(BYTE *state, Velocity *out) { return read_velocity(state, out, false); }
static Velocity *swim_velocity(BYTE *state, Velocity *out) { return read_velocity(state, out, true); }

/* Each MsgGetMovementInput handler writes a fresh vector at +0x50 and
   marks the message handled at +0x10. Never scale an earlier reply. */
static void movement_input(BYTE *state, BYTE *input, bool underwater)
{
    bool handled = input[0x10] != 0;
    (underwater ? stock_swim_input : stock_air_input)(state, input);
    if (!handled && input[0x10])
        convert_flight(state, (Velocity *)(input + 0x50), underwater, false);
}

static void air_input(BYTE *state, BYTE *input) { movement_input(state, input, false); }
static void swim_input(BYTE *state, BYTE *input) { movement_input(state, input, true); }

static bool flight_enabled(FlightSpeeds s)
{
    return s.forward != 1 || s.climb != 1 || s.dive != 1 || s.hover != 1;
}

/* Each original velocity read is mov rcx,[actor+c0], one LEA, mov rax,[rcx],
   call [rax+c8]. Keep the LEA (output buffer, or R14 for air hover). RBX is
   the state at all four sites. The existing frame supplies shadow space. */
static void replace_reader(Site *site, uintptr_t callback)
{
    size_t lea = site->length - 16;
    memcpy(site->replacement, site->expected + 7, lea);
    BYTE *code = site->replacement + lea;
    memcpy(code, "\x48\x89\xd9\x48\xb8", 5);
    memcpy(code + 5, &callback, sizeof callback);
    memcpy(code + 13, "\xff\xd0\x90", 3);
}

static void install_flight(BYTE *image, bool underwater)
{
    Site sites[3];
    if (underwater) {
        if (!flight_enabled(speeds.swim) || ref(image, 0x193b0a8) != image + 0x1042ee0 ||
            !MATCH(0x1046d56, "\xc4\xc1\x78\x10\x86\x80\0\0\0\xc5\xf8\x11\x46\x50") ||
            !MATCH(0x1046e18, "\xc6\x46\x10\x01"))
            return;
        sites[0] = (Site)SITE(0x1043d2b, "\x48\x8b\x8f\xc0\0\0\0\x48\x8d\x94\x24\xe0\0\0\0"
                                         "\x48\x8b\x01\xff\x90\xc8\0\0\0");
        sites[1] = (Site)SITE(0x1044b40, "\x48\x8b\x8f\xc0\0\0\0\x48\x8d\x94\x24\x10\x01\0\0"
                                         "\x48\x8b\x01\xff\x90\xc8\0\0\0");
        sites[2] = (Site)SITE(0x104d850, "\xe9\x0b\x92\xff\xff\xcc\xcc\xcc\xcc\xcc\xcc\xcc");
        stock_swim_input = (MovementInput)(image + 0x1046a60);
    } else {
        if ((!flight_enabled(speeds.sunwing) && !flight_enabled(speeds.waterwing)) ||
            ref(image, 0x193ab10) != image + 0x102f200 ||
            !MATCH(0x1035781, "\xc4\xc1\x78\x10\x86\xe0\0\0\0\xc5\xf8\x11\x46\x50") ||
            !MATCH(0x103583a, "\xc6\x46\x10\x01"))
            return;
        sites[0] = (Site)SITE(0x103188e, "\x48\x8b\x89\xc0\0\0\0\x48\x8d\x55\x90"
                                         "\x48\x8b\x01\xff\x90\xc8\0\0\0");
        sites[1] = (Site)SITE(0x1032e0a, "\x48\x8b\x88\xc0\0\0\0\x4c\x8d\xb0\xd8\0\0\0"
                                         "\x48\x8b\x01\xff\x90\xc8\0\0\0");
        sites[2] = (Site)SITE(0x104e630, "\xe9\xeb\x6d\xfe\xff\xcc\xcc\xcc\xcc\xcc\xcc\xcc");
        stock_air_input = (MovementInput)(image + 0x1035420);
    }
    uintptr_t reader = (uintptr_t)(underwater ? swim_velocity : air_velocity);
    replace_reader(&sites[0], reader);
    replace_reader(&sites[1], reader);
    /* Replace only this state's isolated event thunk, including its padding. */
    uintptr_t handler = (uintptr_t)(underwater ? swim_input : air_input);
    memcpy(sites[2].replacement, "\x48\xb8", 2);
    memcpy(sites[2].replacement + 2, &handler, sizeof handler);
    memcpy(sites[2].replacement + 10, "\xff\xe0", 2);
    if (apply_sites(sites, ARRAYSIZE(sites)))
        atomic_store_explicit(underwater ? &swim_ready : &air_ready, true, memory_order_release);
}
