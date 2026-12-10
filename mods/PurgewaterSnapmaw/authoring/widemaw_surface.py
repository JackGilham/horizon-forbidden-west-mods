"""Give the Acid Widemaw's native belly material the retail Metalbite fluid color."""
import struct

from graph import U32, check


def author_widemaw_surface(archive, resources):
    # All seven Widemaw sac LODs expose this Float3. The native Acid Canister
    # uses the same semantic on its fluid submesh, with a different compiled name.
    semantic = 0x25b6a73a
    donor = archive.source((13451, 69))
    data = archive.wire(13451).raw[donor.offset:donor.offset + donor.length]
    color = struct.pack("<4I", 0x3e958106, 0x3f2f9db2, 0x3dac0831, 0x3dac0831)
    check(donor.kind == "RenderEffectResource" and color + struct.pack("<2IB", 0x6de0b03a, semantic, 3) in data,
          "Missing Metalbite fluid binding on the retail Acid Canister")

    # The Apex Widemaw registers spawn overrides with the semantic in both
    # hash fields. Retain its all-primitives selector, replace its array payload,
    # and keep every texture, mesh and stream owned by the original game.
    component = resources.clone((19567, 0))
    override = resources.clone((19567, 24))
    textures = 0x577dcef23f4e22e2
    variables = 0x7db13a598289ca9a
    check(component.refs == [(19567, 24, "Ref", 20)]
          and override.arrays == [(textures, 12, 20), (variables, 1, 228)]
          and override.data[16:24] == struct.pack("<iI", -1, 12)
          and override.data[232:] == struct.pack("<6IB", 1, 1, 1, 1, 0x1bf0c89a, 0x1bf0c89a, 9),
          "Unexpected retail Apex Widemaw override")
    override.data = override.data[:20] + struct.pack("<II", 0, 1) + color + struct.pack("<2IB", semantic, semantic, 3)
    override.arrays = [(variables, 1, 24)]
    override.refs = []

    spawn = resources.clone((34891, 2))
    components, hierarchy = spawn.arrays
    count, start = components[1:]
    end = start + 4 + count
    check(components == (0x60d087ac6952eb69, 112, 31) and hierarchy == (0x64ea535b649b9761, 3, end)
          and U32.unpack_from(spawn.data, start) == (count,) and spawn.data[start + 4:end] == b"\x01" * count
          and [r[3] for r in spawn.refs[1:]] == list(range(start + 4, end))
          and spawn.refs[-1] == (34891, 60, "Ref", end - 1), "Unexpected private Widemaw spawn component list")
    spawn.data = spawn.data[:start] + U32.pack(count + 1) + spawn.data[start + 4:end] + b"\x01" + spawn.data[end:]
    spawn.arrays = [(components[0], count + 1, start), (hierarchy[0], hierarchy[1], end + 1)]
    spawn.refs[-1:] = [(*component.key, "Ref", end - 1), (34891, 60, "Ref", end)]
