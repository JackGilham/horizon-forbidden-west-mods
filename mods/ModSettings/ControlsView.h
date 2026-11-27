#pragma once
#include "NativeControls.h"

/* Unicode scalar values use 0..0x10ffff. Editing commands start above Unicode. */
enum McKey { MK_ERASE_LEFT = 0x110000, MK_ERASE_RIGHT, MK_LEFT, MK_RIGHT, MK_HOME,
             MK_END, MK_SELECT_ALL, MK_PASTE, MK_ENTER, MK_CANCEL, MK_INPUT_LOST };
int mc_view_typing(void);
int mc_view_key(unsigned key);

void mc_view_open(void);
void mc_view_close(void);
int mc_view_select(int slot);
int mc_view_accept(int slot);
int mc_view_back(void);
int mc_view_adjust(int slot, int enabled);
int mc_view_focus_slot(void);
const char *mc_view_text(enum McField field, int slot);
int mc_view_bool(enum McField field, int slot);
