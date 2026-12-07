#include "components/physics/collision_grid.h"

#include <stdio.h>
#include <float.h>
#include <stdlib.h>
#include <string.h>

static void write_u32(unsigned char *out, uint32_t value)
{
    for (unsigned int i = 0; i < 4; ++i)
        out[i] = (unsigned char)(value >> (8u * i));
}

static uint32_t read_u32(const unsigned char *in)
{
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8)
        | ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

static int check_grid(uint16_t columns, uint16_t rows, int should_load,
                      uint16_t version)
{
    static const float triangle[] = {0, 0, 0, 32, 0, 0, 0, 0, 32};
    mw_collision_grid grid = {0};
    uint32_t bucket_count = (uint32_t)columns * rows;
    size_t header_size = version >= 3 ? 36u : 28u;
    size_t triangles_offset = header_size + bucket_count * 8u;
    size_t triangle_size = sizeof(triangle) + (version == 4 ? 4u : 0u);
    size_t size = triangles_offset + triangle_size + 4u;
    unsigned char *data = calloc(size, 1);
    float floor_y = -1.0f;
    float footprint_floor = -1.0f;
    const float ray_origin[3] = {8.0f, 10.0f, 8.0f};
    const float ray_direction[3] = {0.0f, -1.0f, 0.0f};
    float ray_distance = -1.0f;
    uint32_t hit_owner = UINT32_MAX;
    int owner_identity_available = 0;
    int passed;

    if (!data) return 0;
    memcpy(data, "PFC1", 4);
    write_u32(data + 4, (128u << 16) | version);
    write_u32(data + 16, ((uint32_t)rows << 16) | columns);
    write_u32(data + 20, 1);
    write_u32(data + 24, 1);
    if (version >= 3) {
        uint32_t water_bits;
        float water_y = 123.5f;
        memcpy(&water_bits, &water_y, sizeof(water_bits));
        write_u32(data + 28, water_bits);
        write_u32(data + 32, 1);
    }
    write_u32(data + header_size + 4, 1);
    for (unsigned int i = 0; i < sizeof(triangle) / sizeof(triangle[0]); ++i) {
        uint32_t bits;
        memcpy(&bits, &triangle[i], sizeof(bits));
        write_u32(data + triangles_offset + i * 4u, bits);
    }
    if (version == 4) {
        write_u32(data + triangles_offset + 36, 0x03000063u);
    }

    passed = mw_collision_grid_load(&grid, data, size) == should_load;
    if (passed && should_load) {
        passed = mw_collision_grid_find_floor(&grid, 8, 8, 0, -1, 1, 0, &floor_y)
            && floor_y == 0.0f
            && mw_collision_grid_raycast(&grid, ray_origin, ray_direction,
                                         20.0f, &ray_distance, &hit_owner,
                                         &owner_identity_available)
            && ray_distance == 10.0f
            && (version != 4 || hit_owner == 0x03000063u)
            && owner_identity_available == (version == 4)
            && mw_collision_grid_raycast(&grid, ray_origin, ray_direction,
                                         10.0f, &ray_distance, NULL, NULL)
            && ray_distance == 10.0f
            && !mw_collision_grid_raycast(&grid, ray_origin, ray_direction,
                                          9.0f, &ray_distance, NULL, NULL)
            && mw_collision_grid_sample_floor(&grid, -10.0f, 8.0f, 0.0f,
                                               -1.0f, 1.0f, &footprint_floor)
            && footprint_floor == 0.0f
            && grid.has_water == (version >= 3)
            && (version < 3 || grid.water_y == 123.5f);
        if (passed && version == 4) {
            const uint32_t ignored_owners[] = {
                0x04000001u, 0x03000063u, 0x03000063u
            };
            mw_collision_grid_ignore_owners(&grid, ignored_owners,
                                             sizeof(ignored_owners)
                                                 / sizeof(ignored_owners[0]));
            passed = !mw_collision_grid_raycast(&grid, ray_origin, ray_direction,
                        20.0f, &ray_distance, &hit_owner,
                        &owner_identity_available)
                && !mw_collision_grid_find_floor(&grid, 8, 8, 0, -1, 1, 0,
                                                 &floor_y)
                && !mw_collision_grid_segment_blocked(&grid, ray_origin,
                    (const float[3]){8.0f, -10.0f, 8.0f});
        }
        if (passed) {
            const mw_collision_triangle appended = {
                .position = {0, 2, 0, 32, 2, 0, 0, 2, 32},
                .owner_identity = 0x04000077u,
            };
            passed = mw_collision_grid_append_triangles(&grid, &appended, 1)
                && grid.triangle_count == 2
                && grid.has_owner_identity
                && mw_collision_grid_raycast(&grid, ray_origin, ray_direction,
                    20.0f, &ray_distance, &hit_owner,
                    &owner_identity_available)
                && ray_distance == 8.0f
                && hit_owner == appended.owner_identity
                && owner_identity_available;
            if (passed) {
                mw_collision_grid_ignore_owner(&grid, appended.owner_identity);
                if (version == 4)
                    passed = !mw_collision_grid_raycast(&grid, ray_origin,
                        ray_direction, 20.0f, &ray_distance, &hit_owner, NULL);
                else
                    passed = mw_collision_grid_raycast(&grid, ray_origin,
                        ray_direction, 20.0f, &ray_distance, &hit_owner, NULL)
                        && ray_distance == 10.0f
                        && hit_owner == UINT32_MAX;
            }
        }
        if (passed) {
            const mw_collision_triangle spanning = {
                .position = {-FLT_MAX, 5, 1, FLT_MAX, 5, 1,
                             0, 5, 9000},
                .owner_identity = 0x04000078u,
            };
            passed = mw_collision_grid_append_triangles(&grid, &spanning, 1)
                && grid.triangle_count == 3;
        }
        if (passed) {
            const uint32_t original_origin = read_u32(data + 8);
            write_u32(data + 8, 0x7fc00000u);
            passed = !mw_collision_grid_load(&grid, data, size);
            write_u32(data + 8, original_origin);
        }
        if (passed) {
            const uint32_t original_vertex = read_u32(data + triangles_offset);
            write_u32(data + triangles_offset, 0x7fc00000u);
            passed = !mw_collision_grid_load(&grid, data, size);
            write_u32(data + triangles_offset, original_vertex);
        }
    }
    mw_collision_grid_clear(&grid);
    free(data);
    if (!passed)
        fprintf(stderr, "Unexpected PFC1 load or floor result for %u × %u buckets\n",
                (unsigned int)columns, (unsigned int)rows);
    return passed;
}

int main(void)
{
    if (!check_grid(76, 73, 1, 2) || !check_grid(128, 128, 1, 2)
        || !check_grid(76, 73, 1, 3) || !check_grid(76, 73, 1, 4)
        || !check_grid(129, 128, 0, 2))
        return 1;
    puts("PFC1 loading, owner filtering, native append, and bounds checks passed");
    return 0;
}
