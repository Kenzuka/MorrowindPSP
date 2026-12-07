#include "components/render/depth_sort.h"

#include <assert.h>
#include <stddef.h>

int main(void)
{
    mw_depth_sort_entry entries[] = {
        { .key = 4, .depth = 8.0f },
        { .key = 2, .depth = 12.0f },
        { .key = 1, .depth = 12.0f },
        { .key = 3, .depth = -2.0f },
    };
    mw_depth_sort_back_to_front(entries, 4);
    assert(entries[0].key == 1 && entries[0].depth == 12.0f);
    assert(entries[1].key == 2 && entries[1].depth == 12.0f);
    assert(entries[2].key == 4 && entries[2].depth == 8.0f);
    assert(entries[3].key == 3 && entries[3].depth == -2.0f);
    mw_depth_sort_back_to_front(NULL, 4);
    mw_depth_sort_back_to_front(entries, 0);
    return 0;
}
