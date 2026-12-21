#pragma once
#include <stdbool.h>
#include <windows.h>
#include "Materials.h"
#include "Build.h"

/* Game-thread service. The launcher calls tick(NULL) on world transitions. */
bool ml_spawn_init(BYTE *game);
void ml_spawn_tick(BYTE *actor);
bool ml_spawn_request(const BYTE setup_uuid[16], const BYTE root_uuid[16]);
bool ml_build_supported(void);
bool ml_swap_supported(void);
bool ml_riding_supported(void);
void ml_weapon_log(void (*event)(const char *));
bool ml_fire_supported(void);
bool ml_tear_supported(void);
bool ml_combat_report(char *out,size_t size);
bool ml_build_request(const BYTE setup_uuid[16], const BYTE root_uuid[16], LabBuild build);
bool ml_material_supported(void);
bool ml_material_request(const LabMaterial *material, int quantity);
bool ml_remove_last(void);
bool ml_spawn_can_remove(void);
bool ml_spawn_busy(void);
bool ml_spawn_available(void);
unsigned ml_spawn_world_revision(void);
const char *ml_spawn_status(void);
