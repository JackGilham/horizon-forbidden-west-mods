#include "Progression.h"
#include <stdio.h>

/* Stored ranks use the stable GhostStat indices. The menu can reorder rows
   independently of those identifiers. */
const GhostOption ghost_options[GHOST_STAT_COUNT] = {
    [GHOST_HEALTH] = {"Maximum Health", "Give Aloy a larger health bar.",
        "maximum health", 30, 0x78},
    [GHOST_CONCENTRATION] = {"Maximum Concentration", "Stay in Concentration longer before the meter runs out.",
        "Concentration capacity", 8, 0xb0},
    [GHOST_STAMINA_REGEN] = {"Weapon Stamina Regen", "Recover stamina faster between weapon techniques.",
        "weapon stamina regeneration", 6, 0x130},
    [GHOST_VALOR] = {"Valor Gain", "Earn more Valor from actions that fill the Valor Surge meter.",
        "Valor earned", 6, 0xd0},
    [GHOST_CONCENTRATION_REGEN] = {"Concentration Regen", "Refill the Concentration meter faster after aiming.",
        "Concentration regeneration", 8, 0xb8},
    [GHOST_MEDICINE] = {"Berry Healing", "Restore more health with each medicinal berry.",
        "healing from medicinal berries", 10, 0x98},
    [GHOST_BOW] = {"Bow Impact Damage", "Deal more impact damage with Hunter, Warrior and Sharpshot Bows.",
        "bow impact damage", 4, 0},
    [GHOST_SPEAR] = {"Spear Damage", "Deal more damage with spear melee attacks.",
        "spear melee damage", 8, 0},
    [GHOST_TEAR] = {"Component Tear", "Build up tear faster to detach machine components.",
        "component tear", 8, 0},
    [GHOST_ELEMENT] = {"Elemental Buildup", "Trigger elemental states with fewer hits from elemental weapons.",
        "elemental buildup", 6, 0},
    [GHOST_SILENT] = {"Silent Strike Damage", "Deal more damage when performing a Silent Strike.",
        "Silent Strike damage", 10, 0},
    [GHOST_MACHINE] = {"Overridden Machines", "Machines overridden by Aloy deal more damage.",
        "damage by overridden machines", 12, 0},
    [GHOST_KNOCKDOWN] = {"Knockdown Buildup", "Knock machines down sooner with repeated weapon impact hits.",
        "knockdown buildup", 8, 0},
    [GHOST_TRIPCASTER] = {"Tripcaster Damage", "Deal more damage with Tripcaster hits.",
        "Tripcaster damage", 10, 0}
};

const char *ghost_description(int stat)
{
    return (unsigned)stat < GHOST_STAT_COUNT ? ghost_options[stat].description : "";
}

void ghost_format_bonus(int stat, int rank, char *out, size_t size)
{
    if (!out || !size) return;
    if ((unsigned)stat >= GHOST_STAT_COUNT) { out[0] = 0; return; }
    snprintf(out, size, stat == GHOST_HEALTH ? "+%.0f %s" : "+%.0f%% %s", ghost_bonus(stat, rank),
             ghost_options[stat].effect);
}

double ghost_bonus(int stat, int rank)
{
    if (stat < 0 || stat >= GHOST_STAT_COUNT || rank < 1) return 0;
    double units = rank <= 5 ? rank : 5 + (rank - 5) * 0.5;
    return units * ghost_options[stat].step;
}

bool ghost_balance(int earned, const int ranks[GHOST_STAT_COUNT], int *available)
{
    if (!available || !ranks || earned < 0) return false;
    int left = earned;
    for (int i = 0; i < GHOST_STAT_COUNT; ++i) {
        if (ranks[i] < 0 || ranks[i] > left) return false;
        left -= ranks[i];
    }
    *available = left;
    return true;
}
