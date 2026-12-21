"""Compile ExiZz's English-over-French pair for the private Native Loader build."""
from hashlib import sha256
import json
from struct import Struct
from uuid import UUID
from zipfile import ZipFile

MEMBER = "Primary/EN_English/localization.json"
EXPECTED_SHA256 = "28c24d38b17bfcd2006231430660f9101d9f116577bb6fa1cb0a48c802c6fa1a"
HEADER = Struct("<4sI")
ENTRY = Struct("<16sII")


def compile_pair(path):
    # Every secondary has the same English path. Check the selected file, even
    # when Vortex renamed the archive. Never extract or load the proxy DLL.
    with ZipFile(path) as archive:
        members = [item for item in archive.infolist() if item.filename == MEMBER]
        if len(members) != 1 or members[0].file_size != 8_844_043:
            raise ValueError("Expected one English file from UDS v1.0 French Secondary")
        raw = archive.read(members[0])
    if sha256(raw).hexdigest() != EXPECTED_SHA256:
        raise ValueError("UDS English-primary / French-secondary text digest mismatch")

    # The pack spells the first three GUID fields as little-endian integers.
    # Sort by the game's 16 in-memory bytes for direct lookup during streaming.
    rows = sorted((UUID(key).bytes_le, value.encode("utf-8"))
                  for key, value in json.loads(raw, object_pairs_hook=list))
    index = bytearray(HEADER.pack(b"UDS1", len(rows)))
    start = HEADER.size + ENTRY.size * len(rows)
    strings = bytearray()
    previous = None
    for key, text in rows:
        if key == previous or not 0 < len(text) <= 65535 or b"\0" in text:
            raise ValueError("Invalid or duplicate localized text")
        index.extend(ENTRY.pack(key, start + len(strings), len(text)))
        strings.extend(text)
        previous = key
    return index + strings
