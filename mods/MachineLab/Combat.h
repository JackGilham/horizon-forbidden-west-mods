#pragma once

/* Only game-thread work here. A weapon mode in a streamed setup describes a
   weapon, it is not a live ejector. A real ejector expects the original
   animation, joints, AI action and weapon manager. Use the donor's fire
   parameters and damage through the game's entity damage path instead. */
static struct {
    BYTE (*dead)(BYTE *);
    int (*state)(BYTE *);
    void (*threat)(BYTE *,BYTE *,BYTE *,int *,float *,BYTE *,BYTE *);
    void (*disable)(BYTE *,BYTE *,BYTE);
    void (*damage)(BYTE *,BYTE *,BYTE,BYTE *,BYTE *,const double *,const float *,float,BYTE *,BYTE *,BYTE);
    BYTE *(*particles)(BYTE *,BYTE,void *,const Placement *);
    void (*emit)(BYTE *);
    bool (*present)(uint64_t,const double *,const double *,float,bool,bool);
    unsigned shots, impacts, flashes;
    bool ready;
} combat;

#include "DrawMeshes.h"

static void init_combat(BYTE *g)
{
    if (!riding.game || *(BYTE **)(g+0x197b278)!=g+0x12eca00 || *(BYTE **)(g+0x1975258)!=g+0x12b84b0 ||
        *(BYTE **)(g+0x1975660)!=g+0x12b40f0 || *(BYTE **)(g+0x18a8098)!=g+0x8fa210 ||
        memcmp(g+0x9c8720,"\x48\x83\xec\x28\x48\x85\xc9\x75\x07\x33\xc0\x48\x83\xc4",14) ||
        memcmp(g+0x9be230,"\x48\x85\xc9\x74\x7d\x56\x41\x56\x41\x57\x48\x83\xec\x20",14) ||
        memcmp(g+0x962220,"\x48\x85\xc9\x74\x0c\x8b\x81\x98\x00\x00\x00\xc1\xe8\x08",14) ||
        memcmp(g+0xff80a0,"\x48\x85\xc9\x74\x51\x48\x89\x5c\x24\x08\x57\x48\x83\xec",14) ||
        memcmp(g+0x953e20,"\x48\x85\xc9\x0f\x84\x4e\x01\x00\x00\x48\x8b\xc4\x48\x89",14) ||
        memcmp(g+0x126923d,"\xc7\x83\x10\x03\x00\x00\x36\x00\x00\x00",10)) return;
    combat.dead=(void *)(g+0x962220);
    combat.state=(void *)(g+0x9c8720);
    combat.threat=(void *)(g+0x9be230);
    combat.disable=(void *)(g+0xff80a0);
    combat.damage=(void *)(g+0x953e20);
    init_projection(g);
    if (!projection.player || *(BYTE **)(g+0x1975c28)!=g+0x12a2560 || !init_mesh_observer(g)) return;
    combat.present=queue_cue;
    combat.ready=true;
    if (*(BYTE **)(g+0x184f1b8)==g+0x4569c0 &&
        !memcmp(g+0x142a420,"\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18\x48\x89\x74\x24\x20",15) &&
        !memcmp(g+0x45e4f0,"\x48\x8b\xc4\x53\x48\x81\xec\x10\x01\x00\x00",11)) {
        combat.particles=(void *)(g+0x142a420);
        combat.emit=(void *)(g+0x45e4f0);
    }
}

static Shot *read_gun(BYTE *setup, const LabWeapon *w)
{
    BYTE *g=lab.game;
    BYTE *mode=unique_resource(setup+0x68,g+0x197b278,w->mode);
    BYTE *e=mode ? *(BYTE **)(mode+0x70) : NULL;
    if (!e || *(BYTE **)e!=g+(w->beam ? 0x1975660 : 0x1975258)) return NULL;
    BYTE *settings;
    if (w->beam) {
        /* Only the tail laser's single InitialHitDamageSettings entry. */
        if (*(int *)(e+0x1d0)!=1 || *(int *)(e+0x1d4)<1 || !*(BYTE ***)(e+0x1d8)) return NULL;
        settings=**(BYTE ***)(e+0x1d8);
    } else settings=*(BYTE **)(e+0x1e0);
    if (!settings || *(BYTE **)settings!=g+0x18a8098 || memcmp(settings+8,w->damage,16) ||
        !*(BYTE **)(settings+0x20)) return NULL;
    float interval=*(float *)(e+0x2c), minimum=*(float *)(e+0x98), maximum=*(float *)(e+0x9c);
    float speed=w->beam ? 0 : *(float *)(e+0x1ec);
    if (!(minimum>=0 && maximum>minimum && maximum<=500 && interval>=0.005f && interval<=5) ||
        (!w->beam && !(speed>1 && speed<5000)) || w->burst<1 || w->burst>3) return NULL;
    if (w->beam) {
        float range=*(float *)(e+0x190);
        if (!(range>minimum && range<=500)) return NULL;
        if (range<maximum) maximum=range;
    }
    BYTE *charge=*(BYTE **)(mode+0xd8);
    if (!charge || *(BYTE **)charge!=g+0x1975c28) return NULL;
    float initial=*(float *)(charge+0x20), threshold=*(float *)(charge+0x28);
    float rate=*(float *)(charge+0x34), delay=*(float *)(charge+0x4c), discharge=*(float *)(charge+0x58);
    if (!(initial>=0 && threshold>=initial && threshold<=100 && rate>0 && rate<=100 &&
          delay>=0 && delay<=10 && discharge>=0 && discharge<=30)) return NULL;
    float windup=delay+(threshold-initial)/rate;
    if (!(windup>=0 && windup<=15)) return NULL;
    Shot *gun=calloc(1,sizeof *gun);
    if (!gun) return NULL;
    gun->weapon=w;
    gun->interval=interval;
    /* A minimum warning covers instant triggers on machines with no
       matching windup animation. Preserve the donor's full recovery. */
    gun->windup=fmaxf(1.0f,windup);
    gun->rest=fmaxf(2.0f,charge[0x5d] ? interval+discharge : fmaxf(interval,discharge));
    gun->minimum=minimum;
    gun->maximum=maximum;
    gun->speed=speed;
    gun->damage=settings;
    BYTE *flash=*(BYTE **)(e+0xe8);
    if (flash && *(BYTE **)flash==g+0x184f1b8 && flash[0x20]==1) gun->flash=flash;
    return gun;
}

/* Resolved references are borrowed from the same streaming registration
   that holds the private piece's mesh and shape. */
static void read_loadout(BYTE *setup, int machine)
{
    for (int i=0;i<pending_models->count;++i) {
        int choice=lab.build.donor[i];
        if (!choice || lab_donors[choice-1].machine!=machine) continue;
        ModelLease *lease=pending_models->leases+i;
        const LabWeapon *w=donor_weapon(choice);
        if (w && combat.ready && !lab.build.ride && !disarmed(&lab.build,i))
            lease->gun=read_gun(setup,w);
        if (tearing.ready)
            lease->source_program=tear_program(setup,machine,donor_drop(lab_donors[choice-1].part),NULL);
    }
}

/* One mode can drive both guns. Never incapacitate it while any original
   emitter remains, or increment its suppression count twice. */
static bool retired_mode(size_t first, const LabFrame *frame, const LabBuild *build)
{
    const LabMode *mode=lab_modes+first;
    for (size_t j=first;j<ARRAYSIZE(lab_modes);++j) {
        const LabMode *slot=lab_modes+j;
        if (slot->machine!=mode->machine || memcmp(slot->mode,mode->mode,16)) break;
        int i=0;
        while (i<frame->count && memcmp(lab_pieces[frame->first+i].id,slot->part,16)) ++i;
        if (i==frame->count || !edited_slot(build,i)) return false;
    }
    return true;
}

static void disable_replaced_weapons(BYTE *entity,const LabFrame *frame,const LabBuild *build)
{
    int machine=(int)(frame-lab_frames);
    BYTE *setup=*(BYTE **)(lab.point+0x150);
    if (!setup) return;
    for (size_t i=0;i<ARRAYSIZE(lab_modes);++i) {
        const LabMode *w=lab_modes+i;
        if (w->machine!=machine || (i && w[-1].machine==machine && !memcmp(w[-1].mode,w->mode,16)) ||
            !retired_mode(i,frame,build)) continue;
        BYTE *mode=unique_resource(setup+0x68,lab.game+0x197b278,w->mode);
        if (mode) {
            combat.disable(entity,mode,1);
            if (!same_build_entity(entity)) return;
        }
    }
}

static void bind_loadout(BYTE *entity,const LabFrame *frame)
{
    DonorBatch *b=pending_models;
    b->machine=(int)(frame-lab_frames);
    b->revision=lab.scene_revision;
    memcpy(b->entity_id,entity+8,16);
    int guns=0, drops=0, logged=0;
    char diagnostics[4][320];
    LiveParts live;
    CRITICAL_SECTION *lock=(void *)(entity+0x298);
    EnterCriticalSection(lock);
    bool ready=live_parts(lab.game,entity,frame,&live);
    for (int i=0;i<b->count && ready;++i) {
        ModelLease *lease=b->leases+i;
        if (!swaps.models[i] || (!lease->gun && !lease->source_program)) continue;
        int j=0;
        while (j<live.count && *(BYTE **)(model_row(&live,j)+0xc8)!=swaps.models[i]) ++j;
        if (j==live.count) {
            free_gun(lease->gun);
            lease->gun=NULL;
            continue;
        }
        lease->index=live.first+j;
        lease->donor=&lab_donors[lab.build.donor[i]-1];
        BYTE *mount=model_row(&live,j);
        lease->joint=(mount[0x138]&0x40) ? *(int *)(mount+0x130) : -1;
        if (lease->gun) ++guns;
        if (lab.diagnostic && logged<(int)ARRAYSIZE(diagnostics)) {
            snprintf(diagnostics[logged++],sizeof diagnostics[0],"Fit %s on %s | joint %d | flags %02x | bounds %s | tip %.2f m | charge %.2f s | recovery %.2f s",
                     lease->donor->name,lab_pieces[frame->first+i].name,lease->joint,mount[0x138],
                     bounds_current(live.model,mount) ? "current" : "pending",
                     barrel_tip(*(BYTE **)(swaps.models[i]+0x20)),lease->gun ? lease->gun->windup : 0,
                     lease->gun ? lease->gun->rest : 0);
        }
        if (!lease->source_program) continue;
        const LabPiece *piece=&lab_pieces[frame->first+i];
        BYTE *series=NULL;
        BYTE *host=tear_program(*(BYTE **)(lab.point+0x150),b->machine,lab_tear(piece->id),&series);
        if (!host || host==lease->source_program) continue;
        TearLink *link=calloc(1,sizeof *link);
        if (!link) continue;
        *link=(TearLink){.entity=entity,.series=series,.host=host,.donor=lease->source_program,
                         .model=swaps.models[i],.manager=lab.manager,.index=lease->index};
        memcpy(link->entity_id,b->entity_id,16);
        lease->tear=link;
        register_tear(link);
        ++drops;
    }
    LeaveCriticalSection(lock);
    for (int i=0;i<logged;++i) lab.diagnostic(diagnostics[i]);
    if (guns) {
        b->point=lab.point;
        b->check_draw=GetTickCount64()+1000;
        InterlockedIncrement((LONG *)(b->point+0x18));
        b->host=lab.ticket;
        ++b->host->owners;
    }
    snprintf(lab.receipt,sizeof lab.receipt,"%s built. %d weapons enabled, %d donor drop%s.",
             lab.selected->entry->name,guns,drops,drops==1 ? "" : "s");
}

static bool sees_player(BYTE *entity, BYTE *actor)
{
    /* Identified, current exact position. Never infer hostility from
       proximity, or fire for an overridden or dead machine. */
    if (combat.dead(entity) || combat.dead(actor) || riding.overridden(entity) || combat.state(entity)!=4) return false;
    /* An active attack against another target takes precedence. Read the
       weak target address only, without following a third actor. */
    CRITICAL_SECTION *lock=(void *)(entity+0x298);
    if (!TryEnterCriticalSection(lock)) return false;
    BYTE *marker=riding.component(entity+0xa0,lab.game+0x2197a90);
    BYTE *target=marker && *(BYTE **)(marker+0x48)==entity && marker[0x38] ? *(BYTE **)(marker+0x390) : NULL;
    LeaveCriticalSection(lock);
    if (target && target!=actor+0x20) return false;
    int accuracy=-1;
    BYTE state=0, flag=0, found=0;
    float elapsed=0;
    combat.threat(entity,actor,&state,&accuracy,&elapsed,&flag,&found);
    return found && state==5 && accuracy==0;
}

static bool muzzle_position(BYTE *entity, const LabFrame *frame, ModelLease *lease, double origin[3])
{
    CRITICAL_SECTION *lock=(void *)(entity+0x298);
    if (!TryEnterCriticalSection(lock)) return false;
    LiveParts live;
    bool valid=false;
    if (live_parts(lab.game,entity,frame,&live) && drawing_weapon(entity,live.model,lease->gun)) {
        int j=lease->index-live.first;
        if (j>=0 && j<live.count) {
            BYTE *row=live.rows+j*0x58, *model=model_row(&live,j), *part=*(BYTE **)(row+0x30);
            int joint=*(int *)(model+0x130);
            if (part && row[0x2c] && *(BYTE **)row==*(BYTE **)(part+0x50) &&
                (model[0x138]&0x6c)==0x64 && joint>=0 && (lease->joint<0 || joint==lease->joint) &&
                *(BYTE **)(model+0xc8)==lease->model && !memcmp(model+0xe0,part+0x40,16) &&
                rigid_mesh(lab.game,lease->model,lease->donor) && bounds_current(live.model,model)) {
                BYTE *mesh=*(BYTE **)(lease->model+0x20);
                float tip=barrel_tip(mesh);
                Placement pose;
                memcpy(&pose,model+0x40,sizeof pose);
                valid=tip>0 && *(int *)(mesh+0x60)>0 && *(int *)(mesh+0x60)<=*(int *)(mesh+0x64) &&
                      *(BYTE **)(mesh+0x68);
                for (int a=0;a<3 && valid;++a) {
                    float length=0;
                    for (int k=0;k<3;++k) length+=pose.basis[a][k]*pose.basis[a][k];
                    origin[a]=pose.position[a]+tip*pose.basis[1][a];
                    valid=length>0.25f && length<4 && isfinite(origin[a]) &&
                          fabs(origin[a]-((double *)(entity+0xd8))[a])<64;
                }
            }
        }
    }
    LeaveCriticalSection(lock);
    return valid;
}

/* A single-shot effect may still use its source after a tear or Delete.
   Its native constructor has no streaming ticket. Preserve one registration
   per distinct flash resource until this streaming manager goes away, even
   when the last fitted model is gone. Never hold individual emitters. */
static struct { BYTE *resource; Stream *stream; } flashes[MACHINE_LAB_COUNT];

static void retire_flashes(void)
{
    if (manager_current()) return;
    for (size_t i=0;i<ARRAYSIZE(flashes);++i) {
        unpin(&flashes[i].stream);
        flashes[i].resource=NULL;
    }
}

static bool pin_flash(const Shot *gun)
{
    int m=gun->weapon->machine;
    if (flashes[m].stream) return flashes[m].resource==gun->flash;
    for (size_t i=0;i<ARRAYSIZE(flashes);++i) if (flashes[i].resource==gun->flash) return true;
    if (!donor_streams[m].proxy) return false;
    flashes[m].stream=donor_streams+m;
    ++flashes[m].stream->owners;
    flashes[m].resource=gun->flash;
    return true;
}

static void flash_at(const Shot *gun, const Round *round)
{
    if (!gun->flash || !combat.particles) return;
    BYTE *scene=*(BYTE **)(lab.game+0x26c5e68);
    if (!scene || !*(BYTE **)(lab.game+0x897a818)) return;
    if (!pin_flash(gun)) return;
    const float *d=round->direction;
    float xy=hypotf(d[0],d[1]);
    if (!(xy>0.001f)) return;
    Placement transform={.basis={{d[1]/xy,-d[0]/xy,0}, {d[0],d[1],d[2]},
                                {-d[2]*d[0]/xy,-d[2]*d[1]/xy,xy}}};
    memcpy(transform.position,round->origin,sizeof transform.position);
    /* Native effect creation registers with the particle manager. Only
       fire a single-shot resource. Looping emitters need a live ejector. */
    BYTE *effect=combat.particles(gun->flash,1,NULL,&transform);
    if (!effect) return;
    InterlockedIncrement((LONG *)(effect+0x18));
    void **methods=*(void ***)scene;
    ((void (*)(BYTE *,BYTE *))methods[7])(scene,effect+0x60);
    combat.emit(effect);
    drop(&effect);
    ++combat.flashes;
}

static void advance_round(BYTE *entity,BYTE *actor,Shot *gun,Round *round,double now)
{
    double at=gun->weapon->beam ? round->length : (now-round->start)*gun->speed;
    if (at>round->length) at=round->length;
    if (!(at>round->distance)) return;
    double from[3],to[3],pos[3];
    for (int i=0;i<3;++i) {
        from[i]=round->origin[i]+round->distance*round->direction[i];
        to[i]=at==round->length ? gun->end[i] : round->origin[i]+at*round->direction[i];
    }
    float normal[4], fraction=0;
    BYTE *hit=NULL;
    void *body=NULL;
    uint32_t part, material;
    /* The bullet filter is 0x36. The spawn placement filter is for terrain.
       Only a positive collision with the intended target can apply damage. */
    if (raycast(from,to,0x36,entity,false,0,0,pos,normal,&fraction,&hit,&body,&part,&material)) {
        if (hit==actor && manager_current() && *(BYTE **)(lab.game+0x8982c40)==lab.world &&
            *(BYTE **)(lab.game+0x8982d88) && *(BYTE **)(lab.game+0x8982c98) && fraction>=0 && fraction<=1 && isfinite(pos[0]) && isfinite(pos[1]) && isfinite(pos[2])) {
            double distance=round->distance+(at-round->distance)*fraction;
            combat.damage(actor,NULL,1,entity,NULL,pos,round->direction,(float)distance,NULL,gun->damage,0);
            ++combat.impacts;
        }
        round->length=0;
    } else if (at>=round->length) round->length=0;
    else round->distance=at;
}

static void cancel_volley(Shot *gun)
{
    /* Losing sight, a weapon, or the actor lock cannot skip recovery. */
    gun->remaining=0;
    gun->due=gun->charged_at=gun->release_at=gun->glow=0;
    gun->cue=0;
    gun->releasing=false;
    memset(gun->rounds,0,sizeof gun->rounds);
}

static bool in_flight(const Shot *gun)
{
    return gun->rounds[0].length || gun->rounds[1].length || gun->rounds[2].length;
}

static bool active_gun(const Shot *gun,double now)
{
    return gun->remaining || in_flight(gun) || gun->glow>now;
}

/* Clip the tracer to cover before presentation. Damage still requires a
   separate live collision test, including travel time for bullets. */
static bool trace_endpoint(BYTE *entity,Shot *gun,const double origin[3])
{
    float normal[4],fraction=0;
    BYTE *hit=NULL;
    void *body=NULL;
    uint32_t part, material;
    double pos[3];
    memcpy(gun->start,origin,sizeof gun->start);
    if (raycast(origin,gun->aim,0x36,entity,false,0,0,pos,normal,&fraction,&hit,&body,&part,&material)) {
        if (!(fraction>0 && fraction<=1)) return false;
        /* Never extend a displayed path past intervening cover. A hit on
           Aloy can be checked to the original, frozen centre point. */
        if (hit==lab.actor) fraction=1;
    } else fraction=1;
    for (int i=0;i<3;++i) gun->end[i]=origin[i]+(gun->aim[i]-origin[i])*fraction;
    return true;
}

static bool trigger(BYTE *entity,ModelLease *lease,const double origin[3],const double target[3],
                    double now,bool allow_shot)
{
    Shot *gun=lease->gun;
    if (!gun->remaining) {
        if (active_gun(gun,now)) {
            if (!combat.present(gun->cue,gun->start,gun->end,1,gun->weapon->beam,true)) cancel_volley(gun);
            return false;
        }
        if (now<gun->recovery || now<gun->due) return false;
        gun->cue=++projection.serial;
        gun->release_at=now;
        gun->charged_at=0;
        gun->releasing=false;
        gun->remaining=gun->weapon->burst;
    }
    /* Follow the sighting during charge. Freeze the last 650 ms so a
       sidestep works even against the instantaneous Spinetail pulse. */
    if (!gun->releasing && (!gun->charged_at || now<gun->charged_at+gun->windup-0.65))
        memcpy(gun->aim,target,sizeof gun->aim);
    double delta[3];
    for (int i=0;i<3;++i) delta[i]=gun->aim[i]-(gun->releasing ? gun->start[i] : origin[i]);
    double distance=hypot(hypot(delta[0],delta[1]),delta[2]);
    if (!(distance>=gun->minimum && distance>1 && distance<=gun->maximum)) {
        cancel_volley(gun);
        gun->due=now+0.15;
        return false;
    }
    if (!gun->releasing) {
        double age=gun->charged_at ? now-gun->charged_at : 0;
        if (age<gun->windup) {
            if (!combat.present(gun->cue,origin,gun->aim,(float)(age/gun->windup),gun->weapon->beam,false)) {
                if (gun->charged_at || now-gun->release_at>0.25) {
                    cancel_volley(gun);
                    gun->due=now+0.30;
                }
            } else if (!gun->charged_at) gun->charged_at=now;
            return false;
        }
        if (!trace_endpoint(entity,gun,origin)) { cancel_volley(gun); return false; }
        gun->release_at=now;
        gun->releasing=true;
    }
    /* A separate presentation receipt for ignition is compulsory. Never
       turn an expired charge or a stalled overlay into an invisible hit. */
    if (!combat.present(gun->cue,gun->start,gun->end,1,gun->weapon->beam,true)) {
        if (gun->remaining!=gun->weapon->burst || now-gun->release_at>0.20) cancel_volley(gun);
        return false;
    }
    if (!allow_shot || now<gun->due) return false;
    Round *round=gun->rounds+--gun->remaining;
    double length=hypot(hypot(gun->end[0]-gun->start[0],gun->end[1]-gun->start[1]),gun->end[2]-gun->start[2]);
    *round=(Round){.start=now,.length=length};
    memcpy(round->origin,gun->start,sizeof round->origin);
    for (int i=0;i<3;++i) round->direction[i]=(float)(delta[i]/distance);
    gun->due=now+gun->interval;
    gun->recovery=now+gun->rest;
    gun->glow=now+(gun->weapon->beam ? 0.38 : 0.12);
    flash_at(gun,round);
    ++combat.shots;
    if (lab.diagnostic && !gun->reported_fire) {
        char text[240];
        snprintf(text,sizeof text,"First shot | %s | index %d | %.1f m | %.2f s charge | %s shown",
                 lease->donor->name,lease->index,distance,now-gun->charged_at,gun->weapon->beam ? "beam" : "tracer");
        lab.diagnostic(text);
        gun->reported_fire=true;
    }
    return true;
}

/* Report the actual render result even if the machine never enters combat. */
static void report_draw(DonorBatch *b)
{
    int expected=0,confirmed=0;
    AcquireSRWLockShared(&meshes.lock);
    for (int i=0;i<b->count;++i) {
        Shot *gun=b->leases[i].gun;
        if (!gun) continue;
        ++expected;
        if (gun->visual.matched) ++confirmed;
    }
    ReleaseSRWLockShared(&meshes.lock);
    char text[160];
    snprintf(text,sizeof text,"Renderer | %s | %d/%d donor weapon meshes confirmed",
             machine_lab_catalogue[b->machine].name,confirmed,expected);
    lab.diagnostic(text);
    b->check_draw=0;
}

static void update_weapons(BYTE *actor)
{
    BYTE *clock=*(BYTE **)(lab.game+0x8982fe8);
    if (!clock || !*(BYTE **)(actor+0x180)) return;
    double now=*(double *)(clock+0x48080);
    if (!isfinite(now) || now<=0) return;
    for (DonorBatch *b=installed_models;b;b=b->next) {
        if (!b->point || b->revision!=lab.scene_revision || b->previous==now ||
            (lab.phase==REMOVING && lab.last==b->point)) continue;
        bool gap=now<b->previous || now-b->previous>0.5;
        if (gap) b->poll=0;
        b->previous=now;
        if (now<b->poll) continue;
        b->poll=now+0.15;
        if (lab.diagnostic && b->check_draw && GetTickCount64()>=b->check_draw) report_draw(b);
        BYTE *entity=find_entity(b->point);
        if (!entity || memcmp(entity+8,b->entity_id,16) || gap || !sees_player(entity,actor)) {
            for (int i=0;i<b->count;++i) if (b->leases[i].gun) cancel_volley(b->leases[i].gun);
            continue;
        }
        Placement target=actor_transform(actor);
        target.position[2]+=1.0;
        bool fired=false;
        int active=0;
        for (int i=0;i<b->count;++i) {
            Shot *gun=b->leases[i].gun;
            if (gun && active_gun(gun,now)) ++active;
        }
        int start=b->cursor;
        for (int n=0;n<b->count;++n) {
            int i=(start+n)%b->count;
            ModelLease *lease=&b->leases[i];
            Shot *gun=lease->gun;
            if (!gun) continue;
            bool running=active_gun(gun,now);
            if (!running && (active>=2 || now<gun->due || now<gun->recovery)) continue;
            double origin[3];
            bool ready=muzzle_position(entity,lab_frames+b->machine,lease,origin);
            if (lab.diagnostic && b->diagnostics<8 && !gun->reported && (ready || !gun->waiting)) {
                char text[220];
                snprintf(text,sizeof text,"Live mount | %s | index %d | %s",lease->donor->name,lease->index,
                         ready ? "draw mesh, pose and bounds ready" : "waiting for draw mesh, pose or bounds");
                lab.diagnostic(text);
                ++b->diagnostics;
                gun->reported=ready;
                gun->waiting=true;
            }
            if (!ready) { cancel_volley(gun); gun->due=now+0.2; continue; }
            if (trigger(entity,lease,origin,target.position,now,!fired)) {
                fired=true;
                b->cursor=i+1;
            } else if (running && !active_gun(gun,now)) b->cursor=i+1;
            for (size_t j=0;j<ARRAYSIZE(gun->rounds);++j) {
                Round *round=gun->rounds+j;
                if (round->length) advance_round(entity,actor,gun,round,now);
            }
            if (active_gun(gun,now)) {
                b->poll=now;
                if (!running) ++active;
            }
        }
    }
}
