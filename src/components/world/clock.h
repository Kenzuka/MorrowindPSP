#ifndef MW_WORLD_CLOCK_H
#define MW_WORLD_CLOCK_H

#include <stdint.h>

typedef struct mw_world_clock {
    float hour;
    int32_t day;
    int32_t month;
    int32_t year;
    float days_passed;
    int has_days_passed;
} mw_world_clock;

/* Advance the Morrowind calendar by in-game seconds. Returns zero on bad input. */
int mw_world_clock_advance(mw_world_clock *clock, float game_seconds);

#endif
