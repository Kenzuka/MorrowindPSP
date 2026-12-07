#include "components/esm3/reader.h"

#include <assert.h>
#include <string.h>

int main(int argc, char **argv)
{
    mw_esm3_index index = {0};
    char path[512];

    assert(argc == 3);
    assert(mw_esm3_content_list_open(&index, argv[1], argv[2]) == MW_ESM3_OK);
    assert(mw_esm3_index_find_placed_model(&index, "TEST_CRATE", path,
        sizeof(path)) == MW_ESM3_OK);
    assert(strcmp(path, "meshes/override.nif") == 0);
    assert(mw_esm3_index_find_placed_name(&index, "FIXTURE_ACTIVATOR", path,
        sizeof(path)) == MW_ESM3_OK);
    assert(strcmp(path, "Overridden Activator") == 0);
    assert(mw_esm3_index_find_placed_name(&index, "unrelated", path,
        sizeof(path)) == MW_ESM3_OK);
    assert(path[0] == '\0');
    assert(mw_esm3_index_find_placed_model(&index, "unrelated", path,
        sizeof(path)) == MW_ESM3_OK);
    assert(strcmp(path, "meshes/other.nif") == 0);
    assert(mw_esm3_index_find_placed_model(&index, "test_door", path,
        sizeof(path)) == MW_ESM3_INDEX_NOT_FOUND);
    assert(path[0] == '\0');
    assert(mw_esm3_index_find_placed_model(&index, "lamp", path,
        sizeof(path)) == MW_ESM3_OK);
    assert(strcmp(path, "meshes/lamp.nif") == 0);
    assert(mw_esm3_index_find_placed_model(&index, "invisible_light", path,
        sizeof(path)) == MW_ESM3_OK);
    assert(path[0] == '\0');
    assert(mw_esm3_index_find_placed_model(&index, "native_creature", path,
        sizeof(path)) == MW_ESM3_INDEX_NOT_FOUND);
    assert(path[0] == '\0');
    assert(mw_esm3_index_find_creature_model(&index, "native_creature", path,
        sizeof(path)) == MW_ESM3_OK);
    assert(strcmp(path, "meshes/creatures/rat.nif") == 0);
    static const char *const model_ids[] = {
        "model_alch", "model_appa", "model_armo", "model_book",
        "model_clot", "model_ingr", "model_lock", "model_misc",
        "model_prob", "model_repa", "model_weap"
    };
    static const char *const model_paths[] = {
        "meshes/alch.nif", "meshes/appa.nif", "meshes/armo.nif",
        "meshes/book.nif", "meshes/clot.nif", "meshes/ingr.nif",
        "meshes/lock.nif", "meshes/misc.nif", "meshes/prob.nif",
        "meshes/repa.nif", "meshes/weap.nif"
    };
    for (size_t i = 0; i < sizeof(model_ids) / sizeof(model_ids[0]); ++i) {
        assert(mw_esm3_index_find_placed_model(&index, model_ids[i], path,
            sizeof(path)) == MW_ESM3_OK);
        assert(strcmp(path, model_paths[i]) == 0);
    }
    {
        mw_esm3_cell_ref references[8] = {0};
        uint32_t reference_count = 0;
        int found_override = 0;
        int found_deletion = 0;
        assert(mw_esm3_cell_refs_collect(&index,
            mw_esm3_content_first_path(&index), "OpenMW Merge Fixture",
            0, 0, 0, references,
            (uint32_t)(sizeof(references) / sizeof(references[0])),
            &reference_count) == MW_ESM3_OK);
        assert(reference_count == 2);
        for (uint32_t i = 0; i < reference_count; ++i) {
            if (references[i].reference_number == 1) {
                assert(!references[i].deleted);
                assert(references[i].content_file_index == 0);
                assert(references[i].source_content_file_index == 1);
                assert(references[i].position[0] == 10.0f);
                assert(references[i].position[1] == 20.0f);
                assert(references[i].position[2] == 30.0f);
                found_override = 1;
            } else if (references[i].reference_number == 2) {
                assert(references[i].deleted);
                found_deletion = 1;
            }
        }
        assert(found_override && found_deletion);
        memset(references, 0, sizeof(references));
        reference_count = 0;
        assert(mw_esm3_cell_refs_collect(&index,
            mw_esm3_content_first_path(&index), NULL,
            3, 4, 1, references,
            (uint32_t)(sizeof(references) / sizeof(references[0])),
            &reference_count) == MW_ESM3_OK);
        assert(reference_count == 1);
        assert(references[0].reference_number == 3);
        assert(references[0].content_file_index == 0);
        assert(references[0].moved_to_cell && !references[0].moved);
        assert(references[0].position[0] == 40.0f);
        assert(references[0].position[1] == 50.0f);
        assert(references[0].position[2] == 60.0f);
        assert(mw_esm3_cell_refs_collect(&index,
            mw_esm3_content_first_path(&index), NULL,
            5, 6, 1, references,
            (uint32_t)(sizeof(references) / sizeof(references[0])),
            &reference_count) == MW_ESM3_OK);
        assert(reference_count == 1);
        assert(references[0].reference_number == 4);
        assert(references[0].content_file_index == 0);
        assert(references[0].moved_to_cell && !references[0].moved);
        assert(references[0].position[0] == 14.0f);
        assert(references[0].position[1] == 15.0f);
        assert(references[0].position[2] == 16.0f);
        assert(mw_esm3_cell_refs_collect(&index,
            mw_esm3_content_first_path(&index), NULL,
            7, 8, 1, references,
            (uint32_t)(sizeof(references) / sizeof(references[0])),
            &reference_count) == MW_ESM3_OK);
        assert(reference_count == 1);
        assert(references[0].reference_number == 5);
        assert(references[0].moved_to_cell && !references[0].moved);
        assert(!references[0].deleted);
        assert(mw_esm3_cell_refs_collect(&index,
            mw_esm3_content_first_path(&index), NULL,
            15, 16, 1, references,
            (uint32_t)(sizeof(references) / sizeof(references[0])),
            &reference_count) == MW_ESM3_OK);
        assert(reference_count == 0);
        assert(mw_esm3_cell_refs_collect(&index,
            mw_esm3_content_first_path(&index), NULL,
            17, 18, 1, references,
            (uint32_t)(sizeof(references) / sizeof(references[0])),
            &reference_count) == MW_ESM3_OK);
        assert(reference_count == 1);
        assert(references[0].reference_number == 6);
        assert(references[0].moved_to_cell && !references[0].moved);
        assert(references[0].position[0] == 90.0f);
        assert(references[0].position[1] == 91.0f);
        assert(references[0].position[2] == 92.0f);
    }
    mw_esm3_index_close(&index);
    return 0;
}
