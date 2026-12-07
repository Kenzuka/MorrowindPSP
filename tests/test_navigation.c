#include "components/physics/navigation.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_triangle(mw_collision_triangle *triangle, const float a[3],
                         const float b[3], const float c[3])
{
    memcpy(triangle->position, a, 3 * sizeof(float));
    memcpy(triangle->position + 3, b, 3 * sizeof(float));
    memcpy(triangle->position + 6, c, 3 * sizeof(float));
}

static void make_room(mw_collision_grid *grid)
{
    uint32_t x, z, next_index = 0;
    memset(grid, 0, sizeof(*grid));
    grid->columns = 6;
    grid->rows = 6;
    grid->cell_size = 128.0f;
    grid->triangle_count = 4;
    grid->origin_x = 0.0f;
    grid->origin_z = 0.0f;
    grid->triangles = calloc(4, sizeof(*grid->triangles));
    grid->triangle_marks = calloc(4, sizeof(*grid->triangle_marks));
    grid->buckets = calloc(36, sizeof(*grid->buckets));
    grid->indices = calloc(36 * 4, sizeof(*grid->indices));
    assert(grid->triangles && grid->triangle_marks && grid->buckets && grid->indices);
    {
        const float a[3] = { 0, 0, 0 }, b[3] = { 0, 0, 768 };
        const float c[3] = { 768, 0, 768 }, d[3] = { 768, 0, 0 };
        const float e[3] = { 384, 0, 256 }, f[3] = { 384, 160, 256 };
        const float g[3] = { 384, 160, 512 }, h[3] = { 384, 0, 512 };
        set_triangle(&grid->triangles[0], a, b, c);
        set_triangle(&grid->triangles[1], a, c, d);
        set_triangle(&grid->triangles[2], e, f, g);
        set_triangle(&grid->triangles[3], e, g, h);
    }
    for (z = 0; z < 6; ++z) {
        for (x = 0; x < 6; ++x) {
            mw_collision_bucket *bucket = &grid->buckets[z * 6 + x];
            bucket->first = next_index;
            grid->indices[next_index++] = 0;
            grid->indices[next_index++] = 1;
            if (x == 2 && z >= 1 && z <= 4) {
                grid->indices[next_index++] = 2;
                grid->indices[next_index++] = 3;
            }
            bucket->count = next_index - bucket->first;
        }
    }
    grid->index_count = next_index;
}

int main(void)
{
    mw_collision_grid grid;
    float from[3] = { 64.0f, -320.0f, 0.0f };
    float to[3] = { 704.0f, -320.0f, 0.0f };
    float current[3], waypoint[3];
    int reached = 0, detoured = 0;
    make_room(&grid);
    memcpy(current, from, sizeof(current));
    for (int step = 0; step < 16; ++step) {
        static const float heights[3] = { 48.0f, 84.0f, 120.0f };
        assert(mw_navigation_next_waypoint(&grid, current, to, waypoint));
        if (fabsf(waypoint[1] - from[1]) > 64.0f)
            detoured = 1;
        for (int height = 0; height < 3; ++height) {
            float start[3] = { current[0], current[2] + heights[height], -current[1] };
            float end[3] = { waypoint[0], waypoint[2] + heights[height], -waypoint[1] };
            assert(!mw_collision_grid_segment_blocked(&grid, start, end));
        }
        if (fabsf(waypoint[0] - to[0]) < 0.1f
            && fabsf(waypoint[1] - to[1]) < 0.1f
            && fabsf(waypoint[2] - to[2]) < 0.1f) {
            reached = 1;
            break;
        }
        memcpy(current, waypoint, sizeof(current));
    }
    assert(reached && detoured);
    mw_collision_grid_clear(&grid);
    puts("Navigation routes around static collision");
    return 0;
}
