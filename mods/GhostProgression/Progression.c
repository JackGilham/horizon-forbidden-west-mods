#include "Progression.h"
#include <stdio.h>

/* Stored ranks use the stable GhostStat indices. The menu can reorder rows
   independently of those identifiers. */
const GhostOption ghost_options[GHOST_STAT_COUNT] = {
    [GHOST_HEALTH] = {"Maximum health", "Give Aloy a larger health bar.", 30, 0x78},
    [GHOST_CONCENTRATION] = {"Concentration duration", "Stay in Concentration longer before the meter runs out.", 8, 0xb0},
    [GHOST_STAMINA_REGEN] = {"Weapon stamina recovery", "Recover stamina faster between weapon techniques.", 6, 0x130},
    [GHOST_VALOR] = {"Valor gain", "Earn more Valor from actions that fill the Valor Surge meter.", 6, 0xd0},
    [GHOST_CONCENTRATION_REGEN] = {"Concentration recovery", "Refill the Concentration meter faster after aiming.", 8, 0xb8},
    [GHOST_MEDICINE] = {"Medicinal berry healing", "Restore more health with each medicinal berry.", 10, 0x98},
    [GHOST_BOW] = {"Bow impact damage", "Deal more impact damage with Hunter, Warrior and Sharpshot Bows.", 4, 0},
    [GHOST_SPEAR] = {"Spear melee damage", "Deal more damage with spear melee attacks.", 8, 0},
    [GHOST_TEAR] = {"Component tear", "Build up tear faster to detach machine components.", 8, 0},
    [GHOST_ELEMENT] = {"Elemental buildup", "Trigger elemental states with fewer hits from elemental weapons.", 6, 0},
    [GHOST_SILENT] = {"Silent Strike damage", "Deal more damage when performing a Silent Strike.", 10, 0},
    [GHOST_MACHINE] = {"Overridden machine damage", "Machines overridden by Aloy deal more damage.", 12, 0},
    [GHOST_KNOCKDOWN] = {"Knockdown buildup", "Knock machines down sooner with repeated weapon impact hits.", 8, 0},
    [GHOST_TRIPCASTER] = {"Tripcaster damage", "Deal more damage with Tripcaster hits.", 10, 0}
};

const char *ghost_description(int stat)
{
    return (unsigned)stat < GHOST_STAT_COUNT ? ghost_options[stat].description : "";
}

void ghost_format_bonus(int stat, int rank, char *out, size_t size)
{
    if (!out || !size) return;
    if ((unsigned)stat >= GHOST_STAT_COUNT) { out[0] = 0; return; }
    snprintf(out, size, stat == GHOST_HEALTH ? "+%.0f HP" : "+%.0f%%", ghost_bonus(stat, rank));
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
