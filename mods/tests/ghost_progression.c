#include "../GhostProgression/SkillMenu.c"
#include "../GhostProgression/Damage.c"
#undef NDEBUG
#include <assert.h>
#include <limits.h>
#include <stdlib.h>

GhostObject ghost_image;
static BYTE actor[8], graph[0x300], tag[0x400], perk[0x88], name[0x20];
static int earned = 8, ranks[GHOST_STAT_COUNT], purchases;
static unsigned epoch;
bool ghost_active(void) { return true; }
GhostObject ghost_actor(void) { return actor; }
unsigned ghost_generation(void) { return epoch; }
int ghost_player_rank(GhostObject owner, int stat) { return owner == actor ? ranks[stat] : 0; }

bool ghost_account(GhostObject owner, int *level, int out[GHOST_STAT_COUNT], int *available)
{
    if (owner != actor) return false;
    *level = earned;
    memcpy(out, ranks, sizeof ranks);
    return ghost_balance(earned, out, available);
}
bool ghost_preview(GhostObject owner, int *level, int out[GHOST_STAT_COUNT], int *available)
{
    return ghost_account(owner, level, out, available);
}
bool ghost_change(GhostObject owner, int stat, int direction, int before, int level, unsigned expected_epoch)
{
    int left;
    if (epoch != expected_epoch || owner != actor || before != ranks[stat] || level != earned || !ghost_balance(earned, ranks, &left) ||
        (direction > 0 ? left == 0 : ranks[stat] == 0)) return false;
    ranks[stat] += direction;
    ++purchases;
    return true;
}

static void store_ref(GhostObject object, int offset, GhostObject value)
{
    *(GhostObject *)(object + offset) = value;
}
static void select_stat(int stat)
{
    memcpy(name + 8, ghost_options[stat].skill_name_id, 16);
}
static BYTE pool[40][0x90];
static int made, fail_at = -1;
static GhostObject allocate_resource(GhostObject descriptor)
{
    if (made == fail_at) return NULL;
    unsigned type;
    switch (descriptor - ghost_image) {
    case 0x2008f40: type = 0x183d4a8; break;
    case 0x2003870: type = 0x18336e8; break;
    case 0x2007340: type = 0x1837d18; break;
    case 0x200a3e0: type = 0x183e998; break;
    default: abort();
    }
    assert(made < (int)ARRAYSIZE(pool));
    GhostObject object = pool[made++];
    store_ref(object, 0, ghost_image + type);
    return object;
}
static void release_mock(GhostObject object)
{
    assert(InterlockedDecrement((volatile LONG *)(object + 0x18)) >= 0);
}
static void append_mock(RefArray *array, GhostObject object)
{
    if (array->count == array->capacity) {
        array->capacity = array->count + 8;
        array->items = realloc(array->items, (size_t)array->capacity * sizeof *array->items);
        assert(array->items);
    }
    array->items[array->count++] = object;
}
static void action(RefArray *events, unsigned index)
{
    RefArray *actions = (RefArray *)(events->items[index] + 0x38);
    assert(actions->count == 1);
    execute(actions->items[0], NULL, tag, NULL);
}

static BYTE stock_gate(GhostObject self, GhostObject menu, GhostObject tag_object, GhostObject data, GhostObject out)
{
    (void)menu; (void)tag_object; (void)data;
    *(int *)out = 1;
    out[4] = self[0x20];
    return 1;
}

static void test_menu(void)
{
    BYTE events_data[17][0x88] = {0}, duration[0x20] = {0};
    BYTE reset_gates[2][0x40] = {0}, reset_text[0x38] = {0};
    stock_reset_availability = stock_gate;
    RefArray *events = (RefArray *)(graph + 0x1a0);
    for (int i = 0; i < 17; ++i) {
        append_mock(events, events_data[i]);
        store_ref(events_data[i], 0, ghost_image + 0x183d4a8);
        store_ref(events_data[i], 0x28, ghost_image + 0x20073f0);
        *(int *)(events_data[i] + 0x60) = 21;
        *(int *)(events_data[i] + 0x64) = i;
        store_ref(events_data[i], 0x68, duration);
    }
    memcpy(events_data[13] + 8, reset_button_id, 16);
    for (int i = 0; i < 2; ++i) {
        store_ref(reset_gates[i], 0, ghost_image + 0x183c098);
        store_ref(reset_gates[i], 0x30, graph);
        store_ref(events_data[13], i ? 0x78 : 0x58, reset_gates[i]);
    }
    store_ref(reset_text, 0, ghost_image + 0x183d6e8);
    store_ref(events_data[13], 0x70, reset_text);
    new_resource = allocate_resource; release_resource = release_mock; append_resource = append_mock;
    fail_at = 3;
    assert(!attach(graph) && events->count == 17);
    for (int i = 0; i < made; ++i) assert(!*(int *)(pool[i] + 0x18));
    memset(pool, 0, sizeof pool);
    made = 0; fail_at = -1;
    assert(attach(graph) && attach(graph) && events->count == 23 && made == 30);
    for (int i = 0; i < 17; ++i) assert(events->items[i] == events_data[i]);
    for (int i = 0; i < 6; ++i) {
        GhostObject event = events->items[17+i];
        assert(*(int *)(event + 0x60) == (i < 3 ? 21 : 31));
        assert(*(int *)(event + 0x64) == 10 + i % 3 && event[0x80]);
        assert(ghost_ref(event, 0x68) == duration);
    }
    store_ref(tag, 0, ghost_image + 0x19be6e8);
    store_ref(tag, 0x50, graph);
    store_ref(tag, 0x368, perk);
    store_ref(perk, 0x78, name);
    store_ref(graph, 0, ghost_image + 0x19be7b8);
    assert(selection(tag) < 0);
    memcpy(graph + 8, graph_id, 16);
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) { select_stat(i); assert(selection(tag) == i); }
    select_stat(GHOST_HEALTH);
    action(events, 19); /* completion without starting */
    action(events, 17); action(events, 18); action(events, 19);
    action(events, 17); select_stat(GHOST_BOW); action(events, 19);
    action(events, 17); ++epoch; action(events, 19);
    assert(!purchases);
    select_stat(GHOST_HEALTH);
    action(events, 17); action(events, 19); action(events, 19);
    assert(ranks[GHOST_HEALTH] == 1 && purchases == 1);
    earned = 1;
    BYTE data[16] = {0};
    assert(ghost_ref(reset_gates[0], 0) == (GhostObject)reset_methods.slots);
    assert(ghost_ref(reset_text, 0) == (GhostObject)reset_text_methods.slots);
    reset_available(reset_gates[0], NULL, tag, NULL, data);
    assert(data[4]); /* only ghost ranks have been spent */
    evaluate(ghost_ref(events->items[17], 0x58), NULL, tag, NULL, data);
    assert(!data[4]);
    evaluate(ghost_ref(events->items[20], 0x78), NULL, tag, NULL, data);
    assert(data[4]);
    action(events, 17); action(events, 19);
    action(events, 20); action(events, 21); action(events, 22);
    assert(ranks[GHOST_HEALTH] == 1);
    action(events, 20); action(events, 22);
    assert(ranks[GHOST_HEALTH] == 0 && purchases == 2);
    reset_available(reset_gates[0], NULL, tag, NULL, data);
    assert(!data[4]);
    reset_gates[0][0x20] = 1;
    reset_available(reset_gates[0], NULL, tag, NULL, data);
    assert(data[4]); /* stock points alone */
    earned = 0;
    evaluate(ghost_ref(events->items[17], 0x78), NULL, tag, NULL, data);
    assert(!data[4]);
    for (int i = 17; i < 23; ++i) free(((RefArray *)(events->items[i] + 0x38))->items);
    free(events->items);
}

static GhostObject inventory_type(GhostObject component)
{
    (void)component;
    return ghost_image + 0x21e4cd0;
}
static void test_damage(void)
{
    BYTE type[0x28] = {0}, parent[0x28] = {0}, weapon[0x58] = {0}, inventory[0xb0] = {0};
    BYTE tag_object[0x20] = {0}, hit[0xa0] = {0};
    GhostObject tag_list[] = {tag_object}, components[] = {inventory};
    void *methods[] = {(void *)inventory_type};
    store_ref(inventory, 0, (GhostObject)methods);
    *(RefArray *)(weapon + 0x48) = (RefArray){1,1,components};
    *(RefArray *)(inventory + 0xa0) = (RefArray){1,1,tag_list};
    memcpy(tag_object + 8, bows[1], 16);
    assert(inventory_template(weapon) == inventory);
    assert(weapon_family(inventory, bows, 3) && !weapon_family(inventory, tripcaster, 1));
    memcpy(tag_object + 8, tripcaster[0], 16);
    assert(weapon_family(inventory, tripcaster, 1));
    store_ref(type, 0x20, parent);
    memcpy(parent + 8, impact, 16);
    assert(attack_stat(type, weapon) == GHOST_KNOCKDOWN && attack_stat(type, NULL) < 0);
    memcpy(type + 8, stealth, 16);
    assert(attack_stat(type, NULL) == GHOST_SILENT);
    for (unsigned i = 0; i < ARRAYSIZE(elements); ++i) {
        memcpy(type + 8, elements[i], 16);
        assert(attack_stat(type, weapon) == GHOST_ELEMENT);
    }
    *(float *)(hit + 0x78) = *(float *)(hit + 0x80) = *(float *)(hit + 0x88) = 100;
    scale_damage(hit, GHOST_BOW, 6);
    assert(*(float *)(hit + 0x78) == 122 && *(float *)(hit + 0x88) == 100);
    scale_damage(hit, GHOST_ELEMENT, 5);
    assert(*(float *)(hit + 0x78) == 122 && *(float *)(hit + 0x88) == 130);
    *(float *)(hit + 0x78) = FLT_MAX;
    scale_damage(hit, GHOST_SPEAR, 5);
    assert(*(float *)(hit + 0x80) == 122);
}

int main(void)
{
    ghost_image = VirtualAlloc(NULL, 0x2400000, MEM_RESERVE, PAGE_NOACCESS);
    assert(ghost_image);
    int left;
    assert(ghost_bonus(GHOST_HEALTH, 6) == 165 && ghost_bonus(GHOST_BOW, 10) == 30);
    ranks[0] = INT_MAX;
    assert(ghost_balance(INT_MAX, ranks, &left) && left == 0);
    ranks[1] = 1;
    assert(!ghost_balance(INT_MAX, ranks, &left));
    memset(ranks, 0, sizeof ranks);
    test_menu();
    test_damage();
    assert(VirtualFree(ghost_image, 0, MEM_RELEASE));
    puts("Ghost progression, native menu holds, controller bindings and damage fixtures passed.");
    return 0;
}
