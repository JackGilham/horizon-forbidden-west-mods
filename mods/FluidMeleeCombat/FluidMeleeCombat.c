#ifndef MOD_LOG_NAME
#define MOD_LOG_NAME L"HFW-FluidMeleeCombat.log"
#endif
#include "../GameBuild.h"
#include "Settings.h"
#include "Resources.h"
#include <MinHook.h>
#include <stdio.h>

static double game_seconds(void)
{
    Object timer = ptr(game,0x8982c40);
    double at = 0;
    if (timer) memcpy(&at,timer+0xa8,8);
    return at;
}

#include "Spear.h"
#include "Recovery.h"
#include "Playback.h"
#include "Roll.h"
#include "PadInput.h"
#include "Rumble.h"
#include "ParryImpact.h"
#include "Parry.h"
#include "ParryPose.h"
#include "ParryEffects.h"
#include "AirDodge.h"

/* One diagnostic per milestone per launch. */
static volatile LONG seen[NOTICES];
static void notice(enum Notice which)
{
    static const char *const line[NOTICES] = {
        [RESERVE] = "Dodge reserve settings applied.",
        [HANDLING] = "Spear light targeting and turning applied.",
        [PAUSE] = "Shortened a 200 ms light machine contact.",
        [REDIRECT] = "Released the prior target bonus on directed light attack.",
        [EXTEND] = "Extended horizontal movement on a held roll.",
        [STAGGER] = "Early stagger dodge window reached.",
        [STAND] = "Early get-up dodge window reached.",
        [CANCEL] = "Interrupted the spear on dodge acceptance, before roll confirmation.",
        [FASTER_SWING] = "Advanced a grounded spear animation at the configured speed.",
        [ROLL_ENTER] = "Matched the normal melee-to-dodge transition for an accepted cancel.",
        [ROLL_OPEN] = "Opened the melee-to-dodge timing window. Waiting for native roll confirmation.",
        [ROLL_SKIP] = "Skipped the timing change. Unexpected player animation network.",
        [PARRY_READY] = "Parry window opened on a fresh press.",
        [PARRY_CANCEL] = "Interrupted a grounded spear swing to parry.",
        [PARRY_EXIT] = "Opened a return to ground movement from the interrupted swing.",
        [PARRY_UNAVAILABLE] = "Parry press detected outside active on-foot combat controls.",
        [PARRY_ANGLE] = "Incoming melee outside the parry arc.",
        [SHIELD_UP] = "Added the upright Shieldwing to the scene.",
        [SHIELD_ARM] = "Read the left forearm pose for the Shieldwing.",
        [SHIELD_MISSING] = "Skipped the upright Shieldwing. Mesh unavailable.",
        [SLAM_READY] = "Confirmed the aerial heavy landing and floor contact.",
        [SLAM_CANCEL] = "Interrupted the landed slam on dodge acceptance.",
        [PARRY_STEP] = "Applied forward parry movement through the walking state.",
        [PARRY_SHOVE] = "Pushed Aloy back from a deflected blow through the walking state.",
        [PARRY_REACTION] = "Applied the whole-body reaction to a stopped blow.",
        [PARRY_THROWN] = "Played the native shield stagger (7394) from head to foot on a parry.",
        [PARRY_FREEZE] = "Froze the game briefly on a parry through its own slow motion.",
        [PARRY_NO_FREEZE] = "Skipped the parry freeze. Slow motion unavailable.",
        [PARRY_KICK] = "Kicked the camera with a native shake on a parry.",
        [PARRY_NO_KICK] = "Skipped the camera kick. Camera shake unavailable.",
        [PARRY_VALOR] = "Added valor for a parry with the game's own message.",
        [PARRY_NO_VALOR] = "No valor for a parry. Unknown enemy size, full gauge or unexpected reward data.",
        [PARRY_PART] = "Aimed the stagger at a body part with its own reaction.",
        [PARRY_NO_PART] = "No body part with its own stagger found. Used the default part.",
        [PARRY_FEET] = "Blended the left step and trailing foot into a stationary parry.",
        [PARRY_GAP] = "Kept an existing guard through a brief walking floor gap. Stopped added movement.",
        [PARRY_BREATHER] = "Requested the native AI breather on a timed deflection.",
        [PARRY_NO_BREATHER] = "Skipped the AI breather. Player or AI manager unavailable.",
        [SHIELD_HELD] = "Raised a sustained guard using the player's shield stamina.",
        [SHIELD_UNAVAILABLE] = "Held guard unavailable. Could not verify the player's shield stamina.",
        [PARRY_DRIVE] = "Applied the left-arm shield drive.",
        [SHIELD_PULSE] = "Pulsed the Shieldwing on deflection.",
        [FACE_FLASH] = "Emitted the impact at the moving shield face.",
        [PARRY_HUMAN] = "Parried human melee.",
        [PARRY_MACHINE] = "Parried machine melee.",
        [PARRY_COUNTER] = "Applied the counter bonus to one unblocked spear contact on the attacker.",
        [PARRY_STAGGER] = "Queued a parry reaction with zero health damage. Enemy reaction rules still apply.",
        [PARRY_SPARED] = "Withheld the parry stagger for size, settings or unavailable size data.",
        [PARRY_NO_EVENT] = "Skipped the stagger. No valid part or retaliation event.",
        [PARRY_SPARK] = "Emitted Shieldwing sparks for a parry attempt.",
        [PARRY_GLOW] = "Emitted the blue electrical impact for a successful parry.",
        [PARRY_SOUND] = "Requested the native electrical impact sound for a successful parry.",
        [GUARD_HIT_FX] = "Emitted the native shield hit particles (700, 97).",
        [GUARD_BROKEN_FX] = "Emitted the native shield break particles (700, 132).",
        [GUARD_HIT_AUDIO] = "Requested the native KnightShieldImpact sound.",
        [GUARD_BROKEN_AUDIO] = "Requested the native BlockMeleeBroken sound.",
        [GUARD_CUE_FALLBACK] = "Shield impact particles unavailable. Used Shieldwing sparks.",
        [PAD_BACK] = "Controller parry pressed on the back button, assigned to Walk in Steam.",
        [PAD_COMBO] = "Controller parry pressed on ordinary buttons. Hid them from the game until released.",
        [PAD_LEAK] = "Cut the attack started by the first button of a controller combination.",
        [PAD_RUMBLE] = "Added a parry pulse to the controller's vibration.",
        [PARRY_NO_SPARK] = "The attempt expired before the Shieldwing sparks could start.",
        [PARRY_NO_FX] = "The deflection expired before the blue impact could start.",
        [PARRY_NO_IMPACT_ASSET] = "Skipped the electrical impact resource. Unexpected spear particle data.",
        [PARRY_NO_SOUND_ASSET] = "Skipped the electrical impact sound. Unexpected spear audio data.",
        [PARRY_NO_SOUND] = "Parry sound expired before the sound resource or audio output was ready.",
        [INPUT_SAMPLE] = "Received the local player's combat input.",
        [PARRY_BUTTON] = "Detected the configured parry button.",
        [ROLL_ARM] = "Held-roll boost armed extra protection.",
        [ROLL_TAIL] = "Native Invulnerable ended. Started held-roll protection.",
        [ROLL_SAVE] = "Prevented an incoming attack during the held-roll extension.",
        [AIR_TAP] = "Received an airborne dodge press.",
        [AIR_NEUTRAL] = "No directional input for air dodge. Charge preserved.",
        [AIR_BURST] = "Applied the directional air dodge to horizontal movement.",
        [AIR_LANDED] = "Rearmed air dodge on landing.",
        [GROUND_EXIT] = "Opened the knockdown animation exit for the accepted grounded roll.",
        [GROUND_SKIP] = "Skipped the knockdown animation exit. Unexpected player network.",
        [GROUND_WAIT] = "Ground roll eligible. No new native dodge request on this update.",
        [BOUNCE] = "Knockdown lost floor contact. Restarting the delay and requiring a fresh press.",
        [GETUP_READY] = "Floor delay and release checks passed. Waiting for the landing animation.",
        [GETUP_OPEN] = "Accepted grounded impact for stand-up. Waiting for native GettingUp.",
        [GETUP_SKIP] = "Skipped earlier stand-up. Unexpected player hit-response graph.",
        [GUARD_POSE] = "Blended the native beam shield raise (9647).",
        [BLOCK_POSE] = "Blended the native frontal block (7394) on contact.",
        [BLAST_HOLD_POSE] = "Blended the native blast shield hold (9650).",
        [BLAST_LOOP_POSE] = "Blended the native blast shield loop (9651).",
        [IDLE_POSE] = "Blended the native standing shield idle (2292).",
        [ORB_POSE] = "Blended the native orb shield hold (9648).",
        [CLASSIC_FALLBACK] = "Shield motion unavailable. Used the Classic raise.",
        [BLOCK_FALLBACK] = "Frontal block unavailable. Used procedural bracing on contact.",
        [POSE_RIG] = "Skipped the parry pose. Unexpected player skeleton or pose stack.",
        [POSE_SAMPLE] = "Skipped the parry pose. Unexpected transform buffer or arm channels.",
        [ON_FLOOR] = "Knockdown tag and floor contact both active.",
        [DOWN_PRESS] = "Fresh dodge press received while down, before getting up.",
        [GROUND_WINDOW] = "Ground delay and release checks passed. Awaiting the game's dodge decision.",
        [RELEASED_DOWN] = "Released a timed knockdown on dodge acceptance.",
        [PULSE] = "Extended the accepted Dodge animation request.",
        [CHARGE] = "Dodge during spear charge.",
        [BAD_RESERVE] = "Skipped dodge tuning. Linked stamina data differs from stock.",
        [BAD_HANDLING] = "Skipped spear tuning. Light attack data differs from stock.",
        [REACTION] = "Recognised a physical player hit reaction.",
        [CONTACT] = "Matched a player light contact.",
        [DAMAGE_END] = "Observed a final melee damage event closing.",
        [WALK] = "Player movement getter reached.",
        [DOWN] = "Player knockdown observed.",
        [LONG_DOWN] = "Prolonged knockdown observed.",
        [GATE] = "Relaxed Disable_Dodge during a defensive exit.",
        [TIMED_DOWN] = "Shortened the player knockdown countdown before get-up.",
        [UNTYPED_DOWN] = "Left a non-positive knockdown duration under game control.",
        [EARLY_SWING] = "Reached a spear wind-up before the first hit.",
        [BASE_LIGHT] = "Applied spear base damage to shared light strikes (17220).",
        [BASE_SPEAR] = "Applied spear base damage and Power Attack cap (18917).",
        [BASE_COMBO] = "Applied spear base damage and combo caps (19197).",
        [BAD_DAMAGE] = "Skipped a spear damage group. Expected stock settings and caps."
    };
    if ((!cfg.diagnostics && which != BAD_RESERVE && which != BAD_HANDLING && which != BAD_DAMAGE) ||
        seen[which] || InterlockedExchange(&seen[which],1)) return;
    char text[160];
    snprintf(text,sizeof text,"%.3f  %s\r\n",game_seconds(),line[which]);
    write_mod_status(text,TRUE);
}

static bool loading_resources(void)
{
    return cfg.reserve || cfg.unlimited || cfg.handling || cfg.damage || parry_feedback();
}

#define MATCH(rva,bytes) (!memcmp(game+(rva),(bytes),sizeof(bytes)-1))
static bool input_compatible(void)
{
    return MATCH(0xf16d40,"\x48\x89\x5c\x24\x18\x48\x89\x6c\x24\x20\x56\x48\x83\xec\x20") &&
           MATCH(0xf16d73,"\xe8\x48\xcc\x44\x00\x83\x38\xff") &&
           MATCH(0x13639c0,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x18\x56\x57");
}

static bool pad_hooks_needed(void)
{
    return cfg.parry && (cfg.pad.automatic || cfg.pad.count);
}

static bool pad_compatible(void)
{
    /* The sample reader, its action table, and the origins it relies on. */
    if (!MATCH(0x1c6f30,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x18\x48\x89\x7c\x24\x20\x41\x56") ||
        !MATCH(0x1c6ecb,"\xe8\x60\x00\x00\x00\xb0\x01") ||
        !MATCH(0x1c6f83,"\x44\x8b\x0d\x66\x03\x7b\x08\x48\x8d\x1d\x3f\x28\x7b\x08") ||
        !MATCH(0x1c6fc0,"\x48\x8b\x41\x08\xc5\xca\x59\x88\x00\x02\x00\x00\x48\x63\x01\xc5\xfa\x2c\xd1\x88\x54\x30\x20") ||
        !MATCH(0x1c6fdb,"\x83\xf8\xff\x74\x04\x88\x54\x30\x20") ||
        !MATCH(0x8d0d0,"\x48\x83\xec\x28\x48\x8b\x01\xff\x90\x30\x02\x00\x00") ||
        !MATCH(0x8d0ec,"\x8b\x80\x20\x01\x00\x00") ||
        !MATCH(0x4424a,"\x49\x8b\x06\x49\x3b\x46\x08\x74\x04\x49") ||
        !MATCH(0x443d8,"\xb8\x98\x01\x00\x00\xeb\x36\xb8\x99\x01\x00\x00\xeb\x2f") ||
        !MATCH(0x443f4,"\xb8\x58\x02\x00\x00\xeb\x1a\xb8\x59\x02\x00\x00\xeb\x13")) return false;
    return !cfg.rumble ||
           (MATCH(0x312320,"\x4d\x85\xc0\x0f\x84\x6d\x04\x00\x00\x48\x8b\xc4\x4c\x89\x40\x18") &&
            MATCH(0x312688,"\x48\x8b\x46\x38") && MATCH(0x31269f,"\xc5\xaa\x59\x44\xc8\x10") &&
            MATCH(0x3126cf,"\xc5\xa2\x59\x44\xc8\x14") &&
            MATCH(0x3126f9,"\x4c\x8d\x45\x6f\x48\x8d\x55\x97\x48\x8d\x4e\x20\xe8\x36\x58\xfc\xff") &&
            MATCH(0x312718,"\x48\x8b\x02\x4b\x8d\x0c\x40\x39\x7c\xc8\x10\x74\x12\x4b\x8d\x0c\x40\x88\x5c\xc8\x08") &&
            MATCH(0x142b2c0,"\x48\x8b\x0d\xa9\xf2\x54\x07") &&
            MATCH(0x2d7f40,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x18\x48\x89\x7c\x24\x20\x41\x56"));
}

static bool parry_compatible(void)
{
    if (!MATCH(0xd36450,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x18\x57") ||
        !MATCH(0xd36c50,"\x48\x83\xec\x28\x49\x8b\xc0\x83\xfa\xff\x0f\x84\xc6\x00\x00\x00") ||
        !MATCH(0x13635dc,"\x4c\x8d\x66\x28\x48\x8d\xbe\xb8\x2a\x00\x00") ||
        !MATCH(0xf6f680,"\x48\x8b\xc4\x55\x53\x48\x8d\xa8\xd8\xfe\xff\xff") ||
        !MATCH(0xf6f2ef,"\x4c\x8d\x4f\x30\x48\x8d\x85\x80\x03\x00") ||
        !MATCH(0xf6f366,"\x4c\x8d\x4f\x30\x48\x8d\x8d\x80\x03\x00") ||
        !MATCH(0xf6f30e,"\xe8\x6d\x03\x00\x00\x48\x83\xc3\x08") ||
        !MATCH(0xf6f385,"\xe8\xf6\x02\x00\x00\x48\x8b\x07") ||
        !MATCH(0xf6b308,"\x48\x8b\x42\x38\xba\x90\x00\x00\x00") ||
        !MATCH(0x8fef10,"\x48\x8b\x41\x58\x48\x85\xc0\x74") ||
        !MATCH(0x8fef50,"\x48\x8b\x41\x68\x48\x85\xc0\x74") ||
        !MATCH(0x3429f0,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x18") ||
        !MATCH(0x114ccfc,"\x48\x8b\x0d\xfd\xd8\x82\x07") ||
        !MATCH(0x8fa2d0,"\x48\x8b\x41\x68\x48\x85\xc0\x74\x19") ||
        !MATCH(0x91eed0,"\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10") ||
        !MATCH(0x91fde0,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10") ||
        !MATCH(0x91e5a0,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20") ||
        !MATCH(0x930740,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20") ||
        !MATCH(0x8fdfe0,"\x40\x56\x48\x83\xec\x40\xc4\xc1\x78\x10\x00") ||
        !MATCH(0x930800,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10") ||
        !MATCH(0x2084c0,"\x40\x53\x48\x83\xec\x20\x48\x8b\xd9") ||
        !MATCH(0x11e570,"\x40\x57\x48\x83\xec\x20\x48\x8b\xf9") ||
        !MATCH(0x12d1e6f,"\xe8\x8c\xe9\x65\xff\x48\x8b\x4d\x50")) return false;
    if (cfg.hold_guard &&
        (!MATCH(0x12d1247,"\x48\x8b\x4b\x58\xba\x05\x00\x00\x00\x4c\x89\x74\x24\x70\xe8\xb6\x04\xea\xff") ||
         !MATCH(0x1171710,"\x48\x89\x5c\x24\x08\x48\x89\x7c\x24\x10\x4c\x8b\x89\xb8\x00\x00\x00") ||
         !MATCH(0x11717e0,"\x48\x8b\x10\x48\x8b\x4a\x30\x39\x59\x20\x74\x16") ||
         !MATCH(0x11709d0,"\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18\x56\x48\x83\xec\x40") ||
         !MATCH(0x1170610,"\x48\x89\x5c\x24\x20\x55\x48\x81\xec\x90\x00\x00\x00") ||
         !MATCH(0x117067f,"\xe8\x4c\x03\x00\x00\xc5\xfa\x10\x4b\x50") ||
         !MATCH(0xf6f6e2,"\xc5\xfa\x10\x8f\x8c\x00\x00\x00\xc5\xfa\x11\x85\x30\x01\x00\x00\xff\x50\x30") ||
         !MATCH(0x8fef61,"\xc5\xfa\x10\x41\x60\xc3"))) return false;
    if (cfg.breather &&
        (!MATCH(0x12d1917,"\xe8\xf4\x28\xad\xff\x48\x8d\xbe\xe0\x00\x00\x00") ||
         !MATCH(0x11a7c20,"\x48\x8b\x81\x08\x03\x00\x00\xc3") ||
         !MATCH(0xda4210,"\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x57\x48\x83\xec\x20") ||
         !MATCH(0xda421f,"\x48\x8b\x35\x42\xef\xbd\x07\x48\x8b\xfa"))) return false;
    if (cfg.hit_pause &&
        (!MATCH(0xf70528,"\x48\x8d\x2d\x89\x0f\x94\x00") ||
         !MATCH(0xf7060b,"\xe8\x70\xb2\x9d\xff\x48\x8b\x6c\x24\x50") ||
         !MATCH(0x978240,"\x48\x8d\x05\xa9\x9d\x78\x01\xc3") ||
         !MATCH(0x94b880,"\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18\x57\x48\x83\xec\x30") ||
         !MATCH(0xa71670,"\x8b\x42\x10\x89\x81\x90\x03\x00\x00\x8b\x42\x14\x89\x81\x94\x03\x00\x00\xc3")))
        return false;
    if (cfg.hit_stop>0 &&
        (!MATCH(0xd95550,"\x48\x8b\xc4\x53\x56\x48\x81\xec\x98\x00\x00\x00\x48\x89\x68\x08\x48\x89\x78\x18") ||
         !MATCH(0xd95740,"\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x57\x48\x83\xec\x40\xc5\xf8\x29\x74\x24") ||
         !MATCH(0xd682b0,"\x48\x8b\x8e\x90\x05\x00\x00\x48\x85\xc9\x74\x0d\xc5\xfa\x10\x8e\xf0\x00\x00\x00\xe8\xf7\xd7\x02\x00") ||
         !MATCH(0x1000415,"\x48\x8b\x05\x34\x2d\x98\x07"))) return false;
    if (cfg.kick>0 &&
        (!MATCH(0xaef438,"\x48\x83\x3d\xf0\xb0\xe8\x07\x00\x74\x29\x45\x33\xc0\xb2\xff\xe8\xa4\x2b\x81\xff") ||
         !MATCH(0x301ff0,"\x40\x53\x55\x56\x57\x48\x83\xec\x28\x48\x8b\x3d\x30\x85\x67\x08") ||
         !MATCH(0x302340,"\x40\x55\x48\x83\xec\x60\x48\x8b\x2d\xe3\x81\x67\x08") ||
         !MATCH(0x3022c0,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x30\x48\x8b\x1d\x5f\x82\x67\x08") ||
         !MATCH(0x302860,"\x40\x57\x48\x81\xec\x00\x01\x00\x00\x48\x8b\x3d\xc0\x7c\x67\x08"))) return false;
    if (cfg.valor>0 &&
        (!MATCH(0xffdf60,"\x40\x53\x55\x41\x54\x41\x55\x48\x83\xec\x68\x4c\x8b\x6a\x10\x45\x33\xe4") ||
         !MATCH(0xffdfc2,"\x4c\x8b\x83\xe0\x00\x00\x00\x4d\x85\xc0") ||
         !MATCH(0xffe0e2,"\x49\xc1\xe2\x05\x4f\x8b\x54\x02\x10") ||
         !MATCH(0x10002f0,"\x48\x89\x5c\x24\x18\x48\x89\x74\x24\x20\x55\x57\x41\x56\x48\x8b\xec") ||
         !MATCH(0x1000317,"\x4c\x8d\x42\x08\x48\x8b\x0d\xde\xa2\x97\x07") ||
         !MATCH(0x1001258,"\x48\x8d\x05\x89\x60\x93\x00"))) return false;
    if (cfg.severity>0 &&
        (!MATCH(0x10a06f8,"\x41\x80\xbd\xd8\x01\x00\x00\x00\x74\x08\x49\x8b\xcd\xe8\x26\x43\x00\x00") ||
         !MATCH(0x10a4a30,"\x40\x53\x56\x57\x48\x83\xec\x30\x48\x8b\x41\x48\x48\x8b\xd9") ||
         !MATCH(0x10a0802,"\x49\x8d\x56\x08\x49\x8d\x8d\xe0\x00\x00\x00\xe8\x6e\xc2\x14\xff") ||
         !MATCH(0x10a48a0,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x48\x8b\xf9\x48\x81\xc1\xb0\x00\x00\x00") ||
         !MATCH(0x10aa890,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x4c\x8b\x81\x70\x01\x00\x00") ||
         !MATCH(0x1eca80,"\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x48\x89\x7c\x24\x18\x4c\x8b\x01"))) return false;
    if (cfg.interrupt && !MATCH(0xf85ec0,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x83\xb9")) return false;
    if (parry_feedback() &&
        (!MATCH(0xd65480,"\x4c\x8b\xdc\x49\x89\x4b\x08\x55\x53\x41\x54") ||
         !MATCH(0xd64f81,"\x48\x8b\xcd\xe8\xf7\x04\x00\x00") ||
         !MATCH(0x6ae7d0,"\x44\x88\x4c\x24\x20\x4c\x89\x44\x24\x18\x55\x56\x57\x41\x54\x41") ||
         !MATCH(0x6ae99d,"\x45\x33\xc9\xe8\x2b\xfe\xff\xff") ||
         !MATCH(0xd31960,"\x48\x83\xec\x28\x8b\x15\xf6\x58\xc2\x07\x83\xfa\xff\x74\x12") ||
         !MATCH(0x429e2,"\xe8\x79\xef\xce\x00\xcc"))) return false;
    if (cfg.shield &&
        (!MATCH(0x2dddf0,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x18\x57") ||
         !MATCH(0x2ddefa,"\x48\x89\xb7\xc0\x00\x00\x00\x48\x8b\xd5\x48\x8b\x0b\xe8\x44\xe0\x41\x00") ||
         !MATCH(0x2ddf0f,"\x81\x88\x8c\x00\x00\x00\x00\x02\x00\x00\x49\x8d\x86\x20\x18\x82\x01") ||
         !MATCH(0x6fbf50,"\x40\x53\x48\x83\xec\x60\xc5\xf8\x10\x41\x20\xc5\xfb\x10\x49\x30") ||
         !MATCH(0x2de0ef,"\x48\x8d\x50\x60\x4c\x8b\x01\x49\x0f\x44\xd4\x41\xff\x50\x38") ||
         !MATCH(0x2de4f3,"\x48\x8d\x50\x60\x4c\x8b\x01\x49\x0f\x44\xd5\x41\xff\x50\x40") ||
         !MATCH(0xa676ef,"\x48\x8b\x41\x20\x48\x89\x45\x08\x48\x85\xc0\x75") ||
         !MATCH(0xa68e32,"\x4b\x8d\x04\x52\x48\xc1\xe0\x06\x4c\x8b\x84\x08\x00\x01\x00\x00") ||
         !MATCH(0xa68e47,"\x4b\x8d\x0c\x49\x48\xc1\xe1\x04\x48\x8d\x44\x24\x20\x49\x03\xc8\xc5\xf8\x10\x21")))
        return false;
    if ((cfg.shield || cfg.feedback || cfg.burst) &&
        (!MATCH(0x6179e0,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x18\x48\x89\x74\x24\x20") ||
         !MATCH(0x617a85,"\x0f\xba\xf0\x1c\x0f\xba\xe8\x1c\x89\x46\x2c") ||
         !MATCH(0x617e30,"\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x18\x48\x89\x54\x24\x10\x57") ||
         !MATCH(0x617e64,"\x81\x67\x2c\xff\xff\xff\xef"))) return false;
    if (cfg.impact_sound &&
        (!MATCH(0x679b36,"\x48\x83\x3d\xfa\x87\x2d\x08\x00") ||
         !MATCH(0x679b47,"\x80\x3d\x23\x40\x2d\x08\x00") ||
         !MATCH(0x145ca20,"\x48\x83\xec\x28\x48\x8b\x05\x3d\x11\x4f\x07\x48\x85\xc0\x74\x60") ||
         !MATCH(0x145ca3b,"\x48\x8b\x01\x48\x89\x5c\x24\x20\xff\x50\x20") ||
         !MATCH(0x145ca81,"\x48\x8d\x54\x24\x38\xe8\x45\x9b\x21\xff"))) return false;
    if ((cfg.feedback || cfg.burst) &&
        (!MATCH(0x142a420,"\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18\x48\x89\x74\x24\x20") ||
         !MATCH(0x45e4f0,"\x48\x8b\xc4\x53\x48\x81\xec\x10\x01\x00\x00"))) return false;
    return !(cfg.feedback || cfg.burst) ||
           (MATCH(0x1292630,"\x40\x53\x48\x83\xec\x20\x48\x8b\x01\x48\x8b\xd9") &&
            MATCH(0x129267a,"\xff\x50\x40\x48\x8b\x13\x48\x8b\x0d\x91\x81\x6e\x07"));
}

static bool compatible(void)
{
    if ((cfg.parry || cfg.air_dodge) && !input_compatible()) return false;
    if (cfg.parry && !parry_compatible()) return false;
    if (pad_hooks_needed() && !pad_compatible()) return false;
    if (cfg.parry_pose &&
        (!MATCH(0x814750,"\x48\x89\x5c\x24\x08\x44\x8b\x15\xc8\x22\x1b\x01\x8d\x42\x1f") ||
         !MATCH(0x814800,"\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x57\x48\x83\xec\x20") ||
         !MATCH(0x87f350,"\x48\x8b\xc4\x48\x89\x58\x08\x4c\x89\x48\x20\xc5\xfa\x11\x48") ||
         !MATCH(0x2a0618,"\x8b\x42\xf0\x41\x89\x41\xd0\x8b\x42\xf4\x89\x41\xbc\x8b\x42") ||
         !MATCH(0x2a077f,"\xc5\xfa\x11\x12\xc4\xe3\x79\x17\x52\x04\x01\xc4\xe3\x79\x17"))) return false;
    if (cfg.air_dodge &&
        (!MATCH(0x11dd150,"\x48\x89\x5c\x24\x08\x57\x48\x81\xec\xc0\x00\x00\x00") ||
         !MATCH(0x13b538a,"\xff\x90\xb0\x00\x00\x00\x4c\x8b\x73\x48") ||
         !MATCH(0xf16e57,"\xc5\xfb\x11\x83\x88\x00\x00\x00") ||
         !MATCH(0x11bb3f4,"\xc5\xfa\x10\xaf\x40\x01\x00\x00\xc4\xe3\x51\x21\xaf") ||
         !MATCH(0x11d7046,"\x48\x8b\x4b\x30\x48\x8d\x15\xcf\x6a\x00\x01") ||
         !MATCH(0x11bca20,"\x80\x79\x68\x01\x0f\x94\xc0\xc3") ||
         !MATCH(0x11bca30,"\x80\x79\x68\x02\x0f\x94\xc0\xc3"))) return false;
    if (cfg.protection>0 &&
        (!MATCH(0xf1d210,"\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x57\x48\x83\xec") ||
         !MATCH(0x8fab7f,"\xe8\x2c\x02\x00\x00\x48\x8d\x4c\x24\x30") ||
         !MATCH(0x94e030,"\x48\x89\x7c\x24\x20\x55\x48\x8d\xac\x24\x60\xfe\xff\xff") ||
         !MATCH(0x94e0e7,"\xe8\x84\x01\xfb\xff\x84\xc0\x0f\x85\x43\x02\x00\x00"))) return false;
    if (cfg.ground_exit &&
        (!MATCH(0x8e7530,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x41\x0f\xb7\xc1") ||
         !MATCH(0x8e7571,"\x0f\xb6\x4b\x4c\x38\x48\x10\x0f\x94\xc0\x88\x07") ||
         !MATCH(0x8c2555,"\x48\x8d\x05\xd4\x4f\x02\x00\x48\x89\x84\xca\xc0\xe6\x00\x00"))) return false;
    if (cfg.early_getup &&
        (!MATCH(0x8e9300,"\x0f\xb7\x42\x48\x4d\x8b\x48\x08\x4c\x8d\x14\x40\x41\x8b\x40\x28\xff\xc8\x4d\x03\xd2") ||
         !MATCH(0x8e9315,"\x43\x39\x44\xd1\x20\x0f\x94\xc0\x32\x42\x02\x88\x01\xc3") ||
         !MATCH(0x8c1f10,"\x48\x8d\x05\xe9\x73\x02\x00\x48\x89\x84\xca\xc0\xe6\x00\x00"))) return false;
    if (loading_resources() &&
        (!MATCH(0x69e350,"\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18") ||
         !MATCH(0x69e432,"\x48\x8b\x0f\x48\x83\xc1\x28"))) return false;
    if (cfg.redirect && (!MATCH(0xf76100,"\x4c\x89\x4c\x24\x20\x4c\x89\x44\x24\x18") ||
        !MATCH(0xf76702,"\x48\x39\x70\x20\x75\x30"))) return false;
    if ((cfg.impact || cfg.cancels) &&
        (!MATCH(0xf704b0,"\x48\x89\x5c\x24\x10\x48\x89\x74\x24\x18") ||
         !MATCH(0xf70546,"\xc5\xfa\x10\x43\x24\xc5\xfa\x10\x4b\x28") ||
         !MATCH(0xa71670,"\x8b\x42\x10\x89\x81\x90\x03\x00\x00\x8b\x42\x14"))) return false;
    if (walking_velocity_needed() && (ptr(game,0x1961550) != game+0xa6da10 ||
        !MATCH(0xa6da10,"\xc5\xf8\x10\x41\x70\xc5\xf8\x11\x02\x48\x8b\xc2\xc3") ||
        !MATCH(0x13b538a,"\xff\x90\xb0\x00\x00\x00\x4c\x8b\x73\x48"))) return false;
    if ((cfg.cancels || cfg.recovery || cfg.extended) &&
        (!MATCH(0xf16a00,"\x40\x53\x41\x56\x48\x83\xec\x48") ||
         !MATCH(0xf16b7f,"\xe8\x5c\x90\xa6\xff\x44\x38\x7c\x24\x30") ||
         !MATCH(0xf1d0f0,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x80\xb9\xa5") ||
         !MATCH(0xf16f00,"\x48\x89\x5c\x24\x18\x56\x48\x81\xec\x80\x01\x00"))) return false;
    if (cfg.shorter &&
        (!MATCH(0xf3d8f0,"\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18") ||
         !MATCH(0xf3dab3,"\xc5\xf2\x5c\x4d\x1c\xc5\xfa\x11\x4c\x33\x0c"))) return false;
    if ((cfg.ground_dodge || cfg.early_getup) &&
        (!MATCH(0xf3d610,"\x48\x85\xc9\x0f\x84\x86\x00\x00\x00\x48\x89\x5c\x24\x08") ||
         !MATCH(0xf3d958,"\x8b\x57\x6c\x45\x33\xc0\x48\x8b\x08") ||
         !MATCH(0x13bb949,"\x44\x0f\xb6\xb1\x51\x01\x00\x00") ||
         !MATCH(0xf3d540,"\x48\x89\x5f\x60"))) return false;
    if ((cfg.cancels || cfg.recovery) && cfg.pulse > 0 &&
        (!MATCH(0xf17690,"\xe8\x2b\xf6\xb3\xff") ||
         !MATCH(0xa56d35,"\xc5\xfa\x11\x74\x03\x10"))) return false;
    if (cfg.recovery &&
        (!MATCH(0xf62ef0,"\x40\x53\x48\x83\xec\x20\x83\x79\x78\x00") ||
         !MATCH(0xf3d2e0,"\x40\x53\x48\x83\xec\x20\x48\x8b\x59\x48") ||
         !MATCH(0xfa4440,"\x40\x53\x48\x83\xec\x20\x80\x79\x50\x00") ||
         !MATCH(0x10aa3f0,"\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10"))) return false;
    if (cfg.windup && (!MATCH(0xf7254f,"\xc6\x83\xc9\x03\x00\x00\x01") ||
        !MATCH(0xf7bffe,"\xc5\xfb\x11\x87\x48\x02\x00\x00"))) return false;
    bool transition=cfg.direct_roll || (cfg.parry && cfg.exit_time>0);
    if ((cfg.playback > 1 || transition || cfg.ground_exit || cfg.early_getup || cfg.parry_pose) &&
        (!MATCH(0xa71e30,"\x48\x89\x5c\x24\x10\x48\x89\x74\x24\x18\x57\x48\x83\xec\x70") ||
         !MATCH(0xa71ecd,"\xc5\xfa\x10\x4e\x18\x48\x8b\xcf\xe8\x56\x0c\xfd\xff") ||
         !MATCH(0xa71f33,"\xc5\xfa\x10\x7e\x18\x48\x8b\xcb") ||
         !MATCH(0xa71fbd,"\xc6\x46\x08\x01"))) return false;
    if (transition &&
        (!MATCH(0x8e8b80,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x30\x0f\xb6\x42\x02") ||
         !MATCH(0x8e8bb7,"\xe8\x14\x00\x00\x00\x48\x8b\x5c\x24\x40\x88\x07") ||
         !MATCH(0x8c14be,"\x48\x8d\x05\xbb\x76\x02\x00\x48\x89\x84\xca\xc0\xe6\x00\x00"))) return false;
    if ((cfg.cancels || cfg.recovery) &&
        !MATCH(0xf17734,"\x48\x8b\x83\x80\x00\x00\x00\x48\x89\x83\x90\x00\x00\x00\xeb\x03")) return false;
    if (cfg.cancels &&
        (!MATCH(0xf722d0,"\x4c\x8b\xdc\x53\x56\x57\x41\x57\x48\x83\xec\x58") ||
         !MATCH(0xf7ce66,"\xe8\x45\xed\xff\xff\x83\xeb\x01") ||
         !MATCH(0xf85ec0,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x83\xb9") ||
         !MATCH(0x11af32a,"\x48\x8d\x15\xcf\x84\xff\x00\xe8\xfa\xae\x74\xff"))) return false;
    return MATCH(0x8fa230,"\x48\x89\x5c\x24\x08\x4c\x8b\x49\x18") &&
           MATCH(0x9164b0,"\x40\x57\x48\x83\xec\x30\x48\x63\xf9");
}

#define HOOK(offset,hook,original) (MH_CreateHook(game+(offset),(void *)(hook),(void **)&(original)) == MH_OK)
static bool create_hooks(void)
{
    if ((cfg.parry || cfg.air_dodge) && !HOOK(0xf16d40,on_combat_input,handle_input)) return false;
    if (cfg.air_dodge && !HOOK(0x11dd150,on_air_velocity,air_velocity)) return false;
    if (cfg.protection>0 && (!HOOK(0xf1d210,on_roll_event,roll_event) ||
                             !HOOK(0x94e030,on_damage,dispatch_damage))) return false;
    if (cfg.ground_exit && !HOOK(0x8e7530,on_bool,bool_test)) return false;
    if (cfg.early_getup && !HOOK(0x8e9300,on_active,active_test)) return false;
    if (cfg.parry && !HOOK(0xf6f680,on_melee_row,submit_row)) return false;
    if (pad_hooks_needed() && (!HOOK(0x1c6f30,on_read_pad,read_pad) ||
                               (cfg.rumble>0 && !HOOK(0x312320,on_rumble,mix_rumble)))) return false;
    if (parry_feedback() && (!HOOK(0xd65480,on_effect_tick,effects.tick) ||
                             !HOOK(0x6ae7d0,on_links,effects.links) ||
                             !HOOK(0xd31960,on_quit,effects.quit))) return false;
    if (loading_resources() && !HOOK(0x69e350,on_load,load_group)) return false;
    if (cfg.shorter && !HOOK(0xf3d8f0,on_down_update,update_down)) return false;
    if (cfg.redirect && !HOOK(0xf76100,on_score,score)) return false;
    if ((cfg.impact || cfg.cancels) &&
        (!HOOK(0xf704b0,on_impact,hit_effect) || !HOOK(0xa71670,on_factor,model_factor))) return false;
    if ((cfg.recovery || cfg.cancels) &&
        (!HOOK(0xf16a00,on_update,update_dodge) || !HOOK(0xf1d0f0,on_check,dodge_check))) return false;
    if ((cfg.recovery || cfg.cancels || cfg.extended) && !HOOK(0xf16f00,on_post,post_animation)) return false;
    if (cfg.recovery &&
        (!HOOK(0xf62ef0,on_down,down_check) || !HOOK(0xfa4440,on_stagger,stagger_check) ||
         !HOOK(0x10aa3f0,on_reaction,react))) return false;
    if (cfg.cancels && !HOOK(0xf722d0,on_event,melee_event)) return false;
    bool transition=cfg.direct_roll || (cfg.parry && cfg.exit_time>0);
    if ((cfg.playback > 1 || transition || cfg.ground_exit || cfg.early_getup || cfg.parry_pose) &&
        !HOOK(0xa71e30,on_pose,animate)) return false;
    if (transition && !HOOK(0x8e8b80,on_duration,duration_test)) return false;
    return true;
}

static void start(void)
{
    game = supported_image();
    if (!game) return;
    wchar_t preset[64];
    if (!read_setting_text(filename,L"Combat",L"Preset",preset,ARRAYSIZE(preset)) ||
        !configure(&cfg,preset)) {
        report("Skipped. Missing or unknown Fluid Melee Combat preset.\r\n");
        return;
    }
    bool has_hooks = loading_resources() || cfg.shorter || cfg.redirect ||
                     cfg.impact || cfg.cancels || cfg.recovery || cfg.extended || cfg.playback > 1 || cfg.parry || cfg.air_dodge;
    if (!has_hooks) {
        report("Vanilla. No changes active.\r\n");
        return;
    }
    get_player = (void *)(game+0x9164b0);
    component = (void *)(game+0x8fa230);
    interrupt_swing = (void *)(game+0xf85ec0);
    can_end_down = (void *)(game+0xf3d2e0);
    end_down = (void *)(game+0xf3d610);
    action_index = (void *)(game+0x13639c0);
    input_slot = (void *)(game+0xd36450);
    read_buttons = (void *)(game+0xd36c50);
    pad_type = (void *)(game+0x8d0d0);
    rumble_slot = (void *)(game+0x2d7f40);
    pose_format = (void *)(game+0x814750);
    make_buffer = (void *)(game+0x814800);
    sample_pose = (void *)(game+0x87f350);
    game_focused = foreground_game;
    ai_breather = (void *)(game+0xda4210);
    shield_pool = (void *)(game+0x1171710);
    shield_cost = (void *)(game+0x11709d0);
    spend_shield = (void *)(game+0x1170610);
    strike_severity = (void *)(game+0x8fef50);
    enum_value = (void *)(game+0x3429f0);
    response.model = (void *)(game+0x8fa2d0);
    response.describe = (void *)(game+0x91eed0);
    response.create = (void *)(game+0x91fde0);
    response.finish = (void *)(game+0x91e5a0);
    response.part = (void *)(game+0x930740);
    response.init = (void *)(game+0x8fdfe0);
    response.enqueue = (void *)(game+0x930800);
    response.message = (void *)(game+0x94b880);
    response.release = (void *)(game+0x2084c0);
    response.clear = (void *)(game+0x11e570);
    recoil.refresh = (void *)(game+0x10a4a30);
    recoil.locate = (void *)(game+0x1eca80);
    recoil.series = (void *)(game+0x10a48a0);
    recoil.answers = (void *)(game+0x10aa890);
    grant_reward = (void *)(game+0xffdf60);
    freeze.begin = (void *)(game+0xd95550);
    freeze.end = (void *)(game+0xd95740);
    effects.new_shake = (void *)(game+0x301ff0);
    effects.start_shake = (void *)(game+0x302340);
    effects.scale_shake = (void *)(game+0x3022c0);
    effects.free_shake = (void *)(game+0x302860);
    effects.create = (void *)(game+0x142a420);
    effects.emit = (void *)(game+0x45e4f0);
    effects.play = (void *)(game+0x145ca20);
    effects.stop = (void *)(game+0x1292630);
    effects.model = (void *)(game+0x2dddf0);
    effects.move = (void *)(game+0x6fbf50);
    effects.add = (void *)(game+0x6179e0);
    effects.remove = (void *)(game+0x617e30);
    if (!compatible()) {
        report("Skipped. Unexpected Steam code or hook conflict. Check for Cliff Route Prototype.\r\n");
        return;
    }
    if (MH_Initialize() != MH_OK) {
        report("Skipped. Could not initialise hooks.\r\n");
        return;
    }
    if (!create_hooks() || MH_EnableHook(MH_ALL_HOOKS) != MH_OK ||
        (walking_velocity_needed() && !install_velocity())) {
        MH_Uninitialize();
        report("Skipped. Failed to install the selected combat hooks.\r\n");
        return;
    }
    if (cfg.hit_stop>0 && parry_feedback()) freeze.timer=CreateThreadpoolTimer(freeze_over,NULL,NULL);
    char status[2560];
    snprintf(status,sizeof status,"Fluid Melee Combat 0.20.0 ready. Preset %ls\r\n"
             "Parry impact: body %.0f%% for %.0f ms, pushback %.2f m over %.0f ms, freeze %.0f ms, camera kick %.0f%%, valor %.0f\r\n"
             "Parry same-chain protection %.0f ms, AI breather %d, hold guard %d, guard cost %g%% of severity\r\n"
             "Parry success cooldown %.0f ms, spear cancel %d, follow-up trace %.0f ms, pause %.0f ms\r\n"
             "Parry directional %.0f%%, tilt %.0f degrees, flash spread %.0f%%, heavy compression +%.0f%%\r\n"
             "Parry step %.2f m over %.0f ms, arm %.0f%%, torso %.0f%%, pulse %.0f%%, recoil %.2f m\r\n"
             "Parry footwork %.0f%%, walking floor grace %.0f ms, wing collapse %.0f ms\r\n"
             "Landing cancel %d after %.0f ms, upright Shieldwing %d (%.2f m, %.0f ms on success)\r\n"
             "Early get-up %d, minimum continuous floor contact %.0f ms\r\n"
             "Extra roll protection %.0f ms, air dodge %d (%.2f m total over %.0f ms), direct ground exit %d\r\n"
             "Parry animation %d, motion %ls, raise %.0f ms, blend %.0f ms, deflect %.0f ms, lower %.0f ms\r\n"
             "Parry sparks %d, impact flash %d, impact sound %d, retry %.0f ms\r\n"
             "Reserve %d, unlimited %d, extended %d, recovery %d, cancels %d, impact %d, handling %d, redirect %d\r\n"
             "Spear x%.3f, hold %.0f ms, knockdown cap %.0f ms, get-up %.0f/%.0f ms, wind-up %d (%.0f ms), "
             "miss/heavy/power %.0f/%.0f/%.0f ms\r\n"
             "Mid-swing %d, ground dodge %d (%.0f ms), request pulse %.0f ms, roll ramp %.0f ms, taper %.0f ms\r\n"
             "Attack playback x%.3f, direct roll %d, catch-up %.0f%% up to %.1f m/s, ease %.0f ms\r\n"
             "Parry %d, key %s, pad %s, %.0f/%.0f ms, arc %.0f degrees, stagger %.0f, counter x%.2f for %.0f ms\r\n"
             "Controller combination window %.0f ms, vibration %.0f%%\r\n",
             preset,cfg.reaction*100,cfg.reaction_time*1000,cfg.shove,cfg.shove_time*1000,
             cfg.hit_stop*1000,cfg.kick*100,cfg.valor,cfg.follow*1000,cfg.breather,cfg.hold_guard,cfg.guard_cost_percent,
             cfg.success_cooldown*1000,cfg.cancel_on_attack,cfg.trace_after*1000,cfg.hit_pause*1000,
             cfg.direction*100,cfg.tilt*57.29578f,cfg.flash_spread*100,cfg.heavy_recoil*100,
             cfg.step_distance,cfg.step_time*1000,cfg.arm_drive*100,cfg.torso_drive*100,
             cfg.pulse_scale*100,cfg.recoil,cfg.footwork*100,cfg.floor_grace*1000,cfg.shield_collapse*1000,
             cfg.slam,cfg.slam_delay*1000,cfg.shield,cfg.shield_width,cfg.shield_impact*1000,
             cfg.early_getup,cfg.floor_minimum*1000,
             cfg.protection*1000,cfg.air_dodge,cfg.air_distance,cfg.air_time*1000,cfg.ground_exit,
             cfg.parry_pose,motion_names[cfg.motion],cfg.pose_rise*1000,cfg.pose_blend*1000,cfg.pose_impact*1000,cfg.pose_fade*1000,
             cfg.feedback,cfg.burst,cfg.impact_sound,cfg.cue_retry*1000,
             cfg.reserve,cfg.unlimited,cfg.extended,cfg.recovery,cfg.cancels,cfg.impact,cfg.handling,cfg.redirect,
             cfg.damage ? cfg.multiplier : 1.f,cfg.hold*1000,cfg.shorter ? cfg.down_limit*1000 : 0.f,
             cfg.stand*1000,cfg.long_stand*1000,cfg.windup,cfg.startup*1000,cfg.miss*1000,cfg.heavy*1000,cfg.power*1000,
             cfg.active_hits,cfg.ground_dodge,cfg.ground_delay*1000,cfg.pulse*1000,cfg.ramp*1000,cfg.taper*1000,
             cfg.playback,cfg.direct_roll,cfg.catchup*100,cfg.catchup_speed,cfg.ease*1000,
             cfg.parry,cfg.key.label,cfg.pad.label,cfg.window*1000,cfg.cooldown*1000,cfg.arc,cfg.severity,
             cfg.counter,cfg.counter_time*1000,cfg.combo_window*1000,cfg.rumble*100);
    report(status);
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
