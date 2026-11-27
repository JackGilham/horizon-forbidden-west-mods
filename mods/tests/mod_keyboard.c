/* Real Win32 message queue and input filter, with a disposable message-only
   window substituted for the foreground game. No desktop focus is required. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
static HWND foreground;
static HWND fixture_foreground(void) { return foreground; }
static ULONGLONG clock_ms = 1000;
static ULONGLONG fixture_clock(void) { return clock_ms; }
static SHORT modifiers[256];
static SHORT fixture_state(int key) { return modifiers[key]; }
#define GetForegroundWindow fixture_foreground
#define GetTickCount64 fixture_clock
#define GetKeyState fixture_state
#define GetAsyncKeyState fixture_state
#include "../ModSettings/Keyboard.c"
#undef GetForegroundWindow

static void pump(void)
{
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}
static void send(HWND hwnd, UINT msg, WPARAM code)
{
    LPARAM flags = 1;
    if (msg == WM_KEYDOWN || msg == WM_KEYUP)
        flags |= ((LPARAM)MapVirtualKeyW((UINT)code, MAPVK_VK_TO_VSC) << 16);
    if (msg == WM_KEYUP) flags |= (LPARAM)0xc0000000u;
    assert(PostMessageW(hwnd, msg, code, flags));
    pump();
}
static void expect(unsigned value)
{
    unsigned key = 0;
    if (!mk_next(&key) || key != value) fprintf(stderr, "Expected %x, received %x\n", value, key);
    assert(key == value);
}
int main(void)
{
    HWND window = CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,NULL,NULL,NULL);
    HWND other = CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,NULL,NULL,NULL);
    assert(window && other);
    SetFocus(window);
    assert(!mk_begin(window));
    foreground = window;
    assert(mk_begin(window));
    send(window, WM_KEYUP, '1'); send(window, WM_KEYDOWN, '1');
    expect('1');
    unsigned residual;
    assert(!mk_next(&residual));
    send(window, WM_CHAR, '1'); send(window, WM_CHAR, 0xd83e); send(window, WM_CHAR, 0xdd8a);
    expect('1'); expect(0x1f98a);
    send(other, WM_CHAR, 'X');
    foreground = other;
    send(window, WM_CHAR, 'Y');
    foreground = window;
    unsigned key;
    assert(!mk_next(&key));
    send(window, WM_KEYUP, VK_RETURN); send(window, WM_KEYDOWN, VK_RETURN);
    expect(MK_ENTER); assert(mk_duplicate(MK_ENTER));
    send(window, WM_KEYDOWN, VK_RETURN); assert(!mk_next(&key));
    send(window, WM_KEYUP, VK_ESCAPE); send(window, WM_KEYDOWN, VK_ESCAPE);
    expect(MK_CANCEL);
    modifiers[VK_CONTROL] = (SHORT)0x8000;
    send(window, WM_KEYDOWN, 'A'); expect(MK_SELECT_ALL);
    send(window, WM_KEYDOWN, 'V'); expect(MK_PASTE);
    modifiers[VK_MENU] = (SHORT)0x8000; /* AltGr must not become Ctrl+A. */
    send(window, WM_KEYDOWN, 'A');
    while (mk_next(&key)) assert(key != MK_SELECT_ALL);
    modifiers[VK_MENU] = 0;
    modifiers[VK_CONTROL] = 0;
    assert(PostMessageW(window, WM_CHAR, '2', 3));
    pump(); expect('2'); expect('2'); expect('2');
    assert(PostMessageW(window, WM_CHAR, '!', 514));
    pump(); expect(MK_INPUT_LOST); assert(!mk_next(&key));
    clock_ms += 251;
    send(window, WM_CHAR, 'X'); assert(!mk_next(&key));
    mk_tick(); send(window, WM_CHAR, 'Y'); expect('Y');
    mk_end(); send(window, WM_CHAR, 'Z'); assert(!mk_next(&key));
    DestroyWindow(window); DestroyWindow(other);
    puts("Windows message delivery, Unicode, accept, foreground scope and teardown passed.");
}
