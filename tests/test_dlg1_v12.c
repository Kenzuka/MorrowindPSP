#include "components/dialogue/dlg1.h"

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
    const char *path = "/tmp/mwpsp-dlg1-v12.bin";
    const char *strings[6] = {
        "armed_guard", "test_race", "guard_class", "", "Armed Guard", ""
    };
    FILE *stream = fopen(path, "wb");
    mw_dlg1_file dialogue;
    mw_dlg1_speaker speaker;
    char weapon[64], ammunition[64];
    enum mw_dlg1_result result;
    uint32_t offset = 184;
    uint32_t weapon_offset, ammunition_offset;
    uint32_t i;
    int ok;
    memset(&speaker, 0, sizeof(speaker));
    if (!stream) return 1;
    fwrite("DLG1", 1, 4, stream);
    put_u32(stream, 12);
    put_u32(stream, 0);
    put_u32(stream, 0);
    put_u32(stream, 0);
    put_u32(stream, 1);
    put_u32(stream, 0);
    put_u32(stream, 0);
    put_u32(stream, 36);
    for (i = 0; i < 6; ++i) {
        put_u32(stream, offset);
        offset += (uint32_t)strlen(strings[i]) + 1;
    }
    weapon_offset = offset;
    ammunition_offset = weapon_offset + (uint32_t)strlen("iron_longsword") + 1;
    for (i = 0; i < 9; ++i) put_u32(stream, i == 3 ? 0 : 1);
    put_u32(stream, 0);
    put_u32(stream, 0);
    for (i = 0; i < 8; ++i) put_u32(stream, 40 + i);
    for (i = 0; i < 10; ++i) put_u32(stream, i == 0 ? 100 : 50);
    put_u32(stream, weapon_offset);
    put_u32(stream, ammunition_offset);
    for (i = 0; i < 6; ++i) put_string(stream, strings[i]);
    put_string(stream, "iron_longsword");
    put_string(stream, "iron_arrow");
    fclose(stream);

    result = mw_dlg1_open(&dialogue, path);
    ok = result == MW_DLG1_OK
        && mw_dlg1_read_speaker(&dialogue, 0, &speaker) == MW_DLG1_OK
        && speaker.weapon_id_offset == weapon_offset
        && speaker.ammunition_id_offset == ammunition_offset
        && mw_dlg1_read_string(&dialogue, speaker.weapon_id_offset,
                               weapon, sizeof(weapon)) == MW_DLG1_OK
        && mw_dlg1_read_string(&dialogue, speaker.ammunition_id_offset,
                               ammunition, sizeof(ammunition)) == MW_DLG1_OK
        && strcmp(weapon, "iron_longsword") == 0
        && strcmp(ammunition, "iron_arrow") == 0;
    mw_dlg1_close(&dialogue);
    remove(path);
    if (!ok) {
        fprintf(stderr, "DLG1 v12 NPC weapon IDs failed to read\n");
        return 1;
    }
    puts("DLG1 v12 NPC weapon IDs passed");
    return 0;
}
