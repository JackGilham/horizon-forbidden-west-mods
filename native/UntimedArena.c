#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <bcrypt.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>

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
               "Untimed Arena Medals requires the Windows x64 loader ABI");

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

/* All offsets below belong to the Steam 1.5.80.0 main executable. */
static const char *apply_arena_rules(BYTE *game)
{
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)game;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < (LONG)sizeof *dos || dos->e_lfanew > 0x800)
        return "Unrecognized game image.";
    const IMAGE_NT_HEADERS64 *pe = (const IMAGE_NT_HEADERS64 *)(game + dos->e_lfanew);
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        pe->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        pe->FileHeader.TimeDateStamp != 0x667b1777 || pe->OptionalHeader.SizeOfImage != 0x949f000)
        return "Unrecognized game build.";

    /* Winning, owning an unclaimed reward and recording the real finish time are
       separate game rules. Only the branch on elapsed time is removed. */
    static const BYTE compare_time[] = {0xe8,0x48,0xa7,0xff,0xff,0xc5,0xf8,0x2f,0xc6};
    static const BYTE mark_reward_due[] = {0xc6,0x87,0x0f,0x01,0x00,0x00,0x01};
    volatile SHORT *reward_branch = (volatile SHORT *)(game + 0xe601cc);
    const SHORT original_branch = 0x0772;
    const SHORT untimed_branch = (SHORT)0x9090;

    /* Only the CombatArenaChallengeInstance clock predicate changes. Reuse the
       game's own false predicate, as also used by the base challenge class. */
    void *volatile *arena_clock = (void *volatile *)(game + 0x190fd38);
    void *show_clock = game + 0x4fae0;
    void *hide_clock = game + 0x503c0;
    if (memcmp(game + 0xe601c3, compare_time, sizeof compare_time) ||
        memcmp(game + 0xe601ce, mark_reward_due, sizeof mark_reward_due) ||
        memcmp(show_clock, "\xb0\x01\xc3", 3) || memcmp(hide_clock, "\x32\xc0\xc3", 3) ||
        *(void **)(game + 0x190f6e8) != hide_clock ||
        *(void **)(game + 0x190fd30) != game + 0xe61900 ||
        *(void **)(game + 0x190fd40) != game + 0xe61930)
        return "The game has different Arena code. Plug-in skipped.";
    if (*reward_branch == untimed_branch && *arena_clock == hide_clock)
        return "Both Arena changes are already active.";
    if (*reward_branch != original_branch || *arena_clock != show_clock)
        return "Another change overlaps the Arena rules. Plug-in skipped.";

    DWORD reward_protection, clock_protection;
    if (!VirtualProtect((void *)arena_clock, sizeof *arena_clock, PAGE_READWRITE, &clock_protection))
        return "Could not access the Arena clock rule.";
    const char *status = "Could not access the Arena reward rule.";
    if (VirtualProtect((void *)reward_branch, sizeof *reward_branch,
                       PAGE_EXECUTE_READWRITE | PAGE_TARGETS_NO_UPDATE, &reward_protection)) {
        status = "The Arena clock rule changed during startup. Plug-in skipped.";
        if (InterlockedCompareExchangePointer(arena_clock, hide_clock, show_clock) == show_clock) {
            status = "The Arena reward rule changed during startup. Plug-in skipped.";
            if (InterlockedCompareExchange16(reward_branch, untimed_branch, original_branch) == original_branch) {
                if (FlushInstructionCache(GetCurrentProcess(), (const void *)reward_branch, sizeof *reward_branch)) {
                    status = "Arena completion rewards and hidden in-fight clock enabled.";
                    goto restore_reward;
                }
                status = "Could not synchronize the Arena reward rule. Plug-in skipped.";
                if (InterlockedCompareExchange16(reward_branch, original_branch, untimed_branch) != untimed_branch ||
                    !FlushInstructionCache(GetCurrentProcess(), (const void *)reward_branch, sizeof *reward_branch))
                    status = "Could not fully restore the Arena reward rule. Restart the game.";
            }
            if (InterlockedCompareExchangePointer(arena_clock, show_clock, hide_clock) != hide_clock)
                status = "The Arena clock rule changed during recovery. Restart the game.";
        }
restore_reward:
        /* Preserve the existing control-flow guard targets on executable pages. */
        if (reward_protection & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))
            reward_protection |= PAGE_TARGETS_NO_UPDATE;
        if (!restore_protection((void *)reward_branch, sizeof *reward_branch, reward_protection))
            status = "Windows could not restore the Arena reward page protection. Restart the game.";
    }
    if (!restore_protection((void *)arena_clock, sizeof *arena_clock, clock_protection))
        status = "Windows could not restore the Arena clock page protection. Restart the game.";
    return status;
}

static const char *start_in_game(const wchar_t *path, BYTE *game)
{
    const wchar_t *name = wcsrchr(path, L'\\');
    if (lstrcmpiW(name ? name + 1 : path, L"HorizonForbiddenWest.exe") != 0)
        return "This plug-in requires Horizon Forbidden West.";
    switch (identify_game_file(path)) {
    case STOCK:
        return apply_arena_rules(game);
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
    OutputDebugStringA("[Untimed Arena Medals] ");
    OutputDebugStringA(status);
    OutputDebugStringA("\n");
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks)
        callbacks->on_win_main = on_win_main;
}
