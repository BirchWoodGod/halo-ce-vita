/*
TITLE_RESULTS_GAME.C

A Halo 2 or Halo 3 game's full results (title_results.h), filled from the
game on the machine that hosts it, and sent when it ends
(event_upload_submit_title_results: POST /v1/title_results). It watches
the game and changes nothing in it.

What the original games sent their stats services after a game (Halo 2's
game results upload and Halo 3's, docs/delta/title-results.md lists every
field and its source) is gathered here:

- At each blow, shot and death (game_events.c calls these whether Delta
  Stats records or not): each player's kills, deaths, betrayals, suicides,
  headshots, shots and hits by weapon, who killed whom, and each kill as
  an event with where the killer and the victim were.
- Each second: who holds an objective (a flag, the bomb, a ball, the hill)
  and where, as Halo 2's results did, and each flag scored.
- Each living player's position every network.events_positions seconds,
  for heatmaps, as Halo 1's events batch samples them (Halo 2's, Halo 3's
  and ODST's).
- (Halo 3's and ODST's) each player's home network: the network whose
  root key signed the issuer certificate of the card the host checked for
  them (Delta Peer's verified names). A player with no card has none.
- At the end: the game's own statistics and scores (the engine's), the
  title's medals (Halo 2's own record, h2_medals.c; Halo 3's, h3_medals.c),
  the variant's settings, the teams and the machines.

A game with bots in it is sent too, marked as one: the services keep it
and the boards leave it out. A co-op game, and one that stops before its
end, is never sent. The upload is the game list's (network.browser_url),
on when the host reports its games (network.report_hosted_games).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#if defined(HALO_GAME_BROWSER)

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_server_manager.h"
#include "objects/objects.h"
#include "units/units.h"
#include "tag_files/tag_files.h"
#include "../../src/browser.h"
#include "../../src/game_report.h"
#include "../../src/event_log.h"
#include "../../src/delta_peer.h"
#include "titles.h"
#if HALO_MPBOTS
#include "mpbots.h"
#endif

#include "title_results.h"
#include "title_report.h"
#include "h2_medals.h"
#include "h2_rules.h"
#include "h3_film.h"
#include "h3_medals.h"
#include "h3_results.h"
#include "h2_assault.h"
#include "h2_territories.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
const char *updater_version(void);
const char *build_identity_user_agent(void);
int browser_dedicated(void);
char *getenv(char const *name);
struct network_game *network_game_server_get_game(struct network_game_server *server);
/* delta_peer_game.c's */
int delta_peer_game_player_identity(int machine_index, int local_player, struct delta_peer_identity *identity);
long game_engine_report_lines(struct browser_report_player *players, long maximum);

/* ---------- constants */

enum
{
	TRACKED = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	/* an objective's holder sampled this often at most, across all players
	(Halo 2's own throttle: about a second, Kirk's halo2-decompiled
	src/game_results_recording.cpp game_results_record_objective_holder) */
	HOLDER_TICKS = TICKS_PER_SECOND,
	/* Halo 3's: one carry event every 2 seconds at most, across all players
	(Aaron's halo-3-xbox-360 tu/blamlibxbox/game_results.cpp
	game_results_insert_carry_event: the seconds since the last above 1) */
	H3_HOLDER_TICKS = 2 * TICKS_PER_SECOND,
	/* a ball or hill whose time stopped moving this long is let go */
	HOLD_TICKS = TICKS_PER_SECOND + 5,
	/* the seconds into the postgame a Halo 3 game's team scores are looked at again */
	SCORES_CHECK_SECONDS = 3,
};

/* ---------- globals */

enum { BLOWS = 8 };

#if defined(HALO_VITA)
/* (the Vita: made in the C library's heap when a game it hosts starts recording, and let go when the game ends or
stops - 390 KB of its static memory, which every game and menu had to spare; with no room the game is not recorded) */
static struct title_results_recording
#else
static struct
#endif
{
	boolean recording;
	long started_tick;
	long last_tick;
	long last_holder_tick;
	/* the document's slot of each player (their absolute index), -1 none */
	int slot_of[TRACKED];
	long datum_of[TRACKED];
	/* the blows that kill, this tick: one a unit (two players may trade
	kills in one tick) */
	struct title_results_blow
	{
		long tick;
		long definition_index;
		long victim_unit;
		boolean headshot;
	} blows[BLOWS];
	int blow_count;
	/* per slot: the counters an objective event is told by, and the
	spree under way and its best */
	struct
	{
		short ball_time, hill_time, flag_scores;
		long ball_tick, hill_tick;
		long spree, best_spree;
		long alive_ticks;
		/* the tick of the player's next position sample (0: not yet seen alive) */
		long position_tick;
		/* the tick the player's home network is looked for next */
		long home_tick;
	} seen[TITLE_RESULTS_PLAYERS];
	struct title_results_game game;
	/* (a Halo 3 game's: its teams' scores as the document has them, looked
	at again a few seconds into the postgame; 0: not to look) */
	long scores_check_time;
	long scores_sent[TITLE_RESULTS_TEAMS];
#if defined(HALO_VITA)
} *results_made;
#define results (*results_made)
#define RESULTS_RECORDING (results_made && results_made->recording)
#else
} results;
#define RESULTS_RECORDING results.recording
#endif

/* ---------- private code */

static float seconds_now(void)
{
	return (float)(game_time_get() - results.started_tick) / (float)TICKS_PER_SECOND;
}

/* a tag's folder, as Halo 1's events name a weapon: its path without its
last part, and without a damage effect's or projectile's own folder, so a
weapon's shots and its damage's kills meet */
static void weapon_key(long definition_index, char *key, int size)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;
	char *slash;
	int pass;

	key[0] = 0;
	if (!name)
		return;
	snprintf(key, (size_t)size, "%s", name);
	/* (a Halo 2 or Halo 3 level's tags are named flat: the weapon
	"h2\weapons\smg", its damage "h2\weapons\smg bullet damage" and
	"h2\weapons\smg melee". The weapon is the last part up to its first
	space) */
	if ((name[0] == 'h' || name[0] == 'H') && (name[1] == '2' || name[1] == '3') && name[2] == '\\')
	{
		char *last = strrchr(key, '\\');
		char *space = last ? strchr(last, ' ') : NULL;

		if (space)
			*space = 0;
		return;
	}
	for (pass = 0; pass < 2; pass++)
	{
		slash = strrchr(key, '\\');
		if (!slash || slash == key)
			return;
		*slash = 0;
		slash = strrchr(key, '\\');
		if (!slash || (strcmp(slash + 1, "damage_effects") && strcmp(slash + 1, "damage effects") &&
			strcmp(slash + 1, "projectiles") && strcmp(slash + 1, "projectile")))
		{
			return;
		}
	}
}

static boolean object_position(long object_index, float *position)
{
	real_point3d origin;

	if (object_index == NONE || !object_try_and_get(object_index))
		return FALSE;
	object_get_origin(object_index, &origin);
	position[0] = origin.x;
	position[1] = origin.y;
	position[2] = origin.z;
	return position[0] - position[0] == 0.0f && position[1] - position[1] == 0.0f && position[2] - position[2] == 0.0f;
}

static boolean player_position(struct player_datum const *player, float *position)
{
	long unit = player->unit_index != NONE ? player->unit_index : player->dead_unit_index;

	return object_position(unit, position);
}

/* the title a document says: Project Ark's report key ("halo2", "halo3").
ODST is never reported (titles.h): its document is made only for a test,
HALO_TEST_ODST_RESULTS=1, as "halo3odst" */
static char const *document_title(void)
{
	static int odst_test = -1;
	int title = title_current();

	if (titles_report_key(title))
		return titles_report_key(title);
	if (odst_test < 0)
		odst_test = getenv("HALO_TEST_ODST_RESULTS") && atoi(getenv("HALO_TEST_ODST_RESULTS")) != 0;
	return title == TITLE_HALO3ODST && odst_test ? titles_key(title) : NULL;
}

/* whether a title's games sample their players' positions: Halo 2's, Halo
3's and ODST's. None of the originals sampled them (Halo 2's results kept
kills and objective holders only: Kirk's halo2-decompiled
src/game_results_recording.cpp, game_results_record_kill and
game_results_record_objective_holder); Halo 1's events batch does, and the
heatmaps read the same rows from every title */
static boolean positions_sampled(void)
{
	int title = title_current();

	return title == TITLE_HALO2 || title == TITLE_HALO3 || title == TITLE_HALO3ODST;
}

/* (Halo 3's and ODST's; Halo 2's are its own to name) a player's home
network, from the card the host checked for their machine and controller,
once one is there: a card's network never changes while it stands */
static void player_home(struct title_results_player *entry, struct player_datum const *player)
{
	struct delta_peer_identity identity;
	int title = title_current();

	/* (a bot plays on the host's machine: never the host's card) */
	if (entry->home[0] || entry->bot || (title != TITLE_HALO3 && title != TITLE_HALO3ODST))
		return;
	if (!delta_peer_game_player_identity(player->network_player_data.machine_index,
		player->network_player_data.controller_index, &identity) || !identity.network[0])
	{
		return;
	}
	snprintf(entry->home, sizeof(entry->home), "%s", identity.network);
}

static boolean player_is_bot(long player_index)
{
#if HALO_MPBOTS
	return mpbots_player_is_bot(player_index) ? TRUE : FALSE;
#else
	(void)player_index;
	return FALSE;
#endif
}

/* a player's weapon by key (made the first time, with a Halo 3 level's damage
reporting type of its tags), NULL: the list full */
static struct title_results_weapon *weapon_of(struct title_results_player *entry, char const *key)
{
	struct title_results_weapon *weapon = title_results_weapon_of(entry, key);

	if (weapon && weapon->damage_type < 0 && h3_results_game_type() != _h3_results_game_none)
	{
		long type = h3_results_damage_type(key);

		weapon->damage_type = type != NONE ? (int)type : -2;
	}
	return weapon;
}

/* the document's player of a game's player (made the first time), NULL */
static struct title_results_player *slot_player(long player_index, int *slot_out)
{
	long absolute;
	struct player_datum *player;
	struct title_results_player *entry;
	int slot;

	if (slot_out)
		*slot_out = -1;
	if (player_index == NONE || !(player = player_try_and_get(player_index)))
		return NULL;
	absolute = (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	if (absolute < 0 || absolute >= TRACKED)
		return NULL;
	slot = results.slot_of[absolute];
	/* (another player in the same datum: a new slot) */
	if (slot >= 0 && results.datum_of[absolute] != player_index)
		slot = -1;
	if (slot < 0)
	{
		if (results.game.player_count >= TITLE_RESULTS_PLAYERS)
			return NULL;
		slot = results.game.player_count++;
		entry = &results.game.players[slot];
		csmemset(entry, 0, sizeof(*entry));
		entry->used = TRUE;
		entry->left = -1;
		entry->color = -1;
		entry->joined = (long)seconds_now();
		results.slot_of[absolute] = slot;
		results.datum_of[absolute] = player_index;
		csmemset(&results.seen[slot], 0, sizeof(results.seen[slot]));
	}
	entry = &results.game.players[slot];
	game_report_utf8((unsigned short const *)player->name, 12, entry->name, (int)sizeof(entry->name));
	if (!entry->name[0])
		snprintf(entry->name, sizeof(entry->name), "Player %d", slot + 1);
	entry->team = results.game.teams ? (int)player->team_index : -1;
	entry->bot = player_is_bot(player_index);
	entry->machine = (int)player->network_player_data.machine_index;
	entry->color = (int)player->network_player_data.primary_color_index;
	if (slot_out)
		*slot_out = slot;
	return entry;
}

static void add_setting(char const *key, long value)
{
	struct title_results_game *game = &results.game;

	if (game->setting_count < (int)NUMBEROF(game->settings))
	{
		snprintf(game->settings[game->setting_count].key, sizeof(game->settings[0].key), "%s", key);
		game->settings[game->setting_count].value = value;
		game->setting_count++;
	}
}

/* the variant's settings: Halo 2's results kept its rules and limits; this
engine's variant has more, and every one goes */
static void variant_settings(void)
{
	struct game_variant const *variant = game_engine_get_variant();
	struct universal_variant const *universal = &variant->universal_variant;
	struct game_variant_options const *options = game_variant_options_get();

	add_setting("teams", universal->teams ? 1 : 0);
	add_setting("flags", (long)universal->flags);
	add_setting("goal_radar", universal->goal_radar);
	add_setting("odd_man_out", universal->odd_man_out ? 1 : 0);
	add_setting("respawn_time_growth", universal->respawn_time_growth);
	add_setting("respawn_time", universal->respawn_time);
	add_setting("suicide_penalty", universal->suicide_penalty);
	add_setting("lives", universal->lives);
	add_setting("health_percent", (long)(universal->health * 100.0f));
	add_setting("score_to_win", universal->score_to_win);
	add_setting("weapon_set", universal->weapon_set);
	add_setting("vehicle_set", universal->vehicle_set);
	add_setting("variant_flags", (long)variant->flags);
	if (options)
	{
		add_setting("time_limit_minutes", h2_rules_time_limit(options->time_limit));
		add_setting("friendly_fire", options->friendly_fire);
		add_setting("friendly_fire_penalty", options->friendly_fire_penalty);
		add_setting("vehicle_respawn_time", options->vehicle_respawn_time);
		add_setting("auto_team_balance", options->auto_team_balance ? 1 : 0);
		add_setting("radar_players", options->radar_players);
		add_setting("loadout", options->loadout);
		add_setting("primary_weapon", options->primary_weapon);
		add_setting("secondary_weapon", options->secondary_weapon);
		add_setting("no_map_weapons", options->no_map_weapons ? 1 : 0);
	}
	switch (variant->game_engine_index)
	{
	case game_engine_ctf:
		add_setting("ctf_assault", variant->game_engine_variant.ctf.assault ? 1 : 0);
		add_setting("ctf_reset_on_capture", variant->game_engine_variant.ctf.reset_on_capture ? 1 : 0);
		add_setting("ctf_flag_must_reset", variant->game_engine_variant.ctf.flag_must_reset ? 1 : 0);
		add_setting("ctf_flag_at_home_to_score", variant->game_engine_variant.ctf.flag_at_home_to_score ? 1 : 0);
		add_setting("ctf_single_flag_time", variant->game_engine_variant.ctf.single_flag_time);
		break;
	case game_engine_slayer:
		add_setting("slayer_no_death_bonus", variant->game_engine_variant.slayer.no_death_bonus ? 1 : 0);
		add_setting("slayer_no_kill_penalty", variant->game_engine_variant.slayer.no_kill_penalty ? 1 : 0);
		add_setting("slayer_kill_in_order", variant->game_engine_variant.slayer.kill_in_order ? 1 : 0);
		break;
	case game_engine_king:
		add_setting("king_moving_hill", variant->game_engine_variant.king.moving_hill ? 1 : 0);
		break;
	case game_engine_oddball:
		add_setting("oddball_random_start", variant->game_engine_variant.oddball.random_start ? 1 : 0);
		add_setting("oddball_ball_spawn_delay", variant->game_engine_variant.oddball.ball_spawn_delay ? 1 : 0);
		add_setting("oddball_speed_with_ball", variant->game_engine_variant.oddball.speed_with_ball);
		add_setting("oddball_trait_with_ball", variant->game_engine_variant.oddball.trait_with_ball);
		add_setting("oddball_trait_without_ball", variant->game_engine_variant.oddball.trait_without_ball);
		add_setting("oddball_ball_type", variant->game_engine_variant.oddball.oddball_ball_type);
		add_setting("oddball_ball_spawn_count", variant->game_engine_variant.oddball.ball_spawn_count);
		break;
	case game_engine_race:
		add_setting("race_type", variant->game_engine_variant.race.race_type);
		add_setting("race_team_scoring", variant->game_engine_variant.race.team_scoring);
		break;
	case game_engine_bomb:
		add_setting("bomb_arm_time", variant->game_engine_variant.bomb.arm_time);
		add_setting("bomb_reset_time", variant->game_engine_variant.bomb.reset_time);
		add_setting("bomb_round_time", variant->game_engine_variant.bomb.round_time);
		add_setting("bomb_flags", variant->game_engine_variant.bomb.flags);
		add_setting("bomb_traits", variant->game_engine_variant.bomb.traits);
		break;
	}
}

static void begin(void)
{
	struct title_results_game *game = &results.game;
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *network_game = server ? network_game_server_get_game(server) : NULL;
	struct game_variant *variant = game_engine_get_variant();
	char const *agent = build_identity_user_agent();
	char const *open = strchr(agent, '(');
	unsigned char id[16];
	int index;

	csmemset(&results, 0, sizeof(results));
	h3_results_clear();
	for (index = 0; index < TRACKED; index++)
	{
		results.slot_of[index] = -1;
		results.datum_of[index] = NONE;
	}
	game->title = document_title();
	game->positions_seconds = positions_sampled() ? event_upload_position_seconds() : 0;
	event_upload_random(id, sizeof(id));
	for (index = 0; index < 16; index++)
		snprintf(game->id + index * 2, 3, "%02x", id[index]);
	if (network_game)
	{
		snprintf(game->map, sizeof(game->map), "%s", network_game->map.name);
		game_report_utf8((unsigned short const *)network_game->name, 16, game->server_name, (int)sizeof(game->server_name));
	}
	{
		char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;

		snprintf(game->scenario, sizeof(game->scenario), "%s", scenario ? scenario : "");
	}
	game_report_utf8((unsigned short const *)variant->human_readable_game_description, 12, game->gametype,
		(int)sizeof(game->gametype));
	game->engine = (int)variant->game_engine_index;
	game->teams = variant->universal_variant.teams ? 1 : 0;
	snprintf(game->build, sizeof(game->build), "%s", updater_version());
	if (open)
	{
		int used = 0;

		for (open++; *open && *open != ')' && used < (int)sizeof(game->platform) - 1; open++)
		{
			char character = *open == ' ' ? '-' : *open;

			game->platform[used++] = character >= 'A' && character <= 'Z' ? (char)(character - 'A' + 'a') : character;
		}
		game->platform[used] = 0;
	}
	if (browser_dedicated())
		snprintf(game->platform + strlen(game->platform), sizeof(game->platform) - strlen(game->platform), "%s",
			game->platform[0] ? "-server" : "server");
	/* (a dedicated server's playlist: its file's name, the hopper's) */
	if (browser_dedicated() && getenv("HALO_DEDICATED"))
	{
		char const *name = getenv("HALO_DEDICATED");
		char const *slash = strrchr(name, '/');
		char *dot;

		if (strrchr(name, '\\') > slash)
			slash = strrchr(name, '\\');
		snprintf(game->playlist, sizeof(game->playlist), "%s", slash ? slash + 1 : name);
		dot = strrchr(game->playlist, '.');
		if (dot)
			*dot = 0;
	}
	event_upload_invite(game->invite, (int)sizeof(game->invite));
	game->ended = game->started = (long)event_upload_time() - (long)(game_time_get() / TICKS_PER_SECOND);
	variant_settings();
	results.started_tick = game_time_get();
	results.last_tick = results.started_tick;
	results.last_holder_tick = -H3_HOLDER_TICKS;
	results.recording = TRUE;
	platform_log("Title results: recording %s game %s (%s)", game->title, game->id, game->map);
}

static void holder_event(int slot, int kind, int objective, struct player_datum const *player)
{
	struct title_results_event *event;
	float position[3];

	if (!player_position(player, position))
		return;
	event = title_results_event_add(&results.game);
	if (!event)
		return;
	event->kind = kind;
	event->seconds = seconds_now();
	event->player = slot;
	event->objective = objective;
	csmemcpy(event->position, position, sizeof(position));
}

/* a living player's position, when its sample is due (the first a tick
later per slot, up to a second, so the players' samples spread out) */
static void position_sample(int slot, struct player_datum const *player, long tick)
{
	long interval = (long)results.game.positions_seconds * TICKS_PER_SECOND;
	float position[3];

	if (interval <= 0)
		return;
	if (!results.seen[slot].position_tick)
		results.seen[slot].position_tick = tick + 1 + slot % TICKS_PER_SECOND;
	if (tick < results.seen[slot].position_tick || !object_position(player->unit_index, position))
		return;
	title_results_position_add(&results.game, seconds_now(), slot, position);
	/* (read again: a full room doubles the interval) */
	results.seen[slot].position_tick = tick + (long)results.game.positions_seconds * TICKS_PER_SECOND;
}

/* each tick: the players, their time alive, and the objectives' holders */
/* (once a frame; elapsed: the ticks since the last, 0 in a frame of no
new tick) */
static void track(long tick, long elapsed)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long engine = game_engine_get_variant()->game_engine_index;
	long h3_type = h3_results_game_type();
	boolean halo3 = h3_type != _h3_results_game_none;
	boolean sample = tick - results.last_holder_tick >= (halo3 ? H3_HOLDER_TICKS : HOLDER_TICKS);
	boolean sampled = FALSE;
	boolean present[TITLE_RESULTS_PLAYERS];
	int slot;

	csmemset(present, 0, sizeof(present));
	/* (a Halo 3 level's own counts, from its game types) */
	if (halo3)
		h3_results_update(elapsed);
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct title_results_player *entry = slot_player(iterator.datum_index, &slot);
		union multiplayer_statistics const *statistics = &player->statistics.multiplayer_statistics;
		struct unit_datum *unit;
		int holding = TITLE_RESULTS_OBJECTIVE_NONE;

		if (!entry)
			continue;
		present[slot] = TRUE;
		if (player->quit_out_of_game)
		{
			if (!entry->quit)
			{
				entry->quit = TRUE;
				entry->left = (long)seconds_now();
			}
			continue;
		}
		unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
		/* (looked for once a second until there is one) */
		if (tick >= results.seen[slot].home_tick)
		{
			results.seen[slot].home_tick = tick + TICKS_PER_SECOND;
			player_home(entry, player);
		}
		if (unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		{
			results.seen[slot].alive_ticks += elapsed;
			position_sample(slot, player, tick);
		}
		/* who holds what (Halo 2's objective holder samples) */
		switch (engine)
		{
		case game_engine_ctf:
			if (h2_medals_carrying(iterator.datum_index))
				holding = TITLE_RESULTS_OBJECTIVE_FLAG;
			if (statistics->ctf_statistics.flag_scores > results.seen[slot].flag_scores)
				holder_event(slot, TITLE_RESULTS_EVENT_FLAG_SCORE, TITLE_RESULTS_OBJECTIVE_FLAG, player);
			results.seen[slot].flag_scores = statistics->ctf_statistics.flag_scores;
			break;
		case game_engine_bomb:
		{
			long bomb_index = game_engine_bomb_weapon();

			if (bomb_index != NONE && player->unit_index != NONE && unit_has_weapon(player->unit_index, bomb_index))
				holding = TITLE_RESULTS_OBJECTIVE_BOMB;
			break;
		}
		case game_engine_oddball:
			if (statistics->oddball_statistics.time_with_the_ball != results.seen[slot].ball_time)
			{
				results.seen[slot].ball_time = statistics->oddball_statistics.time_with_the_ball;
				results.seen[slot].ball_tick = tick;
			}
			if (results.seen[slot].ball_tick && tick - results.seen[slot].ball_tick <= HOLD_TICKS)
				holding = TITLE_RESULTS_OBJECTIVE_BALL;
			break;
		case game_engine_king:
			if (statistics->king_statistics.time_on_hill != results.seen[slot].hill_time)
			{
				results.seen[slot].hill_time = statistics->king_statistics.time_on_hill;
				results.seen[slot].hill_tick = tick;
			}
			if (results.seen[slot].hill_tick && tick - results.seen[slot].hill_tick <= HOLD_TICKS)
				holding = TITLE_RESULTS_OBJECTIVE_HILL;
			break;
		}
		/* (a Halo 3 level's carriers: its flag's, bomb's, VIP and juggernaut) */
		if (halo3)
		{
			switch (h3_results_carrying(iterator.datum_index))
			{
			case _h3_results_carries_flag: holding = TITLE_RESULTS_OBJECTIVE_FLAG; break;
			case _h3_results_carries_bomb: holding = TITLE_RESULTS_OBJECTIVE_BOMB; break;
			case _h3_results_carries_vip: holding = TITLE_RESULTS_OBJECTIVE_VIP; break;
			case _h3_results_carries_juggernaut: holding = TITLE_RESULTS_OBJECTIVE_JUGGERNAUT; break;
			default:
				/* (Halo 3's Juggernaut is the oddball engine's: no ball held) */
				if (holding == TITLE_RESULTS_OBJECTIVE_BALL && h3_type == _h3_results_game_juggernaut)
					holding = TITLE_RESULTS_OBJECTIVE_NONE;
				break;
			}
		}
		if (holding != TITLE_RESULTS_OBJECTIVE_NONE && sample)
		{
			holder_event(slot, TITLE_RESULTS_EVENT_HOLDER, holding, player);
			sampled = TRUE;
		}
	}
	if (sampled)
		results.last_holder_tick = tick;
	/* (a player gone from the game: left, as they stood) */
	for (slot = 0; slot < results.game.player_count; slot++)
	{
		struct title_results_player *entry = &results.game.players[slot];

		if (!present[slot] && !entry->quit)
		{
			entry->quit = TRUE;
			entry->left = (long)seconds_now();
		}
	}
}

static void statistic(struct title_results_player *entry, char const *key, long value)
{
	title_results_count_add(entry->statistics, &entry->statistic_count, TITLE_RESULTS_STATISTICS, key, value);
}

/* the end: every player's statistics, scores and medals, the teams, the
machines */
static void finish(void)
{
	static struct browser_report_player ranking[TRACKED];
	struct title_results_game *game = &results.game;
	struct data_iterator iterator;
	struct player_datum *player;
	struct game_variant *variant = game_engine_get_variant();
	long count, index, engine = variant->game_engine_index;
	/* (Juggernaut is the oddball engine with a juggernaut, not a ball: its
	ball type, game_engine_oddball.c's oddball_ball_type, not _oddball_normal,
	0; Halo 2 named its counts for it) */
	boolean juggernaut = engine == game_engine_oddball && variant->game_engine_variant.oddball.oddball_ball_type != 0;
	long h3_type = h3_results_game_type();
	int first_places = 0, slot;
	size_t length;
	char *json;

	game->ended = (long)event_upload_time();
	/* (a Halo 3 level's last round: its end counted) */
	h3_results_game_ended();
	game->bots = FALSE;
	count = game_engine_report_lines(ranking, TRACKED);
	for (index = 0; index < count; index++)
		first_places += ranking[index].place <= 1;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct title_results_player *entry = slot_player(iterator.datum_index, &slot);
		struct game_statistics const *statistics = &player->statistics;

		if (!entry)
			continue;
		entry->kills = statistics->kills[0];
		entry->deaths = statistics->deaths;
		entry->assists = statistics->assists[0];
		entry->betrayals = statistics->friendly_fire_kills;
		entry->suicides = statistics->suicides;
		entry->place = -1;
		for (index = 0; index < count; index++)
		{
			if (!csmemcmp(ranking[index].name, player->name, sizeof(player->name)))
			{
				entry->place = ranking[index].place > 0 ? ranking[index].place - 1 : 0;
				entry->score = ranking[index].score;
				break;
			}
		}
		/* Halo 2's statistics, by the original's names (docs/delta/title-results.md) */
		statistic(entry, "games_played", 1);
		statistic(entry, "games_quit", entry->quit ? 1 : 0);
		statistic(entry, "games_completed", entry->quit ? 0 : 1);
		statistic(entry, "games_won", !entry->quit && entry->place == 0 && first_places < count ? 1 : 0);
		statistic(entry, "games_tied", !entry->quit && entry->place == 0 && first_places > 1 ? 1 : 0);
		statistic(entry, "kills", entry->kills);
		statistic(entry, "assists", entry->assists);
		statistic(entry, "deaths", entry->deaths);
		statistic(entry, "betrayals", entry->betrayals);
		statistic(entry, "suicides", entry->suicides);
		statistic(entry, "most_kills_in_a_row", results.seen[slot].best_spree);
		statistic(entry, "seconds_alive", results.seen[slot].alive_ticks / TICKS_PER_SECOND);
		/* (the original's sums over its damage categories: the weapons'
		counts here, or the engine's own if more) */
		{
			long fired = 0, hit = 0;
			int weapon;

			for (weapon = 0; weapon < entry->weapon_count; weapon++)
			{
				fired += (long)entry->weapons[weapon].shots_fired;
				hit += (long)entry->weapons[weapon].shots_hit;
			}
			statistic(entry, "shots_fired", fired > statistics->shots_fired ? fired : statistics->shots_fired);
			statistic(entry, "shots_hit", hit > statistics->shots_hit ? hit : statistics->shots_hit);
		}
		switch (engine)
		{
		case game_engine_ctf:
			/* (Halo 3's Assault: its bomb's, below) */
			if (h3_type == _h3_results_game_assault)
				break;
			statistic(entry, "ctf_flag_scores", statistics->multiplayer_statistics.ctf_statistics.flag_scores);
			statistic(entry, "ctf_flag_grabs", statistics->multiplayer_statistics.ctf_statistics.flag_grabs);
			statistic(entry, "ctf_flag_returns", statistics->multiplayer_statistics.ctf_statistics.flag_returns);
			break;
		/* (the engine counts its times in ticks; the original's are seconds,
		as seconds_alive, game_results_record_and_updates.cpp's table) */
		case game_engine_oddball:
			/* (Halo 3's Oddball: its carriers' kills; its Juggernaut: the time as
			the juggernaut, which the engine does not count: below) */
			if (h3_type == _h3_results_game_oddball)
			{
				statistic(entry, "oddball_time_with_ball",
					statistics->multiplayer_statistics.oddball_statistics.time_with_the_ball / TICKS_PER_SECOND);
				break;
			}
			if (h3_type != _h3_results_game_juggernaut)
				statistic(entry, juggernaut ? "juggernaut_total_control_time" : "oddball_time_with_ball",
					statistics->multiplayer_statistics.oddball_statistics.time_with_the_ball / TICKS_PER_SECOND);
			statistic(entry, juggernaut ? "juggernaut_kills" : "oddball_ball_carrier_kills",
				statistics->multiplayer_statistics.oddball_statistics.ball_carrier_kills);
			statistic(entry, juggernaut ? "juggernaut_kills_as_juggernaut" :
				"oddball_kills_as_carrier", statistics->multiplayer_statistics.oddball_statistics.kills_as_ball_carrier);
			break;
		case game_engine_king:
			/* (Halo 3's Territories: its own, below) */
			if (h3_type == _h3_results_game_territories)
				break;
			statistic(entry, "king_time_on_hill",
				statistics->multiplayer_statistics.king_statistics.time_on_hill / TICKS_PER_SECOND);
			break;
		case game_engine_race:
			statistic(entry, "race_laps", statistics->multiplayer_statistics.race_statistics.laps);
			statistic(entry, "race_best_lap_time",
				statistics->multiplayer_statistics.race_statistics.best_lap_time / TICKS_PER_SECOND);
			break;
		}
		/* the title's own record: Halo 2's 24 medals and its counts */
		if (h2_medals_active())
		{
			struct h2_medal_record record;
			int medal;

			if (h2_medals_record(iterator.datum_index, &record))
			{
				for (medal = 0; medal < H2_MEDAL_COUNT; medal++)
				{
					char const *key = title_report_h2_key(medal);

					if (key && key[0])
						title_results_count_add(entry->medals, &entry->medal_count, TITLE_RESULTS_MEDALS, key, record.counts[medal]);
				}
				/* (our extra medals, in Halo 2's spare medal slots:
				h2_medals_protocol.h) */
				for (medal = 0; medal < H2_EXTRA_MEDAL_COUNT; medal++)
					title_results_count_add(entry->medals, &entry->medal_count, TITLE_RESULTS_MEDALS,
						h2_extra_medal_key(medal), record.extras[medal]);
				statistic(entry, "head_shots", record.head_shots);
				if (record.best_spree > results.seen[slot].best_spree)
					statistic(entry, "most_kills_in_a_row", record.best_spree - results.seen[slot].best_spree);
				if (engine == game_engine_ctf)
				{
					statistic(entry, "ctf_flag_carrier_kills", record.counts[H2_MEDAL_FLAG_CARRIER_KILL]);
					statistic(entry, "ctf_bomb_plants", record.counts[H2_MEDAL_BOMB_PLANT]);
					statistic(entry, "ctf_bomb_carrier_kills", record.counts[H2_MEDAL_BOMB_CARRIER_KILL]);
				}
				if (engine == game_engine_king)
				{
					/* (the original's statistics 28 and 27: King's kills
					of players on the hill, and from it) */
					statistic(entry, "king_kills_on_hill", record.type_counts[0]);
					statistic(entry, "king_kills_from_hill", record.type_counts[1]);
				}
			}
		}
		else if (h3_medals_level())
		{
			long medal, medals = h3_medals_count();
			char key[TITLE_REPORT_KEY_SIZE];

			for (medal = 0; medal < medals; medal++)
			{
				long value = h3_medals_player_count(iterator.datum_index, medal);

				if (value > 0 && title_report_h3_key(h3_medals_name(medal), key))
					title_results_count_add(entry->medals, &entry->medal_count, TITLE_RESULTS_MEDALS, key, value);
			}
		}
		/* Halo 3's statistics by the original's names, and its medals by the
		original's slots (h3_results.c, docs/delta/title-results.md) */
		if (h3_type != _h3_results_game_none)
		{
			long which;

			for (which = 0; which < NUMBER_OF_H3_RESULTS_STATISTICS; which++)
			{
				long value = h3_results_statistic(iterator.datum_index, which);

				if (!h3_results_statistic_applies(which, h3_type))
					continue;
				/* (a game of one round: its round's score is the game's) */
				if (which == _h3_results_in_round_score && !h3_results_rounds_ended())
					value = entry->score;
				statistic(entry, h3_results_statistic_key(which), value);
			}
			statistic(entry, "in_game_total_score", entry->score);
			if (h3_type == _h3_results_game_assault)
			{
				long armed, carrier_kills;

				h2_assault_player_counts(iterator.datum_index, &armed, &carrier_kills);
				statistic(entry, "assault_bomb_grabs", statistics->multiplayer_statistics.ctf_statistics.flag_grabs);
				statistic(entry, "assault_bomb_arms", armed);
				statistic(entry, "assault_bomb_detonations", statistics->multiplayer_statistics.ctf_statistics.flag_scores);
			}
			if (h3_type == _h3_results_game_territories)
			{
				real_point3d centers[16];

				statistic(entry, "territories_owned", h2_territories_held(iterator.datum_index, centers, NUMBEROF(centers)));
			}
			for (which = 0; which < H3_RESULTS_MEDAL_SLOTS; which++)
			{
				long value = h3_results_medal_slot(iterator.datum_index, which);

				if (value > 0)
					title_results_count_add(entry->medal_slots, &entry->medal_slot_count, TITLE_RESULTS_MEDALS,
						h3_results_medal_slot_key(which), value);
			}
		}
		if (entry->bot)
			game->bots = TRUE;
	}
	for (slot = 0; slot < game->player_count; slot++)
	{
		if (game->players[slot].bot)
			game->bots = TRUE;
	}
	/* the teams: their place, score and totals */
	if (game->teams)
	{
		for (slot = 0; slot < game->player_count; slot++)
		{
			struct title_results_player const *entry = &game->players[slot];
			int team = entry->team;
			int row;

			if (team < 0 || team >= TITLE_RESULTS_TEAMS)
				continue;
			for (row = 0; row < game->team_count && game->team_rows[row].team != team; row++)
				;
			if (row == game->team_count)
			{
				if (game->team_count >= TITLE_RESULTS_TEAMS)
					continue;
				csmemset(&game->team_rows[row], 0, sizeof(game->team_rows[row]));
				game->team_rows[row].used = TRUE;
				game->team_rows[row].team = team;
				game->team_rows[row].score = game_engine_get_team_score((short)team);
				game->team_count++;
			}
			game->team_rows[row].kills += entry->kills;
			game->team_rows[row].deaths += entry->deaths;
			game->team_rows[row].assists += entry->assists;
			game->team_rows[row].betrayals += entry->betrayals;
			game->team_rows[row].suicides += entry->suicides;
		}
		for (slot = 0; slot < game->team_count; slot++)
		{
			int other, place = 0;

			for (other = 0; other < game->team_count; other++)
				place += game->team_rows[other].score > game->team_rows[slot].score;
			game->team_rows[slot].place = place;
		}
	}
	/* the machines: each player's, and the host's (its own players') */
	for (slot = 0; slot < game->player_count; slot++)
	{
		struct title_results_player const *entry = &game->players[slot];
		int machine;

		if (entry->machine < 0)
			continue;
		for (machine = 0; machine < game->machine_count && game->machines[machine].index != entry->machine; machine++)
			;
		if (machine == game->machine_count)
		{
			if (game->machine_count >= TITLE_RESULTS_MACHINES)
				continue;
			csmemset(&game->machines[machine], 0, sizeof(game->machines[machine]));
			game->machines[machine].used = TRUE;
			game->machines[machine].index = entry->machine;
			game->machine_count++;
		}
		game->machines[machine].connected |= !entry->quit;
		game->machines[machine].bot |= entry->bot;
	}
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		int machine;

		if (player->local_player_index == NONE)
			continue;
		for (machine = 0; machine < game->machine_count; machine++)
		{
			if (game->machines[machine].index == (int)player->network_player_data.machine_index)
				game->machines[machine].host = game->machines[machine].initial_host = TRUE;
		}
	}
	{
		long limit = variant->universal_variant.score_to_win;
		int scored = FALSE;
		struct game_variant_options const *options = game_variant_options_get();
		long minutes = options ? h2_rules_time_limit(options->time_limit) : 0;
		/* (the time limit reached, within a second or two: the engines keep
		some scores in their own units, Oddball's and King's in ticks, so
		the time is asked first) */
		boolean out_of_time = minutes > 0 && game->ended - game->started >= minutes * 60 - 2;
		boolean timed = limit <= 0 || minutes > 0;

		for (slot = 0; slot < game->player_count && limit > 0; slot++)
			scored |= game->players[slot].score >= limit;
		for (slot = 0; slot < game->team_count && limit > 0; slot++)
			scored |= game->team_rows[slot].score >= limit;
		snprintf(game->end_reason, sizeof(game->end_reason), "%s",
			out_of_time ? "time" : scored ? "score" : timed ? "time" : "other");
	}
	{
		/* (written with the game's allocator, cseries.h's, which this
		folder's files get through h2_port.h; the upload frees it with the C
		library's: a copy in the C library's, "(malloc)" being the function
		and not cseries.h's macro) */
		char *written = title_results_json(game, &length);

		json = written ? (char *)(malloc)(length + 1) : NULL;
		if (json)
			csmemcpy(json, written, length + 1);
		title_results_free(written);
	}
	if (!json)
	{
		platform_log("Title results: out of memory for game %s", game->id);
		return;
	}
	platform_log("Title results: game %s ended: %d players, %d events (%ld dropped), %s", game->id, game->player_count,
		game->event_count, game->events_dropped, game->bots ? "with bots" : "no bots");
	if (game->positions_seconds > 0)
		platform_log("Title results: game %s: %d positions, every %d s at the end (%ld dropped); %lu bytes", game->id,
			game->position_count, game->positions_seconds, game->positions_dropped, (unsigned long)length);
	/* (Halo 3's team scores: whether they were the final ones, seen again in the postgame) */
	if (h3_type != _h3_results_game_none && game->teams)
	{
		for (slot = 0; slot < game->team_count; slot++)
			results.scores_sent[slot] = game->team_rows[slot].score;
		results.scores_check_time = game->ended + SCORES_CHECK_SECONDS;
	}
	event_upload_submit_title_results(json, length, game->id);
}

/* (a Halo 3 game's postgame, a few seconds after its document was written)
its teams' scores now against the document's, logged: the document is
written as the game ends, and these show whether a game type still changed
a team's score after that */
static void scores_check(boolean running)
{
	struct title_results_game const *game = &results.game;
	int slot, changed = 0;

	if (!running)
	{
		results.scores_check_time = 0;
		return;
	}
	if ((long)event_upload_time() < results.scores_check_time)
		return;
	results.scores_check_time = 0;
	for (slot = 0; slot < game->team_count; slot++)
	{
		long now = game_engine_get_team_score((short)game->team_rows[slot].team);

		if (now != results.scores_sent[slot])
		{
			platform_log("Title results: game %s: team %d's score was %ld in the document, %ld after", game->id,
				game->team_rows[slot].team, results.scores_sent[slot], now);
			changed++;
		}
	}
	if (!changed)
		platform_log("Title results: game %s: the teams' scores were final in the document", game->id);
}

/* ---------- public code */

void title_results_damage(long object_index, long definition_index, long owner_player_index, long owner_object_index,
	int headshot, int killing)
{
	(void)owner_object_index;
	if (!RESULTS_RECORDING)
		return;
	if (killing)
	{
		long now = game_time_get();
		int index, kept = 0;
		struct title_results_blow *blow = NULL;

		/* (last tick's are gone; this unit's earlier blow is replaced) */
		for (index = 0; index < results.blow_count; index++)
		{
			if (results.blows[index].tick == now && results.blows[index].victim_unit != object_index)
				results.blows[kept++] = results.blows[index];
		}
		results.blow_count = kept;
		if (results.blow_count < BLOWS)
			blow = &results.blows[results.blow_count++];
		if (blow)
		{
			blow->tick = now;
			blow->definition_index = definition_index;
			blow->victim_unit = object_index;
			blow->headshot = headshot ? TRUE : FALSE;
		}
	}
	/* a hit: another player's unit hurt by this player's blow, not a melee */
	{
		struct unit_datum *victim = unit_try_and_get(object_index);
		char key[TITLE_RESULTS_KEY];
		struct title_results_player *entry;
		struct title_results_weapon *weapon;

		if (!victim || victim->unit.player_index == NONE || owner_player_index == NONE ||
			victim->unit.player_index == owner_player_index)
		{
			return;
		}
		weapon_key(definition_index, key, (int)sizeof(key));
		if (!key[0] || strstr(key, "melee"))
			return;
		entry = slot_player(owner_player_index, NULL);
		weapon = entry ? weapon_of(entry, key) : NULL;
		if (weapon)
			weapon->shots_hit++;
	}
}

void title_results_shots(long owner_player_index, long weapon_definition_index, short count)
{
	char key[TITLE_RESULTS_KEY];
	struct title_results_player *entry;
	struct title_results_weapon *weapon;

	if (!RESULTS_RECORDING || count <= 0 || owner_player_index == NONE)
		return;
	weapon_key(weapon_definition_index, key, (int)sizeof(key));
	entry = slot_player(owner_player_index, NULL);
	weapon = entry ? weapon_of(entry, key) : NULL;
	if (weapon)
		weapon->shots_fired += (uint32_t)count;
}

void title_results_player_killed(long killing_player_index, long dead_player_index, int friendly_fire)
{
	struct title_results_player *killer, *dead;
	struct player_datum *killer_player, *dead_player;
	struct title_results_event *event;
	int killer_slot = -1, dead_slot = -1;
	struct title_results_blow const *blow = NULL;
	/* (a suicide is the player's own kill; a death of no player's, a fall
	or a kill volume, is a death only, as the engine's own counts say) */
	boolean suicide = killing_player_index != NONE && killing_player_index == dead_player_index;
	char key[TITLE_RESULTS_KEY];

	if (!RESULTS_RECORDING || dead_player_index == NONE || !game_engine_can_score())
		return;
	/* (a Halo 3 level's game types' counts, before they take the death) */
	h3_results_player_killed(killing_player_index, dead_player_index, friendly_fire);
	dead = slot_player(dead_player_index, &dead_slot);
	killer = suicide || killing_player_index == NONE ? NULL : slot_player(killing_player_index, &killer_slot);
	dead_player = player_try_and_get(dead_player_index);
	killer_player = killer ? player_try_and_get(killing_player_index) : NULL;
	/* the blow that killed this player's unit, this tick */
	if (dead_player)
	{
		long now = game_time_get();
		int index;

		for (index = 0; index < results.blow_count && !blow; index++)
		{
			struct title_results_blow const *candidate = &results.blows[index];

			if (candidate->tick == now && candidate->victim_unit != NONE &&
				(candidate->victim_unit == dead_player->unit_index || candidate->victim_unit == dead_player->dead_unit_index))
			{
				blow = candidate;
			}
		}
	}
	key[0] = 0;
	if (blow)
		weapon_key(blow->definition_index, key, (int)sizeof(key));
	/* the weapon's counts (the original's damage categories) */
	if (dead)
	{
		struct title_results_weapon *weapon = weapon_of(dead, key);

		if (weapon)
			weapon->deaths++;
		results.seen[dead_slot].spree = 0;
	}
	if (killer)
	{
		struct title_results_weapon *weapon = weapon_of(killer, key);

		if (weapon)
		{
			if (friendly_fire)
				weapon->betrayals++;
			else
			{
				weapon->kills++;
				if (blow && blow->headshot)
					weapon->headshots++;
			}
		}
		if (!friendly_fire)
		{
			if (++results.seen[killer_slot].spree > results.seen[killer_slot].best_spree)
				results.seen[killer_slot].best_spree = results.seen[killer_slot].spree;
			if (dead_slot >= 0 && killer->versus[dead_slot] < 0xFFFF)
				killer->versus[dead_slot]++;
		}
	}
	else if (dead && suicide)
	{
		struct title_results_weapon *weapon = weapon_of(dead, key);

		if (weapon)
			weapon->suicides++;
	}
	/* the kill as an event, with where they were */
	event = title_results_event_add(&results.game);
	if (event)
	{
		long victim_unit = blow ? blow->victim_unit : NONE;

		event->kind = TITLE_RESULTS_EVENT_KILL;
		event->seconds = seconds_now();
		event->player = killer_slot;
		event->other = dead_slot;
		event->weapon = title_results_weapon_key(&results.game, key);
		if (blow && blow->headshot)
			event->marks |= TITLE_RESULTS_KILL_HEADSHOT;
		if (suicide)
			event->marks |= TITLE_RESULTS_KILL_SUICIDE;
		else if (friendly_fire)
			event->marks |= TITLE_RESULTS_KILL_BETRAYAL;
		if (dead_player)
		{
			if (victim_unit == NONE)
				victim_unit = dead_player->unit_index != NONE ? dead_player->unit_index : dead_player->dead_unit_index;
			if (object_position(victim_unit, event->other_position))
				event->marks |= TITLE_RESULTS_KILL_VICTIM_POSITION;
		}
		if (killer_player && player_position(killer_player, event->position))
			event->marks |= TITLE_RESULTS_KILL_KILLER_POSITION;
	}
}

#if defined(HALO_VITA)
static void results_let_go(void)
{
	if (results_made)
		(free)(results_made);
	results_made = NULL;
}

static boolean results_room(void)
{
	static boolean said;

	/* ("(malloc)" and "(free)" the C library's, as finish's copy of the document: this unit's calloc is the Halo 2
	modes' heap's (h2_heap.h, read by every unit), and a block of that heap given to the C library's free broke the C
	heap at the record's first let go) */
	if (!results_made && (results_made = (malloc)(sizeof(*results_made))) != NULL)
		csmemset(results_made, 0, sizeof(*results_made));
	if (!results_made)
	{
		if (!said)
			platform_log("Title results: no room to record the game (%lu KB)", (unsigned long)(sizeof(*results_made) >> 10));
		said = TRUE;
		return FALSE;
	}
	said = FALSE;
	return TRUE;
}
#define RESULTS_LET_GO() results_let_go()
#define RESULTS_ROOM() results_room()
/* (whether the record is made: the Vita's is made only for a game it records, and let go after) */
#define RESULTS_MADE() (results_made != NULL)
#else
#define RESULTS_LET_GO()
#define RESULTS_ROOM() TRUE
#define RESULTS_MADE() TRUE
#endif

void title_results_update(void)
{
	boolean hosting = game_connection() == _game_connection_network_server;
	long tick, elapsed;

	if (RESULTS_MADE() && results.scores_check_time && !results.recording)
		scores_check(hosting && game_engine_running());
	if (!hosting || !game_engine_running() || !document_title())
	{
		if (RESULTS_RECORDING)
		{
			results.recording = FALSE;
			platform_log("Title results: the game stopped before its end: not sent");
		}
		RESULTS_LET_GO();
		return;
	}
	tick = game_time_get();
	/* (a new game: the game's time went back) */
	if (RESULTS_RECORDING && tick < results.last_tick)
		results.recording = FALSE;
	if (!RESULTS_RECORDING)
	{
		/* (a Halo 3 film played back is a game that was reported when it was played: h3_film.c) */
		if (!game_engine_can_score() || !title_results_upload_enabled() || !RESULTS_ROOM() || h3_film_playing())
			return;
		begin();
		results.last_tick = tick;
	}
	elapsed = tick - results.last_tick;
	results.last_tick = tick;
	if (!game_engine_can_score())
	{
		track(tick, elapsed);
		finish();
		/* (not again until the next game starts: the postgame cannot score) */
		results.recording = FALSE;
		RESULTS_LET_GO();
		return;
	}
	track(tick, elapsed);
}

#endif
