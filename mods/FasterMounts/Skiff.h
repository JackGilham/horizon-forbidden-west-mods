#pragma once

/* Burning Shores uses PlayerInput_SM in LocalCacheWinGame\fullgame.dll.
   This is a physics boat, with different graphs for dragging and Seyka.
   Only intercept the player's pair of thrust samples. The subsequent
   directional and steering samples still receive the real hull speed. */
typedef float (*SampleCurve)(BYTE *, float);
static BYTE *scripts;
static atomic_bool skiff_ready;

static uint64_t skiff_samples(BYTE *parameters, float speed)
{
    /* 62036:80 InputObject24 and InputObject25 -> 62036:6 and 62036:10. */
    static const BYTE forward_id[] = {
        0x05,0xdd,0xc5,0x32,0x85,0x41,0x4a,0x32,0x8e,0xbe,0x62,0xde,0xe5,0x1c,0xbd,0xaa
    };
    static const BYTE reverse_id[] = {
        0x18,0x3e,0xea,0x86,0xf9,0x0c,0x48,0x4a,0xae,0x7c,0x43,0x2b,0xde,0x1f,0xca,0x32
    };
    SampleCurve sample = *(SampleCurve *)(scripts + 0x10527870);
    BYTE *forward = ref(parameters, 0x140), *reverse = ref(parameters, 0x148);
    float ahead = 1, back = 1;
    if (atomic_load_explicit(&skiff_ready, memory_order_acquire) && forward && reverse &&
        !memcmp(forward + 8, forward_id, 16) && !memcmp(reverse + 8, reverse_id, 16)) {
        ahead = speeds.skiff_forward;
        back = speeds.skiff_reverse;
        note_mode(28, "Skiff forward curve", ahead);
        note_mode(29, "Skiff reverse curve", back);
    }

    /* Stretch the speed axis as well as the driving force. Sampling the
       original curve at boosted speed would reach its last knot too soon. */
    float values[2];
    values[0] = sample(forward, speed / ahead) * ahead;
    values[1] = sample(reverse, speed / back) * back;
    uint64_t pair;
    memcpy(&pair, values, sizeof pair);
    return pair;
}

static bool patch_skiff(BYTE *image)
{
    if (!image)
        return false;
    const IMAGE_DOS_HEADER *dos = (void *)image;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 0x800)
        return false;
    const IMAGE_NT_HEADERS64 *nt = (void *)(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp != 0x667b0e88 ||
        nt->OptionalHeader.SizeOfImage != 0x10740000 ||
        !MATCH(0x100c6778, "Boat speed at \0") ||
        !MATCH(0x6473e75, "\xff\x15\x95\x40\x0b\x0a\xc5\x78\x28\xf0\x48\x8b\xbc\x24\x78\x02\0\0") ||
        !MATCH(0x6473ead, "\xc5\x78\x28\xd8") ||
        !MATCH(0x64740d8, "\xc5\xba\x59\xc0\xc5\xaa\x59\xc0\xc5\xfa\x59\xd1"))
        return false;
    Site site = SITE(0x6473e87, "\x48\x8b\x8f\x40\x01\0\0\xc5\xf8\x28\xc8\xff\x15\xd8\x39\x0b\x0a"
                                "\xc5\x78\x28\xd0\x48\x8b\x8f\x48\x01\0\0\xc5\x78\x29\xf1"
                                "\xff\x15\xc3\x39\x0b\x0a");
    /* RDI = parameters, XMM0 = speed. Return both floats in RAX, then
       restore XMM10 and XMM0 for the original vmovaps xmm11,xmm0. */
    BYTE call[] = {0x48,0x89,0xf9, 0xc5,0xf8,0x28,0xc8, 0x48,0xb8, 0,0,0,0,0,0,0,0, 0xff,0xd0,
                   0xc5,0x79,0x6e,0xd0, 0x48,0xc1,0xe8,0x20, 0xc5,0xf9,0x6e,0xc0};
    uintptr_t callback = (uintptr_t)skiff_samples;
    memcpy(call + 9, &callback, sizeof callback);
    memset(site.replacement, 0x90, site.length);
    memcpy(site.replacement, call, sizeof call);
    scripts = image;
    if (!apply_sites(&site, 1))
        return false;
    atomic_store_explicit(&skiff_ready, true, memory_order_release);
    return true;
}

/* This specific call pair assigns "fullgame" to library+0x28 and loads it.
   Keep the game's string destruction at 0x6c7800 intact. Avoid sharing the
   graph registration hook used by Extended Focus. */
static void load_scripts(BYTE *name, BYTE *source)
{
    typedef void (*SetName)(BYTE *, BYTE *);
    typedef bool (*LoadLibraryGraph)(BYTE *);
    BYTE *library = name - 0x28;
    ((SetName)(game + 0x107920))(name, source);
    bool loaded = ((LoadLibraryGraph)(game + 0x6c7450))(library);
    bool active = loaded && patch_skiff(ref(library, 0x40));
    write_mod_status(active ? "Skiff propulsion enabled.\r\n" : "Skiff graph unavailable. Stock propulsion.\r\n", TRUE);
}

static void install_skiff(BYTE *image)
{
    if (speeds.skiff_forward == 1 && speeds.skiff_reverse == 1) {
        write_mod_status("Skiff boost disabled in settings.\r\n", TRUE);
        return;
    }
    Site site = SITE(0x6c77f3, "\xe8\x28\x01\xa4\xff\x48\x8b\xcb\xe8\x50\xfc\xff\xff");
    uintptr_t callback = (uintptr_t)load_scripts;
    memcpy(site.replacement, "\x48\xb8", 2);
    memcpy(site.replacement + 2, &callback, sizeof callback);
    memcpy(site.replacement + 10, "\xff\xd0\x90", 3);
    if (MATCH(0x6c77ea, "\x48\x8d\x54\x24\x30\x48\x8d\x4b\x28") &&
        MATCH(0x6c7800, "\x48\x8d\x4c\x24\x30\xe8\x46\0\xa4\xff") &&
        MATCH(0x6c7450, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10") &&
        apply_sites(&site, 1))
        write_mod_status("Waiting for the skiff graph.\r\n", TRUE);
    else
        write_mod_status("Skipped skiff. Unexpected game loader.\r\n", TRUE);
}
