/* Real hidden owner, HUD and thread-local keyboard hook. The foreground gate
   and raw keyboard packets are supplied by the fixture to leave the user's
   actual foreground window, mouse and keyboard untouched. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <windows.h>
#include <string.h>
static HWND front;
static RAWINPUT packet;
static ULONGLONG clock_ms=1000;
static unsigned held_key;
static bool shift_down, ctrl_down;
static SHORT fixture_state(int key)
{
    return (key==VK_SHIFT && shift_down) || (key==VK_CONTROL && ctrl_down) ? (SHORT)0x8000 : 0;
}
static ULONGLONG fixture_time(void) { return clock_ms; }
static SHORT fixture_async(int key) { return (unsigned)key==held_key ? (SHORT)0x8000 : 0; }
static HWND fixture_front(void) { return front; }
static UINT WINAPI fixture_read(HRAWINPUT handle,UINT which,void *out,UINT *size,UINT header)
{
    assert(handle==(HRAWINPUT)&packet && header==sizeof(RAWINPUTHEADER));
    UINT needed=which==RID_HEADER ? sizeof(RAWINPUTHEADER) : sizeof(RAWINPUT);
    assert(*size>=needed);
    memcpy(out,&packet,needed); *size=needed;
    return needed;
}
static LRESULT WINAPI fixture_default(HWND w,UINT msg,WPARAM wp,LPARAM lp)
{
    return msg==WM_INPUT ? 0 : DefWindowProcW(w,msg,wp,lp);
}
#define GetForegroundWindow fixture_front
#define GetTickCount64 fixture_time
#define GetAsyncKeyState fixture_async
#define GetKeyState fixture_state
#define GetRawInputData fixture_read
#define DefWindowProcW fixture_default
#include "../MachineLab/Panel.c"
#include "../MachineLab/PartCatalogue.h"

static LabView state;
static int spawned, removed, materials_added, last_quantity;
static const char *last_name;
static LabBuild last_build;
void lab_view(LabView *view) { *view=state; }
void lab_set_tool(bool god,bool enabled)
{
    if (god) state.want_god=enabled; else state.want_ammo=enabled;
}
bool lab_action(LabRequest command)
{
    assert(state.in_world && command.epoch==state.epoch && !state.pending);
    if (command.action==LAB_SPAWN) {
        assert(command.setup && command.root && command.name);
        ++spawned; last_name=command.name; last_build=command.build;
    } else if (command.action==LAB_MATERIAL) {
        assert(command.material && command.quantity>0 && state.can_material);
        ++materials_added; last_name=command.material->name; last_quantity=command.quantity;
    } else {
        assert(command.action==LAB_REMOVE && !command.setup && !command.root && !command.name);
        ++removed;
    }
    return true;
}

static void post_key(HWND owner,UINT message,WPARAM wp,LPARAM lp,bool consumed)
{
    assert(PostMessageW(owner,message,wp,lp));
    MSG m;
    assert(PeekMessageW(&m,owner,message,message,PM_REMOVE));
    assert(m.message==(consumed?WM_NULL:message));
    while (PeekMessageW(&m,input_window,HUD_KEY,HUD_KEY,PM_REMOVE)) DispatchMessageW(&m);
}

static void key(HWND owner,unsigned code)
{
    post_key(owner,WM_KEYDOWN,code,0,true);
    post_key(owner,WM_KEYUP,code,0,true);
}

static void advance(HWND w,unsigned ms)
{
    clock_ms+=ms;
    SendMessageW(w,WM_TIMER,1,0);
}

static void check_hold(HWND owner,HWND w,unsigned code,int *position,int delta)
{
    int start=*position;
    held_key=code;
    packet.header.dwType=RIM_TYPEKEYBOARD;
    packet.data.keyboard.VKey=(USHORT)code;
    packet.data.keyboard.Flags=0;
    post_key(owner,WM_INPUT,RIM_INPUT,(LPARAM)&packet,true);
    post_key(owner,WM_KEYDOWN,code,0,true);
    post_key(owner,WM_KEYDOWN,code,1L<<30,true);
    advance(w,REPEAT_DELAY-1);
    assert(*position==start+delta);
    advance(w,1);
    assert(*position==start+2*delta);
    advance(w,10*HUD_INTERVAL);
    assert(*position==start+3*delta);
    packet.data.keyboard.Flags=RI_KEY_BREAK;
    post_key(owner,WM_INPUT,RIM_INPUT,(LPARAM)&packet,true);
    post_key(owner,WM_KEYUP,code,0,true);
    held_key=0;
    advance(w,HUD_INTERVAL);
    assert(*position==start+3*delta);
    packet.data.keyboard.Flags=0;
}

#include "machine_lab_workshop.h"

int main(void)
{
    HINSTANCE app=GetModuleHandleW(NULL);
    WNDCLASSW cls={.hInstance=app,.lpfnWndProc=proc,.lpszClassName=class_name};
    assert(RegisterClassW(&cls));
    HWND owner=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,1080,810,NULL,NULL,app,NULL);
    Panel p={.owner=owner};
    HWND w=CreateWindowExW(hud_styles,class_name,L"Machine Lab",WS_POPUP,0,0,10,10,owner,NULL,app,&p);
    assert(owner && w && GetWindow(w,GW_OWNER)==owner && !IsWindowVisible(w));
    assert(((DWORD)GetWindowLongPtrW(w,GWL_EXSTYLE)&hud_styles)==hud_styles);
    assert(SendMessageW(w,WM_NCHITTEST,0,0)==HTTRANSPARENT);
    assert(SendMessageW(w,WM_MOUSEACTIVATE,(WPARAM)owner,0)==MA_NOACTIVATE);
    assert(place(&p));
    initialize_picker(&picker);
    assert(picker.count==6 && picker.family_count==51);
    front=owner; wanted=true;
    held_key='W';
    begin_input(owner,w);
    HHOOK hook=SetWindowsHookExW(WH_GETMESSAGE,game_message,NULL,GetCurrentThreadId());
    assert(hook);
    state=(LabView){.in_world=true,.can_spawn=true,.can_remove=true,.god_available=true,.ammo_available=true,.epoch=2};
    /* Gameplay owns a held movement key and a shortcut even if Ctrl comes up first. */
    post_key(owner,WM_KEYDOWN,'W',1L<<30,false);
    held_key=0;
    post_key(owner,WM_KEYUP,'W',0,false);
    ctrl_down=true;
    post_key(owner,WM_KEYDOWN,'A',0,false);
    ctrl_down=false;
    post_key(owner,WM_KEYDOWN,'A',1L<<30,false);
    post_key(owner,WM_KEYUP,'A',0,false);
    assert(!picker.searching && !input_search && !*picker.query);
    test_workshop(owner,w,&p);
    key(owner,VK_INSERT);
    assert(!spawned);
    key(owner,VK_HOME); key(owner,VK_END);
    assert(state.want_god && state.want_ammo);
    key(owner,VK_RIGHT);
    assert(picker.family==1 && picker.count==MACHINE_LAB_COUNT);
    check_hold(owner,w,VK_DOWN,&picker.row,1);
    check_hold(owner,w,VK_UP,&picker.row,-1);
    check_hold(owner,w,VK_NEXT,&picker.row,PAGE);
    check_hold(owner,w,VK_PRIOR,&picker.row,-PAGE);
    check_hold(owner,w,VK_RIGHT,&picker.family,1);
    check_hold(owner,w,VK_LEFT,&picker.family,-1);
    /* If a release is lost, the timer must not keep scrolling. */
    post_key(owner,WM_KEYDOWN,VK_DOWN,0,true);
    advance(w,REPEAT_DELAY);
    assert(!repeat_key && picker.row==1);
    post_key(owner,WM_KEYUP,VK_DOWN,0,true);
    key(owner,VK_UP);
    key(owner,VK_NEXT); assert(picker.row==PAGE);
    key(owner,VK_PRIOR); assert(picker.row==0);
    key(owner,VK_LEFT);
    /* The first typed letter may also arrive via both keyboard paths. */
    packet.data.keyboard.VKey='L';
    post_key(owner,WM_INPUT,RIM_INPUT,(LPARAM)&packet,true);
    post_key(owner,WM_KEYDOWN,'L',0,true);
    post_key(owner,WM_KEYDOWN,'L',1L<<30,true);
    advance(w,REPEAT_DELAY+HUD_INTERVAL);
    packet.data.keyboard.Flags=RI_KEY_BREAK;
    post_key(owner,WM_INPUT,RIM_INPUT,(LPARAM)&packet,true);
    post_key(owner,WM_KEYUP,'L',0,true);
    packet.data.keyboard.Flags=0;
    assert(input_search && picker.searching && !wcscmp(picker.query,L"L"));
    key(owner,'A'); key(owner,'N'); key(owner,'C'); key(owner,'E');
    assert(picker.searching && picker.count==1);
    key(owner,'X'); assert(!picker.count);
    key(owner,VK_BACK); key(owner,VK_RETURN);
    assert(!picker.searching && picker.count==1);
    state.custom_installed=true;
    /* One press may arrive via Raw Input and a regular keyboard message, and
       regular messages can repeat. Send both releases as well. */
    packet.header.dwType=RIM_TYPEKEYBOARD;
    packet.data.keyboard.VKey=VK_INSERT;
    post_key(owner,WM_INPUT,RIM_INPUT,(LPARAM)&packet,true);
    post_key(owner,WM_KEYDOWN,VK_INSERT,0,true);
    post_key(owner,WM_KEYDOWN,VK_INSERT,1L<<30,true);
    advance(w,REPEAT_DELAY+HUD_INTERVAL);
    packet.data.keyboard.Flags=RI_KEY_BREAK;
    post_key(owner,WM_INPUT,RIM_INPUT,(LPARAM)&packet,true);
    post_key(owner,WM_KEYUP,VK_INSERT,0,true);
    assert(spawned==1 && !strcmp(last_name,"Fire Lancehorn") && IsWindow(w));
    state.pending=true; key(owner,VK_INSERT); key(owner,VK_DELETE);
    assert(spawned==1 && !removed);
    state.pending=false; key(owner,VK_DELETE); assert(removed==1);
    shift_down=true;
    post_key(owner,WM_KEYDOWN,VK_TAB,0,false);
    post_key(owner,WM_KEYUP,VK_TAB,0,false);
    assert(active_picker==&picker);
    shift_down=false;
    int machine=selected(&picker);
    key(owner,VK_TAB);
    assert(!picker.searching && !*picker.query && picker.count==6 && selected(&picker)==machine);
    assert(active_picker==&material_picker && active_picker->count==245 && !active_picker->searching);
    check_hold(owner,w,VK_DOWN,&material_picker.row,1);
    check_hold(owner,w,VK_UP,&material_picker.row,-1);
    check_hold(owner,w,VK_NEXT,&material_picker.row,PAGE);
    check_hold(owner,w,VK_PRIOR,&material_picker.row,-PAGE);
    key(owner,VK_DELETE); assert(removed==1);
    key(owner,VK_RIGHT); assert(active_picker->count==157);
    key(owner,VK_RIGHT); assert(active_picker->count==60);
    key(owner,VK_RIGHT); assert(active_picker->count==28);
    key(owner,VK_RIGHT); assert(active_picker->count==LAB_MATERIAL_COUNT);
    key(owner,'8');
    assert(material_picker.quantity==8 && !input_search);
    for (const char *s="BILEGUT SAC";*s;++s) key(owner,(unsigned)*s);
    assert(input_search && active_picker->searching && !active_picker->quantity);
    assert(active_picker->count==1 && !strcmp(item_name(active_picker,selected(active_picker)),"Bilegut Sac Webbing"));
    key(owner,VK_INSERT); assert(!materials_added);
    state.can_material=true;
    state.custom_installed=false;
    key(owner,'2'); key(owner,VK_INSERT); assert(!materials_added && !active_picker->quantity);
    key(owner,VK_BACK); key(owner,VK_RETURN);
    key(owner,'2'); key(owner,VK_NUMPAD4); key(owner,VK_BACK); key(owner,'5');
    assert(active_picker->quantity==25);
    state.pending=true; key(owner,VK_INSERT); state.pending=false;
    assert(!materials_added && active_picker->quantity==25);
    /* The owner thread saw Insert before the save changed. Delay the HUD
       message until after the transition, then verify the press is discarded. */
    MSG queued;
    assert(PostMessageW(owner,WM_KEYDOWN,VK_INSERT,0));
    assert(PeekMessageW(&queued,owner,WM_KEYDOWN,WM_KEYDOWN,PM_REMOVE) && queued.message==WM_NULL);
    ++state.epoch;
    post_key(owner,WM_KEYUP,VK_INSERT,0,true);
    assert(!materials_added && active_picker->quantity==25);
    post_key(owner,WM_KEYDOWN,VK_INSERT,0,true);
    post_key(owner,WM_KEYDOWN,VK_INSERT,1L<<30,true);
    advance(w,REPEAT_DELAY+HUD_INTERVAL);
    post_key(owner,WM_KEYUP,VK_INSERT,0,true);
    assert(materials_added==1 && last_quantity==25 && !strcmp(last_name,"Bilegut Sac Webbing"));
    key(owner,VK_INSERT); assert(materials_added==2 && last_quantity==1);
    for (int i=0;i<5;++i) key(owner,'9');
    assert(active_picker->quantity==LAB_QUANTITY_LIMIT);
    int material=selected(active_picker);
    key(owner,VK_TAB);
    assert(active_picker==&picker && !*picker.query && !input_search && selected(&picker)==machine);
    post_key(owner,WM_KEYDOWN,'9',0,false); post_key(owner,WM_KEYUP,'9',0,false);
    key(owner,'X'); assert(!picker.count);
    held_key=VK_NEXT;
    post_key(owner,WM_KEYDOWN,VK_NEXT,0,true);
    key(owner,VK_TAB);
    advance(w,REPEAT_DELAY);
    assert(!repeat_key && !input_search && !picker.searching && !*picker.query && picker.count==6);
    assert(!active_picker->searching && active_picker->count==LAB_MATERIAL_COUNT && !active_picker->quantity);
    assert(!*active_picker->query && selected(active_picker)==material);
    post_key(owner,WM_KEYUP,VK_NEXT,0,true);
    held_key=0;
    key(owner,VK_OEM_2); key(owner,VK_ESCAPE);
    key(owner,'4');
    for (int i=0;i<40;++i) key(owner,VK_NEXT);
    assert(active_picker->row==LAB_MATERIAL_COUNT-1 && !active_picker->quantity);
    check_hold(owner,w,VK_NEXT,&active_picker->row,0);
    HDC material_dc=GetDC(w);
    assert(material_dc); paint(&p,material_dc); ReleaseDC(w,material_dc);
    key(owner,VK_TAB);
    check_hold(owner,w,VK_PRIOR,&picker.row,0);
    key(owner,'W');
    assert(picker.searching && !wcscmp(picker.query,L"W"));
    packet.header.dwType=RIM_TYPEMOUSE;
    post_key(owner,WM_INPUT,RIM_INPUT,(LPARAM)&packet,false);
    key(owner,VK_ESCAPE);
    assert(!*picker.query && !picker.searching && picker.count==6 && IsWindow(w));
    HDC dc=GetDC(w);
    assert(dc); paint(&p,dc); ReleaseDC(w,dc);
    key(owner,'S'); key(owner,VK_RETURN);
    assert(!picker.searching && *picker.query && picker.count<6);
    /* The gameplay F6 callback closes through HUD_WAKE. Reopen the same list. */
    wanted=false;
    SendMessageW(w,HUD_WAKE,0,0);
    assert(!IsWindow(w) && !input_window && !*picker.query && picker.count==6);
    assert(PeekMessageW(&queued,NULL,WM_QUIT,WM_QUIT,PM_REMOVE));
    w=CreateWindowExW(hud_styles,class_name,L"Machine Lab",WS_POPUP,0,0,10,10,owner,NULL,app,&p);
    assert(w);
    wanted=true;
    initialize_picker(active_picker);
    begin_input(owner,w);
    assert(!input_search && !active_picker->searching && active_picker->count==6);
    key(owner,VK_TAB);
    /* Pressing Alt before release can change a legacy key-up to a system
       message. The next ordinary press must still count. */
    post_key(owner,WM_KEYDOWN,'Z',0,true);
    post_key(owner,WM_SYSKEYUP,'Z',0,true);
    post_key(owner,WM_SYSKEYDOWN,'Z',0,false);
    post_key(owner,WM_SYSKEYUP,'Z',0,false);
    key(owner,'Z');
    assert(!wcscmp(material_picker.query,L"ZZ") && !material_picker.count);
    front=NULL;
    post_key(owner,WM_KEYDOWN,VK_INSERT,0,false);
    assert(spawned==1);
    SendMessageW(w,WM_TIMER,1,0);
    assert(!IsWindow(w) && !input_search && !material_picker.searching && !*material_picker.query &&
           material_picker.count==LAB_MATERIAL_COUNT);
    assert(UnhookWindowsHookEx(hook));
    DestroyWindow(owner);
    DeleteObject(p.title); DeleteObject(p.body); DeleteObject(p.small);
    UnregisterClassW(class_name,app);
    puts("Machine Lab HUD passed direct typing, filter reset, held arrows and pages, quantities, shortcuts and focus loss.");
    return 0;
}
