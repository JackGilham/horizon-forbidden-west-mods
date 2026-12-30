Shieldwing Glide 1.3.0 | Playtest
Horizon Forbidden West Complete Edition for Windows | Steam build 1.5.80.0

This native plug-in applies the full Better Glide preset. It removes the
two-second deployment cooldown, sets the input speed range to 1–12 and
reduces maximum deceleration from 12 to 6. Gravity defaults to -1.

Mount speeds have moved to the optional Faster Mounts plug-in. Upgrading
from 1.2.0 restores stock mount speeds unless you install Faster Mounts.
The old [FlyingMounts] section is ignored.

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

Removal

Close the game, disable Shieldwing Glide in Vortex and deploy. For a manual
installation, remove ShieldwingGlide.dll and ShieldwingGlide.ini from plugins.

Credits

Johnny Dazzling created the ShieldWing Plus presets used for comparison.
https://www.nexusmods.com/horizonforbiddenwest/mods/163
Native Loader by ewanhowell5195.
https://www.nexusmods.com/horizonforbiddenwest/mods/223
