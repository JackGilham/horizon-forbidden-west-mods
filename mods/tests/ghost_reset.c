/* Run the production allocation, confirmed-menu-action and restore paths
   with two independent stand-ins for the game's saved fact database. */
#include "../GhostProgression/GhostProgression.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

static BYTE player[0x58], local_actor[0xb0], progression[0x40], keys[GHOST_STAT_COUNT];
static int level = 75, active_slot, slots[2][GHOST_STAT_COUNT], writes, saves, refreshes[GHOST_STAT_COUNT];
static int stock_actions, ordinary_points, ordinary_spent;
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
    stock_menu_action = stock_action; stock_load = stock_restore;
    assert(InitOnceExecuteOnce(&facts_once, seed_keys, NULL, NULL));
    atomic_store(&armed, true);
    BYTE accept[0x38] = {0}, program[0x30] = {0}, other[0x38] = {0};
    confirmed_action = accept;
    memcpy(accept + 8, accept_id, 16); memcpy(program + 8, respec_id, 16);
    *(GhostObject *)(accept + 0x28) = program;
    *(GhostObject *)(other + 0x28) = program;
    ordinary_spent = 7;
    spend(GHOST_HEALTH); spend(GHOST_HEALTH); spend(GHOST_BOW); spend(GHOST_MACHINE);
    unsigned before = ghost_generation();
    assert(balance() == 11 && writes == 4 && saves == 4);
    menu_action(other, NULL, NULL, NULL); /* opener or unrelated action */
    assert(stock_actions == 1 && writes == 4 && ordinary_spent == 7);
    /* The stock Cancel binding does not run this graph action at all. Also
       reject a different program even when the action ID matches. */
    memcpy(other + 8, accept_id, 16); *(GhostObject *)(other + 0x28) = NULL;
    menu_action(other, NULL, NULL, NULL);
    assert(balance() == 11 && writes == 4 && ghost_generation() == before);
    memcpy(slots[1], slots[0], sizeof slots[1]);
    int prior_health = refreshes[GHOST_HEALTH];
    menu_action(accept, NULL, NULL, NULL);
    assert(ordinary_points == 7 && ordinary_spent == 0 && balance() == 15 && writes == 7);
    assert(ghost_player_rank(local_actor, GHOST_HEALTH) == 0 && refreshes[GHOST_HEALTH] > prior_health);
    assert(ghost_player_rank(local_actor, GHOST_BOW) == 0 && ghost_player_rank(local_actor, GHOST_MACHINE) == 0);
    assert(!ghost_change(local_actor, GHOST_VALOR, 1, 0, level - 60, before));
    menu_action(accept, NULL, NULL, NULL);
    assert(balance() == 15 && writes == 7 && ordinary_points == 7);
    spend(GHOST_STAMINA_REGEN); /* ghost-only allocation */
    menu_action(accept, NULL, NULL, NULL);
    assert(balance() == 15 && ordinary_points == 7);
    assert(load_facts(NULL, player)); sync_player(local_actor, true);
    assert(balance() == 11 && ghost_player_rank(local_actor, GHOST_HEALTH) == 2);
    assert(load_facts(NULL, NULL)); sync_player(local_actor, true);
    assert(balance() == 15 && ghost_player_rank(local_actor, GHOST_HEALTH) == 0);
    spend(GHOST_CONCENTRATION);
    switch_save = true;
    menu_action(accept, NULL, NULL, NULL); /* session changed inside stock callback */
    assert(active_slot == 1 && balance() == 11 && slots[0][GHOST_CONCENTRATION] == 1);
    level = 60;
    assert(balance() == 0 && !ghost_change(local_actor, GHOST_HEALTH, 1, 0, 0, ghost_generation()));
    assert(VirtualFree(ghost_image, 0, MEM_RELEASE));
    puts("Confirmed native respec, ghost-only refund, duplicate reset, stale input and save-isolation fixtures passed.");
    return 0;
}
