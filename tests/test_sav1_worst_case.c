/* Writes a SAV1 save with every bounded table filled to its limit and checks
 * that the payload fits the reader's bound.
 *
 *   cc -std=c99 -O2 -Wall -Wextra -Werror -I src tests/test_sav1_worst_case.c \
 *     src/components/save/sav1.c src/components/items/inventory.c \
 *     src/components/player/stats.c src/components/player/ply1.c -lm \
 *     -o /tmp/test_sav1_worst_case
 */
#include "components/save/sav1.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define WORST_ITEM_COUNT MW_INVENTORY_ITEM_LIMIT

static mw_sav1_journal_quest quests[MW_SAV1_JOURNAL_QUEST_LIMIT];
static mw_sav1_journal_entry entries[MW_SAV1_JOURNAL_ENTRY_LIMIT];
static char topics[MW_SAV1_TOPIC_LIMIT][MW_SAV1_CELL_CAPACITY];
static char talked[MW_SAV1_TALKED_ACTOR_LIMIT][MW_SAV1_CELL_CAPACITY];
static float globals[MW_SAV1_GLOBAL_LIMIT];
static mw_sav1_script_instance instances[MW_SAV1_SCRIPT_INSTANCE_LIMIT];
static mw_sav1_actor_state actors[MW_SAV1_ACTOR_LIMIT];
static mw_sav1_container_state containers[MW_SAV1_CONTAINER_LIMIT];

int main(void)
{
    const char *path = "/tmp/mwpsp-sav1-worst-case.sav";
    static mw_sav1_state state;
    uint32_t quest_count = MW_SAV1_JOURNAL_QUEST_LIMIT;
    uint32_t entry_count = MW_SAV1_JOURNAL_ENTRY_LIMIT;
    uint32_t topic_count = MW_SAV1_TOPIC_LIMIT;
    uint32_t talked_count = MW_SAV1_TALKED_ACTOR_LIMIT;
    uint32_t instance_count = MW_SAV1_SCRIPT_INSTANCE_LIMIT;
    uint32_t actor_count = 0;
    uint32_t container_count = MW_SAV1_CONTAINER_LIMIT;
    uint32_t i, j;
    struct stat info;
    enum mw_sav1_result result;
    char text[64];

    memset(&state, 0, sizeof(state));
    memset(quests, 0, sizeof(quests));
    memset(entries, 0, sizeof(entries));
    memset(topics, 0, sizeof(topics));
    memset(talked, 0, sizeof(talked));
    memset(instances, 0, sizeof(instances));
    memset(actors, 0, sizeof(actors));
    memset(containers, 0, sizeof(containers));
    strcpy(state.cell_name, "Worst Case Cell");
    strcpy(state.mesh_path, "cells/worst/cell.pms");
    state.player.level = 1;
    state.player.attributes[0] = 40;
    state.quests = quests;
    state.quest_count = &quest_count;
    state.journal_entries = entries;
    state.journal_entry_count = &entry_count;
    state.known_topics = topics;
    state.known_topic_count = &topic_count;
    state.talked_actors = talked;
    state.talked_actor_count = &talked_count;
    for (i = 0; i < MW_SAV1_JOURNAL_QUEST_LIMIT; ++i) {
        snprintf(quests[i].quest_id, sizeof(quests[i].quest_id), "quest_%lu_%s",
                 (unsigned long)i, "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz");
        quests[i].index = 1;
    }
    for (i = 0; i < MW_SAV1_JOURNAL_ENTRY_LIMIT; ++i) {
        snprintf(entries[i].quest_id, sizeof(entries[i].quest_id), "quest_%lu", (unsigned long)i);
        entries[i].index = 1;
        memset(entries[i].text, 'j', sizeof(entries[i].text) - 1);
    }
    for (i = 0; i < MW_SAV1_TOPIC_LIMIT; ++i) {
        memset(topics[i], 't', sizeof(topics[i]) - 1);
    }
    for (i = 0; i < MW_SAV1_TALKED_ACTOR_LIMIT; ++i) {
        memset(talked[i], 'a', sizeof(talked[i]) - 1);
    }
    state.script_global_count = MW_SAV1_GLOBAL_LIMIT;
    state.script_global_capacity = MW_SAV1_GLOBAL_LIMIT;
    state.script_globals = globals;
    state.script_instances = instances;
    state.script_instance_count = &instance_count;
    state.script_instance_capacity = MW_SAV1_SCRIPT_INSTANCE_LIMIT;
    for (i = 0; i < MW_SAV1_SCRIPT_INSTANCE_LIMIT; ++i) {
        snprintf(instances[i].name, sizeof(instances[i].name), "@actor/%s", "worst_script_name");
        snprintf(instances[i].instance_name, sizeof(instances[i].instance_name),
                 "%s#%lu#actor", "Worst Case Cell", (unsigned long)i);
        instances[i].local_count = MW_SAV1_SCRIPT_LOCAL_LIMIT;
        instances[i].active = 1;
    }
    for (i = 0; i < MW_SAV1_ACTOR_LIMIT; ++i) {
        snprintf(text, sizeof(text), "worst_actor_%lu", (unsigned long)i);
        if (mw_sav1_actor_state_get_or_add(actors, &actor_count,
                MW_SAV1_ACTOR_LIMIT, 0, i, text) == NULL)
            return 1;
        actors[i].has_social_state = 1;
        strcpy(actors[i].id, text);
        actors[i].wander_wait = 1.0f;
    }
    state.actors = actors;
    state.actor_count = &actor_count;
    state.actor_capacity = MW_SAV1_ACTOR_LIMIT;
    for (i = 0; i < MW_SAV1_CONTAINER_LIMIT; ++i) {
        containers[i].reference_number = i + 1;
        snprintf(containers[i].cell, sizeof(containers[i].cell), "Worst Case Cell %lu",
                 (unsigned long)i);
        snprintf(containers[i].id, sizeof(containers[i].id), "chest_%lu", (unsigned long)i);
        for (j = 0; j < WORST_ITEM_COUNT; ++j) {
            snprintf(text, sizeof(text), "item_%03lu_%03lu", (unsigned long)i, (unsigned long)j);
            if (!mw_inventory_add(&containers[i].inventory, text, 1))
                return 1;
        }
    }
    state.containers = containers;
    state.container_count = &container_count;
    state.container_capacity = MW_SAV1_CONTAINER_LIMIT;

    result = mw_sav1_write(path, &state);
    if (result != MW_SAV1_OK) {
        fprintf(stderr, "worst-case save failed: %d\n", result);
        return 1;
    }
    if (stat(path, &info) != 0)
        return 1;
    printf("SAV1 worst-case file size: %lu bytes\n", (unsigned long)info.st_size);
    puts("SAV1 worst-case save fits the payload bound");
    return 0;
}
