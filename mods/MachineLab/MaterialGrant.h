#pragma once
#include "Materials.h"
#include "../Inventory.h"
#include <stdio.h>

/* Steam 1.5.80.0 reward path at +0x111f68d. InventoryItemResource is
   streamable by its own UUID. Its EntityResourceStreamingRef supplies the
   different key used for both inventory maps. */
static struct {
    Object game;
    Object (*component)(Object, Object);
    int (*find)(const InventoryMap *, const ItemId *);
    int (*carried)(Object, const ItemId *);
    int (*stored)(Object, Object);
    Object (*add)(Object, Object, int, BYTE);
    BYTE (*can_store)(Object, Object);
    BYTE (*store)(Object, Object, int, BYTE);
} inventory;

static bool init_inventory(Object game)
{
    if (ref_at(game, 0x1962d98) != game + 0x11fec60 ||
        memcmp(game + 0x8fa230,  "\x48\x89\x5c\x24\x08\x4c\x8b\x49\x18", 9) ||
        memcmp(game + 0x348c40,  "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x48\x89\x7c\x24\x18", 15) ||
        memcmp(game + 0x1206a30, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x57\x48\x83\xec\x20\x48\x8b\xf1", 18) ||
        memcmp(game + 0x120d2c0, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x57\x48\x83\xec\x20\x48\x8b\x42\x20", 19) ||
        memcmp(game + 0x1205670, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10\x48\x89\x7c\x24\x20\x55\x41\x54", 18) ||
        memcmp(game + 0x120d220, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x80\x79\x68\x00", 14) ||
        memcmp(game + 0x120d8e0, "\x44\x88\x4c\x24\x20\x44\x89\x44\x24\x18\x53\x55\x56\x57", 14))
        return false;
    inventory.component = (void *)(game + 0x8fa230);
    inventory.find = (void *)(game + 0x348c40);
    inventory.carried = (void *)(game + 0x1206a30);
    inventory.stored = (void *)(game + 0x120d2c0);
    inventory.add = (void *)(game + 0x1205670);
    inventory.can_store = (void *)(game + 0x120d220);
    inventory.store = (void *)(game + 0x120d8e0);
    inventory.game = game;
    return true;
}

/* The native stack merge dereferences a loaded resource. Wait during
   restoration instead of treating a temporarily unloaded stack as absent. */
static bool stack_ready(const InventoryMap *map, const ItemId *key, Object resource)
{
    if (!map->slots) return !map->used && !map->capacity;
    if (map->capacity <= 0 || map->capacity > 65536 || (map->capacity & (map->capacity - 1)) ||
        map->used < 0 || map->used > map->capacity) return false;
    int index = inventory.find(map, key);
    if (index == -1) return true;
    if (index < 0 || index >= map->capacity) return false;
    const InventorySlot *slot = &map->slots[index];
    return slot->hash && !memcmp(&slot->key, key, sizeof *key) && slot->item && item_resource(slot->item) == resource;
}

/* Return false only before the first mutation. A partial or unconfirmed
   grant must never be retried automatically. The stream ticket pins resource. */
static bool grant_material(Object actor, Object resource, const LabMaterial *entry, int quantity,
                           char *status, size_t capacity)
{
    if (ref_at(resource, 0) != inventory.game + 0x1962d98 || resource[0xb1] != 1 ||
        (resource[0xd2] != 6 && resource[0xd2] != 10) || memcmp(resource + 8, entry->uuid, 16)) {
        snprintf(status, capacity, "Unexpected material resource. Nothing added.");
        return true;
    }
    const ItemId *key = resource_key(resource);
    if (!key) return false;
    if (memcmp(key, entry->key, sizeof *key)) {
        snprintf(status, capacity, "Inventory key mismatch. Nothing added.");
        return true;
    }
    CRITICAL_SECTION *access = (void *)(actor + 0x298);
    if (!TryEnterCriticalSection(access)) return false;
    Object pouch = inventory.component(actor + 0xa0, inventory.game + 0x21e41d0);
    Object stash = inventory.component(actor + 0xa0, inventory.game + 0x21e3620);
    if (!pouch || !stash || ref_at(pouch, 0x48) != actor || ref_at(stash, 0x48) != actor ||
        !stack_ready((const InventoryMap *)(pouch + 0x60), key, resource) ||
        !stack_ready((const InventoryMap *)(stash + 0x58), key, resource)) {
        LeaveCriticalSection(access);
        return false;
    }
    int before = inventory.carried(pouch, key);
    int saved = inventory.stored(stash, resource);
    if (before < 0 || saved < 0) {
        LeaveCriticalSection(access);
        return false;
    }
    inventory.add(pouch, resource, quantity, 1);
    long long carried = (long long)inventory.carried(pouch, key) - before;
    long long stored = (long long)inventory.stored(stash, resource) - saved;
    /* The pouch can accept fewer than requested. If the engine has already
       routed any excess, only offer the outstanding balance to the stash. */
    long long remaining = quantity - carried - stored;
    if (carried >= 0 && stored >= 0 && remaining > 0 && inventory.can_store(stash, resource)) {
        inventory.store(stash, resource, (int)remaining, 1);
        stored = (long long)inventory.stored(stash, resource) - saved;
    }
    LeaveCriticalSection(access);
    if (carried < 0 || stored < 0 || carried + stored > quantity)
        snprintf(status, capacity, "Check inventory for %s. Count changed unexpectedly.", entry->name);
    else if (!carried && !stored)
        snprintf(status, capacity, "No %s added. Check pouch and stash space.", entry->name);
    else
        snprintf(status, capacity, "%s\nAdded %lld of %d   Pouch %lld   Stash %lld",
                 entry->name, carried + stored, quantity, carried, stored);
    return true;
}
