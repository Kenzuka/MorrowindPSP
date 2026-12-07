#include "components/crime/crime.h"

int mw_crime_pay_fine(int32_t *bounty, mw_inventory *inventory)
{
    int32_t fine;
    if (bounty == 0 || inventory == 0 || *bounty < 0)
        return 0;
    fine = *bounty;
    if (fine == 0)
        return 1;
    if (mw_inventory_count(inventory, "gold_001") < fine)
        return 0;
    if (mw_inventory_remove(inventory, "gold_001", fine) != fine)
        return 0;
    *bounty = 0;
    return 1;
}
