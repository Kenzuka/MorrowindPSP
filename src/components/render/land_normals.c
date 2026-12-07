#include "land_normals.h"

#include <math.h>
#include <stddef.h>

int mw_land_normal_at(const float *heights, uint32_t width, uint32_t height,
                      uint32_t x, uint32_t y, float spacing,
                      mw_land_normal *normal)
{
    uint32_t left, right, north, south;
    float delta_x, delta_north, length;

    if (heights == 0 || normal == 0 || width < 2 || height < 2
        || x >= width || y >= height || !(spacing > 0.0f)
        || !isfinite(spacing))
        return 0;

    left = x == 0 ? x : x - 1;
    right = x + 1 < width ? x + 1 : x;
    north = y == 0 ? y : y - 1;
    south = y + 1 < height ? y + 1 : y;
    delta_x = (heights[(size_t)y * width + right]
        - heights[(size_t)y * width + left])
        / ((float)(right - left) * spacing);
    delta_north = (heights[(size_t)south * width + x]
        - heights[(size_t)north * width + x])
        / ((float)(south - north) * spacing);

    /* Grid rows move south in PSP space, so rising source rows tilt the
     * upward normal toward positive PSP Z. */
    normal->x = -delta_x;
    normal->y = 1.0f;
    normal->z = delta_north;
    length = sqrtf(normal->x * normal->x + normal->y * normal->y
        + normal->z * normal->z);
    if (!(length > 0.0f) || !isfinite(length)) return 0;
    normal->x /= length;
    normal->y /= length;
    normal->z /= length;
    return 1;
}
