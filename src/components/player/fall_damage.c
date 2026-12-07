#include "components/player/fall_damage.h"

#include <math.h>

float mw_player_fall_damage(float height, int acrobatics, float jump)
{
    float excess;
    if (!isfinite(height) || !isfinite(jump) || height < 400.0f)
        return 0.0f;
    if (acrobatics < 0) acrobatics = 0;
    if (acrobatics > 100) acrobatics = 100;
    if (jump < 0.0f) jump = 0.0f;
    excess = height - 400.0f - 1.5f * (float)acrobatics - jump;
    if (excess < 0.0f) excess = 0.0f;
    return 0.07f * excess
        * (0.5f + 0.015f * (100.0f - (float)acrobatics));
}
