Increased Weapon Ranges 2.1.1
Horizon Forbidden West Complete Edition | Steam 1.5.80.0

Hold the weapon wheel open and highlight an ammo type. Its normal projectile's
maximum travel distance appears beside its name in the game's own font, for
example "Hunter Arrows · 72 m". Releasing the wheel or switching to a binding
rope, tripwire, or bomb restores the usual label. The game controls the wheel
for both keyboard and controller.

Ranges

Each supported projectile cap defaults to 20% above its stock distance.
Forgefall's Plasma Precision Arrows increase from 90 m to 108 m and its
Advanced Plasma Precision Arrows increase from 60 m to 72 m. The INI lists
the stock metres for each supported entry.

The configurable families are Hunter Bow, Warrior Bow, Sharpshot Bow,
Boltblaster, Shredder Gauntlet, Canister Ropecaster, Specter Gauntlet,
Gauntlet Run arrows, Toy Bow and pickup heavy weapons. Shredder lifetime, projectile drop, aim,
accuracy and weapon techniques can affect how far a shot actually hits.
Eight techniques fire their own capped projectiles. Set BracedShot,
KnockdownShot, MeleeDetonator, UltraShot, PowerShredder, ShredderMine,
Designator or HighVolley under [Techniques] to change them. These inherit
the global multiplier independently of family settings. The wheel displays
the highlighted ammunition even when a separate technique is equipped.

The five pickup weapons have settings under [HeavyWeapons]. Set HeavyWeapons
under [Families] to change all five, or set a weapon such as DreadwingBombLauncher
individually. Aloy carries these in her hands, so they have no wheel readout.
The cap applies to the projectile asset, including another wielder using the
same weapon and ammo.

Install or upgrade

1. Close Horizon. Install Native Loader once with winmm.dll next to
   HorizonForbiddenWest.exe. https://www.nexusmods.com/horizonforbiddenwest/mods/223
2. In Vortex, disable any Weapon Ranges or Sharpshot Range entry. Install
   Increased Weapon Ranges, enable it and deploy. The plug-in still uses
   SharpshotRange.dll for compatibility with Extended Focus. Keep
   WeaponRanges.local.ini to carry over your personal settings.
3. For a manual installation, copy the plugins folder from this ZIP into the
   game folder. This replaces the previous SharpshotRange.dll.
4. To carry over a custom 1.x distance, use the value from RangeMetres in
   SharpshotRange.ini as SharpshotBow in the personal file described below.

Configure

Create plugins\WeaponRanges.local.ini next to the DLL in your game folder.
Vortex deploys WeaponRanges.ini with the shipped defaults. Put your overrides
in the personal file and restart the game. This example sets Sharpshot ammo
to 120 m and gives Advanced Plasma Precision Arrows a separate 105.5 m cap.

[Families]
SharpshotBow=120

[SharpshotBow]
AdvancedPlasmaPrecisionArrows=105.5

Families, individual ammo and techniques accept a positive distance, Stock
for each original cap, or Inherit. On a family or technique, Inherit follows
the global multiplier. On individual ammo or a pickup weapon, Inherit
follows its family setting. The personal file takes priority for the same
key. Individual ammo and pickup settings take priority over the family.
An invalid value leaves the last valid setting in effect.

Complete INI reference

[Defaults]
RangeMultiplier=1.2

RangeMultiplier is a unitless factor. The shipped value of 1.2 gives 120%
of each stock cap. Use 1 or Stock for the game's caps, or Inherit to use
the mod's built-in 1.2. An explicit ammo, family or technique value can
override the multiplier.

The tables list each shipped INI value and the cap it gives with the
shipped multiplier. A slash lists distinct caps within one family or
technique. All cap values are in metres.

[Families]
Key                                    INI value        Stock (m)   Default cap (m)
HunterBow                              Inherit                 60                72
WarriorBow                             Inherit                 25                30
SharpshotBow                           Inherit            60 / 90          72 / 108
Boltblaster                            Inherit                 40                48
ShredderGauntlet                       Inherit                 80                96
CanisterRopecaster                     Inherit                 60                72
SpecterGauntlet                        Inherit            60 / 90          72 / 108
GauntletRun                            Inherit            45 / 90          54 / 108
ToyBow                                 Inherit                 60                72
HeavyWeapons                           Inherit       60 / 70 / 80      72 / 84 / 96

[HunterBow]
Key                                    INI value        Stock (m)   Default cap (m)
HunterArrows                           Inherit                 60                72
AcidHunterArrows                       Inherit                 60                72
AdvancedHunterArrows                   Inherit                 60                72
FireHunterArrows                       Inherit                 60                72
FrostHunterArrows                      Inherit                 60                72
BerserkHunterArrows                    Inherit                 60                72
ShockHunterArrows                      Inherit                 60                72
PurgewaterHunterArrows                 Inherit                 60                72
AdvancedFrostHunterArrows              Inherit                 60                72
AdvancedShockHunterArrows              Inherit                 60                72
AdvancedFireHunterArrows               Inherit                 60                72
AdvancedPurgewaterHunterArrows         Inherit                 60                72
AdvancedAcidHunterArrows               Inherit                 60                72
PlasmaArrows                           Inherit                 60                72
AdvancedPlasmaPrecisionArrows          Inherit                 60                72
TargetingHunterArrows                  Inherit                 60                72
TrainingHunterArrows                   Inherit                 60                72
FireHunterArrowsAlternate              Inherit                 60                72
AcidHunterArrowsAlternate              Inherit                 60                72
ShockHunterArrowsAlternate             Inherit                 60                72
PlasmaArrowsAlternate                  Inherit                 60                72
FrostHunterArrowsAlternate             Inherit                 60                72
PurgewaterHunterArrowsAlternate        Inherit                 60                72

[WarriorBow]
Key                                    INI value        Stock (m)   Default cap (m)
LightArrows                            Inherit                 25                30
ShockLightArrows                       Inherit                 25                30
AcidLightArrows                        Inherit                 25                30
FrostLightArrows                       Inherit                 25                30
FireLightArrows                        Inherit                 25                30
AdhesiveLightArrows                    Inherit                 25                30
TrainingLightArrows                    Inherit                 25                30

[SharpshotBow]
Key                                    INI value        Stock (m)   Default cap (m)
PrecisionArrows                        Inherit                 90               108
KnockdownPrecisionArrows               Inherit                 90               108
TearPrecisionArrows                    Inherit                 90               108
PlasmaPrecisionArrows                  Inherit                 90               108
AdvancedPrecisionArrows                Inherit                 90               108
StrikethroughPrecisionArrows           Inherit                 90               108
AdvancedPlasmaPrecisionArrows          Inherit                 60                72
ElitePrecisionArrows                   Inherit                 90               108
AdvancedKnockdownPrecisionArrows       Inherit                 90               108

[Boltblaster]
Key                                    INI value        Stock (m)   Default cap (m)
Bolts                                  Inherit                 40                48
PlasmaBolts                            Inherit                 40                48
ShockBolts                             Inherit                 40                48
PiercingBolts                          Inherit                 40                48
FrostBolts                             Inherit                 40                48
AdvancedBolts                          Inherit                 40                48
ExplosiveBolts                         Inherit                 40                48

[ShredderGauntlet]
Key                                    INI value        Stock (m)   Default cap (m)
Shredders                              Inherit                 80                96
TearShredders                          Inherit                 80                96
PiercingShredders                      Inherit                 80                96
ShockShredders                         Inherit                 80                96
AcidShredders                          Inherit                 80                96
AdvancedShredders                      Inherit                 80                96

[CanisterRopecaster]
Key                                    INI value        Stock (m)   Default cap (m)
PlasmaCanisterHarpoons                 Inherit                 60                72
PurgewaterCanisterHarpoons             Inherit                 60                72
FireCanisterHarpoons                   Inherit                 60                72
AcidCanisterHarpoons                   Inherit                 60                72
ExplosiveCanisterHarpoons              Inherit                 60                72
ShockCanisterHarpoons                  Inherit                 60                72
FrostCanisterHarpoons                  Inherit                 60                72

[SpecterGauntlet]
Key                                    INI value        Stock (m)   Default cap (m)
Railgun                                Inherit                 90               108
ShardBarrage                           Inherit                 60                72

[GauntletRun]
Key                                    INI value        Stock (m)   Default cap (m)
GauntletStunArrow                      Inherit                 45                54
GauntletShockArrow                     Inherit                 45                54
GauntletTearArrow                      Inherit                 90               108

[ToyBow]
Key                                    INI value        Stock (m)   Default cap (m)
ToyArrows                              Inherit                 60                72
ToyArrowsAlternate                     Inherit                 60                72

[HeavyWeapons]
Key                                    INI value        Stock (m)   Default cap (m)
TremortuskShockCannon                  Inherit                 60                72
SlitherfangCoilBlaster                 Inherit                 70                84
PlasmaSpineLauncher                    Inherit                 60                72
DreadwingBombLauncher                  Inherit                 80                96
TremortuskPlasmaCannon                 Inherit                 70                84

[Techniques]
Key                                    INI value        Stock (m)   Default cap (m)
BracedShot                             Inherit                 90               108
KnockdownShot                          Inherit                 60                72
MeleeDetonator                         Inherit                 30                36
UltraShot                              Inherit                 40                48
PowerShredder                          Inherit                 80                96
ShredderMine                           Inherit                 80                96
Designator                             Inherit                 60                72
HighVolley                             Inherit            60 / 90          72 / 108

Remove

Disable Increased Weapon Ranges in Vortex and deploy. Manual users can remove
plugins\SharpshotRange.dll and plugins\WeaponRanges.ini. Keep
WeaponRanges.local.ini for a later reinstall or delete it to reset your choices.

Credits

Native Loader by ewanhowell5195. MinHook by Tsuda Kageyu and contributors.
The MinHook license is included as MinHook-LICENSE.txt.
OpenAI Codex generated the plug-in code and documentation.
