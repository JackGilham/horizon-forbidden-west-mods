"""Pack, expand, and verify the coastal Focus warning mask using only Python's standard library.

Run `python warning_mask.py verify` to validate the checked-in shader input.
"""

import argparse
import hashlib
import struct
from collections import defaultdict
from pathlib import Path

SHAPE = (212, 130, 184)  # Approach-right, elevation, approach-depth in 25 cm cells.
BRICK = 4
WIDTH, HEIGHT, DEPTH = ((n + BRICK - 1) // BRICK for n in SHAPE)
N_COLUMNS = WIDTH * HEIGHT
N_WORDS = (N_COLUMNS + 31) // 32
DENSE_SIZE = SHAPE[0] * SHAPE[1] * SHAPE[2] // 8
EXPECTED_DENSE = "5d2b4aeb168989a6db79324f4ffe4ae59c72fc49b148366446ea006f6d402145"
EXPECTED_PACK = "cd7910e97328ea00d8775b6b4f3e1f7b7436e8c8b016d4f50560f26619fc8ed3"
SHIPPED = Path(__file__).with_name("coastal_warning_mask.bin")


def pack(dense):
    """Pack each occupied 4x4x4 brick with its column and depth ranks."""
    if len(dense) != DENSE_SIZE:
        raise ValueError(f"Expected {DENSE_SIZE} bytes of dense world voxels.")
    groups = defaultdict(dict)
    stride = SHAPE[2] // 8
    for row in range(SHAPE[0] * SHAPE[1]):
        occupancy = int.from_bytes(dense[row * stride : (row + 1) * stride], "little")
        u, z = divmod(row, SHAPE[1])
        column = (u // BRICK) * HEIGHT + z // BRICK
        while occupancy:
            bit = occupancy & -occupancy
            d = bit.bit_length() - 1
            local = (u % BRICK) * 16 + (z % BRICK) * 4 + d % BRICK
            bricks = groups[column]
            bricks[d // BRICK] = bricks.get(d // BRICK, 0) | (1 << local)
            occupancy ^= bit
    presence, ranks, columns, bricks = [], [], [], []
    for start in range(0, N_COLUMNS, 32):
        word = 0
        ranks.append(len(columns))
        for col in range(start, min(start + 32, N_COLUMNS)):
            if col not in groups:
                continue
            word |= 1 << (col - start)
            depths = sorted(groups[col])
            if len(bricks) > 0xFFFF:
                raise ValueError("Occupied bricks exceed the column prefix capacity.")
            columns.append(sum(1 << d for d in depths) | (len(bricks) << 48))
            bricks.extend(groups[col][d] for d in depths)
        presence.append(word)
    if not bricks:
        raise ValueError("The warning mask is empty.")
    return b"".join((
        struct.pack(f"<{len(presence)}I", *presence),
        struct.pack(f"<{len(ranks)}H", *ranks),
        bytes(-2 * len(ranks) % 4),
        struct.pack(f"<{len(columns)}Q", *columns),
        struct.pack(f"<{len(bricks)}Q", *bricks),
    ))


def load_pack(data):
    """Return flat tuples of column presence words, ranks, column uint2s and brick uint2s."""
    offset = (N_WORDS * 6 + 3) & ~3
    if len(data) < offset:
        raise ValueError("Truncated warning mask header.")
    presence = struct.unpack_from(f"<{N_WORDS}I", data)
    ranks = struct.unpack_from(f"<{N_WORDS}H", data, N_WORDS * 4)
    if presence[-1] >> (N_COLUMNS % 32) or any(data[N_WORDS * 6 : offset]):
        raise ValueError("Unexpected warning mask padding.")
    count = 0
    for word, rank in zip(presence, ranks):
        if rank != count:
            raise ValueError("Invalid warning mask column rank.")
        count += word.bit_count()
    if count == 0 or len(data) < offset + count * 8:
        raise ValueError("Missing warning mask column data.")
    columns = struct.unpack_from(f"<{2 * count}I", data, offset)
    offset += count * 8
    count = 0
    for lo, hi in zip(columns[::2], columns[1::2]):
        depths = lo | ((hi & 0xFFFF) << 32)
        if not depths or depths >> DEPTH or hi >> 16 != count:
            raise ValueError("Invalid warning mask depth bits or brick rank.")
        count += depths.bit_count()
    if len(data) != offset + count * 8:
        raise ValueError("Unexpected warning mask brick data length.")
    bricks = struct.unpack_from(f"<{2 * count}I", data, offset)
    return presence, ranks, columns, bricks


def expand(data):
    """Reconstruct the complete voxel grid with the same rank lookup as the shader."""
    presence, ranks, columns, bricks = load_pack(data)
    dense = bytearray(DENSE_SIZE)
    for col in range(N_COLUMNS):
        bit = 1 << (col % 32)
        word = presence[col // 32]
        if not word & bit:
            continue
        index = 2 * (ranks[col // 32] + (word & (bit - 1)).bit_count())
        low, high = columns[index : index + 2]
        depths = low | ((high & 0xFFFF) << 32)
        for d in range(DEPTH):
            if not depths & (1 << d):
                continue
            index = 2 * ((high >> 16) + (depths & ((1 << d) - 1)).bit_count())
            brick = bricks[index] | (bricks[index + 1] << 32)
            while brick:
                bit = brick & -brick
                local = bit.bit_length() - 1
                u = col // HEIGHT * BRICK + local // 16
                z = col % HEIGHT * BRICK + (local // 4) % BRICK
                depth = d * BRICK + local % BRICK
                if u >= SHAPE[0] or z >= SHAPE[1] or depth >= SHAPE[2]:
                    raise ValueError("An occupied voxel is outside the coastal grid.")
                i = (u * SHAPE[1] + z) * SHAPE[2] + depth
                dense[i // 8] |= 1 << (i % 8)
                brick ^= bit
    return bytes(dense)


def verify(data):
    if hashlib.sha256(data).hexdigest() != EXPECTED_PACK:
        raise ValueError("Packed mask differs from the audited coastal mask.")
    dense = expand(data)
    if hashlib.sha256(dense).hexdigest() != EXPECTED_DENSE or pack(dense) != data:
        raise ValueError("Expanded voxels or the packed round trip differ.")
    print(f"Verified {len(dense) * 8:,} voxels and {len(data):,} packed bytes.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="operation", required=True)
    verify_parser = commands.add_parser("verify", help="Verify the audited mask and voxel hash")
    verify_parser.add_argument("mask", nargs="?", type=Path, default=SHIPPED)
    for verb in ("pack", "unpack"):
        command = commands.add_parser(verb)
        command.add_argument("source", type=Path)
        command.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.operation == "verify":
        verify(args.mask.read_bytes())
    else:
        if args.source.resolve() == args.output.resolve():
            parser.error("Choose different input and output paths.")
        convert = pack if args.operation == "pack" else expand
        args.output.write_bytes(convert(args.source.read_bytes()))
