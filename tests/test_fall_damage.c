#include "components/player/fall_damage.h"

#include <assert.h>
#include <math.h>

int main(void)
{
    assert(mw_player_fall_damage(399.0f, 0, 0.0f) == 0.0f);
    assert(mw_player_fall_damage(400.0f, 0, 0.0f) == 0.0f);
    assert(fabsf(mw_player_fall_damage(500.0f, 0, 0.0f) - 14.0f) < 0.001f);
    assert(mw_player_fall_damage(500.0f, 100, 0.0f) == 0.0f);
    assert(mw_player_fall_damage(500.0f, 0, 200.0f) == 0.0f);
    assert(mw_player_fall_damage(NAN, 0, 0.0f) == 0.0f);
    return 0;
}
