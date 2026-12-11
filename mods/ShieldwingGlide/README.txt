Shieldwing Glide 1.2.0 | Playtest
Horizon Forbidden West Complete Edition for Windows | Steam build 1.5.80.0

This native plug-in applies the full Better Glide preset. It removes the
two-second deployment cooldown, sets the input speed range to 1–12 and
reduces maximum deceleration from 12 to 6. Gravity defaults to -1.

The Sunwing and Waterwing also fly 25% faster by default. You can adjust
forward travel, diving and hovering separately.

Installation

Close the game. Install this ZIP in Vortex, enable Shieldwing Glide and
deploy. When upgrading, keep a copy of your custom gravity value and reapply
it after deployment. Use your existing Native Loader installation.
For manual installation,
copy the plugins folder from the ZIP into the folder with HorizonForbiddenWest.exe.
The two installed files are ShieldwingGlide.dll and ShieldwingGlide.ini.

If you previously packed a ShieldWing Plus or Pro asset mod, remove it
using the packer that installed it so only one mod controls glide handling.

Configuration

Edit Gravity under [Shieldwing] in plugins\ShieldwingGlide.ini with the game
closed. Gravity=-1 gives the original Better Glide preset. Setting Gravity=-4
uses the stock descent gravity with Better Glide handling.
For a much flatter glide, try -0.01. Zero removes the Shieldwing's downward
gravity contribution and positive values apply it upward. A missing or
invalid value uses -1. Restart the game after editing.

In [FlyingMounts], enter the percentage increase for each kind of movement.
25 means 1.25 times stock speed. 0 restores stock speed for that setting.

  ForwardSpeedPercent    Horizontal travel during normal flight.
  DiveSpeedPercent       Downward travel during normal flight.
  HoverSpeedPercent      All movement while hovering, including ascent and descent.

For example, ForwardSpeedPercent=50, DiveSpeedPercent=0 and HoverSpeedPercent=25
give 50% faster forward travel, stock dive descent and 25% faster hover movement.
On a diagonal dive, forward and downward movement use their respective settings.
The Waterwing uses its normal swimming controls underwater.
Use a number from 0 through 200 (up to 3 times stock speed). Decimals are
supported. A missing, invalid or out-of-range value uses 25
for that setting. The settings take effect when the game starts.

Removal

Close the game, disable Shieldwing Glide in Vortex and deploy. For a manual
installation, remove ShieldwingGlide.dll and ShieldwingGlide.ini from plugins.

Credits

Johnny Dazzling created the ShieldWing Plus presets used for comparison.
https://www.nexusmods.com/horizonforbiddenwest/mods/163
Native Loader by ewanhowell5195.
https://www.nexusmods.com/horizonforbiddenwest/mods/223
