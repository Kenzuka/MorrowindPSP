#include "components/items/armor.h"

#include <math.h>

static const float base_weight[MW_ARMOR_TYPE_COUNT] = {
    5.0f, 30.0f, 10.0f, 10.0f, 15.0f, 20.0f,
    5.0f, 5.0f, 15.0f, 5.0f, 5.0f
};
static const float slot_weight[MW_ARMOR_SLOT_COUNT] = {
    0.1f, 0.3f, 0.1f, 0.1f, 0.1f, 0.1f, 0.05f, 0.05f, 0.1f
};
static const int32_t armor_slot[MW_ARMOR_TYPE_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 6, 7
};

int32_t mw_armor_skill_for_weight(int32_t type, float weight)
{
    if (type < 0 || type >= MW_ARMOR_TYPE_COUNT || !isfinite(weight) || weight < 0.0f)
        return -1;
    if (weight <= base_weight[type] * 0.6f + 0.0005f) return 21;
    if (weight <= base_weight[type] * 0.9f + 0.0005f) return 2;
    return 3;
}

int32_t mw_armor_slot_for_type(int32_t type)
{
    if (type < 0 || type >= MW_ARMOR_TYPE_COUNT)
        return -1;
    return armor_slot[type];
}

float mw_armor_rating(const mw_armor_piece *pieces, uint32_t piece_count,
                      float light_skill, float medium_skill,
                      float heavy_skill, float unarmored_skill)
{
    float slots[MW_ARMOR_SLOT_COUNT] = {0};
    float rating = 0.0f;
    float unarmored;
    uint32_t i;
    if ((!pieces && piece_count != 0) || piece_count > 64) return 0.0f;
    if (!isfinite(light_skill)) light_skill = 0.0f;
    if (!isfinite(medium_skill)) medium_skill = 0.0f;
    if (!isfinite(heavy_skill)) heavy_skill = 0.0f;
    if (!isfinite(unarmored_skill)) unarmored_skill = 0.0f;
    unarmored = (0.1f * unarmored_skill) * (0.065f * unarmored_skill);
    for (i = 0; i < MW_ARMOR_SLOT_COUNT; ++i) slots[i] = unarmored;
    for (i = 0; i < piece_count; ++i) {
        const mw_armor_piece *piece = &pieces[i];
        int32_t skill;
        float factor, current;
        int32_t slot;
        if (piece->type < 0 || piece->type >= MW_ARMOR_TYPE_COUNT
            || piece->rating <= 0 || !isfinite(piece->weight) || piece->weight < 0.0f)
            continue;
        slot = armor_slot[piece->type];
        skill = mw_armor_skill_for_weight(piece->type, piece->weight);
        factor = skill == 21 ? light_skill : skill == 2 ? medium_skill : heavy_skill;
        current = piece->weight == 0.0f ? (float)piece->rating
            : (float)piece->rating * factor / 30.0f;
        if (current > slots[slot]) slots[slot] = current;
    }
    for (i = 0; i < MW_ARMOR_SLOT_COUNT; ++i) rating += slots[i] * slot_weight[i];
    return rating;
}

float mw_armor_damage_multiplier(float rating, float minimum_multiplier)
{
    float multiplier;
    if (!isfinite(rating) || rating < 0.0f) rating = 0.0f;
    if (!isfinite(minimum_multiplier)) minimum_multiplier = 0.1f;
    if (minimum_multiplier < 0.0f) minimum_multiplier = 0.0f;
    if (minimum_multiplier > 1.0f) minimum_multiplier = 1.0f;
    multiplier = 1.0f - rating / 100.0f;
    return multiplier < minimum_multiplier ? minimum_multiplier : multiplier;
}
