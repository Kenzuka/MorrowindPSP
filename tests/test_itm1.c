#include "components/items/itm1.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void write_u32(FILE *stream, unsigned int value)
{
    fputc((int)(value & 0xffU), stream);
    fputc((int)((value >> 8) & 0xffU), stream);
    fputc((int)((value >> 16) & 0xffU), stream);
    fputc((int)((value >> 24) & 0xffU), stream);
}

static int check_version(unsigned int version, const char *path)
{
    FILE *stream = fopen(path, "wb");
    mw_itm1_file catalog;
    char canonical[32], name[32];
    float weight = -1.0f;
    int ok;
    if (!stream)
        return 0;
    fwrite("ITM1", 1, 4, stream);
    write_u32(stream, version);
    write_u32(stream, 1);
    write_u32(stream, 16);
    write_u32(stream, version == 2 ? 28 : 24);
    write_u32(stream, version == 2 ? 33 : 29);
    if (version == 2) {
        unsigned int bits;
        float expected = 2.5f;
        memcpy(&bits, &expected, sizeof(bits));
        write_u32(stream, bits);
    }
    fwrite("iron\0Sword\0", 1, 11, stream);
    fclose(stream);

    if (mw_itm1_open(&catalog, path) != MW_ITM1_OK)
        return 0;
    ok = mw_itm1_find(&catalog, "IRON", canonical, sizeof(canonical),
                      name, sizeof(name), &weight) == MW_ITM1_OK
        && strcmp(canonical, "iron") == 0 && strcmp(name, "Sword") == 0
        && weight == (version == 2 ? 2.5f : 0.0f);
    mw_itm1_close(&catalog);
    remove(path);
    return ok;
}

static int check_weapon_v3(const char *path)
{
    FILE *stream = fopen(path, "wb");
    mw_itm1_file catalog;
    mw_itm1_info info;
    char canonical[32], name[32];
    unsigned int weight_bits;
    float weight = 7.5f;
    int ok;
    if (!stream) return 0;
    memcpy(&weight_bits, &weight, sizeof(weight_bits));
    fwrite("ITM1", 1, 4, stream);
    write_u32(stream, 3);
    write_u32(stream, 1);
    write_u32(stream, 16);
    write_u32(stream, 64);
    write_u32(stream, 75);
    write_u32(stream, weight_bits);
    write_u32(stream, 1);
    write_u32(stream, 1);
    write_u32(stream, 5);
    write_u32(stream, 2);
    write_u32(stream, 8);
    write_u32(stream, 3);
    write_u32(stream, 10);
    write_u32(stream, 1);
    write_u32(stream, 6);
    fwrite("iron_sword\0Iron Sword\0", 1, 23, stream);
    fclose(stream);
    if (mw_itm1_open(&catalog, path) != MW_ITM1_OK) return 0;
    ok = mw_itm1_find_info(&catalog, "IRON_SWORD", canonical,
        sizeof(canonical), name, sizeof(name), &info) == MW_ITM1_OK
        && strcmp(canonical, "iron_sword") == 0
        && strcmp(name, "Iron Sword") == 0
        && info.is_weapon == 1 && info.weapon_type == 1
        && info.weapon_skill == 5 && info.weapon_damage[0][0] == 2
        && info.weapon_damage[0][1] == 8
        && info.weapon_damage[1][0] == 3
        && info.weapon_damage[1][1] == 10
        && info.weapon_damage[2][0] == 1
        && info.weapon_damage[2][1] == 6;
    mw_itm1_close(&catalog);
    remove(path);
    return ok;
}

static int check_potion_v4(const char *path)
{
    FILE *stream = fopen(path, "wb");
    mw_itm1_file catalog;
    mw_itm1_info info;
    char canonical[32], name[32];
    int ok;
    unsigned int i;
    if (!stream) return 0;
    fwrite("ITM1", 1, 4, stream);
    write_u32(stream, 4);
    write_u32(stream, 1);
    write_u32(stream, 16);
    write_u32(stream, 132);
    write_u32(stream, 139);
    write_u32(stream, 0);
    for (i = 0; i < 9; ++i) write_u32(stream, 0);
    write_u32(stream, 1);
    write_u32(stream, 75);
    write_u32(stream, 5);
    write_u32(stream, 2);
    write_u32(stream, 4);
    for (i = 0; i < 12; ++i) write_u32(stream, 0);
    fwrite("potion\0Potion\0", 1, 14, stream);
    fclose(stream);
    if (mw_itm1_open(&catalog, path) != MW_ITM1_OK) return 0;
    ok = mw_itm1_find_info(&catalog, "potion", canonical, sizeof(canonical),
        name, sizeof(name), &info) == MW_ITM1_OK
        && strcmp(canonical, "potion") == 0 && strcmp(name, "Potion") == 0
        && info.effect_count == 1 && info.effects[0].effect_id == 75
        && info.effects[0].duration == 5
        && info.effects[0].magnitude_min == 2
        && info.effects[0].magnitude_max == 4;
    mw_itm1_close(&catalog);
    remove(path);
    return ok;
}

static int check_armor_v5(const char *path)
{
    FILE *stream = fopen(path, "wb");
    mw_itm1_file catalog;
    mw_itm1_info info;
    char canonical[32], name[32];
    unsigned int i;
    int ok;
    if (!stream) return 0;
    fwrite("ITM1", 1, 4, stream);
    write_u32(stream, 5);
    write_u32(stream, 1);
    write_u32(stream, 16);
    write_u32(stream, 148);
    write_u32(stream, 156);
    write_u32(stream, 0);
    for (i = 0; i < 9; ++i) write_u32(stream, 0);
    write_u32(stream, 0);
    for (i = 0; i < 16; ++i) write_u32(stream, 0);
    write_u32(stream, 1);
    write_u32(stream, 1);
    write_u32(stream, 2);
    write_u32(stream, 12);
    fwrite("cuirass\0Cuirass\0", 1, 16, stream);
    fclose(stream);
    if (mw_itm1_open(&catalog, path) != MW_ITM1_OK) return 0;
    ok = mw_itm1_find_info(&catalog, "cuirass", canonical, sizeof(canonical),
        name, sizeof(name), &info) == MW_ITM1_OK
        && info.is_armor == 1 && info.armor_type == 1
        && info.armor_skill == 2 && info.armor_rating == 12;
    mw_itm1_close(&catalog);
    remove(path);
    return ok;
}

static int check_weapon_v6(const char *path)
{
    FILE *stream = fopen(path, "wb");
    mw_itm1_file catalog;
    mw_itm1_info info;
    char canonical[32], name[32];
    unsigned int bits, i;
    float weight = 4.0f, speed = 1.75f;
    int ok;
    if (!stream) return 0;
    memcpy(&bits, &weight, sizeof(bits));
    fwrite("ITM1", 1, 4, stream);
    write_u32(stream, 6);
    write_u32(stream, 1);
    write_u32(stream, 16);
    write_u32(stream, 344);
    write_u32(stream, 348);
    write_u32(stream, bits);
    write_u32(stream, 1);
    write_u32(stream, 0);
    write_u32(stream, 22);
    write_u32(stream, 1);
    write_u32(stream, 3);
    write_u32(stream, 2);
    write_u32(stream, 5);
    write_u32(stream, 3);
    write_u32(stream, 8);
    write_u32(stream, 6);
    write_u32(stream, 75);
    write_u32(stream, 2);
    write_u32(stream, 3);
    write_u32(stream, 4);
    for (i = 0; i < 60; ++i) write_u32(stream, 0);
    for (i = 0; i < 4; ++i) write_u32(stream, 0);
    memcpy(&bits, &speed, sizeof(bits));
    write_u32(stream, bits);
    fwrite("bow\0Bow\0", 1, 8, stream);
    fclose(stream);
    if (mw_itm1_open(&catalog, path) != MW_ITM1_OK) return 0;
    ok = mw_itm1_find_info(&catalog, "BOW", canonical, sizeof(canonical),
        name, sizeof(name), &info) == MW_ITM1_OK
        && strcmp(canonical, "bow") == 0 && strcmp(name, "Bow") == 0
        && info.is_weapon == 1 && info.weapon_skill == 22
        && info.effect_count == 6 && info.effects[0].effect_id == 75
        && info.effects[0].duration == 2
        && fabsf(info.weapon_speed - speed) < 0.0001f;
    mw_itm1_close(&catalog);
    remove(path);
    return ok;
}

int main(void)
{
    if (!check_version(1, "/tmp/mwpsp-itm1-v1.bin")
        || !check_version(2, "/tmp/mwpsp-itm1-v2.bin")
        || !check_weapon_v3("/tmp/mwpsp-itm1-v3.bin")
        || !check_potion_v4("/tmp/mwpsp-itm1-v4.bin")
        || !check_armor_v5("/tmp/mwpsp-itm1-v5.bin")
        || !check_weapon_v6("/tmp/mwpsp-itm1-v6.bin")) {
        fprintf(stderr, "ITM1 compatibility, weapon, potion, or armor data failed\n");
        return 1;
    }
    puts("ITM1 reader compatibility, weapon, potion, and armor data passed");
    return 0;
}
