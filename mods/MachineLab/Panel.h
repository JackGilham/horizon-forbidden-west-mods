#pragma once
#include <windows.h>
#include <stdbool.h>
#include "Materials.h"
#include "Build.h"

typedef enum { LAB_SPAWN, LAB_REMOVE, LAB_MATERIAL } LabAction;
/* All pointers refer to immutable entries in the compiled catalogues. */
typedef struct {
    LabAction action;
    unsigned epoch;
    const BYTE *setup, *root;
    const char *name;
    const LabMaterial *material;
    int quantity;
    LabBuild build;
} LabRequest;
typedef struct {
    unsigned epoch;
    bool in_world, can_fire, can_tear, can_spawn, can_build, can_swap, can_ride, can_remove, can_material, god_available, ammo_available;
    bool want_god, want_ammo, god_active, ammo_active, tools_pending, pending, custom_installed;
    wchar_t status[240];
} LabView;

void lab_view(LabView *view);
void lab_set_tool(bool godmode, bool enabled);
bool lab_action(LabRequest command);
void lab_toggle(HWND owner);
