#ifndef MWPSP_SAV1_H
#define MWPSP_SAV1_H

#include <stdint.h>

#include "components/items/inventory.h"
#include "components/player/stats.h"

#define MW_SAV1_CELL_CAPACITY 256
#define MW_SAV1_PATH_CAPACITY 512
#define MW_SAV1_JOURNAL_QUEST_LIMIT 640
#define MW_SAV1_JOURNAL_ENTRY_LIMIT 512
#define MW_SAV1_TOPIC_LIMIT 512
#define MW_SAV1_TALKED_ACTOR_LIMIT 512
#define MW_SAV1_GLOBAL_LIMIT 4096
#define MW_SAV1_TEXT_CAPACITY 256
#define MW_SAV1_SCRIPT_INSTANCE_LIMIT 512
#define MW_SAV1_SCRIPT_LOCAL_LIMIT 64
#define MW_SAV1_ACTOR_LIMIT 2048
#define MW_SAV1_CONTAINER_LIMIT 64
#define MW_SAV1_REFERENCE_STATE_LIMIT 2048
#define MW_SAV1_REFERENCE_UNLOCKED 1u
#define MW_SAV1_REFERENCE_TRAP_DISARMED 2u
#define MW_SAV1_EQUIPPED_ARMOR_COUNT 11
#define MW_SAV1_SPELL_LIMIT 64

typedef struct mw_sav1_journal_quest {
    char quest_id[MW_SAV1_CELL_CAPACITY];
    int32_t index;
} mw_sav1_journal_quest;

typedef struct mw_sav1_journal_entry {
    char quest_id[MW_SAV1_CELL_CAPACITY];
    int32_t index;
    char text[MW_SAV1_TEXT_CAPACITY];
} mw_sav1_journal_entry;

typedef struct mw_sav1_script_instance {
    char name[MW_SAV1_CELL_CAPACITY];
    char instance_name[MW_SAV1_CELL_CAPACITY];
    uint32_t local_count;
    int32_t active;
    float locals[MW_SAV1_SCRIPT_LOCAL_LIMIT];
} mw_sav1_script_instance;

typedef struct mw_sav1_actor_state {
    uint32_t reference_number;
    uint32_t content_file_index;
    char id[MW_SAV1_CELL_CAPACITY];
    int32_t traveling;
    int32_t disabled;
    float position[3];
    float rotation[3];
    float travel_target[3];
    int32_t wandering;
    int32_t wander_command_valid;
    int32_t wander_target_active;
    int32_t wander_indefinite;
    int32_t wander_time;
    float wander_origin[3];
    float wander_target[3];
    float wander_radius;
    float wander_duration;
    float wander_duration_remaining;
    float wander_wait;
    int32_t has_social_state;
    int32_t disposition;
    int32_t fight;
    int32_t hello;
    int32_t health;
    int32_t health_max;
    int32_t fatigue;
    int32_t fatigue_max;
    int32_t hostile;
    int32_t ammunition_remaining;
    int32_t aggressor;
    int32_t pursuing_player;
} mw_sav1_actor_state;

typedef struct mw_sav1_container_state {
    uint32_t content_file_index;
    uint32_t reference_number;
    char cell[MW_SAV1_CELL_CAPACITY];
    char id[MW_SAV1_CELL_CAPACITY];
    mw_inventory inventory;
} mw_sav1_container_state;

/* Sparse per-reference world state keyed like OpenMW's ESM::RefNum. */
typedef struct mw_sav1_reference_state {
    uint32_t content_file_index;
    uint32_t reference_number;
    uint32_t flags;
} mw_sav1_reference_state;

typedef struct mw_sav1_state {
    char cell_name[MW_SAV1_CELL_CAPACITY];
    char mesh_path[MW_SAV1_PATH_CAPACITY];
    int32_t is_exterior;
    int32_t grid_x;
    int32_t grid_y;
    float position[3];
    float yaw;
    mw_player_stats player;
    mw_inventory inventory;
    mw_sav1_journal_quest *quests;
    uint32_t *quest_count;
    mw_sav1_journal_entry *journal_entries;
    uint32_t *journal_entry_count;
    char (*known_topics)[MW_SAV1_CELL_CAPACITY];
    uint32_t *known_topic_count;
    char (*talked_actors)[MW_SAV1_CELL_CAPACITY];
    uint32_t *talked_actor_count;
    float *script_globals;
    uint32_t script_global_count;
    uint32_t script_global_capacity;
    mw_sav1_script_instance *script_instances;
    uint32_t *script_instance_count;
    uint32_t script_instance_capacity;
    mw_sav1_actor_state *actors;
    uint32_t *actor_count;
    uint32_t actor_capacity;
    mw_sav1_container_state *containers;
    uint32_t *container_count;
    uint32_t container_capacity;
    mw_sav1_reference_state *reference_states;
    uint32_t *reference_state_count;
    uint32_t reference_state_capacity;
    char equipped_weapon[MW_INVENTORY_ID_CAPACITY];
    char equipped_armor[MW_SAV1_EQUIPPED_ARMOR_COUNT][MW_INVENTORY_ID_CAPACITY];
    char birthsign[MW_SAV1_CELL_CAPACITY];
    char (*learned_spells)[MW_SAV1_CELL_CAPACITY];
    uint32_t *learned_spell_count;
    uint32_t learned_spell_capacity;
} mw_sav1_state;

enum mw_sav1_result {
    MW_SAV1_OK = 0,
    MW_SAV1_IO_ERROR = -1,
    MW_SAV1_BAD_FORMAT = -2,
    MW_SAV1_TRUNCATED = -3,
    MW_SAV1_LIMIT = -4
};

enum mw_sav1_result mw_sav1_write(const char *path, const mw_sav1_state *state);
enum mw_sav1_result mw_sav1_probe(const char *path, mw_sav1_state *metadata);
enum mw_sav1_result mw_sav1_read(const char *path, mw_sav1_state *state);
mw_sav1_actor_state *mw_sav1_actor_state_get_or_add(
    mw_sav1_actor_state *actors, uint32_t *actor_count, uint32_t capacity,
    uint32_t content_file_index, uint32_t reference_number, const char *id);
mw_sav1_reference_state *mw_sav1_reference_state_get_or_add(
    mw_sav1_reference_state *states, uint32_t *state_count, uint32_t capacity,
    uint32_t content_file_index, uint32_t reference_number);

#endif
