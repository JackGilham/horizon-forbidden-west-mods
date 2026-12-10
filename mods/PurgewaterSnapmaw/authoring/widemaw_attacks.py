"""Bind the Acid Widemaw's attack modes and animation events to its elemental resources."""
from collections import defaultdict

from graph import check


# Follow attack definitions only. Mesh, audio, physical destruction and other
# machine systems retain their stock owners. Private copies are needed only
# on a path to a changed leaf, even when several attacks share that path.
ATTACK_TYPES = set("""
RangedWeaponModeResource MeleeWeaponModeResource MeleeWeaponModeDamageEvent
MagazineResource EntityProjectileAmmoResource ThrowableResource ExplosionResource
NodeConstantsResource GraphProgramResource NodeGraphComponentResource ExecuteNodeGraphAction
EntityResource EntityComponentSetResource OverrideGraphProgramResource NodeGraphObjectVariableOverride
DamageSettings DamageClampSettings DamageAreaResource DamageAreaHelperResource DamageAreaComponentResource
MeleeDamageComponentResource MeleeDamageShapeResource GraphControlAttackEventComponentResource
GrabbedEntityComponentResource FiringSequenceGraphEvent AnimatedFiringSequenceStage AnimatedFiringSequenceResource
""".split())


def author_widemaw_attacks(archive, resources):
    group = 3441
    wet, acid = (2, 166), (2, 123)
    pool, normal_ammo, alternate_ammo = (group, 209), (group, 418), (group, 464)
    acid_pool = resources.copies[15725, 176]
    spawn = archive.source(resources.profile.setup)
    # Besides weapon modes, these stock machine components deliver damage on
    # animation events and from released rocks. The sac has a separate rupture.
    roots = {r[:2] for r in spawn.refs if r[0] == group and
             (archive.source(r[:2]).kind in ("MeleeWeaponModeResource", "RangedWeaponModeResource", "EntityComponentSetResource")
              or r[1] in (25, 62, 68))}
    check({(group, i) for i in (4, 10, 18, 22, 25, 33, 62, 68)} <= roots, "Missing Widemaw attack roots")
    source_for = {copy.key: key for key, copy in resources.copies.items()}
    parents = defaultdict(set)
    targets = {pool, normal_ammo, alternate_ammo}
    visited = set()
    pending = list(roots)
    while pending:
        key = pending.pop()
        if key in visited or key == pool:
            continue
        visited.add(key)
        source = archive.source(key)
        entry = resources.copies.get(key, source)
        for ref in entry.refs:
            child = source_for.get(ref[:2], ref[:2])
            if child == wet and source.kind in ("DamageClampSettings", "DamageSettings"):
                targets.add(key)
            if child[0] == group and archive.source(child).kind in ATTACK_TYPES:
                parents[child].add(key)
                pending.append(child)

    needed = set()
    pending = list(targets)
    while pending:
        key = pending.pop()
        if key not in needed:
            needed.add(key)
            pending.extend(parents[key])
    check({(group, i) for i in (4, 10, 18, 22, 25, 539, 6293, 3460, 4364, 4209, 1004)} <= needed,
          "Missing spray selection, mud blast, vacuum ball or damage caps")
    for key in sorted(needed - {pool}):
        kind = archive.source(key).kind
        copy = resources.clone_program(key) if kind == "GraphProgramResource" else resources.clone(key)
        if kind in ("DamageSettings", "DamageClampSettings") and any(r[:2] == wet for r in copy.refs):
            check(all(r[:2] != acid for r in copy.refs), f"Ambiguous Widemaw Acid cap or damage setting at {key}")
            archive.redirect(copy, wet, acid)
        if any(r[:2] == pool for r in copy.refs):
            archive.redirect(copy, pool, acid_pool.key)

    # The magazine evaluates both ammo references when its conditions change.
    # Keep its physical-only alternate available when the elemental shot is
    # disabled. Only the elemental choice should produce Corroding or a pool.
    alternate = resources.copies[alternate_ammo]
    check(any(r[:2] == (group, 6525) for r in alternate.refs)
          and any(r[:2] == (group, 4352) for r in archive.source((group, 6525)).refs)
          and archive.source((group, 756)).refs[0][:2] == (2, 222),
          "Unexpected conditional physical mud volley")
