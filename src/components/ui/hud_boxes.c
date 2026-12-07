#include "components/ui/hud_boxes.h"
#include <stddef.h>

#define OPENMW_WIDTH 480.0f
#define OPENMW_HEIGHT 272.0f

static mw_hud_rect convert(float x, float bottom, float width, float height,
                           int screen_width, int screen_height)
{
    mw_hud_rect rect;
    float scale_x = (float)screen_width / OPENMW_WIDTH;
    float scale_y = (float)screen_height / OPENMW_HEIGHT;
    rect.x = x * scale_x;
    rect.y = ((OPENMW_HEIGHT - bottom - height) * scale_y);
    rect.width = width * scale_x;
    rect.height = height * scale_y;
    return rect;
}

void mw_hud_calculate_weapon_spell_layout(mw_hud_weapon_spell_layout *layout,
                                int screen_width, int screen_height)
{
    if (layout == NULL || screen_width <= 0 || screen_height <= 0)
        return;
    layout->weapon_box = convert(81.0f, 147.0f, 36.0f, 41.0f,
                                 screen_width, screen_height);
    layout->spell_box = convert(121.0f, 147.0f, 36.0f, 41.0f,
                                screen_width, screen_height);
    layout->name_box = convert(14.0f, 117.0f, 270.0f, 24.0f,
                               screen_width, screen_height);
}
