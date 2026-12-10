/* Real hidden owner, HUD and thread-local keyboard hook. The foreground gate
   and raw keyboard packets are supplied by the fixture to leave the user's
   actual foreground window, mouse and keyboard untouched. */
#include <assert.h>
#include <stdio.h>
#include <windows.h>
#include <string.h>
static HWND front;
static RAWINPUT packet;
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
#define GetRawInputData fixture_read
#define DefWindowProcW fixture_default
#include "../MachineLab/Panel.c"

static LabView state;
static int spawned, removed;
static const char *last_name;
void lab_view(LabView *view) { *view=state; }
void lab_set_tool(bool god,bool enabled)
{
    if (god) state.want_god=enabled; else state.want_ammo=enabled;
}
bool lab_action(LabAction action,unsigned epoch,const BYTE *setup,const BYTE *root,const char *name)
{
    assert(state.in_world && epoch==state.epoch && !state.pending);
    if (action==LAB_SPAWN) { assert(setup && root && name); ++spawned; last_name=name; }
    else { assert(!setup && !root && !name); ++removed; }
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
    assert(picker.count==6 && picker.family_count==50);
    front=input_owner=owner; input_window=w; wanted=true;
    HHOOK hook=SetWindowsHookExW(WH_GETMESSAGE,game_message,NULL,GetCurrentThreadId());
    assert(hook);
    state=(LabView){.in_world=true,.can_spawn=true,.can_remove=true,.god_available=true,.ammo_available=true,.epoch=2};
    key(owner,VK_INSERT);
    assert(!spawned);
    key(owner,VK_HOME); key(owner,VK_END);
    assert(state.want_god && state.want_ammo);
    key(owner,VK_RIGHT);
    assert(picker.family==1 && picker.count==MACHINE_LAB_COUNT);
    key(owner,VK_NEXT); assert(picker.row==PAGE);
    key(owner,VK_PRIOR); assert(picker.row==0);
    key(owner,VK_LEFT);
    key(owner,VK_OEM_2);
    key(owner,'L'); key(owner,'A'); key(owner,'N'); key(owner,'C'); key(owner,'E');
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
    packet.data.keyboard.Flags=RI_KEY_BREAK;
    post_key(owner,WM_INPUT,RIM_INPUT,(LPARAM)&packet,true);
    post_key(owner,WM_KEYUP,VK_INSERT,0,true);
    assert(spawned==1 && !strcmp(last_name,"Fire Lancehorn") && IsWindow(w));
    state.pending=true; key(owner,VK_INSERT); key(owner,VK_DELETE);
    assert(spawned==1 && !removed);
    state.pending=false; key(owner,VK_DELETE); assert(removed==1);
    post_key(owner,WM_KEYDOWN,'W',0,false); post_key(owner,WM_KEYUP,'W',0,false);
    packet.header.dwType=RIM_TYPEMOUSE;
    post_key(owner,WM_INPUT,RIM_INPUT,(LPARAM)&packet,false);
    key(owner,VK_OEM_2); key(owner,VK_ESCAPE);
    assert(!*picker.query && !picker.searching && picker.count==6 && IsWindow(w));
    HDC dc=GetDC(w);
    assert(dc); paint(&p,dc); ReleaseDC(w,dc);
    front=NULL;
    post_key(owner,WM_KEYDOWN,VK_INSERT,0,false);
    assert(spawned==1);
    SendMessageW(w,WM_TIMER,1,0);
    assert(!IsWindow(w));
    assert(UnhookWindowsHookEx(hook));
    DestroyWindow(owner);
    DeleteObject(p.title); DeleteObject(p.body); DeleteObject(p.small);
    UnregisterClassW(class_name,app);
    puts("Machine Lab HUD passed family/search, spawn/remove, both toggles, raw and legacy key edges, mouse pass-through and focus loss.");
    return 0;
}
