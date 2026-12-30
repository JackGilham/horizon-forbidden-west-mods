#pragma once
#include <math.h>

enum { SECTORS = 6, SECTOR_HEIGHT = 102, ICON_RADIUS = 248 };
#include "Surges.h"
static const float outfit_scale = 0.78125f;
static float wheel_size = 1.0f; /* Relative to the original outfit wheel. */
static bool show_valor_effects = true;
/* HUD group 4254 uses these six centres and rotations for the single-ammo
   sectors. All positions are relative to the open weapon wheel's own anchor. */
static const float sector_x[SECTORS] = {0, 204.4f, 204.4f, 0, -204.4f, -204.4f};
static const float sector_y[SECTORS] = {-236,-118,118,236,118,-118};
static const float sector_rotation[SECTORS] = {180,120,60,0,300,240};

static void (*hud_parts)(Object, Object *, Object *);
static Object (*hud_find)(Object, Object);
static Object (*construct)(Object);
static void (*release)(Object);
static Object (*add_child)(Object, Object);
static void (*visible)(Object, bool, float);
static bool (*set_text)(Object, char **);
static void (*make_string)(char **, const char *);
static void (*set_texture)(Object, Object);
static void (*layout_text)(Object), (*resize_text)(Object);
static void (*set_text_box)(Object, const float *);
static void (*set_image_box)(Object, const float *);
static int (*style_font_size)(Object);
static float *(*hud_position)(Object, float *, bool);
static Object (*find_child)(Object, Object);

typedef struct {
    Object stock, manager, config, root, title, category, prompt, pages;
    Object portrait, backdrop, diamonds[MAX_DIAMONDS], weaves[MAX_WEAVES];
    Object weave_divider, skill_divider;
    Object weave_name[MAX_WEAVES], skill_name[MAX_SKILLS], skill_icon[MAX_SKILLS];
    Object base[SECTORS], highlight[SECTORS], icon[SECTORS], fallback[SECTORS];
    Object rarity[SECTORS], arrow[SURGE_SLOTS], outfit_arc[SECTORS], active_arrow, active_arc;
    Object switch_hint, surge_icon[SURGE_SLOTS], surge_brush[SURGE_SLOTS], surge_portrait, effects, queued, check[2];
    bool triple, has_valor;
    int preview, queue_slot, hint_key;
    OutfitDetails details[SECTORS];
    bool has_icon[SECTORS], has_color[SECTORS];
    int detail_slot, title_font, category_font;
    ItemId stock_id;
} WheelHud;
static WheelHud hud;
static ItemId retry_owner;
static ULONGLONG retry_after;

static void release_page_details(void)
{
    for (int i = 0; i < SECTORS; ++i) {
        OutfitDetails *d = &hud.details[i];
        for (int j = 0; j < d->weaves; ++j)
            if (d->weave[j].name) release_string(&d->weave[j].name);
        for (int j = 0; j < d->skills; ++j) {
            if (d->skill[j].name) release_string(&d->skill[j].name);
            if (d->skill[j].icon) release(d->skill[j].icon);
        }
        d->weaves = d->skills = 0;
    }
}

static void label(Object element, const char *text)
{
    char *s = NULL;
    make_string(&s, text);
    if (s) { set_text(element, &s); release_string(&s); }
}

#include "../WheelWidget.h"

static const BYTE widget_prefix[15] = {0xb4,0x17,0xf9,0x62,0x61,0xc5,0x4b,0x41,0x90,0xc3,0x83,0xa1,0x5b,0xbd,0x6b};

static enum DetailMode read_detail_mode(const wchar_t *key)
{
    wchar_t value[32];
    if (read_setting_text(L"OutfitWheel.ini",L"Display",key,value,ARRAYSIZE(value))) {
        if (!_wcsicmp(value,L"None")) return DETAILS_NONE;
        if (!_wcsicmp(value,L"Icons only") || !_wcsicmp(value,L"IconsOnly")) return DETAILS_ICONS;
    }
    return DETAILS_FULL;
}

static void load_wheel_display(void)
{
    float percent = read_finite_setting(L"OutfitWheel.ini", L"Display", L"ScalePercent", 100);
    wheel_size = percent >= 50 && percent <= 150 ? percent / 100.0f : 1.0f;
    weave_display = read_detail_mode(L"OutfitWeaves");
    skill_display = read_detail_mode(L"OutfitSkills");
    show_valor_effects = read_finite_setting(L"OutfitWheel.ini",L"Display",L"ValorSurgeEffects",1) != 0;
}

static int scaled_pixels(float size)
{
    return (int)lroundf(size * wheel_size);
}

static Object widget(Object group, BYTE id, int type, Object donor, float x, float y,
                     float width, float height, float rotation, enum WidgetLayout layout)
{
    return wheel_widget(widget_prefix, group, id, type, donor, x*wheel_size, y*wheel_size,
                        scaled_pixels(width), scaled_pixels(height), rotation, layout);
}

/* The painted ring runs from about 198 to 298 in the stock HUD. Its
   midpoint is farther out than the rectangular sector images' anchors.
   Outfits use the middle of each three-position sector. */
static void ring_position(int slot, float radius, float *x, float *y)
{
    float angle = (slot-1)*(3.14159265f/9);
    *x = sinf(angle)*radius*outfit_scale;
    *y = -cosf(angle)*radius*outfit_scale;
}

/* Skills menu 71865, focused skill_category_* cluster brushes in wheel order.
   MenuStyle stores sRGB bytes, the HUD takes linear RGBA. */
static const float tree_color[SECTORS][4] = {
    {0.21952620f,0.08021982f,0.07421357f,1}, /* Warrior        #81504D */
    {0.11953843f,0.10702310f,0.25818285f,1}, /* Trapper        #615C8B */
    {0.40197778f,0.17144110f,0.05286065f,1}, /* Hunter         #AA7341 */
    {0.09084171f,0.20507874f,0.15592646f,1}, /* Survivor       #557D6E */
    {0.25015828f,0.07618538f,0.12477182f,1}, /* Infiltrator    #894E63 */
    {0.09084171f,0.14995979f,0.20507874f,1}  /* Machine Master #556C7D */
};

enum { OUTFIT_ARC_ID = 29, SURGE_ICON_ID = 95, SURGE_BRUSH_ID = 119, ARROW_ID = SURGE_BRUSH_ID + SURGE_SLOTS };

/* HUDWeaponSelectionLogicResource 20156:15730. SelectionArrow (4254:450)
   is separate from the six curved sector highlights. Its AutoSize texture
   is 80 x 17. Use fixed rotations so no live weapon widget is modified. */
static void attach_arrows(Object group, Object config, Object slots, Object base)
{
    Object arrow = ref_at(config,0x298);
    float radius = *(float *)(config+0x350);
    if (!arrow || ref_at(arrow,0) != ref_at(base,0) || !ref_at(arrow,0xb8) ||
        !(radius > 0 && radius < 236)) return;
    /* Draw the curved base under the unchanged pointer. Stock sectors run
       counterclockwise and each has its own transform, including a bottom flip. */
    if (outfits_enabled) {
        for (int i = 0; i < SECTORS; ++i) {
            Object arc = ref_at(slots + ((SECTORS-i)%SECTORS)*0xa8,0x40);
            if (!arc || ref_at(arc,0) != ref_at(base,0) || !ref_at(arc,0xb8)) continue;
            hud.outfit_arc[i] = widget(group,OUTFIT_ARC_ID+i,IMAGE_TYPE,arc,
                                       *(float *)(arc+0x40)*outfit_scale,*(float *)(arc+0x44)*outfit_scale,
                                       170,33,*(float *)(arc+0x98),COPY_IMAGE_FLIPS);
        }
    }
    for (int i = 0; i < SURGE_SLOTS; ++i) {
        /* Each outfit shares the middle position of a three-surge sector. */
        if (!hud.has_valor && i%PER_TREE != 1) continue;
        float x,y;
        ring_position(i,radius,&x,&y);
        hud.arrow[i] = widget(group,ARROW_ID+i,IMAGE_TYPE,arrow,x,y,80*outfit_scale,17*outfit_scale,
                              20.0f*(1-i),COPY_IMAGE_FLIPS);
    }
}

static void switch_image(Object *active, Object next)
{
    if (*active == next) return;
    if (*active) visible(*active,false,0);
    if (next) visible(next,true,0);
    *active = next;
}

static void show_arrow(Object arrow, Object arc)
{
    /* A category change can keep the same arrowhead but change its base. */
    switch_image(&hud.active_arc,arrow ? arc : NULL);
    switch_image(&hud.active_arrow,arrow);
}

static bool attach_surges(Object group, Object slots, Object name, Object subtitle, Object brush)
{
    Object triple = ref_at(slots,0), selected = ref_at(slots,0x20);
    if (!triple || !selected || !ref_at(triple,0xb8) || !ref_at(selected,0xb8)) return false;
    for (int i = 0; i < SURGE_SLOTS; ++i) {
        float x,y;
        ring_position(i,ICON_RADIUS,&x,&y);
        hud.surge_brush[i] = widget(group,SURGE_BRUSH_ID+i,IMAGE_TYPE,brush,x,y,40,60,0,COPY_IMAGE_FLIPS);
        if (!hud.surge_brush[i]) return false;
        memcpy(hud.surge_brush[i]+0x80,tree_color[i/PER_TREE],sizeof tree_color[0]);
        hud.surge_icon[i] = widget(group,SURGE_ICON_ID+i,IMAGE_TYPE,triple,x,y,46,46,0,FIXED_BOX);
        if (!hud.surge_icon[i]) return false;
    }
    hud.surge_portrait = widget(group,113,IMAGE_TYPE,triple,0,-84,58,58,0,FIXED_BOX);
    hud.effects = widget(group,114,TEXT_TYPE,subtitle,0,260,460,0,0,WRAP_TEXT);
    hud.queued = widget(group,115,TEXT_TYPE,subtitle,0,30,224,26,0,MEASURE_TEXT);
    hud.switch_hint = widget(group,116,TEXT_TYPE,name,0,-259,360,36,0,FIXED_BOX);
    hud.check[0] = widget(group,117,IMAGE_TYPE,brush,0,0,4,11,44,FIXED_BOX);
    hud.check[1] = widget(group,118,IMAGE_TYPE,brush,0,0,5,17,-41,FIXED_BOX);
    if (!hud.surge_portrait || !hud.effects || !hud.queued || !hud.switch_hint ||
        !hud.check[0] || !hud.check[1]) return false;
    for (int i = 0; i < 2; ++i)
        memcpy(hud.check[i]+0x80,(float[]){0.361f,0.521f,0.168f,1},16);
    memcpy(hud.queued+0x80,(float[]){1,0.74f,0.19f,1},16);
    return true;
}

/* A rebuilt HUD can reuse arrows and Valor children even if their
   templates are no longer available. Clear them before the first paint. */
static void hide_optional_widgets(Object group)
{
    int count = *(int *)(group+0x48);
    Object *children = (Object *)ref_at(group,0x50);
    if (!children || count > 1024) return;
    for (int i = 0; i < count; ++i) {
        Object cfg = children[i] ? ref_at(children[i],0x28) : NULL;
        if (!cfg) continue;
        int id = cfg[23];
        if (((id >= OUTFIT_ARC_ID && id < OUTFIT_ARC_ID+SECTORS) ||
             (id >= SURGE_ICON_ID && id < ARROW_ID+SURGE_SLOTS)) &&
            !memcmp(cfg+8,widget_prefix,sizeof widget_prefix))
            visible(children[i],false,0);
    }
}

static bool attach_hud(Object controller, bool *rebuilt)
{
    Object manager = NULL, config = NULL;
    hud_parts(controller, &manager, &config);
    if (!manager || !config || !ref_at(config, 0x70)) return false;
    Object stock = hud_find(manager, ref_at(config, 0x70));
    if (!stock) return false;
    if (hud.stock == stock && same_id(&hud.stock_id, stock+8) && hud.root &&
        hud.manager == manager && hud.config == config)
        return true;
    ULONGLONG now = GetTickCount64();
    if (now < retry_after && same_id(&retry_owner,stock+8)) return false;
    memcpy(&retry_owner,stock+8,sizeof retry_owner);
    retry_after = now + 500;

    *rebuilt = true;
    release_page_details();
    hud = (WheelHud){0};
    /* The top sector reaches half its height beyond its centre. Keep that
       visual radius separate from the more generous mouse hit margin. */
    float radius = -sector_y[0] * outfit_scale + SECTOR_HEIGHT * 0.5f;
    float centre_x = -632.0f - radius * (wheel_size - 1.0f);
    Object group = wheel_widget(widget_prefix,stock,0,GROUP_TYPE,NULL,centre_x,0,0,0,0,FIXED_BOX);
    if (!group) return false;
    visible(group, false, 0);
    Object slots = ref_at(config, 0x290);
    if (!slots || *(int *)(config+0x288) != SECTORS) return false;
    Object base = ref_at(slots, 0x10), selection = ref_at(slots, 0x30);
    if (!base || !selection || !ref_at(base,0xb8) || !ref_at(selection,0xb8)) return false;
    Object name = ref_at(config, 0xf8), brush = ref_at(config,0xf0);
    /* The stock vertical and horizontal dividers share the same brush
       texture. Copy its tint and opacity, and lay it horizontally here. */
    Object divider = ref_at(config,0x188);
    if (divider && base && ref_at(divider,0) == ref_at(base,0)) {
        hud.weave_divider = widget(group,93,IMAGE_TYPE,divider,0,21.5f,164,2,0,FIXED_BOX);
        hud.skill_divider = widget(group,94,IMAGE_TYPE,divider,0,237.5f,220,2,0,FIXED_BOX);
    }
    for (int i = 0; i < SECTORS; ++i) {
        float x = sector_x[i]*outfit_scale, y = sector_y[i]*outfit_scale, r = sector_rotation[i];
        hud.base[i] = widget(group, 1+i, IMAGE_TYPE, base, x,y,232,SECTOR_HEIGHT,r,COPY_IMAGE_FLIPS);
        hud.highlight[i] = widget(group, 7+i, IMAGE_TYPE, selection, x,y,232,SECTOR_HEIGHT,r,COPY_IMAGE_FLIPS);
        ring_position(i*PER_TREE+1,ICON_RADIUS,&x,&y);
        hud.rarity[i] = widget(group, 35+i, IMAGE_TYPE, brush, x,y,50,97,0,COPY_IMAGE_FLIPS);
        hud.icon[i] = widget(group, 13+i, IMAGE_TYPE, base, x,y,103,73,0,FIXED_BOX);
        hud.fallback[i] = widget(group, 19+i, TEXT_TYPE, name, x,y,120,40,0,TRUNCATE_TEXT);
        if (!hud.base[i] || !hud.highlight[i] || !hud.icon[i] || !hud.fallback[i] || !hud.rarity[i]) return false;
    }
    hud.backdrop = widget(group, 53, IMAGE_TYPE, brush, 0,-85,42,70,0,COPY_IMAGE_FLIPS);
    hud.portrait = widget(group, 54, IMAGE_TYPE, base, 0,-85,93,66,0,FIXED_BOX);
    hud.title = widget(group, 25, TEXT_TYPE, name, 0,-38,222,35,0,MEASURE_TEXT);
    Object subtitle = ref_at(config,0x160); /* The centered weapon technique name. */
    if (!subtitle) subtitle = name;
    hud.category = widget(group, 28, TEXT_TYPE, subtitle, 0,-15,206,30,0,MEASURE_TEXT);
    hud.prompt = widget(group, 26, TEXT_TYPE, name, 0,96,84,32,0,FIXED_BOX);
    hud.pages = widget(group, 27, TEXT_TYPE, name, 0,96,118,32,0,FIXED_BOX);
    for (int i = 0; i < MAX_DIAMONDS; ++i)
        hud.diamonds[i] = widget(group, 55+i, IMAGE_TYPE, ref_at(config,0x238), 0,10,16,16,0,FIXED_BOX);
    for (int i = 0; i < MAX_WEAVES; ++i) {
        hud.weaves[i] = widget(group, 55+MAX_DIAMONDS+i, IMAGE_TYPE, ref_at(config,0x198), 0,0,16,16,0,FIXED_BOX);
        hud.weave_name[i] = widget(group, 75+i, TEXT_TYPE, subtitle, 0,0,210,0,0,WRAP_TEXT);
    }
    for (int i = 0; i < MAX_SKILLS; ++i) {
        hud.skill_icon[i] = widget(group, 81+i, IMAGE_TYPE, base, 0,0,26,26,0,FIXED_BOX);
        hud.skill_name[i] = widget(group, 87+i, TEXT_TYPE, subtitle, 0,0,190,0,0,WRAP_TEXT);
    }
    if (!hud.title || !hud.category || !hud.prompt || !hud.pages) return false;
    if (valor_enabled) {
        hud.has_valor = attach_surges(group,slots,name,subtitle,brush);
        if (!hud.has_valor) {
            write_mod_status("\r\nCould not attach Valor widgets to this wheel.",TRUE);
            if (!outfits_enabled) return false;
        }
    }
    attach_arrows(group,config,slots,base);
    hide_optional_widgets(group);
    hud.triple = ref_at(ref_at(hud.base[0],0x28),0xb8) != ref_at(base,0xb8) ||
                 ref_at(ref_at(hud.highlight[0],0x28),0xb8) != ref_at(selection,0xb8);
    hud.title_font = *(int *)(hud.title+0x248);
    hud.category_font = *(int *)(hud.category+0x248);
    hud.stock = stock;
    memcpy(&hud.stock_id, stock+8, sizeof hud.stock_id);
    hud.manager = manager;
    hud.config = config;
    hud.root = group;
    retry_after = 0;
    return true;
}

static void set_font_size(Object element, int font)
{
    if (font <= 0 || *(int *)(element+0x248) == font) return;
    *(int *)(element+0x248) = font;
    layout_text(element);
    resize_text(element);
}

static void refresh_fonts(void)
{
    /* Refresh the language/accessibility size whenever the wheel opens. */
    hud.title_font = scaled_pixels(style_font_size(ref_at(ref_at(hud.title,0x28),0xb8)));
    hud.category_font = scaled_pixels(style_font_size(ref_at(ref_at(hud.category,0x28),0xb8)));
    if (wheel_size != 1.0f) {
        set_font_size(hud.prompt,hud.title_font);
        set_font_size(hud.pages,hud.title_font);
    }
    if (hud.switch_hint) set_font_size(hud.switch_hint,hud.category_font);
}

static void paint_page(const OutfitList *list, const Wardrobe *w, int page)
{
    /* The weapon wheel's rarity brush takes its RGB from the active economy
       settings. Preserve its own opacity, as in the stock wheel (147028c). */
    Object manager = ref_at(game,0x8983150);
    Object settings = manager ? ref_at(manager,0x1c0) : NULL;
    Object palette = settings ? ref_at(settings,0) : NULL;
    refresh_fonts();
    hud.detail_slot = -2;
    release_page_details();
    for (int i = 0; i < SECTORS; ++i) {
        int index = page * SECTORS + i;
        Object tex = NULL;
        hud.details[i] = (OutfitDetails){0};
        if (w && index < list->count) {
            Object item = resolve_outfit(w, &list->items[index]);
            if (item) {
                tex = item_icon(item);
                OutfitDetails *details = &hud.details[i];
                read_instance_details(item,details);
                if (skill_display != DETAILS_NONE) outfit_skills(item_resource(item),details);
                for (int j = 0; j < details->skills; ++j) {
                    Object icon = details->skill[j].icon;
                    if (icon) InterlockedIncrement((volatile LONG *)(icon+0x18));
                }
            }
        }
        hud.has_icon[i] = tex != NULL;
        if (tex) {
            retain_in(ref_at(hud.icon[i],0x28),0xb8,tex);
            set_texture(hud.icon[i],tex);
        }
        bool fallback = !tex && index < list->count;
        if (fallback) {
            if (wheel_size != 1.0f) set_font_size(hud.fallback[i],hud.title_font);
            label(hud.fallback[i], list->items[index].name);
        }
        visible(hud.icon[i], tex != NULL, 0);
        visible(hud.fallback[i], fallback, 0);
        bool tinted = index < list->count && list->items[index].rarity <= 6 && palette;
        hud.has_color[i] = tinted;
        if (tinted) {
            memcpy(hud.rarity[i]+0x80,palette+0x40+16*list->items[index].rarity,3*sizeof(float));
            *(float *)(hud.rarity[i]+0x8c) = *(float *)(ref_at(hud.rarity[i],0x28)+0x8c);
        }
        visible(hud.rarity[i], tinted, 0);
    }
}

static void move_x(Object element, float x)
{
    x *= wheel_size;
    if (*(float *)(element+0xe0) == x) return;
    *(float *)(element+0xe0) = x;
    element[0xc0] = 1;
}

static void place(Object element, float x, float y)
{
    move_x(element,x);
    y *= wheel_size;
    if (*(float *)(element+0xe4) != y) {
        *(float *)(element+0xe4) = y;
        element[0xc0] = 1;
    }
}

typedef struct {
    Object name, icon;
    float icon_size, gap, width, height;
} DetailCell;

/* The stock technique name uses WordWrapAutoSize. The requested width and
   the resulting ink bounds are separate. Recompute even when only the box
   changed (SetText skips a repeated string). All layout below uses 100% units. */
static void measure_cell(DetailCell *cell, float width)
{
    float prefix = cell->icon ? cell->icon_size + cell->gap : 0;
    float box[] = {fmaxf(1,floorf((width-prefix)*wheel_size)),0};
    if (*(float *)(cell->name+0x240) != box[0]) {
        set_text_box(cell->name,box);
        /* The setter invokes the HUDText layout through its size-changed method. */
        resize_text(cell->name);
    }
    cell->width = prefix + *(float *)(cell->name+0x20)/wheel_size;
    cell->height = fmaxf(cell->icon ? cell->icon_size : 0,*(float *)(cell->name+0x24)/wheel_size);
}

static void place_cell(const DetailCell *cell, float left, float y)
{
    if (cell->icon) {
        place(cell->icon,left+cell->icon_size/2,y);
        left += cell->icon_size+cell->gap;
    }
    place(cell->name,left+*(float *)(cell->name+0x20)/(2*wheel_size),y);
}

typedef struct { float left, right, bottom; } FooterBounds;

static FooterBounds footer_bounds(void)
{
    FooterBounds bounds = {-230,230,INFINITY};
    Object outer = ref_at(hud.manager,0x1c0), tree = ref_at(hud.manager,0x1f0);
    Object cfg = outer ? ref_at(outer,0x28) : NULL;
    Object frame = tree && cfg ? find_child(tree,cfg) : NULL;
    if (!frame) return bounds;
    _Alignas(16) float origin[4], wheel[4];
    hud_position(frame,origin,false);
    hud_position(hud.root,wheel,false);
    float left = (origin[0]-wheel[0])/wheel_size;
    float top = (origin[1]-wheel[1])/wheel_size;
    float right = left + *(float *)(frame+0x20)/wheel_size;
    float bottom = top + *(float *)(frame+0x24)/wheel_size;
    if (isfinite(left) && isfinite(right) && right > 0 && left < 0) {
        bounds.left = fmaxf(bounds.left,left+4);
        bounds.right = fminf(bounds.right,right-4);
    }
    if (isfinite(bottom)) bounds.bottom = bottom-4;
    return bounds;
}

/* Short entries share a row. Give a long name the whole row first; when
   vertical space is tight, wrap neighbours into columns if this saves height. */
static bool place_footer(DetailCell *cells, int count, int weaves, FooterBounds bounds, bool compact)
{
    float width = bounds.right-bounds.left, top = 241, gap = compact ? 6 : 16;
    bool fits = true;
    for (int i = 0; i < count; ) {
        /* Icon-only skills share one centred row after any long weave names. */
        if (!cells[i].name) {
            float size = cells[i].icon_size, step = size + (compact ? 4 : 8);
            float span = (count-i-1)*step;
            float x = (bounds.left+bounds.right-span)/2;
            for (; i < count; ++i, x += step) place(cells[i].icon,x,top+size/2);
            return fits && span+size <= width && top+size <= bounds.bottom;
        }
        DetailCell *a = &cells[i++];
        measure_cell(a,width);
        DetailCell *b = i < count && i != weaves ? &cells[i] : NULL;
        if (b) {
            measure_cell(b,width);
            if (a->width+gap+b->width > width && compact) {
                float stacked = a->height+b->height+2;
                float half = (width-gap)/2;
                float first = half + fmaxf(0,half-b->width) - fmaxf(0,half-a->width);
                measure_cell(a,first);
                measure_cell(b,width-gap-first);
                if (fmaxf(a->height,b->height) > stacked || a->width+gap+b->width > width+0.01f) {
                    measure_cell(a,width);
                    b = NULL;
                }
            } else if (a->width+gap+b->width > width) b = NULL;
        }
        float row_width = a->width + (b ? gap+b->width : 0);
        if (row_width > width+0.01f) fits = false;
        float height = b ? fmaxf(a->height,b->height) : a->height;
        float left = bounds.left+(width-row_width)/2;
        place_cell(a,left,top+height/2);
        if (b) { place_cell(b,left+a->width+gap,top+height/2); ++i; }
        top += height + (compact ? 2 : 4);
    }
    return fits && top-(compact ? 2 : 4) <= bounds.bottom;
}

static float detail_icon_size(Object icon, float factor)
{
    int original = *(int *)(ref_at(icon,0x28)+0x50);
    float size = fmaxf(1,roundf(original*factor));
    if (*(float *)(icon+0x20) != size || *(float *)(icon+0x24) != size) {
        float box[] = {size,size};
        set_image_box(icon,box);
    }
    return size/wheel_size;
}

static void footer_font(DetailCell *cells, int count, int font)
{
    for (int i = 0; i < count; ++i) {
        if (cells[i].name) set_font_size(cells[i].name,font);
        if (cells[i].icon) cells[i].icon_size = detail_icon_size(cells[i].icon,(float)font/hud.category_font);
    }
}

static void paint_footer(DetailCell *cells, int count, int overflow)
{
    FooterBounds bounds = footer_bounds();
    if (place_footer(cells,count,overflow,bounds,false) ||
        place_footer(cells,count,overflow,bounds,true)) return;

    /* A dense footer can exhaust the viewport even with wrapping. Keep all
       names and fit the block at a common size, including its icons. */
    int low = 1, high = hud.category_font-1;
    while (low < high) {
        int font = low+(high-low+1)/2;
        footer_font(cells,count,font);
        if (place_footer(cells,count,overflow,bounds,true)) low = font;
        else high = font-1;
    }
    if (hud.category_font > 1) {
        footer_font(cells,count,low);
        place_footer(cells,count,overflow,bounds,true);
    }
}

static void add_skills_to_footer(const OutfitDetails *d, DetailCell *cells, int *count)
{
    for (int i = 0; i < MAX_SKILLS; ++i) {
        Object name = hud.skill_name[i], icon = hud.skill_icon[i];
        bool text = i < d->skills && skill_display == DETAILS_FULL && name;
        bool image = i < d->skills && icon && d->skill[i].icon && (text || skill_display == DETAILS_ICONS);
        if (text) {
            const OutfitSkill *skill = &d->skill[i];
            char local[256];
            size_t size = strlen(skill->name)+16;
            char *line = size <= sizeof local ? local : malloc(size);
            if (line) snprintf(line,size,"+%d   %s",skill->rank,skill->name);
            set_font_size(name,hud.category_font);
            label(name,line ? line : skill->name);
            if (line != local) free(line);
        }
        if (text || image)
            cells[(*count)++] = (DetailCell){.name=text ? name : NULL,.icon=image ? icon : NULL,
                .icon_size=image ? detail_icon_size(icon,1) : 0,.gap=4};
        if (image) set_texture(icon,d->skill[i].icon);
        if (icon) visible(icon,image,0);
        if (name) visible(name,text,0);
    }
}

static void paint_detail_icons(int slot)
{
    if (slot == hud.detail_slot) return;
    hud.detail_slot = slot;
    bool portrait = slot >= 0 && hud.has_icon[slot];
    if (hud.portrait) {
        if (portrait) set_texture(hud.portrait,ref_at(ref_at(hud.icon[slot],0x28),0xb8));
        visible(hud.portrait,portrait,0);
    }
    if (hud.backdrop) {
        bool colored = portrait && hud.has_color[slot];
        if (colored) memcpy(hud.backdrop+0x80,hud.rarity[slot]+0x80,16);
        visible(hud.backdrop,colored,0);
    }
    static const OutfitDetails empty;
    const OutfitDetails *d = slot >= 0 ? &hud.details[slot] : &empty;
    int upgrades = d->upgrades, sockets = d->weaves;
    int named = 0;
    for (int i = 0; i < sockets; ++i)
        if (d->weave[i].name && *d->weave[i].name && hud.weave_name[i]) ++named;
    int compact = sockets-named;
    float first_width = upgrades ? 16 + (upgrades-1)*17 : 0;
    float second_width = compact ? 16 + (compact-1)*15 : 0;
    float gap = upgrades && compact ? 12 : 0;
    float x = 8 - (first_width + gap + second_width)/2;
    for (int i = 0; i < MAX_DIAMONDS; ++i) {
        Object icon = hud.diamonds[i];
        if (!icon) continue;
        Object donor = ref_at(hud.config,0x238);
        Object texture = i < d->completed ? ref_at(hud.config,0x248) : ref_at(donor,0xb8);
        if (i < upgrades && texture) {
            move_x(icon,x+i*17);
            set_texture(icon,texture);
        }
        visible(icon,i < upgrades && texture,0);
    }
    x += first_width+gap;
    DetailCell footer[MAX_WEAVES+MAX_SKILLS];
    int count = 0;
    float top = 25;
    Object weave_texture = ref_at(hud.config,0x1b0);
    for (int i = 0; i < MAX_WEAVES; ++i) {
        Object icon = hud.weaves[i], name = hud.weave_name[i];
        bool show_name = i < sockets && d->weave[i].name && *d->weave[i].name && name;
        int grade = d->weave[i].grade;
        float size = i < sockets && icon && weave_texture ? detail_icon_size(icon,1) : 0;
        if (show_name) {
            DetailCell cell = {.name=name,.icon=weave_texture ? icon : NULL,.icon_size=size,.gap=6};
            set_font_size(name,hud.category_font);
            char *weave_name = d->weave[i].name;
            set_text(name,&weave_name);
            if (!count) measure_cell(&cell,232);
            if (!count && cell.width <= 232 && top+cell.height <= 80) {
                place_cell(&cell,-cell.width/2,top+cell.height/2);
                top += cell.height+3;
            } else footer[count++] = cell;
        } else if (i < sockets) {
            if (icon) place(icon,x,10);
            x += 15;
        }
        if (name) visible(name,show_name,0);
        if (!icon) continue;
        if (i < sockets && weave_texture) {
            static const float white[] = {1,1,1,1};
            const void *tint = white;
            if (grade >= 0) tint = hud.config+0x1c0+grade*16;
            memcpy(icon+0x80,tint,16);
            set_texture(icon,weave_texture);
        }
        visible(icon,i < sockets && weave_texture,0);
    }
    int overflow = count;
    if (hud.weave_divider) visible(hud.weave_divider,named > overflow,0);
    add_skills_to_footer(d,footer,&count);
    if (hud.skill_divider) visible(hud.skill_divider,count > 0,0);
    if (count) paint_footer(footer,count,overflow);
}

/* AutoSize centres the native text styles on their measured bounds. Fit
   long names once at a change of outfit. */
static void fit_label(Object element, const char *text, int natural, int limit)
{
    int *font = (int *)(element+0x248);
    /* Native font sizes up to 128 can reach 192 at 150%. */
    bool fit = natural > 0 && natural <= scaled_pixels(128);
    if (fit) set_font_size(element,natural);
    label(element,text);
    float width = *(float *)(element+0x20);
    if (fit && isfinite(width) && width > limit && limit > 0) {
        int fitted = (int)(natural * limit / width);
        *font = fitted > 0 ? fitted : 1;
        layout_text(element);
        resize_text(element);
        /* Hinting and tracking don't scale proportionally in every font. */
        while (fitted > 1 && *(float *)(element+0x20) > limit) {
            *font = --fitted;
            layout_text(element);
            resize_text(element);
        }
    }
}

static void detail_label(Object element, const char *text, int natural)
{
    fit_label(element,text,natural,*(int *)(ref_at(element,0x28)+0x50));
}

static void paint_selection(const OutfitList *list, int page, int sector, bool focus,
                            bool pad, bool allowed, const char *focus_label, const char *page_label)
{
    /* A neutral preview points to the equipped outfit on this page without
       changing the input sector used to confirm a selection on release. */
    int selected = focus && sector >= 0 ? page * SECTORS + sector : list->equipped;
    if (selected >= 0 && selected/SECTORS != page) selected = -1;
    bool has = selected >= 0 && selected < list->count;
    for (int i = 0; i < SECTORS; ++i) {
        /* Empty sectors still light up under the cursor. */
        bool highlighted = selected == page*SECTORS+i;
        visible(hud.base[i], !highlighted, 0);
        visible(hud.highlight[i], highlighted, 0);
    }
    int slot = has ? selected%SECTORS : -1;
    show_arrow(has ? hud.arrow[slot*PER_TREE+1] : NULL,has ? hud.outfit_arc[slot] : NULL);
    bool changed = hud.detail_slot != slot;
    paint_detail_icons(slot);
    const char *title = has ? list->items[selected].name : NULL;
    if (focus && sector >= 0 && !has) title = "No Outfit Selected";
    if (!list->count) title = "No carried outfits";
    const char *category = has ? list->items[selected].category : "";
    if (title && (changed || !has)) detail_label(hud.title,title,hud.title_font);
    visible(hud.title,title != NULL,0);
    if (*category && changed) detail_label(hud.category,category,hud.category_font);
    visible(hud.category,*category != 0,0);
    bool can_switch = pad && (focus || (allowed && list->count)) && controls[pad].focus.code[0] >= 0;
    bool locked = !allowed && list->count;
    if (can_switch) label(hud.prompt,focus_label);
    else if (locked) label(hud.prompt,"Locked");
    visible(hud.prompt,can_switch || locked,0);
    int pages = (list->count + SECTORS - 1) / SECTORS;
    bool both = pages > 1 && (can_switch || locked);
    move_x(hud.prompt,both ? -48 : 0);
    move_x(hud.pages,both ? 32 : 0);
    if (pages > 1) {
        char line[96];
        if (allowed && (!pad || focus) && controls[pad].page.code[0] >= 0)
            snprintf(line, sizeof line, "%d / %d   %s", page+1, pages, page_label);
        else snprintf(line, sizeof line, "%d / %d", page+1, pages);
        label(hud.pages, line);
    }
    visible(hud.pages, pages > 1, 0);
    visible(hud.root, true, 0);
}

/* Convert a real HUD element's centre in exactly the coordinate system used by
   stock mouse hit testing (122c32d..122c43c), including interface scaling. */
typedef struct { float x, y; } Point;
typedef struct { Object display; float width, height; } Projection;
static bool projection(Projection *out)
{
    Object manager = hud.manager, outer = ref_at(manager, 0x1c0);
    Object tree = ref_at(manager, 0x1f0), display = ref_at(game, 0x2343800);
    if (!outer || !tree || !display) return false;
    Object cfg = ref_at(outer, 0x28);
    Object frame = cfg ? find_child(tree, cfg) : NULL;
    float w = frame ? *(float *)(frame+0x20) : 1920.0f;
    float h = frame ? *(float *)(frame+0x24) : 1080.0f;
    if (!(w > 0 && h > 0)) return false;
    *out = (Projection){display,w,h};
    return true;
}

static bool screen_point(const Projection *view, Object element, Point *p)
{
    float w = view->width, h = view->height;
    _Alignas(16) float pos[4];
    hud_position(element, pos, true);
    *p = (Point){(w + pos[0])/w, (h + pos[1])/h};
    void (*convert)(Object,float *,float *,float) = (void *)ref_at(ref_at(view->display,0),0x168);
    convert(view->display, &p->x, &p->y, w/h);
    return isfinite(p->x) && isfinite(p->y);
}

static bool mouse_point(Point *p)
{
    Object display = ref_at(game,0x2343800), settings = ref_at(game,0x2343750);
    if (!display || !settings) return false;
    bool (*special)(Object) = (void *)ref_at(ref_at(settings,0),0x1f0);
    Object (*opts)(Object) = (void *)ref_at(ref_at(settings,0),0xf8);
    void (*cursor)(Object,float *,float *) = (void *)ref_at(ref_at(display,0),0x170);
    cursor(display,&p->x,&p->y);
    Object option = special(settings) ? opts(settings) : NULL;
    if (option && *option) {
        void (*adjust)(Object,float *,float *) = (void *)ref_at(ref_at(display,0),0x188);
        adjust(display,&p->x,&p->y);
    }
    return isfinite(p->x) && isfinite(p->y);
}

static int sector_for(float x, float y, float deadzone)
{
    if (!isfinite(x) || !isfinite(y) || x*x+y*y < deadzone*deadzone) return -1;
    int best = 0;
    for (int i = 1; i < SECTORS; ++i)
        if (x*sector_x[i] + y*sector_y[i] > x*sector_x[best] + y*sector_y[best]) best = i;
    return best;
}

enum { POINTER_OUTSIDE = -5, POINTER_UNKNOWN = -4, POINTER_GAP = -3, POINTER_WEAPON = -2, NO_SECTOR = -1 };

static int side_sector(float x, float y, float deadzone, bool valor)
{
    if (!valor) return sector_for(x,y,deadzone);
    if (!isfinite(x) || !isfinite(y) || x*x+y*y < deadzone*deadzone) return NO_SECTOR;
    float step = atan2f(x,-y)*(9/3.14159265f);
    return ((int)floorf(step+1.5f)+SURGE_SLOTS)%SURGE_SLOTS;
}

static int mouse_target(Point mouse, bool valor)
{
    Point centre, edge, weapon;
    Projection view;
    Object anchor = hud.base[0][0x78] ? hud.base[0] : hud.highlight[0];
    if (!projection(&view) || !screen_point(&view,hud.root,&centre) ||
        !screen_point(&view,anchor,&edge) || !screen_point(&view,hud.stock,&weapon)) return POINTER_UNKNOWN;
    float radius = fabsf(edge.y-centre.y);
    if (radius < 1) return POINTER_UNKNOWN;
    float x = mouse.x-centre.x, y = mouse.y-centre.y;
    /* Both rings use the same artwork and proportional hit margin. */
    float outer = radius*1.30f;
    if (x*x+y*y <= outer*outer) return side_sector(x,y,radius*0.69f,valor);
    float wx = mouse.x-weapon.x, wy = mouse.y-weapon.y;
    float weapon_outer = outer/(outfit_scale*wheel_size);
    if (wx*wx+wy*wy <= weapon_outer*weapon_outer) return POINTER_WEAPON;
    if (mouse.x <= weapon.x && mouse.x >= centre.x-outer && fabsf(y) <= outer)
        return POINTER_GAP;
    return POINTER_OUTSIDE;
}
