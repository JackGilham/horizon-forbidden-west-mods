#pragma once

/* Use the game's bound dodge action and its camera-relative movement.
   The controller publishes local right/forward at 11bf356. Sample once
   in the movement pass, after both axes have been updated for this tick. */
static const Id air_id=ID(0d80f6662d824159,a5138cdb5109bfb9);
static Vector *(*air_velocity)(Object,Vector *,float);
typedef struct {
    uintptr_t actor, world, state;
    Id id;
    double pressed, sampled;
    float x, y, elapsed, speed, native_fraction;
    bool queued, spent;
    bool measuring;
    double start, start_x, start_y;
    float tail;
} Air;
static Air air;
static SRWLOCK air_lock=SRWLOCK_INIT;
static _Atomic uintptr_t air_owner;
static _Atomic bool awaiting_landing;

static bool airborne_state(Object state, Object actor)
{
    return ptr(state,0)==game+0x195c858 && ptr(state,0x30)==actor &&
           (state[0x68]==1 || state[0x68]==2) && resource(ptr(state,0x58),0x1961438,&air_id);
}

static bool same_flight(Object actor)
{
    return air.actor==(uintptr_t)actor && air.world==(uintptr_t)ptr(game,0x8982c40) &&
           !memcmp(actor+8,&air.id,sizeof(Id));
}

static bool free_flight(Object actor, Object state, Object dodge)
{
    if (!airborne_state(state,actor) || ptr(actor,0x80) || (integer(actor,0x98)&0xa0000100) ||
        !ptr(dodge,0x58) || tag(ptr(dodge,0x58),integer(dodge,0x60)) || in_reaction(actor)) return false;
    Object climb=find(actor,0x21a3080), focus=find(actor,0x21bc370), wheel=find(actor,0x21e6c30);
    return !(climb && climb[0x50]) && !(focus && focus[0x164]>=3) &&
           (!wheel || timestamp(wheel,0x98)==-DBL_MAX);
}

static void air_input(Object actor, Object dodge, double before)
{
    double press=timestamp(dodge,0x88);
    bool fresh=press!=before && press!=-DBL_MAX && press==game_seconds() && integer(dodge,0x74)==0;
    bool pushing=atomic_load_explicit(&air_owner,memory_order_relaxed)!=0;
    if (!fresh && !pushing && !atomic_load_explicit(&awaiting_landing,memory_order_relaxed)) return;
    Object state=ptr(ptr(actor,0x300),0x1a8), mover=find(actor,0x220a450);
    if (ptr(mover,0)!=game+0x1988c60 || ptr(mover,0x48)!=actor) return;
    bool grounded=mover[0x151] && walking(actor);
    if (!grounded && !fresh && !pushing) return;
    bool valid=!grounded && !mover[0x151] && free_flight(actor,state,dodge);
    bool tap=fresh && valid && game_focused();
    AcquireSRWLockExclusive(&air_lock);
    bool landed=grounded && same_flight(actor) && air.spent;
    if (grounded || !same_flight(actor) || game_seconds()<air.pressed) {
        air=(Air){0};
        air_owner=0;
        awaiting_landing=false;
    } else if (!valid || air.state!=(uintptr_t)state || game_seconds()-air.pressed>cfg.air_time+.1) {
        air.queued=false;
        air.measuring=false;
        air.elapsed=cfg.air_time;
        air.speed=0;
        air.native_fraction=1;
        air_owner=0;
    }
    if (tap && !air.spent && !air.queued) {
        air=(Air){.actor=(uintptr_t)actor,.world=(uintptr_t)ptr(game,0x8982c40),
                  .state=(uintptr_t)state,.pressed=press,.sampled=-DBL_MAX,.queued=true};
        memcpy(&air.id,actor+8,sizeof(Id));
        air_owner=(uintptr_t)actor;
    }
    ReleaseSRWLockExclusive(&air_lock);
    if (landed) notice(AIR_LANDED);
    if (tap) {
        /* Do not let a neutral or repeated airborne tap queue a floor roll. */
        double empty=-DBL_MAX;
        memcpy(dodge+0x88,&empty,sizeof empty);
        notice(AIR_TAP);
    }
}

/* Integrate the speed curve over each movement tick. The dash owns XY
   during the burst so previous momentum cannot change its distance.
   Leave the stored velocity and vertical movement alone. */
static float air_progress(float t)
{
    t=fminf(t,1);
    return t*t*(3-2*t);
}

static void air_step(Object actor, Object state, Vector *v, double now, float dt)
{
    if (!(dt>0 && dt<=.1f) || !isfinite(now) || !isfinite(v->x) || !isfinite(v->y)) return;
    float right=number(actor,0xf0), side=number(actor,0xf4);
    float forward=number(actor,0xfc), ahead=number(actor,0x100);
    float det=right*ahead-side*forward;
    if (!(det>.95f && det<1.05f)) return;
    Object controller=!atomic_load_explicit(&awaiting_landing,memory_order_relaxed)
                      ? find(actor,0x21ddb20) : NULL;
    enum Notice report=NOTICES;
    static unsigned samples;
    unsigned sample=0;
    double along=0, across=0, span=0, tail=0;
    AcquireSRWLockExclusive(&air_lock);
    if (!same_flight(actor) || air.state!=(uintptr_t)state || now<air.pressed ||
        now<air.sampled || now-air.pressed>cfg.air_time+.1 ||
        (!air.queued && !air.spent)) goto done;
    if (air.queued) {
        air.queued=false;
        if (ptr(controller,0x48)!=actor || now-air.pressed>.1) goto done;
        float x=number(controller,0x140), y=number(controller,0x13c);
        float length=x*x+y*y;
        if (!(length>cfg.air_deadzone*cfg.air_deadzone && length<=2.01f)) {
            report=AIR_NEUTRAL;
            goto done;
        }
        float wx=right*x+forward*y, wy=side*x+ahead*y;
        float scale=1/sqrtf(wx*wx+wy*wy);
        if (!isfinite(scale)) goto done;
        air.x=wx*scale;
        air.y=wy*scale;
        air.spent=true;
        awaiting_landing=true;
        report=AIR_BURST;
        Pose pose;
        if (cfg.diagnostics && samples<12 && read_pose(actor,&pose)) {
            air.measuring=true;
            air.start=now;
            air.start_x=pose.position[0];
            air.start_y=pose.position[1];
        }
    }
    if (now!=air.sampled) {
        if (air.elapsed>=cfg.air_time) {
            /* Sample the first position after the mover consumed the final
               tick. The observed interval can include part of a native tick. */
            Pose pose;
            if (air.measuring && read_pose(actor,&pose)) {
                double dx=pose.position[0]-air.start_x, dy=pose.position[1]-air.start_y;
                along=dx*air.x+dy*air.y;
                across=dy*air.x-dx*air.y;
                span=now-air.start;
                tail=air.tail;
                sample=++samples;
            }
            air.measuring=false;
            air_owner=0;
            goto done;
        }
        float before=air_progress(air.elapsed/cfg.air_time);
        float active=fminf(dt,cfg.air_time-air.elapsed);
        air.elapsed+=active;
        /* Avoid sampling a whole extra tick for sub-microsecond roundoff. */
        if (cfg.air_time-air.elapsed<1e-6f) air.elapsed=cfg.air_time;
        /* The mover integrates the whole tick, even when the burst ends
           partway through it. Cache both terms for repeat queries. */
        air.tail=dt-active;
        air.native_fraction=air.tail/dt;
        air.speed=cfg.air_distance*(air_progress(air.elapsed/cfg.air_time)-before)/dt;
        air.sampled=now;
    }
    v->x=v->x*air.native_fraction+air.speed*(air.x*ahead-air.y*forward)/det;
    v->y=v->y*air.native_fraction+air.speed*(air.y*right-air.x*side)/det;
done:
    if (!air.queued && !air.spent) air_owner=0;
    ReleaseSRWLockExclusive(&air_lock);
    if (report!=NOTICES) notice(report);
    if (sample) {
        char line[192];
        snprintf(line,sizeof line,"%.3f  Air dash %u. Observed %.3f m along, %.3f m across in %.1f ms. "
                 "Final tick included %.1f ms of normal movement.\r\n",
                 now,sample,along,across,span*1000,tail*1000);
        write_mod_status(line,TRUE);
    }
}

static Vector *on_air_velocity(Object state, Vector *out, float dt)
{
    Vector *result=air_velocity(state,out,dt);
    if (__builtin_return_address(0)!=game+0x13b5390 || result!=out || !out) return result;
    Object actor=ptr(state,0x30);
    if (actor && (uintptr_t)actor==atomic_load_explicit(&air_owner,memory_order_relaxed) &&
        airborne_state(state,actor) && actor==player_actor() &&
        ptr(ptr(actor,0x300),0x1a8)==state) air_step(actor,state,out,game_seconds(),dt);
    return result;
}

static void on_combat_input(Object dodge, Object message)
{
    double before=timestamp(dodge,0x88);
    handle_input(dodge,message);
    Object input=ptr(message,0x10), actor=ptr(dodge,0x48);
    if (!actor || !input || !resource(ptr(dodge,0x30),0x1921898,&dodge_id) ||
        actor!=player_actor()) return;
    notice(INPUT_SAMPLE);
    if (cfg.air_dodge) air_input(actor,dodge,before);
    if (cfg.parry) parry_input(dodge,input,actor);
}
