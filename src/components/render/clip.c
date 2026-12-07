#include "clip.h"

#include <string.h>

unsigned int mw_clip_outcode(const mw_clip_plane *planes, const mw_draw_vertex *vertex,
                             unsigned int planes_mask)
{
    unsigned int mask = 0;
    for (unsigned int i = 0; i < MW_CLIP_PLANES; ++i) {
        if ((planes_mask & (1u << i))
            && mw_clip_distance(&planes[i], vertex->x, vertex->y, vertex->z) < 0.0f)
            mask |= 1u << i;
    }
    return mask;
}

/* Always interpolate from the inside endpoint. Adjacent triangles then agree
 * on the position and attributes of a shared edge regardless of its order. */
static mw_draw_vertex intersection(const mw_draw_vertex *inside, float inside_dist,
                                   const mw_draw_vertex *outside, float outside_dist)
{
    float t = inside_dist / (inside_dist - outside_dist);
    uint32_t color = 0;
    for (unsigned int shift = 0; shift < 32; shift += 8) {
        float first = (inside->color >> shift) & 255u;
        float last = (outside->color >> shift) & 255u;
        color |= (uint32_t)(first + (last - first) * t + 0.5f) << shift;
    }
    return (mw_draw_vertex){
        inside->u + (outside->u - inside->u) * t,
        inside->v + (outside->v - inside->v) * t,
        color,
        inside->nx + (outside->nx - inside->nx) * t,
        inside->ny + (outside->ny - inside->ny) * t,
        inside->nz + (outside->nz - inside->nz) * t,
        inside->x + (outside->x - inside->x) * t,
        inside->y + (outside->y - inside->y) * t,
        inside->z + (outside->z - inside->z) * t
    };
}

unsigned int mw_clip_triangle(const mw_clip_plane *planes, unsigned int mask,
                              const mw_draw_vertex *a, const mw_draw_vertex *b,
                              const mw_draw_vertex *c, mw_draw_vertex *output)
{
    mw_draw_vertex buffers[2][MW_CLIP_MAX_VERTICES] = {{*a, *b, *c}};
    unsigned int source = 0;
    unsigned int count = 3;
    for (unsigned int i = 0; i < MW_CLIP_PLANES && count >= 3; ++i) {
        if (!(mask & (1u << i))) continue;
        const mw_draw_vertex *input = buffers[source];
        mw_draw_vertex *next = buffers[source ^ 1u];
        unsigned int next_count = 0;
        const mw_draw_vertex *previous = &input[count - 1];
        float previous_dist = mw_clip_distance(&planes[i], previous->x, previous->y, previous->z);
        for (unsigned int j = 0; j < count; ++j) {
            const mw_draw_vertex *current = &input[j];
            float dist = mw_clip_distance(&planes[i], current->x, current->y, current->z);
            if (previous_dist > 0.0f && dist < 0.0f)
                next[next_count++] = intersection(previous, previous_dist, current, dist);
            else if (dist > 0.0f && previous_dist < 0.0f)
                next[next_count++] = intersection(current, dist, previous, previous_dist);
            if (dist >= 0.0f)
                next[next_count++] = *current;
            previous = current;
            previous_dist = dist;
        }
        count = next_count;
        source ^= 1u;
    }
    if (count < 3) return 0;
    memcpy(output, buffers[source], count * sizeof(*output));
    return count;
}
