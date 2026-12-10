#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "DetailsPanel.h"

typedef unsigned char *Object;
typedef struct { float width, height; } Size;
typedef struct { float left, top; Size size; } PanelBox;
typedef struct { Object wheel, frame, weapon_panel; } PanelHost;

/* Group 4254. Stock path from the Valor strip is 515 -> 855 -> 877 -> 11
   -> 588 -> 290. 11 hides together with the open wheel. 290 covers the HUD. */
static const BYTE valor_id[16] = {0xbe,0xa8,0x75,0x86,0x96,0x3a,0x4d,0xc6,0xad,0x53,0x36,0x38,0x3c,0x12,0x81,0x16};
static const BYTE wheel_id[16] = {0xc9,0x7b,0x04,0xfb,0x0c,0x3d,0x44,0xed,0x86,0xf3,0x3e,0x67,0x02,0xdf,0xaf,0x35};
static const BYTE frame_id[16] = {0x09,0x19,0x68,0x9d,0x77,0x28,0x41,0x18,0x88,0xc8,0xba,0xe2,0xa5,0x0e,0x7f,0x48};
static const BYTE info_id[16] = {0xf5,0xa8,0xda,0x90,0x52,0xcd,0x45,0x4b,0xb1,0x11,0x1f,0x89,0xd7,0x27,0xbc,0xb3};
static const BYTE background_id[16] = {0x5d,0x86,0x27,0x9a,0x35,0xd9,0x4e,0x05,0xa2,0x44,0x1f,0x71,0xb8,0xe8,0xc3,0x5a};
static const BYTE private_ids[][16] = {
    {0xbf,0x88,0x74,0x34,0xee,0x9d,0x4c,0x64,0xb4,0x45,0xad,0xc4,0x95,0x27,0xac,0x81},
    {0xbf,0x88,0x74,0x34,0xee,0x9d,0x4c,0x64,0xb4,0x45,0xad,0xc4,0x95,0x27,0xac,0x82},
    {0xbf,0x88,0x74,0x34,0xee,0x9d,0x4c,0x64,0xb4,0x45,0xad,0xc4,0x95,0x27,0xac,0x83}
};
enum { group_widget, background_widget, text_widget };
enum { upper_left = 0, stretch = 3, wrap_height = 4, padding = 12 };
static Object image;

static Object ref(Object object, size_t offset) { return object ? *(Object *)(object + offset) : NULL; }
static bool identified(Object object, const BYTE *id)
{
    Object cfg = ref(object, 0x28);
    return cfg && !memcmp(cfg + 8, id, 16);
}

static Object child(Object parent, const BYTE *id)
{
    if (!parent) return NULL;
    int count = *(int *)(parent + 0x48);
    Object *children = (Object *)ref(parent, 0x50);
    if (!children || count < 0 || count > 1024) return NULL;
    for (int i = 0; i < count; ++i)
        if (identified(children[i], id)) return children[i];
    return NULL;
}

static PanelHost locate(Object valor)
{
    PanelHost host = {0};
    if (!identified(valor, valor_id)) return host;
    Object disk = ref(valor, 0x40), weapons = ref(disk, 0x40);
    Object wheel = ref(weapons, 0x40), frame = ref(ref(wheel, 0x40), 0x40);
    if (identified(wheel, wheel_id) && identified(frame, frame_id))
        host = (PanelHost){wheel, frame, weapons};
    return host;
}

static void show(Object element, bool visible)
{
    void (*set_visible)(Object, bool, float) = (void *)(image + 0x143ad30);
    if (element && !!element[0x78] != visible) set_visible(element, visible, 0);
}

void surge_panel_hide(Object valor_root)
{
    if (image) show(child(locate(valor_root).wheel, private_ids[group_widget]), false);
}

static Object widget(Object parent, int kind, Object donor, int width, int height)
{
    Object existing = child(parent, private_ids[kind]);
    if (existing) return existing;
    Object asset = ref(donor, 0xb8);
    if (kind != group_widget && !asset) return NULL;
    static const unsigned types[] = {0x22194f0, 0x2217080, 0x22167d0};
    Object (*construct)(Object) = (void *)(image + 0x2034a0);
    Object (*attach)(Object, Object) = (void *)(image + 0x1447360);
    void (*release)(Object) = (void *)(image + 0x2084c0);
    Object cfg = construct(image + types[kind]);
    if (!cfg) return NULL;
    InterlockedIncrement((volatile LONG *)(cfg + 0x18));
    memcpy(cfg + 8, private_ids[kind], 16);
    cfg[0x20] = upper_left;
    cfg[0x60] = kind != group_widget;
    cfg[0xa8] = true;
    *(int *)(cfg + 0x50) = width;
    *(int *)(cfg + 0x54) = height;
    *(float *)(cfg + 0x58) = *(float *)(cfg + 0x5c) = 0;
    if (asset) {
        Object prior = ref(cfg, 0xb8);
        InterlockedIncrement((volatile LONG *)(asset + 0x18));
        *(Object *)(cfg + 0xb8) = asset;
        if (prior) release(prior);
        memcpy(cfg + 0x80, donor + 0x80, sizeof(float) * 4);
    }
    if (kind == background_widget) {
        *(int *)(cfg + 0xb0) = stretch;
        *(float *)(cfg + 0x8c) = 0.86f;
    }
    if (kind == text_widget) {
        *(float *)(cfg + 0x40) = *(float *)(cfg + 0x44) = padding;
        *(int *)(cfg + 0xc8) = wrap_height;
    }
    Object element = attach(parent, cfg);
    release(cfg);
    return element;
}

static char *compose(bool expanded, const char *queued, const char *heading, const char *body)
{
    const char *rows[] = {queued, expanded ? heading : NULL, expanded ? body : NULL};
    size_t size = 1;
    for (size_t i = 0; i < ARRAYSIZE(rows); ++i) {
        if (!rows[i] || !*rows[i]) continue;
        size_t n = strlen(rows[i]);
        if (size > SIZE_MAX - 2 || n > SIZE_MAX - size - 2) return NULL;
        size += n + 2;
    }
    char *text = malloc(size);
    if (!text) return NULL;
    char *end = text;
    for (size_t i = 0; i < ARRAYSIZE(rows); ++i) {
        if (!rows[i] || !*rows[i]) continue;
        if (end != text) { *end++ = '\n'; if (i == 1) *end++ = '\n'; }
        size_t n = strlen(rows[i]);
        memcpy(end, rows[i], n);
        end += n;
    }
    *end = 0;
    return text;
}

static bool set_copy(Object element, const char *text)
{
    void (*make_string)(char **, const char *) = (void *)(image + 0x107750);
    void (*release_string)(char **) = (void *)(image + 0x107850);
    bool (*set_text)(Object, char **) = (void *)(image + 0x1441090);
    char *value = NULL;
    make_string(&value, text);
    if (!value) return false;
    set_text(element, &value); /* false also means that the text already matched. */
    release_string(&value);
    return true;
}

static PanelBox panel_box(Size frame, float width, float text_height)
{
    PanelBox box = {40, 96, {width, ceilf(text_height) + padding * 2}};
    box.top = fminf(box.top, fmaxf(16, frame.height - 24 - box.size.height));
    return box;
}

static void set_font_size(Object text, int size)
{
    /* HUDText's per-instance font size. The stock initializer obtains it
       from the style's language and accessibility overrides at 14414f9.
       Refresh only this label's native word wrapping and measured height. */
    void (*layout)(Object) = (void *)(image + 0x1441810);
    void (*measure)(Object) = (void *)(image + 0x14416c0);
    *(int *)(text + 0x248) = size;
    layout(text);
    measure(text);
}

static void fit_height(Object label, int font, float available, Size *measured,
                       void (*set_font)(Object, int), Size *(*size_of)(Object, Size *))
{
    if (measured->height <= available || font < 2 || font > 128) return;
    int low = 1, high = font - 1, best = 1, applied = font;
    while (low <= high) {
        applied = low + (high - low) / 2;
        set_font(label, applied);
        size_of(label, measured);
        if (measured->height <= available) {
            best = applied;
            low = applied + 1;
        } else high = applied - 1;
    }
    if (applied != best) { set_font(label, best); size_of(label, measured); }
}

bool surge_panel_update(Object module, Object valor_root, Object title, bool expanded,
                        const char *queued, const char *heading, const char *body)
{
    if (!module) return false;
    image = module;
    if ((!queued || !*queued) && (!expanded || ((!heading || !*heading) && (!body || !*body)))) {
        surge_panel_hide(valor_root);
        return true;
    }
    PanelHost host = locate(valor_root);
    if (!host.wheel) return false;
    Object group = widget(host.wheel, group_widget, NULL, 0, 0);
    if (!group) return false;
    Object backdrop = child(child(host.weapon_panel, info_id), background_id);
    Object title_cfg = ref(title, 0x28);
    Object plane = widget(group, background_widget, ref(backdrop, 0x28), 320, 40);
    Object label = plane && title_cfg && ref(title_cfg, 0) == image + 0x19961c0 ?
                   widget(group, text_widget, title_cfg, 296, 20) : NULL;
    if (!label) { show(group, false); return false; }

    /* 143b370(false) returns each element's upper-left position in the same
       coordinate system, including nested anchor offsets. Keep our group inside
       the wheel's visibility branch while aligning it to the screen frame. */
    Size *(*size_of)(Object, Size *) = (void *)(image + 0x143b530);
    float *(*position)(Object, float *, bool) = (void *)(image + 0x143b370);
    void (*set_image_size)(Object, const Size *) = (void *)(image + 0x143e8d0);
    void (*set_text_size)(Object, const Size *) = (void *)(image + 0x1441100);
    Size frame, measured;
    _Alignas(16) float wheel_pos[4], frame_pos[4];
    size_of(host.frame, &frame);
    position(host.wheel, wheel_pos, false);
    position(host.frame, frame_pos, false);
    float origin_x = frame_pos[0] - wheel_pos[0], origin_y = frame_pos[1] - wheel_pos[1];
    if (!isfinite(origin_x) || !isfinite(origin_y) || !isfinite(frame.width) || !isfinite(frame.height) ||
        frame.width < 320 || frame.height < 240) { show(group, false); return false; }
    /* The second radial's center is 720 units left of the weapon wheel. */
    float width = fminf(320.0f, frame.width - 80.0f);
    Size body_size = {width - padding * 2, 20};
    if (*(float *)(label + 0x240) != body_size.width) set_text_size(label, &body_size);
    int font_size = *(int *)(title + 0x248);
    if (font_size > 0 && font_size <= 128 && font_size != *(int *)(label + 0x248))
        set_font_size(label, font_size);
    char *copy = compose(expanded, queued, heading, body);
    bool painted = copy && set_copy(label, copy);
    free(copy);
    if (!painted) { show(group, false); return false; }
    size_of(label, &measured);
    /* Normal and large stock sizes have the full column. Reflow exceptionally
       tall translations using the existing font before moving any text out of
       view. The next update restores the player's requested size first. */
    fit_height(label, font_size, frame.height - 40 - padding * 2, &measured, set_font_size, size_of);
    if (!isfinite(measured.height) || measured.height <= 0) { show(group, false); return false; }
    PanelBox box = panel_box(frame, width, measured.height);
    float left = origin_x + box.left, top = origin_y + box.top;
    if (*(float *)(group + 0xe0) != left || *(float *)(group + 0xe4) != top) {
        *(float *)(group + 0xe0) = left;
        *(float *)(group + 0xe4) = top;
        group[0xc0] = 1; /* HUDElement's native transform-dirty method, 142a850. */
    }
    if (!expanded) {
        float ink_width = *(float *)(label + 0x1a8); /* Native layout's measured text width. */
        if (isfinite(ink_width) && ink_width > 0)
            box.size.width = fminf(width, ceilf(ink_width) + padding * 2);
    }
    set_image_size(plane, &box.size);
    show(group, true);
    return true;
}
