#include "Telemetry.h"
#include <MinHook.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef BYTE *Object;
typedef uintptr_t (*MessageHandler)(Object, Object);
typedef struct { BYTE bytes[16]; } ResourceId;
typedef struct { const char *name; ResourceId focus; ResourceId catalogue; } MachineIdentity;

/* UUIDs of the additive resources, in the byte order stored in the archive. */
static const MachineIdentity machines[] = {
#include "assets/MachineIds.inc"
};
static const ResourceId mortar_effect = {{0xaf,0xe1,0x55,0xa7,0xb8,0x29,0x58,0x92,0x82,0x8c,0x82,0xe6,0xc1,0xfa,0xb1,0xdf}};
static const ResourceId sac_effect = {{0x18,0x85,0x4c,0xfe,0x1e,0xfa,0x56,0xca,0x97,0x4a,0x13,0xe3,0x88,0x08,0xb3,0xd5}};
static const ResourceId pool_effect = {{0xde,0xcc,0x3a,0x2d,0x85,0x8d,0x57,0xb8,0xa7,0xd5,0x62,0x06,0x41,0x1e,0x9c,0x48}};
static const ResourceId idle_effect = {{0xef,0xe0,0x3f,0xb9,0x36,0x94,0x5c,0xdb,0x89,0xce,0x16,0x8b,0xf8,0x80,0xf0,0x61}};

/* Stock FocusTargetComponentResource entries 34029:0 and 22527:2. */
static const ResourceId normal_focus = {{0x32,0x2f,0xca,0xea,0x6d,0x8f,0x4e,0x9b,0x96,0xf4,0x42,0x5a,0xfb,0x35,0x5e,0x27}};
static const ResourceId apex_focus = {{0x67,0x26,0x38,0xe8,0x3a,0x06,0x4a,0x4e,0xbf,0x53,0xee,0x43,0x67,0x17,0x53,0xe7}};

static _Atomic bool observing;
static SRWLOCK setup_lock = SRWLOCK_INIT;
static MessageHandler stock_init, stock_die, stock_effect, stock_scan;
static Object focus_type;
static Object (*find_component)(Object, Object);
static BYTE (*is_collectable_unlocked)(const ResourceId *);

static Object pointer_at(Object object, size_t offset)
{
    Object value;
    memcpy(&value, object + offset, sizeof value);
    return value;
}

/* EntityComponent.Resource and RTTIRefObject.ObjectUUID. The component
   and its resource belong to this callback only. */
static const MachineIdentity *machine_identity(Object component)
{
    Object resource = component ? pointer_at(component, 0x30) : NULL;
    if (resource)
        for (size_t i = 0; i < ARRAYSIZE(machines); ++i)
            if (!memcmp(resource + 8, &machines[i].focus, sizeof(ResourceId))) return &machines[i];
    return NULL;
}

static void format_entity_id(Object entity, char text[33])
{
    static const char digits[] = "0123456789abcdef";
    if (!entity) {
        memcpy(text, "unknown", sizeof "unknown");
        return;
    }
    for (unsigned i = 0; i < 16; ++i) {
        BYTE value = entity[8 + i];
        text[i * 2] = digits[value >> 4];
        text[i * 2 + 1] = digits[value & 15];
    }
    text[32] = 0;
}

static uintptr_t focus_event(Object component, Object message, MessageHandler stock, const char *event)
{
    const MachineIdentity *machine = observing ? machine_identity(component) : NULL;
    if (!machine) return stock(component, message);
    char entity_id[33];
    format_entity_id(pointer_at(component, 0x48), entity_id);
    uintptr_t result = stock(component, message);
    pws_log("%s %s (entity %s).", machine->name, event, entity_id);
    return result;
}

static uintptr_t on_init(Object component, Object message)
{
    return focus_event(component, message, stock_init, "spawned");
}

static uintptr_t on_die(Object component, Object message)
{
    return focus_event(component, message, stock_die, "received its death event");
}

static uintptr_t on_effect(Object component, Object message)
{
    const char *event = NULL;
    if (observing) {
        Object resource = pointer_at(component, 0x30);
        if (resource) {
            const BYTE *id = resource + 8;
            if (!memcmp(id, &mortar_effect, sizeof mortar_effect)) event = "mortar impact";
            else if (!memcmp(id, &sac_effect, sizeof sac_effect)) event = "gullet rupture";
            else if (!memcmp(id, &pool_effect, sizeof pool_effect)) event = "lingering pool";
            else if (!memcmp(id, &idle_effect, sizeof idle_effect)) event = "intact gullet idle";
        }
    }
    uintptr_t result = stock_effect(component, message);
    if (event) pws_log("Purgewater Snapmaw %s effect initialized.", event);
    return result;
}

static uintptr_t on_scan(Object system, Object message)
{
    if (!observing || !message || !message[0x38])
        return stock_scan(system, message);
    /* The stock QuestSystem handler uses its non-null entity anchor at +0x18
       during dispatch. The containing Entity starts 0x20 bytes before it. */
    Object anchor = pointer_at(message, 0x18);
    if (!anchor) return stock_scan(system, message);
    Object entity = anchor - 0x20;
    Object focus = find_component(entity + 0xa0, focus_type);
    Object resource = focus ? pointer_at(focus, 0x30) : NULL;
    const MachineIdentity *machine = machine_identity(focus);
    const char *name = machine ? machine->name : NULL;
    if (!machine && resource) {
        const BYTE *id = resource + 8;
        if (!memcmp(id, &normal_focus, sizeof normal_focus)) name = "Standard Snapmaw";
        else if (!memcmp(id, &apex_focus, sizeof apex_focus)) name = "Apex Snapmaw";
    }
    char entity_id[33];
    if (name) format_entity_id(entity, entity_id);
    uintptr_t result = stock_scan(system, message);
    /* Native IsCollectableUnlocked resolves the catalogue entry's fact in
       its own context. A later completed scan can sample it after a reload. */
    const MachineIdentity *tracked = machine ? machine : &machines[0];
    const char *status = is_collectable_unlocked(&tracked->catalogue) ? "unlocked" : "not reported unlocked";
    if (name) pws_log("%s scan completed (entity %s). %s Notebook %s.", name, entity_id, tracked->name, status);
    else pws_log("Completed another Focus scan. %s Notebook %s.", tracked->name, status);
    return result;
}

static BOOL enable_for_image(BYTE *image)
{
    if (!image || image != (BYTE *)GetModuleHandleW(NULL)) return FALSE;
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)image;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return FALSE;
    const IMAGE_NT_HEADERS64 *nt = (const IMAGE_NT_HEADERS64 *)(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt->FileHeader.TimeDateStamp != 0x667b1777 || nt->OptionalHeader.SizeOfImage != 0x949f000) {
        pws_log("Event logging skipped. The executable differs from Steam 1.5.80.0.");
        return FALSE;
    }

    struct Hook {
        DWORD rva;
        const char *head;
        MessageHandler replacement;
        MessageHandler *original;
    };
    static const struct Hook hooks[] = {
        {0x10846a0, "\x48\x8b\xc4\x53\x48\x83\xec\x70\x48\x89\x70\x18", on_init, &stock_init},
        {0x10942f0, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x48\x8d", on_die, &stock_die},
        {0x9e8140,  "\x48\x8b\xc4\x53\x57\x48\x81\xec\xd8\x00\x00\x00", on_effect, &stock_effect},
        {0x14115e0, "\x40\x57\x48\x83\xec\x40\x80\x7a\x38\x00\x48\x8b", on_scan, &stock_scan},
    };
    for (size_t i = 0; i < ARRAYSIZE(hooks); ++i) {
        if (memcmp(image + hooks[i].rva, hooks[i].head, 12)) {
            pws_log("Event logging skipped. Native handler differs at RVA 0x%lx.", (unsigned long)hooks[i].rva);
            return FALSE;
        }
    }
    if (memcmp(image + 0x8fa230, "\x48\x89\x5c\x24\x08\x4c\x8b\x49\x18\x4c\x8b\xd9", 12) ||
        memcmp(image + 0xe68a90, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x48\x8b", 12)) {
        pws_log("Event logging skipped. The component or Notebook query differs.");
        return FALSE;
    }
    focus_type = image + 0x21c0020;
    find_component = (void *)(image + 0x8fa230);
    is_collectable_unlocked = (void *)(image + 0xe68a90);
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
        pws_log("Event logging unavailable. MinHook initialization returned %d.", (int)status);
        return FALSE;
    }
    size_t created = 0;
    while (created < ARRAYSIZE(hooks)) {
        const struct Hook *h = &hooks[created];
        status = MH_CreateHook(image + h->rva, (void *)h->replacement, (void **)h->original);
        if (status != MH_OK) break;
        ++created;
    }
    if (created == ARRAYSIZE(hooks)) {
        for (size_t i = 0; i < created; ++i) {
            status = MH_EnableHook(image + hooks[i].rva);
            if (status != MH_OK) break;
        }
    }
    if (status != MH_OK) {
        while (created) MH_RemoveHook(image + hooks[--created].rva);
        pws_log("Event logging unavailable. MinHook setup returned %d.", (int)status);
        return FALSE;
    }
    observing = true;
    pws_log("Event logging enabled for variant spawns, deaths, effects, Focus scans and Notebook readback.");
    return TRUE;
}

BOOL pws_enable_telemetry(BYTE *verified_image)
{
    AcquireSRWLockExclusive(&setup_lock);
    BOOL ok = observing || enable_for_image(verified_image);
    ReleaseSRWLockExclusive(&setup_lock);
    return ok;
}
