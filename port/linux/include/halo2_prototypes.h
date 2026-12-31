/*
HALO2_PROTOTYPES.H

(port) Halo 2 mode: the functions Project Ark's moved code calls across
units without a prototype in scope there (Ark has them in its headers).
The i686 calls were wrong without one: a real argument went as a double
(the arguments after it shifted - physics_update_with_forces read 1.0's
high word as a pointer), a real result was read from eax, a boolean's from
all of eax. Base C types: this is read before cseries.h (real float,
boolean/byte unsigned char). Included by halo2_hooks.h with the mode only.
*/

#ifndef HALO2_PROTOTYPES_H
#define HALO2_PROTOTYPES_H

struct damage_data;
struct mass_point_datum;
struct scenario_object_datum;
struct sound_location;
union real_point3d;
union real_vector3d;

/* (actors.c) */
unsigned char actor_set_active(long actor_index, unsigned char active);
/* (h2_engine_stubs.c) */
unsigned char ai_globals_dialogue_triggers_are_enabled(void);
/* (h2_engine_stubs.c) */
unsigned char cache_files_precache_copy_progress(char *map_name, long map_name_size, float *progress);
/* (h2_port_stubs.c) */
int config_write_real(const char *name, double value);
/* (h2_port_stubs.c) */
unsigned char game_state_persistent_storage_exists(void);
/* (game_allegiance.c) */
unsigned char game_team_is_enemy(short our_team_index, short other_team_index);
/* (h2_ai.c) */
unsigned char h2_ai_actors_always_active(void);
/* (halo2_mode.c: main.c's harness) whether Halo 2's own main menu scene is up */
int halo2_mode_menu_scene(void);
/* (h2_cinematics.c: camera_scripting.c's scripted camera update) */
unsigned char h2_cinematics_camera_frame(union real_point3d *position, union real_vector3d *forward, union real_vector3d *up, float *field_of_view);
/* (h2_ai.c) */
unsigned char h2_ai_behaviour_enabled(long actor_index, short behaviour);
/* (h2_ai_budget.c) */
unsigned char h2_ai_budget_active(void);
/* (h2_ai_budget.c) */
unsigned char h2_ai_budget_prop_slot(long actor_index);
/* (h2_ai.c) */
unsigned char h2_ai_encounter_relocate(long encounter_index);
/* (h2_ai.c) */
unsigned char h2_ai_running(void);
/* (h2_campaign.c) */
unsigned char h2_campaign_placement_bsps(struct scenario_object_datum const *placement, unsigned short *bsps);
/* (h2_campaign.c, h2-play3) */
unsigned char h2_campaign_instance_off_bsp(struct scenario_object_datum const *placement, long definition_index, short structure_bsp_index);
/* (h2_campaign.c, h2-play3) */
struct location;
void h2_instance_location_fallback(long object_index, struct location *location);
/* (h2_collision_damage.c) */
void h2_collision_damage_ground(long object_index, short mass_point_index, float normal_velocity, union real_vector3d const *from_origin, union real_vector3d const *normal);
/* (h2_collision_damage.c) */
void h2_collision_damage_pair(long object_index, float mass, long other_object_index, float other_mass, float closing_speed);
/* (h2_collision_damage.c) */
void h2_collision_damage_sweep(long object_index, long other_object_index, float delta_v, union real_point3d const *point, union real_vector3d const *normal);
/* (h2_damage.c) */
void h2_damage_body_damaged(long object_index, float damage);
/* (h2_damage.c) */
unsigned char h2_damage_rider_child_seat(long rider_index);
/* (h2_damage.c) */
float h2_damage_rider_transfer_scale(long definition_index, long rider_index, union real_point3d const *origin);
/* (h2_damage.c) */
unsigned char h2_damage_vehicle_hold(long vehicle_index);
/* (h2_dialogue.c) */
unsigned char h2_dialogue_communication(short communication_type, long subject, long cause, short hostility, short damage_category);
/* (h2_dialogue.c) */
unsigned char h2_dialogue_damage(long unit_index, unsigned char died, unsigned char died_instantly, short damage_category, long responsible_unit_index, unsigned char *spoke);
/* (h2_item_physics.c) */
unsigned char h2_item_physics_level(void);
/* (h2_item_physics.c) */
float h2_item_spin_per_tick(float radians_per_second);
/* (h2_lighting.c) */
void h2_lighting_object_lightmap_color(float color[3]);
/* (h2_lighting.c) */
float const *h2_light_flare_color(void const *light_definition, float intensity, float scale, float const *color);
unsigned char h2_lens_flare_not_first_person(void const *lens_flare_definition);
float h2_lens_reflection_animation(unsigned short flags, float value, void const *lower, void const *upper);
void h2_lens_reflection_tint(unsigned short flags, unsigned long light_color, float rgb[3]);
unsigned char h2_lighting_object_reject(float const light[3]);
/* (h2_object_lighting.c) */
unsigned char h2_lighting_surface_at_point(union real_point3d const *point, short *lightmap_index, short *material_index,
	long *surface_index, float *s, float *t);
/* (h2_item_physics.c) */
unsigned char h2_projectile_bounce_stops(float speed_squared);
/* (h2_skulls.c) */
unsigned char h2_skull_on(short skull);
/* (h2_skulls.c) */
float h2_skulls_vitality_scale(long object_index);
/* (h2_vehicle_physics.c) */
unsigned char h2_vehicle_physics_child_part(long vehicle_index, short node_index);
/* (h3_level.c) */
unsigned char h3_level_image_encode(unsigned char *rgba, unsigned long w, unsigned long h, unsigned char **out, unsigned long *out_size, unsigned short *format, unsigned short *mipmaps);
/* (h3_level.c) */
unsigned char h3_level_odst(void);
/* (hs.c) */
unsigned char hs_function_allowed_in_map_scripts(short function_index);
/* (hud_nav_points.c) */
short hud_get_nav_point_render_type(short local_player_index, union real_point3d const *head, union real_point3d const *position, long reference_object_index);
/* (h2_engine_stubs.c) */
long object_impulse_sound_new_gain(long object_index, long definition_index, short node_index, union real_point3d const *position, union real_vector3d const *forward, float scale, float gain);
/* (h2_engine_stubs.c) */
unsigned char object_region_damage_get(long object_index, short region_index);
/* (h2_engine_stubs.c) */
unsigned char object_region_permutation_get(long object_index, short region_index);
/* (physics.c) */
void physics_update_with_forces(long object_index, struct mass_point_datum *mass_points, unsigned long passive_mass_points, unsigned long touching_mass_points, float hull_friction, union real_vector3d const *force, union real_vector3d const *torque);
/* (h2_engine_stubs.c) */
unsigned char ragdolls_object_has_pose(long object_index);
/* (rasterizer_xbox_active_camouflage.c) */
unsigned char rasterizer_distortion_available(void);
/* (h2_engine_stubs.c) */
unsigned char tag_validate_pack_tags(void *tag_header, long size, unsigned long file_offset, unsigned long file_size, char const *name, long *corrections);
/* (h2_engine_stubs.c) */
long unattached_impulse_sound_new_gain(long definition_index, struct sound_location const *location, float scale, float gain);
/* (h2_engine_stubs.c) */
long unspatialized_impulse_sound_new_gain(long definition_index, float scale, float gain);

/* (h2_rules.c: the engine's hooks ask it) */
unsigned char h2_rules_level(void);

/* (Halo 3 mode: the engine's hooks into Project Ark's Halo 3 units, at the
ends of scenario.c and the like) */
struct scenario_structure_bsp_reference;
unsigned char scenario_structure_bsp_load_halo3(struct scenario_structure_bsp_reference *reference);
void scenario_structure_bsp_leaving_halo3(short to);
void scenario_structure_bsp_loaded_halo3(void);
unsigned char halo3_mode_active(void);
/* (units.c's end: Halo 2's boarding) */
struct unit_seat;
unsigned char h2_boarding_rules(void);
float unit_seat_entry_radius_h2(struct unit_seat const *seat);
short unit_seat_boarding_seat_nearest(long unit_index, long vehicle_index, short seat_index);
long unit_seat_occupant(long vehicle_index, short seat_index);
unsigned char halo2_mode_active(void);

/* (the 64-bit builds: what the mode's units and the engine's Halo 2 hooks
call without a prototype in scope, which the 32-bit build let pass - on a
64-bit build a pointer result read as an int loses its high half) */
struct real_matrix4x3;
struct real_orientation;
struct render_camera;
struct render_frustum;
struct vertex_buffer;
struct network_game_server;
struct h2_weapon_fields;
union real_point2d;
unsigned char actor_action_test_grenade(long actor_index);
void cinematic_show_letterbox_immediate(unsigned char show);
long config_integer(const char *name);
int config_write_integer(const char *name, long value);
void custom_render_nav_point(short local_player_index, union real_point3d const *position, short nav_index,
	short waypoint_type);
void h2_ai_actors_activation_by_location(void);
void h2_ai_behaviour_voice(long unit_index, char const *vocalization);
void h2_damage_body_update(long object_index);
void h2_damage_transferring(unsigned char transferring);
void h2_dialogue_speech_notified(long unit_index, short vocalization_type);
long h2_dialogue_speech_play(long unit_index, short vocalization_type, float *seconds);
void h2_emblem_net_client_tick(void);
unsigned short h2_emblem_net_entry_size(void);
void h2_emblem_net_handle(void const *entries, short count, long machine_index);
void h2_dual_wield_network_host_tick(void);
void h2_dual_wield_network_handle(void const *entries, short count, long machine_index);
unsigned short h2_dual_wield_network_entry_size(void);
void h2_emblem_net_host_tick(void);
void h2_emblem_net_send_all(long machine_index);
/* (Halo 3 mode: halo2/h3_appearance.c) */
unsigned short h3_appearance_net_entry_size(void);
void h3_appearance_net_host_tick(void);
void h3_appearance_net_client_tick(void);
void h3_appearance_net_send_all(long machine_index);
void h3_appearance_net_handle(void const *entries, short count, long machine_index);
/* (Halo 3 mode: halo2/h3_equipment.c, the level's equipment as the host has it) */
unsigned short h3_equipment_net_entry_size(void);
void h3_equipment_net_host_tick(void);
void h3_equipment_net_send_all(long machine_index);
void h3_equipment_net_handle(void const *entries, short count, long machine_index);
/* (Halo 3 mode: halo2/h3_host_migration.c, network.host_migration) */
unsigned short h3_host_migration_entry_size(void);
void h3_host_migration_host_tick(void);
void h3_host_migration_client_tick(void);
void h3_host_migration_handle(void const *entries, short count, long machine_index);
/* forge/game/forge_network.inc (Halo 3 mode: Forge with more than one machine) */
unsigned short forge_network_entry_size(void);
void forge_network_host_tick(void);
void forge_network_send_all(long machine_index);
void forge_network_handle(void const *entries, short count, long machine_index);
unsigned char h3_host_migration_host_lost(void);
struct network_game_server_client_machine;
unsigned char h3_host_migration_rejoin_message(struct network_game_server_client_machine *machine, void const *message, long size);
void h2_hud_nav_point_tint(long rgb);
void h2_hud_nav_point_goal(long viewer_player_index, long subject_player_index);
void h2_lighting_object_type(short type);
unsigned short h2_medals_network_entry_size(void);
void h2_medals_network_handle(void const *entries, short count, long machine_index);
void h2_medals_network_send_all(long machine_index);
void h2_medals_network_send(unsigned char refresh);
struct h2_weapon_fields const *h2_weapon_fields_get(long definition_index);
unsigned char *h3_level_bump_p8_make(unsigned char const *rgba, unsigned long w, unsigned long h, unsigned long *size,
	unsigned short *mipmaps);
unsigned char h3_level_direct_loaded(void);
unsigned char h3_menu_subtitles_shown(void);
void halo_menus_file_free(unsigned char *data);
unsigned char *halo_packs_file_read(char const *path, unsigned long *size);
void main_save_map_nonsafe(void);
void matrix4x3_multiply_orientation(struct real_matrix4x3 const *parent, struct real_orientation const *orientation,
	struct real_matrix4x3 *result);
void menu_scene_spartan_color(short color_index);
void menu_scene_spartan_hide(void);
int menu_scene_spartan_show(char const *camera, char const *placement, short color_index);
unsigned char network_game_server_send_game_data_pregame(struct network_game_server *server);
unsigned char *physical_memory_tag_cache_relocation_bits(void);
/* (ragdolls_props.c, h2_jolt_hull.c: a Halo 2 level's physics props and rigid hulls) */
void h2_jolt_hulls_tick(void);
long ragdolls_props_made_by_name(long object_index);
void ragdolls_props_map_left(void);
void ragdolls_props_map_loaded(char const *map_name);
unsigned short ragdolls_props_network_entry_size(void);
void ragdolls_props_network_handle_states(void const *entries, short count);
void ragdolls_props_network_host_tick(void);
void h3_objphys_network_host_tick(void);
void ragdolls_props_note_area_damage(long object_index, struct damage_data const *damage);
void ragdolls_props_note_damage(long object_index, struct damage_data const *damage);
void ragdolls_props_note_struck_node(long object_index, short node_index);
void ragdolls_props_note_surface_broken(union real_point3d const *centre, float radius);
void ragdolls_props_reset(void);
void ragdolls_props_swing_nodes_apply(long object_index);
void ragdolls_props_tick(void);
void physics_hull_move(long object_index, union real_point3d const *to, union real_vector3d const *to_forward,
	union real_vector3d const *to_up, union real_vector3d *velocity, union real_vector3d *angular_velocity);
void physics_hull_state(long object_index, struct mass_point_datum *mass_points, unsigned long passive_mass_points,
	unsigned long touching_mass_points, union real_vector3d const *last_velocity,
	union real_vector3d const *last_angular_velocity, union real_vector3d *force, union real_vector3d *torque);
void player_control_aim_test_command(char const *arguments);
void projectile_attach_at(long projectile_index, long object_index, short node_index, union real_point3d const *position);
void rasterizer_vertex_buffer_delete(struct vertex_buffer *vertex_buffer);
void render_camera_screen_to_world(struct render_camera const *camera, struct render_frustum const *frustum,
	union real_point2d const *screen_point, union real_point3d *world_point, union real_vector3d *world_vector);
unsigned long system_milliseconds(void);
char *tag_get_name(long tag_index);
void tag_validate_allow_tool_maximums(unsigned char allowed);
void tag_validate_pack_allow_globals(unsigned char allowed);
void tag_validate_pack_allow_structure(unsigned char allowed);
char const *ui_widget_port_active_screen_name(void);
int usnprintf(unsigned short *string, unsigned long size, unsigned short const *format, ...);

#endif
