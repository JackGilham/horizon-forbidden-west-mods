#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <bcrypt.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "../mods/FloatSetting.h"
#include "../mods/UntimedHuntingGrounds/Scoring.h"

/* DecimaLoader's five x64 callback slots, in the order used by Loader.h. */
struct GameType;
struct LoaderCallbacks {
    void (*on_win_main)(void);
    void (*before_type)(struct GameType *);
    void (*after_type)(struct GameType *);
    void (*before_all_types)(void);
    void (*after_all_types)(void);
};
_Static_assert(sizeof(void *) == 8 && sizeof(struct LoaderCallbacks) == 40,
               "Untimed Challenges requires the Windows x64 loader ABI");

enum FileState { STOCK, STANDALONE_INSTALLED, UNSUPPORTED, READ_ERROR };

static enum FileState identify_game_file(const wchar_t *path)
{
    static const BYTE stock_sha256[32] = {
        0x9c,0xec,0x66,0x26,0xab,0x60,0x05,0x9d,0x18,0x6e,0xdb,0xac,0xca,0x4c,0xe6,0x67,
        0x57,0x3e,0x8b,0x28,0xc9,0x16,0xfc,0xa1,0xe0,0x70,0x72,0x00,0x20,0x55,0x42,0x9e
    };
    static const BYTE standalone_sha256[32] = {
        0xd4,0x3f,0xbe,0x90,0xae,0x8d,0xed,0x9b,0xda,0x81,0x6e,0x24,0xc7,0xe7,0xa8,0xab,
        0xb7,0xfa,0xd6,0x56,0xbd,0x19,0x02,0x4c,0x56,0x22,0x6b,0xf3,0xb7,0xbe,0x2f,0x69
    };
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return READ_ERROR;

    LARGE_INTEGER size;
    BCRYPT_HASH_HANDLE hash = NULL;
    BYTE *buffer = NULL;
    BYTE digest[32];
    const DWORD chunk = 256 * 1024;
    enum FileState state = READ_ERROR;
    if (!GetFileSizeEx(file, &size))
        goto done;
    if (size.QuadPart != 45978232) {
        state = UNSUPPORTED;
        goto done;
    }
    buffer = HeapAlloc(GetProcessHeap(), 0, chunk);
    if (!buffer || BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &hash, NULL, 0, NULL, 0, 0) < 0)
        goto done;
    for (DWORD remaining = size.LowPart; remaining > 0;) {
        DWORD count = 0;
        if (!ReadFile(file, buffer, remaining < chunk ? remaining : chunk, &count, NULL) || !count ||
            BCryptHashData(hash, buffer, count, 0) < 0)
            goto done;
        remaining -= count;
    }
    if (BCryptFinishHash(hash, digest, sizeof digest, 0) < 0)
        goto done;
    if (memcmp(digest, stock_sha256, sizeof digest) == 0)
        state = STOCK;
    else if (memcmp(digest, standalone_sha256, sizeof digest) == 0)
        state = STANDALONE_INSTALLED;
    else
        state = UNSUPPORTED;

done:
    if (hash) BCryptDestroyHash(hash);
    if (buffer) HeapFree(GetProcessHeap(), 0, buffer);
    CloseHandle(file);
    return state;
}

static BOOL restore_protection(void *address, SIZE_T size, DWORD protection)
{
    DWORD previous;
    if (VirtualProtect(address, size, protection, &previous))
        return TRUE;
    return VirtualProtect(address, size, protection, &previous);
}

enum Category { ARENA, HUNTING, PITS, CATEGORY_COUNT };
typedef struct { BOOL untimed, hide_clock; } Options;

static BOOL read_switch(const wchar_t *section, const wchar_t *key)
{
    wchar_t value[32];
    if (!read_setting_text(L"UntimedArena.ini", section, key, value, ARRAYSIZE(value)))
        return TRUE;
    return lstrcmpiW(value, L"Off") && lstrcmpiW(value, L"False") && wcscmp(value, L"0");
}

static Options read_options(enum Category category)
{
    static const wchar_t *const sections[] = {L"Arena", L"HuntingGrounds", L"MeleePits"};
    const wchar_t *section = sections[category];
    return (Options){read_switch(section, L"Untimed"), read_switch(section, L"HideClock")};
}

typedef struct {
    BYTE *address;
    size_t size;
    uintptr_t original, replacement;
    DWORD protection;
} Change;

static BOOL exchange(Change *change, BOOL undo)
{
    BYTE *p = change->address;
    uintptr_t from = undo ? change->replacement : change->original;
    uintptr_t to = undo ? change->original : change->replacement;
    switch (change->size) {
    case 1: return __sync_val_compare_and_swap(p, (BYTE)from, (BYTE)to) == (BYTE)from;
    case 2: return InterlockedCompareExchange16((SHORT *)p, (SHORT)to, (SHORT)from) == (SHORT)from;
    case 4: return InterlockedCompareExchange((LONG *)p, (LONG)to, (LONG)from) == (LONG)from;
    case 8: return InterlockedCompareExchangePointer((void *volatile *)p, (void *)to, (void *)from) == (void *)from;
    default: return FALSE;
    }
}

enum Result { DISABLED, ACTIVE, CONFLICT, FAILED, RESTART };

/* All changes for one activity succeed together. In particular, never hide
   a clock after failing to remove a requested deadline. Only clock slots
   are pointers. The other sites belong to the executable code section. */
static enum Result apply_changes(Change *changes, size_t count)
{
    if (!count)
        return DISABLED;
    for (size_t i = 0; i < count; ++i) {
        Change *c = &changes[i];
        if (memcmp(c->address, &c->original, c->size))
            return CONFLICT;
    }

    size_t writable = 0, applied = 0;
    enum Result result = FAILED;
    while (writable < count) {
        Change *c = &changes[writable];
        DWORD access = c->size == sizeof(void *) ? PAGE_READWRITE : PAGE_EXECUTE_READWRITE | PAGE_TARGETS_NO_UPDATE;
        if (!VirtualProtect(c->address, c->size, access, &c->protection))
            goto restore;
        ++writable;
    }
    while (applied < count) {
        Change *c = &changes[applied];
        if (!exchange(c, FALSE)) {
            result = CONFLICT;
            goto rollback;
        }
        ++applied;
        if (c->size != sizeof(void *) && !FlushInstructionCache(GetCurrentProcess(), c->address, c->size))
            goto rollback;
    }
    result = ACTIVE;
    goto restore;

rollback:
    while (applied) {
        Change *c = &changes[--applied];
        if (!exchange(c, TRUE) ||
            (c->size != sizeof(void *) && !FlushInstructionCache(GetCurrentProcess(), c->address, c->size)))
            result = RESTART;
    }
restore:
    /* The two Hunting Grounds changes share a page. Restore in reverse order. */
    while (writable) {
        Change *c = &changes[--writable];
        DWORD protection = c->protection;
        if (protection & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))
            protection |= PAGE_TARGETS_NO_UPDATE;
        if (!restore_protection(c->address, c->size, protection))
            result = RESTART;
    }
    return result;
}

#define MATCH(rva, bytes) (!memcmp(game + (rva), (bytes), sizeof(bytes) - 1))
#define POINTS_TO(rva, target) (*(BYTE **)(game + (rva)) == game + (target))

/* All offsets below belong to the Steam 1.5.80.0 main executable. */
static enum Result apply_category(BYTE *game, enum Category category, Options options)
{
    Change changes[3];
    size_t count = 0;
    if (options.untimed) {
        switch (category) {
        case ARENA:
            /* Keep success, unclaimed reward, reward existence and real finish time. */
            if (!POINTS_TO(0x190fcf0, 0xe60140) ||
                !MATCH(0xe60196, "\x80\xfb\x03\x75\x63") ||
                !MATCH(0xe601a4, "\x80\x79\x44\x00\x75\x2b") ||
                !MATCH(0xe601b5, "\x48\x85\xd2\x74\x1b") ||
                !MATCH(0xe601c3, "\xe8\x48\xa7\xff\xff\xc5\xf8\x2f\xc6") ||
                !MATCH(0xe601ce, "\xc6\x87\x0f\x01\x00\x00\x01"))
                return CONFLICT;
            changes[count++] = (Change){game + 0xe601cc, 2, 0x0772, 0x9090, 0};
            break;
        case HUNTING:
            /* The bronze cutoff can stop a running trial before it reaches
               scoring. Take the existing no-limit path, then award Full Stripes
               only in the normal success path. The older Stripes DLL may have
               already changed the gold branch. Never undo its change. */
            if (!POINTS_TO(0x19115f8, 0xe63b50) ||
                !MATCH(0xe63cca, "\x80\xbb\x80\x00\x00\x00\x02\x75\x2e\x8b\x93\xa8\x00\x00\x00\x85\xd2") ||
                !MATCH(0xe63cdc, "\x24\x48\x8b\xcb\xe8\x9b\x0b\x00\x00") ||
                !MATCH(0xe63ced, "\xc5\xf8\x2f\xc1\x76\x0e\x48\x8b\x03\xb2\x01\x48\x83\xc4\x30\x5b\x48\xff\x60\x38") ||
                !matches_hunting_scoring(game))
                return CONFLICT;
            changes[count++] = (Change){game + 0xe63cdb, 1, 0x7e, 0xeb, 0};
            if (game[GOLD_DISTANCE] != 0)
                changes[count++] = (Change){game + GOLD_DISTANCE, 1, LATE_FINISH, 0, 0};
            break;
        case PITS:
            /* Only running state 5 tests the adjusted time limit and calls
               Stop(1). States 4 and 6 already use the common update tail. */
            if (!POINTS_TO(0x1911858, 0xe621c0) || !POINTS_TO(0x1911878, 0xe62550) ||
                !MATCH(0xe621e1, "\x8b\x94\x81\xe4\x23\xe6\x00\x48\x03\xd1\xff\xe2") ||
                !MATCH(0xe622a4, "\xe8\x67\x86\xff\xff\xc5\xf0\x57\xc9\xc5\xf8\x2f\xc1\x0f\x86\x05\x01\x00\x00") ||
                !MATCH(0xe622eb, "\x0f\x86\xcb\x00\x00\x00\x48\x8b\x06\xb2\x01\xff\x50\x38") ||
                !MATCH(0xe623bc, "\x80\xbe\x83\x00\x00\x00\x00\x74\x19") ||
                !MATCH(0xe623f4, "\xbc\x23\xe6\x00") || !MATCH(0xe623fc, "\xbc\x23\xe6\x00"))
                return CONFLICT;
            changes[count++] = (Change){game + 0xe623f8, 4, 0xe62291, 0xe623bc, 0};
            break;
        default:
            return CONFLICT;
        }
    }
    if (options.hide_clock) {
        /* Each challenge has its own HUD predicate at vtable + 0x80.
           Use the base class's false predicate without changing any timer. */
        static const struct { DWORD slot, before, predicate, after; } clocks[] = {
            {0x190fd38, 0xe61900, 0x4fae0,  0xe61930},
            {0x1911660, 0x503c0,  0x4fae0,  0xe64040},
            {0x19118c0, 0x503c0,  0xe61b10, 0xe62ef0},
        };
        DWORD slot = clocks[category].slot;
        if (!POINTS_TO(0x190f6e8, 0x503c0) || !MATCH(0x503c0, "\x32\xc0\xc3") ||
            !POINTS_TO(slot - 8, clocks[category].before) || !POINTS_TO(slot + 8, clocks[category].after) ||
            (category == PITS ? !MATCH(0xe61b10, "\x0f\xb6\x81\x07\x01\x00\x00\xc3") : !MATCH(0x4fae0, "\xb0\x01\xc3")))
            return CONFLICT;
        changes[count++] = (Change){game + slot, sizeof(void *), (uintptr_t)(game + clocks[category].predicate),
                                    (uintptr_t)(game + 0x503c0), 0};
    }
    return apply_changes(changes, count);
}

#undef MATCH
#undef POINTS_TO

static const char *apply_challenge_rules(BYTE *game)
{
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)game;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < (LONG)sizeof *dos || dos->e_lfanew > 0x800)
        return "Unrecognized game image.";
    const IMAGE_NT_HEADERS64 *pe = (const IMAGE_NT_HEADERS64 *)(game + dos->e_lfanew);
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        pe->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        pe->FileHeader.TimeDateStamp != 0x667b1777 || pe->OptionalHeader.SizeOfImage != 0x949f000)
        return "Unrecognized game build.";

    static const char *const labels[] = {"Arena", "Hunting Grounds", "Melee Pits"};
    static const char *const statuses[] = {"disabled", "active", "skipped (overlap)", "failed", "restart required"};
    for (enum Category category = ARENA; category < CATEGORY_COUNT; ++category) {
        Options options = read_options(category);
        enum Result result = apply_category(game, category, options);
        char line[160];
        snprintf(line, sizeof line, "[Untimed Challenges] %s | Untimed=%d HideClock=%d | %s\n",
                 labels[category], options.untimed, options.hide_clock, statuses[result]);
        OutputDebugStringA(line);
        if (result == RESTART)
            return "Could not fully restore game memory. Restart the game.";
    }
    return "Finished checking challenge settings.";
}

static const char *start_in_game(const wchar_t *path, BYTE *game)
{
    const wchar_t *name = wcsrchr(path, L'\\');
    if (lstrcmpiW(name ? name + 1 : path, L"HorizonForbiddenWest.exe") != 0)
        return "This plug-in requires Horizon Forbidden West.";
    switch (identify_game_file(path)) {
    case STOCK:
        return apply_challenge_rules(game);
    case STANDALONE_INSTALLED:
        return "The standalone patch is installed. Close the game and use the old installer to remove it.";
    case UNSUPPORTED:
        return "This plug-in supports the original Steam 1.5.80.0 executable.";
    default:
        return "Could not read the game executable.";
    }
}

static void on_win_main(void)
{
    /* This callback runs once before the game's WinMain, outside DLL loading. */
    static wchar_t path[32768];
    DWORD length = GetModuleFileNameW(NULL, path, (DWORD)(sizeof path / sizeof *path));
    BYTE *game = (BYTE *)GetModuleHandleW(NULL);
    const char *status = "Could not identify the running game.";
    if (game && length && length < sizeof path / sizeof *path)
        status = start_in_game(path, game);
    OutputDebugStringA("[Untimed Challenges] ");
    OutputDebugStringA(status);
    OutputDebugStringA("\n");
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks)
        callbacks->on_win_main = on_win_main;
}
