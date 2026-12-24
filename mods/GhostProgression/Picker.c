#include "Picker.h"
#include "Art.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>

/* Steam 1.5.80.0. Use the same RTTI factories and native controls as Notebook. */
typedef struct { unsigned descriptor, vtable; } Type;
static const Type panel_type = {0x200a5f0, 0x183d5e0}, text_type = {0x2009830, 0x183e590};
static const Type grid_type = {0x2006160, 0x1837d58}, cell_type = {0x2006bb0, 0x183cc70};
static const Type image_type = {0x2008bd0, 0x183e3a0}, shader_type = {0x200a120, 0x183ec28};
static const Type style_type = {0x2008b20, 0x183e4f8}, styles_type = {0x2006840, 0x183c7c8};
static const Type texture_type = {0x2008d30, 0x183e2e0}, number_type = {0x2007c30, 0x183c928};
static const Type string_type = {0x200a3e0, 0x183e998}, bool_type = {0x2007340, 0x1837d18};
static const Type action_type = {0x2003870, 0x18336e8}, event_type = {0x2009fc0, 0x183e8c0};
static const Type input_type = {0x2008f40, 0x183d4a8};
typedef struct { int count, capacity; GhostObject *items; } RefArray;
typedef struct { uintptr_t locator, slot[7]; } Methods;
static Methods string_methods, bool_methods, action_methods;
static GhostObject (*new_resource)(GhostObject);
static void (*release_resource)(GhostObject);
static void (*append_resource)(RefArray *, GhostObject);
static void (*prepare_shader)(GhostObject);
static void (*register_holds)(GhostObject);
static INIT_ONCE methods_once = INIT_ONCE_STATIC_INIT;
static const BYTE shell_id[16] =
    {0x60,0xb7,0x3d,0x19,0x92,0x84,0x43,0x90,0xbe,0x0f,0x62,0x11,0x0b,0x29,0xa7,0x01};
static const BYTE body_id[16] =
    {0x60,0xb7,0x3d,0x19,0x92,0x84,0x43,0x90,0xbe,0x0f,0x62,0x11,0x0b,0x29,0xa7,0x02};
const BYTE ghost_picker_grid_id[16] =
    {0x60,0xb7,0x3d,0x19,0x92,0x84,0x43,0x90,0xbe,0x0f,0x62,0x11,0x0b,0x29,0xa7,0x03};

/* Paint colors of the six native skill trees. */
enum Tree { SURVIVOR, HUNTER, TRAPPER, WARRIOR, INFILTRATOR, MACHINE_MASTER, TREE_COUNT };
static const struct { const char *name; unsigned color; } trees[TREE_COUNT] = {
    {"Survivor", 0x557d6e}, {"Hunter", 0x996639}, {"Trapper", 0x615c8b},
    {"Warrior", 0x81504d}, {"Infiltrator", 0x894e63}, {"Machine Master", 0x556c7d}
};
/* Reading order of the page. Saved ranks keep using GhostStat. */
enum { COLUMNS = 5, FULL_LEVELS = 5 };
static const struct { BYTE stat, tree; } nodes[GHOST_STAT_COUNT] = {
    {GHOST_HEALTH, SURVIVOR}, {GHOST_MEDICINE, SURVIVOR}, {GHOST_VALOR, SURVIVOR},
    {GHOST_CONCENTRATION, HUNTER}, {GHOST_CONCENTRATION_REGEN, HUNTER},
    {GHOST_BOW, HUNTER}, {GHOST_TEAR, HUNTER}, {GHOST_STAMINA_REGEN, HUNTER},
    {GHOST_ELEMENT, TRAPPER}, {GHOST_TRIPCASTER, TRAPPER},
    {GHOST_SPEAR, WARRIOR}, {GHOST_KNOCKDOWN, WARRIOR},
    {GHOST_SILENT, INFILTRATOR}, {GHOST_MACHINE, MACHINE_MASTER}
};

/* A field's slot is a node, except for TREE_PAINT (tree) and the level bars. */
enum Field {
    TITLE, BALANCE, NODE_NAME, NODE_LEVEL, CARD_NAME, CARD_TREE, DESCRIPTION,
    LEVEL, BONUS, NEXT_LEVEL, NEXT_BONUS, STATUS, COST, SPEND_LABEL, REFUND_LABEL, BACK_LABEL, HOLD_SECONDS,
    FOCUSED, UNFOCUSED, LEARNED, UNLEARNED, AVAILABLE, LOCKED, TREE_PAINT, BAR_FILLED, BAR_EMPTY,
    CAN_SPEND, CANNOT_SPEND, CAN_SPEND_NODE, CAN_REFUND
};
/* SPEND_NODE is a mouse button held on one node. SPEND_POINT follows the selection. */
enum Action { SELECT_NODE, SPEND_POINT, SPEND_NODE, REFUND_POINT, WATCH_POINTER };
/* EFunction and EButtonTrigger values of the native input bindings. */
enum Function { ACCEPT = 12, CANCEL = 14, MENU_OPTIONS = 21, POINTER_ENTER = 33, POINTER_INTERACT = 36 };
enum { HOLD_FINISHED = 2 };
static struct {
    GhostObject actor;
    unsigned epoch;
    int earned, available, rank[GHOST_STAT_COUNT], selected;
    bool valid, refreshing;
} view;

void ghost_picker_begin(void)
{
    view.actor = ghost_actor();
    view.epoch = ghost_generation();
    view.selected = 0;
    view.valid = ghost_account(view.actor, &view.earned, view.rank, &view.available) &&
                 view.epoch == ghost_generation();
}

void ghost_picker_end(void)
{
    view.valid = false;
    view.actor = NULL;
}

static bool current_save(void)
{
    return view.valid && view.epoch == ghost_generation() && view.actor == ghost_actor();
}

static bool flag(enum Field field, int slot, bool valid)
{
    int rank = valid ? view.rank[nodes[view.selected].stat] : 0;
    bool points = valid && view.available > 0;
    switch (field) {
    case FOCUSED: return view.selected == slot;
    case UNFOCUSED: return view.selected != slot;
    case LEARNED: return valid && view.rank[nodes[slot].stat] > 0;
    case UNLEARNED: return !flag(LEARNED, slot, valid);
    case AVAILABLE: return points && !flag(LEARNED, slot, valid);
    case LOCKED: return !points && !flag(LEARNED, slot, valid);
    case TREE_PAINT: return nodes[view.selected].tree == slot;
    case BAR_FILLED: return rank > slot;
    case BAR_EMPTY: return rank <= slot;
    case CAN_SPEND: return points;
    case CANNOT_SPEND: return !points;
    case CAN_SPEND_NODE: return points && view.selected == slot;
    case CAN_REFUND: return rank > 0;
    default: return false;
    }
}

static BYTE evaluate(GhostObject self, GhostObject menu, GhostObject tag, GhostObject data, GhostObject out)
{
    (void)menu; (void)tag; (void)data;
    enum Field field = (enum Field)self[20];
    int slot = self[21];
    bool valid = current_save();
    if (field >= FOCUSED) {
        *(int *)out = 1;
        out[4] = (BYTE)flag(field, slot, valid);
        return 1;
    }
    int stat = nodes[view.selected].stat, rank = valid ? view.rank[stat] : 0;
    char message[120];
    const char *label = message;
    switch (field) {
    case TITLE: label = "Ghost Levels"; break;
    case BALANCE:
        snprintf(message, sizeof message, "%d Ghost %s", valid ? view.available : 0,
                 valid && view.available == 1 ? "Point" : "Points");
        break;
    case NODE_NAME: label = ghost_options[nodes[slot].stat].name; break;
    case NODE_LEVEL: snprintf(message, sizeof message, "LVL %d", valid ? view.rank[nodes[slot].stat] : 0); break;
    case CARD_NAME: label = ghost_options[stat].name; break;
    case CARD_TREE: label = trees[nodes[view.selected].tree].name; break;
    case DESCRIPTION: label = ghost_description(stat); break;
    case LEVEL: case NEXT_LEVEL: snprintf(message, sizeof message, "LVL %d", rank + (field == NEXT_LEVEL)); break;
    case BONUS: case NEXT_BONUS:
        if (field == BONUS && !rank) label = "No bonus yet";
        else ghost_format_bonus(stat, rank + (field == NEXT_BONUS), message, sizeof message);
        break;
    case STATUS:
        label = !valid ? "Reopen Ghost Levels to read the current save" :
                !view.earned ? "Reach Level 61 to Earn a Ghost Point" :
                !view.available ? "Not Enough Ghost Points" : "";
        break;
    case COST: label = "1"; break;
    case SPEND_LABEL: label = "Spend Point"; break;
    case REFUND_LABEL: label = "Refund Point"; break;
    case BACK_LABEL: label = "Back"; break;
    case HOLD_SECONDS: label = "1"; break; /* As long as the stock Equip prompt. */
    default: return 0;
    }
    ghost_append_text(out, label);
    return 1;
}

static bool is_type(GhostObject r, Type t) { return r && ghost_ref(r, 0) == ghost_image + t.vtable; }

static bool role(GhostObject r, Type type, const BYTE id[16])
{
    return is_type(r, type) && !memcmp(r + 8, id, 16);
}

bool ghost_picker_is_shell(GhostObject resource) { return role(resource, panel_type, shell_id); }

/* GridPanelTag keeps the index that it publishes before focusing the cell. */
bool ghost_picker_is_grid(GhostObject tag)
{
    return tag && ghost_ref(tag, 0) == ghost_image + 0x18420b8 &&
           role(ghost_ref(tag, 0x50), grid_type, ghost_picker_grid_id);
}

static GhostObject current_modal(GhostObject menu)
{
    GhostObject router = menu ? ghost_ref(menu, 0x90) : NULL;
    GhostObject tag = router ? ghost_ref(router, 0x48) : NULL;
    return tag && ghost_picker_is_shell(ghost_ref(tag, 0x50)) ? tag : NULL;
}

static bool contains_tag(GhostObject root_tag, GhostObject target)
{
    if (root_tag == target) return true;
    const RefArray *children = (const RefArray *)(root_tag + 0x20);
    for (int i = 0; i < children->count; ++i)
        if (children->items[i] && contains_tag(children->items[i], target)) return true;
    return false;
}

bool ghost_picker_contains_tag(GhostObject shell_tag, GhostObject candidate)
{
    return shell_tag && candidate && ghost_picker_is_shell(ghost_ref(shell_tag, 0x50)) &&
           contains_tag(shell_tag, candidate);
}

static bool owns_action(GhostObject tag, GhostObject shell, GhostObject action)
{
    /* A caption or focused node can forward input to an ancestor's handler. */
    for (; tag; tag = ghost_ref(tag, 0x30)) {
        const RefArray *handlers = (const RefArray *)(ghost_ref(tag, 0x50) + 0x1a0);
        for (int i = 0; i < handlers->count; ++i) {
            const RefArray *actions = (const RefArray *)(handlers->items[i] + 0x38);
            for (int j = 0; j < actions->count; ++j)
                if (actions->items[j] == action) return true;
        }
        if (tag == shell) break;
    }
    return false;
}

static void refresh_tree(GhostObject data, GhostObject tag)
{
    void (*refresh)(GhostObject, GhostObject) = (void *)(ghost_image + 0x393e30);
    refresh(data, tag);
    const RefArray *children = (const RefArray *)(tag + 0x20);
    for (int i = 0; i < children->count; ++i)
        if (children->items[i]) refresh_tree(data, children->items[i]);
}

void ghost_picker_refresh(GhostObject menu, GhostObject panel_tag)
{
    if (!panel_tag || view.refreshing || current_modal(menu) != panel_tag) return;
    GhostObject data = ghost_ref(menu, 0xa0);
    const RefArray *children = (const RefArray *)(panel_tag + 0x20);
    if (!data || !children->items) return;
    /* The dialog host explicitly shows/hides the outer shell and its backdrop
       never changes. Only the body has live text, layers and action state. */
    for (int i = 0; i < children->count; ++i) {
        GhostObject child = children->items[i];
        if (!child || !role(ghost_ref(child, 0x50), panel_type, body_id)) continue;
        view.refreshing = true;
        refresh_tree(data, child);
        view.refreshing = false;
        return;
    }
}

/* The caller obtains selected from the live grid. A focus notification carries
   its own node too, so a delayed notification cannot move the preview. */
static bool picker_apply(enum Action action, int bound_node, int selected)
{
    if ((unsigned)selected >= GHOST_STAT_COUNT) return false;
    if (action == SELECT_NODE) {
        if (bound_node != selected || view.selected == selected) return false;
        view.selected = selected;
        return true;
    }
    if (action == SPEND_NODE && bound_node != selected) return false;
    if (action == WATCH_POINTER || !current_save() || selected != view.selected) return false;
    int stat = nodes[selected].stat, delta = action == REFUND_POINT ? -1 : 1;
    if (delta > 0 ? view.available <= 0 : view.rank[stat] <= 0) return false;
    if (!ghost_change(view.actor, stat, delta, view.rank[stat], view.earned, view.epoch)) return false;
    unsigned epoch = view.epoch + 1;
    view.valid = epoch == ghost_generation() &&
                 ghost_account(view.actor, &view.earned, view.rank, &view.available) &&
                 epoch == ghost_generation();
    view.epoch = epoch;
    return true;
}

/* A click on a legend prompt that is held borrows the mouse button's hold record
   and clears it on release. Focus normally registers it again, but the pointer
   may return to the node that never lost focus. */
static void restore_pointer_hold(GhostObject menu)
{
    GhostObject input = ghost_ref(menu, 0xa8);
    GhostObject record = input ? ghost_ref(input, 0x4908 + POINTER_INTERACT * sizeof(GhostObject)) : NULL;
    if (record && (!ghost_ref(record, 8) || !ghost_ref(record, 0x28))) register_holds(ghost_ref(menu, 0x90));
}

static void execute(GhostObject self, GhostObject menu, GhostObject tag, GhostObject event)
{
    GhostObject panel = current_modal(menu);
    /* A queued notification may belong to a closed page. Prove the callback's
       tag and action belong to the live modal before dereferencing either. */
    if (!panel || !event || view.refreshing || !ghost_picker_contains_tag(panel, tag) ||
        !owns_action(tag, panel, self)) return;
    enum Action action = (enum Action)self[20];
    if (action == WATCH_POINTER) { restore_pointer_hold(menu); return; }
    GhostObject (*find)(GhostObject, const BYTE *) = (void *)(ghost_image + 0x3ba4c0);
    GhostObject grid = find(panel, ghost_picker_grid_id);
    if (!ghost_picker_is_grid(grid)) return;
    if (action != SELECT_NODE) event[0x14] = 1;
    if (!picker_apply(action, self[21], ghost_picker_grid_index(grid))) return;
    ghost_picker_refresh(menu, panel);
}

/* Fourteen nodes and the skill card use about 800 resources. */
typedef struct {
    GhostObject owned[1200];
    struct { unsigned mask; GhostObject styles; } sets[24];
    int count, set_count;
    bool failed;
    GhostArt art;
    GhostObject icons[GHOST_STAT_COUNT];
    GhostObject hold_time, hold_once;
} Build;
static void retain(GhostObject r) { InterlockedIncrement((volatile LONG *)(r + 0x18)); }

static GhostObject make(Build *b, Type type)
{
    if (b->failed) return NULL;
    if (b->count == (int)ARRAYSIZE(b->owned)) { b->failed = true; return NULL; }
    GhostObject r = new_resource(ghost_image + type.descriptor);
    if (!r) { b->failed = true; return NULL; }
    retain(r);
    b->owned[b->count++] = r;
    if (!is_type(r, type)) { b->failed = true; return NULL; }
    static const BYTE id[16] = {0x0b,0xff,0xad,0xa4,0x75,0xab,0x4d,0x13,0xbc,0x37,0x64,0x8d};
    memcpy(r + 8, id, sizeof id);
    r[22] = (BYTE)(b->count >> 8);
    r[23] = (BYTE)b->count;
    return r;
}

static void set_ref(GhostObject r, int offset, GhostObject value)
{
    if (!r || !value) return;
    GhostObject old = ghost_ref(r, offset);
    retain(value);
    *(GhostObject *)(r + offset) = value;
    if (old) release_resource(old);
}

static void append_ref(GhostObject r, int offset, GhostObject value)
{
    if (!r || !value) return;
    retain(value);
    append_resource((RefArray *)(r + offset), value);
}

static GhostObject method_resource(Build *b, Type t, Methods *methods, int kind, int slot)
{
    GhostObject r = make(b, t);
    if (r) { r[20] = (BYTE)kind; r[21] = (BYTE)slot; *(uintptr_t **)r = methods->slot; }
    return r;
}

static GhostObject binding(Build *b, enum Field field, int slot)
{
    return field >= FOCUSED ? method_resource(b, bool_type, &bool_methods, field, slot) :
                              method_resource(b, string_type, &string_methods, field, slot);
}

static void bounds(GhostObject r, int x, int y, int w, int h)
{
    if (!r) return;
    *(int *)(r + 0x60) = x; *(int *)(r + 0x64) = y;
    *(int *)(r + 0x6c) = w; *(int *)(r + 0x78) = h;
    r[0x70] = 0; r[0x7c] = 0;
}

/* MenuStyleAttributeRGBAColor holds IsSet at +8 and its value at +0x10. */
static void color(GhostObject r, int attribute, unsigned rgb, BYTE alpha)
{
    if (!r) return;
    r[attribute + 8] = 1;
    BYTE *p = r + attribute + 0x10;
    p[0] = (BYTE)(rgb >> 16); p[1] = (BYTE)(rgb >> 8); p[2] = (BYTE)rgb; p[3] = alpha;
}
enum { FILL = 0x188, TINT = 0x1f8 };

static GhostObject visual(Build *b, GhostObject parent, Type t, int x, int y, int w, int h)
{
    GhostObject r = make(b, t);
    bounds(r, x, y, w, h);
    append_ref(parent, 0x1d0, r);
    return r;
}

static GhostObject show_when(Build *b, GhostObject r, enum Field field, int slot)
{
    set_ref(r, 0x48, binding(b, field, slot));
    return r;
}

/* Give the page its own wrappers around the stock classes. The native tag
   dereferences each wrapper to register its style and never owns the class. */
#define STYLE(name) (1u << STYLE_##name)
static GhostObject styles(Build *b, unsigned mask)
{
    for (int i = 0; i < b->set_count; ++i) if (b->sets[i].mask == mask) return b->sets[i].styles;
    GhostObject found[STYLE_COUNT];
    int count = 0;
    for (int i = 0; i < STYLE_COUNT; ++i) {
        if (!(mask & 1u << i) || !b->art.item[i]) continue;
        GhostObject wrapper = make(b, style_type);
        set_ref(wrapper, 0x20, b->art.item[i]);
        found[count++] = wrapper;
    }
    GhostObject result = count == 1 ? found[0] : count ? make(b, styles_type) : NULL;
    for (int i = 0; count > 1 && i < count; ++i) append_ref(result, 0x20, found[i]);
    if (b->set_count == (int)ARRAYSIZE(b->sets)) { b->failed = true; return NULL; }
    b->sets[b->set_count].mask = mask;
    b->sets[b->set_count++].styles = result;
    return result;
}

static GhostObject label(Build *b, GhostObject parent, enum Field field, int slot, unsigned mask,
                         int x, int y, int w, int h)
{
    GhostObject text = visual(b, parent, text_type, x, y, w, h);
    set_ref(text, 0x40, styles(b, mask));
    set_ref(text, 0x1d0, binding(b, field, slot));
    return text;
}

static GhostObject image(Build *b, GhostObject parent, GhostObject texture, unsigned rgb,
                         int x, int y, int w, int h)
{
    if (!texture) return NULL;
    GhostObject r = visual(b, parent, image_type, x, y, w, h), source = make(b, texture_type);
    set_ref(source, 0x20, texture);
    set_ref(r, 0x1d0, source);
    color(r, TINT, rgb, 255);
    return r;
}

/* The card and its rule are drawn by the shaders of the native skill card. */
static GhostObject shader(Build *b, GhostObject parent, enum GhostArtItem item, unsigned fallback,
                          int x, int y, int w, int h)
{
    GhostObject effect = b->art.item[item];
    GhostObject r = visual(b, parent, effect ? shader_type : panel_type, x, y, w, h);
    if (!effect) color(r, FILL, fallback, 240);
    else if (r) {
        color(r, FILL, 0, 0);
        set_ref(r, 0x1e0, effect);
        prepare_shader(r);
    }
    return r;
}

static GhostObject notify(Build *b, GhostObject parent, unsigned event, GhostObject action)
{
    if (!action) return NULL;
    GhostObject r = make(b, event_type);
    if (!r) return NULL;
    *(GhostObject *)(r + 0x28) = ghost_image + event;
    append_ref(r, 0x38, action);
    append_ref(parent, 0x1a0, r);
    return r;
}

static GhostObject on_input(Build *b, GhostObject parent, enum Function function, GhostObject enabled,
                            GhostObject action, GhostObject sound)
{
    GhostObject event = make(b, input_type);
    if (!event) return NULL;
    *(GhostObject *)(event + 0x28) = ghost_image + 0x20073f0; /* TagEventInput */
    *(int *)(event + 0x60) = function;
    *(int *)(event + 0x64) = 0; /* OnButtonPressed */
    event[0x80] = 1;
    set_ref(event, 0x58, enabled);
    append_ref(event, 0x38, action);
    append_ref(event, 0x38, sound);
    append_ref(parent, 0x1a0, event);
    return event;
}

/* Text puts the input in the Notebook's own legend, which draws an unavailable
   prompt in grey and accepts mouse clicks. */
static GhostObject prompt(Build *b, GhostObject parent, enum Function function, enum Field text,
                          GhostObject enabled, GhostObject action, enum GhostArtItem sound)
{
    GhostObject event = on_input(b, parent, function, enabled, action, b->art.item[sound]);
    set_ref(event, 0x70, binding(b, text, 0));
    return event;
}

/* Run the actions once the button has been held, like the stock Learn Skill and
   Equip prompts. The game keeps one record per function and only overwrites the
   settings that a page names, so name both. */
static void require_hold(Build *b, GhostObject event)
{
    if (!event) return;
    if (!b->hold_time) b->hold_time = binding(b, HOLD_SECONDS, 0);
    if (!b->hold_once && (b->hold_once = make(b, bool_type))) b->hold_once[0x20] = 0;
    *(int *)(event + 0x64) = HOLD_FINISHED;
    set_ref(event, 0x68, b->hold_time);
    set_ref(event, 0x88, b->hold_once); /* AllowRetrigger */
}

static GhostObject command(Build *b, enum Action action, int slot)
{
    return method_resource(b, action_type, &action_methods, action, slot);
}

static BOOL CALLBACK prepare_methods(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once; (void)parameter; (void)context;
    if (!new_resource) {
        new_resource = (void *)(ghost_image + 0x2034a0);
        release_resource = (void *)(ghost_image + 0x2084c0);
        append_resource = (void *)(ghost_image + 0xfe310);
        prepare_shader = (void *)(ghost_image + 0x38c550);
        register_holds = (void *)(ghost_image + 0x3a0250);
    }
    memcpy(&bool_methods, ghost_image + bool_type.vtable - sizeof(uintptr_t), sizeof bool_methods);
    memcpy(&string_methods, ghost_image + string_type.vtable - sizeof(uintptr_t), sizeof string_methods);
    memcpy(&action_methods, ghost_image + action_type.vtable - sizeof(uintptr_t), 6 * sizeof(uintptr_t));
    bool_methods.slot[4] = string_methods.slot[4] = (uintptr_t)(ghost_image + 0x503c0);
    bool_methods.slot[6] = string_methods.slot[6] = (uintptr_t)evaluate;
    action_methods.slot[4] = (uintptr_t)execute;
    return TRUE;
}

/* A skill node in the native proportions: a leather disc, tree colored paint
   once learned, the stat's icon and the filigree that marks the selection. */
enum { CELL_WIDTH = 244, CELL_HEIGHT = 240, NODE_X = CELL_WIDTH / 2, NODE_Y = 98 };
static GhostObject layer(Build *b, GhostObject cell, GhostObject texture, unsigned rgb, int w, int h,
                         enum Field when, int node)
{
    GhostObject r = image(b, cell, texture, rgb, NODE_X - w / 2, NODE_Y - h / 2, w, h);
    return r ? show_when(b, r, when, node) : NULL;
}

static void centered(Build *b, GhostObject cell, enum Field field, enum Field when, int node, unsigned mask,
                     int y, int h)
{
    GhostObject text = label(b, cell, field, node, mask, 4, y, CELL_WIDTH - 8, h);
    if (text) *(int *)(text + 0x1d8) = 2; /* ETextHAlignment.center */
    show_when(b, text, when, node);
}

static void build_node(Build *b, GhostObject grid, int i)
{
    /* The native grid places each cell, so leave its position unset. */
    GhostObject cell = visual(b, grid, cell_type, INT_MIN, INT_MIN, CELL_WIDTH, CELL_HEIGHT);
    if (cell) *(int *)(cell + 0x110) = 2; /* noclip */
    GhostObject *art = b->art.item, icon = b->icons[nodes[i].stat];
    layer(b, cell, art[ART_NODE_LEARNED], 0xffffff, 116, 116, LEARNED, i);
    layer(b, cell, art[ART_NODE], 0xffffff, 116, 116, AVAILABLE, i);
    layer(b, cell, art[ART_NODE_LOCKED], 0xffffff, 116, 116, LOCKED, i);
    layer(b, cell, art[ART_PAINT + i % 3], trees[nodes[i].tree].color, 194, 194, LEARNED, i);
    layer(b, cell, icon, 0xe6e2d6, 70, 70, LEARNED, i);
    layer(b, cell, icon, 0xf2f6f7, 70, 70, AVAILABLE, i);
    layer(b, cell, icon, 0x63625a, 70, 70, LOCKED, i);
    layer(b, cell, art[ART_FOCUS_RING], 0xffe17f, 172, 166, FOCUSED, i);
    centered(b, cell, NODE_NAME, UNFOCUSED, i, STYLE(BODY) | STYLE(SOFT) | STYLE(FIT), 182, 30);
    centered(b, cell, NODE_NAME, FOCUSED, i, STYLE(BODY) | STYLE(BRIGHT) | STYLE(FIT), 182, 30);
    centered(b, cell, NODE_LEVEL, LEARNED, i, STYLE(NUMBER_SMALL), 211, 27);
    centered(b, cell, NODE_LEVEL, UNLEARNED, i, STYLE(NUMBER_SMALL) | STYLE(DIM), 211, 27);
    notify(b, cell, 0x2008050, command(b, SELECT_NODE, i)); /* TagEventFocusOn */
    require_hold(b, on_input(b, cell, POINTER_INTERACT, binding(b, CAN_SPEND_NODE, i),
                             command(b, SPEND_NODE, i), art[ART_SOUND_ACCEPT]));
    on_input(b, cell, POINTER_ENTER, NULL, command(b, WATCH_POINTER, i), NULL);
}

static GhostObject build_grid(Build *b, GhostObject body)
{
    GhostObject grid = visual(b, body, grid_type, 40, 230, COLUMNS * CELL_WIDTH, 3 * CELL_HEIGHT);
    GhostObject columns = make(b, number_type);
    if (!grid || !columns) return NULL;
    memcpy(grid + 8, ghost_picker_grid_id, sizeof ghost_picker_grid_id);
    *(float *)(columns + 0x20) = COLUMNS;
    set_ref(grid, 0x1f0, columns);
    set_ref(grid, 0x40, styles(b, STYLE(QUIET_GRID)));
    *(int *)(grid + 0x110) = 2; /* noclip */
    grid[0x214] = 1; /* Wrap between the first and last rows. */
    grid[0x215] = 2; /* Continue on the next line, as Inventory does. */
    grid[0x216] = 0; /* All rows fit, so there is nothing to scroll. */
    grid[0x219] = 0; /* Select by index. */
    grid[0x21a] = 1; /* Select on hover. */
    grid[0x22c] = 0;
    for (int i = 0; i < GHOST_STAT_COUNT && !b->failed; ++i) build_node(b, grid, i);
    notify(b, grid, 0x2007d90, b->art.item[ART_SOUND_MOVE]); /* TagEventIndexChange */
    require_hold(b, prompt(b, grid, ACCEPT, SPEND_LABEL, binding(b, CAN_SPEND, 0),
                           command(b, SPEND_POINT, 0), ART_SOUND_ACCEPT));
    return grid;
}

static void build_card(Build *b, GhostObject body)
{
    GhostObject *art = b->art.item;
    GhostObject card = shader(b, body, ART_CARD_SHADER, 0x17110e, 1295, 146, 580, 446);
    for (int i = 0; i < TREE_COUNT; ++i) {
        GhostObject paint = image(b, card, art[ART_CARD_PAINT], trees[i].color, 0, 3, 176, 228);
        if (paint) show_when(b, paint, TREE_PAINT, i);
    }
    label(b, card, CARD_NAME, 0, STYLE(TITLE) | STYLE(BRIGHT) | STYLE(FIT), 35, 22, 430, 50);
    label(b, card, CARD_TREE, 0, STYLE(CATEGORY) | STYLE(DIM), 35, 68, 430, 32);
    for (int short_of_points = 0; short_of_points < 2; ++short_of_points) {
        enum Field when = short_of_points ? CANNOT_SPEND : CAN_SPEND;
        GhostObject point = image(b, card, art[ART_SKILL_POINT], short_of_points ? 0xe08282 : 0xffffff,
                                  478, 27, 40, 40);
        if (point) show_when(b, point, when, 0);
        unsigned mask = STYLE(NUMBER_LARGE) | (short_of_points ? STYLE(WARNING) : 0);
        show_when(b, label(b, card, COST, 0, mask, 522, 27, 40, 44), when, 0);
    }
    label(b, card, DESCRIPTION, 0, STYLE(BODY) | STYLE(FIT), 35, 112, 510, 88);
    shader(b, card, ART_RULE_SHADER, 0xa7956c, 35, 208, 510, 8);

    label(b, card, LEVEL, 0, STYLE(NUMBER), 35, 230, 112, 32);
    for (int i = 0; i < FULL_LEVELS; ++i) {
        GhostObject full = image(b, card, art[ART_LEVEL_BAR], 0xf2f6f7, 150 + i * 79, 238, 76, 16);
        GhostObject empty = image(b, card, art[ART_LEVEL_BAR], 0x3c3736, 150 + i * 79, 238, 76, 16);
        if (full) show_when(b, full, BAR_FILLED, i);
        if (empty) show_when(b, empty, BAR_EMPTY, i);
    }
    label(b, card, BONUS, 0, STYLE(BODY) | STYLE(FIT), 35, 262, 510, 34);
    label(b, card, NEXT_LEVEL, 0, STYLE(NUMBER) | STYLE(GAIN), 35, 312, 112, 32);
    label(b, card, NEXT_BONUS, 0, STYLE(BODY) | STYLE(GAIN) | STYLE(FIT), 35, 344, 510, 34);
    label(b, card, STATUS, 0, STYLE(STATUS) | STYLE(WARNING) | STYLE(FIT), 35, 394, 510, 34);
}

GhostObject ghost_picker_content(GhostObject page_tag, GhostObject close_action)
{
    if (!ghost_image || !InitOnceExecuteOnce(&methods_once, prepare_methods, NULL, NULL)) return NULL;
    Build b = {0};
    if (page_tag) ghost_find_art(ghost_ref(page_tag, 0x50), &b.art);
    ghost_find_icons(ghost_actor(), b.icons);
    static bool reported;
    if (b.art.found < ART_COUNT && !reported) {
        char line[96];
        snprintf(line, sizeof line, "\r\nGhost Levels found %d of %d native styles and textures.",
                 b.art.found, ART_COUNT);
        ghost_menu_log(line);
        reported = true;
    }

    /* This modal covers the Skills page. Notebook still draws its header, skill
       point counter and button legend in front of it. */
    GhostObject shell = visual(&b, NULL, panel_type, INT_MIN, INT_MIN, 1920, 1080);
    GhostObject hidden = make(&b, bool_type);
    if (shell && hidden) {
        memcpy(shell + 8, shell_id, sizeof shell_id);
        *(int *)(shell + 0x114) = 3; /* center */
        *(int *)(shell + 0x118) = 3; /* middle */
        shell[0x170] = 1;
        color(shell, FILL, 0, 255);
        hidden[0x20] = 0;
        set_ref(shell, 0x48, hidden);
    }
    for (int i = ART_BACKDROP; i <= ART_BACKDROP_LAST; ++i) append_ref(shell, 0x1d0, b.art.item[i]);
    GhostObject body = visual(&b, shell, panel_type, 0, 0, 1920, 1080);
    if (body) {
        memcpy(body + 8, body_id, sizeof body_id);
        *(int *)(body + 0x110) = 2; /* noclip */
    }
    label(&b, body, TITLE, 0, STYLE(TITLE), 78, 142, 800, 50);
    image(&b, body, b.art.item[ART_SKILL_POINT], 0xffffff, 960, 150, 40, 40);
    label(&b, body, BALANCE, 0, STYLE(NUMBER_LARGE) | STYLE(FIT), 1008, 150, 272, 44);
    build_grid(&b, body);
    build_card(&b, body);
    prompt(&b, body, MENU_OPTIONS, REFUND_LABEL, binding(&b, CAN_REFUND, 0), command(&b, REFUND_POINT, 0),
           ART_SOUND_REFUND);
    if (close_action) prompt(&b, body, CANCEL, BACK_LABEL, NULL, close_action, ART_SOUND_BACK);
    if (!b.failed) retain(shell);
    for (int i = 0; i < b.count; ++i) release_resource(b.owned[i]);
    return b.failed ? NULL : shell;
}
