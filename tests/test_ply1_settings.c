#include "components/player/ply1.h"

#include <stdio.h>
#include <string.h>

static int check_v14_compatibility(const char *source_path)
{
    const char *path = "/tmp/mwpsp-ply1-settings-v14.bin";
    const unsigned int v14_size = 32 + 27 * 28 + 132 + 64 + 200;
    unsigned char package[32 + 27 * 28 + 132 + 64 + 212];
    FILE *source = fopen(source_path, "rb");
    FILE *target;
    mw_ply1_file file;
    int ok = 0;
    if (!source) return 0;
    if (fread(package, 1, sizeof(package), source) != sizeof(package)) {
        fclose(source);
        return 0;
    }
    fclose(source);
    package[4] = 14;
    package[5] = package[6] = package[7] = 0;
    target = fopen(path, "wb");
    if (!target) return 0;
    if (fwrite(package, 1, v14_size, target) == v14_size)
        ok = 1;
    fclose(target);
    if (ok && mw_ply1_open(&file, path) == MW_PLY1_OK) {
        ok = file.version == 14 && file.fight_distance_base == 20
            && file.fight_distance_multiplier == 0.005f
            && file.fight_disposition_multiplier == 0.2f;
        mw_ply1_close(&file);
    } else {
        ok = 0;
    }
    remove(path);
    return ok;
}

static int check_v15_compatibility(const char *source_path)
{
    const char *path = "/tmp/mwpsp-ply1-settings-v15.bin";
    const unsigned int v15_size = 32 + 27 * 28 + 132 + 64 + 212;
    unsigned char package[32 + 27 * 28 + 132 + 64 + 224];
    FILE *source = fopen(source_path, "rb");
    FILE *target;
    mw_ply1_file file;
    int ok = 0;
    if (!source) return 0;
    if (fread(package, 1, sizeof(package), source) != sizeof(package)) {
        fclose(source);
        return 0;
    }
    fclose(source);
    package[4] = 15;
    package[5] = package[6] = package[7] = 0;
    target = fopen(path, "wb");
    if (!target) return 0;
    if (fwrite(package, 1, v15_size, target) == v15_size)
        ok = 1;
    fclose(target);
    if (ok && mw_ply1_open(&file, path) == MW_PLY1_OK) {
        ok = file.version == 15 && file.fight_distance_base == 24
            && file.crime_attack == 40 && file.crime_killing == 1000
            && file.alarm_radius == 2000.0f;
        mw_ply1_close(&file);
    } else {
        ok = 0;
    }
    remove(path);
    return ok;
}

static int check_v17_compatibility(const char *source_path)
{
    const char *path = "/tmp/mwpsp-ply1-settings-v17.bin";
    const unsigned int v17_size = 32 + 27 * 28 + 132 + 64 + 236;
    unsigned char package[32 + 27 * 28 + 132 + 64 + 240];
    FILE *source = fopen(source_path, "rb");
    FILE *target;
    mw_ply1_file file;
    int ok = 0;
    if (!source) return 0;
    if (fread(package, 1, sizeof(package), source) != sizeof(package)) {
        fclose(source);
        return 0;
    }
    fclose(source);
    package[4] = 17;
    package[5] = package[6] = package[7] = 0;
    target = fopen(path, "wb");
    if (!target) return 0;
    if (fwrite(package, 1, v17_size, target) == v17_size) ok = 1;
    fclose(target);
    if (ok && mw_ply1_open(&file, path) == MW_PLY1_OK) {
        ok = file.version == 17 && file.max_activation_distance == 256
            && file.max_info_distance == 192;
        mw_ply1_close(&file);
    } else {
        ok = 0;
    }
    remove(path);
    return ok;
}

static int put_u32(FILE *file, unsigned int value)
{
    unsigned char bytes[4] = {
        (unsigned char)value, (unsigned char)(value >> 8),
        (unsigned char)(value >> 16), (unsigned char)(value >> 24)
    };
    return fwrite(bytes, 1, sizeof(bytes), file) == sizeof(bytes);
}

static int put_f32(FILE *file, float value)
{
    unsigned int bits;
    memcpy(&bits, &value, sizeof(bits));
    return put_u32(file, bits);
}

static int check_v19_spell_settings(const char *source_path)
{
    const char *path = "/tmp/mwpsp-ply1-spell-settings-v19.bin";
    const unsigned int v18_size = 32 + 27 * 28 + 132 + 64 + 240;
    unsigned char package[32 + 27 * 28 + 132 + 64 + 252];
    FILE *source = fopen(source_path, "rb");
    FILE *target;
    mw_ply1_file file;
    int ok = 0;
    if (!source) return 0;
    if (fread(package, 1, v18_size, source) != v18_size) {
        fclose(source);
        return 0;
    }
    fclose(source);
    package[4] = 19;
    package[5] = package[6] = package[7] = 0;
    {
        const float values[3] = {0.65f, 0.02f, 0.1f};
        memcpy(package + v18_size, values, sizeof(values));
    }
    target = fopen(path, "wb");
    if (!target) return 0;
    if (fwrite(package, 1, v18_size + 12, target) == v18_size + 12) ok = 1;
    fclose(target);
    if (ok && mw_ply1_open(&file, path) == MW_PLY1_OK) {
        ok = file.version == 19
            && file.effect_cost_mult == 0.65f
            && file.fatigue_spell_base == 0.02f
            && file.fatigue_spell_mult == 0.1f;
        mw_ply1_close(&file);
    } else {
        ok = 0;
    }
    remove(path);
    return ok;
}

int main(void)
{
    const char *path = "/tmp/mwpsp-ply1-settings-v18.bin";
    const unsigned int skill_offset = 32;
    const unsigned int race_offset = skill_offset + 27 * 28;
    const unsigned int class_offset = race_offset + 132;
    mw_ply1_file file;
    FILE *stream = fopen(path, "wb");
    unsigned char zeros[27 * 28 + 132 + 64] = {0};
    unsigned int i;
    int passed = 0;
    if (!stream) return 1;
    if (fwrite("PLY1", 1, 4, stream) != 4
        || !put_u32(stream, 18) || !put_u32(stream, 27)
        || !put_u32(stream, 1) || !put_u32(stream, 1)
        || !put_u32(stream, skill_offset) || !put_u32(stream, race_offset)
        || !put_u32(stream, class_offset)
        || fwrite(zeros, 1, sizeof(zeros), stream) != sizeof(zeros))
        goto done;
    {
        const float settings[16] = {
            2.5f, 0.02f, 100.0f, 200.0f, 1.75f, 1.0f,
            5.0f, 2.0f, 5.0f, 0.0f, 5.0f, 0.3f,
            0.75f, 1.0f, 1.25f, 0.8f
        };
        for (i = 0; i < 16; ++i)
            if (!put_f32(stream, settings[i])) goto done;
    }
    {
        const int values[16] = {1, 1, 10, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 5};
        for (i = 0; i < 16; ++i)
            if (!put_u32(stream, (unsigned int)values[i])) goto done;
    }
    if (!put_f32(stream, 0.1f) || !put_f32(stream, 0.1f)
        || !put_f32(stream, 1.0f)
        || !put_f32(stream, 9.5f) || !put_f32(stream, 1.25f)
        || !put_f32(stream, 3.5f) || !put_f32(stream, 0.75f)
        || !put_f32(stream, 0.65f) || !put_f32(stream, 0.15f)
        || !put_f32(stream, 140.0f) || !put_f32(stream, 3.5f)
        || !put_f32(stream, 0.6f) || !put_f32(stream, 0.9f)
        || !put_f32(stream, 1.2f) || !put_f32(stream, 1.3f)
        || !put_f32(stream, 0.45f)
        || !put_f32(stream, 0.35f) || !put_f32(stream, 0.6f))
        goto done;
    if (!put_f32(stream, 0.0075f) || !put_f32(stream, 0.25f)
        || !put_u32(stream, 24)
        || !put_u32(stream, 47) || !put_u32(stream, 1200)
        || !put_f32(stream, 1800.0f)
        || !put_u32(stream, 700) || !put_u32(stream, 12)
        || !put_u32(stream, 256) || !put_u32(stream, 320))
        goto done;
    fclose(stream);
    stream = NULL;
    if (mw_ply1_open(&file, path) == MW_PLY1_OK) {
        passed = file.version == 18
            && file.fatigue_swim_run_base == 9.5f
            && file.fatigue_swim_run_mult == 1.25f
            && file.fatigue_swim_walk_base == 3.5f
            && file.fatigue_swim_walk_mult == 0.75f
            && file.swim_run_base == 0.65f
            && file.swim_run_athletics_mult == 0.15f
            && file.jump_acrobatics_base == 140.0f
            && file.jump_acro_multiplier == 3.5f
            && file.jump_encumbrance_base == 0.6f
            && file.jump_encumbrance_multiplier == 0.9f
            && file.jump_run_multiplier == 1.2f
            && file.fatigue_term_base == 1.3f
            && file.fatigue_term_mult == 0.45f
            && file.jump_move_base == 0.35f
            && file.jump_move_mult == 0.6f
            && file.fight_distance_multiplier == 0.0075f
            && file.fight_disposition_multiplier == 0.25f
            && file.fight_distance_base == 24
            && file.crime_attack == 47 && file.crime_killing == 1200
            && file.alarm_radius == 1800.0f
            && file.crime_threshold == 700
            && file.crime_threshold_multiplier == 12
            && file.max_activation_distance == 256
            && file.max_info_distance == 320;
        mw_ply1_close(&file);
    }
done:
    if (stream) fclose(stream);
    if (!passed) {
        remove(path);
        fprintf(stderr, "PLY1 v18 focus settings failed to load\n");
        return 1;
    }
    if (!check_v14_compatibility(path)) {
        remove(path);
        fprintf(stderr, "PLY1 v14 compatibility failed\n");
        return 1;
    }
    if (!check_v15_compatibility(path)) {
        remove(path);
        fprintf(stderr, "PLY1 v15 compatibility failed\n");
        return 1;
    }
    if (!check_v17_compatibility(path)) {
        remove(path);
        fprintf(stderr, "PLY1 v17 compatibility failed\n");
        return 1;
    }
    if (!check_v19_spell_settings(path)) {
        remove(path);
        fprintf(stderr, "PLY1 v19 spell settings failed\n");
        return 1;
    }
    remove(path);
    puts("PLY1 v18 movement, combat, crime and focus settings passed");
    return 0;
}
