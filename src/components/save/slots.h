#ifndef MWPSP_SAVE_SLOTS_H
#define MWPSP_SAVE_SLOTS_H

#include <stddef.h>
#include <stdint.h>

#define MW_SAVE_SLOT_COUNT 10u
#define MW_SAVE_SLOT_PATH_CAPACITY 512u

int mw_save_slot_path(char *path, size_t capacity, const char *directory,
                      uint32_t slot_index);
uint32_t mw_save_slot_first(const uint8_t available[MW_SAVE_SLOT_COUNT]);
uint32_t mw_save_slot_next(const uint8_t available[MW_SAVE_SLOT_COUNT],
                           uint32_t current, int direction);

#endif
