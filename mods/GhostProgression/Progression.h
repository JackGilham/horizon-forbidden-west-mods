#pragma once

#include <stdbool.h>
#include <stddef.h>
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
    const char *description;
    const char *effect; /* Follows the amount, as in "+4% bow impact damage". */
    int step;
    unsigned settings_offset;
} GhostOption;
extern const GhostOption ghost_options[GHOST_STAT_COUNT];

const char *ghost_description(int stat);
void ghost_format_bonus(int stat, int rank, char *out, size_t size);
double ghost_bonus(int stat, int rank);
bool ghost_balance(int earned, const int ranks[GHOST_STAT_COUNT], int *available);
