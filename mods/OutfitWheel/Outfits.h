#pragma once

/* The regular Inventory menu, group 1811, record 116, suppresses these
   InventoryItemResource UUIDs before adding owned outfits to its grid. */
static const ItemId excluded[] = {
    {{0x96,0xd5,0x0d,0x09,0xe7,0xdd,0x46,0xf4,0x85,0x0b,0x7b,0x69,0xfa,0x53,0x2f,0x95}},
    {{0x53,0x59,0x71,0x52,0xb7,0xe0,0x40,0xf9,0xa4,0x16,0x7a,0x76,0x9f,0x83,0xd9,0xb9}},
    {{0x9e,0xa0,0x21,0x73,0xc2,0xe4,0x45,0xcb,0x85,0x8e,0xf6,0x65,0x01,0x35,0x34,0x60}},
    {{0x18,0xc5,0x30,0x26,0x8f,0xde,0x40,0xba,0xbc,0x7b,0x5b,0x0e,0x3b,0x31,0x7b,0xd6}},
    {{0xb7,0xb7,0x89,0x39,0x8d,0x34,0x45,0x71,0x89,0x3a,0xca,0xbc,0xce,0xf1,0x2b,0x59}},
    {{0x4a,0x0c,0x78,0x1a,0x9b,0x30,0x49,0x40,0xb1,0xbc,0x28,0x7f,0x26,0xba,0xc0,0xb2}},
    {{0x1b,0xd5,0x3e,0xcc,0x03,0xca,0x49,0xc8,0xbe,0x1b,0x59,0xa1,0x21,0x68,0x8a,0x1c}},
    {{0x8c,0x2a,0xc3,0x1a,0x7f,0x59,0x44,0x0d,0xaf,0x8b,0xc5,0x9b,0xad,0x42,0x3e,0x0c}},
    {{0xcc,0x91,0x60,0x9b,0x77,0xb5,0x49,0x11,0x94,0x0b,0xe8,0x64,0x59,0x39,0x68,0x92}},
    {{0xdf,0x36,0xe0,0xa0,0xcc,0xda,0x4a,0x4d,0x89,0x1f,0xf5,0xb9,0x5c,0xec,0x03,0x80}},
    {{0x3e,0x28,0x45,0x80,0xab,0x36,0x4c,0xb1,0xa5,0xd3,0x7f,0x3a,0xb6,0x31,0xe4,0x8e}},
    {{0x23,0xb0,0x8a,0xa6,0xdb,0x49,0x48,0xa7,0x83,0xd1,0x34,0xca,0x13,0x67,0xb1,0x38}},
    {{0xdd,0xb7,0x63,0x32,0x4f,0x09,0x4f,0xb1,0xa1,0xdf,0xa6,0x6e,0x6a,0x4e,0x88,0xd4}},
    {{0x66,0x1e,0x07,0x99,0xa6,0x6c,0x42,0x8d,0xb1,0x1e,0x57,0xc3,0xd7,0x04,0x1d,0x00}},
    {{0x94,0x0b,0xaf,0x33,0x48,0x92,0x49,0x74,0x89,0x80,0x2e,0xff,0x05,0x8c,0x11,0x8a}},
    {{0xf0,0x67,0xc9,0xa7,0x86,0xea,0x40,0x18,0x8f,0x2d,0x9f,0x7d,0x62,0xc8,0x5e,0x1c}},
    {{0xbe,0x63,0x4c,0x67,0x58,0x03,0x4a,0x8c,0x88,0x61,0xdc,0x49,0x35,0xaa,0x20,0xd7}},
    {{0x74,0xdc,0x7a,0xbd,0x23,0x46,0x48,0xab,0xb4,0x04,0x5b,0xd8,0xb4,0x04,0xda,0xf7}},
    {{0xe8,0xe4,0x5b,0x83,0x0a,0xb4,0x46,0x91,0x8f,0x34,0xe7,0x60,0x6c,0xec,0x71,0xdf}},
    {{0x5b,0xd2,0x28,0x50,0x17,0x7b,0x42,0xca,0xb5,0x64,0xf3,0x87,0xaa,0xac,0x47,0xaa}},
    {{0x4f,0x02,0xb6,0xbc,0x70,0x96,0x42,0x36,0x95,0x49,0xca,0xc7,0x54,0x70,0xdd,0x64}},
    {{0x2d,0x9e,0x1b,0x05,0x34,0x39,0x4b,0x74,0xb5,0x03,0x11,0x97,0x9f,0x1e,0x8c,0xf6}},
    {{0x1d,0x73,0x8f,0xf3,0x00,0xb1,0x42,0x0f,0x90,0x37,0xc4,0xd5,0x9c,0x24,0x65,0x3d}},
};
static const ItemId outfit_slot_id = {{0x8e,0x41,0xb0,0x23,0xbb,0x81,0x48,0xff,0xac,0xa7,0x47,0xb5,0x9d,0x7b,0xcb,0x14}};
static const ItemId disabled_fact = {{0x09,0xa9,0xae,0xc5,0x7d,0x4c,0x48,0x47,0x9e,0x54,0xd4,0xce,0x5e,0x70,0xdc,0x20}};

/* Inventory's outfit class grouping (14435:4). Item tags also contain tribe
   and other labels, so only use names from this group. */
static const ItemId class_tags[] = {
    {{0x12,0x86,0x21,0x02,0x2a,0x2c,0x4e,0x5b,0x84,0xca,0x36,0x27,0x75,0x80,0xbb,0x5e}}, /* Mixed Gear */
    {{0x91,0x10,0x85,0x63,0x65,0x16,0x4a,0x11,0x92,0xeb,0x25,0x98,0xd8,0x48,0x8a,0xd9}}, /* Machine Master */
    {{0xe8,0xf8,0x79,0x62,0x00,0x8f,0x40,0x81,0x9d,0x14,0x4c,0xa3,0x89,0xe1,0x1e,0xb9}}, /* Warrior */
    {{0xe1,0x24,0xd4,0xf9,0x6f,0x39,0x43,0x56,0xbe,0x30,0x4e,0x64,0x30,0x22,0x0d,0xc5}}, /* Hunter */
    {{0xcb,0xc6,0xff,0x8d,0xc0,0x34,0x4f,0xcf,0xbf,0x84,0x9b,0x8a,0x78,0xe5,0xc5,0xe5}}, /* Infiltrator */
    {{0xca,0x67,0x46,0xb9,0x48,0xd6,0x49,0x5b,0xb7,0x58,0xfc,0xfa,0x37,0x4f,0x08,0x22}}, /* Survivor */
    {{0x8d,0xf6,0x49,0x33,0xd1,0xaf,0x4e,0x66,0xa3,0x61,0x2d,0xfa,0xf5,0xef,0x77,0x19}}, /* Trapper */
};

static Object (*local_player)(int);
static Object (*component)(Object, Object);
static Object (*outfit_settings)(Object);
static int (*slot_index)(Object, Object), (*item_index)(Object, Object);
static int (*find_key)(const InventoryMap *, const ItemId *);
static bool (*read_bool)(Object, const ItemId *, BYTE *);
static bool (*equip_item)(Object, Object, Object, bool);
static bool (*set_equipment)(Object, Object, int, bool);
static void (*display_name)(char **, Object, BYTE);
static void (*release_string)(char **);
static Object (*item_icon)(Object);
static int (*maximum_upgrade)(Object);
static Object (*skill_settings)(Object), (*upgrade_settings)(Object);

enum { MAX_DIAMONDS = 8, MAX_WEAVES = 6, MAX_SKILLS = 6 };
enum { WEAVE_UNRATED = -1 };
enum DetailMode { DETAILS_NONE, DETAILS_ICONS, DETAILS_FULL };
static enum DetailMode weave_display = DETAILS_FULL, skill_display = DETAILS_FULL;
typedef struct { int grade; char *name; } Weave;
typedef struct { ItemId id; int rank; Object icon; char *name; } OutfitSkill;
typedef struct {
    int upgrades, completed, weaves, skills;
    Weave weave[MAX_WEAVES];
    OutfitSkill skill[MAX_SKILLS];
} OutfitDetails;

static void copy_label(char *dest, size_t size, const char *text);

static char *localized_name_string(Object name)
{
    if (!name || !ref_at(name,0)) return NULL;
    char **(*localized)(Object,char **) = (void *)ref_at(ref_at(name,0),0x20);
    char *value = NULL;
    if (localized) localized(name,&value);
    return value;
}

static void localized_name_into(Object name, char *dest, size_t size)
{
    char *value = localized_name_string(name);
    if (value) {
        copy_label(dest,size,value);
        release_string(&value);
    }
}

static int array_count(Object array)
{
    if (!array || !ref_at(array,8)) return 0;
    int count = *(int *)array;
    return count > 0 && count <= 1024 && (unsigned)count <= *(unsigned *)(array+4) ? count : 0;
}

static void add_skills(OutfitDetails *details, Object levels)
{
    int count = array_count(levels);
    for (int i = 0; i < count; ++i) {
        Object level = ((Object *)ref_at(levels,8))[i];
        Object stat = level ? ref_at(level,0x20) : NULL;
        if (!stat) continue;
        int rank = *(int *)(level+0x28);
        if (rank <= 0 || rank > 1024) continue;
        int at = 0;
        while (at < details->skills && memcmp(&details->skill[at].id,stat+8,sizeof(ItemId))) ++at;
        if (at < details->skills) { details->skill[at].rank += rank; continue; }
        Object desc = ref_at(stat,0x28);
        if (!desc || at == MAX_SKILLS) continue;
        OutfitSkill *skill = &details->skill[at];
        if (skill_display == DETAILS_FULL) {
            skill->name = localized_name_string(ref_at(desc,0x20));
            if (!skill->name) continue;
            if (!*skill->name) { release_string(&skill->name); continue; }
        } else if (!ref_at(desc,0x38)) continue;
        memcpy(&skill->id,stat+8,sizeof skill->id);
        skill->rank = rank;
        skill->icon = ref_at(desc,0x38);
        ++details->skills;
    }
}

/* Inventory (153431c) reads the base levels plus just the current upgrade
   stage. Earlier stage bonuses repeat in the current definition. Weave
   bonuses belong to the installed items and are displayed separately. */
static void outfit_skills(Object resource, OutfitDetails *details)
{
    if (!resource || !array_count(resource+0x38)) return;
    Object base = skill_settings(resource);
    if (base) add_skills(details,base+0x20);
    if (!details->completed) return;
    Object settings = upgrade_settings(resource);
    if (!settings || details->completed > array_count(settings+0x30)) return;
    Object stage = ((Object *)ref_at(settings,0x38))[details->completed-1];
    if (stage) add_skills(details,stage+0x40);
}

/* Read the same instance state as the stock weapon detail row. Carried
   outfits can have saved runtime data instead of a spawned entity. */
static void read_instance_details(Object item, OutfitDetails *details)
{
    Object entity = ref_at(item,0x88), upgrade = NULL, sockets = NULL;
    const int *index = NULL;
    if (entity) {
        upgrade = component(entity+0xa0,game+0x21e9230);
        if (upgrade) index = (const int *)(upgrade+0x54);
        if (weave_display != DETAILS_NONE) {
            Object moddable = component(entity+0xa0,game+0x21e71b0);
            if (moddable) sockets = moddable+0x50;
        }
    } else {
        int count = *(int *)(item+0x78);
        Object *saved = (Object *)ref_at(item,0x80);
        if (!saved || count <= 0 || count > 1024 || count > *(int *)(item+0x7c)) return;
        for (int i = 0; i < count; ++i) {
            Object data = saved[i];
            if (!data || !ref_at(data,0)) continue;
            Object (*get_type)(Object) = (void *)ref_at(ref_at(data,0),0);
            if (!get_type) continue;
            Object type = get_type(data);
            if (type == game+0x21e9de0) index = (const int *)(data+0x20);
            if (type == game+0x21e6fa0) sockets = data+0x20;
        }
    }
    if (index) {
        int maximum = maximum_upgrade(item);
        if (maximum > 0 && maximum <= MAX_DIAMONDS && *index >= -1 && *index < maximum) {
            details->upgrades = maximum;
            details->completed = *index+1;
        }
    }
    if (weave_display == DETAILS_NONE || !sockets) return;
    int count = *(int *)sockets;
    Object rows = ref_at(sockets,8);
    if (!rows || count <= 0 || count > 1024 || count > *(int *)(sockets+4)) return;
    for (int i = 0; i < count && details->weaves < MAX_WEAVES; ++i) {
        Object row = rows+i*0x18, definition = ref_at(row,0x10);
        /* Locked sockets may already own the weave they will unlock. The
           socket's instance flag decides whether its bonus is active. */
        if (!definition || !definition[0x30] || !row[8]) continue;
        Object weave = ref_at(row,0);
        Object res = weave ? item_resource(weave) : NULL;
        if (!res) continue;
        Weave *entry = &details->weave[details->weaves++];
        entry->grade = res[0xd1] <= 6 ? res[0xd1] : WEAVE_UNRATED;
        if (weave_display == DETAILS_FULL && ref_at(res,0x48))
            display_name(&entry->name,res,0); /* Inventory expands MOD_NAME and MOD_VALUE. */
    }
}

typedef struct { Object actor, slot, equipment, outfit; const InventoryMap *map; } Wardrobe;
typedef struct { ItemId id; char name[256], category[128]; int inventory_index; BYTE rarity; bool equipped; } Outfit;
typedef struct { Outfit *items; int count, capacity, equipped; } OutfitList;

static bool same_id(const void *a, const void *b) { return memcmp(a, b, sizeof(ItemId)) == 0; }

static bool valid_map(const InventoryMap *m)
{
    return m && m->used >= 0 && m->capacity >= m->used && m->capacity <= 65536 &&
           (!m->capacity || m->slots);
}

static bool wardrobe(Object actor, Wardrobe *w)
{
    if (!actor) return false;
    Object outfit = component(actor + 0xa0, game + 0x21cad60);
    Object config = outfit ? ref_at(outfit, 0x30) : NULL;
    /* TelemetrySlotType on the player's stock outfit component is the same
       PlayerOutfitSlotType as Inventory.OutfitSlot. Check both type and UUID. */
    if (!config || ref_at(config, 0) != game + 0x194aa40) return false;
    Object slot = ref_at(config, 0x60);
    if (!slot || !same_id(slot+8, &outfit_slot_id)) return false;
    Object inventory = component(actor + 0xa0, game + 0x21e41d0);
    Object equipment = component(actor + 0xa0, game + 0x21e7310);
    if (!inventory || !equipment) return false;
    *w = (Wardrobe){actor, slot, equipment, outfit, (const InventoryMap *)(inventory + 0x60)};
    return valid_map(w->map);
}

static bool can_change_outfit(void)
{
    /* Inventory.can_equip (1543390) reads this BooleanFact in the global
       context. The stock BooleanFact getter (345df0) takes both locks in
       this order and uses the asset's false default for an unset fact. */
    Object mgr = ref_at(game, 0x897a600);
    if (!mgr) return false;
    SRWLOCK *lock = (SRWLOCK *)(mgr + 0x10);
    AcquireSRWLockShared(lock);
    const InventoryMap *contexts = (const InventoryMap *)(mgr + 0x18);
    bool valid = valid_map(contexts);
    BYTE disabled = 0;
    if (valid && contexts->used) {
        const ItemId *global = (const ItemId *)(game + 0x1831870);
        int i = find_key(contexts, global);
        if (i >= 0 && i < contexts->capacity) {
            const InventorySlot *s = &contexts->slots[i];
            if (s->hash && same_id(&s->key, global) && s->item) {
                BYTE value = 0;
                if (read_bool(s->item, &disabled_fact, &value)) disabled = value;
            }
        }
    }
    ReleaseSRWLockShared(lock);
    return valid && !disabled;
}

static Object owned_resource(const Wardrobe *w, const InventorySlot *s)
{
    Object item = s->item;
    if (!s->hash || !item || *(int *)(item + 0x50) <= 0) return NULL;
    Object res = item_resource(item);
    if (!res || res[0xd2] != 5 || res[0xb0] != 3) return NULL;
    const ItemId *key = resource_key(res);
    if (!key || !same_id(key, &s->key)) return NULL;
    for (size_t i = 0; i < ARRAYSIZE(excluded); ++i)
        if (same_id(res + 8, &excluded[i])) return NULL;
    Object settings = outfit_settings(res);
    if (!settings) return NULL;
    int count = *(int *)(settings + 0x28);
    Object *parts = *(Object **)(settings + 0x30);
    if (!parts || count <= 0 || count > 1024) return NULL;
    for (int i = 0; i < count; ++i)
        if (parts[i] && ref_at(parts[i], 0x20) == w->slot) return res;
    return NULL;
}

static Object matching_item(const Wardrobe *w, int index, const ItemId *id)
{
    const InventorySlot *s = &w->map->slots[index];
    return s->hash && s->item && same_id(s->item + 8, id) && owned_resource(w, s) ? s->item : NULL;
}

static Object resolve_outfit(const Wardrobe *w, const Outfit *row)
{
    /* The index is a hint only. A rehash or a replacement stack must never
       turn an old selection into a different outfit. */
    if (row->inventory_index >= 0 && row->inventory_index < w->map->capacity) {
        Object item = matching_item(w, row->inventory_index, &row->id);
        if (item) return item;
    }
    for (int i = 0; i < w->map->capacity; ++i) {
        Object item = matching_item(w, i, &row->id);
        if (item) return item;
    }
    return NULL;
}

static int by_name(const void *a, const void *b)
{
    const Outfit *left = a, *right = b;
    int order = strcmp(left->name, right->name);
    return order ? order : memcmp(&left->id, &right->id, sizeof(ItemId));
}

static void copy_label(char *dest, size_t size, const char *text)
{
    size_t len = strlen(text);
    if (len >= size) {
        len = size-1;
        while (len && ((unsigned char)text[len] & 0xc0) == 0x80) --len;
    }
    memcpy(dest,text,len);
    dest[len] = 0;
}

static void category_name(Object resource, char *dest, size_t size)
{
    dest[0] = 0;
    int count = *(int *)(resource+0xd8);
    Object *tags = (Object *)ref_at(resource,0xe0);
    if (!tags || count < 1 || count > 1024) return;
    for (int t = 0; t < count; ++t) {
        Object tag = tags[t];
        if (!tag) continue;
        for (size_t i = 0; i < ARRAYSIZE(class_tags); ++i) {
            if (!same_id(tag+8,&class_tags[i])) continue;
            Object description = ref_at(tag,0x20);
            Object name = description ? ref_at(description,0x20) : NULL;
            localized_name_into(name,dest,size);
            if (*dest) return;
        }
    }
}

static bool collect_outfits(const Wardrobe *w, OutfitList *list)
{
    list->count = 0;
    list->equipped = -1;
    int active = slot_index(w->outfit, w->slot);
    for (int i = 0; i < w->map->capacity; ++i) {
        const InventorySlot *s = &w->map->slots[i];
        Object res = owned_resource(w, s);
        if (!res) continue;
        if (list->count == list->capacity) {
            int capacity = list->capacity ? list->capacity * 2 : 16;
            Outfit *items = realloc(list->items, (size_t)capacity * sizeof *items);
            if (!items) { list->count = 0; return false; }
            list->items = items;
            list->capacity = capacity;
        }
        Outfit *row = &list->items[list->count++];
        row->inventory_index = i;
        row->rarity = res[0xd1];
        category_name(res,row->category,sizeof row->category);
        memcpy(&row->id, s->item + 8, sizeof row->id);
        row->equipped = active >= 0 && item_index(w->equipment, s->item) == active;
        char *name = NULL;
        if (ref_at(res, 0x48)) display_name(&name, res, 1);
        copy_label(row->name,sizeof row->name,name && *name ? name : "Outfit");
        if (name) release_string(&name);
    }
    if (list->count > 1) qsort(list->items, list->count, sizeof(Outfit), by_name);
    for (int i = 0; i < list->count; ++i)
        if (list->items[i].equipped) { list->equipped = i; break; }
    return true;
}

static bool commit_outfit(Object actor, const Outfit *wanted)
{
    Wardrobe w;
    if (!wardrobe(actor, &w) || !can_change_outfit()) return false;
    Object item = resolve_outfit(&w, wanted);
    if (!item) return false;
    int active = slot_index(w.outfit, w.slot);
    if (active < 0 || active == item_index(w.equipment, item)) return false;
    /* Apply Look sets VisualsOnlyApplied. EquipOutfitItem would clear it and
       show the new outfit, so do what Inventory's Equip (1540550) does and
       change only the worn item. */
    if (w.outfit[0x180]) return set_equipment(w.equipment, item, active, false);
    return equip_item(actor, item, w.slot, false);
}
