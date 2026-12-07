#ifndef MW_OPENMW_NIF_H
#define MW_OPENMW_NIF_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MW_OPENMW_NIF_NAME_CAPACITY 256
#define MW_OPENMW_NIF_TEXTURE_CAPACITY 512
#define MW_OPENMW_NIF_LOD_LIMIT 8
#define MW_OPENMW_NIF_CLAMP_S 1u
#define MW_OPENMW_NIF_CLAMP_T 2u
#define MW_OPENMW_NIF_ALPHA_BLEND 0x0001u
#define MW_OPENMW_NIF_ALPHA_NO_SORT 0x2000u

/* NiTexturingProperty::wrapS/wrapT return true when that axis is clamped. */
static inline uint8_t mw_openmw_nif_clamp_axes(uint8_t wrap_s, uint8_t wrap_t)
{
    return (wrap_s ? MW_OPENMW_NIF_CLAMP_S : 0u)
        | (wrap_t ? MW_OPENMW_NIF_CLAMP_T : 0u);
}

/* OpenMW uses the transparent sort bin only for blended, sortable alpha. */
static inline int mw_openmw_nif_alpha_uses_sorted_bin(uint16_t flags)
{
    return (flags & MW_OPENMW_NIF_ALPHA_BLEND) != 0
        && (flags & MW_OPENMW_NIF_ALPHA_NO_SORT) == 0;
}

typedef struct mw_openmw_nif_lod_range {
    float minimum_distance;
    float maximum_distance;
    float center[3];
} mw_openmw_nif_lod_range;

/* OpenMW's osg::LOD activates a child when min <= distance < max. */
static inline int mw_openmw_nif_lod_range_contains(
    const mw_openmw_nif_lod_range *range, float distance)
{
    return range != NULL && range->minimum_distance <= distance
        && distance < range->maximum_distance;
}

typedef struct mw_openmw_nif_file {
    void *implementation;
} mw_openmw_nif_file;

typedef struct mw_openmw_nif_collision_info {
    uint32_t triangle_count;
} mw_openmw_nif_collision_info;

enum mw_openmw_nif_result {
    MW_OPENMW_NIF_OK = 0,
    MW_OPENMW_NIF_IO_ERROR = -1,
    MW_OPENMW_NIF_BAD_FORMAT = -2,
    MW_OPENMW_NIF_LIMIT = -3,
    MW_OPENMW_NIF_BAD_ARGUMENT = -4,
    MW_OPENMW_NIF_BUFFER_TOO_SMALL = -5,
    MW_OPENMW_NIF_UNSUPPORTED = -6
};

enum mw_openmw_nif_encoding {
    MW_OPENMW_NIF_ENCODING_1250 = 0,
    MW_OPENMW_NIF_ENCODING_1251 = 1,
    MW_OPENMW_NIF_ENCODING_1252 = 2
};

enum mw_openmw_nif_face_mode {
    MW_OPENMW_NIF_FACE_UNSPECIFIED,
    MW_OPENMW_NIF_FACE_CCW,
    MW_OPENMW_NIF_FACE_CW,
    MW_OPENMW_NIF_FACE_BOTH
};

enum mw_openmw_nif_vertex_color_mode {
    MW_OPENMW_NIF_VERTEX_COLOR_NONE,
    MW_OPENMW_NIF_VERTEX_COLOR_EMISSION,
    MW_OPENMW_NIF_VERTEX_COLOR_AMBIENT_DIFFUSE
};

typedef struct mw_openmw_nif_mesh_info {
    char name[MW_OPENMW_NIF_NAME_CAPACITY];
    char texture_path[MW_OPENMW_NIF_TEXTURE_CAPACITY];
    uint32_t vertex_count;
    uint32_t triangle_count;
    uint32_t normal_count;
    uint32_t uv_count;
    uint32_t color_count;
    uint16_t alpha_flags;
    uint8_t alpha_threshold;
    uint8_t texture_wrap_s;
    uint8_t texture_wrap_t;
    /* Zero means no depth property. Otherwise bit 2 marks explicit flags. */
    uint8_t depth_flags;
    uint8_t face_mode;
    uint8_t vertex_color_mode;
    uint8_t lod_count;
    float material_diffuse[3];
    float material_alpha;
    mw_openmw_nif_lod_range lod_ranges[MW_OPENMW_NIF_LOD_LIMIT];
    /* OpenMW-composed NIF-node transform in row-major OSG convention. */
    float node_transform[16];
} mw_openmw_nif_mesh_info;

/* Loads and parses one staged NIF with OpenMW's pinned NIF reader. */
enum mw_openmw_nif_result mw_openmw_nif_open_file(
    const char *path, enum mw_openmw_nif_encoding encoding,
    mw_openmw_nif_file *file);
void mw_openmw_nif_close_file(mw_openmw_nif_file *file);
uint32_t mw_openmw_nif_mesh_count(const mw_openmw_nif_file *file);
enum mw_openmw_nif_result mw_openmw_nif_get_mesh_info(
    const mw_openmw_nif_file *file, uint32_t mesh_index,
    mw_openmw_nif_mesh_info *info);
enum mw_openmw_nif_result mw_openmw_nif_copy_mesh(
    const mw_openmw_nif_file *file, uint32_t mesh_index,
    float *positions, size_t position_capacity,
    float *normals, size_t normal_capacity,
    float *uvs, size_t uv_capacity,
    float *colors, size_t color_capacity,
    uint16_t *indices, size_t index_capacity);
/* Collision triangles are returned in NIF root-local coordinates. */
enum mw_openmw_nif_result mw_openmw_nif_get_collision_info(
    const mw_openmw_nif_file *file, mw_openmw_nif_collision_info *info);
enum mw_openmw_nif_result mw_openmw_nif_copy_collision_triangles(
    const mw_openmw_nif_file *file, float *triangle_positions,
    size_t position_capacity);

/* copy_mesh returns source-local vertices; apply mesh_info.node_transform to
   place them in NIF root space. The transform matches OpenMW's shape-to-parent
   composition and uses OSG's row-vector matrix convention. */

#ifdef __cplusplus
}
#endif

#endif
