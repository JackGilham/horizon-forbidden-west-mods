"""Attach the shipped Purgewater bomb's continuous trail to the Snapmaw mortar."""
from graph import U32, check


def add_mortar_trail(archive):
    projectile = archive.clones[16027, 1783]
    trail = archive.object((51316, 6), destination_group=projectile.key[0])
    check(archive.source(trail.source).kind == "ProjectileTrailComponentResource" and
          trail.refs == [(54201, 0, "Ref", 93)], "Unexpected Purgewater projectile trail")

    # The throwable's component array ends immediately before its separate
    # TrailEffectComponent reference. Keep that flash/light and all its fields.
    component_type = 0x60d087ac6952eb69
    components = [(3788, 130), (3788, 126), (16027, 1027), (3788, 127),
                  (3788, 142), (3788, 112), (3788, 115)]
    end = 40
    check(projectile.arrays == [(component_type, 7, 29)] and
          projectile.data[29:end] == U32.pack(7) + b"\x01" * 7 and
          projectile.refs[:7] == [(*key, "Ref", 33 + i) for i, key in enumerate(components)] and
          projectile.refs[7] == (*archive.clones[51316, 8].key, "Ref", end),
          "Unexpected Snapmaw mortar component layout")
    projectile.data = projectile.data[:29] + U32.pack(8) + projectile.data[33:end] + b"\x01" + projectile.data[end:]
    projectile.arrays = [(component_type, 8, 29)]
    projectile.refs = (projectile.refs[:7] + [(*trail.key, "Ref", end)] +
                       [(group, index, kind, off + 1) for group, index, kind, off in projectile.refs[7:]])
