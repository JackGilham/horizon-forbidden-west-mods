/* Drive the production event dispatcher with native-shaped tags. Only the
   game entry points, Windows keyboard bridge and text model are substituted. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "../ModSettings/NativeControls.c"

static unsigned char pane[256], resource[512], context[256], manager[256], system_data[256];
static void *registered[2];
static int listening, typing, closes, commits, refreshes, entries, physical, recent;
static unsigned queued;
static void add_listener(void *array, void *tag)
{
    assert(array == manager + 0x70 && tag == pane && !*(int *)array);
    registered[(*(int *)array)++] = tag;
}
static void remove_listener(void *object, void *tag)
{
    assert(object == manager && tag == pane);
    *(int *)(manager + 0x70) = 0; registered[0] = NULL;
}
static void refresh(void *data, void *tag) { assert(data == context && tag == pane); ++refreshes; }
int mk_begin(HWND w) { (void)w; assert(!listening); listening = 1; return 1; }
void mk_end(void) { assert(listening); listening = 0; }
void mk_tick(void) { assert(listening); }
int mk_next(unsigned *out) { if (!queued) return 0; *out = queued; queued = 0; return 1; }
int mk_duplicate(unsigned key) { return recent && key == MK_ENTER; }
int mk_physical_command(unsigned key) { return physical && key == MK_ENTER; }
void mc_view_open(void) { ++entries; }
void mc_view_close(void) { ++closes; typing = 0; }
int mc_view_select(int slot) { (void)slot; return 0; }
int mc_view_accept(int slot) { (void)slot; typing = 1; return 1; }
int mc_view_back(void) { typing = 0; return 1; }
int mc_view_adjust(int slot, int enabled) { (void)slot; (void)enabled; return 0; }
int mc_view_focus_slot(void) { return 0; }
int mc_view_typing(void) { return typing; }
int mc_view_key(unsigned key) { assert(typing); if (key == MK_ENTER) { typing = 0; ++commits; } return 1; }
const char *mc_view_text(enum McField f, int slot) { (void)f; (void)slot; return ""; }
int mc_view_bool(enum McField f, int slot) { (void)f; (void)slot; return 0; }
static int dispatch(enum McAction action, int type)
{
    Methods methods_for_action = {0};
    methods_for_action.kind = action;
    void *receiver = methods_for_action.functions;
    unsigned char event[64] = {0};
    *(int *)(event + 0x10) = type;
    *(void **)(event + 0x20) = pane;
    execute(&receiver, context, pane, event);
    return event[0x14];
}
int main(void)
{
    unsigned char *sys = system_data;
    runtime.system = &sys;
    runtime.add_tag = add_listener;
    runtime.remove_tag = remove_listener;
    runtime.refresh = refresh;
    *(void ***)(manager + 0x78) = registered;
    *(void **)(system_data + 0x90) = manager;
    *(void **)(pane + 0x50) = resource;
    *(void **)(context + 0xa0) = context;
    mc_register_pane(resource);
    for (int i = 0; i < 3; ++i) {
        dispatch(MC_INITIALIZE, 1); dispatch(MC_INITIALIZE, 1);
        assert(registered[0] == pane && *(int *)(manager + 0x70) == 1 && !listening);
        dispatch(MC_OPEN, 3);
        assert(!mc_typing_in_pane(pane));
        assert(dispatch(MC_ACCEPT, 4) && typing && !listening); /* no input before a live tick */
        assert(mc_typing_in_pane(pane) && !mc_typing_in_pane(NULL) && !mc_typing_in_pane(resource));
        dispatch(MC_UPDATE, 16); assert(listening);
        int old = refreshes;
        queued = '2'; dispatch(MC_UPDATE, 16); assert(refreshes > old && typing);
        if (!i) { queued = MK_ENTER; recent = 1; }
        else physical = 1;
        assert(dispatch(MC_ACCEPT, 4) && !listening && !typing && commits == i + 1);
        recent = 1; assert(dispatch(MC_ACCEPT, 4) && !typing);
        physical = recent = 0;
        assert(dispatch(MC_ACCEPT, 4)); dispatch(MC_UPDATE, 16); assert(listening);
        dispatch(MC_CLOSE, i == 1 ? 7 : 5); assert(!listening && !typing);
        assert(!mc_typing_in_pane(pane));
        dispatch(MC_CLOSE, 7); assert(!registered[0]);
        dispatch(MC_UPDATE, 16); assert(!listening);
    }
    assert(entries == 3 && closes == 3);
    puts("Native registration, repeated teardown, UI update, pending text and dual input dispatch passed.");
}
