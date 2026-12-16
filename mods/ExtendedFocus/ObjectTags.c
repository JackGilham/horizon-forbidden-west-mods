#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <MinHook.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef BYTE *Obj;
static Obj image;
static Obj (*component)(Obj, Obj);
static BYTE (*valid_selection)(Obj, BYTE);
static BYTE (*stock_manual_tag)(Obj);
static void (*tag_message)(Obj, Obj), (*prepare_removal)(Obj, Obj), (*finish_looting)(Obj);
static void (*query_loot)(Obj, Obj), (*set_tag)(Obj, Obj, BYTE);
static void *(*allocate)(size_t);
static void (*link_weak)(Obj), (*init_settings)(Obj), (*drop_string)(Obj), (*release)(Obj);
static void (*register_marker)(Obj, Obj, Obj, Obj, void *), (*unregister_marker)(Obj, unsigned);
static Obj ptr(Obj p, size_t offset) { return *(Obj *)(p + offset); }

#include "FocusCache.h"
static const BYTE marker_id[16] = {0x95,0x77,0x7b,0x6d,0x9c,0xff,0x4c,0x4a,0x91,0xbe,0x03,0xeb,0xb2,0xdc,0x20,0x47};
static const BYTE hud_icon_id[16] = {0x49,0x3c,0x57,0x56,0xff,0x9d,0x43,0x5a,0x83,0x99,0x1d,0xed,0x58,0x8f,0x76,0xc2};
static const BYTE safe_icon_id[16] = {0xab,0x69,0xaf,0x2f,0xc1,0x5f,0x4d,0xdf,0xb7,0x86,0xa1,0x71,0x5a,0x63,0x7b,0x75};
static SRWLOCK asset_lock;
static Obj marker_type, hud_icon, safe_icon;

static BOOL matches(Obj object, unsigned vt, const BYTE id[16])
{
    return object && ptr(object, 0) == image + vt && !memcmp(object + 8, id, 16);
}

static void retain(Obj object) { InterlockedIncrement((volatile LONG *)(object + 0x18)); }

static void remember(Obj *slot, Obj object, unsigned vt, const BYTE id[16])
{
    if (!matches(object, vt, id)) return;
    retain(object);
    AcquireSRWLockExclusive(&asset_lock);
    Obj old = *slot;
    *slot = object;
    ReleaseSRWLockExclusive(&asset_lock);
    if (old) release(old);
}

/* Constant work per group. The HUD's own tag glyph is available even in
   areas where no enemy has streamed in its awareness palette. */
void observe_tag_assets(int count, Obj *items)
{
    if (count == 2) remember(&marker_type, items[1], 0x1986918, marker_id);
    if (count == 8) remember(&safe_icon, items[3], 0x1843880, safe_icon_id);
    if (count == 16087) {
        static const BYTE rep_id[16] = {0x77,0xbd,0xc7,0x36,0x83,0xf7,0x46,0xc4,0x8e,0xea,0xd3,0xc8,0x2f,0x0e,0x84,0xeb};
        if (matches(items[10505], 0x199d608, rep_id)) {
            remember(&marker_type, ptr(items[10505], 0x20), 0x1986918, marker_id);
            remember(&hud_icon, items[8492], 0x1843880, hud_icon_id);
        }
    }
    if (count == 25 && matches(items[5], 0x1941a20, cache_id))
        items[5][0x29] = 0; /* Loot caches can be selected across Focus trigger boundaries. */
}

typedef struct Marker {
    struct Marker *next;
    Obj target, icon;
    BOOL ready, cancelled;
    _Alignas(16) BYTE native[0x170];
} Marker;
static SRWLOCK marker_lock;
static Marker *markers[64];
static volatile LONG marker_count;

/* The lists contain only direct tags without an AwarenessMarkerComponent.
   No update callback or scan of world entities is needed. */
static Marker **find_marker(Obj target)
{
    uintptr_t key = (uintptr_t)target >> 4;
    Marker **p = &markers[(key ^ (key >> 8)) & 63];
    while (*p && (*p)->target != target) p = &(*p)->next;
    return p;
}

static void destroy_marker(Marker *m)
{
    if (m->ready) unregister_marker(m->native, 0);
    if (m->icon) release(m->icon);
    free(m);
}

static void remove_marker(Obj target)
{
    if (!__atomic_load_n(&marker_count, __ATOMIC_ACQUIRE)) return;
    AcquireSRWLockExclusive(&marker_lock);
    Marker **slot = find_marker(target), *m = *slot;
    if (m) {
        *slot = m->next;
        InterlockedDecrement(&marker_count);
        m->cancelled = TRUE;
        if (!m->ready) m = NULL; /* Creator owns a pending registration. */
    }
    ReleaseSRWLockExclusive(&marker_lock);
    if (m) destroy_marker(m);
}

static BOOL build_marker(Marker *m, Obj entity)
{
    AcquireSRWLockShared(&asset_lock);
    Obj type = marker_type, icon = safe_icon ? safe_icon : hud_icon;
    if (type && icon) {
        retain(type);
        retain(icon);
    }
    ReleaseSRWLockShared(&asset_lock);
    if (!type || !icon) return FALSE;
    m->icon = icon; /* Native marker settings borrow the texture. */
    Obj anchor = allocate(0xa0);
    if (!anchor) {
        release(type);
        return FALSE;
    }
    /* Same weak entity anchor as AwarenessMarkerComponent::MsgEntityInit.
       The native marker takes its first reference and destroys it on removal. */
    memset(anchor, 0, 0xa0);
    memcpy(anchor + 4, entity + 8, 16);
    *(Obj *)(anchor + 0x20) = entity + 0x20;
    *(Obj *)(anchor + 0x38) = anchor + 0x20;
    link_weak(anchor + 0x20);
    _Alignas(16) BYTE settings[0x150] = {0};
    init_settings(settings);
    settings[0x64] |= 1; /* Set by the stock direct-tag marker at 0xee02e1. */
    *(Obj *)(settings + 0xd8) = icon;
    register_marker(m->native, anchor, type, settings, NULL);
    drop_string(settings + 0xc8);
    drop_string(settings + 0xc0);
    drop_string(settings + 0x38);
    drop_string(settings + 0x18);
    release(type);
    return TRUE;
}

static void add_marker(Obj target, Obj entity)
{
    AcquireSRWLockExclusive(&marker_lock);
    Marker **slot = find_marker(target);
    Marker *m = *slot ? NULL : calloc(1, sizeof *m);
    if (m) {
        m->target = target;
        *slot = m;
        InterlockedIncrement(&marker_count);
    }
    ReleaseSRWLockExclusive(&marker_lock);
    if (!m) return;
    /* HUD registration notifies listeners. Never enter game code under a
       list lock. An untag during registration cancels this exact instance. */
    BOOL built = build_marker(m, entity);
    AcquireSRWLockExclusive(&marker_lock);
    m->ready = built;
    BOOL discard = !built || m->cancelled;
    if (!built && !m->cancelled) {
        *find_marker(target) = m->next;
        InterlockedDecrement(&marker_count);
    }
    ReleaseSRWLockExclusive(&marker_lock);
    if (discard) destroy_marker(m);
}

static BOOL has_loot(Obj loot)
{
    return remaining_cache_loot(loot, query_loot);
}

static void clear_cache_tag(Obj target, Obj entity)
{
    remove_marker(target);
    Obj systems = ptr(image, 0x8983150);
    Obj manager = systems ? ptr(systems, 0x258) : NULL;
    if (manager) set_tag(manager, entity, 0);
}

static void on_tag(Obj target, Obj msg)
{
    if (msg[0x30] && !msg[0x33]) {
        Obj entity = ptr(target, 0x48);
        if (entity && !component(entity + 0xa0, image + 0x2197a90)) {
            Obj loot = matches(ptr(target, 0x30), 0x1941a20, cache_id)
                ? component(entity + 0xa0, image + 0x21cdc00) : NULL;
            if (loot && !has_loot(loot)) clear_cache_tag(target, entity);
            else if (target[0x5d] && target[0x5e]) add_marker(target, entity);
            else remove_marker(target); /* Authored invalid condition or parts-of-interest veto. */
        } else remove_marker(target);
    } else remove_marker(target);
    tag_message(target, msg);
}

static void on_removal(Obj target, Obj msg)
{
    remove_marker(target);
    prepare_removal(target, msg);
}

static void on_finish_looting(Obj loot)
{
    if (__atomic_load_n(&marker_count, __ATOMIC_ACQUIRE)) {
        Obj entity = ptr(loot, 0x48);
        Obj target = entity ? component(entity + 0xa0, image + 0x21c0020) : NULL;
        if (target && target[0x5a] && matches(ptr(target, 0x30), 0x1941a20, cache_id) && !has_loot(loot))
            clear_cache_tag(target, entity);
    }
    finish_looting(loot);
}

/* Match the Play Audio Log check in both Focus input (0x106d2e0) and
   the HUD (0x1499563). A streaming reference can have an empty ID. */
static BOOL has_audio_log(Obj focus)
{
    Obj cube = ptr(focus, 0x3a8);
    Obj audio = cube ? ptr(cube, 0x78) : NULL;
    Obj entry = audio ? ptr(audio, 0) : NULL;
    static const BYTE empty[16];
    return entry && memcmp(entry + 0x10, empty, sizeof empty) != 0;
}

/* This gate controls both the prompt and input. The game can consume
   Tag Part before it checks for a part, ahead of Play Audio Log. Keep
   the original Taggable rule on recordings, even with a shared button. */
static BYTE allow_manual_tag(Obj focus)
{
    if (focus[0x177] || !focus[0x4b0] || focus[0x164] < 4) return FALSE;
    if (has_audio_log(focus)) return stock_manual_tag(focus);
    return valid_selection(focus + 0x200, 0);
}

BOOL install_object_tags(Obj game)
{
    if (image) return TRUE;
    struct Site { unsigned rva; const char *bytes; size_t length; void *hook; void **original; };
    const struct Site sites[] = {
        {0x106e200, "\x48\x83\xec\x28\x80\xb9\x77\x01\x00\x00\x00", 11, allow_manual_tag, (void **)&stock_manual_tag},
        {0x1085950, "\x48\x8b\xc4\x48\x89\x48\x08\x55\x53", 9, on_tag, (void **)&tag_message},
        {0x1084c80, "\x40\x53\x56\x57\x48\x83\xec\x50", 8, on_removal, (void **)&prepare_removal},
        {0x1112070, "\x48\x89\x5c\x24\x08\x48\x89\x74\x24\x10", 10, on_finish_looting, (void **)&finish_looting}
    };
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i)
        if (memcmp(game + sites[i].rva, sites[i].bytes, sites[i].length)) return FALSE;
    if (memcmp(game + 0x106d2e0, "\x48\x8b\x86\xa8\x03\x00\x00", 7) ||
        memcmp(game + 0x106d2f0, "\x48\x8b\x48\x78", 4) ||
        memcmp(game + 0x106d309, "\x48\x8b\x41\x18\x48\x0b\x41\x10", 8) ||
        memcmp(game + 0x106e22e, "\xe8\x8d\x4f\x00\x00", 5) ||
        memcmp(game + 0x106e26c, "\x80\x78\x58\x00\x0f\x95\xc0", 7) ||
        memcmp(game + 0x1094190, "\xe9\xbb\x17\xff\xff", 5) ||
        memcmp(game + 0x10942e0, "\xe9\x9b\x09\xff\xff", 5)) return FALSE;
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return FALSE;
    image = game;
    component = (void *)(game + 0x8fa230);
    valid_selection = (void *)(game + 0x10731c0);
    query_loot = (void *)(game + 0x1116170);
    set_tag = (void *)(game + 0x10775a0);
    allocate = (void *)(game + 0x1e6100);
    link_weak = (void *)(game + 0x11e4f0);
    init_settings = (void *)(game + 0xe68840);
    register_marker = (void *)(game + 0x1387120);
    unregister_marker = (void *)(game + 0xe6c090);
    drop_string = (void *)(game + 0x107850);
    release = (void *)(game + 0x2084c0);
    size_t count = 0;
    for (; count < ARRAYSIZE(sites); ++count) {
        const struct Site *s = &sites[count];
        if (MH_CreateHook(game + s->rva, s->hook, s->original) != MH_OK) break;
    }
    if (count == ARRAYSIZE(sites)) {
        size_t i = 0;
        for (; i < count; ++i)
            if (MH_QueueEnableHook(game + sites[i].rva) != MH_OK) break;
        if (i == count && MH_ApplyQueued() == MH_OK) return TRUE;
    }
    while (count) MH_RemoveHook(game + sites[--count].rva);
    image = NULL;
    return FALSE;
}
