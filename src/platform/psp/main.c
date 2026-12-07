#include <pspdebug.h>
#include <pspdisplay.h>
#include <psppower.h>
#include <pspkernel.h>
#include <pspsysmem.h>
#include <pspmoduleinfo.h>
#include <ctype.h>
#include <math.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "components/input/input.h"
#include "components/input/settings.h"
#include "components/esm3/reader.h"
#include "components/esm3/ref1.h"
#include "components/physics/pathgrid.h"
#include "components/physics/ray_pick.h"
#include "components/dialogue/dlg1.h"
#include "components/dialogue/select.h"
#include "components/items/itm1.h"
#include "components/items/cnt1.h"
#include "components/items/container_cache.h"
#include "components/items/inventory.h"
#include "components/items/use.h"
#include "components/items/armor.h"
#include "components/player/ply1.h"
#include "components/player/stats.h"
#include "components/player/fall_damage.h"
#include "components/combat/combat.h"
#include "components/crime/crime.h"
#include "components/save/sav1.h"
#include "components/save/slots.h"
#include "components/perf/frame_stats.h"
#include "components/magic/spell.h"
#include "components/magic/effects.h"
#include "components/magic/active.h"
#include "components/script/mws1.h"
#include "components/script/vm.h"
#include "components/world/clock.h"
#include "platform/psp/input_psp.h"
#include "platform/psp/room_demo.h"

PSP_MODULE_INFO("MorrowindPSP", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(12 * 1024);

#define BLOCK_TEST_FLAG "ms0:/PSP/GAME/MorrowindPSP/data/block-test.flag"
#define GAME_DATA_PATH "ms0:/PSP/GAME/MorrowindPSP/data/Morrowind.esm"
#define GAME_INDEX_PATH "ms0:/PSP/GAME/MorrowindPSP/data/Morrowind.esm.mwidx"
#define GAME_DATA_ROOT "ms0:/PSP/GAME/MorrowindPSP/data"
#define CONTENT_LIST_PATH "ms0:/PSP/GAME/MorrowindPSP/data/openmw-content.mcl"
#define DIALOGUE_PATH "ms0:/PSP/GAME/MorrowindPSP/data/dialogue.dlg"
#define SCRIPTS_PATH "ms0:/PSP/GAME/MorrowindPSP/data/scripts.mws"
#define ITEMS_PATH "ms0:/PSP/GAME/MorrowindPSP/data/items.itm"
#define CONTAINERS_PATH "ms0:/PSP/GAME/MorrowindPSP/data/containers.cnt"
#define PLAYER_DATA_PATH "ms0:/PSP/GAME/MorrowindPSP/data/player.ply"
#define SAVE_DIRECTORY "ms0:/PSP/GAME/MorrowindPSP/data"
#define CELL_PATH_ROOT "ms0:/PSP/GAME/MorrowindPSP/data/cells/"
#define FRAME_PROFILE_PATH "ms0:/PSP/GAME/MorrowindPSP/data/frame-profile.log"
#define INPUT_CONFIG_PATH "ms0:/PSP/GAME/MorrowindPSP/data/input.cfg"
#define INPUT_SETTINGS_PATH "ms0:/PSP/GAME/MorrowindPSP/data/settings.cfg"
#define HUD_COLORS_PATH "ms0:/PSP/GAME/MorrowindPSP/data/hud-colors.bin"
#define INITIAL_CELL_NAME "Imperial Prison Ship"
#define INITIAL_CELL_MESH_PATH CELL_PATH_ROOT "imperial-prison-ship/cell.pms"
#define NEW_GAME_YAW 5.93411945678f
#define PROBE_CELL_NAME "Seyda Neen, Census and Excise Office"
#define PROBE_REFERENCE_LIMIT 3
#define CELL_REFERENCE_LIMIT 1024
#define INTERACTION_DOOR_LIMIT 64
#define INTERACTION_ACTOR_LIMIT 64
#define INTERACTION_PICKUP_LIMIT 128
#define INTERACTION_CONTAINER_LIMIT 64
#define CONVERSATION_TOPIC_LIMIT 4096
#define CONVERSATION_PAY_FINE_TOPIC UINT32_MAX
#define TALKED_ACTOR_LIMIT 512
#define KNOWN_TOPIC_LIMIT 512
#define DIALOGUE_CHOICE_LIMIT 8
#define PLAYER_SPELL_LIMIT 32
#define SCRIPT_MESSAGE_BUTTON_LIMIT 8
#define JOURNAL_QUEST_LIMIT MW_SAV1_JOURNAL_QUEST_LIMIT
#define JOURNAL_ENTRY_LIMIT MW_SAV1_JOURNAL_ENTRY_LIMIT

static char next_land_texture_paths[MW_ESM3_LAND_TEXTURE_COUNT]
    [MWPSP_TEXTURE_PATH_CAPACITY];

static int script_name_equal(const char *left, const char *right);
static int32_t journal_get_index(const char *quest_id);
static void recalculate_player_inventory_weight(void);
static void load_birthsigns(void);
static int find_spell_record(const char *spell_id,
                             mw_esm3_spell_record *spell);
static void refresh_player_spellbook(void);
static int player_learn_spell(const char *spell_id);
static int player_forget_spell(const char *spell_id);
static int player_has_spell(const char *spell_id);
static int player_armor_is_equipped(const char *item_id);
static float player_armor_rating(void);
static int player_skill_index(const char *name);
static int player_block_moving_forward;
static int block_test_mode;

typedef struct interaction_actor {
    mw_esm3_cell_ref reference;
    char id[MW_ESM3_CELL_NAME_CAPACITY];
    char race[MW_ESM3_CELL_NAME_CAPACITY];
    char class_id[MW_ESM3_CELL_NAME_CAPACITY];
    char faction[MW_ESM3_CELL_NAME_CAPACITY];
    char script_id[MW_ESM3_CELL_NAME_CAPACITY];
    char script_name[MW_SCRIPT_VALUE_TEXT_CAPACITY];
    char instance_name[MW_SCRIPT_INSTANCE_NAME_CAPACITY];
    char name[MW_ESM3_CELL_NAME_CAPACITY];
    int32_t sex;
    int32_t rank;
    int32_t disposition;
    int creature;
    int32_t level;
    int32_t fight;
    int32_t hello;
    int32_t alarm;
    int32_t flee;
    int32_t attributes[8];
    int32_t health;
    int32_t health_max;
    int32_t fatigue;
    int32_t fatigue_max;
    int32_t hand_to_hand;
    int32_t creature_combat;
    int32_t creature_attacks[3][2];
    char weapon_id[MW_ITM1_STRING_CAPACITY];
    char ammunition_id[MW_ITM1_STRING_CAPACITY];
    mw_itm1_info weapon_info;
    mw_itm1_info ammunition_info;
    int32_t ammunition_remaining;
    int combat_weapon_ready;
    int hostile;
    int aggressor;
    int pursuing_player;
    float awareness_cooldown;
    float combat_cooldown;
    int talked_to_pc;
    uint32_t first_topic;
    uint32_t topic_count;
} interaction_actor;

typedef struct interaction_pickup {
    mw_esm3_cell_ref reference;
    char name[MW_ITM1_STRING_CAPACITY];
} interaction_pickup;

typedef struct interaction_container {
    mw_esm3_cell_ref reference;
    char name[MW_CNT1_STRING_CAPACITY];
} interaction_container;

typedef struct dialogue_choice {
    char text[112];
    int32_t value;
} dialogue_choice;

typedef mw_sav1_journal_quest journal_progress;
typedef mw_sav1_journal_entry journal_entry;

static const float new_game_position[3] = { 61.0f, -135.0f, 24.0f };
static mw_esm3_cell_ref interaction_doors[INTERACTION_DOOR_LIMIT];
static mw_esm3_cell_ref merged_cell_references[CELL_REFERENCE_LIMIT];
static uint32_t active_merged_reference_count;
/* Refs already collected by the cell loader. Re-reading the CELL record after
   the mesh and textures are resident can fail with a fragmented/bad_alloc heap. */
static uint32_t loaded_cell_reference_count;
static char loaded_cell_reference_name[MW_ESM3_CELL_NAME_CAPACITY];
static int loaded_cell_reference_exterior;
static int loaded_cell_reference_grid_x;
static int loaded_cell_reference_grid_y;
static interaction_actor interaction_actors[INTERACTION_ACTOR_LIMIT];
static interaction_pickup interaction_pickups[INTERACTION_PICKUP_LIMIT];
static interaction_container interaction_containers[INTERACTION_CONTAINER_LIMIT];
static mw_esm3_index *script_world_index;
static char *script_current_cell;
static char *script_current_mesh_path;
static int *script_current_is_exterior;
static int *script_current_grid_x;
static int *script_current_grid_y;
static char talked_actor_ids[TALKED_ACTOR_LIMIT][MW_ESM3_CELL_NAME_CAPACITY];
static mw_dlg1_file dialogue_data;
static enum mw_dlg1_result dialogue_result = MW_DLG1_IO_ERROR;
static mw_mws1_file script_data;
static enum mw_mws1_result script_result = MW_MWS1_IO_ERROR;
static enum mw_mws1_result script_image_result = MW_MWS1_IO_ERROR;
static mw_script_vm script_runtime;
static enum mw_script_vm_result script_vm_result = MW_SCRIPT_VM_INVALID;
static int script_vm_ready;
static mw_itm1_file item_catalog;
static int item_catalog_ready;
static mw_cnt1_file container_catalog;
static int container_catalog_ready;
static mw_inventory player_inventory;
static mw_container_cache container_cache_store;
static mw_container_cache_entry *active_container_entry;
static mw_inventory *active_container_inventory;
static interaction_container *open_container_target;
static int container_open;
static uint32_t container_selected;
static float player_inventory_weight;
static mw_ply1_file player_data;
static int player_data_ready;
static mw_player_stats player_stats;
static int player_stats_ready;
static char player_spell_ids[PLAYER_SPELL_LIMIT][MW_ESM3_MAGIC_ID_CAPACITY];
static uint32_t player_spell_count;
static FILE *spellbook_log;
static char learned_spell_ids[PLAYER_SPELL_LIMIT][MW_SAV1_CELL_CAPACITY];
static uint32_t learned_spell_count;
static char player_birthsign_id[MW_SAV1_CELL_CAPACITY];
static uint32_t birthsign_count;
static int birthsigns_loaded;
static enum mw_esm3_result birthsign_result = MW_ESM3_IO_ERROR;
static mw_esm3_birthsign_record birthsign_records[PLAYER_SPELL_LIMIT];

/* Race and birthsign power records are read with the upstream OpenMW readers
   before the cell claims the heap, then reused from static storage. */
#define SPELL_CACHE_LIMIT 64
#define RACE_CACHE_LIMIT 16
#define EFFECT_CACHE_LIMIT 64
#define MAGIC_CACHE_EFFECT_LIMIT 8
typedef struct magic_cached_effect {
    char effect_id[48];
    int32_t range;
    int32_t area;
    int32_t duration;
    int32_t magnitude_min;
    int32_t magnitude_max;
    int32_t effect_index;
} magic_cached_effect;
typedef struct magic_cached_spell {
    char id[48];
    char name[96];
    int32_t type;
    int32_t cost;
    int32_t flags;
    uint32_t effect_count;
    magic_cached_effect effects[MAGIC_CACHE_EFFECT_LIMIT];
} magic_cached_spell;
typedef struct magic_cached_race {
    char id[48];
    mw_esm3_race_record record;
    int valid;
} magic_cached_race;
typedef struct magic_cached_effect_info {
    char id[48];
    mw_esm3_magic_effect_record record;
} magic_cached_effect_info;
static magic_cached_spell spell_cache[SPELL_CACHE_LIMIT];
static uint32_t spell_cache_count;
static magic_cached_race race_cache[RACE_CACHE_LIMIT];
static uint32_t race_cache_count;
static magic_cached_effect_info effect_cache[EFFECT_CACHE_LIMIT];
static uint32_t effect_cache_count;
static uint32_t magic_cache_failures;
static uint32_t birthsign_selected;
static float player_power_used_hours[PLAYER_SPELL_LIMIT];
static int player_power_used_valid[PLAYER_SPELL_LIMIT];
static uint32_t magic_selected;
static int magic_menu_open;
static mw_magic_active_list player_active_effects;
static char magic_message[192];
static char combat_feedback[96];
static uint32_t combat_feedback_frames;
static int player_attack_charge_active;
static uint32_t player_attack_charge_reference;
static uint32_t player_attack_charge_content_file;
static float player_attack_charge;
static float player_attack_charge_speed = 1.0f;
static float player_attack_move_forward;
static float player_attack_move_strafe;
static int player_dead;
static float player_fatigue_fraction;
static mw_sav1_state save_state;
static mw_sav1_script_instance save_script_instances[MW_SAV1_SCRIPT_INSTANCE_LIMIT];
static mw_sav1_actor_state save_actor_states[MW_SAV1_ACTOR_LIMIT];
static uint32_t save_actor_state_count;
static mw_sav1_container_state save_container_states[MW_SAV1_CONTAINER_LIMIT];
static uint32_t save_container_state_count;
static mw_sav1_reference_state save_reference_states[MW_SAV1_REFERENCE_STATE_LIMIT];
static uint32_t save_reference_state_count;
static uint32_t save_script_instance_count;
static int save_menu_open;
static int save_menu_selected;
static int save_menu_wait_hours = 1;
static int levelup_open;
static uint32_t levelup_attribute_cursor;
static uint32_t levelup_attribute_choice_count;
static uint32_t levelup_attribute_choices[3];
static uint8_t save_slots_available[MW_SAVE_SLOT_COUNT];
static uint32_t save_slot_selected;
static int save_slot_available;
static char save_menu_message[128];
static char player_skill_names[MW_PLAYER_SKILL_COUNT][MW_PLY1_STRING_CAPACITY];
static uint32_t interaction_door_count;
static uint32_t interaction_actor_count;
static uint32_t interaction_pickup_count;
static uint32_t interaction_container_count;
static uint32_t script_speech_frames;
static char script_speech_text[256];
static char script_activated_actor[MW_ESM3_CELL_NAME_CAPACITY];
static int script_message_active;
static int script_message_just_opened;
static int script_message_result_ready;
static int script_message_result;
static uint32_t script_message_button_count;
static uint32_t script_message_button_selected;
static char script_message_text[256];
static char script_message_buttons[SCRIPT_MESSAGE_BUTTON_LIMIT][MW_SCRIPT_VALUE_TEXT_CAPACITY];
static int player_controls_disabled;
static int player_jumping_disabled;
static mw_input_settings input_settings;
static int skip_unimplemented_intro;
static float script_frame_seconds = 1.0f / 60.0f;
static uint32_t previous_script_frame_time;
static int script_frame_time_valid;
static FILE *frame_profile_file;
static char frame_profile_buffer[2048];
static uint32_t frame_profile_windows_since_flush;
static int interaction_doors_valid;
static int interaction_actors_valid;
static int actor_social_restore_pending;
static int capture_actor_states(void);
static void restore_actor_states(void);
static uint32_t reference_saved_flags(uint32_t content_file_index,
                                     uint32_t reference_number);
static int interaction_doors_exterior;
static int interaction_doors_grid_x;
static int interaction_doors_grid_y;
static char interaction_doors_cell[MW_ESM3_CELL_NAME_CAPACITY];
static char interaction_actors_cell[MW_ESM3_CELL_NAME_CAPACITY];
static int dialogue_active;
static int dialogue_screen;
static int conversation_goodbye;
static int dialogue_result_running;
static char dialogue_text[512];
static char dialogue_greeting[256];
static uint32_t conversation_topics[CONVERSATION_TOPIC_LIMIT];
static uint32_t conversation_topic_count;
static uint32_t conversation_topic_selected;
static int conversation_pay_fine_available;
static interaction_actor *conversation_actor;
static uint32_t talked_actor_count;
static char known_topics[KNOWN_TOPIC_LIMIT][MW_ESM3_CELL_NAME_CAPACITY];
static uint32_t known_topic_count;
static dialogue_choice conversation_choices[DIALOGUE_CHOICE_LIMIT];
static uint32_t conversation_choice_count;
static uint32_t conversation_choice_selected;
static uint32_t conversation_active_topic;
static char conversation_response_line[384];
static journal_progress journal_quests[JOURNAL_QUEST_LIMIT];
static uint32_t journal_quest_count;
static journal_entry journal_entries[JOURNAL_ENTRY_LIMIT];
static uint32_t journal_entry_count;
static uint32_t journal_selected;
static int journal_open;
static int inventory_open;
static uint32_t inventory_selected;
static int inventory_name_cached;
static char player_equipped_weapon[MW_INVENTORY_ID_CAPACITY];
static char player_equipped_armor[MW_ARMOR_TYPE_COUNT][MW_INVENTORY_ID_CAPACITY];
static char inventory_message[72];
static char inventory_cached_id[MW_INVENTORY_ID_CAPACITY];
static char inventory_cached_name[MW_ITM1_STRING_CAPACITY];
static int character_creation_open;
static float character_creation_confirm_guard;
static int character_creation_step;
static uint32_t character_race_index;
static uint32_t character_class_index;
static int32_t character_sex;
static int character_preview_valid;
static uint32_t character_preview_race;
static uint32_t character_preview_class;
static int32_t character_preview_sex;

static int actor_was_talked_to(const char *actor_id)
{
    uint32_t i;
    for (i = 0; i < talked_actor_count; ++i) {
        const unsigned char *left = (const unsigned char *)talked_actor_ids[i];
        const unsigned char *right = (const unsigned char *)actor_id;
        while (*left && *right && tolower(*left) == tolower(*right)) {
            ++left;
            ++right;
        }
        if (*left == '\0' && *right == '\0')
            return 1;
    }
    return 0;
}

static void remember_talked_to_actor(const char *actor_id)
{
    if (actor_id == NULL || actor_id[0] == '\0'
        || actor_was_talked_to(actor_id)
        || talked_actor_count >= TALKED_ACTOR_LIMIT)
        return;
    snprintf(talked_actor_ids[talked_actor_count],
             sizeof(talked_actor_ids[talked_actor_count]), "%s", actor_id);
    talked_actor_count++;
}

static void copy_package_string(const mw_dlg1_file *file, uint32_t offset,
                                char destination[MW_ESM3_CELL_NAME_CAPACITY])
{
    if (mw_dlg1_read_string(file, offset, destination,
                            MW_ESM3_CELL_NAME_CAPACITY) != MW_DLG1_OK)
        destination[0] = '\0';
}

static void write_render_log(const char *state, int loaded_cell,
                             const char *mesh_path);

static void cell_name_slug(const char *name, char slug[MW_ESM3_CELL_NAME_CAPACITY])
{
    uint32_t source = 0;
    uint32_t output = 0;
    int separator = 0;

    while (name[source] != '\0') {
        unsigned char c = (unsigned char)name[source++];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            if (separator && output > 0 && output + 1 < MW_ESM3_CELL_NAME_CAPACITY - 1)
                slug[output++] = '-';
            if (output + 1 >= MW_ESM3_CELL_NAME_CAPACITY) break;
            slug[output++] = (char)c;
            separator = 0;
        } else {
            separator = 1;
        }
    }
    while (output > 0 && slug[output - 1] == '-') output--;
    if (output == 0) {
        slug[output++] = 'c';
        slug[output++] = 'e';
        slug[output++] = 'l';
        slug[output++] = 'l';
    }
    slug[output] = '\0';
}

static void write_transition_log(const char *result, const char *cell_name)
{
    FILE *file = fopen("ms0:/PSP/GAME/MorrowindPSP/data/transition.log", "wb");
    if (file == NULL) return;
    fprintf(file, "result=%s\n", result);
    if (cell_name != NULL) fprintf(file, "cell=%s\n", cell_name);
    fclose(file);
}

static int file_exists(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) return 0;
    fclose(file);
    return 1;
}

static void load_hud_colors(void)
{
    unsigned char data[13];
    FILE *file = fopen(HUD_COLORS_PATH, "rb");
    if (file == NULL) return;
    if (fread(data, 1, sizeof(data), file) == sizeof(data)
        && fgetc(file) == EOF && !ferror(file)
        && memcmp(data, "HCF1", 4) == 0)
        mwpsp_room_demo_set_hud_colors(data + 4);
    fclose(file);
}

/* Keep the canonical cell.pms path for save and companion file names. */
static int cell_geometry_exists(const char *mesh_path)
{
    char reference_path[512];
    size_t length = strlen(mesh_path);
    if (file_exists(mesh_path)) return 1;
    if (length < 4 || length >= sizeof(reference_path)
        || strcmp(mesh_path + length - 4, ".pms") != 0)
        return 0;
    memcpy(reference_path, mesh_path, length - 4);
    memcpy(reference_path + length - 4, ".nri", sizeof(".nri"));
    return file_exists(reference_path)
        || mw_esm3_content_source_count(script_world_index) != 0;
}

static int normalize_land_texture_path(const char *source, char *destination,
                                       size_t capacity)
{
    char normalized[MW_ESM3_LTEX_STRING_CAPACITY];
    char fallback[MW_ESM3_LTEX_STRING_CAPACITY];
    char vfs_candidate[MW_ESM3_LTEX_STRING_CAPACITY];
    char staged_path[MW_ESM3_CONTENT_PATH_CAPACITY + MW_ESM3_LTEX_STRING_CAPACITY];
    char *suffix;
    const char *separator;
    const char *filename;
    size_t source_length;
    size_t texture_offset = SIZE_MAX;
    size_t bookart_offset = SIZE_MAX;
    size_t i;

    if (source == NULL || destination == NULL || capacity == 0)
        return 0;
    source_length = strlen(source);
    if (source_length >= sizeof(normalized)) return 0;
    for (i = 0; i <= source_length; ++i) {
        normalized[i] = source[i] == '\\' ? '/' : (char)tolower((unsigned char)source[i]);
    }
    for (i = 0; i < source_length; ++i) {
        if ((i == 0 || normalized[i - 1] == '/')
            && texture_offset == SIZE_MAX
            && i + sizeof("textures/") - 1 <= source_length
            && memcmp(normalized + i, "textures/", sizeof("textures/") - 1) == 0) {
            texture_offset = i;
        }
        if ((i == 0 || normalized[i - 1] == '/')
            && bookart_offset == SIZE_MAX
            && i + sizeof("bookart/") - 1 <= source_length
            && memcmp(normalized + i, "bookart/", sizeof("bookart/") - 1) == 0) {
            bookart_offset = i;
        }
    }
    /* OpenMW checks its preferred top-level directory first, then bookart. */
    if (texture_offset != SIZE_MAX || bookart_offset != SIZE_MAX) {
        size_t selected_offset = texture_offset != SIZE_MAX
            ? texture_offset : bookart_offset;
        if (selected_offset != 0) {
            memmove(normalized, normalized + selected_offset,
                    source_length - selected_offset + 1);
            source_length -= selected_offset;
        }
    } else {
        if (source_length + sizeof("textures/") >= sizeof(normalized)) return 0;
        memmove(normalized + sizeof("textures/") - 1, normalized,
                source_length + 1);
        memcpy(normalized, "textures/", sizeof("textures/") - 1);
        source_length += sizeof("textures/") - 1;
    }
    suffix = strrchr(normalized, '.');
    separator = strrchr(normalized, '/');
    if (suffix == NULL || (separator != NULL && suffix < separator))
        suffix = normalized + source_length;
    if ((size_t)(suffix - normalized) + sizeof(".ptx") > sizeof(vfs_candidate))
        goto legacy_lookup;
    if (strcmp(suffix, ".ptx") == 0) {
        if (snprintf(vfs_candidate, sizeof(vfs_candidate), "vfs/%s", normalized)
                >= (int)sizeof(vfs_candidate))
            goto legacy_lookup;
    } else if (snprintf(vfs_candidate, sizeof(vfs_candidate), "vfs/%s.ptx",
                        normalized) >= (int)sizeof(vfs_candidate)) {
        goto legacy_lookup;
    }
    if (snprintf(staged_path, sizeof(staged_path), "%s/%s", GAME_DATA_ROOT,
                 vfs_candidate) >= (int)sizeof(staged_path))
        goto legacy_lookup;
    if (file_exists(staged_path)) {
        if (strlen(vfs_candidate) >= capacity) return 0;
        strcpy(destination, vfs_candidate);
        return 1;
    }
    filename = strrchr(normalized, '/');
    filename = filename == NULL ? normalized : filename + 1;
    if (strcmp(suffix, ".ptx") != 0) {
        if (snprintf(vfs_candidate, sizeof(vfs_candidate), "vfs/textures/%s.ptx",
                     filename) >= (int)sizeof(vfs_candidate))
            goto legacy_lookup;
        if (snprintf(staged_path, sizeof(staged_path), "%s/%s", GAME_DATA_ROOT,
                     vfs_candidate) >= (int)sizeof(staged_path))
            goto legacy_lookup;
        if (file_exists(staged_path)) {
            if (strlen(vfs_candidate) >= capacity) return 0;
            strcpy(destination, vfs_candidate);
            return 1;
        }
    }
legacy_lookup:
    suffix = strrchr(normalized, '.');
    separator = strrchr(normalized, '/');
    if (suffix == NULL || (separator != NULL && suffix < separator))
        suffix = normalized + source_length;
    if ((size_t)(suffix - normalized) + sizeof(".ptx") > sizeof(normalized))
        return 0;
    strcpy(suffix, ".ptx");
    if (snprintf(staged_path, sizeof(staged_path), "%s/%s", GAME_DATA_ROOT,
                 normalized) >= (int)sizeof(staged_path))
        return 0;
    if (!file_exists(staged_path)) {
        separator = strrchr(normalized, '/');
        filename = separator == NULL ? normalized : separator + 1;
        if (snprintf(fallback, sizeof(fallback), "textures/%s", filename)
                >= (int)sizeof(fallback))
            return 0;
        if (snprintf(staged_path, sizeof(staged_path), "%s/%s", GAME_DATA_ROOT,
                     fallback) >= (int)sizeof(staged_path))
            return 0;
        if (file_exists(staged_path))
            strcpy(normalized, fallback);
    }
    if (strlen(normalized) >= capacity) return 0;
    strcpy(destination, normalized);
    return 1;
}


static int load_cell_with_openmw_pathgrid(
    const mw_esm3_index *index, const char *cell_name, int is_exterior,
    int grid_x, int grid_y, const char *mesh_path,
    const float position[3], float yaw)
{
    mw_pathgrid pathgrid = {0};
    float land_heights[MW_ESM3_LAND_HEIGHT_COUNT];
    uint16_t land_textures[MW_ESM3_LAND_TEXTURE_COUNT];
    uint8_t land_colors[MW_ESM3_LAND_COLOR_COUNT];
    uint32_t land_plugin_index = 0;
    uint32_t scene_reference_count = 0;
    enum mw_esm3_result result;
    int loaded;
    int pathgrid_failed = 0;

    mwpsp_room_demo_set_next_pathgrid(NULL);
    mwpsp_room_demo_set_next_land(0, 0, NULL, NULL, NULL, NULL, 0);
    if (index != NULL && (index->stream != NULL
        || mw_esm3_content_source_count(index) != 0)) {
        if (is_exterior) {
            int land_deleted = 0;
            result = mw_esm3_index_read_land_grid(index, GAME_DATA_PATH,
                grid_x, grid_y, land_heights, land_textures,
                land_colors, &land_plugin_index, &land_deleted);
            if (result == MW_ESM3_OK && !land_deleted) {
                unsigned int tile;
                for (tile = 0; tile < MW_ESM3_LAND_TEXTURE_COUNT; ++tile) {
                    char source_path[MW_ESM3_LTEX_STRING_CAPACITY];
                    uint16_t texture_id = land_textures[tile];
                    if (texture_id == 0) {
                        strcpy(next_land_texture_paths[tile],
                               "textures/_land_default.ptx");
                        continue;
                    }
                    result = mw_esm3_index_find_land_texture(index,
                        GAME_DATA_PATH, land_plugin_index,
                        (uint16_t)(texture_id - 1), source_path,
                        sizeof(source_path));
                    if (result == MW_ESM3_INDEX_NOT_FOUND) {
                        strcpy(next_land_texture_paths[tile],
                               "textures/_land_default.ptx");
                    } else if (result != MW_ESM3_OK
                        || !normalize_land_texture_path(source_path,
                            next_land_texture_paths[tile],
                            MWPSP_TEXTURE_PATH_CAPACITY)) {
                        write_transition_log("openmw-ltex-load-failed", cell_name);
                        return 0;
                    }
                }
                mwpsp_room_demo_set_next_land(grid_x, grid_y, land_heights,
                    land_textures, next_land_texture_paths,
                    land_colors, land_plugin_index);
            }
            else if (result == MW_ESM3_INDEX_NOT_FOUND
                || (result == MW_ESM3_OK && land_deleted)) {
                unsigned int height_index;
                unsigned int tile;
                memset(land_textures, 0, sizeof(land_textures));
                memset(land_colors, 255, sizeof(land_colors));
                for (tile = 0; tile < MW_ESM3_LAND_TEXTURE_COUNT; ++tile)
                    strcpy(next_land_texture_paths[tile],
                           "textures/_land_default.ptx");
                for (height_index = 0;
                     height_index < MW_ESM3_LAND_HEIGHT_COUNT;
                     ++height_index)
                    land_heights[height_index] = -2048.0f;
                mwpsp_room_demo_set_next_land(grid_x, grid_y, land_heights,
                    land_textures, next_land_texture_paths, land_colors, 0);
            } else if (result != MW_ESM3_OK) {
                write_transition_log("openmw-land-load-failed", cell_name);
                return 0;
            }
        }
            result = mw_esm3_index_find_pathgrid(index, GAME_DATA_PATH,
            cell_name, is_exterior, grid_x, grid_y, &pathgrid);
        if (result == MW_ESM3_OK)
            mwpsp_room_demo_set_next_pathgrid(&pathgrid);
        else if (result != MW_ESM3_INDEX_NOT_FOUND) {
            mw_pathgrid_clear(&pathgrid);
            write_transition_log("openmw-pathgrid-load-failed", cell_name);
            pathgrid_failed = 1;
        }
    }
    {
        char refs_path[512];
        uint32_t ref1_count = 0;
        int ref1_ok = 0;
        if (mesh_path != NULL
            && snprintf(refs_path, sizeof(refs_path), "%s", mesh_path)
                < (int)sizeof(refs_path)) {
            char *extension = strrchr(refs_path, '.');
            if (extension != NULL) {
                strcpy(extension, ".refs");
                ref1_ok = mw_ref1_load(refs_path, merged_cell_references,
                                       CELL_REFERENCE_LIMIT,
                                       &ref1_count) == MW_REF1_OK;
            }
        }
        if (pathgrid_failed && ref1_ok) {
            loaded_cell_reference_count = ref1_count;
            snprintf(loaded_cell_reference_name,
                     sizeof(loaded_cell_reference_name), "%s", cell_name);
            loaded_cell_reference_exterior = is_exterior;
            loaded_cell_reference_grid_x = grid_x;
            loaded_cell_reference_grid_y = grid_y;
            mwpsp_room_demo_set_next_references(NULL, 0, NULL);
        } else if (!pathgrid_failed && index != NULL
            && mw_esm3_cell_refs_collect(index, GAME_DATA_PATH,
                is_exterior ? NULL : cell_name, grid_x, grid_y, is_exterior,
                merged_cell_references, CELL_REFERENCE_LIMIT,
                &scene_reference_count) == MW_ESM3_OK) {
            mwpsp_room_demo_set_next_references(merged_cell_references,
                                                 scene_reference_count, index);
            loaded_cell_reference_count = scene_reference_count;
            snprintf(loaded_cell_reference_name,
                     sizeof(loaded_cell_reference_name), "%s", cell_name);
            loaded_cell_reference_exterior = is_exterior;
            loaded_cell_reference_grid_x = grid_x;
            loaded_cell_reference_grid_y = grid_y;
        } else {
            loaded_cell_reference_count = 0;
            mwpsp_room_demo_set_next_references(NULL, 0, NULL);
        }
    }
    loaded = mwpsp_room_demo_load_cell_at(mesh_path, position, yaw);
    if (loaded) mwpsp_room_demo_set_cell_name(cell_name);
    mw_pathgrid_clear(&pathgrid);
    return loaded;
}

static int script_position_cell(const float position[3], float yaw_degrees,
                                const char *cell_name)
{
    mw_esm3_index_entry entry;
    mw_esm3_cell_header header;
    char slug[MW_ESM3_CELL_NAME_CAPACITY];
    char destination_path[512];
    char collision_path[512];
    char destination_name[MW_ESM3_CELL_NAME_CAPACITY];
    char *extension;
    float old_position[3];
    float old_yaw;
    int is_exterior = 0;
    int grid_x = 0;
    int grid_y = 0;
    int loaded;
    if (script_world_index == NULL || script_current_cell == NULL
        || script_current_mesh_path == NULL || script_current_is_exterior == NULL
        || script_current_grid_x == NULL || script_current_grid_y == NULL)
        return 0;
    if (mw_esm3_index_find_cell_by_name(script_world_index, GAME_DATA_PATH,
                                        cell_name, &entry, &header) == MW_ESM3_OK
        && header.has_name && !header.deleted) {
        snprintf(destination_name, sizeof(destination_name), "%s", header.name);
    } else {
        if (position[0] < -1000000.0f || position[0] > 1000000.0f
            || position[1] < -1000000.0f || position[1] > 1000000.0f)
            return 0;
        grid_x = (int)floorf(position[0] / 8192.0f);
        grid_y = (int)floorf(position[1] / 8192.0f);
        if (mw_esm3_index_find_cell_by_grid(script_world_index, GAME_DATA_PATH,
                                            grid_x, grid_y, &entry, &header)
                != MW_ESM3_OK || header.deleted)
            return 0;
        is_exterior = 1;
        snprintf(destination_name, sizeof(destination_name),
                 "Exterior %d,%d", grid_x, grid_y);
    }
    cell_name_slug(destination_name, slug);
    if (snprintf(destination_path, sizeof(destination_path), "%s%s/cell.pms",
                 CELL_PATH_ROOT, slug) >= (int)sizeof(destination_path)
        || snprintf(collision_path, sizeof(collision_path), "%s",
                    destination_path) >= (int)sizeof(collision_path))
        return 0;
    extension = strrchr(collision_path, '.');
    if (extension == NULL)
        return 0;
    strcpy(extension, ".pfc");
    if (!cell_geometry_exists(destination_path) || !file_exists(collision_path))
        return 0;

    mwpsp_room_demo_get_position(old_position, &old_yaw);
    if (!capture_actor_states()) {
        write_transition_log("actor-state-capacity", cell_name);
        return 0;
    }
    loaded = load_cell_with_openmw_pathgrid(script_world_index,
        destination_name, is_exterior, grid_x, grid_y, destination_path,
        position, yaw_degrees * 0.017453292519943295f);
    if (!loaded) {
        load_cell_with_openmw_pathgrid(script_world_index,
            script_current_cell, *script_current_is_exterior,
            *script_current_grid_x, *script_current_grid_y,
            script_current_mesh_path, old_position, old_yaw);
        restore_actor_states();
        write_transition_log("script-positioncell-load-failed", destination_name);
        return 0;
    }
    restore_actor_states();
    snprintf(script_current_cell, MW_ESM3_CELL_NAME_CAPACITY, "%s", destination_name);
    snprintf(script_current_mesh_path, 512, "%s", destination_path);
    *script_current_is_exterior = is_exterior;
    *script_current_grid_x = grid_x;
    *script_current_grid_y = grid_y;
    interaction_doors_valid = 0;
    interaction_actors_valid = 0;
    actor_social_restore_pending = 1;
    script_speech_frames = 0;
    write_transition_log("script-positioncell-transitioned", destination_name);
    return 1;
}

static int exterior_package_paths(int grid_x, int grid_y, char mesh_path[512],
                                  char collision_path[512])
{
    char name[MW_ESM3_CELL_NAME_CAPACITY];
    char slug[MW_ESM3_CELL_NAME_CAPACITY];
    char *extension;

    snprintf(name, sizeof(name), "Exterior %d,%d", grid_x, grid_y);
    cell_name_slug(name, slug);
    if (snprintf(mesh_path, 512, "%s%s/cell.pms", CELL_PATH_ROOT, slug) >= 512
        || snprintf(collision_path, 512, "%s", mesh_path) >= 512) return 0;
    extension = strrchr(collision_path, '.');
    if (extension == NULL) return 0;
    strcpy(extension, ".pfc");
    return 1;
}

static unsigned int exterior_neighbor_mask(int grid_x, int grid_y)
{
    char mesh_path[512];
    char collision_path[512];
    unsigned int mask = 0;

#define CHECK_EXTERIOR_NEIGHBOR(bit, x, y) \
    do { \
        if (exterior_package_paths((x), (y), mesh_path, collision_path) \
            && cell_geometry_exists(mesh_path) && file_exists(collision_path)) mask |= (bit); \
    } while (0)
    CHECK_EXTERIOR_NEIGHBOR(MWPSP_EXTERIOR_EAST, grid_x + 1, grid_y);
    CHECK_EXTERIOR_NEIGHBOR(MWPSP_EXTERIOR_WEST, grid_x - 1, grid_y);
    CHECK_EXTERIOR_NEIGHBOR(MWPSP_EXTERIOR_NORTH, grid_x, grid_y + 1);
    CHECK_EXTERIOR_NEIGHBOR(MWPSP_EXTERIOR_SOUTH, grid_x, grid_y - 1);
    CHECK_EXTERIOR_NEIGHBOR(MWPSP_EXTERIOR_NORTH_EAST, grid_x + 1, grid_y + 1);
    CHECK_EXTERIOR_NEIGHBOR(MWPSP_EXTERIOR_NORTH_WEST, grid_x - 1, grid_y + 1);
    CHECK_EXTERIOR_NEIGHBOR(MWPSP_EXTERIOR_SOUTH_EAST, grid_x + 1, grid_y - 1);
    CHECK_EXTERIOR_NEIGHBOR(MWPSP_EXTERIOR_SOUTH_WEST, grid_x - 1, grid_y - 1);
#undef CHECK_EXTERIOR_NEIGHBOR
    return mask;
}

static void update_exterior_streaming(char current_cell[], char current_mesh_path[],
                                      int *current_is_exterior,
                                      int *current_grid_x, int *current_grid_y)
{
    static int mask_valid;
    static int mask_grid_x;
    static int mask_grid_y;
    static unsigned int available_neighbors;
    float position[3];
    float yaw;
    int player_grid_x;
    int player_grid_y;

    if (!*current_is_exterior) {
        mask_valid = 0;
        mwpsp_room_demo_set_exterior_limits(0, 0, 0, 0);
        return;
    }

    mwpsp_room_demo_get_position(position, &yaw);
    player_grid_x = (int)floorf(position[0] / 8192.0f);
    player_grid_y = (int)floorf(position[1] / 8192.0f);
    if (player_grid_x != *current_grid_x || player_grid_y != *current_grid_y) {
        char next_mesh[512];
        char next_collision[512];
        if (exterior_package_paths(player_grid_x, player_grid_y, next_mesh,
                                   next_collision)
            && cell_geometry_exists(next_mesh) && file_exists(next_collision)
            && capture_actor_states()
            && load_cell_with_openmw_pathgrid(script_world_index,
                "", 1, player_grid_x, player_grid_y, next_mesh,
                position, yaw)) {
            restore_actor_states();
            actor_social_restore_pending = 1;
            interaction_doors_valid = 0;
            interaction_actors_valid = 0;
            *current_grid_x = player_grid_x;
            *current_grid_y = player_grid_y;
            snprintf(current_cell, MW_ESM3_CELL_NAME_CAPACITY,
                     "Exterior %d,%d", player_grid_x, player_grid_y);
            snprintf(current_mesh_path, 512, "%s", next_mesh);
            mask_valid = 0;
            write_transition_log("streamed-exterior-cell", current_cell);
            write_render_log("ready", 1, current_mesh_path);
            mwpsp_room_demo_get_position(position, &yaw);
            {
                FILE *log_file = fopen(
                    "ms0:/PSP/GAME/MorrowindPSP/data/transition.log", "ab");
                if (log_file != NULL) {
                    fprintf(log_file, "player_position=%.2f,%.2f,%.2f yaw=%.4f\n",
                            position[0], position[1], position[2], yaw);
                    fclose(log_file);
                }
            }
        } else {
            /* A missing cell can only be reached at a diagonal corner or after a
               package was removed while the game was running. Snap to this cell's
               boundary so gravity never carries the player into an unloaded void. */
            float low_x = *current_grid_x * 8192.0f;
            float high_x = low_x + 8191.0f;
            float low_y = *current_grid_y * 8192.0f;
            float high_y = low_y + 8191.0f;
            if (position[0] < low_x) position[0] = low_x;
            if (position[0] > high_x) position[0] = high_x;
            if (position[1] < low_y) position[1] = low_y;
            if (position[1] > high_y) position[1] = high_y;
            capture_actor_states();
            load_cell_with_openmw_pathgrid(script_world_index, current_cell,
                1, *current_grid_x, *current_grid_y,
                current_mesh_path, position, yaw);
            restore_actor_states();
            actor_social_restore_pending = 1;
            interaction_doors_valid = 0;
            interaction_actors_valid = 0;
            write_transition_log("exterior-cell-not-staged", current_cell);
            if (player_grid_x > *current_grid_x)
                available_neighbors &= ~(MWPSP_EXTERIOR_EAST
                    | MWPSP_EXTERIOR_NORTH_EAST | MWPSP_EXTERIOR_SOUTH_EAST);
            if (player_grid_x < *current_grid_x)
                available_neighbors &= ~(MWPSP_EXTERIOR_WEST
                    | MWPSP_EXTERIOR_NORTH_WEST | MWPSP_EXTERIOR_SOUTH_WEST);
            if (player_grid_y > *current_grid_y)
                available_neighbors &= ~(MWPSP_EXTERIOR_NORTH
                    | MWPSP_EXTERIOR_NORTH_EAST | MWPSP_EXTERIOR_NORTH_WEST);
            if (player_grid_y < *current_grid_y)
                available_neighbors &= ~(MWPSP_EXTERIOR_SOUTH
                    | MWPSP_EXTERIOR_SOUTH_EAST | MWPSP_EXTERIOR_SOUTH_WEST);
            mask_grid_x = *current_grid_x;
            mask_grid_y = *current_grid_y;
            mask_valid = 1;
        }
    }

    if (!mask_valid || mask_grid_x != *current_grid_x
        || mask_grid_y != *current_grid_y) {
        available_neighbors = exterior_neighbor_mask(*current_grid_x,
                                                     *current_grid_y);
        mask_grid_x = *current_grid_x;
        mask_grid_y = *current_grid_y;
        mask_valid = 1;
    }
    mwpsp_room_demo_set_exterior_limits(1, *current_grid_x, *current_grid_y,
                                        available_neighbors);
}

static void refresh_interaction_doors(mw_esm3_index *index,
                                      const char *current_cell,
                                      int current_is_exterior,
                                      int current_grid_x, int current_grid_y)
{
    mw_esm3_index_entry cell_entry;
    mw_esm3_cell_header cell_header;
    mw_esm3_cell_ref reference;
    enum mw_esm3_result result;
    uint32_t merged_reference_count = 0;
    uint32_t merged_reference_index;
    char actor_item_id[MW_ITM1_STRING_CAPACITY];
    char actor_item_name[MW_ITM1_STRING_CAPACITY];
    int same_cell = interaction_doors_valid
        && interaction_actors_valid
        && interaction_doors_exterior == current_is_exterior
        && strcmp(interaction_doors_cell, current_cell) == 0
        && strcmp(interaction_actors_cell, current_cell) == 0
        && (!current_is_exterior
            || (interaction_doors_grid_x == current_grid_x
                && interaction_doors_grid_y == current_grid_y));

    if (block_test_mode) {
        FILE *log = fopen("ms0:/PSP/GAME/MorrowindPSP/data/actors.log", "ab");
        if (log != NULL) {
            fprintf(log, "enter same=%d cell=%s\n", same_cell, current_cell);
            fclose(log);
        }
    }
    if (same_cell) return;
    if (script_vm_ready) {
        uint32_t actor_index;
        for (actor_index = 0; actor_index < interaction_actor_count; ++actor_index) {
            if (interaction_actors[actor_index].script_name[0] != '\0')
                mw_script_vm_stop_instance(&script_runtime,
                    interaction_actors[actor_index].script_name,
                    interaction_actors[actor_index].instance_name);
        }
    }
    interaction_door_count = 0;
    interaction_actor_count = 0;
    interaction_pickup_count = 0;
    interaction_container_count = 0;
    container_open = 0;
    open_container_target = NULL;
    active_container_inventory = NULL;
    active_container_entry = NULL;
    interaction_doors_valid = 0;
    interaction_actors_valid = 0;
    active_merged_reference_count = 0;
    merged_reference_count = 0;
    if (loaded_cell_reference_count > 0
        && ((current_is_exterior && loaded_cell_reference_exterior
                && loaded_cell_reference_grid_x == current_grid_x
                && loaded_cell_reference_grid_y == current_grid_y)
            || (!current_is_exterior && !loaded_cell_reference_exterior
                && strcmp(loaded_cell_reference_name, current_cell) == 0))) {
        merged_reference_count = loaded_cell_reference_count;
    } else {
        result = current_is_exterior
            ? mw_esm3_index_find_cell_by_grid(index, GAME_DATA_PATH,
                                              current_grid_x, current_grid_y,
                                              &cell_entry, &cell_header)
            : mw_esm3_index_find_cell_by_name(index, GAME_DATA_PATH, current_cell,
                                              &cell_entry, &cell_header);
        if (block_test_mode) {
            FILE *log = fopen("ms0:/PSP/GAME/MorrowindPSP/data/actors.log", "ab");
            if (log != NULL) {
                fprintf(log, "cell_result=%d\n", (int)result);
                fclose(log);
            }
        }
        if (result != MW_ESM3_OK
            && !(current_is_exterior && result == MW_ESM3_INDEX_NOT_FOUND))
            return;
        if (mw_esm3_cell_refs_collect(index, GAME_DATA_PATH,
                current_is_exterior ? NULL : current_cell,
                current_grid_x, current_grid_y, current_is_exterior,
                merged_cell_references, CELL_REFERENCE_LIMIT,
                &merged_reference_count) != MW_ESM3_OK) {
            if (block_test_mode) {
                FILE *log = fopen("ms0:/PSP/GAME/MorrowindPSP/data/actors.log", "ab");
                if (log != NULL) {
                    fprintf(log, "refs_failed\n");
                    fclose(log);
                }
            }
            return;
        }
    }
    active_merged_reference_count = merged_reference_count;

    for (merged_reference_index = 0;
         merged_reference_index < merged_reference_count;
         ++merged_reference_index) {
        reference = merged_cell_references[merged_reference_index];
        if (!reference.deleted && !reference.moved && item_catalog_ready
            && interaction_pickup_count < INTERACTION_PICKUP_LIMIT) {
            char canonical_id[MW_INVENTORY_ID_CAPACITY];
            char item_name[MW_ITM1_STRING_CAPACITY];
            float item_weight;
            if (mw_itm1_find(&item_catalog, reference.object_id,
                    canonical_id, sizeof(canonical_id), item_name,
                    sizeof(item_name), &item_weight) == MW_ITM1_OK) {
                interaction_pickup *pickup =
                    &interaction_pickups[interaction_pickup_count++];
                pickup->reference = reference;
                snprintf(pickup->name, sizeof(pickup->name), "%s", item_name);
            }
        }
        if (!reference.deleted && !reference.moved && container_catalog_ready
            && interaction_container_count < INTERACTION_CONTAINER_LIMIT) {
            mw_cnt1_container container;
            if (mw_cnt1_find_container(&container_catalog, reference.object_id,
                                       &container) == MW_CNT1_OK) {
                interaction_container *entry =
                    &interaction_containers[interaction_container_count];
                entry->reference = reference;
                if (mw_cnt1_read_string(&container_catalog, container.name_offset,
                        entry->name, sizeof(entry->name)) == MW_CNT1_OK)
                    interaction_container_count++;
            }
        }
        if (reference.has_teleport && !reference.deleted && !reference.moved
            && interaction_door_count < INTERACTION_DOOR_LIMIT) {
            {
                uint32_t saved_flags = reference_saved_flags(
                    reference.content_file_index, reference.reference_number);
                if (saved_flags & MW_SAV1_REFERENCE_UNLOCKED) {
                    reference.is_locked = 0;
                    reference.lock_level = 0;
                }
                if (saved_flags & MW_SAV1_REFERENCE_TRAP_DISARMED)
                    reference.trap_id[0] = '\0';
            }
            interaction_doors[interaction_door_count++] = reference;
        }
        if (dialogue_result == MW_DLG1_OK && !reference.deleted
            && !reference.moved
            && interaction_actor_count < INTERACTION_ACTOR_LIMIT) {
            mw_dlg1_speaker speaker;
            interaction_actor *actor;
            if (mw_dlg1_find_speaker(&dialogue_data, reference.object_id,
                                     &speaker) != MW_DLG1_OK)
                continue;
            actor = &interaction_actors[interaction_actor_count];
            memset(actor, 0, sizeof(*actor));
            actor->reference = reference;
            copy_package_string(&dialogue_data, speaker.id_offset, actor->id);
            copy_package_string(&dialogue_data, speaker.race_offset, actor->race);
            copy_package_string(&dialogue_data, speaker.class_offset, actor->class_id);
            copy_package_string(&dialogue_data, speaker.faction_offset, actor->faction);
            copy_package_string(&dialogue_data, speaker.name_offset, actor->name);
            if (speaker.script_id_offset != 0)
                copy_package_string(&dialogue_data, speaker.script_id_offset,
                                    actor->script_id);
            actor->talked_to_pc = actor_was_talked_to(actor->id);
            actor->sex = speaker.sex;
            actor->rank = speaker.rank;
            actor->disposition = speaker.disposition;
            actor->creature = speaker.creature;
            actor->level = speaker.level;
            actor->fight = speaker.fight;
            actor->hello = speaker.hello;
            actor->alarm = speaker.alarm;
            actor->flee = speaker.flee;
            memcpy(actor->attributes, speaker.attributes,
                   sizeof(actor->attributes));
            actor->first_topic = speaker.first_topic;
            actor->topic_count = speaker.topic_count;
            actor->health_max = actor->creature
                ? (actor->level > 0 ? actor->level * 10 : 10)
                : (actor->level > 0 ? actor->level : 1)
                    * ((actor->attributes[0] + actor->attributes[5]) / 2);
            if (actor->health_max < 1)
                actor->health_max = actor->level > 0 ? actor->level * 10 : 10;
            if (speaker.health > 0)
                actor->health_max = speaker.health;
            actor->health = actor->health_max;
            actor->fatigue_max = actor->creature
                ? (actor->level > 0 ? actor->level * 10 : 10)
                : actor->attributes[0] + actor->attributes[2]
                    + actor->attributes[3] + actor->attributes[5];
            if (actor->fatigue_max < 1)
                actor->fatigue_max = actor->level > 0 ? actor->level * 10 : 10;
            if (speaker.fatigue > 0)
                actor->fatigue_max = speaker.fatigue;
            actor->fatigue = actor->fatigue_max;
            actor->hand_to_hand = speaker.hand_to_hand;
            actor->creature_combat = speaker.creature_combat;
            memcpy(actor->creature_attacks, speaker.creature_attacks,
                   sizeof(actor->creature_attacks));
            if (speaker.weapon_id_offset != 0
                && mw_dlg1_read_string(&dialogue_data, speaker.weapon_id_offset,
                    actor->weapon_id, sizeof(actor->weapon_id)) == MW_DLG1_OK
                && item_catalog_ready
                && mw_itm1_find_info(&item_catalog, actor->weapon_id,
                    actor_item_id, sizeof(actor_item_id), actor_item_name,
                    sizeof(actor_item_name), &actor->weapon_info) == MW_ITM1_OK
                && actor->weapon_info.is_weapon) {
                actor->combat_weapon_ready = 1;
            }
            if (speaker.ammunition_id_offset != 0
                && mw_dlg1_read_string(&dialogue_data,
                    speaker.ammunition_id_offset, actor->ammunition_id,
                    sizeof(actor->ammunition_id)) == MW_DLG1_OK
                && item_catalog_ready)
                mw_itm1_find_info(&item_catalog, actor->ammunition_id,
                    actor_item_id, sizeof(actor_item_id), actor_item_name,
                    sizeof(actor_item_name), &actor->ammunition_info);
            actor->ammunition_remaining = speaker.ammunition_count;
            if (actor->creature && actor->creature_combat == 0)
                actor->creature_combat = actor->fight > 0 ? actor->fight : 30;
            if (actor->creature && actor->creature_attacks[0][1] == 0
                && actor->creature_attacks[1][1] == 0
                && actor->creature_attacks[2][1] == 0) {
                actor->creature_attacks[0][0] = 1;
                actor->creature_attacks[0][1] = 3;
            }
            if (actor_social_restore_pending) {
                uint32_t saved_index;
                for (saved_index = 0; saved_index < save_actor_state_count;
                     ++saved_index) {
                    const mw_sav1_actor_state *saved = &save_actor_states[saved_index];
                    if (saved->has_social_state
                        && saved->reference_number == reference.reference_number
                        && saved->content_file_index == reference.content_file_index
                        && script_name_equal(saved->id, actor->id)) {
                        actor->disposition = saved->disposition;
                        actor->fight = saved->fight;
                        actor->hello = saved->hello;
                        actor->hostile = saved->hostile;
                        actor->aggressor = saved->aggressor;
                        actor->pursuing_player = saved->pursuing_player;
                        if (saved->health_max > 0) {
                            actor->health_max = saved->health_max;
                            actor->health = saved->health;
                        }
                        if (saved->fatigue_max > 0) {
                            actor->fatigue_max = saved->fatigue_max;
                            actor->fatigue = saved->fatigue;
                        }
                        if (saved->ammunition_remaining >= 0)
                            actor->ammunition_remaining = saved->ammunition_remaining;
                        break;
                    }
                }
            }
            if (script_vm_ready && actor->script_id[0] != '\0') {
                char actor_script_name[MW_SCRIPT_VALUE_TEXT_CAPACITY];
                char actor_instance_name[MW_SCRIPT_INSTANCE_NAME_CAPACITY];
                int script_name_length = snprintf(actor_script_name,
                    sizeof(actor_script_name), "@actor/%s", actor->id);
                int instance_name_length = snprintf(actor_instance_name,
                    sizeof(actor_instance_name), "%s#%lu#%lu#%s", current_cell,
                    (unsigned long)reference.content_file_index,
                    (unsigned long)reference.reference_number, actor->id);
                if (script_name_length < 0
                    || (size_t)script_name_length >= sizeof(actor_script_name)
                    || instance_name_length < 0
                    || (size_t)instance_name_length >= sizeof(actor_instance_name)) {
                    actor->script_name[0] = '\0';
                    actor->instance_name[0] = '\0';
                } else {
                    memcpy(actor->instance_name, actor_instance_name,
                           (size_t)instance_name_length + 1);
                    memcpy(actor->script_name, actor_script_name,
                           (size_t)script_name_length + 1);
                    if (mw_script_vm_start_instance(&script_runtime, actor->script_name,
                            actor->instance_name) != MW_SCRIPT_VM_OK) {
                        actor->script_name[0] = '\0';
                        actor->instance_name[0] = '\0';
                    }
                }
            }
            interaction_actor_count++;
        }
    }
    result = MW_ESM3_INDEX_END;
    if (result != MW_ESM3_INDEX_END) {
        interaction_door_count = 0;
        return;
    }
    interaction_doors_exterior = current_is_exterior;
    interaction_doors_grid_x = current_grid_x;
    interaction_doors_grid_y = current_grid_y;
    snprintf(interaction_doors_cell, sizeof(interaction_doors_cell), "%s",
             current_cell);
    interaction_doors_valid = 1;
    snprintf(interaction_actors_cell, sizeof(interaction_actors_cell), "%s",
             current_cell);
    interaction_actors_valid = 1;
    actor_social_restore_pending = 0;
    if (block_test_mode) {
        FILE *log = fopen("ms0:/PSP/GAME/MorrowindPSP/data/actors.log", "wb");
        if (log != NULL) {
            uint32_t actor_index;
            fprintf(log, "count=%lu\n", (unsigned long)interaction_actor_count);
            for (actor_index = 0; actor_index < interaction_actor_count;
                 ++actor_index) {
                const interaction_actor *actor = &interaction_actors[actor_index];
                fprintf(log, "%s ref=%lu pos=%.1f,%.1f,%.1f fight=%ld\n",
                        actor->id, (unsigned long)actor->reference.reference_number,
                        actor->reference.position[0],
                        actor->reference.position[1],
                        actor->reference.position[2], (long)actor->fight);
            }
            fclose(log);
        }
    }
}

typedef struct interaction_ray {
    float origin[3];
    float direction[3];
    float collision_distance;
    uint32_t collision_owner_identity;
    int collision_hit;
    int collision_identity_available;
} interaction_ray;

static int interaction_ray_visible(const interaction_ray *ray,
                                   const float target_position[3],
                                   uint32_t target_identity,
                                   const float center[3], float radius,
                                   int require_identity)
{
    float geometry_position[3];
    float target_distance = 0.0f;
    unsigned int axis;
    for (axis = 0; axis < 3; ++axis) {
        float delta = target_position[axis] - ray->origin[axis];
        target_distance += delta * ray->direction[axis];
    }
    if (!isfinite(target_distance) || target_distance < 0.0f) return 0;
    if (ray->collision_hit) {
        for (axis = 0; axis < 3; ++axis)
            geometry_position[axis] = ray->origin[axis]
                + ray->direction[axis] * ray->collision_distance;
        if (require_identity) {
            if (ray->collision_identity_available)
                return ray->collision_owner_identity == target_identity;
            if (!mw_ray_pick_reference(ray->collision_owner_identity,
                    target_identity, ray->collision_identity_available,
                    geometry_position, center, radius, 1)) return 0;
            if (!ray->collision_identity_available
                && !mw_ray_pick_unowned_clear(1, ray->collision_distance,
                                              target_distance, 4.0f)) return 0;
        } else if (!mw_ray_pick_unowned_clear(1, ray->collision_distance,
                                              target_distance, 4.0f)) {
            return 0;
        }
    }
    return 1;
}

static int interaction_ray_hit(const interaction_ray *ray,
                               const float center[3], float radius,
                               float max_distance, float player_position[3],
                               uint32_t target_identity, int require_identity,
                               float *hit_distance)
{
    float target_position[3];
    float model_center[3];
    unsigned int axis;
    (void)player_position;

    if (require_identity && ray->collision_hit
        && ray->collision_identity_available) {
        if (ray->collision_owner_identity != target_identity) return 0;
        *hit_distance = ray->collision_distance;
    } else if (require_identity && mwpsp_room_demo_static_reference_bounds(
            target_identity >> 24, target_identity & 0x00ffffffu,
            model_center, &radius)) {
        center = model_center;
        if (!mwpsp_room_demo_static_reference_ray_hit(
                target_identity >> 24, target_identity & 0x00ffffffu,
                ray->origin, ray->direction, max_distance, hit_distance))
            return 0;
    } else if (!mw_ray_pick_sphere(ray->origin, ray->direction, center, radius,
                                   max_distance, hit_distance)) return 0;
    for (axis = 0; axis < 3; ++axis)
        target_position[axis] = ray->origin[axis]
            + ray->direction[axis] * *hit_distance;
    return interaction_ray_visible(ray, target_position, target_identity,
        center, radius, require_identity);
}

static float activation_distance_limit(void)
{
    return player_data_ready
        ? (float)player_data.max_activation_distance : 192.0f;
}

static float info_distance_limit(void)
{
    return player_data_ready ? (float)player_data.max_info_distance : 192.0f;
}

static const mw_esm3_cell_ref *focused_door(float player_position[3],
                                            const interaction_ray *ray,
                                            float maximum_distance,
                                            float *focus_distance)
{
    const mw_esm3_cell_ref *nearest = NULL;
    float best_distance = maximum_distance;
    uint32_t i;

    for (i = 0; i < interaction_door_count; ++i) {
        const mw_esm3_cell_ref *door = &interaction_doors[i];
        float center[3] = { door->position[0], door->position[1],
                            door->position[2] + 64.0f };
        float distance;
        if (!interaction_ray_hit(ray, center, 40.0f, best_distance,
                player_position, mw_ray_pick_reference_id(
                    door->content_file_index, door->reference_number),
                1, &distance)) continue;
        best_distance = distance;
        nearest = door;
    }
    if (focus_distance != NULL)
        *focus_distance = nearest != NULL ? best_distance : INFINITY;
    return nearest;
}

static interaction_actor *focused_actor(float player_position[3],
                                         const interaction_ray *ray,
                                         float maximum_distance,
                                         float *focus_distance)
{
    interaction_actor *nearest = NULL;
    float best_distance = maximum_distance;
    uint32_t i;

    for (i = 0; i < interaction_actor_count; ++i) {
        interaction_actor *actor = &interaction_actors[i];
        int disabled = 0;
        mwpsp_room_demo_actor_get_disabled_by_reference(
            actor->reference.content_file_index,
            actor->reference.reference_number, &disabled);
        if (disabled) continue;
        mwpsp_room_demo_actor_get_position_by_reference(
            actor->reference.content_file_index,
            actor->reference.reference_number, actor->reference.position);
        float center[3] = { actor->reference.position[0],
                            actor->reference.position[1],
                            actor->reference.position[2] + 64.0f };
        float distance;
        uint32_t identity = mw_ray_pick_reference_id(
            actor->reference.content_file_index,
            actor->reference.reference_number);
        int mesh_hit = mwpsp_room_demo_actor_reference_ray_hit(
            actor->reference.content_file_index,
            actor->reference.reference_number, ray->origin, ray->direction,
            best_distance, &distance);
        if (mesh_hit < 0) continue;
        if (mesh_hit > 0) {
            float target_position[3] = {
                ray->origin[0] + ray->direction[0] * distance,
                ray->origin[1] + ray->direction[1] * distance,
                ray->origin[2] + ray->direction[2] * distance
            };
            if (!interaction_ray_visible(ray, target_position, identity,
                    center, 40.0f, 0)) continue;
        } else if (!interaction_ray_hit(ray, center, 40.0f, best_distance,
                player_position, identity, 0, &distance)) continue;
        best_distance = distance;
        nearest = actor;
    }
    if (focus_distance != NULL)
        *focus_distance = nearest != NULL ? best_distance : INFINITY;
    return nearest;
}

static interaction_pickup *focused_pickup(float player_position[3],
                                           const interaction_ray *ray,
                                           float maximum_distance,
                                           float *focus_distance)
{
    interaction_pickup *nearest = NULL;
    float best_distance = maximum_distance;
    uint32_t i;
    for (i = 0; i < interaction_pickup_count; ++i) {
        interaction_pickup *pickup = &interaction_pickups[i];
        float position[3];
        int disabled = 0;
        float center[3];
        float distance;
        if (!mwpsp_room_demo_actor_get_position_by_reference(
                pickup->reference.content_file_index,
                pickup->reference.reference_number, position)
            || !mwpsp_room_demo_actor_get_disabled_by_reference(
                pickup->reference.content_file_index,
                pickup->reference.reference_number, &disabled)
            || disabled)
            continue;
        center[0] = position[0];
        center[1] = position[1];
        center[2] = position[2] + 24.0f;
        if (!interaction_ray_hit(ray, center, 20.0f, best_distance,
                player_position, mw_ray_pick_reference_id(
                    pickup->reference.content_file_index,
                    pickup->reference.reference_number), 1, &distance))
            continue;
        best_distance = distance;
        nearest = pickup;
    }
    if (focus_distance != NULL)
        *focus_distance = nearest != NULL ? best_distance : INFINITY;
    return nearest;
}

static interaction_container *focused_container(float player_position[3],
                                                 const interaction_ray *ray,
                                                 float maximum_distance,
                                                 float *focus_distance)
{
    interaction_container *nearest = NULL;
    float best_distance = maximum_distance;
    uint32_t i;
    for (i = 0; i < interaction_container_count; ++i) {
        interaction_container *container = &interaction_containers[i];
        float center[3] = { container->reference.position[0],
            container->reference.position[1], container->reference.position[2] + 24.0f };
        float distance;
        if (!interaction_ray_hit(ray, center, 24.0f, best_distance,
                player_position, mw_ray_pick_reference_id(
                    container->reference.content_file_index,
                    container->reference.reference_number), 1, &distance)) continue;
        best_distance = distance;
        nearest = container;
    }
    if (focus_distance != NULL)
        *focus_distance = nearest != NULL ? best_distance : INFINITY;
    return nearest;
}

static const mw_esm3_cell_ref *find_active_reference(uint32_t content_file_index,
                                                      uint32_t reference_number)
{
    for (uint32_t i = 0; i < active_merged_reference_count; ++i) {
        const mw_esm3_cell_ref *reference = &merged_cell_references[i];
        if (reference->content_file_index == content_file_index
            && reference->reference_number == reference_number
            && !reference->deleted && !reference->moved)
            return reference;
    }
    return NULL;
}

typedef struct display_name_cache_entry {
    char object_id[MW_ESM3_CELL_NAME_CAPACITY];
    char display_name[MW_ESM3_CELL_NAME_CAPACITY];
    int valid;
} display_name_cache_entry;

static display_name_cache_entry display_name_cache[32];
static uint32_t display_name_cache_next;

static const char *placed_display_name(mw_esm3_index *index,
                                       const char *object_id)
{
    if (object_id == NULL || object_id[0] == '\0') return "";
    for (uint32_t i = 0; i < 32; ++i)
        if (display_name_cache[i].valid
            && strcasecmp(display_name_cache[i].object_id, object_id) == 0)
            return display_name_cache[i].display_name[0] != '\0'
                ? display_name_cache[i].display_name : object_id;
    display_name_cache_entry *entry =
        &display_name_cache[display_name_cache_next++ % 32];
    snprintf(entry->object_id, sizeof(entry->object_id), "%s", object_id);
    entry->display_name[0] = '\0';
    if (mw_esm3_index_find_placed_name(index, object_id, entry->display_name,
            sizeof(entry->display_name)) != MW_ESM3_OK)
        entry->display_name[0] = '\0';
    entry->valid = 1;
    return entry->display_name[0] != '\0' ? entry->display_name : object_id;
}

static int open_container(interaction_container *target,
                          const char *current_cell)
{
    mw_cnt1_container definition;
    mw_container_cache_entry *cache;
    int evicted_changed = 0;
    uint32_t i;
    if (!target || !container_catalog_ready)
        return 0;
    cache = mw_container_cache_find_reference(&container_cache_store,
        target->reference.content_file_index,
        target->reference.reference_number, current_cell,
        target->reference.object_id);
    if (!cache) {
        if (mw_cnt1_find_container(&container_catalog,
                target->reference.object_id, &definition) != MW_CNT1_OK)
            return 0;
        cache = mw_container_cache_acquire_reference(&container_cache_store,
            target->reference.content_file_index,
            target->reference.reference_number, current_cell,
            target->reference.object_id, &evicted_changed);
        if (cache == NULL)
            return 0;
        for (i = 0; i < definition.stack_count; ++i) {
            mw_cnt1_stack stack;
            char item_id[MW_CNT1_STRING_CAPACITY];
            int32_t count;
            if (mw_cnt1_read_stack(&container_catalog,
                    definition.first_stack + i, &stack) != MW_CNT1_OK
                || mw_cnt1_read_string(&container_catalog, stack.item_id_offset,
                    item_id, sizeof(item_id)) != MW_CNT1_OK) {
                cache->valid = 0;
                return 0;
            }
            count = stack.count;
            if (count < 0)
                count = count == INT_MIN ? INT_MAX : -count;
            if (!mw_inventory_add(&cache->inventory, item_id, count))
                continue;
        }
    }
    active_container_inventory = &cache->inventory;
    active_container_entry = cache;
    open_container_target = target;
    container_selected = 0;
    inventory_message[0] = '\0';
    if (evicted_changed)
        snprintf(inventory_message, sizeof(inventory_message),
                 "An older changed container was forgotten.");
    container_open = 1;
    return 1;
}

static void render_container(void)
{
    char item_id[MW_ITM1_STRING_CAPACITY];
    char item_name[MW_ITM1_STRING_CAPACITY];
    const mw_inventory_item *item;
    if (!open_container_target || !active_container_inventory) {
        snprintf(dialogue_text, sizeof(dialogue_text),
                 "Container unavailable.\n\nCircle: Close");
        return;
    }
    if (active_container_inventory->count == 0) {
        snprintf(dialogue_text, sizeof(dialogue_text),
                 "%.90s\n\nEmpty\n\nCircle: Close",
                 open_container_target->name);
        return;
    }
    if (container_selected >= active_container_inventory->count)
        container_selected = active_container_inventory->count - 1;
    item = &active_container_inventory->items[container_selected];
    item_id[0] = '\0';
    item_name[0] = '\0';
    if (!item_catalog_ready
        || mw_itm1_find(&item_catalog, item->id, item_id, sizeof(item_id),
                        item_name, sizeof(item_name), NULL) != MW_ITM1_OK)
        snprintf(item_name, sizeof(item_name), "%s", item->id);
    snprintf(dialogue_text, sizeof(dialogue_text),
             "%.70s  %lu/%lu\n\n%.100s\nCount: %ld\n%.55s\n\nUp/Down: Browse\nCross: Take one  Triangle: Take all\nCircle: Close",
             open_container_target->name,
             (unsigned long)(container_selected + 1),
             (unsigned long)active_container_inventory->count, item_name,
             (long)item->count, inventory_message);
}

static void take_container_item(int take_all)
{
    const mw_inventory_item *selected;
    char canonical_id[MW_ITM1_STRING_CAPACITY];
    char item_name[MW_ITM1_STRING_CAPACITY];
    float weight = 0.0f;
    int32_t requested, removed;
    if (!active_container_inventory || active_container_inventory->count == 0
        || container_selected >= active_container_inventory->count)
        return;
    selected = &active_container_inventory->items[container_selected];
    requested = take_all ? selected->count : 1;
    if (!item_catalog_ready
        || mw_itm1_find(&item_catalog, selected->id, canonical_id,
                sizeof(canonical_id), item_name, sizeof(item_name), &weight) != MW_ITM1_OK) {
        snprintf(inventory_message, sizeof(inventory_message),
                 "Unknown container item.");
        return;
    }
    if (!mw_inventory_add(&player_inventory, canonical_id, requested)) {
        snprintf(inventory_message, sizeof(inventory_message),
                 "Inventory is full.");
        return;
    }
    removed = mw_inventory_remove(active_container_inventory, canonical_id, requested);
    if (removed < requested)
        mw_inventory_remove(&player_inventory, canonical_id, requested - removed);
    if (removed > 0) {
        if (active_container_entry != NULL)
            active_container_entry->changed = 1;
        player_inventory_weight += weight * (float)removed;
        if (!isfinite(player_inventory_weight) || player_inventory_weight < 0.0f)
            recalculate_player_inventory_weight();
        snprintf(inventory_message, sizeof(inventory_message),
                 "Taken: %.58s", item_name);
        if (container_selected >= active_container_inventory->count
            && active_container_inventory->count > 0)
            container_selected = active_container_inventory->count - 1;
    }
}

static int player_take_pickup(interaction_pickup *pickup)
{
    char canonical_id[MW_INVENTORY_ID_CAPACITY];
    char item_name[MW_ITM1_STRING_CAPACITY];
    float item_weight;
    if (pickup == NULL || !item_catalog_ready
        || mw_itm1_find(&item_catalog, pickup->reference.object_id,
            canonical_id, sizeof(canonical_id), item_name, sizeof(item_name),
            &item_weight) != MW_ITM1_OK) return 0;
    if (!mw_inventory_add(&player_inventory, canonical_id, 1)) {
        snprintf(combat_feedback, sizeof(combat_feedback), "Inventory is full.");
        combat_feedback_frames = 90;
        return 1;
    }
    if (!mwpsp_room_demo_actor_set_disabled_by_reference(
            pickup->reference.content_file_index,
            pickup->reference.reference_number, 1)) {
        mw_inventory_remove(&player_inventory, canonical_id, 1);
        snprintf(combat_feedback, sizeof(combat_feedback), "Could not take item.");
        combat_feedback_frames = 90;
        return 1;
    }
    player_inventory_weight += item_weight;
    if (!isfinite(player_inventory_weight) || player_inventory_weight < 0.0f)
        recalculate_player_inventory_weight();
    snprintf(combat_feedback, sizeof(combat_feedback), "Taken: %.58s", item_name);
    combat_feedback_frames = 120;
    return 1;
}

static interaction_actor *find_interaction_actor(const char *id)
{
    uint32_t i;
    for (i = 0; i < interaction_actor_count; ++i) {
        if (script_name_equal(interaction_actors[i].id, id))
            return &interaction_actors[i];
    }
    return NULL;
}

static interaction_actor *find_interaction_actor_by_reference(
    uint32_t content_file_index, uint32_t reference_number)
{
    uint32_t i;
    for (i = 0; i < interaction_actor_count; ++i)
        if (interaction_actors[i].reference.reference_number == reference_number
            && interaction_actors[i].reference.content_file_index == content_file_index)
            return &interaction_actors[i];
    return NULL;
}

static float script_distance_between(const float left[3], const float right[3])
{
    float x = left[0] - right[0];
    float y = left[1] - right[1];
    float z = left[2] - right[2];
    return sqrtf(x * x + y * y + z * z);
}

static const mw_esm3_cell_ref *update_interaction_hud(
    mw_esm3_index *index, const char *current_cell,
    int current_is_exterior, int current_grid_x, int current_grid_y,
    interaction_actor **actor_target, interaction_pickup **pickup_target,
    interaction_container **container_target)
{
    float position[3];
    float door_distance, actor_distance, pickup_distance, container_distance;
    float activation_distance = activation_distance_limit();
    float info_distance = info_distance_limit();
    float query_distance = fmaxf(activation_distance, info_distance);
    float selected_distance = INFINITY;
    uint32_t selected_identity = UINT32_MAX;
    float focus_distances[4];
    uint32_t focus;
    interaction_ray ray;
    const mw_esm3_cell_ref *target;
    interaction_actor *info_actor;
    interaction_pickup *info_pickup;
    interaction_container *info_container;
    const mw_esm3_cell_ref *info_door;
    const mw_esm3_cell_ref *static_info_reference = NULL;
    int static_info_target = 0;
    char info_label[64] = "";
    char prompt[128];
    char text[192];

    refresh_interaction_doors(index, current_cell, current_is_exterior,
                              current_grid_x, current_grid_y);
    mwpsp_room_demo_get_position(position, NULL);
    mwpsp_room_demo_get_view_ray(ray.origin, ray.direction);
    ray.collision_hit = mwpsp_room_demo_raycast(ray.origin, ray.direction,
        query_distance, &ray.collision_distance,
        &ray.collision_owner_identity, &ray.collision_identity_available);
    target = focused_door(position, &ray, query_distance, &door_distance);
    *actor_target = focused_actor(position, &ray, query_distance, &actor_distance);
    *pickup_target = focused_pickup(position, &ray, query_distance, &pickup_distance);
    *container_target = focused_container(position, &ray, query_distance,
                                          &container_distance);
    focus_distances[0] = target != NULL ? door_distance : INFINITY;
    focus_distances[1] = *actor_target != NULL ? actor_distance : INFINITY;
    focus_distances[2] = *pickup_target != NULL ? pickup_distance : INFINITY;
    focus_distances[3] = *container_target != NULL ? container_distance : INFINITY;
    focus = mw_ray_pick_nearest(focus_distances, 4);
    if (focus < 4) selected_distance = focus_distances[focus];
    info_door = target;
    info_actor = *actor_target;
    info_pickup = *pickup_target;
    info_container = *container_target;
    if (focus == 0 && info_door != NULL)
        selected_identity = mw_ray_pick_reference_id(
            info_door->content_file_index, info_door->reference_number);
    else if (focus == 1 && info_actor != NULL)
        selected_identity = mw_ray_pick_reference_id(
            info_actor->reference.content_file_index,
            info_actor->reference.reference_number);
    else if (focus == 2 && info_pickup != NULL)
        selected_identity = mw_ray_pick_reference_id(
            info_pickup->reference.content_file_index,
            info_pickup->reference.reference_number);
    else if (focus == 3 && info_container != NULL)
        selected_identity = mw_ray_pick_reference_id(
            info_container->reference.content_file_index,
            info_container->reference.reference_number);
    if (selected_distance <= info_distance) {
        if (focus == 0)
            snprintf(info_label, sizeof(info_label), "%.60s", info_door->object_id);
        else if (focus == 1)
            snprintf(info_label, sizeof(info_label), "%.60s", info_actor->name);
        else if (focus == 2)
            snprintf(info_label, sizeof(info_label), "%.60s", info_pickup->name);
        else if (focus == 3)
            snprintf(info_label, sizeof(info_label), "%.60s", info_container->name);
    }
    if (ray.collision_hit && ray.collision_identity_available
        && ray.collision_owner_identity != UINT32_MAX
        && ray.collision_owner_identity != selected_identity
        && ray.collision_distance <= info_distance
        && ray.collision_distance + 0.5f < selected_distance) {
        static_info_reference = find_active_reference(
            ray.collision_owner_identity >> 24,
            ray.collision_owner_identity & 0x00ffffffu);
        if (static_info_reference != NULL) {
            snprintf(info_label, sizeof(info_label), "%.60s",
                     placed_display_name(index,
                         static_info_reference->object_id));
            selected_distance = ray.collision_distance;
            static_info_target = 1;
        }
    }
    if (selected_distance > activation_distance) {
        target = NULL;
        *actor_target = NULL;
        *pickup_target = NULL;
        *container_target = NULL;
    }
    if (focus != 0) target = NULL;
    if (focus != 1) *actor_target = NULL;
    if (focus != 2) *pickup_target = NULL;
    if (focus != 3) *container_target = NULL;
    if (combat_feedback_frames != 0)
        snprintf(prompt, sizeof(prompt), "%.50s\nHold X / release: Attack", combat_feedback);
    else if (script_speech_frames != 0)
        snprintf(prompt, sizeof(prompt), "%.108s  X: Next", script_speech_text);
    else if (player_attack_charge_active)
        snprintf(prompt, sizeof(prompt), "ATTACK CHARGE %3d%%\nRelease Cross to hit",
                 (int)(player_attack_charge * 100.0f));
    else if (*actor_target != NULL && target != NULL)
        snprintf(prompt, sizeof(prompt), "Hold X: Charge, release: Attack%s%.14s\nSquare: Talk  Circle: Door",
                 actor_distance <= info_distance ? " " : "",
                 actor_distance <= info_distance ? (*actor_target)->name : "");
    else if (*actor_target != NULL)
        snprintf(prompt, sizeof(prompt), "Hold X: Charge, release: Attack%s%.14s\nSquare: Talk  Triangle: Run",
                 actor_distance <= info_distance ? " " : "",
                 actor_distance <= info_distance ? (*actor_target)->name : "");
    else if (*pickup_target != NULL)
        snprintf(prompt, sizeof(prompt), actor_distance <= info_distance
                 ? "Cross: Take %.42s\nCircle: Open door  Triangle: Run"
                 : "Cross: Take item\nCircle: Open door  Triangle: Run",
                 (*pickup_target)->name);
    else if (*container_target != NULL)
        snprintf(prompt, sizeof(prompt), container_distance <= info_distance
                 ? "Circle: Open %.32s\nCross: Jump  Triangle: Run"
                 : "Circle: Open container\nCross: Jump  Triangle: Run",
                 (*container_target)->name);
    else if (target != NULL)
        snprintf(prompt, sizeof(prompt), door_distance <= info_distance
                 ? "Stick: Move/turn  D-pad: Strafe/look\nCross: Jump  Circle: Open %.30s"
                 : "Stick: Move/turn  D-pad: Strafe/look\nCross: Jump  Circle: Open door",
                 target->object_id);
    else
        snprintf(prompt, sizeof(prompt), "Stick: Move/turn  D-pad: Strafe/look\nCross: Jump  Circle: Door  Start: Menu");
    if (info_label[0] != '\0'
        && (static_info_target || selected_distance > activation_distance)
        && combat_feedback_frames == 0 && script_speech_frames == 0
        && !player_attack_charge_active)
        snprintf(text, sizeof(text), "%.60s\n%s", info_label, prompt);
    else
        snprintf(text, sizeof(text), "%s", prompt);
    mwpsp_room_demo_set_hud_text(text);
    return target;
}

static int dialogue_condition_lookup(void *userdata, uint8_t kind,
                                    uint16_t function, const char *name,
                                    float *value)
{
    interaction_actor *actor = (interaction_actor *)userdata;
    if (kind == '4') {
        *value = (float)journal_get_index(name);
        return 1;
    }
    if (kind == '2') {
        enum mw_dlg1_result result = mw_dlg1_find_global(&dialogue_data, name, value);
        if (result == MW_DLG1_OK)
            return 1;
        if (result == MW_DLG1_NOT_FOUND)
            return 0;
    }
    /* OpenMW's Function_Item condition counts the player's inventory. */
    if (kind == '1' && function == 77) {
        *value = (float)mw_inventory_count(&player_inventory, name);
        return 1;
    }
    if ((kind == '1' && function == 75)
        || (kind == 'C' && function == 84)) {
        enum mw_script_vm_result result;
        if (actor == NULL || actor->script_id[0] == '\0')
            return 0;
        if (!script_vm_ready || actor->script_name[0] == '\0')
            return -1;
        result = mw_script_vm_get_local_instance(&script_runtime, actor->script_name,
                                                 actor->instance_name, name, value);
        if (result == MW_SCRIPT_VM_OK)
            return 1;
        if (result == MW_SCRIPT_VM_NOT_FOUND)
            return 0;
        return -1;
    }
    if (kind == '1' && actor != NULL) {
        if (player_stats_ready) {
            if (function == 10) {
                *value = (float)player_stats.attributes[0];
                return 1;
            }
            if (function >= 11 && function <= 37) {
                *value = (float)player_stats.skills[function - 11];
                return 1;
            }
            if (function >= 51 && function <= 58) {
                *value = (float)player_stats.attributes[function - 50];
                return 1;
            }
            switch (function) {
            case 6: *value = (float)player_stats.level; return 1;
            case 7:
                *value = player_stats.health_max > 0
                    ? 100.0f * (float)player_stats.health / player_stats.health_max
                    : 0.0f;
                return 1;
            case 8: *value = (float)player_stats.magicka; return 1;
            case 9: *value = (float)player_stats.fatigue; return 1;
            case 38: *value = (float)player_stats.sex; return 1;
            case 65: *value = (float)player_stats.health; return 1;
            case 44:
                *value = !actor->creature && actor->sex == player_stats.sex
                    ? 1.0f : 0.0f;
                return 1;
            case 45:
                if (!actor->creature) {
                    mw_ply1_race player_race;
                    char player_race_id[MW_ESM3_CELL_NAME_CAPACITY];
                    if (mw_ply1_read_race(&player_data, player_stats.race_index,
                                          &player_race) == MW_PLY1_OK
                        && mw_ply1_read_string(&player_data, player_race.id_offset,
                            player_race_id, sizeof(player_race_id)) == MW_PLY1_OK) {
                        *value = script_name_equal(actor->race, player_race_id)
                            ? 1.0f : 0.0f;
                        return 1;
                    }
                }
                *value = 0.0f;
                return 1;
            }
        }
        switch (function) {
        case 43:
            *value = player_stats_ready ? (float)player_stats.bounty : 0.0f;
            return 1;
        case 3: case 5:
            *value = 0.0f;
            return 1;
        case 39: case 40: case 41: case 46: case 58: case 60:
        case 61: case 66: case 67: case 73:
            *value = 0.0f;
            return 1;
        case 4:
            *value = actor->health_max > 0
                ? 100.0f * (float)actor->health / actor->health_max : 0.0f;
            return 1;
        case 62: *value = (float)actor->level; return 1;
        case 64: *value = actor->talked_to_pc ? 1.0f : 0.0f; return 1;
        case 68: *value = (float)actor->fight; return 1;
        case 69: *value = (float)actor->hello; return 1;
        case 70: *value = (float)actor->alarm; return 1;
        case 71: *value = (float)actor->flee; return 1;
        case 72: {
            float player_position[3];
            float yaw;
            float dx, dy, dz;
            mwpsp_room_demo_get_position(player_position, &yaw);
            (void)yaw;
            dx = actor->reference.position[0] - player_position[0];
            dy = actor->reference.position[1] - player_position[1];
            dz = actor->reference.position[2] - player_position[2];
            *value = (float)mw_combat_is_aggressive(actor->fight,
                actor->disposition, sqrtf(dx * dx + dy * dy + dz * dz),
                player_data.fight_distance_base,
                player_data.fight_distance_multiplier,
                player_data.fight_disposition_multiplier);
            return 1;
        }
        default: break;
        }
    }
    /* Until player stats and script state are ported, distinguish unavailable
       state from a condition variable that the game has verified is absent. */
    return -1;
}

static void fill_dialogue_query(interaction_actor *actor, const char *current_cell,
                                mw_dialogue_query *query)
{
    memset(query, 0, sizeof(*query));
    query->speaker.id = actor->id;
    query->speaker.race = actor->race;
    query->speaker.class_id = actor->class_id;
    query->speaker.faction = actor->faction;
    query->speaker.cell = current_cell;
    query->speaker.sex = actor->sex;
    query->speaker.rank = actor->rank;
    query->speaker.disposition = actor->disposition;
    query->speaker.creature = actor->creature;
    query->choice = -1;
    query->condition_lookup = dialogue_condition_lookup;
    query->userdata = actor;
}

static int remember_known_topic(const char *topic_name)
{
    uint32_t i;
    size_t length;
    if (topic_name == NULL || topic_name[0] == '\0')
        return 0;
    for (i = 0; i < known_topic_count; ++i)
        if (script_name_equal(known_topics[i], topic_name))
            return 1;
    if (known_topic_count >= KNOWN_TOPIC_LIMIT)
        return 0;
    length = strlen(topic_name);
    if (length >= sizeof(known_topics[0]))
        return 0;
    for (i = 0; i <= length; ++i)
        known_topics[known_topic_count][i] =
            (char)tolower((unsigned char)topic_name[i]);
    known_topic_count++;
    return 1;
}

static int32_t journal_get_index(const char *quest_id)
{
    uint32_t i;
    for (i = 0; i < journal_quest_count; ++i)
        if (script_name_equal(journal_quests[i].quest_id, quest_id))
            return journal_quests[i].index;
    return 0;
}

static int journal_set_index(const char *quest_id, int32_t index)
{
    uint32_t i;
    size_t length;
    if (quest_id == NULL || quest_id[0] == '\0')
        return 0;
    for (i = 0; i < journal_quest_count; ++i) {
        if (script_name_equal(journal_quests[i].quest_id, quest_id)) {
            journal_quests[i].index = index;
            return 1;
        }
    }
    if (journal_quest_count >= JOURNAL_QUEST_LIMIT)
        return 0;
    length = strlen(quest_id);
    if (length >= sizeof(journal_quests[0].quest_id))
        return 0;
    for (i = 0; i <= length; ++i)
        journal_quests[journal_quest_count].quest_id[i] =
            (char)tolower((unsigned char)quest_id[i]);
    journal_quests[journal_quest_count].index = index;
    journal_quest_count++;
    return 1;
}

static void journal_add_entry(const char *quest_id, int32_t index)
{
    mw_dlg1_topic topic;
    uint32_t i;
    int found_entry = 0;
    int32_t current_index = journal_get_index(quest_id);
    if (mw_dlg1_find_topic(&dialogue_data, quest_id, &topic) == MW_DLG1_OK
        && topic.type == 4) {
        for (i = 0; i < topic.response_count; ++i) {
            mw_dlg1_response response;
            char entry_text[256];
            enum mw_dlg1_result text_result;
            if (mw_dlg1_read_response(&dialogue_data, topic.first_response + i,
                                      &response) != MW_DLG1_OK
                || response.disposition != index || (response.flags & 1U) != 0)
                continue;
            found_entry = 1;
            text_result = mw_dlg1_read_string(&dialogue_data, response.text_offset,
                                              entry_text, sizeof(entry_text));
            if ((text_result != MW_DLG1_OK && text_result != MW_DLG1_TRUNCATED)
                || entry_text[0] == '\0')
                break;
            for (i = 0; i < journal_entry_count; ++i)
                if (journal_entries[i].index == index
                    && script_name_equal(journal_entries[i].quest_id, quest_id))
                    break;
            if (i == journal_entry_count && journal_entry_count < JOURNAL_ENTRY_LIMIT) {
                journal_entry *line = &journal_entries[journal_entry_count++];
                snprintf(line->quest_id, sizeof(line->quest_id), "%s", quest_id);
                for (i = 0; line->quest_id[i]; ++i)
                    line->quest_id[i] = (char)tolower((unsigned char)line->quest_id[i]);
                line->index = index;
                snprintf(line->text, sizeof(line->text), "%s", entry_text);
            }
            break;
        }
    }
    if (found_entry || current_index < index)
        journal_set_index(quest_id, index > current_index ? index : current_index);
}

static void render_journal(void)
{
    const journal_entry *entry;
    if (journal_entry_count == 0) {
        snprintf(dialogue_text, sizeof(dialogue_text),
                 "Journal\n\nNo entries yet.\n\nUp/Down: Browse  Circle: Close");
        return;
    }
    if (journal_selected >= journal_entry_count)
        journal_selected = journal_entry_count - 1;
    entry = &journal_entries[journal_selected];
    snprintf(dialogue_text, sizeof(dialogue_text),
             "Journal %lu/%lu\n%.50s  %ld\n\n%.300s\n\nUp/Down: Browse  Circle: Close",
             (unsigned long)(journal_selected + 1),
             (unsigned long)journal_entry_count, entry->quest_id,
             (long)entry->index, entry->text);
}

static void render_inventory(void)
{
    char item_id[MW_ITM1_STRING_CAPACITY];
    char item_name[MW_ITM1_STRING_CAPACITY];
    char weapon_details[128] = "";
    const mw_inventory_item *item;
    mw_itm1_info item_info;
    enum mw_itm1_result lookup_result = MW_ITM1_NOT_FOUND;
    if (player_inventory.count == 0) {
        snprintf(dialogue_text, sizeof(dialogue_text),
                 "Inventory\n\nEmpty\n\nUp/Down: Browse  L: Close");
        return;
    }
    if (inventory_selected >= player_inventory.count)
        inventory_selected = player_inventory.count - 1;
    item = &player_inventory.items[inventory_selected];
    if (!inventory_name_cached || !script_name_equal(inventory_cached_id, item->id)) {
        item_id[0] = '\0';
        item_name[0] = '\0';
        memset(&item_info, 0, sizeof(item_info));
        if (item_catalog_ready)
            lookup_result = mw_itm1_find_info(&item_catalog, item->id,
                item_id, sizeof(item_id), item_name, sizeof(item_name), &item_info);
        if (lookup_result != MW_ITM1_OK && lookup_result != MW_ITM1_TRUNCATED)
            snprintf(item_name, sizeof(item_name), "%s", item->id);
        snprintf(inventory_cached_id, sizeof(inventory_cached_id), "%s", item->id);
        snprintf(inventory_cached_name, sizeof(inventory_cached_name), "%s", item_name);
        inventory_name_cached = 1;
    }
    memset(&item_info, 0, sizeof(item_info));
    if (item_catalog_ready)
        lookup_result = mw_itm1_find_info(&item_catalog, item->id,
            item_id, sizeof(item_id), item_name, sizeof(item_name), &item_info);
    if (item_info.is_weapon) {
        const char *skill_name = player_skill_names[item_info.weapon_skill][0]
            ? player_skill_names[item_info.weapon_skill] : "Unknown";
        snprintf(weapon_details, sizeof(weapon_details),
                 "Weapon: %.24s\nChop %ld-%ld Slash %ld-%ld Thrust %ld-%ld",
                 skill_name,
                 (long)item_info.weapon_damage[0][0],
                 (long)item_info.weapon_damage[0][1],
                 (long)item_info.weapon_damage[1][0],
                 (long)item_info.weapon_damage[1][1],
                 (long)item_info.weapon_damage[2][0],
                 (long)item_info.weapon_damage[2][1]);
    } else if (item_info.is_armor) {
        snprintf(weapon_details, sizeof(weapon_details),
                 "Armor rating: %ld  Equip slot: %ld",
                 (long)item_info.armor_rating, (long)item_info.armor_type);
    } else if (item_info.effect_count > 0) {
        snprintf(weapon_details, sizeof(weapon_details), "Potion effects: %ld",
                 (long)item_info.effect_count);
    }
    snprintf(dialogue_text, sizeof(dialogue_text),
             "Inventory %lu/%lu\n\n%.100s\nCount: %ld\nID: %.70s\n%s\n%s\nUp/Down: Browse  Square: Equip\nTriangle: Use potion  L: Close",
             (unsigned long)(inventory_selected + 1),
             (unsigned long)player_inventory.count, inventory_cached_name,
             (long)item->count, item->id, weapon_details,
             (script_name_equal(player_equipped_weapon, item->id)
                 || player_armor_is_equipped(item->id))
                 ? "Equipped" : (inventory_message[0] ? inventory_message : ""));
}

static void load_item_catalog(void)
{
    mw_itm1_close(&item_catalog);
    item_catalog_ready = mw_itm1_open(&item_catalog, ITEMS_PATH) == MW_ITM1_OK;
}

static void load_container_catalog(void)
{
    mw_cnt1_close(&container_catalog);
    container_catalog_ready = mw_cnt1_open(&container_catalog,
        CONTAINERS_PATH) == MW_CNT1_OK;
}

static void recalculate_player_inventory_weight(void)
{
    uint32_t i;
    player_inventory_weight = 0.0f;
    if (!item_catalog_ready)
        return;
    for (i = 0; i < player_inventory.count; ++i) {
        char canonical_id[MW_INVENTORY_ID_CAPACITY];
        char item_name[MW_ITM1_STRING_CAPACITY];
        float weight = 0.0f;
        const mw_inventory_item *item = &player_inventory.items[i];
        if (item->count <= 0
            || mw_itm1_find(&item_catalog, item->id, canonical_id,
                            sizeof(canonical_id), item_name, sizeof(item_name),
                            &weight) != MW_ITM1_OK)
            continue;
        player_inventory_weight += weight * (float)item->count;
    }
    if (!isfinite(player_inventory_weight) || player_inventory_weight < 0.0f)
        player_inventory_weight = 0.0f;
}

static float player_armor_rating(void)
{
    mw_armor_piece pieces[MW_ARMOR_TYPE_COUNT];
    uint32_t count = 0, type;
    if (!item_catalog_ready || !player_stats_ready) return 0.0f;
    for (type = 0; type < MW_ARMOR_TYPE_COUNT; ++type) {
        char canonical[MW_ITM1_STRING_CAPACITY];
        char name[MW_ITM1_STRING_CAPACITY];
        mw_itm1_info info;
        if (player_equipped_armor[type][0] == '\0'
            || mw_inventory_count(&player_inventory, player_equipped_armor[type]) <= 0
            || mw_itm1_find_info(&item_catalog, player_equipped_armor[type],
                canonical, sizeof(canonical), name, sizeof(name), &info) != MW_ITM1_OK
            || !info.is_armor || info.armor_type != (int32_t)type)
            continue;
        pieces[count].type = info.armor_type;
        pieces[count].rating = info.armor_rating;
        pieces[count].weight = info.weight;
        ++count;
    }
    return mw_armor_rating(pieces, count, player_stats.skills[21],
        player_stats.skills[2], player_stats.skills[3], player_stats.skills[17]);
}

static void train_armor_skill_on_hit(void)
{
    int32_t roll = rand() % 100;
    int32_t hit_slot;
    uint32_t type;
    if (roll >= 90)
        hit_slot = 8;
    else if (roll >= 80)
        hit_slot = roll >= 85 ? 7 : 6;
    else if (roll >= 60)
        hit_slot = roll >= 70 ? 3 : 2;
    else if (roll >= 40)
        hit_slot = roll >= 50 ? 5 : 4;
    else if (roll >= 30)
        hit_slot = 0;
    else
        hit_slot = 1;

    if (item_catalog_ready) {
        for (type = 0; type < MW_ARMOR_TYPE_COUNT; ++type) {
            char canonical[MW_ITM1_STRING_CAPACITY];
            char name[MW_ITM1_STRING_CAPACITY];
            mw_itm1_info info;
            int32_t skill;
            const char *item_id = player_equipped_armor[type];
            if (item_id[0] == '\0'
                || mw_inventory_count(&player_inventory, item_id) <= 0
                || mw_itm1_find_info(&item_catalog, item_id, canonical,
                    sizeof(canonical), name, sizeof(name), &info) != MW_ITM1_OK
                || !info.is_armor || info.armor_type != (int32_t)type
                || mw_armor_slot_for_type(info.armor_type) != hit_slot)
                continue;
            skill = mw_armor_skill_for_weight(info.armor_type, info.weight);
            if (skill >= 0)
                mw_player_stats_use_skill(&player_stats, &player_data,
                                           (uint32_t)skill, 0, 1.0f);
            return;
        }
    }
    mw_player_stats_use_skill(&player_stats, &player_data, 17, 0, 1.0f);
}

static int player_armor_is_equipped(const char *item_id)
{
    uint32_t type;
    for (type = 0; type < MW_ARMOR_TYPE_COUNT; ++type)
        if (player_equipped_armor[type][0] != '\0'
            && script_name_equal(player_equipped_armor[type], item_id))
            return 1;
    return 0;
}

static float player_normalized_encumbrance(void)
{
    if (!player_stats_ready)
        return 0.0f;
    return mw_player_stats_normalized_encumbrance(&player_stats,
        player_inventory_weight, player_data.encumbrance_str_mult);
}

static int find_player_ammunition(int32_t weapon_type,
                                  char *ammunition_id,
                                  mw_itm1_info *ammunition_info)
{
    int32_t required_type = weapon_type == 9 ? 12 : 13;
    uint32_t i;
    if (!item_catalog_ready || !ammunition_id || !ammunition_info
        || (weapon_type != 9 && weapon_type != 10))
        return 0;
    for (i = 0; i < player_inventory.count; ++i) {
        char canonical_id[MW_ITM1_STRING_CAPACITY];
        char display_name[MW_ITM1_STRING_CAPACITY];
        mw_itm1_info info;
        if (player_inventory.items[i].count <= 0
            || mw_itm1_find_info(&item_catalog, player_inventory.items[i].id,
                canonical_id, sizeof(canonical_id), display_name,
                sizeof(display_name), &info) != MW_ITM1_OK
            || !info.is_weapon || info.weapon_type != required_type)
            continue;
        if (strlen(canonical_id) >= MW_INVENTORY_ID_CAPACITY)
            continue;
        memcpy(ammunition_id, canonical_id, strlen(canonical_id) + 1);
        *ammunition_info = info;
        return 1;
    }
    return 0;
}

static float player_attack_weapon_speed(void)
{
    char canonical_id[MW_ITM1_STRING_CAPACITY];
    char display_name[MW_ITM1_STRING_CAPACITY];
    mw_itm1_info info;
    if (item_catalog_ready && player_equipped_weapon[0] != '\0'
        && mw_inventory_count(&player_inventory, player_equipped_weapon) > 0
        && mw_itm1_find_info(&item_catalog, player_equipped_weapon,
            canonical_id, sizeof(canonical_id), display_name,
            sizeof(display_name), &info) == MW_ITM1_OK
        && info.is_weapon)
        return info.weapon_speed;
    return 1.0f;
}

/* MW3DS crimeSeen/reportCrime: an assault only adds bounty when an alarm-100
   witness can see the player, and guards in the alarm radius start pursuit.
   This runtime has no sneak/invisibility awareness roll yet, so visibility is
   currently represented by collision-aware line of sight. */
static void add_player_bounty(int amount)
{
    const int32_t bounty_limit = 100000000;
    if (amount <= 0 || player_stats.bounty >= bounty_limit)
        return;
    if (amount > bounty_limit - player_stats.bounty)
        player_stats.bounty = bounty_limit;
    else
        player_stats.bounty += amount;
}

static int report_assault_if_witnessed(const float player_position[3])
{
    const float alarm_radius = player_data.alarm_radius;
    float player_eye[3] = { player_position[0], player_position[1],
                            player_position[2] + 64.0f };
    int witnessed = 0;
    uint32_t i;

    for (i = 0; i < interaction_actor_count; ++i) {
        interaction_actor *actor = &interaction_actors[i];
        float delta_x;
        float delta_y;
        float delta_z;
        float distance_squared;
        int disabled = 0;
        if (actor->creature || actor->health <= 0 || actor->alarm < 100)
            continue;
        mwpsp_room_demo_actor_get_disabled_by_reference(
            actor->reference.content_file_index,
            actor->reference.reference_number, &disabled);
        if (disabled)
            continue;
        mwpsp_room_demo_actor_get_position_by_reference(
            actor->reference.content_file_index,
            actor->reference.reference_number, actor->reference.position);
        delta_x = actor->reference.position[0] - player_position[0];
        delta_y = actor->reference.position[1] - player_position[1];
        delta_z = actor->reference.position[2] - player_position[2];
        distance_squared = delta_x * delta_x + delta_y * delta_y
            + delta_z * delta_z;
        if (distance_squared > alarm_radius * alarm_radius
            || !mwpsp_room_demo_line_of_sight(actor->reference.position,
                                              player_eye))
            continue;
        witnessed = 1;
        break;
    }
    if (!witnessed)
        return 0;

    add_player_bounty(player_data.crime_attack);
    for (i = 0; i < interaction_actor_count; ++i) {
        interaction_actor *actor = &interaction_actors[i];
        float delta_x;
        float delta_y;
        float delta_z;
        float distance_squared;
        if (actor->creature || actor->health <= 0 || actor->alarm < 100
            || !script_name_equal(actor->class_id, "guard"))
            continue;
        mwpsp_room_demo_actor_get_position_by_reference(
            actor->reference.content_file_index,
            actor->reference.reference_number, actor->reference.position);
        delta_x = actor->reference.position[0] - player_position[0];
        delta_y = actor->reference.position[1] - player_position[1];
        delta_z = actor->reference.position[2] - player_position[2];
        distance_squared = delta_x * delta_x + delta_y * delta_y
            + delta_z * delta_z;
        if (distance_squared <= alarm_radius * alarm_radius) {
            actor->hostile = 1;
            actor->pursuing_player = 1;
        }
    }
    return 1;
}

/* MW3DS's killNpc uses nearby living people as murder witnesses; the game
   treats the event as audible, so this check does not require line of sight. */
static int report_murder_if_witnessed(const interaction_actor *victim,
                                      const float player_position[3])
{
    const float alarm_radius = player_data.alarm_radius;
    int witnessed = 0;
    uint32_t i;
    for (i = 0; i < interaction_actor_count; ++i) {
        interaction_actor *actor = &interaction_actors[i];
        float delta_x;
        float delta_y;
        float delta_z;
        float distance_squared;
        int disabled = 0;
        if (actor == victim || actor->creature || actor->health <= 0)
            continue;
        mwpsp_room_demo_actor_get_disabled_by_reference(
            actor->reference.content_file_index,
            actor->reference.reference_number, &disabled);
        if (disabled)
            continue;
        mwpsp_room_demo_actor_get_position_by_reference(
            actor->reference.content_file_index,
            actor->reference.reference_number, actor->reference.position);
        delta_x = actor->reference.position[0] - player_position[0];
        delta_y = actor->reference.position[1] - player_position[1];
        delta_z = actor->reference.position[2] - player_position[2];
        distance_squared = delta_x * delta_x + delta_y * delta_y
            + delta_z * delta_z;
        if (distance_squared <= alarm_radius * alarm_radius) {
            witnessed = 1;
            break;
        }
    }
    if (!witnessed)
        return 0;
    add_player_bounty(player_data.crime_killing);
    for (i = 0; i < interaction_actor_count; ++i) {
        interaction_actor *actor = &interaction_actors[i];
        float delta_x;
        float delta_y;
        float delta_z;
        float distance_squared;
        if (actor->creature || actor->health <= 0 || actor->alarm < 100
            || !script_name_equal(actor->class_id, "guard"))
            continue;
        mwpsp_room_demo_actor_get_position_by_reference(
            actor->reference.content_file_index,
            actor->reference.reference_number, actor->reference.position);
        delta_x = actor->reference.position[0] - player_position[0];
        delta_y = actor->reference.position[1] - player_position[1];
        delta_z = actor->reference.position[2] - player_position[2];
        distance_squared = delta_x * delta_x + delta_y * delta_y
            + delta_z * delta_z;
        if (distance_squared <= alarm_radius * alarm_radius) {
            actor->hostile = 1;
            actor->pursuing_player = 1;
        }
    }
    return 1;
}

static int player_unarmed_attack(interaction_actor *target,
                                 float move_forward, float move_strafe,
                                 float attack_strength)
{
    float player_position[3];
    float yaw;
    float distance_squared;
    float damage;
    float fatigue_cost;
    float encumbrance;
    int32_t attack_skill = 26;
    int weapon_attack = 0;
    int ranged_attack = 0;
    char ammunition_id[MW_INVENTORY_ID_CAPACITY] = "";
    mw_itm1_info ammunition_info;
    int damage_style = 0;
    mw_itm1_info weapon_info;
    char weapon_id[MW_ITM1_STRING_CAPACITY];
    char weapon_name[MW_ITM1_STRING_CAPACITY];
    int32_t hit_chance;
    int32_t fatigue_points;
    int target_was_hostile;

    if (target == NULL || !player_stats_ready) return 0;
    if (!isfinite(attack_strength)) attack_strength = 0.1f;
    if (attack_strength < 0.1f) attack_strength = 0.1f;
    if (attack_strength > 1.0f) attack_strength = 1.0f;
    mwpsp_room_demo_get_position(player_position, &yaw);
    (void)yaw;
    distance_squared = (target->reference.position[0] - player_position[0])
        * (target->reference.position[0] - player_position[0])
        + (target->reference.position[1] - player_position[1])
        * (target->reference.position[1] - player_position[1])
        + (target->reference.position[2] - player_position[2])
        * (target->reference.position[2] - player_position[2]);
    memset(&weapon_info, 0, sizeof(weapon_info));
    memset(&ammunition_info, 0, sizeof(ammunition_info));
    if (player_equipped_weapon[0] != '\0') {
        if (mw_inventory_count(&player_inventory, player_equipped_weapon) <= 0) {
            player_equipped_weapon[0] = '\0';
        } else if (item_catalog_ready
            && mw_itm1_find_info(&item_catalog, player_equipped_weapon,
                weapon_id, sizeof(weapon_id), weapon_name,
                sizeof(weapon_name), &weapon_info) == MW_ITM1_OK
            && weapon_info.is_weapon) {
            if (weapon_info.weapon_type >= 9 && weapon_info.weapon_type <= 11) {
                ranged_attack = 1;
                weapon_attack = 1;
                attack_skill = weapon_info.weapon_skill;
                if (weapon_info.weapon_type == 9 || weapon_info.weapon_type == 10) {
                    if (!find_player_ammunition(weapon_info.weapon_type,
                                                ammunition_id, &ammunition_info)) {
                        snprintf(combat_feedback, sizeof(combat_feedback),
                            weapon_info.weapon_type == 9
                                ? "No arrows for this bow." : "No bolts for this crossbow.");
                        combat_feedback_frames = 90;
                        return 1;
                    }
                } else {
                    snprintf(ammunition_id, sizeof(ammunition_id), "%s",
                             player_equipped_weapon);
                    ammunition_info = weapon_info;
                }
            } else if (weapon_info.weapon_type < 9) {
                weapon_attack = 1;
                attack_skill = weapon_info.weapon_skill;
            } else {
                player_equipped_weapon[0] = '\0';
                memset(&weapon_info, 0, sizeof(weapon_info));
            }
        } else {
            player_equipped_weapon[0] = '\0';
        }
    }
    if (distance_squared > (ranged_attack ? 192.0f : 112.0f)
                           * (ranged_attack ? 192.0f : 112.0f)) {
        snprintf(combat_feedback, sizeof(combat_feedback), "Too far away to hit.");
        combat_feedback_frames = 90;
        return 0;
    }
    if (player_normalized_encumbrance() > 1.0f) {
        snprintf(combat_feedback, sizeof(combat_feedback), "Too encumbered to attack.");
        combat_feedback_frames = 90;
        return 1;
    }
    encumbrance = player_normalized_encumbrance();
    damage_style = mw_combat_attack_kind(move_forward, move_strafe,
                                         ranged_attack);
    if (weapon_attack) {
        if (ranged_attack) {
            if (mw_inventory_remove(&player_inventory, ammunition_id, 1) != 1) {
                snprintf(combat_feedback, sizeof(combat_feedback), "Ammo is unavailable.");
                combat_feedback_frames = 90;
                return 1;
            }
            if (weapon_info.weapon_type == 11
                && mw_inventory_count(&player_inventory, player_equipped_weapon) == 0)
                player_equipped_weapon[0] = '\0';
            recalculate_player_inventory_weight();
        }
    }
    /* MW3DS/OpenMW reports an assault when a non-hostile person is attacked,
       including a miss. Bounty is only added if an alarmed witness sees it. */
    if (!target->creature && !target->hostile && target->health > 0
        && !mw_combat_is_aggressive(target->fight, target->disposition,
            sqrtf(distance_squared), player_data.fight_distance_base,
            player_data.fight_distance_multiplier,
            player_data.fight_disposition_multiplier)) {
        float witness_position[3];
        float witness_yaw;
        mwpsp_room_demo_get_position(witness_position, &witness_yaw);
        (void)witness_yaw;
        report_assault_if_witnessed(witness_position);
    }
    target_was_hostile = target->hostile;
    target->hostile = 1;
    hit_chance = mw_combat_hit_chance(player_stats.skills[attack_skill],
        player_stats.attributes[3], player_stats.attributes[7],
        player_stats.fatigue, player_stats.fatigue_max,
        target->attributes[3], target->attributes[7],
        target->fatigue, target->fatigue_max,
        0, 0);
    fatigue_cost = mw_combat_unarmed_fatigue_cost(0.1f, 0.1f, encumbrance);
    if (weapon_attack)
        fatigue_cost += weapon_info.weight * 0.55f * 0.1f;
    fatigue_points = (int32_t)ceilf(fatigue_cost);
    player_stats.fatigue -= fatigue_points;
    if (player_stats.fatigue < 0) player_stats.fatigue = 0;
    if ((int32_t)(rand() % 100) >= hit_chance) {
        snprintf(combat_feedback, sizeof(combat_feedback), "Missed %.24s (%ld%%).",
                 target->name, (long)hit_chance);
    } else {
        if (weapon_attack) {
            const mw_itm1_info *damage_info = ranged_attack
                && (weapon_info.weapon_type == 9 || weapon_info.weapon_type == 10)
                ? &ammunition_info : &weapon_info;
            damage = mw_combat_weapon_damage(
                damage_info->weapon_damage[damage_style][0],
                damage_info->weapon_damage[damage_style][1], attack_strength);
            damage = mw_combat_adjust_weapon_damage(damage, 1.0f,
                player_stats.attributes[0], 0.5f, 0.1f);
            damage = mw_combat_knockdown_damage(damage,
                !target_was_hostile, 4.0f);
            int32_t health_damage = (int32_t)ceilf(damage);
            if (health_damage > 0) target->health -= health_damage;
            if (target->health <= 0) {
                target->health = 0;
                mwpsp_room_demo_actor_set_disabled_by_reference(
                    target->reference.content_file_index,
                    target->reference.reference_number, 1);
                if (!target->creature && !target->aggressor) {
                    float murder_position[3];
                    float murder_yaw;
                    mwpsp_room_demo_get_position(murder_position, &murder_yaw);
                    (void)murder_yaw;
                    report_murder_if_witnessed(target, murder_position);
                }
                snprintf(combat_feedback, sizeof(combat_feedback),
                         "%.36s is down.", target->name);
            } else {
                snprintf(combat_feedback, sizeof(combat_feedback),
                         ranged_attack ? "%.18s: shot hit %ld." : "%.18s: weapon hit %ld.", target->name,
                         (long)health_damage);
            }
        } else if (target->fatigue > 0) {
            damage = mw_combat_unarmed_damage(player_stats.skills[26],
                                              attack_strength, 0.1f, 0.5f);
            damage = mw_combat_knockdown_damage(damage,
                !target_was_hostile, 4.0f);
            int32_t drained = (int32_t)ceilf(damage);
            target->fatigue -= drained;
            if (target->fatigue < 0) target->fatigue = 0;
            snprintf(combat_feedback, sizeof(combat_feedback),
                     "Hit %.18s: fatigue %ld/%ld.", target->name,
                     (long)target->fatigue, (long)target->fatigue_max);
        } else {
            damage = mw_combat_unarmed_damage(player_stats.skills[26],
                                              attack_strength, 0.1f, 0.5f);
            damage = mw_combat_knockdown_damage(damage,
                !target_was_hostile, 4.0f);
            int32_t health_damage = (int32_t)ceilf(damage * 0.1f);
            if (health_damage < 1) health_damage = 1;
            target->health -= health_damage;
            if (target->health <= 0) {
                target->health = 0;
                mwpsp_room_demo_actor_set_disabled_by_reference(
                    target->reference.content_file_index,
                    target->reference.reference_number, 1);
                if (!target->creature && !target->aggressor) {
                    float murder_position[3];
                    float murder_yaw;
                    mwpsp_room_demo_get_position(murder_position, &murder_yaw);
                    (void)murder_yaw;
                    report_murder_if_witnessed(target, murder_position);
                }
                snprintf(combat_feedback, sizeof(combat_feedback),
                         "%.36s is down.", target->name);
            } else {
                snprintf(combat_feedback, sizeof(combat_feedback),
                         "Hit %.18s: health %ld/%ld.", target->name,
                         (long)target->health, (long)target->health_max);
            }
        }
        mw_player_stats_use_skill(&player_stats, &player_data,
                                  (uint32_t)attack_skill, 0, 1.0f);
    }
    combat_feedback_frames = 120;
    return 1;
}

/* OpenMW Combat::blockMeleeAttack integration for the player's equipped
   shield. The runtime does not track shield durability or hit recovery yet. */
static int player_blocks_attack(const interaction_actor *actor,
                                int has_weapon, float weapon_weight,
                                float attack_strength)
{
    int block_skill;
    int32_t chance;
    int32_t attacker_skill;
    int32_t roll;
    float cost;
    int32_t points;

    if (actor == NULL || !player_stats_ready) {
        if (block_test_mode) {
            FILE *log = fopen("ms0:/PSP/GAME/MorrowindPSP/data/block.log", "ab");
            if (log != NULL) { fprintf(log, "skip=state\n"); fclose(log); }
        }
        return 0;
    }
    if (player_equipped_armor[8][0] == '\0') {
        if (block_test_mode) {
            FILE *log = fopen("ms0:/PSP/GAME/MorrowindPSP/data/block.log", "ab");
            if (log != NULL) { fprintf(log, "skip=no_shield\n"); fclose(log); }
        }
        return 0;
    }
    if (player_attack_charge_active) {
        if (block_test_mode) {
            FILE *log = fopen("ms0:/PSP/GAME/MorrowindPSP/data/block.log", "ab");
            if (log != NULL) { fprintf(log, "skip=attacking\n"); fclose(log); }
        }
        return 0;
    }
    block_skill = player_skill_index("block");
    if (block_skill < 0) {
        if (block_test_mode) {
            FILE *log = fopen("ms0:/PSP/GAME/MorrowindPSP/data/block.log", "ab");
            if (log != NULL) { fprintf(log, "skip=no_skill\n"); fclose(log); }
        }
        return 0;
    }
    attacker_skill = actor->creature ? actor->creature_combat
        : actor->combat_weapon_ready ? actor->weapon_info.weapon_skill
        : actor->hand_to_hand;
    chance = mw_combat_block_chance(
        player_stats.skills[block_skill],
        player_stats.attributes[3], player_stats.attributes[7],
        player_stats.fatigue, player_stats.fatigue_max,
        player_block_moving_forward, attack_strength,
        1.0f, 1.0f, 1.25f,
        attacker_skill, actor->attributes[3], actor->attributes[7],
        actor->fatigue, actor->fatigue_max, 10, 50);
    if (block_test_mode)
        chance = 100;
    roll = (int32_t)(rand() % 100);
    {
        FILE *log = fopen("ms0:/PSP/GAME/MorrowindPSP/data/block.log", "ab");
        if (log != NULL) {
            fprintf(log, "actor=%s chance=%ld roll=%ld result=%s\n",
                    actor->name, (long)chance, (long)roll,
                    roll < chance ? "block" : "hit");
            fclose(log);
        }
    }
    if (roll >= chance)
        return 0;
    cost = mw_combat_block_fatigue_cost(4.0f, 0.0f,
        player_normalized_encumbrance(), has_weapon, weapon_weight,
        attack_strength, 1.0f);
    points = (int32_t)ceilf(cost);
    player_stats.fatigue -= points;
    if (player_stats.fatigue < 0) player_stats.fatigue = 0;
    snprintf(combat_feedback, sizeof(combat_feedback),
             "Your shield blocks %.24s.", actor->name);
    return 1;
}

static void update_hostile_actor_ai(float frame_seconds)
{
    float player_position[3];
    float yaw;
    uint32_t i;
    if (!player_stats_ready || player_dead || player_controls_disabled
        || container_open)
        return;
    if (frame_seconds < 0.0f) frame_seconds = 0.0f;
    if (frame_seconds > 0.1f) frame_seconds = 0.1f;
    mwpsp_room_demo_get_position(player_position, &yaw);
    (void)yaw;
    if (block_test_mode) {
        static int actor_dump_done;
        if (!actor_dump_done) {
            FILE *log = fopen("ms0:/PSP/GAME/MorrowindPSP/data/actors.log", "wb");
            if (log != NULL) {
                uint32_t dump_index;
                fprintf(log, "count=%lu\n", (unsigned long)interaction_actor_count);
                for (dump_index = 0; dump_index < interaction_actor_count; ++dump_index)
                    fprintf(log, "%s ref=%lu\n", interaction_actors[dump_index].id,
                            (unsigned long)interaction_actors[dump_index].reference.reference_number);
                fclose(log);
            }
            actor_dump_done = 1;
        }
    }
    for (i = 0; i < interaction_actor_count; ++i) {
        interaction_actor *actor = &interaction_actors[i];
        float delta_x;
        float delta_y;
        float delta_z;
        float distance_squared;
        float destination[3];
        float attack_range;
        float preferred_range;
        int ranged_weapon;
        int disabled = 0;
        if (block_test_mode && strstr(actor->id, "guard 3") != NULL) {
            player_stats.bounty = 100;
            mwpsp_room_demo_actor_set_disabled_by_reference(
                actor->reference.content_file_index,
                actor->reference.reference_number, 0);
            actor->hostile = 1;
            actor->pursuing_player = 1;
            actor->aggressor = 1;
            actor->hand_to_hand = 100;
            actor->creature_combat = 100;
            actor->weapon_info.weapon_skill = 100;
        }
        if (actor->pursuing_player) {
            if (player_stats.bounty <= 0) {
                actor->pursuing_player = 0;
                actor->hostile = 0;
                actor->aggressor = 0;
                mwpsp_room_demo_actor_travel_by_reference(
                    actor->reference.content_file_index,
                    actor->reference.reference_number,
                    actor->reference.position);
            } else {
                actor->hostile = 1;
            }
        }
        if (!actor->hostile) {
            actor->awareness_cooldown -= frame_seconds;
            if (actor->awareness_cooldown > 0.0f) continue;
            actor->awareness_cooldown = 0.2f;
        }
        mwpsp_room_demo_actor_get_disabled_by_reference(
            actor->reference.content_file_index,
            actor->reference.reference_number, &disabled);
        if (disabled) continue;
        mwpsp_room_demo_actor_get_position_by_reference(
            actor->reference.content_file_index,
            actor->reference.reference_number, actor->reference.position);
        delta_x = player_position[0] - actor->reference.position[0];
        delta_y = player_position[1] - actor->reference.position[1];
        delta_z = player_position[2] - actor->reference.position[2];
        distance_squared = delta_x * delta_x + delta_y * delta_y + delta_z * delta_z;
        if (!actor->hostile) {
            float distance = sqrtf(distance_squared);
            float target_position[3] = { player_position[0], player_position[1],
                                          player_position[2] + 64.0f };
            if (!actor->creature
                && script_name_equal(actor->class_id, "guard")) {
                int64_t attack_cutoff = (int64_t)player_data.crime_threshold
                    * player_data.crime_threshold_multiplier;
                if (player_stats.bounty < player_data.crime_threshold
                    || distance_squared > player_data.alarm_radius
                        * player_data.alarm_radius
                    || !mwpsp_room_demo_line_of_sight(
                        actor->reference.position, target_position))
                    continue;
                actor->pursuing_player = 1;
                if ((int64_t)player_stats.bounty >= attack_cutoff)
                    actor->aggressor = 1;
            } else {
                int32_t disposition = actor->creature ? 50 : actor->disposition;
                if (distance_squared > 768.0f * 768.0f
                    || !mw_combat_is_aggressive(actor->fight, disposition, distance,
                        player_data.fight_distance_base,
                        player_data.fight_distance_multiplier,
                        player_data.fight_disposition_multiplier)
                    || !mwpsp_room_demo_line_of_sight(
                        actor->reference.position, target_position))
                    continue;
                actor->aggressor = 1;
            }
            actor->hostile = 1;
        }
        actor->combat_cooldown -= frame_seconds;
        ranged_weapon = actor->combat_weapon_ready
            && (actor->weapon_info.weapon_type == 9
                || actor->weapon_info.weapon_type == 10)
            && actor->ammunition_info.is_weapon
            && actor->ammunition_remaining != 0;
        attack_range = ranged_weapon ? 192.0f : 112.0f;
        preferred_range = ranged_weapon ? 160.0f : 72.0f;
        if (distance_squared > attack_range * attack_range) {
            float pursuit_radius = actor->pursuing_player
                ? player_data.alarm_radius : 768.0f;
            if (distance_squared <= pursuit_radius * pursuit_radius) {
                float planar_distance = sqrtf(delta_x * delta_x + delta_y * delta_y);
                if (planar_distance > 1.0f) {
                    destination[0] = player_position[0]
                        - delta_x * preferred_range / planar_distance;
                    destination[1] = player_position[1]
                        - delta_y * preferred_range / planar_distance;
                    destination[2] = player_position[2];
                    mwpsp_room_demo_actor_travel_by_reference(
                        actor->reference.content_file_index,
                        actor->reference.reference_number, destination);
                }
            }
            continue;
        }
        memcpy(destination, actor->reference.position, sizeof(destination));
        mwpsp_room_demo_actor_travel_by_reference(
            actor->reference.content_file_index,
            actor->reference.reference_number, destination);
        if (actor->combat_cooldown > 0.0f)
            continue;
        {
            float target_position[3] = { player_position[0], player_position[1],
                                          player_position[2] + 64.0f };
            int32_t hit_chance;
            float damage;
            if (!mwpsp_room_demo_line_of_sight(actor->reference.position,
                                               target_position)) {
                actor->combat_cooldown = 0.25f;
                continue;
            }
            actor->combat_cooldown = 1.25f;
            hit_chance = mw_combat_hit_chance(actor->creature
                    ? actor->creature_combat
                    : actor->combat_weapon_ready
                        ? actor->weapon_info.weapon_skill : actor->hand_to_hand,
                actor->attributes[3], actor->attributes[7],
                actor->fatigue, actor->fatigue_max,
                player_stats.attributes[3], player_stats.attributes[7],
                player_stats.fatigue, player_stats.fatigue_max, 0, 0);
            if ((int32_t)(rand() % 100) >= hit_chance) {
                snprintf(combat_feedback, sizeof(combat_feedback),
                         "%.28s swings and misses.", actor->name);
            } else if (!ranged_weapon
                       && player_blocks_attack(actor,
                            !actor->creature && actor->combat_weapon_ready,
                            actor->combat_weapon_ready
                                ? actor->weapon_info.weight : 0.0f,
                            0.55f)) {
                combat_feedback_frames = 120;
            } else {
                int trains_armor = actor->creature
                    || actor->combat_weapon_ready || player_stats.fatigue <= 0;
                if (actor->creature || actor->combat_weapon_ready) {
                    int attack_options[3];
                    int attack_option_count = 0;
                    int attack_index;
                    int attack;
                    int32_t minimum;
                    int32_t maximum;
                    const mw_itm1_info *damage_info = NULL;
                    if (actor->creature) {
                        for (attack_index = 0; attack_index < 3; ++attack_index)
                            if (actor->creature_attacks[attack_index][1] > 0)
                                attack_options[attack_option_count++] = attack_index;
                        attack = attack_option_count > 0
                            ? attack_options[rand() % attack_option_count] : 0;
                        minimum = actor->creature_attacks[attack][0];
                        maximum = actor->creature_attacks[attack][1];
                    } else {
                        attack = ranged_weapon ? 0 : rand() % 3;
                        damage_info = ranged_weapon ? &actor->ammunition_info
                                                   : &actor->weapon_info;
                        minimum = damage_info->weapon_damage[attack][0];
                        maximum = damage_info->weapon_damage[attack][1];
                    }
                    if (maximum < minimum) maximum = minimum;
                    damage = mw_combat_weapon_damage(minimum, maximum, 0.55f);
                    if (!actor->creature)
                        damage = mw_combat_adjust_weapon_damage(damage, 1.0f,
                            actor->attributes[0], 0.5f, 0.1f);
                    {
                        float armor_multiplier = mw_armor_damage_multiplier(
                            player_armor_rating(), 0.1f);
                        int32_t health_damage = (int32_t)roundf(
                            damage * armor_multiplier);
                        if (health_damage < 0) health_damage = 0;
                        player_stats.health -= health_damage;
                        if (player_stats.health <= 0) {
                            player_stats.health = 0;
                            player_dead = 1;
                            snprintf(combat_feedback, sizeof(combat_feedback),
                                     "You have been slain.");
                        } else {
                            snprintf(combat_feedback, sizeof(combat_feedback),
                                     "%.20s hits: health %ld.", actor->name,
                                     (long)player_stats.health);
                        }
                    }
                } else {
                    damage = mw_combat_unarmed_damage(actor->hand_to_hand,
                                                      0.55f, 0.1f, 1.5f);
                    if (player_stats.fatigue > 0) {
                        int32_t drained = (int32_t)ceilf(damage);
                        player_stats.fatigue -= drained;
                        if (player_stats.fatigue < 0) player_stats.fatigue = 0;
                        snprintf(combat_feedback, sizeof(combat_feedback),
                                 "%.20s hits: fatigue %ld.", actor->name,
                                 (long)player_stats.fatigue);
                    } else {
                        float armor_multiplier = mw_armor_damage_multiplier(
                            player_armor_rating(), 0.1f);
                        int32_t health_damage = (int32_t)roundf(
                            damage * 0.1f * armor_multiplier);
                        if (health_damage < 0) health_damage = 0;
                        player_stats.health -= health_damage;
                        if (player_stats.health <= 0) {
                            player_stats.health = 0;
                            player_dead = 1;
                            snprintf(combat_feedback, sizeof(combat_feedback),
                                     "You have been slain.");
                        } else {
                            snprintf(combat_feedback, sizeof(combat_feedback),
                                     "%.20s hits: health %ld.", actor->name,
                                     (long)player_stats.health);
                        }
                    }
                }
                if (trains_armor)
                    train_armor_skill_on_hit();
            }
            if (ranged_weapon && actor->ammunition_remaining > 0) {
                actor->ammunition_remaining--;
                if (actor->ammunition_remaining == 0)
                    actor->combat_weapon_ready = 0;
            }
            combat_feedback_frames = 120;
        }
    }
}

static void load_player_data(void)
{
    uint32_t i;
    mw_ply1_close(&player_data);
    player_data_ready = mw_ply1_open(&player_data, PLAYER_DATA_PATH) == MW_PLY1_OK;
    memset(player_skill_names, 0, sizeof(player_skill_names));
    if (!player_data_ready)
        return;
    for (i = 0; i < MW_PLAYER_SKILL_COUNT; ++i) {
        mw_ply1_skill skill;
        if (mw_ply1_read_skill(&player_data, i, &skill) == MW_PLY1_OK)
            mw_ply1_read_string(&player_data, skill.name_offset,
                                player_skill_names[i], sizeof(player_skill_names[i]));
        {
            char *ch;
            for (ch = player_skill_names[i]; *ch; ++ch)
                *ch = (char)tolower((unsigned char)*ch);
        }
    }
}

static int player_attribute_index(const char *name)
{
    static const char *names[MW_PLAYER_ATTRIBUTE_COUNT] = {
        "strength", "intelligence", "willpower", "agility",
        "speed", "endurance", "personality", "luck"
    };
    uint32_t i;
    for (i = 0; i < MW_PLAYER_ATTRIBUTE_COUNT; ++i)
        if (script_name_equal(names[i], name))
            return (int)i;
    return -1;
}

static int player_skill_index(const char *name)
{
    uint32_t i;
    for (i = 0; i < MW_PLAYER_SKILL_COUNT; ++i)
        if (player_skill_names[i][0] && script_name_equal(player_skill_names[i], name))
            return (int)i;
    return -1;
}

static int preview_player_stats(void)
{
    if (character_preview_valid
        && character_preview_race == character_race_index
        && character_preview_class == character_class_index
        && character_preview_sex == character_sex)
        return player_stats_ready;
    player_stats_ready = mw_player_stats_create(&player_stats, &player_data,
        character_race_index, character_class_index, character_sex, 1.0f);
    character_preview_valid = 1;
    character_preview_race = character_race_index;
    character_preview_class = character_class_index;
    character_preview_sex = character_sex;
    return player_stats_ready;
}

static void render_character_creation(void)
{
    mw_ply1_race race;
    mw_ply1_class class_data;
    char race_name[MW_PLY1_STRING_CAPACITY] = "Unknown race";
    char class_name[MW_PLY1_STRING_CAPACITY] = "Unknown class";
    static const char *attribute_names[MW_PLAYER_ATTRIBUTE_COUNT] = {
        "STR", "INT", "WIL", "AGI", "SPD", "END", "PER", "LCK"
    };
    char attributes[128] = "";
    uint32_t i;
    load_birthsigns();
    if (mw_ply1_read_race(&player_data, character_race_index, &race) == MW_PLY1_OK)
        mw_ply1_read_string(&player_data, race.name_offset, race_name, sizeof(race_name));
    if (mw_ply1_read_class(&player_data, character_class_index, &class_data) == MW_PLY1_OK)
        mw_ply1_read_string(&player_data, class_data.name_offset, class_name, sizeof(class_name));
    if (preview_player_stats()) {
        size_t used = 0;
        for (i = 0; i < MW_PLAYER_ATTRIBUTE_COUNT; ++i) {
            int written = snprintf(attributes + used, sizeof(attributes) - used,
                                   "%s %ld%s", attribute_names[i],
                                   (long)player_stats.attributes[i],
                                   i == 7 ? "" : i == 3 ? "\n" : "  ");
            if (written < 0 || (size_t)written >= sizeof(attributes) - used)
                break;
            used += (size_t)written;
        }
    }
    if (character_creation_step == 0) {
        snprintf(dialogue_text, sizeof(dialogue_text),
                 "Character Setup - Race %lu/%lu\n\n> %.100s\nSex: %s\n\nD-pad Up/Down: Choose race\nTriangle: Change sex\nCross/Square: Continue  Start: Skip intro",
                 (unsigned long)(character_race_index + 1),
                 (unsigned long)player_data.race_count, race_name,
                 character_sex == 0 ? "Male" : "Female");
    } else if (character_creation_step == 1) {
        snprintf(dialogue_text, sizeof(dialogue_text),
                 "Character Setup - Class %lu/%lu\n\nRace: %.60s  %s\nClass: %.100s\n%s\nHealth %ld  Magicka %ld  Fatigue %ld\n\nD-pad Up/Down: Choose class\nCircle: Back  Cross/Square: Continue  Start: Skip intro",
                 (unsigned long)(character_class_index + 1),
                 (unsigned long)player_data.class_count, race_name,
                 character_sex == 0 ? "Male" : "Female", class_name, attributes,
                 (long)player_stats.health_max, (long)player_stats.magicka_max,
                 (long)player_stats.fatigue_max);
    } else {
        const char *sign_name = birthsign_count > 0
            ? birthsign_records[birthsign_selected].name : "None available";
        snprintf(dialogue_text, sizeof(dialogue_text),
                 "Character Setup - Birthsign %lu/%lu\n\nRace: %.60s  %s\nClass: %.100s\n> %.100s\n\nD-pad Up/Down: Choose birthsign\nCircle: Back  Cross/Square: Begin  Start: Skip intro",
                 (unsigned long)(birthsign_count > 0 ? birthsign_selected + 1 : 0),
                 (unsigned long)birthsign_count, race_name,
                 character_sex == 0 ? "Male" : "Female", class_name, sign_name);
    }
}

static uint32_t cycle_index(uint32_t value, uint32_t count, int direction)
{
    if (count == 0)
        return 0;
    if (direction < 0)
        return value == 0 ? count - 1 : value - 1;
    return value + 1 >= count ? 0 : value + 1;
}

static int32_t script_item_count(const mw_script_value *arguments,
                                 uint32_t argument_count, uint32_t index)
{
    float value = 1.0f;
    if (index < argument_count) {
        if (arguments[index].is_string || !isfinite(arguments[index].number))
            return 0;
        value = arguments[index].number;
    }
    if (value < -2147483648.0f) value = -2147483648.0f;
    if (value > 2147483520.0f) value = 2147483520.0f;
    {
        int32_t count = (int32_t)value;
        if (count < 0)
            count = (int32_t)(uint16_t)count;
        return count;
    }
}

static void normalize_gold_item_id(const char *item_id, char *output,
                                   uint32_t capacity)
{
    if (script_name_equal(item_id, "gold_005")
        || script_name_equal(item_id, "gold_010")
        || script_name_equal(item_id, "gold_025")
        || script_name_equal(item_id, "gold_100")) {
        snprintf(output, capacity, "gold_001");
        return;
    }
    snprintf(output, capacity, "%s", item_id);
}

static int find_dialogue_topic_index(const char *name, uint32_t *index,
                                     mw_dlg1_topic *topic)
{
    uint32_t low = 0, high = dialogue_data.topic_count;
    char candidate[MW_ESM3_CELL_NAME_CAPACITY];
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        if (mw_dlg1_read_topic(&dialogue_data, middle, topic) != MW_DLG1_OK
            || mw_dlg1_read_string(&dialogue_data, topic->name_offset,
                                   candidate, sizeof(candidate)) < MW_DLG1_OK)
            return 0;
        if (script_name_equal(candidate, name)) {
            *index = middle;
            return 1;
        }
        {
            const unsigned char *left = (const unsigned char *)candidate;
            const unsigned char *right = (const unsigned char *)name;
            int order = 0;
            while (*left && *right) {
                int a = tolower(*left), b = tolower(*right);
                if (a != b) { order = a < b ? -1 : 1; break; }
                ++left;
                ++right;
            }
            if (order == 0 && *left != *right)
                order = *left ? 1 : -1;
            if (order < 0)
                low = middle + 1;
            else
                high = middle;
        }
    }
    return 0;
}

static void add_conversation_topic(uint32_t topic_index,
                                   const mw_dialogue_query *query)
{
    uint32_t i, response_index;
    uint32_t topic_limit = CONVERSATION_TOPIC_LIMIT
        - (conversation_pay_fine_available ? 1U : 0U);
    mw_dlg1_topic topic;
    if (conversation_topic_count >= topic_limit
        || mw_dlg1_read_topic(&dialogue_data, topic_index, &topic) != MW_DLG1_OK
        || topic.type != 0)
        return;
    for (i = 0; i < conversation_topic_count; ++i)
        if (conversation_topics[i] == topic_index)
            return;
    if (mw_dialogue_select_response(&dialogue_data, &topic, query,
                                   &response_index) == MW_DLG1_OK)
        conversation_topics[conversation_topic_count++] = topic_index;
}

static void build_conversation_topic_list(interaction_actor *actor,
                                          const char *current_cell)
{
    uint32_t i;
    mw_dialogue_query query;
    conversation_topic_count = 0;
    conversation_topic_selected = 0;
    conversation_pay_fine_available = actor != NULL && !actor->creature
        && script_name_equal(actor->class_id, "guard")
        && player_stats_ready && player_stats.bounty > 0;
    fill_dialogue_query(actor, current_cell, &query);
    for (i = 0; i < actor->topic_count
         && conversation_topic_count < CONVERSATION_TOPIC_LIMIT
             - (conversation_pay_fine_available ? 1U : 0U); ++i) {
        uint32_t topic_index;
        mw_dlg1_topic topic;
        if (mw_dlg1_read_speaker_topic(&dialogue_data, actor->first_topic + i,
                                       &topic_index) != MW_DLG1_OK
            || mw_dlg1_read_topic(&dialogue_data, topic_index, &topic) != MW_DLG1_OK)
            continue;
        add_conversation_topic(topic_index, &query);
    }
    for (i = 0; i < known_topic_count
         && conversation_topic_count < CONVERSATION_TOPIC_LIMIT
             - (conversation_pay_fine_available ? 1U : 0U); ++i) {
        uint32_t topic_index;
        mw_dlg1_topic topic;
        if (find_dialogue_topic_index(known_topics[i], &topic_index, &topic))
            add_conversation_topic(topic_index, &query);
    }
    if (conversation_pay_fine_available
        && conversation_topic_count < CONVERSATION_TOPIC_LIMIT)
        conversation_topics[conversation_topic_count++] =
            CONVERSATION_PAY_FINE_TOPIC;
}

static void show_conversation_topics(void)
{
    mw_dlg1_topic topic;
    char topic_name[128] = "No topic";
    if (conversation_topic_count == 0 || conversation_actor == NULL) {
        snprintf(dialogue_text, sizeof(dialogue_text), "%.70s:\n%.180s\n\nCircle: Close",
                 conversation_actor ? conversation_actor->name : "", dialogue_greeting);
        return;
    }
    if (conversation_topic_selected >= conversation_topic_count)
        conversation_topic_selected = 0;
    if (conversation_topics[conversation_topic_selected]
        == CONVERSATION_PAY_FINE_TOPIC) {
        snprintf(dialogue_text, sizeof(dialogue_text),
                 "%.70s:\n%.180s\n\nTopics %lu/%lu\n> Pay fine (%ld gold)\n\nUp/Down: Browse\nSquare: Pay fine  Circle: End",
                 conversation_actor->name, dialogue_greeting,
                 (unsigned long)(conversation_topic_selected + 1),
                 (unsigned long)conversation_topic_count,
                 (long)player_stats.bounty);
        return;
    }
    if (mw_dlg1_read_topic(&dialogue_data,
                           conversation_topics[conversation_topic_selected], &topic) == MW_DLG1_OK)
        mw_dlg1_read_string(&dialogue_data, topic.name_offset, topic_name, sizeof(topic_name));
    snprintf(dialogue_text, sizeof(dialogue_text),
             "%.70s:\n%.180s\n\nTopics %lu/%lu\n> %.120s\n\nUp/Down: Browse\nSquare: Select  Circle: End",
             conversation_actor->name, dialogue_greeting,
             (unsigned long)(conversation_topic_selected + 1),
             (unsigned long)conversation_topic_count, topic_name);
}

static void run_dialogue_result(const mw_dlg1_response *response)
{
    char info_id[MW_ESM3_CELL_NAME_CAPACITY];
    char script_name[MW_ESM3_CELL_NAME_CAPACITY * 2 + 32];
    if (!script_vm_ready || response == NULL || conversation_actor == NULL
        || mw_dlg1_read_string(&dialogue_data, response->info_id_offset,
                               info_id, sizeof(info_id)) < MW_DLG1_OK
        || info_id[0] == '\0')
        return;
    snprintf(script_name, sizeof(script_name), "@dialogue/%s/%s",
             info_id, conversation_actor->id);
    dialogue_result_running = 1;
    script_vm_result = conversation_actor->script_name[0] != '\0'
        ? mw_script_vm_run_once_for_named_instance(&script_runtime, script_name,
              conversation_actor->script_name, conversation_actor->instance_name,
              512)
        : mw_script_vm_run_once(&script_runtime, script_name, 512);
    dialogue_result_running = 0;
}

static void render_conversation_response(void)
{
    if (conversation_choice_count > 0) {
        if (conversation_choice_selected >= conversation_choice_count)
            conversation_choice_selected = 0;
        snprintf(dialogue_text, sizeof(dialogue_text),
                 "%.70s:\n%.220s\n\nChoice %lu/%lu:\n> %.100s\n\nUp/Down: Choose\nSquare: Answer",
                 conversation_actor->name, conversation_response_line,
                 (unsigned long)(conversation_choice_selected + 1),
                 (unsigned long)conversation_choice_count,
                 conversation_choices[conversation_choice_selected].text);
    } else if (conversation_goodbye) {
        snprintf(dialogue_text, sizeof(dialogue_text), "%.70s:\n%.370s\n\nCircle: Close",
                 conversation_actor->name, conversation_response_line);
    } else {
        snprintf(dialogue_text, sizeof(dialogue_text), "%.70s:\n%.370s\n\nCircle: Topics",
                 conversation_actor->name, conversation_response_line);
    }
}

static void pay_guard_fine(void)
{
    conversation_choice_count = 0;
    dialogue_screen = 2;
    if (mw_crime_pay_fine(&player_stats.bounty, &player_inventory)) {
        recalculate_player_inventory_weight();
        conversation_goodbye = 1;
        snprintf(conversation_response_line, sizeof(conversation_response_line),
                 "The fine is paid. Your bounty is cleared.");
    } else {
        conversation_goodbye = 0;
        snprintf(conversation_response_line, sizeof(conversation_response_line),
                 "You need %ld gold to pay your fine.",
                 (long)player_stats.bounty);
    }
    render_conversation_response();
}

static void show_topic_response_choice(const char *current_cell, int32_t choice)
{
    mw_dlg1_topic topic;
    mw_dialogue_query query;
    uint32_t response_index;
    mw_dlg1_response response;
    char response_text[384];
    if (conversation_actor == NULL
        || mw_dlg1_read_topic(&dialogue_data, conversation_active_topic,
                              &topic) != MW_DLG1_OK) {
        snprintf(dialogue_text, sizeof(dialogue_text), "Dialogue topic unavailable.\n\nCircle: Topics");
        return;
    }
    fill_dialogue_query(conversation_actor, current_cell, &query);
    query.choice = choice;
    conversation_choice_count = 0;
    if (mw_dialogue_select_response(&dialogue_data, &topic, &query,
                                    &response_index) != MW_DLG1_OK
        || mw_dlg1_read_response(&dialogue_data, response_index, &response) != MW_DLG1_OK
        || mw_dlg1_read_string(&dialogue_data, response.text_offset,
                               response_text, sizeof(response_text)) < MW_DLG1_OK) {
        snprintf(dialogue_text, sizeof(dialogue_text), "No matching response.\n\nCircle: Topics");
        return;
    }
    snprintf(conversation_response_line, sizeof(conversation_response_line), "%.380s",
             response_text);
    run_dialogue_result(&response);
    render_conversation_response();
}

static void show_topic_response(const char *current_cell)
{
    if (conversation_topic_count == 0
        || conversation_topic_selected >= conversation_topic_count) {
        snprintf(dialogue_text, sizeof(dialogue_text), "Dialogue topic unavailable.\n\nCircle: Topics");
        return;
    }
    conversation_active_topic = conversation_topics[conversation_topic_selected];
    conversation_goodbye = 0;
    show_topic_response_choice(current_cell, -1);
}

static int begin_actor_dialogue(interaction_actor *actor,
                                const char *current_cell)
{
    mw_dialogue_query query;
    uint32_t greeting;
    int greeting_found = 0;
    if (actor == NULL || dialogue_result != MW_DLG1_OK)
        return 0;
    conversation_goodbye = 0;
    conversation_actor = actor;
    fill_dialogue_query(actor, current_cell, &query);

    /* OpenMW's dialogue manager checks Greeting 0 through Greeting 9 in order. */
    for (greeting = 0; greeting < 10; ++greeting) {
        char topic_name[16];
        mw_dlg1_topic topic;
        uint32_t response_index;
        mw_dlg1_response response;
        char response_text[384];
        snprintf(topic_name, sizeof(topic_name), "Greeting %lu", (unsigned long)greeting);
        if (mw_dlg1_find_topic(&dialogue_data, topic_name, &topic) != MW_DLG1_OK
            || topic.type != 2)
            continue;
        if (mw_dialogue_select_response(&dialogue_data, &topic, &query,
                                        &response_index) != MW_DLG1_OK)
            continue;
        if (mw_dlg1_read_response(&dialogue_data, response_index, &response) != MW_DLG1_OK)
            continue;
        if (mw_dlg1_read_string(&dialogue_data, response.text_offset,
                                response_text, sizeof(response_text)) < MW_DLG1_OK)
            continue;
        snprintf(dialogue_greeting, sizeof(dialogue_greeting), "%.250s", response_text);
        conversation_actor = actor;
        run_dialogue_result(&response);
        greeting_found = 1;
        break;
    }
    if (!greeting_found)
        snprintf(dialogue_greeting, sizeof(dialogue_greeting), "No matching greeting.");
    actor->talked_to_pc = 1;
    remember_talked_to_actor(actor->id);
    conversation_actor = actor;
    build_conversation_topic_list(actor, current_cell);
    dialogue_screen = conversation_topic_count > 0 ? 1 : 2;
    dialogue_active = 1;
    if (dialogue_screen == 1) {
        show_conversation_topics();
    } else if (greeting_found) {
        snprintf(dialogue_text, sizeof(dialogue_text), "%.70s:\n%.250s\n\nCircle: Close",
                 actor->name, dialogue_greeting);
    } else {
        snprintf(dialogue_text, sizeof(dialogue_text), "No dialogue available for %.70s.\n\nCircle: Close",
                 actor->name);
    }
    mwpsp_room_demo_set_hud_text(dialogue_text);
    return 1;
}

static void try_activate_door(mw_esm3_index *index, char current_cell[],
                              char current_mesh_path[], int *current_is_exterior,
                              int *current_grid_x, int *current_grid_y,
                              const mw_esm3_cell_ref *target)
{
    const mw_esm3_cell_ref *nearest = target;

    if (nearest == NULL) {
        write_transition_log("no-facing-nearby-teleport-door", current_cell);
        return;
    }

    {
        mw_esm3_index_entry destination_entry;
        mw_esm3_cell_header destination_header;
        char slug[MW_ESM3_CELL_NAME_CAPACITY];
        char destination_path[512];
        char collision_path[512];
        char destination_name[MW_ESM3_CELL_NAME_CAPACITY];
        float old_position[3];
        float old_yaw;
        char *extension;
        int loaded;
        int destination_is_exterior = nearest->teleport_cell[0] == '\0';
        int destination_grid_x = 0;
        int destination_grid_y = 0;

        if (nearest->is_locked) {
            uint32_t i;
            int has_key = nearest->key_id[0] != '\0'
                && mw_inventory_count(&player_inventory, nearest->key_id) > 0;
            mw_sav1_reference_state *saved;
            if (!has_key) {
                mwpsp_room_demo_set_hud_text("The door is locked.");
                write_transition_log("door-locked", nearest->key_id);
                return;
            }
            saved = mw_sav1_reference_state_get_or_add(
                save_reference_states, &save_reference_state_count,
                MW_SAV1_REFERENCE_STATE_LIMIT,
                nearest->content_file_index, nearest->reference_number);
            if (saved == NULL) {
                mwpsp_room_demo_set_hud_text(
                    "Unable to save the unlocked door state.");
                write_transition_log("door-state-limit", nearest->key_id);
                return;
            }
            saved->flags |= MW_SAV1_REFERENCE_UNLOCKED;
            if (nearest->trap_id[0] != '\0')
                saved->flags |= MW_SAV1_REFERENCE_TRAP_DISARMED;
            /* OpenMW's Door::activate uses a matching key to unlock without
               consuming it. Persist its RefNum so cell reload/save keeps it unlocked. */
            for (i = 0; i < interaction_door_count; ++i) {
                mw_esm3_cell_ref *door = &interaction_doors[i];
                if (door->content_file_index == nearest->content_file_index
                    && door->reference_number == nearest->reference_number) {
                    door->is_locked = 0;
                    door->lock_level = 0;
                    door->trap_id[0] = '\0';
                    break;
                }
            }
            mwpsp_room_demo_set_hud_text("Key used. Door unlocked.");
        }
        if (nearest->trap_id[0] != '\0') {
            /* The trap reference is preserved. Trap spell effects and the
               OpenMW disarm attempt UI are not implemented yet. */
            mwpsp_room_demo_set_hud_text("The door is trapped.");
            write_transition_log("door-trap-unsupported", nearest->trap_id);
            return;
        }

        if (destination_is_exterior) {
            destination_grid_x = (int)floorf(nearest->teleport_position[0] / 8192.0f);
            destination_grid_y = (int)floorf(nearest->teleport_position[1] / 8192.0f);
            if (mw_esm3_index_find_cell_by_grid(index, GAME_DATA_PATH,
                                                destination_grid_x,
                                                destination_grid_y,
                                                &destination_entry,
                                                &destination_header) != MW_ESM3_OK) {
                write_transition_log("destination-cell-not-found", "exterior");
                return;
            }
            snprintf(destination_name, sizeof(destination_name), "Exterior %d,%d",
                     destination_grid_x, destination_grid_y);
        } else {
            if (mw_esm3_index_find_cell_by_name(index, GAME_DATA_PATH,
                                                nearest->teleport_cell,
                                                &destination_entry,
                                                &destination_header) != MW_ESM3_OK) {
                write_transition_log("destination-cell-not-found",
                                     nearest->teleport_cell);
                return;
            }
            snprintf(destination_name, sizeof(destination_name), "%s",
                     nearest->teleport_cell);
        }
        cell_name_slug(destination_name, slug);
        if (snprintf(destination_path, sizeof(destination_path), "%s%s/cell.pms",
                     CELL_PATH_ROOT, slug) >= (int)sizeof(destination_path)) {
            write_transition_log("destination-path-too-long", destination_name);
            return;
        }
        if (snprintf(collision_path, sizeof(collision_path), "%s",
                     destination_path) >= (int)sizeof(collision_path)) {
            write_transition_log("destination-path-too-long", destination_name);
            return;
        }
        extension = strrchr(collision_path, '.');
        if (extension == NULL) {
            write_transition_log("destination-path-invalid", destination_name);
            return;
        }
        strcpy(extension, ".pfc");
        if (!cell_geometry_exists(destination_path) || !file_exists(collision_path)) {
            write_transition_log("destination-package-not-staged", destination_name);
            return;
        }

        mwpsp_room_demo_get_position(old_position, &old_yaw);
        if (!capture_actor_states()) {
            write_transition_log("actor-state-capacity", destination_name);
            return;
        }
        loaded = load_cell_with_openmw_pathgrid(index, destination_name,
            destination_is_exterior, destination_grid_x, destination_grid_y,
            destination_path, nearest->teleport_position,
            nearest->teleport_rotation[2]);
        if (!loaded) {
            load_cell_with_openmw_pathgrid(index, current_cell,
                *current_is_exterior, *current_grid_x, *current_grid_y,
                current_mesh_path, old_position, old_yaw);
            restore_actor_states();
            write_transition_log("destination-load-failed", destination_name);
            return;
        }
        restore_actor_states();
        actor_social_restore_pending = 1;
        interaction_doors_valid = 0;
        interaction_actors_valid = 0;
        strcpy(current_cell, destination_name);
        strcpy(current_mesh_path, destination_path);
        *current_is_exterior = destination_is_exterior;
        *current_grid_x = destination_grid_x;
        *current_grid_y = destination_grid_y;
        write_transition_log("transitioned", current_cell);
    }
}

enum frame_profile_section {
    FRAME_PROFILE_DOORS,
    FRAME_PROFILE_SCRIPT,
    FRAME_PROFILE_HUD,
    FRAME_PROFILE_SECTIONS
};

static uint32_t frame_profile_section_sum_us[FRAME_PROFILE_SECTIONS];

static void frame_profile_add_section(enum frame_profile_section section,
                                      uint32_t start_us)
{
    frame_profile_section_sum_us[section] += sceKernelGetSystemTimeLow() - start_us;
}

static void record_frame_profile(uint32_t buttons, int controls_locked)
{
    static uint32_t window_start;
    static uint32_t previous_frame;
    static uint32_t minimum_frame_us = 0xffffffffu;
    static uint32_t maximum_frame_us;
    static uint32_t frame_count;
    static uint32_t interval_count;
    static uint32_t frame_intervals_us[MW_FRAME_STATS_WINDOW];
    static uint32_t draw_calls_sum;
    static uint32_t triangles_sum;
    static uint32_t submit_us_sum;
    static uint32_t ge_wait_us_sum;
    static uint32_t vblank_wait_us_sum;
    mwpsp_render_profile render_profile;
    float player_position[3], player_yaw;
    uint32_t now = sceKernelGetSystemTimeLow();

    mwpsp_room_demo_get_position(player_position, &player_yaw);
    mwpsp_room_demo_get_render_profile(&render_profile);
    draw_calls_sum += render_profile.draw_calls;
    triangles_sum += render_profile.triangles;
    submit_us_sum += render_profile.submit_us;
    ge_wait_us_sum += render_profile.ge_wait_us;
    vblank_wait_us_sum += render_profile.vblank_wait_us;

    if (previous_frame != 0) {
        uint32_t frame_us = now - previous_frame;
        if (interval_count < MW_FRAME_STATS_WINDOW)
            frame_intervals_us[interval_count++] = frame_us;
        if (frame_us < minimum_frame_us) minimum_frame_us = frame_us;
        if (frame_us > maximum_frame_us) maximum_frame_us = frame_us;
    }
    previous_frame = now;
    if (window_start == 0) window_start = now;
    frame_count++;
    if (frame_count >= 120) {
        uint32_t elapsed_us = now - window_start;
        if (frame_profile_file == NULL) {
            frame_profile_file = fopen(FRAME_PROFILE_PATH, "ab");
            if (frame_profile_file != NULL)
                setvbuf(frame_profile_file, frame_profile_buffer, _IOFBF,
                        sizeof(frame_profile_buffer));
        }
        if (frame_profile_file != NULL) {
            fprintf(frame_profile_file,
                    "frames=%lu intervals=%lu average_ms=%.2f min_ms=%.2f p95_ms=%.2f p99_ms=%.2f max_ms=%.2f fps=%.2f fps_1pct_low=%.2f draw_calls=%.1f triangles=%.1f submit_ms=%.2f ge_wait_ms=%.2f vblank_ms=%.2f doors_ms=%.2f script_ms=%.2f hud_ms=%.2f buttons=0x%08lx controls_locked=%d pos=%.1f,%.1f,%.1f yaw=%.3f\n",
                    (unsigned long)frame_count,
                    (unsigned long)interval_count,
                    interval_count > 0
                        ? elapsed_us / (float)interval_count / 1000.0f : 0.0f,
                    minimum_frame_us / 1000.0f,
                    mw_frame_percentile_us(frame_intervals_us,
                        interval_count, 95) / 1000.0f,
                    mw_frame_percentile_us(frame_intervals_us,
                        interval_count, 99) / 1000.0f,
                    maximum_frame_us / 1000.0f,
                    elapsed_us > 0 ? interval_count * 1000000.0f / elapsed_us : 0.0f,
                    mw_frame_percentile_us(frame_intervals_us,
                        interval_count, 99) > 0
                        ? 1000000.0f / mw_frame_percentile_us(
                            frame_intervals_us, interval_count, 99) : 0.0f,
                    draw_calls_sum / (float)frame_count,
                    triangles_sum / (float)frame_count,
                    submit_us_sum / (float)frame_count / 1000.0f,
                    ge_wait_us_sum / (float)frame_count / 1000.0f,
                    vblank_wait_us_sum / (float)frame_count / 1000.0f,
                    frame_profile_section_sum_us[FRAME_PROFILE_DOORS] / (float)frame_count / 1000.0f,
                    frame_profile_section_sum_us[FRAME_PROFILE_SCRIPT] / (float)frame_count / 1000.0f,
                    frame_profile_section_sum_us[FRAME_PROFILE_HUD] / (float)frame_count / 1000.0f,
                    (unsigned long)buttons, controls_locked,
                    player_position[0], player_position[1], player_position[2],
                    player_yaw);
            if (++frame_profile_windows_since_flush >= 4) {
                fflush(frame_profile_file);
                frame_profile_windows_since_flush = 0;
            }
        }
        window_start = now;
        frame_count = 0;
        interval_count = 0;
        draw_calls_sum = 0;
        triangles_sum = 0;
        submit_us_sum = 0;
        ge_wait_us_sum = 0;
        vblank_wait_us_sum = 0;
        memset(frame_profile_section_sum_us, 0, sizeof(frame_profile_section_sum_us));
        minimum_frame_us = 0xffffffffu;
        maximum_frame_us = 0;
    }
}

typedef struct data_probe {
    uint32_t cell_count;
    uint32_t first_cell_offset;
    int has_cell;
    int has_cell_header;
    mw_esm3_cell_header first_cell;
    int has_named_cell;
    mw_esm3_cell_header named_cell;
    uint32_t sample_reference_count;
    mw_esm3_cell_ref sample_references[PROBE_REFERENCE_LIMIT];
} data_probe;

static int exit_callback(int arg1, int arg2, void *common)
{
    (void)arg1;
    (void)arg2;
    (void)common;
    if (frame_profile_file != NULL) {
        fflush(frame_profile_file);
        fclose(frame_profile_file);
        frame_profile_file = NULL;
    }
    sceKernelExitGame();
    return 0;
}

static int callback_thread(SceSize args, void *argp)
{
    int callback_id;

    (void)args;
    (void)argp;
    callback_id = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    if (callback_id >= 0) {
        sceKernelRegisterExitCallback(callback_id);
    }
    return 0;
}

static void setup_callbacks(void)
{
    int thread_id = sceKernelCreateThread("Callback Thread", callback_thread,
                                          0x11, 0xFA0, 0, NULL);
    if (thread_id >= 0) {
        sceKernelStartThread(thread_id, 0, NULL);
    }
}

static enum mw_esm3_result load_data(mw_esm3_index *index,
                                     mw_esm3_header *header,
                                     enum mw_esm3_result *index_result,
                                     data_probe *probe)
{
    enum mw_esm3_result result;
    const char *master_path = GAME_DATA_PATH;
    mw_esm3_index_range cells;
    mw_esm3_index_entry first_cell;
    mw_esm3_index_entry named_cell_entry;
    mw_esm3_cell_ref_iterator references = {0};
    enum mw_esm3_result reference_result;

    probe->cell_count = 0;
    probe->first_cell_offset = 0;
    probe->has_cell = 0;
    probe->has_cell_header = 0;

    mw_esm3_index_close(index);
    if (file_exists(CONTENT_LIST_PATH)) {
        *index_result = mw_esm3_content_list_open(index, GAME_DATA_ROOT,
                                                   CONTENT_LIST_PATH);
        if (*index_result != MW_ESM3_OK) return *index_result;
        master_path = mw_esm3_content_first_path(index);
        if (master_path == NULL) {
            *index_result = MW_ESM3_INDEX_BAD_FORMAT;
            return *index_result;
        }
    } else {
        *index_result = mw_esm3_index_open(index, GAME_DATA_PATH,
                                            GAME_INDEX_PATH);
        if (*index_result != MW_ESM3_OK) return *index_result;
    }
    result = mw_esm3_read_header_encoding(master_path, index->encoding,
                                          header);
    if (result != MW_ESM3_OK) return result;
    if (*index_result == MW_ESM3_OK
        && mw_esm3_index_find(index, "CELL", &cells) == MW_ESM3_OK) {
        probe->cell_count = cells.remaining;
        if (mw_esm3_index_next(index, &cells, &first_cell) == MW_ESM3_OK) {
            probe->first_cell_offset = first_cell.record_offset;
            probe->has_cell = 1;
            probe->has_cell_header = mw_esm3_index_read_cell_header(
                index, GAME_DATA_PATH, &first_cell,
                &probe->first_cell) == MW_ESM3_OK;
        }
    }
    if (*index_result == MW_ESM3_OK
        && mw_esm3_index_find_cell_by_name(index, GAME_DATA_PATH,
                                           PROBE_CELL_NAME, &named_cell_entry,
                                           &probe->named_cell) == MW_ESM3_OK) {
        probe->has_named_cell = 1;
        if (mw_esm3_cell_ref_iterator_open_index(&references, index,
                GAME_DATA_PATH, &named_cell_entry) == MW_ESM3_OK) {
            while (probe->sample_reference_count < PROBE_REFERENCE_LIMIT) {
                reference_result = mw_esm3_cell_ref_iterator_next(
                    &references,
                    &probe->sample_references[probe->sample_reference_count]);
                if (reference_result != MW_ESM3_OK) {
                    break;
                }
                probe->sample_reference_count++;
            }
            mw_esm3_cell_ref_iterator_close(&references);
        }
    }
    return result;
}

static int script_name_equal(const char *left, const char *right)
{
    while (*left && *right &&
           tolower((unsigned char)*left) == tolower((unsigned char)*right)) {
        ++left;
        ++right;
    }
    return *left == '\0' && *right == '\0';
}

static uint32_t script_message_format_argument_count(const char *format)
{
    uint32_t count = 0;
    const char *cursor = format;
    while (*cursor != '\0') {
        if (*cursor++ != '%')
            continue;
        if (*cursor == '%') {
            ++cursor;
            continue;
        }
        while (*cursor == '.' || (*cursor >= '0' && *cursor <= '9'))
            ++cursor;
        if (*cursor == 'g' || *cursor == 'f' || *cursor == 'd'
            || *cursor == 'i' || *cursor == 's') {
            ++count;
            ++cursor;
        }
    }
    return count;
}

static void append_script_message(char output[], size_t capacity,
                                  size_t *used, const char *value)
{
    size_t length;
    size_t available;
    if (*used >= capacity - 1)
        return;
    available = capacity - *used - 1;
    length = strlen(value);
    if (length > available)
        length = available;
    memcpy(output + *used, value, length);
    *used += length;
    output[*used] = '\0';
}

static void format_script_message(const mw_script_value *arguments,
                                  uint32_t argument_count, char output[],
                                  size_t capacity)
{
    const char *cursor = arguments[0].text;
    uint32_t value_index = 1;
    size_t used = 0;
    output[0] = '\0';
    while (*cursor != '\0' && used < capacity - 1) {
        char conversion;
        char specifier[16];
        char formatted[128];
        size_t specifier_length = 1;
        const char *start;
        if (*cursor != '%') {
            char character[2] = { *cursor++, '\0' };
            append_script_message(output, capacity, &used, character);
            continue;
        }
        start = cursor++;
        if (*cursor == '%') {
            append_script_message(output, capacity, &used, "%");
            cursor++;
            continue;
        }
        specifier[0] = '%';
        while ((*cursor == '.' || (*cursor >= '0' && *cursor <= '9'))
               && specifier_length + 2 < sizeof(specifier))
            specifier[specifier_length++] = *cursor++;
        conversion = *cursor;
        if (*cursor != '\0')
            cursor++;
        if (conversion != 'g' && conversion != 'f' && conversion != 'd'
            && conversion != 'i' && conversion != 's') {
            size_t literal_length = (size_t)(cursor - start);
            if (literal_length >= sizeof(formatted))
                literal_length = sizeof(formatted) - 1;
            memcpy(formatted, start, literal_length);
            formatted[literal_length] = '\0';
            append_script_message(output, capacity, &used, formatted);
            continue;
        }
        specifier[specifier_length++] = conversion;
        specifier[specifier_length] = '\0';
        if (value_index >= argument_count) {
            append_script_message(output, capacity, &used, start);
            break;
        }
        if (conversion == 's') {
            if (arguments[value_index].is_string)
                snprintf(formatted, sizeof(formatted), specifier,
                         arguments[value_index].text);
            else
                snprintf(formatted, sizeof(formatted), "?");
        } else if (arguments[value_index].is_string
                   || !isfinite(arguments[value_index].number)) {
            snprintf(formatted, sizeof(formatted), "?");
        } else if (conversion == 'd' || conversion == 'i') {
            float number = arguments[value_index].number;
            int integer;
            if (number < -2147483648.0f)
                integer = -2147483647 - 1;
            else if (number > 2147483520.0f)
                integer = 2147483647;
            else
                integer = (int)number;
            snprintf(formatted, sizeof(formatted), specifier, integer);
        } else {
            snprintf(formatted, sizeof(formatted), specifier,
                     (double)arguments[value_index].number);
        }
        append_script_message(output, capacity, &used, formatted);
        value_index++;
    }
}

static void open_script_message(const mw_script_value *arguments,
                                uint32_t argument_count)
{
    uint32_t first_button;
    uint32_t i;
    if (script_message_active || argument_count == 0
        || !arguments[0].is_string)
        return;
    format_script_message(arguments, argument_count, script_message_text,
                          sizeof(script_message_text));
    first_button = 1 + script_message_format_argument_count(arguments[0].text);
    if (first_button > argument_count)
        first_button = argument_count;
    script_message_button_count = 0;
    for (i = first_button; i < argument_count
         && script_message_button_count < SCRIPT_MESSAGE_BUTTON_LIMIT; ++i) {
        if (!arguments[i].is_string)
            continue;
        snprintf(script_message_buttons[script_message_button_count],
                 sizeof(script_message_buttons[0]), "%.95s",
                 arguments[i].text);
        script_message_button_count++;
    }
    script_message_button_selected = 0;
    script_message_result_ready = 0;
    script_message_active = 1;
    script_message_just_opened = 1;
}

static void render_script_message(void)
{
    char text[512];
    size_t used;
    uint32_t i;
    snprintf(text, sizeof(text), "%.255s", script_message_text);
    used = strlen(text);
    for (i = 0; i < script_message_button_count && used < sizeof(text) - 1; ++i) {
        int written = snprintf(text + used, sizeof(text) - used,
            "\n%s%s", i == script_message_button_selected ? "> " : "  ",
            script_message_buttons[i]);
        if (written < 0 || (size_t)written >= sizeof(text) - used)
            break;
        used += (size_t)written;
    }
    if (script_message_button_count == 0 && used < sizeof(text) - 1)
        snprintf(text + used, sizeof(text) - used, "\nCircle: Continue");
    else if (used < sizeof(text) - 1)
        snprintf(text + used, sizeof(text) - used, "\nUp/Down: Select  Circle: Choose");
    mwpsp_room_demo_set_hud_text(text);
}

static void update_script_frame_time(void)
{
    uint32_t now = sceKernelGetSystemTimeLow();
    if (script_frame_time_valid) {
        uint32_t elapsed = now - previous_script_frame_time;
        script_frame_seconds = elapsed / 1000000.0f;
        if (script_frame_seconds > 0.2f)
            script_frame_seconds = 0.2f;
        if (script_frame_seconds < 0.0f)
            script_frame_seconds = 0.0f;
    } else {
        script_frame_time_valid = 1;
        script_frame_seconds = 1.0f / 60.0f;
    }
    previous_script_frame_time = now;
}

static void advance_world_clock(void)
{
    float hour;
    float day_value;
    float month_value;
    float year_value;
    float days_passed_value;
    float time_scale = 30.0f;
    mw_world_clock clock;
    if (!script_vm_ready)
        return;
    mw_script_vm_get_global(&script_runtime, "timescale", &time_scale);
    if (!isfinite(time_scale))
        time_scale = 30.0f;
    if (time_scale < 0.0f)
        time_scale = 0.0f;
    if (time_scale > 10000.0f)
        time_scale = 10000.0f;
    mwpsp_room_demo_set_game_time_scale(time_scale);
    if (script_message_active || dialogue_active
        || journal_open || inventory_open || container_open || save_menu_open
        || magic_menu_open || character_creation_open || levelup_open
        || mw_script_vm_get_global(&script_runtime, "hour", &hour) != MW_SCRIPT_VM_OK
        || mw_script_vm_get_global(&script_runtime, "day", &day_value) != MW_SCRIPT_VM_OK
        || mw_script_vm_get_global(&script_runtime, "month", &month_value) != MW_SCRIPT_VM_OK
        || mw_script_vm_get_global(&script_runtime, "year", &year_value) != MW_SCRIPT_VM_OK)
        return;
    if (!isfinite(hour) || !isfinite(day_value) || !isfinite(month_value)
        || !isfinite(year_value) || !isfinite(time_scale)
        || hour > 876000.0f || day_value < -1000000.0f
        || day_value > 365000.0f || month_value < -1200.0f
        || month_value > 1200.0f || year_value < -1000000.0f
        || year_value > 1000000.0f)
        return;
    if (time_scale < 0.0f)
        time_scale = 0.0f;
    if (time_scale > 10000.0f)
        time_scale = 10000.0f;
    clock.hour = hour;
    clock.day = (int32_t)day_value;
    clock.month = (int32_t)month_value;
    clock.year = (int32_t)year_value;
    clock.days_passed = 0.0f;
    clock.has_days_passed = mw_script_vm_get_global(
        &script_runtime, "dayspassed", &days_passed_value) == MW_SCRIPT_VM_OK
        && isfinite(days_passed_value);
    if (clock.has_days_passed)
        clock.days_passed = days_passed_value;
    if (!mw_world_clock_advance(&clock, script_frame_seconds * time_scale))
        return;
    mw_script_vm_set_global(&script_runtime, "hour", clock.hour);
    mw_script_vm_set_global(&script_runtime, "day", (float)clock.day);
    mw_script_vm_set_global(&script_runtime, "month", (float)clock.month);
    mw_script_vm_set_global(&script_runtime, "year", (float)clock.year);
    if (clock.has_days_passed)
        mw_script_vm_set_global(&script_runtime, "dayspassed", clock.days_passed);
}

static int advance_world_clock_hours(float hours)
{
    float hour, day_value, month_value, year_value, days_passed_value;
    mw_world_clock clock;
    if (!script_vm_ready
        || mw_script_vm_get_global(&script_runtime, "hour", &hour) != MW_SCRIPT_VM_OK
        || mw_script_vm_get_global(&script_runtime, "day", &day_value) != MW_SCRIPT_VM_OK
        || mw_script_vm_get_global(&script_runtime, "month", &month_value) != MW_SCRIPT_VM_OK
        || mw_script_vm_get_global(&script_runtime, "year", &year_value) != MW_SCRIPT_VM_OK
        || !isfinite(hour) || !isfinite(day_value) || !isfinite(month_value)
        || !isfinite(year_value) || hour > 876000.0f || day_value < -1000000.0f
        || day_value > 365000.0f || month_value < -1200.0f || month_value > 1200.0f
        || year_value < -1000000.0f || year_value > 1000000.0f)
        return 0;
    clock.hour = hour;
    clock.day = (int32_t)day_value;
    clock.month = (int32_t)month_value;
    clock.year = (int32_t)year_value;
    clock.days_passed = 0.0f;
    clock.has_days_passed = mw_script_vm_get_global(
        &script_runtime, "dayspassed", &days_passed_value) == MW_SCRIPT_VM_OK
        && isfinite(days_passed_value);
    if (clock.has_days_passed)
        clock.days_passed = days_passed_value;
    if (!mw_world_clock_advance(&clock, hours * 3600.0f))
        return 0;
    mw_script_vm_set_global(&script_runtime, "hour", clock.hour);
    mw_script_vm_set_global(&script_runtime, "day", (float)clock.day);
    mw_script_vm_set_global(&script_runtime, "month", (float)clock.month);
    mw_script_vm_set_global(&script_runtime, "year", (float)clock.year);
    if (clock.has_days_passed)
        mw_script_vm_set_global(&script_runtime, "dayspassed", clock.days_passed);
    mwpsp_room_demo_advance_game_hours(hours);
    return 1;
}

static int rest_player_one_hour(int is_exterior)
{
    if (!player_stats_ready || !player_data_ready || !is_exterior) {
        snprintf(save_menu_message, sizeof(save_menu_message),
                 "You can only rest outdoors right now.");
        return 0;
    }
    if (!advance_world_clock_hours(1.0f)
        || !mw_player_stats_rest(&player_stats, &player_data, 1.0f,
                                 player_normalized_encumbrance())) {
        snprintf(save_menu_message, sizeof(save_menu_message),
                 "Rest could not be completed.");
        return 0;
    }
    if (mw_player_stats_can_level_up(&player_stats, &player_data)) {
        levelup_open = 1;
        levelup_attribute_cursor = 0;
        levelup_attribute_choice_count = 0;
        save_menu_message[0] = '\0';
        save_menu_open = 0;
    } else {
        snprintf(save_menu_message, sizeof(save_menu_message),
                 "Rested one hour.");
    }
    return 1;
}

static int wait_player_hours(int hours)
{
    char hour_text[32];
    if (hours < 1 || hours > 24)
        return 0;
    if (!player_stats_ready || !player_data_ready
        || !advance_world_clock_hours((float)hours)) {
        snprintf(save_menu_message, sizeof(save_menu_message),
                 "Wait could not be completed.");
        return 0;
    }
    snprintf(hour_text, sizeof(hour_text), "%d hour%s", hours,
             hours == 1 ? "" : "s");
    snprintf(save_menu_message, sizeof(save_menu_message),
             "Waited %s.", hour_text);
    return 1;
}

static void advance_player_fatigue(void)
{
    if (!player_stats_ready || script_message_active || dialogue_active
        || journal_open || inventory_open || container_open || save_menu_open
        || magic_menu_open || character_creation_open || levelup_open) {
        player_fatigue_fraction = 0.0f;
        return;
    }
    mw_player_stats_restore_fatigue(&player_stats, script_frame_seconds,
        player_data.fatigue_return_base, player_data.fatigue_return_mult,
        &player_fatigue_fraction);
}

static int script_native_function(void *userdata, const char *reference,
                                  const char *function,
                                  const mw_script_value *arguments,
                                  uint32_t argument_count,
                                  mw_script_value *result)
{
    mw_script_vm *vm = (mw_script_vm *)userdata;
    if (script_name_equal(function, "getpccrimelevel")) {
        if (argument_count != 0)
            return 0;
        result->number = (float)player_stats.bounty;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "setpccrimelevel")
        || script_name_equal(function, "modpccrimelevel")) {
        int64_t amount;
        int64_t bounty;
        if (argument_count != 1 || arguments[0].is_string
            || !isfinite(arguments[0].number))
            return 0;
        if (arguments[0].number > 100000000.0f)
            amount = 100000000;
        else if (arguments[0].number < -100000000.0f)
            amount = -100000000;
        else
            amount = (int64_t)arguments[0].number;
        if (script_name_equal(function, "setpccrimelevel"))
            bounty = amount;
        else
            bounty = (int64_t)player_stats.bounty + amount;
        /* Keep the same non-negative bounty invariant used by MW3DS's
           ModPCCrimeLevel and by SAV1 validation. */
        if (bounty < 0)
            bounty = 0;
        if (bounty > 100000000)
            bounty = 100000000;
        player_stats.bounty = (int32_t)bounty;
        return 1;
    }
    if (script_name_equal(function, "getdisabled")) {
        if (argument_count != 0)
            return 0;
        {
            int disabled = 0;
            mwpsp_room_demo_actor_get_disabled(reference, &disabled);
            result->number = disabled ? 1.0f : 0.0f;
        }
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "onactivate")) {
        if (argument_count != 0) return 0;
        result->number = script_activated_actor[0] != '\0'
            && script_name_equal(reference, script_activated_actor) ? 1.0f : 0.0f;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "messagebox")) {
        if (argument_count == 0 || !arguments[0].is_string)
            return 0;
        open_script_message(arguments, argument_count);
        return 1;
    }
    if (script_name_equal(function, "getbuttonpressed")) {
        if (argument_count != 0)
            return 0;
        result->number = script_message_result_ready
            ? (float)script_message_result : -1.0f;
        result->is_string = 0;
        if (script_message_result_ready) {
            script_message_result_ready = 0;
            script_message_active = 0;
        }
        return 1;
    }
    if (script_name_equal(function, "saydone")) {
        if (argument_count != 0)
            return 0;
        result->number = script_speech_frames == 0 ? 1.0f : 0.0f;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "say")) {
        interaction_actor *actor = find_interaction_actor(reference);
        uint32_t text_argument;
        if (argument_count == 0)
            return 0;
        text_argument = argument_count - 1;
        if (!arguments[text_argument].is_string)
            return 0;
        if (actor != NULL) {
            snprintf(script_speech_text, sizeof(script_speech_text),
                     "%.48s: %.196s", actor->name,
                     arguments[text_argument].text);
            script_speech_frames = 360;
        }
        return 1;
    }
    if (script_name_equal(function, "aitravel")) {
        float destination[3];
        if (argument_count != 3 || reference[0] == '\0') return 0;
        for (uint32_t i = 0; i < 3; ++i) {
            if (arguments[i].is_string || !isfinite(arguments[i].number)) return 0;
            destination[i] = arguments[i].number;
        }
        return mwpsp_room_demo_actor_travel(reference, destination);
    }
    if (script_name_equal(function, "aiwander")) {
        int time_of_day;
        if (reference[0] == '\0' || argument_count < 3 || argument_count > 13)
            return 0;
        for (uint32_t i = 0; i < argument_count; ++i)
            if (arguments[i].is_string || !isfinite(arguments[i].number))
                return 0;
        if (arguments[2].number < 0.0f || arguments[2].number > 23.0f)
            return 0;
        for (uint32_t i = 3; i < argument_count; ++i)
            if (arguments[i].number < 0.0f || arguments[i].number > 100.0f)
                return 0;
        time_of_day = (int)arguments[2].number;
        return mwpsp_room_demo_actor_wander(reference, arguments[0].number,
                                           arguments[1].number, time_of_day);
    }
    if (script_name_equal(function, "sethello")
        || script_name_equal(function, "setfight")) {
        interaction_actor *actor = find_interaction_actor(reference);
        int32_t setting;
        if (argument_count != 1 || arguments[0].is_string
            || !isfinite(arguments[0].number))
            return 0;
        if (arguments[0].number <= 0.0f)
            setting = 0;
        else if (arguments[0].number >= 100.0f)
            setting = 100;
        else
            setting = (int32_t)arguments[0].number;
        if (actor != NULL) {
            if (script_name_equal(function, "sethello")) actor->hello = setting;
            else actor->fight = setting;
        }
        return 1;
    }
    if (script_name_equal(function, "activate"))
        return 1;
    if (script_name_equal(function, "startcombat")) {
        interaction_actor *actor = find_interaction_actor(reference);
        if (actor == NULL || argument_count != 1 || !arguments[0].is_string)
            return 0;
        if (script_name_equal(arguments[0].text, "player")) {
            actor->hostile = 1;
            actor->aggressor = 1;
        }
        return 1;
    }
    if (script_name_equal(function, "stopcombat")) {
        interaction_actor *actor = find_interaction_actor(reference);
        if (actor != NULL) {
            actor->hostile = 0;
            actor->aggressor = 0;
        }
        return 1;
    }
    if (script_name_equal(function, "gethealth")
        && reference[0] != '\0' && !script_name_equal(reference, "player")) {
        interaction_actor *actor = find_interaction_actor(reference);
        if (argument_count != 0 || actor == NULL)
            return 0;
        result->number = (float)actor->health;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "getlevel")
        || script_name_equal(function, "getfight")
        || script_name_equal(function, "gethello")
        || script_name_equal(function, "getalarm")
        || script_name_equal(function, "getflee")) {
        interaction_actor *actor = find_interaction_actor(reference);
        if (argument_count != 0)
            return 0;
        if (actor != NULL) {
            static const char *attributes[8] = {
                "getstrength", "getintelligence", "getwillpower", "getagility",
                "getspeed", "getendurance", "getpersonality", "getluck"
            };
            uint32_t attribute_index;
            if (script_name_equal(function, "getlevel"))
                result->number = (float)actor->level;
            else if (script_name_equal(function, "getfight"))
                result->number = (float)actor->fight;
            else if (script_name_equal(function, "gethello"))
                result->number = (float)actor->hello;
            else if (script_name_equal(function, "getalarm"))
                result->number = (float)actor->alarm;
            else if (script_name_equal(function, "getflee"))
                result->number = (float)actor->flee;
            else {
                for (attribute_index = 0; attribute_index < 8; ++attribute_index) {
                    if (script_name_equal(function, attributes[attribute_index]))
                        break;
                }
                if (attribute_index == 8)
                    return 0;
                result->number = (float)actor->attributes[attribute_index];
            }
            result->is_string = 0;
            return 1;
        }
    }
    if (script_name_equal(function, "positioncell")) {
        float position[3];
        if (argument_count != 5 || arguments[0].is_string
            || arguments[1].is_string || arguments[2].is_string
            || arguments[3].is_string || !arguments[4].is_string
            || (!script_name_equal(reference, "player") && reference[0] != '\0')
            || arguments[4].text[0] == '\0')
            return 0;
        position[0] = arguments[0].number;
        position[1] = arguments[1].number;
        position[2] = arguments[2].number;
        if (!isfinite(position[0]) || !isfinite(position[1])
            || !isfinite(position[2]) || !isfinite(arguments[3].number))
            return 0;
        return script_position_cell(position, arguments[3].number,
                                    arguments[4].text);
    }
    if (script_name_equal(function, "disable")
        || script_name_equal(function, "enable")) {
        const char *target_reference = reference;
        if (argument_count == 1 && arguments[0].is_string)
            target_reference = arguments[0].text;
        else if (argument_count != 0)
            return 0;
        mwpsp_room_demo_actor_set_disabled(target_reference,
            script_name_equal(function, "disable"));
        return 1;
    }
    if (script_name_equal(function, "disableplayercontrols")
        || script_name_equal(function, "enableplayercontrols")) {
        if (argument_count != 0)
            return 0;
        player_controls_disabled = !skip_unimplemented_intro
            && script_name_equal(function, "disableplayercontrols");
        return 1;
    }
    if (script_name_equal(function, "disableplayerjumping")
        || script_name_equal(function, "enableplayerjumping")) {
        if (argument_count != 0)
            return 0;
        player_jumping_disabled =
            script_name_equal(function, "disableplayerjumping");
        return 1;
    }
    if (script_name_equal(function, "disableplayerviewswitch")
        || script_name_equal(function, "enableplayerviewswitch")
        || script_name_equal(function, "disablevanitymode")
        || script_name_equal(function, "enablevanitymode")
        || script_name_equal(function, "disableplayerfighting")
        || script_name_equal(function, "enableplayerfighting")
        || script_name_equal(function, "disableplayermagic")
        || script_name_equal(function, "enableplayermagic")
        || script_name_equal(function, "enablestatsmenu")
        || script_name_equal(function, "enableinventorymenu")
        || script_name_equal(function, "enablemagicmenu")
        || script_name_equal(function, "enablemapmenu")
        || script_name_equal(function, "wakeupPC")) {
        if (argument_count != 0)
            return 0;
        return 1;
    }
    if (script_name_equal(function, "changeweather")) {
        if (argument_count != 2 || !arguments[0].is_string
            || arguments[1].is_string || !isfinite(arguments[1].number))
            return 0;
        return 1;
    }
    if (script_name_equal(function, "getspell")) {
        if (argument_count != 1 || !arguments[0].is_string)
            return 0;
        result->number = player_has_spell(arguments[0].text) ? 1.0f : 0.0f;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "addspell")
        || script_name_equal(function, "removespell")) {
        if (argument_count != 1 || !arguments[0].is_string
            || (reference[0] != '\0' && !script_name_equal(reference, "player")))
            return 0;
        return script_name_equal(function, "addspell")
            ? player_learn_spell(arguments[0].text)
            : player_forget_spell(arguments[0].text);
    }
    if (script_name_equal(function, "getpcsleep")) {
        if (argument_count != 0)
            return 0;
        result->number = 0.0f;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "getdistance")) {
        float player_position[3];
        interaction_actor *source_actor = NULL;
        interaction_actor *target_actor = NULL;
        int source_is_player = reference[0] == '\0'
            || script_name_equal(reference, "player");
        if (argument_count != 1 || !arguments[0].is_string)
            return 0;
        mwpsp_room_demo_get_position(player_position, NULL);
        if (!source_is_player)
            source_actor = find_interaction_actor(reference);
        if (source_actor != NULL)
            mwpsp_room_demo_actor_get_position(source_actor->id,
                                               source_actor->reference.position);
        if (script_name_equal(arguments[0].text, "player")) {
            if (source_is_player) {
                result->number = 0.0f;
            } else if (source_actor == NULL) {
                result->number = 100000.0f;
            } else {
                result->number = script_distance_between(
                    source_actor->reference.position, player_position);
            }
        } else {
            target_actor = find_interaction_actor(arguments[0].text);
            if (target_actor != NULL)
                mwpsp_room_demo_actor_get_position(target_actor->id,
                                                   target_actor->reference.position);
            if (source_is_player) {
                if (target_actor == NULL) {
                    result->number = 100000.0f;
                } else {
                    result->number = script_distance_between(
                        player_position, target_actor->reference.position);
                }
            } else if (target_actor == NULL) {
                result->number = 100000.0f;
            } else {
                result->number = script_distance_between(
                    source_actor->reference.position,
                    target_actor->reference.position);
            }
        }
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "getpccell")) {
        if (argument_count != 1 || !arguments[0].is_string
            || script_current_cell == NULL)
            return 0;
        result->number = script_name_equal(arguments[0].text,
                                           script_current_cell) ? 1.0f : 0.0f;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "menumode")) {
        result->number = dialogue_active || journal_open || inventory_open
            || container_open
            || save_menu_open || character_creation_open || script_message_active
            || levelup_open
            ? 1.0f : 0.0f;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "getsecondspassed")) {
        if (argument_count != 0)
            return 0;
        result->number = script_frame_seconds;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "getcurrenttime")) {
        if (argument_count != 0 || vm == NULL
            || mw_script_vm_get_global(vm, "hour", &result->number)
                != MW_SCRIPT_VM_OK)
            return 0;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "scriptrunning")) {
        if (argument_count != 1 || !arguments[0].is_string || vm == NULL)
            return 0;
        result->number = (float)mw_script_vm_is_running(vm, arguments[0].text);
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "random")) {
        int range;
        float bound = 100.0f;
        if (argument_count > 1 ||
            (argument_count == 1 && arguments[0].is_string))
            return 0;
        if (argument_count == 1)
            bound = arguments[0].number;
        if (!isfinite(bound))
            return 0;
        if (bound < 1.0f) bound = 1.0f;
        if (bound > 2147483520.0f) bound = 2147483520.0f;
        range = (int)bound;
        result->number = (float)(rand() % range);
        result->is_string = 0;
        return 1;
    }
    if (player_stats_ready
        && (script_name_equal(reference, "player")
            || (reference[0] == '\0' && !dialogue_result_running))) {
        uint32_t i;
        if (argument_count == 0) {
            if (script_name_equal(function, "gethealth"))
                result->number = (float)player_stats.health;
            else if (script_name_equal(function, "getmagicka"))
                result->number = (float)player_stats.magicka;
            else if (script_name_equal(function, "getfatigue"))
                result->number = (float)player_stats.fatigue;
            else if (script_name_equal(function, "getlevel"))
                result->number = (float)player_stats.level;
            else if (script_name_equal(function, "getpchealthpercent"))
                result->number = player_stats.health_max > 0
                    ? 100.0f * player_stats.health / player_stats.health_max : 0.0f;
            else if (script_name_equal(function, "getpcmagickapercent"))
                result->number = player_stats.magicka_max > 0
                    ? 100.0f * player_stats.magicka / player_stats.magicka_max : 0.0f;
            else if (script_name_equal(function, "getpcfatiguepercent"))
                result->number = player_stats.fatigue_max > 0
                    ? 100.0f * player_stats.fatigue / player_stats.fatigue_max : 0.0f;
            else {
                for (i = 0; i < MW_PLAYER_ATTRIBUTE_COUNT; ++i) {
                    static const char *attributes[MW_PLAYER_ATTRIBUTE_COUNT] = {
                        "getstrength", "getintelligence", "getwillpower", "getagility",
                        "getspeed", "getendurance", "getpersonality", "getluck"
                    };
                    if (script_name_equal(function, attributes[i])) {
                        result->number = (float)player_stats.attributes[i];
                        break;
                    }
                }
                if (i == MW_PLAYER_ATTRIBUTE_COUNT) {
                    for (i = 0; i < MW_PLAYER_SKILL_COUNT; ++i) {
                        char skill_function[MW_PLY1_STRING_CAPACITY + 4];
                        size_t position = 3;
                        const unsigned char *ch =
                            (const unsigned char *)player_skill_names[i];
                        memcpy(skill_function, "get", 3);
                        while (*ch && position + 1 < sizeof(skill_function)) {
                            if (isalnum(*ch))
                                skill_function[position++] = (char)tolower(*ch);
                            ++ch;
                        }
                        skill_function[position] = '\0';
                        if (player_skill_names[i][0]
                            && script_name_equal(function, skill_function)) {
                            result->number = (float)player_stats.skills[i];
                            break;
                        }
                    }
                    if (i == MW_PLAYER_SKILL_COUNT)
                        return 0;
                }
            }
            result->is_string = 0;
            return 1;
        }
        if (argument_count == 1 && arguments[0].is_string) {
            int index;
            if (script_name_equal(function, "getattribute")) {
                index = player_attribute_index(arguments[0].text);
                if (index < 0) return 0;
                result->number = (float)player_stats.attributes[index];
            } else if (script_name_equal(function, "getskill")) {
                index = player_skill_index(arguments[0].text);
                if (index < 0) return 0;
                result->number = (float)player_stats.skills[index];
            } else if (script_name_equal(function, "getrace")) {
                mw_ply1_race race;
                char race_id[MW_PLY1_STRING_CAPACITY];
                if (mw_ply1_read_race(&player_data, player_stats.race_index, &race) != MW_PLY1_OK
                    || mw_ply1_read_string(&player_data, race.id_offset,
                        race_id, sizeof(race_id)) < MW_PLY1_OK)
                    return 0;
                result->number = script_name_equal(race_id, arguments[0].text) ? 1.0f : 0.0f;
            } else if (script_name_equal(function, "getclass")) {
                mw_ply1_class class_data;
                char class_id[MW_PLY1_STRING_CAPACITY];
                if (mw_ply1_read_class(&player_data, player_stats.class_index, &class_data) != MW_PLY1_OK
                    || mw_ply1_read_string(&player_data, class_data.id_offset,
                        class_id, sizeof(class_id)) < MW_PLY1_OK)
                    return 0;
                result->number = script_name_equal(class_id, arguments[0].text) ? 1.0f : 0.0f;
            } else {
                return 0;
            }
            result->is_string = 0;
            return 1;
        }
    }
    if (script_name_equal(function, "getjournalindex")) {
        if (argument_count != 1 || !arguments[0].is_string)
            return 0;
        result->number = (float)journal_get_index(arguments[0].text);
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "setjournalindex")) {
        float stage;
        if (argument_count != 2 || !arguments[0].is_string
            || arguments[1].is_string || !isfinite(arguments[1].number))
            return 0;
        stage = arguments[1].number;
        if (stage < -2147483648.0f) stage = -2147483648.0f;
        if (stage > 2147483520.0f) stage = 2147483520.0f;
        return journal_set_index(arguments[0].text, (int32_t)stage);
    }
    if (script_name_equal(function, "journal")) {
        float stage;
        if (argument_count != 2 || !arguments[0].is_string
            || arguments[1].is_string || !isfinite(arguments[1].number))
            return 0;
        stage = arguments[1].number;
        if (stage < -2147483648.0f) stage = -2147483648.0f;
        if (stage > 2147483520.0f) stage = 2147483520.0f;
        journal_add_entry(arguments[0].text, (int32_t)stage);
        return 1;
    }
    if (script_name_equal(function, "getitemcount")) {
        char canonical_id[MW_INVENTORY_ID_CAPACITY];
        char lookup_id[MW_INVENTORY_ID_CAPACITY];
        char item_name[MW_ITM1_STRING_CAPACITY];
        enum mw_itm1_result item_result = MW_ITM1_NOT_FOUND;
        if (argument_count < 1 || argument_count > 2 || !arguments[0].is_string
            || (argument_count == 2
                && (!arguments[1].is_string || !script_name_equal(arguments[1].text, "player")))
            || (reference[0] != '\0' && !script_name_equal(reference, "player")))
            return 0;
        normalize_gold_item_id(arguments[0].text, lookup_id, sizeof(lookup_id));
        if (item_catalog_ready)
            item_result = mw_itm1_find(&item_catalog, lookup_id,
                                       canonical_id, sizeof(canonical_id),
                                       item_name, sizeof(item_name), NULL);
        if (item_result == MW_ITM1_OK || item_result == MW_ITM1_TRUNCATED)
            result->number = (float)mw_inventory_count(&player_inventory, canonical_id);
        else
            result->number = 0.0f;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "getdisposition")) {
        interaction_actor *actor = NULL;
        if (argument_count != 0)
            return 0;
        if (reference[0] != '\0' && !script_name_equal(reference, "player"))
            actor = find_interaction_actor(reference);
        else if (dialogue_result_running)
            actor = conversation_actor;
        result->number = actor != NULL && !actor->creature
            ? (float)actor->disposition : 0.0f;
        result->is_string = 0;
        return 1;
    }
    if (script_name_equal(function, "additem")
        || script_name_equal(function, "removeitem")) {
        char canonical_id[MW_INVENTORY_ID_CAPACITY];
        char lookup_id[MW_INVENTORY_ID_CAPACITY];
        char item_name[MW_ITM1_STRING_CAPACITY];
        enum mw_itm1_result item_result;
        float item_weight = 0.0f;
        int32_t count;
        if (argument_count < 1 || argument_count > 2 || !arguments[0].is_string
            || (reference[0] != '\0' && !script_name_equal(reference, "player")))
            return 0;
        count = script_item_count(arguments, argument_count, 1);
        if (count <= 0 || !item_catalog_ready)
            return 1;
        normalize_gold_item_id(arguments[0].text, lookup_id, sizeof(lookup_id));
        item_result = mw_itm1_find(&item_catalog, lookup_id,
                                   canonical_id, sizeof(canonical_id),
                                   item_name, sizeof(item_name), &item_weight);
        if (item_result != MW_ITM1_OK && item_result != MW_ITM1_TRUNCATED)
            return 1;
        if (script_name_equal(function, "additem")) {
            if (mw_inventory_add(&player_inventory, canonical_id, count))
                player_inventory_weight += item_weight * (float)count;
        } else {
            uint32_t armor_type;
            int32_t removed = mw_inventory_remove(&player_inventory, canonical_id, count);
            player_inventory_weight -= item_weight * (float)removed;
            if (player_inventory_weight < 0.0f)
                player_inventory_weight = 0.0f;
            if (mw_inventory_count(&player_inventory, canonical_id) <= 0
                && script_name_equal(player_equipped_weapon, canonical_id))
                player_equipped_weapon[0] = '\0';
            if (mw_inventory_count(&player_inventory, canonical_id) <= 0)
                for (armor_type = 0; armor_type < MW_ARMOR_TYPE_COUNT; ++armor_type)
                    if (script_name_equal(player_equipped_armor[armor_type], canonical_id))
                        player_equipped_armor[armor_type][0] = '\0';
        }
        return 1;
    }
    if (script_name_equal(function, "addtopic")) {
        if (argument_count != 1 || !arguments[0].is_string)
            return 0;
        return remember_known_topic(arguments[0].text);
    }
    if (script_name_equal(function, "goodbye")) {
        if (argument_count != 0 || !dialogue_result_running)
            return 0;
        conversation_goodbye = 1;
        return 1;
    }
    if (script_name_equal(function, "choice")) {
        uint32_t i;
        if (argument_count == 0)
            return 0;
        for (i = 0; i < argument_count; i += 2) {
            float value = 1.0f;
            int32_t choice_value;
            dialogue_choice *choice;
            if (!arguments[i].is_string)
                return 0;
            if (i + 1 < argument_count) {
                if (arguments[i + 1].is_string || !isfinite(arguments[i + 1].number))
                    return 0;
                value = arguments[i + 1].number;
            }
            if (value < -2147483648.0f) value = -2147483648.0f;
            if (value > 2147483520.0f) value = 2147483520.0f;
            choice_value = (int32_t)value;
            if (conversation_choice_count >= DIALOGUE_CHOICE_LIMIT)
                continue;
            choice = &conversation_choices[conversation_choice_count++];
            snprintf(choice->text, sizeof(choice->text), "%s", arguments[i].text);
            choice->value = choice_value;
        }
        conversation_choice_selected = 0;
        return 1;
    }
    if (script_name_equal(function, "moddisposition")) {
        int32_t disposition;
        float delta;
        if (argument_count != 1 || arguments[0].is_string
            || !dialogue_result_running || conversation_actor == NULL
            || conversation_actor->creature
            || !isfinite(arguments[0].number))
            return 0;
        delta = arguments[0].number;
        if (delta < -100.0f) delta = -100.0f;
        if (delta > 100.0f) delta = 100.0f;
        disposition = conversation_actor->disposition + (int32_t)delta;
        if (disposition < 0) disposition = 0;
        if (disposition > 100) disposition = 100;
        conversation_actor->disposition = disposition;
        return 1;
    }
    return 0;
}

static void load_dialogue_data(void)
{
    mw_dlg1_close(&dialogue_data);
    dialogue_result = mw_dlg1_open(&dialogue_data, DIALOGUE_PATH);
}

static void load_script_data(void)
{
    enum mw_script_vm_result vm_result;
    mw_script_vm_shutdown(&script_runtime);
    script_vm_ready = 0;
    mw_mws1_close(&script_data);
    script_result = mw_mws1_open(&script_data, SCRIPTS_PATH);
    if (script_result != MW_MWS1_OK)
        return;
    script_image_result = mw_mws1_load_image(&script_data);
    vm_result = mw_script_vm_init(&script_runtime, &script_data,
                                  script_native_function, &script_runtime);
    if (vm_result != MW_SCRIPT_VM_OK) {
        script_vm_result = vm_result;
        return;
    }
    vm_result = mw_script_vm_start(&script_runtime, "Main");
    script_vm_result = vm_result;
    script_vm_ready = vm_result == MW_SCRIPT_VM_OK;
}

static void bind_save_state(void)
{
    save_state.quests = journal_quests;
    save_state.quest_count = &journal_quest_count;
    save_state.journal_entries = journal_entries;
    save_state.journal_entry_count = &journal_entry_count;
    save_state.known_topics = known_topics;
    save_state.known_topic_count = &known_topic_count;
    save_state.talked_actors = talked_actor_ids;
    save_state.talked_actor_count = &talked_actor_count;
    save_state.script_globals = script_vm_ready ? script_runtime.globals : NULL;
    save_state.script_global_count = script_vm_ready ? script_data.global_count : 0;
    save_state.script_global_capacity = script_vm_ready ? script_data.global_count : 0;
    save_state.script_instances = save_script_instances;
    save_state.script_instance_count = &save_script_instance_count;
    save_state.script_instance_capacity = MW_SAV1_SCRIPT_INSTANCE_LIMIT;
    save_state.actors = save_actor_states;
    save_state.actor_count = &save_actor_state_count;
    save_state.actor_capacity = MW_SAV1_ACTOR_LIMIT;
    save_state.containers = save_container_states;
    save_state.container_count = &save_container_state_count;
    save_state.container_capacity = MW_SAV1_CONTAINER_LIMIT;
    save_state.reference_states = save_reference_states;
    save_state.reference_state_count = &save_reference_state_count;
    save_state.reference_state_capacity = MW_SAV1_REFERENCE_STATE_LIMIT;
    snprintf(save_state.birthsign, sizeof(save_state.birthsign), "%s",
             player_birthsign_id);
    save_state.learned_spells = learned_spell_ids;
    save_state.learned_spell_count = &learned_spell_count;
    save_state.learned_spell_capacity = PLAYER_SPELL_LIMIT;
    snprintf(save_state.equipped_weapon, sizeof(save_state.equipped_weapon),
             "%s", player_equipped_weapon);
    memcpy(save_state.equipped_armor, player_equipped_armor,
           sizeof(save_state.equipped_armor));
}

static int capture_actor_states(void)
{
    unsigned int i;
    unsigned int count = mwpsp_room_demo_actor_count();
    if (count > MW_SAV1_ACTOR_LIMIT
        || save_actor_state_count > MW_SAV1_ACTOR_LIMIT)
        return 0;
    for (i = 0; i < count; ++i) {
        mw_sav1_actor_state *saved;
        mwpsp_actor_save_state runtime;
        if (!mwpsp_room_demo_actor_state(i, &runtime))
            return 0;
        saved = mw_sav1_actor_state_get_or_add(save_actor_states,
            &save_actor_state_count, MW_SAV1_ACTOR_LIMIT,
            runtime.content_file_index, runtime.reference_number, runtime.id);
        if (saved == NULL)
            return 0;
        saved->reference_number = runtime.reference_number;
        saved->content_file_index = runtime.content_file_index;
        snprintf(saved->id, sizeof(saved->id), "%s", runtime.id);
        memcpy(saved->position, runtime.position, sizeof(saved->position));
        memcpy(saved->rotation, runtime.rotation, sizeof(saved->rotation));
        memcpy(saved->travel_target, runtime.travel_target, sizeof(saved->travel_target));
        saved->traveling = runtime.traveling;
        saved->disabled = runtime.disabled;
        saved->wandering = runtime.wandering;
        saved->wander_command_valid = runtime.wander_command_valid;
        saved->wander_target_active = runtime.wander_target_active;
        saved->wander_indefinite = runtime.wander_indefinite;
        saved->wander_time = runtime.wander_time;
        memcpy(saved->wander_origin, runtime.wander_origin, sizeof(saved->wander_origin));
        memcpy(saved->wander_target, runtime.wander_target, sizeof(saved->wander_target));
        saved->wander_radius = runtime.wander_radius;
        saved->wander_duration = runtime.wander_duration;
        saved->wander_duration_remaining = runtime.wander_duration_remaining;
        saved->wander_wait = runtime.wander_wait;
        {
            uint32_t actor_index;
            for (actor_index = 0; actor_index < interaction_actor_count;
                 ++actor_index) {
                const interaction_actor *actor = &interaction_actors[actor_index];
                if (actor->reference.reference_number == runtime.reference_number
                    && actor->reference.content_file_index
                        == runtime.content_file_index
                    && script_name_equal(actor->id, runtime.id)) {
                    saved->has_social_state = 1;
                    saved->disposition = actor->disposition;
                    saved->fight = actor->fight;
                    saved->hello = actor->hello;
                    saved->health = actor->health;
                    saved->health_max = actor->health_max;
                    saved->fatigue = actor->fatigue;
                    saved->fatigue_max = actor->fatigue_max;
                    saved->hostile = actor->hostile;
                    saved->aggressor = actor->aggressor;
                    saved->pursuing_player = actor->pursuing_player;
                    saved->ammunition_remaining = actor->ammunition_remaining;
                    break;
                }
            }
        }
    }
    return 1;
}

static void restore_actor_states(void)
{
    uint32_t i;
    for (i = 0; i < save_actor_state_count; ++i) {
        const mw_sav1_actor_state *saved = &save_actor_states[i];
        mwpsp_actor_save_state runtime;
        memset(&runtime, 0, sizeof(runtime));
        runtime.reference_number = saved->reference_number;
        runtime.content_file_index = saved->content_file_index;
        snprintf(runtime.id, sizeof(runtime.id), "%s", saved->id);
        memcpy(runtime.position, saved->position, sizeof(runtime.position));
        memcpy(runtime.rotation, saved->rotation, sizeof(runtime.rotation));
        memcpy(runtime.travel_target, saved->travel_target, sizeof(runtime.travel_target));
        runtime.traveling = saved->traveling;
        runtime.disabled = saved->disabled;
        runtime.wandering = saved->wandering;
        runtime.wander_command_valid = saved->wander_command_valid;
        runtime.wander_target_active = saved->wander_target_active;
        runtime.wander_indefinite = saved->wander_indefinite;
        runtime.wander_time = saved->wander_time;
        memcpy(runtime.wander_origin, saved->wander_origin, sizeof(runtime.wander_origin));
        memcpy(runtime.wander_target, saved->wander_target, sizeof(runtime.wander_target));
        runtime.wander_radius = saved->wander_radius;
        runtime.wander_duration = saved->wander_duration;
        runtime.wander_duration_remaining = saved->wander_duration_remaining;
        runtime.wander_wait = saved->wander_wait;
        mwpsp_room_demo_actor_restore(&runtime);
    }
}

static uint32_t reference_saved_flags(uint32_t content_file_index,
                                      uint32_t reference_number)
{
    uint32_t i;
    for (i = 0; i < save_reference_state_count; ++i)
        if (save_reference_states[i].content_file_index == content_file_index
            && save_reference_states[i].reference_number == reference_number)
            return save_reference_states[i].flags;
    return 0;
}

static int capture_container_states(void)
{
    uint32_t i;
    save_container_state_count = 0;
    for (i = 0; i < MW_CONTAINER_CACHE_CAPACITY; ++i) {
        const mw_container_cache_entry *cache = &container_cache_store.entries[i];
        mw_sav1_container_state *saved;
        if (!cache->valid || !cache->changed)
            continue;
        if (save_container_state_count >= MW_SAV1_CONTAINER_LIMIT)
            return 0;
        saved = &save_container_states[save_container_state_count++];
        memset(saved, 0, sizeof(*saved));
        saved->content_file_index = cache->content_file_index;
        saved->reference_number = cache->reference_number;
        snprintf(saved->cell, sizeof(saved->cell), "%s", cache->cell);
        snprintf(saved->id, sizeof(saved->id), "%s", cache->id);
        saved->inventory = cache->inventory;
    }
    return 1;
}

static void restore_container_states(void)
{
    uint32_t i;
    int evicted_changed = 0;
    mw_container_cache_reset(&container_cache_store);
    for (i = 0; i < save_container_state_count; ++i) {
        const mw_sav1_container_state *saved = &save_container_states[i];
        mw_container_cache_entry *cache = mw_container_cache_acquire_reference(
            &container_cache_store, saved->content_file_index,
            saved->reference_number, saved->cell,
            saved->id, &evicted_changed);
        if (cache == NULL)
            continue;
        cache->inventory = saved->inventory;
        cache->changed = 1;
    }
}

static int capture_script_instances(void)
{
    uint32_t i;
    save_script_instance_count = 0;
    if (!script_vm_ready)
        return 1;
    if (script_runtime.instance_count > MW_SAV1_SCRIPT_INSTANCE_LIMIT)
        return 0;
    for (i = 0; i < script_runtime.instance_count; ++i) {
        const mw_script_instance *runtime = &script_runtime.instances[i];
        mw_mws1_script script;
        mw_sav1_script_instance *saved = &save_script_instances[i];
        if (runtime->local_count > MW_SAV1_SCRIPT_LOCAL_LIMIT
            || mw_mws1_read_script(&script_data, runtime->script_index, &script) != MW_MWS1_OK
            || mw_mws1_read_string(&script_data, script.name_offset,
                                   saved->name, sizeof(saved->name)) < MW_MWS1_OK)
            return 0;
        if (snprintf(saved->instance_name, sizeof(saved->instance_name), "%s",
                     runtime->instance_name) < 0
            || saved->instance_name[0] == '\0')
            return 0;
        saved->local_count = runtime->local_count;
        saved->active = runtime->active != 0;
        memcpy(saved->locals, runtime->locals,
               runtime->local_count * sizeof(runtime->locals[0]));
    }
    save_script_instance_count = script_runtime.instance_count;
    return 1;
}

static void restore_script_instances(void)
{
    uint32_t i;
    if (!script_vm_ready)
        return;
    mw_script_vm_reset_instances(&script_runtime);
    if (save_script_instance_count == 0) {
        mw_script_vm_start(&script_runtime, "Main");
        return;
    }
    for (i = 0; i < save_script_instance_count; ++i) {
        const mw_sav1_script_instance *saved = &save_script_instances[i];
        if (mw_script_vm_restore_named_instance(&script_runtime, saved->name,
                saved->instance_name, saved->locals, saved->local_count,
                saved->active)
            != MW_SCRIPT_VM_OK) {
            mw_script_vm_reset_instances(&script_runtime);
            mw_script_vm_start(&script_runtime, "Main");
            script_vm_result = MW_SCRIPT_VM_UNSUPPORTED;
            return;
        }
    }
}

static void capture_save_state(const char *current_cell,
                               const char *current_mesh_path,
                               int current_is_exterior,
                               int current_grid_x, int current_grid_y)
{
    snprintf(save_state.cell_name, sizeof(save_state.cell_name), "%s", current_cell);
    snprintf(save_state.mesh_path, sizeof(save_state.mesh_path), "%s", current_mesh_path);
    save_state.is_exterior = current_is_exterior != 0;
    save_state.grid_x = current_grid_x;
    save_state.grid_y = current_grid_y;
    mwpsp_room_demo_get_position(save_state.position, &save_state.yaw);
    save_state.player = player_stats;
    save_state.inventory = player_inventory;
}

static int save_state_location_valid(const mw_sav1_state *candidate)
{
    char collision_path[MW_SAV1_PATH_CAPACITY];
    char *extension;
    size_t root_length = strlen(CELL_PATH_ROOT);
    if (candidate->cell_name[0] == '\0'
        || strncmp(candidate->mesh_path, CELL_PATH_ROOT, root_length) != 0
        || candidate->mesh_path[root_length] == '\0'
        || strstr(candidate->mesh_path, "..") != NULL
        || strchr(candidate->mesh_path, '\\') != NULL
        || !cell_geometry_exists(candidate->mesh_path)
        || snprintf(collision_path, sizeof(collision_path), "%s",
                    candidate->mesh_path) >= (int)sizeof(collision_path))
        return 0;
    extension = strrchr(collision_path, '.');
    if (extension == NULL || strcmp(extension, ".pms") != 0)
        return 0;
    strcpy(extension, ".pfc");
    return file_exists(collision_path)
        && candidate->position[0] > -10000000.0f
        && candidate->position[0] < 10000000.0f
        && candidate->position[1] > -10000000.0f
        && candidate->position[1] < 10000000.0f
        && candidate->position[2] > -10000000.0f
        && candidate->position[2] < 10000000.0f;
}

static int build_save_slot_path(char path[MW_SAVE_SLOT_PATH_CAPACITY],
                                uint32_t slot)
{
    return mw_save_slot_path(path, MW_SAVE_SLOT_PATH_CAPACITY,
                             SAVE_DIRECTORY, slot);
}

static void refresh_save_slots(void)
{
    uint32_t slot;
    for (slot = 0; slot < MW_SAVE_SLOT_COUNT; ++slot) {
        char path[MW_SAVE_SLOT_PATH_CAPACITY];
        mw_sav1_state metadata = {0};
        save_slots_available[slot] = (uint8_t)(build_save_slot_path(path, slot)
            && mw_sav1_probe(path, &metadata) == MW_SAV1_OK
            && save_state_location_valid(&metadata));
    }
    save_slot_available = save_slots_available[save_slot_selected] != 0;
}

static void select_next_save_slot(int direction, int include_empty)
{
    uint8_t selectable[MW_SAVE_SLOT_COUNT];
    uint32_t i;
    refresh_save_slots();
    for (i = 0; i < MW_SAVE_SLOT_COUNT; ++i)
        selectable[i] = (uint8_t)(include_empty || save_slots_available[i]);
    save_slot_selected = mw_save_slot_next(selectable,
                                           save_slot_selected, direction);
    save_slot_available = save_slots_available[save_slot_selected] != 0;
}

static int load_save_data(void)
{
    char path[MW_SAVE_SLOT_PATH_CAPACITY];
    mw_sav1_state metadata = {0};
    mw_player_stats validated_stats;
    bind_save_state();
    if (!player_data_ready
        || !build_save_slot_path(path, save_slot_selected)
        || mw_sav1_probe(path, &metadata) != MW_SAV1_OK
        || !save_state_location_valid(&metadata)
        || !mw_player_stats_create(&validated_stats, &player_data,
                                   metadata.player.race_index,
                                   metadata.player.class_index,
                                   metadata.player.sex, 1.0f)
        || mw_sav1_read(path, &save_state) != MW_SAV1_OK) {
        save_slot_available = 0;
        save_slots_available[save_slot_selected] = 0;
        return 0;
    }
    restore_script_instances();
    player_stats = save_state.player;
    mw_magic_active_clear(&player_active_effects);
    player_inventory = save_state.inventory;
    snprintf(player_equipped_weapon, sizeof(player_equipped_weapon), "%s",
             save_state.equipped_weapon);
    memcpy(player_equipped_armor, save_state.equipped_armor,
           sizeof(player_equipped_armor));
    player_stats_ready = 1;
    snprintf(player_birthsign_id, sizeof(player_birthsign_id), "%s",
             save_state.birthsign);
    restore_container_states();
    recalculate_player_inventory_weight();
    character_race_index = player_stats.race_index;
    character_class_index = player_stats.class_index;
    character_sex = player_stats.sex;
    character_preview_valid = 0;
    inventory_name_cached = 0;
    save_slot_available = 1;
    save_slots_available[save_slot_selected] = 1;
    return 1;
}

static int save_current_game(const char *current_cell,
                             const char *current_mesh_path,
                             int current_is_exterior,
                             int current_grid_x, int current_grid_y)
{
    char path[MW_SAVE_SLOT_PATH_CAPACITY];
    enum mw_sav1_result result;
    if (!player_stats_ready) {
        snprintf(save_menu_message, sizeof(save_menu_message), "Create a character first.");
        return 0;
    }
    bind_save_state();
    capture_save_state(current_cell, current_mesh_path, current_is_exterior,
                       current_grid_x, current_grid_y);
    if (!capture_script_instances()) {
        snprintf(save_menu_message, sizeof(save_menu_message),
                 "Script state could not be saved.");
        return 0;
    }
    if (!capture_actor_states()) {
        snprintf(save_menu_message, sizeof(save_menu_message),
                 "Actor state could not be saved.");
        return 0;
    }
    if (!capture_container_states()) {
        snprintf(save_menu_message, sizeof(save_menu_message),
                 "Container state could not be saved.");
        return 0;
    }
    if (!save_state_location_valid(&save_state)) {
        snprintf(save_menu_message, sizeof(save_menu_message), "This cell cannot be saved.");
        return 0;
    }
    if (!build_save_slot_path(path, save_slot_selected)) {
        snprintf(save_menu_message, sizeof(save_menu_message), "Save path is invalid.");
        return 0;
    }
    result = mw_sav1_write(path, &save_state);
    if (result != MW_SAV1_OK) {
        snprintf(save_menu_message, sizeof(save_menu_message),
                 "Save failed (%d).", (int)result);
        return 0;
    }
    save_slot_available = 1;
    save_slots_available[save_slot_selected] = 1;
    snprintf(save_menu_message, sizeof(save_menu_message), "Game saved.");
    return 1;
}

static int load_saved_game(char current_cell[], char current_mesh_path[],
                           int *current_is_exterior,
                           int *current_grid_x, int *current_grid_y)
{
    float old_position[3], old_yaw;
    char old_mesh_path[512];
    char old_cell_name[MW_ESM3_CELL_NAME_CAPACITY];
    int old_is_exterior = *current_is_exterior;
    int old_grid_x = *current_grid_x;
    int old_grid_y = *current_grid_y;
    int loaded;
    if (!load_save_data()) {
        snprintf(save_menu_message, sizeof(save_menu_message), "No valid save found.");
        return 0;
    }
    mwpsp_room_demo_get_position(old_position, &old_yaw);
    snprintf(old_mesh_path, sizeof(old_mesh_path), "%s", current_mesh_path);
    snprintf(old_cell_name, sizeof(old_cell_name), "%s", current_cell);
    loaded = load_cell_with_openmw_pathgrid(script_world_index,
        save_state.cell_name, save_state.is_exterior, save_state.grid_x,
        save_state.grid_y, save_state.mesh_path, save_state.position,
        save_state.yaw);
    if (!loaded) {
        load_cell_with_openmw_pathgrid(script_world_index, old_cell_name,
            old_is_exterior, old_grid_x, old_grid_y, old_mesh_path,
            old_position, old_yaw);
        snprintf(save_menu_message, sizeof(save_menu_message), "Saved cell could not load.");
        return 0;
    }
    snprintf(current_cell, MW_ESM3_CELL_NAME_CAPACITY, "%s", save_state.cell_name);
    snprintf(current_mesh_path, 512, "%s", save_state.mesh_path);
    *current_is_exterior = save_state.is_exterior;
    *current_grid_x = save_state.grid_x;
    *current_grid_y = save_state.grid_y;
    restore_actor_states();
    player_dead = player_stats.health <= 0;
    actor_social_restore_pending = 1;
    interaction_doors_valid = 0;
    interaction_actors_valid = 0;
    dialogue_active = 0;
    conversation_actor = NULL;
    journal_open = 0;
    inventory_open = 0;
    levelup_open = 0;
    character_creation_open = 0;
    journal_selected = journal_entry_count > 0 ? journal_entry_count - 1 : 0;
    inventory_selected = 0;
    snprintf(save_menu_message, sizeof(save_menu_message), "Game loaded.");
    write_render_log("ready", 1, current_mesh_path);
    return 1;
}

static void render_save_menu(void)
{
    char text[384];
    snprintf(text, sizeof(text),
             "GAME MENU\n\nUp / Down: Choose\nLeft / Right: Slot or wait\nSquare: Confirm\nCircle: Return\n\n%sSave game\n%sLoad game%s\n%sRest one hour (outside)\n%sWait %d hour%s\n%sSpells\nSlot %02lu / %02u (%s)",
             save_menu_selected == 0 ? "> " : "  ",
             save_menu_selected == 1 ? "> " : "  ",
             save_slot_available ? "" : " (empty)",
             save_menu_selected == 2 ? "> " : "  ",
             save_menu_selected == 3 ? "> " : "  ",
             save_menu_wait_hours,
             save_menu_wait_hours == 1 ? "" : "s",
             save_menu_selected == 4 ? "> " : "  ",
             (unsigned long)(save_slot_selected + 1), MW_SAVE_SLOT_COUNT,
             save_slot_available ? "saved" : "empty");
    if (save_menu_message[0] != '\0') {
        size_t used = strlen(text);
        snprintf(text + used, sizeof(text) - used, "%s", save_menu_message);
    }
    mwpsp_room_demo_set_hud_text(text);
}

static int32_t magic_school_skill_index(int32_t school)
{
    static const int32_t indices[MW_MAGIC_SCHOOL_COUNT] = {
        11, /* Alteration */
        13, /* Conjuration */
        10, /* Destruction */
        12, /* Illusion */
        14, /* Mysticism */
        15  /* Restoration */
    };
    if (school < 0 || school >= MW_MAGIC_SCHOOL_COUNT)
        return -1;
    return indices[school];
}

static float current_game_hours(void)
{
    float hour = 0.0f;
    float days = 0.0f;
    if (!script_vm_ready
        || mw_script_vm_get_global(&script_runtime, "hour", &hour) != MW_SCRIPT_VM_OK
        || !isfinite(hour))
        return -1.0f;
    if (mw_script_vm_get_global(&script_runtime, "dayspassed", &days) == MW_SCRIPT_VM_OK
        && isfinite(days))
        return days * 24.0f + hour;
    {
        float month = 0.0f, year = 0.0f, day = 0.0f;
        if (mw_script_vm_get_global(&script_runtime, "day", &day) == MW_SCRIPT_VM_OK
            && mw_script_vm_get_global(&script_runtime, "month", &month) == MW_SCRIPT_VM_OK
            && mw_script_vm_get_global(&script_runtime, "year", &year) == MW_SCRIPT_VM_OK
            && isfinite(day) && isfinite(month) && isfinite(year))
            return ((year * 12.0f + month) * 30.0f + day) * 24.0f + hour;
    }
    return -1.0f;
}

static void load_birthsigns(void)
{
    uint32_t count = 0;
    if (birthsigns_loaded)
        return;
    birthsign_count = 0;
    if (script_world_index == NULL)
        return;
    birthsign_result = mw_esm3_index_collect_birthsigns(script_world_index,
        birthsign_records, PLAYER_SPELL_LIMIT, &count);
    if (birthsign_result == MW_ESM3_OK) {
        birthsign_count = count;
        birthsigns_loaded = 1;
    }
}

static void write_chargen_log(int step)
{
    FILE *file = fopen("ms0:/PSP/GAME/MorrowindPSP/data/chargen.log", "wb");
    if (file == NULL) return;
    fprintf(file, "step=%d\nbirthsign_result=%d\nbirthsign_count=%lu\n",
            step, (int)birthsign_result, (unsigned long)birthsign_count);
    fclose(file);
}

static int player_learn_spell(const char *spell_id)
{
    mw_esm3_spell_record spell;
    uint32_t i;
    if (spell_id == NULL || spell_id[0] == '\0' || !player_stats_ready
        || script_world_index == NULL
        || !find_spell_record(spell_id, &spell)
        || (spell.type != MW_MAGIC_SPELL && spell.type != MW_MAGIC_POWER))
        return 0;
    for (i = 0; i < learned_spell_count; ++i)
        if (script_name_equal(learned_spell_ids[i], spell_id))
            return 1;
    if (learned_spell_count >= PLAYER_SPELL_LIMIT)
        return 0;
    snprintf(learned_spell_ids[learned_spell_count],
             sizeof(learned_spell_ids[learned_spell_count]), "%s", spell_id);
    ++learned_spell_count;
    return 1;
}

static int player_forget_spell(const char *spell_id)
{
    uint32_t i;
    if (spell_id == NULL || spell_id[0] == '\0')
        return 0;
    for (i = 0; i < learned_spell_count; ++i) {
        if (!script_name_equal(learned_spell_ids[i], spell_id))
            continue;
        memmove(&learned_spell_ids[i], &learned_spell_ids[i + 1],
                (learned_spell_count - i - 1) * sizeof(learned_spell_ids[0]));
        --learned_spell_count;
        return 1;
    }
    return 0;
}

static int player_has_spell(const char *spell_id)
{
    uint32_t i;
    if (spell_id == NULL || spell_id[0] == '\0')
        return 0;
    refresh_player_spellbook();
    for (i = 0; i < player_spell_count; ++i)
        if (script_name_equal(player_spell_ids[i], spell_id))
            return 1;
    return 0;
}

static const magic_cached_spell *cached_spell_record(const char *spell_id)
{
    uint32_t i;
    if (spell_id == NULL) return NULL;
    for (i = 0; i < spell_cache_count; ++i)
        if (script_name_equal(spell_cache[i].id, spell_id))
            return &spell_cache[i];
    return NULL;
}

static int find_spell_record(const char *spell_id, mw_esm3_spell_record *spell)
{
    const magic_cached_spell *cached = cached_spell_record(spell_id);
    uint32_t i;
    if (cached != NULL) {
        memset(spell, 0, sizeof(*spell));
        snprintf(spell->name, sizeof(spell->name), "%s", cached->name);
        spell->type = cached->type;
        spell->cost = cached->cost;
        spell->flags = cached->flags;
        spell->effect_count = cached->effect_count;
        for (i = 0; i < cached->effect_count; ++i) {
            snprintf(spell->effects[i].effect_id,
                     sizeof(spell->effects[i].effect_id), "%s",
                     cached->effects[i].effect_id);
            spell->effects[i].effect_index = cached->effects[i].effect_index;
            spell->effects[i].range = cached->effects[i].range;
            spell->effects[i].area = cached->effects[i].area;
            spell->effects[i].duration = cached->effects[i].duration;
            spell->effects[i].magnitude_min = cached->effects[i].magnitude_min;
            spell->effects[i].magnitude_max = cached->effects[i].magnitude_max;
        }
        return 1;
    }
    return script_world_index != NULL
        && mw_esm3_index_find_spell(script_world_index, spell_id, spell)
            == MW_ESM3_OK;
}

static const mw_esm3_magic_effect_record *cached_effect_record(
    const char *effect_id)
{
    uint32_t i;
    if (effect_id == NULL) return NULL;
    for (i = 0; i < effect_cache_count; ++i)
        if (script_name_equal(effect_cache[i].id, effect_id))
            return &effect_cache[i].record;
    return NULL;
}

static int cache_effect_record(const char *effect_id)
{
    mw_esm3_magic_effect_record record;
    if (effect_id == NULL || effect_id[0] == '\0') return 0;
    if (cached_effect_record(effect_id) != NULL) return 1;
    if (effect_cache_count >= EFFECT_CACHE_LIMIT || script_world_index == NULL)
        return 0;
    if (mw_esm3_index_find_magic_effect(script_world_index, effect_id,
                                        &record) != MW_ESM3_OK)
        return 0;
    snprintf(effect_cache[effect_cache_count].id,
             sizeof(effect_cache[effect_cache_count].id), "%s", effect_id);
    effect_cache[effect_cache_count].record = record;
    ++effect_cache_count;
    return 1;
}

static int find_magic_effect_record(const char *effect_id,
                                    mw_esm3_magic_effect_record *record)
{
    const mw_esm3_magic_effect_record *cached =
        cached_effect_record(effect_id);
    if (cached != NULL) {
        *record = *cached;
        return 1;
    }
    return script_world_index != NULL
        && mw_esm3_index_find_magic_effect(script_world_index, effect_id,
                                           record) == MW_ESM3_OK;
}

static int cache_spell_from_record(const char *spell_id,
                                   const mw_esm3_spell_record *spell)
{
    magic_cached_spell *cached;
    uint32_t i;
    if (spell_id == NULL || spell_id[0] == '\0' || spell == NULL) return 0;
    if (cached_spell_record(spell_id) != NULL) return 1;
    if (spell_cache_count >= SPELL_CACHE_LIMIT
        || spell->effect_count > MAGIC_CACHE_EFFECT_LIMIT)
        return 0;
    cached = &spell_cache[spell_cache_count];
    memset(cached, 0, sizeof(*cached));
    snprintf(cached->id, sizeof(cached->id), "%s", spell_id);
    snprintf(cached->name, sizeof(cached->name), "%.95s", spell->name);
    cached->type = spell->type;
    cached->cost = spell->cost;
    cached->flags = spell->flags;
    cached->effect_count = spell->effect_count;
    for (i = 0; i < spell->effect_count; ++i) {
        snprintf(cached->effects[i].effect_id,
                 sizeof(cached->effects[i].effect_id), "%s",
                 spell->effects[i].effect_id);
        cached->effects[i].range = spell->effects[i].range;
        cached->effects[i].area = spell->effects[i].area;
        cached->effects[i].duration = spell->effects[i].duration;
        cached->effects[i].magnitude_min = spell->effects[i].magnitude_min;
        cached->effects[i].magnitude_max = spell->effects[i].magnitude_max;
        cached->effects[i].effect_index = spell->effects[i].effect_index;
        if (!cache_effect_record(spell->effects[i].effect_id))
            ++magic_cache_failures;
    }
    ++spell_cache_count;
    return 1;
}

static void cache_spell_visit(void *user, const char *id,
                              const mw_esm3_spell_record *spell)
{
    (void)user;
    if (!cache_spell_from_record(id, spell))
        ++magic_cache_failures;
}

static int add_magic_cache_id(const char *id, const char *ids[],
                              uint32_t *count, uint32_t capacity)
{
    uint32_t i;
    if (id == NULL || id[0] == '\0') return 0;
    for (i = 0; i < *count; ++i)
        if (script_name_equal(ids[i], id)) return 1;
    if (*count >= capacity) return 0;
    ids[(*count)++] = id;
    return 1;
}

/* Read every race and race/birthsign power before the cell allocates its mesh.
   One SPEL-range pass fills the compact cache; the Spells menu then works from
   static storage at runtime. */
static void preload_magic_records(void)
{
    const char *ids[128];
    uint32_t id_count = 0;
    uint32_t visited = 0;
    uint32_t i, power;
    race_cache_count = 0;
    spell_cache_count = 0;
    effect_cache_count = 0;
    magic_cache_failures = 0;
    if (script_world_index == NULL || !player_data_ready) return;
    for (i = 0; i < player_data.race_count && i < RACE_CACHE_LIMIT; ++i) {
        mw_ply1_race race;
        char race_id[MW_ESM3_MAGIC_ID_CAPACITY] = "";
        if (mw_ply1_read_race(&player_data, i, &race) != MW_PLY1_OK
            || mw_ply1_read_string(&player_data, race.id_offset, race_id,
                                   sizeof(race_id)) != MW_PLY1_OK
            || mw_esm3_index_find_race(script_world_index, race_id,
                                       &race_cache[i].record) != MW_ESM3_OK) {
            ++magic_cache_failures;
            continue;
        }
        snprintf(race_cache[i].id, sizeof(race_cache[i].id), "%s", race_id);
        race_cache[i].valid = 1;
        for (power = 0; power < race_cache[i].record.power_count; ++power)
            if (!add_magic_cache_id(race_cache[i].record.powers[power], ids,
                                    &id_count, 128))
                ++magic_cache_failures;
    }
    race_cache_count = i;
    for (i = 0; i < birthsign_count; ++i)
        for (power = 0; power < birthsign_records[i].power_count; ++power)
            if (!add_magic_cache_id(birthsign_records[i].powers[power], ids,
                                    &id_count, 128))
                ++magic_cache_failures;
    if (id_count == 0) return;
    if (mw_esm3_index_visit_spells(script_world_index, ids, id_count,
            cache_spell_visit, NULL, &visited) != MW_ESM3_OK
        || visited < id_count)
        ++magic_cache_failures;
}

static void spellbook_add(const char *spell_id)
{
    mw_esm3_spell_record spell;
    uint32_t i;
    if (spell_id == NULL || spell_id[0] == '\0'
        || player_spell_count >= PLAYER_SPELL_LIMIT)
        return;
    for (i = 0; i < player_spell_count; ++i)
        if (script_name_equal(player_spell_ids[i], spell_id))
            return;
    if (!find_spell_record(spell_id, &spell)) {
        if (spellbook_log != NULL)
            fprintf(spellbook_log, "power=%s result=not_found\n", spell_id);
        return;
    }
    if (spell.type != MW_MAGIC_SPELL && spell.type != MW_MAGIC_POWER) {
        if (spellbook_log != NULL)
            fprintf(spellbook_log, "power=%s result=type_%d\n", spell_id,
                    (int)spell.type);
        return;
    }
    if (spellbook_log != NULL)
        fprintf(spellbook_log, "power=%s result=added\n", spell_id);
    snprintf(player_spell_ids[player_spell_count],
             sizeof(player_spell_ids[player_spell_count]), "%s", spell_id);
    ++player_spell_count;
}

static void refresh_player_spellbook(void)
{
    mw_ply1_race race;
    mw_esm3_race_record race_record = {0};
    char race_id[MW_ESM3_MAGIC_ID_CAPACITY];
    uint32_t i;

    player_spell_count = 0;
    spellbook_log = fopen("ms0:/PSP/GAME/MorrowindPSP/data/spellbook.log",
                          "wb");
    if (!player_stats_ready || !player_data_ready || script_world_index == NULL) {
        if (spellbook_log != NULL) {
            fprintf(spellbook_log,
                    "player_stats_ready=%d player_data_ready=%d index=%d\n",
                    player_stats_ready, player_data_ready,
                    script_world_index != NULL);
            fclose(spellbook_log);
            spellbook_log = NULL;
        }
        return;
    }
    if (mw_ply1_read_race(&player_data, player_stats.race_index, &race) == MW_PLY1_OK
        && mw_ply1_read_string(&player_data, race.id_offset, race_id,
                               sizeof(race_id)) == MW_PLY1_OK) {
        enum mw_esm3_result race_result;
        int cached = player_stats.race_index < race_cache_count
            && race_cache[player_stats.race_index].valid;
        if (cached) {
            race_record = race_cache[player_stats.race_index].record;
            race_result = MW_ESM3_OK;
        } else {
            race_result = mw_esm3_index_find_race(script_world_index, race_id,
                                                   &race_record);
        }
        if (spellbook_log != NULL)
            fprintf(spellbook_log,
                    "race_index=%lu race_id=%s race_result=%d cached=%d powers=%u\n",
                    (unsigned long)player_stats.race_index, race_id,
                    (int)race_result, cached,
                    (unsigned int)race_record.power_count);
        if (race_result == MW_ESM3_OK) {
            for (i = 0; i < race_record.power_count; ++i)
                spellbook_add(race_record.powers[i]);
        }
    }
    if (birthsign_count == 0)
        load_birthsigns();
    if (spellbook_log != NULL)
        fprintf(spellbook_log, "birthsign_id=%s birthsign_count=%lu\n",
                player_birthsign_id, (unsigned long)birthsign_count);
    if (player_birthsign_id[0] != '\0') {
        for (i = 0; i < birthsign_count; ++i) {
            uint32_t power;
            if (!script_name_equal(birthsign_records[i].id,
                                   player_birthsign_id))
                continue;
            if (spellbook_log != NULL)
                fprintf(spellbook_log, "birthsign_powers=%u\n",
                        (unsigned int)birthsign_records[i].power_count);
            for (power = 0; power < birthsign_records[i].power_count; ++power)
                spellbook_add(birthsign_records[i].powers[power]);
            break;
        }
    }
    for (i = 0; i < learned_spell_count; ++i)
        spellbook_add(learned_spell_ids[i]);
    if (spellbook_log != NULL) {
        fprintf(spellbook_log, "player_spell_count=%lu\n",
                (unsigned long)player_spell_count);
        fclose(spellbook_log);
        spellbook_log = NULL;
    }
    if (player_spell_count == 0)
        magic_selected = 0;
    else if (magic_selected >= player_spell_count)
        magic_selected = player_spell_count - 1;
}

static int build_spell_effect_list(const mw_esm3_spell_record *spell,
                                   mw_magic_effect_list *list)
{
    uint32_t i;
    memset(list, 0, sizeof(*list));
    if (spell->effect_count > MW_MAGIC_MAX_EFFECTS)
        return 0;
    list->count = spell->effect_count;
    for (i = 0; i < spell->effect_count; ++i) {
        mw_esm3_magic_effect_record effect_info;
        if (!find_magic_effect_record(spell->effects[i].effect_id,
                                      &effect_info))
            return 0;
        list->effects[i].range = spell->effects[i].range;
        list->effects[i].area = spell->effects[i].area;
        list->effects[i].duration = spell->effects[i].duration;
        list->effects[i].magnitude_min = spell->effects[i].magnitude_min;
        list->effects[i].magnitude_max = spell->effects[i].magnitude_max;
        list->info[i].flags = effect_info.flags;
        list->info[i].base_cost = effect_info.base_cost;
        list->info[i].school = effect_info.school;
    }
    return 1;
}

static float player_spell_success_chance(const mw_magic_effect_list *list,
                                         int32_t spell_type,
                                         uint32_t spell_flags,
                                         int32_t cost,
                                         int power_available,
                                         int32_t *effective_school)
{
    float school_skills[MW_MAGIC_SCHOOL_COUNT];
    static const int32_t skill_indices[MW_MAGIC_SCHOOL_COUNT] = {
        11, 13, 10, 12, 14, 15
    };
    uint32_t i;
    float fatigue_term;
    for (i = 0; i < MW_MAGIC_SCHOOL_COUNT; ++i)
        school_skills[i] = (float)player_stats.skills[skill_indices[i]];
    fatigue_term = mw_magic_fatigue_term((float)player_stats.fatigue,
        (float)player_stats.fatigue_max, player_data.fatigue_term_base,
        player_data.fatigue_term_mult);
    return mw_magic_success_chance(list, school_skills,
        (float)player_stats.attributes[2], (float)player_stats.attributes[7],
        spell_type, spell_flags, cost, power_available, 0, 0, 0.0f,
        fatigue_term, player_stats.magicka, 1, 0, effective_school,
        player_data.effect_cost_mult);
}

static void cast_selected_spell(void)
{
    mw_esm3_spell_record spell;
    mw_magic_effect_list list;
    int32_t cost, school = -1;
    float chance;
    uint32_t i;
    int power_index = -1, power_available = 1;
    float now_hours;
    int applied = 0;
    char effect_name[MW_ESM3_MAGIC_ID_CAPACITY] = "";
    char unsupported_name[MW_ESM3_MAGIC_ID_CAPACITY] = "";
    int has_target_effect = 0;

    if (magic_selected >= player_spell_count)
        return;
    if (!find_spell_record(player_spell_ids[magic_selected], &spell)) {
        snprintf(magic_message, sizeof(magic_message), "Spell record unavailable.");
        return;
    }
    if (!build_spell_effect_list(&spell, &list)) {
        snprintf(magic_message, sizeof(magic_message),
                 "Spell effects unavailable.");
        return;
    }
    for (i = 0; i < spell.effect_count; ++i) {
        if (spell.effects[i].range != MW_MAGIC_RANGE_SELF) {
            has_target_effect = 1;
            continue;
        }
        if (mw_magic_effect_kind_from_id(spell.effects[i].effect_id)
            == MW_MAGIC_EFFECT_UNSUPPORTED) {
            snprintf(unsupported_name, sizeof(unsupported_name), "%s",
                     spell.effects[i].effect_id);
        }
    }
    if (has_target_effect) {
        snprintf(magic_message, sizeof(magic_message),
                 "Touch/target effects are not implemented.");
        return;
    }
    if (unsupported_name[0] != '\0') {
        snprintf(magic_message, sizeof(magic_message),
                 "Unsupported effect: %.60s", unsupported_name);
        return;
    }

    if (spell.type == MW_MAGIC_POWER) {
        for (i = 0; i < player_spell_count; ++i)
            if (script_name_equal(player_spell_ids[i],
                                  player_spell_ids[magic_selected]))
                power_index = (int)i;
        now_hours = current_game_hours();
        if (power_index >= 0 && player_power_used_valid[power_index]
            && now_hours >= 0.0f
            && now_hours - player_power_used_hours[power_index] < 24.0f)
            power_available = 0;
        if (!power_available) {
            snprintf(magic_message, sizeof(magic_message),
                     "That power was already used today.");
            return;
        }
    }

    cost = mw_magic_spell_cost((spell.flags & MW_MAGIC_SPELL_AUTOCALC) != 0,
                               spell.cost, &list, player_data.effect_cost_mult);
    if (cost < 0) cost = 0;
    if (spell.type != MW_MAGIC_POWER && cost > player_stats.magicka) {
        snprintf(magic_message, sizeof(magic_message),
                 "Not enough magicka (%ld needed).", (long)cost);
        return;
    }
    player_stats.magicka -= cost;
    if (player_stats.magicka < 0)
        player_stats.magicka = 0;
    if (cost > 0) {
        float normalized = mw_player_stats_normalized_encumbrance(
            &player_stats, player_inventory_weight,
            player_data.encumbrance_str_mult);
        mw_player_stats_apply_fatigue_cost(&player_stats,
            cost * player_data.fatigue_spell_base,
            cost * player_data.fatigue_spell_mult,
            normalized, &player_fatigue_fraction);
    }

    chance = player_spell_success_chance(&list, spell.type, spell.flags,
                                         cost, power_available, &school);
    if ((float)(rand() % 100) >= chance) {
        snprintf(magic_message, sizeof(magic_message),
                 "Spell failed (%.0f%% chance).", chance);
        return;
    }

    for (i = 0; i < spell.effect_count; ++i) {
        int kind = mw_magic_effect_kind_from_id(spell.effects[i].effect_id);
        int32_t magnitude;
        int result;
        if (spell.effects[i].range != MW_MAGIC_RANGE_SELF)
            continue;
        magnitude = mw_magic_roll_magnitude(spell.effects[i].magnitude_min,
                                            spell.effects[i].magnitude_max,
                                            (uint32_t)rand());
        if (spell.effects[i].duration > 0
            && (list.info[i].flags & MW_MAGIC_EFFECT_APPLIED_ONCE) == 0) {
            result = mw_magic_active_add(&player_active_effects, kind,
                magnitude, (float)spell.effects[i].duration)
                ? MW_MAGIC_APPLY_OK : MW_MAGIC_APPLY_NO_EFFECT;
        } else {
            result = mw_magic_apply_instant(&player_stats, kind, magnitude);
        }
        if (result == MW_MAGIC_APPLY_OK) {
            applied = 1;
            snprintf(effect_name, sizeof(effect_name), "%s",
                     spell.effects[i].effect_id);
        }
    }

    if (spell.type == MW_MAGIC_POWER && power_index >= 0) {
        now_hours = current_game_hours();
        player_power_used_valid[power_index] = 1;
        player_power_used_hours[power_index] =
            now_hours >= 0.0f ? now_hours : 0.0f;
    }
    if (spell.type == MW_MAGIC_SPELL
        && (spell.flags & MW_MAGIC_SPELL_ALWAYS) == 0
        && school >= 0) {
        int32_t skill_index = magic_school_skill_index(school);
        if (skill_index >= 0)
            (void)mw_player_stats_use_skill(&player_stats, &player_data,
                (uint32_t)skill_index, 0, 1.0f);
    }
    if (applied)
        snprintf(magic_message, sizeof(magic_message),
                 "Cast %.60s (%.60s).", spell.name[0] ? spell.name
                 : player_spell_ids[magic_selected], effect_name);
    else
        snprintf(magic_message, sizeof(magic_message),
                 "Cast %.60s, but no stat changed.",
                 spell.name[0] ? spell.name : player_spell_ids[magic_selected]);
    player_dead = player_stats.health <= 0;
}

static void render_magic_menu(void)
{
    char text[384];
    mw_esm3_spell_record spell = {0};
    mw_magic_effect_list list;
    const char *name = "---";
    int32_t cost = 0;
    float chance = 0.0f;
    int32_t school = -1;
    int power_available = 1;

    if (player_spell_count == 0) {
        snprintf(text, sizeof(text),
                 "SPELLS\n\nNo castable race spells or powers.\n\nCircle: Return");
    } else {
        if (magic_selected >= player_spell_count)
            magic_selected = player_spell_count - 1;
        if (find_spell_record(player_spell_ids[magic_selected], &spell)
            && build_spell_effect_list(&spell, &list)) {
            name = spell.name[0] ? spell.name : player_spell_ids[magic_selected];
            cost = mw_magic_spell_cost(
                (spell.flags & MW_MAGIC_SPELL_AUTOCALC) != 0,
                spell.cost, &list, player_data.effect_cost_mult);
            chance = player_spell_success_chance(&list, spell.type,
                spell.flags, cost, power_available, &school);
        }
        snprintf(text, sizeof(text),
                 "SPELLS %lu/%lu\n\n> %.60s\nCost %ld   Chance %.0f%%\nType %s   Active %lu\n\nUp/Down: Choose\nSquare: Cast   Circle: Return\n%s%s",
                 (unsigned long)(magic_selected + 1),
                 (unsigned long)player_spell_count, name,
                 (long)cost, chance,
                 spell.type == MW_MAGIC_POWER ? "Power"
                 : spell.type == MW_MAGIC_SPELL ? "Spell" : "Other",
                 (unsigned long)player_active_effects.count,
                 magic_message[0] ? "\n" : "", magic_message);
    }
    mwpsp_room_demo_set_hud_text(text);
}

static void render_levelup_menu(void)
{
    static const char *names[MW_PLAYER_ATTRIBUTE_COUNT] = {
        "Strength", "Intelligence", "Willpower", "Agility",
        "Speed", "Endurance", "Personality", "Luck"
    };
    char text[384];
    const char *first = levelup_attribute_choice_count > 0
        ? names[levelup_attribute_choices[0]] : "---";
    const char *second = levelup_attribute_choice_count > 1
        ? names[levelup_attribute_choices[1]] : "---";
    const char *third = levelup_attribute_choice_count > 2
        ? names[levelup_attribute_choices[2]] : "---";
    int multiplier = mw_player_stats_levelup_attribute_multiplier(
        &player_stats, &player_data, levelup_attribute_cursor);
    snprintf(text, sizeof(text),
             "LEVEL %ld\nChoose three attributes\n\n> %s %ld (+%d)\n\nChosen: %s / %s / %s\n\nUp/Down: Browse  Square: Choose\nCircle: Leave for later",
             (long)player_stats.level, names[levelup_attribute_cursor],
             (long)player_stats.attributes[levelup_attribute_cursor],
             multiplier, first, second, third);
    mwpsp_room_demo_set_hud_text(text);
}


static void write_boot_log(enum mw_esm3_result result,
                           enum mw_esm3_result index_result,
                           const mw_esm3_header *header,
                           const mw_esm3_index *index,
                           const data_probe *probe)
{
    FILE *log_file = fopen("ms0:/PSP/GAME/MorrowindPSP/data/boot.log", "wb");
    if (log_file == NULL) {
        return;
    }

    fprintf(log_file, "MWPSP_BOOT_V2\nresult=%d\n", (int)result);
    fprintf(log_file, "record_index_result=%d\n", (int)index_result);
    if (index->stream != NULL) {
        fprintf(log_file, "indexed_records=%lu\n", (unsigned long)index->record_count);
        fprintf(log_file, "esm_size=%lu\n", (unsigned long)index->source_size);
        fprintf(log_file, "esm_crc32=0x%08lX\n", (unsigned long)index->source_crc32);
        fprintf(log_file, "cell_records=%lu\n", (unsigned long)probe->cell_count);
        if (probe->has_cell) {
            fprintf(log_file, "first_cell_offset=%lu\n",
                    (unsigned long)probe->first_cell_offset);
        }
        if (probe->has_cell_header) {
            fprintf(log_file, "first_cell_name=%s\n", probe->first_cell.name);
            fprintf(log_file, "first_cell_flags=%ld\n", (long)probe->first_cell.flags);
            fprintf(log_file, "first_cell_grid=%ld,%ld\n",
                    (long)probe->first_cell.grid_x, (long)probe->first_cell.grid_y);
        }
        if (probe->has_named_cell) {
            uint32_t sample;
            fprintf(log_file, "probe_cell=%s\n", probe->named_cell.name);
            fprintf(log_file, "probe_cell_flags=%ld\n", (long)probe->named_cell.flags);
            fprintf(log_file, "probe_cell_grid=%ld,%ld\n",
                    (long)probe->named_cell.grid_x, (long)probe->named_cell.grid_y);
            fprintf(log_file, "probe_references_read=%lu\n",
                    (unsigned long)probe->sample_reference_count);
            for (sample = 0; sample < probe->sample_reference_count; ++sample) {
                fprintf(log_file, "probe_reference_%lu=%s\n",
                        (unsigned long)sample,
                        probe->sample_references[sample].object_id);
            }
        }
    }
    if (header != NULL && result == MW_ESM3_OK) {
        fprintf(log_file, "version_bits=0x%08lX\n", (unsigned long)header->version_bits);
        fprintf(log_file, "file_type=%ld\n", (long)header->file_type);
        fprintf(log_file, "declared_records=%ld\n", (long)header->declared_records);
    }
    fprintf(log_file, "dialogue_package_result=%d\n", (int)dialogue_result);
    if (dialogue_result == MW_DLG1_OK) {
        fprintf(log_file, "dialogue_topics=%lu\n",
                (unsigned long)dialogue_data.topic_count);
        fprintf(log_file, "dialogue_responses=%lu\n",
                (unsigned long)dialogue_data.response_count);
        fprintf(log_file, "dialogue_speakers=%lu\n",
                (unsigned long)dialogue_data.speaker_count);
        fprintf(log_file, "dialogue_globals=%lu\n",
                (unsigned long)dialogue_data.global_count);
    }
    fprintf(log_file, "script_package_result=%d\n", (int)script_result);
    fprintf(log_file, "script_image_result=%d\n", (int)script_image_result);
    if (script_result == MW_MWS1_OK) {
        fprintf(log_file, "compiled_scripts=%lu\n",
                (unsigned long)script_data.script_count);
        fprintf(log_file, "script_nodes=%lu\n",
                (unsigned long)script_data.node_count);
        fprintf(log_file, "script_globals=%lu\n",
                (unsigned long)script_data.global_count);
    }
    fprintf(log_file, "script_vm_result=%d\n", (int)script_vm_result);
    fprintf(log_file, "main_script_running=%d\n",
            script_vm_ready ? mw_script_vm_is_running(&script_runtime, "Main") : 0);
    fprintf(log_file, "player_data_ready=%d\n", player_data_ready);
    fprintf(log_file, "birthsign_result=%d\n", (int)birthsign_result);
    fprintf(log_file, "birthsign_count=%lu\n",
            (unsigned long)birthsign_count);
    fprintf(log_file, "magic_cache_races=%lu\n",
            (unsigned long)race_cache_count);
    fprintf(log_file, "magic_cache_spells=%lu\n",
            (unsigned long)spell_cache_count);
    fprintf(log_file, "magic_cache_effects=%lu\n",
            (unsigned long)effect_cache_count);
    fprintf(log_file, "magic_cache_failures=%lu\n",
            (unsigned long)magic_cache_failures);
    fprintf(log_file, "character_creation_open=%d\n", character_creation_open);
    fclose(log_file);
}

static void write_render_log(const char *state, int loaded_cell,
                             const char *mesh_path)
{
    FILE *log_file = fopen("ms0:/PSP/GAME/MorrowindPSP/data/render.log", "wb");
    if (log_file == NULL) return;
    fprintf(log_file, "renderer=PSP_GE\nstate=%s\ncell_mesh=%s\npath=%s\n",
            state, loaded_cell ? "loaded" : "missing-or-invalid", mesh_path);
    fprintf(log_file, "free_memory_bytes=%lu\nlargest_free_block_bytes=%lu\n",
            (unsigned long)sceKernelTotalFreeMemSize(),
            (unsigned long)sceKernelMaxFreeMemSize());
    if (loaded_cell)
        fprintf(log_file, "collision_grid=%s\n",
                mwpsp_room_demo_has_collision() ? "loaded" : "missing-or-invalid");
    if (strcmp(state, "ready") == 0) {
        mwpsp_cell_mesh_profile profile;
        mwpsp_room_demo_get_cell_mesh_profile(&profile);
        const char *mesh_source = "none";
        if (loaded_cell)
            mesh_source = profile.native_scene
                ? (profile.native_from_cell ? "cell" : "nri") : "pms";
        fprintf(log_file, "mesh_source=%s\nnri_us=%lu\npms_us=%lu\n"
                "placed_lookups=%lu\nplaced_lookup_us=%lu\nnative_models=%lu\n"
                "native_instances=%lu\nunresolved_placements=%lu\n"
                "rejected_placements=%lu\n",
                mesh_source,
                (unsigned long)profile.nri_us, (unsigned long)profile.pms_us,
                (unsigned long)profile.placed_lookups,
                (unsigned long)profile.placed_lookup_us,
                (unsigned long)profile.native_models,
                (unsigned long)profile.native_instances,
                (unsigned long)profile.unresolved_placements,
                (unsigned long)profile.rejected_placements);
    }
    fprintf(log_file, "textures=%lu\n", (unsigned long)mwpsp_room_demo_texture_count());
    fprintf(log_file, "texture_failures=%lu\n",
            (unsigned long)mwpsp_room_demo_texture_failure_count());
    if (mwpsp_room_demo_texture_failure_count() != 0) {
        fprintf(log_file, "texture_failure_reason=%lu\n",
                (unsigned long)mwpsp_room_demo_texture_failure_reason());
        fprintf(log_file, "pms_failure_reason=%lu\n",
                (unsigned long)mwpsp_room_demo_pms_failure_reason());
        fprintf(log_file, "texture_failure_path=%s\n",
                mwpsp_room_demo_texture_failure_path());
    }
    fclose(log_file);
}

static void draw_status(enum mw_esm3_result result,
                        enum mw_esm3_result index_result,
                        const mw_esm3_header *header,
                        const mw_esm3_index *index,
                        const data_probe *probe)
{
    pspDebugScreenClear();
    pspDebugScreenPrintf("Morrowind PSP - bootstrap\n\n");
    pspDebugScreenPrintf("Target: PSP 2000 / 3000\n");
    pspDebugScreenPrintf("Engine: ESM3 record index reader online\n\n");
    if (result == MW_ESM3_OK) {
        pspDebugScreenPrintf("Game data: TES3 header valid\n");
        pspDebugScreenPrintf("Format bits: 0x%08lX\n", (unsigned long)header->version_bits);
        pspDebugScreenPrintf("File type: %ld\n", (long)header->file_type);
        pspDebugScreenPrintf("Declared records: %ld\n", (long)header->declared_records);
        if (index->stream != NULL) {
            pspDebugScreenPrintf("Record index: ready (%lu records)\n",
                                 (unsigned long)index->record_count);
            if (dialogue_result == MW_DLG1_OK)
                pspDebugScreenPrintf("Dialogue package: ready (%lu topics, %lu speakers)\n",
                                     (unsigned long)dialogue_data.topic_count,
                                     (unsigned long)dialogue_data.speaker_count);
            else
                pspDebugScreenPrintf("Dialogue package: unavailable (%d)\n",
                                     (int)dialogue_result);
            if (script_result == MW_MWS1_OK)
                pspDebugScreenPrintf("MWScript package: ready (%lu scripts, %lu globals)\n",
                                     (unsigned long)script_data.script_count,
                                     (unsigned long)script_data.global_count);
            else
                pspDebugScreenPrintf("MWScript package: unavailable (%d)\n",
                                     (int)script_result);
            pspDebugScreenPrintf("CELL records indexed: %lu\n",
                                 (unsigned long)probe->cell_count);
            if (probe->has_cell_header) {
                pspDebugScreenPrintf("First CELL: %s\n", probe->first_cell.name);
                pspDebugScreenPrintf("Flags/grid: %ld / %ld,%ld\n",
                                     (long)probe->first_cell.flags,
                                     (long)probe->first_cell.grid_x,
                                     (long)probe->first_cell.grid_y);
            } else {
                pspDebugScreenPrintf("First CELL header: could not decode\n");
            }
            if (probe->has_named_cell) {
                uint32_t sample;
                pspDebugScreenPrintf("Resolved cell: %s (%ld,%ld)\n",
                                     probe->named_cell.name,
                                     (long)probe->named_cell.grid_x,
                                     (long)probe->named_cell.grid_y);
                pspDebugScreenPrintf("First %lu placed object IDs:\n",
                                     (unsigned long)probe->sample_reference_count);
                for (sample = 0; sample < probe->sample_reference_count; ++sample) {
                    pspDebugScreenPrintf("  %s\n",
                        probe->sample_references[sample].object_id);
                }
            } else {
                pspDebugScreenPrintf("Cell lookup '%s': not found\n", PROBE_CELL_NAME);
            }
        } else if (index_result == MW_ESM3_INDEX_STALE) {
            pspDebugScreenPrintf("Record index: stale; rebuild it on PC\n");
        } else {
            pspDebugScreenPrintf("Record index: missing or invalid\n");
        }
    } else if (result == MW_ESM3_IO_ERROR) {
        pspDebugScreenPrintf("Game data: file not found or unreadable\n");
    } else if (result == MW_ESM3_TRUNCATED) {
        pspDebugScreenPrintf("Game data: truncated or invalid lengths\n");
    } else if (result == MW_ESM3_NO_HEADER_DATA) {
        pspDebugScreenPrintf("Game data: TES3 header has no HEDR record\n");
    } else {
        pspDebugScreenPrintf("Game data: not a TES3 ESM file\n");
    }
    pspDebugScreenPrintf("Expected file:\n%s\n\n", GAME_DATA_PATH);
    pspDebugScreenPrintf("Index file:\n%s\n\n", GAME_INDEX_PATH);
    pspDebugScreenPrintf("Press X to check again.\n");
    pspDebugScreenPrintf("Press START to return to the opening scene.\n");
    pspDebugScreenPrintf("Use HOME to exit.\n");
}

#define TITLE_BUTTON_LIMIT 5
#define TITLE_RESULT_NEW 0
#define TITLE_RESULT_LOAD 1
static const char *title_credits_text =
    "MORROWIND PSP\n\n"
    "A native PSP port of The Elder Scrolls III: Morrowind, built on OpenMW's subsystems.\n\n"
    "The Elder Scrolls and Morrowind are trademarks of Bethesda Softworks.\n\n"
    "Cross: Back";

static int title_load_available(void)
{
    refresh_save_slots();
    if (player_data_ready && !save_slot_available) {
        save_slot_selected = mw_save_slot_first(save_slots_available);
        save_slot_available = save_slots_available[save_slot_selected] != 0;
    }
    return player_data_ready && save_slot_available;
}

/* OpenMW's main menu for the no-game state: New Game, Load Game (only with a
   save), Options, Credits, and Exit Game. Options is not implemented yet. */
static int run_title_menu(const mw_input_binding_map *bindings)
{
        static const char *items[TITLE_BUTTON_LIMIT];
    unsigned int count = 0, selected = 0;
    int load_available = title_load_available();
    int showing_credits = 0;
    int showing_load_games = 0;
    char message[128] = "";
    mw_input_state pad = {0};
    mw_input_actions actions = {0};
    mw_input_actions previous = {0};
    items[count++] = "newgame";
    if (load_available) {
        items[count++] = "loadgame";
        /* OpenMW initially focuses Load Game when a character is available. */
        selected = 1;
    }
    items[count++] = "options";
    items[count++] = "credits";
    items[count++] = "exitgame";
    for (;;) {
        mwpsp_input_read(&pad);
        mw_input_resolve(&pad, bindings, &actions);
        if (showing_load_games) {
            char text[160];
            if (mw_input_action_just_pressed(&actions, &previous,
                                             MW_ACTION_UI_CANCEL))
                showing_load_games = 0;
            else if (mw_input_action_just_pressed(&actions, &previous,
                                                  MW_ACTION_MOVE_FORWARD))
                select_next_save_slot(-1, 0);
            else if (mw_input_action_just_pressed(&actions, &previous,
                                                  MW_ACTION_MOVE_BACKWARD))
                select_next_save_slot(1, 0);
            else if (mw_input_action_just_pressed(&actions, &previous,
                                                  MW_ACTION_UI_ACCEPT))
                return TITLE_RESULT_LOAD;
            snprintf(text, sizeof(text), "LOAD GAME\n\nSlot %02lu / %02u\n\nUp / Down: Choose save\nCross: Load\nCircle: Back",
                     (unsigned long)(save_slot_selected + 1), MW_SAVE_SLOT_COUNT);
            mwpsp_room_demo_title_frame(NULL, 0, 0, text);
        } else if (showing_credits) {
            if (mw_input_action_just_pressed(&actions, &previous,
                                             MW_ACTION_UI_ACCEPT))
                showing_credits = 0;
            mwpsp_room_demo_title_frame(NULL, 0, 0, title_credits_text);
        } else {
            if (mw_input_action_just_pressed(&actions, &previous,
                                             MW_ACTION_MOVE_FORWARD))
                selected = selected == 0 ? count - 1 : selected - 1;
            if (mw_input_action_just_pressed(&actions, &previous,
                                             MW_ACTION_MOVE_BACKWARD))
                selected = (selected + 1) % count;
            if (mw_input_action_just_pressed(&actions, &previous,
                                             MW_ACTION_UI_ACCEPT)) {
                const char *id = items[selected];
                if (strcmp(id, "newgame") == 0) return TITLE_RESULT_NEW;
                if (strcmp(id, "loadgame") == 0) showing_load_games = 1;
                if (strcmp(id, "options") == 0)
                    snprintf(message, sizeof(message),
                             "Options are not available in this port yet.");
                if (strcmp(id, "credits") == 0) showing_credits = 1;
                if (strcmp(id, "exitgame") == 0) sceKernelExitGame();
            }
            if (!showing_credits)
                mwpsp_room_demo_title_frame(items, count, selected, message);
        }
        previous = actions;
    }
}

static void render_game_frame(float frame_seconds)
{
    mwpsp_room_demo_set_hud_crosshair_visible(
        !player_dead && !dialogue_active && !journal_open && !inventory_open
        && !container_open && !save_menu_open && !levelup_open
        && !character_creation_open && !script_message_active
        && !player_controls_disabled);
    mwpsp_room_demo_set_hud_stats(player_stats.health,
        player_stats.health_max, player_stats.magicka,
        player_stats.magicka_max, player_stats.fatigue,
        player_stats.fatigue_max);
    mwpsp_room_demo_set_weapon_spell(player_equipped_weapon,
        magic_selected < player_spell_count
            ? player_spell_ids[magic_selected] : "");
    mwpsp_room_demo_frame(frame_seconds);
}

int main(void)
{
    enum mw_esm3_result data_result;
    enum mw_esm3_result index_result;
    mw_esm3_header data_header;
    mw_esm3_index data_index = {0};
    data_probe probe = {0};
    char current_cell[MW_ESM3_CELL_NAME_CAPACITY] = INITIAL_CELL_NAME;
    char current_mesh_path[512] = INITIAL_CELL_MESH_PATH;
    float initial_position[3] = { 61.0f, -135.0f, 24.0f };
    float initial_yaw = NEW_GAME_YAW;
    /* The opt-in block test spawns in front of a prison-ship guard so the
       actor-attack path can exercise shield blocking without a long walk. */
    if (file_exists(BLOCK_TEST_FLAG)) {
        initial_position[0] = -92.0f;
        initial_position[1] = -204.0f;
        initial_position[2] = 124.0f;
        initial_yaw = 0.0f;
    }
    int current_is_exterior = 0;
    int current_grid_x = 0;
    int current_grid_y = 0;
    int hms_visible = 1;
    int demo_mode = 1;
    int loaded_cell;
    int loaded_save;
    interaction_actor *actor_target = NULL;
    interaction_pickup *pickup_target = NULL;
    interaction_container *container_target = NULL;
    mw_input_state pad = {0};
    mw_input_binding_map input_bindings;
    mw_input_actions input_actions;
    mw_input_actions previous_actions = {0};

    script_world_index = &data_index;
    script_current_cell = current_cell;
    script_current_mesh_path = current_mesh_path;
    script_current_is_exterior = &current_is_exterior;
    script_current_grid_x = &current_grid_x;
    script_current_grid_y = &current_grid_y;
    setup_callbacks();
    scePowerSetClockFrequency(333, 333, 166);
    srand(sceKernelGetSystemTimeLow());
    pspDebugScreenInit();
    input_settings.always_run = 0;
    (void)mw_input_settings_load(INPUT_SETTINGS_PATH, &input_settings);
    mwpsp_input_init();
    mwpsp_input_default_bindings(&input_bindings);
    (void)mwpsp_input_load_bindings(&input_bindings, INPUT_CONFIG_PATH);
    load_hud_colors();
    data_result = load_data(&data_index, &data_header, &index_result, &probe);
    load_dialogue_data();
    load_item_catalog();
    load_container_catalog();
    load_player_data();
    load_script_data();
    /* Opt-in hardware/emulator check for shield blocking. The flag is absent
       in normal play and contains no game data. */
    block_test_mode = file_exists(BLOCK_TEST_FLAG);
    if (block_test_mode
        && mw_inventory_add(&player_inventory, "steel_shield", 1) == 1) {
        snprintf(player_equipped_armor[8],
                 sizeof(player_equipped_armor[8]), "%s", "steel_shield");
        recalculate_player_inventory_weight();
    }
    load_birthsigns();
    preload_magic_records();
    write_boot_log(data_result, index_result, &data_header, &data_index, &probe);
    if (data_result != MW_ESM3_OK)
        draw_status(data_result, index_result, &data_header, &data_index, &probe);
    write_render_log("initializing", 0, current_mesh_path);
    /* The title screen draws over the staged start cell. A save is applied only
       when Load Game is chosen, so New Game never inherits a saved state. */
    loaded_cell = load_cell_with_openmw_pathgrid(&data_index,
        current_cell, current_is_exterior, current_grid_x, current_grid_y,
        current_mesh_path, initial_position, initial_yaw);
    loaded_save = 0;
    if (run_title_menu(&input_bindings) == TITLE_RESULT_LOAD)
        loaded_save = load_saved_game(current_cell, current_mesh_path,
                                      &current_is_exterior, &current_grid_x,
                                      &current_grid_y);
    if (!loaded_save) {
        if (script_vm_ready)
            mw_script_vm_set_global(&script_runtime, "chargenstate", 1.0f);
        character_creation_open = player_data_ready;
        character_creation_confirm_guard = 0.5f;
    }
    write_render_log("ready", loaded_cell, current_mesh_path);

    for (;;) {
        float analog_turn;
        float analog_look;
        float dpad_forward;
        float dpad_strafe;
        float player_move_speed;
        int player_running;
        int conversation_started = 0;
        int speech_dismissed = 0;
        int save_menu_handled = save_menu_open;
        const mw_esm3_cell_ref *door_target = NULL;

        mwpsp_input_read(&pad);
        mw_input_resolve(&pad, &input_bindings, &input_actions);
        if (demo_mode && !player_controls_disabled && !dialogue_active
            && !journal_open && !inventory_open && !container_open
            && !save_menu_open && !character_creation_open && !levelup_open
            && !script_message_active && !player_dead
            && mw_input_action_just_pressed(&input_actions, &previous_actions,
                                             MW_ACTION_ALWAYS_RUN)) {
            input_settings.always_run = !input_settings.always_run;
            (void)mw_input_settings_save(INPUT_SETTINGS_PATH, &input_settings);
        }
        update_script_frame_time();
        if (player_attack_charge_active
            && (player_dead || dialogue_active || journal_open || inventory_open
                || container_open
                || save_menu_open || magic_menu_open || levelup_open
                || character_creation_open
                || script_message_active || player_controls_disabled
                || player_jumping_disabled))
            player_attack_charge_active = 0;
        if (player_dead) {
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_ACCEPT)
                && load_saved_game(current_cell, current_mesh_path,
                                   &current_is_exterior, &current_grid_x,
                                   &current_grid_y)) {
                player_dead = player_stats.health <= 0;
                update_exterior_streaming(current_cell, current_mesh_path,
                                          &current_is_exterior,
                                          &current_grid_x, &current_grid_y);
            }
            if (player_dead)
                mwpsp_room_demo_set_hud_text(
                    "You have been slain.\nCross: Load the last save");
            render_game_frame(script_frame_seconds);
            previous_actions = input_actions;
            continue;
        }
        if (combat_feedback_frames != 0)
            combat_feedback_frames--;
        if (demo_mode) {
            uint32_t doors_start = sceKernelGetSystemTimeLow();
            refresh_interaction_doors(&data_index, current_cell,
                                      current_is_exterior, current_grid_x,
                                      current_grid_y);
            frame_profile_add_section(FRAME_PROFILE_DOORS, doors_start);
        }
        if (script_speech_frames != 0) {
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_ACCEPT)) {
                script_speech_frames = 0;
                speech_dismissed = 1;
            } else {
                script_speech_frames--;
            }
        }
        if (demo_mode && script_vm_ready) {
            uint32_t script_start = sceKernelGetSystemTimeLow();
            script_vm_result = mw_script_vm_tick(&script_runtime, 1024);
            frame_profile_add_section(FRAME_PROFILE_SCRIPT, script_start);
            script_activated_actor[0] = '\0';
            advance_world_clock();
        }
        if (demo_mode && !magic_menu_open)
            advance_player_fatigue();
        if (demo_mode && player_stats_ready && !character_creation_open
            && !magic_menu_open && !save_menu_open
            && !dialogue_active && !journal_open && !inventory_open
            && !container_open && !levelup_open && !script_message_active) {
            (void)mw_magic_active_advance(&player_active_effects, &player_stats,
                                          script_frame_seconds);
            player_dead = player_stats.health <= 0;
        }
        if (demo_mode)
            mwpsp_room_demo_set_debug_input(pad.buttons,
                                             player_controls_disabled);
        if (demo_mode)
            record_frame_profile(pad.buttons, player_controls_disabled);
        if (demo_mode && !dialogue_active && !journal_open && !inventory_open
            && !container_open && !save_menu_open && !character_creation_open
            && !levelup_open && !script_message_active && !player_dead
            && !player_controls_disabled
            && mw_input_action_just_pressed(&input_actions, &previous_actions,
                                           MW_ACTION_TOGGLE_HUD)) {
            hms_visible = !hms_visible;
            mwpsp_room_demo_set_hms_visible(hms_visible);
        }
        if (demo_mode && !dialogue_active && !journal_open && !inventory_open
            && !container_open
            && !save_menu_open && !magic_menu_open
            && !character_creation_open && !levelup_open && !script_message_active) {
            uint32_t hud_start = sceKernelGetSystemTimeLow();
            door_target = update_interaction_hud(
                &data_index, current_cell, current_is_exterior,
                current_grid_x, current_grid_y, &actor_target, &pickup_target,
                &container_target);
            frame_profile_add_section(FRAME_PROFILE_HUD, hud_start);
        } else if (script_message_active) {
            render_script_message();
        } else if (dialogue_active) {
            mwpsp_room_demo_set_hud_text(dialogue_text);
        } else if (journal_open) {
            render_journal();
            mwpsp_room_demo_set_hud_text(dialogue_text);
        } else if (container_open) {
            render_container();
            mwpsp_room_demo_set_hud_text(dialogue_text);
        } else if (inventory_open) {
            render_inventory();
            mwpsp_room_demo_set_hud_text(dialogue_text);
        } else if (save_menu_open) {
            render_save_menu();
        } else if (levelup_open) {
            render_levelup_menu();
        } else if (character_creation_open) {
            render_character_creation();
            mwpsp_room_demo_set_hud_text(dialogue_text);
        }

        if (!save_menu_open && !magic_menu_open && !levelup_open
            && !script_message_active
            && mw_input_action_just_pressed(&input_actions, &previous_actions,
                                            MW_ACTION_GAME_MENU)) {
            journal_open = 0;
            inventory_open = 0;
            container_open = 0;
            if (demo_mode
                && (character_creation_open || player_controls_disabled)) {
                if (!character_creation_open || preview_player_stats()) {
                    if (character_creation_open && character_creation_step == 2
                        && birthsign_count > 0) {
                        snprintf(player_birthsign_id,
                                 sizeof(player_birthsign_id), "%s",
                                 birthsign_records[birthsign_selected].id);
                    } else {
                        player_birthsign_id[0] = '\0';
                    }
                    character_creation_open = 0;
                    learned_spell_count = 0;
                    mw_magic_active_clear(&player_active_effects);
                    skip_unimplemented_intro = 1;
                    player_controls_disabled = 0;
                    player_jumping_disabled = 0;
                    if (script_vm_ready)
                        mw_script_vm_set_global(&script_runtime,
                                                "chargenstate", 0.0f);
                }
            } else if (demo_mode) {
                /* OpenMW opens the game menu from gameplay; keep the world
                   alive behind it so Spells, saves, and rest stay usable. */
                save_menu_open = 1;
                save_menu_selected = 0;
                refresh_save_slots();
                save_menu_message[0] = '\0';
                save_menu_handled = 1;
                render_save_menu();
            } else {
                skip_unimplemented_intro = 0;
                player_controls_disabled = 0;
                player_jumping_disabled = 0;
                strcpy(current_cell, INITIAL_CELL_NAME);
                strcpy(current_mesh_path, INITIAL_CELL_MESH_PATH);
                current_is_exterior = 0;
                current_grid_x = 0;
                current_grid_y = 0;
                dialogue_active = 0;
                demo_mode = 1;
                write_render_log("initializing", 0, current_mesh_path);
                loaded_cell = load_cell_with_openmw_pathgrid(&data_index,
                    current_cell, current_is_exterior, current_grid_x,
                    current_grid_y, current_mesh_path,
                    new_game_position, NEW_GAME_YAW);
                write_render_log("ready", loaded_cell, current_mesh_path);
            }
        }

        if (demo_mode && !dialogue_active && !journal_open && !inventory_open
            && !container_open
            && !character_creation_open && !save_menu_open && !magic_menu_open
            && !levelup_open && !script_message_active
            && mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_MENU)) {
            save_menu_open = 1;
            save_menu_selected = 0;
            refresh_save_slots();
            save_menu_message[0] = '\0';
            save_menu_handled = 1;
            render_save_menu();
        }

        if (demo_mode && save_menu_open) {
            save_menu_handled = 1;
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_FORWARD))
                save_menu_selected = (int)cycle_index((uint32_t)save_menu_selected, 5, -1);
            else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_BACKWARD))
                save_menu_selected = (int)cycle_index((uint32_t)save_menu_selected, 5, 1);
            if ((save_menu_selected == 0 || save_menu_selected == 1)
                && mw_input_action_just_pressed(&input_actions, &previous_actions,
                                                MW_ACTION_MOVE_LEFT))
                select_next_save_slot(-1, save_menu_selected == 0);
            else if ((save_menu_selected == 0 || save_menu_selected == 1)
                     && mw_input_action_just_pressed(&input_actions, &previous_actions,
                                                     MW_ACTION_MOVE_RIGHT))
                select_next_save_slot(1, save_menu_selected == 0);
            else if (save_menu_selected == 3
                && mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_LEFT))
                save_menu_wait_hours = save_menu_wait_hours <= 1
                    ? 24 : save_menu_wait_hours - 1;
            else if (save_menu_selected == 3
                     && mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_RIGHT))
                save_menu_wait_hours = save_menu_wait_hours >= 24
                    ? 1 : save_menu_wait_hours + 1;
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_CANCEL))
                save_menu_open = 0;
            else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_PRIMARY)) {
                if (save_menu_selected == 0) {
                    save_current_game(current_cell, current_mesh_path,
                                      current_is_exterior, current_grid_x,
                                      current_grid_y);
                } else if (save_menu_selected == 1
                           && load_saved_game(current_cell, current_mesh_path,
                                           &current_is_exterior, &current_grid_x,
                                           &current_grid_y)) {
                    update_exterior_streaming(current_cell, current_mesh_path,
                                              &current_is_exterior,
                                              &current_grid_x, &current_grid_y);
                    save_menu_open = 0;
                } else if (save_menu_selected == 2) {
                    rest_player_one_hour(current_is_exterior);
                } else if (save_menu_selected == 3) {
                    wait_player_hours(save_menu_wait_hours);
                } else if (save_menu_selected == 4) {
                    refresh_player_spellbook();
                    magic_selected = 0;
                    magic_message[0] = '\0';
                    magic_menu_open = 1;
                    save_menu_open = 0;
                    render_magic_menu();
                }
            }
            if (save_menu_open) {
                render_save_menu();
                render_game_frame(script_frame_seconds);
            }
        }

        if (save_menu_handled) {
            previous_actions = input_actions;
            continue;
        }

        if (demo_mode && magic_menu_open) {
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_FORWARD))
                magic_selected = cycle_index(magic_selected, player_spell_count, -1);
            else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_BACKWARD))
                magic_selected = cycle_index(magic_selected, player_spell_count, 1);
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_CANCEL)) {
                magic_menu_open = 0;
                magic_message[0] = '\0';
            } else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_PRIMARY)) {
                cast_selected_spell();
            }
            if (magic_menu_open) {
                render_magic_menu();
                render_game_frame(script_frame_seconds);
            }
            previous_actions = input_actions;
            continue;
        }

        if (demo_mode && levelup_open) {
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_FORWARD))
                levelup_attribute_cursor = cycle_index(levelup_attribute_cursor,
                    MW_PLAYER_ATTRIBUTE_COUNT, -1);
            else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_BACKWARD))
                levelup_attribute_cursor = cycle_index(levelup_attribute_cursor,
                    MW_PLAYER_ATTRIBUTE_COUNT, 1);
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_CANCEL)) {
                levelup_open = 0;
                levelup_attribute_choice_count = 0;
            } else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_PRIMARY)) {
                uint32_t i;
                int duplicate = 0;
                for (i = 0; i < levelup_attribute_choice_count; ++i)
                    duplicate |= levelup_attribute_choices[i] == levelup_attribute_cursor;
                if (!duplicate && player_stats.attributes[levelup_attribute_cursor] < 100) {
                    levelup_attribute_choices[levelup_attribute_choice_count++] =
                        levelup_attribute_cursor;
                    if (levelup_attribute_choice_count == 3) {
                        if (mw_player_stats_level_up(&player_stats, &player_data,
                                levelup_attribute_choices)) {
                            levelup_open = 0;
                            levelup_attribute_choice_count = 0;
                        } else {
                            levelup_attribute_choice_count = 0;
                        }
                    }
                }
            }
            if (levelup_open) {
                render_levelup_menu();
                render_game_frame(script_frame_seconds);
            }
            previous_actions = input_actions;
            continue;
        }

        if (demo_mode && script_message_active) {
            if (script_message_just_opened) {
                script_message_just_opened = 0;
            } else {
                if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_FORWARD)
                    && script_message_button_count != 0
                    && script_message_button_selected > 0)
                    script_message_button_selected--;
                else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_BACKWARD)
                         && script_message_button_count != 0
                         && script_message_button_selected + 1
                            < script_message_button_count)
                    script_message_button_selected++;
                if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_ACCEPT)) {
                    script_message_result = (int)script_message_button_selected;
                    script_message_result_ready = 1;
                }
            }
            render_script_message();
            render_game_frame(script_frame_seconds);
            previous_actions = input_actions;
            continue;
        }

        if (demo_mode && !dialogue_active && !inventory_open && !container_open
            && !save_menu_open
            && !character_creation_open
            && mw_input_action_just_pressed(&input_actions, &previous_actions,
                                            MW_ACTION_JOURNAL)) {
            journal_open = !journal_open;
            if (journal_open) {
                journal_selected = journal_entry_count > 0 ? journal_entry_count - 1 : 0;
                render_journal();
                mwpsp_room_demo_set_hud_text(dialogue_text);
            }
        }

        if (demo_mode && !dialogue_active && !journal_open && !container_open
            && !save_menu_open
            && !character_creation_open
            && mw_input_action_just_pressed(&input_actions, &previous_actions,
                                            MW_ACTION_INVENTORY)) {
            inventory_open = 1;
            inventory_selected = 0;
            render_inventory();
            mwpsp_room_demo_set_hud_text(dialogue_text);
        }

        if (demo_mode && character_creation_open) {
            load_birthsigns();
            if (character_creation_confirm_guard > 0.0f)
                character_creation_confirm_guard -= script_frame_seconds;
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_FORWARD)) {
                if (character_creation_step == 0)
                    character_race_index = cycle_index(character_race_index,
                        player_data.race_count, -1);
                else if (character_creation_step == 1)
                    character_class_index = cycle_index(character_class_index,
                        player_data.class_count, -1);
                else if (birthsign_count > 0)
                    birthsign_selected = cycle_index(birthsign_selected,
                        birthsign_count, -1);
                character_preview_valid = 0;
            } else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_BACKWARD)) {
                if (character_creation_step == 0)
                    character_race_index = cycle_index(character_race_index,
                        player_data.race_count, 1);
                else if (character_creation_step == 1)
                    character_class_index = cycle_index(character_class_index,
                        player_data.class_count, 1);
                else if (birthsign_count > 0)
                    birthsign_selected = cycle_index(birthsign_selected,
                        birthsign_count, 1);
                character_preview_valid = 0;
            }
            if (character_creation_step == 0
                && mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_SECONDARY)) {
                character_sex = 1 - character_sex;
                character_preview_valid = 0;
            }
            if (character_creation_step != 0
                && mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_CANCEL))
                --character_creation_step;
            if (character_creation_confirm_guard <= 0.0f
                && (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_ACCEPT)
                || mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_PRIMARY))) {
                if (character_creation_step == 0) {
                    character_creation_step = 1;
                    character_class_index = 0;
                    character_preview_valid = 0;
                    character_creation_confirm_guard = 0.5f;
                    write_chargen_log(1);
                } else if (character_creation_step == 1) {
                    if (birthsign_count > 0) {
                        character_creation_step = 2;
                        character_creation_confirm_guard = 0.5f;
                        if (birthsign_selected >= birthsign_count)
                            birthsign_selected = 0;
                        write_chargen_log(2);
                    } else if (preview_player_stats()) {
                        write_chargen_log(-1);
                        character_creation_open = 0;
                        player_birthsign_id[0] = '\0';
                        learned_spell_count = 0;
                        mw_magic_active_clear(&player_active_effects);
                        skip_unimplemented_intro = 1;
                        player_controls_disabled = 0;
                        player_jumping_disabled = 0;
                        if (script_vm_ready)
                            mw_script_vm_set_global(&script_runtime,
                                                    "chargenstate", 0.0f);
                    }
                } else if (preview_player_stats()) {
                    write_chargen_log(3);
                    snprintf(player_birthsign_id, sizeof(player_birthsign_id),
                             "%s", birthsign_count > 0
                             ? birthsign_records[birthsign_selected].id : "");
                    learned_spell_count = 0;
                    mw_magic_active_clear(&player_active_effects);
                    character_creation_open = 0;
                    skip_unimplemented_intro = 1;
                    player_controls_disabled = 0;
                    player_jumping_disabled = 0;
                    if (script_vm_ready)
                        mw_script_vm_set_global(&script_runtime,
                                                "chargenstate", 0.0f);
                }
            }
            render_character_creation();
            mwpsp_room_demo_set_hud_text(dialogue_text);
            render_game_frame(script_frame_seconds);
        } else if (demo_mode && container_open) {
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_FORWARD)
                && container_selected > 0)
                container_selected--;
            else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_BACKWARD)
                     && active_container_inventory
                     && container_selected + 1 < active_container_inventory->count)
                container_selected++;
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_ACCEPT))
                take_container_item(0);
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_SECONDARY))
                take_container_item(1);
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_CANCEL)) {
                container_open = 0;
                open_container_target = NULL;
                active_container_inventory = NULL;
                active_container_entry = NULL;
            }
            if (container_open) {
                render_container();
                mwpsp_room_demo_set_hud_text(dialogue_text);
            }
            render_game_frame(script_frame_seconds);
        } else if (demo_mode && inventory_open) {
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_FORWARD)
                && inventory_selected > 0)
                inventory_selected--;
            else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_BACKWARD)
                     && inventory_selected + 1 < player_inventory.count)
                inventory_selected++;
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_PRIMARY)
                && inventory_selected < player_inventory.count) {
                const mw_inventory_item *selected =
                    &player_inventory.items[inventory_selected];
                char canonical_id[MW_ITM1_STRING_CAPACITY];
                char item_name[MW_ITM1_STRING_CAPACITY];
                mw_itm1_info info;
                if (item_catalog_ready && player_stats_ready
                    && mw_itm1_find_info(&item_catalog, selected->id,
                        canonical_id, sizeof(canonical_id), item_name,
                        sizeof(item_name), &info) == MW_ITM1_OK
                    && selected->count > 0
                    && strlen(canonical_id) < sizeof(player_equipped_weapon)) {
                    if (info.is_armor) {
                        int32_t type = info.armor_type;
                        int32_t conflict = type == 6 ? 9 : type == 9 ? 6
                            : type == 7 ? 10 : type == 10 ? 7 : -1;
                        if (script_name_equal(player_equipped_armor[type], canonical_id)) {
                            player_equipped_armor[type][0] = '\0';
                            snprintf(inventory_message, sizeof(inventory_message),
                                     "Armor unequipped.");
                        } else {
                            if (conflict >= 0) player_equipped_armor[conflict][0] = '\0';
                            snprintf(player_equipped_armor[type],
                                sizeof(player_equipped_armor[type]), "%s", canonical_id);
                            snprintf(inventory_message, sizeof(inventory_message),
                                     "Armor equipped.");
                        }
                    } else if (info.is_weapon) {
                      if (script_name_equal(player_equipped_weapon, canonical_id)) {
                        player_equipped_weapon[0] = '\0';
                        snprintf(inventory_message, sizeof(inventory_message),
                                 "Weapon unequipped.");
                      } else {
                        memcpy(player_equipped_weapon, canonical_id,
                               strlen(canonical_id) + 1);
                        snprintf(inventory_message, sizeof(inventory_message),
                                 "Weapon equipped.");
                      }
                    } else {
                        snprintf(inventory_message, sizeof(inventory_message),
                                 "Select a weapon or armor to equip.");
                    }
                } else {
                    snprintf(inventory_message, sizeof(inventory_message),
                             "Select a weapon or armor to equip.");
                }
                inventory_name_cached = 0;
            }
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_SECONDARY)
                && inventory_selected < player_inventory.count) {
                const mw_inventory_item *selected =
                    &player_inventory.items[inventory_selected];
                char canonical_id[MW_ITM1_STRING_CAPACITY];
                char item_name[MW_ITM1_STRING_CAPACITY];
                mw_itm1_info info;
                mw_player_stats updated_stats;
                int applied = 0;
                if (item_catalog_ready && player_stats_ready
                    && mw_itm1_find_info(&item_catalog, selected->id,
                        canonical_id, sizeof(canonical_id), item_name,
                        sizeof(item_name), &info) == MW_ITM1_OK
                    && info.effect_count > 0) {
                    updated_stats = player_stats;
                    applied = mw_item_apply_potion(&updated_stats, &info);
                }
                if (applied <= 0) {
                    snprintf(inventory_message, sizeof(inventory_message),
                             "No supported potion effect.");
                } else if (mw_inventory_remove(&player_inventory,
                                                canonical_id, 1) == 1) {
                    player_stats = updated_stats;
                    recalculate_player_inventory_weight();
                    if (inventory_selected >= player_inventory.count
                        && player_inventory.count > 0)
                        inventory_selected = player_inventory.count - 1;
                    inventory_name_cached = 0;
                    snprintf(inventory_message, sizeof(inventory_message),
                             "Potion used.");
                } else {
                    snprintf(inventory_message, sizeof(inventory_message),
                             "Potion is unavailable.");
                }
            }
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_CANCEL))
                inventory_open = 0;
            if (inventory_open) {
                render_inventory();
                mwpsp_room_demo_set_hud_text(dialogue_text);
            }
            render_game_frame(script_frame_seconds);
        } else if (demo_mode && journal_open) {
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_FORWARD)
                && journal_selected > 0)
                journal_selected--;
            else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_BACKWARD)
                     && journal_selected + 1 < journal_entry_count)
                journal_selected++;
            if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_CANCEL))
                journal_open = 0;
            if (journal_open) {
                render_journal();
                mwpsp_room_demo_set_hud_text(dialogue_text);
            }
            render_game_frame(script_frame_seconds);
        } else if (demo_mode) {
            if (mw_input_action_just_pressed(&input_actions, &previous_actions,
                                             MW_ACTION_ACTIVATE)) {
                if (dialogue_active) {
                    if (conversation_goodbye) {
                        dialogue_active = 0;
                        conversation_actor = NULL;
                        conversation_goodbye = 0;
                    } else if (dialogue_screen == 2 && conversation_topic_count > 0) {
                        conversation_choice_count = 0;
                        build_conversation_topic_list(conversation_actor, current_cell);
                        dialogue_screen = 1;
                        if (conversation_topic_count > 0)
                            show_conversation_topics();
                        else {
                            dialogue_active = 0;
                            conversation_actor = NULL;
                        }
                    } else {
                        dialogue_active = 0;
                        conversation_actor = NULL;
                    }
                } else if (!player_controls_disabled) {
                    if (actor_target != NULL) {
                        snprintf(script_activated_actor,
                                 sizeof(script_activated_actor), "%s",
                                 actor_target->id);
                        begin_actor_dialogue(actor_target, current_cell);
                        conversation_started = 1;
                    } else if (door_target != NULL) {
                        try_activate_door(&data_index, current_cell, current_mesh_path,
                                          &current_is_exterior,
                                          &current_grid_x, &current_grid_y,
                                          door_target);
                        write_render_log("ready", 1, current_mesh_path);
                    } else if (actor_target == NULL && pickup_target == NULL
                               && container_target != NULL
                               && open_container(container_target, current_cell)) {
                        render_container();
                        mwpsp_room_demo_set_hud_text(dialogue_text);
                    }
                }
            }
            if (dialogue_active) {
                if (!conversation_started && dialogue_screen == 1) {
                    if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_FORWARD)
                        && conversation_topic_selected > 0) {
                        conversation_topic_selected--;
                        show_conversation_topics();
                    } else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_BACKWARD)
                               && conversation_topic_selected + 1 < conversation_topic_count) {
                        conversation_topic_selected++;
                        show_conversation_topics();
                    }
                    if (mw_input_action_just_pressed(
                            &input_actions, &previous_actions,
                            MW_ACTION_ACTIVATE)) {
                        if (conversation_topic_selected < conversation_topic_count
                            && conversation_topics[conversation_topic_selected]
                                == CONVERSATION_PAY_FINE_TOPIC)
                            pay_guard_fine();
                        else {
                            dialogue_screen = 2;
                            show_topic_response(current_cell);
                        }
                    }
                } else if (dialogue_screen == 2 && conversation_choice_count > 0) {
                    if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_FORWARD)
                        && conversation_choice_selected > 0) {
                        conversation_choice_selected--;
                        render_conversation_response();
                    } else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_MOVE_BACKWARD)
                               && conversation_choice_selected + 1 < conversation_choice_count) {
                        conversation_choice_selected++;
                        render_conversation_response();
                    }
                    if (mw_input_action_just_pressed(
                            &input_actions, &previous_actions,
                            MW_ACTION_ACTIVATE)) {
                        int32_t choice = conversation_choices[conversation_choice_selected].value;
                        show_topic_response_choice(current_cell, choice);
                    }
                }
                mwpsp_room_demo_set_hud_text(dialogue_text);
            } else {
                if (player_attack_charge_active
                    && (player_controls_disabled || player_jumping_disabled
                        || speech_dismissed || inventory_open || container_open
                        || journal_open
                        || save_menu_open || levelup_open || character_creation_open
                        || script_message_active))
                    player_attack_charge_active = 0;
                if (player_attack_charge_active
                    && mw_input_action_is_active(&input_actions,
                                                 MW_ACTION_USE)) {
                    float elapsed = script_frame_seconds > 0.1f
                        ? 0.1f : script_frame_seconds;
                    player_attack_charge = mw_combat_charge_advance(
                        player_attack_charge, elapsed, player_attack_charge_speed);
                } else if (player_attack_charge_active) {
                    interaction_actor *charge_target =
                        find_interaction_actor_by_reference(
                            player_attack_charge_content_file,
                            player_attack_charge_reference);
                    player_attack_charge_active = 0;
                    if (charge_target != NULL)
                        player_unarmed_attack(charge_target,
                            player_attack_move_forward, player_attack_move_strafe,
                            fmaxf(0.1f, player_attack_charge));
                }
                if (!player_controls_disabled && !player_jumping_disabled
                    && !speech_dismissed
                    && (mw_input_action_just_pressed(&input_actions,
                                                     &previous_actions,
                                                     MW_ACTION_USE)
                        || mw_input_action_just_pressed(&input_actions,
                                                       &previous_actions,
                                                       MW_ACTION_JUMP))
                    && !player_attack_charge_active) {
                    float attack_forward = mw_input_action_is_active(
                        &input_actions, MW_ACTION_MOVE_FORWARD) ? 1.0f
                        : (mw_input_action_is_active(&input_actions,
                            MW_ACTION_MOVE_BACKWARD) ? -1.0f : 0.0f);
                    float attack_strafe = mw_input_action_is_active(
                        &input_actions, MW_ACTION_MOVE_RIGHT) ? 1.0f
                        : (mw_input_action_is_active(&input_actions,
                            MW_ACTION_MOVE_LEFT) ? -1.0f : 0.0f);
                    int use_pressed = mw_input_action_just_pressed(
                        &input_actions, &previous_actions, MW_ACTION_USE);
                    int jump_pressed = mw_input_action_just_pressed(
                        &input_actions, &previous_actions, MW_ACTION_JUMP);
                    int attacked = 0;
                    if (use_pressed && actor_target != NULL) {
                        player_attack_charge_active = 1;
                        player_attack_charge_reference =
                            actor_target->reference.reference_number;
                        player_attack_charge_content_file =
                            actor_target->reference.content_file_index;
                        player_attack_charge = 0.0f;
                        player_attack_charge_speed = player_attack_weapon_speed();
                        player_attack_move_forward = attack_forward;
                        player_attack_move_strafe = attack_strafe;
                        attacked = 1;
                    } else if (use_pressed && pickup_target != NULL) {
                        attacked = player_take_pickup(pickup_target);
                    }
                    int swimming = mwpsp_room_demo_is_swimming();
                    float encumbrance = player_normalized_encumbrance();
                    float fatigue_ratio = player_stats.fatigue_max > 0
                        ? (float)player_stats.fatigue / (float)player_stats.fatigue_max
                        : 1.0f;
                    float fatigue_term = player_data.fatigue_term_base
                        - player_data.fatigue_term_mult * (1.0f - fatigue_ratio);
                    int jumping_running = !player_controls_disabled
                        && mw_input_action_is_active(&input_actions,
                                                     MW_ACTION_RUN);
                    float jump_speed = 240.0f;
                    float air_control = mw_player_stats_jump_air_control(
                        &player_stats, player_data.jump_move_base,
                        player_data.jump_move_mult);
                    if (!swimming && player_stats_ready)
                        jump_speed = mw_player_stats_jump_speed(&player_stats,
                            encumbrance, jumping_running, 0.0f, fatigue_term,
                            player_data.jump_acrobatics_base,
                            player_data.jump_acro_multiplier,
                            player_data.jump_encumbrance_base,
                            player_data.jump_encumbrance_multiplier,
                            player_data.jump_run_multiplier);
                    if (jump_pressed && !attacked && player_stats_ready
                        && encumbrance <= 1.0f
                        && mwpsp_room_demo_jump(jump_speed, air_control) && !swimming) {
                        mw_player_stats_apply_fatigue_cost(&player_stats,
                            player_data.fatigue_jump_base,
                            player_data.fatigue_jump_mult, encumbrance,
                            &player_fatigue_fraction);
                        mw_player_stats_use_skill(&player_stats, &player_data,
                                                  20, 0, 1.0f);
                    }
                }
                analog_turn = player_controls_disabled
                    ? 0.0f : (mw_input_action_value(&input_actions,
                        MW_ACTION_LOOK_LEFT_RIGHT) - 0.5f) * 2.0f;
                analog_look = player_controls_disabled
                    ? 0.0f : (mw_input_action_value(&input_actions,
                        MW_ACTION_LOOK_UP_DOWN) - 0.5f) * 2.0f;
                if (analog_turn > -0.12f && analog_turn < 0.12f) analog_turn = 0.0f;
                if (analog_look > -0.12f && analog_look < 0.12f) analog_look = 0.0f;
                dpad_forward = player_controls_disabled ? 0.0f
                    : mw_input_action_axis(&input_actions,
                        MW_ACTION_MOVE_FORWARD, MW_ACTION_MOVE_BACKWARD);
                dpad_strafe = player_controls_disabled ? 0.0f
                    : mw_input_action_axis(&input_actions,
                        MW_ACTION_MOVE_RIGHT, MW_ACTION_MOVE_LEFT);
                player_running = !player_controls_disabled
                    && (mw_input_action_is_active(&input_actions,
                                                  MW_ACTION_RUN)
                        != input_settings.always_run);
                {
                    int swimming_before_move = mwpsp_room_demo_is_swimming();
                    float encumbrance = player_normalized_encumbrance();
                    int analog_movement =
                        mw_input_action_has_axis_binding(&input_bindings,
                            MW_ACTION_MOVE_FORWARD)
                        || mw_input_action_has_axis_binding(&input_bindings,
                            MW_ACTION_MOVE_BACKWARD)
                        || mw_input_action_has_axis_binding(&input_bindings,
                            MW_ACTION_MOVE_LEFT)
                        || mw_input_action_has_axis_binding(&input_bindings,
                            MW_ACTION_MOVE_RIGHT);
                    if (analog_movement
                        && (dpad_forward != 0.0f || dpad_strafe != 0.0f)) {
                        int force_run = swimming_before_move
                            || !mwpsp_room_demo_is_on_ground()
                            || mw_input_action_is_active(&input_actions,
                                                        MW_ACTION_SNEAK);
                        float walk_speed = player_stats_ready
                            ? mw_player_stats_movement_speed(&player_stats, 0,
                                player_data.min_walk_speed,
                                player_data.max_walk_speed,
                                player_data.base_run_multiplier,
                                player_data.athletics_run_bonus, encumbrance,
                                player_data.encumbered_move_effect)
                            : 120.0f;
                        float run_speed = player_stats_ready
                            ? mw_player_stats_movement_speed(&player_stats, 1,
                                player_data.min_walk_speed,
                                player_data.max_walk_speed,
                                player_data.base_run_multiplier,
                                player_data.athletics_run_bonus, encumbrance,
                                player_data.encumbered_move_effect)
                            : walk_speed;
                        float walk_run_ratio = run_speed > 0.0f
                            ? walk_speed / run_speed : 1.0f;
                        mw_input_remap_controller_movement(&dpad_forward,
                            &dpad_strafe, walk_run_ratio, force_run,
                            &player_running);
                    }
                    player_move_speed = player_stats_ready
                        ? mw_player_stats_movement_speed(&player_stats, player_running,
                            player_data.min_walk_speed, player_data.max_walk_speed,
                            player_data.base_run_multiplier,
                            player_data.athletics_run_bonus, encumbrance,
                            player_data.encumbered_move_effect)
                        : 120.0f;
                    if (player_stats_ready && swimming_before_move)
                        player_move_speed *= player_data.swim_run_base
                            + 0.01f * (float)player_stats.skills[8]
                                * player_data.swim_run_athletics_mult;
                    mw_input_normalize_movement(&dpad_forward, &dpad_strafe);
                    if (player_stats_ready)
                        mw_player_stats_apply_run_fatigue(&player_stats,
                            player_running && !swimming_before_move,
                            script_frame_seconds > 0.1f ? 0.1f : script_frame_seconds,
                            sqrtf(dpad_forward * dpad_forward
                                  + dpad_strafe * dpad_strafe),
                            encumbrance, player_data.fatigue_run_base,
                            player_data.fatigue_run_mult,
                            &player_fatigue_fraction);
                    if (player_stats_ready && player_running && !swimming_before_move
                        && dpad_forward != 0.0f && encumbrance <= 1.0f)
                        mw_player_stats_use_skill(&player_stats, &player_data,
                            8, 0, script_frame_seconds > 0.1f
                                ? 0.1f : script_frame_seconds);
                }
                mwpsp_room_demo_look(-analog_look * 2.1f, script_frame_seconds);
                update_exterior_streaming(current_cell, current_mesh_path,
                                          &current_is_exterior,
                                          &current_grid_x, &current_grid_y);
                mwpsp_room_demo_move(dpad_forward * player_move_speed,
                                     analog_turn * 2.1f,
                                     dpad_strafe * player_move_speed,
                                     script_frame_seconds);
                if (player_stats_ready && mwpsp_room_demo_is_swimming()) {
                    float movement = sqrtf(dpad_forward * dpad_forward
                                           + dpad_strafe * dpad_strafe);
                    float duration = script_frame_seconds > 0.1f
                        ? 0.1f : script_frame_seconds;
                    if (movement > 0.2f) {
                        mw_player_stats_use_skill(&player_stats, &player_data,
                                                  8, 1, duration);
                        mw_player_stats_apply_movement_fatigue(&player_stats,
                            duration, movement,
                            player_normalized_encumbrance(),
                            movement > 0.75f
                                ? player_data.fatigue_swim_run_base
                                : player_data.fatigue_swim_walk_base,
                            movement > 0.75f
                                ? player_data.fatigue_swim_run_mult
                                : player_data.fatigue_swim_walk_mult,
                            &player_fatigue_fraction);
                    }
                }
                {
                    float fall = mwpsp_room_demo_take_landed_fall();
                    float damage = mw_player_fall_damage(
                        fall, player_stats.skills[20], 0.0f);
                    if (damage > 0.0f && player_stats_ready) {
                        float fatigue = mw_combat_fatigue_term(
                            player_stats.fatigue, player_stats.fatigue_max);
                        int32_t health_damage = (int32_t)roundf(
                            damage * (1.0f - 0.25f * fatigue));
                        if (health_damage < 0) health_damage = 0;
                        player_stats.health -= health_damage;
                        if (player_stats.health <= 0) {
                            player_stats.health = 0;
                            player_dead = 1;
                        }
                        if (damage <= player_stats.skills[20] * fatigue)
                            mw_player_stats_use_skill(&player_stats, &player_data,
                                20, 1, 1.0f);
                    }
                }
                update_exterior_streaming(current_cell, current_mesh_path,
                                          &current_is_exterior,
                                          &current_grid_x, &current_grid_y);
                door_target = update_interaction_hud(
                    &data_index, current_cell, current_is_exterior,
                    current_grid_x, current_grid_y, &actor_target, &pickup_target,
                    &container_target);
                player_block_moving_forward =
                    mw_input_action_value(&input_actions,
                        MW_ACTION_MOVE_FORWARD) > 0.01f;
                update_hostile_actor_ai(script_frame_seconds);
            }
            render_game_frame(script_frame_seconds);
        } else if (mw_input_action_just_pressed(&input_actions, &previous_actions, MW_ACTION_UI_ACCEPT)) {
            data_result = load_data(&data_index, &data_header, &index_result, &probe);
            load_dialogue_data();
            load_item_catalog();
            load_container_catalog();
            load_script_data();
            write_boot_log(data_result, index_result, &data_header, &data_index, &probe);
            draw_status(data_result, index_result, &data_header, &data_index, &probe);
        }


        previous_actions = input_actions;
        if (!demo_mode) sceDisplayWaitVblankStart();
    }

    return 0;
}
