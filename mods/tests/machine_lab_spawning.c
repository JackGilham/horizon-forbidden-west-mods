/* Standalone native fixture. Compile with Zig cc for x64 Windows, using the
   pinned MinHook include directory. Engine calls are replaced with test doubles. */
#include "../MachineLab/Spawning.c"
#include <stdio.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "Machine Lab fixture failed on line %d: %s\n", __LINE__, #test); \
    exit(1); } } while (0)

/* None of the live hookups are installed during this fixture. */
MH_STATUS WINAPI MH_CreateHook(LPVOID target, LPVOID replacement, LPVOID *original)
{
    (void)target; (void)replacement; (void)original;
    return MH_ERROR_UNSUPPORTED_FUNCTION;
}
MH_STATUS WINAPI MH_EnableHook(LPVOID target) { (void)target; return MH_ERROR_NOT_CREATED; }
MH_STATUS WINAPI MH_RemoveHook(LPVOID target) { (void)target; return MH_ERROR_NOT_CREATED; }

enum { MAX_TESTS = 100 };
static _Alignas(16) BYTE actor[0x400], points[MAX_TESTS][0x240], entities[MAX_TESTS][0x300], setup[80], collection[80];
static _Alignas(16) BYTE proxies[MAX_TESTS][32], locators[MAX_TESTS][64];
static BYTE *alive[MAX_TESTS], **registered[MAX_TESTS];
static void *methods[10], **manager_vtable = methods, **second_manager_vtable = methods;
static int issued, retired, created, removed_index = -1;
static bool ground = true, delay_removal;
static Placement actor_pose = {.position = {1, 2, 3}, .basis = {{1, 0, 0}, {3, 4, 0}, {0, 0, 1}}};
static Placement requested_pose;
static const BYTE *id, *root;

static int point_index(const BYTE *point)
{
    for (int i = 0; i < created; ++i)
        if (point == points[i]) return i;
    CHECK(false);
    return -1;
}

static void register_stub(BYTE *manager, BYTE **ticket, const AssetPath *path, const BYTE *uuid)
{
    CHECK(manager == (BYTE *)&manager_vtable && path->index == UINT32_MAX && issued < MAX_TESTS);
    CHECK(!memcmp(root, uuid, 16) && *ticket == NULL);
    for (int i = 0; i < issued; ++i) CHECK(registered[i] != ticket);
    registered[issued] = ticket;
    *ticket = proxies[issued];
    *(BYTE **)*ticket = locators[issued];
    memcpy(locators[issued] + 0x10, uuid, 16);
    ++issued;
}

static void publish_root(void)
{
    *(uint64_t *)(proxies[issued - 1] + 8) = UINT64_C(1) << 59;
    *(BYTE **)(locators[issued - 1] + 0x20) = collection;
}

static void resolve_stub(BYTE *manager, BYTE **ticket, BYTE priority)
{
    CHECK(manager == (BYTE *)&manager_vtable && ticket == registered[issued - 1] && priority == 5);
}

static void check_release_order(const BYTE *uuid);
static void clear_stub(BYTE **ticket)
{
    for (int i = 0; i < issued; ++i) {
        if (proxies[i] != *ticket) continue;
        CHECK(registered[i] == ticket);
        registered[i] = NULL;
        bool last=true;
        for (int j=0;j<issued;++j) {
            if (registered[j] && !memcmp(locators[j]+0x10,locators[i]+0x10,16)) last=false;
        }
        if (last) check_release_order(locators[i]+0x10);
        ++retired;
        return;
    }
    CHECK(false);
}

static void set_text(const char **slot, const char *text, int size) { CHECK(size == 0); *slot = text; }
static void free_text(const char **slot) { *slot = NULL; }
static HRESULT WINAPI guid_stub(GUID *guid) { memset(guid, created + 1, 16); return S_OK; }
static BYTE *create_stub(BYTE *type)
{
    CHECK(created < MAX_TESTS && type == lab.game + 0x2123c40);
    return points[created++];
}

static void release_stub(BYTE *obj)
{
    LONG refs = InterlockedDecrement((LONG *)(obj + 0x18));
    CHECK(refs >= 0);
    if (!refs && *(BYTE **)obj==lab.game+0x18c1498) {
        drop((BYTE **)(obj+0x20));
        drop((BYTE **)(obj+0x40));
    } else if (obj != setup && !refs) drop((BYTE **)(obj + 0x150));
}

static void transform_stub(BYTE *point, const Placement *placement)
{
    CHECK(point == points[created - 1]);
    requested_pose = *placement;
}

static bool ray_stub(const double *top, const double *bottom, int layer, const BYTE *ignore,
                     bool flag, BYTE mask, int mode, double *position, float *normal, float *fraction,
                     BYTE **entity, void **body, uint32_t *part, uint32_t *material)
{
    (void)normal; (void)fraction; (void)entity; (void)body; (void)part; (void)material;
    CHECK(layer == 47 && ignore == actor && !flag && !mask && !mode && top[2] > bottom[2]);
    memcpy(position, top, 3 * sizeof(double));
    position[2] = 12;
    return ground;
}

static void spawn_stub(BYTE *point)
{
    CHECK(!memcmp(*(BYTE **)(point + 0x150)+8,id,16) && !point[0x88] && !point[0x89]);
    memset(entities[point_index(point)] + 8, created, 16);
}

static BYTE *find_stub(BYTE *point) { return alive[point_index(point)]; }
static void remove_stub(BYTE *point)
{
    removed_index = point_index(point);
    if (!delay_removal) alive[removed_index] = NULL;
}

static void step(BYTE *current_actor) { lab.next_check = 0; ml_spawn_tick(current_actor); }
static void publish_entity(void) { alive[created - 1] = entities[created - 1]; }

static void spawn_successfully(void)
{
    CHECK(ml_spawn_request(id, root));
    publish_root();
    step(actor);
    CHECK(lab.phase == SPAWNING);
    publish_entity();
    step(actor);
    CHECK(!ml_spawn_busy() && ml_spawn_can_remove());
}

#include "machine_lab_materials.h"
#include "machine_lab_fitting.h"
#include "machine_lab_donors.h"
#include "machine_lab_riding.h"
#include "machine_lab_bristleback.h"
#include "machine_lab_combat.h"

int main(void)
{
    lab.game = VirtualAlloc(NULL, 0x8984000, MEM_RESERVE, PAGE_READWRITE);
    CHECK(lab.game && VirtualAlloc(lab.game + 0x8982000, 4096, MEM_COMMIT, PAGE_READWRITE));
    *(void **)(lab.game + 0x8982c40) = actor;
    *(void **)(lab.game + 0x8982a88) = &manager_vtable;
    methods[2] = (void *)register_stub;
    methods[8] = (void *)resolve_stub;
    create_object = create_stub; release_object = release_stub; make_guid = guid_stub;
    set_string = set_text; release_string = free_text; clear_ticket = clear_stub;
    spawn_point = spawn_stub; despawn_point = remove_stub; find_entity = find_stub;
    raycast = ray_stub; set_transform = transform_stub;
    for (size_t i = 0; i < MACHINE_LAB_COUNT; ++i) setups[i].entry = &machine_lab_catalogue[i];
    qsort(setups, MACHINE_LAB_COUNT, sizeof *setups, compare_entries);
    Setup *chosen = NULL;
    for (size_t i = 0; i < MACHINE_LAB_COUNT; ++i)
        if (setups[i].entry->custom) { chosen = &setups[i]; break; }
    CHECK(chosen && memcmp(chosen->entry->setup_uuid, chosen->entry->root_uuid, 16));
    id = chosen->entry->setup_uuid;
    root = chosen->entry->root_uuid;
    memcpy(collection + 8, root, 16);
    memcpy(setup + 8, id, 16);
    *(LONG *)(setup + 0x18) = 1;
    *(BYTE **)setup = lab.game + 0x19a3760;
    BYTE *objects[] = {setup};
    Group group = {1, 1, objects};
    observe((BYTE *)&manager_vtable, &group, true);
    CHECK(chosen->resident == setup);
    InitializeCriticalSection((void *)(actor + 0x298));
    memcpy(actor + 0xd8, &actor_pose, sizeof actor_pose);
    lab.ready = true;
    step(actor);

    CHECK(!ml_spawn_request(id, actor));
    ground = false;
    CHECK(!ml_spawn_request(id, root) && issued == 0);
    ground = true;
    CHECK(ml_spawn_request(id, root) && ml_spawn_busy());
    CHECK(!ml_spawn_request(id, root) && !ml_remove_last());
    step(actor);
    CHECK(lab.phase == LOADING && !created);
    /* Turning while an asset streams preserves the requested 3:4 bearing. */
    actor_pose.basis[1][0] = -3;
    memcpy(actor + 0xd8, &actor_pose, sizeof actor_pose);
    publish_root();
    step(actor);
    CHECK(lab.phase == SPAWNING && fabs(requested_pose.position[0] - 19) < 0.0001 &&
          fabs(requested_pose.position[1] - 26) < 0.0001 && fabs(requested_pose.position[2] - 12.25) < 0.0001);
    step(actor);
    CHECK(!ml_spawn_can_remove());
    publish_entity();
    step(actor);
    CHECK(ml_spawn_can_remove() && retired == 0);

    spawn_successfully();
    CHECK(registered[0] == NULL && registered[1] != NULL && retired == 1);
    delay_removal = true;
    CHECK(ml_remove_last() && removed_index == 1 && alive[0] == entities[0]);
    lab.deadline = 0;
    step(actor);
    CHECK(ml_spawn_can_remove());
    delay_removal = false;
    CHECK(ml_remove_last());
    step(actor);
    CHECK(!ml_spawn_can_remove() && retired == 2 && alive[0] == entities[0]);

    spawn_successfully();
    alive[2] = entities[0];  /* Same lookup, different live entity identity. */
    CHECK(!ml_remove_last() && removed_index == 1 && !ml_spawn_can_remove());
    spawn_successfully();
    CHECK(ml_spawn_request(id, root));
    lab.deadline = 0;
    step(actor);
    CHECK(ml_spawn_can_remove() && created == 4 && retired == 4);
    CHECK(ml_spawn_request(id, root));
    publish_root();
    step(actor);
    lab.deadline = 0;
    step(actor);
    CHECK(removed_index == 4 && ml_spawn_can_remove() && lab.last == points[3]);

    CHECK(ml_spawn_request(id, root));
    actor_pose.position[0] += 50;
    memcpy(actor + 0xd8, &actor_pose, sizeof actor_pose);
    step(actor);
    CHECK(!ml_spawn_busy() && ml_spawn_can_remove() && created == 5);
    CHECK(ml_spawn_request(id, root));
    unsigned revision = ml_spawn_world_revision();
    *(void **)(lab.game + 0x8982c40) = entities;
    step(actor);
    CHECK(ml_spawn_world_revision() != revision && !ml_spawn_can_remove() && !ml_spawn_busy());
    CHECK(ml_spawn_request(id, root));
    step(NULL);
    CHECK(!ml_spawn_busy() && retired == issued && *(LONG *)(setup + 0x18) == 1);
    step(actor);
    spawn_successfully();
    test_materials();
    test_fitting(chosen);
    test_donors(chosen);
    test_bristleback();
    test_combat();
    test_riding();
    /* Old manager misses unloading its copy and later publishes stale events.
       Neither event may expose that setup in the replacement manager. */
    test_manager_retirement();
    CHECK(!chosen->resident);
    observe((BYTE *)&manager_vtable, &group, true);
    CHECK(!chosen->resident);
    observe((BYTE *)&second_manager_vtable, &group, true);
    observe((BYTE *)&manager_vtable, &group, false);
    CHECK(chosen->resident == setup && chosen->owner == (BYTE *)&second_manager_vtable);
    observe((BYTE *)&second_manager_vtable, &group, false);
    CHECK(!chosen->resident);
    DeleteCriticalSection((void *)(actor + 0x298));
    VirtualFree(lab.game, 0, MEM_RELEASE);
    puts("Machine Lab machine and material streaming, inventory, stash and cancellation passed.");
    return 0;
}
