"""Filter coastal climbing contacts against the placed rock collision and optional terrain."""

import argparse
import csv
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np
from bake_coast import ROCK_MATERIAL, ground, project, terrain_tris

SAMPLES = np.array([0.1, 0.5, 0.9])[:, None]
BODY_CLEARANCE = 0.20
MAX_OCCLUSION = 0.35
CELL_SIZE = 0.75
# Nonparallel rays avoid classifying an edge hit or a hole in an open mesh as solid.
RAYS = np.array(
    [
        [0.79, 0.46, 0.39],
        [-0.52, 0.67, 0.33],
        [0.32, -0.65, -0.49],
        [-0.71, -0.61, 0.68],
        [0.28, 0.36, -0.83],
    ]
)
RAYS /= np.linalg.norm(RAYS, axis=1)[:, None]


def point(row, prefix):
    return np.array([float(row[prefix + axis]) for axis in "xyz"])


def read_rocks(path):
    shapes = defaultdict(list)
    with path.open(newline="") as source:
        for row in csv.DictReader(source):
            if row["material"] == ROCK_MATERIAL:
                key = row["instance"], row["child"], row["shape"]
                shapes[key].append([point(row, vertex) for vertex in "abc"])
    if not shapes:
        raise ValueError("No rock triangles found in collision input.")
    return [np.array(triangles) for triangles in shapes.values()]


class RockVolumes:
    def __init__(self, shapes):
        self.low = np.array([tri.min(axis=(0, 1)) for tri in shapes])
        self.high = np.array([tri.max(axis=(0, 1)) for tri in shapes])
        self.edges = [
            (tri[:, 0], tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]) for tri in shapes
        ]

    def contains(self, position):
        candidates = (
            (position > self.low + 0.0001) & (position < self.high - 0.0001)
        ).all(axis=1)
        for index in np.flatnonzero(candidates):
            first, ab, ac = self.edges[index]
            offset = position - first
            cross = np.cross(offset, ab)
            votes = 0
            for ray in RAYS:
                h = np.cross(ray, ac)
                determinant = (ab * h).sum(axis=1)
                valid = np.abs(determinant) > 1e-12
                divisor = np.where(valid, determinant, 1)
                u = (offset * h).sum(axis=1) / divisor
                v = (cross * ray).sum(axis=1) / divisor
                distance = (ac * cross).sum(axis=1) / divisor
                # A shared edge or vertex can yield multiple hits at the same depth.
                hits = np.sort(
                    distance[
                        valid & (u >= 0) & (v >= 0) & (u + v <= 1) & (distance > 1e-5)
                    ]
                )
                crossings = (
                    1 + np.count_nonzero(np.diff(hits) > 0.0001) if hits.size else 0
                )
                votes += crossings % 2
            if votes >= 4:
                return True
        return False


class FrontSurface:
    def __init__(self, triangles):
        projected = project(triangles)
        self.first = projected[:, 0]
        self.ab = projected[:, 1] - self.first
        self.ac = projected[:, 2] - self.first
        # The grid selects candidate triangles only. Depth uses the exact contact ray.
        low = np.floor(projected[:, :, :2].min(axis=1) / CELL_SIZE).astype(int)
        high = np.floor(projected[:, :, :2].max(axis=1) / CELL_SIZE).astype(int)
        cells = defaultdict(list)
        for index, ((x0, y0), (x1, y1)) in enumerate(zip(low, high)):
            for x in range(x0, x1 + 1):
                for y in range(y0, y1 + 1):
                    cells[x, y].append(index)
        self.cells = {key: np.array(indices) for key, indices in cells.items()}

    def occluded(self, position):
        u, z, depth = project(position)
        indices = self.cells.get(
            tuple(np.floor(np.array([u, z]) / CELL_SIZE).astype(int))
        )
        if indices is None:
            return False
        first, ab, ac = self.first[indices], self.ab[indices], self.ac[indices]
        determinant = ab[:, 0] * ac[:, 1] - ab[:, 1] * ac[:, 0]
        valid = np.abs(determinant) > 1e-12
        divisor = np.where(valid, determinant, 1)
        du, dz = u - first[:, 0], z - first[:, 1]
        v = (du * ac[:, 1] - dz * ac[:, 0]) / divisor
        w = (dz * ab[:, 0] - du * ab[:, 1]) / divisor
        hit_depth = first[:, 2] + v * ab[:, 2] + w * ac[:, 2]
        return np.any(
            valid
            & (v >= -1e-5)
            & (w >= -1e-5)
            & (v + w <= 1.00001)
            & (hit_depth >= 0)
            & (hit_depth < depth - MAX_OCCLUSION)
        )


def check(collision, contacts, output, terrain):
    if output.resolve() in {
        p.resolve() for p in (collision, contacts, terrain) if p is not None
    }:
        raise ValueError("Use a separate output file to preserve the authoring inputs.")
    shapes = read_rocks(collision)
    volumes = RockVolumes(shapes)
    surfaces = shapes if terrain is None else [*shapes, terrain_tris(terrain)]
    front = FrontSurface(np.concatenate(surfaces))
    with contacts.open(newline="") as source:
        reader = csv.DictReader(source)
        fields = reader.fieldnames
        rows = sorted(reader, key=lambda r: (int(r["shelf"]), int(r["part"])))
    if not rows:
        raise ValueError("No climbing contacts in input.")

    kept, removed = [], Counter()
    previous = None
    previous_end = None
    seen = set()
    shelf = -1
    for row in rows:
        key = int(row["shelf"]), int(row["part"])
        if key in seen:
            raise ValueError(f"Duplicate shelf/part {key}.")
        seen.add(key)
        start, end, normal = (point(row, p) for p in "abn")
        if (
            not np.isfinite([start, end, normal]).all()
            or abs(np.linalg.norm(normal) - 1) > 0.002
        ):
            raise ValueError(f"Invalid coordinates or surface normal at {key}.")
        samples = start + (end - start) * SAMPLES
        outside = samples[1] + normal * BODY_CLEARANCE
        if terrain is not None and any(p[2] < ground(p) for p in samples):
            removed["below terrain"] += 1
        elif volumes.contains(outside):
            removed["blocked body clearance"] += 1
        elif all(front.occluded(p) for p in samples):
            removed["hidden from approach"] += 1
        else:
            contiguous = (
                previous == (key[0], key[1] - 1)
                and np.linalg.norm(previous_end - start) <= 0.00001
            )
            if not contiguous:
                shelf += 1
                part = 0
            row["shelf"], row["part"] = shelf, part
            part += 1
            kept.append(row)
            previous, previous_end = key, end
    if not kept:
        raise ValueError("All climbing contacts failed clearance.")
    with output.open("w", newline="") as destination:
        writer = csv.DictWriter(destination, fields)
        writer.writeheader()
        writer.writerows(kept)
    print(f"{len(rows)} segments checked. Kept {len(kept)} in {shelf + 1} shelves.")
    for reason, count in sorted(removed.items()):
        print(f"Removed {count} for {reason}.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collision", type=Path, help="Placed collision triangle CSV")
    parser.add_argument("contacts", type=Path, help="Baked contact CSV")
    parser.add_argument(
        "output", type=Path, help="New contact CSV retaining the original columns"
    )
    parser.add_argument(
        "--terrain", type=Path, help="Coastal 512x512 uint16 terrain height tile"
    )
    args = parser.parse_args()
    check(args.collision, args.contacts, args.output, args.terrain)
