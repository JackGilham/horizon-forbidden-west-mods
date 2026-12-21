"""Generate Machine Lab's per-setup parts and armor map for Steam 1.5.80.0."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re


def uuid(value):
    if not re.fullmatch("[0-9a-f]{32}", value) or int(value, 16) == 0:
        raise ValueError(f"Invalid resource UUID {value}")
    return '"' + ''.join(f'\\x{byte:02x}' for byte in bytes.fromhex(value)) + '"'


def machines():
    catalogue = (Path(__file__).parent.parent / "Catalogue.h").read_text(encoding="ascii")
    entries = re.findall(r'\{"([^"]+)", "[^"]+", (\d+), (\d+),\s*\{([^}]+)\}', catalogue)
    if len(entries) != 138:
        raise ValueError("Expected the complete 138-setup catalogue")
    for name, group, index, data in entries:
        yield name, group, index, bytes(int(x, 16) for x in data.split(",")).hex()


def side(joint, helper):
    for origin in (helper, joint):
        match = re.search(r'(?:^|_)(l|left|r|right)(?:_|$)', origin, re.I)
        if match:
            return "Left" if match[1][0].lower() == "l" else "Right"
    return ""


def plate(joint):
    # Only classify armor by a joint's readable body region. Undescribed
    # plates get numbers instead of inferred locations.
    for token in ("hip", "calf", "belly", "thigh", "head", "wing", "neck", "spine", "tail",
                  "shoulder", "foot", "jaw", "chest", "leg", "knee", "shell", "arm", "horn"):
        if token in joint.lower():
            return token.capitalize() + " plate"
    return "Armor plate"


def pieces(rows):
    by_id = {}
    covers = defaultdict(set)
    paired = {}
    for uid, enabled, fact, joint, name, protectors, physics, activation, attack, helper, armor, mount, mesh, model, _, host in rows:
        if host != "true":
            continue
        if uid in by_id or "|" in name:
            raise ValueError(f"Ambiguous piece {uid} {name}")
        if fact != "false" or activation != "false" or physics != "true":
            continue
        if not name and (armor != "true" or enabled != "true"):
            continue
        if enabled == "false":
            # Some inactive records are duplicate states of a live mount,
            # e.g. Rollerback thrusters or a Scrounger's occupied antenna.
            occupants = [r for r in rows if r[1] == "true" and r[11] == mount]
            if occupants:
                if name not in ("Purgewater Sac", "Metalbite Sac"):
                    continue
                # Slitherfang uses one joint for two different sac meshes.
                # The same mesh with the opposite tag is a replacement.
                matches = [r[0] for r in occupants if r[12] == mesh and
                           {r[4], name} == {"Purgewater Sac", "Metalbite Sac"}]
                if len(matches) != 1 or matches[0] in paired:
                    raise ValueError(f"Unverified sac pair {uid}")
                paired[uid] = matches[0]
                paired[matches[0]] = uid
            elif name != "Antenna" or mount == "null":
                raise ValueError(f"Unverified optional mount {uid}")
        if name:
            for protector in filter(None, protectors.split(",")):
                covers[protector].add(name)
        by_id[uid] = (name, joint, side(joint, helper), enabled == "true", attack == "true", model)
    slots = []
    for uid, (name, joint, where, fitted, weapon, model) in by_id.items():
        category = 1 if weapon else 2 if name else 3
        if not name:
            name = next(iter(covers[uid])) + " cover" if len(covers[uid]) == 1 else plate(joint)
        if uid in paired:
            # Slot 1 holds Metalbite in the stock setup, slot 2 Purgewater.
            name += " 1" if (name == "Metalbite Sac") == fitted else " 2"
            category = 2
        title = name + (" - " + where if where else "")
        slots.append((category, title, uid, fitted))
    totals = Counter(r[1] for r in slots)
    indices = Counter()
    result = []
    slots.sort(key=lambda row: row[:2])
    positions = {slot[2]: i+1 for i, slot in enumerate(slots)}
    for category, title, uid, fitted in slots:
        indices[title] += 1
        if totals[title] > 1:
            title += f" {indices[title]}"
        if not re.fullmatch(r"[A-Za-z0-9 -]+", title):
            raise ValueError(f"Invalid piece name {title}")
        partner = positions[paired[uid]] if uid in paired else 0
        result.append((title, uid, category, int(fitted), partner, by_id[uid][-1]))
    if len(result) > 192:
        raise ValueError("Increase the selection mask before expanding the catalogue")
    return tuple(result)


def donors(machine, rows, entries):
    # An intact rigid model can be borrowed even when its own gameplay
    # switch is unavailable, e.g. unnamed eyes and alternate thrusters.
    labels = {uid: (name, group) for name, uid, group, *_ in entries}
    choices = []
    for uid, enabled, _, joint, name, _, _, _, attack, helper, _, _, mesh, model, rigid, _ in rows:
        if rigid != "true":
            continue
        if uid in labels:
            title, category = labels[uid]
        else:
            title = name
            if not title:
                hint = helper if helper and helper != "-" else joint
                title = next((label for token, label in (
                    ("eye", "Eye"), ("tailweapon", "Tail Weapon"), ("reargunplate", "Rear Gun Plate"),
                    ("spikelauncher", "Spike Launcher"), ("grenadelauncher", "Grenade Launcher"),
                    ("antler", "Antler"), ("antenna", "Antenna"), ("core", "Core"), ("resource", "Resource")
                ) if token in hint.lower()), "Body piece")
            if enabled == "false":
                title = "Alternate " + title
            where = side(joint, helper)
            title += " - " + where if where else ""
            category = 1 if attack == "true" else 2
        choices.append((category, title, uid, model, mesh))
    if len({r[2] for r in choices}) != len(choices):
        raise ValueError(f"Duplicate donor UUID on machine {machine}")
    totals = Counter(r[1] for r in choices)
    indices = Counter()
    used = set()
    for category, title, uid, model, mesh in sorted(choices):
        indices[title] += 1
        if totals[title] > 1:
            title += f" {indices[title]}"
        if title in used or not re.fullmatch(r"[A-Za-z0-9 -]+", title):
            raise ValueError(f"Invalid or duplicate donor name {title} on machine {machine}")
        used.add(title)
        yield f'    {{"{title}", {uuid(uid)}, {uuid(model)}, {uuid(mesh)}, {machine}, {category}}},'


def generate(index, output):
    groups = {}
    for line in index.read_text(encoding="utf-8").splitlines():
        kind, *fields = line.split("\t")
        if kind == "S":
            setup, resource, controller, override = fields
            if setup in groups:
                raise ValueError(f"Duplicate setup {setup}")
            rows = []
            groups[setup] = resource, controller, override, rows
        elif kind == "P":
            rows.append(fields)
        else:
            raise ValueError(line)
    pieces_by_set, frames, data, sources = {}, [], [], []
    donor_machines = 0
    counts = {}
    mounts = set()
    for name, _, _, setup in machines():
        resource, controller, override, rows = groups.pop(setup)
        entries = pieces(rows)
        portable = list(donors(len(frames), rows, entries))
        sources.extend(portable)
        donor_machines += bool(portable)
        if entries not in pieces_by_set:
            pieces_by_set[entries] = len(data)
            data.extend(f'    {{"{title}", {uuid(uid)}, {category}, {fitted}, {partner}, {uuid(model)}}},'
                        for title, uid, category, fitted, partner, model in entries)
        counts[name] = len(entries)
        target = uuid(resource) if entries or portable else '""'
        rig = '"", ""'
        if controller != "-":
            mounts.add(name)
            rig = f"{uuid(controller)}, {uuid(override)}"
        frames.append(f'    {{{uuid(setup)}, {target}, {pieces_by_set[entries]}, {len(entries)}, {rig}}}, /* {name} */')
    if mounts != {"Charger", "Clawstrider", "Acid Clawstrider", "Fire Clawstrider",
                  "Acid Bristleback", "Fire Bristleback", "Sunwing", "Waterwing"}:
        raise ValueError(f"Unexpected rideable bases {mounts}")
    if groups or {n for n, c in counts.items() if not c} != {"Frog (Corruptor field guide)", "Horus", "Tallneck"}:
        raise ValueError("Unexpected machine coverage")
    if sum(counts.values()) != 6174 or len(data) >= 65536 or len(sources) != 5966 or donor_machines != 136:
        raise ValueError("Unexpected Steam 1.5.80.0 part coverage")
    lines = ["/* Generated by authoring/parts.py from Steam 1.5.80.0 and the six field variants. */",
             "const LabPiece lab_pieces[] = {", *data, "};", "", "const LabFrame lab_frames[] = {", *frames, "};",
             "", "const LabDonor lab_donors[] = {", *sources, "};"]
    output.write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")
    print(f"{sum(bool(c) for c in counts.values())} editable machines, {sum(counts.values())} selections, "
          f"up to {max(counts.values())} pieces per build, {len(mounts)} rider rigs, "
          f"{len(sources)} donors from {donor_machines} machines")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--index", type=Path)
    args = parser.parse_args()
    if args.index:
        generate(args.index, args.output)
    else:
        args.output.write_text("".join(f"{g} {i} {uid}\n" for _, g, i, uid in machines()), encoding="ascii")
