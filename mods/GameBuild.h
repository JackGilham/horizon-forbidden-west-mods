#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <string.h>
#include <wchar.h>

/* DecimaLoader's first callback runs once before the game's WinMain. */
struct LoaderCallbacks {
    void (*on_win_main)(void);
    void (*before_type)(void *);
    void (*after_type)(void *);
    void (*before_all_types)(void);
    void (*after_all_types)(void);
};
_Static_assert(sizeof(struct LoaderCallbacks) == 40, "Requires the x64 loader.");

static BOOL supported_game(const wchar_t *path)
{
    /* Steam 1.5.80.0, original and with the separate legacy Arena installer. */
    static const BYTE original[32] = {
        0x9c,0xec,0x66,0x26,0xab,0x60,0x05,0x9d,0x18,0x6e,0xdb,0xac,0xca,0x4c,0xe6,0x67,
        0x57,0x3e,0x8b,0x28,0xc9,0x16,0xfc,0xa1,0xe0,0x70,0x72,0x00,0x20,0x55,0x42,0x9e
    };
    static const BYTE legacy_arena[32] = {
        0xd4,0x3f,0xbe,0x90,0xae,0x8d,0xed,0x9b,0xda,0x81,0x6e,0x24,0xc7,0xe7,0xa8,0xab,
        0xb7,0xfa,0xd6,0x56,0xbd,0x19,0x02,0x4c,0x56,0x22,0x6b,0xf3,0xb7,0xbe,0x2f,0x69
    };
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    LARGE_INTEGER size;
    HANDLE mapping = NULL;
    const BYTE *view = NULL;
    BOOL supported = FALSE;
    if (GetFileSizeEx(file, &size) && size.QuadPart == 45978232)
        mapping = CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL);
    if (mapping)
        view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    if (view) {
        BYTE digest[32];
        DWORD length = sizeof digest;
        if (CryptHashCertificate2(L"SHA256", 0, NULL, view, size.LowPart, digest, &length)
            && length == sizeof digest)
            supported = !memcmp(digest, original, sizeof digest) ||
                        !memcmp(digest, legacy_arena, sizeof digest);
        UnmapViewOfFile(view);
    }
    if (mapping)
        CloseHandle(mapping);
    CloseHandle(file);
    return supported;
}

#ifdef MOD_LOG_NAME
static void write_mod_status(const char *status, BOOL append)
{
    OutputDebugStringA(status);
    wchar_t path[MAX_PATH];
    DWORD length = GetTempPathW(MAX_PATH, path);
    static const wchar_t name[] = MOD_LOG_NAME;
    if (!length || length >= MAX_PATH || length + sizeof name / sizeof *name > MAX_PATH)
        return;
    memcpy(path + length, name, sizeof name);
    HANDLE log = CreateFileW(path, append ? FILE_APPEND_DATA : GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, append ? OPEN_ALWAYS : CREATE_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, NULL);
    if (log != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(log, status, (DWORD)strlen(status), &written, NULL);
        CloseHandle(log);
    }
}
static void report(const char *status)
{
    write_mod_status(status, FALSE);
}
#endif

static const wchar_t *game_executable_path(void)
{
    static wchar_t path[32768];
    DWORD length = GetModuleFileNameW(NULL, path, (DWORD)(sizeof path / sizeof *path));
    if (!length || length >= sizeof path / sizeof *path)
        return NULL;
    const wchar_t *name = wcsrchr(path, L'\\');
    if (lstrcmpiW(name ? name + 1 : path, L"HorizonForbiddenWest.exe"))
        return NULL;
    return path;
}

static inline BYTE *supported_image(void)
{
    const wchar_t *path = game_executable_path();
    if (!path) return NULL;
    if (!supported_game(path)) {
#ifdef MOD_LOG_NAME
        report("Skipped: expected Steam 1.5.80.0 (original or legacy Untimed Arena Medals).");
#endif
        return NULL;
    }
    return (BYTE *)GetModuleHandleW(NULL);
}
