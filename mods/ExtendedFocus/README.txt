Extended Focus 1.8.2
Horizon Forbidden West Complete Edition for Windows | Steam build 1.5.80.0

Scout machines from farther away. The default Focus tag and tagged patrol
path ranges are 125 metres. The tag fade threshold is 126 metres, and
Aloy's land pulse reaches 126 metres in 0.6 seconds.

Place a waypoint on the map to see its yellow flag on the compass.
You can mark open ground or select an existing map icon. The flag points
toward the destination and moves to the edge of the bar when you turn away.
Move or clear the waypoint on the map as usual.

Tap Focus to highlight the components shown by a full machine scan, including
horns, canisters, weapons and weak points. Each machine supplies its own
component list. The same ping highlights nearby living wildlife.
A second ping refreshes the highlight. The effect lasts five seconds of
gameplay by default. Wildlife has to be close enough for its model to render.
The pulse timer keeps running during full Focus. When you leave full Focus,
an unexpired pulse can show again for the time remaining. Manually tagged
parts keep their native highlighting when the pulse ends.

Quick pings also light up environmental objects with a native Focus tint,
including charging terminals, power units and Pullcaster vents. The colour
appears on the model for the same HighlightSeconds duration. Grapple points,
including deployed Grapple Bolts, also show their white Focus diamond for
that time, even on models without a tint. Ancient chests use their model's
native Focus tint where available.

Quick pulses ask the game to check nearby wildlife and scannable objects
while the wave is still travelling. Where the game requires a shared Focus
trigger, Aloy and the target must share it when the wave arrives. An extended
underwater or custom pulse can travel beyond the area checked by full Focus.

When Full Focus has faded, a fresh quick pulse restarts the living animal's
native outline for the remaining highlight time. Full Focus can leave a
separate fade on a body mesh even after the animal looks dark. During a
quick pulse the mod holds that mesh's rendered highlight at full strength
and lets its fade keep running. Full Focus and manual tags take control
as soon as you use them.
If an animal dies or its Focus tag changes during a pulse, its native fade
can end at a different time.

While aiming a Hunter, Warrior or Sharpshot bow, or a Spike Thrower, use
your mapped Focus pulse on keyboard or mouse. On controller, click
Concentration (R3 by default) to ping and toggle Concentration together.
Full Focus stays closed while aiming. Pings use the usual Focus cooldown.

In full Focus, aim at a highlighted target to see its distance from Aloy
in metres. The readout sits horizontally centred in the lower half of
the Focus reticle. It uses the game's condensed font and
violet reticle marks. Use borderless or windowed mode.
When the reticle leaves a machine, the digits clear while Windows keeps
the same overlay surface active until you leave full Focus.

In full Focus, aim at a scannable object such as a Metal Flower and use
your usual Tag button. You can also select and tag lootable valuables
caches and supply chests. Use Tag again to remove the marker. Emptying a
tagged cache clears its marker. Audio datapoints keep the game's original
tagging rules so you can use Play Audio Log directly in Focus.

Once a machine scan is complete, hold Tag Part (E on the default keyboard
layout) until the game's hold ring fills to tag all its available parts.
The prompt uses your mapped keyboard, mouse or controller button. A short
tap toggles the selected part. A hold keeps existing tags, and looking
away from the machine cancels it. Tag All Parts disappears when every
available part is tagged, even if you scan the machine again. Untag a
part and the prompt returns.

Each manual tag can show its distance, for example 45m, including after
you leave Focus. The labels use the game's HUD text size.

Configuration

With the game closed, edit [FocusPing] in plugins\ExtendedFocus.ini.
Save a copy of your customised INI before upgrading and restore it after
deployment. Existing 1.3.x settings carry over. Missing entries use the defaults.

LandRangeMetres=126           Land pulse radius
LandTravelSeconds=0.6         Time to reach the land radius
UnderwaterRangeMetres=250     Underwater pulse radius
UnderwaterTravelSeconds=3     Time to reach the underwater radius
TagRangeMetres=125            Default tag range
PatrolPathRangeMetres=125     Tagged patrol path range
TagFadeDistanceMetres=126     Distance at which a tag fades
HighlightSeconds=5            Duration of the quick-ping highlight
WhileAimingBow=1              Allow aimed pings with bows and Spike Throwers (0 disables)

To switch off the reticle readout, set Enabled=0 in [Rangefinder]
and restart the game. Enabled=1 restores it. Pings and tagging work in
either setting. Older INIs use the enabled default.

Under [Rangefinder], set SizePercent to a positive percentage and restart the game.
Use 100 for the original size, 150 for the default, or 200 for the size in 1.3.4.
If you keep an older INI, add SizePercent=150 to that section to customise it.
Missing or invalid values use 150.

Under [ObjectTags], set Enabled=0 to restore the game's original tag targets.
The default is 1, including when using an older INI. Restart after editing.

Under [TagDistances], Enabled=1 shows distances above manual Focus tags.
Set Enabled=0 and restart to hide those labels. Older INIs default to on.

Under [CompassWaypoint], set Enabled=0 and restart to hide the compass
flag. Older INIs use the enabled default.

Set the fade distance above the tag range to see tags throughout that range.

Use your usual Focus controls to pulse, scan a machine, select a component
or mark a patrol path. Targets with their own range or visibility rules
continue to use those rules. The default tag distance applies on land
and underwater.

Installation

1. Close the game. In Steam, choose Manage > Browse local files to open the
   folder containing HorizonForbiddenWest.exe.
2. Install Native Loader once. Place winmm.dll beside the game executable.
   https://www.nexusmods.com/horizonforbiddenwest/mods/223
3. In Vortex, install this ZIP, enable Extended Focus and choose Deploy
   Mods. If upgrading, replace the previous version.

For a manual installation, copy the plugins folder from the ZIP into the
game folder. Both ExtendedFocus.dll and ExtendedFocus.ini belong in plugins.

Removal

Close the game, disable or remove Extended Focus in Vortex, and deploy.
For a manual installation, remove ExtendedFocus.dll and ExtendedFocus.ini from plugins.

Credits

Native Loader by ewanhowell5195. MinHook by Tsuda Kageyu and contributors. OpenAI Codex generated the plug-in code
and documentation.
