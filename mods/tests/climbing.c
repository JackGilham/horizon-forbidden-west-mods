#include "../ClimbingAssist/ClimbingAssist.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

/* Drive the ordinary update -> classification -> scoring -> cache-copy chain
   with synthetic inputs. Read actual hook sites from a non-executable mapping. */
static BYTE actor[0x1300], resource[0x300], query[0x100], curve[80], move[0x120];
static BYTE target[0x50], motion[0x50], annotation[32], other_query[sizeof query];
static BYTE nested_actor[sizeof actor], other_resource[sizeof resource];
static BYTE terrain, got_fit;
static float got_score, original_time;
static BOOL prime, nested, switch_grip, cancel, clearance, replace_query;

static void link_at(BYTE *buffer, size_t offset, const void *value)
{
    memcpy(buffer + offset, &value, sizeof value);
}

static BYTE fixture_class(void *selector, const BYTE *source)
{
    assert(selector == annotation && (source == query || source == other_query));
    return terrain;
}

static BYTE fixture_fit(BYTE *record, void *context, const BYTE *candidate, int from, int to,
                        const BYTE *clip, const BYTE *tail)
{
    assert(context == annotation && candidate == target && clip == motion && from == 0 && to == 1);
    assert(tail == query + QUERY_TAIL);
    assert(!memcmp(record, move, SIDE_MIN));
    assert(!memcmp(record + SIDE_MAX + 4, move + SIDE_MAX + 4, FIT_PREFIX - SIDE_MAX - 4));
    float x = *(const float *)(candidate + 0x30) - *(const float *)(clip + 0x30);
    return clearance && x >= *(float *)(record + SIDE_MIN) && x <= *(float *)(record + SIDE_MAX);
}

static float fixture_camera(void *context, const void *view, const BYTE *input, const void *candidate)
{
    assert(context == annotation && view == motion && input == query && candidate == target);
    return -8.0f;
}

static void *fixture_copy(BYTE *destination, const BYTE *source)
{
    assert(destination == actor + TARGET_CACHE && source == target);
    return destination;
}

static void fixture_update(BYTE *component, float elapsed)
{
    if (component == nested_actor) {
        assert(!tick);
        return;
    }
    assert(component == actor && elapsed == 0.01f);
    classify(annotation, query);
    if (nested) {
        ClimbTick *outer = tick;
        update_climb(nested_actor, elapsed);
        assert(tick == outer);
    }
    got_score = score_view(annotation, motion, query, target);
    got_fit = fit_move(move, annotation, target, 0, 1, motion, query + QUERY_TAIL);
    if (prime) {
        assert(copy_selection(actor + TARGET_CACHE, target) == actor + TARGET_CACHE);
        memcpy(actor + REMAINING_TIME, &original_time, sizeof(float));
        actor[HAS_TARGET] = !cancel;
    }
    if (replace_query) {
        link_at(other_query, QUERY_ENTITY, other_resource);
        classify(annotation, other_query);
    }
    if (switch_grip) ++*(int *)(actor + STANDARD_GRIP + GRIP_INDEX);
}

static void run(BYTE want_fit, float want_score, float want_time)
{
    update_climb(actor, 0.01f);
    assert(!tick && got_fit == want_fit && got_score == want_score);
    assert(*(float *)(actor + REMAINING_TIME) == want_time);
    assert(*(float *)(move + SIDE_MIN) == -0.30f && *(float *)(move + SIDE_MAX) == 0.30f);
}

static void exercise(void)
{
    game_update = fixture_update;
    game_classify = fixture_class;
    game_fit = fixture_fit;
    game_camera = fixture_camera;
    game_copy = fixture_copy;
    options = (ClimbSettings){0.40f, 0.75f, 0.15f};
    memcpy(move + 8, moves[0], 16);
    memcpy(curve + 8, view_curve_id, 16);
    memcpy(resource + 8, player_id, 16);
    link_at(actor, PLAYER_RESOURCE, resource);
    link_at(nested_actor, PLAYER_RESOURCE, other_resource);
    link_at(query, QUERY_CURVE, curve);
    link_at(query, QUERY_ENTITY, resource);
    link_at(actor, STANDARD_GRIP, resource + ENTITY_WEAK_LINK);
    link_at(actor, ALTERNATE_GRIP, resource + ENTITY_WEAK_LINK);
    *(int *)(actor + STANDARD_GRIP + GRIP_INDEX) = *(int *)(actor + ALTERNATE_GRIP + GRIP_INDEX) = 5;
    *(int *)(query + QUERY_INDEX) = 5;
    *(float *)(move + SIDE_MIN) = -0.30f;
    *(float *)(move + SIDE_MAX) = 0.30f;
    *(float *)(resource + RESOURCE_HOLD_DURATION) = original_time = 0.30f;
    *(float *)(target + 0x30) = 0.35f;
    terrain = 2;
    prime = clearance = nested = TRUE;
    run(1,-6,0.15f);
    memcpy(move + 8, moves[1], 16);
    *(float *)(target + 0x30) = -0.35f;
    actor[ALTERNATE_ATTACHMENT] = 1;
    run(1,-6,0.15f);
    actor[ALTERNATE_ATTACHMENT] = 0;
    replace_query = TRUE;
    run(1,-6,0.15f);
    replace_query = FALSE;
    switch_grip = TRUE;
    run(1,-6,0.30f);
    switch_grip = FALSE;
    run(1,-6,0.30f); /* Stale segment index at copy time. */
    --*(int *)(actor + STANDARD_GRIP + GRIP_INDEX);
    cancel = TRUE;
    run(1,-6,0.30f);
    cancel = FALSE;
    prime = FALSE;
    *(float *)(actor + REMAINING_TIME) = 0.09f;
    run(1,-6,0.09f);
    prime = TRUE;
    terrain = 1; run(0,-8,0.30f); /* Ladder. */
    terrain = 0; run(0,-8,0.30f); /* Ordinary hang. */
    terrain = 2;
    options = stock;
    run(0,-8,0.30f);
    options = (ClimbSettings){0.40f, 0.75f, 0.70f};
    clearance = FALSE; run(0,-6,0.70f);
    clearance = TRUE;
    move[8] ^= 1; run(0,-6,0.70f); move[8] ^= 1;
    curve[8] ^= 1; run(1,-8,0.70f); curve[8] ^= 1;
    resource[8] ^= 1; run(0,-8,0.30f); resource[8] ^= 1;
    *(float *)(target + 0x30) = 0.41f; run(0,-6,0.70f);
}

static void verify_sites(const char *filename)
{
    HANDLE file = CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE section = CreateFileMappingW(file, NULL, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, NULL);
    assert(section);
    BYTE *image = MapViewOfFile(section, FILE_MAP_READ, 0, 0, 0);
    assert(image && matches_build(image));
    /* Verify the exact pinned MinHook can relocate each entry. These private
       copies contain just the first 32 bytes. No game code is called. */
    const size_t sites[] = {0xf45f10, 0xf426c0, 0xf40520, 0xf425c0, 0xf2f300};
    BYTE *copies = VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(copies);
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i)
        memcpy(copies + 64*i, image + sites[i], 32);
    DWORD old;
    assert(VirtualProtect(copies, 4096, PAGE_EXECUTE_READ, &old));
    assert(MH_Initialize() == MH_OK);
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i) {
        void *original = NULL;
        assert(MH_CreateHook(copies + 64*i, fixture_copy, &original) == MH_OK && original);
    }
    assert(MH_EnableHook(MH_ALL_HOOKS) == MH_OK && MH_Uninitialize() == MH_OK);
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i)
        assert(!memcmp(copies + 64*i, image + sites[i], 32));
    VirtualFree(copies,0,MEM_RELEASE);
    UnmapViewOfFile(image);
    CloseHandle(section);
    CloseHandle(file);
}

int main(int argc, char **argv)
{
    assert(argc == 5);
    configure();
    assert(options.sideways == strtof(argv[2], NULL) && options.camera == strtof(argv[3], NULL) &&
           options.hold == strtof(argv[4], NULL));
    verify_sites(argv[1]);
    exercise();
    puts("Configuration, stock hook sites, relocation, rock selection and cache tests passed.");
    return 0;
}
