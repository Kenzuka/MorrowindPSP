#ifndef MWPSP_ACTOR_REFS_H
#define MWPSP_ACTOR_REFS_H

#include "components/esm3/reader.h"

typedef struct mw_actor_reference_state {
    uint32_t reference_number;
    uint32_t content_file_index;
    char object_id[MW_ESM3_CELL_NAME_CAPACITY];
    float position[3];
    float rotation[3];
    float scale;
} mw_actor_reference_state;

/* Apply the winning OpenMW CELL reference, or reject a stale baked actor. */
int mw_actor_apply_cell_references(mw_actor_reference_state *actor,
                                    const mw_esm3_cell_ref *references,
                                    uint32_t reference_count,
                                    int merge_valid);

#endif
