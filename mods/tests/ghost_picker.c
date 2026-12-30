/* Exercise the decisions, bindings and layout used by the native picker. */
#include "../GhostProgression/Picker.c"
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>

GhostObject ghost_image;
static BYTE players[2];
static int player, earned, ranks[GHOST_STAT_COUNT], writes;
static unsigned generation;

GhostObject ghost_actor(void) { return players + player; }
unsigned ghost_generation(void) { return generation; }
void ghost_append_text(GhostObject value, const char *label)
{
    snprintf((char *)value, 180, "%s", label);
}
bool ghost_account(GhostObject actor, int *points, int out[GHOST_STAT_COUNT], int *available)
{
    if (actor != ghost_actor()) return false;
    *points = earned;
    memcpy(out, ranks, sizeof ranks);
    return ghost_balance(*points, out, available);
}
bool ghost_change(GhostObject actor, int stat, int delta, int rank, int before, unsigned epoch)
{
    int count, current[GHOST_STAT_COUNT], left;
    if (epoch != generation || !ghost_account(actor, &count, current, &left) || before != count ||
        rank != current[stat] || (delta == 1 ? left == 0 : rank == 0)) return false;
    ranks[stat] += delta;
    ++generation;
    ++writes;
    return true;
}

static char last_log[128];
void ghost_menu_log(const char *line)
{
    assert(strlen(line) < sizeof last_log);
    strcpy(last_log, line);
}

/* One Notebook's worth of stock art. Its memory becomes inaccessible once the
   Notebook closes, so any use of a borrowed pointer after that faults. */
typedef struct {
    _Alignas(16) BYTE item[ART_COUNT][0x40], icon[GHOST_STAT_COUNT][0x40];
    _Alignas(16) BYTE tag[0x60], resource[0x20];
} Notebook;
static Notebook *donor;
void ghost_find_art(GhostObject resource, GhostArt *art)
{
    assert(donor && resource == donor->resource);
    *art = (GhostArt){.found = ART_COUNT};
    for (int i = 0; i < ART_COUNT; ++i) art->item[i] = donor->item[i];
}
void ghost_find_icons(GhostObject actor, GhostObject icons[GHOST_STAT_COUNT])
{
    assert(actor == ghost_actor());
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) icons[i] = donor ? donor->icon[i] : NULL;
}

static bool read_flag(enum Field f, int slot)
{
    BYTE object[32] = {0};
    _Alignas(8) BYTE out[16] = {0};
    object[20] = (BYTE)f;
    object[21] = (BYTE)slot;
    assert(evaluate(object, NULL, NULL, NULL, out) && *(int *)out == 1);
    return out[4] != 0;
}

static void check_text(enum Field field, int slot, const char *expected)
{
    BYTE binding_data[32] = {0}, text[180] = {0};
    binding_data[20] = (BYTE)field;
    binding_data[21] = (BYTE)slot;
    assert(evaluate(binding_data, NULL, NULL, NULL, text));
    assert(strcmp((const char *)text, expected) == 0);
}

static int node_of(int stat)
{
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) if (nodes[i].stat == stat) return i;
    abort();
}

/* Exactly one state layer is visible on each node and each level bar. */
static void check_layers(void)
{
    int trees_shown = 0;
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) {
        assert(read_flag(LEARNED, i) + read_flag(AVAILABLE, i) + read_flag(LOCKED, i) == 1);
        assert(read_flag(LEARNED, i) != read_flag(UNLEARNED, i) && read_flag(FOCUSED, i) != read_flag(UNFOCUSED, i));
    }
    for (int i = 0; i < FULL_LEVELS; ++i) assert(read_flag(BAR_FILLED, i) != read_flag(BAR_EMPTY, i));
    for (int i = 0; i < TREE_COUNT; ++i) trees_shown += read_flag(TREE_PAINT, i);
    assert(trees_shown == 1 && read_flag(CAN_SPEND, 0) != read_flag(CANNOT_SPEND, 0));
}

static void test_choices(void)
{
    /* The page may reorder stats but must offer each saved one exactly once. */
    unsigned offered = 0;
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) offered |= 1u << nodes[i].stat;
    assert(offered == (1u << GHOST_STAT_COUNT) - 1);
    ghost_picker_begin();
    assert(view.valid && !view.available && !read_flag(CAN_SPEND, 0));
    check_text(TITLE, 0, "Ghost Levels");
    check_text(BALANCE, 0, "0 Ghost Points");
    check_text(STATUS, 0, "Reach Level 61 to Earn a Ghost Point");
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) {
        assert(picker_apply(SELECT_NODE, i, i) == (i != 0));
        check_text(NODE_NAME, i, ghost_options[nodes[i].stat].name);
        check_text(CARD_NAME, 0, ghost_options[nodes[i].stat].name);
        check_text(CARD_TREE, 0, trees[nodes[i].tree].name);
        check_text(DESCRIPTION, 0, ghost_options[nodes[i].stat].description);
        check_text(NODE_LEVEL, i, "LVL 0");
        assert(read_flag(FOCUSED, i) && read_flag(LOCKED, i) && !read_flag(CAN_REFUND, 0));
        check_layers();
        assert(!picker_apply(SPEND_POINT, 0, i) && !picker_apply(REFUND_POINT, 0, i));
    }
    assert(!writes);
    ghost_picker_end();
    earned = 2;
    ghost_picker_begin();
    int bow = node_of(GHOST_BOW), health = node_of(GHOST_HEALTH);
    assert(view.selected == health && view.available == 2 && read_flag(AVAILABLE, bow));
    check_text(LEVEL, 0, "LVL 0");
    check_text(BONUS, 0, "No bonus yet");
    check_text(NEXT_LEVEL, 0, "LVL 1");
    check_text(NEXT_BONUS, 0, "+30 maximum health");
    check_text(STATUS, 0, "");
    assert(!picker_apply(SELECT_NODE, health, bow));
    assert(!picker_apply(SPEND_POINT, 0, bow) && !writes);
    assert(!picker_apply(SELECT_NODE, -1, -1));
    assert(read_flag(CAN_SPEND_NODE, health) && !read_flag(CAN_SPEND_NODE, bow));
    assert(picker_apply(SELECT_NODE, bow, bow) && !writes);
    assert(read_flag(CAN_SPEND_NODE, bow) && !read_flag(CAN_SPEND_NODE, health));
    /* A button held on another node cannot spend on the selected one. */
    assert(!picker_apply(SPEND_NODE, health, bow) && !picker_apply(WATCH_POINTER, bow, bow) && !writes);
    assert(picker_apply(SPEND_NODE, bow, bow));
    assert(view.available == 1 && view.rank[GHOST_BOW] == 1 && read_flag(CAN_REFUND, 0) && read_flag(LEARNED, bow));
    assert(read_flag(BAR_FILLED, 0) && read_flag(BAR_EMPTY, 1));
    check_layers();
    check_text(BALANCE, 0, "1 Ghost Point");
    check_text(BONUS, 0, "+4% bow impact damage");
    check_text(NEXT_BONUS, 0, "+8% bow impact damage");
    assert(picker_apply(SPEND_POINT, 0, bow) && view.available == 0 && !read_flag(CAN_SPEND, 0));
    assert(!read_flag(CAN_SPEND_NODE, bow) && !picker_apply(SPEND_NODE, bow, bow));
    check_text(NODE_LEVEL, bow, "LVL 2");
    check_text(STATUS, 0, "Not Enough Ghost Points");
    check_layers();
    assert(!picker_apply(SPEND_POINT, 0, bow));
    assert(picker_apply(REFUND_POINT, 0, bow) && view.available == 1);
    assert(ranks[GHOST_BOW] == 1 && writes == 3);
    player = 1;
    assert(!picker_apply(REFUND_POINT, 0, bow) && !read_flag(CAN_REFUND, 0));
    player = 0;
    ++generation; /* Restored a different save onto the same actor. */
    assert(!picker_apply(SPEND_POINT, 0, bow) && !read_flag(CAN_SPEND, 0) && read_flag(LOCKED, bow));
    check_text(STATUS, 0, "Reopen Ghost Levels to read the current save");
    check_layers();
    ghost_picker_begin();
    assert(view.available == 1 && view.rank[GHOST_BOW] == 1);
    ghost_picker_end();
    assert(!picker_apply(SPEND_POINT, 0, health) && writes == 3);
}

typedef struct {
    const Type *type;
    _Alignas(16) BYTE data[0x260];
} TestResource;

static const Type *types[] = {&panel_type, &grid_type, &cell_type, &text_type, &image_type, &shader_type,
                              &string_type, &bool_type, &number_type, &texture_type, &style_type, &styles_type,
                              &action_type, &event_type, &input_type};
static int live, attempts, fail_at, shaders;
static GhostObject allocate_resource(GhostObject descriptor)
{
    if (++attempts == fail_at) return NULL;
    TestResource *obj = calloc(1, sizeof *obj);
    assert(obj);
    for (size_t i = 0; i < ARRAYSIZE(types); ++i) {
        if (ghost_image + types[i]->descriptor != descriptor) continue;
        obj->type = types[i];
        *(GhostObject *)obj->data = ghost_image + types[i]->vtable;
        ++live;
        return obj->data;
    }
    abort();
}
static void push(RefArray *array, GhostObject resource)
{
    array->items = realloc(array->items, (array->count + 1u) * sizeof *array->items);
    assert(array->items);
    array->items[array->count++] = resource;
    array->capacity = array->count;
}
/* A stock effect starts in the resource that names it. */
static void start_effect(GhostObject resource)
{
    assert(is_type(resource, shader_type) && ghost_ref(resource, 0x1e0) && !ghost_ref(resource, 0x1e8));
    *(GhostObject *)(resource + 0x1e8) = resource;
    ++shaders;
}

static int holds;
static GhostObject last_router;
static void count_holds(GhostObject router) { ++holds; last_router = router; }
static GhostObject found_grid;
static int refreshed;
static GhostObject find_grid(GhostObject panel, const BYTE *id)
{
    assert(ghost_picker_is_shell(ghost_ref(panel, 0x50)) && !memcmp(id, ghost_picker_grid_id, 16));
    return found_grid;
}
static void count_refresh(GhostObject data, GhostObject tag) { assert(data && tag); ++refreshed; }
/* Send one native entry point of the test image to a C function. */
static void replace_native(unsigned offset, void *function)
{
    DWORD old;
    memcpy(ghost_image + offset, "\x48\xb8", 2); /* mov rax, function; jmp rax */
    memcpy(ghost_image + offset + 2, &function, sizeof function);
    memcpy(ghost_image + offset + 10, "\xff\xe0", 2);
    assert(VirtualProtect(ghost_image + offset, 12, PAGE_EXECUTE_READWRITE, &old));
}

static bool borrowed(GhostObject r)
{
    return donor && r >= (GhostObject)donor && r < (GhostObject)(donor + 1);
}
static void drop(GhostObject resource);
static void drop_array(GhostObject resource, unsigned offset)
{
    RefArray *array = (RefArray *)(resource + offset);
    for (int i = 0; i < array->count; ++i) drop(array->items[i]);
    free(array->items);
}
static bool container(const Type *type)
{
    return type == &panel_type || type == &grid_type || type == &cell_type || type == &shader_type;
}
static void drop(GhostObject resource)
{
    if (!resource) return;
    LONG left = InterlockedDecrement((volatile LONG *)(resource + 0x18));
    assert(left >= 0);
    if (borrowed(resource)) { assert(left); return; }
    if (left) return;
    TestResource *obj = (TestResource *)(resource - offsetof(TestResource, data));
    const Type *type = obj->type;
    if (container(type) || type == &text_type || type == &image_type) {
        drop(ghost_ref(resource, 0x38));
        drop(ghost_ref(resource, 0x40));
        drop(ghost_ref(resource, 0x48));
        drop_array(resource, 0x1a0);
        if (container(type)) drop_array(resource, 0x1d0);
        else drop(ghost_ref(resource, 0x1d0));
        if (type == &shader_type) drop(ghost_ref(resource, 0x1e0));
        if (type == &grid_type) drop(ghost_ref(resource, 0x1f0));
    } else if (type == &event_type || type == &input_type) {
        drop_array(resource, 0x38);
        drop(ghost_ref(resource, 0x58));
        if (type == &input_type) {
            drop(ghost_ref(resource, 0x68));
            drop(ghost_ref(resource, 0x88));
            drop(ghost_ref(resource, 0x70));
            drop(ghost_ref(resource, 0x78));
        }
    } else if (type == &style_type || type == &texture_type) drop(ghost_ref(resource, 0x20));
    else if (type == &styles_type) drop_array(resource, 0x20);
    free(obj);
    --live;
}

static Notebook *open_notebook(void)
{
    Notebook *book = VirtualAlloc(NULL, sizeof *book, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(book);
    for (int i = 0; i < ART_COUNT; ++i) *(LONG *)(book->item[i] + 0x18) = 1;
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) *(LONG *)(book->icon[i] + 0x18) = 1;
    /* The stock skill images are also laid out as children of our page. */
    for (int i = ART_BACKDROP; i <= ART_BACKDROP_LAST; ++i)
        *(GhostObject *)book->item[i] = ghost_image + image_type.vtable;
    *(GhostObject *)(book->tag + 0x50) = book->resource;
    return donor = book;
}
static void check_returned(const Notebook *book)
{
    for (int i = 0; i < ART_COUNT; ++i) assert(*(LONG *)(book->item[i] + 0x18) == 1);
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) assert(*(LONG *)(book->icon[i] + 0x18) == 1);
}
static void close_notebook(Notebook *book)
{
    check_returned(book);
    DWORD old;
    assert(VirtualProtect(book, sizeof *book, PAGE_NOACCESS, &old));
}

static RefArray *children_of(GhostObject r) { return (RefArray *)(r + 0x1d0); }
static RefArray *events_of(GhostObject r) { return (RefArray *)(r + 0x1a0); }
static GhostObject body_of(GhostObject shell)
{
    RefArray *contents = children_of(shell);
    GhostObject body = contents->items[contents->count - 1];
    assert(role(body, panel_type, body_id));
    return body;
}

/* An input runs its command, then the matching native sound. A hold also sets
   its length and stops after one point. */
static void check_input(GhostObject event, int function, int command, int enabled, GhostObject back, int sound)
{
    bool hold = command == SPEND_POINT || command == SPEND_NODE;
    assert(is_type(event, input_type) && *(int *)(event + 0x60) == function && event[0x80]);
    assert(ghost_ref(event, 0x28) == ghost_image + 0x20073f0);
    assert(*(int *)(event + 0x64) == (hold ? 2 : 0) && !ghost_ref(event, 0x70) == (command == SPEND_NODE));
    assert(!ghost_ref(event, 0x68) == !hold && !ghost_ref(event, 0x88) == !hold);
    if (hold) {
        BYTE seconds[180] = {0};
        GhostObject time = ghost_ref(event, 0x68), again = ghost_ref(event, 0x88);
        assert(is_type(again, bool_type) && !again[0x20] && time[20] == HOLD_SECONDS);
        assert(evaluate(time, NULL, NULL, NULL, seconds) && !strcmp((char *)seconds, "1"));
    }
    RefArray *actions = (RefArray *)(event + 0x38);
    assert(actions->count == (donor ? 2 : 1) && (!donor || actions->items[1] == donor->item[sound]));
    if (back) assert(actions->items[0] == back && !ghost_ref(event, 0x58));
    else assert(actions->items[0][20] == command && ghost_ref(event, 0x58)[20] == enabled);
}

typedef struct { GhostObject grid; int cells, texts, images, shaders; } Found;
static void check_visuals(GhostObject visual, GhostObject parent, Found *found)
{
    if (borrowed(visual)) return;
    int x = *(int *)(visual + 0x60), y = *(int *)(visual + 0x64);
    int w = *(int *)(visual + 0x6c), h = *(int *)(visual + 0x78);
    assert(w > 0 && h > 0 && !visual[0x70] && !visual[0x7c]);
    /* The page centres itself and the native grid positions its cells. */
    if (x == INT_MIN) assert(y == INT_MIN && (!parent || is_type(parent, grid_type)));
    else assert(x >= 0 && y >= 0 && x + w <= *(int *)(parent + 0x6c) && y + h <= *(int *)(parent + 0x78));
    if (is_type(visual, text_type)) {
        ++found->texts;
        assert(ghost_ref(visual, 0x1d0)[20] < FOCUSED);
        GhostObject style = ghost_ref(visual, 0x40);
        if (!donor) { assert(!style); return; }
        if (is_type(style, style_type)) { assert(borrowed(ghost_ref(style, 0x20))); return; }
        assert(is_type(style, styles_type));
        RefArray *classes = (RefArray *)(style + 0x20);
        assert(classes->count > 1);
        for (int i = 0; i < classes->count; ++i) {
            assert(is_type(classes->items[i], style_type) && borrowed(ghost_ref(classes->items[i], 0x20)));
            /* A color must follow the font whose color it replaces. */
            if (i) assert(ghost_ref(classes->items[i - 1], 0x20) < ghost_ref(classes->items[i], 0x20));
        }
        return;
    }
    if (is_type(visual, image_type)) {
        ++found->images;
        assert(donor && visual[0x200] == 1 && visual[0x20b] == 255 && !visual[0x190]);
        assert(is_type(ghost_ref(visual, 0x1d0), texture_type) && borrowed(ghost_ref(ghost_ref(visual, 0x1d0), 0x20)));
        return;
    }
    if (is_type(visual, shader_type)) {
        ++found->shaders;
        assert(ghost_ref(visual, 0x1e8) == visual);
    }
    if (is_type(visual, grid_type)) {
        assert(!found->grid && !memcmp(visual + 8, ghost_picker_grid_id, 16));
        found->grid = visual;
        /* The cells fill the grid exactly, so it never scrolls. */
        RefArray *cells = children_of(visual);
        assert(cells->count == GHOST_STAT_COUNT);
        float columns = *(float *)(ghost_ref(visual, 0x1f0) + 0x20);
        int rows = (cells->count + (int)columns - 1) / (int)columns;
        assert(columns == COLUMNS && COLUMNS * CELL_WIDTH == w && rows * CELL_HEIGHT == h);
    }
    if (is_type(visual, cell_type)) {
        RefArray *events = events_of(visual);
        assert(events->count == 3 && is_type(events->items[0], event_type));
        assert(ghost_ref(events->items[0], 0x28) == ghost_image + 0x2008050);
        RefArray *actions = (RefArray *)(events->items[0] + 0x38);
        assert(actions->count == 1 && actions->items[0][20] == SELECT_NODE && actions->items[0][21] == found->cells);
        check_input(events->items[1], 36, SPEND_NODE, CAN_SPEND_NODE, NULL, ART_SOUND_ACCEPT);
        assert(((RefArray *)(events->items[1] + 0x38))->items[0][21] == found->cells);
        assert(ghost_ref(events->items[1], 0x58)[21] == found->cells);
        /* A lone custom action leaves the event for the grid's own handling. */
        GhostObject enter = events->items[2];
        actions = (RefArray *)(enter + 0x38);
        assert(is_type(enter, input_type) && *(int *)(enter + 0x60) == 33 && !*(int *)(enter + 0x64));
        assert(!ghost_ref(enter, 0x58) && !ghost_ref(enter, 0x70));
        assert(actions->count == 1 && actions->items[0][20] == WATCH_POINTER);
        ++found->cells;
    }
    RefArray *children = children_of(visual);
    for (int i = 0; i < children->count; ++i) check_visuals(children->items[i], visual, found);
}

static GhostObject check_page(GhostObject shell, GhostObject back)
{
    Found found = {0};
    assert(ghost_picker_is_shell(shell) && *(LONG *)(shell + 0x18) == 1 && !ghost_picker_is_shell(body_of(shell)));
    assert(is_type(ghost_ref(shell, 0x48), bool_type) && !ghost_ref(shell, 0x48)[0x20] && shell[0x170]);
    check_visuals(shell, NULL, &found);
    assert(found.grid && found.cells == GHOST_STAT_COUNT && found.texts == 4 * GHOST_STAT_COUNT + 12);
    int backdrop = children_of(shell)->count - 1;
    if (donor) {
        assert(backdrop == 5 && found.shaders == 2);
        assert(found.images == 8 * GHOST_STAT_COUNT + TREE_COUNT + 2 + 2 * FULL_LEVELS + 1);
        for (int i = 0; i < backdrop; ++i) assert(children_of(shell)->items[i] == donor->item[ART_BACKDROP + i]);
    } else assert(!backdrop && !found.shaders && !found.images);
    RefArray *events = events_of(body_of(shell)), *spend = events_of(found.grid);
    assert(events->count == 2 && spend->count == (donor ? 2 : 1));
    check_input(events->items[0], 21, REFUND_POINT, CAN_REFUND, NULL, ART_SOUND_REFUND);
    check_input(events->items[1], 14, SELECT_NODE, 0, back, ART_SOUND_BACK);
    check_input(spend->items[spend->count - 1], 12, SPEND_POINT, CAN_SPEND, NULL, ART_SOUND_ACCEPT);
    if (donor) {
        assert(is_type(spend->items[0], event_type) && ghost_ref(spend->items[0], 0x28) == ghost_image + 0x2007d90);
        assert(((RefArray *)(spend->items[0] + 0x38))->items[0] == donor->item[ART_SOUND_MOVE]);
    }
    return found.grid;
}

static void test_layout(void)
{
    new_resource = allocate_resource;
    release_resource = drop;
    append_resource = push;
    prepare_shader = start_effect;
    register_holds = count_holds;
    GhostObject back = allocate_resource(ghost_image + action_type.descriptor), shell = NULL;
    retain(back);
    Notebook *first = open_notebook();
    /* Fail each allocation in turn. One fully built invisible page should be
       published, and partial construction must release every temporary. */
    for (fail_at = 1; fail_at < (int)ARRAYSIZE(((Build *)0)->owned); ++fail_at) {
        attempts = 0;
        shell = ghost_picker_content(first->tag, back);
        if (shell) break;
        assert(live == 1 && *(LONG *)(back + 0x18) == 1);
        check_returned(first);
    }
    printf("The page uses %d resources.\n", attempts);
    fail_at = -1;
    assert(shell && !last_log[0]);
    GhostObject grid = check_page(shell, back), body = body_of(shell);

    /* Notebook hotkeys can dismiss a menu between queuing and handling input. */
    _Alignas(8) BYTE tag[0x60] = {0}, menu[0xb0] = {0}, router[0x50] = {0};
    BYTE action[24] = {0}, input[0x20] = {0};
    *(GhostObject *)(tag + 0x50) = shell;
    *(GhostObject *)(menu + 0x90) = router;
    action[20] = SPEND_POINT;
    ghost_picker_begin();
    int before = writes;
    execute(action, menu, tag, input);
    *(GhostObject *)(router + 0x48) = menu; /* A different modal now owns input. */
    execute(action, menu, tag, input);
    assert(!input[0x14] && writes == before);
    ghost_picker_end();

    _Alignas(8) BYTE live_body[0x60] = {0}, live_caption[0x60] = {0}, live_grid[0x100] = {0};
    GhostObject body_tags[] = {live_body}, inner_tags[] = {live_caption, live_grid};
    *(GhostObject *)(live_body + 0x50) = body;
    *(GhostObject *)(live_body + 0x30) = tag;
    *(GhostObject *)(live_caption + 0x50) = children_of(body)->items[0];
    *(GhostObject *)(live_caption + 0x30) = live_body;
    *(GhostObject *)(live_grid + 0x50) = grid;
    *(GhostObject *)(live_grid + 0x30) = live_body;
    *(RefArray *)(tag + 0x20) = (RefArray){1, 1, body_tags};
    *(RefArray *)(live_body + 0x20) = (RefArray){2, 2, inner_tags};
    *(GhostObject *)(router + 0x48) = tag;
    assert(!ghost_picker_is_grid(live_grid) && !ghost_picker_is_grid(NULL));
    *(GhostObject *)live_grid = ghost_image + 0x18420b8;
    assert(ghost_picker_is_grid(live_grid) && ghost_picker_contains_tag(tag, live_grid));
    *(int *)(live_grid + 0xf0) = 7;
    assert(ghost_picker_grid_index(live_grid) == 7);
    assert(ghost_picker_contains_tag(tag, live_caption) && !ghost_picker_contains_tag(tag, (GhostObject)first));
    GhostObject refund = ((RefArray *)(events_of(body)->items[0] + 0x38))->items[0];
    GhostObject spend = ((RefArray *)(events_of(grid)->items[1] + 0x38))->items[0];
    assert(owns_action(live_caption, tag, refund) && !owns_action(live_caption, tag, spend));
    assert(owns_action(live_grid, tag, spend) && !owns_action(live_grid, tag, (GhostObject)first));
    /* Only a cleared record needs its page's holds registered again. */
    _Alignas(8) BYTE live_cell[0x60] = {0}, record[0x70] = {0}, *devices = calloc(1, 0x4a80);
    GhostObject cell = children_of(grid)->items[7], cell_tags[] = {live_cell};
    GhostObject watch = ((RefArray *)(events_of(cell)->items[2] + 0x38))->items[0];
    GhostObject hold = ((RefArray *)(events_of(cell)->items[1] + 0x38))->items[0];
    GhostObject select = ((RefArray *)(events_of(cell)->items[0] + 0x38))->items[0];
    assert(devices);
    *(GhostObject *)(live_cell + 0x50) = cell;
    *(GhostObject *)(live_cell + 0x30) = live_grid;
    *(RefArray *)(live_grid + 0x20) = (RefArray){1, 1, cell_tags};
    ghost_picker_begin();
    execute(watch, menu, live_cell, input);
    *(GhostObject *)(menu + 0xa8) = devices;
    execute(watch, menu, live_cell, input);
    *(GhostObject *)(devices + 0x4a28) = record;
    execute(watch, menu, live_cell, input);
    assert(holds == 1 && last_router == router);
    *(GhostObject *)(record + 8) = live_cell + 0x38;
    execute(watch, menu, live_cell, input);
    assert(holds == 2);
    *(GhostObject *)(record + 0x28) = menu;
    execute(watch, menu, live_cell, input);
    assert(holds == 2 && !input[0x14] && writes == before);
    free(devices);
    /* A hold spends only on the node that the page shows as selected. */
    replace_native(0x3ba4c0, (void *)find_grid);
    replace_native(0x393e30, (void *)count_refresh);
    found_grid = live_grid;
    *(GhostObject *)(menu + 0xa0) = menu;
    execute(hold, menu, live_cell, input);
    assert(input[0x14] && writes == before && !refreshed);
    input[0x14] = 0;
    execute(select, menu, live_cell, input);
    assert(view.selected == 7 && refreshed && !input[0x14]);
    int balance = view.available;
    assert(balance > 0 && read_flag(CAN_SPEND_NODE, 7));
    execute(hold, menu, live_cell, input);
    assert(input[0x14] && writes == before + 1 && view.available == balance - 1 && ranks[nodes[7].stat] == 1);
    execute(refund, menu, live_body, input);
    assert(writes == before + 2 && !ranks[nodes[7].stat]);
    before = writes;
    input[0x14] = 0;
    ghost_picker_end();
    *(GhostObject *)(menu + 0xa8) = *(GhostObject *)(menu + 0xa0) = NULL;
    /* Neither a retired tag nor a retired action from that tag may be read. */
    ghost_picker_begin();
    execute((GhostObject)first, menu, (GhostObject)first, input);
    execute((GhostObject)first, menu, live_body, input);
    ghost_picker_refresh(menu, (GhostObject)first);
    assert(!input[0x14] && writes == before);
    ghost_picker_end();

    /* A second Notebook can open while the first page is still being retired. */
    Notebook *second = open_notebook();
    GhostObject next = ghost_picker_content(second->tag, back);
    assert(next && next != shell && check_page(next, back) != grid);
    donor = first;
    drop(shell);
    close_notebook(first);
    donor = second;
    check_page(next, back);
    drop(next);
    close_notebook(second);

    /* Missing stock art leaves a plain page that still works. */
    donor = NULL;
    GhostObject plain = ghost_picker_content(NULL, back);
    check_page(plain, back);
    assert(strstr(last_log, "found 0 of"));
    drop(plain);
    drop(back);
    assert(!live && shaders);
    assert(VirtualFree(first, 0, MEM_RELEASE) && VirtualFree(second, 0, MEM_RELEASE));
}

int main(void)
{
    ghost_image = VirtualAlloc(NULL, 0x2400000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(ghost_image);
    test_choices();
    test_layout();
    assert(VirtualFree(ghost_image, 0, MEM_RELEASE));
    puts("Ghost picker layout, borrowed art across notebook reloads, input and progression fixtures passed.");
    return 0;
}
