#include "components/esm3/reader.h"
#include "components/magic/effects.h"
#include "components/magic/spell.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int nearly_equal(float left, float right)
{
    return fabsf(left - right) < 0.0005f;
}

int main(int argc, char **argv)
{
    mw_esm3_index index = {0};
    mw_esm3_magic_effect_record effect;
    mw_esm3_spell_record spell;
    mw_esm3_enchantment_record enchantment;
    mw_magic_effect_list list;
    float skills[MW_MAGIC_SCHOOL_COUNT] = {0};
    int32_t effective_school = -1;
    int32_t cost;

    assert(argc == 3);
    assert(mw_esm3_content_list_open(&index, argv[1], argv[2]) == MW_ESM3_OK);

    assert(mw_esm3_index_find_magic_effect(&index, "FireDamage",
        &effect) == MW_ESM3_OK);
    assert(effect.effect_index == 14);
    assert(effect.school == 2);
    assert(nearly_equal(effect.base_cost, 10.0f));
    /* OpenMW applies its hardcoded flags for legacy MGEF records. */
    assert(effect.flags == 0x1f0u);
    assert(mw_esm3_index_find_magic_effect(&index, "unknown_effect",
        &effect) == MW_ESM3_INDEX_NOT_FOUND);

    assert(mw_esm3_index_find_spell(&index, "test_spell", &spell)
        == MW_ESM3_OK);
    assert(strcmp(spell.name, "Fixture Spell") == 0);
    assert(spell.type == MW_MAGIC_SPELL);
    assert(spell.cost == 150);
    assert(spell.flags == MW_MAGIC_SPELL_AUTOCALC);
    assert(spell.effect_count == 2);
    assert(spell.effects[0].effect_index == 14);
    assert(strcmp(spell.effects[0].effect_id, "FireDamage") == 0);
    assert(spell.effects[0].range == MW_MAGIC_RANGE_SELF);
    assert(spell.effects[0].duration == 10);
    assert(spell.effects[0].magnitude_min == 5);
    assert(spell.effects[0].magnitude_max == 10);
    assert(spell.effects[1].range == MW_MAGIC_RANGE_TARGET);
    assert(spell.effects[1].area == 5);
    assert(spell.effects[1].duration == 4);
    assert(spell.effects[1].magnitude_min == 1);
    assert(spell.effects[1].magnitude_max == 3);

    /* A later plugin's deletion removes an earlier definition. */
    assert(mw_esm3_index_find_spell(&index, "gone_spell", &spell)
        == MW_ESM3_INDEX_NOT_FOUND);
    assert(mw_esm3_index_find_spell(&index, "absent_spell", &spell)
        == MW_ESM3_INDEX_NOT_FOUND);

    assert(mw_esm3_index_find_enchantment(&index, "test_enchant",
        &enchantment) == MW_ESM3_OK);
    assert(enchantment.type == MW_MAGIC_ENCHANT_CAST_ONCE);
    assert(enchantment.flags == MW_MAGIC_ENCHANT_AUTOCALC);
    assert(enchantment.effect_count == 1);
    assert(enchantment.effects[0].duration == 10);

    {
        mw_esm3_race_record race;
        assert(mw_esm3_index_find_race(&index, "test_race", &race)
            == MW_ESM3_OK);
        assert(strcmp(race.name, "Test Race") == 0);
        assert(race.power_count == 1);
        assert(strcmp(race.powers[0], "test_spell") == 0);
        assert(mw_esm3_index_find_spell(&index, race.powers[0], &spell)
            == MW_ESM3_OK);
        assert(mw_magic_effect_kind_from_id(spell.effects[0].effect_id)
            == MW_MAGIC_EFFECT_DAMAGE_HEALTH);
        assert(mw_esm3_index_find_race(&index, "absent_race", &race)
            == MW_ESM3_INDEX_NOT_FOUND);
    }

    {
        mw_esm3_birthsign_record signs[4];
        uint32_t sign_count = 0;
        assert(mw_esm3_index_collect_birthsigns(&index, signs, 4,
            &sign_count) == MW_ESM3_OK);
        assert(sign_count == 2);
        assert(strcmp(signs[0].id, "test_sign") == 0);
        assert(strcmp(signs[0].name, "Overridden Sign") == 0);
        assert(signs[0].power_count == 1);
        assert(strcmp(signs[0].powers[0], "test_spell") == 0);
        assert(strcmp(signs[1].id, "other_sign") == 0);
        assert(strcmp(signs[1].name, "Other Sign") == 0);
        assert(signs[1].power_count == 0);
        assert(mw_esm3_index_collect_birthsigns(&index, signs, 1,
            &sign_count) == MW_ESM3_LIMIT);
    }

    /* Feed the parsed records into the portable rules. */
    memset(&list, 0, sizeof(list));
    assert(mw_esm3_index_find_spell(&index, "test_spell", &spell)
        == MW_ESM3_OK);
    assert(mw_esm3_index_find_magic_effect(&index, "FireDamage",
        &effect) == MW_ESM3_OK);
    list.count = spell.effect_count;
    for (uint32_t i = 0; i < spell.effect_count; ++i) {
        list.effects[i].range = spell.effects[i].range;
        list.effects[i].area = spell.effects[i].area;
        list.effects[i].duration = spell.effects[i].duration;
        list.effects[i].magnitude_min = spell.effects[i].magnitude_min;
        list.effects[i].magnitude_max = spell.effects[i].magnitude_max;
        list.info[i].flags = effect.flags;
        list.info[i].base_cost = effect.base_cost;
        list.info[i].school = effect.school;
    }
    cost = mw_magic_spell_cost(spell.flags & MW_MAGIC_SPELL_AUTOCALC,
                               spell.cost, &list, 1.0f);
    assert(cost == 91);

    skills[2] = 40.0f;
    assert(nearly_equal(mw_magic_base_success_chance(&list, skills,
        40.0f, 50.0f, cost, &effective_school, 1.0f), 2.0f));
    assert(effective_school == 2);

    {
        const int32_t multipliers[4] = {10, 20, 30, 40};
        mw_magic_effect_list enchantment_list;
        memset(&enchantment_list, 0, sizeof(enchantment_list));
        enchantment_list.count = enchantment.effect_count;
        enchantment_list.effects[0].range = enchantment.effects[0].range;
        enchantment_list.effects[0].area = enchantment.effects[0].area;
        enchantment_list.effects[0].duration = enchantment.effects[0].duration;
        enchantment_list.effects[0].magnitude_min =
            enchantment.effects[0].magnitude_min;
        enchantment_list.effects[0].magnitude_max =
            enchantment.effects[0].magnitude_max;
        enchantment_list.info[0].flags = effect.flags;
        enchantment_list.info[0].base_cost = effect.base_cost;
        enchantment_list.info[0].school = effect.school;
        assert(mw_magic_enchantment_charge(
            enchantment.flags & MW_MAGIC_ENCHANT_AUTOCALC,
            enchantment.charge, enchantment.type, &enchantment_list,
            1.0f, multipliers) == 750);
    }

    mw_esm3_index_close(&index);
    return 0;
}
