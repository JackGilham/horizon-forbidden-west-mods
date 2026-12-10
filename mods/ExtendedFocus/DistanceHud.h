#include "../HudFont.h"

/* Keep the layer opacity and bounds constant throughout full Focus. The
   empty bitmap contains no digits, and the numbered bitmap stays cached. */
enum { HUD_WIDTH = 180, HUD_HEIGHT = 32 };
/* Lowest nonzero premultiplied black. Over any scene this changes each
   channel by at most one step, including where there is no glyph or tick. */
#define HUD_BASE_PIXEL ((DWORD)0x01000000)

static int range_render_dpi(RECT client, UINT window_dpi, float size_percent)
{
    int width = client.right - client.left, height = client.bottom - client.top;
    int fit = (int)min((int64_t)width * 96 / HUD_WIDTH, (int64_t)height * 96 / HUD_HEIGHT);
    double dpi = (window_dpi ? window_dpi : 96) * (double)size_percent / 100.0;
    /* Fit even very large percentages to the client before converting to pixels. */
    return max(1, (int)fmin(dpi + 0.5, fit));
}

static POINT range_origin(RECT client, SIZE surface)
{
    /* The marked spot sits 42 px below the aiming point at 1440p.
       Use viewport height so widescreen width and Windows DPI do not
       move the readout away from the lower half of the Focus ring. */
    int height = client.bottom - client.top;
    int y = (height - surface.cy) / 2 + MulDiv(height, 42, 1440);
    POINT at = {client.left + (client.right - client.left - surface.cx) / 2,
                client.top + max(0, min(height - surface.cy, y))};
    return at;
}

typedef struct {
    HDC dc;
    HBITMAP bitmap, empty_bitmap;
    HGDIOBJ original_bitmap;
    DWORD *pixels;
    HFONT number_font, unit_font;
    SIZE size;
    int dpi, painted_metres;
} DistanceHud;

static void free_hud(DistanceHud *hud)
{
    if (hud->original_bitmap) SelectObject(hud->dc, hud->original_bitmap);
    if (hud->bitmap) DeleteObject(hud->bitmap);
    if (hud->empty_bitmap) DeleteObject(hud->empty_bitmap);
    if (hud->number_font) DeleteObject(hud->number_font);
    if (hud->unit_font) DeleteObject(hud->unit_font);
    if (hud->dc) DeleteDC(hud->dc);
    *hud = (DistanceHud){0};
}

static BOOL prepare_hud(DistanceHud *hud, int dpi, const wchar_t *face)
{
    if (hud->dpi == dpi) return TRUE;
    free_hud(hud);
    hud->size = (SIZE){max(1, MulDiv(HUD_WIDTH, dpi, 96)), max(1, MulDiv(HUD_HEIGHT, dpi, 96))};
    BITMAPINFO info = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = hud->size.cx,
        .biHeight = -hud->size.cy, .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB}};
    hud->dc = CreateCompatibleDC(NULL);
    DWORD *empty = NULL;
    if (hud->dc) {
        hud->bitmap = CreateDIBSection(hud->dc, &info, DIB_RGB_COLORS, (void **)&hud->pixels, NULL, 0);
        hud->empty_bitmap = CreateDIBSection(hud->dc, &info, DIB_RGB_COLORS, (void **)&empty, NULL, 0);
    }
    if (hud->bitmap) hud->original_bitmap = SelectObject(hud->dc, hud->bitmap);
    hud->number_font = hud_font(face, max(1, MulDiv(24, dpi, 96)), FW_NORMAL);
    hud->unit_font = hud_font(face, max(1, MulDiv(16, dpi, 96)), FW_NORMAL);
    if (!hud->original_bitmap || !empty || !hud->number_font || !hud->unit_font) {
        free_hud(hud);
        return FALSE;
    }
    for (size_t i = 0; i < (size_t)hud->size.cx * hud->size.cy; ++i) empty[i] = HUD_BASE_PIXEL;
    SetBkMode(hud->dc, TRANSPARENT);
    SetTextAlign(hud->dc, TA_LEFT | TA_BASELINE | TA_NOUPDATECP);
    hud->dpi = dpi;
    hud->painted_metres = -1;
    return TRUE;
}

static DWORD ink_over(DWORD backing, DWORD ink, unsigned coverage)
{
    unsigned keep = 255 - coverage;
    unsigned alpha = (backing >> 24) * keep / 255 + coverage;
    unsigned r = (((backing >> 16) & 255) * keep + ((ink >> 16) & 255) * coverage) / 255;
    unsigned g = (((backing >> 8) & 255) * keep + ((ink >> 8) & 255) * coverage) / 255;
    unsigned b = ((backing & 255) * keep + (ink & 255) * coverage) / 255;
    return (alpha << 24) | (r << 16) | (g << 8) | b;
}

static BOOL paint_range(DistanceHud *hud, int metres)
{
    HDC dc = hud->dc;
    int w = hud->size.cx, h = hud->size.cy, dpi = hud->dpi;
    wchar_t number[16];
    int length = swprintf(number, ARRAYSIZE(number), L"%d", metres);
    if (length < 1) return FALSE;
    hud->painted_metres = -1;
    memset(hud->pixels, 0, (size_t)w * h * sizeof *hud->pixels);
    SIZE value_size = {0}, unit_size = {0};
    TEXTMETRICW metric;
    HGDIOBJ old = SelectObject(dc, hud->number_font);
    BOOL ok = GetTextMetricsW(dc, &metric) && GetTextExtentPoint32W(dc, number, length, &value_size);
    SelectObject(dc, hud->unit_font);
    ok = ok && GetTextExtentPoint32W(dc, L"m", 1, &unit_size);
    if (!ok) {
        SelectObject(dc, old);
        return FALSE;
    }
    int gap = max(1, MulDiv(3, dpi, 96));
    int left = (w - value_size.cx - gap - unit_size.cx) / 2;
    int baseline = (h - metric.tmHeight) / 2 + metric.tmAscent;
    /* Red and green are separate glyph masks. Compose the HUD colours after
       GDI has rasterised the installed game face at the monitor's DPI. */
    SetTextColor(dc, RGB(0, 255, 0));
    ok = TextOutW(dc, left + value_size.cx + gap, baseline, L"m", 1);
    SelectObject(dc, hud->number_font);
    SetTextColor(dc, RGB(255, 0, 0));
    ok = TextOutW(dc, left, baseline, number, length) && ok;
    SelectObject(dc, old);
    GdiFlush();
    if (!ok) return FALSE;
    const DWORD numeral = 0xf4f1ff, unit = 0xd8cee9, accent = 0xbf97ed, shade = 0x211b30;
    float px = dpi / 96.0f;
    float text_half = (value_size.cx + gap + unit_size.cx) / (2.0f * px);
    for (int y = 0; y < h; ++y) {
        float dy = fabsf((y + 0.5f - h / 2.0f) / px);
        for (int x = 0; x < w; ++x) {
            float dx = fabsf((x + 0.5f - w / 2.0f) / px);
            /* Feathered charcoal behind the glyphs. Two small inward-facing
               ticks echo the reticle and leave the skyline visible. */
            float taper = min(1.0f, max(0.0f, (text_half + 15.0f - dx - dy * 0.35f) / 9.0f));
            float edge = min(1.0f, max(0.0f, (15.0f - dy) / 5.0f));
            DWORD p = ink_over(HUD_BASE_PIXEL, shade, (unsigned)(154 * taper * edge));
            float stroke = 1.0f - fabsf(dx - (text_half + 6.5f + dy * 0.65f));
            float mark = max(0.0f, min(stroke, 4.0f - dy));
            p = ink_over(p, accent, (unsigned)(210 * mark));
            size_t i = (size_t)y * w + x;
            DWORD mask = hud->pixels[i];
            p = ink_over(p, numeral, (mask >> 16) & 255);
            hud->pixels[i] = ink_over(p, unit, (mask >> 8) & 255);
        }
    }
    hud->painted_metres = metres;
    return TRUE;
}

static BOOL present_range(HWND window, DistanceHud *hud, POINT at, int metres)
{
    if (!SelectObject(hud->dc, metres >= 0 ? hud->bitmap : hud->empty_bitmap)) return FALSE;
    if (metres >= 0 && metres != hud->painted_metres && !paint_range(hud, metres)) return FALSE;
    POINT source = {0, 0};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    return UpdateLayeredWindow(window, NULL, &at, &hud->size, hud->dc, &source, 0, &blend, ULW_ALPHA);
}
