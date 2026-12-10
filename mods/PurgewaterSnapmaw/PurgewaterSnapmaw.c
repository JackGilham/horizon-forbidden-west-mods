#include "../GameBuild.h"
#include "Assets.h"
#include "Telemetry.h"
#include <MinHook.h>
#include <intrin.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdbool.h>

#define PWS_CACHE "pws15"

static BYTE *game;
static wchar_t private_dir[4096];
static SRWLOCK journal_lock = SRWLOCK_INIT;
static INIT_ONCE start_once = INIT_ONCE_STATIC_INIT;
typedef struct { const char *text; DWORD hash; DWORD padding; } Filename;
static BYTE (*read_core)(Filename *, void *);
static void (*make_name)(Filename *, const char *);
static void (*release_string)(void *);
static void (*set_string)(const char **, const char *, int);
static BYTE (*resolve_path)(const char **, const char **);
static void (*read_group_batch)(BYTE *);
enum { WATCH_STARTUP = 1, WATCH_SITE = 2 };
static _Atomic unsigned pending_groups;

void pws_log(const char *format, ...)
{
    char message[448], line[544];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof message, format, args);
    va_end(args);
    SYSTEMTIME t;
    GetSystemTime(&t);
    int n = snprintf(line, sizeof line, "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ pid=%lu %s\r\n",
                     t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
                     GetCurrentProcessId(), message);
    if (n <= 0 || (size_t)n >= sizeof line) return;
    wchar_t path[MAX_PATH];
    DWORD length = GetTempPathW(ARRAYSIZE(path), path);
    static const wchar_t name[] = L"PurgewaterSnapmaw.log";
    if (!length || length + ARRAYSIZE(name) > ARRAYSIZE(path)) return;
    memcpy(path + length, name, sizeof name);
    AcquireSRWLockExclusive(&journal_lock);
    HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(file, line, (DWORD)n, &written, NULL);
        CloseHandle(file);
    }
    ReleaseSRWLockExclusive(&journal_lock);
}

/* The native physical open terminates startup on a missing file. Compare
 * file identities through the game's own cache mount, then keep read handles
 * until process exit so the files survive the later DirectStorage mount. */
static BOOL CALLBACK pin_private_files(PINIT_ONCE once, PVOID unused, PVOID *context)
{
    (void)once; (void)unused; (void)context;
    static const struct { const char *path; const wchar_t *file; } names[] = {
        {"cache:package/" PWS_CACHE "/field_graph.core", L"field_graph.core"},
        {"cache:package/" PWS_CACHE "/links.stream", L"links.stream"},
        {"cache:package/" PWS_CACHE "/package.00.00.core", L"package.00.00.core"},
        {"cache:package/" PWS_CACHE "/" PWS_SNAPMAW_STREAM, PWS_WIDEN(PWS_SNAPMAW_STREAM)},
        {"cache:package/" PWS_CACHE "/" PWS_WIDEMAW_STREAM, PWS_WIDEN(PWS_WIDEMAW_STREAM)}
    };
    HANDLE held[ARRAYSIZE(names)];
    size_t count = 0;
    const char *prefix = *(const char **)(game + 0x234e930);
    if (!prefix || strcmp(prefix, "cache:")) return FALSE;
    for (size_t i = 0; i < ARRAYSIZE(names); ++i) {
        wchar_t physical[MAX_PATH], expected[4096];
        const char *input = NULL, *output = NULL;
        set_string(&input, names[i].path, (int)strlen(names[i].path));
        set_string(&output, "", 0);
        BOOL resolved = resolve_path(&input, &output) && output &&
                        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, output, -1, physical, ARRAYSIZE(physical));
        release_string(&output);
        release_string(&input);
        if (!resolved || swprintf(expected, ARRAYSIZE(expected), L"%ls\\%ls", private_dir, names[i].file) <= 0) break;
        HANDLE actual = CreateFileW(physical, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (actual == INVALID_HANDLE_VALUE) break;
        HANDLE wanted = CreateFileW(expected, FILE_READ_ATTRIBUTES, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        BY_HANDLE_FILE_INFORMATION a, b;
        BOOL same = wanted != INVALID_HANDLE_VALUE && GetFileInformationByHandle(actual, &a) &&
                    GetFileInformationByHandle(wanted, &b) && a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
                    a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
        if (wanted != INVALID_HANDLE_VALUE) CloseHandle(wanted);
        if (!same) { CloseHandle(actual); break; }
        held[count++] = actual;
    }
    if (count == ARRAYSIZE(names)) return TRUE;
    while (count) CloseHandle(held[--count]);
    return FALSE;
}

/* The worker consumes 0x68-byte requests. Claim each milestone only once,
 * then record completion after the worker returns from that same batch. */
static void observe_groups(BYTE *manager)
{
    unsigned pending = atomic_load(&pending_groups);
    unsigned found = 0;
    if (pending) {
        int count = *(const int *)(manager + 0x150250);
        const BYTE *entry = *(const BYTE *const *)(manager + 0x150258);
        for (int i = 0; entry && i < count && found != pending; ++i, entry += 0x68) {
            const DWORD *group = *(const DWORD *const *)entry;
            if (!group) continue;
            if (*group == 1) found |= pending & WATCH_STARTUP;
            if (*group == 87605) found |= pending & WATCH_SITE;
        }
        if (found) found &= atomic_fetch_and(&pending_groups, ~found);
    }
    if (found & WATCH_STARTUP) pws_log("Streaming batch containing startup group 1 entered native deserialization.");
    if (found & WATCH_SITE) pws_log("Streaming batch containing the Isle of Spires Snapmaw site (87605) entered native deserialization.");
    read_group_batch(manager);
    if (found & WATCH_STARTUP) pws_log("Streaming batch containing startup group 1 completed native deserialization.");
    if (found & WATCH_SITE) pws_log("Streaming batch containing the Isle of Spires Snapmaw site (87605) completed native deserialization.");
}

/* This two-argument native reader opens a .core by its extensionless name.
 * Only the streaming manager's initial graph request may use our private file. */
static BYTE load_graph(Filename *stock, void *result)
{
    if (__builtin_return_address(0) != game + 0x69a19b) return read_core(stock, result);
    if (!stock || !stock->text || strcmp(stock->text, "package/streaming_graph")) {
        pws_log("The streaming manager requested a different graph (%s). Keeping its selection.",
                stock && stock->text ? stock->text : "unknown");
        return read_core(stock, result);
    }
    BYTE **tls = (BYTE **)(uintptr_t)__readgsqword(0x58);
    if (!tls || !tls[0] || *(void **)(tls[0] + 0x19f0)) {
        pws_log("Graph requested in a buffered resource batch; retaining the stock graph.");
        return read_core(stock, result);
    }
    static INIT_ONCE pinned = INIT_ONCE_STATIC_INIT;
    if (!InitOnceExecuteOnce(&pinned, pin_private_files, NULL, NULL)) {
        pws_log("The game's active cache does not resolve every verified private file. Using the stock graph.");
        return read_core(stock, result);
    }
    Filename alternate = {0};
    make_name(&alternate, "package/" PWS_CACHE "/field_graph");
    pws_log("Streaming manager requested its graph. Opening package/" PWS_CACHE "/field_graph.core.");
    BYTE ok = read_core(&alternate, result);
    release_string(&alternate);
    /* Empty input can produce a successful return without any decoded roots. */
    if (ok && *(const int *)((const BYTE *)result + 0x10) > 0) {
        atomic_store(&pending_groups, WATCH_STARTUP | WATCH_SITE);
        pws_log("Private streaming graph decoded by the game.");
        return ok;
    }
    pws_log("Private graph yielded no roots. Retrying the stock graph.");
    return read_core(stock, result);
}

static BOOL CALLBACK initialize(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once; (void)parameter; (void)context;
    wchar_t path[4096], stock[4096];
    DWORD length = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    if (!length || length >= ARRAYSIZE(path)) return TRUE;
    wchar_t *slash = wcsrchr(path, L'\\');
    if (!slash || lstrcmpiW(slash + 1, L"HorizonForbiddenWest.exe")) return TRUE;
    pws_log("Purgewater Snapmaw 0.2.7 session started.");
    game = supported_image();
    if (!game) { pws_log("Unsupported executable. Prototype inactive."); return TRUE; }
    *slash = 0;
    HMODULE self;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(uintptr_t)&initialize, &self) ||
        swprintf(stock, ARRAYSIZE(stock), L"%ls\\LocalCacheWinGame\\package", path) <= 0 ||
        swprintf(private_dir, ARRAYSIZE(private_dir), L"%ls\\" PWS_WIDEN(PWS_CACHE), stock) <= 0 ||
        !pws_prepare(self, stock, private_dir)) {
        pws_log("Private cache verification failed. Prototype inactive.");
        return TRUE;
    }
    const BYTE reader_head[] = {0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57};
    const BYTE call[] = {0xe8,0xa5,0x77,0xc3,0xff};
    const BYTE ctor[] = {0x40,0x55,0x41,0x55,0x41,0x57};
    const BYTE dtor[] = {0x40,0x53,0x48,0x83,0xec,0x20};
    if (memcmp(game + 0x2d1940, reader_head, sizeof reader_head) || memcmp(game + 0x69a196, call, sizeof call) ||
        memcmp(game + 0x2cc5d0, ctor, sizeof ctor) || memcmp(game + 0x107850, dtor, sizeof dtor) ||
        memcmp(game + 0x108010, "\x48\x89\x5c\x24\x08", 5) ||
        memcmp(game + 0x126540, "\x4c\x89\x44\x24\x18", 5)) {
        pws_log("Graph reader signature differs. Prototype inactive.");
        return TRUE;
    }
    make_name = (void *)(game + 0x2cc5d0);
    release_string = (void *)(game + 0x107850);
    set_string = (void *)(game + 0x108010);
    resolve_path = (void *)(game + 0x126540);
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
        pws_log("Graph hook initialization failed (%d).", status);
        return TRUE;
    }
    void *target = game + 0x2d1940;
    status = MH_CreateHook(target, (void *)load_graph, (void **)&read_core);
    if (status == MH_OK) {
        status = MH_EnableHook(target);
        if (status != MH_OK) MH_RemoveHook(target);
    }
    if (status != MH_OK) { pws_log("Graph reader hook unavailable (%d).", status); return TRUE; }
    pws_log("Verified both stock indexes and the private cache. Graph hook ready.");
    void *worker = game + 0x69db30;
    const BYTE worker_head[] = {0x48,0x89,0x4c,0x24,0x08,0x55,0x53,0x56,0x57,0x41,0x55,0x41,0x56};
    BOOL tracing = FALSE;
    if (!memcmp(worker, worker_head, sizeof worker_head) &&
        MH_CreateHook(worker, (void *)observe_groups, (void **)&read_group_batch) == MH_OK) {
        tracing = MH_EnableHook(worker) == MH_OK;
        if (!tracing) MH_RemoveHook(worker);
    }
    if (!tracing) pws_log("Startup and Snapmaw site streaming diagnostics unavailable.");
    if (!pws_enable_telemetry(game)) pws_log("Encounter diagnostics unavailable in this session.");
    return TRUE;
}

static void start(void) { InitOnceExecuteOnce(&start_once, initialize, NULL, NULL); }

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
