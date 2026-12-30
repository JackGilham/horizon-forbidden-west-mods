Fluid Melee Combat 0.20.0 | Playtest
Horizon Forbidden West Complete Edition for Windows | Steam 1.5.80.0

Install Horizon Forbidden West Native Loader, then import this ZIP into Vortex,
enable it and deploy with the game closed. For manual installation copy the
plugins folder beside HorizonForbiddenWest.exe. Remove the DLL and INI or
disable the mod in Vortex and redeploy to uninstall.
https://www.nexusmods.com/horizonforbiddenwest/mods/223

Replace the previous version and use the included INI for the new defaults.
Tap Caps Lock just before impact to parry. Hold it early to guard, then
release to lower the shield. Both work from any angle. Try a single
Burrower first. Watch and listen for three different outcomes.
On a controller press RB and RT together, or use a back button. See Controller.

Parry       The game freezes for an instant, the camera kicks and the wing
            flares outward with a blue flash and electrical sound. Aloy turns
            to the attacker and is thrown back about a metre and a half.
            You earn valor and a spear counter and spend no shield stamina.
Block       The wing compresses with a shield impact and returns to guard.
            The hit spends shield stamina.
Break       The wing drops immediately with a separate effect and sound.
            Release the button. A fresh timed parry still works when empty.
            Trying to hold a guard on empty gives the same effect and sound.

If you hold the button, the guard comes up as soon as it can. Holding through
a cooldown, a roll or a stagger now works without another press.

Controller

Tap to parry and hold to guard, the same as Caps Lock. Parry=Auto under
[Controller] picks the button:

Back button   Used when a button is assigned to the game's Walk action in
              Steam. The game leaves Walk unused on controllers, so nothing
              is lost. In Steam open the controller layout for Horizon, pick
              your back button (L4, R4 or a paddle) and choose Walk from the
              game's own actions. You can do this while playing.
RB+RT         Used when nothing is assigned to Walk. Press the right bumper
              and right trigger together, within 80 ms of each other.

Some pads do not send their extra buttons to the PC, so Steam never sees a
press. Many of those can copy other buttons onto the extra one. Set yours to
press RB and RT together and it becomes a parry button with no Steam setup.

To choose your own, set Parry to one button or join two or three with +, such
as LB+RB or RightStick. The INI lists the names. Unbound turns it off. RB+RT
follows a layout you have changed in Steam. On other pads the names mean the
physical buttons.

RB and RT keep their normal attacks when pressed separately, while aiming, in
the weapon wheel, in menus and when Aloy is not on foot. If the first button
starts an attack just before the second lands, the parry cuts it.

The pad pulses sharply on a parry, softly on a block and heavily when the
guard breaks. This follows the game's vibration setting. Set Rumble=Off or
lower RumblePercent to change it.

Start with Fluid. Tap dodge for the usual roll or hold for extra distance.
Try one sideways dodge mid-swing or about a quarter of a second after landing
flat on the ground. An accepted dodge interrupts the spear immediately. You
lose any remaining strikes and the queued follow-up, even if the game then
fails to play the roll. A rejected request leaves the attack alone.

Edit plugins\FluidMeleeCombat.ini and restart the game between tests.
Preset names and feature overrides are case-insensitive.

Vanilla       Bypass the entire plugin, including overrides.
Dodge         Three funded rolls at base, quicker recharge and cooldown.
Recovery      Shorter timed knockdowns and earlier defensive input.
Responsive    Dodge plus Recovery.
Fluid         Responsive plus long rolls, air dodge, spear tuning, cancels and parry.
HZDFreedom    Fluid with zero dodge cost.

Each feature accepts Auto, On or Off. Auto follows the preset. Use the default
INI as a starting point. An unknown preset or missing INI disables the mod.
Changes are in memory only. Back up custom INI edits before updating in Vortex.

Dodge

DodgeReserve sets starting and maximum dodge stamina to 150. Each roll costs
50. Recharge waits 350 ms after the dodge tag and exhaustion cooldown is
250 ms. Evader still adds its stock capacity. Its displayed counts assume the
original base. UnlimitedDodges makes that bonus redundant. The game may still
play a stumble when a roll is attempted on empty.

ExtendedRoll counts continuous hold time while the roll is active. A buffered
press can therefore take longer than HoldMs (250 ms) from the button press.
The first 250 ms stay unchanged. After that, the boost rises over RampMs
(60 ms) and fades over TaperMs (420 ms). A continuous hold reaches peak
boost around 310 ms and returns to normal speed by 730 ms, or sooner if
the roll ends. Releasing after the threshold lets the taper finish.

ExtraTravelPercent sets the base boost (50 percent). At the threshold,
the mod estimates how much extra speed would recover the first part of the
roll over CatchUpEaseMs (100 ms). The additional boost is capped at both
CatchUpPercent (75 percent of current speed) and CatchUpSpeed (6 m/s).
The boost can only decrease after the peak. No missing distance carries
over to the end of the roll. Fast rolls can finish a little shorter than
in 0.4.0. Vertical movement and gravity stay native.

ExtraInvulnerabilityMs arms at the boost and adds up to 175 ms after the game's
Invulnerable event ends. If the event has just ended when the hold qualifies,
the extra time starts with the boost. A short tap gets no extra protection.
The extension only covers direct incoming attacks with an external source,
including weapon hits, melee and explosions. Ongoing damage, falls, forced
damage, kills and scripted interactions keep their rules. The extension
ends with the roll. The timer uses elapsed game time at each damage check.
Frame rate can affect when the game samples a press or detects an event.
Set ExtraInvulnerabilityMs to 100 for the 0.17.0 timing or 0 to disable
the extension. An older INI with an explicit value keeps that value.

Use the included INI for the new timing. To compare with 0.4.0, set
TaperMs=0 and RampMs=90. To approximate 0.3.0, also set CatchUpPercent=0
and change RampMs to 180.

RequestPulseMs keeps an accepted spear or knockdown dodge visible to the
animation system for up to 160 ms by extending the existing request once.
This gives the roll time to start as the previous action ends. Set it to 0
to keep the game's original timing. It never submits a second dodge.

Air dodge

During an ordinary jump or fall, steer and tap your existing dodge button.
One burst per landing targets 2.4 m over 200 ms in the initial direction.
That is 20% beyond the estimated 2 m forward dash in 0.7.0. The old dash
added 1.5 m to normal air movement, so its total depended on jump speed.
DistanceMetres now sets total horizontal travel for the burst. A running
start gives the same target forward, backward, sideways or diagonally.

Normal air movement resumes when the burst ends. Compare the burst itself
because the rest of the jump can still carry Aloy farther. Early landings
and collisions can shorten the burst. It gives no invulnerability and
leaves vertical speed and gravity alone. A neutral tap preserves the dash.
Neutral and repeated airborne taps do not queue a ground roll.
Tune DistanceMetres, DurationMs and DeadzonePercent under [AirDodge].
Use AirDodge=Off under [Features] to restore normal airborne input.

Recovery

ShorterKnockdowns caps the remaining positive countdown on Aloy's two known
knockdown entries at MaxKnockdownMs (550 ms). This works without pressing
dodge. Auto follows ActiveRecovery. Set it to Off to restore stock timers.
The cap applies to each timed entry. Falling, animation transitions, repeat
hits, pins and scripted reactions can still keep Aloy down longer.

EarlyGetUp starts the game's normal stand-up from the grounded impact
animation once the timed entry has cleared, the game permits release and
Aloy has been continuously grounded for MinimumFloorMs (250 ms). These
clocks run together. She still has to land and play the stand-up motion.
No button press is needed. A bounce restarts the floor timer and cancels
eligibility from a previous dodge press. Use a fresh tap after landing.
EarlyGetUp requires ActiveRecovery and defaults to following
ShorterKnockdowns. EarlyGetUp=Off restores the 0.7.0 animation timing.

With ActiveRecovery and GroundDodge, press dodge after contact with the
ground. The window opens after GroundedDelayMs (180 ms) of continuous contact
with the knockdown animation active. Losing contact restarts the delay. A
press before landing cannot open this window. Grabs and pins retain the
game's release checks. Only a recognised timed knockdown can be ended early.
If the timer is already gone, the mod can still request a roll while down.
DirectGroundRoll opens the game's existing return to normal movement only
for a live, accepted ground roll after the timed entry has cleared. This
lets the roll compete with the remaining floor animation. Disable just
DirectGroundRoll to compare the same 550 and 180 ms timings with 0.6.0.
Set GroundDodge=Off to keep just the get-up and stagger exits.

ActiveRecovery also covers GettingUp and identified human or machine melee
staggers. FreshInputMs allows the first 250 ms of a press to open an earlier
exit during hit reactions or attacks. Status and exhaustion checks still apply.

The percentage settings use estimated animation lengths. The defaults open
the dodge window 180 ms into GettingUp, or 240 ms into GettingUp after a
prolonged knockdown (ProlongedAfterMs defaults to 900 ms). Stagger targets are
300 ms for ordinary hits, 480 ms for heavier hits and 600 ms for knockback.
A shorter stock reaction can finish first. Some throws and scripted reactions
use different game states and will keep their original behaviour.

Spear

AttackSpeed advances grounded spear strikes and their animation events by
SpeedBonusPercent (15 percent by default). A 500 ms swing at 1.15x takes
about 435 ms of playback. Hit pause and input delays still take game time.
Pause combos may need a slightly earlier follow-up. Power Attacks speed up
on release. Charging, aerial and mounted attacks, contextual takedowns,
ordinary movement, enemy animations and dodge timing retain their own clocks.
Set AttackSpeed=Off or SpeedBonusPercent=0 to compare stock playback.

SpearDamage raises the base health damage of direct player spear hits by
BaseDamageBonusPercent (50 by default), before perks and other modifiers.
Light, heavy and Power Attack bases go from 17, 31 and 54 to 25.5, 46.5
and 81 respectively. Matching damage caps scale with the same multiplier.
Shared hits receive the bonus once. This leaves tear, impact severity,
guard break, Resonator effects, Silent Strike and Critical Strike unchanged.
Armour, target part, bonuses, difficulty and rounding still affect the result.

LightImpact reduces a 200 ms machine hit pause to 100 ms on matched light
strikes. Heavy, Power, human and zero-pause hits retain their original pauses.
LightHandling changes turn speed from 180 to 300 degrees per second and
target acquisition from 5.5 to 6. DirectionalSwitch removes previous-target
bonuses when you aim a light attack with movement input. Neutral chains keep
their guidance. Reach and heavy attack targeting stay unchanged.

AttackCancels covers recognised grounded swings and spear charges. Press dodge
during wind-up, during a hit, between hits or during recovery. The game must
accept the dodge before the mod interrupts the attack. Hits that already
landed keep their damage. Cancelling a held Power Attack loses the charge.
Airborne, mounted, takedown and unrecognised attacks keep their own rules.

For light, heavy, heavy, tap dodge as soon as the diving heavy lands.
SlamRecovery requires AttackCancels and a fresh press on the floor. The
launch and descent keep their normal timing. An accepted landing cancel
forfeits the rest of the slam, including any contacts still pending in the
first 234 ms. ActiveHitCancels=Off protects that damage window. To add a
delay set SlamDelayMs under [Dodge] from 0 to 700. SlamRecovery=Off leaves
this landing to the game.

DirectRollCancel opens the timing window for the game's normal transition
from a spear combo to a roll. This only applies while an accepted dodge
request is live. It keeps the 100 ms blend, direction, stamina and combo
checks. With DirectRollCancel=Off you can test the 0.3.0 approach, which
interrupts the weapon but can leave Aloy playing the rest of the swing.

WindupCancels and ActiveHitCancels each require AttackCancels. Turn off the
former to disable early wind-up exits or the latter to protect active hits
and the gaps before secondary hits. WindupDelayMs and MissRecoveryMs default
to 0. HeavyCutPercent defaults to 100, removing the extra recovery wait for
heavy swings, finishers and Power Attacks. For the 0.2.0 timing limits, turn
ActiveHitCancels off and use 50, 100 and 70 respectively. Cancellation still
happens on acceptance. The mod leaves the game's hit pause in place except
for the LightImpact adjustment above.

Parry

The first 350 ms are the timed parry window, even on a quick tap.
FrontArcDegrees (360) covers physical melee from all directions for
both a timed parry and a held guard. The shield stays on the arm and
the player controls facing. Set 180 for the previous front half-circle.
Restricted arcs check the attacker's position at contact.
CooldownMs (1000) starts at the accepted
press and includes the window. Holding never repeats a timed parry.
On success, a fresh press is available after SuccessCooldownMs (300) from
contact or when the normal cooldown ends, whichever comes first. An early
repeat skips the forward step and footwork. A miss or cancelled guard
starts the normal wait again from that press. SuccessCooldownMs=0 restores
the previous timing. A second deflection renews one counter without stacking.

Keep the same button down to guard. Ordinary blocking starts when the
timed window runs out or as soon as a timed parry succeeds. Release to
stop guarding. Roll or start a spear attack to leave the guard and act
immediately.

A press during the cooldown, a roll or a hit reaction never opens a timed
window. Keep holding and an ordinary guard rises as soon as Aloy is free.
It waits for a spear swing or charge to finish, spends stamina on each hit
and leaves the timed cooldown alone. A guard interrupted by a roll or a hit
reaction returns the same way. After a break, an empty reserve or a spear
attack from guard, release the button and press again.

The shield settles to 80 percent width after the timed window.
Only a timed parry earns the electrical flash, freeze, camera kick, valor,
enemy reaction and counter bonus. A block preserves any unspent counter
on its original target. AIBreather asks the game's AI to ease pressure
on a timed win. The game decides when the request can take effect and
when to end it. Other enemies can still attack.

Holding costs nothing until contact. Ordinary blocks use Aloy's separate
60-point shield reserve. GuardCostPercent (30) sets the percentage of
impact severity spent before stamina modifiers. A severity-150 hit costs
45 and leaves 15 from full. Set 40 for the previous balance.
The game handles recharge, normally
after 4 seconds with stamina left or 8 seconds when empty. The normal
weapon and dodge reserves are separate. There is no shield meter.

The shield must have more stamina than the hit costs. Two severity-100
blows in quick succession cost 30 each. The first is absorbed. The second
empties the reserve and breaks the guard. On a break the mod passes
60 percent of a simple physical damage amount to the game. Hits with
their own damage curve, script or special value keep their original
calculation. Armour, difficulty and other effects still matter.
An empty or unavailable reserve prevents ordinary guarding. Holding on an
empty reserve drops the wing with the break effect and sound. Timed parries
stay available and free even when the shield is exhausted.

For tap-only play set HoldGuard=Off. For the previous timing also set
WindowMs=220, FollowThroughMs=100 and AIBreather=Off. An older INI
without HoldGuard keeps tap-only controls. Use the new INI for this test.

On foot, an accepted press interrupts a recognised grounded spear swing
even if the parry misses. Hits already dealt stay dealt. InterruptSwing=Off
keeps the spear going. ExitWindowMs lets that interrupted swing take either
normal return to standing or moving for 120 ms. The game checks the other
transition conditions. Starting a new spear action closes the unused guard
along with the shield. CancelOnSpearAttack=Off allows the timed attempt
to overlap the next spear action. A sustained guard still yields to it.
After a successful block you can still attack immediately, roll or move.

An accepted parry adds a short forward step along Aloy's facing. StepMetres
(0.25) is the extra travel on clear ground over StepMs (150). A successful
block plants her immediately. Contact early in the step shortens the travel.
Steering, normal movement and collision checks still apply. A dodge, a new
spear attack, loss of floor contact or a hit reaction stops the step.
Shortening WindowMs below StepMs trims the time and distance proportionally.
StepMetres=0 disables just the step. Animation=Off leaves the step enabled.

From rest, Aloy lifts the left knee, plants the lead boot, then brings
the rear foot forward. FootworkPercent (100) blends these rotations into
the standing pose. Set it to 0 to keep the same travel without the leg
motion. Starting to walk hands the legs back to the game for that attempt.
Footwork follows the requested travel. A wall or slope can reduce the actual
distance and the game can still adjust where the boots touch the ground.

FloorGraceMs (70) keeps an open guard active for up to 70 ms after the
last grounded sample while Aloy remains in the walking state. Set it to 0
for the strict check from 0.12.0. A brief gap keeps the current parry
or held block without extending the timer. A new press always needs floor
contact. Added travel stops at the first lost sample and never resumes
on the same attempt. A lost guard lowers from its current height.
A roll or hit reaction takes priority.

ShieldMotion selects the upper-body animation. Restart after changing it.

Blast     Default. The game's shield blast hold blends into its matching
          loop over 100 ms, starting half a second after the press. The
          loop repeats about every 3.34 seconds. A tap can finish earlier.
Idle      The beam shield raise blends into a 15.65 second standing idle.
Orb       The first part of the orb hold leads into the same standing idle.
Classic   The 0.14.0 arm drive over a short beam raise and frontal block.

Blast uses two clips linked in the game's weapon animations. Using them
for guard is experimental. Idle and Orb are combinations made for this
test. The mod reads the clips from the game and blends selected upper-body
rotations. No weapon, attack event or Valor Surge activates. Movement and
turning stay under your control. The short step from rest still uses the
leg adjustments above. The weapon draw and full turns are left out.

With Blast, Idle or Orb, the game supplies the arm motion during the raise
and hold. On contact, the spine and elbow take most of the frontal block
reaction so the shield stays supported. While you hold, the loop keeps
its place through hits. ArmDrivePercent (95) and TorsoDrivePercent (100)
adjust directional and heavy hits, and the full drive in Classic. Both
can be set to zero. A missing clip can use the Classic raise or bracing
as a fallback. These changes leave the guard and stamina rules alone.

RaiseMs (110) eases into the guard. A hit starts a 45 ms transition
to the block (BlockBlendMs) within the 300 ms deflection (DeflectMs).
The clips blend before the upper-body mask is applied. LowerMs (180)
eases the arm down after a miss or a block. AnimationPercent (90) sets
the strength. These visual settings leave the parry window unchanged.
Animation=Off disables these poses. The animation yields to a new spear
attack, a roll or a hit reaction, handing the arm back over 100 ms. A second
press or a second hit continues from the current arm position and wing width.
The game can still adjust the final pose.

On a timed parry Aloy plays the game's own shield stagger with her whole
body, from the feet to the head, over ReactionMs (650). She faces the
attacker as she does it, then turns back. ReactionPercent (100) sets the
strength from 0 to 150. Below 100 it blends with her normal movement. Above
100, and against heavyweights, she sinks and leans further. If the animation
is unavailable she sinks at the knees and throws the shield arm wide instead,
as in 0.19.0. An ordinary block only braces.

PushbackMetres (1.4) is how far a timed parry drives her, straight away from
the attacker, over PushbackMs (550). It starts fast and eases out, and uses
the game's normal movement and collision. Steering fades out on the hit and
returns as the push ends. Heavyweights push up to 45 percent further. A roll,
a spear attack or a hit reaction ends it at once. It pauses while she is off
the ground. Ordinary blocks never push her.

HitStopMs (140) freezes the game almost completely at the moment of contact,
then eases it back to full speed. This is the game's own slow motion.
CameraKickPercent (100) sets the camera shake on the same moment.

ValorPoints (8) is the valor you earn for a timed parry. The game shows it
in its own valor message, labelled Parry. ValorText changes the label. It
adds nothing while a Valor Surge is active, when the gauge is full or for an
enemy with no size of its own. Set ValorPoints=0 for no valor or message.

You can roll, attack or move throughout. The motion hands over from wherever
it has reached. For the 0.19.0 parry set PushbackMetres=0.35, PushbackMs=280,
HitStopMs=0, CameraKickPercent=0, ValorPoints=0 and ShieldImpactMs=300. The
new whole-body stagger has no 0.19.0 setting.

On contact the left arm can reach across the chest for a strike on the
right, open out on the left, or pitch up or down with the hit height.
The torso shares the turn. DirectionalBlockPercent (100) controls this
response and the wing's tilt. ShieldTiltDegrees (18) caps the tilt.
If the world contact is missing or implausible, the attacker bearing
provides the side and the arm stays at the usual height. Without a bearing
the arm can still brace centrally with all-direction defence enabled.

On a timed win ImpactPauseMs (45) requests a native animation pause on the attacker
and holds the peak brace and shield recoil. The game clock, Aloy's base
movement and the parry and counter deadlines continue normally. The
game may override the attacker's animation timing. HeavyCompressionPercent
(45) adds recoil, elbow flexion, body reaction and pushback on a confirmed
heavyweight.
Unknown sizes keep the standard motion and never receive a stagger request.

ShieldwingModel unfolds the upright wing with the arm over RaiseMs.
A timed parry brings it to full width immediately. It follows her
left forearm and turns into the blow. On a timed parry it faces the
attacker at once, even from behind. If her arm
pose is unavailable it uses a fixed position relative to her torso.
ShieldWidthMetres (2.24) controls its width. The full wing can cover an
attacker. On a tap it retracts over ShieldCollapseMs (100) when the window
ends or after ShieldImpactMs (450) from a successful hit. Holding keeps
the wing visible until release, interruption or guard break. A roll, new attack
or hit reaction can hide it earlier. The impact hold and retraction are
visual only. Set ShieldwingModel=Off to compare with the smaller effects.

On a timed parry, ShieldPulsePercent (12) expands the wing from its centre.
A held block compresses it at 65 percent of that strength. Both move
back toward the arm with ShieldRecoilMetres (0.08). Both peak after
ImpactRiseMs (40), hold for ImpactPauseMs and settle over ImpactSettleMs
(120) within the existing visual lifetime. This moves only the wing and
never extends the timed window. A follow-up attack can start at once.

An accepted attempt gives a brief spray of Shieldwing sparks by the raised
arm. ShieldwingEffect and ShieldwingMs (180) control it. A successful
parry adds the blue flash and sound from the game's electrical spear
canister impact. If contact happens before the first sparks, the flash
takes priority. There is no Shock damage, elemental buildup or ammo cost.
The glider and Overshield stay inactive.

An ordinary block uses the game's shield hit particles and KnightShieldImpact
sound. A break removes the wing immediately and uses separate particles at
its last visible position with BlockMeleeBroken. The break effect lasts
up to 550 ms. If the shield particles are unavailable the mod tries the
Shieldwing sparks. Missing audio is skipped. These effects use resources
already loaded by the game. No game assets are included in the mod.
If two attacks connect on the same game tick, a break takes priority.
Otherwise a timed parry takes priority over a simultaneous ordinary
block. The second attack still costs shield stamina.

ShieldwingEffect controls the raise, block and break particles. ImpactFlash
controls the timed flash. ImpactSound controls all three impact sounds
through the game mixer. EffectHeight, EffectForward and
EffectLeft position the sparks and the fallback flash relative to Aloy.
They also adjust the shield relative to the forearm or torso. When the
wing is visible, the flash starts at the projected contact, constrained
to the inside of the tilted face. FlashSpreadPercent (100) scales this
offset from the centre. FlashForwardMetres (0.10) moves it along the
face normal. The mod
retires the flash after at most ImpactLifetimeMs (1000) of game time.
CueRetryMs (100) gives unavailable effects or sound a brief chance to
start. Retries never extend the parry window or repeat a delivered cue.

The parry skips physical human or machine melee damage and its hit reaction,
including heavy blows. FollowThroughMs covers repeat physical contacts from
the same attacker and attack chain for 350 ms after a parry or block. The
last four contacts are remembered, including across a fresh press. A new
attack is checked separately. Elemental damage, explosions, projectiles, grabs, pins
and scripted effects keep their own rules. Rolling, being down, staggering,
climbing, riding and airborne movement prevent a new parry.

Humans and light or medium machines get a zero-damage melee reaction request
using the game's shield retaliation path. The mod aims it at a body part that
has a visible stagger and makes it just strong enough to trigger one.
StaggerSeverity (75) scales that force. The game still decides whether the
enemy can stagger. Heavyweight and unclassified machines
get no such request. A follow-up spear attack can still stagger normally.

Within 1.2 seconds, hit the attacker with the spear for a 50 percent bonus
to the first unblocked direct damage contact. A miss, a blocked strike or
hitting someone else leaves the bonus available until time runs out.
A new success replaces the previous target. The bonus multiplies the
configured base damage before other game modifiers and combo caps. A light
opener goes from 17 to 25.5 with Fluid and to 38.25 on a counter, before
armour, difficulty and rounding. Takedowns and Resonator explosions get
no bonus. Bonus damage never changes tear or severity.

To compare with 0.5.0, set Parry=Off under [Features] and restart. To change
the input, use Parry under [Keyboard] or [Controller]. Try a letter,
F1 to F12, Space or LAlt. Unbound disables that device. Use a free key since
its normal game action is still available. The Controller section above covers
pads. All other values are under [Parry].

Parry playtest

Use one enemy at a time on open, level ground. Keep armour and difficulty
fixed. Start with the same attack at the same distance on each run.

Shield animation test

1. Tap once from rest. Then hold for five seconds. Watch the left elbow,
   the hand behind the wing and the change into a moving guard. Look for
   a jump around half a second in or when the loop repeats near 3.84 s.
2. Walk and turn while holding. Check for the wing covering Aloy's face,
   passing through her body or drifting away from her forearm. Release
   while moving. Try rolling and starting a spear attack from guard.
3. Take a frontal hit and keep holding. Check for a short brace followed
   by a smooth return to guard. Repeat with a timed tap and a counter.
4. If useful, compare ShieldMotion=Classic or ShieldMotion=Idle. Save the
   log before restarting. Idle and Orb take about 16 seconds to repeat.

Parry reaction test

Use the INI from this version. An older one keeps its weaker values.

1. Parry a Burrower bite from the front without touching the stick. Look
   for a short freeze, a camera kick and Aloy thrown back a metre and a half
   in a full stagger. The Burrower should flinch.
2. Look for a Parry valor message, like the one for a hit, and a small rise
   in the gauge.
   Try a human too. End any Valor Surge first.
3. Parry from her left, right and behind. She should turn to the attacker
   and be driven away from it. Repeat while walking and sprinting.
4. Parry, then roll or attack at once. Neither should feel delayed. Watch
   for a jump as the new move takes over.
5. Parry on a slope, against a wall and near a ledge.
6. If it is too strong or too soft, change HitStopMs and PushbackMetres
   first, then CameraKickPercent. Restart after each change.

Guard and parry test

1. Face a Burrower and hold Caps Lock a full second before its bite.
   Look for the wing settling, then compressing with a shield impact.
   Stay on the button for the next bite. Expect no blue counter flash.
2. Let go. The wing should fold away. Try another hold and roll out
   of it or start a spear attack. There should be no extra lunge.
3. Tap just before the bite. Look for the bright impact and try a light
   spear counter. Then try a timed parry and keep holding through a
   different follow-up. The second blow should spend shield stamina.
4. Hold through repeated attacks until the guard breaks. Check for a
   distinct sound and a burst where the wing drops. It should stay down
   while held. Try a fresh timed parry while empty. Then hold on empty
   and check for the break effect when the timed window ends.
   Let the reserve recover before comparing another sustained guard.
5. Repeat the tap and hold with your back turned. Both should work
   without turning you around. Try a human and a larger machine too.
6. Miss a parry on purpose, then press again at once and keep holding.
   The guard should rise by itself and block at a stamina cost. Repeat by
   pressing during a roll and holding through the end of it.
7. Parry, then press again about a third of a second later. Take two hits
   close together on a held guard. Roll and attack from guard. Watch for
   the arm or wing snapping between positions in each case.
   Keep the log from this run before restarting.

Directional A/B test

A. Use the included defaults. Face a single melee fighter and sidestep
   so a swing reaches the left, centre and right of Aloy's guard. Watch
   her left elbow, shoulder, shield angle and the flash. Repeat against
   a low Burrower bite and a higher Thunderjaw strike. Try to roll or
   counter as the blow lands.
B. Set DirectionalBlockPercent=0, FlashSpreadPercent=0 and
   HeavyCompressionPercent=0, then restart. Repeat the same attacks.
   These changes isolate direction and compression from timing.
C. Restore the defaults, set only ImpactPauseMs=0 and restart. Try the
   same multi-hit attack. Save each log before restarting and compare
   follow-up contacts with the same chain around 350 ms.

On a successful timed parry, release and tap again about a third of a second
after contact. Expect a second raise without another lunge. Miss on
purpose and try the same timing. That second press should not open a timed
window. Holding it should raise an ordinary guard.

First tap the parry key while standing still beside a ground marker.
Watch from the left side, then from behind. Look for the wing following
the arm, the left boot landing first and the rear boot catching up.
Compare with FootworkPercent=0 to isolate the leg motion. To remove the
whole forward step and keep the upper body moving, set StepMetres=0.
Repeat while turning and moving. A miss should have no impact sound
or bright flash. Hold the button and check for no repeat.
Mouse 4 stays available for attacks. Windows still toggles Caps Lock normally.

1. Face an Acid Canister Burrower and tap as its bite is about to land.
   Check for a firm block, a pulse and flash on the wing, and one sharp
   impact sound. Try an immediate counter or dodge on another block. Watch
   Aloy's health and whether she reels. Try again with
   your back turned, then hold the button well before the bite.
2. Repeat on an Acid Bristleback and a Thunderjaw. Use direct contact,
   away from area attacks. Look for a stagger on the Bristleback. Check
   the Thunderjaw resumes its attack after the brief pause without a
   forced stagger. Try human melee too.
3. Start a heavy spear swing and tap parry before it lands. Look for
   a clean return to movement and no remaining damage from that swing.
4. Compare a single light opener on the same body part immediately after
   a parry and after waiting two seconds. Try a second hit, and check the
   first-hit bonus only applies once. Avoid critical hits and weak points.
5. Check that the sparks end promptly, including after reloading the save.
6. Once the game has finished saving, try Alt+F4 after a successful parry.
   If the crash reporter appears, keep the log before restarting. Compare
   with ShieldwingEffect=Off and ImpactFlash=Off together. This keeps the
   upright model and sound while disabling the particle effects.

Other playtests

Start on flat ground with a full dodge reserve. Leave the game difficulty,
equipment, Evader, Ghost Progression ranks and save fixed.

1. Swing a heavy attack into empty space and tap sideways dodge once during
   wind-up. Repeat mid-swing. Look for the actual roll before the swing ends.
   Against one machine, cancel a multi-hit combo after the first hit and
   check for stray hits. Try a charged spear and check the Resonator.
   Then use light, heavy, heavy. Try a fresh sideways dodge at touchdown
   and again on a separate slam about a third of a second after touchdown.
   Compare both with SlamRecovery=Off. An airborne tap can still air dodge.
2. Compare three light attacks, a pause combo and a released Power Attack
   with AttackSpeed=Auto and Off. Use a fresh machine at the same distance.
   Watch for whiffs, a shorter lunge or a follow-up that fails to connect.
3. On level ground, roll from the same landmark with a tap, a short hold
   and a full hold. Repeat at a sprint. Check the distance and whether the
   extra speed fades smoothly into the end of the animation.
4. Jump from the same mark with the camera fixed. Tap dodge near the apex
   while steering forward, then repeat backward, sideways and diagonally.
   Compare the first 200 ms (12 frames at 60 fps). Repeat with a running
   start. Try a neutral tap, then a directional tap in the same jump.
   Only the directional tap should spend the dash. Check for a landing roll.
5. Take one clear knockdown on flat ground. First wait without input, then
   repeat and tap sideways dodge about 200 ms after the last bounce.
   Check for an actual roll before the normal stand-up. Avoid grabs or pins.
6. Compare a late incoming swipe on a held roll with ExtraInvulnerabilityMs
   at 175 and 100. Look for the protection and prevented-attack log entries.

Diagnostics

%TEMP%\HFW-FluidMeleeCombat.log is replaced on startup. With Diagnostics=On,
look for "hold guard 1", "guard cost 30%" and "arc 360 degrees" near
the top. "held block" and "guard broken"
report the incoming severity, adjusted cost and reserve before the hit.
The hook sees the melee damage row before a later script can adjust it.
"guard raised from a hold" marks a guard that waited for a cooldown, roll
or stagger to end. "guard empty" and "hold refused, guard empty" mean the
reserve has not recovered. An unavailable shield
component leaves timed parries working. The AI breather entry confirms
the request only. Watch nearby enemies to judge the result.

With diagnostics enabled,
local input, a detected parry button, an open window, an interruption,
each native pose blend, an accepted human or machine contact,
emitted particles, requested sound, requested or withheld stagger and
counter each get a separate line once per launch. An audio request cannot
confirm whether the sound was audible. Check particles and reactions on
screen. Look for KnightShieldImpact on a block and BlockMeleeBroken
on a break. A feedback expiry lists the cues that could not start.
The first 4096 detailed events distinguish accepted and rejected presses,
cancellations, releases, stale input, guard state and late contacts. Contact
records include time since the press and the angle when available. A
deflection records contact or bearing fallback, compression class, side
(positive right) and lift (positive up). The values run from -1 to 1.
TraceAfterMs (600) logs the first example of each follow-up outcome after
a win, up to 512 lines per launch. Each log reports when it starts
omitting events. Look for a repeated physical chain
suppressed or passed, a new chain, a different attacker or another damage
type. Passed means the game received the row. The log cannot confirm
actual health loss or the cause of a knockdown. This samples rows that
reach the melee hook only. Set TraceAfterMs=0 to disable this extra logging.
Separate lines report forward velocity requested, leg motion, a tolerated
gap in floor contact, arm drive, body reaction, pushback, wing tracking,
impact pulse and the flash at the shield. Actual travel can be limited by
the game. If a guard closes early, check for loss of floor contact, a hit
reaction, a roll or an input mode change. For the slam,
look for floor contact, interruption and "slam landing animation confirmed".
The final visual cleanup message runs before the game shuts down. It cannot
confirm a clean exit by itself. For the rest of the combat features,
look for the three spear damage groups (17220, 18917 and 19197) and the
knockdown and floor-contact messages. The first few falls report the timed
entry clearing separately from GettingUp. Up to eight downed presses record
grounded time (-1 means no contact), release permission and remaining entries.
For automatic recovery, compare the reported time before GettingUp with
EarlyGetUp on and off. The grounded impact message means the earlier
animation check passed. The game still decides when GettingUp starts.
For Blast, look for the native blast shield hold (9650), blast shield
loop (9651) and frontal block (7394). A short tap can end before 9651.
Idle uses 9647 and 2292. Orb uses 9648 and 2292. If a clip is unavailable,
the log records its node number, the failed check and any fallback used.
These entries confirm sampling and blending. Check the final pose in game.
Look for the grounded animation exit and a matching roll confirmation.
Air dodge logs the tap, neutral input, burst and landing independently.
For up to 12 completed dashes the log measures travel along and across the
chosen direction at the first movement update after the burst. It includes
any normal movement in the last tick and reports how long that part lasted.
Early landings or unavailable position samples can leave out a measurement.
Held rolls log the boost arming, the native event ending and any protection
that actually prevented an incoming attack. For each dodge window the log samples the first four
requests with and without an earlier exit. Match the request time to the
animation confirmation, expiry or replacement.
"Earlier exit used yes" refers to the input checks. Look for "Advanced a
grounded spear animation" to confirm the speed setting reached a swing.
"Matched the normal melee-to-dodge transition" means a request reached the
player animation. "Opened the melee-to-dodge timing window" means the mod
changed the timing check. Look for "animation confirmed" to verify the roll.
A request alone does not prove that the animation played. Include the log and
preset with feedback. Keep the separate Cliff Route Prototype disabled. Both
use the same loading hook. An unrecognised executable or conflicting hook
disables the prototype.
