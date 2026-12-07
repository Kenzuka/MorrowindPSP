#include "components/dialogue/dlg1.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>

#define DLG1_HEADER_SIZE 36U
#define DLG1_TOPIC_SIZE 16U
#define DLG1_RESPONSE_SIZE 56U
#define DLG1_CONDITION_SIZE 12U
#define DLG1_SPEAKER_V7_SIZE 64U
#define DLG1_SPEAKER_V8_SIZE 68U
#define DLG1_SPEAKER_V9_SIZE 100U
#define DLG1_SPEAKER_V10_SIZE 112U
#define DLG1_SPEAKER_V11_SIZE 140U
#define DLG1_SPEAKER_V12_SIZE 148U
#define DLG1_SPEAKER_V13_SIZE 152U
#define DLG1_GLOBAL_SIZE 8U
#define DLG1_TOPIC_REFERENCE_SIZE 4U

static int compare_folded(const char *left, const char *right);

static uint32_t read_u32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t read_u16(const unsigned char *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static int32_t read_i32(const unsigned char *p)
{
    return (int32_t)read_u32(p);
}

static enum mw_dlg1_result read_at(const mw_dlg1_file *file, uint32_t offset,
                                    void *buffer, uint32_t size)
{
    FILE *stream = (FILE *)file->stream;
    if (offset > file->file_size || size > file->file_size - offset)
        return MW_DLG1_TRUNCATED;
    if (fseek(stream, (long)offset, SEEK_SET) != 0)
        return MW_DLG1_IO_ERROR;
    return fread(buffer, 1, size, stream) == size ? MW_DLG1_OK : MW_DLG1_IO_ERROR;
}

enum mw_dlg1_result mw_dlg1_open(mw_dlg1_file *file, const char *path)
{
    unsigned char header[DLG1_HEADER_SIZE];
    FILE *stream;
    long length;
    uint64_t topic_end, response_end, condition_end, speaker_end;
    uint64_t topic_reference_end, global_end;
    enum mw_dlg1_result result;

    if (!file || !path)
        return MW_DLG1_BAD_FORMAT;
    memset(file, 0, sizeof(*file));
    stream = fopen(path, "rb");
    if (!stream)
        return MW_DLG1_IO_ERROR;
    if (fseek(stream, 0, SEEK_END) != 0 || (length = ftell(stream)) < 0 ||
        (unsigned long)length > 0xffffffffUL || fseek(stream, 0, SEEK_SET) != 0) {
        fclose(stream);
        return MW_DLG1_IO_ERROR;
    }
    file->stream = stream;
    file->file_size = (uint32_t)length;
    if (file->file_size < DLG1_HEADER_SIZE) {
        mw_dlg1_close(file);
        return MW_DLG1_TRUNCATED;
    }
    result = read_at(file, 0, header, sizeof(header));
    if (result != MW_DLG1_OK) {
        mw_dlg1_close(file);
        return result;
    }
    if (memcmp(header, "DLG1", 4) != 0
        || (read_u32(header + 4) < 7 || read_u32(header + 4) > 13)) {
        mw_dlg1_close(file);
        return MW_DLG1_BAD_FORMAT;
    }
    file->version = read_u32(header + 4);
    file->speaker_record_size = file->version >= 13 ? DLG1_SPEAKER_V13_SIZE
        : file->version >= 12 ? DLG1_SPEAKER_V12_SIZE
        : file->version >= 11 ? DLG1_SPEAKER_V11_SIZE
        : file->version >= 10 ? DLG1_SPEAKER_V10_SIZE
        : file->version >= 9 ? DLG1_SPEAKER_V9_SIZE
        : file->version >= 8 ? DLG1_SPEAKER_V8_SIZE : DLG1_SPEAKER_V7_SIZE;
    file->topic_count = read_u32(header + 8);
    file->response_count = read_u32(header + 12);
    file->condition_count = read_u32(header + 16);
    file->speaker_count = read_u32(header + 20);
    file->global_count = read_u32(header + 24);
    file->topic_reference_count = read_u32(header + 28);
    file->topic_offset = read_u32(header + 32);
    topic_end = (uint64_t)file->topic_offset + (uint64_t)file->topic_count * DLG1_TOPIC_SIZE;
    response_end = topic_end + (uint64_t)file->response_count * DLG1_RESPONSE_SIZE;
    condition_end = response_end + (uint64_t)file->condition_count * DLG1_CONDITION_SIZE;
    speaker_end = condition_end + (uint64_t)file->speaker_count
        * file->speaker_record_size;
    topic_reference_end = speaker_end + (uint64_t)file->topic_reference_count
        * DLG1_TOPIC_REFERENCE_SIZE;
    global_end = topic_reference_end + (uint64_t)file->global_count * DLG1_GLOBAL_SIZE;
    if (file->topic_offset < DLG1_HEADER_SIZE || global_end > file->file_size) {
        mw_dlg1_close(file);
        return MW_DLG1_BAD_FORMAT;
    }
    file->response_offset = (uint32_t)topic_end;
    file->condition_offset = (uint32_t)response_end;
    file->speaker_offset = (uint32_t)condition_end;
    file->topic_reference_offset = (uint32_t)speaker_end;
    file->global_offset = (uint32_t)topic_reference_end;
    file->string_offset = (uint32_t)global_end;
    return MW_DLG1_OK;
}

void mw_dlg1_close(mw_dlg1_file *file)
{
    if (file && file->stream)
        fclose((FILE *)file->stream);
    if (file)
        memset(file, 0, sizeof(*file));
}

enum mw_dlg1_result mw_dlg1_read_topic(const mw_dlg1_file *file,
                                        uint32_t index,
                                        mw_dlg1_topic *topic)
{
    unsigned char raw[DLG1_TOPIC_SIZE];
    enum mw_dlg1_result result;
    if (!file || !file->stream || !topic || index >= file->topic_count)
        return MW_DLG1_BAD_FORMAT;
    result = read_at(file, file->topic_offset + index * DLG1_TOPIC_SIZE, raw, sizeof(raw));
    if (result != MW_DLG1_OK)
        return result;
    topic->name_offset = read_u32(raw);
    topic->type = read_u32(raw + 4);
    topic->first_response = read_u32(raw + 8);
    topic->response_count = read_u32(raw + 12);
    if (topic->name_offset < file->string_offset ||
        topic->first_response > file->response_count ||
        topic->response_count > file->response_count - topic->first_response)
        return MW_DLG1_BAD_FORMAT;
    return MW_DLG1_OK;
}

static int string_equal_folded(const char *left, const char *right)
{
    while (*left && *right) {
        if (tolower((unsigned char)*left) != tolower((unsigned char)*right))
            return 0;
        ++left;
        ++right;
    }
    return *left == *right;
}

enum mw_dlg1_result mw_dlg1_find_topic(const mw_dlg1_file *file,
                                        const char *name,
                                        mw_dlg1_topic *topic)
{
    uint32_t low = 0;
    uint32_t high;
    char candidate[256];
    if (!file || !name || !topic)
        return MW_DLG1_BAD_FORMAT;
    high = file->topic_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        enum mw_dlg1_result result = mw_dlg1_read_topic(file, middle, topic);
        if (result != MW_DLG1_OK)
            return result;
        result = mw_dlg1_read_string(file, topic->name_offset, candidate, sizeof(candidate));
        if (result != MW_DLG1_OK)
            return result;
        if (compare_folded(candidate, name) < 0)
            low = middle + 1;
        else
            high = middle;
    }
    if (low >= file->topic_count)
        return MW_DLG1_NOT_FOUND;
    if (mw_dlg1_read_topic(file, low, topic) != MW_DLG1_OK ||
        mw_dlg1_read_string(file, topic->name_offset, candidate, sizeof(candidate)) != MW_DLG1_OK)
        return MW_DLG1_BAD_FORMAT;
    return string_equal_folded(candidate, name) ? MW_DLG1_OK : MW_DLG1_NOT_FOUND;
}

enum mw_dlg1_result mw_dlg1_read_response(const mw_dlg1_file *file,
                                           uint32_t index,
                                           mw_dlg1_response *response)
{
    unsigned char raw[DLG1_RESPONSE_SIZE];
    enum mw_dlg1_result result;
    uint32_t i;
    if (!file || !file->stream || !response || index >= file->response_count)
        return MW_DLG1_BAD_FORMAT;
    result = read_at(file, file->response_offset + index * DLG1_RESPONSE_SIZE,
                     raw, sizeof(raw));
    if (result != MW_DLG1_OK)
        return result;
    response->text_offset = read_u32(raw);
    response->sound_offset = read_u32(raw + 4);
    response->first_condition = read_u32(raw + 8);
    response->condition_count = read_u32(raw + 12);
    response->disposition = read_i32(raw + 16);
    for (i = 0; i < 5; ++i)
        response->speaker_filter_offsets[i] = read_u32(raw + 20 + i * 4);
    response->sex = read_i32(raw + 40);
    response->rank = read_i32(raw + 44);
    response->info_id_offset = read_u32(raw + 48);
    response->flags = read_u32(raw + 52);
    if (response->first_condition > file->condition_count ||
        response->condition_count > file->condition_count - response->first_condition ||
        response->text_offset < file->string_offset ||
        response->sound_offset < file->string_offset ||
        response->info_id_offset < file->string_offset ||
        (response->flags & ~1U) != 0)
        return MW_DLG1_BAD_FORMAT;
    for (i = 0; i < 5; ++i)
        if (response->speaker_filter_offsets[i] < file->string_offset)
            return MW_DLG1_BAD_FORMAT;
    return MW_DLG1_OK;
}

enum mw_dlg1_result mw_dlg1_read_condition(const mw_dlg1_file *file,
                                            uint32_t index,
                                            mw_dlg1_condition *condition)
{
    unsigned char raw[DLG1_CONDITION_SIZE];
    enum mw_dlg1_result result;
    if (!file || !file->stream || !condition || index >= file->condition_count)
        return MW_DLG1_BAD_FORMAT;
    result = read_at(file, file->condition_offset + index * DLG1_CONDITION_SIZE,
                     raw, sizeof(raw));
    if (result != MW_DLG1_OK)
        return result;
    condition->kind = raw[0];
    condition->op = raw[1];
    condition->function = read_u16(raw + 2);
    memcpy(&condition->value, raw + 4, sizeof(condition->value));
    condition->name_offset = read_u32(raw + 8);
    return condition->name_offset < file->string_offset ? MW_DLG1_BAD_FORMAT : MW_DLG1_OK;
}

enum mw_dlg1_result mw_dlg1_read_speaker(const mw_dlg1_file *file,
                                          uint32_t index,
                                          mw_dlg1_speaker *speaker)
{
    unsigned char raw[DLG1_SPEAKER_V13_SIZE];
    uint32_t base_offset;
    enum mw_dlg1_result result;
    if (!file || !file->stream || !speaker || index >= file->speaker_count)
        return MW_DLG1_BAD_FORMAT;
    result = read_at(file, file->speaker_offset + index * file->speaker_record_size,
                     raw, file->speaker_record_size);
    if (result != MW_DLG1_OK)
        return result;
    speaker->id_offset = read_u32(raw);
    speaker->race_offset = read_u32(raw + 4);
    speaker->class_offset = read_u32(raw + 8);
    speaker->faction_offset = read_u32(raw + 12);
    speaker->name_offset = read_u32(raw + 16);
    if (file->version >= 8) {
        speaker->script_id_offset = read_u32(raw + 20);
        base_offset = 24;
    } else {
        speaker->script_id_offset = 0;
        base_offset = 20;
    }
    speaker->sex = read_i32(raw + base_offset);
    speaker->rank = read_i32(raw + base_offset + 4);
    speaker->disposition = read_i32(raw + base_offset + 8);
    speaker->creature = read_i32(raw + base_offset + 12);
    speaker->level = read_i32(raw + base_offset + 16);
    speaker->fight = read_i32(raw + base_offset + 20);
    speaker->hello = read_i32(raw + base_offset + 24);
    speaker->alarm = read_i32(raw + base_offset + 28);
    speaker->flee = read_i32(raw + base_offset + 32);
    speaker->first_topic = read_u32(raw + base_offset + 36);
    speaker->topic_count = read_u32(raw + base_offset + 40);
    {
        uint32_t attribute_index;
        for (attribute_index = 0; attribute_index < 8; ++attribute_index)
            speaker->attributes[attribute_index] = file->version >= 9
                ? read_i32(raw + base_offset + 44 + attribute_index * 4) : 0;
    }
    speaker->health = file->version >= 10 ? read_i32(raw + base_offset + 76) : 0;
    speaker->fatigue = file->version >= 10 ? read_i32(raw + base_offset + 80) : 0;
    speaker->hand_to_hand = file->version >= 10 ? read_i32(raw + base_offset + 84) : 0;
    speaker->creature_combat = file->version >= 11
        ? read_i32(raw + base_offset + 88) : 0;
    {
        uint32_t attack_index;
        for (attack_index = 0; attack_index < 6; ++attack_index) {
            int32_t value = file->version >= 11
                ? read_i32(raw + base_offset + 92 + attack_index * 4) : 0;
            speaker->creature_attacks[attack_index / 2][attack_index % 2] = value;
        }
    }
    speaker->weapon_id_offset = file->version >= 12
        ? read_u32(raw + base_offset + 116) : 0;
    speaker->ammunition_id_offset = file->version >= 12
        ? read_u32(raw + base_offset + 120) : 0;
    speaker->ammunition_count = file->version >= 13
        ? read_i32(raw + base_offset + 124) : -1;
    if (speaker->id_offset < file->string_offset ||
        speaker->race_offset < file->string_offset ||
        speaker->class_offset < file->string_offset ||
        speaker->faction_offset < file->string_offset ||
        speaker->name_offset < file->string_offset ||
        (speaker->script_id_offset != 0
         && speaker->script_id_offset < file->string_offset) ||
        (speaker->weapon_id_offset != 0
         && speaker->weapon_id_offset < file->string_offset) ||
        (speaker->ammunition_id_offset != 0
         && speaker->ammunition_id_offset < file->string_offset) ||
        speaker->creature < 0 || speaker->creature > 1 ||
        speaker->first_topic > file->topic_reference_count ||
        speaker->topic_count > file->topic_reference_count - speaker->first_topic)
        return MW_DLG1_BAD_FORMAT;
    if (speaker->ammunition_count < -1
        || speaker->health < 0 || speaker->fatigue < 0
        || speaker->hand_to_hand < 0 || speaker->hand_to_hand > 100
        || speaker->creature_combat < 0 || speaker->creature_combat > 100)
        return MW_DLG1_BAD_FORMAT;
    {
        uint32_t attack_index;
        for (attack_index = 0; attack_index < 3; ++attack_index)
            if (speaker->creature_attacks[attack_index][0] < 0
                || speaker->creature_attacks[attack_index][1] < 0
                || speaker->creature_attacks[attack_index][1] > 10000)
                return MW_DLG1_BAD_FORMAT;
    }
    return MW_DLG1_OK;
}

enum mw_dlg1_result mw_dlg1_read_speaker_topic(const mw_dlg1_file *file,
                                                uint32_t index,
                                                uint32_t *topic_index)
{
    unsigned char raw[DLG1_TOPIC_REFERENCE_SIZE];
    enum mw_dlg1_result result;
    if (!file || !file->stream || !topic_index || index >= file->topic_reference_count)
        return MW_DLG1_BAD_FORMAT;
    result = read_at(file, file->topic_reference_offset + index * DLG1_TOPIC_REFERENCE_SIZE,
                     raw, sizeof(raw));
    if (result != MW_DLG1_OK)
        return result;
    *topic_index = read_u32(raw);
    return *topic_index < file->topic_count ? MW_DLG1_OK : MW_DLG1_BAD_FORMAT;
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
    if (*left)
        return 1;
    if (*right)
        return -1;
    return 0;
}

enum mw_dlg1_result mw_dlg1_find_speaker(const mw_dlg1_file *file,
                                          const char *id,
                                          mw_dlg1_speaker *speaker)
{
    uint32_t low = 0;
    uint32_t high;
    char candidate[256];
    if (!file || !file->stream || !id || !speaker)
        return MW_DLG1_BAD_FORMAT;
    high = file->speaker_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        enum mw_dlg1_result result = mw_dlg1_read_speaker(file, middle, speaker);
        if (result != MW_DLG1_OK)
            return result;
        result = mw_dlg1_read_string(file, speaker->id_offset, candidate, sizeof(candidate));
        if (result != MW_DLG1_OK)
            return result;
        if (compare_folded(candidate, id) < 0)
            low = middle + 1;
        else
            high = middle;
    }
    if (low >= file->speaker_count)
        return MW_DLG1_NOT_FOUND;
    if (mw_dlg1_read_speaker(file, low, speaker) != MW_DLG1_OK)
        return MW_DLG1_BAD_FORMAT;
    if (mw_dlg1_read_string(file, speaker->id_offset, candidate, sizeof(candidate)) != MW_DLG1_OK)
        return MW_DLG1_BAD_FORMAT;
    return compare_folded(candidate, id) == 0 ? MW_DLG1_OK : MW_DLG1_NOT_FOUND;
}

enum mw_dlg1_result mw_dlg1_find_global(const mw_dlg1_file *file,
                                         const char *name,
                                         float *value)
{
    uint32_t low = 0;
    uint32_t high;
    unsigned char raw[DLG1_GLOBAL_SIZE];
    char candidate[256];
    if (!file || !file->stream || !name || !value)
        return MW_DLG1_BAD_FORMAT;
    high = file->global_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        uint32_t name_offset;
        enum mw_dlg1_result result = read_at(file,
            file->global_offset + middle * DLG1_GLOBAL_SIZE, raw, sizeof(raw));
        if (result != MW_DLG1_OK)
            return result;
        name_offset = read_u32(raw);
        if (mw_dlg1_read_string(file, name_offset, candidate, sizeof(candidate)) != MW_DLG1_OK)
            return MW_DLG1_BAD_FORMAT;
        if (compare_folded(candidate, name) < 0)
            low = middle + 1;
        else
            high = middle;
    }
    if (low >= file->global_count)
        return MW_DLG1_NOT_FOUND;
    if (read_at(file, file->global_offset + low * DLG1_GLOBAL_SIZE,
                raw, sizeof(raw)) != MW_DLG1_OK)
        return MW_DLG1_BAD_FORMAT;
    if (mw_dlg1_read_string(file, read_u32(raw), candidate, sizeof(candidate)) != MW_DLG1_OK)
        return MW_DLG1_BAD_FORMAT;
    if (compare_folded(candidate, name) != 0)
        return MW_DLG1_NOT_FOUND;
    memcpy(value, raw + 4, sizeof(*value));
    return MW_DLG1_OK;
}

enum mw_dlg1_result mw_dlg1_read_string(const mw_dlg1_file *file,
                                         uint32_t offset,
                                         char *buffer,
                                         uint32_t capacity)
{
    FILE *stream;
    uint32_t position;
    if (!file || !file->stream || !buffer || capacity == 0 ||
        offset < file->string_offset || offset >= file->file_size)
        return MW_DLG1_BAD_FORMAT;
    stream = (FILE *)file->stream;
    if (fseek(stream, (long)offset, SEEK_SET) != 0)
        return MW_DLG1_IO_ERROR;
    for (position = 0; position + 1 < capacity && offset + position < file->file_size; ++position) {
        if (fread(buffer + position, 1, 1, stream) != 1)
            return MW_DLG1_IO_ERROR;
        if (buffer[position] == '\0')
            return MW_DLG1_OK;
    }
    buffer[position] = '\0';
    return offset + position >= file->file_size ? MW_DLG1_TRUNCATED : MW_DLG1_OK;
}
