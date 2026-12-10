"""Write a channel-40 DSAR using the Snapmaw atlas's retail block layout."""
from hashlib import sha256
from struct import pack

from graph import BLOCK_LIMIT, DSAR_BLOCK, DSAR_HEADER, check, lz4_literal


class StockTextureStream:
    def __init__(self, archive, source):
        self.source = source
        owner = archive.source(source)
        check(source == (837, 0) and owner.kind == "TextureSet" and owner.locators == 1,
              "Expected the stock Snapmaw atlas stream owner")
        group, index = source
        row = archive.groups[group][1]
        locator_index = row[13] + sum(obj.locators for obj in archive.wire(group).objects[:index])
        self.stock_locator = archive.locators[locator_index]
        self.stock_file = self.stock_locator & 0xffffff
        self.stock_offset = self.stock_locator >> 24
        filename = archive.files[self.stock_file]
        check(filename == "cache:package/package.40.16.core.stream"
              and [rows[self.stock_file] for _, _, rows in archive.pack_tables] ==
                  [pack("<I", 0), pack("<Ii", 1, 4)], "Unexpected native texture pack registration")
        self.path = archive.payload.package / filename.removeprefix("cache:package/")
        self.original = (archive.wire_dir / "snapmaw_gullet_stream.bin").read_bytes()
        check(len(self.original) == 5_586_944 and sha256(self.original).hexdigest() ==
              "69f7de38daa07f1ba943b8d56d6d0b71a6eb03e21da9a160c3eb834bc0de2605",
              "Unexpected stock interleaved gullet stream")
        self.painted = None
        # Every retail texture stream pack reserves the first 256 KiB of its
        # logical contents. Preserve the physical prefix block byte-for-byte.
        self.offset = BLOCK_LIMIT

    def replace(self, pixels):
        check(len(pixels) == len(self.original) and pixels != self.original, "Invalid recolored texture stream")
        self.painted = bytes(pixels)

    def write(self, destination):
        check(self.painted is not None, "Missing recolor in native texture stream")
        with self.path.open("rb") as stock:
            header = stock.read(DSAR_HEADER.size)
            magic, version, count, first_disk, length = DSAR_HEADER.unpack(header)
            end = self.stock_offset + len(self.original)
            check(magic == b"DSAR" and version == 0x10003 and first_disk == (count + 1) * 32 and
                  header[24:] == b"PADDING*" and end <= length, "Unexpected retail texture DSAR")
            records = list(DSAR_BLOCK.iter_unpack(stock.read(count * DSAR_BLOCK.size)))
            prefix = records[0]
            frames = [record for record in records if self.stock_offset <= record[0] < end]
            check(prefix[0] == 0 and prefix[2] == self.offset and prefix[3] == 1039 and prefix[4] == 3
                  and frames and frames[0][0] == self.stock_offset and frames[0][1] % 65536 == 0,
                  "Unexpected texture pack prefix or first mip block")
            native_frames = [prefix, *frames]
            header_size = DSAR_HEADER.size + len(native_frames) * DSAR_BLOCK.size
            data = bytearray(header_size)
            data[:32] = DSAR_HEADER.pack(magic, version, len(native_frames), header_size, self.offset + len(self.original))
            data[24:32] = header[24:]
            raw_offset = 0
            for i, (position, disk, raw_size, stored_size, codec) in enumerate(native_frames):
                check(0 < raw_size <= BLOCK_LIMIT and stored_size > 0 and codec == 3 and disk % 16 == 0,
                      "Invalid retail texture stream block")
                stock.seek(disk)
                stored = stock.read(stored_size)
                check(len(stored) == stored_size, "Truncated retail texture stream")
                if i:
                    start = position - self.stock_offset
                    check(start + self.offset == raw_offset, "Gap in native texture mip blocks")
                    block = self.painted[start:start + raw_size]
                    check(len(block) == raw_size, "Short painted mip block")
                    if block != self.original[start:start + raw_size]:
                        stored = lz4_literal(block)
                # Preserve the retail 64-KiB boundary for independently read
                # large mip regions; ordinary continuation blocks use 16 bytes.
                alignment = 65536 if i and disk % 65536 == 0 else 16
                data.extend(bytes(-len(data) % alignment))
                descriptor = DSAR_BLOCK.pack(raw_offset, len(data), raw_size, len(stored), 3)
                table_offset = DSAR_HEADER.size + i * DSAR_BLOCK.size
                data[table_offset:table_offset + DSAR_BLOCK.size] = descriptor[:25] + b"\x55" * 7
                data.extend(stored)
                raw_offset += raw_size
            check(raw_offset == self.offset + len(self.painted), "Incomplete private texture pack")
        destination.write_bytes(data)
