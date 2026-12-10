#include <windows.h>
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

/* Keep the focus checks deterministic in console and CI runs. */
static HWND window;
static DWORD window_pid;
static HWND fixture_window(void) { return window; }
static DWORD fixture_window_pid(HWND handle, DWORD *pid)
{
    assert(handle == window);
    *pid = window_pid;
    return 23;
}

#define GetForegroundWindow fixture_window
#define GetWindowThreadProcessId fixture_window_pid
#include "../ValorSurgeSwitcher/SurgeHover.c"
#undef GetForegroundWindow
#undef GetWindowThreadProcessId

static Point *fixture_size(Widget label, Point *out)
{
    *out = *(Point *)(label + 0x20);
    return out;
}

static void transform(Widget widget, Point origin, float scale)
{
    float *m = (float *)(widget + 0xf0);
    m[0] = m[5] = scale;
    m[12] = origin.x;
    m[13] = origin.y;
}

static Point window_cursor, special_cursor;
static bool special_mode;
static unsigned char option;

static void viewport(Widget display, float *x, float *y, float aspect)
{
    (void)display;
    assert(aspect == 16.0f / 9.0f);
    /* 3440x1440 with a 16:9 viewport. */
    *x = 440 + *x * 2560;
    *y *= 1440;
}

static void cursor(Widget display, float *x, float *y)
{
    (void)display;
    *x = window_cursor.x;
    *y = window_cursor.y;
}

static bool special(Widget settings) { (void)settings; return special_mode; }
static Widget options(Widget settings) { (void)settings; return &option; }
static void adjusted(Widget display, float *x, float *y)
{
    (void)display;
    *x = special_cursor.x;
    *y = special_cursor.y;
}

static void row_hits(void)
{
    _Alignas(16) unsigned char widgets[4][0x140] = {0}, resource[32] = {0};
    Widget row = widgets[0], cells[] = {widgets[1], widgets[2], widgets[3]};
    for (int i = 0; i < 4; ++i) {
        *(Widget *)(widgets[i] + 0x28) = resource;
        widgets[i][0x78] = 1;
        *(Point *)(widgets[i] + 0x20) = (Point){36, 36};
    }
    *(Point *)(row + 0x20) = (Point){132, 44};
    transform(row, (Point){400,56}, 1.5f);
    for (int i = 0; i < 3; ++i)
        transform(cells[i], (Point){406 + 66.0f * i, 62}, 1.5f);
    /* An overlapping title may only claim the point outside the row. */
    SurgeRowHit hit = hit_widgets(row, cells, 3, row, (Point){405,64}, fixture_size);
    assert(hit.over_row && hit.cell == -1 && !hit.over_title); /* Exterior padding inside the row. */
    hit = hit_widgets(row, cells, 3, row, (Point){406,62}, fixture_size);
    assert(hit.over_row && hit.cell == 0 && !hit.over_title);
    hit = hit_widgets(row, cells, 3, row, (Point){460,72}, fixture_size);
    assert(hit.over_row && hit.cell == -1 && !hit.over_title); /* Exact trailing edge and inter-cell gap. */
    hit = hit_widgets(row, cells, 3, NULL, (Point){472,63}, fixture_size);
    assert(hit.over_row && hit.cell == 1);
    cells[1][0x78] = 0;
    hit = hit_widgets(row, cells, 3, NULL, (Point){472,63}, fixture_size);
    assert(hit.over_row && hit.cell == -1);
    /* A transformed cell retains its native hit rectangle after rotation. */
    float *matrix = (float *)(cells[2] + 0xf0);
    matrix[0] = matrix[5] = 0;
    matrix[1] = 1.5f;
    matrix[4] = -1.5f;
    hit = hit_widgets(row, cells, 3, NULL, (Point){532,70}, fixture_size);
    assert(hit.over_row && hit.cell == 2);
    hit = hit_widgets(row, cells, 3, NULL, (Point){598,60}, fixture_size);
    assert(!hit.over_row && hit.cell == -1);
    row[0x78] = 0;
    hit = hit_widgets(row, cells, 3, cells[0], (Point){406,62}, fixture_size);
    assert(!hit.over_row && hit.cell == -1 && hit.over_title);
    hit = hit_widgets(NULL, NULL, 0, cells[0], (Point){406,62}, fixture_size);
    assert(!hit.over_row && hit.cell == -1 && hit.over_title);
}

void test_valor_hover(void)
{
    row_hits();
    assert(!foreground());
    window = (HWND)(uintptr_t)1;
    window_pid = GetCurrentProcessId() + 1;
    assert(!foreground());
    window_pid = GetCurrentProcessId();
    assert(foreground());

    Widget image = calloc(1, 0x2343808);
    assert(image);
    void *input[0x190/8] = {0}, *prefs[0x200/8] = {0};
    void *device = input, *settings = prefs;
    *(void **)(image + 0x2343800) = &device;
    *(void **)(image + 0x2343750) = &settings;
    *(void **)(image + 0x23437c8) = &device;
    input[0x168/8] = (void *)viewport;
    input[0x170/8] = (void *)cursor;
    input[0x188/8] = (void *)adjusted;
    prefs[0x1f0/8] = (void *)special;
    prefs[0xf8/8] = (void *)options;
    Point point;
    window_cursor = (Point){1720,360};
    assert(normalized_cursor(image, 16.0f/9.0f, &point) && point.x == .5f && point.y == .25f);
    window_cursor.x = 200; /* pillarbox */
    assert(!normalized_cursor(image, 16.0f/9.0f, &point));
    special_mode = true;
    assert(!normalized_cursor(image, 16.0f/9.0f, &point));
    option = 1;
    special_cursor = (Point){1080,720};
    assert(normalized_cursor(image, 16.0f/9.0f, &point) && point.x == .25f && point.y == .5f);
    free(image);

    _Alignas(16) unsigned char objects[3][0x140] = {0}, resources[3][0x20] = {0};
    Widget origin = objects[0], name = objects[1], prefix = objects[2];
    Widget children[] = {prefix};
    for (int i = 0; i < 3; ++i) {
        *(Widget *)(objects[i] + 0x28) = resources[i];
        objects[i][0x78] = 1;
    }
    memcpy(resources[2] + 8, prefix_id, 16);
    *(int *)(name + 0x48) = 1;
    *(Widget **)(name + 0x50) = children;
    *(Point *)(name + 0x20) = (Point){120,20};
    *(Point *)(prefix + 0x20) = (Point){76,20};
    transform(origin, (Point){1100,410}, 1.5f);
    transform(name, (Point){1300,210}, 1.5f);
    transform(prefix, (Point){1180,210}, 1.5f);
    const float raw[4] = {-480,-600,0,0};
    Point projected = pointer_on_hud((Point){.875f,.375f}, (Point){1920,1080}, raw, origin);
    assert(projected.x == 1460 && projected.y == 297.5f);
    assert(in_title(name, (Point){1300,210}, fixture_size));
    assert(in_title(name, (Point){1479.5f,239.5f}, fixture_size));
    assert(in_title(name, (Point){1185,213}, fixture_size));
    assert(!in_title(name, (Point){1297,215}, fixture_size)); /* gap between the two widgets */
    assert(!in_title(name, (Point){1400,250}, fixture_size)); /* separate Activate row */
    *(Point *)(name + 0x20) = (Point){40,20};
    assert(!in_title(name, (Point){1430,220}, fixture_size)); /* text changed language/width */
    resources[2][8] ^= 1;
    assert(!in_title(name, (Point){1185,213}, fixture_size)); /* unrelated child */
    resources[2][8] ^= 1;
    prefix[0x78] = 0;
    assert(!in_title(name, (Point){1185,213}, fixture_size));
    name[0x78] = 0;
    assert(!in_title(name, (Point){1310,220}, fixture_size));
}

#ifdef VALOR_HOVER_STANDALONE
int main(void) { test_valor_hover(); return 0; }
#endif
