#pragma once
#include <shlobj.h>

typedef struct { ItemId anchor; Loadout page[2]; DWORD active; } OldWheelPair;
typedef struct { ItemId anchor; Loadout page[2]; DWORD active; Loadout old_second; PageQuickSwap quick[2]; } WheelPair;
_Static_assert(sizeof(OldWheelPair)==offsetof(WheelPair,old_second),"v1 layout prefix");
_Static_assert(offsetof(WheelPair,quick)==308,"v2 layout prefix");
enum { LIBRARY_VERSION=3 };

static bool contains_weapon(const Loadout *page,const ItemId *id)
{
    if (equal_id(id,&empty_id)) return false;
    for (int i=0;i<WHEEL_SLOTS;++i) if (equal_id(id,&page->slot[i])) return true;
    return false;
}

static bool clear_other_slots(Loadout *other,const Loadout *equipped)
{
    bool changed=false;
    for (int i=0;i<WHEEL_SLOTS;++i) {
        if (contains_weapon(equipped,&other->slot[i])) {
            other->slot[i]=empty_id;
            changed=true;
        }
    }
    return changed;
}

static void prune_quick_picks(WheelPair *pair)
{
    for (int i=0;i<2;++i) {
        PageQuickSwap *q=&pair->quick[i];
        WeaponPick *picks[]={&q->marked,&q->previous,&q->current};
        for (unsigned j=0;j<ARRAYSIZE(picks);++j)
            if (!contains_weapon(&pair->page[i],&picks[j]->weapon)) *picks[j]=(WeaponPick){0};
    }
}

/* An old native save may still have Wheel I's weapons equipped on II.
   Keep its exact sector signature only while it describes this layout. */
static bool valid_old_second(const WheelPair *pair)
{
    Loadout projected=pair->old_second;
    return clear_other_slots(&projected,&pair->page[0]) &&
           !memcmp(&projected,&pair->page[1],sizeof projected);
}

static void forget_obsolete_signature(WheelPair *pair)
{
    if (memcmp(&pair->old_second,&(Loadout){0},sizeof(Loadout)) && !valid_old_second(pair))
        pair->old_second=(Loadout){0};
}

static void claim_equipped(WheelPair *pair,const Loadout *equipped)
{
    pair->page[pair->active]=*equipped;
    clear_other_slots(&pair->page[pair->active^1],equipped);
    prune_quick_picks(pair);
    forget_obsolete_signature(pair);
}

typedef struct Deposit {
    Object actor;
    ItemId owner, weapon;
    LONG generation;
    struct Deposit *next;
} Deposit;

/* Search by the complete ordered list of native item-instance IDs. A game
   load never installs equipment. Old saves with a known layout can locate
   the other page even if they were saved on the opposite wheel. */
enum { PAIR_LIMIT = 128 };
typedef struct { DWORD version, count; WheelPair pairs[PAIR_LIMIT]; } Library;
static Library library;
static bool upgrade_pending;
static bool has_old_layouts;
static wchar_t library_path[MAX_PATH];
static HANDLE library_lock = INVALID_HANDLE_VALUE;

/* Slots are instance UUIDs. The native stash map is keyed by item type,
   so use the UUID of its value, and exclude copies still in the bag. */
typedef struct { ItemId id; bool also_carried; } StoredItem;
typedef struct { StoredItem *items; size_t count; } StoredItems;

static const InventoryMap *stash_map(Object actor)
{
    Object overflow=component(actor+0xa0,game+0x21e3620);
    if (!overflow || ref_at(overflow,0x48)!=actor) return NULL;
    const InventoryMap *map=(const InventoryMap *)(overflow+0x58);
    return map->slots && map->used>0 && map->used<=map->capacity && map->capacity<=65536 ? map : NULL;
}

static int compare_instance(const void *a, const void *b) { return memcmp(a,b,sizeof(ItemId)); }

static StoredItems stored_items(Object actor)
{
    StoredItems found={0};
    const InventoryMap *stash=stash_map(actor);
    Object carried=component(actor+0xa0,game+0x21e41d0);
    if (!stash || !carried) return found;
    const InventoryMap *bag=(const InventoryMap *)(carried+0x60);
    if (bag->used<0 || bag->capacity<bag->used || bag->capacity>65536 || (bag->capacity && !bag->slots)) return found;
    found.items=malloc((size_t)stash->used*sizeof(*found.items));
    if (!found.items) return found;
    for (int i=0;i<stash->capacity;++i) {
        const InventorySlot *slot=&stash->slots[i];
        if (!slot->hash) continue;
        if (!slot->item || found.count>=(size_t)stash->used) goto incomplete;
        StoredItem *entry=&found.items[found.count++];
        memcpy(&entry->id,slot->item+8,sizeof(ItemId));
        entry->also_carried=false;
    }
    if (found.count!=(size_t)stash->used) goto incomplete;
    qsort(found.items,found.count,sizeof(*found.items),compare_instance);
    for (size_t i=1;i<found.count;++i)
        if (equal_id(&found.items[i-1].id,&found.items[i].id)) goto incomplete;
    int seen=0;
    for (int i=0;i<bag->capacity;++i) {
        const InventorySlot *slot=&bag->slots[i];
        if (!slot->hash) continue;
        if (!slot->item || ++seen>bag->used) goto incomplete;
        StoredItem *entry=bsearch(slot->item+8,found.items,found.count,sizeof(*found.items),compare_instance);
        if (entry) entry->also_carried=true;
    }
    if (seen==bag->used) return found;
incomplete:
    free(found.items);
    return (StoredItems){0};
}

static bool clear_stored(WheelPair *pair, const StoredItems *stored, const Deposit *deposited)
{
    bool changed=false;
    Loadout *sets[]={&pair->page[0],&pair->page[1],&pair->old_second};
    for (unsigned page=0;page<ARRAYSIZE(sets);++page) for (int i=0;i<WHEEL_SLOTS;++i) {
        ItemId *id=&sets[page]->slot[i];
        if (equal_id(id,&empty_id)) continue;
        const StoredItem *entry=stored && stored->count ?
            bsearch(id,stored->items,stored->count,sizeof(*stored->items),compare_instance) : NULL;
        const Deposit *proof=deposited;
        while (proof && !equal_id(id,&proof->weapon)) proof=proof->next;
        if ((entry && !entry->also_carried) || proof) {
            *id=empty_id;
            changed=true;
        }
    }
    if (changed) {
        prune_quick_picks(pair);
        forget_obsolete_signature(pair);
    }
    return changed;
}

static bool valid_pair(const WheelPair *p)
{
    if (p->active>1 || !valid_loadout(&p->page[0]) || !valid_loadout(&p->page[1])) return false;
    Loadout second=p->page[1];
    if (clear_other_slots(&second,&p->page[0])) return false;
    for (int i=0;i<2;++i) {
        const PageQuickSwap *q=&p->quick[i];
        const WeaponPick *picks[]={&q->marked,&q->previous,&q->current};
        for (unsigned j=0;j<ARRAYSIZE(picks);++j) {
            const WeaponPick *pick=picks[j];
            if (equal_id(&pick->weapon,&empty_id) ? pick->ammo!=0 :
                pick->ammo<0 || pick->ammo>=MAX_AMMO_SLOTS || !contains_weapon(&p->page[i],&pick->weapon)) return false;
        }
    }
    return !memcmp(&p->old_second,&(Loadout){0},sizeof(Loadout)) ||
           (valid_loadout(&p->old_second) && valid_old_second(p));
}

static bool read_library(HANDLE f)
{
    LARGE_INTEGER length;
    DWORD bytes=0, header[2];
    if (!GetFileSizeEx(f,&length) || !ReadFile(f,header,sizeof header,&bytes,NULL) ||
        bytes!=sizeof header || !header[0] || header[0]>LIBRARY_VERSION || header[1]>PAIR_LIMIT) return false;
    bool legacy=header[0]==1;
    DWORD stride=legacy ? sizeof(OldWheelPair) : header[0]==2 ? offsetof(WheelPair,quick) : sizeof(WheelPair);
    if (length.QuadPart!=sizeof header+header[1]*stride) return false;
    library=(Library){.version=LIBRARY_VERSION,.count=header[1]};
    upgrade_pending=false;
    has_old_layouts=false;
    for (unsigned i=0;i<library.count;++i) {
        WheelPair *p=&library.pairs[i];
        if (!ReadFile(f,p,stride,&bytes,NULL) || bytes!=stride) return false;
        if (legacy) {
            if (p->active>1 || !valid_loadout(&p->page[0]) || !valid_loadout(&p->page[1])) return false;
            Loadout original=p->page[1];
            if (clear_other_slots(&p->page[1],&p->page[0])) {
                p->old_second=original;
                upgrade_pending=true;
            }
        }
        if (!valid_pair(p)) return false;
        if (memcmp(&p->old_second,&(Loadout){0},sizeof(Loadout))) has_old_layouts=true;
    }
    return true;
}

static bool open_library(void)
{
    wchar_t local[MAX_PATH], dir[MAX_PATH], lock_path[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, local) != S_OK ||
        swprintf(dir, ARRAYSIZE(dir), L"%ls\\HFW Second Weapon Wheel", local) < 0 ||
        (!CreateDirectoryW(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) ||
        swprintf(library_path, ARRAYSIZE(library_path), L"%ls\\loadouts-v3.bin", dir) < 0 ||
        swprintf(lock_path, ARRAYSIZE(lock_path), L"%ls\\loadouts.lock", dir) < 0) return false;
    library_lock = CreateFileW(lock_path, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (library_lock == INVALID_HANDLE_VALUE) return false;
    library.version = LIBRARY_VERSION;
    HANDLE f = CreateFileW(library_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        wchar_t prior[MAX_PATH];
        if (GetLastError()!=ERROR_FILE_NOT_FOUND || swprintf(prior,ARRAYSIZE(prior),L"%ls\\loadouts.bin",dir)<0) return false;
        f=CreateFileW(prior,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
        if (f==INVALID_HANDLE_VALUE) return GetLastError()==ERROR_FILE_NOT_FOUND;
    }
    bool ok=read_library(f);
    CloseHandle(f);
    return ok;
}

/* A partially completed cleanup may have already removed some of the
   recorded overlaps. Every other sector must match its saved position. */
static bool matches_old_second(const WheelPair *p,const Loadout *live)
{
    if (!memcmp(&p->old_second,&(Loadout){0},sizeof(Loadout))) return false;
    for (int i=0;i<WHEEL_SLOTS;++i)
        if (!equal_id(&live->slot[i],&p->page[1].slot[i]) &&
            !equal_id(&live->slot[i],&p->old_second.slot[i])) return false;
    return true;
}

static int match_pair(const Library *history, Object actor, const Loadout *live, const ItemId *anchor,
                      const StoredItems *stored, const Deposit *deposited, WheelPair *out)
{
    WheelPair observed={.page={[0]=*live}};
    clear_stored(&observed,stored,deposited);
    live=&observed.page[0];
    int match=-1, best=0;
    bool ambiguous=false;
    for (unsigned i = history->count; i > 0; --i) {
        if (!equal_id(anchor, &history->pairs[i-1].anchor)) continue;
        WheelPair candidate=history->pairs[i-1];
        clear_stored(&candidate,stored,deposited);
        const WheelPair *p=&candidate;
        for (unsigned j=0;j<3;++j) {
            unsigned page=j<2 ? p->active^j : 1;
            int rank=j<2 ? 2 : 1;
            if (rank<best) break;
            if (j<2 ? !memcmp(live,&p->page[page],sizeof *live) : matches_old_second(p,live)) {
                /* An empty page alone cannot identify a save without a
                   spear. Require its entire nonempty partner in this bag. */
                if (equal_id(anchor, &empty_id) && !memcmp(live, &(Loadout){0}, sizeof *live)) {
                    const Loadout *other = &p->page[page ^ 1];
                    ItemHints hints;
                    if (!memcmp(other, live, sizeof *live) || !resolve_bank(actor, other, &hints)) continue;
                }
                if (rank==best) {
                    if (out->active!=page || memcmp(out->page,p->page,sizeof out->page)) ambiguous=true;
                } else {
                    best=rank;
                    ambiguous=false;
                    *out = *p;
                    out->active = page;
                    match = (int)i-1;
                }
                break;
            }
        }
    }
    return ambiguous ? -2 : match;
}

static int find_pair_in(const Library *history, Object actor, const Loadout *live, const ItemId *anchor, WheelPair *out)
{
    if (!history->count) return -1;
    StoredItems stored=stored_items(actor);
    int match=match_pair(history,actor,live,anchor,&stored,NULL,out);
    free(stored.items);
    return match;
}

/* Replace the complete file atomically and retain both pre-switch layouts
   before making any equipment requests. Never truncate the last good file. */
static bool store_pair(int *index, const WheelPair *p)
{
    if (!valid_pair(p)) return false;
    int at = *index;
    if (at >= 0 && !upgrade_pending) {
        WheelPair *saved = &library.pairs[at];
        if (!memcmp(saved, p, sizeof *p)) return true;
        /* The native save identifies the active page whenever layouts differ.
           An ordinary unchanged switch needs no write on the frame thread. */
        if (equal_id(&saved->anchor, &p->anchor) && !memcmp(saved->page, p->page, sizeof p->page) &&
            !memcmp(&saved->old_second,&p->old_second,sizeof(Loadout)) && !memcmp(saved->quick,p->quick,sizeof p->quick) &&
            memcmp(&p->page[0], &p->page[1], sizeof(Loadout))) {
            saved->active = p->active;
            return true;
        }
    }
    if (at < 0 && library.count >= PAIR_LIMIT) return false;
    wchar_t tmp[MAX_PATH];
    if (swprintf(tmp, ARRAYSIZE(tmp), L"%ls.tmp", library_path) < 0) return false;
    HANDLE f = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    if (at < 0) at = (int)library.count++;
    WheelPair old = library.pairs[at];
    library.pairs[at] = *p;
    DWORD size = (DWORD)(offsetof(Library, pairs) + library.count * sizeof *p), bytes = 0;
    bool ok = WriteFile(f, &library, size, &bytes, NULL) && bytes == size && FlushFileBuffers(f);
    CloseHandle(f);
    if (ok) ok = MoveFileExW(tmp, library_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) {
        library.pairs[at] = old;
        if (*index < 0) --library.count;
        DeleteFileW(tmp);
        return false;
    }
    upgrade_pending=false;
    *index = at;
    return true;
}
