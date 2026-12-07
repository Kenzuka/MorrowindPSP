#include "components/magic/active.h"

#include <math.h>
#include <string.h>

void mw_magic_active_clear(mw_magic_active_list *list)
{
    if (list != NULL)
        memset(list, 0, sizeof(*list));
}

int mw_magic_active_add(mw_magic_active_list *list, int kind,
                        int32_t magnitude, float duration_seconds)
{
    mw_magic_active_effect *effect;
    if (list == NULL || list->count >= MW_MAGIC_ACTIVE_LIMIT
        || magnitude <= 0 || !isfinite(duration_seconds)
        || duration_seconds <= 0.0f
        || kind < MW_MAGIC_EFFECT_RESTORE_HEALTH
        || kind > MW_MAGIC_EFFECT_DAMAGE_FATIGUE)
        return 0;
    effect = &list->effects[list->count++];
    memset(effect, 0, sizeof(*effect));
    effect->kind = kind;
    effect->magnitude = magnitude;
    effect->remaining_seconds = duration_seconds;
    return 1;
}

int mw_magic_active_advance(mw_magic_active_list *list, mw_player_stats *stats,
                            float seconds)
{
    uint32_t i, output = 0;
    int applied = 0;
    if (list == NULL || stats == NULL || !isfinite(seconds) || seconds <= 0.0f)
        return 0;

    for (i = 0; i < list->count; ) {
        mw_magic_active_effect *effect = &list->effects[i];
        float consumed = seconds;

        if (consumed > effect->remaining_seconds)
            consumed = effect->remaining_seconds;
        effect->remaining_seconds -= consumed;
        effect->tick_accumulator += consumed;

        while (effect->tick_accumulator >= 1.0f) {
            effect->tick_accumulator -= 1.0f;
            if (mw_magic_apply_instant(stats, effect->kind,
                    effect->magnitude) == MW_MAGIC_APPLY_OK) {
                applied = 1;
                ++output;
            }
        }

        if (effect->remaining_seconds <= 0.0f) {
            memmove(&list->effects[i], &list->effects[i + 1],
                    (list->count - i - 1) * sizeof(list->effects[0]));
            --list->count;
        } else {
            ++i;
        }
    }
    return applied ? output : 0;
}
