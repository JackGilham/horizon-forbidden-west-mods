"""Build additive HFW streaming-graph edits from StockWire's checked spans.

All stock references keep their relative subgroup numbering. The output uses
one extra DirectStorage file and private copies of the two stock indexes.
"""
from collections import Counter, defaultdict
from contextlib import ExitStack
from dataclasses import dataclass
from hashlib import sha256
from pathlib import Path
import struct
import uuid


U32 = struct.Struct("<I")
GROUP = struct.Struct("<IIQ12I")
SPAN = struct.Struct("<III")
DSAR_HEADER = struct.Struct("<4sIIIQ8x")
DSAR_BLOCK = struct.Struct("<QQIIB7x")
RECIPE_COPY = struct.Struct("<III")
LITERAL = 0xffffffff
BLOCK_LIMIT = 262144
NAMESPACE = uuid.UUID("d9610136-dcb0-460b-a8c8-654e1d093710")


def check(condition, message):
    if not condition:
        raise ValueError(message)


def lz4_literal(data):
    size = len(data)
    prefix = bytes([min(size, 15) << 4])
    if size >= 15:
        repeat, last = divmod(size - 15, 255)
        prefix += b"\xff" * repeat + bytes([last])
    return prefix + data


def hit_map_hash(key):
    crc = 0
    for byte in key:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ (0x82f63b78 if crc & 1 else 0)
    return U32.pack(crc | 0x80000000)


def string_bytes(name):
    data = name.encode("utf-8")
    crc = 0
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ (0x82f63b78 if crc & 1 else 0)
    return struct.pack("<II", len(data), crc & 0x7fffffff) + data


def encode_index(number, has_group=False, first=True):
    parts = [number & 127]
    number >>= 7
    while number:
        parts.append((number & 127) | 128)
        number >>= 7
    if first and parts[-1] & 64:
        parts.append(128)
    if has_group:
        parts[-1] |= 64
    return bytes(reversed(parts))


def link_end(data, pos):
    group = data[pos] & 64
    while data[pos] & 128:
        pos += 1
    pos += 1
    if group:
        while data[pos] & 128:
            pos += 1
        pos += 1
    return pos


class Edits:
    def __init__(self, source):
        self.source = source
        self.changes = defaultdict(list)

    def set(self, offset, removed, data):
        self.changes[offset].append((removed, data))

    def segments(self):
        cursor = 0
        for offset, edits in sorted(self.changes.items()):
            check(cursor <= offset <= len(self.source), "Overlapping patch edits")
            if offset > cursor:
                yield cursor, offset - cursor
            removed = 0
            # A table's appended tail comes before the replacement count of
            # the next table, even when the count edit was registered first.
            for length, data in sorted(edits, key=lambda item: bool(item[0])):
                check(not (length and removed), "Multiple replacements at one offset")
                removed += length
                if data:
                    yield None, data
            cursor = offset + removed
        if cursor < len(self.source):
            yield cursor, len(self.source) - cursor

    def build(self):
        return b"".join(data if pos is None else self.source[pos:pos + data] for pos, data in self.segments())

    def write(self, path):
        segments = list(self.segments())
        result = self.build()
        with path.open("wb") as f:
            f.write(b"PWS1" + struct.pack("<III", len(self.source), len(result), len(segments)))
            f.write(sha256(self.source).digest() + sha256(result).digest())
            for pos, data in segments:
                if pos is None:
                    f.write(struct.pack("<II", 0xffffffff, len(data)))
                    f.write(data)
                else:
                    f.write(struct.pack("<II", pos, data))
        return result


@dataclass
class Object:
    kind: str
    offset: int
    length: int
    first_link: int
    refs: list
    arrays: list
    locators: int
    uuid: bytes


class Wire:
    def __init__(self, directory, group):
        self.raw = (directory / f"{group}.raw").read_bytes()
        self.objects = []
        refs, arrays = [], []
        with (directory / f"{group}.wire").open() as f:
            for line in f:
                fields = line.split()
                check(int(fields[1]) == len(self.objects), "Wire object index mismatch")
                if fields[0] == "R":
                    refs.append((int(fields[3]), int(fields[4]), fields[5], int(fields[6])))
                elif fields[0] == "A":
                    arrays.append((int(fields[2], 16), int(fields[4]), int(fields[5])))
                else:
                    _, _, kind, offset, length, first, count, loc, uid = fields
                    check(len(refs) == int(count), "Wire reference count mismatch")
                    self.objects.append(Object(kind, int(offset), int(length), int(first), refs, arrays, int(loc),
                                               bytes.fromhex(uid) if uid != "-" else b""))
                    refs, arrays = [], []
        last = self.objects[-1]
        check(last.offset + last.length == len(self.raw), "Incomplete wire output")


@dataclass
class Edited:
    key: tuple
    source: tuple
    data: bytes
    refs: list
    arrays: list
    appended: bool
    resident_mesh: bool = False


@dataclass
class PayloadBlock:
    raw_size: int
    stored_size: int
    source: int
    offset: int
    literal: bytes = b""


class PayloadRecipe:
    """Build a private DSAR in logical object order, borrowing unchanged retail blocks."""

    def __init__(self, package):
        self.package = package
        self.indexes = {}
        self.blocks = []
        self.pending = bytearray()
        self.length = 0

    def source_file(self, index):
        check(index in (0, 1, 11), f"Unexpected stock payload source {index}")
        return self.package / f"package.00.{index:02}.core"

    def stock_blocks(self, index):
        if index not in self.indexes:
            with self.source_file(index).open("rb") as source:
                magic, version, count, start, logical_size = DSAR_HEADER.unpack(source.read(DSAR_HEADER.size))
                check(magic == b"DSAR" and version == 0x10003 and start == (count + 1) * 32,
                      f"Unsupported stock DSAR header in package {index}")
                blocks = list(DSAR_BLOCK.iter_unpack(source.read(count * DSAR_BLOCK.size)))
                cursor = 0
                for offset, disk, length, stored, codec in blocks:
                    check(offset == cursor and disk >= start and disk % 16 == 0 and length and stored and codec == 3,
                          f"Unsupported stock block in package {index}")
                    cursor += length
                check(len(blocks) == count and cursor == logical_size, f"Incomplete stock package {index}")
                self.indexes[index] = blocks
        return self.indexes[index]

    def flush_literal(self):
        if not self.pending:
            return
        size = len(self.pending)
        stored = lz4_literal(self.pending)
        self.blocks.append(PayloadBlock(size, len(stored), LITERAL, 0, stored))
        self.pending.clear()

    def add_literal(self, data):
        self.length += len(data)
        while data:
            size = min(BLOCK_LIMIT - len(self.pending), len(data))
            self.pending.extend(data[:size])
            data = data[size:]
            if len(self.pending) == BLOCK_LIMIT:
                self.flush_literal()

    def add_stock(self, index, offset, raw):
        if not raw:
            return
        end = offset + len(raw)
        cursor = offset
        for position, disk, size, stored, _ in self.stock_blocks(index):
            if position >= end:
                break
            if position < offset or position + size > end or size > BLOCK_LIMIT:
                continue
            self.add_literal(raw[cursor - offset:position - offset])
            self.flush_literal()
            self.blocks.append(PayloadBlock(size, stored, index, disk))
            self.length += size
            cursor = position + size
        self.add_literal(raw[cursor - offset:])

    def write(self, path):
        self.flush_literal()
        header_size = DSAR_HEADER.size + DSAR_BLOCK.size * len(self.blocks)
        header = bytearray(DSAR_HEADER.pack(b"DSAR", 0x10003, len(self.blocks), header_size, self.length))
        commands = []
        disk, raw = header_size, 0
        for block in self.blocks:
            align = -disk % 16
            if align:
                commands.append((LITERAL, 0, align, bytes(align)))
                disk += align
            header.extend(DSAR_BLOCK.pack(raw, disk, block.raw_size, block.stored_size, 3))
            commands.append((block.source, block.offset, block.stored_size, block.literal))
            disk += block.stored_size
            raw += block.raw_size
        check(len(header) == header_size and raw == self.length, "Bad private DSAR size")
        commands.insert(0, (LITERAL, 0, len(header), header))
        digest = sha256()
        with ExitStack() as stack:
            inputs = {index: stack.enter_context(self.source_file(index).open("rb")) for index in self.indexes}
            with path.open("wb") as recipe:
                recipe.write(struct.pack("<4sII32x", b"PWR1", disk, len(commands)))
                for index, offset, size, literal in commands:
                    recipe.write(RECIPE_COPY.pack(index, offset, size))
                    data = literal
                    if index == LITERAL:
                        recipe.write(literal)
                    else:
                        inputs[index].seek(offset)
                        data = inputs[index].read(size)
                    check(len(data) == size, "Short DSAR recipe source")
                    digest.update(data)
                recipe.seek(12)
                recipe.write(digest.digest())


class Archive:
    def __init__(self, package, wire_dir):
        self.graph = Edits((package / "streaming_graph.core").read_bytes())
        self.links = Edits((package / "streaming_links.stream").read_bytes())
        self.wire_dir = wire_dir
        self.wires = {}
        self.changed = defaultdict(list)
        self.clones = {}
        self.next_index = {}
        self.payload = PayloadRecipe(package)
        self.texture_streams = {}
        self.tables = {}
        self.extra = defaultdict(bytearray)
        self.data = self.graph.source
        self.pos = 29
        check(self.data[28] == 1 and U32.unpack_from(self.data, 8)[0] == len(self.data) - 16, "Unexpected graph header")
        self.hashes = list(self.table("hash", 8).cast("Q"))
        self.type_table = self.table("type", 1)[20:].cast("H")
        self.link_fields = self.pos
        self.pos += 12
        self.locators = self.table("locator", 8).cast("Q")
        array_table = self.table("array", 4).cast("I")
        self.spans = self.table("span", SPAN.size)
        self.groups = {}
        self.array_rows = {}
        array_pos = 0
        for index, row in enumerate(GROUP.iter_unpack(self.table("group", GROUP.size))):
            self.groups[row[0]] = (index, row)
            count = array_table[array_pos]
            end = array_pos + 1 + 3 * count
            self.array_rows[row[0]] = (array_pos, array_table[array_pos:end])
            array_pos = end
        check(array_pos == len(array_table), "Array allocation table length mismatch")
        self.subgroups = self.table("subgroup", 4).cast("I")
        self.table("roots", 16)
        self.table("rootindex", 4)
        self.files_offset = self.pos
        files = self.number()
        self.files = []
        self.file_locations = []
        for _ in range(files):
            start = self.pos
            size = self.number()
            self.pos += 4 if size else 0
            self.files.append(self.data[self.pos:self.pos + size].decode())
            self.pos += size
            self.file_locations.append((start, self.pos))
            check(self.data[start:self.pos] == string_bytes(self.files[-1]), "Stock filename hash mismatch")
        self.files_end = self.pos
        self.pack_tables = []
        for _ in range(2):
            start = self.pos
            count = self.number()
            check(count == files, "Pack filename count mismatch")
            rows = []
            for _ in range(count):
                row_start = self.pos
                length = self.number()
                self.pos += length * 4
                rows.append(self.data[row_start:self.pos])
            self.pack_tables.append((start, self.pos, rows))
        self.table("objectloc", 32)
        check(self.pos + 12 == len(self.data), "Unknown graph trailer")

    def number(self):
        result, = U32.unpack_from(self.data, self.pos)
        self.pos += 4
        return result

    def table(self, name, stride):
        start = self.pos
        count = self.number()
        self.pos += count * stride
        self.tables[name] = (start, count, stride, self.pos)
        return memoryview(self.data)[start + 4:self.pos]

    def wire(self, group):
        if group not in self.wires:
            self.wires[group] = Wire(self.wire_dir, group)
        return self.wires[group]

    def source(self, key):
        return self.wire(key[0]).objects[key[1]]

    def type_index(self, key):
        return self.type_table[self.groups[key[0]][1][9] + key[1]]

    def add_texture_stream(self, texture_set, prefix):
        from texture_stream import StockTextureStream
        check(texture_set.appended and texture_set.key not in self.texture_streams, "Expected a new private texture set")
        stream = StockTextureStream(self, texture_set.source, prefix, len(self.files) + 1 + len(self.texture_streams))
        self.texture_streams[texture_set.key] = stream
        return stream

    def object(self, key, clone=True, destination_group=None, variant=None):
        if clone and variant is None and key in self.clones:
            return self.clones[key]
        source = self.source(key)
        raw = self.wire(key[0]).raw[source.offset:source.offset + source.length]
        dest = key
        if clone:
            group = key[0] if destination_group is None else destination_group
            index = self.next_index.get(group, self.groups[group][1][1])
            self.next_index[group] = index + 1
            dest = (group, index)
            # Some loadouts also store their UUID at the end of SpawnSetupHierarchy.
            # Keep a private copy's ancestry consistent.
            repeated = source.kind == "SpawnSetup" and raw[-20:-4] == source.uuid
            check(len(source.uuid) == 16 and (not repeated or raw[:16] == source.uuid) and
                  raw.count(source.uuid) == (2 if repeated else 1), f"Ambiguous serialized UUID in {key}")
            name = f"{key[0]}:{key[1]}"
            if variant is not None:
                name = variant + "/" + name
            raw = raw.replace(source.uuid, uuid.uuid5(NAMESPACE, name).bytes)
        entry = Edited(dest, key, raw, list(source.refs), list(source.arrays), clone)
        self.changed[dest[0]].append(entry)
        if clone and variant is None:
            self.clones[key] = entry
        return entry

    def redirect(self, entry, original, new):
        matches = [i for i, ref in enumerate(entry.refs) if ref[:2] == original]
        check(matches, f"Missing edge {entry.source} -> {original}")
        for i in matches:
            entry.refs[i] = (*new, *entry.refs[i][2:])

    def append_table(self, name, values):
        _, count, stride, _ = self.tables[name]
        pos = count + len(self.extra[name]) // stride
        self.extra[name].extend(values)
        return pos

    def linked(self, ref, group, subgroups):
        target, index, kind, _ = ref
        if kind == "StreamingRef":
            if target == -1:
                return encode_index(index)
            return encode_index(target, True) + encode_index(index, first=False)
        if target == group:
            return encode_index(index)
        if target not in subgroups:
            subgroups.append(target)
        return encode_index(subgroups.index(target), True) + encode_index(index, first=False)

    def build_group(self, group, entries):
        group_index, stock = self.groups[group]
        row = list(stock)
        wire = self.wire(group)
        stock_spans = list(SPAN.iter_unpack(self.spans[stock[7] * 12:(stock[7] + stock[8]) * 12]))
        check(len(stock_spans) == 1 and stock_spans[0][1] == stock[2] == len(wire.raw),
              f"Unexpected stock span layout for group {group}")
        source_index, _, source_offset = stock_spans[0]
        check(self.files[source_index] == f"cache:package/package.00.{source_index:02}.core",
              f"Unexpected stock package for group {group}")
        start_offset = self.payload.length
        raw = memoryview(wire.raw)
        subs = list(self.subgroups[stock[3]:stock[3] + stock[4]])
        cursor = 0
        link_cursor = stock[11]
        link_positions = [link_cursor]
        while link_cursor < stock[11] + stock[12]:
            link_cursor = link_end(self.links.source, link_cursor)
            link_positions.append(link_cursor)
        last = wire.objects[-1]
        check(link_cursor == stock[11] + stock[12] and len(link_positions) == last.first_link + len(last.refs) + 1,
              f"Link count mismatch for {group}")
        link_edits = Edits(self.links.source[stock[11]:link_cursor])
        appended_links = bytearray()
        extra_types = bytearray()
        extra_locators = bytearray()
        alloc_counts, alloc_lengths = Counter(), Counter()

        for edit in sorted(entries, key=lambda x: x.key[1]):
            obj = self.source(edit.source)
            old = self.wire(edit.source[0]).raw[obj.offset:obj.offset + obj.length]
            if edit.appended:
                source_row = self.groups[edit.source[0]][1]
                extra_types.extend(struct.pack("<H", self.type_table[source_row[9] + edit.source[1]]))
                if edit.resident_mesh:
                    check(obj.kind == "RegularSkinnedMeshResource" and obj.locators == 1
                          and edit.data.endswith(struct.pack("<BII", 50, 0, 0)),
                          "Invalid conversion to a resident skinned mesh")
                elif obj.locators:
                    first = source_row[13] + sum(x.locators for x in self.wire(edit.source[0]).objects[:edit.source[1]])
                    if edit.key in self.texture_streams:
                        stream = self.texture_streams[edit.key]
                        check(obj.locators == 1 and self.locators[first] == stream.stock_locator,
                              "Unexpected source texture locator")
                        extra_locators.extend(struct.pack("<Q", (stream.offset << 24) | stream.file_index))
                    else:
                        extra_locators.extend(self.locators[first:first + obj.locators].tobytes())
            elif old != edit.data:
                self.payload.add_stock(source_index, source_offset + cursor, raw[cursor:obj.offset])
                cursor = obj.offset + obj.length
            if edit.appended and cursor < stock[2]:
                self.payload.add_stock(source_index, source_offset + cursor, raw[cursor:])
                cursor = stock[2]
            if edit.appended or old != edit.data:
                self.payload.add_literal(edit.data)
            if edit.appended or edit.refs != obj.refs:
                encoded = b"".join(self.linked(ref, group, subs) for ref in edit.refs)
                if edit.appended:
                    appended_links.extend(encoded)
                else:
                    a, b = link_positions[obj.first_link], link_positions[obj.first_link + len(obj.refs)]
                    link_edits.set(a - stock[11], b - a, encoded)
            for sign, arrays in ((1, edit.arrays), (-1, [] if edit.appended else obj.arrays)):
                for item_hash, count, _ in arrays:
                    tid = self.hashes.index(item_hash)
                    alloc_counts[tid] += sign
                    alloc_lengths[tid] += sign * count
        self.payload.add_stock(source_index, source_offset + cursor, raw[cursor:])
        # The edited retail groups each use one unflagged span. Preserve that
        # layout and the correspondence between object order and input bytes.
        row[2] = self.payload.length - start_offset
        row[7] = self.append_table("span", SPAN.pack(len(self.files), row[2], start_offset))
        row[8] = 1
        if extra_types:
            types = self.type_table[stock[9]:stock[9] + stock[10]].tobytes() + extra_types
            row[9] = (len(self.type_table) + len(self.extra["type"]) // 2)
            self.extra["type"].extend(types)
            row[1] = row[10] = len(types) // 2
        if len(subs) != stock[4]:
            row[3] = self.append_table("subgroup", struct.pack(f"<{len(subs)}I", *subs))
            row[4] = len(subs)
        if extra_locators:
            locators = self.locators[stock[13]:stock[13] + stock[14]].tobytes() + extra_locators
            row[13] = self.append_table("locator", locators)
            row[14] = len(locators) // 8
        link_data = link_edits.build() + appended_links
        row[11] = len(self.links.source) + len(self.extra["links"])
        row[12] = len(link_data)
        self.extra["links"].extend(link_data)
        start, values = self.array_rows[group]
        allocations = {k: (a, n) for k, a, n in zip(values[1::3], values[2::3], values[3::3])}
        for k in alloc_counts:
            a, n = allocations.get(k, (0, 0))
            a, n = a + alloc_counts[k], n + alloc_lengths[k]
            check(n >= a >= 0 and bool(a) == bool(n), "Invalid native array allocation count")
            if a:
                allocations[k] = (a, n)
            else:
                allocations.pop(k, None)
        replacement = U32.pack(len(allocations)) + b"".join(struct.pack("<III", k, a, n) for k, (a, n) in allocations.items())
        if replacement != values.tobytes():
            self.graph.set(self.tables["array"][0] + 4 + 4 * start, values.nbytes, replacement)
            self.array_delta += len(replacement) - values.nbytes
        self.graph.set(self.tables["group"][0] + 4 + group_index * GROUP.size, GROUP.size, GROUP.pack(*row))
        return subs

    def write(self, destination):
        cache_folder = "pws15"
        streams = list(self.texture_streams.values())
        check({s.source for s in streams} == {(837, 0), (3441, 179)} and len(streams) == 2,
              "Missing or duplicate variant texture set")
        destination.mkdir(parents=True, exist_ok=True)
        self.array_delta = 0
        deps = {g:list(self.subgroups[r[3]:r[3]+r[4]]) for g, (_, r) in self.groups.items()}
        for group, entries in self.changed.items():
            deps[group] = self.build_group(group, entries)
        visited, visiting = set(), set()
        def visit(g):
            if g in visited: return
            check(g not in visiting, f"Cyclic group dependency at {g}")
            visiting.add(g)
            for child in deps[g]: visit(child)
            visiting.remove(g)
            visited.add(g)
        for group in self.changed: visit(group)
        if self.array_delta:
            start, count, stride, _ = self.tables["array"]
            self.graph.set(start, 4, U32.pack(count + self.array_delta // stride))
        for name in ("type", "locator", "span", "subgroup"):
            added = self.extra[name]
            if not added: continue
            start, count, stride, end = self.tables[name]
            self.graph.set(start, 4, U32.pack(count + len(added) // stride))
            if name == "type":
                total = len(self.type_table) + len(added) // 2
                self.graph.set(start + 12, 8, struct.pack("<II", total, total))
            self.graph.set(end, 0, added)
        self.links.set(len(self.links.source), 0, self.extra["links"])
        self.graph.set(self.link_fields + 8, 4, U32.pack(len(self.links.source) + len(self.extra["links"])))
        link_file, = struct.unpack_from("<Q", self.data, self.link_fields)
        begin, end = self.file_locations[link_file]
        check(self.files[link_file] == "cache:package/streaming_links.stream", "Unexpected source link table")
        self.graph.set(begin, end - begin, string_bytes(f"cache:package/{cache_folder}/links.stream"))
        added_files = ["package.00.00.core", *(s.pack_name for s in streams)]
        file_count = U32.pack(len(self.files) + len(added_files))
        self.graph.set(self.files_offset, 4, file_count)
        self.graph.set(self.files_end, 0, b"".join(string_bytes(f"cache:package/{cache_folder}/{f}") for f in added_files))
        for start, end, rows in self.pack_tables:
            self.graph.set(start, 4, file_count)
            self.graph.set(end, 0, U32.pack(0) + b"".join(rows[s.stock_file] for s in streams))
        size = len(self.graph.build())
        self.graph.set(8, 4, U32.pack(size - 16))
        self.graph.write(destination / "graph.pws")
        self.links.write(destination / "links.pws")
        self.payload.write(destination / "payload.pwr")
        for stream in streams:
            stream.write(destination / stream.asset_name)
