#pragma once
#include <stdint.h>

typedef BYTE *Object;
static Object game;
typedef struct { int count, capacity; Object *items; } Group;
typedef struct { uint64_t bytes[2]; } Id;
#define ID(a,b) {{__builtin_bswap64(0x##a##ULL),__builtin_bswap64(0x##b##ULL)}}
static const Id dodge_id = ID(6d4cdd19d69f45ab,97b04dccceb9b0f9);
static const Id reserve_id = ID(c6a74f6a36f54b28,8be4634de6e9bf0f);
static const Id regen_id = ID(5ce86754ad834aa3,a4a4e53d7be5c623);
static const Id weapon_id = ID(163a8ff380c749dc,b6becbad43fe7115);
static const Id light_id = ID(ba9beb51626f4f6d,8371804968c8a5f2);
static const Id down_id = ID(acec002d14b44470,9bbed7f7d2e4ef9b);
static const Id stagger_id = ID(c6bdb9930e50411b,934a43508752041d);

static inline Object ptr(const BYTE *p, size_t offset)
{
    Object result = NULL;
    if (p) memcpy(&result, p + offset, sizeof result);
    return result;
}
static inline int integer(const BYTE *p, size_t offset)
{
    int value;
    memcpy(&value,p+offset,sizeof value);
    return value;
}
static inline float number(const BYTE *p, size_t offset)
{
    float value;
    memcpy(&value,p+offset,sizeof value);
    return value;
}
static bool resource(Object p, size_t table, const Id *id)
{
    return ptr(p,0) == game + table && !memcmp(p+8,id,sizeof *id);
}

enum Notice {
    RESERVE, HANDLING, PAUSE, REDIRECT, EXTEND, STAGGER, STAND, CANCEL, CHARGE,
    BAD_RESERVE, BAD_HANDLING, REACTION, CONTACT, DAMAGE_END, WALK,
    DOWN, LONG_DOWN, GATE, EARLY_SWING, BASE_LIGHT, BASE_COMBO, BASE_SPEAR,
    BAD_DAMAGE, TIMED_DOWN, UNTYPED_DOWN, ON_FLOOR, RELEASED_DOWN, PULSE,
    DOWN_PRESS, GROUND_WINDOW, FASTER_SWING, ROLL_ENTER, ROLL_OPEN, ROLL_SKIP,
    PARRY_READY, PARRY_CANCEL, PARRY_UNAVAILABLE, PARRY_ANGLE, PARRY_HUMAN, PARRY_MACHINE,
    PARRY_COUNTER, PARRY_STAGGER, PARRY_SPARED, PARRY_NO_EVENT, PARRY_GLOW, PARRY_SPARK,
    PARRY_NO_FX, PARRY_EXIT, INPUT_SAMPLE, PARRY_BUTTON, GROUND_EXIT, GROUND_SKIP,
    ROLL_ARM, ROLL_TAIL, ROLL_SAVE, AIR_TAP, AIR_NEUTRAL, AIR_BURST, AIR_LANDED,
    GUARD_POSE, BLOCK_POSE, POSE_RIG, POSE_SAMPLE, GROUND_WAIT,
    BOUNCE, GETUP_READY, GETUP_OPEN, GETUP_SKIP, PARRY_SOUND, PARRY_NO_SOUND,
    PARRY_NO_SPARK, PARRY_NO_IMPACT_ASSET, PARRY_NO_SOUND_ASSET,
    SLAM_READY, SLAM_CANCEL, SHIELD_UP, SHIELD_ARM, SHIELD_MISSING,
    PARRY_STEP, PARRY_SHOVE, PARRY_REACTION, PARRY_DRIVE, SHIELD_PULSE, FACE_FLASH, PARRY_FEET, PARRY_GAP,
    PARRY_BREATHER, PARRY_NO_BREATHER, SHIELD_HELD, SHIELD_UNAVAILABLE,
    BLAST_HOLD_POSE, BLAST_LOOP_POSE, IDLE_POSE, ORB_POSE, CLASSIC_FALLBACK, BLOCK_FALLBACK,
    PARRY_THROWN, PARRY_FREEZE, PARRY_NO_FREEZE, PARRY_KICK, PARRY_NO_KICK, PARRY_VALOR, PARRY_NO_VALOR,
    PARRY_PART, PARRY_NO_PART,
    GUARD_HIT_FX, GUARD_BROKEN_FX, GUARD_HIT_AUDIO, GUARD_BROKEN_AUDIO, GUARD_CUE_FALLBACK,
    PAD_BACK, PAD_COMBO, PAD_LEAK, PAD_RUMBLE, NOTICES
};
static void notice(enum Notice which);
static void remember_effects(Object *items);
static void remember_shield(Object *items);
static void remember_impact(Object *items);
static void remember_guard_hits(Object *items);
static void remember_kick(Object *items);
static bool parry_feedback(void)
{
    return cfg.parry && (cfg.shield || cfg.feedback || cfg.burst || cfg.impact_sound ||
                         cfg.hit_stop>0 || cfg.kick>0);
}
#include "Damage.h"

/* Group 10723 also owns weapon stamina, oxygen and shields. Require the
   linked type-3 triplet before touching any member. */
static void prepare(const Group *group)
{
    if (!group || !group->items || group->count > group->capacity) return;
    Object *items = group->items;
    if (cfg.damage) prepare_damage(group);
    if (group->count==25 && cfg.parry && cfg.shield) remember_shield(items);
    if (group->count==138 && cfg.hold_guard && (cfg.feedback || cfg.impact_sound))
        remember_guard_hits(items);
    if (group->count==23437 && cfg.parry && cfg.feedback &&
        resource(items[131],0x1921898,&dodge_id)) remember_effects(items);
    if (group->count==23437 && cfg.parry && cfg.kick>0 &&
        resource(items[131],0x1921898,&dodge_id)) remember_kick(items);
    if (group->count==1428 && cfg.parry && (cfg.burst || cfg.impact_sound) &&
        resource(items[0],0x19296b0,&weapon_id)) remember_impact(items);
    if (group->count == 23437 && (cfg.reserve || cfg.unlimited)) {
        Object dodge = items[131], pool = items[176], anim = items[9951];
        if (!resource(dodge,0x1921898,&dodge_id)) return;
        if (!resource(pool,0x1957300,&reserve_id) || !resource(anim,0x19577b0,&regen_id) ||
            integer(pool,0x20) != 3 || integer(pool,0x24) != 100 || integer(pool,0x28) != 100 ||
            integer(pool,0x40) != 1 || integer(pool,0x44) < 1 || ptr(ptr(pool,0x48),0) != anim ||
            !ptr(dodge,0x50) || ptr(dodge,0x50) != ptr(anim,0x38) ||
            number(dodge,0x48) != 50 || number(dodge,0x4c) != .5f || number(anim,0x30) != .75f) {
            notice(BAD_RESERVE);
            return;
        }
        if (cfg.reserve) {
            memcpy(pool+0x24,&cfg.capacity,4);
            memcpy(pool+0x28,&cfg.capacity,4);
            memcpy(dodge+0x4c,&cfg.exhaustion,4);
            memcpy(anim+0x30,&cfg.recharge,4);
        }
        if (cfg.unlimited) memset(dodge+0x48,0,4);
        notice(RESERVE);
    }
    if (group->count == 1428 && cfg.handling) {
        Object spear = items[0], light = items[1096];
        if (!resource(spear,0x19296b0,&weapon_id)) return;
        if (!resource(light,0x19287a0,&light_id) || ptr(spear,0x20) != light ||
            number(light,0x90) != 5.5f || number(light,0xe0) != 180) {
            notice(BAD_HANDLING);
            return;
        }
        memcpy(light+0x90,&cfg.range,4);
        memcpy(light+0xe0,&cfg.turn,4);
        notice(HANDLING);
    }
}

static void (*load_group)(void *, Object);
static void on_load(void *manager, Object task)
{
    Object data = ptr(task,8);
    if (data) prepare((const Group *)(data+0x28));
    load_group(manager,task);
}
