#ifndef MWPSP_INPUT_H
#define MWPSP_INPUT_H

#include <stdint.h>

/* Physical button positions, kept separate from game actions and platform APIs. */
enum mw_input_button {
    MW_INPUT_UP = 1u << 0,
    MW_INPUT_DOWN = 1u << 1,
    MW_INPUT_LEFT = 1u << 2,
    MW_INPUT_RIGHT = 1u << 3,
    MW_INPUT_CROSS = 1u << 4,
    MW_INPUT_CIRCLE = 1u << 5,
    MW_INPUT_SQUARE = 1u << 6,
    MW_INPUT_TRIANGLE = 1u << 7,
    MW_INPUT_LTRIGGER = 1u << 8,
    MW_INPUT_RTRIGGER = 1u << 9,
    MW_INPUT_START = 1u << 10,
    MW_INPUT_SELECT = 1u << 11
};

typedef struct mw_input_state {
    uint32_t buttons;
    uint8_t analog_x;
    uint8_t analog_y;
} mw_input_state;

#endif
