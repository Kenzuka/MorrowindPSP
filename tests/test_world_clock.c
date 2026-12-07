#include "components/world/clock.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    mw_world_clock clock = { 23.75f, 1, 0, 3, 0.0f, 1 };

    assert(mw_world_clock_advance(&clock, 3600.0f));
    assert(fabsf(clock.hour - 0.75f) < 0.001f);
    assert(clock.day == 2 && clock.month == 0 && clock.year == 3);
    assert(fabsf(clock.days_passed - 1.0f) < 0.001f);

    clock.hour = 23.5f;
    clock.day = 31;
    clock.month = 11;
    clock.year = 5;
    clock.days_passed = 364.0f;
    assert(mw_world_clock_advance(&clock, 7200.0f));
    assert(fabsf(clock.hour - 1.5f) < 0.001f);
    assert(clock.day == 1 && clock.month == 0 && clock.year == 6);
    assert(fabsf(clock.days_passed - 365.0f) < 0.001f);

    clock.hour = 23.0f;
    clock.day = 28;
    clock.month = 1;
    clock.year = 10;
    clock.has_days_passed = 0;
    assert(mw_world_clock_advance(&clock, 3600.0f));
    assert(clock.day == 1 && clock.month == 2 && clock.year == 10);

    assert(!mw_world_clock_advance(&clock, -1.0f));
    clock.hour = NAN;
    assert(!mw_world_clock_advance(&clock, 1.0f));

    puts("Morrowind calendar rollover and validation passed");
    return 0;
}
