"""Author the Purgewater Snapmaw and five field variants from Steam 1.5.80.0 resources."""
import argparse
from hashlib import sha256
from pathlib import Path
from field_variants import (FieldResources, append_family_entry, author_field_variant, edit_stock_description,
                            link_private_copies, localized, write_diagnostic_ids)
from graph import Archive, U32, check, hit_map_hash
from mortar_visual import add_mortar_trail
from sac_surface import add_sac_surface


SITE = 87605
# Export these retail groups with StockWire before rebuilding the variant assets.
GROUPS = (
    1, 2, 396, 837, 2174, 2352, 2426, 2512, 3441, 3895, 4475, 12404, 13147, 13451,
    15272, 15716, 15725, 16027, 19567, 22527, 23488, 24314, 25968, 27189, 32980,
    34029, 34891, 37708, 37958, 40407, 40928, 42211, 42463, 43345, 48688, 51179, 51207, 51316, 54201, 55367,
    77567, 78566, 79235, 81805, SITE, 90227,
)


def rekey_sac_hit_maps(archive):
    component = archive.clones[16027, 9]
    old_sac = archive.source((16027, 44)).uuid
    old_reaction = archive.source((16027, 347)).uuid
    new_sac = archive.clones[16027, 44].data[:16]
    new_reaction = archive.clones[16027, 347].data[:16]
    # DestructToReactionPart maps a part UUID to its hit-reaction UUID.
    # SeriesPerPart uses that hit-reaction UUID as the key for 29 series.
    data = bytearray(component.data)
    check(U32.unpack_from(data, 72)[0] == 47 and U32.unpack_from(data, 3417)[0] == 52,
          "Unexpected hit-reaction map sizes")
    check(data.count(old_sac) == 1 and data.count(old_reaction) == 2 and
          data[1012:1048] == hit_map_hash(old_sac) + old_sac + old_reaction and
          data[22061:22085] == hit_map_hash(old_reaction) + old_reaction + U32.pack(29),
          "Unexpected Snapmaw sac hit-reaction keys")
    data[1012:1048] = hit_map_hash(new_sac) + new_sac + new_reaction
    data[22061:22081] = hit_map_hash(new_reaction) + new_reaction
    component.data = bytes(data)


def attach_sac_shader(archive):
    # Allocate the published shader identities here. Append the new atlas after
    # all previously published objects so the encounter keeps its saved IDs.
    component = archive.object((22527, 0), destination_group=SITE)
    archive.object((22527, 12), destination_group=SITE)

    spawn = archive.clones[25968, 2]
    check(spawn.arrays == [(0x60d087ac6952eb69, 106, 31), (0x64ea535b649b9761, 3, 141)]
          and len(spawn.refs) == 107 and spawn.refs[-1][3] == 140, "Unexpected spawn component layout")
    spawn.data = spawn.data[:31] + U32.pack(107) + spawn.data[35:141] + b"\x01" + spawn.data[141:]
    spawn.arrays = [(spawn.arrays[0][0], 107, 31), (spawn.arrays[1][0], 3, 142)]
    spawn.refs.append((*component.key, "Ref", 141))


def add_sac_idle(archive):
    # Standard and Apex both use IdleFX on the same gullet graph and joint.
    # Keep its start/stop ownership and emission footprint. The water bomb's
    # compact turquoise layer supplies the particle material and gradient.
    archive.object((16027, 1005), destination_group=SITE)
    archive.object((16027, 1308), destination_group=SITE)
    particles = archive.object((16027, 1134), destination_group=SITE)
    water = archive.object((54201, 20), destination_group=SITE)
    archive.redirect(water, (54201, 7), (16027, 1016))
    check(particles.arrays == [(0x880acd7c19906b70, 2, 32)]
          and particles.refs == [(16027, 1653, "Ref", 36), (16027, 522, "Ref", 37)]
          and particles.data[32:] == U32.pack(2) + b"\x01\x01", "Unexpected gullet idle systems")
    particles.data = particles.data[:32] + U32.pack(1) + b"\x01"
    particles.refs = [(*water.key, "Ref", 36)]
    particles.arrays = [(particles.arrays[0][0], 1, 32)]


def author(archive):
    def copy(group, *indices):
        for index in indices:
            archive.object((group, index), destination_group=SITE)

    def change(key, original, target):
        archive.redirect(archive.clones[key], original, target)

    # Global persistent identity, stored with the base catalogue. Only the one
    # family membership array changes. All combat resources belong to the site.
    for index in (8583, 5550, 2542, 8009, 70264, 10981, 3962, 81411, 11247):
        archive.object((1, index))
    for index, text in {
        2542: "Purgewater Snapmaw",
        3962: "Purgewater Sac", 11247: "Purgewater Gullet",
        81411: "Rupture this sac to release Purgewater and disable the mortar. Leave it intact to harvest Snapmaw Sac Webbing and Purgewater.",
    }.items():
        localized(archive.clones[1, index], text)
    edit_stock_description(archive.clones[1, 8009], "elemental materials", "Purgewater")
    catalogue = archive.clones[1, 8583]
    slots = [i for i, ref in enumerate(catalogue.refs) if ref == (1, 174, "Ref", 447)]
    check(len(slots) == 1, "Stock sac loot changed")
    catalogue.refs[slots[0]] = (1, 173, "Ref", 447)
    append_family_entry(archive.object((51179, 58), clone=False), catalogue.key)

    # Keep the published private resource indices. All three site points reuse
    # the same concrete loadout, with their own positions and patrol commands.
    for i, obj in enumerate(archive.wire(25968).objects):
        if obj.kind == "SpawnSetupGroup": copy(25968, i)
    copy(25968, 2)
    points = [i for i, obj in enumerate(archive.wire(SITE).objects) if obj.kind == "SpawnpointGame"]
    check(points == [4, 5, 12], "Unexpected Snapmaw site spawnpoints")
    for index in points:
        point = archive.object((SITE, index), clone=False)
        archive.redirect(point, (25968, 0), archive.clones[25968, 2].key)

    # Character label, both conditional scan paths, and the ordinary throat
    # tag. The cauldron override comes from the stock machine.
    copy(34029, 0, 1, 2, 3)
    copy(2426, 0)
    copy(16027, 7)
    change((34029, 1), (34029, 4), archive.clones[1, 2542].key)

    # The mortar has three separate outcomes: direct splash, ground hazard and
    # its airborne trail. The sac's rupture has a different explosion owner.
    copy(16027, 3, 2, 1, 1406, 1512, 1783, 571, 667, 1027, 1471, 1629,
         8, 1414, 793, 597, 1073, 1848, 1607)
    for index in (667, 1073):
        change((16027, index), (2, 150), (2, 166))
    for index in (571, 597):
        effect = archive.clones[16027, index]
        check(effect.data[-4:] == U32.pack(5), "Expected a Cryo AI danger area")
        effect.data = effect.data[:-4] + U32.pack(3)  # stock canister blast classification
    # Use native pool lifetime, radius, tick interval and damage. Copy only the
    # donor's small objects; particle and sound assets are streamed leaves.
    copy(2174, 1023, 2157, 4237, 3709, 4798, 1654, 4320)
    change((16027, 1629), (16027, 1500), archive.clones[2174, 1023].key)
    # Both stock Snapmaw FX owners combine audio and particles. Feed them the
    # matching native Purgewater canister components' leaf resources.
    for owner, sound, particles in ((1848, (16027, 475), (43403, 0)), (1607, (18650, 0), (48990, 0))):
        change((16027, owner), sound, (38869, 0))
        change((16027, owner), particles, (43491, 0))
    # This is the bomb's glint. Its moving water trail is a separate entity component.
    copy(51316, 8, 21, 23, 100)
    change((16027, 1783), (16027, 1596), archive.clones[51316, 8].key)

    # LootSlotSettings and its tag condition still belong to the stock machine.
    # Only the fluid in the intact sac changes. The webbing keeps its native ID.
    copy(16027, 0, 1691, 1092, 1435)
    change((16027, 1435), (1, 174), (1, 173))

    copy(16027, 9, 347, 10, 44, 1517, 117, 234, 1813, 1459, 1203, 1685, 1358)
    rekey_sac_hit_maps(archive)
    # The gullet graph independently requests an elemental hit reaction on its
    # owner. Use the Snapmaw body's Water series for that request.
    copy(16027, 1019)
    change((16027, 1019), (36464, 0), (42986, 0))
    attach_sac_shader(archive)
    add_sac_idle(archive)

    return catalogue


def main():
    from affinities import author_affinities
    from notebook_affinities import author_notebook_affinities
    from roster import ROSTER
    from shellwalker_cargo import add_shellwalker_cargo
    from widemaw_attacks import author_widemaw_attacks
    from widemaw_boulder import author_widemaw_boulder
    from widemaw_effects import author_widemaw_effects, author_widemaw_animation_effects
    from widemaw_sac import author_widemaw_sac
    from widemaw_mesh import author_widemaw_mesh
    from widemaw_surface import attach_belly_mesh, author_widemaw_surface

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("stock_wire", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    archive = Archive(args.package, args.stock_wire)
    catalogue = author(archive)
    identities = [("Purgewater Snapmaw", archive.clones[34029, 0].data[:16], catalogue.data[:16])]
    fields = [(profile, FieldResources(archive, profile)) for profile in ROSTER]
    # Allocate the published encounters first to retain 0.2.0's saved Notebook
    # identities and object indices when appending their new body resources.
    for profile, resources in fields:
        identities.append(author_field_variant(archive, profile, resources.clone))

    def clone_snapmaw(key):
        return archive.object(key, destination_group=1 if key[0] == 1 else SITE)

    author_affinities(archive, "Purgewater Snapmaw", (25968, 2), clone_snapmaw)
    author_notebook_affinities(archive, "Purgewater Snapmaw", clone_snapmaw)
    add_mortar_trail(archive)
    add_sac_surface(archive)
    link_private_copies(archive.clones)
    check(not any(ref[0] in (2174, 51316) for e in archive.changed[SITE] for ref in e.refs),
          "Accidental dependency on a whole donor machine or weapon")
    for profile, resources in fields:
        author_affinities(archive, profile.name, profile.setup, resources.clone)
        author_notebook_affinities(archive, profile.name, resources.clone)
    # Append corrections after all published resource IDs have been allocated.
    for profile, resources in fields:
        if profile.name == "Frost Shell-Walker":
            add_shellwalker_cargo(archive, resources.clone(profile.setup))
        elif profile.name == "Acid Widemaw":
            author_widemaw_effects(archive, resources)
            author_widemaw_attacks(archive, resources)
            author_widemaw_sac(archive, resources)
            author_widemaw_animation_effects(archive, resources)
            author_widemaw_boulder(archive, resources)
            author_widemaw_surface(archive, resources)
            attach_belly_mesh(archive, resources, author_widemaw_mesh(archive, resources))
        link_private_copies(resources.copies)
    archive.write(args.output)
    write_diagnostic_ids(args.output / "MachineIds.inc", identities)
    for filename in ("graph.pws", "links.pws", "payload.pwr", "sac_surface.core.stream", "widemaw_belly.core.stream"):
        path = args.output / filename
        print(f"{filename}  {len(path.read_bytes())} bytes  {sha256(path.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    main()
