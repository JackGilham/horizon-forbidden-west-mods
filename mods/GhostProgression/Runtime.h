#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Progression.h"

typedef BYTE *GhostObject;
static inline GhostObject ghost_ref(GhostObject obj, size_t at) {
    return *(GhostObject *)(obj + at);
}
extern GhostObject ghost_image;
bool ghost_active(void);
GhostObject ghost_actor(void);
GhostObject ghost_component(GhostObject actor, unsigned descriptor);
bool ghost_account(GhostObject actor, int *earned, int ranks[GHOST_STAT_COUNT], int *available);
bool ghost_preview(GhostObject actor, int *earned, int ranks[GHOST_STAT_COUNT], int *available);
int ghost_player_rank(GhostObject actor, int stat);
bool ghost_change(GhostObject actor, int stat, int change, int expected_rank, int expected_earned, unsigned epoch);
unsigned ghost_generation(void);
bool ghost_refresh_stat(GhostObject actor, int stat);
bool ghost_prepare_damage(void);
void ghost_remove_damage(void);
bool ghost_prepare_effects(void);
void ghost_remove_effects(void);
bool ghost_prepare_menu(void);
bool ghost_check_reset(GhostObject page, bool install);
void ghost_menu_log(const char *line);
void ghost_append_text(GhostObject value, const char *label);
void ghost_remove_menu(void);
