#include "components/player/ply1.h"
#include "components/player/stats.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    mw_ply1_file legacy, current;
    uint32_t race_index, class_index;
    unsigned int profiles = 0;
    int sex;

    if (argc != 3 || mw_ply1_open(&legacy, argv[1]) != MW_PLY1_OK
        || mw_ply1_open(&current, argv[2]) != MW_PLY1_OK
        || legacy.version != 1 || (current.version < 2 || current.version > 14)
        || legacy.race_count != current.race_count
        || legacy.class_count != current.class_count) {
        fprintf(stderr, "Expected matching legacy and current player packages\n");
        return 1;
    }

    for (race_index = 0; race_index < current.race_count; ++race_index) {
        mw_ply1_race old_race, new_race;
        if (mw_ply1_read_race(&legacy, race_index, &old_race) != MW_PLY1_OK
            || mw_ply1_read_race(&current, race_index, &new_race) != MW_PLY1_OK
            || !(new_race.flags & 1) || old_race.flags != (new_race.flags & 3)) {
            fprintf(stderr, "Mismatched flags for race %u\n", (unsigned int)race_index);
            return 1;
        }
        for (class_index = 0; class_index < current.class_count; ++class_index) {
            for (sex = 0; sex < 2; ++sex) {
                mw_player_stats old_stats, new_stats;
                if (!mw_player_stats_create(&old_stats, &legacy, race_index,
                                            class_index, sex, 1.0f)
                    || !mw_player_stats_create(&new_stats, &current, race_index,
                                               class_index, sex, 1.0f)
                    || memcmp(&old_stats, &new_stats, sizeof(old_stats)) != 0) {
                    fprintf(stderr, "Failed profile for race %u, class %u, sex %d\n",
                            (unsigned int)race_index, (unsigned int)class_index, sex);
                    return 1;
                }
                ++profiles;
            }
        }
    }
    printf("Player setup passed: %u profiles (PLY1 v%u)\n", profiles,
           (unsigned int)current.version);
    mw_ply1_close(&legacy);
    mw_ply1_close(&current);
    return 0;
}
