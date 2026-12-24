/*
CE_DELTAS.C

A Custom Edition 1.0.10 server's message deltas, read field by field
(ce_deltas.h).

The table below is Kornner Studios' OpenSauce
Halo1_CE.message_delta_definitions.xml (GPL-3.0): each delta's fields, in
order, with their names in its comments. Each kind of field's encoding
(the widths, and what a partial delta or the compact motion changes) was
read from the retail client's field readers, and the whole was checked
by reading every server payload of our captures of Custom Edition's own
server to its end (tools/ce_delta_oracle.py).

SPDX-FileCopyrightText: 2005-2012 Kornner Studios
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ce_deltas.h"

#include <math.h>
#include <string.h>

enum
{
	/* a whole position's numbers: 31 bits each (25 in the compact motion) */
	POSITION_BITS = 31,
	COMPACT_POSITION_BITS = 25,
	/* an offset's: a sign and 9 bits */
	OFFSET_BITS = 9,
	VELOCITY_BITS = 31,
	COMPACT_VELOCITY_BITS = 16,
	DIRECTION_BITS = 20,
};

/* a whole position's range, each axis (-5000 to 5000 world units), and an
offset's (-8 to 8) */
#define POSITION_RANGE 10000.0
#define OFFSET_RANGE 8.0

#define BITS(width) { CE_KIND_BITS, width, 0 }

const struct ce_field_encoding ce_field_encodings[CE_FIELD_TYPES] =
{
	/* object_index: an object's number (9 bits), player_index a player's (5) */
	[CE_FIELD_OBJECT_INDEX] = BITS(9),
	[CE_FIELD_LOCALITY_REFERENCE_POSITION] = { CE_KIND_POSITION, 0, 3 },
	[CE_FIELD_TRANSLATIONAL_VELOCITY] = { CE_KIND_VELOCITY, 100, 3 },
	[CE_FIELD_INTEGER_SMALL] = BITS(8),
	[CE_FIELD_BOOLEAN] = BITS(1),
	[CE_FIELD_POINT3D] = { CE_KIND_POINT, 32, 3 },
	[CE_FIELD_ANGULAR_VELOCITY] = { CE_KIND_VELOCITY, 8, 3 },
	[CE_FIELD_INTEGER_MEDIUM] = BITS(16),
	[CE_FIELD_FIXED_WIDTH_6BITS] = BITS(6),
	/* (two grenade counts, 3 bits each) */
	[CE_FIELD_GRENADE_COUNTS] = BITS(6),
	[CE_FIELD_FIXED_WIDTH_3BITS] = BITS(3),
	[CE_FIELD_FIXED_WIDTH_NORMAL_8BIT] = { CE_KIND_NORMAL, 8, 2 },
	[CE_FIELD_TIME] = BITS(32),
	[CE_FIELD_DEFINITION_INDEX] = BITS(32),
	[CE_FIELD_INTEGER_LARGE] = BITS(32),
	[CE_FIELD_PLAYER_INDEX] = BITS(5),
	/* (8 flags, each sent) */
	[CE_FIELD_DAMAGE_DATA_FLAGS] = BITS(8),
	[CE_FIELD_VECTOR3D] = { CE_KIND_POINT, 32, 3 },
	[CE_FIELD_REAL] = BITS(32),
	[CE_FIELD_VECTOR2D] = { CE_KIND_POINT, 32, 2 },
	[CE_FIELD_UPDATE_TICK_COUNT] = BITS(5),
	/* (10 of the unit's 15 control flags are sent) */
	[CE_FIELD_CONTROL_FLAGS] = BITS(10),
	[CE_FIELD_DIGITAL_THROTTLE] = BITS(4),
	[CE_FIELD_FIXED_WIDTH_1BIT] = BITS(1),
	/* (all set: none) */
	[CE_FIELD_FIXED_WIDTH_WEAPON_INDEX] = BITS(3),
	[CE_FIELD_FIXED_WIDTH_GRENADE_INDEX] = BITS(2),
	[CE_FIELD_UPDATE_ID] = BITS(6),
	/* a chat line: up to 255 16-bit characters */
	[CE_FIELD_HUD_CHAT_MESSAGE_PTR] = { CE_KIND_TEXT, 16, 255 },
	[CE_FIELD_SLAYER_SCORE_ARRAY] = { CE_KIND_ARRAY, 32, 16 },
	[CE_FIELD_CTF_SCORE_ARRAY] = { CE_KIND_ARRAY, 32, 2 },
	[CE_FIELD_ODDBALL_SCORE_ARRAY] = { CE_KIND_ARRAY, 32, 16 },
	[CE_FIELD_KING_SCORE_ARRAY] = { CE_KIND_ARRAY, 32, 16 },
	[CE_FIELD_RACE_SCORE_ARRAY] = { CE_KIND_ARRAY, 32, 16 },
	/* (4 colors, each 3 reals) */
	[CE_FIELD_OBJECT_CHANGE_COLORS] = { CE_KIND_ARRAY, 32, 12 },
	[CE_FIELD_NETWORK_GAME_NAME] = { CE_KIND_SETTINGS, 0, 0 },
	[CE_FIELD_NETWORK_MAP] = { CE_KIND_SETTINGS, 0, 0 },
	[CE_FIELD_GAME_VARIANT] = { CE_KIND_SETTINGS, 0, 0 },
	[CE_FIELD_NETWORK_GAME_PLAYERS] = { CE_KIND_SETTINGS, 0, 0 },
	[CE_FIELD_PARAMETERS_PROTOCOL_ARRAY] = { CE_KIND_ARRAY, 32, 64 },
	[CE_FIELD_LOCAL_PLAYER_UPDATE_SEQUENCE_NUMBER] = BITS(5),
	[CE_FIELD_REMOTE_PLAYER_ACTION_UPDATE_BASELINE_ID] = BITS(1),
	[CE_FIELD_REMOTE_PLAYER_UPDATE_SEQUENCE_NUMBER] = BITS(3),
	[CE_FIELD_FIXED_WIDTH_NORMAL_16BIT] = { CE_KIND_NORMAL, 16, 2 },
	[CE_FIELD_MOTD_TEXT] = { CE_KIND_TEXT, 8, 255 },
	[CE_FIELD_RCON_PASSWORD] = { CE_KIND_TEXT, 8, 8 },
	[CE_FIELD_RCON_COMMAND] = { CE_KIND_TEXT, 8, 64 },
	[CE_FIELD_RCON_RESPONSE] = { CE_KIND_TEXT, 8, 80 },
};

#define F(type) CE_FIELD_##type

const struct ce_delta_definition ce_delta_definitions[CE_DELTA_TYPES] =
{
	/* (0) object_index */
	{ "object_deletion", 0, 1, { F(OBJECT_INDEX) } },
	/* (1) object_index, baseline_index, message_index, update_baseline, position, translational_velocity */
	{ "projectile_update", 4, 2, { F(OBJECT_INDEX), F(INTEGER_SMALL), F(INTEGER_SMALL), F(BOOLEAN),
		F(LOCALITY_REFERENCE_POSITION), F(TRANSLATIONAL_VELOCITY) } },
	/* (2) object_index, baseline_index, message_index, update_baseline, position, translational_velocity,
	angular_velocity */
	{ "equipment_update", 4, 3, { F(OBJECT_INDEX), F(INTEGER_SMALL), F(INTEGER_SMALL), F(BOOLEAN), F(POINT3D),
		F(TRANSLATIONAL_VELOCITY), F(ANGULAR_VELOCITY) } },
	/* (3) object_index, baseline_index, message_index, update_baseline, position, translational_velocity,
	magazine_0_rounds_total, magazine_1_rounds_total, age */
	{ "weapon_update", 4, 5, { F(OBJECT_INDEX), F(INTEGER_SMALL), F(INTEGER_SMALL), F(BOOLEAN), F(POINT3D),
		F(TRANSLATIONAL_VELOCITY), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(FIXED_WIDTH_6BITS) } },
	/* (4) object_index, baseline_index, message_index, update_baseline, force_shield_update, grenade_counts,
	body_vitality, shield_vitality, shield_stun_ticks_greater_than_zero */
	{ "biped_update", 5, 4, { F(OBJECT_INDEX), F(INTEGER_SMALL), F(INTEGER_SMALL), F(BOOLEAN), F(BOOLEAN),
		F(GRENADE_COUNTS), F(FIXED_WIDTH_3BITS), F(FIXED_WIDTH_6BITS), F(BOOLEAN) } },
	/* (5) message_index, baseline_index, object_index, timestamp, update_baseline, at_rest_bit, position,
	translational_velocity, angular_velocity, forward, up */
	{ "vehicle_update", 5, 6, { F(INTEGER_SMALL), F(INTEGER_SMALL), F(OBJECT_INDEX), F(TIME), F(BOOLEAN),
		F(BOOLEAN), F(LOCALITY_REFERENCE_POSITION), F(TRANSLATIONAL_VELOCITY), F(ANGULAR_VELOCITY),
		F(FIXED_WIDTH_NORMAL_8BIT), F(FIXED_WIDTH_NORMAL_8BIT) } },
	/* (6) item_definition_index, message_offset, quantity */
	{ "hud_add_item", 0, 3, { F(DEFINITION_INDEX), F(INTEGER_SMALL), F(INTEGER_MEDIUM) } },
	/* (7) player_list_index, raw_player_index, translated_player_index, team_index */
	{ "player_create", 0, 4, { F(INTEGER_SMALL), F(INTEGER_LARGE), F(PLAYER_INDEX), F(INTEGER_LARGE) } },
	/* (8) translated_player_index, unit_index, team_index, parent_vehicle_index, vehicle_seat_index,
	weapon_object_indices[0], weapon_object_indices[1], weapon_object_indices[2], weapon_object_indices[3],
	desired_weapon_index, powerup_durations[0], powerup_durations[1] */
	{ "player_spawn", 0, 12, { F(PLAYER_INDEX), F(OBJECT_INDEX), F(INTEGER_LARGE), F(OBJECT_INDEX),
		F(INTEGER_MEDIUM), F(OBJECT_INDEX), F(OBJECT_INDEX), F(OBJECT_INDEX), F(OBJECT_INDEX), F(INTEGER_MEDIUM),
		F(INTEGER_MEDIUM), F(INTEGER_MEDIUM) } },
	/* (9) object_index, forced_exit */
	{ "player_exit_vehicle", 0, 2, { F(OBJECT_INDEX), F(BOOLEAN) } },
	/* (10) player_index, action_result_type, action_object_index, action_result, action_seat_index,
	weapon_to_drop_as_result_of_swap */
	{ "player_set_action_result", 0, 6, { F(PLAYER_INDEX), F(INTEGER_LARGE), F(OBJECT_INDEX), F(INTEGER_MEDIUM),
		F(INTEGER_MEDIUM), F(OBJECT_INDEX) } },
	/* (11) damage_definition_index, damage_owner_object_index, damage_flags, direction, scale, total_damage */
	{ "player_effect_start", 0, 6, { F(INTEGER_LARGE), F(OBJECT_INDEX), F(DAMAGE_DATA_FLAGS), F(VECTOR3D), F(REAL),
		F(REAL) } },
	/* (12) unit_index, should_cause_ping, died, feign_death, died_flying, ignore_hard_pings, force_hard_pings,
	should_alignment_vector_be_null, damage_part, angle, alignment_vector, respawn_timer */
	{ "unit_kill", 0, 12, { F(OBJECT_INDEX), F(BOOLEAN), F(BOOLEAN), F(BOOLEAN), F(BOOLEAN), F(BOOLEAN),
		F(BOOLEAN), F(BOOLEAN), F(INTEGER_MEDIUM), F(REAL), F(VECTOR2D), F(INTEGER_LARGE) } },
	/* (13) id, ticks_to_apply_update_to, control_flags, desired_facing.yaw, desired_facing.pitch, throttle,
	primary_trigger, desired_weapon_index, desired_grenade_index, desired_zoom_level */
	{ "client_game_update", 1, 9, { F(UPDATE_ID), F(UPDATE_TICK_COUNT), F(CONTROL_FLAGS), F(REAL), F(REAL),
		F(DIGITAL_THROTTLE), F(FIXED_WIDTH_1BIT), F(FIXED_WIDTH_WEAPON_INDEX), F(FIXED_WIDTH_GRENADE_INDEX),
		F(INTEGER_MEDIUM) } },
	/* (14) player_index, powerup_type, duration_in_ticks */
	{ "player_handle_powerup", 0, 3, { F(PLAYER_INDEX), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM) } },
	/* (15) msg_type, player_number, message */
	{ "hud_chat", 0, 3, { F(INTEGER_SMALL), F(INTEGER_SMALL), F(HUD_CHAT_MESSAGE_PTR) } },
	/* (16) individual_score, team_score */
	{ "slayer_update", 0, 2, { F(SLAYER_SCORE_ARRAY), F(SLAYER_SCORE_ARRAY) } },
	/* (17) flag_swap_timer, score, team_with_flag */
	{ "ctf_update", 1, 2, { F(INTEGER_LARGE), F(CTF_SCORE_ARRAY), F(INTEGER_SMALL) } },
	/* (18) individual_score, team_score, current_ball_owner */
	{ "oddball_update", 0, 3, { F(ODDBALL_SCORE_ARRAY), F(ODDBALL_SCORE_ARRAY), F(ODDBALL_SCORE_ARRAY) } },
	/* (19) score, hill_id */
	{ "king_update", 0, 2, { F(KING_SCORE_ARRAY), F(INTEGER_LARGE) } },
	/* (20) team_laps, first_flag, lap_bit_vector, lap_completed_value, rally_flag */
	{ "race_update", 0, 5, { F(RACE_SCORE_ARRAY), F(RACE_SCORE_ARRAY), F(RACE_SCORE_ARRAY), F(INTEGER_LARGE),
		F(INTEGER_LARGE) } },
	/* (21) player_index, kills[0], kills[1], kills[2], kills[3], assists[0], assists[1], assists[2],
	assists[3], friendly_fire_kills, deaths, suicides, multiplayer_stats.ctf_statistics.flag_grabs,
	multiplayer_stats.ctf_statistics.flag_returns, multiplayer_stats.ctf_statistics.flag_scores, special,
	is_odd_man_out, speed_multiplier */
	{ "player_score_update", 1, 17, { F(PLAYER_INDEX), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM),
		F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM),
		F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM),
		F(INTEGER_MEDIUM), F(INTEGER_LARGE), F(BOOLEAN), F(REAL) } },
	/* (22) new_mode */
	{ "game_engine_change_mode", 0, 1, { F(INTEGER_LARGE) } },
	/* (23) dummy */
	{ "game_engine_map_reset", 0, 1, { F(BOOLEAN) } },
	/* (24) player_index, message, message_data */
	{ "multiplayer_hud_message", 0, 3, { F(PLAYER_INDEX), F(INTEGER_LARGE), F(INTEGER_LARGE) } },
	/* (25) index */
	{ "multiplayer_sound", 0, 1, { F(INTEGER_LARGE) } },
	/* (26) player_number, new_team_choice */
	{ "team_change", 0, 2, { F(INTEGER_SMALL), F(INTEGER_SMALL) } },
	/* (27) unit_index, weapon_to_drop, immediate */
	{ "unit_drop_current_weapon", 0, 3, { F(OBJECT_INDEX), F(OBJECT_INDEX), F(BOOLEAN) } },
	/* (28) definition_index, server_object_index, owner_team_index, owner_player_index, owner_object_index,
	weapon_object_indices[0], weapon_object_indices[1], weapon_object_indices[2], weapon_object_indices[3],
	current_baseline_index, position, forward, up, translational_velocity, angular_velocity */
	{ "vehicle_new", 0, 15, { F(DEFINITION_INDEX), F(OBJECT_INDEX), F(INTEGER_MEDIUM), F(PLAYER_INDEX),
		F(OBJECT_INDEX), F(OBJECT_INDEX), F(OBJECT_INDEX), F(OBJECT_INDEX), F(OBJECT_INDEX), F(INTEGER_SMALL),
		F(POINT3D), F(FIXED_WIDTH_NORMAL_8BIT), F(FIXED_WIDTH_NORMAL_8BIT), F(TRANSLATIONAL_VELOCITY),
		F(ANGULAR_VELOCITY) } },
	/* (29) definition_index, server_object_index, owner_team_index, owner_player_index, owner_object_index,
	forward, up, change_colors, unit_integrated_light_on_bit, integrated_light_battery, current_baseline_index,
	position, translational_velocity, grenade_counts, body_vitality, shield_vitality,
	shield_stun_ticks_greater_than_zero */
	{ "biped_new", 0, 17, { F(DEFINITION_INDEX), F(OBJECT_INDEX), F(INTEGER_MEDIUM), F(PLAYER_INDEX),
		F(OBJECT_INDEX), F(FIXED_WIDTH_NORMAL_8BIT), F(FIXED_WIDTH_NORMAL_8BIT), F(OBJECT_CHANGE_COLORS), F(BOOLEAN),
		F(FIXED_WIDTH_6BITS), F(INTEGER_SMALL), F(POINT3D), F(TRANSLATIONAL_VELOCITY), F(GRENADE_COUNTS),
		F(FIXED_WIDTH_3BITS), F(FIXED_WIDTH_6BITS), F(BOOLEAN) } },
	/* (30) definition_index, server_object_index, owner_team_index, owner_player_index, owner_object_index,
	forward, up, angular_velocity, current_baseline_index, position, translational_velocity */
	{ "projectile_new", 0, 11, { F(DEFINITION_INDEX), F(OBJECT_INDEX), F(INTEGER_MEDIUM), F(PLAYER_INDEX),
		F(OBJECT_INDEX), F(FIXED_WIDTH_NORMAL_8BIT), F(FIXED_WIDTH_NORMAL_8BIT), F(ANGULAR_VELOCITY),
		F(INTEGER_SMALL), F(LOCALITY_REFERENCE_POSITION), F(TRANSLATIONAL_VELOCITY) } },
	/* (31) definition_index, server_object_index, owner_team_index, owner_player_index, owner_object_index,
	object_flags, forward, up, current_baseline_index, position, translational_velocity, angular_velocity */
	{ "equipment_new", 0, 12, { F(DEFINITION_INDEX), F(OBJECT_INDEX), F(INTEGER_MEDIUM), F(PLAYER_INDEX),
		F(OBJECT_INDEX), F(INTEGER_LARGE), F(FIXED_WIDTH_NORMAL_8BIT), F(FIXED_WIDTH_NORMAL_8BIT), F(INTEGER_SMALL),
		F(POINT3D), F(TRANSLATIONAL_VELOCITY), F(ANGULAR_VELOCITY) } },
	/* (32) definition_index, server_object_index, owner_team_index, owner_player_index, owner_object_index,
	object_flags, forward, up, current_baseline_index, position, translational_velocity,
	magazine_0_rounds_total, magazine_1_rounds_total, age, magazine_0_rounds_loaded, magazine_1_rounds_loaded
	*/
	{ "weapon_new", 0, 16, { F(DEFINITION_INDEX), F(OBJECT_INDEX), F(INTEGER_MEDIUM), F(PLAYER_INDEX),
		F(OBJECT_INDEX), F(INTEGER_LARGE), F(FIXED_WIDTH_NORMAL_8BIT), F(FIXED_WIDTH_NORMAL_8BIT), F(INTEGER_SMALL),
		F(POINT3D), F(TRANSLATIONAL_VELOCITY), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(FIXED_WIDTH_6BITS),
		F(INTEGER_MEDIUM), F(INTEGER_MEDIUM) } },
	/* (33) name, map, variant, _unused_game_engine, maximum_players, difficulty_level, player_count, players,
	network_game_random_seed, number_of_games_played, local_data */
	{ "game_settings_update", 0, 11, { F(NETWORK_GAME_NAME), F(NETWORK_MAP), F(GAME_VARIANT), F(INTEGER_SMALL),
		F(INTEGER_SMALL), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(NETWORK_GAME_PLAYERS), F(INTEGER_LARGE),
		F(INTEGER_LARGE), F(INTEGER_LARGE) } },
	/* (34) protocol_parameters, parameters_data */
	{ "parameters_protocol", 0, 2, { F(INTEGER_SMALL), F(PARAMETERS_PROTOCOL_ARRAY) } },
	/* (35) sequence_number, last_completed_update_id, position */
	{ "local_player_update", 0, 3, { F(LOCAL_PLAYER_UPDATE_SEQUENCE_NUMBER), F(UPDATE_ID), F(POINT3D) } },
	/* (36) sequence_number, last_completed_update_id, vehicle_index, position, translational_velocity,
	angular_velocity, forward, up */
	{ "local_player_vehicle_update", 0, 8, { F(LOCAL_PLAYER_UPDATE_SEQUENCE_NUMBER), F(UPDATE_ID), F(OBJECT_INDEX),
		F(LOCALITY_REFERENCE_POSITION), F(TRANSLATIONAL_VELOCITY), F(ANGULAR_VELOCITY), F(FIXED_WIDTH_NORMAL_8BIT),
		F(FIXED_WIDTH_NORMAL_8BIT) } },
	/* (37) player_index, update_id, baseline_id, ticks_to_apply_update_to, action.control_flags,
	facing_vector, action.throttle, action.primary_trigger, action.desired_weapon_index,
	action.desired_grenade_index */
	{ "remote_player_action_update", 3, 7, { F(PLAYER_INDEX), F(UPDATE_ID),
		F(REMOTE_PLAYER_ACTION_UPDATE_BASELINE_ID), F(UPDATE_TICK_COUNT), F(CONTROL_FLAGS),
		F(FIXED_WIDTH_NORMAL_8BIT), F(DIGITAL_THROTTLE), F(FIXED_WIDTH_1BIT), F(FIXED_WIDTH_WEAPON_INDEX),
		F(FIXED_WIDTH_GRENADE_INDEX) } },
	/* (38) player_index, update_id, baseline_id, ticks_to_apply_update_to, action.control_flags,
	facing_vector, action.throttle, action.primary_trigger, action.desired_weapon_index,
	action.desired_grenade_index */
	{ "super_remote_players_action_update", 3, 7, { F(PLAYER_INDEX), F(UPDATE_ID),
		F(REMOTE_PLAYER_ACTION_UPDATE_BASELINE_ID), F(UPDATE_TICK_COUNT), F(CONTROL_FLAGS),
		F(FIXED_WIDTH_NORMAL_8BIT), F(DIGITAL_THROTTLE), F(FIXED_WIDTH_1BIT), F(FIXED_WIDTH_WEAPON_INDEX),
		F(FIXED_WIDTH_GRENADE_INDEX) } },
	/* (39) player_index, update_id, sequence_number, position */
	{ "remote_player_position_update", 3, 1, { F(PLAYER_INDEX), F(UPDATE_ID),
		F(REMOTE_PLAYER_UPDATE_SEQUENCE_NUMBER), F(LOCALITY_REFERENCE_POSITION) } },
	/* (40) player_index, update_id, sequence_number, vehicle_index, position, translational_velocity,
	angular_velocity, forward, up */
	{ "remote_player_vehicle_update", 3, 6, { F(PLAYER_INDEX), F(UPDATE_ID),
		F(REMOTE_PLAYER_UPDATE_SEQUENCE_NUMBER), F(OBJECT_INDEX), F(LOCALITY_REFERENCE_POSITION),
		F(TRANSLATIONAL_VELOCITY), F(ANGULAR_VELOCITY), F(FIXED_WIDTH_NORMAL_8BIT), F(FIXED_WIDTH_NORMAL_8BIT) } },
	/* (41) action_header.player_index, action_header.update_id, action_header.baseline_id, sequence_number,
	action_data.ticks_to_apply_update_to, action_data.action.control_flags, action_data.facing_vector,
	action_data.action.throttle, action_data.action.primary_trigger, action_data.action.desired_weapon_index,
	action_data.action.desired_grenade_index, biped_data.position */
	{ "remote_player_total_update_biped", 4, 8, { F(PLAYER_INDEX), F(UPDATE_ID),
		F(REMOTE_PLAYER_ACTION_UPDATE_BASELINE_ID), F(REMOTE_PLAYER_UPDATE_SEQUENCE_NUMBER), F(UPDATE_TICK_COUNT),
		F(CONTROL_FLAGS), F(FIXED_WIDTH_NORMAL_8BIT), F(DIGITAL_THROTTLE), F(FIXED_WIDTH_1BIT),
		F(FIXED_WIDTH_WEAPON_INDEX), F(FIXED_WIDTH_GRENADE_INDEX), F(LOCALITY_REFERENCE_POSITION) } },
	/* (42) action_header.player_index, action_header.update_id, action_header.baseline_id, sequence_number,
	action_data.ticks_to_apply_update_to, action_data.action.control_flags, action_data.facing_vector,
	action_data.action.throttle, action_data.action.primary_trigger, action_data.action.desired_weapon_index,
	action_data.action.desired_grenade_index, vehicle_data.vehicle_index, vehicle_data.position,
	vehicle_data.translational_velocity, vehicle_data.angular_velocity, vehicle_data.forward, vehicle_data.up
	*/
	{ "remote_player_total_update_vehicle", 4, 13, { F(PLAYER_INDEX), F(UPDATE_ID),
		F(REMOTE_PLAYER_ACTION_UPDATE_BASELINE_ID), F(REMOTE_PLAYER_UPDATE_SEQUENCE_NUMBER), F(UPDATE_TICK_COUNT),
		F(CONTROL_FLAGS), F(FIXED_WIDTH_NORMAL_8BIT), F(DIGITAL_THROTTLE), F(FIXED_WIDTH_1BIT),
		F(FIXED_WIDTH_WEAPON_INDEX), F(FIXED_WIDTH_GRENADE_INDEX), F(OBJECT_INDEX), F(LOCALITY_REFERENCE_POSITION),
		F(TRANSLATIONAL_VELOCITY), F(ANGULAR_VELOCITY), F(FIXED_WIDTH_NORMAL_8BIT), F(FIXED_WIDTH_NORMAL_8BIT) } },
	/* (43) weapon_index, magazine_index, starting_total_rounds, starting_loaded_rounds */
	{ "weapon_start_reload", 0, 4, { F(OBJECT_INDEX), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM) } },
	/* (44) weapon_index, magazine_index, rounds_picked_up */
	{ "weapon_ammo_pickup_mid_reload", 0, 3, { F(OBJECT_INDEX), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM) } },
	/* (45) weapon_index, magazine_index, ending_total_rounds, ending_loaded_rounds */
	{ "weapon_finish_reload", 0, 4, { F(OBJECT_INDEX), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM) } },
	/* (46) weapon_index, magazine_index, ending_total_rounds, ending_loaded_rounds */
	{ "weapon_cancel_reload", 0, 4, { F(OBJECT_INDEX), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM), F(INTEGER_MEDIUM) } },
	/* (47) server_object_index, item_definition_index, netgame_equipment_index */
	{ "netgame_equipment_new", 0, 3, { F(OBJECT_INDEX), F(INTEGER_LARGE), F(INTEGER_MEDIUM) } },
	/* (48) object_index, position */
	{ "projectile_detonate", 0, 2, { F(OBJECT_INDEX), F(POINT3D) } },
	/* (49) object_index, magnitude, direction */
	{ "item_accelerate", 0, 3, { F(OBJECT_INDEX), F(REAL), F(FIXED_WIDTH_NORMAL_16BIT) } },
	/* (50) damaged_object_index, shield_damage, shields_depleted */
	{ "damage_dealt", 0, 3, { F(OBJECT_INDEX), F(FIXED_WIDTH_6BITS), F(BOOLEAN) } },
	/* (51) projectile_index, parent_index, parent_node_index */
	{ "projectile_attach", 0, 3, { F(OBJECT_INDEX), F(OBJECT_INDEX), F(INTEGER_MEDIUM) } },
	/* (52) player_number */
	{ "client_to_server_pong", 0, 1, { F(INTEGER_SMALL) } },
	/* (53) player_number, player_ping */
	{ "super_ping_update", 0, 2, { F(INTEGER_SMALL), F(INTEGER_LARGE) } },
	/* (54) motd_text */
	{ "sv_motd", 0, 1, { F(MOTD_TEXT) } },
	/* (55) password, command */
	{ "rcon_request", 0, 2, { F(RCON_PASSWORD), F(RCON_COMMAND) } },
	/* (56) response */
	{ "rcon_response", 0, 1, { F(RCON_RESPONSE) } },
};

static int width_for(int most)
{
	int width = 0;

	while (most >> width)
		width++;
	return width;
}

/* count more numbers in delta: their first, or -1 when they don't fit */
static int take_words(struct ce_delta *delta, int count)
{
	int first = delta->words;

	if (count < 0 || count > CE_DELTA_WORDS - delta->words)
		return -1;
	delta->words += count;
	memset(delta->word + first, 0, (size_t)count * sizeof(delta->word[0]));
	memset(delta->word_sent + first, 1, (size_t)count);
	return first;
}

static int read_numbers(struct ce_bits *bits, struct ce_delta *delta, int first, int count, int width)
{
	int index;

	for (index = 0; index < count; index++)
	{
		if (!ce_bits_read(bits, width, &delta->word[first + index]))
			return 0;
	}
	return 1;
}

/* a partial delta's point or array: a bit for each number, then those sent */
static int read_some_numbers(struct ce_bits *bits, struct ce_delta *delta, struct ce_delta_field *field, int width)
{
	unsigned int sent;
	int index;

	for (index = 0; index < field->count; index++)
	{
		if (!ce_bits_read(bits, 1, &sent))
			return 0;
		delta->word_sent[field->first + index] = (unsigned char)sent;
	}
	field->form = CE_FORM_SOME;
	for (index = 0; index < field->count; index++)
	{
		if (delta->word_sent[field->first + index] &&
			!ce_bits_read(bits, width, &delta->word[field->first + index]))
		{
			return 0;
		}
	}
	return 1;
}

static int read_field(struct ce_bits *bits, struct ce_delta *delta, struct ce_delta_field *field, int partial,
	int compact)
{
	const struct ce_field_encoding *encoding = &ce_field_encodings[field->type];
	unsigned int flag, length;
	int index;

	field->form = CE_FORM_WHOLE;
	switch (encoding->kind)
	{
	case CE_KIND_BITS:
		field->count = 1;
		break;
	case CE_KIND_POINT:
	case CE_KIND_ARRAY:
	case CE_KIND_VELOCITY:
	case CE_KIND_POSITION:
	case CE_KIND_NORMAL:
		field->count = encoding->count;
		break;
	case CE_KIND_TEXT:
		field->count = 0;
		break;
	default:
		return 0;
	}
	index = take_words(delta, encoding->kind == CE_KIND_TEXT ? encoding->count : field->count);
	if (index < 0)
		return 0;
	field->first = (unsigned short)index;
	switch (encoding->kind)
	{
	case CE_KIND_BITS:
		return ce_bits_read(bits, encoding->bits, &delta->word[field->first]);
	case CE_KIND_POINT:
	case CE_KIND_ARRAY:
		if (partial)
			return read_some_numbers(bits, delta, field, encoding->bits);
		return read_numbers(bits, delta, field->first, field->count, encoding->bits);
	case CE_KIND_VELOCITY:
		/* (a whole delta's: 1 first for none) */
		if (!partial)
		{
			if (!ce_bits_read(bits, 1, &flag))
				return 0;
			if (flag)
			{
				field->form = CE_FORM_ZERO;
				return 1;
			}
		}
		return read_numbers(bits, delta, field->first, 3, compact ? COMPACT_VELOCITY_BITS : VELOCITY_BITS);
	case CE_KIND_POSITION:
		/* (a partial delta's: 1 first for the whole position, 0 for an
		offset) */
		if (partial)
		{
			if (!ce_bits_read(bits, 1, &flag))
				return 0;
			if (!flag)
			{
				field->form = CE_FORM_OFFSET;
				for (index = 0; index < 3; index++)
				{
					unsigned int sign, size;

					if (!ce_bits_read(bits, 1, &sign) || !ce_bits_read(bits, OFFSET_BITS, &size))
						return 0;
					delta->word[field->first + index] = sign << OFFSET_BITS | size;
				}
				return 1;
			}
		}
		return read_numbers(bits, delta, field->first, 3, compact ? COMPACT_POSITION_BITS : POSITION_BITS);
	case CE_KIND_NORMAL:
		return read_numbers(bits, delta, field->first, 2, compact ? encoding->bits : DIRECTION_BITS);
	case CE_KIND_TEXT:
		if (!ce_bits_read(bits, width_for(encoding->count), &length) || length > encoding->count)
			return 0;
		field->count = (unsigned short)length;
		/* (the words the longest text would take: give back what this one
		doesn't use) */
		delta->words = field->first + field->count;
		return read_numbers(bits, delta, field->first, field->count, encoding->bits);
	}
	return 0;
}

int ce_delta_readable(int type)
{
	const struct ce_delta_definition *definition;
	int index;

	if (type < 0 || type >= CE_DELTA_TYPES)
		return 0;
	definition = &ce_delta_definitions[type];
	for (index = 0; index < definition->header_fields + definition->body_fields; index++)
	{
		if (ce_field_encodings[definition->fields[index]].kind == CE_KIND_SETTINGS)
			return 0;
	}
	return 1;
}

int ce_delta_read(struct ce_bits *bits, int type, int partial, int compact, struct ce_delta *delta)
{
	const struct ce_delta_definition *definition;
	unsigned char sent[CE_DELTA_FIELDS];
	unsigned int bit;
	int index;

	if (!delta || !ce_delta_readable(type))
		return 0;
	definition = &ce_delta_definitions[type];
	delta->type = type;
	delta->partial = partial ? 1 : 0;
	delta->entry = 0;
	delta->entries = 1;
	delta->compact = compact ? 1 : 0;
	delta->fields = definition->header_fields + definition->body_fields;
	delta->words = 0;
	/* (a partial delta: its body's bits first) */
	memset(sent, 1, sizeof(sent));
	for (index = 0; partial && index < definition->body_fields; index++)
	{
		if (!ce_bits_read(bits, 1, &bit))
			return 0;
		sent[definition->header_fields + index] = (unsigned char)bit;
	}
	for (index = 0; index < delta->fields; index++)
	{
		struct ce_delta_field *field = &delta->field[index];

		field->type = definition->fields[index];
		field->first = (unsigned short)delta->words;
		field->count = 0;
		if (!sent[index])
		{
			field->form = CE_FORM_NOT_SENT;
			continue;
		}
		/* (the header is whole, partial or not) */
		if (!read_field(bits, delta, field, partial && index >= definition->header_fields, compact))
			return 0;
	}
	return 1;
}

const unsigned int *ce_delta_value(const struct ce_delta *delta, int index, int *count)
{
	if (count)
		*count = 0;
	if (!delta || index < 0 || index >= delta->fields || delta->field[index].form == CE_FORM_NOT_SENT)
		return NULL;
	if (count)
		*count = delta->field[index].count;
	return delta->word + delta->field[index].first;
}

static int write_numbers(struct ce_bits *bits, const struct ce_delta *delta, const struct ce_delta_field *field,
	int width, int only_sent)
{
	int index;

	for (index = 0; index < field->count; index++)
	{
		if (only_sent && !delta->word_sent[field->first + index])
			continue;
		if (!ce_bits_write(bits, width, delta->word[field->first + index]))
			return 0;
	}
	return 1;
}

static int write_field(struct ce_bits *bits, const struct ce_delta *delta, const struct ce_delta_field *field,
	int partial, int compact)
{
	const struct ce_field_encoding *encoding = &ce_field_encodings[field->type];
	int index;

	switch (encoding->kind)
	{
	case CE_KIND_BITS:
		return field->count == 1 && field->form == CE_FORM_WHOLE && write_numbers(bits, delta, field, encoding->bits, 0);
	case CE_KIND_POINT:
	case CE_KIND_ARRAY:
		if (field->count != encoding->count)
			return 0;
		if (!partial)
			return field->form == CE_FORM_WHOLE && write_numbers(bits, delta, field, encoding->bits, 0);
		for (index = 0; index < field->count; index++)
		{
			if (!ce_bits_write(bits, 1, field->form == CE_FORM_SOME ? delta->word_sent[field->first + index] : 1))
				return 0;
		}
		return write_numbers(bits, delta, field, encoding->bits, field->form == CE_FORM_SOME);
	case CE_KIND_VELOCITY:
		if (field->count != 3 || (partial && field->form != CE_FORM_WHOLE))
			return 0;
		if (!partial && !ce_bits_write(bits, 1, field->form == CE_FORM_ZERO))
			return 0;
		if (field->form == CE_FORM_ZERO)
			return 1;
		return field->form == CE_FORM_WHOLE &&
			write_numbers(bits, delta, field, compact ? COMPACT_VELOCITY_BITS : VELOCITY_BITS, 0);
	case CE_KIND_POSITION:
		if (field->count != 3 || (!partial && field->form != CE_FORM_WHOLE))
			return 0;
		if (partial && !ce_bits_write(bits, 1, field->form == CE_FORM_WHOLE))
			return 0;
		if (field->form == CE_FORM_OFFSET)
		{
			for (index = 0; index < 3; index++)
			{
				unsigned int number = delta->word[field->first + index];

				if (!ce_bits_write(bits, 1, number >> OFFSET_BITS & 1) ||
					!ce_bits_write(bits, OFFSET_BITS, number & ((1u << OFFSET_BITS) - 1)))
				{
					return 0;
				}
			}
			return 1;
		}
		return field->form == CE_FORM_WHOLE &&
			write_numbers(bits, delta, field, compact ? COMPACT_POSITION_BITS : POSITION_BITS, 0);
	case CE_KIND_NORMAL:
		return field->count == 2 && field->form == CE_FORM_WHOLE &&
			write_numbers(bits, delta, field, compact ? encoding->bits : DIRECTION_BITS, 0);
	case CE_KIND_TEXT:
		return field->count <= encoding->count && field->form == CE_FORM_WHOLE &&
			ce_bits_write(bits, width_for(encoding->count), field->count) &&
			write_numbers(bits, delta, field, encoding->bits, 0);
	}
	return 0;
}

int ce_delta_write(struct ce_bits *bits, const struct ce_delta *delta, int compact)
{
	const struct ce_delta_definition *definition;
	int index;

	if (!delta || !ce_delta_readable(delta->type))
		return 0;
	definition = &ce_delta_definitions[delta->type];
	if (delta->fields != definition->header_fields + definition->body_fields || delta->words < 0 ||
		delta->words > CE_DELTA_WORDS)
	{
		return 0;
	}
	for (index = 0; index < delta->fields; index++)
	{
		const struct ce_delta_field *field = &delta->field[index];

		if (field->type != definition->fields[index] || field->first + field->count > delta->words ||
			(field->form == CE_FORM_NOT_SENT && (!delta->partial || index < definition->header_fields)))
		{
			return 0;
		}
	}
	for (index = definition->header_fields; delta->partial && index < delta->fields; index++)
	{
		if (!ce_bits_write(bits, 1, delta->field[index].form != CE_FORM_NOT_SENT))
			return 0;
	}
	for (index = 0; index < delta->fields; index++)
	{
		if (delta->field[index].form == CE_FORM_NOT_SENT)
			continue;
		if (!write_field(bits, delta, &delta->field[index], delta->partial && index >= definition->header_fields,
			compact))
		{
			return 0;
		}
	}
	return 1;
}

/* ---------- numbers into the game's */

/* a number of width bits over 0 to 1 */
static double fraction(unsigned int number, int width)
{
	return (double)number / (double)((1u << width) - 1u);
}

/* a field's, when it is of kind and was sent */
static const struct ce_delta_field *field_of(const struct ce_delta *delta, int index, int kind)
{
	if (!delta || index < 0 || index >= delta->fields || delta->field[index].form == CE_FORM_NOT_SENT ||
		delta->field[index].type >= CE_FIELD_TYPES || ce_field_encodings[delta->field[index].type].kind != kind)
	{
		return NULL;
	}
	return &delta->field[index];
}

/* a real's 32 bits as a float: 1, or 0 when it is not a number or infinite
(a server can send any bits) */
static int finite_real(unsigned int bits, float *out)
{
	float value;

	memcpy(&value, &bits, sizeof(value));
	if (!isfinite(value))
		return 0;
	*out = value;
	return 1;
}

int ce_delta_real(const struct ce_delta *delta, int index, float *out)
{
	const struct ce_delta_field *field = field_of(delta, index, CE_KIND_BITS);

	if (!field || !out || field->type != CE_FIELD_REAL || field->count != 1)
		return 0;
	return finite_real(delta->word[field->first], out);
}

int ce_delta_reals(const struct ce_delta *delta, int index, float *out)
{
	const struct ce_delta_field *field = field_of(delta, index, CE_KIND_POINT);
	float values[3];
	int component;

	if (!field || !out || field->count > 3)
		return 0;
	/* (all or nothing: one component not a number and out is left as it
	was) */
	for (component = 0; component < field->count; component++)
	{
		values[component] = out[component];
		if (delta->word_sent[field->first + component] &&
			!finite_real(delta->word[field->first + component], &values[component]))
		{
			return 0;
		}
	}
	memcpy(out, values, (size_t)field->count * sizeof(float));
	return field->count;
}

int ce_delta_position(const struct ce_delta *delta, int index, float position[3])
{
	const struct ce_delta_field *field = field_of(delta, index, CE_KIND_POSITION);
	int axis;

	if (!field || !position)
		return 0;
	for (axis = 0; axis < 3; axis++)
	{
		unsigned int number = delta->word[field->first + axis];

		if (field->form == CE_FORM_OFFSET)
		{
			/* (a sign and 9 bits of 8 world units, onto the last) */
			double offset = fraction(number & ((1u << OFFSET_BITS) - 1), OFFSET_BITS) * OFFSET_RANGE;

			position[axis] += (float)(number >> OFFSET_BITS & 1 ? -offset : offset);
		}
		else
		{
			position[axis] = (float)(fraction(number, delta->compact ? COMPACT_POSITION_BITS : POSITION_BITS) *
				POSITION_RANGE - POSITION_RANGE / 2);
		}
	}
	return 1;
}

int ce_delta_velocity(const struct ce_delta *delta, int index, float velocity[3])
{
	const struct ce_delta_field *field = field_of(delta, index, CE_KIND_VELOCITY);
	double range;
	int axis;

	if (!field || !velocity)
		return 0;
	range = ce_field_encodings[field->type].bits;
	for (axis = 0; axis < 3; axis++)
	{
		velocity[axis] = field->form == CE_FORM_ZERO ? 0.0f : (float)(fraction(delta->word[field->first + axis],
			delta->compact ? COMPACT_VELOCITY_BITS : VELOCITY_BITS) * 2.0 * range - range);
	}
	return 1;
}

/* (a sine or cosine this near 0 is 0) */
static double flush(double value)
{
	return value < 0.0001 && value > -0.0001 ? 0.0 : value;
}

int ce_delta_direction(const struct ce_delta *delta, int index, float direction[3])
{
	const struct ce_delta_field *field = field_of(delta, index, CE_KIND_NORMAL);
	const double pi = 3.14159265358979323846;
	double from_up, around;
	int width;

	if (!field || !direction)
		return 0;
	width = delta->compact ? ce_field_encodings[field->type].bits : DIRECTION_BITS;
	/* (two angles: from straight up, 0 to pi; around, 0 to 2 pi from the y
	axis's negative side) */
	from_up = fraction(delta->word[field->first], width) * pi;
	around = fraction(delta->word[field->first + 1], width) * 2.0 * pi - pi / 2.0;
	direction[0] = (float)(flush(cos(around)) * flush(sin(from_up)));
	direction[1] = (float)(flush(sin(around)) * flush(sin(from_up)));
	direction[2] = (float)flush(cos(from_up));
	return 1;
}
