#include "components/magic/effects.h"

#include <assert.h>
#include <string.h>

static mw_player_stats make_stats(void)
{
    mw_player_stats stats;
    memset(&stats, 0, sizeof(stats));
    stats.health = 40;
    stats.health_max = 100;
    stats.magicka = 20;
    stats.magicka_max = 80;
    stats.fatigue = 5;
    stats.fatigue_max = 50;
    return stats;
}

int main(void)
{
    mw_player_stats stats = make_stats();

    assert(mw_magic_effect_kind_from_id("RestoreHealth")
        == MW_MAGIC_EFFECT_RESTORE_HEALTH);
    assert(mw_magic_effect_kind_from_id("FireDamage")
        == MW_MAGIC_EFFECT_DAMAGE_HEALTH);
    assert(mw_magic_effect_kind_from_id("DamageMagicka")
        == MW_MAGIC_EFFECT_DAMAGE_MAGICKA);
    assert(mw_magic_effect_kind_from_id("FortifyAttribute")
        == MW_MAGIC_EFFECT_UNSUPPORTED);
    assert(mw_magic_effect_kind_from_id(NULL)
        == MW_MAGIC_EFFECT_UNSUPPORTED);

    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_RESTORE_HEALTH, 30)
        == MW_MAGIC_APPLY_OK);
    assert(stats.health == 70);
    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_RESTORE_HEALTH, 50)
        == MW_MAGIC_APPLY_OK);
    assert(stats.health == 100);
    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_RESTORE_HEALTH, 1)
        == MW_MAGIC_APPLY_NO_EFFECT);
    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_RESTORE_HEALTH, 0)
        == MW_MAGIC_APPLY_UNSUPPORTED);

    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_RESTORE_MAGICKA, 10)
        == MW_MAGIC_APPLY_OK);
    assert(stats.magicka == 30);
    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_RESTORE_FATIGUE, 100)
        == MW_MAGIC_APPLY_OK);
    assert(stats.fatigue == 50);

    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_DAMAGE_HEALTH, 25)
        == MW_MAGIC_APPLY_OK);
    assert(stats.health == 75);
    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_DAMAGE_HEALTH, 1000)
        == MW_MAGIC_APPLY_OK);
    assert(stats.health == 0);
    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_DAMAGE_HEALTH, 1)
        == MW_MAGIC_APPLY_NO_EFFECT);

    stats = make_stats();
    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_DAMAGE_MAGICKA, 7)
        == MW_MAGIC_APPLY_OK);
    assert(stats.magicka == 13);
    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_DAMAGE_FATIGUE, 2)
        == MW_MAGIC_APPLY_OK);
    assert(stats.fatigue == 3);
    assert(mw_magic_apply_instant(&stats, MW_MAGIC_EFFECT_UNSUPPORTED, 5)
        == MW_MAGIC_APPLY_UNSUPPORTED);
    assert(mw_magic_apply_instant(NULL, MW_MAGIC_EFFECT_RESTORE_HEALTH, 5)
        == MW_MAGIC_APPLY_UNSUPPORTED);

    assert(mw_magic_roll_magnitude(1, 5, 0) == 1);
    assert(mw_magic_roll_magnitude(1, 5, 4) == 5);
    assert(mw_magic_roll_magnitude(1, 5, 5) == 1);
    assert(mw_magic_roll_magnitude(5, 1, 2) == 3);
    assert(mw_magic_roll_magnitude(3, 3, 99) == 3);
    return 0;
}
