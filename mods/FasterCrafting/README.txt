Faster Crafting 0.1.1 | Playtest
Horizon Forbidden West Complete Edition for Windows | Steam 1.5.80.0

Hold the usual craft button on the weapon wheel, in the quick-use tool menu
or at a workbench. By default, the timer runs twice as fast and one hold crafts
as many whole batches of the selected item as the pouch and ingredients allow.
This includes Shredder Gauntlet discs, Ropecaster ropes and canister harpoons.

Each batch uses the game's recipe for that location, including any workbench
discounts. The on-screen cost is for one batch. A single hold can spend
several batches' worth of ingredients. Potions use the space left in the
shared pouch.

The game handles surplus. With seven spaces and a recipe that makes five,
two batches fill the seven spaces and send three items to the stash. If the
stash cannot accept the surplus, the mod stops before adding an extra batch
that would overflow. The first batch always follows the game's own rules.
There is a safety limit of 64 batches per timer for enlarged inventories.

Installation

Close Horizon. Install Horizon Forbidden West Native Loader, then import this
ZIP into Vortex, enable Faster Crafting and deploy. For a manual install, copy
the plugins folder beside HorizonForbiddenWest.exe.
https://www.nexusmods.com/horizonforbiddenwest/mods/223

Configuration

Edit plugins\FasterCrafting.ini and restart Horizon. In Vortex you can edit the
staging copy and redeploy. If updating from 0.1.0, use the new INI or copy its
[Workbench] section into your existing file. An older INI without this section
gives 2x workbench speed and one batch per hold.

[Ammo] controls the weapon wheel. [Tools] controls the quick-use menu.
[Workbench] has its own settings for ammo, potions and traps. Enabled=On
applies them by default. Enabled=Off restores normal workbench crafting
without changing the wheel or quick-use menu. Upgrade timers stay unchanged.

SpeedMultiplier=2.0 halves the normal hold time. Use 1.0 for normal speed or
another positive number for a different multiplier. Invalid values use 2.0.
CraftToLimit=On fills the pouch in one hold. Off gives one normal batch per
timer at the configured speed. Only On enables additional batches.

Playtest

At a workbench try Shredder or special Ropecaster ammo with space for more
than one batch. Check the cost, pouch and stash after one hold. Try a potion
with only a few shared slots free and a trap with limited ingredients.
Set [Workbench] CraftToLimit=Off to try a single batch in about 0.75 seconds.
Set Enabled=Off to compare the normal 1.5-second hold. Check the same ammo
on the weapon wheel with both workbench settings.

The startup status is in %TEMP%\HFW-FasterCrafting.log.

Uninstall

Close Horizon, disable Faster Crafting in Vortex and deploy. For a manual
install remove plugins\FasterCrafting.dll and plugins\FasterCrafting.ini.

Includes MinHook by Tsuda Kageyu and Hacker Disassembler Engine by Vyacheslav
Patkov. See MinHook-LICENSE.txt.
