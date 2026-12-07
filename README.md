# Morrowind for PSP

An early native PSP engine project based on OpenMW, targeting PSP 2000 and 3000. Basic gameplay and data conversion work in PPSSPP. Full game compatibility and the 30–60 FPS target still need validation on real hardware.

[Build and setup](#build-and-development) · [Contributing](CONTRIBUTING.md) · [Current progress](#current-progress) · [License](LICENSE)

## Project goal

Run a legally obtained Morrowind installation on PSP hardware with controller support and OpenMW-compatible game behavior, menus, and mod loading. The PSP runtime still contains prototype gameplay and UI, and current support covers a subset of the game. The performance target is 30–60 FPS at 480×272 within the PSP 2000/3000's 64 MB of RAM.

See the [OpenMW port baseline](docs/OPENMW_PORT_BASELINE.md) for the source and toolchain snapshot, dependency constraints, and acceptance checks.

## OpenMW source reuse

The build uses a local OpenMW 0.53.0 checkout in `Resources/openmw`, pinned to
`2f7c6c034e7de7e652cb287db5704a5c0b7e874a`. It is the first place to look
before writing engine code. The default is to compile or adapt the upstream
implementation, not to rewrite a subsystem from scratch.

- **Compile upstream directly** when the file only needs the upstream data
  types and compatibility shims. Examples already linked into `EBOOT.PBP`:
  the ESM3 record loaders, NIF runtime, RefId/string encoding, ToUTF8, and
  file hashing. Add new portable upstream `.cpp` files to `OPENMW_OBJECTS` in
  the `Makefile` instead of copying their logic.
- **Extract and adapt** when the upstream file depends on OGRE, MyGUI, SDL,
  Boost, Bullet, or Lua. Copy the formula, constants, and branch order
  verbatim into a portable module, keep the upstream path and revision in a
  comment, and add host tests. Examples:
  `mwmechanics/spellutil.cpp` -> `src/components/magic/spell.c`,
  `mwmechanics/security.cpp` -> `src/components/items/security.c`,
  `mwgui/hud.cpp` -> `src/components/ui/cell_name.c`, and
  `openmw_hud.layout` -> `src/components/ui/hud_boxes.c`.
- **PSP-specific changes** are limited to the GE renderer, controller input,
  PSP file/heap handling, HUD drawing, and platform services. These must call
  the portable OpenMW-derived modules rather than duplicate game rules.

The full checklist, current inventory, and next reuse candidates are in
[docs/OPENMW_REUSE.md](docs/OPENMW_REUSE.md). Do not use another port (such as
MW3DS) as the behavior authority; OpenMW is the reference.

## Current progress

Percentages below are rough engineering estimates of completion toward a behavior-compatible OpenMW port, not code coverage or verified feature parity. A subsystem counts as complete only after behavior has been compared with OpenMW and the PSP implementation has been exercised on real hardware. Overall estimate: **about 7%**. EBOOT boot, character creation, the Spells screen, and a self-cast were exercised in PPSSPP 1.20.4 with a staged retail-data install; a timed-effect update that could kill the uninitialized player during character creation was fixed. Real PSP 2000/3000 validation remains open, and no full-game compatibility or 30 FPS hardware result has been demonstrated.

| Area | Done so far | Missing for OpenMW parity | Status | Estimate |
| --- | --- | --- | --- | ---: |
| PSP build and platform | PSPSDK Makefile, EBOOT target, PSP startup, controller polling behind a platform adapter, GU entry points, configurable OpenMW-ID gameplay actions and PSP UI actions across title, menus, dialogue, and gameplay; analog movement preserves stick magnitude and applies OpenMW's smooth-controller walk/run threshold and ratio; `always_run` preference persists in a versioned settings file | Production runtime integration, OpenMW binding-manager parity and in-game editor, sneak speed effects, robust errors, device validation on PSP 2000 and 3000 | Partial | 17% |
| OpenMW engine port | Pinned OpenMW 0.53.0 ESM3 readers and all 12 NIF parser units compile/link into EBOOT; bounded adapters expose selected record and geometry data; PSP runtime uses upstream CELL/PGRD/LAND readers and action IDs; typed SPEL/ENCH/MGEF/RACE/BSGN loaders link through the same bounded index | Replace prototype architecture subsystem by subsystem; port the original mechanics, world, GUI, renderer and platform behavior; compare against the pinned OpenMW revision and validate on real hardware | Build verified; behavior parity not verified | 5% |
| Game data and mods | Bounded record index; upstream OpenMW ESM3 readers for TES3 headers, CELL references, PGRD, LAND, LTEX, model-bearing object records, a separate typed CREA model lookup, and typed SPEL/ENCH/MGEF/RACE/BSGN records; configured content ordering and bounded CELL overrides; OpenMW's merged MVRF destination persists across later ordinary FRMR updates/deletions, while a later MVRF can change its destination; three-plugin synthetic coverage verifies persistence and target replacement; priority-ordered staged VFS and PTX conversion; VFS-relative asset paths normalize like OpenMW and reject traversal before filesystem access; NRI1 retains static reference identity/model/transform; PSP reconciles instances with merged CELL transforms and resolves moved-in `STAT`, `ACTI`, `DOOR`, `CONT`, `LIGH`, and all item model records through OpenMW's typed readers; spell/enchantment/magic-effect/race/birthsign lookups honor later overrides and deletions | Complete typed record stores, general VFS resolution and mod-aware saves; animation, skinning and broad asset coverage are absent | Matching overrides update placements; removed/moved-out references are hidden; moved-in static model records can resolve through typed readers. Creature model paths can now be read, but native creature presentation and full mod compatibility remain unverified; magic records are readable and feed a bounded self-cast slice; full effect application and the original magic UI are missing | 25% |
| World and cell streaming | Converted interior/exterior samples, cell lookup and nearby door transitions; NRI1 references load staged NIF geometry and reconcile against merged CELL data; moved-in `STAT`, `ACTI`, `DOOR`, `CONT`, `LIGH`, and model-bearing item references resolve via upstream OpenMW ESM readers | Replace fallback package dependency; implement native actor creation, full cell lifecycle and streaming/unload behavior, exterior blending/LOD, and scripted world behavior at scale | Partial; synthetic package path only, no game-data hardware validation | 11% |
| Graphics and textures | PSP mesh renderer; source LAND geometry, generated heightfield normals, colors and tile assignment; OpenMW-style texture lookup through staged PTX; 16-bit BGR565 opaque and RGBA4444 alpha formats with mipmaps, Lanczos resizing, and premultiplied-alpha filtering; bounded NIF geometry, placement transforms and normals; NIF UVs, material diffuse color/alpha, alpha flags, correctly mapped per-axis NIF clamp/repeat state, OpenMW vertex-color mode selection, nested `NiLODNode` range selection, back-to-front sorting of transparent NIF batches by transformed center, traversal ordering for `NoSorter` batches, and explicit rejection of active-controller or skinned NIFs | Match OpenMW materials and lighting, exact transparency-bin behavior, terrain blend/LOD, animated assets, skinning, water, shadows, effects and original GUI; measure memory/frame time and compare rendered scenes | Partial; batch order is by transformed centers, with an instance-order fallback above 32,768 draws; texture conversions are not visually compared against OpenMW; active animation/skinning remains unsupported; terrain lighting/LOD and hardware performance remain unchecked | 12% |
| Physics and movement | Collision grid, basic grounded movement, jumping, swimming and fall damage slices; exterior floor sampling decodes OpenMW LAND heightfields and follows OpenMW's terrain triangle interpolation; changed and moved-in NRI1 static references extract collision triangles with OpenMW NIF rules, apply winning transforms/owner IDs, and append to the runtime grid; PFC collision data now rejects non-finite origins/vertices and clips broad triangles before bucket-index conversion | Replace remaining prototype physics and movement with OpenMW semantics; support moved/replaced placements with older ownerless PFC packages; full actor collision, slopes/water, edge cases, and OpenMW comparison fixtures remain | Partial; native static collision requires NRI1, a loaded PFC grid, owner-tagged PFC v4 data for changed packaged references, supported non-skinned collision geometry, and fits a 29,127-triangle model cache/50,000-triangle append budget | 6% |
| Actors and AI | Static idle actor conversion, basic actor data, pathgrid navigation and limited travel/wander behavior; OpenMW `Creature::load` resolves creature model paths through a separate typed reader; ACT1 actors now apply winning merged CELL transforms and suppress deleted, moved, or object-replaced package entries | Replace static actor conversion with native OpenMW actor creation; animate/skin actors; create newly moved-in actors; full AI packages, combat behavior, schedules, detection, pathfinding and actor lifecycle | Partial; creature lookup and CELL merge have synthetic host checks; actor reconciliation helper is checked, but ACT1 integration and device behavior are not | 3% |
| Gameplay rules | Slices for player stats, inventory/items, combat (OpenMW `getHitChance` including Fortify Attack, Blind, Chameleon/Invisibility, and incapacitated/unaware evasion; `blockMeleeAttack` chance/fatigue wired into player shield blocks; normal-weapon resistance, weapon strength, werewolf silver, and critical-strike damage), crime, dialogue, calendar, rest and saves; activation uses the pitched center view ray and one shared `iMaxActivateDist` range from PLY1; HUD target names use `iMaxInfoDist` separately for indexed doors, actors, pickups, containers, and PFC1 v4 static reference owners; nearest-target selection, NIF triangle fallback for static references, transformed actor mesh focus, collision occlusion, and batched stale-owner filtering after CELL overrides; placed-record `FNAM` lookup follows winning OpenMW plugin overrides and is cached; OpenMW spell/enchantment/potion cost, charge, cast-cost, base and final cast chance, effective school selection and fatigue term are ported; the game menu's Spells screen lists the player's race and birthsign spells/powers resolved through typed RACE/BSGN/SPEL/MGEF records, applies the OpenMW magicka/success/spell-fatigue/skill-gain path from PLY1 v19 GMSTs, executes instant and timed self-range restore/damage health, magicka and fatigue effects, and accepts script `AddSpell`/`RemoveSpell` learned-spell changes | Full mechanics, effects, skills/leveling, magic, quests, interactions, rebuilt collision geometry at moved/replaced placements, readable names for record classes that define them, telekinesis range/eligibility, actor collision-shape parity, OpenMW physics-shape parity and interaction fixtures; birthsign selection exists but birthsign ability side effects, dialogue/merchant spell learning, active handlers beyond timed restore/damage, target/touch casting, area effects, resistance/reflection, power-use persistence and effect visuals are absent | Partial; record-name lookup is fixture-checked, but most generic static records have no display-name field in OpenMW and show object IDs; magic rules, effects, records, birthsign enumeration (13 signs from the retail ESM), and SAV1 v25 fields are host-checked; EBOOT boot, character creation, the Spells screen (Nord + The Ritual: Woad, Thunder Fist, Blessed Word, Blessed Touch, Mara's Gift), and Mara's Gift's RestoreHealth cast were exercised in PPSSPP 1.20.4 with retail data; no hardware run exists | 10% |
| Scripts | Host compilation to MWS1 and a bounded PSP VM subset | Full MWScript semantics, functions, events, object references, save continuity, error behavior and mod-script compatibility | Partial | 3% |
| Original OpenMW/Morrowind UI | Converted original title artwork, all seven OpenMW main-menu button assets, pinned version caption and shadow, HUD bar, thin-border pieces and crosshair; title menu uses OpenMW's integer button placement and fixed-ratio background padding, covered by 480×272 pixel-coordinate checks; health, magicka and fatigue bars use live player stats and fallback colors staged from the OpenMW config chain; cell entry shows OpenMW's five-second HUD cell-name notice; OpenMW-layout weapon/spell boxes show the equipped weapon and selected spell labels; configurable `toggle_hud` action controls the three bars independently of the crosshair | Reproduce the original game UI and interaction flows, inventory, magic, map, journal, dialogue, settings, scaling and controller navigation; match MyGUI skin behavior and verify visually and behaviorally | Options still shows a placeholder; HUD border tiling and the minimap remain incomplete; other in-game screens and visual comparison remain incomplete | 4% |
| Audio | — | Music, sound effects, 3D positioning, streaming, mixing, settings and hardware performance | Not started | 0% |
| Saves and configuration | Ten fixed SAV1 slots; title Load Game selector and in-game slot selection; `save01.sav` remains readable; a bounded subset of player, inventory, journal, script, actor, container and reference state persists; SAV1 v25 persists the selected birthsign and learned spell IDs | Original OpenMW save format and full state coverage, save metadata/thumbnails and naming, mod-aware reference remapping, conflict/error recovery, complete settings/content configuration, and OpenMW-comparable save/reload behavior | Partial; PSP menu/save paths build-checked and SAV1 v25 host round-trips pass, but parity and device behavior are unverified; power-use and active-effect state are not saved | 6% |
| Real-hardware performance | PSP-targeted build configuration; cell-load logs record free memory and largest free block; PPSSPP diagnosis showed the 1.79 MB prison-ship PMS failing with the default newlib heap; a 12 MB PSP heap loads it with about 614 KB free (the earlier 8 MB heap was no longer sufficient after later systems were added), the moved-reference cache build is bounded to 256 CELL versions; the full 1.79 MB prison-ship cell and the 288 KB budget cell each completed cell initialization in 3/3 PPSSPP runs within 45 seconds; moved-in references beyond that scan are not indexed yet; `tools/reduce_pms.py` provides deterministic byte-budget conversion with host conformance tests; frame-profile windows report average/minimum/p95/p99/maximum frame time, interval FPS, 1% low FPS, draw calls, triangles, and renderer wait times | Memory/performance budgets and repeatable 30–60 FPS measurements on retail PSP 2000 and 3000 across representative gameplay; profiling must be collected on-device and its overhead measured | Instrumentation build-checked; target performance is not verified | 0% |

Percentages intentionally stay low: many current systems are narrow slices, and several are wired through one large prototype PSP runtime rather than OpenMW's subsystem architecture. Reassess them as compatibility work is implemented and measured.

## Roadmap

Each milestone is complete only when its acceptance checks pass against the same content and behavior in OpenMW. Do not mark a feature complete because a PSP-specific approximation merely looks similar.

1. **Establish the OpenMW port baseline.** Inventory OpenMW's runtime dependencies, C++/toolchain requirements, memory use, and subsystem boundaries against PSPSDK. Choose the code that can be compiled or adapted, record any PSP-specific replacements, and keep the current prototype available as reference material. Current checkpoint: pinned source/toolchain and dependency boundaries are documented, and EBOOT links a narrow upstream ESM3 slice. Acceptance remains open until the native runtime uses the intended architecture and its behavior is checked on hardware.
2. **Content configuration and data access.** Implement OpenMW-compatible data-directory, master, plugin, archive, and asset load order. Port ESM3/BSA/NIF and related readers as needed, with bounded memory and correct override semantics. Acceptance: comparisons on user-provided data show matching records, references, and resolved assets for base game, expansions, and representative mods. Current checkpoint: files stage separately; MAST dependencies and CELL version ordering are read; FRMR/MVRF identities normalize to file/reference pairs; upstream OpenMW parses each placed CELL reference; the bounded runtime merge retains deletion tombstones and indexes moved references for interaction queries. The host fixture exercises the upstream OpenMW reader on master-indexed FRMR overrides, deletion tombstones, and a three-plugin sequence confirming that a merged MVRF destination persists across ordinary FRMR updates/deletions, while a later MVRF changes its target. ACT1/SAV1 carry the identity pair. `stage_openmw_assets.py` expands supported fallback archives and loose assets in OpenMW priority order, optimizes images to PTX1, and records transformations; synthetic BSA/override/texture staging passes. Terrain, PMS, and static NIF texture paths consume staged VFS PTX files; lookup follows OpenMW's DDS, original-extension, then top-level texture order. `cell.nri` carries bounded static reference IDs, model paths, and transforms, and the PSP cell renderer parses referenced models through the bounded OpenMW NIF wrapper. Matching references take transforms from the merged active CELL; absent instances are hidden. Moved-in statics, activators, doors, containers, lights, and model-bearing item records resolve through OpenMW's typed readers, including the effect/skill/attribute reader closure for alchemy, books, and ingredients. Creature model records now have a separate OpenMW `Creature::load` lookup so they cannot be mistaken for static scene objects; actor presentation is still unported. The wrapper follows initial switch/sequence children, skips hidden nodes and inactive collision switches, and selects supported `NiLODNode` children using their OpenMW distance ranges. Animation, skinning, full runtime VFS coverage, and parity checks remain open; the prototype static-cell package is still a fallback.
3. **Native rendering and optimized assets.** Port the OpenMW scene/rendering behavior that can fit PSP; define conversion only for hardware constraints. Downscale oversized textures with documented filtering, use PSP-supported compact formats (BGR565 for opaque textures and RGBA4444 when alpha is needed), and budget texture/mesh memory. Preserve alpha, UV, wrap, filtering, and material meaning. Current checkpoint: the active exterior terrain mesh comes from OpenMW LAND heights/colors/tile IDs, and the PSP runtime draws bounded static NIF geometry from NRI1 references, applying matching transforms from the merged active CELL. Terrain, PMS, and NIF texture loaders consume staged VFS PTX files, preferring DDS then the source extension and applying OpenMW's top-level texture fallback. The flattened static package remains a fallback; actor geometry is still converted. NIF materials, sorted transparency, terrain lighting/blending/LOD, visual comparison, and hardware performance remain open. Acceptance: reference scenes are visually compared with OpenMW, and conversions report every lossy change; texture quality and memory remain within measured budgets.
4. **World, streaming, and physics.** Implement cell/reference lifecycle, terrain, collision, movement, camera, activation, water, and transitions. Current checkpoint: PFC1 v4 triangles retain placed-reference owner IDs; deleted, moved, replaced, and transform-overridden references suppress stale source collision across queries, with owners collected and filtered in one batch. Changed and moved-in NRI1 statics append collision rebuilt from their winning models and transforms when an owner-tagged PFC grid is available; dynamic actors still lack OpenMW collision shapes. The grid rejects non-finite PFC coordinates and safely clips broad triangles during indexing. HUD name lookup uses owner-tagged hits and indexed interactions. The OpenMW name resolver follows winning plugin overrides, though static records lack `FNAM` and therefore retain their object-ID labels. Acceptance: repeatable scene tests compare position, collision, cell transitions, and interactions with OpenMW, including boundaries and failure cases.
5. **Actors, AI, and animation.** Implement animated NPCs/creatures, equipment appearance, AI packages, detection, combat, pathfinding, and lifecycle. Current checkpoint: legacy ACT1 package instances retain reference identity and accept the winning transform from the OpenMW merged CELL list; removed, moved-out, or object-replaced package entries are skipped. The package still supplies static idle geometry, and actors moved into the cell after baking are not instantiated. Acceptance: scripted comparison scenarios match OpenMW outcomes and visible animation states.
6. **Gameplay and scripting.** Complete player progression, items, inventory, combat, magic, crime, dialogue, quests, services, time/rest, and MWScript behavior. Acceptance: record/script fixtures and focused gameplay scenarios produce matching results; mods relying on supported APIs run without undocumented substitutions. Current checkpoint: spell, enchantment, and potion costs; enchantment charge and cast cost; base/final spell success chance; effective magic school selection; and the shared fatigue term follow OpenMW 0.53.0 `spellutil.cpp` and `creaturestats.cpp`. Typed SPEL/ENCH/MGEF/RACE lookups use the pinned loaders and honor later overrides/deletions. The game menu's Spells screen resolves the player's race powers, checks power reuse and magicka, rolls OpenMW success, applies self-range instant restore/damage stats and trains the effective school. Host fixtures cover the formulas, effects, and a synthetic three-plugin record merge. Birthsign selection, learned spells, SAV1 v25 spellbook persistence, and timed restore/damage effects are implemented. Birthsign ability side effects, target/touch/area casting, resistance/reflection, power-use persistence, and effect visuals remain unimplemented. The Spells screen and Mara's Gift RestoreHealth cast were verified in PPSSPP with retail data.
7. **Original interface, input, and audio.** Replace the provisional UI with the original Morrowind/OpenMW interface flows, map PSP buttons/analog controls consistently, and port audio. Current checkpoint: the interaction HUD uses PLY1 `iMaxInfoDist` to gate names separately from `iMaxActivateDist`; owner-tagged references attempt winning OpenMW `FNAM` lookup and cache the result, while indexed interactions use their staged display names. Static records do not define `FNAM`, so they continue to show object IDs. All original interface screens and full UI parity remain missing. Acceptance: screen-by-screen visual review and interaction tests against OpenMW, including menus, inventory, journal, map, dialogue, settings, and save/load.
8. **Persistence and mod compatibility.** Complete saves, settings, content selection, and plugin-dependent state. Acceptance: save/reload and mod enable/order scenarios preserve state and resolve content as OpenMW does.
9. **Hardware validation and optimization.** Measure frame time, memory, storage reads, and loading stalls on retail PSP 2000 and 3000. Optimize conversion, caching, batching, culling, and streaming without changing game behavior. The native NIF path sorts transparent instances far-to-near by camera-space depth; it still needs per-drawable sorting and comparison with OpenMW. Acceptance: sustained 30 FPS minimum and up to 60 FPS in the agreed representative scene suite, with no crashes or data corruption over extended play sessions. If hardware cannot meet the target, document measured limits and the remaining gap.

## Repository map

- `Resources/openmw/` — local checkout of OpenMW 0.53.0 at the pinned revision; read-only build input and the primary reuse/reference tree.
- `src/platform/psp/` — PSP entry point, input, and graphics/platform integration.
- `src/components/` — portable modules and OpenMW-derived rules for ESM3, input state, physics, player, items, combat, magic, dialogue, scripts, saves, world time, and UI.
- `tools/` — OpenMW config/content and asset staging, PSP texture conversion, and host-side cell/actor conversion still used for fallback and actor packages; replacing those runtime asset dependencies is part of the port.
- `docs/` — package format notes, OpenMW behavior tracking, and the reuse policy in `docs/OPENMW_REUSE.md`.
- `tests/` — host-side tests for portable components, OpenMW-derived rules, and converters.

Keep original game files, converted game data, and built packages out of Git. Use a legally obtained Morrowind installation as converter input. PSP-specific code belongs in `src/platform/psp/`; portable engine logic belongs in components. Preserve license notices when adapting upstream code.

## Build and development

### Build the PSP executable

Install PSPSDK with a C++20-capable PSP toolchain. From this repository's root, clone OpenMW into `Resources/openmw` and check out the required revision.

```sh
git clone https://github.com/OpenMW/openmw.git Resources/openmw
git -C Resources/openmw checkout --detach 2f7c6c034e7de7e652cb287db5704a5c0b7e874a
make
```

If you already have the pinned checkout elsewhere, use `make OPENMW_SOURCE=/path/to/openmw`. The Makefile locates `psp-config` on `PATH` or under `/opt/pspdev/bin`; set `PSPDEV`/`PSPSDK` and include `$PSPDEV/bin` in `PATH` for a custom installation. `make clean` removes generated build files without requiring the OpenMW checkout. A generic host compiler cannot build the PSP executable.

### Point the tools at your Morrowind install

Keep your Morrowind installation outside this repository. Replace the example path with the directory that contains `Data Files`, and verify that the inspector can read `Morrowind.esm`.

```sh
MORROWIND_DIR="/path/to/Morrowind"
python3 tools/inspect_esm.py "$MORROWIND_DIR" --json
```

For staging, set the path in the `data=` entry of the local `openmw.cfg` you pass to the tools. You can use your existing OpenMW configuration or start with a local config outside the repository. For the base game, use these entries and replace the example path.

```ini
data="/path/to/Morrowind/Data Files"
fallback-archive=Morrowind.bsa
content=Morrowind.esm
```

Create a local Python environment for the conversion tools.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
```

### Stage game data locally

Inspect the configured OpenMW data directories, plugin order, and fallback archives with:

```sh
python3 tools/openmw_config.py /path/to/openmw.cfg \
  --token '?userdata?=/path/to/openmw-userdata' \
  --token '?userconfig?=/path/to/openmw-config'
```

The config inspector follows referenced config directories and reports missing files. Supply the token options for any tokens your configuration uses. The base-game example uses an absolute path and needs no token options. Staging preserves the configured plugin order, and the PSP runtime consumes its bounded content list for indexed lookups. Interaction lookup merges CELL references and tombstones; static world packages still select the latest whole CELL record and do not consume the merged reference view.

Stage the configured `.esm`/`.esp` files individually, with an index for each and their OpenMW load order recorded in the manifest:

```sh
python3 tools/stage_openmw_content.py /path/to/openmw.cfg build/psp-data \
  --token '?userdata?=/path/to/openmw-userdata' \
  --token '?userconfig?=/path/to/openmw-config' \
  --encoding win1252
```

Content staging also writes `hud-colors.bin` from the effective OpenMW fallback
map. The PSP HUD uses those values for its health, magicka, and fatigue tints.

Pass the same `--encoding` value selected for OpenMW (`win1250`, `win1251`, or `win1252`). The staged MCL2 version 3 list carries that code page into the PSP OpenMW reader; older version 2 lists default to `win1252`.

Expand configured fallback BSAs and loose data directories into a PSP-readable VFS tree, applying later-source overrides and converting source images to mipmapped BGR565/RGBA4444 PTX1 files:

```sh
python3 tools/stage_openmw_assets.py /path/to/openmw.cfg build/psp-data \
  --token '?userdata?=/path/to/openmw-userdata' \
  --token '?userconfig?=/path/to/openmw-config' \
  --encoding cp1252
```

The output is `build/psp-data/vfs/` with an `openmw-assets.json` conversion and source-order report. VFS paths use OpenMW's lowercase ASCII normalization. Texture files retain their original extension before `.ptx` (for example `stone.dds.ptx`) so source formats do not collide. The host staging step currently handles Morrowind's uncompressed BSA version 0x100 and errors on unsupported versions. The PSP terrain, PMS, and NIF texture lookups consume staged VFS PTX files. Run this asset staging alongside `stage_psp_cells.py`, which stages each cell's NRI1 references; NIF geometry requires matching model assets in the same VFS tree.

Staging validates that each TES3 master exists earlier in the configured load order and records the dependency list in the JSON manifest. The MCL2 runtime list carries both staged paths and original plugin filenames; PSP validates each TES3 `MAST` dependency against earlier entries before accepting the list. It opens indexed content files in configured order, parses placed references with OpenMW, retains CELL reference deletion tombstones while merging overrides, indexes exterior MVRF placements, and selects the latest matching interior/exterior PGRD record through OpenMW's parser for the active cell. PGRD, LAND, and LTEX lookups read and cache record metadata in load order. Selected graphs use OpenMW `Pathgrid::load`; selected LAND heights, colors, and tile IDs come from `Land::load` and `loadLandRecordData`, and LTEX paths resolve through the owning plugin's index and later overrides. The active exterior terrain mesh uses this OpenMW data and its PTX-converted textures. Runtime terrain lookup follows OpenMW's `textures/` then `bookart/` directory correction and top-level `textures/` filename fallback against staged PTX files. Static object and actor packages still come from converted assets. Archive-backed VFS, source-extension fallback, typed record stores, and full moved-reference world integration remain incomplete. A PGR1 package remains the pathgrid fallback when no matching PGRD record exists.

When `openmw-content.json` is present in the PSP output directory, `tools/stage_psp_cells.py` checks each cell bake's recorded `content_load_order` against the runtime content order before copying assets. Rebuild any mismatched cell packages with the same order. Do not pass `--esm` in this mode; the runtime uses the staged MCL2 source list.

See the focused `docs/*.md` package notes for converter and prototype format details. Run `bash tests/check_actor_refs.sh` to verify ACT1/CELL reference reconciliation and `bash tests/check_placed_model.sh` for the upstream OpenMW ESM readers. Both use synthetic data.

### Test with PPSSPP

Set `PPSSPP_EXECUTABLE` to the absolute path of your PPSSPP executable or Linux AppImage. For AI-assisted testing, export it in the shell that starts the agent, or give the agent the path directly if the session is already running. A Linux AppImage needs execute permission.

```sh
export PPSSPP_EXECUTABLE="/path/to/PPSSPP.AppImage"
```

In the example below, set `PPSSPP_MEMSTICK` to the Memory Stick folder configured in your PPSSPP instance. Use a test Memory Stick folder and copy the built EBOOT and staged data into the game's expected paths.

```sh
PPSSPP_MEMSTICK="/path/to/ppsspp/memstick"
PSP_GAME_DIR="$PPSSPP_MEMSTICK/PSP/GAME/MorrowindPSP"
mkdir -p "$PSP_GAME_DIR/data"
cp EBOOT.PBP "$PSP_GAME_DIR/"
cp -R build/psp-data/. "$PSP_GAME_DIR/data/"
"$PPSSPP_EXECUTABLE" "$PSP_GAME_DIR/EBOOT.PBP"
```

On the default X11/XWayland display (`:0`), `python3 tools/ppsspp_input.py windows` lists windows and `python3 tools/ppsspp_input.py press "Morrowind PSP" space` sends Start with the default keyboard mapping. Report the emulator version when sharing results. Retail PSP compatibility and performance require hardware checks.

## Licensing and references

OpenMW is the engine and behavior reference. The PSP executable currently compiles selected OpenMW 0.53.0 ESM3, ESM RefId, UTF-8 conversion, file hashing, and all 12 `components/nif` parser translation units from the pinned checkout, plus the PSP-facing NIF wrapper; applicable upstream GPL-3.0 notices apply. The checkout is a build input and is not vendored in this repository. Preserve upstream notices and provide the corresponding source when distributing binaries. Other prototype files may retain provenance notices for earlier adaptations; they do not define the target architecture. See the [OpenMW source](https://github.com/OpenMW/openmw) and the [port baseline](docs/OPENMW_PORT_BASELINE.md).
