/* Exercise the production pane builder against both Settings resource shapes.
   The native RTTI constructor, reference release and array allocator are mocked.
   This does not execute the game's menu runtime or its input dispatcher. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "../ModSettings/NativePane.c"

typedef struct {
    Type type;
    int operation, slot;
    BYTE bytes[0x260];
} Mock;
static const Type *types[] = {
    &box_type,&header_type,&pane_type,&tab_type,&panel_type,&list_type,&row_type,
    &text_type,&prefab_type,&float_type,&string_type,&bool_type,&action_type,&event_type,
    &input_type,&scrolling_type,&shader_type,&texture_type
};
static Mock *mock(Resource *r) { return (Mock *)(r - offsetof(Mock, bytes)); }
static int next_allocation, fail_at, live;
static Resource *allocate(Type type) {
    Mock *o = calloc(1, sizeof(*o));
    assert(o);
    o->type = type;
    *(void **)o->bytes = image + type.vtable;
    ++live;
    return o->bytes;
}
static Resource *mock_construct(void *descriptor) {
    if (++next_allocation == fail_at) return NULL;
    for (size_t i = 0; i < ARRAYSIZE(types); ++i)
        if (image + types[i]->descriptor == descriptor) return allocate(*types[i]);
    abort();
}
static void push(RefArray *a, Resource *r) {
    a->items = realloc(a->items, (size_t)(a->count + 1) * sizeof(Resource *));
    assert(a->items);
    a->items[a->count++] = r;
    a->capacity = a->count;
}
static void mock_release(Resource *r);
static void free_array(RefArray *a) {
    for (int i = 0; i < a->count; ++i) mock_release(a->items[i]);
    free(a->items);
}
static void free_ref(Resource *r, size_t offset) {
    if (get_ref(r, offset)) mock_release(get_ref(r, offset));
}
static void mock_release(Resource *r) {
    assert(*(LONG *)(r + 0x18) > 0);
    if (InterlockedDecrement((LONG *)(r + 0x18))) return;
    Mock *o = mock(r);
    if (o->type.vtable == prefab_type.vtable) free_ref(r, 0x50);
    else if (is_type(r, event_type) || is_type(r, input_type)) free_array((RefArray *)(r + 0x38));
    else if (!is_type(r, string_type) && !is_type(r, float_type) && !is_type(r, bool_type) && !is_type(r, action_type)) {
        for (size_t off = 0x38; off <= 0x48; off += 8) free_ref(r, off);
        free_ref(r, 0x88); free_ref(r, 0xe0);
        free_array((RefArray *)(r + 0x1a0));
        if (is_type(r, text_type) || is_type(r, texture_type)) free_ref(r, 0x1d0);
        else free_array(children(r));
        if (is_type(r, row_type)) free_ref(r, 0x1e0);
        if (is_type(r, list_type)) free_ref(r, 0x220);
    }
    free(o); --live;
}
static int registered;
static void *typing_pane;
int mc_typing_in_pane(void *pane) { return pane && pane == typing_pane; }
void mc_register_pane(void *pane) { assert(is_type(pane, pane_type)); ++registered; }
int mc_install_binding(void *r, enum McField field, int slot) {
    mock(r)->operation = field; mock(r)->slot = slot; return 1;
}
int mc_install_action(void *r, enum McAction action, int slot) {
    mock(r)->operation = action; mock(r)->slot = slot; return 1;
}
static Resource *attach(Resource *parent, Type type) {
    Resource *r = allocate(type);
    add_child(parent, r);
    return r;
}
static Resource *stock_box(Layout *layout) {
    BOOL compact = layout == &layouts[0];
    Resource *box = allocate(box_type);
    retain(box);
    memcpy(box + 8, layout->box_guid, 16);
    Resource *pane = attach(box, pane_type);
    for (int i = 1; i < 7; ++i) attach(box, pane_type);
    if (!compact) attach(box, panel_type);
    Resource *header = attach(box, header_type);
    memcpy(header + 8, layout->header_guid, 16);
    attach(box, panel_type);
    attach(header, panel_type);
    for (int i = 0; i < 7; ++i) attach(header, tab_type);
    attach(header, panel_type);
    Resource *tab = child(header, 7, tab_type);
    attach(tab, text_type); attach(tab, text_type);
    Resource *line = attach(tab, panel_type);
    attach(line, texture_type); attach(line, texture_type);
    if (!compact) attach(tab, panel_type);
    if (compact) set_ref(pane, 0x88, allocate(float_type));
    /* A shared native style referenced by both branches. Its type is immaterial
       to this allocator fixture; only its real reference ownership is exercised. */
    Resource *style = allocate(string_type);
    set_ref(tab, 0x40, style);
    set_ref(pane, 0x40, style);
    Resource *panel = attach(pane, panel_type);
    Resource *list = attach(panel, list_type);
    *(void **)(pane + 0x1e8) = list;
    Resource *prefab = attach(list, prefab_type);
    Resource *entry = allocate(row_type);
    set_ref(prefab, 0x50, entry);
    Resource *shader = attach(entry, shader_type);
    attach(shader, texture_type); attach(shader, panel_type);
    Resource *label_panel = attach(entry, panel_type);
    attach(label_panel, texture_type); attach(label_panel, text_type);
    if (compact) attach(panel, shader_type);
    Resource *detail = attach(attach(panel, panel_type), panel_type);
    attach(detail, texture_type); attach(detail, text_type);
    if (compact) attach(attach(attach(detail, scrolling_type), panel_type), text_type);
    else attach(detail, text_type);
    return box;
}
static void verify(Layout *layout) {
    Resource *box = stock_box(layout);
    Scope scope;
    Resource *header = child(box, layout->header_index, header_type);
    int before = live;
    /* A bad menu, and a mid-tree allocation failure, both leave stock intact. */
    header[8] ^= 1;
    assert(!prepare(&scope, layout, box) && !layout->failed);
    header[8] ^= 1;
    fail_at = next_allocation + 50;
    assert(!prepare(&scope, layout, box) && live == before);
    assert(layout->failed && !layout->pane && !layout->tab);
    layout->failed = FALSE;
    fail_at = 0;
    int previously_registered = registered;
    assert(prepare(&scope, layout, box) && registered == previously_registered + 1);
    active = &scope;
    RefArray *panes = children_view(box, image + 0x3848a1);
    RefArray *tabs = children_view(header, image + 0x3848a1);
    assert(factory_children(box) == children(box) && factory_children(header) == children(header));
    for (int i = 0; i < children(box)->count; ++i)
        assert(panes->items[i + (i >= 7)] == children(box)->items[i]);
    for (int i = 0; i < children(header)->count; ++i)
        assert(tabs->items[i + (i >= 8)] == children(header)->items[i]);
    assert(panes->items[7] == layout->pane && tabs->items[8] == layout->tab);
    Resource *list = get_ref(layout->pane, 0x1e8);
    assert(is_type(list, list_type) && children(list)->count == MC_ROWS);
    Resource *heading = child(layout->tab, 1, text_type);
    assert(get_ref(heading, 0x120) == layout->pane);
    assert(get_ref(child(layout->tab, 0, text_type), 0x120) == layout->pane);
    assert(get_ref(child(layout->tab, 2, panel_type), 0x120) == layout->pane);
    assert(children(layout->tab)->count == (layout == &layouts[0] ? 3 : 4));
    assert(mock(get_ref(heading, 0x1d0))->operation == MC_TAB_LABEL);
    RefArray *pane_events = (RefArray *)(layout->pane + 0x1a0);
    assert(pane_events->count >= 2);
    for (int i = 0; i < MC_ROWS; ++i) {
        Resource *row = child(list, i, row_type);
        assert(mock(get_ref(row, 0x48))->slot == i);
        assert(get_ref(row, 0x38) == get_ref(row, 0x1e0));
        Resource *text = child(child(row, 1, panel_type), 0, text_type);
        assert(mock(get_ref(text, 0x1d0))->slot == i);
        Resource *state = child(row, 2, text_type);
        assert(mock(get_ref(state, 0x1d0))->operation == MC_ROW_VALUE);
        assert(mock(get_ref(state, 0x48))->operation == MC_ROW_VALUE_VISIBLE);
        RefArray *events = (RefArray *)(row + 0x1a0);
        assert(events->count == 6);
        Resource *accept = events->items[1];
        assert(*(int *)(accept + 0x60) == 12);
        Resource *action = ((RefArray *)(accept + 0x38))->items[0];
        assert(mock(action)->operation == MC_ACCEPT && mock(action)->slot == i);
        const int functions[4] = {2,3,8,9};
        for (int j = 0; j < 4; ++j) {
            Resource *arrow = events->items[2 + j];
            assert(*(int *)(arrow + 0x60) == functions[j]);
            Resource *move = ((RefArray *)(arrow + 0x38))->items[0];
            assert(mock(move)->operation == ((j & 1) ? MC_ADJUST_RIGHT : MC_ADJUST_LEFT));
            assert(mock(move)->slot == i);
        }
    }
    active = NULL;
    assert(children_view(box, image + 0x3848a1)->count == layout->box_count);
    assert(children_view(header, image + 0x3848a1)->count == 9);
    int count = next_allocation;
    assert(prepare(&scope, layout, box) && next_allocation == count);
    Resource *style = get_ref(layout->pane, 0x40);
    assert(style && style == get_ref(layout->tab, 0x40));
    release(box);
    assert(*(LONG *)(style + 0x18) == 2);
    /* The engine can unload an original layout and load a different instance.
       Construct a fresh view from the incoming arrays; never reuse old pointers. */
    box = stock_box(layout);
    assert(prepare(&scope, layout, box) && next_allocation == count);
    assert(scope.pane_list.items[0] == children(box)->items[0]);
    assert(scope.header == child(box, layout->header_index, header_type));
    release(box); release(layout->tab); release(layout->pane);
    layout->pane = NULL; layout->tab = NULL;
    assert(!live);
}

static BYTE box_tag[0x110], tab_tag[0x100], header_tag[0x100], pane_tag[0x100];
static int over, enabled_index, published_index, ready, old_valid, switches, stock_calls, stock_handled;
static int consume_in_base, remove_tab_in_base;
static Resource *find_header(Resource *box) {
    assert(box == box_tag);
    return header_tag;
}
static BYTE hit(Resource *tag) { assert(tag == tab_tag); return (BYTE)over; }
static BYTE available(Resource *tag) { assert(tag == pane_tag); return (BYTE)ready; }
static int pane_index(Resource *box, Resource *pane) {
    assert(box == box_tag && pane == pane_tag);
    return enabled_index;
}
static Resource *old_pane(Resource *box, int index) {
    assert(box == box_tag && index == 0);
    return old_valid ? pane_tag : NULL;
}
static Resource *header_tab(Resource *header, int index) {
    assert(header == header_tag);
    return published_index == index ? tab_tag : NULL;
}
static BYTE switch_tab(Resource *box, int index, BYTE direction) {
    assert(box == box_tag && index == enabled_index && direction == 6);
    ++switches;
    return 1;
}
static void stock_input(Resource *box, BYTE *e) {
    assert(box == box_tag);
    ++stock_calls;
    stock_handled = e[0x14];
}
static void base_input(Resource *box, BYTE *e) {
    stock_input(box, e);
    assert(!e[0x14] && !e[0x15]);
    if (consume_in_base) e[0x15] = 1;
    if (remove_tab_in_base) *(int *)(header_tag + 0x20) = 0;
}
static void input(int button, int consumed) {
    BYTE e[0x48] = {0};
    *(int *)(e + 0x10) = 8;
    *(int *)(e + 0x30) = button;
    e[0x14] = (BYTE)consumed;
    int previous = stock_calls;
    tab_box_event(box_tag, e);
    assert(stock_calls == previous + 1);
    stock_handled = e[0x14];
    if (!consumed && stock_handled) assert(get_ref(e, 0x18) == box_tag);
}
static void verify_input(Layout *layout) {
    Resource *box = stock_box(layout);
    Scope s;
    assert(prepare(&s, layout, box));
    *(Resource **)(box_tag + 0x50) = box;
    Resource *box_children[] = {pane_tag, header_tag};
    Resource *header_children[] = {tab_tag};
    *(RefArray *)(box_tag + 0x20) = (RefArray){2, 2, box_children};
    *(RefArray *)(header_tag + 0x20) = (RefArray){1, 1, header_children};
    *(Resource **)(tab_tag + 0x50) = layout->tab;
    *(Resource **)(pane_tag + 0x50) = layout->pane;
    *(Resource **)(tab_tag + 0x30) = header_tag;
    *(int *)(box_tag + 0xf0) = 0;
    tab_input.header = find_header; tab_input.hit = hit; tab_input.index_of = pane_index;
    tab_input.pane_at = old_pane; tab_input.tab_at = header_tab; tab_input.available = available;
    tab_input.select = switch_tab; tab_input.stock_event = stock_input;
    tab_input.base_event = base_input;
    armed = over = ready = old_valid = 1;
    enabled_index = published_index = 7;
    switches = 0;
    *(int *)(box + 0x1e0) = 10; *(int *)(box + 0x1e4) = 11;
    typing_pane = pane_tag;
    input(10, 0); assert(stock_handled && switches == 0);
    input(11, 0); assert(stock_handled && switches == 0);
    input(12, 0); assert(!stock_handled);
    typing_pane = header_tag; input(10, 0); assert(!stock_handled);
    typing_pane = NULL; input(11, 0); assert(!stock_handled);
    input(36, 0); assert(switches == 1 && stock_handled);
    input(36, 1); assert(switches == 1 && stock_handled);
    *(int *)(box_tag + 0xf0) = 7;
    input(36, 0); assert(switches == 1 && stock_handled);
    *(int *)(box_tag + 0xf0) = 0;
    ready = 0; input(36, 0); assert(switches == 1 && stock_handled);
    ready = 1; old_valid = 0; input(36, 0); assert(switches == 1 && stock_handled);
    old_valid = 1; enabled_index = -1; input(36, 0); assert(switches == 1 && stock_handled);
    enabled_index = 6; input(36, 0); assert(switches == 1 && stock_handled);
    published_index = 6; input(36, 0); assert(switches == 2 && stock_handled);
    consume_in_base = 1; input(36, 0); assert(switches == 2 && !stock_handled);
    consume_in_base = 0; remove_tab_in_base = 1; input(36, 0); assert(switches == 2 && stock_handled);
    remove_tab_in_base = 0; *(int *)(header_tag + 0x20) = 1;
    input(10, 0); assert(switches == 2 && !stock_handled);
    over = 0; input(36, 0); assert(switches == 2 && !stock_handled);
    over = 1; box[8] ^= 1; input(36, 0); assert(switches == 2 && !stock_handled);
    release(box); release(layout->tab); release(layout->pane);
    layout->pane = NULL; layout->tab = NULL;
    assert(!live);
}
int main(void) {
    /* Reserve an image address range solely to form distinct type identities. */
    image = VirtualAlloc(NULL, 0x2100000, MEM_RESERVE, PAGE_NOACCESS);
    assert(image);
    construct = mock_construct; release = mock_release; append_pointer = push;
    verify(&layouts[0]); verify(&layouts[1]);
    verify_input(&layouts[0]); verify_input(&layouts[1]);
    VirtualFree(image, 0, MEM_RELEASE);
    puts("Both Settings layouts passed pane ownership, focus wiring, pointer dispatch and cache checks.");
}
