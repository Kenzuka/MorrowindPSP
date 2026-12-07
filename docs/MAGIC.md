# Magic rules and record access

Magic is being ported in layers. The numeric cost/success rules and the typed
record readers now exist and are host-tested; active effects, effect
application, spell selection, and the game UI are still missing.

## Implemented slice

`src/components/magic/spell.c` ports these functions from OpenMW 0.53.0
(`apps/openmw/mwmechanics/spellutil.cpp` and `creaturestats.cpp`):

| Function | OpenMW source | Purpose |
| --- | --- | --- |
| `mw_magic_effect_cost` | `calcEffectCost` | Per-effect cost for game spells, player-made spells, enchantments, and potions |
| `mw_magic_total_cost` | `getTotalCost` | Sum with OpenMW's 1.5x target-range multiplier |
| `mw_magic_spell_cost` | `calcSpellCost` | Stored cost or rounded autocalc cost |
| `mw_magic_enchantment_charge` | `getEnchantmentCharge` | Autocalc charge and the four `iMagicItemCharge*` multipliers |
| `mw_magic_effective_enchantment_cast_cost` | `getEffectiveEnchantmentCastCost` | Enchant-skill cast-cost adjustment, minimum 1 |
| `mw_magic_enchantment_cast_cost` | `getEffectiveEnchantmentCastCost` | Record-level wrapper |
| `mw_magic_potion_value` | `getPotionValue` | Rounded GamePotion value |
| `mw_magic_fatigue_term` | `CreatureStats::getFatigueTerm` | `fFatigueBase - fFatigueMult * (1 - normalised fatigue)` |
| `mw_magic_base_success_chance` | `calcSpellBaseSuccessChance` | Lowest-school base chance, including effective school selection |
| `mw_magic_success_chance` | `getSpellSuccessChance` | Power/ability/god-mode/silence/magicka/always gates, Sound penalty, fatigue scaling and cap |

The module accepts only ESM-derived values. It deliberately does not read a
global store or mutate actor state.

`src/components/esm3/reader.{h,c}` and `openmw_reader.cpp` add bounded typed
lookups over the pinned OpenMW loaders:

- `mw_esm3_index_find_spell` uses `ESM::Spell::load`.
- `mw_esm3_index_find_enchantment` uses `ESM::Enchantment::load`.
- `mw_esm3_index_find_magic_effect` uses `ESM::MagicEffect::load`, including
  OpenMW's legacy hardcoded effect flags and school mapping.

Lookups follow the configured content order in reverse, so a later plugin
override wins. A later `DELE` suppresses an earlier record. Effect lists are
bounded to 16 entries per record; vanilla spells use at most 8. The bound is a
PSP storage limit, not an OpenMW rule.

`mw_esm3_index_find_race` reads `ESM::Race` powers through the pinned loader.
The PSP game menu's **Spells** entry resolves the player's race powers, filters
out passive abilities, and lists castable spells and powers. Casting uses the
ported cost/success rules, consumes magicka, applies the once-per-24h power
check, and trains the effective magic school. `src/components/magic/effects.c`
applies the supported instant self effects:

- Restore Health, Magicka, Fatigue
- Damage Health, Magicka, Fatigue
- Fire, Frost, Shock, Poison, and Sun Damage as health damage
- Timed restore/damage effects through `src/components/magic/active.c`, with
  one-second magnitude ticks and bounded expiry

Touch and target effects are refused rather than silently applied to the
player. Unsupported self effects are also refused before magicka is spent.

## Verification

```sh
bash tests/check_magic.sh          # pure numeric rules
bash tests/check_magic_effects.sh  # instant effect application
bash tests/check_magic_active.sh   # timed effect ticking
bash tests/check_magic_records.sh  # synthetic SPEL/ENCH/MGEF/RACE/BSGN fixture
```

`check_magic_records.sh` builds synthetic plugins, indexes them, and reads them
through the upstream OpenMW loaders. A separate host run over the retail
Morrowind ESM returned all 13 birthsigns with their spell lists. It checks override order, deletion,
legacy hardcoded MGEF flags, school selection, autocalc spell cost, enchantment
charge, race-power extraction, and feeds the parsed records into the portable
rules. No proprietary data is used.

## Runtime status

The Spells menu is reachable from the game menu and is a first playable magic
slice, not complete OpenMW magic. Character creation now selects a birthsign
from typed `BSGN` records, and race plus birthsign powers are listed. SAV1 v25
persists the selected birthsign and up to 64 learned spell IDs. Script
`AddSpell`, `RemoveSpell`, and `GetSpell` operate on the player's learned list.
Spell merchants, dialogue spell learning, and birthsign ability side effects
are still missing. Timed effects cover only restore/damage stats; fortify,
shield, invisibility, and other active handlers are absent. A power's used flag
and active-effect state are runtime-only and are not saved. Race and birthsign
records plus their spell and magic-effect definitions are read with the
upstream OpenMW readers in one SPEL-range pass before the cell allocates its
mesh, then reused from a compact static cache so the Spells screen does not
reopen the ESM under memory pressure. EBOOT boot, character creation, and the
magic path were verified in PPSSPP 1.20.4 with retail data: Nord + The Ritual
listed Woad, Thunder Fist, Blessed Word, Blessed Touch, and Mara's Gift, and
casting Mara's Gift reported `Cast Mara's Gift (RestoreHealth).` Timed-effect
advancement is gated on initialized player stats and an open gameplay session,
because the earlier unconditional update could mark the player dead during
character creation. No PSP 2000/3000 hardware run exists.

## Still missing

- Active-effect handlers beyond timed restore/damage, area application,
  resistance, reflection, absorption, and dispel.
- Remaining effect handlers for fortify/drain, disease, curses, summons,
  bound equipment, telekinesis, mark/recall, and interventions.
- Dialogue/merchant spell learning, birthsign ability side effects,
  spellmaking, enchanting, and alchemy UIs.
- Casting animation, sounds, particles, projectile flight, and hit detection.
- Saving active spells and power use.
- Comparison of the numeric rules with OpenMW under real content and on
  hardware.

The runtime offers a bounded self-cast slice only. It must not be reported as
OpenMW-complete magic until birthsign abilities, dialogue/merchant learning,
timed active effects, target handling, and device validation exist. `fEffectCostMult` is currently the
carried from the selected ESM through PLY1 v19 for spell cost, cast chance,
and the OpenMW spell fatigue cost. Packages before PLY1 v19 use OpenMW's
default `fEffectCostMult=0.5` and vanilla zero spell fatigue values.


## Manual PPSSPP capture procedure

1. Stage the base game and prison-ship cell, copy `EBOOT.PBP` and `data/` into the
   PPSSPP memstick path, and remove `save*.sav` so New Game is the title default.
2. Launch PPSSPP windowed and wait for cell loading and the title screen.
3. Press Cross to start New Game. On the race screen press Down six times from
   Argonian for Nord, then Cross or Square to continue.
4. On the class screen press Cross or Square to continue. On the birthsign
   screen press Down three times for The Ritual, then Cross or Square to begin.
5. Press Start (or R) to open Game Menu, press Down four times to Spells, then
   Square.
6. Select a supported power and press Square to cast.

Verified in PPSSPP 1.20.4 with retail data: Nord + The Ritual produced five
entries (Woad, Thunder Fist, Blessed Word, Blessed Touch, Mara's Gift); casting
Mara's Gift reported `Cast Mara's Gift (RestoreHealth).`
