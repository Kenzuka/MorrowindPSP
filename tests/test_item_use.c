#include "components/items/use.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
    mw_player_stats stats;
    mw_itm1_info potion;
    memset(&stats, 0, sizeof(stats));
    memset(&potion, 0, sizeof(potion));
    stats.health = 20;
    stats.health_max = 100;
    stats.magicka = 5;
    stats.magicka_max = 40;
    stats.fatigue = 90;
    stats.fatigue_max = 100;
    potion.effect_count = 4;
    potion.effects[0] = (mw_itm1_effect){ 75, 5, 2, 4 };
    potion.effects[1] = (mw_itm1_effect){ 76, 2, 3, 3 };
    potion.effects[2] = (mw_itm1_effect){ 77, 0, 20, 20 };
    potion.effects[3] = (mw_itm1_effect){ 14, 8, 10, 10 };
    if (mw_item_apply_potion(&stats, &potion) != 3
        || stats.health != 35 || stats.magicka != 11 || stats.fatigue != 100) {
        fprintf(stderr, "potion restoration did not apply or clamp correctly\n");
        return 1;
    }
    potion.effect_count = 1;
    potion.effects[0] = (mw_itm1_effect){ 14, 0, 5, 5 };
    if (mw_item_apply_potion(&stats, &potion) != 0) {
        fprintf(stderr, "unsupported potion effect was reported as applied\n");
        return 1;
    }
    puts("Potion restoration and limits passed");
    return 0;
}
