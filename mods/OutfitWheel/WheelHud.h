#pragma once
#include <math.h>

enum { SECTORS = 6 };
static const float outfit_scale = 0.78125f;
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
static float *(*hud_position)(Object, float *, bool);
static Object (*find_child)(Object, Object);

typedef struct {
    Object stock, manager, config, root, title, category, prompt, pages;
    Object portrait, backdrop, diamonds[MAX_DIAMONDS], weaves[MAX_WEAVES];
    Object weave_divider, skill_divider;
    Object weave_name[MAX_WEAVES], skill_name[MAX_SKILLS], skill_icon[MAX_SKILLS];
    Object base[SECTORS], highlight[SECTORS], icon[SECTORS], fallback[SECTORS];
    Object arrow[SECTORS], rarity[SECTORS];
    OutfitDetails details[SECTORS];
    bool has_icon[SECTORS], has_color[SECTORS];
    int detail_slot, title_font, category_font;
    ItemId stock_id;
} WheelHud;
static WheelHud hud;
static ItemId retry_owner;
static ULONGLONG retry_after;

static void release_page_icons(void)
{
    for (int i = 0; i < SECTORS; ++i) {
        OutfitDetails *d = &hud.details[i];
        for (int j = 0; j < d->skills; ++j)
            if (d->skill[j].icon) release(d->skill[j].icon);
        d->skills = 0;
    }
}

static void label(Object element, const char *text)
{
    char *s = NULL;
    make_string(&s, text);
    if (s) { set_text(element, &s); release_string(&s); }
}

static void retain_in(Object dest, size_t offset, Object src)
{
    Object prior = ref_at(dest, offset);
    if (src) InterlockedIncrement((volatile LONG *)(src + 0x18));
    *(Object *)(dest + offset) = src;
    if (prior) release(prior);
}

enum { GROUP_TYPE = 0x22194f0, IMAGE_TYPE = 0x2217080, TEXT_TYPE = 0x22167d0 };
enum WidgetLayout { FIXED_BOX, COPY_IMAGE_FLIPS, TRUNCATE_TEXT, MEASURE_TEXT };
enum { HUD_TEXT_UNCLIPPED = 0, HUD_TEXT_AUTO_SIZE = 1, HUD_TEXT_AUTO_SIZE_TRUNCATE = 6 };
static const BYTE widget_prefix[15] = {0xb4,0x17,0xf9,0x62,0x61,0xc5,0x4b,0x41,0x90,0xc3,0x83,0xa1,0x5b,0xbd,0x6b};

static Object widget(Object parent, BYTE id, int type, Object donor, float x, float y,
                     int width, int height, float rotation, enum WidgetLayout layout)
{
    int count = *(int *)(parent + 0x48);
    Object *children = *(Object **)(parent + 0x50);
    if (count < 0 || count > 1024 || (count && !children)) return NULL;
    for (int i = 0; i < count; ++i) {
        Object cfg = children[i] ? ref_at(children[i], 0x28) : NULL;
        if (cfg && cfg[23] == id && !memcmp(cfg+8, widget_prefix, sizeof widget_prefix))
            return children[i];
    }
    if (type != GROUP_TYPE && (!donor || !ref_at(donor, 0xb8))) return NULL;
    Object cfg = construct(game + type);
    if (!cfg) return NULL;
    InterlockedIncrement((volatile LONG *)(cfg + 0x18));
    memcpy(cfg+8, widget_prefix, sizeof widget_prefix);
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
    }
    /* Inline images keep their pixel width as the font shrinks. The engine's
       AutoFitTextSize loop has no lower bound when a glyph exceeds its box. */
    if (type == TEXT_TYPE)
        *(int *)(cfg+0xc8) = layout == MEASURE_TEXT ? HUD_TEXT_AUTO_SIZE :
                             layout == TRUNCATE_TEXT ? HUD_TEXT_AUTO_SIZE_TRUNCATE : HUD_TEXT_UNCLIPPED;
    Object child = add_child(parent, cfg);
    release(cfg);
    return child;
}

static bool attach_hud(Object controller, bool *rebuilt)
{
    Object manager = NULL, config = NULL;
    hud_parts(controller, &manager, &config);
    if (!manager || !config || !ref_at(config, 0x70)) return false;
    Object stock = hud_find(manager, ref_at(config, 0x70));
    if (!stock) return false;
    if (hud.stock == stock && same_id(&hud.stock_id, stock+8) && hud.root)
        return true;
    ULONGLONG now = GetTickCount64();
    if (now < retry_after && same_id(&retry_owner,stock+8)) return false;
    memcpy(&retry_owner,stock+8,sizeof retry_owner);
    retry_after = now + 500;

    *rebuilt = true;
    release_page_icons();
    hud = (WheelHud){0};
    Object group = widget(stock, 0, GROUP_TYPE, NULL, -632, 0, 0, 0, 0, FIXED_BOX);
    if (!group) return false;
    visible(group, false, 0);
    Object slots = ref_at(config, 0x290);
    if (!slots || *(int *)(config+0x288) != SECTORS) return false;
    Object base = ref_at(slots, 0x10), selection = ref_at(slots, 0x30);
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
        /* Stock slots run counterclockwise. Their inner arrows have individual
           positions, rotations and UV flips, including a flipped bottom arrow. */
        Object arrow = ref_at(slots + ((SECTORS-i)%SECTORS)*0xa8,0x40);
        if (!arrow) return false;
        hud.base[i] = widget(group, 1+i, IMAGE_TYPE, base, x,y,232,102,r,COPY_IMAGE_FLIPS);
        hud.highlight[i] = widget(group, 7+i, IMAGE_TYPE, selection, x,y,232,102,r,COPY_IMAGE_FLIPS);
        hud.arrow[i] = widget(group, 29+i, IMAGE_TYPE, arrow, *(float *)(arrow+0x40)*outfit_scale,
                              *(float *)(arrow+0x44)*outfit_scale,170,33,*(float *)(arrow+0x98),COPY_IMAGE_FLIPS);
        hud.rarity[i] = widget(group, 35+i, IMAGE_TYPE, brush, x,y,50,97,0,COPY_IMAGE_FLIPS);
        hud.icon[i] = widget(group, 13+i, IMAGE_TYPE, base, x,y,103,73,0,FIXED_BOX);
        hud.fallback[i] = widget(group, 19+i, TEXT_TYPE, name, x,y,120,40,0,TRUNCATE_TEXT);
        if (!hud.base[i] || !hud.highlight[i] || !hud.icon[i] || !hud.fallback[i] ||
            !hud.arrow[i] || !hud.rarity[i]) return false;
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
        hud.weave_name[i] = widget(group, 75+i, TEXT_TYPE, subtitle, 0,0,180,30,0,MEASURE_TEXT);
    }
    for (int i = 0; i < MAX_SKILLS; ++i) {
        hud.skill_icon[i] = widget(group, 81+i, IMAGE_TYPE, base, 0,0,26,26,0,FIXED_BOX);
        hud.skill_name[i] = widget(group, 87+i, TEXT_TYPE, subtitle, 0,0,171,30,0,MEASURE_TEXT);
    }
    if (!hud.title || !hud.category || !hud.prompt || !hud.pages) return false;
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

static void paint_page(const OutfitList *list, const Wardrobe *w, int page)
{
    /* The weapon wheel's rarity brush takes its RGB from the active economy
       settings. Preserve its own opacity, as in the stock wheel (147028c). */
    Object manager = ref_at(game,0x8983150);
    Object settings = manager ? ref_at(manager,0x1c0) : NULL;
    Object palette = settings ? ref_at(settings,0) : NULL;
    hud.detail_slot = -2;
    release_page_icons();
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
                outfit_skills(item_resource(item),details);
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
        if (fallback) label(hud.fallback[i], list->items[index].name);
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
    if (*(float *)(element+0xe0) == x) return;
    *(float *)(element+0xe0) = x;
    element[0xc0] = 1;
}

static void place(Object element, float x, float y)
{
    move_x(element,x);
    if (*(float *)(element+0xe4) != y) {
        *(float *)(element+0xe4) = y;
        element[0xc0] = 1;
    }
}

static void fit_label(Object element, const char *text, int natural, int limit);

static void paint_skills(const OutfitDetails *d)
{
    float widths[MAX_SKILLS] = {0}, columns[2] = {0};
    for (int i = 0; i < MAX_SKILLS; ++i) {
        Object name = hud.skill_name[i], icon = hud.skill_icon[i];
        bool has = i < d->skills && name;
        bool image = has && icon && d->skill[i].icon;
        if (has) {
            char line[160];
            snprintf(line,sizeof line,"+%d   %s",d->skill[i].rank,d->skill[i].name);
            fit_label(name,line,hud.category_font,171);
            widths[i] = *(float *)(name+0x20);
            columns[i%2] = fmaxf(columns[i%2],widths[i]+30);
        }
        if (image) set_texture(icon,d->skill[i].icon);
        if (icon) visible(icon,image,0);
        if (name) visible(name,has,0);
    }
    float left = -(columns[0] + (columns[1] ? 16+columns[1] : 0))*0.5f;
    if (hud.skill_divider) visible(hud.skill_divider,columns[0] > 0 || columns[1] > 0,0);
    for (int i = 0; i < d->skills; ++i) {
        if (!hud.skill_name[i]) continue;
        float x = left + (i%2 ? columns[0]+16 : 0);
        float y = 254 + (i/2)*25;
        if (hud.skill_icon[i]) place(hud.skill_icon[i],x+13,y);
        place(hud.skill_name[i],x+30+widths[i]/2,y);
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
        if (*d->weave[i].name && hud.weave_name[i]) ++named;
    if (hud.weave_divider) visible(hud.weave_divider,named > 0,0);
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
    int named_index = 0;
    for (int i = 0; i < MAX_WEAVES; ++i) {
        Object icon = hud.weaves[i], name = hud.weave_name[i];
        bool show_name = i < sockets && *d->weave[i].name && name;
        float icon_x = x, y = 10;
        int grade = d->weave[i].grade;
        if (show_name) {
            bool split = named > 3;
            float center = split ? (named_index%2 ? 55.0f : -55.0f) : 0;
            y = 35 + (split ? named_index/2 : named_index)*22;
            fit_label(name,d->weave[i].name,hud.category_font,split ? 84 : (y > 70 ? 155 : 180));
            float width = *(float *)(name+0x20);
            icon_x = center - (width+6)/2;
            place(name,center+11,y);
            ++named_index;
        } else if (i < sockets) x += 15;
        if (name) visible(name,show_name,0);
        if (!icon) continue;
        Object texture = ref_at(hud.config,0x1b0);
        if (i < sockets && texture) {
            static const float white[] = {1,1,1,1};
            const void *tint = white;
            if (grade >= 0) tint = hud.config+0x1c0+grade*16;
            memcpy(icon+0x80,tint,16);
            place(icon,icon_x,y);
            set_texture(icon,texture);
        }
        visible(icon,i < sockets && texture,0);
    }
    paint_skills(d);
}

/* AutoSize centres the native text styles on their measured bounds. Fit
   long names once at a change of outfit. */
static void fit_label(Object element, const char *text, int natural, int limit)
{
    int *font = (int *)(element+0x248);
    if (natural > 0 && natural <= 128 && *font != natural) {
        *font = natural;
        layout_text(element);
        resize_text(element);
    }
    label(element,text);
    float width = *(float *)(element+0x20);
    if (natural > 0 && natural <= 128 && isfinite(width) && width > limit && limit > 0) {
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
    int selected = focus ? (sector < 0 ? -1 : page * SECTORS + sector) : list->equipped;
    if (!focus && selected >= 0 && selected/SECTORS != page) selected = -1;
    bool has = selected >= 0 && selected < list->count;
    for (int i = 0; i < SECTORS; ++i) {
        /* The stock empty and single-ammo variants use the same two images,
           colors and flips. A hovered empty sector also gets the inner arrow. */
        bool highlighted = selected == page*SECTORS+i;
        visible(hud.base[i], !highlighted, 0);
        visible(hud.highlight[i], highlighted, 0);
        visible(hud.arrow[i], highlighted, 0);
    }
    /* A neutral stick or the space inside the ring can preview what Aloy is
       wearing. Only an actual sector can commit on release. */
    if (!has && sector < 0 && list->equipped >= 0 && list->equipped/SECTORS == page) {
        selected = list->equipped;
        has = true;
    }
    int slot = has ? selected%SECTORS : -1;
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
    bool can_switch = pad && allowed && list->count && controls[pad].focus.code[0] >= 0;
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

static int mouse_target(Point mouse)
{
    Point centre, edge, weapon;
    Projection view;
    if (!projection(&view) || !screen_point(&view,hud.root,&centre) ||
        !screen_point(&view,hud.icon[0],&edge) || !screen_point(&view,hud.stock,&weapon)) return POINTER_UNKNOWN;
    float radius = fabsf(edge.y-centre.y);
    if (radius < 1) return POINTER_UNKNOWN;
    float x = mouse.x-centre.x, y = mouse.y-centre.y;
    /* Both rings use the same artwork and proportional hit margin. */
    float outer = radius*1.30f;
    if (x*x+y*y <= outer*outer) return sector_for(x,y,radius*0.69f);
    float wx = mouse.x-weapon.x, wy = mouse.y-weapon.y;
    float weapon_outer = outer/outfit_scale;
    if (wx*wx+wy*wy <= weapon_outer*weapon_outer) return POINTER_WEAPON;
    if (mouse.x <= weapon.x && mouse.x >= centre.x-outer && fabsf(y) <= outer)
        return POINTER_GAP;
    return POINTER_OUTSIDE;
}
