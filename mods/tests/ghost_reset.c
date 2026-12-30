/* Run the production allocation, confirmed-menu-action and restore paths
   with two independent stand-ins for the game's saved fact database. */
#include "../GhostProgression/GhostProgression.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

static BYTE player[0x58], local_actor[0xb0], progression[0x40], keys[GHOST_STAT_COUNT];
static int level = 75, active_slot, slots[2][GHOST_STAT_COUNT], writes, saves, refreshes[GHOST_STAT_COUNT];
static int stock_actions, ordinary_points, ordinary_spent;
static int forwarded, closed, sounds;
static bool switch_save;
static GhostObject confirmed_action;

static GhostObject player_at(int index) { assert(index == 0); return player; }
static GhostObject component_at(GhostObject owner, GhostObject type)
{
    assert(owner == local_actor + 0xa0 && type == ghost_image + 0x21ea6d0);
    return progression;
}
static int level_of(GhostObject component) { assert(component == progression); return level; }
static int read_value(const BYTE *ctx, GhostObject key)
{
    assert(ctx == context && key >= keys && key < keys + GHOST_STAT_COUNT);
    return slots[active_slot][key - keys];
}
static void write_value(const BYTE *ctx, GhostObject key, int value)
{
    assert(ctx == context && key >= keys && key < keys + GHOST_STAT_COUNT);
    slots[active_slot][key - keys] = value;
    ++writes;
}
static void persist(const BYTE *ctx) { assert(ctx == context); ++saves; }
static BOOL CALLBACK seed_keys(PINIT_ONCE once, PVOID parameter, PVOID *result)
{
    (void)once; (void)parameter; (void)result;
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) facts[i] = &keys[i];
    return TRUE;
}
bool ghost_refresh_stat(GhostObject actor, int stat)
{
    assert(actor == local_actor);
    ++refreshes[stat];
    return true;
}
bool ghost_prepare_effects(void) { return false; }
bool ghost_prepare_damage(void) { return false; }
bool ghost_prepare_menu(void) { return false; }
bool ghost_reset_ready(GhostObject tag) { assert(tag == progression); return true; }
bool ghost_prepare_dialog(void) { return false; }
void ghost_remove_dialog(void) {}
void ghost_remove_menu(void) {}
void ghost_remove_effects(void) {}
void ghost_remove_damage(void) {}
static bool stock_restore(GhostObject state, GhostObject reader)
{
    (void)state;
    assert(atomic_load(&restoring));
    active_slot = reader ? 1 : 0;
    return true;
}
static void stock_action(GhostObject action, GhostObject menu, GhostObject tag, GhostObject input)
{
    (void)menu; (void)tag; (void)input;
    ++stock_actions;
    if (action == confirmed_action) {
        ordinary_points += ordinary_spent;
        ordinary_spent = 0;
        if (switch_save) assert(load_facts(NULL, player));
    }
}

/* The inventory mod forwards this non-inventory action via the stock entry.
   The game's dispatch loop reads slot 4 from each individual action. */
static void forward_action(GhostObject action, GhostObject menu, GhostObject tag, GhostObject input)
{
    assert(menu == player && tag == progression && input == keys);
    ++forwarded;
    stock_action(action, menu, tag, input);
}

static void dispatch(GhostObject action)
{
    MenuAction run = (MenuAction)ghost_ref(ghost_ref(action, 0), 0x20);
    run(action, player, progression, keys);
}

static void close_or_sound(GhostObject action, GhostObject menu, GhostObject tag, GhostObject input)
{
    (void)menu; (void)tag; (void)input;
    if (action[8]) { assert(closed == sounds + 1); ++sounds; }
    else ++closed;
}

typedef struct {
    _Alignas(8) BYTE page[0x1e0], prefab[0x58], dialog[0x1b0], event[0x88], cancel[0x88];
    _Alignas(8) BYTE accept[0x38], program[0x30], close[0x20], sound[0x20];
    GhostObject children[18], events[9], actions[3], cancelled[2];
} Notebook;

static void init_notebook(Notebook *book)
{
    static uintptr_t methods[5] = {[4] = (uintptr_t)close_or_sound};
    *(RefArray *)(book->page + 0x1d0) = (RefArray){18, 18, book->children};
    book->children[16] = book->prefab;
    *(GhostObject *)book->prefab = ghost_image + 0x1842520;
    *(GhostObject *)(book->prefab + 0x50) = book->dialog;
    *(GhostObject *)book->dialog = ghost_image + 0x183d5e0;
    memcpy(book->dialog + 8, reset_dialog_id, 16);
    *(RefArray *)(book->dialog + 0x1a0) = (RefArray){9, 9, book->events};
    book->events[0] = book->event;
    book->events[1] = book->cancel;
    *(GhostObject *)book->event = *(GhostObject *)book->cancel = ghost_image + 0x183d4a8;
    memcpy(book->event + 8, confirm_input_id, 16);
    *(GhostObject *)(book->event + 0x28) = ghost_image + 0x20073f0;
    *(int *)(book->event + 0x60) = 12;
    *(int *)(book->cancel + 0x60) = 14;
    *(RefArray *)(book->event + 0x38) = (RefArray){3, 3, book->actions};
    *(RefArray *)(book->cancel + 0x38) = (RefArray){2, 2, book->cancelled};
    book->actions[0] = book->cancelled[0] = book->close;
    book->actions[1] = book->cancelled[1] = book->sound;
    *(uintptr_t **)book->close = *(uintptr_t **)book->sound = methods;
    book->sound[8] = 1;
    book->actions[2] = book->accept;
    *(GhostObject *)book->accept = ghost_image + graph_action_table;
    memcpy(book->accept + 8, accept_id, 16);
    memcpy(book->program + 8, respec_id, 16);
    *(GhostObject *)(book->accept + 0x28) = book->program;
}

static void run_binding(GhostObject event)
{
    const RefArray *actions = (const RefArray *)(event + 0x38);
    for (int i = 0; i < actions->count; ++i) dispatch(actions->items[i]);
}

static void test_binding(Notebook *book)
{
    GhostObject stock = ghost_image + graph_action_table;
    GhostObject close_table = ghost_ref(book->close, 0);
    RefArray *actions = (RefArray *)(book->event + 0x38);
    actions->capacity = 2;
    assert(!ghost_check_reset(book->page, true));
    actions->capacity = 3;
    GhostObject changed[] = {book->dialog + 8, book->event + 8, book->event + 0x28,
                             book->event + 0x60, book->event + 0x64, book->accept + 8, book->program + 8};
    for (size_t i = 0; i < ARRAYSIZE(changed); ++i) {
        *changed[i] ^= 1;
        assert(!ghost_check_reset(book->page, true) && ghost_ref(book->accept, 0) == stock);
        *changed[i] ^= 1;
    }
    *(GhostObject *)book->accept = close_table;
    assert(!ghost_check_reset(book->page, true) && ghost_ref(book->accept, 0) == close_table);
    *(GhostObject *)book->accept = stock;
    BYTE *protected_action = VirtualAlloc(NULL, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(protected_action);
    DWORD old;
    assert(VirtualProtect(protected_action + 4096, 4096, PAGE_NOACCESS, &old));
    book->actions[2] = protected_action + 4096;
    assert(!ghost_check_reset(book->page, true));
    book->actions[2] = protected_action + 4096 - 0x28;
    memcpy(book->actions[2], book->accept, 0x28);
    assert(!ghost_check_reset(book->page, true));
    book->actions[2] = protected_action;
    memcpy(protected_action, book->accept, sizeof book->accept);
    assert(VirtualProtect(protected_action, 4096, PAGE_READONLY, &old));
    assert(!ghost_check_reset(book->page, true));
    book->actions[2] = book->accept;
    assert(VirtualFree(protected_action, 0, MEM_RELEASE));
    assert(!ghost_check_reset(book->page, false) && ghost_ref(book->accept, 0) == stock);
    assert(ghost_check_reset(book->page, true) && ghost_check_reset(book->page, true));
    assert(ghost_check_reset(book->page, false));
    assert(ghost_ref(book->accept, 0) == (GhostObject)confirm_methods.slots);
    assert(ghost_ref(book->close, 0) == close_table && ghost_ref(book->sound, 0) == close_table);
    assert(ghost_ref(stock, 0x20) == (GhostObject)forward_action);
}

static int balance(void)
{
    int earned, ranks[GHOST_STAT_COUNT], left;
    assert(ghost_account(local_actor, &earned, ranks, &left) && earned == level - 60);
    return left;
}
static void spend(int stat)
{
    assert(ghost_change(local_actor, stat, 1, slots[active_slot][stat], level - 60, ghost_generation()));
    assert(ghost_player_rank(local_actor, stat) == slots[active_slot][stat]);
}

int main(void)
{
    ghost_image = VirtualAlloc(NULL, 0x8980000, MEM_RESERVE, PAGE_NOACCESS);
    assert(ghost_image && VirtualAlloc(ghost_image + 0x897a600, 8, MEM_COMMIT, PAGE_READWRITE));
    *(GhostObject *)(ghost_image + 0x897a600) = player;
    *(GhostObject *)(player + 0x48) = local_actor;
    progression[0x38] = 1;
    get_player = player_at; find_component = component_at; get_level = level_of;
    read_fact = read_value; write_fact = write_value; persist_context = persist;
    assert(VirtualAlloc(ghost_image + graph_action_table, 0x28, MEM_COMMIT, PAGE_READWRITE));
    *(MenuAction *)(ghost_image + graph_action_table + 0x20) = forward_action;
    stock_menu_action = forward_action;
    confirm_methods.slots[4] = (uintptr_t)confirm_reset;
    stock_load = stock_restore;
    assert(InitOnceExecuteOnce(&facts_once, seed_keys, NULL, NULL));
    atomic_store(&armed, true);
    Notebook book = {0}, second = {0};
    init_notebook(&book);
    init_notebook(&second);
    test_binding(&book);
    assert(ghost_ref(second.accept, 0) == ghost_image + graph_action_table);
    dispatch(second.accept); /* even an identical, unbound instance stays native */
    test_binding(&second);
    assert(ghost_check_reset(book.page, true));
    ordinary_spent = 7;
    spend(GHOST_HEALTH); spend(GHOST_HEALTH); spend(GHOST_BOW); spend(GHOST_MACHINE);
    unsigned before = ghost_generation();
    assert(balance() == 11 && writes == 4 && saves == 4);
    run_binding(book.cancel);
    assert(closed == 1 && sounds == 1 && stock_actions == 1 && writes == 4 && ordinary_spent == 7);
    /* Recheck both IDs at execution, even if the action was already bound. */
    book.program[8] ^= 1;
    dispatch(book.accept);
    book.program[8] ^= 1;
    book.accept[8] ^= 1;
    dispatch(book.accept);
    book.accept[8] ^= 1;
    assert(balance() == 11 && writes == 4 && ghost_generation() == before);
    assert(stock_actions == 3 && forwarded == 3);
    confirmed_action = book.accept;
    memcpy(slots[1], slots[0], sizeof slots[1]);
    int prior_health = refreshes[GHOST_HEALTH];
    run_binding(book.event);
    assert(closed == 2 && sounds == 2 && stock_actions == 4 && forwarded == 4);
    assert(ordinary_points == 7 && ordinary_spent == 0 && balance() == 15 && writes == 7);
    assert(ghost_player_rank(local_actor, GHOST_HEALTH) == 0 && refreshes[GHOST_HEALTH] > prior_health);
    assert(ghost_player_rank(local_actor, GHOST_BOW) == 0 && ghost_player_rank(local_actor, GHOST_MACHINE) == 0);
    assert(!ghost_change(local_actor, GHOST_VALOR, 1, 0, level - 60, before));
    run_binding(book.event);
    assert(balance() == 15 && writes == 7 && ordinary_points == 7);
    spend(GHOST_STAMINA_REGEN); /* ghost-only allocation */
    confirmed_action = second.accept;
    run_binding(second.event);
    assert(balance() == 15 && ordinary_points == 7);
    assert(load_facts(NULL, player)); sync_player(local_actor, true);
    assert(balance() == 11 && ghost_player_rank(local_actor, GHOST_HEALTH) == 2);
    assert(load_facts(NULL, NULL)); sync_player(local_actor, true);
    assert(balance() == 15 && ghost_player_rank(local_actor, GHOST_HEALTH) == 0);
    spend(GHOST_CONCENTRATION);
    switch_save = true;
    run_binding(second.event); /* session changed inside stock callback */
    assert(closed == 5 && sounds == 5 && stock_actions == 7 && forwarded == 7);
    assert(active_slot == 1 && balance() == 11 && slots[0][GHOST_CONCENTRATION] == 1);
    level = 60;
    assert(balance() == 0 && !ghost_change(local_actor, GHOST_HEALTH, 1, 0, 0, ghost_generation()));
    assert(VirtualFree(ghost_image, 0, MEM_RELEASE));
    puts("Confirmed native respec, ghost-only refund, duplicate reset, stale input and save-isolation fixtures passed.");
    return 0;
}
