#ifndef EXTENDED_FOCUS_WILDLIFE_OUTLINE_H
#define EXTENDED_FOCUS_WILDLIFE_OUTLINE_H

static Object wildlife_occlusion_type;

/* Steam 1.5.80.0. Validate the type used by the stock attach routine, the
   source/owner fields, the native untag timer, its tick and both render paths. */
static void init_wildlife_outline(Object image)
{
    static const struct { unsigned rva, length; const char *bytes; } sites[] = {
#define OUTLINE_SITE(rva, bytes) {rva, sizeof(bytes) - 1, bytes}
        OUTLINE_SITE(0x1084b8a, "\x48\x8d\x15\x4f\x91\x13\x01\xe8\x9a\x56\x87\xff"),
        OUTLINE_SITE(0x1084bcf, "\x0f\xb6\x77\x5b\x48\x8b\xbf\xa0\x00\x00\x00"),
        OUTLINE_SITE(0x1084bf1, "\x48\x89\x7b\x50\x48\x8b\xcb\x40\x88\x73\x69"),
        OUTLINE_SITE(0x1078db0, "\x0f\xb6\x42\x31\x4c\x8b\xc1\x0f\xb6\x49\x69\x41\x88\x40\x69\x49\x83\x78\x50\x00"),
        OUTLINE_SITE(0x1078de4, "\x8b\x40\x20\x41\x89\x40\x6c\x41\x80\x78\x71\x00"),
        OUTLINE_SITE(0x1078df2, "\x49\x8b\x48\x48\x41\xc6\x40\x71\x01\xe9\x70\x30\x8d\xff"),
        OUTLINE_SITE(0x1078d1d, "\xc5\xf8\x2f\xce\xc5\xfa\x11\x49\x6c\x76\x09\x48\x8b\x49\x48\xe8\x3f\x31\x8d\xff"),
        OUTLINE_SITE(0x1078d3f, "\x7a\x06\x75\x04\xc6\x43\x71\x01"),
        OUTLINE_SITE(0x1078d7a, "\x48\x8b\xcb\xc6\x43\x71\x00\xc5\xf9\x7f\x44\x24\x20\xe8\xd4\x2b\x00\x00"),
        OUTLINE_SITE(0x108004a, "\x48\x8b\x41\x20\x48\x8b\x69\x28\x80\x78\x69\x00\x75\x27\xc5\xfa\x10\x48\x6c"),
        OUTLINE_SITE(0x108007f, "\xc6\x41\x30\x01\x80\x78\x68\x00\x74\x51"),
        OUTLINE_SITE(0x10800e4, "\x48\x8b\x78\x60\x48\x63\x40\x58\x48\x8d\x34\x87")
#undef OUTLINE_SITE
    };
    wildlife_occlusion_type = NULL;
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i) {
        if (memcmp(image + sites[i].rva, sites[i].bytes, sites[i].length))
            return;
    }
    wildlife_occlusion_type = image + 0x21bdce0;
}

/* This runs on a drawable wildlife pulse. The caller schedules the ordinary
   entity update. The stock component alone counts down the visual timer and
   turns its render flag off at expiry. Its tag and mesh selection stay native. */
static void show_wildlife_outline(Object entity, Object focus, float remaining)
{
    if (!entity || !focus || !wildlife_occlusion_type || !(remaining > 0) || !isfinite(remaining)) return;
    if (ptr(focus, 0x48) != entity) return;
    Object outline = component(entity, wildlife_occlusion_type);
    if (!outline) return;
    Object source = ptr(outline, 0x50);
    if (ptr(outline, 0x48) != entity || !source || source != ptr(focus, 0xa0)) return;

    float *timer = (float *)(outline + 0x6c), before;
    __atomic_load(timer, &before, __ATOMIC_RELAXED);
    while (!outline[0x69] && isfinite(before) && before >= 0 && before < remaining) {
        if (__atomic_compare_exchange(timer, &before, &remaining, FALSE, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
            __atomic_store_n(outline + 0x71, 1, __ATOMIC_RELEASE);
            return;
        }
    }
}

#endif
