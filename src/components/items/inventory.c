#include "components/items/inventory.h"

#include <ctype.h>
#include <limits.h>
#include <string.h>

static int equal_folded(const char *left, const char *right)
{
    while (*left && *right) {
        if (tolower((unsigned char)*left) != tolower((unsigned char)*right))
            return 0;
        ++left;
        ++right;
    }
    return *left == *right;
}

static int find_item(const mw_inventory *inventory, const char *item_id)
{
    uint32_t i;
    for (i = 0; i < inventory->count; ++i)
        if (equal_folded(inventory->items[i].id, item_id))
            return (int)i;
    return -1;
}

int mw_inventory_add(mw_inventory *inventory, const char *item_id, int32_t count)
{
    int index;
    size_t length;
    uint32_t i;
    if (!inventory || !item_id || count <= 0)
        return 0;
    index = find_item(inventory, item_id);
    if (index >= 0) {
        if (inventory->items[index].count > INT_MAX - count)
            inventory->items[index].count = INT_MAX;
        else
            inventory->items[index].count += count;
        return 1;
    }
    if (inventory->count >= MW_INVENTORY_ITEM_LIMIT)
        return 0;
    length = strlen(item_id);
    if (length >= sizeof(inventory->items[0].id))
        return 0;
    index = (int)inventory->count++;
    for (i = 0; i <= length; ++i)
        inventory->items[index].id[i] = (char)tolower((unsigned char)item_id[i]);
    inventory->items[index].count = count;
    return 1;
}

int32_t mw_inventory_remove(mw_inventory *inventory, const char *item_id, int32_t count)
{
    int index;
    int32_t removed;
    uint32_t i;
    if (!inventory || !item_id || count <= 0)
        return 0;
    index = find_item(inventory, item_id);
    if (index < 0)
        return 0;
    removed = inventory->items[index].count < count
        ? inventory->items[index].count : count;
    inventory->items[index].count -= removed;
    if (inventory->items[index].count == 0) {
        for (i = (uint32_t)index + 1; i < inventory->count; ++i)
            inventory->items[i - 1] = inventory->items[i];
        inventory->count--;
    }
    return removed;
}

int32_t mw_inventory_count(const mw_inventory *inventory, const char *item_id)
{
    int index;
    if (!inventory || !item_id)
        return 0;
    index = find_item(inventory, item_id);
    return index >= 0 ? inventory->items[index].count : 0;
}
