#include "../AssetGroup.h"
#include "../FloatSetting.h"
#include <float.h>
#include <stdint.h>
#include <stdlib.h>

enum Family {
    HunterBow, WarriorBow, SharpshotBow, Boltblaster, ShredderGauntlet,
    CanisterRopecaster, SpecterGauntlet, GauntletRun, ToyBow, HeavyWeapons
};
static const wchar_t *const families[] = {
    L"HunterBow", L"WarriorBow", L"SharpshotBow", L"Boltblaster", L"ShredderGauntlet",
    L"CanisterRopecaster", L"SpecterGauntlet", L"GauntletRun", L"ToyBow", L"HeavyWeapons"
};
struct Ammo {
    int index;
    float stock;
    enum Family family;
    const wchar_t *key;
    uint64_t inventory_id[2], ammo_id[2], projectile[2];
};
#define UUID(a,b) {__builtin_bswap64(a##ULL), __builtin_bswap64(b##ULL)}
static const struct Ammo catalog[] = {
#include "RangeCatalog.inc"
};
enum Technique { BracedShot, KnockdownShot, MeleeDetonator, UltraShot, PowerShredder, ShredderMine, Designator, HighVolley };
static const wchar_t *const technique_keys[] = {
    [BracedShot] = L"BracedShot", [KnockdownShot] = L"KnockdownShot", [MeleeDetonator] = L"MeleeDetonator",
    [UltraShot] = L"UltraShot", [PowerShredder] = L"PowerShredder", [ShredderMine] = L"ShredderMine",
    [Designator] = L"Designator", [HighVolley] = L"HighVolley"
};
static const struct {
    int index;
    enum Technique technique;
    float stock;
    uint64_t projectile[2];
} variants[] = {
#include "TechniqueProjectiles.inc"
};
/* Detached weapons use pickup components and have no selectable wheel item. */
enum ProjectileClass { Throwable, Rocket };
static const struct {
    const wchar_t *key;
    int index;
    float stock;
    enum ProjectileClass type;
    uint64_t projectile[2];
} pickups[] = {
    {L"TremortuskShockCannon", 15, 60, Throwable, UUID(0x7d628ae99e334327,0x8f1f775283863574)},
    {L"SlitherfangCoilBlaster", 191, 70, Throwable, UUID(0x905078ae9fd0451e,0xb31f803e40532716)},
    {L"PlasmaSpineLauncher", 138, 60, Rocket, UUID(0x93228e8593fd49e0,0xaf4798ee8d0c54d4)},
    {L"DreadwingBombLauncher", 129, 80, Rocket, UUID(0x511223006a5443f3,0xb47d0b40e0e858fe)},
    {L"TremortuskPlasmaCannon", 135, 70, Throwable, UUID(0xcf0a2e06e78943ab,0xb166d12e84da28b1)}
};
#undef UUID

static const void *projectile_vtables[2], *ammo_vtable, *inventory_vtable;
static float distances[ARRAYSIZE(catalog)];
struct Override {
    int index;
    const uint64_t *projectile;
    const void *vtable;
    float stock, metres;
};
static struct Override overrides[ARRAYSIZE(catalog) + ARRAYSIZE(variants) + ARRAYSIZE(pickups)];
static size_t override_count;
static const float stock_range = -1.0f;
static const float default_multiplier = 1.2f;

void install_wheel_range(BYTE *game);

/* The personal file overrides the matching key in the distributed defaults.
   An ammo-specific number takes precedence over its family in either file. */
static float setting(const wchar_t *section, const wchar_t *key, float inherited, float stock)
{
    static const wchar_t *const files[] = {L"WeaponRanges.ini", L"WeaponRanges.local.ini"};
    float result = inherited;
    for (size_t i = 0; i < ARRAYSIZE(files); ++i) {
        wchar_t value[64];
        if (!read_setting_text(files[i], section, key, value, ARRAYSIZE(value)))
            continue;
        if (!_wcsicmp(value, L"Stock")) {
            result = stock;
        } else if (!_wcsicmp(value, L"Inherit")) {
            result = inherited;
        } else {
            float parsed = parse_finite_setting(value, 0);
            if (parsed > 0 && parsed < sqrtf(FLT_MAX))
                result = parsed;
        }
    }
    return result;
}

static float projectile_cap(float choice, float stock, float multiplier)
{
    if (choice > 0)
        return choice;
    if (choice == stock_range)
        return stock;
    double scaled = (double)stock * multiplier;
    /* The game squares travel distances. An extreme multiplier falls back
       to the default before the squared distance can overflow. */
    return scaled < sqrtf(FLT_MAX) && (float)scaled > 0
        ? (float)scaled : stock * default_multiplier;
}

static int compare_index(const void *a, const void *b)
{
    return ((const struct Override *)a)->index - ((const struct Override *)b)->index;
}

static void add_override(int index, const uint64_t *id, enum ProjectileClass type,
                         float stock, float metres)
{
    if (metres != stock)
        overrides[override_count++] = (struct Override){index, id, projectile_vtables[type], stock, metres};
}

static void prepare_overrides(const float *technique_ranges, const float *pickup_distances, float multiplier)
{
    override_count = 0;
    for (size_t i = 0; i < ARRAYSIZE(catalog); ++i)
        add_override(catalog[i].index, catalog[i].projectile, Throwable, catalog[i].stock, distances[i]);
    for (size_t i = 0; i < ARRAYSIZE(variants); ++i) {
        float stock = variants[i].stock;
        float choice = technique_ranges[variants[i].technique];
        add_override(variants[i].index, variants[i].projectile, Throwable, stock,
                     projectile_cap(choice, stock, multiplier));
    }
    for (size_t i = 0; i < ARRAYSIZE(pickups); ++i)
        add_override(pickups[i].index, pickups[i].projectile, pickups[i].type,
                     pickups[i].stock, pickup_distances[i]);
    qsort(overrides, override_count, sizeof overrides[0], compare_index);
}

static void observe_group(const struct AssetGroup *group)
{
    for (size_t i = 0; i < override_count; ++i) {
        const struct Override *entry = &overrides[i];
        if (entry->index >= group->length)
            break;
        BYTE *object = group->objects[entry->index];
        if (!object || *(void **)object != entry->vtable ||
            memcmp(object + 8, entry->projectile, 16))
            continue;
        float *cap = (float *)(object + 0x12c);
        if (*cap == entry->stock)
            *cap = entry->metres;
    }
}

/* The selected slot holds a loaded EntityProjectileAmmoResource for the
   native wheel update. Read its current cap while the game owns both refs. */
float wheel_ammo_range(const BYTE *inventory, const BYTE *ammo)
{
    if (!inventory || *(void *const *)inventory != inventory_vtable ||
        (ammo && *(void *const *)ammo != ammo_vtable))
        return 0;
    for (size_t i = 0; i < ARRAYSIZE(catalog); ++i) {
        const struct Ammo *entry = &catalog[i];
        if (memcmp(inventory + 8, entry->inventory_id, sizeof entry->inventory_id))
            continue;
        if (!ammo)
            return distances[i]; /* Preview until the selected ammo streams in. */
        if (memcmp(ammo + 8, entry->ammo_id, sizeof entry->ammo_id))
            return 0;
        const BYTE *projectile = *(const BYTE *const *)(ammo + 0x140);
        if (!projectile)
            return distances[i];
        if (*(void *const *)projectile != projectile_vtables[Throwable] ||
            memcmp(projectile + 8, entry->projectile, sizeof entry->projectile))
            return 0;
        float metres = *(const float *)(projectile + 0x12c);
        return metres > 0 && isfinite(metres) ? metres : 0;
    }
    return 0;
}

static void start_game(BYTE *game)
{
    projectile_vtables[Throwable] = game + 0x196fbe0;
    projectile_vtables[Rocket] = game + 0x1970820;
    ammo_vtable = game + 0x1975208;
    inventory_vtable = game + 0x1962d98;
    float multiplier = setting(L"Defaults", L"RangeMultiplier", default_multiplier, 1.0f);
    float family_ranges[ARRAYSIZE(families)];
    for (size_t i = 0; i < ARRAYSIZE(families); ++i)
        family_ranges[i] = setting(L"Families", families[i], 0, stock_range);
    for (size_t i = 0; i < ARRAYSIZE(catalog); ++i) {
        const struct Ammo *ammo = &catalog[i];
        float inherited = projectile_cap(family_ranges[ammo->family], ammo->stock, multiplier);
        distances[i] = setting(families[ammo->family], ammo->key, inherited, ammo->stock);
    }
    float technique_ranges[ARRAYSIZE(technique_keys)];
    for (size_t i = 0; i < ARRAYSIZE(technique_keys); ++i)
        technique_ranges[i] = setting(L"Techniques", technique_keys[i], 0, stock_range);
    float pickup_distances[ARRAYSIZE(pickups)];
    for (size_t i = 0; i < ARRAYSIZE(pickups); ++i) {
        float inherited = projectile_cap(family_ranges[HeavyWeapons], pickups[i].stock, multiplier);
        pickup_distances[i] = setting(families[HeavyWeapons], pickups[i].key, inherited, pickups[i].stock);
    }
    prepare_overrides(technique_ranges, pickup_distances, multiplier);
    if (subscribe_assets(game, L"ExtendedFocus.dll"))
        install_wheel_range(game);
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
