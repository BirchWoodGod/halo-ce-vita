/*
GAME_ENGINE_KING.C

symbols in this file:
000A0030 0010:
	_king_engine_dispose (0000)
000A0040 0020:
	_point3d_to_point2d (0000)
000A0060 0350:
	_find_hill (0000)
000A03B0 0010:
	_king_engine_dispose_from_old_map (0000)
000A03C0 0020:
	_king_engine_player_added (0000)
000A03E0 0010:
	_king_engine_game_ending (0000)
000A03F0 0020:
	_king_engine_game_starting (0000)
000A0410 0010:
	_king_engine_statistics_append (0000)
000A0420 0010:
	_king_engine_handle_client_message (0000)
000A0430 0010:
	_king_engine_handle_server_message (0000)
000A0440 0010:
	_king_engine_pregame_post_rasterize (0000)
000A0450 0090:
	_player_inside_hill (0000)
000A04E0 0160:
	_king_engine_player_update (0000)
000A0640 01c0:
	_king_calculate_hill_state (0000)
000A0800 0010:
	_king_engine_player_damaged_player (0000)
000A0810 0010:
	_king_engine_player_killed_player (0000)
000A0820 0190:
	_king_engine_display_score (0000)
000A09B0 0010:
	_king_engine_prespawn_player_update (0000)
000A09C0 0040:
	_king_get_score (0000)
000A0A00 0090:
	_render_dynamic_quad_initialize (0000)
000A0A90 02b0:
	_render_dynamic_quad (0000)
000A0D40 0040:
	_king_get_score_string (0000)
000A0D80 0060:
	_king_get_score_header_string (0000)
000A0DE0 0030:
	_king_get_team_score_string (0000)
000A0E10 0020:
	_king_engine_goal_matches_player (0000)
000A0E30 0070:
	_find_next_hill (0000)
000A0EA0 0110:
	_king_engine_initialize_for_new_map (0000)
000A0FB0 03a0:
	_king_engine_post_rasterize (0000)
000A1350 0110:
	_king_engine_update (0000)
0025BDC0 000d:
	??_C@_0N@DGPCNCJC@NULL?5?$CB?$DN?5flag?$AA@ (0000)
0025BDD0 0027:
	??_C@_0CH@IHPMMFJJ@c?3?2halo?2SOURCE?2game?2game_engine_@ (0000)
0025BDF8 0023:
	??_C@_0CD@DHKICDEA@king_globals?4hill_point_count?5?$CB?$DN@ (0000)
0025BE1C 0014:
	??_C@_0BE@EEOONBNI@FAILED?5TO?5FIND?5HILL?$AA@ (0000)
0025BE30 000b:
	??_C@_0L@HEFOOJCG@crown_blue?$AA@ (0000)
0025BE3C 0038:
	??_C@_0DI@GPEOKAOO@failed?5to?5find?5hill?5?$CD?$CFd?5most?5lik@ (0000)
002DE488 0088:
	_king_engine (0000)
0043E948 0230:
	_king_globals (0000)
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "game/game_globals.h"
#include "game/game_engine_king.h"
#include "game/game_engine_place.h"
#include "game/players.h"
#include "main/console.h"
#include "networking/opence_wire.h" /* port: an OpenCE host's block of hills */
#include "headhunter.h" /* port: port/linux/game/headhunter.c */
#include "math/geometry.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/rasterizer_model_types.h"
#include "rasterizer/rasterizer_models.h"
#include "render/render.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "shaders/shader_definitions.h"
#include "shaders/shaders.h"
#include "tag_files/tag_groups.h"
#include "text/text_group.h"
#include "text/unicode.h"
#include "units/units.h"
#ifdef HALO_64BIT
#include "rasterizer/rasterizer_model_types.h"
#endif

/* ---------- constants */

enum
{
	/* port: king_globals' score slots follow the session player limit */
	MAXIMUM_KING_SCORE_SLOTS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	MAXIMUM_HILL_POINTS = 12,
	MAXIMUM_HILLS = 64,
	NUMBER_OF_DEFAULT_ANIMATION_VALUES = 4,

	HILL_MOVE_TIME = TICKS_PER_MINUTE,
	HILL_CONTROL_TIME = 10*TICKS_PER_SECOND,
	HILL_SCORE_SOUND_INTERVAL = 5*TICKS_PER_SECOND,
	HILL_30_SECOND_WARNING = 30*TICKS_PER_SECOND,
	HILL_60_SECOND_WARNING = TICKS_PER_MINUTE,
};

enum
{
	_multiplayer_sound_60_seconds = 0x2,
	_multiplayer_sound_30_seconds,
	_multiplayer_sound_red_60_seconds,
	_multiplayer_sound_red_30_seconds,
	_multiplayer_sound_blue_60_seconds,
	_multiplayer_sound_blue_30_seconds,
	_multiplayer_sound_hill_move = 0x1E,
	_multiplayer_sound_team_king = 0x20,
	_multiplayer_sound_king = 0x24,
	_multiplayer_sound_hill_contested = 0x27,
	_multiplayer_sound_hill_controlled,
	_multiplayer_sound_countdown_timer_end = 0x2A,
};

enum
{
	_string_place_score_seconds = 0x9B,
	_string_ally_name_is_on_the_hill_score_seconds,
	_string_enemy_name_is_on_the_hill_score_seconds,
	_string_time,
};

/* ---------- macros */

/* ---------- structures */

typedef char verify_model_vertex_uncompressed_size[
	sizeof(struct model_vertex_uncompressed) == 0x44 ? 1 : -1];
typedef char verify_model_vertex_compressed_size[
	sizeof(struct model_vertex_compressed) == 0x20 ? 1 : -1];

#ifndef HALO_64BIT
typedef char verify_rasterizer_model_begin_parameters_size[
	sizeof(struct rasterizer_model_begin_parameters) == 0xCC ? 1 : -1];
#endif

/* January scenario flag layout consumed by the King map scan. */
typedef char verify_scenario_netgame_flag_size[
	sizeof(struct scenario_netgame_flag) == 0x94 ? 1 : -1];
typedef char verify_scenario_netgame_flags_offset[
	offsetof(struct scenario, netgame_flags) == 0x378 ? 1 : -1];

/* ---------- prototypes */

static void point3d_to_point2d(
	real_point3d const *points,
	real_point2d *points2d,
	long point_count);
static void find_hill(
	void);
static long find_next_hill(
	long hill_id);
static boolean player_inside_hill(
	long player_index);
static void king_calculate_hill_state(
	void);

/* ---------- globals */

/* Shared rasterizer defaults, named by the January image. */
real_rgb_color global_default_animation_colors[4];
real global_default_animation_values[4];

static struct king_globals king_globals = { 0 };

#ifdef HALO_GAME_BROWSER
/* port: (a client) an OpenCE host's hills in play past the first, from the
block of hills past its plain King state (its Multi-Hill King, its
Headhunter's: opence_wire.h), each found here as the first is (find_hill).
Our hosts play one hill: none */
struct king_hill_shape
{
	long hill_id;
	long point_count;
	real_point3d points[MAXIMUM_HILL_POINTS];
	real_point2d convex_hull[MAXIMUM_HILL_POINTS];
	real_point3d center;
	real top;
	real bottom;
};

static struct
{
	long count;
	struct king_hill_shape shapes[OPENCE_WIRE_KING_EXTRA_HILLS];
} king_extra_hills;
#endif

#ifdef HALO_SERVER
/* port: King of the Hill's scores (by team, a free-for-all's player its
own) and its hill, as Custom Edition's clients are told them
(port/common/server/host/server_ce.c) */
long const *game_engine_king_get_state(
	long *hill_id)
{
	*hill_id = king_globals.hill_id;
	return king_globals.score;
}
#endif
/* king_engine_num_hills: name from the 2003 PC demo PDB (file static short at king_globals+0x1AC),
 * corroborated by January: same .bss contribution offset, width and neighbours */
static short king_engine_num_hills = 0;
static short king_engine_hills[MAXIMUM_HILLS] = { 0 };

/* network_game_globals.c's */
boolean network_game_distributed_client(void);

/* ---------- public code */

static void king_engine_dispose(
	void)
{
	return;
}

static void king_engine_dispose_from_old_map(
	void)
{
	return;
}

static void king_engine_game_ending(
	void)
{
	return;
}

static void king_engine_statistics_append(
	long statistic)
{
	return;
}

static void king_engine_handle_client_message(
	void *message)
{
	return;
}

static void king_engine_handle_server_message(
	void *message)
{
	return;
}

static void king_engine_pregame_post_rasterize(
	void)
{
	return;
}

/* port: a hill's outline (king_engine_post_rasterize: the hill in play, and
an OpenCE host's others) */
static void king_draw_hill(
	real_point3d const *hill_points,
	long hill_point_count)
{
	struct game_globals *game_globals;
	struct game_globals_multiplayer_information *multiplayer_information;
	long shader_index;
	long point_index;
	real hill_perimeter;
	real accumulated_distance;
	real inverse_segment_count;
	real texels_per_unit;
	real previous_u;

	global_scenario_get();
	game_globals = scenario_get_game_globals();
	multiplayer_information = TAG_BLOCK_GET_ELEMENT(
		&game_globals->multiplayer_information,
		0,
		struct game_globals_multiplayer_information);
	hill_perimeter = 0.0f;
	shader_index = multiplayer_information->hill_shader.index;

	for (point_index = 0; point_index < hill_point_count; point_index++)
	{
		hill_perimeter += distance3d(
			&hill_points[point_index],
			&hill_points[
				point_index + 1 == hill_point_count ? 0 : point_index + 1]);
	}

	inverse_segment_count = (real)(1.0/floor(hill_perimeter + 0.5f));
	texels_per_unit = 1.0f/(inverse_segment_count*hill_perimeter);
	previous_u = 0.0f;
	accumulated_distance = 0.0f;

	for (point_index = 0; point_index < hill_point_count; point_index++)
	{
		struct model_vertex_uncompressed vertices[NUMBER_OF_VERTICES_PER_QUADRILATERAL];
		real_vector3d sides[2];
		real_vector3d normal;
		real edge_length = distance3d(
			&hill_points[point_index],
			&hill_points[
				point_index + 1 == hill_point_count ? 0 : point_index + 1]);
		real edge_end_u = (edge_length + accumulated_distance)*texels_per_unit;

		accumulated_distance = edge_length + accumulated_distance;
		csmemset(vertices, 0, sizeof(vertices));
		vertices[1].position = hill_points[point_index];
		vertices[1].position.z += 0.8f;
		vertices[0].position = hill_points[point_index];
		vertices[2].position = vertices[3].position = hill_points[
			point_index + 1 == hill_point_count ? 0 : point_index + 1];
		vertices[2].position.z += 0.8f;

		vector_from_points3d(&vertices[0].position, &vertices[1].position, &sides[0]);
		vector_from_points3d(&vertices[1].position, &vertices[2].position, &sides[1]);
		cross_product3d(&sides[0], &sides[1], &normal);
		normalize3d(&normal);
		vertices[0].normal = vertices[1].normal = vertices[2].normal = vertices[3].normal = normal;

		vertices[0].texcoord.x = previous_u*inverse_segment_count;
		vertices[0].texcoord.y = 1.0f;
		vertices[1].texcoord.x = previous_u*inverse_segment_count;
		vertices[1].texcoord.y = 0.2f;
		vertices[2].texcoord.x = edge_end_u*inverse_segment_count;
		vertices[2].texcoord.y = 0.2f;
		vertices[3].texcoord.x = edge_end_u*inverse_segment_count;
		vertices[3].texcoord.y = 1.0f;
		previous_u = edge_end_u;

		render_dynamic_quad(
			vertices,
			shader_index,
			NULL,
			NULL,
			1.0f/inverse_segment_count,
			1.0f);
	}

	return;
}

static void king_engine_post_rasterize(
	void)
{
	king_draw_hill(king_globals.hill_points, king_globals.hill_point_count);
#ifdef HALO_GAME_BROWSER
	/* port: and an OpenCE host's other hills (its Multi-Hill King, its
	Headhunter's two) */
	{
		long hill_index;

		for (hill_index = 0; hill_index < king_extra_hills.count; hill_index++)
		{
			if (king_extra_hills.shapes[hill_index].point_count > 0)
				king_draw_hill(king_extra_hills.shapes[hill_index].points, king_extra_hills.shapes[hill_index].point_count);
		}
	}
#endif

	return;
}

static void king_engine_player_damaged_player(
	long damaging_player_index,
	long dead_player_index,
	boolean damage_type)
{
	return;
}

static void king_engine_player_killed_player(
	long killing_player_index,
	long killing_object_index,
	long dead_player_index,
	boolean friendly_fire)
{ HALO2(if (killing_player_index != NONE && dead_player_index != NONE) { extern void h2_medals_king_kill(long killing_player_index, long dead_player_index, boolean friendly_fire, boolean killer_on_hill, boolean dead_on_hill); h2_medals_king_kill(killing_player_index, dead_player_index, friendly_fire, king_globals.on_the_hill[DATUM_INDEX_TO_ABSOLUTE_INDEX(killing_player_index)], king_globals.on_the_hill[DATUM_INDEX_TO_ABSOLUTE_INDEX(dead_player_index)]); })
#ifdef HALO_GAME_BROWSER
	/* port: Headhunter's skulls: delivered by one killed on a hill, else
	dropped where they fell (port/linux/game/headhunter.c) */
	if (headhunter_enabled())
	{
		boolean on_hill = headhunter_player_killed_before(dead_player_index);

		headhunter_player_killed_after(killing_player_index, dead_player_index, friendly_fire, on_hill);
	}
#endif
	return;
}

#ifdef HALO_GAME_BROWSER
/* port: no Headhunter skull is picked up as a weapon (the host decides
pickups; a client's agrees, so it shows none held) */
static boolean king_engine_allow_pick_up(
	long unit_index,
	long weapon_index)
{
	(void)unit_index;
	return !headhunter_enabled() || headhunter_allow_pick_up(weapon_index);
}
#endif

static void king_engine_prespawn_player_update(
	long player_index)
{
	return;
}

static void king_engine_player_added(
	long player_index)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);

	/* port: not the time of a player who quit from the slot (as slayer's) */
	king_globals.on_the_hill[slot] = FALSE;
	if (!game_engine_has_teams())
	{
		king_globals.score[slot] = 0;
		king_globals.score_tick[slot] = 0;
	}

	return;
}

static void king_engine_game_starting(
	void)
{
	game_engine_play_multiplayer_sound(
		game_engine_has_teams() ?
			_multiplayer_sound_team_king :
			_multiplayer_sound_king);
#ifdef HALO_GAME_BROWSER
	/* port: and Headhunter's word of what to do */
	if (headhunter_enabled())
		headhunter_game_starting();
#endif

	return;
}

static wchar_t *king_get_score_string(
	long player_index,
	wchar_t *buffer)
{
	struct player_datum *player = player_get(player_index);

#ifdef HALO_GAME_BROWSER
	/* port: Headhunter's scores are skulls, a second of King's score each */
	if (headhunter_enabled())
		return headhunter_format_score(player->statistics.multiplayer_statistics.king_statistics.time_on_hill, buffer);
#endif
	ticks_to_unicode_time_string(
		player->statistics.multiplayer_statistics.king_statistics.time_on_hill,
		256,
		buffer);

	return buffer;
}

static wchar_t *king_get_team_score_string(
	long team_index,
	wchar_t *buffer)
{
#ifdef HALO_GAME_BROWSER
	if (headhunter_enabled())
		return headhunter_format_score(king_globals.score[team_index], buffer);
#endif
	ticks_to_unicode_time_string(
		king_globals.score[team_index],
		256,
		buffer);

	return buffer;
}

static boolean king_engine_initialize_for_new_map(
	void)
{
	struct scenario *scenario = global_scenario_get();
	/* port: a long counter, for a map's long count */
	long flag_index;

	csmemset(&king_globals, 0, sizeof(king_globals));
	king_engine_num_hills = 0;
	/* port: (no Headhunter skulls carried or on the ground: headhunter.c;
	no other hills of a host's) */
	headhunter_initialize_for_new_map();
#ifdef HALO_GAME_BROWSER
	csmemset(&king_extra_hills, 0, sizeof(king_extra_hills));
#endif
	for (flag_index = 0; flag_index < scenario->netgame_flags.count; flag_index++)
	{
		struct scenario_netgame_flag *flag = TAG_BLOCK_GET_ELEMENT(
			&scenario->netgame_flags,
			flag_index,
			struct scenario_netgame_flag);

		if (flag->type == _netgame_flag_hill)
		{
			boolean found = FALSE;
			short hill_index;

			for (hill_index = 0; hill_index < king_engine_num_hills; hill_index++)
			{
				if (king_engine_hills[hill_index] == flag->team_index)
				{
					found = TRUE;
					break;
				}
			}
			/* port: no more hills than king_engine_hills holds (a map's
			flags; released maps have at most 14 hills) */
			if (!found && king_engine_num_hills >= MAXIMUM_HILLS)
			{
				error(_error_silent, "### ERROR more than %d king of the hill hills; the rest are ignored", MAXIMUM_HILLS);
				break;
			}
			if (!found)
				king_engine_hills[king_engine_num_hills++] = flag->team_index;
		}
	}

	king_globals.hill_id = 0;
	king_globals.hill_timer = HILL_MOVE_TIME; HALO2({ extern long h3_gameplay_hill_move_ticks(long ticks); king_globals.hill_timer = h3_gameplay_hill_move_ticks(king_globals.hill_timer); /* port: a Halo 3 level's hill moves at Halo 3's times (h3_gameplay.c) */ })
	king_globals.hill_previous_controller = NONE;
	king_globals.hill_state = king_hill_uncontrolled;
	find_hill();
	match_assert(
		"c:\\halo\\SOURCE\\game\\game_engine_king.c",
		0x154,
		king_globals.hill_point_count != 0);

	render_dynamic_quad_initialize();

	return TRUE;
}

static void king_engine_player_update(
	long player_index)
{
	struct player_datum *player = player_get(player_index);

	game_engine_state_message(player_index, NONE, NONE);
	king_globals.on_the_hill[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)] = FALSE;
	if (player->unit_index != NONE)
	{
		struct unit_datum *unit = unit_get(player->unit_index);

		if (game_engine_can_score() && player_inside_hill(player_index))
		{
			king_globals.on_the_hill[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)] = TRUE; HALO2(if (!network_game_distributed_client() && __extension__ ({ extern boolean h2_rules_king_uncontested(void); extern boolean h3_spec_king_uncontested(void); h2_rules_king_uncontested() || h3_spec_king_uncontested(); /* (port: and Halo 3's Team King, h3_spec_rules.c) */ })) { struct data_iterator h2_iterator; struct player_datum *h2_other; boolean h2_contested = FALSE; data_iterator_new(&h2_iterator, player_data); while ((h2_other = (struct player_datum *)data_iterator_next(&h2_iterator)) != NULL) if (h2_other->team_index != player->team_index && player_inside_hill(h2_iterator.datum_index)) h2_contested = TRUE; if (h2_contested) { extern void h3_spec_king_contested(long player_index); h3_spec_king_contested(player_index); game_engine_state_message(player_index, king_message_you_are_on_the_hill, player_index); return; } /* port: Halo 2's King: a hill with two sides in it counts for nobody (h2_rules.c) */ })
			/* (a client of the distributed netcode has the host's scores,
			game_engine_king_read_network_state, and shows who is on the
			hill as it sees them) */
			/* port: (and Headhunter scores the skulls brought to the hill,
			not the time on it: game_engine_king_add_score) */
			if (!network_game_distributed_client() && !headhunter_enabled())
				player->statistics.multiplayer_statistics.king_statistics.time_on_hill++;
			if (!network_game_distributed_client() && !headhunter_enabled() &&
				king_globals.score_tick[player->team_index] < game_time_get())
			{
				long score_to_win;
				long score;

				king_globals.score[player->team_index]++;
				king_globals.score_tick[player->team_index] = game_time_get();
				score_to_win = game_engine_get_variant()->universal_variant.score_to_win*TICKS_PER_MINUTE; HALO2(if (__extension__ ({ int h3_net_score_seconds(void); h3_net_score_seconds(); })) score_to_win /= 60;)
				score = king_globals.score[player->team_index];
				if (score_to_win - score == HILL_30_SECOND_WARNING)
				{
					if (game_engine_has_teams())
					{
						game_engine_play_multiplayer_sound(
							player->team_index ?
								_multiplayer_sound_blue_30_seconds :
								_multiplayer_sound_red_30_seconds);
					}
					else
					{
						game_engine_play_multiplayer_sound(_multiplayer_sound_30_seconds);
					}
				}
				if (score_to_win - score == HILL_60_SECOND_WARNING)
				{
					if (game_engine_has_teams())
					{
						game_engine_play_multiplayer_sound(
							player->team_index ?
								_multiplayer_sound_blue_60_seconds :
								_multiplayer_sound_red_60_seconds);
					}
					else
					{
						game_engine_play_multiplayer_sound(_multiplayer_sound_60_seconds);
					}
				}
				if (king_globals.score[player->team_index] > 0 &&
					king_globals.score[player->team_index] % HILL_SCORE_SOUND_INTERVAL == 0 &&
					king_globals.score[player->team_index] < score_to_win)
				{
					game_engine_play_multiplayer_sound(_multiplayer_sound_countdown_timer_end);
				}
				if (score >= score_to_win)
					game_engine_end_game();
			}
			game_engine_state_message(player_index, king_message_you_are_on_the_hill, player_index);
		}
	}

	return;
}

static boolean king_engine_display_score(
	long player_index,
	long message,
	long message_player_index,
	wchar_t *buffer,
	long buffer_size)
{
	struct player_datum *player = player_get(player_index);
	boolean result = TRUE;
	long string_list_index;
	wchar_t *string;
	/* port: (the name the scoreboard shows: game_engine_player_shown_name) */
	wchar_t shown_name[GAME_ENGINE_SHOWN_NAME_LENGTH];

#ifdef HALO_GAME_BROWSER
	/* port: Headhunter's: on a hill, the player's place and skulls; nothing
	of who else is on it */
	if (headhunter_enabled() &&
		(message == king_message_enemy_on_the_hill || message == king_message_ally_on_the_hill ||
			message == king_message_you_are_on_the_hill))
	{
		boolean shown;

		headhunter_format_message(player_index, message,
			king_globals.score[player_get(message_player_index)->team_index], buffer, buffer_size, &shown);
		return shown;
	}
#endif
	switch (message)
	{
	case king_message_enemy_on_the_hill:
	case king_message_ally_on_the_hill:
	case king_message_you_are_on_the_hill:
		{
			struct player_datum *other_player = player_get(message_player_index);
			long score = king_globals.score[other_player->team_index]/TICKS_PER_SECOND;

			if (message == king_message_you_are_on_the_hill)
			{
				wchar_t *place_name = get_place_name(
					game_engine_get_place(player_index, _get_score_team));

				string_list_index = tag_loaded('ustr', "ui\\multiplayer_game_text");
				if (string_list_index != NONE)
				{
					string = unicode_string_list_get_string(
						string_list_index,
						_string_place_score_seconds);
				}
				else
					string = L"";
				usnprintf(buffer, buffer_size, ustring_format_checked(string, "sd"), place_name, score);
			}
			else if (message == king_message_ally_on_the_hill)
			{
				string_list_index = tag_loaded('ustr', "ui\\multiplayer_game_text");
				if (string_list_index != NONE)
				{
					string = unicode_string_list_get_string(
						string_list_index,
						_string_ally_name_is_on_the_hill_score_seconds);
				}
				else
					string = L"";
				usnprintf(buffer, buffer_size, ustring_format_checked(string, "sd"),
					game_engine_player_shown_name(message_player_index, shown_name, NUMBEROF(shown_name)), score);
			}
			else if (message == king_message_enemy_on_the_hill)
			{
				string_list_index = tag_loaded('ustr', "ui\\multiplayer_game_text");
				if (string_list_index != NONE)
				{
					string = unicode_string_list_get_string(
						string_list_index,
						_string_enemy_name_is_on_the_hill_score_seconds);
				}
				else
					string = L"";
				usnprintf(buffer, buffer_size, ustring_format_checked(string, "sd"),
					game_engine_player_shown_name(message_player_index, shown_name, NUMBEROF(shown_name)), score);
			}
			else
			{
				match_assert(
					"c:\\halo\\SOURCE\\game\\game_engine_king.c",
					0x3A2,
					!"unreachable");
			}
		}
		break;

	default:
		result = FALSE;
		break;
	}

	return result;
}

static long king_get_score(
	long player_index,
	enum get_score_type score_type)
{
	struct player_datum *player = player_get(player_index);

	if (score_type == _get_score_individual)
		return player->statistics.multiplayer_statistics.king_statistics.time_on_hill;

	return king_globals.score[player->team_index];
}

#ifdef HALO_GAME_BROWSER
/* port: whether a player is on a hill in play, as king_engine_player_update
found them this tick (Headhunter's deliveries: headhunter.c) */
boolean game_engine_king_player_on_hill(
	long player_index)
{
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);

	return VALID_INDEX(slot, MAXIMUM_KING_SCORE_SLOTS) && king_globals.on_the_hill[slot];
}

/* port: (the host) score added to a player's team's (their own in a free
for all), which its clients take with king_globals, and to their time on
the hill, which is their own score; the team's score after */
long game_engine_king_add_score(
	long player_index,
	long score)
{
	struct player_datum *player = player_get(player_index);
	struct king_statistics *statistics = &player->statistics.multiplayer_statistics.king_statistics;

	if (!VALID_INDEX(player->team_index, MAXIMUM_KING_SCORE_SLOTS))
		return 0;
	king_globals.score[player->team_index] += score;
	king_globals.score_tick[player->team_index] = game_time_get();
	/* (a short) */
	statistics->time_on_hill = (short)MIN(statistics->time_on_hill + score, 0x7FFF);
	return king_globals.score[player->team_index];
}
#endif

void render_dynamic_quad_initialize(
	void)
{
	short i;

	global_default_animation_colors[0] = *global_real_rgb_white;
	global_default_animation_colors[1] = *global_real_rgb_white;
	global_default_animation_colors[2] = *global_real_rgb_white;
	global_default_animation_colors[3] = *global_real_rgb_white;
	for (i = 0; i < NUMBER_OF_DEFAULT_ANIMATION_VALUES; i++)
		global_default_animation_values[i] = 0.0f;

	return;
}

void render_dynamic_quad(
	struct model_vertex_uncompressed *verts,
	long shader_index,
	struct render_lighting const *lighting,
	struct render_animation const *animation,
	real u_scale,
	real v_scale)
{
	long triangle_buffer_index;
	long vertex_buffer_index;

	rasterizer_globals.current_lock_operation = _rasterizer_lock_koth;
	triangle_buffer_index = rasterizer_dynamic_triangles_new(2);
	vertex_buffer_index = rasterizer_dynamic_vertices_new(_rasterizer_vertex_type_model_compressed, 4);
	if (triangle_buffer_index != NONE && vertex_buffer_index != NONE)
	{
		void *vertices = rasterizer_dynamic_vertices_lock(vertex_buffer_index);
		short *triangles = rasterizer_dynamic_triangles_lock(triangle_buffer_index);
		struct rasterizer_model_begin_parameters parameters;
		real_point3d centroid;
		struct shader *shader;

		rasterizer_geometry_compress_vertices(
			_rasterizer_vertex_type_model_uncompressed,
			4,
			vertices,
			4*sizeof(struct model_vertex_compressed),
			verts,
			4*sizeof(struct model_vertex_uncompressed));
		triangles[0] = 0;
		triangles[1] = 1;
		triangles[2] = 2;
		triangles[3] = 2;
		triangles[4] = 3;
		triangles[5] = 0;
		rasterizer_dynamic_triangles_unlock(triangle_buffer_index);
		rasterizer_dynamic_vertices_unlock(vertex_buffer_index);

		shader = shader_definition_get(shader_index);
		centroid.x = (verts[0].position.x + verts[1].position.x + verts[2].position.x + verts[3].position.x)*0.25f;
		centroid.y = (verts[0].position.y + verts[1].position.y + verts[2].position.y + verts[3].position.y)*0.25f;
		centroid.z = (verts[0].position.z + verts[1].position.z + verts[2].position.z + verts[3].position.z)*0.25f;

		csmemset(&parameters, 0, sizeof(parameters));
		parameters.unique_identifier = 1;
		parameters.skinning.node_matrices = global_identity4x3;
		parameters.skinning.node_matrix_count = 1;
		if (lighting)
		{
			parameters.lighting = *lighting;
		}
		else
		{
			parameters.lighting.ambient_color = *global_real_rgb_white;
			parameters.lighting.distant_light_count = 0;
			parameters.lighting.point_light_count = 0;
			parameters.lighting.reflection_tint_color = *global_real_argb_white;
			parameters.lighting.shadow_vector.i = 0.0f;
			parameters.lighting.shadow_vector.j = 1.0f;
			parameters.lighting.shadow_vector.k = 0.0f;
			parameters.lighting.shadow_color = *global_real_rgb_black;
		}
		if (animation)
		{
			parameters.animation = *animation;
		}
		else
		{
			parameters.animation.colors = global_default_animation_colors;
			parameters.animation.values = global_default_animation_values;
		}
		parameters.centroid = centroid;
		parameters.base_map_scale.i = u_scale;
		parameters.base_map_scale.j = v_scale;

		rasterizer_profile_enable(FALSE);
		rasterizer_models_begin(FALSE);
		rasterizer_model_begin(&parameters, TRUE);
		if (shader_type_is_transparent(shader->base.type))
		{
			rasterizer_model_transparent_geometry_submit(
				shader,
				0,
				NULL,
				triangle_buffer_index,
				2,
				NULL,
				vertex_buffer_index,
				&centroid,
				NULL);
		}
		else
		{
			rasterizer_model_draw(
				shader,
				0,
				NULL,
				triangle_buffer_index,
				2,
				NULL,
				vertex_buffer_index);
		}
		rasterizer_model_end();
		rasterizer_models_end();
		rasterizer_profile_enable(TRUE);
		rasterizer_dynamic_triangles_delete(triangle_buffer_index);
		rasterizer_dynamic_vertices_delete(vertex_buffer_index);
	}
	rasterizer_globals.current_lock_operation = _rasterizer_lock_none;

	return;
}

static wchar_t *king_get_score_header_string(
	wchar_t *buffer)
{
	long string_list_index = tag_loaded('ustr', "ui\\multiplayer_game_text");
	wchar_t const *string;

#ifdef HALO_GAME_BROWSER
	/* port: Headhunter's scores are skulls */
	if (headhunter_enabled())
		return headhunter_format_score_name(buffer);
#endif
	if (string_list_index != NONE)
	{
		string = unicode_string_list_get_string(
			string_list_index,
			_string_time);
	}
	else
	{
		string = L"";
	}
	/* port: bounded (a map's text, into its callers' score_string[256]) */
	ustrncpy_terminated(buffer, string, 256);

	return buffer;
}

static boolean king_engine_goal_matches_player(
	long player_index,
	long goal_index)
{
	boolean matches = !king_globals.on_the_hill[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)];

	return matches;
}

static void king_engine_update(
	void)
{
	short hill_tries;

	/* (a client of the distributed netcode has the host's hill) */
	if (!network_game_distributed_client() &&
		game_engine_can_score() &&
		game_engine_get_variant()->game_engine_variant.king.moving_hill &&
		--king_globals.hill_timer == 0)
	{
		/* port: the hill in play before it moves (Headhunter's word of it) */
		long previous_hill_id = king_globals.hill_id;

		king_globals.hill_timer = HILL_MOVE_TIME; HALO2({ extern long h3_gameplay_hill_move_ticks(long ticks); king_globals.hill_timer = h3_gameplay_hill_move_ticks(king_globals.hill_timer); /* port: a Halo 3 level's hill moves at Halo 3's times (h3_gameplay.c) */ })
		king_globals.hill_id = find_next_hill(king_globals.hill_id);
		find_hill();
		game_engine_play_multiplayer_sound(_multiplayer_sound_hill_move);
		/* port: and no more tries than there are hills: a map whose hills
		have no area (two flags, or flags in a line) has none to find, and
		the next hill of one hill is itself */
		hill_tries = 0;
		while (king_globals.hill_point_count == 0)
		{
			error(2, "failed to find hill #%d most likely bad point placement", king_globals.hill_id);
			if (king_globals.hill_id == 0 || ++hill_tries >= MAXIMUM_HILLS)
				break;

			king_globals.hill_id = find_next_hill(king_globals.hill_id);
			find_hill();
			game_engine_play_multiplayer_sound(_multiplayer_sound_hill_move);
		}
		/* port: and Headhunter's chat says so, when it went elsewhere
		(port/linux/game/headhunter.c) */
		if (king_globals.hill_id != previous_hill_id)
			headhunter_hills_moved();
	}

	if (king_globals.hill_point_count > 0)
	{
		real_point3d position = king_globals.hill_center;

		/* port: Headhunter's hills show the skull (headhunter_hill_nav_point) */
		game_engine_set_goal_position(0, &position, 0.0f, headhunter_hill_nav_point(), NONE, NONE, NONE);
	}
	else
	{
		console_printf(FALSE, "FAILED TO FIND HILL");
	}
#ifdef HALO_GAME_BROWSER
	/* port: and an OpenCE host's other hills, each its goal after the first */
	{
		short hill_index;

		for (hill_index = 0; hill_index < OPENCE_WIRE_KING_EXTRA_HILLS; hill_index++)
		{
			struct king_hill_shape const *shape = &king_extra_hills.shapes[hill_index];

			if (hill_index < king_extra_hills.count && shape->point_count > 0)
			{
				real_point3d position = shape->center;

				game_engine_set_goal_position(hill_index + 1, &position, 0.0f, headhunter_hill_nav_point(), NONE, NONE,
					NONE);
			}
			else if (game_engine_get_goal_in_use(hill_index + 1))
				game_engine_clear_goal_position(hill_index + 1);
		}
	}
#endif
	king_calculate_hill_state();
#ifdef HALO_GAME_BROWSER
	/* port: Headhunter's skulls (the host's: headhunter.c) */
	if (headhunter_enabled())
		headhunter_update();
#endif

	return;
}


/* ---------- private code */

static void point3d_to_point2d(
	real_point3d const *points,
	real_point2d *points2d,
	long point_count)
{
	long i;

	for (i = 0; i < point_count; i++)
	{
		points2d[i].x = points[i].x;
		points2d[i].y = points[i].y;
	}

	return;
}

/* port: find_hill's search for any hill: its points (the flags' convex
hull), its hull in the plane, its middle, top and bottom; *point_count 0
for none (and the rest left) */
static void king_find_hill_shape(
	long hill_id,
	long *hill_point_count,
	real_point3d *hill_points,
	real_point2d *convex_hull,
	real_point3d *hill_center,
	real *hill_top,
	real *hill_bottom)
{
	struct scenario *scenario = global_scenario_get();
	long flag_indices[MAXIMUM_HILL_POINTS];
	real_point3d points[MAXIMUM_HILL_POINTS];
	real_point2d points2d[MAXIMUM_HILL_POINTS];
	short hull_indices[MAXIMUM_HILL_POINTS];
	real_point3d minimum, maximum;
	long point_count;
	short hull_point_count;
	long i;

	point_count = find_netgame_flags(
		NULL,
		0.0f,
		0.0f,
		_netgame_flag_hill,
		(short)hill_id,
		MAXIMUM_HILL_POINTS,
		flag_indices);
	*hill_point_count = point_count;
	if (point_count)
	{
		for (i = 0; i < point_count; i++)
		{
			struct scenario_netgame_flag *flag = TAG_BLOCK_GET_ELEMENT(
				&scenario->netgame_flags,
				flag_indices[i],
				struct scenario_netgame_flag);

			match_assert(
				"c:\\halo\\SOURCE\\game\\game_engine_king.c",
				0xDE,
				NULL != flag);
			points[i] = flag->position;
		}
		if (point_count == 1)
		{
			points[1] = points[0];
			points[2] = points[0];
			points[3] = points[0];
			points[0].x -= 1.0f;
			points[0].y -= 1.0f;
			points[1].x += 1.0f;
			points[1].y -= 1.0f;
			points[2].x -= 1.0f;
			points[2].y += 1.0f;
			points[3].x += 1.0f;
			points[3].y += 1.0f;
			point_count = 4;
		}
		point3d_to_point2d(points, points2d, point_count);
		hull_point_count = convex_hull2d(point_count, points2d, hull_indices);
		for (i = 0; i < hull_point_count; i++)
		{
			hill_points[i] = points[hull_indices[i]];
			convex_hull[i] = points2d[hull_indices[i]];
		}
		*hill_point_count = hull_point_count;

		minimum = hill_points[0];
		maximum = hill_points[0];
		for (i = 0; i < hull_point_count; i++)
		{
			minimum.x = MIN(minimum.x, hill_points[i].x);
			minimum.y = MIN(minimum.y, hill_points[i].y);
			minimum.z = MIN(minimum.z, hill_points[i].z);
			maximum.x = MAX(maximum.x, hill_points[i].x);
			maximum.y = MAX(maximum.y, hill_points[i].y);
			maximum.z = MAX(maximum.z, hill_points[i].z);
		}
		*hill_bottom = minimum.z - 0.1f;
		*hill_top = maximum.z + 0.8f;
		hill_center->x = (maximum.x + minimum.x)*0.5f;
		hill_center->y = (maximum.y + minimum.y)*0.5f;
		hill_center->z = (maximum.z + minimum.z)*0.5f; HALO2({ extern boolean h2_rules_level(void); long all_indices[64]; long all_count; real bottom = minimum.z; real top = maximum.z; if (h2_rules_level()) { all_count = find_netgame_flags(NULL, 0.0f, 0.0f, _netgame_flag_hill, (short)hill_id, NUMBEROF(all_indices), all_indices); for (i = 0; i < all_count; i++) { struct scenario_netgame_flag *flag = TAG_BLOCK_GET_ELEMENT( &scenario->netgame_flags, all_indices[i], struct scenario_netgame_flag); bottom = MIN(bottom, flag->position.z); top = MAX(top, flag->position.z); } *hill_bottom = bottom - 0.1f; *hill_top = top + 0.8f; { void platform_log(char const *format, ...); platform_log("king: hill %ld at (%.2f %.2f %.2f) of %ld points, %d corners, heights %.2f..%.2f", hill_id, hill_center->x, hill_center->y, hill_center->z, all_count, hull_point_count, bottom, top); } } })
	}

	return;
}

static void find_hill(
	void)
{
	king_find_hill_shape(king_globals.hill_id, &king_globals.hill_point_count, king_globals.hill_points,
		king_globals.convex_hull, &king_globals.hill_center, &king_globals.hill_top, &king_globals.hill_bottom);

	return;
}

/* port: whether a point is within a hill's outline, between its bottom and
top (player_inside_hill's test, for any hill) */
static boolean king_point_inside_hill(
	real_point3d const *position,
	long hill_point_count,
	real_point2d const *convex_hull,
	real hill_top,
	real hill_bottom)
{
	boolean inside = FALSE;

	if (position->z >= hill_bottom && position->z <= hill_top)
	{
		real_point2d point;

		point.x = position->x;
		point.y = position->y;
		inside = convex_hull2d_test_point(hill_point_count, convex_hull, &point, 0.0f);
	}
	return inside;
}

#ifdef HALO_HALO2
/* port: whether a point is within the hill in play, by player_inside_hill's
test (the bots on a Halo 2 level, which keep to the hill as they fight:
h2_bots.c; asked by them alone, so no game's state changes) */
boolean game_engine_king_point_on_hill(
	real_point3d const *position)
{
	return king_point_inside_hill(position, king_globals.hill_point_count, king_globals.convex_hull,
		king_globals.hill_top, king_globals.hill_bottom);
}

/* port: the middle of the hill in play, FALSE when there is none (Halo 2's
spawn influences at the hill: h2_rules.c; it reads, nothing changes) */
boolean game_engine_king_hill_center(
	real_point3d *center)
{
	if (game_engine_get_variant()->game_engine_index != game_engine_king || king_globals.hill_point_count <= 0)
		return FALSE;
	*center = king_globals.hill_center;
	return TRUE;
}
#endif

static boolean player_inside_hill(
	long player_index)
{
	boolean inside = FALSE;

	if (player_index != NONE)
	{
		struct player_datum *player = player_get(player_index);

		if (player->unit_index != NONE)
		{
			struct unit_datum *unit = unit_get(player->unit_index);
			real_point3d const *position = &unit->object.bounding_sphere_center;

			inside = king_point_inside_hill(position, king_globals.hill_point_count, king_globals.convex_hull,
				king_globals.hill_top, king_globals.hill_bottom);
#ifdef HALO_GAME_BROWSER
			/* port: or one of an OpenCE host's others */
			{
				long hill_index;

				for (hill_index = 0; !inside && hill_index < king_extra_hills.count; hill_index++)
				{
					struct king_hill_shape const *shape = &king_extra_hills.shapes[hill_index];

					inside = shape->point_count > 0 &&
						king_point_inside_hill(position, shape->point_count, shape->convex_hull, shape->top, shape->bottom);
				}
			}
#endif
		}
	}

	return inside;
}

static void king_calculate_hill_state(
	void)
{
	struct player_datum *player;

	if (game_engine_has_teams())
	{
		struct data_iterator player_iterator;
		long red_count = 0;
		long blue_count = 0;

		data_iterator_new(&player_iterator, player_data);
		player = (struct player_datum *)data_iterator_next(&player_iterator);
		while (player)
		{
			if (king_globals.on_the_hill[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_iterator.datum_index)])
			{
				if (player->team_index)
					blue_count++;
				else
					red_count++;
			}
			player = (struct player_datum *)data_iterator_next(&player_iterator);
		}

		if (blue_count)
		{
			if (red_count)
			{
				king_globals.hill_state = king_hill_contested;
				/* port: (none of the announcer's hill lines in Headhunter, where
				the hill takes skulls and its time scores nothing) */
				if (king_globals.hill_controlled_count > HILL_CONTROL_TIME && !headhunter_enabled())
					game_engine_play_multiplayer_sound(_multiplayer_sound_hill_contested);
				king_globals.hill_controlled_count = 0;
			}
			else
			{
				if (king_globals.hill_state == king_hill_controlled_blue)
					king_globals.hill_controlled_count++;
				else
					king_globals.hill_controlled_count = 0;
				king_globals.hill_state = king_hill_controlled_blue;
			}
		}
		else if (!red_count)
		{
			king_globals.hill_state = king_hill_uncontrolled;
			king_globals.hill_controlled_count = 0;
		}
		else
		{
			if (king_globals.hill_state == king_hill_controlled_red)
				king_globals.hill_controlled_count++;
			else
				king_globals.hill_controlled_count = 0;
			king_globals.hill_state = king_hill_controlled_red;
		}
	}
	else
	{
		struct data_iterator player_iterator;
		long player_count = 0;
		long controller;

		data_iterator_new(&player_iterator, player_data);
		player = (struct player_datum *)data_iterator_next(&player_iterator);
		while (player)
		{
			if (king_globals.on_the_hill[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_iterator.datum_index)])
			{
				controller = player_iterator.datum_index;
				player_count++;
			}
			player = (struct player_datum *)data_iterator_next(&player_iterator);
		}

		if (player_count > 1)
		{
			king_globals.hill_state = king_hill_contested;
			/* port: (nor here) */
			if (king_globals.hill_controlled_count > HILL_CONTROL_TIME && !headhunter_enabled())
				game_engine_play_multiplayer_sound(_multiplayer_sound_hill_contested);
			king_globals.hill_controlled_count = 0;
			king_globals.hill_previous_controller = NONE;
		}
		else if (player_count)
		{
			if (king_globals.hill_state == king_hill_controlled &&
				controller == king_globals.hill_previous_controller)
			{
				king_globals.hill_controlled_count++;
			}
			else
			{
				king_globals.hill_controlled_count = 0;
				king_globals.hill_previous_controller = controller;
			}
			king_globals.hill_state = king_hill_controlled;
		}
		else
		{
			king_globals.hill_previous_controller = NONE;
			king_globals.hill_state = king_hill_uncontrolled;
			king_globals.hill_controlled_count = 0;
		}
	}

	/* port: (nor "hill controlled") */
	if (king_globals.hill_controlled_count == HILL_CONTROL_TIME && !headhunter_enabled())
		game_engine_play_multiplayer_sound(_multiplayer_sound_hill_controlled);

	return;
}

static long find_next_hill(
	long hill_id)
{
	/* port: with no other hill (a map with one), the same hill. January left
	it unset, and king_engine_update could loop looking for a hill */
	long next_hill_id = hill_id;
	short start_index = random_range(0, king_engine_num_hills);
	short i;

	for (i = 0; i < king_engine_num_hills; i++)
	{
		short hill_index = (start_index + i)%king_engine_num_hills;

		if (hill_id != king_engine_hills[hill_index])
			return king_engine_hills[hill_index];
	}

	/* January and the later Xbox build both leave the no-candidate result
	 * undefined. The caller expects maps to provide at least two hill ids. */
	return next_hill_id;
}

/* ---------- engine table */

struct game_engine king_engine =
{
	"king",
	game_engine_king,
	king_engine_dispose,
	king_engine_initialize_for_new_map,
	king_engine_dispose_from_old_map,
	king_engine_player_added,
	king_engine_game_ending,
	king_engine_game_starting,
	king_engine_statistics_append,
	king_engine_handle_client_message,
	king_engine_handle_server_message,
	king_engine_pregame_post_rasterize,
	king_engine_post_rasterize,
	king_engine_player_update,
	NULL,
	NULL,
	NULL,
	king_engine_update,
	king_get_score,
	king_get_score_string,
	king_get_score_header_string,
	king_get_team_score_string,
#ifdef HALO_GAME_BROWSER
	king_engine_allow_pick_up,
#else
	NULL,
#endif
	king_engine_player_damaged_player,
	king_engine_player_killed_player,
	king_engine_display_score,
	NULL,
	king_engine_prespawn_player_update,
	NULL,
	NULL,
	king_engine_goal_matches_player,
	NULL,
	NULL,
	NULL,
};

typedef char verify_king_network_state_size[
	sizeof(struct king_globals) <= GAME_ENGINE_MAXIMUM_NETWORK_STATE_SIZE ? 1 : -1];

#ifdef HALO_PORT_CONSOLE_LIMITS
/* port: the console's limits: a PC host's state, by its fields
(game_engine_network_state_fold) */
static struct game_engine_network_state_field const king_network_state_fields[] =
{
	{ sizeof(long), TRUE, 0, sizeof(long) }, /* score (by team: a player's in free for all) */
	{ sizeof(long), TRUE, 0, sizeof(long) }, /* score_tick */
	{ sizeof(boolean), TRUE, 0, 0 }, /* on_the_hill */
	/* the hill, from hill_point_count to hill_timer: every part a long or a
	real */
	{ sizeof(struct king_globals) - offsetof(struct king_globals, hill_point_count), FALSE, 0, sizeof(long) },
};

#define KING_NETWORK_STATE_FIELDS ((long)(sizeof(king_network_state_fields) / sizeof(king_network_state_fields[0])))
#endif

/* the size of a host's King state this build reads: its own, or (the
console's limits) a PC host's at the network's 128 slots */
static boolean king_network_state_size_read(
	long size)
{
	if (size == (long)sizeof(struct king_globals))
		return TRUE;
#ifdef HALO_PORT_CONSOLE_LIMITS
	if (size == game_engine_network_state_fields_size(king_network_state_fields, KING_NETWORK_STATE_FIELDS))
		return TRUE;
#endif
	return FALSE;
}

/* port: the plain part of a host's King state of size bytes: the whole of
it, or, from an OpenCE host playing more than one hill at once (its
Multi-Hill King, its 46's Headhunter), all but the block of hills it sends
past the plain state (opence_wire.h: OPENCE_WIRE_KING_HILLS_SIZE bytes,
little-endian whatever the machine, so read as bytes before and after the
byte swap alike). The plain part is the same as a one-hill game's (in
Headhunter, the bytes of who is on the hill count skulls: a client of ours
never reads them). NONE for a size this build doesn't read. Our hosts never
send the block (game_engine_king_write_network_state) */
static long king_network_state_plain_size(
	byte const *buffer,
	long size)
{
	long plain_size = size - OPENCE_WIRE_KING_HILLS_SIZE;

	if (king_network_state_size_read(size))
		return size;
	if (plain_size > 0 && king_network_state_size_read(plain_size) &&
		opence_wire_king_state_plain(buffer, size, plain_size, NULL) == plain_size)
	{
		static boolean told = FALSE;

		if (!told)
		{
			told = TRUE;
			error(3, "cross-play: the host plays King of the Hill with more than one hill; this build shows one");
		}
		return plain_size;
	}
	return NONE;
}

/* the distributed netcode (port/linux/game/network_distributed.c): the game
type's state the host sends its clients */
long game_engine_king_write_network_state(
	byte *buffer,
	long size)
{
	if (size < (long)sizeof(king_globals))
		return 0;
	csmemcpy(buffer, &king_globals, sizeof(king_globals));
#ifdef HALO_GAME_BROWSER
	/* port: Headhunter's skulls carried, in the bytes of on_the_hill, which
	no client reads (game_engine_king_read_network_state), as OpenCE's hosts
	send them */
	if (headhunter_enabled())
		headhunter_write_carried(buffer + offsetof(struct king_globals, on_the_hill), NUMBEROF(king_globals.on_the_hill));
#endif
	return sizeof(king_globals);
}

#ifdef HALO_GAME_BROWSER
/* port: (a client) an OpenCE host's other hills, from its block past the
plain state of plain_size bytes (none without one), each found by its id as
the first is; a hill already found is kept */
static void king_read_extra_hills(
	byte const *buffer,
	long size,
	long plain_size)
{
	struct opence_wire_king_hills hills;
	long hill_index;

	if (size == plain_size || opence_wire_king_state_plain(buffer, size, plain_size, &hills) != plain_size)
		hills.count = 0;
	for (hill_index = 0; hill_index < OPENCE_WIRE_KING_EXTRA_HILLS; hill_index++)
	{
		struct king_hill_shape *shape = &king_extra_hills.shapes[hill_index];

		if (hill_index >= hills.count)
		{
			shape->point_count = 0;
			shape->hill_id = NONE;
			continue;
		}
		if (shape->point_count > 0 && shape->hill_id == hills.hill_ids[hill_index])
			continue;
		shape->hill_id = hills.hill_ids[hill_index];
		shape->point_count = 0;
		king_find_hill_shape(shape->hill_id, &shape->point_count, shape->points, shape->convex_hull, &shape->center,
			&shape->top, &shape->bottom);
	}
	king_extra_hills.count = hills.count;
}
#endif

/* a client: the sounds of a team's score passing from previous_score to
score (the host's as king_engine_player_update plays them each tick) */
static void king_client_score_sounds(
	long team_index,
	long previous_score,
	long score)
{
	long score_to_win = game_engine_get_variant()->universal_variant.score_to_win*TICKS_PER_MINUTE; HALO2(if (__extension__ ({ int h3_net_score_seconds(void); h3_net_score_seconds(); })) score_to_win /= 60;)

	if (score <= previous_score || previous_score < 0)
		return;
	if (previous_score < score_to_win - HILL_30_SECOND_WARNING &&
		score >= score_to_win - HILL_30_SECOND_WARNING)
	{
		if (game_engine_has_teams())
		{
			game_engine_play_multiplayer_sound(
				team_index ?
					_multiplayer_sound_blue_30_seconds :
					_multiplayer_sound_red_30_seconds);
		}
		else
		{
			game_engine_play_multiplayer_sound(_multiplayer_sound_30_seconds);
		}
	}
	if (previous_score < score_to_win - HILL_60_SECOND_WARNING &&
		score >= score_to_win - HILL_60_SECOND_WARNING)
	{
		if (game_engine_has_teams())
		{
			game_engine_play_multiplayer_sound(
				team_index ?
					_multiplayer_sound_blue_60_seconds :
					_multiplayer_sound_red_60_seconds);
		}
		else
		{
			game_engine_play_multiplayer_sound(_multiplayer_sound_60_seconds);
		}
	}
	if (score / HILL_SCORE_SOUND_INTERVAL > previous_score / HILL_SCORE_SOUND_INTERVAL &&
		score < score_to_win)
	{
		game_engine_play_multiplayer_sound(_multiplayer_sound_countdown_timer_end);
	}

	return;
}

/* a client takes the host's scores and which hill it is, and finds the
hill's points itself (not the host's count of them, which the hill's
drawing indexes by), and who is on the hill and the hill's state (which
king_calculate_hill_state keeps from what it sees, sounding as it changes) */
boolean game_engine_king_read_network_state(
	byte const *buffer,
	long size,
	boolean first)
{
	struct king_globals state;
	long team_index;
	long whole_size = size;
#ifdef HALO_PORT_CONSOLE_LIMITS
	long folded;
#endif

	/* (an OpenCE host's game of more than one hill: its block of hills past
	the plain state is read apart, the plain part as ever) */
	size = king_network_state_plain_size(buffer, size);
	if (size == NONE)
		return FALSE;
#ifdef HALO_GAME_BROWSER
	king_read_extra_hills(buffer, whole_size, size);
#else
	(void)whole_size;
#endif
#ifdef HALO_PORT_CONSOLE_LIMITS
	folded = game_engine_network_state_fold(buffer, size, &state, sizeof(state), king_network_state_fields,
		KING_NETWORK_STATE_FIELDS, "king");

	if (folded == FALSE)
		return FALSE;
	if (folded == NONE)
#endif
	if (size != (long)sizeof(state))
		return FALSE;
	else
		csmemcpy(&state, buffer, sizeof(state));
	for (team_index = 0; team_index < (long)NUMBEROF(state.score); team_index++)
	{
		if (!first)
			king_client_score_sounds(team_index, king_globals.score[team_index], state.score[team_index]);
	}
#ifdef HALO_GAME_BROWSER
	/* port: and Headhunter's skulls carried (game_engine_king_write_network_state) */
	if (headhunter_enabled())
		headhunter_read_carried((byte const *)state.on_the_hill, NUMBEROF(state.on_the_hill));
#endif
	csmemcpy(king_globals.score, state.score, sizeof(king_globals.score));
	csmemcpy(king_globals.score_tick, state.score_tick, sizeof(king_globals.score_tick));
	king_globals.hill_timer = state.hill_timer;
	if (state.hill_id != king_globals.hill_id)
	{
		king_globals.hill_id = state.hill_id;
		find_hill();
		if (!first)
			game_engine_play_multiplayer_sound(_multiplayer_sound_hill_move);
	}
	return TRUE;
}

#ifdef HALO_BIG_ENDIAN
/* port: (game_engine.h) the state in the wire's byte order, either way */
void game_engine_king_network_state_byte_swap(
	byte *buffer,
	long size)
{
	struct king_globals *state = (struct king_globals *)buffer;

	/* (a block of hills past the plain state stays little-endian: it is
	read as bytes) */
	size = king_network_state_plain_size(buffer, size);
	if (size == NONE)
		return;
#ifdef HALO_PORT_CONSOLE_LIMITS
	/* (a PC host's, at the network's 128 slots, which the read folds) */
	if (game_engine_network_state_fields_byte_swap(buffer, size, sizeof(*state), king_network_state_fields,
		KING_NETWORK_STATE_FIELDS))
	{
		return;
	}
#endif
	if (size != (long)sizeof(*state))
		return;
	GAME_ENGINE_NETWORK_STATE_SWAP(state, score, score_tick, sizeof(long));
	/* (who is on the hill: booleans, bytes; then the hill, every part of it
	a long or a real) */
	GAME_ENGINE_NETWORK_STATE_SWAP(state, hill_point_count, hill_timer, sizeof(long));
}
#endif

#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE)
/* port: a Custom Edition server's King of the Hill scores (port/linux/
game/ce_game.c): ticks, by team (a free-for-all's player its own), count
of them */
void game_engine_king_set_scores(
	long const *scores,
	long count)
{
	long index;

	for (index = 0; index < count && index < (long)NUMBEROF(king_globals.score); index++)
		king_globals.score[index] = scores[index];
}

/* port: and its hill (0 to 15), found here as a client of the distributed
netcode finds the host's; sound: the hill's move is heard */
void game_engine_king_set_hill(
	long hill_id,
	boolean sound)
{
	if (hill_id == king_globals.hill_id)
		return;
	king_globals.hill_id = hill_id;
	find_hill();
	if (sound)
		game_engine_play_multiplayer_sound(_multiplayer_sound_hill_move);
}
#endif

#ifdef HALO_SERVER_BOTS
/* port: a dedicated server's bots (server_bots_hooks.h): the hill's middle,
how far it reaches from it (its farthest corner), and whether a player
(absolute index) is on it, when a king of the hill game has a hill */
extern struct game_engine *game_engine;

boolean king_bot_hill(
	real_point3d *center)
{
	if (game_engine != &king_engine || king_globals.hill_point_count <= 0)
		return FALSE;
	*center = king_globals.hill_center;
	return TRUE;
}

boolean king_bot_hill_reach(
	real *radius)
{
	long point_index;
	real most = 0.f;

	if (game_engine != &king_engine || king_globals.hill_point_count <= 0)
		return FALSE;
	for (point_index = 0; point_index < king_globals.hill_point_count; point_index++)
	{
		real dx = king_globals.hill_points[point_index].x - king_globals.hill_center.x;
		real dy = king_globals.hill_points[point_index].y - king_globals.hill_center.y;
		real reach = (real)sqrt(dx * dx + dy * dy);

		if (reach > most)
			most = reach;
	}
	*radius = most;
	return TRUE;
}

boolean king_bot_player_on_hill(
	long player_absolute_index)
{
	return game_engine == &king_engine && player_absolute_index >= 0 &&
		player_absolute_index < (long)NUMBEROF(king_globals.on_the_hill) &&
		king_globals.on_the_hill[player_absolute_index];
}
#endif
