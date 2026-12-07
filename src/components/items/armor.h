#ifndef MWPSP_ARMOR_H
#define MWPSP_ARMOR_H

#include <stdint.h>

#define MW_ARMOR_TYPE_COUNT 11
#define MW_ARMOR_SLOT_COUNT 9

typedef struct mw_armor_piece {
    int32_t type;
    int32_t rating;
    float weight;
} mw_armor_piece;

/* Reproduces MW3DS/OpenMW armor skill class and weighted slot rating rules. */
int32_t mw_armor_skill_for_weight(int32_t type, float weight);
/* Return the shared equipment slot used by Morrowind armor record type. */
int32_t mw_armor_slot_for_type(int32_t type);
float mw_armor_rating(const mw_armor_piece *pieces, uint32_t piece_count,
                      float light_skill, float medium_skill,
                      float heavy_skill, float unarmored_skill);
float mw_armor_damage_multiplier(float rating, float minimum_multiplier);

#endif
