#ifndef MWPSP_ITEM_USE_H
#define MWPSP_ITEM_USE_H

#include "components/items/itm1.h"
#include "components/player/stats.h"

/* Apply supported self-restoration effects from a consumed potion. */
int mw_item_apply_potion(mw_player_stats *stats, const mw_itm1_info *item);

#endif
