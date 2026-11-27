#pragma once
#include <stdint.h>
typedef unsigned char *Object;
typedef struct { BYTE bytes[16]; } ItemId;
typedef struct { ItemId key; Object item; unsigned hash; unsigned padding; } InventorySlot;
typedef struct { InventorySlot *slots; int used; int capacity; } InventoryMap;
_Static_assert(sizeof(InventorySlot) == 32 && sizeof(InventoryMap) == 16, "Steam inventory layout");

static Object ref_at(Object object, size_t offset) { return *(Object *)(object + offset); }

static inline Object loaded_item_resource(Object handle)
{
    if (!handle || !ref_at(handle, 0) || !((*(uint64_t *)(handle + 8) >> 52) & 0x80))
        return NULL;
    return ref_at(ref_at(handle, 0), 0x20);
}

static inline Object item_resource(Object item)
{
    return loaded_item_resource(ref_at(item, 0x48));
}

static inline const ItemId *resource_key(Object resource)
{
    Object ref = ref_at(resource, 0x20);
    if (!ref || !ref_at(ref, 0))
        return NULL;
    return (const ItemId *)(ref_at(ref, 0) + 0x10);
}
