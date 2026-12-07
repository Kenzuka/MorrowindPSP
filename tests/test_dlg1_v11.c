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
    const char *path = "/tmp/mwpsp-dlg1-v11.bin";
    FILE *stream = fopen(path, "wb");
    mw_dlg1_file dialogue;
    mw_dlg1_speaker speaker;
    uint32_t offset = 176;
    uint32_t i;
    int ok;
    if (!stream) return 1;
    fwrite("DLG1", 1, 4, stream);
    put_u32(stream, 11);
    put_u32(stream, 0);
    put_u32(stream, 0);
    put_u32(stream, 0);
    put_u32(stream, 1);
    put_u32(stream, 0);
    put_u32(stream, 0);
    put_u32(stream, 36);
    for (i = 0; i < 6; ++i) {
        put_u32(stream, offset);
        offset += i == 0 ? 9 : i == 1 ? 10 : i == 2 ? 11 : i == 4 ? 9 : 1;
    }
    for (i = 0; i < 9; ++i) put_u32(stream, i == 3 ? 1 : 0);
    put_u32(stream, 0);
    put_u32(stream, 0);
    for (i = 0; i < 8; ++i) put_u32(stream, 20 + i);
    put_u32(stream, 84);
    put_u32(stream, 220);
    put_u32(stream, 0);
    put_u32(stream, 65);
    put_u32(stream, 4); put_u32(stream, 9);
    put_u32(stream, 3); put_u32(stream, 7);
    put_u32(stream, 2); put_u32(stream, 6);
    put_string(stream, "test_cliff_racer");
    put_string(stream, "test_race");
    put_string(stream, "test_class");
    put_string(stream, "");
    put_string(stream, "Test Creature");
    put_string(stream, "");
    fclose(stream);

    ok = mw_dlg1_open(&dialogue, path) == MW_DLG1_OK
        && mw_dlg1_read_speaker(&dialogue, 0, &speaker) == MW_DLG1_OK
        && speaker.creature == 1 && speaker.health == 84
        && speaker.fatigue == 220 && speaker.creature_combat == 65
        && speaker.attributes[3] == 23
        && speaker.creature_attacks[0][0] == 4
        && speaker.creature_attacks[0][1] == 9
        && speaker.creature_attacks[2][0] == 2
        && speaker.creature_attacks[2][1] == 6;
    mw_dlg1_close(&dialogue);
    remove(path);
    if (!ok) {
        fprintf(stderr, "DLG1 v11 creature combat data failed to read\n");
        return 1;
    }
    puts("DLG1 v11 creature combat data passed");
    return 0;
}
