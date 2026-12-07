#ifndef MW_RENDER_ASSET_PATH_H
#define MW_RENDER_ASSET_PATH_H

#include <stddef.h>

/* Normalize a VFS-relative asset path, rejecting absolute and traversal paths. */
int mw_asset_path_normalize(const char *source, char *destination,
                            size_t destination_capacity);

#endif
