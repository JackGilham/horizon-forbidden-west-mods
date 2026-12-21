#pragma once
#include <float.h>
#include <stdatomic.h>

typedef enum { NORMAL, RISING, REELING, SWING, HELD_CHARGE, WINDUP, MID_SWING, SLAM_ROLL, GROUND_ROLL } Window;
typedef enum { NO_HIT, SMALL_HIT, LARGE_HIT, PUSHED, FLOORED } Reaction;
typedef struct {
    uintptr_t actor;
    double at;
    Reaction kind;
} Hit;
typedef struct {
    uintptr_t actor;
    double down, rising, last, landed;
    bool active, getting_up, prolonged, grounded, timed, ended;
} Recovery;

static Hit hit;
static Recovery fall;
/* A pose can run on a different thread from the dodge update. Publish
   only the current uninterrupted contact for a recognised timed fall. */
typedef struct {
    uintptr_t actor, world;
    Id id;
    double landed, last;
} Landing;
static Landing landing;
static SRWLOCK landing_lock=SRWLOCK_INIT;
static _Atomic uintptr_t landed_actor;
static SRWLOCK hit_lock = SRWLOCK_INIT;
static Handler update_dodge, dodge_check, down_check, stagger_check, post_animation;
static Handler update_down;
static void (*react)(Object, Object, Object, Object);
static Handler interrupt_swing;
static bool (*can_end_down)(Object);
static Handler end_down;
static volatile LONG roll_generation;

static bool player_entry(Object entry)
{
    static const Id normal = ID(a649132783f7408d,8af1ebd8f948eb22);
    static const Id exposed = ID(6369e0624ff54dca,9f46e9a2e6747a80);
    return resource(entry,0x1927fc0,&normal) || resource(entry,0x1927fc0,&exposed);
}

/* The state update at f3d8f0 decrements the remaining time of each
   KnockDownStateEntry at +0xc. Only cap a timed player entry, leaving the
   original duration, activation timeout, pins and end conditions intact. */
static void on_down_update(Object state, Object update)
{
    if (state[0x58] && !state[0x89] && resource(ptr(state,0x30),0x1927e98,&down_id) &&
        ptr(state,0x48) && ptr(state,0x48) == player_actor()) {
        int count = integer(state,0x78);
        Object rows = ptr(state,0x80);
        if (rows && count > 0 && count <= 2 && count <= integer(state,0x7c)) {
            for (int i=0; i<count; ++i) {
                Object row = rows + i*0x18;
                Object entry = ptr(row,0);
                if (!player_entry(entry)) continue;
                float total = number(row,8), left = number(row,0xc);
                if (!(total > 0 && total < FLT_MAX && left > 0 && left <= total)) {
                    if (total <= 0) notice(UNTYPED_DOWN);
                    continue;
                }
                if (left > cfg.down_limit) {
                    memcpy(row+0xc,&cfg.down_limit,sizeof cfg.down_limit);
                    notice(TIMED_DOWN);
                }
            }
        }
    }
    update_down(state,update);
}

/* Selected HitReactionResource IDs from Aloy's melee and robot-melee series.
   In particular a projectile, a shock immobilisation or a flinch is not an
   invitation to cancel a standing reaction. */
static Reaction classify(Object reaction)
{
    static const struct { Id id; Reaction kind; } table[] = {
        {ID(830c4ac058a94167,81ccbc52142af9d4),SMALL_HIT},
        {ID(e9c88d4c48c446ce,8d92c8e0fe6f73ce),SMALL_HIT},
        {ID(f2e653e819904807,beceacca7dbde475),LARGE_HIT},
        {ID(d0eb6ca6edf342e4,94a2d967fc857356),LARGE_HIT},
        {ID(f2e5e325cbce405c,b41fada14aebbe7c),PUSHED},
        {ID(485c133d719840ec,a4806b8084657815),FLOORED},
        {ID(2d2bb5e5906f45f0,a7fb02b81fdd040b),SMALL_HIT},
        {ID(8a76e281009b4ffe,a2736c92cd55b848),LARGE_HIT},
        {ID(5055d0fc3e7c4214,83467d3005a1a097),LARGE_HIT},
        {ID(9276b32c389a4957,97163a47774a8c58),LARGE_HIT},
        {ID(53997a1be7b94c5d,a35bb0e92071a504),PUSHED},
        {ID(69a1ee9d89cf459f,a6b66a744876f4b9),FLOORED}
    };
    if (ptr(reaction,0) == game+0x1945460)
        for (size_t i=0; i<ARRAYSIZE(table); ++i)
            if (!memcmp(reaction+8,&table[i].id,16)) return table[i].kind;
    return NO_HIT;
}

static void on_reaction(Object context, Object source, Object damage, Object reaction)
{
    Object actor = ptr(context,0x178);
    if (actor && actor == player_actor()) {
        Hit next = {(uintptr_t)actor,game_seconds(),classify(reaction)};
        AcquireSRWLockExclusive(&hit_lock);
        hit = next;
        ReleaseSRWLockExclusive(&hit_lock);
        if (next.kind) notice(REACTION);
    }
    react(context,source,damage,reaction);
}

static bool tag(Object manager, int index)
{
    if (!manager || index < 0 || index >= 0xffff) return false;
    bool (*active)(Object,int,int) = (void *)ptr(ptr(manager,0),0xc8);
    return active && active(manager,index,0);
}

static bool walking(Object actor)
{
    return ptr(ptr(ptr(actor,0x300),0x1a8),0) == game+0x19614a0;
}

/* Same current-weapon lookup as HumanoidComponent at 11af300. */
static Object spear(Object actor)
{
    Object wield = ptr(ptr(actor,0x300),0x1f0);
    Object item = ptr(wield,0x38);
    Object weapon = find(item,0x21a7800);
    return player_spear(weapon,actor) ? weapon : NULL;
}

/* KnockDownStateComponent reads its active tag through +c0. Dodge and
   strike tags use +c8. The mover reports floor contact in MsgGetFloorInfo
   at 13bb949 and resets its time off the ground at 13ba456. */
static bool on_floor(Object actor, Object down, Object dodge)
{
    if (!down || !down[0x58] || down[0x89] || ptr(down,0x48) != actor ||
        !resource(ptr(down,0x30),0x1927e98,&down_id) || !walking(actor)) return false;
    Object mover = find(actor,0x220a450);
    if (ptr(mover,0) != game+0x1988c60 || ptr(mover,0x48) != actor || !mover[0x151]) return false;
    int index = integer(down,0x6c);
    Object manager = ptr(dodge,0x58);
    bool (*active)(Object,int,int) = (void *)ptr(ptr(manager,0),0xc0);
    return index >= 0 && index < 0xffff && active && active(manager,index,0);
}

static Object anim_slot(Object manager, int index, const char *expected)
{
    if (!manager || index < 0 || index >= integer(manager,0x50) || index >= 0xffff ||
        !ptr(manager,0x58)) return NULL;
    Object slot = ptr(manager,0x58) + (size_t)index*0x40;
    const char *name = (const char *)ptr(slot,0);
    return name && !strcmp(name,expected) && integer(slot,8) >= 0 && !slot[0xd] ? slot : NULL;
}

/* One timed entry can be released via the native deactivation routine.
   The row may already be gone while the Knockdown tag is still active.
   In that case only request a roll. Never clear a pin or a scripted timer. */
static bool releasable(Object down, Object dodge)
{
    int count = integer(down,0x78);
    Object entry = ptr(down,0x60);
    if (count == 0) return !entry && can_end_down(down);
    Object row = ptr(down,0x80);
    if (count != 1 || integer(down,0x7c) < 1 || !row || ptr(row,0) != entry ||
        !player_entry(entry) || !anim_slot(ptr(dodge,0x58),integer(down,0x68),"Knockdown"))
        return false;
    float duration = number(row,8), remaining = number(row,0xc);
    return duration > 0 && duration < FLT_MAX && remaining > 0 &&
           remaining <= duration && can_end_down(down);
}

static void track_fall(Recovery *f, Object actor, double now, bool down, bool rising, bool grounded)
{
    if (f->actor != (uintptr_t)actor || now < f->last || now-f->last > .5 || !down)
        *f = (Recovery){.actor=(uintptr_t)actor};
    f->last = now;
    if (!down) return;
    if (!f->active || (f->getting_up && !rising)) {
        f->active = true;
        f->grounded = false;
        f->timed = f->ended = false;
        f->down = now;
        notice(DOWN);
    }
    if (grounded && !f->grounded) {
        f->landed = now;
        notice(ON_FLOOR);
    }
    if (f->grounded && !grounded && !rising) notice(BOUNCE);
    f->grounded = grounded;
    if (rising && !f->getting_up) {
        f->rising = now;
        f->prolonged = now-f->down >= cfg.prolonged;
        if (f->prolonged) notice(LONG_DOWN);
        /* Keep the two times paired. Separate first-occurrence notices can
           describe different knockdowns over a long playtest. */
        static unsigned samples;
        if (cfg.diagnostics && samples < 5) {
            char line[160];
            snprintf(line,sizeof line,"%.3f  Fall %u. Observed %.0f ms before GettingUp. Dodge delay %.0f ms.\r\n",
                     now,++samples,(now-f->down)*1000,(f->prolonged ? cfg.long_stand : cfg.stand)*1000);
            write_mod_status(line,TRUE);
        }
    }
    f->getting_up = rising;
}

static void publish_landing(Object actor, const Recovery *f)
{
    bool valid=f->active && f->grounded && f->timed && !f->getting_up;
    if (!valid && !atomic_load_explicit(&landed_actor,memory_order_relaxed)) return;
    AcquireSRWLockExclusive(&landing_lock);
    if (valid) {
        landing=(Landing){.actor=(uintptr_t)actor,.world=(uintptr_t)ptr(game,0x8982c40),
                          .landed=f->landed,.last=f->last};
        memcpy(&landing.id,actor+8,sizeof(Id));
    } else landing=(Landing){0};
    landed_actor=landing.actor;
    ReleaseSRWLockExclusive(&landing_lock);
}

static bool current_landing(Object actor, double now, float delay, double request)
{
    if (!actor || atomic_load_explicit(&landed_actor,memory_order_relaxed)!=(uintptr_t)actor) return false;
    AcquireSRWLockShared(&landing_lock);
    Landing l=landing;
    ReleaseSRWLockShared(&landing_lock);
    return l.actor==(uintptr_t)actor && l.world==(uintptr_t)ptr(game,0x8982c40) &&
           !memcmp(&l.id,actor+8,sizeof(Id)) && now>=l.last && now-l.last<=.1 &&
           now-l.landed>=delay && request>=l.landed;
}

static bool can_recover(const Recovery *f, double now)
{
    return f->active && f->getting_up && now-f->rising >= (f->prolonged ? cfg.long_stand : cfg.stand);
}

static bool can_stagger(Hit h, Object actor, double now, float active)
{
    if (h.actor != (uintptr_t)actor || now < h.at || now-h.at > 2.5) return false;
    float wait;
    switch (h.kind) {
        case SMALL_HIT: wait = cfg.stagger; break;
        case LARGE_HIT: wait = cfg.heavy_stagger; break;
        case PUSHED: wait = cfg.knockback; break;
        default: return false;
    }
    return active >= wait && now-h.at >= wait;
}

static bool can_leave(Swing s, Object actor, int index, double now)
{
    if (s.actor != (uintptr_t)actor || index < 0 || index >= (int)ARRAYSIZE(strikes) ||
        s.move != index || s.opened < 0 || s.closed < s.opened || now < s.closed ||
        now-s.closed > 1.5 || (!cfg.active_hits && now < s.frozen_until)) return false;
    switch (strikes[index].kind) {
        case LIGHT: return (s.hit && s.contact >= s.opened) || now-s.closed >= cfg.miss;
        case HEAVY: return now-s.closed >= cfg.heavy;
        case FINISHER: case POWER: return now-s.closed >= cfg.power;
        default: return false;
    }
}

enum DamagePhase { INVALID_EVENTS, NO_DAMAGE, LIVE_DAMAGE };
static enum DamagePhase damage_phase(Object melee)
{
    int count = integer(melee,0x1b0);
    Object events = ptr(melee,0x1b8);
    if (count < 0 || count > 64 || count > integer(melee,0x1b4) || (count && !events))
        return INVALID_EVENTS;
    enum DamagePhase result = NO_DAMAGE;
    for (int i=0; i<count; ++i) {
        Object event = events+i*0x50, definition = ptr(event,0x10);
        int hits = integer(event,0);
        if (ptr(definition,0) != game+0x19294e8 || hits < 0 || hits > 64 ||
            hits > integer(event,4) || (hits && !ptr(event,8))) return INVALID_EVENTS;
        const char *name = (const char *)ptr(definition,0x20);
        if (!name) return INVALID_EVENTS;
        if (strstr(name,"Damage")) result = LIVE_DAMAGE;
    }
    return result;
}

typedef struct {
    Window window;
    Object dodge, veto, entry;
    int move;
    double attack, press;
    bool relaxed;
} Choice;

/* This is a synchronous query, shared by jumping and dodging. Never approve a
   jump, a different actor or a separate engine query while servicing input. */
static _Thread_local Choice current;
static bool allowed(Object owner, Object msg)
{
    return owner && owner == current.veto && ptr(msg,0) == game+0x1919718;
}
static void on_down(Object state, Object msg)
{
    if ((current.window == RISING || current.window == GROUND_ROLL) &&
        allowed(state,msg) && integer(state,0x78) > 0 && !state[0x88]) {
        current.relaxed = true;
        if (current.window == RISING) notice(STAND);
        return;
    }
    down_check(state,msg);
}
static void on_stagger(Object state, Object msg)
{
    if (current.window == REELING && allowed(state,msg) && state[0x50] && !state[0x6d]) {
        current.relaxed = true;
        notice(STAGGER);
        return;
    }
    stagger_check(state,msg);
}

static void on_check(Object dodge, Object msg)
{
    if (current.window != NORMAL && current.dodge == dodge && dodge[0xa5] &&
        ptr(msg,0) == game+0x1919718) {
        /* This read-only handler examines fields through +a6. Suppress only
           Disable_Dodge in its local view. Keep exhaustion, active roll, the
           context check and every other observer's veto in the real message. */
        _Alignas(16) BYTE view[0xb0];
        memcpy(view,dodge,sizeof view);
        view[0xa5] = 0;
        current.relaxed = true;
        notice(GATE);
        dodge_check(view,msg);
    } else dodge_check(dodge,msg);
}

static bool valid_queue(Object melee)
{
    int count = integer(melee,0x278);
    if (!count) return true;
    Object queued = ptr(melee,0x280);
    if (count != 1 || !queued || integer(melee,0x27c) < 1) return false;
    int next = integer(queued,8);
    return next >= -1 && next <= 7;
}

static bool safe_queue(Object melee)
{
    int type=integer(melee,0x1c8);
    return (type==0 || type==1 || type==2 || type==7) && valid_queue(melee);
}

/* The landing damage starts at frame zero. When the graph already entered
   the damage interval before clip selection, f7c700 imports it directly
   instead of delivering an opening event to on_event. */
static bool slam_evidence(Object melee, Object actor, double attack)
{
    static const Id land_damage=ID(d4f9fc2a57c8497c,be82a2457ddf1d8c);
    Swing active=current_swing();
    if (active.actor==(uintptr_t)actor && active.attack==attack && active.move==SLAM_MOVE &&
        (active.opened>=attack || active.closed>=attack)) return true;
    if (damage_phase(melee)!=LIVE_DAMAGE) return false;
    Object events=ptr(melee,0x1b8);
    for (int i=0;i<integer(melee,0x1b0);++i)
        if (resource(ptr(events+i*0x50,0x10),0x19294e8,&land_damage)) return true;
    return false;
}

static bool slam_grounded(Object melee, Object actor, Object dodge)
{
    if (ptr(actor,0x80)) return false;
    Object mover=find(actor,0x220a450);
    return ptr(mover,0)==game+0x1988c60 && ptr(mover,0x48)==actor && mover[0x151] &&
           tag(ptr(dodge,0x58),integer(ptr(melee,0x250),8));
}

/* Sample floor contact before looking for a button. Never carry a tap
   made in the air through to the first grounded update. */
static struct { uintptr_t actor, world; double attack, landed, last; } slam_floor;
static void observe_slam(Object melee, Object actor, Object dodge, double now)
{
    if (!melee || !slam_clip(melee) || !slam_grounded(melee,actor,dodge)) {
        slam_floor.actor=0;
        return;
    }
    double attack=timestamp(melee,0x1c0);
    uintptr_t world=(uintptr_t)ptr(game,0x8982c40);
    if (slam_floor.actor!=(uintptr_t)actor || slam_floor.world!=world || slam_floor.attack!=attack ||
        !(now>=slam_floor.last && now-slam_floor.last<=.25)) {
        slam_floor.actor=0;
        if (!(attack>=0 && now>=attack) || !slam_evidence(melee,actor,attack)) return;
        slam_floor.actor=(uintptr_t)actor;
        slam_floor.world=world;
        slam_floor.attack=attack;
        slam_floor.landed=now;
        notice(SLAM_READY);
    }
    slam_floor.last=now;
}

static bool landed_slam(Object melee, Object actor, Object dodge, double press, double now)
{
    if (slam_floor.actor!=(uintptr_t)actor || !slam_clip(melee) ||
        slam_floor.attack!=timestamp(melee,0x1c0) || slam_floor.world!=(uintptr_t)ptr(game,0x8982c40) ||
        !(press>=slam_floor.landed && now-slam_floor.landed>=cfg.slam_delay &&
          now-slam_floor.landed<1.5) || !valid_queue(melee) || !slam_grounded(melee,actor,dodge)) return false;
    if (cfg.active_hits) return true;
    Swing active=current_swing();
    return active.actor==(uintptr_t)actor && active.attack==slam_floor.attack &&
           active.move==SLAM_MOVE && active.closed>=active.attack;
}

/* +1c0 identifies the queued attack. +248 is when it actually started.
   MeleeMoveStart can arrive before the weapon selects its clip. Require
   the native start flag and active clip tag, and reject any damage edge
   seen for this action, including between hits of a multi-hit animation. */
static bool before_hit(Swing active, Object actor, int index, double attack)
{
    return index >= 0 && !(active.actor == (uintptr_t)actor && active.attack == attack &&
                           active.committed);
}

static bool can_windup(Object melee, Object dodge, Swing active, Choice choice,
                       Object actor, double now, double press)
{
    if (!cfg.windup || !melee[0x3c9] || melee[0x3ca] ||
        !before_hit(active,actor,choice.move,choice.attack)) return false;
    Object entry = ptr(melee,0x250);
    double began = timestamp(melee,0x248);
    Object clip = ptr(entry,0);
    if (!clip || !(began >= choice.attack && press >= began && now-began >= cfg.startup &&
                    now-began < 1.5)) return false;
    float first = number(clip,0x28);
    /* The negative marker means there is no authored time. For those
       moves require a matching start event as additional evidence. */
    bool early = first < 0 ? active.actor == (uintptr_t)actor && active.move == choice.move &&
                             active.attack == choice.attack && active.opened < 0
                           : now-began < first/cfg.playback;
    return early && tag(ptr(dodge,0x58),integer(entry,8));
}

static Choice choose(Object dodge, Object actor, double now)
{
    Choice choice = {.dodge=dodge,.move=-1};
    Object down = find(actor,0x21a2dc0);
    bool fallen = down && (down[0x58] || down[0x89] || integer(down,0x78) > 0);
    bool observe_ground=cfg.ground_dodge || cfg.early_getup;
    if (cfg.recovery)
        track_fall(&fall,actor,now,fallen,fallen && down[0x89],
                   observe_ground && fallen && on_floor(actor,down,dodge));
    if (observe_ground && fallen && !down[0x89]) {
        int count=integer(down,0x78);
        Object row=ptr(down,0x80);
        if (count) {
            fall.timed=count==1 && integer(down,0x7c)>=1 && row && ptr(row,0)==ptr(down,0x60) &&
                       player_entry(ptr(row,0)) && number(row,8)>0 && number(row,8)<FLT_MAX;
            fall.ended=false;
        } else if (fall.timed && !fall.ended) {
            fall.ended=true;
            static unsigned samples;
            if (cfg.diagnostics && samples<5) {
                char line[144];
                ++samples;
                snprintf(line,sizeof line,"%.3f  Timed knockdown cleared %.0f ms after fall. Ground contact %d.\r\n",
                         now,(now-fall.down)*1000,fall.grounded);
                write_mod_status(line,TRUE);
            }
        }
    }
    if (cfg.early_getup || cfg.ground_exit) publish_landing(actor,&fall);
    Object melee=cfg.slam && !fallen ? spear(actor) : NULL;
    if (cfg.slam) observe_slam(melee,actor,dodge,now);
    double press = timestamp(dodge,0x88);
    if (cfg.diagnostics && cfg.ground_dodge && fallen && !down[0x89] &&
        press!=-DBL_MAX && now>=press && now-press<=cfg.fresh) {
        static double last_press=-DBL_MAX;
        static unsigned samples;
        if (press!=last_press && samples<8) {
            last_press=press;
            ++samples;
            char line[240];
            snprintf(line,sizeof line,"%.3f  Dodge input while down. Age %.0f ms, grounded %.0f ms, "
                     "timed %d, entries %d, walking %d, release allowed %d, already rolling %d.\r\n",
                     now,(now-press)*1000,fall.grounded ? (now-fall.landed)*1000 : -1.,
                     fall.timed,integer(down,0x78),walking(actor),
                     ptr(down,0x48)==actor && can_end_down(down),tag(ptr(dodge,0x58),integer(dodge,0x60)));
            write_mod_status(line,TRUE);
        }
    }
    if (press == -DBL_MAX || !(now >= press && now-press <= cfg.fresh) ||
        !walking(actor) || tag(ptr(dodge,0x58),integer(dodge,0x60))) return choice;
    if (fallen) {
        if (cfg.ground_dodge && !down[0x89]) notice(DOWN_PRESS);
        if (cfg.ground_dodge && fall.timed && fall.grounded && press >= fall.landed &&
            now-fall.landed >= cfg.ground_delay && releasable(down,dodge)) {
            notice(GROUND_WINDOW);
            choice.window = GROUND_ROLL;
            choice.veto = down;
            choice.entry = ptr(down,0x60);
        } else if (cfg.recovery && ptr(down,0x48) == actor &&
                   resource(ptr(down,0x30),0x1927e98,&down_id) &&
                   can_recover(&fall,now) && can_end_down(down)) {
            choice.window = RISING;
            choice.veto = down;
        }
        return choice;
    }
    Object stagger = find(actor,0x21aae20);
    if (stagger && stagger[0x50]) {
        if (cfg.recovery && resource(ptr(stagger,0x30),0x192dfd0,&stagger_id)) {
            AcquireSRWLockShared(&hit_lock);
            Hit last = hit;
            ReleaseSRWLockShared(&hit_lock);
            if (can_stagger(last,actor,now,number(stagger,0x64))) {
                choice.window = REELING;
                choice.veto = stagger;
            }
        }
        return choice;
    }
    if (!cfg.cancels) return choice;
    if (!cfg.slam) melee=spear(actor);
    if (!melee) return choice;
    bool slam=landed_slam(melee,actor,dodge,press,now);
    if (!slam && !safe_queue(melee)) return choice;
    enum DamagePhase phase = damage_phase(melee);
    if (phase == INVALID_EVENTS || (phase == LIVE_DAMAGE && !cfg.active_hits)) return choice;
    choice.attack = timestamp(melee,0x1c0);
    if (!isfinite(choice.attack) || choice.attack == -DBL_MAX || press < choice.attack) return choice;
    if (slam) {
        choice.window=SLAM_ROLL;
        choice.entry=ptr(melee,0x250);
        /* Native acceptance consumes +88 before accepted() runs. */
        choice.press=press;
    } else if (phase == NO_DAMAGE && integer(melee,0x1c8) == 2 && !ptr(melee,0x250) &&
        tag(ptr(dodge,0x58),integer(melee,0x388))) {
        choice.window = HELD_CHARGE;
        notice(CHARGE);
    } else {
        Swing active = current_swing();
        choice.move = move_index(melee);
        if (choice.move < 0) return choice;
        bool between_hits = active.actor == (uintptr_t)actor && active.attack == choice.attack &&
                            active.move == choice.move && active.opened >= 0 && active.closed < 0 &&
                            now >= active.opened && now-active.opened < 2;
        if (cfg.active_hits && (phase == LIVE_DAMAGE || between_hits))
            choice.window = MID_SWING;
        else if (active.attack == choice.attack && can_leave(active,actor,choice.move,now))
            choice.window = SWING;
        else if (can_windup(melee,dodge,active,choice,actor,now,press)) {
            choice.window = WINDUP;
            notice(EARLY_SWING);
        }
    }
    return choice;
}

typedef struct { uintptr_t actor; double at; Window window; bool relaxed, record, cancel; } Pending;
static SRWLOCK pending_lock = SRWLOCK_INIT;
static Pending pending;

enum Outcome { REQUESTED, CONFIRMED, EXPIRED, REPLACED };
static void trace_window(Pending action, enum Outcome outcome)
{
    static const char *const labels[] = {"normal","get-up","stagger","strike","charge","wind-up",
                                         "mid-swing","slam landing","ground roll"};
    static const char *const outcomes[] = {"dodge requested","animation confirmed","request expired","request replaced"};
    if (!action.record) return;
    char line[180];
    snprintf(line,sizeof line,"%.3f  %s %s. Request %.3f. Earlier exit used %s.\r\n",
             game_seconds(),labels[action.window],outcomes[outcome],
             action.at,action.relaxed ? "yes" : "no");
    write_mod_status(line,TRUE);
}

/* f17690 schedules Dodge for a single evaluation. Extend only that live,
   already scheduled bool. The stock manager still owns reset and expiry.
   Never submit another request or charge stamina a second time. */
static void extend_request(Object dodge)
{
    if (cfg.pulse <= 0) return;
    Object slot = anim_slot(ptr(dodge,0x58),integer(dodge,0x64),"Dodge");
    if (!slot || slot[0x20] != 1 || !(number(slot,0x10) > 0 && number(slot,0x10) < cfg.pulse)) return;
    memcpy(slot+0x10,&cfg.pulse,sizeof cfg.pulse);
    notice(PULSE);
}

/* A confirmed animation is too late to break out of the prior action.
   Revalidate and release it once, only after all native dodge checks pass. */
static void accepted(Choice used, Object actor, double request)
{
    /* f17734 copies the request time to +90 for an exhausted stumble. */
    if (used.window == NORMAL || actor != player_actor() || !walking(actor) ||
        timestamp(used.dodge,0x90) == request) return;
    if (used.window == GROUND_ROLL) {
        Object down = find(actor,0x21a2dc0);
        if (down != used.veto || !on_floor(actor,down,used.dodge) ||
            ptr(down,0x60) != used.entry || !releasable(down,used.dodge)) return;
        if (used.entry) {
            end_down(down,used.entry);
            if (integer(down,0x78)) return;
            notice(RELEASED_DOWN);
        }
        if (cfg.ground_exit) {
            AcquireSRWLockExclusive(&pending_lock);
            if (pending.actor==(uintptr_t)actor && pending.at==request) pending.cancel=true;
            ReleaseSRWLockExclusive(&pending_lock);
        }
    } else if (used.window == RISING) {
        if (find(actor,0x21a2dc0) != used.veto || !can_end_down(used.veto)) return;
    } else if (used.window == REELING) {
        return;
    } else {
        Object melee = spear(actor);
        if (!melee || timestamp(melee,0x1c0) != used.attack) return;
        if (used.window==SLAM_ROLL) {
            if (ptr(melee,0x250)!=used.entry || !landed_slam(melee,actor,used.dodge,
                used.press,game_seconds())) return;
        } else if (!safe_queue(melee)) return;
        enum DamagePhase phase = damage_phase(melee);
        if (phase == INVALID_EVENTS || (phase == LIVE_DAMAGE && !cfg.active_hits)) return;
        if (used.window == HELD_CHARGE) {
            if (integer(melee,0x1c8) != 2 || ptr(melee,0x250) || phase != NO_DAMAGE) return;
        } else if (used.window!=SLAM_ROLL) {
            if (used.move < 0 || move_index(melee) != used.move) return;
            if (!cfg.active_hits && used.window == WINDUP &&
                !before_hit(current_swing(),actor,used.move,used.attack)) return;
        }
        /* f85ec0 clears the queue and closes each active hit through f7bbb0.
           Contacts already resolved keep their damage. */
        interrupt_swing(melee,NULL);
        if (used.window==SLAM_ROLL) notice(SLAM_CANCEL);
        notice(CANCEL);
        if (cfg.direct_roll) {
            AcquireSRWLockExclusive(&pending_lock);
            if (pending.actor == (uintptr_t)actor && pending.at == request)
                pending.cancel = true;
            ReleaseSRWLockExclusive(&pending_lock);
        }
    }
    extend_request(used.dodge);
}

static void on_update(Object dodge, Object update)
{
    Object actor = ptr(dodge,0x48);
    if (!actor || !resource(ptr(dodge,0x30),0x1921898,&dodge_id) || actor != player_actor()) {
        update_dodge(dodge,update);
        return;
    }
    double now = game_seconds(), before = timestamp(dodge,0x80);
    Choice saved = current;
    current = choose(dodge,actor,now);
    update_dodge(dodge,update);
    Choice used = current;
    current = saved;
    double requested = timestamp(dodge,0x80);
    if (requested == before) {
        if (cfg.diagnostics && used.window==GROUND_ROLL) notice(GROUND_WAIT);
        return;
    }
    bool sent = requested >= now && requested != -DBL_MAX && isfinite(requested);
    Pending next = {(uintptr_t)actor,requested,used.window,used.relaxed,false,false};
    AcquireSRWLockExclusive(&pending_lock);
    /* Sample requests and their outcomes together. A later confirmation
       should never be paired with a different, earlier press in the log. */
    static BYTE samples[2][GROUND_ROLL+1];
    if (cfg.diagnostics && sent && used.window != NORMAL && samples[used.relaxed][used.window] < 4) {
        ++samples[used.relaxed][used.window];
        next.record = true;
    }
    Pending old = pending;
    pending = sent ? next : (Pending){0};
    ReleaseSRWLockExclusive(&pending_lock);
    if (old.actor == (uintptr_t)actor && old.at == before)
        trace_window(old,sent ? REPLACED : EXPIRED);
    if (!sent) return;
    accepted(used,actor,requested);
    trace_window(next,REQUESTED);
}

static void on_post(Object dodge, Object update)
{
    double requested = timestamp(dodge,0x80);
    post_animation(dodge,update);
    if (requested == -DBL_MAX || timestamp(dodge,0x80) != -DBL_MAX) return;
    Object actor = ptr(dodge,0x48);
    if (!actor || !resource(ptr(dodge,0x30),0x1921898,&dodge_id) || actor != player_actor()) return;
    InterlockedIncrement(&roll_generation);
    if (!cfg.recovery && !cfg.cancels) return;
    AcquireSRWLockExclusive(&pending_lock);
    Pending used = pending;
    pending = (Pending){0};
    ReleaseSRWLockExclusive(&pending_lock);
    if (used.actor != (uintptr_t)actor || used.at != requested || used.window == NORMAL) return;
    trace_window(used,CONFIRMED);
}
