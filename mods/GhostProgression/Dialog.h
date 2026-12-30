#pragma once
#include "Runtime.h"

bool ghost_prepare_dialog(void);
void ghost_remove_dialog(void);
bool ghost_reset_ready(GhostObject tag);
bool ghost_open_picker(GhostObject menu, GhostObject overview_tag);
