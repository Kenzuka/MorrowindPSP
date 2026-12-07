#include "components/physics/navigation.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define NAV_MAX_NODES 16384u
#define NAV_MAX_EXPANDED 4096u
#define NAV_HEAP_CAPACITY (NAV_MAX_EXPANDED * 8u + 1u)
#define NAV_INFINITY 1.0e30f

typedef struct nav_heap_entry {
    uint32_t node;
    float score;
} nav_heap_entry;

static float distance3(const float a[3], const float b[3])
{
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}

static int body_segment_blocked(const mw_collision_grid *grid,
                                const float from[3], const float to[3])
{
    static const float heights[3] = { 48.0f, 84.0f, 120.0f };
    unsigned int i;
    for (i = 0; i < 3; ++i) {
        float start[3] = { from[0], from[2] + heights[i], -from[1] };
        float end[3] = { to[0], to[2] + heights[i], -to[1] };
        if (mw_collision_grid_segment_blocked(grid, start, end))
            return 1;
    }
    return 0;
}

static int heap_push(nav_heap_entry *heap, uint32_t *count, uint32_t capacity,
                     uint32_t node, float score)
{
    uint32_t i;
    if (*count >= capacity) return 0;
    i = (*count)++;
    while (i != 0) {
        uint32_t parent = (i - 1u) / 2u;
        if (heap[parent].score <= score) break;
        heap[i] = heap[parent];
        i = parent;
    }
    heap[i].node = node;
    heap[i].score = score;
    return 1;
}

static nav_heap_entry heap_pop(nav_heap_entry *heap, uint32_t *count)
{
    nav_heap_entry result = heap[0];
    nav_heap_entry last = heap[--(*count)];
    uint32_t i = 0;
    while (i * 2u + 1u < *count) {
        uint32_t child = i * 2u + 1u;
        if (child + 1u < *count && heap[child + 1u].score < heap[child].score)
            ++child;
        if (heap[child].score >= last.score) break;
        heap[i] = heap[child];
        i = child;
    }
    if (*count != 0) heap[i] = last;
    return result;
}

static int node_position(mw_collision_grid *grid, uint32_t node,
                         float reference_y, float output[3])
{
    uint32_t gx = node % grid->columns;
    uint32_t gz = node / grid->columns;
    float floor_y;
    output[0] = grid->origin_x + ((float)gx + 0.5f) * grid->cell_size;
    output[1] = -(grid->origin_z + ((float)gz + 0.5f) * grid->cell_size);
    output[2] = reference_y;
    if (!mw_collision_grid_sample_floor(grid, output[0], -output[1],
            reference_y, -128.0f, 128.0f, &floor_y))
        return 0;
    output[2] = floor_y;
    return 1;
}

static int cached_node_position(mw_collision_grid *grid, uint32_t node,
                                float reference_y, float *positions,
                                unsigned char *valid)
{
    float *position = positions + (size_t)node * 3u;
    if (valid[node] == 0) {
        valid[node] = (unsigned char)(node_position(grid, node, reference_y,
                                                     position) ? 2 : 1);
    }
    return valid[node] == 2;
}

static int nearest_node(mw_collision_grid *grid, const float point[3],
                        uint32_t *output_node, float output_position[3],
                        int require_clear_segment)
{
    int cx = (int)floorf((point[0] - grid->origin_x) / grid->cell_size);
    int cz = (int)floorf((-point[1] - grid->origin_z) / grid->cell_size);
    int dx, dz, radius;
    float best = NAV_INFINITY;
    int found = 0;
    for (radius = 0; radius <= 2; ++radius) {
        for (dz = -radius; dz <= radius; ++dz) {
            for (dx = -radius; dx <= radius; ++dx) {
                int x = cx + dx, z = cz + dz;
                uint32_t node;
                float candidate[3], distance;
                if (abs(dx) != radius && abs(dz) != radius) continue;
                if (x < 0 || z < 0 || x >= grid->columns || z >= grid->rows)
                    continue;
                node = (uint32_t)z * grid->columns + (uint32_t)x;
                if (!node_position(grid, node, point[2], candidate)) continue;
                if (require_clear_segment
                    && body_segment_blocked(grid, point, candidate))
                    continue;
                distance = distance3(point, candidate);
                if (distance < best) {
                    best = distance;
                    *output_node = node;
                    memcpy(output_position, candidate, sizeof(candidate));
                    found = 1;
                }
            }
        }
        if (found) break;
    }
    return found;
}

int mw_navigation_next_waypoint(mw_collision_grid *grid,
                                const float from[3], const float to[3],
                                float waypoint[3])
{
    uint32_t node_count, start, goal, heap_count = 0, expanded = 0;
    uint32_t *parent = NULL;
    unsigned char *closed = NULL;
    unsigned char *position_valid = NULL;
    float *cost = NULL;
    float *positions = NULL;
    nav_heap_entry *heap = NULL;
    float start_position[3], goal_position[3];
    int result = 0;
    if (!grid || !grid->buckets || !from || !to || !waypoint
        || grid->columns == 0 || grid->rows == 0)
        return 0;
    node_count = (uint32_t)grid->columns * grid->rows;
    if (node_count > NAV_MAX_NODES
        || !nearest_node(grid, from, &start, start_position, 1)
        || !nearest_node(grid, to, &goal, goal_position, 1))
        return 0;
    if (!body_segment_blocked(grid, from, to)) {
        memcpy(waypoint, to, sizeof(float) * 3u);
        return 1;
    }
    parent = (uint32_t *)malloc((size_t)node_count * sizeof(*parent));
    closed = (unsigned char *)calloc(node_count, sizeof(*closed));
    position_valid = (unsigned char *)calloc(node_count, sizeof(*position_valid));
    cost = (float *)malloc((size_t)node_count * sizeof(*cost));
    positions = (float *)malloc((size_t)node_count * 3u * sizeof(*positions));
    heap = (nav_heap_entry *)malloc((size_t)NAV_HEAP_CAPACITY * sizeof(*heap));
    if (!parent || !closed || !position_valid || !cost || !positions || !heap)
        goto done;
    memcpy(positions + (size_t)start * 3u, start_position, sizeof(start_position));
    memcpy(positions + (size_t)goal * 3u, goal_position, sizeof(goal_position));
    position_valid[start] = 2;
    position_valid[goal] = 2;
    for (uint32_t i = 0; i < node_count; ++i) {
        parent[i] = UINT32_MAX;
        cost[i] = NAV_INFINITY;
    }
    cost[start] = 0.0f;
    if (!heap_push(heap, &heap_count, NAV_HEAP_CAPACITY, start,
                   distance3(start_position, goal_position))) goto done;
    while (heap_count && expanded < NAV_MAX_EXPANDED) {
        nav_heap_entry entry = heap_pop(heap, &heap_count);
        uint32_t current = entry.node;
        int x = (int)(current % grid->columns);
        int z = (int)(current / grid->columns);
        if (closed[current]) continue;
        if (current == goal) break;
        closed[current] = 1;
        ++expanded;
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                int nx = x + dx, nz = z + dz;
                uint32_t next;
                float a[3], b[3], edge_cost;
                if ((dx == 0 && dz == 0) || nx < 0 || nz < 0
                    || nx >= grid->columns || nz >= grid->rows) continue;
                next = (uint32_t)nz * grid->columns + (uint32_t)nx;
                if (closed[next]
                    || !cached_node_position(grid, current, from[2], positions,
                                             position_valid)
                    || !cached_node_position(grid, next, from[2], positions,
                                             position_valid))
                    continue;
                memcpy(a, positions + (size_t)current * 3u, sizeof(a));
                memcpy(b, positions + (size_t)next * 3u, sizeof(b));
                if (fabsf(a[2] - b[2]) > 48.0f) continue;
                if (body_segment_blocked(grid, a, b))
                    continue;
                edge_cost = distance3(a, b);
                if (cost[current] + edge_cost >= cost[next]) continue;
                cost[next] = cost[current] + edge_cost;
                parent[next] = current;
                if (!heap_push(heap, &heap_count, NAV_HEAP_CAPACITY, next,
                        cost[next] + distance3(b, goal_position))) goto done;
            }
        }
    }
    if (parent[goal] != UINT32_MAX) {
        uint32_t first = goal;
        while (parent[first] != start && parent[first] != UINT32_MAX)
            first = parent[first];
        if (parent[first] == start
            && cached_node_position(grid, first, from[2], positions,
                                    position_valid)) {
            memcpy(waypoint, positions + (size_t)first * 3u,
                   sizeof(float) * 3u);
            result = 1;
        }
    }
done:
    free(parent);
    free(closed);
    free(position_valid);
    free(cost);
    free(positions);
    free(heap);
    return result;
}
