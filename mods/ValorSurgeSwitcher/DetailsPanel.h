#pragma once

#include <stdbool.h>

/* All object pointers are borrowed from the current HUD for this call.
   Empty text omits the row. Body and heading appear only while expanded. */
bool surge_panel_update(unsigned char *game, unsigned char *valor_root, unsigned char *title,
                        bool expanded, const char *queued,
                        const char *heading, const char *body);
void surge_panel_hide(unsigned char *valor_root);
