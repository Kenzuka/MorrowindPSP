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
    const char *path = "/tmp/mwpsp-dlg1-v10.bin";
    FILE *stream = fopen(path, "wb");
    mw_dlg1_file dialogue;
    mw_dlg1_speaker speaker;
    uint32_t offset = 148;
    uint32_t i;
    int ok;
    if (!stream) return 1;
    fwrite("DLG1", 1, 4, stream);
    put_u32(stream, 10); /* version */
    put_u32(stream, 0); /* topics */
    put_u32(stream, 0); /* responses */
    put_u32(stream, 0); /* conditions */
    put_u32(stream, 1); /* speakers */
    put_u32(stream, 0); /* globals */
    put_u32(stream, 0); /* topic links */
    put_u32(stream, 36); /* topic offset */
    for (i = 0; i < 6; ++i) {
        put_u32(stream, offset);
        offset += i == 0 ? 9 : i == 1 ? 10 : i == 2 ? 11 : i == 4 ? 9 : 1;
    }
    for (i = 0; i < 9; ++i) put_u32(stream, i == 3 ? 0 : 1);
    put_u32(stream, 0); /* first topic */
    put_u32(stream, 0); /* topic count */
    for (i = 0; i < 8; ++i) put_u32(stream, 40 + i);
    put_u32(stream, 73); /* health */
    put_u32(stream, 154); /* fatigue */
    put_u32(stream, 37); /* Hand-to-Hand */
    put_string(stream, "test_npc");
    put_string(stream, "test_race");
    put_string(stream, "test_class");
    put_string(stream, "");
    put_string(stream, "Test NPC");
    put_string(stream, "");
    fclose(stream);

    ok = mw_dlg1_open(&dialogue, path) == MW_DLG1_OK
        && mw_dlg1_read_speaker(&dialogue, 0, &speaker) == MW_DLG1_OK
        && speaker.health == 73 && speaker.fatigue == 154
        && speaker.hand_to_hand == 37 && speaker.attributes[3] == 43;
    mw_dlg1_close(&dialogue);
    remove(path);
    if (!ok) {
        fprintf(stderr, "DLG1 v10 NPC combat stats failed to read\n");
        return 1;
    }
    puts("DLG1 v10 NPC combat stats passed");
    return 0;
}
