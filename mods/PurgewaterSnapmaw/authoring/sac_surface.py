"""Bind a streamed, UV-local recolor of the stock destructible atlas to the private spawn."""
import struct

from graph import U32, check


def _texture_hash(data):
    # Decima's Murmur3 x64 128-bit variant uses seed 42.
    mask = (1 << 64) - 1
    c1, c2 = 0x87c37b91114253d5, 0x4cf5ad432745937f

    def rotate(n, shift):
        return ((n << shift) | (n >> (64 - shift))) & mask

    def mix(n, a, shift, b):
        return rotate(n * a & mask, shift) * b & mask

    def finish(n):
        n = (n ^ (n >> 33)) * 0xff51afd7ed558ccd & mask
        n = (n ^ (n >> 33)) * 0xc4ceb9fe1a85ec53 & mask
        return n ^ (n >> 33)

    first = second = 42
    blocks = len(data) - len(data) % 16
    for left, right in struct.iter_unpack('<QQ', memoryview(data)[:blocks]):
        first ^= mix(left, c1, 31, c2)
        first = ((rotate(first, 27) + second) * 5 + 0x52dce729) & mask
        second ^= mix(right, c2, 33, c1)
        second = ((rotate(second, 31) + first) * 5 + 0x38495ab5) & mask
    left, right = struct.unpack('<QQ', data[blocks:].ljust(16, b'\0'))
    first ^= mix(left, c1, 31, c2) ^ len(data)
    second ^= mix(right, c2, 33, c1) ^ len(data)
    first = (first + second) & mask
    second = (first + second) & mask
    first, second = finish(first), finish(second)
    first = (first + second) & mask
    return struct.pack('<QQ', first, (first + second) & mask)


def add_painted_atlas(archive, site, variant, source, color_key, companion_key, prefix, tint):
    stock = (archive.wire_dir / f'{prefix}_stock.bc1').read_bytes()
    painted = (archive.wire_dir / f'{prefix}_{tint}.bc1').read_bytes()
    check(len(stock) == len(painted) == 2_796_216, 'Expected twelve complete 2048-square BC1 mips')

    # The retail set owns one interleaved streaming source. Both textures
    # return to that same set for their high mips, including the companion
    # that packs the surface mask, roughness and reflectance. Each keeps its own mip tail.
    texture_set = archive.object(source, destination_group=site, variant=variant)
    color = archive.object(color_key, destination_group=site, variant=variant)
    companion = archive.object(companion_key, destination_group=site, variant=variant)
    check(texture_set.refs == [(*color_key, 'Ref', 37), (*companion_key, 'Ref', 55),
                               (6470, 0, 'Ref', len(texture_set.data) - 1)]
          and texture_set.data[56:69] == struct.pack('<BIII', 40, 0, 5_586_944, 0)
          and archive.source(texture_set.source).locators == 1, 'Unexpected stock sac texture set')
    for plane in (color, companion):
        check(plane.refs == [(*source, 'cptr', 16)] and len(plane.data) == 2854
              and struct.unpack_from('<4I', plane.data, 94) == (2756, 2744, 2_793_472, 5)
              and not archive.source(plane.source).locators, 'Unexpected stock sac texture plane')
        archive.redirect(plane, source, texture_set.key)
        archive.redirect(texture_set, plane.source, plane.key)

    texture_stream = archive.add_texture_stream(texture_set, prefix)
    stream = bytearray(texture_stream.original)
    check(len(stream) == 5_586_944 and color.data[62:78] == bytes.fromhex('00000008000800000c42000100a9ff00'),
          'Unexpected retail sac stream or color format')
    color_offsets = struct.unpack_from('<8I', color.data, 21)
    companion_offsets = struct.unpack_from('<8I', companion.data, 21)
    check(color_offsets[5:] == companion_offsets[5:] == (0xffffffff,) * 3, 'Unexpected unused mip offsets')
    color_pos = stream_pos = 0
    for mip in range(5):
        length = (2048 >> mip)**2 // 2
        check(color_offsets[mip] == stream_pos and companion_offsets[mip] == stream_pos + length
              and stream[stream_pos:stream_pos + length] == stock[color_pos:color_pos + length],
              f'Unexpected stock interleave or color data at mip {mip}')
        stream[stream_pos:stream_pos + length] = painted[color_pos:color_pos + length]
        color_pos += length
        stream_pos += 2 * length
    check(stream_pos == len(stream) and stock[color_pos:] == color.data[110:], 'Unexpected resident or streamed mip data')
    color.data = color.data[:78] + _texture_hash(painted) + color.data[94:110] + painted[color_pos:]
    texture_stream.replace(stream)
    return texture_set, companion


def add_sac_surface(archive):
    override = archive.clones[22527, 12]
    texture_set, _ = add_painted_atlas(archive, override.key[0], 'Purgewater Snapmaw sac surface',
                                       (837, 0), (837, 558), (837, 2), 'snapmaw_gullet', 'blue')

    # The Apex Snapmaw uses this exact texture override for its destructible
    # atlas. Retain its sampler, swizzle and binding type as one complete row.
    original = archive.source(override.source)
    raw = archive.wire(22527).raw[original.offset:original.offset + original.length]
    check(raw[16:41] == struct.pack('<i5IB', -1, 4, 0x22b75ba0, 0x50046fdf, 0, 966, 1) and
          original.refs[0] == (22527, 3, 'Ref', 40), 'Unexpected Apex destructible shader binding')
    override.data = override.data[:16] + raw[16:20] + U32.pack(1) + raw[24:41] + U32.pack(0)
    override.refs = [(*texture_set.key, 'Ref', 40)]
    override.arrays = [(0x577dcef23f4e22e2, 1, 20)]
