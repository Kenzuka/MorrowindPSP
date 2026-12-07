#include "components/magic/spell.h"

#include <float.h>
#include <math.h>
#include <stddef.h>

static int effect_has_flag(const mw_magic_effect_info *info, uint32_t flag)
{
    return info != NULL && (info->flags & flag) != 0;
}

float mw_magic_effect_cost(const mw_magic_effect *effect,
                           const mw_magic_effect_info *info,
                           int method, float effect_cost_mult,
                           float alchemy_mod)
{
    int has_magnitude, has_duration, applied_once;
    int minimum_magnitude, maximum_magnitude, duration;
    int duration_offset = 0, minimum_area = 0;
    float cost_mult, value;

    if (effect == NULL || info == NULL
        || !isfinite(info->base_cost) || !isfinite(effect_cost_mult)
        || !isfinite(alchemy_mod)
        || method < MW_MAGIC_COST_GAME_SPELL
        || method > MW_MAGIC_COST_GAME_POTION)
        return 0.0f;

    has_magnitude = !effect_has_flag(info, MW_MAGIC_EFFECT_NO_MAGNITUDE);
    has_duration = !effect_has_flag(info, MW_MAGIC_EFFECT_NO_DURATION);
    applied_once = effect_has_flag(info, MW_MAGIC_EFFECT_APPLIED_ONCE);

    minimum_magnitude = has_magnitude ? effect->magnitude_min : 1;
    maximum_magnitude = has_magnitude ? effect->magnitude_max : 1;
    if (method == MW_MAGIC_COST_PLAYER_SPELL
        || method == MW_MAGIC_COST_GAME_SPELL) {
        if (minimum_magnitude < 1) minimum_magnitude = 1;
        if (maximum_magnitude < 1) maximum_magnitude = 1;
    }

    duration = has_duration ? effect->duration : 1;
    if (!applied_once && duration < 1) duration = 1;

    cost_mult = effect_cost_mult;
    if (method == MW_MAGIC_COST_PLAYER_SPELL) {
        duration_offset = 1;
        minimum_area = 1;
    } else if (method == MW_MAGIC_COST_GAME_POTION) {
        minimum_area = 1;
        cost_mult = alchemy_mod;
    }

    value = 0.5f * (float)(minimum_magnitude + maximum_magnitude);
    value *= 0.1f * info->base_cost;
    value *= (float)(duration_offset + duration);
    value += 0.05f * (float)(minimum_area > effect->area
                                 ? minimum_area : effect->area)
        * info->base_cost;
    value *= cost_mult;
    return isfinite(value) ? value : 0.0f;
}

float mw_magic_total_cost(const mw_magic_effect_list *list, int method,
                          float effect_cost_mult, float alchemy_mod)
{
    float cost = 0.0f;
    uint32_t i;

    if (list == NULL || list->count > MW_MAGIC_MAX_EFFECTS)
        return 0.0f;
    for (i = 0; i < list->count; ++i) {
        float effect_cost = mw_magic_effect_cost(&list->effects[i],
            &list->info[i], method, effect_cost_mult, alchemy_mod);
        if (effect_cost < 0.0f) effect_cost = 0.0f;
        if (list->effects[i].range == MW_MAGIC_RANGE_TARGET)
            effect_cost *= 1.5f;
        cost += effect_cost;
    }
    return isfinite(cost) ? cost : 0.0f;
}

int mw_magic_spell_cost(uint32_t autocalc, int32_t stored_cost,
                        const mw_magic_effect_list *list,
                        float effect_cost_mult)
{
    if (!autocalc)
        return stored_cost;
    return (int)roundf(mw_magic_total_cost(list, MW_MAGIC_COST_GAME_SPELL,
                                           effect_cost_mult, 1.0f));
}

int mw_magic_enchantment_charge(uint32_t autocalc, int32_t stored_charge,
                                int32_t enchantment_type,
                                const mw_magic_effect_list *list,
                                float effect_cost_mult,
                                const int32_t charge_multipliers[4])
{
    int charge;
    if (!autocalc)
        return stored_charge;
    if (charge_multipliers == NULL || enchantment_type < 0
        || enchantment_type > MW_MAGIC_ENCHANT_CONSTANT_EFFECT)
        return stored_charge;
    charge = (int)roundf(mw_magic_total_cost(list,
        MW_MAGIC_COST_GAME_ENCHANTMENT, effect_cost_mult, 1.0f));
    return charge * charge_multipliers[enchantment_type];
}

int mw_magic_effective_enchantment_cast_cost(float cast_cost,
                                             int32_t enchant_skill)
{
    float result;
    if (!isfinite(cast_cost) || !isfinite((float)enchant_skill))
        return 1;
    result = cast_cost - (cast_cost / 100.0f) * ((float)enchant_skill - 10.0f);
    if (!isfinite(result) || result < 1.0f)
        return 1;
    return (int)result;
}

int mw_magic_enchantment_cast_cost(uint32_t autocalc, int32_t stored_cost,
                                   const mw_magic_effect_list *list,
                                   int32_t enchant_skill,
                                   float effect_cost_mult)
{
    float cast_cost = autocalc
        ? mw_magic_total_cost(list, MW_MAGIC_COST_GAME_ENCHANTMENT,
                              effect_cost_mult, 1.0f)
        : (float)stored_cost;
    return mw_magic_effective_enchantment_cast_cost(cast_cost, enchant_skill);
}

int mw_magic_potion_value(uint32_t autocalc, int32_t stored_value,
                          const mw_magic_effect_list *list,
                          float effect_cost_mult, float alchemy_mod)
{
    if (!autocalc)
        return stored_value;
    return (int)roundf(mw_magic_total_cost(list, MW_MAGIC_COST_GAME_POTION,
                                           effect_cost_mult, alchemy_mod));
}

float mw_magic_fatigue_term(float current, float maximum,
                            float fatigue_base, float fatigue_mult)
{
    float normalised;
    if (!isfinite(maximum) || floorf(maximum) == 0.0f)
        normalised = 1.0f;
    else {
        normalised = current / maximum;
        if (!isfinite(normalised) || normalised < 0.0f)
            normalised = 0.0f;
    }
    return fatigue_base - fatigue_mult * (1.0f - normalised);
}

static float school_skill_value(
    const float school_skills[MW_MAGIC_SCHOOL_COUNT], int32_t school)
{
    if (school_skills == NULL || school < 0 || school >= MW_MAGIC_SCHOOL_COUNT)
        return 0.0f;
    return school_skills[school];
}

float mw_magic_base_success_chance(const mw_magic_effect_list *list,
                                   const float school_skills[MW_MAGIC_SCHOOL_COUNT],
                                   float willpower, float luck,
                                   int32_t spell_cost,
                                   int32_t *effective_school,
                                   float effect_cost_mult)
{
    float lowest_difference = FLT_MAX;
    float lowest_skill = 0.0f;
    uint32_t i;

    if (effective_school != NULL)
        *effective_school = -1;
    if (list == NULL || list->count > MW_MAGIC_MAX_EFFECTS)
        return 0.0f;

    for (i = 0; i < list->count; ++i) {
        const mw_magic_effect *effect = &list->effects[i];
        const mw_magic_effect_info *info = &list->info[i];
        float value = (float)effect->duration;
        float skill_value, difference;

        if (!effect_has_flag(info, MW_MAGIC_EFFECT_APPLIED_ONCE)
            && value < 1.0f)
            value = 1.0f;
        value *= 0.1f * info->base_cost;
        value *= 0.5f * ((float)effect->magnitude_min
                         + (float)effect->magnitude_max);
        value += (float)effect->area * 0.05f * info->base_cost;
        if (effect->range == MW_MAGIC_RANGE_TARGET)
            value *= 1.5f;
        value *= effect_cost_mult;

        skill_value = 2.0f * school_skill_value(school_skills, info->school);
        difference = skill_value - value;
        if (difference < lowest_difference) {
            lowest_difference = difference;
            lowest_skill = skill_value;
            if (effective_school != NULL)
                *effective_school = info->school;
        }
    }

    return lowest_skill - (float)spell_cost
        + 0.2f * willpower + 0.1f * luck;
}

float mw_magic_success_chance(const mw_magic_effect_list *list,
                              const float school_skills[MW_MAGIC_SCHOOL_COUNT],
                              float willpower, float luck,
                              int32_t spell_type, uint32_t spell_flags,
                              int32_t spell_cost,
                              int power_available, int godmode, int silenced,
                              float sound_magnitude, float fatigue_term,
                              int32_t current_magicka,
                              int cap, int check_magicka,
                              int32_t *effective_school,
                              float effect_cost_mult)
{
    float base_chance, chance;

    base_chance = mw_magic_base_success_chance(list, school_skills,
        willpower, luck, spell_cost, effective_school, effect_cost_mult);

    if (spell_type == MW_MAGIC_POWER)
        return power_available ? 100.0f : 0.0f;
    if (godmode)
        return 100.0f;
    if (silenced)
        return 0.0f;
    if (spell_type != MW_MAGIC_SPELL)
        return 100.0f;
    if (check_magicka && spell_cost > 0 && current_magicka < spell_cost)
        return 0.0f;
    if ((spell_flags & MW_MAGIC_SPELL_ALWAYS) != 0)
        return 100.0f;

    chance = base_chance - sound_magnitude;
    chance *= fatigue_term;
    if (cap) {
        if (chance < 0.0f) return 0.0f;
        if (chance > 100.0f) return 100.0f;
        return chance;
    }
    return chance > 0.0f ? chance : 0.0f;
}
