#pragma once
#include <windows.h>

/* A session belongs to the visible value editor and to Horizon's own foreground
   window. The window thread supplies text; the native menu thread consumes it. */
int mk_begin(HWND window);
void mk_end(void);
void mk_tick(void);
int mk_physical_command(unsigned key);
int mk_next(unsigned *key);
int mk_duplicate(unsigned key);
