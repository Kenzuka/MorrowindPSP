#ifndef MWPSP_UI_CELL_NAME_H
#define MWPSP_UI_CELL_NAME_H

#include <stdint.h>

#define MW_CELL_NAME_CAPACITY 256

/*
 * OpenMW's HUD::setCellName shows the current cell for five seconds when the
 * cell changes. This component owns only the portable text/timer state; the
 * PSP renderer draws it.
 */
typedef struct mw_cell_name {
    char text[MW_CELL_NAME_CAPACITY];
    float remaining_seconds;
    int visible;
} mw_cell_name;

void mw_cell_name_clear(mw_cell_name *state);
void mw_cell_name_set(mw_cell_name *state, const char *name,
                      float show_seconds);
void mw_cell_name_advance(mw_cell_name *state, float seconds);
const char *mw_cell_name_text(const mw_cell_name *state);
int mw_cell_name_visible(const mw_cell_name *state);

#endif
