#ifndef MWPSP_COLLISION_GRID_H
#define MWPSP_COLLISION_GRID_H

#include <stddef.h>
#include <stdint.h>

typedef struct mw_collision_triangle {
    float position[9];
    uint32_t owner_identity;
} mw_collision_triangle;

typedef struct mw_collision_bucket {
    uint32_t first;
    uint32_t count;
} mw_collision_bucket;

typedef struct mw_collision_grid {
    mw_collision_triangle *triangles;
    mw_collision_bucket *buckets;
    uint32_t *indices;
    uint32_t *triangle_marks;
    uint8_t *owner_ignored;
    uint32_t query_stamp;
    uint32_t triangle_count;
    uint32_t index_count;
    uint16_t columns;
    uint16_t rows;
    float origin_x;
    float origin_z;
    float cell_size;
    float water_y;
    int has_water;
    int has_owner_identity;
} mw_collision_grid;

/* Initialize the grid to zero before first load. Parse PFC1 into owned memory. */
int mw_collision_grid_load(mw_collision_grid *grid, const void *data, size_t size);
/* Append world-space triangles and rebuild bucket indexing; owner IDs enable
   later replacement/deletion filtering for both baked and native geometry. */
int mw_collision_grid_append_triangles(mw_collision_grid *grid,
                                       const mw_collision_triangle *triangles,
                                       uint32_t triangle_count);
void mw_collision_grid_clear(mw_collision_grid *grid);

/* selection: -1 lowest surface (spawn), 0 nearest to reference, 1 highest. */
int mw_collision_grid_find_floor(const mw_collision_grid *grid,
                                 float x, float z, float reference_y,
                                 float minimum_delta, float maximum_delta,
                                 int selection, float *floor_y);
int mw_collision_grid_sample_floor(mw_collision_grid *grid,
                                   float x, float z, float reference_y,
                                   float minimum_delta, float maximum_delta,
                                   float *floor_y);
int mw_collision_grid_sample_object_floor(mw_collision_grid *grid,
                                   float x, float z, float reference_y,
                                   float minimum_delta, float maximum_delta,
                                   float *floor_y);
int mw_collision_grid_find_nearest_floor(const mw_collision_grid *grid,
                                         float x, float z, float *floor_y);
int mw_collision_grid_body_fits(const mw_collision_grid *grid,
                                float x, float z, float feet_y);
int mw_collision_grid_segment_blocked(const mw_collision_grid *grid,
                                      const float start[3], const float end[3]);
/* direction must be normalized; returns the nearest PFC1 triangle and owner. */
int mw_collision_grid_raycast(mw_collision_grid *grid, const float origin[3],
                              const float direction[3], float max_distance,
                              float *hit_distance, uint32_t *owner_identity,
                              int *owner_identity_available);
void mw_collision_grid_ignore_owner(mw_collision_grid *grid,
                                    uint32_t owner_identity);
void mw_collision_grid_ignore_owners(mw_collision_grid *grid,
                                    const uint32_t *owner_identities,
                                    size_t owner_count);
int mw_collision_grid_push_sphere(mw_collision_grid *grid, float center[3],
                                  float radius, int horizontal_only);

#endif
