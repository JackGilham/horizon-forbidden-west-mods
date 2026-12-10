#pragma once
#include <windows.h>
#include "../Inventory.h"
#include <stdbool.h>

enum { max_shortlist = 256 };
typedef struct {
    DWORD count;
    ItemId ids[max_shortlist];
} Shortlist;

bool open_shortlist(void);
unsigned read_shortlist(Shortlist *out);
unsigned shortlist_revision(void);
bool shortlist_contains(const Shortlist *list, const ItemId *id);
bool is_shortlisted(const ItemId *id);
bool change_membership(const ItemId *id, bool selected);
