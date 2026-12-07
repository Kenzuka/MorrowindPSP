#include "components/ui/font.h"

#include <string.h>

static uint16_t read_u16(const unsigned char *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static float read_f32(const unsigned char *p)
{
    uint32_t bits = (uint32_t)p[0] | ((uint32_t)p[1] << 8)
        | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

enum mw_ui_result mw_ui_font_parse(mw_ui_font *font, const unsigned char *data,
                                   size_t size)
{
    uint16_t version, glyph_count;
    unsigned int slot;
    if (font == NULL || data == NULL || size != MW_UIF_SIZE
        || memcmp(data, "UIF1", 4) != 0)
        return MW_UI_BAD_FORMAT;
    version = read_u16(data + 4);
    font->atlas_width = read_u16(data + 6);
    font->atlas_height = read_u16(data + 8);
    glyph_count = read_u16(data + 10);
    font->line_height = read_f32(data + 14);
    if (version != 1 || glyph_count != MW_UIF_SLOT_COUNT
        || font->atlas_width == 0 || font->atlas_height == 0
        || !(font->line_height > 0.0f))
        return MW_UI_BAD_FORMAT;
    for (slot = 0; slot < MW_UIF_SLOT_COUNT; ++slot) {
        const unsigned char *record = data + MW_UIF_HEADER_SIZE + slot * MW_UIF_RECORD_SIZE;
        mw_ui_glyph *glyph = &font->glyphs[slot];
        glyph->x = read_u16(record);
        glyph->y = read_u16(record + 2);
        glyph->w = read_u16(record + 4);
        glyph->h = read_u16(record + 6);
        glyph->advance = read_f32(record + 8);
        glyph->bearing = read_f32(record + 12);
        glyph->baseline = read_f32(record + 16);
        if ((unsigned int)glyph->x + glyph->w > font->atlas_width
            || (unsigned int)glyph->y + glyph->h > font->atlas_height
            || !(glyph->advance >= 0.0f))
            return MW_UI_BAD_FORMAT;
    }
    memcpy(font->char_map,
           data + MW_UIF_HEADER_SIZE + MW_UIF_SLOT_COUNT * MW_UIF_RECORD_SIZE, 256);
    return MW_UI_OK;
}

const mw_ui_glyph *mw_ui_font_glyph(const mw_ui_font *font, unsigned char byte)
{
    uint8_t slot;
    if (font == NULL) return NULL;
    slot = font->char_map[byte];
    if (slot == MW_UIF_UNMAPPED) return NULL;
    return &font->glyphs[slot];
}

float mw_ui_font_advance(const mw_ui_font *font, unsigned char byte)
{
    const mw_ui_glyph *glyph = mw_ui_font_glyph(font, byte);
    return glyph != NULL ? glyph->advance : 0.0f;
}

unsigned int mw_ui_font_wrap(const mw_ui_font *font, const char *text, float width,
                             unsigned int *starts, unsigned int *lengths,
                             unsigned int limit)
{
    unsigned int count = 0;
    const char *paragraph = text;
    if (font == NULL || text == NULL || starts == NULL || lengths == NULL)
        return 0;
    for (;;) {
        const char *newline = strchr(paragraph, '\n');
        unsigned int paragraph_length = newline != NULL
            ? (unsigned int)(newline - paragraph) : (unsigned int)strlen(paragraph);
        unsigned int base = (unsigned int)(paragraph - text);
        unsigned int line_start = 0, position = 0, space = 0;
        int has_space = 0;
        float line_width = 0.0f;
        if (paragraph_length == 0) {
            if (count >= limit) break;
            starts[count] = base;
            lengths[count++] = 0;
        }
        while (position < paragraph_length && count < limit) {
            float advance = mw_ui_font_advance(font, (unsigned char)paragraph[position]);
            if (line_width + advance > width && position > line_start) {
                unsigned int end = has_space ? space : position;
                unsigned int next = has_space ? space + 1 : position;
                starts[count] = base + line_start;
                lengths[count++] = end - line_start;
                line_start = next;
                position = next;
                line_width = 0.0f;
                has_space = 0;
                continue;
            }
            if (paragraph[position] == ' ') {
                space = position;
                has_space = 1;
            }
            line_width += advance;
            ++position;
        }
        if (paragraph_length != 0 && count < limit) {
            starts[count] = base + line_start;
            lengths[count++] = paragraph_length - line_start;
        }
        if (newline == NULL || count >= limit) break;
        paragraph = newline + 1;
    }
    return count;
}
