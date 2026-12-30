Ghost Progression 1.0.3
Horizon Forbidden West Complete Edition for Windows | Native Loader 1.1

Makes leveling up useful again after 60. Every level past 60 takes 100,000 XP
and earns one Ghost Point to spend on permanent stat upgrades. A character who
is already past level 60 gets the points for those levels too, so a level 70
character starts with ten. You can browse the upgrades before level 61.

Opening Ghost Levels

Open the Notebook and choose Skills. On the screen with the six skill trees,
look for Ghost Levels at the bottom right. Click the prompt with the mouse,
press V on a keyboard, or press the right stick on a controller.

Spending and refunding points

Move between upgrades with the mouse, movement keys or a controller. The skill
card on the right shows what the selected upgrade does, its current bonus and,
in green, what the next level gives. Its five bars fill as you reach the levels
that add the full amount.

Hold Accept for one second to spend a point on the selected upgrade. With the
mouse, hold the button on the upgrade or on the Spend Point prompt. Hold again
for each further point. Letting go early keeps your point.

Choose Refund Point in the button legend to return one point. Back returns to
Skills. Ghost Points have their own balance. You can use ordinary skill points
and equip Valor Surges in their usual trees.

For a full respec, enter any ordinary tree and choose Reset Skills. The
prompt includes the number of Ghost Points that will be returned. Confirm
to reset both ordinary skills and all Ghost ranks. Cancel to keep both.
Reset Skills is also available when you have spent only Ghost Points.

Upgrades

Upgrade                 Each of the first five levels adds
----------------------  --------------------------------------------------
Maximum Health          30 health
Berry Healing           10% more healing per medicinal berry
Valor Gain              6% more Valor earned
Maximum Concentration   8% Concentration capacity
Concentration Regen     8% faster Concentration recovery
Bow Impact Damage       4% more Hunter, Warrior and Sharpshot Bow impact
Component Tear          8% more weapon component tear
Weapon Stamina Regen    6% faster weapon stamina recovery
Elemental Buildup       6% more elemental weapon buildup
Tripcaster Damage       10% more damage from Tripcaster hits
Spear Damage            8% more spear melee damage
Knockdown Buildup       8% more knockdown buildup on weapon impact
Silent Strike Damage    10% more Silent Strike damage
Overridden Machines     12% more damage by a machine overridden by Aloy

From level six onward, a point adds half the amount shown. Five levels in
bow impact give +20% and ten give +30%. Additional Concentration time
depends on the game's drain rate. Changing maximum health or Concentration
capacity preserves the fraction of the meter you currently have.

Ranks are stored in the character's save and included in New Game+ transfer.
The new menu text is in English.

Installation

Version 1.0.3 addresses a startup conflict with Ammo Swap. If you use
Ammo Swap, leave it installed in its usual nativemods\HFWAmmoSwap folder.
Ghost Progression still goes in plugins. Neither mod needs a new save.

Ghost Progression now checks the game functions it needs at startup, so a
different executable can work if those functions are compatible. Steam
1.5.80.0 is the reference build. Other builds are unverified.

1. Close the game and open the folder containing HorizonForbiddenWest.exe.
   In Steam, choose Manage > Browse local files.
2. Install Native Loader once. Place winmm.dll beside the game executable.
   https://www.nexusmods.com/horizonforbiddenwest/mods/223
3. In Vortex, install this ZIP, enable Ghost Progression and choose Deploy
   Mods. If upgrading, replace the previous version. Spent points carry over.

For a manual installation, copy the plugins folder from the ZIP into the
game folder.

Removal

Refund your Ghost Points and make a manual save. Then close the game, disable
or remove Ghost Progression in Vortex, and deploy. For a manual installation,
remove GhostProgression.dll from plugins.

Troubleshooting

If Ghost Levels is missing, open the Skills overview, then press Windows + R
and enter %TEMP%\GhostProgression.log. Include the contents of the latest
log, your store and your game version when reporting a problem. If the file
is missing or out of date, check Native Loader and plugins\GhostProgression.dll.

Credits

Native Loader by ewanhowell5195. MinHook by Tsuda Kageyu and contributors.
Odradek by ShadelessFox and contributors. OpenAI Codex and Claude Code
generated the plug-in code and documentation.
