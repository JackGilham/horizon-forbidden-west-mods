Machine Lab 0.5.1 | Private development build

Install with Vortex while Horizon Forbidden West is closed. Enable and
deploy Machine Lab, then start the game. Requires the Decima native plugin
loader and Steam Complete Edition 1.5.80.0. To spawn the six field test
variants, enable Purgewater Snapmaw alongside Machine Lab. Materials
and stock machines work independently of that mod.

Press F6 during gameplay to open or close Machine Lab. Tab switches
between machines and crafting materials. Switching tabs or closing the
lab clears the filter. Each list keeps its group and selected item.
The game keeps running and the mouse stays with the camera.

Tap or hold Up/Down to select a row and Left/Right to change groups.
Tap or hold Page Up/Down to move seven rows at a time. Insert, Delete,
Home and End act once per press.

Start typing a name to filter the current group. While the lab is open,
letter keys, including WASD, go to the filter. Search ignores letter
case. Backspace erases a character. Enter keeps the filter and lets you
type a material quantity. Press / to edit the filter or keep typing
letters to narrow it down. Esc while searching clears the filter.

Build a machine

Make a separate manual save before testing. The game keeps running.
Press F6 and select a base on the machine list. Right from Field test
variants opens All machines. Type Thunderjaw, highlight the regular
Thunderjaw and press F2. Turn off Disc Launcher - Left with Space,
leave the right launcher fitted and press Insert. Look at both shoulders
from behind the machine. The left launcher should be missing.

Up/Down or Page Up/Down selects pieces. Left/Right switches between
All parts, Weapons, Systems, Armor and Changes. Type to filter, then
press Enter to keep the results. Space toggles one piece. F1 strips
all matching parts across every page, or fits them when none are fitted.
F2 restores the base parts and keeps your riding preference. Esc clears
a filter or goes back. Delete works on the main machine list.

The editor covers 135 loadouts with 6,174 choices across their rigs.
Horus, Tallneck and Frog (Corruptor field guide) have no editable list.
Changes apply only to lab spawns. Removing a weapon in the editor
does not create a loose pickup.

Try an Apex Slitherfang with two Purgewater Sacs. Filter for SAC,
press Enter, then fit Purgewater Sac 1. The editor removes Metalbite
Sac 1 from that mount and leaves Purgewater Sac 2 in place. The same
paired mounts are available on the Enraged Apex and Rebel Slitherfang.

Swap components between machines

Try a Thunderjaw with a Ravager Cannon on its left shoulder. Pick an
open area, for example the flats outside Scalding Spear. Face away
from the settlement and leave room for a large machine 30 m ahead.

1. Select Thunderjaw, press F2 and highlight Disc Launcher - Left.
2. Press F5. Type RAVAGER CANNON. Highlight the row with Ravager
   on the right, then press Enter. This also fits an empty slot.
3. Leave the right Disc Launcher as it is for comparison. Press F4
   to save your design or Insert to spawn it. Close the lab with F6.
4. Look from behind the machine. Check the left cannon follows
   the shoulder as it turns. The right launcher should be unchanged.

F5 opens all donor categories on any editable point. Search by part,
machine or both in either order. Left/Right switches groups. Enter
installs the highlighted part. F1 in the donor list returns that point
to its own model. F5 cancels. Esc clears search first, then goes back.
The Changes group includes swaps. Highlight a Swap row to see the
donor's name. Stripping a piece clears its donor. F2 resets all pieces.

Mix donors freely, reuse a piece on several points, or take a different
piece from the same machine. Each point holds one component. The
catalogue contains 5,966 rigid choices from 136 loadouts, including
5,769 from the stock game. Variants can share the same appearance.
The six field variants require Purgewater Snapmaw as donors too.
Parts bound to the donor's skeleton cannot be borrowed. The list
omits the current point's original model.

Attacks and tear-off drops (experimental)

Look below the highlighted donor for its attack and drop. Fit the part,
then press Home on its row in the parts editor to switch that weapon
off or on. F4 saves the switch. On the main list Home still controls
godmode. An older design starts with its supported weapons on.

Try an Apex Fire Bristleback on open ground outside Scalding Spear.
Fit an Apex Thunderjaw Rapidfire Cannon to the left tusk and an Apex
Slaughterspine Spinetail Lancer to the right. A saved version of this
combination can spawn directly from F3. For the first test, press Home
on the main list for godmode. It does not disable enemy attacks. Give
the model a moment to load, then check that both tusks have changed.
Close the menu and get the machine's attention from 25 to 35 metres.
Watch for an amber cannon sight and a purple laser sight closing in
at the muzzles. Dodge sideways as the marks converge. Try solid cover,
then tear one weapon off and check its pickup and the remaining weapon.
Turn godmode off again with Home on the main list when finished.

The lab handles 21 rigid weapon choices across the Rapidfire Cannon,
Ravager Cannon, Dart Gun, Spinetail Lancer and Specter Prime Pulse
Cannon families. It uses the source's damage settings, range and
firing interval. The chassis handles movement and spotting Aloy.
The lab animates a projected sight and tracer in a transparent overlay.
The sight must stay on screen for a full charge. A shot requires both
the donor mesh in the game's draw list and a displayed firing effect.
Keep the machine in view. Use borderless windowed mode for the overlay.
A one-shot native muzzle flash plays where supported. The host has no
donor firing animation. The overlay has no game depth buffer or audio.

The Rapidfire Cannon charges for one second and needs at least 20 m.
The Spinetail Lancer charges for 3.67 seconds, then fires one pulse
with the original initial hit damage. That can still be lethal. Its
recovery takes 5.9 seconds before charging again. Both freeze their
aim for the final 0.65 seconds. No homing or hits through cover.

Only hostile machines with a current sighting of Aloy can fire these
shots. Cover blocks hits. Up to two weapons engage at a time and the
lab rotates through the others. Removing or disabling a fitted weapon
stops its extra attack. Overrides and requested mounts do not use it.
The lab disables mapped original ranged modes if all of their original
emitters are removed or replaced. Shared modes stay active while a
stock emitter remains. Other chassis attacks, including melee, remain.

"Donor drop" means the original slot has a compatible tear event and
the donor has a loose part. The lab asks the game to run the donor's
tear program on that event, including its pickup or heavy weapon.
"Base drop" keeps the normal behavior of the original point, which
can include no drop. Destroying a part and tearing it off differ.
Focus labels, damage thresholds, carcass loot and other mods' recovery
rules still belong to the chassis. Nothing goes straight to inventory.

The original mount controls orientation. Parts can clip or point the
wrong way. Damage, streaming or a reload can restore the original.
Donor resources stay loaded while their models are in use. A fired
muzzle flash keeps its source loaded until the streaming manager
changes. The log reports shots, hits submitted to the game and tear
programs selected. Check the actual result in the world.

Stay within 30 m of your starting position while the parts and chassis
load. The lab cancels if a
requested resource or attachment fails its checks. Check the HUD and
%TEMP%\MachineLab.log for the result. If reporting a problem, include
the chassis, mount point, donor variant and part name.

Save and recall

Press F4 in the parts editor, type a name and press Enter. Use up to
24 letters, digits, spaces or hyphens. Enter again confirms replacing
an existing name. To save a copy, edit the name with Backspace first.
F3 opens up to 64 saved builds. Filter by build or machine name.
Insert spawns the selected build. Enter loads it for editing. F1 then
Enter removes that saved build. Esc cancels a confirmation.

Builds are stored in %LOCALAPPDATA%\HFW Machine Lab\builds.dat for
your Windows account, separately from your game saves. Libraries
from 0.3 and 0.4 load without rewriting them. Saving a design with
a weapon switched off requires the new format. Keep a copy before
saving if you plan to use an older version again. Save before
editing a different machine or loading another build. Selecting a base
in the main list and pressing Insert always requests the original setup.

Optional mounts

F7 on the machine list shows eight compatible bases. Select Charger,
Clawstrider, Acid or Fire Clawstrider, Acid or Fire Bristleback, Sunwing
or Waterwing. Press F2 to edit parts, then F7 to turn Aloy's mount on.
F4 saves that choice with the build. Insert spawns it and requests
the game's own override. Close the lab and approach on foot to ride.

This option starts off. An override can replace your current callable
mount in the same category. Use a separate save, dismount before
removing a machine, and expect normal story and area restrictions.
The mod checks override ownership. The game decides when the Mount
prompt appears. Calling or reloading a mount may restore stock parts.
No rider seat is added to machines that lack a compatible rider rig.

Crafting materials

Make a separate manual save before testing. Added materials are real
inventory items and will be included when the game saves.

Press Tab from the machine list. Choose All materials, Machine parts,
Wildlife or Other resources. To add five Bilegut Sac Webbing, type
Bilegut Sac, press Enter, type 5 and press Insert.

Insert adds one unless you type an amount from 1 to 9999 first. Use
Backspace to erase a digit. Selecting another item, changing groups,
starting a search, switching lists or submitting an amount resets it
to one. Only the amount that does not fit in the pouch goes to the
stash, if available. Check the HUD for the amounts actually added.
Delete has no effect on the materials list.

The 245 entries include base game and Burning Shores resources used for
crafting, upgrades, override fabrication, dyes, food and trades, plus
Metal Shards. The list excludes special and quest items, including the
Railgun Component, and items used only for selling.

Machines

Stand on open ground and turn Aloy toward the intended spot. Field test
variants shows the six modded loadouts first. Choose All machines to
search every loadout or choose a family to compare its varieties.
Insert spawns the selected loadout. Delete removes the last lab spawn.
Home toggles godmode and End toggles infinite ammo on either list.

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

The current session log is in %TEMP%\MachineLab.log. It records material
requests and results, machine spawns and removals, timeouts and cancelled
requests during world changes. For fitted guns, check for a Renderer
line, the confirmed mesh count, live mount checks and first shots.

Build from source with the repository's normal package.py command and
the extra arguments --only MachineLab. The ZIP is written to mods/dev.
To regenerate the material list, run authoring/build_catalogue.ps1 with
-Materials, -GameDirectory, -OdradekRuntime and -ScratchDirectory.
For the parts list use -Parts instead of -Materials and supply
-VariantCache pointing to the reconstructed Purgewater Snapmaw 0.2.7
cache. This checks the exact setup IDs in Catalogue.h before publishing.
