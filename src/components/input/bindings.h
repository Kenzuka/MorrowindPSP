#ifndef MWPSP_INPUT_BINDINGS_H
#define MWPSP_INPUT_BINDINGS_H

#include "components/input/actions.h"
#include "components/input/input.h"

#define MW_INPUT_MAX_BINDINGS 64

enum mw_input_binding_source {
    MW_INPUT_BIND_BUTTON = 0,
    MW_INPUT_BIND_ANALOG_X = 1,
    MW_INPUT_BIND_ANALOG_Y = 2
};

typedef struct mw_input_binding {
    uint8_t action;
    uint8_t source;
    int8_t direction;
    uint32_t button;
} mw_input_binding;

typedef struct mw_input_binding_map {
    mw_input_binding entries[MW_INPUT_MAX_BINDINGS];
    uint32_t count;
    float dead_zone;
} mw_input_binding_map;

typedef struct mw_input_actions {
    float value[MW_ACTION_LAST];
} mw_input_actions;

void mw_input_bindings_clear(mw_input_binding_map *map, float dead_zone);
int mw_input_bind_button(mw_input_binding_map *map, int action, uint32_t button);
int mw_input_bind_axis(mw_input_binding_map *map, int action, int source, int direction);
void mw_input_resolve(const mw_input_state *state,
                      const mw_input_binding_map *map,
                      mw_input_actions *actions);
float mw_input_action_value(const mw_input_actions *actions, int action);
int mw_input_action_is_active(const mw_input_actions *actions, int action);
/* Resolve paired directional actions to a signed axis while retaining analog magnitude. */
float mw_input_action_axis(const mw_input_actions *actions,
                           int positive_action, int negative_action);
/* Clamp a paired movement vector to unit magnitude without changing partial input. */
void mw_input_normalize_movement(float *forward, float *strafe);
int mw_input_action_has_axis_binding(const mw_input_binding_map *map,
                                     int action);
/* Apply OpenMW's smooth-controller threshold and walking/run-speed interpolation. */
void mw_input_remap_controller_movement(float *forward, float *strafe,
                                        float walk_run_ratio,
                                        int always_run, int *running);
int mw_input_action_just_pressed(const mw_input_actions *current,
                                 const mw_input_actions *previous,
                                 int action);

#endif
