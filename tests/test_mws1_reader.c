#include "components/script/mws1.h"

#include <stdio.h>
#include <string.h>

static int fail(const char *message, uint32_t index)
{
    fprintf(stderr, "%s at index %lu\n", message, (unsigned long)index);
    return 1;
}

int main(int argc, char **argv)
{
    mw_mws1_file file;
    mw_mws1_script main_script;
    mw_mws1_local local;
    mw_mws1_global global;
    mw_mws1_node node;
    char name[256];
    uint32_t i;

    if (argc != 2) {
        fprintf(stderr, "usage: %s scripts.mws\n", argv[0]);
        return 2;
    }
    if (mw_mws1_open(&file, argv[1]) != MW_MWS1_OK)
        return fail("could not open MWS1 package", 0);
    if (mw_mws1_find_script(&file, "main", &main_script) != MW_MWS1_OK) {
        mw_mws1_close(&file);
        return fail("main script was not found", 0);
    }

    for (i = 0; i < file.script_count; ++i) {
        mw_mws1_script script;
        if (mw_mws1_read_script(&file, i, &script) != MW_MWS1_OK
            || mw_mws1_read_string(&file, script.name_offset,
                                   name, sizeof(name)) != MW_MWS1_OK
            || name[0] == '\0') {
            mw_mws1_close(&file);
            return fail("invalid script name", i);
        }
    }
    for (i = 0; i < file.local_count; ++i) {
        if (mw_mws1_read_local(&file, i, &local) != MW_MWS1_OK) {
            mw_mws1_close(&file);
            return fail("invalid local", i);
        }
    }
    for (i = 0; i < file.global_count; ++i) {
        if (mw_mws1_read_global(&file, i, &global) != MW_MWS1_OK) {
            mw_mws1_close(&file);
            return fail("invalid global", i);
        }
    }

    for (i = 0; i < file.node_count; ++i) {
        uint32_t child;
        uint32_t child_index;
        if (mw_mws1_read_node(&file, i, &node) != MW_MWS1_OK) {
            mw_mws1_close(&file);
            return fail("invalid node", i);
        }
        for (child = 0; child < node.child_count; ++child) {
            if (mw_mws1_read_child(&file, node.first_child + child,
                                   &child_index) != MW_MWS1_OK) {
                mw_mws1_close(&file);
                return fail("invalid edge", node.first_child + child);
            }
        }
    }

    for (i = file.node_count; i > 0; --i) {
        mw_mws1_node repeated;
        mw_mws1_node cached;
        uint32_t index = i - 1;
        if (mw_mws1_read_node(&file, index, &repeated) != MW_MWS1_OK
            || mw_mws1_read_node(&file, index, &cached) != MW_MWS1_OK
            || memcmp(&repeated, &cached, sizeof(repeated)) != 0) {
            mw_mws1_close(&file);
            return fail("node cache reread failed", index);
        }
    }

    {
        uint32_t boundary_offset = file.string_offset
            + (MW_MWS1_READ_CACHE_SIZE
               - (file.string_offset & (MW_MWS1_READ_CACHE_SIZE - 1U))) - 4U;
        enum mw_mws1_result result;
        if (boundary_offset < file.file_size) {
            result = mw_mws1_read_string(&file, boundary_offset,
                                         name, sizeof(name));
            if (result != MW_MWS1_OK && result != MW_MWS1_TRUNCATED) {
                mw_mws1_close(&file);
                return fail("string page-boundary read failed", boundary_offset);
            }
        }
    }

    printf("MWS1 reader passed: %lu scripts, %lu nodes, %lu edges\n",
           (unsigned long)file.script_count,
           (unsigned long)file.node_count,
           (unsigned long)file.edge_count);
    mw_mws1_close(&file);
    return 0;
}
