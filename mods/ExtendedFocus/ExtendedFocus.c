#include "../AssetGroup.h"
#include "../FloatSetting.h"
#include <float.h>

void enable_pulse_highlights(BYTE *game, float seconds, float land_range, float water_range);
void install_focus_distance(BYTE *game, float size_percent);
void install_tag_distances(BYTE *game);
void install_bow_ping(BYTE *game);
void install_part_hold(BYTE *game);
void install_compass_waypoint(BYTE *game);
BOOL install_object_tags(BYTE *game);
void observe_tag_assets(int count, BYTE **objects);
static BOOL object_tags;

static const BYTE focus_id[16] = {
    0x1d,0x7e,0x2a,0x36,0x87,0x98,0x43,0x92,0x83,0x66,0x72,0xda,0xc2,0x25,0x13,0xf0
};
static const BYTE land_curve_id[16] = {
    0xf2,0x12,0x6b,0xf6,0x5c,0xd8,0x4a,0x7a,0x97,0x55,0x4e,0xf4,0x08,0xf0,0x6a,0xfd
};
static const BYTE water_curve_id[16] = {
    0xca,0x81,0xe6,0x10,0x15,0x21,0x46,0xdd,0x9a,0x5b,0x3e,0xe8,0x67,0x20,0x77,0x2d
};
static const void *focus_vtable, *curve_vtable;
typedef struct { float metres, seconds; } PulseRange;
static PulseRange land, water;
static float patrol_range, tag_range, tag_fade;

struct CurvePoint {
    float time, distance;
    float in_tangent, out_tangent;
    float in_tangent_x, out_tangent_x;
};
struct CurvePoints {
    int length, capacity;
    struct CurvePoint *data;
};
_Static_assert(sizeof(struct CurvePoint) == 0x18, "Unexpected point layout.");

static void adjust_pulse(const struct AssetGroup *group, int slot, const BYTE id[16],
                         PulseRange stock, PulseRange configured)
{
    if (group->length <= slot || (stock.metres == configured.metres && stock.seconds == configured.seconds))
        return;
    BYTE *object = group->objects[slot];
    if (!object || *(void **)object != curve_vtable || memcmp(object + 8, id, 16))
        return;
    const struct CurvePoints *points = (const struct CurvePoints *)(object + 0x20);
    if (points->length != 2 || points->capacity < 2 || !points->data)
        return;
    struct CurvePoint *first = points->data, *last = first + 1;
    float *highest = (float *)(object + 0x34);
    if (*highest != stock.metres || first->time != 0 || first->distance != 0 ||
        last->time != stock.seconds || last->distance != stock.metres)
        return;

    /* Hermite tangents are slopes. Scale both axes so the pulse follows
       the same distance fraction at each fraction of its configured time. */
    double scale = ((double)configured.metres / stock.metres) * (stock.seconds / (double)configured.seconds);
    double out_slope = first->out_tangent * scale, in_slope = last->in_tangent * scale;
    if (!(fabs(out_slope) <= FLT_MAX && fabs(in_slope) <= FLT_MAX))
        return;
    first->out_tangent = (float)out_slope;
    last->in_tangent = (float)in_slope;
    last->time = configured.seconds;
    last->distance = *highest = configured.metres;
}

static void observe_group(const struct AssetGroup *group)
{
    if (object_tags)
        observe_tag_assets(group->length, group->objects);
    BYTE *object = group->length > 90 ? group->objects[90] : NULL;
    if (object && *(void **)object == focus_vtable && !memcmp(object + 8, focus_id, sizeof focus_id)) {
        float *patrol = (float *)(object + 0x120);
        float *tag = (float *)(object + 0x124);
        float *fade = (float *)(object + 0x128);
        if (*patrol == 100 && *tag == 86 && *fade == 87) {
            *patrol = patrol_range;
            *tag = tag_range;
            *fade = tag_fade;
        }
    }
    adjust_pulse(group, 22240, land_curve_id, (PulseRange){87, 0.6f}, land);
    adjust_pulse(group, 18927, water_curve_id, (PulseRange){250, 3}, water);
}

static float setting(const wchar_t *key, float fallback)
{
    return read_float_setting(L"ExtendedFocus.ini", L"FocusPing", key, fallback, sqrtf(FLT_MAX));
}

static float highlight_seconds(void)
{
    return read_float_setting(L"ExtendedFocus.ini", L"FocusPing", L"HighlightSeconds", 5.0f, FLT_MAX);
}

static void start_game(BYTE *game)
{
    land = (PulseRange){setting(L"LandRangeMetres", 126), setting(L"LandTravelSeconds", 0.6f)};
    water = (PulseRange){setting(L"UnderwaterRangeMetres", 250), setting(L"UnderwaterTravelSeconds", 3)};
    patrol_range = setting(L"PatrolPathRangeMetres", 125);
    tag_range = setting(L"TagRangeMetres", 125);
    tag_fade = setting(L"TagFadeDistanceMetres", 126);
    focus_vtable = game + 0x193e3a8;
    curve_vtable = game + 0x188c3a8;
    if (subscribe_assets(game, L"SharpshotRange.dll") &&
        read_finite_setting(L"ExtendedFocus.ini", L"ObjectTags", L"Enabled", 1) != 0)
        object_tags = install_object_tags(game);
    enable_pulse_highlights(game, highlight_seconds(), land.metres, water.metres);
    install_part_hold(game);
    if (read_finite_setting(L"ExtendedFocus.ini", L"CompassWaypoint", L"Enabled", 1) != 0)
        install_compass_waypoint(game);
    if (read_finite_setting(L"ExtendedFocus.ini", L"FocusPing", L"WhileAimingBow", 1) != 0)
        install_bow_ping(game);
    if (read_finite_setting(L"ExtendedFocus.ini", L"TagDistances", L"Enabled", 1) != 0)
        install_tag_distances(game);
    if (read_finite_setting(L"ExtendedFocus.ini", L"Rangefinder", L"Enabled", 1) != 0) {
        float size_percent = read_float_setting(L"ExtendedFocus.ini", L"Rangefinder", L"SizePercent", 150, FLT_MAX);
        install_focus_distance(game, size_percent);
    }
}

static void start(void)
{
    BYTE *game = supported_image();
    if (game)
        start_game(game);
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks)
        callbacks->on_win_main = start;
}
