# Coastal grip authoring

The coastal data targets the rock outcrop southwest of the Fire Clamberjaw site south of Thornmarsh. The approach is centred on world position (−1151.38, −2535.98) and faces 41.3° northeast. Three campfires fix the position on the supplied map. The bake covers exposed rock across roughly 50 m of frontage.

## Inputs

- A CSV of the Steam 1.5.80.0 placed collision triangles in world space. The columns are `instance,child,shape,material,flags,ax,ay,az,bx,by,bz,cx,cy,cz`. The coastal extraction covers X −1167 to −1098, Y −2552 to −2482 and Z 253 to 312. Include compound child transforms, scale and duplicate placements at their world positions. The original coastal climbing annotations sit on collision material 2.
- The 512 × 512 little-endian unsigned 16-bit terrain heightfield from group 18924, object 2, tile (−5, −10).
- Python 3.10 or later and NumPy.

## Rebuilding

Run these commands from this directory. The game loads the resulting header as part of the compiled plug-in.

```text
python bake_coast.py coastal-collision.csv terrain.bin candidates.csv
python check_clearance.py coastal-collision.csv candidates.csv grips.csv --terrain terrain.bin
python revise_coast.py coastal-collision.csv grips.csv revised.csv
python build_header.py revised.csv ../CoastalGeometry.h
```

The first pass traces convex rock edges and joins adjacent segments where the shelf continues around a bend. On steeper areas between shelves, it places short grips on exposed facets. The second pass checks terrain, sightlines and clearance on Aloy's side of the wall. When a segment fails, it splits the shelf at that gap.

The playtest revision uses the 0.2.0 grips as its input. It matches the jumpable foreground rocks by their placed collision shapes, removes the two low holds on the shared cliff face and replaces a mid-cliff grip on a walkable slope. Nine new segments follow the steeper rock. The script checks each segment against its collision triangle and measures the hand-to-hand transfers through the marked middle band. The header builder indexes the resulting geometry and translates the surviving shelf links into engine indices.

For another site, select its actual rock shapes, approach and terrain tile. Identify the placed climbing resource and its owning scene, then verify the scene's streaming range, instance transform, stock spatial tree and tags before baking into it.

## Red Focus warnings

The stock Focus pulse spawns red X particles from two pixel programs in player group 10723. The regular mesh uses program 1 of ShaderResource 20383 and the instanced mesh uses program 1 of ShaderResource 13571. The yellow point and bar highlights use a different renderer. The revised pixel programs reconstruct the visible surface position from scene depth and skip the red particle emission when the position falls in a covered coastal wall cell. Both continue drawing the scan wave.

`coastal_warning_mask.bin` stores the audited quarter-metre cells. The bake excludes the foreground, walkable rock and cells shared with neighboring surfaces. To rebuild and compare the mask, run the following after rebuilding the grips.

```text
python bake_warning_mask.py coastal-collision.csv terrain.bin grips.csv revised.csv rebuilt-mask.bin
python warning_mask.py verify rebuilt-mask.bin
```

Extract the two stock pixel program containers from your Steam 1.5.80.0 assets. On Windows, use the game's `tools/bin/x64/dxcompiler.dll` and a Microsoft DXIL validator (`dxil.dll`) to regenerate the embedded deltas.

```text
python build_warning_delta.py --regular 20383-1.dxbc --instanced 13571-1.dxbc --compiler <dxcompiler.dll> --validator <dxil.dll> --output ../WarningDelta.h
```

The builder verifies the stock input digests, shader interfaces, signed outputs and delta reconstruction. The native plug-in identifies both stock resources and checks their complete payloads before substituting the pixel program. The vertex programs, root signatures and other render paths use their stock data.
