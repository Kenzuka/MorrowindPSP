#ifndef MWPSP_CNT1_H
#define MWPSP_CNT1_H

#include <stdint.h>

#define MW_CNT1_STRING_CAPACITY 256

typedef struct mw_cnt1_file {
    void *stream;
    uint32_t file_size;
    uint32_t container_count;
    uint32_t stack_count;
    uint32_t table_offset;
    uint32_t stack_offset;
    uint32_t string_offset;
} mw_cnt1_file;

typedef struct mw_cnt1_container {
    uint32_t id_offset;
    uint32_t name_offset;
    uint32_t first_stack;
    uint32_t stack_count;
} mw_cnt1_container;

typedef struct mw_cnt1_stack {
    int32_t count;
    uint32_t item_id_offset;
} mw_cnt1_stack;

enum mw_cnt1_result {
    MW_CNT1_OK = 0,
    MW_CNT1_IO_ERROR = -1,
    MW_CNT1_BAD_FORMAT = -2,
    MW_CNT1_TRUNCATED = -3,
    MW_CNT1_NOT_FOUND = -4
};

enum mw_cnt1_result mw_cnt1_open(mw_cnt1_file *file, const char *path);
void mw_cnt1_close(mw_cnt1_file *file);
enum mw_cnt1_result mw_cnt1_find_container(const mw_cnt1_file *file,
                                            const char *id,
                                            mw_cnt1_container *container);
enum mw_cnt1_result mw_cnt1_read_container(const mw_cnt1_file *file,
                                            uint32_t index,
                                            mw_cnt1_container *container);
enum mw_cnt1_result mw_cnt1_read_stack(const mw_cnt1_file *file,
                                        uint32_t index,
                                        mw_cnt1_stack *stack);
enum mw_cnt1_result mw_cnt1_read_string(const mw_cnt1_file *file,
                                         uint32_t offset,
                                         char *text,
                                         uint32_t capacity);

#endif
