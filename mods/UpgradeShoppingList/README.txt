Upgrade Shopping List 1.5.0
Horizon Forbidden West Complete Edition for Windows | Steam 1.5.80.0

See what you still need for pinned weapon, outfit and pouch upgrades and
machine override recipes. The list shows only missing parts by default
and counts what Aloy owns in both her inventory and stash.

Choose Create Job on an upgrade at a workbench or on a machine override
recipe at the Fabrication Terminal in the Base. Existing pins appear
automatically. For example, a pinned Thunderjaw Override adds two Thunderjaw
Tails and one Thunderjaw Primary Nerve to the requirements.

Hotkeys

Use borderless or windowed mode with the game focused. Open the panel with
F8 before using the other keys.

F8   Show or hide the shopping list in the upper right.
F9   Turn the page. The last page wraps back to the first.
F10  Sort within each section. Cycle through Most needed, Least needed,
     Name A–Z and Name Z–A.
F11  Switch between grouping by material type and by pinned recipe.

Reading the list

Each game session starts in the type view, with the largest shortage first
under Animal, Machine and Misc. The type view combines requirements across
all pinned recipes. In the pinned-item view, each recipe has its own named
section. An amber Need count shows how many more of that material to collect.

For example, if two upgrade jobs each need three of the same bone and you
own four between your inventory and stash, the type view shows Need 2.
The pinned-item view hides the bone under both upgrades because either one
can use three of the four bones. After you craft one, the other shows Need 2.
Counts update as you collect or spend materials and as pinned jobs end.
Partial list means at least one requirement could not be displayed.

The footer shows your grouping and sort order. Changing either returns to
page 1. A page fits up to nine materials. Extra headings can fill a page
sooner, and an upgrade that continues onto the next page repeats its heading.
Hiding the panel keeps your view for the rest of the session.

Show all parts

Close the game and open plugins\UpgradeShoppingList.ini in the game folder.
Under [Display], set ShowAllParts=1 to include materials you already have.
They appear as Ready and count as zero when sorting by shortage. Set
ShowAllParts=0 to see only missing parts again. Restart the game to apply.

Installation

1. Close the game. In Steam, choose Manage > Browse local files to open
   the folder containing HorizonForbiddenWest.exe.
2. Install Native Loader once, with winmm.dll beside the game executable.
   https://www.nexusmods.com/horizonforbiddenwest/mods/223
3. In Vortex, install the ZIP, enable Upgrade Shopping List and choose
   Deploy Mods.

For a manual installation, copy the plugins folder from this ZIP into the
game folder. This installs UpgradeShoppingList.dll and UpgradeShoppingList.ini
under plugins.

Removal

Close the game. Disable or remove the mod in Vortex and deploy. For a manual
installation, delete UpgradeShoppingList.dll and UpgradeShoppingList.ini
from plugins. Your pinned jobs stay in your save.

Credits

Native Loader by ewanhowell5195. Includes MinHook by Tsuda Kageyu and
Hacker Disassembler Engine by Vyacheslav Patkov. See MinHook-LICENSE.txt.
The panel uses the SST Condensed font from your game installation when
available. OpenAI Codex generated the plug-in code and documentation.
