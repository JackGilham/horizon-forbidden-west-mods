#pragma once

static atomic_bool ground_ready;

/* Ground state resources in the Steam streaming graph. Elemental variants
   share the same movement settings. All four race tracks use 35070:55. */
static const struct {
    enum Mount mount;
    bool race;
    BYTE id[16];
} ground_resources[] = {
    {CHARGER, false,     {0xbc,0x1a,0xc3,0x5a,0x04,0xa3,0x39,0x3a,0xb1,0x68,0x6c,0x64,0x51,0x92,0x7e,0xa9}},
    {BRISTLEBACK, false, {0x70,0xce,0x2a,0xae,0x12,0x52,0x31,0xe2,0x87,0x98,0x6b,0x96,0xdd,0x30,0x01,0x39}},
    {CLAWSTRIDER, false, {0xf6,0x32,0x27,0x0f,0xfa,0xe3,0x3b,0xb7,0xab,0x5d,0x82,0x4e,0xf9,0x43,0x06,0xb8}},
    {SUNWING, false,     {0x52,0x26,0xf5,0x42,0x77,0x8d,0x4c,0x4a,0x8d,0x1c,0xe7,0xc3,0x63,0xb2,0x51,0x5f}},
    {WATERWING, false,   {0x98,0xd7,0x18,0x62,0x83,0x4c,0x46,0xb1,0xa1,0xa5,0x0f,0x7b,0x7c,0xcf,0xf4,0x9f}},
    {CHARGER, true,      {0xa9,0xd7,0xb9,0xfe,0x28,0x20,0x3f,0xd2,0xaf,0xaf,0x6e,0x46,0x6e,0xfd,0x3a,0x3e}}
};

static float ground_factor(BYTE *mover)
{
    BYTE *actor = ref(mover, 0x48);
    BYTE *state = actor ? component(actor + 0xa0, game + 0x21b8140) : NULL;
    if (!state || ref(state, 0) != game + 0x193a880 || ref(state, 0x9c8) != mover ||
        state[0x150] != 0) /* jump transitions */
        return 1;
    BYTE *resource = ref(state, 0x30);
    if (ref(resource, 0) != game + 0x193a4a8)
        return 1;
    /* The game indexes Postures at resource+0xe0 with this value. */
    unsigned gait = *(unsigned *)(state + 0x7cc);
    for (size_t i = 0; i < ARRAYSIZE(ground_resources); ++i) {
        if (memcmp(resource + 8, ground_resources[i].id, 16))
            continue;
        enum Mount mount = ground_resources[i].mount;
        if (gait >= gait_count[mount])
            return 1;
        if (ground_resources[i].race && !speeds.races) {
            note_mode(25, "Gauntlet Run Charger", 1);
            return 1;
        }
        if (!player_riding(state))
            return 1;
        static const char *const names[][5] = {
            {"Charger walk","Charger trot","Charger canter","Charger gallop","Charger dash"},
            {"Bristleback walk","Bristleback trot","Bristleback canter","Bristleback gallop","Bristleback dash"},
            {"Clawstrider walk","Clawstrider jog","Clawstrider fast jog"},
            {"Sunwing ground"}, {"Waterwing ground"}
        };
        float factor = speeds.ground[mount][gait];
        note_mode(mount * 5 + gait, names[mount][gait], factor);
        return factor;
    }
    return 1;
}

/* The animation supplies a fresh local displacement each tick. Scale its
   horizontal travel after slope correction, before rotation into world
   space. Leave the gait controller, vertical motion and animation clocks
   alone. Return the original length-squared calculation in stock order. */
static float ground_distance(BYTE *mover, BYTE *input, Velocity *delta)
{
    if (input[0x98] && input[0x10] && input[0x11] && input[0x6f] && !ref(input, 0x30) &&
        *(float *)(input + 0x28) > 0 && atomic_load_explicit(&ground_ready, memory_order_acquire)) {
        float factor = ground_factor(mover);
        if (factor != 1) {
            delta->x *= factor;
            delta->y *= factor;
        }
    }
    return (delta->y * delta->y + delta->x * delta->x) + delta->z * delta->z;
}

static void install_ground(BYTE *image)
{
    bool enabled = false;
    for (unsigned i = 0; i < MOUNT_COUNT; ++i)
        for (unsigned j = 0; j < gait_count[i]; ++j)
            enabled |= speeds.ground[i][j] != 1;
    if (!enabled || ref(image, 0x193a4a8) != image + 0x102f400 ||
        ref(image, 0x193a880) != image + 0x102f410 ||
        !MATCH(0x8fa230, "\x48\x89\x5c\x24\x08\x4c\x8b\x49\x18") ||
        !MATCH(0x103be59, "\x8b\x87\x1c\x04\0\0\x89\x43\x28") ||
        !MATCH(0x103bfe0, "\xc6\x83\x98\0\0\0\x01\xc6\x43\x10\x01") ||
        !MATCH(0xfdc291, "\xc5\xf8\x10\x6d\x70"))
        return;

    Site site = SITE(0xfdbec5, "\xc5\xc0\x59\xdf\xc5\xe0\xc6\xcb\x55\xc5\xe0\xc6\xc3\0"
                              "\xc5\xf0\x58\xd0\xc5\xe0\xc6\xcb\xaa\xc5\xe8\x58\xe1");
    /* AIMover already has Win64 shadow space. RBX = mover, RSI = input,
       [RBP+70] = displacement. The following sqrt consumes XMM4. */
    BYTE call[] = {0x48,0x89,0xd9, 0x48,0x89,0xf2, 0x4c,0x8d,0x45,0x70,
                   0x48,0xb8, 0,0,0,0,0,0,0,0, 0xff,0xd0, 0xc5,0xf8,0x28,0xe0, 0x90};
    uintptr_t callback = (uintptr_t)ground_distance;
    memcpy(call + 12, &callback, sizeof callback);
    memcpy(site.replacement, call, sizeof call);
    if (sizeof call == site.length && apply_sites(&site, 1))
        atomic_store_explicit(&ground_ready, true, memory_order_release);
}
