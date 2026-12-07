#include "components/items/use.h"

#include <limits.h>
#include <stdint.h>

static int32_t restore_value(int32_t current, int32_t maximum, int64_t amount)
{
    int64_t result;
    if (maximum < 0) maximum = 0;
    if (current < 0) current = 0;
    result = (int64_t)current + amount;
    if (result > maximum) result = maximum;
    if (result > INT_MAX) result = INT_MAX;
    return (int32_t)result;
}

int mw_item_apply_potion(mw_player_stats *stats, const mw_itm1_info *item)
{
    int applied = 0;
    int32_t i;
    if (!stats || !item || item->effect_count < 0
        || item->effect_count > MW_ITM1_EFFECT_LIMIT)
        return 0;
    for (i = 0; i < item->effect_count; ++i) {
        const mw_itm1_effect *effect = &item->effects[i];
        int64_t magnitude;
        int64_t amount;
        if (effect->magnitude_min < 0 || effect->magnitude_max < 0
            || effect->magnitude_max < effect->magnitude_min
            || effect->duration < 0)
            continue;
        if (effect->effect_id != 75 && effect->effect_id != 76
            && effect->effect_id != 77)
            continue;
        magnitude = ((int64_t)effect->magnitude_min
                     + effect->magnitude_max) / 2;
        amount = magnitude * (effect->duration > 0 ? effect->duration : 1);
        if (effect->effect_id == 75)
            stats->health = restore_value(stats->health, stats->health_max, amount);
        else if (effect->effect_id == 76)
            stats->magicka = restore_value(stats->magicka, stats->magicka_max, amount);
        else
            stats->fatigue = restore_value(stats->fatigue, stats->fatigue_max, amount);
        applied++;
    }
    return applied;
}
