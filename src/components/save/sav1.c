#include "components/save/sav1.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SAV1_HEADER_SIZE 16U
#define SAV1_MAX_PAYLOAD (2048U * 1024U)

mw_sav1_reference_state *mw_sav1_reference_state_get_or_add(
    mw_sav1_reference_state *states, uint32_t *state_count, uint32_t capacity,
    uint32_t content_file_index, uint32_t reference_number)
{
    uint32_t i;
    if (states == NULL || state_count == NULL
        || capacity > MW_SAV1_REFERENCE_STATE_LIMIT
        || *state_count > capacity)
        return NULL;
    for (i = 0; i < *state_count; ++i)
        if (states[i].content_file_index == content_file_index
            && states[i].reference_number == reference_number)
            return &states[i];
    if (*state_count >= capacity) return NULL;
    memset(&states[*state_count], 0, sizeof(states[*state_count]));
    states[*state_count].content_file_index = content_file_index;
    states[*state_count].reference_number = reference_number;
    return &states[(*state_count)++];
}

static int actor_id_equal(const char *left, const char *right)
{
    while (*left && *right) {
        if (tolower((unsigned char)*left) != tolower((unsigned char)*right))
            return 0;
        ++left;
        ++right;
    }
    return *left == *right;
}

mw_sav1_actor_state *mw_sav1_actor_state_get_or_add(
    mw_sav1_actor_state *actors, uint32_t *actor_count, uint32_t capacity,
    uint32_t content_file_index, uint32_t reference_number, const char *id)
{
    size_t id_length;
    uint32_t i;
    if (!actors || !actor_count || !id || capacity > MW_SAV1_ACTOR_LIMIT
        || *actor_count > capacity)
        return NULL;
    id_length = strlen(id);
    if (id_length == 0 || id_length >= sizeof(actors[0].id))
        return NULL;
    for (i = 0; i < *actor_count; ++i) {
        if (actors[i].reference_number == reference_number
            && actors[i].content_file_index == content_file_index
            && actor_id_equal(actors[i].id, id))
            return &actors[i];
    }
    if (*actor_count >= capacity)
        return NULL;
    {
        mw_sav1_actor_state *actor = &actors[(*actor_count)++];
        memset(actor, 0, sizeof(*actor));
        actor->reference_number = reference_number;
        actor->content_file_index = content_file_index;
        memcpy(actor->id, id, id_length + 1);
        actor->ammunition_remaining = -1;
        return actor;
    }
}

static uint32_t read_u32(const unsigned char *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8)
        | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static void write_u32(unsigned char *data, uint32_t value)
{
    data[0] = (unsigned char)value;
    data[1] = (unsigned char)(value >> 8);
    data[2] = (unsigned char)(value >> 16);
    data[3] = (unsigned char)(value >> 24);
}

static enum mw_sav1_result put_bytes(FILE *file, const void *data, size_t size)
{
    return fwrite(data, 1, size, file) == size ? MW_SAV1_OK : MW_SAV1_IO_ERROR;
}

static enum mw_sav1_result get_bytes(FILE *file, void *data, size_t size)
{
    return fread(data, 1, size, file) == size ? MW_SAV1_OK : MW_SAV1_TRUNCATED;
}

static enum mw_sav1_result put_u32(FILE *file, uint32_t value)
{
    unsigned char bytes[4];
    write_u32(bytes, value);
    return put_bytes(file, bytes, sizeof(bytes));
}

static enum mw_sav1_result get_u32(FILE *file, uint32_t *value)
{
    unsigned char bytes[4];
    enum mw_sav1_result result = get_bytes(file, bytes, sizeof(bytes));
    if (result == MW_SAV1_OK) *value = read_u32(bytes);
    return result;
}

static enum mw_sav1_result put_i32(FILE *file, int32_t value)
{
    return put_u32(file, (uint32_t)value);
}

static enum mw_sav1_result get_i32(FILE *file, int32_t *value)
{
    uint32_t raw;
    enum mw_sav1_result result = get_u32(file, &raw);
    if (result == MW_SAV1_OK) *value = (int32_t)raw;
    return result;
}

static enum mw_sav1_result put_float(FILE *file, float value)
{
    uint32_t raw;
    if (!isfinite(value)) return MW_SAV1_BAD_FORMAT;
    memcpy(&raw, &value, sizeof(raw));
    return put_u32(file, raw);
}

static enum mw_sav1_result get_float(FILE *file, float *value)
{
    uint32_t raw;
    enum mw_sav1_result result = get_u32(file, &raw);
    if (result == MW_SAV1_OK) {
        memcpy(value, &raw, sizeof(raw));
        if (!isfinite(*value)) return MW_SAV1_BAD_FORMAT;
    }
    return result;
}

static enum mw_sav1_result put_string(FILE *file, const char *text, size_t capacity)
{
    size_t length;
    unsigned char encoded[2];
    if (text == NULL) return MW_SAV1_BAD_FORMAT;
    length = strlen(text);
    if (length >= capacity || length > 0xffffu) return MW_SAV1_LIMIT;
    encoded[0] = (unsigned char)length;
    encoded[1] = (unsigned char)(length >> 8);
    if (put_bytes(file, encoded, sizeof(encoded)) != MW_SAV1_OK)
        return MW_SAV1_IO_ERROR;
    return put_bytes(file, text, length);
}

static enum mw_sav1_result get_string(FILE *file, char *text, size_t capacity,
                                      int apply)
{
    unsigned char encoded[2];
    unsigned int length;
    char temporary[MW_SAV1_PATH_CAPACITY];
    enum mw_sav1_result result = get_bytes(file, encoded, sizeof(encoded));
    if (result != MW_SAV1_OK) return result;
    length = (unsigned int)encoded[0] | ((unsigned int)encoded[1] << 8);
    if (capacity == 0 || length >= capacity || length >= sizeof(temporary))
        return MW_SAV1_BAD_FORMAT;
    if (get_bytes(file, temporary, length) != MW_SAV1_OK)
        return MW_SAV1_TRUNCATED;
    if (memchr(temporary, '\0', length) != NULL) return MW_SAV1_BAD_FORMAT;
    temporary[length] = '\0';
    if (apply) memcpy(text, temporary, length + 1);
    return MW_SAV1_OK;
}

static enum mw_sav1_result write_player(FILE *file, const mw_player_stats *player)
{
    uint32_t i;
    enum mw_sav1_result result;
    if ((result = put_u32(file, player->race_index)) != MW_SAV1_OK
        || (result = put_u32(file, player->class_index)) != MW_SAV1_OK
        || (result = put_i32(file, player->sex)) != MW_SAV1_OK
        || (result = put_i32(file, player->level)) != MW_SAV1_OK)
        return result;
    for (i = 0; i < MW_PLAYER_ATTRIBUTE_COUNT; ++i)
        if ((result = put_i32(file, player->attributes[i])) != MW_SAV1_OK) return result;
    for (i = 0; i < MW_PLAYER_SKILL_COUNT; ++i)
        if ((result = put_i32(file, player->skills[i])) != MW_SAV1_OK) return result;
    for (i = 0; i < MW_PLAYER_SKILL_COUNT; ++i)
        if ((result = put_float(file, player->skill_progress[i])) != MW_SAV1_OK) return result;
    if ((result = put_i32(file, player->level_progress)) != MW_SAV1_OK) return result;
    for (i = 0; i < MW_PLAYER_ATTRIBUTE_COUNT; ++i)
        if ((result = put_i32(file, player->skill_increases_for_attribute[i]))
            != MW_SAV1_OK) return result;
    if ((result = put_float(file, player->level_health_fraction)) != MW_SAV1_OK)
        return result;
    if ((result = put_float(file, player->rest_health_fraction)) != MW_SAV1_OK
        || (result = put_float(file, player->rest_magicka_fraction)) != MW_SAV1_OK
        || (result = put_float(file, player->rest_fatigue_fraction)) != MW_SAV1_OK)
        return result;
    if ((result = put_i32(file, player->health)) != MW_SAV1_OK
        || (result = put_i32(file, player->health_max)) != MW_SAV1_OK
        || (result = put_i32(file, player->magicka)) != MW_SAV1_OK
        || (result = put_i32(file, player->magicka_max)) != MW_SAV1_OK
        || (result = put_i32(file, player->fatigue)) != MW_SAV1_OK)
        return result;
    if ((result = put_i32(file, player->fatigue_max)) != MW_SAV1_OK) return result;
    return put_i32(file, player->bounty);
}

static enum mw_sav1_result read_player(FILE *file, mw_player_stats *player,
                                       int apply, uint32_t version)
{
    mw_player_stats parsed;
    uint32_t i;
    enum mw_sav1_result result;
    if ((result = get_u32(file, &parsed.race_index)) != MW_SAV1_OK
        || (result = get_u32(file, &parsed.class_index)) != MW_SAV1_OK
        || (result = get_i32(file, &parsed.sex)) != MW_SAV1_OK
        || (result = get_i32(file, &parsed.level)) != MW_SAV1_OK)
        return result;
    for (i = 0; i < MW_PLAYER_ATTRIBUTE_COUNT; ++i)
        if ((result = get_i32(file, &parsed.attributes[i])) != MW_SAV1_OK) return result;
    for (i = 0; i < MW_PLAYER_SKILL_COUNT; ++i)
        if ((result = get_i32(file, &parsed.skills[i])) != MW_SAV1_OK) return result;
    memset(parsed.skill_progress, 0, sizeof(parsed.skill_progress));
    if (version >= 9) {
        for (i = 0; i < MW_PLAYER_SKILL_COUNT; ++i) {
            if ((result = get_float(file, &parsed.skill_progress[i])) != MW_SAV1_OK)
                return result;
            if (parsed.skill_progress[i] < 0.0f || parsed.skill_progress[i] > 1000000.0f)
                return MW_SAV1_BAD_FORMAT;
        }
    }
    parsed.level_progress = 0;
    memset(parsed.skill_increases_for_attribute, 0,
           sizeof(parsed.skill_increases_for_attribute));
    parsed.level_health_fraction = 0.0f;
    parsed.rest_health_fraction = 0.0f;
    parsed.rest_magicka_fraction = 0.0f;
    parsed.rest_fatigue_fraction = 0.0f;
    if (version >= 10) {
        if ((result = get_i32(file, &parsed.level_progress)) != MW_SAV1_OK)
            return result;
        if (parsed.level_progress < 0 || parsed.level_progress > 1000000)
            return MW_SAV1_BAD_FORMAT;
        for (i = 0; i < MW_PLAYER_ATTRIBUTE_COUNT; ++i) {
            if ((result = get_i32(file,
                    &parsed.skill_increases_for_attribute[i])) != MW_SAV1_OK)
                return result;
            if (parsed.skill_increases_for_attribute[i] < 0
                || parsed.skill_increases_for_attribute[i] > 1000000)
                return MW_SAV1_BAD_FORMAT;
        }
        if ((result = get_float(file, &parsed.level_health_fraction)) != MW_SAV1_OK)
            return result;
        if (parsed.level_health_fraction < 0.0f
            || parsed.level_health_fraction >= 1.0f)
            return MW_SAV1_BAD_FORMAT;
        if (version >= 11) {
            if ((result = get_float(file, &parsed.rest_health_fraction)) != MW_SAV1_OK
                || (result = get_float(file, &parsed.rest_magicka_fraction)) != MW_SAV1_OK
                || (result = get_float(file, &parsed.rest_fatigue_fraction)) != MW_SAV1_OK)
                return result;
            if (parsed.rest_health_fraction < 0.0f || parsed.rest_health_fraction >= 1.0f
                || parsed.rest_magicka_fraction < 0.0f || parsed.rest_magicka_fraction >= 1.0f
                || parsed.rest_fatigue_fraction < 0.0f || parsed.rest_fatigue_fraction >= 1.0f)
                return MW_SAV1_BAD_FORMAT;
        }
    }
    if ((result = get_i32(file, &parsed.health)) != MW_SAV1_OK
        || (result = get_i32(file, &parsed.health_max)) != MW_SAV1_OK
        || (result = get_i32(file, &parsed.magicka)) != MW_SAV1_OK
        || (result = get_i32(file, &parsed.magicka_max)) != MW_SAV1_OK
        || (result = get_i32(file, &parsed.fatigue)) != MW_SAV1_OK
        || (result = get_i32(file, &parsed.fatigue_max)) != MW_SAV1_OK)
        return result;
    parsed.bounty = 0;
    if (version >= 18 && (result = get_i32(file, &parsed.bounty)) != MW_SAV1_OK)
        return result;
    if (parsed.sex < 0 || parsed.sex > 1 || parsed.level < 1 || parsed.level > 10000
        || parsed.health_max < 0 || parsed.magicka_max < 0 || parsed.fatigue_max < 0
        || parsed.bounty < 0 || parsed.bounty > 100000000)
        return MW_SAV1_BAD_FORMAT;
    if (parsed.health < 0 || parsed.health > parsed.health_max
        || parsed.magicka < 0 || parsed.magicka > parsed.magicka_max
        || parsed.fatigue < 0 || parsed.fatigue > parsed.fatigue_max)
        return MW_SAV1_BAD_FORMAT;
    for (i = 0; i < MW_PLAYER_ATTRIBUTE_COUNT; ++i)
        if (parsed.attributes[i] < 0 || parsed.attributes[i] > 100)
            return MW_SAV1_BAD_FORMAT;
    for (i = 0; i < MW_PLAYER_SKILL_COUNT; ++i)
        if (parsed.skills[i] < 0 || parsed.skills[i] > 100)
            return MW_SAV1_BAD_FORMAT;
    if (apply) *player = parsed;
    return MW_SAV1_OK;
}

static enum mw_sav1_result write_payload(FILE *file, const mw_sav1_state *state)
{
    uint32_t i;
    enum mw_sav1_result result;
    if ((result = put_string(file, state->cell_name, sizeof(state->cell_name))) != MW_SAV1_OK
        || (result = put_string(file, state->mesh_path, sizeof(state->mesh_path))) != MW_SAV1_OK
        || (result = put_i32(file, state->is_exterior)) != MW_SAV1_OK
        || (result = put_i32(file, state->grid_x)) != MW_SAV1_OK
        || (result = put_i32(file, state->grid_y)) != MW_SAV1_OK)
        return result;
    for (i = 0; i < 3; ++i)
        if ((result = put_float(file, state->position[i])) != MW_SAV1_OK) return result;
    if ((result = put_float(file, state->yaw)) != MW_SAV1_OK
        || (result = write_player(file, &state->player)) != MW_SAV1_OK
        || (result = put_u32(file, state->inventory.count)) != MW_SAV1_OK)
        return result;
    if (state->inventory.count > MW_INVENTORY_ITEM_LIMIT
        || state->quests == NULL || state->quest_count == NULL
        || state->journal_entries == NULL || state->journal_entry_count == NULL
        || state->known_topics == NULL || state->known_topic_count == NULL
        || state->talked_actors == NULL || state->talked_actor_count == NULL)
        return MW_SAV1_BAD_FORMAT;
    for (i = 0; i < state->inventory.count; ++i) {
        const mw_inventory_item *item = &state->inventory.items[i];
        size_t length = strlen(item->id);
        unsigned char encoded_length;
        if (length == 0 || length >= sizeof(item->id) || item->count <= 0)
            return MW_SAV1_BAD_FORMAT;
        encoded_length = (unsigned char)length;
        if ((result = put_bytes(file, &encoded_length, 1)) != MW_SAV1_OK
            || (result = put_bytes(file, item->id, length)) != MW_SAV1_OK
            || (result = put_i32(file, item->count)) != MW_SAV1_OK)
            return result;
    }
    if (*state->quest_count > MW_SAV1_JOURNAL_QUEST_LIMIT
        || *state->journal_entry_count > MW_SAV1_JOURNAL_ENTRY_LIMIT
        || *state->known_topic_count > MW_SAV1_TOPIC_LIMIT
        || *state->talked_actor_count > MW_SAV1_TALKED_ACTOR_LIMIT)
        return MW_SAV1_LIMIT;
    if ((result = put_u32(file, *state->quest_count)) != MW_SAV1_OK) return result;
    for (i = 0; i < *state->quest_count; ++i) {
        if ((result = put_string(file, state->quests[i].quest_id,
                                 sizeof(state->quests[i].quest_id))) != MW_SAV1_OK
            || (result = put_i32(file, state->quests[i].index)) != MW_SAV1_OK)
            return result;
    }
    if ((result = put_u32(file, *state->journal_entry_count)) != MW_SAV1_OK) return result;
    for (i = 0; i < *state->journal_entry_count; ++i) {
        if ((result = put_string(file, state->journal_entries[i].quest_id,
                                 sizeof(state->journal_entries[i].quest_id))) != MW_SAV1_OK
            || (result = put_i32(file, state->journal_entries[i].index)) != MW_SAV1_OK
            || (result = put_string(file, state->journal_entries[i].text,
                                 sizeof(state->journal_entries[i].text))) != MW_SAV1_OK)
            return result;
    }
    if ((result = put_u32(file, *state->known_topic_count)) != MW_SAV1_OK) return result;
    for (i = 0; i < *state->known_topic_count; ++i)
        if ((result = put_string(file, state->known_topics[i],
                                 MW_SAV1_CELL_CAPACITY)) != MW_SAV1_OK) return result;
    if ((result = put_u32(file, *state->talked_actor_count)) != MW_SAV1_OK) return result;
    for (i = 0; i < *state->talked_actor_count; ++i)
        if ((result = put_string(file, state->talked_actors[i],
                                 MW_SAV1_CELL_CAPACITY)) != MW_SAV1_OK) return result;
    if (state->script_global_count > MW_SAV1_GLOBAL_LIMIT
        || state->script_global_count != state->script_global_capacity
        || (state->script_global_count != 0 && state->script_globals == NULL))
        return MW_SAV1_LIMIT;
    if ((result = put_u32(file, state->script_global_count)) != MW_SAV1_OK)
        return result;
    for (i = 0; i < state->script_global_count; ++i)
        if ((result = put_float(file, state->script_globals[i])) != MW_SAV1_OK)
            return result;
    if (state->script_instance_count == NULL
        || *state->script_instance_count > MW_SAV1_SCRIPT_INSTANCE_LIMIT
        || *state->script_instance_count > state->script_instance_capacity
        || (*state->script_instance_count != 0 && state->script_instances == NULL))
        return MW_SAV1_LIMIT;
    if ((result = put_u32(file, *state->script_instance_count)) != MW_SAV1_OK)
        return result;
    for (i = 0; i < *state->script_instance_count; ++i) {
        const mw_sav1_script_instance *instance = &state->script_instances[i];
        uint32_t local;
        if (instance->name[0] == '\0' || instance->instance_name[0] == '\0'
            || instance->local_count > MW_SAV1_SCRIPT_LOCAL_LIMIT
            || (instance->active != 0 && instance->active != 1))
            return MW_SAV1_BAD_FORMAT;
        if ((result = put_string(file, instance->name, sizeof(instance->name))) != MW_SAV1_OK
            || (result = put_string(file, instance->instance_name,
                                    sizeof(instance->instance_name))) != MW_SAV1_OK
            || (result = put_u32(file, instance->local_count)) != MW_SAV1_OK
            || (result = put_i32(file, instance->active)) != MW_SAV1_OK)
            return result;
        for (local = 0; local < instance->local_count; ++local)
            if ((result = put_float(file, instance->locals[local])) != MW_SAV1_OK)
                return result;
    }
    if (state->actor_count == NULL
        || *state->actor_count > MW_SAV1_ACTOR_LIMIT
        || *state->actor_count > state->actor_capacity
        || (*state->actor_count != 0 && state->actors == NULL))
        return MW_SAV1_LIMIT;
    if ((result = put_u32(file, *state->actor_count)) != MW_SAV1_OK)
        return result;
    for (i = 0; i < *state->actor_count; ++i) {
        const mw_sav1_actor_state *actor = &state->actors[i];
        uint32_t component;
        if (actor->id[0] == '\0'
            || (actor->traveling != 0 && actor->traveling != 1)
            || (actor->disabled != 0 && actor->disabled != 1))
            return MW_SAV1_BAD_FORMAT;
        if ((result = put_u32(file, actor->reference_number)) != MW_SAV1_OK
            || (result = put_u32(file, actor->content_file_index)) != MW_SAV1_OK
            || (result = put_string(file, actor->id, sizeof(actor->id))) != MW_SAV1_OK
            || (result = put_i32(file, actor->traveling)) != MW_SAV1_OK
            || (result = put_i32(file, actor->disabled)) != MW_SAV1_OK)
            return result;
        if ((actor->wandering != 0 && actor->wandering != 1)
            || (actor->wander_command_valid != 0 && actor->wander_command_valid != 1)
            || (actor->wander_target_active != 0 && actor->wander_target_active != 1)
            || (actor->wander_indefinite != 0 && actor->wander_indefinite != 1)
            || actor->wander_time < 0 || actor->wander_time > 23
            || actor->wander_radius < 0.0f || actor->wander_radius > 32767.0f
            || actor->wander_duration < 0.0f || actor->wander_duration > 32767.0f
            || actor->wander_duration_remaining < 0.0f || actor->wander_wait < 0.0f)
            return MW_SAV1_BAD_FORMAT;
        if ((result = put_i32(file, actor->wandering)) != MW_SAV1_OK
            || (result = put_i32(file, actor->wander_target_active)) != MW_SAV1_OK
            || (result = put_i32(file, actor->wander_indefinite)) != MW_SAV1_OK
            || (result = put_i32(file, actor->wander_time)) != MW_SAV1_OK)
            return result;
        if ((result = put_i32(file, actor->wander_command_valid)) != MW_SAV1_OK)
            return result;
        for (component = 0; component < 3; ++component)
            if ((result = put_float(file, actor->wander_origin[component])) != MW_SAV1_OK)
                return result;
        for (component = 0; component < 3; ++component)
            if ((result = put_float(file, actor->wander_target[component])) != MW_SAV1_OK)
                return result;
        if ((result = put_float(file, actor->wander_radius)) != MW_SAV1_OK
            || (result = put_float(file, actor->wander_duration)) != MW_SAV1_OK
            || (result = put_float(file, actor->wander_duration_remaining)) != MW_SAV1_OK
            || (result = put_float(file, actor->wander_wait)) != MW_SAV1_OK)
            return result;
        if ((actor->has_social_state != 0 && actor->has_social_state != 1)
            || actor->disposition < 0 || actor->disposition > 100
            || actor->fight < 0 || actor->fight > 100
            || actor->hello < 0 || actor->hello > 100
            || actor->health < 0 || actor->health_max < 0
            || actor->health > actor->health_max
            || actor->fatigue < 0 || actor->fatigue_max < 0
            || actor->fatigue > actor->fatigue_max
            || (actor->hostile != 0 && actor->hostile != 1)
            || (actor->aggressor != 0 && actor->aggressor != 1)
            || (actor->pursuing_player != 0 && actor->pursuing_player != 1)
            || actor->ammunition_remaining < -1)
            return MW_SAV1_BAD_FORMAT;
        if ((result = put_i32(file, actor->has_social_state)) != MW_SAV1_OK
            || (result = put_i32(file, actor->disposition)) != MW_SAV1_OK
            || (result = put_i32(file, actor->fight)) != MW_SAV1_OK
            || (result = put_i32(file, actor->hello)) != MW_SAV1_OK)
            return result;
        if ((result = put_i32(file, actor->health)) != MW_SAV1_OK
            || (result = put_i32(file, actor->health_max)) != MW_SAV1_OK
            || (result = put_i32(file, actor->fatigue)) != MW_SAV1_OK
            || (result = put_i32(file, actor->fatigue_max)) != MW_SAV1_OK)
            return result;
        if ((result = put_i32(file, actor->hostile)) != MW_SAV1_OK)
            return result;
        if ((result = put_i32(file, actor->ammunition_remaining)) != MW_SAV1_OK)
            return result;
        if ((result = put_i32(file, actor->aggressor)) != MW_SAV1_OK)
            return result;
        if ((result = put_i32(file, actor->pursuing_player)) != MW_SAV1_OK)
            return result;
        for (component = 0; component < 3; ++component)
            if ((result = put_float(file, actor->position[component])) != MW_SAV1_OK)
                return result;
        for (component = 0; component < 3; ++component)
            if ((result = put_float(file, actor->rotation[component])) != MW_SAV1_OK)
                return result;
        for (component = 0; component < 3; ++component)
            if ((result = put_float(file, actor->travel_target[component])) != MW_SAV1_OK)
                return result;
    }
    if (state->container_count == NULL
        || *state->container_count > MW_SAV1_CONTAINER_LIMIT
        || *state->container_count > state->container_capacity
        || (*state->container_count != 0 && state->containers == NULL))
        return MW_SAV1_LIMIT;
    if ((result = put_u32(file, *state->container_count)) != MW_SAV1_OK)
        return result;
    for (i = 0; i < *state->container_count; ++i) {
        const mw_sav1_container_state *container = &state->containers[i];
        uint32_t item_index;
        if (container->cell[0] == '\0' || container->id[0] == '\0'
            || container->inventory.count > MW_INVENTORY_ITEM_LIMIT)
            return MW_SAV1_BAD_FORMAT;
        if ((result = put_u32(file, container->content_file_index)) != MW_SAV1_OK
            || (result = put_u32(file, container->reference_number)) != MW_SAV1_OK
            || (result = put_string(file, container->cell,
                                    sizeof(container->cell))) != MW_SAV1_OK
            || (result = put_string(file, container->id,
                                    sizeof(container->id))) != MW_SAV1_OK
            || (result = put_u32(file, container->inventory.count)) != MW_SAV1_OK)
            return result;
        for (item_index = 0; item_index < container->inventory.count; ++item_index) {
            const mw_inventory_item *item = &container->inventory.items[item_index];
            size_t length = strlen(item->id);
            unsigned char encoded_length;
            if (length == 0 || length >= sizeof(item->id) || item->count <= 0)
                return MW_SAV1_BAD_FORMAT;
            encoded_length = (unsigned char)length;
            if ((result = put_bytes(file, &encoded_length, 1)) != MW_SAV1_OK
                || (result = put_bytes(file, item->id, length)) != MW_SAV1_OK
                || (result = put_i32(file, item->count)) != MW_SAV1_OK)
                return result;
        }
    }
    if ((result = put_string(file, state->equipped_weapon,
                             sizeof(state->equipped_weapon))) != MW_SAV1_OK)
        return result;
    for (i = 0; i < MW_SAV1_EQUIPPED_ARMOR_COUNT; ++i)
        if ((result = put_string(file, state->equipped_armor[i],
                                 sizeof(state->equipped_armor[i]))) != MW_SAV1_OK)
            return result;
    {
        uint32_t reference_count = state->reference_state_count != NULL
            ? *state->reference_state_count : 0;
        if (reference_count > MW_SAV1_REFERENCE_STATE_LIMIT
            || reference_count > state->reference_state_capacity
            || (reference_count != 0 && state->reference_states == NULL))
            return MW_SAV1_LIMIT;
        if ((result = put_u32(file, reference_count)) != MW_SAV1_OK)
            return result;
        for (i = 0; i < reference_count; ++i) {
            const mw_sav1_reference_state *reference = &state->reference_states[i];
            if (reference->flags == 0
                || (reference->flags & ~(MW_SAV1_REFERENCE_UNLOCKED
                                         | MW_SAV1_REFERENCE_TRAP_DISARMED)) != 0)
                return MW_SAV1_BAD_FORMAT;
            if ((result = put_u32(file, reference->content_file_index)) != MW_SAV1_OK
                || (result = put_u32(file, reference->reference_number)) != MW_SAV1_OK
                || (result = put_u32(file, reference->flags)) != MW_SAV1_OK)
                return result;
        }
    }
    if ((result = put_string(file, state->birthsign,
                             sizeof(state->birthsign))) != MW_SAV1_OK)
        return result;
    {
        uint32_t learned_count = state->learned_spell_count != NULL
            ? *state->learned_spell_count : 0;
        if (learned_count > MW_SAV1_SPELL_LIMIT
            || learned_count > state->learned_spell_capacity
            || (learned_count != 0 && state->learned_spells == NULL))
            return MW_SAV1_LIMIT;
        if ((result = put_u32(file, learned_count)) != MW_SAV1_OK)
            return result;
        for (i = 0; i < learned_count; ++i) {
            const char *spell = state->learned_spells[i];
            if (spell[0] == '\0')
                return MW_SAV1_BAD_FORMAT;
            if ((result = put_string(file, spell,
                                     MW_SAV1_CELL_CAPACITY)) != MW_SAV1_OK)
                return result;
        }
    }
    return MW_SAV1_OK;
}

static enum mw_sav1_result parse_payload(FILE *file, mw_sav1_state *state,
                                         int apply, uint32_t version)
{
    mw_inventory parsed_inventory;
    mw_player_stats parsed_player;
    char parsed_cell[MW_SAV1_CELL_CAPACITY];
    char parsed_path[MW_SAV1_PATH_CAPACITY];
    char equipped_weapon[MW_INVENTORY_ID_CAPACITY] = "";
    char equipped_armor[MW_SAV1_EQUIPPED_ARMOR_COUNT][MW_INVENTORY_ID_CAPACITY] = {{0}};
    int32_t is_exterior, grid_x, grid_y;
    float position[3], yaw;
    uint32_t count, i;
    enum mw_sav1_result result;
    memset(&parsed_inventory, 0, sizeof(parsed_inventory));
    memset(parsed_cell, 0, sizeof(parsed_cell));
    memset(parsed_path, 0, sizeof(parsed_path));
    if (apply && (state->quest_count == NULL || state->journal_entry_count == NULL
        || state->known_topic_count == NULL || state->talked_actor_count == NULL
        || (version >= 3 && state->script_instance_count == NULL)
        || (version >= 4 && state->actor_count == NULL)
        || (version >= 17 && state->container_count == NULL)))
        return MW_SAV1_BAD_FORMAT;
    if (apply && version < 3 && state->script_instance_count != NULL)
        *state->script_instance_count = 0;
    if (apply && version < 4 && state->actor_count != NULL)
        *state->actor_count = 0;
    if (apply && version < 17 && state->container_count != NULL)
        *state->container_count = 0;
    if ((result = get_string(file, parsed_cell, sizeof(parsed_cell), 1)) != MW_SAV1_OK
        || (result = get_string(file, parsed_path, sizeof(parsed_path), 1)) != MW_SAV1_OK
        || (result = get_i32(file, &is_exterior)) != MW_SAV1_OK
        || (result = get_i32(file, &grid_x)) != MW_SAV1_OK
        || (result = get_i32(file, &grid_y)) != MW_SAV1_OK)
        return result;
    for (i = 0; i < 3; ++i)
        if ((result = get_float(file, &position[i])) != MW_SAV1_OK) return result;
    if ((result = get_float(file, &yaw)) != MW_SAV1_OK
        || (result = read_player(file, &parsed_player, 1, version)) != MW_SAV1_OK
        || (result = get_u32(file, &count)) != MW_SAV1_OK)
        return result;
    if (parsed_cell[0] == '\0' || parsed_path[0] == '\0'
        || (is_exterior != 0 && is_exterior != 1)
        || count > MW_INVENTORY_ITEM_LIMIT)
        return MW_SAV1_BAD_FORMAT;
    parsed_inventory.count = count;
    for (i = 0; i < count; ++i) {
        unsigned char length;
        mw_inventory_item *item = &parsed_inventory.items[i];
        if ((result = get_bytes(file, &length, 1)) != MW_SAV1_OK) return result;
        if (length == 0 || length >= sizeof(item->id)) return MW_SAV1_BAD_FORMAT;
        if ((result = get_bytes(file, item->id, length)) != MW_SAV1_OK
            || (result = get_i32(file, &item->count)) != MW_SAV1_OK)
            return result;
        item->id[length] = '\0';
        if (item->count <= 0 || memchr(item->id, '\0', length) != NULL)
            return MW_SAV1_BAD_FORMAT;
    }
    if ((result = get_u32(file, &count)) != MW_SAV1_OK) return result;
    if (count > MW_SAV1_JOURNAL_QUEST_LIMIT
        || (count != 0 && (state->quests == NULL || state->quest_count == NULL)))
        return MW_SAV1_LIMIT;
    if (apply) *state->quest_count = count;
    for (i = 0; i < count; ++i) {
        char text[MW_SAV1_PATH_CAPACITY];
        int32_t stage;
        if ((result = get_string(file, text, MW_SAV1_CELL_CAPACITY, 1)) != MW_SAV1_OK
            || (result = get_i32(file, &stage)) != MW_SAV1_OK) return result;
        if (text[0] == '\0') return MW_SAV1_BAD_FORMAT;
        if (apply) {
            memcpy(state->quests[i].quest_id, text, strlen(text) + 1);
            state->quests[i].index = stage;
        }
    }
    if ((result = get_u32(file, &count)) != MW_SAV1_OK) return result;
    if (count > MW_SAV1_JOURNAL_ENTRY_LIMIT
        || (count != 0 && (state->journal_entries == NULL
                           || state->journal_entry_count == NULL)))
        return MW_SAV1_LIMIT;
    if (apply) *state->journal_entry_count = count;
    for (i = 0; i < count; ++i) {
        char quest[MW_SAV1_CELL_CAPACITY];
        char text[MW_SAV1_TEXT_CAPACITY];
        int32_t stage;
        if ((result = get_string(file, quest, sizeof(quest), 1)) != MW_SAV1_OK
            || (result = get_i32(file, &stage)) != MW_SAV1_OK
            || (result = get_string(file, text, sizeof(text), 1)) != MW_SAV1_OK)
            return result;
        if (quest[0] == '\0') return MW_SAV1_BAD_FORMAT;
        if (apply) {
            snprintf(state->journal_entries[i].quest_id,
                     sizeof(state->journal_entries[i].quest_id), "%s", quest);
            state->journal_entries[i].index = stage;
            snprintf(state->journal_entries[i].text,
                     sizeof(state->journal_entries[i].text), "%s", text);
        }
    }
    if ((result = get_u32(file, &count)) != MW_SAV1_OK) return result;
    if (count > MW_SAV1_TOPIC_LIMIT
        || (count != 0 && (state->known_topics == NULL || state->known_topic_count == NULL)))
        return MW_SAV1_LIMIT;
    if (apply) *state->known_topic_count = count;
    for (i = 0; i < count; ++i) {
        char text[MW_SAV1_CELL_CAPACITY];
        if ((result = get_string(file, text, sizeof(text), 1)) != MW_SAV1_OK) return result;
        if (text[0] == '\0') return MW_SAV1_BAD_FORMAT;
        if (apply) snprintf(state->known_topics[i], MW_SAV1_CELL_CAPACITY, "%s", text);
    }
    if ((result = get_u32(file, &count)) != MW_SAV1_OK) return result;
    if (count > MW_SAV1_TALKED_ACTOR_LIMIT
        || (count != 0 && (state->talked_actors == NULL || state->talked_actor_count == NULL)))
        return MW_SAV1_LIMIT;
    if (apply) *state->talked_actor_count = count;
    for (i = 0; i < count; ++i) {
        char text[MW_SAV1_CELL_CAPACITY];
        if ((result = get_string(file, text, sizeof(text), 1)) != MW_SAV1_OK) return result;
        if (text[0] == '\0') return MW_SAV1_BAD_FORMAT;
        if (apply) snprintf(state->talked_actors[i], MW_SAV1_CELL_CAPACITY, "%s", text);
    }
    if (version >= 2) {
        uint32_t global_count;
        if ((result = get_u32(file, &global_count)) != MW_SAV1_OK) return result;
        if (global_count > MW_SAV1_GLOBAL_LIMIT
            || global_count != state->script_global_capacity
            || (global_count != 0 && state->script_globals == NULL))
            return MW_SAV1_LIMIT;
        for (i = 0; i < global_count; ++i) {
            float value;
            if ((result = get_float(file, &value)) != MW_SAV1_OK) return result;
            if (apply) state->script_globals[i] = value;
        }
        if (apply) state->script_global_count = global_count;
    }
    if (version >= 3) {
        uint32_t instance_count;
        if ((result = get_u32(file, &instance_count)) != MW_SAV1_OK)
            return result;
        if (instance_count > MW_SAV1_SCRIPT_INSTANCE_LIMIT
            || (instance_count != 0
                && (state->script_instances == NULL
                    || instance_count > state->script_instance_capacity)))
            return MW_SAV1_LIMIT;
        for (i = 0; i < instance_count; ++i) {
            mw_sav1_script_instance parsed;
            uint32_t local;
            memset(&parsed, 0, sizeof(parsed));
            if ((result = get_string(file, parsed.name, sizeof(parsed.name), 1)) != MW_SAV1_OK)
                return result;
            if (version >= 21) {
                if ((result = get_string(file, parsed.instance_name,
                                         sizeof(parsed.instance_name), 1)) != MW_SAV1_OK)
                    return result;
            } else {
                memcpy(parsed.instance_name, parsed.name, sizeof(parsed.name));
            }
            if ((result = get_u32(file, &parsed.local_count)) != MW_SAV1_OK
                || (result = get_i32(file, &parsed.active)) != MW_SAV1_OK)
                return result;
            if (parsed.name[0] == '\0' || parsed.instance_name[0] == '\0'
                || parsed.local_count > MW_SAV1_SCRIPT_LOCAL_LIMIT
                || (parsed.active != 0 && parsed.active != 1))
                return MW_SAV1_BAD_FORMAT;
            for (local = 0; local < parsed.local_count; ++local)
                if ((result = get_float(file, &parsed.locals[local])) != MW_SAV1_OK)
                    return result;
            if (apply) state->script_instances[i] = parsed;
        }
        if (apply) *state->script_instance_count = instance_count;
    }
    if (version >= 4) {
        uint32_t actor_count;
        if ((result = get_u32(file, &actor_count)) != MW_SAV1_OK)
            return result;
        if (actor_count > MW_SAV1_ACTOR_LIMIT
            || (actor_count != 0 && (state->actors == NULL
                || state->actor_count == NULL
                || actor_count > state->actor_capacity)))
            return MW_SAV1_LIMIT;
        for (i = 0; i < actor_count; ++i) {
            mw_sav1_actor_state parsed;
            uint32_t component;
            memset(&parsed, 0, sizeof(parsed));
            if ((result = get_u32(file, &parsed.reference_number)) != MW_SAV1_OK)
                return result;
            if (version >= 22
                && (result = get_u32(file, &parsed.content_file_index)) != MW_SAV1_OK)
                return result;
            if ((result = get_string(file, parsed.id, sizeof(parsed.id), 1)) != MW_SAV1_OK
                || (result = get_i32(file, &parsed.traveling)) != MW_SAV1_OK)
                return result;
            if (version >= 5
                && (result = get_i32(file, &parsed.disabled)) != MW_SAV1_OK)
                return result;
            if (parsed.id[0] == '\0'
                || (parsed.traveling != 0 && parsed.traveling != 1)
                || (parsed.disabled != 0 && parsed.disabled != 1))
                return MW_SAV1_BAD_FORMAT;
            if (version < 6) {
                for (component = 0; component < 3; ++component)
                    if ((result = get_float(file, &parsed.position[component])) != MW_SAV1_OK)
                        return result;
                for (component = 0; component < 3; ++component)
                    if ((result = get_float(file, &parsed.rotation[component])) != MW_SAV1_OK)
                        return result;
                for (component = 0; component < 3; ++component)
                    if ((result = get_float(file, &parsed.travel_target[component])) != MW_SAV1_OK)
                        return result;
            }
            if (version >= 6) {
                if ((result = get_i32(file, &parsed.wandering)) != MW_SAV1_OK
                    || (result = get_i32(file, &parsed.wander_target_active)) != MW_SAV1_OK
                    || (result = get_i32(file, &parsed.wander_indefinite)) != MW_SAV1_OK
                    || (result = get_i32(file, &parsed.wander_time)) != MW_SAV1_OK)
                    return result;
                if (version >= 7) {
                    if ((result = get_i32(file, &parsed.wander_command_valid)) != MW_SAV1_OK)
                        return result;
                }
                for (component = 0; component < 3; ++component)
                    if ((result = get_float(file, &parsed.wander_origin[component])) != MW_SAV1_OK)
                        return result;
                for (component = 0; component < 3; ++component)
                    if ((result = get_float(file, &parsed.wander_target[component])) != MW_SAV1_OK)
                        return result;
                if ((result = get_float(file, &parsed.wander_radius)) != MW_SAV1_OK
                    || (result = get_float(file, &parsed.wander_duration)) != MW_SAV1_OK
                    || (result = get_float(file, &parsed.wander_duration_remaining)) != MW_SAV1_OK
                    || (result = get_float(file, &parsed.wander_wait)) != MW_SAV1_OK)
                    return result;
                if (version >= 8) {
                    if ((result = get_i32(file, &parsed.has_social_state)) != MW_SAV1_OK
                        || (result = get_i32(file, &parsed.disposition)) != MW_SAV1_OK
                        || (result = get_i32(file, &parsed.fight)) != MW_SAV1_OK
                        || (result = get_i32(file, &parsed.hello)) != MW_SAV1_OK)
                        return result;
                }
                if (version >= 12
                    && ((result = get_i32(file, &parsed.health)) != MW_SAV1_OK
                        || (result = get_i32(file, &parsed.health_max)) != MW_SAV1_OK
                        || (result = get_i32(file, &parsed.fatigue)) != MW_SAV1_OK
                        || (result = get_i32(file, &parsed.fatigue_max)) != MW_SAV1_OK))
                    return result;
                if (version >= 14
                    && (result = get_i32(file, &parsed.hostile)) != MW_SAV1_OK)
                    return result;
                parsed.ammunition_remaining = -1;
                if (version >= 16
                    && (result = get_i32(file, &parsed.ammunition_remaining)) != MW_SAV1_OK)
                    return result;
                if (version >= 19
                    && (result = get_i32(file, &parsed.aggressor)) != MW_SAV1_OK)
                    return result;
                if (version >= 20
                    && (result = get_i32(file, &parsed.pursuing_player)) != MW_SAV1_OK)
                    return result;
                for (component = 0; component < 3; ++component)
                    if ((result = get_float(file, &parsed.position[component])) != MW_SAV1_OK)
                        return result;
                for (component = 0; component < 3; ++component)
                    if ((result = get_float(file, &parsed.rotation[component])) != MW_SAV1_OK)
                        return result;
                for (component = 0; component < 3; ++component)
                    if ((result = get_float(file, &parsed.travel_target[component])) != MW_SAV1_OK)
                        return result;
                if (version < 7)
                    parsed.wander_command_valid = parsed.wandering
                        || parsed.wander_target_active || parsed.wander_radius > 0.0f
                        || parsed.wander_duration > 0.0f || parsed.wander_time > 0;
                if ((parsed.wandering != 0 && parsed.wandering != 1)
                    || (parsed.wander_command_valid != 0 && parsed.wander_command_valid != 1)
                    || (parsed.wander_target_active != 0 && parsed.wander_target_active != 1)
                    || (parsed.wander_indefinite != 0 && parsed.wander_indefinite != 1)
                    || (parsed.has_social_state != 0 && parsed.has_social_state != 1)
                    || parsed.disposition < 0 || parsed.disposition > 100
                    || parsed.fight < 0 || parsed.fight > 100
                    || parsed.hello < 0 || parsed.hello > 100
                    || parsed.health < 0 || parsed.health_max < 0
                    || parsed.health > parsed.health_max
                    || parsed.fatigue < 0 || parsed.fatigue_max < 0
                    || parsed.fatigue > parsed.fatigue_max
                    || (parsed.hostile != 0 && parsed.hostile != 1)
                    || (parsed.aggressor != 0 && parsed.aggressor != 1)
                    || (parsed.pursuing_player != 0 && parsed.pursuing_player != 1)
                    || parsed.ammunition_remaining < -1
                    || parsed.wander_time < 0 || parsed.wander_time > 23
                    || parsed.wander_radius < 0.0f || parsed.wander_radius > 32767.0f
                    || parsed.wander_duration < 0.0f || parsed.wander_duration > 32767.0f
                    || parsed.wander_duration_remaining < 0.0f || parsed.wander_wait < 0.0f)
                    return MW_SAV1_BAD_FORMAT;
            }
            if (apply) state->actors[i] = parsed;
        }
        if (apply) *state->actor_count = actor_count;
    }
    if (version >= 17) {
        uint32_t container_count;
        if ((result = get_u32(file, &container_count)) != MW_SAV1_OK)
            return result;
        if (container_count > MW_SAV1_CONTAINER_LIMIT
            || (apply && (state->containers == NULL
                || state->container_count == NULL
                || container_count > state->container_capacity)))
            return MW_SAV1_LIMIT;
        for (i = 0; i < container_count; ++i) {
            mw_sav1_container_state parsed;
            uint32_t item_index;
            memset(&parsed, 0, sizeof(parsed));
            if ((version >= 23
                    && (result = get_u32(file, &parsed.content_file_index)) != MW_SAV1_OK)
                || (result = get_u32(file, &parsed.reference_number)) != MW_SAV1_OK
                || (result = get_string(file, parsed.cell,
                        sizeof(parsed.cell), 1)) != MW_SAV1_OK
                || (result = get_string(file, parsed.id,
                        sizeof(parsed.id), 1)) != MW_SAV1_OK
                || (result = get_u32(file, &parsed.inventory.count)) != MW_SAV1_OK)
                return result;
            if (parsed.cell[0] == '\0' || parsed.id[0] == '\0'
                || parsed.inventory.count > MW_INVENTORY_ITEM_LIMIT)
                return MW_SAV1_BAD_FORMAT;
            for (item_index = 0; item_index < parsed.inventory.count; ++item_index) {
                unsigned char length;
                mw_inventory_item *item = &parsed.inventory.items[item_index];
                if ((result = get_bytes(file, &length, 1)) != MW_SAV1_OK)
                    return result;
                if (length == 0 || length >= sizeof(item->id))
                    return MW_SAV1_BAD_FORMAT;
                if ((result = get_bytes(file, item->id, length)) != MW_SAV1_OK
                    || (result = get_i32(file, &item->count)) != MW_SAV1_OK)
                    return result;
                item->id[length] = '\0';
                if (item->count <= 0)
                    return MW_SAV1_BAD_FORMAT;
            }
            if (apply) state->containers[i] = parsed;
        }
        if (apply) *state->container_count = container_count;
    }
    if (version >= 13) {
        if ((result = get_string(file, equipped_weapon,
                                 sizeof(equipped_weapon), 1)) != MW_SAV1_OK)
            return result;
    }
    if (version >= 15) {
        for (i = 0; i < MW_SAV1_EQUIPPED_ARMOR_COUNT; ++i)
            if ((result = get_string(file, equipped_armor[i],
                    sizeof(equipped_armor[i]), 1)) != MW_SAV1_OK)
                return result;
    }
    if (version >= 24) {
        uint32_t reference_state_count;
        if ((result = get_u32(file, &reference_state_count)) != MW_SAV1_OK)
            return result;
        if (reference_state_count > MW_SAV1_REFERENCE_STATE_LIMIT
            || (apply && state->reference_state_count != NULL
                && (state->reference_states == NULL
                    || reference_state_count > state->reference_state_capacity)))
            return MW_SAV1_LIMIT;
        for (i = 0; i < reference_state_count; ++i) {
            mw_sav1_reference_state parsed;
            if ((result = get_u32(file, &parsed.content_file_index)) != MW_SAV1_OK
                || (result = get_u32(file, &parsed.reference_number)) != MW_SAV1_OK
                || (result = get_u32(file, &parsed.flags)) != MW_SAV1_OK)
                return result;
            if (parsed.flags == 0
                || (parsed.flags & ~(MW_SAV1_REFERENCE_UNLOCKED
                                     | MW_SAV1_REFERENCE_TRAP_DISARMED)) != 0)
                return MW_SAV1_BAD_FORMAT;
            if (apply && state->reference_state_count != NULL
                && state->reference_states != NULL)
                state->reference_states[i] = parsed;
        }
        if (apply && state->reference_state_count != NULL)
            *state->reference_state_count = reference_state_count;
    } else if (apply && state->reference_state_count != NULL) {
        *state->reference_state_count = 0;
    }
    if (version >= 25) {
        char parsed_birthsign[MW_SAV1_CELL_CAPACITY];
        uint32_t learned_count;
        if ((result = get_string(file, parsed_birthsign,
                                 sizeof(parsed_birthsign), 1)) != MW_SAV1_OK
            || (result = get_u32(file, &learned_count)) != MW_SAV1_OK)
            return result;
        if (learned_count > MW_SAV1_SPELL_LIMIT
            || (apply && state->learned_spell_count != NULL
                && (learned_count > state->learned_spell_capacity
                    || (learned_count != 0 && state->learned_spells == NULL))))
            return MW_SAV1_LIMIT;
        for (i = 0; i < learned_count; ++i) {
            char spell[MW_SAV1_CELL_CAPACITY];
            if ((result = get_string(file, spell, sizeof(spell), 1)) != MW_SAV1_OK)
                return result;
            if (spell[0] == '\0')
                return MW_SAV1_BAD_FORMAT;
            if (apply && state->learned_spell_count != NULL
                && state->learned_spells != NULL)
                memcpy(state->learned_spells[i], spell, sizeof(spell));
        }
        if (apply) {
            memcpy(state->birthsign, parsed_birthsign, sizeof(state->birthsign));
            if (state->learned_spell_count != NULL)
                *state->learned_spell_count = learned_count;
        }
    } else if (apply) {
        state->birthsign[0] = '\0';
        if (state->learned_spell_count != NULL)
            *state->learned_spell_count = 0;
    }
    if (fgetc(file) != EOF) return MW_SAV1_BAD_FORMAT;
    if (apply) {
        memcpy(state->cell_name, parsed_cell, sizeof(state->cell_name));
        memcpy(state->mesh_path, parsed_path, sizeof(state->mesh_path));
        state->is_exterior = is_exterior;
        state->grid_x = grid_x;
        state->grid_y = grid_y;
        memcpy(state->position, position, sizeof(position));
        state->yaw = yaw;
        state->player = parsed_player;
        state->inventory = parsed_inventory;
        snprintf(state->equipped_weapon, sizeof(state->equipped_weapon), "%s",
                 equipped_weapon);
        memcpy(state->equipped_armor, equipped_armor, sizeof(equipped_armor));
    }
    return MW_SAV1_OK;
}

static uint32_t crc32_file(FILE *file, uint32_t size, enum mw_sav1_result *result)
{
    unsigned char buffer[1024];
    uint32_t crc = 0xffffffffu;
    while (size != 0) {
        size_t chunk = size > sizeof(buffer) ? sizeof(buffer) : size;
        size_t i;
        if (fread(buffer, 1, chunk, file) != chunk) {
            *result = MW_SAV1_TRUNCATED;
            return 0;
        }
        for (i = 0; i < chunk; ++i) {
            unsigned int bit;
            crc ^= buffer[i];
            for (bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ (0xedb88320u & (uint32_t)-(int32_t)(crc & 1u));
        }
        size -= (uint32_t)chunk;
    }
    *result = MW_SAV1_OK;
    return crc ^ 0xffffffffu;
}

enum mw_sav1_result mw_sav1_write(const char *path, const mw_sav1_state *state)
{
    char temporary_path[MW_SAV1_PATH_CAPACITY + 8];
    unsigned char header[SAV1_HEADER_SIZE] = { 'S', 'A', 'V', '1' };
    enum mw_sav1_result result;
    FILE *file;
    long end;
    uint32_t payload_size, checksum;
    if (path == NULL || state == NULL
        || snprintf(temporary_path, sizeof(temporary_path), "%s.tmp", path)
            >= (int)sizeof(temporary_path))
        return MW_SAV1_BAD_FORMAT;
    file = fopen(temporary_path, "w+b");
    if (file == NULL) return MW_SAV1_IO_ERROR;
    result = put_bytes(file, header, sizeof(header));
    if (result == MW_SAV1_OK) result = write_payload(file, state);
    if (result != MW_SAV1_OK || fflush(file) != 0) {
        fclose(file);
        remove(temporary_path);
        return result == MW_SAV1_OK ? MW_SAV1_IO_ERROR : result;
    }
    end = ftell(file);
    if (end < (long)SAV1_HEADER_SIZE
        || (unsigned long)(end - SAV1_HEADER_SIZE) > SAV1_MAX_PAYLOAD) {
        fclose(file);
        remove(temporary_path);
        return MW_SAV1_LIMIT;
    }
    payload_size = (uint32_t)(end - SAV1_HEADER_SIZE);
    if (fseek(file, SAV1_HEADER_SIZE, SEEK_SET) != 0) {
        fclose(file);
        remove(temporary_path);
        return MW_SAV1_IO_ERROR;
    }
    checksum = crc32_file(file, payload_size, &result);
    if (result != MW_SAV1_OK || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        remove(temporary_path);
        return result == MW_SAV1_OK ? MW_SAV1_IO_ERROR : result;
    }
    write_u32(header + 4, 25);
    write_u32(header + 8, payload_size);
    write_u32(header + 12, checksum);
    result = put_bytes(file, header, sizeof(header));
    if (result == MW_SAV1_OK && fflush(file) != 0) result = MW_SAV1_IO_ERROR;
    if (fclose(file) != 0) result = MW_SAV1_IO_ERROR;
    if (result != MW_SAV1_OK || rename(temporary_path, path) != 0) {
        remove(temporary_path);
        return MW_SAV1_IO_ERROR;
    }
    return MW_SAV1_OK;
}

enum mw_sav1_result mw_sav1_probe(const char *path, mw_sav1_state *metadata)
{
    unsigned char header[SAV1_HEADER_SIZE];
    enum mw_sav1_result result;
    FILE *file;
    long length;
    uint32_t payload_size, checksum, i;
    if (path == NULL || metadata == NULL) return MW_SAV1_BAD_FORMAT;
    result = MW_SAV1_IO_ERROR;
    file = fopen(path, "rb");
    if (file == NULL) return MW_SAV1_IO_ERROR;
    if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) < (long)SAV1_HEADER_SIZE
        || length > (long)(SAV1_HEADER_SIZE + SAV1_MAX_PAYLOAD)
        || fseek(file, 0, SEEK_SET) != 0
        || get_bytes(file, header, sizeof(header)) != MW_SAV1_OK
        || memcmp(header, "SAV1", 4) != 0
        || read_u32(header + 4) < 1 || read_u32(header + 4) > 25) {
        fclose(file);
        return MW_SAV1_BAD_FORMAT;
    }
    payload_size = read_u32(header + 8);
    checksum = read_u32(header + 12);
    if (payload_size > SAV1_MAX_PAYLOAD
        || length != (long)(SAV1_HEADER_SIZE + payload_size)
        || fseek(file, SAV1_HEADER_SIZE, SEEK_SET) != 0) {
        fclose(file);
        return MW_SAV1_BAD_FORMAT;
    }
    if (crc32_file(file, payload_size, &result) != checksum || result != MW_SAV1_OK) {
        fclose(file);
        return result == MW_SAV1_OK ? MW_SAV1_BAD_FORMAT : result;
    }
    if (fseek(file, SAV1_HEADER_SIZE, SEEK_SET) != 0
        || (result = get_string(file, metadata->cell_name,
                                sizeof(metadata->cell_name), 1)) != MW_SAV1_OK
        || (result = get_string(file, metadata->mesh_path,
                                sizeof(metadata->mesh_path), 1)) != MW_SAV1_OK
        || (result = get_i32(file, &metadata->is_exterior)) != MW_SAV1_OK
        || (result = get_i32(file, &metadata->grid_x)) != MW_SAV1_OK
        || (result = get_i32(file, &metadata->grid_y)) != MW_SAV1_OK) {
        fclose(file);
        return result == MW_SAV1_OK ? MW_SAV1_IO_ERROR : result;
    }
    for (i = 0; i < 3; ++i)
        if ((result = get_float(file, &metadata->position[i])) != MW_SAV1_OK) {
            fclose(file);
            return result;
        }
    if ((result = get_float(file, &metadata->yaw)) != MW_SAV1_OK
        || (result = read_player(file, &metadata->player, 1,
                                 read_u32(header + 4))) != MW_SAV1_OK) {
        fclose(file);
        return result;
    }
    fclose(file);
    if (metadata->cell_name[0] == '\0' || metadata->mesh_path[0] == '\0'
        || (metadata->is_exterior != 0 && metadata->is_exterior != 1))
        return MW_SAV1_BAD_FORMAT;
    return MW_SAV1_OK;
}

enum mw_sav1_result mw_sav1_read(const char *path, mw_sav1_state *state)
{
    unsigned char header[SAV1_HEADER_SIZE];
    enum mw_sav1_result result;
    FILE *file;
    long length;
    uint32_t payload_size, checksum, version;
    if (path == NULL || state == NULL) return MW_SAV1_BAD_FORMAT;
    file = fopen(path, "rb");
    if (file == NULL) return MW_SAV1_IO_ERROR;
    if (fseek(file, 0, SEEK_END) != 0
        || (length = ftell(file)) < (long)SAV1_HEADER_SIZE
        || length > (long)(SAV1_HEADER_SIZE + SAV1_MAX_PAYLOAD)
        || fseek(file, 0, SEEK_SET) != 0
        || get_bytes(file, header, sizeof(header)) != MW_SAV1_OK
        || memcmp(header, "SAV1", 4) != 0
        || read_u32(header + 4) < 1 || read_u32(header + 4) > 25) {
        fclose(file);
        return MW_SAV1_BAD_FORMAT;
    }
    payload_size = read_u32(header + 8);
    checksum = read_u32(header + 12);
    version = read_u32(header + 4);
    if (payload_size > SAV1_MAX_PAYLOAD
        || length != (long)(SAV1_HEADER_SIZE + payload_size)
        || fseek(file, SAV1_HEADER_SIZE, SEEK_SET) != 0) {
        fclose(file);
        return MW_SAV1_BAD_FORMAT;
    }
    if (crc32_file(file, payload_size, &result) != checksum || result != MW_SAV1_OK) {
        fclose(file);
        return result == MW_SAV1_OK ? MW_SAV1_BAD_FORMAT : result;
    }
    result = MW_SAV1_IO_ERROR;
    if (fseek(file, SAV1_HEADER_SIZE, SEEK_SET) != 0
        || (result = parse_payload(file, state, 0, version)) != MW_SAV1_OK
        || fseek(file, SAV1_HEADER_SIZE, SEEK_SET) != 0
        || (result = parse_payload(file, state, 1, version)) != MW_SAV1_OK) {
        fclose(file);
        return result == MW_SAV1_OK ? MW_SAV1_IO_ERROR : result;
    }
    fclose(file);
    return MW_SAV1_OK;
}
