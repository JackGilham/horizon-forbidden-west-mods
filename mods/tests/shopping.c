#include "../UpgradeShoppingList/UpgradeShoppingList.c"
#undef NDEBUG
#include <assert.h>

enum { WEAPON, POUCH, OUTFIT, TARGETS };
enum { SHARDS, BONE, HIDE, MATERIALS };
static BYTE player[256], actor[1024], inv[192], stash[192], quest[128], manager[128];
static BYTE gear[TARGETS][256], jobs[TARGETS][256], handles[TARGETS][16], payload[TARGETS][48];
static BYTE settings[TARGETS][96], tiers[TARGETS][64], recipes[TARGETS][64];
static BYTE requirements[TARGETS][MATERIALS][64], material[MATERIALS][256];
static BYTE localized_name;
static BYTE entityref[MATERIALS][16], entity[MATERIALS][48];
static InventorySlot job_slots[8];
static Object definitions[TARGETS][4], rows[TARGETS][MATERIALS + 1], job_refs[5];
static int held[MATERIALS] = {2,0,0}, stored[MATERIALS] = {4,0,1};
static int count_calls;
static const int amounts[TARGETS][MATERIALS] = {{4,0,0},{5,2,3},{7,0,0}};
static const char *names[MATERIALS] = {"Metal Shards","Animal Bone","Animal Hide"};
static const char *target_names[TARGETS] = {"Hunter Bow", "Hunter Arrow Quiver", "Nora Anointed"};

static void point(Object obj, size_t offset, void *p) { memcpy(obj + offset, &p, sizeof p); }
static Object get_player(int index) { assert(index == 0); return player; }
static Object get_component(Object a, Object type)
{
    assert(a == actor + 0xa0);
    return type == image + 0x21e41d0 ? inv : stash;
}
static int lookup(const InventoryMap *map, const ItemId *id)
{
    assert(map->slots == job_slots);
    for (int i = 0; i < map->capacity; ++i)
        if (map->slots[i].hash && !memcmp(id, &map->slots[i].key, sizeof *id)) return i;
    return -1;
}

static TradeIterator *trade_lookup(const TradeMap *map, TradeIterator *result, const ItemId *id)
{
    result->map = map;
    result->index = 0;
    while (result->index < map->capacity) {
        const TradeSlot *slot = &map->slots[result->index];
        if (slot->hash && !memcmp(id, &slot->quest, sizeof *id)) break;
        ++result->index;
    }
    return result;
}

static char **override_label(Object label, char **text)
{
    assert(label);
    *text = "Thunderjaw Override";
    return text;
}
static Object get_settings(Object res)
{
    for (int i = 0; i < TARGETS; ++i) if (res == gear[i]) return settings[i];
    return NULL;
}
static Object derived_item_type(Object row)
{
    assert(row == requirements[POUCH][BONE]);
    return (Object)"derived item requirement";
}
static Object other_type(Object row) { (void)row; return NULL; }
static unsigned char check_type(Object type, Object base)
{
    assert(base == image + 0x21e4280);
    return type != NULL;
}
static int material_index(Object res)
{
    for (int i = 0; i < MATERIALS; ++i) if (res == material[i]) return i;
    assert(0);
    return -1;
}
static void get_name(char **out, Object res, unsigned char flag)
{
    assert(flag == 1 && ref_at(res, 0x48));
    for (int i = 0; i < TARGETS; ++i) {
        if (gear[i] == res) {
            *out = (char *)target_names[i];
            return;
        }
    }
    *out = (char *)names[material_index(res)];
}
static void release(char **p) { *p = NULL; }
static int count_pouch(Object a, const ItemId *id)
{
    assert(a == inv && id->bytes[0] < MATERIALS);
    ++count_calls;
    return held[id->bytes[0]];
}
static int count_stash(Object a, Object res)
{
    assert(a == stash);
    ++count_calls;
    return stored[material_index(res)];
}
static void read_fixture(ShoppingList *result)
{
    count_calls = 0;
    reset_list(result);
    assert(read_list(result));
    assert(count_calls == result->count * 2);
}

static void publish_group_rows(const DisplayRow *rows, int count)
{
    reset_list(collecting);
    collecting->jobs = 4;
    collecting->count = count;
    memcpy(collecting->rows, rows, (size_t)count * sizeof *rows);
    publish_collected();
}

static void test_group_pages(void)
{
    DisplayRow materials[12] = {0};
    for (int i = 0; i < 12; ++i) {
        DisplayRow *row = &materials[i];
        row->group = i == 1 ? MACHINE : i == 3 ? MISC : ANIMAL;
        swprintf(row->name, ARRAYSIZE(row->name), L"Item %02d", i);
        row->total = i;
        row->owned = 2;
    }
    publish_group_rows(materials, 12);
    PanelPage frame;
    frame = *snapshot_page();
    assert(frame.pages == 2 && frame.number == 0 && frame.count == 9 && frame.groups == 1);
    assert(frame.sort_mode == MOST_NEEDED);
    assert(frame.rows[0].missing == 9 && frame.rows[8].missing == 0);
    assert(!wcscmp(frame.rows[8].name, L"Item 00")); /* Alphabetical tie, including surplus. */
    for (int i = 0; i < frame.count; ++i) assert(frame.rows[i].group == ANIMAL);
    page = 1;
    frame = *snapshot_page();
    assert(frame.count == 3 && frame.groups == 3);
    assert(frame.rows[0].group == ANIMAL && frame.rows[1].group == MACHINE && frame.rows[2].group == MISC);
    assert(panel_height(&frame) == ROWS_TOP + 3 * (GROUP_HEIGHT + ROW_HEIGHT) + FOOT_HEIGHT);
    cycle_sort();
    frame = *snapshot_page();
    assert(frame.sort_mode == LEAST_NEEDED && frame.number == 0);
    assert(frame.rows[0].missing == 0 && frame.rows[1].missing == 0);
    assert(!wcscmp(frame.rows[0].name, L"Item 00") && !wcscmp(frame.rows[1].name, L"Item 02"));
    assert(frame.rows[8].missing == 8);
    materials[11].owned = 20;
    publish_group_rows(materials, 12);
    frame = *snapshot_page();
    assert(!wcscmp(frame.rows[2].name, L"Item 11") && !frame.rows[2].missing);
    wcscpy(materials[11].name, L"antler");
    wcscpy(materials[10].name, L"Bone");
    publish_group_rows(materials, 12);
    frame = *snapshot_page();
    page = 1;
    cycle_sort();
    frame = *snapshot_page();
    assert(frame.sort_mode == NAME_ASCENDING && frame.number == 0 && frame.pages == 2);
    assert(!wcscmp(frame.rows[0].name, L"antler") && !frame.rows[0].missing);
    assert(!wcscmp(frame.rows[1].name, L"Bone") && frame.rows[1].missing == 8);
    assert(!wcscmp(frame.rows[2].name, L"Item 00") && !frame.rows[2].missing);
    page = 1;
    frame = *snapshot_page();
    assert(frame.count == 3 && frame.groups == 3);
    assert(!wcscmp(frame.rows[0].name, L"Item 09") && frame.rows[0].group == ANIMAL);
    assert(frame.rows[1].group == MACHINE && frame.rows[2].group == MISC);
    materials[11].owned = 0;
    publish_group_rows(materials, 12);
    page = 0;
    frame = *snapshot_page();
    assert(!wcscmp(frame.rows[0].name, L"antler") && frame.rows[0].missing == 11);
    page = 1;
    cycle_sort();
    frame = *snapshot_page();
    assert(frame.sort_mode == NAME_DESCENDING && frame.number == 0 && frame.groups == 1);
    assert(!wcscmp(frame.rows[0].name, L"Item 09") && !wcscmp(frame.rows[8].name, L"Bone"));
    page = 1;
    frame = *snapshot_page();
    assert(frame.count == 3 && frame.groups == 3);
    assert(!wcscmp(frame.rows[0].name, L"antler") && frame.rows[0].group == ANIMAL);
    assert(frame.rows[1].group == MACHINE && frame.rows[2].group == MISC);
    wcscpy(materials[10].name, materials[11].name);
    publish_group_rows(materials, 12);
    frame = *snapshot_page();
    assert(!wcscmp(frame.rows[0].name, L"antler") && frame.rows[0].missing == 8);
    cycle_sort();
    frame = *snapshot_page();
    assert(frame.sort_mode == MOST_NEEDED && frame.number == 0);
    assert(frame.rows[0].missing == 11 && frame.rows[1].missing == 8);
    publish_group_rows(materials, 0);
    page = 1;
    frame = *snapshot_page();
    assert(!frame.number && !frame.count && !frame.groups && !frame.pages && panel_height(&frame) == 69);
}

static void test_snapshot_ownership(void)
{
    DisplayRow material = {.name = L"Bone", .total = 1, .group = ANIMAL};
    PanelPage frame;
    publish_group_rows(&material, 1);
    frame = *snapshot_page();
    ShoppingList *displayed = panel_list;
    material.total = 2;
    publish_group_rows(&material, 1);
    material.total = 3;
    publish_group_rows(&material, 1);
    assert(displayed->rows[0].total == 1 && displayed != collecting && displayed != published);
    frame = *snapshot_page();
    assert(frame.count == 1 && frame.rows[0].missing == 3 && !wcscmp(frame.rows[0].heading, L"Animal"));
}

static void test_recipe_sections(void)
{
    read_fixture(collecting);
    publish_collected();
    toggle_grouping();
    const PanelPage *frame = snapshot_page();
    assert(frame->group_mode == GROUP_BY_ITEM && frame->groups == 3 && frame->count == 5);
    assert(!wcscmp(frame->rows[0].heading, L"Hunter Bow") && !frame->rows[0].missing);
    assert(!wcscmp(frame->rows[1].heading, L"Hunter Arrow Quiver") && frame->rows[1].missing == 2);
    assert(!wcscmp(frame->rows[1].name, L"Animal Bone") && !*frame->rows[2].heading);
    assert(!wcscmp(frame->rows[3].name, L"Metal Shards") && !frame->rows[3].missing);
    assert(!wcscmp(frame->rows[4].heading, L"Nora Anointed") && frame->rows[4].missing == 1);
    cycle_sort();
    frame = snapshot_page();
    assert(!wcscmp(frame->rows[1].name, L"Metal Shards") && !frame->rows[1].missing);
    cycle_sort();
    frame = snapshot_page();
    assert(!wcscmp(frame->rows[1].name, L"Animal Bone") && !wcscmp(frame->rows[3].name, L"Metal Shards"));
    cycle_sort();
    frame = snapshot_page();
    assert(!wcscmp(frame->rows[1].name, L"Metal Shards") && !wcscmp(frame->rows[3].name, L"Animal Bone"));

    /* Spend stock between reads; both pins that used it must update. */
    held[SHARDS] = stored[SHARDS] = 0;
    read_fixture(collecting);
    publish_collected();
    frame = snapshot_page();
    assert(frame->rows[0].missing == 4 && frame->rows[1].missing == 5 && frame->rows[4].missing == 7);
    held[SHARDS] = 2;
    stored[SHARDS] = 4;
    toggle_grouping();
    frame = snapshot_page();
    assert(frame->group_mode == GROUP_BY_TYPE && frame->sort_mode == NAME_DESCENDING);
    cycle_sort();
}

/* A shared bone plus distinct ingredients in longer recipes. The first two
   pins deliberately have the same label to exercise section identity. */
static void publish_pins(const int *sizes, int jobs, int stocked_materials)
{
    reset_list(collecting);
    for (int i = 0; i < jobs; ++i) {
        PinnedUpgrade *pin = &collecting->pins[collecting->jobs++];
        swprintf(pin->name, ARRAYSIZE(pin->name), L"Upgrade %d", max(1, i));
        pin->first = collecting->requirement_count;
        pin->count = sizes[i];
        assert(reserve_requirements(collecting, pin->count));
        for (int j = 0; j < pin->count; ++j) {
            DisplayRow *material = &collecting->rows[j];
            if (j == collecting->count) {
                ++collecting->count;
                *material = (DisplayRow){.owned = j < stocked_materials ? 4 : 0, .group = ANIMAL};
                if (j) swprintf(material->name, ARRAYSIZE(material->name), L"Material %02d", j);
                else wcscpy(material->name, L"Bone");
            }
            material->total += 3;
            collecting->requirements[collecting->requirement_count++] = (PinRequirement){.material = j, .amount = 3};
        }
    }
    publish_collected();
}

static void test_stacked_pages(void)
{
    publish_pins((const int[]){1, 1}, 2, MAX_MATERIALS);
    const PanelPage *frame = snapshot_page();
    assert(frame->count == 1 && !wcscmp(frame->rows[0].name, L"Bone") && frame->rows[0].missing == 2);
    toggle_grouping();
    frame = snapshot_page();
    assert(frame->pages == 1 && frame->count == 2 && frame->groups == 2);
    assert(*frame->rows[0].heading && !wcscmp(frame->rows[0].heading, frame->rows[1].heading));
    assert(!frame->rows[0].missing && !frame->rows[1].missing);

    publish_pins((const int[]){1, 1, 1, 1, 1, 1, 1, 12, 1}, 9, MAX_MATERIALS);
    frame = snapshot_page();
    assert(frame->pages == 3 && frame->number == 0 && frame->count == 6 && frame->groups == 6);
    assert(panel_height(frame) <= PANEL_HEIGHT);
    ++page;
    frame = snapshot_page();
    assert(frame->number == 1 && frame->count == 9 && frame->groups == 2 && panel_height(frame) <= PANEL_HEIGHT);
    assert(frame->rows[0].group == 6 && frame->rows[1].group == 7 && *frame->rows[1].heading);
    assert(!wcscmp(frame->rows[8].name, L"Material 07"));
    ++page;
    frame = snapshot_page();
    assert(frame->number == 2 && frame->count == 5 && frame->groups == 2 && panel_height(frame) <= PANEL_HEIGHT);
    assert(frame->rows[0].group == 7 && !wcscmp(frame->rows[0].heading, L"Upgrade 7"));
    assert(!wcscmp(frame->rows[0].name, L"Material 08") && frame->rows[4].group == 8);
    ++page;
    frame = snapshot_page();
    assert(frame->number == 0 && frame->count == 6);
    page = 2;
    publish_pins((const int[]){1}, 1, MAX_MATERIALS);
    frame = snapshot_page();
    assert(frame->number == 0 && frame->pages == 1 && frame->count == 1);
    page = 1;
    cycle_sort();
    assert(!page && snapshot_page()->sort_mode == LEAST_NEEDED);
    page = 1;
    toggle_grouping();
    assert(!page && snapshot_page()->sort_mode == LEAST_NEEDED && frame->group_mode == GROUP_BY_TYPE);

    reset_list(collecting);
    collecting->pins_partial = TRUE;
    publish_collected();
    assert(!snapshot_page()->partial);
    toggle_grouping();
    frame = snapshot_page();
    assert(frame->partial && !frame->count && !frame->pages);
    publish_pins(NULL, 0, 0);
    frame = snapshot_page();
    assert(!frame->partial && !frame->jobs && !frame->count && !page);
}

static void test_missing_parts(void)
{
    /* The stock covers the bone for either recipe, but falls two short in total. */
    const int shared[] = {1, 12};
    publish_pins(shared, 2, 1);
    const PanelPage *frame = snapshot_page();
    assert(frame->pages == 2 && frame->count == PAGE_SIZE);
    ++page;
    frame = snapshot_page();
    assert(frame->count == 3 && !wcscmp(frame->rows[2].name, L"Bone") && frame->rows[2].missing == 2);
    toggle_grouping();
    frame = snapshot_page();
    assert(!frame->number && frame->pages == 2 && frame->count == PAGE_SIZE && frame->groups == 1);
    assert(frame->rows[0].group == 1 && !wcscmp(frame->rows[0].name, L"Material 01"));
    ++page;
    frame = snapshot_page();
    assert(frame->count == 2 && frame->groups == 1 && *frame->rows[0].heading);
    assert(!wcscmp(frame->rows[0].name, L"Material 10") && frame->rows[1].missing == 3);

    publish_pins(shared, 2, 12);
    frame = snapshot_page();
    assert(frame->jobs == 2 && !frame->number && !frame->pages && !frame->count && !frame->groups);
    assert(!wcscmp(empty_caption(frame), L"You have the parts for any one recipe."));
    toggle_grouping();
    frame = snapshot_page();
    assert(frame->count == 1 && frame->pages == 1 && frame->rows[0].missing == 2);
    ++page;
    assert(!snapshot_page()->number);

    /* At exact stock both views clear. Spending stock brings the part back. */
    read_fixture(collecting);
    for (int i = 0; i < collecting->count; ++i) collecting->rows[i].owned = collecting->rows[i].total;
    publish_collected();
    frame = snapshot_page();
    assert(frame->jobs == 3 && !frame->pages && !frame->count);
    assert(!wcscmp(empty_caption(frame), L"You have the parts for all pinned recipes."));
    toggle_grouping();
    assert(!snapshot_page()->count);
    read_fixture(collecting);
    publish_collected();
    frame = snapshot_page();
    assert(frame->count == 3 && frame->groups == 2);
    cycle_sort();
    frame = snapshot_page();
    for (int i = 0; i < frame->count; ++i) assert(frame->rows[i].missing > 0);

    reset_list(collecting);
    collecting->pins_partial = TRUE;
    publish_collected();
    frame = snapshot_page();
    assert(frame->partial && !wcscmp(empty_caption(frame), L"Some requirements could not be read."));
    toggle_grouping();
    frame = snapshot_page();
    assert(!frame->partial && !frame->jobs && !wcscmp(empty_caption(frame), L"Pin an upgrade or machine override recipe."));
}

static void test_override_jobs(void)
{
    BYTE generation[0x88] = {0}, category[0x18] = {0}, trade[0xe8] = {0};
    BYTE ordinary[sizeof trade], crafting[sizeof trade], duplicate[sizeof trade];
    BYTE service[0x80] = {0}, description[0x30] = {0}, label[8], methods[0x28] = {0};
    BYTE handle[16] = {0}, content[0x28] = {0}, recipe[0x30] = {0}, costs[2][0x38] = {0};
    Object parts[] = {costs[0], costs[1]};
    TradeSlot slots[4] = {0};
    TradeMap *map = (TradeMap *)(manager + 0x70);
    *map = (TradeMap){slots, 1, ARRAYSIZE(slots)};
    find_trade = trade_lookup;
    point(manager, 0x18, generation);
    point(generation, 0x80, category);
    category[8] = trade[0xd0] = 0xb9;
    trade[0xe0] = TRADING_JOB;
    *(int *)(trade + 0xe4) = -1;
    slots[2].quest.bytes[0] = trade[0x10] = 72;
    slots[2].hash = 1;
    slots[2].handle = handle;
    point(handle, 0, content);
    *(uint64_t *)(handle + 8) = UINT64_C(0x80) << 52;
    point(content, 0x20, service);
    point(service, 0, image + 0x19884a8);
    service[8] = trade[0x90] = 91;
    point(service, 0x50, recipe);
    point(service, 0x58, description);
    point(description, 0x20, label);
    point(label, 0, methods);
    point(methods, 0x20, override_label);
    *(int *)(recipe + 0x20) = ARRAYSIZE(parts);
    point(recipe, 0x28, parts);
    for (int i = 0; i < 2; ++i) {
        point(costs[i], 0, image + 0x19624e8);
        point(costs[i], 0x30, material[i ? HIDE : BONE]);
        *(int *)(costs[i] + 0x20) = i ? 1 : 2;
    }
    memcpy(ordinary, trade, sizeof trade);
    ordinary[0xd0]++;
    ordinary[0x90]++;
    memcpy(crafting, trade, sizeof trade);
    crafting[0xe0] = 0;
    crafting[0x90]++;
    memcpy(duplicate, trade, sizeof trade);
    duplicate[0x10]++;
    Object mixed[] = {ordinary, crafting, jobs[POUCH], trade, duplicate};
    point(manager, 0x38, mixed);
    *(int *)(manager + 0x30) = ARRAYSIZE(mixed);
    const char *old_bone = names[BONE], *old_hide = names[HIDE];
    names[BONE] = "Thunderjaw Tail";
    names[HIDE] = "Thunderjaw Primary Nerve";
    held[BONE] = 2;
    read_fixture(collecting);
    assert(collecting->jobs == 2 && collecting->count == 3 && !collecting->partial);
    assert(!wcscmp(collecting->pins[1].name, L"Thunderjaw Override"));
    assert(collecting->rows[BONE].total == 4 && collecting->rows[HIDE].total == 4);
    publish_collected();
    const PanelPage *frame = snapshot_page();
    assert(frame->count == (show_all_parts ? 3 : 2));
    toggle_grouping();
    frame = snapshot_page();
    assert(frame->groups == (show_all_parts ? 2 : 1));
    assert(frame->count == (show_all_parts ? 5 : 1));
    held[BONE] = 1;
    read_fixture(collecting);
    publish_collected();
    frame = snapshot_page();
    assert(frame->groups == 2);
    BOOL missing_tail = FALSE;
    for (int i = 0; i < frame->count; ++i)
        if (!wcscmp(frame->rows[i].heading, L"Thunderjaw Override") &&
            !wcscmp(frame->rows[i].name, L"Thunderjaw Tail") && frame->rows[i].missing == 1)
            missing_tail = TRUE;
    assert(missing_tail);
    toggle_grouping();
    held[BONE] = 0;

    /* A valid zero-cost service remains a pin. Missing resources are partial. */
    *(int *)(recipe + 0x20) = 0;
    point(description, 0x20, NULL);
    read_fixture(collecting);
    assert(collecting->jobs == 2 && !collecting->partial && !collecting->pins[1].count);
    assert(!wcscmp(collecting->pins[1].name, L"Machine override 2"));
    service[8]++;
    read_fixture(collecting);
    assert(collecting->jobs == 1 && collecting->partial);
    service[8]--;
    point(service, 0, NULL);
    read_fixture(collecting);
    assert(collecting->jobs == 1 && collecting->partial);
    point(service, 0, image + 0x19884a8);
    *(uint64_t *)(handle + 8) = 0;
    read_fixture(collecting);
    assert(collecting->jobs == 1 && collecting->partial);
    *(int *)(manager + 0x30) = 3;
    read_fixture(collecting);
    assert(collecting->jobs == 1 && !collecting->partial && collecting->rows[BONE].total == 2);
    point(manager, 0x18, NULL);
    point(manager, 0x38, job_refs);
    *(int *)(manager + 0x30) = ARRAYSIZE(job_refs);
    *map = (TradeMap){0};
    names[BONE] = old_bone;
    names[HIDE] = old_hide;
}

int main(int argc, char **argv)
{
    assert(argc == 1 || (argc == 2 && !strcmp(argv[1], "all")));
    show_all_parts = read_show_all_parts();
    assert(show_all_parts == (argc == 2));
    InitializeCriticalSection((CRITICAL_SECTION *)(actor + 0x298));
    image = VirtualAlloc(NULL, 0x8990000, MEM_RESERVE, PAGE_NOACCESS);
    assert(image && VirtualAlloc(image + 0x8983000, 0x1000, MEM_COMMIT, PAGE_READWRITE));
    point(image, 0x8983278, quest); point(quest, 0x48, manager); point(player, 0x48, actor);
    point(manager, 0x38, job_refs); *(int *)(manager + 0x30) = 5;
    *(InventoryMap *)(manager + 0x50) = (InventoryMap){job_slots, TARGETS, 8};
    Object (*derived_methods[])(Object) = {derived_item_type}, (*other_methods[])(Object) = {other_type};
    for (int i = 0; i < MATERIALS; ++i) {
        point(material[i], 0x20, entityref[i]); point(entityref[i], 0, entity[i]);
        point(material[i], 0x48, &localized_name);
        entity[i][0x10] = (BYTE)i;
    }
    BYTE animal_tag[24] = {0};
    memcpy(animal_tag + 8, "\x99\xa6\x58\xcf\x97\x0a\x4a\xe3\x98\x40\xd9\x90\xc0\xfd\x02\xee", 16);
    BYTE machine_tag[24] = {0};
    memcpy(machine_tag + 8, "\xf3\x66\x62\xff\x85\x9e\x4c\x48\xba\x08\xe2\xc5\x27\xbc\x03\xa3", 16);
    Object tags[] = {NULL, animal_tag}, machine_tags[] = {machine_tag};
    point(material[BONE], 0xe0, tags); *(int *)(material[BONE]+0xd8) = 2;
    point(material[HIDE], 0xe0, tags); *(int *)(material[HIDE]+0xd8) = 2;
    *(int *)(material[BONE]+0xdc) = *(int *)(material[HIDE]+0xdc) = 2;
    for (int i = 0; i < TARGETS; ++i) {
        /* Pinned tier differs between jobs. The equipment inventories are empty. */
        int tier = i + 1;
        point(gear[i], 0x48, &localized_name);
        *(int *)(jobs[i]+0xe4) = tier; jobs[i][0xe0] = 2;
        jobs[i][0x90] = gear[i][8] = (BYTE)(i + 11);
        jobs[i][0x10] = job_slots[i].key.bytes[0] = (BYTE)(i + 51);
        gear[i][0xd2] = (const BYTE[]){0, 0xff, 5}[i];
        job_slots[i].hash = 1; job_slots[i].item = handles[i];
        point(handles[i], 0, payload[i]);
        *(uint64_t *)(handles[i]+8) = UINT64_C(0x80) << 52;
        point(payload[i], 0x20, gear[i]);
        *(int *)(settings[i]+0x30) = 4; point(settings[i], 0x38, definitions[i]);
        definitions[i][tier] = tiers[i]; point(tiers[i], 0x20, recipes[i]);
        point(recipes[i], 0x28, rows[i]);
        for (int m = 0; m < MATERIALS; ++m) {
            if (!amounts[i][m]) continue;
            int index = (*(int *)(recipes[i]+0x20))++;
            Object row = rows[i][index] = requirements[i][m];
            point(row, 0, i == POUCH && m == BONE ? (void *)derived_methods : image + 0x19624e8);
            *(int *)(row+0x20) = amounts[i][m]; point(row, 0x30, material[m]);
        }
        job_refs[i] = jobs[i];
    }
    BYTE crafting_job[256] = {0}, duplicate_target[256];
    memcpy(duplicate_target, jobs[WEAPON], sizeof duplicate_target);
    duplicate_target[0x10] = 99;
    job_slots[TARGETS] = job_slots[WEAPON];
    job_slots[TARGETS].key.bytes[0] = 99;
    ((InventoryMap *)(manager + 0x50))->used++;
    job_refs[3] = duplicate_target;
    job_refs[4] = crafting_job;
    local_player = get_player; component = get_component; find_slot = lookup; type_is_a = check_type;
    upgrade_settings = get_settings; stock_in_pouch = count_pouch; stock_in_stash = count_stash;
    display_name = get_name; release_name = release;
    static ShoppingList result;
    read_fixture(&result);
    assert(result.jobs == 3 && result.count == 3 && !result.partial);
    assert(result.rows[SHARDS].total == 16 && result.rows[SHARDS].owned == 6);
    assert(result.rows[BONE].total == 2 && result.rows[BONE].owned == 0);
    assert(!wcscmp(result.rows[BONE].name, L"Animal Bone"));
    assert(result.rows[HIDE].total == 3 && result.rows[HIDE].owned == 1);
    assert(result.rows[BONE].group == ANIMAL && result.rows[HIDE].group == ANIMAL && result.rows[SHARDS].group == MISC);
    assert(!result.pins_partial && result.requirement_count == 5);
    test_override_jobs();
    if (show_all_parts) test_recipe_sections();
    else test_missing_parts();
    assert(!wcscmp(result.pins[POUCH].name, L"Hunter Arrow Quiver"));
    assert(result.pins[WEAPON].count == 1 && result.pins[POUCH].count == 3 && result.pins[OUTFIT].count == 1);
    /* The same ingredient twice in one recipe still occupies one row in its section. */
    rows[POUCH][MATERIALS] = rows[POUCH][0];
    ++*(int *)(recipes[POUCH] + 0x20);
    read_fixture(&result);
    PinRequirement shards = result.requirements[result.pins[POUCH].first];
    assert(result.requirement_count == 5 && shards.material == SHARDS && shards.amount == 10);
    assert(result.rows[SHARDS].total == 21);
    --*(int *)(recipes[POUCH] + 0x20);
    /* A second tier of the same target survives deduplication, even with the same label. */
    *(int *)(duplicate_target + 0xe4) = 0;
    definitions[WEAPON][0] = tiers[WEAPON];
    read_fixture(&result);
    assert(result.jobs == 4 && result.requirement_count == 6 && result.rows[SHARDS].total == 20);
    assert(!wcscmp(result.pins[WEAPON].name, result.pins[3].name));
    assert(result.pins[WEAPON].first != result.pins[3].first);
    *(int *)(duplicate_target + 0xe4) = *(int *)(jobs[WEAPON] + 0xe4);
    point(gear[WEAPON], 0x48, NULL);
    point(material[BONE], 0x48, NULL);
    read_fixture(&result);
    assert(result.jobs == 3 && result.requirement_count == 5);
    assert(!wcscmp(result.pins[WEAPON].name, L"Upgrade 1"));
    assert(!wcscmp(result.rows[BONE].name, L"Unnamed material"));
    point(gear[WEAPON], 0x48, &localized_name);
    point(material[BONE], 0x48, &localized_name);
    const char *bow_name = target_names[WEAPON];
    target_names[WEAPON] = "";
    read_fixture(&result);
    assert(!wcscmp(result.pins[WEAPON].name, L"Upgrade 1"));
    /* The name's UTF-8 character crossing the buffer boundary stays intact or is omitted. */
    char long_name[NAME_LENGTH + 16];
    memset(long_name, 'a', NAME_LENGTH - 2);
    strcpy(long_name + NAME_LENGTH - 2, "\xe2\x80\x93 Longer name");
    target_names[WEAPON] = long_name;
    read_fixture(&result);
    assert(wcslen(result.pins[WEAPON].name) == NAME_LENGTH - 2);
    target_names[WEAPON] = bow_name;
    point(material[HIDE], 0xe0, machine_tags); *(int *)(material[HIDE]+0xd8) = 1;
    assert(material_group(material[HIDE]) == MACHINE); /* Group independent of displayed name. */
    *(int *)(material[HIDE]+0xdc) = 0;
    assert(material_group(material[HIDE]) == MISC);
    *(int *)(material[HIDE]+0xd8) = *(int *)(material[HIDE]+0xdc) = 4097;
    assert(material_group(material[HIDE]) == MISC);
    *(int *)(material[HIDE]+0xd8) = -1;
    assert(material_group(material[HIDE]) == MISC);
    *(int *)(material[HIDE]+0xd8) = 1;
    point(material[HIDE], 0xe0, NULL);
    assert(material_group(material[HIDE]) == MISC);
    held[BONE] = 1; stored[BONE] = 1;
    read_fixture(&result);
    assert(result.rows[BONE].owned == result.rows[BONE].total);
    job_refs[0] = jobs[POUCH]; *(int *)(manager+0x30) = 1;
    read_fixture(&result);
    assert(result.jobs == 1 && result.rows[SHARDS].total == 5);
    handles[POUCH][14] = 0; handles[POUCH][15] = 0;
    read_fixture(&result);
    assert(!result.count && result.partial);
    *(uint64_t *)(handles[POUCH]+8) = UINT64_C(0x80) << 52;
    jobs[POUCH][0x90]++;
    read_fixture(&result);
    assert(!result.count && result.partial);
    jobs[POUCH][0x90]--;
    point(requirements[POUCH][BONE], 0, other_methods);
    read_fixture(&result);
    assert(result.count == 2 && result.partial);
    *(int *)(manager+0x30) = 0;
    read_fixture(&result);
    assert(!result.jobs && !result.count && !result.partial);
    free(result.requirements);
    if (show_all_parts) test_group_pages();
    test_snapshot_ownership();
    if (show_all_parts) test_stacked_pages();
    for (int i = 0; i < 3; ++i) free(buffers[i].requirements);
    VirtualFree(image,0,MEM_RELEASE);
    DeleteCriticalSection((CRITICAL_SECTION *)(actor + 0x298));
    return 0;
}
