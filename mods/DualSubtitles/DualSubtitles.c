#define MOD_LOG_NAME L"HFW-DualSubtitles.log"
#include "../GameBuild.h"
#include <MinHook.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    BYTE id[16];
    DWORD offset, length;
} Entry;

typedef struct {
    BYTE magic[4];
    DWORD count;
    Entry entries[];
} Table;

_Static_assert(sizeof(Table) == 8 && sizeof(Entry) == 24, "Unexpected UDS1 layout");
static const Table *translations;

static BOOL valid_table(const Table *table, DWORD size)
{
    if (!table || size < sizeof(Table) || memcmp(table->magic, "UDS1", 4) ||
        !table->count || table->count > (size - sizeof(Table)) / sizeof(Entry))
        return FALSE;
    size_t cursor = sizeof(Table) + table->count * sizeof(Entry);
    for (DWORD i = 0; i < table->count; ++i) {
        const Entry *entry = &table->entries[i];
        if (entry->offset != cursor || !entry->length || entry->length > UINT16_MAX ||
            entry->length > size - cursor || (i && memcmp(entry[-1].id, entry->id, 16) >= 0))
            return FALSE;
        cursor += entry->length;
    }
    return cursor == size;
}

static const Table *load_table(HMODULE module)
{
    HRSRC item = FindResourceW(module, MAKEINTRESOURCEW(201), MAKEINTRESOURCEW(10));
    if (!item) return NULL;
    HGLOBAL resource = LoadResource(module, item);
    const Table *table = resource ? LockResource(resource) : NULL;
    return valid_table(table, SizeofResource(module, item)) ? table : NULL;
}

static const Entry *lookup(const BYTE id[16])
{
    DWORD low = 0, high = translations->count;
    while (low < high) {
        DWORD mid = low + (high - low) / 2;
        const Entry *entry = &translations->entries[mid];
        int order = memcmp(id, entry->id, 16);
        if (!order) return entry;
        if (order < 0) high = mid;
        else low = mid + 1;
    }
    return NULL;
}

/* Steam 1.5.80.0. The streaming system borrows the listener for its lifetime.
   It calls slots 2, 0 and 1 before init, after load and before unload. */
typedef struct {
    int length, capacity;
    BYTE **objects;
} Group;
typedef void (*GroupEvent)(void *, const Group *);
typedef struct { const GroupEvent *events; } Listener;
typedef void (*Subscribe)(void *, const Listener *);

static BYTE *game;
static BYTE *(*construct_manager)(BYTE *);
static BYTE *(*allocate)(size_t);
static void (*release)(BYTE *);
static INIT_ONCE started = INIT_ONCE_STATIC_INIT;
static volatile LONG applied, allocation_failed;

/* The game owns a counted UTF-8 buffer. Its destructor and language reload
   both free that buffer. Never point it into the read-only DLL resource. */
static BOOL translate(BYTE *object)
{
    const Entry *entry = lookup(object + 8);
    if (!entry) return FALSE;
    const BYTE *text = (const BYTE *)translations + entry->offset;
    BYTE *old = *(BYTE **)(object + 0x20);
    WORD *length = (WORD *)(object + 0x28);
    if (old && *length == entry->length && !memcmp(old, text, *length)) return FALSE;
    BYTE *copy = allocate(entry->length);
    if (!copy) {
        if (!InterlockedExchange(&allocation_failed, 1))
            write_mod_status("Allocation failed. Kept the original text for that entry.\r\n", TRUE);
        return FALSE;
    }
    memcpy(copy, text, entry->length);
    *(BYTE **)(object + 0x20) = copy;
    *length = (WORD)entry->length;
    if (old) release(old);
    return TRUE;
}

static void after_load(void *self, const Group *group)
{
    (void)self;
    if (!group || !group->objects || group->length <= 0 || group->length > group->capacity) return;
    BOOL changed = FALSE;
    for (int i = 0; i < group->length; ++i) {
        BYTE *object = group->objects[i];
        if (object && *(const void **)object == game + 0x188ae20)
            changed |= translate(object);
    }
    if (changed && !InterlockedExchange(&applied, 1))
        write_mod_status("Applied English / French text to a loaded group.\r\n", TRUE);
}

static void ignore_group(void *self, const Group *group)
{
    (void)self;
    (void)group;
}

static BYTE *on_construct(BYTE *manager)
{
    static const GroupEvent events[] = {after_load, ignore_group, ignore_group};
    static const Listener listener = {events};
    BYTE *result = construct_manager(manager);
    BYTE *system = result ? *(BYTE **)(result + 0xab8) : NULL;
    if (!system || *(BYTE **)system != game + 0x188a970) {
        write_mod_status("Unexpected streaming system. Kept the original text.\r\n", TRUE);
        return result;
    }
    /* Register a separate listener. Weapon Ranges already uses the manager's
       own pre-init slot, and Extended Focus observes the init call itself. */
    Subscribe subscribe = *(Subscribe *)(game + 0x188a970 + 0x18);
    subscribe(system, &listener);
    write_mod_status("Listening for localized text.\r\n", TRUE);
    return result;
}

static BOOL supported_layout(BYTE *base)
{
    return !memcmp(base + 0x6abb00, "\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10", 10) &&
           !memcmp(base + 0x6abcc8, "\x48\x89\x9f\xb8\x0a\x00\x00", 7) &&
           *(BYTE **)(base + 0x188a970 + 0x18) == base + 0x69a650 &&
           *(BYTE **)(base + 0x188ae20 + 0x20) == base + 0x6bee20 &&
           !memcmp(base + 0x1e6100, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20", 10) &&
           !memcmp(base + 0x1e6380, "\x48\x8b\xd1\x48\x85\xc9\x74\x7c", 8);
}

static BOOL CALLBACK initialize(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once; (void)parameter; (void)context;
    game = supported_image();
    if (!game) return TRUE;
    if (!supported_layout(game)) {
        report("Skipped. Game functions differ or another Localizer is active.\r\n");
        return TRUE;
    }
    HMODULE module;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(uintptr_t)&initialize, &module) || !(translations = load_table(module))) {
        report("Skipped. Missing or invalid English / French table.\r\n");
        return TRUE;
    }
    allocate = (void *)(game + 0x1e6100);
    release = (void *)(game + 0x1e6380);
    void *target = game + 0x6abb00;
    MH_STATUS status = MH_Initialize();
    if (status == MH_OK || status == MH_ERROR_ALREADY_INITIALIZED)
        status = MH_CreateHook(target, (void *)on_construct, (void **)&construct_manager);
    if (status == MH_OK) {
        status = MH_EnableHook(target);
        if (status != MH_OK) MH_RemoveHook(target);
    }
    report(status == MH_OK ? "Dual Subtitles 0.1.0 ready. Waiting for the streaming manager.\r\n" :
                             "Skipped. Could not hook the streaming manager.\r\n");
    return TRUE;
}

static void start(void) { InitOnceExecuteOnce(&started, initialize, NULL, NULL); }

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
