#include "Runtime.h"
#include <stdio.h>
#include <string.h>

/* MenuSkillGraphResource in stock group 71865. Extend only its own factory;
   the Valor Surge Switcher's graph and equip callbacks remain independent. */
static const BYTE graph_id[16] = {0x8e,0x1d,0xe1,0xda,0xb5,0xe9,0x4c,0x24,0x99,0x25,0xf6,0x8d,0x1e,0xdc,0x87,0xf3};
static const BYTE own_id[16] = {0xa3,0x62,0x17,0x6d,0x8b,0x4f,0x45,0x8d,0xa1,0xfb,0xd3,0x34,0x71,0x0c,0x86,0};
static SRWLOCK build_lock = SRWLOCK_INIT;
typedef struct { int count, capacity; GhostObject *items; } RefArray;
static GhostObject (*new_resource)(GhostObject);
static void (*release_resource)(GhostObject);
static void (*append_resource)(RefArray *, GhostObject);
typedef struct { uintptr_t locator, slots[7]; } Methods;
static Methods flag_methods, text_methods, action_methods, reset_methods, reset_text_methods;
static const BYTE reset_button_id[16] = {0xbe,0xbd,0xdc,0x46,0xce,0xbc,0x4f,0xf5,0xad,0xe7,0xac,0x0d,0x73,0x4d,0x89,0x98};
static struct { GhostObject tag, actor; int stat, rank, earned, direction; unsigned generation; } hold;

static bool graph_resource(GhostObject resource)
{
    return resource && ghost_ref(resource, 0) == ghost_image + 0x19be7b8 &&
           !memcmp(resource + 8, graph_id, 16);
}

static int selection(GhostObject tag)
{
    if (!tag || ghost_ref(tag, 0) != ghost_image + 0x19be6e8 ||
        !graph_resource(ghost_ref(tag, 0x50))) return -1;
    GhostObject perk = ghost_ref(tag, 0x368);
    GhostObject name = perk ? ghost_ref(perk, 0x78) : NULL;
    return name ? ghost_skill(name + 8) : -1;
}

enum Binding { SPEND_VISIBLE, SPEND_ENABLED, REFUND_VISIBLE, REFUND_ENABLED, SPEND_TEXT, REFUND_TEXT,
               SPEND_START, SPEND_ABORT, SPEND_END, REFUND_START, REFUND_ABORT, REFUND_END };

typedef BYTE (*Evaluate)(GhostObject, GhostObject, GhostObject, GhostObject, GhostObject);
static Evaluate stock_reset_availability, stock_reset_text;
static int allocated_points(void)
{
    int earned, available, ranks[GHOST_STAT_COUNT];
    return ghost_preview(ghost_actor(), &earned, ranks, &available) ? earned - available : 0;
}

static void add_text(GhostObject out, const char *label)
{
    void (*make)(char **, const char *) = (void *)(ghost_image + 0x107750);
    void (*append)(GhostObject, char **) = (void *)(ghost_image + 0x37e3f0);
    void (*drop)(char **) = (void *)(ghost_image + 0x107850);
    char *text = NULL;
    make(&text, label);
    append(out, &text);
    drop(&text);
}

static BYTE reset_label(GhostObject self, GhostObject menu, GhostObject tag, GhostObject data, GhostObject out)
{
    BYTE result = stock_reset_text(self, menu, tag, data, out);
    if (result && ghost_active() && out && *(int *)out == 4) {
        int spent = allocated_points();
        if (spent) {
            char suffix[64];
            snprintf(suffix, sizeof suffix, " (+%d ghost %s)", spent, spent == 1 ? "point" : "points");
            add_text(out, suffix);
        }
    }
    return result;
}

static BYTE reset_available(GhostObject self, GhostObject menu, GhostObject tag, GhostObject data, GhostObject out)
{
    BYTE result = stock_reset_availability(self, menu, tag, data, out);
    if (result && ghost_active() && out && *(int *)out == 1 && !out[4] && allocated_points()) {
        out[4] = 1;
        return 1;
    }
    return result;
}

static BYTE depends(GhostObject self, GhostObject resource)
{
    (void)self;
    return graph_resource(resource);
}

static BYTE evaluate(GhostObject self, GhostObject menu, GhostObject tag, GhostObject data, GhostObject out)
{
    (void)menu; (void)data;
    int kind = self[23], stat = selection(tag);
    int earned = 0, available = 0, ranks[GHOST_STAT_COUNT] = {0};
    bool show = stat >= 0 && ghost_preview(ghost_actor(), &earned, ranks, &available) && earned > 0;
    int rank = show ? ranks[stat] : 0;
    if (kind <= REFUND_ENABLED) {
        bool enabled = show;
        if (kind == SPEND_ENABLED) enabled = show && available > 0;
        if (kind == REFUND_VISIBLE || kind == REFUND_ENABLED) enabled = show && rank > 0;
        *(int *)out = 1;
        out[4] = enabled;
    } else {
        char label[160] = "";
        if (show && kind == REFUND_TEXT) {
            snprintf(label, sizeof label, "Refund ghost rank %d", rank);
        } else if (show) {
            const char *unit = stat == GHOST_HEALTH ? " HP" : "%";
            if (available) snprintf(label, sizeof label, "%s +%.0f → +%.0f%s  ·  %d ghost %s",
                ghost_options[stat].name, ghost_bonus(stat, rank), ghost_bonus(stat, rank + 1),
                unit, available, available == 1 ? "point" : "points");
            else snprintf(label, sizeof label, "%s +%.0f%s  ·  0 ghost points",
                          ghost_options[stat].name, ghost_bonus(stat, rank), unit);
        }
        add_text(out, label);
    }
    return 1;
}

static void execute(GhostObject self, GhostObject menu, GhostObject tag, GhostObject input)
{
    int kind = self[23], direction = kind >= REFUND_START ? -1 : 1;
    if (kind == SPEND_ABORT || kind == REFUND_ABORT) {
        if (hold.tag == tag && hold.direction == direction) hold.tag = NULL;
        return;
    }
    int stat = selection(tag), earned, ranks[GHOST_STAT_COUNT], available;
    GhostObject actor = ghost_actor();
    if (stat < 0 || !ghost_account(actor, &earned, ranks, &available)) { hold.tag = NULL; return; }
    if (kind == SPEND_START || kind == REFUND_START) {
        if (direction > 0 ? !available : !ranks[stat]) { hold.tag = NULL; return; }
        hold.tag = tag; hold.actor = actor; hold.stat = stat; hold.rank = ranks[stat];
        hold.earned = earned; hold.direction = direction;
        hold.generation = ghost_generation();
    } else {
        bool same = hold.tag == tag && hold.actor == actor && hold.stat == stat && hold.direction == direction &&
                    hold.generation == ghost_generation();
        hold.tag = NULL;
        if (!same || !ghost_change(actor, stat, direction, hold.rank, hold.earned, hold.generation)) return;
        void (*refresh)(GhostObject, GhostObject) = (void *)(ghost_image + 0x393e30);
        if (menu && ghost_ref(menu, 0xa0)) refresh(ghost_ref(menu, 0xa0), tag);
    }
    if (input) input[0x14] = 1;
}

/* The engine owns appended references. Temporary construction refs are released
   together, including when a precondition fails before publishing any event. */
typedef struct { GhostObject owned[40]; int count; } Build;
static GhostObject create(Build *b, unsigned descriptor, unsigned table, BYTE id, Methods *methods)
{
    if (b->count >= (int)ARRAYSIZE(b->owned)) return NULL;
    GhostObject obj = new_resource(ghost_image + descriptor);
    if (!obj) return NULL;
    InterlockedIncrement((volatile LONG *)(obj + 0x18));
    b->owned[b->count++] = obj;
    if (ghost_ref(obj, 0) != ghost_image + table) return NULL;
    memcpy(obj + 8, own_id, 16);
    obj[22] = (BYTE)b->count;
    obj[23] = id;
    if (methods) *(uintptr_t **)obj = methods->slots;
    return obj;
}

static void set_ref(GhostObject object, unsigned offset, GhostObject value)
{
    GhostObject old = ghost_ref(object, offset);
    if (value) InterlockedIncrement((volatile LONG *)(value + 0x18));
    *(GhostObject *)(object + offset) = value;
    if (old) release_resource(old);
}

static void append_ref(GhostObject object, unsigned offset, GhostObject value)
{
    InterlockedIncrement((volatile LONG *)(value + 0x18));
    append_resource((RefArray *)(object + offset), value);
}

static bool attach(GhostObject graph)
{
    RefArray *events = (RefArray *)(graph + 0x1a0);
    if (events->count < 17 || events->count > events->capacity || !events->items) return false;
    for (int i = 17; i < events->count; ++i)
        if (events->items[i] && !memcmp(events->items[i] + 8, own_id, 14)) return true;
    for (int i = 0; i < 3; ++i) {
        GhostObject source = events->items[10 + i];
        if (!source || ghost_ref(source, 0) != ghost_image + 0x183d4a8 ||
            *(int *)(source + 0x60) != 21 || ghost_ref(source, 0x28) != ghost_image + 0x20073f0)
            return false;
    }
    /* Both of this button's stock has_skills_bought bindings are private to
       Reset Skills. Preserve their XPath evaluation and dependency tracking. */
    GhostObject button = events->items[13];
    if (!button || memcmp(button + 8, reset_button_id, 16)) return false;
    GhostObject gates[2] = {ghost_ref(button, 0x58), ghost_ref(button, 0x78)};
    GhostObject label = ghost_ref(button, 0x70);
    if (!label || ghost_ref(label, 0) != ghost_image + 0x183d6e8) return false;
    for (int i = 0; i < 2; ++i)
        if (!gates[i] || ghost_ref(gates[i], 0) != ghost_image + 0x183c098 ||
            ghost_ref(gates[i], 0x30) != graph) return false;
    Build b = {0};
    GhostObject extra[6] = {0};
    bool ok = true;
    for (int i = 0; i < 6; ++i) {
        bool refund = i >= 3;
        GhostObject source = events->items[10 + (i % 3)];
        GhostObject ev = create(&b, 0x2008f40, 0x183d4a8, (BYTE)(40+i), NULL);
        GhostObject action = create(&b, 0x2003870, 0x18336e8, (BYTE)(SPEND_START+i), &action_methods);
        GhostObject enabled = create(&b, 0x2007340, 0x1837d18, refund ? REFUND_ENABLED : SPEND_ENABLED, &flag_methods);
        GhostObject visible = create(&b, 0x2007340, 0x1837d18, refund ? REFUND_VISIBLE : SPEND_VISIBLE, &flag_methods);
        GhostObject text = create(&b, 0x200a3e0, 0x183e998, refund ? REFUND_TEXT : SPEND_TEXT, &text_methods);
        if (!ev || !action || !enabled || !visible || !text) { ok = false; break; }
        *(GhostObject *)(ev + 0x28) = ghost_image + 0x20073f0;
        *(int *)(ev + 0x60) = refund ? 31 : 21; /* Left stick press / Menu options. Both support legend clicks. */
        *(int *)(ev + 0x64) = *(int *)(source + 0x64);
        set_ref(ev, 0x58, enabled);
        set_ref(ev, 0x68, ghost_ref(source, 0x68)); /* stock hold timing */
        set_ref(ev, 0x70, text);
        set_ref(ev, 0x78, visible);
        ev[0x80] = 1;
        append_ref(ev, 0x38, action);
        extra[i] = ev;
    }
    if (ok) {
        for (int i = 0; i < 6; ++i) append_ref(graph, 0x1a0, extra[i]);
        for (int i = 0; i < 2; ++i) *(uintptr_t **)gates[i] = reset_methods.slots;
        *(uintptr_t **)label = reset_text_methods.slots;
    }
    for (int i = 0; i < b.count; ++i) release_resource(b.owned[i]);
    return ok;
}

static GhostObject factory(GhostObject resource, GhostObject owner)
{
    if (ghost_active() && graph_resource(resource)) {
        AcquireSRWLockExclusive(&build_lock);
        bool ok = attach(resource);
        ReleaseSRWLockExclusive(&build_lock);
        if (!ok) OutputDebugStringA("Ghost Progression: Skills layout did not match.");
    }
    return ((GhostObject (*)(GhostObject, GhostObject))(ghost_image + 0x384840))(resource, owner);
}

bool ghost_install_menu(void)
{
    new_resource = (void *)(ghost_image + 0x2034a0);
    release_resource = (void *)(ghost_image + 0x2084c0);
    append_resource = (void *)(ghost_image + 0xfe310);
    memcpy(&reset_methods, ghost_image + 0x183c098 - sizeof(uintptr_t), sizeof reset_methods);
    stock_reset_availability = (Evaluate)reset_methods.slots[6];
    reset_methods.slots[6] = (uintptr_t)reset_available;
    memcpy(&reset_text_methods, ghost_image + 0x183d6e8 - sizeof(uintptr_t), sizeof reset_text_methods);
    stock_reset_text = (Evaluate)reset_text_methods.slots[6];
    reset_text_methods.slots[6] = (uintptr_t)reset_label;
    memcpy(&flag_methods, ghost_image + 0x1837d18 - sizeof(uintptr_t), sizeof flag_methods);
    memcpy(&text_methods, ghost_image + 0x183e998 - sizeof(uintptr_t), sizeof text_methods);
    memcpy(&action_methods, ghost_image + 0x18336e8 - sizeof(uintptr_t), 6 * sizeof(uintptr_t));
    flag_methods.slots[4] = text_methods.slots[4] = (uintptr_t)(ghost_image + 0x503c0);
    flag_methods.slots[5] = text_methods.slots[5] = (uintptr_t)depends;
    flag_methods.slots[6] = text_methods.slots[6] = (uintptr_t)evaluate;
    action_methods.slots[4] = (uintptr_t)execute;
    void **slot = (void **)(ghost_image + 0x19be7b8 + 0x30);
    void *stock = ghost_image + 0x384840;
    DWORD old, ignored;
    if (*slot != stock || !VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) return false;
    bool installed = InterlockedCompareExchangePointer(slot, (void *)factory, stock) == stock;
    if (!VirtualProtect(slot, sizeof *slot, old, &ignored)) {
        if (installed) InterlockedCompareExchangePointer(slot, stock, (void *)factory);
        VirtualProtect(slot, sizeof *slot, old, &ignored);
        return false;
    }
    return installed;
}
