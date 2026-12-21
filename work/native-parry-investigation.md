# What remains of the Assault Shield and parry in Horizon Forbidden West

**Steam Complete Edition 1.5.80.0 · 20 December 2026 · Static investigation**

**The PC game still contains a timed shield parry.** Code handles the attempt, a successful deflection, a missed timing window, vulnerability, stamina expenditure, guard break and retaliation. Aloy's weapon controller can request a switch to an item called the **Assault Shield**. Her character has a separate shield stamina pool, and her animation network names three parry events.

**The evidence stops short of a playable move.** The installed resource index contains no instance of the timed shield component's settings. I found no inventory weapon carrying the player's shield tag, no normal binding for the switch action, no direct call that starts the attempt, and no matching parry events on the inspected player animation tracks. Binding a key alone would leave all the other gaps.

The strongest reconstruction is a selectable defensive weapon with a normal guard and a higher-risk timed response. The surviving pieces may come from different revisions. Their presence cannot establish that one development build had all of them working together.

**Jump to** [Aloy's equipment](#what-survives-on-aloy) · [Stamina](#aloys-shield-stamina) · [Timing and recovery](#timing-and-recovery) · [Default values](#what-the-defaults-would-mean) · [Animations](#what-is-left-in-aloys-animations) · [Enemy counters](#enemy-counterattacks) · [Gameplay reconstruction](#best-supported-gameplay-reconstruction) · [Scope](#scope-and-reproducibility)

## How to read the evidence

- **Shipped data** means a value or reference stored in the installed game packages. These can include unused content.
- **Compiled behavior** means executable instructions implement a branch. Whether normal gameplay reaches it is a separate question.
- **Constructor default** means the value a new settings object starts with. No authored timed shield profile was found to establish final balance.
- **Inference** means a likely interpretation. **Design option** means a possible implementation today.

Resource references use `group:object`. Code addresses are hexadecimal relative virtual addresses (RVAs) in the game executable unless the DLL is named. State descriptions below are descriptive names derived from the code. Later sections name story opponents.

## What survives on Aloy

| Evidence | Native location | What it establishes |
|---|---|---|
| Player character | `10723:13`, also component set `10723:83` | The character directly references the weapon controller and shield stamina component. It also links to animation manager `5537:0`. |
| Shield switch | `10723:16` → `10723:10893` | `PlayerWeaponControllerResource.SwitchToAssaultShieldInputAction` points to an actual input action. Its text identifier is `SwitchToAssaultShield`. |
| Item category | `10723:16` → `10723:17775` → `10723:22878` | The controller's `ShieldItemTag` has a UI description. The full and short labels are “Assault Shields” and “Assault Shield” at `10723:6542` and `10723:19692`. These two records repeat the English labels across languages. |
| Weapon fact | `10723:17775` → `10723:11341` → `1:7927` | The enum value is `AssaultShield`. Its definition `1:58285` also contains bow categories, the Pull Tool, spear and other weapons. |
| Character state | Groups `10723` and `5537` | All 23 matches for `AssaultShield_Active` occur in contextual emotion resources, including exclusion lists. These tell the face animation system when to suppress reactions. They do not set the tag. |
| Separate scan label | `26408:17` → `26408:2` | A Focus-scannable object has a translated “Assault Shield” label. I found no link establishing this as the player item. |

### The switch action has real code

The player controller checks incoming inventory items against the shield tag at `0x122DD7B` and can cache the matching item at controller offset `+0xF8`. This sits alongside a separate Pull Tool path. The input handler calls `0x1228060` from `0x1226D1E`. It checks the current item's tags at `0x12285F4`, reads the shield action at `0x1228744`, and can issue selection request 2 at `0x122880A`. The dispatch table at `0x122B9A4` sends 2 to `0x122B389`, which compares the cached shield with the current item and selects it or clears the selection. Other input and movement checks can prevent the request.

This is substantial evidence for switching a shield in and out. It does **not** identify the action that would time a parry. The only ordinary serialized references found to the shield action and tag were the controller's own links 254 and 287. No inventory item or stock input mapping supplied the other end of either connection.

Checks covered 156 input actions, 156 button-mapping records, 34 input contexts and 80 remappable actions. Shieldwing deployment and dismissal use separate `FastDescendActivate` and `FastDescendDeactivate` actions at `6855:30` and `6855:29`. No dedicated player parry surfaced in the checked 209 tutorial notes, 309 perk levels or 18 combat rewards. Block Breaker is an offensive move against a guard.

## Aloy's shield stamina

**Shipped data.** `10723:27` is a `StaminaComponentResource` with `EStaminaType.SHIELD` (5). The timed shield code requests exactly this type at `0x12D1247`. The player also has separate weapon (4) and dodge (3) pools at `10723:43` and `10723:176`. Other actors have shield pools too.

| Setting | Player value |
|---|---:|
| Initial / maximum shield stamina | 60 / 60 |
| Delay after spending with stamina left | 4 s |
| Delay after emptying the pool | 8 s |
| Flat regeneration field | 50 |
| Animation settings / display reference on this component | Empty / absent |

The linked Hermite curve `10723:10302` supplies a changing regeneration rate. Its keys are **10 at 0 s**, **16.297459 at 2.860144 s** and **50 at 7 s**, with constant ends. The slopes at those keys are approximately 0.7050, 5.8189 and 9.8115. The clock for the curve starts after the delay. Seven seconds is a rate key, so it cannot be used as the refill time. See `0x117089E–0x11708D6` and `0x1171035–0x117106C`.

The global combat stats row `20156:515` links its Shield field to `20156:10197`. Only the regeneration-speed identifier is populated there, at `20156:9233`. Challenge cleanup also looks up the shield pool alongside other pools at `0xE5ED4D`. These connections add evidence for a planned resource economy. They do not demonstrate that ordinary gameplay spends Aloy's shield stamina.

## How the timed parry works in code

`ShieldBlockComponent` has separate state variables for operating the shield (`+0x50`) and attempting a parry (`+0xD0`). On wield, `0x12D4740` sets shield mode 2, which allows ordinary blocking, and resets the parry to 0. An empty shield pool can drop the shield out of that mode. The component also handles movement, desired carry mode, aiming, camera attachment, incoming melee warnings and damage.

### Timing and recovery

| State | Compiled behavior |
|---|---|
| 0 · No parry | Ordinary blocking can still work in shield mode 2. |
| 1 · Attempt | Records game time and requests an animation variable if one was resolved. A qualifying contact can already succeed. When the animation tag appears, the code moves to 2. If the tag is absent and elapsed time exceeds the timeout, it returns to 0. |
| 2 · Confirmed window | Keeps the original timestamp. Losing the animation tag resets to 0. While the tag remains active, exceeding the window moves to 4. |
| 3 · Success | Sets the optional `ParriedFact` and a short-lived flag. The success routine can send a melee response to the attacker, play a sound and request an AI breather. Tag loss resets the state. |
| 4 · Vulnerable | Sets the optional `VulnerableFact`, applies a configurable combat-stat change and bypasses shield blocking. A true `ParryVulnerableEnd` animation event moves to 5. Tag loss can also end the state. |
| 5 · Finishing | Leaving 4 removes its vulnerability fact and stat change. Shield blocking still bypasses this phase until the tag drops and the state resets. |

The state setter is at `0x12D3430`, the update logic at `0x12D202F–0x12D214D`, the animation-tag test at `0x12D3720`, and the named event handler at `0x12D4790`. The default 300 ms animation timeout and 500 ms window **share one start time**. If confirmation arrives 200 ms into an attempt, roughly 300 ms of the default window remains. The code checks these times during updates, so an exact frame count would be misleading.

**The missing start is significant.** The seven direct calls to the setter request 0 at `0x12D153B`, `0x12D3893`, `0x12D46F4` and `0x12D4755`, 3 at `0x12D18F6`, 0/2/4 at `0x12D2148`, and 5 at `0x12D47C8`. None requests 1. I found no equivalent start in the input or prediction paths. Static analysis cannot rule out every indirect call or external state write.

### What happens on contact

1. **Check whether the shield can respond.** The handler skips states 4 and 5. It requires an eligible shield or parry state, a shield stamina component and a match to any configured damage-type filter.
2. **Price the impact.** The initial cost is incoming impact severity × cost per severity × the state multiplier. States 1 and 2 use the cheaper rate. States 0 and 3 use the ordinary rate. Combat stats and stamina modifiers can adjust the result.
3. **Check stamina.** Available stamina must be **strictly greater** than the adjusted cost. Equality goes to guard break. A funded block sets `DamageWasBlocked` and applies the block damage multiplier. A break sets `GuardBroken`, applies the break multiplier and resets the parry. Both paths request stamina expenditure and support separate response programs.
4. **Test for a successful parry on a funded block.** The code accepts state 1, state 2 or the transient success flag. It then requires `EAttackEventType.MeleeAttack` (9) and incoming severity **at or below** `ParrySeverityLimit`. A hit can therefore receive the cheaper guard cost and still fail the parry test. The optional severity modification runs later.
5. **Respond to success.** The code prepares a return melee event, reverses the contact direction and supports configured damage type, damage, impulse and severity. It can send the result to the original instigator and play a sound. No fixed counter-damage amount, next-spear bonus or guaranteed stagger was recovered for Aloy.

The success flag at `+0x114` is set at `0x12D367A` and cleared at the next applicable update at `0x12D2036`. A further qualifying contact can pass in that interval. I found no fixed millisecond duration or same-attacker requirement in that check.

The main damage branch is at `0x12D1200–0x12D15A8`, with the cost comparison at `0x12D1402`, melee and severity checks at `0x12D14AA–0x12D14CB` and the success routine at `0x12D18C0–0x12D1E6F`. The damage multipliers describe ordinary numeric damage fields. The game has separate handling for special damage values and effects.

### What the defaults would mean

The following are all from the `ShieldBlockComponentResource` constructor at `0x12D6010–0x12D610F`. The executable's type descriptor is at `0x21F81F0`. **No instance of this settings type was present in the indexed game objects.**

| Settings and resource offsets | Constructor values |
|---|---|
| `ParryWindowDuration` +C8 · `ParryAnimationTimeout` +DC | 0.5 s · 0.3 s |
| `ParryTimeToImpact` +CC | −1. No confirmed use as a live timer in this path. |
| `ParrySeverityLimit` +B8 | 0. Positive-severity attacks fail the success test at this setting. |
| Cost per severity +30 · block multiplier +6C · parry multiplier +70 | 1 · 0.4 · 0.2 |
| Block damage multiplier +48 · guard-break damage multiplier +4C | 0 · 0.6 |
| Severity multiplier +40 · blocking movement speed +44 | 1 · 1 |
| Rotate to aim +50 · prediction +54 · rotation time +58 | False · 0.3 s · 0.3 s |
| Incoming attack tracking distance +5C · enemy tracking distance +60 | 5 · 0 game units |
| Enemy tracking extension +64 · switch threshold +68 | 3 · 4 |
| Animation variable +D0 · tag +D8 · manager +E8 | Empty · 0xFFFF · unset |
| Parried / vulnerable facts +A8 / +B0 · retaliation +C0 · sound +E0 | Unset |
| Damage filters +20 / +38 · stamina usage +28 · block / broken programs +98 / +A0 | Unset |
| Blocking, charging and vulnerable combat bonuses +78 / +88 / +90 | Empty or unset |

**Worked example, conditional on combining two separate sources.** With Aloy's 60 points, these defaults and no modifiers, a severity-100 hit costs 40 to block or 20 during an attempt. Both are affordable from full. The default severity ceiling of zero would still prevent a parry. At severity 150 the ordinary cost is exactly 60, so the guard breaks. These examples explain the code. They do not recover the intended balance.

### Assistance and the AI breather

Incoming melee messages record the attacker and predicted contact time at `0x12D4A70`. Candidate selection checks remaining time and three-dimensional distance at `0x12D2B59–0x12D2C4E`. Rotation can use remaining time or the configured rotation time. The shield can supply an aim target and decouple aim from the camera. This suggests assistance in facing an incoming blow. Five units is a tracking limit. I found no player block arc, five-unit hit reach or automatic parry trigger in those checks.

On success, `0x12D1917` can call `0xDA4210` for the associated player. If the AI breather is idle and off cooldown, this starts a timer visible to AI as `player_breather`. The shipped AI manager `20156:509` sets **7 s duration, 2 s cooldown and 2 s cancellation cooldown**. Its constructor originally supplies 3, 4 and 2. A melee path at `0xF73708` can cancel the breather. This may give the player room to recover or counter. It establishes neither seven seconds of safety nor a two-second parry cooldown.

## What is left in Aloy's animations

The player animation manager at `5537:0` leads to network definition `5537:898` and event mappings `5537:741`. There are three different kinds of evidence here. A name in a dictionary means the engine can identify it. A connection in the network can drive behavior. A clip contains actual motion. The game preserves parts of all three, with some important gaps.

### Controls and events

| Native name | ID | Evidence |
|---|---:|---|
| `Parry` | 133 | A player animation control remains. No consumer found in the checked inputs or transition sources. |
| `Block` | 33 | Same result. |
| `Shield_Block` / `Shield_Block_Direction` | 251 / 250 | Same result in the player network. Both names also occur in compiled hit-response logic. |
| `ParryImpact` | 1049 | Event label. No matching track or event found. |
| `ParryExitAllowed` | 1056 | Event label. A possible cue to let the player act again, with no recovered timing. |
| `ParryVulnerableEnd` | 2018 | Event label **and** an executable handler that ends the state-4 penalty. No matching player track or event found. |

I checked 10,399 node IDs, 6,791 declared input pins and 6,766 common transition source fields across 272 state machines and their direct children. The four control IDs above had no matching consumers in those fields. As checks on the method, neighboring control 132 (`Melee_Warp_Destination_Enabled`) fed 35 pins and 134 (`Hacking`) appeared in 21 conditions. No named shield or parry tag surfaced in the player's 294-entry animation tag dictionary.

The player's 20,547 Morpheme assets included 6,404 type-3 and 14,134 type-4 event tracks. Across **34,046 event records**, none of the three parry IDs appeared in the checked track or event user-data fields. By comparison, adjacent IDs 1050 and 1051 for left and right parkour hand contact appeared in 414 and 428 events. The inspected event conditions also had no corresponding match. This is strong evidence of missing animation wiring. It cannot exclude a code-generated event, an unusual field layout or a runtime override.

In `fullgame.dll`, 22 compiled hit-response functions reference `Shield_Block` and `Shield_Block_Direction` alongside hit subtype, guard break and hit variant, for example near DLL RVA `0x952B98`. Shared hit logic can know about a parameter without Aloy's graph making use of it.

### Surviving motion

These are player-network sources. The durations agree with the underlying animation payloads, with approximately 29.97 samples per second and 82 joints. The relevant sources repeat across six animation sets. **Clip length does not establish a timing window, playback speed or even that a move is reachable.**

| Node | Clip | Name | Length (s) |
|---:|---:|---|---:|
| 2292 | 1353 | `t_std_idle_01_shield` | 15.6490 |
| 2553 | 1300 | `Shield_turn_on_spot_180l` | 0.7341 |
| 2554 | 1311 | `Shield_turn_on_spot_180r` | 0.7341 |
| 2555 | 1305 | `Shield_turn_on_spot_90l` | 0.7007 |
| 2573 | 1309 | `Shield_Turn_0_forw5` | 0.4338 |
| 7394 | 2422 | `melee_stagger_block_Long_Front` | 1.8018 |
| 7398 | 2431 | `hit_stagger_aloy_counterattack` | 2.0020 |
| 9647 | 2853 | `c_std_attack_beam_shield_into` | 0.9009 |
| 9648 | 2854 | `c_std_attack_orb_shield_hold` | 1.1345 |
| 9650 | 2855 | `c_std_attack_blast_shield_hold` | 0.6006 |
| 9651 | 2856 | `c_std_attack_blast_shield_loop` | 3.3367 |
| 10267 / 10268 | 2668 | `t_std_lfoot_wield_shield` and its `_1` node | 1.6350 |

Two connections are especially revealing.

- **Receiving a blow.** Node 7394 sits in the melee stagger branch beneath `Switch_Block` (7393), driven by `Hit_Variant` (219). Node 7398 sits under `Switch_DamageSubtype` (7397) in hit responses. The word “counterattack” here could describe Aloy **being countered**. The node is poor evidence for a dedicated player riposte.
- **Using a shield as a weapon.** Node 9653, a shield switch under the weapon firing and holding states, uses `Active_Weapon_Mode` (109) to distinguish the beam, orb and blast branches. This is a hint of other shield-related weapon experiments. I could not connect those clips to working Assault Shield firing modes, damage profiles or the parry state. A name alone cannot establish what the player saw.

### What the hold and loop tell us

**Observed in player group 5537.** State machine 9649 contains the blast hold (9650), loop (9651) and a transition (9652) with those two children in that order. In the unpacked group, the type-73 transition attribute contains `0.1f` at `0x1196B8A + 0xF0`. The type-603 condition at `0x119633E` references 9650 and contains `0.9f` at `+0x54`. The sampled blocks have 19 and 101 frames at about 29.97 Hz. The first and last compressed rotation rows of the loop match byte for byte. The standing idle has 470 frames and a larger header (0x680 versus 0x670).

**Interpretation.** The transition data supports a 100 ms blend. The condition may be a fractional threshold. Comparing the compressed rotations suggests the shield arm in hold frames 15 through 18 closely matches loop frames 0 through 3, counting from zero. The exact in-game transition rules remain unverified.

**Fluid Melee Combat 0.15.0 experiment.** The mod starts that blend at 0.5006 s so the overlapping frames play together at normal speed. It uses a small part of the frontal stagger on impact, limiting shoulder motion because the stagger starts from a different arm position. The 350 ms timed window, blend placement, upper-body weights and optional beam or orb transitions to idle are mod choices. No evidence links the blast pair directly to a timed parry.

## Other native systems that can look like this one

### Enemy and object blocking

There are **nine** `MeleeBlockComponentResource` records. This component checks facing and guard strength and can bounce a hit back. It differs from the timed `ShieldBlockComponent` above. In particular, the enemy angles and return damage below cannot fill in the missing player settings.

The constructor at `0xF6B9D0` starts with automatic block off, strength −1 (threshold disabled) and a 90° angle. AI block skills can explicitly start a guard at `0xE0C210`, `0xE0C470` and `0xF6B030`. Automatic activation has a separate path at `0xF87280`. The resolution code at `0xF6B2E0–0xF6B67F` checks half the configured angle on each side, a guard-break tag or strength threshold, and the difference between a soft block (0) and a bounce (1). Bounce can use `ParryDamageSettings` at resource offset `+0x48`.

| Resource | Automatic | Strength | Full arc | Distinctive behavior |
|---|---|---:|---:|---|
| `59:62`, `59:111`, `15516:0`, `11884:23` | No | 40 | 70° | Damage modifiers, no linked parry damage. Examples include 0.33× light, 0× heavy and 0.2× on a physical type, with severity caps of 75 on relevant rows. |
| `6187:1` · KnightShieldIdle | Yes | 999 | 170° | Light and heavy damage ×0, severity caps 75 and 150. No linked parry damage. |
| `62338:1` · BossShield | Yes | 5 | 170° | Light and heavy damage ×0.5, severity caps −1. No linked parry damage. |
| `21352:51` · Metal Flower | Yes | 9,999 | 360° | `21352:285` returns damage 1, severity 100, impulse 0, type `2:32`. |
| `63603:11` · Erik | Yes | 9,999 | 360° | `63603:27` returns damage 10, severity 100, impulse 0, type `2:32`. |
| `68729:21` · Regalla | Yes | 9,999 | 270° | `68729:168` returns damage 20, severity 500, impulse 1, type `2:162`. |

Only the last three have linked parry damage. They have no ordinary block modifier rows. Those numbers are the raw return settings before damage resolution. A Metal Flower having one is a useful reminder that “parry” can mean the attacker's weapon bouncing off something.

The Erik spawn `63603:0` directly references its component. Regalla's spawn has an ordinary `15516:0` block, with a separate graph path through `68729:0 → 81 → 96 → 74 → 213 → 21` to the special response. The Metal Flower path is `21352:0 → 324 → 25 → 240 → 397 → 117 → 348 → 51`, through `NormalAttack_03`. Those paths identify ownership. The exact situations in which the graphs activate them remain unverified.

A blocked hit can generate `MsgMeleeHitBlocked` at `0xF6EE43–0xF6F14E`. The melee weapon component and weapon mode can interrupt the attack and forward the reaction at `0xF86240` and `0x1314330`. This is a plausible source of native recoil for a future implementation. It does not establish that Aloy's timed shield used this exact route.

### Shield impact effects and sounds

Group `700` is a dependency of the player group `10723`. Two sound resources lead to named graph entry points. `700:23 → 94` uses `EntryPoint_KnightShieldImpact` with five wave inputs. `700:28 → 127` uses `EntryPoint_BlockMeleeBroken` with two. Two effect components point to particles, `700:8 → 97` with two systems and `700:53 → 132` with four. The graph at `72333:10151` references all four resources and includes shield destruction and reset logic. The knight group `6187` also references the impact sound.

These links support trying the first pair for a held block and the second for a break. The assignments in Fluid Melee Combat 0.16.0 are mod choices. They do not establish a dedicated player parry sound, the intended timing or the appearance of the effects in combat. The timed win retains the electrical canister cues from `18917:112`.

### Enemy counterattacks

**Fourteen AI attack sets are named `parry`.** Ten select a close-combat response, while the other four select a bash.

| Attack sets | Selected action | Follow-up |
|---|---|---|
| `4236:123`, `69209:15`, `22589:66`, `69404:15`, `68886:14`, `69706:58`, `69528:10`, `61793:8` | `4236:16` ParryCC1 | `4236:380` ParryCounter |
| `61929:16`, `62977:16` | `11487:11` ParryCC1 | `11487:88` ParryCC2 |
| `54218:6`, `5830:256` | `11785:0` Bash | Unconfirmed |
| `68743:13`, `68889:2` | `20208:1` Bash | HeavyCC2 |

| AI condition records | Horizontal distance, first → follow-up | Heading | Vertical range |
|---|---|---:|---:|
| `4236:280 / 364` | 0–3.5 → 0–4.5 | ±45° | −0.5 to 2 |
| `11487:87 / 91` | 0.3–3.5 → 0–3 | ±90° | −1 to 2.5 |
| `11785:161` | 0–3.5 | ±90° | −1 to 1.5 |
| `20208:44` | 0–3.5 | ±45° | −1 to 2 |

These are AI decision ranges in game units. The collision shapes determine whether the subsequent swing lands.

The two AI sets pointing to `11487:11` also have planner mappings `61929:34` and `62977:23`. Their `start_shield_block_delay` and `stop_shield_block_delay` symbols point to float facts `11487:0` and `11487:1`, with default values **0.2 and 2.0**. The names suggest delays for raising and lowering an AI guard. The units and runtime overrides were not verified.

Six `parry_cc1` or `parry_cc2` modes lead to NPC animation manager `1636:0`, network `1636:912` and the `PushBack_CC1` / `PushBack_CC2` motions. They use `Close_Combat_Type` 15, combo indices 0 and 1 and attack set 0 for Grunt, 1 for Knight or 5 for Regalla.

| Variant | Weapon mode → damage settings | Raw damage / severity | Maximum damage by tier 1 / 2 / 3 / 4 |
|---|---|---:|---|
| Grunt CC1 | `15505:2 → 15505:19` | 200 / 95 | 37 / 56 / 83 / 108 |
| Grunt CC2 | `15505:0 → 15505:12` | 500 / 50 | 44 / 66 / 97 / 126 |
| Knight and Regalla CC1 | `17447:14` and `48709:1 → 14564:10` | 500 / 95 | 44 / 66 / 97 / 126 |
| Knight CC2 | `17447:11 → 14564:8` | 500 / 100 | 87 / 131 / 194 / 252 |
| Regalla CC2 | `48709:0 → 14564:6` | 500 / 75 | 65 / 99 / 145 / 189 |

All six have impulse 1, type `2:33` and zero guard-break strength and additional denial on the inspected shape. See clamp selectors `15505:7 / 13` and `14564:2 / 4 / 3`. The fallback matches tier 2. These caps are why a raw value of 500 does not imply a 500 HP hit. Neither the order of attacks in a real fight nor the final damage after other modifiers was tested.

Of 431 `AIReactionToMeleeParameters` objects, 419 have `CounterAfterBlockProbability` 0. The remaining 12, all in group `15516`, have it set to 1. All 12 start at zero base block probability. Nine raise block probability by 1 on a hit and have a reset value of 25. The other three start with dodge probability 0.3, an increase of 1 and a reset value of 20. The counter setting is conditional on a block. It cannot be read as a 100% chance to parry an incoming attack.

The compiled AI planner also names `parry_counterattack`, `parry` and `in_parry_attack`. Examples include Grunt (DLL RVA `0x35A2D68`), Knight (`0x5DD12A0`) and Regalla (`0x2FF81D8`), whose table even includes `do_hit_and_run_post_parry_counterattack`. There are related entries for other human characters, including Erik and Seyka. No parry term appeared in the two inspected Aloy planner tables near `0xDBCA8F8`. Planner vocabulary alone cannot establish that a character uses a move.

### Projectiles, dialogue and Overshield

- **Projectile deflection exists on the NPC side.** Regalla links to `59:64 → 59:141`, a `deflect_projectiles` action with `Projectile_Parry` and `KeepTriggerActive` set true. The NPC network includes a grunt deflection and high and low knight deflections. The timed player success check explicitly requires a melee event. Ordinary shielding against other types would depend on the absent filters and other damage handling.
- **A melee-pit opponent talks about parrying.** The AI signal chain `13668:411 → 720 → 374 → 722` leads to “I’ll just keep parrying those.” This was the clearest English dialogue hit. It supports the opponent mechanic. It gives Aloy no control prompt.
- **Overshield has its own numbers.** Valor Surge `42041:0` leads to `ShieldComponentResource` records `113064:1`, `99560:4` and `82105:182`. The three ranks have 125 / 250 / 400 shield health, no melee reflection / 10% / 20%, a 4 s delay and a 7 s depletion cooldown. This is a separate health-based shield. Transferring its reflection percentages to the Assault Shield would be a design choice.

## What the player might have done

### Historical clues outside the retail files

A [May 2022 reader's account of the official guide interview](https://www.reddit.com/r/horizon/comments/ur0fn3) attributes the dropped shield to control complexity. [GamesRadar's coverage](https://www.gamesradar.com/horizon-forbidden-west-originally-had-aloy-wielding-a-shield-and-spear-for-climbing-machines/) draws on that account and also discusses a climbing spear. These are related reports, so they should count as one lead. I did not verify the interview text itself or the precise reason the shield was dropped.

The most specific clue is a [January 2023 community account of a development-build tip](https://www.reddit.com/r/horizon/comments/100o09r/aloy_originally_had_a_shield/). A commenter described the Assault Shield as a left-hand weapon suited to pairing with the spear, able to block and parry melee strikes from humans and smaller machines. The name and defensive functions fit the installed evidence unusually well. I could verify the indexed comment, but could not verify the original tip, its build, or an equivalent tutorial in the retail resources.

[Guerrilla's own description of the Shieldwing](https://blog.playstation.com/2021/10/25/horizon-forbidden-west-master-aloys-new-abilities/) establishes gliding and traversal. The separate input actions in the PC build leave open whether the earlier combat shield shared its model, was an earlier use of the same device or was a different item.

### Best-supported gameplay reconstruction

1. **Select a shield.** The player switches to an Assault Shield, with dedicated stance, turns and movement. Shield mode allows an ordinary guard. The mapping to a specific button, whether it was held or toggled, and how the spear remained available are unknown.
2. **Face the threat and manage stamina.** The shield can track incoming strikes. Repeated heavy hits are expensive. Depleting the pool means a guard break and a longer wait before regeneration. The code makes severity relevant twice, first for the resource cost and then for parry eligibility.
3. **Commit to a timed response.** An unidentified action starts the attempt. Early contact can count before animation confirmation. A manageable melee impact costs half the ordinary guard rate at constructor settings and can produce an immediate return hit. A stronger attack can be affordable to block yet impossible to parry.
4. **Use the opening.** The return hit can cause a reaction, and AI can be asked to ease pressure. A spear follow-up would make sense. A dedicated execution, guaranteed stun, forced slow motion, damage bonus, extra Valor or Resonator charge was not established.
5. **Risk a punish on a miss.** If a confirmed attempt runs past its window, the shield stops protecting the player. A configurable penalty can last until the vulnerability event. A further recovery phase can still prevent guarding. An animation that never confirms can time out without entering that penalty phase.

**How much could it stop?** The successful-parry test checks melee event type and severity. I found no explicit human, machine-size, frontal-angle or specific-weapon test at that point. A severity ceiling could allow a light strike from a large machine and reject a powerful human attack. An upstream filter could narrow this further. No authored player ceiling, filter list or original attack whitelist was recovered. Projectiles and elemental side effects remain separate questions.

### Options for a mod, ranked by resemblance to the surviving system

| Approach | What the native evidence supplies | What a mod would have to decide or supply |
|---|---|---|
| Reconstruct the selectable Assault Shield | Inventory and switch code, stamina type, settings schema, defensive states, assist, response and player motion | A usable tagged item, a component profile and attachment, bindings, attempt trigger, animation controls, tag and events, damage types, severity limit, penalties and interruption rules. Highest fidelity in principle, with the most missing pieces. |
| Add a guard and timed parry to spear combat | The resource model, block versus parry distinction, guard-break rule, success and miss behavior | A new input convention and state transitions, plus safe animation and damage integration. This preserves the strongest gameplay evidence without depending on the missing equipment chain. |
| Add a short deflection only | Shield poses, contact response, attack interruption and feedback possibilities | Window, cooldown, angle, eligible targets, repeat hits, counter reward and presentation. This leaves out the sustained guard and stamina trade-off. |

The existing **Fluid Melee Combat** work is useful for comparison. [ParryPose.h](../mods/FluidMeleeCombat/ParryPose.h) samples nodes 9647 and 7394. [Parry.h](../mods/FluidMeleeCombat/Parry.h) draws on the return-event pattern. Its [configuration](../mods/FluidMeleeCombat/FluidMeleeCombat.ini) supplies a 220 ms window, 1,000 ms base cooldown, 300 ms success cooldown, 180° arc, 100 ms follow-through, stagger severity 75 and a 50% spear bonus for 1,200 ms. Those values, the visible Shieldwing and its effects are mod decisions. In particular, the mod's 300 ms repeat timer has a different purpose from the native 300 ms animation timeout.

### What would settle the remaining questions

The most useful new evidence would be a development build or design record containing the shield item, an authored `ShieldBlockComponentResource` and the animation graph that sets the parry tag. In the installed version, a future runtime observation of shield-component creation, a transition into state 1 or delivery of any of the three player events would change the reachability assessment. Triggering them artificially would demonstrate a reconstruction, leaving the original gameplay path unsettled.

## Scope and reproducibility

- **Build.** Steam Horizon Forbidden West Complete Edition for PC, executable file version 1.5.80.0. Findings and addresses refer to these local files. No console or earlier development build was inspected.
- **Executable.** Inspected native type metadata, constructors, instructions, calls, branches and cross-references in `HorizonForbiddenWest.exe`, plus graph code and planner symbols in `LocalCacheWinGame/fullgame.dll`. The review covered relevant paths, with limits on indirect calls, inlined writes and runtime-created objects.
- **Packages.** Used Odradek and separate reads of serialized objects and references. All 3,267 indexed type hashes resolved across 10,165,819 object slots. The search for the timed shield settings included derived types. Object counts and lengths were cross-checked for 40 relevant groups. The player group matched the animation data used for analysis over all 118,237,530 bytes.
- **Text.** Read all 103,831 indexed groups, totaling 41,497,315,534 decompressed bytes across group spans. The case-insensitive byte search included variants of `parry`, `parri`, `parra`, `AssaultShield`, shield block, shield stamina, shield weapon, riposte and perfect block. Matches were checked against object types and references. Names stored as hashes, alternate encodings, split strings, unindexed assets and separate media can elude a byte search.
- **Coverage gap.** The package reader reported 33 missing non-English language streams across 11 locales, including DLC. Those streams are unverified. The indexed group scan completed, including the gameplay resources and English text cited above. No claim is made about every recording or localization.
- **Validation boundary.** This was static inspection. The game was not launched, no live parry was observed and no game or mod file was changed. No final player balance, control scheme, development chronology or reason for removal can be established from this build alone.

| Local file | SHA-256 |
|---|---|
| `HorizonForbiddenWest.exe` | `9CEC6626AB60059D186EDBACCA4CE667573E8B28C916FCA1E07072002055429E` |
| `LocalCacheWinGame/fullgame.dll` | `C14F09029F2457BCAA77A28221B6A9F67235915355BE66AA4F96C3A940C97CD7` |
| `LocalCacheWinGame/package/streaming_graph.core` | `4D8561C8AA59E9BC940B26E2498C825A257C0DDF360E2CBEC39C0F36BEA67484` |
| `LocalCacheWinGame/package/streaming_links.stream` | `2981DB264B217C09F705EE51080F2C7E9D9E3B18692670AD2B3584E4248FAC84` |
