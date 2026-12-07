#include "components/player/stats.h"

#include "components/player/ply1.h"

#include <math.h>
#include <limits.h>
#include <string.h>

static void apply_fatigue_delta(mw_player_stats *stats, float delta,
                                float *fractional_points)
{
    float total;
    int32_t whole_points;
    int64_t updated;
    if (!stats || !fractional_points || !isfinite(delta))
        return;
    total = delta + *fractional_points;
    if (!isfinite(total))
        return;
    if (total >= ((float)stats->fatigue_max - (float)stats->fatigue)
        && delta > 0.0f) {
        stats->fatigue = stats->fatigue_max;
        *fractional_points = 0.0f;
        return;
    }
    if (total > 2147483000.0f) {
        stats->fatigue = INT32_MAX;
        *fractional_points = 0.0f;
        return;
    }
    if (total < -2147483000.0f) {
        stats->fatigue = INT32_MIN;
        *fractional_points = 0.0f;
        return;
    }
    whole_points = (int32_t)total;
    *fractional_points = total - (float)whole_points;
    updated = (int64_t)stats->fatigue + whole_points;
    if (updated > stats->fatigue_max && delta > 0.0f) {
        stats->fatigue = stats->fatigue_max;
        *fractional_points = 0.0f;
    } else if (updated > INT32_MAX) {
        stats->fatigue = INT32_MAX;
        *fractional_points = 0.0f;
    } else if (updated < INT32_MIN) {
        stats->fatigue = INT32_MIN;
        *fractional_points = 0.0f;
    } else {
        stats->fatigue = (int32_t)updated;
    }
}

int mw_player_stats_create(mw_player_stats *stats, const mw_ply1_file *data,
                           uint32_t race_index, uint32_t class_index,
                           int32_t sex, float base_magicka_multiplier)
{
    mw_ply1_race race;
    mw_ply1_class class_data;
    uint32_t i;
    int specialization;
    if (!stats || !data || sex < 0 || sex > 1 || !isfinite(base_magicka_multiplier)
        || base_magicka_multiplier < 0.0f
        || mw_ply1_read_race(data, race_index, &race) != MW_PLY1_OK
        || mw_ply1_read_class(data, class_index, &class_data) != MW_PLY1_OK
        || !(race.flags & 1) || !(class_data.flags & 1))
        return 0;
    memset(stats, 0, sizeof(*stats));
    stats->race_index = race_index;
    stats->class_index = class_index;
    stats->sex = sex;
    stats->level = 1;
    for (i = 0; i < MW_PLAYER_ATTRIBUTE_COUNT; ++i)
        stats->attributes[i] = race.attributes[i * 2 + (uint32_t)sex];
    for (i = 0; i < 2; ++i) {
        int32_t attribute = class_data.values[i];
        if (attribute >= 0 && attribute < MW_PLAYER_ATTRIBUTE_COUNT)
            stats->attributes[attribute] += 10;
    }
    specialization = class_data.values[2];
    for (i = 0; i < MW_PLAYER_SKILL_COUNT; ++i) {
        mw_ply1_skill skill;
        int32_t value = 5;
        uint32_t bonus;
        if (mw_ply1_read_skill(data, i, &skill) != MW_PLY1_OK)
            return 0;
        for (bonus = 0; bonus < 7; ++bonus)
            if (race.skill_bonuses[bonus * 2] == (int32_t)i)
                value += race.skill_bonuses[bonus * 2 + 1];
        if (skill.specialization == specialization)
            value += 5;
        for (bonus = 0; bonus < 5; ++bonus) {
            if (class_data.values[4 + bonus * 2] == (int32_t)i)
                value += 25;
            else if (class_data.values[3 + bonus * 2] == (int32_t)i)
                value += 10;
        }
        stats->skills[i] = value > 100 ? 100 : value;
    }
    stats->health_max = (stats->attributes[0] + stats->attributes[5]) / 2;
    stats->magicka_max = (int32_t)(stats->attributes[1] * base_magicka_multiplier);
    stats->fatigue_max = stats->attributes[0] + stats->attributes[2]
        + stats->attributes[3] + stats->attributes[5];
    stats->health = stats->health_max;
    stats->magicka = stats->magicka_max;
    stats->fatigue = stats->fatigue_max;
    return 1;
}

void mw_player_stats_restore_fatigue(mw_player_stats *stats, float duration_seconds,
                                     float return_base, float return_mult,
                                     float *fractional_points)
{
    float rate;
    if (!stats || !fractional_points || !isfinite(duration_seconds)
        || !isfinite(return_base) || !isfinite(return_mult)
        || duration_seconds <= 0.0f || stats->fatigue_max <= 0
        || stats->fatigue >= stats->fatigue_max) {
        if (fractional_points)
            *fractional_points = 0.0f;
        return;
    }
    if (!isfinite(*fractional_points) || *fractional_points <= -1.0f
        || *fractional_points >= 1.0f)
        *fractional_points = 0.0f;
    rate = return_base + return_mult * (float)stats->attributes[5];
    if (!isfinite(rate) || rate <= 0.0f)
        return;
    apply_fatigue_delta(stats, duration_seconds * rate, fractional_points);
}

float mw_player_stats_movement_speed(const mw_player_stats *stats, int running,
                                     float min_walk_speed, float max_walk_speed,
                                     float base_run_multiplier,
                                     float athletics_run_bonus,
                                     float normalized_encumbrance,
                                     float encumbered_move_effect)
{
    float walk_speed;
    float speed;
    float athletics;
    if (!stats || !isfinite(min_walk_speed) || !isfinite(max_walk_speed)
        || !isfinite(base_run_multiplier) || !isfinite(athletics_run_bonus)
        || !isfinite(normalized_encumbrance) || !isfinite(encumbered_move_effect)
        || min_walk_speed < 0.0f || max_walk_speed < min_walk_speed
        || base_run_multiplier < 0.0f)
        return 0.0f;
    speed = (float)stats->attributes[4];
    athletics = (float)stats->skills[8];
    if (normalized_encumbrance < 0.0f)
        normalized_encumbrance = 0.0f;
    if (normalized_encumbrance > 1.0f)
        return 0.0f;
    walk_speed = min_walk_speed + 0.01f * speed * (max_walk_speed - min_walk_speed);
    walk_speed *= 1.0f - encumbered_move_effect * normalized_encumbrance;
    if (walk_speed < 0.0f)
        walk_speed = 0.0f;
    if (running)
        walk_speed *= base_run_multiplier + 0.01f * athletics * athletics_run_bonus;
    return isfinite(walk_speed) && walk_speed > 0.0f ? walk_speed : 0.0f;
}

float mw_player_stats_jump_speed(const mw_player_stats *stats,
                                 float normalized_encumbrance, int running,
                                 float jump_effect, float fatigue_term,
                                 float acrobatics_base, float acro_multiplier,
                                 float encumbrance_base,
                                 float encumbrance_multiplier,
                                 float run_multiplier)
{
    float acrobatics, over_fifty, value, load_term;
    if (!stats || !isfinite(normalized_encumbrance)
        || !isfinite(jump_effect) || !isfinite(fatigue_term)
        || !isfinite(acrobatics_base) || !isfinite(acro_multiplier)
        || !isfinite(encumbrance_base) || !isfinite(encumbrance_multiplier)
        || !isfinite(run_multiplier) || normalized_encumbrance > 1.0f
        || fatigue_term < 0.0f || acro_multiplier < 0.0f
        || encumbrance_multiplier < 0.0f || run_multiplier < 0.0f)
        return 0.0f;
    if (normalized_encumbrance < 0.0f) normalized_encumbrance = 0.0f;
    if (jump_effect < 0.0f) jump_effect = 0.0f;
    acrobatics = (float)stats->skills[20];
    if (acrobatics < 0.0f) acrobatics = 0.0f;
    if (acrobatics > 100.0f) acrobatics = 100.0f;
    over_fifty = fmaxf(0.0f, acrobatics - 50.0f);
    if (acrobatics > 50.0f) acrobatics = 50.0f;
    value = acrobatics_base + powf(acrobatics / 15.0f, acro_multiplier)
        + 3.0f * over_fifty * acro_multiplier + 64.0f * jump_effect;
    load_term = encumbrance_base
        + encumbrance_multiplier * (1.0f - normalized_encumbrance);
    value *= load_term;
    if (running) value *= run_multiplier;
    value *= fatigue_term;
    value = (value + 8.96f * 69.99125f) / 3.0f;
    return isfinite(value) && value > 0.0f ? value : 0.0f;
}

float mw_player_stats_jump_air_control(const mw_player_stats *stats,
                                       float base, float multiplier)
{
    float acrobatics = stats != NULL ? (float)stats->skills[20] : 0.0f;
    float control = base + multiplier * acrobatics / 100.0f;
    if (!isfinite(control) || control < 0.0f)
        return 0.0f;
    if (control > 1.0f)
        return 1.0f;
    return control;
}

float mw_player_stats_normalized_encumbrance(const mw_player_stats *stats,
                                              float carried_weight,
                                              float strength_multiplier)
{
    float capacity;
    if (!stats || !isfinite(carried_weight) || carried_weight < 0.0f
        || !isfinite(strength_multiplier) || strength_multiplier <= 0.0f)
        return 0.0f;
    capacity = (float)stats->attributes[0] * strength_multiplier;
    if (capacity <= 0.0f)
        return carried_weight > 0.0f ? 2.0f : 0.0f;
    return carried_weight / capacity;
}

int mw_player_stats_use_skill(mw_player_stats *stats, const mw_ply1_file *data,
                              uint32_t skill_index, uint32_t use_type,
                              float scale)
{
    mw_ply1_skill skill;
    mw_ply1_class class_data;
    float type_factor, specialization_factor = 1.0f;
    float gain, requirement;
    int is_major = 0, is_minor = 0;
    uint32_t i;
    int gained = 0;
    if (!stats || !data || skill_index >= MW_PLAYER_SKILL_COUNT || use_type >= 4
        || !isfinite(scale) || scale <= 0.0f || stats->skills[skill_index] >= 100
        || mw_ply1_read_skill(data, skill_index, &skill) != MW_PLY1_OK
        || mw_ply1_read_class(data, stats->class_index, &class_data) != MW_PLY1_OK)
        return 0;
    for (i = 0; i < 5; ++i) {
        is_minor |= class_data.values[3 + i * 2] == (int32_t)skill_index;
        is_major |= class_data.values[4 + i * 2] == (int32_t)skill_index;
    }
    type_factor = is_major ? data->major_skill_bonus
        : (is_minor ? data->minor_skill_bonus : data->misc_skill_bonus);
    if (skill.specialization == class_data.values[2])
        specialization_factor = data->special_skill_bonus;
    requirement = (1.0f + (float)stats->skills[skill_index])
        * type_factor * specialization_factor;
    gain = skill.use_values[use_type] * scale;
    if (!isfinite(gain) || gain <= 0.0f || !isfinite(requirement) || requirement <= 0.0f)
        return 0;
    if (!isfinite(stats->skill_progress[skill_index])
        || stats->skill_progress[skill_index] < 0.0f)
        stats->skill_progress[skill_index] = 0.0f;
    stats->skill_progress[skill_index] += gain;
    while (stats->skills[skill_index] < 100
           && stats->skill_progress[skill_index] >= requirement) {
        int32_t attribute_mult = is_major ? data->levelup_major_attribute_mult
            : (is_minor ? data->levelup_minor_attribute_mult
                        : data->levelup_misc_attribute_mult);
        stats->skill_progress[skill_index] -= requirement;
        stats->skills[skill_index]++;
        gained++;
        if (is_major && data->levelup_major_mult <= INT_MAX - stats->level_progress)
            stats->level_progress += data->levelup_major_mult;
        else if (is_minor && data->levelup_minor_mult <= INT_MAX - stats->level_progress)
            stats->level_progress += data->levelup_minor_mult;
        if (skill.governing_attribute >= 0
            && skill.governing_attribute < MW_PLAYER_ATTRIBUTE_COUNT
            && attribute_mult <= INT_MAX
                - stats->skill_increases_for_attribute[skill.governing_attribute])
            stats->skill_increases_for_attribute[skill.governing_attribute] += attribute_mult;
        requirement = (1.0f + (float)stats->skills[skill_index])
            * type_factor * specialization_factor;
    }
    return gained;
}

int mw_player_stats_can_level_up(const mw_player_stats *stats,
                                 const mw_ply1_file *data)
{
    return stats && data && data->levelup_total > 0
        && stats->level_progress >= data->levelup_total;
}

int mw_player_stats_levelup_attribute_multiplier(
    const mw_player_stats *stats, const mw_ply1_file *data,
    uint32_t attribute_index)
{
    int32_t increases;
    if (!stats || !data || attribute_index >= MW_PLAYER_ATTRIBUTE_COUNT)
        return 0;
    increases = stats->skill_increases_for_attribute[attribute_index];
    if (increases <= 0)
        return 1;
    if (increases > 10)
        increases = 10;
    return data->levelup_attribute_multipliers[increases - 1];
}

int mw_player_stats_level_up(mw_player_stats *stats, const mw_ply1_file *data,
                             const uint32_t attribute_choices[3])
{
    int32_t health_gain;
    uint32_t i, j;
    if (!mw_player_stats_can_level_up(stats, data) || !attribute_choices
        || stats->level >= 10000 || !isfinite(stats->level_health_fraction)
        || stats->level_health_fraction < 0.0f || stats->level_health_fraction >= 1.0f)
        return 0;
    for (i = 0; i < 3; ++i) {
        if (attribute_choices[i] >= MW_PLAYER_ATTRIBUTE_COUNT
            || stats->attributes[attribute_choices[i]] >= 100)
            return 0;
        for (j = 0; j < i; ++j)
            if (attribute_choices[i] == attribute_choices[j])
                return 0;
    }
    for (i = 0; i < 3; ++i) {
        uint32_t attribute = attribute_choices[i];
        int multiplier = mw_player_stats_levelup_attribute_multiplier(
            stats, data, attribute);
        stats->attributes[attribute] += multiplier;
        if (stats->attributes[attribute] > 100)
            stats->attributes[attribute] = 100;
    }
    {
        float health_gain_total = (float)stats->attributes[5]
            * data->levelup_health_end_mult + stats->level_health_fraction;
        if (!isfinite(health_gain_total) || health_gain_total > (float)INT_MAX)
            return 0;
        health_gain = (int32_t)health_gain_total;
        stats->level_health_fraction = health_gain_total - (float)health_gain;
    }
    if (health_gain < 0)
        health_gain = 0;
    stats->health_max += health_gain;
    stats->health += health_gain;
    if (stats->health > stats->health_max)
        stats->health = stats->health_max;
    stats->level_progress -= data->levelup_total;
    if (stats->level_progress < 0)
        stats->level_progress = 0;
    memset(stats->skill_increases_for_attribute, 0,
           sizeof(stats->skill_increases_for_attribute));
    stats->level++;
    return 1;
}

static void restore_rest_stat(int32_t *value, int32_t maximum, float amount,
                              float *fraction)
{
    float total;
    int32_t whole;
    if (!value || !fraction)
        return;
    if (*value >= maximum) {
        *value = maximum;
        *fraction = 0.0f;
        return;
    }
    if (!isfinite(*fraction) || *fraction < 0.0f || *fraction >= 1.0f)
        *fraction = 0.0f;
    total = amount + *fraction;
    if (!isfinite(total) || total <= 0.0f)
        return;
    if (total >= (float)(maximum - *value)) {
        *value = maximum;
        *fraction = 0.0f;
        return;
    }
    whole = (int32_t)total;
    *value += whole;
    *fraction = total - (float)whole;
}

int mw_player_stats_rest(mw_player_stats *stats, const mw_ply1_file *data,
                         float hours, float normalized_encumbrance)
{
    float health_gain, magicka_gain, fatigue_gain, load;
    if (!stats || !data || !isfinite(hours) || hours <= 0.0f || hours > 24.0f
        || !isfinite(normalized_encumbrance) || !isfinite(data->rest_magic_mult)
        || !isfinite(data->end_fatigue_mult) || stats->attributes[5] < 0
        || stats->attributes[1] < 0)
        return 0;
    load = normalized_encumbrance;
    if (load < 0.0f) load = 0.0f;
    if (load > 1.0f) load = 1.0f;
    health_gain = 0.1f * (float)stats->attributes[5] * hours;
    magicka_gain = data->rest_magic_mult * (float)stats->attributes[1] * hours;
    fatigue_gain = 3600.0f * hours
        * (data->fatigue_return_base + data->fatigue_return_mult * (1.0f - load))
        * data->end_fatigue_mult * (float)stats->attributes[5];
    if (!isfinite(health_gain) || !isfinite(magicka_gain) || !isfinite(fatigue_gain)
        || health_gain < 0.0f || magicka_gain < 0.0f || fatigue_gain < 0.0f)
        return 0;
    restore_rest_stat(&stats->health, stats->health_max, health_gain,
                      &stats->rest_health_fraction);
    restore_rest_stat(&stats->magicka, stats->magicka_max, magicka_gain,
                      &stats->rest_magicka_fraction);
    restore_rest_stat(&stats->fatigue, stats->fatigue_max, fatigue_gain,
                      &stats->rest_fatigue_fraction);
    return 1;
}

void mw_player_stats_apply_movement_fatigue(mw_player_stats *stats,
                                            float duration_seconds,
                                            float movement_factor,
                                            float normalized_encumbrance,
                                            float fatigue_base,
                                            float fatigue_mult,
                                            float *fractional_points)
{
    float loss;
    if (!stats || !fractional_points
        || !isfinite(duration_seconds) || duration_seconds <= 0.0f
        || !isfinite(movement_factor) || movement_factor <= 0.0f
        || !isfinite(normalized_encumbrance) || !isfinite(fatigue_base)
        || !isfinite(fatigue_mult))
        return;
    if (!isfinite(*fractional_points) || *fractional_points <= -1.0f
        || *fractional_points >= 1.0f)
        *fractional_points = 0.0f;
    if (normalized_encumbrance < 0.0f)
        normalized_encumbrance = 0.0f;
    if (normalized_encumbrance > 1.0f)
        return;
    loss = fatigue_base + normalized_encumbrance * fatigue_mult;
    if (loss <= 0.0f)
        return;
    apply_fatigue_delta(stats, -loss * duration_seconds * movement_factor,
                        fractional_points);
}

void mw_player_stats_apply_run_fatigue(mw_player_stats *stats, int running,
                                       float duration_seconds, float movement_factor,
                                       float normalized_encumbrance,
                                       float fatigue_run_base, float fatigue_run_mult,
                                       float *fractional_points)
{
    if (running)
        mw_player_stats_apply_movement_fatigue(stats, duration_seconds,
            movement_factor, normalized_encumbrance, fatigue_run_base,
            fatigue_run_mult, fractional_points);
}

void mw_player_stats_apply_fatigue_cost(mw_player_stats *stats,
                                        float fatigue_base, float fatigue_mult,
                                        float normalized_encumbrance,
                                        float *fractional_points)
{
    float cost;
    if (!stats || !fractional_points || !isfinite(fatigue_base)
        || !isfinite(fatigue_mult) || !isfinite(normalized_encumbrance))
        return;
    if (!isfinite(*fractional_points) || *fractional_points <= -1.0f
        || *fractional_points >= 1.0f)
        *fractional_points = 0.0f;
    if (normalized_encumbrance < 0.0f)
        normalized_encumbrance = 0.0f;
    if (normalized_encumbrance > 1.0f)
        normalized_encumbrance = 1.0f;
    cost = fatigue_base + normalized_encumbrance * fatigue_mult;
    apply_fatigue_delta(stats, -cost, fractional_points);
}
