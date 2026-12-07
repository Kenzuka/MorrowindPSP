#include "components/input/settings.h"

#include <stdio.h>
#include <string.h>

#define SETTINGS_LINE_CAPACITY 64
#define SETTINGS_TEMP_PATH_CAPACITY 512

enum mw_input_settings_result mw_input_settings_load(
    const char *path, mw_input_settings *settings)
{
    char line[SETTINGS_LINE_CAPACITY];
    FILE *file;
    int saw_header = 0;
    int saw_always_run = 0;
    int always_run = 0;

    if (path == NULL || settings == NULL) return MW_INPUT_SETTINGS_BAD_FORMAT;
    file = fopen(path, "rb");
    if (file == NULL) return MW_INPUT_SETTINGS_NOT_FOUND;
    while (fgets(line, sizeof(line), file) != NULL) {
        size_t length = strlen(line);
        if (length != 0 && line[length - 1] != '\n' && !feof(file)) {
            fclose(file);
            return MW_INPUT_SETTINGS_BAD_FORMAT;
        }
        while (length != 0 && (line[length - 1] == '\n'
                               || line[length - 1] == '\r'))
            line[--length] = '\0';
        if (length == 0) continue;
        if (!saw_header) {
            if (strcmp(line, "MWIS 1") != 0) {
                fclose(file);
                return MW_INPUT_SETTINGS_BAD_FORMAT;
            }
            saw_header = 1;
            continue;
        }
        if (strcmp(line, "always_run=0") == 0 && !saw_always_run) {
            always_run = 0;
            saw_always_run = 1;
        } else if (strcmp(line, "always_run=1") == 0 && !saw_always_run) {
            always_run = 1;
            saw_always_run = 1;
        } else {
            fclose(file);
            return MW_INPUT_SETTINGS_BAD_FORMAT;
        }
    }
    if (ferror(file)) {
        fclose(file);
        return MW_INPUT_SETTINGS_IO_ERROR;
    }
    fclose(file);
    if (!saw_header || !saw_always_run)
        return MW_INPUT_SETTINGS_BAD_FORMAT;
    settings->always_run = always_run;
    return MW_INPUT_SETTINGS_OK;
}

enum mw_input_settings_result mw_input_settings_save(
    const char *path, const mw_input_settings *settings)
{
    char temporary[SETTINGS_TEMP_PATH_CAPACITY];
    FILE *file;
    int length;
    int written;

    if (path == NULL || settings == NULL
        || (settings->always_run != 0 && settings->always_run != 1))
        return MW_INPUT_SETTINGS_BAD_FORMAT;
    length = snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    if (length < 0 || (size_t)length >= sizeof(temporary))
        return MW_INPUT_SETTINGS_BAD_FORMAT;
    file = fopen(temporary, "wb");
    if (file == NULL) return MW_INPUT_SETTINGS_IO_ERROR;
    written = fprintf(file, "MWIS 1\nalways_run=%d\n", settings->always_run);
    {
        int close_result = fclose(file);
        if (written < 0 || close_result != 0) {
            remove(temporary);
            return MW_INPUT_SETTINGS_IO_ERROR;
        }
    }
    if (rename(temporary, path) != 0) {
        remove(temporary);
        return MW_INPUT_SETTINGS_IO_ERROR;
    }
    return MW_INPUT_SETTINGS_OK;
}
