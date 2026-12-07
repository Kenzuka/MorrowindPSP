#include "components/physics/pathgrid.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put_u32(unsigned char *data, uint32_t value)
{
    data[0] = (unsigned char)value;
    data[1] = (unsigned char)(value >> 8);
    data[2] = (unsigned char)(value >> 16);
    data[3] = (unsigned char)(value >> 24);
}

static void put_f32(unsigned char *data, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    put_u32(data, bits);
}

static unsigned char *make_package(size_t *size)
{
    static const uint32_t links[6] = { 1, 0, 2, 1, 3, 2 };
    unsigned char *data;
    uint32_t i;
    *size = 16 + 4 * 20 + 6 * 4;
    data = calloc(*size, 1);
    assert(data);
    memcpy(data, "PGR1", 4);
    put_u32(data + 4, 1);
    put_u32(data + 8, 4);
    put_u32(data + 12, 6);
    for (i = 0; i < 4; ++i) {
        unsigned char *row = data + 16 + i * 20;
        put_f32(row, (i >= 2) ? 100.0f : 0.0f);
        put_f32(row + 4, (i == 1 || i == 2) ? 100.0f : 0.0f);
        put_f32(row + 8, 0.0f);
        put_u32(row + 12, i == 0 ? 0 : i == 1 ? 1 : i == 2 ? 3 : 5);
        put_u32(row + 16, (i == 0 || i == 3) ? 1 : 2);
    }
    for (i = 0; i < 6; ++i)
        put_u32(data + 16 + 4 * 20 + i * 4, links[i]);
    return data;
}

static void make_wall(mw_collision_grid *collision)
{
    uint32_t i;
    const float triangles[2][9] = {
        {50, 0, -20, 50, 160, -20, 50, 160, 20},
        {50, 0, -20, 50, 160, 20, 50, 0, 20},
    };
    memset(collision, 0, sizeof(*collision));
    collision->columns = 1;
    collision->rows = 2;
    collision->cell_size = 128.0f;
    collision->origin_z = -128.0f;
    collision->triangle_count = 2;
    collision->index_count = 4;
    collision->triangles = calloc(2, sizeof(*collision->triangles));
    collision->triangle_marks = calloc(2, sizeof(*collision->triangle_marks));
    collision->indices = calloc(4, sizeof(*collision->indices));
    collision->buckets = calloc(2, sizeof(*collision->buckets));
    assert(collision->triangles && collision->triangle_marks
           && collision->indices && collision->buckets);
    for (i = 0; i < 2; ++i) {
        memcpy(collision->triangles[i].position, triangles[i],
               sizeof(triangles[i]));
        collision->indices[i * 2] = 0;
        collision->indices[i * 2 + 1] = 1;
        collision->buckets[i].first = i * 2;
        collision->buckets[i].count = 2;
    }
}

int main(void)
{
    mw_pathgrid grid = { 0 };
    mw_collision_grid collision;
    float from[3] = { 10.0f, 0.0f, 0.0f };
    float to[3] = { 90.0f, 0.0f, 0.0f };
    float waypoint[3];
    size_t size;
    uint32_t i;
    unsigned char *package = make_package(&size);
    assert(mw_pathgrid_load(&grid, package, size));
    assert(grid.node_count == 4 && grid.link_count == 6);
    assert(grid.nodes[2].position[0] == 100.0f);
    assert(grid.links[4] == 3);
    {
        static const float points[4][3] = {
            { 10, 0, 0 }, { 30, -100, 0 }, { 70, -100, 0 }, { 90, 0, 0 }
        };
        for (i = 0; i < 4; ++i)
            memcpy(grid.nodes[i].position, points[i], sizeof(points[i]));
    }
    make_wall(&collision);
    assert(mw_pathgrid_next_waypoint(&grid, &collision, from, to, waypoint));
    assert(waypoint[0] == 30.0f && waypoint[1] == -100.0f);
    mw_collision_grid_clear(&collision);
    grid.nodes[0].first_link = 0;
    grid.nodes[0].link_count = 1;
    grid.nodes[1].first_link = 1;
    grid.nodes[1].link_count = 1;
    grid.nodes[2].first_link = 2;
    grid.nodes[2].link_count = 1;
    grid.nodes[3].first_link = 3;
    grid.nodes[3].link_count = 1;
    grid.links[0] = 1; grid.links[1] = 0;
    grid.links[2] = 3; grid.links[3] = 2;
    {
        float origin[3] = { 10.0f, 0.0f, 0.0f };
        assert(mw_pathgrid_choose_wander_target(&grid, origin, 150.0f, waypoint));
        assert((waypoint[0] == 10.0f && waypoint[1] == 0.0f)
               || (waypoint[0] == 30.0f && waypoint[1] == -100.0f));
    }
    package[4] = 2;
    assert(!mw_pathgrid_load(&grid, package, size));
    assert(grid.node_count == 4);
    free(package);
    mw_pathgrid_clear(&grid);
    assert(grid.node_count == 0 && grid.nodes == NULL);
    puts("PGR1 package parsing and bounds passed");
    return 0;
}
