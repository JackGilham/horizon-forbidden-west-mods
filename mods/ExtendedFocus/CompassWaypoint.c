#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <MinHook.h>
#include <string.h>

typedef BYTE *Object;
static Object image;
static CRITICAL_SECTION *marker_lock;
static _Thread_local Object clicked_marker;
static void *free_waypoint_continue __attribute__((used));
static void (*select_marker)(Object, Object, Object);
static void (*attach_waypoint)(Object, Object), (*source_removed)(Object, Object);
static void (*choose_group_icons)(Object);
static void (*init_settings)(Object), (*drop_string)(Object);
static Object (*register_marker)(Object, Object, Object, Object, void *);
static void (*destroy_marker)(Object, unsigned);

enum { embedded_marker = 0x60, owns_marker = 0x1d0, selected_source = 0x1e0 };
static Object ptr(Object obj, size_t offset) { return *(Object *)(obj + offset); }
typedef struct { int count, capacity; Object *items; } Rows;
static const BYTE waypoint_tag[16] = {
    0x85,0x59,0x64,0x12,0x03,0xb1,0x4b,0x51,0xb5,0x75,0xbd,0x3c,0x88,0x60,0xf8,0xd5
};
static struct { BYTE anchor[16], tag[16]; } selected_id;

/* The free-position constructor already owns the yellow flag, its world
   anchor and both icon sizes. Enable the normal and waypointed compass
   records before it publishes that marker. Bit 2 pins it at the bar's edge. */
static __attribute__((naked)) void show_free_waypoint(void)
{
    __asm__("orb $5, 0x62(%rsp)\n"
            "orb $5, 0x82(%rsp)\n"
            "jmp *free_waypoint_continue(%rip)\n");
}

/* Selecting an existing map icon can construct several wrappers for a quest
   group. Keep the actual click available only during that selection call. */
static void on_select(Object manager, Object marker, Object map)
{
    Object previous = clicked_marker;
    EnterCriticalSection(marker_lock);
    memset(&selected_id, 0, sizeof selected_id);
    LeaveCriticalSection(marker_lock);
    clicked_marker = marker;
    select_marker(manager, marker, map);
    clicked_marker = previous;
}

static BOOL needs_replacement(Object manager, Object source)
{
    /* A refreshed quest can contain several different destinations. Require
       the original anchor and marker type as well as the selected group. */
    Object group = ptr(manager, 0x48);
    if (!group || group != ptr(source, 0x160)) return FALSE;
    Object anchor = ptr(source, 0), type = ptr(source, 8);
    static const BYTE zero[16] = {0};
    if (!anchor || !type || !memcmp(selected_id.anchor, zero, sizeof zero) ||
        memcmp(selected_id.anchor, anchor + 4, sizeof zero) ||
        memcmp(selected_id.tag, type + 8, sizeof zero)) return FALSE;
    int count = *(int *)(manager + 0x38);
    int capacity = *(int *)(manager + 0x3c);
    Object *wrappers = *(Object **)(manager + 0x40);
    if (count < 0 || count > capacity || (count && !wrappers)) return FALSE;
    for (int i = 0; i < count; ++i)
        if (wrappers[i] && wrappers[i][owns_marker]) return FALSE;
    return TRUE;
}

static void add_compass_flag(Object owner, Object source, BOOL reattached)
{
    /* A snapped waypoint borrows a POI marker. Its own inline marker slot
       is empty and its stock destructor releases that slot when occupied.
       Give the compass a flag on the same ref-counted position anchor. */
    if (!owner || !source || source == owner + embedded_marker) return;
    EnterCriticalSection(marker_lock);
    Object manager = ptr(owner, 0x10);
    if (manager && !owner[owns_marker] && ptr(owner, selected_source) == source &&
        (clicked_marker == source || (!clicked_marker && reattached && needs_replacement(manager, source)))) {
        Object anchor = ptr(source, 0), type = ptr(manager, 0), flag = ptr(manager, 8);
        if (anchor && type && flag) {
            if (clicked_marker == source && ptr(source, 8)) {
                memcpy(selected_id.anchor, anchor + 4, 16);
                memcpy(selected_id.tag, ptr(source, 8) + 8, 16);
            }
            _Alignas(16) BYTE settings[0x150] = {0};
            init_settings(settings);
            settings[0x32] |= 5;
            settings[0x52] |= 5;
            *(Object *)(settings + 0xd8) = flag;
            *(Object *)(settings + 0x110) = ptr(manager, 0x10);
            register_marker(owner + embedded_marker, anchor, type, settings, NULL);
            owner[owns_marker] = 1;
            drop_string(settings + 0xc8);
            drop_string(settings + 0xc0);
            drop_string(settings + 0x38);
            drop_string(settings + 0x18);
        }
    }
    LeaveCriticalSection(marker_lock);
}

/* Compass sources at the same position share one display group. The game's
   ordinary priority sort can pick the POI over its flag. Resolve that tie
   when the group changes, before the compass is notified. */
static Object visible_flag(const Rows *rows)
{
    for (int i = 0; i < rows->count; ++i) {
        Object row = rows->items[i], marker = ptr(row, 0), type = ptr(marker, 8);
        if ((row[0x20] & 1) && type && !memcmp(type + 8, waypoint_tag, sizeof waypoint_tag))
            return row;
    }
    return NULL;
}

static void on_choose_icons(Object group)
{
    choose_group_icons(group);
    if (ptr(group, 0)[8] != 1) return;
    const Rows *roots = (const Rows *)(group + 0x48);
    if (roots->count == 1 && !((Rows *)(roots->items[0] + 8))->count) return;
    Object flag = visible_flag(roots);
    for (int i = 0; !flag && i < roots->count; ++i)
        flag = visible_flag((const Rows *)(roots->items[i] + 8));
    if (flag) {
        *(Object *)(group + 0x60) = flag;
        *(Object *)(group + 0x68) = NULL;
        *(Object *)(group + 0x70) = NULL;
        group[0x78] &= (BYTE)~3; /* Clear the attached/breadcrumb roles. */
    }
}

static void on_attach(Object owner, Object source)
{
    attach_waypoint(owner, source);
    add_compass_flag(owner, source, __builtin_return_address(0) == image + 0x13f088a);
}

/* The game calls this observer under its recursive marker lock. A streamed
   POI can disappear before its waypoint wrapper is destroyed. Unpublish
   the compass copy while the source and the wrapper are both still valid. */
static void on_source_removed(Object owner, Object source)
{
    if (source && source != owner + embedded_marker &&
        ptr(owner, selected_source) == source && owner[owns_marker]) {
        owner[owns_marker] = 0;
        destroy_marker(owner + embedded_marker, 0);
    }
    source_removed(owner, source);
}

void install_compass_waypoint(Object game)
{
    if (image) return;
    struct Site { unsigned rva; const char *bytes; size_t length; void *hook; void **original; };
    const struct Site sites[] = {
        {0x133a35d, "\x4c\x8d\x4c\x24\x30\x4c\x89\x74\x24\x20", 10, show_free_waypoint, &free_waypoint_continue},
        {0x1338d00, "\x4c\x89\x44\x24\x18\x48\x89\x4c\x24\x08", 10, on_select, (void **)&select_marker},
        {0x133a3f0, "\x48\x89\x74\x24\x18\x57\x48\x83\xec\x40", 10, on_attach, (void **)&attach_waypoint},
        {0x1339e60, "\x40\x53\x48\x83\xec\x20\x48\x8b\xd9\x48\x3b\x91\xe0\x01\x00\x00", 16, on_source_removed, (void **)&source_removed},
        {0x138b010, "\x40\x55\x56\x57\x41\x57\x48\x83\xec\x48", 10, on_choose_icons, (void **)&choose_group_icons},
    };
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i)
        if (memcmp(game + sites[i].rva, sites[i].bytes, sites[i].length)) return;
    if (memcmp(game + 0x133a20a, "\x48\x8d\x4c\x24\x30\xe8\x2c\xe6\xb2\xff", 10) ||
        memcmp(game + 0x133a370, "\xe8\xab\xcd\x04\x00", 5) ||
        memcmp(game + 0x13f0885, "\xe8\x66\x9b\xf4\xff", 5)) return;
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return;
    image = game;
    marker_lock = (void *)(game + 0x8959ec0);
    init_settings = (void *)(game + 0xe68840);
    register_marker = (void *)(game + 0x1387120);
    destroy_marker = (void *)(game + 0xe6c090);
    drop_string = (void *)(game + 0x107850);
    size_t count = 0;
    for (; count < ARRAYSIZE(sites); ++count)
        if (MH_CreateHook(game + sites[count].rva, sites[count].hook, sites[count].original) != MH_OK) break;
    if (count == ARRAYSIZE(sites)) {
        size_t queued = 0;
        for (; queued < count; ++queued)
            if (MH_QueueEnableHook(game + sites[queued].rva) != MH_OK) break;
        if (queued == count && MH_ApplyQueued() == MH_OK) return;
    }
    while (count) MH_RemoveHook(game + sites[--count].rva);
    image = NULL;
}
