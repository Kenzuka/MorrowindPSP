#include "platform/psp/input_psp.h"

#include <pspctrl.h>

#include <stdio.h>
#include <string.h>

#define INPUT_CONFIG_LINE_SIZE 160

static const char *const action_names[MW_ACTION_LAST] = {
    [MW_ACTION_GAME_MENU] = "game_menu",
    [MW_ACTION_SCREENSHOT] = "screenshot",
    [MW_ACTION_INVENTORY] = "inventory",
    [MW_ACTION_CONSOLE] = "console",
    [MW_ACTION_MOVE_LEFT] = "move_left",
    [MW_ACTION_MOVE_RIGHT] = "move_right",
    [MW_ACTION_MOVE_FORWARD] = "move_forward",
    [MW_ACTION_MOVE_BACKWARD] = "move_backward",
    [MW_ACTION_ACTIVATE] = "activate",
    [MW_ACTION_USE] = "use",
    [MW_ACTION_JUMP] = "jump",
    [MW_ACTION_AUTO_MOVE] = "auto_move",
    [MW_ACTION_REST] = "rest",
    [MW_ACTION_JOURNAL] = "journal",
    [MW_ACTION_RUN] = "run",
    [MW_ACTION_CYCLE_SPELL_LEFT] = "cycle_spell_left",
    [MW_ACTION_CYCLE_SPELL_RIGHT] = "cycle_spell_right",
    [MW_ACTION_CYCLE_WEAPON_LEFT] = "cycle_weapon_left",
    [MW_ACTION_CYCLE_WEAPON_RIGHT] = "cycle_weapon_right",
    [MW_ACTION_ALWAYS_RUN] = "always_run",
    [MW_ACTION_SNEAK] = "sneak",
    [MW_ACTION_QUICK_SAVE] = "quick_save",
    [MW_ACTION_QUICK_LOAD] = "quick_load",
    [MW_ACTION_QUICK_MENU] = "quick_menu",
    [MW_ACTION_TOGGLE_WEAPON] = "toggle_weapon",
    [MW_ACTION_TOGGLE_SPELL] = "toggle_spell",
    [MW_ACTION_TOGGLE_POV] = "toggle_pov",
    [MW_ACTION_QUICK_KEY_1] = "quick_key_1",
    [MW_ACTION_QUICK_KEY_2] = "quick_key_2",
    [MW_ACTION_QUICK_KEY_3] = "quick_key_3",
    [MW_ACTION_QUICK_KEY_4] = "quick_key_4",
    [MW_ACTION_QUICK_KEY_5] = "quick_key_5",
    [MW_ACTION_QUICK_KEY_6] = "quick_key_6",
    [MW_ACTION_QUICK_KEY_7] = "quick_key_7",
    [MW_ACTION_QUICK_KEY_8] = "quick_key_8",
    [MW_ACTION_QUICK_KEY_9] = "quick_key_9",
    [MW_ACTION_QUICK_KEY_10] = "quick_key_10",
    [MW_ACTION_QUICK_KEYS_MENU] = "quick_keys_menu",
    [MW_ACTION_TOGGLE_HUD] = "toggle_hud",
    [MW_ACTION_TOGGLE_DEBUG] = "toggle_debug",
    [MW_ACTION_LOOK_UP_DOWN] = "look_up_down",
    [MW_ACTION_LOOK_LEFT_RIGHT] = "look_left_right",
    [MW_ACTION_MOVE_FORWARD_BACKWARD] = "move_forward_backward",
    [MW_ACTION_MOVE_LEFT_RIGHT] = "move_left_right",
    [MW_ACTION_ZOOM_IN] = "zoom_in",
    [MW_ACTION_ZOOM_OUT] = "zoom_out",
    [MW_ACTION_TOGGLE_POSTPROCESSOR_HUD] = "toggle_postprocessor_hud",
    [MW_ACTION_UI_ACCEPT] = "ui_accept",
    [MW_ACTION_UI_CANCEL] = "ui_cancel",
    [MW_ACTION_UI_PRIMARY] = "ui_primary",
    [MW_ACTION_UI_SECONDARY] = "ui_secondary",
    [MW_ACTION_UI_MENU] = "ui_menu"
};

static int find_action(const char *name)
{
    int action;
    for (action = 0; action < MW_ACTION_LAST; ++action)
        if (action_names[action] != NULL
            && strcmp(action_names[action], name) == 0)
            return action;
    return -1;
}

static uint32_t find_button(const char *name)
{
    static const struct {
        const char *name;
        uint32_t value;
    } buttons[] = {
        { "up", MW_INPUT_UP }, { "down", MW_INPUT_DOWN },
        { "left", MW_INPUT_LEFT }, { "right", MW_INPUT_RIGHT },
        { "cross", MW_INPUT_CROSS }, { "circle", MW_INPUT_CIRCLE },
        { "square", MW_INPUT_SQUARE }, { "triangle", MW_INPUT_TRIANGLE },
        { "ltrigger", MW_INPUT_LTRIGGER }, { "rtrigger", MW_INPUT_RTRIGGER },
        { "start", MW_INPUT_START }, { "select", MW_INPUT_SELECT }
    };
    unsigned int i;
    for (i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i)
        if (strcmp(buttons[i].name, name) == 0) return buttons[i].value;
    return 0;
}

static void remove_action_bindings(mw_input_binding_map *map, int action)
{
    uint32_t read_index;
    uint32_t write_index = 0;
    for (read_index = 0; read_index < map->count; ++read_index) {
        if (map->entries[read_index].action == action) continue;
        if (write_index != read_index)
            map->entries[write_index] = map->entries[read_index];
        write_index++;
    }
    map->count = write_index;
}

static int parse_binding_line(char *line, mw_input_binding_map *map,
                              unsigned char replaced[MW_ACTION_LAST])
{
    char command[16], action_name[48], control[24], direction[24], extra[2];
    int fields;
    int action;
    uint32_t button;
    int source;
    int axis_direction = 0;

    fields = sscanf(line, "%15s %47s %23s %23s %1s", command, action_name,
                    control, direction, extra);
    if (fields == EOF || fields == 0) return 1;
    action = find_action(action_name);
    if (action < 0) return 0;

    if (strcmp(command, "unbind") == 0) {
        if (fields != 2) return 0;
        if (!replaced[action]) {
            remove_action_bindings(map, action);
            replaced[action] = 1;
        }
        return 1;
    }
    if (strcmp(command, "bind") != 0 || (fields != 3 && fields != 4))
        return 0;

    button = find_button(control);
    if (button != 0) {
        if (fields != 3) return 0;
    } else {
        if (strcmp(control, "axis_x") == 0)
            source = MW_INPUT_BIND_ANALOG_X;
        else if (strcmp(control, "axis_y") == 0)
            source = MW_INPUT_BIND_ANALOG_Y;
        else
            return 0;
        if (fields == 4) {
            if (strcmp(direction, "positive") == 0) axis_direction = 1;
            else if (strcmp(direction, "negative") == 0) axis_direction = -1;
            else if (strcmp(direction, "both") != 0) return 0;
        }
        if (!replaced[action]) {
            remove_action_bindings(map, action);
            replaced[action] = 1;
        }
        return mw_input_bind_axis(map, action, source, axis_direction);
    }
    if (!replaced[action]) {
        remove_action_bindings(map, action);
        replaced[action] = 1;
    }
    return mw_input_bind_button(map, action, button);
}

void mwpsp_input_init(void)
{
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
}

void mwpsp_input_read(mw_input_state *state)
{
    SceCtrlData pad;

    if (state == NULL) {
        return;
    }

    memset(&pad, 0, sizeof(pad));
    sceCtrlReadBufferPositive(&pad, 1);

    state->buttons = 0;
    if (pad.Buttons & PSP_CTRL_UP) state->buttons |= MW_INPUT_UP;
    if (pad.Buttons & PSP_CTRL_DOWN) state->buttons |= MW_INPUT_DOWN;
    if (pad.Buttons & PSP_CTRL_LEFT) state->buttons |= MW_INPUT_LEFT;
    if (pad.Buttons & PSP_CTRL_RIGHT) state->buttons |= MW_INPUT_RIGHT;
    if (pad.Buttons & PSP_CTRL_CROSS) state->buttons |= MW_INPUT_CROSS;
    if (pad.Buttons & PSP_CTRL_CIRCLE) state->buttons |= MW_INPUT_CIRCLE;
    if (pad.Buttons & PSP_CTRL_SQUARE) state->buttons |= MW_INPUT_SQUARE;
    if (pad.Buttons & PSP_CTRL_TRIANGLE) state->buttons |= MW_INPUT_TRIANGLE;
    if (pad.Buttons & PSP_CTRL_LTRIGGER) state->buttons |= MW_INPUT_LTRIGGER;
    if (pad.Buttons & PSP_CTRL_RTRIGGER) state->buttons |= MW_INPUT_RTRIGGER;
    if (pad.Buttons & PSP_CTRL_START) state->buttons |= MW_INPUT_START;
    if (pad.Buttons & PSP_CTRL_SELECT) state->buttons |= MW_INPUT_SELECT;
    state->analog_x = pad.Lx;
    state->analog_y = pad.Ly;
}

void mwpsp_input_default_bindings(mw_input_binding_map *map)
{
    mw_input_bindings_clear(map, 0.1f);
    mw_input_bind_button(map, MW_ACTION_GAME_MENU, MW_INPUT_START);
    mw_input_bind_button(map, MW_ACTION_INVENTORY, MW_INPUT_LTRIGGER);
    mw_input_bind_button(map, MW_ACTION_JOURNAL, MW_INPUT_SELECT);
    mw_input_bind_button(map, MW_ACTION_ACTIVATE, MW_INPUT_CIRCLE);
    mw_input_bind_button(map, MW_ACTION_USE, MW_INPUT_CROSS);
    mw_input_bind_button(map, MW_ACTION_JUMP, MW_INPUT_CROSS);
    mw_input_bind_button(map, MW_ACTION_TOGGLE_WEAPON, MW_INPUT_SQUARE);
    mw_input_bind_button(map, MW_ACTION_RUN, MW_INPUT_TRIANGLE);
    mw_input_bind_button(map, MW_ACTION_MOVE_FORWARD, MW_INPUT_UP);
    mw_input_bind_button(map, MW_ACTION_MOVE_BACKWARD, MW_INPUT_DOWN);
    mw_input_bind_button(map, MW_ACTION_MOVE_LEFT, MW_INPUT_LEFT);
    mw_input_bind_button(map, MW_ACTION_MOVE_RIGHT, MW_INPUT_RIGHT);
    mw_input_bind_button(map, MW_ACTION_UI_ACCEPT, MW_INPUT_CROSS);
    mw_input_bind_button(map, MW_ACTION_UI_CANCEL, MW_INPUT_CIRCLE);
    mw_input_bind_button(map, MW_ACTION_UI_PRIMARY, MW_INPUT_SQUARE);
    mw_input_bind_button(map, MW_ACTION_UI_SECONDARY, MW_INPUT_TRIANGLE);
    mw_input_bind_button(map, MW_ACTION_UI_MENU, MW_INPUT_RTRIGGER);
    mw_input_bind_axis(map, MW_ACTION_LOOK_LEFT_RIGHT,
                       MW_INPUT_BIND_ANALOG_X, 0);
    mw_input_bind_axis(map, MW_ACTION_LOOK_UP_DOWN,
                       MW_INPUT_BIND_ANALOG_Y, 0);
}

int mwpsp_input_load_bindings(mw_input_binding_map *map,
                              const char *config_path)
{
    mw_input_binding_map candidate;
    unsigned char replaced[MW_ACTION_LAST] = {0};
    char line[INPUT_CONFIG_LINE_SIZE];
    FILE *file;
    int valid = 1;

    if (map == NULL || config_path == NULL) return -1;
    mwpsp_input_default_bindings(&candidate);
    file = fopen(config_path, "r");
    if (file == NULL) return 0;
    while (fgets(line, sizeof(line), file) != NULL) {
        char *comment = strchr(line, '#');
        size_t length;
        if (comment != NULL) *comment = '\0';
        length = strlen(line);
        if (length != 0 && line[length - 1] != '\n' && !feof(file)) {
            valid = 0;
            break;
        }
        if (!parse_binding_line(line, &candidate, replaced)) {
            valid = 0;
            break;
        }
    }
    if (ferror(file)) valid = 0;
    fclose(file);
    if (!valid) return -1;
    *map = candidate;
    return 1;
}
