#define WIN32_LEAN_AND_MEAN
#include "Panel.h"
#include "Catalogue.h"
#include "MaterialCatalogue.h"
#include "../HudFont.h"
#include <string.h>
#include <wchar.h>

enum { PAGE = 7, QUERY_SIZE = 48, HUD_INTERVAL = 80, REPEAT_DELAY = 320, HUD_KEY = WM_APP + 42, HUD_WAKE };
static const wchar_t class_name[] = L"HFWMachineLabHud";
static const COLORREF paper = RGB(222,226,213), mist = RGB(165,192,185);
static const COLORREF brass = RGB(238,199,117), sea = RGB(18,37,44);
static const DWORD hud_styles = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT;

typedef struct {
    const char *families[MACHINE_LAB_COUNT + 3];
    int matches[max(MACHINE_LAB_COUNT,LAB_MATERIAL_COUNT)], family_count, family, count, row, quantity;
    bool searching, materials;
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

/* Keep each list's group and selection, but only filter the visible list. */
static Picker picker, material_picker={.materials=true};
static Picker *active_picker=&picker;
static SRWLOCK gate = SRWLOCK_INIT;
static bool running, wanted;
static HWND input_window, input_owner;
static bool input_search, input_materials, input_workshop, key_down[256], claimed_release[256];
static bool game_letters['Z'-'A'+1];
static unsigned repeat_key;
static ULONGLONG repeat_at;
static ULONGLONG last_present_check;

static void widen(const char *src, wchar_t *dst, int capacity)
{
    if (!MultiByteToWideChar(CP_UTF8,0,src,-1,dst,capacity)) dst[0]=0;
}

static int selected(const Picker *model) { return model->count ? model->matches[model->row] : -1; }

static const char *item_name(const Picker *model,int index)
{
    return model->materials ? lab_materials[index].name : machine_lab_catalogue[index].name;
}

static void filter(Picker *model, int preserve)
{
    model->count = model->row = 0;
    int count=model->materials ? LAB_MATERIAL_COUNT : MACHINE_LAB_COUNT;
    for (int i=0; i<count; ++i) {
        if (model->materials) {
            if (model->family && model->family!=(int)lab_materials[i].group) continue;
        } else {
            const MachineLabEntry *e=&machine_lab_catalogue[i];
            if (model->family==model->family_count-1) {
                if (!rideable(&lab_frames[i])) continue;
            } else if ((!model->family && !e->custom) ||
                       (model->family>=2 && strcmp(e->family,model->families[model->family]))) continue;
        }
        if (*model->query) {
            wchar_t name[180];
            widen(item_name(model,i),name,ARRAYSIZE(name));
            if (FindStringOrdinal(FIND_FROMSTART,name,-1,model->query,-1,TRUE)<0) continue;
        }
        if (i==preserve) model->row=model->count;
        model->matches[model->count++]=i;
    }
}

static void clear_filter(Picker *model)
{
    model->searching=false;
    model->quantity=0;
    if (*model->query) {
        int index=selected(model);
        model->query[0]=0;
        filter(model,index);
    }
}

static void initialize_picker(Picker *model)
{
    if (model->family_count) return;
    if (model->materials) {
        model->families[MAT_ALL]="All materials";
        model->families[MAT_MACHINE]="Machine parts";
        model->families[MAT_WILDLIFE]="Wildlife";
        model->families[MAT_OTHER]="Other resources";
        model->family_count=MAT_OTHER+1;
        filter(model,-1);
        return;
    }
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
    model->families[model->family_count++]="Rideable bases";
    filter(model,-1);
}

static bool can_spawn(const LabView *v, int index)
{
    return index>=0 && v->in_world && v->can_spawn && !v->pending &&
           (!machine_lab_catalogue[index].custom || v->custom_installed);
}

static bool can_add(const LabView *v, int index)
{
    return index>=0 && v->in_world && v->can_material && !v->pending;
}

static int digit(unsigned key)
{
    if (key>='0' && key<='9') return (int)key-'0';
    if (key>=VK_NUMPAD0 && key<=VK_NUMPAD9) return (int)key-VK_NUMPAD0;
    return -1;
}

static bool letter(unsigned key) { return key>='A' && key<='Z'; }

#include "Loadouts.h"
#include "Workshop.h"

static bool navigation(unsigned key)
{
    return (key>=VK_LEFT && key<=VK_DOWN) || key==VK_PRIOR || key==VK_NEXT;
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

/* Called with gate held before publishing the HUD to the game thread. Let
   gameplay keep keys already held at open, including their repeats and ups. */
static void begin_input(HWND owner, HWND window)
{
    memset(key_down,0,sizeof key_down);
    memset(claimed_release,0,sizeof claimed_release);
    for (int key='A';key<='Z';++key)
        game_letters[key-'A']=(GetAsyncKeyState(key)&0x8000)!=0;
    input_search=false;
    input_workshop=false;
    input_materials=active_picker->materials;
    repeat_key=0;
    input_window=window;
    input_owner=owner;
}

/* The gameplay window's own message pump delivers just the HUD keys. Keyboard
   Raw Input and legacy messages can both describe one physical key press. */
static bool route_key(unsigned key, bool down, bool modified, bool *edge)
{
    *edge=false;
    if (key>=ARRAYSIZE(key_down)) return false;
    if (key_down[key]) {
        if (!down) {
            key_down[key]=false;
            if (repeat_key==key) repeat_key=0;
        }
        return true;
    }
    if (letter(key) && (game_letters[key-'A'] || (down && modified))) {
        game_letters[key-'A']=down;
        claimed_release[key]=false;
        return false;
    }
    if (!down) return claimed_release[key];
    claimed_release[key]=false;
    if (modified) return false;
    bool edit = key==VK_BACK || key==VK_SPACE || key==VK_OEM_MINUS || key==VK_RETURN || (key>='0' && key<='9');
    bool hud = key==VK_F6 || key==VK_TAB || key==VK_ESCAPE || key==VK_OEM_2 || navigation(key) ||
               key==VK_INSERT || key==VK_DELETE || key==VK_HOME || key==VK_END || letter(key) || (input_search && edit) ||
               (input_materials && !input_search && (digit(key)>=0 || key==VK_BACK)) ||
               (!input_materials && (key==VK_F2 || key==VK_F3 || key==VK_F7)) ||
               (input_workshop && (key==VK_F1 || key==VK_F4 || key==VK_F5 || edit || digit(key)>=0));
    if (!hud) return false;
    key_down[key]=true;
    claimed_release[key]=true;
    if (navigation(key)) {
        repeat_key=key;
        repeat_at=GetTickCount64()+REPEAT_DELAY;
    }
    if (key==VK_TAB) {
        repeat_key=0;
        input_workshop=false;
        input_search=false;
        input_materials=!input_materials;
    } else if (key==VK_F2 || key==VK_F3) {
        repeat_key=0;
        input_search=false;
        input_workshop=true;
    } else if (key==VK_F7 && !input_workshop) { repeat_key=0; input_search=false; }
    else if (key==VK_OEM_2 || letter(key)) input_search=true;
    else if (key==VK_ESCAPE || key==VK_RETURN) input_search=false;
    *edge=key!=VK_F6;
    return true;
}

/* One clock for both input paths. Never replay missed ticks after a stall. */
static unsigned held_navigation(ULONGLONG now)
{
    unsigned key=0;
    AcquireSRWLockExclusive(&gate);
    if (repeat_key && now>=repeat_at) {
        if (GetAsyncKeyState((int)repeat_key)&0x8000) {
            key=repeat_key;
            repeat_at=now+HUD_INTERVAL;
        } else {
            key_down[repeat_key]=false;
            repeat_key=0;
        }
    }
    ReleaseSRWLockExclusive(&gate);
    return key;
}

static LRESULT CALLBACK game_message(int code, WPARAM removed, LPARAM data)
{
    if (code!=HC_ACTION || removed!=PM_REMOVE) return CallNextHookEx(NULL,code,removed,data);
    MSG *msg=(MSG *)data;
    bool raw=msg->message==WM_INPUT;
    bool system_up=msg->message==WM_SYSKEYUP;
    if (!raw && msg->message!=WM_KEYDOWN && msg->message!=WM_KEYUP && !system_up)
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
    if (key==VK_TAB && (GetKeyState(VK_SHIFT)&0x8000)) modified=true;
    bool edge=false, consume=false;
    AcquireSRWLockExclusive(&gate);
    if (input_window==window && input_owner==owner) {
        /* Alt pressed after a normal key-down can turn its release into a
           system message. Leave unrelated system shortcuts with the game. */
        if (!system_up || (key<ARRAYSIZE(key_down) && key_down[key]) ||
            (letter(key) && game_letters[key-'A']))
            consume=route_key(key,down,modified,&edge);
        if (edge && (key==VK_INSERT || key==VK_DELETE)) {
            /* A delayed key message must never grant items in a later save. */
            LabView at_press;
            lab_view(&at_press);
            bool allowed=key==VK_DELETE ? !input_materials && at_press.can_remove :
                         input_materials ? at_press.can_material : at_press.can_spawn;
            if (at_press.in_world && !at_press.pending && allowed)
                PostMessageW(window,HUD_KEY,key,at_press.epoch);
        } else if (edge) PostMessageW(window,HUD_KEY,key,0);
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
    if (key==VK_TAB) {
        bench_page(BENCH_CLOSED);
        clear_filter(model);
        active_picker=model->materials ? &picker : &material_picker;
        initialize_picker(active_picker);
    } else if (!model->materials && (bench.mode || key==VK_F2 || key==VK_F3)) {
        int page=bench.mode;
        bench_key(key,v);
        if (page!=bench.mode || key==VK_F2 || key==VK_F3) {
            AcquireSRWLockExclusive(&gate);
            if (!input_materials) {
                input_workshop=bench.mode!=BENCH_CLOSED;
                input_search=!input_workshop && model->searching;
                repeat_key=0;
            }
            ReleaseSRWLockExclusive(&gate);
        }
    } else if (key==VK_F7 && !model->materials) {
        clear_filter(model);
        model->family=model->family==model->family_count-1 ? 1 : model->family_count-1;
        filter(model,index);
    } else if (key==VK_ESCAPE) {
        if (!model->searching) return false;
        clear_filter(model);
    } else if (key==VK_OEM_2) {
        model->quantity=0;
        model->searching=true;
    } else if (key==VK_RETURN && model->searching) {
        model->searching=false;
    } else if (model->searching && key==VK_BACK) {
        if (length) model->query[length-1]=0;
        filter(model,index);
    } else if (letter(key) || (model->searching && (key==VK_SPACE || key==VK_OEM_MINUS ||
               (key>='0' && key<='9')))) {
        model->quantity=0;
        model->searching=true;
        if (length+1<ARRAYSIZE(model->query)) {
            model->query[length]=key==VK_OEM_MINUS ? L'-' : (wchar_t)key;
            model->query[length+1]=0;
            filter(model,index);
        }
    } else if (model->materials && !model->searching && digit(key)>=0) {
        int amount=model->quantity*10+digit(key);
        if (amount<=LAB_QUANTITY_LIMIT) model->quantity=amount;
    } else if (model->materials && key==VK_BACK) {
        model->quantity/=10;
    } else if (key==VK_LEFT || key==VK_RIGHT) {
        model->quantity=0;
        model->family=(model->family+model->family_count+(key==VK_LEFT?-1:1))%model->family_count;
        filter(model,-1);
    } else if (key==VK_UP || key==VK_DOWN || key==VK_PRIOR || key==VK_NEXT) {
        int delta=key==VK_UP ? -1 : key==VK_DOWN ? 1 : key==VK_PRIOR ? -PAGE : PAGE;
        model->row=max(0,min(model->count-1,model->row+delta));
        if (index!=selected(model)) model->quantity=0;
    } else if (key==VK_INSERT && model->materials && can_add(v,index)) {
        if (lab_action((LabRequest){.action=LAB_MATERIAL,.epoch=v->epoch,.material=&lab_materials[index],
                                    .quantity=max(1,model->quantity)})) model->quantity=0;
    } else if (key==VK_INSERT && !model->materials && can_spawn(v,index)) {
        const MachineLabEntry *e=&machine_lab_catalogue[index];
        lab_action((LabRequest){.action=LAB_SPAWN,.epoch=v->epoch,.setup=e->setup_uuid,.root=e->root_uuid,.name=e->name});
    } else if (key==VK_DELETE && !model->materials && v->in_world && v->can_remove && !v->pending) {
        lab_action((LabRequest){.action=LAB_REMOVE,.epoch=v->epoch});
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

#include "WorkshopHud.h"

static void paint(Panel *p,HDC dc)
{
    const Picker *m=active_picker;
    const LabView *v=&p->view;
    int current=selected(m);
    wchar_t text[200], family[140];
    SetBkMode(dc,TRANSPARENT);
    band(p,dc,0,0,408,554,sea); band(p,dc,0,0,4,554,RGB(91,151,151));
    if (bench.mode) { paint_workshop(p,dc); return; }
    label(p,dc,p->title,paper,19,8,201,48,L"MACHINE LAB",DT_SINGLELINE);
    label(p,dc,p->small,brass,199,17,316,42,m->materials?L"Tab   Machines":L"Tab   Materials",DT_RIGHT|DT_SINGLELINE);
    label(p,dc,p->small,mist,320,17,390,42,L"F6  CLOSE",DT_RIGHT|DT_SINGLELINE);
    band(p,dc,18,50,390,51,RGB(76,112,116));
    widen(m->families[m->family],family,ARRAYSIZE(family));
    label(p,dc,p->body,brass,19,59,270,85,family,DT_SINGLELINE|DT_END_ELLIPSIS);
    label(p,dc,p->small,mist,270,63,390,85,m->materials?L"\x2190 \x2192  GROUP":L"\x2190 \x2192  FAMILY",DT_RIGHT);
    if (*m->query || m->searching) {
        swprintf(text,ARRAYSIZE(text),m->searching ? L"Find   %ls_" : L"Filter   %ls",m->query);
    } else wcscpy(text,m->materials?L"Type to filter materials":L"Type to filter machines");
    label(p,dc,p->small,m->searching?brass:mist,20,91,390,115,text,DT_SINGLELINE|DT_END_ELLIPSIS);
    int first=m->row/PAGE*PAGE;
    for (int line=0;line<PAGE && first+line<m->count;++line) {
        int y=122+line*27, row=first+line;
        bool active=(row==m->row);
        if (active) {band(p,dc,16,y,391,y+26,RGB(52,72,70)); band(p,dc,16,y,19,y+26,brass);}
        widen(item_name(m,m->matches[row]),text,ARRAYSIZE(text));
        label(p,dc,p->body,active?brass:paper,27,y+1,382,y+26,text,DT_SINGLELINE|DT_END_ELLIPSIS);
    }
    if (!m->count) label(p,dc,p->body,mist,25,126,384,153,
                         m->materials?L"No matching materials":L"No matching variants",DT_SINGLELINE);
    swprintf(text,ARRAYSIZE(text),L"%d / %d",m->count ? m->row+1 : 0,m->count);
    label(p,dc,p->small,mist,18,319,290,340,L"Hold arrows or PgUp / PgDn to scroll",DT_SINGLELINE);
    label(p,dc,p->small,mist,292,319,390,340,text,DT_RIGHT);
    band(p,dc,18,348,390,349,RGB(76,112,116));
    if (m->materials) {
        swprintf(text,ARRAYSIZE(text),L"Ins   Add %d to inventory",max(1,m->quantity));
        label(p,dc,p->body,can_add(v,current)?brass:mist,18,358,233,383,text,DT_SINGLELINE);
        if (!m->searching)
            label(p,dc,p->small,mist,233,361,390,383,L"0-9   Type amount",DT_SINGLELINE|DT_RIGHT);
    } else {
        label(p,dc,p->body,can_spawn(v,current)?brass:mist,18,358,216,383,L"Ins   Spawn 30 m ahead",DT_SINGLELINE);
        label(p,dc,p->body,v->can_remove&&!v->pending?paper:mist,221,358,390,383,L"Del   Remove last",DT_SINGLELINE);
    }
    label(p,dc,p->small,v->god_active?brass:mist,18,394,220,417,
          v->want_god?L"Home   Godmode on":v->god_active?L"Home   Godmode on (game)":L"Home   Godmode off",DT_SINGLELINE);
    label(p,dc,p->small,v->ammo_active?brass:mist,215,394,395,417,
          v->want_ammo?L"End   Infinite ammo on":v->ammo_active?L"End   Ammo unlimited (game)":L"End   Infinite ammo off",DT_SINGLELINE);
    band(p,dc,18,430,390,431,RGB(76,112,116));
    const wchar_t *status=v->status;
    if (!v->in_world) status=L"Return to gameplay to use the controls.";
    else if (!m->materials && current>=0 && machine_lab_catalogue[current].custom && !v->custom_installed)
        status=L"Enable the machine variant mod to spawn this loadout.";
    else if (v->pending || v->tools_pending) status=L"Waiting for gameplay.";
    else if (m->materials && v->can_spawn && !v->can_material)
        status=L"Inventory controls unavailable on this build.";
    label(p,dc,p->body,paper,19,443,391,504,status,DT_WORDBREAK);
    if (m->searching) label(p,dc,p->small,mist,18,519,392,545,
        m->materials ? L"Enter   Keep filter and set amount       Esc   Clear" : L"Enter   Keep filter     Esc   Clear     F2   Edit parts",DT_SINGLELINE);
    else if (m->materials) label(p,dc,p->small,mist,18,519,392,545,
        m->quantity?L"Backspace   Erase digit       Max 9999":L"Excess goes to the stash if space allows.",DT_SINGLELINE);
    else label(p,dc,p->small,mist,18,519,392,545,current>=0 && lab_frames[current].count ?
               L"F2   Edit parts     F3   Saved builds     F7   Mounts" : L"No editable parts          F3   Saved builds",DT_SINGLELINE);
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
        if ((wp==VK_INSERT || wp==VK_DELETE) && (unsigned)lp!=p->view.epoch) return 0;
        if (!handle_key(active_picker,(unsigned)wp,&p->view)) DestroyWindow(w);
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
        refresh_view(p);
        unsigned key=held_navigation(now);
        if (key) {
            int row=active_picker->row, family=active_picker->family, slot=bench.row, section=bench.section;
            handle_key(active_picker,key,&p->view);
            if (row!=active_picker->row || family!=active_picker->family || slot!=bench.row || section!=bench.section)
                InvalidateRect(w,NULL,FALSE);
        }
        return 0;
    }
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_DESTROY:
        AcquireSRWLockExclusive(&gate);
        input_owner=NULL; input_window=NULL;
        input_search=false;
        repeat_key=0;
        ReleaseSRWLockExclusive(&gate);
        bench_page(BENCH_CLOSED);
        clear_filter(active_picker);
        PostQuitMessage(0); return 0;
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
    initialize_picker(active_picker);
    load_library();
    register_hud_font(p.font_path,ARRAYSIZE(p.font_path));
    HWND w=CreateWindowExW(hud_styles,class_name,L"Machine Lab",WS_POPUP,0,0,1,1,p.owner,NULL,app,&p);
    if (!w || !place(&p) || !SetLayeredWindowAttributes(w,0,247,LWA_ALPHA)) goto done;
    DWORD pid=0, tid=GetWindowThreadProcessId(p.owner,&pid);
    if (pid!=GetCurrentProcessId() || GetForegroundWindow()!=p.owner) goto done;
    hook=SetWindowsHookExW(WH_GETMESSAGE,game_message,NULL,tid);
    if (!hook) goto done;
    AcquireSRWLockExclusive(&gate);
    begin_input(p.owner,w);
    bool open=wanted;
    ReleaseSRWLockExclusive(&gate);
    if (!open || !SetTimer(w,1,HUD_INTERVAL,NULL)) goto done;
    refresh_view(&p);
    ShowWindow(w,SW_SHOWNOACTIVATE);
    MSG msg;
    while (GetMessageW(&msg,NULL,0,0)>0) DispatchMessageW(&msg);
done:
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
