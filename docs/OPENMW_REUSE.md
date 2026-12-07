# OpenMW reuse policy

OpenMW `0.53.0`, revision `2f7c6c034e7de7e652cb287db5704a5c0b7e874a`, is the
behavior authority. The default is to reuse upstream code, not to rewrite a
subsystem from memory. A PSP-specific layer is added only where the upstream
implementation depends on a desktop library or an allocation model the PSP
cannot provide.

## Three tiers

### 1. Compile upstream directly

Use this when the source only needs the upstream ESM/NIF data types and the
existing compatibility shims. Do not copy the algorithm into a new file.

Current examples:

- `components/esm3/*` record loaders listed in `OPENMW_OBJECTS` in the
  `Makefile`
- `components/esm3/{esmreader,loadcell,loadpgrd,loadland,...}.cpp`
- `components/esm/{refid,stringrefid,formid,...}.cpp`
- NIF runtime sources under `components/nif/`
- `components/toutf8/toutf8.cpp`
- `components/misc/{files_hash,murmurhash3}`

The PSP build already links these into `EBOOT.PBP`. If a new upstream file
only depends on this layer, add it to `OPENMW_OBJECTS` instead of writing a
replacement.

### 2. Extract the upstream rule and port the boundary

Use this when the math/state machine is portable but the surrounding class is
not (`MWWorld::Ptr`, `MWBase::Environment`, OGRE vectors, MyGUI widgets, Boost,
Bullet, Lua, SDL).

Procedure:

1. Keep the upstream file path, revision, and function names in a comment.
2. Copy the formula, constants, and branch order verbatim; do not simplify
   unless OpenMW does.
3. Replace world/store/GUI lookups with plain arguments or small structs.
4. Add a host test with synthetic fixtures and, when legally available, a
   read-only retail-data check.
5. Keep the PSP call site in `src/platform/psp/`; do not put PSP SDK calls in
   the portable module.

Current examples:

- `apps/openmw/mwmechanics/spellutil.cpp` and `creaturestats.cpp` to
  `src/components/magic/spell.c`
- `apps/openmw/mwmechanics/security.cpp` to
  `src/components/items/security.c`
- `apps/openmw/mwgui/hud.cpp` cell-name timing to
  `src/components/ui/cell_name.c`
- `files/data-mygui/openmw_hud.layout` geometry to
  `src/components/ui/hud_boxes.c`
- `apps/openmw/mwgui/chargen.cpp` selection flow to the PSP character-setup
  state machine

### 3. PSP-specific implementation

Use this only for layers that cannot exist on the PSP as upstream code:

- GE/GU renderer and display lists
- controller sampling and button binding
- PSP file paths, heap, and memory budgets
- text drawing and HUD composition
- audio, networking, and platform services

These should still call portable OpenMW-derived data/rules modules rather than
duplicating game logic.

## Porting checklist

- [ ] Identify the exact upstream file and function.
- [ ] Check whether it can be linked directly (`OPENMW_OBJECTS`).
- [ ] If not, list every dependency that blocks direct reuse.
- [ ] Extract only the blocked boundary; keep names/constants/formulas.
- [ ] Add a host test, including a retail read-only check when allowed.
- [ ] Wire the PSP call site without adding SDK calls to portable code.
- [ ] Document the tier and any remaining behavioral gap.

## Current reuse inventory

| Area | Tier | Upstream source | PSP artifact |
|---|---|---|---|
| ESM3 record stream and typed records | 1 | `components/esm3/*` | `build/openmw/*.o`, `src/components/esm3/openmw_reader.cpp` |
| NIF geometry, properties, runtime | 1 | `components/nif/*` | `build/openmw/nif_*.o` |
| RefId/string encoding | 1 | `components/esm/*`, `components/toutf8` | `build/openmw/*.o` |
| Spell cost/success/fatigue | 2 | `mwmechanics/spellutil.cpp`, `creaturestats.cpp` | `src/components/magic/spell.c` |
| Race/birthsign power preload | 1 + 2 | `components/esm3/loadspel.cpp`, `loadmgef.cpp` | `mw_openmw_esm3_read_spell_any`, `mw_esm3_index_visit_spells`, compact PSP cache |
| Lockpicking/trap disarming | 2 | `mwmechanics/security.cpp` | `src/components/items/security.c` |
| Combat hit/evasion, block, damage | 2 | `mwmechanics/combat.cpp` `getHitChance`/`blockMeleeAttack`/`resistNormalWeapon`/`adjustWeaponDamage`, `creaturestats.cpp` `getEvasion` | `src/components/combat/combat.c` |
| HUD cell-name timer | 2 | `mwgui/hud.cpp` | `src/components/ui/cell_name.c` |
| HUD weapon/spell geometry | 2 | `files/data-mygui/openmw_hud.layout` | `src/components/ui/hud_boxes.c` |
| Character setup flow | 2 | `mwgui/chargen.cpp` | `src/platform/psp/main.c` |
| Renderer, input, HUD drawing | 3 | n/a | `src/platform/psp/` |

## Next candidates

- `mwmechanics/combat.cpp`: shield-block chance/fatigue and damage-resistance
  rules (hit chance is already ported).
- `mwmechanics/actors.cpp`: AI/awareness state machine pieces that do not need
  the full world.
- `mwscript/*`: compare the existing MWS1 compiler/VM behavior with upstream
  opcode semantics and replace missing pieces from upstream.
- `mwgui/*`: continue converting `.layout` geometry and timing constants
  before writing any new PSP UI code.
- `mwmechanics/creaturestats.cpp`: active-effect stacking, resistance, and
  reflection handlers.

## Non-goals

- Copying OGRE/MyGUI/SDL/Bullet/Lua runtime code into the PSP binary.
- Rewriting an upstream algorithm from memory when the source is available.
- Adding PSP SDK calls to portable rule modules.
