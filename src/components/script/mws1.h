#ifndef MWPSP_MWS1_H
#define MWPSP_MWS1_H

#include <stdint.h>

#define MW_MWS1_READ_CACHE_SIZE 4096U

typedef struct mw_mws1_file {
    void *stream;
    unsigned char *image;
    uint32_t file_size;
    uint32_t script_count;
    uint32_t local_count;
    uint32_t node_count;
    uint32_t edge_count;
    uint32_t global_count;
    uint32_t script_offset;
    uint32_t local_offset;
    uint32_t global_offset;
    uint32_t node_offset;
    uint32_t edge_offset;
    uint32_t string_offset;
    uint32_t node_cache_offset;
    uint32_t node_cache_size;
    uint32_t edge_cache_offset;
    uint32_t edge_cache_size;
    uint32_t local_cache_offset;
    uint32_t local_cache_size;
    uint32_t global_cache_offset;
    uint32_t global_cache_size;
    uint32_t string_cache_offset;
    uint32_t string_cache_size;
    unsigned char node_cache[MW_MWS1_READ_CACHE_SIZE];
    unsigned char edge_cache[MW_MWS1_READ_CACHE_SIZE];
    unsigned char local_cache[MW_MWS1_READ_CACHE_SIZE];
    unsigned char global_cache[MW_MWS1_READ_CACHE_SIZE];
    unsigned char string_cache[MW_MWS1_READ_CACHE_SIZE];
} mw_mws1_file;

typedef struct mw_mws1_script {
    uint32_t name_offset;
    uint32_t first_local;
    uint32_t local_count;
    uint32_t root_node;
} mw_mws1_script;

typedef struct mw_mws1_local {
    uint32_t name_offset;
    uint8_t type;
} mw_mws1_local;

typedef struct mw_mws1_global {
    uint32_t name_offset;
    float value;
    uint8_t type;
} mw_mws1_global;

typedef struct mw_mws1_node {
    uint8_t kind;
    uint8_t opcode;
    uint16_t child_count;
    float number;
    uint32_t text_offset;
    uint32_t first_child;
} mw_mws1_node;

enum mw_mws1_result {
    MW_MWS1_OK = 0,
    MW_MWS1_IO_ERROR = -1,
    MW_MWS1_BAD_FORMAT = -2,
    MW_MWS1_TRUNCATED = -3,
    MW_MWS1_NOT_FOUND = -4,
    MW_MWS1_MEMORY = -5
};

enum mw_mws1_result mw_mws1_open(mw_mws1_file *file, const char *path);
/* Copies the whole package into memory so later reads do not seek the
   memory stick. Falls back to cached file reads when it returns MW_MWS1_MEMORY. */
enum mw_mws1_result mw_mws1_load_image(mw_mws1_file *file);
void mw_mws1_close(mw_mws1_file *file);
enum mw_mws1_result mw_mws1_find_script(const mw_mws1_file *file,
                                         const char *name,
                                         mw_mws1_script *script);
enum mw_mws1_result mw_mws1_find_script_index(const mw_mws1_file *file,
                                               const char *name,
                                               uint32_t *index,
                                               mw_mws1_script *script);
enum mw_mws1_result mw_mws1_read_script(const mw_mws1_file *file,
                                         uint32_t index,
                                         mw_mws1_script *script);
enum mw_mws1_result mw_mws1_read_local(const mw_mws1_file *file,
                                        uint32_t index,
                                        mw_mws1_local *local);
enum mw_mws1_result mw_mws1_read_global(const mw_mws1_file *file,
                                         uint32_t index,
                                         mw_mws1_global *global);
enum mw_mws1_result mw_mws1_find_global(const mw_mws1_file *file,
                                         const char *name,
                                         float *value);
enum mw_mws1_result mw_mws1_read_node(const mw_mws1_file *file,
                                       uint32_t index,
                                       mw_mws1_node *node);
enum mw_mws1_result mw_mws1_read_child(const mw_mws1_file *file,
                                        uint32_t index,
                                        uint32_t *child_index);
enum mw_mws1_result mw_mws1_read_string(const mw_mws1_file *file,
                                         uint32_t offset,
                                         char *buffer,
                                         uint32_t capacity);

#endif
