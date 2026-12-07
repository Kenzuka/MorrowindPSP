#include "components/input/settings.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    const char *path = "input-settings-test.cfg";
    mw_input_settings settings = {0};
    FILE *file;

    remove(path);
    assert(mw_input_settings_load(path, &settings)
           == MW_INPUT_SETTINGS_NOT_FOUND);
    settings.always_run = 1;
    assert(mw_input_settings_save(path, &settings) == MW_INPUT_SETTINGS_OK);
    settings.always_run = 0;
    assert(mw_input_settings_save(path, &settings) == MW_INPUT_SETTINGS_OK);
    settings.always_run = 0;
    assert(mw_input_settings_load(path, &settings) == MW_INPUT_SETTINGS_OK);
    assert(settings.always_run == 0);
    settings.always_run = 1;
    assert(mw_input_settings_save(path, &settings) == MW_INPUT_SETTINGS_OK);

    file = fopen(path, "wb");
    assert(file != NULL);
    assert(fputs("MWIS 1\nalways_run=2\n", file) >= 0);
    assert(fclose(file) == 0);
    settings.always_run = 0;
    assert(mw_input_settings_load(path, &settings)
           == MW_INPUT_SETTINGS_BAD_FORMAT);
    assert(settings.always_run == 0);
    remove(path);
    return 0;
}
