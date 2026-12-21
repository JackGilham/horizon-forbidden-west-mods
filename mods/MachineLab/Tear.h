#pragma once
#include "Loadouts.h"

/* The series is chosen by the host, including the tear threshold, protection
   and damage type. A tear program receives the host entity and absolute part
   index as inputs. Its own overrides supply the detached entity, loose mesh,
   amount, pickup, loot or heavy weapon. Never edit a shared override, substitute
   a destruction reaction, or trigger a second spawn from an enable event. */
typedef struct TearLink {
    struct TearLink *next;
    BYTE *entity, *series, *host, *donor, *model, *manager;
    BYTE entity_id[16];
    int index;
    bool running, used, retired;
} TearLink;

static struct {
    BYTE *game;
    void (*reaction)(BYTE *,int,BYTE *,float,float);
    BYTE *(*instance)(BYTE *);
    TearLink *links[64];
    volatile LONG count, drops;
    bool ready;
} tearing;
static SRWLOCK tear_lock=SRWLOCK_INIT;
static _Thread_local TearLink *current_tear;

static BYTE *tear_program(BYTE *setup, int machine, const LabTear *profile, BYTE **series_out)
{
    BYTE *g=tearing.game;
    if (!profile || !setup || !g || profile->graph>=ARRAYSIZE(lab_graphs)) return NULL;
    const LabGraph *graph=lab_graphs+profile->graph;
    BYTE *hit=unique_resource(setup+0x68,g+0x19444e0,lab_hit_assets[machine]);
    BYTE *series=hit ? unique_resource(hit+0xc0,g+0x19447f0,profile->series) : NULL;
    if (!series || *(int *)(series+0x70)!=1 || *(int *)(series+0x74)<1 || !*(BYTE ***)(series+0x78)) return NULL;
    BYTE *reaction=**(BYTE ***)(series+0x78);
    if (!reaction || *(BYTE **)reaction!=g+0x1945460 || reaction[0xe0]) return NULL;
    BYTE *program=*(BYTE **)(reaction+0x90);
    if (!program || *(BYTE **)program!=g+0x184e960 || *(BYTE **)(program+0x20)!=g+0x184e900 ||
        memcmp(program+8,profile->override_id,16)) return NULL;
    BYTE *code=*(BYTE **)(program+0x40);
    if (!code || memcmp(code+8,graph->program,16)) return NULL;
    int count=*(int *)(program+0x30);
    BYTE **vars=*(BYTE ***)(program+0x38);
    if (!vars || count<=0 || count>128 || count>*(int *)(program+0x34)) return NULL;
    for (int i=0;i<count;++i) {
        BYTE *v=vars[i];
        if (!v || *(BYTE **)v!=g+0x1826d58 || memcmp(v+0x20,graph->loose,16)) continue;
        BYTE *loose=*(BYTE **)(v+0x40);
        if (!loose || *(BYTE **)loose!=g+(graph->pickup ? 0x18b0f70 : 0x18c1498)) return NULL;
        if (series_out) *series_out=series;
        return program+0x20;
    }
    return NULL;
}

static TearLink **tear_bucket(BYTE *entity, int index)
{
    return tearing.links+((((uintptr_t)entity>>5)^(unsigned)index)%ARRAYSIZE(tearing.links));
}

static void register_tear(TearLink *link)
{
    AcquireSRWLockExclusive(&tear_lock);
    TearLink **bucket=tear_bucket(link->entity,link->index);
    link->next=*bucket;
    *bucket=link;
    InterlockedIncrement(&tearing.count);
    ReleaseSRWLockExclusive(&tear_lock);
}

/* Separate allocation keeps the link stable while the game thread compacts
   its model array. A running callback keeps its donor stream until it returns.
   Neither an actor lock nor a native call is taken under tear_lock. */
static bool withdraw_tear(TearLink **slot)
{
    TearLink *link=*slot;
    if (!link) return true;
    AcquireSRWLockExclusive(&tear_lock);
    link->retired=true;
    bool idle=!link->running;
    if (idle) {
        TearLink **item=tear_bucket(link->entity,link->index);
        while (*item && *item!=link) item=&(*item)->next;
        if (*item) {
            *item=link->next;
            InterlockedDecrement(&tearing.count);
        }
    }
    ReleaseSRWLockExclusive(&tear_lock);
    if (idle) { free(link); *slot=NULL; }
    return idle;
}

static TearLink *claim_tear(BYTE *active, int reaction, BYTE *damage)
{
    if (!active || reaction!=0 || !damage || !InterlockedCompareExchange(&tearing.count,0,0)) return NULL;
    BYTE *entity=*(BYTE **)(active+0x178), *series=*(BYTE **)(active+0x170);
    int index=*(int *)(damage+0x68);
    TearLink *found=NULL;
    AcquireSRWLockExclusive(&tear_lock);
    for (TearLink *link=*tear_bucket(entity,index);link;link=link->next) {
        if (link->entity!=entity || link->series!=series || link->index!=index ||
            link->running || link->retired ||
            link->manager!=*(BYTE **)(tearing.game+0x8982a88)) continue;
        link->running=true;
        found=link;
        break;
    }
    ReleaseSRWLockExclusive(&tear_lock);
    if (!found) return NULL;
    CRITICAL_SECTION *lock=(void *)(entity+0x298);
    if (TryEnterCriticalSection(lock)) {
        BYTE *model=*(BYTE **)(entity+0xc8);
        bool valid=!memcmp(found->entity_id,entity+8,16) && model && *(BYTE **)(model+0x48)==entity &&
            index>=0 && index<4096 && index<*(int *)(model+0x58) && *(BYTE **)(model+0x60) &&
            *(BYTE **)(*(BYTE **)(model+0x60)+index*0x140+0xc8)==found->model;
        LeaveCriticalSection(lock);
        if (valid) return found;
    }
    AcquireSRWLockExclusive(&tear_lock);
    found->running=false;
    ReleaseSRWLockExclusive(&tear_lock);
    return NULL;
}

static void lab_reaction(BYTE *active, int index, BYTE *damage, float severity, float duration)
{
    TearLink *outer=current_tear, *link=claim_tear(active,index,damage);
    current_tear=link;
    tearing.reaction(active,index,damage,severity,duration);
    current_tear=outer;
    if (link) {
        AcquireSRWLockExclusive(&tear_lock);
        link->running=false;
        ReleaseSRWLockExclusive(&tear_lock);
    }
}

static BYTE *make_tear_instance(BYTE *program, const void *caller)
{
    TearLink *link=current_tear;
    if (link && program==link->host && link->manager==*(BYTE **)(tearing.game+0x8982a88) &&
        caller==tearing.game+0x10a9ffb) {
        current_tear=NULL;
        /* A repeated signal for the still-installed private row must not
           also issue a host pickup. The caller accepts an empty instance. */
        if (link->used) return NULL;
        BYTE *instance=tearing.instance(link->donor);
        if (instance) {
            link->used=true;
            InterlockedIncrement(&tearing.drops);
            return instance;
        }
    }
    return tearing.instance(program);
}

static BYTE *lab_tear_instance(BYTE *program)
{
    return make_tear_instance(program,__builtin_return_address(0));
}

static void init_tears(BYTE *g)
{
    if (*(BYTE **)(g+0x19444e0)!=g+0x1098ae0 || *(BYTE **)(g+0x19447f0)!=g+0x1098ca0 ||
        *(BYTE **)(g+0x1945460)!=g+0x1098c90 || *(BYTE **)(g+0x184e960)!=g+0x44f270 ||
        *(BYTE **)(g+0x184e908)!=g+0x44f600 || *(BYTE **)(g+0x1826d58)!=g+0x2b9090 ||
        *(BYTE **)(g+0x18b0f70)!=g+0x9798b0 ||
        memcmp(g+0x10a98b0,"\x48\x8b\xc4\x4c\x89\x40\x18\x89\x50\x10\x48\x89\x48\x08\x55\x41",16) ||
        memcmp(g+0x10a9ff8,"\xff\x50\x08\x48\x89\x44\x24\x78\x4c\x8b\xc8\x48\x85\xc0\x0f\x84",16) ||
        memcmp(g+0x44f600,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x48\x8b\xf9\x48\x8b\x49",16)) return;
    BYTE *run=g+0x10a98b0, *make=g+0x44f600;
    tearing.game=g;
    if (MH_CreateHook(make,(void *)lab_tear_instance,(void **)&tearing.instance)!=MH_OK) return;
    if (MH_CreateHook(run,(void *)lab_reaction,(void **)&tearing.reaction)!=MH_OK) {
        MH_RemoveHook(make);
        return;
    }
    if (MH_EnableHook(make)!=MH_OK || MH_EnableHook(run)!=MH_OK) {
        MH_RemoveHook(run);
        MH_RemoveHook(make);
        return;
    }
    tearing.ready=true;
}
