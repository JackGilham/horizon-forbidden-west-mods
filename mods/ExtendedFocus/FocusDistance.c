#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <MinHook.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* Steam 1.5.80. The Focus update dispatches MsgFocusTargetHighlighted to
   the old and new weak targets. Sample the result on that same update. */
static uintptr_t (*stock_focus_update)(BYTE *, void *);
static BYTE *(*local_player)(int);
static BYTE *weak_locks;
static float range_size_percent; /* Set before the presenter starts. */
static HANDLE changed;
static volatile LONG stopping;
/* Zero means outside full Focus. An active sample includes the update tick and
   either metres + 1 or EMPTY_RETICLE. The presenter receives no game pointers. */
#define EMPTY_RETICLE UINT32_MAX
static volatile LONG64 snapshot;
static uintptr_t sampled_target; /* Identity only, used by the Focus update. */
enum { SAMPLE_MS = 50, EXPIRE_MS = 500, WINDOW_CHECK_MS = 125 };

static BYTE *object_at(BYTE *object, size_t offset)
{
    return *(BYTE **)(object + offset);
}

/* Live machines can have a zero strong-reference count. Native weak-link
   invalidation (0x11e460) clears our slot under this stripe before the
   allocation is freed. The transform lock can be destroyed earlier, so
   read only the inline position and keep no pointer after releasing the stripe. */
__attribute__((target("crc32")))
static BOOL highlight_position(BYTE **slot, BYTE *weak, double xyz[3])
{
    unsigned index = (unsigned)__builtin_ia32_crc32di(0, (uintptr_t)weak) & 63;
    SRWLOCK *lock = (SRWLOCK *)(weak_locks + index * 64);
    if (!TryAcquireSRWLockShared(lock)) return FALSE;
    BOOL copied = FALSE;
    if (__atomic_load_n(slot, __ATOMIC_ACQUIRE) == weak) {
        /* The native Focus candidate reader uses weak + 0xb8 for world XYZ.
           Each aligned word is atomic on x64. Discard visible movement
           between copies and let the next update try again. */
        const uint64_t *axes = (const uint64_t *)(weak + 0xb8);
        uint64_t first[3], second[3];
        for (size_t i = 0; i < 3; ++i) first[i] = __atomic_load_n(&axes[i], __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        for (size_t i = 0; i < 3; ++i) second[i] = __atomic_load_n(&axes[i], __ATOMIC_RELAXED);
        copied = memcmp(first, second, sizeof first) == 0;
        if (copied) memcpy(xyz, first, sizeof first);
    }
    ReleaseSRWLockShared(lock);
    return copied;
}

static BOOL position(BYTE *entity, double xyz[3])
{
    /* The stock transform getter at 0x962640 guards world XYZ at +0xd8
       with this critical section. A HUD sample can skip a busy entity. */
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(entity + 0x298);
    if (!TryEnterCriticalSection(lock)) return FALSE;
    memcpy(xyz, entity + 0xd8, 3 * sizeof *xyz);
    LeaveCriticalSection(lock);
    return TRUE;
}

static int whole_metres(const double from[3], const double to[3])
{
    double x = to[0] - from[0], y = to[1] - from[1], z = to[2] - from[2];
    double metres = sqrt(x*x + y*y + z*z);
    return isfinite(metres) && metres < INT_MAX - 1.0 ? (int)(metres + 0.5) : -1;
}

static void publish(DWORD now, DWORD reading)
{
    uint64_t value = reading ? ((uint64_t)now << 32) | reading : 0;
    uint64_t previous = (uint64_t)InterlockedExchange64(&snapshot, (LONG64)value);
    if ((DWORD)previous != reading || now - (DWORD)(previous >> 32) >= EXPIRE_MS)
        SetEvent(changed);
}

static int current_metres(uint64_t value, DWORD now)
{
    DWORD reading = (DWORD)value;
    return reading && reading != EMPTY_RETICLE && now - (DWORD)(value >> 32) < EXPIRE_MS
        ? (int)reading - 1 : -1;
}

static void sample_focus_at(BYTE *focus, DWORD now)
{
    uint64_t previous = (uint64_t)__atomic_load_n(&snapshot, __ATOMIC_ACQUIRE);
    BOOL active = focus[0x164] >= 4; /* FocusComponent_ExportedIsFocusModeActive */
    if (!active && !previous) return;
    BYTE **slot = (BYTE **)(focus + 0x330);
    BYTE *selected = active ? __atomic_load_n(slot, __ATOMIC_ACQUIRE) : NULL;
    uintptr_t last = __atomic_load_n(&sampled_target, __ATOMIC_RELAXED);
    if (active && previous && last == (uintptr_t)selected &&
        now - (DWORD)(previous >> 32) < SAMPLE_MS) return;
    BYTE *player = local_player(0), *owner = object_at(focus, 0x48);
    if (!player || !owner || owner != object_at(player, 0x48)) return;
    int metres = -1;
    if (selected) {
        double from[3], to[3];
        if (position(owner, from) && highlight_position(slot, selected, to))
            metres = whole_metres(from, to);
        else if (last == (uintptr_t)selected)
            return; /* Existing reading expires if the same entity stays busy. */
    }
    __atomic_store_n(&sampled_target, metres >= 0 ? (uintptr_t)selected : 0, __ATOMIC_RELAXED);
    publish(now, metres >= 0 ? (DWORD)metres + 1 : active ? EMPTY_RETICLE : 0);
}

static uintptr_t update_focus(BYTE *focus, void *context)
{
    uintptr_t result = stock_focus_update(focus, context);
    sample_focus_at(focus, GetTickCount());
    return result;
}

static LRESULT CALLBACK distance_window(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(window, message, wparam, lparam);
}

#include "DistanceHud.h"

static DWORD WINAPI distance_thread(void *unused)
{
    (void)unused;
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSW cls = {.lpfnWndProc = distance_window, .hInstance = instance,
                     .lpszClassName = L"HFWExtendedFocusTargetDistance"};
    if (!RegisterClassW(&cls)) return 1;
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    static wchar_t font_path[32768];
    BOOL game_font = register_hud_font(font_path, ARRAYSIZE(font_path));
    const wchar_t *face = game_font ? L"SST Condensed" : L"Bahnschrift Condensed";
    DistanceHud hud = {0};
    HWND window = NULL, owner = NULL;
    int shown = -2; /* -1 presents the empty rangefinder surface. */
    POINT last_at = {0};
    for (;;) {
        MSG message;
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) goto done;
            DispatchMessageW(&message);
        }
        if (InterlockedCompareExchange(&stopping, 0, 0)) break;
        uint64_t value = (uint64_t)__atomic_load_n(&snapshot, __ATOMIC_ACQUIRE);
        DWORD now = GetTickCount(), age = now - (DWORD)(value >> 32);
        BOOL session = value && age < EXPIRE_MS;
        int metres = current_metres(value, now);
        HWND foreground = session ? GetForegroundWindow() : NULL;
        DWORD pid = 0;
        if (foreground) GetWindowThreadProcessId(foreground, &pid);
        HWND game = foreground && pid == GetCurrentProcessId() ? GetAncestor(foreground, GA_ROOTOWNER) : NULL;
        DWORD owner_pid = 0;
        if (game) GetWindowThreadProcessId(game, &owner_pid);
        RECT client;
        if (game && owner_pid == GetCurrentProcessId() && !IsIconic(game) &&
            GetClientRect(game, &client) && client.right > 0 && client.bottom > 0) {
            if (owner != game || !IsWindow(window)) {
                if (window && IsWindow(window)) DestroyWindow(window);
                window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                    cls.lpszClassName, L"Focus target distance", WS_POPUP, 0, 0, 0, 0, game, NULL, instance, NULL);
                owner = game;
                shown = -2;
            }
            int dpi = range_render_dpi(client, GetDpiForWindow(game), range_size_percent);
            BOOL resized = dpi != hud.dpi;
            BOOL placed = window && prepare_hud(&hud, dpi, face);
            POINT at = range_origin(client, hud.size);
            placed = placed && ClientToScreen(game, &at);
            if (placed && (shown != metres || resized))
                placed = present_range(window, &hud, at, metres);
            else if (placed && (last_at.x != at.x || last_at.y != at.y))
                placed = SetWindowPos(window, NULL, at.x, at.y, 0, 0,
                                      SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            if (placed) {
                if (shown == -2) ShowWindow(window, SW_SHOWNOACTIVATE);
                shown = metres;
                last_at = at;
            } else if (window && shown != -2) {
                ShowWindow(window, SW_HIDE);
                shown = -2;
            }
        } else if (window && shown != -2) {
            ShowWindow(window, SW_HIDE);
            shown = -2;
        }
        /* An unchanged metre refreshes the tick without signalling. Catch
           that refresh if the worker was suspended before checking the age. */
        if (!session && value && value != (uint64_t)__atomic_load_n(&snapshot, __ATOMIC_ACQUIRE))
            continue;
        DWORD wait = session ? min(EXPIRE_MS - age, WINDOW_CHECK_MS) : INFINITE;
        MsgWaitForMultipleObjects(1, &changed, FALSE, wait, QS_ALLINPUT);
    }
done:
    if (window && IsWindow(window)) DestroyWindow(window);
    free_hud(&hud);
    if (game_font) RemoveFontResourceExW(font_path, FR_PRIVATE, NULL);
    UnregisterClassW(cls.lpszClassName, instance);
    return 0;
}

void install_focus_distance(BYTE *image, float size_percent)
{
    static const BYTE entry[] = {0x48,0x8b,0xc4,0x55,0x41,0x57,0x48,0x8d,0x68,0xd8,0x48,0x81,0xec,0x18,1,0,0};
    BYTE *update = image + 0x106c170;
    if (stock_focus_update || object_at(image, 0x21bbc58) != image + 0x1078ff0 ||
        memcmp(update, entry, sizeof entry)) return;
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return;
    if (MH_CreateHook(update, update_focus, (void **)&stock_focus_update) != MH_OK) return;
    local_player = (void *)(image + 0x9164b0);
    weak_locks = (BYTE *)((uintptr_t)(image + 0x234e9ff) & ~(uintptr_t)63);
    range_size_percent = size_percent;
    changed = CreateEventW(NULL, FALSE, FALSE, NULL);
    HANDLE worker = changed ? CreateThread(NULL, 0, distance_thread, NULL, 0, NULL) : NULL;
    if (worker && MH_EnableHook(update) == MH_OK) {
        CloseHandle(worker);
        return;
    }
    if (worker) {
        InterlockedExchange(&stopping, 1);
        SetEvent(changed);
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
    }
    if (changed) CloseHandle(changed);
    MH_RemoveHook(update);
    stock_focus_update = NULL;
}
