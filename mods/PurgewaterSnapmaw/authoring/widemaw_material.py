"""Bind Metalbite color directly to the Acid Widemaw's belly draw materials."""
import struct

from graph import check


VARIABLE_BINDINGS = 0xaf1128b2ccfd0546
FLUID_COLOR = 0x25b6a73a
BELLY_EFFECTS = (3252, 3410, 6497, 5994, 2707, 4537, 6181)


def fluid_rows(data, arrays, binding):
    # Cooked VariableBindingWithHandle stores four data words, the binding
    # name, semantic, type and the GPU handle. Keep the exact handle per LOD.
    identity = struct.pack("<IIB", binding, FLUID_COLOR, 3)
    return [pos for kind, count, start in arrays if kind == VARIABLE_BINDINGS
            for pos in range(start + 4, start + 4 + 33 * count, 33)
            if data[pos + 16:pos + 25] == identity]


def acid_belly_effect(archive, resources, source_key):
    check(source_key[0] == 3441 and source_key[1] in BELLY_EFFECTS
          and archive.source(source_key).kind == "RenderEffectResource",
          f"Unexpected Acid Widemaw belly draw material {source_key}")
    donor = archive.source((13451, 69))
    donor_data = archive.wire(13451).raw[donor.offset:donor.offset + donor.length]
    rows = fluid_rows(donor_data, donor.arrays, 0x6de0b03a)
    check(donor.kind == "RenderEffectResource" and len(rows) == 1, "Missing Acid Canister fluid color")
    metalbite = donor_data[rows[0]:rows[0] + 16]
    check(metalbite == struct.pack("<4I", 0x3e958106, 0x3f2f9db2, 0x3dac0831, 0x3dac0831),
          "Unexpected retail Metalbite color")

    effect = resources.clone(source_key)
    rows = fluid_rows(effect.data, effect.arrays, 0x249f1e74)
    data = bytearray(effect.data)
    check(len(rows) == 5, f"Expected five belly fluid bindings on {source_key}")
    for pos in rows:
        handle, = struct.unpack_from("<Q", data, pos + 25)
        # The intact belly pixel shader reads the hue at per-instance byte 36.
        check(data[pos:pos + 16] == struct.pack("<4I", 0x3e0a3d71, 0x3e8a3d71, 0x3f0a3d71, 0x3f0a3d71)
              and handle in (0x000c002400048dc1, 0x000c0024000489c1),
              f"Unexpected belly fluid values or handle on {source_key}")
        data[pos:pos + 16] = metalbite
    effect.data = bytes(data)

    # Use the same private texture pair as the variant's Apex-style override.
    # Binding these on the draw material also covers a separately drawn part.
    override = resources.copies[(19567, 24)]
    check(len(override.refs) == 2 and [ref[2:] for ref in override.refs] == [("Ref", 40), ("Ref", 57)],
          "Missing Acid Widemaw surface textures")
    for source, new, layout in (
            ((3441, 179), override.refs[0][:2], (0x3f34c2e6, 0x13b12c32, 0, 966)),
            ((3441, 181), override.refs[1][:2], (0x2c1af9bf, 0x07df1229, 0, 961))):
        slots = [r for r in effect.refs if r[:2] == source]
        check(len(slots) == 5 and all(r[2] == "Ref" and struct.unpack_from("<4I", data, r[3] - 16) == layout
                                      for r in slots), f"Unexpected belly texture slots on {source_key}")
        archive.redirect(effect, source, new)
    return effect
