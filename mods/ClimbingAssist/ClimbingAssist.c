#include "../GameBuild.h"
#include "../FloatSetting.h"
#include <MinHook.h>

typedef struct {
    float sideways, camera, hold;
} ClimbSettings;
static const ClimbSettings stock = {0.30f, 1.0f, 0.30f};
static ClimbSettings options;

static float bounded(const wchar_t *key, float fallback, float low, float high)
{
    float value = read_finite_setting(L"ClimbingAssist.ini", L"Climbing", key, fallback);
    return value >= low && value <= high ? value : fallback;
}

static void configure(void)
{
    options.sideways = bounded(L"UpwardSidewaysMetres", 0.40f, 0.0f, 1.0f);
    options.camera = bounded(L"CameraScoreMultiplier", 0.75f, 0.0f, 1.0f);
    options.hold = bounded(L"TargetHoldSeconds", 0.15f, 0.01f, 1.0f);
}

/* Serialized IDs in Steam 1.5.80.0, in the same byte order as the loaded resource. */
static const BYTE player_id[] = {0x6f,0x23,0xdd,0x6a,0x57,0x16,0x4a,0x3e,0xb0,0x01,0xa2,0xba,0x74,0x77,0x31,0xe2};
static const BYTE view_curve_id[] = {0x80,0x40,0x4f,0xe3,0xa6,0x23,0x4d,0x1d,0xba,0x88,0xc7,0x38,0x52,0xa8,0x38,0xf0};
static const BYTE moves[][16] = {
    {0x86,0x19,0x58,0x74,0x4f,0xa8,0x45,0xa8,0x89,0xd5,0x3c,0xd1,0xd4,0x01,0x5d,0x4b},
    {0xe4,0x16,0xbe,0x0e,0xb3,0xc5,0x45,0xb2,0xa6,0x18,0xec,0x9d,0x68,0x36,0x3d,0x23}
};

enum {
    PLAYER_RESOURCE = 0x30, ALTERNATE_ATTACHMENT = 0x870,
    STANDARD_GRIP = 0x2d8, ALTERNATE_GRIP = 0xa58, GRIP_INDEX = 0x20,
    TARGET_CACHE = 0xd90, REMAINING_TIME = 0xec0, HAS_TARGET = 0xed0,
    RESOURCE_HOLD_DURATION = 0x1a0, ENTITY_WEAK_LINK = 0x60,
    QUERY_ENTITY = 0x40, QUERY_INDEX = 0x48, QUERY_CURVE = 0xd0, QUERY_TAIL = 0xec,
    SIDE_MIN = 0x8c, SIDE_MAX = 0x90, FIT_PREFIX = 0xa4
};

static BYTE *ptr(const BYTE *object, size_t offset) { return *(BYTE *const *)(object + offset); }
static BOOL matches(const BYTE *object, const BYTE id[16]) { return object && !memcmp(object + 8, id, 16); }

/* The classifier runs synchronously before the two search paths visit their
   candidates. Keep only this update's source. Nesting restores its caller. */
typedef struct {
    uintptr_t entity;
    int index;
} Grip;

typedef struct {
    BYTE *component;
    const BYTE *rock_query;
    Grip source, primed;
} ClimbTick;
static _Thread_local ClimbTick *tick;

static void (*game_update)(BYTE *, float);
static BYTE (*game_classify)(void *, const BYTE *);
typedef BYTE (*FitMove)(BYTE *, void *, const BYTE *, int, int, const BYTE *, const BYTE *);
static FitMove game_fit;
static float (*game_camera)(void *, const void *, const BYTE *, const void *);
static void *(*game_copy)(BYTE *, const BYTE *);

static BYTE classify(void *selector, const BYTE *query)
{
    BYTE result = game_classify(selector, query);
    if (tick) {
        /* Stock returns 2 only after checking the segment for a ladder first. */
        tick->rock_query = result == 2 ? query : NULL;
        if (tick->rock_query) {
            tick->source.entity = (uintptr_t)ptr(query, QUERY_ENTITY);
            tick->source.index = *(const int *)(query + QUERY_INDEX);
        }
    }
    return result;
}

static BOOL rock_query(const BYTE *query)
{
    return tick && query && tick->rock_query == query &&
           tick->source.entity == (uintptr_t)ptr(query, QUERY_ENTITY) &&
           tick->source.index == *(const int *)(query + QUERY_INDEX);
}

static BYTE fit_move(BYTE *move, void *annotation, const BYTE *candidate, int from, int to,
                     const BYTE *motion, const BYTE *query_tail)
{
    if (options.sideways != stock.sideways && tick && tick->rock_query &&
        query_tail == tick->rock_query + QUERY_TAIL && rock_query(tick->rock_query) &&
        (matches(move, moves[0]) || matches(move, moves[1])) &&
        *(float *)(move + SIDE_MIN) == -stock.sideways && *(float *)(move + SIDE_MAX) == stock.sideways) {
        /* The stock predicate reads the move through offset 0xa3 inclusive.
           It returns a Boolean and keeps no reference. All other criteria and
           the downstream animation use the game's own values. */
        _Alignas(16) BYTE local[FIT_PREFIX];
        memcpy(local, move, sizeof local);
        memcpy(local + SIDE_MIN, &(float){-options.sideways}, sizeof(float));
        memcpy(local + SIDE_MAX, &options.sideways, sizeof(float));
        return game_fit(local, annotation, candidate, from, to, motion, query_tail);
    }
    return game_fit(move, annotation, candidate, from, to, motion, query_tail);
}

static float score_view(void *context, const void *view, const BYTE *query, const void *candidate)
{
    float score = game_camera(context, view, query, candidate);
    if (options.camera != stock.camera && rock_query(query) && matches(ptr(query, QUERY_CURVE), view_curve_id))
        score *= options.camera;
    return score;
}

static BOOL same_grip(const BYTE *component, Grip source)
{
    const BYTE *grip = component + (component[ALTERNATE_ATTACHMENT] ? ALTERNATE_GRIP : STANDARD_GRIP);
    uintptr_t weak = (uintptr_t)ptr(grip, 0);
    return weak && weak - ENTITY_WEAK_LINK == source.entity && *(const int *)(grip + GRIP_INDEX) == source.index;
}

static void *copy_selection(BYTE *destination, const BYTE *source)
{
    void *result = game_copy(destination, source);
    if (tick && destination == tick->component + TARGET_CACHE)
        tick->primed = tick->rock_query && same_grip(tick->component, tick->source) ? tick->source : (Grip){0};
    return result;
}

static void update_climb(BYTE *component, float elapsed)
{
    ClimbTick state = {.component = component};
    ClimbTick *previous = tick;
    BYTE *resource = ptr(component, PLAYER_RESOURCE);
    tick = matches(resource, player_id) ? &state : NULL;
    game_update(component, elapsed);
    /* The game stores the full stock duration immediately after copying the
       selected move. Adjust a fresh, still-live cache once; leave countdowns
       and invalidation to the game. No pointer into a search escapes the tick. */
    if (state.primed.entity && component[HAS_TARGET] && same_grip(component, state.primed) &&
        *(float *)(resource + RESOURCE_HOLD_DURATION) == stock.hold &&
        *(float *)(component + REMAINING_TIME) == stock.hold)
        memcpy(component + REMAINING_TIME, &options.hold, sizeof(float));
    tick = previous;
}

static BOOL matches_build(const BYTE *base)
{
    /* Verify entry prologues plus the caller layouts and native consumers on
       which our field interpretations depend, including both search paths. */
    return !memcmp(base + 0xf45f10, "\x40\x56\xb8\x60\x1c\x00\x00", 7) &&
           !memcmp(base + 0xf426c0, "\x48\x83\xec\x28\x83\xba\xbc\x00\x00\x00\x00", 11) &&
           !memcmp(base + 0xf40520, "\x48\x8b\xc4\x48\x89\x58\x08", 7) &&
           !memcmp(base + 0xf425c0, "\x40\x53\x48\x83\xec\x20\x49\x8b\x98\xd0\x00\x00\x00", 13) &&
           !memcmp(base + 0xf2f300, "\x48\x89\x5c\x24\x08", 5) &&
           !memcmp(base + 0xf42249, "\x48\x8d\x81\xec\x00\x00\x00\x48\x89\x44\x24\x30", 12) &&
           !memcmp(base + 0xf405f7, "\xc5\xf8\x2f\x91\x8c\x00\x00\x00", 8) &&
           !memcmp(base + 0xf48b48, "\xc5\xfa\x11\xb3\x30\x01\x00\x00", 8) &&
           !memcmp(base + 0xf429a5, "\xe8\x16\xfd\xff\xff", 5) &&
           !memcmp(base + 0xf43393, "\xe8\x28\xf3\xff\xff", 5);
}

static void start(void)
{
    BYTE *base = supported_image();
    if (!base) return;
    configure();
    if (options.sideways == stock.sideways && options.camera == stock.camera && options.hold == stock.hold)
        return;
    if (!matches_build(base) || MH_Initialize() != MH_OK)
        return;
    if (MH_CreateHook(base + 0xf45f10, update_climb, (void **)&game_update) != MH_OK ||
        MH_CreateHook(base + 0xf426c0, classify, (void **)&game_classify) != MH_OK ||
        (options.sideways != stock.sideways && MH_CreateHook(base + 0xf40520, fit_move, (void **)&game_fit) != MH_OK) ||
        (options.camera != stock.camera && MH_CreateHook(base + 0xf425c0, score_view, (void **)&game_camera) != MH_OK) ||
        (options.hold != stock.hold && MH_CreateHook(base + 0xf2f300, copy_selection, (void **)&game_copy) != MH_OK) ||
        MH_EnableHook(MH_ALL_HOOKS) != MH_OK)
        MH_Uninitialize();
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
