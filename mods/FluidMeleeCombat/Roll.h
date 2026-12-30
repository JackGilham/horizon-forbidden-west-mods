#pragma once
#include <stdatomic.h>

typedef struct { float x,y,z,w; } Vector;
typedef struct {
    uintptr_t actor;
    LONG generation;
    float held, applied, owed, peak;
    double time;
    bool extended;
} Roll;
static Roll motion;
static Vector *(*velocity)(Object,Vector *,float);

/* The authored Invulnerable track starts before the hold threshold.
   Observe its falling edge without altering any animation messages or
   sharing the HealthComponent invulnerability flag with other plugins. */
typedef struct {
    uintptr_t actor, world;
    Id id;
    LONG generation;
    double armed, start;
} Protection;
static Protection tail;
static SRWLOCK tail_lock=SRWLOCK_INIT;
static _Atomic uintptr_t protected_actor;
static Handler roll_event, dispatch_damage;
static bool matches_roll(Protection p, Object actor);

static void track_boost(Object actor, bool boosting, double now)
{
    if (cfg.protection<=0) return;
    AcquireSRWLockExclusive(&tail_lock);
    /* A long custom hold or a frame crossing both edges can put the
       native end first. Never grant time before the actual boost. */
    bool ended=boosting && matches_roll(tail,actor) && tail.armed==-DBL_MAX &&
               now>=tail.start && now-tail.start<=.2;
    tail=(Protection){0};
    protected_actor=0;
    if (boosting && isfinite(now)) {
        tail=(Protection){.actor=(uintptr_t)actor,.world=(uintptr_t)ptr(game,0x8982c40),
                          .generation=roll_generation,.armed=now,.start=-DBL_MAX};
        memcpy(&tail.id,actor+8,sizeof(Id));
        if (ended) {
            tail.start=now;
            protected_actor=(uintptr_t)actor;
        }
    }
    ReleaseSRWLockExclusive(&tail_lock);
    if (boosting) notice(ROLL_ARM);
    if (ended) notice(ROLL_TAIL);
}

static bool matches_roll(Protection p, Object actor)
{
    return actor && p.actor==(uintptr_t)actor && p.generation==roll_generation &&
           p.world==(uintptr_t)ptr(game,0x8982c40) && !memcmp(&p.id,actor+8,sizeof(Id));
}

static void on_roll_event(Object dodge, Object message)
{
    roll_event(dodge,message);
    if (ptr(message,0)!=game+0x1825b90 || integer(message,0x10)!=1029 || message[0x20]) return;
    Object actor=ptr(dodge,0x48);
    if (!actor || actor!=player_actor() || !resource(ptr(dodge,0x30),0x1921898,&dodge_id) ||
        !walking(actor) || !tag(ptr(dodge,0x58),integer(dodge,0x60))) return;
    double now=game_seconds();
    AcquireSRWLockExclusive(&tail_lock);
    if (!matches_roll(tail,actor)) {
        tail=(Protection){.actor=(uintptr_t)actor,.world=(uintptr_t)ptr(game,0x8982c40),
                          .generation=roll_generation,.armed=-DBL_MAX,.start=now};
        memcpy(&tail.id,actor+8,sizeof(Id));
        protected_actor=0;
    }
    bool start=tail.armed!=-DBL_MAX && tail.start==-DBL_MAX &&
               now>=tail.armed && now-tail.armed<=1.5;
    if (start) {
        tail.start=now;
        protected_actor=(uintptr_t)actor;
    }
    ReleaseSRWLockExclusive(&tail_lock);
    if (start) notice(ROLL_TAIL);
}

/* Damage dispatch at 94e030 precedes both health and hit reaction.
   Only direct external attacks. Preserve kills, forced damage, ongoing
   effects, environmental damage, falls and scripted interactions. */
static bool protected_contact(Object actor, Object packet, double now)
{
    AcquireSRWLockShared(&tail_lock);
    Protection p=tail;
    ReleaseSRWLockShared(&tail_lock);
    if (!matches_roll(p,actor) || p.armed==-DBL_MAX || !(now>=p.start && now-p.start<cfg.protection) ||
        !packet || (integer(packet,8)&(2|4|64)) || !walking(actor) || actor!=player_actor()) return false;
    Object source=ptr(ptr(packet,0x20),0x18);
    if (!source || source[0x48]<7 || source[0x48]>10) return false;
    Object ref=ptr(source,0x90);
    Object attacker=ref ? ref-0x20 : ptr(ptr(source,0x70),0x28);
    return attacker && attacker!=actor;
}

static void on_damage(Object actor, Object packet)
{
    if (actor && atomic_load_explicit(&protected_actor,memory_order_relaxed)==(uintptr_t)actor &&
        protected_contact(actor,packet,game_seconds())) {
        notice(ROLL_SAVE);
        return;
    }
    dispatch_damage(actor,packet);
}

/* Integral of smoothstep, so a step crossing the hold threshold only
   receives the fraction of the ramp that actually fell within it. */
static float ramp_area(float t)
{
    if (t <= 0) return 0;
    if (t >= 1) return t-.5f;
    return t*t*t*(1-.5f*t);
}

/* Average over this movement sample, including samples that cross the
   threshold, the peak or the end of the taper. */
static float ramp_average(float start, float dt, float duration)
{
    if (start >= duration) return 1;
    if (start+dt <= 0) return 0;
    float area = ramp_area((start+dt)/duration) - ramp_area(start/duration);
    return fmaxf(0,fminf(1,area*duration/dt));
}

static float roll_bonus(Roll *r, float speed, float start, float dt)
{
    if (cfg.taper > 0) {
        if (start+dt <= 1e-6f) return 0;
        /* Take the initial catch-up rate once. As native speed falls, do
           not raise the multiplier to recover distance late in the roll. */
        r->peak = fminf(r->peak,cfg.catchup_speed/speed);
        float rise = ramp_average(start,dt,cfg.ramp);
        float fall = ramp_average(start-cfg.ramp,dt,cfg.taper);
        return (cfg.travel+r->peak)*fmaxf(0,rise-fall);
    }

    /* Optional 0.4.0 behaviour, with its original distance tracking. */
    float travel = speed*dt, bonus = travel*cfg.travel;
    if (start+dt <= 1e-6f) {
        r->owed += bonus;
        return 0;
    }
    float limit = bonus + fminf(cfg.catchup_speed,speed*cfg.catchup)*dt;
    float desired = bonus + r->owed*(1-expf(-dt/cfg.ease));
    float extra = fminf(desired,ramp_average(start,dt,cfg.ramp)*limit);
    r->owed = fmaxf(0,r->owed+bonus-extra);
    return extra/travel;
}

static bool extend(Roll *r, uintptr_t actor, double now, float dt, bool active, bool held, Vector *v)
{
    LONG serial = roll_generation;
    float speed_squared = v->x*v->x + v->y*v->y;
    if (r->actor != actor || serial != r->generation || now < r->time || now-r->time > .2 || !active)
        *r = (Roll){.actor=actor,.generation=serial};
    else if (now == r->time) {
        /* A second velocity read for this step gets the same scale. */
        if (r->applied <= 1 || !(dt > 0 && dt <= .1f) ||
            !(speed_squared >= .0025f && speed_squared <= 1600)) return false;
        v->x *= r->applied;
        v->y *= r->applied;
        return true;
    }
    r->time = now;
    r->applied = 1;
    /* Observe a release even when the frame is too long to scale safely. */
    if (!held && !r->extended) {
        r->held = r->owed = 0;
        return false;
    }
    if (!active || cfg.travel <= 0 || !(dt > 0 && dt <= .1f)) return false;
    if (!(speed_squared >= 0 && speed_squared <= 1600)) return false;
    float start = r->held - cfg.hold;
    r->held += dt;
    if (!r->extended && r->held + 1e-6f >= cfg.hold) {
        r->extended = true;
        r->peak = fminf(cfg.catchup,cfg.travel*cfg.hold/cfg.ease);
    }
    if (speed_squared < .0025f ||
        (cfg.taper > 0 && (!r->extended || start >= cfg.ramp+cfg.taper))) return false;
    float factor = 1 + roll_bonus(r,sqrtf(speed_squared),start,dt);
    if (factor <= 1) return false;
    r->applied = factor;
    v->x *= factor;
    v->y *= factor;
    return true;
}

static bool walking_velocity_needed(void)
{
    return cfg.extended || (cfg.parry && (cfg.step_distance>0 || cfg.shove>0));
}

static void parry_step(Object state, Object actor, Object dodge, Vector *out, double now, float dt);
static void parry_shove(Object state, Object actor, Object dodge, Vector *out, double now, float dt);

static Vector *on_velocity(Object state, Vector *out, float dt)
{
    Vector *result = velocity(state,out,dt);
    if (__builtin_return_address(0) != game+0x13b5390 || result != out || !out) return result;
    Object actor = ptr(state,0x30);
    if (!actor || actor != player_actor()) return result;
    Object dodge = find(actor,0x219c770);
    if (!resource(ptr(dodge,0x30),0x1921898,&dodge_id) || ptr(dodge,0x48) != actor) return result;
    notice(WALK);
    double now=game_seconds();
    if (cfg.parry && cfg.step_distance>0) parry_step(state,actor,dodge,out,now,dt);
    if (cfg.parry && cfg.shove>0) parry_shove(state,actor,dodge,out,now,dt);
    if (!cfg.extended) return result;
    bool active = tag(ptr(dodge,0x58),integer(dodge,0x60));
    bool continuing=motion.extended && motion.actor==(uintptr_t)actor &&
                    motion.generation==roll_generation && now>=motion.time && now-motion.time<=.2;
    bool previous=motion.extended;
    if (extend(&motion,(uintptr_t)actor,now,dt,active,dodge[0x98] != 0,out)) notice(EXTEND);
    if ((previous && !motion.extended) || (motion.extended && !continuing))
        track_boost(actor,motion.extended,now);
    return result;
}

/* Only the joystick walking state. Other states share the getter itself. */
static bool install_velocity(void)
{
    void **slot = (void **)(game+0x1961550);
    DWORD old, ignored;
    if (*slot != game+0xa6da10 || !VirtualProtect(slot,sizeof *slot,PAGE_READWRITE,&old))
        return false;
    velocity = (void *)(game+0xa6da10);
    bool changed = InterlockedCompareExchangePointer(slot,(void *)on_velocity,(void *)velocity)
                   == (void *)velocity;
    if (!VirtualProtect(slot,sizeof *slot,old,&ignored) && !VirtualProtect(slot,sizeof *slot,old,&ignored)) {
        if (changed) InterlockedCompareExchangePointer(slot,(void *)velocity,(void *)on_velocity);
        VirtualProtect(slot,sizeof *slot,old,&ignored);
        return false;
    }
    return changed;
}
