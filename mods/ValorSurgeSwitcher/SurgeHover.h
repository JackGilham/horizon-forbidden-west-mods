#pragma once
#include <stdbool.h>

bool surge_hover_matches(const unsigned char *game);

typedef struct { bool over_row; int cell; bool over_title; } SurgeRowHit;

/* A gutter belongs to the row but has no cell. The stock anchor supplies the
   wheel coordinate system even when the equipped Valor strip is hidden. */
SurgeRowHit surge_row_hit(unsigned char *game, unsigned char *hud_manager, unsigned char *projection_anchor,
                          unsigned char *row, unsigned char *const *cells, int count);
SurgeRowHit surge_wheel_hit(unsigned char *game, unsigned char *hud_manager, unsigned char *title,
                            unsigned char *row, unsigned char *const *cells, int count, bool test_title);
