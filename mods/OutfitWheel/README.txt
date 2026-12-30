Outfit and Valor Surge Wheel 1.2.7
Horizon Forbidden West Complete Edition for Windows | Steam 1.5.80.0

1.2.7 playtest
Choose how much detail to show for outfit weaves, outfit skills and
Valor Surge effects. All three still show everything by default.

1.2.6 playtest
The outfit arrow now has a curved base that spans the selected sector.
Valor Surges keep the short weapon wheel pointer. Icons and their
coloured backgrounds now sit closer to the middle of each slot on both
wheels. Empty slots have no pointer.

What's new in 1.2.2
Changing outfits from the wheel now keeps a look you've set with Apply Look.

What's new in 1.2.1
Switch between outfits and learned Valor Surges on the left ring. The
wheel remembers your last category by default and uses the colours from
the Skills menu. You can rebind the switch or use either category alone.

Install
Close Horizon. Install Native Loader 1.1 with winmm.dll beside
HorizonForbiddenWest.exe. If you're upgrading from Outfit Wheel, save a
copy of your custom settings first. Disable the previous version in
Vortex, including any playtest. Second Weapon Wheel can stay installed.

Import the ZIP into Vortex, enable Outfit and Valor Surge Wheel and choose
Deploy Mods. For a manual install, copy the plugins folder from the ZIP
beside HorizonForbiddenWest.exe, replacing the earlier wheel files.
The plugin still uses OutfitWheel.dll and OutfitWheel.ini. Reapply your
custom values to the new INI so the new settings are available too.

Keep the original Outfit Wheel
In plugins\OutfitWheel.ini, use these settings and restart Horizon.

[Wheels]
Outfits=1
ValorSurges=0

The left ring shows only outfits. The category prompt disappears, and
T and D-pad Up no longer switch categories. Your outfit shortcuts, page
controls and wheel size still work. Set ValorSurges=1 to restore both.

Switch categories
Hold the normal weapon-wheel binding (F by default). The left ring starts
on Outfits and remembers the last category you used until you quit Horizon.
Tap T or D-pad Up to switch between Outfits and Valor Surges. The prompt
above the wheel shows your binding and the category it switches to.

Each opening starts with weapon control and no pending selection on the
left ring. Switching categories clears the previous highlight. Move the
mouse or centre the selection stick and aim again before releasing.
Switch back to Outfits during the same hold to return to the same page.

Valor Surges
Each skill tree has three fixed positions, following the order in Skills.
Clockwise from the top, the trees are Warrior, Trapper, Hunter, Survivor,
Infiltrator and Machine Master. The middle position in each tree points
straight along the centre of that sector. Only learned surges appear.
The brush behind each icon and the centre preview uses its tree's colour
from the Skills menu. The tree name appears below the surge name.

Aim at a surge to preview its name, learned rank and effects. The short
arrow returns to your equipped surge when you stop aiming or move back to
weapons. To cycle through learned surges in a tree, hold Shift and tap its
weapon-slot key (1–6 by default) repeatedly. Release the wheel to equip the
highlighted surge. Releasing on an empty slot or immediately after switching
categories leaves your equipment alone. To spend Valor, reopen the weapon
wheel and use the game's Activate control.

Green with a check means equipped. Amber marks a queued replacement while
a surge is running. The game can end Overshield when you switch, and moving
to a surge with a lower capacity can discard excess Valor. Previewing is free.
Surge names and effects use the game language. The category prompts, tree
names and empty messages are in English.

Outfits
Point at either ring while holding the wheel open. Release
over an outfit to equip it, or return to the weapon ring to choose a weapon.
The arrow follows your preview. When you're not aiming at an outfit, it
marks the one you're wearing if it's on the current page. The center shows
the outfit's icon, name and skill-tree class. Each filled diamond is a
completed upgrade.
Below the diamonds, the wheel shows the weaves installed in unlocked sockets.
Each weave appears beside its rarity-colored socket symbol. Long names wrap
like the weapon wheel's technique names. When the center fills up, the
remaining weaves appear below the ring, above the outfit's built-in skills.
Each skill shows the rank granted at the outfit's current upgrade level.
Long skill names can use the full row. If all the rows together exceed the
available screen space, their text and icons scale down together.

With the wheel held, either Shift key plus 1–6 highlights an outfit on the
visible page. You can let go of Shift and the number, then release the wheel
to equip. Slot 1 is at the top, with slots 2–6 clockwise. The shortcuts
follow your weapon-slot bindings. Plain 1–6 select weapons by default.

On controller, click the left stick to switch rings, then aim with the game's
wheel-selection stick (the right stick by default). Centre the stick before
making a new selection.

With more than six outfits, press B on the keyboard while holding the wheel
open to turn the outfit page. On controller, click the right stick while the
outfit ring is active. The last page wraps to the first. An empty slot or
the gap between the rings leaves your equipment as it was.
Story restrictions on changing outfits still apply.

Wheel size and bindings
Edit plugins\OutfitWheel.ini beside the DLL. Restart Horizon after editing.

Under [Wheels], RememberCategory=On keeps your last category between
openings. Set RememberCategory=Off to start on Outfits every time.
Set Outfits=0 for Valor only or ValorSurges=0 for outfits only. With just
one category enabled, that category always opens and the prompt is hidden.

Rebind SwitchCategory separately under [Keyboard] (default T) and
[Controller] (default DPadUp). For example, use SwitchCategory=Mouse5
under [Keyboard] or SwitchCategory=DPadDown under [Controller].

Under [Display], set ScalePercent to a value from 50 to 150. The default
of 100 matches the original size. For example, 125 makes the side wheel
25% larger. The ring grows to the left or shrinks toward the weapon wheel
to keep the gap between them. Missing or invalid values use 100.

You can also change these settings independently under [Display].

OutfitWeaves=Full shows installed weaves with their names. Icons only
puts their coloured icons beside the upgrade diamonds. None hides weaves.

OutfitSkills=Full shows skill icons, names and ranks below the wheel.
Icons only shows one row of icons. None hides outfit skills.

ValorSurgeEffects=1 shows the description and effect values below the
Valor Surge wheel. Set it to 0 to hide both. The surge name, class,
rank and equipped or queued indicators stay visible.

Each input device has a NextPage setting. OutfitModifier controls the keyboard shortcut.
Set it to Shift for either side, LShift or RShift for a single side, or a
different key below. SwitchWheel controls the stick click on controller.
To remap a slot, change its weapon-slot binding in the game's controls menu.
None or an unrecognized value disables the binding. If controls conflict,
the modifier or ring switch takes priority, then NextPage, then SwitchCategory.
Disabling SwitchWheel also disables SwitchCategory on controller.

Keyboard values are A-Z, 0-9, F1-F12, Space, Tab, Enter, Backspace, Esc, CapsLock,
Left, Right, Up, Down, Home, End, PageUp, PageDown, Insert, Delete, LAlt,
RAlt, LCtrl, RCtrl, LShift, RShift, Minus, Equals, Comma, Period,
Semicolon, Quote, Grave, LeftBracket, RightBracket, Backslash and Slash.
Mouse1/2/3 are left/right/middle. Mouse4/5 are side buttons. WheelUp and
WheelDown are also supported. Names are case-insensitive.

Controller values are LeftStick, RightStick, North, East, South, West, LB,
LT, RB, RT, DPadUp, DPadDown, DPadLeft and DPadRight. North/East/South/West
are the top/right/bottom/left face buttons on either controller layout.

Apply Look and the equipped outfit
A look set with Apply Look stays on when you change outfits from the wheel,
as it does in Inventory. To remove it, use Inventory.

If Apply Look is active, open Inventory to confirm which outfit Aloy is
wearing and compare its skills and active weaves with the wheel preview.
The startup status is in %TEMP%\HFW-OutfitWheel.log.

Uninstall
Close Horizon, disable Outfit and Valor Surge Wheel in Vortex and deploy.
For a manual install, remove plugins\OutfitWheel.dll and plugins\OutfitWheel.ini.
