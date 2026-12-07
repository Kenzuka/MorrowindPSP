#ifndef MWPSP_ITM1_H
#define MWPSP_ITM1_H

#include <stdint.h>

#define MW_ITM1_STRING_CAPACITY 256
#define MW_ITM1_EFFECT_LIMIT 16

typedef struct mw_itm1_effect {
    int32_t effect_id;
    int32_t duration;
    int32_t magnitude_min;
    int32_t magnitude_max;
} mw_itm1_effect;

typedef struct mw_itm1_info {
    float weight;
    int32_t is_weapon;
    int32_t weapon_type;
    int32_t weapon_skill;
    int32_t weapon_damage[3][2];
    float weapon_speed;
    int32_t effect_count;
    mw_itm1_effect effects[MW_ITM1_EFFECT_LIMIT];
    int32_t is_armor;
    int32_t armor_type;
    int32_t armor_skill;
    int32_t armor_rating;
} mw_itm1_info;

typedef struct mw_itm1_file {
    void *stream;
    uint32_t file_size;
    uint32_t item_count;
    uint32_t version;
    uint32_t table_offset;
    uint32_t string_offset;
} mw_itm1_file;

enum mw_itm1_result {
    MW_ITM1_OK = 0,
    MW_ITM1_IO_ERROR = -1,
    MW_ITM1_BAD_FORMAT = -2,
    MW_ITM1_TRUNCATED = -3,
    MW_ITM1_NOT_FOUND = -4
};

enum mw_itm1_result mw_itm1_open(mw_itm1_file *file, const char *path);
void mw_itm1_close(mw_itm1_file *file);
enum mw_itm1_result mw_itm1_find(const mw_itm1_file *file,
                                  const char *item_id,
                                  char *canonical_id,
                                  uint32_t id_capacity,
                                  char *display_name,
                                  uint32_t name_capacity,
                                  float *weight);
enum mw_itm1_result mw_itm1_find_info(const mw_itm1_file *file,
                                       const char *item_id,
                                       char *canonical_id,
                                       uint32_t id_capacity,
                                       char *display_name,
                                       uint32_t name_capacity,
                                       mw_itm1_info *info);

#endif
