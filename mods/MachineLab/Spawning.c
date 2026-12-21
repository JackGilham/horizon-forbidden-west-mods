#include "Spawning.h"
#include "Catalogue.h"
#include "MaterialGrant.h"
#include <MinHook.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static void drop(BYTE **slot);
static HRESULT (WINAPI *make_guid)(GUID *);
static BYTE *(*create_object)(BYTE *);
static void (*release_object)(BYTE *);
#include "Assembly.h"
#include "Riding.h"
#include "Tear.h"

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

/* A native StreamingRef is registered by address. A donor can be shared
   by several slots, the selected spawn and older machines still in play. */
typedef struct {
    BYTE *proxy;
    unsigned owners;
} Stream;

typedef struct {
    double origin[3], distance, length, start;
    float direction[4];
} Round;

typedef struct {
    struct MeshWatch {
        struct MeshWatch *next;
        BYTE *rig,*mesh,*owner,*draw;
        int index;
        bool matched;
    } visual;
    const LabWeapon *weapon;
    BYTE *damage, *flash;
    double due, aim[3], charged_at, release_at, recovery, glow, start[3], end[3];
    float interval, speed, minimum, maximum, windup, rest;
    uint64_t cue;
    int remaining;
    bool releasing, reported, reported_fire, waiting;
    Round rounds[3];
} Shot;

typedef struct {
    Stream *stream;
    BYTE *model, *source_program;
    const LabDonor *donor;
    int joint;
    TearLink *tear;
    int index;
    Shot *gun;
} ModelLease;

typedef struct DonorBatch {
    struct DonorBatch *next;
    int count, machine, cursor, diagnostics;
    ULONGLONG check_draw;
    unsigned revision;
    Stream *host;
    BYTE *point, entity_id[16];
    double poll, previous;
    ModelLease leases[];
} DonorBatch;

static Stream donor_streams[MACHINE_LAB_COUNT];
static DonorBatch *pending_models, *installed_models;

static struct {
    BYTE *game, *actor, *world, *manager;
    Setup *selected, *source;
    LabBuild build;
    const LabFrame *last_mount;
    BYTE fitting_id[16];
    const LabMaterial *material;
    int quantity;
    char receipt[240];
    BYTE *point, *last;
    /* Native registrations keep the address of their StreamingRef. A successful
       spawn takes ownership of its original slot without moving the proxy. */
    Stream tickets[2], *ticket, *last_ticket;
    BYTE entity_id[16];
    ULONGLONG deadline, next_check;
    Placement target;
    double anchor[3];
    unsigned world_revision, scene_revision;
    enum { IDLE, LOADING, SPAWNING, FITTING, BINDING, REMOVING, MATERIAL } phase;
    bool ready, materials_ready;
    const char *status;
    void (*diagnostic)(const char *);
} lab;

static SRWLOCK resident_lock = SRWLOCK_INIT;
static Setup setups[MACHINE_LAB_COUNT];
static GroupEvent stock_loaded, stock_unloading;
static void (*set_transform)(BYTE *, const Placement *);
static void (*spawn_point)(BYTE *), (*despawn_point)(BYTE *);
static BYTE *(*find_entity)(BYTE *);
static bool same_build_entity(BYTE *entity)
{
    return entity && entity==find_entity(lab.point) && !memcmp(entity+8,lab.fitting_id,16);
}
static void (*clear_ticket)(BYTE **);
static void (*set_string)(const char **, const char *, int);
static void (*release_string)(const char **);
static Raycast raycast;
static Placement actor_transform(BYTE *actor);
static bool manager_current(void);
static void unpin(Stream **owner);
#include "WeaponCues.h"
#include "Combat.h"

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
    lab.materials_ready = init_inventory(game);
    if (init_assembly(game)) init_swaps(game);
    init_riding(game);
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
    if (swaps.replace) {
        init_tears(game);
        init_combat(game);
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

static bool manager_current(void)
{
    return lab.manager && lab.manager==*(BYTE **)(lab.game+0x8982a88);
}

/* ReleaseObject (+0x2084ce) uses the low 22 bits. The owning reference
   prevents destruction while checking whether another owner remains. */
static bool sole_owner(BYTE *object)
{
    return (InterlockedCompareExchange((LONG *)(object+0x18),0,0)&0x3fffff)==1;
}

static void drop_point(BYTE **slot)
{
    /* The lab constructs this point and moves the streamed setup into it.
       Its destructor (+0xac11ae) cannot release an already retired setup.
       Never alter a point still shared with the game. */
    if (*slot && !manager_current() && sole_owner(*slot)) *(BYTE **)(*slot+0x150)=NULL;
    drop(slot);
}

static void unpin(Stream **owner)
{
    Stream *stream=*owner;
    *owner=NULL;
    if (!stream || --stream->owners || !stream->proxy) return;
    if (manager_current()) clear_ticket(&stream->proxy);
    stream->proxy=NULL;
}

/* A mesh/shape Ref does not keep its streaming group loaded. Reserve
   storage before the first registration so even a partial failure can
   retain every model installed by the game. No ticket ever moves. */
static bool reserve_models(const LabBuild *build, int count)
{
    DonorBatch *batch=calloc(1,sizeof *batch+count*sizeof(ModelLease));
    if (!batch) return false;
    batch->count=count;
    for (int i=0;i<count;++i) {
        if (!build->donor[i]) continue;
        int m=lab_donors[build->donor[i]-1].machine;
        batch->leases[i].stream=&donor_streams[m];
        ++donor_streams[m].owners;
    }
    pending_models=batch;
    return true;
}

/* Keep the creator Ref while the game owns any other Ref, including
   during deferred removal or a cancelled build. Release the model first:
   its destructor reads both the mesh and collision resource. */
static void retire_models(void)
{
    bool current=manager_current();
    DonorBatch **link=&installed_models;
    while (*link) {
        DonorBatch *batch=*link;
        int keep=0;
        bool armed=false;
        for (int i=0;i<batch->count;++i) {
            ModelLease lease=batch->leases[i];
            bool expired=!current || batch->revision!=lab.scene_revision;
            if (expired || !lease.model || sole_owner(lease.model)) {
                bool idle=withdraw_tear(&lease.tear);
                free_gun(lease.gun);
                lease.gun=NULL;
                if (!current) unpin(&lease.stream);
                if (!idle) {
                    batch->leases[keep++]=lease;
                    continue;
                }
            }
            if (lease.gun) armed=true;
            if (lease.model) {
                if (lease.gun || lease.tear || !sole_owner(lease.model)) {
                    batch->leases[keep++]=lease;
                    continue;
                }
                if (!lease.stream) {
                    /* The manager has already gone. Only this private model
                       remains. Never release pointers into a retired group. */
                    *(BYTE **)(lease.model+0x20)=NULL;
                    *(BYTE **)(lease.model+0x40)=NULL;
                }
                drop(&lease.model);
            }
            unpin(&lease.stream);
        }
        if (!armed && batch->point) {
            drop_point(&batch->point);
            unpin(&batch->host);
        }
        batch->count=keep;
        if (keep) link=&batch->next;
        else {
            *link=batch->next;
            free(batch);
        }
    }
}

static void finish_models(void)
{
    DonorBatch *batch=pending_models;
    if (!batch) return;
    pending_models=NULL;
    for (int i=0;i<batch->count;++i) {
        batch->leases[i].model=swaps.models[i];
        swaps.models[i]=NULL;
    }
    batch->next=installed_models;
    installed_models=batch;
    retire_models();
}

static void forget_last(void)
{
    lab.last_mount=NULL;
    drop_point(&lab.last);
    unpin(&lab.last_ticket);
}

static void finish(const char *status)
{
    drop_point(&lab.point);
    finish_models();
    unpin(&lab.ticket);
    lab.source = lab.selected = NULL;
    lab.build = (LabBuild){0};
    lab.material = NULL;
    lab.phase = IDLE;
    lab.status = status;
}

/* Both pickers stream one root at a time. Never reuse the slot that keeps
   the last machine resident while a different asset is being requested. */
static bool begin_stream(const BYTE root[16], Stream *shared)
{
    Stream *stream=shared ? shared : lab.last_ticket==&lab.tickets[0] ? &lab.tickets[1] : &lab.tickets[0];
    lab.ticket=stream;
    ++stream->owners;
    if (!stream->proxy) {
        void **methods=*(void ***)lab.manager;
        AssetPath path={.index=UINT32_MAX};
        set_string(&path.text,"",0);
        ((RegisterRoot)methods[2])(lab.manager,&stream->proxy,&path,root);
        release_string(&path.text);
        if (!stream->proxy) {
            finish("The game could not register the selected resource.");
            return false;
        }
        ((ResolveRoot)methods[8])(lab.manager,&stream->proxy,5);
    }
    lab.deadline = GetTickCount64() + 30000;
    lab.next_check = 0;
    return true;
}

static bool get_placement(BYTE *actor, Placement *target, double anchor[3]);

void ml_weapon_log(void (*event)(const char *)) { lab.diagnostic=event; }

bool ml_fire_supported(void) { return lab.ready && combat.ready; }
bool ml_tear_supported(void) { return lab.ready && tearing.ready; }

bool ml_combat_report(char *out,size_t size)
{
    static unsigned shots, impacts, flashes;
    static LONG graphs;
    static ULONGLONG next;
    LONG swaps_done=InterlockedCompareExchange(&tearing.drops,0,0);
    if (shots==combat.shots && impacts==combat.impacts && flashes==combat.flashes && graphs==swaps_done) return false;
    ULONGLONG now=GetTickCount64();
    if (now<next && graphs==swaps_done) return false;
    next=now+2000;
    shots=combat.shots;
    impacts=combat.impacts;
    flashes=combat.flashes;
    graphs=swaps_done;
    snprintf(out,size,"Session totals | fired %u | muzzle flashes %u | player hits %u | donor tear graphs %ld",
             shots,flashes,impacts,graphs);
    return true;
}

bool ml_material_supported(void) { return lab.ready && lab.materials_ready; }

bool ml_material_request(const LabMaterial *material, int quantity)
{
    if (!ml_material_supported() || !ml_spawn_available() || !material || quantity <= 0 || quantity > LAB_QUANTITY_LIMIT)
        return false;
    if (!begin_stream(material->uuid,NULL)) return false;
    lab.material = material;
    lab.quantity = quantity;
    lab.phase = MATERIAL;
    lab.status = "Loading material.";
    return true;
}

bool ml_spawn_request(const BYTE id[16], const BYTE root[16])
{
    return ml_build_request(id,root,(LabBuild){0});
}

bool ml_build_supported(void) { return lab.ready && enable_part; }
bool ml_swap_supported(void) { return ml_build_supported() && swaps.replace; }
bool ml_riding_supported(void) { return ml_build_supported() && riding.game; }

/* Stream sources sequentially, keeping each registered until the last
   dependent model is released. A host can also donate to its own slots. */
static bool next_source(void)
{
    lab.source=lab.selected;
    int slot=-1;
    int host=(int)(lab.selected->entry-machine_lab_catalogue);
    for (int i=0;i<lab_frames[host].count;++i) {
        if (swaps.models[i] || !lab.build.donor[i]) continue;
        int machine=lab_donors[lab.build.donor[i]-1].machine;
        if (machine==host) continue;
        slot=i;
        lab.source=lookup(machine_lab_catalogue[machine].setup_uuid);
        break;
    }
    if (!lab.source) {
        finish("Donor setup missing. Build cancelled.");
        return false;
    }
    Stream *source=&donor_streams[lab.source->entry-machine_lab_catalogue];
    /* A firing build can outlive Delete's last-spawn handle. Its host
       registration needs a stable address for that entire lifetime. */
    bool persistent=lab.source==lab.selected && pending_models && combat.ready && !lab.build.ride;
    if (!begin_stream(lab.source->entry->root_uuid,(source->owners || persistent) ? source : NULL)) return false;
    lab.phase=LOADING;
    if (lab.source==lab.selected) lab.status="Streaming the selected machine.";
    else {
        const LabDonor *donor=&lab_donors[lab.build.donor[slot]-1];
        const LabPiece *target=&lab_pieces[lab_frames[host].first+slot];
        snprintf(lab.receipt,sizeof lab.receipt,"Loading %s / %s for %s.",
                 lab.source->entry->name,donor->name,target->name);
        lab.status=lab.receipt;
    }
    return true;
}

bool ml_build_request(const BYTE id[16], const BYTE root[16], LabBuild build)
{
    if (!ml_spawn_available() || !id || !root) return false;
    Setup *row = lookup(id);
    if (!row || memcmp(row->entry->root_uuid, root, 16)) return false;
    if (lab_changes(&build) || build.ride) {
        const LabFrame *frame = &lab_frames[row->entry - machine_lab_catalogue];
        if (!ml_build_supported() || (build.ride && !ml_riding_supported()) ||
            (has_donors(&build) && !ml_swap_supported()) || !valid_build(frame,&build) || memcmp(frame->setup,id,16)) return false;
    }
    if (!get_placement(lab.actor, &lab.target, lab.anchor)) {
        lab.status = "No ground found 30 m ahead. Face open ground and try again.";
        return false;
    }
    if (has_donors(&build) && !reserve_models(&build,lab_frames[row->entry-machine_lab_catalogue].count)) {
        lab.status="Unable to reserve donor resources. Build cancelled.";
        return false;
    }
    lab.selected = row;
    lab.build = build;
    return next_source();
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

static BYTE *resolved_root(const BYTE id[16])
{
    BYTE *proxy = lab.ticket->proxy;
    if (!proxy || !(*(uint64_t *)(proxy + 8) & (UINT64_C(1) << 59))) return NULL;
    BYTE *location = *(BYTE **)proxy;
    if (!location || !*(BYTE **)(location + 0x20) ||
        memcmp(location + 0x10, id, 16)) return NULL;
    BYTE *root_object = *(BYTE **)(location + 0x20);
    return memcmp(root_object + 8, id, 16) ? NULL : root_object;
}

static BYTE *resolved_setup(void)
{
    BYTE *root_object = resolved_root(lab.source->entry->root_uuid);
    if (!root_object) return NULL;
    if (*(BYTE **)root_object == lab.game + 0x19a3760 &&
        !memcmp(root_object + 8, lab.source->entry->setup_uuid, 16)) {
        InterlockedIncrement((LONG *)(root_object + 0x18));
        return root_object;
    }
    AcquireSRWLockShared(&resident_lock);
    BYTE *setup = lab.source->owner == lab.manager ? lab.source->resident : NULL;
    if (setup) InterlockedIncrement((LONG *)(setup + 0x18));
    ReleaseSRWLockShared(&resident_lock);
    return setup;
}

static BYTE *last_entity(void)
{
    BYTE *entity = lab.last ? find_entity(lab.last) : NULL;
    return entity && !memcmp(entity + 8, lab.entity_id, 16) ? entity : NULL;
}

static void remember_spawn(BYTE *entity, const LabFrame *frame)
{
    forget_last();
    if (riding.game && rideable(frame)) lab.last_mount=frame;
    lab.last=lab.point;
    lab.point=NULL;
    lab.last_ticket=lab.ticket;
    lab.ticket=NULL;
    memcpy(lab.entity_id,entity+8,16);
}

/* Retain a busy seat for Delete after dismount instead of dropping the
   streaming ticket or attempting to remove a rider during a transition. */
static bool cancel_build(BYTE *entity, const LabFrame *frame)
{
    if (entity && riding.game && rideable(frame) && !empty_seat(entity,frame,false)) {
        remember_spawn(entity,frame);
        finish("Build cancelled. Seat busy. Dismount before using Delete.");
        return false;
    }
    despawn_point(lab.point);
    return true;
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
        publish_cues();
        if (world!=lab.world || manager!=lab.manager) ++lab.scene_revision;
        else for (DonorBatch *b=installed_models;b;b=b->next) {
            b->previous=b->poll=0;
            for (int i=0;i<b->count;++i) if (b->leases[i].gun) cancel_volley(b->leases[i].gun);
        }
        if (lab.phase != IDLE || lab.last) {
            finish(lab.phase == MATERIAL ? "World changed. Material request cancelled." :
                                           "The world changed. Test spawn selection cleared.");
            forget_last();
        } else if (lab.status == lab.receipt) lab.status = "Ready.";
        if (installed_models) retire_models();
        retire_flashes();
        lab.actor = actor;
        lab.world = world;
        lab.manager = manager;
    }
    if (!actor || !world || !manager) return;
    if (installed_models && combat.ready) update_weapons(actor);
    publish_cues();
    ULONGLONG now = GetTickCount64();
    if (now < lab.next_check) return;
    lab.next_check = now + (lab.phase == IDLE ? 500 : 100);
    if (installed_models) retire_models();
    if (lab.phase == BINDING) {
        /* Keep the streaming reference and refuse new actions while the
           game delivers its deferred override and callable-mount events. */
        BYTE *mount=last_entity();
        if (!mount) {
            forget_last();
            finish("The machine left the world during the override.");
            return;
        }
        bool ready=riding.overridden(mount) && riding.owner(mount)==actor;
        snprintf(lab.receipt,sizeof lab.receipt,"%s built. %s",lab.selected->entry->name,
                 ready ? "Overridden by Aloy. Approach to mount." : "Override not confirmed.");
        finish(lab.receipt);
        return;
    }
    if (lab.phase == IDLE || lab.phase == REMOVING) {
        if (lab.last && !last_entity()) {
            forget_last();
            finish(lab.phase == REMOVING ? "Last test machine removed." : "Last test machine left the world.");
        } else if (lab.phase == REMOVING && now >= lab.deadline) {
            finish("The game still has the test machine. Removal can be retried.");
        }
        return;
    }
    if (lab.phase == MATERIAL) {
        if (now >= lab.deadline) {
            finish("Material or inventory unavailable. Nothing added.");
            return;
        }
        BYTE *resource = resolved_root(lab.material->uuid);
        if (resource && grant_material(actor, resource, lab.material, lab.quantity, lab.receipt, sizeof lab.receipt))
            finish(lab.receipt);
        return;
    }
    Placement current = actor_transform(actor);
    double x = current.position[0] - lab.anchor[0];
    double y = current.position[1] - lab.anchor[1];
    double z = current.position[2] - lab.anchor[2];
    if (!(x * x + y * y + z * z <= 30.0 * 30.0)) {
        if (lab.point) {
            BYTE *target=find_entity(lab.point);
            const LabFrame *frame=&lab_frames[lab.selected->entry-machine_lab_catalogue];
            if ((lab.phase!=FITTING || same_build_entity(target)) && !cancel_build(target,frame)) return;
        }
        finish("Spawn cancelled. Aloy left the 30 m test area.");
        return;
    }
    if (lab.phase == LOADING) {
        BYTE *setup = resolved_setup();
        if (!setup) {
            if (now>=lab.deadline) {
                snprintf(lab.receipt,sizeof lab.receipt,"Could not load %s. Check the installed variant.",
                         lab.source->entry->name);
                finish(lab.receipt);
            }
            return;
        }
        int machine=(int)(lab.source->entry-machine_lab_catalogue);
        if (has_donors(&lab.build) && !collect_donors(lab.game,setup,machine,&lab.build)) {
            release_object(setup);
            snprintf(lab.receipt,sizeof lab.receipt,"Donor unavailable. %s / %s.",
                     lab.source->entry->name,swaps.problem);
            finish(lab.receipt);
            return;
        }
        if (pending_models) read_loadout(setup,machine);
        if (lab.source==lab.selected) submit(setup);
        else {
            release_object(setup);
            unpin(&lab.ticket);
            next_source();
        }
        return;
    }
    BYTE *entity = find_entity(lab.point);
    if (lab.phase == FITTING && (!entity || memcmp(entity+8,lab.fitting_id,16))) {
        finish("The test machine changed before fitting. Build cancelled.");
        return;
    }
    if (entity) {
        int changes = lab_changes(&lab.build);
        const LabFrame *frame = &lab_frames[lab.selected->entry - machine_lab_catalogue];
        if (changes || lab.build.ride) {
            if (lab.phase == SPAWNING) {
                swaps.settled=false;
                lab.phase = FITTING;
                memcpy(lab.fitting_id,entity+8,16);
                lab.deadline = now + (has_donors(&lab.build) ? 5000 : 3000);
                lab.status = has_donors(&lab.build) ? "Waiting for the machine model to load." : "Waiting for machine parts.";
            }
            swaps.problem=NULL;
            FitResult result = riding.game && rideable(frame) && !empty_seat(entity,frame,lab.build.ride) ? FIT_WAIT :
                               fit_parts(lab.game,entity,frame,&lab.build);
            if (result == FIT_LOST || !same_build_entity(entity)) {
                finish("Build cancelled. Test machine left the world during fitting.");
                return;
            }
            if (result == FIT_WAIT && now < lab.deadline) return;
            if (result != FIT_DONE) {
                if (!cancel_build(entity,frame)) return;
                if (swaps.problem) {
                    snprintf(lab.receipt,sizeof lab.receipt,"%s build cancelled. %s.",
                             lab.selected->entry->name,swaps.problem);
                    finish(lab.receipt);
                    return;
                }
                finish(result==FIT_WAIT && has_donors(&lab.build) ? "Build cancelled. Machine model did not finish loading." :
                       result == FIT_WAIT ? "Build cancelled. Model or rider rig unavailable." :
                       result == FIT_MISMATCH ? "Build cancelled. Mounted parts differ from the catalogue." :
                                                "The game refused a change. Requested removal of this build.");
                return;
            }
            if (combat.ready) disable_replaced_weapons(entity,frame,&lab.build);
            if (!same_build_entity(entity)) {
                finish("The machine left the world during weapon setup.");
                return;
            }
            if (pending_models) bind_loadout(entity,frame);
            if (lab.build.ride) {
                if (empty_seat(entity,frame,true)) prepare_mount(entity,actor);
                if (!same_build_entity(entity)) {
                    finish("The machine left the world during the override.");
                    return;
                }
            } else if (!pending_models)
                snprintf(lab.receipt,sizeof lab.receipt,"%s built. %d part%s changed.",
                         lab.selected->entry->name,changes,changes==1 ? "" : "s");
        }
        remember_spawn(entity,frame);
        if (lab.build.ride) {
            lab.phase=BINDING;
            lab.status="Checking Aloy's override.";
            lab.next_check=now+250;
        } else finish(changes ? lab.receipt : "Test machine spawned 30 m ahead.");
    } else if (now >= lab.deadline) {
        despawn_point(lab.point);
        finish("The game did not create the test machine before timeout.");
    }
}

bool ml_remove_last(void)
{
    if (!ml_spawn_can_remove()) return false;
    BYTE *entity=last_entity();
    if (!entity) {
        forget_last();
        finish("Last test machine is no longer in the world.");
        return false;
    }
    if (lab.last_mount && !empty_seat(entity,lab.last_mount,false)) {
        lab.status="Dismount first. Waiting for a free rider seat.";
        return false;
    }
    for (DonorBatch *b=installed_models;b;b=b->next) if (b->point==lab.last) {
        for (int i=0;i<b->count;++i) if (b->leases[i].gun) cancel_volley(b->leases[i].gun);
        b->previous=0;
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
