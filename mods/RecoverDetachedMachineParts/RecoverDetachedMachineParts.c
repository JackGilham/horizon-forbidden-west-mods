#include "../GameBuild.h"
#include "../FloatSetting.h"
#include <float.h>
#include <MinHook.h>
#include <math.h>
#include <stdint.h>

typedef BYTE *Object;
typedef struct { double xyz[3]; } Position;
typedef struct { Position position; float orientation[9]; } Transform;
typedef struct { int count, capacity; Object *entities; } PickupRegistry;
typedef struct {
    Object vtable;
    uint64_t header, marker, cookie, request;
} CenterQuery;
_Static_assert(sizeof(CenterQuery) == 0x28 && sizeof(PickupRegistry) == 16, "Steam pickup ABI");

static struct {
    unsigned char (*take_all)(Object, unsigned char);
    void (*send_owned)(Object, CenterQuery **, int);
    CenterQuery *(*new_message)(Object);
    void (*tick_queue)(Object, float);
    Transform *(*get_transform)(Transform *, Object);
    void (*place_on)(Object, const Transform *, unsigned char);
    Object (*component)(Object, Object);
    unsigned char (*dead)(Object);
    Object *world;
    PickupRegistry *pickups;
    SRWLOCK *pickup_lock;
    Object center_type, center_vtable, queued_return;
    Object robot_catalog, robot_state, robot_part, cargo, pickup, loot, dismantle, scripted;
} game;

typedef enum { NONE, LOOSE, SEARCHABLE } PartKind;
typedef struct {
    uint64_t id;
    unsigned attempts, ticks, place_index;
    BOOL submitted, retry;
    Object world;
    Position center, player;
    unsigned queued, delivered;
} Sweep;
enum { REQUEST_HISTORY = 32, SCAN_ATTEMPTS = 120, DELIVERY_TICKS = 8 };
static const uint64_t query_marker = UINT64_C(0x4846575245434F56);
static Sweep recent[REQUEST_HISTORY];
static uint64_t next_id;
static LONG active_sweeps;
static SRWLOCK requests_lock = SRWLOCK_INIT;
static double recovery_radius_squared = 75.0 * 75.0;

static Object pointer_at(Object p, size_t offset) { return *(Object *)(p + offset); }
static Object component(Object entity, Object type) { return game.component(entity + 0xa0, type); }

static BOOL machine(Object entity)
{
    return component(entity, game.robot_catalog) || component(entity, game.robot_state);
}

static double distance_squared(Position a, Position b)
{
    double x = a.xyz[0] - b.xyz[0], y = a.xyz[1] - b.xyz[1], z = a.xyz[2] - b.xyz[2];
    return x*x + y*y + z*z;
}

/* The loose Charger horn carries the robot stimulus. The searchable cargo pod
   carries the cargo AI component instead. Ordinary plants and supply chests
   are also registered pickups, so the interaction alone is insufficient. */
static PartKind part_kind(Object entity)
{
    if ((*(DWORD *)(entity + 0x98) & 0xf0000000u) != 0x10000000u || pointer_at(entity, 0x80))
        return NONE;
    if (!component(entity, game.robot_part) && !component(entity, game.cargo))
        return NONE;
    if (machine(entity))
        return NONE;
    if (component(entity, game.loot) || component(entity, game.dismantle))
        return SEARCHABLE;
    Object pickup = component(entity, game.pickup);
    if (pickup) {
        Object settings = pointer_at(pickup, 0x30);
        Object resource = settings ? pointer_at(settings, 0xc8) : NULL;
        if (resource && resource[0xd2] == 6 && *(int *)(settings + 0xd0) > 0)
            return LOOSE;
        return NONE;
    }
    return component(entity, game.scripted) ? LOOSE : NONE;
}

/* Each request holds only copied positions and a world identity. The world tick
   retries contention even after stock Take All has emptied the carcass. */
static void request_sweep(Object owner, Object player)
{
    Transform corpse, aloy;
    game.get_transform(&corpse, owner);
    game.get_transform(&aloy, player);
    if (!isfinite(distance_squared(corpse.position, aloy.position)))
        return;
    Object world = *game.world;
    if (!world)
        return;
    AcquireSRWLockExclusive(&requests_lock);
    uint64_t id = ++next_id;
    Sweep *slot = &recent[id % REQUEST_HISTORY];
    if (!slot->id) {
        *slot = (Sweep){.id=id, .world=world, .center=corpse.position, .player=aloy.position};
        InterlockedIncrement(&active_sweeps);
    }
    ReleaseSRWLockExclusive(&requests_lock);
}

static unsigned char recover_at_carcass(Object menu, unsigned char all)
{
    if (all) {
        Object owner = pointer_at(menu, 0x120), pouch = pointer_at(menu, 0x148);
        Object player = pouch ? pointer_at(pouch - 0x20, 0x48) : NULL;
        if (owner && player && game.dead(owner) && machine(owner))
            request_sweep(owner, player);
    }
    return game.take_all(menu, all);
}

static BOOL registry_valid(const PickupRegistry *p)
{
    return p->count >= 0 && p->count <= p->capacity && p->capacity <= 65536 &&
           (p->entities || !p->count);
}

/* No registry pointer survives the scan. The engine puts a weak reference to
   each selected pickup into its world queue. The nested lock on the queue is
   recursive, and registry and entity acquisition while holding it never wait. */
static void select_parts(Sweep batch)
{
    CRITICAL_SECTION *queue_lock = (CRITICAL_SECTION *)(batch.world + 0x1e50);
    if (!TryEnterCriticalSection(queue_lock))
        return;
    if (!TryAcquireSRWLockExclusive(game.pickup_lock)) {
        LeaveCriticalSection(queue_lock);
        return;
    }
    PickupRegistry list = *game.pickups;
    unsigned count = 0, queued = 0;
    BOOL busy = FALSE;
    Object *candidates = NULL;
    if (registry_valid(&list) && list.count)
        candidates = HeapAlloc(GetProcessHeap(), 0, (size_t)list.count * sizeof *candidates);
    BOOL complete = registry_valid(&list) && (!list.count || candidates);
    if (candidates) {
        for (int i = 0; i < list.count; ++i) {
            Object part = list.entities[i];
            if (!part)
                continue;
            CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(part + 0x298);
            if (!TryEnterCriticalSection(lock)) {
                busy = TRUE;
                continue;
            }
            Position pos;
            memcpy(&pos, part + 0xd8, sizeof pos);
            if (distance_squared(pos, batch.center) <= recovery_radius_squared && part_kind(part) != NONE)
                candidates[count++] = part;
            LeaveCriticalSection(lock);
        }
    }
    /* Let busy entities finish and re-read the registry on a later tick.
       After eight tries, process the available entries. */
    BOOL submit = complete && (!busy || batch.attempts >= 8);
    if (submit) {
        for (unsigned i = 0; i < count; ++i) {
            CenterQuery *msg = game.new_message(game.center_type);
            if (!msg)
                continue;
            msg->marker = query_marker;
            msg->cookie = (uintptr_t)&query_marker;
            msg->request = batch.id;
            game.send_owned(candidates[i], &msg, 1);
            if (!msg)
                ++queued;
        }
        AcquireSRWLockExclusive(&requests_lock);
        Sweep *slot = &recent[batch.id % REQUEST_HISTORY];
        if (slot->id == batch.id) {
            slot->submitted = TRUE;
            slot->queued += queued;
        }
        ReleaseSRWLockExclusive(&requests_lock);
    }
    ReleaseSRWLockExclusive(game.pickup_lock);
    LeaveCriticalSection(queue_lock);
    if (candidates)
        HeapFree(GetProcessHeap(), 0, candidates);
}

static BOOL still_registered(Object entity)
{
    const PickupRegistry *list = game.pickups;
    if (registry_valid(list))
        for (int i = 0; i < list->count; ++i)
            if (list->entities[i] == entity)
                return TRUE;
    return FALSE;
}

static void deliver(Object entity, uint64_t id)
{
    AcquireSRWLockShared(&requests_lock);
    Sweep batch = recent[id % REQUEST_HISTORY];
    ReleaseSRWLockShared(&requests_lock);
    if (!id || batch.id != id || batch.world != *game.world)
        return;
    BOOL busy = !TryAcquireSRWLockExclusive(game.pickup_lock), locked = FALSE;
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(entity + 0x298);
    if (!busy) {
        if (still_registered(entity)) {
            locked = TryEnterCriticalSection(lock);
            busy = !locked;
        }
        ReleaseSRWLockExclusive(game.pickup_lock);
    }
    if (locked && part_kind(entity) != NONE) {
        Transform part;
        game.get_transform(&part, entity);
        if (distance_squared(part.position, batch.center) <= recovery_radius_squared) {
            BOOL in_reach = distance_squared(part.position, batch.player) <= 1.25 * 1.25;
            if (!in_reach) {
                static const double offset[8][2] = {
                    {0.95,0},{0.67,0.67},{0,0.95},{-0.67,0.67},
                    {-0.95,0},{-0.67,-0.67},{0,-0.95},{0.67,-0.67}
                };
                AcquireSRWLockExclusive(&requests_lock);
                unsigned index = recent[id % REQUEST_HISTORY].place_index++ % 8;
                ReleaseSRWLockExclusive(&requests_lock);
                part.position = batch.player;
                part.position.xyz[0] += offset[index][0];
                part.position.xyz[1] += offset[index][1];
                part.position.xyz[2] += 0.35;
                game.place_on(entity, &part, 0);
            }
        }
    }
    if (locked)
        LeaveCriticalSection(lock);
    AcquireSRWLockExclusive(&requests_lock);
    Sweep *current = &recent[id % REQUEST_HISTORY];
    if (current->id == id) {
        ++current->delivered;
        if (busy)
            current->retry = TRUE;
    }
    ReleaseSRWLockExclusive(&requests_lock);
}

static void dispatch_for_caller(Object entity, CenterQuery **msg, int mode, Object caller)
{
    if (mode == 0 && caller == game.queued_return && entity && msg && *msg &&
        (*msg)->vtable == game.center_vtable && (*msg)->marker == query_marker &&
        (*msg)->cookie == (uintptr_t)&query_marker) {
        CenterQuery *owned = *msg;
        *msg = NULL;
        deliver(entity, owned->request);
        /* This query is ours. Mirror the native deleting destructor without
           dispatching a redundant center lookup to the entity. */
        void (*dispose)(CenterQuery *, unsigned) = ((void (**)(CenterQuery *, unsigned))owned->vtable)[1];
        dispose(owned, 1);
        return;
    }
    game.send_owned(entity, msg, mode);
}

static void dispatch(Object entity, CenterQuery **msg, int mode)
{
    dispatch_for_caller(entity, msg, mode, __builtin_return_address(0));
}

static void tick_queue(Object queue, float elapsed)
{
    game.tick_queue(queue, elapsed);
    if (!__atomic_load_n(&active_sweeps, __ATOMIC_RELAXED))
        return;
    Object world = *game.world;
    if (!world || queue != world + 0x1e28)
        return;
    for (unsigned i = 0; i < REQUEST_HISTORY; ++i) {
        AcquireSRWLockExclusive(&requests_lock);
        Sweep *slot = &recent[i];
        if (!slot->id) {
            ReleaseSRWLockExclusive(&requests_lock);
            continue;
        }
        unsigned expected = slot->queued;
        if (slot->submitted && slot->retry && slot->attempts < 12 &&
            (slot->delivered >= expected || slot->ticks >= DELIVERY_TICKS)) {
            slot->submitted = slot->retry = FALSE;
            slot->ticks = 0;
        }
        BOOL finished = slot->world != world || (slot->submitted ?
            (slot->delivered >= expected || ++slot->ticks >= DELIVERY_TICKS) : slot->attempts >= SCAN_ATTEMPTS);
        if (!finished && !slot->submitted)
            ++slot->attempts;
        Sweep batch = *slot;
        if (finished) {
            slot->id = 0;
            InterlockedDecrement(&active_sweeps);
        }
        ReleaseSRWLockExclusive(&requests_lock);
        if (!finished && !batch.submitted) {
            select_parts(batch);
        }
    }
}

static void start(void)
{
    Object image = supported_image();
    if (!image)
        return;
    Object loot = image + 0x154c650, sender = image + 0x94bb50, tick = image + 0x225e20;
    if (memcmp(loot, "\x40\x55\x53\x56\x57\x41\x54\x41\x56\x41\x57", 11) ||
        memcmp(tick, "\x40\x53\x48\x83\xec\x40\x48\x89\x74\x24\x50", 11) ||
        memcmp(sender, "\x48\x83\xec\x38\x48\x89\x5c\x24\x40\x48\x89\x6c", 12) ||
        memcmp(image + 0x96115e, "\xff\xd0\xb0\x01", 4)) {
        return;
    }
    double radius = read_float_setting(L"RecoverDetachedMachineParts.ini", L"Recovery", L"RangeMetres",
                                       75.0f, FLT_MAX);
    recovery_radius_squared = radius * radius;
    game.world = (Object *)(image + 0x8982c40);
    game.pickups = (PickupRegistry *)(image + 0x89867c0);
    game.pickup_lock = (SRWLOCK *)(image + 0x89590e8);
    game.center_type = image + 0x2100b50;
    game.center_vtable = image + 0x18b15b8;
    game.queued_return = image + 0x961160;
    game.new_message = (void *)(image + 0x2034a0);
    game.get_transform = (void *)(image + 0x962640);
    game.place_on = (void *)(image + 0x94d070);
    game.component = (void *)(image + 0x8fa230);
    game.dead = (void *)(image + 0x962220);
    game.robot_catalog = image + 0x21b3e40;
    game.robot_state = image + 0x21d2d10;
    game.robot_part = image + 0x21b0a30;
    game.cargo = image + 0x21acbe0;
    game.pickup = image + 0x21cf2c0;
    game.loot = image + 0x21cdc00;
    game.dismantle = image + 0x21cf6e0;
    game.scripted = image + 0x21cffd0;
    if (MH_Initialize() != MH_OK || MH_CreateHook(sender, dispatch, (void **)&game.send_owned) != MH_OK ||
        MH_CreateHook(loot, recover_at_carcass, (void **)&game.take_all) != MH_OK ||
        MH_CreateHook(tick, tick_queue, (void **)&game.tick_queue) != MH_OK ||
        MH_QueueEnableHook(tick) != MH_OK || MH_QueueEnableHook(sender) != MH_OK || MH_QueueEnableHook(loot) != MH_OK || MH_ApplyQueued() != MH_OK) {
        MH_Uninitialize();
    }
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks)
        callbacks->on_win_main = start;
}
