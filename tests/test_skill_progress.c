#include "components/player/stats.h"

#include <stdio.h>
#include <string.h>

static void put_u32(unsigned char *data, unsigned int value)
{
    data[0] = (unsigned char)value;
    data[1] = (unsigned char)(value >> 8);
    data[2] = (unsigned char)(value >> 16);
    data[3] = (unsigned char)(value >> 24);
}

static void put_f32(unsigned char *data, float value)
{
    unsigned int bits;
    memcpy(&bits, &value, sizeof(bits));
    put_u32(data, bits);
}

static int build_fixture(const char *path)
{
    enum { HEADER = 32, SKILL_SIZE = 28, RACE_SIZE = 132, CLASS_SIZE = 64 };
    unsigned char bytes[1100];
    unsigned int skill_offset = HEADER;
    unsigned int race_offset = skill_offset + 27 * SKILL_SIZE;
    unsigned int class_offset = race_offset + RACE_SIZE;
    unsigned int class_end = class_offset + CLASS_SIZE;
    unsigned int strings_offset = class_end + 64;
    unsigned int i;
    FILE *file;
    memset(bytes, 0, sizeof(bytes));
    memcpy(bytes, "PLY1", 4);
    put_u32(bytes + 4, 8);
    put_u32(bytes + 8, 27);
    put_u32(bytes + 12, 1);
    put_u32(bytes + 16, 1);
    put_u32(bytes + 20, skill_offset);
    put_u32(bytes + 24, race_offset);
    put_u32(bytes + 28, class_offset);
    for (i = 0; i < 27; ++i) {
        unsigned char *row = bytes + skill_offset + i * SKILL_SIZE;
        put_u32(row, strings_offset);
        put_u32(row + 4, 0);
        put_u32(row + 8, i == 19 ? 1 : 0);
    }
    put_f32(bytes + skill_offset + 8 * SKILL_SIZE + 12, 25.0f);
    put_f32(bytes + skill_offset + 19 * SKILL_SIZE + 12, 20.0f);
    put_u32(bytes + race_offset, strings_offset);
    put_u32(bytes + race_offset + 4, strings_offset);
    put_u32(bytes + race_offset + 8, 1);
    for (i = 0; i < 16; ++i)
        put_u32(bytes + race_offset + 12 + i * 4, 40);
    put_u32(bytes + class_offset, strings_offset);
    put_u32(bytes + class_offset + 4, strings_offset);
    put_u32(bytes + class_offset + 8, 1);
    for (i = 0; i < 13; ++i)
        put_u32(bytes + class_offset + 12 + i * 4, 0xffffffffU);
    put_u32(bytes + class_offset + 12, 0);
    put_u32(bytes + class_offset + 16, 1);
    put_u32(bytes + class_offset + 20, 0);
    put_u32(bytes + class_offset + 12 + 4 * 4, 8);
    for (i = 0; i < 16; ++i) {
        float setting = 1.0f;
        if (i == 10) setting = 5.0f;
        if (i == 11) setting = 0.3f;
        if (i == 12) setting = 0.75f;
        if (i == 14) setting = 1.25f;
        if (i == 15) setting = 0.8f;
        put_f32(bytes + class_end + i * 4, setting);
    }
    memcpy(bytes + strings_offset, "test\0Test\0", 10);
    file = fopen(path, "wb");
    if (!file)
        return 0;
    i = (unsigned int)fwrite(bytes, 1, strings_offset + 10, file);
    fclose(file);
    return i == strings_offset + 10;
}

int main(void)
{
    const char *path = "/tmp/mwpsp-skill-progress.ply";
    mw_ply1_file data;
    mw_player_stats stats;
    mw_player_stats rest_stats;
    int gained;
    enum mw_ply1_result open_result;
    if (!build_fixture(path)) {
        fprintf(stderr, "Could not open skill progression fixture\n");
        remove(path);
        return 1;
    }
    open_result = mw_ply1_open(&data, path);
    if (open_result != MW_PLY1_OK) {
        fprintf(stderr, "Could not open skill progression fixture: %d\n", open_result);
        remove(path);
        return 1;
    }
    if (!mw_player_stats_create(&stats, &data, 0, 0, 0, 1.0f)) {
        fprintf(stderr, "Could not initialize skill progression stats\n");
        mw_ply1_close(&data);
        remove(path);
        return 1;
    }
    rest_stats = stats;
    rest_stats.attributes[5] = 41;
    rest_stats.health -= 20;
    rest_stats.magicka -= 20;
    rest_stats.fatigue = 0;
    if (!mw_player_stats_rest(&rest_stats, &data, 1.0f, 1.0f)
        || !mw_player_stats_rest(&rest_stats, &data, 1.0f, 1.0f)
        || rest_stats.health != stats.health_max - 12
        || rest_stats.rest_health_fraction < 0.199f
        || rest_stats.rest_health_fraction > 0.201f
        || rest_stats.magicka != stats.magicka_max - 10
        || rest_stats.fatigue != rest_stats.fatigue_max) {
        fprintf(stderr, "Morrowind one-hour resting recovery failed\n");
        mw_ply1_close(&data);
        remove(path);
        return 1;
    }
    gained = mw_player_stats_use_skill(&stats, &data, 19, 0, 1.0f);
    if (gained != 2 || stats.skills[19] != 7
        || stats.skill_progress[19] < 3.74f || stats.skill_progress[19] > 3.76f
        || mw_player_stats_use_skill(&stats, &data, 19, 1, 1.0f) != 0) {
        fprintf(stderr, "OpenMW skill progression failed: gained=%d skill=%d progress=%.3f\n",
                gained, stats.skills[19], stats.skill_progress[19]);
        mw_ply1_close(&data);
        remove(path);
        return 1;
    }
    gained = mw_player_stats_use_skill(&stats, &data, 8, 0, 1.0f);
    if (gained != 1
        || stats.level_progress != 1
        || stats.skill_increases_for_attribute[0] != 3
        || mw_player_stats_levelup_attribute_multiplier(&stats, &data, 0) != 2
        || mw_player_stats_can_level_up(&stats, &data)) {
        fprintf(stderr, "Major skill level progress failed: gained=%d skill=%d xp=%d attr=%d multiplier=%d\n",
                gained, stats.skills[8], stats.level_progress,
                stats.skill_increases_for_attribute[0],
                mw_player_stats_levelup_attribute_multiplier(&stats, &data, 0));
        mw_ply1_close(&data);
        remove(path);
        return 1;
    }
    {
        const uint32_t choices[3] = { 0, 1, 2 };
        stats.level_progress = data.levelup_total;
        stats.attributes[5] = 41;
        if (!mw_player_stats_can_level_up(&stats, &data)
            || !mw_player_stats_level_up(&stats, &data, choices)
            || stats.level != 2 || stats.level_progress != 0
            || stats.attributes[0] != 52 || stats.attributes[1] != 51
            || stats.attributes[2] != 41 || stats.health_max != 49
            || stats.health != 49 || stats.level_health_fraction < 0.099f
            || stats.level_health_fraction > 0.101f
            || stats.skill_increases_for_attribute[0] != 0) {
            fprintf(stderr, "Morrowind level-up application failed: level=%d progress=%d attrs=%d,%d,%d health=%d/%d endurance=%d\n",
                    stats.level, stats.level_progress, stats.attributes[0],
                    stats.attributes[1], stats.attributes[2], stats.health,
                    stats.health_max, stats.attributes[5]);
            mw_ply1_close(&data);
            remove(path);
            return 1;
        }
    }
    mw_ply1_close(&data);
    remove(path);
    puts("OpenMW skill progression passed");
    return 0;
}
