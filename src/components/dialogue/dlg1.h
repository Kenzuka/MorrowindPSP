#ifndef MWPSP_DLG1_H
#define MWPSP_DLG1_H

#include <stdint.h>

typedef struct mw_dlg1_file {
    void *stream;
    uint32_t file_size;
    uint32_t version;
    uint32_t speaker_record_size;
    uint32_t topic_count;
    uint32_t response_count;
    uint32_t condition_count;
    uint32_t speaker_count;
    uint32_t global_count;
    uint32_t topic_reference_count;
    uint32_t topic_offset;
    uint32_t response_offset;
    uint32_t condition_offset;
    uint32_t speaker_offset;
    uint32_t topic_reference_offset;
    uint32_t global_offset;
    uint32_t string_offset;
} mw_dlg1_file;

typedef struct mw_dlg1_topic {
    uint32_t name_offset;
    uint32_t type;
    uint32_t first_response;
    uint32_t response_count;
} mw_dlg1_topic;

typedef struct mw_dlg1_response {
    uint32_t text_offset;
    uint32_t sound_offset;
    uint32_t first_condition;
    uint32_t condition_count;
    int32_t disposition;
    uint32_t speaker_filter_offsets[5];
    int32_t sex;
    int32_t rank;
    uint32_t info_id_offset;
    uint32_t flags;
} mw_dlg1_response;

typedef struct mw_dlg1_condition {
    uint8_t kind;
    uint8_t op;
    uint16_t function;
    float value;
    uint32_t name_offset;
} mw_dlg1_condition;

typedef struct mw_dlg1_speaker {
    uint32_t id_offset;
    uint32_t race_offset;
    uint32_t class_offset;
    uint32_t faction_offset;
    uint32_t name_offset;
    uint32_t script_id_offset;
    int32_t sex;
    int32_t rank;
    int32_t disposition;
    int32_t creature;
    int32_t level;
    int32_t fight;
    int32_t hello;
    int32_t alarm;
    int32_t flee;
    uint32_t first_topic;
    uint32_t topic_count;
    int32_t attributes[8];
    int32_t health;
    int32_t fatigue;
    int32_t hand_to_hand;
    int32_t creature_combat;
    int32_t creature_attacks[3][2];
    uint32_t weapon_id_offset;
    uint32_t ammunition_id_offset;
    int32_t ammunition_count;
} mw_dlg1_speaker;

typedef struct mw_dlg1_global {
    uint32_t name_offset;
    float value;
} mw_dlg1_global;

enum mw_dlg1_result {
    MW_DLG1_OK = 0,
    MW_DLG1_IO_ERROR = -1,
    MW_DLG1_BAD_FORMAT = -2,
    MW_DLG1_TRUNCATED = -3,
    MW_DLG1_NOT_FOUND = -4
};

/* Opens and validates a DLG1 package while retaining only its file handle. */
enum mw_dlg1_result mw_dlg1_open(mw_dlg1_file *file, const char *path);
void mw_dlg1_close(mw_dlg1_file *file);
enum mw_dlg1_result mw_dlg1_find_topic(const mw_dlg1_file *file,
                                        const char *name,
                                        mw_dlg1_topic *topic);
enum mw_dlg1_result mw_dlg1_read_topic(const mw_dlg1_file *file,
                                        uint32_t index,
                                        mw_dlg1_topic *topic);
enum mw_dlg1_result mw_dlg1_read_response(const mw_dlg1_file *file,
                                           uint32_t index,
                                           mw_dlg1_response *response);
enum mw_dlg1_result mw_dlg1_read_condition(const mw_dlg1_file *file,
                                            uint32_t index,
                                            mw_dlg1_condition *condition);
enum mw_dlg1_result mw_dlg1_read_speaker(const mw_dlg1_file *file,
                                          uint32_t index,
                                          mw_dlg1_speaker *speaker);
enum mw_dlg1_result mw_dlg1_find_speaker(const mw_dlg1_file *file,
                                          const char *id,
                                          mw_dlg1_speaker *speaker);
enum mw_dlg1_result mw_dlg1_find_global(const mw_dlg1_file *file,
                                         const char *name,
                                         float *value);
enum mw_dlg1_result mw_dlg1_read_speaker_topic(const mw_dlg1_file *file,
                                                uint32_t index,
                                                uint32_t *topic_index);
/* Reads an absolute-offset, NUL-terminated package string with truncation. */
enum mw_dlg1_result mw_dlg1_read_string(const mw_dlg1_file *file,
                                         uint32_t offset,
                                         char *buffer,
                                         uint32_t capacity);

#endif
