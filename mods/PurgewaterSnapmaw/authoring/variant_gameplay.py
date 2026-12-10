"""Convert retail canisters on a private machine and its detached parts."""
from collections import Counter, defaultdict
from dataclasses import dataclass

from graph import check, hit_map_hash


@dataclass(frozen=True)
class Canister:
    tag: int             # DestructibilityPartTag in shared canister graph group 396
    item: int            # inventory and Notebook resources live in group 1
    title: int
    description: int
    scannable: int
    mesh_group: int      # standalone retail canister mesh, index 0
    focus_group: int     # detached canister Focus component, index 0


BLAZE = Canister(35, 165, 2587, 3946, 4399, 13324, 22008)
CHILLWATER = Canister(38, 174, 2398, 3196, 3195, 14705, 21652)
SPARKER = Canister(37, 78, 2579, 3941, 3940, 10036, 16393)


@dataclass(frozen=True)
class CanisterConversion:
    group: int           # normal machine's component group
    catalogue: int
    catalogue_part: int
    count: int
    original: Canister
    target: Canister


CANISTERS = {
    "Shock Grazer": CanisterConversion(13147, 6366, 42874, 4, BLAZE, SPARKER),
    "Fire Lancehorn": CanisterConversion(12404, 9358, 31248, 2, CHILLWATER, BLAZE),
}


def replace_uuid(data, old, new, count):
    check(data.count(old) == count, "Unexpected number of native UUID references")
    return data.replace(old, new)


def repair_part_maps(archive, group, copies):
    """Decima stores inline UUID keys/values alongside links to these parts."""
    owners = [e for i, e in copies.items() if group.objects[i].kind == "HitReactionComponentResource"]
    check(len(owners) == 1, "Expected one hit-reaction component")
    owner = owners[0]
    for i, reaction in copies.items():
        if group.objects[i].kind != "HitReactionPartResource":
            continue
        parts = [ref[:2] for ref in reaction.refs if ref[0] == owner.source[0] and
                 group.objects[ref[1]].kind == "DestructibilityPart"]
        check(len(parts) == 1 and parts[0][1] in copies, "Missing private reaction part")
        old_part = archive.source(parts[0]).uuid
        new_part = copies[parts[0][1]].data[:16]
        old_reaction = group.objects[i].uuid
        new_reaction = reaction.data[:16]
        # DestructToReactionPart maps the part key to a reaction UUID.
        owner.data = replace_uuid(owner.data, hit_map_hash(old_part) + old_part + old_reaction,
                                  hit_map_hash(new_part) + new_part + new_reaction, 1)
        # Both SeriesPerPart and DestructibilityPartHealthLimitSeriesPerPart
        # key on the reaction UUID.
        owner.data = replace_uuid(owner.data, hit_map_hash(old_reaction) + old_reaction,
                                  hit_map_hash(new_reaction) + new_reaction, 2)
        check(old_part not in owner.data and old_reaction not in owner.data, "Stale hit-reaction UUID")
    for i, series in copies.items():
        if group.objects[i].kind == "HitReactionSeriesResource":
            old = group.objects[i].uuid
            new = series.data[:16]
            # KnownSeriesUUIDs stores a hashed key. The part's series list
            # stores the same UUID as a value without its own key hash.
            owner.data = replace_uuid(owner.data, hit_map_hash(old) + old, hit_map_hash(new) + new, 1)
            owner.data = replace_uuid(owner.data, old, new, 1)


def author_gameplay(archive, profile, clone):
    family = CANISTERS[profile.name]
    original, target = family.original, family.target
    group = archive.wire(family.group)
    old_tag = archive.source((396, original.tag)).uuid
    new_tag = archive.source((396, target.tag)).uuid
    changes = {
        (1, original.item): (1, target.item),
        (original.mesh_group, 0): (target.mesh_group, 0),
        (original.focus_group, 0): (target.focus_group, 0),
    }
    # Find just the paths back from changed parts, pickups, models, and loot
    # to this machine's normal components. Keep all other objects in stock.
    parents = defaultdict(set)
    seeds = set()
    edits = []
    counts = Counter()
    for index, obj in enumerate(group.objects):
        raw = group.raw[obj.offset:obj.offset + obj.length]
        if old_tag in raw:
            check(obj.kind == "DestructibilityPart" and raw.count(old_tag) == 1, "Unexpected canister tag owner")
            seeds.add(index)
            counts["parts"] += 1
        for child_group, child_index, _, _ in obj.refs:
            child = (child_group, child_index)
            if child_group == family.group:
                parents[child_index].add(index)
            if child in changes:
                seeds.add(index)
                counts[obj.kind] += 1
                edits.append((index, child))
    count = family.count
    check(counts == {"parts": count * 2, "ModelPartResource": count * 2, "DestructibilityResource": 1,
                     "LootItem": 1, "PickUpComponentResource": count, "EntityResource": count},
          f"Unexpected attached/loose canister layout for {profile.name}: {counts}")

    required = set(seeds)
    pending = list(seeds)
    while pending:
        upstream = parents[pending.pop()] - required
        required.update(upstream)
        pending.extend(upstream)
    roots = {(family.group, i) for i in required if not parents[i]}
    spawn_refs = {ref[:2] for ref in clone(profile.setup).refs}
    check(len(roots) == 3 and roots <= spawn_refs and
          {group.objects[i].kind for _, i in roots} ==
          {"DestructibilityResource", "HitReactionComponentResource", "LootComponentResource"},
          f"Unexpected retail component roots for {profile.name}")
    copies = {i: clone((family.group, i)) for i in sorted(required)}
    for i in seeds:
        if group.objects[i].kind == "DestructibilityPart":
            copies[i].data = replace_uuid(copies[i].data, old_tag, new_tag, 1)
    for index, child in edits:
        archive.redirect(copies[index], child, changes[child])
    repair_part_maps(archive, group, copies)

    catalogue = clone((1, family.catalogue))
    check(sum(r[:2] == (1, original.item) for r in catalogue.refs) == 2,
          "Expected one body loot and one part loot entry")
    archive.redirect(catalogue, (1, original.item), (1, target.item))
    catalogue.data = replace_uuid(catalogue.data, hit_map_hash(old_tag) + old_tag,
                                  hit_map_hash(new_tag) + new_tag, 1)
    # The common Focus category already has every canister type. Its tag
    # selects the correct record. Keep the Notebook highlight for this rig.
    part = clone((1, family.catalogue_part))
    for old, new in ((original.title, target.title), (original.description, target.description),
                     (original.scannable, target.scannable)):
        archive.redirect(part, (1, old), (1, new))
