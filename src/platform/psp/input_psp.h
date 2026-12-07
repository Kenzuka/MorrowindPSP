#ifndef MWPSP_INPUT_PSP_H
#define MWPSP_INPUT_PSP_H

#include "components/input/bindings.h"

void mwpsp_input_init(void);
void mwpsp_input_read(mw_input_state *state);
void mwpsp_input_default_bindings(mw_input_binding_map *map);
/* Loads PSP action overrides; returns 1 when loaded, 0 when absent, -1 invalid. */
int mwpsp_input_load_bindings(mw_input_binding_map *map,
                              const char *config_path);

#endif
