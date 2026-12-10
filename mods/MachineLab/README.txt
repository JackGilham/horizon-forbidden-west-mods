Machine Lab 0.1.1 | Private development build

Install with Vortex while Horizon Forbidden West is closed. Enable and
deploy Machine Lab, then start the game. Requires the Decima native plugin
loader and Steam Complete Edition 1.5.80.0. To spawn the six field test
variants, enable Purgewater Snapmaw 0.2.4 alongside Machine Lab.

Load a save, stand on open ground and turn Aloy toward the intended spot.
Press F6 during gameplay. "Field test variants" shows the six modded
loadouts first. Choose "All machines" to search the full catalogue, or
choose a family to compare its varieties. Search ignores letter case.

Use Left/Right to choose a family and Up/Down to select a machine. Page
Up/Down moves through the list. Press / to search. Insert spawns the
selected loadout and Delete removes the last lab spawn. Home toggles
godmode and End toggles infinite ammo. F6 closes the HUD. The game keeps
running and the mouse stays with the camera throughout.

Spawn distance follows Aloy's facing on the horizontal plane when you
request the spawn. Placement requires a surface at that spot. If you
travel away during streaming, the lab cancels the request.
The HUD shows the result when the game confirms the spawn.

"Remove last spawn" targets the latest machine successfully created by the
lab in the current world. Remove each machine before spawning the next if
you want to test them individually. Loading a different world clears the
selection. The special loadouts include machines used by scripted missions;
their encounters may require their original location and quest scripting.

"Godmode" enables damage immunity for Aloy. "Infinite ammo" keeps the
game from consuming her reserve ammunition. Bring at least one round of
each type you want to test. Magazine reloads and crafting still work as
usual. Press the same key again to release a control. Both start off at launch.

Field test variants

Purgewater Snapmaw | Watch the mortar trail; rupture its blue throat sac
to Drench the Snapmaw and disable the mortar.
Shock Grazer | Shoot one of its four Sparkers with a Shock Arrow.
Fire Lancehorn | Shoot an exposed rear Blaze Canister with a Fire Arrow.
Acid Widemaw | Look for the Acid projectile trail and lingering pool.
Rupture its Acid Sac, or leave it intact to harvest three Metalbite.
Frost Shell-Walker | Look for the mounted crate before opening fire.
Watch the launcher fire Frost, then detach the claw.
Shock Ravager | Leave its cannon mounted to test its Shock rounds.

The current session log is in %TEMP%\MachineLab.log. It records the chosen
loadout and reports when the game creates or removes the machine, when a
request times out, or when the world changes.

Build from source with the repository's normal package.py command and
the extra arguments --only MachineLab. The ZIP is written to mods/dev.
