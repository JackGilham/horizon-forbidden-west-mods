#pragma once
#include "Runtime.h"

/* Build this page's panel. The caller owns one reference and releases it after
   the native tag factory retains the panel. */
GhostObject ghost_picker_content(GhostObject page_tag, GhostObject close_action);
bool ghost_picker_is_shell(GhostObject resource);
bool ghost_picker_is_grid(GhostObject tag);
bool ghost_picker_contains_tag(GhostObject shell_tag, GhostObject candidate);
extern const BYTE ghost_picker_grid_id[16];
/* The selected cell of a live grid tag, or -1 before its first focus. */
static inline int ghost_picker_grid_index(GhostObject tag) { return *(int *)(tag + 0xf0); }
void ghost_picker_begin(void);
void ghost_picker_end(void);
void ghost_picker_refresh(GhostObject menu, GhostObject panel_tag);
