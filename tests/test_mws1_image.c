/* Checks that an MWS1 package read from its in-memory image matches cached
 * file reads for every script, local, global, node, child link, and string.
 *
 *   cc -std=c99 -O2 -Wall -Wextra -Werror -I src tests/test_mws1_image.c \
 *     src/components/script/mws1.c -o /tmp/test_mws1_image
 *   /tmp/test_mws1_image build/scripts.mws
 */
#include "components/script/mws1.h"

#include <stdio.h>
#include <string.h>

static int fail(const char *what, uint32_t index)
{
    fprintf(stderr, "MWS1 image mismatch: %s at %lu\n", what, (unsigned long)index);
    return 1;
}

static int same_node(const mw_mws1_node *left, const mw_mws1_node *right)
{
    return left->kind == right->kind && left->opcode == right->opcode
        && left->child_count == right->child_count
        && memcmp(&left->number, &right->number, sizeof(left->number)) == 0
        && left->text_offset == right->text_offset
        && left->first_child == right->first_child;
}

int main(int argc, char **argv)
{
    mw_mws1_file cached, image;
    uint32_t i, j;
    char left_text[512], right_text[512];

    if (argc != 2) {
        fprintf(stderr, "usage: %s scripts.mws\n", argv[0]);
        return 2;
    }
    if (mw_mws1_open(&cached, argv[1]) != MW_MWS1_OK)
        return 1;
    if (mw_mws1_open(&image, argv[1]) != MW_MWS1_OK
        || mw_mws1_load_image(&image) != MW_MWS1_OK
        || mw_mws1_load_image(&image) != MW_MWS1_BAD_FORMAT) {
        mw_mws1_close(&cached);
        mw_mws1_close(&image);
        return 1;
    }
    if (cached.script_count != image.script_count
        || cached.local_count != image.local_count
        || cached.global_count != image.global_count
        || cached.node_count != image.node_count
        || cached.edge_count != image.edge_count)
        return fail("table counts", 0);

    for (i = 0; i < cached.script_count; ++i) {
        mw_mws1_script a, b;
        if (mw_mws1_read_script(&cached, i, &a) != MW_MWS1_OK
            || mw_mws1_read_script(&image, i, &b) != MW_MWS1_OK
            || a.name_offset != b.name_offset || a.first_local != b.first_local
            || a.local_count != b.local_count || a.root_node != b.root_node)
            return fail("script", i);
        if (mw_mws1_read_string(&cached, a.name_offset, left_text, sizeof(left_text)) != MW_MWS1_OK
            || mw_mws1_read_string(&image, b.name_offset, right_text, sizeof(right_text)) != MW_MWS1_OK
            || strcmp(left_text, right_text) != 0)
            return fail("script name", i);
    }
    for (i = 0; i < cached.local_count; ++i) {
        mw_mws1_local a, b;
        if (mw_mws1_read_local(&cached, i, &a) != MW_MWS1_OK
            || mw_mws1_read_local(&image, i, &b) != MW_MWS1_OK
            || a.name_offset != b.name_offset || a.type != b.type)
            return fail("local", i);
    }
    for (i = 0; i < cached.global_count; ++i) {
        mw_mws1_global a, b;
        if (mw_mws1_read_global(&cached, i, &a) != MW_MWS1_OK
            || mw_mws1_read_global(&image, i, &b) != MW_MWS1_OK
            || a.name_offset != b.name_offset || a.type != b.type
            || memcmp(&a.value, &b.value, sizeof(a.value)) != 0)
            return fail("global", i);
    }
    for (i = 0; i < cached.node_count; ++i) {
        mw_mws1_node a, b;
        if (mw_mws1_read_node(&cached, i, &a) != MW_MWS1_OK
            || mw_mws1_read_node(&image, i, &b) != MW_MWS1_OK
            || !same_node(&a, &b))
            return fail("node", i);
        if (a.kind == 2 && a.text_offset != 0) {
            if (mw_mws1_read_string(&cached, a.text_offset, left_text, sizeof(left_text)) < MW_MWS1_OK
                || mw_mws1_read_string(&image, b.text_offset, right_text, sizeof(right_text)) < MW_MWS1_OK
                || strcmp(left_text, right_text) != 0)
                return fail("node string", i);
        }
        for (j = 0; j < a.child_count; ++j) {
            uint32_t left_child, right_child;
            if (mw_mws1_read_child(&cached, a.first_child + j, &left_child) != MW_MWS1_OK
                || mw_mws1_read_child(&image, a.first_child + j, &right_child) != MW_MWS1_OK
                || left_child != right_child)
                return fail("child link", i);
        }
    }
    mw_mws1_close(&cached);
    mw_mws1_close(&image);
    puts("MWS1 image reads match cached file reads");
    return 0;
}
