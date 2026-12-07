#include "components/save/slots.h"

#include <assert.h>
#include <string.h>

int main(void)
{
    char path[MW_SAVE_SLOT_PATH_CAPACITY];
    uint8_t available[MW_SAVE_SLOT_COUNT] = {0};
    assert(mw_save_slot_path(path, sizeof(path), "ms0:/game/data", 0));
    assert(strcmp(path, "ms0:/game/data/save01.sav") == 0);
    assert(mw_save_slot_path(path, sizeof(path), "data", 9));
    assert(strcmp(path, "data/save10.sav") == 0);
    assert(!mw_save_slot_path(path, sizeof(path), "data", 10));
    assert(!mw_save_slot_path(path, 4, "data", 0));

    available[2] = 1;
    available[7] = 1;
    assert(mw_save_slot_first(available) == 2);
    assert(mw_save_slot_next(available, 2, 1) == 7);
    assert(mw_save_slot_next(available, 7, 1) == 2);
    assert(mw_save_slot_next(available, 2, -1) == 7);
    memset(available, 0, sizeof(available));
    assert(mw_save_slot_first(available) == 0);
    assert(mw_save_slot_next(available, 3, 1) == 3);
    return 0;
}
