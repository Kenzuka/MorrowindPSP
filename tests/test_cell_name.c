#include "components/ui/cell_name.h"

#include <assert.h>
#include <string.h>

int main(void)
{
    mw_cell_name state;

    mw_cell_name_clear(&state);
    assert(!mw_cell_name_visible(&state));
    assert(strcmp(mw_cell_name_text(&state), "") == 0);

    mw_cell_name_set(&state, "Seyda Neen, Census and Excise Office", 5.0f);
    assert(mw_cell_name_visible(&state));
    assert(strcmp(mw_cell_name_text(&state),
                  "Seyda Neen, Census and Excise Office") == 0);
    mw_cell_name_advance(&state, 4.9f);
    assert(mw_cell_name_visible(&state));
    mw_cell_name_advance(&state, 0.2f);
    assert(!mw_cell_name_visible(&state));
    assert(strcmp(mw_cell_name_text(&state), "") == 0);

    mw_cell_name_set(&state, "Balmora", 5.0f);
    mw_cell_name_advance(&state, -1.0f);
    assert(mw_cell_name_visible(&state));
    mw_cell_name_set(&state, "Balmora", 5.0f);
    mw_cell_name_advance(&state, 5.0f);
    assert(!mw_cell_name_visible(&state));

    mw_cell_name_set(&state, "", 5.0f);
    assert(!mw_cell_name_visible(&state));
    mw_cell_name_set(&state, "Vivec", 0.0f);
    assert(!mw_cell_name_visible(&state));
    mw_cell_name_set(&state, "Vivec", 5.0f);
    mw_cell_name_advance(&state, 1.0f);
    mw_cell_name_set(&state, "Vivec", 5.0f);
    assert(state.remaining_seconds == 5.0f);
    return 0;
}
