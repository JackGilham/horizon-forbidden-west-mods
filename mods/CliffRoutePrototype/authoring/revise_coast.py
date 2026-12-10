"""Apply the marked coastal-cliff playtest corrections to the 0.2.0 contacts."""

import argparse
import csv
import hashlib
from collections import defaultdict
from pathlib import Path

import numpy as np

from bake_coast import ROCK_MATERIAL
from check_clearance import point

# Stable across LF/CRLF and platforms. Shelf IDs below refer to this specific bake.
BASELINE_SHA256 = "7ffa41fdd488388472afce13fba0d4921e9207993ad004c9132d2d9e4a2d874f"
FOREGROUND = {
    ("72096:2413", "10", "89:0"),
    ("72096:2413", "15", "197:0"),
    ("72096:2413", "17", "253:0"),
    ("72096:2413", "2", "197:0"),
    ("72096:2413", "3", "197:0"),
    ("72096:2413", "4", "89:0"),
    ("72096:2413", "9", "89:0"),
    ("72096:2168", "26", "89:0"),
}
# Only these two toe contacts on the large shared wall fall on the marked red rocks.
# The third contact sits on a 35.8-degree surface midway up the yellow band.
INDIVIDUAL = {
    (113, 0): ("72096:797", "17", "253:0"),
    (272, 0): ("72096:797", "17", "253:0"),
    (503, 0): ("72096:797", "38", "661:0"),
}

# These world-space endpoints were selected on the frontmost rock in the marked
# yellow band. Long contacts follow convex rock edges. Short contacts stay on one
# steep facet and use the game's existing point-grip display. Each has its own normal.
# fmt: off
PLACEMENTS = {
    "lower lip": (("72096:797", "30", "1103:0"),
                  (-1127.526974, -2525.801908, 273.727238), (-1128.185200, -2525.087400, 274.243200), (-0.431889, -0.754604, 0.494009)),
    "upper lip": (("72096:797", "30", "1103:0"),
                  (-1126.105900, -2524.991900, 276.065000), (-1126.748049, -2524.135012, 276.316770), (-0.629456, -0.612284, 0.478429)),
    "right 1": (("72096:797", "38", "661:0"),
                (-1125.970302, -2526.733407, 273.698777), (-1126.013880, -2526.515336, 273.698777), (-0.784625, -0.156796, 0.599816)),
    "right 2": (("72096:797", "38", "661:0"),
                (-1125.741918, -2526.347821, 274.175991), (-1125.902299, -2526.199463, 274.175991), (-0.664864, -0.718747, 0.203370)),
    "right 3": (("72096:797", "30", "1103:0"),
                (-1125.392121, -2525.651826, 275.134366), (-1125.753348, -2525.605383, 275.134366), (-0.109077, -0.848386, 0.518019)),
    "right 4": (("72096:797", "38", "661:0"),
                (-1125.458239, -2525.163731, 275.847419), (-1125.588391, -2525.129889, 275.847419), (-0.247686, -0.952544, 0.176951)),
    "right 5": (("72096:797", "38", "661:0"),
                (-1125.447662, -2524.781372, 276.386898), (-1125.594298, -2524.591377, 276.386898), (-0.678412, -0.523593, 0.515372)),
    "left 1": (("72096:797", "30", "1103:0"),
               (-1127.791786, -2522.829494, 274.992219), (-1127.650098, -2522.509019, 274.992219), (-0.864480, 0.382204, -0.326487)),
    "left 2": (("72096:797", "19", "89:0"),
               (-1127.825894, -2522.836498, 275.963886), (-1127.842906, -2522.684437, 275.963886), (-0.974919, -0.109072, -0.193999)),
}

# Integer entries are original shelves (part 0). The fraction is the position
# along that shelf where this transfer was measured. Check consecutive transfers
# from the same hand position so wider shelves cannot unintentionally bridge a gap.
ASCENTS = {
    "centre": [(524, 1), ("lower lip", .5), (169, 1), (512, 0), ("upper lip", .5), (170, 1)],
    "right": [(399, .5), ("right 1", .5), ("right 2", .5), ("right 3", .5),
              ("right 4", .5), ("right 5", .5), (148, 1), (333, 0)],
    "left": [(588, 0), ("left 1", .5), ("left 2", .5), (130, .25)],
}
# fmt: on


def touches_triangle(samples, triangles):
    """Test that every supplied point lies on the same placed triangle."""
    candidates = (
        (triangles.min(axis=1) <= samples.min(axis=0) + 0.001)
        & (triangles.max(axis=1) >= samples.max(axis=0) - 0.001)
    ).all(axis=1)
    tri = triangles[candidates]
    ab, ac = tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]
    normal = np.cross(ab, ac)
    length_sq = (normal * normal).sum(axis=1)
    valid = length_sq > 1e-12
    divisor = np.where(valid, length_sq, 1)
    for sample in samples:
        offset = sample - tri[:, 0]
        distance = abs((normal * offset).sum(axis=1)) / np.sqrt(divisor)
        u = (np.cross(offset, ac) * normal).sum(axis=1) / divisor
        v = (np.cross(ab, offset) * normal).sum(axis=1) / divisor
        valid &= (
            (distance < 0.0005) & (u >= -0.0004) & (v >= -0.0004) & (u + v <= 1.0004)
        )
    return valid.any()


def check_ascents(contacts):
    for name, route in ASCENTS.items():
        hands = []
        normals = []
        for grip, fraction in route:
            a, b, normal = contacts[grip]
            hands.append(a + fraction * (b - a))
            normals.append(normal)
        normals = np.array(normals)
        delta = np.diff(hands, axis=0)
        horizontal = np.linalg.norm(delta[:, :2], axis=1)
        tangent = normals[:-1, [1, 0]] * [1, -1]
        tangent /= np.linalg.norm(tangent, axis=1)[:, None]
        sideways = abs((delta[:, :2] * tangent).sum(axis=1))
        aligned = (normals[:-1] * normals[1:]).sum(axis=1)
        if (
            np.any(delta[:, 2] <= 0)
            or delta[:, 2].max() > 1.0
            or horizontal.max() > 0.82
            or sideways.max() > 0.32
            or aligned.min() <= 0.4
        ):
            raise ValueError(f"{name} ascent exceeds the hand-transfer limits.")
        print(
            f"{name}: {len(delta)} moves, highest rise {delta[:, 2].max():.3f} m, "
            f"widest horizontal {horizontal.max():.3f} m, "
            f"widest lateral {sideways.max():.3f} m"
        )


def revise(collision, baseline, output):
    if output.resolve() in (collision.resolve(), baseline.resolve()):
        raise ValueError("Choose a separate output path to preserve both inputs.")
    normalized = baseline.read_text(encoding="ascii").encode("ascii")
    digest = hashlib.sha256(normalized).hexdigest()
    if digest != BASELINE_SHA256:
        raise ValueError("Expected the original, clearance-checked 0.2.0 coastal contacts.")
    with baseline.open(newline="") as source:
        reader = csv.DictReader(source)
        fields = reader.fieldnames
        original = list(reader)
    owners = FOREGROUND | set(INDIVIDUAL.values()) | {v[0] for v in PLACEMENTS.values()}
    faces = defaultdict(list)
    with collision.open(newline="") as source:
        for row in csv.DictReader(source):
            owner = row["instance"], row["child"], row["shape"]
            if owner in owners and row["material"] == ROCK_MATERIAL:
                faces[owner].append([point(row, p) for p in "abc"])
    if faces.keys() != owners:
        raise ValueError("Placed coastal collision is missing a required rock shape.")
    faces = {key: np.array(value) for key, value in faces.items()}
    foreground = np.concatenate([faces[key] for key in sorted(FOREGROUND)])
    written = []
    route_grips = {}
    previous = None
    shelf = -1
    removed = 0
    for row in original:
        key = int(row["shelf"]), int(row["part"])
        a, b, normal = (point(row, p) for p in "abn")
        mid = ((a + b) * 0.5)[None, :]
        if key in INDIVIDUAL:
            if not touches_triangle(mid, faces[INDIVIDUAL[key]]):
                raise ValueError(f"Expected original contact {key} on its measured rock.")
            continue
        if touches_triangle(mid, foreground):
            removed += 1
            continue
        if key[1] == 0:
            route_grips[key[0]] = (a, b, normal)
        if previous != (key[0], key[1] - 1):
            shelf += 1
            part = 0
        written.append(dict(row, shelf=shelf, part=part))
        previous = key
        part += 1
    if removed != 64:
        raise ValueError(f"Expected 64 foreground-stone segments, found {removed}.")
    for name, (owner, a, b, normal) in PLACEMENTS.items():
        vectors = np.array([a, b, normal])
        if not touches_triangle(vectors[:2], faces[owner]):
            raise ValueError(f"Both endpoints of {name} must lie on the selected rock.")
        if abs(np.linalg.norm(normal) - 1) > 0.002 or normal[2] > 0.635:
            raise ValueError(f"Invalid steep-wall normal at {name}.")
        route_grips[name] = vectors
        shelf += 1
        row = {"shelf": shelf, "part": 0}
        for prefix, vector in zip("abn", vectors):
            for axis, value in zip("xyz", vector):
                row[prefix + axis] = f"{value:.6f}"
        written.append(row)
    check_ascents(route_grips)
    with output.open("w", newline="") as destination:
        writer = csv.DictWriter(destination, fieldnames=fields)
        writer.writeheader()
        writer.writerows(written)
    print(f"Wrote {len(written)} segments in {shelf + 1} shelves.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collision", type=Path, help="Placed coastal collision CSV")
    parser.add_argument("baseline", type=Path, help="Clearance-checked 0.2.0 contacts CSV")
    parser.add_argument("output", type=Path, help="Revised contacts CSV")
    args = parser.parse_args()
    revise(args.collision, args.baseline, args.output)
