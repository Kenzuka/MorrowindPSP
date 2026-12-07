#include "components/script/mws1.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MWS1_HEADER_SIZE 48U
#define MWS1_SCRIPT_SIZE 16U
#define MWS1_LOCAL_SIZE 8U
#define MWS1_GLOBAL_SIZE 12U
#define MWS1_NODE_SIZE 16U
#define MWS1_EDGE_SIZE 4U

static uint32_t read_u32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t read_u16(const unsigned char *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static enum mw_mws1_result read_at(const mw_mws1_file *file, uint32_t offset,
                                    void *buffer, uint32_t size)
{
    FILE *stream = (FILE *)file->stream;
    if (offset > file->file_size || size > file->file_size - offset)
        return MW_MWS1_TRUNCATED;
    if (file->image != NULL) {
        memcpy(buffer, file->image + offset, size);
        return MW_MWS1_OK;
    }
    if (fseek(stream, (long)offset, SEEK_SET) != 0)
        return MW_MWS1_IO_ERROR;
    return fread(buffer, 1, size, stream) == size ? MW_MWS1_OK : MW_MWS1_IO_ERROR;
}

static enum mw_mws1_result read_cached(const mw_mws1_file *file,
                                       uint32_t *cache_offset,
                                       uint32_t *cache_size,
                                       unsigned char *cache,
                                       uint32_t offset, uint32_t size,
                                       void *output)
{
    uint32_t aligned_offset;
    uint32_t fill_size;
    uint32_t cache_index;
    uint32_t first_size;
    int cache_hit = 0;
    if (size > MW_MWS1_READ_CACHE_SIZE
        || !output || offset > file->file_size
        || size > file->file_size - offset)
        return MW_MWS1_TRUNCATED;
    first_size = MW_MWS1_READ_CACHE_SIZE
        - (offset & (MW_MWS1_READ_CACHE_SIZE - 1U));
    if (size > first_size) {
        enum mw_mws1_result result = read_cached(
            file, cache_offset, cache_size, cache, offset, first_size, output);
        if (result != MW_MWS1_OK)
            return result;
        return read_cached(file, cache_offset, cache_size, cache,
                           offset + first_size, size - first_size,
                           (unsigned char *)output + first_size);
    }
    if (*cache_size != 0 && offset >= *cache_offset) {
        cache_index = offset - *cache_offset;
        cache_hit = cache_index <= *cache_size
            && size <= *cache_size - cache_index;
    }
    if (!cache_hit) {
        aligned_offset = offset & ~(MW_MWS1_READ_CACHE_SIZE - 1U);
        fill_size = file->file_size - aligned_offset;
        if (fill_size > MW_MWS1_READ_CACHE_SIZE)
            fill_size = MW_MWS1_READ_CACHE_SIZE;
        if (read_at(file, aligned_offset, cache, fill_size) != MW_MWS1_OK)
            return MW_MWS1_IO_ERROR;
        *cache_offset = aligned_offset;
        *cache_size = fill_size;
        cache_index = offset - aligned_offset;
    }
    memcpy(output, cache + cache_index, size);
    return MW_MWS1_OK;
}

enum mw_mws1_result mw_mws1_open(mw_mws1_file *file, const char *path)
{
    unsigned char header[MWS1_HEADER_SIZE];
    FILE *stream;
    long length;
    uint64_t script_end, local_end, global_end, node_end, edge_end;
    enum mw_mws1_result result;

    if (!file || !path)
        return MW_MWS1_BAD_FORMAT;
    memset(file, 0, sizeof(*file));
    stream = fopen(path, "rb");
    if (!stream)
        return MW_MWS1_IO_ERROR;
    if (fseek(stream, 0, SEEK_END) != 0 || (length = ftell(stream)) < 0 ||
        (unsigned long)length > 0xffffffffUL || fseek(stream, 0, SEEK_SET) != 0) {
        fclose(stream);
        return MW_MWS1_IO_ERROR;
    }
    file->stream = stream;
    file->file_size = (uint32_t)length;
    if (file->file_size < MWS1_HEADER_SIZE) {
        mw_mws1_close(file);
        return MW_MWS1_TRUNCATED;
    }
    result = read_at(file, 0, header, sizeof(header));
    if (result != MW_MWS1_OK) {
        mw_mws1_close(file);
        return result;
    }
    if (memcmp(header, "MWS1", 4) != 0 || read_u32(header + 4) != 2) {
        mw_mws1_close(file);
        return MW_MWS1_BAD_FORMAT;
    }
    file->script_count = read_u32(header + 8);
    file->local_count = read_u32(header + 12);
    file->node_count = read_u32(header + 16);
    file->edge_count = read_u32(header + 20);
    file->global_count = read_u32(header + 24);
    file->script_offset = read_u32(header + 28);
    file->local_offset = read_u32(header + 32);
    file->global_offset = read_u32(header + 36);
    file->node_offset = read_u32(header + 40);
    file->edge_offset = read_u32(header + 44);
    script_end = (uint64_t)file->script_offset + (uint64_t)file->script_count * MWS1_SCRIPT_SIZE;
    local_end = (uint64_t)file->local_offset + (uint64_t)file->local_count * MWS1_LOCAL_SIZE;
    global_end = (uint64_t)file->global_offset + (uint64_t)file->global_count * MWS1_GLOBAL_SIZE;
    node_end = (uint64_t)file->node_offset + (uint64_t)file->node_count * MWS1_NODE_SIZE;
    edge_end = (uint64_t)file->edge_offset + (uint64_t)file->edge_count * MWS1_EDGE_SIZE;
    if (file->script_offset != MWS1_HEADER_SIZE || script_end != file->local_offset ||
        local_end != file->global_offset || global_end != file->node_offset ||
        node_end != file->edge_offset ||
        edge_end > file->file_size) {
        mw_mws1_close(file);
        return MW_MWS1_BAD_FORMAT;
    }
    file->string_offset = (uint32_t)edge_end;
    return MW_MWS1_OK;
}

enum mw_mws1_result mw_mws1_load_image(mw_mws1_file *file)
{
    if (!file || !file->stream || file->image != NULL)
        return MW_MWS1_BAD_FORMAT;
    file->image = (unsigned char *)malloc(file->file_size);
    if (file->image == NULL)
        return MW_MWS1_MEMORY;
    if (fseek((FILE *)file->stream, 0, SEEK_SET) != 0
        || fread(file->image, 1, file->file_size, (FILE *)file->stream)
            != file->file_size) {
        free(file->image);
        file->image = NULL;
        return MW_MWS1_IO_ERROR;
    }
    return MW_MWS1_OK;
}

void mw_mws1_close(mw_mws1_file *file)
{
    if (file && file->stream)
        fclose((FILE *)file->stream);
    if (file)
        free(file->image);
    if (file)
        memset(file, 0, sizeof(*file));
}

enum mw_mws1_result mw_mws1_read_script(const mw_mws1_file *file,
                                         uint32_t index,
                                         mw_mws1_script *script)
{
    unsigned char raw[MWS1_SCRIPT_SIZE];
    enum mw_mws1_result result;
    if (!file || !file->stream || !script || index >= file->script_count)
        return MW_MWS1_BAD_FORMAT;
    result = read_at(file, file->script_offset + index * MWS1_SCRIPT_SIZE,
                     raw, sizeof(raw));
    if (result != MW_MWS1_OK)
        return result;
    script->name_offset = read_u32(raw);
    script->first_local = read_u32(raw + 4);
    script->local_count = read_u32(raw + 8);
    script->root_node = read_u32(raw + 12);
    if (script->name_offset < file->string_offset ||
        script->first_local > file->local_count ||
        script->local_count > file->local_count - script->first_local ||
        script->root_node >= file->node_count)
        return MW_MWS1_BAD_FORMAT;
    return MW_MWS1_OK;
}

static int compare_folded(const char *left, const char *right)
{
    while (*left && *right) {
        int a = tolower((unsigned char)*left++);
        int b = tolower((unsigned char)*right++);
        if (a != b)
            return a - b;
    }
    return (unsigned char)*left - (unsigned char)*right;
}

enum mw_mws1_result mw_mws1_find_script_index(const mw_mws1_file *file,
                                               const char *name,
                                               uint32_t *index,
                                               mw_mws1_script *script)
{
    uint32_t low = 0, high;
    char candidate[128];
    if (!file || !name || !index || !script)
        return MW_MWS1_BAD_FORMAT;
    high = file->script_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        enum mw_mws1_result result = mw_mws1_read_script(file, middle, script);
        if (result != MW_MWS1_OK)
            return result;
        result = mw_mws1_read_string(file, script->name_offset,
                                     candidate, sizeof(candidate));
        if (result != MW_MWS1_OK && result != MW_MWS1_TRUNCATED)
            return result;
        if (compare_folded(candidate, name) < 0)
            low = middle + 1;
        else
            high = middle;
    }
    if (low >= file->script_count || mw_mws1_read_script(file, low, script) != MW_MWS1_OK ||
        mw_mws1_read_string(file, script->name_offset, candidate, sizeof(candidate)) < MW_MWS1_OK)
        return MW_MWS1_NOT_FOUND;
    if (compare_folded(candidate, name) != 0)
        return MW_MWS1_NOT_FOUND;
    *index = low;
    return MW_MWS1_OK;
}

enum mw_mws1_result mw_mws1_find_script(const mw_mws1_file *file,
                                         const char *name,
                                         mw_mws1_script *script)
{
    uint32_t index;
    return mw_mws1_find_script_index(file, name, &index, script);
}

enum mw_mws1_result mw_mws1_read_local(const mw_mws1_file *file,
                                        uint32_t index,
                                        mw_mws1_local *local)
{
    unsigned char raw[MWS1_LOCAL_SIZE];
    mw_mws1_file *mutable_file = (mw_mws1_file *)file;
    enum mw_mws1_result result;
    if (!file || !file->stream || !local || index >= file->local_count)
        return MW_MWS1_BAD_FORMAT;
    result = read_cached(file, &mutable_file->local_cache_offset,
                         &mutable_file->local_cache_size,
                         mutable_file->local_cache,
                         file->local_offset + index * MWS1_LOCAL_SIZE,
                         sizeof(raw), raw);
    if (result != MW_MWS1_OK)
        return result;
    local->name_offset = read_u32(raw);
    local->type = raw[4];
    if (local->name_offset < file->string_offset || local->type > 3)
        return MW_MWS1_BAD_FORMAT;
    return MW_MWS1_OK;
}

enum mw_mws1_result mw_mws1_read_global(const mw_mws1_file *file,
                                         uint32_t index,
                                         mw_mws1_global *global)
{
    unsigned char raw[MWS1_GLOBAL_SIZE];
    mw_mws1_file *mutable_file = (mw_mws1_file *)file;
    enum mw_mws1_result result;
    if (!file || !file->stream || !global || index >= file->global_count)
        return MW_MWS1_BAD_FORMAT;
    result = read_cached(file, &mutable_file->global_cache_offset,
                         &mutable_file->global_cache_size,
                         mutable_file->global_cache,
                         file->global_offset + index * MWS1_GLOBAL_SIZE,
                         sizeof(raw), raw);
    if (result != MW_MWS1_OK)
        return result;
    global->name_offset = read_u32(raw);
    memcpy(&global->value, raw + 4, sizeof(global->value));
    global->type = raw[8];
    if (global->name_offset < file->string_offset ||
        global->name_offset >= file->file_size ||
        global->type < 1 || global->type > 3)
        return MW_MWS1_BAD_FORMAT;
    return MW_MWS1_OK;
}

enum mw_mws1_result mw_mws1_find_global(const mw_mws1_file *file,
                                         const char *name,
                                         float *value)
{
    uint32_t low = 0, high;
    char candidate[128];
    mw_mws1_global global;
    if (!file || !name || !value)
        return MW_MWS1_BAD_FORMAT;
    high = file->global_count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        enum mw_mws1_result result = mw_mws1_read_global(file, middle, &global);
        if (result != MW_MWS1_OK)
            return result;
        result = mw_mws1_read_string(file, global.name_offset,
                                     candidate, sizeof(candidate));
        if (result != MW_MWS1_OK && result != MW_MWS1_TRUNCATED)
            return result;
        if (compare_folded(candidate, name) < 0)
            low = middle + 1;
        else
            high = middle;
    }
    if (low >= file->global_count ||
        mw_mws1_read_global(file, low, &global) != MW_MWS1_OK)
        return MW_MWS1_NOT_FOUND;
    if (mw_mws1_read_string(file, global.name_offset,
                            candidate, sizeof(candidate)) < MW_MWS1_OK ||
        compare_folded(candidate, name) != 0)
        return MW_MWS1_NOT_FOUND;
    *value = global.value;
    return MW_MWS1_OK;
}

enum mw_mws1_result mw_mws1_read_node(const mw_mws1_file *file,
                                       uint32_t index,
                                       mw_mws1_node *node)
{
    unsigned char raw[MWS1_NODE_SIZE];
    mw_mws1_file *mutable_file = (mw_mws1_file *)file;
    uint32_t kind;
    enum mw_mws1_result result;
    if (!file || !file->stream || !node || index >= file->node_count)
        return MW_MWS1_BAD_FORMAT;
    result = read_cached(file, &mutable_file->node_cache_offset,
                         &mutable_file->node_cache_size,
                         mutable_file->node_cache,
                         file->node_offset + index * MWS1_NODE_SIZE,
                         sizeof(raw), raw);
    if (result != MW_MWS1_OK)
        return result;
    node->kind = raw[0];
    node->opcode = raw[1];
    node->child_count = read_u16(raw + 2);
    memcpy(&node->number, raw + 4, sizeof(node->number));
    node->text_offset = read_u32(raw + 8);
    node->first_child = read_u32(raw + 12);
    kind = node->kind;
    if (kind > 3 || (kind != 3 && node->child_count != 0) ||
        node->first_child > file->edge_count ||
        node->child_count > file->edge_count - node->first_child ||
        (kind == 2 && (node->text_offset < file->string_offset ||
                       node->text_offset >= file->file_size)))
        return MW_MWS1_BAD_FORMAT;
    return MW_MWS1_OK;
}

enum mw_mws1_result mw_mws1_read_child(const mw_mws1_file *file,
                                        uint32_t index,
                                        uint32_t *child_index)
{
    unsigned char raw[MWS1_EDGE_SIZE];
    mw_mws1_file *mutable_file = (mw_mws1_file *)file;
    enum mw_mws1_result result;
    if (!file || !file->stream || !child_index || index >= file->edge_count)
        return MW_MWS1_BAD_FORMAT;
    result = read_cached(file, &mutable_file->edge_cache_offset,
                         &mutable_file->edge_cache_size,
                         mutable_file->edge_cache,
                         file->edge_offset + index * MWS1_EDGE_SIZE,
                         sizeof(raw), raw);
    if (result != MW_MWS1_OK)
        return result;
    *child_index = read_u32(raw);
    return *child_index < file->node_count ? MW_MWS1_OK : MW_MWS1_BAD_FORMAT;
}

enum mw_mws1_result mw_mws1_read_string(const mw_mws1_file *file,
                                         uint32_t offset,
                                         char *buffer,
                                         uint32_t capacity)
{
    uint32_t read_size, available;
    uint32_t first_size;
    mw_mws1_file *mutable_file = (mw_mws1_file *)file;
    char *terminator;
    if (!file || !file->stream || !buffer || capacity == 0 || offset < file->string_offset ||
        offset >= file->file_size)
        return MW_MWS1_BAD_FORMAT;
    available = file->file_size - offset;
    read_size = capacity < available ? capacity : available;
    first_size = MW_MWS1_READ_CACHE_SIZE
        - (offset & (MW_MWS1_READ_CACHE_SIZE - 1U));
    if (first_size > read_size)
        first_size = read_size;
    if (read_cached(file, &mutable_file->string_cache_offset,
                    &mutable_file->string_cache_size,
                    mutable_file->string_cache, offset, first_size, buffer)
            != MW_MWS1_OK
        || (first_size < read_size
            && read_cached(file, &mutable_file->string_cache_offset,
                           &mutable_file->string_cache_size,
                           mutable_file->string_cache, offset + first_size,
                           read_size - first_size, buffer + first_size)
                != MW_MWS1_OK))
        return MW_MWS1_IO_ERROR;
    terminator = (char *)memchr(buffer, '\0', read_size);
    if (terminator != NULL)
        return MW_MWS1_OK;
    buffer[read_size < capacity ? read_size : capacity - 1] = '\0';
    return MW_MWS1_TRUNCATED;
}
