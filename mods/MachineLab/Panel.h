#pragma once
#include <windows.h>
#include <stdbool.h>

typedef enum { LAB_SPAWN, LAB_REMOVE } LabAction;
typedef struct {
    unsigned epoch;
    bool in_world, can_spawn, can_remove, god_available, ammo_available;
    bool want_god, want_ammo, god_active, ammo_active, tools_pending, pending, custom_installed;
    wchar_t status[240];
} LabView;

void lab_view(LabView *view);
void lab_set_tool(bool godmode, bool enabled);
bool lab_action(LabAction action, unsigned epoch, const BYTE *setup, const BYTE *root, const char *name);
void lab_open(HWND owner);
void lab_wait_for_key_release(void);
