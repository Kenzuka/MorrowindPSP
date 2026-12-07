#include "components/render/openmw_nif.h"

#include <assert.h>

int main(void)
{
    assert(mw_openmw_nif_clamp_axes(0, 0) == 0);
    assert(mw_openmw_nif_clamp_axes(1, 0) == MW_OPENMW_NIF_CLAMP_S);
    assert(mw_openmw_nif_clamp_axes(0, 1) == MW_OPENMW_NIF_CLAMP_T);
    assert(mw_openmw_nif_clamp_axes(1, 1)
        == (MW_OPENMW_NIF_CLAMP_S | MW_OPENMW_NIF_CLAMP_T));
    assert(!mw_openmw_nif_alpha_uses_sorted_bin(0));
    assert(mw_openmw_nif_alpha_uses_sorted_bin(MW_OPENMW_NIF_ALPHA_BLEND));
    assert(!mw_openmw_nif_alpha_uses_sorted_bin(
        MW_OPENMW_NIF_ALPHA_BLEND | MW_OPENMW_NIF_ALPHA_NO_SORT));

    const mw_openmw_nif_lod_range range = {
        .minimum_distance = 100.0f,
        .maximum_distance = 250.0f,
        .center = {0.0f, 0.0f, 0.0f}
    };

    assert(!mw_openmw_nif_lod_range_contains(&range, 99.99f));
    assert(mw_openmw_nif_lod_range_contains(&range, 100.0f));
    assert(mw_openmw_nif_lod_range_contains(&range, 249.99f));
    assert(!mw_openmw_nif_lod_range_contains(&range, 250.0f));
    assert(!mw_openmw_nif_lod_range_contains(NULL, 120.0f));
    return 0;
}
