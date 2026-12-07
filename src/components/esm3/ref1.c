#include "components/esm3/ref1.h"

#include <stdio.h>
#include <string.h>

#define REF1_HEADER_SIZE 16u
#define REF1_VERSION 1u
#define REF1_FLAG_TELEPORT 0x01u

static uint32_t read_u32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8)
        | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t read_i32(const unsigned char *p)
{
    return (int32_t)read_u32(p);
}

static float read_f32(const unsigned char *p)
{
    uint32_t bits = read_u32(p);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static void copy_fixed(char *destination, size_t capacity,
                       const unsigned char *source, size_t source_size)
{
    size_t length = 0;
    if (capacity == 0) return;
    while (length < source_size && source[length] != '\0') ++length;
    if (length >= capacity) length = capacity - 1;
    memcpy(destination, source, length);
    destination[length] = '\0';
}

enum mw_ref1_result mw_ref1_load(const char *path,
                                  mw_esm3_cell_ref *references,
                                  uint32_t capacity, uint32_t *count)
{
    FILE *file;
    unsigned char header[REF1_HEADER_SIZE];
    unsigned char record[MW_REF1_RECORD_SIZE];
    uint32_t entry_count, record_size, i;

    if (path == NULL || references == NULL || count == NULL)
        return MW_REF1_IO_ERROR;
    *count = 0;
    file = fopen(path, "rb");
    if (file == NULL) return MW_REF1_IO_ERROR;
    if (fread(header, 1, sizeof(header), file) != sizeof(header)) {
        fclose(file);
        return MW_REF1_TRUNCATED;
    }
    if (memcmp(header, "REF1", 4) != 0
        || read_u32(header + 4) != REF1_VERSION
        || read_u32(header + 12) != MW_REF1_RECORD_SIZE) {
        fclose(file);
        return MW_REF1_BAD_FORMAT;
    }
    entry_count = read_u32(header + 8);
    record_size = read_u32(header + 12);
    if (entry_count > capacity) {
        fclose(file);
        return MW_REF1_LIMIT;
    }
    for (i = 0; i < entry_count; ++i) {
        mw_esm3_cell_ref *reference = &references[i];
        uint32_t flags;
        if (fread(record, 1, record_size, file) != record_size) {
            fclose(file);
            *count = 0;
            return MW_REF1_TRUNCATED;
        }
        memset(reference, 0, sizeof(*reference));
        copy_fixed(reference->object_id, sizeof(reference->object_id),
                   record, MW_REF1_OBJECT_CAPACITY);
        reference->reference_number = read_u32(record + 128);
        reference->content_file_index = read_u32(record + 132);
        reference->position[0] = read_f32(record + 136);
        reference->position[1] = read_f32(record + 140);
        reference->position[2] = read_f32(record + 144);
        reference->rotation[0] = read_f32(record + 148);
        reference->rotation[1] = read_f32(record + 152);
        reference->rotation[2] = read_f32(record + 156);
        reference->scale = read_f32(record + 160);
        flags = read_u32(record + 164);
        reference->has_teleport = (flags & REF1_FLAG_TELEPORT) != 0;
        copy_fixed(reference->teleport_cell,
                   sizeof(reference->teleport_cell), record + 168,
                   MW_REF1_CELL_CAPACITY);
        reference->teleport_position[0] = read_f32(record + 424);
        reference->teleport_position[1] = read_f32(record + 428);
        reference->teleport_position[2] = read_f32(record + 432);
        reference->teleport_rotation[0] = read_f32(record + 436);
        reference->teleport_rotation[1] = read_f32(record + 440);
        reference->teleport_rotation[2] = read_f32(record + 444);
        reference->count = read_i32(record + 448);
        if (reference->count <= 0) reference->count = 1;
    }
    fclose(file);
    *count = entry_count;
    return MW_REF1_OK;
}
