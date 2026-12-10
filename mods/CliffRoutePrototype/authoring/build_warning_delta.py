"""Build the two coastal Focus-pulse shader deltas from the player's stock DXBC files."""

import argparse
import hashlib
import math
import struct
import zlib
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path

from warning_mask import load_pack


ANGLE = math.radians(41.3)


@dataclass(frozen=True)
class Producer:
    name: str
    stock_hash: str
    xyz: tuple[int, int, int]
    reserve: int
    resume: int


# Absolute scan-shell position, the first UAV instruction, and the subsequent wave shading
# block in the Steam 1.5.80.0 DXIL disassembly. SHA-256 pins the entire input program.
REGULAR = Producer(
    "regular", "c78dea252d6d67263a46d683cc2311f6e4bf08024a0b0b56540a329583db17e4",
    (236, 223, 210), 258, 295,
)
INSTANCED = Producer(
    "instanced", "fe96dee2ad8385f0d03db2275e25f62c889ac0fc4f5d701984bbdcfb14361ffe",
    (251, 238, 225), 273, 310,
)


def mask_tables(data):
    presence, ranks, columns, bricks = load_pack(data)
    # Each nonempty column has a pair of 32-bit masks followed by its packed bricks.
    # Interleave the top-level presence and rank for one indexed pair per lookup.
    top = tuple(item for pair in zip(presence, ranks, strict=True) for item in pair)
    return top, columns, bricks


def llvm_float(value):
    # LLVM spells float32 values as exact widened doubles in hex.
    return "0x" + struct.pack(">d", struct.unpack("f", struct.pack("f", value))[0]).hex().upper()


def surface_position(shader):
    # A pixel on the Focus sphere can be up to 0.5 m behind the wall. The stock
    # shader already samples scene depth and reconstructs its view-space Z.
    # Reconstruct scene X/Y with DepthReconstructMatrix (regs 20–23), and transform
    # all three using InvView (regs 12–15) plus FloatingOrigin (reg 43).
    offset = shader.xyz[0] - REGULAR.xyz[0]

    def reg(i):
        return f"%{i + offset}"

    lines = []
    for name, a, b, c, d in (("vx", 53, 58, 63, 68), ("vy", 54, 59, 64, 69)):
        lines.extend((
            f"  %{name}a = fmul float {reg(a)}, {reg(45)}",
            f"  %{name}b = call float @dx.op.tertiary.f32(i32 46, float {reg(b)}, float {reg(46)}, float %{name}a)",
            f"  %{name}c = call float @dx.op.tertiary.f32(i32 46, float {reg(c)}, float {reg(51)}, float %{name}b)",
            f"  %{name}d = fadd float %{name}c, {reg(d)}",
            f"  %{name} = fmul float %{name}d, {reg(80)}",
        ))
    for name, a, b, c, d in (
        ("surface_x", 230, 229, 228, 235),
        ("surface_y", 217, 216, 215, 222),
        ("surface_z", 204, 203, 202, 209),
    ):
        lines.extend((
            f"  %{name}a = fmul float {reg(a)}, %vx",
            f"  %{name}b = call float @dx.op.tertiary.f32(i32 46, float {reg(b)}, float %vy, float %{name}a)",
            f"  %{name}c = call float @dx.op.tertiary.f32(i32 46, float {reg(c)}, float {reg(81)}, float %{name}b)",
            f"  %{name} = fadd float {reg(d)}, %{name}c",
        ))
    return "\n".join(lines)


def transform(source, shader, tables):
    presence, columns, bricks = tables
    words = presence + columns + bricks
    word_array = f"[{len(words)} x i32]"
    global_data = "@coast_mask = internal unnamed_addr constant " + word_array + " ["
    global_data += ", ".join(f"i32 {word}" for word in words) + "], align 4\n\n"
    entry = "define void @main() {"
    if source.count(entry) != 1 or "@coast_" in source:
        raise ValueError("Unexpected shader entry")
    source = source.replace(entry, global_data + entry)
    anchor = f"  %{shader.reserve} = call %dx.types.Handle @dx.op.annotateHandle("
    if source.count(anchor) != 1:
        raise ValueError("Warning emitter reserve block is missing")
    at = source.index(anchor)
    after = source[at:].split(f"  br label %{shader.resume}\n", 1)
    if len(after) != 2 or after[0].count(" call void @dx.op.bufferStore.i32") != 15:
        raise ValueError("Unexpected stock warning emitter writes")

    def load(name, index):
        return (f"  %{name}_ptr = getelementptr inbounds {word_array}, {word_array}* @coast_mask, "
                f"i32 0, i32 %{index}\n  %{name} = load i32, i32* %{name}_ptr, align 4")

    x, y, z = shader.xyz
    lines = f"""
  %near_x0 = fcmp oge float %{x}, -1.180000e+03
  %near_x1 = fcmp ole float %{x}, -1.080000e+03
  %near_y0 = fcmp oge float %{y}, -2.570000e+03
  %near_y1 = fcmp ole float %{y}, -2.460000e+03
  %near_z0 = fcmp oge float %{z}, 2.550000e+02
  %near_z1 = fcmp ole float %{z}, 3.050000e+02
  %near_x = and i1 %near_x0, %near_x1
  %near_y = and i1 %near_y0, %near_y1
  %near_z = and i1 %near_z0, %near_z1
  %near_xy = and i1 %near_x, %near_y
  %near = and i1 %near_xy, %near_z
  br i1 %near, label %coast_surface, label %coast_emit

coast_surface:
{surface_position(shader)}
  %cx = fadd float %surface_x, {llvm_float(1151.38)}
  %cy = fadd float %surface_y, {llvm_float(2535.98)}
  %ux = fmul float %cx, {llvm_float(math.cos(ANGLE))}
  %uy = fmul float %cy, {llvm_float(-math.sin(ANGLE))}
  %u = fadd float %ux, %uy
  %xf = fmul float %cx, {llvm_float(math.sin(ANGLE))}
  %yf = fmul float %cy, {llvm_float(math.cos(ANGLE))}
  %depth = fadd float %xf, %yf
  %u0 = fadd float %u, 2.550000e+01
  %z0 = fsub float %surface_z, 2.620000e+02
  %d0 = fsub float %depth, 3.500000e+00
  %u_min = fcmp oge float %u0, 0.000000e+00
  %u_max = fcmp olt float %u0, 5.300000e+01
  %z_min = fcmp oge float %z0, 0.000000e+00
  %z_max = fcmp olt float %z0, 3.250000e+01
  %d_min = fcmp oge float %d0, 0.000000e+00
  %d_max = fcmp olt float %d0, 4.600000e+01
  %u_in = and i1 %u_min, %u_max
  %z_in = and i1 %z_min, %z_max
  %d_in = and i1 %d_min, %d_max
  %uz_in = and i1 %u_in, %z_in
  %coast_in = and i1 %uz_in, %d_in
  br i1 %coast_in, label %coast_column, label %coast_emit

coast_column:
  %uf = fmul float %u0, 4.000000e+00
  %zf = fmul float %z0, 4.000000e+00
  %df = fmul float %d0, 4.000000e+00
  %ui = fptoui float %uf to i32
  %zi = fptoui float %zf to i32
  %di = fptoui float %df to i32
  %ub = lshr i32 %ui, 2
  %zb = lshr i32 %zi, 2
  %db = lshr i32 %di, 2
  %row = mul i32 %ub, 33
  %column = add i32 %row, %zb
  %bucket = lshr i32 %column, 5
  %bucket_index = shl i32 %bucket, 1
{load("occupied", "bucket_index")}
  %column_shift = and i32 %column, 31
  %column_bit = shl i32 1, %column_shift
  %found = and i32 %occupied, %column_bit
  %has_column = icmp ne i32 %found, 0
  br i1 %has_column, label %coast_depth, label %coast_emit

coast_depth:
  %prefix_index = add i32 %bucket_index, 1
{load("prefix", "prefix_index")}
  %column_earlier = sub i32 %column_bit, 1
  %column_previous = and i32 %occupied, %column_earlier
  %rank = call i32 @dx.op.unaryBits.i32(i32 31, i32 %column_previous)
  %column_rank = add i32 %prefix, %rank
  %column_pair = shl i32 %column_rank, 1
  %lo_index = add i32 %column_pair, {len(presence)}
  %hi_index = add i32 %column_pair, {len(presence)+1}
{load("lo", "lo_index")}
{load("hi", "hi_index")}
  %depth_shift = and i32 %db, 31
  %depth_bit = shl i32 1, %depth_shift
  %high_depth = icmp uge i32 %db, 32
  %depth_word = select i1 %high_depth, i32 %hi, i32 %lo
  %depth_found = and i32 %depth_word, %depth_bit
  %has_brick = icmp ne i32 %depth_found, 0
  br i1 %has_brick, label %coast_brick, label %coast_emit

coast_brick:
  %prior_lo = select i1 %high_depth, i32 %lo, i32 0
  %prior_lo_count = call i32 @dx.op.unaryBits.i32(i32 31, i32 %prior_lo)
  %depth_earlier = sub i32 %depth_bit, 1
  %depth_earlier_word = and i32 %depth_word, %depth_earlier
  %prior_count = call i32 @dx.op.unaryBits.i32(i32 31, i32 %depth_earlier_word)
  %brick_rank = add i32 %prior_count, %prior_lo_count
  %brick_base = lshr i32 %hi, 16
  %brick = add i32 %brick_base, %brick_rank
  %brick_pair = shl i32 %brick, 1
  %wu = and i32 %ui, 3
  %wz = and i32 %zi, 3
  %wd = and i32 %di, 3
  %wu16 = shl i32 %wu, 4
  %wz4 = shl i32 %wz, 2
  %wu_z = or i32 %wu16, %wz4
  %local = or i32 %wu_z, %wd
  %half = lshr i32 %local, 5
  %data_index = add i32 %brick_pair, {len(presence)+len(columns)}
  %brick_index = add i32 %data_index, %half
{load("brick_word", "brick_index")}
  %local_shift = and i32 %local, 31
  %local_bit = shl i32 1, %local_shift
  %selected = and i32 %brick_word, %local_bit
  %hide_warning = icmp ne i32 %selected, 0
  br i1 %hide_warning, label %{shader.resume}, label %coast_emit

coast_emit:
"""
    source = source[:at] + lines + source[at:]
    if "declare i32 @dx.op.unaryBits.i32(" not in source:
        first_decl = source.index("declare ")
        source = source[:first_decl] + "declare i32 @dx.op.unaryBits.i32(i32, i32) nounwind readnone\n\n" + source[first_decl:]
    return source


def binary_delta(stock, changed):
    """Little-endian commands: byte length (high bit = stock copy), then offset or literals."""
    word = struct.Struct("<I")
    index = defaultdict(list)
    for i in range(len(stock) - 7):
        index[stock[i:i+8]].append(i)
    out = bytearray()
    start = cursor = 0
    while cursor + 8 <= len(changed):
        length = offset = 0
        for pos in index.get(changed[cursor:cursor+8], ()):
            size = 8
            while pos+size < len(stock) and cursor+size < len(changed) and stock[pos+size] == changed[cursor+size]:
                size += 1
            if size > length:
                length, offset = size, pos
        if length < 12:
            cursor += 1
            continue
        if start < cursor:
            out.extend(word.pack(cursor-start) + changed[start:cursor])
        out.extend(struct.pack("<II", 0x80000000 | length, offset))
        start = cursor = cursor + length
    if start < len(changed):
        out.extend(word.pack(len(changed)-start) + changed[start:])
    return bytes(out)


def apply_delta(stock, delta):
    out = bytearray()
    pos = 0
    while pos < len(delta):
        tag, = struct.unpack_from("<I", delta, pos)
        pos += 4
        if tag & 0x80000000:
            size = tag & 0x7fffffff
            offset, = struct.unpack_from("<I", delta, pos)
            pos += 4
            if offset + size > len(stock):
                raise ValueError("Delta copy extends beyond stock source")
            out.extend(stock[offset:offset+size])
        else:
            if pos + tag > len(delta):
                raise ValueError("Truncated delta literals")
            out.extend(delta[pos:pos+tag])
            pos += tag
    return bytes(out)


def build(args):
    from dxil_tools import disassemble, rebuild_pixel_shader

    raw = args.mask.read_bytes()
    tables = mask_tables(raw)
    result = ["/* Generated by authoring/build_warning_delta.py from the local stock shaders. */", "#pragma once", ""]
    for shader, path in ((REGULAR, args.regular), (INSTANCED, args.instanced)):
        stock = path.read_bytes()
        if hashlib.sha256(stock).hexdigest() != shader.stock_hash:
            raise ValueError(f"Unexpected {shader.name} Focus pulse shader")
        source = disassemble(stock, args.compiler)
        modified = transform(source, shader, tables)
        changed = rebuild_pixel_shader(stock, modified, args.compiler, args.validator)
        patch = binary_delta(stock, changed)
        if apply_delta(stock, patch) != changed:
            raise ValueError("Delta reconstruction differs from signed shader")
        prefix = f"NEGATIVE_{shader.name.upper()}_"
        for suffix, value in [
            ("OLD_SIZE", len(stock)), ("NEW_SIZE", len(changed)),
            ("OLD_CRC", zlib.crc32(stock)), ("NEW_CRC", zlib.crc32(changed)),
        ]:
            result.append(f"#define {prefix}{suffix} 0x{value:08X}u")
        result.append(f"static const BYTE negative_delta_{shader.name}[] = {{")
        for i in range(0, len(patch), 16):
            result.append("    " + ", ".join(f"0x{x:02x}" for x in patch[i:i+16]) + ",")
        result.extend(["};", ""])
        print(f"{shader.name}: {len(stock)} stock bytes, {len(changed)} signed, {len(patch)} delta")
    args.output.write_text("\n".join(result), encoding="ascii")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for param in ("regular", "instanced", "compiler", "validator", "output"):
        parser.add_argument(f"--{param}", type=Path, required=True)
    parser.add_argument("--mask", type=Path, default=Path(__file__).with_name("coastal_warning_mask.bin"))
    build(parser.parse_args())
