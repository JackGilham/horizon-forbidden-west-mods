#ifndef EXTENDED_FOCUS_GRAPPLE_DIAMOND_H
#define EXTENDED_FOCUS_GRAPPLE_DIAMOND_H
#include <stddef.h>

/* FocusTarget resources for Grapple Point and the deployed Grapple Bolt.
   Vents and power units can select the very same EffectComponentResource. */
static const Id grapple_point = {{0x9f,0x15,0x50,0x60,0xa1,0xe6,0x11,0xeb,0xa8,0x80,0xa4,0xbb,0x6d,0xba,0x11,0x16}};
static const Id grapple_bolt = {{0xae,0x68,0x7a,0xae,0x86,0xda,0x4c,0xb3,0x9f,0xf4,0x27,0x6f,0x23,0x74,0x95,0x73}};
static const Id diamond_effect = {{0xcb,0x8c,0x1c,0x7d,0x5d,0xb4,0x4e,0xb7,0xa6,0x63,0xee,0x45,0xda,0xdf,0x05,0x33}};

typedef struct { double position[3]; float basis[9]; } DiamondTransform;
_Static_assert(offsetof(DiamondTransform, basis) == 0x18, "FocusObjects relative transform");
typedef const Id *(*GetJointId)(Object joint);
typedef void (*SetJoint)(Object effect, const Id *joint);
typedef void (*SetTransform)(Object effect, const DiamondTransform *transform, BYTE relative);
static struct {
    Object (*by_id)(Object entity, const Id *id);
    Object (*by_resource)(Object entity, Object resource);
    Object (*attach)(Object entity, Object resource, const Id *id);
    void (*remove)(Object entity, Object effect);
    GetJointId *joint_id;
    SetJoint *set_joint;
    SetTransform *set_transform;
} diamond;

static BOOL init_diamond_entity_api(Object image)
{
    if (memcmp(image + 0x910430, "\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10", 10) ||
        memcmp(image + 0x961e40, "\x48\x85\xc9\x0f\x85\xa7\xe1\xff\xff\x33\xc0\xc3", 12) ||
        memcmp(image + 0x961e60, "\x48\x85\xc9\x74\x09\x48\x85\xd2\x0f\x85\xa2\xf8\xfe\xff", 14) ||
        memcmp(image + 0x9510d0, "\x4c\x8b\xdc\x55\x41\x56\x48\x81\xec\x88\x00\x00\x00", 13)) return FALSE;
    diamond.by_id = (void *)(image + 0x961e40);
    diamond.by_resource = (void *)(image + 0x961e60);
    diamond.attach = (void *)(image + 0x910430);
    diamond.remove = (void *)(image + 0x9510d0);
    return TRUE;
}

static BOOL init_diamond_script_api(Object base)
{
    if (memcmp(base + 0xbf70e54, "\x48\x8b\x4e\x50\xff\x15\x72\x8c\x5b\x04", 10) ||
        memcmp(base + 0xbf70e89, "\xff\x15\xb1\x6c\x5b\x04", 6) ||
        memcmp(base + 0xbf70e9a, "\xff\x15\x90\x6c\x5b\x04", 6)) return FALSE;
    diamond.joint_id = (void *)(base + 0x10529ad0);
    diamond.set_joint = (void *)(base + 0x10527b40);
    diamond.set_transform = (void *)(base + 0x10527b30);
    return TRUE;
}

static BOOL grapple_graph(Object focus, Object graph)
{
    Object profile = ptr(focus, 0x30);
    if (!diamond.attach || !diamond.joint_id || !profile) return FALSE;
    const Id *id = (const Id *)(profile + 8);
    if (!equal_id(id, &grapple_point) && !equal_id(id, &grapple_bolt)) return FALSE;
    Object res = ptr(graph, 0x28);
    return res && res != ptr(graph, 0x30) && equal_id((const Id *)(res + 8), &diamond_effect) && !res[0x128];
}

static Id pulse_diamond_id(Object entity)
{
    /* A separate component identity lets stock and pulse markers be removed
       independently even though both use the same effect resource. */
    static const BYTE salt[16] = {0x61,0xde,0xb7,0xe5,0xf0,0xb8,0x4c,0x82,0x85,0x47,0xcf,0xa1,0xee,0x25,0x6d,0x11};
    Id id;
    for (size_t i = 0; i < sizeof id.bytes; ++i) id.bytes[i] = entity[8 + i] ^ salt[i];
    return id;
}

static void update_diamond_component(Object entity, Object graph, BOOL show)
{
    _Alignas(16) Id id = pulse_diamond_id(entity);
    Object effect = diamond.by_id(entity, &id);
    if (effect) {
        Object resource = ptr(effect, 0x30);
        if (!show && ptr(effect, 0x48) == entity && resource &&
            equal_id((const Id *)(resource + 8), &diamond_effect)) diamond.remove(entity, effect);
        return;
    }
    if (!show || (*(DWORD *)(entity + 0x98) & 0xa0000000)) return;
    Object resource = ptr(graph, 0x28);
    if (diamond.by_resource(entity, resource) || !*diamond.joint_id ||
        !*diamond.set_joint || !*diamond.set_transform) return;
    const Id *joint = (*diamond.joint_id)(ptr(graph, 0x50));
    if (!joint) return;
    _Alignas(16) Id attachment = *joint;
    const float *offset = (const float *)(graph + 0x40);
    _Alignas(16) DiamondTransform transform = {{offset[0], offset[1], offset[2]}, {1,0,0,0,1,0,0,0,1}};
    effect = diamond.attach(entity, resource, &id);
    /* Adding the component can dispatch other graph events. Re-resolve its
       identity before each setter in case an event removed the component. */
    if (effect && diamond.by_id(entity, &id) == effect) {
        (*diamond.set_joint)(effect, &attachment);
        if (diamond.by_id(entity, &id) == effect) (*diamond.set_transform)(effect, &transform, 1);
    }
}

/* The native component calls can re-enter the graph. Coalesce same-entity
   requests and never hold a mod lock across a game call. Each graph pointer
   used here belongs to the current callback and is valid for its duration. */
typedef struct DiamondUpdate {
    Object entity;
    BOOL pending, hide;
    struct DiamondUpdate *next;
} DiamondUpdate;
static SRWLOCK diamond_lock = SRWLOCK_INIT;
static DiamondUpdate *diamond_updates;

static void sync_diamond(Object entity, Object graph, BOOL force_hide)
{
    AcquireSRWLockExclusive(&diamond_lock);
    for (DiamondUpdate *p = diamond_updates; p; p = p->next) {
        if (p->entity == entity) {
            p->pending = TRUE;
            p->hide = force_hide;
            ReleaseSRWLockExclusive(&diamond_lock);
            return;
        }
    }
    DiamondUpdate update = {entity, FALSE, force_hide, diamond_updates};
    diamond_updates = &update;
    do {
        BOOL hide = update.hide;
        update.pending = FALSE;
        ReleaseSRWLockExclusive(&diamond_lock);
        BOOL show = !hide && entity_has_visual(entity, GrappleDiamond);
        if (show) {
            Object focus = component(entity, game.focus);
            if (focus && ptr(focus, 0x48) == entity && grapple_graph(focus, graph))
                update_diamond_component(entity, graph, TRUE);
        } else {
            update_diamond_component(entity, graph, FALSE);
        }
        AcquireSRWLockExclusive(&diamond_lock);
    } while (update.pending);
    DiamondUpdate **link = &diamond_updates;
    while (*link != &update) link = &(*link)->next;
    *link = update.next;
    ReleaseSRWLockExclusive(&diamond_lock);
}
#endif
