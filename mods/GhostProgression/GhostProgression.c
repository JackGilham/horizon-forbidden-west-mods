#define MOD_LOG_NAME L"GhostProgression.log"
#include "../GameBuild.h"
#include "Runtime.h"
#include "Dialog.h"
#include <MinHook.h>
#include <stdatomic.h>
#include <stdlib.h>

GhostObject ghost_image;
static atomic_bool armed;
static atomic_int restoring;
static atomic_uint generation;
static INIT_ONCE facts_once = INIT_ONCE_STATIC_INIT;
static GhostObject facts[GHOST_STAT_COUNT];
static const BYTE context[16] = {0x18,0x72,0x78,0xf2,0xd2,0x81,0x49,0xe7,0xab,0xb3,0x16,0x71,0xff,0x50,0x11,0x10};
static SRWLOCK cache_lock = SRWLOCK_INIT;
static SRWLOCK allocation_lock = SRWLOCK_INIT;
static GhostObject (*get_player)(int);
static GhostObject (*find_component)(GhostObject, GhostObject);
static int (*get_level)(GhostObject);
static int (*read_fact)(const BYTE *, GhostObject);
static void (*write_fact)(const BYTE *, GhostObject, int);
static void (*persist_context)(const BYTE *);
static struct {
    GhostObject actor;
    unsigned generation;
    bool valid;
    int earned, available;
    int ranks[GHOST_STAT_COUNT];
    bool pending[GHOST_STAT_COUNT];
    ULONGLONG next_check;
} cache;

static bool (*stock_load)(GhostObject, GhostObject);
static void (*stock_update)(GhostObject, GhostObject);
static void (*stock_menu_action)(GhostObject, GhostObject, GhostObject, GhostObject);
typedef struct { int count, capacity; GhostObject *items; } RefArray;
static uintptr_t (*stock_transfer)(GhostObject, GhostObject, const RefArray *);

bool ghost_active(void) { return atomic_load_explicit(&armed, memory_order_acquire); }
void ghost_menu_log(const char *line) { write_mod_status(line, TRUE); }
unsigned ghost_generation(void) { return atomic_load(&generation); }

GhostObject ghost_actor(void)
{
    GhostObject player = get_player(0);
    return player ? ghost_ref(player, 0x48) : NULL;
}

GhostObject ghost_component(GhostObject actor, unsigned type)
{
    return actor ? find_component(actor + 0xa0, ghost_image + type) : NULL;
}

static BOOL CALLBACK make_facts(PINIT_ONCE once, PVOID parameter, PVOID *result)
{
    (void)once; (void)parameter; (void)result;
    GhostObject (*make)(GhostObject) = (void *)(ghost_image + 0x2034a0);
    void (*release)(GhostObject) = (void *)(ghost_image + 0x2084c0);
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) {
        GhostObject fact = make(ghost_image + 0x1ffdd10);
        if (fact) InterlockedIncrement((volatile LONG *)(fact + 0x18));
        if (!fact || ghost_ref(fact, 0) != ghost_image + 0x18312e8) {
            if (fact) release(fact);
            for (int j = 0; j < i; ++j) { release(facts[j]); facts[j] = NULL; }
            return FALSE;
        }
        memcpy(fact + 8, context, 16);
        fact[23] = (BYTE)(0x40 + i);
        fact[0x20] = 1; /* Persistent */
        fact[0x21] = 0; /* Replicated */
        fact[0x22] = 1; /* CanSetByScript */
        *(int *)(fact + 0x28) = 0;
        facts[i] = fact;
    }
    return TRUE;
}

static bool ready_facts(void)
{
    return ghost_ref(ghost_image, 0x897a600) && !atomic_load(&restoring) &&
           InitOnceExecuteOnce(&facts_once, make_facts, NULL, NULL);
}

static int earned_points(GhostObject actor)
{
    GhostObject progression = ghost_component(actor, 0x21ea6d0);
    if (!progression || !progression[0x38]) return -1;
    int level = get_level(progression);
    return level >= 1 ? (level > 60 ? level - 60 : 0) : -1;
}

bool ghost_account(GhostObject actor, int *earned, int ranks[GHOST_STAT_COUNT], int *available)
{
    if (!ghost_active() || !actor || actor != ghost_actor() || atomic_load(&restoring)) return false;
    *earned = earned_points(actor);
    if (*earned < 0) return false;
    if (*earned == 0) {
        memset(ranks, 0, GHOST_STAT_COUNT * sizeof *ranks);
        *available = 0;
        return true;
    }
    if (!ready_facts()) return false;
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) ranks[i] = read_fact(context, facts[i]);
    return ghost_balance(*earned, ranks, available);
}

bool ghost_preview(GhostObject actor, int *earned, int ranks[GHOST_STAT_COUNT], int *available)
{
    if (!ghost_active() || !actor || atomic_load(&restoring)) return false;
    AcquireSRWLockShared(&cache_lock);
    bool valid = cache.valid && cache.actor == actor && cache.generation == atomic_load(&generation);
    if (valid) {
        *earned = cache.earned;
        *available = cache.available;
        memcpy(ranks, cache.ranks, sizeof cache.ranks);
    }
    ReleaseSRWLockShared(&cache_lock);
    return valid || ghost_account(actor, earned, ranks, available);
}

/* Only the player's gameplay update and deliberate menu edits publish ranks.
   Damage/stat queries read a small snapshot without touching the fact database. */
int ghost_player_rank(GhostObject actor, int stat)
{
    if (!ghost_active() || !actor || (unsigned)stat >= GHOST_STAT_COUNT) return 0;
    AcquireSRWLockShared(&cache_lock);
    int rank = cache.actor == actor && cache.generation == atomic_load(&generation) ?
               cache.ranks[stat] : 0;
    ReleaseSRWLockShared(&cache_lock);
    return rank;
}

static void sync_player(GhostObject actor, bool force)
{
    if (!actor || !ghost_active() || atomic_load(&restoring)) return;
    unsigned epoch = atomic_load(&generation);
    ULONGLONG now = GetTickCount64();
    AcquireSRWLockShared(&cache_lock);
    bool due = force || cache.actor != actor || cache.generation != epoch || now >= cache.next_check;
    ReleaseSRWLockShared(&cache_lock);
    if (!due) return;
    int ranks[GHOST_STAT_COUNT] = {0}, earned = 0, available = 0;
    bool valid = ghost_account(actor, &earned, ranks, &available);
    if (!valid) memset(ranks, 0, sizeof ranks);
    bool refresh[GHOST_STAT_COUNT];
    AcquireSRWLockExclusive(&cache_lock);
    if (epoch != atomic_load(&generation) || atomic_load(&restoring)) {
        ReleaseSRWLockExclusive(&cache_lock);
        return;
    }
    bool new_actor = cache.actor != actor;
    bool fresh = new_actor || cache.generation != epoch;
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) {
        if (new_actor) cache.pending[i] = false;
        cache.pending[i] |= (fresh && ranks[i] != 0) || (!new_actor && ranks[i] != cache.ranks[i]);
        refresh[i] = cache.pending[i];
    }
    memcpy(cache.ranks, ranks, sizeof ranks);
    cache.valid = valid;
    cache.earned = earned;
    cache.available = available;
    cache.actor = actor;
    cache.generation = epoch;
    cache.next_check = now + (valid ? 1000 : 100);
    ReleaseSRWLockExclusive(&cache_lock);
    if (valid) for (int i = 0; i < GHOST_STAT_COUNT; ++i) {
        if (!refresh[i] || !ghost_refresh_stat(actor, i)) continue;
        AcquireSRWLockExclusive(&cache_lock);
        if (cache.actor == actor && cache.generation == epoch && cache.ranks[i] == ranks[i])
            cache.pending[i] = false;
        ReleaseSRWLockExclusive(&cache_lock);
    }
}

bool ghost_change(GhostObject actor, int stat, int change, int expected_rank, int expected_earned, unsigned epoch)
{
    int earned, ranks[GHOST_STAT_COUNT], available;
    if ((unsigned)stat >= GHOST_STAT_COUNT || (change != 1 && change != -1)) return false;
    AcquireSRWLockExclusive(&allocation_lock);
    bool ok = epoch == ghost_generation() && ghost_account(actor, &earned, ranks, &available) &&
              earned > 0 && earned == expected_earned && ranks[stat] == expected_rank &&
              (change > 0 ? available > 0 : ranks[stat] > 0);
    if (ok) {
        persist_context(context);
        write_fact(context, facts[stat], expected_rank + change);
        ok = read_fact(context, facts[stat]) == expected_rank + change;
        if (ok) atomic_fetch_add(&generation, 1);
    }
    ReleaseSRWLockExclusive(&allocation_lock);
    if (ok) sync_player(actor, true);
    return ok;
}

/* Notebook 71865:8962 runs action 1902 / RespecSkills 16061 on Accept.
   The opener and Cancel have separate actions. One native confirmation
   refunds every tree, including ranks on nodes without an ordinary skill. */
static const BYTE accept_id[16] = {0xd4,0x1e,0x72,0xad,0x1d,0x38,0x41,0xc7,0xbb,0x50,0xfe,0xca,0x83,0x14,0x9e,0x80};
static const BYTE respec_id[16] = {0xbd,0xf7,0x9f,0x28,0xab,0x97,0x48,0x96,0xa1,0x77,0x60,0x0f,0x5d,0xf4,0x3c,0x59};

static void reset_allocations(GhostObject actor, unsigned epoch)
{
    int earned, available, ranks[GHOST_STAT_COUNT];
    bool changed = false, complete = true;
    AcquireSRWLockExclusive(&allocation_lock);
    if (epoch == ghost_generation() && ghost_account(actor, &earned, ranks, &available) && available < earned) {
        persist_context(context);
        for (int i = 0; i < GHOST_STAT_COUNT; ++i) {
            if (ranks[i] == 0) continue;
            write_fact(context, facts[i], 0);
            complete &= read_fact(context, facts[i]) == 0;
        }
        atomic_fetch_add(&generation, 1);
        changed = true;
    }
    ReleaseSRWLockExclusive(&allocation_lock);
    if (changed) sync_player(actor, true);
    if (!complete) write_mod_status("\r\nReset Skills could not clear every ghost rank. Reopen Skills and repeat the reset.", TRUE);
}

static void menu_action(GhostObject action, GhostObject menu, GhostObject tag, GhostObject input)
{
    bool confirmed = ghost_active() && action && !memcmp(action + 8, accept_id, sizeof accept_id);
    GhostObject program = confirmed ? ghost_ref(action, 0x28) : NULL;
    confirmed = program && !memcmp(program + 8, respec_id, sizeof respec_id);
    unsigned epoch = confirmed ? ghost_generation() : 0;
    GhostObject actor = confirmed ? ghost_actor() : NULL;
    stock_menu_action(action, menu, tag, input);
    if (actor) reset_allocations(actor, epoch);
}

static bool load_facts(GhostObject state, GhostObject reader)
{
    AcquireSRWLockExclusive(&allocation_lock);
    atomic_fetch_add(&restoring, 1);
    atomic_fetch_add(&generation, 1);
    ReleaseSRWLockExclusive(&allocation_lock);
    bool result = stock_load(state, reader);
    atomic_fetch_sub(&restoring, 1);
    return result;
}

static void player_update(GhostObject component, GhostObject message)
{
    if (ghost_active()) {
        GhostObject actor = ghost_ref(component, 0x48);
        if (actor && actor == ghost_actor()) sync_player(actor, false);
    }
    stock_update(component, message);
}

/* New Game+ has a separate transfer whitelist. Only extend the exact stock
   NG+ export call, using a temporary array while it serializes synchronously. */
static uintptr_t transfer_facts(GhostObject state, GhostObject writer, const RefArray *stock)
{
    if (!ghost_active() || __builtin_return_address(0) != ghost_image + 0xd92453 ||
        !stock || stock->count < 0 || stock->count > stock->capacity ||
        stock->count > 65535 || (stock->count && !stock->items) || !ready_facts())
        return stock_transfer(state, writer, stock);
    int n = stock->count + GHOST_STAT_COUNT;
    GhostObject *items = malloc((size_t)n * sizeof *items);
    if (!items) return stock_transfer(state, writer, stock);
    if (stock->count) memcpy(items, stock->items, (size_t)stock->count * sizeof *items);
    memcpy(items + stock->count, facts, sizeof facts);
    RefArray extended = {n, n, items};
    uintptr_t result = stock_transfer(state, writer, &extended);
    free(items);
    return result;
}

static void start(void)
{
    if (ghost_image || !(ghost_image = supported_image())) return;
    get_player = (void *)(ghost_image + 0x9164b0);
    find_component = (void *)(ghost_image + 0x8fa230);
    get_level = (void *)(ghost_image + 0x124b980);
    read_fact = (void *)(ghost_image + 0x348970);
    write_fact = (void *)(ghost_image + 0x348940);
    persist_context = (void *)(ghost_image + 0x348510);
    struct Hook { unsigned site; const char *first; void *hook; void **stock; } hooks[] = {
        {0x337250,"\x40\x53\x57\x41\x56", (void *)load_facts,(void **)&stock_load},
        {0xee11b0,"\x48\x89\x5c\x24\x08", (void *)player_update,(void **)&stock_update},
        {0x336b50,"\x48\x89\x5c\x24\x10", (void *)transfer_facts,(void **)&stock_transfer},
        {0x373030,"\x4c\x89\x4c\x24\x20", (void *)menu_action,(void **)&stock_menu_action}
    };
    for (size_t i = 0; i < ARRAYSIZE(hooks); ++i)
        if (memcmp(ghost_image + hooks[i].site, hooks[i].first, 5)) {
            report("Ghost Progression: native save or player update site differs."); return;
        }
    MH_STATUS mh = MH_Initialize();
    if (mh != MH_OK && mh != MH_ERROR_ALREADY_INITIALIZED) { report("Ghost Progression: hook initialization failed."); return; }
    size_t created = 0;
    for (; created < ARRAYSIZE(hooks); ++created) {
        struct Hook h = hooks[created];
        if (MH_CreateHook(ghost_image + h.site, h.hook, h.stock) != MH_OK) break;
    }
    bool ok = created == ARRAYSIZE(hooks) && ghost_prepare_effects() && ghost_prepare_damage() &&
              ghost_prepare_dialog() && ghost_prepare_menu();
    for (size_t i = 0; ok && i < created; ++i) ok = MH_QueueEnableHook(ghost_image + hooks[i].site) == MH_OK;
    if (ok && MH_ApplyQueued() == MH_OK) {
        atomic_store_explicit(&armed, true, memory_order_release);
        report("Ghost Progression 0.2.1 ready. Choose Ghost Levels on the Skills overview.");
        return;
    }
    ghost_remove_menu();
    ghost_remove_dialog();
    ghost_remove_damage();
    ghost_remove_effects();
    while (created) MH_RemoveHook(ghost_image + hooks[--created].site);
    report("Ghost Progression: could not install the native Skills and stat integration.");
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
