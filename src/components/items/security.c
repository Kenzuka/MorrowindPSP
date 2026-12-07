#include "components/items/security.h"

#include <math.h>

static int finite_float(float value)
{
    return isfinite(value) != 0;
}

float mw_security_pick_lock_chance(float agility, float luck,
                                   float security_skill,
                                   float fatigue_term, float pick_quality,
                                   int32_t lock_strength,
                                   float pick_lock_mult)
{
    float x;

    if (!finite_float(agility) || !finite_float(luck)
        || !finite_float(security_skill) || !finite_float(fatigue_term)
        || !finite_float(pick_quality) || !finite_float(pick_lock_mult)
        || pick_quality <= 0.0f || fatigue_term <= 0.0f
        || lock_strength <= 0) {
        return 0.0f;
    }

    x = (0.2f * agility + 0.1f * luck + security_skill)
        * pick_quality * fatigue_term;
    x += pick_lock_mult * (float)lock_strength;
    return x > 0.0f ? x : 0.0f;
}

float mw_security_disarm_trap_chance(float agility, float luck,
                                     float security_skill,
                                     float fatigue_term, float probe_quality,
                                     int32_t trap_spell_points,
                                     float trap_cost_mult)
{
    float x;
    float base;

    if (!finite_float(agility) || !finite_float(luck)
        || !finite_float(security_skill) || !finite_float(fatigue_term)
        || !finite_float(probe_quality) || !finite_float(trap_cost_mult)
        || probe_quality <= 0.0f || fatigue_term <= 0.0f) {
        return 0.0f;
    }

    base = 0.2f * agility + 0.1f * luck + security_skill;
    base += trap_cost_mult * (float)trap_spell_points;
    x = base * probe_quality * fatigue_term;
    return x > 0.0f ? x : 0.0f;
}

int32_t mw_security_remaining_uses(int32_t uses)
{
    if (uses <= 0) return 0;
    return uses - 1;
}
