#include "components/render/asset_path.h"

#include <stdio.h>
#include <string.h>

static int expect_path(const char *source, const char *expected)
{
    char normalized[128];
    const int result = mw_asset_path_normalize(
        source, normalized, sizeof(normalized));
    if (expected == NULL) return !result;
    return result && strcmp(normalized, expected) == 0;
}

int main(void)
{
    char short_buffer[4];
    if (!expect_path("Textures\\Tx_Stone.TGA", "textures/tx_stone.tga")
        || !expect_path("vfs//textures/stone.dds.ptx",
                        "vfs/textures/stone.dds.ptx")
        || !expect_path("../outside.tga", NULL)
        || !expect_path("textures/../outside.tga", NULL)
        || !expect_path("textures/./stone.tga", NULL)
        || !expect_path("/Textures/stone.tga", "textures/stone.tga")
        || !expect_path("C:\\textures\\stone.tga", NULL)
        || !expect_path("", NULL)
        || mw_asset_path_normalize("textures/stone.tga", short_buffer,
                                   sizeof(short_buffer))) {
        fputs("asset path normalization check failed\n", stderr);
        return 1;
    }
    puts("VFS path normalization and traversal rejection passed");
    return 0;
}
