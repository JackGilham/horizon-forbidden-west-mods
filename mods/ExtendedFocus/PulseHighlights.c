#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <MinHook.h>
#include <math.h>
#include <float.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef BYTE *Object;
typedef struct { BYTE bytes[16]; } Id;
static const Id wildlife __attribute__((used)) = {{0x4e,0x1b,0x95,0x47,0x4b,0xd2,0x44,0xa3,
                                                  0x92,0xbc,0xc5,0xe1,0xba,0xe5,0x38,0x1d}};
#include "PulseTrigger.h"
#include "PulseStockWrites.h"
typedef struct { int length, capacity; const int *values; } IndexArray;
typedef struct { const void *slots; int used, capacity; } ScanMap;
typedef struct { Object part; uintptr_t reserved; ScanMap models; DWORD occupied, padding; } ScanPart;
typedef struct { Id owner; IndexArray indices; DWORD occupied, padding; } ScanModel;
typedef Id *(*PartTag)(Object part, Id *out);
typedef struct { int index; BYTE enabled, pad[3]; } LayerPart;
typedef struct {
    BYTE whole, pad[7];
    int length, capacity;
    LayerPart *parts;
} LayerState;
typedef void (*RenderLayer)(Object rep, const char **name, int index, BYTE enabled);
typedef struct { RenderLayer call; intptr_t adjustment; } LayerCommand;
typedef struct { Object target, next, previous; void *self; } WeakEntity;
typedef BYTE (*GraphEvent)(Object event, Object context, Object frame, Object graph);
typedef struct { Id key; void *call; } GraphEntry;
typedef BYTE (*RegisterGraphs)(const GraphEntry *, int, uintptr_t);
_Static_assert(sizeof(LayerState) == 24 && sizeof(GraphEntry) == 24 && sizeof(ScanPart) == 40 && sizeof(ScanModel) == 40,
               "Steam Focus layout");

static struct {
    Object (*component)(Object components, Object type);
    Object (*player)(int index);
    int (*tagged)(Object tags, const Id *id);
    BYTE (*dead)(Object entity);
    void (*request_update)(Object entity);
    void (*shader)(Object entity, const char *parameter, float value, float speed,
                   Object mesh, const Id *model_part);
    void (*render_command)(Object component, const LayerCommand *cmd, const char **name,
                           const int *index, const BYTE *enabled);
    const char **(*make_string)(const char **name, const char *text);
    void (*drop_string)(const char **name);
    const char *focus_layer;
    SRWLOCK *weak_stripes;
    void (*apply_layer)(Object rep, const char **name, const LayerState *state);
    void (*link)(WeakEntity *);
    void (*unlink)(WeakEntity *);
    Object focus, player_focus, material, robot_catalog, robot_state;
    RegisterGraphs register_graphs;
    float seconds;
} game;

static const Id whole_body;
static Object ptr(Object object, size_t off) { return *(Object *)(object + off); }
static BOOL equal_id(const Id *a, const Id *b) { return !memcmp(a, b, sizeof *a); }
static Object component(Object entity, Object type) { return game.component(entity + 0xa0, type); }
#include "WildlifeOutline.h"
enum { BUCKETS = 256, WAYS = 8 };
typedef struct { Id owner, id; int index; BOOL manual; } Mesh;
typedef struct { LONG refs; size_t count, capacity; Mesh meshes[]; } Selection;

static void release_selection(Selection *s)
{
    if (s && !InterlockedDecrement(&s->refs))
        free(s);
}

/* Allocate only for physical meshes that this machine actually has. Once
   published in an active pulse a selection is immutable. */
static BOOL add_mesh(Selection **out, Mesh mesh)
{
    Selection *s = *out;
    if (!s || s->count == s->capacity) {
        size_t cap = s ? s->capacity * 2 : 8;
        if (cap > (SIZE_MAX - sizeof *s) / sizeof mesh)
            return FALSE;
        BOOL first = s == NULL;
        Selection *grown = realloc(s, sizeof *s + cap * sizeof mesh);
        if (!grown)
            return FALSE;
        if (first) {
            grown->refs = 1;
            grown->count = 0;
        }
        grown->capacity = cap;
        *out = s = grown;
    }
    s->meshes[s->count++] = mesh;
    return TRUE;
}

static int compare_mesh(const void *a, const void *b)
{
    const Mesh *x = a, *y = b;
    int order = memcmp(&x->owner, &y->owner, sizeof(Id));
    return order ? order : (x->index > y->index) - (x->index < y->index);
}

static Object mesh_owner(Object root, const Id *id)
{
    if (equal_id((const Id *)(root + 8), id))
        return root;
    for (Object child = ptr(root, 0x88); child; child = ptr(child, 0x90))
        if (equal_id((const Id *)(child + 8), id))
            return child;
    return NULL;
}

static BOOL valid_map(const ScanMap *map)
{
    return map->slots && map->used > 0 && map->used <= map->capacity;
}

/* Focus builds this registry from the current scan definition, part display
   conditions, destructibility state and the root and attached models. A body
   description can appear with an empty index array. It has no component mesh. */
static BOOL collect_parts(Object entity, Object focus, const Id *new_tag, Selection **out)
{
    const ScanMap *map = (const ScanMap *)(focus + 0x80);
    if (!valid_map(map))
        return TRUE;
    const ScanPart *parts = map->slots;
    for (int p = 0; p < map->capacity; ++p) {
        const ScanPart *part = &parts[p];
        if (!part->occupied || !part->part || !valid_map(&part->models))
            continue;
        const ScanModel *models = part->models.slots;
        int manual = -1;
        for (int j = 0; j < part->models.capacity; ++j) {
            const ScanModel *registered = &models[j];
            const IndexArray *indices = &registered->indices;
            if (!registered->occupied || !indices->values || indices->length <= 0 ||
                indices->length > indices->capacity)
                continue;
            Object owner = mesh_owner(entity, &registered->owner);
            Object model = owner ? ptr(owner, 0xc8) : NULL;
            Object meshes = model ? ptr(model, 0x60) : NULL;
            if (!meshes)
                continue;
            if (manual == -1) {
                manual = FALSE;
                if (new_tag || *(int *)(focus + 0x110)) {
                    PartTag get_tag = (*(PartTag **)part->part)[4];
                    Id tag;
                    const Id *id = get_tag(part->part, &tag);
                    manual = (new_tag && equal_id(id, new_tag)) ||
                             (*(int *)(focus + 0x110) && game.tagged(focus + 0x108, id) >= 0);
                }
            }
            int count = *(int *)(model + 0x58);
            for (int k = 0; k < indices->length; ++k) {
                int index = indices->values[k];
                if (index < 0 || index >= count)
                    continue;
                const Id *id = (const Id *)(meshes + (size_t)index * 0x140 + 0xd0);
                if (!equal_id(id, &whole_body) &&
                    !add_mesh(out, (Mesh){registered->owner, *id, index, manual}))
                    return FALSE;
            }
        }
    }
    return TRUE;
}

enum TargetState { NotTarget, NativeVisual, WaitingForModel, WaitingForParts, Drawable };
typedef struct {
    Object focus;
    BOOL animal;
    enum TargetState state;
    const Id *new_tag;
} PulseTarget;

static PulseTarget inspect_target(Object entity)
{
    PulseTarget t = {0};
    if (!entity || game.dead(entity) || (*(DWORD *)(entity + 0x98) & 0xa0000000))
        return t;
    t.focus = component(entity, game.focus);
    if (!t.focus || ptr(t.focus, 0x48) != entity)
        return t;
    Object settings = ptr(t.focus, 0x30);
    t.animal = settings && equal_id((const Id *)(settings + 8), &wildlife);
    if (!t.animal && !component(entity, game.robot_catalog) && !component(entity, game.robot_state))
        return t;
    /* The local FocusComponent distinguishes a live scan from target flags
       still being cleared after exit. Keep manual wildlife tags independent. */
    Object player = game.player ? game.player(0) : NULL;
    Object actor = player ? ptr(player, 0x48) : NULL;
    Object scanner = actor ? component(actor, game.player_focus) : NULL;
    int player_mode = scanner && ptr(scanner, 0x48) == actor ? scanner[0x164] : -1;
    BOOL scan_flags = t.focus[0x5f] || t.focus[0x60] || t.focus[0x61] ||
                      (t.animal && t.focus[0x5b]);
    if ((t.animal && t.focus[0x5a]) || player_mode >= 4 ||
        (scan_flags && (player_mode < 0 || player_mode > 1)))
        t.state = NativeVisual;
    else if (!ptr(entity, 0xc8))
        t.state = WaitingForModel;
    else if (!t.animal && (t.focus[0x58] || t.focus[0x59]))
        t.state = WaitingForParts;
    else
        t.state = Drawable;
    return t;
}

static Selection *select_target(Object entity, PulseTarget *target)
{
    Selection *s = NULL;
    if (target->state != Drawable)
        return NULL;
    if (target->animal) {
        if (!add_mesh(&s, (Mesh){*(Id *)(entity + 8), whole_body, -1, FALSE}))
            target->state = WaitingForModel;
        return s;
    }
    /* A native update rebuilds the registry and also syncs attached Focus
       components. Let it finish both steps before starting our visual. */
    Object focus = target->focus;
    SRWLOCK *lock = (SRWLOCK *)(focus + 0x78);
    if (!TryAcquireSRWLockShared(lock)) {
        target->state = WaitingForParts;
        return NULL;
    }
    BOOL complete = collect_parts(entity, focus, target->new_tag, &s);
    ReleaseSRWLockShared(lock);
    if (!complete || !s) {
        release_selection(s);
        target->state = WaitingForParts;
        return NULL;
    }

    /* One mesh can appear under several scan labels. A manual tag on any
       of them owns that mesh. Stable order also makes re-pings inexpensive. */
    qsort(s->meshes, s->count, sizeof(Mesh), compare_mesh);
    size_t kept = 0;
    for (size_t i = 0; i < s->count; ) {
        Mesh m = s->meshes[i++];
        while (i < s->count && !compare_mesh(&m, &s->meshes[i]))
            m.manual |= s->meshes[i++].manual;
        s->meshes[kept++] = m;
    }
    s->count = kept;
    return s;
}

/* The render queue retains game strings. Carry the physical mesh ID through
   the queue so a replacement at the same index cannot receive an old pulse. */
static void mesh_id_text(char text[33], const Id *id)
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < sizeof id->bytes; ++i) {
        text[2*i] = digits[id->bytes[i] >> 4];
        text[2*i+1] = digits[id->bytes[i] & 15];
    }
    text[32] = 0;
}

static void apply_mesh_layer(Object rep, int index, BYTE enabled)
{
    LayerPart part = {index, enabled, {0}};
    LayerState view = {.length = 1, .capacity = 1, .parts = &part};
    game.apply_layer(rep, &game.focus_layer, &view);
}

/* The render scheduler applies a temporary view of the live stock layer. */
static void render_highlight(Object rep, const char **name, int index, BYTE on)
{
    Object actor = ptr(rep, 0x28);
    if (!actor || *(int *)(actor + 0x1ac) || !name || !*name || !game.focus_layer)
        return;
    Object model = ptr(actor, 0x90);
    Object slots = model ? ptr(model, 0x48) : NULL;
    int count = slots ? *(int *)(model + 0x40) : 0;
    if (index >= 0) {
        if (index >= count) return;
        Object source = ptr(slots + (size_t)index * 0x1a0, 0);
        if (!source) return;
        char expected[33];
        mesh_id_text(expected, (const Id *)(source + 0xd0));
        if (strcmp(*name, expected)) return;
    }
    const LayerState *stock = NULL;
    Object entries = ptr(rep, 0x38);
    for (int i = 0; entries && i < *(int *)(rep + 0x30); ++i) {
        Object entry = entries + (size_t)i * 0x20;
        const char *key = *(const char **)entry;
        if (key && !strcmp(key, game.focus_layer)) {
            stock = (const LayerState *)(entry + 8);
            break;
        }
    }
    if (!stock) return;
    if (index == -1) {
        if (stock->whole) {
            LayerState view = {.whole = (on || stock->whole == 1) ? 1 : 2};
            game.apply_layer(rep, &game.focus_layer, &view);
        }
        /* Full Focus can leave individual meshes disabled. Restore each
           authored override from the current stock table when the pulse ends. */
        for (int i = 0; stock->parts && i < stock->length; ++i) {
            const LayerPart *part = &stock->parts[i];
            if (part->index >= 0 && part->index < count)
                apply_mesh_layer(rep, part->index, on || part->enabled);
        }
        return;
    }
    /* Some attached models have only a per-part override. If there is no
       override to restore, leave that mesh's authored layer mask to the game
       and let the shader scalar carry the pulse. */
    BOOL defined = stock->whole != 0;
    BYTE enabled = stock->whole == 1;
    for (int i = 0; stock->parts && i < stock->length; ++i)
        if (stock->parts[i].index == index) {
            defined = TRUE;
            enabled = stock->parts[i].enabled;
            break;
        }
    if (defined) apply_mesh_layer(rep, index, on || enabled);
}

static void queue_layer(Object layers, const LayerCommand *cmd, const Mesh *mesh, BYTE on)
{
    if (mesh->index < 0) {
        game.render_command(layers, cmd, &game.focus_layer, &mesh->index, &on);
        return;
    }
    char text[33];
    mesh_id_text(text, &mesh->id);
    const char *token;
    game.make_string(&token, text);
    game.render_command(layers, cmd, &token, &mesh->index, &on);
    game.drop_string(&token);
}

enum DrawAction { ShowPulse, RemoveMissing, EndPulse, YieldToNative };
static void draw(Object root, Object graph, const Selection *s, enum DrawAction action,
                 const Selection *current, double seconds)
{
    BYTE on = action == ShowPulse;
    static const LayerCommand cmd = {render_highlight, 0};
    const char **name = (const char **)(graph + 0x58);
    if (!s || !*name || strcmp(*name, "FocusHighlight")) return;
    Object entity = NULL, layers = NULL, model = NULL, parts = NULL;
    int count = 0;
    for (size_t i = 0; i < s->count; ++i) {
        if (!i || !equal_id(&s->meshes[i-1].owner, &s->meshes[i].owner)) {
            entity = mesh_owner(root, &s->meshes[i].owner);
            layers = entity ? component(entity, game.material) : NULL;
            model = entity ? ptr(entity, 0xc8) : NULL;
            parts = model ? ptr(model, 0x60) : NULL;
            count = model ? *(int *)(model + 0x58) : 0;
        }
        const Mesh *mesh = &s->meshes[i];
        if (mesh->manual)
            continue;
        if (!model || (mesh->index >= 0 && (mesh->index >= count || !parts ||
            !equal_id((const Id *)(parts + (size_t)mesh->index * 0x140 + 0xd0), &mesh->id)))) {
            continue;
        }
        const Mesh *now = current ? bsearch(mesh, current->meshes, current->count, sizeof *mesh, compare_mesh) : NULL;
        if (now && !equal_id(&mesh->id, &now->id)) now = NULL;
        if (action == RemoveMissing && now && !now->manual) continue;
        if (layers) queue_layer(layers, &cmd, mesh, on);
        if (action == YieldToNative || (now && now->manual)) continue;
        game.shader(entity, "ComponentsHighlight", on ? 1.0f : 0.0f, 0, NULL, &mesh->id);
        if (on && entity != root) {
            /* A detachable child can leave the root's hierarchy while lit.
               Its own game-time shader transition follows it after separation. */
            float speed = (float)fmin(1.0 / seconds, (double)FLT_MAX);
            game.shader(entity, "ComponentsHighlight", 0.0f, speed, NULL, &mesh->id);
        }
    }
}

typedef struct ActivePulse {
    WeakEntity weak;
    Object frame, last_target, replay_entity;
    struct ActivePulse *replay_next;
    double left;
    enum TargetState state;
    BOOL waiting_for_untag;
    BOOL recheck_parts;
    unsigned visuals;
    Selection *selection;
} ActivePulse;
typedef struct { SRWLOCK lock; ActivePulse slots[WAYS]; } Bucket;
static Bucket active[BUCKETS];
#include "WildlifeReplayOwners.h"
#include "WildlifeShaderReplay.h"
static BOOL wildlife_replay_installed;

static Bucket *bucket_for(Object frame)
{
    uintptr_t bits = (uintptr_t)frame >> 4;
    return &active[(bits ^ (bits >> 8) ^ (bits >> 16)) & (BUCKETS - 1)];
}

/* Addresses are compared only inside live entity callbacks. Decima invalidates
   the weak key as an entity streams out, even if it never ticks again. */
static ActivePulse *find_slot(Bucket *b, Object frame, Object entity, BOOL allow_empty)
{
    ActivePulse *empty = NULL;
    for (int i = 0; i < WAYS; ++i) {
        ActivePulse *s = &b->slots[i];
        Object key = __atomic_load_n(&s->weak.target, __ATOMIC_ACQUIRE);
        if (key && __atomic_load_n(&s->frame, __ATOMIC_ACQUIRE) == frame &&
            (!entity || key == entity + 0x20))
            return s;
        if (!key && !empty)
            empty = s;
    }
    return allow_empty ? empty : NULL;
}

/* Destruction clears target before it finishes unlinking the native list.
   Join the old target's native lock before reusing storage, even if target is null. */
__attribute__((target("crc32")))
static void finish_invalidation(Object old_target)
{
    unsigned stripe = (unsigned)__builtin_ia32_crc32di(0, (uintptr_t)old_target) & 63;
    SRWLOCK *lock = (SRWLOCK *)((BYTE *)game.weak_stripes + stripe * 64);
    AcquireSRWLockShared(lock);
    ReleaseSRWLockShared(lock);
}

enum PulseChange { WaveArrival, TimerTick, NativeWrite, OwnershipChange, PartTagChange, EntityDeath };

static void start_slot(ActivePulse *slot, Object entity, Object frame)
{
    /* A streamed-out graph can leave its former owner entry behind. Remove
       it before publishing a weak target, even if the address was reused. */
    wildlife_replay_end(slot);
    release_selection(slot->selection);
    slot->selection = NULL;
    if (slot->last_target)
        finish_invalidation(slot->last_target);
    __atomic_store_n(&slot->frame, frame, __ATOMIC_RELEASE);
    slot->last_target = entity + 0x20;
    slot->weak.next = slot->weak.previous = NULL;
    slot->weak.self = &slot->weak;
    slot->state = NotTarget;
    slot->recheck_parts = FALSE;
    __atomic_store_n(&slot->waiting_for_untag, FALSE, __ATOMIC_RELEASE);
    __atomic_store_n(&slot->weak.target, entity + 0x20, __ATOMIC_RELEASE);
    game.link(&slot->weak);
}

/* A slot owns the remaining gameplay time even while the native scan owns
   every visual. An ownership change never extends a slot or creates a new one. */
static BOOL update_pulse(Object entity, Object graph, Object frame, enum PulseChange why, float delta, const Id *new_tag)
{
    if (!entity) return FALSE;
    Bucket *bucket = bucket_for(frame);
    BOOL arrival = why == WaveArrival;
    if (!arrival && !find_slot(bucket, frame, entity, FALSE)) return FALSE;
    PulseTarget t = inspect_target(entity);
    t.new_tag = new_tag;
    AcquireSRWLockExclusive(&bucket->lock);
    ActivePulse *slot = find_slot(bucket, frame, entity, arrival && t.state != NotTarget);
    if (!slot) {
        ReleaseSRWLockExclusive(&bucket->lock);
        return FALSE;
    }
    if (!slot->weak.target) start_slot(slot, entity, frame);
    BOOL already_expired = slot->left <= 0;
    if (arrival) {
        slot->left = game.seconds;
        __atomic_store_n(&slot->waiting_for_untag, FALSE, __ATOMIC_RELEASE);
    }
    else if (delta > 0 && isfinite(delta)) slot->left -= delta;
    slot->left = fmax(0.0, slot->left);
    double left = slot->left;
    BOOL expired = left == 0, invalid = why == EntityDeath || t.state == NotTarget;
    enum TargetState before = slot->state;
    BOOL waiting_for_tag = expired && t.animal && t.focus[0x5a];
    if (!invalid && !slot->recheck_parts && why == TimerTick && before == t.state &&
        (!expired || (already_expired && slot->selection && t.state != Drawable &&
                      waiting_for_tag == slot->waiting_for_untag)) &&
        (t.state != Drawable || slot->selection)) {
        BOOL wake = !slot->waiting_for_untag;
        ReleaseSRWLockExclusive(&bucket->lock);
        if (wake) game.request_update(entity);
        return FALSE;
    }
    Selection *old = slot->selection, *next = NULL;
    BOOL resample = t.state == Drawable && (before != Drawable || arrival || why == OwnershipChange ||
                                            why == PartTagChange || slot->recheck_parts ||
                                            (expired && *(int *)(t.focus + 0x110)));
    if (resample) next = select_target(entity, &t);
    BOOL wait = t.state == WaitingForModel || t.state == WaitingForParts;
    if ((wait || t.state == NativeVisual || (!resample && t.state == Drawable)) && old) {
        /* Retain previously lit meshes while the game owns their appearance
           or is rebuilding its registry. After expiry they are cleanup only. */
        next = old;
        InterlockedIncrement(&next->refs);
    }
    BOOL end = invalid || (expired && (!old || t.state == Drawable));
    BOOL redraw = !end && !expired && t.state == Drawable &&
                  (arrival || resample || why == NativeWrite);
    BOOL show_outline = redraw && t.animal && (arrival || resample);
    BOOL yield_visual = t.state == NativeVisual && before != NativeVisual && old;
    BOOL dormant = !end && waiting_for_tag;
    BOOL refresh_replay = FALSE;
    if (end || expired || t.state != Drawable || !t.animal || !next) {
        /* Normal expiry writes the whole scalar and queues a shader replay.
           A handoff to native visuals deliberately skips that write. */
        refresh_replay = slot->replay_entity && (invalid || t.state != Drawable || !t.animal || !next);
        wildlife_replay_end(slot);
    } else if (wildlife_replay_installed && !slot->replay_entity) {
        wildlife_replay_begin(slot, entity);
    }
    __atomic_store_n(&slot->waiting_for_untag, dormant, __ATOMIC_RELEASE);
    if (end) {
        slot->selection = NULL;
        game.unlink(&slot->weak);
        __atomic_store_n(&slot->weak.target, NULL, __ATOMIC_RELEASE);
        slot->last_target = NULL;
    } else {
        slot->selection = next;
        if (next) InterlockedIncrement(&next->refs);
    }
    slot->state = t.state;
    slot->recheck_parts = why == PartTagChange;
    ReleaseSRWLockExclusive(&bucket->lock);
    if (refresh_replay) refresh_wildlife_replay(entity);
    if (end || yield_visual) {
        draw(entity, graph, old, t.state == NativeVisual ? YieldToNative : EndPulse, next, 0);
    } else if (redraw) {
        if (show_outline)
            show_wildlife_outline(entity, t.focus, (float)left);
        if (old && old != next) draw(entity, graph, old, RemoveMissing, next, 0);
        draw(entity, graph, next, ShowPulse, NULL, left);
    }
    release_selection(old); /* transferred from the slot */
    release_selection(next);
    if (!end && !dormant) game.request_update(entity);
    return arrival || end;
}

enum Event { PULSE, TICK, TAG, SCAN, PART_SCAN, PART_TAG, DEATH, EVENT_COUNT };
static GraphEvent originals[EVENT_COUNT];
typedef void (*EventQuery)(BYTE *, Object);
#include "ObjectPulse.h"
static EventQuery original_query;
static void on_query(BYTE *subscriptions, Object frame)
{
    original_query(subscriptions, frame);
    if (!subscriptions[4]) {
        ActivePulse *slot = find_slot(bucket_for(frame), frame, NULL, FALSE);
        if (slot && !__atomic_load_n(&slot->waiting_for_untag, __ATOMIC_ACQUIRE)) subscriptions[4] = 1;
    }
}

static BYTE on_pulse(Object event, Object context, Object frame, Object graph)
{
    BYTE result = originals[PULSE](event, context, frame, graph);
    BOOL active_now = update_pulse(ptr(event, 0), graph, frame, WaveArrival, 0, NULL);
    return result || active_now;
}

static BOOL matches_pulse_mesh(void *context, const BYTE *id)
{
    const Selection *s = context;
    if (!s) return FALSE;
    BOOL whole = !id || equal_id((const Id *)id, &whole_body);
    for (size_t i = 0; i < s->count; ++i)
        if (!s->meshes[i].manual && (whole || equal_id((const Id *)id, &s->meshes[i].id)))
            return TRUE;
    return FALSE;
}

static BYTE on_tick(Object event, Object context, Object frame, Object graph)
{
    Object entity = ptr(event, 0);
    Bucket *bucket = bucket_for(frame);
    if (!entity || !find_slot(bucket, frame, entity, FALSE))
        return originals[TICK](event, context, frame, graph);
    AcquireSRWLockShared(&bucket->lock);
    ActivePulse *slot = find_slot(bucket, frame, entity, FALSE);
    float delta = *(float *)(event + 8);
    BOOL last_tick = slot && isfinite(delta) && delta > 0 && delta >= slot->left;
    Selection *shown = !last_tick && slot && slot->state == Drawable && slot->left > 0 ? slot->selection : NULL;
    if (shown) InterlockedIncrement(&shown->refs);
    ReleaseSRWLockShared(&bucket->lock);
    if (last_tick) {
        /* Let a native fade installed on the expiry tick have the final write. */
        BOOL expired = update_pulse(entity, graph, frame, TimerTick, delta, NULL);
        BYTE result = originals[TICK](event, context, frame, graph);
        return result || expired;
    }
    PulseStockWriteScope scope;
    begin_pulse_stock_writes(&scope, entity);
    scope.matches = matches_pulse_mesh;
    scope.context = shown;
    BYTE result = originals[TICK](event, context, frame, graph);
    BOOL wrote = end_pulse_stock_writes(&scope);
    release_selection(shown);
    BOOL expired = update_pulse(entity, graph, frame, wrote ? NativeWrite : TimerTick, delta, NULL);
    return result || expired;
}

static BYTE on_ownership(enum Event kind, Object event, Object context, Object frame, Object graph)
{
    Object entity = ptr(event, 0);
    BYTE result = originals[kind](event, context, frame, graph);
    if (entity && find_slot(bucket_for(frame), frame, entity, FALSE)) {
        const Id *new_tag = kind == PART_TAG && event[24] ? (const Id *)(event + 8) : NULL;
        update_pulse(entity, graph, frame, kind == PART_TAG ? PartTagChange : OwnershipChange, 0, new_tag);
    }
    return result;
}

#define HANDOFF(name, kind) \
    static BYTE name(Object event, Object context, Object frame, Object graph) \
    { return on_ownership(kind, event, context, frame, graph); }
HANDOFF(on_tag, TAG)
HANDOFF(on_scan, SCAN)
HANDOFF(on_part_scan, PART_SCAN)
HANDOFF(on_part_tag, PART_TAG)

static BYTE on_death(Object event, Object context, Object frame, Object graph)
{
    BOOL ended = update_pulse(ptr(event, 8), graph, frame, EntityDeath, 0, NULL);
    BYTE result = originals[DEATH](event, context, frame, graph);
    return result || ended;
}

/* FocusCharacters and FocusObjects each have their own event and subscription
   entries in the shipped library. Other subscribers receive the stock table entries. */
static const struct {
    unsigned entry, rva;
    uint64_t key[2];
    GraphEvent handler;
} events[EVENT_COUNT] = {
    [PULSE] = {53221,0x4eefc61,{0xcecb6426db643facULL,0xb686377837885840ULL},on_pulse},
    [TICK] = {7619,0x4eed4d2,{0x8e167c565b698b60ULL,0x7bd2aca7fe4a7030ULL},on_tick},
    [TAG] = {38333,0x4eed34d,{0xfa20cfcd2537cd39ULL,0x41b65b64decadd60ULL},on_tag},
    [SCAN] = {14297,0x4eeda47,{0x8207a271ef19b8c0ULL,0xea1dc7a3d9e11508ULL},on_scan},
    [PART_SCAN] = {51735,0x4eee019,{0x4fe9589f2e63361eULL,0xa4f94f4c9ae67f57ULL},on_part_scan},
    [PART_TAG] = {72161,0x4eef564,{0x462da53fcd2d1950ULL,0x24b19ee17516e98aULL},on_part_tag},
    [DEATH] = {81535,0x4eed124,{0x78cae3bfab9a2017ULL,0x2215039791828ce5ULL},on_death},
};

enum { EXPORT_COUNT = 0x1698b, TABLE_RVA = 0xf925000 };
static GraphEntry *wrapped;
static Object script_base;
static SRWLOCK registration_lock = SRWLOCK_INIT;

static const GraphEntry *wrap_focus_table(const GraphEntry *table, int count, Object base)
{
    if (!base || count != EXPORT_COUNT || (const BYTE *)table != base + TABLE_RVA)
        return table;
    const uint64_t query_key[] = {0xdf6782625f29126bULL, 0x47afbeb2de9e9074ULL};
    const unsigned query_slot = 46337;
    if (memcmp(&table[query_slot].key, query_key, sizeof query_key) ||
        (Object)table[query_slot].call != base + 0x4eeff4a) {
        return table;
    }
    for (int i = 0; i < EVENT_COUNT; ++i) {
        const GraphEntry *e = &table[events[i].entry];
        if (memcmp(&e->key, events[i].key, sizeof e->key) ||
            (Object)e->call != base + events[i].rva) {
            return table;
        }
    }
    AcquireSRWLockExclusive(&registration_lock);
    if (!wrapped) {
        size_t bytes = sizeof(*table) * (size_t)count;
        GraphEntry *copy = HeapAlloc(GetProcessHeap(), 0, bytes);
        if (copy) {
            memcpy(copy, table, bytes);
            for (int i = 0; i < EVENT_COUNT; ++i) {
                GraphEntry *e = &copy[events[i].entry];
                originals[i] = e->call;
                e->call = events[i].handler;
            }
            original_query = (EventQuery)copy[query_slot].call;
            copy[query_slot].call = (void *)on_query;
            init_diamond_script_api(base);
            wrap_object_events(copy, base);
            game.make_string(&game.focus_layer, "FocusHighlight");
            install_pulse_stock_writes(base);
            script_base = base;
            wrapped = copy;
        }
    }
    const GraphEntry *selected = wrapped && base == script_base ? wrapped : table;
    ReleaseSRWLockExclusive(&registration_lock);
    return selected;
}

static BYTE register_graphs(const GraphEntry *entries, int count, uintptr_t context)
{
    MEMORY_BASIC_INFORMATION memory;
    if (count == EXPORT_COUNT && VirtualQuery(entries, &memory, sizeof memory) == sizeof memory)
        entries = wrap_focus_table(entries, count, memory.AllocationBase);
    return game.register_graphs(entries, count, context);
}

void enable_pulse_highlights(BYTE *image, float seconds, float land_range, float water_range)
{
    static const BYTE prologue[] = {0x48,0x83,0xec,0x18,0x41,0x0f,0xb6,0xc0,0x83,0xe0,0x01};
    Object registration = image + 0x6c72d0;
    if (game.register_graphs) return;
    if (memcmp(registration, prologue, sizeof prologue)) {
        return;
    }
    game.seconds = seconds;
    init_diamond_entity_api(image);
    object_loot_type = image + 0x21cdc00;
    object_loot_query = (void *)(image + 0x1116170);
    game.focus = image + 0x21c0020;
    game.player = (void *)(image + 0x9164b0);
    game.player_focus = image + 0x21bc370;
    game.material = image + 0x2112aa0;
    game.robot_catalog = image + 0x21b3e40;
    game.robot_state = image + 0x21d2d10;
    game.component = (void *)(image + 0x8fa230);
    game.tagged = (void *)(image + 0x1f0450);
    game.dead = (void *)(image + 0x962220);
    game.request_update = (void *)(image + 0x94be70);
    game.shader = (void *)(image + 0x9b76f0);
    game.render_command = (void *)(image + 0x9f60d0);
    game.make_string = (void *)(image + 0x107750);
    game.drop_string = (void *)(image + 0x107850);
    game.weak_stripes = (void *)(((uintptr_t)(image + 0x234e9ff)) & ~(uintptr_t)63);
    game.apply_layer = (void *)(image + 0x9f00f0);
    init_wildlife_outline(image);
    game.link = (void *)(image + 0x11e4f0);
    game.unlink = (void *)(image + 0x11e570);
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
        return;
    }
    install_pulse_trigger(image, land_range, water_range);
    wildlife_replay_installed = install_wildlife_replay(image);
    if (MH_CreateHook(registration, (LPVOID)register_graphs, (LPVOID *)&game.register_graphs) != MH_OK) {
        return;
    }
    if (MH_EnableHook(registration) != MH_OK) {
        MH_RemoveHook(registration);
        game.register_graphs = NULL;
    }
}
