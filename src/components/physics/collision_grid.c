#include "collision_grid.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PFC_HEADER_V2_SIZE 28u
#define PFC_HEADER_V3_SIZE 36u
#define PFC_MAX_FILE_SIZE (16u * 1024u * 1024u)
#define PFC_MAX_BUCKETS 16384u
#define PFC_MAX_TRIANGLES 200000u
#define PFC_MAX_INDICES 2000000u

static float dot(const float a[3], const float b[3]);

static uint16_t read_u16(const unsigned char *data)
{
    return (uint16_t)data[0] | ((uint16_t)data[1] << 8);
}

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

void mw_collision_grid_clear(mw_collision_grid *grid)
{
    if (grid == NULL) return;
    free(grid->buckets);
    free(grid->triangles);
    free(grid->indices);
    free(grid->triangle_marks);
    free(grid->owner_ignored);
    memset(grid, 0, sizeof(*grid));
}

int mw_collision_grid_load(mw_collision_grid *grid, const void *input, size_t size)
{
    const unsigned char *data = (const unsigned char *)input;
    uint16_t version, cell_size;
    uint32_t bucket_count, bucket_index;
    size_t expected_size, cursor;
    mw_collision_grid loaded;

    if (grid == NULL || data == NULL || size < PFC_HEADER_V2_SIZE || size > PFC_MAX_FILE_SIZE)
        return 0;
    memset(&loaded, 0, sizeof(loaded));
    if (memcmp(data, "PFC1", 4) != 0) return 0;
    version = read_u16(data + 4);
    cell_size = read_u16(data + 6);
    loaded.origin_x = read_f32(data + 8);
    loaded.origin_z = read_f32(data + 12);
    loaded.columns = read_u16(data + 16);
    loaded.rows = read_u16(data + 18);
    loaded.triangle_count = read_u32(data + 20);
    loaded.index_count = read_u32(data + 24);
    loaded.cell_size = (float)cell_size;
    loaded.has_owner_identity = version == 4;
    bucket_count = (uint32_t)loaded.columns * loaded.rows;
    if (!isfinite(loaded.origin_x) || !isfinite(loaded.origin_z)) return 0;
    if (version == 3 || version == 4) {
        if (size < PFC_HEADER_V3_SIZE) return 0;
        loaded.water_y = read_f32(data + 28);
        loaded.has_water = read_u32(data + 32) == 1;
        if (!isfinite(loaded.water_y) || read_u32(data + 32) > 1) return 0;
    }
    if ((version != 2 && version != 3 && version != 4) || cell_size != 128 || loaded.columns == 0 || loaded.rows == 0
        || bucket_count > PFC_MAX_BUCKETS || loaded.triangle_count == 0
        || loaded.triangle_count > 200000
        || loaded.index_count > 2000000)
        return 0;
    expected_size = (version >= 3 ? PFC_HEADER_V3_SIZE : PFC_HEADER_V2_SIZE)
        + (size_t)bucket_count * 8u
        + (size_t)loaded.triangle_count * (version == 4 ? 40u : 36u)
        + (size_t)loaded.index_count * 4u;
    if (expected_size != size) return 0;

    loaded.buckets = (mw_collision_bucket *)malloc((size_t)bucket_count * sizeof(*loaded.buckets));
    loaded.triangles = (mw_collision_triangle *)malloc(
        (size_t)loaded.triangle_count * sizeof(*loaded.triangles));
    loaded.indices = loaded.index_count
        ? (uint32_t *)malloc((size_t)loaded.index_count * sizeof(*loaded.indices)) : NULL;
    loaded.triangle_marks = (uint32_t *)calloc(loaded.triangle_count,
                                                sizeof(*loaded.triangle_marks));
    if (loaded.has_owner_identity)
        loaded.owner_ignored = (uint8_t *)calloc(loaded.triangle_count,
                                                    sizeof(*loaded.owner_ignored));
    if (loaded.buckets == NULL || loaded.triangles == NULL
        || (loaded.index_count != 0 && loaded.indices == NULL)
        || loaded.triangle_marks == NULL
        || (loaded.has_owner_identity && loaded.owner_ignored == NULL)) {
        mw_collision_grid_clear(&loaded);
        return 0;
    }

    cursor = version >= 3 ? PFC_HEADER_V3_SIZE : PFC_HEADER_V2_SIZE;
    for (bucket_index = 0; bucket_index < bucket_count; ++bucket_index) {
        loaded.buckets[bucket_index].first = read_u32(data + cursor);
        loaded.buckets[bucket_index].count = read_u32(data + cursor + 4);
        cursor += 8;
        if (loaded.buckets[bucket_index].first > loaded.index_count
            || loaded.buckets[bucket_index].count
                > loaded.index_count - loaded.buckets[bucket_index].first) {
            mw_collision_grid_clear(&loaded);
            return 0;
        }
    }
    for (bucket_index = 0; bucket_index < loaded.triangle_count; ++bucket_index) {
        unsigned int component;
        for (component = 0; component < 9; ++component) {
            loaded.triangles[bucket_index].position[component] = read_f32(data + cursor + component * 4);
            if (!isfinite(loaded.triangles[bucket_index].position[component])) {
                mw_collision_grid_clear(&loaded);
                return 0;
            }
        }
        if (version == 4) {
            loaded.triangles[bucket_index].owner_identity = read_u32(data + cursor + 36);
            cursor += 40;
        } else {
            loaded.triangles[bucket_index].owner_identity = UINT32_MAX;
            cursor += 36;
        }
    }
    for (bucket_index = 0; bucket_index < loaded.index_count; ++bucket_index) {
        loaded.indices[bucket_index] = read_u32(data + cursor);
        cursor += 4;
        if (loaded.indices[bucket_index] >= loaded.triangle_count) {
            mw_collision_grid_clear(&loaded);
            return 0;
        }
    }
    mw_collision_grid_clear(grid);
    *grid = loaded;
    return 1;
}

static int triangle_bucket_bounds(const mw_collision_grid *grid,
                                  const float position[9],
                                  int *min_x, int *max_x,
                                  int *min_z, int *max_z)
{
    float low_x = position[0], high_x = position[0];
    float low_z = position[2], high_z = position[2];
    const float end_x = grid->origin_x + grid->columns * grid->cell_size;
    const float end_z = grid->origin_z + grid->rows * grid->cell_size;
    for (unsigned int vertex = 1; vertex < 3; ++vertex) {
        const float x = position[vertex * 3u];
        const float z = position[vertex * 3u + 2u];
        if (x < low_x) low_x = x;
        if (x > high_x) high_x = x;
        if (z < low_z) low_z = z;
        if (z > high_z) high_z = z;
    }
    if (!isfinite(end_x) || !isfinite(end_z)
        || high_x < grid->origin_x || low_x > end_x
        || high_z < grid->origin_z || low_z > end_z) return 0;
    /* Clip before conversion: a triangle may cover the whole grid while its
       vertices lie far outside the int range used for bucket coordinates. */
    if (low_x < grid->origin_x) low_x = grid->origin_x;
    if (high_x > end_x) high_x = end_x;
    if (low_z < grid->origin_z) low_z = grid->origin_z;
    if (high_z > end_z) high_z = end_z;
    *min_x = (int)floorf((low_x - grid->origin_x) / grid->cell_size);
    *max_x = (int)floorf((high_x - grid->origin_x) / grid->cell_size);
    *min_z = (int)floorf((low_z - grid->origin_z) / grid->cell_size);
    *max_z = (int)floorf((high_z - grid->origin_z) / grid->cell_size);
    if (*min_x < 0) *min_x = 0;
    if (*min_z < 0) *min_z = 0;
    if (*max_x >= grid->columns) *max_x = grid->columns - 1;
    if (*max_z >= grid->rows) *max_z = grid->rows - 1;
    return *min_x <= *max_x && *min_z <= *max_z;
}

int mw_collision_grid_append_triangles(mw_collision_grid *grid,
                                       const mw_collision_triangle *triangles,
                                       uint32_t triangle_count)
{
    uint32_t bucket_count;
    uint64_t combined_count;
    uint32_t *counts = NULL, *cursor = NULL, *indices = NULL;
    mw_collision_bucket *buckets = NULL;
    mw_collision_triangle *combined = NULL;
    uint32_t *marks = NULL;
    uint8_t *ignored = NULL;
    uint32_t index_count = 0;

    if (grid == NULL || grid->buckets == NULL || grid->triangles == NULL
        || triangles == NULL || triangle_count == 0
        || !isfinite(grid->origin_x) || !isfinite(grid->origin_z)
        || !isfinite(grid->cell_size) || grid->cell_size <= 0.0f
        || (uint32_t)grid->columns * grid->rows == 0
        || (uint32_t)grid->columns * grid->rows > PFC_MAX_BUCKETS)
        return 0;
    bucket_count = (uint32_t)grid->columns * grid->rows;
    combined_count = (uint64_t)grid->triangle_count + triangle_count;
    if (combined_count > PFC_MAX_TRIANGLES) return 0;
    for (uint32_t i = 0; i < triangle_count; ++i)
        for (unsigned int component = 0; component < 9; ++component)
            if (!isfinite(triangles[i].position[component])) return 0;

    counts = (uint32_t *)calloc(bucket_count, sizeof(*counts));
    combined = (mw_collision_triangle *)malloc(
        (size_t)combined_count * sizeof(*combined));
    marks = (uint32_t *)calloc((size_t)combined_count, sizeof(*marks));
    ignored = (uint8_t *)calloc((size_t)combined_count, sizeof(*ignored));
    if (counts == NULL || combined == NULL || marks == NULL || ignored == NULL)
        goto failed;
    memcpy(combined, grid->triangles,
           (size_t)grid->triangle_count * sizeof(*combined));
    memcpy(combined + grid->triangle_count, triangles,
           (size_t)triangle_count * sizeof(*combined));
    if (grid->owner_ignored != NULL)
        memcpy(ignored, grid->owner_ignored,
               (size_t)grid->triangle_count * sizeof(*ignored));

    for (uint32_t triangle = 0; triangle < (uint32_t)combined_count; ++triangle) {
        int min_x, max_x, min_z, max_z;
        if (!triangle_bucket_bounds(grid, combined[triangle].position,
                &min_x, &max_x, &min_z, &max_z)) continue;
        for (int z = min_z; z <= max_z; ++z)
            for (int x = min_x; x <= max_x; ++x) {
                uint32_t *count = &counts[(uint32_t)z * grid->columns + x];
                if (*count == UINT32_MAX) goto failed;
                ++*count;
                if (++index_count > PFC_MAX_INDICES) goto failed;
            }
    }
    buckets = (mw_collision_bucket *)malloc(
        (size_t)bucket_count * sizeof(*buckets));
    indices = index_count != 0
        ? (uint32_t *)malloc((size_t)index_count * sizeof(*indices)) : NULL;
    cursor = (uint32_t *)malloc((size_t)bucket_count * sizeof(*cursor));
    if (buckets == NULL || cursor == NULL || (index_count != 0 && indices == NULL))
        goto failed;
    uint32_t offset = 0;
    for (uint32_t bucket = 0; bucket < bucket_count; ++bucket) {
        buckets[bucket].first = offset;
        buckets[bucket].count = counts[bucket];
        cursor[bucket] = offset;
        offset += counts[bucket];
    }
    for (uint32_t triangle = 0; triangle < (uint32_t)combined_count; ++triangle) {
        int min_x, max_x, min_z, max_z;
        if (!triangle_bucket_bounds(grid, combined[triangle].position,
                &min_x, &max_x, &min_z, &max_z)) continue;
        for (int z = min_z; z <= max_z; ++z)
            for (int x = min_x; x <= max_x; ++x) {
                const uint32_t bucket = (uint32_t)z * grid->columns + x;
                indices[cursor[bucket]++] = triangle;
            }
    }

    free(grid->triangles);
    free(grid->buckets);
    free(grid->indices);
    free(grid->triangle_marks);
    free(grid->owner_ignored);
    grid->triangles = combined;
    grid->triangle_count = (uint32_t)combined_count;
    grid->buckets = buckets;
    grid->indices = indices;
    grid->index_count = index_count;
    grid->triangle_marks = marks;
    grid->owner_ignored = ignored;
    grid->has_owner_identity = 1;
    grid->query_stamp = 0;
    free(counts);
    free(cursor);
    return 1;

failed:
    free(counts);
    free(cursor);
    free(indices);
    free(buckets);
    free(combined);
    free(marks);
    free(ignored);
    return 0;
}

static int compare_owner_identity(const void *left, const void *right)
{
    uint32_t a = *(const uint32_t *)left;
    uint32_t b = *(const uint32_t *)right;
    return a < b ? -1 : a > b;
}

void mw_collision_grid_ignore_owners(mw_collision_grid *grid,
                                    const uint32_t *owner_identities,
                                    size_t owner_count)
{
    uint32_t *sorted;
    if (grid == NULL || grid->triangles == NULL || grid->owner_ignored == NULL
        || !grid->has_owner_identity || owner_identities == NULL
        || owner_count == 0) return;
    if (owner_count > SIZE_MAX / sizeof(*sorted)) return;
    sorted = (uint32_t *)malloc(owner_count * sizeof(*sorted));
    if (sorted == NULL) {
        /* Preserve correctness if the temporary sort buffer cannot be allocated. */
        for (size_t owner = 0; owner < owner_count; ++owner) {
            if (owner_identities[owner] == UINT32_MAX) continue;
            for (uint32_t i = 0; i < grid->triangle_count; ++i)
                if (grid->triangles[i].owner_identity == owner_identities[owner])
                    grid->owner_ignored[i] = 1;
        }
        return;
    }
    memcpy(sorted, owner_identities, owner_count * sizeof(*sorted));
    qsort(sorted, owner_count, sizeof(*sorted), compare_owner_identity);
    for (uint32_t i = 0; i < grid->triangle_count; ++i) {
        uint32_t owner = grid->triangles[i].owner_identity;
        if (owner != UINT32_MAX
            && bsearch(&owner, sorted, owner_count, sizeof(*sorted),
                       compare_owner_identity) != NULL)
            grid->owner_ignored[i] = 1;
    }
    free(sorted);
}

void mw_collision_grid_ignore_owner(mw_collision_grid *grid,
                                    uint32_t owner_identity)
{
    mw_collision_grid_ignore_owners(grid, &owner_identity, 1);
}

static int triangle_is_ignored(const mw_collision_grid *grid, uint32_t index)
{
    return grid->owner_ignored != NULL && grid->owner_ignored[index] != 0;
}

static int get_bucket(const mw_collision_grid *grid, float x, float z,
                      const mw_collision_bucket **bucket)
{
    int grid_x, grid_z;
    if (grid == NULL || grid->buckets == NULL || bucket == NULL) return 0;
    grid_x = (int)floorf((x - grid->origin_x) / grid->cell_size);
    grid_z = (int)floorf((z - grid->origin_z) / grid->cell_size);
    if (grid_x < 0 || grid_z < 0 || grid_x >= grid->columns || grid_z >= grid->rows) return 0;
    *bucket = &grid->buckets[(uint32_t)grid_z * grid->columns + (uint32_t)grid_x];
    return 1;
}

static int segment_hits_triangle(const float start[3], const float direction[3],
                                 const float *triangle)
{
    const float epsilon = 1.0e-5f;
    float edge1[3], edge2[3], cross[3], offset[3], q[3];
    float determinant, inverse, u, v, t;
    unsigned int axis;

    for (axis = 0; axis < 3; ++axis) {
        edge1[axis] = triangle[3 + axis] - triangle[axis];
        edge2[axis] = triangle[6 + axis] - triangle[axis];
    }
    cross[0] = direction[1] * edge2[2] - direction[2] * edge2[1];
    cross[1] = direction[2] * edge2[0] - direction[0] * edge2[2];
    cross[2] = direction[0] * edge2[1] - direction[1] * edge2[0];
    determinant = dot(edge1, cross);
    if (fabsf(determinant) < epsilon) return 0;

    inverse = 1.0f / determinant;
    for (axis = 0; axis < 3; ++axis) offset[axis] = start[axis] - triangle[axis];
    u = dot(offset, cross) * inverse;
    if (u < -epsilon || u > 1.0f + epsilon) return 0;

    q[0] = offset[1] * edge1[2] - offset[2] * edge1[1];
    q[1] = offset[2] * edge1[0] - offset[0] * edge1[2];
    q[2] = offset[0] * edge1[1] - offset[1] * edge1[0];
    v = dot(direction, q) * inverse;
    if (v < -epsilon || u + v > 1.0f + epsilon) return 0;
    t = dot(edge2, q) * inverse;
    return t > 0.02f && t < 0.96f;
}

int mw_collision_grid_segment_blocked(const mw_collision_grid *grid,
                                      const float start[3], const float end[3])
{
    int cell_x, cell_z, step_x, step_z;
    float direction[3];
    float delta_x, delta_z, next_x, next_z, t = 0.0f;
    uint32_t traversed = 0;

    if (grid == NULL || grid->buckets == NULL || start == NULL || end == NULL)
        return 0;
    direction[0] = end[0] - start[0];
    direction[1] = end[1] - start[1];
    direction[2] = end[2] - start[2];
    cell_x = (int)floorf((start[0] - grid->origin_x) / grid->cell_size);
    cell_z = (int)floorf((start[2] - grid->origin_z) / grid->cell_size);
    step_x = direction[0] > 0.0f ? 1 : direction[0] < 0.0f ? -1 : 0;
    step_z = direction[2] > 0.0f ? 1 : direction[2] < 0.0f ? -1 : 0;

    if (step_x == 0) {
        delta_x = next_x = INFINITY;
    } else {
        float boundary = grid->origin_x
            + (cell_x + (step_x > 0 ? 1 : 0)) * grid->cell_size;
        delta_x = grid->cell_size / fabsf(direction[0]);
        next_x = (boundary - start[0]) / direction[0];
    }
    if (step_z == 0) {
        delta_z = next_z = INFINITY;
    } else {
        float boundary = grid->origin_z
            + (cell_z + (step_z > 0 ? 1 : 0)) * grid->cell_size;
        delta_z = grid->cell_size / fabsf(direction[2]);
        next_z = (boundary - start[2]) / direction[2];
    }

    while (t <= 1.0f && traversed < (uint32_t)grid->columns + grid->rows + 2u) {
        const mw_collision_bucket *bucket;
        uint32_t offset;
        if (cell_x < 0 || cell_z < 0
            || cell_x >= grid->columns || cell_z >= grid->rows) return 0;
        bucket = &grid->buckets[(uint32_t)cell_z * grid->columns + (uint32_t)cell_x];
        for (offset = 0; offset < bucket->count; ++offset) {
            uint32_t index = grid->indices[bucket->first + offset];
            const float *triangle = grid->triangles[index].position;
            if (triangle_is_ignored(grid, index)) continue;
            if (segment_hits_triangle(start, direction, triangle)) return 1;
        }

        if (next_x < next_z) {
            t = next_x;
            next_x += delta_x;
            cell_x += step_x;
        } else if (next_z < next_x) {
            t = next_z;
            next_z += delta_z;
            cell_z += step_z;
        } else {
            t = next_x;
            next_x += delta_x;
            next_z += delta_z;
            cell_x += step_x;
            cell_z += step_z;
        }
        traversed++;
    }
    return 0;
}

static int ray_hits_triangle(const float origin[3], const float direction[3],
                             const float *triangle, float *distance)
{
    const float epsilon = 1.0e-5f;
    float edge1[3], edge2[3], p[3], offset[3], q[3];
    float determinant, inverse, u, v, t;
    unsigned int axis;
    for (axis = 0; axis < 3; ++axis) {
        edge1[axis] = triangle[3 + axis] - triangle[axis];
        edge2[axis] = triangle[6 + axis] - triangle[axis];
    }
    p[0] = direction[1] * edge2[2] - direction[2] * edge2[1];
    p[1] = direction[2] * edge2[0] - direction[0] * edge2[2];
    p[2] = direction[0] * edge2[1] - direction[1] * edge2[0];
    determinant = dot(edge1, p);
    if (fabsf(determinant) < epsilon) return 0;
    inverse = 1.0f / determinant;
    for (axis = 0; axis < 3; ++axis) offset[axis] = origin[axis] - triangle[axis];
    u = dot(offset, p) * inverse;
    if (u < -epsilon || u > 1.0f + epsilon) return 0;
    q[0] = offset[1] * edge1[2] - offset[2] * edge1[1];
    q[1] = offset[2] * edge1[0] - offset[0] * edge1[2];
    q[2] = offset[0] * edge1[1] - offset[1] * edge1[0];
    v = dot(direction, q) * inverse;
    if (v < -epsilon || u + v > 1.0f + epsilon) return 0;
    t = dot(edge2, q) * inverse;
    if (!isfinite(t) || t <= 0.02f) return 0;
    *distance = t;
    return 1;
}

int mw_collision_grid_raycast(mw_collision_grid *grid, const float origin[3],
                              const float direction[3], float max_distance,
                              float *hit_distance, uint32_t *owner_identity,
                              int *owner_identity_available)
{
    int cell_x, cell_z, step_x, step_z;
    float delta_x, delta_z, next_x, next_z, traversed_distance = 0.0f;
    float nearest;
    uint32_t nearest_index = UINT32_MAX;
    uint32_t traversed = 0, stamp;
    unsigned int axis;
    int found = 0;
    if (grid == NULL || grid->buckets == NULL || grid->triangle_marks == NULL
        || origin == NULL || direction == NULL || !isfinite(max_distance)
        || max_distance < 0.0f)
        return 0;
    for (axis = 0; axis < 3; ++axis)
        if (!isfinite(origin[axis]) || !isfinite(direction[axis])) return 0;
    if (direction[0] * direction[0] + direction[1] * direction[1]
        + direction[2] * direction[2] < 1.0e-8f)
        return 0;
    cell_x = (int)floorf((origin[0] - grid->origin_x) / grid->cell_size);
    cell_z = (int)floorf((origin[2] - grid->origin_z) / grid->cell_size);
    step_x = direction[0] > 0.0f ? 1 : direction[0] < 0.0f ? -1 : 0;
    step_z = direction[2] > 0.0f ? 1 : direction[2] < 0.0f ? -1 : 0;
    if (step_x == 0) delta_x = next_x = INFINITY;
    else {
        float boundary = grid->origin_x
            + (cell_x + (step_x > 0 ? 1 : 0)) * grid->cell_size;
        delta_x = grid->cell_size / fabsf(direction[0]);
        next_x = (boundary - origin[0]) / direction[0];
    }
    if (step_z == 0) delta_z = next_z = INFINITY;
    else {
        float boundary = grid->origin_z
            + (cell_z + (step_z > 0 ? 1 : 0)) * grid->cell_size;
        delta_z = grid->cell_size / fabsf(direction[2]);
        next_z = (boundary - origin[2]) / direction[2];
    }
    stamp = ++grid->query_stamp;
    if (stamp == 0) {
        memset(grid->triangle_marks, 0,
               (size_t)grid->triangle_count * sizeof(*grid->triangle_marks));
        stamp = grid->query_stamp = 1;
    }
    nearest = max_distance;
    while (traversed_distance <= nearest
           && traversed < (uint32_t)grid->columns + grid->rows + 2u) {
        const mw_collision_bucket *bucket;
        uint32_t offset;
        if (cell_x < 0 || cell_z < 0
            || cell_x >= grid->columns || cell_z >= grid->rows) break;
        bucket = &grid->buckets[(uint32_t)cell_z * grid->columns + (uint32_t)cell_x];
        for (offset = 0; offset < bucket->count; ++offset) {
            uint32_t index = grid->indices[bucket->first + offset];
            float distance;
            if (grid->triangle_marks[index] == stamp) continue;
            grid->triangle_marks[index] = stamp;
            if (grid->owner_ignored != NULL && grid->owner_ignored[index]) continue;
            if (ray_hits_triangle(origin, direction,
                    grid->triangles[index].position, &distance)
                && distance <= nearest) {
                nearest = distance;
                nearest_index = index;
                found = 1;
            }
        }
        if (next_x < next_z) {
            traversed_distance = next_x;
            next_x += delta_x;
            cell_x += step_x;
        } else if (next_z < next_x) {
            traversed_distance = next_z;
            next_z += delta_z;
            cell_z += step_z;
        } else {
            traversed_distance = next_x;
            next_x += delta_x;
            next_z += delta_z;
            cell_x += step_x;
            cell_z += step_z;
        }
        traversed++;
    }
    if (!found) return 0;
    if (hit_distance != NULL) *hit_distance = nearest;
    if (owner_identity != NULL)
        *owner_identity = grid->triangles[nearest_index].owner_identity;
    if (owner_identity_available != NULL)
        *owner_identity_available = grid->has_owner_identity;
    return 1;
}

static void triangle_normal(const float *p, float *nx, float *ny, float *nz)
{
    float abx = p[3] - p[0], aby = p[4] - p[1], abz = p[5] - p[2];
    float acx = p[6] - p[0], acy = p[7] - p[1], acz = p[8] - p[2];
    *nx = aby * acz - abz * acy;
    *ny = abz * acx - abx * acz;
    *nz = abx * acy - aby * acx;
}

int mw_collision_grid_find_floor(const mw_collision_grid *grid,
                                 float x, float z, float reference_y,
                                 float minimum_delta, float maximum_delta,
                                 int selection, float *floor_y)
{
    const mw_collision_bucket *bucket;
    uint32_t offset;
    int found = 0;
    float best_score = 1.0e30f;
    if (floor_y == NULL || !get_bucket(grid, x, z, &bucket)) return 0;
    for (offset = 0; offset < bucket->count; ++offset) {
        uint32_t index = grid->indices[bucket->first + offset];
        const float *p = grid->triangles[index].position;
        float abx = p[3] - p[0], abz = p[5] - p[2];
        float acx = p[6] - p[0], acz = p[8] - p[2];
        float area = abx * acz - abz * acx;
        float nx, ny, nz, normal_length;
        float u, v, w, candidate_y, score;
        if (triangle_is_ignored(grid, index) || (area > -0.001f && area < 0.001f)) continue;
        u = ((x - p[0]) * acz - (z - p[2]) * acx) / area;
        v = (abx * (z - p[2]) - abz * (x - p[0])) / area;
        w = 1.0f - u - v;
        if (u < -0.001f || v < -0.001f || w < -0.001f) continue;
        triangle_normal(p, &nx, &ny, &nz);
        normal_length = sqrtf(nx * nx + ny * ny + nz * nz);
        if (normal_length < 0.001f || fabsf(ny) < normal_length * 0.694f) continue;
        candidate_y = u * p[4] + v * p[7] + w * p[1];
        if (selection < 0) {
            score = candidate_y;
            if (found && candidate_y >= *floor_y) continue;
        } else {
            float delta = candidate_y - reference_y;
            if (delta > maximum_delta || delta < minimum_delta) continue;
            score = selection > 0 ? -candidate_y : fabsf(delta);
        }
        if (!found || score < best_score) {
            best_score = score;
            *floor_y = candidate_y;
            found = 1;
        }
    }
    return found;
}

/* Adapted from MW3DS source/mwphysics/physicssystem.cpp collisionFootFloor.
 * Check the five-point player footprint in one bucket traversal (coordinates
 * are converted to the PSP's X/Z ground plane with Y up). */
static int land_triangle(const float *p)
{
    static const unsigned int horizontal_axes[2] = {0, 2};
    unsigned int vertex, axis;
    for (vertex = 0; vertex < 3; ++vertex)
        for (axis = 0; axis < 2; ++axis) {
            unsigned int component = horizontal_axes[axis];
            float value = p[vertex * 3 + component] * (1.0f / 128.0f);
            if (fabsf(value - roundf(value)) > 0.01f)
                return 0;
        }
    return fabsf(p[0] - p[3]) < 130.0f
        && fabsf(p[0] - p[6]) < 130.0f
        && fabsf(p[3] - p[6]) < 130.0f
        && fabsf(p[2] - p[5]) < 130.0f
        && fabsf(p[2] - p[8]) < 130.0f
        && fabsf(p[5] - p[8]) < 130.0f;
}

static int sample_floor(mw_collision_grid *grid, float x, float z,
                        float reference_y, float minimum_delta,
                        float maximum_delta, float *floor_y,
                        int include_terrain)
{
    static const float offsets[5][2] = {
        { 0.0f, 0.0f }, { 15.4f, 0.0f }, { -15.4f, 0.0f },
        { 0.0f, 15.4f }, { 0.0f, -15.4f }
    };
    const float reach = 15.4f;
    const float minimum_normal_y_squared = 0.48255f; /* cos(46 degrees)^2 */
    int min_x, max_x, min_z, max_z, grid_x, grid_z;
    uint32_t stamp;
    int found = 0;
    float best_height = -INFINITY;
    if (grid == NULL || floor_y == NULL || grid->buckets == NULL
        || grid->triangle_marks == NULL || !isfinite(x) || !isfinite(z))
        return 0;
    min_x = (int)floorf((x - reach - grid->origin_x) / grid->cell_size);
    max_x = (int)floorf((x + reach - grid->origin_x) / grid->cell_size);
    min_z = (int)floorf((z - reach - grid->origin_z) / grid->cell_size);
    max_z = (int)floorf((z + reach - grid->origin_z) / grid->cell_size);
    if (max_x < 0 || max_z < 0 || min_x >= grid->columns || min_z >= grid->rows)
        return 0;
    if (min_x < 0) min_x = 0;
    if (min_z < 0) min_z = 0;
    if (max_x >= grid->columns) max_x = grid->columns - 1;
    if (max_z >= grid->rows) max_z = grid->rows - 1;
    stamp = ++grid->query_stamp;
    if (stamp == 0) {
        memset(grid->triangle_marks, 0,
               (size_t)grid->triangle_count * sizeof(*grid->triangle_marks));
        stamp = grid->query_stamp = 1;
    }
    for (grid_z = min_z; grid_z <= max_z; ++grid_z) {
        for (grid_x = min_x; grid_x <= max_x; ++grid_x) {
            const mw_collision_bucket *bucket =
                &grid->buckets[(uint32_t)grid_z * grid->columns + (uint32_t)grid_x];
            uint32_t offset;
            for (offset = 0; offset < bucket->count; ++offset) {
                uint32_t triangle_index = grid->indices[bucket->first + offset];
                const float *p;
                float abx, abz, acx, acz, area, nx, ny, nz, normal_squared;
                float minimum_vertex_x, maximum_vertex_x;
                float minimum_vertex_z, maximum_vertex_z;
                unsigned int sample;
                int is_terrain;
                if (grid->triangle_marks[triangle_index] == stamp) continue;
                grid->triangle_marks[triangle_index] = stamp;
                if (triangle_is_ignored(grid, triangle_index)) continue;
                p = grid->triangles[triangle_index].position;
                abx = p[3] - p[0]; abz = p[5] - p[2];
                acx = p[6] - p[0]; acz = p[8] - p[2];
                area = abx * acz - abz * acx;
                if (fabsf(area) < 1.0e-4f) continue;
                minimum_vertex_x = fminf(p[0], fminf(p[3], p[6]));
                maximum_vertex_x = fmaxf(p[0], fmaxf(p[3], p[6]));
                minimum_vertex_z = fminf(p[2], fminf(p[5], p[8]));
                maximum_vertex_z = fmaxf(p[2], fmaxf(p[5], p[8]));
                if (maximum_vertex_x < x - reach || minimum_vertex_x > x + reach
                    || maximum_vertex_z < z - reach || minimum_vertex_z > z + reach)
                    continue;
                triangle_normal(p, &nx, &ny, &nz);
                normal_squared = nx * nx + ny * ny + nz * nz;
                if (normal_squared < 1.0e-6f) continue;
                is_terrain = land_triangle(p);
                if (!include_terrain && is_terrain) continue;
                /* MW3DS/OpenMW let actors step over steep object ramps, but keep
                   terrain within the player's 46-degree walk slope. */
                if (ny * ny < minimum_normal_y_squared * normal_squared
                    && (is_terrain
                        || ny * ny < 0.25f * normal_squared))
                    continue;
                for (sample = 0; sample < 5; ++sample) {
                    float sample_x = x + offsets[sample][0];
                    float sample_z = z + offsets[sample][1];
                    float u, v, w, candidate_y, delta;
                    if (sample_x < minimum_vertex_x || sample_x > maximum_vertex_x
                        || sample_z < minimum_vertex_z || sample_z > maximum_vertex_z)
                        continue;
                    u = ((sample_x - p[0]) * acz
                         - (sample_z - p[2]) * acx) / area;
                    v = (abx * (sample_z - p[2])
                         - abz * (sample_x - p[0])) / area;
                    w = 1.0f - u - v;
                    if (u < -0.001f || v < -0.001f || w < -0.001f)
                        continue;
                    candidate_y = u * p[4] + v * p[7] + w * p[1];
                    delta = candidate_y - reference_y;
                    if (delta < minimum_delta || delta > maximum_delta)
                        continue;
                    if (!found || candidate_y > best_height) {
                        best_height = candidate_y;
                        found = 1;
                    }
                }
            }
        }
    }
    if (found) *floor_y = best_height;
    return found;
}

int mw_collision_grid_sample_floor(mw_collision_grid *grid,
                                   float x, float z, float reference_y,
                                   float minimum_delta, float maximum_delta,
                                   float *floor_y)
{
    return sample_floor(grid, x, z, reference_y, minimum_delta,
                        maximum_delta, floor_y, 1);
}

int mw_collision_grid_sample_object_floor(mw_collision_grid *grid,
                                   float x, float z, float reference_y,
                                   float minimum_delta, float maximum_delta,
                                   float *floor_y)
{
    return sample_floor(grid, x, z, reference_y, minimum_delta,
                        maximum_delta, floor_y, 0);
}

int mw_collision_grid_find_nearest_floor(const mw_collision_grid *grid,
                                         float x, float z, float *floor_y)
{
    const mw_collision_bucket *bucket;
    uint32_t offset;
    float best_height = 0.0f;
    float best_vertical_distance = 1.0e30f;
    int found = 0;
    if (floor_y == NULL || !get_bucket(grid, x, z, &bucket)) return 0;
    for (offset = 0; offset < bucket->count; ++offset) {
        uint32_t index = grid->indices[bucket->first + offset];
        const float *p = grid->triangles[index].position;
        float abx = p[3] - p[0], abz = p[5] - p[2];
        float acx = p[6] - p[0], acz = p[8] - p[2];
        float area = abx * acz - abz * acx;
        float u, v, w, candidate_y, vertical_distance;
        float nx, ny, nz, normal_length;
        if (triangle_is_ignored(grid, index) || (area > -0.001f && area < 0.001f)) continue;
        u = ((x - p[0]) * acz - (z - p[2]) * acx) / area;
        v = (abx * (z - p[2]) - abz * (x - p[0])) / area;
        w = 1.0f - u - v;
        if (u < -0.001f || v < -0.001f || w < -0.001f) continue;
        triangle_normal(p, &nx, &ny, &nz);
        normal_length = sqrtf(nx * nx + ny * ny + nz * nz);
        if (normal_length < 0.001f || fabsf(ny) < normal_length * 0.694f)
            continue;
        candidate_y = u * p[4] + v * p[7] + w * p[1];
        vertical_distance = fabsf(candidate_y - *floor_y);
        if (!found || vertical_distance < best_vertical_distance) {
            best_height = candidate_y;
            best_vertical_distance = vertical_distance;
            found = 1;
        }
    }
    if (found) *floor_y = best_height;
    return found;
}

static int vertical_ray_clear(const mw_collision_grid *grid, float x, float z,
                              float feet_y)
{
    const mw_collision_bucket *bucket;
    uint32_t offset;
    float lower_y = feet_y + 34.0f;
    float upper_y = feet_y + 128.0f;
    if (!get_bucket(grid, x, z, &bucket)) return 0;
    for (offset = 0; offset < bucket->count; ++offset) {
        uint32_t index = grid->indices[bucket->first + offset];
        const float *p = grid->triangles[index].position;
        float abx = p[3] - p[0], abz = p[5] - p[2];
        float acx = p[6] - p[0], acz = p[8] - p[2];
        float area = abx * acz - abz * acx;
        float u, v, w, hit_y;
        if (triangle_is_ignored(grid, index) || (area > -0.001f && area < 0.001f)) continue;
        u = ((x - p[0]) * acz - (z - p[2]) * acx) / area;
        v = (abx * (z - p[2]) - abz * (x - p[0])) / area;
        w = 1.0f - u - v;
        if (u < -0.001f || v < -0.001f || w < -0.001f) continue;
        hit_y = u * p[4] + v * p[7] + w * p[1];
        if (hit_y >= lower_y && hit_y <= upper_y) return 0;
    }
    return 1;
}

int mw_collision_grid_body_fits(const mw_collision_grid *grid,
                                float x, float z, float feet_y)
{
    static const float offsets[5][2] = {
        { 0.0f, 0.0f }, { 15.4f, 0.0f }, { -15.4f, 0.0f },
        { 0.0f, 15.4f }, { 0.0f, -15.4f }
    };
    unsigned int sample;
    for (sample = 0; sample < 5; ++sample) {
        if (!vertical_ray_clear(grid, x + offsets[sample][0],
                                z + offsets[sample][1], feet_y))
            return 0;
    }
    return 1;
}

static float dot(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* Adapted from MW3DS physicssystem.cpp collisionPushSphere/closestOnTriangle.
 * Source: 3ds-conspiracy/mw3ds, GPL-3.0-or-later; coordinates use PSP Y-up. */
static void closest_point_on_triangle(const float point[3], const float a[3],
                                     const float b[3], const float c[3], float out[3])
{
    float ab[3], ac[3], ap[3], bp[3], cp[3];
    float d1, d2, d3, d4, d5, d6, vc, vb, va;
    unsigned int axis;
    for (axis = 0; axis < 3; ++axis) {
        ab[axis] = b[axis] - a[axis];
        ac[axis] = c[axis] - a[axis];
        ap[axis] = point[axis] - a[axis];
    }
    d1 = dot(ab, ap); d2 = dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) { memcpy(out, a, 3 * sizeof(float)); return; }
    for (axis = 0; axis < 3; ++axis) bp[axis] = point[axis] - b[axis];
    d3 = dot(ab, bp); d4 = dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) { memcpy(out, b, 3 * sizeof(float)); return; }
    vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        float v = d1 / (d1 - d3);
        for (axis = 0; axis < 3; ++axis) out[axis] = a[axis] + v * ab[axis];
        return;
    }
    for (axis = 0; axis < 3; ++axis) cp[axis] = point[axis] - c[axis];
    d5 = dot(ab, cp); d6 = dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) { memcpy(out, c, 3 * sizeof(float)); return; }
    vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        float w = d2 / (d2 - d6);
        for (axis = 0; axis < 3; ++axis) out[axis] = a[axis] + w * ac[axis];
        return;
    }
    va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f) {
        float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        for (axis = 0; axis < 3; ++axis) out[axis] = b[axis] + w * (c[axis] - b[axis]);
        return;
    }
    {
        float inverse = 1.0f / (va + vb + vc);
        float v = vb * inverse, w = vc * inverse;
        for (axis = 0; axis < 3; ++axis) out[axis] = a[axis] + ab[axis] * v + ac[axis] * w;
    }
}

static int triangle_outside_sphere_axis(const float *p, unsigned int axis,
                                        float center, float radius)
{
    float low = center - radius;
    float high = center + radius;
    return (p[axis] < low && p[axis + 3] < low && p[axis + 6] < low)
        || (p[axis] > high && p[axis + 3] > high && p[axis + 6] > high);
}

int mw_collision_grid_push_sphere(mw_collision_grid *grid, float center[3],
                                  float radius, int horizontal_only)
{
    int min_x, max_x, min_z, max_z, grid_x, grid_z;
    uint32_t stamp;
    int touched = 0;
    float radius_squared = radius * radius;
    if (grid == NULL || center == NULL || grid->buckets == NULL || radius <= 0.0f) return 0;
    min_x = (int)floorf((center[0] - radius - grid->origin_x) / grid->cell_size);
    max_x = (int)floorf((center[0] + radius - grid->origin_x) / grid->cell_size);
    min_z = (int)floorf((center[2] - radius - grid->origin_z) / grid->cell_size);
    max_z = (int)floorf((center[2] + radius - grid->origin_z) / grid->cell_size);
    if (max_x < 0 || max_z < 0 || min_x >= grid->columns || min_z >= grid->rows) return 0;
    if (min_x < 0) min_x = 0;
    if (min_z < 0) min_z = 0;
    if (max_x >= grid->columns) max_x = grid->columns - 1;
    if (max_z >= grid->rows) max_z = grid->rows - 1;
    stamp = ++grid->query_stamp;
    if (stamp == 0) {
        memset(grid->triangle_marks, 0,
               (size_t)grid->triangle_count * sizeof(*grid->triangle_marks));
        stamp = grid->query_stamp = 1;
    }
    for (grid_z = min_z; grid_z <= max_z; ++grid_z) {
        for (grid_x = min_x; grid_x <= max_x; ++grid_x) {
            const mw_collision_bucket *bucket =
                &grid->buckets[(uint32_t)grid_z * grid->columns + (uint32_t)grid_x];
            uint32_t offset;
            for (offset = 0; offset < bucket->count; ++offset) {
                uint32_t triangle_index = grid->indices[bucket->first + offset];
                const float *p;
                float closest[3], delta[3], distance_squared, distance, push;
                unsigned int axis;
                if (grid->triangle_marks[triangle_index] == stamp) continue;
                grid->triangle_marks[triangle_index] = stamp;
                if (triangle_is_ignored(grid, triangle_index)) continue;
                p = grid->triangles[triangle_index].position;
                /* An XZ bucket can contain geometry on several floors. Use
                   the current center because earlier triangles can push it. */
                if (triangle_outside_sphere_axis(p, 1, center[1], radius)
                    || triangle_outside_sphere_axis(p, 0, center[0], radius)
                    || triangle_outside_sphere_axis(p, 2, center[2], radius))
                    continue;
                closest_point_on_triangle(center, p, p + 3, p + 6, closest);
                for (axis = 0; axis < 3; ++axis) delta[axis] = center[axis] - closest[axis];
                if (dot(delta, delta) >= radius_squared) continue;
                if (horizontal_only) delta[1] = 0.0f;
                distance_squared = dot(delta, delta);
                if (distance_squared < 1e-6f) continue;
                distance = sqrtf(distance_squared);
                push = (radius - distance) / distance;
                for (axis = 0; axis < 3; ++axis) center[axis] += delta[axis] * push;
                touched = 1;
            }
        }
    }
    return touched;
}
