/* The Focus scan mesh has two pixel programs that emit red warning particles.
   The replacement changes only that emission at covered coastal rock positions. */
#include "WarningDelta.h"

typedef struct {
    BYTE uuid[16], stock_key[16], stock_digest[32];
    DWORD packet_size, pixel_offset, old_size, new_size, new_crc;
    const BYTE *delta;
    size_t delta_size;
} WarningProgram;

static const WarningProgram warning_programs[] = {
    {{0xdb,0xa8,0x3f,0x15,0xb2,0x11,0x38,0xc0,0x80,0xe7,0xd5,0xbe,0xf6,0x71,0x60,0x77},
     {0xb6,0x5f,0xcf,0x6c,0xfb,0x97,0x6b,0xc5,0x1f,0x98,0xda,0xf7,0xf9,0xd3,0x5a,0x84},
     {0x2f,0x07,0x53,0xac,0x76,0xc6,0x84,0x71,0xd5,0x05,0x13,0x2f,0xa6,0x82,0x9d,0x60,0xdc,0x26,0x72,0xc4,0x3c,0xca,0x95,0x3f,0x47,0xd4,0x8d,0x17,0xc5,0x4c,0x48,0x80},
     18088, 4148, NEGATIVE_REGULAR_OLD_SIZE, NEGATIVE_REGULAR_NEW_SIZE, NEGATIVE_REGULAR_NEW_CRC,
     negative_delta_regular, sizeof negative_delta_regular},
    {{0x88,0xec,0xd2,0xe1,0x34,0xf0,0x34,0x07,0x9a,0x3e,0x9e,0xd0,0xb0,0x1d,0x97,0x0f},
     {0xb8,0xa9,0x0b,0xdb,0xbb,0x02,0xa1,0x09,0x22,0x99,0xbd,0x02,0xab,0xaf,0x6a,0xea},
     {0xbd,0xe4,0x9f,0xd2,0xb7,0x9d,0x1f,0x33,0xc5,0xd9,0xce,0x36,0x61,0x4b,0x97,0x6f,0x3b,0x32,0x29,0x62,0x0c,0x9b,0x53,0xd1,0x5c,0x49,0xc1,0xb3,0x94,0x20,0x9d,0x3e},
     22276, 6744, NEGATIVE_INSTANCED_OLD_SIZE, NEGATIVE_INSTANCED_NEW_SIZE, NEGATIVE_INSTANCED_NEW_CRC,
     negative_delta_instanced, sizeof negative_delta_instanced}
};

static DWORD packet_word(const BYTE *p)
{
    DWORD value;
    memcpy(&value, p, sizeof value);
    return value;
}

static BOOL expand_pixel(const WarningProgram *p, const BYTE *stock, BYTE *pixel)
{
    size_t in = 0, out = 0;
    while (p->delta_size - in >= 4) {
        DWORD command = packet_word(p->delta + in);
        DWORD count = command & 0x7fffffffU;
        in += 4;
        if (!count || count > p->new_size - out) return FALSE;
        if (command & 0x80000000U) {
            if (p->delta_size - in < 4) return FALSE;
            DWORD pos = packet_word(p->delta + in);
            in += 4;
            if (pos > p->old_size || count > p->old_size - pos) return FALSE;
            memcpy(pixel + out, stock + pos, count);
        } else {
            if (count > p->delta_size - in) return FALSE;
            memcpy(pixel + out, p->delta + in, count);
            in += count;
        }
        out += count;
    }
    return in == p->delta_size && out == p->new_size;
}

static DWORD shader_crc32(const BYTE *bytes, DWORD size)
{
    DWORD crc = ~0u;
    for (DWORD i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((0u - (crc & 1u)) & 0xedb88320u);
    }
    return ~crc;
}

static BOOL shader_digest(const wchar_t *algorithm, const BYTE *data, DWORD size, BYTE *output, DWORD length)
{
    DWORD got = length;
    return CryptHashCertificate2(algorithm, 0, NULL, data, size, output, &got) && got == length;
}

/* Preserve the stock vertex program, root signature and all binding metadata.
   Give both the changed pixel program and the combined packet new cache identities. */
static BOOL revise_warning_packet(const WarningProgram *p, const BYTE *stock, BYTE *next, BYTE key[32])
{
    BYTE digest[32];
    if (!shader_digest(L"SHA256", stock, p->packet_size, digest, sizeof digest) ||
        memcmp(digest, p->stock_digest, sizeof digest)) return FALSE;
    DWORD off = p->pixel_offset, total = p->packet_size - p->old_size + p->new_size;
    if (packet_word(stock + off - 4) != p->old_size || !expand_pixel(p, stock + off, next + off) ||
        shader_crc32(next + off, p->new_size) != p->new_crc) return FALSE;
    memcpy(next, stock, off);
    memcpy(next + off + p->new_size, stock + off + p->old_size, p->packet_size - off - p->old_size);
    memcpy(next + off - 4, &p->new_size, sizeof p->new_size);
    return shader_digest(L"SHA1", next + off, p->new_size, next + off - 24, 20) &&
           shader_digest(L"SHA256", next, total, key, 32);
}

typedef struct {
    const void *const *ops;
    DWORD flags, endian, mode, reserved;
    const BYTE *begin, *cursor, *end;
} ShaderMemoryStream;
_Static_assert(offsetof(ShaderMemoryStream, cursor) == 0x20, "Steam fixed-size stream layout");

typedef void *(*LoadShader)(void *, void *, const BYTE *, DWORD, uintptr_t, uintptr_t, const BYTE *);
static LoadShader load_shader;
static const void *const *message_stream_ops, *const *memory_stream_ops;

static void *read_warning_shader(void *context, void *stream, const BYTE *key, DWORD size,
                                 uintptr_t arg5, uintptr_t arg6, const BYTE *uuid)
{
    const WarningProgram *p = NULL;
    for (size_t i = 0; i < ARRAYSIZE(warning_programs); ++i) {
        const WarningProgram *candidate = &warning_programs[i];
        if (size == candidate->packet_size && key && uuid &&
            !memcmp(key, candidate->stock_key, 16) && !memcmp(uuid, candidate->uuid, 16)) {
            p = candidate;
            break;
        }
    }
    if (!p || !stream)
        return load_shader(context, stream, key, size, arg5, arg6, uuid);

    const void *const *ops = *(const void *const **)stream;
    uintptr_t cur = 0, end = 0;
    uint64_t remaining = 0;
    if (ops == message_stream_ops) {
        /* The group's current chunk and byte count after it. Stock read and
           skip refill chunks synchronously, even when this packet spans two. */
        BYTE *reader = *(BYTE **)((BYTE *)stream + 0x18);
        if (reader) {
            cur = *(uintptr_t *)(reader + 0x38);
            end = *(uintptr_t *)(reader + 0x40);
            remaining = *(uint64_t *)(reader + 0x28);
        }
    } else if (ops == memory_stream_ops && ((ShaderMemoryStream *)stream)->mode == 2) {
        cur = (uintptr_t)((ShaderMemoryStream *)stream)->cursor;
        end = (uintptr_t)((ShaderMemoryStream *)stream)->end;
    }
    if (!cur || end < cur || (size > end - cur && remaining < size - (end - cur))) {
        write_mod_status("Coastal red warning shader source could not be inspected.\r\n", TRUE);
        return load_shader(context, stream, key, size, arg5, arg6, uuid);
    }
    DWORD updated = size - p->old_size + p->new_size;
    BYTE *buffers = HeapAlloc(GetProcessHeap(), 0, (size_t)size + updated);
    if (!buffers) return load_shader(context, stream, key, size, arg5, arg6, uuid);
    BYTE *next = buffers + size, digest[32];
    const BYTE *stock = (const BYTE *)cur;
    BOOL contiguous = size <= end - cur;
    if (!contiguous) {
        /* This verified Steam reader fills the entire count and returns true.
           The length check above and both allocations precede consumption. */
        typedef BOOLEAN (*ReadBytes)(void *, void *, size_t);
        ((ReadBytes)ops[3])(stream, buffers, size);
        stock = buffers;
    }
    BOOL changed = revise_warning_packet(p, stock, next, digest);
    if (contiguous) {
        if (!changed) {
            HeapFree(GetProcessHeap(), 0, buffers);
            write_mod_status("Coastal red warning shader source differed from stock.\r\n", TRUE);
            return load_shader(context, stream, key, size, arg5, arg6, uuid);
        }
        memcpy(buffers, stock, size);
        typedef BOOLEAN (*SkipBytes)(void *, int);
        ((SkipBytes)ops[4])(stream, (int)size);
    }
    const BYTE *body = changed ? next : stock;
    DWORD body_size = changed ? updated : size;
    ShaderMemoryStream replay = {.ops = memory_stream_ops, .mode = 2,
                                 .begin = body, .cursor = body, .end = body + body_size};
    void *result = load_shader(context, &replay, changed ? digest : key, body_size, arg5, arg6, uuid);
    if (changed && !result) {
        replay = (ShaderMemoryStream){.ops = memory_stream_ops, .mode = 2,
                                      .begin = buffers, .cursor = buffers, .end = buffers + size};
        result = load_shader(context, &replay, key, size, arg5, arg6, uuid);
        changed = FALSE;
    }
    HeapFree(GetProcessHeap(), 0, buffers);
    if (changed && result)
        write_mod_status(p == warning_programs ? "Loaded the regular coastal red warning mask.\r\n" :
                                                "Loaded the instanced coastal red warning mask.\r\n", TRUE);
    else
        write_mod_status("Coastal red warning shader did not match or load.\r\n", TRUE);
    return result;
}

static BOOL start_warning_filter(BYTE *game)
{
    BYTE *entry = game + 0x179ba0;
    message_stream_ops = (const void *const *)(game + 0x1827850);
    memory_stream_ops = (const void *const *)(game + 0x1795f10);
    return message_stream_ops[3] == game + 0x2d73e0 && message_stream_ops[4] == game + 0x2d7440 &&
           memory_stream_ops[3] == game + 0xf3130 && memory_stream_ops[4] == game + 0xf31a0 &&
           !memcmp(game + 0x5aab83, "\xe8\x18\xf0\xbc\xff", 5) &&
           !memcmp(entry, "\x48\x89\x4c\x24\x08\x53\x55\x56\x57\x41\x54", 11) &&
           MH_CreateHook(entry, read_warning_shader, (void **)&load_shader) == MH_OK &&
           MH_EnableHook(entry) == MH_OK;
}
