#include "components/ui/font.h"

#include <stdio.h>
#include <string.h>

static void put_u16(unsigned char *p, unsigned int value)
{
    p[0] = (unsigned char)(value & 0xffu);
    p[1] = (unsigned char)((value >> 8) & 0xffu);
}

static void put_f32(unsigned char *p, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    p[0] = (unsigned char)(bits & 0xffu);
    p[1] = (unsigned char)((bits >> 8) & 0xffu);
    p[2] = (unsigned char)((bits >> 16) & 0xffu);
    p[3] = (unsigned char)((bits >> 24) & 0xffu);
}

/* A: 8 wide, B: 8 wide, space: 4 wide and no ink, slot 0x21 ("!"): 6 wide. */
static void build_table(unsigned char *data)
{
    unsigned int slot;
    memset(data, 0, MW_UIF_SIZE);
    memcpy(data, "UIF1", 4);
    put_u16(data + 4, 1);
    put_u16(data + 6, 256);
    put_u16(data + 8, 256);
    put_u16(data + 10, 256);
    put_f32(data + 14, 16.0f);
    for (slot = 0; slot < MW_UIF_SLOT_COUNT; ++slot) {
        unsigned char *record = data + MW_UIF_HEADER_SIZE + slot * MW_UIF_RECORD_SIZE;
        put_u16(record, 16 * (slot % 16));
        put_u16(record + 2, 16 * (slot / 16));
        put_u16(record + 4, 8);
        put_u16(record + 6, 12);
        put_f32(record + 8, 8.0f);
        put_f32(record + 12, 0.0f);
        put_f32(record + 16, 2.0f);
    }
    /* The space glyph keeps its advance, but has no ink box. */
    {
        unsigned char *space = data + MW_UIF_HEADER_SIZE + 0x20 * MW_UIF_RECORD_SIZE;
        put_u16(space + 4, 0);
        put_u16(space + 6, 0);
        put_f32(space + 8, 4.0f);
    }
    {
        unsigned char *map = data + MW_UIF_HEADER_SIZE + MW_UIF_SLOT_COUNT * MW_UIF_RECORD_SIZE;
        memset(map, 0xff, 256);
        map['A'] = 'A';
        map['B'] = 'B';
        map[' '] = 0x20;
    }
}

static int check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "ui font: %s\n", message);
        return 0;
    }
    return 1;
}

static int wrap_check(const mw_ui_font *font, const char *text, float width,
                      unsigned int limit, unsigned int expect_count,
                      const unsigned int *expect_starts, const unsigned int *expect_lengths)
{
    unsigned int starts[32], lengths[32], count, i;
    count = mw_ui_font_wrap(font, text, width, starts, lengths, limit);
    if (count != expect_count) return 0;
    for (i = 0; i < count; ++i)
        if (starts[i] != expect_starts[i] || lengths[i] != expect_lengths[i]) return 0;
    return 1;
}

int main(int argc, char **argv)
{
    unsigned char table[MW_UIF_SIZE];
    unsigned char broken[MW_UIF_SIZE];
    mw_ui_font font;
    const mw_ui_glyph *glyph;
    unsigned int split_starts[2] = {0, 5}, split_lengths[2] = {4, 4};
    unsigned int hard_starts[2] = {0, 5}, hard_lengths[2] = {5, 3};
    unsigned int newline_starts[2] = {0, 3}, newline_lengths[2] = {2, 2};
    unsigned int blank_starts[3] = {0, 1, 2}, blank_lengths[3] = {0, 0, 1};

    build_table(table);
    if (!check(mw_ui_font_parse(&font, table, sizeof(table)) == MW_UI_OK, "valid table parses"))
        return 1;
    glyph = mw_ui_font_glyph(&font, 'A');
    if (!check(glyph != NULL && glyph->w == 8 && glyph->h == 12 && glyph->advance == 8.0f
               && glyph->baseline == 2.0f && font.line_height == 16.0f,
               "glyph fields and line height are read"))
        return 1;
    if (!check(mw_ui_font_advance(&font, ' ') == 4.0f && mw_ui_font_glyph(&font, ' ')->w == 0,
               "a space keeps its advance without ink"))
        return 1;
    if (!check(mw_ui_font_glyph(&font, 'C') == NULL && mw_ui_font_advance(&font, 'C') == 0.0f,
               "unmapped bytes draw nothing and advance zero"))
        return 1;

    memcpy(broken, table, sizeof(table));
    memcpy(broken, "UIF2", 4);
    if (!check(mw_ui_font_parse(&font, broken, sizeof(broken)) == MW_UI_BAD_FORMAT,
               "wrong magic is rejected"))
        return 1;
    memcpy(broken, table, sizeof(table));
    put_u16(broken + 4, 2);
    if (!check(mw_ui_font_parse(&font, broken, sizeof(broken)) == MW_UI_BAD_FORMAT,
               "unknown version is rejected"))
        return 1;
    memcpy(broken, table, sizeof(table));
    put_u16(broken + MW_UIF_HEADER_SIZE + 0 * MW_UIF_RECORD_SIZE, 250);
    if (!check(mw_ui_font_parse(&font, broken, sizeof(broken)) == MW_UI_BAD_FORMAT,
               "a glyph box outside the atlas is rejected"))
        return 1;
    if (!check(mw_ui_font_parse(&font, table, sizeof(table) - 1) == MW_UI_BAD_FORMAT,
               "a truncated table is rejected"))
        return 1;

    /* Eight pixels per letter, four per space, width 40: "AAAA BBBB" breaks at
       the space because the next letter would exceed the width. */
    if (!check(mw_ui_font_parse(&font, table, sizeof(table)) == MW_UI_OK, "reparse"))
        return 1;
    if (!check(wrap_check(&font, "AAAA BBBB", 40.0f, 32, 2, split_starts, split_lengths),
               "lines break at a space that fits"))
        return 1;
    if (!check(wrap_check(&font, "AAAAAAAA", 40.0f, 32, 2, hard_starts, hard_lengths),
               "a long word breaks where it overflows"))
        return 1;
    if (!check(wrap_check(&font, "AB\nCD", 400.0f, 32, 2, newline_starts, newline_lengths),
               "newlines start a new line"))
        return 1;
    if (!check(wrap_check(&font, "\n\nA", 400.0f, 32, 3, blank_starts, blank_lengths),
               "blank lines are kept"))
        return 1;
    if (!check(wrap_check(&font, "AAAAAAAA", 40.0f, 1, 1, hard_starts, hard_lengths),
               "the line limit is respected"))
        return 1;

    if (argc == 2) {
        FILE *file = fopen(argv[1], "rb");
        unsigned char data[MW_UIF_SIZE];
        size_t read = file != NULL ? fread(data, 1, sizeof(data), file) : 0;
        if (file != NULL) fclose(file);
        if (!check(read == sizeof(data) && mw_ui_font_parse(&font, data, read) == MW_UI_OK,
                   "converted font.uif parses"))
            return 1;
        if (!check(font.line_height > 0.0f && mw_ui_font_advance(&font, 'A') > 0.0f,
                   "converted font has A"))
            return 1;
        printf("converted font: line %.1f, atlas %ux%u\n", font.line_height,
               font.atlas_width, font.atlas_height);
    }
    puts("ui font parse and wrap passed");
    return 0;
}
