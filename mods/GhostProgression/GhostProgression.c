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
typedef void (*MenuAction)(GhostObject, GhostObject, GhostObject, GhostObject);
static MenuAction stock_menu_action;
static struct { uintptr_t locator, slots[5]; } confirm_methods;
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
static const BYTE reset_dialog_id[16] = {0xed,0xd3,0xa8,0x6e,0x29,0x2a,0x38,0x16,0xb5,0x85,0x27,0x37,0x6a,0xd9,0xe6,0x5f};
static const BYTE confirm_input_id[16] = {0x5d,0x77,0x04,0xf3,0x8d,0x5d,0x38,0xea,0xbe,0x95,0x94,0x72,0x1d,0xd5,0x7d,0x23};
enum { graph_action_table = 0x18338d8, graph_execute = 0x373030 };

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

static bool is_respec(GhostObject action)
{
    if (memcmp(action + 8, accept_id, sizeof accept_id)) return false;
    GhostObject program = ghost_ref(action, 0x28);
    return program && !memcmp(program + 8, respec_id, sizeof respec_id);
}

static void confirm_reset(GhostObject action, GhostObject menu, GhostObject tag, GhostObject input)
{
    bool confirmed = ghost_active() && action && is_respec(action) && ghost_reset_ready(tag);
    unsigned epoch = confirmed ? ghost_generation() : 0;
    GhostObject actor = confirmed ? ghost_actor() : NULL;
    stock_menu_action(action, menu, tag, input);
    if (actor) reset_allocations(actor, epoch);
}

/* Only the Reset Skills Accept object gets a private method table. The
   shared Execute entry stays intact, including any Ammo Swap detour. */
static GhostObject find_accept(GhostObject dialog)
{
    const RefArray *events = (const RefArray *)(dialog + 0x1a0);
    if (!events->items || events->count < 1 || events->count > events->capacity || events->count > 64)
        return NULL;
    for (int i = 0; i < events->count; ++i) {
        GhostObject event = events->items[i];
        if (!event || ghost_ref(event, 0) != ghost_image + 0x183d4a8 ||
            memcmp(event + 8, confirm_input_id, sizeof confirm_input_id)) continue;
        if (ghost_ref(event, 0x28) != ghost_image + 0x20073f0 ||
            *(int *)(event + 0x60) != 12 || *(int *)(event + 0x64) != 0) return NULL;
        /* Close dialog, play confirmation sound, run RespecSkills. */
        const RefArray *actions = (const RefArray *)(event + 0x38);
        if (!actions->items || actions->count != 3 || actions->capacity < 3) return NULL;
        return actions->items[2];
    }
    return NULL;
}

static GhostObject reset_action(GhostObject page)
{
    /* Skills page 731 owns prefab 864, whose instance is dialog 911.
       Resolve it again for each Notebook without retaining page objects. */
    const RefArray *children = (const RefArray *)(page + 0x1d0);
    if (!children->items || children->count < 1 || children->count > children->capacity || children->count > 256)
        return NULL;
    for (int i = 0; i < children->count; ++i) {
        GhostObject prefab = children->items[i];
        if (!prefab || ghost_ref(prefab, 0) != ghost_image + 0x1842520) continue;
        GhostObject dialog = ghost_ref(prefab, 0x50);
        if (dialog && ghost_ref(dialog, 0) == ghost_image + 0x183d5e0 &&
            !memcmp(dialog + 8, reset_dialog_id, sizeof reset_dialog_id)) return find_accept(dialog);
    }
    return NULL;
}

bool ghost_check_reset(GhostObject page, bool install)
{
    GhostObject action = reset_action(page);
    MEMORY_BASIC_INFORMATION region;
    if (!action || (uintptr_t)action % sizeof(void *) ||
        VirtualQuery(action, &region, sizeof region) != sizeof region || region.State != MEM_COMMIT ||
        (region.Protect & PAGE_GUARD) || region.RegionSize < 0x30 ||
        (uintptr_t)action - (uintptr_t)region.BaseAddress > region.RegionSize - 0x30 ||
        !(region.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
        return false;
    GhostObject stock = ghost_image + graph_action_table;
    GhostObject methods = ghost_ref(action, 0);
    if (methods == (GhostObject)confirm_methods.slots) return is_respec(action);
    if (!install || methods != stock || !is_respec(action)) return false;
    void *previous = InterlockedCompareExchangePointer((void *volatile *)action, confirm_methods.slots, stock);
    return previous == stock || previous == confirm_methods.slots;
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

/* Check only the loaded locations we use. Each span fits in one page.
   A differently sized image, or a gap in it, must not cause a probe to fault. */
static bool mapped_site(GhostObject image, unsigned offset, size_t length, bool code)
{
    uintptr_t address = (uintptr_t)image + offset;
    MEMORY_BASIC_INFORMATION page;
    if (VirtualQuery((void *)address, &page, sizeof page) != sizeof page ||
        page.AllocationBase != image || page.Type != MEM_IMAGE || page.State != MEM_COMMIT ||
        (page.Protect & PAGE_GUARD) || length > page.RegionSize ||
        address - (uintptr_t)page.BaseAddress > page.RegionSize - length) return false;
    DWORD access = page.Protect & 0xff;
    if (access == PAGE_EXECUTE_READ || access == PAGE_EXECUTE_READWRITE || access == PAGE_EXECUTE_WRITECOPY)
        return true;
    return !code && (access == PAGE_READONLY || access == PAGE_READWRITE || access == PAGE_WRITECOPY);
}

static bool mapped_sites(GhostObject image)
{
    /* Hook targets, instruction checks and direct calls, including deferred menu actions. */
    static const unsigned code[] = {
        0x503c0, 0xfe310, 0x107750, 0x107850, 0x2034a0, 0x2084c0,
        0x336b50, 0x337250, 0x348510, 0x348940, 0x348970, 0x371250, 0x3712f6,
        0x371330, graph_execute, 0x377140, 0x3771d0, 0x37e3f0, 0x384840, 0x3848d5,
        0x38c550, 0x393e30, 0x3a0250, 0x3a4740, 0x3ba4c0, 0x3ba590, 0x3be2f0, 0x3bf8e9,
        0x3c9c10, 0x3ca930, 0x8fa230, 0x9046c0, 0x90eb90, 0x9164b0, 0x9281d0,
        0x928310, 0x935680, 0x935800, 0x935910, 0xd5bf36, 0xd9244e, 0xe74520,
        0xe75660, 0xee11b0, 0xee2d00, 0x10adc80, 0x10b42e0, 0x10b4310, 0x124b980
    };
    static const unsigned tables[] = {
        0x18336e8, graph_action_table, 0x1837d18, 0x183c098, 0x183d5e0, 0x183d6e8, 0x183e998, 0x1913470
    };
    static const unsigned descriptors[] = {
        0x1ffdd10, 0x2003870, 0x2006160, 0x2006840, 0x2006bb0, 0x2007340, 0x20073f0,
        0x2007c30, 0x2007d90, 0x2008050, 0x2008b20, 0x2008bd0, 0x2008d30, 0x2008f40,
        0x2009830, 0x2009fc0, 0x200a120, 0x200a3e0, 0x200a5f0, 0x2179e50, 0x217cb10,
        0x2196cd0, 0x21c3510, 0x21ea6d0
    };
    for (size_t i = 0; i < ARRAYSIZE(code); ++i)
        if (!mapped_site(image, code[i], 32, true)) return false;
    for (size_t i = 0; i < ARRAYSIZE(tables); ++i)
        if (!mapped_site(image, tables[i] - sizeof(uintptr_t), 8 * sizeof(uintptr_t), false)) return false;
    for (size_t i = 0; i < ARRAYSIZE(descriptors); ++i)
        if (!mapped_site(image, descriptors[i], sizeof(void *), false)) return false;
    return mapped_site(image, 0x897a600, sizeof(void *), false) &&
           mapped_site(image, 0x8983150, sizeof(void *), false);
}

/* These calls read or change persistent ranks without passing through a hook. */
static bool progression_sites(GhostObject image)
{
#define MATCH(at, bytes) (!memcmp(image + (at), (bytes), sizeof(bytes) - 1))
    return MATCH(0x9164b0, "\x40\x57\x48\x83\xec\x30\x48\x63\xf9") &&
           MATCH(0x8fa230, "\x48\x89\x5c\x24\x08\x4c\x8b\x49\x18") &&
           MATCH(0x124b980, "\xb8\xff\xff\xff\xff\x48\x85\xc9\x74\x03\x8b\x41\x68\xc3") &&
           MATCH(0x348970, "\x48\x85\xd2\x75\x03\x33\xc0\xc3") &&
           MATCH(0x348940, "\x48\x85\xd2\x74\x24\x80\x7a\x22\x00") &&
           MATCH(0x348510, "\x4c\x8b\x41\x08\x4c\x8b\xc9\x48\x8b\x09") &&
           MATCH(0xd9244e, "\xe8\xfd\x46\x5a\xff");
#undef MATCH
}

/* Recognize Ammo Swap's x64 MinHook relay without executing it or
   interpreting an arbitrary replacement as a working reset handler. */
static bool ammo_swap_entry(GhostObject execute)
{
    if (execute[0] != 0xe9) return false;
    GhostObject ammo = (GhostObject)GetModuleHandleW(L"HFWAmmoSwap.dll");
    if (!ammo) return false;
    int32_t displacement;
    memcpy(&displacement, execute + 1, sizeof displacement);
    uintptr_t relay = (uintptr_t)execute + 5 + displacement;
    MEMORY_BASIC_INFORMATION page;
    if (VirtualQuery((void *)relay, &page, sizeof page) != sizeof page ||
        page.State != MEM_COMMIT || (page.Protect & PAGE_GUARD) ||
        !(page.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) ||
        relay - (uintptr_t)page.BaseAddress > page.RegionSize - 14 ||
        memcmp((void *)relay, "\xff\x25\x00\x00\x00\x00", 6)) return false;
    uintptr_t target;
    memcpy(&target, (void *)(relay + 6), sizeof target);
    uintptr_t offset = target - (uintptr_t)ammo;
    return offset <= UINT32_MAX && mapped_site(ammo, (unsigned)offset, 1, true);
}

static bool prepare_reset(GhostObject image)
{
    /* Slot 4 is called virtually. Ammo Swap replaces only the first five
       bytes with a near jump. Verify the body beyond it in both cases. */
    GhostObject execute = image + graph_execute;
    GhostObject table = image + graph_action_table;
    if (ghost_ref(table, 4 * sizeof(uintptr_t)) != execute ||
        (memcmp(execute, "\x4c\x89\x4c\x24\x20", 5) && !ammo_swap_entry(execute)) ||
        memcmp(execute + 5, "\x4c\x89\x44\x24\x18\x53\x56\x57\x48\x83\xec\x30\x48\x83\xc1\x20", 16) ||
        memcmp(image + 0x3ba590, "\x48\x8b\x01\xff\x50\x20\x48\x83\xc3\x08", 10)) return false;
    memcpy(&confirm_methods, table - sizeof(uintptr_t), sizeof confirm_methods);
    stock_menu_action = (MenuAction)confirm_methods.slots[4];
    confirm_methods.slots[4] = (uintptr_t)confirm_reset;
    return true;
}

static void start(void)
{
    if (ghost_image || !game_executable_path()) return;
    GhostObject image = (GhostObject)GetModuleHandleW(NULL);
    if (!image || !mapped_sites(image)) {
        report("Ghost Progression: required game code or data is not mapped safely."); return;
    }
    if (!progression_sites(image)) {
        report("Ghost Progression: player, level or save functions differ."); return;
    }
    if (!prepare_reset(image)) {
        report("Ghost Progression: Reset Skills action or dispatch differs."); return;
    }
    ghost_image = image;
    get_player = (void *)(ghost_image + 0x9164b0);
    find_component = (void *)(ghost_image + 0x8fa230);
    get_level = (void *)(ghost_image + 0x124b980);
    read_fact = (void *)(ghost_image + 0x348970);
    write_fact = (void *)(ghost_image + 0x348940);
    persist_context = (void *)(ghost_image + 0x348510);
    struct Hook { unsigned site; const char *first; void *hook; void **stock; } hooks[] = {
        {0x337250,"\x40\x53\x57\x41\x56", (void *)load_facts,(void **)&stock_load},
        {0xee11b0,"\x48\x89\x5c\x24\x08", (void *)player_update,(void **)&stock_update},
        {0x336b50,"\x48\x89\x5c\x24\x10", (void *)transfer_facts,(void **)&stock_transfer}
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
    const char *failure = NULL;
    if (created != ARRAYSIZE(hooks)) failure = "Ghost Progression: could not create save or player hooks.";
    else if (!ghost_prepare_effects()) failure = "Ghost Progression: stat hooks unavailable.";
    else if (!ghost_prepare_damage()) failure = "Ghost Progression: damage hook unavailable.";
    else if (!ghost_prepare_dialog()) failure = "Ghost Progression: Skills dialog factory unavailable.";
    else if (!ghost_prepare_menu()) failure = "Ghost Progression: Skills menu hook unavailable.";
    for (size_t i = 0; !failure && i < created; ++i)
        if (MH_QueueEnableHook(ghost_image + hooks[i].site) != MH_OK)
            failure = "Ghost Progression: could not queue save or player hooks.";
    if (!failure && MH_ApplyQueued() == MH_OK) {
        atomic_store_explicit(&armed, true, memory_order_release);
        report("Ghost Progression 1.0.3 ready. Choose Ghost Levels on the Skills overview.");
        return;
    }
    ghost_remove_menu();
    ghost_remove_dialog();
    ghost_remove_damage();
    ghost_remove_effects();
    while (created) MH_RemoveHook(ghost_image + hooks[--created].site);
    report(failure ? failure : "Ghost Progression: could not enable hooks.");
}

__declspec(dllexport) void plugin_initialize(struct LoaderCallbacks *callbacks)
{
    if (callbacks) callbacks->on_win_main = start;
}
