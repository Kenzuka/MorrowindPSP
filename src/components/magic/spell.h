#ifndef MWPSP_MAGIC_SPELL_H
#define MWPSP_MAGIC_SPELL_H

#include <stdint.h>

/*
 * Portable port of OpenMW's spell/enchantment cost and success rules.
 *
 * Sources (OpenMW 0.53.0, commit 2f7c6c034e7de7e652cb287db5704a5c0b7e874a):
 *   apps/openmw/mwmechanics/spellutil.cpp
 *     calcEffectCost / calcSpellCost / getTotalCost
 *     getEffectiveEnchantmentCastCost / getEnchantmentCharge / getPotionValue
 *     calcSpellBaseSuccessChance / getSpellSuccessChance
 *   apps/openmw/mwmechanics/creaturestats.cpp  (getFatigueTerm)
 *
 * The runtime supplies ESM-derived effect data. This module deliberately holds
 * no global store and performs no effect application; active-effect state and
 * world mutation belong to a later magic integration slice.
 */

#define MW_MAGIC_MAX_EFFECTS 16
#define MW_MAGIC_SCHOOL_COUNT 6

enum mw_magic_range {
    MW_MAGIC_RANGE_SELF = 0,
    MW_MAGIC_RANGE_TOUCH = 1,
    MW_MAGIC_RANGE_TARGET = 2
};

enum mw_magic_effect_flag {
    MW_MAGIC_EFFECT_TARGET_SKILL = 0x1,
    MW_MAGIC_EFFECT_TARGET_ATTRIBUTE = 0x2,
    MW_MAGIC_EFFECT_NO_DURATION = 0x4,
    MW_MAGIC_EFFECT_NO_MAGNITUDE = 0x8,
    MW_MAGIC_EFFECT_HARMFUL = 0x10,
    MW_MAGIC_EFFECT_CONTINUOUS_VFX = 0x20,
    MW_MAGIC_EFFECT_CAST_SELF = 0x40,
    MW_MAGIC_EFFECT_CAST_TOUCH = 0x80,
    MW_MAGIC_EFFECT_CAST_TARGET = 0x100,
    MW_MAGIC_EFFECT_ALLOW_SPELLMAKING = 0x200,
    MW_MAGIC_EFFECT_ALLOW_ENCHANTING = 0x400,
    MW_MAGIC_EFFECT_NEGATIVE_LIGHT = 0x800,
    MW_MAGIC_EFFECT_APPLIED_ONCE = 0x1000,
    MW_MAGIC_EFFECT_STEALTH = 0x2000,
    MW_MAGIC_EFFECT_NONRECASTABLE = 0x4000,
    MW_MAGIC_EFFECT_ILLEGAL_DAEDRA = 0x8000,
    MW_MAGIC_EFFECT_UNREFLECTABLE = 0x10000,
    MW_MAGIC_EFFECT_CASTER_LINKED = 0x20000
};

enum mw_magic_cost_method {
    MW_MAGIC_COST_GAME_SPELL = 0,
    MW_MAGIC_COST_PLAYER_SPELL = 1,
    MW_MAGIC_COST_GAME_ENCHANTMENT = 2,
    MW_MAGIC_COST_GAME_POTION = 3
};

enum mw_magic_spell_type {
    MW_MAGIC_SPELL = 0,
    MW_MAGIC_ABILITY = 1,
    MW_MAGIC_BLIGHT = 2,
    MW_MAGIC_DISEASE = 3,
    MW_MAGIC_CURSE = 4,
    MW_MAGIC_POWER = 5
};

enum mw_magic_spell_flag {
    MW_MAGIC_SPELL_AUTOCALC = 1,
    MW_MAGIC_SPELL_PC_START = 2,
    MW_MAGIC_SPELL_ALWAYS = 4
};

enum mw_magic_enchantment_type {
    MW_MAGIC_ENCHANT_CAST_ONCE = 0,
    MW_MAGIC_ENCHANT_WHEN_STRIKES = 1,
    MW_MAGIC_ENCHANT_WHEN_USED = 2,
    MW_MAGIC_ENCHANT_CONSTANT_EFFECT = 3
};

enum mw_magic_enchantment_flag {
    MW_MAGIC_ENCHANT_AUTOCALC = 1
};

typedef struct mw_magic_effect_info {
    /* ESM MAGIC EFFECT MEDT fields used by the cost rules. */
    uint32_t flags;
    float base_cost;
    /* School index 0..5 (Alteration, Conjuration, Destruction, Illusion,
       Mysticism, Restoration) or -1 when unknown. */
    int32_t school;
} mw_magic_effect_info;

typedef struct mw_magic_effect {
    /* ESM ENAM fields. */
    int32_t range;
    int32_t area;
    int32_t duration;
    int32_t magnitude_min;
    int32_t magnitude_max;
} mw_magic_effect;

typedef struct mw_magic_effect_list {
    uint32_t count;
    mw_magic_effect effects[MW_MAGIC_MAX_EFFECTS];
    mw_magic_effect_info info[MW_MAGIC_MAX_EFFECTS];
} mw_magic_effect_list;

/* OpenMW calcEffectCost. `effect_cost_mult` is fEffectCostMult and
   `alchemy_mod` is iAlchemyMod. Returns 0 for invalid input. */
float mw_magic_effect_cost(const mw_magic_effect *effect,
                           const mw_magic_effect_info *info,
                           int method, float effect_cost_mult,
                           float alchemy_mod);

/* OpenMW getTotalCost. Target-range effects cost 1.5x each. */
float mw_magic_total_cost(const mw_magic_effect_list *list, int method,
                          float effect_cost_mult, float alchemy_mod);

/* OpenMW calcSpellCost: autocalc spells use the computed total, otherwise the
   stored SPDT cost. */
int mw_magic_spell_cost(uint32_t autocalc, int32_t stored_cost,
                        const mw_magic_effect_list *list,
                        float effect_cost_mult);

/* OpenMW getEnchantmentCharge. `charge_multipliers` is indexed by enchantment
   type and corresponds to iMagicItemChargeOnce/Strike/Use/Const. */
int mw_magic_enchantment_charge(uint32_t autocalc, int32_t stored_charge,
                                int32_t enchantment_type,
                                const mw_magic_effect_list *list,
                                float effect_cost_mult,
                                const int32_t charge_multipliers[4]);

/* OpenMW getEffectiveEnchantmentCastCost for an already-computed cost. */
int mw_magic_effective_enchantment_cast_cost(float cast_cost,
                                             int32_t enchant_skill);

/* OpenMW getEffectiveEnchantmentCastCost for an enchantment record. */
int mw_magic_enchantment_cast_cost(uint32_t autocalc, int32_t stored_cost,
                                   const mw_magic_effect_list *list,
                                   int32_t enchant_skill,
                                   float effect_cost_mult);

/* OpenMW getPotionValue. */
int mw_magic_potion_value(uint32_t autocalc, int32_t stored_value,
                          const mw_magic_effect_list *list,
                          float effect_cost_mult, float alchemy_mod);

/* OpenMW CreatureStats::getFatigueTerm. */
float mw_magic_fatigue_term(float current, float maximum,
                            float fatigue_base, float fatigue_mult);

/* OpenMW calcSpellBaseSuccessChance. `school_skills` holds the actor's skill
   values in school-index order; `spell_cost` is calcSpellCost's result.
   `effective_school` receives the chosen school or -1. */
float mw_magic_base_success_chance(const mw_magic_effect_list *list,
                                   const float school_skills[MW_MAGIC_SCHOOL_COUNT],
                                   float willpower, float luck,
                                   int32_t spell_cost,
                                   int32_t *effective_school,
                                   float effect_cost_mult);

/* OpenMW getSpellSuccessChance. `fatigue_term` is
   mw_magic_fatigue_term's result; `sound_magnitude` is the active Sound
   effect magnitude (subtracted from the base chance). */
float mw_magic_success_chance(const mw_magic_effect_list *list,
                              const float school_skills[MW_MAGIC_SCHOOL_COUNT],
                              float willpower, float luck,
                              int32_t spell_type, uint32_t spell_flags,
                              int32_t spell_cost,
                              int power_available, int godmode, int silenced,
                              float sound_magnitude, float fatigue_term,
                              int32_t current_magicka,
                              int cap, int check_magicka,
                              int32_t *effective_school,
                              float effect_cost_mult);

#endif
