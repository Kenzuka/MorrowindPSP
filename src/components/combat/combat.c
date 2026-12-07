#include "components/combat/combat.h"

#include <math.h>

static int32_t clamp_i32(int32_t value, int32_t minimum, int32_t maximum)
{
    if (value < minimum) return minimum;
    if (value > maximum) return maximum;
    return value;
}

float mw_combat_fatigue_term(int32_t fatigue, int32_t fatigue_max)
{
    float ratio;
    if (fatigue_max <= 0) return 0.75f;
    ratio = (float)clamp_i32(fatigue, 0, fatigue_max) / (float)fatigue_max;
    return 0.75f + ratio * 0.5f;
}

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
                              int victim_paralyzed, int victim_unaware)
{
    float defense = 0.0f;
    float attack;

    /* OpenMW CreatureStats::getEvasion and getHitChance. */
    if (victim_fatigue >= 0) {
        if (!(victim_knocked_down || victim_paralyzed || victim_unaware)) {
            defense = ((float)victim_agility / 5.0f
                       + (float)victim_luck / 10.0f)
                * mw_combat_fatigue_term(victim_fatigue, victim_fatigue_max);
            defense += (float)clamp_i32(sanctuary, 0, 100);
        }
        if (isfinite(chameleon) && chameleon > 0.0f
            && isfinite(inviso_mult) && inviso_mult > 0.0f)
            defense += fminf(100.0f, inviso_mult * chameleon);
        if (isfinite(invisibility) && invisibility > 0.0f
            && isfinite(inviso_mult) && inviso_mult > 0.0f)
            defense += fminf(100.0f, inviso_mult * invisibility);
    }

    attack = (float)attack_skill + (float)attacker_agility / 5.0f
        + (float)attacker_luck / 10.0f;
    attack *= mw_combat_fatigue_term(attacker_fatigue, attacker_fatigue_max);
    attack += (float)fortify_attack - (float)blind;
    return roundf(attack - defense);
}

int32_t mw_combat_hit_chance(int32_t attack_skill, int32_t attacker_agility,
                             int32_t attacker_luck, int32_t attacker_fatigue,
                             int32_t attacker_fatigue_max,
                             int32_t victim_agility, int32_t victim_luck,
                             int32_t victim_fatigue, int32_t victim_fatigue_max,
                             int32_t sanctuary, int32_t fortify_attack)
{
    return (int32_t)mw_combat_hit_chance_ex(attack_skill,
        attacker_agility, attacker_luck, attacker_fatigue,
        attacker_fatigue_max, fortify_attack, 0,
        victim_agility, victim_luck, victim_fatigue, victim_fatigue_max,
        sanctuary, 0.0f, 0.0f, 1.0f, 0, 0, 0);
}

float mw_combat_unarmed_damage(int32_t hand_to_hand_skill,
                               float attack_strength,
                               float minimum_multiplier,
                               float maximum_multiplier)
{
    float strength;
    if (hand_to_hand_skill < 0) hand_to_hand_skill = 0;
    if (hand_to_hand_skill > 100) hand_to_hand_skill = 100;
    if (!isfinite(attack_strength)) attack_strength = 0.0f;
    if (!isfinite(minimum_multiplier) || minimum_multiplier < 0.0f)
        minimum_multiplier = 0.0f;
    if (!isfinite(maximum_multiplier) || maximum_multiplier < minimum_multiplier)
        maximum_multiplier = minimum_multiplier;
    strength = attack_strength < 0.0f ? 0.0f
        : attack_strength > 1.0f ? 1.0f : attack_strength;
    return (float)hand_to_hand_skill
        * (minimum_multiplier + (maximum_multiplier - minimum_multiplier) * strength);
}

float mw_combat_weapon_damage(int32_t minimum_damage, int32_t maximum_damage,
                              float attack_strength)
{
    float strength;
    if (minimum_damage < 0) minimum_damage = 0;
    if (maximum_damage < minimum_damage) maximum_damage = minimum_damage;
    if (maximum_damage > 255) maximum_damage = 255;
    if (!isfinite(attack_strength)) attack_strength = 0.0f;
    strength = attack_strength < 0.0f ? 0.0f
        : attack_strength > 1.0f ? 1.0f : attack_strength;
    return (float)minimum_damage
        + (float)(maximum_damage - minimum_damage) * strength;
}

int32_t mw_combat_attack_kind(float move_forward, float move_strafe, int ranged)
{
    float forward, strafe;
    if (ranged || !isfinite(move_forward) || !isfinite(move_strafe))
        return 0;
    forward = fabsf(move_forward);
    strafe = fabsf(move_strafe);
    if (forward > strafe + 0.2f)
        return 2;
    if (strafe > forward + 0.2f)
        return 1;
    return 0;
}

float mw_combat_charge_advance(float charge, float elapsed_seconds,
                               float weapon_speed)
{
    if (!isfinite(charge)) charge = 0.0f;
    if (charge < 0.0f) charge = 0.0f;
    if (charge > 1.0f) charge = 1.0f;
    if (!isfinite(elapsed_seconds) || elapsed_seconds <= 0.0f)
        return charge;
    if (!isfinite(weapon_speed) || weapon_speed < 0.5f)
        weapon_speed = 0.5f;
    charge += elapsed_seconds * weapon_speed / 0.8f;
    return charge > 1.0f ? 1.0f : charge;
}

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
    int32_t minimum_chance, int32_t maximum_chance)
{
    float swing;
    float blocker_term;
    float attacker_term;

    if (!isfinite(attack_strength)) attack_strength = 0.0f;
    attack_strength = attack_strength < 0.0f ? 0.0f
        : attack_strength > 1.0f ? 1.0f : attack_strength;
    if (!isfinite(swing_block_mult) || swing_block_mult < 0.0f)
        swing_block_mult = 0.0f;
    if (!isfinite(swing_block_base))
        swing_block_base = 0.0f;
    if (!isfinite(block_still_bonus) || block_still_bonus < 0.0f)
        block_still_bonus = 1.0f;

    swing = attack_strength * swing_block_mult + swing_block_base;
    blocker_term = ((float)block_skill
                    + 0.2f * (float)blocker_agility
                    + 0.1f * (float)blocker_luck) * swing;
    if (!blocker_moving_forward)
        blocker_term *= block_still_bonus;
    blocker_term *= mw_combat_fatigue_term(blocker_fatigue,
                                          blocker_fatigue_max);
    attacker_term = (float)attacker_skill
        + 0.2f * (float)attacker_agility
        + 0.1f * (float)attacker_luck;
    attacker_term *= mw_combat_fatigue_term(attacker_fatigue,
                                           attacker_fatigue_max);
    if (maximum_chance < minimum_chance)
        maximum_chance = minimum_chance;
    return clamp_i32((int32_t)(blocker_term - attacker_term),
                     minimum_chance, maximum_chance);
}

float mw_combat_block_fatigue_cost(
    float fatigue_block_base, float fatigue_block_mult,
    float normalized_encumbrance,
    int has_weapon, float weapon_weight, float attack_strength,
    float weapon_fatigue_block_mult)
{
    float encumbrance;
    float cost;

    if (!isfinite(fatigue_block_base) || fatigue_block_base < 0.0f)
        fatigue_block_base = 0.0f;
    if (!isfinite(fatigue_block_mult) || fatigue_block_mult < 0.0f)
        fatigue_block_mult = 0.0f;
    encumbrance = !isfinite(normalized_encumbrance)
        || normalized_encumbrance < 0.0f ? 0.0f : normalized_encumbrance;
    if (encumbrance > 1.0f) encumbrance = 1.0f;
    cost = fatigue_block_base + encumbrance * fatigue_block_mult;
    if (has_weapon) {
        if (!isfinite(weapon_weight) || weapon_weight < 0.0f)
            weapon_weight = 0.0f;
        if (!isfinite(attack_strength))
            attack_strength = 0.0f;
        if (!isfinite(weapon_fatigue_block_mult)
            || weapon_fatigue_block_mult < 0.0f)
            weapon_fatigue_block_mult = 0.0f;
        cost += weapon_weight * attack_strength * weapon_fatigue_block_mult;
    }
    return cost;
}

int mw_combat_is_normal_weapon(int weapon_flags, int enchanted,
                               int enchanted_weapons_are_magical)
{
    int silver = (weapon_flags & 0x02) != 0;
    int magical = (weapon_flags & 0x01) != 0;
    return !silver && !magical
        && (!enchanted || !enchanted_weapons_are_magical);
}

float mw_combat_resist_normal_weapon(float damage, float resistance,
                                     float weakness)
{
    float reduction;
    if (!isfinite(damage) || damage <= 0.0f)
        return 0.0f;
    if (!isfinite(resistance) || resistance < 0.0f) resistance = 0.0f;
    if (!isfinite(weakness) || weakness < 0.0f) weakness = 0.0f;
    reduction = resistance - weakness;
    if (reduction > 1.0f) reduction = 1.0f;
    if (reduction < 0.0f) reduction = 0.0f;
    return damage * (1.0f - reduction);
}

float mw_combat_adjust_weapon_damage(float damage, float normalized_health,
                                     int32_t strength, float strength_base,
                                     float strength_mult)
{
    float health;
    if (!isfinite(damage) || damage <= 0.0f)
        return 0.0f;
    health = isfinite(normalized_health) ? normalized_health : 1.0f;
    health = health < 0.0f ? 0.0f : health > 1.0f ? 1.0f : health;
    if (!isfinite(strength_base) || strength_base < 0.0f)
        strength_base = 0.0f;
    if (!isfinite(strength_mult) || strength_mult < 0.0f)
        strength_mult = 0.0f;
    return damage * health
        * (strength_base + (float)strength * strength_mult * 0.1f);
}

float mw_combat_apply_werewolf_damage_mult(float damage, int silver,
                                           int werewolf, float multiplier)
{
    if (!isfinite(damage) || damage <= 0.0f || !silver || !werewolf)
        return isfinite(damage) && damage > 0.0f ? damage : 0.0f;
    if (!isfinite(multiplier) || multiplier < 0.0f)
        multiplier = 1.0f;
    return damage * multiplier;
}

float mw_combat_knockdown_damage(float damage,
                                 int knocked_down_or_unaware,
                                 float multiplier)
{
    if (!isfinite(damage) || damage <= 0.0f)
        return 0.0f;
    if (!knocked_down_or_unaware)
        return damage;
    if (!isfinite(multiplier) || multiplier < 0.0f)
        multiplier = 1.0f;
    return damage * multiplier;
}

float mw_combat_elemental_shield_damage(float magnitude,
                                        int32_t destruction_skill,
                                        int32_t willpower, int32_t luck,
                                        float fatigue_current,
                                        float fatigue_max,
                                        float resistance, float roll,
                                        float element_mult)
{
    float normalized_fatigue;
    float save_term;
    float x;

    if (!isfinite(magnitude) || magnitude <= 0.0f)
        return 0.0f;
    if (!isfinite(fatigue_current) || fatigue_current < 0.0f)
        fatigue_current = 0.0f;
    if (!isfinite(fatigue_max) || fatigue_max <= 0.0f)
        normalized_fatigue = 1.0f;
    else
        normalized_fatigue = fatigue_current / fatigue_max;
    if (normalized_fatigue < 0.0f) normalized_fatigue = 0.0f;
    if (!isfinite(resistance) || resistance < 0.0f) resistance = 0.0f;
    if (!isfinite(roll)) roll = 0.0f;
    if (roll < 0.0f) roll = 0.0f;
    if (roll > 99.0f) roll = 99.0f;
    if (!isfinite(element_mult) || element_mult < 0.0f)
        element_mult = 0.0f;

    save_term = ((float)destruction_skill + 0.2f * (float)willpower
                 + 0.1f * (float)luck) * 1.25f * normalized_fatigue;
    x = save_term - roll;
    if (x < 0.0f) x = 0.0f;
    x += resistance;
    if (x > 100.0f) x = 100.0f;
    return element_mult * magnitude * (1.0f - 0.01f * x);
}

int mw_combat_is_aggressive(int32_t fight, int32_t disposition,
                            float distance, int32_t distance_base,
                            float distance_multiplier,
                            float disposition_multiplier)
{
    float term;
    if (!isfinite(distance) || distance < 0.0f
        || !isfinite(distance_multiplier)
        || !isfinite(disposition_multiplier))
        return 0;
    fight = clamp_i32(fight, 0, 100);
    disposition = clamp_i32(disposition, 0, 100);
    term = (float)distance_base - distance_multiplier * distance
        + (50.0f - (float)disposition) * disposition_multiplier;
    if (!isfinite(term))
        return 0;
    return truncf(term) >= (float)(100 - fight);
}

float mw_combat_unarmed_fatigue_cost(float fatigue_attack_base,
                                    float fatigue_attack_mult,
                                    float normalized_encumbrance)
{
    float encumbrance;
    if (!isfinite(fatigue_attack_base) || fatigue_attack_base < 0.0f)
        fatigue_attack_base = 0.0f;
    if (!isfinite(fatigue_attack_mult) || fatigue_attack_mult < 0.0f)
        fatigue_attack_mult = 0.0f;
    encumbrance = !isfinite(normalized_encumbrance) || normalized_encumbrance < 0.0f
        ? 0.0f : normalized_encumbrance;
    if (encumbrance > 1.0f) encumbrance = 1.0f;
    return fatigue_attack_base + encumbrance * fatigue_attack_mult;
}
