#ifndef MWPSP_ITEMS_CONTAINER_CACHE_H
#define MWPSP_ITEMS_CONTAINER_CACHE_H

#include <stdint.h>

#include "components/items/inventory.h"

#define MW_CONTAINER_CACHE_CAPACITY 64
#define MW_CONTAINER_CACHE_CELL_CAPACITY 256
#define MW_CONTAINER_CACHE_ID_CAPACITY 256

typedef struct mw_container_cache_entry {
    int valid;
    int changed;
    uint32_t content_file_index;
    uint32_t reference_number;
    char cell[MW_CONTAINER_CACHE_CELL_CAPACITY];
    char id[MW_CONTAINER_CACHE_ID_CAPACITY];
    mw_inventory inventory;
} mw_container_cache_entry;

typedef struct mw_container_cache {
    mw_container_cache_entry entries[MW_CONTAINER_CACHE_CAPACITY];
    uint32_t next_slot;
} mw_container_cache;

void mw_container_cache_reset(mw_container_cache *cache);
mw_container_cache_entry *mw_container_cache_find(mw_container_cache *cache,
                                                  uint32_t reference_number,
                                                  const char *cell,
                                                  const char *id);
mw_container_cache_entry *mw_container_cache_find_reference(
    mw_container_cache *cache, uint32_t content_file_index,
    uint32_t reference_number, const char *cell, const char *id);
/* Returns an empty, unchanged entry. Unchanged entries are evicted before
   changed ones; evicted_changed reports when a changed entry was dropped. */
mw_container_cache_entry *mw_container_cache_acquire(mw_container_cache *cache,
                                                     uint32_t reference_number,
                                                     const char *cell,
                                                     const char *id,
                                                     int *evicted_changed);
mw_container_cache_entry *mw_container_cache_acquire_reference(
    mw_container_cache *cache, uint32_t content_file_index,
    uint32_t reference_number, const char *cell, const char *id,
    int *evicted_changed);

#endif
