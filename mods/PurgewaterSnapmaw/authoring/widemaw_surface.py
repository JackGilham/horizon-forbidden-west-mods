"""Give the Acid Widemaw's native belly material the retail Metalbite fluid color."""
import struct

from graph import U32, check, hit_map_hash
from sac_surface import add_painted_atlas
from variant_gameplay import replace_uuid


def author_widemaw_surface(archive, resources):
    # All seven Widemaw sac LODs expose this Float3. The native Acid Canister
    # uses the same semantic on its fluid submesh, with a different compiled name.
    semantic = 0x25b6a73a
    donor = archive.source((13451, 69))
    data = archive.wire(13451).raw[donor.offset:donor.offset + donor.length]
    color = struct.pack("<4I", 0x3e958106, 0x3f2f9db2, 0x3dac0831, 0x3dac0831)
    check(donor.kind == "RenderEffectResource" and color + struct.pack("<2IB", 0x6de0b03a, semantic, 3) in data,
          "Missing Metalbite fluid binding on the retail Acid Canister")

    # The Apex Widemaw binds the component atlas and its companion plane as
    # a pair. Copy those retail rows with their original sampler and swizzle.
    component = resources.clone((19567, 0))
    override = resources.clone((19567, 24))
    textures = 0x577dcef23f4e22e2
    variables = 0x7db13a598289ca9a
    rows = override.data[92:126]
    check(component.refs == [(19567, 24, "Ref", 20)]
          and override.arrays == [(textures, 12, 20), (variables, 1, 228)]
          and override.data[16:24] == struct.pack("<iI", -1, 12)
          and rows == (struct.pack("<4IB", 0x3f34c2e6, 0x13b12c32, 0, 966, 1)
                       + struct.pack("<4IB", 0x2c1af9bf, 0x07df1229, 0, 961, 1))
          and override.refs[4:6] == [(19567, 7, "Ref", 108), (19567, 9, "Ref", 125)]
          and (19567, 9, "Ref", 55) in archive.source((19567, 7)).refs
          and archive.source((19567, 9)).refs == [(19567, 7, "cptr", 16)]
          and override.data[232:] == struct.pack("<6IB", 1, 1, 1, 1, 0x1bf0c89a, 0x1bf0c89a, 9),
          "Unexpected retail Apex Widemaw override")
    atlas, companion = add_painted_atlas(archive, resources.profile.site, "Acid Widemaw belly surface",
                                         (3441, 179), (3441, 4722), (3441, 181), "widemaw_belly", "acid")
    override.data = override.data[:20] + U32.pack(2) + rows + U32.pack(1) + color + struct.pack("<2IB", semantic, semantic, 3)
    override.arrays = [(textures, 2, 20), (variables, 1, 58)]
    override.refs = [(*atlas.key, "Ref", 40), (*companion.key, "Ref", 57)]

    # The Apex places its shader component immediately after destructibility.
    apex = archive.source((34891, 4))
    spawn = resources.clone((34891, 2))
    components, hierarchy = spawn.arrays
    count, start = components[1:]
    end = start + 4 + count
    check(components == (0x60d087ac6952eb69, 112, 31) and hierarchy == (0x64ea535b649b9761, 3, end)
          and U32.unpack_from(spawn.data, start) == (count,) and spawn.data[start + 4:end] == b"\x01" * count
          and [r[3] for r in spawn.refs[1:]] == list(range(start + 4, end))
          and apex.refs[-4:-2] == [(51199, 1, "Ref", 146), (19567, 0, "Ref", 147)]
          and archive.type_index((51199, 1)) == archive.type_index((24314, 2))
          and spawn.refs[-2:] == [(24314, 2, "Ref", end - 2), (34891, 60, "Ref", end - 1)],
          "Unexpected Widemaw spawn component order")
    spawn.data = spawn.data[:start] + U32.pack(count + 1) + spawn.data[start + 4:end] + b"\x01" + spawn.data[end:]
    spawn.arrays = [(components[0], count + 1, start), (hierarchy[0], hierarchy[1], end + 1)]
    spawn.refs[-1:] = [(*component.key, "Ref", end - 1), (34891, 60, "Ref", end)]


def attach_belly_mesh(archive, resources, lod):
    # Both health states, the transition after a hit, and the preload list
    # need to resolve to the same private belly. Keep the gameplay tags and
    # the original collision, bone bounds, damage rules and loot conditions.
    clone = resources.clone
    group = 24314
    destruction = clone((group, 2))
    part = clone((group, 120))
    intact = clone((group, 1020))
    damaged = clone((group, 108))
    model = clone((group, 255))
    check([r[:2] for r in part.refs] == [intact.source, intact.source, damaged.source]
          and intact.refs[0][:2] == damaged.refs[0][:2] == model.source
          and model.refs[0][:2] == lod.source == (3441, 123),
          "Unexpected Widemaw belly state or mesh")
    archive.redirect(model, lod.source, lod.key)
    archive.redirect(destruction, lod.source, lod.key)
    transitions = [(group, i) for i in (1947, 2043, 1171, 1610, 571)]
    check([r[:2] for r in intact.refs[1:]] == transitions, "Unexpected intact belly hit reactions")
    for key in transitions:
        check(clone(key).refs[2][:2] == damaged.source, "Unexpected Widemaw belly damage transition")

    # The hit controller indexes the belly using both link references and
    # serialized UUID keys. Rebuild the keys for the private part and reaction.
    owner = clone((group, 0))
    reaction = clone((group, 273))
    check(reaction.refs == [(*part.source, "Ref", 62)]
          and any(r[:2] == reaction.source for r in owner.refs)
          and any(r[:2] == part.source for r in destruction.refs),
          "Missing native Widemaw belly hit path")
    old_part = archive.source(part.source).uuid
    old_reaction = archive.source(reaction.source).uuid
    new_part, new_reaction = part.data[:16], reaction.data[:16]
    owner.data = replace_uuid(owner.data, hit_map_hash(old_part) + old_part + old_reaction,
                              hit_map_hash(new_part) + new_part + new_reaction, 1)
    owner.data = replace_uuid(owner.data, hit_map_hash(old_reaction) + old_reaction,
                              hit_map_hash(new_reaction) + new_reaction, 1)
    check(old_part not in owner.data and old_reaction not in owner.data, "Stale Widemaw belly hit lookup")
