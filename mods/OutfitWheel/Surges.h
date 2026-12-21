#pragma once
#include "../ValorSurgeSwitcher/WheelSound.h"

static int (*learned_rank)(Object, Object);
static char **(*dynamic_text)(Object, char **, Object);
#include "../ValorSurgeSwitcher/SurgeData.h"

enum { PER_TREE = 3, SURGE_SLOTS = SECTORS * PER_TREE };
static const char *const trees[SECTORS] = {
    "Warrior", "Trapper", "Hunter", "Survivor", "Infiltrator", "Machine Master"
};

/* Steam 1.5.80.0. MenuSkillGraph 71865:380 orders the six PerkCategories
   in group 27656 as 2,5,3,6,4,7. Within each, follow the reward nodes
   down the tree. CombatRewardResource IDs are stable across languages,
   learned ranks and changes in the order of the combat catalogue. */
static const ItemId surge_ids[SURGE_SLOTS] = {
    /* Warrior */
    {{0x68,0xb2,0x43,0x61,0xed,0xf6,0x43,0xf0,0x8a,0xeb,0x6e,0x78,0xc9,0x2c,0x17,0x42}}, /* Critical Boost */
    {{0xef,0x72,0x5e,0x4c,0x47,0x2c,0x48,0xe7,0x87,0x79,0x42,0x2d,0x94,0xf9,0x5a,0x65}}, /* Melee Might */
    {{0x1c,0xa8,0xa8,0x40,0xc5,0x9f,0x4a,0x4a,0x98,0x11,0x00,0xcf,0x73,0x88,0xf0,0x0d}}, /* Warrior's Vigor */
    /* Trapper */
    {{0xa8,0x5c,0x9e,0xf4,0xad,0x3a,0x4d,0x9f,0xb3,0x6b,0x82,0x3d,0x18,0xcc,0xbf,0x15}}, /* Elemental Fury */
    {{0xdf,0x1f,0x99,0x79,0xa8,0xdc,0x42,0x47,0xb6,0x69,0xa9,0xf0,0xe9,0xba,0xfd,0x4c}}, /* Trap Specialist */
    {{0xec,0x87,0x8f,0x79,0x2f,0x68,0x11,0xed,0x94,0xea,0x6c,0x2b,0x59,0xd7,0xe8,0xfc}}, /* Trap Mines */
    /* Hunter */
    {{0xd5,0xe7,0xf8,0x8e,0xb9,0x6a,0x4c,0x20,0xbe,0xbb,0xd3,0x07,0x11,0x83,0x83,0xb9}}, /* Ranged Master */
    {{0x3c,0x4f,0xee,0xfa,0x68,0x71,0x46,0x3e,0xbf,0x9a,0x3f,0xc3,0x50,0x99,0x2a,0x7f}}, /* Powershots */
    {{0xe6,0xe7,0x36,0x56,0x61,0x30,0x49,0xc6,0x8b,0xd4,0x0f,0xb7,0x7e,0xee,0xc0,0xba}}, /* Hunter's Mark */
    /* Survivor */
    {{0x7f,0xf1,0xc4,0x3e,0x64,0x2a,0x49,0x36,0x9e,0x8f,0xff,0x8b,0x73,0x6c,0x80,0x78}}, /* Toughened */
    {{0x8e,0xb6,0x6c,0xda,0x08,0x63,0x4f,0xdb,0xa8,0xb0,0x18,0xf9,0xe6,0xa1,0xd2,0x68}}, /* Overshield */
    {{0xbb,0x92,0xcb,0xb4,0x74,0x85,0x44,0xe4,0xa8,0xf2,0xc2,0x67,0xb3,0xaf,0x55,0x00}}, /* Defy Death */
    /* Infiltrator */
    {{0xbf,0x96,0x89,0x2d,0xf3,0xf1,0x41,0x8e,0x81,0x2b,0x0f,0xe2,0x58,0xd9,0xa8,0x97}}, /* Stealth Stalker */
    {{0x2d,0x6d,0x2f,0x5a,0x4c,0x12,0x4b,0x2c,0xb8,0xa2,0x85,0x76,0xcd,0x7c,0xac,0xbe}}, /* Radial Blast */
    {{0xb6,0xf4,0x84,0x98,0xa4,0x51,0x40,0x09,0xb3,0x17,0x0f,0xce,0xa2,0xa6,0xdc,0xd6}}, /* Berserk Blast */
    /* Machine Master */
    {{0x88,0xc0,0xfc,0x08,0xc3,0x61,0x40,0x3a,0xb2,0xe9,0xdf,0x65,0xc8,0x5c,0x91,0x38}}, /* Part Breaker */
    {{0xbe,0x19,0x70,0xc4,0x27,0x16,0x47,0x78,0xa4,0x2c,0xd6,0xc3,0x3b,0x5e,0xd4,0x4a}}, /* Chain Burst */
    {{0xca,0xb5,0xfe,0x20,0xc7,0xaf,0x47,0xf9,0xb5,0x39,0xe3,0x83,0x27,0x4f,0xfe,0xb5}}, /* Override Overdrive */
};

typedef struct {
    Object reward;
    int rank;
} SurgeSlot;

static struct SurgeList {
    Object combat, *catalogue, last_equipped, last_requested;
    int count, equipped, queued, learned;
    bool pending;
    SurgeSlot items[SURGE_SLOTS];
} surges;

static Object actor_combat(Object actor)
{
    return component(actor+0xa0,game+0x21b5020);
}

static int surge_slot(Object reward)
{
    if (reward)
        for (int i = 0; i < SURGE_SLOTS; ++i)
            if (same_id(&surge_ids[i],reward+8)) return i;
    return -1;
}

static bool update_surge_status(void)
{
    Object combat = surges.combat;
    Object equipped = combat ? ref_at(combat,0x68) : NULL;
    Object requested = combat ? requested_reward(combat) : NULL;
    if (surges.last_equipped == equipped && surges.last_requested == requested) return false;
    surges.last_equipped = equipped;
    surges.last_requested = requested;
    bool pending = equipped != requested;
    int active = -1, queued = -1;
    for (int i = 0; i < SURGE_SLOTS; ++i) {
        Object reward = surges.items[i].reward;
        if (reward && equipped == reward) active = i;
        if (reward && pending && requested == reward) queued = i;
    }
    bool changed = surges.equipped != active || surges.queued != queued || pending != surges.pending;
    surges.equipped = active;
    surges.queued = queued;
    surges.pending = pending;
    return changed;
}

static void collect_surges(Object actor)
{
    surges = (struct SurgeList){.combat=actor_combat(actor), .equipped=-1, .queued=-1};
    if (!surges.combat) return;
    surges.catalogue = reward_catalogue(surges.combat,&surges.count);
    if (!surges.catalogue) return;
    for (int i = 0; i < surges.count; ++i) {
        Object reward = surges.catalogue[i];
        int slot = surge_slot(reward);
        if (slot < 0 || surges.items[slot].reward || !ref_at(reward,0x20)) continue;
        int rank = learned_rank(surges.combat,reward);
        if (!reward_level(reward,rank)) continue;
        surges.items[slot] = (SurgeSlot){reward,rank};
        ++surges.learned;
    }
    update_surge_status();
}

/* A slot shortcut cycles learned entries within its tree. Empty trees
   still take focus so the key cannot fall through to a weapon. */
static int next_in_tree(int tree, int previous)
{
    int first = tree*PER_TREE;
    int start = previous >= first && previous < first+PER_TREE ? previous-first+1 : 0;
    for (int i = 0; i < PER_TREE; ++i) {
        int slot = first+(start+i)%PER_TREE;
        if (surges.items[slot].reward) return slot;
    }
    return -1;
}

/* Re-resolve after normal wheel cleanup. Never pass an old HUD pointer,
   an unlearned reward or a null (unequip) request to the game. */
static void commit_surge(Object actor, int slot, Object owner)
{
    Object combat = actor_combat(actor);
    if (!combat || combat != owner || slot < 0 || slot >= SURGE_SLOTS) return;
    int count;
    Object *all = reward_catalogue(combat,&count);
    for (int i = 0; all && i < count; ++i) {
        Object reward = all[i];
        if (!reward || !same_id(&surge_ids[slot],reward+8)) continue;
        if (requested_reward(combat) != reward && reward_level(reward,learned_rank(combat,reward)))
            wheel_sound_request(combat,reward);
        return;
    }
}
