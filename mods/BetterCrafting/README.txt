Better Crafting 1.0.2
Horizon Forbidden West Complete Edition for Windows | Steam 1.5.80.0

Hold the usual craft button on the weapon wheel, in the quick-use tool menu
or at a workbench. By default, crafting takes half the usual time and one
hold fills your pouch as far as your supplies allow.

By default, the weapon wheel and workbench take matching
ammo from your stash wherever you are. Only the selected ammo type moves,
up to the pouch limit. If that fills the pouch, you spend no ingredients.
Otherwise the game crafts whole batches for the space left. You can still
take stored ammo when you lack the materials for a batch. Cancelling a hold
leaves the stash alone.

The weapon wheel shows the result of each full-pouch hold. For example,
"+3 from stash" means you took three stored arrows and spent no materials.
"+5 Crafted, +3 from stash" means you made five new arrows and took three
stored ones. The crafted count includes any spare arrows sent to the stash.
The usual inventory notifications still show withdrawals and crafting
separately.

This includes Shredder Gauntlet discs, Ropecaster ropes and canister harpoons.
Potions and traps still craft without pulling finished items from the stash.

Each batch uses the game's recipe for that location, including any workbench
discounts. The on-screen cost is for one batch. A single hold can spend
several batches' worth of ingredients. Potions use the space left in the
shared pouch.

With seven spaces, three stored arrows and a recipe that makes five, one
hold takes the three arrows, crafts one batch and sends one spare arrow
back to the stash. After a withdrawal or a completed batch, the mod skips
any further batch that would waste items because the stash can't take them.
With no stored ammo, the first batch uses the game's usual overflow rules.
There is a safety limit of 64 batches per timer for enlarged inventories.

Installation

Close Horizon. Install Native Loader with winmm.dll beside HorizonForbiddenWest.exe.
https://www.nexusmods.com/horizonforbiddenwest/mods/223

Vortex - Install the ZIP, enable Better Crafting and deploy.
Manual - Copy the plugins folder from the ZIP into the game folder. You
should have plugins\BetterCrafting.dll and plugins\BetterCrafting.ini.

Configuration

Edit plugins\BetterCrafting.ini and restart Horizon. In Vortex you can edit
the copy in the mod's staging folder and redeploy.

[Ammo] controls the weapon wheel. [Tools] controls the quick-use menu.
[Workbench] has its own settings for ammo, potions and traps. Enabled=On
applies them by default. Enabled=Off restores normal workbench crafting
without changing the wheel or quick-use menu.

SpeedMultiplier=2.0 halves the normal hold time. Use 1.0 for normal speed or
another positive number for a different multiplier. Invalid values use 2.0.
CraftToLimit=On fills the pouch in one hold. CraftToLimit=Off makes one
normal batch per timer at the configured speed and never withdraws stored
ammo, regardless of UseStash. To make one potion or trap at a time at twice
the normal speed, set CraftToLimit=Off under [Tools].

UseStash=1 takes stored ammo first when CraftToLimit=On. UseStash=0 fills
the pouch by crafting alone. Each batch still costs the usual materials
and spare ammo can still go into the stash. Set UseStash separately under
[Ammo] for the wheel and [Workbench] for the workbench. To disable both,
set both values to 0. Older INIs without the key default to 1. This option
has no effect on potions or traps.

The startup status is in %TEMP%\HFW-BetterCrafting.log.

Uninstall

Close Horizon, disable Better Crafting in Vortex and deploy. For a manual
install remove plugins\BetterCrafting.dll and plugins\BetterCrafting.ini.

Includes MinHook by Tsuda Kageyu and Hacker Disassembler Engine by Vyacheslav
Patkov. See MinHook-LICENSE.txt.
