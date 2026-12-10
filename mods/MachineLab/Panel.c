#define WIN32_LEAN_AND_MEAN
#include "Panel.h"
#include "Catalogue.h"
#include "../HudFont.h"
#include <string.h>
#include <wchar.h>

enum { PAGE = 7, QUERY_SIZE = 48, HUD_KEY = WM_APP + 42, HUD_WAKE };
static const wchar_t class_name[] = L"HFWMachineLabHud";
static const COLORREF paper = RGB(222,226,213), mist = RGB(165,192,185);
static const COLORREF brass = RGB(238,199,117), sea = RGB(18,37,44);
static const DWORD hud_styles = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT;

typedef struct {
    const char *families[MACHINE_LAB_COUNT + 2];
    int matches[MACHINE_LAB_COUNT], family_count, family, count, row;
    bool searching;
    wchar_t query[QUERY_SIZE];
} Picker;

typedef struct {
    HWND owner, window;
    HFONT title, body, small;
    int scale;
    RECT bounds;
    LabView view;
    wchar_t font_path[MAX_PATH];
} Panel;

static Picker picker;  /* Selection and filter survive closing the HUD. */
static SRWLOCK gate = SRWLOCK_INIT;
static bool running, wanted;
static HWND input_window, input_owner;
static bool input_search, key_down[256], claimed_release[256];
static ULONGLONG last_present_check;

static void widen(const char *src, wchar_t *dst, int capacity)
{
    if (!MultiByteToWideChar(CP_UTF8,0,src,-1,dst,capacity)) dst[0]=0;
}

static int selected(const Picker *model) { return model->count ? model->matches[model->row] : -1; }

static void filter(Picker *model, int preserve)
{
    model->count = model->row = 0;
    for (int i=0; i<(int)MACHINE_LAB_COUNT; ++i) {
        const MachineLabEntry *e=&machine_lab_catalogue[i];
        if ((!model->family && !e->custom) ||
            (model->family>=2 && strcmp(e->family,model->families[model->family]))) continue;
        wchar_t name[180];
        widen(e->name,name,ARRAYSIZE(name));
        if (*model->query && FindStringOrdinal(FIND_FROMSTART,name,-1,model->query,-1,TRUE)<0) continue;
        if (i==preserve) model->row=model->count;
        model->matches[model->count++]=i;
    }
}

static void initialize_picker(Picker *model)
{
    if (model->family_count) return;
    model->families[0]="Field test variants";
    model->families[1]="All machines";
    model->family_count=2;
    for (size_t i=0; i<MACHINE_LAB_COUNT; ++i) {
        const char *family=machine_lab_catalogue[i].family;
        int at=2;
        while (at<model->family_count && strcmp(model->families[at],family)<0) ++at;
        if (at<model->family_count && !strcmp(model->families[at],family)) continue;
        memmove(model->families+at+1,model->families+at,(size_t)(model->family_count-at)*sizeof family);
        model->families[at]=family;
        ++model->family_count;
    }
    filter(model,-1);
}

static bool can_spawn(const LabView *v, int index)
{
    return index>=0 && v->in_world && v->can_spawn && !v->pending &&
           (!machine_lab_catalogue[index].custom || v->custom_installed);
}

static void refresh_view(Panel *p)
{
    LabView next;
    lab_view(&next);
    if (memcmp(&p->view,&next,sizeof next)) {
        p->view=next;
        InvalidateRect(p->window,NULL,FALSE);
    }
}

/* The gameplay window's own message pump delivers just the HUD keys. Keyboard
   Raw Input and legacy messages can both describe one physical key press. */
static bool route_key(unsigned key, bool down, bool modified, bool *edge)
{
    *edge=false;
    if (key>=ARRAYSIZE(key_down)) return false;
    if (key_down[key]) {
        if (!down) key_down[key]=false;
        return true;
    }
    if (!down) return claimed_release[key];
    claimed_release[key]=false;
    if (modified) return false;
    bool text = key==VK_BACK || key==VK_SPACE || key==VK_OEM_MINUS ||
                (key>='A' && key<='Z') || (key>='0' && key<='9');
    bool hud = key==VK_F6 || key==VK_ESCAPE || key==VK_OEM_2 || key==VK_UP || key==VK_DOWN ||
               key==VK_LEFT || key==VK_RIGHT || key==VK_PRIOR || key==VK_NEXT || key==VK_INSERT ||
               key==VK_DELETE || key==VK_HOME || key==VK_END || (input_search && (text || key==VK_RETURN));
    if (!hud) return false;
    key_down[key]=true;
    claimed_release[key]=true;
    if (key==VK_OEM_2) input_search=true;
    else if (key==VK_ESCAPE || key==VK_RETURN) input_search=false;
    *edge=key!=VK_F6;
    return true;
}

static LRESULT CALLBACK game_message(int code, WPARAM removed, LPARAM data)
{
    if (code!=HC_ACTION || removed!=PM_REMOVE) return CallNextHookEx(NULL,code,removed,data);
    MSG *msg=(MSG *)data;
    bool raw=msg->message==WM_INPUT;
    if (!raw && msg->message!=WM_KEYDOWN && msg->message!=WM_KEYUP)
        return CallNextHookEx(NULL,code,removed,data);
    if (raw) {
        RAWINPUTHEADER info;
        UINT size=sizeof info;
        if (GetRawInputData((HRAWINPUT)msg->lParam,RID_HEADER,&info,&size,sizeof info)!=sizeof info ||
            info.dwType!=RIM_TYPEKEYBOARD) return CallNextHookEx(NULL,code,removed,data);
    }
    AcquireSRWLockShared(&gate);
    HWND owner=input_owner, window=input_window;
    ReleaseSRWLockShared(&gate);
    if (!owner || !window || GetForegroundWindow()!=owner ||
        (msg->hwnd!=owner && !IsChild(owner,msg->hwnd))) return CallNextHookEx(NULL,code,removed,data);
    unsigned key=(unsigned)msg->wParam;
    bool down=msg->message==WM_KEYDOWN;
    if (raw) {
        RAWINPUT event;
        UINT size=sizeof event;
        if (GetRawInputData((HRAWINPUT)msg->lParam,RID_INPUT,&event,&size,sizeof(RAWINPUTHEADER))==(UINT)-1)
            return CallNextHookEx(NULL,code,removed,data);
        key=event.data.keyboard.VKey;
        down=!(event.data.keyboard.Flags & RI_KEY_BREAK);
    }
    bool modified=((GetKeyState(VK_MENU)|GetKeyState(VK_CONTROL)|GetKeyState(VK_LWIN)|GetKeyState(VK_RWIN)) & 0x8000)!=0;
    bool edge=false, consume=false;
    AcquireSRWLockExclusive(&gate);
    if (input_window==window && input_owner==owner) {
        consume=route_key(key,down,modified,&edge);
        if (edge) PostMessageW(window,HUD_KEY,key,0);
    }
    ReleaseSRWLockExclusive(&gate);
    if (consume) {
        if (raw && GET_RAWINPUT_CODE_WPARAM(msg->wParam)==RIM_INPUT)
            DefWindowProcW(msg->hwnd,WM_INPUT,msg->wParam,msg->lParam);
        msg->message=WM_NULL; msg->wParam=0; msg->lParam=0;
    }
    return CallNextHookEx(NULL,code,removed,data);
}

static bool handle_key(Picker *model, unsigned key, const LabView *v)
{
    int index=selected(model);
    size_t length=wcslen(model->query);
    if (key==VK_ESCAPE) {
        if (!model->searching) return false;
        model->searching=false;
        model->query[0]=0;
        filter(model,index);
    } else if (key==VK_OEM_2) {
        model->searching=true;
    } else if (key==VK_RETURN && model->searching) {
        model->searching=false;
    } else if (model->searching && key==VK_BACK) {
        if (length) model->query[length-1]=0;
        filter(model,index);
    } else if (model->searching && (key==VK_SPACE || key==VK_OEM_MINUS ||
               (key>='A' && key<='Z') || (key>='0' && key<='9'))) {
        if (length+1<ARRAYSIZE(model->query)) {
            model->query[length]=key==VK_OEM_MINUS ? L'-' : (wchar_t)key;
            model->query[length+1]=0;
            filter(model,index);
        }
    } else if (key==VK_LEFT || key==VK_RIGHT) {
        model->family=(model->family+model->family_count+(key==VK_LEFT?-1:1))%model->family_count;
        filter(model,-1);
    } else if (key==VK_UP || key==VK_DOWN || key==VK_PRIOR || key==VK_NEXT) {
        int delta=key==VK_UP ? -1 : key==VK_DOWN ? 1 : key==VK_PRIOR ? -PAGE : PAGE;
        model->row=max(0,min(model->count-1,model->row+delta));
    } else if (key==VK_INSERT && can_spawn(v,index)) {
        const MachineLabEntry *e=&machine_lab_catalogue[index];
        lab_action(LAB_SPAWN,v->epoch,e->setup_uuid,e->root_uuid,e->name);
    } else if (key==VK_DELETE && v->in_world && v->can_remove && !v->pending) {
        lab_action(LAB_REMOVE,v->epoch,NULL,NULL,NULL);
    } else if (key==VK_HOME && v->in_world && v->god_available) {
        lab_set_tool(true,!v->want_god);
    } else if (key==VK_END && v->in_world && v->ammo_available) {
        lab_set_tool(false,!v->want_ammo);
    }
    return true;
}

static int px(const Panel *p,int units) { return MulDiv(units,p->scale,96); }

static void band(Panel *p,HDC dc,int x,int y,int right,int bottom,COLORREF color)
{
    RECT r={px(p,x),px(p,y),px(p,right),px(p,bottom)};
    SetDCBrushColor(dc,color); FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
}

static void label(Panel *p,HDC dc,HFONT font,COLORREF color,int x,int y,int right,int bottom,
                  const wchar_t *text,UINT flags)
{
    RECT r={px(p,x),px(p,y),px(p,right),px(p,bottom)};
    SelectObject(dc,font); SetTextColor(dc,color);
    DrawTextW(dc,text,-1,&r,DT_NOPREFIX|flags);
}

static void paint(Panel *p,HDC dc)
{
    const Picker *m=&picker;
    const LabView *v=&p->view;
    int current=selected(m);
    wchar_t text[200], family[140];
    SetBkMode(dc,TRANSPARENT);
    band(p,dc,0,0,408,554,sea); band(p,dc,0,0,4,554,RGB(91,151,151));
    label(p,dc,p->title,paper,19,8,250,48,L"MACHINE LAB",DT_SINGLELINE);
    label(p,dc,p->small,mist,280,17,390,42,L"F6  CLOSE",DT_RIGHT);
    band(p,dc,18,50,390,51,RGB(76,112,116));
    widen(m->families[m->family],family,ARRAYSIZE(family));
    label(p,dc,p->body,brass,19,59,270,85,family,DT_SINGLELINE|DT_END_ELLIPSIS);
    label(p,dc,p->small,mist,266,63,390,85,L"\x2190 \x2192  FAMILY",DT_RIGHT);
    if (*m->query || m->searching) {
        swprintf(text,ARRAYSIZE(text),m->searching ? L"Find   %ls_" : L"Filter   %ls",m->query);
    } else wcscpy(text,L"/  Find a variant");
    label(p,dc,p->small,m->searching?brass:mist,20,91,390,115,text,DT_SINGLELINE|DT_END_ELLIPSIS);
    int first=m->row/PAGE*PAGE;
    for (int line=0;line<PAGE && first+line<m->count;++line) {
        int y=122+line*27, row=first+line;
        bool active=(row==m->row);
        if (active) {band(p,dc,16,y,391,y+26,RGB(52,72,70)); band(p,dc,16,y,19,y+26,brass);}
        widen(machine_lab_catalogue[m->matches[row]].name,text,ARRAYSIZE(text));
        label(p,dc,p->body,active?brass:paper,27,y+1,382,y+26,text,DT_SINGLELINE|DT_END_ELLIPSIS);
    }
    if (!m->count) label(p,dc,p->body,mist,25,126,384,153,L"No matching variants",DT_SINGLELINE);
    swprintf(text,ARRAYSIZE(text),L"%d / %d",m->count ? m->row+1 : 0,m->count);
    label(p,dc,p->small,mist,18,319,268,340,L"\x2191 \x2193  Select     PgUp / PgDn  Page",DT_SINGLELINE);
    label(p,dc,p->small,mist,292,319,390,340,text,DT_RIGHT);
    band(p,dc,18,348,390,349,RGB(76,112,116));
    label(p,dc,p->body,can_spawn(v,current)?brass:mist,18,358,216,383,L"Ins   Spawn 30 m ahead",DT_SINGLELINE);
    label(p,dc,p->body,v->can_remove&&!v->pending?paper:mist,221,358,390,383,L"Del   Remove last",DT_SINGLELINE);
    label(p,dc,p->small,v->god_active?brass:mist,18,394,220,417,
          v->want_god?L"Home   Godmode on":v->god_active?L"Home   Godmode on (game)":L"Home   Godmode off",DT_SINGLELINE);
    label(p,dc,p->small,v->ammo_active?brass:mist,215,394,395,417,
          v->want_ammo?L"End   Infinite ammo on":v->ammo_active?L"End   Ammo unlimited (game)":L"End   Infinite ammo off",DT_SINGLELINE);
    band(p,dc,18,430,390,431,RGB(76,112,116));
    const wchar_t *status=v->status;
    if (!v->in_world) status=L"Return to gameplay to use the controls.";
    else if (current>=0 && machine_lab_catalogue[current].custom && !v->custom_installed)
        status=L"Enable the machine variant mod to spawn this loadout.";
    else if (v->pending || v->tools_pending) status=L"Waiting for gameplay.";
    label(p,dc,p->body,paper,19,443,391,504,status,DT_WORDBREAK);
    if (m->searching) label(p,dc,p->small,mist,18,519,392,545,L"Enter   Keep filter       Esc   Clear filter",DT_SINGLELINE);
    else if (*m->query) label(p,dc,p->small,mist,18,519,392,545,L"/   Edit filter",DT_SINGLELINE);
}

static bool place(Panel *p)
{
    RECT r;
    POINT at={0};
    if (!GetClientRect(p->owner,&r) || !ClientToScreen(p->owner,&at) || !r.right || !r.bottom) return false;
    int scale=(int)GetDpiForWindow(p->owner);
    scale=max(1,min(scale?scale:96,min(r.right*96/440,r.bottom*96/594)));
    if (p->scale!=scale) {
        HFONT title=hud_font(*p->font_path?L"SST Condensed":L"Bahnschrift Condensed",MulDiv(31,scale,96),FW_SEMIBOLD);
        HFONT body=hud_font(*p->font_path?L"SST Condensed":L"Bahnschrift Condensed",MulDiv(20,scale,96),FW_NORMAL);
        HFONT small=hud_font(*p->font_path?L"SST Condensed":L"Bahnschrift Condensed",MulDiv(16,scale,96),FW_NORMAL);
        if (!title || !body || !small) {
            if (title) DeleteObject(title);
            if (body) DeleteObject(body);
            if (small) DeleteObject(small);
            return false;
        }
        if (p->title) DeleteObject(p->title);
        if (p->body) DeleteObject(p->body);
        if (p->small) DeleteObject(p->small);
        p->title=title; p->body=body; p->small=small; p->scale=scale;
        InvalidateRect(p->window,NULL,FALSE);
    }
    RECT target={at.x+px(p,16),at.y+(r.bottom-px(p,554))/2,px(p,408),px(p,554)};
    if (!EqualRect(&target,&p->bounds)) {
        if (!SetWindowPos(p->window,NULL,target.left,target.top,target.right,target.bottom,
                          SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER)) return false;
        p->bounds=target;
    }
    return true;
}

static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp)
{
    Panel *p=(Panel *)GetWindowLongPtrW(w,GWLP_USERDATA);
    if (msg==WM_NCCREATE) {
        p=((CREATESTRUCTW *)lp)->lpCreateParams;
        p->window=w; SetWindowLongPtrW(w,GWLP_USERDATA,(LONG_PTR)p);
    }
    if (!p) return DefWindowProcW(w,msg,wp,lp);
    switch(msg) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc=BeginPaint(w,&ps);
        if (p->scale) paint(p,dc);
        EndPaint(w,&ps); return 0;
    }
    case HUD_KEY:
        if (GetForegroundWindow()!=p->owner) { DestroyWindow(w); return 0; }
        refresh_view(p);
        if (!handle_key(&picker,(unsigned)wp,&p->view)) DestroyWindow(w);
        else { refresh_view(p); InvalidateRect(w,NULL,FALSE); }
        return 0;
    case WM_TIMER: case HUD_WAKE: {
        AcquireSRWLockShared(&gate);
        bool open=wanted;
        ReleaseSRWLockShared(&gate);
        if (!open || !IsWindow(p->owner) || IsIconic(p->owner) || GetForegroundWindow()!=p->owner) {
            DestroyWindow(w); return 0;
        }
        ULONGLONG now=GetTickCount64();
        if (now>=last_present_check) {
            last_present_check=now+250;
            if (!place(p)) { DestroyWindow(w); return 0; }
        }
        refresh_view(p); return 0;
    }
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}

static DWORD WINAPI panel_thread(void *owner)
{
    Panel p={.owner=(HWND)owner};
    HINSTANCE app=GetModuleHandleW(NULL);
    WNDCLASSW cls={.lpfnWndProc=proc,.hInstance=app,.lpszClassName=class_name};
    HHOOK hook=NULL;
    if (!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) goto done;
    initialize_picker(&picker);
    picker.searching=false;
    register_hud_font(p.font_path,ARRAYSIZE(p.font_path));
    HWND w=CreateWindowExW(hud_styles,class_name,L"Machine Lab",WS_POPUP,0,0,1,1,p.owner,NULL,app,&p);
    if (!w || !place(&p) || !SetLayeredWindowAttributes(w,0,247,LWA_ALPHA)) goto done;
    DWORD pid=0, tid=GetWindowThreadProcessId(p.owner,&pid);
    if (pid!=GetCurrentProcessId() || GetForegroundWindow()!=p.owner) goto done;
    hook=SetWindowsHookExW(WH_GETMESSAGE,game_message,NULL,tid);
    if (!hook) goto done;
    AcquireSRWLockExclusive(&gate);
    memset(key_down,0,sizeof key_down);
    memset(claimed_release,0,sizeof claimed_release);
    input_search=false;
    input_window=w; input_owner=p.owner;
    bool open=wanted;
    ReleaseSRWLockExclusive(&gate);
    if (!open || !SetTimer(w,1,80,NULL)) goto done;
    refresh_view(&p);
    ShowWindow(w,SW_SHOWNOACTIVATE);
    MSG msg;
    while (GetMessageW(&msg,NULL,0,0)>0) DispatchMessageW(&msg);
done:
    AcquireSRWLockExclusive(&gate);
    input_owner=NULL; input_window=NULL;
    ReleaseSRWLockExclusive(&gate);
    if (hook) UnhookWindowsHookEx(hook);
    if (p.window && IsWindow(p.window)) DestroyWindow(p.window);
    if (p.title) DeleteObject(p.title);
    if (p.body) DeleteObject(p.body);
    if (p.small) DeleteObject(p.small);
    if (*p.font_path) RemoveFontResourceExW(p.font_path,FR_PRIVATE,NULL);
    AcquireSRWLockExclusive(&gate);
    running=wanted=false;
    ReleaseSRWLockExclusive(&gate);
    return 0;
}

void lab_toggle(HWND owner)
{
    AcquireSRWLockExclusive(&gate);
    if (running) {
        wanted=!wanted;
        if (input_window) PostMessageW(input_window,HUD_WAKE,0,0);
    } else {
        running=wanted=true;
        HANDLE thread=CreateThread(NULL,0,panel_thread,owner,0,NULL);
        if (thread) CloseHandle(thread); else running=wanted=false;
    }
    ReleaseSRWLockExclusive(&gate);
}
