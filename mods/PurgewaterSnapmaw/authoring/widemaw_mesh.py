"""Build a private, resident copy of the Acid Widemaw's seven belly draw meshes."""
from hashlib import sha256
import struct

from graph import U32, check
from widemaw_material import acid_belly_effect


# ExtractWidemawMesh exports the five native channel-42 buffers in LOD order.
# The last two tiers already store their vertex and index data on the resources.
STREAMS = {
    1974: "374d0425eb39d8c8721902122e13bc9a604a99f67b1f2ecb1f3c6c2a677dbfd9",
    6796: "05928dcc6cd11ada972b7b755290d80e33f1aa27f8c930df945e3e0addd67774",
    6502: "cd5bf5ea54224ad7e93a316ceda3d6a5cef7f6a3c669c0137d08597c8d3e745e",
    4657: "bc980ab1f1853fdb648c1b1136574dce4c188d32e3b4c9a4fb00f5bb88741222",
    6110: "4a3eab41cc0c6a9b0503b5cdbdaba5c57fe0348bb3531307f29058b9705c7e90",
}


def embed_draw_buffers(archive, mesh, vertices, indices):
    index = mesh.source[1]
    stream = (archive.wire_dir / f"widemaw_belly_mesh_{index}.bin").read_bytes()
    check(sha256(stream).hexdigest() == STREAMS[index]
          and mesh.data[-9:] == struct.pack("<BII", 42, 0, len(stream))
          and archive.source(mesh.source).locators == 1, f"Unexpected belly mesh stream at {mesh.source}")
    # These resource payloads use the native geometry reader's inline byte
    # fields. Vertex data follows each stream's hash. Index data follows its
    # checksum. Neither byte field uses a serialized RTTI Array allocation.
    vertex_data = vertices.data
    count, streams, streaming = struct.unpack_from("<IIB", vertex_data, 16)
    check(count > 0 and (streams, streaming) == (3, 1) and not vertices.arrays and not indices.arrays,
          f"Unexpected vertex stream layout at {vertices.source}")
    resident = bytearray(vertex_data[:24] + b"\0")
    header = 25
    position = 0
    for expected_stride in (24, 16, 8):
        _, stride, elements = struct.unpack_from("<III", vertex_data, header)
        check(stride == expected_stride and 0 < elements <= 5, "Unexpected Widemaw vertex format")
        end = header + 12 + 4 * elements + 16
        resident.extend(vertex_data[header:end])
        header = end
        position += -position % stride
        length = count * stride
        resident.extend(stream[position:position + length])
        position += length
    check(header == len(vertex_data), "Unconsumed vertex stream descriptors")
    vertices.data = bytes(resident)

    index_count, _, index_format, streaming = struct.unpack_from("<4I", indices.data, 16)
    position += -position % 2
    check(len(indices.data) == 48 and (index_format, streaming) == (0, 1)
          and index_count > 0 and position + index_count * 2 == len(stream), "Unexpected Widemaw index buffer")
    indices.data = indices.data[:28] + U32.pack(0) + indices.data[32:] + stream[position:]

    # Retail resident RegularSkinnedMeshResource 22436:0 uses this empty
    # StreamingDataSource and the same vertex-skinning mode. Its geometry
    # arrays own the data, and this mesh consumes no streaming-graph locator.
    mesh.data = mesh.data[:-9] + struct.pack("<BII", 50, 0, 0)
    mesh.resident_mesh = True


def author_widemaw_mesh(archive, resources):
    def private(key):
        return archive.object(key, destination_group=resources.profile.site, variant="Acid Widemaw belly mesh")

    def children(entry, kind):
        return [ref[:2] for ref in entry.refs if ref[0] == 3441 and archive.source(ref[:2]).kind == kind]

    def copy_child(entry, kind):
        refs = children(entry, kind)
        check(len(refs) == 1, f"Expected one {kind} on {entry.source}")
        copy = private(refs[0])
        archive.redirect(entry, copy.source, copy.key)
        return copy

    root = private((3441, 123))
    meshes = [ref[:2] for ref in root.refs]
    check(meshes == [(3441, i) for i in (*STREAMS, 5681, 1729)], "Unexpected Widemaw belly LOD order")
    for key in meshes:
        mesh = private(key)
        archive.redirect(root, key, mesh.key)
        primitive = copy_child(mesh, "PrimitiveResource")
        vertices = copy_child(primitive, "VertexArrayResource")
        indices = copy_child(primitive, "IndexArrayResource")
        shading = copy_child(mesh, "ShadingGroup")
        effects = children(shading, "RenderEffectResource")
        check(len(effects) == 1, "Unexpected belly material count")
        effect = acid_belly_effect(archive, resources, effects[0])
        archive.redirect(shading, effects[0], effect.key)
        if key[1] in STREAMS:
            check(archive.source(key).kind == "RegularSkinnedMeshResource"
                  and any(r[:2] == (879, 0) for r in mesh.refs), "Unexpected Widemaw rig")
            for kind in ("SkinnedMeshIndexedJointBindings", "SkinnedMeshBoneBoundingBoxes", "RegularSkinnedMeshResourceSkinInfo"):
                copy_child(mesh, kind)
            embed_draw_buffers(archive, mesh, vertices, indices)
        else:
            check(archive.source(key).kind == "StaticMeshResource" and not archive.source(key).locators
                  and vertices.data[24] == 0 and indices.data[28:32] == U32.pack(0),
                  "Unexpected resident Widemaw static mesh")
    return root
