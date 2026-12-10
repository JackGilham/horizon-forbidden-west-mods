Cliff Route Prototype 0.2.2
Horizon Forbidden West Complete Edition on Steam, build 1.5.80.0

Coastal cliff south of Thornmarsh

Open "Coastal playtest map.png". The yellow arrow marks the spot where the
screenshot was taken. From the beach campfire directly south of the arrow,
travel about 130 m north. Look northeast, toward the rocky bluff below the
overgrown metal arm. The central orange face and the adjoining rock on both
sides have new climbing data. The viewpoint is approximately X -1151, Y -2536.

Longer holds follow shelves and join at bends. Short grips sit on small rock
features. The game decides how to mark each grip and where Aloy can reach.

Playing the test

1. With the game closed and Native Loader installed, replace the earlier
   Cliff Route Prototype with this ZIP in Vortex. Enable it and deploy.
2. Approach from the yellow arrow and pulse the Focus. Walk or jump across
   the low boulders in front of the cliff. These should be clear of added
   bars and X-shaped grips. Yellow-orange Xs on the steep wall are grips.
3. From the boulders, climb straight up the middle of the orange face. Check
   whether Aloy stays on her hands through the band where she previously
   stood up and ran. Follow the holds to the lip you climbed in 0.2.0.
4. Pulse the Focus while facing the new holds. Watch the red warning Xs as
   the wave moves from the climbable wall onto a neighboring surface. The
   new wall has a local exclusion for red warnings. The yellow bars and
   yellow X-shaped grips should remain visible. Rock seams can retain red
   marks where the surface match was ambiguous.
5. Fast-travel away and back to check streaming. For a stock comparison,
   quit, disable this prototype, deploy, and revisit the same face with the
   same Climbing Assist settings.

If the coastal grips do not appear, open %TEMP%\CliffRoutePrototype.log.
"Extended coastal climbing scene" records the scene range change.
"Added the coastal rock shelves and point handholds (0.2.2)" records the geometry
change. "Loaded the regular coastal red warning mask" and "Loaded the instanced
coastal red warning mask" identify the two Focus rendering variants.
If another mod replaces this cliff's climbing data, check for the handhold
message as well. The warning filter uses the route baked into this version
and loads separately from the streamed cliff.
A screenshot of a missed grip, with Aloy and the surrounding shelves
visible, is enough to locate a problem for the next pass.

Daunt comparison wall

The four 80 cm bars from the first test are also included. Find Relic Ruins:
The Daunt, south of Chainscrape. Go 40 m east-southeast from the ruins map
icon and look southeast from the northwest side of the rock. "Playtest map.png"
shows the landmark and bar pattern. The route midpoint is X 3463.76, Y 322.54,
Z 496.15. In the first playtest all four bars appeared and Aloy climbed the
face while skipping two.

Manual installation and removal

Place plugins\CliffRoutePrototype.dll under the game folder with Native
Loader installed. To remove it, close the game and remove that DLL or disable
the mod in Vortex and deploy. The plug-in changes the streamed climbing data
in memory.

Native Loader by ewanhowell5195
https://www.nexusmods.com/horizonforbiddenwest/mods/223
MinHook by Tsuda Kageyu and contributors. See MinHook-LICENSE.txt.
