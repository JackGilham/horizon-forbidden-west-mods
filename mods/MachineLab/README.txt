Machine Lab 0.1.0 | Private development build

Install with Vortex while Horizon Forbidden West is closed. Enable and
deploy Machine Lab, then start the game. Requires the Decima native plugin
loader and Steam Complete Edition 1.5.80.0. To spawn the six field test
variants, enable Purgewater Snapmaw 0.2.3 alongside Machine Lab.

Load a save, stand on open ground and turn Aloy toward the intended spot.
Press Ctrl+F6 during gameplay. "Field test variants" shows the six modded
loadouts first. Choose "All machines" to search the full catalogue, or
choose a family to compare its varieties. Search ignores letter case.

Select a row and choose "Spawn 30 m ahead". Double-clicking the row or
pressing Enter on it also spawns. The panel closes and the game streams
the selected loadout. Distance follows Aloy's facing on the horizontal
plane when you request the spawn. Placement requires a surface at that
spot. If you travel away during streaming, the lab cancels the request.
Reopen with Ctrl+F6 to read the result. Escape returns to gameplay.

"Remove last spawn" targets the latest machine successfully created by the
lab in the current world. Remove each machine before spawning the next if
you want to test them individually. Loading a different world clears the
selection. The special loadouts include machines used by scripted missions;
their encounters may require their original location and quest scripting.

"Godmode" enables damage immunity for Aloy. "Infinite ammo" keeps the
game from consuming her reserve ammunition. Bring at least one round of
each type you want to test. Magazine reloads and crafting still work as
usual. Click either control again to release it. Both start off at launch.

Field test variants

Purgewater Snapmaw | Watch the mortar trail; rupture its blue throat sac
to Drench the Snapmaw and disable the mortar.
Shock Grazer | Shoot one of its four Sparkers with a Shock Arrow.
Fire Lancehorn | Shoot an exposed rear Blaze Canister with a Fire Arrow.
Acid Widemaw | Let it spit. Look for the Acid impact and lingering pool.
Frost Shell-Walker | Watch the launcher fire Frost, then detach the claw.
Shock Ravager | Leave its cannon mounted to test its Shock rounds.

The current session log is in %TEMP%\MachineLab.log. It records the chosen
loadout and reports when the game creates or removes the machine, when a
request times out, or when the world changes.

Build from source with the repository's normal package.py command and
the extra arguments --only MachineLab. The ZIP is written to mods/dev.
