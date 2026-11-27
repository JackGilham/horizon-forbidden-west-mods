#include "NativePane.h"
#include "NativeControls.h"
#include <stdint.h>
#include <string.h>

/* The two Settings layouts in Steam 1.5.80.0, settings group 4637.
   All offsets below are from that build's native RTTI or menu factory. */
typedef BYTE Resource;
typedef struct {
    int count, capacity;
    Resource **items;
} RefArray;
typedef struct { unsigned descriptor, vtable; } Type;
static const Type box_type = {0x2008e90, 0x183e6a8};
static const Type header_type = {0x20096d0, 0x183e9d8};
static const Type pane_type = {0x2009db0, 0x183e540};
static const Type tab_type = {0x2008c80, 0x183e3f0};
static const Type panel_type = {0x200a5f0, 0x183d5e0};
static const Type list_type = {0x200a490, 0x183eb98};
static const Type row_type = {0x2009af0, 0x183d728};
static const Type text_type = {0x2009830, 0x183e590};
static const Type prefab_type = {0x200bd90, 0x1842520};
static const Type float_type = {0x2007c30, 0x183c928};
static const Type string_type = {0x200a3e0, 0x183e998};
static const Type bool_type = {0x2007340, 0x1837d18};
static const Type action_type = {0x2003870, 0x18336e8};
static const Type event_type = {0x2009fc0, 0x183e8c0};
static const Type input_type = {0x2008f40, 0x183d4a8};
static const Type scrolling_type = {0x2009e60, 0x183ec78};
static const Type shader_type = {0x200a120, 0x183ec28};
static const Type texture_type = {0x2008bd0, 0x183e3a0};

typedef struct {
    BYTE box_guid[16], header_guid[16];
    int header_index, box_count;
    Resource *pane, *tab;
    BOOL failed;
} Layout;
static Layout layouts[] = {
    {{0xf0,0x87,0x74,0x5d,0x56,0xe3,0x47,0xfc,0xaf,0x0b,0x2c,0xe4,0xaa,0xe9,0x6d,0x81},
     {0xc0,0xa6,0xcc,0xc0,0xb6,0xd0,0x43,0x34,0xa7,0xcc,0x85,0xf5,0xa8,0x32,0x45,0x0a}, 7,9,NULL,NULL,FALSE},
    {{0xe7,0x01,0x33,0x58,0xe8,0x61,0x4d,0xc4,0x95,0xf9,0xd4,0xcd,0x53,0x90,0x4c,0xac},
     {0x76,0xf6,0x43,0x0d,0x1e,0x43,0x45,0x37,0x88,0x21,0xf4,0xa0,0xab,0x46,0x51,0xf5}, 8,10,NULL,NULL,FALSE}
};

static BYTE *image;
static Resource *(*construct)(void *descriptor);
static void (*release)(Resource *);
static void (*append_pointer)(RefArray *, Resource *);
static SRWLOCK layout_lock = SRWLOCK_INIT;
static volatile LONG armed;

static BOOL is_type(const Resource *r, Type type) {
    return r && *(void * const *)r == image + type.vtable;
}
static RefArray *children(Resource *r) { return (RefArray *)(r + 0x1d0); }
static Resource *get_ref(Resource *r, size_t offset) { return *(Resource **)(r + offset); }
static void retain(Resource *r) { InterlockedIncrement((volatile LONG *)(r + 0x18)); }
static void set_ref(Resource *r, size_t offset, Resource *value) {
    Resource *old = get_ref(r, offset);
    if (value) retain(value);
    *(Resource **)(r + offset) = value;
    if (old) release(old);
}
static Resource *child(Resource *parent, int index, Type expected) {
    if (!parent || index < 0) return NULL;
    RefArray *a = children(parent);
    if (a->count <= index || a->count > 384 || !a->items) return NULL;
    Resource *r = a->items[index];
    return is_type(r, expected) ? r : NULL;
}

/* The native factory starts its reference count at zero. During construction
   each allocation has one temporary strong reference, in addition to the
   references owned by the new tree. On any failure release every temporary. */
typedef struct {
    Resource *owned[384];
    unsigned count, layout_index;
    BOOL failed;
} Build;
static Resource *make(Build *b, Type type) {
    if (b->failed || b->count == ARRAYSIZE(b->owned)) { b->failed = TRUE; return NULL; }
    Resource *r = construct(image + type.descriptor);
    if (!r) { b->failed = TRUE; return NULL; }
    retain(r);
    b->owned[b->count++] = r;
    if (!is_type(r, type)) { b->failed = TRUE; return NULL; }
    /* Every custom resource needs its own UUID. The native context resolves
       DefaultFocus and the tag associated with each resource by that UUID. */
    static const BYTE uuid[16] =
        {0x45,0xb3,0xd6,0x6f,0x87,0x27,0x49,0x94,0xa0,0x47,0x64,0x4a,0x9d,0x0c,0,0};
    memcpy(r + 8, uuid, sizeof(uuid));
    r[21] = (BYTE)b->layout_index;
    r[22] = (BYTE)((b->count - 1) >> 8);
    r[23] = (BYTE)(b->count - 1);
    return r;
}
static void append_ref(Resource *parent, size_t offset, Resource *value) {
    if (!parent || !value) return;
    /* Native Array<T*>::append used by the menu factory at 0x3848df.
       It grows using the engine allocator; Ref<T> ownership is ours to add. */
    retain(value);
    append_pointer((RefArray *)(parent + offset), value);
}
static void add_child(Resource *parent, Resource *value) { append_ref(parent, 0x1d0, value); }

static void copy_fields(Resource *dst, const Resource *src, size_t first, size_t end) {
    memcpy(dst + first, src + first, end - first);
}
static Resource *visual(Build *b, Type type, Resource *source) {
    if (!is_type(source, type)) { b->failed = TRUE; return NULL; }
    Resource *r = make(b, type);
    if (!r) return NULL;
    /* Layout values only. Preserve new RTTI, refcounts, event tables, bindings
       and constructor-owned state. Retain the shared stock style/positioning. */
    set_ref(r, 0x40, get_ref(source, 0x40));
    set_ref(r, 0xe0, get_ref(source, 0xe0));
    copy_fields(r, source, 0x60, 0x85); /* bounds and automatic sizing */
    copy_fields(r, source, 0x90, 0x94); /* opacity */
    copy_fields(r, source, 0x110, 0x11c); /* clipping and alignment */
    copy_fields(r, source, 0x140, 0x164); /* stacking, margins and padding */
    r[0x128] = source[0x128]; /* inherit hover */
    r[0x170] = source[0x170]; /* block pointer events to parent */
    r[0x171] = source[0x171];
    if (type.vtable == text_type.vtable) copy_fields(r, source, 0x1d8, 0x1ec);
    if (type.vtable == list_type.vtable) {
        copy_fields(r, source, 0x1e8, 0x1ff);
        set_ref(r, 0x220, get_ref(source, 0x220)); /* native scrollbar style */
    }
    return r;
}
static Resource *binding(Build *b, enum McField field, int slot) {
    BOOL boolean = field == MC_ROW_VISIBLE || field == MC_ROW_FOCUSED || field == MC_ROW_VALUE_VISIBLE;
    Resource *r = make(b, boolean ? bool_type : string_type);
    if (r && !mc_install_binding(r, field, slot)) b->failed = TRUE;
    return r;
}
static Resource *label(Build *b, Resource *source, enum McField field, int slot) {
    Resource *r = visual(b, text_type, source);
    if (r) set_ref(r, 0x1d0, binding(b, field, slot));
    return r;
}
static void event(Build *b, Resource *visual_resource, unsigned event_descriptor,
                  int button, enum McAction action, int slot) {
    if (!visual_resource) return;
    Resource *e = make(b, button ? input_type : event_type);
    Resource *a = make(b, action_type);
    if (!a || !e) return;
    if (!mc_install_action(a, action, slot)) { b->failed = TRUE; return; }
    *(void **)(e + 0x28) = image + event_descriptor; /* RTTIHandle.StaticTypePtr */
    if (button) {
        *(int *)(e + 0x60) = button;
        *(int *)(e + 0x64) = 0; /* OnButtonPressed */
    }
    append_ref(e, 0x38, a);
    append_ref(visual_resource, 0x1a0, e);
}

typedef struct {
    Resource *tab, *pane, *panel, *list, *row, *label_panel, *row_label;
    Resource *highlight, *detail, *detail_column, *title, *comment;
} Templates;

static BOOL select_templates(Layout *layout, Resource *box, Resource *header, Templates *t) {
    t->tab = child(header, 7, tab_type);
    t->pane = child(box, 0, pane_type);
    t->panel = child(t->pane, 0, panel_type);
    t->list = child(t->panel, 0, list_type);
    Resource *prefab = child(t->list, 0, prefab_type);
    if (!prefab || get_ref(t->pane, 0x1e8) != t->list) return FALSE;
    t->row = get_ref(prefab, 0x50);
    if (!is_type(t->row, row_type)) return FALSE;
    t->label_panel = child(t->row, 1, panel_type);
    t->row_label = child(t->label_panel, 1, text_type);
    t->highlight = child(child(t->row, 0, shader_type), 1, panel_type);
    BOOL compact = layout == &layouts[0];
    t->detail = child(t->panel, compact ? 2 : 1, panel_type);
    t->detail_column = child(t->detail, 0, panel_type);
    t->title = child(t->detail_column, 1, text_type);
    if (compact) {
        Resource *scroll = child(t->detail_column, 2, scrolling_type);
        t->comment = child(child(scroll, 0, panel_type), 0, text_type);
    } else t->comment = child(t->detail_column, 2, text_type);
    return t->row_label && t->highlight && t->title && t->comment &&
           child(t->tab, 0, text_type) && child(t->tab, 1, text_type);
}

static Resource *make_tab(Build *b, Resource *source, Resource *pane) {
    Resource *tab = visual(b, tab_type, source);
    for (int i = 0; i < 2; ++i) {
        Resource *caption = label(b, child(source, i, text_type), MC_TAB_LABEL, 0);
        if (!caption) return NULL;
        *(Resource **)(caption + 0x120) = pane; /* MenuVisualResource.FollowFocus (CPtr) */
        add_child(tab, caption);
    }
    /* The checked/unchecked captions and underline use the stock tab styles.
       Give the underline textures new identities too, so selection is local. */
    Resource *line_source = child(source, 2, panel_type);
    Resource *line = visual(b, panel_type, line_source);
    if (!line) return NULL;
    *(Resource **)(line + 0x120) = pane;
    add_child(tab, line);
    for (int i = 0; i < 2; ++i) {
        Resource *src = child(line_source, i, texture_type);
        Resource *tex = visual(b, texture_type, src);
        if (!tex) return NULL;
        set_ref(tex, 0x1d0, get_ref(src, 0x1d0));
        copy_fields(tex, src, 0x1d8, 0x1dc);
        copy_fields(tex, src, 0x1f0, 0x1f8);
        tex[0x200] = src[0x200]; /* MenuStyleAttributeRGBAColor.IsSet */
        copy_fields(tex, src, 0x208, 0x20c);
        copy_fields(tex, src, 0x210, 0x213);
        add_child(line, tex);
    }
    /* The wider Settings layout includes a fourth, zero-sized panel. */
    if (children(source)->count == 4)
        add_child(tab, visual(b, panel_type, child(source, 3, panel_type)));
    return tab;
}
static void add_row(Build *b, const Templates *t, Resource *list, int slot) {
    Resource *row = visual(b, row_type, t->row);
    Resource *bg = visual(b, panel_type, t->highlight);
    Resource *background_visible = binding(b, MC_ROW_FOCUSED, slot);
    Resource *row_visible = binding(b, MC_ROW_VISIBLE, slot);
    if (b->failed) return;
    set_ref(row, 0x38, row_visible);
    set_ref(row, 0x48, row_visible);
    set_ref(row, 0x1e0, row_visible); /* Selectable */
    set_ref(bg, 0x48, background_visible);
    bg[0x190] = 1; /* Color.IsSet, with the Settings row's paint */
    copy_fields(bg, t->highlight, 0x198, 0x19c);
    add_child(row, bg);
    Resource *label_container = visual(b, panel_type, t->label_panel);
    add_child(row, label_container);
    add_child(label_container, label(b, t->row_label, MC_ROW_TEXT, slot));
    Resource *state = label(b, t->row_label, MC_ROW_VALUE, slot);
    if (!state) return;
    set_ref(state, 0x48, binding(b, MC_ROW_VALUE_VISIBLE, slot));
    *(int *)(state + 0x114) = 2; /* EFloating.right */
    *(int *)(state + 0x1d8) = 3; /* ETextHAlignment.right */
    *(int *)(state + 0x148) = 0;
    *(int *)(state + 0x14c) = 20;
    add_child(row, state);
    event(b, row, 0x2008050, 0, MC_SELECT, slot);
    event(b, row, 0x20073f0, 12, MC_ACCEPT, slot);
    /* Each input sets an explicit state, including when a controller maps a
       single press to both D-pad navigation and general navigation. */
    event(b, row, 0x20073f0, 2, MC_ADJUST_LEFT, slot);
    event(b, row, 0x20073f0, 3, MC_ADJUST_RIGHT, slot);
    event(b, row, 0x20073f0, 8, MC_ADJUST_LEFT, slot);
    event(b, row, 0x20073f0, 9, MC_ADJUST_RIGHT, slot);
    add_child(list, row);
}
static BOOL build_layout(Layout *layout, Resource *box, Resource *header) {
    Templates t = {0};
    if (!select_templates(layout, box, header, &t)) return FALSE;
    Build b = {0};
    b.layout_index = (unsigned)(layout - layouts);
    Resource *pane = visual(&b, pane_type, t.pane);
    Resource *tab = make_tab(&b, t.tab, pane);
    Resource *panel = visual(&b, panel_type, t.panel);
    Resource *list = visual(&b, list_type, t.list);
    if (!b.failed) {
        if (get_ref(t.pane, 0x88)) {
            Resource *value = make(&b, float_type);
            if (value) { *(float *)(value + 0x20) = 7.0f; set_ref(pane, 0x88, value); }
        }
        pane[0x1e0] = FALSE;  /* preserve General as default */
        *(Resource **)(pane + 0x1e8) = list; /* non-owning CPtr, owned by children */
        add_child(pane, panel);
        add_child(panel, list);
        for (int i = 0; i < MC_ROWS && !b.failed; ++i) add_row(&b, &t, list, i);
        Resource *detail = visual(&b, panel_type, t.detail);
        Resource *column = visual(&b, panel_type, t.detail_column);
        add_child(panel, detail);
        add_child(detail, column);
        add_child(column, label(&b, t.title, MC_TITLE, 0));
        add_child(column, label(&b, t.comment, MC_COMMENT, 0));
        event(&b, pane, 0x2008050, 0, MC_OPEN, 0);
        event(&b, pane, 0x20068f0, 0, MC_INITIALIZE, 0);
        event(&b, pane, 0x2006a50, 0, MC_UPDATE, 0); /* TagEventUpdate */
        event(&b, pane, 0x2006790, 0, MC_CLOSE, 0); /* TagEventOnHide */
        event(&b, pane, 0x2006000, 0, MC_CLOSE, 0); /* TagEventDeinitialize */
        event(&b, list, 0x20073f0, 14, MC_BACK, 0);
    }
    if (!b.failed) {
        /* These two immutable supplemental roots can serve subsequent openings.
           Their native tag instances and input state are always created by HFW. */
        retain(pane);
        retain(tab);
        mc_register_pane(pane);
        layout->pane = pane;
        InterlockedExchangePointer((PVOID volatile *)&layout->tab, tab);
    }
    for (unsigned i = 0; i < b.count; ++i) release(b.owned[i]);
    return !b.failed;
}

/* Supply the extended *views* only while the native factory synchronously
   constructs this Settings subtree. No borrowed stock resources or virtual
   children arrays survive that native call. Re-entry nests the stack view. */
typedef struct {
    Resource *box, *header;
    RefArray pane_list, tab_list;
    Resource *pane_items[11], *tab_items[10];
} Scope;
static _Thread_local Scope *active;
static RefArray *children_view(Resource *r, void *caller) {
    /* Other resource visitors must always receive the original, mutable array.
       Only the factory's read-only child iteration may see our stack view. */
    if (active && caller == image + 0x3848a1) {
        if (r == active->box) return &active->pane_list;
        if (r == active->header) return &active->tab_list;
    }
    return children(r);
}
static RefArray *factory_children(Resource *r) {
    return children_view(r, __builtin_return_address(0));
}
static void insert(RefArray *view, Resource **storage, const RefArray *src, int index, Resource *r) {
    memcpy(storage, src->items, (size_t)index * sizeof(*storage));
    storage[index] = r;
    memcpy(storage + index + 1, src->items + index, (size_t)(src->count - index) * sizeof(*storage));
    *view = (RefArray){src->count + 1, src->count + 1, storage};
}
static BOOL prepare(Scope *s, Layout *layout, Resource *box) {
    if (children(box)->count != layout->box_count) return FALSE;
    Resource *header = child(box, layout->header_index, header_type);
    if (!header || memcmp(header + 8, layout->header_guid, 16) ||
        children(header)->count != 9) return FALSE;
    for (int i = 0; i < 7; ++i)
        if (!child(box, i, pane_type) || !child(header, i + 1, tab_type)) return FALSE;
    AcquireSRWLockExclusive(&layout_lock);
    if (!layout->pane && !layout->failed)
        layout->failed = !build_layout(layout, box, header);
    BOOL ready = layout->pane != NULL;
    ReleaseSRWLockExclusive(&layout_lock);
    if (!ready) return FALSE;
    s->box = box;
    s->header = header;
    insert(&s->pane_list, s->pane_items, children(box), 7, layout->pane);
    insert(&s->tab_list, s->tab_items, children(header), 8, layout->tab);
    return TRUE;
}
static Resource *build_box(Resource *r, void *context) {
    typedef Resource *(*Factory)(Resource *, void *);
    Factory original = (Factory)(image + 0x384840);
    if (!InterlockedCompareExchange(&armed, 0, 0)) return original(r, context);
    for (unsigned i = 0; i < ARRAYSIZE(layouts); ++i) {
        if (memcmp(r + 8, layouts[i].box_guid, 16)) continue;
        Scope scope;
        if (!prepare(&scope, &layouts[i], r)) break;
        Scope *previous = active;
        active = &scope;
        Resource *tag = original(r, context);
        active = previous;
        return tag;
    }
    return original(r, context);
}

/* The stock tab box handles mouse input separately from cycling. Its pointer
   path derives an ordinal from header hit tests and indexes the enabled panes.
   Resolve our actual pane before asking the stock Q/E transition to focus it. */
static struct {
    Resource *(*header)(Resource *);
    BYTE (*hit)(Resource *);
    int (*index_of)(Resource *, Resource *);
    Resource *(*pane_at)(Resource *, int);
    Resource *(*tab_at)(Resource *, int);
    BYTE (*available)(Resource *);
    BYTE (*select)(Resource *, int, BYTE);
    void (*base_event)(Resource *, BYTE *);
    void (*stock_event)(Resource *, BYTE *);
} tab_input;

/* Tags keep their direct children at +0x20 and their backing resource at
   +0x50. A click should never have to search through every Settings row. */
static Resource *tag_for_child(Resource *parent, Resource *resource) {
    if (!parent || !resource) return NULL;
    RefArray *tags = (RefArray *)(parent + 0x20);
    for (int i = 0; i < tags->count; ++i) {
        Resource *tag = tags->items[i];
        if (tag && get_ref(tag, 0x50) == resource) return tag;
    }
    return NULL;
}
static void tab_box_event(Resource *box, BYTE *e) {
    if (e && *(int *)(e + 0x10) == 8 && !e[0x14] && !e[0x15] && InterlockedCompareExchange(&armed, 0, 0)) {
        Resource *resource = get_ref(box, 0x50);
        int button = *(int *)(e + 0x30);
        BOOL pointer = button == 36;
        /* These are the actions bound to previous/next on this actual box.
           The keyboard can still deliver Q and E as ordinary Unicode text. */
        BOOL cycle = resource && (button == *(int *)(resource + 0x1e0) || button == *(int *)(resource + 0x1e4));
        for (unsigned i = 0; resource && (pointer || cycle) && i < ARRAYSIZE(layouts); ++i) {
            Layout *layout = &layouts[i];
            if (memcmp(resource + 8, layout->box_guid, 16)) continue;
            Resource *tab_resource = InterlockedCompareExchangePointer((PVOID volatile *)&layout->tab, NULL, NULL);
            if (!tab_resource) break;
            if (pointer) {
                Resource *tab = tag_for_child(tab_input.header(box), tab_resource);
                if (!tab || !tab_input.hit(tab)) break;
            } else if (!mc_typing_in_pane(tag_for_child(box, layout->pane))) break;
            /* MenuTabboxTag runs its base handler first. It may consume the
               input or rebuild the header, so resolve fresh tags afterwards. */
            tab_input.base_event(box, e);
            if (e[0x14] || e[0x15]) return;
            e[0x14] = 1;
            *(Resource **)(e + 0x18) = box;
            if (!pointer) return;
            Resource *header = tab_input.header(box);
            Resource *tab = tag_for_child(header, tab_resource);
            Resource *pane = tag_for_child(box, layout->pane);
            int target = pane ? tab_input.index_of(box, pane) : -1;
            int current = *(int *)(box + 0xf0);
            if (target >= 0 && current >= 0 && current != target && tab &&
                tab_input.pane_at(box, current) && tab_input.tab_at(header, target) == tab &&
                tab_input.available(pane))
                tab_input.select(box, target, current < target ? 6 : 5);
            return;
        }
    }
    tab_input.stock_event(box, e);
}

static BOOL replace_slot(void **slot, void *before, void *after) {
    DWORD old, ignored;
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) return FALSE;
    void *seen = InterlockedCompareExchangePointer(slot, after, before);
    VirtualProtect(slot, sizeof(*slot), old, &ignored);
    return seen == before;
}
BOOL install_mod_pane(BYTE *supported_image) {
    if (!supported_image || image) return FALSE;
    image = supported_image;
    void **box_get = (void **)(image + box_type.vtable + 0x20);
    void **header_get = (void **)(image + header_type.vtable + 0x20);
    void **factory = (void **)(image + box_type.vtable + 0x30);
    void **dispatch = (void **)(image + 0x1845220 + 0x20);
    void *native_dispatch = image + 0x3b8ac0;
    void *get = image + 0x3852e0;
    void *create = image + 0x384840;
    const BYTE getter_bytes[] = {0x48,0x8d,0x81,0xd0,0x01,0,0,0xc3};
    const BYTE construct_children[] = {0x48,0x8b,0xcb,0xff,0x50,0x20,0x48,0x8b,0x58,0x08};
    const BYTE acquire_resource[] = {0xf0,0xff,0x43,0x18};
    const BYTE append_element[] = {0x4c,0x89,0x34,0xe9};
    const BYTE default_focus[] = {0x48,0x8b,0x41,0x50,0x48,0x8b,0x88,0xe8,0x01,0,0};
    if (*box_get != get || *header_get != get || *factory != create || *dispatch != native_dispatch ||
        memcmp(get, getter_bytes, sizeof(getter_bytes)) ||
        memcmp(image + 0x38489b, construct_children, sizeof(construct_children)) ||
        memcmp(image + 0x384882, acquire_resource, sizeof(acquire_resource)) ||
        memcmp(image + 0x0fe385, append_element, sizeof(append_element)) ||
        memcmp(image + 0x3b95ec, default_focus, sizeof(default_focus))) return FALSE;
    construct = (Resource *(*)(void *))(image + 0x2034a0);
    release = (void (*)(Resource *))(image + 0x2084c0);
    append_pointer = (void (*)(RefArray *, Resource *))(image + 0x0fe310);
    tab_input.header = (void *)(image + 0x3b8f40);
    tab_input.hit = (void *)(image + 0x3c1700);
    tab_input.index_of = (void *)(image + 0x3b8d00);
    tab_input.pane_at = (void *)(image + 0x3b8ea0);
    tab_input.tab_at = (void *)(image + 0x3b9450);
    tab_input.available = (void *)(image + 0x3bf000);
    tab_input.select = (void *)(image + 0x3b92a0);
    tab_input.base_event = (void *)(image + 0x3bf800);
    tab_input.stock_event = (void *)native_dispatch;
    /* Install the factory last. Until then the getters unconditionally return
       the stock arrays. Never displace an existing UI mod's slot. */
    if (!replace_slot(box_get, get, factory_children)) return FALSE;
    if (!replace_slot(header_get, get, factory_children)) {
        replace_slot(box_get, factory_children, get);
        return FALSE;
    }
    if (!replace_slot(dispatch, native_dispatch, tab_box_event)) {
        replace_slot(header_get, factory_children, get);
        replace_slot(box_get, factory_children, get);
        return FALSE;
    }
    if (!replace_slot(factory, create, build_box)) {
        replace_slot(dispatch, tab_box_event, native_dispatch);
        replace_slot(header_get, factory_children, get);
        replace_slot(box_get, factory_children, get);
        return FALSE;
    }
    InterlockedExchange(&armed, 1);
    return TRUE;
}
