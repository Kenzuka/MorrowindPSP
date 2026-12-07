#include "components/save/slots.h"

#include <stdio.h>

int mw_save_slot_path(char *path, size_t capacity, const char *directory,
                      uint32_t slot_index)
{
    int written;
    if (path == NULL || capacity == 0 || directory == NULL
        || directory[0] == '\0' || slot_index >= MW_SAVE_SLOT_COUNT)
        return 0;
    written = snprintf(path, capacity, "%s/save%02u.sav", directory,
                       (unsigned int)(slot_index + 1));
    return written >= 0 && (size_t)written < capacity;
}

uint32_t mw_save_slot_first(const uint8_t available[MW_SAVE_SLOT_COUNT])
{
    if (available == NULL) return 0;
    for (uint32_t i = 0; i < MW_SAVE_SLOT_COUNT; ++i)
        if (available[i]) return i;
    return 0;
}

uint32_t mw_save_slot_next(const uint8_t available[MW_SAVE_SLOT_COUNT],
                           uint32_t current, int direction)
{
    uint32_t index;
    if (available == NULL || current >= MW_SAVE_SLOT_COUNT
        || (direction != -1 && direction != 1)) return current;
    for (uint32_t step = 0; step < MW_SAVE_SLOT_COUNT; ++step) {
        if (direction > 0)
            index = (current + step + 1) % MW_SAVE_SLOT_COUNT;
        else
            index = (current + MW_SAVE_SLOT_COUNT - (step + 1) % MW_SAVE_SLOT_COUNT)
                % MW_SAVE_SLOT_COUNT;
        if (available[index]) return index;
    }
    return current;
}
