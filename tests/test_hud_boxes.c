#include "components/ui/hud_boxes.h"

#include <assert.h>
#include <math.h>

static int equal(float a, float b)
{
    return fabsf(a - b) < 0.001f;
}

int main(void)
{
    mw_hud_weapon_spell_layout layout;
    mw_hud_calculate_weapon_spell_layout(&layout, 480, 272);
    assert(equal(layout.weapon_box.x, 81.0f));
    assert(equal(layout.weapon_box.y, 84.0f));
    assert(equal(layout.weapon_box.width, 36.0f));
    assert(equal(layout.weapon_box.height, 41.0f));
    assert(equal(layout.spell_box.x, 121.0f));
    assert(equal(layout.spell_box.y, 84.0f));
    assert(equal(layout.name_box.x, 14.0f));
    assert(equal(layout.name_box.y, 131.0f));
    assert(equal(layout.name_box.width, 270.0f));
    assert(equal(layout.name_box.height, 24.0f));

    mw_hud_calculate_weapon_spell_layout(&layout, 960, 544);
    assert(equal(layout.weapon_box.x, 162.0f));
    assert(equal(layout.weapon_box.y, 168.0f));
    assert(equal(layout.weapon_box.width, 72.0f));
    assert(equal(layout.spell_box.x, 242.0f));
    return 0;
}
