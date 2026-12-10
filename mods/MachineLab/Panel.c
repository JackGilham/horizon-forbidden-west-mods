#define WIN32_LEAN_AND_MEAN
#include "Panel.h"
#include "Catalogue.h"
#include "../HudFont.h"
#include <wchar.h>

enum { FAMILY = 101, FILTER, VARIANT, GOD, AMMO, SPAWN, REMOVE, STATUS };
static const wchar_t class_name[] = L"HFWMachineLab";
static const COLORREF ink = RGB(231, 231, 219), background = RGB(27, 38, 40);
static const COLORREF field = RGB(41, 54, 56), gold = RGB(226, 188, 102);
static LONG running;
// Only one panel thread exists at a time. Keep just the selection between visits.
static size_t last_entry;
static wchar_t last_family[128] = L"Field test variants", last_search[160];

typedef struct {
    HWND window, owner, family, filter, variants, god, ammo, spawn, remove, status;
    HFONT title_font, body_font;
    HBRUSH bg_brush, field_brush;
    wchar_t font_path[MAX_PATH];
    int dpi;
    LabView view;
} Panel;

static void wide(const char *text, wchar_t *out, int count)
{
    if (!MultiByteToWideChar(CP_UTF8,0,text,-1,out,count)) out[0] = 0;
}

static bool contains(const wchar_t *s, const wchar_t *part)
{
    return !*part || FindStringOrdinal(FIND_FROMSTART, s, -1, part, -1, TRUE) >= 0;
}

static int selected(Panel *p)
{
    LRESULT i = SendMessageW(p->variants, LB_GETCURSEL, 0, 0);
    return i == LB_ERR ? -1 : (int)SendMessageW(p->variants, LB_GETITEMDATA, i, 0);
}

static void set_text(HWND child, const wchar_t *label)
{
    wchar_t old[256];
    GetWindowTextW(child, old, ARRAYSIZE(old));
    if (wcscmp(old, label)) SetWindowTextW(child, label);
}

static void update(Panel *p)
{
    lab_view(&p->view);
    LabView *v = &p->view;
    int index = selected(p);
    bool missing = index >= 0 && machine_lab_catalogue[index].custom && !v->custom_installed;
    EnableWindow(p->spawn, index >= 0 && !missing && v->can_spawn && !v->pending);
    EnableWindow(p->remove, v->can_remove && !v->pending);
    EnableWindow(p->god, v->in_world && v->god_available);
    EnableWindow(p->ammo, v->in_world && v->ammo_available);
    set_text(p->god, v->want_god ? L"Godmode on" : v->god_active ? L"Godmode on (game)" : L"Godmode off");
    set_text(p->ammo, v->want_ammo ? L"Infinite ammo on" : v->ammo_active ? L"Ammo unlimited (game)" : L"Infinite ammo off");
    const wchar_t *status = v->status;
    if (!v->in_world) status = L"Load a save and return to gameplay to use the controls.";
    else if (missing) status = L"Enable the six-variant mod in Vortex and restart to spawn this machine.";
    else if (index < 0) status = L"No matching variant. Try another family or search.";
    else if (v->pending) status = L"Waiting for the gameplay update.";
    else if (v->tools_pending)
        status = L"Player changes take effect when gameplay resumes.";
    set_text(p->status, status);
}

static void filter_rows(Panel *p)
{
    LRESULT family = SendMessageW(p->family, CB_GETCURSEL, 0, 0);
    LRESULT length = SendMessageW(p->family, CB_GETLBTEXTLEN, family, 0);
    if (length >= 0 && (size_t)length < ARRAYSIZE(last_family))
        SendMessageW(p->family, CB_GETLBTEXT, family, (LPARAM)last_family);
    GetWindowTextW(p->filter, last_search, ARRAYSIZE(last_search));
    int selected_row = 0;
    SendMessageW(p->variants, WM_SETREDRAW, FALSE, 0);
    SendMessageW(p->variants, LB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < MACHINE_LAB_COUNT; ++i) {
        const MachineLabEntry *entry = &machine_lab_catalogue[i];
        wchar_t name[384], family_name[128];
        wide(entry->family, family_name, ARRAYSIZE(family_name));
        if (!wcscmp(last_family,L"Field test variants") ? !entry->custom :
            (wcscmp(last_family,L"All machines") && wcscmp(last_family,family_name))) continue;
        wide(entry->name, name, ARRAYSIZE(name));
        if (!contains(name,last_search) && !contains(family_name,last_search)) continue;
        LRESULT row = SendMessageW(p->variants, LB_ADDSTRING, 0, (LPARAM)name);
        if (row < 0) continue;
        SendMessageW(p->variants, LB_SETITEMDATA, row, (LPARAM)i);
        if (i == last_entry) selected_row = (int)row;
    }
    SendMessageW(p->variants, LB_SETCURSEL, selected_row, 0);
    SendMessageW(p->variants, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(p->variants, NULL, TRUE);
    update(p);
}

static HWND child(Panel *p, const wchar_t *cls, const wchar_t *text, DWORD style,
                  int id, int x, int y, int width, int height, HFONT font)
{
    HWND h = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
        MulDiv(x,p->dpi,96), MulDiv(y,p->dpi,96), MulDiv(width,p->dpi,96), MulDiv(height,p->dpi,96),
        p->window, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (h) SendMessageW(h, WM_SETFONT, (WPARAM)font, FALSE);
    return h;
}

static bool build_controls(Panel *p)
{
    bool registered = register_hud_font(p->font_path, ARRAYSIZE(p->font_path));
    p->title_font = hud_font(registered ? L"SST Condensed" : L"Bahnschrift Condensed",
                              MulDiv(25,p->dpi,96), FW_SEMIBOLD);
    p->body_font = hud_font(L"Segoe UI", MulDiv(16,p->dpi,96), FW_NORMAL);
    child(p,L"STATIC",L"Machine family",0,-1,18,12,340,28,p->title_font);
    p->family = child(p,L"COMBOBOX",L"",CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,FAMILY,18,48,352,245,p->body_font);
    child(p,L"STATIC",L"Find a variant",0,-1,18,91,325,21,p->body_font);
    p->filter = child(p,L"EDIT",L"",ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP,FILTER,18,117,352,27,p->body_font);
    p->variants = child(p,L"LISTBOX",L"",LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP,
                        VARIANT,18,154,352,179,p->body_font);
    p->god = child(p,L"BUTTON",L"Godmode off",BS_OWNERDRAW | WS_TABSTOP,GOD,18,347,170,33,p->body_font);
    p->ammo = child(p,L"BUTTON",L"Infinite ammo off",BS_OWNERDRAW | WS_TABSTOP,AMMO,200,347,170,33,p->body_font);
    p->spawn = child(p,L"BUTTON",L"Spawn 30 m ahead",BS_OWNERDRAW | WS_TABSTOP,SPAWN,18,394,171,39,p->body_font);
    p->remove = child(p,L"BUTTON",L"Remove last spawn",BS_OWNERDRAW | WS_TABSTOP,REMOVE,200,394,170,39,p->body_font);
    p->status = child(p,L"STATIC",L"",SS_LEFT,-1,18,447,352,64,p->body_font);
    if (!p->family || !p->filter || !p->variants || !p->god || !p->ammo || !p->spawn || !p->remove || !p->status)
        return false;
    SendMessageW(p->filter, EM_SETLIMITTEXT, ARRAYSIZE(last_search)-1, 0);
    SendMessageW(p->family, CB_ADDSTRING, 0, (LPARAM)L"Field test variants");
    SendMessageW(p->family, CB_ADDSTRING, 0, (LPARAM)L"All machines");
    for (size_t i = 0; i < MACHINE_LAB_COUNT; ++i) {
        wchar_t family_name[128];
        wide(machine_lab_catalogue[i].family, family_name, ARRAYSIZE(family_name));
        if (SendMessageW(p->family,CB_FINDSTRINGEXACT,(WPARAM)-1,(LPARAM)family_name) == CB_ERR)
            SendMessageW(p->family,CB_ADDSTRING,0,(LPARAM)family_name);
    }
    LRESULT row = SendMessageW(p->family,CB_FINDSTRINGEXACT,(WPARAM)-1,(LPARAM)last_family);
    SendMessageW(p->family, CB_SETCURSEL, row == CB_ERR ? 0 : row, 0);
    SetWindowTextW(p->filter, last_search);
    filter_rows(p);
    return true;
}

static void draw_button(Panel *p, const DRAWITEMSTRUCT *d)
{
    bool enabled = !(d->itemState & ODS_DISABLED);
    bool primary = enabled && d->CtlID == SPAWN;
    COLORREF fill = primary ? gold : field;
    if (enabled && (d->itemState & ODS_SELECTED)) fill = RGB(158,143,107);
    SetDCBrushColor(d->hDC, fill);
    FillRect(d->hDC, &d->rcItem, (HBRUSH)GetStockObject(DC_BRUSH));
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, enabled ? (primary ? background : ink) : RGB(143,151,150));
    HFONT old = SelectObject(d->hDC, p->body_font);
    wchar_t name[80];
    GetWindowTextW(d->hwndItem, name, ARRAYSIZE(name));
    RECT rect = d->rcItem;
    DrawTextW(d->hDC,name,-1,&rect,DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (enabled && (d->itemState & ODS_FOCUS)) {
        InflateRect(&rect,-3,-3); DrawFocusRect(d->hDC,&rect);
    }
    SelectObject(d->hDC,old);
}

static void close_panel(Panel *p, bool return_focus)
{
    lab_wait_for_key_release();
    if (return_focus && IsWindow(p->owner)) SetForegroundWindow(p->owner);
    DestroyWindow(p->window);
}

static void action(Panel *p, LabAction kind)
{
    int index = selected(p);
    if (kind == LAB_SPAWN && (index < 0 || !IsWindowEnabled(p->spawn))) return;
    const MachineLabEntry *e = index >= 0 ? &machine_lab_catalogue[index] : NULL;
    if (lab_action(kind,p->view.epoch,e ? e->setup_uuid : NULL,e ? e->root_uuid : NULL,e ? e->name : NULL)) {
        if (e) last_entry = (size_t)index;
        close_panel(p,true);
    } else update(p);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    Panel *p = (Panel *)GetWindowLongPtrW(hwnd,GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        p = ((CREATESTRUCTW *)lp)->lpCreateParams;
        p->window = hwnd;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,(LONG_PTR)p);
    }
    if (!p) return DefWindowProcW(hwnd,msg,wp,lp);
    switch (msg) {
    case WM_ERASEBKGND: {
        RECT rect; GetClientRect(hwnd,&rect); FillRect((HDC)wp,&rect,p->bg_brush); return 1;
    }
    case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: {
        bool label = msg == WM_CTLCOLORSTATIC;
        SetTextColor((HDC)wp,ink); SetBkColor((HDC)wp,label ? background : field);
        return (LRESULT)(label ? p->bg_brush : p->field_brush);
    }
    case WM_DRAWITEM: draw_button(p,(DRAWITEMSTRUCT *)lp); return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp)==FAMILY && HIWORD(wp)==CBN_SELCHANGE) filter_rows(p);
        if (LOWORD(wp)==FILTER && HIWORD(wp)==EN_CHANGE && p->status) filter_rows(p);
        if (LOWORD(wp)==VARIANT && HIWORD(wp)==LBN_SELCHANGE) {
            int index = selected(p); if (index >= 0) last_entry=(size_t)index;
            update(p);
        }
        if (LOWORD(wp)==VARIANT && HIWORD(wp)==LBN_DBLCLK) action(p,LAB_SPAWN);
        if (HIWORD(wp)==BN_CLICKED) {
            switch (LOWORD(wp)) {
            case GOD:   lab_set_tool(true,!p->view.want_god); update(p); break;
            case AMMO:  lab_set_tool(false,!p->view.want_ammo); update(p); break;
            case SPAWN: action(p,LAB_SPAWN); break;
            case REMOVE: action(p,LAB_REMOVE); break;
            }
        }
        return 0;
    case WM_TIMER:
        if (!IsWindow(p->owner) || IsIconic(p->owner)) close_panel(p,false); else update(p);
        return 0;
    case WM_CLOSE: close_panel(p,true); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

static DWORD WINAPI show_panel(void *owner)
{
    Panel p = {.owner=(HWND)owner};
    HINSTANCE app=GetModuleHandleW(NULL);
    WNDCLASSW cls={.lpfnWndProc=window_proc,.hInstance=app,.hCursor=LoadCursorW(NULL,MAKEINTRESOURCEW(32512)),
                   .lpszClassName=class_name};
    if (!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) goto done;
    RECT client;
    POINT base={0};
    if (!GetClientRect(p.owner,&client) || !ClientToScreen(p.owner,&base)) goto done;
    p.dpi=(int)GetDpiForWindow(p.owner);
    if (!p.dpi) p.dpi=96;
    p.dpi=max(1,min(p.dpi,min(client.right*96/403,client.bottom*96/574)));
    const DWORD style=WS_CAPTION | WS_SYSMENU | WS_POPUP | WS_CLIPCHILDREN;
    RECT box={0,0,MulDiv(388,p.dpi,96),MulDiv(511,p.dpi,96)};
    AdjustWindowRectExForDpi(&box,style,FALSE,WS_EX_TOOLWINDOW,p.dpi);
    p.bg_brush=CreateSolidBrush(background); p.field_brush=CreateSolidBrush(field);
    HWND window=CreateWindowExW(WS_EX_TOOLWINDOW,class_name,L"Machine Lab",style,
        base.x+max(0,(client.right-(box.right-box.left))/2), base.y+max(0,(client.bottom-(box.bottom-box.top))/2),
        box.right-box.left,box.bottom-box.top,p.owner,NULL,app,&p);
    if (window && build_controls(&p)) {
        ShowWindow(window,SW_SHOW); SetForegroundWindow(window); SetFocus(p.variants);
        SetTimer(window,1,200,NULL);
        MSG m;
        while (GetMessageW(&m,NULL,0,0)>0) {
            if (m.message==WM_KEYDOWN && (m.wParam==VK_ESCAPE ||
                (m.wParam==VK_F6 && !(m.lParam & (1L<<30)) && (GetKeyState(VK_CONTROL)&0x8000)))) {
                close_panel(&p,true); continue;
            }
            if (m.message==WM_KEYDOWN && m.wParam==VK_RETURN && GetFocus()==p.variants) {
                action(&p,LAB_SPAWN); continue;
            }
            if (!IsDialogMessageW(window,&m)) { TranslateMessage(&m); DispatchMessageW(&m); }
        }
    }
    if (IsWindow(window)) DestroyWindow(window);
    if (p.title_font) DeleteObject(p.title_font);
    if (p.body_font) DeleteObject(p.body_font);
    if (*p.font_path) RemoveFontResourceExW(p.font_path,FR_PRIVATE,NULL);
    if (p.bg_brush) DeleteObject(p.bg_brush);
    if (p.field_brush) DeleteObject(p.field_brush);
done:
    InterlockedExchange(&running,0);
    return 0;
}

void lab_open(HWND owner)
{
    if (InterlockedCompareExchange(&running,1,0)) return;
    HANDLE thread=CreateThread(NULL,0,show_panel,owner,0,NULL);
    if (thread) CloseHandle(thread); else InterlockedExchange(&running,0);
}
