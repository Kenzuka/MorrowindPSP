#include "components/magic/spell.h"

#include <assert.h>
#include <math.h>
#include <string.h>

static int nearly_equal(float left, float right)
{
    return fabsf(left - right) < 0.0005f;
}

static void make_single_effect(mw_magic_effect_list *list)
{
    memset(list, 0, sizeof(*list));
    list->count = 1;
    list->effects[0].range = MW_MAGIC_RANGE_SELF;
    list->effects[0].area = 0;
    list->effects[0].duration = 10;
    list->effects[0].magnitude_min = 5;
    list->effects[0].magnitude_max = 10;
    list->info[0].flags = 0;
    list->info[0].base_cost = 10.0f;
    list->info[0].school = 2;
}

int main(void)
{
    mw_magic_effect_list list;
    float skills[MW_MAGIC_SCHOOL_COUNT] = {0};
    int32_t school = -99;

    /* calcEffectCost for one 5-10 magnitude, 10 second, base-cost 10 effect. */
    make_single_effect(&list);
    assert(nearly_equal(mw_magic_effect_cost(&list.effects[0], &list.info[0],
        MW_MAGIC_COST_GAME_SPELL, 1.0f, 1.0f), 75.0f));
    assert(nearly_equal(mw_magic_effect_cost(&list.effects[0], &list.info[0],
        MW_MAGIC_COST_PLAYER_SPELL, 1.0f, 1.0f), 83.0f));
    assert(nearly_equal(mw_magic_effect_cost(&list.effects[0], &list.info[0],
        MW_MAGIC_COST_GAME_ENCHANTMENT, 1.0f, 1.0f), 75.0f));
    assert(nearly_equal(mw_magic_effect_cost(&list.effects[0], &list.info[0],
        MW_MAGIC_COST_GAME_POTION, 1.0f, 0.5f), 37.75f));
    assert(nearly_equal(mw_magic_total_cost(&list, MW_MAGIC_COST_GAME_SPELL,
        1.0f, 1.0f), 75.0f));

    list.effects[0].range = MW_MAGIC_RANGE_TARGET;
    assert(nearly_equal(mw_magic_total_cost(&list, MW_MAGIC_COST_GAME_SPELL,
        1.0f, 1.0f), 112.5f));
    list.effects[0].range = MW_MAGIC_RANGE_SELF;

    /* AppliedOnce skips the minimum-duration clamp. */
    list.info[0].flags = MW_MAGIC_EFFECT_APPLIED_ONCE;
    list.effects[0].duration = 0;
    assert(nearly_equal(mw_magic_effect_cost(&list.effects[0], &list.info[0],
        MW_MAGIC_COST_GAME_SPELL, 1.0f, 1.0f), 0.0f));
    list.info[0].flags = MW_MAGIC_EFFECT_APPLIED_ONCE
        | MW_MAGIC_EFFECT_NO_DURATION;
    assert(nearly_equal(mw_magic_effect_cost(&list.effects[0], &list.info[0],
        MW_MAGIC_COST_GAME_SPELL, 1.0f, 1.0f), 7.5f));
    list.info[0].flags = 0;
    list.effects[0].duration = 10;

    /* NoMagnitude forces the magnitude term to one. */
    list.info[0].flags = MW_MAGIC_EFFECT_NO_MAGNITUDE;
    assert(nearly_equal(mw_magic_effect_cost(&list.effects[0], &list.info[0],
        MW_MAGIC_COST_GAME_SPELL, 1.0f, 1.0f), 10.0f));
    list.info[0].flags = 0;

    /* calcSpellCost uses the stored cost unless autocalc is set. */
    assert(mw_magic_spell_cost(1, 0, &list, 1.0f) == 75);
    assert(mw_magic_spell_cost(0, 42, &list, 1.0f) == 42);

    /* getEnchantmentCharge multipliers are indexed by enchantment type. */
    {
        const int32_t multipliers[4] = {10, 20, 30, 40};
        assert(mw_magic_enchantment_charge(1, 0, MW_MAGIC_ENCHANT_CAST_ONCE,
            &list, 1.0f, multipliers) == 750);
        assert(mw_magic_enchantment_charge(1, 0,
            MW_MAGIC_ENCHANT_CONSTANT_EFFECT, &list, 1.0f, multipliers) == 3000);
        assert(mw_magic_enchantment_charge(0, 17, MW_MAGIC_ENCHANT_WHEN_USED,
            &list, 1.0f, multipliers) == 17);
    }

    /* getEffectiveEnchantmentCastCost. */
    assert(mw_magic_effective_enchantment_cast_cost(100.0f, 10) == 100);
    assert(mw_magic_effective_enchantment_cast_cost(100.0f, 60) == 50);
    assert(mw_magic_effective_enchantment_cast_cost(100.0f, 0) == 110);
    assert(mw_magic_effective_enchantment_cast_cost(0.0f, 0) == 1);
    assert(mw_magic_effective_enchantment_cast_cost(1.0f, 0) == 1);
    assert(mw_magic_enchantment_cast_cost(1, 0, &list, 10, 1.0f) == 75);
    assert(mw_magic_enchantment_cast_cost(0, 50, &list, 60, 1.0f) == 25);

    /* getPotionValue rounds the computed GamePotion cost. */
    assert(mw_magic_potion_value(1, 0, &list, 1.0f, 0.5f) == 38);
    assert(mw_magic_potion_value(0, 12, &list, 1.0f, 0.5f) == 12);

    /* getFatigueTerm uses fFatigueBase - fFatigueMult * (1 - normalised). */
    assert(nearly_equal(mw_magic_fatigue_term(50.0f, 100.0f, 1.25f, 0.5f),
        1.0f));
    assert(nearly_equal(mw_magic_fatigue_term(0.0f, 100.0f, 1.25f, 0.5f),
        0.75f));
    assert(nearly_equal(mw_magic_fatigue_term(0.0f, 0.0f, 1.25f, 0.5f),
        1.25f));

    /* calcSpellBaseSuccessChance: 80 - 75 + 8 + 5 = 18. */
    skills[2] = 40.0f;
    assert(nearly_equal(mw_magic_base_success_chance(&list, skills,
        40.0f, 50.0f, 75, &school, 1.0f), 18.0f));
    assert(school == 2);

    /* A more expensive off-school effect selects the lower effective school. */
    list.count = 2;
    list.effects[1].range = MW_MAGIC_RANGE_SELF;
    list.effects[1].area = 0;
    list.effects[1].duration = 5;
    list.effects[1].magnitude_min = 1;
    list.effects[1].magnitude_max = 1;
    list.info[1].flags = 0;
    list.info[1].base_cost = 100.0f;
    list.info[1].school = 0;
    skills[0] = 10.0f;
    assert(nearly_equal(mw_magic_base_success_chance(&list, skills,
        40.0f, 50.0f, 75, &school, 1.0f), -42.0f));
    assert(school == 0);

    /* getSpellSuccessChance ordering and cap behavior. */
    make_single_effect(&list);
    skills[0] = 0.0f;
    skills[2] = 40.0f;
    assert(nearly_equal(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_SPELL, 0, 75, 1, 0, 0, 0.0f, 0.75f, 200, 1, 1,
        &school, 1.0f), 13.5f));
    assert(nearly_equal(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_SPELL, 0, 75, 1, 0, 0, 0.0f, 0.75f, 200, 1, 1,
        &school, 1.0f), 13.5f));
    assert(nearly_equal(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_SPELL, 0, 75, 1, 0, 0, 10.0f, 0.75f, 200, 1, 1,
        &school, 1.0f), 6.0f));

    /* God mode wins before silence and type handling. */
    assert(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_SPELL, 0, 75, 1, 1, 1, 0.0f, 0.75f, 200, 1, 1,
        &school, 1.0f) == 100.0f);
    assert(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_SPELL, 0, 75, 1, 0, 1, 0.0f, 0.75f, 200, 1, 1,
        &school, 1.0f) == 0.0f);

    /* Power availability, non-spell types, and the magicka gate. */
    assert(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_POWER, 0, 75, 0, 0, 0, 0.0f, 0.75f, 200, 1, 1,
        &school, 1.0f) == 0.0f);
    assert(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_POWER, 0, 75, 1, 0, 0, 0.0f, 0.75f, 200, 1, 1,
        &school, 1.0f) == 100.0f);
    assert(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_ABILITY, 0, 75, 1, 0, 0, 0.0f, 0.75f, 200, 1, 1,
        &school, 1.0f) == 100.0f);
    assert(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_SPELL, 0, 75, 1, 0, 0, 0.0f, 0.75f, 50, 1, 1,
        &school, 1.0f) == 0.0f);
    assert(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_SPELL, MW_MAGIC_SPELL_ALWAYS, 75, 1, 0, 0, 0.0f, 0.75f,
        50, 1, 1, &school, 1.0f) == 0.0f);
    assert(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_SPELL, MW_MAGIC_SPELL_ALWAYS, 75, 1, 0, 0, 0.0f, 0.75f,
        200, 1, 1, &school, 1.0f) == 100.0f);

    /* An uncapped result above 100 is preserved; the capped result is 100. */
    skills[2] = 100.0f;
    assert(nearly_equal(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_SPELL, 0, 75, 1, 0, 0, 0.0f, 0.75f, 200, 0, 1,
        &school, 1.0f), 103.5f));
    assert(mw_magic_success_chance(&list, skills, 40.0f, 50.0f,
        MW_MAGIC_SPELL, 0, 75, 1, 0, 0, 0.0f, 0.75f, 200, 1, 1,
        &school, 1.0f) == 100.0f);

    return 0;
}
