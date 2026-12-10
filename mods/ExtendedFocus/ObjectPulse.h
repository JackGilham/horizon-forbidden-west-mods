#ifndef EXTENDED_FOCUS_OBJECT_PULSE_H
#define EXTENDED_FOCUS_OBJECT_PULSE_H
#include "FocusCache.h"
#include "GrappleDiamond.h"
static Object object_loot_type;
static void (*object_loot_query)(Object, Object);

static BOOL visible_object_cache(Object entity, Object focus)
{
    Object settings = ptr(focus, 0x30);
    if (!settings || memcmp(settings + 8, cache_id, sizeof cache_id)) return TRUE;
    Object loot = component(entity, object_loot_type);
    return loot && remaining_cache_loot(loot, object_loot_query);
}

/* FocusObjects initialises ComponentsHighlight on the whole model and supplies
   its own visible and occluded colours. Grapple points also use an authored
   floating diamond. Both visuals share the wave's gameplay timer. */
static Bucket object_pulses[BUCKETS];
static Bucket *object_bucket(Object frame)
{
    return &object_pulses[bucket_for(frame) - active];
}

enum ObjectEvent { ObjInit, ObjWave, ObjUpdate, ObjTag, ObjDeath, ObjState, ObjEventCount };
static GraphEvent object_original[ObjEventCount];
static EventQuery object_query_original;

static Object object_focus(Object entity)
{
    Object focus = entity ? component(entity, game.focus) : NULL;
    return focus && ptr(focus, 0x48) == entity ? focus : NULL;
}

static BYTE object_init(Object ev, Object ctx, Object frame, Object graph)
{
    BYTE result = object_original[ObjInit](ev, ctx, frame, graph);
    Object focus = object_focus(ptr(ev, 0));
    if (focus) remember_object_profile(ptr(focus, 0x30));
    return result;
}

static BOOL full_focus_owns_object(Object focus)
{
    Object player = game.player(0);
    Object actor = player ? ptr(player, 0x48) : NULL;
    Object scanner = actor ? component(actor, game.player_focus) : NULL;
    int mode = scanner && ptr(scanner, 0x48) == actor ? scanner[0x164] : -1;
    return mode >= 4 || (focus[0x5b] && (mode < 0 || mode > 1));
}

static void render_object_layer(Object rep, const char **name, int index, BYTE unused)
{
    (void)unused;
    render_highlight(rep, name, index, pulse_visual_owner(ptr(rep, 0x20), TRUE));
}

static void refresh_object_visual(Object entity, Object graph)
{
    /* An untagged static mesh can have neither scan parts nor a material
       layer override. Its whole-model shader binding still needs a refresh. */
    refresh_wildlife_replay(entity);
    const char *layer = (const char *)ptr(graph, 0x68);
    if (!layer || !game.focus_layer || strcmp(layer, game.focus_layer)) return;
    Object material = component(entity, game.material);
    if (material) {
        static const LayerCommand cmd = {render_object_layer, 0};
        int whole = -1;
        BYTE unused = 0;
        game.render_command(material, &cmd, &game.focus_layer, &whole, &unused);
    }
}

static BOOL update_object_pulse(Object entity, Object graph, Object frame, enum ObjectEvent event,
                                float delta, BOOL stock_layer_changed)
{
    if (!entity) return FALSE;
    Bucket *bucket = object_bucket(frame);
    BOOL wave = event == ObjWave;
    if (!wave && !find_slot(bucket, frame, entity, FALSE)) return FALSE;
    Object focus = object_focus(entity);
    BOOL valid = event != ObjDeath && focus && focus[0x5d] && focus[0x5e] &&
                 !(*(DWORD *)(entity + 0x98) & 0xa0000000) && !game.dead(entity) &&
                 visible_object_cache(entity, focus);
    BOOL pulse_owns = valid && !full_focus_owns_object(focus);
    BOOL drawable = pulse_owns && !focus[0x5a] && ptr(entity, 0xc8);
    BOOL grapple = pulse_owns && !(frame[4] && frame[0]) && grapple_graph(focus, graph);
    AcquireSRWLockExclusive(&bucket->lock);
    ActivePulse *slot = find_slot(bucket, frame, entity, wave && valid);
    if (!slot) {
        ReleaseSRWLockExclusive(&bucket->lock);
        return FALSE;
    }
    if (!slot->weak.target) start_slot(slot, entity, frame);
    if (wave) slot->left = game.seconds;
    else if (isfinite(delta) && delta > 0) slot->left -= delta;
    BOOL end = !valid || slot->left <= 0;
    unsigned before = slot->visuals;
    unsigned visuals = end ? 0 : (drawable ? ObjectTint : 0) | (grapple ? GrappleDiamond : 0);
    if (!set_pulse_visuals(slot, entity, visuals)) visuals = 0;
    if (end) {
        game.unlink(&slot->weak);
        __atomic_store_n(&slot->weak.target, NULL, __ATOMIC_RELEASE);
        slot->last_target = NULL;
    }
    ReleaseSRWLockExclusive(&bucket->lock);
    if (((before ^ visuals) & ObjectTint) || ((visuals & ObjectTint) && (wave || stock_layer_changed)))
        refresh_object_visual(entity, graph);
    if (((before ^ visuals) & GrappleDiamond) || ((visuals & GrappleDiamond) && (wave || event == ObjTag)))
        sync_diamond(entity, graph, event == ObjDeath || (valid && !pulse_owns));
    if (!end) game.request_update(entity);
    return wave || end;
}

static BYTE object_event(enum ObjectEvent kind, Object ev, Object ctx, Object frame, Object graph)
{
    Object entity = ptr(ev, kind == ObjDeath ? 8 : 0);
    if (kind == ObjDeath) {
        BOOL ended = update_object_pulse(entity, graph, frame, kind, 0, FALSE);
        BYTE result = object_original[kind](ev, ctx, frame, graph);
        return result || ended;
    }
    int before = *(int *)(frame + 0xc);
    /* Full Focus creates/removes the same resource by type. Yield our exact
       instance before stock takes ownership on an actual tag notification. */
    if (kind == ObjTag && entity && ev[9] && entity_has_visual(entity, GrappleDiamond)) {
        Object focus = object_focus(entity);
        if (focus && grapple_graph(focus, graph)) sync_diamond(entity, graph, TRUE);
    }
    BYTE result = object_original[kind](ev, ctx, frame, graph);
    float delta = kind == ObjUpdate ? *(float *)(ev + 8) : 0;
    BOOL changed = update_object_pulse(entity, graph, frame, kind, delta,
                                      before != *(int *)(frame + 0xc) || kind == ObjState);
    return result || changed;
}

#define OBJECT_EVENT(name, kind) \
    static BYTE name(Object ev, Object ctx, Object frame, Object graph) \
    { return object_event(kind, ev, ctx, frame, graph); }
OBJECT_EVENT(object_wave, ObjWave)
OBJECT_EVENT(object_update, ObjUpdate)
OBJECT_EVENT(object_tag, ObjTag)
OBJECT_EVENT(object_death, ObjDeath)
OBJECT_EVENT(object_state, ObjState)
#undef OBJECT_EVENT

static void object_query(BYTE *out, Object frame)
{
    object_query_original(out, frame);
    if (!out[4] && find_slot(object_bucket(frame), frame, NULL, FALSE)) out[4] = 1;
}

static void wrap_object_events(GraphEntry *table, Object base)
{
    static const struct { unsigned slot, rva; uint64_t key[2]; GraphEvent hook; } sites[] = {
        [ObjInit] = {80930,0xbf70935,{0x7593d7b84afe512aULL,0xb381f94974ec941cULL},object_init},
        [ObjWave] = {53133,0xbf7393c,{0x55083d079a31f48cULL,0xc181092d89cb4397ULL},object_wave},
        [ObjUpdate] = {74815,0xbf70fed,{0xa8679bb7aa31e3c9ULL,0xcbd59728b1d38422ULL},object_update},
        [ObjTag] = {90719,0xbf70c8a,{0x219da9e1761186fbULL,0x7fca30117807b51eULL},object_tag},
        [ObjDeath] = {40730,0xbf73503,{0xa2679ead8ebc76e9ULL,0x7e41074966259839ULL},object_death},
        [ObjState] = {4810,0xbf73c3f,{0x816cfbe554241f01ULL,0x5e2b0875e36f6e1cULL},object_state}
    };
    const uint64_t query_key[] = {0x14072121dc67747aULL,0xa17354af1c585701ULL};
    GraphEntry *query = &table[10483];
    if (!wildlife_replay_installed || memcmp(&query->key, query_key, sizeof query_key) ||
        (Object)query->call != base + 0xbf73c98) return;
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i) {
        GraphEntry *e = &table[sites[i].slot];
        if (memcmp(&e->key, sites[i].key, sizeof e->key) || (Object)e->call != base + sites[i].rva)
            return;
    }
    for (size_t i = 0; i < ARRAYSIZE(sites); ++i) {
        GraphEntry *e = &table[sites[i].slot];
        object_original[i] = e->call;
        e->call = sites[i].hook;
    }
    object_query_original = (EventQuery)query->call;
    query->call = (void *)object_query;
}
#endif
