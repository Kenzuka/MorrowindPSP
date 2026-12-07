#include "components/player/ply1.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PLY1_HEADER_SIZE 32U
#define PLY1_SKILL_SIZE 12U
#define PLY1_SKILL_V2_SIZE 28U
#define PLY1_RACE_SIZE 132U
#define PLY1_CLASS_SIZE 64U
#define PLY1_LEVEL_SETTINGS_SIZE 132U
#define PLY1_REST_SETTINGS_SIZE 140U
#define PLY1_MOVEMENT_SETTINGS_SIZE 156U
#define PLY1_SWIM_SPEED_SETTINGS_SIZE 164U
#define PLY1_JUMP_SETTINGS_SIZE 192U
#define PLY1_AIR_CONTROL_SETTINGS_SIZE 200U
#define PLY1_COMBAT_SETTINGS_SIZE 212U
#define PLY1_CRIME_SETTINGS_SIZE 232U
#define PLY1_ACTIVATION_SETTINGS_SIZE 236U
#define PLY1_FOCUS_SETTINGS_SIZE 240U
#define PLY1_SPELL_SETTINGS_SIZE 252U

static uint32_t read_u32(const unsigned char *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8)
        | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static int32_t read_i32(const unsigned char *data)
{
    return (int32_t)read_u32(data);
}

static float read_f32(const unsigned char *data)
{
    uint32_t bits = read_u32(data);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static enum mw_ply1_result read_at(const mw_ply1_file *file, uint32_t offset,
                                   void *buffer, uint32_t size)
{
    FILE *stream = (FILE *)file->stream;
    if (offset > file->file_size || size > file->file_size - offset)
        return MW_PLY1_TRUNCATED;
    if (fseek(stream, (long)offset, SEEK_SET) != 0)
        return MW_PLY1_IO_ERROR;
    return fread(buffer, 1, size, stream) == size ? MW_PLY1_OK : MW_PLY1_IO_ERROR;
}

enum mw_ply1_result mw_ply1_open(mw_ply1_file *file, const char *path)
{
    unsigned char header[PLY1_HEADER_SIZE];
    FILE *stream;
    long length;
    uint64_t skill_end, race_end, class_end;
    uint32_t skill_size;
    if (!file || !path)
        return MW_PLY1_BAD_FORMAT;
    memset(file, 0, sizeof(*file));
    stream = fopen(path, "rb");
    if (!stream)
        return MW_PLY1_IO_ERROR;
    if (fseek(stream, 0, SEEK_END) != 0 || (length = ftell(stream)) < 0
        || (unsigned long)length > 0xffffffffUL || fseek(stream, 0, SEEK_SET) != 0) {
        fclose(stream);
        return MW_PLY1_IO_ERROR;
    }
    file->stream = stream;
    file->file_size = (uint32_t)length;
    if (file->file_size < PLY1_HEADER_SIZE
        || read_at(file, 0, header, sizeof(header)) != MW_PLY1_OK
        || memcmp(header, "PLY1", 4) != 0) {
        mw_ply1_close(file);
        return MW_PLY1_BAD_FORMAT;
    }
    file->version = read_u32(header + 4);
    if (file->version < 1 || file->version > 19) {
        mw_ply1_close(file);
        return MW_PLY1_BAD_FORMAT;
    }
    file->skill_count = read_u32(header + 8);
    file->race_count = read_u32(header + 12);
    file->class_count = read_u32(header + 16);
    file->skill_offset = read_u32(header + 20);
    file->race_offset = read_u32(header + 24);
    file->class_offset = read_u32(header + 28);
    skill_size = file->version >= 8 ? PLY1_SKILL_V2_SIZE : PLY1_SKILL_SIZE;
    skill_end = (uint64_t)file->skill_offset + (uint64_t)file->skill_count * skill_size;
    race_end = (uint64_t)file->race_offset + (uint64_t)file->race_count * PLY1_RACE_SIZE;
    class_end = (uint64_t)file->class_offset + (uint64_t)file->class_count * PLY1_CLASS_SIZE;
    if (file->skill_count != 27 || file->race_count == 0 || file->class_count == 0
        || file->skill_offset < PLY1_HEADER_SIZE || skill_end != file->race_offset
        || race_end != file->class_offset || class_end > file->file_size
        || (file->version == 3 && file->file_size - class_end < 8)
        || (file->version == 4 && file->file_size - class_end < 24)
        || (file->version == 5 && file->file_size - class_end < 32)
        || (file->version == 6 && file->file_size - class_end < 40)
        || (file->version == 7 && file->file_size - class_end < 48)
        || (file->version == 8 && file->file_size - class_end < 64)
        || (file->version == 9 && file->file_size - class_end < PLY1_LEVEL_SETTINGS_SIZE)
        || (file->version == 10 && file->file_size - class_end < PLY1_REST_SETTINGS_SIZE)
        || (file->version == 11 && file->file_size - class_end < PLY1_MOVEMENT_SETTINGS_SIZE)
        || (file->version == 12 && file->file_size - class_end < PLY1_SWIM_SPEED_SETTINGS_SIZE)
        || (file->version == 13 && file->file_size - class_end < PLY1_JUMP_SETTINGS_SIZE)
        || (file->version == 14 && file->file_size - class_end < PLY1_AIR_CONTROL_SETTINGS_SIZE)
        || (file->version == 15 && file->file_size - class_end < PLY1_COMBAT_SETTINGS_SIZE)
        || (file->version == 16 && file->file_size - class_end < PLY1_CRIME_SETTINGS_SIZE)
        || (file->version == 17 && file->file_size - class_end < PLY1_ACTIVATION_SETTINGS_SIZE)
        || (file->version == 18 && file->file_size - class_end < PLY1_FOCUS_SETTINGS_SIZE)
        || (file->version >= 19 && file->file_size - class_end < PLY1_SPELL_SETTINGS_SIZE)) {
        mw_ply1_close(file);
        return MW_PLY1_BAD_FORMAT;
    }
    file->effect_cost_mult = 0.5f;
    file->fatigue_spell_base = 0.0f;
    file->fatigue_spell_mult = 0.0f;
    file->fatigue_return_base = 2.5f;
    file->fatigue_return_mult = 0.02f;
    file->min_walk_speed = 100.0f;
    file->max_walk_speed = 200.0f;
    file->base_run_multiplier = 1.75f;
    file->athletics_run_bonus = 1.0f;
    file->fatigue_run_base = 5.0f;
    file->fatigue_run_mult = 2.0f;
    file->fatigue_swim_run_base = 7.0f;
    file->fatigue_swim_run_mult = 0.0f;
    file->fatigue_swim_walk_base = 2.5f;
    file->fatigue_swim_walk_mult = 0.0f;
    file->swim_run_base = 0.5f;
    file->swim_run_athletics_mult = 0.1f;
    file->jump_acrobatics_base = 128.0f;
    file->jump_acro_multiplier = 4.0f;
    file->jump_encumbrance_base = 0.5f;
    file->jump_encumbrance_multiplier = 1.0f;
    file->jump_run_multiplier = 1.0f;
    file->fatigue_term_base = 1.25f;
    file->fatigue_term_mult = 0.5f;
    file->jump_move_base = 0.5f;
    file->jump_move_mult = 0.5f;
    file->fatigue_jump_base = 5.0f;
    file->fatigue_jump_mult = 0.0f;
    file->encumbrance_str_mult = 5.0f;
    file->encumbered_move_effect = 0.3f;
    file->major_skill_bonus = 0.75f;
    file->minor_skill_bonus = 1.0f;
    file->misc_skill_bonus = 1.25f;
    file->special_skill_bonus = 0.8f;
    file->levelup_major_mult = 1;
    file->levelup_minor_mult = 1;
    file->levelup_total = 10;
    file->levelup_major_attribute_mult = 1;
    file->levelup_minor_attribute_mult = 1;
    file->levelup_misc_attribute_mult = 1;
    file->levelup_health_end_mult = 0.1f;
    file->rest_magic_mult = 0.1f;
    file->end_fatigue_mult = 1.0f;
    file->fight_distance_multiplier = 0.005f;
    file->fight_disposition_multiplier = 0.2f;
    file->fight_distance_base = 20;
    file->crime_attack = 40;
    file->crime_killing = 1000;
    file->alarm_radius = 2000.0f;
    file->crime_threshold = 1000;
    file->crime_threshold_multiplier = 10;
    file->max_activation_distance = 192;
    file->max_info_distance = 192;
    {
        static const int32_t default_multipliers[10] =
            { 2, 2, 2, 2, 3, 3, 3, 4, 4, 5 };
        memcpy(file->levelup_attribute_multipliers, default_multipliers,
               sizeof(default_multipliers));
    }
    file->string_offset = (uint32_t)class_end;
    if (file->version >= 3) {
        unsigned char settings[PLY1_SPELL_SETTINGS_SIZE];
        uint32_t settings_size;
        if (file->version == 3) settings_size = 8U;
        else if (file->version == 4) settings_size = 24U;
        else if (file->version == 5) settings_size = 32U;
        else if (file->version == 6) settings_size = 40U;
        else if (file->version == 7) settings_size = 48U;
        else if (file->version == 8) settings_size = 64U;
        else if (file->version == 9) settings_size = PLY1_LEVEL_SETTINGS_SIZE;
        else if (file->version == 10) settings_size = PLY1_REST_SETTINGS_SIZE;
        else if (file->version == 11) settings_size = PLY1_MOVEMENT_SETTINGS_SIZE;
        else if (file->version == 12) settings_size = PLY1_SWIM_SPEED_SETTINGS_SIZE;
        else if (file->version == 13) settings_size = PLY1_JUMP_SETTINGS_SIZE;
        else if (file->version == 14) settings_size = PLY1_AIR_CONTROL_SETTINGS_SIZE;
        else if (file->version == 15) settings_size = PLY1_COMBAT_SETTINGS_SIZE;
        else if (file->version == 16) settings_size = PLY1_CRIME_SETTINGS_SIZE;
        else if (file->version == 17) settings_size = PLY1_ACTIVATION_SETTINGS_SIZE;
        else if (file->version == 18) settings_size = PLY1_FOCUS_SETTINGS_SIZE;
        else settings_size = PLY1_SPELL_SETTINGS_SIZE;
        if (read_at(file, (uint32_t)class_end, settings, settings_size) != MW_PLY1_OK) {
            mw_ply1_close(file);
            return MW_PLY1_TRUNCATED;
        }
        file->fatigue_return_base = read_f32(settings);
        file->fatigue_return_mult = read_f32(settings + 4);
        if (file->version >= 4) {
            file->min_walk_speed = read_f32(settings + 8);
            file->max_walk_speed = read_f32(settings + 12);
            file->base_run_multiplier = read_f32(settings + 16);
            file->athletics_run_bonus = read_f32(settings + 20);
        }
        if (file->version >= 5) {
            file->fatigue_run_base = read_f32(settings + 24);
            file->fatigue_run_mult = read_f32(settings + 28);
        }
        if (file->version >= 6) {
            file->fatigue_jump_base = read_f32(settings + 32);
            file->fatigue_jump_mult = read_f32(settings + 36);
        }
        if (file->version >= 7) {
            file->encumbrance_str_mult = read_f32(settings + 40);
            file->encumbered_move_effect = read_f32(settings + 44);
        }
        if (file->version >= 8) {
            file->major_skill_bonus = read_f32(settings + 48);
            file->minor_skill_bonus = read_f32(settings + 52);
            file->misc_skill_bonus = read_f32(settings + 56);
            file->special_skill_bonus = read_f32(settings + 60);
        }
        if (file->version >= 9) {
            uint32_t i;
            file->levelup_major_mult = read_i32(settings + 64);
            file->levelup_minor_mult = read_i32(settings + 68);
            file->levelup_total = read_i32(settings + 72);
            file->levelup_major_attribute_mult = read_i32(settings + 76);
            file->levelup_minor_attribute_mult = read_i32(settings + 80);
            file->levelup_misc_attribute_mult = read_i32(settings + 84);
            for (i = 0; i < 10; ++i)
                file->levelup_attribute_multipliers[i] = read_i32(settings + 88 + i * 4);
            file->levelup_health_end_mult = read_f32(settings + 128);
        }
        if (file->version >= 10) {
            file->rest_magic_mult = read_f32(settings + 132);
            file->end_fatigue_mult = read_f32(settings + 136);
        }
        if (file->version >= 11) {
            file->fatigue_swim_run_base = read_f32(settings + 140);
            file->fatigue_swim_run_mult = read_f32(settings + 144);
            file->fatigue_swim_walk_base = read_f32(settings + 148);
            file->fatigue_swim_walk_mult = read_f32(settings + 152);
        }
        if (file->version >= 12) {
            file->swim_run_base = read_f32(settings + 156);
            file->swim_run_athletics_mult = read_f32(settings + 160);
        }
        if (file->version >= 13) {
            file->jump_acrobatics_base = read_f32(settings + 164);
            file->jump_acro_multiplier = read_f32(settings + 168);
            file->jump_encumbrance_base = read_f32(settings + 172);
            file->jump_encumbrance_multiplier = read_f32(settings + 176);
            file->jump_run_multiplier = read_f32(settings + 180);
            file->fatigue_term_base = read_f32(settings + 184);
            file->fatigue_term_mult = read_f32(settings + 188);
        }
        if (file->version >= 14) {
            file->jump_move_base = read_f32(settings + 192);
            file->jump_move_mult = read_f32(settings + 196);
        }
        if (file->version >= 15) {
            file->fight_distance_multiplier = read_f32(settings + 200);
            file->fight_disposition_multiplier = read_f32(settings + 204);
            file->fight_distance_base = read_i32(settings + 208);
        }
        if (file->version >= 16) {
            file->crime_attack = read_i32(settings + 212);
            file->crime_killing = read_i32(settings + 216);
            file->alarm_radius = read_f32(settings + 220);
            file->crime_threshold = read_i32(settings + 224);
            file->crime_threshold_multiplier = read_i32(settings + 228);
        }
        if (file->version >= 17)
            file->max_activation_distance = read_i32(settings + 232);
        if (file->version >= 18)
            file->max_info_distance = read_i32(settings + 236);
        if (file->version >= 19) {
            file->effect_cost_mult = read_f32(settings + 240);
            file->fatigue_spell_base = read_f32(settings + 244);
            file->fatigue_spell_mult = read_f32(settings + 248);
        }
        if (!isfinite(file->fatigue_return_base) || file->fatigue_return_base < 0.0f
            || file->fatigue_return_base > 10000.0f
            || !isfinite(file->fatigue_return_mult)
            || file->fatigue_return_mult < -100.0f
            || file->fatigue_return_mult > 100.0f
            || !isfinite(file->min_walk_speed) || file->min_walk_speed < 0.0f
            || file->min_walk_speed > 10000.0f
            || !isfinite(file->max_walk_speed) || file->max_walk_speed < 0.0f
            || file->max_walk_speed > 10000.0f
            || !isfinite(file->base_run_multiplier)
            || file->base_run_multiplier < 0.0f
            || file->base_run_multiplier > 100.0f
            || !isfinite(file->athletics_run_bonus)
            || file->athletics_run_bonus < -100.0f
            || file->athletics_run_bonus > 100.0f
            || !isfinite(file->fatigue_run_base) || file->fatigue_run_base < 0.0f
            || file->fatigue_run_base > 10000.0f
            || !isfinite(file->fatigue_run_mult) || file->fatigue_run_mult < -100.0f
            || file->fatigue_run_mult > 100.0f
            || !isfinite(file->fatigue_jump_base) || file->fatigue_jump_base < 0.0f
            || file->fatigue_jump_base > 10000.0f
            || !isfinite(file->fatigue_jump_mult) || file->fatigue_jump_mult < -100.0f
            || file->fatigue_jump_mult > 100.0f
            || !isfinite(file->encumbrance_str_mult)
            || file->encumbrance_str_mult <= 0.0f
            || file->encumbrance_str_mult > 10000.0f
            || !isfinite(file->encumbered_move_effect)
            || file->encumbered_move_effect < 0.0f
            || file->encumbered_move_effect > 1.0f
            || !isfinite(file->major_skill_bonus) || file->major_skill_bonus <= 0.0f
            || !isfinite(file->minor_skill_bonus) || file->minor_skill_bonus <= 0.0f
            || !isfinite(file->misc_skill_bonus) || file->misc_skill_bonus <= 0.0f
            || !isfinite(file->special_skill_bonus) || file->special_skill_bonus <= 0.0f
            || file->levelup_major_mult < 0 || file->levelup_minor_mult < 0
            || file->levelup_total <= 0 || file->levelup_total > 10000
            || file->levelup_major_attribute_mult < 0
            || file->levelup_minor_attribute_mult < 0
            || file->levelup_misc_attribute_mult < 0
            || !isfinite(file->levelup_health_end_mult)
            || file->levelup_health_end_mult < 0.0f
            || file->levelup_health_end_mult > 1000.0f
            || !isfinite(file->rest_magic_mult) || file->rest_magic_mult < 0.0f
            || file->rest_magic_mult > 1000.0f
            || !isfinite(file->end_fatigue_mult) || file->end_fatigue_mult < 0.0f
            || file->end_fatigue_mult > 1000.0f
            || !isfinite(file->fatigue_swim_run_base)
            || file->fatigue_swim_run_base < -10000.0f
            || file->fatigue_swim_run_base > 10000.0f
            || !isfinite(file->fatigue_swim_run_mult)
            || file->fatigue_swim_run_mult < 0.0f
            || file->fatigue_swim_run_mult > 10000.0f
            || !isfinite(file->fatigue_swim_walk_base)
            || file->fatigue_swim_walk_base < -10000.0f
            || file->fatigue_swim_walk_base > 10000.0f
            || !isfinite(file->fatigue_swim_walk_mult)
            || file->fatigue_swim_walk_mult < 0.0f
            || file->fatigue_swim_walk_mult > 10000.0f
            || !isfinite(file->swim_run_base)
            || file->swim_run_base < -10000.0f
            || file->swim_run_base > 10000.0f
            || !isfinite(file->swim_run_athletics_mult)
            || file->swim_run_athletics_mult < 0.0f
            || file->swim_run_athletics_mult > 10000.0f
            || !isfinite(file->jump_acrobatics_base)
            || file->jump_acrobatics_base < -10000.0f
            || file->jump_acrobatics_base > 10000.0f
            || !isfinite(file->jump_acro_multiplier)
            || file->jump_acro_multiplier < 0.0f
            || file->jump_acro_multiplier > 100.0f
            || !isfinite(file->jump_encumbrance_base)
            || file->jump_encumbrance_base < -10000.0f
            || file->jump_encumbrance_base > 10000.0f
            || !isfinite(file->jump_encumbrance_multiplier)
            || file->jump_encumbrance_multiplier < 0.0f
            || file->jump_encumbrance_multiplier > 10000.0f
            || !isfinite(file->jump_run_multiplier)
            || file->jump_run_multiplier < 0.0f || file->jump_run_multiplier > 10000.0f
            || !isfinite(file->fatigue_term_base)
            || file->fatigue_term_base < 0.0f || file->fatigue_term_base > 10000.0f
            || !isfinite(file->fatigue_term_mult)
            || file->fatigue_term_mult < 0.0f || file->fatigue_term_mult > 10000.0f
            || !isfinite(file->jump_move_base)
            || file->jump_move_base < -10000.0f || file->jump_move_base > 10000.0f
            || !isfinite(file->jump_move_mult)
            || file->jump_move_mult < 0.0f || file->jump_move_mult > 10000.0f
            || !isfinite(file->fight_distance_multiplier)
            || file->fight_distance_multiplier < -100.0f
            || file->fight_distance_multiplier > 100.0f
            || !isfinite(file->fight_disposition_multiplier)
            || file->fight_disposition_multiplier < -100.0f
            || file->fight_disposition_multiplier > 100.0f
            || file->fight_distance_base < -10000
            || file->fight_distance_base > 10000
            || file->crime_attack < 0 || file->crime_attack > 100000000
            || file->crime_killing < 0 || file->crime_killing > 100000000
            || !isfinite(file->alarm_radius) || file->alarm_radius < 0.0f
            || file->alarm_radius > 1000000.0f
            || file->crime_threshold < 0 || file->crime_threshold > 100000000
            || file->crime_threshold_multiplier < 0
            || file->crime_threshold_multiplier > 1000000
            || file->max_activation_distance < 0
            || file->max_activation_distance > 1000000
            || file->max_info_distance < 0
            || file->max_info_distance > 1000000
            || !isfinite(file->effect_cost_mult) || file->effect_cost_mult < 0.0f
            || file->effect_cost_mult > 100.0f
            || !isfinite(file->fatigue_spell_base)
            || file->fatigue_spell_base < -10000.0f
            || file->fatigue_spell_base > 10000.0f
            || !isfinite(file->fatigue_spell_mult)
            || file->fatigue_spell_mult < -100.0f
            || file->fatigue_spell_mult > 100.0f) {
            mw_ply1_close(file);
            return MW_PLY1_BAD_FORMAT;
        }
        if (file->version >= 9) {
            uint32_t i;
            for (i = 0; i < 10; ++i)
                if (file->levelup_attribute_multipliers[i] < 0
                    || file->levelup_attribute_multipliers[i] > 100) {
                    mw_ply1_close(file);
                    return MW_PLY1_BAD_FORMAT;
                }
        }
        file->string_offset += settings_size;
    }
    return MW_PLY1_OK;
}

void mw_ply1_close(mw_ply1_file *file)
{
    if (file && file->stream)
        fclose((FILE *)file->stream);
    if (file)
        memset(file, 0, sizeof(*file));
}

enum mw_ply1_result mw_ply1_read_string(const mw_ply1_file *file,
                                         uint32_t offset, char *buffer,
                                         uint32_t capacity)
{
    FILE *stream;
    uint32_t i;
    if (!file || !file->stream || !buffer || capacity == 0
        || offset < file->string_offset || offset >= file->file_size)
        return MW_PLY1_BAD_FORMAT;
    stream = (FILE *)file->stream;
    if (fseek(stream, (long)offset, SEEK_SET) != 0)
        return MW_PLY1_IO_ERROR;
    for (i = 0; i + 1 < capacity && i < file->file_size - offset; ++i) {
        int value = fgetc(stream);
        if (value == EOF)
            return MW_PLY1_IO_ERROR;
        buffer[i] = (char)value;
        if (value == 0)
            return MW_PLY1_OK;
    }
    buffer[i] = '\0';
    return MW_PLY1_TRUNCATED;
}

enum mw_ply1_result mw_ply1_read_skill(const mw_ply1_file *file,
                                        uint32_t index, mw_ply1_skill *skill)
{
    unsigned char raw[PLY1_SKILL_V2_SIZE];
    uint32_t skill_size;
    uint32_t i;
    enum mw_ply1_result result;
    if (!file || !skill || index >= file->skill_count)
        return MW_PLY1_BAD_FORMAT;
    skill_size = file->version >= 8 ? PLY1_SKILL_V2_SIZE : PLY1_SKILL_SIZE;
    result = read_at(file, file->skill_offset + index * skill_size, raw, skill_size);
    if (result != MW_PLY1_OK)
        return result;
    skill->name_offset = read_u32(raw);
    skill->governing_attribute = read_i32(raw + 4);
    skill->specialization = read_i32(raw + 8);
    memset(skill->use_values, 0, sizeof(skill->use_values));
    if (skill_size >= PLY1_SKILL_V2_SIZE) {
        for (i = 0; i < 4; ++i) {
            skill->use_values[i] = read_f32(raw + 12 + i * 4);
            if (!isfinite(skill->use_values[i]) || skill->use_values[i] < 0.0f)
                return MW_PLY1_BAD_FORMAT;
        }
    }
    return skill->name_offset < file->string_offset ? MW_PLY1_BAD_FORMAT : MW_PLY1_OK;
}

enum mw_ply1_result mw_ply1_read_race(const mw_ply1_file *file,
                                       uint32_t index, mw_ply1_race *race)
{
    unsigned char raw[PLY1_RACE_SIZE];
    uint32_t i;
    enum mw_ply1_result result;
    if (!file || !race || index >= file->race_count)
        return MW_PLY1_BAD_FORMAT;
    result = read_at(file, file->race_offset + index * PLY1_RACE_SIZE,
                     raw, sizeof(raw));
    if (result != MW_PLY1_OK)
        return result;
    race->id_offset = read_u32(raw);
    race->name_offset = read_u32(raw + 4);
    race->flags = read_i32(raw + 8);
    /* Version 1 stored only the beast bit, shifted down. All rows were playable. */
    if (file->version == 1)
        race->flags = 1 | ((race->flags & 1) << 1);
    for (i = 0; i < 16; ++i)
        race->attributes[i] = read_i32(raw + 12 + i * 4);
    for (i = 0; i < 14; ++i)
        race->skill_bonuses[i] = read_i32(raw + 76 + i * 4);
    if (race->id_offset < file->string_offset || race->name_offset < file->string_offset)
        return MW_PLY1_BAD_FORMAT;
    return MW_PLY1_OK;
}

enum mw_ply1_result mw_ply1_read_class(const mw_ply1_file *file,
                                        uint32_t index, mw_ply1_class *class_data)
{
    unsigned char raw[PLY1_CLASS_SIZE];
    uint32_t i;
    enum mw_ply1_result result;
    if (!file || !class_data || index >= file->class_count)
        return MW_PLY1_BAD_FORMAT;
    result = read_at(file, file->class_offset + index * PLY1_CLASS_SIZE,
                     raw, sizeof(raw));
    if (result != MW_PLY1_OK)
        return result;
    class_data->id_offset = read_u32(raw);
    class_data->name_offset = read_u32(raw + 4);
    class_data->flags = read_i32(raw + 8);
    for (i = 0; i < 13; ++i)
        class_data->values[i] = read_i32(raw + 12 + i * 4);
    if (class_data->id_offset < file->string_offset
        || class_data->name_offset < file->string_offset)
        return MW_PLY1_BAD_FORMAT;
    return MW_PLY1_OK;
}
