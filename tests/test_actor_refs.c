#include "components/actors/actor_refs.h"

#include <assert.h>
#include <math.h>
#include <string.h>

static mw_esm3_cell_ref make_reference(int deleted, int moved)
{
    mw_esm3_cell_ref reference = {0};
    reference.reference_number = 42;
    reference.content_file_index = 3;
    strcpy(reference.object_id, "Guard_NPC");
    reference.position[0] = 100.0f;
    reference.position[1] = 200.0f;
    reference.position[2] = 300.0f;
    reference.rotation[0] = 0.1f;
    reference.rotation[1] = 0.2f;
    reference.rotation[2] = 0.3f;
    reference.scale = 1.5f;
    reference.deleted = deleted;
    reference.moved = moved;
    return reference;
}

static mw_actor_reference_state make_actor(void)
{
    mw_actor_reference_state actor = {0};
    actor.reference_number = 42;
    actor.content_file_index = 3;
    strcpy(actor.object_id, "guard_npc");
    actor.position[0] = 1.0f;
    actor.position[1] = 2.0f;
    actor.position[2] = 3.0f;
    actor.scale = 1.0f;
    return actor;
}

int main(void)
{
    mw_esm3_cell_ref reference = make_reference(0, 0);
    mw_actor_reference_state actor = make_actor();
    assert(mw_actor_apply_cell_references(&actor, &reference, 1, 1));
    assert(actor.position[0] == 100.0f && actor.position[1] == 200.0f
        && actor.position[2] == 300.0f);
    assert(actor.rotation[0] == 0.1f && actor.rotation[1] == 0.2f
        && actor.rotation[2] == 0.3f && actor.scale == 1.5f);

    reference = make_reference(1, 0);
    actor = make_actor();
    assert(!mw_actor_apply_cell_references(&actor, &reference, 1, 1));
    assert(actor.position[0] == 1.0f);
    reference = make_reference(0, 1);
    assert(!mw_actor_apply_cell_references(&actor, &reference, 1, 1));
    reference = make_reference(0, 0);
    strcpy(reference.object_id, "different_actor");
    assert(!mw_actor_apply_cell_references(&actor, &reference, 1, 1));
    reference = make_reference(0, 0);
    reference.position[1] = NAN;
    assert(!mw_actor_apply_cell_references(&actor, &reference, 1, 1));
    assert(actor.position[0] == 1.0f && actor.position[1] == 2.0f);
    assert(mw_actor_apply_cell_references(&actor, NULL, 0, 0));
    assert(actor.position[0] == 1.0f);
    return 0;
}
