Second Weapon Wheel 1.1.3
Horizon Forbidden West Complete Edition for Windows | Steam 1.5.80.0

Second Weapon Wheel adds six weapon slots on a second page of Aloy's weapon
wheel. Wheel I starts with the weapons you have equipped. Wheel II starts
empty. Both pages use the game's ammo, crafting and weapon techniques.

Installation
Close the game and install Horizon Forbidden West Native Loader with winmm.dll
beside HorizonForbiddenWest.exe. In Vortex, install the ZIP, enable Second
Weapon Wheel and deploy. For a manual install, copy the plugins folder from
the ZIP beside HorizonForbiddenWest.exe.

Using the wheels
1. Open Inventory > Weapons. Select a carried weapon and choose Equip.
2. In the slot picker, the numeral above the center prompt shows your current
   wheel. Press L on keyboard, RT on Xbox or R2 on PlayStation to change it.
3. Highlight a sector and confirm. If that weapon was on the other wheel,
   its previous slot becomes empty. Other weapons keep their positions.
   Canceling the assignment leaves the weapon in its previous slot.
4. During gameplay, hold the weapon wheel open and tap the same binding.
   I or II appears above the weapon portrait. Aim and release to select a
   weapon and ammo, or use the usual controls to craft or select a technique.
   With the mouse, you can leave the cursor over the same slot when switching
   pages. Releasing the wheel selects the weapon shown in the center.

Switching pages in the picker changes the active equipped set immediately.
Inventory, the carried side of the stash and a trader's Sell screen show one
numeral and slot icon per assigned weapon. Two copies of a weapon can be
assigned independently.
Storing a weapon frees its slot. To use it again, retrieve it and assign it
from Inventory. If you sell a weapon or no longer carry it, its slot is
emptied when you switch to that wheel.

Quick Swap
Enable the game's Quick Swap setting. On Wheel I, highlight a weapon and
ammo type and use the game's Set Quick Swap control. Switch to Wheel II
and mark a different choice. Close the wheel and tap the normal weapon
wheel button to use the active page's Quick Swap. Marking the same choice
again clears it on that page. With no mark, or when already using the
marked choice, the game uses that wheel's previous weapon and ammo.
Moving a weapon to another sector on the same wheel keeps its mark.
Removing the weapon from that wheel clears its mark.

Controls
With the game closed, edit plugins\SecondWeaponWheel.ini. Under [Keyboard]
or [Controller], set Toggle to a control that is free in both the open wheel
and the Inventory picker. Restart the game to apply your changes.

Keyboard defaults to Toggle=L. For a mouse-wheel click, use Toggle=Mouse3.
Mouse4 and Mouse5 are the side buttons. WheelUp and WheelDown bind the two
scroll directions. Controller defaults to Toggle=RT (R2 on PlayStation).
Set Toggle=None under a device section to disable its shortcut.

Upgrading from a playtest
Replace the earlier version in Vortex and deploy. If you have custom
bindings, keep your INI. The old 0.1.0 keyboard default was K.
Open Inventory > Weapons or the gameplay wheel after loading. If an old
layout assigned a weapon to both wheels, Wheel I keeps it. If a weapon
was already stashed under 0.1.4 or earlier, open the stash once to clear
its old slots.

Saves and troubleshooting
The active equipped set is part of the normal game save. The mod stores
both layouts and their Quick Swap choices in
%LOCALAPPDATA%\HFW Second Weapon Wheel\loadouts-v3.bin and
identifies each weapon by instance, including its upgrades and coils.
Saves with the same equipped melee weapon and slot order can share layouts.
A new spear or unrecognised layout can start a new pair.
Version 1.1.0 imports loadouts.bin on first use and keeps that file for
1.0.0. A downgrade uses the layouts from before the upgrade.

Fixed challenge loadouts can temporarily block a switch. Heavy weapons use
a separate game system. "A saved weapon is unavailable" usually means the
game is still loading a weapon you carry. Wait a moment and switch again. If
a switch is interrupted, follow the on-screen prompt to restore the wheel.
For support, include the affected slots and %TEMP%\HFW-SecondWeaponWheel.log.

Uninstall
Select the wheel you want to keep equipped and close the game. Disable the
mod in Vortex and deploy. For a manual install, remove SecondWeaponWheel.dll
and SecondWeaponWheel.ini from plugins.
