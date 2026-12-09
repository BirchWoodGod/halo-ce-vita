/*
GAME_ENGINE_SHADOWRUN.C

port: the Shadowrun prototype's game type (port/linux/game/shadowrun_mode.c),
in Shadowrun mode only: game_engine_variant_cleanup gives no other variant
its index. Two teams (RNA red, Lineage blue) play rounds: a buy phase at
each round's start, then the round, which a team wins by leaving the other
none alive (with no lives left), or blue wins by holding out to its time;
then a pause, and the next round, in which the living start again at a
starting location, whole. The first team to the rounds to win, or the last
round, ends the game.

Its rules are the map's: the globals tag's Shadowrun block (in Halo's
padding, 0xEC) holds its rounds, times, lives and money. Read from its own
executable in Ghidra and written fresh here; the same callbacks as its own
engine, on our own state.

Not yet: the buy menu (its phase runs, the menu is not drawn), the money's
use, the round's objective (blue carrying the artifact to its flag), the
catch-up lives for a losing team, the extra lives, its messages
(format_message, 0x96BE0: CTF's strings), its HUD (0x95C60), and the
network game's state for clients (the host decides everything). Its own
engine prints nothing at a round's end or start, and neither does this.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "game/game_engine.h"
#include "game/game_engine_playlist.h"
#include "game/game_globals.h"
#include "game/game.h"
#include "game/players.h"
#include "game/players_runtime.h"
#include "tag_files/tag_files.h"
#include "text/text_group.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "text/unicode.h"
#include "halo_port_limits.h"
#include "shadowrun_mode.h"
#include "shadowrun_buy_menu.h"

#include <stddef.h>
#include <stdlib.h>

/* ---------- constants */

enum
{
	NUMBER_OF_SHADOWRUN_TEAMS = 2,
	/* where the globals tag keeps its Shadowrun block (Halo's unused0) */
	SHADOWRUN_GLOBALS_SETTINGS_OFFSET = 0xEC,
};

/* ---------- structures */

/* the globals tag's Shadowrun block's element, as far as it is read here
(its own engine copies these at a new map) */
struct shadowrun_settings
{
	long round_count;           /* 0x00 the game's last round */
	long round_seconds;         /* 0x04 blue wins a round it holds out to this */
	boolean no_elimination;     /* 0x08 a round is not won by leaving none alive */
	byte pad09[3];
	long lives_blue;            /* 0x0C each blue player's lives a round */
	long lives_red;             /* 0x10 each red player's */
	long buy_seconds;           /* 0x14 the buy phase */
	long between_rounds_seconds;/* 0x18 the pause after a round */
	long buy_menu_seconds;      /* 0x1C into a round, the buy menus close */
	long money_round_won;       /* 0x20 */
	long money_round_lost;      /* 0x24 */
	long money_kill;            /* 0x28 a kill of a player's first life */
	long money_kill_again;      /* 0x2C of a later one */
	long money_team_kill;       /* 0x30 */
	long unknown34[(0x60 - 0x34) / 4];
	long money_magic_kill;      /* 0x60 a kill its magic made (the caster's) */
	long money_magic_kill_again;/* 0x64 */
	long team_money_kill;       /* 0x68 the killer's team's, a kill */
	long unknown6C;
	long team_money_magic_kill; /* 0x70 */
	long team_money_kill_again; /* 0x74 */
	long team_money_magic_kill_again; /* 0x78 */
	long unknown7C;
	long team_money_team_kill;  /* 0x80 */
	long unknown84[3];
	long controller_preset;     /* 0x90 its controller preset (15) */
	long starting_money;        /* 0x94 a player's money as they join */
	long rounds_to_win;         /* 0x98 */
};

typedef char verify_shadowrun_settings_rounds_to_win[
	offsetof(struct shadowrun_settings, rounds_to_win) == 0x98 ? 1 : -1];

/* a player's round, as its own engine keeps it (sixteen of them there) */
struct shadowrun_player
{
	long death_round;
	long deaths;
	long kills;
	long money;                 /* its player's 0x178 */
	long income;                /* 0x1B8: paid each new round */
};

/* ---------- prototypes */

long find_best_starting_location_index(long player_index);
boolean network_game_distributed_client(void);

/* ---------- globals */

static struct
{
	struct shadowrun_settings settings;
	long round;
	long team_rounds[NUMBER_OF_SHADOWRUN_TEAMS];
	/* each team's lives past its players' own (its own engine gives the
	losing team some each round: not yet) */
	long team_lives[NUMBER_OF_SHADOWRUN_TEAMS];
	boolean buy_phase;
	boolean between_rounds;
	boolean buy_menus_closed;
	boolean game_over;
	long phase_start_time;
	long round_start_time;
	struct shadowrun_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
} shadowrun_globals;

/* the rules its own maps play by, where a map has no block */
static struct shadowrun_settings const shadowrun_default_settings =
{
	13, 300, FALSE, { 0 }, 1, 1, 8, 5, 30, 1000, 1000, 500, 250, -1000, { 0 },
	0, 0, 0, 0, 0, 0, 0, 0, 0, { 0 }, 15, 0, 7
};

/* ---------- private code */

static struct shadowrun_player *shadowrun_player_get(
	long player_index)
{
	long absolute_index = player_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;

	return VALID_INDEX(absolute_index, HALO_PORT_MAXIMUM_NETWORK_PLAYERS) ?
		&shadowrun_globals.players[absolute_index] : NULL;
}

static long shadowrun_team(
	long team_index)
{
	return VALID_INDEX(team_index, NUMBER_OF_SHADOWRUN_TEAMS) ? team_index : 0;
}

static void shadowrun_read_settings(
	void)
{
	struct tag_block const *block = global_game_globals ?
		(struct tag_block const *)((byte const *)global_game_globals + SHADOWRUN_GLOBALS_SETTINGS_OFFSET) : NULL;

	shadowrun_globals.settings = shadowrun_default_settings;
	if (block && block->count > 0 && block->address)
	{
		shadowrun_globals.settings = *TAG_BLOCK_GET_ELEMENT(block, 0, struct shadowrun_settings);
		shadowrun_mode_log("rules from the globals: %ld rounds (%ld to win), %ld s each, buy %ld s, between %ld s, "
			"lives red %ld blue %ld%s", shadowrun_globals.settings.round_count, shadowrun_globals.settings.rounds_to_win,
			shadowrun_globals.settings.round_seconds, shadowrun_globals.settings.buy_seconds,
			shadowrun_globals.settings.between_rounds_seconds, shadowrun_globals.settings.lives_red,
			shadowrun_globals.settings.lives_blue, shadowrun_globals.settings.no_elimination ? ", no elimination" : "");
	}
	else
	{
		shadowrun_mode_log("the globals have no Shadowrun rules: its own maps' are played");
	}
	shadowrun_mode_log("money: start %ld, round won %ld lost %ld, kill %ld (again %ld, team kill %ld), "
		"team's share %ld (again %ld, team kill %ld)", shadowrun_globals.settings.starting_money,
		shadowrun_globals.settings.money_round_won, shadowrun_globals.settings.money_round_lost,
		shadowrun_globals.settings.money_kill, shadowrun_globals.settings.money_kill_again,
		shadowrun_globals.settings.money_team_kill, shadowrun_globals.settings.team_money_kill,
		shadowrun_globals.settings.team_money_kill_again, shadowrun_globals.settings.team_money_team_kill);
	/* (a test's switch: a solo test's round runs, as no one is on blue) */
	if (getenv("HALO_SHADOWRUN_TEST_NO_ELIMINATION"))
	{
		shadowrun_globals.settings.no_elimination = TRUE;
		shadowrun_mode_log("test: no elimination (HALO_SHADOWRUN_TEST_NO_ELIMINATION)");
	}
	if (getenv("HALO_SHADOWRUN_TEST_MONEY"))
	{
		shadowrun_globals.settings.starting_money = atol(getenv("HALO_SHADOWRUN_TEST_MONEY"));
		shadowrun_mode_log("test: starting money %ld (HALO_SHADOWRUN_TEST_MONEY)", shadowrun_globals.settings.starting_money);
	}
	/* (none of them below one) */
	shadowrun_globals.settings.round_count = MAX(shadowrun_globals.settings.round_count, 1);
	shadowrun_globals.settings.rounds_to_win = MAX(shadowrun_globals.settings.rounds_to_win, 1);
	shadowrun_globals.settings.buy_seconds = MAX(shadowrun_globals.settings.buy_seconds, 0);
	shadowrun_globals.settings.between_rounds_seconds = MAX(shadowrun_globals.settings.between_rounds_seconds, 0);
}

static void shadowrun_add_money(
	long player_index,
	long amount)
{
	struct shadowrun_player *player = shadowrun_player_get(player_index);

	if (player)
		player->money = MAX(player->money + amount, 0);
}

/* every player of a team given money (its 0x95520) */
static void shadowrun_add_team_money(
	long team_index,
	long amount)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->team_index == team_index)
			shadowrun_add_money(iterator.datum_index, amount);
	}
}

/* a round over: the winners' money and the losers', and the pause before
the next (its own engine's 0x95580) */
static void shadowrun_round_ended(
	long winning_team)
{
	struct data_iterator iterator;
	struct player_datum *player;

	shadowrun_globals.team_rounds[winning_team]++;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		shadowrun_add_money(iterator.datum_index, player->team_index == winning_team ?
			shadowrun_globals.settings.money_round_won : shadowrun_globals.settings.money_round_lost);
	}
	shadowrun_globals.between_rounds = TRUE;
	shadowrun_globals.buy_phase = FALSE;
	shadowrun_globals.phase_start_time = game_time_get();
	shadowrun_mode_log("round %ld ended: %s wins it, red %ld blue %ld", shadowrun_globals.round + 1,
		winning_team == 0 ? "red" : "blue", shadowrun_globals.team_rounds[0], shadowrun_globals.team_rounds[1]);
}

/* the next round (its own engine's 0x97a10): everyone's deaths forgotten,
the living back at a starting location, whole; the dead come back in the
buy phase (shadowrun_engine_player_may_spawn) */
static void shadowrun_new_round(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	shadowrun_globals.round++;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct shadowrun_player *round_player = shadowrun_player_get(iterator.datum_index);

		if (round_player)
		{
			round_player->deaths = 0;
			/* (its income, 0 unless its level block gave one: 0x97A82) */
			round_player->money += round_player->income;
		}
		if (player->unit_index != NONE)
		{
			struct object_datum *unit = object_get(player->unit_index);
			long location_index;

			if (TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || unit->object.parent_object_index != NONE)
				continue;
			location_index = find_best_starting_location_index(iterator.datum_index);
			if (location_index != NONE)
			{
				game_engine_unit_to_starting_location(player->unit_index,
					player_get_starting_location((short)location_index));
			}
		}
	}
	shadowrun_globals.team_lives[0] = shadowrun_globals.team_lives[1] = 0;
	shadowrun_globals.buy_menus_closed = FALSE;
	shadowrun_mode_log("round %ld: the buy phase", shadowrun_globals.round + 1);
}

/* whether a team has someone alive, or a life left to come back with */
static void shadowrun_teams_alive(
	boolean alive[NUMBER_OF_SHADOWRUN_TEAMS])
{
	struct data_iterator iterator;
	struct player_datum *player;

	alive[0] = alive[1] = FALSE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct shadowrun_player *round_player = shadowrun_player_get(iterator.datum_index);
		long team = shadowrun_team(player->team_index);
		long lives = team == 1 ? shadowrun_globals.settings.lives_blue : shadowrun_globals.settings.lives_red;

		if (player->quit_out_of_game)
			continue;
		if (player->unit_index != NONE ||
			(round_player && round_player->deaths < lives) ||
			shadowrun_globals.team_lives[team] > 0)
		{
			alive[team] = TRUE;
		}
	}
}

/* ---------- the engine's callbacks */

static void shadowrun_engine_nothing(
	void)
{
}

static boolean shadowrun_engine_initialize_for_new_map(
	void)
{
	short location_count = player_get_starting_location_count();
	short location_index;

	if (!game_engine_get_variant()->universal_variant.teams)
		error(_error_silent, "shadowrun started up without teams");
	csmemset(&shadowrun_globals, 0, sizeof(shadowrun_globals));
	shadowrun_read_settings();
	/* (the game starts with the first round's buy phase) */
	shadowrun_globals.buy_phase = TRUE;
	shadowrun_globals.phase_start_time = game_time_get();
	for (location_index = 0; location_index < location_count; location_index++)
	{
		struct player_starting_location *location = player_get_starting_location(location_index);

		if (location->team_index != 0 && location->team_index != 1)
		{
			error(_error_silent, "NETGAME_FLAG_WARNING starting location %d bad team index %d", location_index,
				location->team_index);
		}
	}
	shadowrun_mode_log("round 1: the buy phase");
	return TRUE;
}

static void shadowrun_engine_player_added(
	long player_index)
{
	struct shadowrun_player *player = shadowrun_player_get(player_index);

	if (player)
	{
		csmemset(player, 0, sizeof(*player));
		/* (its 0x9ED9F: the globals' starting money, income none) */
		player->money = shadowrun_globals.settings.starting_money;
	}
}

static void shadowrun_engine_handle_message(
	void *message)
{
	(void)message;
}

static void shadowrun_engine_statistics_append(
	long statistic)
{
	(void)statistic;
}

static void shadowrun_engine_update(
	void)
{
	long now = game_time_get();
	struct shadowrun_settings const *settings = &shadowrun_globals.settings;

	/* (the host decides the rounds; a client has the scores from it) */
	if (network_game_distributed_client() || shadowrun_globals.game_over)
		return;
	if (shadowrun_globals.round >= settings->round_count ||
		shadowrun_globals.team_rounds[0] >= settings->rounds_to_win ||
		shadowrun_globals.team_rounds[1] >= settings->rounds_to_win)
	{
		shadowrun_mode_log("game over after %ld rounds: red %ld blue %ld", shadowrun_globals.round + 1,
			shadowrun_globals.team_rounds[0], shadowrun_globals.team_rounds[1]);
		shadowrun_globals.game_over = TRUE;
		game_engine_end_game();
		return;
	}
	if (shadowrun_globals.buy_phase)
	{
		/* (the buy menus are opened each tick of the phase: its 0x97D00
		calls 0x86B00 for each local player) */
		{
			short local_player_index;

			for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
			{
				if (local_player_get_player_index(local_player_index) != NONE)
					shadowrun_buy_menu_open(local_player_index);
			}
		}
		if (now > shadowrun_globals.phase_start_time + settings->buy_seconds * TICKS_PER_SECOND)
		{
			shadowrun_globals.buy_phase = FALSE;
			shadowrun_globals.round_start_time = now;
			shadowrun_mode_log("round %ld starts", shadowrun_globals.round + 1);
		}
		return;
	}
	if (shadowrun_globals.between_rounds)
	{
		if (now > shadowrun_globals.phase_start_time + settings->between_rounds_seconds * TICKS_PER_SECOND)
		{
			shadowrun_globals.between_rounds = FALSE;
			shadowrun_globals.buy_phase = TRUE;
			shadowrun_globals.phase_start_time = now;
			shadowrun_new_round();
		}
		return;
	}
	if (!shadowrun_globals.buy_menus_closed &&
		now > shadowrun_globals.round_start_time + settings->buy_menu_seconds * TICKS_PER_SECOND)
	{
		shadowrun_globals.buy_menus_closed = TRUE;
		/* (its 0x86BF0 for each local player) */
		{
			short local_player_index;

			for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
				shadowrun_buy_menu_close(local_player_index);
		}
	}
	/* blue holds out to the round's time */
	if (settings->round_seconds > 0 &&
		now > shadowrun_globals.round_start_time + settings->round_seconds * TICKS_PER_SECOND)
	{
		shadowrun_round_ended(1);
		return;
	}
	/* a team left with none alive and no lives loses it (both: red wins,
	as its own engine has it) */
	if (!settings->no_elimination)
	{
		boolean alive[NUMBER_OF_SHADOWRUN_TEAMS];

		shadowrun_teams_alive(alive);
		if (!alive[0] && alive[1])
			shadowrun_round_ended(1);
		else if (!(alive[0] && alive[1]))
			shadowrun_round_ended(0);
	}
}

static long shadowrun_get_score(
	long player_index,
	enum get_score_type score_type)
{
	struct player_datum *player = player_get(player_index);
	struct shadowrun_player *round_player = shadowrun_player_get(player_index);

	if (score_type == _get_score_team)
		return shadowrun_globals.team_rounds[shadowrun_team(player->team_index)];
	return round_player ? round_player->kills : 0;
}

static wchar_t *shadowrun_format_player_score(
	long player_index,
	wchar_t *buffer)
{
	usprintf(buffer, L"%d", (int)shadowrun_get_score(player_index, _get_score_individual));
	return buffer;
}

/* its own engine's (0x97110): the map's "Score", ui\multiplayer_game_text's
0x9A */
static wchar_t *shadowrun_format_score_name(
	wchar_t *buffer)
{
	long string_list_index = tag_loaded(UNICODE_STRING_LIST_TAG, "ui\\multiplayer_game_text");

	/* (its callers' buffers hold 256) */
	ustrncpy_terminated(buffer, string_list_index != NONE ?
		unicode_string_list_get_string(string_list_index, 0x9A) : L"", 256);
	return buffer;
}

static wchar_t *shadowrun_format_team_name(
	long team_index,
	wchar_t *buffer)
{
	usprintf(buffer, L"%d", (int)shadowrun_globals.team_rounds[shadowrun_team(team_index)]);
	return buffer;
}

static void shadowrun_engine_player_damaged_player(
	long damaging_player_index,
	long dead_player_index,
	boolean damage_type)
{
	(void)damaging_player_index;
	(void)dead_player_index;
	(void)damage_type;
}

/* a death (its own engine's 0x96a90): counted against the round's lives;
the killer's money */
static void shadowrun_engine_player_killed_player(
	long killing_player_index,
	long killing_object_index,
	long dead_player_index,
	boolean friendly_fire)
{
	struct shadowrun_player *dead = shadowrun_player_get(dead_player_index);
	struct shadowrun_player *killer = shadowrun_player_get(killing_player_index);

	(void)killing_object_index;
	if (shadowrun_globals.between_rounds)
		return;
	/* (its own 0x96A90; a kill its magic made pays the caster at 0x60/0x64
	and the team at 0x70/0x78: no magic kills here yet) */
	if (killer && killing_player_index != dead_player_index)
	{
		struct shadowrun_settings const *settings = &shadowrun_globals.settings;
		boolean again = dead && dead->death_round == shadowrun_globals.round;

		if (friendly_fire)
		{
			shadowrun_add_money(killing_player_index, settings->money_team_kill);
			shadowrun_add_team_money(player_get(killing_player_index)->team_index, settings->team_money_team_kill);
		}
		else
		{
			shadowrun_add_money(killing_player_index, again ? settings->money_kill_again : settings->money_kill);
			shadowrun_add_team_money(player_get(killing_player_index)->team_index,
				again ? settings->team_money_kill_again : settings->team_money_kill);
			killer->kills++;
		}
	}
	if (dead)
	{
		dead->death_round = shadowrun_globals.round;
		dead->deaths++;
	}
}

static real shadowrun_engine_starting_location_rating(
	long player_index,
	struct player_starting_location const *starting_location)
{
	(void)player_index;
	(void)starting_location;
	return 1.0f;
}

static void shadowrun_engine_prespawn_player_update(
	long player_index)
{
	(void)player_index;
}

static boolean shadowrun_engine_test_flag(
	long flag)
{
	/* (only flag 0: the starting locations are the teams') */
	return flag == 0;
}

/* whether a player due to spawn may (its own engine's 0x971A0): anyone in
the buy phase; in a round, a player with a life left, else one of the
team's */
static boolean shadowrun_engine_player_may_spawn(
	long player_index,
	boolean should_spawn)
{
	struct player_datum *player = player_get(player_index);
	struct shadowrun_player *round_player = shadowrun_player_get(player_index);
	long team = shadowrun_team(player->team_index);
	long lives = team == 1 ? shadowrun_globals.settings.lives_blue : shadowrun_globals.settings.lives_red;

	/* (its own engine lets even a player who quit spawn here: not ours) */
	if (player->quit_out_of_game)
		return FALSE;
	if (shadowrun_globals.buy_phase)
		return TRUE;
	if (!should_spawn)
		return FALSE;
	if (round_player && round_player->death_round == shadowrun_globals.round && round_player->deaths >= lives)
	{
		if (shadowrun_globals.team_lives[team] < 1)
			return FALSE;
		shadowrun_globals.team_lives[team]--;
	}
	return TRUE;
}

/* ---------- public code */

boolean game_engine_shadowrun_running(
	void)
{
	return shadowrun_mode_active() && game_engine && game_engine->type == game_engine_shadowrun;
}

long game_engine_shadowrun_money(
	long player_index)
{
	struct shadowrun_player *player = game_engine_shadowrun_running() ? shadowrun_player_get(player_index) : NULL;

	return player ? player->money : 0;
}

void game_engine_shadowrun_set_money(
	long player_index,
	long money)
{
	struct shadowrun_player *player = game_engine_shadowrun_running() ? shadowrun_player_get(player_index) : NULL;

	if (player)
		player->money = money;
}

long game_engine_shadowrun_magic_kills(
	long player_index)
{
	(void)player_index;
	return 0;
}

boolean game_engine_shadowrun_menus_held(
	void)
{
	return game_engine_shadowrun_running() && (shadowrun_globals.buy_phase || shadowrun_globals.between_rounds);
}

/* its own executable's default gametype (its first): ShadowRun, teams,
friendly waypoints, no shields, double health, 60-tick respawns */
struct game_variant *build_game_variant_shadowrun(
	struct game_variant *variant)
{
	struct game_variant result = { 0 };

	result.game_engine_index = game_engine_shadowrun;
	SET_FLAG(result.universal_variant.flags, _game_variant_allow_friendly_navpoints_bit, TRUE);
	SET_FLAG(result.universal_variant.flags, _game_variant_no_shields_bit, TRUE);
	result.universal_variant.teams = TRUE;
	result.universal_variant.goal_radar = 2;
	result.universal_variant.respawn_time = 60;
	result.universal_variant.suicide_penalty = 60;
	result.universal_variant.health = 2.0f;
	result.universal_variant.score_to_win = 5;
	result.flags = 1;
	*variant = result;

	return variant;
}

struct game_engine shadowrun_engine =
{
	"shadowrun",
	game_engine_shadowrun,
	shadowrun_engine_nothing,
	shadowrun_engine_initialize_for_new_map,
	shadowrun_engine_nothing,
	shadowrun_engine_player_added,
	shadowrun_engine_nothing,
	shadowrun_engine_nothing,
	shadowrun_engine_statistics_append,
	shadowrun_engine_handle_message,
	shadowrun_engine_handle_message,
	shadowrun_engine_nothing,
	shadowrun_engine_nothing,
	NULL,
	NULL,
	NULL,
	NULL,
	shadowrun_engine_update,
	shadowrun_get_score,
	shadowrun_format_player_score,
	shadowrun_format_score_name,
	shadowrun_format_team_name,
	NULL,
	shadowrun_engine_player_damaged_player,
	shadowrun_engine_player_killed_player,
	NULL,
	shadowrun_engine_starting_location_rating,
	shadowrun_engine_prespawn_player_update,
	NULL,
	NULL,
	NULL,
	shadowrun_engine_test_flag,
	NULL,
	NULL,
	shadowrun_engine_player_may_spawn,
};
