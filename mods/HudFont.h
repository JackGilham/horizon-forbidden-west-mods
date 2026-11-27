#pragma once
#include <windows.h>
#include <wchar.h>

static HFONT hud_font(const wchar_t *family, int height, int weight)
{
    return CreateFontW(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                       DEFAULT_PITCH, family);
}

/* HFW ships this face alongside the executable. Register it privately for
   this process and retain its path so each registration can be released. */
static BOOL register_hud_font(wchar_t *path, DWORD capacity)
{
    static const wchar_t relative[] = L"Fonts\\SST-Condensed.otf";
    DWORD n = GetModuleFileNameW(NULL, path, capacity);
    wchar_t *tail = n && n < capacity ? wcsrchr(path, L'\\') : NULL;
    if (tail && (size_t)(tail + 1 - path) + ARRAYSIZE(relative) <= capacity) {
        wcscpy(tail + 1, relative);
        if (AddFontResourceExW(path, FR_PRIVATE, NULL) > 0) return TRUE;
    }
    path[0] = 0;
    return FALSE;
}
