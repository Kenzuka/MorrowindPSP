#ifndef MWPSP_ESM3_READER_H
#define MWPSP_ESM3_READER_H

#include <stdint.h>
#include <stddef.h>

struct mw_pathgrid;

enum mw_esm3_encoding {
    MW_ESM3_ENCODING_WIN1250 = 0,
    MW_ESM3_ENCODING_WIN1251 = 1,
    MW_ESM3_ENCODING_WIN1252 = 2
};

typedef struct mw_esm3_header {
    uint32_t version_bits;
    int32_t file_type;
    int32_t declared_records;
} mw_esm3_header;

#define MW_ESM3_CONTENT_MAX_SOURCES 32
#define MW_ESM3_MOVE_REFERENCE_LIMIT 4096
#define MW_ESM3_CONTENT_PATH_CAPACITY 512
#define MW_ESM3_CONTENT_NAME_CAPACITY 512

typedef struct mw_esm3_index {
    void *stream;
    void *content_sources;
    void *move_cache;
    void *pathgrid_cache;
    void *land_cache;
    void *ltex_cache;
    uint32_t record_count;
    uint32_t source_size;
    uint32_t source_crc32;
    uint32_t encoding;
    char source_path[MW_ESM3_CONTENT_PATH_CAPACITY];
} mw_esm3_index;

typedef struct mw_esm3_index_range {
    uint32_t next_entry;
    uint32_t remaining;
    uint32_t source_index;
    uint32_t source_remaining;
    char tag[4];
} mw_esm3_index_range;

typedef struct mw_esm3_index_entry {
    char tag[4];
    uint32_t record_offset;
    uint32_t data_size;
    uint32_t flags;
    uint32_t source_index;
} mw_esm3_index_entry;

#define MW_ESM3_CELL_NAME_CAPACITY 256
#define MW_ESM3_LAND_SIDE 65
#define MW_ESM3_LAND_HEIGHT_COUNT (MW_ESM3_LAND_SIDE * MW_ESM3_LAND_SIDE)
#define MW_ESM3_LAND_COLOR_COUNT (MW_ESM3_LAND_HEIGHT_COUNT * 3)
#define MW_ESM3_LAND_TEXTURE_SIDE 16
#define MW_ESM3_LAND_TEXTURE_COUNT \
    (MW_ESM3_LAND_TEXTURE_SIDE * MW_ESM3_LAND_TEXTURE_SIDE)
#define MW_ESM3_LTEX_STRING_CAPACITY 512
#define MW_ESM3_MAGIC_ID_CAPACITY 128
#define MW_ESM3_MAGIC_EFFECT_CAPACITY 16
#define MW_ESM3_MAGIC_POWER_CAPACITY 8

typedef struct mw_esm3_cell_header {
    char name[MW_ESM3_CELL_NAME_CAPACITY];
    int32_t flags;
    int32_t grid_x;
    int32_t grid_y;
    int has_name;
    int has_data;
    int deleted;
} mw_esm3_cell_header;

typedef struct mw_esm3_effect_record {
    char effect_id[MW_ESM3_MAGIC_ID_CAPACITY];
    char skill_id[MW_ESM3_MAGIC_ID_CAPACITY];
    char attribute_id[MW_ESM3_MAGIC_ID_CAPACITY];
    int32_t effect_index;
    int32_t range;
    int32_t area;
    int32_t duration;
    int32_t magnitude_min;
    int32_t magnitude_max;
} mw_esm3_effect_record;

typedef struct mw_esm3_spell_record {
    char name[MW_ESM3_CELL_NAME_CAPACITY];
    int32_t type;
    int32_t cost;
    int32_t flags;
    uint32_t effect_count;
    mw_esm3_effect_record effects[MW_ESM3_MAGIC_EFFECT_CAPACITY];
} mw_esm3_spell_record;

typedef struct mw_esm3_enchantment_record {
    int32_t type;
    int32_t cost;
    int32_t charge;
    int32_t flags;
    uint32_t effect_count;
    mw_esm3_effect_record effects[MW_ESM3_MAGIC_EFFECT_CAPACITY];
} mw_esm3_enchantment_record;

typedef struct mw_esm3_magic_effect_record {
    int32_t effect_index;
    int32_t school;
    float base_cost;
    uint32_t flags;
} mw_esm3_magic_effect_record;

typedef struct mw_esm3_race_record {
    char name[MW_ESM3_CELL_NAME_CAPACITY];
    uint32_t power_count;
    char powers[MW_ESM3_MAGIC_POWER_CAPACITY][MW_ESM3_MAGIC_ID_CAPACITY];
} mw_esm3_race_record;

typedef struct mw_esm3_birthsign_record {
    char id[MW_ESM3_MAGIC_ID_CAPACITY];
    char name[MW_ESM3_CELL_NAME_CAPACITY];
    uint32_t power_count;
    char powers[MW_ESM3_MAGIC_POWER_CAPACITY][MW_ESM3_MAGIC_ID_CAPACITY];
} mw_esm3_birthsign_record;

typedef struct mw_esm3_cell_version_iterator {
    const mw_esm3_index *index;
    const char *fallback_esm_path;
    const char *name;
    mw_esm3_index_range range;
    int32_t grid_x;
    int32_t grid_y;
    uint32_t find_by_grid;
} mw_esm3_cell_version_iterator;

typedef struct mw_esm3_cell_ref {
    char object_id[MW_ESM3_CELL_NAME_CAPACITY];
    char key_id[MW_ESM3_CELL_NAME_CAPACITY];
    char trap_id[MW_ESM3_CELL_NAME_CAPACITY];
    uint32_t reference_number;
    uint32_t content_file_index;
    uint32_t source_content_file_index;
    float scale;
    float position[3];
    float rotation[3];
    char teleport_cell[MW_ESM3_CELL_NAME_CAPACITY];
    float teleport_position[3];
    float teleport_rotation[3];
    int32_t moved_grid_x;
    int32_t moved_grid_y;
    int32_t count;
    int32_t lock_level;
    int has_teleport;
    int is_locked;
    int deleted;
    int moved;
    int moved_to_cell;
} mw_esm3_cell_ref;

typedef struct mw_esm3_cell_ref_iterator {
    void *stream;
    void *openmw_state;
    uint32_t bytes_remaining;
    uint32_t next_moved;
    uint32_t active;
    uint32_t has_object_id;
    uint32_t has_position;
    uint32_t has_teleport_cell;
    uint32_t has_teleport_data;
    uint32_t finished;
    uint32_t current_moved;
    uint32_t next_moved_reference_number;
    uint32_t next_moved_content_file_index;
    uint32_t next_moved_target_valid;
    int32_t next_moved_grid_x;
    int32_t next_moved_grid_y;
    uint32_t content_file_index;
    uint32_t parent_file_count;
    uint32_t parent_file_indices[MW_ESM3_CONTENT_MAX_SOURCES];
    mw_esm3_cell_ref current;
} mw_esm3_cell_ref_iterator;

enum mw_esm3_result {
    MW_ESM3_OK = 0,
    MW_ESM3_IO_ERROR = -1,
    MW_ESM3_BAD_FORMAT = -2,
    MW_ESM3_TRUNCATED = -3,
    MW_ESM3_NO_HEADER_DATA = -4,
    MW_ESM3_INDEX_BAD_FORMAT = -5,
    MW_ESM3_INDEX_STALE = -6,
    MW_ESM3_INDEX_NOT_FOUND = -7,
    MW_ESM3_LIMIT = -8,
    MW_ESM3_INDEX_END = 1
};

#ifdef __cplusplus
extern "C" {
#endif

/* Parses TES3/HEDR through the pinned upstream OpenMW ESMReader. */
enum mw_esm3_result mw_openmw_esm3_read_header(
    const char *path, uint32_t encoding, mw_esm3_header *header);
enum mw_esm3_result mw_openmw_esm3_read_cell_header(
    const char *path, const mw_esm3_index_entry *entry,
    uint32_t encoding, mw_esm3_cell_header *cell);
enum mw_esm3_result mw_openmw_esm3_cell_ref_open(
    const char *path, const mw_esm3_index_entry *entry,
    uint32_t content_file_index, const uint32_t *parent_file_indices,
    uint32_t parent_file_count, uint32_t encoding, void **state);
enum mw_esm3_result mw_openmw_esm3_cell_ref_next(
    void *state, mw_esm3_cell_ref *reference);
void mw_openmw_esm3_cell_ref_close(void *state);

/* Loads one indexed PGRD with OpenMW's Pathgrid reader. The output must be
   zero-initialized or previously initialized by the PSP pathgrid API. */
enum mw_esm3_result mw_openmw_esm3_read_pathgrid(
    const char *path, const mw_esm3_index_entry *entry,
    uint32_t encoding, struct mw_pathgrid *pathgrid,
    char *cell_name, size_t cell_name_capacity,
    int32_t *grid_x, int32_t *grid_y);
enum mw_esm3_result mw_openmw_esm3_read_pathgrid_metadata(
    const char *path, const mw_esm3_index_entry *entry,
    uint32_t encoding, char *cell_name, size_t cell_name_capacity,
    int32_t *grid_x, int32_t *grid_y);
enum mw_esm3_result mw_openmw_esm3_read_land(
    const char *path, const mw_esm3_index_entry *entry,
    float heights[MW_ESM3_LAND_HEIGHT_COUNT],
    uint16_t textures[MW_ESM3_LAND_TEXTURE_COUNT],
    uint8_t colors[MW_ESM3_LAND_COLOR_COUNT],
    uint32_t *plugin_index,
    int32_t *grid_x, int32_t *grid_y, int *deleted);
enum mw_esm3_result mw_openmw_esm3_read_ltex(
    const char *path, const mw_esm3_index_entry *entry, uint32_t encoding,
    uint32_t *texture_index, char *record_id, size_t record_id_capacity,
    char *texture_path, size_t texture_path_capacity, int *deleted);
enum mw_esm3_result mw_esm3_index_find_pathgrid(
    const mw_esm3_index *index, const char *fallback_esm_path,
    const char *cell_name, int is_exterior, int32_t grid_x, int32_t grid_y,
    struct mw_pathgrid *pathgrid);
enum mw_esm3_result mw_openmw_esm3_placed_reader_open(
    const char *path, uint32_t encoding, void **out);
void mw_openmw_esm3_placed_reader_close(void *state);
enum mw_esm3_result mw_openmw_esm3_read_placed_model(
    void *state, const mw_esm3_index_entry *entry,
    const char *object_id, char *model_path, size_t model_path_capacity,
    int *deleted);
enum mw_esm3_result mw_openmw_esm3_read_placed_name(
    void *state, const mw_esm3_index_entry *entry,
    const char *object_id, char *display_name, size_t display_name_capacity,
    int *deleted);
/* Typed SPEL/ENCH/MGEF readers over the pinned OpenMW loaders. */
enum mw_esm3_result mw_openmw_esm3_read_spell(
    void *state, const mw_esm3_index_entry *entry,
    const char *spell_id, mw_esm3_spell_record *spell, int *deleted);
enum mw_esm3_result mw_openmw_esm3_read_spell_any(
    void *state, const mw_esm3_index_entry *entry,
    char *id_out, size_t id_capacity,
    mw_esm3_spell_record *spell, int *deleted);
enum mw_esm3_result mw_openmw_esm3_read_enchantment(
    void *state, const mw_esm3_index_entry *entry,
    const char *enchantment_id, mw_esm3_enchantment_record *enchantment,
    int *deleted);
enum mw_esm3_result mw_openmw_esm3_read_magic_effect(
    void *state, const mw_esm3_index_entry *entry,
    const char *effect_id, mw_esm3_magic_effect_record *effect,
    int *deleted);
enum mw_esm3_result mw_openmw_esm3_read_race(
    void *state, const mw_esm3_index_entry *entry,
    const char *race_id, mw_esm3_race_record *race, int *deleted);
enum mw_esm3_result mw_openmw_esm3_read_birthsign(
    void *state, const mw_esm3_index_entry *entry,
    mw_esm3_birthsign_record *birthsign, int *deleted);
enum mw_esm3_result mw_esm3_index_read_land_grid(
    const mw_esm3_index *index, const char *fallback_esm_path,
    int32_t grid_x, int32_t grid_y,
    float heights[MW_ESM3_LAND_HEIGHT_COUNT],
    uint16_t textures[MW_ESM3_LAND_TEXTURE_COUNT],
    uint8_t colors[MW_ESM3_LAND_COLOR_COUNT],
    uint32_t *plugin_index, int *deleted);
enum mw_esm3_result mw_esm3_index_find_land_texture(
    const mw_esm3_index *index, const char *fallback_esm_path,
    uint32_t plugin_index, uint16_t texture_index,
    char *texture_path, size_t texture_path_capacity);

/* Reads only the leading TES3/HEDR header; it never loads the ESM into memory. */
enum mw_esm3_result mw_esm3_read_header(const char *path, mw_esm3_header *header);
enum mw_esm3_result mw_esm3_read_header_encoding(
    const char *path, uint32_t encoding, mw_esm3_header *header);

/* Opens a host-generated .mwidx and checks it against the source ESM file size. */
enum mw_esm3_result mw_esm3_index_open(mw_esm3_index *index,
                                       const char *esm_path,
                                       const char *index_path);
/* Opens MCL2 load-order metadata and validates the TES3 master chain. */
enum mw_esm3_result mw_esm3_content_list_open(mw_esm3_index *index,
                                               const char *data_root,
                                               const char *manifest_path);
const char *mw_esm3_content_first_path(const mw_esm3_index *index);
const char *mw_esm3_index_source_path(const mw_esm3_index *index,
                                     uint32_t source_index);
uint32_t mw_esm3_content_source_count(const mw_esm3_index *index);
void mw_esm3_index_close(mw_esm3_index *index);

/* Find all entries with a four-byte tag; entries are sorted by tag then offset. */
enum mw_esm3_result mw_esm3_index_find(const mw_esm3_index *index,
                                       const char tag[4],
                                       mw_esm3_index_range *range);
/* Resolves a supported placed-object record through OpenMW and returns its source NIF path. */
enum mw_esm3_result mw_esm3_index_find_placed_model(
    const mw_esm3_index *index, const char *object_id,
    char *model_path, size_t model_path_capacity);
enum mw_esm3_result mw_esm3_index_find_placed_name(
    const mw_esm3_index *index, const char *object_id,
    char *display_name, size_t display_name_capacity);
/* Resolve a creature record through OpenMW; actor presentation is separate. */
enum mw_esm3_result mw_esm3_index_find_creature_model(
    const mw_esm3_index *index, const char *object_id,
    char *model_path, size_t model_path_capacity);
/* Resolve typed magic records through the pinned OpenMW loaders. Deleted or
   unknown records return MW_ESM3_INDEX_NOT_FOUND. */
enum mw_esm3_result mw_esm3_index_find_spell(
    const mw_esm3_index *index, const char *spell_id,
    mw_esm3_spell_record *spell);
enum mw_esm3_result mw_esm3_index_find_enchantment(
    const mw_esm3_index *index, const char *enchantment_id,
    mw_esm3_enchantment_record *enchantment);
enum mw_esm3_result mw_esm3_index_find_magic_effect(
    const mw_esm3_index *index, const char *effect_id,
    mw_esm3_magic_effect_record *effect);
enum mw_esm3_result mw_esm3_index_find_race(
    const mw_esm3_index *index, const char *race_id,
    mw_esm3_race_record *race);
/* Enumerate merged BSGN records in content order. Later overrides replace
   earlier entries; deleted entries are removed. */
enum mw_esm3_result mw_esm3_index_collect_birthsigns(
    const mw_esm3_index *index,
    mw_esm3_birthsign_record *birthsigns, uint32_t capacity,
    uint32_t *count);

typedef void (*mw_esm3_spell_visit)(void *user, const char *id,
                                    const mw_esm3_spell_record *spell);

/* One pass over the SPEL range. The callback runs for each requested ID that
   resolves, so callers do not rescan every spell per lookup. */
enum mw_esm3_result mw_esm3_index_visit_spells(
    const mw_esm3_index *index, const char *const *ids, uint32_t id_count,
    mw_esm3_spell_visit visit, void *user, uint32_t *visited);
enum mw_esm3_result mw_esm3_index_next(const mw_esm3_index *index,
                                       mw_esm3_index_range *range,
                                       mw_esm3_index_entry *entry);

/* Parses CELL NAME/DATA/deletion metadata through OpenMW's Cell loader. */
enum mw_esm3_result mw_esm3_read_cell_header(const char *esm_path,
                                              const mw_esm3_index_entry *entry,
                                              mw_esm3_cell_header *cell);
enum mw_esm3_result mw_esm3_index_read_cell_header(
    const mw_esm3_index *index,
    const char *fallback_esm_path,
    const mw_esm3_index_entry *entry,
    mw_esm3_cell_header *cell);

enum mw_esm3_result mw_esm3_index_find_cell_by_name(
    const mw_esm3_index *index,
    const char *esm_path,
    const char *name,
    mw_esm3_index_entry *entry,
    mw_esm3_cell_header *cell);
enum mw_esm3_result mw_esm3_index_find_cell_by_grid(
    const mw_esm3_index *index,
    const char *esm_path,
    int32_t grid_x,
    int32_t grid_y,
    mw_esm3_index_entry *entry,
    mw_esm3_cell_header *cell);

/* Enumerate matching CELL records, including deleted versions, in load order. */
enum mw_esm3_result mw_esm3_cell_versions_open_name(
    mw_esm3_cell_version_iterator *iterator,
    const mw_esm3_index *index,
    const char *fallback_esm_path,
    const char *name);
enum mw_esm3_result mw_esm3_cell_versions_open_grid(
    mw_esm3_cell_version_iterator *iterator,
    const mw_esm3_index *index,
    const char *fallback_esm_path,
    int32_t grid_x,
    int32_t grid_y);
enum mw_esm3_result mw_esm3_cell_versions_next(
    mw_esm3_cell_version_iterator *iterator,
    mw_esm3_index_entry *entry,
    mw_esm3_cell_header *cell);
void mw_esm3_cell_versions_close(mw_esm3_cell_version_iterator *iterator);

/* Stream placed references, deletion flags, move targets and door destinations. */
enum mw_esm3_result mw_esm3_cell_ref_iterator_open(
    mw_esm3_cell_ref_iterator *iterator,
    const char *esm_path,
    const mw_esm3_index_entry *cell_entry);
enum mw_esm3_result mw_esm3_cell_ref_iterator_open_index(
    mw_esm3_cell_ref_iterator *iterator,
    const mw_esm3_index *index,
    const char *fallback_esm_path,
    const mw_esm3_index_entry *cell_entry);
void mw_esm3_cell_ref_iterator_close(mw_esm3_cell_ref_iterator *iterator);
enum mw_esm3_result mw_esm3_cell_ref_iterator_next(
    mw_esm3_cell_ref_iterator *iterator,
    mw_esm3_cell_ref *reference);

/* Merge CELL reference overrides/deletions and exterior MVRF placements in
   load order for one cell. A deleted CELL clears references accumulated from
   earlier sources. Moved references are indexed once per content index. */
enum mw_esm3_result mw_esm3_cell_refs_collect(
    const mw_esm3_index *index, const char *fallback_esm_path,
    const char *cell_name, int32_t grid_x, int32_t grid_y,
    int find_by_grid, mw_esm3_cell_ref *references,
    uint32_t reference_capacity, uint32_t *reference_count);
/* Fast interaction path: collects the winning CELL refs without scanning the
   global moved-reference cache. */
enum mw_esm3_result mw_esm3_cell_refs_collect_base(
    const mw_esm3_index *index, const char *fallback_esm_path,
    const char *cell_name, int32_t grid_x, int32_t grid_y,
    int find_by_grid, mw_esm3_cell_ref *references,
    uint32_t reference_capacity, uint32_t *reference_count);

#ifdef __cplusplus
}
#endif

#endif
