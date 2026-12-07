/* Named VM instances round-trip through SAV1 v21.
 *
 * Build the new reader and check the v21 round-trip:
 *   cc -std=c99 -Wall -Wextra -Werror -I src tests/test_sav1_script_instances.c \
 *     src/components/save/sav1.c src/components/items/inventory.c \
 *     src/components/player/stats.c src/components/player/ply1.c -lm \
 *     -o /tmp/test_sav1_script_instances
 *
 * Build the pre-change writer from HEAD's sav1.c/sav1.h placed in
 * /tmp/sav_old/components/save/ and compile it with -DMW_SAV1_LEGACY_WRITER to
 * produce a version-20 save. Pass that file to the new reader:
 *   /tmp/test_sav1_script_instances /tmp/mwpsp-legacy-v20.sav
 */
#include "components/save/sav1.h"

#include <stdio.h>
#include <string.h>

#ifdef MW_SAV1_LEGACY_WRITER
static int write_legacy(const char *path)
{
    static mw_sav1_script_instance instances[1];
    static mw_sav1_actor_state actors[1];
    mw_sav1_state state;
    mw_sav1_journal_quest quests[1];
    mw_sav1_journal_entry entries[1];
    char topics[1][MW_SAV1_CELL_CAPACITY];
    char talked[1][MW_SAV1_CELL_CAPACITY];
    mw_sav1_container_state containers[1];
    uint32_t quest_count = 0, entry_count = 0, topic_count = 0, talked_count = 0;
    uint32_t instance_count = 1, actor_count = 0, container_count = 0;
    memset(&state, 0, sizeof(state));
    state.player.level = 1;
    memset(instances, 0, sizeof(instances));
    memset(actors, 0, sizeof(actors));
    memset(containers, 0, sizeof(containers));
    memset(quests, 0, sizeof(quests));
    memset(entries, 0, sizeof(entries));
    memset(topics, 0, sizeof(topics));
    memset(talked, 0, sizeof(talked));
    strcpy(state.cell_name, "Legacy Cell");
    strcpy(state.mesh_path, "cells/legacy/cell.pms");
    state.quests = quests;
    state.quest_count = &quest_count;
    state.journal_entries = entries;
    state.journal_entry_count = &entry_count;
    state.known_topics = topics;
    state.known_topic_count = &topic_count;
    state.talked_actors = talked;
    state.talked_actor_count = &talked_count;
    strcpy(instances[0].name, "@actor/guard");
    instances[0].local_count = 1;
    instances[0].active = 1;
    instances[0].locals[0] = 5.0f;
    state.script_instances = instances;
    state.script_instance_count = &instance_count;
    state.script_instance_capacity = 1;
    state.actors = actors;
    state.actor_count = &actor_count;
    state.actor_capacity = 1;
    state.containers = containers;
    state.container_count = &container_count;
    state.container_capacity = 1;
    return mw_sav1_write(path, &state) == MW_SAV1_OK;
}
#endif

#ifndef MW_SAV1_LEGACY_WRITER
static int read_and_check(const char *path, int expect_legacy)
{
    mw_sav1_state loaded;
    mw_sav1_journal_quest quests[1];
    mw_sav1_journal_entry entries[1];
    char topics[1][MW_SAV1_CELL_CAPACITY];
    char talked[1][MW_SAV1_CELL_CAPACITY];
    mw_sav1_script_instance instances[4];
    mw_sav1_actor_state actors[1];
    mw_sav1_container_state containers[1];
    uint32_t quest_count = 0, entry_count = 0, topic_count = 0, talked_count = 0;
    uint32_t instance_count = 0, actor_count = 0, container_count = 0;
    memset(&loaded, 0, sizeof(loaded));
    memset(instances, 0, sizeof(instances));
    loaded.quests = quests;
    loaded.quest_count = &quest_count;
    loaded.journal_entries = entries;
    loaded.journal_entry_count = &entry_count;
    loaded.known_topics = topics;
    loaded.known_topic_count = &topic_count;
    loaded.talked_actors = talked;
    loaded.talked_actor_count = &talked_count;
    loaded.script_instances = instances;
    loaded.script_instance_count = &instance_count;
    loaded.script_instance_capacity = 4;
    loaded.actors = actors;
    loaded.actor_count = &actor_count;
    loaded.actor_capacity = 1;
    loaded.containers = containers;
    loaded.container_count = &container_count;
    loaded.container_capacity = 1;
    if (mw_sav1_read(path, &loaded) != MW_SAV1_OK)
        return 0;
    if (expect_legacy) {
        return instance_count == 1
            && strcmp(instances[0].name, "@actor/guard") == 0
            && strcmp(instances[0].instance_name, "@actor/guard") == 0
            && instances[0].active == 1
            && instances[0].local_count == 1
            && instances[0].locals[0] == 5.0f;
    }
    return instance_count == 3
        && strcmp(instances[0].name, "@actor/guard") == 0
        && strcmp(instances[0].instance_name, "cell#1#guard") == 0
        && instances[0].active == 1
        && instances[0].local_count == 2
        && instances[0].locals[0] == 3.5f
        && instances[0].locals[1] == -2.0f
        && strcmp(instances[1].instance_name, "cell#2#guard") == 0
        && strcmp(instances[1].name, "@actor/guard") == 0
        && instances[1].active == 0
        && instances[1].local_count == 1
        && instances[1].locals[0] == 0.0f
        && strcmp(instances[2].name, "Main") == 0
        && strcmp(instances[2].instance_name, "Main") == 0
        && instances[2].active == 1
        && instances[2].local_count == 0;
}
#endif

#ifdef MW_SAV1_LEGACY_WRITER
int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    return write_legacy(argv[1]) ? 0 : 1;
}
#else
int main(int argc, char **argv)
{
    const char *path = "/tmp/mwpsp-sav1-script-instances.sav";
    mw_sav1_state state;
    mw_sav1_journal_quest quests[1];
    mw_sav1_journal_entry entries[1];
    char topics[1][MW_SAV1_CELL_CAPACITY];
    char talked[1][MW_SAV1_CELL_CAPACITY];
    mw_sav1_script_instance instances[3];
    mw_sav1_actor_state actors[1];
    mw_sav1_container_state containers[1];
    uint32_t quest_count = 0, entry_count = 0, topic_count = 0, talked_count = 0;
    uint32_t instance_count = 3, actor_count = 0, container_count = 0;
    int ok;

    memset(&state, 0, sizeof(state));
    state.player.level = 1;
    memset(instances, 0, sizeof(instances));
    memset(actors, 0, sizeof(actors));
    memset(containers, 0, sizeof(containers));
    memset(quests, 0, sizeof(quests));
    memset(entries, 0, sizeof(entries));
    memset(topics, 0, sizeof(topics));
    memset(talked, 0, sizeof(talked));
    strcpy(state.cell_name, "Test Cell");
    strcpy(state.mesh_path, "cells/test/cell.pms");
    state.quests = quests;
    state.quest_count = &quest_count;
    state.journal_entries = entries;
    state.journal_entry_count = &entry_count;
    state.known_topics = topics;
    state.known_topic_count = &topic_count;
    state.talked_actors = talked;
    state.talked_actor_count = &talked_count;

    strcpy(instances[0].name, "@actor/guard");
    strcpy(instances[0].instance_name, "cell#1#guard");
    instances[0].local_count = 2;
    instances[0].active = 1;
    instances[0].locals[0] = 3.5f;
    instances[0].locals[1] = -2.0f;
    strcpy(instances[1].name, "@actor/guard");
    strcpy(instances[1].instance_name, "cell#2#guard");
    instances[1].local_count = 1;
    instances[1].active = 0;
    strcpy(instances[2].name, "Main");
    strcpy(instances[2].instance_name, "Main");
    instances[2].local_count = 0;
    instances[2].active = 1;

    state.script_instances = instances;
    state.script_instance_count = &instance_count;
    state.script_instance_capacity = 3;
    state.actors = actors;
    state.actor_count = &actor_count;
    state.actor_capacity = 1;
    state.containers = containers;
    state.container_count = &container_count;
    state.container_capacity = 1;

    ok = mw_sav1_write(path, &state) == MW_SAV1_OK
        && read_and_check(path, 0);
    if (!ok) {
        fprintf(stderr, "SAV1 v21 script instance round-trip failed\n");
        return 1;
    }
    if (argc == 2 && !read_and_check(argv[1], 1)) {
        fprintf(stderr, "SAV1 legacy script instance read failed\n");
        return 1;
    }
    puts("SAV1 script instance round-trip passed");
    return 0;
}
#endif
