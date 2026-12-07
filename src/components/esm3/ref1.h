#ifndef MWPSP_REF1_H
#define MWPSP_REF1_H

#include <stdint.h>

#include "components/esm3/reader.h"

#define MW_REF1_OBJECT_CAPACITY 128
#define MW_REF1_CELL_CAPACITY 256
#define MW_REF1_RECORD_SIZE 452u

enum mw_ref1_result {
    MW_REF1_OK = 0,
    MW_REF1_IO_ERROR = -1,
    MW_REF1_BAD_FORMAT = -2,
    MW_REF1_TRUNCATED = -3,
    MW_REF1_LIMIT = -4
};

/* Loads a staged REF1 interaction package into the runtime CELL reference
   array. This avoids reopening the ESM after the cell mesh and textures are
   resident, which can fail or stall on PSP. */
enum mw_ref1_result mw_ref1_load(const char *path, mw_esm3_cell_ref *references,
                                 uint32_t capacity, uint32_t *count);

#endif
