Mod Settings 0.2.2 | Playtest
Horizon Forbidden West Complete Edition for Windows | Steam 1.5.80.0

Installation

With Horizon closed and Native Loader installed, import the ZIP into Vortex,
enable Mod Settings and deploy. For manual installation, copy the plugins
folder beside HorizonForbiddenWest.exe. Open Settings and select the Mods tab.

Editing

Select a mod. If it has multiple INIs or sections, choose the one to edit.
The details area shows the author's comments. Choose Read full note for a
longer comment.
For a textual on/off setting, use Left or Right, or select the row to toggle
it. The documented 0/1 switch for the Extended Focus rangefinder also toggles.
Other numeric values use the value editor, including counts set to 0 or 1.

Select a setting to open its editor. The highlighted New value row shows
what you are editing. The previous value starts selected between chevrons.
Type its replacement. The vertical caret marks where the next character goes.
Left, Right, Home and End move the cursor. Backspace and Delete remove text.
Ctrl+A selects the full value. Ctrl+V pastes one line. Enter saves on the New
value row or activates the highlighted command. Esc cancels the edit.
With a controller, choose Controller keyboard for character and cursor controls.
Return to the value editor to resume physical keyboard typing.
Follow the author's documented units and limits. Restart Horizon for mods
that read their configuration at launch.

Managing installed mods

To change which DLLs load, close Horizon, enable or disable the mod in Vortex,
deploy, and relaunch. Native Loader starts DLLs when the game opens. The Mods
tab edits the settings for the current installation.

Discovery

The menu discovers Native Loader mod folders and DLLs deployed in plugins.
It lists named INIs beside a DLL and INIs inside the mod's own folder. Shared
INI files with unclear ownership appear under Other INI files. Mods without
an INI still appear in the list. Weapon Ranges shows effective settings and
saves edits to WeaponRanges.local.ini.

Edits preserve the original encoding, comments, and Vortex deployment links.
If a file changes while the menu is open, reopen that INI before saving. A
failed write can leave the original contents in a .modsettings-recovery file
beside the INI. Installing a fresh version of another mod can replace its INI.

Uninstall

Close Horizon, disable Mod Settings in Vortex and deploy. For a manual install,
remove plugins\ModSettings.dll. Values already saved remain in their INIs.
