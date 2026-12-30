/*
GAME_ENGINE_SLAYER.C

symbols in this file:
000A3CF0 0050:
	_target_is_eligible (0000)
000A3D40 0010:
	_slayer_engine_dispose (0000)
000A3D50 0030:
	_slayer_engine_initialize_for_new_map (0000)
000A3D80 0010:
	_slayer_engine_dispose_from_old_map (0000)
000A3D90 0030:
	_slayer_engine_player_added (0000)
000A3DC0 0010:
	_slayer_engine_game_ending (0000)
000A3DD0 0020:
	_slayer_engine_game_starting (0000)
000A3DF0 0010:
	_slayer_engine_statistics_append (0000)
000A3E00 0010:
	_slayer_engine_handle_client_message (0000)
000A3E10 0010:
	_slayer_engine_handle_server_message (0000)
000A3E20 0010:
	_slayer_engine_pregame_post_rasterize (0000)
000A3E30 0010:
	_slayer_engine_post_rasterize (0000)
000A3E40 0010:
	_slayer_engine_update (0000)
000A3E50 0010:
	_slayer_engine_allow_pick_up (0000)
000A3E60 0010:
	_slayer_engine_player_damaged_player (0000)
000A3E70 0110:
	_update_speed_for_score (0000)
000A3F80 0040:
	_slayer_engine_adjust_score (0000)
000A3FC0 0010:
	_slayer_engine_prespawn_player_update (0000)
000A3FD0 0040:
	_slayer_get_score (0000)
000A4010 0010:
	_slayer_test_flag (0000)
000A4020 0030:
	_slayer_get_score_string (0000)
000A4050 0060:
	_slayer_get_score_header_string (0000)
000A40B0 0030:
	_slayer_get_team_score_string (0000)
000A40E0 0190:
	_find_next_target (0000)
000A4270 0090:
	_slayer_engine_player_killed_player (0000)
000A4300 0280:
	_slayer_engine_display_score (0000)
000A4580 0190:
	_slayer_player_update (0000)
0025C190 0014:
	??_C@_0BE@HDNMKCGO@next_target?5?$CB?$DN?5NONE?$AA@ (0000)
0025C1A4 0029:
	??_C@_0CJ@GAGEHHLD@c?3?2halo?2SOURCE?2game?2game_engine_@ (0000)
0025C1D0 0036:
	??_C@_0DG@HCMPGGBD@?$CIindex?5?$DO?$DN?50?$CJ?5?$CG?$CG?5?$CIindex?5?$DM?5MULTIPL@ (0000)
0025C208 0004:
	__real@373a69dc (0000)
0025C20C 0004:
	__real@38e90453 (0000)
002DE670 0088:
	_slayer_engine (0000)
0043ED80 0080:
	_slayer_globals (0000)
*/

/* ---------- headers */

#include "cseries/cseries.h"

#include "game/game_engine_place.h"
#include "game/game_engine_slayer.h"
#include "game/players.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "tag_files/tag_groups.h"
#include "text/text_group.h"
#include "text/unicode.h"
#include "units/units.h"
#ifdef HALO_GAME_BROWSER
#include "game/game_modes.h" /* port: a mode that keeps the scores (docs/modes.md) */
#endif

/* ---------- constants */

enum
{
	_multiplayer_sound_slayer = 0x15,
	_multiplayer_sound_team_slayer = 0x23,
	_slayer_message_new_target = 0x1E,
	_game_engine_message_show_score = 0x16,
	_string_score = 0x9A,
	_string_n_team_n = 0xB3,
	_string_new_target_name = 0xB4,
	_string_name_kills_score_n_team_score_of_max = 0xB5,
	_string_name_kills_score_of_max = 0xB6,
	_game_engine_test_flag_rasterize_score = 1,
	/* port: the native builds' session limit (halo_port_limits.h) */
	_slayer_maximum_players = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
};

/* ---------- macros */


#define GET_MULTIPLAYER_GAME_TEXT(index) \
	(((string_list_index = tag_loaded( \
		UNICODE_STRING_LIST_TAG, \
		"ui\\multiplayer_game_text")) != NONE) \
		? unicode_string_list_get_string(string_list_index, (index)) \
		: L"")

/* ---------- structures */

struct slayer_globals
{
	/* port: indexed by team (free for all gives every player a team) and by
	absolute player index, so both follow the session player limit */
	long team_score[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	long individual_score[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
};

/* January's layout; the port's arrays are larger */

/* ---------- prototypes */

static boolean target_is_eligible(
	long player_index,
	long current_target_player_index,
	long candidate_player_index);

static void slayer_engine_adjust_score(
	long player_index,
	long score_delta);

static void find_next_target(
	long player_index);

/* ---------- globals */

static struct slayer_globals slayer_globals = { 0 };

/* network_game_globals.c's */
boolean network_game_distributed_client(void);

/* ---------- code */

static void slayer_engine_dispose(
	void)
{
	return;
}

static boolean slayer_engine_initialize_for_new_map(
	void)
{
	csmemset(slayer_globals.team_score, 0, sizeof(slayer_globals.team_score));
	csmemset(slayer_globals.individual_score, 0, sizeof(slayer_globals.individual_score));

	return TRUE;
}

static void slayer_engine_dispose_from_old_map(
	void)
{
	return;
}

static void slayer_engine_game_ending(
	void)
{
	return;
}

static void slayer_engine_post_rasterize(
	void)
{
	return;
}

static void slayer_engine_player_damaged_player(
	long damaging_player_index,
	long dead_player_index,
	boolean damage_type)
{
	return;
}

static void slayer_engine_prespawn_player_update(
	long player_index)
{
	return;
}

static void slayer_engine_statistics_append(
	long statistic)
{
	return;
}

static void slayer_engine_handle_client_message(
	void *message)
{
	return;
}

static void slayer_engine_handle_server_message(
	void *message)
{
	return;
}

static void slayer_engine_pregame_post_rasterize(
	void)
{
	return;
}

static void slayer_engine_update(
	void)
{
	return;
}

static void slayer_engine_player_added(
	long player_index)
{
	struct player_datum *player = player_get(player_index);
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);

	player->multiplayer_special = NONE;
	/* port: a player joining the game in progress can take the slot of one
	who quit (network_game_spawn_player): not that player's score, nor in
	free for all, where the slot is the team, the team's */
	slayer_globals.individual_score[slot] = 0;
	if (!game_engine_has_teams())
		slayer_globals.team_score[slot] = 0;

	return;
}

static void slayer_engine_game_starting(
	void)
{ HALO2(if (!__extension__ ({ extern boolean h3_hud_messages_level(void); h3_hud_messages_level(); })) /* port: a Halo 3 level's start is its own event's (h3_hud_messages.c) */)
	game_engine_play_multiplayer_sound(
		game_engine_has_teams()
			? _multiplayer_sound_team_slayer
			: _multiplayer_sound_slayer);

	return;
}

static boolean slayer_engine_allow_pick_up(
	long unit_index,
	long weapon_index)
{
	return TRUE;
}

static long slayer_get_score(
	long player_index,
	enum get_score_type score_type)
{
	struct player_datum *player = player_get(player_index);

	if (score_type == _get_score_team)
		return slayer_globals.team_score[player->team_index];

	return slayer_globals.individual_score[
		DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)];
}

static boolean slayer_test_flag(
	long flag)
{
	boolean result = FALSE;

	switch (flag)
	{
	case _game_engine_test_flag_rasterize_score:
		result = TRUE;
		break;
	}

	return result;
}

static wchar_t *slayer_get_score_string(
	long player_index,
	wchar_t *buffer)
{
	usprintf(
		buffer,
		L"%d",
		slayer_globals.individual_score[
			DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)]);

	return buffer;
}

static wchar_t *slayer_get_score_header_string(
	wchar_t *buffer)
{
	long string_list_index;

	/* port: bounded (a map's text, into its callers' score_string[256]) */
	ustrncpy_terminated(buffer, GET_MULTIPLAYER_GAME_TEXT(_string_score), 256);

	return buffer;
}

static wchar_t *slayer_get_team_score_string(
	long team_index,
	wchar_t *buffer)
{
	usprintf(
		buffer,
		L"%d",
		slayer_globals.team_score[team_index]);

	return buffer;
}

/* ---------- private code */

static boolean target_is_eligible(
	long player_index,
	long current_target_player_index,
	long candidate_player_index)
{
	boolean eligible = FALSE;
	struct player_datum *player = player_get(player_index);
	struct player_datum *candidate_player = player_get(candidate_player_index);

	if (candidate_player_index != player_index &&
		candidate_player_index != current_target_player_index &&
		candidate_player->team_index != player->team_index &&
		candidate_player->unit_index != NONE)
	{
		eligible = TRUE;
	}

	return eligible;
}

void update_speed_for_score(
	long dead_player_index,
	long killing_player_index)
{
	struct player_datum *killing_player = player_get(killing_player_index);
	struct player_datum *dead_player = player_get(dead_player_index); HALO2({ extern boolean h2_rules_speed_for_score(void); /* port: no speed for a kill or a death on a Halo 2 or Halo 3 level (h2_rules.c) */ if (!h2_rules_speed_for_score()) return; })

	if (!game_engine_get_variant()->game_engine_variant.slayer.no_kill_penalty)
	{
		killing_player->speed_multiplier -= 0.02f;
		if (killing_player->speed_multiplier >= 1.0f)
		{
			killing_player->speed_multiplier -= 0.15000001f;
			killing_player->speed_multiplier = MAX(
				killing_player->speed_multiplier,
				1.0f);
		}

		killing_player->speed_multiplier = MAX(
			killing_player->speed_multiplier,
			0.89999998f);
	}

	if (!game_engine_get_variant()->game_engine_variant.slayer.no_death_bonus)
	{
		dead_player->speed_multiplier += 0.1f;
		if (dead_player->speed_multiplier <= 1.0f)
		{
			dead_player->speed_multiplier += 0.1f;
			dead_player->speed_multiplier = MIN(
				dead_player->speed_multiplier,
				1.0f);
		}

		dead_player->speed_multiplier = MIN(
			dead_player->speed_multiplier,
			1.5f);
	}

	return;
}

static void slayer_engine_adjust_score(
	long player_index,
	long score_delta)
{
	struct player_datum *player = player_get(player_index);

	slayer_globals.team_score[player->team_index] += score_delta;
	slayer_globals.individual_score[
		DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)] += score_delta;

	return;
}

static void find_next_target(
	long player_index)
{
	struct player_datum *player = player_get(player_index);
	long current_target_player_index = player->multiplayer_special;
	long next_target = NONE;
	long eligible_player_count = 0;
	struct data_iterator iterator;

	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator))
	{
		if (target_is_eligible(
			player_index,
			current_target_player_index,
			iterator.datum_index))
		{
			eligible_player_count++;
		}
	}

	if (eligible_player_count > 0)
	{
		long chosen_player_offset = seed_random_range(
			get_global_random_seed_address(),
			0,
			(short)eligible_player_count);

		data_iterator_new(&iterator, player_data);
		while (data_iterator_next(&iterator))
		{
			if (target_is_eligible(
				player_index,
				current_target_player_index,
				iterator.datum_index))
			{
				if (chosen_player_offset == 0)
				{
					next_target = iterator.datum_index;
					break;
				}
				chosen_player_offset--;
			}
		}

		match_assert(
			"c:\\halo\\SOURCE\\game\\game_engine_slayer.c",
			0xC3,
			next_target != NONE);
	}

	player->multiplayer_special = next_target;
	if (next_target != NONE)
	{
		game_show_score_extended(
			player_index,
			_slayer_message_new_target,
			next_target);
	}

	return;
}

static void slayer_engine_player_killed_player(
	long killing_player_index,
	long killing_object_index,
	long dead_player_index,
	boolean friendly_fire)
{
	struct player_datum *dead_player = player_get(dead_player_index);

#ifdef HALO_GAME_BROWSER
	/* port: a mode that keeps the scores itself (Infection: game_modes.c) */
	if (game_mode_owns_scores())
		return;
#endif
	/* (a client of the distributed netcode has the host's scores,
	game_engine_slayer_read_network_state: its copy of a kill may come before
	or after the state with it, and would count twice) */
	if (!dead_player->quit_out_of_game && killing_player_index != NONE &&
		!network_game_distributed_client())
	{
		struct player_datum *killing_player = player_get(killing_player_index);

		if (!friendly_fire)
		{
			update_speed_for_score(dead_player_index, killing_player_index);

			if (game_engine_get_variant()->game_engine_variant.slayer.kill_in_order)
			{
				if (killing_player->multiplayer_special != dead_player_index)
					return;
				find_next_target(killing_player_index);
			}

			HALO2({ extern boolean h3_gametypes_kill_scores(long killing_player_index, long dead_player_index); if (!h3_gametypes_kill_scores(killing_player_index, dead_player_index)) return; /* port: Halo 3's VIP: the other team's VIP's death alone scores (h3_gametypes.c) */ })
			slayer_engine_adjust_score(killing_player_index, 1);
		}
		else
		{
			slayer_engine_adjust_score(killing_player_index, HALO2_ELSE(__extension__ ({ extern long h3_gametypes_slayer_penalty(long killing_player_index, long dead_player_index); /* port: one of Halo 3's built-in variants: its own points for a suicide or a betrayal (h3_gametypes.c) */ HALO2_MODE() ? h3_gametypes_slayer_penalty(killing_player_index, dead_player_index) : -1; }), -1));
		}
	}

	return;
}

static boolean slayer_engine_display_score(
	long player_index,
	long message,
	long message_data,
	wchar_t *buffer,
	long buffer_character_count)
{
	long string_list_index;
	struct player_datum *target_player;
	wchar_t string[128];
	boolean result = TRUE;
	/* port: (the name the scoreboard shows: game_engine_player_shown_name) */
	wchar_t shown_name[GAME_ENGINE_SHOWN_NAME_LENGTH];

	player_get(player_index);
	target_player = NULL;

	if (message == _slayer_message_new_target)
	{
		if (game_engine_get_variant()->universal_variant.teams)
		{
			usnprintf(
				string,
				NUMBEROF(string),
				ustring_format_checked(GET_MULTIPLAYER_GAME_TEXT(_string_n_team_n), "dd"),
				slayer_get_score(player_index, _get_score_individual),
				slayer_get_score(player_index, _get_score_team));
		}
		else
		{
			usnprintf(
				string,
				NUMBEROF(string),
				L"%d",
				slayer_get_score(player_index, _get_score_individual));
		}

		target_player = player_get(message_data);
	}

	switch (message)
	{
	case _slayer_message_new_target:
		usnprintf(
			buffer,
			buffer_character_count,
			ustring_format_checked(GET_MULTIPLAYER_GAME_TEXT(_string_new_target_name), "s"),
			game_engine_player_shown_name(message_data, shown_name, NUMBEROF(shown_name)));
		break;

	case _game_engine_message_show_score:
		if (game_engine_get_variant()->universal_variant.teams)
		{
			wchar_t *place_name = get_place_name(
				game_engine_get_place(player_index, _get_score_team));

			usnprintf(
				buffer,
				buffer_character_count,
				ustring_format_checked(GET_MULTIPLAYER_GAME_TEXT(
					_string_name_kills_score_n_team_score_of_max), "sddd"),
				place_name,
				slayer_get_score(player_index, _get_score_individual),
				slayer_get_score(player_index, _get_score_team),
				game_engine_get_variant()->universal_variant.score_to_win);
		}
		else
		{
			wchar_t *place_name = get_place_name(
				game_engine_get_place(player_index, _get_score_team));

			usnprintf(
				buffer,
				buffer_character_count,
				ustring_format_checked(GET_MULTIPLAYER_GAME_TEXT(
					_string_name_kills_score_of_max), "sdd"),
				place_name,
				slayer_get_score(player_index, _get_score_team),
				game_engine_get_variant()->universal_variant.score_to_win);
		}
		break;

	default:
		result = FALSE;
		break;
	}

	return result;
}

static void slayer_player_update(
	long index)
{
	struct player_datum *player = player_get(index);

	if (game_engine_get_variant()->game_engine_variant.slayer.no_kill_penalty &&
		player->speed_multiplier > 1.0f)
	{
		player->speed_multiplier -= 0.00011111111f;
		player->speed_multiplier = MAX(
			player->speed_multiplier,
			1.0f);
	}

	if (game_engine_get_variant()->game_engine_variant.slayer.no_death_bonus &&
		player->speed_multiplier < 1.0f)
	{
		player->speed_multiplier += 0.000011111111f;
		player->speed_multiplier = MIN(
			player->speed_multiplier,
			1.0f);
	}

	if (game_engine_get_variant()->game_engine_variant.slayer.kill_in_order)
	{
		match_vassert(
			"c:\\halo\\SOURCE\\game\\game_engine_slayer.c",
			0x201,
			VALID_INDEX((short)index, _slayer_maximum_players),
			"(index >= 0) && (index < MULTIPLAYER_MAXIMUM_PLAYERS)");

		game_engine_clear_goal_position(index);

		if (player->multiplayer_special != NONE)
		{
			struct player_datum *target_player = player_get(
				player->multiplayer_special);

			if (target_player->unit_index != NONE)
			{
				struct unit_datum *target_unit = unit_get(
					target_player->unit_index);

				game_engine_set_goal_position(
					index,
					&target_unit->object.bounding_sphere_center,
					0.0f,
					"target_blue",
					index,
					NONE,
					NONE);
			}
		}

		/* (a client of the distributed netcode has the host's targets:
		game_engine_slayer_read_network_state) */
		if (!network_game_distributed_client())
		{
			if (player->unit_index != NONE &&
				player->multiplayer_special == NONE)
			{
				find_next_target(index);
			}

			if (player->multiplayer_special != NONE &&
				game_engine_man_out(player->multiplayer_special))
			{
				find_next_target(index);
			}
		}
	}

	/* (a client ends the game when the host has) */
	if (!network_game_distributed_client() &&
#ifdef HALO_GAME_BROWSER
		/* port: (not where a mode ends its own game: game_modes.c) */
		!game_mode_ends_own_game() &&
#endif
		slayer_get_score(index, _get_score_team) >=
		game_engine_get_variant()->universal_variant.score_to_win)
	{
		game_engine_end_game();
	}

	return;
}

/* ---------- engine table */

struct game_engine slayer_engine =
{
	"slayer",
	game_engine_slayer,
	slayer_engine_dispose,
	slayer_engine_initialize_for_new_map,
	slayer_engine_dispose_from_old_map,
	slayer_engine_player_added,
	slayer_engine_game_ending,
	slayer_engine_game_starting,
	slayer_engine_statistics_append,
	slayer_engine_handle_client_message,
	slayer_engine_handle_server_message,
	slayer_engine_pregame_post_rasterize,
	slayer_engine_post_rasterize,
	slayer_player_update,
	NULL,
	NULL,
	NULL,
	slayer_engine_update,
	slayer_get_score,
	slayer_get_score_string,
	slayer_get_score_header_string,
	slayer_get_team_score_string,
	slayer_engine_allow_pick_up,
	slayer_engine_player_damaged_player,
	slayer_engine_player_killed_player,
	slayer_engine_display_score,
	NULL,
	slayer_engine_prespawn_player_update,
	NULL,
	NULL,
	NULL,
	slayer_test_flag,
	NULL,
	NULL,
};

struct slayer_network_state
{
	struct slayer_globals globals;
	/* kill in order: each player's target (player_datum.multiplayer_special,
	chosen at random), by absolute index (their datum identifiers are each
	machine's own) */
	byte targets[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	/* each player's speed_multiplier (update_speed_for_score, which
	slayer_player_update brings back to 1 each tick), in units of
	1/SLAYER_SPEED_UNITS, by absolute index, 0 for no player */
	word speeds[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
};

#define SLAYER_SPEED_UNITS 16384.0f

typedef char verify_slayer_network_state_size[
	sizeof(struct slayer_network_state) <= GAME_ENGINE_MAXIMUM_NETWORK_STATE_SIZE ? 1 : -1];

/* port/linux/game/network_distributed.c's */
byte distributed_player_to_byte(long player_index);
long distributed_player_from_byte(byte player_index);

/* the distributed netcode (port/linux/game/network_distributed.c): the game
type's state the host sends its clients, which take it as it is */
long game_engine_slayer_write_network_state(
	byte *buffer,
	long size)
{
	struct slayer_network_state state;
	struct data_iterator iterator;
	struct player_datum *player;

	if (size < (long)sizeof(state))
		return 0;
	csmemset(&state, 0, sizeof(state));
	state.globals = slayer_globals;
	csmemset(state.targets, distributed_player_to_byte(NONE), sizeof(state.targets));
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)))
	{
		long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

		if (absolute_index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		{
			state.targets[absolute_index] = distributed_player_to_byte(player->multiplayer_special); HALO2({ extern long h3_gametypes_state_target(long player_index, long target); state.targets[absolute_index] = distributed_player_to_byte(h3_gametypes_state_target(iterator.datum_index, player->multiplayer_special)); /* port: Halo 3's VIP, each team's VIP told to its clients (h3_gametypes.c) */ })
			state.speeds[absolute_index] = (word)PIN(player->speed_multiplier * SLAYER_SPEED_UNITS + 0.5f, 0.0f, 65535.0f);
		}
	}
	csmemcpy(buffer, &state, sizeof(state));
	return sizeof(state);
}

#ifdef HALO_PORT_CONSOLE_LIMITS
/* port: the console's limits: a PC host's state, by its fields
(game_engine_network_state_fold) */
static struct game_engine_network_state_field const slayer_network_state_fields[] =
{
	{ sizeof(long), TRUE, 0, sizeof(long) }, /* globals.team_score */
	{ sizeof(long), TRUE, 0, sizeof(long) }, /* globals.individual_score */
	{ sizeof(byte), TRUE, 0xFF, 0 }, /* targets (NO_PLAYER) */
	{ sizeof(word), TRUE, 0, sizeof(word) }, /* speeds */
};

#define SLAYER_NETWORK_STATE_FIELDS ((long)(sizeof(slayer_network_state_fields) / sizeof(slayer_network_state_fields[0])))
#endif

boolean game_engine_slayer_read_network_state(
	byte const *buffer,
	long size,
	boolean first)
{
	struct slayer_network_state state;
	struct data_iterator iterator;
	struct player_datum *player;

#ifdef HALO_PORT_CONSOLE_LIMITS
	long folded = game_engine_network_state_fold(buffer, size, &state, sizeof(state), slayer_network_state_fields,
		SLAYER_NETWORK_STATE_FIELDS, "slayer");

	if (folded == FALSE)
		return FALSE;
	if (folded == NONE)
#endif
	if (size != (long)sizeof(state))
		return FALSE;
	else
		csmemcpy(&state, buffer, sizeof(state));
	slayer_globals = state.globals;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)))
	{
		long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		long target;

		if (absolute_index >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
			continue;
		/* (a player the host has not yet: its own start's) */
		if (state.speeds[absolute_index])
			player->speed_multiplier = state.speeds[absolute_index] / SLAYER_SPEED_UNITS;
		HALO2({ extern void h3_gametypes_state_target_read(long player_index, long target); h3_gametypes_state_target_read(iterator.datum_index, distributed_player_from_byte(state.targets[absolute_index])); /* port: Halo 3's VIP, a team's VIP as the host tells it (h3_gametypes.c) */ }) if (!game_engine_get_variant()->game_engine_variant.slayer.kill_in_order)
			continue;
		target = distributed_player_from_byte(state.targets[absolute_index]);
		if (target == player->multiplayer_special)
			continue;
		player->multiplayer_special = target;
		/* (as find_next_target shows it) */
		if (!first && target != NONE)
			game_show_score_extended(iterator.datum_index, _slayer_message_new_target, target);
	}
	return TRUE;
}

#ifdef HALO_BIG_ENDIAN
/* port: (game_engine.h) the state in the wire's byte order, either way */
void game_engine_slayer_network_state_byte_swap(
	byte *buffer,
	long size)
{
	struct slayer_network_state *state = (struct slayer_network_state *)buffer;

#ifdef HALO_PORT_CONSOLE_LIMITS
	/* (a PC host's, at the network's 128 slots, which the read folds) */
	if (game_engine_network_state_fields_byte_swap(buffer, size, sizeof(*state), slayer_network_state_fields,
		SLAYER_NETWORK_STATE_FIELDS))
	{
		return;
	}
#endif
	if (size != (long)sizeof(*state))
		return;
	GAME_ENGINE_NETWORK_STATE_SWAP(state, globals.team_score, globals.individual_score, sizeof(long));
	GAME_ENGINE_NETWORK_STATE_SWAP(state, speeds, speeds, sizeof(word));
}
#endif

/* port: the game modes layer's (game_modes.c): a player's own Slayer score,
and the host's change of it (Gun Game's level is the score) */
long game_engine_slayer_player_score(
	long player_index)
{
	return slayer_get_score(player_index, _get_score_individual);
}

void game_engine_slayer_adjust_player_score(
	long player_index,
	long score_delta)
{
	if (score_delta && !network_game_distributed_client())
		slayer_engine_adjust_score(player_index, score_delta);
}

/* port: a team's score (the automated network test logs it) */
long game_engine_slayer_team_score(
	long team_index)
{
	return VALID_INDEX(team_index, NUMBEROF(slayer_globals.team_score)) ? slayer_globals.team_score[team_index] : 0;
}

#ifdef HALO_GAME_BROWSER
/* port: a mode's own scores (Infection's, from its state: game_modes.c):
each player's by absolute index, and the two teams' */
void game_engine_slayer_mode_scores(
	long const *individual_scores,
	long count,
	long first_team_score,
	long second_team_score)
{
	long index;

	for (index = 0; index < count && index < (long)NUMBEROF(slayer_globals.individual_score); index++)
		slayer_globals.individual_score[index] = individual_scores[index];
	slayer_globals.team_score[0] = first_team_score;
	slayer_globals.team_score[1] = second_team_score;
}
#endif

#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE)
/* port: a Custom Edition server's scores (port/linux/game/ce_game.c): by
team and by absolute player index (a roster slot), count of each */
void game_engine_slayer_set_scores(
	long const *team_scores,
	long const *individual_scores,
	long count)
{
	long index;

	for (index = 0; index < count && index < (long)NUMBEROF(slayer_globals.team_score); index++)
	{
		if (team_scores)
			slayer_globals.team_score[index] = team_scores[index];
		if (individual_scores)
			slayer_globals.individual_score[index] = individual_scores[index];
	}
}
#endif
