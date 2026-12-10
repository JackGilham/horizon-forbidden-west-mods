#include "SurgeHover.h"
#include <windows.h>
#include <math.h>
#include <string.h>

typedef unsigned char *Widget;
typedef struct { float x, y; } Point;
typedef Point *(*SizeFn)(Widget, Point *);

/* Group 4254:11 is WeaponSelectOpenRoot, the zero-size origin used by the
   game's mouse selection at 122c32d (weapon HUD config +0x70). 4254:720 is
   the autosized, localized "Valor Surge:" child of the name (4254:9). */
static const unsigned char wheel_origin_id[16] = {
    0xc9,0x7b,0x04,0xfb,0x0c,0x3d,0x44,0xed,0x86,0xf3,0x3e,0x67,0x02,0xdf,0xaf,0x35
};
static const unsigned char prefix_id[16] = {
    0x5a,0x3c,0xb4,0xec,0x57,0xd8,0x45,0xd2,0xb8,0xfd,0x6f,0x8c,0x48,0xcb,0xc5,0xa6
};

static Widget member(Widget object, size_t offset)
{
    return *(Widget *)(object + offset);
}

static bool has_id(Widget element, const unsigned char id[16])
{
    Widget resource = element ? member(element, 0x28) : NULL;
    return resource && !memcmp(resource + 8, id, 16);
}

static bool foreground(void)
{
    DWORD pid = 0;
    HWND window = GetForegroundWindow();
    return window && GetWindowThreadProcessId(window, &pid) && pid == GetCurrentProcessId();
}

bool surge_hover_matches(const unsigned char *game)
{
    return game &&
        !memcmp(game + 0x1c9900, "\x0f\xb6\x05\xf5\xd9\x7a\x08\xc3", 8) &&
        !memcmp(game + 0x1438ff0, "\x48\x89\x5c\x24\x08\x48\x89\x54\x24\x10", 10) &&
        !memcmp(game + 0x143b370, "\x40\x53\x48\x83\xec\x40\x4c\x8b\x51\x40", 10) &&
        !memcmp(game + 0x143b530, "\x48\x89\x5c\x24\x10\x57\x48\x83\xec\x20", 10) &&
        !memcmp(game + 0x1441225, "\x4c\x8d\x81\xf0\x00\x00\x00", 7) &&
        !memcmp(game + 0x122c438, "\xc5\xea\x5e\xdb\xff\x90\x68\x01\x00\x00", 10) &&
        !memcmp(game + 0x122c466, "\xff\x90\x70\x01\x00\x00", 6) &&
        !memcmp(game + 0x122c4a9, "\xff\x90\x88\x01\x00\x00", 6);
}

/* Match the stock mouse-selection branch at 122c32d..122c4af. +168
   maps [0,1] to the active viewport, including pillarboxes / letterboxes.
   +170 and +188 only read the existing cursor. */
static bool normalized_cursor(Widget game, float aspect, Point *point)
{
    Widget display = member(game, 0x2343800), settings = member(game, 0x2343750);
    if (!display || !settings || !member(game, 0x23437c8)) return false;
    Widget input_methods = member(display, 0), options_methods = member(settings, 0);
    void (*project)(Widget,float *,float *,float) = (void *)member(input_methods, 0x168);
    void (*cursor)(Widget,float *,float *) = (void *)member(input_methods, 0x170);
    bool (*special)(Widget) = (void *)member(options_methods, 0x1f0);
    Widget (*options)(Widget) = (void *)member(options_methods, 0xf8);
    Point start = {0,0}, end = {1,1};
    project(display, &start.x, &start.y, aspect);
    project(display, &end.x, &end.y, aspect);
    if (!(end.x > start.x && end.y > start.y)) return false;
    cursor(display, &point->x, &point->y);
    if (special(settings)) {
        Widget current = options(settings);
        if (!current) return false;
        if (*current) {
            void (*adjusted_cursor)(Widget,float *,float *) = (void *)member(input_methods, 0x188);
            adjusted_cursor(display, &point->x, &point->y);
        }
    }
    point->x = (point->x - start.x) / (end.x - start.x);
    point->y = (point->y - start.y) / (end.y - start.y);
    return point->x >= 0 && point->x <= 1 && point->y >= 0 && point->y <= 1;
}

/* Put the pointer on the same drawing plane as HUDText::Render. Native
   wheel selection uses (frameSize + originOffset) / frameSize. Relating
   that point to the wheel's rendered matrix preserves the HUD safe area,
   scaling and alignment. Using raw text offsets here would lose both
   right anchoring and the prefix's -102% displacement. */
static Point pointer_on_hud(Point normalized, Point frame, const float offset[4], Widget origin)
{
    float x = (normalized.x - 1) * frame.x - offset[0];
    float y = (normalized.y - 1) * frame.y - offset[1];
    const float *m = (const float *)(origin + 0xf0);
    return (Point){m[12] + x*m[0] + y*m[4], m[13] + x*m[1] + y*m[5]};
}

static bool in_widget(Widget element, Point pointer, SizeFn size_of)
{
    if (!element || !element[0x78] || !member(element, 0x28)) return false;
    const float *m = (const float *)(element + 0xf0);
    float det = m[0]*m[5] - m[1]*m[4];
    if (!isfinite(det) || det == 0) return false;
    float dx = pointer.x - m[12], dy = pointer.y - m[13];
    float x = (dx*m[5] - dy*m[4]) / det;
    float y = (dy*m[0] - dx*m[1]) / det;
    Point size;
    size_of(element, &size);
    return isfinite(size.x) && isfinite(size.y) && x >= 0 && x < size.x && y >= 0 && y < size.y;
}

static bool in_title(Widget title, Point point, SizeFn size_of)
{
    if (!title[0x78]) return false;
    if (in_widget(title, point, size_of)) return true;
    int count = *(int *)(title + 0x48);
    Widget *children = (Widget *)member(title, 0x50);
    if (!children || count < 1 || count > 1024) return false;
    for (int i = 0; i < count; ++i)
        if (has_id(children[i], prefix_id)) return in_widget(children[i], point, size_of);
    return false;
}

static bool pointer_for_anchor(Widget game, Widget manager, Widget anchor, Point *point)
{
    if (!game || !manager || !anchor || !game[0x89772fc] || !foreground()) return false;
    Widget config = member(manager, 0x1c0), tree = member(manager, 0x1f0);
    if (!tree || !config) return false;

    /* HUDResource 20156:10804 points to safe area 4254:0, an ancestor
       of wheel 4254:11. The manager indexes resources separately if
       another layout moves its configured frame outside this branch. */
    Widget frame_resource = member(config, 0x28), frame_element = NULL, origin = NULL;
    Widget ancestor = anchor;
    for (int i = 0; ancestor && i < 32; ++i, ancestor = member(ancestor, 0x40)) {
        if (!origin && has_id(ancestor, wheel_origin_id)) origin = ancestor;
        if (frame_resource && member(ancestor, 0x28) == frame_resource) frame_element = ancestor;
        if (origin && frame_element) break;
    }
    if (!origin || !origin[0x78]) return false;
    if (!frame_element && frame_resource) {
        Widget (*find_element)(Widget,Widget) = (void *)(game + 0x1438ff0);
        frame_element = find_element(manager, frame_resource);
    }
    Point frame = frame_element ? *(Point *)(frame_element + 0x20) : (Point){1920,1080};
    if (!isfinite(frame.x) || !isfinite(frame.y) || !(frame.x > 0 && frame.y > 0)) return false;
    Point cursor;
    if (!normalized_cursor(game, frame.x/frame.y, &cursor)) return false;
    _Alignas(16) float offset[4];
    float *(*position)(Widget,float *,bool) = (void *)(game + 0x143b370);
    position(origin, offset, true);
    *point = pointer_on_hud(cursor, frame, offset, origin);
    return isfinite(point->x) && isfinite(point->y);
}

static SurgeRowHit hit_widgets(Widget row, Widget const *cells, int count, Widget title, Point point, SizeFn size_of)
{
    SurgeRowHit hit = {.cell = -1};
    if (in_widget(row, point, size_of)) {
        hit.over_row = true;
        for (int i = 0; i < count; ++i)
            if (in_widget(cells[i], point, size_of)) { hit.cell = i; break; }
    } else if (title) hit.over_title = in_title(title, point, size_of);
    return hit;
}

SurgeRowHit surge_wheel_hit(Widget game, Widget manager, Widget anchor, Widget row, Widget const *cells,
                            int count, bool test_title)
{
    bool has_row = row && row[0x78] && cells && count > 0 && count <= 256;
    bool has_title = test_title && anchor && anchor[0x78];
    Point point;
    if ((!has_row && !has_title) || !pointer_for_anchor(game, manager, anchor, &point))
        return (SurgeRowHit){.cell = -1};
    return hit_widgets(has_row ? row : NULL, cells, count, has_title ? anchor : NULL,
                       point, (SizeFn)(game + 0x143b530));
}

SurgeRowHit surge_row_hit(Widget game, Widget manager, Widget anchor, Widget row, Widget const *cells, int count)
{
    return surge_wheel_hit(game, manager, anchor, row, cells, count, false);
}
