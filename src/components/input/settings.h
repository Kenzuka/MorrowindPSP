#ifndef MWPSP_INPUT_SETTINGS_H
#define MWPSP_INPUT_SETTINGS_H

enum mw_input_settings_result {
    MW_INPUT_SETTINGS_OK = 0,
    MW_INPUT_SETTINGS_NOT_FOUND = 1,
    MW_INPUT_SETTINGS_IO_ERROR = 2,
    MW_INPUT_SETTINGS_BAD_FORMAT = 3
};

typedef struct mw_input_settings {
    int always_run;
} mw_input_settings;

enum mw_input_settings_result mw_input_settings_load(
    const char *path, mw_input_settings *settings);
enum mw_input_settings_result mw_input_settings_save(
    const char *path, const mw_input_settings *settings);

#endif
