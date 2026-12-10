#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <MinHook.h>
#include <string.h>
#include "WheelSound.h"

typedef unsigned char *Object;
typedef void (*Notify)(Object owner, Object reward);
typedef struct { Notify notify; int adjustment; int padding; } Notification;
_Static_assert(sizeof(Notification) == 16, "native combat notification descriptor");

static Object image;
static void (*stock_equip)(Object, Object);
static void (*stock_dispatch)(Object, const Notification *, Object *);
static void (*stock_tier)(Object, int);
static Notify stock_notify;

static Object pointer_at(Object p, size_t offset) { return *(Object *)(p + offset); }

/* Only the local player's wheel creates a pending entry. Native requests from
   other sources, including Skills, supersede it even when they select the same
   reward. Stored identities are compared only; they are never dereferenced. */
static SRWLOCK pending_lock = SRWLOCK_INIT;
static struct { Object combat, reward; unsigned char identity[16]; } pending;
typedef struct { Object combat, reward; } WheelRequest;
static _Thread_local WheelRequest committing;
static _Thread_local Object notifying;

static void request(Object combat, Object reward, bool wheel, bool retry)
{
    AcquireSRWLockExclusive(&pending_lock);
    if (wheel) {
        pending.combat = combat;
        pending.reward = reward;
        memcpy(pending.identity, combat + 8, sizeof pending.identity);
    } else if (pending.combat == combat) {
        wheel = retry && combat[0x60] && pending.reward == reward &&
                pointer_at(combat, 0x58) == reward &&
                !memcmp(pending.identity, combat + 8, sizeof pending.identity);
        if (!wheel) pending.combat = NULL;
    }
    ReleaseSRWLockExclusive(&pending_lock);

    WheelRequest prior = committing;
    committing = wheel ? (WheelRequest){combat, reward} : (WheelRequest){0};
    stock_equip(combat, reward);
    committing = prior;
    if (wheel && (!combat[0x60] || pointer_at(combat, 0x58) != reward)) {
        AcquireSRWLockExclusive(&pending_lock);
        if (pending.combat == combat && pending.reward == reward) pending.combat = NULL;
        ReleaseSRWLockExclusive(&pending_lock);
    }
}

void wheel_sound_request(Object combat, Object reward)
{
    request(combat, reward, true, false);
}

static void native_equip(Object combat, Object reward)
{
    request(combat, reward, false, __builtin_return_address(0) == image + 0x100c77f);
}

/* Native dispatch can call immediately or copy this callback into a queued
   message. The callback runs synchronously through the HUD subscribers once
   delivered, even if another request or a save load happened meanwhile. */
static void wheel_notification(Object owner, Object reward)
{
    Object previous = notifying;
    notifying = reward;
    stock_notify(owner, reward);
    notifying = previous;
}

static void dispatch(Object combat, const Notification *event, Object *reward)
{
    if (committing.combat == combat && reward && *reward && committing.reward == *reward &&
        event->notify == stock_notify) {
        Notification copy = *event;
        copy.notify = wheel_notification;
        stock_dispatch(combat, &copy, reward);
    } else stock_dispatch(combat, event, reward);
}

static Object chime_item(Object timeline)
{
    /* Time-zero key 20156:1703 references this sound item in each of the
       three Valor availability timelines. Other keys run normally. */
    static const unsigned char sound_id[16] = {
        0xf7,0xa9,0xe6,0x6e,0xca,0x7d,0x4b,0x75,0x89,0x6f,0x19,0x27,0x99,0x7f,0x5e,0x6f
    };
    if (!timeline || pointer_at(timeline, 0) != image + 0x19a0718) return NULL;
    int count = *(int *)(timeline + 0x38);
    Object keys = pointer_at(timeline, 0x40);
    if (!keys || count <= 0 || count > 32) return NULL;
    for (int i = 0; i < count; ++i) {
        Object key = keys + 16 * i, item = pointer_at(key, 8);
        if (*(float *)key != 0 || !item || pointer_at(item, 0) != image + 0x199fbb8) continue;
        Object resource = pointer_at(item, 0x20);
        if (resource && pointer_at(resource, 0) == image + 0x199f928 &&
            !memcmp(resource + 8, sound_id, sizeof sound_id)) return item;
    }
    return NULL;
}

static bool armed(Object item) { return item && item[0x36] && !item[0x35] && !item[0x34]; }

static void apply_tier(Object hud, int tier, bool from_equip)
{
    if (!from_equip || !notifying || notifying != pointer_at(hud, 0xb8) || tier <= 0) {
        stock_tier(hud, tier);
        return;
    }
    /* These are exactly the timelines started by 0x144b030 at this tier. */
    Object sounds[] = {
        tier == 1 ? chime_item(pointer_at(hud, 0xc8)) : NULL,
        chime_item(pointer_at(hud, tier == *(int *)(notifying + 0x38) ? 0xd8 : 0xd0))
    };
    bool already_armed[] = {armed(sounds[0]), armed(sounds[1])};
    stock_tier(hud, tier);
    for (size_t i = 0; i < ARRAYSIZE(sounds); ++i) {
        if (already_armed[i] || !armed(sounds[i])) continue;
        /* Stop(false) disarms only the newly queued play. A natural charge
           chime already waiting for the HUD tick survives this equip. */
        void (*stop)(Object, bool) = (void *)pointer_at(pointer_at(sounds[i], 0), 0x30);
        stop(sounds[i], false);
    }
}

static void set_tier(Object hud, int tier)
{
    apply_tier(hud, tier, __builtin_return_address(0) == image + 0x144ae87);
}

bool wheel_sound_matches(Object module, uintptr_t relocated_base)
{
    return module &&
        !memcmp(module + 0xffec10, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20", 10) &&
        !memcmp(module + 0x100c773, "\x48\x8b\x53\x58\x48\x8b\xcb\xe8\x91\x24\xff\xff", 12) &&
        !memcmp(module + 0xfff23b, "\x48\x8d\x05\x1e\x1e\x00\x00", 7) &&
        !memcmp(module + 0xfff260, "\xe8\x1b\xe6\x00\x00", 5) &&
        !memcmp(module + 0x100d880, "\x48\x89\x74\x24\x20\x41\x56\x48\x83\xec\x50", 11) &&
        !memcmp(module + 0x144ae82, "\xe8\xa9\x01\x00\x00", 5) &&
        !memcmp(module + 0x144b030, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20", 10) &&
        (uintptr_t)pointer_at(module, 0x199fbb8 + 0x30) == relocated_base + 0x14b3cb0 &&
        (uintptr_t)pointer_at(module, 0x199fbb8 + 0x50) == relocated_base + 0x14b14b0 &&
        (uintptr_t)pointer_at(module, 0x19a0718 + 0x28) == relocated_base + 0x14b33e0;
}

typedef struct { unsigned offset; void *replacement; void **original; } Hook;
static const Hook hooks[] = {
    {0xffec10, (void *)native_equip, (void **)&stock_equip},
    {0x100d880, (void *)dispatch, (void **)&stock_dispatch},
    {0x144b030, (void *)set_tier, (void **)&stock_tier}
};
static bool created[ARRAYSIZE(hooks)];

bool wheel_sound_prepare(Object module)
{
    if (image || !wheel_sound_matches(module, (uintptr_t)module)) return false;
    image = module;
    stock_notify = (Notify)(image + 0x1001060);
    for (size_t i = 0; i < ARRAYSIZE(hooks); ++i) {
        if (MH_CreateHook(image + hooks[i].offset, hooks[i].replacement, hooks[i].original) != MH_OK)
            return false;
        created[i] = true;
    }
    return true;
}

bool wheel_sound_queue(void)
{
    for (size_t i = 0; i < ARRAYSIZE(hooks); ++i)
        if (!created[i] || MH_QueueEnableHook(image + hooks[i].offset) != MH_OK) return false;
    return true;
}

void wheel_sound_remove(void)
{
    for (int attempt = 0; attempt < 2; ++attempt) {
        bool restored = true;
        for (size_t i = 0; i < ARRAYSIZE(hooks); ++i) {
            if (!created[i]) continue;
            MH_STATUS status = MH_RemoveHook(image + hooks[i].offset);
            if (status == MH_OK || status == MH_ERROR_NOT_CREATED) created[i] = false;
            else restored = false;
        }
        if (restored) { image = NULL; return; }
    }
    OutputDebugStringA("Valor Surge Switcher: could not remove all sound hooks during startup rollback.");
}
