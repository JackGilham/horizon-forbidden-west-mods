Faster Mounts 0.1.0 | Playtest
Horizon Forbidden West Complete Edition for Windows | Steam build 1.5.80.0

Aloy's mounts travel 30% faster by default, from a walk to a dash. Each
mount has its own settings. Gauntlet Runs keep the game's usual speeds.

Installation

Close the game. Install Native Loader if you do not already use it.
https://www.nexusmods.com/horizonforbiddenwest/mods/223
Install this ZIP in Vortex, enable Faster Mounts and deploy. For a manual
installation, copy the plugins folder beside HorizonForbiddenWest.exe.

Upgrading from Shieldwing Glide 1.2.0

Save your Gravity value first. Replace Shieldwing Glide 1.2.0 with 1.3.0
or disable it before installing Faster Mounts. Version 1.2.0 already changes
flight and will conflict. Reapply your Gravity value in ShieldwingGlide.ini
if you keep the glider mod. Both plug-ins can be used independently.

To keep your old flight tuning, copy ForwardSpeedPercent, DiveSpeedPercent
and HoverSpeedPercent into both [Sunwing] and [Waterwing] in FasterMounts.ini.
Set ClimbSpeedPercent to 0 to keep the old climbing speed.

Configuration

Edit plugins\FasterMounts.ini with the game closed. Each speed value is an
increase over the original speed. Use 0 for stock, 30 for 1.3 times stock
or 100 for double. Decimals are supported from 0 through 200. A missing,
invalid or out-of-range speed uses 30. Restart the game after editing.

[General]
EnableDuringRaces=Off keeps Gauntlet Runs at stock speed. Set it to On to
apply your Charger settings to Aloy's race mount. Other racers keep their
usual speeds. A missing or unrecognised value leaves the increase off.

[Charger] and [Bristleback]
WalkSpeedPercent, TrotSpeedPercent, CanterSpeedPercent, GallopSpeedPercent
and DashSpeedPercent control the five riding gaits separately.

[Clawstrider]
WalkSpeedPercent, JogSpeedPercent and FastJogSpeedPercent control its three
gaits. The elemental variants use the same settings as their base machine.

[Sunwing] and [Waterwing]
GroundSpeedPercent controls movement on foot while mounted.
ForwardSpeedPercent controls horizontal travel in flight.
ClimbSpeedPercent and DiveSpeedPercent control upward and downward travel.
HoverSpeedPercent controls all movement while hovering.
On a diagonal dive, forward travel and descent use their own settings.

[Waterwing] also has underwater settings.
SwimSpeedPercent controls horizontal swimming.
SwimUpSpeedPercent and SwimDownSpeedPercent control ascent and descent.
UnderwaterHoverSpeedPercent controls all movement while hovering underwater.

[Skiff]
ForwardSpeedPercent and ReverseSpeedPercent tune the two propulsion curves
for the skiff you steer in Burning Shores. Each setting scales the speed
range and thrust of its curve. Actual speed depends on water resistance,
turning and contact with the shore. The skiff's travel time still needs
checking in game. Dragging the skiff and scripted boat rides are unchanged.

Playtest

On the road outside Chainscrape, time a steady ride between two landmarks
at the same gait with 0 and 30. A 13-second run at stock speed should take
about 10 seconds at +30%. Check slow travel, full speed, turning and jumping.
Large increases may cause foot sliding or make tight turns harder.

Try the Dry Yearn Gauntlet Run with the default settings. Check that the
boost returns when you leave the race and ride a normal mount. Restart with
EnableDuringRaces=On to check the difference on the same course.

Near Fleet's End, check level flight, climbing, diving, hovering and swimming.
Compare skiff runs in both directions in clear water, away from the docks.
For diagnostics, open %TEMP%\HFW-FasterMounts.log after playing. It records
startup status, the first use of each riding gait, flight and swimming
modes, race exclusions and the skiff curve settings. These entries show
which settings were applied. They do not measure actual travel speed.

Removal

Close the game, disable Faster Mounts in Vortex and deploy. For a manual
installation, remove FasterMounts.dll and FasterMounts.ini from plugins.

Credits

Native Loader by ewanhowell5195
https://www.nexusmods.com/horizonforbiddenwest/mods/223
Odradek by ShadelessFox and contributors
https://github.com/ShadelessFox/odradek
