Extended Focus 1.3.3
Horizon Forbidden West Complete Edition for Windows | Steam build 1.5.80.0

Scout machines from farther away. The default Focus tag and tagged patrol
path ranges are 125 metres. The tag fade threshold is 126 metres, and
Aloy's land pulse reaches 126 metres in 0.6 seconds.

Tap Focus to highlight the components shown by a full machine scan, including
horns, canisters, weapons and weak points. Each machine supplies its own
component list. The same ping highlights nearby living wildlife.
A second ping refreshes the highlight. The effect lasts five seconds of
gameplay by default. Wildlife has to be close enough for its model to render.

In full Focus, aim at a highlighted target to see its distance from Aloy
in metres inside the lower half of the Focus reticle. The readout uses the game's
condensed font and violet reticle marks. Use borderless or windowed mode.
When the reticle leaves a machine, the digits clear while Windows keeps
the same overlay surface active until you leave full Focus.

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

To switch off just the distance display, set Enabled=0 in [Rangefinder]
and restart the game. Enabled=1 restores it. Pings and tagging work in
either setting. Older INIs use the enabled default.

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
