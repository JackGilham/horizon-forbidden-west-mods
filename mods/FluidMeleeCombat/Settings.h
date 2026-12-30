#pragma once
#include "../FloatSetting.h"
#include "../WheelBinding.h"
#include "PadBinding.h"
#include <stdbool.h>

typedef enum { MOTION_BLAST, MOTION_IDLE, MOTION_ORB, MOTION_CLASSIC } ShieldMotion;
static const wchar_t *const motion_names[]={L"Blast",L"Idle",L"Orb",L"Classic"};

static ShieldMotion shield_motion(const wchar_t *name)
{
    for (unsigned i=0;i<ARRAYSIZE(motion_names);++i)
        if (!lstrcmpiW(name,motion_names[i])) return (ShieldMotion)i;
    return MOTION_BLAST;
}

typedef struct {
    bool reserve, unlimited, extended, recovery, cancels, impact, handling, redirect;
    bool diagnostics, damage, shorter, windup, active_hits, ground_dodge;
    bool direct_roll, air_dodge, ground_exit, early_getup;
    float floor_minimum;
    float protection, air_distance, air_time, air_deadzone;
    int capacity;
    float recharge, exhaustion, hold, travel, ramp, ground_delay, pulse, pause, turn, range;
    float fresh, stand, long_stand, stagger, heavy_stagger, knockback;
    float multiplier, down_limit, prolonged, startup, miss, heavy, power;
    float playback, catchup, catchup_speed, ease, taper;
    bool parry, interrupt, feedback, burst, impact_sound, repel_humans, repel_light, repel_medium;
    bool parry_pose, shield, slam;
    ShieldMotion motion;
    float shield_width, shield_impact, shield_collapse, burst_time, slam_delay;
    float pose_rise, pose_fade, pose_impact, pose_blend, pose_weight;
    float step_distance, step_time, arm_drive, torso_drive, footwork, floor_grace;
    float reaction, reaction_time, shove, shove_time, hit_stop, kick, valor;
    char valor_text[64];
    float pulse_scale, recoil, pulse_rise, pulse_fall, flash_offset;
    Binding key;
    PadBinding pad;
    float combo_window, rumble;
    float arc, window, cooldown, success_cooldown, follow, counter_time, counter, severity;
    float trace_after, guard_cost_percent;
    bool cancel_on_attack, breather, hold_guard;
    float hit_pause, direction, tilt, flash_spread, heavy_recoil;
    float spark_time, spark_height, spark_offset, spark_left, cue_retry, exit_time;
    double facing;
} Settings;

static Settings cfg;
static const wchar_t filename[] = L"FluidMeleeCombat.ini";

static bool option(const wchar_t *section, const wchar_t *key, bool fallback)
{
    wchar_t value[32];
    if (read_setting_text(filename, section, key, value, ARRAYSIZE(value))) {
        if (!lstrcmpiW(value, L"On")) return true;
        if (!lstrcmpiW(value, L"Off")) return false;
    }
    return fallback;
}

static float tune(const wchar_t *section, const wchar_t *key, float standard, float low, float high)
{
    float value = read_finite_setting(filename, section, key, standard);
    return value >= low && value <= high ? value : standard;
}

/* The HUD line that goes with the points, in the game's own UTF-8. */
static void valor_label_setting(char *out, int capacity)
{
    wchar_t text[32];
    if (!read_setting_text(filename,L"Parry",L"ValorText",text,ARRAYSIZE(text)) ||
        WideCharToMultiByte(CP_UTF8,0,text,-1,out,capacity,NULL,NULL)<=1) memcpy(out,"Parry",6);
}

static bool configure(Settings *c, const wchar_t *name)
{
    *c = (Settings){.playback=1};
    bool fluid = !lstrcmpiW(name,L"Fluid"), freedom = !lstrcmpiW(name,L"HZDFreedom");
    bool responsive = !lstrcmpiW(name,L"Responsive"), dodge = !lstrcmpiW(name,L"Dodge");
    bool recovery = !lstrcmpiW(name,L"Recovery");
    if (!lstrcmpiW(name,L"Vanilla")) return true;
    if (!fluid && !freedom && !responsive && !dodge && !recovery) return false;
    bool full = fluid || freedom;
    c->diagnostics = option(L"Combat", L"Diagnostics", true);
    c->reserve = option(L"Features", L"DodgeReserve", full || responsive || dodge);
    c->unlimited = option(L"Features", L"UnlimitedDodges", freedom);
    c->recovery = option(L"Features", L"ActiveRecovery", full || responsive || recovery);
    c->extended = option(L"Features", L"ExtendedRoll", full);
    c->air_dodge = option(L"Features", L"AirDodge", full);
    c->impact = option(L"Features", L"LightImpact", full);
    c->handling = option(L"Features", L"LightHandling", full);
    c->redirect = option(L"Features", L"DirectionalSwitch", full);
    c->cancels = option(L"Features", L"AttackCancels", full);
    c->windup = c->cancels && option(L"Features", L"WindupCancels", true);
    c->active_hits = c->cancels && option(L"Features", L"ActiveHitCancels", true);
    c->slam = c->cancels && option(L"Features", L"SlamRecovery", true);
    c->slam_delay = tune(L"Dodge", L"SlamDelayMs", 0, 0, 700)/1000;
    c->direct_roll = c->cancels && option(L"Features", L"DirectRollCancel", true);
    c->playback = option(L"Features", L"AttackSpeed", full)
        ? 1 + tune(L"Attack", L"SpeedBonusPercent", 15, 0, 50) / 100 : 1;
    c->ground_dodge = c->recovery && option(L"Features", L"GroundDodge", true);
    c->ground_exit = c->ground_dodge && option(L"Features", L"DirectGroundRoll", true);
    c->shorter = option(L"Features", L"ShorterKnockdowns", c->recovery);
    c->early_getup = c->recovery && option(L"Features", L"EarlyGetUp", c->shorter);
    c->damage = option(L"Features", L"SpearDamage", full);
    c->parry = option(L"Features", L"Parry", full);
    if (c->parry) {
        c->key = wheel_binding(filename,false,L"Parry","CapsLock");
        c->pad = pad_setting(filename,L"Parry");
        c->parry = c->key.code[0] >= 0 || c->pad.automatic || c->pad.count;
        c->combo_window = tune(L"Controller",L"ComboWindowMs",80,30,250)/1000;
        c->rumble = option(L"Controller",L"Rumble",true) ? tune(L"Controller",L"RumblePercent",100,0,100)/100 : 0;
        c->interrupt = option(L"Parry",L"InterruptSwing",true);
        c->parry_pose = c->parry && option(L"Parry",L"Animation",true);
        wchar_t motion[32];
        if (read_setting_text(filename,L"Parry",L"ShieldMotion",motion,ARRAYSIZE(motion)))
            c->motion=shield_motion(motion);
        c->pose_rise = tune(L"Parry",L"RaiseMs",110,30,200)/1000;
        c->pose_fade = tune(L"Parry",L"LowerMs",180,50,300)/1000;
        c->pose_impact = tune(L"Parry",L"DeflectMs",300,100,400)/1000;
        c->pose_blend = fminf(c->pose_impact,tune(L"Parry",L"BlockBlendMs",45,30,250)/1000);
        c->pose_weight = tune(L"Parry",L"AnimationPercent",90,0,100)/100;
        if (!c->pose_weight) c->parry_pose=false;
        c->step_distance = tune(L"Parry",L"StepMetres",.25f,0,.5f);
        c->step_time = tune(L"Parry",L"StepMs",150,80,250)/1000;
        c->footwork = tune(L"Parry",L"FootworkPercent",100,0,100)/100;
        c->reaction = tune(L"Parry",L"ReactionPercent",100,0,150)/100;
        c->reaction_time = tune(L"Parry",L"ReactionMs",650,200,1200)/1000;
        c->shove = tune(L"Parry",L"PushbackMetres",1.4f,0,3.5f);
        c->shove_time = tune(L"Parry",L"PushbackMs",550,100,1000)/1000;
        c->hit_stop = tune(L"Parry",L"HitStopMs",140,0,250)/1000;
        c->kick = tune(L"Parry",L"CameraKickPercent",100,0,200)/100;
        c->valor = tune(L"Parry",L"ValorPoints",8,0,50);
        valor_label_setting(c->valor_text,sizeof c->valor_text);
        c->floor_grace = tune(L"Parry",L"FloorGraceMs",70,0,100)/1000;
        c->arm_drive = tune(L"Parry",L"ArmDrivePercent",95,0,100)/100;
        c->torso_drive = tune(L"Parry",L"TorsoDrivePercent",100,0,150)/100;
        c->exit_time = c->interrupt ? tune(L"Parry",L"ExitWindowMs",120,0,200)/1000 : 0;
        c->feedback = option(L"Parry",L"ShieldwingEffect",true);
        c->shield = option(L"Parry",L"ShieldwingModel",true);
        c->shield_width = tune(L"Parry",L"ShieldWidthMetres",2.24f,.5f,3);
        c->shield_impact = tune(L"Parry",L"ShieldImpactMs",450,0,1000)/1000;
        c->pulse_scale = tune(L"Parry",L"ShieldPulsePercent",12,0,25)/100;
        c->recoil = tune(L"Parry",L"ShieldRecoilMetres",.08f,0,.2f);
        c->pulse_rise = tune(L"Parry",L"ImpactRiseMs",40,15,100)/1000;
        c->pulse_fall = tune(L"Parry",L"ImpactSettleMs",120,30,250)/1000;
        c->flash_offset = tune(L"Parry",L"FlashForwardMetres",.10f,-.3f,.4f);
        c->shield_collapse = tune(L"Parry",L"ShieldCollapseMs",100,0,150)/1000;
        c->burst_time = tune(L"Parry",L"ImpactLifetimeMs",1000,100,2000)/1000;
        c->burst = option(L"Parry",L"ImpactFlash",true);
        c->impact_sound = option(L"Parry",L"ImpactSound",true);
        c->cue_retry = tune(L"Parry",L"CueRetryMs",100,30,200)/1000;
        c->spark_time = tune(L"Parry",L"ShieldwingMs",180,50,500)/1000;
        c->spark_height = tune(L"Parry",L"EffectHeight",1.35f,0,2.5f);
        c->spark_offset = tune(L"Parry",L"EffectForward",.65f,0,2);
        c->spark_left = tune(L"Parry",L"EffectLeft",.38f,-1,1);
        c->repel_humans = option(L"Parry",L"StaggerHumans",true);
        c->repel_light = option(L"Parry",L"StaggerLight",true);
        c->repel_medium = option(L"Parry",L"StaggerMedium",true);
        c->arc = tune(L"Parry",L"FrontArcDegrees",360,30,360);
        c->facing = c->arc == 180 ? 0 : cos(c->arc * (3.141592653589793 / 360));
        c->window = tune(L"Parry",L"WindowMs",350,50,500)/1000;
        if (c->step_time>c->window) {
            /* Shorter guards finish smoothly at the same peak speed. */
            c->step_distance*=c->window/c->step_time;
            c->step_time=c->window;
        }
        c->cooldown = fmaxf(c->window,tune(L"Parry",L"CooldownMs",1000,50,3000)/1000);
        c->success_cooldown = tune(L"Parry",L"SuccessCooldownMs",300,0,3000)/1000;
        if (c->success_cooldown>0) c->success_cooldown=fmaxf(.05f,c->success_cooldown);
        c->cancel_on_attack = option(L"Parry",L"CancelOnSpearAttack",true);
        c->breather = option(L"Parry",L"AIBreather",true);
        c->hold_guard = c->parry && option(L"Parry",L"HoldGuard",false);
        c->guard_cost_percent = tune(L"Parry",L"GuardCostPercent",30,1,100);
        c->trace_after = c->diagnostics ? tune(L"Parry",L"TraceAfterMs",600,0,1500)/1000 : 0;
        c->hit_pause = tune(L"Parry",L"ImpactPauseMs",45,0,100)/1000;
        c->direction = tune(L"Parry",L"DirectionalBlockPercent",100,0,125)/100;
        c->tilt = tune(L"Parry",L"ShieldTiltDegrees",18,0,30)*.017453293f;
        c->flash_spread = tune(L"Parry",L"FlashSpreadPercent",100,0,100)/100;
        c->heavy_recoil = tune(L"Parry",L"HeavyCompressionPercent",45,0,100)/100;
        c->follow = tune(L"Parry",L"FollowThroughMs",350,0,500)/1000;
        c->counter_time = tune(L"Parry",L"CounterWindowMs",1200,0,4000)/1000;
        c->counter = 1 + tune(L"Parry",L"CounterBonusPercent",50,0,300)/100;
        c->severity = tune(L"Parry",L"StaggerSeverity",75,0,150);
    }
    c->capacity = (int)tune(L"Dodge", L"Reserve", 150, 50, 500);
    c->recharge = tune(L"Dodge", L"RechargeDelayMs", 350, 0, 2000) / 1000;
    c->exhaustion = tune(L"Dodge", L"ExhaustionMs", 250, 0, 2000) / 1000;
    c->hold = tune(L"Dodge", L"HoldMs", 250, 90, 400) / 1000;
    c->travel = tune(L"Dodge", L"ExtraTravelPercent", 50, 0, 75) / 100;
    c->protection = c->extended && c->travel>0
        ? tune(L"Dodge", L"ExtraInvulnerabilityMs", 175, 0, 250) / 1000 : 0;
    c->air_distance = tune(L"AirDodge", L"DistanceMetres", 2.4f, .1f, 3);
    c->air_time = tune(L"AirDodge", L"DurationMs", 200, 100, 500) / 1000;
    c->air_deadzone = tune(L"AirDodge", L"DeadzonePercent", 15, 0, 80) / 100;
    c->ramp = tune(L"Dodge", L"RampMs", 60, 30, 500) / 1000;
    c->taper = tune(L"Dodge", L"TaperMs", 420, 0, 1500) / 1000;
    if (c->taper > 0 && c->taper < .06f) c->taper = .42f;
    c->catchup = tune(L"Dodge", L"CatchUpPercent", 75, 0, 100) / 100;
    c->catchup_speed = tune(L"Dodge", L"CatchUpSpeed", 6, 0, 8);
    c->ease = tune(L"Dodge", L"CatchUpEaseMs", 100, 30, 500) / 1000;
    c->pulse = tune(L"Dodge", L"RequestPulseMs", 160, 0, 200) / 1000;
    c->pause = tune(L"Spear", L"LightImpactMs", 100, 0, 200) / 1000;
    c->turn = tune(L"Spear", L"TurnDegreesPerSecond", 300, 90, 540);
    c->range = tune(L"Spear", L"AimDistance", 6, 3, 8);
    c->multiplier = 1 + tune(L"Spear", L"BaseDamageBonusPercent", 50, 0, 500) / 100;
    if (c->multiplier == 1) c->damage = false;
    c->fresh = tune(L"Recovery", L"FreshInputMs", 250, 30, 300) / 1000;
    c->down_limit = tune(L"Recovery", L"MaxKnockdownMs", 550, 100, 5000) / 1000;
    c->ground_delay = tune(L"Recovery", L"GroundedDelayMs", 180, 50, 1500) / 1000;
    c->floor_minimum = tune(L"Recovery", L"MinimumFloorMs", 250, 100, 1500) / 1000;
    c->prolonged = tune(L"Recovery", L"ProlongedAfterMs", 900, 100, 5000) / 1000;
    float stand = 1 - tune(L"Recovery", L"StandUpCutPercent", 70, 0, 100) / 100;
    float longer = 1 - tune(L"Recovery", L"LongStandUpCutPercent", 70, 0, 100) / 100;
    float stagger = 1 - tune(L"Recovery", L"StaggerCutPercent", 25, 0, 50) / 100;
    float hard = 1 - tune(L"Recovery", L"HeavyStaggerCutPercent", 20, 0, 50) / 100;
    c->stand = stand * tune(L"Recovery", L"StandUpMs", 600, 300, 2000) / 1000;
    c->long_stand = longer * tune(L"Recovery", L"LongStandUpMs", 800, 400, 2500) / 1000;
    c->stagger = stagger * tune(L"Recovery", L"StaggerMs", 400, 180, 1400) / 1000;
    c->heavy_stagger = hard * tune(L"Recovery", L"HeavyStaggerMs", 600, 300, 1800) / 1000;
    c->knockback = hard * tune(L"Recovery", L"KnockbackMs", 750, 400, 2000) / 1000;
    c->startup = tune(L"Attack", L"WindupDelayMs", 0, 0, 500) / 1000;
    c->miss = tune(L"Attack", L"MissRecoveryMs", 0, 0, 1000) / 1000;
    float weight = 1 - tune(L"Attack", L"HeavyCutPercent", 100, 0, 100) / 100;
    c->heavy = weight * tune(L"Attack", L"HeavyRecoveryMs", 400, 200, 1500) / 1000;
    c->power = weight * tune(L"Attack", L"PowerRecoveryMs", 550, 300, 1800) / 1000;
    return true;
}
