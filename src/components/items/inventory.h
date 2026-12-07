#ifndef MWPSP_INVENTORY_H
#define MWPSP_INVENTORY_H

#include <stdint.h>

#define MW_INVENTORY_ITEM_LIMIT 256
#define MW_INVENTORY_ID_CAPACITY 96

typedef struct mw_inventory_item {
    char id[MW_INVENTORY_ID_CAPACITY];
    int32_t count;
} mw_inventory_item;

typedef struct mw_inventory {
    mw_inventory_item items[MW_INVENTORY_ITEM_LIMIT];
    uint32_t count;
} mw_inventory;

int mw_inventory_add(mw_inventory *inventory, const char *item_id, int32_t count);
int32_t mw_inventory_remove(mw_inventory *inventory, const char *item_id, int32_t count);
int32_t mw_inventory_count(const mw_inventory *inventory, const char *item_id);

#endif
