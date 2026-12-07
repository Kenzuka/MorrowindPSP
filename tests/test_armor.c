#include "components/items/armor.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    mw_armor_piece pieces[] = {
        {1, 30, 25.0f}, /* medium cuirass */
        {9, 20, 4.0f},  /* left bracer shares left gauntlet slot */
        {6, 10, 4.0f}
    };
    assert(mw_armor_skill_for_weight(1, 18.0f) == 21);
    assert(mw_armor_skill_for_weight(1, 25.0f) == 2);
    assert(mw_armor_skill_for_weight(1, 28.0f) == 3);
    assert(mw_armor_skill_for_weight(11, 1.0f) == -1);
    assert(mw_armor_slot_for_type(6) == 6);
    assert(mw_armor_slot_for_type(9) == 6);
    assert(mw_armor_slot_for_type(7) == 7);
    assert(mw_armor_slot_for_type(10) == 7);
    assert(mw_armor_slot_for_type(11) == -1);
    /* Cuirass contributes 50*0.3; duplicate arm slot contributes 33.33*0.05. */
    assert(fabsf(mw_armor_rating(pieces, 3, 50, 50, 50, 0) - 16.6667f) < 0.001f);
    assert(fabsf(mw_armor_rating(NULL, 0, 0, 0, 0, 100) - 65.0f) < 0.0001f);
    assert(fabsf(mw_armor_damage_multiplier(30, 0.1f) - 0.7f) < 0.0001f);
    assert(fabsf(mw_armor_damage_multiplier(150, 0.1f) - 0.1f) < 0.0001f);
    puts("armor rating rules: ok");
    return 0;
}
