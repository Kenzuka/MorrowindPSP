#include "components/input/actions.h"
#include "components/input/bindings.h"

#include <assert.h>
#include <math.h>

int main(void)
{
    mw_input_binding_map bindings;
    mw_input_state state = {0};
    mw_input_actions actions;
    mw_input_actions previous = {0};

    mw_input_bindings_clear(&bindings, 0.1f);
    assert(mw_input_bind_button(&bindings, MW_ACTION_UI_ACCEPT, MW_INPUT_CROSS));
    assert(mw_input_bind_button(&bindings, MW_ACTION_UI_CANCEL, MW_INPUT_CIRCLE));
    assert(mw_input_bind_button(&bindings, MW_ACTION_TOGGLE_HUD,
                                MW_INPUT_SELECT));
    assert(mw_input_bind_axis(&bindings, MW_ACTION_MOVE_FORWARD,
                              MW_INPUT_BIND_ANALOG_Y, -1));
    assert(mw_input_action_has_axis_binding(&bindings,
                                            MW_ACTION_MOVE_FORWARD));
    assert(!mw_input_action_has_axis_binding(&bindings, MW_ACTION_MOVE_BACKWARD));

    state.buttons = MW_INPUT_CROSS;
    state.analog_y = 0;
    mw_input_resolve(&state, &bindings, &actions);
    assert(mw_input_action_just_pressed(&actions, &previous,
                                        MW_ACTION_UI_ACCEPT));
    assert(!mw_input_action_is_active(&actions, MW_ACTION_UI_CANCEL));
    assert(mw_input_action_value(&actions, MW_ACTION_MOVE_FORWARD) > 0.99f);
    assert(mw_input_action_axis(&actions, MW_ACTION_MOVE_FORWARD,
                                MW_ACTION_MOVE_BACKWARD) > 0.99f);

    previous = actions;
    mw_input_resolve(&state, &bindings, &actions);
    assert(!mw_input_action_just_pressed(&actions, &previous,
                                         MW_ACTION_UI_ACCEPT));

    state.buttons = MW_INPUT_CIRCLE;
    state.analog_y = 128;
    previous = actions;
    mw_input_resolve(&state, &bindings, &actions);
    assert(mw_input_action_just_pressed(&actions, &previous,
                                        MW_ACTION_UI_CANCEL));
    assert(mw_input_action_value(&actions, MW_ACTION_MOVE_FORWARD) <= 0.5f);

    state.analog_y = 64;
    mw_input_resolve(&state, &bindings, &actions);
    assert(fabsf(mw_input_action_axis(&actions, MW_ACTION_MOVE_FORWARD,
                                      MW_ACTION_MOVE_BACKWARD) - 0.442266f)
           < 0.0001f);
    {
        float forward = 0.2f;
        float strafe = 0.2f;
        mw_input_normalize_movement(&forward, &strafe);
        assert(forward == 0.2f && strafe == 0.2f);
        forward = 1.0f;
        strafe = 1.0f;
        mw_input_normalize_movement(&forward, &strafe);
        assert(fabsf(forward - 0.70710678f) < 0.00001f);
        assert(fabsf(strafe - 0.70710678f) < 0.00001f);
    }
    {
        float forward = 0.2f;
        float strafe = 0.0f;
        int running = 1;
        mw_input_remap_controller_movement(&forward, &strafe, 0.5f, 0,
                                           &running);
        assert(!running && fabsf(forward - 0.4f) < 0.00001f);
        forward = 0.75f;
        strafe = 0.0f;
        mw_input_remap_controller_movement(&forward, &strafe, 0.5f, 0,
                                           &running);
        assert(running && fabsf(forward - 0.75f) < 0.00001f);
        forward = 0.2f;
        strafe = 0.0f;
        mw_input_remap_controller_movement(&forward, &strafe, 0.5f, 1,
                                           &running);
        assert(running && fabsf(forward - 0.2f) < 0.00001f);
    }

    state.buttons = MW_INPUT_SELECT;
    previous = actions;
    mw_input_resolve(&state, &bindings, &actions);
    assert(mw_input_action_just_pressed(&actions, &previous,
                                        MW_ACTION_TOGGLE_HUD));
    return 0;
}
