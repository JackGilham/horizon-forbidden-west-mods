#include "../GhostProgression/Dialog.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

GhostObject ghost_image;
typedef struct {
    _Alignas(8) BYTE page_res[0x60], panel_res[0x60], grid_res[0x60], action_res[0x60];
    _Alignas(8) BYTE page[0x98], overview[0x98], panel[0x98], grid[0x100];
    GhostObject children[2], panel_children[1];
} TestPage;
static GhostObject page_res, panel_res, grid_res, action_res, page, overview, panel, grid_tag;
static _Alignas(8) BYTE other[0x98];
static _Alignas(8) BYTE menu[0xb0], router[0x58], data[8], input[0x20];
static GhostObject focused, saved_focus, current_overview;
static GhostObject result_page, result_panel, result_focus;
static int page_calls, panel_calls, content_calls, releases, appends;
static int begins, ends, opens, closes, selections, focuses, refreshes, legend_refreshes;
static int save_id, view_save = -1;
static bool armed, reject_open, fail_action, wrong_action, wrong_content, change_overview;
static const BYTE page_uuid[16] = {0xf0,0xcd,0x5b,0xc7,0x57,0xd8,0x44,0xd3,
                                   0x92,0x8a,0x11,0x9b,0x5d,0xb4,0x7d,0x86};

static void put(GhostObject obj, unsigned offset, GhostObject value)
{
    *(GhostObject *)(obj + offset) = value;
}

bool ghost_active(void) { return armed; }
static bool can_bind = true;
static int bind_calls, bind_logs;
bool ghost_check_reset(GhostObject resource, bool install)
{
    if (!install) return resource[0x40] != 0;
    assert(resource == page_res);
    ++bind_calls;
    resource[0x40] = can_bind;
    return can_bind;
}
void ghost_menu_log(const char *line)
{
    assert(strstr(line, "Reset Skills"));
    ++bind_logs;
}

const BYTE ghost_picker_grid_id[16] = {0x10,0x30,0x50,0x70,1,2,3,4,5,6,7,8,9,1,0,1};
static const BYTE fixture_shell_id[16] = {0x21,0x43,0x65,0x87,3,4,5,6,7,8,5,3,6,5,6,7};
bool ghost_picker_is_shell(GhostObject resource)
{
    return resource && ghost_ref(resource, 0) == ghost_image + 0x183d5e0 &&
           !memcmp(resource + 8, fixture_shell_id, 16);
}

bool ghost_picker_is_grid(GhostObject tag)
{
    GhostObject resource = tag ? ghost_ref(tag, 0x50) : NULL;
    return resource && ghost_ref(tag, 0) == ghost_image + 0x18420b8 &&
           ghost_ref(resource, 0) == ghost_image + 0x1837d58 && !memcmp(resource + 8, ghost_picker_grid_id, 16);
}

bool ghost_picker_contains_tag(GhostObject shell, GhostObject candidate)
{
    if (!shell || !ghost_picker_is_shell(ghost_ref(shell, 0x50))) return false;
    TagArray *descendants = (TagArray *)(shell + 0x20);
    if (shell == candidate) return true;
    for (int i = 0; i < descendants->count; ++i)
        if (descendants->items[i] == candidate) return true;
    return false;
}

GhostObject ghost_picker_content(GhostObject owner, GhostObject close)
{
    assert(owner == page && close == action_res && *(LONG *)(close + 0x18) == 1);
    ++content_calls;
    if (wrong_content) return NULL;
    assert(InterlockedIncrement((LONG *)(panel_res + 0x18)) == 1);
    InterlockedIncrement((LONG *)(close + 0x18));
    put(panel_res, 0x38, close);
    return panel_res;
}

void ghost_picker_begin(void) { ++begins; view_save = save_id; }
void ghost_picker_end(void) { ++ends; view_save = -1; }
void ghost_picker_refresh(GhostObject m, GhostObject dialog)
{
    assert(m == menu && dialog == panel && focused == grid_tag && view_save == save_id);
    ++refreshes;
}

static GhostObject build_tag(GhostObject resource, GhostObject owner)
{
    assert(owner == menu);
    if (resource == panel_res) {
        ++panel_calls;
        assert(*(LONG *)(resource + 0x18) == 1);
        if (result_panel && !ghost_ref(result_panel, 0x30)) {
            InterlockedIncrement((LONG *)(resource + 0x18));
            put(result_panel, 0x50, resource);
        }
        return result_panel;
    }
    if (resource == page_res && armed) assert(ghost_reset_ready(NULL) == can_bind);
    ++page_calls;
    return result_page;
}

static GhostObject make_action(GhostObject type)
{
    assert(type == ghost_image + 0x2003870);
    if (fail_action) return NULL;
    assert(*(LONG *)(action_res + 0x18) == 0);
    put(action_res, 0, wrong_action ? NULL : ghost_image + 0x18336e8);
    return action_res;
}

static void release_resource(GhostObject object)
{
    assert(object == action_res || object == panel_res);
    LONG refs = InterlockedDecrement((LONG *)(object + 0x18));
    assert(refs >= 0);
    if (refs) return;
    if (object == panel_res) release_resource(ghost_ref(object, 0x38));
    else ++releases;
}

static void append_child(TagArray *array, GhostObject child)
{
    assert(array == (TagArray *)(page + 0x20) && child == panel && array->count < array->capacity);
    array->items[array->count++] = child;
    ++appends;
}

static GhostObject lookup_child(GhostObject parent, const BYTE *id)
{
    assert(parent == panel && !memcmp(id, ghost_picker_grid_id, 16));
    return result_focus;
}

static GhostObject lookup_overview(GhostObject m, const BYTE *id)
{
    assert(m == menu && view_save == -1 && !memcmp(id, overview_id, 16));
    return current_overview;
}

static void open_native(GhostObject m, GhostObject dialog)
{
    assert(m == menu && dialog == panel && !ghost_ref(router, 0x48) && view_save == save_id);
    ++opens;
    if (reject_open) return;
    saved_focus = focused;
    put(router, 0x48, dialog);
    focused = dialog;
}

static void close_native(GhostObject m, GhostObject argument)
{
    assert(m == menu && !argument && ghost_ref(router, 0x48) == panel);
    ++closes;
    put(router, 0x48, NULL);
    focused = saved_focus;
    if (change_overview) current_overview = other;
}

static bool select_cell(GhostObject target, int index, BYTE direction)
{
    assert(target == grid_tag && focused == grid_tag && index == 0 && !direction && ghost_ref(router, 0x48) == panel);
    *(int *)(target + 0xf0) = index;
    ++selections;
    return true;
}

static void focus_tag(GhostObject target)
{
    assert(target == grid_tag && ghost_ref(router, 0x48) == panel);
    focused = target;
    /* The native grid selects its first cell when it has no selection. */
    if (*(int *)(target + 0xf0) < 0) *(int *)(target + 0xf0) = 0;
    ++focuses;
}

static void refresh_legend(GhostObject source, GhostObject target)
{
    assert(source == data && target == current_overview && view_save == -1);
    ++legend_refreshes;
}

static void signature(unsigned rva, const BYTE *value, size_t length)
{
    assert(VirtualAlloc(ghost_image + rva, length, MEM_COMMIT, PAGE_READWRITE));
    memcpy(ghost_image + rva, value, length);
}

static Factory install(void)
{
    ghost_image = VirtualAlloc(NULL, 0x2100000, MEM_RESERVE, PAGE_NOACCESS);
    assert(ghost_image);
    signature(0x3848d5, (const BYTE *)"\xff\x50\x30\x48\x8b\xd0\x48\x8d\x4e\x20", 10);
    signature(0x3712f6, (const BYTE *)"\xb2\x01\x48\x8b\xcf\xe8", 6);
    signature(0x3771d0, (const BYTE *)"\x48\x8b\x8b\x90\x00\x00\x00\xe8", 8);
    signature(0x3ca930, (const BYTE *)"\x48\x85\xc9\x74\x19\x48\x8b\xd1", 8);
    signature(0x3a4740, (const BYTE *)"\x48\x89\x5c\x24\x10\x48\x89\x74\x24\x18\x48\x89\x7c\x24\x20", 15);
    signature(0x38c550, (const BYTE *)"\x48\x8b\x81\xe0\x01\x00\x00\x48\x85\xc0\x74\x18", 12);
    signature(0x3a0250, (const BYTE *)"\x4c\x8b\xdc\x49\x89\x4b\x08\x55\x41\x56\x49\x8d\x6b\xa1", 14);
    assert(VirtualAlloc(ghost_image + 0x18336e0, sizeof close_methods, MEM_COMMIT, PAGE_READWRITE));
    Factory *slot = (Factory *)(ghost_image + 0x183d5e0 + 0x30);
    assert(VirtualAlloc(slot, sizeof *slot, MEM_COMMIT, PAGE_READWRITE));
    *slot = (Factory)(ghost_image + 0x384840);
    /* A changed game executable leaves the stock factory in place. */
    const unsigned guarded[] = {0x3848d5, 0x3712f6, 0x3771d0, 0x3ca930, 0x3a4740, 0x38c550, 0x3a0250};
    for (size_t i = 0; i < ARRAYSIZE(guarded); ++i) {
        ghost_image[guarded[i]] ^= 1;
        assert(!ghost_prepare_dialog() && *slot == (Factory)(ghost_image + 0x384840));
        ghost_image[guarded[i]] ^= 1;
    }
    assert(ghost_prepare_dialog() && *slot == build_page);
    native.build = build_tag;
    native.make = make_action;
    native.release = release_resource;
    native.append = append_child;
    native.find_child = lookup_child;
    native.find_tag = lookup_overview;
    native.open_dialog = open_native;
    native.close_dialog = close_native;
    native.select_cell = select_cell;
    native.set_focus = focus_tag;
    native.refresh = refresh_legend;
    return *slot;
}

static void use_page(TestPage *book)
{
    page_res = book->page_res; panel_res = book->panel_res; grid_res = book->grid_res;
    action_res = book->action_res; page = book->page; overview = book->overview;
    panel = book->panel; grid_tag = book->grid;
}

static void init_page(TestPage *book)
{
    use_page(book);
    put(page_res, 0, ghost_image + 0x183d5e0);
    memcpy(page_res + 8, page_uuid, sizeof page_uuid);
    put(panel_res, 0, ghost_image + 0x183d5e0);
    memcpy(panel_res + 8, fixture_shell_id, sizeof fixture_shell_id);
    put(grid_res, 0, ghost_image + 0x1837d58);
    memcpy(grid_res + 8, ghost_picker_grid_id, 16);
    put(grid_tag, 0, ghost_image + 0x18420b8);
    put(grid_tag, 0x50, grid_res);
    put(grid_tag, 0x30, panel);
    book->panel_children[0] = grid_tag;
    *(TagArray *)(panel + 0x20) = (TagArray){1, 1, book->panel_children};
    put(page, 0x50, page_res);
    put(overview, 0x30, page);
    book->children[0] = overview;
    *(TagArray *)(page + 0x20) = (TagArray){1, 2, book->children};
}

static void test_host(Factory factory)
{
    assert(!factory(page_res, menu));
    result_page = page;
    assert(factory(page_res, menu) == page && !content_calls && !appends);
    armed = true;
    assert(factory(panel_res + 8, menu) == page && !content_calls);
    fail_action = true;
    assert(factory(page_res, menu) == page && !content_calls);
    fail_action = false;
    wrong_action = true;
    assert(factory(page_res, menu) == page && releases == 1 && !content_calls);
    wrong_action = false;
    wrong_content = true;
    assert(factory(page_res, menu) == page && content_calls == 1 && !panel_calls);
    wrong_content = false;
    assert(factory(page_res, menu) == page && content_calls == 2 && panel_calls == 1 && !appends);
    result_panel = panel;
    put(panel, 0x30, other);
    assert(factory(page_res, menu) == page && !appends && ghost_ref(panel, 0x30) == other);
    put(panel, 0x30, NULL);
    assert(factory(page_res, menu) == page && appends == 1 && ghost_ref(panel, 0x30) == page);
    assert(factory(page_res, menu) == page && appends == 1 && panel_calls == 3);
    assert(content_calls == 4 && page_calls == 10);
    assert(*(LONG *)(action_res + 0x18) == 1 && *(LONG *)(panel_res + 0x18) == 1);
    assert(bind_calls == 7 && bind_logs == 1);
}

static void test_modal(void)
{
    put(menu, 0x90, router);
    put(menu, 0xa0, data);
    focused = current_overview = overview;
    assert(!ghost_open_picker(NULL, overview) && !ghost_open_picker(menu, NULL));
    assert(!ghost_open_picker(menu, other) && !begins);
    armed = false;
    assert(!ghost_open_picker(menu, overview) && !begins);
    armed = true;
    put(router, 0x48, other);
    assert(!ghost_open_picker(menu, overview) && !begins);
    close_picker(action_res, menu, other, input);
    assert(!closes && !input[0x14]);
    put(router, 0x48, NULL);
    assert(!ghost_open_picker(menu, overview) && !begins);
    result_focus = other;
    assert(!ghost_open_picker(menu, overview) && !begins);
    result_focus = grid_tag;
    grid_res[8] ^= 1;
    assert(!ghost_open_picker(menu, overview) && !begins);
    grid_res[8] ^= 1;
    reject_open = true;
    assert(!ghost_open_picker(menu, overview) && begins == 1 && ends == 1 && view_save == -1);
    assert(!focuses && !refreshes && !selections);
    reject_open = false;
    for (int i = 0; i < 3; ++i) {
        save_id = i + 1;
        /* The native grid remembers its cell; every visit starts at the first. */
        *(int *)(grid_tag + 0xf0) = i ? 9 : -1;
        assert(ghost_open_picker(menu, overview) && view_save == save_id);
        assert(focused == grid_tag && *(int *)(grid_tag + 0xf0) == 0);
        assert(!ghost_open_picker(menu, overview) && begins == i + 2);
        assert(refreshes == i + 1 && selections == i && focuses == i + 1);
        input[0x14] = 0;
        change_overview = i == 1;
        close_picker(action_res, menu, grid_tag, input);
        assert(input[0x14] && !ghost_ref(router, 0x48) && focused == overview);
        assert(view_save == -1 && ends == i + 2 && legend_refreshes == i + 1);
        assert(current_overview == (change_overview ? other : overview));
        current_overview = overview;
        input[0x14] = 0;
        close_picker(action_res, menu, grid_tag, input);
        assert(!input[0x14] && closes == i + 1);
    }
    assert(opens == 4);
}

static void retire_page(TestPage *book)
{
    use_page(book);
    release_resource(ghost_ref(panel, 0x50)); /* The native tag drops its last resource reference. */
    assert(*(LONG *)(panel_res + 0x18) == 0 && *(LONG *)(action_res + 0x18) == 0);
    DWORD old;
    assert(VirtualProtect(book, sizeof *book, PAGE_NOACCESS, &old));
}

int main(void)
{
    Factory factory = install();
    TestPage *first = VirtualAlloc(NULL, sizeof *first, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    TestPage *second = VirtualAlloc(NULL, sizeof *second, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(first && second);
    init_page(first);
    test_host(factory);
    test_modal();

    /* A second notebook mounts its own shell while the first tree still exists. */
    init_page(second);
    result_page = page;
    result_panel = panel;
    result_focus = grid_tag;
    can_bind = false;
    assert(factory(page_res, menu) == page && !ghost_reset_ready(overview) && appends == 1);
    assert(ghost_reset_ready(first->overview));
    assert(factory(page_res, menu) == page && bind_logs == 2 && content_calls == 4);
    can_bind = true;
    assert(factory(page_res, menu) == page && appends == 2 && content_calls == 5);
    assert(ghost_reset_ready(overview) && bind_logs == 3);
    assert(factory(page_res, menu) == page && appends == 2 && content_calls == 5);
    assert(ghost_ref(first->panel, 0x50) == first->panel_res && ghost_ref(panel, 0x50) == panel_res);
    assert(*(LONG *)(first->panel_res + 0x18) == 1 && *(LONG *)(panel_res + 0x18) == 1);
    focused = current_overview = overview;
    assert(ghost_open_picker(menu, overview));
    input[0x14] = 0;
    close_picker(first->action_res, menu, first->grid, input);
    assert(!input[0x14] && ghost_ref(router, 0x48) == second->panel);
    GhostObject former_tag = first->grid, former_action = first->action_res;
    retire_page(first);
    use_page(second);
    close_picker(former_action, menu, former_tag, input);
    assert(!input[0x14] && ghost_ref(router, 0x48) == panel);
    close_picker(action_res, menu, grid_tag, input);
    assert(input[0x14] && !ghost_ref(router, 0x48));
    retire_page(second);
    assert(VirtualFree(first, 0, MEM_RELEASE) && VirtualFree(second, 0, MEM_RELEASE));
    ghost_remove_dialog();
    assert(*(Factory *)(ghost_image + 0x183d5e0 + 0x30) == (Factory)(ghost_image + 0x384840));
    assert(VirtualFree(ghost_image, 0, MEM_RELEASE));
    puts("Ghost dialog factory, overlapping notebooks, stale Back, focus and save reopen fixtures passed.");
    return 0;
}
