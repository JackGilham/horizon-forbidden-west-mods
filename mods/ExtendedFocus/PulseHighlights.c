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
    Object focus, material, robot_catalog, robot_state;
    RegisterGraphs register_graphs;
    float seconds;
} game;

static const Id wildlife = {{0x4e,0x1b,0x95,0x47,0x4b,0xd2,0x44,0xa3,
                             0x92,0xbc,0xc5,0xe1,0xba,0xe5,0x38,0x1d}};
static const Id whole_body;
static Object ptr(Object object, size_t off) { return *(Object *)(object + off); }
static BOOL equal_id(const Id *a, const Id *b) { return !memcmp(a, b, sizeof *a); }
static Object component(Object entity, Object type) { return game.component(entity + 0xa0, type); }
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
static BOOL collect_parts(Object entity, Object focus, Selection **out)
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
                if (*(int *)(focus + 0x110)) {
                    PartTag get_tag = (*(PartTag **)part->part)[4];
                    Id tag;
                    manual = game.tagged(focus + 0x108, get_tag(part->part, &tag)) >= 0;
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

static Selection *select_target(Object entity, BOOL *pending)
{
    *pending = FALSE;
    if (!entity || game.dead(entity) || (*(DWORD *)(entity + 0x98) & 0xa0000000))
        return NULL;
    Object focus = component(entity, game.focus);
    if (!focus || ptr(focus, 0x48) != entity || focus[0x5f] || focus[0x60] || focus[0x61])
        return NULL;
    Selection *s = NULL;
    Object settings = ptr(focus, 0x30);
    if (settings && equal_id((const Id *)(settings + 8), &wildlife)) {
        if (!focus[0x5a] && !focus[0x5b] && ptr(entity, 0xc8))
            add_mesh(&s, (Mesh){*(Id *)(entity + 8), whole_body, -1, FALSE});
        return s;
    }
    if (!component(entity, game.robot_catalog) && !component(entity, game.robot_state))
        return NULL;
    /* A native update rebuilds the registry and also syncs attached Focus
       components. Let it finish both steps before starting our visual. */
    SRWLOCK *lock = (SRWLOCK *)(focus + 0x78);
    if (focus[0x58] || focus[0x59] || !TryAcquireSRWLockShared(lock)) {
        *pending = TRUE;
        return NULL;
    }
    BOOL complete = collect_parts(entity, focus, &s);
    ReleaseSRWLockShared(lock);
    if (!complete || !s) {
        release_selection(s);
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
        if (!m.manual)
            s->meshes[kept++] = m;
    }
    s->count = kept;
    if (!kept) {
        release_selection(s);
        return NULL;
    }
    return s;
}

/* This is called by the stock render scheduler. The render flag is a temporary
   view of the game's layer settings. All persistent whole/part overrides stay
   owned by the game, including changes made during a ping. */
static void render_highlight(Object rep, const char **name, int index, BYTE on)
{
    Object actor = ptr(rep, 0x28);
    if (!actor || *(int *)(actor + 0x1ac))
        return;
    /* The scheduler retains the string until execution. A concrete mesh may
       have changed underneath an index between the simulation and render jobs. */
    Object model = ptr(actor, 0x90);
    if (!name || !*name || !game.focus_layer)
        return;
    if (index >= 0) {
        if (!model || index >= *(int *)(model + 0x40) || !ptr(model, 0x48))
            return;
        Object source = ptr(ptr(model, 0x48) + (size_t)index * 0x1a0, 0);
        if (!source)
            return;
        const BYTE *id = source + 0xd0;
        static const char digits[] = "0123456789abcdef";
        for (int i = 0; i < 16; ++i)
            if ((*name)[2*i] != digits[id[i] >> 4] || (*name)[2*i+1] != digits[id[i] & 15])
                return;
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
    if (!stock || (index == -1 && !stock->whole))
        return;
    if (index == -1) {
        LayerState view = {.whole = on ? 1 : stock->whole};
        game.apply_layer(rep, &game.focus_layer, &view);
        /* The native layer applies whole first, then explicit mesh exceptions.
           Validate each index against the current rendered model after LOD changes. */
        if (model && ptr(model, 0x48) && stock->parts) {
            const int count = *(int *)(model + 0x40);
            for (int i = 0; i < stock->length; ++i) {
                LayerPart *part = &stock->parts[i];
                if (part->index >= 0 && part->index < count) {
                    LayerState exception = {.length = 1, .capacity = 1, .parts = part};
                    game.apply_layer(rep, &game.focus_layer, &exception);
                }
            }
        }
        return;
    }
    /* Some attached models have only a per-part override. If there is no
       override to restore, leave that mesh's authored layer mask to the game
       and let the shader scalar carry the pulse. */
    BOOL defined = stock->whole != 0;
    BYTE enabled = stock->whole == 1;
    for (int i = 0; i < stock->length; ++i)
        if (stock->parts[i].index == index) {
            defined = TRUE;
            enabled = stock->parts[i].enabled;
            break;
        }
    if (!defined)
        return;
    if (on)
        enabled = TRUE;
    LayerPart part = {index, enabled, {0}};
    LayerState view = {.length = 1, .capacity = 1, .parts = &part};
    game.apply_layer(rep, &game.focus_layer, &view);
}

enum DrawAction { HIDE, SHOW, REFRESH };
static void draw(Object root, Object graph, const Selection *s, enum DrawAction action, double seconds)
{
    BYTE on = action != HIDE;
    static const LayerCommand cmd = {render_highlight, 0};
    const char **name = (const char **)(graph + 0x58);
    if (!*name || strcmp(*name, "FocusHighlight"))
        return;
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
        if (!model || (action == REFRESH && entity == root))
            continue;
        const Mesh *mesh = &s->meshes[i];
        if (mesh->index >= 0 && (mesh->index >= count || !parts ||
            !equal_id((const Id *)(parts + (size_t)mesh->index * 0x140 + 0xd0), &mesh->id)))
            continue;
        if (action != REFRESH && layers && mesh->index == -1) {
            game.render_command(layers, &cmd, name, &mesh->index, &on);
        } else if (action != REFRESH && layers) {
            static const char digits[] = "0123456789abcdef";
            char text[33];
            for (int n = 0; n < 16; ++n) {
                text[2*n] = digits[mesh->id.bytes[n] >> 4];
                text[2*n+1] = digits[mesh->id.bytes[n] & 15];
            }
            text[32] = 0;
            const char *token;
            game.make_string(&token, text);
            game.render_command(layers, &cmd, &token, &mesh->index, &on);
            game.drop_string(&token);
        }
        game.shader(entity, "ComponentsHighlight", on ? 1.0f : 0.0f, 0, NULL, &mesh->id);
        if (on && entity != root) {
            /* A detachable child can leave the root's hierarchy while lit.
               Its own game-time shader transition follows it after separation. */
            float speed = (float)fmin(1.0 / seconds, (double)FLT_MAX);
            game.shader(entity, "ComponentsHighlight", 0.0f, speed, NULL, &mesh->id);
        }
    }
}

typedef struct { WeakEntity weak; Object frame, last_target; double left; Selection *selection; } ActivePulse;
typedef struct { SRWLOCK lock; ActivePulse slots[WAYS]; } Bucket;
static Bucket active[BUCKETS];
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

static BOOL advance_pulse(Object entity, Object graph, Object frame, float delta, BOOL cancel);

static BOOL begin_pulse(Object entity, Object graph, Object frame, BOOL new_ping)
{
    BOOL pending;
    double seconds = game.seconds;
    Selection *next = select_target(entity, &pending), *previous = NULL;
    if (!next && !pending)
        return advance_pulse(entity, graph, frame, 0, TRUE);
    Bucket *bucket = bucket_for(frame);
    AcquireSRWLockExclusive(&bucket->lock);
    ActivePulse *slot = find_slot(bucket, frame, entity, new_ping);
    if (slot) {
        if (slot->weak.target) {
            previous = slot->selection;
        } else {
            release_selection(slot->selection);
            if (slot->last_target)
                finish_invalidation(slot->last_target);
            __atomic_store_n(&slot->frame, frame, __ATOMIC_RELEASE);
            slot->last_target = entity + 0x20;
            slot->weak.next = slot->weak.previous = NULL;
            slot->weak.self = &slot->weak;
            __atomic_store_n(&slot->weak.target, entity + 0x20, __ATOMIC_RELEASE);
            game.link(&slot->weak);
        }
        if (next)
            InterlockedIncrement(&next->refs);
        slot->selection = next;
        if (new_ping)
            slot->left = game.seconds;
        seconds = slot->left;
    }
    ReleaseSRWLockExclusive(&bucket->lock);
    if (slot) {
        game.request_update(entity);
        BOOL same = previous && next && previous->count == next->count &&
                    !memcmp(previous->meshes, next->meshes, next->count * sizeof(Mesh));
        if (!same) {
            if (previous)
                draw(entity, graph, previous, HIDE, 0);
            if (next)
                draw(entity, graph, next, SHOW, seconds);
        } else if (new_ping) {
            draw(entity, graph, next, REFRESH, seconds);
        }
    }
    release_selection(previous);
    release_selection(next);
    return slot != NULL;
}

static BOOL advance_pulse(Object entity, Object graph, Object frame, float delta, BOOL cancel)
{
    if (!entity)
        return FALSE;
    Bucket *bucket = bucket_for(frame);
    if (!find_slot(bucket, frame, entity, FALSE))
        return FALSE;
    Selection *ended = NULL;
    BOOL finished = FALSE, retry = FALSE;
    AcquireSRWLockExclusive(&bucket->lock);
    ActivePulse *slot = find_slot(bucket, frame, entity, FALSE);
    if (slot && (cancel || (isfinite(delta) && delta > 0 && (slot->left -= delta) <= 0))) {
        finished = TRUE;
        ended = slot->selection;
        slot->selection = NULL;
        game.unlink(&slot->weak);
        __atomic_store_n(&slot->weak.target, NULL, __ATOMIC_RELEASE);
        slot->last_target = NULL;
    } else if (slot && !slot->selection && delta > 0) {
        retry = TRUE;
    }
    ReleaseSRWLockExclusive(&bucket->lock);
    if (ended) {
        draw(entity, graph, ended, HIDE, 0);
        release_selection(ended);
    }
    if (finished)
        return TRUE;
    if (retry) {
        begin_pulse(entity, graph, frame, FALSE);
        return !find_slot(bucket, frame, entity, FALSE);
    }
    if (slot && delta > 0)
        game.request_update(entity);
    return FALSE;
}

enum Event { PULSE, TICK, TAG, SCAN, PART_SCAN, PART_TAG, DEATH, EVENT_COUNT };
static GraphEvent originals[EVENT_COUNT];
typedef void (*EventQuery)(BYTE *, Object);
static EventQuery original_query;
static void on_query(BYTE *subscriptions, Object frame)
{
    original_query(subscriptions, frame);
    if (!subscriptions[4] && find_slot(bucket_for(frame), frame, NULL, FALSE))
        subscriptions[4] = 1;
}

static BYTE on_pulse(Object event, Object context, Object frame, Object graph)
{
    BYTE result = originals[PULSE](event, context, frame, graph);
    BOOL active_now = begin_pulse(ptr(event, 0), graph, frame, TRUE);
    return result || active_now;
}

static BYTE on_tick(Object event, Object context, Object frame, Object graph)
{
    BOOL expired = advance_pulse(ptr(event, 0), graph, frame, *(float *)(event + 8), FALSE);
    BYTE result = originals[TICK](event, context, frame, graph);
    return result || expired;
}

static BYTE relinquish(enum Event kind, Object event, Object context, Object frame, Object graph)
{
    BOOL ended = advance_pulse(ptr(event, kind == DEATH ? 8 : 0), graph, frame, 0, TRUE);
    BYTE result = originals[kind](event, context, frame, graph);
    return result || ended;
}

#define HANDOFF(name, kind) \
    static BYTE name(Object event, Object context, Object frame, Object graph) \
    { return relinquish(kind, event, context, frame, graph); }
HANDOFF(on_tag, TAG)
HANDOFF(on_scan, SCAN)
HANDOFF(on_part_scan, PART_SCAN)
HANDOFF(on_part_tag, PART_TAG)
HANDOFF(on_death, DEATH)

/* The registered table is a sorted set of identifier/function pairs. Wrap only
   the seven FocusCharacters events of the shipped script library. The library
   and all other subscribers retain their original registration and callbacks. */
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
        (Object)table[query_slot].call != base + 0x4eeff4a)
        return table;
    for (int i = 0; i < EVENT_COUNT; ++i) {
        const GraphEntry *e = &table[events[i].entry];
        if (memcmp(&e->key, events[i].key, sizeof e->key) ||
            (Object)e->call != base + events[i].rva)
            return table;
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
            game.make_string(&game.focus_layer, "FocusHighlight");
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

void enable_pulse_highlights(BYTE *image, float seconds)
{
    static const BYTE prologue[] = {0x48,0x83,0xec,0x18,0x41,0x0f,0xb6,0xc0,0x83,0xe0,0x01};
    Object registration = image + 0x6c72d0;
    if (game.register_graphs || memcmp(registration, prologue, sizeof prologue))
        return;
    game.seconds = seconds;
    game.focus = image + 0x21c0020;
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
    game.link = (void *)(image + 0x11e4f0);
    game.unlink = (void *)(image + 0x11e570);
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED)
        return;
    if (MH_CreateHook(registration, (LPVOID)register_graphs, (LPVOID *)&game.register_graphs) != MH_OK)
        return;
    if (MH_EnableHook(registration) != MH_OK) {
        MH_RemoveHook(registration);
        game.register_graphs = NULL;
    }
}
