#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Indices are stable save identifiers. Append new stats at the end. */
enum GhostStat {
    GHOST_HEALTH, GHOST_CONCENTRATION, GHOST_STAMINA_REGEN, GHOST_VALOR,
    GHOST_CONCENTRATION_REGEN, GHOST_MEDICINE,
    GHOST_BOW, GHOST_SPEAR, GHOST_TEAR, GHOST_ELEMENT, GHOST_SILENT, GHOST_MACHINE,
    GHOST_KNOCKDOWN, GHOST_TRIPCASTER,
    GHOST_STAT_COUNT
};
typedef struct {
    const char *name;
    const unsigned char *skill_name_id;
    int step;
    unsigned settings_offset;
} GhostOption;
extern const GhostOption ghost_options[GHOST_STAT_COUNT];

int ghost_skill(const unsigned char *name_id);
double ghost_bonus(int stat, int rank);
bool ghost_balance(int earned, const int ranks[GHOST_STAT_COUNT], int *available);
