#include "Dialog.h"
#include "Picker.h"
#include <stdatomic.h>
#include <string.h>

typedef struct { int count, capacity; GhostObject *items; } TagArray;
typedef GhostObject (*Factory)(GhostObject, GhostObject);

/* Skills page 71865:731 owns the overview grid and the native Reset dialog. */
static const BYTE skills_page_id[16] = {
    0xf0,0xcd,0x5b,0xc7,0x57,0xd8,0x44,0xd3,0x92,0x8a,0x11,0x9b,0x5d,0xb4,0x7d,0x86
};
static const BYTE overview_id[16] = {
    0x12,0x55,0xb7,0x6d,0x0b,0xe7,0x4b,0xfa,0x9d,0xbd,0x28,0x95,0x12,0xce,0xb3,0x67
};
static const BYTE close_id[16] = {
    0x71,0x32,0x18,0x56,0x08,0x4b,0x4d,0x3f,0xb3,0x23,0xc9,0x71,0x5d,0x13,0x01,0x2f
};
static struct { uintptr_t locator, slots[5]; } close_methods;
static bool installed;
enum { RESET_PENDING, RESET_BOUND, RESET_MISMATCH };
static atomic_int reset_status;
static atomic_bool mixed_layouts;
static struct {
    Factory build;
    GhostObject (*make)(GhostObject);
    void (*release)(GhostObject);
    void (*append)(TagArray *, GhostObject);
    GhostObject (*find_child)(GhostObject, const BYTE *);
    GhostObject (*find_tag)(GhostObject, const BYTE *);
    void (*open_dialog)(GhostObject, GhostObject);
    void (*close_dialog)(GhostObject, GhostObject);
    void (*set_focus)(GhostObject);
    bool (*select_cell)(GhostObject, int, BYTE);
    void (*refresh)(GhostObject, GhostObject);
} native;

static bool skills_page(GhostObject resource)
{
    return resource && ghost_ref(resource, 0) == ghost_image + 0x183d5e0 &&
           !memcmp(resource + 8, skills_page_id, sizeof skills_page_id);
}

static GhostObject picker_in_page(GhostObject page)
{
    const TagArray *children = (const TagArray *)(page + 0x20);
    for (int i = 0; i < children->count; ++i) {
        GhostObject child = children->items[i];
        if (child && ghost_picker_is_shell(ghost_ref(child, 0x50))) return child;
    }
    return NULL;
}

static void close_picker(GhostObject action, GhostObject menu, GhostObject tag, GhostObject input)
{
    (void)action;
    GhostObject router = menu ? ghost_ref(menu, 0x90) : NULL;
    GhostObject modal = router ? ghost_ref(router, 0x48) : NULL;
    if (!ghost_picker_contains_tag(modal, tag)) return;
    /* CloseDialog clears the modal focus path and resumes the saved notebook
       focus path, including its original grid cell. */
    native.close_dialog(menu, NULL);
    ghost_picker_end();
    /* Closing dispatches menu events. Find the current overview again before
       updating its Ghost Points legend for the newly published balance. */
    GhostObject overview = native.find_tag(menu, overview_id);
    GhostObject data = ghost_ref(menu, 0xa0);
    if (data && overview) native.refresh(data, overview);
    if (input) input[0x14] = 1;
}

static GhostObject make_close_action(void)
{
    GhostObject action = native.make(ghost_image + 0x2003870);
    if (!action) return NULL;
    InterlockedIncrement((volatile LONG *)(action + 0x18));
    if (ghost_ref(action, 0) != ghost_image + 0x18336e8) {
        native.release(action);
        return NULL;
    }
    memcpy(action + 8, close_id, sizeof close_id);
    *(uintptr_t **)action = close_methods.slots;
    return action;
}

bool ghost_reset_ready(GhostObject tag)
{
    /* Normally every Notebook shares the same layout. If two builds
       disagree, use the owning page, including for older, still open tags. */
    if (atomic_load(&mixed_layouts)) {
        for (int depth = 0; tag && depth < 32; ++depth, tag = ghost_ref(tag, 0x30)) {
            GhostObject resource = ghost_ref(tag, 0x50);
            if (skills_page(resource)) return ghost_check_reset(resource, false);
        }
    }
    /* During construction the parent link may not have been set yet. */
    return atomic_load(&reset_status) == RESET_BOUND;
}

static GhostObject build_page(GhostObject resource, GhostObject owner)
{
    if (!ghost_active() || !skills_page(resource)) return native.build(resource, owner);

    /* Building the stock page can register both the opener and the reset
       prompt. Bind the confirmation before either can advertise refunds. */
    int status = ghost_check_reset(resource, true) ? RESET_BOUND : RESET_MISMATCH;
    int previous = atomic_exchange(&reset_status, status);
    if (previous != RESET_PENDING && previous != status) atomic_store(&mixed_layouts, true);
    if (previous != status)
        ghost_menu_log(status == RESET_BOUND ? "\r\nBound the Reset Skills confirmation." :
                       "\r\nReset Skills confirmation layout differs. Ghost Levels unavailable.");
    GhostObject page = native.build(resource, owner);
    if (!page || status != RESET_BOUND || picker_in_page(page)) return page;
    GhostObject close = make_close_action();
    if (!close) return page;
    GhostObject panel = ghost_picker_content(page, close);
    native.release(close);
    if (!panel) return page;

    /* The factory retains the resource at tag+0x50 until the tag is destroyed.
       Its text bindings belong to this Notebook page and leave with the tag. */
    GhostObject dialog = native.build(panel, owner);
    native.release(panel);
    if (dialog && !ghost_ref(dialog, 0x30)) {
        native.append((TagArray *)(page + 0x20), dialog);
        *(GhostObject *)(dialog + 0x30) = page;
    }
    return page;
}

bool ghost_open_picker(GhostObject menu, GhostObject overview_tag)
{
    GhostObject router = menu ? ghost_ref(menu, 0x90) : NULL;
    if (!router || ghost_ref(router, 0x48) || !overview_tag || !ghost_active()) return false;
    GhostObject page = overview_tag;
    while (page && !skills_page(ghost_ref(page, 0x50))) page = ghost_ref(page, 0x30);
    if (!page) return false;

    GhostObject dialog = picker_in_page(page);
    GhostObject grid = dialog ? native.find_child(dialog, ghost_picker_grid_id) : NULL;
    if (!ghost_picker_is_grid(grid)) return false;

    ghost_picker_begin();
    native.open_dialog(menu, dialog);
    if (ghost_ref(router, 0x48) != dialog) {
        ghost_picker_end();
        return false;
    }
    /* Focusing the grid restores its previous cell, or the first one. Moving
       again only when needed avoids a second navigation sound. */
    native.set_focus(grid);
    if (ghost_picker_grid_index(grid) != 0) native.select_cell(grid, 0, 0);
    ghost_picker_refresh(menu, dialog);
    return true;
}

static bool replace_factory(void *expected, void *replacement)
{
    void **slot = (void **)(ghost_image + 0x183d5e0 + 0x30);
    DWORD protection, ignored;
    if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &protection)) return false;
    void *previous = InterlockedCompareExchangePointer(slot, replacement, expected);
    VirtualProtect(slot, sizeof *slot, protection, &ignored);
    return previous == expected;
}

bool ghost_prepare_dialog(void)
{
    if (memcmp(ghost_image + 0x3848d5, "\xff\x50\x30\x48\x8b\xd0\x48\x8d\x4e\x20", 10) ||
        memcmp(ghost_image + 0x3712f6, "\xb2\x01\x48\x8b\xcf\xe8", 6) ||
        memcmp(ghost_image + 0x3771d0, "\x48\x8b\x8b\x90\x00\x00\x00\xe8", 8) ||
        memcmp(ghost_image + 0x3ca930, "\x48\x85\xc9\x74\x19\x48\x8b\xd1", 8) ||
        memcmp(ghost_image + 0x3a4740, "\x48\x89\x5c\x24\x10\x48\x89\x74\x24\x18\x48\x89\x7c\x24\x20", 15) ||
        memcmp(ghost_image + 0x38c550, "\x48\x8b\x81\xe0\x01\x00\x00\x48\x85\xc0\x74\x18", 12) ||
        memcmp(ghost_image + 0x3a0250, "\x4c\x8b\xdc\x49\x89\x4b\x08\x55\x41\x56\x49\x8d\x6b\xa1", 14)) return false;
    native.build = (Factory)(ghost_image + 0x384840);
    native.make = (void *)(ghost_image + 0x2034a0);
    native.release = (void *)(ghost_image + 0x2084c0);
    native.append = (void *)(ghost_image + 0xfe310);
    native.find_child = (void *)(ghost_image + 0x3ba4c0);
    native.find_tag = (void *)(ghost_image + 0x371330);
    native.open_dialog = (void *)(ghost_image + 0x371250);
    native.close_dialog = (void *)(ghost_image + 0x377140);
    native.set_focus = (void *)(ghost_image + 0x3ca930);
    native.select_cell = (void *)(ghost_image + 0x3a4740);
    native.refresh = (void *)(ghost_image + 0x393e30);
    memcpy(&close_methods, ghost_image + 0x18336e8 - sizeof(uintptr_t), sizeof close_methods);
    close_methods.slots[4] = (uintptr_t)close_picker;
    installed = replace_factory(ghost_image + 0x384840, (void *)build_page);
    return installed;
}

void ghost_remove_dialog(void)
{
    if (installed && replace_factory((void *)build_page, ghost_image + 0x384840)) installed = false;
}
