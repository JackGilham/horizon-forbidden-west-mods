#pragma once

/* Native wheel widgets share the stock brush or typeface and are owned by the HUD tree. */
static void retain_in(Object dest, size_t offset, Object src)
{
    Object prior = ref_at(dest, offset);
    if (src) InterlockedIncrement((volatile LONG *)(src + 0x18));
    *(Object *)(dest + offset) = src;
    if (prior) release(prior);
}

enum { GROUP_TYPE = 0x22194f0, IMAGE_TYPE = 0x2217080, TEXT_TYPE = 0x22167d0 };
enum WidgetLayout { FIXED_BOX, COPY_IMAGE_FLIPS, TRUNCATE_TEXT, MEASURE_TEXT, FLIP_IMAGE_HORIZONTAL, WRAP_TEXT };
enum { HUD_TEXT_UNCLIPPED = 0, HUD_TEXT_AUTO_SIZE = 1, HUD_TEXT_WRAP_AUTO_SIZE = 3, HUD_TEXT_AUTO_SIZE_TRUNCATE = 6 };

static inline Object wheel_widget(const BYTE prefix[15], Object parent, BYTE id, int type, Object donor, float x, float y,
                     int width, int height, float rotation, enum WidgetLayout layout)
{
    int count = *(int *)(parent + 0x48);
    Object *children = *(Object **)(parent + 0x50);
    if (count < 0 || count > 1024 || (count && !children)) return NULL;
    for (int i = 0; i < count; ++i) {
        Object cfg = children[i] ? ref_at(children[i], 0x28) : NULL;
        if (cfg && cfg[23] == id && !memcmp(cfg+8, prefix, 15))
            return children[i];
    }
    if (type != GROUP_TYPE && (!donor || !ref_at(donor, 0xb8))) return NULL;
    Object cfg = construct(game + type);
    if (!cfg) return NULL;
    InterlockedIncrement((volatile LONG *)(cfg + 0x18));
    memcpy(cfg+8, prefix, 15);
    cfg[23] = id;
    cfg[0x20] = 4; /* Center Screen relative to the parent. */
    *(float *)(cfg+0x40) = x;
    *(float *)(cfg+0x44) = y;
    *(int *)(cfg+0x50) = width;
    *(int *)(cfg+0x54) = height;
    *(float *)(cfg+0x58) = *(float *)(cfg+0x5c) = 0;
    cfg[0x60] = false;
    cfg[0xa8] = true;
    if (donor) {
        memcpy(cfg+0x80, donor+0x80, 16);
        retain_in(cfg, 0xb8, ref_at(donor, 0xb8));
    }
    if (type == IMAGE_TYPE) {
        cfg[0xa1] = 4;
        *(float *)(cfg+0x98) = rotation;
        *(float *)(cfg+0x9c) = rotation;
        *(int *)(cfg+0xb0) = width ? 3 : *(int *)(donor+0xb0);
        if (layout == COPY_IMAGE_FLIPS) memcpy(cfg+0xc8,donor+0xc8,2);
        if (layout == FLIP_IMAGE_HORIZONTAL) cfg[0xc8] = true;
    }
    /* Inline images keep their pixel width as the font shrinks. The engine's
       AutoFitTextSize loop has no lower bound when a glyph exceeds its box. */
    if (type == TEXT_TYPE) {
        *(int *)(cfg+0xc8) = layout == MEASURE_TEXT ? HUD_TEXT_AUTO_SIZE :
                             layout == TRUNCATE_TEXT ? HUD_TEXT_AUTO_SIZE_TRUNCATE : HUD_TEXT_UNCLIPPED;
        if (layout == WRAP_TEXT) *(int *)(cfg+0xc8) = HUD_TEXT_WRAP_AUTO_SIZE;
    }
    Object child = add_child(parent, cfg);
    release(cfg);
    return child;
}
