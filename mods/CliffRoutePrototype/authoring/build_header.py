"""Turn the coast's world-space shelf segments into the native spatial index and link tables."""

import csv
import itertools
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np

HOST = np.array([-1072.0, -2528.0, -0.0003013610839843751])
STOCK_EDGES = 28
STOCK_X_MIN = 10.79834
LEAF = 65535


def number(x):
    return f"{x:.7f}f"


def point(p):
    return "{" + ", ".join(number(v) for v in p) + "}"


def emit(input_path, output_path):
    with open(input_path, newline="") as f:
        rows = list(csv.DictReader(f))
    ends = (
        np.array([[[float(r[p + c]) for c in "xyz"] for p in "ab"] for r in rows])
        - HOST
    )
    normals = np.array([[float(r["n" + c]) for c in "xyz"] for r in rows])
    # Keep native stock child indices 1 and 2. Move only their original root to slot 3.
    split = (ends[:, :, 0].max() + STOCK_X_MIN) / 2
    if not ends[:, :, 0].max() < split < STOCK_X_MIN:
        raise ValueError("Coastal and stock geometry must be disjoint in X.")
    nodes = [
        (0, 0, 0, split, 4, 3),
        (0, 15, 0, 0, LEAF, LEAF),
        (15, 13, 0, 0, LEAF, LEAF),
        (0, 0, 2, 287.43927, 1, 2),
    ]
    order = []

    def subtree(ids):
        slot = len(nodes)
        nodes.append(None)
        pts = ends[ids]
        centers = pts.mean(axis=1)
        axis = int(np.argmax(np.ptp(centers, axis=0)))
        value = float(np.median(centers[:, axis]))
        left = pts[:, :, axis].max(axis=1) < value - 0.001
        right = pts[:, :, axis].min(axis=1) > value + 0.001
        start = STOCK_EDGES + len(order)
        if len(ids) <= 12 or not left.any() or not right.any():
            order.extend(ids.tolist())
            nodes[slot] = (start, len(ids), 0, 0, LEAF, LEAF)
        else:
            direct = ids[~(left | right)]
            order.extend(direct.tolist())
            a = subtree(ids[left])
            b = subtree(ids[right])
            nodes[slot] = (start, len(direct), axis, value, a, b)
        return slot

    subtree(np.arange(len(rows)))
    if (
        len(order) != len(rows)
        or len(set(order)) != len(rows)
        or any(n[1] > 255 for n in nodes)
    ):
        raise ValueError("Invalid primitive ranges.")
    shelves = defaultdict(list)
    for i, r in enumerate(rows):
        shelves[int(r["shelf"])].append((int(r["part"]), i))
    # Native links identify which primitive continues from the first or second endpoint.
    lookup = {old: new + 1 for new, old in enumerate(order)}
    links = [[0, 0] for _ in rows]
    for shelf in shelves.values():
        seq = [i for _, i in sorted(shelf)]
        for prev, nxt in itertools.pairwise(seq):
            if np.linalg.norm(ends[prev, 1] - ends[nxt, 0]) > 0.00001:
                raise ValueError("Shelf endpoints disagree.")
            links[prev][1] = lookup[nxt]
            links[nxt][0] = lookup[prev]
    with open(output_path, "w", encoding="ascii", newline="\n") as f:
        f.write(
            "/* Baked coastal cliff on Steam 1.5.80.0. Regenerate with authoring/build_header.py. */\n"
        )
        f.write("static const Point coast_holds[][2] = {\n")
        for i in order:
            f.write("    {" + point(ends[i, 0]) + ", " + point(ends[i, 1]) + "},\n")
        f.write("};\nstatic const Point coast_normals[] = {\n")
        for i in order:
            f.write("    " + point(normals[i]) + ",\n")
        f.write("};\nstatic const GripLinks coast_links[] = {\n")
        for i in order:
            start, end = links[i]
            f.write(f"    {{{start}, {end}}},\n")
        f.write("};\nstatic const TreeNode coast_tree[] = {\n")
        f.writelines(
            f"    {{{first}, {count}, {axis}, {number(cut)}, {left}, {right}}},\n"
            for first, count, axis, cut, left, right in nodes
        )
        f.write("};\n")
    print(
        len(rows),
        "primitives,",
        len(nodes),
        "spatial nodes; maximum direct range",
        max(n[1] for n in nodes),
    )


if __name__ == "__main__":
    emit(Path(sys.argv[1]), Path(sys.argv[2]))
