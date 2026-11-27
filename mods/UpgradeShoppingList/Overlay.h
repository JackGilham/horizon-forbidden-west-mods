#include "QuestPanel.h"

static int page;
static PanelSurface surface;
typedef enum { NO_PAGE, BLANK_PAGE, OPEN_PAGE } PanelState;
static PanelState presented;
static POINT last_origin;
static HWND list_handle;
/* Only the overlay thread touches the snapshot, order or page controls. */
static ShoppingList panel_list;
static const DisplayRow *ordered[MAX_MATERIALS];
static uint64_t panel_revision;
static SortMode sort_mode = MOST_NEEDED, panel_sort_mode = MOST_NEEDED;

static void cycle_sort(void)
{
    sort_mode = (SortMode)((sort_mode + 1) % SORT_MODE_COUNT);
    page = 0;
}

static long long shortage(const DisplayRow *row)
{
    return max(row->total - row->owned, 0);
}

static int compare_rows(const void *left, const void *right)
{
    const DisplayRow *a = *(const DisplayRow *const *)left;
    const DisplayRow *b = *(const DisplayRow *const *)right;
    if (a->group != b->group) return a->group < b->group ? -1 : 1;
    if (sort_mode == NAME_ASCENDING || sort_mode == NAME_DESCENDING) {
        const wchar_t *first = sort_mode == NAME_ASCENDING ? a->name : b->name;
        const wchar_t *second = sort_mode == NAME_ASCENDING ? b->name : a->name;
        int order = CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE,
                                    first, -1, second, -1, NULL, NULL, 0);
        if (!order) return wcscmp(first, second);
        if (order != CSTR_EQUAL) return order - CSTR_EQUAL;
    }
    long long a_missing = shortage(a), b_missing = shortage(b);
    if (a_missing != b_missing)
        return (a_missing < b_missing) == (sort_mode == LEAST_NEEDED) ? -1 : 1;
    return wcscmp(a->name, b->name);
}

static void snapshot_page(PanelPage *frame)
{
    memset(frame, 0, sizeof *frame);
    AcquireSRWLockShared(&list_lock);
    BOOL changed = panel_revision != list_revision;
    if (changed) {
        memcpy(&panel_list, &latest, offsetof(ShoppingList, rows) + (size_t)latest.count * sizeof latest.rows[0]);
        panel_revision = list_revision;
    }
    ReleaseSRWLockShared(&list_lock);
    if (changed || sort_mode != panel_sort_mode) {
        for (int i = 0; i < panel_list.count; ++i)
            ordered[i] = &panel_list.rows[i];
        qsort(ordered, panel_list.count, sizeof *ordered, compare_rows);
        panel_sort_mode = sort_mode;
    }
    frame->jobs = panel_list.jobs;
    frame->partial = panel_list.partial;
    frame->sort_mode = sort_mode;
    frame->pages = (panel_list.count + PAGE_SIZE - 1) / PAGE_SIZE;
    if (page >= frame->pages) page = 0;
    frame->number = page;
    int start = page * PAGE_SIZE;
    frame->count = min(panel_list.count - start, PAGE_SIZE);
    for (int i = 0; i < frame->count; ++i) {
        const DisplayRow *row = ordered[start + i];
        wcscpy(frame->rows[i].name, row->name);
        frame->rows[i].missing = shortage(row);
        frame->rows[i].group = row->group;
        if (!i || frame->rows[i-1].group != row->group)
            ++frame->groups;
    }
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
    PanelPage frame;
    BOOL repaint = FALSE;
    if (open) {
        snapshot_page(&frame);
        repaint = !surface.painted || memcmp(&frame, &surface.frame, sizeof frame);
    }
    PanelState wanted = open ? OPEN_PAGE : BLANK_PAGE;
    if (presented != wanted || resized || repaint) {
        if (!present_page(list_handle, &surface, open ? &frame : NULL, repaint, origin)) return FALSE;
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
    BOOL was_f8 = FALSE, was_f9 = FALSE, was_f10 = FALSE;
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
        BOOL toggled = f8 && !was_f8;
        if (toggled)
            InterlockedExchange(&visible, !InterlockedCompareExchange(&visible, 0, 0));
        if (f9 && !was_f9 && visible) ++page;
        if (f10 && !was_f10 && visible) cycle_sort();
        was_f8 = f8;
        was_f9 = f9;
        was_f10 = f10;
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
