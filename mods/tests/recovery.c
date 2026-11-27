#include "../RecoverDetachedMachineParts/RecoverDetachedMachineParts.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { BYTE data[0x300]; unsigned types; } FixtureEntity;
enum { BODY=1, STATE=2, STIMULUS=4, CARGO=8, PICKUP=16, LOOT=32, DISMANTLE=64, SCRIPT=128 };
static FixtureEntity carcass, player, horn, pod, crate, far_part, attached, tool, frame;
static BYTE world_data[0x2000], inventory[160], menu[512], settings[240], resource[256], pickup_component[80], types[8];
static Object world_ptr = world_data;
static PickupRegistry registry;
static SRWLOCK registry_lock = SRWLOCK_INIT;
static void *query_table[3];
static Object entries[8];
static struct { Object entity; CenterQuery *msg; } queue_items[32];
static unsigned queued, destroyed, places, native_takes, unrelated;
static BOOL dead_body = TRUE, drain = TRUE;

static void set_ptr(Object at, size_t offset, Object value) { memcpy(at + offset, &value, sizeof value); }
static Object find_component(Object table, Object type)
{
    FixtureEntity *actor = (FixtureEntity *)(table - 0xa0);
    unsigned mask = 1u << (type - types);
    if (!(actor->types & mask)) return NULL;
    return mask == PICKUP ? pickup_component : table;
}
static unsigned char is_dead(Object owner) { return owner == carcass.data && dead_body; }
static Transform *get_transform(Transform *out, Object entity)
{
    memset(out, 0, sizeof *out);
    memcpy(&out->position, entity + 0xd8, sizeof(Position));
    out->orientation[4] = 1;
    return out;
}
static void place(Object entity, const Transform *out, unsigned char align)
{
    assert(!align && out->orientation[4] == 1);
    memcpy(entity + 0xd8, &out->position, sizeof(Position));
    ++places;
}
static unsigned char take(Object p, unsigned char all) { assert(p == menu); ++native_takes; return all; }
static CenterQuery *make_query(Object type)
{
    assert(type == game.center_type);
    CenterQuery *msg = calloc(1, sizeof *msg);
    assert(msg);
    msg->vtable = game.center_vtable;
    return msg;
}
static void destroy_query(CenterQuery *msg, unsigned flags) { assert(flags == 1); ++destroyed; free(msg); }
static void send_owned(Object entity, CenterQuery **msg, int mode)
{
    if (mode == 1) {
        assert(queued < 32);
        queue_items[queued].entity = entity;
        queue_items[queued++].msg = *msg;
    } else {
        assert(mode == 0);
        ++unrelated;
        destroy_query(*msg, 1);
    }
    *msg = NULL;
}
static void native_tick(Object which, float elapsed)
{
    assert(which && elapsed >= 0);
    if (!drain) return;
    unsigned n = queued;
    queued = 0;
    for (unsigned i = 0; i < n; ++i) {
        if (!queue_items[i].entity) /* The game has cleared the receiver's weak reference. */
            destroy_query(queue_items[i].msg, 1);
        else
            dispatch_for_caller(queue_items[i].entity, &queue_items[i].msg, 0, game.queued_return);
    }
}
static void next_tick(void) { tick_queue(world_ptr + 0x1e28, 0.016f); }
static void init_entity(FixtureEntity *e, unsigned flags, double x)
{
    e->types = flags;
    *(DWORD *)(e->data + 0x98) = 0x1a844882;
    memcpy(e->data + 0xd8, &x, sizeof x);
    InitializeCriticalSection((CRITICAL_SECTION *)(e->data + 0x298));
}
static void position_x(FixtureEntity *e, double x) { memcpy(e->data + 0xd8, &x, sizeof x); }
int main(void)
{
    init_entity(&carcass, BODY, 10); init_entity(&player, 0, 12);
    init_entity(&horn, STIMULUS|PICKUP, -65); /* exactly 75 from the carcass, 77 from Aloy */
    init_entity(&pod, CARGO|LOOT, 65); init_entity(&crate, LOOT, 20);
    init_entity(&far_part, CARGO|DISMANTLE, 85.0001); init_entity(&attached, CARGO|LOOT, 20);
    init_entity(&tool, STIMULUS|SCRIPT|PICKUP, 30); init_entity(&frame, 0, 15);
    set_ptr(attached.data, 0x80, carcass.data);
    set_ptr(menu, 0x120, carcass.data); set_ptr(menu, 0x148, inventory + 0x20); set_ptr(inventory, 0x48, player.data);
    set_ptr(pickup_component, 0x30, settings); set_ptr(settings, 0xc8, resource);
    *(int *)(settings + 0xd0) = 1;
    resource[0xd2] = 6;
    entries[0]=horn.data; entries[1]=pod.data; entries[2]=crate.data; entries[3]=far_part.data;
    entries[4]=attached.data; entries[5]=frame.data; entries[6]=carcass.data;
    registry=(PickupRegistry){7,8,entries};
    InitializeCriticalSection((CRITICAL_SECTION *)(world_data + 0x1e50));
    game.world=&world_ptr; game.pickups=&registry; game.pickup_lock=&registry_lock;
    game.dead=is_dead; game.component=find_component; game.take_all=take; game.place_on=place;
    game.tick_queue=native_tick; game.send_owned=send_owned; game.new_message=make_query; game.get_transform=get_transform;
    game.robot_catalog=types; game.robot_state=types+1; game.robot_part=types+2; game.cargo=types+3;
    game.pickup=types+4; game.loot=types+5; game.dismantle=types+6; game.scripted=types+7;
    query_table[1]=(void *)destroy_query; game.center_vtable=(Object)query_table;
    game.center_type=types; game.queued_return=frame.data;
    dead_body=FALSE; assert(recover_at_carcass(menu,1)); dead_body=TRUE;
    assert(!recover_at_carcass(menu,0)); carcass.types=0; assert(recover_at_carcass(menu,1));
    assert(!active_sweeps && native_takes==3); carcass.types=STATE;
    resource[0xd2]=3; assert(part_kind(tool.data)==NONE); resource[0xd2]=6;
    assert(recover_at_carcass(menu,1)); assert(active_sweeps==1);
    set_ptr(menu,0x120,NULL); /* Stock loot has closed the only interaction. */
    AcquireSRWLockExclusive(&registry_lock); next_tick(); assert(!queued && active_sweeps==1);
    ReleaseSRWLockExclusive(&registry_lock); next_tick(); assert(queued==2);
    next_tick(); assert(!queued && !active_sweeps && places==2 && destroyed==2);
    assert(memcmp(horn.data+0xd8,pod.data+0xd8,sizeof(Position))!=0); /* same low UUID bits */
    assert(pod.types==(CARGO|LOOT) && *(DWORD *)(pod.data+0x18)==0);
    set_ptr(menu,0x120,carcass.data);
    recover_at_carcass(menu,1); next_tick(); next_tick(); assert(places==2); /* already near */
    position_x(&pod,40); position_x(&horn,20);
    recover_at_carcass(menu,1); next_tick(); assert(queued==2);
    queue_items[0].entity=NULL; next_tick(); assert(places==3);
    for (int i=0;i<DELIVERY_TICKS;++i) next_tick();
    assert(!active_sweeps); /* dropped native callback still finishes the batch */
    position_x(&pod,40); position_x(&horn,20);
    recover_at_carcass(menu,1); next_tick(); assert(queued==2);
    entries[1]=NULL; /* pickup was already collected; the entity itself still exists */
    next_tick(); assert(places==4 && !active_sweeps);
    entries[1]=pod.data; position_x(&horn,40);
    recover_at_carcass(menu,1); next_tick(); assert(queued==2);
    AcquireSRWLockExclusive(&registry_lock); next_tick(); ReleaseSRWLockExclusive(&registry_lock);
    next_tick(); next_tick(); assert(places==6 && !active_sweeps);
    position_x(&horn,40); position_x(&pod,40); recover_at_carcass(menu,1); next_tick();
    position_x(&horn,90); *(DWORD *)(pod.data+0x98)=0x30000000; next_tick(); assert(places==6);
    CenterQuery *normal=make_query(types); dispatch_for_caller(horn.data,&normal,0,game.queued_return);
    assert(!normal && unrelated==1);
    normal=make_query(types); normal->marker=query_marker; normal->cookie=(uintptr_t)&query_marker;
    dispatch_for_caller(horn.data,&normal,0,carcass.data); assert(unrelated==2);
    recovery_radius_squared = 90.0 * 90.0;
    Position boundary = {{100, 0, 0}}; /* Exactly 90 from the carcass on all three axes. */
    memcpy(horn.data + 0xd8, &boundary, sizeof boundary);
    recover_at_carcass(menu,1); next_tick(); assert(queued==2);
    position_x(&far_part,100.1); /* Left the configured radius before delivery. */
    next_tick(); assert(places==7 && !active_sweeps);
    puts("Default and custom recovery radius, searchable pod, contention and dispatch fixtures passed.");
    return 0;
}
