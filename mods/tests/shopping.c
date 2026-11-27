#include "../UpgradeShoppingList/UpgradeShoppingList.c"
#undef NDEBUG
#include <assert.h>

enum { WEAPON, POUCH, OUTFIT, TARGETS };
enum { SHARDS, BONE, HIDE, MATERIALS };
static BYTE player[256], actor[1024], inv[192], stash[192], quest[128], manager[128];
static BYTE gear[TARGETS][256], jobs[TARGETS][256], handles[TARGETS][16], payload[TARGETS][48];
static BYTE settings[TARGETS][96], tiers[TARGETS][64], recipes[TARGETS][64];
static BYTE requirements[TARGETS][MATERIALS][64], material[MATERIALS][256];
static BYTE entityref[MATERIALS][16], entity[MATERIALS][48];
static InventorySlot job_slots[8];
static Object definitions[TARGETS][4], rows[TARGETS][MATERIALS], job_refs[5];
static int held[MATERIALS] = {2,0,0}, stored[MATERIALS] = {4,0,1};
static int count_calls;
static const int amounts[TARGETS][MATERIALS] = {{4,0,0},{5,2,3},{7,0,0}};
static const char *names[MATERIALS] = {"Metal Shards","Animal Bone","Animal Hide"};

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
static void get_name(char **out, Object res, unsigned char short_name)
{
    assert(short_name);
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
    memset(result, 0, sizeof *result);
    assert(read_list(result));
    assert(count_calls == result->count * 2);
}

static void test_group_pages(void)
{
    latest = (ShoppingList){.jobs = 4, .count = 12};
    for (int i = 0; i < latest.count; ++i) {
        DisplayRow *row = &latest.rows[i];
        row->group = i == 1 ? MACHINE : i == 3 ? MISC : ANIMAL;
        swprintf(row->name, ARRAYSIZE(row->name), L"Item %02d", i);
        row->total = i;
        row->owned = 2;
    }
    ++list_revision;
    PanelPage frame;
    snapshot_page(&frame);
    assert(frame.pages == 2 && frame.number == 0 && frame.count == 9 && frame.groups == 1);
    assert(frame.sort_mode == MOST_NEEDED);
    assert(frame.rows[0].missing == 9 && frame.rows[8].missing == 0);
    assert(!wcscmp(frame.rows[8].name, L"Item 00")); /* Alphabetical tie, including surplus. */
    for (int i = 0; i < frame.count; ++i) assert(frame.rows[i].group == ANIMAL);
    page = 1;
    snapshot_page(&frame);
    assert(frame.count == 3 && frame.groups == 3);
    assert(frame.rows[0].group == ANIMAL && frame.rows[1].group == MACHINE && frame.rows[2].group == MISC);
    assert(panel_height(&frame) == ROWS_TOP + 3 * (GROUP_HEIGHT + ROW_HEIGHT) + FOOT_HEIGHT);
    cycle_sort();
    snapshot_page(&frame);
    assert(frame.sort_mode == LEAST_NEEDED && frame.number == 0);
    assert(frame.rows[0].missing == 0 && frame.rows[1].missing == 0);
    assert(!wcscmp(frame.rows[0].name, L"Item 00") && !wcscmp(frame.rows[1].name, L"Item 02"));
    assert(frame.rows[8].missing == 8);
    latest.rows[11].owned = 20;
    ++list_revision;
    snapshot_page(&frame);
    assert(!wcscmp(frame.rows[2].name, L"Item 11") && !frame.rows[2].missing);
    wcscpy(latest.rows[11].name, L"antler");
    wcscpy(latest.rows[10].name, L"Bone");
    ++list_revision;
    snapshot_page(&frame);
    page = 1;
    cycle_sort();
    snapshot_page(&frame);
    assert(frame.sort_mode == NAME_ASCENDING && frame.number == 0 && frame.pages == 2);
    assert(!wcscmp(frame.rows[0].name, L"antler") && !frame.rows[0].missing);
    assert(!wcscmp(frame.rows[1].name, L"Bone") && frame.rows[1].missing == 8);
    assert(!wcscmp(frame.rows[2].name, L"Item 00") && !frame.rows[2].missing);
    page = 1;
    snapshot_page(&frame);
    assert(frame.count == 3 && frame.groups == 3);
    assert(!wcscmp(frame.rows[0].name, L"Item 09") && frame.rows[0].group == ANIMAL);
    assert(frame.rows[1].group == MACHINE && frame.rows[2].group == MISC);
    latest.rows[11].owned = 0;
    ++list_revision;
    page = 0;
    snapshot_page(&frame);
    assert(!wcscmp(frame.rows[0].name, L"antler") && frame.rows[0].missing == 11);
    page = 1;
    cycle_sort();
    snapshot_page(&frame);
    assert(frame.sort_mode == NAME_DESCENDING && frame.number == 0 && frame.groups == 1);
    assert(!wcscmp(frame.rows[0].name, L"Item 09") && !wcscmp(frame.rows[8].name, L"Bone"));
    page = 1;
    snapshot_page(&frame);
    assert(frame.count == 3 && frame.groups == 3);
    assert(!wcscmp(frame.rows[0].name, L"antler") && frame.rows[0].group == ANIMAL);
    assert(frame.rows[1].group == MACHINE && frame.rows[2].group == MISC);
    wcscpy(latest.rows[10].name, latest.rows[11].name);
    ++list_revision;
    snapshot_page(&frame);
    assert(!wcscmp(frame.rows[0].name, L"antler") && frame.rows[0].missing == 8);
    cycle_sort();
    snapshot_page(&frame);
    assert(frame.sort_mode == MOST_NEEDED && frame.number == 0);
    assert(frame.rows[0].missing == 11 && frame.rows[1].missing == 8);
    latest.count = 0;
    ++list_revision;
    page = 1;
    snapshot_page(&frame);
    assert(!frame.number && !frame.count && !frame.groups && !frame.pages && panel_height(&frame) == 69);
}

int main(void)
{
    InitializeCriticalSection((CRITICAL_SECTION *)(actor + 0x298));
    image = VirtualAlloc(NULL, 0x8990000, MEM_RESERVE, PAGE_NOACCESS);
    assert(image && VirtualAlloc(image + 0x8983000, 0x1000, MEM_COMMIT, PAGE_READWRITE));
    point(image, 0x8983278, quest); point(quest, 0x48, manager); point(player, 0x48, actor);
    point(manager, 0x38, job_refs); *(int *)(manager + 0x30) = 5;
    *(InventoryMap *)(manager + 0x50) = (InventoryMap){job_slots, TARGETS, 8};
    Object (*derived_methods[])(Object) = {derived_item_type}, (*other_methods[])(Object) = {other_type};
    for (int i = 0; i < MATERIALS; ++i) {
        point(material[i], 0x20, entityref[i]); point(entityref[i], 0, entity[i]);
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
    ShoppingList result;
    read_fixture(&result);
    assert(result.jobs == 3 && result.count == 3 && !result.partial);
    assert(result.rows[SHARDS].total == 16 && result.rows[SHARDS].owned == 6);
    assert(result.rows[BONE].total == 2 && result.rows[BONE].owned == 0);
    assert(!wcscmp(result.rows[BONE].name, L"Animal Bone"));
    assert(result.rows[HIDE].total == 3 && result.rows[HIDE].owned == 1);
    assert(result.rows[BONE].group == ANIMAL && result.rows[HIDE].group == ANIMAL && result.rows[SHARDS].group == MISC);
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
    test_group_pages();
    VirtualFree(image,0,MEM_RELEASE);
    DeleteCriticalSection((CRITICAL_SECTION *)(actor + 0x298));
    return 0;
}
