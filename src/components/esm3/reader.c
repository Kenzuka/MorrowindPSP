#include "components/esm3/reader.h"
#include "components/physics/pathgrid.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TES3_RECORD_HEADER_SIZE 16u
#define ESM_SUBRECORD_HEADER_SIZE 8u
#define ESM_INDEX_HEADER_SIZE 32u
#define ESM_INDEX_ENTRY_SIZE 16u
#define ESM_INDEX_VERSION 1u
#define CONTENT_LIST_HEADER_SIZE 12u
#define CONTENT_LIST_VERSION_LEGACY 2u
#define CONTENT_LIST_VERSION 3u
#define CONTENT_LIST_HEADER_SIZE_V3 16u
#define PATHGRID_CACHE_LIMIT 8192u
#define LAND_CACHE_LIMIT 8192u
#define LTEX_CACHE_LIMIT 4096u
#define MOVE_CACHE_CELL_SCAN_LIMIT 256u

static int magic_id_equal(const char *left, const char *right)
{
    if (left == NULL || right == NULL) return 0;
    while (*left != '\0' && *right != '\0') {
        unsigned char a = (unsigned char)*left++;
        unsigned char b = (unsigned char)*right++;
        if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + ('a' - 'A'));
        if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + ('a' - 'A'));
        if (a != b) return 0;
    }
    return *left == '\0' && *right == '\0';
}

static const unsigned char ESM_INDEX_MAGIC[8] = {
    'M', 'W', 'E', 'S', 'M', 'I', 'D', 'X'
};
static const unsigned char CONTENT_LIST_MAGIC[4] = {'M', 'C', 'L', '2'};

typedef struct mw_esm3_move_cache {
    uint32_t count;
    uint32_t capacity;
    uint32_t built;
    mw_esm3_cell_ref *references;
} mw_esm3_move_cache;

typedef struct mw_esm3_content_source {
    char path[MW_ESM3_CONTENT_PATH_CAPACITY];
    char name[MW_ESM3_CONTENT_NAME_CAPACITY];
    uint32_t parent_file_count;
    uint32_t parent_file_indices[MW_ESM3_CONTENT_MAX_SOURCES];
    mw_esm3_index index;
} mw_esm3_content_source;

typedef struct mw_esm3_content_sources {
    uint32_t count;
    mw_esm3_content_source entries[];
} mw_esm3_content_sources;

typedef struct mw_esm3_pathgrid_cache_entry {
    mw_esm3_index_entry source;
    char cell_name[MW_ESM3_CELL_NAME_CAPACITY];
    int32_t grid_x;
    int32_t grid_y;
} mw_esm3_pathgrid_cache_entry;

typedef struct mw_esm3_pathgrid_cache {
    uint32_t count;
    uint32_t capacity;
    mw_esm3_pathgrid_cache_entry *entries;
} mw_esm3_pathgrid_cache;

typedef struct mw_esm3_land_cache_entry {
    mw_esm3_index_entry source;
    int32_t grid_x;
    int32_t grid_y;
    int deleted;
} mw_esm3_land_cache_entry;

typedef struct mw_esm3_land_cache {
    uint32_t count;
    uint32_t capacity;
    mw_esm3_land_cache_entry *entries;
} mw_esm3_land_cache;

typedef struct mw_esm3_ltex_cache_entry {
    uint32_t plugin_index;
    uint32_t texture_index;
    char record_id[MW_ESM3_LTEX_STRING_CAPACITY];
    char texture_path[MW_ESM3_LTEX_STRING_CAPACITY];
    int deleted;
} mw_esm3_ltex_cache_entry;

typedef struct mw_esm3_ltex_cache {
    uint32_t count;
    uint32_t capacity;
    mw_esm3_ltex_cache_entry *entries;
} mw_esm3_ltex_cache;

static mw_esm3_content_sources *content_sources(const mw_esm3_index *index)
{
    return index == NULL ? NULL :
        (mw_esm3_content_sources *)index->content_sources;
}

static uint32_t read_u32_le(const unsigned char bytes[4])
{
    return (uint32_t)bytes[0]
        | ((uint32_t)bytes[1] << 8)
        | ((uint32_t)bytes[2] << 16)
        | ((uint32_t)bytes[3] << 24);
}

static int read_exact(FILE *file, void *buffer, size_t size)
{
    return fread(buffer, 1, size, file) == size;
}

static const char *content_file_name(const char *path)
{
    const char *name = path;
    const char *cursor;
    for (cursor = path; *cursor != '\0'; ++cursor) {
        if (*cursor == '/' || *cursor == '\\') name = cursor + 1;
    }
    return name;
}

static int content_name_equal(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0') {
        unsigned char a = (unsigned char)*left++;
        unsigned char b = (unsigned char)*right++;
        if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + ('a' - 'A'));
        if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + ('a' - 'A'));
        if (a != b) return 0;
    }
    return *left == '\0' && *right == '\0';
}

static void adjust_reference_number(uint32_t raw_reference_number,
                                    uint32_t current_file_index,
                                    const uint32_t *parent_file_indices,
                                    uint32_t parent_file_count,
                                    uint32_t *reference_number,
                                    uint32_t *content_file_index)
{
    uint32_t local = (raw_reference_number & 0xFF000000u) >> 24;
    if (local != 0 && local <= parent_file_count) {
        *reference_number = raw_reference_number & 0x00FFFFFFu;
        *content_file_index = parent_file_indices[local - 1];
    } else {
        *reference_number = raw_reference_number;
        *content_file_index = current_file_index;
    }
}

static enum mw_esm3_result validate_content_master_order(
    mw_esm3_content_sources *sources)
{
    uint32_t i;
    for (i = 0; i < sources->count; ++i) {
        FILE *file = fopen(sources->entries[i].path, "rb");
        unsigned char record_header[TES3_RECORD_HEADER_SIZE];
        uint32_t remaining;
        enum mw_esm3_result result = MW_ESM3_OK;
        if (file == NULL) return MW_ESM3_IO_ERROR;
        if (!read_exact(file, record_header, sizeof(record_header))
            || memcmp(record_header, "TES3", 4) != 0) {
            fclose(file);
            return MW_ESM3_BAD_FORMAT;
        }
        remaining = read_u32_le(record_header + 4);
        if (sources->entries[i].index.source_size < TES3_RECORD_HEADER_SIZE
            || remaining > sources->entries[i].index.source_size
                - TES3_RECORD_HEADER_SIZE) {
            fclose(file);
            return MW_ESM3_TRUNCATED;
        }
        while (remaining != 0) {
            unsigned char subrecord_header[ESM_SUBRECORD_HEADER_SIZE];
            uint32_t subrecord_size;
            if (remaining < ESM_SUBRECORD_HEADER_SIZE
                || !read_exact(file, subrecord_header, sizeof(subrecord_header))) {
                result = MW_ESM3_TRUNCATED;
                break;
            }
            remaining -= ESM_SUBRECORD_HEADER_SIZE;
            subrecord_size = read_u32_le(subrecord_header + 4);
            if (subrecord_size > remaining) {
                result = MW_ESM3_TRUNCATED;
                break;
            }
            if (memcmp(subrecord_header, "MAST", 4) == 0) {
                char master[MW_ESM3_CONTENT_NAME_CAPACITY];
                const char *master_name;
                uint32_t prior;
                int found = 0;
                if (subrecord_size == 0 || subrecord_size > sizeof(master)
                    || !read_exact(file, master, subrecord_size)
                    || master[subrecord_size - 1] != '\0'
                    || memchr(master, '\0', subrecord_size - 1) != NULL) {
                    result = MW_ESM3_BAD_FORMAT;
                    break;
                }
                master_name = content_file_name(master);
                for (prior = 0; prior < i; ++prior) {
                    if (content_name_equal(master_name,
                            sources->entries[prior].name)) {
                        uint32_t parent;
                        for (parent = 0;
                             parent < sources->entries[i].parent_file_count;
                             ++parent) {
                            if (sources->entries[i].parent_file_indices[parent]
                                == prior) {
                                result = MW_ESM3_INDEX_BAD_FORMAT;
                                break;
                            }
                        }
                        if (result != MW_ESM3_OK) break;
                        if (sources->entries[i].parent_file_count
                            >= MW_ESM3_CONTENT_MAX_SOURCES) {
                            result = MW_ESM3_INDEX_BAD_FORMAT;
                            break;
                        }
                        sources->entries[i].parent_file_indices[
                            sources->entries[i].parent_file_count++] = prior;
                        found = 1;
                        break;
                    }
                }
                if (!found && result == MW_ESM3_OK) {
                    result = MW_ESM3_INDEX_BAD_FORMAT;
                    break;
                }
                if (result != MW_ESM3_OK) break;
            } else if (fseek(file, (long)subrecord_size, SEEK_CUR) != 0) {
                result = MW_ESM3_TRUNCATED;
                break;
            }
            remaining -= subrecord_size;
        }
        fclose(file);
        if (result != MW_ESM3_OK) return result;
    }
    return MW_ESM3_OK;
}

static int seek_index_entry(FILE *file, uint32_t entry_number)
{
    unsigned long offset = ESM_INDEX_HEADER_SIZE
        + (unsigned long)entry_number * ESM_INDEX_ENTRY_SIZE;
    return fseek(file, (long)offset, SEEK_SET) == 0;
}

static enum mw_esm3_result read_index_entry(FILE *file,
                                            uint32_t entry_number,
                                            mw_esm3_index_entry *entry)
{
    unsigned char bytes[ESM_INDEX_ENTRY_SIZE];

    if (!seek_index_entry(file, entry_number)
        || !read_exact(file, bytes, sizeof(bytes))) {
        return MW_ESM3_INDEX_BAD_FORMAT;
    }
    memcpy(entry->tag, bytes, 4);
    entry->record_offset = read_u32_le(bytes + 4);
    entry->data_size = read_u32_le(bytes + 8);
    entry->flags = read_u32_le(bytes + 12);
    entry->source_index = 0;
    return MW_ESM3_OK;
}

enum mw_esm3_result mw_esm3_index_open(mw_esm3_index *index,
                                       const char *esm_path,
                                       const char *index_path)
{
    unsigned char header[ESM_INDEX_HEADER_SIZE];
    unsigned char source_header[4];
    uint32_t entry_size;
    uint32_t reserved;
    unsigned long expected_index_size;
    long source_size;
    long index_size;
    FILE *source = NULL;
    FILE *stream = NULL;
    enum mw_esm3_result result = MW_ESM3_INDEX_BAD_FORMAT;

    if (index == NULL || esm_path == NULL || index_path == NULL) {
        return MW_ESM3_IO_ERROR;
    }
    index->stream = NULL;
    index->content_sources = NULL;
    index->move_cache = NULL;
    index->pathgrid_cache = NULL;
    index->land_cache = NULL;
    index->ltex_cache = NULL;
    index->record_count = 0;
    index->source_size = 0;
    index->source_crc32 = 0;
    index->encoding = MW_ESM3_ENCODING_WIN1252;
    index->source_path[0] = '\0';

    stream = fopen(index_path, "rb");
    source = fopen(esm_path, "rb");
    if (stream == NULL || source == NULL) {
        result = MW_ESM3_IO_ERROR;
        goto done;
    }
    if (!read_exact(stream, header, sizeof(header))) {
        goto done;
    }
    if (memcmp(header, ESM_INDEX_MAGIC, sizeof(ESM_INDEX_MAGIC)) != 0
        || read_u32_le(header + 8) != ESM_INDEX_VERSION) {
        goto done;
    }

    entry_size = read_u32_le(header + 12);
    index->record_count = read_u32_le(header + 16);
    index->source_size = read_u32_le(header + 20);
    index->source_crc32 = read_u32_le(header + 24);
    if (strlen(esm_path) >= sizeof(index->source_path)) goto done;
    strcpy(index->source_path, esm_path);
    reserved = read_u32_le(header + 28);
    if (entry_size != ESM_INDEX_ENTRY_SIZE || reserved != 0
        || index->record_count > (0xFFFFFFFFu - ESM_INDEX_HEADER_SIZE) / ESM_INDEX_ENTRY_SIZE) {
        goto done;
    }

    if (fseek(stream, 0, SEEK_END) != 0 || (index_size = ftell(stream)) < 0
        || fseek(source, 0, SEEK_END) != 0 || (source_size = ftell(source)) < 0
        || fseek(source, 0, SEEK_SET) != 0
        || !read_exact(source, source_header, sizeof(source_header))) {
        result = MW_ESM3_IO_ERROR;
        goto done;
    }

    expected_index_size = ESM_INDEX_HEADER_SIZE
        + (unsigned long)index->record_count * ESM_INDEX_ENTRY_SIZE;
    if ((unsigned long)index_size != expected_index_size
        || (unsigned long)source_size != index->source_size
        || memcmp(source_header, "TES3", 4) != 0) {
        result = MW_ESM3_INDEX_STALE;
        goto done;
    }

    index->stream = stream;
    stream = NULL;
    result = MW_ESM3_OK;

done:
    if (source != NULL) {
        fclose(source);
    }
    if (stream != NULL) {
        fclose(stream);
    }
    if (result != MW_ESM3_OK) {
        index->record_count = 0;
        index->source_size = 0;
        index->source_crc32 = 0;
    }
    return result;
}

static int valid_content_relative_path(const char *path)
{
    const char *segment = path;
    const char *cursor = path;

    if (path == NULL || path[0] == '\0' || path[0] == '/' || path[0] == '\\')
        return 0;
    while (*cursor != '\0') {
        if (*cursor == ':' || *cursor == '\\') return 0;
        if (*cursor == '/') {
            if (cursor - segment == 2 && segment[0] == '.' && segment[1] == '.')
                return 0;
            segment = cursor + 1;
        }
        cursor++;
    }
    if (cursor - segment == 2 && segment[0] == '.' && segment[1] == '.')
        return 0;
    return 1;
}

enum mw_esm3_result mw_esm3_content_list_open(mw_esm3_index *index,
                                               const char *data_root,
                                               const char *manifest_path)
{
    unsigned char header[CONTENT_LIST_HEADER_SIZE];
    uint32_t count;
    uint32_t encoding = MW_ESM3_ENCODING_WIN1252;
    uint32_t version;
    uint32_t header_size;
    uint32_t i;
    FILE *manifest = NULL;
    mw_esm3_content_sources *sources = NULL;
    enum mw_esm3_result result = MW_ESM3_INDEX_BAD_FORMAT;
    size_t root_length;

    if (index == NULL || data_root == NULL || manifest_path == NULL)
        return MW_ESM3_IO_ERROR;
    index->stream = NULL;
    index->content_sources = NULL;
    index->move_cache = NULL;
    index->pathgrid_cache = NULL;
    index->land_cache = NULL;
    index->ltex_cache = NULL;
    index->record_count = 0;
    index->source_size = 0;
    index->source_crc32 = 0;
    index->encoding = MW_ESM3_ENCODING_WIN1252;
    index->source_path[0] = '\0';

    manifest = fopen(manifest_path, "rb");
    if (manifest == NULL) return MW_ESM3_IO_ERROR;
    if (!read_exact(manifest, header, sizeof(header))) goto done;
    version = (uint32_t)header[4] | ((uint32_t)header[5] << 8);
    header_size = (uint32_t)header[6] | ((uint32_t)header[7] << 8);
    if (memcmp(header, CONTENT_LIST_MAGIC, sizeof(CONTENT_LIST_MAGIC)) != 0
        || !((version == CONTENT_LIST_VERSION_LEGACY
                && header_size == CONTENT_LIST_HEADER_SIZE)
            || (version == CONTENT_LIST_VERSION
                && header_size == CONTENT_LIST_HEADER_SIZE_V3))) {
        goto done;
    }
    count = read_u32_le(header + 8);
    if (count == 0 || count > MW_ESM3_CONTENT_MAX_SOURCES) goto done;
    if (version == CONTENT_LIST_VERSION) {
        unsigned char encoding_bytes[4];
        if (!read_exact(manifest, encoding_bytes, sizeof(encoding_bytes)))
            goto done;
        encoding = read_u32_le(encoding_bytes);
        if (encoding > MW_ESM3_ENCODING_WIN1252) goto done;
    }

    sources = (mw_esm3_content_sources *)calloc(
        1, sizeof(*sources) + (size_t)count * sizeof(sources->entries[0]));
    if (sources == NULL) {
        result = MW_ESM3_IO_ERROR;
        goto done;
    }
    sources->count = count;
    root_length = strlen(data_root);

    for (i = 0; i < count; ++i) {
        unsigned char length_bytes[4];
        uint32_t path_length;
        uint32_t name_length;
        char relative[MW_ESM3_CONTENT_PATH_CAPACITY];
        char index_path[MW_ESM3_CONTENT_PATH_CAPACITY + 8];
        size_t used;
        int needs_separator;

        if (!read_exact(manifest, length_bytes, sizeof(length_bytes))) goto done;
        path_length = (uint32_t)length_bytes[0] | ((uint32_t)length_bytes[1] << 8);
        name_length = (uint32_t)length_bytes[2] | ((uint32_t)length_bytes[3] << 8);
        if (path_length == 0 || path_length >= sizeof(relative)
            || name_length == 0
            || name_length >= sizeof(sources->entries[i].name)
            || !read_exact(manifest, relative, path_length)) goto done;
        relative[path_length] = '\0';
        if (!valid_content_relative_path(relative)) goto done;
        if (!read_exact(manifest, sources->entries[i].name, name_length)) goto done;
        sources->entries[i].name[name_length] = '\0';
        if (memchr(sources->entries[i].name, '\0', name_length) != NULL
            || strchr(sources->entries[i].name, '/') != NULL
            || strchr(sources->entries[i].name, '\\') != NULL
            || strchr(sources->entries[i].name, ':') != NULL) goto done;

        needs_separator = root_length != 0
            && data_root[root_length - 1] != '/' && data_root[root_length - 1] != '\\';
        if (snprintf(sources->entries[i].path,
                     sizeof(sources->entries[i].path), "%s%s%s", data_root,
                     needs_separator ? "/" : "", relative)
            >= (int)sizeof(sources->entries[i].path)) goto done;
        used = strlen(sources->entries[i].path);
        if (used + sizeof(".mwidx") > sizeof(index_path)) goto done;
        memcpy(index_path, sources->entries[i].path, used);
        memcpy(index_path + used, ".mwidx", sizeof(".mwidx"));

        result = mw_esm3_index_open(&sources->entries[i].index,
                                    sources->entries[i].path, index_path);
        if (result != MW_ESM3_OK) goto done;
        if (index->record_count > 0xFFFFFFFFu
                - sources->entries[i].index.record_count) {
            result = MW_ESM3_INDEX_BAD_FORMAT;
            goto done;
        }
        index->record_count += sources->entries[i].index.record_count;
    }
    if (fgetc(manifest) != EOF) {
        result = MW_ESM3_INDEX_BAD_FORMAT;
        goto done;
    }
    result = validate_content_master_order(sources);
    if (result != MW_ESM3_OK) goto done;
    index->source_size = sources->entries[0].index.source_size;
    index->source_crc32 = sources->entries[0].index.source_crc32;
    index->encoding = encoding;
    snprintf(index->source_path, sizeof(index->source_path), "%s",
             sources->entries[0].path);
    index->content_sources = sources;
    sources = NULL;
    result = MW_ESM3_OK;

done:
    if (manifest != NULL) fclose(manifest);
    if (sources != NULL) {
        for (i = 0; i < sources->count; ++i)
            mw_esm3_index_close(&sources->entries[i].index);
        free(sources);
    }
    if (result != MW_ESM3_OK) {
        index->record_count = 0;
        index->source_size = 0;
        index->source_crc32 = 0;
    }
    return result;
}

const char *mw_esm3_content_first_path(const mw_esm3_index *index)
{
    mw_esm3_content_sources *sources = content_sources(index);
    return sources == NULL || sources->count == 0
        ? NULL : sources->entries[0].path;
}

const char *mw_esm3_index_source_path(const mw_esm3_index *index,
                                     uint32_t source_index)
{
    mw_esm3_content_sources *sources = content_sources(index);
    if (sources == NULL)
        return index != NULL && index->stream != NULL && source_index == 0
            ? index->source_path : NULL;
    if (source_index >= sources->count) return NULL;
    return sources->entries[source_index].path;
}

uint32_t mw_esm3_content_source_count(const mw_esm3_index *index)
{
    mw_esm3_content_sources *sources = content_sources(index);
    return sources == NULL ? (index != NULL && index->stream != NULL ? 1u : 0u)
                           : sources->count;
}

void mw_esm3_index_close(mw_esm3_index *index)
{
    uint32_t i;
    mw_esm3_content_sources *sources;

    if (index == NULL) {
        return;
    }
    sources = content_sources(index);
    if (sources != NULL) {
        for (i = 0; i < sources->count; ++i)
            mw_esm3_index_close(&sources->entries[i].index);
        free(sources);
    }
    if (index->move_cache != NULL) {
        mw_esm3_move_cache *cache =
            (mw_esm3_move_cache *)index->move_cache;
        free(cache->references);
        free(cache);
    }
    if (index->pathgrid_cache != NULL) {
        mw_esm3_pathgrid_cache *cache =
            (mw_esm3_pathgrid_cache *)index->pathgrid_cache;
        free(cache->entries);
        free(cache);
    }
    if (index->land_cache != NULL) {
        mw_esm3_land_cache *cache = (mw_esm3_land_cache *)index->land_cache;
        free(cache->entries);
        free(cache);
    }
    if (index->ltex_cache != NULL) {
        mw_esm3_ltex_cache *cache = (mw_esm3_ltex_cache *)index->ltex_cache;
        free(cache->entries);
        free(cache);
    }
    if (index->stream != NULL) {
        fclose((FILE *)index->stream);
    }
    index->stream = NULL;
    index->content_sources = NULL;
    index->move_cache = NULL;
    index->pathgrid_cache = NULL;
    index->land_cache = NULL;
    index->ltex_cache = NULL;
    index->record_count = 0;
    index->source_size = 0;
    index->source_crc32 = 0;
    index->encoding = MW_ESM3_ENCODING_WIN1252;
}

static enum mw_esm3_result index_find_single(const mw_esm3_index *index,
                                              const char tag[4],
                                              mw_esm3_index_range *range)
{
    uint32_t low = 0;
    uint32_t high;
    uint32_t first;
    mw_esm3_index_entry entry;
    FILE *stream;

    if (index == NULL || index->stream == NULL || tag == NULL || range == NULL) {
        return MW_ESM3_IO_ERROR;
    }
    stream = (FILE *)index->stream;
    high = index->record_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        if (read_index_entry(stream, middle, &entry) != MW_ESM3_OK) {
            return MW_ESM3_INDEX_BAD_FORMAT;
        }
        if (memcmp(entry.tag, tag, 4) < 0) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }

    if (low == index->record_count
        || read_index_entry(stream, low, &entry) != MW_ESM3_OK) {
        return low == index->record_count
            ? MW_ESM3_INDEX_NOT_FOUND : MW_ESM3_INDEX_BAD_FORMAT;
    }
    if (memcmp(entry.tag, tag, 4) != 0) {
        return MW_ESM3_INDEX_NOT_FOUND;
    }

    first = low;
    high = index->record_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        if (read_index_entry(stream, middle, &entry) != MW_ESM3_OK) {
            return MW_ESM3_INDEX_BAD_FORMAT;
        }
        if (memcmp(entry.tag, tag, 4) <= 0) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }

    range->next_entry = first;
    range->remaining = low - first;
    range->source_index = 0;
    range->source_remaining = range->remaining;
    memcpy(range->tag, tag, sizeof(range->tag));
    return MW_ESM3_OK;
}

enum mw_esm3_result mw_esm3_index_find(const mw_esm3_index *index,
                                       const char tag[4],
                                       mw_esm3_index_range *range)
{
    mw_esm3_content_sources *sources = content_sources(index);
    enum mw_esm3_result result;
    uint32_t i;

    if (sources == NULL) return index_find_single(index, tag, range);
    if (tag == NULL || range == NULL) return MW_ESM3_IO_ERROR;
    memset(range, 0, sizeof(*range));
    memcpy(range->tag, tag, sizeof(range->tag));
    for (i = 0; i < sources->count; ++i) {
        mw_esm3_index_range source_range;
        result = index_find_single(&sources->entries[i].index, tag, &source_range);
        if (result == MW_ESM3_INDEX_NOT_FOUND) continue;
        if (result != MW_ESM3_OK) return result;
        if (range->remaining > 0xFFFFFFFFu - source_range.remaining)
            return MW_ESM3_INDEX_BAD_FORMAT;
        if (range->remaining == 0) {
            range->source_index = i;
            range->next_entry = source_range.next_entry;
            range->source_remaining = source_range.remaining;
        }
        range->remaining += source_range.remaining;
    }
    return range->remaining == 0 ? MW_ESM3_INDEX_NOT_FOUND : MW_ESM3_OK;
}

static enum mw_esm3_result index_next_single(const mw_esm3_index *index,
                                              mw_esm3_index_range *range,
                                              mw_esm3_index_entry *entry)
{
    enum mw_esm3_result result;

    if (index == NULL || index->stream == NULL || range == NULL || entry == NULL) {
        return MW_ESM3_IO_ERROR;
    }
    if (range->remaining == 0) {
        return MW_ESM3_INDEX_END;
    }
    if (range->next_entry >= index->record_count) {
        return MW_ESM3_INDEX_BAD_FORMAT;
    }
    result = read_index_entry((FILE *)index->stream, range->next_entry, entry);
    if (result != MW_ESM3_OK) {
        return result;
    }
    if (entry->record_offset > index->source_size
        || index->source_size - entry->record_offset < TES3_RECORD_HEADER_SIZE
        || entry->data_size > index->source_size - entry->record_offset
            - TES3_RECORD_HEADER_SIZE) {
        return MW_ESM3_INDEX_BAD_FORMAT;
    }
    range->next_entry++;
    range->remaining--;
    range->source_remaining = range->remaining;
    return MW_ESM3_OK;
}

enum mw_esm3_result mw_esm3_index_next(const mw_esm3_index *index,
                                       mw_esm3_index_range *range,
                                       mw_esm3_index_entry *entry)
{
    mw_esm3_content_sources *sources = content_sources(index);

    if (sources == NULL) return index_next_single(index, range, entry);
    if (index == NULL || range == NULL || entry == NULL)
        return MW_ESM3_IO_ERROR;
    if (range->remaining == 0) return MW_ESM3_INDEX_END;

    while (range->source_index < sources->count) {
        mw_esm3_index *source_index = &sources->entries[range->source_index].index;
        enum mw_esm3_result result;

        if (range->source_remaining == 0) {
            mw_esm3_index_range source_range;
            range->source_index++;
            if (range->source_index >= sources->count) break;
            source_index = &sources->entries[range->source_index].index;
            result = index_find_single(source_index, range->tag, &source_range);
            if (result == MW_ESM3_INDEX_NOT_FOUND) continue;
            if (result != MW_ESM3_OK) return result;
            range->next_entry = source_range.next_entry;
            range->source_remaining = source_range.remaining;
        }
        if (range->next_entry >= source_index->record_count)
            return MW_ESM3_INDEX_BAD_FORMAT;
        result = read_index_entry((FILE *)source_index->stream,
                                  range->next_entry, entry);
        if (result != MW_ESM3_OK) return result;
        if (entry->record_offset > source_index->source_size
            || source_index->source_size - entry->record_offset
                < TES3_RECORD_HEADER_SIZE
            || entry->data_size > source_index->source_size
                - entry->record_offset - TES3_RECORD_HEADER_SIZE)
            return MW_ESM3_INDEX_BAD_FORMAT;
        entry->source_index = range->source_index;
        range->next_entry++;
        range->source_remaining--;
        range->remaining--;
        return MW_ESM3_OK;
    }
    return MW_ESM3_INDEX_END;
}

static enum mw_esm3_result index_find_model_for_tags(
    const mw_esm3_index *index, const char *object_id,
    char *model_path, size_t model_path_capacity,
    const char tags[][4], size_t tag_count)
{
    mw_esm3_index_range range;
    mw_esm3_index_entry entry;
    enum mw_esm3_result result;
    int found = 0;
    char winning_path[MW_ESM3_LTEX_STRING_CAPACITY];
    if (index == NULL || object_id == NULL || object_id[0] == '\0'
        || model_path == NULL || model_path_capacity == 0)
        return MW_ESM3_IO_ERROR;
    model_path[0] = '\0';
    mw_esm3_index_entry winner = {0};
    int have_winner = 0;
    void *reader = NULL;
    mw_esm3_content_sources *sources = content_sources(index);
    uint32_t source = mw_esm3_content_source_count(index);
    if (source == 0) return MW_ESM3_IO_ERROR;
    while (source != 0 && !have_winner) {
        --source;
        const mw_esm3_index *plugin = sources == NULL
            ? index : &sources->entries[source].index;
        for (size_t type = 0; type < tag_count; ++type) {
            result = index_find_single(plugin, tags[type], &range);
            if (result == MW_ESM3_INDEX_NOT_FOUND) continue;
            if (result != MW_ESM3_OK) goto done;
            if (reader == NULL) {
                const char *path = mw_esm3_index_source_path(index, source);
                if (path == NULL) {
                    result = MW_ESM3_INDEX_BAD_FORMAT;
                    goto done;
                }
                result = mw_openmw_esm3_placed_reader_open(path, index->encoding, &reader);
                if (result != MW_ESM3_OK) goto done;
            }
            while ((result = index_next_single(plugin, &range, &entry)) == MW_ESM3_OK) {
                char candidate[MW_ESM3_LTEX_STRING_CAPACITY];
                int deleted = 0;
                if (have_winner && entry.record_offset <= winner.record_offset) continue;
                result = mw_openmw_esm3_read_placed_model(reader, &entry,
                    object_id, candidate, sizeof(candidate), &deleted);
                if (result == MW_ESM3_INDEX_NOT_FOUND) continue;
                if (result != MW_ESM3_OK) goto done;
                winner = entry;
                have_winner = 1;
                found = !deleted;
                if (!deleted) strcpy(winning_path, candidate);
            }
            if (result != MW_ESM3_INDEX_END) goto done;
        }
        mw_openmw_esm3_placed_reader_close(reader);
        reader = NULL;
    }
    result = MW_ESM3_OK;
done:
    mw_openmw_esm3_placed_reader_close(reader);
    if (result != MW_ESM3_OK) return result;
    if (!found) return MW_ESM3_INDEX_NOT_FOUND;
    if (strlen(winning_path) >= model_path_capacity) return MW_ESM3_LIMIT;
    strcpy(model_path, winning_path);
    return MW_ESM3_OK;
}

enum mw_esm3_result mw_esm3_index_find_placed_model(
    const mw_esm3_index *index, const char *object_id,
    char *model_path, size_t model_path_capacity)
{
    static const char tags[][4] = {
        {'S', 'T', 'A', 'T'}, {'A', 'C', 'T', 'I'}, {'D', 'O', 'O', 'R'},
        {'C', 'O', 'N', 'T'}, {'L', 'I', 'G', 'H'},
        {'A', 'L', 'C', 'H'}, {'A', 'P', 'P', 'A'}, {'A', 'R', 'M', 'O'},
        {'B', 'O', 'O', 'K'}, {'C', 'L', 'O', 'T'}, {'I', 'N', 'G', 'R'},
        {'L', 'O', 'C', 'K'}, {'M', 'I', 'S', 'C'}, {'P', 'R', 'O', 'B'},
        {'R', 'E', 'P', 'A'}, {'W', 'E', 'A', 'P'}
    };
    return index_find_model_for_tags(index, object_id, model_path,
        model_path_capacity, tags, sizeof(tags) / sizeof(tags[0]));
}

enum mw_esm3_result mw_esm3_index_find_creature_model(
    const mw_esm3_index *index, const char *object_id,
    char *model_path, size_t model_path_capacity)
{
    static const char tags[][4] = {{'C', 'R', 'E', 'A'}};
    return index_find_model_for_tags(index, object_id, model_path,
        model_path_capacity, tags, sizeof(tags) / sizeof(tags[0]));
}

typedef enum mw_esm3_result (*mw_esm3_magic_reader)(
    void *state, const mw_esm3_index_entry *entry, const char *record_id,
    void *record, int *deleted);

static enum mw_esm3_result index_find_magic_record(
    const mw_esm3_index *index, const char tag[4], const char *record_id,
    mw_esm3_magic_reader read_record, void *record)
{
    mw_esm3_content_sources *sources;
    uint32_t source;
    enum mw_esm3_result result = MW_ESM3_INDEX_NOT_FOUND;
    int found = 0;
    int winner_deleted = 0;
    void *reader = NULL;

    if (index == NULL || record_id == NULL || record_id[0] == '\0'
        || read_record == NULL || record == NULL)
        return MW_ESM3_IO_ERROR;
    sources = content_sources(index);
    source = mw_esm3_content_source_count(index);
    if (source == 0) return MW_ESM3_IO_ERROR;

    while (source != 0) {
        const mw_esm3_index *plugin;
        mw_esm3_index_range range;
        mw_esm3_index_entry entry;

        --source;
        plugin = sources == NULL ? index : &sources->entries[source].index;
        result = index_find_single(plugin, tag, &range);
        if (result == MW_ESM3_INDEX_NOT_FOUND) continue;
        if (result != MW_ESM3_OK) goto done;
        if (reader == NULL) {
            const char *path = mw_esm3_index_source_path(index, source);
            if (path == NULL) { result = MW_ESM3_INDEX_BAD_FORMAT; goto done; }
            result = mw_openmw_esm3_placed_reader_open(path,
                index->encoding, &reader);
            if (result != MW_ESM3_OK) goto done;
        }
        while ((result = index_next_single(plugin, &range, &entry))
               == MW_ESM3_OK) {
            int deleted = 0;
            result = read_record(reader, &entry, record_id, record, &deleted);
            if (result == MW_ESM3_INDEX_NOT_FOUND) continue;
            if (result != MW_ESM3_OK) goto done;
            found = 1;
            winner_deleted = deleted;
        }
        if (result != MW_ESM3_INDEX_END) goto done;
        mw_openmw_esm3_placed_reader_close(reader);
        reader = NULL;
        if (found) {
            result = winner_deleted ? MW_ESM3_INDEX_NOT_FOUND : MW_ESM3_OK;
            goto done;
        }
        result = MW_ESM3_INDEX_NOT_FOUND;
    }
    result = MW_ESM3_INDEX_NOT_FOUND;
done:
    mw_openmw_esm3_placed_reader_close(reader);
    return result;
}

static enum mw_esm3_result read_spell_record(
    void *state, const mw_esm3_index_entry *entry, const char *record_id,
    void *record, int *deleted)
{
    return mw_openmw_esm3_read_spell(state, entry, record_id,
        (mw_esm3_spell_record *)record, deleted);
}

static enum mw_esm3_result read_enchantment_record(
    void *state, const mw_esm3_index_entry *entry, const char *record_id,
    void *record, int *deleted)
{
    return mw_openmw_esm3_read_enchantment(state, entry, record_id,
        (mw_esm3_enchantment_record *)record, deleted);
}

static enum mw_esm3_result read_magic_effect_record(
    void *state, const mw_esm3_index_entry *entry, const char *record_id,
    void *record, int *deleted)
{
    return mw_openmw_esm3_read_magic_effect(state, entry, record_id,
        (mw_esm3_magic_effect_record *)record, deleted);
}

static enum mw_esm3_result read_race_record(
    void *state, const mw_esm3_index_entry *entry, const char *record_id,
    void *record, int *deleted)
{
    return mw_openmw_esm3_read_race(state, entry, record_id,
        (mw_esm3_race_record *)record, deleted);
}

enum mw_esm3_result mw_esm3_index_find_spell(
    const mw_esm3_index *index, const char *spell_id,
    mw_esm3_spell_record *spell)
{
    static const char tag[4] = {'S', 'P', 'E', 'L'};
    if (spell == NULL) return MW_ESM3_IO_ERROR;
    memset(spell, 0, sizeof(*spell));
    return index_find_magic_record(index, tag, spell_id,
        read_spell_record, spell);
}

enum mw_esm3_result mw_esm3_index_find_enchantment(
    const mw_esm3_index *index, const char *enchantment_id,
    mw_esm3_enchantment_record *enchantment)
{
    static const char tag[4] = {'E', 'N', 'C', 'H'};
    if (enchantment == NULL) return MW_ESM3_IO_ERROR;
    memset(enchantment, 0, sizeof(*enchantment));
    return index_find_magic_record(index, tag, enchantment_id,
        read_enchantment_record, enchantment);
}

enum mw_esm3_result mw_esm3_index_find_magic_effect(
    const mw_esm3_index *index, const char *effect_id,
    mw_esm3_magic_effect_record *effect)
{
    static const char tag[4] = {'M', 'G', 'E', 'F'};
    if (effect == NULL) return MW_ESM3_IO_ERROR;
    memset(effect, 0, sizeof(*effect));
    return index_find_magic_record(index, tag, effect_id,
        read_magic_effect_record, effect);
}

enum mw_esm3_result mw_esm3_index_find_race(
    const mw_esm3_index *index, const char *race_id,
    mw_esm3_race_record *race)
{
    static const char tag[4] = {'R', 'A', 'C', 'E'};
    if (race == NULL) return MW_ESM3_IO_ERROR;
    memset(race, 0, sizeof(*race));
    return index_find_magic_record(index, tag, race_id,
        read_race_record, race);
}

enum mw_esm3_result mw_esm3_index_collect_birthsigns(
    const mw_esm3_index *index,
    mw_esm3_birthsign_record *birthsigns, uint32_t capacity,
    uint32_t *count)
{
    static const char tag[4] = {'B', 'S', 'G', 'N'};
    mw_esm3_content_sources *sources;
    uint32_t source, output_count = 0;
    enum mw_esm3_result result = MW_ESM3_OK;

    if (count == NULL) return MW_ESM3_IO_ERROR;
    *count = 0;
    if (index == NULL || (capacity != 0 && birthsigns == NULL))
        return MW_ESM3_IO_ERROR;
    sources = content_sources(index);
    source = mw_esm3_content_source_count(index);
    if (source == 0) return MW_ESM3_IO_ERROR;

    for (source = 0; source < mw_esm3_content_source_count(index); ++source) {
        const mw_esm3_index *plugin = sources == NULL
            ? index : &sources->entries[source].index;
        mw_esm3_index_range range;
        mw_esm3_index_entry entry;
        void *reader = NULL;

        result = index_find_single(plugin, tag, &range);
        if (result == MW_ESM3_INDEX_NOT_FOUND) continue;
        if (result != MW_ESM3_OK) goto done;
        {
            const char *path = mw_esm3_index_source_path(index, source);
            if (path == NULL) { result = MW_ESM3_INDEX_BAD_FORMAT; goto done; }
            result = mw_openmw_esm3_placed_reader_open(path,
                index->encoding, &reader);
            if (result != MW_ESM3_OK) goto done;
        }
        while ((result = index_next_single(plugin, &range, &entry))
               == MW_ESM3_OK) {
            mw_esm3_birthsign_record parsed;
            uint32_t i;
            int deleted = 0;
            result = mw_openmw_esm3_read_birthsign(reader, &entry,
                &parsed, &deleted);
            if (result != MW_ESM3_OK) goto done;
            for (i = 0; i < output_count; ++i)
                if (strcmp(birthsigns[i].id, parsed.id) == 0)
                    break;
            if (deleted) {
                if (i < output_count) {
                    memmove(&birthsigns[i], &birthsigns[i + 1],
                        (output_count - i - 1) * sizeof(birthsigns[0]));
                    --output_count;
                }
            } else if (i < output_count) {
                birthsigns[i] = parsed;
            } else {
                if (output_count >= capacity) {
                    result = MW_ESM3_LIMIT;
                    goto done;
                }
                birthsigns[output_count++] = parsed;
            }
        }
        if (result != MW_ESM3_INDEX_END) goto done;
        mw_openmw_esm3_placed_reader_close(reader);
        reader = NULL;
        continue;
done:
        mw_openmw_esm3_placed_reader_close(reader);
        return result;
    }
    *count = output_count;
    return MW_ESM3_OK;
}

enum mw_esm3_result mw_esm3_index_visit_spells(
    const mw_esm3_index *index, const char *const *ids, uint32_t id_count,
    mw_esm3_spell_visit visit, void *user, uint32_t *visited)
{
    static const char tag[4] = {'S', 'P', 'E', 'L'};
    mw_esm3_content_sources *sources;
    uint32_t source;
    enum mw_esm3_result result = MW_ESM3_OK;

    if (visited != NULL) *visited = 0;
    if (index == NULL || ids == NULL || id_count == 0 || visit == NULL)
        return MW_ESM3_IO_ERROR;
    sources = content_sources(index);
    for (source = 0; source < mw_esm3_content_source_count(index); ++source) {
        const mw_esm3_index *plugin = sources == NULL
            ? index : &sources->entries[source].index;
        const char *path;
        mw_esm3_index_range range;
        mw_esm3_index_entry entry;
        void *reader = NULL;

        result = index_find_single(plugin, tag, &range);
        if (result == MW_ESM3_INDEX_NOT_FOUND) continue;
        if (result != MW_ESM3_OK) goto done;
        path = mw_esm3_index_source_path(index, source);
        if (path == NULL) { result = MW_ESM3_INDEX_BAD_FORMAT; goto done; }
        result = mw_openmw_esm3_placed_reader_open(path, index->encoding,
                                                   &reader);
        if (result != MW_ESM3_OK) goto done;
        while ((result = index_next_single(plugin, &range, &entry))
               == MW_ESM3_OK) {
            mw_esm3_spell_record parsed;
            char parsed_id[MW_ESM3_MAGIC_ID_CAPACITY];
            int deleted = 0;
            uint32_t i;
            result = mw_openmw_esm3_read_spell_any(reader, &entry, parsed_id,
                sizeof(parsed_id), &parsed, &deleted);
            if (result != MW_ESM3_OK) goto done;
            if (deleted) continue;
            for (i = 0; i < id_count; ++i) {
                if (magic_id_equal(ids[i], parsed_id)) {
                    visit(user, parsed_id, &parsed);
                    if (visited != NULL) ++*visited;
                    break;
                }
            }
        }
        if (result != MW_ESM3_INDEX_END) goto done;
        mw_openmw_esm3_placed_reader_close(reader);
        reader = NULL;
        continue;
done:
        mw_openmw_esm3_placed_reader_close(reader);
        return result;
    }
    return MW_ESM3_OK;
}

enum mw_esm3_result mw_esm3_index_find_placed_name(
    const mw_esm3_index *index, const char *object_id,
    char *display_name, size_t display_name_capacity)
{
    static const char tags[][4] = {
        {'S','T','A','T'}, {'A','C','T','I'}, {'D','O','O','R'},
        {'C','O','N','T'}, {'L','I','G','H'}, {'A','L','C','H'},
        {'A','P','P','A'}, {'A','R','M','O'}, {'B','O','O','K'},
        {'C','L','O','T'}, {'I','N','G','R'}, {'L','O','C','K'},
        {'M','I','S','C'}, {'P','R','O','B'}, {'R','E','P','A'},
        {'W','E','A','P'}, {'C','R','E','A'}
    };
    if (index == NULL || object_id == NULL || display_name == NULL
        || display_name_capacity == 0) return MW_ESM3_IO_ERROR;
    display_name[0] = '\0';
    mw_esm3_content_sources *sources = content_sources(index);
    uint32_t source = mw_esm3_content_source_count(index);
    if (source == 0) return MW_ESM3_IO_ERROR;
    mw_esm3_index_entry winner = {0};
    int have_winner = 0, deleted_winner = 0;
    char winning_name[MW_ESM3_LTEX_STRING_CAPACITY] = "";
    void *reader = NULL;
    enum mw_esm3_result result = MW_ESM3_OK;
    while (source != 0 && !have_winner) {
        --source;
        const mw_esm3_index *plugin = sources == NULL ? index : &sources->entries[source].index;
        for (size_t type = 0; type < sizeof(tags) / sizeof(tags[0]); ++type) {
            mw_esm3_index_range range;
            result = index_find_single(plugin, tags[type], &range);
            if (result == MW_ESM3_INDEX_NOT_FOUND) continue;
            if (result != MW_ESM3_OK) goto name_done;
            if (reader == NULL) {
                const char *path = mw_esm3_index_source_path(index, source);
                if (path == NULL) { result = MW_ESM3_INDEX_BAD_FORMAT; goto name_done; }
                result = mw_openmw_esm3_placed_reader_open(path, index->encoding, &reader);
                if (result != MW_ESM3_OK) goto name_done;
            }
            mw_esm3_index_entry entry;
            while ((result = index_next_single(plugin, &range, &entry)) == MW_ESM3_OK) {
                if (have_winner && entry.record_offset <= winner.record_offset) continue;
                char candidate[MW_ESM3_LTEX_STRING_CAPACITY];
                int deleted = 0;
                result = mw_openmw_esm3_read_placed_name(reader, &entry,
                    object_id, candidate, sizeof(candidate), &deleted);
                if (result == MW_ESM3_INDEX_NOT_FOUND) continue;
                if (result != MW_ESM3_OK) goto name_done;
                winner = entry;
                have_winner = 1;
                deleted_winner = deleted;
                strcpy(winning_name, candidate);
            }
            if (result != MW_ESM3_INDEX_END) goto name_done;
        }
        mw_openmw_esm3_placed_reader_close(reader);
        reader = NULL;
    }
    result = MW_ESM3_OK;
name_done:
    mw_openmw_esm3_placed_reader_close(reader);
    if (result != MW_ESM3_OK) return result;
    if (!have_winner || deleted_winner) return MW_ESM3_INDEX_NOT_FOUND;
    if (strlen(winning_name) >= display_name_capacity) return MW_ESM3_LIMIT;
    strcpy(display_name, winning_name);
    return MW_ESM3_OK;
}

static int esm_string_equal(const char *left, const char *right)
{
    unsigned char a;
    unsigned char b;
    if (left == NULL || right == NULL) return 0;
    do {
        a = (unsigned char)*left++;
        b = (unsigned char)*right++;
        if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + ('a' - 'A'));
        if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + ('a' - 'A'));
        if (a != b) return 0;
    } while (a != '\0');
    return 1;
}

static enum mw_esm3_result pathgrid_cache_append(
    mw_esm3_pathgrid_cache *cache,
    const mw_esm3_pathgrid_cache_entry *entry)
{
    if (cache->count >= PATHGRID_CACHE_LIMIT)
        return MW_ESM3_LIMIT;
    if (cache->count == cache->capacity) {
        uint32_t capacity = cache->capacity == 0 ? 64 : cache->capacity * 2;
        mw_esm3_pathgrid_cache_entry *grown;
        if (capacity > PATHGRID_CACHE_LIMIT) capacity = PATHGRID_CACHE_LIMIT;
        grown = (mw_esm3_pathgrid_cache_entry *)realloc(cache->entries,
            (size_t)capacity * sizeof(*cache->entries));
        if (grown == NULL) return MW_ESM3_LIMIT;
        cache->entries = grown;
        cache->capacity = capacity;
    }
    cache->entries[cache->count++] = *entry;
    return MW_ESM3_OK;
}

static enum mw_esm3_result build_pathgrid_cache(
    const mw_esm3_index *index, const char *fallback_esm_path,
    mw_esm3_pathgrid_cache **cache_out)
{
    mw_esm3_content_sources *sources = content_sources(index);
    mw_esm3_pathgrid_cache *cache;
    mw_esm3_index_range range;
    mw_esm3_index_entry entry;
    enum mw_esm3_result result;

    cache = (mw_esm3_pathgrid_cache *)calloc(1, sizeof(*cache));
    if (cache == NULL) return MW_ESM3_LIMIT;
    result = mw_esm3_index_find(index, "PGRD", &range);
    if (result == MW_ESM3_INDEX_NOT_FOUND) {
        *cache_out = cache;
        return MW_ESM3_OK;
    }
    if (result != MW_ESM3_OK) {
        free(cache);
        return result;
    }

    while ((result = mw_esm3_index_next(index, &range, &entry)) == MW_ESM3_OK)
    {
        const char *source_path = fallback_esm_path;
        mw_esm3_pathgrid_cache_entry metadata;

        memset(&metadata, 0, sizeof(metadata));
        if (sources != NULL) {
            if (entry.source_index >= sources->count) {
                result = MW_ESM3_INDEX_BAD_FORMAT;
                goto fail;
            }
            source_path = sources->entries[entry.source_index].path;
        }
        result = mw_openmw_esm3_read_pathgrid_metadata(source_path, &entry,
            index->encoding, metadata.cell_name,
            sizeof(metadata.cell_name), &metadata.grid_x, &metadata.grid_y);
        if (result != MW_ESM3_OK) goto fail;
        metadata.source = entry;
        result = pathgrid_cache_append(cache, &metadata);
        if (result != MW_ESM3_OK) goto fail;
    }
    if (result != MW_ESM3_INDEX_END) goto fail;
    *cache_out = cache;
    return MW_ESM3_OK;

fail:
    free(cache->entries);
    free(cache);
    return result;
}

enum mw_esm3_result mw_esm3_index_find_pathgrid(
    const mw_esm3_index *index, const char *fallback_esm_path,
    const char *cell_name, int is_exterior, int32_t grid_x, int32_t grid_y,
    struct mw_pathgrid *pathgrid)
{
    mw_esm3_content_sources *sources = content_sources(index);
    enum mw_esm3_result result;
    mw_esm3_pathgrid_cache *cache;
    const mw_esm3_pathgrid_cache_entry *selected = NULL;
    uint32_t i;

    if (index == NULL || pathgrid == NULL || fallback_esm_path == NULL
        || (!is_exterior && cell_name == NULL)
        || index->encoding > MW_ESM3_ENCODING_WIN1252)
        return MW_ESM3_IO_ERROR;
    cache = (mw_esm3_pathgrid_cache *)index->pathgrid_cache;
    if (cache == NULL)
    {
        result = build_pathgrid_cache(index, fallback_esm_path, &cache);
        if (result != MW_ESM3_OK) return result;
        ((mw_esm3_index *)index)->pathgrid_cache = cache;
    }
    for (i = 0; i < cache->count; ++i) {
        const mw_esm3_pathgrid_cache_entry *entry = &cache->entries[i];
        const int matches = is_exterior
            ? entry->grid_x == grid_x && entry->grid_y == grid_y
            : esm_string_equal(entry->cell_name, cell_name);
        if (matches) selected = entry;
    }
    if (selected == NULL) return MW_ESM3_INDEX_NOT_FOUND;

    {
        const char *source_path = fallback_esm_path;
        char record_cell[MW_ESM3_CELL_NAME_CAPACITY];
        int32_t record_grid_x = 0;
        int32_t record_grid_y = 0;
        if (sources != NULL) {
            if (selected->source.source_index >= sources->count)
                return MW_ESM3_INDEX_BAD_FORMAT;
            source_path = sources->entries[selected->source.source_index].path;
        }
        result = mw_openmw_esm3_read_pathgrid(source_path, &selected->source,
            index->encoding, pathgrid, record_cell, sizeof(record_cell),
            &record_grid_x, &record_grid_y);
        if (result != MW_ESM3_OK) return result;
        if (is_exterior) {
            for (i = 0; i < pathgrid->node_count; ++i) {
                pathgrid->nodes[i].position[0] += (float)grid_x * 8192.0f;
                pathgrid->nodes[i].position[1] += (float)grid_y * 8192.0f;
            }
        }
    }
    return MW_ESM3_OK;
}

static enum mw_esm3_result land_cache_append(
    mw_esm3_land_cache *cache, const mw_esm3_land_cache_entry *entry)
{
    if (cache->count >= LAND_CACHE_LIMIT) return MW_ESM3_LIMIT;
    if (cache->count == cache->capacity) {
        uint32_t capacity = cache->capacity == 0 ? 64 : cache->capacity * 2;
        mw_esm3_land_cache_entry *grown;
        if (capacity > LAND_CACHE_LIMIT) capacity = LAND_CACHE_LIMIT;
        grown = (mw_esm3_land_cache_entry *)realloc(cache->entries,
            (size_t)capacity * sizeof(*cache->entries));
        if (grown == NULL) return MW_ESM3_LIMIT;
        cache->entries = grown;
        cache->capacity = capacity;
    }
    cache->entries[cache->count++] = *entry;
    return MW_ESM3_OK;
}

static enum mw_esm3_result ltex_cache_append(
    mw_esm3_ltex_cache *cache, const mw_esm3_ltex_cache_entry *entry)
{
    if (cache->count >= LTEX_CACHE_LIMIT) return MW_ESM3_LIMIT;
    if (cache->count == cache->capacity) {
        uint32_t capacity = cache->capacity == 0 ? 32 : cache->capacity * 2;
        mw_esm3_ltex_cache_entry *grown;
        if (capacity > LTEX_CACHE_LIMIT) capacity = LTEX_CACHE_LIMIT;
        grown = (mw_esm3_ltex_cache_entry *)realloc(cache->entries,
            (size_t)capacity * sizeof(*cache->entries));
        if (grown == NULL) return MW_ESM3_LIMIT;
        cache->entries = grown;
        cache->capacity = capacity;
    }
    cache->entries[cache->count++] = *entry;
    return MW_ESM3_OK;
}

static int ltex_id_equal(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0') {
        unsigned char a = (unsigned char)*left++;
        unsigned char b = (unsigned char)*right++;
        if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + ('a' - 'A'));
        if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + ('a' - 'A'));
        if (a != b) return 0;
    }
    return *left == '\0' && *right == '\0';
}

static enum mw_esm3_result build_ltex_cache(
    const mw_esm3_index *index, const char *fallback_esm_path,
    mw_esm3_ltex_cache **cache_out)
{
    mw_esm3_content_sources *sources = content_sources(index);
    mw_esm3_ltex_cache *cache =
        (mw_esm3_ltex_cache *)calloc(1, sizeof(*cache));
    mw_esm3_index_range range;
    mw_esm3_index_entry entry;
    enum mw_esm3_result result;

    if (cache == NULL) return MW_ESM3_LIMIT;
    result = mw_esm3_index_find(index, "LTEX", &range);
    if (result == MW_ESM3_INDEX_NOT_FOUND) {
        *cache_out = cache;
        return MW_ESM3_OK;
    }
    if (result != MW_ESM3_OK) goto fail;
    while ((result = mw_esm3_index_next(index, &range, &entry)) == MW_ESM3_OK)
    {
        const char *source_path = fallback_esm_path;
        mw_esm3_ltex_cache_entry metadata = {0};
        if (sources != NULL) {
            if (entry.source_index >= sources->count) {
                result = MW_ESM3_INDEX_BAD_FORMAT;
                goto fail;
            }
            source_path = sources->entries[entry.source_index].path;
        }
        metadata.plugin_index = entry.source_index;
        result = mw_openmw_esm3_read_ltex(source_path, &entry,
            index->encoding, &metadata.texture_index, metadata.record_id,
            sizeof(metadata.record_id), metadata.texture_path,
            sizeof(metadata.texture_path), &metadata.deleted);
        if (result != MW_ESM3_OK) goto fail;
        result = ltex_cache_append(cache, &metadata);
        if (result != MW_ESM3_OK) goto fail;
    }
    if (result != MW_ESM3_INDEX_END) goto fail;
    *cache_out = cache;
    return MW_ESM3_OK;

fail:
    free(cache->entries);
    free(cache);
    return result;
}

enum mw_esm3_result mw_esm3_index_find_land_texture(
    const mw_esm3_index *index, const char *fallback_esm_path,
    uint32_t plugin_index, uint16_t texture_index,
    char *texture_path, size_t texture_path_capacity)
{
    mw_esm3_ltex_cache *cache;
    const char *mapped_id = NULL;
    const char *resolved_path = NULL;
    int path_present = 0;
    enum mw_esm3_result result;
    uint32_t i;

    if (index == NULL || fallback_esm_path == NULL || texture_path == NULL
        || texture_path_capacity == 0)
        return MW_ESM3_IO_ERROR;
    cache = (mw_esm3_ltex_cache *)index->ltex_cache;
    if (cache == NULL) {
        result = build_ltex_cache(index, fallback_esm_path, &cache);
        if (result != MW_ESM3_OK) return result;
        ((mw_esm3_index *)index)->ltex_cache = cache;
    }
    for (i = 0; i < cache->count; ++i) {
        const mw_esm3_ltex_cache_entry *entry = &cache->entries[i];
        if (entry->plugin_index == plugin_index
            && entry->texture_index == texture_index && !entry->deleted) {
            mapped_id = entry->record_id;
            break;
        }
    }
    if (mapped_id == NULL) return MW_ESM3_INDEX_NOT_FOUND;
    for (i = 0; i < cache->count; ++i) {
        const mw_esm3_ltex_cache_entry *entry = &cache->entries[i];
        if (!ltex_id_equal(entry->record_id, mapped_id)) continue;
        if (entry->deleted) {
            path_present = 0;
            resolved_path = NULL;
        } else {
            path_present = 1;
            resolved_path = entry->texture_path;
        }
    }
    if (!path_present || resolved_path == NULL || resolved_path[0] == '\0')
        return MW_ESM3_INDEX_NOT_FOUND;
    if (strlen(resolved_path) >= texture_path_capacity)
        return MW_ESM3_LIMIT;
    strcpy(texture_path, resolved_path);
    return MW_ESM3_OK;
}

static enum mw_esm3_result build_land_cache(
    const mw_esm3_index *index, const char *fallback_esm_path,
    mw_esm3_land_cache **cache_out)
{
    mw_esm3_content_sources *sources = content_sources(index);
    mw_esm3_land_cache *cache =
        (mw_esm3_land_cache *)calloc(1, sizeof(*cache));
    mw_esm3_index_range range;
    mw_esm3_index_entry entry;
    enum mw_esm3_result result;

    if (cache == NULL) return MW_ESM3_LIMIT;
    result = mw_esm3_index_find(index, "LAND", &range);
    if (result == MW_ESM3_INDEX_NOT_FOUND) {
        *cache_out = cache;
        return MW_ESM3_OK;
    }
    if (result != MW_ESM3_OK) goto fail;
    while ((result = mw_esm3_index_next(index, &range, &entry)) == MW_ESM3_OK)
    {
        const char *source_path = fallback_esm_path;
        mw_esm3_land_cache_entry metadata = {0};
        if (sources != NULL) {
            if (entry.source_index >= sources->count) {
                result = MW_ESM3_INDEX_BAD_FORMAT;
                goto fail;
            }
            source_path = sources->entries[entry.source_index].path;
        }
        result = mw_openmw_esm3_read_land(source_path, &entry, NULL,
            NULL, NULL, NULL, &metadata.grid_x, &metadata.grid_y,
            &metadata.deleted);
        if (result != MW_ESM3_OK) goto fail;
        metadata.source = entry;
        result = land_cache_append(cache, &metadata);
        if (result != MW_ESM3_OK) goto fail;
    }
    if (result != MW_ESM3_INDEX_END) goto fail;
    *cache_out = cache;
    return MW_ESM3_OK;

fail:
    free(cache->entries);
    free(cache);
    return result;
}

enum mw_esm3_result mw_esm3_index_read_land_grid(
    const mw_esm3_index *index, const char *fallback_esm_path,
    int32_t grid_x, int32_t grid_y,
    float heights[MW_ESM3_LAND_HEIGHT_COUNT],
    uint16_t textures[MW_ESM3_LAND_TEXTURE_COUNT],
    uint8_t colors[MW_ESM3_LAND_COLOR_COUNT],
    uint32_t *plugin_index, int *deleted)
{
    mw_esm3_content_sources *sources = content_sources(index);
    mw_esm3_land_cache *cache;
    const mw_esm3_land_cache_entry *selected = NULL;
    enum mw_esm3_result result;
    uint32_t i;

    if (index == NULL || fallback_esm_path == NULL || deleted == NULL
        || index->encoding > MW_ESM3_ENCODING_WIN1252)
        return MW_ESM3_IO_ERROR;
    cache = (mw_esm3_land_cache *)index->land_cache;
    if (cache == NULL) {
        result = build_land_cache(index, fallback_esm_path, &cache);
        if (result != MW_ESM3_OK) return result;
        ((mw_esm3_index *)index)->land_cache = cache;
    }
    for (i = 0; i < cache->count; ++i) {
        const mw_esm3_land_cache_entry *entry = &cache->entries[i];
        if (entry->grid_x == grid_x && entry->grid_y == grid_y)
            selected = entry;
    }
    if (selected == NULL) return MW_ESM3_INDEX_NOT_FOUND;
    *deleted = selected->deleted;
    if (*deleted) return MW_ESM3_OK;
    if (heights == NULL) return MW_ESM3_IO_ERROR;

    {
        const char *source_path = fallback_esm_path;
        int32_t parsed_x = 0;
        int32_t parsed_y = 0;
        uint32_t parsed_plugin = 0;
        int parsed_deleted = 0;
        if (sources != NULL) {
            if (selected->source.source_index >= sources->count)
                return MW_ESM3_INDEX_BAD_FORMAT;
            source_path = sources->entries[selected->source.source_index].path;
        }
        result = mw_openmw_esm3_read_land(source_path, &selected->source,
            heights, textures, colors, &parsed_plugin, &parsed_x, &parsed_y,
            &parsed_deleted);
        if (result != MW_ESM3_OK) return result;
        if (parsed_x != grid_x || parsed_y != grid_y
            || parsed_deleted != selected->deleted)
            return MW_ESM3_INDEX_STALE;
        if (plugin_index != NULL)
            *plugin_index = parsed_plugin;
    }
    return MW_ESM3_OK;
}

static enum mw_esm3_result read_cell_header_encoding(
    const char *esm_path, const mw_esm3_index_entry *entry,
    uint32_t encoding, mw_esm3_cell_header *cell)
{
    if (esm_path == NULL || entry == NULL || cell == NULL
        || encoding > MW_ESM3_ENCODING_WIN1252) {
        return MW_ESM3_IO_ERROR;
    }
    return mw_openmw_esm3_read_cell_header(esm_path, entry, encoding, cell);
}

enum mw_esm3_result mw_esm3_read_cell_header(const char *esm_path,
                                              const mw_esm3_index_entry *entry,
                                              mw_esm3_cell_header *cell)
{
    return read_cell_header_encoding(esm_path, entry,
        MW_ESM3_ENCODING_WIN1252, cell);
}

enum mw_esm3_result mw_esm3_index_read_cell_header(
    const mw_esm3_index *index,
    const char *fallback_esm_path,
    const mw_esm3_index_entry *entry,
    mw_esm3_cell_header *cell)
{
    mw_esm3_content_sources *sources = content_sources(index);
    const char *path = fallback_esm_path;

    if (sources != NULL) {
        if (entry == NULL || entry->source_index >= sources->count)
            return MW_ESM3_INDEX_BAD_FORMAT;
        path = sources->entries[entry->source_index].path;
    }
    return read_cell_header_encoding(path, entry,
        index != NULL ? index->encoding : MW_ESM3_ENCODING_WIN1252, cell);
}

static int esm_name_equal(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0') {
        unsigned char a = (unsigned char)*left++;
        unsigned char b = (unsigned char)*right++;
        if (a >= 'A' && a <= 'Z') {
            a = (unsigned char)(a + ('a' - 'A'));
        }
        if (b >= 'A' && b <= 'Z') {
            b = (unsigned char)(b + ('a' - 'A'));
        }
        if (a != b) {
            return 0;
        }
    }
    return *left == '\0' && *right == '\0';
}

static enum mw_esm3_result cell_versions_open(
    mw_esm3_cell_version_iterator *iterator,
    const mw_esm3_index *index,
    const char *fallback_esm_path,
    const char *name,
    int32_t grid_x,
    int32_t grid_y,
    int find_by_grid)
{
    enum mw_esm3_result result;
    mw_esm3_content_sources *sources = content_sources(index);
    if (iterator == NULL || index == NULL
        || (index->stream == NULL && sources == NULL)
        || (fallback_esm_path == NULL && sources == NULL)
        || (!find_by_grid && name == NULL)) return MW_ESM3_IO_ERROR;
    memset(iterator, 0, sizeof(*iterator));
    iterator->index = index;
    iterator->fallback_esm_path = fallback_esm_path;
    iterator->name = name;
    iterator->grid_x = grid_x;
    iterator->grid_y = grid_y;
    iterator->find_by_grid = find_by_grid != 0;
    result = mw_esm3_index_find(index, "CELL", &iterator->range);
    if (result != MW_ESM3_OK) memset(iterator, 0, sizeof(*iterator));
    return result;
}

enum mw_esm3_result mw_esm3_cell_versions_open_name(
    mw_esm3_cell_version_iterator *iterator,
    const mw_esm3_index *index,
    const char *fallback_esm_path,
    const char *name)
{
    return cell_versions_open(iterator, index, fallback_esm_path,
                              name, 0, 0, 0);
}

enum mw_esm3_result mw_esm3_cell_versions_open_grid(
    mw_esm3_cell_version_iterator *iterator,
    const mw_esm3_index *index,
    const char *fallback_esm_path,
    int32_t grid_x,
    int32_t grid_y)
{
    return cell_versions_open(iterator, index, fallback_esm_path,
                              NULL, grid_x, grid_y, 1);
}

void mw_esm3_cell_versions_close(mw_esm3_cell_version_iterator *iterator)
{
    if (iterator == NULL) return;
    memset(iterator, 0, sizeof(*iterator));
}

enum mw_esm3_result mw_esm3_cell_versions_next(
    mw_esm3_cell_version_iterator *iterator,
    mw_esm3_index_entry *entry,
    mw_esm3_cell_header *cell)
{
    mw_esm3_content_sources *sources;
    enum mw_esm3_result result;
    if (iterator == NULL || iterator->index == NULL
        || entry == NULL || cell == NULL) return MW_ESM3_IO_ERROR;
    sources = content_sources(iterator->index);
    while ((result = mw_esm3_index_next(iterator->index,
                                         &iterator->range, entry)) == MW_ESM3_OK) {
        const char *path = sources == NULL ? iterator->fallback_esm_path :
            (entry->source_index < sources->count
                ? sources->entries[entry->source_index].path : NULL);
        if (path == NULL) return MW_ESM3_INDEX_BAD_FORMAT;
        result = read_cell_header_encoding(path, entry,
            iterator->index->encoding, cell);
        if (result != MW_ESM3_OK) return result;
        if (iterator->find_by_grid
            ? ((cell->flags & 1) == 0 && cell->grid_x == iterator->grid_x
               && cell->grid_y == iterator->grid_y)
            : ((cell->flags & 1) != 0 && cell->has_name
               && esm_name_equal(cell->name, iterator->name)))
            return MW_ESM3_OK;
    }
    if (result == MW_ESM3_INDEX_END) mw_esm3_cell_versions_close(iterator);
    return result;
}

static enum mw_esm3_result index_find_cell(const mw_esm3_index *index,
                                           const char *esm_path,
                                           const char *name,
                                           int32_t grid_x,
                                           int32_t grid_y,
                                           int find_by_grid,
                                           mw_esm3_index_entry *found_entry,
                                           mw_esm3_cell_header *found_cell)
{
    mw_esm3_cell_version_iterator versions;
    mw_esm3_index_entry entry;
    mw_esm3_cell_header cell;
    mw_esm3_index_entry latest_entry;
    mw_esm3_cell_header latest_cell;
    int found = 0;
    enum mw_esm3_result result;
    if (found_entry == NULL || found_cell == NULL) return MW_ESM3_IO_ERROR;
    result = cell_versions_open(&versions, index, esm_path, name,
                                grid_x, grid_y, find_by_grid);
    if (result != MW_ESM3_OK) return result;
    while ((result = mw_esm3_cell_versions_next(&versions, &entry, &cell))
           == MW_ESM3_OK) {
        if (content_sources(index) == NULL) {
            if (!cell.deleted) {
                *found_entry = entry;
                *found_cell = cell;
                mw_esm3_cell_versions_close(&versions);
                return MW_ESM3_OK;
            }
        } else {
            latest_entry = entry;
            latest_cell = cell;
            found = 1;
        }
    }
    mw_esm3_cell_versions_close(&versions);
    if (result != MW_ESM3_INDEX_END) return result;
    if (!found) return MW_ESM3_INDEX_NOT_FOUND;
    if (latest_cell.deleted) return MW_ESM3_INDEX_NOT_FOUND;
    *found_entry = latest_entry;
    *found_cell = latest_cell;
    return MW_ESM3_OK;
}

enum mw_esm3_result mw_esm3_index_find_cell_by_name(
    const mw_esm3_index *index,
    const char *esm_path,
    const char *name,
    mw_esm3_index_entry *entry,
    mw_esm3_cell_header *cell)
{
    return index_find_cell(index, esm_path, name, 0, 0, 0, entry, cell);
}

enum mw_esm3_result mw_esm3_index_find_cell_by_grid(
    const mw_esm3_index *index,
    const char *esm_path,
    int32_t grid_x,
    int32_t grid_y,
    mw_esm3_index_entry *entry,
    mw_esm3_cell_header *cell)
{
    return index_find_cell(index, esm_path, NULL, grid_x, grid_y, 1, entry, cell);
}

enum mw_esm3_result mw_esm3_cell_ref_iterator_open(
    mw_esm3_cell_ref_iterator *iterator,
    const char *esm_path,
    const mw_esm3_index_entry *cell_entry)
{
    unsigned char record_header[TES3_RECORD_HEADER_SIZE];
    long file_size;
    FILE *file;

    if (iterator == NULL || esm_path == NULL || cell_entry == NULL
        || memcmp(cell_entry->tag, "CELL", 4) != 0) {
        return MW_ESM3_IO_ERROR;
    }
    memset(iterator, 0, sizeof(*iterator));
    file = fopen(esm_path, "rb");
    if (file == NULL) {
        return MW_ESM3_IO_ERROR;
    }
    if (fseek(file, 0, SEEK_END) != 0 || (file_size = ftell(file)) < 0
        || cell_entry->record_offset > (unsigned long)file_size
        || (unsigned long)(file_size - (long)cell_entry->record_offset)
            < TES3_RECORD_HEADER_SIZE
        || fseek(file, (long)cell_entry->record_offset, SEEK_SET) != 0
        || !read_exact(file, record_header, sizeof(record_header))) {
        fclose(file);
        return MW_ESM3_TRUNCATED;
    }
    if (memcmp(record_header, "CELL", 4) != 0
        || read_u32_le(record_header + 4) != cell_entry->data_size
        || (unsigned long)cell_entry->data_size
            > (unsigned long)(file_size - (long)cell_entry->record_offset
                              - TES3_RECORD_HEADER_SIZE)) {
        fclose(file);
        return MW_ESM3_INDEX_STALE;
    }
    iterator->stream = file;
    iterator->bytes_remaining = cell_entry->data_size;
    {
        enum mw_esm3_result result = mw_openmw_esm3_cell_ref_open(
            esm_path, cell_entry, 0, NULL, 0,
            MW_ESM3_ENCODING_WIN1252, &iterator->openmw_state);
        if (result != MW_ESM3_OK) {
            fclose(file);
            memset(iterator, 0, sizeof(*iterator));
            return result;
        }
    }
    return MW_ESM3_OK;
}

enum mw_esm3_result mw_esm3_cell_ref_iterator_open_index(
    mw_esm3_cell_ref_iterator *iterator,
    const mw_esm3_index *index,
    const char *fallback_esm_path,
    const mw_esm3_index_entry *cell_entry)
{
    mw_esm3_content_sources *sources = content_sources(index);
    const char *path = fallback_esm_path;
    enum mw_esm3_result result;

    if (sources != NULL) {
        if (cell_entry == NULL || cell_entry->source_index >= sources->count)
            return MW_ESM3_INDEX_BAD_FORMAT;
        path = sources->entries[cell_entry->source_index].path;
    }
    result = mw_esm3_cell_ref_iterator_open(iterator, path, cell_entry);
    if (result != MW_ESM3_OK || sources == NULL) return result;
    iterator->content_file_index = cell_entry->source_index;
    iterator->parent_file_count =
        sources->entries[cell_entry->source_index].parent_file_count;
    memcpy(iterator->parent_file_indices,
           sources->entries[cell_entry->source_index].parent_file_indices,
           iterator->parent_file_count * sizeof(iterator->parent_file_indices[0]));
    mw_openmw_esm3_cell_ref_close(iterator->openmw_state);
    iterator->openmw_state = NULL;
    result = mw_openmw_esm3_cell_ref_open(path, cell_entry,
        iterator->content_file_index, iterator->parent_file_indices,
        iterator->parent_file_count, index->encoding,
        &iterator->openmw_state);
    if (result != MW_ESM3_OK) {
        mw_esm3_cell_ref_iterator_close(iterator);
        return result;
    }
    return MW_ESM3_OK;
}

void mw_esm3_cell_ref_iterator_close(mw_esm3_cell_ref_iterator *iterator)
{
    if (iterator == NULL) {
        return;
    }
    if (iterator->stream != NULL) {
        fclose((FILE *)iterator->stream);
    }
    mw_openmw_esm3_cell_ref_close(iterator->openmw_state);
    memset(iterator, 0, sizeof(*iterator));
}

static enum mw_esm3_result cell_ref_return_current(
    mw_esm3_cell_ref_iterator *iterator,
    mw_esm3_cell_ref *reference)
{
    *reference = iterator->current;
    iterator->active = 0;
    iterator->has_object_id = 0;
    iterator->has_position = 0;
    iterator->has_teleport_cell = 0;
    iterator->has_teleport_data = 0;
    iterator->current_moved = 0;
    memset(&iterator->current, 0, sizeof(iterator->current));
    return MW_ESM3_OK;
}

static int cell_ref_ready_to_return(const mw_esm3_cell_ref_iterator *iterator)
{
    return iterator->active
        && ((iterator->has_object_id && iterator->has_position)
            || iterator->current.deleted || iterator->current_moved);
}

enum mw_esm3_result mw_esm3_cell_ref_iterator_next(
    mw_esm3_cell_ref_iterator *iterator,
    mw_esm3_cell_ref *reference)
{
    FILE *file;
    unsigned char subrecord_header[ESM_SUBRECORD_HEADER_SIZE];
    unsigned char payload[MW_ESM3_CELL_NAME_CAPACITY];

    if (iterator == NULL || iterator->stream == NULL || reference == NULL) {
        return MW_ESM3_IO_ERROR;
    }
    if (iterator->finished) {
        return MW_ESM3_INDEX_END;
    }
    if (iterator->openmw_state != NULL) {
        enum mw_esm3_result result = mw_openmw_esm3_cell_ref_next(
            iterator->openmw_state, reference);
        if (result == MW_ESM3_INDEX_END)
            iterator->finished = 1;
        return result;
    }
    file = (FILE *)iterator->stream;

    while (iterator->bytes_remaining >= ESM_SUBRECORD_HEADER_SIZE) {
        uint32_t subrecord_size;
        int is_frmr;
        int is_mvrf;

        if (!read_exact(file, subrecord_header, sizeof(subrecord_header))) {
            return MW_ESM3_TRUNCATED;
        }
        iterator->bytes_remaining -= ESM_SUBRECORD_HEADER_SIZE;
        subrecord_size = read_u32_le(subrecord_header + 4);
        if (subrecord_size > iterator->bytes_remaining) {
            return MW_ESM3_TRUNCATED;
        }
        is_frmr = memcmp(subrecord_header, "FRMR", 4) == 0;
        is_mvrf = memcmp(subrecord_header, "MVRF", 4) == 0;

        if ((is_frmr || is_mvrf) && cell_ref_ready_to_return(iterator)) {
            if (fseek(file, -(long)ESM_SUBRECORD_HEADER_SIZE, SEEK_CUR) != 0) {
                return MW_ESM3_IO_ERROR;
            }
            iterator->bytes_remaining += ESM_SUBRECORD_HEADER_SIZE;
            return cell_ref_return_current(iterator, reference);
        }

        if (is_frmr) {
            uint32_t raw_reference_number;
            uint32_t reference_number;
            uint32_t reference_content_file;
            if (subrecord_size != 4 || !read_exact(file, payload, 4)) {
                return subrecord_size == 4 ? MW_ESM3_TRUNCATED : MW_ESM3_BAD_FORMAT;
            }
            raw_reference_number = read_u32_le(payload);
            adjust_reference_number(raw_reference_number,
                iterator->content_file_index, iterator->parent_file_indices,
                iterator->parent_file_count, &reference_number,
                &reference_content_file);
            if (iterator->next_moved && !iterator->next_moved_target_valid)
                return MW_ESM3_BAD_FORMAT;
            if (iterator->next_moved
                && (iterator->next_moved_reference_number != reference_number
                    || iterator->next_moved_content_file_index
                        != reference_content_file)) return MW_ESM3_BAD_FORMAT;
            iterator->active = 1;
            iterator->has_object_id = 0;
            iterator->has_position = 0;
            iterator->has_teleport_cell = 0;
            iterator->has_teleport_data = 0;
            iterator->current_moved = iterator->next_moved;
            memset(&iterator->current, 0, sizeof(iterator->current));
            iterator->current.reference_number = reference_number;
            iterator->current.content_file_index = reference_content_file;
            iterator->current.source_content_file_index =
                iterator->content_file_index;
            iterator->current.scale = 1.0f;
            iterator->current.count = 1;
            iterator->current.moved = iterator->current_moved != 0;
            if (iterator->current_moved) {
                iterator->current.moved_grid_x = iterator->next_moved_grid_x;
                iterator->current.moved_grid_y = iterator->next_moved_grid_y;
            }
            iterator->next_moved = 0;
            iterator->next_moved_reference_number = 0;
            iterator->next_moved_content_file_index = 0;
            iterator->next_moved_target_valid = 0;
            iterator->next_moved_grid_x = 0;
            iterator->next_moved_grid_y = 0;
        } else if (is_mvrf) {
            uint32_t raw_reference_number;
            if (iterator->next_moved) return MW_ESM3_BAD_FORMAT;
            if (subrecord_size != 4 || !read_exact(file, payload, 4)) {
                return subrecord_size == 4 ? MW_ESM3_TRUNCATED
                                           : MW_ESM3_BAD_FORMAT;
            }
            raw_reference_number = read_u32_le(payload);
            adjust_reference_number(raw_reference_number,
                iterator->content_file_index, iterator->parent_file_indices,
                iterator->parent_file_count,
                &iterator->next_moved_reference_number,
                &iterator->next_moved_content_file_index);
            iterator->next_moved = 1;
        } else if (memcmp(subrecord_header, "CNDT", 4) == 0
                   && iterator->next_moved) {
            unsigned char target[8];
            if (iterator->next_moved_target_valid
                || subrecord_size != sizeof(target))
                return MW_ESM3_BAD_FORMAT;
            if (!read_exact(file, target, sizeof(target)))
                return MW_ESM3_TRUNCATED;
            iterator->next_moved_grid_x = (int32_t)read_u32_le(target);
            iterator->next_moved_grid_y = (int32_t)read_u32_le(target + 4);
            iterator->next_moved_target_valid = 1;
        } else if (memcmp(subrecord_header, "NAME", 4) == 0
                   && iterator->active) {
            if (subrecord_size == 0 || subrecord_size > sizeof(payload)
                || !read_exact(file, payload, subrecord_size)) {
                return subrecord_size > sizeof(payload)
                    ? MW_ESM3_BAD_FORMAT : MW_ESM3_TRUNCATED;
            }
            if (payload[subrecord_size - 1] != '\0') {
                return MW_ESM3_BAD_FORMAT;
            }
            memcpy(iterator->current.object_id, payload, subrecord_size);
            iterator->has_object_id = 1;
        } else if (memcmp(subrecord_header, "DATA", 4) == 0
                   && iterator->active) {
            unsigned char position[24];
            uint32_t component;
            if (subrecord_size != sizeof(position)) {
                return MW_ESM3_BAD_FORMAT;
            }
            if (!read_exact(file, position, sizeof(position))) {
                return MW_ESM3_TRUNCATED;
            }
            for (component = 0; component < 6; ++component) {
                uint32_t bits = read_u32_le(position + component * 4);
                float value;
                memcpy(&value, &bits, sizeof(value));
                if (component < 3) {
                    iterator->current.position[component] = value;
                } else {
                    iterator->current.rotation[component - 3] = value;
                }
            }
            iterator->has_position = 1;
        } else if (memcmp(subrecord_header, "DNAM", 4) == 0
                   && iterator->active) {
            if (subrecord_size == 0 || subrecord_size > sizeof(payload)
                || !read_exact(file, payload, subrecord_size)) {
                return subrecord_size > sizeof(payload)
                    ? MW_ESM3_BAD_FORMAT : MW_ESM3_TRUNCATED;
            }
            if (payload[subrecord_size - 1] != '\0') {
                return MW_ESM3_BAD_FORMAT;
            }
            memcpy(iterator->current.teleport_cell, payload, subrecord_size);
            iterator->has_teleport_cell = 1;
        } else if (memcmp(subrecord_header, "DODT", 4) == 0
                   && iterator->active) {
            unsigned char destination[24];
            uint32_t component;
            if (subrecord_size != sizeof(destination)) {
                return MW_ESM3_BAD_FORMAT;
            }
            if (!read_exact(file, destination, sizeof(destination))) {
                return MW_ESM3_TRUNCATED;
            }
            for (component = 0; component < 6; ++component) {
                uint32_t bits = read_u32_le(destination + component * 4);
                float value;
                memcpy(&value, &bits, sizeof(value));
                if (component < 3) {
                    iterator->current.teleport_position[component] = value;
                } else {
                    iterator->current.teleport_rotation[component - 3] = value;
                }
            }
            iterator->has_teleport_data = 1;
            /* OpenMW's CellRef::loadData marks a door as teleporting when
               DODT is present; DNAM is optional for exterior destinations. */
            iterator->current.has_teleport = 1;
        } else if (memcmp(subrecord_header, "XSCL", 4) == 0
                   && iterator->active) {
            unsigned char encoded[4];
            uint32_t bits;
            float scale;
            if (subrecord_size != sizeof(encoded))
                return MW_ESM3_BAD_FORMAT;
            if (!read_exact(file, encoded, sizeof(encoded)))
                return MW_ESM3_TRUNCATED;
            bits = read_u32_le(encoded);
            memcpy(&scale, &bits, sizeof(scale));
            /* Match OpenMW CellRef::loadData's content-file clamp. */
            if (scale < 0.5f) scale = 0.5f;
            if (scale > 2.0f) scale = 2.0f;
            iterator->current.scale = scale;
        } else if (memcmp(subrecord_header, "NAM9", 4) == 0
                   && iterator->active) {
            unsigned char encoded[4];
            if (subrecord_size != sizeof(encoded))
                return MW_ESM3_BAD_FORMAT;
            if (!read_exact(file, encoded, sizeof(encoded)))
                return MW_ESM3_TRUNCATED;
            iterator->current.count = (int32_t)read_u32_le(encoded);
        } else if (memcmp(subrecord_header, "FLTV", 4) == 0
                   && iterator->active) {
            unsigned char encoded[4];
            uint32_t raw_lock_level;
            if (subrecord_size != sizeof(encoded))
                return MW_ESM3_BAD_FORMAT;
            if (!read_exact(file, encoded, sizeof(encoded)))
                return MW_ESM3_TRUNCATED;
            raw_lock_level = read_u32_le(encoded);
            if (raw_lock_level == 0x7FFFFFFFu) {
                /* OpenMW's ZeroLock means a locked reference with strength 0. */
                iterator->current.lock_level = 0;
                iterator->current.is_locked = 1;
            } else {
                iterator->current.lock_level = (int32_t)raw_lock_level;
                if (iterator->current.lock_level > 0)
                    iterator->current.is_locked = 1;
            }
        } else if (memcmp(subrecord_header, "KNAM", 4) == 0
                   && iterator->active) {
            if (subrecord_size > sizeof(iterator->current.key_id))
                return MW_ESM3_BAD_FORMAT;
            if (subrecord_size != 0) {
                if (!read_exact(file, payload, subrecord_size))
                    return MW_ESM3_TRUNCATED;
                if (payload[subrecord_size - 1] != '\0')
                    return MW_ESM3_BAD_FORMAT;
                memcpy(iterator->current.key_id, payload, subrecord_size);
                iterator->current.is_locked = 1;
            } else {
                iterator->current.key_id[0] = '\0';
            }
        } else if (memcmp(subrecord_header, "TNAM", 4) == 0
                   && iterator->active) {
            if (subrecord_size > sizeof(iterator->current.trap_id))
                return MW_ESM3_BAD_FORMAT;
            if (subrecord_size != 0) {
                if (!read_exact(file, payload, subrecord_size))
                    return MW_ESM3_TRUNCATED;
                if (payload[subrecord_size - 1] != '\0')
                    return MW_ESM3_BAD_FORMAT;
                memcpy(iterator->current.trap_id, payload, subrecord_size);
            } else {
                iterator->current.trap_id[0] = '\0';
            }
        } else if (memcmp(subrecord_header, "DELE", 4) == 0
                   && iterator->active) {
            iterator->current.deleted = 1;
            if (fseek(file, (long)subrecord_size, SEEK_CUR) != 0) {
                return MW_ESM3_TRUNCATED;
            }
        } else if (fseek(file, (long)subrecord_size, SEEK_CUR) != 0) {
            return MW_ESM3_TRUNCATED;
        }
        iterator->bytes_remaining -= subrecord_size;
    }

    if (iterator->bytes_remaining != 0) {
        return MW_ESM3_TRUNCATED;
    }
    if (iterator->next_moved) return MW_ESM3_BAD_FORMAT;
    iterator->finished = 1;
    if (cell_ref_ready_to_return(iterator)) {
        return cell_ref_return_current(iterator, reference);
    }
    return MW_ESM3_INDEX_END;
}

static int same_cell_reference(const mw_esm3_cell_ref *left,
                               const mw_esm3_cell_ref *right)
{
    return left->content_file_index == right->content_file_index
        && left->reference_number == right->reference_number;
}

static enum mw_esm3_result build_moved_reference_cache(
    const mw_esm3_index *index, const char *fallback_esm_path,
    mw_esm3_move_cache **cache_out)
{
    mw_esm3_move_cache *cache;
    mw_esm3_index_range range;
    mw_esm3_index_entry entry;
    enum mw_esm3_result result;

    if (index->move_cache == NULL) {
        cache = (mw_esm3_move_cache *)calloc(1, sizeof(*cache));
        if (cache == NULL) return MW_ESM3_IO_ERROR;
        ((mw_esm3_index *)index)->move_cache = cache;
    } else {
        cache = (mw_esm3_move_cache *)index->move_cache;
    }
    if (cache->built) {
        *cache_out = cache;
        return MW_ESM3_OK;
    }
    result = mw_esm3_index_find(index, "CELL", &range);
    if (result != MW_ESM3_OK) return result;
    {
    uint32_t scanned_cells = 0;
    while ((result = mw_esm3_index_next(index, &range, &entry)) == MW_ESM3_OK) {
        if (++scanned_cells > MOVE_CACHE_CELL_SCAN_LIMIT) {
            result = MW_ESM3_INDEX_END;
            break;
        }
        mw_esm3_cell_ref_iterator iterator = {0};
        mw_esm3_cell_ref reference;
        result = mw_esm3_cell_ref_iterator_open_index(&iterator, index,
            fallback_esm_path, &entry);
        if (result != MW_ESM3_OK) break;
        while ((result = mw_esm3_cell_ref_iterator_next(&iterator,
                                                        &reference))
               == MW_ESM3_OK) {
            uint32_t i;
            if (!reference.moved) continue;
            for (i = 0; i < cache->count; ++i)
                if (same_cell_reference(&cache->references[i], &reference))
                    break;
            if (i < cache->count) {
                cache->references[i] = reference;
                continue;
            }
            if (cache->count >= MW_ESM3_MOVE_REFERENCE_LIMIT) {
                result = MW_ESM3_LIMIT;
                break;
            }
            if (cache->count == cache->capacity) {
                uint32_t capacity = cache->capacity == 0 ? 16
                    : cache->capacity * 2;
                mw_esm3_cell_ref *grown;
                if (capacity > MW_ESM3_MOVE_REFERENCE_LIMIT)
                    capacity = MW_ESM3_MOVE_REFERENCE_LIMIT;
                grown = (mw_esm3_cell_ref *)realloc(cache->references,
                    (size_t)capacity * sizeof(cache->references[0]));
                if (grown == NULL) {
                    result = MW_ESM3_IO_ERROR;
                    break;
                }
                cache->references = grown;
                cache->capacity = capacity;
            }
            cache->references[cache->count++] = reference;
        }
        mw_esm3_cell_ref_iterator_close(&iterator);
        if (result != MW_ESM3_INDEX_END) break;
    }
    }
    if (result != MW_ESM3_INDEX_END) {
        free(cache->references);
        cache->references = NULL;
        cache->count = 0;
        cache->capacity = 0;
        return result;
    }
    cache->built = 1;
    *cache_out = cache;
    return MW_ESM3_OK;
}

static void remove_collected_reference(mw_esm3_cell_ref *references,
                                        uint32_t *count,
                                        const mw_esm3_cell_ref *key)
{
    uint32_t i;
    for (i = 0; i < *count; ++i) {
        if (same_cell_reference(&references[i], key)) {
            for (; i + 1 < *count; ++i)
                references[i] = references[i + 1];
            --*count;
            return;
        }
    }
}

static enum mw_esm3_result cell_refs_collect_impl(
    const mw_esm3_index *index, const char *fallback_esm_path,
    const char *cell_name, int32_t grid_x, int32_t grid_y,
    int find_by_grid, mw_esm3_cell_ref *references,
    uint32_t reference_capacity, uint32_t *reference_count,
    int include_moved)
{
    mw_esm3_cell_version_iterator versions;
    mw_esm3_move_cache *move_cache;
    mw_esm3_index_entry cell_entry;
    mw_esm3_cell_header cell;
    uint32_t count = 0;
    enum mw_esm3_result result;

    if (index == NULL || references == NULL || reference_count == NULL
        || reference_capacity == 0
        || (!find_by_grid && cell_name == NULL))
        return MW_ESM3_IO_ERROR;
    *reference_count = 0;
    result = cell_versions_open(&versions, index, fallback_esm_path,
        cell_name, grid_x, grid_y, find_by_grid != 0);
    if (result != MW_ESM3_OK) return result;

    while ((result = mw_esm3_cell_versions_next(&versions, &cell_entry,
                                                 &cell)) == MW_ESM3_OK) {
        mw_esm3_cell_ref_iterator iterator = {0};
        mw_esm3_cell_ref reference;
        uint32_t i;

        if (cell.deleted) {
            count = 0;
            continue;
        }
        result = mw_esm3_cell_ref_iterator_open_index(&iterator, index,
            fallback_esm_path, &cell_entry);
        if (result != MW_ESM3_OK) break;
        while ((result = mw_esm3_cell_ref_iterator_next(&iterator,
                                                         &reference))
               == MW_ESM3_OK) {
            for (i = 0; i < count; ++i)
                if (same_cell_reference(&references[i], &reference)) break;
            if (reference.moved) {
                if (i < count) {
                    for (; i + 1 < count; ++i)
                        references[i] = references[i + 1];
                    --count;
                }
                continue;
            }
            if (i < count) {
                references[i] = reference;
            } else {
                if (count >= reference_capacity) {
                    result = MW_ESM3_LIMIT;
                    break;
                }
                references[count++] = reference;
            }
        }
        mw_esm3_cell_ref_iterator_close(&iterator);
        if (result != MW_ESM3_INDEX_END) break;
    }
    mw_esm3_cell_versions_close(&versions);
    if (result != MW_ESM3_INDEX_END) return result;
    if (include_moved) {
        result = build_moved_reference_cache(index, fallback_esm_path,
                                             &move_cache);
        if (result != MW_ESM3_OK) return result;
        {
            uint32_t i;
            for (i = 0; i < move_cache->count; ++i) {
                mw_esm3_cell_ref moved = move_cache->references[i];
                remove_collected_reference(references, &count, &moved);
                if (find_by_grid && moved.moved_grid_x == grid_x
                    && moved.moved_grid_y == grid_y) {
                    moved.moved = 0;
                    moved.moved_to_cell = 1;
                    if (count >= reference_capacity) return MW_ESM3_LIMIT;
                    references[count++] = moved;
                }
            }
        }
    }
    *reference_count = count;
    return MW_ESM3_OK;
}

enum mw_esm3_result mw_esm3_cell_refs_collect(
    const mw_esm3_index *index, const char *fallback_esm_path,
    const char *cell_name, int32_t grid_x, int32_t grid_y,
    int find_by_grid, mw_esm3_cell_ref *references,
    uint32_t reference_capacity, uint32_t *reference_count)
{
    return cell_refs_collect_impl(index, fallback_esm_path, cell_name,
        grid_x, grid_y, find_by_grid, references, reference_capacity,
        reference_count, 1);
}

enum mw_esm3_result mw_esm3_cell_refs_collect_base(
    const mw_esm3_index *index, const char *fallback_esm_path,
    const char *cell_name, int32_t grid_x, int32_t grid_y,
    int find_by_grid, mw_esm3_cell_ref *references,
    uint32_t reference_capacity, uint32_t *reference_count)
{
    return cell_refs_collect_impl(index, fallback_esm_path, cell_name,
        grid_x, grid_y, find_by_grid, references, reference_capacity,
        reference_count, 0);
}

enum mw_esm3_result mw_esm3_read_header_encoding(
    const char *path, uint32_t encoding, mw_esm3_header *header)
{
    if (path == NULL || header == NULL
        || encoding > MW_ESM3_ENCODING_WIN1252) {
        return MW_ESM3_IO_ERROR;
    }
    return mw_openmw_esm3_read_header(path, encoding, header);
}

enum mw_esm3_result mw_esm3_read_header(const char *path,
                                         mw_esm3_header *header)
{
    return mw_esm3_read_header_encoding(path,
        MW_ESM3_ENCODING_WIN1252, header);
}
