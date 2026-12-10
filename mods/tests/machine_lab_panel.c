/* Real Win32 controls in a hidden window. Exercises search, row identity and
   the action gates without a running game or a native spawn request. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../MachineLab/Panel.c"

static LabView state;
static bool sent, ignore_chord;
static const char *sent_name;

void lab_view(LabView *v) { *v = state; }
void lab_set_tool(bool godmode, bool enabled)
{
    if (godmode) state.want_god = enabled;
    else state.want_ammo = enabled;
}
bool lab_action(LabAction kind, unsigned epoch, const BYTE *setup, const BYTE *root, const char *name)
{
    assert(kind == LAB_SPAWN && epoch == state.epoch && setup && root);
    sent_name = name;
    sent = true;
    return true;
}
void lab_wait_for_key_release(void) { ignore_chord = true; }

int main(void)
{
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSW cls = {.hInstance=instance,.lpfnWndProc=window_proc,.lpszClassName=class_name};
    assert(RegisterClassW(&cls));
    Panel p = {.dpi=96,.bg_brush=CreateSolidBrush(background),.field_brush=CreateSolidBrush(field)};
    HWND w = CreateWindowExW(WS_EX_TOOLWINDOW,class_name,L"",WS_POPUP,0,0,388,511,NULL,NULL,instance,&p);
    assert(w && build_controls(&p));
    assert(SendMessageW(p.variants,LB_GETCOUNT,0,0) == 6);
    assert(!IsWindowEnabled(p.spawn) && !IsWindowEnabled(p.remove));
    state=(LabView){.in_world=true,.can_spawn=true,.god_available=true,.ammo_available=true,.epoch=9};
    update(&p);
    assert(!IsWindowEnabled(p.spawn));
    state.custom_installed=true;
    update(&p);
    assert(IsWindowEnabled(p.spawn));
    SendMessageW(p.god,BM_CLICK,0,0);
    SendMessageW(p.ammo,BM_CLICK,0,0);
    assert(state.want_god && state.want_ammo && !sent);
    SendMessageW(p.family,CB_SETCURSEL,1,0);
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(FAMILY,CBN_SELCHANGE),(LPARAM)p.family);
    assert(SendMessageW(p.variants,LB_GETCOUNT,0,0) == MACHINE_LAB_COUNT);
    SetWindowTextW(p.filter,L"[does not exist]");
    assert(selected(&p) < 0 && !IsWindowEnabled(p.spawn));
    SendMessageW(p.family,CB_SETCURSEL,0,0);
    SetWindowTextW(p.filter,L"lAnCeHoRn");
    assert(SendMessageW(p.variants,LB_GETCOUNT,0,0) == 1);
    int index = selected(&p);
    assert(index >= 0 && !strcmp(machine_lab_catalogue[index].name,"Fire Lancehorn"));
    state.pending=true; update(&p);
    action(&p,LAB_SPAWN);
    assert(!sent && !IsWindowEnabled(p.spawn));
    state.pending=false; update(&p);
    action(&p,LAB_SPAWN);
    assert(sent && !strcmp(sent_name,"Fire Lancehorn") && ignore_chord && !IsWindow(w));
    DeleteObject(p.title_font); DeleteObject(p.body_font);
    if (*p.font_path) RemoveFontResourceExW(p.font_path,FR_PRIVATE,NULL);
    DeleteObject(p.bg_brush); DeleteObject(p.field_brush);
    UnregisterClassW(class_name,instance);
    puts("Machine Lab panel: all six custom rows, full catalogue, search, toggles and spawn gates passed.");
    return 0;
}
