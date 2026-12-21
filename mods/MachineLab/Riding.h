#pragma once

/* The game's own MakeHackedByEntity action supplies the override. It does
   not create rider animations or a seat. Require the actual player mount
   controller, its seat, use locations and matching override definition. */
typedef struct { BYTE **first, **end; } MountRange;
static struct {
    BYTE *game;
    BYTE *(*component)(BYTE *, BYTE *);
    MountRange *(*seats)(BYTE *, MountRange *);
    void (*override)(BYTE *, BYTE *, BYTE, BYTE);
    BYTE (*overridden)(BYTE *);
    BYTE *(*owner)(BYTE *);
} riding;

static bool init_riding(BYTE *game)
{
    if (memcmp(game+0x8fa230,"\x48\x89\x5c\x24\x08\x4c\x8b\x49\x18",9) ||
        memcmp(game+0xa121f0,"\x48\x89\x5c\x24\x08\x48\x89\x7c\x24\x10\x4c\x8b\x89\xb8\x00\x00\x00",17) ||
        memcmp(game+0x109b420,"\x48\x85\xc9\x0f\x84\xf4\x00\x00\x00\x48\x89\x5c\x24\x18",14) ||
        memcmp(game+0x109b448,"\x48\x8d\x15\xe1\x8f\x12\x01\x45\x0f\xb6\xf1\x41\x0f\xb6\xe8",15) ||
        memcmp(game+0x109be70,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x48\x8d\x99\x98\x02\x00",16) ||
        memcmp(game+0x10b4310,"\x48\x83\xec\x28\x48\x85\xc9\x75\x0a\x33\xd2\x48\x8b\xc2",14) ||
        memcmp(game+0x10b433d,"\x48\x8b\x88\x90\x00\x00\x00\x48\x85\xc9\x48\x8d\x41\xe0",14)) return false;
    riding.game=game;
    riding.component=(void *)(game+0x8fa230);
    riding.seats=(void *)(game+0xa121f0);
    riding.override=(void *)(game+0x109b420);
    riding.overridden=(void *)(game+0x109be70);
    riding.owner=(void *)(game+0x10b4310);
    return true;
}

static bool empty_seat(BYTE *entity, const LabFrame *frame, bool preparing)
{
    if (!riding.game) return false;
    CRITICAL_SECTION *lock=(void *)(entity+0x298);
    if (!TryEnterCriticalSection(lock)) return false;
    bool ready=false;
    BYTE *controller=riding.component(entity+0xa0,riding.game+0x21b6580);
    BYTE *definition=controller ? *(BYTE **)(controller+0x30) : NULL;
    if (!definition || *(BYTE **)(controller+0x48)!=entity || memcmp(definition+8,frame->controller,16)) goto done;
    if (preparing) {
        /* HorseCall reads the actor's EntityResource UUID after the
           override event. The spawn setup's own ticket is a different ref. */
        if (!entity_resolved(entity)) goto done;
        BYTE *component=riding.component(entity+0xa0,riding.game+0x21c4430);
        BYTE *settings=component ? *(BYTE **)(component+0x30) : NULL;
        if (!settings || !component[0x38] || *(BYTE **)(component+0x48)!=entity || memcmp(settings+8,frame->override_id,16) ||
            !riding.component(entity+0xa0,riding.game+0x2116480)) goto done;
        /* The override sets the robot's animation variable by index. Wait
           for the game to finish binding it to this rig before dispatch. */
        BYTE *animation=riding.component(entity+0xa0,riding.game+0x211c000);
        int index=*(int *)(component+0xd8);
        if (animation && (index<0 || index>=*(int *)(animation+0x50) || !*(BYTE **)(animation+0x58))) goto done;
    }
    MountRange seats={0};
    riding.seats(entity,&seats);
    if (!seats.first || !seats.end || seats.end<=seats.first || seats.end-seats.first>32) goto done;
    for (BYTE **ref=seats.first;ref!=seats.end;++ref) {
        BYTE *seat=*ref, *resource=seat ? *(BYTE **)(seat+0x30) : NULL;
        if (!resource || *(BYTE **)(seat+0x48)!=entity) goto done;
        if (memcmp(resource+0x20,definition+0x38,16)) continue;
        /* A queued mount/dismount is busy even before the rider is set. */
        ready=!seat[0x50] && seat[0x51]==3 && !*(BYTE **)(seat+0x58);
        break;
    }
done:
    LeaveCriticalSection(lock);
    return ready;
}

static void prepare_mount(BYTE *entity, BYTE *actor)
{
    /* Do not steal a machine from a rider or overwrite another owner.
       Use the default behavior mode and let Aloy mount normally. */
    if (!riding.overridden(entity)) riding.override(entity,actor,0,0);
}
