#include "components/physics/pathgrid.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PGR1_HEADER_SIZE 16u
#define PGR1_NODE_SIZE 20u
#define PGR1_MAX_NODES 65535u
#define PGR1_MAX_LINKS 524280u
#define PGR1_MAX_EXPANDED 4096u
#define PGR1_HEAP_CAPACITY (PGR1_MAX_EXPANDED * 16u + 1u)

typedef struct pathgrid_heap_entry {
    uint32_t node;
    float score;
} pathgrid_heap_entry;

static uint32_t read_u32(const unsigned char *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8)
        | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static float read_f32(const unsigned char *data)
{
    uint32_t bits = read_u32(data);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

void mw_pathgrid_clear(mw_pathgrid *pathgrid)
{
    if (!pathgrid) return;
    free(pathgrid->nodes);
    free(pathgrid->links);
    memset(pathgrid, 0, sizeof(*pathgrid));
}

int mw_pathgrid_load(mw_pathgrid *pathgrid, const void *input, size_t size)
{
    const unsigned char *data = (const unsigned char *)input;
    mw_pathgrid loaded;
    size_t expected, cursor;
    uint32_t i;
    if (!pathgrid || !data || size < PGR1_HEADER_SIZE
        || memcmp(data, "PGR1", 4) != 0 || read_u32(data + 4) != 1)
        return 0;
    memset(&loaded, 0, sizeof(loaded));
    loaded.node_count = read_u32(data + 8);
    loaded.link_count = read_u32(data + 12);
    if (loaded.node_count > PGR1_MAX_NODES || loaded.link_count > PGR1_MAX_LINKS)
        return 0;
    expected = PGR1_HEADER_SIZE + (size_t)loaded.node_count * PGR1_NODE_SIZE
        + (size_t)loaded.link_count * sizeof(uint32_t);
    if (expected != size) return 0;
    loaded.nodes = loaded.node_count
        ? (mw_pathgrid_node *)calloc(loaded.node_count, sizeof(*loaded.nodes)) : NULL;
    loaded.links = loaded.link_count
        ? (uint32_t *)malloc((size_t)loaded.link_count * sizeof(*loaded.links)) : NULL;
    if ((loaded.node_count && !loaded.nodes) || (loaded.link_count && !loaded.links)) {
        mw_pathgrid_clear(&loaded);
        return 0;
    }
    cursor = PGR1_HEADER_SIZE;
    for (i = 0; i < loaded.node_count; ++i) {
        mw_pathgrid_node *node = &loaded.nodes[i];
        unsigned int axis;
        for (axis = 0; axis < 3; ++axis) {
            node->position[axis] = read_f32(data + cursor + axis * 4u);
            if (!isfinite(node->position[axis])) goto invalid;
        }
        node->first_link = read_u32(data + cursor + 12);
        node->link_count = read_u32(data + cursor + 16);
        if (node->first_link > loaded.link_count
            || node->link_count > loaded.link_count - node->first_link)
            goto invalid;
        cursor += PGR1_NODE_SIZE;
    }
    for (i = 0; i < loaded.link_count; ++i) {
        loaded.links[i] = read_u32(data + cursor);
        cursor += 4;
        if (loaded.links[i] >= loaded.node_count) goto invalid;
    }
    mw_pathgrid_clear(pathgrid);
    *pathgrid = loaded;
    return 1;
invalid:
    mw_pathgrid_clear(&loaded);
    return 0;
}

static float distance3(const float a[3], const float b[3])
{
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}

static int blocked_body_segment(const mw_collision_grid *collision,
                                const float from[3], const float to[3])
{
    static const float heights[3] = { 48.0f, 84.0f, 120.0f };
    unsigned int i;
    if (!collision || !collision->buckets) return 0;
    for (i = 0; i < 3; ++i) {
        float start[3] = { from[0], from[2] + heights[i], -from[1] };
        float end[3] = { to[0], to[2] + heights[i], -to[1] };
        if (mw_collision_grid_segment_blocked(collision, start, end)) return 1;
    }
    return 0;
}

static uint32_t nearest_node(const mw_pathgrid *pathgrid,
                             const mw_collision_grid *collision,
                             const float point[3])
{
    uint32_t i, closest = UINT32_MAX;
    float closest_distance = 2500.0f;
    for (i = 0; i < pathgrid->node_count; ++i) {
        const float distance = distance3(point, pathgrid->nodes[i].position);
        if (distance >= closest_distance) continue;
        closest_distance = distance;
        closest = i;
    }
    if (closest == UINT32_MAX) return closest;
    if (!collision || !collision->buckets) return closest;
    /* OpenMW's nearest path point selection prefers a nearby point with LOS. */
    {
        uint32_t visible = UINT32_MAX;
        float visible_distance = 2500.0f;
        for (i = 0; i < pathgrid->node_count; ++i) {
            float distance = distance3(point, pathgrid->nodes[i].position);
            if (distance >= visible_distance) continue;
            if (blocked_body_segment(collision, point,
                                     pathgrid->nodes[i].position)) continue;
            visible_distance = distance;
            visible = i;
        }
        if (visible != UINT32_MAX) return visible;
    }
    return closest;
}

static int heap_push(pathgrid_heap_entry *heap, uint32_t *count,
                     uint32_t node, float score)
{
    uint32_t i;
    if (*count >= PGR1_HEAP_CAPACITY) return 0;
    i = (*count)++;
    while (i) {
        uint32_t parent = (i - 1u) / 2u;
        if (heap[parent].score <= score) break;
        heap[i] = heap[parent];
        i = parent;
    }
    heap[i].node = node;
    heap[i].score = score;
    return 1;
}

static pathgrid_heap_entry heap_pop(pathgrid_heap_entry *heap, uint32_t *count)
{
    pathgrid_heap_entry result = heap[0];
    pathgrid_heap_entry last = heap[--(*count)];
    uint32_t i = 0;
    while (i * 2u + 1u < *count) {
        uint32_t child = i * 2u + 1u;
        if (child + 1u < *count && heap[child + 1u].score < heap[child].score)
            ++child;
        if (heap[child].score >= last.score) break;
        heap[i] = heap[child];
        i = child;
    }
    if (*count) heap[i] = last;
    return result;
}

int mw_pathgrid_next_waypoint(const mw_pathgrid *pathgrid,
                              const mw_collision_grid *collision,
                              const float from[3], const float to[3],
                              float waypoint[3])
{
    uint32_t start, goal, heap_count = 0, expanded = 0, i;
    uint32_t *parent = NULL;
    unsigned char *closed = NULL;
    float *cost = NULL;
    pathgrid_heap_entry *heap = NULL;
    int result = 0;
    if (!pathgrid || !pathgrid->nodes || !pathgrid->node_count
        || !from || !to || !waypoint)
        return 0;
    if (!blocked_body_segment(collision, from, to)) {
        memcpy(waypoint, to, sizeof(float) * 3u);
        return 1;
    }
    start = nearest_node(pathgrid, collision, from);
    goal = nearest_node(pathgrid, collision, to);
    if (start == UINT32_MAX || goal == UINT32_MAX) return 0;
    if (start == goal) return 0;
    parent = (uint32_t *)malloc((size_t)pathgrid->node_count * sizeof(*parent));
    closed = (unsigned char *)calloc(pathgrid->node_count, sizeof(*closed));
    cost = (float *)malloc((size_t)pathgrid->node_count * sizeof(*cost));
    heap = (pathgrid_heap_entry *)malloc((size_t)PGR1_HEAP_CAPACITY * sizeof(*heap));
    if (!parent || !closed || !cost || !heap) goto done;
    for (i = 0; i < pathgrid->node_count; ++i) {
        parent[i] = UINT32_MAX;
        cost[i] = 1.0e30f;
    }
    cost[start] = 0.0f;
    if (!heap_push(heap, &heap_count, start,
                   distance3(pathgrid->nodes[start].position,
                              pathgrid->nodes[goal].position))) goto done;
    while (heap_count && expanded < PGR1_MAX_EXPANDED) {
        pathgrid_heap_entry entry = heap_pop(heap, &heap_count);
        uint32_t current = entry.node;
        const mw_pathgrid_node *node = &pathgrid->nodes[current];
        uint32_t link;
        if (closed[current]) continue;
        if (current == goal) break;
        closed[current] = 1;
        ++expanded;
        for (link = 0; link < node->link_count; ++link) {
            uint32_t next = pathgrid->links[node->first_link + link];
            float edge_cost;
            if (closed[next]
                || blocked_body_segment(collision, node->position,
                                        pathgrid->nodes[next].position))
                continue;
            edge_cost = distance3(node->position, pathgrid->nodes[next].position);
            if (cost[current] + edge_cost >= cost[next]) continue;
            cost[next] = cost[current] + edge_cost;
            parent[next] = current;
            if (!heap_push(heap, &heap_count, next,
                    cost[next] + distance3(pathgrid->nodes[next].position,
                                           pathgrid->nodes[goal].position)))
                goto done;
        }
    }
    if (parent[goal] != UINT32_MAX) {
        uint32_t first = goal;
        while (parent[first] != start && parent[first] != UINT32_MAX)
            first = parent[first];
        if (parent[first] == start) {
            memcpy(waypoint, pathgrid->nodes[first].position,
                   sizeof(float) * 3u);
            result = 1;
        }
    }
done:
    free(parent);
    free(closed);
    free(cost);
    free(heap);
    return result;
}

int mw_pathgrid_choose_wander_target(const mw_pathgrid *pathgrid,
                                     const float origin[3],
                                     float radius, float target[3])
{
    uint32_t *queue = NULL;
    unsigned char *visited = NULL;
    uint32_t start, head = 0, tail = 0, i, eligible_count = 0, selected = 0;
    float radius_squared;
    int found = 0;
    if (!pathgrid || !pathgrid->nodes || pathgrid->node_count < 2
        || !origin || !target || !isfinite(radius) || radius <= 0.0f)
        return 0;
    start = UINT32_MAX;
    {
        float nearest_distance = 1.0e30f;
        for (i = 0; i < pathgrid->node_count; ++i) {
            float distance = distance3(pathgrid->nodes[i].position, origin);
            if (distance < nearest_distance) {
                nearest_distance = distance;
                start = i;
            }
        }
    }
    if (start == UINT32_MAX) return 0;
    radius_squared = radius * radius;
    queue = (uint32_t *)malloc((size_t)pathgrid->node_count * sizeof(*queue));
    visited = (unsigned char *)calloc(pathgrid->node_count, sizeof(*visited));
    if (!queue || !visited) goto done;
    visited[start] = 1;
    queue[tail++] = start;
    while (head < tail) {
        const mw_pathgrid_node *node = &pathgrid->nodes[queue[head++]];
        uint32_t link;
        for (link = 0; link < node->link_count; ++link) {
            uint32_t next = pathgrid->links[node->first_link + link];
            if (visited[next]) continue;
            visited[next] = 1;
            queue[tail++] = next;
        }
    }
    /* Reservoir selection keeps memory bounded and is uniform across reachable
       PGRD nodes inside the AIWander distance from the package's start point. */
    for (i = 0; i < pathgrid->node_count; ++i) {
        float distance_squared;
        const float *position = pathgrid->nodes[i].position;
        if (!visited[i]) continue;
        distance_squared = (position[0] - origin[0]) * (position[0] - origin[0])
            + (position[1] - origin[1]) * (position[1] - origin[1])
            + (position[2] - origin[2]) * (position[2] - origin[2]);
        if (distance_squared > radius_squared) continue;
        ++eligible_count;
        if ((uint32_t)rand() % eligible_count == 0) {
            memcpy(target, position, sizeof(float) * 3u);
            selected = i;
            found = 1;
        }
    }
    /* OpenMW adds the actor's initial position when only one PGRD node is
       available, allowing the actor to return home instead of idling forever. */
    if (found && eligible_count == 1
        && distance3(pathgrid->nodes[selected].position, origin) > 1.0f)
        memcpy(target, origin, sizeof(float) * 3u);
done:
    free(queue);
    free(visited);
    return found;
}
