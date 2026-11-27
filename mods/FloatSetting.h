#pragma once
#include <errno.h>
#include <math.h>
#include <wctype.h>

extern IMAGE_DOS_HEADER __ImageBase;

/* Native Loader keeps each INI beside its plug-in, independent of the process cwd. */
static inline BOOL read_setting_text(const wchar_t *filename, const wchar_t *section,
                                     const wchar_t *key, wchar_t *value, DWORD capacity)
{
    wchar_t path[32768];
    DWORD length = GetModuleFileNameW((HMODULE)&__ImageBase, path, ARRAYSIZE(path));
    if (!length || length >= ARRAYSIZE(path))
        return FALSE;
    wchar_t *slash = wcsrchr(path, L'\\');
    size_t chars = wcslen(filename) + 1;
    if (!slash || (size_t)(slash + 1 - path) + chars > ARRAYSIZE(path))
        return FALSE;
    memcpy(slash + 1, filename, chars * sizeof(wchar_t));
    length = GetPrivateProfileStringW(section, key, L"", value, capacity, path);
    return length > 0 && length < capacity - 1;
}

static inline float parse_finite_setting(const wchar_t *value, float fallback)
{
    wchar_t *end;
    errno = 0;
    float number = wcstof(value, &end);
    if (end == value || errno == ERANGE || !isfinite(number))
        return fallback;
    while (iswspace(*end))
        ++end;
    return !*end ? number : fallback;
}

static inline float read_finite_setting(const wchar_t *filename, const wchar_t *section,
                                        const wchar_t *key, float fallback)
{
    wchar_t value[64];
    return read_setting_text(filename, section, key, value, ARRAYSIZE(value))
        ? parse_finite_setting(value, fallback) : fallback;
}

static inline float read_float_setting(const wchar_t *filename, const wchar_t *section,
                                       const wchar_t *key, float fallback, float exclusive_max)
{
    float number = read_finite_setting(filename, section, key, fallback);
    return number > 0 && number < exclusive_max ? number : fallback;
}
