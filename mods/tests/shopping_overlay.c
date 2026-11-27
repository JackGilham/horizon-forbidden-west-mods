/* Drive the ordinary F8 polling loop using an offscreen owner. The bitmap
   upload, show/hide calls, geometry and GDI resources all go through Win32. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef NDEBUG
#include <assert.h>

static PVOID volatile foreground;
static volatile LONG f8_down, releases, layers, has_text, shows, hides;
static HWND panel;
static HBITMAP textures[2];
static RECT bounds;

static HWND test_foreground(void)
{
    return InterlockedCompareExchangePointer(&foreground, NULL, NULL);
}

static SHORT test_key(int key)
{
    if (key != VK_F8) return 0;
    if (InterlockedCompareExchange(&f8_down, 0, 0)) return (SHORT)0x8000;
    InterlockedIncrement(&releases);
    return 0;
}

static BOOL observe_show(HWND window, int command)
{
    BOOL result = ShowWindow(window, command);
    InterlockedIncrement(command == SW_HIDE ? &hides : &shows);
    return result;
}

static BOOL observe_upload(HWND window, HDC dest, POINT *pos, SIZE *size, HDC dc,
                           POINT *src, COLORREF key, BLENDFUNCTION *blend, DWORD flags)
{
    assert(UpdateLayeredWindow(window, dest, pos, size, dc, src, key, blend, flags));
    assert(blend->SourceConstantAlpha == 255 && blend->AlphaFormat == AC_SRC_ALPHA);
    RECT area = {pos->x, pos->y, pos->x + size->cx, pos->y + size->cy};
    if (panel) assert(window == panel && EqualRect(&bounds, &area));
    else { panel = window; bounds = area; }
    HBITMAP bitmap = GetCurrentObject(dc, OBJ_BITMAP);
    DIBSECTION dib;
    assert(GetObjectW(bitmap, sizeof dib, &dib) == sizeof dib);
    const DWORD *pixels = dib.dsBm.bmBits;
    BOOL content = FALSE;
    for (size_t i = 0; i < (size_t)size->cx * size->cy; ++i) {
        assert(pixels[i] >> 24);
        if (pixels[i] != 0x01000000u) content = TRUE;
    }
    if (textures[content]) assert(textures[content] == bitmap);
    else textures[content] = bitmap;
    InterlockedExchange(&has_text, content);
    InterlockedIncrement(&layers);
    return TRUE;
}

#define GetForegroundWindow test_foreground
#define GetAsyncKeyState test_key
#define ShowWindow observe_show
#define UpdateLayeredWindow observe_upload
#include "../UpgradeShoppingList/UpgradeShoppingList.c"
#undef UpdateLayeredWindow
#undef ShowWindow
#undef GetAsyncKeyState
#undef GetForegroundWindow

static void pump(ULONGLONG deadline)
{
    MSG message;
    while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
    assert(GetTickCount64() < deadline);
    Sleep(1);
}

static void wait_for(volatile LONG *value, LONG expected)
{
    ULONGLONG deadline = GetTickCount64() + 5000;
    while (InterlockedCompareExchange(value, 0, 0) < expected) pump(deadline);
}

int main(void)
{
    HWND owner = CreateWindowExW(0, L"STATIC", NULL, WS_POPUP, -30000, -30000, 1280, 720,
                                 NULL, NULL, GetModuleHandleW(NULL), NULL);
    assert(owner);
    InterlockedExchangePointer(&foreground, owner);
    DWORD worker_id;
    HANDLE worker = CreateThread(NULL, 0, overlay_thread, NULL, 0, &worker_id);
    assert(worker);
    wait_for(&shows, 1);
    assert(layers == 1 && !has_text);
    for (int i = 0; i < 16; ++i) {
        LONG next = layers + 1;
        InterlockedExchange(&f8_down, TRUE);
        wait_for(&layers, next);
        assert(has_text == !(i % 2) && visible == has_text);
        InterlockedExchange(&f8_down, FALSE);
        wait_for(&releases, releases + 2);
        assert(layers == next && shows == 1 && hides == 0);
    }
    /* Several closed geometry checks must not upload or sort again. */
    LONG last_upload = layers;
    AcquireSRWLockExclusive(&list_lock);
    ++list_revision;
    ReleaseSRWLockExclusive(&list_lock);
    wait_for(&releases, releases + 12);
    assert(layers == last_upload && panel_revision == 0);
    InterlockedExchangePointer(&foreground, NULL);
    wait_for(&hides, 1);
    InterlockedExchangePointer(&foreground, owner);
    wait_for(&shows, 2);
    assert(layers == last_upload + 1 && !has_text);
    assert(textures[0] && textures[1] && textures[0] != textures[1]);
    assert(PostThreadMessageW(worker_id, WM_QUIT, 0, 0));
    ULONGLONG deadline = GetTickCount64() + 5000;
    while (WaitForSingleObject(worker, 0) == WAIT_TIMEOUT) pump(deadline);
    DWORD exit_code;
    assert(GetExitCodeThread(worker, &exit_code) && exit_code == 0);
    assert(!IsWindow(panel) && !surface.dc && !surface.panel && !surface.blank);
    CloseHandle(worker);
    DestroyWindow(owner);
    return 0;
}
