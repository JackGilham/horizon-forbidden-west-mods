#pragma once

enum { WHEEL_SLOTS = 6, WEAPON_GROUP = 1 };
typedef struct { ItemId slot[WHEEL_SLOTS]; } Loadout;
static const ItemId empty_id;

static bool equal_id(const ItemId *a, const ItemId *b)
{
    return memcmp(a, b, sizeof *a) == 0;
}

static bool valid_loadout(const Loadout *bank)
{
    for (int i = 0; i < WHEEL_SLOTS; ++i) {
        if (equal_id(&bank->slot[i], &empty_id)) continue;
        for (int j = 0; j < i; ++j)
            if (equal_id(&bank->slot[i], &bank->slot[j])) return false;
    }
    return true;
}

static Object (*local_player)(int);
static Object (*component)(Object, Object);
static int (*group_lookup)(Object, const BYTE *);
static int (*item_index)(Object, Object);
static bool (*equip)(Object, Object, int, bool);
static void (*unequip)(Object, Object, bool);

/* Inventory's assignment screen (15870b7..158712f) and the gameplay
   wheel (1226422) both use equipment group 1, including its empty slots. */
static Object *equipment_group(Object equipment, BYTE group, int *count)
{
    int capacity = *(int *)(equipment + 0x5c);
    Object table = ref_at(equipment, 0x50);
    if (!table || capacity < 1 || capacity > 1024) return NULL;
    int index = group_lookup(equipment + 0x50, &group);
    if (index < 0 || index >= capacity) return NULL;
    Object row = table + index * 32;
    if (!*(unsigned *)(row + 0x18)) return NULL;
    *count = *(int *)row;
    if (*count < 1 || *count > *(int *)(row + 4) || *count > 64) return NULL;
    return (Object *)ref_at(row, 8);
}

static const InventoryMap *inventory_for(Object actor)
{
    Object inv = component(actor + 0xa0, game + 0x21e41d0);
    const InventoryMap *map = inv ? (const InventoryMap *)(inv + 0x60) : NULL;
    return map && map->slots && map->used > 0 && map->capacity >= map->used &&
           map->capacity <= 65536 ? map : NULL;
}

static bool owned_weapon(Object actor, Object item)
{
    if (!item || ref_at(item, 0x58) != actor || *(int *)(item + 0x50) <= 0) return false;
    Object resource = item_resource(item);
    return resource && resource[0xb0] == WEAPON_GROUP;
}

static bool snapshot(Object actor, Object equipment, Loadout *out)
{
    int count = 0;
    Object *row = equipment_group(equipment, WEAPON_GROUP, &count);
    if (!row || count != WHEEL_SLOTS) return false;
    *out = (Loadout){0};
    for (int i = 0; i < count; ++i) {
        if (!row[i]) continue;
        if (!owned_weapon(actor, row[i])) return false;
        memcpy(&out->slot[i], row[i] + 8, sizeof(ItemId));
        if (equal_id(&out->slot[i], &empty_id)) return false;
    }
    return valid_loadout(out);
}

typedef struct { int hint[WHEEL_SLOTS]; } ItemHints;

/* Resolve all six instance IDs in one inventory pass before changing a slot.
   A stash transfer, sold weapon or similarly named copy cannot satisfy it. */
static bool resolve_bank(Object actor, const Loadout *bank, ItemHints *hints)
{
    const InventoryMap *map = inventory_for(actor);
    if (!valid_loadout(bank)) return false;
    if (!memcmp(bank, &(Loadout){0}, sizeof *bank)) return true;
    if (!map) return false;
    for (int i = 0; i < WHEEL_SLOTS; ++i) hints->hint[i] = -1;
    for (int j = 0; j < map->capacity; ++j) {
        const InventorySlot *s = &map->slots[j];
        if (!s->hash || !s->item || !memcmp(s->item + 8, &empty_id, sizeof empty_id)) continue;
        for (int i = 0; i < WHEEL_SLOTS; ++i) {
            if (memcmp(s->item + 8, &bank->slot[i], sizeof(ItemId))) continue;
            if (hints->hint[i] != -1 || !owned_weapon(actor, s->item)) return false;
            hints->hint[i] = j;
        }
    }
    for (int i = 0; i < WHEEL_SLOTS; ++i)
        if (!equal_id(&bank->slot[i], &empty_id) && hints->hint[i] < 0) return false;
    return true;
}

static bool stable_context(Object actor, Object equipment)
{
    Object player = local_player(0);
    if (!player || ref_at(player, 0x48) != actor ||
        component(actor + 0xa0, game + 0x21e7310) != equipment ||
        ref_at(equipment, 0x48) != actor) return false;
    Object override = component(actor + 0xa0, game + 0x21e4b70);
    /* Fixed challenges keep the player's original inventory in +50. The
       pending loadout ID at +58 can be set before the backup is installed. */
    return !override || (!ref_at(override, 0x50) &&
           !memcmp(override + 0x58, &empty_id, sizeof empty_id));
}

static bool assign_bank(Object actor, Object equipment, const Loadout *wanted,
                        const ItemHints *hints, bool *touched)
{
    /* Install occupied destinations first. Native assignment handles a swap
       with another sector. Clear remaining holes after all moves are done. */
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < WHEEL_SLOTS; ++i) {
            bool empty = equal_id(&wanted->slot[i], &empty_id);
            if (empty != (pass == 1)) continue;
            if (!stable_context(actor, equipment)) return false;
            int count = 0;
            Object *row = equipment_group(equipment, WEAPON_GROUP, &count);
            if (!row || count != WHEEL_SLOTS) return false;
            Object prior = row[i];
            if (prior && !owned_weapon(actor, prior)) return false;
            if (empty ? !prior : prior && !memcmp(prior + 8, &wanted->slot[i], sizeof(ItemId))) continue;
            /* Both direct unequip and equip's eviction call assume the old
               item's index is valid. A streaming item may report -1. */
            if (prior && item_index(equipment, prior) != i) return false;
            if (empty) {
                *touched = true;
                unequip(equipment, prior, true);
                continue;
            }
            const InventoryMap *map = inventory_for(actor);
            int index = hints->hint[i];
            if (!map || index < 0 || index >= map->capacity) return false;
            const InventorySlot *slot = &map->slots[index];
            Object item = slot->item;
            if (!slot->hash || !owned_weapon(actor, item) ||
                memcmp(item + 8, &wanted->slot[i], sizeof(ItemId))) return false;
            for (int j = 0; j < count; ++j)
                if (row[j] == item && item_index(equipment, item) != j) return false;
            *touched = true;
            if (!equip(equipment, item, i, false)) return false;
        }
    }
    Loadout observed;
    return stable_context(actor, equipment) && snapshot(actor, equipment, &observed) &&
           !memcmp(&observed, wanted, sizeof observed);
}

static ItemId melee_anchor(Object actor, Object equipment)
{
    ItemId result = {0};
    int count = 0;
    Object *row = equipment_group(equipment, 2, &count);
    int found = 0;
    for (int i = 0; row && i < count; ++i) {
        Object item = row[i];
        if (!item) continue;
        Object res = item_resource(item);
        if (++found > 1 || !res || res[0xb0] != 2 || ref_at(item, 0x58) != actor ||
            *(int *)(item + 0x50) <= 0 || item_index(equipment, item) != i) return empty_id;
        memcpy(&result, item + 8, sizeof result);
    }
    return result;
}
