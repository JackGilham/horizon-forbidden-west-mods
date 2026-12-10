"""Reassemble a stock pixel shader with the DirectX Shader Compiler on Windows."""

import ctypes
import struct
import uuid
from contextlib import ExitStack
from pathlib import Path


_POINTER = ctypes.c_void_p
_U32 = ctypes.c_uint32
_HRESULT = ctypes.c_int32
_OUT = ctypes.POINTER(_POINTER)
_COMPILER = ("73e22d93-e6ce-47f3-b5bf-f0664f39c1b0", "228b4687-5a6a-4730-900c-9702b2203f54")
_LIBRARY = ("6245d6af-66e0-48fd-80b4-4d271796748c", "e5204dc7-d18c-4c3c-bdfb-851673980fe7")
_ASSEMBLER = ("d728db68-f903-4f80-94cd-dccf76ec7151", "091f7a26-1c1f-4948-904b-e6e3a8a771d5")
_VALIDATOR = ("8ca3e215-f728-4cf3-8cdd-88af917587a1", "a6e82bd2-1fd7-4826-9811-2857e797f49a")
_RESULT = "58346cda-dde7-4497-9461-6f87af5e0659"
_INTERFACE_PARTS = (b"ISG1", b"OSG1", b"PSV0", b"SFI0")


class _Buffer(ctypes.Structure):
    _fields_ = [("data", _POINTER), ("size", ctypes.c_size_t), ("encoding", _U32)]


def _parts(data):
    if len(data) < 32 or data[:4] != b"DXBC":
        raise ValueError("Missing DXBC container")
    version, size, count = struct.unpack_from("<III", data, 20)
    if version != 1 or size != len(data) or count > (size - 32) // 4:
        raise ValueError("Invalid DXBC container header")
    offsets = struct.unpack_from(f"<{count}I", data, 32)
    parts = {}
    last_end = 32 + 4 * count
    for offset in offsets:
        if offset < last_end or offset % 4 or offset + 8 > size:
            raise ValueError("Invalid DXBC part offset")
        tag, length = struct.unpack_from("<4sI", data, offset)
        last_end = offset + 8 + length
        if last_end > size or tag in parts:
            raise ValueError("Invalid DXBC part")
        parts[tag] = data[offset + 8 : last_end]
    return parts


def _without_statistics(parts):
    # DXC adds a second, reflection-only copy of the module. Stock omits it.
    chunks = []
    offsets = []
    count = len(parts) - int(b"STAT" in parts)
    size = 32 + 4 * count
    for tag, payload in parts.items():
        if tag == b"STAT":
            continue
        offsets.append(size)
        chunk = struct.pack("<4sI", tag, len(payload)) + payload
        chunk += bytes(-len(chunk) % 4)
        chunks.append(chunk)
        size += len(chunk)
    return b"DXBC" + bytes(16) + struct.pack(f"<III{count}I", 1, size, count, *offsets) + b"".join(chunks)


def _guid(text):
    return (ctypes.c_ubyte * 16).from_buffer_copy(uuid.UUID(text).bytes_le)


def _check(status):
    if status < 0:
        raise RuntimeError(f"DirectX Shader Compiler returned HRESULT 0x{status & 0xffffffff:08x}")


def _method(obj, slot, result, *args):
    vtable = ctypes.cast(obj, ctypes.POINTER(ctypes.POINTER(_POINTER))).contents
    return ctypes.WINFUNCTYPE(result, _POINTER, *args)(vtable[slot])


def _own(stack, obj):
    if obj:
        stack.callback(_method(obj, 2, _U32), obj)  # IUnknown::Release
    return obj


def _create(stack, dll, ids):
    factory = dll.DxcCreateInstance
    factory.argtypes = [_POINTER, _POINTER, _OUT]
    factory.restype = _HRESULT
    obj = _POINTER()
    _check(factory(_guid(ids[0]), _guid(ids[1]), ctypes.byref(obj)))
    return _own(stack, obj)


def _bytes(blob):
    address = _method(blob, 3, _POINTER)(blob)
    size = _method(blob, 4, ctypes.c_size_t)(blob)
    return ctypes.string_at(address, size)


def _result(stack, operation):
    _own(stack, operation)
    status = _HRESULT()
    _check(_method(operation, 3, _HRESULT, ctypes.POINTER(_HRESULT))(operation, ctypes.byref(status)))
    errors = _POINTER()
    _check(_method(operation, 5, _HRESULT, _OUT)(operation, ctypes.byref(errors)))
    _own(stack, errors)
    diagnostics = _bytes(errors).rstrip(b"\0").decode("utf-8", "replace").strip() if errors else ""
    if diagnostics:
        raise RuntimeError(diagnostics)
    _check(status.value)
    result = _POINTER()
    _check(_method(operation, 4, _HRESULT, _OUT)(operation, ctypes.byref(result)))
    return _own(stack, result)


def _blob(stack, library, data, encoding=0):
    # CreateBlobWithEncodingOnHeapCopy gives the validator a private mutable copy.
    blob = _POINTER()
    copy = _method(library, 7, _HRESULT, _POINTER, _U32, _U32, _OUT)
    _check(copy(library, data, len(data), encoding, ctypes.byref(blob)))
    return _own(stack, blob)


def disassemble(stock: bytes, compiler: Path) -> str:
    """Return DXC's LLVM text, suitable for a narrowly edited reassembly."""
    with ExitStack() as stack:
        dll = ctypes.WinDLL(str(Path(compiler).resolve(strict=True)))
        instance = _create(stack, dll, _COMPILER)
        mem = ctypes.create_string_buffer(stock)
        buf = _Buffer(ctypes.cast(mem, _POINTER), len(stock), 0)
        out = _POINTER()
        dis = _method(instance, 4, _HRESULT, ctypes.POINTER(_Buffer), _POINTER, _OUT)
        _check(dis(instance, ctypes.byref(buf), _guid(_RESULT), ctypes.byref(out)))
        return _bytes(_result(stack, out)).rstrip(b"\0").decode("utf-8")


def rebuild_pixel_shader(stock: bytes, modified_ir: str, compiler: Path, validator: Path) -> bytes:
    """Assemble the change, check the stock pipeline interface and sign it for retail Direct3D."""
    original = _parts(stock)
    with ExitStack() as stack:
        dll = ctypes.WinDLL(str(Path(compiler).resolve(strict=True)))
        signer_dll = ctypes.WinDLL(str(Path(validator).resolve(strict=True)))
        library = _create(stack, dll, _LIBRARY)
        assembler = _create(stack, dll, _ASSEMBLER)
        signer = _create(stack, signer_dll, _VALIDATOR)
        source = _blob(stack, library, modified_ir.encode("utf-8"), 65001)
        out = _POINTER()
        _check(_method(assembler, 3, _HRESULT, _POINTER, _OUT)(assembler, source, ctypes.byref(out)))
        rebuilt = _parts(_bytes(_result(stack, out)))
        if any(tag not in original or original[tag] != rebuilt.get(tag) for tag in _INTERFACE_PARTS):
            raise ValueError("Reassembled shader changes the stock graphics pipeline interface")
        if set(rebuilt) - {b"STAT"} != set(original) - {b"ILDN"}:
            raise ValueError("Unexpected DXBC container parts for the stock shader")
        if original[b"DXIL"][:4] != rebuilt[b"DXIL"][:4] or rebuilt[b"DXIL"][2:4] != b"\x00\x00":
            raise ValueError("Reassembled shader has a different pixel shader model")
        unsigned = _without_statistics(rebuilt)
        shader = _blob(stack, library, unsigned)
        out = _POINTER()
        validate = _method(signer, 3, _HRESULT, _POINTER, _U32, _OUT)
        _check(validate(signer, shader, 1, ctypes.byref(out)))  # DxcValidatorFlags_InPlaceEdit
        result = _result(stack, out)
        signed = _bytes(result if result else shader)
        if signed[20:] != unsigned[20:] or signed[:4] != b"DXBC" or not any(signed[4:20]):
            raise ValueError("Validator did not produce a retail-signed DXIL container")
        return signed
