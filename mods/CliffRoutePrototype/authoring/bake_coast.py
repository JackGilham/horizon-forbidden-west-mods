"""Bake native climbing contacts on the visible side of the coastal rock formation."""

import collections
import csv
import itertools
import math
import sys

import numpy as np

STEP = 0.12
U0, U1, Z0, Z1 = -25, 27, 262, 297
ORIGIN = np.array([-1151.38, -2535.98])
angle = math.radians(41.3)
FORWARD = np.array([math.sin(angle), math.cos(angle)])
RIGHT = np.array([FORWARD[1], -FORWARD[0]])
U = np.arange(U0, U1, STEP)
Z = np.arange(Z0, Z1, STEP)
depth = np.full((len(Z), len(U)), np.inf)
surface = np.full(depth.shape, -1, dtype=int)
ROCK = {"253:0", "661:0", "197:0", "1103:0", "89:0", "11473:0"}
ROCK_MATERIAL = "2"


def normalize(v):
    return v / max(1e-12, np.linalg.norm(v))


def project(points):
    delta = points[..., :2] - ORIGIN
    return np.stack((delta @ RIGHT, points[..., 2], delta @ FORWARD), axis=-1)


def world(u, z, d):
    return np.r_[ORIGIN + RIGHT * u + FORWARD * d, z]


def raster(tris):
    """Record the first solid surface hit along each northeast approach ray."""
    depth.fill(np.inf)
    surface.fill(-1)
    pts = project(tris)
    for i, p in enumerate(pts):
        if p[:, 2].max() < 3 or p[:, 2].min() > 54:
            continue
        lo = np.ceil((p[:, :2].min(0) - [U0, Z0]) / STEP).astype(int)
        hi = np.floor((p[:, :2].max(0) - [U0, Z0]) / STEP).astype(int)
        x0, y0 = np.maximum(lo, 0)
        x1, y1 = np.minimum(hi, [len(U) - 1, len(Z) - 1])
        if x0 > x1 or y0 > y1:
            continue
        a, b = p[1] - p[0], p[2] - p[0]
        denom = a[0] * b[1] - a[1] * b[0]
        if abs(denom) < 1e-7:
            continue
        xx = U[None, x0 : x1 + 1] - p[0, 0]
        yy = Z[y0 : y1 + 1, None] - p[0, 1]
        v = (xx * b[1] - yy * b[0]) / denom
        w = (yy * a[0] - xx * a[1]) / denom
        dd = p[0, 2] + v * a[2] + w * b[2]
        window = depth[y0 : y1 + 1, x0 : x1 + 1]
        update = (
            (v >= -1e-5) & (w >= -1e-5) & (v + w <= 1.00001) & (dd >= 3) & (dd < window)
        )
        window[update] = dd[update]
        surface[y0 : y1 + 1, x0 : x1 + 1][update] = i


def ground(p):
    px = (p[0] + 1280) * 2
    py = 511 - (p[1] + 2560) * 2
    i, j = math.floor(px), math.floor(py)
    if i < 0 or j < 0 or i + 1 >= 512 or j + 1 >= 512:
        return math.inf
    u, v = px - i, py - j
    return (
        (1 - u) * (1 - v) * tile[j, i]
        + u * (1 - v) * tile[j, i + 1]
        + (1 - u) * v * tile[j + 1, i]
        + u * v * tile[j + 1, i + 1]
    )


def terrain_tris(path):
    global tile
    tile = np.fromfile(path, dtype="<u2").reshape(512, 512) * (2048 / 65535)
    x, y = np.meshgrid(np.arange(-1174, -1090, 0.5), np.arange(-2556, -2478, 0.5))
    z = tile[(511 - (y + 2560) * 2).astype(int), ((x + 1280) * 2).astype(int)]
    p = np.stack([x, y, z], axis=-1)
    a, b, c, d = p[:-1, :-1], p[:-1, 1:], p[1:, 1:], p[1:, :-1]
    return np.concatenate(
        [
            np.stack([a, b, c], axis=2).reshape(-1, 3, 3),
            np.stack([a, c, d], axis=2).reshape(-1, 3, 3),
        ]
    )


def read_rocks(path):
    tris = []
    occluders = []
    with open(path, newline="") as f:
        for row in csv.DictReader(f):
            if row["material"] != ROCK_MATERIAL:
                continue
            target = tris if row["shape"] in ROCK else occluders
            target.append([float(row[p + c]) for p in "abc" for c in "xyz"])
    return tuple(
        np.unique(np.array(t).reshape(-1, 3, 3), axis=0) for t in (tris, occluders)
    )


def visible(p, allowance=0.32):
    u, z, d = project(p)
    i, j = round((u - U0) / STEP), round((z - Z0) / STEP)
    if not (1 <= i < len(U) - 1 and 1 <= j < len(Z) - 1 and 4 <= d <= 49):
        return False
    # The three adjacent rays handle narrow shelf silhouettes at the sampling resolution.
    return np.any(np.abs(depth[j - 1 : j + 2, i - 1 : i + 2] - d) <= allowance)


def collision_edges(rocks, normals):
    """Find shared convex edges where a steeper wall turns into an upward-facing shelf."""
    faces = collections.defaultdict(list)
    for i, tri in enumerate(rocks):
        for j in range(3):
            a, b = tuple(tri[j]), tuple(tri[(j + 1) % 3])
            key = (a, b) if a < b else (b, a)
            faces[key].append((i, tri[(j + 2) % 3]))
    candidates = []
    for (a, b), neighbours in faces.items():
        if len(neighbours) != 2:
            continue
        (i, op1), (j, op2) = neighbours
        if normals[i, 2] > normals[j, 2]:
            i, j, op1, op2 = j, i, op2, op1
        wall, top = normals[i], normals[j]
        bend = top[2] - wall[2]
        if bend < 0.09 or top[2] < 0.18 or wall[2] < -0.52 or wall[2] > 0.80:
            continue
        if wall[:2] @ FORWARD > -0.15 or wall @ (op2 - np.array(a)) > 0.012:
            continue
        a, b = np.array(a), np.array(b)
        v = b - a
        length = np.linalg.norm(v)
        if length < 0.13 or abs(v[2]) > 0.58 * length:
            continue
        n = normalize(0.74 * wall + 0.26 * top)
        if n[:2] @ FORWARD > -0.18:
            continue
        # Evaluate long physical edges in pieces so partially buried contours can still contribute.
        parts = max(1, math.ceil(length / 2.7))
        for part in range(parts):
            p = a + v * part / parts
            q = a + v * (part + 1) / parts
            if not all(visible(p + (q - p) * k) for k in (0.1, 0.35, 0.5, 0.65, 0.9)):
                continue
            # Orient a native strip so up cross tangent faces out of the rock.
            if np.dot(np.cross([0, 0, 1], q - p), n) < 0:
                p, q = q, p
            candidates.append(
                (
                    1.5 * bend + 0.18 * min(2.2, length) + 0.16 * (-wall[:2] @ FORWARD),
                    p,
                    q,
                    n,
                )
            )
    return candidates


def bounds(p):
    u, z, d = project(p)
    return (
        U0 + 1 < u < U1 - 1 and 263.3 < z < 293 and 5 < d < 49 and z >= ground(p) + 0.09
    )


# A segment remains on its original collision edge. The spatial hash governs spacing only.
class Contacts:
    def __init__(self):
        self.samples = collections.defaultdict(list)
        self.strokes = []

    def distances(self, p):
        cell = np.floor(p / 2).astype(int)
        for x in range(cell[0] - 1, cell[0] + 2):
            for y in range(cell[1] - 1, cell[1] + 2):
                for z in range(cell[2] - 1, cell[2] + 2):
                    for s in self.samples.get((x, y, z), ()):
                        yield np.linalg.norm(p - s)

    def place(self, pts, normals, spacing):
        samples = [
            a + (b - a) * t
            for a, b in itertools.pairwise(pts)
            for t in np.linspace(
                0, 1, max(3, math.ceil(np.linalg.norm(b - a) / 0.30) + 1)
            )
        ]
        if not all(bounds(p) for p in samples):
            return False
        if any(any(d < spacing for d in self.distances(p)) for p in samples):
            return False
        for p in samples:
            self.samples[tuple(np.floor(p / 2).astype(int))].append(p)
        self.strokes.append((pts, normals))
        return True


def bake(rocks, occluders, terrain):
    tris = np.concatenate([rocks, occluders, terrain])
    normals = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
    normals /= np.maximum(1e-12, np.linalg.norm(normals, axis=1))[:, None]
    raster(tris)
    seams = collision_edges(rocks, normals)
    out = Contacts()
    # Follow the actual adjacent collision edges around corners, up to a practical shelf length.
    ends = collections.defaultdict(list)
    for i, (_, a, b, n) in enumerate(seams):
        ends[tuple(a)].append((i, True))
        ends[tuple(b)].append((i, False))
    used = set()
    for i in sorted(range(len(seams)), key=lambda j: -seams[j][0]):
        if i in used:
            continue
        _, a, b, n = seams[i]
        pts = [a, b]
        ns = [n]
        chain = [i]
        for side in (0, 1):
            for _ in range(2):
                at = pts[-1] if side else pts[0]
                direction = normalize(pts[-1] - pts[-2] if side else pts[1] - pts[0])
                options = []
                for j, starts in ends[tuple(at)]:
                    if j in used or j in chain or starts != bool(side):
                        continue
                    score, c, d, m = seams[j]
                    length = sum(
                        np.linalg.norm(y - x) for x, y in itertools.pairwise(pts)
                    ) + np.linalg.norm(d - c)
                    alignment = direction @ normalize(d - c)
                    if (
                        alignment > 0.65
                        and ns[-1 if side else 0] @ m > 0.65
                        and length <= 3.8
                    ):
                        options.append(
                            (alignment + 0.12 * score, j, d if side else c, m)
                        )
                if not options:
                    break
                _, j, p, m = max(options, key=lambda x: x[0])
                chain.append(j)
                if side:
                    pts.append(p)
                    ns.append(m)
                else:
                    pts.insert(0, p)
                    ns.insert(0, m)
        length = sum(np.linalg.norm(y - x) for x, y in itertools.pairwise(pts))
        # A solitary sub-half-metre lip serves as a native point candidate.
        if length < 0.50:
            mid = (pts[0] + pts[-1]) / 2
            tangent = normalize(pts[-1] - pts[0])
            half = min(0.15, length * 0.45)
            pts = [mid - half * tangent, mid + half * tangent]
            ns = [ns[0]]
        if out.place(pts, ns, 0.62):
            used.update(chain)
    # On continuous bare patches, pick the most protruding ray contacts first.
    # Each short grip stays in a verified triangle and uses its own surface normal.
    valid = (surface >= 0) & (surface < len(rocks))
    jj, ii = np.where(valid)
    candidates = []
    for j, i in zip(jj, ii):
        if j < 3 or j >= len(Z) - 3 or i < 3 or i >= len(U) - 3 or (i + j) % 3:
            continue
        tri = surface[j, i]
        n = normals[tri]
        d = depth[j, i]
        if n[2] < -0.28 or n[2] > 0.83 or n[:2] @ FORWARD > -0.25:
            continue
        around = depth[j - 2 : j + 3 : 2, i - 2 : i + 3 : 2]
        diff = np.clip(around[np.isfinite(around)] - d, -0.45, 0.45)
        relief = diff.mean()
        jitter = ((i * 16807 + j * 48271 + i * j * 79) % 997) / 997
        candidates.append((relief + 0.23 * jitter, j, i))
    for score, j, i in sorted(candidates, reverse=True):
        ti = surface[j, i]
        pt = world(U[i], Z[j], depth[j, i])
        n = normals[ti]
        if not bounds(pt) or any(d < 1.03 for d in out.distances(pt)):
            continue
        tri = tris[ti]
        t = normalize(np.cross(n, [0, 0, 1]))
        # Clip both endpoints to the actual collision triangle using barycentric coordinates.
        tangent = t * 0.14
        mat = np.column_stack([tri[1] - tri[0], tri[2] - tri[0]])
        uv = np.linalg.lstsq(mat, pt - tri[0], rcond=None)[0]
        dv = np.linalg.lstsq(mat, tangent, rcond=None)[0]
        bary = np.r_[1 - uv.sum(), uv]
        delta = np.r_[-dv.sum(), dv]
        h = min(
            [1] + [max(0, w) / abs(v) for w, v in zip(bary, delta) if abs(v) > 1e-8]
        )
        if h < 0.33:
            continue
        out.place([pt - tangent * h, pt + tangent * h], [n], 0.89)
    return out


def main():
    rocks, occluders = read_rocks(sys.argv[1])
    terrain = terrain_tris(sys.argv[2])
    out = bake(rocks, occluders, terrain)
    with open(sys.argv[3], "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(
            ["shelf", "part", "ax", "ay", "az", "bx", "by", "bz", "nx", "ny", "nz"]
        )
        for i, (pts, ns) in enumerate(out.strokes):
            for j, n in enumerate(ns):
                w.writerow([i, j, *np.round(np.r_[pts[j], pts[j + 1], n], 6)])
    print(
        "Rock triangles",
        len(rocks),
        "shelves and single grips",
        len(out.strokes),
        "primitives",
        sum(len(ns) for pts, ns in out.strokes),
    )


if __name__ == "__main__":
    main()
