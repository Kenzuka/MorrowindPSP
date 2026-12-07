#ifndef MWPSP_UI_FONT_H
#define MWPSP_UI_FONT_H

#include <stddef.h>
#include <stdint.h>

/* UIF1 glyph table written by tools/convert_ui.py; layout in docs/UI1.md. */
#define MW_UIF_HEADER_SIZE 18
#define MW_UIF_RECORD_SIZE 20
#define MW_UIF_SLOT_COUNT 256
#define MW_UIF_UNMAPPED 0xFFu
#define MW_UIF_SIZE (MW_UIF_HEADER_SIZE + MW_UIF_SLOT_COUNT * MW_UIF_RECORD_SIZE + 256)

typedef struct mw_ui_glyph {
    uint16_t x, y, w, h;
    float advance;
    float bearing;
    float baseline;
} mw_ui_glyph;

typedef struct mw_ui_font {
    float line_height;
    uint16_t atlas_width;
    uint16_t atlas_height;
    mw_ui_glyph glyphs[MW_UIF_SLOT_COUNT];
    uint8_t char_map[256];
} mw_ui_font;

enum mw_ui_result {
    MW_UI_OK = 0,
    MW_UI_BAD_FORMAT = -1
};

enum mw_ui_result mw_ui_font_parse(mw_ui_font *font, const unsigned char *data,
                                   size_t size);
/* Glyph drawn for a CP1252 byte, or NULL when the font does not draw it. */
const mw_ui_glyph *mw_ui_font_glyph(const mw_ui_font *font, unsigned char byte);
float mw_ui_font_advance(const mw_ui_font *font, unsigned char byte);
/* Splits text at newlines and at spaces, so each line fits within width pixels.
   A word longer than width is broken where it overflows. Returns the number of
   lines written, at most limit. */
unsigned int mw_ui_font_wrap(const mw_ui_font *font, const char *text, float width,
                             unsigned int *starts, unsigned int *lengths,
                             unsigned int limit);

#endif
