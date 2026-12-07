#ifndef MWPSP_CRIME_H
#define MWPSP_CRIME_H

#include <stdint.h>
#include "components/items/inventory.h"

/* Pay the player's full bounty from carried gold_001 coins, atomically. */
int mw_crime_pay_fine(int32_t *bounty, mw_inventory *inventory);

#endif
