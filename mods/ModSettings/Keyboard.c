#define WIN32_LEAN_AND_MEAN
#include "Keyboard.h"
#include "ControlsView.h"
#include <stdint.h>

static SRWLOCK lock = SRWLOCK_INIT;
static HWND target;
static HHOOK filter;
static unsigned events[512], head, used;
static unsigned high_surrogate;
static int overflow, blocked[256];
static ULONGLONG enter_until, cancel_until;
static ULONGLONG listening_until;

static void enqueue(unsigned key)
{
    if (overflow) return;
    if (used == ARRAYSIZE(events)) { overflow = 1; return; }
    events[(head + used++) % ARRAYSIZE(events)] = key;
}

static void character(unsigned value)
{
    if (value >= 0xd800 && value <= 0xdbff) { high_surrogate = value; return; }
    if (value >= 0xdc00 && value <= 0xdfff) {
        if (high_surrogate) enqueue(0x10000 + ((high_surrogate - 0xd800) << 10) + value - 0xdc00);
    } else if (value >= ' ' && value != 127 && value <= 0x10ffff) enqueue(value);
    high_surrogate = 0;
}

static unsigned command(UINT vk, int ctrl)
{
    switch (vk) {
    case VK_ESCAPE: return MK_CANCEL;
    case VK_RETURN: return MK_ENTER;
    case VK_BACK: return MK_ERASE_LEFT;
    case VK_DELETE: return MK_ERASE_RIGHT;
    case VK_LEFT: return MK_LEFT;
    case VK_RIGHT: return MK_RIGHT;
    case VK_HOME: return MK_HOME;
    case VK_END: return MK_END;
    case 'A': return ctrl ? MK_SELECT_ALL : 0;
    case 'V': return ctrl ? MK_PASTE : 0;
    default: return 0;
    }
}

static LRESULT CALLBACK read_message(int code, WPARAM removing, LPARAM param)
{
    if (code == HC_ACTION && removing == PM_REMOVE) {
        MSG *m = (MSG *)param;
        if (m->message >= WM_KEYFIRST && m->message <= WM_KEYLAST) {
            AcquireSRWLockExclusive(&lock);
            HWND w = target;
            if (w && m->hwnd == w && GetTickCount64() <= listening_until && GetForegroundWindow() == w) {
                UINT vk = (UINT)m->wParam;
                int eaten = 0;
                if (m->message == WM_KEYUP && vk < ARRAYSIZE(blocked)) blocked[vk] = 0;
                if (m->message == WM_KEYDOWN && vk < ARRAYSIZE(blocked)) {
                    int ctrl = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0;
                    unsigned action = command(vk, ctrl);
                    if (blocked[vk]) eaten = 1;
                    else if (action) {
                        if (action == MK_ENTER || action == MK_CANCEL) {
                            ULONGLONG *until = action == MK_ENTER ? &enter_until : &cancel_until;
                            *until = GetTickCount64() + 180;
                            blocked[vk] = 1;
                        }
                        unsigned repeat = LOWORD(m->lParam);
                        if (!repeat || action >= MK_SELECT_ALL) repeat = 1;
                        while (repeat-- && !overflow) enqueue(action);
                        eaten = 1;
                    }
                    /* Horizon translates normal keydown messages in its own
                       window pump. Consume only the resulting WM_CHAR so the
                       user's keyboard layout and dead keys are applied once. */
                } else if (m->message == WM_CHAR || (m->message == WM_UNICHAR && vk != UNICODE_NOCHAR)) {
                    unsigned repeat = LOWORD(m->lParam);
                    if (!repeat) repeat = 1;
                    while (repeat-- && !overflow) character(vk);
                    eaten = 1;
                }
                if (eaten) { m->message = WM_NULL; m->wParam = 0; m->lParam = 0; }
            }
            ReleaseSRWLockExclusive(&lock);
        }
    }
    return CallNextHookEx(NULL, code, removing, param);
}

int mk_begin(HWND window)
{
    if (!window || GetForegroundWindow() != window) return 0;
    DWORD pid;
    DWORD thread = GetWindowThreadProcessId(window, &pid);
    if (!thread || pid != GetCurrentProcessId()) return 0;
    HHOOK installed = SetWindowsHookExW(WH_GETMESSAGE, read_message, NULL, thread);
    if (!installed) return 0;
    AcquireSRWLockExclusive(&lock);
    filter = installed;
    target = window;
    listening_until = GetTickCount64() + 250;
    head = used = high_surrogate = 0;
    overflow = 0;
    for (unsigned i = 0; i < ARRAYSIZE(blocked); ++i) blocked[i] = (GetAsyncKeyState((int)i) & 0x8000) != 0;
    ReleaseSRWLockExclusive(&lock);
    return 1;
}

void mk_end(void)
{
    AcquireSRWLockExclusive(&lock);
    HHOOK old = filter;
    filter = NULL;
    target = NULL;
    listening_until = 0;
    head = used = high_surrogate = 0;
    overflow = 0;
    ReleaseSRWLockExclusive(&lock);
    if (old) UnhookWindowsHookEx(old);
}

void mk_tick(void)
{
    AcquireSRWLockExclusive(&lock);
    if (target) listening_until = GetTickCount64() + 250;
    ReleaseSRWLockExclusive(&lock);
}

/* Native input and Windows messages can arrive in either order. Record a
   physical Enter/Esc already handled by the game before releasing the editor. */
int mk_physical_command(unsigned key)
{
    int vk = key == MK_ENTER ? VK_RETURN : VK_ESCAPE;
    AcquireSRWLockExclusive(&lock);
    int down = target && target == GetForegroundWindow() && (GetAsyncKeyState(vk) & 0x8000);
    if (down) {
        ULONGLONG *until = key == MK_ENTER ? &enter_until : &cancel_until;
        *until = GetTickCount64() + 180;
        blocked[vk] = 1;
    }
    ReleaseSRWLockExclusive(&lock);
    return down;
}

int mk_next(unsigned *key)
{
    int available = 0;
    AcquireSRWLockExclusive(&lock);
    if (overflow) {
        head = used = 0; overflow = 0; high_surrogate = 0;
        *key = MK_INPUT_LOST; available = 1;
    } else if (used) {
        *key = events[head++]; head %= ARRAYSIZE(events); --used; available = 1;
    }
    ReleaseSRWLockExclusive(&lock);
    return available;
}

int mk_duplicate(unsigned key)
{
    AcquireSRWLockShared(&lock);
    ULONGLONG until = key == MK_ENTER ? enter_until : cancel_until;
    ReleaseSRWLockShared(&lock);
    return until && GetTickCount64() <= until;
}
