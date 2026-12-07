#ifndef MWPSP_COMBAT_H
#define MWPSP_COMBAT_H

#include <stdint.h>

/* OpenMW-style fatigue scaling used by attack and evasion checks. */
float mw_combat_fatigue_term(int32_t fatigue, int32_t fatigue_max);

/* OpenMW combat.cpp getHitChance. Returns the unclamped threshold; callers
   compare a 0..99 roll against it. This is the full rule, including Fortify
   Attack, Blind, Chameleon, Invisibility, and the victim's incapacitated or
   unaware state. */
float mw_combat_hit_chance_ex(int32_t attack_skill,
                              int32_t attacker_agility, int32_t attacker_luck,
                              int32_t attacker_fatigue,
                              int32_t attacker_fatigue_max,
                              int32_t fortify_attack, int32_t blind,
                              int32_t victim_agility, int32_t victim_luck,
                              int32_t victim_fatigue,
                              int32_t victim_fatigue_max,
                              int32_t sanctuary,
                              float chameleon, float invisibility,
                              float inviso_mult,
                              int victim_knocked_down,
                              int victim_paralyzed, int victim_unaware);

/* Rounded convenience wrapper with no Blind, Chameleon, or Invisibility and
   an aware, standing victim. Kept for current runtime call sites. */
int32_t mw_combat_hit_chance(int32_t attack_skill, int32_t attacker_agility,
                             int32_t attacker_luck, int32_t attacker_fatigue,
                             int32_t attacker_fatigue_max,
                             int32_t victim_agility, int32_t victim_luck,
                             int32_t victim_fatigue, int32_t victim_fatigue_max,
                             int32_t sanctuary, int32_t fortify_attack);

/* Fatigue-scaled unarmed damage. Attack strength is clamped to 0..1. */
float mw_combat_unarmed_damage(int32_t hand_to_hand_skill,
                               float attack_strength,
                               float minimum_multiplier,
                               float maximum_multiplier);

/* Interpolate a weapon's selected damage range for attack strength 0..1. */
float mw_combat_weapon_damage(int32_t minimum_damage, int32_t maximum_damage,
                              float attack_strength);

/* OpenMW CharacterController::getMovementBasedAttackType: dominant forward
   or backward movement is thrust, dominant lateral movement is slash, and a
   tie is chop. Ranged attacks use the shoot animation separately. */
int32_t mw_combat_attack_kind(float move_forward, float move_strafe, int ranged);

/* PSP attack wind-up approximation, clamped to 0..1. OpenMW derives this from
   weapon-animation text keys, which the PSP runtime does not have yet. */
float mw_combat_charge_advance(float charge, float elapsed_seconds,
                               float weapon_speed);

/* OpenMW Combat::blockMeleeAttack chance. Returns an integer chance clamped to
   the supplied iBlockMinChance/iBlockMaxChance; a 0..99 roll below it blocks. */
int32_t mw_combat_block_chance(
    int32_t block_skill,
    int32_t blocker_agility, int32_t blocker_luck,
    int32_t blocker_fatigue, int32_t blocker_fatigue_max,
    int blocker_moving_forward,
    float attack_strength,
    float swing_block_mult, float swing_block_base, float block_still_bonus,
    int32_t attacker_skill,
    int32_t attacker_agility, int32_t attacker_luck,
    int32_t attacker_fatigue, int32_t attacker_fatigue_max,
    int32_t minimum_chance, int32_t maximum_chance);

/* OpenMW Combat::blockMeleeAttack fatigue loss. */
float mw_combat_block_fatigue_cost(
    float fatigue_block_base, float fatigue_block_mult,
    float normalized_encumbrance,
    int has_weapon, float weapon_weight, float attack_strength,
    float weapon_fatigue_block_mult);

/* OpenMW Combat::isNormalWeapon. Weapon flags use ESM::Weapon::Magical=0x01
   and ESM::Weapon::Silver=0x02. */
int mw_combat_is_normal_weapon(int weapon_flags, int enchanted,
                               int enchanted_weapons_are_magical);

/* OpenMW Combat::resistNormalWeapon. */
float mw_combat_resist_normal_weapon(float damage, float resistance,
                                     float weakness);

/* OpenMW Combat::adjustWeaponDamage. */
float mw_combat_adjust_weapon_damage(float damage, float normalized_health,
                                     int32_t strength, float strength_base,
                                     float strength_mult);

/* OpenMW Combat::applyWerewolfDamageMult. */
float mw_combat_apply_werewolf_damage_mult(float damage, int silver,
                                           int werewolf, float multiplier);

/* OpenMW Combat::projectileHit/melee critical damage. */
float mw_combat_knockdown_damage(float damage,
                                 int knocked_down_or_unaware,
                                 float multiplier);

/* OpenMW Combat::applyElementalShields for one shield element. `roll` is the
   caller's 0..99 roll and `resistance` is the attacker's 0..100 resistance. */
float mw_combat_elemental_shield_damage(float magnitude,
                                        int32_t destruction_skill,
                                        int32_t willpower, int32_t luck,
                                        float fatigue_current,
                                        float fatigue_max,
                                        float resistance, float roll,
                                        float element_mult);

/* OpenMW FightTerm aggression check using the actor's current distance. */
int mw_combat_is_aggressive(int32_t fight, int32_t disposition,
                            float distance, int32_t distance_base,
                            float distance_multiplier,
                            float disposition_multiplier);

/* OpenMW fatigue cost for a weaponless attack. */
float mw_combat_unarmed_fatigue_cost(float fatigue_attack_base,
                                    float fatigue_attack_mult,
                                    float normalized_encumbrance);

#endif
