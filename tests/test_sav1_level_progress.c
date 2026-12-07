#include "components/save/sav1.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    const char *path = "/tmp/mwpsp-level-progress.sav";
    mw_sav1_state state;
    mw_sav1_state metadata;
    mw_sav1_state loaded;
    mw_sav1_journal_quest quests[1];
    mw_sav1_journal_entry entries[1];
    char topics[1][MW_SAV1_CELL_CAPACITY];
    char actors[1][MW_SAV1_CELL_CAPACITY];
    mw_sav1_script_instance script_instances[1];
    static mw_sav1_actor_state actor_states[300];
    mw_sav1_container_state container_states[1];
    char learned_spells[1][MW_SAV1_CELL_CAPACITY];
    uint32_t learned_spell_count = 0;
    uint32_t quest_count = 0, entry_count = 0, topic_count = 0, actor_count = 0;
    uint32_t script_instance_count = 0, saved_actor_count = 0;
    uint32_t container_count = 1;
    enum mw_sav1_result write_result, probe_result, read_result;
    memset(&state, 0, sizeof(state));
    memset(&metadata, 0, sizeof(metadata));
    memset(quests, 0, sizeof(quests));
    memset(entries, 0, sizeof(entries));
    memset(topics, 0, sizeof(topics));
    memset(actors, 0, sizeof(actors));
    memset(script_instances, 0, sizeof(script_instances));
    memset(actor_states, 0, sizeof(actor_states));
    memset(container_states, 0, sizeof(container_states));
    memset(learned_spells, 0, sizeof(learned_spells));
    strcpy(state.cell_name, "Seyda Neen, Census and Excise Office");
    strcpy(state.mesh_path, "cells/seyda-neen-census-and-excise-office/cell.pms");
    strcpy(state.equipped_weapon, "iron_sword");
    strcpy(state.equipped_armor[1], "iron_cuirass");
    strcpy(state.equipped_armor[9], "iron_bracer_left");
    state.player.level = 2;
    state.player.bounty = 140;
    state.player.level_progress = 7;
    state.player.skill_increases_for_attribute[0] = 4;
    state.player.skill_increases_for_attribute[5] = 2;
    state.player.level_health_fraction = 0.375f;
    state.player.rest_health_fraction = 0.125f;
    state.player.rest_magicka_fraction = 0.25f;
    state.player.rest_fatigue_fraction = 0.5f;
    state.quests = quests;
    state.quest_count = &quest_count;
    state.journal_entries = entries;
    state.journal_entry_count = &entry_count;
    state.known_topics = topics;
    state.known_topic_count = &topic_count;
    state.talked_actors = actors;
    state.talked_actor_count = &actor_count;
    state.script_instances = script_instances;
    state.script_instance_count = &script_instance_count;
    state.script_instance_capacity = 1;
    state.actors = actor_states;
    state.actor_count = &saved_actor_count;
    state.actor_capacity = 300;
    state.containers = container_states;
    state.container_count = &container_count;
    state.container_capacity = 1;
    strcpy(state.birthsign, "test_sign");
    state.learned_spells = learned_spells;
    state.learned_spell_count = &learned_spell_count;
    state.learned_spell_capacity = 1;
    strcpy(learned_spells[0], "healing_spell");
    learned_spell_count = 1;
    for (uint32_t actor_index = 0; actor_index < 300; ++actor_index) {
        char actor_id[64];
        mw_sav1_actor_state *saved;
        if (actor_index == 0)
            strcpy(actor_id, "combat_test_actor");
        else
            snprintf(actor_id, sizeof(actor_id), "saved_actor_%lu",
                     (unsigned long)actor_index);
        saved = mw_sav1_actor_state_get_or_add(actor_states,
            &saved_actor_count, 300, 0, actor_index, actor_id);
        assert(saved != NULL);
    }
    actor_states[0].health = 17;
    actor_states[0].health_max = 42;
    actor_states[0].fatigue = 23;
    actor_states[0].fatigue_max = 60;
    actor_states[0].hostile = 1;
    actor_states[0].aggressor = 1;
    actor_states[0].pursuing_player = 1;
    actor_states[0].ammunition_remaining = 13;
    actor_states[0].position[0] = 12.5f;
    actor_states[0].position[1] = -24.0f;
    actor_states[0].wandering = 1;
    actor_states[0].wander_command_valid = 1;
    actor_states[0].wander_radius = 80.0f;
    assert(mw_sav1_actor_state_get_or_add(actor_states, &saved_actor_count,
        300, 0, 0, "COMBAT_TEST_ACTOR") == &actor_states[0]);
    assert(saved_actor_count == 300 && actor_states[0].health == 17);
    assert(mw_sav1_actor_state_get_or_add(actor_states, &saved_actor_count,
        300, 0, 300, "over_capacity") == NULL);
    container_states[0].reference_number = 42;
    strcpy(container_states[0].cell, "Test Interior");
    strcpy(container_states[0].id, "test_crate");
    mw_inventory_add(&container_states[0].inventory, "gold_001", 7);
    loaded = state;
    write_result = mw_sav1_write(path, &state);
    probe_result = write_result == MW_SAV1_OK
        ? mw_sav1_probe(path, &metadata) : MW_SAV1_IO_ERROR;
    read_result = probe_result == MW_SAV1_OK
        ? mw_sav1_read(path, &loaded) : MW_SAV1_IO_ERROR;
    if (write_result != MW_SAV1_OK || probe_result != MW_SAV1_OK
        || read_result != MW_SAV1_OK
        || metadata.player.level != 2 || metadata.player.level_progress != 7
        || metadata.player.bounty != 140
        || metadata.player.skill_increases_for_attribute[0] != 4
        || metadata.player.skill_increases_for_attribute[5] != 2
        || metadata.player.level_health_fraction < 0.374f
        || metadata.player.level_health_fraction > 0.376f
        || metadata.player.rest_health_fraction < 0.124f
        || metadata.player.rest_health_fraction > 0.126f
        || metadata.player.rest_magicka_fraction < 0.249f
        || metadata.player.rest_magicka_fraction > 0.251f
        || metadata.player.rest_fatigue_fraction < 0.499f
        || metadata.player.rest_fatigue_fraction > 0.501f
        || loaded.player.level_progress != 7 || loaded.player.bounty != 140
        || loaded.player.skill_increases_for_attribute[0] != 4
        || loaded.player.level_health_fraction < 0.374f
        || loaded.player.level_health_fraction > 0.376f
        || loaded.player.rest_health_fraction < 0.124f
        || loaded.player.rest_health_fraction > 0.126f
        || loaded.player.rest_magicka_fraction < 0.249f
        || loaded.player.rest_magicka_fraction > 0.251f
        || loaded.player.rest_fatigue_fraction < 0.499f
        || loaded.player.rest_fatigue_fraction > 0.501f
        || saved_actor_count != 300 || strcmp(actor_states[0].id, "combat_test_actor") != 0
        || strcmp(actor_states[299].id, "saved_actor_299") != 0
        || actor_states[0].health != 17 || actor_states[0].health_max != 42
        || actor_states[0].fatigue != 23 || actor_states[0].fatigue_max != 60
        || actor_states[0].hostile != 1
        || actor_states[0].aggressor != 1
        || actor_states[0].pursuing_player != 1
        || actor_states[0].ammunition_remaining != 13
        || container_count != 1
        || container_states[0].reference_number != 42
        || strcmp(container_states[0].cell, "Test Interior") != 0
        || strcmp(container_states[0].id, "test_crate") != 0
        || mw_inventory_count(&container_states[0].inventory, "gold_001") != 7
        || actor_states[0].position[0] != 12.5f
        || actor_states[0].position[1] != -24.0f
        || !actor_states[0].wandering || !actor_states[0].wander_command_valid
        || actor_states[0].wander_radius != 80.0f
        || strcmp(loaded.equipped_weapon, "iron_sword") != 0
        || strcmp(loaded.equipped_armor[1], "iron_cuirass") != 0
        || strcmp(loaded.equipped_armor[9], "iron_bracer_left") != 0
        || strcmp(loaded.birthsign, "test_sign") != 0
        || learned_spell_count != 1
        || strcmp(learned_spells[0], "healing_spell") != 0) {
        fprintf(stderr, "SAV1 level progression round-trip failed (%d, %d, %d; actors=%lu, hp=%ld/%ld, fatigue=%ld/%ld)\n",
                write_result, probe_result, read_result,
                (unsigned long)saved_actor_count,
                (long)actor_states[0].health, (long)actor_states[0].health_max,
                (long)actor_states[0].fatigue, (long)actor_states[0].fatigue_max);
        remove(path);
        return 1;
    }
    remove(path);
    puts("SAV1 level progression round-trip passed");
    return 0;
}
