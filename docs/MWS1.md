# MWS1 Compiled Script Package

`MWS1` stores syntax trees produced from Morrowind `SCPT` source by
`tools/build_scripts.py`. The compiler is adapted from MW3DS's GPL-3.0-or-later
MWScript compiler; attribution and licensing are in
[`tools/vendor/mw3ds_script_README.md`](../tools/vendor/mw3ds_script_README.md).

All integers and offsets are little-endian. Script names and strings are
CP1252, NUL-terminated. String offsets are absolute from the package start.

| Structure | Layout | Size |
| --- | --- | ---: |
| Header | `<4sIIIIIIIIIII`: magic `MWS1`, version `2`, script/local/node/edge/global counts, and script/local/global/node/edge table offsets | 48 |
| Script | `<IIII`: name offset, first local, local count, root node index | 16 |
| Local | `<IB3x`: name offset, declared type (`0` unknown, `1` short, `2` long, `3` float) | 8 |
| Global | `<IfB3x`: name offset, initial value, type (`1` short, `2` long, `3` float) | 12 |
| Node | `<BBHfII`: node kind (`0` null, `1` number, `2` string, `3` list), opcode (reserved), child count, numeric value, string offset, first child-link index | 16 |
| Child link | `<I`: child node index | 4 |

Tables are contiguous in the order shown. The global table contains initial
base ESM `GLOB` values, converted to their declared short/long/float types.
It also contains synthetic `@dialogue/<info-id>/<actor-id>` scripts compiled
from INFO `BNAM` result scripts for speakers present in supplied staged-cell
manifests, plus `@actor/<actor-id>` copies of each staged speaker's base
`SCRI` script. These use the base actor's local names and give each staged
speaker a separate VM instance. The PSP runs selected dialogue result scripts
once and ticks staged actor scripts under fixed instruction budgets. SAV1 v3
persists their local values and active flags. The dialogue runtime binds `Choice`
(up to eight answers), `AddTopic`, `Goodbye`, and `ModDisposition`; learned
topics persist in SAV1 saves, while actor disposition changes remain
transient. Dialogue result scripts for scripted speakers run against the
speaking actor's script instance, so local-variable changes and implicit native
references use that actor's live state. One-shot results use temporary VM
instances and do not replace inactive actor script state. Most MWScript native
commands remain unsupported. `Journal`,
`GetJournalIndex`, and `SetJournalIndex` use the Journal-type DIAL/INFO data
carried in DLG1; quest stages and visible entries are stored when the user
saves. Press Select to view journal entries and Circle to return to the game.
`AddItem`, `RemoveItem`, and `GetItemCount` operate on a bounded inventory and
use the separately converted ITM1 item catalog; press L to view it.
`GetHealth`, `GetMagicka`, `GetFatigue`, `GetLevel`, player attribute and skill
queries, and basic race/class predicates read the selected PLY1 character. The
dialogue `Local` and `NotLocal` conditions resolve declared names against the
speaking actor's `@actor/<id>` instance and see its current VM local values. A
declared local with no started instance reads as zero, matching OpenMW's local
initialization behavior. The
profile, inventory, and MWS1 global values are included in the single SAV1
save slot; SAV1 v21 also stores up to 512 script instances, each with its
instance name and locals. Actor scripts use per-reference instance names
(`<cell>#<reference number>#<actor id>`). Wider world state is not persisted. A new game initializes
`CharGenState` to 1; the base `Main` script starts `Startup`, `VampireCheck`,
and `CharGen`, which positions the player and advances the state to 10.
`GetDistance`
supports the player and actor references staged in the active cell; a missing
or unloaded actor returns Morrowind's 100000-unit sentinel. It uses current
reference positions, while actors remain static in this runtime.
`GetLevel`, `GetFight`, `GetHello`, `GetAlarm`, and `GetFlee` read the staged actor AI settings. `GetDisposition` reads the current NPC disposition from a staged actor
reference, including the speaking actor in a dialogue result; creatures and
unresolved actors return zero. Disposition changes are still transient.
String data follows the child-link table. A list node's children are found through the child-link table; this
preserves the adapted compiler syntax trees without loading the complete package into
PSP memory. `src/components/script/mws1.c` validates the package and reads
scripts, locals, globals, nodes, child links, and strings on demand.
It keeps separate 4 KiB read caches for nodes, child links, locals, globals,
and strings to avoid repeated random seeks on the PSP memory stick. Those caches
hold one 4 KiB window each, and the active scripts' trees are scattered across
the node table, so a single script tick could miss the cache about 66 times
(measured on the host with four running instances). The PSP therefore calls
`mw_mws1_load_image` after opening the package, which copies the whole 3.4 MB
file into RAM at boot. With the image loaded, a tick makes no file reads; the
PPSSPP frame profile's `script_ms` fell from about 26 ms to 0.8 ms per frame.
If the buffer cannot be allocated the cached file path remains in use, and
`boot.log` reports `script_image_result`. `tests/test_mws1_image.c` checks that
every script, local, global, node, child link, and string read from the image
matches the cached reads.
`src/components/script/vm.c` evaluates numeric expressions, conditionals,
loops, local variables, base globals, and StartScript/StopScript lifecycle
operations through a bounded instruction budget. New games start with
`CharGenState` 1; the ESM's `Main` script starts `Startup`, `VampireCheck`, and
`CharGen`, and the PSP ticks those scripts during gameplay. `PositionCell` changes the player transform and can load a converted, staged
interior package by ESM cell name, or a staged exterior grid from the destination
world coordinates; unstaged destinations fail without discarding the current cell.
`DisablePlayerControls`/`EnablePlayerControls` pause and resume movement and
interaction; the jumping pair separately gates jumps. Since the scripted boat
introduction is unfinished, Start skips it and suppresses its control locks so
the staged scene remains playable. Weather, view-control, and
object enable/disable commands still return success without applying those effects; `GetSpell` and `GetPCSleep` report false until spells and rest exist.
The host compiler adds one uniquely named script instance for each staged
speaker with an ESM `SCRI`; the PSP starts and ticks those scripts with the
speaker as their implicit reference. `Say` displays text in the HUD; `SayDone` remains false while that line is
visible; Cross dismisses it, or it completes after its fixed 360-frame display period. Pressing Square
to begin a conversation pulses `OnActivate` for that staged actor on the next
script tick. The pulse and speech timer are transient; `Say` remains a simple HUD line
without the full dialogue window or voice-synchronized subtitle timing. Actor
movement is limited to the implemented AI commands, and combat remains
incomplete.
`MessageBox` opens one bounded script message with up to eight button labels;
Up/Down selects and Circle returns the selected index through `GetButtonPressed`.
Message text substitutes the compiler-supported `%s`, `%d`, `%i`, `%f`, and `%g` placeholders. `GetPCCell` compares a requested cell name with the currently streamed interior
or exterior grid. `Menumode` reflects active dialogue, journal, inventory, save,
message, and character setup screens.
`GetCurrentTime` reads the ESM hour global. The runtime advances Hour/Day/Month/Year by the ESM Timescale at a 1/60-second simulation step and pauses the clock for modal screens; these values persist through the existing script-global save data. `GetSecondsPassed` returns elapsed PSP frame time, capped at 0.2 seconds to bound stalls. `Random` and `ScriptRunning` are connected; other PSP game-world functions still need host
implementations before dependent scripts can run.

Generate and stage the package with:

```sh
python3 tools/build_scripts.py /path/to/Morrowind build/scripts.mws \
  --cell-manifest build/cell-assets/imperial-prison-ship/manifest.json
python3 tools/stage_psp_cells.py /path/to/psp/data \
  --scripts build/scripts.mws \
  build/cell-assets/imperial-prison-ship/manifest.json
```

Run the host-side package-reader check against a locally generated package:

```sh
cc -std=c99 -O2 -Wall -Wextra -Isrc tests/test_mws1_reader.c \
  src/components/script/mws1.c -o /tmp/test_mws1_reader
/tmp/test_mws1_reader build/scripts.mws
cc -std=c99 -O2 -Wall -Wextra -Isrc tests/test_mws1_vm.c \
  src/components/script/mws1.c src/components/script/vm.c \
  -lm -o /tmp/test_mws1_vm
/tmp/test_mws1_vm build/scripts.mws
```
