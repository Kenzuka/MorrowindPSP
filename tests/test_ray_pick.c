#include "components/physics/ray_pick.h"

#include <assert.h>
#include <math.h>

int main(void)
{
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float forward[3] = {0.0f, 1.0f, 0.0f};
    float distance = -1.0f;

    const float centered[3] = {0.0f, 10.0f, 0.0f};
    assert(mw_ray_pick_sphere(origin, forward, centered, 2.0f, 20.0f,
                              &distance));
    assert(fabsf(distance - 8.0f) < 0.001f);

    const float offset_hit[3] = {1.5f, 10.0f, 0.0f};
    assert(mw_ray_pick_sphere(origin, forward, offset_hit, 2.0f, 20.0f,
                              &distance));
    assert(fabsf(distance - (10.0f - sqrtf(1.75f))) < 0.001f);

    const float miss[3] = {2.1f, 10.0f, 0.0f};
    assert(!mw_ray_pick_sphere(origin, forward, miss, 2.0f, 20.0f, &distance));
    assert(!mw_ray_pick_sphere(origin, forward, centered, 2.0f, 7.9f, &distance));

    const float inside_origin[3] = {0.0f, 10.0f, 0.0f};
    assert(mw_ray_pick_sphere(inside_origin, forward, centered, 2.0f, 2.0f,
                              &distance));
    assert(fabsf(distance - 2.0f) < 0.001f);

    const float invalid_direction[3] = {0.0f, 0.0f, 0.0f};
    assert(!mw_ray_pick_sphere(origin, invalid_direction, centered, 2.0f,
                               20.0f, &distance));
    {
        const float minimum[3] = {-1.0f, 9.0f, -0.5f};
        const float maximum[3] = {1.0f, 11.0f, 0.5f};
        const float outside[3] = {1.1f, 0.0f, 0.0f};
        assert(mw_ray_pick_aabb(origin, forward, minimum, maximum, 20.0f,
                                &distance));
        assert(fabsf(distance - 9.0f) < 0.001f);
        assert(!mw_ray_pick_aabb(outside, forward, minimum, maximum, 20.0f,
                                 &distance));
        assert(!mw_ray_pick_aabb(origin, forward, minimum, maximum, 8.9f,
                                 &distance));
    }
    {
        const float a[3] = {-1.0f, 10.0f, -1.0f};
        const float b[3] = {1.0f, 10.0f, -1.0f};
        const float c[3] = {0.0f, 10.0f, 1.0f};
        const float miss_origin[3] = {2.0f, 0.0f, 0.0f};
        assert(mw_ray_pick_triangle(origin, forward, a, b, c, 20.0f,
                                    &distance));
        assert(fabsf(distance - 10.0f) < 0.001f);
        assert(!mw_ray_pick_triangle(miss_origin, forward, a, b, c, 20.0f,
                                     &distance));
        assert(!mw_ray_pick_triangle(origin, forward, a, b, c, 9.9f,
                                     &distance));
    }
    {
        const float actual_hit[3] = {0.0f, 9.0f, 0.0f};
        const float target[3] = {0.0f, 10.0f, 0.0f};
        const float moved_target[3] = {0.0f, 20.0f, 0.0f};
        assert(mw_ray_pick_reference(0x0400005cu, 0x0400005cu,
                                     1, actual_hit, target,
                                     2.0f, 1));
        assert(!mw_ray_pick_reference(0x0400005bu, 0x0400005cu,
                                     1, actual_hit, target,
                                      2.0f, 1));
        assert(!mw_ray_pick_reference(0x0400005cu, 0x0400005cu,
                                      1, actual_hit, moved_target,
                                      2.0f, 1));
        assert(mw_ray_pick_reference(UINT32_MAX, 0,
                                     0, actual_hit, target, 2.0f, 1));
        assert(!mw_ray_pick_reference(UINT32_MAX, 0,
                                      1, actual_hit, target, 2.0f, 1));
        assert(mw_ray_pick_reference_id(4, 92) == 0x0400005cu);
        assert(mw_ray_pick_reference_id(0, 0x01000000u) == UINT32_MAX);
    }
    {
        const float candidate_distances[4] = {32.0f, 18.0f, INFINITY, 24.0f};
        assert(mw_ray_pick_nearest(candidate_distances, 4) == 1);
        assert(mw_ray_pick_nearest(candidate_distances, 0) == UINT32_MAX);
    }
    assert(mw_ray_pick_unowned_clear(0, 0.0f, 120.0f, 4.0f));
    assert(mw_ray_pick_unowned_clear(1, 119.0f, 120.0f, 4.0f));
    assert(!mw_ray_pick_unowned_clear(1, 100.0f, 120.0f, 4.0f));
    assert(!mw_ray_pick_unowned_clear(1, NAN, 120.0f, 4.0f));
    return 0;
}
