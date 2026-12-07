#ifndef MWPSP_MAGIC_EFFECTS_H
#define MWPSP_MAGIC_EFFECTS_H

#include <stdint.h>

#include "components/player/stats.h"

/*
 * Bounded instant-effect application for the player magic slice.
 *
 * OpenMW applies magic through ActiveSpells and per-effect handlers. This
 * module intentionally covers only effects whose result is an immediate
 * change to the player's dynamic stats. Timed, linked, area, resistance, and
 * world effects remain unimplemented and must not be reported as supported.
 */

enum mw_magic_effect_kind {
    MW_MAGIC_EFFECT_UNSUPPORTED = 0,
    MW_MAGIC_EFFECT_RESTORE_HEALTH,
    MW_MAGIC_EFFECT_RESTORE_MAGICKA,
    MW_MAGIC_EFFECT_RESTORE_FATIGUE,
    MW_MAGIC_EFFECT_DAMAGE_HEALTH,
    MW_MAGIC_EFFECT_DAMAGE_MAGICKA,
    MW_MAGIC_EFFECT_DAMAGE_FATIGUE
};

enum mw_magic_apply_result {
    MW_MAGIC_APPLY_UNSUPPORTED = 0,
    MW_MAGIC_APPLY_OK = 1,
    MW_MAGIC_APPLY_NO_EFFECT = 2
};

/* Map an OpenMW effect RefId string to the supported instant subset. */
int mw_magic_effect_kind_from_id(const char *effect_id);

/* Apply one instant effect magnitude to the player's dynamic stats. */
int mw_magic_apply_instant(mw_player_stats *stats, int kind, int32_t magnitude);

/* Roll an ENAM magnitude range the way OpenMW does for a cast effect. */
int32_t mw_magic_roll_magnitude(int32_t minimum, int32_t maximum,
                                uint32_t roll);

#endif
