#include "components/dialogue/select.h"

#include <stdio.h>
#include <string.h>

static void put_u32(FILE *file, uint32_t value)
{
    fputc((int)(value & 0xffu), file);
    fputc((int)((value >> 8) & 0xffu), file);
    fputc((int)((value >> 16) & 0xffu), file);
    fputc((int)((value >> 24) & 0xffu), file);
}

static int item_lookup(void *userdata, uint8_t kind, uint16_t function,
                       const char *name, float *value)
{
    int *count = (int *)userdata;
    if (kind != '1' || function != 77 || strcmp(name, "gold_001") != 0)
        return -1;
    *value = (float)*count;
    return 1;
}

static int write_dialogue(const char *path)
{
    FILE *file = fopen(path, "wb");
    uint32_t string_offset = 120;
    uint32_t text_offset = string_offset + 9;
    uint32_t empty_offset = text_offset + 5;
    uint32_t info_offset = empty_offset + 1;
    uint32_t item_offset = info_offset + 10;
    unsigned i;
    if (!file)
        return 0;
    fwrite("DLG1", 1, 4, file);
    put_u32(file, 13);
    put_u32(file, 1);
    put_u32(file, 1);
    put_u32(file, 1);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 36);
    put_u32(file, string_offset);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 1);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 0);
    fputc('1', file);
    fputc('3', file);
    fputc(77, file);
    fputc(0, file);
    {
        float minimum_count = 1.0f;
        fwrite(&minimum_count, sizeof(minimum_count), 1, file);
    }
    put_u32(file, item_offset);
    fwrite("Greeting\0", 1, 9, file);
    fwrite("Text\0", 1, 5, file);
    fwrite("\0", 1, 1, file);
    fwrite("info_test\0", 1, 10, file);
    fwrite("gold_001\0", 1, 9, file);
    fclose(file);

    /* Fill response row and topic row at their fixed table offsets. */
    file = fopen(path, "r+b");
    if (!file)
        return 0;
    fseek(file, 36, SEEK_SET);
    put_u32(file, string_offset);
    put_u32(file, 0);
    put_u32(file, 0);
    put_u32(file, 1);
    fseek(file, 52, SEEK_SET);
    put_u32(file, text_offset);
    put_u32(file, empty_offset);
    put_u32(file, 0);
    put_u32(file, 1);
    put_u32(file, 0);
    for (i = 0; i < 5; ++i)
        put_u32(file, empty_offset);
    put_u32(file, (uint32_t)-1);
    put_u32(file, (uint32_t)-1);
    put_u32(file, info_offset);
    put_u32(file, 0);
    fclose(file);
    return 1;
}

int main(void)
{
    const char *path = "/tmp/mwpsp-dialogue-item-condition.dlg";
    mw_dlg1_file file;
    mw_dlg1_topic topic;
    mw_dialogue_query query;
    uint32_t response_index = 99;
    int inventory_count = 1;
    int ok = 0;
    memset(&query, 0, sizeof(query));
    query.choice = -1;
    query.condition_lookup = item_lookup;
    query.userdata = &inventory_count;
    if (!write_dialogue(path) || mw_dlg1_open(&file, path) != MW_DLG1_OK)
        return 1;
    if (mw_dlg1_read_topic(&file, 0, &topic) == MW_DLG1_OK
        && mw_dialogue_select_response(&file, &topic, &query, &response_index) == MW_DLG1_OK
        && response_index == 0) {
        inventory_count = 0;
        ok = mw_dialogue_select_response(&file, &topic, &query,
                                         &response_index) == MW_DLG1_NOT_FOUND;
    }
    mw_dlg1_close(&file);
    remove(path);
    if (!ok) {
        fprintf(stderr, "Dialogue Item condition selection failed\n");
        return 1;
    }
    puts("Dialogue Item condition selection passed");
    return 0;
}
