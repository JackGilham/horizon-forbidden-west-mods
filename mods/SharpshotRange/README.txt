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
Vortex deploys WeaponRanges.ini, which lists all supported keys. Put only
your changes in the personal file and restart the game. Set RangeMultiplier
under [Defaults] to 1 to restore stock for inherited caps. Existing personal
overrides still apply. Set family and technique overrides to Inherit to have
them follow the multiplier. For example:

[Families]
SharpshotBow=120

[SharpshotBow]
AdvancedPlasmaPrecisionArrows=105.5

This gives the other Sharpshot arrows 120 m and Advanced Plasma Precision
Arrows 105.5 m. A family set to Stock keeps each ammo's original cap.
Families, individual ammo and techniques accept a positive distance, Stock
for the original cap or Inherit to follow the applicable default. The
personal file takes priority over the
distributed file for the same key. Ammo-specific settings take priority over
family settings. An invalid entry leaves its previous valid setting in effect.

Remove

Disable Increased Weapon Ranges in Vortex and deploy. Manual users can remove
plugins\SharpshotRange.dll and plugins\WeaponRanges.ini. Keep
WeaponRanges.local.ini for a later reinstall or delete it to reset your choices.

Credits

Native Loader by ewanhowell5195. MinHook by Tsuda Kageyu and contributors.
The MinHook license is included as MinHook-LICENSE.txt.
OpenAI Codex generated the plug-in code and documentation.
