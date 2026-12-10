#include "Spawning.h"
#include "Catalogue.h"
#include <MinHook.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    double position[3];
    float basis[3][3];
    uint32_t padding;
} Placement;
_Static_assert(sizeof(Placement) == 64 && offsetof(Placement, basis) == 24, "WorldTransform ABI");

typedef struct { const char *text; uint32_t index, padding; } AssetPath;
typedef struct { int count, capacity; BYTE **objects; } Group;
typedef void (*GroupEvent)(void *, const Group *);
typedef void (*RegisterRoot)(BYTE *, BYTE **, const AssetPath *, const BYTE *);
typedef void (*ResolveRoot)(BYTE *, BYTE **, BYTE);
typedef bool (*Raycast)(const double *, const double *, int, const BYTE *, bool, BYTE, int,
                        double *, float *, float *, BYTE **, void **, uint32_t *, uint32_t *);

typedef struct {
    const MachineLabEntry *entry;
    BYTE *resident, *owner;
} Setup;

static struct {
    BYTE *game, *actor, *world, *manager;
    Setup *selected;
    BYTE *point, *last;
    /* Native registrations keep the address of their StreamingRef. A successful
       spawn takes ownership of its original slot without moving the proxy. */
    BYTE *tickets[2], **ticket, **last_ticket;
    BYTE entity_id[16];
    ULONGLONG deadline, next_check;
    Placement target;
    double anchor[3];
    unsigned world_revision;
    enum { IDLE, LOADING, SPAWNING, REMOVING } phase;
    bool ready;
    const char *status;
} lab;

static SRWLOCK resident_lock = SRWLOCK_INIT;
static Setup setups[MACHINE_LAB_COUNT];
static GroupEvent stock_loaded, stock_unloading;
static HRESULT (WINAPI *make_guid)(GUID *);
static BYTE *(*create_object)(BYTE *);
static void (*release_object)(BYTE *);
static void (*set_transform)(BYTE *, const Placement *);
static void (*spawn_point)(BYTE *), (*despawn_point)(BYTE *);
static BYTE *(*find_entity)(BYTE *);
static void (*clear_ticket)(BYTE **);
static void (*set_string)(const char **, const char *, int);
static void (*release_string)(const char **);
static Raycast raycast;

static int compare_entries(const void *a, const void *b)
{
    return memcmp(((const Setup *)a)->entry->setup_uuid,
                  ((const Setup *)b)->entry->setup_uuid, 16);
}

static int compare_key(const void *id, const void *item)
{
    return memcmp(id, ((const Setup *)item)->entry->setup_uuid, 16);
}

static Setup *lookup(const BYTE *id)
{
    return bsearch(id, setups, MACHINE_LAB_COUNT, sizeof *setups, compare_key);
}

/* Stream callbacks borrow the whole group. Cache only actual SpawnSetup objects
   in the machine catalogue, and forget them before the engine unloads the group. */
static void observe(BYTE *manager, const Group *group, bool loading)
{
    if (!group || !group->objects || group->count < 1 || group->count > group->capacity) return;
    for (int i = 0; i < group->count; ++i) {
        BYTE *obj = group->objects[i];
        if (!obj || *(BYTE **)obj != lab.game + 0x19a3760) continue;
        Setup *row = lookup(obj + 8);
        if (!row) continue;
        AcquireSRWLockExclusive(&resident_lock);
        if (loading && manager == *(BYTE **)(lab.game + 0x8982a88)) {
            row->owner = manager;
            row->resident = obj;
        } else if (!loading && row->resident == obj && row->owner == manager) {
            row->resident = NULL;
            row->owner = NULL;
        }
        ReleaseSRWLockExclusive(&resident_lock);
    }
}

static void group_loaded(void *events, const Group *group)
{
    stock_loaded(events, group);
    /* StreamingManager's constructor installs its Events vtable at this + 8. */
    observe((BYTE *)events - 8, group, true);
}

static void group_unloading(void *events, const Group *group)
{
    observe((BYTE *)events - 8, group, false);
    stock_unloading(events, group);
}

bool ml_spawn_init(BYTE *game)
{
    if (lab.ready) return true;
    if (!game || game[0x2123c44] != 4 ||
        *(BYTE **)(game + 0x19a3760) != game + 0xe8cf90 ||
        *(BYTE **)(game + 0x188a870) != game + 0x6ae940 ||
        *(BYTE **)(game + 0x188a878) != game + 0x6ae980 ||
        memcmp(game + 0x6ae940, "\x40\x53\x48\x83\xec\x20\x48\x8b\xc2", 9) ||
        memcmp(game + 0x6ae980, "\x40\x53\x48\x83\xec\x20\x48\x8b\xc2", 9) ||
        memcmp(game + 0xac8210, "\x48\x85\xc9\x74\x43\x53", 6) ||
        memcmp(game + 0xac81e0, "\x48\x85\xc9\x74\x1e\x80", 6) ||
        memcmp(game + 0xabf620, "\x40\x55\x48\x8d\x6c\x24\xa9", 7) ||
        memcmp(game + 0xa8d590, "\x4c\x8b\xdc\x49\x89\x5b\x10", 7)) return false;
    HMODULE ole = GetModuleHandleW(L"ole32.dll");
    if (!ole) return false;
    make_guid = (void *)GetProcAddress(ole, "CoCreateGuid");
    if (!make_guid) return false;
    lab.game = game;
    create_object = (void *)(game + 0x2034a0);
    release_object = (void *)(game + 0x2084c0);
    set_transform = (void *)(game + 0x6fc3a0);
    spawn_point = (void *)(game + 0xac8210);
    despawn_point = (void *)(game + 0xac81e0);
    find_entity = (void *)(game + 0xabf620);
    clear_ticket = (void *)(game + 0x6aec50);
    set_string = (void *)(game + 0x108010);
    release_string = (void *)(game + 0x107850);
    raycast = (void *)(game + 0xa8d590);
    for (size_t i = 0; i < MACHINE_LAB_COUNT; ++i) setups[i].entry = &machine_lab_catalogue[i];
    qsort(setups, MACHINE_LAB_COUNT, sizeof *setups, compare_entries);
    BYTE *load = game + 0x6ae940, *unload = game + 0x6ae980;
    if (MH_CreateHook(load, (void *)group_loaded, (void **)&stock_loaded) != MH_OK) return false;
    if (MH_CreateHook(unload, (void *)group_unloading, (void **)&stock_unloading) != MH_OK) {
        MH_RemoveHook(load);
        return false;
    }
    /* Subscribe to removals before publishing any borrowed pointers. */
    if (MH_EnableHook(unload) != MH_OK || MH_EnableHook(load) != MH_OK) {
        MH_RemoveHook(load);
        MH_RemoveHook(unload);
        return false;
    }
    lab.ready = true;
    lab.status = "Ready.";
    return true;
}

static void drop(BYTE **slot)
{
    BYTE *owned = *slot;
    *slot = NULL;
    if (owned) release_object(owned);
}

static void unpin(BYTE ***owner)
{
    BYTE **ticket = *owner;
    if (ticket && *ticket) {
        /* A streaming reference is bound to the manager that registered it.
           Never dispatch through a retired manager after a world shutdown. */
        if (lab.manager && lab.manager == *(BYTE **)(lab.game + 0x8982a88))
            clear_ticket(ticket);
        *ticket = NULL;
    }
    *owner = NULL;
}

static void forget_last(void)
{
    drop(&lab.last);
    unpin(&lab.last_ticket);
}

static void finish(const char *status)
{
    drop(&lab.point);
    unpin(&lab.ticket);
    lab.selected = NULL;
    lab.phase = IDLE;
    lab.status = status;
}

static bool get_placement(BYTE *actor, Placement *target, double anchor[3]);

bool ml_spawn_request(const BYTE id[16], const BYTE root[16])
{
    if (!lab.ready || !lab.actor || !lab.world || !lab.manager || lab.phase != IDLE || !id || !root)
        return false;
    Setup *row = lookup(id);
    if (!row || memcmp(row->entry->root_uuid, root, 16)) return false;
    if (!get_placement(lab.actor, &lab.target, lab.anchor)) {
        lab.status = "No ground found 30 m ahead. Face open ground and try again.";
        return false;
    }
    void **methods = *(void ***)lab.manager;
    AssetPath path = { .index = UINT32_MAX };
    lab.ticket = lab.last_ticket == &lab.tickets[0] ? &lab.tickets[1] : &lab.tickets[0];
    set_string(&path.text, "", 0);
    ((RegisterRoot)methods[2])(lab.manager, lab.ticket, &path, row->entry->root_uuid);
    release_string(&path.text);
    if (!*lab.ticket) {
        finish("The game could not register the selected machine's stream root.");
        return false;
    }
    ((ResolveRoot)methods[8])(lab.manager, lab.ticket, 5);
    lab.selected = row;
    lab.phase = LOADING;
    lab.deadline = GetTickCount64() + 30000;
    lab.next_check = 0;
    lab.status = "Streaming the selected machine.";
    return true;
}

static Placement actor_transform(BYTE *actor)
{
    Placement current;
    CRITICAL_SECTION *access = (void *)(actor + 0x298);
    EnterCriticalSection(access);
    memcpy(&current, actor + 0xd8, sizeof current);
    LeaveCriticalSection(access);
    return current;
}

static bool get_placement(BYTE *actor, Placement *target, double anchor[3])
{
    Placement current = actor_transform(actor);
    memcpy(anchor, current.position, sizeof current.position);
    double x = current.basis[1][0], y = current.basis[1][1], length = hypot(x, y);
    if (!isfinite(length) || length < 0.001) return false;
    x /= length;
    y /= length;
    *target = (Placement){.basis = {{(float)y, (float)-x, 0}, {(float)x, (float)y, 0}, {0, 0, 1}}};
    double top[3] = {current.position[0] + 30 * x, current.position[1] + 30 * y, current.position[2] + 35};
    double bottom[3] = {top[0], top[1], current.position[2] - 80};
    if (!isfinite(top[0]) || !isfinite(top[1]) || !isfinite(top[2])) return false;
    float normal[4], fraction;
    uint32_t part, material;
    BYTE *hit_actor;
    void *body;
    if (!raycast(top, bottom, 47, actor, false, 0, 0, target->position, normal, &fraction,
                 &hit_actor, &body, &part, &material) || !isfinite(target->position[2])) return false;
    target->position[0] = top[0];
    target->position[1] = top[1];
    target->position[2] += 0.25;
    return true;
}

static void submit(BYTE *setup)
{
    GUID id;
    if (FAILED(make_guid(&id)) || !(lab.point = create_object(lab.game + 0x2123c40))) {
        release_object(setup);
        finish("The game could not create a test spawnpoint.");
        return;
    }
    InterlockedIncrement((LONG *)(lab.point + 0x18));
    memcpy(lab.point + 8, &id, 16);
    lab.point[0x88] = 0; /* FactsArePersistent */
    lab.point[0x89] = 0; /* AutoSpawn */
    set_transform(lab.point, &lab.target);
    /* Move our acquired Ref into Spawnpoint.SpawnSetup. */
    drop((BYTE **)(lab.point + 0x150));
    *(BYTE **)(lab.point + 0x150) = setup;
    spawn_point(lab.point);
    lab.phase = SPAWNING;
    lab.deadline = GetTickCount64() + 20000;
    lab.status = "Waiting for the game to create the machine.";
}

static BYTE *resolved_setup(void)
{
    BYTE *proxy = *lab.ticket;
    if (!proxy || !(*(uint64_t *)(proxy + 8) & (UINT64_C(1) << 59))) return NULL;
    BYTE *location = *(BYTE **)proxy;
    if (!location || !*(BYTE **)(location + 0x20) ||
        memcmp(location + 0x10, lab.selected->entry->root_uuid, 16)) return NULL;
    BYTE *root_object = *(BYTE **)(location + 0x20);
    if (memcmp(root_object + 8, lab.selected->entry->root_uuid, 16)) return NULL;
    if (*(BYTE **)root_object == lab.game + 0x19a3760 &&
        !memcmp(root_object + 8, lab.selected->entry->setup_uuid, 16)) {
        InterlockedIncrement((LONG *)(root_object + 0x18));
        return root_object;
    }
    AcquireSRWLockShared(&resident_lock);
    BYTE *setup = lab.selected->owner == lab.manager ? lab.selected->resident : NULL;
    if (setup) InterlockedIncrement((LONG *)(setup + 0x18));
    ReleaseSRWLockShared(&resident_lock);
    return setup;
}

static BYTE *last_entity(void)
{
    BYTE *entity = lab.last ? find_entity(lab.last) : NULL;
    return entity && !memcmp(entity + 8, lab.entity_id, 16) ? entity : NULL;
}

void ml_spawn_tick(BYTE *actor)
{
    if (!lab.ready) return;
    BYTE *world = *(BYTE **)(lab.game + 0x8982c40);
    BYTE *manager = *(BYTE **)(lab.game + 0x8982a88);
    if (manager != lab.manager) {
        AcquireSRWLockExclusive(&resident_lock);
        for (size_t i = 0; i < MACHINE_LAB_COUNT; ++i) {
            if (setups[i].owner != manager) {
                setups[i].resident = NULL;
                setups[i].owner = NULL;
            }
        }
        ReleaseSRWLockExclusive(&resident_lock);
    }
    if (actor != lab.actor || world != lab.world || manager != lab.manager) {
        ++lab.world_revision;
        if (lab.phase != IDLE || lab.last) {
            finish("The world changed. Test spawn selection cleared.");
            forget_last();
        }
        lab.actor = actor;
        lab.world = world;
        lab.manager = manager;
    }
    if (!actor || !world || !manager) return;
    ULONGLONG now = GetTickCount64();
    if (now < lab.next_check) return;
    lab.next_check = now + (lab.phase == IDLE ? 500 : 100);
    if (lab.phase == IDLE || lab.phase == REMOVING) {
        if (lab.last && !last_entity()) {
            forget_last();
            finish(lab.phase == REMOVING ? "Last test machine removed." : "Last test machine left the world.");
        } else if (lab.phase == REMOVING && now >= lab.deadline) {
            finish("The game still has the test machine. Removal can be retried.");
        }
        return;
    }
    Placement current = actor_transform(actor);
    double x = current.position[0] - lab.anchor[0];
    double y = current.position[1] - lab.anchor[1];
    double z = current.position[2] - lab.anchor[2];
    if (!(x * x + y * y + z * z <= 30.0 * 30.0)) {
        if (lab.point) despawn_point(lab.point);
        finish("Spawn cancelled. Aloy left the 30 m test area.");
        return;
    }
    if (lab.phase == LOADING) {
        BYTE *setup = resolved_setup();
        if (setup) submit(setup);
        else if (now >= lab.deadline) finish("Exact machine setup unavailable. Verify the selected variant is installed.");
        return;
    }
    BYTE *entity = find_entity(lab.point);
    if (entity) {
        forget_last();
        lab.last = lab.point;
        lab.point = NULL;
        lab.last_ticket = lab.ticket;
        lab.ticket = NULL;
        memcpy(lab.entity_id, entity + 8, 16);
        finish("Test machine spawned 30 m ahead.");
    } else if (now >= lab.deadline) {
        despawn_point(lab.point);
        finish("The game did not create the test machine before timeout.");
    }
}

bool ml_remove_last(void)
{
    if (!ml_spawn_can_remove()) return false;
    if (!last_entity()) {
        forget_last();
        finish("Last test machine is no longer in the world.");
        return false;
    }
    despawn_point(lab.last);
    lab.phase = REMOVING;
    lab.next_check = 0;
    lab.deadline = GetTickCount64() + 10000;
    lab.status = "Waiting for the game to remove the last test machine.";
    return true;
}

bool ml_spawn_can_remove(void) { return lab.last && lab.phase == IDLE; }
bool ml_spawn_busy(void) { return lab.phase != IDLE; }
bool ml_spawn_available(void) { return lab.ready && lab.actor && lab.world && lab.manager && !ml_spawn_busy(); }
unsigned ml_spawn_world_revision(void) { return lab.world_revision; }
const char *ml_spawn_status(void) { return lab.status ? lab.status : "Spawn service unavailable."; }
