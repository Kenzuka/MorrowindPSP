#ifndef MWPSP_PLY1_H
#define MWPSP_PLY1_H

#include <stdint.h>

#define MW_PLY1_STRING_CAPACITY 256

typedef struct mw_ply1_file {
    void *stream;
    uint32_t file_size;
    uint32_t version;
    uint32_t skill_count;
    uint32_t race_count;
    uint32_t class_count;
    uint32_t skill_offset;
    uint32_t race_offset;
    uint32_t class_offset;
    uint32_t string_offset;
    float fatigue_return_base;
    float fatigue_return_mult;
    float min_walk_speed;
    float max_walk_speed;
    float base_run_multiplier;
    float athletics_run_bonus;
    float fatigue_run_base;
    float fatigue_run_mult;
    float fatigue_swim_run_base;
    float fatigue_swim_run_mult;
    float fatigue_swim_walk_base;
    float fatigue_swim_walk_mult;
    float swim_run_base;
    float swim_run_athletics_mult;
    float jump_acrobatics_base;
    float jump_acro_multiplier;
    float jump_encumbrance_base;
    float jump_encumbrance_multiplier;
    float jump_run_multiplier;
    float fatigue_term_base;
    float fatigue_term_mult;
    float jump_move_base;
    float jump_move_mult;
    float fatigue_jump_base;
    float fatigue_jump_mult;
    float encumbrance_str_mult;
    float encumbered_move_effect;
    float major_skill_bonus;
    float minor_skill_bonus;
    float misc_skill_bonus;
    float special_skill_bonus;
    int32_t levelup_major_mult;
    int32_t levelup_minor_mult;
    int32_t levelup_total;
    int32_t levelup_major_attribute_mult;
    int32_t levelup_minor_attribute_mult;
    int32_t levelup_misc_attribute_mult;
    int32_t levelup_attribute_multipliers[10];
    float levelup_health_end_mult;
    float rest_magic_mult;
    float end_fatigue_mult;
    float fight_distance_multiplier;
    float fight_disposition_multiplier;
    int32_t fight_distance_base;
    int32_t crime_attack;
    int32_t crime_killing;
    float alarm_radius;
    int32_t crime_threshold;
    int32_t crime_threshold_multiplier;
    int32_t max_activation_distance;
    int32_t max_info_distance;
    float effect_cost_mult;
    float fatigue_spell_base;
    float fatigue_spell_mult;
} mw_ply1_file;

typedef struct mw_ply1_skill {
    uint32_t name_offset;
    int32_t governing_attribute;
    int32_t specialization;
    float use_values[4];
} mw_ply1_skill;

typedef struct mw_ply1_race {
    uint32_t id_offset;
    uint32_t name_offset;
    int32_t flags;
    int32_t attributes[16];
    int32_t skill_bonuses[14];
} mw_ply1_race;

typedef struct mw_ply1_class {
    uint32_t id_offset;
    uint32_t name_offset;
    int32_t flags;
    int32_t values[13];
} mw_ply1_class;

enum mw_ply1_result {
    MW_PLY1_OK = 0,
    MW_PLY1_IO_ERROR = -1,
    MW_PLY1_BAD_FORMAT = -2,
    MW_PLY1_TRUNCATED = -3
};

enum mw_ply1_result mw_ply1_open(mw_ply1_file *file, const char *path);
void mw_ply1_close(mw_ply1_file *file);
enum mw_ply1_result mw_ply1_read_string(const mw_ply1_file *file,
                                         uint32_t offset, char *buffer,
                                         uint32_t capacity);
enum mw_ply1_result mw_ply1_read_skill(const mw_ply1_file *file,
                                        uint32_t index, mw_ply1_skill *skill);
enum mw_ply1_result mw_ply1_read_race(const mw_ply1_file *file,
                                       uint32_t index, mw_ply1_race *race);
enum mw_ply1_result mw_ply1_read_class(const mw_ply1_file *file,
                                        uint32_t index, mw_ply1_class *class_data);

#endif
