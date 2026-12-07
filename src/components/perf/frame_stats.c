#include "components/perf/frame_stats.h"

#include <stddef.h>
#include <string.h>

uint32_t mw_frame_percentile_us(const uint32_t *samples, uint32_t count,
                                uint32_t percentile)
{
    uint32_t sorted[MW_FRAME_STATS_WINDOW];
    uint32_t i;
    if (samples == NULL || count == 0 || count > MW_FRAME_STATS_WINDOW
        || percentile > 100)
        return 0;
    memcpy(sorted, samples, count * sizeof(sorted[0]));
    for (i = 1; i < count; ++i) {
        uint32_t value = sorted[i];
        uint32_t j = i;
        while (j > 0 && sorted[j - 1] > value) {
            sorted[j] = sorted[j - 1];
            --j;
        }
        sorted[j] = value;
    }
    i = (percentile * count + 99u) / 100u;
    if (i == 0) i = 1;
    if (i > count) i = count;
    return sorted[i - 1];
}
