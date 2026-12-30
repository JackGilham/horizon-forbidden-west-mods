#pragma once

/* The game mixes vibration per pad at 312320 and later sends the strongest
   request to the device, whatever its type. Raise that request for a short
   pulse. It follows the player's vibration setting and stops on pause. */
enum Rumble { RUMBLE_BLOCK, RUMBLE_PARRY, RUMBLE_BREAK };
static const struct { float low, high; int ms; } rumbles[]={
    [RUMBLE_BLOCK]={.35f,.45f,90}, [RUMBLE_PARRY]={.85f,1.f,200}, [RUMBLE_BREAK]={1.f,.40f,280}
};
typedef struct { Object map; int index; } RumbleSlot;
static void (*mix_rumble)(Object, int, Object, Object, void *);
static void *(*rumble_slot)(Object, RumbleSlot *, Object *);
/* Start time shifted left by two, plus the kind. Zero is idle. */
static _Atomic ULONGLONG rumble_event;

static bool rumble_level(ULONGLONG now, float *low, float *high)
{
    ULONGLONG event=atomic_load_explicit(&rumble_event,memory_order_relaxed);
    if (!event) return false;
    int kind=(int)(event&3);
    ULONGLONG age=now-(event>>2);
    if (age>=(ULONGLONG)rumbles[kind].ms) return false;
    float t=(float)age/rumbles[kind].ms, level=(1-t*t)*cfg.rumble;
    *low=rumbles[kind].low*level;
    *high=rumbles[kind].high*level;
    return true;
}

static void rumble(enum Rumble kind)
{
    ULONGLONG now=GetTickCount64();
    float low, high;
    if (!(cfg.rumble>0) || !pad_in_use(now)) return;
    /* An ordinary block never softens a stronger pulse still playing. */
    if (kind==RUMBLE_BLOCK && rumble_level(now,&low,&high)) return;
    atomic_store_explicit(&rumble_event,now<<2|(ULONGLONG)kind,memory_order_relaxed);
}

static BYTE rumble_byte(BYTE current, float level, float volume)
{
    float value=level*volume;
    if (!(value>0)) return current;
    return max(current,(BYTE)(255*fminf(1,value)));
}

static void on_rumble(Object system, int player, Object device, Object position, void *query)
{
    mix_rumble(system,player,device,position,query);
    float low, high;
    if (!device || player || !system || system!=ptr(game,0x897a570) ||
        !rumble_level(GetTickCount64(),&low,&high)) return;
    Object volume=ptr(system,0x38);
    bool sent=false;
    /* The mixer updates its map under this same shared lock. */
    AcquireSRWLockShared((SRWLOCK *)(system+8));
    if (system[0] && volume) {
        RumbleSlot slot={0};
        rumble_slot(system+0x20,&slot,&device);
        Object entries=ptr(slot.map,0);
        if (entries && slot.index>=0 && slot.index<integer(slot.map,0xc) && integer(entries+slot.index*0x18,0x10)) {
            Object entry=entries+slot.index*0x18;
            entry[8]=rumble_byte(entry[8],low,number(volume,0x10));
            entry[9]=rumble_byte(entry[9],high,number(volume,0x14));
            sent=true;
        }
    }
    ReleaseSRWLockShared((SRWLOCK *)(system+8));
    if (sent) notice(PAD_RUMBLE);
}
