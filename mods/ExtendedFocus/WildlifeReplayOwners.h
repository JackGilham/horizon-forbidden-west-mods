#ifndef EXTENDED_FOCUS_WILDLIFE_REPLAY_OWNERS_H
#define EXTENDED_FOCUS_WILDLIFE_REPLAY_OWNERS_H

typedef struct {
    SRWLOCK lock;
    ActivePulse *head;
} WildlifeReplayBucket;

static WildlifeReplayBucket wildlife_replay_buckets[BUCKETS];
enum { WildlifeTint = 1, ObjectTint = 2, GrappleDiamond = 4 };

static WildlifeReplayBucket *wildlife_replay_bucket(Object entity)
{
    uintptr_t bits = (uintptr_t)entity >> 4;
    return &wildlife_replay_buckets[(bits ^ (bits >> 8) ^ (bits >> 16)) & (BUCKETS - 1)];
}

/* Call under the active slot's lock, before unlinking or republishing its
   weak target. No other active slot's lock is acquired. */
static void wildlife_replay_end(ActivePulse *slot)
{
    if (!slot->replay_entity) return;
    WildlifeReplayBucket *bucket = wildlife_replay_bucket(slot->replay_entity);
    AcquireSRWLockExclusive(&bucket->lock);
    ActivePulse *head = __atomic_load_n(&bucket->head, __ATOMIC_RELAXED);
    if (head == slot) {
        __atomic_store_n(&bucket->head, slot->replay_next, __ATOMIC_RELEASE);
    } else {
        for (ActivePulse *p = head; p; p = p->replay_next) {
            if (p->replay_next == slot) {
                p->replay_next = slot->replay_next;
                break;
            }
        }
    }
    slot->replay_entity = NULL;
    slot->replay_next = NULL;
    slot->visuals = 0;
    ReleaseSRWLockExclusive(&bucket->lock);
}

/* One embedded node per active slot. Duplicate graph slots can independently
   retain ownership of the same entity. */
static BOOL set_pulse_visuals(ActivePulse *slot, Object entity, unsigned visuals)
{
    if (!visuals || !entity || __atomic_load_n(&slot->weak.target, __ATOMIC_ACQUIRE) != entity + 0x20) {
        wildlife_replay_end(slot);
        return FALSE;
    }
    if (slot->replay_entity == entity && slot->visuals == visuals) return TRUE;
    if (slot->replay_entity && slot->replay_entity != entity) wildlife_replay_end(slot);
    WildlifeReplayBucket *bucket = wildlife_replay_bucket(entity);
    AcquireSRWLockExclusive(&bucket->lock);
    slot->visuals = visuals;
    if (!slot->replay_entity) {
        slot->replay_next = __atomic_load_n(&bucket->head, __ATOMIC_RELAXED);
        slot->replay_entity = entity;
        __atomic_store_n(&bucket->head, slot, __ATOMIC_RELEASE);
    }
    ReleaseSRWLockExclusive(&bucket->lock);
    return TRUE;
}

static BOOL wildlife_replay_begin(ActivePulse *slot, Object entity)
{
    return set_pulse_visuals(slot, entity, WildlifeTint);
}

/* The renderer supplies the live shader or material component. Use its current owner
   and the engine-managed weak key, without following a cached game pointer
   or taking an active pulse lock on the render thread. */
static BOOL entity_has_visual(Object entity, unsigned mask)
{
    if (!entity) return FALSE;
    WildlifeReplayBucket *bucket = wildlife_replay_bucket(entity);
    if (!__atomic_load_n(&bucket->head, __ATOMIC_ACQUIRE)) return FALSE;
    BOOL found = FALSE;
    AcquireSRWLockShared(&bucket->lock);
    for (ActivePulse *p = __atomic_load_n(&bucket->head, __ATOMIC_RELAXED); p; p = p->replay_next) {
        if ((p->visuals & mask) && p->replay_entity == entity &&
            __atomic_load_n(&p->weak.target, __ATOMIC_ACQUIRE) == entity + 0x20) {
            found = TRUE;
            break;
        }
    }
    ReleaseSRWLockShared(&bucket->lock);
    return found;
}
static BOOL pulse_visual_owner(Object component, BOOL object_only)
{
    return component && entity_has_visual(ptr(component, 0x48), object_only ? ObjectTint : WildlifeTint | ObjectTint);
}
#define wildlife_replay_owner(shader) pulse_visual_owner((shader), FALSE)
#endif
