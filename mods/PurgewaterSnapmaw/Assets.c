#include "Assets.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wincrypt.h>

enum { PATH_CHARS = 4096, HEADER_BYTES = 80, RECIPE_HEADER = 44, COPY_BUFFER = 64 * 1024 };
typedef struct { HANDLE file; const BYTE *data; DWORD size; } Mapping;
typedef struct { const BYTE *data; DWORD size; } Bytes;
typedef struct { DWORD index; const wchar_t *name; HANDLE file; LARGE_INTEGER size; } Pack;

static BOOL join(wchar_t path[PATH_CHARS], const wchar_t *dir, const wchar_t *name)
{
    return swprintf(path, PATH_CHARS, L"%ls\\%ls", dir, name) > 0;
}

static BOOL map_read(const wchar_t *path, Mapping *view)
{
    memset(view, 0, sizeof *view);
    view->file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                             NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (view->file == INVALID_HANDLE_VALUE) return FALSE;
    LARGE_INTEGER size;
    if (GetFileSizeEx(view->file, &size) && size.QuadPart > 0 && size.QuadPart <= MAXDWORD) {
        view->size = size.LowPart;
        HANDLE mapping = CreateFileMappingW(view->file, NULL, PAGE_READONLY, 0, 0, NULL);
        if (mapping) {
            view->data = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
            CloseHandle(mapping);
        }
    }
    if (view->data) return TRUE;
    CloseHandle(view->file);
    view->file = INVALID_HANDLE_VALUE;
    return FALSE;
}

static void unmap(Mapping *view)
{
    UnmapViewOfFile(view->data);
    CloseHandle(view->file);
}

static BOOL matches(Bytes b, const BYTE expected[32])
{
    BYTE actual[32];
    DWORD bytes = sizeof actual;
    return CryptHashCertificate2(L"SHA256", 0, NULL, b.data, b.size, actual, &bytes) &&
           bytes == sizeof actual && !memcmp(actual, expected, sizeof actual);
}

/* 1 = our exact output, 0 = absent, -1 = conflict or unreadable. */
static int existing(const wchar_t *path, DWORD size, const BYTE expected[32])
{
    DWORD attr = GetFileAttributesW(path);
    if (attr == INVALID_FILE_ATTRIBUTES) return GetLastError() == ERROR_FILE_NOT_FOUND ? 0 : -1;
    if (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) return -1;
    Mapping m;
    if (!map_read(path, &m)) return -1;
    BOOL ok = m.size == size && matches((Bytes){m.data, m.size}, expected);
    unmap(&m);
    return ok ? 1 : -1;
}

static HANDLE create_temp(const wchar_t *path, wchar_t temp[PATH_CHARS])
{
    if (swprintf(temp, PATH_CHARS, L"%ls.%lu.%llu.tmp", path, GetCurrentProcessId(), GetTickCount64()) <= 0)
        return INVALID_HANDLE_VALUE;
    return CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
}

static BOOL finish_temp(HANDLE file, const wchar_t *temp, const wchar_t *path, BOOL ok, DWORD size, const BYTE expected[32])
{
    if (ok) ok = FlushFileBuffers(file);
    CloseHandle(file);
    if (ok) ok = existing(temp, size, expected) == 1;
    if (ok && MoveFileExW(temp, path, MOVEFILE_WRITE_THROUGH)) return TRUE;
    DeleteFileW(temp);
    return ok && existing(path, size, expected) == 1;
}

static BOOL write_bytes(HANDLE file, const BYTE *data, DWORD length)
{
    DWORD written;
    return WriteFile(file, data, length, &written, NULL) && written == length;
}

static BOOL publish(const wchar_t *path, Bytes b, const BYTE expected[32])
{
    wchar_t temp[PATH_CHARS];
    HANDLE file = create_temp(path, temp);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    return finish_temp(file, temp, path, write_bytes(file, b.data, b.size), b.size, expected);
}

static DWORD u32(const BYTE *p)
{
    DWORD result;
    memcpy(&result, p, sizeof result);
    return result;
}

static BOOL copy_range(Pack *pack, const wchar_t *stock, DWORD offset, DWORD length, HANDLE output, BYTE *buffer)
{
    if (pack->file == INVALID_HANDLE_VALUE) {
        wchar_t path[PATH_CHARS];
        if (!join(path, stock, pack->name)) return FALSE;
        pack->file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                                 FILE_ATTRIBUTE_NORMAL, NULL);
        if (pack->file == INVALID_HANDLE_VALUE || !GetFileSizeEx(pack->file, &pack->size)) return FALSE;
    }
    LARGE_INTEGER start;
    start.QuadPart = offset;
    if ((LONGLONG)offset + length > pack->size.QuadPart || !SetFilePointerEx(pack->file, start, NULL, FILE_BEGIN))
        return FALSE;
    while (length) {
        DWORD chunk = length < COPY_BUFFER ? length : COPY_BUFFER;
        DWORD read;
        if (!ReadFile(pack->file, buffer, chunk, &read, NULL) || read != chunk || !write_bytes(output, buffer, chunk))
            return FALSE;
        length -= chunk;
    }
    return TRUE;
}

static BOOL write_recipe(Bytes recipe, const wchar_t *stock, HANDLE output, BYTE *buffer)
{
    Pack packs[] = {
        {0, L"package.00.00.core", INVALID_HANDLE_VALUE, {0}},
        {1, L"package.00.01.core", INVALID_HANDLE_VALUE, {0}},
        {11, L"package.00.11.core", INVALID_HANDLE_VALUE, {0}}
    };
    DWORD at = RECIPE_HEADER, used = 0, size = u32(recipe.data + 4);
    DWORD count = u32(recipe.data + 8);
    BOOL ok = TRUE;
    for (DWORD i = 0; i < count; ++i) {
        if (recipe.size - at < 12) { ok = FALSE; break; }
        DWORD source = u32(recipe.data + at), offset = u32(recipe.data + at + 4), length = u32(recipe.data + at + 8);
        at += 12;
        if (!length || length > size - used) { ok = FALSE; break; }
        if (source == MAXDWORD) {
            ok = offset == 0 && length <= recipe.size - at && write_bytes(output, recipe.data + at, length);
            if (ok) at += length;
        } else {
            size_t slot = 0;
            while (slot < ARRAYSIZE(packs) && packs[slot].index != source) ++slot;
            ok = slot < ARRAYSIZE(packs) && copy_range(&packs[slot], stock, offset, length, output, buffer);
        }
        if (!ok) break;
        used += length;
    }
    for (size_t i = 0; i < ARRAYSIZE(packs); ++i)
        if (packs[i].file != INVALID_HANDLE_VALUE) CloseHandle(packs[i].file);
    return ok && used == size && at == recipe.size;
}

static BOOL install_archive(Bytes recipe, const wchar_t *stock, const wchar_t *target)
{
    if (!recipe.data || recipe.size < RECIPE_HEADER || memcmp(recipe.data, "PWR1", 4)) return FALSE;
    DWORD size = u32(recipe.data + 4), count = u32(recipe.data + 8);
    if (!size || !count || count > (recipe.size - RECIPE_HEADER) / 12) return FALSE;
    const BYTE *digest = recipe.data + 12;
    int state = existing(target, size, digest);
    if (state != 0) return state == 1;

    wchar_t temp[PATH_CHARS];
    HANDLE file = create_temp(target, temp);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    BYTE *buffer = HeapAlloc(GetProcessHeap(), 0, COPY_BUFFER);
    BOOL ok = buffer && write_recipe(recipe, stock, file, buffer);
    if (buffer) HeapFree(GetProcessHeap(), 0, buffer);
    return finish_temp(file, temp, target, ok, size, digest);
}

static BOOL apply(Bytes patch, const Mapping *source, BYTE *output, DWORD size)
{
    DWORD at = HEADER_BYTES, used = 0, count = u32(patch.data + 12);
    for (DWORD i = 0; i < count; ++i) {
        if (patch.size - at < 8) return FALSE;
        DWORD offset = u32(patch.data + at), length = u32(patch.data + at + 4);
        at += 8;
        if (!length || length > size - used) return FALSE;
        if (offset == MAXDWORD) {
            if (length > patch.size - at) return FALSE;
            memcpy(output + used, patch.data + at, length);
            at += length;
        } else {
            if (offset > source->size || length > source->size - offset) return FALSE;
            memcpy(output + used, source->data + offset, length);
        }
        used += length;
    }
    return used == size && at == patch.size;
}

static BOOL install_index(Bytes patch, const wchar_t *source_path, const wchar_t *target)
{
    if (patch.size < HEADER_BYTES || memcmp(patch.data, "PWS1", 4)) return FALSE;
    DWORD size = u32(patch.data + 8);
    if (!size || size > 256 * 1024 * 1024) return FALSE;
    Mapping source;
    if (!map_read(source_path, &source)) return FALSE;
    BOOL ok = source.size == u32(patch.data + 4) && matches((Bytes){source.data, source.size}, patch.data + 16);
    if (!ok) pws_log("Stock index missing or SHA-256 differs. Keeping the stock graph.");
    if (ok) {
        int state = existing(target, size, patch.data + 48);
        ok = state == 1;
        if (state == 0) {
            BYTE *output = VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (output) {
                ok = apply(patch, &source, output, size) && publish(target, (Bytes){output, size}, patch.data + 48);
                VirtualFree(output, 0, MEM_RELEASE);
            }
        }
    }
    unmap(&source);
    return ok;
}

static Bytes resource(HMODULE module, WORD id)
{
    HRSRC item = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    if (!item) return (Bytes){0};
    HGLOBAL blob = LoadResource(module, item);
    return (Bytes){blob ? LockResource(blob) : NULL, blob ? SizeofResource(module, item) : 0};
}

BOOL pws_prepare(HMODULE resources, const wchar_t *stock, const wchar_t *private_dir)
{
    if (!CreateDirectoryW(private_dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
    DWORD attr = GetFileAttributesW(private_dir);
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY) || (attr & FILE_ATTRIBUTE_REPARSE_POINT)) return FALSE;
    const wchar_t *original[] = {L"streaming_links.stream", L"streaming_graph.core"};
    const wchar_t *overlay[] = {L"links.stream", L"field_graph.core"};
    const WORD ids[] = {202, 201};
    wchar_t source[PATH_CHARS], target[PATH_CHARS];
    Bytes payload = resource(resources, 203);
    if (!join(target, private_dir, L"package.00.00.core") || !install_archive(payload, stock, target)) {
        pws_log("Private machine archive unavailable. Stock ranges or the private output differ from this build.");
        return FALSE;
    }
    const wchar_t *streams[] = {PWS_WIDEN(PWS_SNAPMAW_STREAM), PWS_WIDEN(PWS_WIDEMAW_STREAM)};
    for (size_t i = 0; i < ARRAYSIZE(streams); ++i) {
        if (!join(target, private_dir, streams[i]) || !install_archive(resource(resources, (WORD)(204 + i)), stock, target)) {
            pws_log("Private texture stream %ls unavailable or differs from this build.", streams[i]);
            return FALSE;
        }
    }
    for (size_t i = 0; i < ARRAYSIZE(ids); ++i) {
        Bytes patch = resource(resources, ids[i]);
        if (!patch.data || !join(source, stock, original[i]) || !join(target, private_dir, overlay[i]) ||
            !install_index(patch, source, target)) {
            pws_log("Private %ls is unavailable or differs from this build.", overlay[i]);
            return FALSE;
        }
    }
    return TRUE;
}
