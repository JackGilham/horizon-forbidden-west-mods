#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <string.h>
#include "SurgeRow.h"

typedef unsigned char *Widget;
typedef struct { float x, y; } Pair;
typedef struct { float left, top, width, height; } Box;
typedef struct { Box box; int side, columns; float pitch, top_padding; Pair caption; } Layout;
enum { row, backdrop, tiles, cell, tick_short, queue, tick_long };
enum { group_type = 0x22194f0, image_type = 0x2217080, text_type = 0x22167d0 };
enum { gap = 4, inset = 4 };

static const BYTE valor_id[] = {0xbe,0xa8,0x75,0x86,0x96,0x3a,0x4d,0xc6,0xad,0x53,0x36,0x38,0x3c,0x12,0x81,0x16};
static const BYTE wheel_id[] = {0xc9,0x7b,0x04,0xfb,0x0c,0x3d,0x44,0xed,0x86,0xf3,0x3e,0x67,0x02,0xdf,0xaf,0x35};
static const BYTE frame_id[] = {0x09,0x19,0x68,0x9d,0x77,0x28,0x41,0x18,0x88,0xc8,0xba,0xe2,0xa5,0x0e,0x7f,0x48};
static const BYTE info_id[] = {0xf5,0xa8,0xda,0x90,0x52,0xcd,0x45,0x4b,0xb1,0x11,0x1f,0x89,0xd7,0x27,0xbc,0xb3};
static const BYTE brush_id[] = {0x5d,0x86,0x27,0x9a,0x35,0xd9,0x4e,0x05,0xa2,0x44,0x1f,0x71,0xb8,0xe8,0xc3,0x5a};
/* HUDWeaponSelectionLogicResource.OpenSelectedWeaponRarityImageResource:
   open wheel 4254:11 -> regular weapon group 352 -> resident rarity brush 371. */
static const BYTE regular_id[] = {0x43,0xf7,0xac,0xf2,0xe6,0x43,0x4e,0x5a,0xab,0xcb,0xfe,0xf2,0x37,0x46,0x3c,0x9d};
static const BYTE rarity_id[] = {0x57,0x33,0x1d,0x47,0x0c,0xa4,0x44,0x9e,0xb4,0xb8,0x6f,0xca,0xcf,0xdd,0x5f,0x27};
static const BYTE private_prefix[] = {0xee,0xa2,0xc3,0x3f,0xcb,0xa4,0x43,0x18,0x96,0xe7,0x14};
static unsigned int next_generation;
static Widget game;
enum { fixed_text_box = 0 };

static Widget ref(Widget object, size_t offset) { return object ? *(Widget *)(object + offset) : NULL; }
static bool stock(Widget object, const BYTE id[16])
{
    Widget cfg = ref(object, 0x28);
    return cfg && !memcmp(cfg + 8, id, 16);
}

static int child_count(Widget parent)
{
    if (!ref(parent, 0x50)) return 0;
    int count = *(int *)(parent + 0x48);
    return count >= 0 && count <= 1024 ? count : 0;
}

static Widget find_child(Widget parent, const BYTE *stock_id, int kind)
{
    int count = child_count(parent);
    Widget *children = (Widget *)ref(parent, 0x50);
    for (int i = 0; i < count; ++i) {
        Widget cfg = ref(children[i], 0x28);
        if (!cfg) continue;
        if (stock_id ? !memcmp(cfg + 8, stock_id, 16) :
            cfg[19] == kind && !memcmp(cfg + 8, private_prefix, sizeof private_prefix)) return children[i];
    }
    return NULL;
}

/* Group 4254. The equipped strip (515) can be hidden while its grandparent
   (877) and the open wheel (11) are visible, including on an empty save slot. */
static Widget wheel_for(Widget valor)
{
    if (!stock(valor, valor_id)) return NULL;
    Widget wheel = ref(ref(ref(valor, 0x40), 0x40), 0x40);
    return stock(wheel, wheel_id) ? wheel : NULL;
}

Widget surge_row_input_anchor(Widget live_wheel, const SurgeRowView *view)
{
    if (!view || !view->row || !stock(live_wheel, wheel_id) || !live_wheel[0x78]) return NULL;
    Widget current = find_child(live_wheel, NULL, row);
    /* A rebuilt HUD can reuse the exact addresses of its predecessor. Each
       new private row resource records its own generation in its UUID. */
    if (current != view->row || !current[0x78] ||
        *(unsigned int *)(ref(current, 0x28) + 20) != view->generation) return NULL;
    return live_wheel;
}

static void show(Widget element, bool visible)
{
    void (*set_visible)(Widget, bool, float) = (void *)(game + 0x143ad30);
    if (element && !!element[0x78] != visible) set_visible(element, visible, 0);
}

void surge_row_hide(Widget valor)
{
    if (game) show(find_child(wheel_for(valor), NULL, row), false);
}

static void geometry(Widget hud, SurgeRowGeometry *out)
{
    /* The row follows the strip, its ancestors and the native title. Read
       their logical geometry without projecting each widget every HUD tick. */
    Widget ancestor = ref(hud, 0xe8);
    out->visibility = 0;
    for (int i = 0; i < 7; ++i) {
        Widget element = i < 6 ? ancestor : ref(hud, 0xf0);
        if (element) {
            memcpy(out->bounds[i], element + 0x20, sizeof(float) * 2);
            memcpy(out->bounds[i] + 2, element + 0xe0, sizeof(float) * 2);
            if (element[0x78]) out->visibility |= 1u << i;
        } else memset(out->bounds[i], 0, sizeof out->bounds[i]);
        if (i < 5) ancestor = ref(ancestor, 0x40);
    }
}

bool surge_row_layout_changed(Widget hud, const SurgeRowView *view)
{
    if (!hud || !view || !view->count) return false;
    SurgeRowGeometry current;
    geometry(hud, &current);
    return memcmp(&view->geometry, &current, sizeof current) != 0;
}

static void retain_in(Widget cfg, Widget asset)
{
    Widget prior = ref(cfg, 0xb8);
    if (prior == asset) return;
    void (*release)(Widget) = (void *)(game + 0x2084c0);
    InterlockedIncrement((volatile LONG *)(asset + 0x18));
    *(Widget *)(cfg + 0xb8) = asset;
    if (prior) release(prior);
}

static void init_caption(Widget cfg)
{
    /* Native mode 5 decrements font size without a floor (14418f0).
       The queued caption uses a fixed box throughout its lifetime. */
    *(int *)(cfg + 0xc8) = fixed_text_box;
    *(int *)(cfg + 0x50) = 96;
    *(int *)(cfg + 0x54) = 20;
}

static void init_stroke(Widget cfg, int kind)
{
    /* Match the weapon wheel's inventory check: two centre-pivoted strokes
       of the rarity brush, coloured with the equipped inventory tint. */
    bool short_arm = kind == tick_short;
    cfg[0xa1] = 4;
    *(float *)(cfg + 0x98) = *(float *)(cfg + 0x9c) = short_arm ? 44 : -41;
    *(int *)(cfg + 0x50) = short_arm ? 5 : 6;
    *(int *)(cfg + 0x54) = short_arm ? 15 : 23;
    memcpy(cfg + 0x80, (const float[]){0.361f,0.521f,0.168f,1}, 4 * sizeof(float));
    cfg[0x60] = false;
}

static Widget create(Widget parent, int type, int kind, unsigned int index, Widget asset)
{
    if (!parent || (type != group_type && !asset)) return NULL;
    Widget (*construct)(Widget) = (void *)(game + 0x2034a0);
    Widget (*attach)(Widget, Widget) = (void *)(game + 0x1447360);
    void (*release)(Widget) = (void *)(game + 0x2084c0);
    Widget cfg = construct(game + type);
    if (!cfg) return NULL;
    InterlockedIncrement((volatile LONG *)(cfg + 0x18));
    memcpy(cfg + 8, private_prefix, sizeof private_prefix);
    cfg[19] = (BYTE)kind;
    *(unsigned int *)(cfg + 20) = kind == row ? ++next_generation : index;
    cfg[0x20] = 0; /* Upper Left, in logical HUD units. */
    *(int *)(cfg + 0x50) = *(int *)(cfg + 0x54) = 1;
    *(float *)(cfg + 0x58) = *(float *)(cfg + 0x5c) = 0;
    cfg[0x60] = kind != row;
    cfg[0xa8] = true;
    for (int i = 0; i < 4; ++i) ((float *)(cfg + 0x80))[i] = 1;
    if (asset) retain_in(cfg, asset);
    if (type == image_type) *(int *)(cfg + 0xb0) = 3; /* Stretch */
    if (type == text_type) init_caption(cfg);
    if (kind == tick_short || kind == tick_long) init_stroke(cfg, kind);
    Widget result = attach(parent, cfg);
    release(cfg);
    return result;
}

static Widget part(Widget parent, int type, int kind, Widget asset)
{
    Widget current = find_child(parent, NULL, kind);
    return current ? current : create(parent, type, kind, 0, asset);
}

static void place(Widget element, float x, float y)
{
    if (*(float *)(element + 0xe0) == x && *(float *)(element + 0xe4) == y) return;
    *(float *)(element + 0xe0) = x;
    *(float *)(element + 0xe4) = y;
    element[0xc0] = 1;
}

static Box bounds(Widget element)
{
    _Alignas(16) float point[4];
    Pair size;
    float *(*position)(Widget, float *, bool) = (void *)(game + 0x143b370);
    Pair *(*size_of)(Widget, Pair *) = (void *)(game + 0x143b530);
    position(element, point, false);
    size_of(element, &size);
    return (Box){point[0], point[1], size.x, size.y};
}

static bool valid_box(Box b)
{
    return isfinite(b.left) && isfinite(b.top) && isfinite(b.width) && isfinite(b.height) &&
           b.width >= 0 && b.height >= 0;
}

static bool layout(Layout *out, Box frame, Box strip, float title_top, int count, int queued_index, Pair caption)
{
    if (!valid_box(frame) || !valid_box(strip) || !isfinite(title_top) ||
        frame.width < 320 || frame.height < 240 || count <= 0 || count > surge_row_capacity) return false;
    float left = frame.left + 12, top = frame.top + 12;
    float right = fminf(frame.left + frame.width - 12, strip.left + strip.width);
    /* The upper native brush (4254:776/873) extends 20 units above the strip. */
    float bottom = fminf(frame.top + frame.height - 12, fminf(strip.top - 20, title_top) - gap);
    float available = fminf(724, right - left) - inset * 2;
    if (available < 6) return false;
    for (int side = 36; side >= 6; side -= 2) {
        int columns = (int)floorf((available + gap) / (side + gap));
        if (columns <= 0) continue;
        if (columns > count) columns = count;
        int rows = (count + columns - 1) / columns;
        float grid_height = inset * 2 + rows * side + (rows - 1) * gap;
        float spare = bottom - top - grid_height;
        if (spare < 0) continue;
        /* Anchor the icons at the bottom right. A caption can expand the
           backdrop above or to the left without moving a mouse target. */
        float caption_height = fminf(caption.y, floorf(spare / rows));
        if (caption_height < 14 || caption.x <= 0 || caption.x > available) caption_height = 0;
        bool labelled = queued_index >= 0 && queued_index < count && caption_height > 0;
        Pair label = labelled ? (Pair){caption.x, caption_height} : (Pair){0,0};
        float top_padding = labelled && queued_index < columns ? caption_height : 0;
        float height = grid_height + (rows - 1) * caption_height + top_padding;
        float width = inset * 2 + fmaxf(label.x, columns * (side + gap) - gap);
        *out = (Layout){{right - width, bottom - height, width, height}, side, columns,
                        side + gap + caption_height, top_padding, label};
        return true;
    }
    return false;
}

static Pair cell_position(const Layout *l, int i)
{
    int r = i / l->columns;
    float start = l->box.width - inset - (l->columns * (l->side + gap) - gap);
    return (Pair){start + (i % l->columns) * (l->side + gap),
                  inset + l->top_padding + r * l->pitch};
}

static Pair caption_position(const Layout *l, int index)
{
    Pair p = cell_position(l, index);
    float left = p.x + (l->side - l->caption.x) * 0.5f;
    return (Pair){fmaxf(inset, fminf(left, l->box.width - inset - l->caption.x)), p.y - l->caption.y};
}

static void tint_icon(Widget icon, bool equipped, bool hovered)
{
    /* HUDWeaponSelectionLogicResource.StatIncreaseColor and StatDecreaseColor. */
    static const float green[4] = {0.021219019f,0.5394796f,0.17788844f,1};
    static const float red[4] = {1,0.15592644f,0.15592644f,1};
    memcpy(icon + 0x80, equipped ? green : red, sizeof green);
    if (!equipped && !hovered) *(float *)(icon + 0x8c) = 0.84f;
}

static bool label_text(Widget label, const char *text)
{
    const char *current = (const char *)ref(label, 0x140);
    if (current && !strcmp(current, text)) return true;
    void (*make_string)(char **, const char *) = (void *)(game + 0x107750);
    void (*release_string)(char **) = (void *)(game + 0x107850);
    bool (*set_text)(Widget, char **) = (void *)(game + 0x1441090);
    char *value = NULL;
    make_string(&value, text);
    if (!value) return false;
    set_text(label, &value);
    release_string(&value);
    return true;
}

static void set_font(Widget label, int size)
{
    if (size == *(int *)(label + 0x248)) return;
    void (*layout_text)(Widget) = (void *)(game + 0x1441810);
    void (*measure_text)(Widget) = (void *)(game + 0x14416c0);
    *(int *)(label + 0x248) = size;
    layout_text(label);
    measure_text(label);
}

static Pair marker_ink(Widget label)
{
    /* HUDText's fixed mode keeps the box size. Refresh the text layout and
       read its actual ink, as native HUDText does at 14418d1..14418de. */
    void (*measure)(Widget) = (void *)(game + 0x550a90);
    measure(label + 0x1a0);
    return (Pair){*(float *)(label + 0x1a8), *(float *)(label + 0x1ac)};
}

typedef struct {
    void (*resize)(Widget, const Pair *);
    bool (*write)(Widget, const char *);
    void (*font)(Widget, int);
    Pair (*ink)(Widget);
} MarkerText;
typedef struct { unsigned int generation; int preferred; bool fits; } MarkerCache;
static MarkerCache caption_cache;

static bool ink_fits(Pair ink, Pair box)
{
    return ink.x >= 0 && ink.y >= 0 && ink.x <= box.x && ink.y <= box.y;
}

static bool paint_marker(Widget label, const char *text, Pair box, int preferred,
                         unsigned int generation, MarkerCache *cache, const MarkerText *native)
{
    Widget cfg = ref(label, 0x28);
    if (!cfg || *(int *)(cfg + 0xc8) != fixed_text_box || !text || strchr(text, '<') ||
        !(box.x > 0 && box.y > 0)) return false;
    if (preferred < 1 || preferred > 128) preferred = 15;
    bool resized = *(float *)(label + 0x240) != box.x || *(float *)(label + 0x244) != box.y;
    const char *current = (const char *)ref(label, 0x140);
    bool changed = !current || strcmp(current, text);
    if (!resized && !changed && cache->generation == generation && cache->preferred == preferred) return true;
    native->resize(label, &box);
    if (changed && !native->write(label, text)) return false;
    native->font(label, preferred);
    bool fits = ink_fits(native->ink(label), box);
    if (!fits) {
        /* A fixed-size glyph or a narrow box can have no fitting size. Try
           each half-interval once and hide this label if even size 1 fails. */
        int low = 1, high = preferred - 1, best = 0;
        while (low <= high) {
            int size = low + (high - low) / 2;
            native->font(label, size);
            if (ink_fits(native->ink(label), box)) { best = size; low = size + 1; }
            else high = size - 1;
        }
        if (best) { native->font(label, best); fits = true; }
    }
    *cache = (MarkerCache){generation, preferred, fits};
    return true;
}

static int index_of(Widget const *rewards, int count, Widget target)
{
    if (target)
        for (int i = 0; i < count; ++i) if (rewards[i] == target) return i;
    return -1;
}

static bool paint_check(Widget group, Widget texture, const Layout *l, int active,
                        Widget (*get_part)(Widget, int, int, Widget),
                        void (*size_image)(Widget, const Pair *), void (*set_visible)(Widget, bool))
{
    Widget first = get_part(group, image_type, tick_short, texture);
    Widget second = get_part(group, image_type, tick_long, texture);
    if (!first || !second) return false;
    if (active >= 0) {
        Pair p = cell_position(l, active);
        float right = p.x + l->side, bottom = p.y + l->side;
        float scale = fminf(0.68f, l->side / 42.0f);
        Pair short_size = {fmaxf(1, 5 * scale), 15 * scale};
        Pair long_size = {fmaxf(1, 6 * scale), 23 * scale};
        size_image(first, &short_size);
        size_image(second, &long_size);
        /* All row children use upper-left anchoring. Convert the two rotated
           stroke centres to unrotated upper-left positions for the native HUD. */
        place(first, right - 22.5f * scale - short_size.x / 2, bottom - 10.5f * scale - short_size.y / 2);
        place(second, right - 10.5f * scale - long_size.x / 2, bottom - 13.5f * scale - long_size.y / 2);
    }
    set_visible(first, active >= 0);
    set_visible(second, active >= 0);
    return true;
}

static bool draw(Widget hud, Widget valor, Widget title, Widget wheel, Widget frame, Widget group,
                 Widget const *rewards, int count, Widget equipped, Widget queued, const char *queued_label,
                 int hovered, SurgeRowView *view)
{
    Widget weapons = ref(ref(valor, 0x40), 0x40);
    Widget brush = find_child(find_child(weapons, info_id, 0), brush_id, 0);
    Widget paper = part(group, image_type, backdrop, ref(ref(brush, 0x28), 0xb8));
    Widget content = part(group, group_type, tiles, NULL);
    Widget title_cfg = ref(title, 0x28);
    if (!paper || !content || !title_cfg || ref(title_cfg, 0) != game + 0x19961c0) return false;
    Widget style = ref(title_cfg, 0xb8);
    Widget rarity = find_child(find_child(wheel, regular_id, 0), rarity_id, 0);
    Widget pending = part(group, text_type, queue, style);
    if (!pending) return false;
    int active = index_of(rewards, count, equipped);
    int waiting = queued_label && *queued_label ? index_of(rewards, count, queued) : -1;

    Layout l;
    Box owner = bounds(wheel), safe = bounds(frame), strip = bounds(valor);
    float title_top = valor[0x78] && title[0x78] ? bounds(title).top : strip.top;
    int font = *(int *)(title + 0x248);
    if (font < 1 || font > 128) font = 15;
    Pair caption = {fminf(fmaxf(96, font * 7), fminf(240, safe.width - 32)),
                   fminf(50, fmaxf(20, ceilf(font * 1.4f)))};
    if (!valid_box(owner) || !layout(&l, safe, strip, title_top, count, waiting, caption)) return false;
    void (*size_group)(Widget, const Pair *) = (void *)(game + 0x143b4f0);
    void (*size_image)(Widget, const Pair *) = (void *)(game + 0x143e8d0);
    void (*size_text)(Widget, const Pair *) = (void *)(game + 0x1441100);
    void (*set_texture)(Widget, Widget) = (void *)(game + 0x143e940);
    Pair row_size = {l.box.width, l.box.height}, cell_size = {(float)l.side, (float)l.side};
    place(group, l.box.left - owner.left, l.box.top - owner.top);
    size_group(group, &row_size);
    size_group(content, &row_size);
    size_image(paper, &row_size);
    Widget brush_cfg = ref(brush, 0x28);
    if (brush_cfg) memcpy(paper + 0x80, brush_cfg + 0x80, 3 * sizeof(float));
    *(float *)(paper + 0x8c) = 0.83f;

    /* All cells have a stable parent and slot for the lifetime of this row.
       The separate content branch keeps overlays above subsequently added cells. */
    Widget *children = (Widget *)ref(content, 0x50);
    int used = child_count(content);
    if (used > surge_row_capacity) return false;
    for (int i = 0; i < count; ++i) {
        /* Stock Skills (15fcc62..15fcc79) and HUDCombatRewardLogic (144ae0c)
           both use this CombatRewardResource.Icon UITexture. Use the HUD's default image
           only for a resource without artwork. The HUDImage owns its streamer. */
        Widget texture = ref(rewards[i], 0x20);
        if (!texture) texture = ref(ref(ref(hud, 0xa0), 0x28), 0xb8);
        if (!texture) return false;
        Widget icon = i < used ? children[i] : create(content, image_type, cell, (unsigned)i, texture);
        if (!icon) return false;
        Widget cfg = ref(icon, 0x28);
        if (ref(cfg, 0xb8) != texture) {
            set_texture(icon, texture);
            retain_in(cfg, texture);
        }
        Pair p = cell_position(&l, i);
        place(icon, p.x, p.y);
        size_image(icon, &cell_size);
        tint_icon(icon, i == active, i == hovered);
        show(icon, true);
        view->cells[i] = icon;
    }
    for (int i = count; i < used; ++i) show(children[i], false);
    MarkerText marker = {size_text, label_text, set_font, marker_ink};
    unsigned int generation = *(unsigned int *)(ref(group, 0x28) + 20);
    if (!paint_check(group, ref(ref(rarity, 0x28), 0xb8), &l, active, part, size_image, show)) return false;
    if (l.caption.y > 0) {
        Pair p = caption_position(&l, waiting);
        place(pending, p.x, p.y);
        memcpy(pending + 0x80, (const float[]){0.88f,0.60f,1,1}, 4 * sizeof(float));
        view->queued_label_visible = paint_marker(pending, queued_label, l.caption, font, generation,
                                                  &caption_cache, &marker) && caption_cache.fits;
    }
    show(pending, view->queued_label_visible);
    show(group, true);
    view->row = group;
    view->count = count;
    view->generation = generation;
    geometry(hud, &view->geometry);
    return true;
}

bool surge_row_update(Widget module, Widget hud, Widget valor, Widget title, Widget const *rewards,
                      int count, Widget equipped, Widget queued, const char *queued_label, int hovered,
                      SurgeRowView *view)
{
    if (!view) return false;
    view->row = NULL;
    view->count = 0;
    view->queued_label_visible = false;
    if (!module || !hud) return false;
    game = module;
    Widget wheel = wheel_for(valor), frame = ref(ref(wheel, 0x40), 0x40);
    if (!wheel || !stock(frame, frame_id)) return false;
    if (!count) { surge_row_hide(valor); return true; }
    Widget group = part(wheel, group_type, row, NULL);
    if (group && rewards && count > 0 && count <= surge_row_capacity &&
        draw(hud, valor, title, wheel, frame, group, rewards, count,
             equipped, queued, queued_label, hovered, view)) return true;
    show(group, false);
    return false;
}
