#include "components/items/container_cache.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static int equal_folded(const char *left, const char *right)
{
    while (*left && *right) {
        if (tolower((unsigned char)*left++) != tolower((unsigned char)*right++))
            return 0;
    }
    return *left == *right;
}

void mw_container_cache_reset(mw_container_cache *cache)
{
    if (cache == NULL) return;
    memset(cache, 0, sizeof(*cache));
}

mw_container_cache_entry *mw_container_cache_find(mw_container_cache *cache,
                                                  uint32_t reference_number,
                                                  const char *cell,
                                                  const char *id)
{
    return mw_container_cache_find_reference(cache, 0, reference_number,
                                             cell, id);
}

mw_container_cache_entry *mw_container_cache_find_reference(
    mw_container_cache *cache, uint32_t content_file_index,
    uint32_t reference_number, const char *cell, const char *id)
{
    uint32_t i;
    if (cache == NULL || cell == NULL || id == NULL) return NULL;
    for (i = 0; i < MW_CONTAINER_CACHE_CAPACITY; ++i) {
        mw_container_cache_entry *entry = &cache->entries[i];
        if (entry->valid && entry->content_file_index == content_file_index
            && entry->reference_number == reference_number
            && equal_folded(entry->cell, cell) && equal_folded(entry->id, id))
            return entry;
    }
    return NULL;
}

static uint32_t choose_slot(const mw_container_cache *cache, int *evicted_changed)
{
    uint32_t pass, offset;
    /* Pass 0: free slot. Pass 1: unchanged entry. Pass 2: oldest changed entry. */
    for (pass = 0; pass < 3; ++pass) {
        for (offset = 0; offset < MW_CONTAINER_CACHE_CAPACITY; ++offset) {
            uint32_t slot = (cache->next_slot + offset) % MW_CONTAINER_CACHE_CAPACITY;
            const mw_container_cache_entry *entry = &cache->entries[slot];
            if ((pass == 0 && !entry->valid)
                || (pass == 1 && entry->valid && !entry->changed)
                || (pass == 2 && entry->valid && entry->changed)) {
                *evicted_changed = pass == 2;
                return slot;
            }
        }
    }
    return MW_CONTAINER_CACHE_CAPACITY;
}

mw_container_cache_entry *mw_container_cache_acquire(mw_container_cache *cache,
                                                     uint32_t reference_number,
                                                     const char *cell,
                                                     const char *id,
                                                     int *evicted_changed)
{
    return mw_container_cache_acquire_reference(cache, 0, reference_number,
                                                cell, id, evicted_changed);
}

mw_container_cache_entry *mw_container_cache_acquire_reference(
    mw_container_cache *cache, uint32_t content_file_index,
    uint32_t reference_number, const char *cell, const char *id,
    int *evicted_changed)
{
    uint32_t slot;
    int dropped = 0;
    mw_container_cache_entry *entry;
    if (cache == NULL || cell == NULL || id == NULL || evicted_changed == NULL
        || strlen(cell) >= MW_CONTAINER_CACHE_CELL_CAPACITY
        || strlen(id) >= MW_CONTAINER_CACHE_ID_CAPACITY)
        return NULL;
    slot = choose_slot(cache, &dropped);
    if (slot >= MW_CONTAINER_CACHE_CAPACITY) return NULL;
    entry = &cache->entries[slot];
    memset(entry, 0, sizeof(*entry));
    entry->valid = 1;
    entry->content_file_index = content_file_index;
    entry->reference_number = reference_number;
    snprintf(entry->cell, sizeof(entry->cell), "%s", cell);
    snprintf(entry->id, sizeof(entry->id), "%s", id);
    cache->next_slot = (slot + 1) % MW_CONTAINER_CACHE_CAPACITY;
    *evicted_changed = dropped;
    return entry;
}
