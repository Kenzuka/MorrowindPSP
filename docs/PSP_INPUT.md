# PSP Input Bindings

At startup the PSP reads
`ms0:/PSP/GAME/MorrowindPSP/data/input.cfg`. If the file is absent, compiled
PSP defaults remain active. The file modifies actions handled by the portable
OpenMW action-ID resolver. Title, save, character creation, inventory,
container, journal, level-up, script-message, and death-screen navigation all
use this resolver. The five `ui_*` actions below are PSP UI adaptation actions;
game actions continue to use OpenMW's pinned action IDs.

`config/psp-input.cfg.example` is a copyable default profile.

Each non-comment line has one of these forms:

```text
bind ACTION BUTTON
bind ACTION AXIS [positive|negative|both]
unbind ACTION
```

The first directive for an action replaces its compiled bindings. Further
`bind` lines for that action add alternatives. `unbind` removes the action's
compiled bindings. Button names are `up`, `down`, `left`, `right`, `cross`,
`circle`, `square`, `triangle`, `ltrigger`, `rtrigger`, `start`, and `select`.
Axes are `axis_x` and `axis_y`; `both` is the default direction. Lines may
include `#` comments. Invalid or overlong configuration leaves the compiled
defaults in effect.

Example:

```text
# Move with the left analog stick and use Circle to jump.
bind move_forward axis_y negative
bind move_backward axis_y positive
bind move_left axis_x negative
bind move_right axis_x positive
bind jump circle
```

Directional movement actions retain analog axis magnitude after the configured
dead zone, while button bindings remain full strength. Combined forward/strafe
input is capped at unit length without scaling down partial stick input. The
default digital profile therefore retains full-speed button movement, while
custom axis bindings can move proportionally to stick deflection. The PSP also
applies OpenMW's smooth-controller threshold to axis movement: low deflections
map to walking and higher deflections interpolate into running by the walk/run
speed ratio. Swimming, airborne movement, and sneak input select running as in
OpenMW. The `always_run` trigger toggles the PSP runtime's run preference for
the current session and stores it in
`ms0:/PSP/GAME/MorrowindPSP/data/settings.cfg`. The versioned settings file is
replaced through a temporary file to protect the previous value from a partial
write.

Supported game action names match the portable identifiers derived from OpenMW's
`apps/openmw/mwinput/actions.hpp`, including `game_menu`, `inventory`,
`journal`, `activate`, `use`, `jump`, `run`, `always_run`, `look_up_down`, and
`look_left_right`, and `toggle_hud` (which toggles the health, magicka, and
fatigue bars). PSP UI actions are `ui_accept`, `ui_cancel`, `ui_primary`,
`ui_secondary`, and `ui_menu`. A configured action affects every PSP code path
using that action. This file is a PSP profile, not yet OpenMW's full binding
manager or in-game binding editor.
