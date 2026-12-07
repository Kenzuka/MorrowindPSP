#include "components/combat/combat.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    assert(fabsf(mw_combat_fatigue_term(100, 100) - 1.25f) < 0.0001f);
    assert(fabsf(mw_combat_fatigue_term(0, 100) - 0.75f) < 0.0001f);
    assert(mw_combat_hit_chance(50, 50, 50, 100, 100,
                                0, 0, 100, 100, 0, 0) == 81);
    /* OpenMW does not clamp the threshold: 0 - (30 * 1.25 + 100). */
    assert(mw_combat_hit_chance(0, 0, 0, 0, 100,
                                100, 100, 100, 100, 100, 0) == -138);

    /* Full getHitChance: Fortify Attack and Blind cancel, then Chameleon and
       Invisibility add fCombatInvisoMult-scaled defense, capped at 100 each. */
    assert(fabsf(mw_combat_hit_chance_ex(50, 50, 50, 100, 100,
        20, 5, 50, 50, 100, 100, 0, 0.0f, 0.0f, 0.5f, 0, 0, 0)
        - 78.0f) < 0.0001f);
    /* Evasion is 15 * 1.25 = 18.75; Chameleon 20 and Invisibility 10 add
       10 + 5 defense at fCombatInvisoMult 0.5. */
    assert(fabsf(mw_combat_hit_chance_ex(50, 50, 50, 100, 100,
        0, 0, 50, 50, 100, 100, 0, 20.0f, 10.0f, 0.5f, 0, 0, 0)
        - 48.0f) < 0.0001f);
    assert(fabsf(mw_combat_hit_chance_ex(50, 50, 50, 100, 100,
        0, 0, 50, 50, 100, 100, 0, 1000.0f, 1000.0f, 0.5f, 0, 0, 0)
        - (-138.0f)) < 0.0001f);
    /* Incapacitated or unaware victims lose evasion, but not invisibility. */
    assert(fabsf(mw_combat_hit_chance_ex(50, 50, 50, 100, 100,
        0, 0, 50, 50, 100, 100, 100, 20.0f, 10.0f, 0.5f, 1, 0, 0)
        - 66.0f) < 0.0001f);
    assert(fabsf(mw_combat_hit_chance_ex(50, 50, 50, 100, 100,
        0, 0, 50, 50, 100, 100, 100, 0.0f, 0.0f, 0.5f, 0, 1, 0)
        - 81.0f) < 0.0001f);
    assert(fabsf(mw_combat_hit_chance_ex(50, 50, 50, 100, 100,
        0, 0, 50, 50, 100, 100, 100, 0.0f, 0.0f, 0.5f, 0, 0, 1)
        - 81.0f) < 0.0001f);
    /* Negative victim fatigue skips the entire defense term, as OpenMW does. */
    assert(fabsf(mw_combat_hit_chance_ex(50, 50, 50, 100, 100,
        0, 0, 50, 50, -1, 100, 100, 20.0f, 10.0f, 0.5f, 0, 0, 0)
        - 81.0f) < 0.0001f);
    /* Sanctuary is capped at 100; roundf(-18.75) is -19. */
    assert(fabsf(mw_combat_hit_chance_ex(50, 50, 50, 100, 100,
        0, 0, 0, 0, 100, 100, 150, 0.0f, 0.0f, 0.5f, 0, 0, 0)
        - (-19.0f)) < 0.0001f);
    assert(fabsf(mw_combat_unarmed_damage(40, 0.5f, 0.1f, 1.0f) - 22.0f) < 0.0001f);
    assert(fabsf(mw_combat_unarmed_damage(40, 2.0f, 0.1f, 1.0f) - 40.0f) < 0.0001f);
    assert(fabsf(mw_combat_weapon_damage(2, 10, 0.5f) - 6.0f) < 0.0001f);
    assert(fabsf(mw_combat_weapon_damage(2, 10, 2.0f) - 10.0f) < 0.0001f);
    assert(mw_combat_attack_kind(0.5f, 0.0f, 0) == 2);
    assert(mw_combat_attack_kind(0.0f, -0.5f, 0) == 1);
    /* OpenMW treats dominant backward movement as thrust too. */
    assert(mw_combat_attack_kind(-1.0f, 0.0f, 0) == 2);
    assert(mw_combat_attack_kind(0.3f, 0.3f, 0) == 0);
    assert(mw_combat_attack_kind(0.5f, 0.4f, 0) == 0);
    assert(mw_combat_attack_kind(0.0f, 1.0f, 1) == 0);
    assert(mw_combat_attack_kind(NAN, 1.0f, 0) == 0);
    assert(fabsf(mw_combat_charge_advance(0.0f, 0.1f, 1.0f) - 0.125f) < 0.0001f);
    assert(fabsf(mw_combat_charge_advance(0.25f, 0.1f, 2.0f) - 0.5f) < 0.0001f);
    assert(mw_combat_charge_advance(0.9f, 1.0f, 1.0f) == 1.0f);
    assert(mw_combat_charge_advance(0.25f, -1.0f, 1.0f) == 0.25f);
    assert(mw_combat_is_aggressive(100, 50, 0.0f, 20, 0.005f, 0.2f));
    assert(mw_combat_is_aggressive(100, 50, 768.0f, 20, 0.005f, 0.2f));
    assert(!mw_combat_is_aggressive(80, 50, 1.0f, 20, 0.005f, 0.2f));
    assert(mw_combat_is_aggressive(80, 0, 0.0f, 20, 0.005f, 0.2f));
    assert(!mw_combat_is_aggressive(100, 50, NAN, 20, 0.005f, 0.2f));
    assert(fabsf(mw_combat_unarmed_fatigue_cost(1.0f, 2.0f, 0.5f) - 2.0f) < 0.0001f);

    /* OpenMW blockMeleeAttack: still bonus, fatigue, and attacker skill. */
    assert(mw_combat_block_chance(50, 50, 50, 100, 100, 0, 0.5f,
                                  1.0f, 1.0f, 1.5f, 50, 50, 50, 100, 100,
                                  -50, 100) == 100);
    assert(mw_combat_block_chance(50, 50, 50, 100, 100, 1, 0.5f,
                                  1.0f, 1.0f, 1.5f, 50, 50, 50, 100, 100,
                                  -50, 100) == 40);
    assert(mw_combat_block_chance(50, 50, 50, 100, 100, 0, 0.5f,
                                  1.0f, 1.0f, 1.5f, 50, 50, 50, 100, 100,
                                  -50, 30) == 30);
    assert(mw_combat_block_chance(0, 0, 0, 100, 100, 0, 0.0f,
                                  1.0f, 0.0f, 1.0f, 100, 100, 100, 100, 100,
                                  0, 100) == 0);
    assert(fabsf(mw_combat_block_fatigue_cost(1.0f, 2.0f, 0.5f,
                                               0, 0.0f, 0.0f, 0.0f) - 2.0f)
           < 0.0001f);
    assert(fabsf(mw_combat_block_fatigue_cost(1.0f, 2.0f, 0.5f,
                                               1, 5.0f, 0.5f, 0.1f) - 2.25f)
           < 0.0001f);

    /* OpenMW damage resistance and weapon adjustments. */
    assert(mw_combat_is_normal_weapon(0, 0, 1));
    assert(!mw_combat_is_normal_weapon(0x01, 0, 1));
    assert(!mw_combat_is_normal_weapon(0x02, 0, 1));
    assert(!mw_combat_is_normal_weapon(0, 1, 1));
    assert(mw_combat_is_normal_weapon(0, 1, 0));
    assert(fabsf(mw_combat_resist_normal_weapon(100.0f, 0.5f, 0.2f) - 70.0f)
           < 0.0001f);
    assert(fabsf(mw_combat_resist_normal_weapon(100.0f, 1.5f, 0.1f) - 0.0f)
           < 0.0001f);
    assert(fabsf(mw_combat_adjust_weapon_damage(10.0f, 0.5f, 50,
                                                 0.5f, 0.1f) - 5.0f)
           < 0.0001f);
    assert(fabsf(mw_combat_apply_werewolf_damage_mult(10.0f, 1, 1, 1.5f)
                 - 15.0f) < 0.0001f);
    assert(fabsf(mw_combat_apply_werewolf_damage_mult(10.0f, 0, 1, 1.5f)
                 - 10.0f) < 0.0001f);
    assert(fabsf(mw_combat_knockdown_damage(10.0f, 1, 1.5f) - 15.0f)
           < 0.0001f);
    assert(fabsf(mw_combat_knockdown_damage(10.0f, 0, 1.5f) - 10.0f)
           < 0.0001f);
    /* Elemental shield: (50 + 10 + 5) * 1.25 = 81.25; 81.25 - 50 = 31.25;
       0.1 * 10 * (1 - 0.3125) = 0.6875. */
    assert(fabsf(mw_combat_elemental_shield_damage(10.0f, 50, 50, 50,
                                                    100.0f, 100.0f, 0.0f,
                                                    50.0f, 0.1f) - 0.6875f)
           < 0.0001f);
    assert(fabsf(mw_combat_elemental_shield_damage(10.0f, 50, 50, 50,
                                                    100.0f, 100.0f, 100.0f,
                                                    50.0f, 0.1f) - 0.0f)
           < 0.0001f);
    assert(fabsf(mw_combat_elemental_shield_damage(10.0f, 50, 50, 50,
                                                    0.0f, 100.0f, 0.0f,
                                                    50.0f, 0.1f) - 1.0f)
           < 0.0001f);
    puts("combat rules: ok");
    return 0;
}
