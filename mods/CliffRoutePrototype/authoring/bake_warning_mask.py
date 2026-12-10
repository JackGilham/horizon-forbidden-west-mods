"""Bake the coastal warning mask from placed collision, terrain and the two grip sets.

Usage: python bake_warning_mask.py collision.csv height-tile.bin contacts-clear.csv
       contacts-revised.csv output.bin
Check a reconstruction with: python warning_mask.py verify output.bin
"""

import argparse
import csv
from collections import defaultdict
from functools import lru_cache
from pathlib import Path

import numpy as np

import bake_coast
from check_clearance import point
from warning_mask import SHAPE, pack

VOLUME_ORIGIN = np.array([-25.5, 262, 3.5])
CELL = 0.25
SIZE = np.array(SHAPE)
FRONT_ORIGIN = np.array([-24.5, 263])
FRONT_STEP = 0.0625
# Project world coordinates into the 2000x996 marked playtest image. The fit used
# four independently checked lines and four point grips, with a maximum 2.54 px error.
CAMERA = np.array([
    [1438.0520506891826, -14.76176056608642, 299.86828849623623, 1517777.4749717158],
    [535.3133967579772, 591.5310184796217, -877.3068003497598, 2343757.7725008302],
    [0.6401163262188587, 0.7073401575355450, 0.29986828849623626, 2442.554203844153],
])
CAMERA /= np.linalg.norm(CAMERA[2, :3])
EYE = np.linalg.solve(CAMERA[:, :3], -CAMERA[:, 3])


def read_scene(collision, terrain):
    """Keep individual placed shape owners for coincident cliff and foreground geometry."""
    triangles, owner_ids, owners = [], [], {}
    with collision.open(newline="") as source:
        for row in csv.DictReader(source):
            if row["material"] != bake_coast.ROCK_MATERIAL:
                continue
            key = row["instance"], row["child"], row["shape"]
            owner_ids.append(owners.setdefault(key, len(owners)))
            triangles.append([point(row, p) for p in "abc"])
    if not triangles:
        raise ValueError("Missing placed coastal rock triangles.")
    ground = bake_coast.terrain_tris(terrain)
    return (
        np.concatenate([triangles, ground]),
        np.concatenate([owner_ids, np.full(len(ground), -1)]),
    )


def read_grips(path):
    with path.open(newline="") as source:
        return np.array([[point(row, p) for p in "abn"] for row in csv.DictReader(source)])


def project_camera(points):
    projected = points @ CAMERA[:, :3].T + CAMERA[:, 3]
    return np.concatenate([
        projected[..., :2] / np.maximum(projected[..., 2:3], 0.01),
        projected[..., 2:3],
    ], axis=-1)


def camera_depth(triangles):
    """Record perspective-correct visible depth for every third original image pixel."""
    width, height = 667, 332
    depth = np.full((height, width), 1e6)
    projected = project_camera(triangles) / np.array([3, 3, 1])
    low = np.maximum(np.ceil(projected[:, :, :2].min(1)).astype(int), 0)
    high = np.minimum(np.floor(projected[:, :, :2].max(1)).astype(int), [width-1, height-1])
    for i in np.flatnonzero((low <= high).all(1) & (projected[:, :, 2].min(1) > 0.1)):
        a, b, c = projected[i]
        ab, ac = b[:2] - a[:2], c[:2] - a[:2]
        det = ab[0] * ac[1] - ab[1] * ac[0]
        if abs(det) < 1e-8:
            continue
        x0, y0 = low[i]
        x1, y1 = high[i]
        x = np.arange(x0, x1 + 1)[None, :] - a[0]
        y = np.arange(y0, y1 + 1)[:, None] - a[1]
        u, v = (x * ac[1] - y * ac[0]) / det, (ab[0] * y - ab[1] * x) / det
        w = 1 - u - v
        distances = 1 / np.maximum(1e-8, w / a[2] + u / b[2] + v / c[2])
        tile = depth[y0 : y1+1, x0 : x1+1]
        hit = (w >= -2e-6) & (u >= -2e-6) & (v >= -2e-6) & (distances < tile)
        tile[hit] = distances[hit]
    return depth


def approach_depth(triangles):
    # Reuse the original coastal orthographic raster and restore its bake settings.
    u = FRONT_ORIGIN[0] + (np.arange(808) + 0.5) * FRONT_STEP
    z = FRONT_ORIGIN[1] + (np.arange(488) + 0.5) * FRONT_STEP
    settings = {
        "U": u, "Z": z, "U0": u[0], "Z0": z[0], "STEP": FRONT_STEP,
        "depth": np.full((len(z), len(u)), np.inf),
        "surface": np.full((len(z), len(u)), -1, dtype=int),
    }
    saved = {key: getattr(bake_coast, key) for key in settings}
    try:
        for key, value in settings.items():
            setattr(bake_coast, key, value)
        bake_coast.raster(triangles)
        return settings["depth"]
    finally:
        for key, value in saved.items():
            setattr(bake_coast, key, value)


def exposed(points, normal, front, camera):
    pos = bake_coast.project(points)
    screen = project_camera(points)
    y, x = front.shape
    i, j = np.clip(((pos[:, :2]-FRONT_ORIGIN) / FRONT_STEP).astype(int), 0, [x-1, y-1]).T
    py, px = camera.shape
    u, v = np.clip(np.rint(screen[:, :2] / 3).astype(int), 0, [px-1, py-1]).T
    visible = (
        (screen[:, 0] >= 0) & (screen[:, 0] < 2000)
        & (screen[:, 1] >= 0) & (screen[:, 1] < 996) & (screen[:, 2] > 0.5)
        & (screen[:, 2] <= camera[v, u] + 0.27) & ((EYE - points) @ normal > 0)
    )
    return (pos[:, 2] <= front[j, i] + 0.36) | visible


def grip_faces(triangles, normals, owners, grips):
    """Recover the source rock of each contact by exact midpoint/triangle intersection."""
    low, high = triangles.min(1), triangles.max(1)
    ab, ac = triangles[:, 1] - triangles[:, 0], triangles[:, 2] - triangles[:, 0]
    cross = np.cross(ab, ac)
    squared = (cross * cross).sum(1)
    suitable = (
        (normals[:, 2] <= 0.90) & (normals[:, 2] > -0.55)
        & (normals[:, :2] @ bake_coast.FORWARD < -0.145)
    )
    groups = {o: np.flatnonzero((owners == o) & suitable) for o in np.unique(owners) if o >= 0}
    facets = defaultdict(list)
    for index, (a, b, normal) in enumerate(grips):
        mid = (a + b) * 0.5
        ix = np.flatnonzero(
            ((low <= mid + 0.001) & (high >= mid - 0.001)).all(1) & (squared > 1e-12)
        )
        offset = mid - triangles[ix, 0]
        plane = abs((offset * cross[ix]).sum(1)) / np.sqrt(squared[ix])
        u = (np.cross(offset, ac[ix]) * cross[ix]).sum(1) / squared[ix]
        v = (np.cross(ab[ix], offset) * cross[ix]).sum(1) / squared[ix]
        hit = (plane < 0.0005) & (u >= -0.0004) & (v >= -0.0004) & (u + v <= 1.0004)
        source = np.unique(owners[ix[hit]])
        source = source[source >= 0]
        if not len(source):
            raise ValueError(f"Grip {index} did not resolve to a placed stone.")
        for owner in source:
            candidates = groups[owner]
            near = ((high[candidates] >= np.minimum(a, b) - 1.27)
                    & (low[candidates] <= np.maximum(a, b) + 1.27)).all(1)
            for face in candidates[near & (normals[candidates] @ normal >= 0.35)]:
                facets[face].append(index)
    return facets


@lru_cache(maxsize=512)
def barycentric_lattice(n):
    i, j = np.tril_indices(n + 1)
    return np.stack([(i-j) / n, j / n], axis=1)


def sample_face(tri):
    edges = tri[1:] - tri[0]
    longest = max(np.linalg.norm(e) for e in (edges[0], edges[1], edges[1] - edges[0]))
    return tri[0] + barycentric_lattice(max(1, int(np.ceil(longest / 0.08)))) @ edges


def distance_to_grips(points, grips):
    dist = np.full(len(points), np.inf)
    for a, b, _ in grips:
        axis = b-a
        t = np.clip((points-a) @ axis / (axis @ axis), 0, 1)
        dist = np.minimum(dist, np.linalg.norm((points-a) - t[:, None] * axis, axis=1))
    return dist


def indices(points):
    grid = np.floor((bake_coast.project(points) - VOLUME_ORIGIN) / CELL).astype(int)
    inside = ((grid >= 0) & (grid < SIZE)).all(1)
    return tuple(grid[inside].T)


def clear_triangle(grid, projected, low, high):
    """Clear every occupied voxel intersecting this forbidden triangle, with 1.5 cm margin."""
    tile = grid[tuple(slice(a, b+1) for a, b in zip(low, high))]
    cells = np.argwhere(tile)
    if not len(cells):
        return
    centres = VOLUME_ORIGIN + (cells + low + 0.5) * CELL
    a, b = projected[1:] - projected[0]
    edges = np.array([a, b, b-a])
    # Separating axes for a triangle and axis-aligned voxel box.
    axes = np.vstack([
        np.eye(3), np.cross(a, b), np.cross(edges[:, None, :], np.eye(3)).reshape(9, 3),
    ])
    limits = projected @ axes.T
    radius = (CELL * 0.5 + 0.015) * abs(axes).sum(1)
    c = centres @ axes.T
    overlaps = ((c >= limits.min(0) - radius) & (c <= limits.max(0) + radius)).all(1)
    tile[tuple(cells[overlaps].T)] = False


def bake(collision, terrain, baseline, revised):
    triangles, owners = read_scene(collision, terrain)
    old, grips = read_grips(baseline), read_grips(revised)
    kept = {tuple(h.ravel()) for h in grips}
    removed = [h for h in old if tuple(h.ravel()) not in kept]
    normals = np.cross(triangles[:, 1] - triangles[:, 0], triangles[:, 2] - triangles[:, 0])
    normals /= np.maximum(1e-18, np.linalg.norm(normals, axis=1))[:, None]
    facets = grip_faces(triangles, normals, owners, grips)
    front, camera = approach_depth(triangles), camera_depth(triangles)
    grid = np.zeros(SHAPE, dtype=bool)
    for face, choices in facets.items():
        points, normal = sample_face(triangles[face]), normals[face]
        dist = distance_to_grips(points, grips[choices])
        supported = (dist <= 1.17) & (exposed(points, normal, front, camera) | (dist < 0.13))
        for offset in (-0.055, 0, 0.085, 0.155):
            grid[indices(points[supported] + offset * normal)] = True

    projected = bake_coast.project(triangles)
    lows = np.maximum(np.floor((projected.min(1)-VOLUME_ORIGIN-CELL) / CELL).astype(int), 0)
    highs = np.minimum(np.floor((projected.max(1)-VOLUME_ORIGIN+CELL) / CELL).astype(int), SIZE-1)
    for face in np.flatnonzero((lows <= highs).all(1)):
        low, high = lows[face], highs[face]
        tile = grid[tuple(slice(a, b+1) for a, b in zip(low, high))]
        if not tile.any():
            continue
        if face not in facets:
            clear_triangle(grid, projected[face], low, high)
        else:
            points, normal = sample_face(triangles[face]), normals[face]
            dist = distance_to_grips(points, grips[facets[face]])
            allowed = (dist <= 1.25) & (exposed(points, normal, front, camera) | (dist < 0.24))
            grid[indices(points[~allowed])] = False
    # Protect every removed grip and its immediate neighborhood, including the two
    # marked toe contacts that share a physical rock with retained upper-wall grips.
    offsets = np.array(np.meshgrid(*([np.arange(-0.35, 0.36, 0.10)]*3))).reshape(3,-1).T
    offsets = offsets[(offsets * offsets).sum(1) <= 0.35**2]
    for a, b, _ in removed:
        n = 1 + max(4, int(np.ceil(np.linalg.norm(b-a) / 0.09)))
        samples = np.linspace(a, b, n)
        grid[indices((samples[:, None] + offsets).reshape(-1, 3))] = False
    return pack(np.packbits(grid, bitorder="little").tobytes())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("collision", "terrain", "baseline", "revised", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    inputs = (args.collision, args.terrain, args.baseline, args.revised)
    if args.output.resolve() in {p.resolve() for p in inputs}:
        parser.error("Choose a separate mask output path.")
    data = bake(*inputs)
    args.output.write_bytes(data)
    print(f"Wrote {len(data):,} bytes.")
