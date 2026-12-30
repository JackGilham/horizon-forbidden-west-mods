#include "Runtime.h"
#include "Dialog.h"
#include <MinHook.h>
#include <stdio.h>
#include <string.h>

/* Skills overview, its stock Enter Tree action, and the graph used by Reset Skills. */
static const BYTE overview_id[16] = {0x12,0x55,0xb7,0x6d,0x0b,0xe7,0x4b,0xfa,0x9d,0xbd,0x28,0x95,0x12,0xce,0xb3,0x67};
static const BYTE accept_id[16] = {0x15,0x87,0xa2,0xac,0x5b,0x52,0x49,0xe6,0xad,0xcd,0x44,0xae,0x86,0x79,0x00,0x25};
static const BYTE graph_id[16] = {0x8e,0x1d,0xe1,0xda,0xb5,0xe9,0x4c,0x24,0x99,0x25,0xf6,0x8d,0x1e,0xdc,0x87,0xf3};
static const BYTE own_id[16] = {0xa3,0x62,0x17,0x6d,0x8b,0x4f,0x45,0x8d,0xa1,0xfb,0xd3,0x34,0x71,0x0c,0x86,0};
static SRWLOCK reset_lock = SRWLOCK_INIT;
typedef struct { int count, capacity; GhostObject *items; } RefArray;
static GhostObject (*new_resource)(GhostObject);
static void (*release_resource)(GhostObject);
static void (*append_resource)(RefArray *, GhostObject);
static void (*stock_register)(GhostObject, GhostObject *, GhostObject);
static int (*find_registered)(GhostObject, GhostObject *);
static bool registration_hook;
static volatile LONG registration_status, reset_warning;
typedef struct { uintptr_t locator, slots[7]; } Methods;
static Methods text_methods, action_methods, reset_methods, reset_text_methods;
static const BYTE reset_button_id[16] = {0xbe,0xbd,0xdc,0x46,0xce,0xbc,0x4f,0xf5,0xad,0xe7,0xac,0x0d,0x73,0x4d,0x89,0x98};
static bool graph_resource(GhostObject resource)
{
    return resource && ghost_ref(resource, 0) == ghost_image + 0x19be7b8 &&
           !memcmp(resource + 8, graph_id, 16);
}

static bool overview_resource(GhostObject resource)
{
    return resource && ghost_ref(resource, 0) == ghost_image + 0x1837d58 &&
           !memcmp(resource + 8, overview_id, sizeof overview_id);
}

static bool overview_tag(GhostObject tag)
{
    return tag && ghost_ref(tag, 0) == ghost_image + 0x18420b8 &&
           overview_resource(ghost_ref(tag, 0x50));
}

typedef BYTE (*Evaluate)(GhostObject, GhostObject, GhostObject, GhostObject, GhostObject);
static Evaluate stock_reset_availability, stock_reset_text;
static int allocated_points(void)
{
    int earned, available, ranks[GHOST_STAT_COUNT];
    return ghost_preview(ghost_actor(), &earned, ranks, &available) ? earned - available : 0;
}

void ghost_append_text(GhostObject out, const char *label)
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
    if (result && ghost_active() && out && *(int *)out == 4 && ghost_reset_ready(tag)) {
        int spent = allocated_points();
        if (spent) {
            char suffix[64];
            snprintf(suffix, sizeof suffix, " (+%d ghost %s)", spent, spent == 1 ? "point" : "points");
            ghost_append_text(out, suffix);
        }
    }
    return result;
}

static BYTE reset_available(GhostObject self, GhostObject menu, GhostObject tag, GhostObject data, GhostObject out)
{
    BYTE result = stock_reset_availability(self, menu, tag, data, out);
    if (result && ghost_active() && out && *(int *)out == 1 && !out[4] && ghost_reset_ready(tag) && allocated_points()) {
        out[4] = 1;
        return 1;
    }
    return result;
}

static BYTE depends(GhostObject self, GhostObject resource)
{
    (void)self;
    return overview_resource(resource);
}

static BYTE evaluate(GhostObject self, GhostObject menu, GhostObject tag, GhostObject data, GhostObject out)
{
    (void)self; (void)menu; (void)tag; (void)data;
    if (!out) return 0;
    int earned, available, ranks[GHOST_STAT_COUNT];
    char label[80] = "Ghost Levels";
    if (ghost_preview(ghost_actor(), &earned, ranks, &available) && available > 0)
        snprintf(label, sizeof label, "Ghost Levels (%d %s available)", available, available == 1 ? "point" : "points");
    ghost_append_text(out, label);
    return 1;
}

static void execute(GhostObject self, GhostObject menu, GhostObject tag, GhostObject input)
{
    (void)self;
    if (!ghost_active() || !menu) return;
    /* A mouse click can originate from the focused child of the grid. */
    for (int depth = 0; tag && depth < 32; ++depth, tag = ghost_ref(tag, 0x30)) {
        if (overview_tag(tag)) {
            if (ghost_open_picker(menu, tag) && input) input[0x14] = 1;
            return;
        }
    }
}

/* The engine owns appended references. Temporary construction refs are released
   together, including when a precondition fails before publishing any event. */
typedef struct { GhostObject owned[3]; int count; } Build;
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

static bool install_reset_bindings(GhostObject graph, GhostObject button)
{
    /* Both of this button's stock has_skills_bought bindings are private to
       Reset Skills. Preserve their XPath evaluation and dependency tracking. */
    if (!button || memcmp(button + 8, reset_button_id, 16)) return false;
    GhostObject gates[2] = {ghost_ref(button, 0x58), ghost_ref(button, 0x78)};
    GhostObject label = ghost_ref(button, 0x70);
    if (!label || (ghost_ref(label, 0) != ghost_image + 0x183d6e8 &&
                   ghost_ref(label, 0) != (GhostObject)reset_text_methods.slots)) return false;
    for (int i = 0; i < 2; ++i)
        if (!gates[i] || (ghost_ref(gates[i], 0) != ghost_image + 0x183c098 &&
                          ghost_ref(gates[i], 0) != (GhostObject)reset_methods.slots) ||
            ghost_ref(gates[i], 0x30) != graph) return false;
    for (int i = 0; i < 2; ++i)
        InterlockedExchangePointer((void *volatile *)gates[i], reset_methods.slots);
    InterlockedExchangePointer((void *volatile *)label, reset_text_methods.slots);
    return true;
}

/* Enter Tree plays this as the overview gives way to a skill tree. */
static GhostObject entry_sound(GhostObject enter_tree)
{
    const RefArray *actions = (const RefArray *)(enter_tree + 0x38);
    for (int i = 0; actions->items && i < actions->count && i < actions->capacity; ++i)
        if (actions->items[i] && ghost_ref(actions->items[i], 0) == ghost_image + 0x1833d20) return actions->items[i];
    return NULL;
}

static bool register_opener(GhostObject map, GhostObject tag, GhostObject enter_tree)
{
    Build build = {0};
    GhostObject event = create(&build, 0x2008f40, 0x183d4a8, 1, NULL);
    GhostObject action = create(&build, 0x2003870, 0x18336e8, 2, &action_methods);
    GhostObject text = create(&build, 0x200a3e0, 0x183e998, 3, &text_methods);
    bool ready = event && action && text;
    if (ready) {
        *(GhostObject *)(event + 0x28) = ghost_image + 0x20073f0; /* TagEventInput */
        *(int *)(event + 0x60) = 30; /* FUNCTION_ANALOG_RIGHT */
        *(int *)(event + 0x64) = 0;  /* OnButtonPressed */
        event[0x80] = 1; /* Show a clickable native legend, including with mouse and keyboard. */
        event[0x81] = 0;
        set_ref(event, 0x70, text);
        append_ref(event, 0x38, action);
        GhostObject sound = entry_sound(enter_tree);
        if (sound) append_ref(event, 0x38, sound);
        stock_register(map, &event, tag);
    }
    for (int i = 0; i < build.count; ++i) release_resource(build.owned[i]);
    return ready;
}

static void register_skill_event(GhostObject map, GhostObject *entry, GhostObject tag)
{
    GhostObject enter_tree = NULL;
    GhostObject resource = tag ? ghost_ref(tag, 0x50) : NULL;
    if (resource && entry && *entry) {
        bool overview = overview_tag(tag);
        bool graph = ghost_ref(tag, 0) == ghost_image + 0x19be6e8 && graph_resource(resource);
        if ((overview || graph) && ghost_reset_ready(tag)) {
            const RefArray *events = (const RefArray *)(resource + 0x1a0);
            if (events->items && events->count <= events->capacity) {
                if (overview && events->count >= 4 && entry == events->items + 3 &&
                    ghost_ref(*entry, 0) == ghost_image + 0x183d4a8 &&
                    !memcmp(*entry + 8, accept_id, sizeof accept_id) &&
                    ghost_ref(*entry, 0x28) == ghost_image + 0x20073f0 &&
                    *(int *)(*entry + 0x60) == 12 && *(int *)(*entry + 0x64) == 0 &&
                    find_registered(map, entry) == -1)
                    enter_tree = *entry;
                if (graph && events->count >= 17 && entry == events->items + 13) {
                    AcquireSRWLockExclusive(&reset_lock);
                    bool ok = install_reset_bindings(resource, *entry);
                    ReleaseSRWLockExclusive(&reset_lock);
                    if (!ok && !InterlockedExchange(&reset_warning, 1))
                        ghost_menu_log("\r\nReset Skills bindings differed from the expected layout.");
                }
            }
        }
    }
    stock_register(map, entry, tag);
    if (enter_tree) {
        bool ok = register_opener(map, tag, enter_tree);
        LONG status = ok ? 1 : 2;
        if (InterlockedExchange(&registration_status, status) != status)
            ghost_menu_log(ok ? "\r\nRegistered Ghost Levels on the Skills overview." :
                                "\r\nCould not register Ghost Levels on the Skills overview.");
    }
}

static void register_event(GhostObject map, GhostObject *entry, GhostObject tag)
{
    if (__builtin_return_address(0) == ghost_image + 0x3bf8ee && ghost_active() && tag &&
        (ghost_ref(tag, 0) == ghost_image + 0x18420b8 || ghost_ref(tag, 0) == ghost_image + 0x19be6e8))
        register_skill_event(map, entry, tag);
    else
        stock_register(map, entry, tag);
}

bool ghost_prepare_menu(void)
{
    GhostObject routine = ghost_image + 0x3be2f0;
    if (memcmp(routine, "\x40\x53\x56\x57\x48\x83\xec\x70", 8) ||
        memcmp(ghost_image + 0x3bf8e9, "\xe8\x02\xea\xff\xff\x48\x83\xc7\x08", 9)) return false;
    find_registered = (void *)(ghost_image + 0x3c9c10);
    new_resource = (void *)(ghost_image + 0x2034a0);
    release_resource = (void *)(ghost_image + 0x2084c0);
    append_resource = (void *)(ghost_image + 0xfe310);
    memcpy(&reset_methods, ghost_image + 0x183c098 - sizeof(uintptr_t), sizeof reset_methods);
    stock_reset_availability = (Evaluate)reset_methods.slots[6];
    reset_methods.slots[6] = (uintptr_t)reset_available;
    memcpy(&reset_text_methods, ghost_image + 0x183d6e8 - sizeof(uintptr_t), sizeof reset_text_methods);
    stock_reset_text = (Evaluate)reset_text_methods.slots[6];
    reset_text_methods.slots[6] = (uintptr_t)reset_label;
    memcpy(&text_methods, ghost_image + 0x183e998 - sizeof(uintptr_t), sizeof text_methods);
    memcpy(&action_methods, ghost_image + 0x18336e8 - sizeof(uintptr_t), 6 * sizeof(uintptr_t));
    text_methods.slots[4] = (uintptr_t)(ghost_image + 0x503c0);
    text_methods.slots[5] = (uintptr_t)depends;
    text_methods.slots[6] = (uintptr_t)evaluate;
    action_methods.slots[4] = (uintptr_t)execute;
    registration_hook = MH_CreateHook(routine, (void *)register_event, (void **)&stock_register) == MH_OK;
    return registration_hook && MH_QueueEnableHook(routine) == MH_OK;
}

void ghost_remove_menu(void)
{
    if (registration_hook) MH_RemoveHook(ghost_image + 0x3be2f0);
}
