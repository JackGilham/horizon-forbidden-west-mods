"""Keep the Notebook body and the normal and conditional Focus scans in step with combat."""
from graph import U32, check


# The normal scan and the Body page share one FocusScannableBody. Each machine
# also has a conditional scan that omits resistances.
# Values are (old, new) DamageTypeResource indices at their source array slots.
BODY_CHANGES = {
    "Shock Grazer": (6366, 84416, 10619, (2512, 43), (2512, 40), (2512, 50),
                     {22: (140, 123), 28: (123, 140)}),
    "Fire Lancehorn": (9358, 52005, 12283, (2352, 43), (2352, 44), (2352, 315),
                       {22: (139, 150), 28: (150, 139)}),
    "Frost Shell-Walker": (4952, 64738, 12033, (32980, 3), (32980, 2), (32980, 4),
                           {29: (139, 150)}),
    "Acid Widemaw": (9059, 80290, 10253, (37958, 2), (37958, 3), (37958, 5), {30: (140, None)}),
    "Shock Ravager": (8035, 23476, 11044, (27189, 3), (27189, 2), (27189, 5), {30: (150, None)}),
    "Purgewater Snapmaw": (8583, 75550, 11793, (34029, 3), (34029, 2), (34029, 6), {29: (150, None)}),
}


def remove_resistance(entry, offset):
    kind, count, start = entry.arrays[-1]
    check(len(entry.arrays) == 2 and U32.unpack_from(entry.data, start) == (count,)
          and count > 1 and start + 4 <= offset < start + 4 + count and entry.data[offset] == 1,
          f"Unexpected resistance array at {entry.source}")
    entry.data = entry.data[:start] + U32.pack(count - 1) + entry.data[start + 4:offset] + entry.data[offset + 1:]
    entry.arrays[-1] = (kind, count - 1, start)
    entry.refs = [(g, i, k, pos - (pos > offset)) for g, i, k, pos in entry.refs if pos != offset]


def author_notebook_affinities(archive, name, clone):
    catalogue, part, body, default, conditional, hidden, changes = BODY_CHANGES[name]
    for owner, target in (((1, catalogue), (1, part)), ((1, part), (1, body)),
                          (default, (1, body)), (conditional, hidden)):
        check(any(ref[:2] == target for ref in archive.source(owner).refs),
              f"Missing stock body path {owner} -> {target}")
        clone(owner)
    bodies = [((1, body), changes)]
    if 22 in changes:
        bodies.append((hidden, {22: changes[22]}))
    for key, updates in bodies:
        entry = clone(key)
        by_offset = {ref[3]: ref[:2] for ref in entry.refs}
        check(archive.source(key).kind == "FocusScannableBody"
              and all(by_offset.get(offset) == (2, old) for offset, (old, _) in updates.items()),
              f"Unexpected stock body affinities at {key}")
        for offset, (_, replacement) in sorted(updates.items(), reverse=True):
            if replacement is None:
                remove_resistance(entry, offset)
            else:
                entry.refs = [(2, replacement, kind, pos) if pos == offset else (group, index, kind, pos)
                              for group, index, kind, pos in entry.refs]
