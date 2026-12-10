#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static HWND fixture_owner;
static volatile LONG shows, hides, layers, opacity, contains_digits;

static HWND test_foreground(void)
{
    return InterlockedCompareExchangePointer((PVOID volatile *)&fixture_owner, NULL, NULL);
}

static BOOL observe_show(HWND window, int command)
{
    BOOL result = ShowWindow(window, command);
    if (command == SW_HIDE) InterlockedIncrement(&hides);
    else InterlockedIncrement(&shows);
    return result;
}

static BOOL observe_layer(HWND window, HDC dest, POINT *at, SIZE *size, HDC source_dc,
                          POINT *source, COLORREF key, BLENDFUNCTION *blend, DWORD flags)
{
    BOOL result = UpdateLayeredWindow(window, dest, at, size, source_dc, source, key, blend, flags);
    if (result) {
        DIBSECTION bitmap = {0};
        if (GetObjectW(GetCurrentObject(source_dc, OBJ_BITMAP), sizeof bitmap, &bitmap) != sizeof bitmap)
            return FALSE;
        const DWORD *pixels = bitmap.dsBm.bmBits;
        BOOL digits = FALSE;
        for (size_t i = 0; i < (size_t)size->cx * size->cy; ++i) {
            if (!(pixels[i] >> 24)) return FALSE;
            if (pixels[i] != 0x01000000u) digits = TRUE;
        }
        InterlockedExchange(&contains_digits, digits);
        InterlockedExchange(&opacity, blend->SourceConstantAlpha);
        InterlockedIncrement(&layers);
    }
    return result;
}

#define GetForegroundWindow test_foreground
#define ShowWindow observe_show
#define UpdateLayeredWindow observe_layer
#include "../ExtendedFocus/FocusDistance.c"
#undef UpdateLayeredWindow
#undef ShowWindow
#undef GetForegroundWindow
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

static union { uint64_t align; BYTE data[0x400]; } aloy, first, second, focus, player;
static union { SRWLOCK align; BYTE data[64 * 64]; } stripes;
static int calls;
static HANDLE stripe_held, release_stripe;

static void wait_for_counter(volatile LONG *counter, LONG expected)
{
    ULONGLONG deadline = GetTickCount64() + 5000;
    while (InterlockedCompareExchange(counter, 0, 0) < expected) {
        MSG message;
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
        assert(GetTickCount64() < deadline);
        Sleep(1);
    }
}

static void test_reticle_sweeps(void)
{
    /* Use an offscreen owner, the real presentation loop and real Win32
       calls. Only the foreground query is substituted. */
    HWND owner = CreateWindowExW(0, L"STATIC", NULL, WS_POPUP, -30000, -30000, 640, 480,
                                 NULL, NULL, GetModuleHandleW(NULL), NULL);
    assert(owner);
    InterlockedExchangePointer((PVOID volatile *)&fixture_owner, owner);
    snapshot = 0;
    layers = shows = hides = 0;
    range_size_percent = 150;
    HANDLE worker = CreateThread(NULL, 0, distance_thread, NULL, 0, NULL);
    assert(worker);
    publish(GetTickCount(), EMPTY_RETICLE);
    wait_for_counter(&shows, 1);
    assert(opacity == 255 && !contains_digits);
    for (int i = 0; i < 24; ++i) {
        LONG next = layers + 1;
        publish(GetTickCount(), 48);
        wait_for_counter(&layers, next);
        assert(opacity == 255 && contains_digits);
        publish(GetTickCount(), EMPTY_RETICLE);
        wait_for_counter(&layers, next + 1);
        assert(opacity == 255 && !contains_digits);
    }
    assert(shows == 1 && hides == 0);
    publish(GetTickCount(), 0);
    wait_for_counter(&hides, 1);
    InterlockedExchange(&stopping, 1);
    SetEvent(changed);
    while (WaitForSingleObject(worker, 0) == WAIT_TIMEOUT) {
        MSG message;
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
        Sleep(1);
    }
    CloseHandle(worker);
    DestroyWindow(owner);
}

__attribute__((target("crc32")))
static DWORD WINAPI hold_target_stripe(void *weak)
{
    unsigned index = (unsigned)__builtin_ia32_crc32di(0, (uintptr_t)weak) & 63;
    SRWLOCK *lock = (SRWLOCK *)(stripes.data + index * 64);
    AcquireSRWLockExclusive(lock);
    assert(SetEvent(stripe_held));
    assert(WaitForSingleObject(release_stripe, 5000) == WAIT_OBJECT_0);
    ReleaseSRWLockExclusive(lock);
    return 0;
}

static BYTE *get_player(int index)
{
    assert(index == 0);
    return player.data;
}

static uintptr_t stock_update(BYTE *self, void *context)
{
    assert(self == focus.data);
    *(BYTE **)(self + 0x330) = context ? (BYTE *)context + 0x20 : NULL;
    ++calls;
    return UINT64_C(0xa123456789abcdef);
}

static void allow_sample(void)
{
    uint64_t previous = (uint64_t)snapshot;
    if (previous) snapshot = (LONG64)(((uint64_t)(GetTickCount() - SAMPLE_MS) << 32) | (DWORD)previous);
}

static void assert_centred_readout(const DistanceHud *hud)
{
    int w = hud->size.cx, h = hud->size.cy;
    int left = w, right = -1, text_left = w, text_right = -1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            DWORD pixel = hud->pixels[(size_t)y * w + x];
            unsigned alpha = pixel >> 24;
            assert(((pixel >> 16) & 255) <= alpha && ((pixel >> 8) & 255) <= alpha && (pixel & 255) <= alpha);
            if (pixel == HUD_BASE_PIXEL) continue;
            assert(y > 0 && y < h - 1);
            left = min(left, x);
            right = max(right, x);
            /* Bright ink excludes the violet marks and charcoal backing. */
            if (((pixel >> 16) & 255) > 195) {
                text_left = min(text_left, x);
                text_right = max(text_right, x);
            }
        }
    }
    assert(left > 0 && right < w - 1 && left + right == w - 1);
    assert(text_left <= text_right);
    /* GDI includes each exterior glyph's side bearing in the centred text run. */
    assert(abs(text_left + text_right - (w - 1)) <= 2 * hud->dpi / 96);
}

int main(void)
{
    changed = CreateEventW(NULL, FALSE, FALSE, NULL);
    assert(changed);
    local_player = get_player;
    stock_focus_update = stock_update;
    weak_locks = stripes.data;
    InitializeCriticalSection((CRITICAL_SECTION *)(aloy.data + 0x298));
    /* Only Aloy's transform lock is available. Leave the selected machine's
       reference count at zero, as observed while it was alive in full Focus. */
    *(LONG *)(second.data + 0x18) = 7;
    *(BYTE **)(focus.data + 0x48) = aloy.data;
    *(BYTE **)(player.data + 0x48) = aloy.data;
    memcpy(first.data + 0xd8, (double[]){3, 0, 4}, 3 * sizeof(double));
    memcpy(second.data + 0xd8, (double[]){0, 11.6, 0}, 3 * sizeof(double));
    for (int mode = 0; mode <= 3; ++mode) {
        focus.data[0x164] = (BYTE)mode;
        update_focus(focus.data, first.data);
        assert(!snapshot);
    }
    focus.data[0x164] = 4;
    assert(update_focus(focus.data, first.data) == UINT64_C(0xa123456789abcdef));
    assert(current_metres((uint64_t)snapshot, GetTickCount()) == 5);
    update_focus(focus.data, second.data);
    assert(current_metres((uint64_t)snapshot, GetTickCount()) == 12);
    allow_sample();
    memcpy(second.data + 0xd8, (double[]){0, 0, 0}, 3 * sizeof(double));
    update_focus(focus.data, second.data);
    assert(current_metres((uint64_t)snapshot, GetTickCount()) == 0);
    update_focus(focus.data, NULL);
    assert((DWORD)snapshot == EMPTY_RETICLE);
    update_focus(focus.data, first.data);
    focus.data[0x164] = 2;
    update_focus(focus.data, first.data);
    assert(!snapshot && calls == 10);
    focus.data[0x164] = 4;
    *(BYTE **)(player.data + 0x48) = second.data;
    update_focus(focus.data, first.data);
    assert(!snapshot);
    *(BYTE **)(player.data + 0x48) = aloy.data;
    memcpy(first.data + 0xd8, (double[]){40, 0, 13.85}, 3 * sizeof(double));
    update_focus(focus.data, first.data);
    assert(current_metres((uint64_t)snapshot, GetTickCount()) == 42);
    assert(*(LONG *)(first.data + 0x18) == 0 && *(LONG *)(second.data + 0x18) == 7);
    /* Native invalidation clears this slot under the same stripe. */
    *(BYTE **)(focus.data + 0x330) = NULL;
    sample_focus_at(focus.data, GetTickCount());
    assert((DWORD)snapshot == EMPTY_RETICLE);
    stripe_held = CreateEventW(NULL, FALSE, FALSE, NULL);
    release_stripe = CreateEventW(NULL, FALSE, FALSE, NULL);
    assert(stripe_held && release_stripe);
    update_focus(focus.data, second.data);
    assert(current_metres((uint64_t)snapshot, GetTickCount()) == 0);
    HANDLE invalidator = CreateThread(NULL, 0, hold_target_stripe, first.data + 0x20, 0, NULL);
    assert(invalidator && WaitForSingleObject(stripe_held, 5000) == WAIT_OBJECT_0);
    /* Switching to the busy machine must clear the other machine's range. */
    update_focus(focus.data, first.data);
    assert((DWORD)snapshot == EMPTY_RETICLE);
    assert(SetEvent(release_stripe) && WaitForSingleObject(invalidator, 5000) == WAIT_OBJECT_0);
    sample_focus_at(focus.data, GetTickCount());
    assert(current_metres((uint64_t)snapshot, GetTickCount()) == 42);
    CloseHandle(invalidator);
    CloseHandle(release_stripe);
    CloseHandle(stripe_held);
    uint64_t wrap = ((uint64_t)(DWORD)(UINT32_MAX - 20) << 32) | 43u;
    assert(current_metres(wrap, 2) == 42);
    assert(current_metres(wrap, EXPIRE_MS) == -1);
    assert(whole_metres((double[]){0,0,0}, (double[]){NAN,0,0}) == -1);
    assert(whole_metres((double[]){0,0,0}, (double[]){1e300,1,2}) == -1);
    RECT desktop = {0,0,2560,1440};
    assert(range_render_dpi(desktop, 0, 150) == 144);
    assert(range_render_dpi(desktop, 96, 100) == 96);
    assert(range_render_dpi(desktop, 96, 125.5f) == 120);
    assert(range_render_dpi(desktop, 96, 200) == 192);
    assert(range_render_dpi(desktop, 96, 0.1f) == 1);
    assert(range_render_dpi((RECT){0,0,270,480}, 192, 200) == 144);
    assert(range_render_dpi((RECT){0,0,640,48}, 192, 1e30f) == 144);
    SIZE regular = {HUD_WIDTH * 2, HUD_HEIGHT * 2}, scaled = {HUD_WIDTH * 4, HUD_HEIGHT * 4};
    POINT p = range_origin((RECT){0,0,2560,1440}, regular);
    assert(p.x + regular.cx / 2 == 1280 && p.y + regular.cy / 2 == 762);
    p = range_origin((RECT){0,0,3440,1440}, scaled);
    assert(p.x + scaled.cx / 2 == 1720 && p.y + scaled.cy / 2 == 762);
    p = range_origin((RECT){0,0,1280,720}, regular);
    assert(p.x + regular.cx / 2 == 640 && p.y + regular.cy / 2 == 381);
    p = range_origin((RECT){-200,100,1719,1179}, regular);
    assert(p.x + regular.cx / 2 == 759 && p.y + regular.cy / 2 == 670);
    /* Verify the real layered presenter without showing or focusing a window. */
    HWND pane = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_LAYERED, L"STATIC", NULL,
                                WS_POPUP, 0, 0, 0, 0, NULL, NULL, GetModuleHandleW(NULL), NULL);
    assert(pane);
    DistanceHud hud = {0};
    int render_dpi = range_render_dpi(desktop, 96, 150);
    assert(prepare_hud(&hud, render_dpi, L"Bahnschrift Condensed"));
    assert(present_range(pane, &hud, (POINT){47, 68}, 42));
    HBITMAP cached = hud.bitmap;
    DWORD gdi_objects = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    for (int i = 0; i < 100; ++i) {
        assert(present_range(pane, &hud, (POINT){47, 68}, -1));
        assert(hud.painted_metres == 42 && GetCurrentObject(hud.dc, OBJ_BITMAP) == hud.empty_bitmap);
        assert(prepare_hud(&hud, render_dpi, L"Bahnschrift Condensed"));
        assert(present_range(pane, &hud, (POINT){47, 68}, 42));
    }
    assert(cached == hud.bitmap && gdi_objects == GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
    RECT bounds;
    assert(GetWindowRect(pane, &bounds));
    assert(bounds.left == 47 && bounds.top == 68 && bounds.right == 47 + 270 && bounds.bottom == 68 + 48);
    const int distances[] = {0, 17, 125, INT_MAX - 2};
    for (int percent = 100; percent <= 200; percent += 25) {
        for (int dpi = 96; dpi <= 192; dpi += 24) {
            render_dpi = range_render_dpi(desktop, dpi, percent);
            assert(render_dpi == MulDiv(dpi, percent, 100));
            assert(prepare_hud(&hud, render_dpi, L"Bahnschrift Condensed"));
            for (size_t i = 0; i < ARRAYSIZE(distances); ++i) {
                assert(present_range(pane, &hud, (POINT){47, 68}, distances[i]));
                assert_centred_readout(&hud);
            }
        }
    }
    assert(!IsWindowVisible(pane));
    free_hud(&hud);
    DestroyWindow(pane);
    test_reticle_sweeps();
    DeleteCriticalSection((CRITICAL_SECTION *)(aloy.data + 0x298));
    CloseHandle(changed);
    puts("Full Focus distance, zero-count targets, invalidation, expiry and HUD drawing passed.");
    return 0;
}
