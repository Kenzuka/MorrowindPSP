#include "components/player/stats.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

int main(void)
{
    mw_player_stats stats;
    float fraction = 0.0f;
    int i;
    memset(&stats, 0, sizeof(stats));
    stats.attributes[5] = 40;
    stats.attributes[0] = 50;
    stats.attributes[4] = 50;
    stats.skills[8] = 25;
    stats.skills[20] = 30;
    stats.fatigue = 20;
    stats.fatigue_max = 100;

    if (mw_player_stats_normalized_encumbrance(&stats, 125.0f, 5.0f) != 0.5f
        || mw_player_stats_normalized_encumbrance(&stats, 300.0f, 5.0f) != 1.2f
        || mw_player_stats_normalized_encumbrance(&stats, 1.0f, 0.0f) != 0.0f) {
        fprintf(stderr, "Strength-based carry capacity calculation failed\n");
        return 1;
    }

    for (i = 0; i < 10; ++i)
        mw_player_stats_restore_fatigue(&stats, 0.1f, 2.5f, 0.02f, &fraction);
    if (stats.fatigue != 23) {
        fprintf(stderr, "Expected 3 fatigue after one second; got %d\n", stats.fatigue);
        return 1;
    }
    mw_player_stats_restore_fatigue(&stats, 100.0f, 2.5f, 0.02f, &fraction);
    if (stats.fatigue != stats.fatigue_max || fraction != 0.0f) {
        fprintf(stderr, "Fatigue restoration did not clamp at maximum\n");
        return 1;
    }
    if (mw_player_stats_movement_speed(&stats, 0, 100.0f, 200.0f,
                                       1.75f, 1.0f, 0.0f, 0.3f) != 150.0f
        || mw_player_stats_movement_speed(&stats, 1, 100.0f, 200.0f,
                                           1.75f, 1.0f, 0.0f, 0.3f) != 300.0f
        || mw_player_stats_movement_speed(&stats, 0, 200.0f, 100.0f,
                                           1.75f, 1.0f, 0.0f, 0.3f) != 0.0f
        || mw_player_stats_movement_speed(&stats, 0, 100.0f, 200.0f,
                                           1.75f, 1.0f, 0.5f, 0.3f) != 127.5f
        || mw_player_stats_movement_speed(&stats, 0, 100.0f, 200.0f,
                                           1.75f, 1.0f, 1.01f, 0.3f) != 0.0f) {
        fprintf(stderr, "OpenMW movement speed rules failed\n");
        return 1;
    }
    {
        float jump = mw_player_stats_jump_speed(&stats, 0.5f, 0, 0.0f, 1.0f,
            128.0f, 4.0f, 0.5f, 1.0f, 1.0f);
        float run_jump = mw_player_stats_jump_speed(&stats, 0.5f, 1, 0.0f, 1.0f,
            128.0f, 4.0f, 0.5f, 1.0f, 1.5f);
        if (fabsf(jump - (144.0f + 8.96f * 69.99125f) / 3.0f) > 0.001f
            || fabsf(run_jump - (216.0f + 8.96f * 69.99125f) / 3.0f) > 0.001f
            || fabsf(mw_player_stats_jump_air_control(&stats, 0.5f, 0.5f)
                     - 0.65f) > 0.001f
            || mw_player_stats_jump_air_control(&stats, 0.9f, 1.0f) != 1.0f
            || mw_player_stats_jump_air_control(&stats, 0.1f, -1.0f) != 0.0f
            || mw_player_stats_jump_speed(&stats, 1.01f, 1, 0.0f, 1.0f,
                128.0f, 4.0f, 0.5f, 1.0f, 1.0f) != 0.0f) {
            fprintf(stderr, "OpenMW jump formula or air-control rule failed\n");
            return 1;
        }
    }
    stats.fatigue = 50;
    fraction = 0.0f;
    for (i = 0; i < 10; ++i)
        mw_player_stats_apply_run_fatigue(&stats, 1, 0.1f, 1.0f,
                                           0.0f, 5.0f, 2.0f, &fraction);
    if (stats.fatigue != 45 || fraction < -0.001f || fraction > 0.001f) {
        fprintf(stderr, "Expected 5 fatigue run cost per second; got %d\n", stats.fatigue);
        return 1;
    }
    mw_player_stats_apply_run_fatigue(&stats, 1, 1.0f, 1.0f,
                                       1.01f, 5.0f, 2.0f, &fraction);
    if (stats.fatigue != 45) {
        fprintf(stderr, "Over-capacity running should not add movement fatigue cost\n");
        return 1;
    }
    stats.fatigue = 50;
    fraction = 0.0f;
    for (i = 0; i < 10; ++i)
        mw_player_stats_apply_movement_fatigue(&stats, 0.1f, 1.0f,
            0.5f, 2.5f, 4.0f, &fraction);
    if (stats.fatigue != 46 || fraction < -0.501f || fraction > -0.499f) {
        fprintf(stderr, "Swimming movement fatigue did not preserve fractions\n");
        return 1;
    }
    stats.fatigue = 100;
    fraction = 0.0f;
    mw_player_stats_apply_fatigue_cost(&stats, 30.0f, 10.0f, 0.5f, &fraction);
    if (stats.fatigue != 65 || fraction != 0.0f) {
        fprintf(stderr, "Expected jump fatigue cost to include encumbrance\n");
        return 1;
    }
    puts("Player movement and fatigue rules passed");
    return 0;
}
