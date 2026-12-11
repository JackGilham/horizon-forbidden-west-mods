/* Exercise the same decisions and bindings used by the native picker. */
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

static bool read_flag(enum Field f, int row)
{
    BYTE object[32] = {0};
    _Alignas(8) BYTE out[16] = {0};
    object[20] = (BYTE)f;
    object[21] = (BYTE)row;
    assert(evaluate(object, NULL, NULL, NULL, out) && *(int *)out == 1);
    return out[4] != 0;
}

static void check_text(enum Field field, int row, const char *expected)
{
    BYTE binding_data[32] = {0}, text[180] = {0};
    binding_data[20] = (BYTE)field;
    binding_data[21] = (BYTE)row;
    assert(evaluate(binding_data, NULL, NULL, NULL, text));
    assert(strcmp((const char *)text, expected) == 0);
}

static void check_description(int stat)
{
    char description[180] = "";
    BYTE binding_data[32] = {0};
    binding_data[20] = DESCRIPTION;
    for (int row = 0; row < 4; ++row) {
        BYTE line[180] = {0};
        binding_data[21] = (BYTE)row;
        assert(evaluate(binding_data, NULL, NULL, NULL, line));
        size_t length = strlen((const char *)line);
        assert(length <= 30 && strlen(description) + length + 2 <= sizeof description);
        if (!length) break;
        if (row) strcat(description, " ");
        strcat(description, (const char *)line);
    }
    assert(strcmp(description, ghost_options[stat].description) == 0);
}

static void test_choices(void)
{
    ghost_picker_begin();
    assert(view.valid && !view.available && !read_flag(CAN_SPEND, 0));
    check_text(TITLE, 0, "Ghost Levels");
    check_text(AVAILABLE_POINTS, 0, "Earn your first Ghost Point at level 61");
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) {
        assert(picker_apply(SELECT_ROW, i, i) == (i != 0));
        check_text(ROW_NAME, i, ghost_options[i].name);
        check_description(i);
        assert(read_flag(FOCUSED, i) && !read_flag(CAN_REFUND, i));
        assert(!picker_apply(SPEND_POINT, 0, i) && !picker_apply(REFUND_POINT, 0, i));
    }
    assert(!writes);
    ghost_picker_end();
    earned = 2;
    ghost_picker_begin();
    assert(view.selected == GHOST_HEALTH && view.available == 2);
    check_text(CURRENT, 0, "Current rank 0   +0 HP");
    check_text(NEXT, 0, "Next rank 1   +30 HP");
    assert(!picker_apply(SELECT_ROW, GHOST_HEALTH, GHOST_BOW));
    assert(!picker_apply(SPEND_POINT, 0, GHOST_BOW) && !writes);
    assert(!picker_apply(SELECT_ROW, -1, -1));
    assert(picker_apply(SELECT_ROW, GHOST_BOW, GHOST_BOW) && !writes);
    assert(picker_apply(SPEND_POINT, 0, GHOST_BOW));
    assert(view.available == 1 && view.rank[GHOST_BOW] == 1 && read_flag(CAN_REFUND, 0));
    check_text(AVAILABLE_POINTS, 0, "1 Ghost Point available");
    check_text(CURRENT, 0, "Current rank 1   +4%");
    check_text(NEXT, 0, "Next rank 2   +8%");
    assert(picker_apply(SPEND_POINT, 0, GHOST_BOW) && view.available == 0 && !read_flag(CAN_SPEND, 0));
    assert(!picker_apply(SPEND_POINT, 0, GHOST_BOW));
    assert(picker_apply(REFUND_POINT, 0, GHOST_BOW) && view.available == 1);
    assert(ranks[GHOST_BOW] == 1 && writes == 3);
    player = 1;
    assert(!picker_apply(REFUND_POINT, 0, GHOST_BOW) && !read_flag(CAN_REFUND, 0));
    player = 0;
    ++generation; /* Restored a different save onto the same actor. */
    assert(!picker_apply(SPEND_POINT, 0, GHOST_BOW) && !read_flag(CAN_SPEND, 0));
    ghost_picker_begin();
    assert(view.available == 1 && view.rank[GHOST_BOW] == 1);
    ghost_picker_end();
    assert(!picker_apply(SPEND_POINT, 0, GHOST_HEALTH) && writes == 3);
}

typedef struct {
    const Type *type;
    _Alignas(16) BYTE data[0x260];
} TestResource;

static const Type *types[] = {&panel_type, &list_type, &row_type, &text_type, &string_type,
                              &bool_type, &action_type, &event_type, &input_type, &style_type};
static int live, attempts, fail_at;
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
static void drop(GhostObject resource);
static void drop_array(GhostObject resource, unsigned offset)
{
    RefArray *array = (RefArray *)(resource + offset);
    for (int i = 0; i < array->count; ++i) drop(array->items[i]);
    free(array->items);
}
static void drop(GhostObject resource)
{
    if (!resource) return;
    assert(*(LONG *)(resource + 0x18) > 0);
    if (InterlockedDecrement((volatile LONG *)(resource + 0x18))) return;
    TestResource *obj = (TestResource *)(resource - offsetof(TestResource, data));
    const Type *type = obj->type;
    if (type == &panel_type || type == &row_type || type == &list_type || type == &text_type) {
        drop(ghost_ref(resource, 0x38));
        drop(ghost_ref(resource, 0x40));
        drop(ghost_ref(resource, 0x48));
        drop_array(resource, 0x1a0);
        if (type == &text_type) drop(ghost_ref(resource, 0x1d0));
        else drop_array(resource, 0x1d0);
    } else if (type == &event_type || type == &input_type) {
        drop_array(resource, 0x38);
        drop(ghost_ref(resource, 0x58));
        if (type == &input_type) {
            drop(ghost_ref(resource, 0x70));
            drop(ghost_ref(resource, 0x78));
        }
    } else if (type == &style_type) {
        drop(ghost_ref(resource, 0x20));
    }
    free(obj);
    --live;
}
static void check_inputs(GhostObject panel, GhostObject back)
{
    RefArray *events = (RefArray *)(panel + 0x1a0);
    assert(events->count == 3);
    int inputs[] = {12, 21, 14};
    for (int i = 0; i < 3; ++i) {
        GhostObject event = events->items[i];
        assert(is_type(event, input_type) && *(int *)(event + 0x60) == inputs[i]);
        assert(*(int *)(event + 0x64) == 0 && event[0x80]);
        RefArray *actions = (RefArray *)(event + 0x38);
        assert(actions->count == 1);
        if (i == 2) assert(actions->items[0] == back);
        else {
            assert(actions->items[0][20] == (i == 0 ? SPEND_POINT : REFUND_POINT));
            assert(ghost_ref(event, 0x58)[20] == (i == 0 ? CAN_SPEND : CAN_REFUND));
        }
    }
}

typedef struct {
    _Alignas(8) BYTE tag[0x60], text_tags[2][0x60], text[2][0x60], classes[2][0x30];
    GhostObject children[2], wrappers[2];
    BYTE (*styles)[0x38];
    bool donor_alive;
} Notebook;

static Notebook *make_notebook(void)
{
    static const BYTE ids[2][16] = {
        {0x6a,0x7d,0x14,0x13,0xcf,0xeb,0x41,0x15,0x85,0x67,0x9c,0x58,0x90,0x14,0xbb,0xaa},
        {0x0e,0xf7,0xf3,0x5f,0x85,0xdf,0x4f,0xa4,0x80,0x52,0x47,0xab,0x60,0x13,0x56,0xad}
    };
    Notebook *book = VirtualAlloc(NULL, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(book);
    book->styles = (void *)((BYTE *)book + 4096);
    book->donor_alive = true;
    *(RefArray *)(book->tag + 0x20) = (RefArray){2, 2, book->children};
    for (int i = 0; i < 2; ++i) {
        book->children[i] = book->text_tags[i];
        *(GhostObject *)(book->text_tags[i] + 0x50) = book->text[i];
        *(GhostObject *)book->text[i] = ghost_image + text_type.vtable;
        *(GhostObject *)(book->text[i] + 0x40) = book->styles[i];
        *(GhostObject *)book->styles[i] = ghost_image + 0x183e4f8;
        *(LONG *)(book->styles[i] + 0x18) = 1;
        *(GhostObject *)(book->styles[i] + 0x20) = book->classes[i];
        *(GhostObject *)book->classes[i] = ghost_image + 0x18438a8; /* MenuStyleClass */
        memcpy(book->classes[i] + 8, ids[i], 16);
        *(LONG *)(book->classes[i] + 0x18) = 2; /* Asset and donor binding. */
    }
    return book;
}

static void retire_donors(Notebook *book)
{
    assert(book->donor_alive);
    for (int i = 0; i < 2; ++i) {
        assert(InterlockedDecrement((LONG *)(book->styles[i] + 0x18)) == 0);
        assert(InterlockedDecrement((LONG *)(book->classes[i] + 0x18)) >= 1);
    }
    book->donor_alive = false;
    DWORD old;
    assert(VirtualProtect(book->styles, 4096, PAGE_NOACCESS, &old));
}

static void retire_notebook(Notebook *book)
{
    if (book->donor_alive) retire_donors(book);
    for (int i = 0; i < 2; ++i) assert(InterlockedDecrement((LONG *)(book->classes[i] + 0x18)) == 0);
    DWORD old;
    assert(VirtualProtect(book, sizeof *book, PAGE_NOACCESS, &old));
}

/* PageOn reads StyleClasses at +0x40 even when the picker is hidden. */
static void check_visuals(GhostObject visual, Notebook *book, int labels[2], GhostObject *list_found)
{
    if (is_type(visual, text_type)) {
        GhostObject caption = ghost_ref(visual, 0x1d0);
        assert(caption);
        int heading = caption[20] == TITLE;
        GhostObject style = ghost_ref(visual, 0x40);
        if (book) {
            assert(is_type(style, style_type) && style != book->styles[heading]);
            assert(ghost_ref(style, 0x20) == book->classes[heading]);
            if (book->wrappers[heading]) assert(style == book->wrappers[heading]);
            else book->wrappers[heading] = style;
        } else assert(!style);
        ++labels[heading];
        return;
    }
    if (is_type(visual, list_type)) {
        assert(!*list_found && !memcmp(visual + 8, ghost_picker_list_id, 16));
        *list_found = visual;
    }
    assert(!ghost_ref(visual, 0x40));
    RefArray *children = (RefArray *)(visual + 0x1d0);
    for (int i = 0; i < children->count; ++i) check_visuals(children->items[i], book, labels, list_found);
}

static GhostObject check_styles(GhostObject shell, Notebook *book)
{
    int labels[2] = {0};
    GhostObject found = NULL;
    assert(ghost_picker_is_shell(shell) && *(LONG *)(shell + 0x18) == 1);
    check_visuals(shell, book, labels, &found);
    assert(labels[0] >= 2 * GHOST_STAT_COUNT && labels[1] == 1 && found);
    for (int i = 0; book && i < 2; ++i) {
        assert(*(LONG *)(book->wrappers[i] + 0x18) == labels[i]);
        assert(*(LONG *)(book->classes[i] + 0x18) == (book->donor_alive ? 3 : 2));
        if (book->donor_alive) assert(*(LONG *)(book->styles[i] + 0x18) == 1);
    }
    return found;
}

static void test_layout(void)
{
    new_resource = allocate_resource;
    release_resource = drop;
    append_resource = push;
    GhostObject back = allocate_resource(ghost_image + action_type.descriptor);
    retain(back);
    Notebook *first = make_notebook(), *second = make_notebook();
    GhostObject shell = NULL;
    /* Fail each allocation in turn. One fully built invisible panel should be
       published, and partial construction must release every temporary. */
    for (fail_at = 1; fail_at < 300; ++fail_at) {
        attempts = 0;
        shell = ghost_picker_content(first->tag, back);
        if (shell) break;
        assert(live == 1 && *(LONG *)(back + 0x18) == 1);
        for (int i = 0; i < 2; ++i) {
            assert(*(LONG *)(first->styles[i] + 0x18) == 1);
            assert(*(LONG *)(first->classes[i] + 0x18) == 2);
        }
    }
    fail_at = -1;
    GhostObject focus = check_styles(shell, first);
    assert(!ghost_picker_is_shell(focus));
    assert(is_type(ghost_ref(shell, 0x48), bool_type) && !ghost_ref(shell, 0x48)[0x20]);
    RefArray *contents = (RefArray *)(shell + 0x1d0);
    assert(contents->count == 1);
    check_inputs(contents->items[0], back);
    /* Notebook hotkeys can dismiss a menu between queuing and handling input. */
    _Alignas(8) BYTE tag[0x60] = {0}, menu[0xa8] = {0}, router[0x50] = {0};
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
    RefArray *rows = (RefArray *)(focus + 0x1d0);
    assert(rows->count == GHOST_STAT_COUNT && focus[0x1f8] && !focus[0x1f9]);
    for (int i = 0; i < rows->count; ++i) {
        GhostObject row = rows->items[i];
        assert(is_type(row, row_type));
        RefArray *events = (RefArray *)(row + 0x1a0);
        assert(events->count == 1 && is_type(events->items[0], event_type));
        RefArray *actions = (RefArray *)(events->items[0] + 0x38);
        assert(actions->count == 1 && actions->items[0][20] == SELECT_ROW && actions->items[0][21] == i);
    }
    GhostObject next = ghost_picker_content(second->tag, back);
    assert(next && next != shell && check_styles(next, second) != focus);
    for (int i = 0; i < 2; ++i) assert(first->wrappers[i] != second->wrappers[i]);
    retire_donors(first);
    assert(check_styles(shell, first) == focus);
    drop(shell);
    retire_notebook(first);
    check_styles(next, second);
    _Alignas(8) BYTE live_child[0x60] = {0}, live_caption[0x60] = {0};
    GhostObject one_child[] = {live_child};
    GhostObject one_caption[] = {live_caption};
    *(GhostObject *)(tag + 0x50) = next;
    GhostObject body = ((RefArray *)(next + 0x1d0))->items[0];
    *(GhostObject *)(live_child + 0x50) = body;
    *(GhostObject *)(live_child + 0x30) = tag;
    *(GhostObject *)(live_caption + 0x50) = ((RefArray *)(body + 0x1d0))->items[0];
    *(GhostObject *)(live_caption + 0x30) = live_child;
    *(RefArray *)(tag + 0x20) = (RefArray){1, 1, one_child};
    *(RefArray *)(live_child + 0x20) = (RefArray){1, 1, one_caption};
    *(GhostObject *)(router + 0x48) = tag;
    assert(ghost_picker_contains_tag(tag, live_caption));
    assert(!ghost_picker_contains_tag(tag, (GhostObject)first));
    GhostObject spend = ((RefArray *)(body + 0x1a0))->items[0];
    GhostObject spend_action = ((RefArray *)(spend + 0x38))->items[0];
    assert(owns_action(live_caption, tag, spend_action));
    assert(!owns_action(live_caption, tag, (GhostObject)first));
    /* Neither a retired tag nor a retired action from that tag may be read. */
    ghost_picker_begin();
    execute((GhostObject)first, menu, (GhostObject)first, input);
    execute((GhostObject)first, menu, live_child, input);
    ghost_picker_refresh(menu, (GhostObject)first);
    assert(!input[0x14] && writes == before);
    ghost_picker_end();
    /* A new notebook can initialize after the old source style memory is inaccessible. */
    Notebook *third = make_notebook();
    GhostObject reopened = ghost_picker_content(third->tag, back);
    check_styles(reopened, third);
    drop(next);
    retire_notebook(second);
    retire_donors(third);
    check_styles(reopened, third);
    drop(reopened);
    retire_notebook(third);
    GhostObject unstyled = ghost_picker_content(NULL, back);
    check_styles(unstyled, NULL);
    drop(unstyled);
    assert(VirtualFree(first, 0, MEM_RELEASE));
    assert(VirtualFree(second, 0, MEM_RELEASE));
    assert(VirtualFree(third, 0, MEM_RELEASE));
    drop(back);
    assert(!live);
}

int main(void)
{
    ghost_image = VirtualAlloc(NULL, 0x2400000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(ghost_image);
    test_choices();
    test_layout();
    assert(VirtualFree(ghost_image, 0, MEM_RELEASE));
    puts("Ghost picker construction, style ownership across notebook reloads, input and progression fixtures passed.");
    return 0;
}
