#ifndef MWPSP_MAGIC_ACTIVE_H
#define MWPSP_MAGIC_ACTIVE_H

#include <stdint.h>

#include "components/magic/effects.h"

/*
 * Bounded timed-effect state for the player magic slice.
 *
 * OpenMW stores active spells in CreatureStats and applies each effect through
 * its own handler. This module covers only timed restore/damage effects from
 * mw_magic_effects.h. It does not yet model resistance, reflection, area
 * effects, spell stacking, or dispel.
 */

#define MW_MAGIC_ACTIVE_LIMIT 16

typedef struct mw_magic_active_effect {
    int kind;
    int32_t magnitude;
    float remaining_seconds;
    float tick_accumulator;
} mw_magic_active_effect;

typedef struct mw_magic_active_list {
    uint32_t count;
    mw_magic_active_effect effects[MW_MAGIC_ACTIVE_LIMIT];
} mw_magic_active_list;

void mw_magic_active_clear(mw_magic_active_list *list);

/* Add one timed effect. Returns 0 on invalid input or when the list is full. */
int mw_magic_active_add(mw_magic_active_list *list, int kind,
                        int32_t magnitude, float duration_seconds);

/* Advance all effects and apply whole one-second ticks. Returns the number of
   effect ticks applied. Expired effects are removed. */
int mw_magic_active_advance(mw_magic_active_list *list, mw_player_stats *stats,
                            float seconds);

#endif
