#ifndef MW_RENDER_CLIP_H
#define MW_RENDER_CLIP_H

#include <stdint.h>

#define MW_CLIP_PLANES 5
/* A triangle gains at most one vertex per clipping plane. */
#define MW_CLIP_MAX_VERTICES (3 + MW_CLIP_PLANES)

typedef struct mw_draw_vertex {
    float u, v;
    uint32_t color;
    float nx, ny, nz;
    float x, y, z;
} mw_draw_vertex;

typedef struct mw_clip_plane {
    float x, y, z, offset;
} mw_clip_plane;

static inline float mw_clip_distance(const mw_clip_plane *plane, float x, float y, float z)
{
    return plane->x * x + plane->y * y + plane->z * z + plane->offset;
}

/* Bits identify the inward half-spaces that do not contain this vertex. */
unsigned int mw_clip_outcode(const mw_clip_plane *planes, const mw_draw_vertex *vertex,
                             unsigned int planes_mask);

/* Output a polygon in input winding order. Mask must include every plane
 * crossed by the triangle; omitting a plane containing all three is safe. */
unsigned int mw_clip_triangle(const mw_clip_plane *planes, unsigned int mask,
                              const mw_draw_vertex *a, const mw_draw_vertex *b,
                              const mw_draw_vertex *c, mw_draw_vertex *output);

#endif
