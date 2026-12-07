#include "components/items/cnt1.h"

#include <stdio.h>
#include <string.h>

static void put_u32(FILE *file, uint32_t value)
{
    fputc((int)(value & 0xffu), file);
    fputc((int)((value >> 8) & 0xffu), file);
    fputc((int)((value >> 16) & 0xffu), file);
    fputc((int)((value >> 24) & 0xffu), file);
}

static void put_string(FILE *file, const char *value)
{
    fputs(value, file);
    fputc(0, file);
}

int main(void)
{
    const char *path = "/tmp/mwpsp-cnt1-test.bin";
    const uint32_t strings_offset = 44;
    FILE *stream = fopen(path, "wb");
    mw_cnt1_file file;
    mw_cnt1_container container;
    mw_cnt1_stack stack;
    char text[64];
    int ok;
    if (!stream) return 1;
    fwrite("CNT1", 1, 4, stream);
    put_u32(stream, 1);
    put_u32(stream, 1);
    put_u32(stream, 1);
    put_u32(stream, 20);
    put_u32(stream, strings_offset);
    put_u32(stream, strings_offset + 6);
    put_u32(stream, 0);
    put_u32(stream, 1);
    put_u32(stream, (uint32_t)-4);
    put_u32(stream, strings_offset + 12);
    put_string(stream, "crate");
    put_string(stream, "Crate");
    put_string(stream, "gold_001");
    fclose(stream);

    ok = mw_cnt1_open(&file, path) == MW_CNT1_OK
        && mw_cnt1_find_container(&file, "CRATE", &container) == MW_CNT1_OK
        && container.stack_count == 1
        && mw_cnt1_read_string(&file, container.name_offset, text,
                               sizeof(text)) == MW_CNT1_OK
        && strcmp(text, "Crate") == 0
        && mw_cnt1_read_stack(&file, 0, &stack) == MW_CNT1_OK
        && stack.count == -4
        && mw_cnt1_read_string(&file, stack.item_id_offset, text,
                               sizeof(text)) == MW_CNT1_OK
        && strcmp(text, "gold_001") == 0;
    mw_cnt1_close(&file);
    remove(path);
    if (!ok) {
        fprintf(stderr, "CNT1 container lookup failed\n");
        return 1;
    }
    puts("CNT1 container lookup passed");
    return 0;
}
