#pragma once

/* The Shieldwing deploy graph uses 10723:5254 -> 49604:0. The electrical
   canister impact at 18917:112 pairs a blue particle burst with a one-shot
   GraphSound. Only use the two presentation resources from that component. */
static const Id wing_effect=ID(22d7d37324c142c3,90da4952e50dfa3f);
static const Id wing_particles=ID(c681a11f991447c3,bb58972cdec04448);
static const Id wing_mesh=ID(c323384822233d3b,bba914aa0e644a59);
static const Id impact_effect=ID(7f6d2f09440b41f3,aa098b8c8ce15aca);
static const Id impact_particles=ID(ac5bde321b924c1c,ae99f5170650eaf4);
static const Id impact_audio=ID(5499435b2d5b4e07,a0af51fd50fba120);
/* Group 700 is a dependency of the player. The shield graphs refer to
   these two particle components and the KnightShieldImpact and
   BlockMeleeBroken sounds. Use presentation assets only. */
/* A one second shake from the player's own group, used by no other system
   than the camera. It peaks near 100 ms and has no position. */
static const Id kick_shake=ID(4f03b181988d4969,b9bafe049301033d);
typedef enum { FX_RAISE, FX_PARRY, FX_BLOCK, FX_BREAK } ShieldCue;
typedef struct { Object particles, sound; } GuardAssets;
static const struct {
    int component, particles, sound;
    Id component_id, particle_id, sound_id;
} guard_resources[]={
    {8,97,23,ID(4c831345322546e0,83ae77f5675b1e41),ID(7b88a76cdb884db6,84578ad379533b01),
             ID(fc0c63839c024328,bf0ce07f634d1133)},
    {53,132,28,ID(fe06a1670fdc44d7,a3e253f922dbc5fb),ID(f143789610d445cc,bc9fe8673b73ebac),
               ID(094bdd0419df4b3a,a21fa692a25ab5f7)}
};
static SRWLOCK effect_lock=SRWLOCK_INIT;
static _Atomic bool closing;
static struct {
    Object wing, impact, sound, mesh, kick;
    GuardAssets guard_hits[ARRAYSIZE(guard_resources)];
    Object *(*model)(Object *,Object,const Pose *);
    void (*move)(Object,const Pose *);
    Handler add, remove;
    void (*links)(const Group *,Object,Object,BYTE);
    void (*quit)(void);
    Object (*create)(Object,BYTE,Object,const Pose *);
    void (*emit)(Object);
    void (*play)(Object);
    void (*stop)(Object *);
    void (*tick)(Object);
    int (*new_shake)(Object,BYTE,Object,Object);
    void (*start_shake)(Object,int);
    void (*scale_shake)(Object,int,float);
    void (*free_shake)(Object,int *);
} effects;

static Object retain(Object obj)
{
    if (obj) InterlockedIncrement((LONG *)(obj+0x18));
    return obj;
}

static void remember_shield(Object *items)
{
    /* 49604 has the deploy particles and the full, unrotated wing. */
    if (!resource(items[0],0x184f1b8,&wing_particles) ||
        !resource(items[1],0x1833070,&wing_mesh)) return;
    AcquireSRWLockExclusive(&effect_lock);
    Object old=effects.mesh;
    effects.mesh=closing ? NULL : retain(items[1]);
    ReleaseSRWLockExclusive(&effect_lock);
    if (old) response.release(old);
}

/* Replace just the references owned by the group being loaded. The
   player and spear can load independently and in either order. */
static void remember_effects(Object *items)
{
    Object wing=NULL;
    if (cfg.feedback && resource(items[5254],0x18b8990,&wing_effect)) {
        Object fx=ptr(items[5254],0xa0);
        if (resource(fx,0x184f1b8,&wing_particles) && !fx[0x20]) wing=fx;
    }
    AcquireSRWLockExclusive(&effect_lock);
    Object old=effects.wing;
    effects.wing=closing ? NULL : retain(wing);
    ReleaseSRWLockExclusive(&effect_lock);
    if (old) response.release(old);
}

static void remember_kick(Object *items)
{
    Object shake=resource(items[8817],0x188c2a0,&kick_shake) ? items[8817] : NULL;
    AcquireSRWLockExclusive(&effect_lock);
    Object old=effects.kick;
    effects.kick=closing ? NULL : retain(shake);
    ReleaseSRWLockExclusive(&effect_lock);
    if (old) response.release(old);
}

/* The sequence at aef3b0. Start, set the strength, then let go of it. The
   shake manager keeps its own reference and retires it when it ends. */
static bool kick_camera(void)
{
    if (!ptr(game,0x897a530)) return false;
    AcquireSRWLockShared(&effect_lock);
    Object shake=retain(effects.kick);
    ReleaseSRWLockShared(&effect_lock);
    if (!shake) return false;
    int id=effects.new_shake(NULL,0xff,NULL,shake);
    if (id!=-1) {
        effects.start_shake(NULL,id);
        effects.scale_shake(NULL,id,2*cfg.kick);
        effects.free_shake(NULL,&id);
    }
    response.release(shake);
    return true;
}

static bool one_shot_sound(Object audio, const Id *id)
{
    return resource(audio,0x1882ce8,id) && !audio[0x74] && ptr(ptr(audio,0),0x20)==game+0x679b30;
}

static void remember_guard_hits(Object *items)
{
    for (unsigned i=0;i<ARRAYSIZE(guard_resources);++i) {
        Object component=items[guard_resources[i].component];
        if (!resource(component,0x18b8990,&guard_resources[i].component_id)) continue;
        Object particles=items[guard_resources[i].particles], sound=items[guard_resources[i].sound];
        if (!cfg.feedback || !resource(particles,0x184f1b8,&guard_resources[i].particle_id) ||
            ptr(component,0xa0)!=particles || particles[0x20]) particles=NULL;
        if (!cfg.impact_sound || !one_shot_sound(sound,&guard_resources[i].sound_id)) sound=NULL;
        AcquireSRWLockExclusive(&effect_lock);
        GuardAssets old=effects.guard_hits[i];
        effects.guard_hits[i]=closing ? (GuardAssets){0} : (GuardAssets){retain(particles),retain(sound)};
        ReleaseSRWLockExclusive(&effect_lock);
        if (old.particles) response.release(old.particles);
        if (old.sound) response.release(old.sound);
    }
}

static void remember_impact(Object *items)
{
    Object impact=NULL, sound=NULL, component=items[112];
    if (resource(component,0x18b8990,&impact_effect)) {
        Object fx=items[1030], audio=items[610];
        if (cfg.burst && ptr(component,0xa0)==fx && resource(fx,0x184f1b8,&impact_particles) &&
            fx[0x20]==1) impact=fx;
        if (cfg.impact_sound && ptr(component,0x80)==audio && one_shot_sound(audio,&impact_audio))
            sound=audio;
    }
    AcquireSRWLockExclusive(&effect_lock);
    Object old_impact=effects.impact, old_sound=effects.sound;
    effects.impact=closing ? NULL : retain(impact);
    effects.sound=closing ? NULL : retain(sound);
    ReleaseSRWLockExclusive(&effect_lock);
    if (old_impact) response.release(old_impact);
    if (old_sound) response.release(old_sound);
    if (cfg.burst && !impact) notice(PARRY_NO_IMPACT_ASSET);
    if (cfg.impact_sound && !sound) notice(PARRY_NO_SOUND_ASSET);
}

/* Observe the common group-link helper. Other mods already observe the
   two enclosing load/unload functions. No scene calls on streaming threads. */
static void forget_assets(const Group *group)
{
    Object drop[5+2*ARRAYSIZE(guard_resources)]={0};
    AcquireSRWLockExclusive(&effect_lock);
    if (!group || (group->count==25 && group->items[0]==effects.wing)) {
        drop[0]=effects.wing;
        effects.wing=NULL;
    }
    if (!group || (group->count==25 && group->items[1]==effects.mesh)) {
        drop[1]=effects.mesh;
        effects.mesh=NULL;
    }
    if (!group || (group->count==1428 && group->items[1030]==effects.impact)) {
        drop[2]=effects.impact;
        effects.impact=NULL;
    }
    if (!group || (group->count==1428 && group->items[610]==effects.sound)) {
        drop[3]=effects.sound;
        effects.sound=NULL;
    }
    if (!group || (group->count==23437 && group->items[8817]==effects.kick)) {
        drop[4]=effects.kick;
        effects.kick=NULL;
    }
    if (!group || group->count==138) {
        for (unsigned i=0;i<ARRAYSIZE(guard_resources);++i) {
            GuardAssets *assets=&effects.guard_hits[i];
            if (!group || group->items[guard_resources[i].particles]==assets->particles) {
                drop[5+2*i]=assets->particles;
                assets->particles=NULL;
            }
            if (!group || group->items[guard_resources[i].sound]==assets->sound) {
                drop[6+2*i]=assets->sound;
                assets->sound=NULL;
            }
        }
    }
    ReleaseSRWLockExclusive(&effect_lock);
    for (unsigned i=0;i<ARRAYSIZE(drop);++i) if (drop[i]) response.release(drop[i]);
}

static void on_links(const Group *group, Object a, Object b, BYTE loading)
{
    if (!loading && group && group->items && group->count<=group->capacity &&
        (group->count==25 || group->count==138 || group->count==1428 || group->count==23437)) forget_assets(group);
    effects.links(group,a,b,loading);
}

static bool scene_ready(Object scene)
{
    return effects.add && effects.remove && ptr(ptr(scene,0),0x38)==(Object)effects.add &&
           ptr(ptr(scene,0),0x40)==(Object)effects.remove;
}

static void remove_visual(Object scene, Object instance)
{
    if (effects.remove && ptr(ptr(scene,0),0x40)==(Object)effects.remove &&
        (integer(instance,0x8c)&0x10000000)) effects.remove(scene,instance+0x60);
}

#include "ParryShield.h"

/* Only the gameplay thread touches live instances. The particle manager
   has its own reference even when the local effect is a one-shot. */
typedef struct {
    Object effect, manager, scene, world;
    uintptr_t actor;
    double start;
    float lifetime;
} Emitter;
static Emitter sparks, burst;

static void retire(Emitter *slot)
{
    Object effect=slot->effect;
    if (!effect) return;
    Object scene=ptr(game,0x26c5e68), manager=ptr(game,0x897a818);
    /* The native unregister assumes membership. +270 is set on insertion
       and cleared at 453ea2, including for naturally completed effects. */
    bool owned=manager && manager==slot->manager && scene==slot->scene && ptr(effect,0x270)==manager;
    /* Natural retirement can be queued while +270 is still set. A second
       unregister would remove a missing element from the native array. */
    if (owned && !effect[0x235] && (integer(effect,0x8c)&0x10000000))
        effects.stop(&slot->effect);
    else {
        if (!owned && !effect[0x235] && scene==slot->scene) remove_visual(scene,effect);
        response.release(effect);
    }
    *slot=(Emitter){0};
}

static void on_quit(void)
{
    /* Main-thread application exit at 429e2, before scene, particle and
       streaming teardown. A DLL detach would be too late. */
    closing=true;
    stop_freezing();
    lower_shield();
    retire(&sparks);
    retire(&burst);
    forget_assets(NULL);
    if (cfg.diagnostics) write_mod_status("Parry visuals released before game shutdown.\r\n",TRUE);
    effects.quit();
}

static Object emit_at(Object asset, Object scene, const Pose *at)
{
    if (!asset || !scene_ready(scene)) return NULL;
    Object effect=retain(effects.create(asset,1,NULL,at));
    if (effect) {
        effects.add(scene,effect+0x60);
        effects.emit(effect);
    }
    return effect;
}

static bool emit_parry(Object actor, Object scene, Object manager, double now, ShieldCue cue, const Pose *face)
{
    _Alignas(16) Pose at;
    if (!scene || !manager) return false;
    if (face) at=*face;
    else {
        /* Attempt sparks and the fallback for particle-only installs. */
        if (!read_pose(actor,&at)) return false;
        for (int i=0;i<3;++i) {
            if (!isfinite(at.basis[0][i]) || !isfinite(at.basis[1][i]) || !isfinite(at.basis[2][i])) return false;
            at.position[i]+=at.basis[1][i]*cfg.spark_offset-at.basis[0][i]*cfg.spark_left;
        }
        at.position[2]+=cfg.spark_height;
    }
    AcquireSRWLockShared(&effect_lock);
    Object source=cue==FX_RAISE ? effects.wing : cue==FX_PARRY ? effects.impact :
                  effects.guard_hits[cue-FX_BLOCK].particles;
    bool fallback=!source && cue>=FX_BLOCK;
    Object asset=retain(fallback ? effects.wing : source);
    ReleaseSRWLockShared(&effect_lock);
    if (!asset) return false;
    Emitter *slot=cue==FX_PARRY ? &burst : &sparks;
    retire(slot);
    Object effect=emit_at(asset,scene,&at);
    response.release(asset);
    if (!effect) return false;
    float lifetime=cue==FX_PARRY ? cfg.burst_time : cue==FX_BREAK && !fallback ? .55f : cfg.spark_time;
    *slot=(Emitter){effect,manager,scene,ptr(game,0x8982c40),(uintptr_t)actor,now,lifetime};
    if (cue==FX_PARRY) {
        if (face) notice(FACE_FLASH);
        notice(PARRY_GLOW);
    } else if (cue==FX_RAISE) notice(PARRY_SPARK);
    else if (fallback) notice(GUARD_CUE_FALLBACK);
    else notice(cue==FX_BREAK ? GUARD_BROKEN_FX : GUARD_HIT_FX);
    return true;
}

/* 145ca20 creates and queues a non-positional voice through the native
   sound manager. It returns no indication of audibility or mixer state. */
static bool sound_parry(ShieldCue cue)
{
    if (cue==FX_RAISE) return false;
    Object audio=ptr(game,0x894db68);
    /* GraphSound::create at 679b30 also checks the graph system itself. */
    if (!audio || !audio[0x20] || !ptr(game,0x8952338) || !game[0x894db71]) return false;
    AcquireSRWLockShared(&effect_lock);
    Object sound=retain(cue==FX_PARRY ? effects.sound : effects.guard_hits[cue-FX_BLOCK].sound);
    ReleaseSRWLockShared(&effect_lock);
    if (!sound) return false;
    bool ready=!sound[0x74] && ptr(sound,0x268);
    if (ready) {
        effects.play(sound);
        notice(cue==FX_PARRY ? PARRY_SOUND : cue==FX_BREAK ? GUARD_BROKEN_AUDIO : GUARD_HIT_AUDIO);
    }
    response.release(sound);
    return ready;
}

/* A confirmed contact can be followed immediately by a roll, attack or
   hit reaction. Keep only a transform while retrying that exact contact.
   Never keep the model alive, or reuse its position across scenes. */
static const Pose *impact_face(const Guard *g, Object scene, double at, const Pose *visible)
{
    static struct {
        Pose pose;
        uintptr_t actor, world, scene;
        double pressed, at;
    } last;
    if (visible) {
        last.pose=*visible;
        last.actor=g->actor;
        last.world=g->world;
        last.scene=(uintptr_t)scene;
        last.pressed=g->pressed;
        last.at=at;
    }
    return last.actor==g->actor && last.world==g->world && last.scene==(uintptr_t)scene &&
           last.pressed==g->pressed && last.at==at ? &last.pose : NULL;
}

static void __attribute__((noinline)) on_effect_tick(Object module)
{
    effects.tick(module);
    if (atomic_load_explicit(&closing,memory_order_relaxed)) return;
    if (!atomic_load_explicit(&live_guard,memory_order_relaxed) &&
        !sparks.effect && !burst.effect && !shield.instance) return;
    Object actor=integer(module,0x4b4) ? NULL : player_actor();
    Object scene=ptr(game,0x26c5e68), manager=ptr(game,0x897a818), world=ptr(game,0x8982c40);
    double now=game_seconds();
    AcquireSRWLockExclusive(&guard_lock);
    bool current=same_player(&guard,actor);
    double gap=now-guard.last;
    bool stale=current && defending(&guard) && isfinite(now) && gap>.25;
    ULONGLONG sampled=guard.sampled;
    if (!current || !isfinite(now) || gap<0 || gap>.25) {
        guard=(Guard){0};
        live_guard=0;
    }
    Guard g=guard;
    ReleaseSRWLockExclusive(&guard_lock);
    if (stale) trace_event(now,-1,NAN,"guard reset after stale input, game gap %.0f ms, wall gap %llu ms",
                           gap*1000,(unsigned long long)(GetTickCount64()-sampled));
    Emitter *slots[]={&sparks,&burst};
    for (unsigned i=0;i<ARRAYSIZE(slots);++i) {
        Emitter *slot=slots[i];
        if (slot->effect && (manager!=slot->manager || scene!=slot->scene || !isfinite(now) ||
            world!=slot->world || slot->actor!=(uintptr_t)actor || now<slot->start ||
            now-slot->start>=slot->lifetime)) retire(slot);
    }
    _Alignas(16) Pose face;
    /* A fresh swing can be visible here before either the next input
       update or a damage row. Drop a still-pending raise cue with it. */
    if (defending(&g) && (cfg.cancel_on_attack || g.braced) && new_spear_action(&g,spear(actor))) {
        cancel_for_spear(&g,actor,now);
        g.hidden=true;
        g.cues&=~CUE_RAISE;
    }
    bool broken=g.hidden && g.broken_at>=0 && g.broken_at>=g.pressed;
    bool particles=(g.cues&(CUE_BLOCK|CUE_FLASH))!=0;
    bool had_face=particles && shield.instance && shield.scene==scene && shield.world==world &&
                  shield.actor==(uintptr_t)actor && shield.pressed==g.pressed &&
                  (integer(shield.instance,0x8c)&0x10000000);
    double hit_at=broken ? g.broken_at : fmax(g.block_at,g.success);
    if (had_face) impact_face(&g,scene,hit_at,&shield.face);
    if (broken) retire(&burst);
    bool visible=cfg.shield && update_shield(&g,actor,world,scene,now,&face);
    if (!g.cues || !actor || !world) return;
    const Pose *hit=particles ? impact_face(&g,scene,hit_at,visible ? &face : NULL) : NULL;
    /* The gameplay tick is the only consumer. Never hold either lock while
       calling the mixer or particle manager. Retry only the unfinished cues. */
    unsigned done=0;
    if (integer(actor,0x98)&0xa0000000 || GetTickCount64()-g.sampled>500 || !game_focused()) done=g.cues;
    else {
        if (g.cues&CUE_RAISE) {
            bool floor=false;
            if ((!g.armed && !g.deflected) || guard_state(actor,find(actor,0x219c770),&floor) ||
                (!floor && (!g.armed || !recent_floor(g.last_floor,now))))
                done|=CUE_RAISE;
            else if (now-g.pressed>fminf(cfg.cue_retry,cfg.window)) {
                done|=CUE_RAISE;
                notice(PARRY_NO_SPARK);
            } else if (emit_parry(actor,scene,manager,now,FX_RAISE,NULL)) done|=CUE_RAISE;
        }
        if (g.cues&(CUE_BLOCK|CUE_BLOCK_SOUND)) {
            ShieldCue cue=broken ? FX_BREAK : FX_BLOCK;
            double at=broken ? g.broken_at : g.block_at;
            if (now-at>cfg.cue_retry) {
                done|=CUE_BLOCK|CUE_BLOCK_SOUND;
                trace_event(now,now-g.pressed,NAN,"%s feedback expired, particles %d, sound %d",
                            broken ? "guard break" : "held block",!!(g.cues&CUE_BLOCK),!!(g.cues&CUE_BLOCK_SOUND));
            } else {
                if ((g.cues&CUE_BLOCK) && emit_parry(actor,scene,manager,now,cue,hit)) done|=CUE_BLOCK;
                if ((g.cues&CUE_BLOCK_SOUND) && sound_parry(cue)) done|=CUE_BLOCK_SOUND;
            }
        }
        if (g.cues&CUE_WIN) {
            /* Once each. A late freeze or kick would be worse than none. */
            bool fresh=now-g.success<=cfg.cue_retry;
            if ((g.cues&CUE_KICK) && fresh) notice(kick_camera() ? PARRY_KICK : PARRY_NO_KICK);
            if ((g.cues&CUE_FREEZE) && fresh) notice(hit_stop() ? PARRY_FREEZE : PARRY_NO_FREEZE);
            done|=g.cues&(CUE_KICK|CUE_FREEZE);
            if (!fresh) {
                done|=CUE_FLASH|CUE_SOUND;
                if (g.cues&CUE_FLASH) notice(PARRY_NO_FX);
                if (g.cues&CUE_SOUND) notice(PARRY_NO_SOUND);
            } else {
                if ((g.cues&CUE_FLASH) && emit_parry(actor,scene,manager,now,FX_PARRY,hit))
                    done|=CUE_FLASH;
                if ((g.cues&CUE_SOUND) && sound_parry(FX_PARRY)) done|=CUE_SOUND;
            }
        }
    }
    if (!done) return;
    AcquireSRWLockExclusive(&guard_lock);
    if (same_player(&guard,actor) && guard.pressed==g.pressed) {
        guard.cues&=~(done&CUE_RAISE);
        if (guard.success==g.success) guard.cues&=~(done&CUE_WIN);
        if (guard.block_at==g.block_at && guard.broken_at==g.broken_at)
            guard.cues&=~(done&(CUE_BLOCK|CUE_BLOCK_SOUND));
    }
    ReleaseSRWLockExclusive(&guard_lock);
}
