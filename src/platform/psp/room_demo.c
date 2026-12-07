#include "room_demo.h"
#include "components/physics/collision_grid.h"
#include "components/actors/actor_refs.h"
#include "components/physics/navigation.h"
#include "components/physics/pathgrid.h"
#include "components/physics/ray_pick.h"
#include "components/esm3/reader.h"
#include "components/render/clip.h"
#include "components/render/asset_path.h"
#include "components/render/depth_sort.h"
#include "components/render/land_normals.h"
#include "components/ui/title_layout.h"
#include "components/render/openmw_nif.h"
#include "components/ui/font.h"
#include "components/ui/cell_name.h"
#include "components/ui/hud_boxes.h"

#include <errno.h>
#include <math.h>
#include <float.h>
#include <ctype.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspkernel.h>

#define SCREEN_WIDTH 480
#define SCREEN_HEIGHT 272
#define PSP_GU_RGBA(r, g, b, a) \
    (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) \
     | ((uint32_t)(g) << 8) | (uint32_t)(r))
#define BUFFER_WIDTH 512
#define HUD_GLYPH_SIZE 8
#define HUD_ATLAS_SIZE 128
#define HUD_COLUMNS (SCREEN_WIDTH / HUD_GLYPH_SIZE)
#define HUD_ROWS (SCREEN_HEIGHT / HUD_GLYPH_SIZE)
#define GU_LIST_SIZE (256 * 1024)
#define PMS_MAX_FILE_SIZE (16 * 1024 * 1024)
#define PMS_MAX_VERTICES 300000u
#define PMS_MAX_INDICES 1200000u
#define PTX_MAX_TEXTURES 256u
#define PTX_MAX_SIDE 512u
#define PTX_MAX_BYTES ((PTX_MAX_SIDE * PTX_MAX_SIDE * 2u * 4u) / 3u + 128u)
/* Leave the majority of the PSP 2000/3000's 64 MiB to meshes, scripts,
   collision data, saves, GU buffers, and the system. This is a conservative
   per-cell cache ceiling, not a measured final-game budget. */
#define PTX_CACHE_BUDGET (12u * 1024u * 1024u)
#define PLAYER_EYE_HEIGHT 124.0f
#define PLAYER_FLOOR_SNAP_RANGE 32.0f
#define ACTOR_INSTANCE_LIMIT 256u
#define ACTOR_MESH_LIMIT 8u
#define ACTOR_VERTEX_BUDGET 100000u
#define ACTOR_INDEX_BUDGET 400000u
#define PMS_FLAG_TWO_SIDED 4u
#define PMS_FLAG_FRONT_CLOCKWISE 16u
#define PMS_FLAG_ADDITIVE 512u
#define PMS_FLAG_NO_SORT 1024u
#define PMS_FLAG_LAND 2048u
#define CAMERA_NEAR 1.0f
#define CELL_VIEW_DISTANCE 2000.0f
#define ACTOR_VIEW_DISTANCE 1200.0f
#define ACTOR_MESH_LOAD_DISTANCE 900.0f
#define STATIC_NIF_MODEL_LIMIT 48u
#define STATIC_NIF_INSTANCE_LIMIT 8192u
#define STATIC_NIF_TRANSPARENT_DRAW_LIMIT 32768u
#define STATIC_NIF_VERTEX_BUDGET 120000u
#define STATIC_NIF_INDEX_BUDGET 480000u
#define STATIC_NIF_COLLISION_FLOAT_BUDGET 262144u
#define STATIC_NIF_COLLISION_APPEND_TRIANGLE_LIMIT 50000u
#define STATIC_NIF_OBJECT_CACHE_LIMIT 128u
#define CELL_REFERENCE_LIMIT 4096u
#define STALE_COLLISION_OWNER_LIMIT (STATIC_NIF_INSTANCE_LIMIT + CELL_REFERENCE_LIMIT)
#define NRI_MAX_FILE_SIZE (2u * 1024u * 1024u)
#define PMS_FLAG_CLAMP_S 8u
#define PMS_FLAG_CLAMP_T 256u
#define LAND_TILE_SIDE 4u
#define LAND_TILE_VERTEX_SIDE (LAND_TILE_SIDE + 1u)
#define LAND_TILE_VERTEX_COUNT (LAND_TILE_VERTEX_SIDE * LAND_TILE_VERTEX_SIDE)
#define LAND_TILE_INDEX_COUNT (LAND_TILE_SIDE * LAND_TILE_SIDE * 6u)
#define FRUSTUM_EDGE_GUARD 1.0f
/* Use upward-rounded projection slopes and expand a sphere by sqrt(1 + slope^2)
 * against each plane. A one-unit guard absorbs edge precision loss while moving. */
#define FRUSTUM_HORIZONTAL_SLOPE 1.19031f
#define FRUSTUM_VERTICAL_SLOPE 0.67451f
#define FRUSTUM_HORIZONTAL_RADIUS_SCALE 1.55462f
#define FRUSTUM_VERTICAL_RADIUS_SCALE 1.20622f
#define PSP_TEXTURE_ROOT "ms0:/PSP/GAME/MorrowindPSP/data/"

typedef mw_draw_vertex room_vertex;

typedef struct mesh_batch {
    uint32_t first_vertex;
    uint32_t vertex_count;
    uint32_t first_index;
    uint32_t index_count;
    uint16_t flags;
    uint16_t alpha_reference;
    int16_t texture_index;
    uint8_t alpha_compare;
    uint8_t nif_blend_factors;
    uint8_t nif_depth_flags;
    uint8_t lod_count;
    char *pending_texture_path;
    mw_openmw_nif_lod_range *lod_ranges;
    float center[3];
    float half_extent[3];
    float radius;
} mesh_batch;

typedef struct loaded_texture {
    char path[256];
    void *pixels;
    size_t mip_offsets[8];
    unsigned short width;
    unsigned short height;
    unsigned short format;
    unsigned char max_mip_level;
} loaded_texture;

typedef struct loaded_mesh {
    room_vertex *vertices;
    uint16_t *indices;
    mesh_batch *batches;
    uint32_t vertex_count;
    uint32_t index_count;
    uint16_t batch_count;
    float bounds_min[3];
    float bounds_max[3];
    int has_bounds;
} loaded_mesh;

typedef struct actor_mesh {
    char relative_path[256];
    loaded_mesh mesh;
} actor_mesh;

typedef struct actor_instance {
    uint32_t reference_number;
    uint32_t content_file_index;
    char object_id[256];
    char mesh_path[256];
    float position[3];
    float rotation[3];
    float scale;
    float travel_target[3];
    float navigation_goal[3];
    float navigation_waypoint[3];
    int navigation_valid;
    int traveling;
    int disabled;
    float wander_origin[3];
    float wander_target[3];
    float wander_radius;
    float wander_duration;
    float wander_duration_remaining;
    float wander_wait;
    int wander_time;
    int wandering;
    int wander_command_valid;
    int wander_target_active;
    int wander_indefinite;
    int mesh_index;
} actor_instance;

typedef struct static_nif_model {
    char relative_path[256];
    loaded_mesh mesh;
    char (*texture_paths)[256];
    int has_sorted_transparent_batches;
    float *collision_triangles;
    uint32_t collision_triangle_count;
    int collision_status;
} static_nif_model;

typedef struct static_nif_object_cache_entry {
    char object_id[MW_ESM3_CELL_NAME_CAPACITY];
    char model_path[MW_ESM3_LTEX_STRING_CAPACITY];
    int found;
} static_nif_object_cache_entry;

typedef struct static_nif_instance {
    uint32_t reference_number;
    uint32_t content_file_index;
    uint16_t model_index;
    float position[3];
    float rotation[3];
    float scale;
    float source_position[3];
    float source_rotation[3];
    float source_scale;
    int collision_stale;
    int collision_from_package;
    int visible;
} static_nif_instance;

static unsigned int __attribute__((aligned(16))) display_list[GU_LIST_SIZE / 4];
static int gu_initialized;
static void release_cell_assets(void);
static float player_x;
static float player_y;
static float player_z;
static float player_yaw;
static float player_pitch;
static float player_vertical_velocity;
static int player_grounded;
static float player_fall_top;
static float player_landed_fall;
static int player_swimming;
static int jump_requested;
static float jump_vertical_speed;
static float jump_air_control = 1.0f;
static float player_inertia_x;
static float player_inertia_z;
static int player_jump_flight;
static loaded_mesh cell_mesh;
static loaded_mesh land_mesh;
static uint16_t *cell_render_order;
static uint32_t cell_render_order_capacity;
static actor_mesh actor_meshes[ACTOR_MESH_LIMIT];
static actor_instance actor_instances[ACTOR_INSTANCE_LIMIT];
static uint32_t actor_mesh_count;
static uint32_t actor_instance_count;
static static_nif_model static_nif_models[STATIC_NIF_MODEL_LIMIT];
static static_nif_instance static_nif_instances[STATIC_NIF_INSTANCE_LIMIT];
static uint32_t static_nif_model_count;
static uint32_t static_nif_instance_count;
static uint32_t static_nif_collision_float_count;
static int static_nif_scene_has_reference_package;
static mw_depth_sort_entry static_nif_transparent_order[
    STATIC_NIF_INSTANCE_LIMIT];
static uint32_t static_nif_transparent_order_count;
static mw_depth_sort_entry static_nif_transparent_draw_order[
    STATIC_NIF_TRANSPARENT_DRAW_LIMIT];
static uint32_t static_nif_transparent_draw_order_count;
static int static_nif_transparent_draw_order_valid;
static uint32_t static_nif_vertex_count;
static uint32_t static_nif_index_count;
static int static_nif_scene_loaded;
static static_nif_object_cache_entry static_nif_object_cache[
    STATIC_NIF_OBJECT_CACHE_LIMIT];
static uint32_t static_nif_object_cache_count;
static uint32_t static_nif_object_cache_cursor;
static const mw_esm3_index *static_nif_object_cache_index;
static const mw_esm3_cell_ref *next_cell_references;
static uint32_t next_cell_reference_count;
static int next_cell_reference_merge_valid;
static uint32_t stale_collision_owners[STALE_COLLISION_OWNER_LIMIT];
static const mw_esm3_index *next_cell_content_index;
static void append_native_cell_collision(void);
static char active_cell_mesh_path[256];
static loaded_texture texture_cache[PTX_MAX_TEXTURES];
static unsigned int texture_count;
static size_t texture_cache_bytes;
#define UI_FONT_TABLE "ui/font.uif"
#define UI_FONT_TEXTURE "ui/font.ptx"
#define UI_TEXT_MARGIN 6
#define UI_TEXT_LINE_LIMIT 48
static mw_ui_font ui_font;
static int ui_table_status;
static int ui_texture_index = -1;
static int ui_font_failed;
static mw_collision_grid collision_grid;
static int collision_grid_loaded;
static mw_pathgrid cell_pathgrid;
static int cell_pathgrid_loaded;
static mw_pathgrid next_openmw_pathgrid;
static int next_openmw_pathgrid_valid;
static float cell_land_heights[MW_ESM3_LAND_HEIGHT_COUNT];
static uint16_t cell_land_textures[MW_ESM3_LAND_TEXTURE_COUNT];
static char cell_land_texture_paths[MW_ESM3_LAND_TEXTURE_COUNT]
    [MWPSP_TEXTURE_PATH_CAPACITY];
static uint8_t cell_land_colors[MW_ESM3_LAND_COLOR_COUNT];
static uint32_t cell_land_plugin_index;
static int cell_land_loaded;
static int32_t cell_land_grid_x;
static int32_t cell_land_grid_y;
static float next_land_heights[MW_ESM3_LAND_HEIGHT_COUNT];
static uint16_t next_land_textures[MW_ESM3_LAND_TEXTURE_COUNT];
static char next_land_texture_paths[MW_ESM3_LAND_TEXTURE_COUNT]
    [MWPSP_TEXTURE_PATH_CAPACITY];
static uint8_t next_land_colors[MW_ESM3_LAND_COLOR_COUNT];
static uint32_t next_land_plugin_index;
static int next_land_valid;
static int32_t next_land_grid_x;
static int32_t next_land_grid_y;
static float actor_game_time_scale = 30.0f;
static unsigned int texture_failure_count;
static unsigned int texture_failure_reason;
static unsigned int pms_failure_reason;
static char texture_failure_path[256];
static int exterior_limits_enabled;
static int exterior_grid_x;
static int exterior_grid_y;
static unsigned int exterior_neighbor_mask;
/* PSPSDK libpspdebug exports its 256 monochrome glyphs as eight rows each. */
extern const unsigned char msx[256][HUD_GLYPH_SIZE];
static uint16_t __attribute__((aligned(16)))
    hud_atlas[HUD_ATLAS_SIZE][HUD_ATLAS_SIZE];
static char hud_text[512];
static mw_cell_name cell_name_notice;
static char hud_weapon_name[96];
static char hud_spell_name[96];
static float displayed_fps;
static uint32_t fps_window_start;
static uint32_t fps_window_frames;
static uint32_t debug_buttons;
static int debug_controls_locked;
static int hud_bar_texture_index = -2;
static int hud_crosshair_texture_index = -2;
static int hud_crosshair_visible = 1;
static int hud_hms_visible = 1;
static int hud_frame_texture_indices[8] = {-2, -2, -2, -2, -2, -2, -2, -2};
static int32_t hud_stats[6];
static uint8_t hud_colors[9] = {
    200, 60, 30, 53, 69, 159, 0, 150, 60
};
static mwpsp_render_profile last_render_profile;
static mwpsp_cell_mesh_profile cell_mesh_profile;

static uint16_t read_u16(const unsigned char *data);
static uint32_t read_u32(const unsigned char *data);
static float read_f32(const unsigned char *data);

static int texture_load_failed(const char *path, unsigned int reason)
{
    if (texture_failure_count == 0) {
        snprintf(texture_failure_path, sizeof(texture_failure_path), "%s",
                 path != NULL ? path : "");
        texture_failure_reason = reason;
    }
    texture_failure_count++;
    return -1;
}

static int load_floor_grid(const char *mesh_path)
{
    char path[256];
    FILE *file;
    unsigned char *data;
    long file_size;
    int loaded;

    if (snprintf(path, sizeof(path), "%s", mesh_path) >= (int)sizeof(path)) return 0;
    {
        char *extension = strrchr(path, '.');
        if (extension == NULL) return 0;
        strcpy(extension, ".pfc");
    }
    file = fopen(path, "rb");
    if (file == NULL) return 0;
    if (fseek(file, 0, SEEK_END) != 0 || (file_size = ftell(file)) < 0
        || file_size > 16 * 1024 * 1024 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return 0;
    }
    data = (unsigned char *)malloc((size_t)file_size);
    if (data == NULL || fread(data, 1, (size_t)file_size, file) != (size_t)file_size) {
        free(data);
        fclose(file);
        pms_failure_reason = 203;
        return 0;
    }
    fclose(file);
    loaded = mw_collision_grid_load(&collision_grid, data, (size_t)file_size);
    free(data);
    collision_grid_loaded = loaded;
    return loaded;
}

static void ignore_stale_collision_owners(void)
{
    size_t owner_count = 0;
    if (!collision_grid_loaded || !next_cell_reference_merge_valid
        || !collision_grid.has_owner_identity) return;
    for (uint32_t i = 0; i < static_nif_instance_count; ++i) {
        const static_nif_instance *instance = &static_nif_instances[i];
        int transform_changed = fabsf(instance->scale - instance->source_scale) > 1e-4f;
        for (unsigned int axis = 0; axis < 3; ++axis) {
            if (fabsf(instance->position[axis] - instance->source_position[axis]) > 1e-4f
                || fabsf(instance->rotation[axis] - instance->source_rotation[axis]) > 1e-4f)
                transform_changed = 1;
        }
        if ((!instance->visible || transform_changed || instance->collision_stale)
            && owner_count < STALE_COLLISION_OWNER_LIMIT)
            stale_collision_owners[owner_count++] =
                mw_ray_pick_reference_id(instance->content_file_index,
                                         instance->reference_number);
    }
    for (uint32_t i = 0; i < next_cell_reference_count; ++i) {
        const mw_esm3_cell_ref *reference = &next_cell_references[i];
        if ((reference->deleted || reference->moved)
            && owner_count < STALE_COLLISION_OWNER_LIMIT)
            stale_collision_owners[owner_count++] =
                mw_ray_pick_reference_id(reference->content_file_index,
                                         reference->reference_number);
    }
    mw_collision_grid_ignore_owners(&collision_grid, stale_collision_owners,
                                    owner_count);
}

static int load_cell_pathgrid(const char *mesh_path)
{
    char path[256];
    FILE *file;
    unsigned char *data;
    long file_size;
    int loaded;
    if (!mesh_path || snprintf(path, sizeof(path), "%s", mesh_path)
            >= (int)sizeof(path))
        return 0;
    {
        char *extension = strrchr(path, '.');
        if (!extension) return 0;
        strcpy(extension, ".pgr");
    }
    file = fopen(path, "rb");
    if (!file) return 0;
    if (fseek(file, 0, SEEK_END) != 0 || (file_size = ftell(file)) < 0
        || file_size > 8 * 1024 * 1024 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return 0;
    }
    data = (unsigned char *)malloc((size_t)file_size);
    if (!data || fread(data, 1, (size_t)file_size, file) != (size_t)file_size) {
        free(data);
        fclose(file);
        pms_failure_reason = 203;
        return 0;
    }
    fclose(file);
    loaded = mw_pathgrid_load(&cell_pathgrid, data, (size_t)file_size);
    free(data);
    cell_pathgrid_loaded = loaded;
    return loaded;
}

static int sample_cell_land(float x, float renderer_z, float reference_y,
                            float minimum_delta, float maximum_delta,
                            float *floor_y)
{
    static const float offsets[5][2] = {
        { 0.0f, 0.0f }, { 15.4f, 0.0f }, { -15.4f, 0.0f },
        { 0.0f, 15.4f }, { 0.0f, -15.4f }
    };
    const float origin_x = (float)cell_land_grid_x * 8192.0f;
    const float origin_y = (float)cell_land_grid_y * 8192.0f;
    float best_height = -INFINITY;
    unsigned sample;
    int found = 0;
    if (!cell_land_loaded || floor_y == NULL)
        return 0;
    for (sample = 0; sample < 5; ++sample)
    {
        const float world_x = x + offsets[sample][0];
        const float world_y = -renderer_z + offsets[sample][1];
        float grid_x = (world_x - origin_x) / 128.0f;
        float grid_y = (world_y - origin_y) / 128.0f;
        unsigned x0, y0;
        float fx, fy, h00, h10, h01, h11, height;
        if (grid_x < 0.0f || grid_y < 0.0f
            || grid_x > 64.0f || grid_y > 64.0f)
            continue;
        x0 = (unsigned)floorf(grid_x);
        y0 = (unsigned)floorf(grid_y);
        fx = grid_x - (float)x0;
        fy = grid_y - (float)y0;
        if (x0 >= 64) { x0 = 63; fx = 1.0f; }
        if (y0 >= 64) { y0 = 63; fy = 1.0f; }
        h00 = cell_land_heights[y0 * 65u + x0];
        h10 = cell_land_heights[y0 * 65u + x0 + 1u];
        h01 = cell_land_heights[(y0 + 1u) * 65u + x0];
        h11 = cell_land_heights[(y0 + 1u) * 65u + x0 + 1u];
        if ((1.0f - fy) > fx)
            height = h00 * (1.0f - fx - fy) + h10 * fx + h01 * fy;
        else
            height = h10 * (1.0f - fy) + h11 * (fx + fy - 1.0f)
                + h01 * (1.0f - fx);
        if (height - reference_y < minimum_delta
            || height - reference_y > maximum_delta)
            continue;
        if (!found || height > best_height) {
            best_height = height;
            found = 1;
        }
    }
    if (found) *floor_y = best_height;
    return found;
}

static int sample_cell_floor(float x, float renderer_z, float reference_y,
                             float minimum_delta, float maximum_delta,
                             float *floor_y)
{
    float best_height = 0.0f;
    int found = cell_land_loaded
        ? mw_collision_grid_sample_object_floor(&collision_grid, x,
            renderer_z, reference_y, minimum_delta, maximum_delta, &best_height)
        : mw_collision_grid_sample_floor(&collision_grid, x,
            renderer_z, reference_y, minimum_delta, maximum_delta, &best_height);
    float land_height;
    if (sample_cell_land(x, renderer_z, reference_y, minimum_delta,
                         maximum_delta, &land_height)
        && (!found || land_height > best_height)) {
        best_height = land_height;
        found = 1;
    }
    if (found && floor_y != NULL) *floor_y = best_height;
    return found;
}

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

static FILE *open_texture_file(const char *relative_path, char path[512])
{
    char normalized[256];
    char candidates[6][256];
    size_t length;
    size_t candidate_count = 0;
    const char *directory = "textures/";
    const char *resource;
    const char *textures = NULL;
    const char *bookart = NULL;
    const char *dot;
    const char *slash;
    FILE *file;

    if (!mw_asset_path_normalize(relative_path, normalized, sizeof(normalized)))
        return NULL;
    length = strlen(normalized);

    if (strncmp(normalized, "vfs/", 4) == 0) {
        if (snprintf(path, 512, "%s%s", PSP_TEXTURE_ROOT, normalized) >= 512)
            return NULL;
        return fopen(path, "rb");
    }

    for (size_t i = 0; i + 9 <= length; ++i) {
        if ((i == 0 || normalized[i - 1] == '/')
            && textures == NULL && memcmp(normalized + i, "textures/", 9) == 0)
            textures = normalized + i;
        if ((i == 0 || normalized[i - 1] == '/')
            && bookart == NULL && i + 8 <= length
            && memcmp(normalized + i, "bookart/", 8) == 0)
            bookart = normalized + i;
    }
    if (textures != NULL) {
        resource = textures + 9;
    } else if (bookart != NULL) {
        directory = "bookart/";
        resource = bookart + 8;
    } else {
        resource = normalized;
    }

    /* OpenMW prefers DDS, then the path's original extension. */
    length = strlen(resource);
    if (length >= 4 && strcmp(resource + length - 4, ".ptx") == 0)
        length -= 4;
    slash = NULL;
    dot = NULL;
    for (size_t i = 0; i < length; ++i) {
        if (resource[i] == '/') { slash = resource + i; dot = NULL; }
        else if (resource[i] == '.') dot = resource + i;
    }
    if (dot != NULL && (slash == NULL || dot > slash)) length = (size_t)(dot - resource);
    if (snprintf(candidates[candidate_count], sizeof(candidates[0]),
                 "vfs/%s%.*s.dds.ptx", directory, (int)length, resource)
            < (int)sizeof(candidates[0])) candidate_count++;
    if (snprintf(candidates[candidate_count], sizeof(candidates[0]),
                 "vfs/%s%.*s.ptx", directory, (int)(strlen(resource)
                     - (strlen(resource) >= 4
                         && strcmp(resource + strlen(resource) - 4, ".ptx") == 0
                             ? 4u : 0u)), resource)
            < (int)sizeof(candidates[0])) candidate_count++;

    slash = strrchr(resource, '/');
    slash = slash == NULL ? resource : slash + 1;
    {
        size_t filename_length = strlen(slash);
        if (filename_length >= 4
            && strcmp(slash + filename_length - 4, ".ptx") == 0)
            filename_length -= 4;
        dot = NULL;
        for (size_t i = 0; i < filename_length; ++i)
            if (slash[i] == '.') dot = slash + i;
        size_t filename_stem_length = dot == NULL
            ? filename_length : (size_t)(dot - slash);
        if (dot != NULL) {
            if (snprintf(candidates[candidate_count], sizeof(candidates[0]),
                         "vfs/textures/%.*s.dds.ptx",
                         (int)filename_stem_length, slash)
                    < (int)sizeof(candidates[0])) candidate_count++;
        } else if (snprintf(candidates[candidate_count], sizeof(candidates[0]),
                            "vfs/textures/%.*s.dds.ptx",
                            (int)filename_length, slash)
                    < (int)sizeof(candidates[0])) candidate_count++;
        if (snprintf(candidates[candidate_count], sizeof(candidates[0]),
                     "vfs/textures/%.*s.ptx", (int)filename_length, slash)
                < (int)sizeof(candidates[0])) candidate_count++;
    }
    if (snprintf(candidates[candidate_count], sizeof(candidates[0]), "vfs/%s",
                 normalized) < (int)sizeof(candidates[0])) candidate_count++;

    for (size_t i = 0; i < candidate_count; ++i) {
        if (snprintf(path, 512, "%s%s", PSP_TEXTURE_ROOT, candidates[i]) >= 512)
            continue;
        file = fopen(path, "rb");
        if (file != NULL) return file;
    }
    if (snprintf(path, 512, "%s%s", PSP_TEXTURE_ROOT, relative_path) >= 512)
        return NULL;
    for (size_t i = (unsigned int)strlen(PSP_TEXTURE_ROOT); path[i] != '\0'; ++i)
        if (path[i] == '\\') path[i] = '/';
    return fopen(path, "rb");
}

static int load_texture(const char *relative_path)
{
    unsigned int i;
    char path[512];
    FILE *file;
    unsigned char header[12];
    unsigned short width, height;
    unsigned short version, format;
    size_t pixel_bytes = 0;
    unsigned int max_mips = 0, mip;
    size_t mip_offsets[8] = {0};
    void *pixels;
    loaded_texture *texture;

    if (relative_path == NULL || relative_path[0] == '\0') return -1;
    for (i = 0; i < texture_count; ++i)
        if (strcmp(texture_cache[i].path, relative_path) == 0) return (int)i;
    if (texture_count >= PTX_MAX_TEXTURES) return texture_load_failed(relative_path, 1);
    file = open_texture_file(relative_path, path);
    if (file == NULL) return texture_load_failed(relative_path, 3);
    if (fread(header, 1, sizeof(header), file) != sizeof(header)
        || memcmp(header, "PTX1", 4) != 0) {
        fclose(file);
        return texture_load_failed(relative_path, 4);
    }
    version = read_u16(header + 4);
    format = read_u16(header + 10);
    if (!((version == 1 && format == 1)
        || (version == 2 && (format == 2 || format == 3)))) {
        fclose(file);
        return texture_load_failed(relative_path, 4);
    }
    width = read_u16(header + 6);
    height = read_u16(header + 8);
    if (width == 0 || height == 0 || width > PTX_MAX_SIDE || height > PTX_MAX_SIDE
        || (width & (width - 1)) || (height & (height - 1))) {
        fclose(file);
        return texture_load_failed(relative_path, 5);
    }
    if (version == 2) {
        unsigned int largest = width > height ? width : height;
        while (largest > 2u && max_mips < 7u) {
            largest >>= 1;
            max_mips++;
        }
    }
    for (mip = 0; mip <= max_mips; ++mip) {
        unsigned int mip_width = width >> mip;
        unsigned int mip_height = height >> mip;
        size_t mip_bytes;
        if (mip_width == 0) mip_width = 1;
        if (mip_height == 0) mip_height = 1;
        mip_bytes = (size_t)mip_width * mip_height * 2u;
        if (mip > 0) pixel_bytes = (pixel_bytes + 15u) & ~(size_t)15u;
        mip_offsets[mip] = pixel_bytes;
        pixel_bytes += mip_bytes;
    }
    if (pixel_bytes > PTX_MAX_BYTES) {
        fclose(file);
        return texture_load_failed(relative_path, 6);
    }
    if (texture_cache_bytes > PTX_CACHE_BUDGET
        || pixel_bytes > PTX_CACHE_BUDGET - texture_cache_bytes) {
        fclose(file);
        return texture_load_failed(relative_path, 8);
    }
    pixels = memalign(16, pixel_bytes);
    if (pixels == NULL) {
        free(pixels);
        fclose(file);
        return texture_load_failed(relative_path, 7);
    }
    for (mip = 0; mip <= max_mips; ++mip) {
        unsigned int mip_width = width >> mip;
        unsigned int mip_height = height >> mip;
        size_t mip_bytes;
        if (mip_width == 0) mip_width = 1;
        if (mip_height == 0) mip_height = 1;
        mip_bytes = (size_t)mip_width * mip_height * 2u;
        if (fread((unsigned char *)pixels + mip_offsets[mip], 1,
                  mip_bytes, file) != mip_bytes) {
            free(pixels);
            fclose(file);
            return texture_load_failed(relative_path, 7);
        }
        if (mip < max_mips) {
            size_t next_offset = (mip_offsets[mip] + mip_bytes + 15u)
                               & ~(size_t)15u;
            size_t padding = next_offset - (mip_offsets[mip] + mip_bytes);
            if (fseek(file, (long)padding, SEEK_CUR) != 0) {
                free(pixels);
                fclose(file);
                return texture_load_failed(relative_path, 7);
            }
        }
    }
    if (fgetc(file) != EOF) {
        free(pixels);
        fclose(file);
        return texture_load_failed(relative_path, 7);
    }
    fclose(file);
    sceKernelDcacheWritebackRange(pixels, pixel_bytes);
    texture = &texture_cache[texture_count];
    memcpy(texture->path, relative_path, strlen(relative_path) + 1);
    texture->pixels = pixels;
    texture->width = width;
    texture->height = height;
    texture->format = format == 3 ? GU_PSM_5650 : GU_PSM_4444;
    texture->max_mip_level = (unsigned char)max_mips;
    memcpy(texture->mip_offsets, mip_offsets, sizeof(mip_offsets));
    texture_cache_bytes += pixel_bytes;
    return (int)texture_count++;
}

static void bind_texture(const loaded_texture *texture)
{
    unsigned int mip;
    sceGuTexMode(texture->format, texture->max_mip_level, 0, GU_FALSE);
    for (mip = 0; mip <= texture->max_mip_level; ++mip) {
        unsigned int width = texture->width >> mip;
        unsigned int height = texture->height >> mip;
        if (width == 0) width = 1;
        if (height == 0) height = 1;
        sceGuTexImage((int)mip, (int)width, (int)height, (int)width,
                      (const unsigned char *)texture->pixels
                          + texture->mip_offsets[mip]);
    }
    sceGuTexFilter(texture->max_mip_level > 0 ? GU_LINEAR_MIPMAP_LINEAR : GU_LINEAR,
                   GU_LINEAR);
}

static void set_batch_blend(uint16_t flags, int *current_mode)
{
    int mode = (flags & 1u) == 0 ? 0
        : ((flags & PMS_FLAG_ADDITIVE) != 0 ? 2 : 1);
    if (*current_mode == mode) return;
    *current_mode = mode;
    if (mode == 0) {
        sceGuDisable(GU_BLEND);
    } else {
        sceGuEnable(GU_BLEND);
        if (mode == 2)
            sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0xffffffffu);
        else
            sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    }
}

/* GU color factors refer to the other input of the blend operation. */
static int nif_gu_blend_factor(unsigned int mode, int source, unsigned int *fixed)
{
    *fixed = 0;
    switch (mode) {
    case 0:
        *fixed = 0x00ffffffu;
        return GU_FIX;
    case 1: return GU_FIX;
    case 2: return source ? GU_SRC_ALPHA : GU_OTHER_COLOR;
    case 3: return source ? GU_SRC_ALPHA : GU_ONE_MINUS_OTHER_COLOR;
    case 4: return source ? GU_OTHER_COLOR : GU_SRC_ALPHA;
    case 5: return source ? GU_ONE_MINUS_OTHER_COLOR : GU_SRC_ALPHA;
    case 6: return GU_SRC_ALPHA;
    case 7: return GU_ONE_MINUS_SRC_ALPHA;
    case 8:
        if (source) return GU_DST_ALPHA;
        /* OpenMW maps the destination DST_ALPHA factor to ONE. */
        *fixed = 0x00ffffffu;
        return GU_FIX;
    case 9: return GU_ONE_MINUS_DST_ALPHA;
    default: return GU_SRC_ALPHA;
    }
}

static void set_native_batch_blend(const mesh_batch *batch, int *current_mode)
{
    const int mode = (batch->flags & 1u) != 0 ? batch->nif_blend_factors : -2;
    if (*current_mode == mode) return;
    *current_mode = mode;
    if (mode == -2) {
        sceGuDisable(GU_BLEND);
        return;
    }

    unsigned int source_fixed, destination_fixed;
    int source = nif_gu_blend_factor(mode & 15, 1, &source_fixed);
    int destination = nif_gu_blend_factor(mode >> 4, 0, &destination_fixed);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, source, destination, source_fixed, destination_fixed);
}

#define PMS_FAIL(code) do { pms_failure_reason = (code); goto done; } while (0)
static int parse_pms(const char *path, loaded_mesh *mesh, int reset_textures)
{
    FILE *file;
    unsigned char *data = NULL;
    long file_size;
    uint32_t total_vertices;
    uint32_t total_indices;
    uint32_t vertex_cursor = 0;
    uint32_t index_cursor = 0;
    size_t cursor = 16;
    uint16_t batch_index;
    uint16_t mesh_version;
    int success = 0;
    pms_failure_reason = 0;

    memset(mesh, 0, sizeof(*mesh));
    if (reset_textures) {
        free(cell_render_order);
        cell_render_order = NULL;
        cell_render_order_capacity = 0;
        /* Free the previous cell's pixels; the cache slots are reused below. */
        while (texture_count > 0) free(texture_cache[--texture_count].pixels);
        texture_cache_bytes = 0;
        ui_texture_index = -1;
        hud_bar_texture_index = -2;
        hud_crosshair_texture_index = -2;
        for (unsigned int i = 0; i < 8; ++i)
            hud_frame_texture_indices[i] = -2;
        ui_font_failed = 0;
        texture_failure_count = 0;
        texture_failure_reason = 0;
        texture_failure_path[0] = '\0';
    }
    file = fopen(path, "rb");
    if (file == NULL) { pms_failure_reason = 201; return 0; }
    if (fseek(file, 0, SEEK_END) != 0 || (file_size = ftell(file)) < 16
        || file_size > PMS_MAX_FILE_SIZE || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        pms_failure_reason = 202;
        return 0;
    }
    {
        unsigned char header[16];
        if (fread(header, 1, sizeof(header), file) != sizeof(header)) {
            fclose(file);
            pms_failure_reason = 203;
            return 0;
        }
        mesh_version = read_u16(header + 4);
        mesh->batch_count = read_u16(header + 6);
        total_vertices = read_u32(header + 8);
        total_indices = read_u32(header + 12);
        if (memcmp(header, "PMS1", 4) != 0
            || (mesh_version != 1 && mesh_version != 2)) {
            fclose(file);
            pms_failure_reason = 1;
            return 0;
        }
        if (mesh->batch_count == 0 || total_vertices == 0
            || total_vertices > PMS_MAX_VERTICES
            || total_indices > PMS_MAX_INDICES) {
            fclose(file);
            pms_failure_reason = 2;
            return 0;
        }
    }

    /* Allocate the large mesh arrays before the full PMS input buffer. Reloading
       a cell can otherwise fail in a fragmented heap even though enough total
       memory is free. */
    if (reset_textures) {
        cell_render_order = (uint16_t *)malloc(
            (size_t)mesh->batch_count * sizeof(*cell_render_order));
        if (cell_render_order == NULL) {
            fclose(file);
            pms_failure_reason = 3;
            return 0;
        }
        cell_render_order_capacity = mesh->batch_count;
    }
    mesh->vertices = (room_vertex *)malloc((size_t)total_vertices * sizeof(room_vertex));
    mesh->indices = (uint16_t *)malloc((size_t)total_indices * sizeof(uint16_t));
    mesh->batches = (mesh_batch *)calloc(mesh->batch_count, sizeof(mesh_batch));
    if (mesh->vertices == NULL || mesh->indices == NULL || mesh->batches == NULL) {
        fclose(file);
        pms_failure_reason = 4;
        goto done;
    }

    data = (unsigned char *)malloc((size_t)file_size);
    if (data == NULL || fseek(file, 0, SEEK_SET) != 0
        || fread(data, 1, (size_t)file_size, file) != (size_t)file_size) {
        free(data);
        fclose(file);
        pms_failure_reason = 203;
        goto done;
    }
    fclose(file);

    for (batch_index = 0; batch_index < mesh->batch_count; ++batch_index) {
        const unsigned char *batch_header;
        uint16_t texture_length;
        uint32_t batch_vertices;
        uint32_t batch_indices;
        float pos_offset[3], pos_scale[3];
        float uv_offset[2], uv_scale[2];
        uint32_t vertex_index;
        uint32_t index_index;
        char texture_path[256];
        float batch_min[3], batch_max[3];
        mesh_batch *batch = &mesh->batches[batch_index];

        if (cursor + 56 > (size_t)file_size) PMS_FAIL(5);
        batch_header = data + cursor;
        texture_length = read_u16(batch_header);
        batch->flags = read_u16(batch_header + 2);
        if (mesh_version == 1 && (batch->flags & PMS_FLAG_CLAMP_S) != 0)
            batch->flags |= PMS_FLAG_CLAMP_T;
        batch_vertices = read_u32(batch_header + 4);
        batch_indices = read_u32(batch_header + 8);
        batch->alpha_reference = read_u16(batch_header + 12);
        if (read_u16(batch_header + 14) != 0 || batch_vertices > 0xFFFFu
            || batch_indices % 3 != 0 || vertex_cursor + batch_vertices > total_vertices
            || index_cursor + batch_indices > total_indices) PMS_FAIL(6);
        for (vertex_index = 0; vertex_index < 3; ++vertex_index) {
            pos_offset[vertex_index] = read_f32(batch_header + 16 + vertex_index * 4);
            pos_scale[vertex_index] = read_f32(batch_header + 28 + vertex_index * 4);
        }
        for (vertex_index = 0; vertex_index < 2; ++vertex_index) {
            uv_offset[vertex_index] = read_f32(batch_header + 40 + vertex_index * 4);
            uv_scale[vertex_index] = read_f32(batch_header + 48 + vertex_index * 4);
        }
        cursor += 56;
        if (cursor + texture_length > (size_t)file_size) PMS_FAIL(7);
        if (texture_length >= sizeof(texture_path)) PMS_FAIL(8);
        memcpy(texture_path, data + cursor, texture_length);
        texture_path[texture_length] = '\0';
        if (next_land_valid && (batch->flags & PMS_FLAG_LAND) != 0) {
            batch->texture_index = -1;
        } else if (texture_length != 0) {
            batch->pending_texture_path = (char *)malloc(texture_length + 1u);
            if (batch->pending_texture_path == NULL) PMS_FAIL(9);
            memcpy(batch->pending_texture_path, texture_path, texture_length + 1u);
            batch->texture_index = -2;
        } else {
            batch->texture_index = -1;
        }
        cursor += texture_length;
        cursor = (cursor + 3u) & ~(size_t)3u;
        if (cursor + (size_t)batch_vertices * 16u + (size_t)batch_indices * 2u > (size_t)file_size) PMS_FAIL(10);

        batch->first_vertex = vertex_cursor;
        batch->vertex_count = batch_vertices;
        batch->first_index = index_cursor;
        batch->index_count = batch_indices;
        for (vertex_index = 0; vertex_index < batch_vertices; ++vertex_index) {
            const unsigned char *source = data + cursor + (size_t)vertex_index * 16u;
            int16_t qx = (int16_t)read_u16(source);
            int16_t qy = (int16_t)read_u16(source + 2);
            int16_t qz = (int16_t)read_u16(source + 4);
            room_vertex *target = &mesh->vertices[vertex_cursor + vertex_index];
            target->u = uv_offset[0] + (float)(int16_t)read_u16(source + 6) * uv_scale[0];
            target->v = uv_offset[1] + (float)(int16_t)read_u16(source + 8) * uv_scale[1];
            float source_x = pos_offset[0] + (float)qx * pos_scale[0];
            float source_y = pos_offset[1] + (float)qy * pos_scale[1];
            float source_z = pos_offset[2] + (float)qz * pos_scale[2];
            /* Morrowind uses Z-up; rotate once into the PSP renderer's Y-up coordinates. */
            target->x = source_x;
            target->y = source_z;
            target->z = -source_y;
            target->nx = target->ny = target->nz = 0.0f;
            memcpy(&target->color, source + 10, sizeof(target->color));
            if (vertex_index == 0) {
                batch_min[0] = batch_max[0] = target->x;
                batch_min[1] = batch_max[1] = target->y;
                batch_min[2] = batch_max[2] = target->z;
            } else {
                if (target->x < batch_min[0]) batch_min[0] = target->x;
                if (target->y < batch_min[1]) batch_min[1] = target->y;
                if (target->z < batch_min[2]) batch_min[2] = target->z;
                if (target->x > batch_max[0]) batch_max[0] = target->x;
                if (target->y > batch_max[1]) batch_max[1] = target->y;
                if (target->z > batch_max[2]) batch_max[2] = target->z;
            }
            if (!mesh->has_bounds) {
                mesh->bounds_min[0] = mesh->bounds_max[0] = target->x;
                mesh->bounds_min[1] = mesh->bounds_max[1] = target->y;
                mesh->bounds_min[2] = mesh->bounds_max[2] = target->z;
                mesh->has_bounds = 1;
            } else {
                if (target->x < mesh->bounds_min[0]) mesh->bounds_min[0] = target->x;
                if (target->y < mesh->bounds_min[1]) mesh->bounds_min[1] = target->y;
                if (target->z < mesh->bounds_min[2]) mesh->bounds_min[2] = target->z;
                if (target->x > mesh->bounds_max[0]) mesh->bounds_max[0] = target->x;
                if (target->y > mesh->bounds_max[1]) mesh->bounds_max[1] = target->y;
                if (target->z > mesh->bounds_max[2]) mesh->bounds_max[2] = target->z;
            }
        }
        if (batch_vertices > 0) {
            float radius_x, radius_y, radius_z;
            batch->center[0] = (batch_min[0] + batch_max[0]) * 0.5f;
            batch->center[1] = (batch_min[1] + batch_max[1]) * 0.5f;
            batch->center[2] = (batch_min[2] + batch_max[2]) * 0.5f;
            radius_x = (batch_max[0] - batch_min[0]) * 0.5f;
            radius_y = (batch_max[1] - batch_min[1]) * 0.5f;
            radius_z = (batch_max[2] - batch_min[2]) * 0.5f;
            batch->half_extent[0] = radius_x;
            batch->half_extent[1] = radius_y;
            batch->half_extent[2] = radius_z;
            batch->radius = sqrtf(radius_x * radius_x + radius_y * radius_y + radius_z * radius_z);
        } else {
            batch->center[0] = batch->center[1] = batch->center[2] = 0.0f;
            batch->radius = 0.0f;
        }
        cursor += (size_t)batch_vertices * 16u;
        for (index_index = 0; index_index < batch_indices; ++index_index) {
            uint16_t value = read_u16(data + cursor + (size_t)index_index * 2u);
            if (value >= batch_vertices) PMS_FAIL(11);
            mesh->indices[index_cursor + index_index] = value;
        }
        cursor += (size_t)batch_indices * 2u;
        cursor = (cursor + 3u) & ~(size_t)3u;
        vertex_cursor += batch_vertices;
        index_cursor += batch_indices;
    }
    if (cursor != (size_t)file_size || vertex_cursor != total_vertices
        || index_cursor != total_indices || !mesh->has_bounds) PMS_FAIL(12);

    sceKernelDcacheWritebackRange(mesh->vertices, total_vertices * sizeof(room_vertex));
    sceKernelDcacheWritebackRange(mesh->indices, total_indices * sizeof(uint16_t));
    mesh->vertex_count = total_vertices;
    mesh->index_count = total_indices;
    success = 1;
    pms_failure_reason = 100;

done:
    /* Drop the complete PMS input buffer before allocating cached PTX images. */
    free(data);
    if (success) {
        for (batch_index = 0; batch_index < mesh->batch_count; ++batch_index) {
            mesh_batch *batch = &mesh->batches[batch_index];
            if (batch->pending_texture_path != NULL) {
                batch->texture_index = (int16_t)load_texture(
                    batch->pending_texture_path);
                free(batch->pending_texture_path);
                batch->pending_texture_path = NULL;
            }
        }
    }
    if (!success) {
        if (mesh->batches != NULL) {
            for (batch_index = 0; batch_index < mesh->batch_count; ++batch_index)
                free(mesh->batches[batch_index].pending_texture_path);
        }
        free(mesh->vertices);
        free(mesh->indices);
        free(mesh->batches);
        memset(mesh, 0, sizeof(*mesh));
        if (reset_textures) {
            while (texture_count > 0) free(texture_cache[--texture_count].pixels);
            texture_cache_bytes = 0;
            hud_bar_texture_index = -2;
            hud_crosshair_texture_index = -2;
            for (unsigned int i = 0; i < 8; ++i)
                hud_frame_texture_indices[i] = -2;
        }
        if (reset_textures) {
            free(cell_render_order);
            cell_render_order = NULL;
            cell_render_order_capacity = 0;
        }
    }
    return success;
}

static void static_nif_scene_clear(void)
{
    uint32_t i;
    for (i = 0; i < static_nif_model_count; ++i) {
        for (uint16_t batch = 0; batch < static_nif_models[i].mesh.batch_count;
             ++batch)
            free(static_nif_models[i].mesh.batches[batch].lod_ranges);
        free(static_nif_models[i].mesh.vertices);
        free(static_nif_models[i].mesh.indices);
        free(static_nif_models[i].mesh.batches);
        free(static_nif_models[i].texture_paths);
        free(static_nif_models[i].collision_triangles);
    }
    memset(static_nif_models, 0, sizeof(static_nif_models));
    memset(static_nif_instances, 0, sizeof(static_nif_instances));
    static_nif_model_count = 0;
    static_nif_instance_count = 0;
    static_nif_collision_float_count = 0;
    static_nif_scene_has_reference_package = 0;
    static_nif_vertex_count = 0;
    static_nif_index_count = 0;
    static_nif_scene_loaded = 0;
}

static uint32_t nif_color_component(float value)
{
    if (!isfinite(value) || value <= 0.0f) return 0;
    if (value >= 1.0f) return 255;
    return (uint32_t)(value * 255.0f + 0.5f);
}

static int nif_texture_asset_path(const char *source, char destination[256])
{
    size_t length;
    if (source == NULL || source[0] == '\0') {
        destination[0] = '\0';
        return 1;
    }
    if (!mw_asset_path_normalize(source, destination, 256)) return 0;
    length = strlen(destination);
    if (length >= 4 && strcmp(destination + length - 4, ".ptx") == 0)
        return 1;
    if (length + sizeof(".ptx") > 256) return 0;
    memcpy(destination + length, ".ptx", sizeof(".ptx"));
    return 1;
}

/* NiAlphaProperty comparison order, as used by OpenMW's NIF loader. */
static const uint8_t nif_alpha_comparison[8] = {
    GU_ALWAYS, GU_LESS, GU_EQUAL, GU_LEQUAL,
    GU_GREATER, GU_NOTEQUAL, GU_GEQUAL, GU_NEVER
};

static int load_static_nif_model(const char *relative_path, uint16_t *model_index)
{
    mw_openmw_nif_file nif = {0};
    mw_openmw_nif_mesh_info *infos = NULL;
    loaded_mesh mesh = {0};
    char source_path[512];
    uint32_t shape_count;
    uint32_t valid_shapes = 0;
    uint32_t total_vertices = 0;
    uint32_t total_indices = 0;
    uint32_t vertex_cursor = 0;
    uint32_t index_cursor = 0;
    uint32_t i;
    int success = 0;

    const size_t path_length = strlen(relative_path);
    if (path_length < sizeof("meshes/a.nif") - 1
        || path_length >= sizeof(static_nif_models[0].relative_path)
        || strncmp(relative_path, "meshes/", 7) != 0
        || strstr(relative_path, "..") != NULL
        || strchr(relative_path, '\\') != NULL
        || strchr(relative_path, ':') != NULL
        || strcmp(relative_path + path_length - 4, ".nif") != 0)
        return 0;

    for (i = 0; i < static_nif_model_count; ++i) {
        if (strcmp(static_nif_models[i].relative_path, relative_path) == 0) {
            *model_index = (uint16_t)i;
            return 1;
        }
    }
    if (static_nif_model_count >= STATIC_NIF_MODEL_LIMIT
        || snprintf(source_path, sizeof(source_path), "%svfs/%s",
                    PSP_TEXTURE_ROOT, relative_path) >= (int)sizeof(source_path))
        return 0;
    if (mw_openmw_nif_open_file(source_path, MW_OPENMW_NIF_ENCODING_1252,
                                 &nif) != MW_OPENMW_NIF_OK)
        return 0;
    shape_count = mw_openmw_nif_mesh_count(&nif);
    if (shape_count == 0 || shape_count > 2048u) goto done;
    infos = (mw_openmw_nif_mesh_info *)calloc(shape_count, sizeof(*infos));
    if (infos == NULL) goto done;
    for (i = 0; i < shape_count; ++i) {
        if (mw_openmw_nif_get_mesh_info(&nif, i, &infos[i]) != MW_OPENMW_NIF_OK)
            goto done;
        if (infos[i].vertex_count == 0 || infos[i].triangle_count == 0) continue;
        if (infos[i].vertex_count > 0xFFFFu
            || infos[i].triangle_count > UINT32_MAX / 3u
            || total_vertices > UINT32_MAX - infos[i].vertex_count
            || total_indices > UINT32_MAX - infos[i].triangle_count * 3u)
            goto done;
        total_vertices += infos[i].vertex_count;
        total_indices += infos[i].triangle_count * 3u;
        ++valid_shapes;
    }
    if (valid_shapes == 0 || valid_shapes > 0xFFFFu
        || static_nif_vertex_count > STATIC_NIF_VERTEX_BUDGET
        || total_vertices > STATIC_NIF_VERTEX_BUDGET - static_nif_vertex_count
        || static_nif_index_count > STATIC_NIF_INDEX_BUDGET
        || total_indices > STATIC_NIF_INDEX_BUDGET - static_nif_index_count)
        goto done;
    mesh.vertices = (room_vertex *)calloc(total_vertices, sizeof(*mesh.vertices));
    mesh.indices = (uint16_t *)malloc((size_t)total_indices * sizeof(*mesh.indices));
    mesh.batches = (mesh_batch *)calloc(valid_shapes, sizeof(*mesh.batches));
    static_nif_models[static_nif_model_count].texture_paths =
        (char (*)[256])calloc(valid_shapes, sizeof(*static_nif_models[0].texture_paths));
    if (mesh.vertices == NULL || mesh.indices == NULL || mesh.batches == NULL
        || static_nif_models[static_nif_model_count].texture_paths == NULL)
        goto done;

    for (i = 0; i < shape_count; ++i) {
        mw_openmw_nif_mesh_info *info = &infos[i];
        mesh_batch *batch;
        float *positions = NULL;
        float *normals = NULL;
        float *uvs = NULL;
        float *colors = NULL;
        uint16_t *indices = NULL;
        uint32_t vertex;
        uint32_t index_count;
        char texture_path[256];
        if (info->vertex_count == 0 || info->triangle_count == 0) continue;
        index_count = info->triangle_count * 3u;
        positions = (float *)malloc((size_t)info->vertex_count * 3u * sizeof(float));
        if (info->normal_count != 0)
            normals = (float *)malloc((size_t)info->normal_count * 3u * sizeof(float));
        if (info->uv_count != 0)
            uvs = (float *)malloc((size_t)info->uv_count * 2u * sizeof(float));
        if (info->color_count != 0)
            colors = (float *)malloc((size_t)info->color_count * 4u * sizeof(float));
        indices = (uint16_t *)malloc((size_t)index_count * sizeof(uint16_t));
        if (positions == NULL || indices == NULL
            || (info->normal_count != 0 && normals == NULL)
            || (info->uv_count != 0 && uvs == NULL)
            || (info->color_count != 0 && colors == NULL)) {
            free(positions); free(normals); free(uvs); free(colors); free(indices);
            goto done;
        }
        if (mw_openmw_nif_copy_mesh(&nif, i,
                positions, (size_t)info->vertex_count * 3u,
                normals, (size_t)info->normal_count * 3u,
                uvs, (size_t)info->uv_count * 2u,
                colors, (size_t)info->color_count * 4u,
                indices, index_count) != MW_OPENMW_NIF_OK) {
            free(positions); free(normals); free(uvs); free(colors); free(indices);
            goto done;
        }
        batch = &mesh.batches[mesh.batch_count];
        batch->first_vertex = vertex_cursor;
        batch->vertex_count = info->vertex_count;
        batch->first_index = index_cursor;
        batch->index_count = index_count;
        if (info->face_mode == MW_OPENMW_NIF_FACE_CW)
            batch->flags |= PMS_FLAG_FRONT_CLOCKWISE;
        else if (info->face_mode != MW_OPENMW_NIF_FACE_CCW)
            batch->flags |= PMS_FLAG_TWO_SIDED;
        batch->nif_depth_flags = info->depth_flags;
        batch->lod_count = info->lod_count;
        if (info->lod_count != 0) {
            batch->lod_ranges = (mw_openmw_nif_lod_range *)malloc(
                (size_t)info->lod_count * sizeof(*batch->lod_ranges));
            if (batch->lod_ranges == NULL) {
                free(positions); free(normals); free(uvs); free(colors); free(indices);
                goto done;
            }
            memcpy(batch->lod_ranges, info->lod_ranges,
                   (size_t)info->lod_count * sizeof(*batch->lod_ranges));
            for (uint8_t range = 0; range < batch->lod_count; ++range) {
                const float source_y = batch->lod_ranges[range].center[1];
                batch->lod_ranges[range].center[1]
                    = batch->lod_ranges[range].center[2];
                batch->lod_ranges[range].center[2] = -source_y;
            }
        }
        if ((info->alpha_flags & 1u) != 0) {
            batch->flags |= 1u;
            batch->nif_blend_factors = (uint8_t)(info->alpha_flags >> 1);
            if (!mw_openmw_nif_alpha_uses_sorted_bin(info->alpha_flags))
                batch->flags |= PMS_FLAG_NO_SORT;
        }
        if ((info->alpha_flags & 0x200u) != 0) {
            batch->flags |= 2u;
            batch->alpha_reference = info->alpha_threshold;
            batch->alpha_compare = nif_alpha_comparison[(info->alpha_flags >> 10) & 7u];
        }
        /* OpenMW's NIF accessors return the clamp state for each axis. */
        const uint8_t clamp_axes = mw_openmw_nif_clamp_axes(
            info->texture_wrap_s, info->texture_wrap_t);
        if ((clamp_axes & MW_OPENMW_NIF_CLAMP_S) != 0)
            batch->flags |= PMS_FLAG_CLAMP_S;
        if ((clamp_axes & MW_OPENMW_NIF_CLAMP_T) != 0)
            batch->flags |= PMS_FLAG_CLAMP_T;
        if (!nif_texture_asset_path(info->texture_path, texture_path)) {
            free(positions); free(normals); free(uvs); free(colors); free(indices);
            goto done;
        }
        batch->texture_index = texture_path[0] == '\0' ? -1 : -2;
        snprintf(static_nif_models[static_nif_model_count]
                     .texture_paths[mesh.batch_count], 256, "%s", texture_path);

        for (vertex = 0; vertex < info->vertex_count; ++vertex) {
            const float *source = positions + vertex * 3u;
            const float *matrix = info->node_transform;
            /* OpenMW's wrapper exposes the OSG row-vector matrix: apply the
               node transform before converting Morrowind Z-up to PSP Y-up. */
            float x = source[0] * matrix[0] + source[1] * matrix[4]
                + source[2] * matrix[8] + matrix[12];
            float y = source[0] * matrix[1] + source[1] * matrix[5]
                + source[2] * matrix[9] + matrix[13];
            float z = source[0] * matrix[2] + source[1] * matrix[6]
                + source[2] * matrix[10] + matrix[14];
            room_vertex *target = &mesh.vertices[vertex_cursor + vertex];
            target->x = x;
            target->y = z;
            target->z = -y;
            target->nx = target->ny = target->nz = 0.0f;
            if (vertex < info->normal_count) {
                const float *source_normal = normals + vertex * 3u;
                const float *matrix = info->node_transform;
                float nx = source_normal[0] * matrix[0]
                    + source_normal[1] * matrix[4] + source_normal[2] * matrix[8];
                float ny = source_normal[0] * matrix[1]
                    + source_normal[1] * matrix[5] + source_normal[2] * matrix[9];
                float nz = source_normal[0] * matrix[2]
                    + source_normal[1] * matrix[6] + source_normal[2] * matrix[10];
                float length = sqrtf(nx * nx + ny * ny + nz * nz);
                if (length > 1.0e-12f) {
                    target->nx = nx / length;
                    target->ny = nz / length;
                    target->nz = -ny / length;
                }
            }
            target->u = vertex < info->uv_count ? uvs[vertex * 2u] : 0.0f;
            target->v = vertex < info->uv_count ? uvs[vertex * 2u + 1u] : 0.0f;
            const int has_vertex_color = vertex < info->color_count
                && info->vertex_color_mode != MW_OPENMW_NIF_VERTEX_COLOR_NONE;
            const float *vertex_color = has_vertex_color
                ? colors + vertex * 4u : NULL;
            const float red = info->material_diffuse[0]
                * (vertex_color != NULL ? vertex_color[0] : 1.0f);
            const float green = info->material_diffuse[1]
                * (vertex_color != NULL ? vertex_color[1] : 1.0f);
            const float blue = info->material_diffuse[2]
                * (vertex_color != NULL ? vertex_color[2] : 1.0f);
            const float alpha = info->material_alpha
                * (vertex_color != NULL ? vertex_color[3] : 1.0f);
            target->color = (nif_color_component(alpha) << 24)
                | (nif_color_component(blue) << 16)
                | (nif_color_component(green) << 8)
                | nif_color_component(red);
            if (!mesh.has_bounds) {
                mesh.bounds_min[0] = mesh.bounds_max[0] = target->x;
                mesh.bounds_min[1] = mesh.bounds_max[1] = target->y;
                mesh.bounds_min[2] = mesh.bounds_max[2] = target->z;
                mesh.has_bounds = 1;
            } else {
                if (target->x < mesh.bounds_min[0]) mesh.bounds_min[0] = target->x;
                if (target->y < mesh.bounds_min[1]) mesh.bounds_min[1] = target->y;
                if (target->z < mesh.bounds_min[2]) mesh.bounds_min[2] = target->z;
                if (target->x > mesh.bounds_max[0]) mesh.bounds_max[0] = target->x;
                if (target->y > mesh.bounds_max[1]) mesh.bounds_max[1] = target->y;
                if (target->z > mesh.bounds_max[2]) mesh.bounds_max[2] = target->z;
            }
        }
        for (vertex = 0; vertex < index_count; ++vertex) {
            if (indices[vertex] >= info->vertex_count) {
                free(positions); free(normals); free(uvs); free(colors); free(indices);
                goto done;
            }
            mesh.indices[index_cursor + vertex] = indices[vertex];
        }
        {
            float min_x = FLT_MAX, min_y = FLT_MAX, min_z = FLT_MAX;
            float max_x = -FLT_MAX, max_y = -FLT_MAX, max_z = -FLT_MAX;
            for (vertex = 0; vertex < info->vertex_count; ++vertex) {
                const room_vertex *point = &mesh.vertices[vertex_cursor + vertex];
                if (point->x < min_x) min_x = point->x;
                if (point->y < min_y) min_y = point->y;
                if (point->z < min_z) min_z = point->z;
                if (point->x > max_x) max_x = point->x;
                if (point->y > max_y) max_y = point->y;
                if (point->z > max_z) max_z = point->z;
            }
            batch->center[0] = (min_x + max_x) * 0.5f;
            batch->center[1] = (min_y + max_y) * 0.5f;
            batch->center[2] = (min_z + max_z) * 0.5f;
            batch->half_extent[0] = (max_x - min_x) * 0.5f;
            batch->half_extent[1] = (max_y - min_y) * 0.5f;
            batch->half_extent[2] = (max_z - min_z) * 0.5f;
            batch->radius = sqrtf(batch->half_extent[0] * batch->half_extent[0]
                + batch->half_extent[1] * batch->half_extent[1]
                + batch->half_extent[2] * batch->half_extent[2]);
        }
        free(positions); free(normals); free(uvs); free(colors); free(indices);
        vertex_cursor += info->vertex_count;
        index_cursor += index_count;
        mesh.batch_count++;
    }
    if (vertex_cursor != total_vertices || index_cursor != total_indices
        || mesh.batch_count != valid_shapes || !mesh.has_bounds)
        goto done;
    mesh.vertex_count = total_vertices;
    mesh.index_count = total_indices;
    sceKernelDcacheWritebackRange(mesh.vertices, total_vertices * sizeof(room_vertex));
    sceKernelDcacheWritebackRange(mesh.indices, total_indices * sizeof(uint16_t));
    static_nif_models[static_nif_model_count].mesh = mesh;
    static_nif_models[static_nif_model_count].has_sorted_transparent_batches = 0;
    for (uint16_t batch = 0; batch < mesh.batch_count; ++batch)
        if ((mesh.batches[batch].flags & (1u | PMS_FLAG_NO_SORT)) == 1u) {
            static_nif_models[static_nif_model_count].has_sorted_transparent_batches = 1;
            break;
        }
    snprintf(static_nif_models[static_nif_model_count].relative_path,
             sizeof(static_nif_models[static_nif_model_count].relative_path),
             "%s", relative_path);
    static_nif_vertex_count += total_vertices;
    static_nif_index_count += total_indices;
    *model_index = (uint16_t)static_nif_model_count++;
    memset(&mesh, 0, sizeof(mesh));
    success = 1;

done:
    if (mesh.batches != NULL)
        for (uint16_t batch = 0; batch < valid_shapes; ++batch)
            free(mesh.batches[batch].lod_ranges);
    free(mesh.vertices); free(mesh.indices); free(mesh.batches);
    free(infos);
    mw_openmw_nif_close_file(&nif);
    if (!success) {
        free(static_nif_models[static_nif_model_count].texture_paths);
        static_nif_models[static_nif_model_count].texture_paths = NULL;
    }
    return success;
}

static int nri_string(const unsigned char *data, size_t file_size,
                      uint32_t string_offset, uint32_t offset,
                      char *destination, size_t capacity)
{
    const unsigned char *terminator;
    size_t length;
    if (offset < string_offset || offset >= file_size) return 0;
    terminator = (const unsigned char *)memchr(data + offset, 0, file_size - offset);
    if (terminator == NULL) return 0;
    length = (size_t)(terminator - (data + offset));
    if (length == 0 || length >= capacity) return 0;
    memcpy(destination, data + offset, length);
    destination[length] = '\0';
    return 1;
}

static int find_static_object_model(const mw_esm3_index *index,
                                    const char *object_id,
                                    char model_path[MW_ESM3_LTEX_STRING_CAPACITY])
{
    char normalized_id[MW_ESM3_CELL_NAME_CAPACITY];
    size_t length;
    if (index == NULL || object_id == NULL) return 0;
    length = strlen(object_id);
    if (length == 0 || length >= sizeof(normalized_id)) return 0;
    for (size_t i = 0; i <= length; ++i) {
        unsigned char value = (unsigned char)object_id[i];
        if (value >= 'A' && value <= 'Z') value += 'a' - 'A';
        normalized_id[i] = (char)value;
    }
    if (static_nif_object_cache_index != index) {
        memset(static_nif_object_cache, 0, sizeof(static_nif_object_cache));
        static_nif_object_cache_count = 0;
        static_nif_object_cache_cursor = 0;
        static_nif_object_cache_index = index;
    }
    for (uint32_t i = 0; i < static_nif_object_cache_count; ++i) {
        if (strcmp(static_nif_object_cache[i].object_id, normalized_id) == 0) {
            if (!static_nif_object_cache[i].found) return 0;
            strcpy(model_path, static_nif_object_cache[i].model_path);
            return 1;
        }
    }
    {
        char resolved[MW_ESM3_LTEX_STRING_CAPACITY];
        const uint32_t start = sceKernelGetSystemTimeLow();
        enum mw_esm3_result result = mw_esm3_index_find_placed_model(
            index, object_id, resolved, sizeof(resolved));
        cell_mesh_profile.placed_lookups++;
        cell_mesh_profile.placed_lookup_us += sceKernelGetSystemTimeLow() - start;
        if (result != MW_ESM3_OK && result != MW_ESM3_INDEX_NOT_FOUND) return 0;
        uint32_t slot;
        if (static_nif_object_cache_count < STATIC_NIF_OBJECT_CACHE_LIMIT)
            slot = static_nif_object_cache_count++;
        else {
            slot = static_nif_object_cache_cursor++ % STATIC_NIF_OBJECT_CACHE_LIMIT;
        }
        snprintf(static_nif_object_cache[slot].object_id,
                 sizeof(static_nif_object_cache[slot].object_id), "%s",
                 normalized_id);
        static_nif_object_cache[slot].found = result == MW_ESM3_OK;
        if (result == MW_ESM3_OK) {
            snprintf(static_nif_object_cache[slot].model_path,
                     sizeof(static_nif_object_cache[slot].model_path), "%s",
                     resolved);
            strcpy(model_path, resolved);
            return 1;
        }
        return 0;
    }
}

static int object_id_equal(const char *left, const char *right)
{
    while (*left && *right) {
        if (tolower((unsigned char)*left++) != tolower((unsigned char)*right++))
            return 0;
    }
    return *left == '\0' && *right == '\0';
}

static int load_native_static_scene(const char *mesh_path)
{
    char path[512];
    char *extension;
    FILE *file;
    unsigned char *data = NULL;
    long file_size;
    uint32_t version, count = 0, rows_offset, strings_offset;
    uint32_t i;
    int success = 0;

    if (mesh_path == NULL || snprintf(path, sizeof(path), "%s", mesh_path)
            >= (int)sizeof(path)) return 0;
    extension = strrchr(path, '.');
    if (extension == NULL || strcmp(extension, ".pms") != 0) return 0;
    strcpy(extension, ".nri");
    file = fopen(path, "rb");
    const int has_nri = file != NULL;
    static_nif_scene_has_reference_package = has_nri;
    if (!has_nri) {
        if (errno != ENOENT || !next_cell_reference_merge_valid
            || next_cell_content_index == NULL) return 0;
        goto load_merged_references;
    }
    if (fseek(file, 0, SEEK_END) != 0 || (file_size = ftell(file)) < 20
        || file_size > (long)NRI_MAX_FILE_SIZE
        || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return 0;
    }
    data = (unsigned char *)malloc((size_t)file_size);
    if (data == NULL || fread(data, 1, (size_t)file_size, file) != (size_t)file_size) {
        free(data); fclose(file); return 0;
    }
    fclose(file);
    if (memcmp(data, "NRI1", 4) != 0) goto done;
    version = read_u32(data + 4);
    count = read_u32(data + 8);
    rows_offset = read_u32(data + 12);
    strings_offset = read_u32(data + 16);
    if (version != 1 || count > STATIC_NIF_INSTANCE_LIMIT
        || rows_offset < 20u || rows_offset > (uint32_t)file_size
        || count > ((uint32_t)file_size - rows_offset) / 44u
        || strings_offset < rows_offset + count * 44u
        || strings_offset > (uint32_t)file_size)
        goto done;

    for (i = 0; i < count; ++i) {
        const unsigned char *row = data + rows_offset + i * 44u;
        static_nif_instance instance = {0};
        char object_id[256];
        char model_path[MW_ESM3_LTEX_STRING_CAPACITY];
        int object_replaced = 0;
        uint32_t j;
        instance.reference_number = read_u32(row);
        instance.content_file_index = read_u32(row + 4);
        if (!nri_string(data, (size_t)file_size, strings_offset,
                        read_u32(row + 8), object_id, sizeof(object_id))
            || !nri_string(data, (size_t)file_size, strings_offset,
                           read_u32(row + 12), model_path, sizeof(model_path)))
            goto done;
        for (j = 0; model_path[j] != '\0'; ++j) {
            unsigned char character = (unsigned char)model_path[j];
            if (character >= 'A' && character <= 'Z') model_path[j] = (char)(character + 32);
        }
        for (j = 0; model_path[j] != '\0'; ++j) {
            if (model_path[j] >= 'A' && model_path[j] <= 'Z')
                model_path[j] += 'a' - 'A';
        }
        for (j = 0; j < 3; ++j) {
            instance.position[j] = read_f32(row + 16 + j * 4u);
            instance.rotation[j] = read_f32(row + 28 + j * 4u);
            if (!isfinite(instance.position[j]) || !isfinite(instance.rotation[j]))
                goto done;
        }
        instance.scale = read_f32(row + 40);
        if (!isfinite(instance.scale) || instance.scale <= 0.0f
            || instance.scale > 100.0f)
            goto done;
        memcpy(instance.source_position, instance.position,
               sizeof(instance.source_position));
        memcpy(instance.source_rotation, instance.rotation,
               sizeof(instance.source_rotation));
        instance.source_scale = instance.scale;
        instance.visible = 1;
        instance.collision_from_package = 1;
        if (next_cell_reference_merge_valid) {
            int found = 0;
            for (j = 0; j < next_cell_reference_count; ++j) {
                const mw_esm3_cell_ref *merged = &next_cell_references[j];
                if (!merged->deleted && !merged->moved
                    && merged->reference_number == instance.reference_number
                    && merged->content_file_index == instance.content_file_index) {
                    for (uint32_t axis = 0; axis < 3; ++axis) {
                        if (!isfinite(merged->position[axis])
                            || !isfinite(merged->rotation[axis])) goto done;
                        instance.position[axis] = merged->position[axis];
                        instance.rotation[axis] = merged->rotation[axis];
                    }
                    if (!isfinite(merged->scale) || merged->scale <= 0.0f
                        || merged->scale > 100.0f) goto done;
                    instance.scale = merged->scale;
                    object_replaced = !object_id_equal(object_id, merged->object_id);
                    found = !object_replaced || find_static_object_model(
                        next_cell_content_index, merged->object_id, model_path);
                    if (!found) cell_mesh_profile.unresolved_placements++;
                    break;
                }
            }
            instance.visible = found;
        }
        instance.collision_stale = object_replaced;
        /* Don't parse/cache a model that the winning active CELL suppresses. */
        if (instance.visible
            && !load_static_nif_model(model_path, &instance.model_index)) {
            cell_mesh_profile.rejected_placements++;
            if (!object_replaced) goto done;
            instance.visible = 0;
        }
        static_nif_instances[static_nif_instance_count++] = instance;
    }
load_merged_references:
    if (next_cell_reference_merge_valid && next_cell_content_index != NULL) {
        for (i = 0; i < next_cell_reference_count; ++i) {
            const mw_esm3_cell_ref *reference = &next_cell_references[i];
            static_nif_instance instance = {0};
            char model_path[MW_ESM3_LTEX_STRING_CAPACITY];
            int already_present = 0;
            if (reference->deleted || reference->moved
                || reference->object_id[0] == '\0') continue;
            for (uint32_t existing = 0;
                 existing < static_nif_instance_count; ++existing) {
                if (static_nif_instances[existing].reference_number
                        == reference->reference_number
                    && static_nif_instances[existing].content_file_index
                        == reference->content_file_index) {
                    already_present = 1;
                    break;
                }
            }
            if (already_present) continue;
            if (static_nif_instance_count >= STATIC_NIF_INSTANCE_LIMIT) {
                cell_mesh_profile.rejected_placements++;
                if (!has_nri) goto done;
                continue;
            }
            if (!find_static_object_model(next_cell_content_index,
                    reference->object_id, model_path)) {
                cell_mesh_profile.unresolved_placements++;
                continue;
            }
            if (model_path[0] == '\0') continue;
            instance.reference_number = reference->reference_number;
            instance.content_file_index = reference->content_file_index;
            instance.scale = reference->scale;
            instance.visible = 1;
            int valid_transform = isfinite(instance.scale)
                && instance.scale > 0.0f && instance.scale <= 100.0f;
            for (uint32_t axis = 0; axis < 3; ++axis) {
                if (!isfinite(reference->position[axis])
                    || !isfinite(reference->rotation[axis])) valid_transform = 0;
                instance.position[axis] = reference->position[axis];
                instance.rotation[axis] = reference->rotation[axis];
                instance.source_position[axis] = reference->position[axis];
                instance.source_rotation[axis] = reference->rotation[axis];
            }
            instance.source_scale = reference->scale;
            if (!valid_transform
                || !load_static_nif_model(model_path, &instance.model_index)) {
                cell_mesh_profile.rejected_placements++;
                if (!has_nri) goto done;
                continue;
            }
            static_nif_instances[static_nif_instance_count++] = instance;
        }
    }
    if (count == 0 && static_nif_instance_count == 0
        && (!next_land_valid || cell_mesh_profile.unresolved_placements != 0
            || cell_mesh_profile.rejected_placements != 0))
        goto done;
    static_nif_scene_loaded = 1;
    cell_mesh_profile.native_from_cell = !has_nri;
    success = 1;

done:
    free(data);
    if (!success) static_nif_scene_clear();
    return success;
}

int mwpsp_room_demo_set_next_references(
    const mw_esm3_cell_ref *references, uint32_t reference_count,
    const mw_esm3_index *content_index)
{
    if ((references == NULL && reference_count != 0)
        || reference_count > CELL_REFERENCE_LIMIT) return 0;
    next_cell_references = references;
    next_cell_reference_count = reference_count;
    next_cell_reference_merge_valid = references != NULL;
    next_cell_content_index = content_index;
    return 1;
}

static int build_openmw_land_mesh(void)
{
    int16_t texture_batches[MW_ESM3_LAND_TEXTURE_COUNT];
    uint32_t batch_tile_counts[MW_ESM3_LAND_TEXTURE_COUNT] = {0};
    uint32_t batch_tile_cursors[MW_ESM3_LAND_TEXTURE_COUNT] = {0};
    uint16_t tile_batch[MW_ESM3_LAND_TEXTURE_COUNT];
    uint16_t group_count = 0;
    uint32_t total_vertices = 0;
    uint32_t total_indices = 0;
    uint32_t tile;
    uint16_t group;

    memset(&land_mesh, 0, sizeof(land_mesh));
    if (!cell_land_loaded) return 0;
    for (tile = 0; tile < MW_ESM3_LAND_TEXTURE_COUNT; ++tile) {
        int texture_index = load_texture(cell_land_texture_paths[tile]);
        uint16_t selected_group;
        if (texture_index < 0 && strcmp(cell_land_texture_paths[tile],
                "textures/_land_default.ptx") != 0)
            texture_index = load_texture("textures/_land_default.ptx");
        for (selected_group = 0; selected_group < group_count; ++selected_group)
            if (texture_batches[selected_group] == texture_index) break;
        if (selected_group == group_count) {
            if (group_count >= MW_ESM3_LAND_TEXTURE_COUNT) return 0;
            texture_batches[group_count] = (int16_t)texture_index;
            ++group_count;
        }
        tile_batch[tile] = selected_group;
        batch_tile_counts[selected_group]++;
    }

    land_mesh.vertices = (room_vertex *)calloc(
        MW_ESM3_LAND_TEXTURE_COUNT * LAND_TILE_VERTEX_COUNT,
        sizeof(*land_mesh.vertices));
    land_mesh.indices = (uint16_t *)malloc(
        MW_ESM3_LAND_TEXTURE_COUNT * LAND_TILE_INDEX_COUNT
            * sizeof(*land_mesh.indices));
    land_mesh.batches = (mesh_batch *)calloc(group_count,
        sizeof(*land_mesh.batches));
    if (land_mesh.vertices == NULL || land_mesh.indices == NULL
        || land_mesh.batches == NULL)
        goto fail;

    for (group = 0; group < group_count; ++group) {
        mesh_batch *batch = &land_mesh.batches[group];
        batch->first_vertex = total_vertices;
        batch->vertex_count = batch_tile_counts[group] * LAND_TILE_VERTEX_COUNT;
        batch->first_index = total_indices;
        batch->index_count = batch_tile_counts[group] * LAND_TILE_INDEX_COUNT;
        batch->texture_index = texture_batches[group];
        batch->flags = PMS_FLAG_TWO_SIDED;
        total_vertices += batch->vertex_count;
        total_indices += batch->index_count;
    }

    for (tile = 0; tile < MW_ESM3_LAND_TEXTURE_COUNT; ++tile) {
        const unsigned int tile_x = tile % MW_ESM3_LAND_TEXTURE_SIDE;
        const unsigned int tile_y = tile / MW_ESM3_LAND_TEXTURE_SIDE;
        const uint16_t selected_group = tile_batch[tile];
        mesh_batch *batch = &land_mesh.batches[selected_group];
        const uint32_t tile_cursor = batch_tile_cursors[selected_group]++;
        const uint32_t local_vertex_base = tile_cursor * LAND_TILE_VERTEX_COUNT;
        const uint32_t first_vertex = batch->first_vertex + local_vertex_base;
        const uint32_t first_index = batch->first_index
            + tile_cursor * LAND_TILE_INDEX_COUNT;
        unsigned int local_y, local_x;
        unsigned int index_cursor = 0;

        for (local_y = 0; local_y < LAND_TILE_VERTEX_SIDE; ++local_y) {
            for (local_x = 0; local_x < LAND_TILE_VERTEX_SIDE; ++local_x) {
                const unsigned int grid_x = tile_x * LAND_TILE_SIDE + local_x;
                const unsigned int grid_y = tile_y * LAND_TILE_SIDE + local_y;
                const unsigned int source_vertex = grid_y * MW_ESM3_LAND_SIDE
                    + grid_x;
                const unsigned int color_offset = source_vertex * 3u;
                room_vertex *vertex = &land_mesh.vertices[first_vertex
                    + local_y * LAND_TILE_VERTEX_SIDE + local_x];
                const uint32_t red = cell_land_colors[color_offset];
                const uint32_t green = cell_land_colors[color_offset + 1u];
                const uint32_t blue = cell_land_colors[color_offset + 2u];
                vertex->x = ((float)cell_land_grid_x * 8192.0f)
                    + (float)grid_x * 128.0f;
                vertex->y = cell_land_heights[source_vertex];
                vertex->z = -(((float)cell_land_grid_y * 8192.0f)
                    + (float)grid_y * 128.0f);
                vertex->u = (float)local_x / LAND_TILE_SIDE;
                vertex->v = (float)local_y / LAND_TILE_SIDE;
                vertex->color = 0xff000000u | (blue << 16)
                    | (green << 8) | red;
                {
                    mw_land_normal normal;
                    if (mw_land_normal_at(cell_land_heights, MW_ESM3_LAND_SIDE,
                            MW_ESM3_LAND_SIDE, grid_x, grid_y, 128.0f,
                            &normal)) {
                        vertex->nx = normal.x;
                        vertex->ny = normal.y;
                        vertex->nz = normal.z;
                    }
                }
            }
        }
        for (local_y = 0; local_y < LAND_TILE_SIDE; ++local_y) {
            for (local_x = 0; local_x < LAND_TILE_SIDE; ++local_x) {
                const uint16_t a = (uint16_t)(local_vertex_base
                    + local_y * LAND_TILE_VERTEX_SIDE + local_x);
                land_mesh.indices[first_index + index_cursor++] = a;
                land_mesh.indices[first_index + index_cursor++] = (uint16_t)(a + 1u);
                land_mesh.indices[first_index + index_cursor++] =
                    (uint16_t)(a + LAND_TILE_VERTEX_SIDE + 2u);
                land_mesh.indices[first_index + index_cursor++] = a;
                land_mesh.indices[first_index + index_cursor++] =
                    (uint16_t)(a + LAND_TILE_VERTEX_SIDE + 2u);
                land_mesh.indices[first_index + index_cursor++] =
                    (uint16_t)(a + LAND_TILE_VERTEX_SIDE + 1u);
            }
        }
    }

    land_mesh.batch_count = group_count;
    land_mesh.vertex_count = total_vertices;
    land_mesh.index_count = total_indices;
    for (group = 0; group < group_count; ++group) {
        mesh_batch *batch = &land_mesh.batches[group];
        float minimum[3] = {INFINITY, INFINITY, INFINITY};
        float maximum[3] = {-INFINITY, -INFINITY, -INFINITY};
        uint32_t vertex_index;
        for (vertex_index = 0; vertex_index < batch->vertex_count; ++vertex_index) {
            const room_vertex *vertex = &land_mesh.vertices[
                batch->first_vertex + vertex_index];
            const float coordinates[3] = {vertex->x, vertex->y, vertex->z};
            unsigned int axis;
            for (axis = 0; axis < 3; ++axis) {
                if (coordinates[axis] < minimum[axis]) minimum[axis] = coordinates[axis];
                if (coordinates[axis] > maximum[axis]) maximum[axis] = coordinates[axis];
            }
        }
        for (unsigned int axis = 0; axis < 3; ++axis) {
            batch->center[axis] = (minimum[axis] + maximum[axis]) * 0.5f;
            batch->half_extent[axis] = (maximum[axis] - minimum[axis]) * 0.5f;
        }
        batch->radius = sqrtf(batch->half_extent[0] * batch->half_extent[0]
            + batch->half_extent[1] * batch->half_extent[1]
            + batch->half_extent[2] * batch->half_extent[2]);
        if (!land_mesh.has_bounds) {
            memcpy(land_mesh.bounds_min, minimum, sizeof(minimum));
            memcpy(land_mesh.bounds_max, maximum, sizeof(maximum));
            land_mesh.has_bounds = 1;
        } else {
            for (unsigned int axis = 0; axis < 3; ++axis) {
                if (minimum[axis] < land_mesh.bounds_min[axis])
                    land_mesh.bounds_min[axis] = minimum[axis];
                if (maximum[axis] > land_mesh.bounds_max[axis])
                    land_mesh.bounds_max[axis] = maximum[axis];
            }
        }
    }
    sceKernelDcacheWritebackRange(land_mesh.vertices,
        total_vertices * sizeof(*land_mesh.vertices));
    sceKernelDcacheWritebackRange(land_mesh.indices,
        total_indices * sizeof(*land_mesh.indices));
    return 1;

fail:
    free(land_mesh.vertices);
    free(land_mesh.indices);
    free(land_mesh.batches);
    memset(&land_mesh, 0, sizeof(land_mesh));
    return 0;
}

static void release_actor_data(void)
{
    uint32_t i;
    for (i = 0; i < actor_mesh_count; ++i) {
        free(actor_meshes[i].mesh.vertices);
        free(actor_meshes[i].mesh.indices);
        free(actor_meshes[i].mesh.batches);
    }
    memset(actor_meshes, 0, sizeof(actor_meshes));
    memset(actor_instances, 0, sizeof(actor_instances));
    actor_mesh_count = 0;
    actor_instance_count = 0;
}

static int read_actor_string(FILE *file, long file_size, uint32_t string_offset,
                             uint32_t offset, char *buffer, size_t capacity)
{
    size_t i;
    if (offset < string_offset || offset >= (uint32_t)file_size
        || capacity == 0 || fseek(file, (long)offset, SEEK_SET) != 0)
        return 0;
    for (i = 0; i < capacity; ++i) {
        int value = fgetc(file);
        if (value == EOF)
            return 0;
        buffer[i] = (char)value;
        if (value == 0)
            return i != 0;
    }
    buffer[capacity - 1] = '\0';
    return 0;
}

static int load_actor_instances(const char *mesh_path)
{
    char package_path[512];
    const char *slash;
    FILE *file;
    unsigned char header[20];
    long file_size;
    uint32_t count, row_offset, string_offset, version, row_size, i;
    release_actor_data();
    if (mesh_path == NULL
        || snprintf(package_path, sizeof(package_path), "%s", mesh_path)
            >= (int)sizeof(package_path))
        return 0;
    slash = strrchr(package_path, '/');
    if (slash == NULL) return 0;
    if (strlen(slash) < 5 || strcmp(slash, "/cell.pms") != 0) return 0;
    strcpy((char *)slash, "/cell.act");
    file = fopen(package_path, "rb");
    if (file == NULL) return 0;
    if (fseek(file, 0, SEEK_END) != 0 || (file_size = ftell(file)) < 20
        || fseek(file, 0, SEEK_SET) != 0
        || fread(header, 1, sizeof(header), file) != sizeof(header)
        || memcmp(header, "ACT1", 4) != 0) {
        fclose(file);
        return 0;
    }
    version = read_u32(header + 4);
    if (version != 1 && version != 2) {
        fclose(file);
        return 0;
    }
    row_size = version == 1 ? 40u : 44u;
    count = read_u32(header + 8);
    row_offset = read_u32(header + 12);
    string_offset = read_u32(header + 16);
    if (count > ACTOR_INSTANCE_LIMIT || row_offset < sizeof(header)
        || (uint64_t)row_offset + (uint64_t)count * row_size > string_offset
        || string_offset > (uint32_t)file_size) {
        fclose(file);
        return 0;
    }
    for (i = 0; i < count; ++i) {
        unsigned char row[44];
        actor_instance *actor = &actor_instances[actor_instance_count];
        uint32_t row_position = row_offset + i * row_size;
        uint32_t component;
        size_t row_bytes = row_size;
        if (fseek(file, (long)row_position, SEEK_SET) != 0
            || fread(row, 1, row_bytes, file) != row_bytes)
            break;
        actor->reference_number = read_u32(row);
        actor->content_file_index = version == 1 ? 0 : read_u32(row + 4);
        actor->mesh_index = -1;
        if (!read_actor_string(file, file_size, string_offset,
                               read_u32(row + (version == 1 ? 4 : 8)), actor->object_id,
                               sizeof(actor->object_id))
            || !read_actor_string(file, file_size, string_offset,
                                  read_u32(row + (version == 1 ? 8 : 12)), actor->mesh_path,
                                  sizeof(actor->mesh_path))
            || strstr(actor->mesh_path, "..") != NULL
            || strchr(actor->mesh_path, '\\') != NULL
            || actor->mesh_path[0] == '/' || actor->mesh_path[0] == '\\')
            continue;
        for (component = 0; component < 3; ++component) {
            uint32_t transform_offset = version == 1 ? 12u : 16u;
            actor->position[component] = read_f32(row + transform_offset + component * 4);
            actor->rotation[component] = read_f32(row + transform_offset + 12 + component * 4);
            if (!isfinite(actor->position[component])
                || !isfinite(actor->rotation[component]))
                break;
        }
        if (component != 3) continue;
        actor->scale = read_f32(row + (version == 1 ? 36 : 40));
        if (!isfinite(actor->scale) || actor->scale <= 0.0f
            || actor->scale > 100.0f)
            continue;
        if (next_cell_reference_merge_valid) {
            mw_actor_reference_state reference_state = {0};
            reference_state.reference_number = actor->reference_number;
            reference_state.content_file_index = actor->content_file_index;
            snprintf(reference_state.object_id, sizeof(reference_state.object_id),
                     "%s", actor->object_id);
            memcpy(reference_state.position, actor->position,
                   sizeof(reference_state.position));
            memcpy(reference_state.rotation, actor->rotation,
                   sizeof(reference_state.rotation));
            reference_state.scale = actor->scale;
            if (!mw_actor_apply_cell_references(&reference_state,
                    next_cell_references, next_cell_reference_count, 1))
                continue;
            memcpy(actor->position, reference_state.position,
                   sizeof(actor->position));
            memcpy(actor->rotation, reference_state.rotation,
                   sizeof(actor->rotation));
            actor->scale = reference_state.scale;
        }
        actor_instance_count++;
    }
    fclose(file);
    if (i != count) {
        release_actor_data();
        return 0;
    }
    return 1;
}

static int load_actor_mesh(actor_instance *actor, const char *cell_mesh_path)
{
    char actor_path[512];
    char directory[512];
    char *slash;
    uint32_t i;
    if (actor->mesh_index >= 0)
        return 1;
    if (actor->mesh_index == -2)
        return 0;
    for (i = 0; i < actor_mesh_count; ++i) {
        if (object_id_equal(actor_meshes[i].relative_path, actor->mesh_path)) {
            actor->mesh_index = (int)i;
            return 1;
        }
    }
    actor->mesh_index = -2;
    if (actor_mesh_count >= ACTOR_MESH_LIMIT
        || snprintf(directory, sizeof(directory), "%s", cell_mesh_path)
            >= (int)sizeof(directory))
        return 0;
    slash = strrchr(directory, '/');
    if (slash == NULL) return 0;
    slash[1] = '\0';
    if (snprintf(actor_path, sizeof(actor_path), "%s%s", directory,
                 actor->mesh_path) >= (int)sizeof(actor_path))
        return 0;
    if (!parse_pms(actor_path, &actor_meshes[actor_mesh_count].mesh, 0))
        return 0;
    {
        uint32_t vertices = actor_meshes[actor_mesh_count].mesh.vertex_count;
        uint32_t total = vertices;
        uint32_t indices = actor_meshes[actor_mesh_count].mesh.index_count;
        for (i = 0; i < actor_mesh_count; ++i) {
            total += actor_meshes[i].mesh.vertex_count;
            indices += actor_meshes[i].mesh.index_count;
        }
        if (total > ACTOR_VERTEX_BUDGET || indices > ACTOR_INDEX_BUDGET) {
            loaded_mesh *mesh = &actor_meshes[actor_mesh_count].mesh;
            free(mesh->vertices); free(mesh->indices); free(mesh->batches);
            memset(mesh, 0, sizeof(*mesh));
            return 0;
        }
    }
    snprintf(actor_meshes[actor_mesh_count].relative_path,
             sizeof(actor_meshes[actor_mesh_count].relative_path), "%s",
             actor->mesh_path);
    actor->mesh_index = (int)actor_mesh_count++;
    return 1;
}

static void load_nearby_actor_meshes(const char *mesh_path)
{
    uint32_t i;
    for (i = 0; i < actor_instance_count; ++i) {
        actor_instance *actor = &actor_instances[i];
        float dx = actor->position[0] - player_x;
        float dy = actor->position[2] - (player_y - PLAYER_EYE_HEIGHT);
        float dz = -actor->position[1] - player_z;
        if (!actor->disabled
            && dx * dx + dy * dy + dz * dz <= ACTOR_MESH_LOAD_DISTANCE * ACTOR_MESH_LOAD_DISTANCE)
            load_actor_mesh(actor, mesh_path);
    }
}

static void update_actor_motion(float frame_seconds)
{
    const float step = 120.0f * frame_seconds;
    uint32_t actor_index;
    for (actor_index = 0; actor_index < actor_instance_count; ++actor_index) {
        actor_instance *actor = &actor_instances[actor_index];
        float *destination;
        float delta[3];
        float distance;
        uint32_t component;
        if (actor->disabled) continue;
        if (actor->wandering) {
            if (!actor->wander_indefinite) {
                actor->wander_duration_remaining -= frame_seconds
                    * (actor_game_time_scale / 30.0f);
                if (actor->wander_duration_remaining <= 0.0f) {
                    actor->wandering = 0;
                    actor->wander_target_active = 0;
                }
            }
            if (!actor->wandering) continue;
            if (!actor->wander_target_active) {
                actor->wander_wait -= frame_seconds;
                if (actor->wander_wait > 0.0f) continue;
                /* OpenMW uses a higher wander roll with PGRD points; cells
                   without a usable pathgrid idle more often. */
                int has_pathgrid = cell_pathgrid_loaded
                    && cell_pathgrid.node_count >= 2;
                float chance = has_pathgrid ? 0.08f : 0.04f;
                if ((float)rand() / (float)RAND_MAX < chance
                    && actor->wander_radius > 0.0f) {
                    if (has_pathgrid) {
                        actor->wander_target_active = mw_pathgrid_choose_wander_target(
                            &cell_pathgrid, actor->wander_origin,
                            actor->wander_radius, actor->wander_target);
                        if (!actor->wander_target_active) {
                            actor->wander_wait = 5.0f
                                + 8.0f * (float)rand() / (float)RAND_MAX;
                            continue;
                        }
                    } else {
                        const float tau = 6.28318530718f;
                        float angle = (float)rand() / (float)RAND_MAX * tau;
                        float radius = fmaxf(150.0f, actor->wander_radius
                            * (float)rand() / (float)RAND_MAX);
                        actor->wander_target[0] = actor->wander_origin[0]
                            + cosf(angle) * radius;
                        actor->wander_target[1] = actor->wander_origin[1]
                            + sinf(angle) * radius;
                        actor->wander_target[2] = actor->wander_origin[2];
                        actor->wander_target_active = 1;
                    }
                } else {
                    actor->wander_wait = 0.25f;
                    continue;
                }
            }
        }
        if (actor->traveling)
            destination = actor->travel_target;
        else if (actor->wandering && actor->wander_target_active)
            destination = actor->wander_target;
        else
            continue;
        if (collision_grid_loaded) {
            float goal_delta[3] = { destination[0] - actor->navigation_goal[0],
                                    destination[1] - actor->navigation_goal[1],
                                    destination[2] - actor->navigation_goal[2] };
            float waypoint_distance = actor->navigation_valid > 0
                ? sqrtf((actor->position[0] - actor->navigation_waypoint[0])
                            * (actor->position[0] - actor->navigation_waypoint[0])
                        + (actor->position[1] - actor->navigation_waypoint[1])
                            * (actor->position[1] - actor->navigation_waypoint[1])
                        + (actor->position[2] - actor->navigation_waypoint[2])
                            * (actor->position[2] - actor->navigation_waypoint[2]))
                : 0.0f;
            if (actor->navigation_valid != 0
                && ((actor->navigation_valid > 0 && waypoint_distance <= 24.0f)
                    || goal_delta[0] * goal_delta[0]
                         + goal_delta[1] * goal_delta[1]
                         + goal_delta[2] * goal_delta[2] > 128.0f * 128.0f))
                actor->navigation_valid = 0;
            if (!actor->navigation_valid) {
                int route_found = 0;
                memcpy(actor->navigation_goal, destination,
                       sizeof(actor->navigation_goal));
                if (cell_pathgrid_loaded)
                    route_found = mw_pathgrid_next_waypoint(
                        &cell_pathgrid, &collision_grid, actor->position,
                        destination, actor->navigation_waypoint);
                if (!route_found)
                    route_found = mw_navigation_next_waypoint(
                        &collision_grid, actor->position, destination,
                        actor->navigation_waypoint);
                actor->navigation_valid = route_found ? 1 : -1;
            }
            if (actor->navigation_valid < 0)
                continue;
            if (actor->navigation_valid > 0)
                destination = actor->navigation_waypoint;
        }
        for (component = 0; component < 3; ++component)
            delta[component] = destination[component] - actor->position[component];
        distance = sqrtf(delta[0] * delta[0] + delta[1] * delta[1]
                         + delta[2] * delta[2]);
        if (distance <= step) {
            memcpy(actor->position, destination, sizeof(actor->position));
            if (actor->navigation_valid
                && sqrtf((actor->navigation_waypoint[0] - actor->navigation_goal[0])
                            * (actor->navigation_waypoint[0] - actor->navigation_goal[0])
                        + (actor->navigation_waypoint[1] - actor->navigation_goal[1])
                            * (actor->navigation_waypoint[1] - actor->navigation_goal[1])
                        + (actor->navigation_waypoint[2] - actor->navigation_goal[2])
                            * (actor->navigation_waypoint[2] - actor->navigation_goal[2]))
                    > 24.0f) {
                actor->navigation_valid = 0;
            } else if (actor->traveling) {
                actor->traveling = 0;
                actor->navigation_valid = 0;
            }
            else {
                actor->wander_target_active = 0;
                actor->navigation_valid = 0;
                actor->wander_wait = 2.0f + 6.0f * (float)rand() / (float)RAND_MAX;
            }
            continue;
        }
        {
            float proposed[3];
            int blocked = 0;
            uint32_t other_index;
            for (component = 0; component < 3; ++component)
                proposed[component] = actor->position[component]
                    + delta[component] * step / distance;
            if (actor->wandering && (collision_grid_loaded || cell_land_loaded)) {
                float floor_y;
                if (sample_cell_floor(proposed[0], -proposed[1], proposed[2],
                        -128.0f, 128.0f, &floor_y))
                    proposed[2] = floor_y;
                else
                    blocked = 1;
            }
            for (other_index = 0; other_index < actor_instance_count; ++other_index) {
                const actor_instance *other = &actor_instances[other_index];
                float dx, dy, minimum_distance;
                if (other == actor || other->disabled) continue;
                dx = proposed[0] - other->position[0];
                dy = proposed[1] - other->position[1];
                minimum_distance = 18.0f * (actor->scale + other->scale);
                if (fabsf(proposed[2] - other->position[2]) < 150.0f
                    && dx * dx + dy * dy < minimum_distance * minimum_distance) {
                    blocked = 1;
                    break;
                }
            }
            if (collision_grid_loaded) {
                static const float body_heights[3] = { 48.0f, 84.0f, 120.0f };
                unsigned int sphere_index;
                for (sphere_index = 0; !blocked && sphere_index < 3; ++sphere_index) {
                    float center[3] = { proposed[0],
                        proposed[2] + body_heights[sphere_index], -proposed[1] };
                    if (mw_collision_grid_push_sphere(&collision_grid, center,
                            18.0f * actor->scale, 1)) {
                        blocked = 1;
                        break;
                    }
                }
            }
            if (blocked) {
                if (actor->traveling) actor->navigation_valid = 0;
                else {
                    actor->wander_target_active = 0;
                    actor->wander_wait = 2.0f;
                }
            } else {
                memcpy(actor->position, proposed, sizeof(actor->position));
            }
        }
    }
}

#define V(c, px, py, pz) { .color = c, .x = px, .y = py, .z = pz }

/* Static, deliberately low-poly placeholder room. Coordinates use Morrowind units. */
static const room_vertex room[] = {
    /* Floor */
    V(0xff54463b, -300, 0, -300), V(0xff54463b,  300, 0, -300), V(0xff54463b,  300, 0,  300),
    V(0xff54463b, -300, 0, -300), V(0xff54463b,  300, 0,  300), V(0xff54463b, -300, 0,  300),
    /* Ceiling */
    V(0xff786d5c, -300, 260,  300), V(0xff786d5c,  300, 260,  300), V(0xff786d5c,  300, 260, -300),
    V(0xff786d5c, -300, 260,  300), V(0xff786d5c,  300, 260, -300), V(0xff786d5c, -300, 260, -300),
    /* Rear wall */
    V(0xff68584a, -300, 0, -300), V(0xff68584a,  300, 0, -300), V(0xff68584a,  300, 260, -300),
    V(0xff68584a, -300, 0, -300), V(0xff68584a,  300, 260, -300), V(0xff68584a, -300, 260, -300),
    /* Front wall */
    V(0xff8a745e,  300, 0, 300), V(0xff8a745e, -300, 0, 300), V(0xff8a745e, -300, 260, 300),
    V(0xff8a745e,  300, 0, 300), V(0xff8a745e, -300, 260, 300), V(0xff8a745e,  300, 260, 300),
    /* Side walls */
    V(0xff75614e, -300, 0,  300), V(0xff75614e, -300, 0, -300), V(0xff75614e, -300, 260, -300),
    V(0xff75614e, -300, 0,  300), V(0xff75614e, -300, 260, -300), V(0xff75614e, -300, 260,  300),
    V(0xff806b55,  300, 0, -300), V(0xff806b55,  300, 0,  300), V(0xff806b55,  300, 260,  300),
    V(0xff806b55,  300, 0, -300), V(0xff806b55,  300, 260,  300), V(0xff806b55,  300, 260, -300),
    /* A low table-like block to expose depth and perspective. */
    V(0xff3f332b, -75, 55,  30), V(0xff3f332b,  75, 55,  30), V(0xff3f332b,  75, 55, 150),
    V(0xff3f332b, -75, 55,  30), V(0xff3f332b,  75, 55, 150), V(0xff3f332b, -75, 55, 150),
    V(0xff5d4938, -75, 0,   30), V(0xff5d4938, -75, 55,  30), V(0xff5d4938, -75, 55, 150),
    V(0xff5d4938, -75, 0,   30), V(0xff5d4938, -75, 55, 150), V(0xff5d4938, -75, 0,  150),
    V(0xff5d4938,  75, 0,  150), V(0xff5d4938,  75, 55, 150), V(0xff5d4938,  75, 55,  30),
    V(0xff5d4938,  75, 0,  150), V(0xff5d4938,  75, 55,  30), V(0xff5d4938,  75, 0,   30),
};

#undef V


int mwpsp_room_demo_init_at(const char *mesh_path,
                            const float morrowind_position[3], float yaw)
{
    mw_collision_grid_clear(&collision_grid);
    collision_grid_loaded = 0;
    mw_pathgrid_clear(&cell_pathgrid);
    cell_pathgrid_loaded = 0;
    cell_land_loaded = 0;
    static_nif_scene_clear();
    /* The cell reset frees the texture cache, so previous actor meshes that
       reference it must go first, even when this cell fails to load. */
    release_actor_data();
    memset(&cell_mesh_profile, 0, sizeof(cell_mesh_profile));
    uint32_t mesh_start = sceKernelGetSystemTimeLow();
    int loaded_cell = mesh_path != NULL && load_native_static_scene(mesh_path);
    cell_mesh_profile.nri_us = sceKernelGetSystemTimeLow() - mesh_start;
    cell_mesh_profile.native_scene = loaded_cell;
    cell_mesh_profile.native_models = static_nif_model_count;
    for (uint32_t i = 0; i < static_nif_instance_count; ++i) {
        if (static_nif_instances[i].visible)
            cell_mesh_profile.native_instances++;
    }
    if (!loaded_cell && mesh_path != NULL) {
        mesh_start = sceKernelGetSystemTimeLow();
        loaded_cell = parse_pms(mesh_path, &cell_mesh, 1);
        cell_mesh_profile.pms_us = sceKernelGetSystemTimeLow() - mesh_start;
    }
    player_vertical_velocity = 0.0f;
    player_grounded = 0;
    player_fall_top = player_y - PLAYER_EYE_HEIGHT;
    player_landed_fall = 0.0f;
    player_swimming = 0;
    jump_requested = 0;
    jump_vertical_speed = 0.0f;
    jump_air_control = 1.0f;
    player_inertia_x = player_inertia_z = 0.0f;
    player_jump_flight = 0;
    if (loaded_cell) {
            load_floor_grid(mesh_path);
            ignore_stale_collision_owners();
        append_native_cell_collision();
            if (next_land_valid) {
            memcpy(cell_land_heights, next_land_heights,
                   sizeof(cell_land_heights));
            memcpy(cell_land_textures, next_land_textures,
                   sizeof(cell_land_textures));
            memcpy(cell_land_texture_paths, next_land_texture_paths,
                   sizeof(cell_land_texture_paths));
            memcpy(cell_land_colors, next_land_colors, sizeof(cell_land_colors));
            cell_land_plugin_index = next_land_plugin_index;
            cell_land_grid_x = next_land_grid_x;
            cell_land_grid_y = next_land_grid_y;
            cell_land_loaded = 1;
            next_land_valid = 0;
            (void)build_openmw_land_mesh();
                }
        if (next_openmw_pathgrid_valid) {
            cell_pathgrid = next_openmw_pathgrid;
            memset(&next_openmw_pathgrid, 0, sizeof(next_openmw_pathgrid));
            next_openmw_pathgrid_valid = 0;
            cell_pathgrid_loaded = 1;
        } else {
            load_cell_pathgrid(mesh_path);
        }
            if (morrowind_position != NULL) {
            /* TES3 is Z-up; the PSP renderer uses Y-up and negated depth. */
            player_x = morrowind_position[0];
            player_y = morrowind_position[2] + PLAYER_EYE_HEIGHT;
            player_z = -morrowind_position[1];
        } else {
            player_x = (cell_mesh.bounds_min[0] + cell_mesh.bounds_max[0]) * 0.5f;
            player_y = cell_mesh.bounds_min[1] + PLAYER_EYE_HEIGHT;
            player_z = (cell_mesh.bounds_min[2] + cell_mesh.bounds_max[2]) * 0.5f - 100.0f;
        }
        {
            float floor_y;
            int found_floor = morrowind_position != NULL
                ? (floor_y = morrowind_position[2],
                   sample_cell_floor(player_x, player_z, floor_y,
                       -PLAYER_FLOOR_SNAP_RANGE, PLAYER_FLOOR_SNAP_RANGE,
                       &floor_y)
                   && (!collision_grid_loaded
                       || mw_collision_grid_body_fits(&collision_grid,
                                                     player_x, player_z, floor_y)))
                : mw_collision_grid_find_floor(
                    &collision_grid, player_x, player_z, 0.0f,
                    0.0f, 0.0f, -1, &floor_y);
            if (found_floor) {
                player_y = floor_y + PLAYER_EYE_HEIGHT;
                player_grounded = 1;
            }
        }
    } else {
        player_x = 0.0f;
        player_y = 100.0f;
        player_z = -120.0f;
    }
    /* A cell load/teleport starts a fresh fall at the resolved destination. */
    player_fall_top = player_y - PLAYER_EYE_HEIGHT;
    player_yaw = yaw;
    player_pitch = 0.0f;
    active_cell_mesh_path[0] = '\0';
    if (loaded_cell && snprintf(active_cell_mesh_path, sizeof(active_cell_mesh_path),
                                "%s", mesh_path) < (int)sizeof(active_cell_mesh_path)
        && load_actor_instances(mesh_path)) {
            load_nearby_actor_meshes(mesh_path);
    }
    next_cell_references = NULL;
    next_cell_reference_count = 0;
    next_cell_reference_merge_valid = 0;
    next_cell_content_index = NULL;
    if (!loaded_cell) sceKernelDcacheWritebackRange((void *)room, sizeof(room));

    if (gu_initialized)
        return loaded_cell;
    sceGuInit();
    gu_initialized = 1;
    sceGuStart(GU_DIRECT, display_list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BUFFER_WIDTH);
    sceGuDispBuffer(SCREEN_WIDTH, SCREEN_HEIGHT, (void *)0x88000, BUFFER_WIDTH);
    sceGuDepthBuffer((void *)0x110000, BUFFER_WIDTH);
    sceGuOffset(2048 - (SCREEN_WIDTH / 2), 2048 - (SCREEN_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCREEN_WIDTH, SCREEN_HEIGHT);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuShadeModel(GU_SMOOTH);
    sceGuEnable(GU_DEPTH_TEST);
    /* With reversed depth, strict comparison prevents coplanar batches from
     * overwriting one another as camera movement changes quantized depth. */
    sceGuDepthFunc(GU_GREATER);
    sceGuFrontFace(GU_CCW);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
    return loaded_cell;
}

int mwpsp_room_demo_init(const char *mesh_path)
{
    return mwpsp_room_demo_init_at(mesh_path, NULL, 0.0f);
}

int mwpsp_room_demo_load_cell_at(const char *mesh_path,
                                 const float morrowind_position[3], float yaw)
{
    release_cell_assets();
    return mwpsp_room_demo_init_at(mesh_path, morrowind_position, yaw);
}

void mwpsp_room_demo_set_next_pathgrid(mw_pathgrid *pathgrid)
{
    mw_pathgrid_clear(&next_openmw_pathgrid);
    next_openmw_pathgrid_valid = 0;
    if (pathgrid != NULL) {
        next_openmw_pathgrid = *pathgrid;
        memset(pathgrid, 0, sizeof(*pathgrid));
        next_openmw_pathgrid_valid = 1;
    }
}

int mwpsp_room_demo_set_next_land(int32_t grid_x, int32_t grid_y,
                                  const float *heights,
                                  const uint16_t *textures,
                                  const char texture_paths
                                      [MW_ESM3_LAND_TEXTURE_COUNT]
                                      [MWPSP_TEXTURE_PATH_CAPACITY],
                                  const uint8_t *colors,
                                  uint32_t plugin_index)
{
    if (heights == NULL) {
        next_land_valid = 0;
        return 1;
    }
    memcpy(next_land_heights, heights, sizeof(next_land_heights));
    if (textures != NULL)
        memcpy(next_land_textures, textures, sizeof(next_land_textures));
    else
        memset(next_land_textures, 0, sizeof(next_land_textures));
    if (texture_paths != NULL)
        memcpy(next_land_texture_paths, texture_paths,
               sizeof(next_land_texture_paths));
    else
        memset(next_land_texture_paths, 0, sizeof(next_land_texture_paths));
    if (colors != NULL)
        memcpy(next_land_colors, colors, sizeof(next_land_colors));
    else
        memset(next_land_colors, 255, sizeof(next_land_colors));
    next_land_plugin_index = plugin_index;
    next_land_grid_x = grid_x;
    next_land_grid_y = grid_y;
    next_land_valid = 1;
    return 1;
}

int mwpsp_room_demo_land_texture_at(unsigned int tile_x, unsigned int tile_y,
                                   uint16_t *texture_index,
                                   uint32_t *plugin_index)
{
    if (!cell_land_loaded || tile_x >= MW_ESM3_LAND_TEXTURE_SIDE
        || tile_y >= MW_ESM3_LAND_TEXTURE_SIDE || texture_index == NULL
        || plugin_index == NULL)
        return 0;
    *texture_index = cell_land_textures[tile_y * MW_ESM3_LAND_TEXTURE_SIDE
        + tile_x];
    *plugin_index = cell_land_plugin_index;
    return 1;
}

void mwpsp_room_demo_get_position(float morrowind_position[3], float *yaw)
{
    if (morrowind_position != NULL) {
        morrowind_position[0] = player_x;
        morrowind_position[1] = -player_z;
        morrowind_position[2] = player_y - PLAYER_EYE_HEIGHT;
    }
    if (yaw != NULL) *yaw = player_yaw;
}

void mwpsp_room_demo_get_view_ray(float origin[3], float direction[3])
{
    const float pitch_cos = cosf(player_pitch);
    if (origin != NULL) {
        origin[0] = player_x;
        origin[1] = -player_z;
        origin[2] = player_y;
    }
    if (direction != NULL) {
        direction[0] = sinf(player_yaw) * pitch_cos;
        direction[1] = -cosf(player_yaw) * pitch_cos;
        direction[2] = sinf(player_pitch);
    }
}

int mwpsp_room_demo_raycast(const float origin[3], const float direction[3],
                            float max_distance, float *hit_distance,
                            uint32_t *owner_identity,
                            int *owner_identity_available)
{
    float psp_origin[3], psp_direction[3];
    if (origin == NULL || direction == NULL) return 0;
    psp_origin[0] = origin[0];
    psp_origin[1] = origin[2];
    psp_origin[2] = -origin[1];
    psp_direction[0] = direction[0];
    psp_direction[1] = direction[2];
    psp_direction[2] = -direction[1];
    return mw_collision_grid_raycast(&collision_grid, psp_origin,
                                     psp_direction, max_distance, hit_distance,
                                     owner_identity, owner_identity_available);
}

void mwpsp_room_demo_set_position(const float morrowind_position[3], float yaw)
{
    float floor_y;
    if (morrowind_position == NULL || !isfinite(yaw)
        || !isfinite(morrowind_position[0])
        || !isfinite(morrowind_position[1])
        || !isfinite(morrowind_position[2]))
        return;
    player_x = morrowind_position[0];
    player_z = -morrowind_position[1];
    player_y = morrowind_position[2] + PLAYER_EYE_HEIGHT;
    player_yaw = yaw;
    player_vertical_velocity = 0.0f;
    player_grounded = 0;
    player_fall_top = player_y - PLAYER_EYE_HEIGHT;
    player_landed_fall = 0.0f;
    player_swimming = 0;
    jump_requested = 0;
    jump_vertical_speed = 0.0f;
    jump_air_control = 1.0f;
    player_inertia_x = player_inertia_z = 0.0f;
    player_jump_flight = 0;
    if ((collision_grid_loaded || cell_land_loaded)
        && sample_cell_floor(player_x, player_z,
                                           morrowind_position[2],
                                           -PLAYER_FLOOR_SNAP_RANGE,
                                           PLAYER_FLOOR_SNAP_RANGE, &floor_y)
        && (!collision_grid_loaded
            || mw_collision_grid_body_fits(&collision_grid, player_x, player_z,
                                           floor_y))) {
        player_y = floor_y + PLAYER_EYE_HEIGHT;
        player_grounded = 1;
    }
    player_fall_top = player_y - PLAYER_EYE_HEIGHT;
    player_swimming = 0;
}

int mwpsp_room_demo_actor_get_position(const char *actor_id,
                                       float morrowind_position[3])
{
    uint32_t i;
    if (actor_id == NULL || morrowind_position == NULL) return 0;
    for (i = 0; i < actor_instance_count; ++i) {
        if (object_id_equal(actor_instances[i].object_id, actor_id)) {
            memcpy(morrowind_position, actor_instances[i].position,
                   sizeof(actor_instances[i].position));
            return 1;
        }
    }
    return 0;
}

int mwpsp_room_demo_actor_get_position_by_reference(
    uint32_t content_file_index, uint32_t reference_number,
    float morrowind_position[3])
{
    uint32_t i;
    if (morrowind_position == NULL) return 0;
    for (i = 0; i < actor_instance_count; ++i) {
        if (actor_instances[i].reference_number == reference_number
            && actor_instances[i].content_file_index == content_file_index) {
            memcpy(morrowind_position, actor_instances[i].position,
                   sizeof(actor_instances[i].position));
            return 1;
        }
    }
    return 0;
}

int mwpsp_room_demo_actor_travel(const char *actor_id,
                                 const float destination[3])
{
    uint32_t i;
    if (actor_id == NULL || destination == NULL) return 0;
    for (i = 0; i < actor_instance_count; ++i) {
        actor_instance *actor = &actor_instances[i];
        if (object_id_equal(actor->object_id, actor_id)) {
            unsigned int component;
            for (component = 0; component < 3; ++component)
                if (!isfinite(destination[component])) return 0;
            if (actor->navigation_valid) {
                float dx = destination[0] - actor->navigation_goal[0];
                float dy = destination[1] - actor->navigation_goal[1];
                float dz = destination[2] - actor->navigation_goal[2];
                if (dx * dx + dy * dy + dz * dz > 128.0f * 128.0f)
                    actor->navigation_valid = 0;
            }
            memcpy(actor->travel_target, destination, sizeof(actor->position));
            actor->traveling = 1;
            actor->wandering = 0;
            actor->wander_command_valid = 0;
            actor->wander_target_active = 0;
            return 1;
        }
    }
    return 0;
}

int mwpsp_room_demo_actor_travel_by_reference(
    uint32_t content_file_index, uint32_t reference_number,
    const float destination[3])
{
    uint32_t i;
    if (destination == NULL) return 0;
    for (i = 0; i < actor_instance_count; ++i) {
        actor_instance *actor = &actor_instances[i];
        unsigned int component;
        if (actor->reference_number != reference_number
            || actor->content_file_index != content_file_index) continue;
        for (component = 0; component < 3; ++component)
            if (!isfinite(destination[component])) return 0;
        if (actor->navigation_valid) {
            float dx = destination[0] - actor->navigation_goal[0];
            float dy = destination[1] - actor->navigation_goal[1];
            float dz = destination[2] - actor->navigation_goal[2];
            if (dx * dx + dy * dy + dz * dz > 128.0f * 128.0f)
                actor->navigation_valid = 0;
        }
        memcpy(actor->travel_target, destination, sizeof(actor->position));
        actor->traveling = 1;
        actor->wandering = 0;
        actor->wander_command_valid = 0;
        actor->wander_target_active = 0;
        return 1;
    }
    return 0;
}

int mwpsp_room_demo_actor_wander(const char *actor_id, float distance,
                                 float duration, int time_of_day)
{
    uint32_t i;
    if (actor_id == NULL || !isfinite(distance) || !isfinite(duration)
        || distance < 0.0f || distance > 32767.0f
        || duration < 0.0f || duration > 32767.0f
        || time_of_day < 0 || time_of_day > 23)
        return 0;
    for (i = 0; i < actor_instance_count; ++i) {
        actor_instance *actor = &actor_instances[i];
        float duration_seconds = duration * 120.0f;
        if (!object_id_equal(actor->object_id, actor_id)) continue;
        if (actor->wander_command_valid && actor->wander_radius == distance
            && actor->wander_time == time_of_day
            && actor->wander_duration == duration
            && actor->wander_indefinite == (duration == 0.0f))
            return 1;
        memcpy(actor->wander_origin, actor->position, sizeof(actor->position));
        actor->wander_radius = distance;
        actor->wander_duration = duration;
        actor->wander_duration_remaining = duration_seconds;
        actor->wander_wait = 2.0f;
        actor->wander_time = time_of_day;
        actor->wander_indefinite = duration == 0.0f;
        actor->wander_target_active = 0;
        actor->navigation_valid = 0;
        actor->wandering = !actor->disabled;
        actor->wander_command_valid = 1;
        actor->traveling = 0;
        return 1;
    }
    return 0;
}

unsigned int mwpsp_room_demo_actor_count(void)
{
    return actor_instance_count;
}

int mwpsp_room_demo_actor_state(unsigned int index, mwpsp_actor_save_state *state)
{
    const actor_instance *actor;
    size_t id_length;
    if (index >= actor_instance_count || state == NULL)
        return 0;
    actor = &actor_instances[index];
    id_length = strlen(actor->object_id);
    if (id_length >= sizeof(state->id)) return 0;
    memset(state, 0, sizeof(*state));
    state->reference_number = actor->reference_number;
    state->content_file_index = actor->content_file_index;
    memcpy(state->id, actor->object_id, id_length + 1);
    memcpy(state->position, actor->position, sizeof(actor->position));
    memcpy(state->rotation, actor->rotation, sizeof(actor->rotation));
    memcpy(state->travel_target, actor->travel_target, sizeof(actor->travel_target));
    state->traveling = actor->traveling;
    state->disabled = actor->disabled;
    state->wandering = actor->wandering;
    state->wander_target_active = actor->wander_target_active;
    state->wander_command_valid = actor->wander_command_valid;
    state->wander_indefinite = actor->wander_indefinite;
    state->wander_time = actor->wander_time;
    memcpy(state->wander_origin, actor->wander_origin, sizeof(actor->wander_origin));
    memcpy(state->wander_target, actor->wander_target, sizeof(actor->wander_target));
    state->wander_radius = actor->wander_radius;
    state->wander_duration = actor->wander_duration;
    state->wander_duration_remaining = actor->wander_duration_remaining;
    state->wander_wait = actor->wander_wait;
    return 1;
}

int mwpsp_room_demo_actor_restore(const mwpsp_actor_save_state *state)
{
    uint32_t i, component;
    if (state == NULL || state->id[0] == '\0'
        || (state->traveling != 0 && state->traveling != 1)
        || (state->disabled != 0 && state->disabled != 1)
        || (state->wandering != 0 && state->wandering != 1)
        || (state->wander_command_valid != 0 && state->wander_command_valid != 1)
        || (state->wander_target_active != 0 && state->wander_target_active != 1)
        || (state->wander_indefinite != 0 && state->wander_indefinite != 1)
        || state->wander_time < 0 || state->wander_time > 23
        || state->wander_radius < 0.0f || state->wander_radius > 32767.0f
        || state->wander_duration < 0.0f || state->wander_duration > 32767.0f
        || state->wander_duration_remaining < 0.0f || state->wander_wait < 0.0f)
        return 0;
    for (component = 0; component < 3; ++component)
        if (!isfinite(state->position[component]) || !isfinite(state->rotation[component])
            || !isfinite(state->travel_target[component])
            || !isfinite(state->wander_origin[component])
            || !isfinite(state->wander_target[component])) return 0;
    if (!isfinite(state->wander_radius) || !isfinite(state->wander_duration)
        || !isfinite(state->wander_duration_remaining) || !isfinite(state->wander_wait))
        return 0;
    for (i = 0; i < actor_instance_count; ++i) {
        actor_instance *actor = &actor_instances[i];
        if (actor->reference_number == state->reference_number
            && actor->content_file_index == state->content_file_index
            && object_id_equal(actor->object_id, state->id)) {
            memcpy(actor->position, state->position, sizeof(actor->position));
            memcpy(actor->rotation, state->rotation, sizeof(actor->rotation));
            memcpy(actor->travel_target, state->travel_target, sizeof(actor->travel_target));
            actor->traveling = state->traveling;
            actor->navigation_valid = 0;
            actor->disabled = state->disabled;
            actor->wandering = state->wandering;
            actor->wander_command_valid = state->wander_command_valid;
            actor->wander_target_active = state->wander_target_active;
            actor->wander_indefinite = state->wander_indefinite;
            actor->wander_time = state->wander_time;
            memcpy(actor->wander_origin, state->wander_origin, sizeof(actor->wander_origin));
            memcpy(actor->wander_target, state->wander_target, sizeof(actor->wander_target));
            actor->wander_radius = state->wander_radius;
            actor->wander_duration = state->wander_duration;
            actor->wander_duration_remaining = state->wander_duration_remaining;
            actor->wander_wait = state->wander_wait;
            return 1;
        }
    }
    return 0;
}

int mwpsp_room_demo_actor_set_disabled(const char *actor_id, int disabled)
{
    uint32_t i;
    if (actor_id == NULL) return 0;
    for (i = 0; i < actor_instance_count; ++i) {
        if (object_id_equal(actor_instances[i].object_id, actor_id)) {
            actor_instances[i].disabled = disabled != 0;
            if (disabled) {
                actor_instances[i].traveling = 0;
                actor_instances[i].wandering = 0;
                actor_instances[i].wander_command_valid = 0;
                actor_instances[i].wander_target_active = 0;
            }
            return 1;
        }
    }
    return 0;
}

int mwpsp_room_demo_actor_get_disabled(const char *actor_id, int *disabled)
{
    uint32_t i;
    if (actor_id == NULL || disabled == NULL) return 0;
    for (i = 0; i < actor_instance_count; ++i) {
        if (object_id_equal(actor_instances[i].object_id, actor_id)) {
            *disabled = actor_instances[i].disabled;
            return 1;
        }
    }
    return 0;
}

int mwpsp_room_demo_actor_set_disabled_by_reference(
    uint32_t content_file_index, uint32_t reference_number, int disabled)
{
    uint32_t i;
    for (i = 0; i < actor_instance_count; ++i) {
        actor_instance *actor = &actor_instances[i];
        if (actor->reference_number != reference_number
            || actor->content_file_index != content_file_index) continue;
        actor->disabled = disabled != 0;
        if (disabled) {
            actor->traveling = 0;
            actor->wandering = 0;
            actor->wander_command_valid = 0;
            actor->wander_target_active = 0;
        }
        return 1;
    }
    return 0;
}

int mwpsp_room_demo_actor_get_disabled_by_reference(
    uint32_t content_file_index, uint32_t reference_number, int *disabled)
{
    uint32_t i;
    if (disabled == NULL) return 0;
    for (i = 0; i < actor_instance_count; ++i) {
        if (actor_instances[i].reference_number == reference_number
            && actor_instances[i].content_file_index == content_file_index) {
            *disabled = actor_instances[i].disabled;
            return 1;
        }
    }
    return 0;
}

int mwpsp_room_demo_has_collision(void)
{
    return collision_grid_loaded;
}

unsigned int mwpsp_room_demo_texture_count(void)
{
    return texture_count;
}

unsigned int mwpsp_room_demo_texture_failure_count(void)
{
    return texture_failure_count;
}

unsigned int mwpsp_room_demo_texture_failure_reason(void)
{
    return texture_failure_reason;
}

unsigned int mwpsp_room_demo_pms_failure_reason(void)
{
    return pms_failure_reason;
}

const char *mwpsp_room_demo_texture_failure_path(void)
{
    return texture_failure_path;
}

typedef struct hud_vertex {
    uint16_t u, v;
    int16_t x, y, z;
} hud_vertex;

static void init_hud_atlas(void)
{
    static int ready;
    unsigned int glyph, x, y;

    if (ready) return;
    for (glyph = 0; glyph < 256; ++glyph) {
        unsigned int left = (glyph % 16) * HUD_GLYPH_SIZE;
        unsigned int top = (glyph / 16) * HUD_GLYPH_SIZE;
        for (y = 0; y < HUD_GLYPH_SIZE; ++y) {
            for (x = 0; x < HUD_GLYPH_SIZE; ++x) {
                hud_atlas[top + y][left + x] = msx[glyph][y] & (0x80u >> x)
                    ? 0xffff : 0xf112;
            }
        }
    }
    sceKernelDcacheWritebackRange(hud_atlas, sizeof(hud_atlas));
    ready = 1;
}

static void hud_next_cell(unsigned char glyph, int *column, int *row)
{
    if (glyph == '\n' || *column == HUD_COLUMNS) {
        *column = 0;
        ++*row;
    }
}

static void draw_hud_text(const char *text, int row, uint32_t color)
{
    hud_vertex *vertices;
    size_t count = 0;
    int column = 0;
    const unsigned char *glyph = (const unsigned char *)text;

    if (*glyph == 0) return;
    vertices = sceGuGetMemory((int)(strlen(text) * 2 * sizeof(*vertices)));
    for (; *glyph != 0; ++glyph) {
        int u = (*glyph % 16) * HUD_GLYPH_SIZE;
        int v = (*glyph / 16) * HUD_GLYPH_SIZE;
        int x, y;

        hud_next_cell(*glyph, &column, &row);
        if (row >= HUD_ROWS) break;
        if (*glyph == '\n') continue;
        x = column++ * HUD_GLYPH_SIZE;
        y = row * HUD_GLYPH_SIZE;
        vertices[count++] = (hud_vertex){ u, v, x, y, 0 };
        vertices[count++] = (hud_vertex){ u + HUD_GLYPH_SIZE, v + HUD_GLYPH_SIZE,
                                         x + HUD_GLYPH_SIZE, y + HUD_GLYPH_SIZE, 0 };
    }
    if (count != 0) {
        sceGuColor(color);
        sceGuDrawArray(GU_SPRITES,
            GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
            (int)count, NULL, vertices);
    }
}

static int load_ui_font_table(void)
{
    static unsigned char data[MW_UIF_SIZE];
    char path[256];
    FILE *file;
    size_t bytes;
    if (ui_table_status != 0) return ui_table_status > 0;
    ui_table_status = -1;
    if (snprintf(path, sizeof(path), "%s%s", PSP_TEXTURE_ROOT, UI_FONT_TABLE)
        >= (int)sizeof(path))
        return 0;
    file = fopen(path, "rb");
    if (file == NULL) return 0;
    bytes = fread(data, 1, sizeof(data), file);
    fclose(file);
    if (mw_ui_font_parse(&ui_font, data, bytes) != MW_UI_OK) return 0;
    ui_table_status = 1;
    return 1;
}

static unsigned int ui_font_present_glyphs(void)
{
    unsigned int slot, count = 0;
    for (slot = 0; slot < MW_UIF_SLOT_COUNT; ++slot)
        if (ui_font.glyphs[slot].advance > 0.0f) count++;
    return count;
}

static void log_ui_font_status(const char *state)
{
    FILE *log_file = fopen("ms0:/PSP/GAME/MorrowindPSP/data/ui-font.log", "wb");
    if (log_file == NULL) return;
    fprintf(log_file, "ui_font=%s\nglyphs_present=%u\nline=%.1f\n", state,
            ui_font_present_glyphs(), ui_font.line_height);
    fclose(log_file);
}

/* The font atlas is cached with the cell textures, so it reloads after each cell
   change resets that cache. A failed load is not retried every frame. */
static int ui_font_ready(void)
{
    if (!load_ui_font_table()) {
        if (ui_table_status < 0) {
            ui_table_status = -2;
            log_ui_font_status("missing-table");
        }
        return 0;
    }
    if (ui_texture_index < 0) {
        if (ui_font_failed) return 0;
        ui_texture_index = load_texture(UI_FONT_TEXTURE);
        if (ui_texture_index < 0) {
            ui_font_failed = 1;
            log_ui_font_status("texture-failed");
            return 0;
        }
        log_ui_font_status("ready");
    }
    return 1;
}

static void draw_ui_line(const char *text, unsigned int length, float x, float y,
                         uint32_t color)
{
    hud_vertex *vertices;
    unsigned int i, count = 0;
    float pen = x;
    if (length == 0) return;
    vertices = sceGuGetMemory((int)(length * 2u * sizeof(*vertices)));
    for (i = 0; i < length; ++i) {
        const mw_ui_glyph *glyph = mw_ui_font_glyph(&ui_font, (unsigned char)text[i]);
        if (glyph == NULL) continue;
        if (glyph->w != 0 && glyph->h != 0) {
            int left = (int)(pen + glyph->bearing + 0.5f);
            int top = (int)(y + glyph->baseline + 0.5f);
            vertices[count++] = (hud_vertex){ glyph->x, glyph->y, left, top, 0 };
            vertices[count++] = (hud_vertex){ glyph->x + glyph->w, glyph->y + glyph->h,
                                              left + glyph->w, top + glyph->h, 0 };
        }
        pen += glyph->advance;
    }
    if (count == 0) return;
    sceGuColor(color);
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
                   (int)count, NULL, vertices);
}

/* Text is wrapped by pixel width and drawn bottom-up, as the debug grid was. Lines
   that would fall above the screen are dropped. */
static void draw_ui_block(const char *text, uint32_t color)
{
    unsigned int starts[UI_TEXT_LINE_LIMIT], lengths[UI_TEXT_LINE_LIMIT];
    unsigned int count, line;
    float top;
    count = mw_ui_font_wrap(&ui_font, text, (float)(SCREEN_WIDTH - 2 * UI_TEXT_MARGIN),
                            starts, lengths, UI_TEXT_LINE_LIMIT);
    top = (float)SCREEN_HEIGHT - UI_TEXT_MARGIN - 56.0f
        - count * ui_font.line_height;
    for (line = 0; line < count; ++line) {
        float y = top + line * ui_font.line_height;
        if (y + ui_font.line_height < 0.0f) continue;
        draw_ui_line(text + starts[line], lengths[line], UI_TEXT_MARGIN, y, color);
    }
}

static float ui_line_width(const char *text)
{
    float width = 0.0f;
    if (text == NULL) return 0.0f;
    while (*text != '\0') {
        width += mw_ui_font_advance(&ui_font, (unsigned char)*text);
        ++text;
    }
    return width;
}

static void draw_title_sprite(int texture_index, float x, float y, float width,
                              float height, uint16_t source_height);

static void begin_ui_text(void)
{
    const loaded_texture *texture = &texture_cache[ui_texture_index];
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(texture->format, 0, 0, GU_FALSE);
    sceGuTexImage(0, texture->width, texture->height, texture->width, texture->pixels);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
}

typedef struct hud_color_vertex {
    uint32_t color;
    int16_t x, y, z;
} hud_color_vertex;

static void draw_hud_rect(int x, int y, int width, int height, uint32_t color)
{
    hud_color_vertex *vertices;
    if (width <= 0 || height <= 0) return;
    vertices = sceGuGetMemory(2 * sizeof(*vertices));
    vertices[0] = (hud_color_vertex){ color, (int16_t)x, (int16_t)y, 0 };
    vertices[1] = (hud_color_vertex){ color, (int16_t)(x + width),
                                     (int16_t)(y + height), 0 };
    sceGuDrawArray(GU_SPRITES,
        GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, vertices);
}

static float hud_stat_fraction(int32_t value, int32_t maximum)
{
    if (maximum <= 0 || value <= 0) return 0.0f;
    if (value >= maximum) return 1.0f;
    return (float)value / (float)maximum;
}

static void draw_hud_frames(void)
{
    static const int bar_y[3] = {
        SCREEN_HEIGHT - 53, SCREEN_HEIGHT - 38, SCREEN_HEIGHT - 23
    };
    static const char *const parts[8] = {
        "ui/menu_thin_border_top_left_corner.ptx",
        "ui/menu_thin_border_top.ptx",
        "ui/menu_thin_border_top_right_corner.ptx",
        "ui/menu_thin_border_left.ptx",
        "ui/menu_thin_border_right.ptx",
        "ui/menu_thin_border_bottom_left_corner.ptx",
        "ui/menu_thin_border_bottom.ptx",
        "ui/menu_thin_border_bottom_right_corner.ptx"
    };
    for (unsigned int i = 0; i < 8; ++i) {
        if (hud_frame_texture_indices[i] == -2) {
            hud_frame_texture_indices[i] = load_texture(parts[i]);
            if (hud_frame_texture_indices[i] < 0)
                hud_frame_texture_indices[i] = -3;
        }
    }
    for (unsigned int i = 0; i < 8; ++i) {
        const int texture = hud_frame_texture_indices[i];
        if (texture < 0) continue;
        const loaded_texture *art = &texture_cache[texture];
        hud_vertex *vertices = sceGuGetMemory(6 * sizeof(*vertices));
        for (unsigned int bar = 0; bar < 3; ++bar) {
            int offset_x, offset_y, width, height;
            switch (i) {
            case 0: offset_x = 0; offset_y = 0; width = 2; height = 2; break;
            case 1: offset_x = 2; offset_y = 0; width = 61; height = 2; break;
            case 2: offset_x = 63; offset_y = 0; width = 2; height = 2; break;
            case 3: offset_x = 0; offset_y = 2; width = 2; height = 8; break;
            case 4: offset_x = 63; offset_y = 2; width = 2; height = 8; break;
            case 5: offset_x = 0; offset_y = 10; width = 2; height = 2; break;
            case 6: offset_x = 2; offset_y = 10; width = 61; height = 2; break;
            default: offset_x = 63; offset_y = 10; width = 2; height = 2; break;
            }
            const int left = 12 + offset_x;
            const int top = bar_y[bar] + offset_y;
            vertices[bar * 2] = (hud_vertex){0, 0, left, top, 0};
            vertices[bar * 2 + 1] = (hud_vertex){(uint16_t)width,
                (uint16_t)height,
                left + width, top + height, 0};
        }
        sceGuEnable(GU_TEXTURE_2D);
        sceGuTexMode(art->format, 0, 0, GU_FALSE);
        sceGuTexScale(1.0f, 1.0f);
        sceGuTexOffset(0.0f, 0.0f);
        sceGuTexImage(0, art->width, art->height, art->width, art->pixels);
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
        sceGuTexFilter(GU_LINEAR, GU_LINEAR);
        sceGuTexWrap(GU_REPEAT, GU_REPEAT);
        sceGuColor(0xffffffffu);
        sceGuDrawArray(GU_SPRITES,
            GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
            6, NULL, vertices);
    }
}

static void draw_hud_bar(int y, int32_t value, int32_t maximum, uint32_t color)
{
    const int left = 12;
    const int top = y;
    const int width = 65;
    const int fill_width = (int)(60.0f * hud_stat_fraction(value, maximum) + 0.5f);
    sceGuDisable(GU_TEXTURE_2D);
    draw_hud_rect(left + 2, top + 2, width - 4, 8, 0xff090909u);
    if (fill_width > 0) {
        if (hud_bar_texture_index == -2) {
            hud_bar_texture_index = load_texture("ui/menu_bar_gray.ptx");
            if (hud_bar_texture_index < 0) hud_bar_texture_index = -3;
        }
        if (hud_bar_texture_index >= 0) {
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
            sceGuTexFilter(GU_LINEAR, GU_LINEAR);
            sceGuTexWrap(GU_REPEAT, GU_CLAMP);
            sceGuColor(color);
            draw_title_sprite(hud_bar_texture_index, left + 2, top + 2,
                fill_width, 8, 0);
            sceGuColor(0xffffffffu);
        } else {
            sceGuDisable(GU_TEXTURE_2D);
            draw_hud_rect(left + 2, top + 2, fill_width, 8, color);
        }
    }
}


static void draw_weapon_spell_boxes(void)
{
    mw_hud_weapon_spell_layout layout;
    char label[220];
    mw_hud_calculate_weapon_spell_layout(&layout, SCREEN_WIDTH, SCREEN_HEIGHT);
    sceGuDisable(GU_TEXTURE_2D);
    draw_hud_rect((int)layout.weapon_box.x, (int)layout.weapon_box.y,
                  (int)layout.weapon_box.width, (int)layout.weapon_box.height,
                  0xff101010u);
    draw_hud_rect((int)layout.spell_box.x, (int)layout.spell_box.y,
                  (int)layout.spell_box.width, (int)layout.spell_box.height,
                  0xff101010u);
    draw_hud_rect((int)layout.weapon_box.x, (int)layout.weapon_box.y,
                  (int)layout.weapon_box.width, 1, 0xffffffffu);
    draw_hud_rect((int)layout.spell_box.x, (int)layout.spell_box.y,
                  (int)layout.spell_box.width, 1, 0xffffffffu);
    if (!ui_font_ready()) return;
    snprintf(label, sizeof(label), "W: %.40s   S: %.40s",
             hud_weapon_name[0] ? hud_weapon_name : "none",
             hud_spell_name[0] ? hud_spell_name : "none");
    begin_ui_text();
    draw_ui_line(label, (unsigned int)strlen(label), layout.name_box.x,
                 layout.name_box.y, 0xffffffffu);
    sceGuDisable(GU_BLEND);
}

static void draw_hud(void)
{
    int column = 0, row = 0;
    const unsigned char *glyph;

    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuDisable(GU_ALPHA_TEST);
    if (hud_hms_visible) {
        /* OpenMW's default FontColor_color_{health,magic,fatigue} values. */
        draw_hud_bar(SCREEN_HEIGHT - 53, hud_stats[0], hud_stats[1],
                     PSP_GU_RGBA(hud_colors[0], hud_colors[1], hud_colors[2], 255));
        draw_hud_bar(SCREEN_HEIGHT - 38, hud_stats[2], hud_stats[3],
                     PSP_GU_RGBA(hud_colors[3], hud_colors[4], hud_colors[5], 255));
        draw_hud_bar(SCREEN_HEIGHT - 23, hud_stats[4], hud_stats[5],
                     PSP_GU_RGBA(hud_colors[6], hud_colors[7], hud_colors[8], 255));
        draw_hud_frames();
    }
    draw_weapon_spell_boxes();
    if (hud_crosshair_visible) {
        if (hud_crosshair_texture_index == -2) {
            hud_crosshair_texture_index = load_texture("ui/target.ptx");
            if (hud_crosshair_texture_index < 0)
                hud_crosshair_texture_index = -3;
        }
        if (hud_crosshair_texture_index >= 0) {
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
            sceGuTexFilter(GU_LINEAR, GU_LINEAR);
            sceGuTexWrap(GU_CLAMP, GU_CLAMP);
            sceGuColor(0xffffffffu);
            draw_title_sprite(hud_crosshair_texture_index,
                (SCREEN_WIDTH - 27) / 2, (SCREEN_HEIGHT - 27) / 2,
                27, 27, 0);
        }
    }
    sceGuDisable(GU_TEXTURE_2D);
    if (hud_text[0] != '\0') {
        if (ui_font_ready()) {
            begin_ui_text();
            draw_ui_block(hud_text, 0xffffffffu);
            sceGuDisable(GU_BLEND);
        } else {
            init_hud_atlas();
            for (glyph = (const unsigned char *)hud_text; *glyph != 0; ++glyph) {
                hud_next_cell(*glyph, &column, &row);
                if (*glyph != '\n') ++column;
            }
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexMode(GU_PSM_4444, 0, 0, GU_FALSE);
            sceGuTexImage(0, HUD_ATLAS_SIZE, HUD_ATLAS_SIZE, HUD_ATLAS_SIZE,
                          hud_atlas);
            sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB);
            sceGuTexFilter(GU_NEAREST, GU_NEAREST);
            sceGuTexWrap(GU_CLAMP, GU_CLAMP);
            draw_hud_text(hud_text, row >= HUD_ROWS - 2 ? 2
                : HUD_ROWS - 2 - row, 0xffffffffu);
        }
    }
    if (mw_cell_name_visible(&cell_name_notice) && ui_font_ready()) {
        const char *cell = mw_cell_name_text(&cell_name_notice);
        unsigned int length = (unsigned int)strlen(cell);
        float width = ui_line_width(cell);
        begin_ui_text();
        draw_ui_line(cell, length, (SCREEN_WIDTH - width) * 0.5f, 8.0f,
                     0xffffffffu);
        sceGuDisable(GU_BLEND);
    }
    sceGuColor(0xffffffff);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_DEPTH_TEST);
}

/* The GE can reject a whole primitive if one projected coordinate leaves its
 * 0..4095 range. These guard planes lie well outside the displayed viewport
 * but inside that range: at a depth of 1, eight units project to 1614 pixels
 * from the GE viewport center (2048). Depth clipping alone cannot fix this. */
#define GE_GUARD_SLOPE 8.0f
#define DRAW_VERTEX_TYPE (GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D)
#define CLIP_INDEX_CAPACITY 1536u
#define CLIP_VERTEX_CAPACITY 384u

static void make_guard_planes(mw_clip_plane *planes, const ScePspFVector3 *eye,
                              const ScePspFVector3 *forward, const ScePspFVector3 *right,
                              const ScePspFVector3 *up)
{
    const ScePspFVector3 axes[4] = {
        *right, {-right->x, -right->y, -right->z},
        *up, {-up->x, -up->y, -up->z}
    };
    planes[0] = (mw_clip_plane){forward->x, forward->y, forward->z,
        -(forward->x * eye->x + forward->y * eye->y + forward->z * eye->z)
        - (CAMERA_NEAR + 0.01f)};
    for (unsigned int i = 0; i < 4; ++i) {
        mw_clip_plane *p = &planes[i + 1];
        p->x = GE_GUARD_SLOPE * forward->x + axes[i].x;
        p->y = GE_GUARD_SLOPE * forward->y + axes[i].y;
        p->z = GE_GUARD_SLOPE * forward->z + axes[i].z;
        p->offset = -(p->x * eye->x + p->y * eye->y + p->z * eye->z);
    }
}

static void guard_planes_to_model(mw_clip_plane *local, const mw_clip_plane *world,
                                  float x, float y, float z, float sine, float cosine,
                                  float scale)
{
    for (unsigned int i = 0; i < MW_CLIP_PLANES; ++i) {
        const mw_clip_plane *p = &world[i];
        local[i] = (mw_clip_plane){
            (p->x * cosine - p->z * sine) * scale,
            p->y * scale,
            (p->x * sine + p->z * cosine) * scale,
            mw_clip_distance(p, x, y, z)
        };
    }
}

static void reserve_draw_list(size_t bytes)
{
    /* Leave room for material state, GUM matrices, the HUD and list termination.
     * Each flushed list completes before its temporary geometry is reused. */
    if ((size_t)sceGuCheckList() + bytes > GU_LIST_SIZE - 16384u) {
        sceGuFinish();
        sceGuSync(GU_SYNC_FINISH, GU_SYNC_WAIT);
        sceGuStart(GU_DIRECT, display_list);
    }
}

static void draw_mesh_triangles(const room_vertex *vertices, const uint16_t *indices,
                                unsigned int count)
{
    while (count != 0) {
        /* GE PRIM has a 16-bit element count. Keep triangle boundaries intact. */
        unsigned int part = count > 65535u ? 65535u : count;
        sceGumDrawArray(GU_TRIANGLES, DRAW_VERTEX_TYPE | (indices ? GU_INDEX_16BIT : 0),
                        (int)part, indices, vertices);
        last_render_profile.draw_calls++;
        last_render_profile.triangles += part / 3u;
        count -= part;
        if (indices) indices += part;
        else vertices += part;
    }
}

static void draw_clipped_run(const room_vertex *vertices, const uint16_t *indices,
                             unsigned int count)
{
    if (count == 0) return;
    size_t size = count * (indices ? sizeof(*indices) : sizeof(*vertices));
    reserve_draw_list(size);
    void *list_data = sceGuGetMemory((int)size);
    memcpy(list_data, indices ? (const void *)indices : vertices, size);
    draw_mesh_triangles(indices ? vertices : list_data, indices ? list_data : NULL, count);
}

static void draw_mesh_batch(const loaded_mesh *mesh, const mesh_batch *batch,
                            const mw_clip_plane *planes)
{
    const room_vertex *vertices = mesh->vertices + batch->first_vertex;
    const uint16_t *indices = mesh->indices + batch->first_index;
    unsigned int mask = 0;
    for (unsigned int i = 0; i < MW_CLIP_PLANES; ++i) {
        const mw_clip_plane *p = &planes[i];
        float center = mw_clip_distance(p, batch->center[0], batch->center[1], batch->center[2]);
        float extent = fabsf(p->x) * batch->half_extent[0]
            + fabsf(p->y) * batch->half_extent[1] + fabsf(p->z) * batch->half_extent[2];
        if (center + extent < -0.01f) return;
        if (center - extent < 0.01f) mask |= 1u << i;
    }
    if (!mask) {
        reserve_draw_list(0);
        draw_mesh_triangles(vertices, indices, batch->index_count);
        return;
    }

    /* Indexed batches share vertices, so compute each outcode just once. */
    static uint8_t codes[65536];
    static uint16_t safe_indices[CLIP_INDEX_CAPACITY];
    static room_vertex clipped[CLIP_VERTEX_CAPACITY];
    const int blended = (batch->flags & 1u) != 0;
    unsigned int safe_count = 0, clipped_count = 0;
    for (unsigned int i = 0; i < batch->vertex_count; ++i)
        codes[i] = (uint8_t)mw_clip_outcode(planes, &vertices[i], mask);
    for (unsigned int i = 0; i < batch->index_count; i += 3) {
        unsigned int a = indices[i], b = indices[i + 1], c = indices[i + 2];
        unsigned int crossed = codes[a] | codes[b] | codes[c];
        if (!crossed) {
            if (blended && clipped_count) {
                draw_clipped_run(clipped, NULL, clipped_count);
                clipped_count = 0;
            }
            if (safe_count == CLIP_INDEX_CAPACITY) {
                draw_clipped_run(vertices, safe_indices, safe_count);
                safe_count = 0;
            }
            safe_indices[safe_count++] = (uint16_t)a;
            safe_indices[safe_count++] = (uint16_t)b;
            safe_indices[safe_count++] = (uint16_t)c;
        } else if (!(codes[a] & codes[b] & codes[c])) {
            room_vertex polygon[MW_CLIP_MAX_VERTICES];
            unsigned int count = mw_clip_triangle(planes, crossed, &vertices[a],
                                                  &vertices[b], &vertices[c], polygon);
            if (count == 0) continue;
            if (blended && safe_count) {
                draw_clipped_run(vertices, safe_indices, safe_count);
                safe_count = 0;
            }
            if (clipped_count + (count - 2) * 3 > CLIP_VERTEX_CAPACITY) {
                draw_clipped_run(clipped, NULL, clipped_count);
                clipped_count = 0;
            }
            for (unsigned int j = 1; j + 1 < count; ++j) {
                clipped[clipped_count++] = polygon[0];
                clipped[clipped_count++] = polygon[j];
                clipped[clipped_count++] = polygon[j + 1];
            }
        }
    }
    draw_clipped_run(vertices, safe_indices, safe_count);
    draw_clipped_run(clipped, NULL, clipped_count);
}

static void static_nif_rotation(const static_nif_instance *instance, float r[9])
{
    const float ax = -instance->rotation[0];
    const float az = instance->rotation[1];
    const float ay = -instance->rotation[2];
    const float cx = cosf(ax), sx = sinf(ax);
    const float cz = cosf(az), sz = sinf(az);
    const float cy = cosf(ay), sy = sinf(ay);
    const float rx[9] = { 1, 0, 0, 0, cx, -sx, 0, sx, cx };
    const float rz[9] = { cz, -sz, 0, sz, cz, 0, 0, 0, 1 };
    const float ry[9] = { cy, 0, sy, 0, 1, 0, -sy, 0, cy };
    float first[9] = {0};
    for (unsigned int row = 0; row < 3; ++row)
        for (unsigned int column = 0; column < 3; ++column)
            for (unsigned int inner = 0; inner < 3; ++inner)
                first[row * 3 + column] += rx[row * 3 + inner]
                    * rz[inner * 3 + column];
    memset(r, 0, 9 * sizeof(*r));
    for (unsigned int row = 0; row < 3; ++row)
        for (unsigned int column = 0; column < 3; ++column)
            for (unsigned int inner = 0; inner < 3; ++inner)
                r[row * 3 + column] += first[row * 3 + inner]
                    * ry[inner * 3 + column];
}

static int load_static_nif_collision(static_nif_model *model)
{
    mw_openmw_nif_file nif = {0};
    mw_openmw_nif_collision_info info = {0};
    char source_path[512];
    size_t float_count;
    int success = 0;
    if (model->collision_status != 0) return model->collision_status == 1;
    model->collision_status = 2;
    if (snprintf(source_path, sizeof(source_path), "%svfs/%s",
            PSP_TEXTURE_ROOT, model->relative_path) >= (int)sizeof(source_path)
        || mw_openmw_nif_open_file(source_path, MW_OPENMW_NIF_ENCODING_1252,
                &nif) != MW_OPENMW_NIF_OK) return 0;
    if (mw_openmw_nif_get_collision_info(&nif, &info) != MW_OPENMW_NIF_OK
        || info.triangle_count == 0
        || info.triangle_count > STATIC_NIF_COLLISION_APPEND_TRIANGLE_LIMIT
        || info.triangle_count > SIZE_MAX / 9u) goto done;
    float_count = (size_t)info.triangle_count * 9u;
    if (static_nif_collision_float_count > STATIC_NIF_COLLISION_FLOAT_BUDGET
        || float_count > STATIC_NIF_COLLISION_FLOAT_BUDGET
            - static_nif_collision_float_count) goto done;
    model->collision_triangles = (float *)malloc(float_count * sizeof(float));
    if (model->collision_triangles == NULL) goto done;
    if (mw_openmw_nif_copy_collision_triangles(&nif,
            model->collision_triangles, float_count) != MW_OPENMW_NIF_OK) {
        free(model->collision_triangles);
        model->collision_triangles = NULL;
        goto done;
    }
    model->collision_triangle_count = info.triangle_count;
    static_nif_collision_float_count += (uint32_t)float_count;
    model->collision_status = 1;
    success = 1;
done:
    mw_openmw_nif_close_file(&nif);
    return success;
}

static int instance_collision_needs_rebuild(const static_nif_instance *instance)
{
    if (!instance->visible || instance->model_index >= static_nif_model_count)
        return 0;
    if (!instance->collision_from_package) return 1;
    if (instance->collision_stale) return 1;
    if (fabsf(instance->scale - instance->source_scale) > 1e-4f) return 1;
    for (unsigned int axis = 0; axis < 3; ++axis)
        if (fabsf(instance->position[axis] - instance->source_position[axis]) > 1e-4f
            || fabsf(instance->rotation[axis] - instance->source_rotation[axis]) > 1e-4f)
            return 1;
    return 0;
}

static void append_native_cell_collision(void)
{
    mw_collision_triangle *world_triangles;
    uint32_t triangle_count = 0;
    uint32_t output_triangle = 0;
    if (!collision_grid_loaded || !static_nif_scene_loaded
        || !static_nif_scene_has_reference_package) return;

    for (uint32_t i = 0; i < static_nif_instance_count; ++i) {
        static_nif_instance *instance = &static_nif_instances[i];
        static_nif_model *model;
        if (!instance_collision_needs_rebuild(instance)) continue;
        if (instance->collision_from_package
            && !collision_grid.has_owner_identity) continue;
        model = &static_nif_models[instance->model_index];
        if (!load_static_nif_collision(model)) continue;
        if (model->collision_triangle_count
            > STATIC_NIF_COLLISION_APPEND_TRIANGLE_LIMIT - triangle_count)
            return;
        triangle_count += model->collision_triangle_count;
    }
    if (triangle_count == 0) return;
    world_triangles = (mw_collision_triangle *)malloc(
        (size_t)triangle_count * sizeof(*world_triangles));
    if (world_triangles == NULL) return;

    for (uint32_t i = 0; i < static_nif_instance_count; ++i) {
        const static_nif_instance *instance = &static_nif_instances[i];
        const static_nif_model *model;
        float rotation[9];
        const float world_position[3] = {
            instance->position[0], instance->position[2], -instance->position[1]
        };
        if (!instance_collision_needs_rebuild(instance)) continue;
        if (instance->collision_from_package
            && !collision_grid.has_owner_identity) continue;
        model = &static_nif_models[instance->model_index];
        if (model->collision_status != 1) continue;
        static_nif_rotation(instance, rotation);
        for (uint32_t triangle = 0;
             triangle < model->collision_triangle_count; ++triangle) {
            mw_collision_triangle *target = &world_triangles[output_triangle++];
            const float *source = model->collision_triangles + triangle * 9u;
            target->owner_identity = mw_ray_pick_reference_id(
                instance->content_file_index, instance->reference_number);
            for (unsigned int vertex = 0; vertex < 3; ++vertex) {
                const float source_x = source[vertex * 3u] * instance->scale;
                const float source_y = source[vertex * 3u + 1u] * instance->scale;
                const float source_z = source[vertex * 3u + 2u] * instance->scale;
                const float local[3] = {source_x, source_z, -source_y};
                float *destination = target->position + vertex * 3u;
                destination[0] = world_position[0]
                    + rotation[0] * local[0] + rotation[1] * local[1]
                    + rotation[2] * local[2];
                destination[1] = world_position[1]
                    + rotation[3] * local[0] + rotation[4] * local[1]
                    + rotation[5] * local[2];
                destination[2] = world_position[2]
                    + rotation[6] * local[0] + rotation[7] * local[1]
                    + rotation[8] * local[2];
            }
        }
    }
    if (output_triangle == triangle_count)
        (void)mw_collision_grid_append_triangles(&collision_grid,
            world_triangles, output_triangle);
    free(world_triangles);
}

static int ray_pick_loaded_mesh(const loaded_mesh *mesh, const float origin[3],
                                const float direction[3], float max_distance,
                                float *hit_distance)
{
    float nearest = max_distance;
    int found = 0;
    if (mesh == NULL || !mesh->has_bounds
        || !mw_ray_pick_aabb(origin, direction, mesh->bounds_min,
                            mesh->bounds_max, max_distance, NULL)) return 0;
    for (uint16_t batch_index = 0; batch_index < mesh->batch_count; ++batch_index) {
        const mesh_batch *batch = &mesh->batches[batch_index];
        float batch_min[3], batch_max[3];
        uint32_t end = batch->first_index + batch->index_count;
        for (unsigned int axis = 0; axis < 3; ++axis) {
            batch_min[axis] = batch->center[axis] - batch->half_extent[axis];
            batch_max[axis] = batch->center[axis] + batch->half_extent[axis];
        }
        if (!mw_ray_pick_aabb(origin, direction, batch_min, batch_max,
                              nearest, NULL)) continue;
        for (uint32_t index = batch->first_index; index + 2u < end; index += 3u) {
            uint16_t ia = mesh->indices[index];
            uint16_t ib = mesh->indices[index + 1u];
            uint16_t ic = mesh->indices[index + 2u];
            const room_vertex *va, *vb, *vc;
            float a[3], b[3], c[3], distance;
            if (ia >= batch->vertex_count || ib >= batch->vertex_count
                || ic >= batch->vertex_count
                || batch->first_vertex + ic >= mesh->vertex_count) continue;
            va = &mesh->vertices[batch->first_vertex + ia];
            vb = &mesh->vertices[batch->first_vertex + ib];
            vc = &mesh->vertices[batch->first_vertex + ic];
            a[0] = va->x; a[1] = va->y; a[2] = va->z;
            b[0] = vb->x; b[1] = vb->y; b[2] = vb->z;
            c[0] = vc->x; c[1] = vc->y; c[2] = vc->z;
            if (mw_ray_pick_triangle(origin, direction, a, b, c,
                                     nearest, &distance)) {
                nearest = distance;
                found = 1;
            }
        }
    }
    if (found && hit_distance != NULL) *hit_distance = nearest;
    return found;
}

int mwpsp_room_demo_static_reference_bounds(uint32_t content_file_index,
                                            uint32_t reference_number,
                                            float center[3], float *radius)
{
    for (uint32_t i = 0; i < static_nif_instance_count; ++i) {
        const static_nif_instance *instance = &static_nif_instances[i];
        if (!instance->visible || instance->content_file_index != content_file_index
            || instance->reference_number != reference_number
            || instance->model_index >= static_nif_model_count) continue;
        const loaded_mesh *mesh = &static_nif_models[instance->model_index].mesh;
        float rotation[9];
        float local_center[3];
        float half_x, half_y, half_z;
        if (!mesh->has_bounds) return 0;
        static_nif_rotation(instance, rotation);
        for (unsigned int axis = 0; axis < 3; ++axis)
            local_center[axis] = (mesh->bounds_min[axis]
                                  + mesh->bounds_max[axis]) * 0.5f;
        center[0] = instance->position[0] + instance->scale
            * (rotation[0] * local_center[0] + rotation[1] * local_center[1]
               + rotation[2] * local_center[2]);
        center[1] = instance->position[2] + instance->scale
            * (rotation[3] * local_center[0] + rotation[4] * local_center[1]
               + rotation[5] * local_center[2]);
        center[2] = -instance->position[1] - instance->scale
            * (rotation[6] * local_center[0] + rotation[7] * local_center[1]
               + rotation[8] * local_center[2]);
        half_x = (mesh->bounds_max[0] - mesh->bounds_min[0]) * 0.5f;
        half_y = (mesh->bounds_max[1] - mesh->bounds_min[1]) * 0.5f;
        half_z = (mesh->bounds_max[2] - mesh->bounds_min[2]) * 0.5f;
        *radius = instance->scale * sqrtf(half_x * half_x + half_y * half_y
                                          + half_z * half_z);
        return isfinite(*radius) && *radius > 0.0f;
    }
    return 0;
}

int mwpsp_room_demo_static_reference_ray_hit(uint32_t content_file_index,
                                             uint32_t reference_number,
                                             const float origin[3],
                                             const float direction[3],
                                             float max_distance,
                                             float *hit_distance)
{
    if (origin == NULL || direction == NULL || !isfinite(max_distance)
        || max_distance < 0.0f) return 0;
    for (uint32_t i = 0; i < static_nif_instance_count; ++i) {
        const static_nif_instance *instance = &static_nif_instances[i];
        const loaded_mesh *mesh;
        float rotation[9];
        float world_position[3];
        float local_origin[3], local_direction[3];
        if (!instance->visible || instance->content_file_index != content_file_index
            || instance->reference_number != reference_number
            || instance->model_index >= static_nif_model_count) continue;
        mesh = &static_nif_models[instance->model_index].mesh;
        if (!mesh->has_bounds) return 0;
        static_nif_rotation(instance, rotation);
        world_position[0] = instance->position[0];
        world_position[1] = instance->position[2];
        world_position[2] = -instance->position[1];
        for (unsigned int axis = 0; axis < 3; ++axis) {
            float delta[3];
            delta[0] = origin[0] - world_position[0];
            delta[1] = origin[1] - world_position[1];
            delta[2] = origin[2] - world_position[2];
            local_origin[axis] = (rotation[axis] * delta[0]
                + rotation[3 + axis] * delta[1]
                + rotation[6 + axis] * delta[2]) / instance->scale;
            local_direction[axis] = (rotation[axis] * direction[0]
                + rotation[3 + axis] * direction[1]
                + rotation[6 + axis] * direction[2]) / instance->scale;
        }
        return ray_pick_loaded_mesh(mesh, local_origin, local_direction,
                                    max_distance, hit_distance);
    }
    return 0;
}

int mwpsp_room_demo_actor_reference_ray_hit(uint32_t content_file_index,
                                            uint32_t reference_number,
                                            const float origin[3],
                                            const float direction[3],
                                            float max_distance,
                                            float *hit_distance)
{
    if (origin == NULL || direction == NULL || !isfinite(max_distance)
        || max_distance < 0.0f) return 0;
    for (uint32_t i = 0; i < actor_instance_count; ++i) {
        const actor_instance *actor = &actor_instances[i];
        float cosine, sine, local_origin[3], local_direction[3];
        if (actor->disabled || actor->mesh_index < 0
            || actor->content_file_index != content_file_index
            || actor->reference_number != reference_number
            || (uint32_t)actor->mesh_index >= actor_mesh_count
            || !isfinite(actor->scale) || actor->scale <= 0.0f) continue;
        cosine = cosf(-actor->rotation[2]);
        sine = sinf(-actor->rotation[2]);
        local_origin[0] = ((origin[0] - actor->position[0]) * cosine
                           - (origin[2] + actor->position[1]) * sine)
            / actor->scale;
        local_origin[1] = (origin[1] - actor->position[2]) / actor->scale;
        local_origin[2] = ((origin[0] - actor->position[0]) * sine
                           + (origin[2] + actor->position[1]) * cosine)
            / actor->scale;
        local_direction[0] = (direction[0] * cosine - direction[2] * sine)
            / actor->scale;
        local_direction[1] = direction[1] / actor->scale;
        local_direction[2] = (direction[0] * sine + direction[2] * cosine)
            / actor->scale;
        return ray_pick_loaded_mesh(&actor_meshes[actor->mesh_index].mesh,
            local_origin, local_direction, max_distance, hit_distance) ? 1 : -1;
    }
    return 0;
}

static int static_nif_lod_visible(const mesh_batch *batch,
                                  const static_nif_instance *instance,
                                  const float rotation[9],
                                  const float world_position[3])
{
    for (uint8_t i = 0; i < batch->lod_count; ++i) {
        const mw_openmw_nif_lod_range *range = &batch->lod_ranges[i];
        const float local_x = range->center[0] * instance->scale;
        const float local_y = range->center[1] * instance->scale;
        const float local_z = range->center[2] * instance->scale;
        const float center_x = world_position[0]
            + rotation[0] * local_x + rotation[1] * local_y
            + rotation[2] * local_z;
        const float center_y = world_position[1]
            + rotation[3] * local_x + rotation[4] * local_y
            + rotation[5] * local_z;
        const float center_z = world_position[2]
            + rotation[6] * local_x + rotation[7] * local_y
            + rotation[8] * local_z;
        const float dx = center_x - player_x;
        const float dy = center_y - player_y;
        const float dz = center_z - player_z;
        const float distance = sqrtf(dx * dx + dy * dy + dz * dz);
        if (!mw_openmw_nif_lod_range_contains(range, distance))
            return 0;
    }
    return 1;
}

static void sort_transparent_instances(float view_sin, float view_cos,
                                       float pitch_sin, float pitch_cos)
{
    static_nif_transparent_order_count = 0;
    for (uint32_t i = 0; i < static_nif_instance_count; ++i) {
        const static_nif_instance *instance = &static_nif_instances[i];
        if (!instance->visible || instance->model_index >= static_nif_model_count
            || !static_nif_models[instance->model_index].has_sorted_transparent_batches)
            continue;
        const float dx = instance->position[0] - player_x;
        const float dy = instance->position[2] - player_y;
        const float dz = -instance->position[1] - player_z;
        mw_depth_sort_entry *order = &static_nif_transparent_order[
            static_nif_transparent_order_count++];
        order->key = i;
        order->depth = dx * view_sin * pitch_cos
            + dy * pitch_sin + dz * view_cos * pitch_cos;
    }
    mw_depth_sort_back_to_front(static_nif_transparent_order,
                                static_nif_transparent_order_count);
}

static int sort_transparent_draws(float view_sin, float view_cos,
                                  float pitch_sin, float pitch_cos)
{
    static_nif_transparent_draw_order_count = 0;
    for (uint32_t reference_index = 0;
         reference_index < static_nif_instance_count; ++reference_index) {
        const static_nif_instance *instance =
            &static_nif_instances[reference_index];
        if (!instance->visible || instance->model_index >= static_nif_model_count)
            continue;
        const static_nif_model *model = &static_nif_models[instance->model_index];
        if (!model->has_sorted_transparent_batches) continue;
        float rotation[9];
        const float world_position[3] = {
            instance->position[0], instance->position[2], -instance->position[1]
        };
        static_nif_rotation(instance, rotation);
        for (uint32_t batch_index = 0; batch_index < model->mesh.batch_count;
             ++batch_index) {
            const mesh_batch *batch = &model->mesh.batches[batch_index];
            if ((batch->flags & (1u | PMS_FLAG_NO_SORT)) != 1u) continue;
            if (static_nif_transparent_draw_order_count
                >= STATIC_NIF_TRANSPARENT_DRAW_LIMIT) {
                static_nif_transparent_draw_order_valid = 0;
                return 0;
            }
            const float local_x = batch->center[0] * instance->scale;
            const float local_y = batch->center[1] * instance->scale;
            const float local_z = batch->center[2] * instance->scale;
            const float center_x = world_position[0]
                + rotation[0] * local_x + rotation[1] * local_y
                + rotation[2] * local_z;
            const float center_y = world_position[1]
                + rotation[3] * local_x + rotation[4] * local_y
                + rotation[5] * local_z;
            const float center_z = world_position[2]
                + rotation[6] * local_x + rotation[7] * local_y
                + rotation[8] * local_z;
            const float dx = center_x - player_x;
            const float dy = center_y - player_y;
            const float dz = center_z - player_z;
            mw_depth_sort_entry *order = &static_nif_transparent_draw_order[
                static_nif_transparent_draw_order_count++];
            order->key = (reference_index << 16) | batch_index;
            order->depth = dx * view_sin * pitch_cos
                + dy * pitch_sin + dz * view_cos * pitch_cos;
            if (!isfinite(order->depth)) order->depth = 0.0f;
        }
    }
    mw_depth_sort_back_to_front(static_nif_transparent_draw_order,
        static_nif_transparent_draw_order_count);
    static_nif_transparent_draw_order_valid = 1;
    return 1;
}

static void draw_static_nif_scene(const mw_clip_plane *world_planes,
                                  float view_sin, float view_cos,
                                  float pitch_sin, float pitch_cos)
{
    int current_texture = -2;
    int current_alpha_test = -1;
    int current_blend = -1;
    int current_clamp = -1;
    int current_cull = -1;
    int current_front_face = -1;
    int current_depth_mask = -1;
    int current_depth_compare = -1;
    int current_alpha_compare = -1;
    unsigned int current_alpha_reference = 0x10000u;
    if (!static_nif_scene_loaded) return;
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexScale(1.0f, 1.0f);
    static_nif_transparent_draw_order_valid = sort_transparent_draws(
        view_sin, view_cos, pitch_sin, pitch_cos);
    if (!static_nif_transparent_draw_order_valid)
        sort_transparent_instances(view_sin, view_cos, pitch_sin, pitch_cos);

    /* NoSorter batches stay in traversal order; sorted alpha batches follow
       OpenMW's back-to-front transparent-bin ordering. */
    for (unsigned int pass = 0; pass < 2; ++pass) {
        const uint32_t pass_count = pass == 0 ? static_nif_instance_count
            : static_nif_transparent_draw_order_valid
                ? static_nif_transparent_draw_order_count
                : static_nif_transparent_order_count;
        for (uint32_t order_index = 0; order_index < pass_count; ++order_index) {
            const uint32_t reference_index = pass == 0 ? order_index
                : static_nif_transparent_draw_order_valid
                    ? static_nif_transparent_draw_order[order_index].key >> 16
                    : static_nif_transparent_order[order_index].key;
            const static_nif_instance *instance =
                &static_nif_instances[reference_index];
            if (!instance->visible) continue;
            static_nif_model *model = &static_nif_models[instance->model_index];
            loaded_mesh *mesh = &model->mesh;
            const float world_position[3] = {
                instance->position[0], instance->position[2], -instance->position[1]
            };
            float rotation[9];
            mw_clip_plane local_planes[MW_CLIP_PLANES];
            int matrix_pushed = 0;
            static_nif_rotation(instance, rotation);
            for (unsigned int plane_index = 0; plane_index < MW_CLIP_PLANES;
                 ++plane_index) {
                const mw_clip_plane *source = &world_planes[plane_index];
                local_planes[plane_index].x = instance->scale
                    * (rotation[0] * source->x + rotation[3] * source->y
                       + rotation[6] * source->z);
                local_planes[plane_index].y = instance->scale
                    * (rotation[1] * source->x + rotation[4] * source->y
                       + rotation[7] * source->z);
                local_planes[plane_index].z = instance->scale
                    * (rotation[2] * source->x + rotation[5] * source->y
                       + rotation[8] * source->z);
                local_planes[plane_index].offset =
                    source->x * world_position[0]
                    + source->y * world_position[1]
                    + source->z * world_position[2] + source->offset;
            }
            const uint32_t first_batch = pass != 0
                    && static_nif_transparent_draw_order_valid
                ? static_nif_transparent_draw_order[order_index].key & 0xffffu : 0u;
            const uint32_t end_batch = pass != 0
                    && static_nif_transparent_draw_order_valid
                ? first_batch + 1u : mesh->batch_count;
            for (uint32_t batch_index = first_batch; batch_index < end_batch;
                 ++batch_index) {
                mesh_batch *batch = &mesh->batches[batch_index];
                const int blended = (batch->flags & 1u) != 0;
                const int sorted_alpha = blended
                    && (batch->flags & PMS_FLAG_NO_SORT) == 0;
                float local_x, local_y, local_z;
                float center_x, center_y, center_z;
                float dx, dy, dz, forward, side, vertical;
                float radius = batch->radius * instance->scale;
                if (batch->index_count == 0 || (pass == 0 && sorted_alpha)
                    || (pass != 0 && !sorted_alpha)) continue;
                if (!static_nif_lod_visible(batch, instance, rotation,
                                            world_position))
                    continue;
                local_x = batch->center[0] * instance->scale;
                local_y = batch->center[1] * instance->scale;
                local_z = batch->center[2] * instance->scale;
                center_x = world_position[0]
                    + rotation[0] * local_x + rotation[1] * local_y
                    + rotation[2] * local_z;
                center_y = world_position[1]
                    + rotation[3] * local_x + rotation[4] * local_y
                    + rotation[5] * local_z;
                center_z = world_position[2]
                    + rotation[6] * local_x + rotation[7] * local_y
                    + rotation[8] * local_z;
                dx = center_x - player_x;
                dy = center_y - player_y;
                dz = center_z - player_z;
                forward = dx * view_sin * pitch_cos + dy * pitch_sin
                    + dz * view_cos * pitch_cos;
                side = dx * view_cos - dz * view_sin;
                vertical = -dx * view_sin * pitch_sin + dy * pitch_cos
                    - dz * view_cos * pitch_sin;
                if (forward < -radius
                    || forward - radius > CELL_VIEW_DISTANCE
                    || fabsf(side) > fmaxf(forward, 0.0f) * FRUSTUM_HORIZONTAL_SLOPE
                        + radius * FRUSTUM_HORIZONTAL_RADIUS_SCALE + FRUSTUM_EDGE_GUARD
                    || fabsf(vertical) > fmaxf(forward, 0.0f) * FRUSTUM_VERTICAL_SLOPE
                        + radius * FRUSTUM_VERTICAL_RADIUS_SCALE + FRUSTUM_EDGE_GUARD)
                    continue;

                if (batch->texture_index == -2) {
                    const char *texture_path = model->texture_paths[batch_index];
                    batch->texture_index = texture_path[0] == '\0'
                        ? -1 : (int16_t)load_texture(texture_path);
                }

                if (batch->texture_index != current_texture) {
                    current_texture = batch->texture_index;
                    if (current_texture >= 0) {
                        sceGuEnable(GU_TEXTURE_2D);
                        bind_texture(&texture_cache[current_texture]);
                    } else {
                        sceGuDisable(GU_TEXTURE_2D);
                    }
                }
                if (current_texture >= 0) {
                    int clamp_flags = batch->flags
                        & (PMS_FLAG_CLAMP_S | PMS_FLAG_CLAMP_T);
                    if (current_clamp != clamp_flags) {
                        current_clamp = clamp_flags;
                        sceGuTexWrap((clamp_flags & PMS_FLAG_CLAMP_S)
                            ? GU_CLAMP : GU_REPEAT,
                            (clamp_flags & PMS_FLAG_CLAMP_T)
                            ? GU_CLAMP : GU_REPEAT);
                    }
                }
                if (current_alpha_test != ((batch->flags & 2u) != 0)) {
                    current_alpha_test = (batch->flags & 2u) != 0;
                    if (current_alpha_test) sceGuEnable(GU_ALPHA_TEST);
                    else sceGuDisable(GU_ALPHA_TEST);
                }
                if (current_alpha_test
                    && (current_alpha_reference != batch->alpha_reference
                        || current_alpha_compare != batch->alpha_compare)) {
                    current_alpha_reference = batch->alpha_reference;
                    current_alpha_compare = batch->alpha_compare;
                    sceGuAlphaFunc(current_alpha_compare, current_alpha_reference, 0xff);
                }
                set_native_batch_blend(batch, &current_blend);
                if (current_cull != ((batch->flags & PMS_FLAG_TWO_SIDED) == 0)) {
                    current_cull = (batch->flags & PMS_FLAG_TWO_SIDED) == 0;
                    if (current_cull) sceGuEnable(GU_CULL_FACE);
                    else sceGuDisable(GU_CULL_FACE);
                }
                if (current_front_face
                    != ((batch->flags & PMS_FLAG_FRONT_CLOCKWISE) != 0)) {
                    current_front_face = (batch->flags & PMS_FLAG_FRONT_CLOCKWISE) != 0;
                    sceGuFrontFace(current_front_face ? GU_CW : GU_CCW);
                }
                {
                    const int explicit_depth = batch->nif_depth_flags != 0;
                    const int depth_compare = explicit_depth
                        && !(batch->nif_depth_flags & 1u) ? GU_ALWAYS : GU_GREATER;
                    const int depth_mask = explicit_depth
                        ? !(batch->nif_depth_flags & 2u)
                        : blended && !current_alpha_test;
                    if (current_depth_compare != depth_compare) {
                        current_depth_compare = depth_compare;
                        sceGuDepthFunc(depth_compare);
                    }
                    if (current_depth_mask != depth_mask) {
                        current_depth_mask = depth_mask;
                        sceGuDepthMask(depth_mask ? GU_TRUE : GU_FALSE);
                    }
                }
                if (!matrix_pushed) {
                    sceGumPushMatrix();
                    sceGumTranslate(&((ScePspFVector3){world_position[0],
                        world_position[1], world_position[2]}));
                    sceGumRotateX(-instance->rotation[0]);
                    sceGumRotateZ(instance->rotation[1]);
                    sceGumRotateY(-instance->rotation[2]);
                    sceGumScale(&((ScePspFVector3){instance->scale,
                        instance->scale, instance->scale}));
                    matrix_pushed = 1;
                }
                draw_mesh_batch(mesh, batch, local_planes);
            }
            if (matrix_pushed) sceGumPopMatrix();
        }
    }
    if (current_depth_mask != 0) sceGuDepthMask(GU_FALSE);
    if (current_depth_compare != GU_GREATER) sceGuDepthFunc(GU_GREATER);
}

void mwpsp_room_demo_frame(float frame_seconds)
{
    uint32_t frame_time = sceKernelGetSystemTimeLow();
    uint32_t render_start = frame_time;
    uint32_t phase_start;
    mw_cell_name_advance(&cell_name_notice, frame_seconds);
    if (fps_window_start == 0) {
        fps_window_start = frame_time;
    } else {
        uint32_t elapsed = frame_time - fps_window_start;
        fps_window_frames++;
        if (elapsed >= 500000U) {
            displayed_fps = fps_window_frames * 1000000.0f / elapsed;
            fps_window_frames = 0;
            fps_window_start = frame_time;
        }
    }
    float view_sin = sinf(player_yaw);
    float view_cos = cosf(player_yaw);
    float pitch_sin = sinf(player_pitch);
    float pitch_cos = cosf(player_pitch);
    mw_clip_plane world_planes[MW_CLIP_PLANES];
    ScePspFVector3 eye = { player_x, player_y, player_z };
    ScePspFVector3 center = {
        player_x + view_sin * pitch_cos,
        player_y + pitch_sin,
        player_z + view_cos * pitch_cos
    };
    ScePspFVector3 up = { -view_sin * pitch_sin, pitch_cos,
                         -view_cos * pitch_sin };

    ScePspFVector3 forward = {view_sin * pitch_cos, pitch_sin, view_cos * pitch_cos};
    ScePspFVector3 right = {view_cos, 0.0f, -view_sin};
    make_guard_planes(world_planes, &eye, &forward, &right, &up);

    if (frame_seconds < 0.0f) frame_seconds = 0.0f;
    if (frame_seconds > 0.1f) frame_seconds = 0.1f;
    memset(&last_render_profile, 0, sizeof(last_render_profile));

    sceGuStart(GU_DIRECT, display_list);
    sceGuClearColor(0xff171b24);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(68.0f, (float)SCREEN_WIDTH / (float)SCREEN_HEIGHT,
                      CAMERA_NEAR, CELL_VIEW_DISTANCE);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&eye, &center, &up);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    update_actor_motion(frame_seconds);
    if (active_cell_mesh_path[0] != '\0')
        load_nearby_actor_meshes(active_cell_mesh_path);
    if (cell_mesh.vertices != NULL && !static_nif_scene_loaded) {
        uint16_t batch_index;
        uint16_t opaque_count = 0;
        uint16_t blended_count = 0;
        uint16_t ordered_count;
        const int use_openmw_land = land_mesh.vertices != NULL;
        int current_texture = -2;
        int current_alpha_test = -1;
        int current_blend = -1;
        int current_clamp = -1;
        int current_cull = -1;
        int current_front_face = -1;
        int current_depth_mask = -1;
        unsigned int current_alpha_reference = 0x10000u;
        for (batch_index = 0; batch_index < cell_mesh.batch_count; ++batch_index) {
            const mesh_batch *batch = &cell_mesh.batches[batch_index];
            if (use_openmw_land && (batch->flags & PMS_FLAG_LAND) != 0)
                continue;
            if ((batch->flags & 1u) == 0)
                cell_render_order[opaque_count++] = batch_index;
        }
        for (batch_index = 0; batch_index < cell_mesh.batch_count; ++batch_index) {
            const mesh_batch *batch = &cell_mesh.batches[batch_index];
            if (use_openmw_land && (batch->flags & PMS_FLAG_LAND) != 0)
                continue;
            if ((batch->flags & 1u) != 0) {
                float dx = batch->center[0] - player_x;
                float dy = batch->center[1] - player_y;
                float dz = batch->center[2] - player_z;
                float depth = dx * dx + dy * dy + dz * dz;
                uint16_t insertion = (uint16_t)(opaque_count + blended_count);
                while (insertion > opaque_count) {
                    uint16_t previous = cell_render_order[insertion - 1];
                    const mesh_batch *prior = &cell_mesh.batches[previous];
                    float pdx = prior->center[0] - player_x;
                    float pdy = prior->center[1] - player_y;
                    float pdz = prior->center[2] - player_z;
                    float prior_depth = pdx * pdx + pdy * pdy + pdz * pdz;
                    if (depth <= prior_depth) break;
                    cell_render_order[insertion] = previous;
                    --insertion;
                }
                cell_render_order[insertion] = batch_index;
                ++blended_count;
            }
        }
        ordered_count = (uint16_t)(opaque_count + blended_count);
        /* Blend batches sort back-to-front, following MW3DS/OpenMW's world pass. */
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
        sceGuTexFilter(GU_LINEAR, GU_LINEAR);
        sceGuTexScale(1.0f, 1.0f);
        for (batch_index = 0; batch_index < ordered_count; ++batch_index) {
            uint16_t draw_index = cell_render_order[batch_index];
            const mesh_batch *batch = &cell_mesh.batches[draw_index];
            int blended = (batch->flags & 1u) != 0;
            if (blended != (batch_index >= opaque_count)) continue;
            float dx, dy, dz, forward, side, vertical;
            float absolute_side, absolute_vertical, visible_forward;
            if (batch->index_count == 0) continue;
            dx = batch->center[0] - player_x;
            dy = batch->center[1] - player_y;
            dz = batch->center[2] - player_z;
            forward = dx * view_sin * pitch_cos + dy * pitch_sin
                + dz * view_cos * pitch_cos;
            side = dx * view_cos - dz * view_sin;
            vertical = -dx * view_sin * pitch_sin + dy * pitch_cos
                - dz * view_cos * pitch_sin;
            absolute_side = side < 0.0f ? -side : side;
            absolute_vertical = vertical < 0.0f ? -vertical : vertical;
            visible_forward = forward > 0.0f ? forward : 0.0f;
            if (forward < -batch->radius || forward - batch->radius > CELL_VIEW_DISTANCE
                || absolute_side > visible_forward * FRUSTUM_HORIZONTAL_SLOPE
                    + batch->radius * FRUSTUM_HORIZONTAL_RADIUS_SCALE + FRUSTUM_EDGE_GUARD
                || absolute_vertical > visible_forward * FRUSTUM_VERTICAL_SLOPE
                    + batch->radius * FRUSTUM_VERTICAL_RADIUS_SCALE + FRUSTUM_EDGE_GUARD)
                continue;
            {
                int depth_mask = blended && (batch->flags & 2u) == 0;
                if (current_depth_mask != depth_mask) {
                    current_depth_mask = depth_mask;
                    sceGuDepthMask(depth_mask ? GU_TRUE : GU_FALSE);
                }
            }
            if (batch->texture_index != current_texture) {
                current_texture = batch->texture_index;
                if (current_texture >= 0) {
                    const loaded_texture *texture = &texture_cache[current_texture];
                    sceGuEnable(GU_TEXTURE_2D);
                    bind_texture(texture);
                } else {
                    sceGuDisable(GU_TEXTURE_2D);
                }
            }
            if (batch->texture_index >= 0) {
                int clamp_flags = batch->flags & (PMS_FLAG_CLAMP_S | PMS_FLAG_CLAMP_T);
                if (current_clamp != clamp_flags) {
                    current_clamp = clamp_flags;
                    sceGuTexWrap((clamp_flags & PMS_FLAG_CLAMP_S) ? GU_CLAMP : GU_REPEAT,
                                 (clamp_flags & PMS_FLAG_CLAMP_T) ? GU_CLAMP : GU_REPEAT);
                }
            }
            if (current_alpha_test != ((batch->flags & 2u) != 0)) {
                current_alpha_test = (batch->flags & 2u) != 0;
                if (current_alpha_test)
                    sceGuEnable(GU_ALPHA_TEST);
                else
                    sceGuDisable(GU_ALPHA_TEST);
            }
            if (current_alpha_test && current_alpha_reference != batch->alpha_reference) {
                current_alpha_reference = batch->alpha_reference;
                sceGuAlphaFunc(GU_GREATER, batch->alpha_reference, 0xff);
            }
            set_batch_blend(batch->flags, &current_blend);
            if (current_cull != ((batch->flags & PMS_FLAG_TWO_SIDED) == 0)) {
                current_cull = (batch->flags & PMS_FLAG_TWO_SIDED) == 0;
                if (current_cull)
                    sceGuEnable(GU_CULL_FACE);
                else
                    sceGuDisable(GU_CULL_FACE);
            }
            if (current_front_face != ((batch->flags & PMS_FLAG_FRONT_CLOCKWISE) != 0)) {
                current_front_face = (batch->flags & PMS_FLAG_FRONT_CLOCKWISE) != 0;
                sceGuFrontFace(current_front_face ? GU_CW : GU_CCW);
            }
            draw_mesh_batch(&cell_mesh, batch, world_planes);
        }
        if (current_depth_mask != 0)
            sceGuDepthMask(GU_FALSE);
    } else if (!static_nif_scene_loaded) {
        sceGuDisable(GU_CULL_FACE);
        sceGumDrawArray(GU_TRIANGLES,
                       DRAW_VERTEX_TYPE,
                       sizeof(room) / sizeof(room[0]), NULL, room);
        last_render_profile.draw_calls++;
        last_render_profile.triangles += sizeof(room) / sizeof(room[0]) / 3u;
    }
    if (land_mesh.vertices != NULL) {
        uint16_t batch_index;
        int current_texture = -2;
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
        sceGuTexScale(1.0f, 1.0f);
        sceGuTexFilter(GU_LINEAR, GU_LINEAR);
        sceGuDisable(GU_ALPHA_TEST);
        sceGuDisable(GU_BLEND);
        sceGuDisable(GU_CULL_FACE);
        sceGuDepthMask(GU_FALSE);
        for (batch_index = 0; batch_index < land_mesh.batch_count; ++batch_index) {
            const mesh_batch *batch = &land_mesh.batches[batch_index];
            if (batch->texture_index != current_texture) {
                current_texture = batch->texture_index;
                if (current_texture >= 0) {
                    sceGuEnable(GU_TEXTURE_2D);
                    bind_texture(&texture_cache[current_texture]);
                } else {
                    sceGuDisable(GU_TEXTURE_2D);
                }
                sceGuTexWrap(GU_REPEAT, GU_REPEAT);
            }
            draw_mesh_batch(&land_mesh, batch, world_planes);
        }
        sceGuDepthMask(GU_FALSE);
    }
    draw_static_nif_scene(world_planes, view_sin, view_cos,
                          pitch_sin, pitch_cos);
    {
        uint32_t actor_index;
        int current_texture = -2;
        int current_alpha_test = -1;
        int current_blend = -1;
        int current_clamp = -1;
        int current_cull = -1;
        int current_front_face = -1;
        int current_depth_mask = -1;
        unsigned int current_alpha_reference = 0x10000u;
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
        sceGuTexFilter(GU_LINEAR, GU_LINEAR);
        sceGuTexScale(1.0f, 1.0f);
        for (actor_index = 0; actor_index < actor_instance_count; ++actor_index) {
            actor_instance *actor = &actor_instances[actor_index];
            loaded_mesh *mesh;
            uint16_t batch_index;
            float ax, ay, az, actor_sin, actor_cos;
            int matrix_pushed = 0;
            mw_clip_plane actor_planes[MW_CLIP_PLANES];
            if (actor->disabled || actor->mesh_index < 0) continue;
            mesh = &actor_meshes[actor->mesh_index].mesh;
            actor_sin = sinf(-actor->rotation[2]);
            actor_cos = cosf(-actor->rotation[2]);
            ax = actor->position[0];
            /* ACT1 stores the actor's feet position. The player eye offset must
             * not be applied to actor transforms. */
            ay = actor->position[2];
            az = -actor->position[1];
            for (batch_index = 0; batch_index < mesh->batch_count; ++batch_index) {
                const mesh_batch *batch = &mesh->batches[batch_index];
                float lx = batch->center[0] * actor->scale;
                float ly = batch->center[1] * actor->scale;
                float lz = batch->center[2] * actor->scale;
                float dx, dy, dz, forward, side, vertical;
                if (batch->index_count == 0) continue;
                float tx = ax + lx * actor_cos + lz * actor_sin;
                float ty = ay + ly;
                float tz = az - lx * actor_sin + lz * actor_cos;
                dx = tx - player_x; dy = ty - player_y; dz = tz - player_z;
                forward = dx * view_sin * pitch_cos + dy * pitch_sin + dz * view_cos * pitch_cos;
                side = dx * view_cos - dz * view_sin;
                vertical = -dx * view_sin * pitch_sin + dy * pitch_cos - dz * view_cos * pitch_sin;
                if (forward < -batch->radius * actor->scale
                    || forward - batch->radius * actor->scale > ACTOR_VIEW_DISTANCE
                    || fabsf(side) > fmaxf(forward, 0.0f) * FRUSTUM_HORIZONTAL_SLOPE
                        + batch->radius * actor->scale * FRUSTUM_HORIZONTAL_RADIUS_SCALE
                        + FRUSTUM_EDGE_GUARD
                    || fabsf(vertical) > fmaxf(forward, 0.0f) * FRUSTUM_VERTICAL_SLOPE
                        + batch->radius * actor->scale * FRUSTUM_VERTICAL_RADIUS_SCALE
                        + FRUSTUM_EDGE_GUARD)
                    continue;
                if (batch->texture_index != current_texture) {
                    current_texture = batch->texture_index;
                    if (current_texture >= 0) {
                        const loaded_texture *texture = &texture_cache[current_texture];
                        sceGuEnable(GU_TEXTURE_2D);
                        bind_texture(texture);
                    } else {
                        sceGuDisable(GU_TEXTURE_2D);
                    }
                }
                if (batch->texture_index >= 0) {
                    int clamp_flags = batch->flags & (PMS_FLAG_CLAMP_S | PMS_FLAG_CLAMP_T);
                    if (current_clamp != clamp_flags) {
                        current_clamp = clamp_flags;
                        sceGuTexWrap((clamp_flags & PMS_FLAG_CLAMP_S) ? GU_CLAMP : GU_REPEAT,
                                     (clamp_flags & PMS_FLAG_CLAMP_T) ? GU_CLAMP : GU_REPEAT);
                    }
                }
                if (current_alpha_test != ((batch->flags & 2u) != 0)) {
                    current_alpha_test = (batch->flags & 2u) != 0;
                    if (current_alpha_test)
                        sceGuEnable(GU_ALPHA_TEST);
                    else
                        sceGuDisable(GU_ALPHA_TEST);
                }
                if (current_alpha_test
                    && current_alpha_reference != batch->alpha_reference) {
                    current_alpha_reference = batch->alpha_reference;
                    sceGuAlphaFunc(GU_GREATER, batch->alpha_reference, 0xff);
                }
                set_batch_blend(batch->flags, &current_blend);
                if (current_cull != ((batch->flags & PMS_FLAG_TWO_SIDED) == 0)) {
                    current_cull = (batch->flags & PMS_FLAG_TWO_SIDED) == 0;
                    if (current_cull)
                        sceGuEnable(GU_CULL_FACE);
                    else
                        sceGuDisable(GU_CULL_FACE);
                }
                if (current_front_face != ((batch->flags & PMS_FLAG_FRONT_CLOCKWISE) != 0)) {
                    current_front_face = (batch->flags & PMS_FLAG_FRONT_CLOCKWISE) != 0;
                    sceGuFrontFace(current_front_face ? GU_CW : GU_CCW);
                }
                {
                    int depth_mask = (batch->flags & 1u) != 0
                        && (batch->flags & 2u) == 0;
                    if (current_depth_mask != depth_mask) {
                        current_depth_mask = depth_mask;
                        sceGuDepthMask(depth_mask ? GU_TRUE : GU_FALSE);
                    }
                }
                if (!matrix_pushed) {
                    guard_planes_to_model(actor_planes, world_planes,
                                          ax, ay, az, actor_sin, actor_cos, actor->scale);
                    sceGumPushMatrix();
                    sceGumTranslate(&((ScePspFVector3){ ax, ay, az }));
                    sceGumRotateY(-actor->rotation[2]);
                    sceGumScale(&((ScePspFVector3){ actor->scale,
                                                    actor->scale,
                                                    actor->scale }));
                    matrix_pushed = 1;
                }
                draw_mesh_batch(mesh, batch, actor_planes);
            }
            if (matrix_pushed)
                sceGumPopMatrix();
        }
        if (current_depth_mask != 0)
            sceGuDepthMask(GU_FALSE);
    }
    /* Finish the world list before submitting the HUD. A dense scene can
     * leave too little list space for all of the overlay vertices. */
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WAIT);
    sceGuStart(GU_DIRECT, display_list);
    draw_hud();
    last_render_profile.submit_us = sceKernelGetSystemTimeLow() - render_start;
    sceGuFinish();
    phase_start = sceKernelGetSystemTimeLow();
    sceGuSync(0, 0);
    last_render_profile.ge_wait_us = sceKernelGetSystemTimeLow() - phase_start;
    phase_start = sceKernelGetSystemTimeLow();
    sceDisplayWaitVblankStart();
    last_render_profile.vblank_wait_us = sceKernelGetSystemTimeLow() - phase_start;
    sceGuSwapBuffers();
}

void mwpsp_room_demo_get_cell_mesh_profile(mwpsp_cell_mesh_profile *profile)
{
    if (profile != NULL)
        *profile = cell_mesh_profile;
}

void mwpsp_room_demo_get_render_profile(mwpsp_render_profile *profile)
{
    if (profile != NULL)
        *profile = last_render_profile;
}

static void release_cell_assets(void)
{
    static_nif_scene_clear();
    free(cell_mesh.vertices);
    free(cell_mesh.indices);
    free(cell_mesh.batches);
    free(land_mesh.vertices);
    free(land_mesh.indices);
    free(land_mesh.batches);
    release_actor_data();
    while (texture_count > 0) free(texture_cache[--texture_count].pixels);
    texture_cache_bytes = 0;
    ui_texture_index = -1;
    ui_font_failed = 0;
    hud_bar_texture_index = -2;
    hud_crosshair_texture_index = -2;
    for (unsigned int i = 0; i < 8; ++i)
        hud_frame_texture_indices[i] = -2;
    free(cell_render_order);
    cell_render_order = NULL;
    cell_render_order_capacity = 0;
    mw_collision_grid_clear(&collision_grid);
    collision_grid_loaded = 0;
    mw_pathgrid_clear(&cell_pathgrid);
    cell_pathgrid_loaded = 0;
    memset(&cell_mesh, 0, sizeof(cell_mesh));
    memset(&land_mesh, 0, sizeof(land_mesh));
    active_cell_mesh_path[0] = '\0';
}

void mwpsp_room_demo_shutdown(void)
{
    if (gu_initialized) {
        sceGuDisplay(GU_FALSE);
        sceGuTerm();
        gu_initialized = 0;
    }
    release_cell_assets();
}

/* Input is separated from drawing so the PSP controller layer owns gameplay mappings. */
static void resolve_player_horizontal(float *x, float *z, float feet)
{
    static const float sphere_heights[3] = { 56.0f, 84.0f, 106.0f };
    int pass, sphere_index;
    for (pass = 0; pass < 2; ++pass) {
        for (sphere_index = 0; sphere_index < 3; ++sphere_index) {
            float center[3] = {
                *x, feet + sphere_heights[sphere_index], *z
            };
            if (mw_collision_grid_push_sphere(&collision_grid, center, 22.0f, 1)) {
                *x = center[0];
                *z = center[2];
            }
        }
        {
            uint32_t actor_index;
            for (actor_index = 0; actor_index < actor_instance_count; ++actor_index) {
                const actor_instance *actor = &actor_instances[actor_index];
                float actor_feet = actor->position[2];
                float actor_head = actor_feet + 150.0f * actor->scale;
                float player_head = feet + 150.0f;
                float dx = *x - actor->position[0];
                float dz = *z + actor->position[1];
                float distance_squared = dx * dx + dz * dz;
                float radius = 22.0f + 18.0f * actor->scale;
                if (actor->disabled || feet >= actor_head || player_head <= actor_feet
                    || distance_squared >= radius * radius)
                    continue;
                if (distance_squared < 0.0001f) {
                    dx = 1.0f;
                    dz = 0.0f;
                    distance_squared = 1.0f;
                }
                {
                    float distance = sqrtf(distance_squared);
                    float push = (radius - distance) / distance;
                    *x += dx * push;
                    *z += dz * push;
                }
            }
        }
    }
}

void mwpsp_room_demo_move(float forward_rate, float turn_rate,
                          float strafe_rate, float frame_seconds)
{
    float next_x, next_z;
    float swim_vertical = 0.0f;
    if (frame_seconds < 0.0f) frame_seconds = 0.0f;
    if (frame_seconds > 0.1f) frame_seconds = 0.1f;
    player_landed_fall = 0.0f;
    if (player_swimming) {
        swim_vertical = forward_rate * sinf(player_pitch);
        forward_rate *= fmaxf(0.3f, cosf(player_pitch));
        strafe_rate *= fmaxf(0.3f, cosf(player_pitch));
    }
    player_yaw += turn_rate * frame_seconds;
    {
        float move_x = sinf(player_yaw) * forward_rate
            + cosf(player_yaw) * strafe_rate;
        float move_z = cosf(player_yaw) * forward_rate
            - sinf(player_yaw) * strafe_rate;
        if (player_jump_flight && !player_grounded && !player_swimming) {
            move_x = move_x * jump_air_control + player_inertia_x;
            move_z = move_z * jump_air_control + player_inertia_z;
        }
        next_x = player_x + move_x * frame_seconds;
        next_z = player_z + move_z * frame_seconds;
    }
    if (exterior_limits_enabled) {
        const float cell_size = 8192.0f;
        const float west = exterior_grid_x * cell_size;
        const float east = west + cell_size - 1.0f;
        const float south = exterior_grid_y * cell_size;
        const float north = south + cell_size - 1.0f;
        float next_world_y = -next_z;
        int crosses_west = next_x < west;
        int crosses_east = next_x > east;
        int crosses_south = next_world_y < south;
        int crosses_north = next_world_y > north;
        if ((crosses_east && crosses_north
             && !(exterior_neighbor_mask & MWPSP_EXTERIOR_NORTH_EAST))
            || (crosses_west && crosses_north
                && !(exterior_neighbor_mask & MWPSP_EXTERIOR_NORTH_WEST))
            || (crosses_east && crosses_south
                && !(exterior_neighbor_mask & MWPSP_EXTERIOR_SOUTH_EAST))
            || (crosses_west && crosses_south
                && !(exterior_neighbor_mask & MWPSP_EXTERIOR_SOUTH_WEST))) {
            if (next_x < west) next_x = west;
            if (next_x > east) next_x = east;
            if (next_world_y < south) next_world_y = south;
            if (next_world_y > north) next_world_y = north;
        }
        if (!(exterior_neighbor_mask & MWPSP_EXTERIOR_WEST) && next_x < west)
            next_x = west;
        if (!(exterior_neighbor_mask & MWPSP_EXTERIOR_EAST) && next_x > east)
            next_x = east;
        if (!(exterior_neighbor_mask & MWPSP_EXTERIOR_SOUTH) && next_world_y < south)
            next_world_y = south;
        if (!(exterior_neighbor_mask & MWPSP_EXTERIOR_NORTH) && next_world_y > north)
            next_world_y = north;
        next_z = -next_world_y;
    }
    if (collision_grid_loaded) {
        float current_feet = player_y - PLAYER_EYE_HEIGHT;
        float start_x = player_x, start_z = player_z;
        float floor_y;
        int step, steps;
        if (player_grounded)
            player_fall_top = current_feet;
        if (jump_requested && (player_grounded || player_swimming)) {
            player_vertical_velocity = jump_vertical_speed;
            if (!player_swimming) {
                float move_x = sinf(player_yaw) * forward_rate
                    + cosf(player_yaw) * strafe_rate;
                float move_z = cosf(player_yaw) * forward_rate
                    - sinf(player_yaw) * strafe_rate;
                float length = sqrtf(move_x * move_x + move_z * move_z);
                if (length > 0.01f)
                    player_vertical_velocity *= 0.70710678f;
                player_inertia_x = length > 0.01f
                    ? move_x / length * jump_vertical_speed * 0.70710678f : 0.0f;
                player_inertia_z = length > 0.01f
                    ? move_z / length * jump_vertical_speed * 0.70710678f : 0.0f;
                player_jump_flight = 1;
            }
            player_grounded = 0;
            player_swimming = 0;
            player_fall_top = player_y - PLAYER_EYE_HEIGHT;
        }
        jump_requested = 0;
        jump_vertical_speed = 0.0f;
        {
            float move_start_x = player_x;
            float move_start_z = player_z;
            float dx = next_x - player_x;
            float dz = next_z - player_z;
            float distance = fmaxf(fabsf(dx), fabsf(dz));
            steps = (int)ceilf(distance / 11.0f);
            if (steps < 1) steps = 1;
            if (steps > 32) steps = 32;
            for (step = 1; step <= steps; ++step) {
                next_x = move_start_x + dx * (float)step / (float)steps;
                next_z = move_start_z + dz * (float)step / (float)steps;
                resolve_player_horizontal(&next_x, &next_z, current_feet);
                player_x = next_x;
                player_z = next_z;
            }
        }
        if (player_grounded) {
            if (sample_cell_floor(player_x, player_z,
                                  current_feet, -64.0f, 34.0f, &floor_y)) {
                if (floor_y > current_feet + 1.0f
                    && collision_grid_loaded
                    && !mw_collision_grid_body_fits(&collision_grid,
                                                    player_x, player_z, floor_y)) {
                    player_x = start_x;
                    player_z = start_z;
                    if (sample_cell_floor(player_x, player_z,
                                          current_feet, -64.0f, 34.0f, &floor_y)) {
                        player_y = floor_y + PLAYER_EYE_HEIGHT;
                        return;
                    }
                    player_grounded = 0;
                } else {
                    player_y = floor_y + PLAYER_EYE_HEIGHT;
                    return;
                }
            }
            if (player_grounded) player_grounded = 0;
        }
        if (player_swimming && collision_grid.has_water) {
            float swim_floor = collision_grid.water_y - 95.0f;
            float next_feet = fminf(swim_floor,
                current_feet + swim_vertical * frame_seconds);
            if (sample_cell_floor(player_x, player_z,
                                  next_feet, 0.0f, 34.0f, &floor_y)
                && floor_y > next_feet
                && (!collision_grid_loaded
                    || mw_collision_grid_body_fits(&collision_grid, player_x, player_z,
                                                   floor_y))) {
                next_feet = floor_y;
                if (floor_y > swim_floor + 1.0f) {
                    player_grounded = 1;
                    player_swimming = 0;
                }
            }
            player_y = next_feet + PLAYER_EYE_HEIGHT;
            player_vertical_velocity = 0.0f;
            player_fall_top = next_feet;
            player_landed_fall = 0.0f;
        } else {
            player_vertical_velocity -= 627.0f * frame_seconds;
            float next_feet = current_feet + player_vertical_velocity * frame_seconds;
            if (player_vertical_velocity > 0.0f
                && !mw_collision_grid_body_fits(&collision_grid,
                                                player_x, player_z, next_feet)) {
                next_feet = current_feet;
                player_vertical_velocity = 0.0f;
            }
            if (collision_grid.has_water
                && next_feet < collision_grid.water_y - 95.0f) {
                player_y = collision_grid.water_y - 95.0f + PLAYER_EYE_HEIGHT;
                player_vertical_velocity = 0.0f;
                player_grounded = 0;
                player_swimming = 1;
                player_jump_flight = 0;
                player_inertia_x = player_inertia_z = 0.0f;
                player_fall_top = collision_grid.water_y - 95.0f;
                player_landed_fall = 0.0f;
            } else if (player_vertical_velocity <= 0.0f
                && sample_cell_floor(player_x, player_z,
                                     next_feet, 0.0f, 34.0f, &floor_y)
                && floor_y <= current_feet + 0.01f) {
                player_y = floor_y + PLAYER_EYE_HEIGHT;
                if (!player_grounded && player_fall_top > floor_y)
                    player_landed_fall = player_fall_top - floor_y;
                player_vertical_velocity = 0.0f;
                player_grounded = 1;
                player_swimming = 0;
                player_jump_flight = 0;
                player_inertia_x = player_inertia_z = 0.0f;
            } else {
                player_y = next_feet + PLAYER_EYE_HEIGHT;
                player_swimming = 0;
                if (next_feet > player_fall_top)
                    player_fall_top = next_feet;
            }
        }
        return;
    }
    player_x = next_x;
    player_z = next_z;
    if (player_x < -240.0f) player_x = -240.0f;
    if (player_x > 240.0f) player_x = 240.0f;
    if (player_z < -240.0f) player_z = -240.0f;
    if (player_z > 240.0f) player_z = 240.0f;
}

float mwpsp_room_demo_take_landed_fall(void)
{
    float fall = player_landed_fall;
    player_landed_fall = 0.0f;
    return fall;
}

int mwpsp_room_demo_jump(float vertical_speed, float air_control)
{
    if (!collision_grid_loaded || (!player_grounded && !player_swimming)
        || !isfinite(vertical_speed) || vertical_speed <= 0.0f
        || vertical_speed > 2000.0f || !isfinite(air_control))
        return 0;
    if (air_control < 0.0f) air_control = 0.0f;
    if (air_control > 1.0f) air_control = 1.0f;
    jump_vertical_speed = vertical_speed;
    jump_air_control = air_control;
    jump_requested = 1;
    return 1;
}

int mwpsp_room_demo_is_swimming(void)
{
    return player_swimming;
}

int mwpsp_room_demo_is_on_ground(void)
{
    return player_grounded || !collision_grid_loaded;
}

void mwpsp_room_demo_look(float pitch_rate, float frame_seconds)
{
    if (frame_seconds < 0.0f) frame_seconds = 0.0f;
    if (frame_seconds > 0.1f) frame_seconds = 0.1f;
    player_pitch += pitch_rate * frame_seconds;
    if (player_pitch > 1.2f) player_pitch = 1.2f;
    if (player_pitch < -1.2f) player_pitch = -1.2f;
}

void mwpsp_room_demo_set_exterior_limits(int enabled, int grid_x, int grid_y,
                                         unsigned int available_neighbors)
{
    exterior_limits_enabled = enabled != 0;
    exterior_grid_x = grid_x;
    exterior_grid_y = grid_y;
    exterior_neighbor_mask = available_neighbors;
}

static void draw_title_sprite(int texture_index, float x, float y, float width,
                              float height, uint16_t source_height)
{
    const loaded_texture *texture = &texture_cache[texture_index];
    hud_vertex *vertices = sceGuGetMemory(2 * sizeof(*vertices));
    if (source_height == 0 || source_height > texture->height)
        source_height = texture->height;
    sceGuTexMode(texture->format, 0, 0, GU_FALSE);
    sceGuTexScale(1.0f, 1.0f);
    sceGuTexOffset(0.0f, 0.0f);
    sceGuTexImage(0, texture->width, texture->height, texture->width, texture->pixels);
    vertices[0] = (hud_vertex){ 0, 0, (int16_t)x, (int16_t)y, 0 };
    vertices[1] = (hud_vertex){ texture->width, source_height,
                                (int16_t)(x + width), (int16_t)(y + height), 0 };
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
                   2, NULL, vertices);
}

/* Title screen uses the Morrowind assets and OpenMW MainMenu::updateMenu's
   button scaling, image trim, centered group and bottom padding. */
void mwpsp_room_demo_title_frame(const char *const names[], unsigned int count,
                                 unsigned int selected, const char *message)
{
    static const char *const all_button_names[] = {
        "return", "newgame", "savegame", "loadgame", "options", "credits",
        "exitgame"
    };
    unsigned int i;
    int button_textures[MW_UI_TITLE_BUTTON_LIMIT];
    int draw_textures[MW_UI_TITLE_BUTTON_LIMIT];
    mw_ui_title_button_size button_sizes[MW_UI_TITLE_BUTTON_LIMIT];
    mw_ui_title_button_rect button_rectangles[MW_UI_TITLE_BUTTON_LIMIT];
    uint16_t maximum_button_width = 0;
    int ui_text_active = 0;
    int layout_valid = names != NULL && count > 0
        && count <= MW_UI_TITLE_BUTTON_LIMIT;
    int splash = load_texture("ui/menu_morrowind.ptx");
    for (i = 0; i < sizeof(all_button_names) / sizeof(all_button_names[0]); ++i) {
        char path[64];
        const loaded_texture *texture;
        int texture_index;
        snprintf(path, sizeof(path), "ui/menu_%s.ptx", all_button_names[i]);
        texture_index = load_texture(path);
        if (texture_index < 0) continue;
        texture = &texture_cache[texture_index];
        if (texture->width > maximum_button_width)
            maximum_button_width = texture->width;
    }
    if (layout_valid) {
        for (i = 0; i < count; ++i) {
            char path[64];
            const loaded_texture *texture;
            snprintf(path, sizeof(path), "ui/menu_%s.ptx", names[i]);
            button_textures[i] = load_texture(path);
            if (button_textures[i] < 0) {
                layout_valid = 0;
                continue;
            }
            texture = &texture_cache[button_textures[i]];
            button_sizes[i] = (mw_ui_title_button_size){
                texture->width, texture->height
            };
            draw_textures[i] = button_textures[i];
            if (i == selected) {
                snprintf(path, sizeof(path), "ui/menu_%s_over.ptx", names[i]);
                draw_textures[i] = load_texture(path);
                if (draw_textures[i] < 0) draw_textures[i] = button_textures[i];
            }
        }
        if (layout_valid)
            layout_valid = mw_ui_title_layout_with_width(button_sizes, count,
                maximum_button_width, SCREEN_WIDTH, SCREEN_HEIGHT,
                button_rectangles);
    }
    sceGuStart(GU_DIRECT, display_list);
    sceGuClearColor(0xff000000);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuColor(0xffffffff);
    if (splash >= 0) {
        mw_ui_title_button_rect background;
        mw_ui_title_background(SCREEN_WIDTH, SCREEN_HEIGHT, &background);
        draw_title_sprite(splash, background.x, background.y,
            background.width, background.height, 0);
    }
    for (i = 0; layout_valid && i < count; ++i) {
        draw_title_sprite(draw_textures[i], button_rectangles[i].x,
            button_rectangles[i].y, button_rectangles[i].width,
            button_rectangles[i].height, button_rectangles[i].source_height);
    }
    if (names != NULL && ui_font_ready()) {
        static const char version_text[] = "OpenMW version 0.53.0";
        float x = SCREEN_WIDTH - 20.0f - ui_line_width(version_text);
        float y = SCREEN_HEIGHT - ui_font.line_height;
        begin_ui_text();
        draw_ui_line(version_text, sizeof(version_text) - 1,
                     x + 1.0f, y + 1.0f, 0xff000000u);
        draw_ui_line(version_text, sizeof(version_text) - 1,
                     x, y, 0xffffffffu);
        ui_text_active = 1;
    }
    if (message != NULL && message[0] != '\0' && ui_font_ready()) {
        if (!ui_text_active) begin_ui_text();
        draw_ui_block(message, 0xffffffff);
        ui_text_active = 1;
    }
    if (ui_text_active) {
        sceGuDisable(GU_BLEND);
        sceGuDisable(GU_TEXTURE_2D);
    }
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}

void mwpsp_room_demo_set_hud_text(const char *text)
{
    if (text == NULL) {
        hud_text[0] = '\0';
        return;
    }
    snprintf(hud_text, sizeof(hud_text), "%s", text);
}

void mwpsp_room_demo_set_weapon_spell(const char *weapon, const char *spell)
{
    snprintf(hud_weapon_name, sizeof(hud_weapon_name), "%s",
             weapon != NULL ? weapon : "");
    snprintf(hud_spell_name, sizeof(hud_spell_name), "%s",
             spell != NULL ? spell : "");
}

void mwpsp_room_demo_set_cell_name(const char *name)
{
    if (name == NULL || name[0] == '\0')
        mw_cell_name_clear(&cell_name_notice);
    else
        mw_cell_name_set(&cell_name_notice, name, 5.0f);
}

void mwpsp_room_demo_set_hms_visible(int visible)
{
    hud_hms_visible = visible != 0;
}

void mwpsp_room_demo_set_hud_colors(const uint8_t rgb[9])
{
    if (rgb != NULL) memcpy(hud_colors, rgb, sizeof(hud_colors));
}

void mwpsp_room_demo_set_hud_stats(int32_t health, int32_t health_max,
                                   int32_t magicka, int32_t magicka_max,
                                   int32_t fatigue, int32_t fatigue_max)
{
    hud_stats[0] = health;
    hud_stats[1] = health_max;
    hud_stats[2] = magicka;
    hud_stats[3] = magicka_max;
    hud_stats[4] = fatigue;
    hud_stats[5] = fatigue_max;
}

void mwpsp_room_demo_set_hud_crosshair_visible(int visible)
{
    hud_crosshair_visible = visible != 0;
}

void mwpsp_room_demo_set_game_time_scale(float time_scale)
{
    if (!isfinite(time_scale) || time_scale < 0.0f)
        time_scale = 0.0f;
    if (time_scale > 10000.0f)
        time_scale = 10000.0f;
    actor_game_time_scale = time_scale;
}

void mwpsp_room_demo_advance_game_hours(float hours)
{
    uint32_t i;
    if (!isfinite(hours) || hours <= 0.0f)
        return;
    for (i = 0; i < actor_instance_count; ++i) {
        actor_instance *actor = &actor_instances[i];
        if (!actor->wandering || actor->wander_indefinite)
            continue;
        actor->wander_duration_remaining -= hours * 120.0f;
        if (actor->wander_duration_remaining <= 0.0f) {
            actor->wandering = 0;
            actor->wander_target_active = 0;
        }
    }
}

void mwpsp_room_demo_set_debug_input(uint32_t buttons, int controls_locked)
{
    debug_buttons = buttons;
    debug_controls_locked = controls_locked != 0;
}

int mwpsp_room_demo_line_of_sight(const float from_morrowind[3],
                                  const float to_morrowind[3])
{
    float start[3];
    float end[3];
    float direction[3];
    float length;

    if (!collision_grid_loaded || from_morrowind == NULL || to_morrowind == NULL)
        return 1;
    start[0] = from_morrowind[0];
    start[1] = from_morrowind[2] + PLAYER_EYE_HEIGHT;
    start[2] = -from_morrowind[1];
    end[0] = to_morrowind[0];
    end[1] = to_morrowind[2];
    end[2] = -to_morrowind[1];
    direction[0] = end[0] - start[0];
    direction[1] = end[1] - start[1];
    direction[2] = end[2] - start[2];
    length = sqrtf(direction[0] * direction[0] + direction[1] * direction[1]
                   + direction[2] * direction[2]);
    if (length <= 24.0f) return 1;
    end[0] -= direction[0] * (24.0f / length);
    end[1] -= direction[1] * (24.0f / length);
    end[2] -= direction[2] * (24.0f / length);
    return !mw_collision_grid_segment_blocked(&collision_grid, start, end);
}
