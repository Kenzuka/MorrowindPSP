#ifndef MW_COMPONENTS_PHYSICS_RAY_PICK_H
#define MW_COMPONENTS_PHYSICS_RAY_PICK_H

#include <stdint.h>

/* Intersect a normalized ray with a sphere; result distance is in ray units. */
int mw_ray_pick_sphere(const float origin[3], const float direction[3],
                       const float center[3], float radius,
                       float max_distance, float *distance);
int mw_ray_pick_aabb(const float origin[3], const float direction[3],
                     const float bounds_min[3], const float bounds_max[3],
                     float max_distance, float *distance);
int mw_ray_pick_triangle(const float origin[3], const float direction[3],
                         const float a[3], const float b[3], const float c[3],
                         float max_distance, float *distance);
int mw_ray_pick_unowned_clear(int collision_hit, float collision_distance,
                              float target_distance, float tolerance);
int mw_ray_pick_reference(uint32_t hit_identity, uint32_t target_identity,
                          int identity_available,
                          const float hit_point[3], const float target_center[3],
                          float target_radius, int require_identity);
uint32_t mw_ray_pick_reference_id(uint32_t content_file_index,
                                  uint32_t reference_number);
uint32_t mw_ray_pick_nearest(const float *candidate_distances, uint32_t count);

#endif
