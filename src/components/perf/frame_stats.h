#ifndef MW_FRAME_STATS_H
#define MW_FRAME_STATS_H

#include <stdint.h>

#define MW_FRAME_STATS_WINDOW 120u

/* Return the nearest-rank percentile in microseconds, or zero for invalid
   input. The caller supplies no more than one profiler window of samples. */
uint32_t mw_frame_percentile_us(const uint32_t *samples, uint32_t count,
                                uint32_t percentile);

#endif
