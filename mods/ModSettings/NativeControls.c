#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "ControlsView.h"
#include "Keyboard.h"

/* Copy only the primary table on objects belonging to the Mods pane. The native
   destructor, reference management, RTTI getter and MS RTTI locator are retained. */
typedef struct Methods {
    int kind, slot;
    uintptr_t locator;
    uintptr_t functions[7];
} Methods;

static Methods bindings[MC_ROW_VALUE_VISIBLE + 1][MC_ROWS], actions[MC_INITIALIZE + 1][MC_ROWS];
static unsigned char *image;
static void *pane_resources[8];
static size_t next_pane;
static void *active_pane;
static int refreshing, refresh_again;
static int keyboard_attached;
int mc_typing_in_pane(void *pane_tag)
{
    return pane_tag && pane_tag == active_pane && mc_view_typing();
}
/* Typed entry points for the stock menu. The host fixture supplies equivalents
   so it exercises the same event dispatcher and listener lifetime. */
static struct {
    unsigned char **system;
    void (*add_tag)(void *, void *);
    void (*remove_tag)(void *, void *);
    void (*refresh)(void *, void *);
    unsigned char *(*find)(void *, unsigned char *);
    void (*select_index)(void *, int, int);
} runtime;

static void close_keyboard(void)
{
    if (keyboard_attached) mk_end();
    keyboard_attached = 0;
}

static void sync_keyboard(void)
{
    if (!mc_view_typing()) { close_keyboard(); return; }
}

static int drain_keyboard(void)
{
    unsigned key;
    int changed = 0;
    while (mc_view_typing() && mk_next(&key)) changed |= mc_view_key(key);
    return changed;
}

static const Methods *methods(void *object)
{
    return (const Methods *)((const unsigned char *)*(void **)object - offsetof(Methods, functions));
}

static int boolean_field(int field)
{
    return field == MC_ROW_VISIBLE || field == MC_ROW_FOCUSED || field == MC_ROW_VALUE_VISIBLE;
}

static unsigned char evaluate(void *self, void *menu, void *tag, void *source, void *out)
{
    (void)menu; (void)tag; (void)source;
    const Methods *m = methods(self);
    if (boolean_field(m->kind)) {
        *(int *)out = 1;
        ((unsigned char *)out)[4] = (unsigned char)mc_view_bool((enum McField)m->kind, m->slot);
    } else {
        /* MenuStringBinding::Evaluate converts an engine String to a typed menu value. */
        void (*make)(char **, const char *) = (void *)(image + 0x107750);
        void (*append)(void *, char **) = (void *)(image + 0x37e3f0);
        void (*release)(char **) = (void *)(image + 0x107850);
        char *s = NULL;
        make(&s, mc_view_text((enum McField)m->kind, m->slot));
        append(out, &s);
        release(&s);
    }
    return 1;
}

static int initialize(void *object, Methods *m, int kind, int slot, size_t base, size_t count)
{
    if (!object) return 0;
    if (!image) {
        image = (unsigned char *)GetModuleHandleW(NULL);
        if (!image) return 0;
        runtime.system = (unsigned char **)(image + 0x897a660);
        runtime.add_tag = (void *)(image + 0xfe310);
        runtime.remove_tag = (void *)(image + 0x3a0910);
        runtime.refresh = (void *)(image + 0x393e30);
        runtime.find = (void *)(image + 0x3ba4c0);
        runtime.select_index = (void *)(image + 0x3b3420);
    }
    uintptr_t *original = *(uintptr_t **)object;
    if (!image || original != (uintptr_t *)(image + base)) return 0;
    /* Both layout builds are serialized by layout_lock. Once visible to the
       game's reader, the table must remain immutable across all later builds. */
    if (m->functions[0]) { *(uintptr_t **)object = m->functions; return 2; }
    m->kind = kind;
    m->slot = slot;
    m->locator = original[-1];
    memcpy(m->functions, original, count * sizeof *original);
    return 1;
}

int mc_install_binding(void *object, enum McField field, int slot)
{
    if (field < MC_TAB_LABEL || field > MC_ROW_VALUE_VISIBLE) return 0;
    if (field < MC_ROW_TEXT) slot = 0;
    if (slot < 0 || slot >= MC_ROWS) return 0;
    Methods *m = &bindings[field][slot];
    int rc = initialize(object, m, field, slot, boolean_field(field) ? 0x1837d18 : 0x183e998, 7);
    if (rc != 1) return rc != 0;
    /* IsConstant=false makes the native tag register its value-change listener.
       A header label is constant and needs no listener. Our rows never subscribe
       to stock settings. Only our explicit on-navigation refresh changes them. */
    if (field != MC_TAB_LABEL) m->functions[4] = (uintptr_t)(image + 0x503c0);
    m->functions[6] = (uintptr_t)evaluate;
    *(uintptr_t **)object = m->functions;
    return 1;
}

void mc_register_pane(void *resource)
{
    if (!resource) return;
    for (size_t i = 0; i < sizeof pane_resources / sizeof *pane_resources; ++i)
        if (pane_resources[i] == resource) return;
    pane_resources[next_pane] = resource;
    next_pane = (next_pane + 1) % (sizeof pane_resources / sizeof *pane_resources);
}

static void *containing_pane(void *tag)
{
    /* 0x3848e7 assigns each constructed child's parent at +0x30. */
    while (tag) {
        unsigned char *t = tag;
        void *resource = *(void **)(t + 0x50);
        for (size_t i = 0; i < sizeof pane_resources / sizeof *pane_resources; ++i)
            if (resource && resource == pane_resources[i]) return tag;
        tag = *(void **)(t + 0x30);
    }
    return NULL;
}

static void refresh_tree(void *data_system, unsigned char *tag)
{
    /* 0x393e30 finds only this tag's registered data bindings and invokes their
       real property setters, including text layout, visibility, and enabled state. */
    runtime.refresh(data_system, tag);
    int count = *(int *)(tag + 0x20);
    unsigned char **children = *(unsigned char ***)(tag + 0x28);
    for (int i = 0; i < count; ++i)
        if (children[i]) refresh_tree(data_system, children[i]);
}

static void refresh_pane(void *menu, void *pane)
{
    void *data = *(void **)((unsigned char *)menu + 0xa0);
    if (!data) return;
    if (refreshing) { refresh_again = 1; return; }
    refreshing = 1;
    refresh_again = 0;
    refresh_tree(data, pane);
    if (refresh_again && active_pane == pane)
        refresh_tree(data, pane);
    refreshing = 0;
}

static void focus_row(unsigned char *pane, int slot)
{
    /* The native pane resolves DefaultFocus by UUID inside its own subtree
       (0x3b95ec). ListTag's ordinary focus handler chooses an enabled list item
       with 0x3b3420(list, index, 0). Use the same path when the model switches
       pages, so the highlighted row, mouse hit target and controller agree. */
    unsigned char *resource = *(unsigned char **)(pane + 0x50);
    unsigned char *list_resource = *(unsigned char **)(resource + 0x1e8);
    if (!list_resource || slot < 0 || slot >= MC_ROWS) return;
    unsigned char *list = runtime.find(pane, list_resource + 8);
    if (!list || *(void **)list != image + 0x1844980) return;
    runtime.select_index(list, slot, 0);
}

/* The stock menu registers its update listeners during TagEventInitialize
   (0x3b8321), dispatches TagEventUpdate on its UI thread (0x3a0210), and
   removes each tag during TagEventDeinitialize (0x3b833d). Register at these
   same lifetime boundaries, never while walking the update listener list. */
static void subscribe_updates(void *pane, int enabled)
{
    unsigned char *system = *runtime.system;
    unsigned char *manager = system ? *(unsigned char **)(system + 0x90) : NULL;
    if (!manager) return;
    if (!enabled) {
        runtime.remove_tag(manager, pane);
        return;
    }
    void **tags = *(void ***)(manager + 0x78);
    int count = *(int *)(manager + 0x70);
    for (int i = 0; i < count; ++i) if (tags[i] == pane) return;
    runtime.add_tag(manager + 0x70, pane);
}

static void execute(void *self, void *menu, void *tag, unsigned char *event)
{
    const Methods *m = methods(self);
    if (m->kind == MC_UPDATE && (tag != active_pane || !mc_view_typing())) return;
    void *pane = containing_pane(tag);
    if (!menu || !pane) return;
    int changed = 0, handled = 0;
    if (m->kind == MC_INITIALIZE) {
        if (tag == pane && event && *(int *)(event + 0x10) == 1) subscribe_updates(pane, 1);
        return;
    }
    if (m->kind == MC_UPDATE) {
        if (tag != pane || pane != active_pane || refreshing) return;
        if (!keyboard_attached) keyboard_attached = mk_begin(GetForegroundWindow());
        else mk_tick();
        changed = drain_keyboard();
        if (changed) {
            int finished = !mc_view_typing();
            sync_keyboard();
            refresh_pane(menu, pane);
            if (finished) focus_row(pane, mc_view_focus_slot());
        }
        return;
    }
    if (m->kind == MC_CLOSE) {
        /* Both native OnHide emitters put the affected tag at +0x20. Hiding a
           paginated row must never close the pane or cancel a staged edit. */
        /* Deinitialize is broadcast down the page by 0x3a181f/0x3b9f80. Its
           target can be null even when this exact pane is being torn down. */
        if (!event || tag != pane) return;
        if (*(int *)(event + 0x10) != 7 && *(void **)(event + 0x20) != pane) return;
        if (*(int *)(event + 0x10) == 7) subscribe_updates(pane, 0);
        if (active_pane == pane) { close_keyboard(); mc_view_close(); active_pane = NULL; }
    } else {
        if (m->kind == MC_SELECT && refreshing) return;
        if (active_pane != pane && m->kind != MC_BACK) {
            if (active_pane) { close_keyboard(); mc_view_close(); }
            active_pane = pane;
            mc_view_open();
            changed = 1;
        }
        /* A mouse click or a controller press can arrive between native update
           ticks. Apply keystrokes already queued before acting on that draft. */
        if (m->kind != MC_SELECT && mc_view_typing()) {
            changed |= drain_keyboard();
            if (!mc_view_typing()) {
                close_keyboard();
                refresh_pane(menu, pane);
                focus_row(pane, mc_view_focus_slot());
                if (event && (m->kind == MC_ACCEPT || m->kind == MC_BACK)) event[0x14] = 1;
                return;
            }
        }
        if ((m->kind == MC_ACCEPT && mk_duplicate(MK_ENTER)) || (m->kind == MC_BACK && mk_duplicate(MK_CANCEL))) {
            if (changed) refresh_pane(menu, pane);
            if (event) event[0x14] = 1;
            return;
        }
        if (mc_view_typing() && ((m->kind == MC_ACCEPT && mk_physical_command(MK_ENTER)) ||
            (m->kind == MC_BACK && mk_physical_command(MK_CANCEL)))) {
            if (m->kind == MC_ACCEPT) mc_view_select(m->slot);
            handled = mc_view_key(m->kind == MC_ACCEPT ? MK_ENTER : MK_CANCEL);
            changed |= handled;
        } else if (m->kind == MC_SELECT) changed |= mc_view_select(m->slot);
        else if (m->kind == MC_ACCEPT) { handled = mc_view_accept(m->slot); changed |= handled; }
        else if (m->kind == MC_ADJUST_LEFT || m->kind == MC_ADJUST_RIGHT) {
            handled = mc_view_adjust(m->slot, m->kind == MC_ADJUST_RIGHT);
            changed |= handled;
        }
        else if (m->kind == MC_BACK && active_pane == pane) { handled = mc_view_back(); changed |= handled; }
        if (changed) {
            sync_keyboard();
            int slot = mc_view_focus_slot();
            refresh_pane(menu, pane);
            if (handled && (m->kind == MC_BACK || (m->kind == MC_ACCEPT && slot != m->slot)))
                focus_row(pane, slot);
        }
    }
    /* Focus and visibility are notifications. Leave them available to stock tab
       navigation. A root Back likewise continues through the game's settings. */
    if (event && handled) event[0x14] = 1;
}

int mc_install_action(void *object, enum McAction action, int slot)
{
    if (action < MC_OPEN || action > MC_INITIALIZE) return 0;
    if (action < MC_ACCEPT) slot = 0;
    if (slot < 0 || slot >= MC_ROWS) return 0;
    Methods *m = &actions[action][slot];
    int rc = initialize(object, m, action, slot, 0x18336e8, 5);
    if (rc != 1) return rc != 0;
    m->functions[4] = (uintptr_t)execute;
    *(uintptr_t **)object = m->functions;
    return 1;
}
