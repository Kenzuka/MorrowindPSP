#include "components/input/bindings.h"

#include <math.h>
#include <string.h>

void mw_input_bindings_clear(mw_input_binding_map *map, float dead_zone)
{
    if (map == NULL) return;
    memset(map, 0, sizeof(*map));
    map->dead_zone = dead_zone < 0.0f ? 0.0f :
                     (dead_zone > 0.95f ? 0.95f : dead_zone);
}

static int add_binding(mw_input_binding_map *map, int action, int source,
                       int direction, uint32_t button)
{
    mw_input_binding *binding;

    if (map == NULL || action < 0 || action >= MW_ACTION_LAST
        || map->count >= MW_INPUT_MAX_BINDINGS) {
        return 0;
    }
    if (source != MW_INPUT_BIND_BUTTON
        && source != MW_INPUT_BIND_ANALOG_X
        && source != MW_INPUT_BIND_ANALOG_Y) {
        return 0;
    }
    if (source == MW_INPUT_BIND_BUTTON && button == 0) return 0;
    if (source != MW_INPUT_BIND_BUTTON
        && direction != -1 && direction != 0 && direction != 1) {
        return 0;
    }

    binding = &map->entries[map->count++];
    binding->action = (uint8_t)action;
    binding->source = (uint8_t)source;
    binding->direction = (int8_t)direction;
    binding->button = button;
    return 1;
}

int mw_input_bind_button(mw_input_binding_map *map, int action, uint32_t button)
{
    return add_binding(map, action, MW_INPUT_BIND_BUTTON, 0, button);
}

int mw_input_bind_axis(mw_input_binding_map *map, int action, int source,
                       int direction)
{
    return add_binding(map, action, source, direction, 0);
}

static float read_axis(const mw_input_state *state, int source)
{
    unsigned char raw = source == MW_INPUT_BIND_ANALOG_X
        ? state->analog_x : state->analog_y;
    return ((float)raw - 127.5f) / 127.5f;
}

static float apply_dead_zone(float value, float dead_zone)
{
    float magnitude = fabsf(value);
    if (magnitude <= dead_zone) return 0.0f;
    magnitude = (magnitude - dead_zone) / (1.0f - dead_zone);
    return value < 0.0f ? -magnitude : magnitude;
}

void mw_input_resolve(const mw_input_state *state,
                      const mw_input_binding_map *map,
                      mw_input_actions *actions)
{
    uint32_t i;

    if (actions == NULL) return;
    memset(actions, 0, sizeof(*actions));
    if (state == NULL || map == NULL) return;

    for (i = 0; i < map->count && i < MW_INPUT_MAX_BINDINGS; ++i) {
        const mw_input_binding *binding = &map->entries[i];
        float value;

        if (binding->action >= MW_ACTION_LAST) continue;
        if (binding->source == MW_INPUT_BIND_BUTTON) {
            value = (state->buttons & binding->button) != 0 ? 1.0f : 0.0f;
        } else {
            float axis = apply_dead_zone(read_axis(state, binding->source),
                                         map->dead_zone);
            if (binding->direction > 0)
                value = axis > 0.0f ? 0.5f + axis * 0.5f : 0.5f;
            else if (binding->direction < 0)
                value = axis < 0.0f ? 0.5f - axis * 0.5f : 0.5f;
            else
                value = 0.5f + axis * 0.5f;
        }
        if (value > actions->value[binding->action])
            actions->value[binding->action] = value;
    }
}

float mw_input_action_value(const mw_input_actions *actions, int action)
{
    if (actions == NULL || action < 0 || action >= MW_ACTION_LAST) return 0.0f;
    return actions->value[action];
}

int mw_input_action_is_active(const mw_input_actions *actions, int action)
{
    return mw_input_action_value(actions, action) > 0.5f;
}

static float directional_action_magnitude(float value)
{
    if (!isfinite(value) || value <= 0.5f) return 0.0f;
    value = (value - 0.5f) * 2.0f;
    return value > 1.0f ? 1.0f : value;
}

float mw_input_action_axis(const mw_input_actions *actions,
                           int positive_action, int negative_action)
{
    float positive = directional_action_magnitude(
        mw_input_action_value(actions, positive_action));
    float negative = directional_action_magnitude(
        mw_input_action_value(actions, negative_action));
    return positive - negative;
}

void mw_input_normalize_movement(float *forward, float *strafe)
{
    float magnitude_squared;
    float scale;
    if (forward == NULL || strafe == NULL) return;
    if (!isfinite(*forward) || !isfinite(*strafe)) {
        *forward = 0.0f;
        *strafe = 0.0f;
        return;
    }
    magnitude_squared = *forward * *forward + *strafe * *strafe;
    if (magnitude_squared <= 1.0f) return;
    scale = 1.0f / sqrtf(magnitude_squared);
    *forward *= scale;
    *strafe *= scale;
}

int mw_input_action_has_axis_binding(const mw_input_binding_map *map,
                                     int action)
{
    if (map == NULL || action < 0 || action >= MW_ACTION_LAST) return 0;
    for (uint32_t i = 0; i < map->count && i < MW_INPUT_MAX_BINDINGS; ++i)
        if (map->entries[i].action == action
            && map->entries[i].source != MW_INPUT_BIND_BUTTON)
            return 1;
    return 0;
}

void mw_input_remap_controller_movement(float *forward, float *strafe,
                                        float walk_run_ratio,
                                        int always_run, int *running)
{
    float input_speed;
    float run_speed_ratio;
    if (forward == NULL || strafe == NULL || running == NULL) return;
    mw_input_normalize_movement(forward, strafe);
    if (!isfinite(walk_run_ratio) || walk_run_ratio < 0.0f
        || walk_run_ratio > 1.0f) walk_run_ratio = 1.0f;
    if (always_run) {
        *running = 1;
        return;
    }
    input_speed = sqrtf(*forward * *forward + *strafe * *strafe);
    if (input_speed <= 0.0f) {
        *running = 0;
    } else if (input_speed < 0.5f) {
        *forward *= 2.0f;
        *strafe *= 2.0f;
        *running = 0;
    } else {
        run_speed_ratio = 2.0f * (input_speed - 0.5f)
            * (1.0f - walk_run_ratio) + walk_run_ratio;
        if (run_speed_ratio > 1.0f) run_speed_ratio = 1.0f;
        *forward *= run_speed_ratio / input_speed;
        *strafe *= run_speed_ratio / input_speed;
        *running = 1;
    }
}

int mw_input_action_just_pressed(const mw_input_actions *current,
                                 const mw_input_actions *previous,
                                 int action)
{
    return mw_input_action_is_active(current, action)
        && !mw_input_action_is_active(previous, action);
}
