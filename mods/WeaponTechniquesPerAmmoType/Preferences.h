#pragma once

#include "../Inventory.h"

/* The wheel currently exposes up to three ammo slots. Leave room for other
   authored loadouts while bounding reads of the game's dynamic arrays. */
enum { max_slots = 64 };

struct Selection {
    ItemId ammo, technique;
    ItemId previous_technique, siblings[max_slots];
    int sibling_count;
};

static inline BOOL has_id(const ItemId *id)
{
    static const ItemId empty = {0};
    return memcmp(id, &empty, sizeof *id) != 0;
}

void open_preferences(void);
BOOL any_preferences(void);
BOOL preference_for(const ItemId *ammo, ItemId *technique);
void remember_selection(const struct Selection *edit);
