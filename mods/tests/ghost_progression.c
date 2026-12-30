#include "../GhostProgression/SkillMenu.c"
#include "../GhostProgression/Damage.c"
#undef NDEBUG
#include <assert.h>
#include <limits.h>
#include <stdlib.h>

GhostObject ghost_image;
static BYTE actor[8], tag[0x400], menu[0x100];
static unsigned picker_opens;
static bool picker_available = true;
static bool reset_bound;
bool ghost_reset_ready(GhostObject owner) { assert(owner == tag); return reset_bound; }
bool ghost_open_picker(GhostObject owner, GhostObject overview_tag)
{
    assert(owner == menu && overview_tag == tag);
    ++picker_opens;
    return picker_available;
}
static int earned = 8, ranks[GHOST_STAT_COUNT], purchases;
static unsigned epoch;
bool ghost_active(void) { return true; }
static int status_lines;
void ghost_menu_log(const char *line) { assert(line && *line); ++status_lines; }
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
    LONG refs = InterlockedDecrement((volatile LONG *)(object + 0x18));
    assert(refs >= 0);
    if (refs || ghost_ref(object, 0) != ghost_image + 0x183d4a8) return;
    const unsigned fields[] = {0x58, 0x68, 0x70, 0x78};
    for (unsigned i = 0; i < ARRAYSIZE(fields); ++i) {
        GhostObject child = ghost_ref(object, fields[i]);
        if (child) release_mock(child);
    }
    RefArray *actions = (RefArray *)(object + 0x38);
    for (int i = 0; i < actions->count; ++i) release_mock(actions->items[i]);
    free(actions->items);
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

static int find_event(GhostObject map, GhostObject *entry)
{
    RefArray *registered = (RefArray *)map;
    for (int i = 0; i < registered->count; ++i) if (registered->items[i] == *entry) return i;
    return -1;
}

static void remember_event(GhostObject map, GhostObject *entry, GhostObject owner)
{
    assert(owner == tag);
    if (find_event(map, entry) == -1) {
        InterlockedIncrement((volatile LONG *)(*entry + 0x18));
        append_mock((RefArray *)map, *entry);
    }
}

static void close_menu(RefArray *map)
{
    for (int i = 0; i < map->count; ++i) release_mock(map->items[i]);
    free(map->items);
    *map = (RefArray){0};
    for (int i = 0; i < made; ++i) assert(*(LONG *)(pool[i] + 0x18) == 0);
    made = 0;
    memset(pool, 0, sizeof pool);
}
static BYTE stock_gate(GhostObject self, GhostObject menu, GhostObject tag_object, GhostObject data, GhostObject out)
{
    (void)menu; (void)tag_object; (void)data;
    *(int *)out = 1;
    out[4] = self[0x20];
    return 1;
}

typedef struct {
    GhostObject resource;
    GhostObject *original;
    int count;
    BYTE entries[17][0x98];
} MenuPage;

static const BYTE grid_uuid[16] = {0x12,0x55,0xb7,0x6d,0x0b,0xe7,0x4b,0xfa,0x9d,0xbd,0x28,0x95,0x12,0xce,0xb3,0x67};
static const BYTE accept_uuid[16] = {0x15,0x87,0xa2,0xac,0x5b,0x52,0x49,0xe6,0xad,0xcd,0x44,0xae,0x86,0x79,0x00,0x25};
static const BYTE detail_uuid[16] = {0x8e,0x1d,0xe1,0xda,0xb5,0xe9,0x4c,0x24,0x99,0x25,0xf6,0x8d,0x1e,0xdc,0x87,0xf3};
static const BYTE reset_uuid[16] = {0xbe,0xbd,0xdc,0x46,0xce,0xbc,0x4f,0xf5,0xad,0xe7,0xac,0x0d,0x73,0x4d,0x89,0x98};

static void init_page(MenuPage *page, int count, unsigned resource_type, const BYTE id[16])
{
    assert(count > 0 && count <= (int)ARRAYSIZE(page->entries));
    page->count = count;
    page->resource = VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    page->original = VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(page->resource && page->original);
    store_ref(page->resource, 0, ghost_image + resource_type);
    memcpy(page->resource + 8, id, 16);
    *(RefArray *)(page->resource + 0x1a0) = (RefArray){count, count, page->original};
    for (int i = 0; i < count; ++i) {
        GhostObject entry = page->entries[i];
        page->original[i] = entry;
        *(LONG *)(entry + 0x18) = 1;
    }
    /* The 0.1.0 crash occurred on the first append to this full stock array. */
    DWORD old;
    assert(VirtualProtect(page->resource, 4096, PAGE_READONLY, &old));
    assert(VirtualProtect(page->original, 4096, PAGE_READONLY, &old));
}

static void register_page(const MenuPage *page, unsigned tag_type)
{
    GhostObject map = tag + 0xc0;
    store_ref(tag, 0, ghost_image + tag_type);
    store_ref(tag, 0x50, page->resource);
    for (int i = 0; i < page->count; ++i) register_skill_event(map, page->original + i, tag);
    const RefArray *stock = (const RefArray *)(page->resource + 0x1a0);
    assert(stock->count == page->count && stock->capacity == page->count && stock->items == page->original);
    for (int i = 0; i < page->count; ++i)
        assert(((RefArray *)map)->items[i] == page->original[i]);
}

static void destroy_page(MenuPage *page)
{
    for (int i = 0; i < page->count; ++i) assert(*(LONG *)(page->entries[i] + 0x18) == 1);
    assert(VirtualFree(page->original, 0, MEM_RELEASE));
    assert(VirtualFree(page->resource, 0, MEM_RELEASE));
}

static void test_menu(void)
{
    MenuPage overview = {0}, detail = {0};
    init_page(&overview, 4, 0x1837d58, grid_uuid);
    init_page(&detail, 17, 0x19be7b8, detail_uuid);
    GhostObject accept = overview.original[3], reset = detail.original[13];
    store_ref(accept, 0, ghost_image + 0x183d4a8);
    store_ref(accept, 0x28, ghost_image + 0x20073f0);
    memcpy(accept + 8, accept_uuid, sizeof accept_uuid);
    *(int *)(accept + 0x60) = 12;
    *(int *)(accept + 0x64) = 0;
    accept[0x80] = 1;
    BYTE gates[2][0x40] = {0}, label[0x38] = {0};
    store_ref(reset, 0, ghost_image + 0x183d4a8);
    memcpy(reset + 8, reset_uuid, sizeof reset_uuid);
    for (int i = 0; i < 2; ++i) {
        store_ref(gates[i], 0, ghost_image + 0x183c098);
        store_ref(gates[i], 0x30, detail.resource);
        store_ref(reset, i ? 0x78 : 0x58, gates[i]);
    }
    store_ref(label, 0, ghost_image + 0x183d6e8);
    store_ref(reset, 0x70, label);

    stock_register = remember_event;
    find_registered = find_event;
    new_resource = allocate_resource;
    release_resource = release_mock;
    append_resource = append_mock;
    stock_reset_availability = stock_gate;
    RefArray *events = (RefArray *)(tag + 0xc0);

    /* A missing reset confirmation leaves the original controls intact. */
    register_page(&overview, 0x18420b8);
    assert(events->count == overview.count && !made);
    close_menu(events);
    register_page(&detail, 0x19be6e8);
    assert(ghost_ref(gates[0], 0) == ghost_image + 0x183c098);
    assert(ghost_ref(label, 0) == ghost_image + 0x183d6e8);
    close_menu(events);
    reset_bound = true;

    /* A different command in the final slot must still receive stock input. */
    accept[8] ^= 1;
    register_page(&overview, 0x18420b8);
    assert(events->count == overview.count && !made);
    close_menu(events);
    accept[8] ^= 1;
    fail_at = 1;
    register_page(&overview, 0x18420b8);
    assert(events->count == overview.count);
    close_menu(events);
    fail_at = -1;
    BYTE cell[0x98] = {0}, other[0x98] = {0};
    store_ref(cell, 0x30, tag);
    /* The opener borrows the sound the stock Enter Tree command plays. */
    BYTE glow[0x40] = {0}, sound[0x40] = {0};
    GhostObject enter_actions[] = {glow, sound};
    store_ref(glow, 0, ghost_image + 0x18338d8);
    store_ref(sound, 0, ghost_image + 0x1833d20);
    *(LONG *)(sound + 0x18) = 1;
    for (int open = 0; open < 10; ++open) {
        if (open == 5) *(RefArray *)(accept + 0x38) = (RefArray){2, 2, enter_actions};
        earned = open ? 8 : 0;
        register_page(&overview, 0x18420b8);
        assert(events->count == overview.count + 1);
        int built = made;
        register_skill_event((GhostObject)events, overview.original + 3, tag);
        assert(events->count == overview.count + 1 && made == built);
        GhostObject opener = events->items[overview.count];
        assert(*(int *)(opener + 0x60) == 30 && *(int *)(opener + 0x64) == 0);
        assert(opener[0x80] && !opener[0x81] && ghost_ref(opener, 0x70));
        RefArray *actions = (RefArray *)(opener + 0x38);
        assert(actions->count == (open < 5 ? 1 : 2));
        if (open >= 5) assert(actions->items[1] == sound);
        BYTE input[0x20] = {0};
        unsigned before = picker_opens;
        execute(actions->items[0], menu, other, input);
        assert(picker_opens == before && !input[0x14]);
        picker_available = false;
        execute(actions->items[0], menu, tag, input);
        assert(picker_opens == before + 1 && !input[0x14]);
        picker_available = true;
        execute(actions->items[0], menu, cell, input);
        assert(picker_opens == before + 2 && input[0x14]);
        close_menu(events);

        register_page(&detail, 0x19be6e8);
        assert(events->count == detail.count && !made);
        assert(ghost_ref(gates[0], 0) == (GhostObject)reset_methods.slots);
        assert(ghost_ref(gates[1], 0) == (GhostObject)reset_methods.slots);
        assert(ghost_ref(label, 0) == (GhostObject)reset_text_methods.slots);
        close_menu(events);
    }

    assert(*(LONG *)(sound + 0x18) == 1);

    BYTE data[16] = {0};
    ranks[GHOST_HEALTH] = 1;
    reset_available(gates[0], NULL, tag, NULL, data);
    assert(data[4]);
    reset_bound = false;
    reset_available(gates[0], NULL, tag, NULL, data);
    assert(!data[4]);
    reset_bound = true;
    ranks[GHOST_HEALTH] = 0;
    reset_available(gates[0], NULL, tag, NULL, data);
    assert(!data[4]);
    gates[0][0x20] = 1;
    reset_available(gates[0], NULL, tag, NULL, data);
    assert(data[4]);
    assert(purchases == 0);
    assert(status_lines == 2);
    destroy_page(&overview);
    destroy_page(&detail);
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
    char bonus[64];
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) {
        assert(*ghost_description(i));
        ghost_format_bonus(i, 1, bonus, sizeof bonus);
        assert(*bonus == '+' && !strstr(bonus, "%") == (i == GHOST_HEALTH) && strstr(bonus, ghost_options[i].effect));
    }
    assert(ghost_balance(0, ranks, &left) && left == 0);
    ranks[GHOST_HEALTH] = 2;
    ranks[GHOST_BOW] = 3;
    assert(ghost_balance(8, ranks, &left) && left == 3);
    assert(!ghost_balance(4, ranks, &left));
    memset(ranks, 0, sizeof ranks);
    ranks[0] = INT_MAX;
    assert(ghost_balance(INT_MAX, ranks, &left) && left == 0);
    ranks[1] = 1;
    assert(!ghost_balance(INT_MAX, ranks, &left));
    memset(ranks, 0, sizeof ranks);
    test_menu();
    test_damage();
    assert(VirtualFree(ghost_image, 0, MEM_RELEASE));
    puts("Ghost progression, protected Skills resources, overview reopen, stock reset and damage fixtures passed.");
    return 0;
}
