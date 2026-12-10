"""Set elemental damage and buildup on the variant's concrete SpawnSetup."""
from graph import U32, check


# Each retail row carries its matching damage filter, damage and severity
# multipliers, and elemental affinity fact. Omitted affinities keep their
# original component. Removing a row restores the ordinary neutral response.
SHOCK_WEAK_LOW = (14510, 0)
ACID_WEAK_LOW = (17734, 0)
FIRE_WEAK_HIGH = (38396, 0)
FROST_WEAK_HIGH = (36488, 0)
SHOCK_RESIST_LOW = (1261, 0)
SHOCK_RESIST_HIGH = (1261, 3)
FIRE_RESIST_LOW = (1261, 1)
FROST_RESIST_LOW = (1261, 5)
FROST_RESIST_HIGH = (1261, 6)
ACID_RESIST_LOW = (1261, 4)
ACID_RESIST_HIGH = (1261, 15)
WATER_RESIST_LOW = (1261, 7)
WATER_RESIST_HIGH = (1261, 18)

AFFINITIES = {
    "Shock Grazer": {
        SHOCK_WEAK_LOW: ACID_WEAK_LOW, ACID_RESIST_LOW: SHOCK_RESIST_LOW,
    },
    "Fire Lancehorn": {
        FIRE_WEAK_HIGH: FROST_WEAK_HIGH, FROST_RESIST_LOW: FIRE_RESIST_LOW,
    },
    "Acid Widemaw": {
        ACID_RESIST_LOW: ACID_RESIST_HIGH, SHOCK_RESIST_LOW: None,
    },
    "Frost Shell-Walker": {
        FIRE_RESIST_LOW: FROST_RESIST_LOW,
    },
    "Shock Ravager": {
        SHOCK_RESIST_LOW: SHOCK_RESIST_HIGH, FROST_RESIST_HIGH: None,
    },
    "Purgewater Snapmaw": {
        WATER_RESIST_LOW: WATER_RESIST_HIGH, FROST_RESIST_LOW: None,
    },
}


def remove_component(spawn, offset):
    # ComponentResources holds one serialized non-null reference per byte.
    # Preserve the subsequent SpawnSetupHierarchy and shift its array metadata.
    matches = [(i, count, start) for i, (kind, count, start) in enumerate(spawn.arrays)
               if kind == 0x60d087ac6952eb69 and start + 4 <= offset < start + 4 + count]
    check(len(matches) == 1, "Missing native SpawnSetup component array")
    index, count, start = matches[0]
    end = start + 4 + count
    check(U32.unpack_from(spawn.data, start)[0] == count and spawn.data[start + 4:end] == b"\x01" * count and
          [r[3] for r in spawn.refs if start + 4 <= r[3] < end] == list(range(start + 4, end)),
          "Unexpected component reference layout")
    spawn.data = spawn.data[:start] + U32.pack(count - 1) + spawn.data[start + 4:offset] + spawn.data[offset + 1:]
    spawn.refs = [(*ref[:3], ref[3] - (ref[3] > offset)) for ref in spawn.refs if ref[3] != offset]
    spawn.arrays = [(kind, size - (i == index), pos - (pos > offset))
                    for i, (kind, size, pos) in enumerate(spawn.arrays)]


def author_affinities(archive, name, setup, clone):
    spawn = clone(setup)
    check(spawn.key != setup and archive.source(setup).kind == "SpawnSetup", f"Expected private {name} spawn")
    changes = AFFINITIES[name]
    modifier_type = archive.type_index(SHOCK_RESIST_LOW)
    for original, replacement in changes.items():
        matches = [r for r in spawn.refs if r[:2] == original]
        check(len(matches) == 1 and matches[0][2] == "Ref" and archive.type_index(original) == modifier_type,
              f"Unexpected {name} elemental component {original}")
        if replacement is None:
            remove_component(spawn, matches[0][3])
        else:
            check(archive.type_index(replacement) == modifier_type and not any(r[:2] == replacement for r in spawn.refs),
                  f"Invalid or duplicate {name} elemental component {replacement}")
            archive.redirect(spawn, original, replacement)
