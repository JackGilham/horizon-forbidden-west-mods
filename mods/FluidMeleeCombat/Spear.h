#pragma once
#include <float.h>

typedef void (*Handler)(Object, Object);
typedef void (*Score)(Object, Object, Object, Object, Object, BYTE, Object);
static Handler hit_effect, model_factor, melee_event;
static Score score;
typedef struct { const char *move; double attack; } Contact;
static _Thread_local Contact light_contact;
static Object (*get_player)(int);
static Object (*component)(Object, Object);

static Object player_actor(void)
{
    return ptr(get_player(0),0x48);
}

static Object find(Object actor, size_t type)
{
    return actor ? component(actor+0xa0,game+type) : NULL;
}

static bool player_spear(Object melee, Object actor)
{
    return actor && resource(ptr(melee,0x30),0x19296b0,&weapon_id) &&
           ptr(melee,0x358) == actor+0x20;
}

/* The native scorer only reads the request. Its previous-entity ref at
   +20 contributes both the entity and part bonuses. Remove those bonuses
   for this candidate only, never the eligibility penalty or shared weights. */
static void on_score(Object melee, Object candidate, Object query, Object prior,
                     Object best, BYTE ineligible, Object frustum)
{
    _Alignas(16) BYTE directed[0xb8];
    if (query && candidate && !ineligible && integer(query,8) == 0 && query[0x14] == 1 &&
        query[0x98] != 2 && ptr(query,0x20) == candidate+0x20 &&
        resource(ptr(melee,0x78),0x19287a0,&light_id) && player_spear(melee,player_actor()) &&
        ptr(melee,0x30)[0x7c] == 0) {
        memcpy(directed,query,sizeof directed);
        memset(directed+0x20,0,sizeof(Object));
        query = directed;
        notice(REDIRECT);
    }
    score(melee,candidate,query,prior,best,ineligible,frustum);
}

enum Move { NONE, LIGHT, HEAVY, POWER, FINISHER, CHARGING };
typedef struct {
    uintptr_t actor;
    int move;
    double attack, opened, closed, contact, frozen_until;
    bool hit, committed;
} Swing;
static Swing swing;
static SRWLOCK swing_lock = SRWLOCK_INIT;

typedef struct { const char *name, *last; enum Move kind; } Strike;
static const Strike strikes[] = {
    {"CC_light_1","Damage",LIGHT}, {"CC_light_2","Damage",LIGHT}, {"CC_light_3","Damage",LIGHT},
    {"CC_Extended_Range_1","Damage",LIGHT}, {"CC_Extended_Range_2","Damage",LIGHT},
    {"CC_fromMove","Damage",LIGHT}, {"CC_fromRoll","Damage",LIGHT}, {"CC_fromSlide","Damage",LIGHT},
    {"CC_From_Move_Heavy","Damage",HEAVY}, {"CC_fromRoll_Heavy","Damage",HEAVY},
    {"CC_fromSlide_Heavy","Damage",HEAVY}, {"CC_mediumStagger","Damage",HEAVY},
    {"CC_Heavy_Guardbreak","Damage",HEAVY}, {"CC_chargedAttack","Damage",POWER},
    {"CC_MultiHit_Finisher","Damage",FINISHER}, {"CC_Heavy_Knockaround","SecondaryDamage",FINISHER},
    {"CC_Spin_1","Damage",LIGHT}, {"CC_Spin_2","SecondaryDamage",FINISHER},
    {"CC_MultiHit_1","Damage",LIGHT}, {"CC_MultiHit_2","SecondaryDamage",LIGHT},
    {"CC_MultiHit_4","SecondaryDamage",LIGHT}, {"CC_Knockaround_With_Throw","Damage",FINISHER},
    {"CC_upperCut","Damage",FINISHER}, {"Close_Combat_Dash","Damage",LIGHT},
    {"CC_chargeFailed","Damage",HEAVY}, {"CC_chargeFailed_CCW","Damage",HEAVY}
};

static double timestamp(Object p, size_t offset)
{
    double result;
    memcpy(&result,p+offset,sizeof result);
    return result;
}

static int move_index(Object melee)
{
    Object animation = ptr(ptr(melee,0x250),0);
    if (ptr(animation,0) != game+0x1928c08) return -1;
    const char *name = (const char *)ptr(animation,0x20);
    if (name)
        for (size_t i=0; i<ARRAYSIZE(strikes); ++i)
            if (!strcmp(name,strikes[i].name)) return (int)i;
    return -1;
}

/* The landing is a separate clip from both the launch and the airborne
   heavy. Keep it out of the grounded playback and parry allowlists. */
enum { SLAM_MOVE=-2 };
static const Id slam_id=ID(401fdcf4eed448c6,92be217a6407b47e);
static bool slam_clip(Object melee)
{
    Object clip=ptr(ptr(melee,0x250),0);
    int type=integer(melee,0x1c8);
    return cfg.slam && (type==1 || type==4) && resource(clip,0x1928c08,&slam_id) &&
           ptr(clip,0x20) && !strcmp((const char *)ptr(clip,0x20),"CC_hitLand");
}

static void on_event(Object melee, Object event)
{
    const char *label = (const char *)ptr(event,0x18);
    if (label && (!strcmp(label,"Damage") || !strcmp(label,"SecondaryDamage") ||
                  !strcmp(label,"MeleeMoveStart")) && resource(ptr(melee,0x30),0x19296b0,&weapon_id)) {
        Object actor = player_actor();
        int index = move_index(melee);
        double attack = timestamp(melee,0x1c0);
        if (index<0 && slam_clip(melee)) index=SLAM_MOVE;
        if ((index >= 0 || index==SLAM_MOVE) && player_spear(melee,actor)) {
            double now = game_seconds();
            bool start = event[0x20] != 0;
            bool opening = !strcmp(label,"Damage") && start;
            bool closing = !strcmp(label,index==SLAM_MOVE ? "Damage" : strikes[index].last) && !start;
            AcquireSRWLockExclusive(&swing_lock);
            bool same_action = swing.actor == (uintptr_t)actor && swing.attack == attack;
            bool same = same_action && swing.move == index;
            bool damage = strcmp(label,"MeleeMoveStart") != 0;
            /* Even an unmatched damage close rules out a wind-up. Never
               reopen it in the gap between two parts of a combo. */
            if (opening || (!same && (start || damage))) {
                swing = (Swing){.actor=(uintptr_t)actor,.move=index,.attack=attack,
                                .opened=opening ? now : -1,.closed=-1,
                                .committed=damage || (same_action && swing.committed)};
            } else if (damage) {
                swing.committed = true;
            }
            if (closing && (index==SLAM_MOVE ||
                (swing.opened >= 0 && now >= swing.opened && now-swing.opened < 2))) {
                swing.closed = now;
            }
            ReleaseSRWLockExclusive(&swing_lock);
            if (closing) notice(DAMAGE_END);
        }
    }
    melee_event(melee,event);
}

static Swing current_swing(void)
{
    AcquireSRWLockShared(&swing_lock);
    Swing active = swing;
    ReleaseSRWLockShared(&swing_lock);
    return active;
}

/* 17220:35 is also used by Knockaround and failed charges. Identify the
   attacking shape before the stock selector evaluates the target. */
static const char *light_shape(Object shape)
{
    static const struct { Id id; const char *move; } shapes[] = {
        {ID(a289b87ab4a942c4,ba584772ca418a18),"CC_light_1"},
        {ID(3758735f4f784f9b,a4e2c961e648282c),"CC_light_2"},
        {ID(e19b3a9ea896467a,a1a97623d5cf64e2),"CC_light_3"},
        {ID(92510403cc7f4b29,bb96439a665d9518),"CC_fromMove"},
        {ID(29f948628e8346a1,9208af56eab91001),"CC_fromRoll"},
        {ID(f3c68b3b44394eba,a0ba7b688e8c6c05),"CC_fromSlide"},
        {ID(505cbfba885a483d,9581dbf062bbdb4f),"CC_Spin_1"},
        {ID(7af436721a674d04,976fa47a320694d7),"CC_MultiHit_1"},
        {ID(329cd0ffed2c4ec5,ae758f1fc104135d),"CC_MultiHit_4"},
        {ID(ccc099d8bc284a3a,b7597694ac3359cb),"CC_MultiHit_4"},
        {ID(afd58f07669443a4,9e6cd352e5b809bc),"CC_MultiHit_2"},
        {ID(9446e856b8a34c64,826f76a5631c79a1),"CC_MultiHit_2"},
        {ID(b91cd997336a4253,810ca002f535b0ed),"Close_Combat_Dash"},
    };
    if (ptr(shape,0) != game+0x19288c0) return NULL;
    for (size_t i=0; i<ARRAYSIZE(shapes); ++i)
        if (!memcmp(shape+8,&shapes[i].id,16)) return shapes[i].move;
    return NULL;
}

static void on_impact(Object strike, Object target)
{
    Contact saved = light_contact;
    Object owner = ptr(ptr(strike,0x278),0x80);
    const char *move = light_shape(ptr(strike,0x288));
    light_contact = (Contact){.attack=-DBL_MAX};
    if (owner && target && move && owner == player_actor()) {
        light_contact.move = move;
        double now = game_seconds();
        AcquireSRWLockExclusive(&swing_lock);
        if (swing.actor == (uintptr_t)owner && swing.opened >= 0 && now >= swing.opened &&
            now-swing.opened < 2 && swing.move >= 0 && swing.move < (int)ARRAYSIZE(strikes) &&
            !strcmp(move,strikes[swing.move].name)) {
            swing.hit = true;
            swing.contact = now;
            light_contact.attack = swing.attack;
        }
        ReleaseSRWLockExclusive(&swing_lock);
        notice(CONTACT);
    }
    hit_effect(strike,target);
    light_contact = saved;
}

/* MsgSetFactorModelUpdate is delivered synchronously by the impact callback.
   Preserve the stock selector's zero-pause, target and human branches. */
static void on_factor(Object model, Object msg)
{
    BYTE copy[0x18];
    if (light_contact.move && msg && number(msg,0x10) == 0) {
        float seconds = number(msg,0x14);
        if (cfg.impact && seconds == .2f) {
            memcpy(copy,msg,sizeof copy);
            seconds = cfg.pause;
            memcpy(copy+0x14,&seconds,4);
            msg = copy;
            notice(PAUSE);
        }
        if (cfg.cancels && seconds > 0 && seconds <= 1) {
            double until = game_seconds()+seconds;
            AcquireSRWLockExclusive(&swing_lock);
            if (swing.attack == light_contact.attack && until > swing.frozen_until) swing.frozen_until = until;
            ReleaseSRWLockExclusive(&swing_lock);
        }
    }
    model_factor(model,msg);
}
