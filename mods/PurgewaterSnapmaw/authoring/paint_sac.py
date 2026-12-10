"""Recolor the UVs of an elemental sac on its retail 2048² sRGB BC1 atlas."""
from hashlib import sha256
from pathlib import Path
import argparse

import numpy as np


DIMENSION = 2048
STOCK_SHA256 = "914b005f3f9fb2530e6f3aa6f49a01749c8e9cbd4c8a204f7928872a788afd63"
WIDEMAW_SHA256 = "1cf39ec17874f0483f9af9955512d3eba389b47b60fe35081f5ffb2db8a08182"
BLOCK = np.dtype([("first", "<u2"), ("second", "<u2"), ("indices", "<u4")])


def read_mask(path):
    data = np.frombuffer(path.read_bytes(), dtype=np.uint8)
    if data.size > DIMENSION**2 // 8:
        raise ValueError(f"Oversized UV mask: {path}")
    return np.pad(np.unpackbits(data, bitorder="little"),
                  (0, DIMENSION**2 - data.size * 8)).reshape(DIMENSION, DIMENSION).astype(bool)


def expand(mask, radius):
    # The stock UVs wrap at the atlas edges. Include the filter footprint.
    horizontal = np.logical_or.reduce([np.roll(mask, i, axis=1) for i in range(-radius, radius + 1)])
    return np.logical_or.reduce([np.roll(horizontal, i, axis=0) for i in range(-radius, radius + 1)])


def reduce_mask(mask, side):
    h, w = mask.shape
    return mask.reshape(h // side, side, w // side, side).any(axis=(1, 3))


def tinted_endpoints(color, exponent):
    # A lookup for every RGB565 endpoint. Retain the luminance detail, lift
    # the dark parts of the membrane, and let the brightest glints approach white.
    rgb = np.arange(65536, dtype=np.uint32)
    levels = np.array([31, 63, 31])
    srgb = np.column_stack((rgb >> 11, (rgb >> 5) & 63, rgb & 31)) / levels
    linear = np.where(srgb <= 0.04045, srgb / 12.92, ((srgb + 0.055) / 1.055)**2.4)
    luminance = np.array([0.2126, 0.7152, 0.0722])
    tone = (linear @ luminance)[:, None]**exponent
    knee = color @ luminance
    shaded = np.where(tone < knee, tone * color / knee,
                      color + (1 - color) * (tone - knee) / (1 - knee))
    srgb = np.where(shaded <= 0.0031308, 12.92 * shaded, 1.055 * shaded**(1 / 2.4) - 0.055)
    r, g, b = np.rint(np.clip(srgb, 0, 1) * levels).astype(np.uint32).T
    return ((r << 11) | (g << 5) | b).astype(np.uint16)


def paint_blocks(blocks, palette):
    first, second = palette[blocks["first"]], palette[blocks["second"]]
    four_colors = blocks["first"] > blocks["second"]
    # Equal endpoints can collapse a four-color block into transparent mode.
    # For these near-constant blocks keep the original interpolation mode.
    ties = (first == second) & four_colors
    lighter = ties & ((first & 31) < 31)
    first[lighter] += 1
    second[ties & ~lighter] -= 1
    swap = (first > second) != four_colors
    output = blocks.copy()
    output["first"] = np.where(swap, second, first)
    output["second"] = np.where(swap, first, second)
    # Reversing a four-color palette exchanges both endpoint and blend pairs.
    # In three-color mode only 0 and 1 exchange; 2 and transparent 3 stay put.
    selectors = blocks["indices"]
    odd_bits = np.uint32(0x55555555)
    flip_bits = np.where(four_colors, odd_bits, ~(selectors >> 1) & odd_bits)
    output["indices"] = np.where(swap, selectors ^ flip_bits, selectors)
    if not np.array_equal(output["first"] > output["second"], four_colors):
        raise ValueError("BC1 transparency mode changed")
    return output


def paint(stock, widemaw=False):
    if widemaw:
        stem, suffix, expected = "widemaw_belly", "acid", WIDEMAW_SHA256
        target_mask, other_mask = "widemaw-belly-2048.bits", "widemaw-other-2048.bits"
        coverage = 720702, 1844790
        # Same relative linear RGB as the native Metalbite fluid. This atlas
        # has dark neutral albedo across the belly; lift midtones for readability.
        color = np.array([0.292, 0.686, 0.084]) / 0.686
        palette = tinted_endpoints(color, 0.55)
    else:
        stem, suffix, expected = "snapmaw_gullet", "blue", STOCK_SHA256
        target_mask, other_mask = "sac-gullet-2048.bits", "sac-all-other-2048.bits"
        coverage = 227943, 2477151
        # Blue-end Purgewater canister palette, with cooler green for beach sun.
        palette = tinted_endpoints(np.array([0.0266 / 0.7, 0.50, 1.0]), 0.8)
    source = (stock / (stem + "_stock.bc1")).read_bytes()
    if sha256(source).hexdigest() != expected:
        raise ValueError(f"Unexpected retail color atlas for {stem}")
    gullet = read_mask(stock / target_mask)
    other = read_mask(stock / other_mask)
    if (gullet.sum(), other.sum()) != coverage or np.any(gullet & other):
        raise ValueError(f"Unexpected sac or other-component UV coverage for {stem}")
    output = bytearray(source)
    offset = 0
    for level in range(12):
        dimension = DIMENSION >> level
        width = max(1, dimension // 4)
        blocks = np.frombuffer(output, dtype=BLOCK, offset=offset, count=width**2).reshape(width, width)
        # At longer distances both sacs share BC1 blocks with other parts.
        # Retain the native resident mip tails of both texture planes.
        if dimension >= 128:
            selected = reduce_mask(expand(gullet, 1), 4) & ~reduce_mask(expand(other, 2), 4)
            if level == 0 and np.any(reduce_mask(gullet, 4) & ~selected):
                raise ValueError("Unpainted base-level gullet UVs")
            blocks[selected] = paint_blocks(blocks[selected], palette)
        offset += blocks.nbytes
        if dimension > 1:
            gullet, other = reduce_mask(gullet, 2), reduce_mask(other, 2)
    if offset != len(source):
        raise ValueError("Incomplete BC1 mip chain")
    (stock / f"{stem}_{suffix}.bc1").write_bytes(output)
    print(f"{stem}, 12 mips, {len(output):,} bytes, SHA-256 {sha256(output).hexdigest()}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stock_wire", type=Path)
    parser.add_argument("--widemaw", action="store_true", help="Paint the Widemaw belly with the Metalbite palette")
    args = parser.parse_args()
    paint(args.stock_wire, args.widemaw)
