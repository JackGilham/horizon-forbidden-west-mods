#include "Progression.h"
#include <string.h>

/* UUIDs of PerkLevel.Name in the shipped skill trees. Each repeated node with
   the same localized name shares its ghost rank in every game language. */
#define ID(bytes) ((const unsigned char *)(bytes))
const GhostOption ghost_options[GHOST_STAT_COUNT] = {
    [GHOST_HEALTH] = {"Maximum health", ID("\x49\x31\xf6\x21\x5d\x09\x47\xc3\x80\x72\x69\x57\x00\x9f\xfe\xc7"), 30, 0x78},
    [GHOST_CONCENTRATION] = {"Concentration duration", ID("\x2e\x45\xb0\x6a\x6e\x28\x4e\xbe\x9d\x61\x8a\xd3\x1d\xfb\x23\x09"), 8, 0xb0},
    [GHOST_STAMINA_REGEN] = {"Weapon stamina recovery", ID("\xd7\xbd\xa4\x6c\xff\xcb\x4e\xa2\xbf\x36\x4b\x04\x57\xac\xdd\x97"), 6, 0x130},
    [GHOST_VALOR] = {"Valor gain", ID("\xaa\xd5\xb2\x45\xf9\x94\x47\x72\x85\x0c\x9f\xc6\x9e\xd3\xd6\x44"), 6, 0xd0},
    [GHOST_CONCENTRATION_REGEN] = {"Concentration recovery", ID("\xa4\x3e\x17\x7e\x9c\x00\x4c\xba\xb5\xea\xf0\x13\x23\x74\x54\x26"), 8, 0xb8},
    [GHOST_MEDICINE] = {"Berry healing", ID("\x42\xec\x83\x7a\x58\x2c\x46\x13\x88\x7b\x5d\xf7\x9d\xc2\xec\x69"), 10, 0x98},
    [GHOST_BOW] = {"Bow impact", ID("\x0f\x96\x5c\xdd\xba\x84\x4a\x89\xac\xb4\x12\x1a\xeb\x66\x99\x9d"), 4, 0},
    [GHOST_SPEAR] = {"Spear melee", ID("\x4d\x76\x1a\xda\x6a\xa8\x47\x88\xaf\x7b\x20\x0f\x5b\xc3\x4b\x95"), 8, 0},
    [GHOST_TEAR] = {"Component tear", ID("\x1d\xe4\x2d\x93\x58\x66\x4c\xf2\x83\x30\x72\x21\x71\xec\xe9\x8e"), 8, 0},
    [GHOST_ELEMENT] = {"Elemental buildup", ID("\x44\xc8\x50\x37\x8b\x9f\x42\x61\x87\xaa\x50\xde\xa4\x8c\x03\x7c"), 6, 0},
    [GHOST_SILENT] = {"Silent Strike damage", ID("\x64\xbe\x0f\xdf\x86\xb5\x4e\xac\x8d\x8c\x4a\xc6\x32\x97\x05\xb0"), 10, 0},
    [GHOST_MACHINE] = {"Overridden machine damage", ID("\x48\x5f\x29\xae\xa0\x4a\x46\x2f\x94\x2b\x45\x0f\x6f\xb8\x9a\xfc"), 12, 0},
    [GHOST_KNOCKDOWN] = {"Impact knockdown", ID("\x62\x56\x87\x13\x57\x2d\x49\x3d\xbc\xa1\xd2\xfe\x79\x40\xdc\x19"), 8, 0},
    [GHOST_TRIPCASTER] = {"Tripcaster damage", ID("\x24\x08\x31\xff\x58\xe9\x4c\x71\x8f\x4c\xf6\xd7\x84\x86\x3a\x78"), 10, 0}
};

int ghost_skill(const unsigned char *id)
{
    if (id) for (int stat = 0; stat < GHOST_STAT_COUNT; ++stat)
        if (!memcmp(id, ghost_options[stat].skill_name_id, 16)) return stat;
    return -1;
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
