#include "actor_refs.h"

#include <math.h>
#include <string.h>

static int actor_id_equal(const char *left, const char *right)
{
    unsigned char a;
    unsigned char b;
    if (left == NULL || right == NULL) return 0;
    do {
        a = (unsigned char)*left++;
        b = (unsigned char)*right++;
        if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + ('a' - 'A'));
        if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + ('a' - 'A'));
        if (a != b) return 0;
    } while (a != '\0');
    return 1;
}

int mw_actor_apply_cell_references(mw_actor_reference_state *actor,
                                    const mw_esm3_cell_ref *references,
                                    uint32_t reference_count,
                                    int merge_valid)
{
    const mw_esm3_cell_ref *winning = NULL;
    if (actor == NULL || (references == NULL && reference_count != 0))
        return 0;
    if (!merge_valid) return 1;
    for (uint32_t i = 0; i < reference_count; ++i) {
        if (references[i].content_file_index == actor->content_file_index
            && references[i].reference_number == actor->reference_number) {
            if (!references[i].deleted && !references[i].moved)
                winning = &references[i];
            break;
        }
    }
    if (winning == NULL || !actor_id_equal(actor->object_id, winning->object_id)
        || !isfinite(winning->scale) || winning->scale <= 0.0f
        || winning->scale > 100.0f)
        return 0;
    for (unsigned int axis = 0; axis < 3; ++axis) {
        if (!isfinite(winning->position[axis])
            || !isfinite(winning->rotation[axis]))
            return 0;
    }
    memcpy(actor->position, winning->position, sizeof(actor->position));
    memcpy(actor->rotation, winning->rotation, sizeof(actor->rotation));
    actor->scale = winning->scale;
    return 1;
}
