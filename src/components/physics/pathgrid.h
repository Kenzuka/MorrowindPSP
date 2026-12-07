#ifndef MWPSP_PATHGRID_H
#define MWPSP_PATHGRID_H

#include "components/physics/collision_grid.h"

typedef struct mw_pathgrid_node {
    float position[3];
    uint32_t first_link;
    uint32_t link_count;
} mw_pathgrid_node;

typedef struct mw_pathgrid {
    mw_pathgrid_node *nodes;
    uint32_t *links;
    uint32_t node_count;
    uint32_t link_count;
} mw_pathgrid;

void mw_pathgrid_clear(mw_pathgrid *pathgrid);
int mw_pathgrid_load(mw_pathgrid *pathgrid, const void *data, size_t size);
int mw_pathgrid_next_waypoint(const mw_pathgrid *pathgrid,
                              const mw_collision_grid *collision,
                              const float from[3], const float to[3],
                              float waypoint[3]);
int mw_pathgrid_choose_wander_target(const mw_pathgrid *pathgrid,
                                    const float origin[3],
                                    float radius, float target[3]);

#endif
