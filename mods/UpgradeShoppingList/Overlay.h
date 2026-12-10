#include "QuestPanel.h"

static int page;
static PanelSurface surface;
typedef enum { NO_PAGE, BLANK_PAGE, OPEN_PAGE } PanelState;
static PanelState presented;
static POINT last_origin;
static HWND list_handle;
static const DisplayRow *ordered[MAX_MATERIALS];
static uint64_t panel_revision;
static SortMode sort_mode = MOST_NEEDED;
static GroupMode group_mode = GROUP_BY_TYPE;

static void cycle_sort(void)
{
    sort_mode = (SortMode)((sort_mode + 1) % SORT_MODE_COUNT);
    page = 0;
}

static void toggle_grouping(void)
{
    group_mode = group_mode == GROUP_BY_TYPE ? GROUP_BY_ITEM : GROUP_BY_TYPE;
    page = 0;
}

static int compare_materials(const DisplayRow *a, long long a_missing, const DisplayRow *b, long long b_missing)
{
    if (sort_mode == NAME_ASCENDING || sort_mode == NAME_DESCENDING) {
        const wchar_t *first = sort_mode == NAME_ASCENDING ? a->name : b->name;
        const wchar_t *second = sort_mode == NAME_ASCENDING ? b->name : a->name;
        int order = CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE,
                                    first, -1, second, -1, NULL, NULL, 0);
        if (!order) return wcscmp(first, second);
        if (order != CSTR_EQUAL) return order - CSTR_EQUAL;
    }
    if (a_missing != b_missing)
        return (a_missing < b_missing) == (sort_mode == LEAST_NEEDED) ? -1 : 1;
    return wcscmp(a->name, b->name);
}

static int compare_type_rows(const void *left, const void *right)
{
    const DisplayRow *a = *(const DisplayRow *const *)left;
    const DisplayRow *b = *(const DisplayRow *const *)right;
    if (a->group != b->group) return a->group < b->group ? -1 : 1;
    return compare_materials(a, max(a->total - a->owned, 0), b, max(b->total - b->owned, 0));
}

static int compare_pin_rows(const void *left, const void *right)
{
    const PinRequirement *a = left, *b = right;
    const DisplayRow *a_material = &panel_list->rows[a->material];
    const DisplayRow *b_material = &panel_list->rows[b->material];
    return compare_materials(a_material, max(a->amount - a_material->owned, 0),
                             b_material, max(b->amount - b_material->owned, 0));
}

static void add_panel_row(PanelPage *frame, const DisplayRow *material, long long missing,
                          int group, const wchar_t *heading)
{
    PanelRow *row = &frame->rows[frame->count];
    wcscpy(row->name, material->name);
    row->missing = missing;
    row->group = group;
    if (!frame->count || frame->rows[frame->count - 1].group != group) {
        wcscpy(row->heading, heading);
        ++frame->groups;
    }
    ++frame->count;
}

static void fill_type_page(PanelPage *frame, BOOL reorder)
{
    static int visible_count;
    if (reorder) {
        visible_count = 0;
        for (int i = 0; i < panel_list->count; ++i) {
            const DisplayRow *row = &panel_list->rows[i];
            if (show_all_parts || row->total > row->owned)
                ordered[visible_count++] = row;
        }
        qsort(ordered, visible_count, sizeof *ordered, compare_type_rows);
    }
    frame->pages = (visible_count + PAGE_SIZE - 1) / PAGE_SIZE;
    if (page >= frame->pages) page = 0;
    int start = page * PAGE_SIZE;
    static const wchar_t *const headings[] = {L"Animal", L"Machine", L"Misc"};
    for (int i = start; i < min(visible_count, start + PAGE_SIZE); ++i) {
        const DisplayRow *row = ordered[i];
        add_panel_row(frame, row, max(row->total - row->owned, 0), row->group, headings[row->group]);
    }
}

/* The panel owns this snapshot. Compact each recipe within its original slice
   so pagination only sees shortages. Combined material totals stay available. */
static void filter_pin_requirements(void)
{
    for (int i = 0; i < panel_list->jobs; ++i) {
        PinnedUpgrade *pin = &panel_list->pins[i];
        int kept = 0;
        for (int j = 0; j < pin->count; ++j) {
            PinRequirement part = panel_list->requirements[pin->first + j];
            if (part.amount > panel_list->rows[part.material].owned)
                panel_list->requirements[pin->first + kept++] = part;
        }
        pin->count = kept;
    }
}

/* Fit named sections inside the existing HUD. A section continuing onto a
   new page needs its heading again. Only sort recipes visible on this page. */
static void fill_item_page(PanelPage *frame)
{
    static uint64_t filtered_revision;
    if (!show_all_parts && filtered_revision != panel_revision) {
        filter_pin_requirements();
        filtered_revision = panel_revision;
    }
    int number = 0, rows = 0, height = 0;
    for (int i = 0; i < panel_list->jobs; ++i) {
        const PinnedUpgrade *pin = &panel_list->pins[i];
        for (int offset = 0; offset < pin->count;) {
            int fit = min(PAGE_SIZE - rows, (BODY_HEIGHT - height - GROUP_HEIGHT) / ROW_HEIGHT);
            if (fit <= 0) {
                ++number;
                rows = height = 0;
                fit = PAGE_SIZE;
            }
            int take = min(fit, pin->count - offset);
            if (number == page) {
                PinRequirement *recipe = &panel_list->requirements[pin->first];
                if (pin->count > 1) qsort(recipe, pin->count, sizeof *recipe, compare_pin_rows);
                for (int j = offset; j < offset + take; ++j) {
                    const DisplayRow *material = &panel_list->rows[recipe[j].material];
                    add_panel_row(frame, material, max(recipe[j].amount - material->owned, 0), i, pin->name);
                }
            }
            rows += take;
            height += GROUP_HEIGHT + take * ROW_HEIGHT;
            offset += take;
        }
    }
    frame->pages = rows ? number + 1 : 0;
}

static const PanelPage *snapshot_page(void)
{
    static PanelPage frame;
    AcquireSRWLockExclusive(&list_lock);
    BOOL changed = panel_revision != list_revision;
    if (changed) {
        exchange_published(&panel_list);
        panel_revision = list_revision;
    }
    ReleaseSRWLockExclusive(&list_lock);
    BOOL reorder = changed || frame.sort_mode != sort_mode || frame.group_mode != group_mode;
    if (!reorder && page == frame.number) return &frame;

    memset(&frame, 0, sizeof frame);
    frame.jobs = panel_list->jobs;
    frame.partial = panel_list->partial;
    frame.group_mode = group_mode;
    frame.sort_mode = sort_mode;
    if (group_mode == GROUP_BY_TYPE) {
        fill_type_page(&frame, reorder);
    } else {
        frame.partial |= panel_list->pins_partial;
        fill_item_page(&frame);
        if (page && page >= frame.pages) {
            page = 0;
            if (frame.pages) fill_item_page(&frame);
        }
    }
    frame.number = page;
    return &frame;
}

static LRESULT CALLBACK list_window(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT) {
        PAINTSTRUCT paint;
        BeginPaint(window, &paint);
        EndPaint(window, &paint);
        return 0;
    }
    if (message == WM_NCDESTROY && window == list_handle) {
        list_handle = NULL;
        presented = NO_PAGE;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static BOOL show_list(HINSTANCE instance, HWND owner, BOOL open)
{
    if (list_handle && GetWindow(list_handle, GW_OWNER) != owner)
        DestroyWindow(list_handle);
    if (!list_handle) {
        list_handle = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT,
            L"HFWUpgradeShoppingListWindow", L"Upgrade shopping list", WS_POPUP,
            0, 0, 0, 0, owner, NULL, instance, NULL);
        if (!list_handle) return FALSE;
    }
    RECT client;
    if (!GetClientRect(owner, &client)) return FALSE;
    if (!client.right || !client.bottom) {
        if (presented != NO_PAGE) ShowWindow(list_handle, SW_HIDE);
        presented = NO_PAGE;
        return TRUE;
    }
    int dpi = GetDpiForWindow(owner);
    if (!dpi) dpi = 96;
    dpi = max(1, min(dpi, min(client.right * 96 / PANEL_WIDTH, client.bottom * 96 / PANEL_HEIGHT)));
    BOOL resized = dpi != surface.dpi;
    if (!prepare_surface(&surface, dpi)) return FALSE;
    POINT origin = {max(0, client.right - surface.size.cx - MulDiv(20, dpi, 96)),
                    max(0, min(client.bottom - surface.size.cy, MulDiv(72, dpi, 96)))};
    if (!ClientToScreen(owner, &origin)) return FALSE;
    const PanelPage *frame = open ? snapshot_page() : NULL;
    BOOL repaint = open && (!surface.painted || memcmp(frame, &surface.frame, sizeof *frame));
    PanelState wanted = open ? OPEN_PAGE : BLANK_PAGE;
    if (presented != wanted || resized || repaint) {
        if (!present_page(list_handle, &surface, frame, repaint, origin)) return FALSE;
    } else if (origin.x != last_origin.x || origin.y != last_origin.y) {
        if (!SetWindowPos(list_handle, NULL, origin.x, origin.y, 0, 0,
                          SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER))
            return FALSE;
    }
    last_origin = origin;
    if (presented == NO_PAGE) ShowWindow(list_handle, SW_SHOWNOACTIVATE);
    presented = wanted;
    return TRUE;
}

static DWORD WINAPI overlay_thread(void *unused)
{
    (void)unused;
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSW cls = {.lpszClassName = L"HFWUpgradeShoppingListWindow", .hInstance = instance,
                     .lpfnWndProc = list_window};
    if (!RegisterClassW(&cls))
        return 1;
    if (!load_hud_fonts()) {
        release_hud_fonts();
        UnregisterClassW(cls.lpszClassName, instance);
        return 1;
    }
    BOOL was_f8 = FALSE, was_f9 = FALSE, was_f10 = FALSE, was_f11 = FALSE;
    ULONGLONG next_geometry = 0;
    for (;;) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) goto done;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        HWND foreground = GetForegroundWindow();
        DWORD pid = 0;
        GetWindowThreadProcessId(foreground, &pid);
        HWND owner = foreground && pid == GetCurrentProcessId() ? GetAncestor(foreground, GA_ROOTOWNER) : NULL;
        DWORD owner_pid = 0;
        if (owner) GetWindowThreadProcessId(owner, &owner_pid);
        BOOL focused = owner && owner_pid == GetCurrentProcessId() && !IsIconic(owner);
        BOOL f8 = focused && (GetAsyncKeyState(VK_F8) & 0x8000);
        BOOL f9 = focused && (GetAsyncKeyState(VK_F9) & 0x8000);
        BOOL f10 = focused && (GetAsyncKeyState(VK_F10) & 0x8000);
        BOOL f11 = (GetAsyncKeyState(VK_F11) & 0x8000) != 0;
        BOOL toggled = f8 && !was_f8;
        if (toggled)
            InterlockedExchange(&visible, !InterlockedCompareExchange(&visible, 0, 0));
        if (f9 && !was_f9 && visible) ++page;
        if (f10 && !was_f10 && visible) cycle_sort();
        if (f11 && !was_f11 && focused && visible) toggle_grouping();
        was_f8 = f8;
        was_f9 = f9;
        was_f10 = f10;
        was_f11 = f11;
        ULONGLONG now = GetTickCount64();
        if (focused && (visible || toggled || now >= next_geometry)) {
            next_geometry = now + 125;
            if (!show_list(instance, owner, visible != 0)) {
                if (list_handle && presented != NO_PAGE) ShowWindow(list_handle, SW_HIDE);
                presented = NO_PAGE;
                InterlockedExchange(&visible, FALSE);
                next_geometry = now + 1000;
            }
        } else if (!focused) {
            if (list_handle && presented != NO_PAGE) ShowWindow(list_handle, SW_HIDE);
            presented = NO_PAGE;
            next_geometry = 0;
        }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 25, QS_ALLINPUT);
    }
done:
    if (list_handle) DestroyWindow(list_handle);
    release_surface(&surface);
    release_hud_fonts();
    UnregisterClassW(cls.lpszClassName, instance);
    return 0;
}
