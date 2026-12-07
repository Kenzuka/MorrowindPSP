#ifndef MW_COMPONENTS_RENDER_DEPTH_SORT_H
#define MW_COMPONENTS_RENDER_DEPTH_SORT_H

#include <stdint.h>

typedef struct mw_depth_sort_entry {
    uint32_t key;
    float depth;
} mw_depth_sort_entry;

/* Sort back-to-front (descending view depth), using key for deterministic ties. */
void mw_depth_sort_back_to_front(mw_depth_sort_entry *entries, uint32_t count);

#endif
