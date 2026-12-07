#include "components/ui/title_layout.h"

#include <assert.h>
#include <math.h>
#include <stddef.h>

int main(void)
{
    const mw_ui_title_button_size buttons[] = {{128, 64}, {32, 32}};
    const mw_ui_title_button_size fractional_buttons[] = {{67, 53}, {91, 64}};
    mw_ui_title_button_rect rectangles[2];

    assert(mw_ui_title_layout(buttons, 2, 480, 272, rectangles));
    assert(fabsf(rectangles[0].x - 176.0f) < 1.0e-6f);
    assert(fabsf(rectangles[0].y - 152.0f) < 1.0e-6f);
    assert(fabsf(rectangles[0].width - 128.0f) < 1.0e-6f);
    assert(fabsf(rectangles[0].height - 48.0f) < 1.0e-6f);
    assert(rectangles[0].source_height == 48);
    assert(fabsf(rectangles[1].x - 208.0f) < 1.0e-6f);
    assert(fabsf(rectangles[1].y - 200.0f) < 1.0e-6f);
    assert(fabsf(rectangles[1].width - 64.0f) < 1.0e-6f);
    assert(fabsf(rectangles[1].height - 48.0f) < 1.0e-6f);
    assert(rectangles[1].source_height == 24);

    assert(!mw_ui_title_layout(buttons, 0, 480, 272, rectangles));
    assert(!mw_ui_title_layout(buttons, 2, 0, 272, rectangles));
    assert(!mw_ui_title_layout(NULL, 2, 480, 272, rectangles));

    assert(mw_ui_title_layout(fractional_buttons, 2, 480, 272, rectangles));
    assert(rectangles[0].x == 200.0f && rectangles[0].y == 152.0f);
    assert(rectangles[0].width == 80.0f && rectangles[0].height == 48.0f);
    assert(rectangles[0].source_height == 39);
    assert(rectangles[1].x == 195.0f && rectangles[1].y == 200.0f);
    assert(rectangles[1].width == 91.0f && rectangles[1].height == 48.0f);

    mw_ui_title_background(480, 272, &rectangles[0]);
    assert(rectangles[0].x == 58.0f && rectangles[0].y == 0.0f);
    assert(rectangles[0].width == 364.0f && rectangles[0].height == 272.0f);
    return 0;
}
