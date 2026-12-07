#include "depth_sort.h"

#include <stdlib.h>

static int compare_depth(const void *left, const void *right)
{
    const mw_depth_sort_entry *a = (const mw_depth_sort_entry *)left;
    const mw_depth_sort_entry *b = (const mw_depth_sort_entry *)right;
    if (a->depth > b->depth) return -1;
    if (a->depth < b->depth) return 1;
    return a->key < b->key ? -1 : a->key > b->key ? 1 : 0;
}

void mw_depth_sort_back_to_front(mw_depth_sort_entry *entries, uint32_t count)
{
    if (entries == NULL || count < 2) return;
    qsort(entries, count, sizeof(*entries), compare_depth);
}
