#pragma once
#include <stdarg.h>
#include <stdatomic.h>

/* MeleeDamageComponent submits one row per contact and damage type. Unlike
   a dodge, a parry should never suppress another victim or an elemental
   row on the same shape. The two callers at f6f30e and f6f385 initialise
   the shared part outputs before the loop. A deflected row leaves them alone. */
typedef void (*SubmitRow)(Object,Object,Object,Object,Object,Object,Object);
static SubmitRow submit_row;
static Handler handle_input;
static Object (*action_index)(Object,Object,BYTE *);
static int (*input_slot)(Object,int);
static bool (*read_buttons)(Object,int,Object);
static bool (*game_focused)(void);
static Handler ai_breather;
static Object (*shield_pool)(Object,int);
static float (*shield_cost)(Object,float,Object,int);
static void (*spend_shield)(Object,float,Object,int);
static float (*strike_severity)(Object,float);
static const Id shield_reserve_id=ID(391cd6f6de4f4191,ab79515e9d5aa858);
static Id *(*enum_value)(Object,Id *,const Id *,Object);
static const Id physical_type = ID(4eb9ab2a124f49b8,9b31311d81044b5d);
static const Id machine_type = ID(7f0e511d48344f1c,8d7a7928b1dbbdae);
static const Id buddy_id = ID(002f27fe45c741ac,a8246ddca79397e1);
static const Id size_id = ID(beddb6e41bea4c3d,886098dd1259c77f);
static const Id small_id = ID(1595441e8f474737,ad4a872a6077f3d8);
static const Id medium_id = ID(2a256c8c570b4e36,b4d6efbd267fee25);
static const Id large_id = ID(2c6c2eaee5d247e4,919dd606b0649869);

typedef struct { double position[3]; float basis[3][3]; int padding; } Pose;
_Static_assert(sizeof(Pose)==64,"WorldTransform size");

static struct {
    Object (*model)(Object);
    Object (*describe)(Object,BYTE,Object,Object,Object,BYTE);
    Object (*create)(Object,Object,BYTE,Object);
    void (*finish)(Object);
    int (*part)(Object);
    Object (*init)(Object,Object,Object,float,const float *,float,int);
    Handler enqueue;
    void (*message)(Object,Object,int);
    void (*release)(Object);
    void (*clear)(Object);
} response;

/* Match ShieldBlockComponent's retaliation at 12d1932 / 12d1c46. It
   creates a fresh MeleeAttack chain, never reuses the aggressor's event.
   The queue copies the packet and retains its own references. */
static bool retaliate(Object actor, Object enemy, Object type, Object contact, int part, float severity)
{
    if (!ptr(game,0x8982c98) || !ptr(game,0x8982a88) || !ptr(game,0x8982c40) ||
        !ptr(enemy,0xd0) || !resource(type,0x18a7420,&physical_type)) return false;
    if (part < 0) return false;
    _Alignas(16) BYTE info[0xa0]={0}, packet[0xc0]={0}, header[16]={0};
    _Alignas(16) const float impulse[4]={0};
    response.describe(info,9,actor,actor+0x190,response.model(actor),0);
    Object event = response.create(NULL,NULL,1,info);
    bool valid = ptr(event,0x38) != NULL;
    if (valid) {
        int flags = 8 | 64; /* NonLethal and NoModifiers. No HP, tear or impulse. */
        memcpy(header,&type,8);
        memcpy(header+8,&flags,4);
        response.init(packet,event,header,0,impulse,severity,part);
        for (size_t i=0; i<3; ++i) {
            float normal = -number(contact,0x60+4*i);
            memcpy(packet+0x50+4*i,&normal,4);
        }
        memcpy(packet+0x98,contact+0x48,24);
        packet[0xb0] = 1;
        response.enqueue(enemy,packet);
        Object owner = ptr(packet,0x40);
        if (owner) response.release(owner);
        memset(packet+0x40,0,8);
        response.clear(packet+0x20);
    }
    response.finish(info);
    return valid;
}

/* As in RopeAnchorComponent at 114cced, query EnemySize by the entity
   instance UUID. Never infer size from health, attack strength or distance. */
static Object size_fact(Object actor)
{
    Object receiver = find(actor,0x21b49f0), settings = ptr(receiver,0x30);
    if (ptr(receiver,0x48)!=actor || !resource(settings,0x19378d8,&buddy_id)) return NULL;
    Object fact = ptr(settings,0x38);
    if (!resource(fact,0x1830bf0,&size_id)) return NULL;
    InterlockedIncrement((LONG *)(fact+0x18));
    return fact;
}

static bool stagger_size(Object fact, Object enemy, bool *heavy)
{
    Object facts = ptr(game,0x897a600);
    Id value={0}, key;
    memcpy(&key,enemy+8,sizeof key);
    if (facts) enum_value(facts,&value,&key,fact);
    response.release(fact);
    *heavy=!memcmp(&value,&large_id,sizeof value);
    return (cfg.repel_light && !memcmp(&value,&small_id,sizeof value)) ||
           (cfg.repel_medium && !memcmp(&value,&medium_id,sizeof value));
}

/* f70528 / f7060b: the game's target-side MsgSetFactorModelUpdate.
   Mode 1 queues a copy and retains the entity reference. Request this
   once per win, outside locks. Never suspend input or the game clock. */
static void pause_attacker(Object enemy)
{
    if (!cfg.hit_pause || !ptr(game,0x8982c40) || ptr(game,0x18b14b8)!=game+0x978240) return;
    _Alignas(16) BYTE message[0x18]={0};
    Object type=game+0x18b14b8;
    memcpy(message,&type,sizeof type);
    memcpy(message+0x14,&cfg.hit_pause,sizeof(float));
    response.message(enemy,message,1);
}

/* 12d18fb checks the shield owner's associated player. For the local
   Humanoid its getter at 11a7c20 simply reads +308. The AI manager
   owns the timer and its cooldown. Never edit either value ourselves. */
static void request_breather(Object actor)
{
    if (!cfg.breather) return;
    Object player=get_player(0), manager=ptr(game,0x8983168);
    if (ptr(player,0x48)!=actor || ptr(ptr(actor,0),0x48)!=game+0x11a7c20 ||
        ptr(actor,0x308)!=player || ptr(manager,0)!=game+0x19003a8 ||
        ptr(ptr(manager,0x68),0)!=game+0x1900218) {
        notice(PARRY_NO_BREATHER);
        return;
    }
    ai_breather(manager,player);
    notice(PARRY_BREATHER);
}

static bool foreground_game(void)
{
    DWORD pid=0;
    HWND window = GetForegroundWindow();
    wchar_t name[64];
    return window && GetWindowThreadProcessId(window,&pid) && pid==GetCurrentProcessId() &&
           GetClassNameW(window,name,ARRAYSIZE(name)) && lstrcmpiW(name,L"HFWMachineLabHud");
}

static bool read_pose(Object actor, Pose *pose)
{
    CRITICAL_SECTION *guard = (void *)(actor+0x298);
    if (!TryEnterCriticalSection(guard)) return false;
    memcpy(pose,actor+0xd8,sizeof *pose);
    LeaveCriticalSection(guard);
    return isfinite(pose->position[0]) && isfinite(pose->position[1]) && isfinite(pose->position[2]);
}

static double enemy_direction(const Pose *a, const Pose *b)
{
    double x=b->position[0]-a->position[0], y=b->position[1]-a->position[1];
    double fx=a->basis[1][0], fy=a->basis[1][1];
    double length=hypot(x,y)*hypot(fx,fy);
    return isfinite(length) && length>.001 ? (fx*x+fy*y)/length : NAN;
}

typedef struct {
    float side, lift; /* signed model-space response, right and up positive */
    float x, z;       /* measured metres from the player's origin */
    bool measured, heavy;
    float push[2];    /* unit, model X and Y, away from the attacker */
} BlockPoint;

static float signed_unit(float value)
{
    return fmaxf(-1,fminf(1,value));
}

/* Both damage paths pass contact+30 as hit_data. HitPosition at +18 is
   a WorldPosition. Subtract in double precision before projecting onto
   the player's current right and up axes. Never retain a collision. */
static BlockPoint block_point(const Pose *body, const Pose *enemy, Object contact)
{
    BlockPoint point={0};
    double x=enemy->position[0]-body->position[0], y=enemy->position[1]-body->position[1];
    double length=hypot(x,y);
    double right=x*body->basis[0][0]+y*body->basis[0][1];
    if (isfinite(right) && isfinite(length) && length>.001)
        point.side=signed_unit((float)(right/length));
    /* Straight back when the attacker shares her position. */
    double ahead=x*body->basis[1][0]+y*body->basis[1][1], away=hypot(right,ahead);
    bool bearing=isfinite(away) && away>.001;
    point.push[0]=bearing ? (float)(-right/away) : 0;
    point.push[1]=bearing ? (float)(-ahead/away) : -1;
    double hit[3], across=0, height=0, distance=0;
    memcpy(hit,contact+0x48,sizeof hit);
    for (int j=0;j<3;++j) {
        double d=hit[j]-body->position[j];
        distance+=d*d;
        across+=d*body->basis[0][j];
        height+=d*body->basis[2][j];
    }
    if (!(distance<=9 && fabs(across)<=2 && height>=.05 && height<=2.75)) return point;
    point.measured=true;
    point.x=(float)across;
    point.z=(float)height;
    /* A near-centre torso contact has little lateral leverage. Let the
       bearing contribute there, but let a crossing weapon choose its side. */
    float reach=signed_unit(point.x/.46f);
    point.side=signed_unit(reach+.55f*(1-fabsf(reach))*point.side);
    point.lift=signed_unit((point.z-1.2f)/.65f);
    return point;
}

/* Budget events, never frames. The last line marks the end of coverage
   even if the game exits without running the visual teardown hook. */
enum { PARRY_TRACE_LIMIT=4096, FOLLOW_TRACE_LIMIT=512 };
static _Atomic unsigned parry_lines, follow_lines;

static bool trace_slot(_Atomic unsigned *lines, unsigned limit, const char *last)
{
    if (!cfg.diagnostics || atomic_load_explicit(lines,memory_order_relaxed)>limit) return false;
    unsigned index=atomic_fetch_add_explicit(lines,1,memory_order_relaxed);
    if (index==limit) write_mod_status(last,TRUE);
    return index<limit;
}

/* Never write while holding a guard or entity lock. Elapsed time refers
   to the last accepted press, including holds longer than ten seconds. */
static void __attribute__((format(printf,4,5)))
trace_event(double now, double age, double direction, const char *format, ...)
{
    if (!trace_slot(&parry_lines,PARRY_TRACE_LIMIT,
                    "Parry event log limit reached. Further events omitted this launch.\r\n")) return;
    char text[288], result[144], angle[48]="", elapsed[64]="";
    va_list args;
    va_start(args,format);
    vsnprintf(result,sizeof result,format,args);
    va_end(args);
    if (isfinite(direction)) snprintf(angle,sizeof angle,", %.1f degrees from front",
        acos(fmin(1.,fmax(-1.,direction)))*57.29577951308232);
    if (age>=0 && isfinite(age*1000)) snprintf(elapsed,sizeof elapsed,", %.0f ms after press",age*1000);
    snprintf(text,sizeof text,"%.3f  Parry %s%s%s.\r\n",now,result,elapsed,angle);
    write_mod_status(text,TRUE);
}

static void trace_parry(double now, const char *result, double age, double direction)
{
    trace_event(now,age,direction,"%s",result);
}

enum { CUE_RAISE=1, CUE_FLASH=2, CUE_SOUND=4, CUE_BLOCK=8, CUE_BLOCK_SOUND=16, CUE_FREEZE=32, CUE_KICK=64,
       CUE_WIN=CUE_FLASH|CUE_SOUND|CUE_FREEZE|CUE_KICK };
typedef struct {
    double at, floor;
    float elapsed, speed;
    bool active, planting;
} GuardStep;

/* Retain identities only. No stored entity or attack pointer is dereferenced. */
typedef struct {
    uintptr_t actor, world, enemy, chain;
    Id player_id, enemy_id;
    /* tried is the last timed attempt and owns the cooldown. pressed is
       when the current shield went up, which can be later on a hold. */
    double pressed, tried, last, success, last_floor, release_age, block_at, broken_at;
    ULONGLONG sampled;
    int clip_tag;
    double attack;
    bool held, armed, counter, hidden, deflected, sustain, braced;
    /* wanted lasts from a fresh press until its release, a break or a
       spear attack. plain marks a guard raised with no timed window. */
    bool wanted, plain;
    /* The parry came from a button combination, whose first button may
       have reached the game before the second one went down. */
    bool combo;
    /* A win that has yet to earn its valor. */
    bool valor;
    BlockPoint point;
    unsigned cues, traced;
    GuardStep step, shove;
} Guard;
static Guard guard;
static SRWLOCK guard_lock = SRWLOCK_INIT;
static _Atomic LONG live_guard;

/* A held guard can receive overlapping blows. Keep the last few contact
   identities separate from the attacker who earned a timed counter.
   Only touch this history under guard_lock, never from a pose callback. */
typedef struct {
    uintptr_t enemy, chain;
    Id id;
    double at;
} ShieldContact;
static ShieldContact contacts[4];
static unsigned next_contact;

static bool defending(const Guard *g)
{
    return g->armed || g->sustain;
}

static void remember_contact(Object enemy, uintptr_t chain, double now)
{
    if (!chain) return;
    ShieldContact *c=&contacts[next_contact++%ARRAYSIZE(contacts)];
    *c=(ShieldContact){.enemy=(uintptr_t)enemy,.chain=chain,.at=now};
    memcpy(&c->id,enemy+8,sizeof c->id);
}

static bool repeated_block(Object enemy, uintptr_t chain, double now)
{
    if (!chain) return false;
    for (size_t i=0;i<ARRAYSIZE(contacts);++i) {
        const ShieldContact *c=contacts+i;
        if (c->chain==chain && c->enemy==(uintptr_t)enemy && now>=c->at &&
            now-c->at<=cfg.follow+1e-6 && !memcmp(&c->id,enemy+8,sizeof(Id))) return true;
    }
    return false;
}

/* Look up type 5 exactly as the shield handler does at 12d1247. The
   component and settings must both belong to Aloy. No cached pointers,
   writes to the resource, or substitutions from dodge or weapon stamina. */
static Object player_shield(Object actor)
{
    /* Native guard and debit both skip an inactive owner (12d1214,
       1170631). Otherwise the game can refuse an already priced debit. */
    Object owner=ptr(actor,0x78);
    if (owner && !owner[0x31]) return NULL;
    Object pool=shield_pool(actor,5);
    if (ptr(pool,0)!=game+0x1956e48 || ptr(pool,0x48)!=actor) return NULL;
    Object settings=ptr(pool,0x30);
    if (!resource(settings,0x1957300,&shield_reserve_id) || integer(settings,0x20)!=5 ||
        !(number(pool,0x50)>=0 && isfinite(number(pool,0x50)))) return NULL;
    return pool;
}

static bool same_player(const Guard *g, Object actor)
{
    return actor && g->actor==(uintptr_t)actor && g->world==(uintptr_t)ptr(game,0x8982c40) &&
           !memcmp(&g->player_id,actor+8,sizeof(Id));
}

static bool same_enemy(const Guard *g, Object enemy)
{
    return enemy && g->enemy==(uintptr_t)enemy && !memcmp(&g->enemy_id,enemy+8,sizeof(Id));
}

static bool leaving_for_parry(Object manager, Object actor)
{
    if (!atomic_load_explicit(&live_guard,memory_order_relaxed)) return false;
    AcquireSRWLockShared(&guard_lock);
    Guard g=guard;
    ReleaseSRWLockShared(&guard_lock);
    double age=game_seconds()-g.pressed;
    if (!same_player(&g,actor) || !isfinite(age) || age<0 || age>cfg.exit_time || g.clip_tag<0 ||
        GetTickCount64()-g.sampled>500 || !tag(manager,g.clip_tag) || in_reaction(actor)) return false;
    Object dodge=find(actor,0x219c770), melee=spear(actor);
    if (ptr(dodge,0x58)!=manager || timestamp(dodge,0x80)!=-DBL_MAX ||
        tag(manager,integer(dodge,0x60)) || !melee) return false;
    double attack=timestamp(melee,0x1c0);
    return attack==-DBL_MAX || attack==g.attack;
}

/* Keep the floor sample separate. A short break in contact must never
   mask a roll, hit reaction, climb, focus, wheel or change of state. */
static const char *guard_state(Object actor, Object dodge, bool *floor)
{
    Object manager = ptr(dodge,0x58);
    if (!manager || ptr(dodge,0x48)!=actor) return "dodge controller unavailable";
    if (!walking(actor)) return "outside walking state";
    if (ptr(actor,0x80)) return "attached to another entity";
    if (integer(actor,0x98)&0xa0000100) return "player state flags";
    if (timestamp(dodge,0x80)!=-DBL_MAX || tag(manager,integer(dodge,0x60))) return "already rolling";
    if (in_reaction(actor)) return "hit reaction";
    Object mover=find(actor,0x220a450), climb=find(actor,0x21a3080);
    Object focus=find(actor,0x21bc370), wheel=find(actor,0x21e6c30);
    if (ptr(mover,0)!=game+0x1988c60 || ptr(mover,0x48)!=actor) return "mover unavailable";
    if (climb && climb[0x50]) return "climbing";
    if (focus && focus[0x164]>=3) return "focus active";
    if (wheel && timestamp(wheel,0x98)!=-DBL_MAX) return "wheel active";
    if (floor) *floor=mover[0x151]!=0;
    else if (!mover[0x151]) return "no floor contact";
    return NULL;
}

static bool recent_floor(double last, double now)
{
    return cfg.floor_grace>0 && now>=last && now-last<=cfg.floor_grace;
}

/* Match the cooldown's microsecond tolerance. Elapsed time is double,
   while a float setting such as 220 ms can round just below its endpoint. */
static bool guard_expired(double age)
{
    return age>cfg.window+1e-6;
}

/* Caller owns guard_lock exclusively. Keep the original press time for
   cooldown and the exact double precision age for same-tick retraction. */
static void end_guard(double age)
{
    guard.armed=false;
    guard.sustain=false;
    guard.braced=false;
    guard.step.active=false;
    guard.cues&=~CUE_RAISE;
    guard.clip_tag=-1;
    guard.release_age=age;
}

/* Seconds after a combination press in which a new attack is its own. */
#define COMBO_LEAK .15
static bool new_spear_action(const Guard *g, Object weapon)
{
    if (!weapon) return false;
    double started=timestamp(weapon,0x1c0);
    /* The exit tag can expire before the guard. Keep comparing against
       the original timestamp even for an interrupt on the press tick. */
    return isfinite(started) && started>=g->pressed && started!=g->attack &&
           !(g->combo && started<=g->pressed+COMBO_LEAK);
}

/* Cut a grounded swing, or a charge that has not been released. Returns
   false while the spear cannot be interrupted safely on this tick. */
static bool cut_spear(Object melee, Object manager, bool charge, int *clip)
{
    if (!melee || !safe_queue(melee)) return false;
    Object entry=ptr(melee,0x250);
    enum DamagePhase phase=damage_phase(melee);
    if (entry) {
        if (move_index(melee)<0 || !tag(manager,integer(entry,8)) || phase==INVALID_EVENTS) return false;
        *clip=integer(entry,8);
    } else if (!charge || phase!=NO_DAMAGE || integer(melee,0x1c8)!=2 ||
               !tag(manager,integer(melee,0x388))) return false;
    interrupt_swing(melee,NULL);
    return true;
}

/* Undo the attack a combination's first button started. The game saw that
   button for a frame or two, before the second one completed the parry. */
static void cut_leaked_attack(const Guard *g, Object actor, Object dodge, double now)
{
    Object melee=spear(actor);
    if (!g->combo || !melee) return;
    double started=timestamp(melee,0x1c0);
    bool swing=isfinite(started) && started>=g->pressed && started!=g->attack &&
               started<=g->pressed+COMBO_LEAK;
    if (!swing && (ptr(melee,0x250) || now-g->pressed>COMBO_LEAK)) return;
    int clip=-1;
    if (!cut_spear(melee,ptr(dodge,0x58),true,&clip)) return;
    AcquireSRWLockExclusive(&guard_lock);
    if (guard.pressed==g->pressed && same_player(&guard,actor)) {
        if (swing) guard.attack=started;
        if (clip>=0) guard.clip_tag=clip;
    }
    ReleaseSRWLockExclusive(&guard_lock);
    notice(PAD_LEAK);
}

/* Shared pad buttons only become a parry in combat on foot. Rolls and hit
   reactions count, since a hold raises the guard once Aloy is free. */
static bool on_foot(Object actor, Object dodge, Object input)
{
    BYTE zero=0;
    Object action=ptr(ptr(dodge,0x30),0x20);
    Object index=action ? action_index(input,action,&zero) : NULL;
    if (!index || integer(index,0)<0 || !game_focused() || ptr(actor,0x80) ||
        !(walking(actor) || in_reaction(actor))) return false;
    Object climb=find(actor,0x21a3080), focus=find(actor,0x21bc370), wheel=find(actor,0x21e6c30);
    return !(climb && climb[0x50]) && !(focus && focus[0x164]>=3) &&
           !(wheel && timestamp(wheel,0x98)!=-DBL_MAX);
}

/* A damage row can arrive between input updates. Close the exact guard
   observed by that callback, without disturbing an earned counter. */
static void cancel_for_spear(const Guard *g, Object actor, double now)
{
    AcquireSRWLockExclusive(&guard_lock);
    bool closing=defending(&guard) && guard.pressed==g->pressed && same_player(&guard,actor);
    if (closing) {
        end_guard(now-g->pressed);
        guard.hidden=true;
        guard.wanted=false;
        guard.step.planting=false;
    }
    ReleaseSRWLockExclusive(&guard_lock);
    if (closing) trace_parry(now,"cancelled by spear",now-g->pressed,NAN);
}

static float smooth_weight(float t)
{
    t=fminf(1,fmaxf(0,t));
    return t*t*(3-2*t);
}

/* One clock for the arm and the unfolding wing. Even a shortened
   window reaches the full guard before it starts to release. */
static float guard_raise(float age)
{
    return smooth_weight(age/fminf(cfg.pose_rise,cfg.window));
}

static float brace_time(double elapsed, float peak)
{
    if (elapsed<=peak) return (float)elapsed;
    return fmaxf(peak,(float)elapsed-cfg.hit_pause);
}

static float impact_pulse(double seconds)
{
    float elapsed=brace_time(seconds,cfg.pulse_rise);
    if (!(elapsed>=0 && elapsed<cfg.pulse_rise+cfg.pulse_fall)) return 0;
    return elapsed<cfg.pulse_rise ? smooth_weight((float)elapsed/cfg.pulse_rise) :
           1-smooth_weight(((float)elapsed-cfg.pulse_rise)/cfg.pulse_fall);
}

/* Two beats. She gives under the blow while the attacker is frozen, then
   throws it aside. The machine log runs near 30 ticks a second, so each
   beat has to last several of them to be seen. A paid block only gives. */
static void answer_blow(double since, bool ordinary, float *absorb, float *sweep)
{
    float clip=brace_time(since,cfg.pose_blend), after=clip-cfg.pose_blend;
    float s=fmaxf(0,fminf(1,after/.15f));
    *absorb=smooth_weight(clip/cfg.pose_blend)*(1-smooth_weight(after/(ordinary ? .20f : .12f)));
    *sweep=ordinary ? 0 : 1-(1-s)*(1-s);
    if (ordinary) *absorb*=.55f;
}

/* Knock a blow out to the side it came from. A central one opens left,
   away from the body, because the shield is on that arm. */
static float throw_side(const BlockPoint *point) { return point->side>.25f ? 1 : -1; }

/* Drive both the pose and the mesh from the same contact. A held shield
   settles back to the raise pose after a hit. A tap finishes its recoil
   even if the player has already released the button. */
typedef struct {
    double age, hold, since;
    bool impact, ordinary;
    float settle, rest;
} GuardView;

/* How long Aloy holds her answer to a timed win. */
static float win_time(void)
{
    return cfg.reaction>0 ? fmaxf(cfg.pose_impact,cfg.reaction_time) : cfg.pose_impact;
}

static GuardView guard_view(const Guard *g, double now, float block, float win)
{
    GuardView view={.age=now-g->pressed,.hold=g->release_age};
    view.ordinary=g->block_at>=g->pressed && g->block_at>g->success;
    float duration=view.ordinary ? block : win;
    double at=view.ordinary ? g->block_at : g->success;
    view.since=now-at;
    view.impact=(view.ordinary || g->deflected) && view.since>=0;
    /* Ease out of the forward thrust and clear a little of the view.
       Freeze the rest fraction at release for a continuous taper. */
    if (g->plain) view.rest=1;
    else if (g->sustain || g->release_age>cfg.window)
        view.rest=smooth_weight((float)((g->sustain ? view.age : fmin(view.age,g->release_age))
                                        -cfg.window)/cfg.pose_fade);
    if (g->sustain) view.hold=INFINITY;
    if (view.impact) {
        if (!view.ordinary) view.hold=fmax(view.hold,at-g->pressed+duration);
        if (view.ordinary || g->sustain || g->release_age>at-g->pressed+duration)
            view.settle=smooth_weight((float)(view.since-duration)/cfg.pose_fade);
        if (view.settle>=1) view.impact=false;
    }
    return view;
}

/* 13b538a requests local walking velocity. The game still applies its
   movement modifiers, time step, body transform and collision handling.
   Integrate distance once per tick, even when velocity is queried twice. */
static bool can_drive(const Guard *g, const GuardStep *s, double from, float span, Object state,
                      Object actor, Object dodge, const Vector *out, double now, float dt, bool *floor)
{
    if (!(now>=from && now-from<span && now>=g->last && now-g->last<=.1 &&
          now>=s->at && (s->at!=-DBL_MAX ? now-s->at : now-from)<=.1 &&
          dt>0 && dt<=.1f && isfinite(out->x) && isfinite(out->y) && GetTickCount64()-g->sampled<=500 &&
          ptr(ptr(actor,0x300),0x1a8)==state && timestamp(dodge,0x80)==-DBL_MAX &&
          !guard_state(actor,dodge,floor) && game_focused())) return false;
    Object weapon=spear(actor);
    return !new_spear_action(g,weapon) && !(weapon && tag(ptr(dodge,0x58),integer(weapon,0x388)));
}

static void parry_step(Object state, Object actor, Object dodge, Vector *out, double now, float dt)
{
    if (!atomic_load_explicit(&live_guard,memory_order_relaxed)) return;
    AcquireSRWLockShared(&guard_lock);
    Guard g=guard;
    ReleaseSRWLockShared(&guard_lock);
    if (!same_player(&g,actor)) return;
    /* Only layer a planted step over a stationary lower body. Once the
       native gait takes over, never reapply it during the same attempt. */
    if (g.step.planting && !(out->x*out->x+out->y*out->y<.0625f)) {
        AcquireSRWLockExclusive(&guard_lock);
        if (guard.pressed==g.pressed && same_player(&guard,actor)) guard.step.planting=false;
        ReleaseSRWLockExclusive(&guard_lock);
    }
    if (!g.step.active || !g.armed) return;
    bool valid=can_drive(&g,&g.step,g.pressed,cfg.window,state,actor,dodge,out,now,dt,NULL);
    float speed=0;
    AcquireSRWLockExclusive(&guard_lock);
    if (guard.armed && guard.step.active && guard.pressed==g.pressed && same_player(&guard,actor)) {
        GuardStep *s=&guard.step;
        if (!valid) s->active=false;
        else if (s->at==now) speed=s->speed;
        else if (s->elapsed>=cfg.step_time) s->active=false;
        else {
            float t=s->elapsed/cfg.step_time;
            s->elapsed=fminf(cfg.step_time,s->elapsed+dt);
            s->at=now;
            speed=s->speed=cfg.step_distance*(smooth_weight(s->elapsed/cfg.step_time)-smooth_weight(t))/dt;
        }
    }
    ReleaseSRWLockExclusive(&guard_lock);
    if (speed>0) {
        out->y+=speed;
        notice(PARRY_STEP);
    }
}

/* A deflected blow drives her back over its own ground. 7394 covers 2.2 m in
   its first 400 ms. Take most of the distance early, then let the boots bite.
   Her own steering drops out and returns as the push fades, or walking into
   the attacker would cancel it. Dodging or using the spear ends it, and
   collision remains the game's own. Rough ground can lose the floor for a
   few ticks. Wait that out, but never push while she is in the air. */
static void parry_shove(Object state, Object actor, Object dodge, Vector *out, double now, float dt)
{
    if (!atomic_load_explicit(&live_guard,memory_order_relaxed)) return;
    AcquireSRWLockShared(&guard_lock);
    Guard g=guard;
    ReleaseSRWLockShared(&guard_lock);
    if (!g.shove.active || !same_player(&g,actor)) return;
    bool floor=false;
    bool valid=g.deflected && !g.hidden &&
               can_drive(&g,&g.shove,g.success,cfg.shove_time+.1f,state,actor,dodge,out,now,dt,&floor);
    float speed=0, steer=1;
    AcquireSRWLockExclusive(&guard_lock);
    if (guard.shove.active && guard.success==g.success && same_player(&guard,actor)) {
        GuardStep *s=&guard.shove;
        if (!valid) s->active=false;
        else if (s->at==now) {
            speed=s->speed;
            steer=s->elapsed/cfg.shove_time;
        } else if (s->elapsed>=cfg.shove_time) s->active=false;
        else {
            float from=1-s->elapsed/cfg.shove_time;
            s->elapsed=fminf(cfg.shove_time,s->elapsed+dt);
            s->at=now;
            float to=1-s->elapsed/cfg.shove_time;
            float distance=cfg.shove*(g.point.heavy ? 1+cfg.heavy_recoil : 1);
            if (floor) s->floor=now;
            speed=s->speed=now-s->floor<=cfg.floor_grace+1e-6 ? distance*(from*from*from-to*to*to)/dt : 0;
            steer=1-to;
        }
    }
    ReleaseSRWLockExclusive(&guard_lock);
    steer*=steer*steer;
    out->x*=steer;
    out->y*=steer;
    if (speed>0) {
        out->x+=speed*g.point.push[0];
        out->y+=speed*g.point.push[1];
        notice(PARRY_SHOVE);
    }
}

static bool button_pressed(Object input, const Binding *key, bool *held_now)
{
    bool edge=false;
    for (size_t i=0; i<ARRAYSIZE(key->code); ++i) {
        if (key->code[i]<0) continue;
        Object bank=input+0x28+36*key->code[i];
        if (bank[4]) {
            *held_now=true;
            if (!bank[0xc]) edge=true;
        }
    }
    return edge;
}

/* Caller owns guard_lock exclusively. Show a spent reserve like a break,
   whether a blow emptied it or the player tried to guard on nothing. */
static void show_broken(double now)
{
    guard.broken_at=now;
    guard.hidden=true;
    guard.cues=0;
    if (cfg.feedback) guard.cues|=CUE_BLOCK;
    if (cfg.impact_sound) guard.cues|=CUE_BLOCK_SOUND;
}

/* The button can go down during a cooldown, a roll or a hit reaction and
   stay down. Raise an ordinary guard once Aloy is free, paid for with
   shield stamina. Only a fresh, accepted press opens a timed window.
   Called with the state and floor checks already passed for this tick. */
static void resume_guard(Object dodge, Object actor, double now)
{
    Object weapon=spear(actor), entry=ptr(weapon,0x250), manager=ptr(dodge,0x58);
    /* Let a swing or a charge finish. Never interrupt one for a hold. */
    if (weapon && ((entry && tag(manager,integer(entry,8))) || tag(manager,integer(weapon,0x388)))) return;
    Object pool=player_shield(actor);
    float available=pool ? number(pool,0x50) : 0;
    bool raised=false, empty=false;
    AcquireSRWLockExclusive(&guard_lock);
    if (guard.wanted && guard.held && !defending(&guard) && same_player(&guard,actor) && guard.last==now) {
        if (available>0) {
            guard.sustain=guard.braced=guard.plain=raised=true;
            guard.combo=false;
            guard.hidden=false;
            guard.pressed=guard.last_floor=now;
            guard.broken_at=-DBL_MAX;
            guard.release_age=cfg.window;
            guard.clip_tag=-1;
            guard.attack=weapon ? timestamp(weapon,0x1c0) : -DBL_MAX;
            guard.step=(GuardStep){.at=-DBL_MAX};
            live_guard=1;
        } else {
            guard.wanted=false;
            /* Leave the display of a timed win alone. */
            empty=pool && !guard.deflected;
            if (empty) {
                guard.pressed=now;
                show_broken(now);
                live_guard=1;
            }
        }
    }
    ReleaseSRWLockExclusive(&guard_lock);
    if (raised) {
        notice(SHIELD_HELD);
        trace_event(now,-1,NAN,"guard raised from a hold, available %.1f",available);
    } else if (empty) {
        rumble(RUMBLE_BREAK);
        trace_event(now,-1,NAN,"hold refused, guard empty");
    }
    else if (!pool) notice(SHIELD_UNAVAILABLE);
}

static void parry_input(Object dodge, Object input, Object actor)
{
    double now=game_seconds();
    ULONGLONG wall=GetTickCount64();
    bool held_now=false;
    bool pressed=button_pressed(input,&cfg.key,&held_now);
    atomic_store_explicit(&pad_gate,on_foot(actor,dodge,input) ? wall+PAD_GATE_MS : 0,memory_order_relaxed);
    PadPress pad_press=take_pad(wall);
    held_now|=pad_press.held;
    pressed|=pad_press.press;
    if (pad_press.press) notice(pad_press.back ? PAD_BACK : PAD_COMBO);
    if (pad_press.gap) trace_event(now,-1,NAN,"controller buttons %d ms apart, too far apart for a parry",pad_press.gap);
    /* An unbound side button can be filtered out of the current action
       banks. Read the local player's physical sample as Outfit Wheel does.
       The latch below is shared so a press seen by both still counts once. */
    Object player=get_player(0);
    int slot=ptr(player,0x48)==actor ? input_slot(NULL,integer(player,0x70)) : -1;
    _Alignas(16) BYTE sample[0x1e0]={0};
    if (slot>=0 && read_buttons(NULL,slot,sample) && held(sample,&cfg.key))
        held_now=pressed=true;
    if (held_now) notice(PARRY_BUTTON);
    AcquireSRWLockExclusive(&guard_lock);
    bool lost=defending(&guard) && same_player(&guard,actor) && wall-guard.sampled>500;
    ULONGLONG gap=wall-guard.sampled;
    if (!same_player(&guard,actor) || !isfinite(now) || now<guard.last || wall-guard.sampled>500) {
        guard=(Guard){.actor=(uintptr_t)actor,.world=(uintptr_t)ptr(game,0x8982c40),
                      .pressed=-DBL_MAX,.tried=-DBL_MAX,.success=-DBL_MAX,
                      .block_at=-DBL_MAX,.broken_at=-DBL_MAX,
                      .held=held_now,.clip_tag=-1};
        memset(contacts,0,sizeof contacts);
        memcpy(&guard.player_id,actor+8,sizeof(Id));
    }
    bool edge=pressed && !guard.held && isfinite(now);
    double age=now-guard.pressed;
    bool hit=guard.deflected;
    bool early=now-guard.tried+1e-6<cfg.cooldown;
    bool attempt=edge && (!early || (hit && cfg.success_cooldown>0 &&
                                      now-guard.success+1e-6>=cfg.success_cooldown));
    guard.held=held_now;
    if (edge) guard.wanted=cfg.hold_guard;
    if (!held_now) guard.wanted=false;
    guard.sampled=wall;
    guard.last=now;
    bool missed=guard.armed && guard_expired(age) && !(guard.sustain && held_now);
    bool released=guard.sustain && !held_now, lowering=guard.braced;
    if (guard_expired(age)) guard.armed=false;
    /* Only an uninterrupted hold from the accepted press carries straight
       through. A cooldown press waits for the tap's own window to end. */
    if (released) {
        guard.sustain=false;
        if (guard.deflected || guard.braced || guard_expired(age)) {
            guard.braced=false;
            guard.release_age=age;
        }
    }
    if (now-guard.success>cfg.counter_time) guard.counter=false;
    /* Retain the identity past protection for diagnostics only. */
    double since=now-guard.success;
    if (since>cfg.follow+1e-6 && since>cfg.trace_after) guard.chain=0;
    if (now-guard.pressed>cfg.exit_time) guard.clip_tag=-1;
    bool armed=defending(&guard);
    bool entering=guard.sustain && !guard.braced && (hit || guard_expired(age));
    bool resume=!attempt && !armed && guard.wanted;
    /* A reward can meet a busy entity. Give it a second, then drop it. */
    if (since>1) guard.valor=false;
    bool reward=guard.valor;
    double won=guard.success;
    Id rival=guard.enemy_id;
    double last_floor=guard.last_floor;
    Guard prior;
    if (!attempt && armed) prior=guard;
    double impact=hit ? guard.success-guard.pressed : -DBL_MAX;
    double pose_end=fmax(impact+win_time(),guard.release_age)+cfg.pose_fade;
    double wing_end=fmax(impact+cfg.shield_impact,guard.release_age)+cfg.shield_collapse;
    bool posing=!guard.hidden && ((cfg.parry_pose && age<pose_end) ||
                                  (cfg.shield && age<wing_end));
    bool live=armed || guard.counter || guard.chain || guard.cues || guard.clip_tag>=0 || posing ||
              (now>=guard.block_at && now-guard.block_at<=cfg.follow+1e-6) ||
              (cfg.diagnostics && cfg.trace_after>0 && since>=0 && since<=cfg.trace_after) ||
              (cfg.diagnostics && age>=0 && age<=cfg.window+.4);
    atomic_store_explicit(&live_guard,live,memory_order_relaxed);
    ReleaseSRWLockExclusive(&guard_lock);
    if (reward) {
        ValorResult result=award_valor(actor,&rival);
        if (result!=VALOR_LATER) {
            AcquireSRWLockExclusive(&guard_lock);
            if (guard.success==won) guard.valor=false;
            ReleaseSRWLockExclusive(&guard_lock);
            notice(result==VALOR_ADDED ? PARRY_VALOR : PARRY_NO_VALOR);
        }
    }
    if (lost) trace_event(now,-1,NAN,"guard reset after %llu ms without input samples",(unsigned long long)gap);
    if (released) trace_parry(now,hit || lowering || guard_expired(age) ? "guard released" : "tap released",age,NAN);
    if (missed) trace_parry(now,"window expired without a deflection",age,NAN);
    if (edge && !attempt) trace_parry(now,"press during cooldown",age,NAN);
    if (!attempt && !armed && !posing && !resume) return;

    bool floor=false;
    BYTE zero=0;
    Object action=ptr(ptr(dodge,0x30),0x20);
    Object index=action ? action_index(input,action,&zero) : NULL;
    const char *blocked=!index || integer(index,0)<0 ? "controls inactive" :
                        !game_focused() ? "game unfocused" :
                        guard_state(actor,dodge,&floor);
    bool dropped=!blocked && !floor && (attempt || (armed && !recent_floor(last_floor,now)));
    if (blocked || dropped) {
        AcquireSRWLockExclusive(&guard_lock);
        if (same_player(&guard,actor) && guard.last==now) {
            if (defending(&guard)) end_guard(age);
            if (blocked) guard.hidden=true;
        }
        ReleaseSRWLockExclusive(&guard_lock);
        if (attempt) notice(PARRY_UNAVAILABLE);
        if (attempt || armed) trace_event(now,attempt ? -1 : age,NAN,"%s, %s",
            attempt ? "press rejected" : "guard cancelled",dropped ? "no floor contact" : blocked);
        return;
    }
    if (resume) {
        if (floor) resume_guard(dodge,actor,now);
        return;
    }
    if (!attempt) {
        if (!armed) return;
        cut_leaked_attack(&prior,actor,dodge,now);
        if ((cfg.cancel_on_attack || entering || prior.braced) && new_spear_action(&prior,spear(actor))) {
            cancel_for_spear(&prior,actor,now);
            return;
        }
        Object pool=entering ? player_shield(actor) : NULL;
        float available=pool ? number(pool,0x50) : 0;
        bool funded=available>0;
        bool raised=false, broken=false;
        AcquireSRWLockExclusive(&guard_lock);
        if (defending(&guard) && same_player(&guard,actor) && guard.last==now) {
            if (floor) guard.last_floor=now;
            else guard.step.active=false;
            if (entering && guard.sustain && !guard.braced) {
                if (funded) guard.braced=raised=true;
                else {
                    end_guard(age);
                    guard.wanted=false;
                    /* A timed win keeps its own display and lowers as usual. */
                    broken=pool && !hit;
                    if (broken) show_broken(now);
                }
            }
        }
        ReleaseSRWLockExclusive(&guard_lock);
        if (broken) rumble(RUMBLE_BREAK);
        if (raised) {
            notice(SHIELD_HELD);
            trace_event(now,age,NAN,"guard raised, available %.1f",available);
        }
        if (entering && !pool) {
            notice(SHIELD_UNAVAILABLE);
            trace_parry(now,"guard unavailable, no shield reserve",age,NAN);
        }
        if (entering && pool && !funded) trace_parry(now,"guard empty",age,NAN);
        if (!floor) notice(PARRY_GAP);
        return;
    }
    Object melee=spear(actor);
    Object entry=ptr(melee,0x250);
    int clip_tag=-1;
    double attack=melee ? timestamp(melee,0x1c0) : -DBL_MAX;
    /* A swing or charge no older than the combination is its own first
       button. Cut that one even when a parry may not interrupt swings. */
    bool combo=pad_press.press && pad_press.combo;
    bool own=combo && isfinite(attack) && now-attack<=cfg.combo_window+.05;
    if ((cfg.interrupt || own || (combo && !entry)) && cut_spear(melee,ptr(dodge,0x58),combo,&clip_tag))
        notice(PARRY_CANCEL);
    bool step=!early && cfg.step_distance>0 && (clip_tag>=0 || !entry ||
              !tag(ptr(dodge,0x58),integer(entry,8)));
    AcquireSRWLockExclusive(&guard_lock);
    bool opened=same_player(&guard,actor) && guard.last==now;
    if (opened) {
        guard.armed=true;
        guard.sustain=cfg.hold_guard && held_now;
        guard.braced=false;
        guard.plain=false;
        guard.combo=combo;
        guard.deflected=false;
        guard.point=(BlockPoint){0};
        guard.pressed=guard.tried=now;
        guard.broken_at=-DBL_MAX;
        guard.last_floor=now;
        guard.release_age=cfg.window;
        guard.hidden=false;
        guard.cues=cfg.feedback ? CUE_RAISE : 0;
        guard.clip_tag=clip_tag;
        guard.attack=attack;
        guard.step=(GuardStep){.active=step,.at=-DBL_MAX,
                              .planting=step && cfg.parry_pose && cfg.footwork>0};
        live_guard=1;
    }
    ReleaseSRWLockExclusive(&guard_lock);
    if (opened) {
        notice(PARRY_READY);
        trace_parry(now,early ? "window opened after success" : "window opened",-1,NAN);
    }
}

/* Resolve the attacking actor as the native melee block check does at
   f6b308. The component owner can be an attached weapon. */
static Object attack_source(Object strike)
{
    Object source=ptr(ptr(strike,0x18),0x18);
    Object ref=ptr(source,0x90);
    return ref ? ref-0x20 : ptr(ptr(source,0x70),0x28);
}

static uintptr_t attack_chain(Object strike)
{
    Object chain=ptr(ptr(strike,0x280),0x98);
    return (uintptr_t)(chain ? chain : ptr(strike,0x18));
}

/* Separate budget from press timing. A contact can submit several rows.
   Report the first observation per outcome and deflection, without
   claiming that a row passed to the game necessarily dealt damage. */
enum FollowRow { REPEAT_STOPPED, REPEAT_PASSED, NEW_CHAIN, OTHER_ENEMY, UNKNOWN_CHAIN,
                 OTHER_ROW, OTHER_SOURCE_ROW };
static void trace_followup(Object actor, Object enemy, uintptr_t chain, double now,
                           bool physical, bool stopped)
{
    if (!cfg.diagnostics || !cfg.trace_after || !enemy || enemy==actor ||
        atomic_load_explicit(&follow_lines,memory_order_relaxed)>FOLLOW_TRACE_LIMIT) return;
    AcquireSRWLockShared(&guard_lock);
    Guard g=guard;
    ReleaseSRWLockShared(&guard_lock);
    double dt=now-g.success;
    if (!same_player(&g,actor) || !g.enemy || !(dt>=0 && dt<=cfg.trace_after) ||
        GetTickCount64()-g.sampled>500) return;
    bool same=same_enemy(&g,enemy);
    enum FollowRow kind=!physical ? (same ? OTHER_ROW : OTHER_SOURCE_ROW) :
        stopped ? REPEAT_STOPPED : !same ? OTHER_ENEMY : !chain || !g.chain ? UNKNOWN_CHAIN :
        chain==g.chain ? REPEAT_PASSED : NEW_CHAIN;
    unsigned bit=1u<<kind;
    if (g.traced&bit) return;
    AcquireSRWLockExclusive(&guard_lock);
    bool report=guard.success==g.success && same_player(&guard,actor) && !(guard.traced&bit);
    if (report) guard.traced|=bit;
    ReleaseSRWLockExclusive(&guard_lock);
    if (!report || !trace_slot(&follow_lines,FOLLOW_TRACE_LIMIT,
            "Parry follow-up log limit reached. Further follow-ups omitted this launch.\r\n")) return;
    static const char *const labels[]={
        "same physical chain suppressed","same physical chain passed","new physical chain passed",
        "different attacker physical row passed","physical chain unavailable, passed",
        "same attacker other damage type passed","different attacker other damage type passed"
    };
    char line[176];
    snprintf(line,sizeof line,"%.3f  Parry follow-up, %.1f ms after deflection, %s.\r\n",
             now,dt*1000,labels[kind]);
    write_mod_status(line,TRUE);
}

typedef struct { float severity, available, cost; } GuardPrice;
typedef enum { BLOCK_UNAVAILABLE, BLOCK_REPEAT, BLOCK_PAID, BLOCK_BROKEN } BlockResult;

/* Caller owns the player's recursive entity lock, taken with TryEnter.
   Price this physical row with the same curve input as f6f6e2. The
   optional later damage graph can change its final severity. */
static BlockResult absorb(Object actor, Object enemy, Object row, Object contact, uintptr_t chain,
                          const Guard *g, const BlockPoint *point, double now, GuardPrice *price)
{
    Object pool=player_shield(actor);
    float power=pool ? strike_severity(row,number(contact,0x8c)) : NAN;
    float raw=power*cfg.guard_cost_percent/100;
    bool valid=isfinite(raw) && raw>=0;
    float cost=valid ? shield_cost(pool,raw,NULL,0) : NAN;
    valid=valid && isfinite(cost) && cost>=0;
    float available=pool ? number(pool,0x50) : 0;
    *price=(GuardPrice){power,available,cost};
    bool funded=valid && available>cost;

    AcquireSRWLockExclusive(&guard_lock);
    bool current=same_player(&guard,actor) && guard.pressed==g->pressed;
    bool repeat=current && repeated_block(enemy,chain,now);
    bool take=current && !repeat && guard.sustain && guard.held && guard.last<=now;
    bool broken=!funded && valid && available>0, spent=!funded && valid;
    if (take) {
        /* Two chains can land on the same tick. Price both normally,
           but keep the timed contact's direction and cue unless broken. */
        bool simultaneous=guard.deflected && guard.success==now;
        if (funded) {
            remember_contact(enemy,chain,now);
            guard.armed=false;
            guard.braced=true;
            guard.step.active=false;
            guard.block_at=now;
            if (!simultaneous) guard.point=*point;
        } else {
            end_guard(now-g->pressed);
            /* Stay down until the button is released and pressed again. */
            guard.wanted=false;
            if (spent) {
                guard.point=*point;
                show_broken(now);
            }
        }
        if (funded && !simultaneous) {
            if (cfg.feedback) guard.cues|=CUE_BLOCK;
            if (cfg.impact_sound) guard.cues|=CUE_BLOCK_SOUND;
        }
    }
    ReleaseSRWLockExclusive(&guard_lock);
    if (!take) return repeat ? BLOCK_REPEAT : BLOCK_UNAVAILABLE;
    /* The native debit handles depletion, recharge and any synchronous
       messages. It applies the modifiers internally to the raw cost. */
    if (valid && raw>0 && available>0) spend_shield(pool,raw,NULL,0);
    return funded ? BLOCK_PAID : broken ? BLOCK_BROKEN : BLOCK_UNAVAILABLE;
}

static bool deflect(Object actor, Object enemy, Object strike, Object contact,
                    Object row, Object type, bool machine, double now, bool *broken)
{
    uintptr_t chain=attack_chain(strike);
    AcquireSRWLockShared(&guard_lock);
    Guard g=guard;
    bool repeat=g.actor==(uintptr_t)actor && repeated_block(enemy,chain,now);
    ReleaseSRWLockShared(&guard_lock);
    if (!same_player(&g,actor) || !isfinite(now) || now<g.last) return false;
    ULONGLONG gap=GetTickCount64()-g.sampled;
    if (now-g.last>.25 || gap>500) {
        if (defending(&g)) trace_event(now,now-g.pressed,NAN,
            "contact with stale input, game gap %.0f ms, wall gap %llu ms",
            (now-g.last)*1000,(unsigned long long)gap);
        return false;
    }
    if (repeat) {
        if (g.chain==chain && same_enemy(&g,enemy))
            trace_followup(actor,enemy,chain,now,true,true);
        return true;
    }
    double age=now-g.pressed;
    bool late=guard_expired(age);
    bool ordinary=(late || g.deflected || g.braced) && g.sustain && g.held;
    if ((!ordinary && (!g.armed || late)) || age<0 || !game_focused()) {
        if (age>=0 && age<=cfg.window+.4 && !g.deflected)
            trace_parry(now,late ? "contact after expiry" : "contact while inactive",age,NAN);
        return false;
    }
    /* The default guard has no facing prerequisite. The two poses
       supply visual direction and diagnostics even for a rear hit.
       A restricted arc still requires a reliable bearing. */
    Pose a,b;
    bool body=read_pose(actor,&a);
    bool positioned=body && read_pose(enemy,&b);
    double direction=positioned ? enemy_direction(&a,&b) : NAN;
    if (cfg.arc<360 && !positioned) {
        trace_parry(now,"position unavailable",age,NAN);
        return false;
    }
    if (cfg.arc<360 && !isfinite(direction)) {
        trace_parry(now,"direction unavailable",age,NAN);
        return false;
    }
    if (cfg.arc<360 && direction+1e-7<cfg.facing) {
        notice(PARRY_ANGLE);
        trace_parry(now,"outside arc",age,direction);
        return false;
    }
    /* Some machines use the generic Melee row. Only an actual humanoid
       can bypass the EnemySize test. Never hold two entity locks at once. */
    if (!ordinary && !machine) {
        CRITICAL_SECTION *lock=(void *)(enemy+0x298);
        if (!TryEnterCriticalSection(lock)) {
            trace_parry(now,"attacker busy",age,direction);
            return false;
        }
        Object human=find(enemy,0x21dd440);
        machine=ptr(human,0x48)!=enemy;
        LeaveCriticalSection(lock);
    }
    CRITICAL_SECTION *access=(void *)(actor+0x298);
    if (!TryEnterCriticalSection(access)) {
        trace_parry(now,"player busy",age,direction);
        return false;
    }
    bool floor=false;
    const char *blocked=actor==player_actor() ? guard_state(actor,find(actor,0x219c770),&floor) :
                                               "different player";
    bool swung=(cfg.cancel_on_attack || ordinary) && !blocked && new_spear_action(&g,spear(actor));
    bool expired=!blocked && !floor && !recent_floor(g.last_floor,now);
    if (expired) blocked="no floor contact";
    bool eligible=!blocked && !swung;
    BlockPoint point=body ? block_point(&a,positioned ? &b : &a,contact) : (BlockPoint){0};
    if (eligible && ordinary) {
        GuardPrice price;
        BlockResult result=absorb(actor,enemy,row,contact,chain,&g,&point,now,&price);
        LeaveCriticalSection(access);
        if (result==BLOCK_REPEAT) return true;
        bool stopped=result==BLOCK_PAID;
        *broken=result==BLOCK_BROKEN;
        if (stopped || *broken) rumble(*broken ? RUMBLE_BREAK : RUMBLE_BLOCK);
        if (stopped || *broken)
            trace_event(now,age,direction,"%s, severity %.1f, cost %.1f, available %.1f",
                        stopped ? "held block" : "guard broken",price.severity,price.cost,price.available);
        else trace_parry(now,"held guard unavailable",age,direction);
        return stopped;
    }
    Object fact=eligible && machine && (cfg.heavy_recoil>0 ||
                (cfg.severity>0 && (cfg.repel_light || cfg.repel_medium)))
                  ? size_fact(actor) : NULL;
    LeaveCriticalSection(access);
    if (swung) {
        cancel_for_spear(&g,actor,now);
        return false;
    }
    if (!eligible) {
        /* A contact may observe expiry before the next input tick.
           Landing after that hit cannot reopen the same guard. */
        AcquireSRWLockExclusive(&guard_lock);
        if (defending(&guard) && guard.pressed==g.pressed && guard.last_floor==g.last_floor &&
            guard.last<=now && same_player(&guard,actor)) {
            end_guard(age);
            if (!expired) guard.hidden=true;
        }
        ReleaseSRWLockExclusive(&guard_lock);
        trace_event(now,age,direction,"contact rejected, %s",blocked);
        return false;
    }
    bool stagger=fact ? stagger_size(fact,enemy,&point.heavy) : !machine && cfg.repel_humans;

    AcquireSRWLockExclusive(&guard_lock);
    bool current=same_player(&guard,actor);
    bool duplicate=current && repeated_block(enemy,chain,now);
    bool won=current && !duplicate && guard.armed && guard.pressed==g.pressed;
    if (won) {
        remember_contact(enemy,chain,now);
        guard.armed=false;
        guard.deflected=true;
        guard.release_age=age;
        guard.point=point;
        guard.success=now;
        guard.enemy=(uintptr_t)enemy;
        memcpy(&guard.enemy_id,enemy+8,sizeof(Id));
        guard.chain=chain;
        guard.traced=0;
        guard.step.active=false;
        guard.shove=(GuardStep){.active=cfg.shove>0,.at=-DBL_MAX,.floor=now};
        guard.valor=cfg.valor>0;
        guard.counter=cfg.counter>1 && cfg.counter_time>0;
        /* If impact beat the first render tick, show the stronger cue
           immediately. Any sparks already running finish normally. */
        if (cfg.burst) guard.cues=CUE_FLASH;
        if (cfg.impact_sound) guard.cues|=CUE_SOUND;
        if (cfg.hit_stop>0) guard.cues|=CUE_FREEZE;
        if (cfg.kick>0) guard.cues|=CUE_KICK;
    }
    ReleaseSRWLockExclusive(&guard_lock);
    if (!won) {
        if (duplicate) trace_followup(actor,enemy,chain,now,true,true);
        return duplicate;
    }
    rumble(RUMBLE_PARRY);
    request_breather(actor);
    pause_attacker(enemy);
    trace_event(now,age,direction,"%s deflected, %s, %s, side %+.2f, lift %+.2f",
                machine ? "machine" : "human",point.measured ? "contact" :
                isfinite(direction) ? "bearing" : "centre",
                point.heavy ? "heavy" : "normal",point.side,point.lift);
    notice(machine ? PARRY_MACHINE : PARRY_HUMAN);
    if (stagger && cfg.severity>0) {
        Object base=resource(type,0x18a7420,&machine_type) ? ptr(type,0x20) : type;
        float severity=cfg.severity;
        int part=recoil_part(enemy,base,&severity);
        notice(part<0 ? PARRY_NO_PART : PARRY_PART);
        if (part<0) part=response.part(enemy);
        trace_event(now,age,direction,"stagger sent to part %d, severity %.0f",part,severity);
        notice(retaliate(actor,enemy,base,contact,part,severity) ? PARRY_STAGGER : PARRY_NO_EVENT);
    } else notice(PARRY_SPARED);
    return true;
}

static bool strike_setting(Object row, const Amount *list, size_t count)
{
    for (size_t i=0; i<count; ++i)
        if (list[i].kind!=CAP && !memcmp(row+8,&list[i].id,sizeof(Id))) return true;
    return false;
}

static bool spend_counter(Object actor, Object enemy, Object row, double now)
{
    if (ptr(row,0x58) || !(number(row,0x50)>0 && number(row,0x50)<10000) ||
        !(strike_setting(row,shared_light,ARRAYSIZE(shared_light)) ||
          strike_setting(row,spear_hits,ARRAYSIZE(spear_hits)) ||
          strike_setting(row,combo_hits,ARRAYSIZE(combo_hits)))) return false;
    AcquireSRWLockExclusive(&guard_lock);
    bool spend=guard.counter && same_player(&guard,actor) && same_enemy(&guard,enemy) &&
               !(integer(actor,0x98)&0xa0000100) && !(integer(enemy,0x98)&0xa0000100) &&
               now>=guard.success && now-guard.success<=cfg.counter_time;
    if (spend) guard.counter=false;
    ReleaseSRWLockExclusive(&guard_lock);
    return spend;
}

static void on_melee_row(Object strike, Object contact, Object row, Object hit_data,
                         Object flags, Object resolved, Object part)
{
    _Alignas(16) BYTE copy[0x70];
    if (atomic_load_explicit(&live_guard,memory_order_relaxed) && contact && !contact[0x20] &&
        ptr(contact,0) && flags && !(integer(flags,0)&6) &&
        ptr(row,0)==game+0x18a8098 && ptr(ptr(strike,0x280),0)==game+0x1929248) {
        Object target=ptr(contact,0)-0x20;
        Object type=ptr(row,0x20);
        bool machine=resource(type,0x18a7420,&machine_type);
        bool physical=machine || resource(type,0x18a7420,&physical_type);
        if (physical && !(integer(flags,0)&64)) {
            Object enemy=attack_source(strike);
            bool broken=false;
            if (enemy && enemy!=target && deflect(target,enemy,strike,contact,row,type,machine,
                                                game_seconds(),&broken)) return;
            /* Only a simple numeric base can safely be scaled at this
               point. Leave graph, curve and special amounts to the game. */
            if (broken && !ptr(row,0x58) && !ptr(strike,0x270) &&
                number(row,0x50)>0 && number(row,0x50)<10000) {
                float damage=number(row,0x50)*.6f;
                memcpy(copy,row,sizeof copy);
                memcpy(copy+0x50,&damage,4);
                row=copy;
            }
        } else if (resource(type,0x18a7420,&health_light) || resource(type,0x18a7420,&health_heavy)) {
            Object actor=attack_source(strike);
            if (actor && actor!=target && ptr(ptr(strike,0x280),0x68)==actor+0x20 &&
                actor==player_actor() && spend_counter(actor,target,row,game_seconds())) {
                /* f6f680 reads the setting synchronously. The event only
                   retains the damage type. Never change the shared row. */
                float bonus=number(row,0x50)*cfg.counter;
                memcpy(copy,row,sizeof copy);
                memcpy(copy+0x50,&bonus,4);
                row=copy;
                notice(PARRY_COUNTER);
            }
        }
        if (cfg.diagnostics && cfg.trace_after && target==player_actor())
            trace_followup(target,attack_source(strike),attack_chain(strike),game_seconds(),physical,false);
    }
    submit_row(strike,contact,row,hit_data,flags,resolved,part);
}
