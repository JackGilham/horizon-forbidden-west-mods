/* Mock the game's string allocator, keep the stock markup, caps and actual
   production lookup/formatting. All allocations live only for this test. */
#include "../SharpshotRange/SharpshotRange.c"
#include "../SharpshotRange/WheelRange.c"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>

static int joins, releases;

static char **test_join(char **out, const char *a, int a_len, const char *b, int b_len)
{
    int length = a_len + b_len;
    char *p = calloc(1, 16 + (size_t)length + 1);
    assert(p != NULL);
    memcpy(p + 8, &length, sizeof length);
    *out = p + 16;
    memcpy(*out, a, a_len);
    memcpy(*out + a_len, b, b_len);
    ++joins;
    return out;
}

static void test_release(char **p)
{
    free(*p - 16);
    *p = NULL;
    ++releases;
}

static void labels(void)
{
    static const char text[] = "<line align=center>Fl\xC3\xA8" "ches</line>";
    char *name, *same, *other, *quick, *empty;
    test_join(&name, text, sizeof text - 1, "", 0);
    test_join(&same, text, sizeof text - 1, "", 0);
    const char other_name[] = "<line align=center>Hunter</line>";
    test_join(&other, other_name, sizeof other_name - 1, "", 0);
    test_join(&quick, "Crafted", 7, "", 0);
    const char empty_name[] = "<line align=center></line>";
    test_join(&empty, empty_name, sizeof empty_name - 1, "", 0);
    joins = 0;
    char **first = range_label(&name, 120);
    assert(strcmp(*first, "<line align=center>Fl\xC3\xA8" "ches \xC2\xB7 120 m</line>") == 0);
    assert(range_label(&same, 120) == first && joins == 1 && releases == 0);
    assert(strcmp(*range_label(&other, 85.5f), "<line align=center>Hunter \xC2\xB7 85.5 m</line>") == 0);
    assert(joins == 2 && releases == 1);
    assert(range_label(&quick, 60) == &quick && range_label(&empty, 60) == &empty);
    assert(range_label(&other, 0) == &other && range_label(&other, NAN) == &other);
    assert(range_label(NULL, 60) == NULL && joins == 2);
    test_release(&label.text);
    test_release(&name);
    test_release(&same);
    test_release(&other);
    test_release(&quick);
    test_release(&empty);
}

static void projectiles(void)
{
    BYTE inv_table, ammo_table, throw_table, rocket_table;
    inventory_vtable = &inv_table;
    ammo_vtable = &ammo_table;
    projectile_vtables[Throwable] = &throw_table;
    projectile_vtables[Rocket] = &rocket_table;
    float tech_ranges[ARRAYSIZE(technique_keys)] = {0};
    float pickup_ranges[ARRAYSIZE(pickups)];
    for (size_t i = 0; i < ARRAYSIZE(pickups); ++i)
        pickup_ranges[i] = pickups[i].stock;
    for (size_t i = 0; i < ARRAYSIZE(catalog); ++i)
        distances[i] = catalog[i].stock;
    prepare_overrides(tech_ranges, pickup_ranges, 1);
    assert(override_count == 0);
    for (size_t i = 0; i < ARRAYSIZE(catalog); ++i)
        distances[i] = (float)i + 125.5f;
    prepare_overrides(tech_ranges, pickup_ranges, 1);
    assert(override_count == ARRAYSIZE(catalog));
    for (size_t i = 0; i < ARRAYSIZE(catalog); ++i) {
        const struct Ammo *row = &catalog[i];
        assert(i == 0 || catalog[i-1].index <= row->index);
        BYTE inventory[0x20] = {0}, ammo[0x148] = {0}, projectile[0x130] = {0};
        memcpy(inventory, &inventory_vtable, sizeof(void *));
        memcpy(ammo, &ammo_vtable, sizeof(void *));
        memcpy(projectile, &projectile_vtables[Throwable], sizeof(void *));
        memcpy(inventory + 8, row->inventory_id, 16);
        memcpy(ammo + 8, row->ammo_id, 16);
        memcpy(projectile + 8, row->projectile, 16);
        BOOL selected = row->inventory_id[0] || row->inventory_id[1];
        assert(wheel_ammo_range(inventory, NULL) == (selected ? distances[i] : 0.0f));
        assert(wheel_ammo_range(inventory, ammo) == (selected ? distances[i] : 0.0f));
        *(BYTE **)(ammo + 0x140) = projectile;
        float *live = (float *)(projectile + 0x12c);
        *live = row->stock;
        BYTE **objects = calloc((size_t)row->index + 1, sizeof *objects);
        assert(objects != NULL);
        struct AssetGroup group = {row->index + 1, row->index + 1, objects};
        objects[row->index] = projectile;
        observe_group(&group);
        assert(*live == distances[i]);
        assert(wheel_ammo_range(inventory, ammo) == (selected ? *live : 0.0f));
        *live = 74.25f;
        observe_group(&group);
        assert(*live == 74.25f);
        assert(wheel_ammo_range(inventory, ammo) == (selected ? *live : 0.0f));
        *live = 0;
        assert(wheel_ammo_range(inventory, ammo) == 0);
        *live = row->stock;
        projectile[8] ^= 1;
        observe_group(&group);
        assert(*live == row->stock && wheel_ammo_range(inventory, ammo) == 0);
        projectile[8] ^= 1;
        ammo[8] ^= 1;
        assert(wheel_ammo_range(inventory, ammo) == 0);
        ammo[8] ^= 1;
        memset(ammo, 0, sizeof(void *));
        assert(wheel_ammo_range(inventory, ammo) == 0);
        free(objects);
    }
    for (size_t i = 0; i < ARRAYSIZE(technique_keys); ++i)
        tech_ranges[i] = (float)i + 200.25f;
    prepare_overrides(tech_ranges, pickup_ranges, 1);
    assert(override_count == ARRAYSIZE(catalog) + ARRAYSIZE(variants));
    for (size_t i = 0; i < ARRAYSIZE(variants); ++i) {
        BYTE projectile[0x130] = {0};
        memcpy(projectile, &projectile_vtables[Throwable], sizeof(void *));
        memcpy(projectile + 8, variants[i].projectile, 16);
        enum Technique tech = variants[i].technique;
        float *cap = (float *)(projectile + 0x12c);
        *cap = variants[i].stock;
        int index = variants[i].index;
        BYTE **objects = calloc((size_t)index + 1, sizeof *objects);
        assert(objects);
        struct AssetGroup group = {index + 1, index + 1, objects};
        objects[index] = projectile;
        observe_group(&group);
        assert(*cap == tech_ranges[tech]);
        free(objects);
    }
    for (size_t i = 0; i < ARRAYSIZE(pickups); ++i)
        pickup_ranges[i] = (float)i + 150.5f;
    prepare_overrides(tech_ranges, pickup_ranges, 1);
    assert(override_count == ARRAYSIZE(overrides));
    for (size_t i = 0; i < ARRAYSIZE(pickups); ++i) {
        BYTE projectile[0x130] = {0};
        memcpy(projectile + 8, pickups[i].projectile, 16);
        int index = pickups[i].index;
        BYTE **objects = calloc((size_t)index + 1, sizeof *objects);
        assert(objects);
        struct AssetGroup group = {index + 1, index + 1, objects};
        objects[index] = projectile;
        float *cap = (float *)(projectile + 0x12c);
        *cap = pickups[i].stock;
        enum ProjectileClass type = pickups[i].type;
        enum ProjectileClass wrong_type = type == Rocket ? Throwable : Rocket;
        memcpy(projectile, &projectile_vtables[wrong_type], sizeof(void *));
        observe_group(&group);
        assert(*cap == pickups[i].stock);
        memcpy(projectile, &projectile_vtables[type], sizeof(void *));
        observe_group(&group);
        assert(*cap == pickup_ranges[i]);
        *cap = pickups[i].stock - 1;
        observe_group(&group);
        assert(*cap == pickups[i].stock - 1);
        free(objects);
    }
}

int main(void)
{
    join_string = test_join;
    release_string = test_release;
    labels();
    projectiles();
    puts("Weapon wheel labels, cache reuse, streaming preview and live projectile caps passed.");
    return 0;
}
