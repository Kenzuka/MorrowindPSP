#ifndef MWPSP_PLAYER_STATS_H
#define MWPSP_PLAYER_STATS_H

#include <stdint.h>
#include "components/player/ply1.h"

#define MW_PLAYER_ATTRIBUTE_COUNT 8
#define MW_PLAYER_SKILL_COUNT 27

typedef struct mw_player_stats {
    uint32_t race_index;
    uint32_t class_index;
    int32_t sex;
    int32_t level;
    int32_t attributes[MW_PLAYER_ATTRIBUTE_COUNT];
    int32_t skills[MW_PLAYER_SKILL_COUNT];
    float skill_progress[MW_PLAYER_SKILL_COUNT];
    int32_t level_progress;
    int32_t skill_increases_for_attribute[MW_PLAYER_ATTRIBUTE_COUNT];
    float level_health_fraction;
    float rest_health_fraction;
    float rest_magicka_fraction;
    float rest_fatigue_fraction;
    int32_t health;
    int32_t health_max;
    int32_t magicka;
    int32_t magicka_max;
    int32_t fatigue;
    int32_t fatigue_max;
    int32_t bounty;
} mw_player_stats;

/* Apply vanilla Morrowind race/class creation bonuses and level-one derived stats. */
int mw_player_stats_create(mw_player_stats *stats, const mw_ply1_file *data,
                           uint32_t race_index, uint32_t class_index,
                           int32_t sex, float base_magicka_multiplier);

/* Apply OpenMW's per-simulation-second fatigue restoration rule. */
void mw_player_stats_restore_fatigue(mw_player_stats *stats, float duration_seconds,
                                     float return_base, float return_mult,
                                     float *fractional_points);

/* Return the OpenMW walk or run rate, before encumbrance and magic effects. */
float mw_player_stats_movement_speed(const mw_player_stats *stats, int running,
                                     float min_walk_speed, float max_walk_speed,
                                     float base_run_multiplier,
                                     float athletics_run_bonus,
                                     float normalized_encumbrance,
                                     float encumbered_move_effect);

/* OpenMW Npc::getJump velocity; jump_effect is the active Jump magnitude. */
float mw_player_stats_jump_speed(const mw_player_stats *stats,
                                 float normalized_encumbrance, int running,
                                 float jump_effect, float fatigue_term,
                                 float acrobatics_base, float acro_multiplier,
                                 float encumbrance_base,
                                 float encumbrance_multiplier,
                                 float run_multiplier);

/* Return OpenMW's Acrobatics-based jump steering factor, clamped to 0..1. */
float mw_player_stats_jump_air_control(const mw_player_stats *stats,
                                       float base, float multiplier);

/* Return carried weight as a fraction of Strength-based OpenMW carry capacity. */
float mw_player_stats_normalized_encumbrance(const mw_player_stats *stats,
                                              float carried_weight,
                                              float strength_multiplier);

/* Apply one successful OpenMW skill-use event; returns the gained skill points. */
int mw_player_stats_use_skill(mw_player_stats *stats, const mw_ply1_file *data,
                              uint32_t skill_index, uint32_t use_type,
                              float scale);

int mw_player_stats_can_level_up(const mw_player_stats *stats,
                                 const mw_ply1_file *data);
int mw_player_stats_levelup_attribute_multiplier(
    const mw_player_stats *stats, const mw_ply1_file *data,
    uint32_t attribute_index);
int mw_player_stats_level_up(mw_player_stats *stats, const mw_ply1_file *data,
                             const uint32_t attribute_choices[3]);
int mw_player_stats_rest(mw_player_stats *stats, const mw_ply1_file *data,
                         float hours, float normalized_encumbrance);

/* Apply an OpenMW per-second movement cost; encumbrance is normalized to 0..1. */
void mw_player_stats_apply_movement_fatigue(mw_player_stats *stats,
                                            float duration_seconds,
                                            float movement_factor,
                                            float normalized_encumbrance,
                                            float fatigue_base,
                                            float fatigue_mult,
                                            float *fractional_points);
/* Compatibility wrapper for the run-specific call sites. */
void mw_player_stats_apply_run_fatigue(mw_player_stats *stats, int running,
                                       float duration_seconds, float movement_factor,
                                       float normalized_encumbrance,
                                       float fatigue_run_base, float fatigue_run_mult,
                                       float *fractional_points);

/* Apply an action fatigue cost (for example a successful jump). */
void mw_player_stats_apply_fatigue_cost(mw_player_stats *stats,
                                        float fatigue_base, float fatigue_mult,
                                        float normalized_encumbrance,
                                        float *fractional_points);

#endif
