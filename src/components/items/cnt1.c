#include "components/items/cnt1.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define CNT1_HEADER_SIZE 20U
#define CNT1_CONTAINER_SIZE 16U
#define CNT1_STACK_SIZE 8U

static uint32_t read_u32(const unsigned char *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8)
        | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static enum mw_cnt1_result read_at(const mw_cnt1_file *file, uint32_t offset,
                                   void *buffer, uint32_t size)
{
    FILE *stream = (FILE *)file->stream;
    if (offset > file->file_size || size > file->file_size - offset)
        return MW_CNT1_TRUNCATED;
    if (fseek(stream, (long)offset, SEEK_SET) != 0)
        return MW_CNT1_IO_ERROR;
    return fread(buffer, 1, size, stream) == size ? MW_CNT1_OK : MW_CNT1_IO_ERROR;
}

enum mw_cnt1_result mw_cnt1_open(mw_cnt1_file *file, const char *path)
{
    unsigned char header[CNT1_HEADER_SIZE];
    FILE *stream;
    long length;
    uint64_t table_end, stack_end;
    if (!file || !path)
        return MW_CNT1_BAD_FORMAT;
    memset(file, 0, sizeof(*file));
    stream = fopen(path, "rb");
    if (!stream)
        return MW_CNT1_IO_ERROR;
    if (fseek(stream, 0, SEEK_END) != 0 || (length = ftell(stream)) < 0
        || (unsigned long)length > 0xffffffffUL || fseek(stream, 0, SEEK_SET) != 0) {
        fclose(stream);
        return MW_CNT1_IO_ERROR;
    }
    file->stream = stream;
    file->file_size = (uint32_t)length;
    if (file->file_size < CNT1_HEADER_SIZE
        || read_at(file, 0, header, sizeof(header)) != MW_CNT1_OK
        || memcmp(header, "CNT1", 4) != 0 || read_u32(header + 4) != 1) {
        mw_cnt1_close(file);
        return MW_CNT1_BAD_FORMAT;
    }
    file->container_count = read_u32(header + 8);
    file->stack_count = read_u32(header + 12);
    file->table_offset = read_u32(header + 16);
    table_end = (uint64_t)file->table_offset
        + (uint64_t)file->container_count * CNT1_CONTAINER_SIZE;
    stack_end = table_end + (uint64_t)file->stack_count * CNT1_STACK_SIZE;
    if (file->table_offset < CNT1_HEADER_SIZE || stack_end > file->file_size) {
        mw_cnt1_close(file);
        return MW_CNT1_BAD_FORMAT;
    }
    file->stack_offset = (uint32_t)table_end;
    file->string_offset = (uint32_t)stack_end;
    return MW_CNT1_OK;
}

void mw_cnt1_close(mw_cnt1_file *file)
{
    if (file && file->stream)
        fclose((FILE *)file->stream);
    if (file)
        memset(file, 0, sizeof(*file));
}

enum mw_cnt1_result mw_cnt1_read_container(const mw_cnt1_file *file,
                                            uint32_t index,
                                            mw_cnt1_container *container)
{
    unsigned char raw[CNT1_CONTAINER_SIZE];
    enum mw_cnt1_result result;
    if (!file || !file->stream || !container || index >= file->container_count)
        return MW_CNT1_BAD_FORMAT;
    result = read_at(file, file->table_offset + index * CNT1_CONTAINER_SIZE,
                     raw, sizeof(raw));
    if (result != MW_CNT1_OK)
        return result;
    container->id_offset = read_u32(raw);
    container->name_offset = read_u32(raw + 4);
    container->first_stack = read_u32(raw + 8);
    container->stack_count = read_u32(raw + 12);
    if (container->id_offset < file->string_offset
        || container->name_offset < file->string_offset
        || container->first_stack > file->stack_count
        || container->stack_count > file->stack_count - container->first_stack)
        return MW_CNT1_BAD_FORMAT;
    return MW_CNT1_OK;
}

enum mw_cnt1_result mw_cnt1_read_stack(const mw_cnt1_file *file,
                                        uint32_t index,
                                        mw_cnt1_stack *stack)
{
    unsigned char raw[CNT1_STACK_SIZE];
    enum mw_cnt1_result result;
    if (!file || !file->stream || !stack || index >= file->stack_count)
        return MW_CNT1_BAD_FORMAT;
    result = read_at(file, file->stack_offset + index * CNT1_STACK_SIZE,
                     raw, sizeof(raw));
    if (result != MW_CNT1_OK)
        return result;
    stack->count = (int32_t)read_u32(raw);
    stack->item_id_offset = read_u32(raw + 4);
    if (stack->count == 0 || stack->item_id_offset < file->string_offset)
        return MW_CNT1_BAD_FORMAT;
    return MW_CNT1_OK;
}

enum mw_cnt1_result mw_cnt1_read_string(const mw_cnt1_file *file,
                                         uint32_t offset,
                                         char *text,
                                         uint32_t capacity)
{
    FILE *stream;
    uint32_t i;
    if (!file || !file->stream || !text || capacity == 0
        || offset < file->string_offset || offset >= file->file_size)
        return MW_CNT1_BAD_FORMAT;
    stream = (FILE *)file->stream;
    if (fseek(stream, (long)offset, SEEK_SET) != 0)
        return MW_CNT1_IO_ERROR;
    for (i = 0; i + 1 < capacity && i < file->file_size - offset; ++i) {
        int value = fgetc(stream);
        if (value == EOF)
            return MW_CNT1_IO_ERROR;
        text[i] = (char)value;
        if (value == 0)
            return MW_CNT1_OK;
    }
    text[i] = '\0';
    return MW_CNT1_TRUNCATED;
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
    return *left == *right ? 0 : *left ? 1 : -1;
}

enum mw_cnt1_result mw_cnt1_find_container(const mw_cnt1_file *file,
                                            const char *id,
                                            mw_cnt1_container *container)
{
    uint32_t low = 0, high;
    if (!file || !file->stream || !id || !container)
        return MW_CNT1_BAD_FORMAT;
    high = file->container_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        mw_cnt1_container current;
        char current_id[MW_CNT1_STRING_CAPACITY];
        enum mw_cnt1_result result = mw_cnt1_read_container(file, middle, &current);
        if (result != MW_CNT1_OK)
            return result;
        result = mw_cnt1_read_string(file, current.id_offset,
                                     current_id, sizeof(current_id));
        if (result != MW_CNT1_OK)
            return result;
        {
            int comparison = compare_folded(current_id, id);
            if (comparison < 0)
                low = middle + 1;
            else if (comparison > 0)
                high = middle;
            else {
                *container = current;
                return MW_CNT1_OK;
            }
        }
    }
    return MW_CNT1_NOT_FOUND;
}
