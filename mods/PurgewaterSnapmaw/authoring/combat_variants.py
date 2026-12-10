"""Variant-owned weapon and Notebook changes for three field encounters."""
import struct

from field_variants import localized
from graph import check


def copy_path(clone, *keys):
    """Require an existing retail edge before copying each object along the path."""
    owner = clone(keys[0])
    for target in keys[1:]:
        check(any(ref[:2] == target for ref in owner.refs),
              f"Missing combat resource {owner.source} -> {target}")
        owner = clone(target)
    return owner


def use_donor(archive, owner, original, donor, target):
    check(any(ref[:2] == target for ref in archive.source(donor).refs),
          f"Unexpected donor resource {donor} -> {target}")
    archive.redirect(owner, original, target)


def describe_part(clone, catalogue, part, description, text):
    # Use the same field-guide localization encoding as the machine descriptions.
    entry = copy_path(clone, (1, catalogue), (1, part), (1, description))
    localized(entry, text)


def projectile_pool(archive, clone, bolts, original, donor, area_key, donor_damage, host_damage,
                    previous_element, element):
    # The Bellowback creates this ground effect on MsgProjectileExploded. Keep
    # its element-specific graphics and audio with the host's damage and duration.
    pending = [donor]
    seen = set()
    while pending:
        key = pending.pop()
        if key in seen or key in (donor_damage, (15716, 148)):
            continue
        seen.add(key)
        owner = clone(key)
        pending.extend(ref[:2] for ref in owner.refs if ref[0] == donor[0])
    check(area_key in seen, f"Missing ground damage area for {donor}")
    if donor == (15716, 153):
        # The other retail Frost pool uses these same particles/light with a
        # standalone Frost sound. Its shipped audio program can stay shared.
        use_donor(archive, clone((15716, 25)), (15716, 148), (15716, 36), (51224, 0))
    settings = clone(host_damage)
    use_donor(archive, settings, previous_element, donor_damage, element)
    area = clone(area_key)
    archive.redirect(area, donor_damage, settings.key)
    check(len(area.data) == 96 and struct.unpack_from("<f", area.data, 44) == (10.0,),
          f"Unexpected ground effect lifetime at {area_key}")
    area.data = area.data[:44] + struct.pack("<f", 5.0) + area.data[48:]
    for bolt in bolts:
        archive.redirect(clone(bolt), original, clone(donor).key)


def author_combat(archive, profile, clone):
    if profile.name == "Acid Widemaw":
        # Both mud-spray modes share a magazine. Preserve the Widemaw's lob,
        # intact Purgewater storage, mud splatter and physical secondary damage.
        for mode in (10, 22):
            copy_path(clone, profile.setup, (3441, mode), (3441, 539))
        blast = copy_path(clone, (3441, 539), (3441, 418), (3441, 1716), (3441, 6670))
        damage = copy_path(clone, blast.source, (3441, 4661))
        use_donor(archive, damage, (2, 166), (15725, 86), (2, 123))
        impact = copy_path(clone, blast.source, (3441, 5972))
        use_donor(archive, impact, (31676, 1), (15725, 140), (43461, 0))
        use_donor(archive, impact, (3441, 935), (15725, 140), (36242, 0))
        projectile_pool(archive, clone, [(3441, 1716)], (3441, 4837), (15725, 220),
                        (15725, 232), (15725, 82), (3441, 5868), (2, 166), (2, 123))
        describe_part(clone, 9059, 50185, 13506,
                      "Supplies the mud sprayers. Destroy to disable corrosive volleys or leave intact to harvest Purgewater.")
    elif profile.name == "Frost Shell-Walker":
        # Stationary and moving volleys share a projectile. The homing bolt
        # keeps its separate mover, grenade trigger, damage and distance curves.
        for mode in (26, 28):
            copy_path(clone, profile.setup, (4475, mode), (4475, 145))
        copy_path(clone, profile.setup, (4475, 38), (4475, 932))
        for magazine, ammo, bolt, blast, damage, impact, trail, trail_particles in (
                (145, 837, 919, 796, 627, 1249, 749, 61989),
                (932, 641, 1013, 719, 497, 1111, 806, 46962)):
            explosion = copy_path(clone, (4475, magazine), (4475, ammo), (4475, bolt), (4475, blast))
            elemental = copy_path(clone, explosion.source, (4475, damage))
            use_donor(archive, elemental, (2, 140), (15716, 187), (2, 150))
            fx = copy_path(clone, explosion.source, (4475, impact))
            use_donor(archive, fx, (33566, 0), (15716, 70), (43403, 0))
            use_donor(archive, fx, (21867, 0), (15716, 70), (38105, 0))
            if impact == 1111:
                use_donor(archive, fx, (29211, 0), (15716, 70), (40166, 0))
            flight = copy_path(clone, (4475, bolt), (4475, trail))
            use_donor(archive, flight, (trail_particles, 0), (15716, 122), (58538, 0))
            use_donor(archive, flight, (36429, 0), (15716, 122), (42062, 0))
        projectile_pool(archive, clone, [(4475, 919), (4475, 1013)], (4475, 303), (15716, 153),
                        (15716, 93), (15716, 48), (4475, 592), (2, 140), (2, 150))
        describe_part(clone, 4952, 23134, 17422,
                      "This weapon fires Frost bolts in volleys and can launch a homing shot. Detach or destroy it to disable those attacks.")
        title = copy_path(clone, (1, 23134), (1, 9795), (1, 9585))
        localized(title, "Frost Launcher")
        for scan in ((32980, 2), (32980, 3)):
            copy_path(clone, scan, (2426, 3), (1, 9795))
        describe_part(clone, 4952, 40047, 16772,
                      "Powers the weapon claw and shield. Destroy to disable them or leave intact to recover additional loot.")
    elif profile.name == "Shock Ravager":
        # The mounted cannon uses a hitscan ejector. Its blue tracer and energy
        # muzzle light are already appropriate for the ground discharge's element.
        cannon = copy_path(clone, profile.setup, (3895, 0), (3895, 859), (3895, 1258))
        use_donor(archive, cannon, (2, 34), (3895, 1905), (2, 140))
        describe_part(clone, 8035, 56545, 16294,
                      "The mounted cannon fires rapid Shock rounds at long range. Tear it off to disable the machine's ranged attack.")
    else:
        raise ValueError(f"Unknown combat variant {profile.name}")
