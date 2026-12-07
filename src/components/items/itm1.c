#include "components/items/itm1.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define ITM1_HEADER_SIZE 16U
#define ITM1_ITEM_V1_SIZE 8U
#define ITM1_ITEM_V2_SIZE 12U
#define ITM1_ITEM_V3_SIZE 48U
#define ITM1_ITEM_V4_SIZE 116U
#define ITM1_ITEM_V5_SIZE 132U
#define ITM1_ITEM_V6_SIZE 328U

static uint32_t read_u32(const unsigned char *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8)
        | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static float read_f32(const unsigned char *data)
{
    uint32_t bits = read_u32(data);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static enum mw_itm1_result read_at(const mw_itm1_file *file, uint32_t offset,
                                   void *buffer, uint32_t size)
{
    FILE *stream = (FILE *)file->stream;
    if (offset > file->file_size || size > file->file_size - offset)
        return MW_ITM1_TRUNCATED;
    if (fseek(stream, (long)offset, SEEK_SET) != 0)
        return MW_ITM1_IO_ERROR;
    return fread(buffer, 1, size, stream) == size ? MW_ITM1_OK : MW_ITM1_IO_ERROR;
}

static enum mw_itm1_result read_string(const mw_itm1_file *file, uint32_t offset,
                                       char *buffer, uint32_t capacity)
{
    FILE *stream = (FILE *)file->stream;
    uint32_t i;
    if (!buffer || capacity == 0 || offset < file->string_offset || offset >= file->file_size)
        return MW_ITM1_BAD_FORMAT;
    if (fseek(stream, (long)offset, SEEK_SET) != 0)
        return MW_ITM1_IO_ERROR;
    for (i = 0; i + 1 < capacity && offset + i < file->file_size; ++i) {
        int value = fgetc(stream);
        if (value == EOF)
            return MW_ITM1_IO_ERROR;
        buffer[i] = (char)value;
        if (value == 0)
            return MW_ITM1_OK;
    }
    buffer[i] = '\0';
    return MW_ITM1_TRUNCATED;
}

enum mw_itm1_result mw_itm1_open(mw_itm1_file *file, const char *path)
{
    unsigned char header[ITM1_HEADER_SIZE];
    FILE *stream;
    long length;
    uint64_t table_end;
    uint32_t item_size;
    if (!file || !path)
        return MW_ITM1_BAD_FORMAT;
    memset(file, 0, sizeof(*file));
    stream = fopen(path, "rb");
    if (!stream)
        return MW_ITM1_IO_ERROR;
    if (fseek(stream, 0, SEEK_END) != 0 || (length = ftell(stream)) < 0
        || (unsigned long)length > 0xffffffffUL || fseek(stream, 0, SEEK_SET) != 0) {
        fclose(stream);
        return MW_ITM1_IO_ERROR;
    }
    file->stream = stream;
    file->file_size = (uint32_t)length;
    if (file->file_size < ITM1_HEADER_SIZE
        || read_at(file, 0, header, sizeof(header)) != MW_ITM1_OK
        || memcmp(header, "ITM1", 4) != 0) {
        mw_itm1_close(file);
        return MW_ITM1_BAD_FORMAT;
    }
    file->version = read_u32(header + 4);
    if (file->version < 1 || file->version > 6) {
        mw_itm1_close(file);
        return MW_ITM1_BAD_FORMAT;
    }
    file->item_count = read_u32(header + 8);
    file->table_offset = read_u32(header + 12);
    item_size = file->version == 1 ? ITM1_ITEM_V1_SIZE
        : file->version == 2 ? ITM1_ITEM_V2_SIZE
        : file->version == 3 ? ITM1_ITEM_V3_SIZE
        : file->version == 4 ? ITM1_ITEM_V4_SIZE
        : file->version == 5 ? ITM1_ITEM_V5_SIZE : ITM1_ITEM_V6_SIZE;
    table_end = (uint64_t)file->table_offset + (uint64_t)file->item_count * item_size;
    if (file->table_offset < ITM1_HEADER_SIZE || table_end > file->file_size) {
        mw_itm1_close(file);
        return MW_ITM1_BAD_FORMAT;
    }
    file->string_offset = (uint32_t)table_end;
    return MW_ITM1_OK;
}

void mw_itm1_close(mw_itm1_file *file)
{
    if (file && file->stream)
        fclose((FILE *)file->stream);
    if (file)
        memset(file, 0, sizeof(*file));
}

static int compare_folded(const char *left, const char *right)
{
    while (*left && *right) {
        int a = tolower((unsigned char)*left);
        int b = tolower((unsigned char)*right);
        if (a != b)
            return a < b ? -1 : 1;
        ++left;
        ++right;
    }
    if (*left == *right)
        return 0;
    return *left ? 1 : -1;
}

enum mw_itm1_result mw_itm1_find_info(const mw_itm1_file *file,
                                       const char *item_id,
                                       char *canonical_id,
                                       uint32_t id_capacity,
                                       char *display_name,
                                       uint32_t name_capacity,
                                       mw_itm1_info *info)
{
    uint32_t low = 0, high;
    unsigned char row[ITM1_ITEM_V6_SIZE];
    uint32_t item_size;
    char candidate[MW_ITM1_STRING_CAPACITY];
    enum mw_itm1_result result;
    if (!file || !file->stream || !item_id || !canonical_id || !display_name
        || id_capacity == 0 || name_capacity == 0)
        return MW_ITM1_BAD_FORMAT;
    high = file->item_count;
    item_size = file->version == 1 ? ITM1_ITEM_V1_SIZE
        : file->version == 2 ? ITM1_ITEM_V2_SIZE
        : file->version == 3 ? ITM1_ITEM_V3_SIZE
        : file->version == 4 ? ITM1_ITEM_V4_SIZE
        : file->version == 5 ? ITM1_ITEM_V5_SIZE : ITM1_ITEM_V6_SIZE;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        uint32_t id_offset;
        result = read_at(file, file->table_offset + middle * item_size,
                         row, item_size);
        if (result != MW_ITM1_OK)
            return result;
        id_offset = read_u32(row);
        result = read_string(file, id_offset, candidate, sizeof(candidate));
        if (result != MW_ITM1_OK)
            return result;
        if (compare_folded(candidate, item_id) < 0)
            low = middle + 1;
        else
            high = middle;
    }
    if (low >= file->item_count)
        return MW_ITM1_NOT_FOUND;
    result = read_at(file, file->table_offset + low * item_size,
                     row, item_size);
    if (result != MW_ITM1_OK)
        return result;
    result = read_string(file, read_u32(row), candidate, sizeof(candidate));
    if (result != MW_ITM1_OK)
        return result;
    if (compare_folded(candidate, item_id) != 0)
        return MW_ITM1_NOT_FOUND;
    if (strlen(candidate) >= id_capacity)
        return MW_ITM1_TRUNCATED;
    strcpy(canonical_id, candidate);
    result = read_string(file, read_u32(row + 4), display_name, name_capacity);
    if (result == MW_ITM1_OK && info) {
        uint32_t i;
        memset(info, 0, sizeof(*info));
        info->weight = file->version >= 2 ? read_f32(row + 8) : 0.0f;
        info->weapon_speed = 1.0f;
        if (!isfinite(info->weight) || info->weight < 0.0f)
            return MW_ITM1_BAD_FORMAT;
        if (file->version >= 3) {
            info->is_weapon = (int32_t)read_u32(row + 12);
            info->weapon_type = (int32_t)read_u32(row + 16);
            info->weapon_skill = (int32_t)read_u32(row + 20);
            if (info->is_weapon < 0 || info->is_weapon > 1
                || info->weapon_type < 0 || info->weapon_type > 13
                || info->weapon_skill < 0 || info->weapon_skill >= 27)
                return MW_ITM1_BAD_FORMAT;
            for (i = 0; i < 6; ++i) {
                int32_t damage = (int32_t)read_u32(row + 24 + i * 4);
                if (damage < 0 || damage > 255)
                    return MW_ITM1_BAD_FORMAT;
                info->weapon_damage[i / 2][i % 2] = damage;
            }
        }
        if (file->version >= 4) {
            uint32_t effect_limit = file->version >= 6 ? MW_ITM1_EFFECT_LIMIT : 4U;
            info->effect_count = (int32_t)read_u32(row + 48);
            if (info->effect_count < 0
                || (uint32_t)info->effect_count > effect_limit)
                return MW_ITM1_BAD_FORMAT;
            for (i = 0; i < (uint32_t)info->effect_count; ++i) {
                uint32_t offset = 52 + i * 16;
                mw_itm1_effect *effect = &info->effects[i];
                effect->effect_id = (int32_t)read_u32(row + offset);
                effect->duration = (int32_t)read_u32(row + offset + 4);
                effect->magnitude_min = (int32_t)read_u32(row + offset + 8);
                effect->magnitude_max = (int32_t)read_u32(row + offset + 12);
                if (effect->effect_id < 0 || effect->duration < 0
                    || effect->magnitude_max < effect->magnitude_min)
                    return MW_ITM1_BAD_FORMAT;
            }
        }
        if (file->version >= 5) {
            uint32_t armor_offset = file->version >= 6 ? 308U : 116U;
            info->is_armor = (int32_t)read_u32(row + armor_offset);
            info->armor_type = (int32_t)read_u32(row + armor_offset + 4);
            info->armor_skill = (int32_t)read_u32(row + armor_offset + 8);
            info->armor_rating = (int32_t)read_u32(row + armor_offset + 12);
            if (info->is_armor < 0 || info->is_armor > 1
                || info->armor_type < 0 || info->armor_type > 10
                || info->armor_skill < 0 || info->armor_skill >= 27
                || info->armor_rating < 0 || info->armor_rating > 10000)
                return MW_ITM1_BAD_FORMAT;
        }
        if (file->version >= 6) {
            info->weapon_speed = read_f32(row + 324);
            if (!isfinite(info->weapon_speed) || info->weapon_speed < 0.0f
                || info->weapon_speed > 100.0f)
                return MW_ITM1_BAD_FORMAT;
        }
    }
    return result;
}

enum mw_itm1_result mw_itm1_find(const mw_itm1_file *file,
                                  const char *item_id,
                                  char *canonical_id,
                                  uint32_t id_capacity,
                                  char *display_name,
                                  uint32_t name_capacity,
                                  float *weight)
{
    mw_itm1_info info;
    enum mw_itm1_result result = mw_itm1_find_info(file, item_id,
        canonical_id, id_capacity, display_name, name_capacity, &info);
    if (result == MW_ITM1_OK && weight)
        *weight = info.weight;
    return result;
}
