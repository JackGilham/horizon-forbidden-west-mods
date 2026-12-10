"""Give one retail encounter a new loadout with a private Focus and Notebook identity."""
import struct
from dataclasses import dataclass
from typing import Callable

from graph import U32, check


@dataclass(frozen=True)
class FieldVariant:
    name: str
    stock_name: str
    description_edit: tuple[str, str]
    site: int
    point: int
    setup: tuple[int, int]
    gameplay: Callable


def matching(archive, entry, example):
    kind = archive.type_index(example)
    return list(dict.fromkeys(r[:2] for r in entry.refs if r[0] >= 0 and archive.type_index(r[:2]) == kind))


def single(items, purpose):
    check(len(items) == 1, f"Expected one {purpose}, found {items}")
    return items[0]


def field_ref(entry, offset):
    return single([r[:2] for r in entry.refs if r[3] == offset], f"reference at {offset} in {entry.source}")


def english(entry):
    length = int.from_bytes(entry.data[16:18], "little")
    return entry.data[18:18 + length].decode("utf-8")


def localized(entry, text):
    # The loader selects one of the 26 length-delimited UTF-8 strings.
    # The new field-guide copy is English for this playtest.
    pos = 16
    count = 0
    while pos < len(entry.data):
        length, = struct.unpack_from("<H", entry.data, pos)
        pos += 2 + length
        count += 1
    check(pos == len(entry.data) and count == 26, "Unknown localization record")
    data = text.encode("utf-8")
    entry.data = entry.data[:16] + (struct.pack("<H", len(data)) + data) * count


def edit_stock_description(entry, original, replacement):
    text = english(entry)
    check(text.count(original) == 1, f"Unexpected stock description at {entry.source}")
    localized(entry, text.replace(original, replacement))


def append_family_entry(entry, target):
    count, = U32.unpack_from(entry.data, 39)
    end = 43 + count
    check(entry.arrays == [(0x26e35ec6027209ba, count, 39)] and count > 0
          and entry.data[43:end] == b"\x01" * count
          and [r[3] for r in entry.refs if 43 <= r[3] < end] == list(range(43, end)),
          f"Unexpected Notebook family array at {entry.key}")
    entry.data = entry.data[:39] + U32.pack(count + 1) + entry.data[43:end] + b"\x01" + entry.data[end:]
    entry.arrays = [(entry.arrays[0][0], count + 1, 39)]
    entry.refs = [(*r[:3], r[3] + (r[3] >= end)) for r in entry.refs]
    entry.refs.append((*target, "Ref", end))
    entry.refs.sort(key=lambda r: r[3])


def link_private_copies(copies):
    for entry in copies.values():
        entry.refs = [(*copies[r[:2]].key, *r[2:]) if r[:2] in copies else r for r in entry.refs]


class FieldResources:
    def __init__(self, archive, profile):
        self.archive = archive
        self.profile = profile
        self.copies = {}

    def clone(self, key):
        if key not in self.copies:
            source = self.archive.source(key)
            check(not source.locators, f"Unexpected streamed resource in {self.profile.name}: {key}")
            check(source.kind not in ("LodMeshResource", "RegularSkinnedMeshResource", "GraphProgramResource", "GraphSoundResource"),
                  f"Expected {self.profile.name} to reference the retail {source.kind} at {key}")
            dest = 1 if key[0] == 1 else self.profile.site
            self.copies[key] = self.archive.object(key, destination_group=dest, variant=self.profile.name)
        return self.copies[key]

    def clone_program(self, key):
        # These Widemaw attacks store object references in a separate constants
        # resource. Keep the retail instructions and entry points byte-for-byte.
        source = self.archive.source(key)
        check(self.profile.name == "Acid Widemaw" and key[0] == 3441
              and source.kind == "GraphProgramResource" and not source.locators
              and sum(self.archive.type_index(r[:2]) == self.archive.type_index((3441, 3460))
                      for r in source.refs if r[0] >= 0) == 1,
              f"Expected a Widemaw program with one native constants table at {key}")
        if key not in self.copies:
            self.copies[key] = self.archive.object(key, destination_group=self.profile.site, variant=self.profile.name)
        return self.copies[key]


def author_field_variant(archive, profile, clone):
    point = archive.object((profile.site, profile.point), clone=False)
    check(archive.source(point.key).kind in ("SpawnpointGame", "AIBehaviorGroupMember"),
          f"Invalid spawnpoint or herd member for {profile.name}")
    spawn = clone(profile.setup)
    check(archive.source(profile.setup).kind == "SpawnSetup", f"Expected concrete loadout for {profile.name}")
    selectors = matching(archive, point, (25968, 0)) + matching(archive, point, (25968, 2))
    archive.redirect(point, single(selectors, "stock spawn choice"), spawn.key)

    collect = clone(single(matching(archive, spawn, (16027, 7)), "machine catalogue component"))
    catalogue = clone(single(matching(archive, collect, (1, 8583)), "machine catalogue entry"))
    fact = clone(field_ref(catalogue, 16))
    title = clone(field_ref(catalogue, 17))
    description = clone(field_ref(catalogue, 18))
    check(archive.source(fact.source).kind == "BooleanFact" and english(title) == profile.stock_name,
          f"Wrong source machine for {profile.name}")
    localized(title, profile.name)
    edit_stock_description(description, *profile.description_edit)

    container = single([(51179, i) for i, o in enumerate(archive.wire(51179).objects)
                        if o.kind == "CollectableTypeContainer" and any(r[:2] == catalogue.source for r in o.refs)],
                       f"Notebook family for {profile.name}")
    append_family_entry(archive.object(container, clone=False), catalogue.key)

    focus = clone(single(matching(archive, spawn, (34029, 0)), "Focus component"))
    scans = matching(archive, focus, (34029, 2))
    check(scans, f"Missing Focus scan information for {profile.name}")
    for key in scans:
        scan = clone(key)
        # ScannedTitle immediately follows ObjectUUID and the ability flag.
        archive.redirect(scan, field_ref(scan, 17), title.key)
    label = clone(single(matching(archive, spawn, (34029, 1)), "character description"))
    archive.redirect(label, field_ref(label, 16), title.key)

    profile.gameplay(archive, profile, clone)
    return profile.name, focus.data[:16], catalogue.data[:16]


def write_diagnostic_ids(path, identities):
    def initializer(data):
        return "{{" + ",".join(f"0x{b:02x}" for b in data) + "}}"

    lines = ["/* Generated from the Focus and Notebook resources in this archive. */"]
    for name, focus, catalogue in identities:
        check(name.isascii() and all(c.isalnum() or c in " -" for c in name), "Invalid diagnostic name")
        lines.append('{"' + name + '", ' + initializer(focus) + ", " + initializer(catalogue) + "},")
    path.write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")
