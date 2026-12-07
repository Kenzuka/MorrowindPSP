#include "components/magic/active.h"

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
    mw_magic_active_list list;
    mw_player_stats stats = make_stats();

    memset(&list, 0, sizeof(list));
    assert(mw_magic_active_add(&list, MW_MAGIC_EFFECT_RESTORE_HEALTH, 2, 3.0f));
    assert(list.count == 1);
    assert(mw_magic_active_add(&list, MW_MAGIC_EFFECT_UNSUPPORTED, 2, 3.0f) == 0);
    assert(mw_magic_active_add(&list, MW_MAGIC_EFFECT_RESTORE_HEALTH, 0, 3.0f) == 0);
    assert(mw_magic_active_add(&list, MW_MAGIC_EFFECT_RESTORE_HEALTH, 2, 0.0f) == 0);

    assert(mw_magic_active_advance(&list, &stats, 0.5f) == 0);
    assert(stats.health == 40);
    assert(mw_magic_active_advance(&list, &stats, 0.5f) == 1);
    assert(stats.health == 42);
    assert(mw_magic_active_advance(&list, &stats, 2.0f) == 2);
    assert(stats.health == 46);
    assert(list.count == 0);

    memset(&list, 0, sizeof(list));
    assert(mw_magic_active_add(&list, MW_MAGIC_EFFECT_RESTORE_HEALTH, 100, 2.0f));
    assert(mw_magic_active_advance(&list, &stats, 2.0f) == 1);
    assert(stats.health == 100);
    assert(list.count == 0);

    memset(&list, 0, sizeof(list));
    stats = make_stats();
    assert(mw_magic_active_add(&list, MW_MAGIC_EFFECT_DAMAGE_HEALTH, 3, 2.0f));
    assert(mw_magic_active_advance(&list, &stats, 1.0f) == 1);
    assert(stats.health == 37);
    assert(mw_magic_active_advance(&list, &stats, 1.0f) == 1);
    assert(stats.health == 34);
    assert(list.count == 0);

    memset(&list, 0, sizeof(list));
    assert(mw_magic_active_add(&list, MW_MAGIC_EFFECT_RESTORE_MAGICKA, 1, 10.0f));
    assert(mw_magic_active_add(&list, MW_MAGIC_EFFECT_DAMAGE_FATIGUE, 1, 10.0f));
    assert(mw_magic_active_advance(&list, &stats, 2.0f) == 4);
    assert(stats.magicka == 22);
    assert(stats.fatigue == 3);
    assert(list.count == 2);

    mw_magic_active_clear(&list);
    assert(list.count == 0);
    return 0;
}
