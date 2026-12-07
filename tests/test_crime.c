#include "components/crime/crime.h"

#include <stdio.h>

int main(void)
{
    mw_inventory inventory = {0};
    int32_t bounty = 125;
    if (!mw_inventory_add(&inventory, "gold_001", 124)
        || !mw_inventory_add(&inventory, "misc_item", 1)
        || mw_crime_pay_fine(&bounty, &inventory)
        || bounty != 125 || mw_inventory_count(&inventory, "gold_001") != 124)
        return 1;
    if (!mw_inventory_add(&inventory, "gold_001", 1)
        || !mw_crime_pay_fine(&bounty, &inventory)
        || bounty != 0 || mw_inventory_count(&inventory, "gold_001") != 0
        || mw_inventory_count(&inventory, "misc_item") != 1)
        return 1;
    if (!mw_crime_pay_fine(&bounty, &inventory))
        return 1;
    bounty = -1;
    if (mw_crime_pay_fine(&bounty, &inventory) || bounty != -1)
        return 1;
    puts("Crime fine payment passed");
    return 0;
}
