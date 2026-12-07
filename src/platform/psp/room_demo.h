#ifndef MWPSP_ROOM_DEMO_H
#define MWPSP_ROOM_DEMO_H

#include <stdint.h>
#include "components/esm3/reader.h"

#define MWPSP_TEXTURE_PATH_CAPACITY 256

struct mw_pathgrid;

#define MWPSP_EXTERIOR_EAST 0x01u
#define MWPSP_EXTERIOR_WEST 0x02u
#define MWPSP_EXTERIOR_NORTH 0x04u
#define MWPSP_EXTERIOR_SOUTH 0x08u
#define MWPSP_EXTERIOR_NORTH_EAST 0x10u
#define MWPSP_EXTERIOR_NORTH_WEST 0x20u
#define MWPSP_EXTERIOR_SOUTH_EAST 0x40u
#define MWPSP_EXTERIOR_SOUTH_WEST 0x80u

#define MWPSP_ACTOR_ID_CAPACITY 256

typedef struct mwpsp_actor_save_state {
    uint32_t reference_number;
    uint32_t content_file_index;
    char id[MWPSP_ACTOR_ID_CAPACITY];
    float position[3];
    float rotation[3];
    float travel_target[3];
    int32_t traveling;
    int32_t disabled;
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
} mwpsp_actor_save_state;

typedef struct mwpsp_cell_mesh_profile {
    uint32_t nri_us;
    uint32_t placed_lookup_us;
    uint32_t placed_lookups;
    uint32_t pms_us;
    uint32_t native_models;
    uint32_t native_instances;
    uint32_t unresolved_placements;
    uint32_t rejected_placements;
    int native_scene;
    int native_from_cell;
} mwpsp_cell_mesh_profile;

void mwpsp_room_demo_get_cell_mesh_profile(mwpsp_cell_mesh_profile *profile);

typedef struct mwpsp_render_profile {
    uint32_t draw_calls;
    uint32_t triangles;
    uint32_t submit_us;
    uint32_t ge_wait_us;
    uint32_t vblank_wait_us;
} mwpsp_render_profile;

/* Minimal PSP GE first-person renderer used to validate the 3D/input path. */
int mwpsp_room_demo_init(const char *mesh_path);
int mwpsp_room_demo_init_at(const char *mesh_path,
                            const float morrowind_position[3],
                            float yaw);
int mwpsp_room_demo_load_cell_at(const char *mesh_path,
                                 const float morrowind_position[3],
                                 float yaw);
/* Transfers ownership of a heap-backed parsed OpenMW pathgrid to the next cell load. */
void mwpsp_room_demo_set_next_pathgrid(struct mw_pathgrid *pathgrid);
/* Applies the active load-order CELL merge to matching NRI1 static references. */
int mwpsp_room_demo_set_next_references(
    const mw_esm3_cell_ref *references, uint32_t reference_count,
    const mw_esm3_index *content_index);
int mwpsp_room_demo_set_next_land(int32_t grid_x, int32_t grid_y,
                                  const float *heights,
                                  const uint16_t *textures,
                                  const char texture_paths
                                      [MW_ESM3_LAND_TEXTURE_COUNT]
                                      [MWPSP_TEXTURE_PATH_CAPACITY],
                                  const uint8_t *colors,
                                  uint32_t plugin_index);
int mwpsp_room_demo_land_texture_at(unsigned int tile_x, unsigned int tile_y,
                                   uint16_t *texture_index,
                                   uint32_t *plugin_index);
void mwpsp_room_demo_get_position(float morrowind_position[3], float *yaw);
void mwpsp_room_demo_get_view_ray(float origin[3], float direction[3]);
int mwpsp_room_demo_raycast(const float origin[3], const float direction[3],
                            float max_distance, float *hit_distance,
                            uint32_t *owner_identity,
                            int *owner_identity_available);
int mwpsp_room_demo_static_reference_bounds(uint32_t content_file_index,
                                            uint32_t reference_number,
                                            float center[3], float *radius);
int mwpsp_room_demo_static_reference_ray_hit(uint32_t content_file_index,
                                             uint32_t reference_number,
                                             const float origin[3],
                                             const float direction[3],
                                             float max_distance,
                                             float *hit_distance);
/* Actor ray result: 1 hit, -1 loaded mesh miss, 0 mesh unavailable. */
int mwpsp_room_demo_actor_reference_ray_hit(uint32_t content_file_index,
                                            uint32_t reference_number,
                                            const float origin[3],
                                            const float direction[3],
                                            float max_distance,
                                            float *hit_distance);
void mwpsp_room_demo_set_position(const float morrowind_position[3], float yaw);
int mwpsp_room_demo_actor_get_position(const char *actor_id,
                                       float morrowind_position[3]);
int mwpsp_room_demo_actor_get_position_by_reference(
    uint32_t content_file_index, uint32_t reference_number,
    float morrowind_position[3]);
int mwpsp_room_demo_actor_travel(const char *actor_id,
                                 const float destination[3]);
int mwpsp_room_demo_actor_travel_by_reference(
    uint32_t content_file_index, uint32_t reference_number,
    const float destination[3]);
int mwpsp_room_demo_actor_wander(const char *actor_id, float distance,
                                 float duration, int time_of_day);
unsigned int mwpsp_room_demo_actor_count(void);
int mwpsp_room_demo_actor_state(unsigned int index, mwpsp_actor_save_state *state);
int mwpsp_room_demo_actor_restore(const mwpsp_actor_save_state *state);
int mwpsp_room_demo_actor_set_disabled(const char *actor_id, int disabled);
int mwpsp_room_demo_actor_get_disabled(const char *actor_id, int *disabled);
int mwpsp_room_demo_actor_set_disabled_by_reference(
    uint32_t content_file_index, uint32_t reference_number, int disabled);
int mwpsp_room_demo_actor_get_disabled_by_reference(
    uint32_t content_file_index, uint32_t reference_number, int *disabled);
int mwpsp_room_demo_has_collision(void);
unsigned int mwpsp_room_demo_texture_count(void);
unsigned int mwpsp_room_demo_texture_failure_count(void);
unsigned int mwpsp_room_demo_texture_failure_reason(void);
unsigned int mwpsp_room_demo_pms_failure_reason(void);
const char *mwpsp_room_demo_texture_failure_path(void);
void mwpsp_room_demo_frame(float frame_seconds);
void mwpsp_room_demo_title_frame(const char *const names[], unsigned int count,
                                 unsigned int selected, const char *message);
void mwpsp_room_demo_set_game_time_scale(float time_scale);
void mwpsp_room_demo_advance_game_hours(float hours);
void mwpsp_room_demo_get_render_profile(mwpsp_render_profile *profile);
void mwpsp_room_demo_shutdown(void);
void mwpsp_room_demo_move(float forward_rate, float turn_rate,
                          float strafe_rate, float frame_seconds);
float mwpsp_room_demo_take_landed_fall(void);
int mwpsp_room_demo_jump(float vertical_speed, float air_control);
int mwpsp_room_demo_is_swimming(void);
int mwpsp_room_demo_is_on_ground(void);
void mwpsp_room_demo_look(float pitch_rate, float frame_seconds);
void mwpsp_room_demo_set_exterior_limits(int enabled, int grid_x, int grid_y,
                                         unsigned int available_neighbors);
void mwpsp_room_demo_set_hud_text(const char *text);
void mwpsp_room_demo_set_cell_name(const char *name);
void mwpsp_room_demo_set_weapon_spell(const char *weapon, const char *spell);
void mwpsp_room_demo_set_hms_visible(int visible);
void mwpsp_room_demo_set_hud_colors(const uint8_t rgb[9]);
void mwpsp_room_demo_set_hud_stats(int32_t health, int32_t health_max,
                                   int32_t magicka, int32_t magicka_max,
                                   int32_t fatigue, int32_t fatigue_max);
void mwpsp_room_demo_set_hud_crosshair_visible(int visible);
void mwpsp_room_demo_set_debug_input(uint32_t buttons, int controls_locked);
int mwpsp_room_demo_line_of_sight(const float from_morrowind[3],
                                  const float to_morrowind[3]);

#endif
