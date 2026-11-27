Weapon Ranges 2.0.1
Horizon Forbidden West Complete Edition | Steam 1.5.80.0

Hold the weapon wheel open and highlight an ammo type. Its normal projectile's
maximum travel distance appears beside its name in the game's own font, for
example "Hunter Arrows · 60 m". Releasing the wheel or switching to a binding
rope, tripwire, or bomb restores the usual label. The game controls the wheel
for both keyboard and controller.

Ranges

Stock settings keep each projectile's own distance. Forgefall's Plasma
Precision Arrows travel 90 m and its Advanced Plasma Precision Arrows travel
60 m. The INI lists the stock metres for each supported entry.

The configurable families are Hunter Bow, Warrior Bow, Sharpshot Bow,
Boltblaster, Shredder Gauntlet, Canister Ropecaster, Specter Gauntlet,
Gauntlet Run arrows, Toy Bow and pickup heavy weapons. Shredder lifetime, projectile drop, aim,
accuracy and weapon techniques can affect how far a shot actually hits.
Eight techniques fire their own capped projectiles. Set BracedShot,
KnockdownShot, MeleeDetonator, UltraShot, PowerShredder, ShredderMine,
Designator or HighVolley under [Techniques] to change them. Each stays at its stock cap
when changing a weapon family. The wheel displays the highlighted ammunition even when a separate technique is equipped.

The five pickup weapons have settings under [HeavyWeapons]. Set HeavyWeapons
under [Families] to change all five, or set a weapon such as DreadwingBombLauncher
individually. Aloy carries these in her hands, so they have no wheel readout.
The cap applies to the projectile asset, including another wielder using the
same weapon and ammo.

Install or upgrade

1. Close Horizon. Install Native Loader once with winmm.dll next to
   HorizonForbiddenWest.exe. https://www.nexusmods.com/horizonforbiddenwest/mods/223
2. In Vortex, disable the old Sharpshot Range entry if present. Install
   Weapon Ranges, enable it and deploy. Both versions use SharpshotRange.dll
   so that existing Extended Focus installations can still recognize it.
3. For a manual installation, copy the plugins folder from this ZIP into the
   game folder. This replaces the previous SharpshotRange.dll.
4. To carry over a custom 1.x distance, use the value from RangeMetres in
   SharpshotRange.ini as SharpshotBow in the personal file described below.

Configure

Create plugins\WeaponRanges.local.ini next to the DLL in your game folder.
Vortex deploys WeaponRanges.ini, which lists all supported keys. Put only
your changes in the personal file and restart the game. For example:

[Families]
SharpshotBow=120

[SharpshotBow]
AdvancedPlasmaPrecisionArrows=105.5

This gives the other Sharpshot arrows 120 m and Advanced Plasma Precision
Arrows 105.5 m. A family set to Stock keeps each ammo's original cap.
Individual ammo accepts a positive distance, Stock for its original value, or
Inherit for its family setting. The personal file takes priority over the
distributed file for the same key. Ammo-specific settings take priority over
family settings. An invalid entry leaves its previous valid setting in effect.

Remove

Disable Weapon Ranges in Vortex and deploy. Manual users can remove
plugins\SharpshotRange.dll and plugins\WeaponRanges.ini. Keep
WeaponRanges.local.ini for a later reinstall or delete it to reset your choices.

Credits

Native Loader by ewanhowell5195. MinHook license included.
OpenAI Codex generated the plug-in code and documentation.
