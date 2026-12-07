# PLY1 Player Creation Data

`PLY1` is generated from the selected ESM (including the merged ESM for a mod
load order) by `tools/build_player_data.py`. It keeps
playable RACE and CLAS records and the 27 SKIL definitions needed for a
Morrowind level-one character. It contains no meshes or textures.

All offsets and integers are little-endian. Strings are CP1252,
NUL-terminated, and use absolute package offsets.

| Structure | Layout | Size |
| --- | --- | ---: |
| Header | `<4sIIIIIII`: magic `PLY1`, version `18`, skill/race/class counts, skill/race/class table offsets | 32 |
| Skill v1 | `<Iii`: name offset, governing attribute, specialization | 12 |
| Skill v2 | `<Iii4f`: name offset, governing attribute, specialization, four ESM use gains | 28 |
| Race | `<IIi16i14i`: ID/name offsets, flags, male/female attributes, seven skill/bonus pairs | 132 |
| Class | `<IIi13i`: ID/name offsets, flags, two favored attributes, specialization, five minor and five major skill indexes | 64 |
| Game settings v1 | `<12f`: fatigue/movement settings, `fEncumbranceStrMult`, and `fEncumberedMoveEffect` | 48 |
| Game settings v2 | `<16f`: prior settings plus the major, minor, miscellaneous, and specialization skill gain factors | 64 |
| Game settings v3 | `<16f16if`: prior settings, level progress/attribute factors, ten level-up multipliers, and health gain | 132 |
| Game settings v4 | `<16f16i3f`: prior settings plus rest magicka and fatigue multipliers | 140 |
| Game settings v5 | `<16f16i7f`: prior settings plus swim-run base/multiplier and swim-walk base/multiplier fatigue costs | 156 |
| Game settings v6 | `<16f16i9f`: prior settings plus `fSwimRunBase` and `fSwimRunAthleticsMult` | 164 |
| Game settings v7 | `<16f16i16f`: prior settings plus jump Acrobatics, encumbrance, running and fatigue term GMSTs | 192 |
| Game settings v8 | `<16f16i18f`: prior settings plus `fJumpMoveBase` and `fJumpMoveMult` for airborne steering | 200 |
| Game settings v9 | `<16f16i20fi`: v8 settings plus `fFightDistanceMultiplier`, `fFightDispMult`, and `iFightDistanceBase` | 212 |
| Game settings v10 | `<16f16i20fiiifii`: v9 settings plus crime bounty, alarm radius, and guard threshold GMSTs | 232 |
| Game settings v11 | `<16f16i20fiiifiii`: v10 settings plus `iMaxActivateDist` | 236 |
| Game settings v12 | `<16f16i20fiiifiiii`: v11 settings plus `iMaxInfoDist` | 240 |
| Game settings v19 | `<16f16i20fiiifiiii3f`: v12 settings plus `fEffectCostMult`, `fFatigueSpellBase`, `fFatigueSpellMult` | 252 |

Tables appear in skill, race, class order; settings follow the class table and
strings follow those settings. Versions 1 through 16 remain readable. Versions 3
through 16 carry append-only settings subsets. Older packages use defaults including
fatigue return 2.5/0.02, walk/run values 100/200/1.75/1.0, run fatigue cost 5/2,
swim-run cost 7/0, and swim-walk cost 2.5/0. Jump fatigue defaults to 5/0;
encumbrance uses capacity multiplier 5 and movement effect 0.3. Packages before
version 9 use vanilla level-up GMST defaults, packages before version 10 use
rest defaults, packages before version 11 use swim fatigue defaults, packages
before version 12 use swim speed defaults, and packages before version 13 use
jump and fatigue-term defaults.
Version 14 carries the v8 settings layout. Version 15 adds the OpenMW aggression
settings used by actor combat detection. Version 16 adds the crime bounty and
witness-radius and guard-threshold settings. Version 17 adds `iMaxActivateDist`.
Version 19 appends `fEffectCostMult`, `fFatigueSpellBase`, and
`fFatigueSpellMult`. The runtime uses them for spell cost, cast success, and
the OpenMW spell fatigue cost. Packages before version 19 use OpenMW defaults
`0.5`, `0`, and `0` respectively.

Version 18 adds `iMaxInfoDist`; it is read from the selected merged ESM for later
GUI-mode focus behavior. The current gameplay focus path uses `iMaxActivateDist`;
the PSP's GUI focus behavior has not yet been ported.
Packages before version 16 use
`iCrimeAttack=40`, `iCrimeKilling=1000`, `fAlarmRadius=2000`,
`iCrimeThreshold=1000`, and `iCrimeThresholdMultiplier=10`.
Packages before version 17 use `iMaxActivateDist=192`; packages before version 18
use `iMaxInfoDist=192`.
Packages before version 14 use the OpenMW defaults `fJumpMoveBase=0.5` and
`fJumpMoveMult=0.5`; earlier versions also default the fight-distance settings
to OpenMW values `iFightDistanceBase=20`, `fFightDistanceMultiplier=0.005`, and
`fFightDispMult=0.2`.

Version 2 and later preserve the ESM race flags: bit 0 means playable and bit 1 means
beast race. Version 1 stored only the beast flag in bit 0 and included only
playable races. The reader restores both bits when opening a version 1 package.
Class flag bit 0 means playable in both versions. The PSP selects a playable race and predefined class, then applies
the ESM race values, class bonuses, and level-one derived stats. The current
setup flow does not yet include a name, birthsign, custom class, or the ship's
scripted conversations. The profile persists when written to the SAV1 save
slot.

Generate and stage it with:

```sh
python3 tools/build_player_data.py /path/to/Morrowind build/player.ply
python3 tools/stage_psp_cells.py /path/to/psp/data \
  --player build/player.ply \
  build/cell-assets/imperial-prison-ship/manifest.json
```

To check compatibility, build the test on the host and pass two packages
generated from the same installation. Use an existing version 1 package and
generate the current package with the converter.

```sh
cc -std=c99 -O2 -Wall -Wextra -Isrc tests/test_player_setup.c \
  src/components/player/ply1.c src/components/player/stats.c -lm -o /tmp/test_player_setup
/tmp/test_player_setup /path/to/old/player.ply /path/to/new/player.ply
```

OpenMW fatigue restoration and player walk/run speed have a synthetic host
fixture with no game data dependency:

```sh
cc -std=c99 -O2 -Wall -Wextra -Isrc tests/test_player_fatigue.c \
  src/components/player/ply1.c src/components/player/stats.c -lm \
  -o /tmp/test_player_fatigue
/tmp/test_player_fatigue
```
