#include "components/perf/frame_stats.h"

#include <assert.h>
#include <stddef.h>

int main(void)
{
    const uint32_t samples[] = { 7, 1, 6, 2, 5, 3, 4 };
    uint32_t window[MW_FRAME_STATS_WINDOW];
    for (uint32_t i = 0; i < MW_FRAME_STATS_WINDOW; ++i)
        window[i] = i + 1;

    assert(mw_frame_percentile_us(samples, 7, 50) == 4);
    assert(mw_frame_percentile_us(samples, 7, 95) == 7);
    assert(mw_frame_percentile_us(window, MW_FRAME_STATS_WINDOW, 95) == 114);
    assert(mw_frame_percentile_us(window, MW_FRAME_STATS_WINDOW, 99) == 119);
    assert(mw_frame_percentile_us(window, MW_FRAME_STATS_WINDOW, 100) == 120);
    assert(mw_frame_percentile_us(NULL, 1, 95) == 0);
    assert(mw_frame_percentile_us(window, 0, 95) == 0);
    assert(mw_frame_percentile_us(window, MW_FRAME_STATS_WINDOW + 1, 95) == 0);
    assert(mw_frame_percentile_us(window, 1, 101) == 0);
    return 0;
}
