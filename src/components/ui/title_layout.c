#include "title_layout.h"

#include <stddef.h>

int mw_ui_title_layout_with_width(const mw_ui_title_button_size *buttons,
                                  uint32_t count, uint16_t maximum_button_width,
                                  uint16_t screen_width, uint16_t screen_height,
                                  mw_ui_title_button_rect *rectangles)
{
    uint32_t max_width = maximum_button_width;
    uint32_t group_height = 0;
    uint32_t cursor_y = 0;
    int32_t group_x, group_y;

    if (buttons == NULL || rectangles == NULL || count == 0
        || count > MW_UI_TITLE_BUTTON_LIMIT || screen_width == 0
        || screen_height == 0)
        return 0;

    for (uint32_t i = 0; i < count; ++i) {
        float scale;
        uint32_t width;
        uint32_t height;
        if (buttons[i].width == 0 || buttons[i].height == 0) return 0;
        scale = (float)buttons[i].height / 64.0f;
        width = (uint32_t)((float)buttons[i].width / scale);
        height = (uint32_t)((float)buttons[i].height / scale - 16.0f);
        if (height == 0 || width == 0) return 0;
        if (buttons[i].width > max_width) max_width = buttons[i].width;
        group_height += height;
    }

    group_x = (int32_t)screen_width / 2 - (int32_t)max_width / 2;
    group_y = (int32_t)screen_height - (int32_t)group_height - 24;
    for (uint32_t i = 0; i < count; ++i) {
        float scale = (float)buttons[i].height / 64.0f;
        uint32_t width = (uint32_t)((float)buttons[i].width / scale);
        uint32_t height = (uint32_t)((float)buttons[i].height / scale - 16.0f);
        uint32_t image_height = (uint32_t)((float)buttons[i].height
                                           - 16.0f * scale);
        if (image_height == 0 || image_height > buttons[i].height)
            return 0;
        rectangles[i].x = group_x + ((int32_t)max_width - (int32_t)width) / 2;
        rectangles[i].y = group_y + (int32_t)cursor_y;
        rectangles[i].width = width;
        rectangles[i].height = height;
        rectangles[i].source_height = (uint16_t)image_height;
        cursor_y += height;
    }
    return 1;
}

int mw_ui_title_layout(const mw_ui_title_button_size *buttons, uint32_t count,
                       uint16_t screen_width, uint16_t screen_height,
                       mw_ui_title_button_rect *rectangles)
{
    return mw_ui_title_layout_with_width(buttons, count, 0, screen_width,
                                        screen_height, rectangles);
}

void mw_ui_title_background(uint16_t screen_width, uint16_t screen_height,
                            mw_ui_title_button_rect *rectangle)
{
    int32_t left;
    int32_t top;
    if (rectangle == NULL || screen_width == 0 || screen_height == 0) return;
    left = (int32_t)((float)screen_width
        - (float)screen_height * (4.0f / 3.0f)) / 2;
    top = (int32_t)((float)screen_height
        - (float)screen_width / (4.0f / 3.0f)) / 2;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    rectangle->x = (float)left;
    rectangle->y = (float)top;
    rectangle->width = (float)((int32_t)screen_width - left * 2);
    rectangle->height = (float)((int32_t)screen_height - top * 2);
    rectangle->source_height = (uint16_t)rectangle->height;
}
