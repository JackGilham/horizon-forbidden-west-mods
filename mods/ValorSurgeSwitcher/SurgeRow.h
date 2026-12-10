#pragma once
#include <stdbool.h>

enum { surge_row_capacity = 256 };

typedef struct {
    float bounds[7][4];
    unsigned int visibility;
} SurgeRowGeometry;

typedef struct {
    unsigned char *row;
    unsigned char *cells[surge_row_capacity];
    int count;
    bool queued_label_visible;
    unsigned int generation;
    SurgeRowGeometry geometry;
} SurgeRowView;

bool surge_row_update(unsigned char *game, unsigned char *hud, unsigned char *valor_root,
                      unsigned char *title, unsigned char *const *rewards, int count,
                      unsigned char *equipped, unsigned char *queued, const char *queued_label,
                      int hovered, SurgeRowView *view);
void surge_row_hide(unsigned char *valor_root);
unsigned char *surge_row_input_anchor(unsigned char *live_wheel, const SurgeRowView *view);
bool surge_row_layout_changed(unsigned char *hud, const SurgeRowView *view);
