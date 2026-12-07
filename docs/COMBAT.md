# Combat rules

Combat is a portable gameplay component. PSP input, actor lookup, and animation
remain platform/runtime responsibilities; this module contains the small numeric
rules needed by those systems.

The hit check follows OpenMW's `MWMechanics::getHitChance` exactly. Attacker
attack is `(skill + Agility / 5 + Luck / 10) * fatigueTerm + FortifyAttack -
Blind`. Victim defense is `getEvasion` (Agility / 5 + Luck / 10, then fatigue,
then Sanctuary capped at 100) unless the victim is knocked down, paralyzed, or
unaware, plus `min(100, fCombatInvisoMult * Chameleon)` and
`min(100, fCombatInvisoMult * Invisibility)`. The result is `round(attack -
defense)` and is not clamped; the caller compares a 0..99 roll against it, as
OpenMW does. The fatigue term is `0.75 + 0.5 * currentFatigue /
maximumFatigue`, with the ratio clamped to 0..1. The runtime wrapper currently
passes zero Blind/Chameleon/Invisibility and an aware, standing victim until
those effects are tracked by the gameplay layer.

Shield blocking follows OpenMW's `Combat::blockMeleeAttack`: blocker term is
`(Block + 0.2 * Agility + 0.1 * Luck) * (attackStrength * fSwingBlockMult +
fSwingBlockBase)`, multiplied by `fBlockStillBonus` when the blocker is not
moving forward, then by the blocker fatigue term. Attacker term is
`(weaponSkill + 0.2 * Agility + 0.1 * Luck) * fatigueTerm`. The integer
difference is clamped to `iBlockMinChance..iBlockMaxChance`; a 0..99 roll below
it blocks. A block costs
`fFatigueBlockBase + encumbrance * fFatigueBlockMult +
weaponWeight * attackStrength * fWeaponFatigueBlockMult` when a weapon is used.

Player shield blocking is wired into the hostile-actor attack path. A steel
shield equipped in slot 8 enables `mw_combat_block_chance` with the player's
Block skill, Agility, Luck, fatigue, the actor's weapon/hand-to-hand skill,
and the retail block GMST defaults (swing base/mult 1, still bonus 1.25,
chance 10..50). A successful block spends the OpenMW block fatigue cost and
cancels the hit. Runtime PPSSPP verification is currently blocked because the
prison-ship CELL reference scan is too slow on the emulated PSP; the fast boot
path skips that scan, so the ship guards are not yet in the interaction actor
array. Preconverting the CELL interaction refs is the next required step.

Damage adjustment follows OpenMW: weapon damage is multiplied by
`fDamageStrengthBase + Strength * fDamageStrengthMult * 0.1` (retail defaults
0.5 and 0.1), normal-weapon resistance reduces it by
`min(1, resistance - weakness)`, silver weapons use
`fWereWolfSilverWeaponDamageMult` against werewolves, and an unaware target
takes `fCombatCriticalStrikeMult` (default 4.0). The PSP runtime currently uses
the target's prior hostility as the unaware proxy; AI awareness and
knocked-down state are not tracked yet.

Unarmed damage uses OpenMW's hand-to-hand strength scaling:
`skill * (minimumMultiplier + (maximumMultiplier - minimumMultiplier) * strength)`.
Weaponless attack fatigue cost is
`fatigueAttackBase + normalizedEncumbrance * fatigueAttackMult`.

The PSP executable uses a focused Cross press/hold/release for attacks; when no
actor is focused, a Cross press still jumps or takes a nearby item. Holding Cross
advances charge by `dt / (0.8 / max(0.5, weaponSpeed))`, an unverified prototype rule. Releasing
resolves the attack with at least 0.1 strength. A hit drains actor fatigue before
it can damage health; defeated actors are disabled by the existing actor runtime.
Actor health and fatigue are saved in SAV1 v12. Equipped melee weapons use ITM1 v6
damage, speed, and weapon skill data. Attack style follows OpenMW's
`CharacterController::getMovementBasedAttackType`: dominant forward or backward
movement is thrust, dominant lateral movement is slash, and a tie is chop.
Ranged weapons use their single damage range. Bow and crossbow
attacks acquire a focused actor within 192 units through the existing line of
sight check; they use Marksman hit chance, consume an arrow or bolt on every
shot including misses, and use the ammunition record's damage range. Thrown
weapons consume one from the equipped stack. Attacks remain bounded instant hits
without projectile visuals, travel time, enchantment effects, or weapon wear.
The runtime uses default unarmed multipliers and bounded fatigue costs. Actors
can start combat when OpenMW's FightTerm reaches 100 and line of sight is clear;
awareness checks run every 0.2 seconds. A struck actor persists as hostile,
pursues within range, and makes attacks. Combat magic effects, broader enemy
decision-making, hit reactions, and crime consequences remain future work.
NPCs with auto-calculated stats now receive attributes, health, fatigue, and
Hand-to-Hand from the current host converter. These calculations are not yet
verified against OpenMW.
Creatures use ESM health, fatigue, attributes, combat rating, and native attack
ranges carried by DLG1 v11. NPC combat weapons are selected from ESM inventory
by the current converter and resolved through ITM1 v6. OpenMW selection parity
is not yet verified. Their
weapon condition, animation, projectile flight, NPC ammunition depletion, and
spell use remain incomplete.

`tests/check_combat.sh` compiles and runs `tests/test_combat.c`, which checks
the hit/evasion boundary values, Fortify Attack and Blind, Chameleon and
Invisibility caps, incapacitated/unaware victims, negative victim fatigue,
Sanctuary capping, unarmed/weapon damage, attack-style selection, charge, and
aggression.
