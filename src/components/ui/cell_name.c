#include "components/ui/cell_name.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void mw_cell_name_clear(mw_cell_name *state)
{
    if (state == NULL) return;
    memset(state, 0, sizeof(*state));
}

void mw_cell_name_set(mw_cell_name *state, const char *name,
                      float show_seconds)
{
    if (state == NULL) return;
    if (name == NULL || name[0] == '\0' || !isfinite(show_seconds)
        || show_seconds <= 0.0f) {
        mw_cell_name_clear(state);
        return;
    }
    snprintf(state->text, sizeof(state->text), "%s", name);
    state->remaining_seconds = show_seconds;
    state->visible = 1;
}

void mw_cell_name_advance(mw_cell_name *state, float seconds)
{
    if (state == NULL || !state->visible || !isfinite(seconds)
        || seconds <= 0.0f)
        return;
    state->remaining_seconds -= seconds;
    if (state->remaining_seconds <= 0.0f) {
        state->remaining_seconds = 0.0f;
        state->visible = 0;
    }
}

const char *mw_cell_name_text(const mw_cell_name *state)
{
    return state != NULL && state->visible ? state->text : "";
}

int mw_cell_name_visible(const mw_cell_name *state)
{
    return state != NULL && state->visible != 0;
}
