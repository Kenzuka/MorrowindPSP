#ifndef MWPSP_NAVIGATION_H
#define MWPSP_NAVIGATION_H

#include "components/physics/collision_grid.h"

/* Return the next Morrowind-space waypoint around static cell collision.
   A direct clear route returns the destination itself. */
int mw_navigation_next_waypoint(mw_collision_grid *grid,
                               const float from[3], const float to[3],
                               float waypoint[3]);

#endif
