#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define PMS_MAX_FILE_SIZE (16u * 1024u * 1024u)
#define PMS_MAX_VERTICES 300000u
#define PMS_MAX_INDICES 1200000u

static uint16_t read_u16(const unsigned char *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8)
        | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int fail(const char *why, uint32_t batch, size_t cursor,
                uint32_t vertices, uint32_t indices)
{
    printf("FAIL: %s batch=%u cursor=%lu vertices=%lu indices=%lu\n",
           why, (unsigned)batch, (unsigned long)cursor,
           (unsigned long)vertices, (unsigned long)indices);
    return 1;
}

int main(int argc, char **argv)
{
    FILE *file;
    unsigned char *data;
    long file_size;
    uint16_t version, batch_count;
    uint32_t total_vertices, total_indices;
    uint32_t vertex_cursor = 0, index_cursor = 0;
    size_t cursor = 16;
    uint32_t b;

    if (argc != 2) {
        fprintf(stderr, "usage: %s cell.pms\n", argv[0]);
        return 2;
    }
    file = fopen(argv[1], "rb");
    if (file == NULL) return fail("open", 0, 0, 0, 0);
    if (fseek(file, 0, SEEK_END) != 0 || (file_size = ftell(file)) < 16
        || file_size > (long)PMS_MAX_FILE_SIZE || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return fail("size", 0, 0, 0, 0);
    }
    data = (unsigned char *)malloc((size_t)file_size);
    if (data == NULL || fread(data, 1, (size_t)file_size, file) != (size_t)file_size) {
        free(data);
        fclose(file);
        return fail("read", 0, 0, 0, 0);
    }
    fclose(file);

    if (memcmp(data, "PMS1", 4) != 0) {
        free(data);
        return fail("magic", 0, 0, 0, 0);
    }
    version = read_u16(data + 4);
    if (version != 1 && version != 2) {
        free(data);
        return fail("version", 0, 0, 0, 0);
    }
    batch_count = read_u16(data + 6);
    total_vertices = read_u32(data + 8);
    total_indices = read_u32(data + 12);
    if (batch_count == 0 || total_vertices == 0
        || total_vertices > PMS_MAX_VERTICES || total_indices > PMS_MAX_INDICES) {
        free(data);
        return fail("header-counts", 0, 0, total_vertices, total_indices);
    }

    for (b = 0; b < batch_count; ++b) {
        const unsigned char *header;
        uint16_t texture_length;
        uint32_t batch_vertices, batch_indices;
        if (cursor + 56 > (size_t)file_size) {
            free(data);
            return fail("batch-header-truncated", b, cursor, vertex_cursor, index_cursor);
        }
        header = data + cursor;
        texture_length = read_u16(header);
        batch_vertices = read_u32(header + 4);
        batch_indices = read_u32(header + 8);
        if (read_u16(header + 14) != 0 || batch_vertices > 0xFFFFu
            || batch_indices % 3 != 0
            || vertex_cursor + batch_vertices > total_vertices
            || index_cursor + batch_indices > total_indices) {
            free(data);
            return fail("batch-header-values", b, cursor, vertex_cursor, index_cursor);
        }
        cursor += 56;
        if (cursor + texture_length > (size_t)file_size) {
            free(data);
            return fail("texture-truncated", b, cursor, vertex_cursor, index_cursor);
        }
        if (texture_length >= 256) {
            free(data);
            return fail("texture-length", b, cursor, vertex_cursor, index_cursor);
        }
        cursor += texture_length;
        cursor = (cursor + 3u) & ~(size_t)3u;
        if (cursor + (size_t)batch_vertices * 16u
                + (size_t)batch_indices * 2u > (size_t)file_size) {
            free(data);
            return fail("geometry-truncated", b, cursor, vertex_cursor, index_cursor);
        }
        for (uint32_t i = 0; i < batch_indices; ++i) {
            uint16_t value = read_u16(data + cursor
                + (size_t)batch_vertices * 16u + (size_t)i * 2u);
            if (value >= batch_vertices) {
                free(data);
                return fail("index-out-of-range", b, cursor, vertex_cursor, index_cursor);
            }
        }
        cursor += (size_t)batch_vertices * 16u;
        cursor += (size_t)batch_indices * 2u;
        cursor = (cursor + 3u) & ~(size_t)3u;
        vertex_cursor += batch_vertices;
        index_cursor += batch_indices;
    }
    if (cursor != (size_t)file_size) {
        free(data);
        return fail("trailing-bytes", batch_count, cursor, vertex_cursor, index_cursor);
    }
    if (vertex_cursor != total_vertices || index_cursor != total_indices) {
        free(data);
        return fail("total-mismatch", batch_count, cursor, vertex_cursor, index_cursor);
    }
    printf("OK: version=%u batches=%u vertices=%u indices=%u size=%ld\n",
           (unsigned)version, (unsigned)batch_count,
           (unsigned)total_vertices, (unsigned)total_indices, file_size);
    free(data);
    return 0;
}
