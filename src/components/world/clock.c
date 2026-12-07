#include "clock.h"

#include <math.h>

static int days_in_month(int month)
{
    static const int days[12] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    return month >= 0 && month < 12 ? days[month] : 30;
}

int mw_world_clock_advance(mw_world_clock *clock, float game_seconds)
{
    float hour;
    int day;
    int month;
    int year;
    int extra_days;

    if (clock == 0 || !isfinite(clock->hour) || clock->hour > 876000.0f
        || !isfinite(game_seconds)
        || game_seconds < 0.0f || game_seconds > 3153600000.0f
        || clock->day < -1000000 || clock->day > 1000000
        || clock->month < -1200 || clock->month > 1200
        || clock->year < -1000000 || clock->year > 1000000)
        return 0;

    hour = clock->hour < 0.0f ? 0.0f : clock->hour;
    day = clock->day < 1 ? 1 : clock->day;
    month = clock->month < 0 ? 0 : clock->month;
    year = clock->year;
    if (month >= 12) {
        year += month / 12;
        month %= 12;
    }
    if (year > 1000000 || year < -1000000)
        return 0;

    hour += game_seconds / 3600.0f;
    extra_days = (int)(hour / 24.0f);
    hour -= (float)extra_days * 24.0f;
    day += extra_days;
    while (day > days_in_month(month)) {
        day -= days_in_month(month);
        month++;
        if (month >= 12) {
            month = 0;
            year++;
        }
    }

    if (clock->has_days_passed && isfinite(clock->days_passed)
        && clock->days_passed <= 2147483520.0f - (float)extra_days)
        clock->days_passed += (float)extra_days;
    clock->hour = hour;
    clock->day = day;
    clock->month = month;
    clock->year = year;
    return 1;
}
