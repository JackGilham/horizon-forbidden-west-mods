# Building an elemental machine appearance

The normal and Apex Snapmaws use the same gullet mesh. The Apex spawn carries its own shader override component, and its gullet graph supplies a different attached idle effect. These are two independent places to look when adapting another machine.

| Layer | Stock example | Purgewater Snapmaw 0.1.5 |
| --- | --- | --- |
| Intact and damaged geometry | Both gullet states reference mesh `3788:99`. | Both states keep this mesh, its eight LODs and their original streaming ownership. |
| Surface color | Apex loadout uses shader component `22527:0` and override `22527:12`. | The variant spawn owns a copy with one Float3 from the stock Purgewater canister material `15272:61`. It has zero texture overrides. |
| Attached idle particles | Gullet graph `3788:158` takes an `IdleFX` input. Normal uses `16027:1308`, Apex uses `35638:1382`. | The same graph and joint own the effect lifetime. The Snapmaw emitter `16027:1016` positions one water-bomb particle layer using stock material `54201:15` and gradient `54201:13`. |
| Rupture | The graph has separate inputs for the outward blast and the owner's elemental reaction. | Both select Purgewater. The owner's self-damage resource stays at its ordinary value. |

## Applying the pattern to another machine

1. Trace two shipped loadouts from the spawn to the same destructible part. Record the intact and damaged states, LODs, attached-effect inputs, joint and rupture reactions. A machine can use different resources and expose different inputs.
2. Identify a surface parameter present in the part's cooked materials at every target LOD. Follow a stock elemental donor to get the type and exact values. Check the rest of the machine for that semantic because a spawn-level override can reach more than one part.
3. Copy the shipped shader override component onto the variant spawn. Keep only the intended variable. For this Float3 the shipped registration convention uses the semantic ID in both hash fields. The gullet uses semantic `0x25b6a73a` with compiled binding name `0x249f1e74`. The other three matching parts are canisters that already carry the donor values.
4. If the part has an attached idle effect, follow the graph's start and stop behavior. Keep the target joint and emitter footprint. Choose a stock elemental particle material and gradient, then check their layer count, lifetime and dependencies. Verify the outward rupture and owner reaction independently.
5. Decode the output from the packaged DLL and follow the references from each test spawnpoint. Check the stock loadouts, mesh ownership, streamed buffer counts and health. In game, inspect the intact surface and particles with the Focus closed, rupture the part, then leave the site and save.

Two 0.1.4 stock-geometry shelter runs completed. Earlier private-mesh builds crashed after leaving the carcasses. The dumps did not identify a particular asset. The player confirmed Drenched on sac rupture, and reported another crash-free run with the 0.1.6 site. The intact sac looked pale in daylight. The player saw no frost plume and could not distinguish individual water particles.

## Additional field variants in 0.2.0

The Grazer and Lancehorn use standalone stock canister meshes on the existing machine joints. The conversion follows the attached, detached and loot paths and updates the part and reaction UUIDs embedded in the machine's lookup tables. The two machines keep their original collision and body geometry. The Notebook part and its Focus tag use the retail canister definitions.

For the Widemaw, Shell-Walker and Ravager, follow the actual weapon from the site loadout. The Widemaw spray and Shell-Walker claw have separate resources for impact and lingering damage. The Ravager's mounted cannon and Aloy's torn-off weapon have different firing paths. Existing animation, aiming and part-removal behavior belong to the host machine. `CheckVariant.java`, `CheckCombat.java` and `CheckCanisters.java` inspect these encounters through the files reconstructed by the packaged DLL.

## Projectile visibility and elemental matchup checks in 0.2.1

The retail Purgewater bomb carries two effects on the projectile. The effect at `51316:8` provides a glint. The component at `51316:6` owns the continuous four-layer particle effect `54201:0`. Version 0.2.0 used only the glint on the Snapmaw's mortar. Check the moving projectile separately from the firing and impact effects, especially when the model has no visible mesh.

The game stores body combat modifiers, Notebook and Focus body lists, and two copies of the machine level. `CheckAffinities.java` follows each site spawn to all of them, including its conditional Focus scan, and compares the ordinary machine as a control. The ordinary Fire and Acid Bristlebacks share level 13, and the three ordinary elemental Bellowbacks share level 18. The six playtest variants keep their family levels and edit one phrase or sentence in the ordinary machine description.

## Blue throat surface in 0.2.2

The earlier canister color override left the gullet pale. The Tideripper and Slitherfang have largely neutral base colors where their sac meshes sample them. Their appearance in play also depends on the material and lighting. For the Snapmaw we authored a cooler blue from the Purgewater canister palette and retained the light and dark detail of its own membrane.

All eight gullet LODs sample the same 2048-square color atlas. The Apex Snapmaw already selects an alternate atlas on its own entity through slot `0x22b75ba0`. The Purgewater spawn uses that slot with a private texture set. Its color texture contains all twelve BC1 mip levels in the site payload. The stock texture still owns the other packed surface channels. The original part mesh, stream locators and materials serve both sac states.

Use `ExtractSacAtlas.java` to extract the retail color mip chain and two UV coverage masks. It includes all 384 mesh material consumers in groups 3788 and 837. Run `python paint_sac.py <stock_wire_directory>` with NumPy installed, then run `variant.py` as usual. The painter protects the other parts and a two-texel filtering margin at each level. The five highest-resolution mips contain the recolor. At longer distances, shared blocks keep their retail values. `CheckSacSurface.java` checks the final embedded bytes, binding and all eight gullet materials through the package reconstructed by the plugin.

## Shelter fast travel in 0.2.3

During the 0.2.2 playtest, startup completed and the game faulted while loading the Snapmaw site. The telemetry had recorded entry into deserialization and had yet to record its completion or a variant spawn. The crash occurred at a different instruction from both earlier carcass-departure crashes. The dump did not identify an asset.

The regular and Apex Snapmaws each have one texture set that owns both its color texture and a companion texture holding additional material channels. Both textures point back to the same set. Each has seven small mip levels stored locally. The game reads the five larger levels of both textures together from one channel-40 stream. In 0.2.2 the variant mixed a fully resident color texture with another set's streamed companion.

Version 0.2.3 copies the complete retail ownership arrangement. The extractor reads the stock interleaved stream as well as its color chain and UV coverage. The builder substitutes the painted color bytes at their original offsets and registers one private stream for the new set. The packaged reader checks the color levels, companion data, mesh references and the separately installed stream. The first live gate is one fast travel to the shelter from outside the site and a completed site-load event.

## Acid Widemaw belly in 0.2.6

The player saw a blue intact belly with the 0.2.5 material override. The Widemaw samples its component color atlas at slot `0x3f34c2e6` and binds the atlas's packed companion separately at `0x2c1af9bf`. Its Apex loadout supplies both slots through a shader override immediately after the destructibility component.

To regenerate the Widemaw inputs, run `ExtractSacAtlas <game-directory> <stock-wire-directory> --widemaw`, then `python paint_sac.py <stock-wire-directory> --widemaw`. The extractor collects the belly UVs from seven detail levels and protects the other meshes using the same color atlas. The painter applies the Metalbite palette to the belly in the five streamed mips. Each machine's private texture set owns its color and companion planes in a separate channel-40 archive. The Widemaw's original mesh and normal map still supply its shape and surface detail.

## Acid Widemaw belly in 0.2.7

The 0.2.6 playtest showed a blue intact sac on a live Acid Widemaw with Focus closed. Each of the seven stock belly materials contains its own Purgewater fluid color. The new variant gives each draw material the native Metalbite value directly on all five techniques that consume it. The same draws bind the variant's painted color atlas and its companion texture.

Both sac health states use the same private belly model. Its first five detail levels use the resident skinned-mesh layout found on retail mesh 22436:0. The last two use the stock resident static-mesh layout. Each detail level owns its draw resources. The original joint, skin weights, geometry and collision determine how the belly moves. The intact-to-damaged reactions and the hit controller's part and reaction keys refer to the variant's sac.

Use ExtractWidemawMesh to read the five geometry streams from the installed retail game before regenerating the variant. CheckWidemawMesh inspects the emitted cache, compares the vertex and index data and follows the materials for each detail level. A fresh spawn with Focus closed is the visual check.
