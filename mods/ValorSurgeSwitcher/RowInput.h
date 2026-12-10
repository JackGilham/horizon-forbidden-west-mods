#pragma once
#include <stdbool.h>

/* Probe returns the visible cell, -1 for a gutter, or -2 outside the row. */
bool row_input_matches(const unsigned char *image);
bool row_input_prepare(unsigned char *image, int (*probe)(unsigned char *),
                       void (*select_cell)(unsigned char *, int));
bool row_input_queue(void);
void row_input_remove(void);
bool row_input_owns_mouse(unsigned char *controller);
bool row_input_clicked_cell(unsigned char *controller);
