#pragma once
#include <stdbool.h>

typedef struct {
    bool god_available;
    bool god_active;
    bool ammo_available;
    bool ammo_active;
} MachinePlayerToolsState;

/* Supply the supported Steam image once. Call update only on the game thread,
   passing the current local actor or NULL while leaving a world. */
bool machine_player_tools_init(unsigned char *supported_image);
MachinePlayerToolsState machine_player_tools_update(void *aloy, bool godmode, bool infinite_ammo);
