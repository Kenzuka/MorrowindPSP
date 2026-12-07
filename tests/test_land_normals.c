#include "components/render/land_normals.h"

#include <assert.h>
#include <math.h>

int main(void)
{
    float flat[9] = {0};
    float ramp[9];
    mw_land_normal normal;

    assert(mw_land_normal_at(flat, 3, 3, 1, 1, 128.0f, &normal));
    assert(fabsf(normal.x) < 1.0e-6f);
    assert(fabsf(normal.y - 1.0f) < 1.0e-6f);
    assert(fabsf(normal.z) < 1.0e-6f);

    for (unsigned int y = 0; y < 3; ++y)
        for (unsigned int x = 0; x < 3; ++x)
            ramp[y * 3 + x] = (float)x * 256.0f + (float)y * 384.0f;
    assert(mw_land_normal_at(ramp, 3, 3, 0, 0, 128.0f, &normal));
    assert(fabsf(normal.x + 2.0f / sqrtf(14.0f)) < 1.0e-6f);
    assert(fabsf(normal.y - 1.0f / sqrtf(14.0f)) < 1.0e-6f);
    assert(fabsf(normal.z - 3.0f / sqrtf(14.0f)) < 1.0e-6f);

    assert(!mw_land_normal_at(ramp, 3, 3, 3, 0, 128.0f, &normal));
    assert(!mw_land_normal_at(ramp, 3, 3, 1, 1, 0.0f, &normal));
    assert(!mw_land_normal_at(ramp, 3, 3, 1, 1, INFINITY, &normal));
    assert(!mw_land_normal_at(ramp, 1, 3, 0, 1, 128.0f, &normal));
    return 0;
}
