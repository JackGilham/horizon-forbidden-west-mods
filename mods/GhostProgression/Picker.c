#include "Picker.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>

/* Steam 1.5.80.0. Use the same RTTI factories and native controls as Notebook. */
typedef struct { unsigned descriptor, vtable; } Type;
static const Type panel_type = {0x200a5f0, 0x183d5e0}, list_type = {0x200a490, 0x183eb98};
static const Type row_type = {0x2009af0, 0x183d728}, text_type = {0x2009830, 0x183e590};
static const Type style_type = {0x2008b20, 0x183e4f8};
static const Type string_type = {0x200a3e0, 0x183e998}, bool_type = {0x2007340, 0x1837d18};
static const Type action_type = {0x2003870, 0x18336e8}, event_type = {0x2009fc0, 0x183e8c0};
static const Type input_type = {0x2008f40, 0x183d4a8};
typedef struct { int count, capacity; GhostObject *items; } RefArray;
typedef struct { uintptr_t locator, slot[7]; } Methods;
static Methods string_methods, bool_methods, action_methods;
static GhostObject (*new_resource)(GhostObject);
static void (*release_resource)(GhostObject);
static void (*append_resource)(RefArray *, GhostObject);
static INIT_ONCE methods_once = INIT_ONCE_STATIC_INIT;
static const BYTE shell_id[16] =
    {0x60,0xb7,0x3d,0x19,0x92,0x84,0x43,0x90,0xbe,0x0f,0x62,0x11,0x0b,0x29,0xa7,0x01};
static const BYTE body_id[16] =
    {0x60,0xb7,0x3d,0x19,0x92,0x84,0x43,0x90,0xbe,0x0f,0x62,0x11,0x0b,0x29,0xa7,0x02};
const BYTE ghost_picker_list_id[16] =
    {0x60,0xb7,0x3d,0x19,0x92,0x84,0x43,0x90,0xbe,0x0f,0x62,0x11,0x0b,0x29,0xa7,0x03};

enum Field {
    TITLE, AVAILABLE_POINTS, GUIDANCE, ROW_NAME, ROW_BONUS, DETAIL_NAME, DESCRIPTION, CURRENT, NEXT,
    SPEND_LABEL, REFUND_LABEL, BACK_LABEL, FOCUSED, CAN_SPEND, CAN_REFUND
};
enum Action { SELECT_ROW, SPEND_POINT, REFUND_POINT };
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

/* Notebook body styles vary with the text-size setting. Keep each description
   line short enough for the largest body face within the detail column. */
static void description_line(int stat, int desired, char *out)
{
    const char *start = ghost_description(stat);
    for (int line = 0; ; ++line) {
        size_t count = strlen(start);
        if (count > 30) {
            count = 30;
            while (count && start[count] != ' ') --count;
            if (!count) count = 30;
        }
        if (line == desired || !count) {
            memcpy(out, start, count);
            out[count] = 0;
            return;
        }
        start += count;
        while (*start == ' ') ++start;
    }
}

static BYTE evaluate(GhostObject self, GhostObject menu, GhostObject tag, GhostObject data, GhostObject out)
{
    (void)menu; (void)tag; (void)data;
    enum Field field = (enum Field)self[20];
    int slot = self[21], selected = view.selected;
    bool valid = current_save();
    if (field >= FOCUSED) {
        bool value = field == FOCUSED ? selected == slot :
                     valid && (field == CAN_SPEND ? view.available > 0 : view.rank[selected] > 0);
        *(int *)out = 1;
        out[4] = (BYTE)value;
        return 1;
    }
    int stat = field == ROW_BONUS ? slot : selected;
    char message[180], bonus[40];
    const char *label = message;
    switch (field) {
    case TITLE: label = "Ghost Levels"; break;
    case GUIDANCE: label = "Each level after 60 earns one point for a permanent upgrade."; break;
    case AVAILABLE_POINTS:
        if (!valid) label = "Reopen Ghost Levels to read the current save";
        else if (view.earned == 0) label = "Earn your first Ghost Point at level 61";
        else snprintf(message, sizeof message, "%d Ghost %s available", view.available,
                      view.available == 1 ? "Point" : "Points");
        break;
    case ROW_NAME: label = ghost_options[slot].name; break;
    case DETAIL_NAME: label = ghost_options[selected].name; break;
    case DESCRIPTION: description_line(selected, slot, message); break;
    case SPEND_LABEL: label = "Spend 1 point"; break;
    case REFUND_LABEL: label = "Refund 1 rank"; break;
    case BACK_LABEL: label = "Back"; break;
    case CURRENT: case ROW_BONUS: case NEXT:
        if (!valid) { label = ""; break; }
        ghost_format_bonus(stat, view.rank[stat] + (field == NEXT), bonus, sizeof bonus);
        if (field == ROW_BONUS)
            snprintf(message, sizeof message, "Rank %d   %s", view.rank[stat], bonus);
        else if (field == CURRENT)
            snprintf(message, sizeof message, "Current rank %d   %s", view.rank[stat], bonus);
        else
            snprintf(message, sizeof message, "Next rank %d   %s", view.rank[stat] + 1, bonus);
        break;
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
    /* A caption or focused row can forward input to an ancestor's handler. */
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
    if (!data || children->count != 1 || !children->items || !children->items[0] ||
        !role(ghost_ref(children->items[0], 0x50), panel_type, body_id)) return;
    /* The dialog host explicitly shows/hides the outer shell. Only its owned
       content has live text, highlight and action state to reevaluate. */
    view.refreshing = true;
    refresh_tree(data, children->items[0]);
    view.refreshing = false;
}

/* The caller obtains selected from the live list. A row focus notification
   carries its own row ID too, so a delayed notification cannot move the preview. */
static bool picker_apply(enum Action action, int bound_row, int selected)
{
    if ((unsigned)selected >= GHOST_STAT_COUNT) return false;
    if (action == SELECT_ROW) {
        if (bound_row != selected || view.selected == selected) return false;
        view.selected = selected;
        return true;
    }
    if ((action != SPEND_POINT && action != REFUND_POINT) || !current_save() || selected != view.selected)
        return false;
    int delta = action == SPEND_POINT ? 1 : -1;
    if (delta > 0 ? view.available <= 0 : view.rank[selected] <= 0) return false;
    if (!ghost_change(view.actor, selected, delta, view.rank[selected], view.earned, view.epoch)) return false;
    unsigned epoch = view.epoch + 1;
    view.valid = epoch == ghost_generation() &&
                 ghost_account(view.actor, &view.earned, view.rank, &view.available) &&
                 epoch == ghost_generation();
    view.epoch = epoch;
    return true;
}

static void execute(GhostObject self, GhostObject menu, GhostObject tag, GhostObject event)
{
    GhostObject panel = current_modal(menu);
    /* A queued notification may belong to a closed page. Prove the callback's
       tag and action belong to the live modal before dereferencing either. */
    if (!panel || !event || view.refreshing || !ghost_picker_contains_tag(panel, tag) ||
        !owns_action(tag, panel, self)) return;
    GhostObject (*find)(GhostObject, const BYTE *) = (void *)(ghost_image + 0x3ba4c0);
    GhostObject list_tag = find(panel, ghost_picker_list_id);
    if (!list_tag || ghost_ref(list_tag, 0) != ghost_image + 0x1844980 ||
        !role(ghost_ref(list_tag, 0x50), list_type, ghost_picker_list_id)) return;
    /* ListTag::SelectIndex publishes this index before focusing the row. */
    enum Action action = (enum Action)self[20];
    if (action != SELECT_ROW) event[0x14] = 1;
    if (!picker_apply(action, self[21], *(int *)(list_tag + 0x150))) return;
    ghost_picker_refresh(menu, panel);
}

typedef struct {
    GhostObject owned[256], text_style, heading_style, hidden;
    int count;
    bool failed;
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

static void color(GhostObject r, BYTE red, BYTE green, BYTE blue, BYTE alpha)
{
    if (!r) return;
    r[0x190] = 1;
    BYTE *p = r + 0x198;
    p[0] = red; p[1] = green; p[2] = blue; p[3] = alpha;
}

static GhostObject visual(Build *b, GhostObject parent, Type t, int x, int y, int w, int h)
{
    GhostObject r = make(b, t);
    bounds(r, x, y, w, h);
    append_ref(parent, 0x1d0, r);
    return r;
}

static GhostObject label(Build *b, GhostObject parent, enum Field f, int slot, int x, int y, int w, int h)
{
    GhostObject text = visual(b, parent, text_type, x, y, w, h);
    set_ref(text, 0x40, f == TITLE && b->heading_style ? b->heading_style : b->text_style);
    set_ref(text, 0x1d0, binding(b, f, slot));
    return text;
}

static void on(Build *b, GhostObject parent, int function, enum Action action, int slot,
               int text_field, int enabled_field, GhostObject native_action)
{
    bool input = function >= 0;
    GhostObject event = make(b, input ? input_type : event_type);
    if (!event) return;
    *(GhostObject *)(event + 0x28) = ghost_image + (input ? 0x20073f0 : 0x2008050);
    if (input) {
        *(int *)(event + 0x60) = function;
        *(int *)(event + 0x64) = 0;
        event[0x80] = text_field >= 0;
        if (text_field >= 0) set_ref(event, 0x70, binding(b, (enum Field)text_field, slot));
        if (enabled_field >= 0) set_ref(event, 0x58, binding(b, (enum Field)enabled_field, slot));
    }
    if (!native_action) native_action = method_resource(b, action_type, &action_methods, action, slot);
    append_ref(event, 0x38, native_action);
    append_ref(parent, 0x1a0, event);
}

/* The Skills reset dialog uses these exact class resources. Body uses the stock
   14/16/20 sizes without a case transform. H2 supplies the main title. */
typedef struct { GhostObject body, heading; } TextClasses;
static void find_text_classes(TextClasses *classes, GhostObject tag, int depth)
{
    static const BYTE body_style_id[16] = {0x6a,0x7d,0x14,0x13,0xcf,0xeb,0x41,0x15,0x85,0x67,0x9c,0x58,0x90,0x14,0xbb,0xaa};
    static const BYTE heading_id[16] = {0x0e,0xf7,0xf3,0x5f,0x85,0xdf,0x4f,0xa4,0x80,0x52,0x47,0xab,0x60,0x13,0x56,0xad};
    if (!tag || depth > 32 || (classes->body && classes->heading)) return;
    GhostObject r = ghost_ref(tag, 0x50);
    if (is_type(r, text_type)) {
        GhostObject style = ghost_ref(r, 0x40);
        if (is_type(style, style_type)) {
            GhostObject value = ghost_ref(style, 0x20);
            if (value && !memcmp(value + 8, body_style_id, sizeof body_style_id)) classes->body = value;
            if (value && !memcmp(value + 8, heading_id, sizeof heading_id)) classes->heading = value;
        }
    }
    const RefArray *children = (const RefArray *)(tag + 0x20);
    for (int i = 0; i < children->count && !(classes->body && classes->heading); ++i)
        find_text_classes(classes, children->items[i], depth + 1);
}

static GhostObject style_binding(Build *b, GhostObject style_class)
{
    if (!style_class) return NULL;
    /* The native TextTag dereferences this wrapper to register its style. Give
       the page its own wrapper, which retains and releases its Value normally. */
    GhostObject binding = make(b, style_type);
    set_ref(binding, 0x20, style_class);
    return binding;
}

static BOOL CALLBACK prepare_methods(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once; (void)parameter; (void)context;
    if (!new_resource) {
        new_resource = (void *)(ghost_image + 0x2034a0);
        release_resource = (void *)(ghost_image + 0x2084c0);
        append_resource = (void *)(ghost_image + 0xfe310);
    }
    memcpy(&bool_methods, ghost_image + bool_type.vtable - sizeof(uintptr_t), sizeof bool_methods);
    memcpy(&string_methods, ghost_image + string_type.vtable - sizeof(uintptr_t), sizeof string_methods);
    memcpy(&action_methods, ghost_image + action_type.vtable - sizeof(uintptr_t), 6 * sizeof(uintptr_t));
    bool_methods.slot[4] = string_methods.slot[4] = (uintptr_t)(ghost_image + 0x503c0);
    bool_methods.slot[6] = string_methods.slot[6] = (uintptr_t)evaluate;
    action_methods.slot[4] = (uintptr_t)execute;
    return TRUE;
}

static void build_row(Build *b, GhostObject items, int i)
{
    /* Stock list items leave X/Y unset so the native list positions each row. */
    GhostObject row = visual(b, items, row_type, INT_MIN, INT_MIN, 640, 43);
    GhostObject highlight = visual(b, row, panel_type, 0, 0, 640, 42);
    color(highlight, 69, 87, 90, 235);
    set_ref(highlight, 0x48, binding(b, FOCUSED, i));
    label(b, row, ROW_NAME, i, 12, 4, 390, 38);
    GhostObject value = label(b, row, ROW_BONUS, i, 403, 4, 220, 38);
    if (value) *(int *)(value + 0x1d8) = 3; /* ETextHAlignment.right */
    on(b, row, -1, SELECT_ROW, i, -1, -1, NULL);
}

static void pointer_button(Build *b, GhostObject panel, int x, int y, int width, enum Field caption,
                           enum Action action, int enabled, GhostObject native_action)
{
    GhostObject button = visual(b, panel, panel_type, x, y, width, 47);
    color(button, 50, 65, 71, 245);
    if (enabled >= 0) set_ref(button, 0x38, binding(b, (enum Field)enabled, 0));
    GhostObject text = label(b, button, caption, 0, 0, 4, width, 39);
    if (text) *(int *)(text + 0x1d8) = 2;
    /* Stock Notebook panels 19767 / 19805 use this same pointer press event. */
    on(b, button, 36, action, 0, -1, enabled, native_action);
}

GhostObject ghost_picker_content(GhostObject notebook_tag, GhostObject close_action)
{
    if (!ghost_image || !InitOnceExecuteOnce(&methods_once, prepare_methods, NULL, NULL)) return NULL;
    Build b = {0};
    TextClasses classes = {0};
    find_text_classes(&classes, notebook_tag, 0);
    b.text_style = style_binding(&b, classes.body);
    b.heading_style = style_binding(&b, classes.heading);
    b.hidden = make(&b, bool_type);
    if (b.hidden) b.hidden[0x20] = 0;
    GhostObject shell = visual(&b, NULL, panel_type, INT_MIN, INT_MIN, 1160, 730);
    if (shell) {
        memcpy(shell + 8, shell_id, sizeof shell_id);
        *(int *)(shell + 0x114) = 3; /* center */
        *(int *)(shell + 0x118) = 3; /* middle */
        shell[0x170] = 1;
        color(shell, 17, 27, 32, 250);
        set_ref(shell, 0x48, b.hidden);
    }
    GhostObject panel = visual(&b, shell, panel_type, 0, 0, 1160, 730);
    if (panel) memcpy(panel + 8, body_id, sizeof body_id);
    label(&b, panel, TITLE, 0, 36, 11, 630, 40);
    label(&b, panel, GUIDANCE, 0, 36, 51, 1088, 32);
    GhostObject points = label(&b, panel, AVAILABLE_POINTS, 0, 580, 14, 544, 38);
    if (points) *(int *)(points + 0x1d8) = 3;
    GhostObject rule = visual(&b, panel, panel_type, 36, 86, 1088, 2);
    color(rule, 167, 149, 108, 230);
    GhostObject items = visual(&b, panel, list_type, 36, 96, 644, 602);
    if (items) {
        memcpy(items + 8, ghost_picker_list_id, sizeof ghost_picker_list_id);
        *(int *)(items + 0x110) = 1; /* clip */
        items[0x1f8] = 1; /* SelectIndexOnHover */
        items[0x1f9] = 0; /* Row clicks browse. Only the Spend button purchases. */
        items[0x1fa] = 1; /* Wrapping */
        items[0x1fb] = 1; /* ValueSelectsIndex */
        items[0x1fe] = 2; /* Vertical */
    }
    for (int i = 0; i < GHOST_STAT_COUNT && !b.failed; ++i) build_row(&b, items, i);
    label(&b, panel, DETAIL_NAME, 0, 720, 108, 400, 64);
    for (int line = 0; line < 4; ++line)
        label(&b, panel, DESCRIPTION, line, 720, 184 + line * 32, 400, 32);
    label(&b, panel, CURRENT, 0, 720, 412, 400, 48);
    label(&b, panel, NEXT, 0, 720, 467, 400, 48);
    pointer_button(&b, panel, 720, 549, 191, SPEND_LABEL, SPEND_POINT, CAN_SPEND, NULL);
    pointer_button(&b, panel, 925, 549, 191, REFUND_LABEL, REFUND_POINT, CAN_REFUND, NULL);
    on(&b, panel, 12, SPEND_POINT, 0, SPEND_LABEL, CAN_SPEND, NULL);
    on(&b, panel, 21, REFUND_POINT, 0, REFUND_LABEL, CAN_REFUND, NULL);
    if (close_action) {
        pointer_button(&b, panel, 720, 635, 126, BACK_LABEL, SELECT_ROW, -1, close_action);
        on(&b, panel, 14, SELECT_ROW, 0, BACK_LABEL, -1, close_action);
    }
    if (!b.failed) retain(shell);
    for (int i = 0; i < b.count; ++i) release_resource(b.owned[i]);
    return b.failed ? NULL : shell;
}
