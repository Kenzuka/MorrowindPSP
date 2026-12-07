#include "components/items/container_cache.h"

#include <stdio.h>
#include <string.h>

static int check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "container cache: %s\n", message);
        return 0;
    }
    return 1;
}

int main(void)
{
    static mw_container_cache cache;
    mw_container_cache_entry *entry;
    int dropped = -1;
    uint32_t i;
    char name[32];
    char long_name[MW_CONTAINER_CACHE_CELL_CAPACITY + 16];

    mw_container_cache_reset(&cache);
    for (i = 0; i < MW_CONTAINER_CACHE_CAPACITY; ++i) {
        snprintf(name, sizeof(name), "chest_%lu", (unsigned long)i);
        entry = mw_container_cache_acquire(&cache, 100 + i, "Seyda Neen", name, &dropped);
        if (!check(entry != NULL && dropped == 0, "fresh slots must not evict"))
            return 1;
        mw_inventory_add(&entry->inventory, "gold_001", (int32_t)(i + 1));
        entry->changed = i != 5;
    }
    if (!check(mw_container_cache_acquire(&cache, 999, "Seyda Neen", "x", &dropped) != NULL
               && dropped == 0 && cache.entries[5].reference_number == 999
               && cache.entries[4].changed == 1,
               "unchanged entry 5 is evicted before changed entries"))
        return 1;
    entry = mw_container_cache_find(&cache, 100, "SEYDA NEEN", "CHEST_0");
    if (!check(entry != NULL && mw_inventory_count(&entry->inventory, "gold_001") == 1,
               "lookup is case-insensitive and keeps changed contents"))
        return 1;
    entry->changed = 1;
    mw_container_cache_find(&cache, 999, "Seyda Neen", "x")->changed = 1;
    mw_container_cache_acquire(&cache, 1000, "Seyda Neen", "y", &dropped);
    if (!check(dropped == 1, "all-changed cache reports a changed eviction"))
        return 1;
    if (!check(mw_container_cache_find(&cache, 106, "Seyda Neen", "chest_6") == NULL
               && mw_container_cache_find(&cache, 100, "Seyda Neen", "chest_0") != NULL,
               "changed eviction follows round-robin order"))
        return 1;
    if (!check(mw_container_cache_find(&cache, 102, "Other Cell", "chest_2") == NULL,
               "same reference and ID in another cell do not match"))
        return 1;
    if (!check(mw_container_cache_find(&cache, 102, "Seyda Neen", "chest_2") != NULL,
               "matching reference, cell, and ID are found"))
        return 1;
    if (!check(mw_container_cache_acquire(&cache, 1, NULL, "x", &dropped) == NULL
               && mw_container_cache_acquire(&cache, 1, "cell", NULL, &dropped) == NULL,
               "null cell or ID is rejected"))
        return 1;
    memset(long_name, 'n', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    if (!check(mw_container_cache_acquire(&cache, 1, long_name, "x", &dropped) == NULL,
               "over-long cell name is rejected rather than truncated"))
        return 1;
    mw_container_cache_reset(&cache);
    for (i = 0; i < MW_CONTAINER_CACHE_CAPACITY; ++i) {
        snprintf(name, sizeof(name), "crate_%lu", (unsigned long)i);
        entry = mw_container_cache_acquire(&cache, 500 + i, "Balmora", name, &dropped);
        if (!check(entry != NULL, "capacity fills without failure"))
            return 1;
        entry->changed = 1;
    }
    entry = mw_container_cache_acquire(&cache, 9000, "Balmora", "crate_new", &dropped);
    if (!check(entry != NULL && dropped == 1
               && mw_container_cache_find(&cache, 500, "Balmora", "crate_0") == NULL
               && mw_container_cache_find(&cache, 501, "Balmora", "crate_1") != NULL,
               "a full changed cache forgets only the oldest changed container"))
        return 1;
    mw_container_cache_reset(&cache);
    if (!check(mw_container_cache_find(&cache, 1000, "Seyda Neen", "y") == NULL,
               "reset clears entries"))
        return 1;
    puts("container cache eviction and lookup passed");
    return 0;
}
