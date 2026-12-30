Untimed Challenges 1.2.0
Horizon Forbidden West Complete Edition for Steam, game version 1.5.80.0

Arena - Win the fight to earn any unclaimed rewards, even after the target
time. You still pay the entry fee. The game records your actual finish time.

Hunting Grounds - Finish the trial objectives at your own pace to earn Full
Stripes. The trial can continue past the Quarter Stripes cutoff.

Melee Pits - Take as long as you need to land the required moves or beat the
Pit Master. The usual move order and other failure conditions still apply.

Settings

Edit plugins\UntimedArena.ini and restart the game. Each section has its own
two switches. All six default to On.

  [Arena]           [HuntingGrounds]     [MeleePits]
  Untimed=On        Untimed=On           Untimed=On
  HideClock=On      HideClock=On         HideClock=On

Untimed=On applies the change described above. HideClock=On hides the clock
during the challenge. It does not change the time limit or hide results.
To see how long you take without racing the clock, set only HideClock to Off.
Set both switches to Off in a section to restore that activity's usual rules
and clock. With Untimed=Off and HideClock=On, deadlines still apply unseen.

Upgrading from Untimed Arena Medals or Untimed Hunting Ground Stripes

Close the game. Replace the previous Arena release. The DLL keeps its old
name so it replaces the existing file.

Disable the separate Untimed Hunting Ground Stripes mod and deploy, or remove
plugins\UntimedHuntingGrounds.dll for a manual install. If left enabled, that
mod can still award Full Stripes with Untimed switched Off here.

Upgrading from the standalone installer

Close the game. Run the original UntimedArena.exe, select HorizonForbiddenWest.exe
if prompted and confirm removal. This restores the signed Steam
executable. If the installer offers to install the mod, choose No. The original
executable is already in place. Complete this step before installing the plug-in
so disabling the plug-in will restore the original Arena rules for future fights.

Install the shared loader once

If you already use Native Loader 1.1 or DecimaLoader 1.0.0, keep that loader.
For a fresh setup, download the main Native Loader file and copy its winmm.dll
beside HorizonForbiddenWest.exe. The mod uses the loader's legacy plugins folder.
Download Native Loader from the author's page.
https://www.nexusmods.com/horizonforbiddenwest/mods/223?tab=files

If using the older DecimaLoader, create a plugins folder beside the game
executable and leave it there while that loader is installed. When using
Vortex, copy this README into that folder by hand once. DecimaLoader needs the
folder to exist on every launch and this file keeps it in place during a purge.
https://github.com/Fexty12573/DecimaLoader/releases/tag/1.0.0

Manual installation

Close the game. Copy the plugins folder from the ZIP into the folder containing
HorizonForbiddenWest.exe. You should have both plugins\UntimedArena.dll and
plugins\UntimedArena.ini. Start the game normally.

To disable, close the game and rename UntimedArena.dll to UntimedArena.dll.off.
Restore the original name to enable it again. To uninstall, remove both files.
Rewards already earned stay in your save.

Vortex installation

Manage Horizon Forbidden West Complete Edition in Vortex with its game extension.
On the Mods page, choose Install From File and select this ZIP. Enable Untimed
Challenges and select Deploy Mods. Close the game before toggling the mod.
To turn it off, disable Untimed Challenges, deploy again and relaunch.
https://www.nexusmods.com/site/mods/844
