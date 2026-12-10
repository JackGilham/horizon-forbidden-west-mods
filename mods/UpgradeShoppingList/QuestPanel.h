#include "../HudFont.h"

typedef enum { MOST_NEEDED, LEAST_NEEDED, NAME_ASCENDING, NAME_DESCENDING, SORT_MODE_COUNT } SortMode;
typedef enum { GROUP_BY_TYPE, GROUP_BY_ITEM } GroupMode;

typedef struct {
    wchar_t name[NAME_LENGTH], heading[NAME_LENGTH];
    long long missing;
    int group;
} PanelRow;

typedef struct {
    int jobs, number, pages, count, groups;
    BOOL partial;
    SortMode sort_mode;
    GroupMode group_mode;
    PanelRow rows[PAGE_SIZE];
} PanelPage;

enum { PANEL_WIDTH = 354, ROW_HEIGHT = 24, GROUP_HEIGHT = 21, ROWS_TOP = 67, FOOT_HEIGHT = 31,
       BODY_HEIGHT = GROUP_HEIGHT * 3 + ROW_HEIGHT * PAGE_SIZE };
static HFONT title_font, body_font, small_font;
static wchar_t private_font_path[32768];

static int panel_height(const PanelPage *data)
{
    return data->count ? ROWS_TOP + GROUP_HEIGHT * data->groups + ROW_HEIGHT * data->count + FOOT_HEIGHT : 69;
}

static BOOL load_hud_fonts(void)
{
    BOOL game_font = register_hud_font(private_font_path, ARRAYSIZE(private_font_path));
    title_font = hud_font(game_font ? L"SST Condensed" : L"Bahnschrift Condensed", 25, FW_NORMAL);
    body_font = hud_font(L"Bahnschrift SemiCondensed", 17, FW_NORMAL);
    small_font = hud_font(L"Bahnschrift SemiCondensed", 15, FW_NORMAL);
    return title_font && body_font && small_font;
}

static void release_hud_fonts(void)
{
    if (small_font) DeleteObject(small_font);
    if (body_font) DeleteObject(body_font);
    if (title_font) DeleteObject(title_font);
    if (*private_font_path) RemoveFontResourceExW(private_font_path, FR_PRIVATE, NULL);
}

static void hud_text(HDC dc, const wchar_t *text, RECT rect, COLORREF color, UINT align)
{
    SetTextColor(dc, color);
    DrawTextW(dc, text, -1, &rect, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | align);
}

static const wchar_t *empty_caption(const PanelPage *data)
{
    if (data->partial) return L"Some requirements could not be read.";
    if (!data->jobs) return L"Pin an upgrade or machine override recipe.";
    return data->group_mode == GROUP_BY_ITEM ? L"You have the parts for any one recipe."
                                             : L"You have the parts for all pinned recipes.";
}

static void draw_hud(HDC dc, const PanelPage *data)
{
    const COLORREF parchment = RGB(244, 238, 221), gold = RGB(237, 216, 161);
    const COLORREF muted = RGB(201, 195, 176), amber = RGB(255, 198, 108);
    const int right = PANEL_WIDTH - 17;
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ old_font = SelectObject(dc, title_font);
    HGDIOBJ old_pen = SelectObject(dc, GetStockObject(DC_PEN));
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    SetDCPenColor(dc, gold);
    POINT diamond[] = {{16,24},{21,17},{26,24},{21,31},{16,24}};
    Polyline(dc, diamond, ARRAYSIZE(diamond));
    MoveToEx(dc, 20, 24, NULL);
    LineTo(dc, 23, 24);
    SetTextCharacterExtra(dc, 1);
    hud_text(dc, L"UPGRADE SHOPPING LIST", (RECT){35,7,right,39}, gold, DT_LEFT);
    SetTextCharacterExtra(dc, 0);
    SelectObject(dc, small_font);
    wchar_t caption[100];
    if (data->count)
        swprintf(caption, ARRAYSIZE(caption), L"%d pinned job%ls%ls", data->jobs,
                 data->jobs == 1 ? L"" : L"s", data->partial ? L"   ·   Partial list" : L"");
    else
        wcscpy(caption, empty_caption(data));
    hud_text(dc, caption, (RECT){16,39,data->pages > 1 ? right - 90 : right,59}, muted, DT_LEFT);
    if (data->pages > 1) {
        wchar_t pages[40];
        swprintf(pages, ARRAYSIZE(pages), L"F9    %d / %d", data->number + 1, data->pages);
        hud_text(dc, pages, (RECT){right-88,39,right,59}, muted, DT_RIGHT);
    }
    if (data->count) {
        SetDCPenColor(dc, RGB(109, 98, 76));
        MoveToEx(dc, 16, 63, NULL);
        LineTo(dc, right, 63);
    }
    int y = ROWS_TOP;
    for (int i = 0; i < data->count; ++i) {
        if (*data->rows[i].heading) {
            SelectObject(dc, small_font);
            hud_text(dc, data->rows[i].heading, (RECT){16,y,right,y+GROUP_HEIGHT}, gold, DT_LEFT);
            y += GROUP_HEIGHT;
        }
        SelectObject(dc, body_font);
        wchar_t status[40] = L"Ready";
        long long missing = data->rows[i].missing;
        if (missing)
            swprintf(status, ARRAYSIZE(status), L"Need %lld", missing);
        SIZE size = {0};
        GetTextExtentPoint32W(dc, status, (int)wcslen(status), &size);
        hud_text(dc, data->rows[i].name, (RECT){26,y,right-size.cx-13,y+ROW_HEIGHT}, parchment, DT_LEFT);
        hud_text(dc, status, (RECT){right-size.cx-3,y,right,y+ROW_HEIGHT},
                 missing ? amber : muted, DT_RIGHT);
        y += ROW_HEIGHT;
    }
    if (data->count) {
        static const wchar_t *const sort_labels[SORT_MODE_COUNT] = {
            [MOST_NEEDED] = L"F10   Most needed first",
            [LEAST_NEEDED] = L"F10   Least needed first",
            [NAME_ASCENDING] = L"F10   Name A–Z",
            [NAME_DESCENDING] = L"F10   Name Z–A"
        };
        SelectObject(dc, small_font);
        const wchar_t *group_label = data->group_mode == GROUP_BY_ITEM ? L"F11   By pinned item" : L"F11   By type";
        hud_text(dc, group_label, (RECT){16,y+3,PANEL_WIDTH/2,y+FOOT_HEIGHT-4}, muted, DT_LEFT);
        hud_text(dc, sort_labels[data->sort_mode],
                 (RECT){PANEL_WIDTH/2,y+3,right,y+FOOT_HEIGHT-4}, muted, DT_RIGHT);
    }
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    SelectObject(dc, old_font);
}

/* Reserve space for any page so F8 and F9 keep the same desktop layer.
   Only the current page's compact panel is drawn inside that surface. */
enum { PANEL_HEIGHT = ROWS_TOP + BODY_HEIGHT + FOOT_HEIGHT };
#define PANEL_BASE_PIXEL ((DWORD)0x01000000)
typedef struct {
    HDC dc;
    HBITMAP panel, blank;
    HGDIOBJ original;
    DWORD *pixels;
    SIZE size;
    int dpi;
    BOOL painted;
    PanelPage frame;
} PanelSurface;

static void release_surface(PanelSurface *surface)
{
    if (surface->original) SelectObject(surface->dc, surface->original);
    if (surface->dc) DeleteDC(surface->dc);
    if (surface->panel) DeleteObject(surface->panel);
    if (surface->blank) DeleteObject(surface->blank);
    *surface = (PanelSurface){0};
}

static BOOL prepare_surface(PanelSurface *surface, int dpi)
{
    if (dpi == surface->dpi) return TRUE;
    release_surface(surface);
    surface->size = (SIZE){max(1, MulDiv(PANEL_WIDTH, dpi, 96)), max(1, MulDiv(PANEL_HEIGHT, dpi, 96))};
    BITMAPINFO info = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = surface->size.cx,
        .biHeight = -surface->size.cy, .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB}};
    DWORD *blank = NULL;
    surface->dc = CreateCompatibleDC(NULL);
    if (surface->dc) {
        surface->panel = CreateDIBSection(surface->dc, &info, DIB_RGB_COLORS, (void **)&surface->pixels, NULL, 0);
        surface->blank = CreateDIBSection(surface->dc, &info, DIB_RGB_COLORS, (void **)&blank, NULL, 0);
    }
    if (surface->panel) surface->original = SelectObject(surface->dc, surface->panel);
    if (!surface->original || !blank) {
        release_surface(surface);
        return FALSE;
    }
    for (size_t i = 0; i < (size_t)surface->size.cx * surface->size.cy; ++i) blank[i] = PANEL_BASE_PIXEL;
    surface->dpi = dpi;
    return TRUE;
}

static BOOL paint_page(PanelSurface *surface, const PanelPage *page_data)
{
    HDC dc = surface->dc;
    int dpi = surface->dpi, width = surface->size.cx;
    int height = max(1, MulDiv(panel_height(page_data), dpi, 96));
    if (height > surface->size.cy) return FALSE;
    size_t active = (size_t)width * height;
    size_t total = (size_t)width * surface->size.cy;
    for (size_t i = 0; i < active; ++i) surface->pixels[i] = 0x211e1a;
    for (size_t i = active; i < total; ++i) surface->pixels[i] = PANEL_BASE_PIXEL;
    if (!SetMapMode(dc, MM_ANISOTROPIC) || !SetWindowExtEx(dc, 96, 96, NULL) ||
        !SetViewportExtEx(dc, dpi, dpi, NULL)) return FALSE;
    draw_hud(dc, page_data);
    if (!SetMapMode(dc, MM_TEXT) || !GdiFlush()) return FALSE;
    for (int y = 0; y < height; ++y) {
        DWORD *row = surface->pixels + (size_t)y * width;
        int corner = MulDiv(6, dpi, 96) - min(y, height - 1 - y);
        for (int x = 0; x < width; ++x) {
            if (x < corner || width - 1 - x < corner) {
                row[x] = PANEL_BASE_PIXEL;
                continue;
            }
            DWORD p = row[x], r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
            DWORD alpha = 212 - 30 * x / width;
            if (r > 33) alpha += (255 - alpha) * (r - 33) / 222;
            row[x] = (alpha << 24) | ((r * alpha / 255) << 16) |
                     ((g * alpha / 255) << 8) | (b * alpha / 255);
        }
    }
    return TRUE;
}

static BOOL present_page(HWND window, PanelSurface *surface, const PanelPage *page_data, BOOL repaint, POINT at)
{
    if (!SelectObject(surface->dc, page_data ? surface->panel : surface->blank)) return FALSE;
    if (repaint) {
        surface->painted = paint_page(surface, page_data);
        if (!surface->painted) return FALSE;
        surface->frame = *page_data;
    }
    POINT source = {0, 0};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    return UpdateLayeredWindow(window, NULL, &at, &surface->size, surface->dc, &source, 0, &blend, ULW_ALPHA);
}
