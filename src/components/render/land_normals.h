#ifndef MW_RENDER_LAND_NORMALS_H
#define MW_RENDER_LAND_NORMALS_H

#include <stdint.h>

typedef struct mw_land_normal {
    float x;
    float y;
    float z;
} mw_land_normal;

/* Generate an upward-facing normal for a Z-up LAND height sample mapped to
 * PSP coordinates (x east, y up, z south). */
int mw_land_normal_at(const float *heights, uint32_t width, uint32_t height,
                      uint32_t x, uint32_t y, float spacing,
                      mw_land_normal *normal);

#endif
