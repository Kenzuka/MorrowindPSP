#include "components/esm3/ref1.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define HEADER_SIZE 16u

static void put_u32(unsigned char *p, uint32_t value)
{
    p[0] = (unsigned char)(value & 0xff);
    p[1] = (unsigned char)((value >> 8) & 0xff);
    p[2] = (unsigned char)((value >> 16) & 0xff);
    p[3] = (unsigned char)((value >> 24) & 0xff);
}

static void put_f32(unsigned char *p, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    put_u32(p, bits);
}

static void put_string(unsigned char *p, size_t capacity, const char *value)
{
    size_t length = strlen(value);
    if (length >= capacity) length = capacity - 1;
    memset(p, 0, capacity);
    memcpy(p, value, length);
}

int main(int argc, char **argv)
{
    FILE *file;
    unsigned char header[HEADER_SIZE];
    unsigned char record[MW_REF1_RECORD_SIZE];
    mw_esm3_cell_ref references[4];
    uint32_t count = 0;

    assert(argc == 2);
    file = fopen(argv[1], "wb");
    assert(file != NULL);
    memcpy(header, "REF1", 4);
    put_u32(header + 4, 1);
    put_u32(header + 8, 2);
    put_u32(header + 12, MW_REF1_RECORD_SIZE);
    assert(fwrite(header, 1, sizeof(header), file) == sizeof(header));

    memset(record, 0, sizeof(record));
    put_string(record, MW_REF1_OBJECT_CAPACITY, "chargen boat guard 3");
    put_u32(record + 128, 421291);
    put_u32(record + 132, 0);
    put_f32(record + 136, -92.0f);
    put_f32(record + 140, -264.0f);
    put_f32(record + 144, 124.0f);
    put_f32(record + 148, 0.0f);
    put_f32(record + 152, 0.0f);
    put_f32(record + 156, 0.07f);
    put_f32(record + 160, 1.0f);
    put_u32(record + 164, 0);
    put_u32(record + 448, 1);
    assert(fwrite(record, 1, sizeof(record), file) == sizeof(record));

    memset(record, 0, sizeof(record));
    put_string(record, MW_REF1_OBJECT_CAPACITY, "chargen_shipdoor");
    put_u32(record + 128, 397569);
    put_u32(record + 132, 0);
    put_f32(record + 136, 79.0f);
    put_f32(record + 140, -28.0f);
    put_f32(record + 144, 336.0f);
    put_f32(record + 148, 0.0f);
    put_f32(record + 152, 3.14f);
    put_f32(record + 156, 3.14f);
    put_f32(record + 160, 1.0f);
    put_u32(record + 164, 1);
    put_string(record + 168, MW_REF1_CELL_CAPACITY, "Seyda Neen");
    put_f32(record + 424, -8481.0f);
    put_f32(record + 428, -73626.0f);
    put_f32(record + 432, 319.0f);
    put_f32(record + 436, 0.0f);
    put_f32(record + 440, 0.0f);
    put_f32(record + 444, 0.785f);
    put_u32(record + 448, 1);
    assert(fwrite(record, 1, sizeof(record), file) == sizeof(record));
    fclose(file);

    assert(mw_ref1_load(argv[1], references, 4, &count) == MW_REF1_OK);
    assert(count == 2);
    assert(strcmp(references[0].object_id, "chargen boat guard 3") == 0);
    assert(references[0].reference_number == 421291);
    assert(fabsf(references[0].position[0] + 92.0f) < 0.001f);
    assert(references[0].count == 1);
    assert(strcmp(references[1].object_id, "chargen_shipdoor") == 0);
    assert(references[1].has_teleport);
    assert(strcmp(references[1].teleport_cell, "Seyda Neen") == 0);
    assert(fabsf(references[1].teleport_position[2] - 319.0f) < 0.001f);

    /* Too-small output is a limit, not a partial load. */
    assert(mw_ref1_load(argv[1], references, 1, &count) == MW_REF1_LIMIT);

    file = fopen(argv[1], "r+b");
    assert(file != NULL);
    assert(fputc('X', file) != EOF);
    fclose(file);
    assert(mw_ref1_load(argv[1], references, 4, &count)
           == MW_REF1_BAD_FORMAT);

    puts("REF1 parser: ok");
    return 0;
}
