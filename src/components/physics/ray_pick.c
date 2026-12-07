#include "components/physics/ray_pick.h"

#include <float.h>
#include <math.h>
#include <stddef.h>

int mw_ray_pick_sphere(const float origin[3], const float direction[3],
                       const float center[3], float radius,
                       float max_distance, float *distance)
{
    float offset[3];
    float projection;
    float direction_length_squared;
    float perpendicular_squared;
    float radius_squared;
    float half_chord_squared;
    float hit_distance;

    if (origin == NULL || direction == NULL || center == NULL
        || !isfinite(radius) || radius < 0.0f
        || !isfinite(max_distance) || max_distance < 0.0f)
        return 0;
    for (unsigned int axis = 0; axis < 3; ++axis) {
        if (!isfinite(origin[axis]) || !isfinite(direction[axis])
            || !isfinite(center[axis]))
            return 0;
        offset[axis] = center[axis] - origin[axis];
    }

    direction_length_squared = direction[0] * direction[0]
        + direction[1] * direction[1] + direction[2] * direction[2];
    if (!isfinite(direction_length_squared)
        || direction_length_squared <= FLT_MIN)
        return 0;
    projection = (offset[0] * direction[0]
        + offset[1] * direction[1] + offset[2] * direction[2])
        / sqrtf(direction_length_squared);
    if (!isfinite(projection) || projection < 0.0f) return 0;
    perpendicular_squared = offset[0] * offset[0]
        + offset[1] * offset[1] + offset[2] * offset[2]
        - projection * projection;
    radius_squared = radius * radius;
    if (!isfinite(perpendicular_squared) || perpendicular_squared > radius_squared)
        return 0;

    half_chord_squared = radius_squared - perpendicular_squared;
    if (half_chord_squared < 0.0f) half_chord_squared = 0.0f;
    hit_distance = projection - sqrtf(half_chord_squared);
    if (hit_distance < 0.0f) hit_distance = projection + sqrtf(half_chord_squared);
    if (!isfinite(hit_distance) || hit_distance > max_distance) return 0;
    if (distance != NULL) *distance = hit_distance;
    return 1;
}

int mw_ray_pick_aabb(const float origin[3], const float direction[3],
                     const float bounds_min[3], const float bounds_max[3],
                     float max_distance, float *distance)
{
    float near_distance = 0.0f;
    float far_distance = max_distance;
    if (origin == NULL || direction == NULL || bounds_min == NULL
        || bounds_max == NULL || !isfinite(max_distance) || max_distance < 0.0f)
        return 0;
    for (unsigned int axis = 0; axis < 3; ++axis) {
        float component = direction[axis];
        float first, second;
        if (!isfinite(origin[axis]) || !isfinite(component)
            || !isfinite(bounds_min[axis]) || !isfinite(bounds_max[axis])
            || bounds_min[axis] > bounds_max[axis]) return 0;
        if (fabsf(component) < 1e-8f) {
            if (origin[axis] < bounds_min[axis]
                || origin[axis] > bounds_max[axis]) return 0;
            continue;
        }
        first = (bounds_min[axis] - origin[axis]) / component;
        second = (bounds_max[axis] - origin[axis]) / component;
        if (first > second) { float swap = first; first = second; second = swap; }
        if (first > near_distance) near_distance = first;
        if (second < far_distance) far_distance = second;
        if (near_distance > far_distance) return 0;
    }
    if (far_distance < 0.0f || near_distance > max_distance) return 0;
    if (distance != NULL) *distance = near_distance;
    return 1;
}

int mw_ray_pick_triangle(const float origin[3], const float direction[3],
                         const float a[3], const float b[3], const float c[3],
                         float max_distance, float *distance)
{
    float edge1[3], edge2[3], p[3], q[3], tvec[3];
    float determinant, inverse, u, v, t;
    if (origin == NULL || direction == NULL || a == NULL || b == NULL || c == NULL
        || !isfinite(max_distance) || max_distance < 0.0f) return 0;
    for (unsigned int axis = 0; axis < 3; ++axis) {
        if (!isfinite(origin[axis]) || !isfinite(direction[axis])
            || !isfinite(a[axis]) || !isfinite(b[axis]) || !isfinite(c[axis]))
            return 0;
        edge1[axis] = b[axis] - a[axis];
        edge2[axis] = c[axis] - a[axis];
    }
    p[0] = direction[1] * edge2[2] - direction[2] * edge2[1];
    p[1] = direction[2] * edge2[0] - direction[0] * edge2[2];
    p[2] = direction[0] * edge2[1] - direction[1] * edge2[0];
    determinant = edge1[0] * p[0] + edge1[1] * p[1] + edge1[2] * p[2];
    if (!isfinite(determinant) || fabsf(determinant) < 1e-8f) return 0;
    inverse = 1.0f / determinant;
    tvec[0] = origin[0] - a[0];
    tvec[1] = origin[1] - a[1];
    tvec[2] = origin[2] - a[2];
    u = (tvec[0] * p[0] + tvec[1] * p[1] + tvec[2] * p[2]) * inverse;
    if (u < 0.0f || u > 1.0f) return 0;
    q[0] = tvec[1] * edge1[2] - tvec[2] * edge1[1];
    q[1] = tvec[2] * edge1[0] - tvec[0] * edge1[2];
    q[2] = tvec[0] * edge1[1] - tvec[1] * edge1[0];
    v = (direction[0] * q[0] + direction[1] * q[1]
         + direction[2] * q[2]) * inverse;
    if (v < 0.0f || u + v > 1.0f) return 0;
    t = (edge2[0] * q[0] + edge2[1] * q[1] + edge2[2] * q[2]) * inverse;
    if (!isfinite(t) || t < 0.0f || t > max_distance) return 0;
    if (distance != NULL) *distance = t;
    return 1;
}

int mw_ray_pick_unowned_clear(int collision_hit, float collision_distance,
                              float target_distance, float tolerance)
{
    if (!isfinite(target_distance) || target_distance < 0.0f
        || !isfinite(tolerance) || tolerance < 0.0f) return 0;
    if (!collision_hit) return 1;
    return isfinite(collision_distance) && collision_distance >= 0.0f
        && collision_distance + tolerance >= target_distance;
}

uint32_t mw_ray_pick_reference_id(uint32_t content_file_index,
                                  uint32_t reference_number)
{
    if (content_file_index >= 255u || reference_number > 0x00ffffffu)
        return UINT32_MAX;
    return (content_file_index << 24) | reference_number;
}

int mw_ray_pick_reference(uint32_t hit_identity, uint32_t target_identity,
                          int identity_available,
                          const float hit_point[3], const float target_center[3],
                          float target_radius, int require_identity)
{
    float distance_squared = 0.0f;
    unsigned int axis;
    if (hit_point == NULL || target_center == NULL || !isfinite(target_radius)
        || target_radius < 0.0f)
        return 0;
    if (require_identity && identity_available
        && (hit_identity == UINT32_MAX || hit_identity != target_identity))
        return 0;
    for (axis = 0; axis < 3; ++axis) {
        float delta;
        if (!isfinite(hit_point[axis]) || !isfinite(target_center[axis]))
            return 0;
        delta = hit_point[axis] - target_center[axis];
        distance_squared += delta * delta;
    }
    return isfinite(distance_squared)
        && distance_squared <= target_radius * target_radius;
}

uint32_t mw_ray_pick_nearest(const float *candidate_distances, uint32_t count)
{
    uint32_t nearest_index = UINT32_MAX;
    float nearest_distance = INFINITY;
    uint32_t i;
    if (candidate_distances == NULL) return UINT32_MAX;
    for (i = 0; i < count; ++i) {
        float distance = candidate_distances[i];
        if (!isfinite(distance) || distance < 0.0f || distance >= nearest_distance)
            continue;
        nearest_distance = distance;
        nearest_index = i;
    }
    return nearest_index;
}
