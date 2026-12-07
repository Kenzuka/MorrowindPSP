#ifndef MW_UI_TITLE_LAYOUT_H
#define MW_UI_TITLE_LAYOUT_H

#include <stdint.h>

#define MW_UI_TITLE_BUTTON_LIMIT 8u

typedef struct mw_ui_title_button_size {
    uint16_t width;
    uint16_t height;
} mw_ui_title_button_size;

typedef struct mw_ui_title_button_rect {
    float x;
    float y;
    float width;
    float height;
    uint16_t source_height;
} mw_ui_title_button_rect;

/* Apply OpenMW MainMenu::updateMenu's 64-pixel image scale, 16-pixel image
 * trim, centered button box, and bottom padding. */
int mw_ui_title_layout(const mw_ui_title_button_size *buttons, uint32_t count,
                       uint16_t screen_width, uint16_t screen_height,
                       mw_ui_title_button_rect *rectangles);
int mw_ui_title_layout_with_width(const mw_ui_title_button_size *buttons,
                                  uint32_t count, uint16_t maximum_button_width,
                                  uint16_t screen_width, uint16_t screen_height,
                                  mw_ui_title_button_rect *rectangles);

/* Apply OpenMW BackgroundImage's fixed 4:3 crop/padding integer arithmetic. */
void mw_ui_title_background(uint16_t screen_width, uint16_t screen_height,
                            mw_ui_title_button_rect *rectangle);

#endif
