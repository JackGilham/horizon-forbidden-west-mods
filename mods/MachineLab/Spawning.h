#pragma once
#include <stdbool.h>
#include <windows.h>

/* Game-thread service. The launcher calls tick(NULL) on world transitions. */
bool ml_spawn_init(BYTE *game);
void ml_spawn_tick(BYTE *actor);
bool ml_spawn_request(const BYTE setup_uuid[16], const BYTE root_uuid[16]);
bool ml_remove_last(void);
bool ml_spawn_can_remove(void);
bool ml_spawn_busy(void);
bool ml_spawn_available(void);
unsigned ml_spawn_world_revision(void);
const char *ml_spawn_status(void);
