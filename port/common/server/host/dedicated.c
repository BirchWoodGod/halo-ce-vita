/*
DEDICATED.C

The dedicated server (server/README.md): with HALO_DEDICATED naming a
playlist file in the data folder (playlists/slayer.txt, beside maps), the
game hosts system link games by itself, one playlist entry after another,
with no player of its own. Built into the game browser's builds
(configure.py --game-browser); without HALO_DEDICATED it does nothing.

It runs without a window: nothing drawn (d3d8_gl.c), no sound, no movies,
no display needed (SDL's dummy drivers), so it runs on a server with no
screen. Each frame (main.c, beside the user interface) the director:
  - waits for the main menu to be up, and no movie playing (the intro's
    end loads the main menu anew, which ends any network game);
  - hosts as the game's fast set-up does (player_ui.c,
    player_ui_fast_setup_network_server): the game server, its client on
    this machine with no player, and the pregame lobby's screen;
  - sets the entry's map and game type (the menu's automation:
    game_engine_get_variant_by_name);
  - starts the pregame countdown once enough players have joined (a
    lobby's players start it, and the server has none; it may run when
    server_ok_to_countdown, which lets the host's machine go without a
    player: dedicated_server_active);
  - ends a game nobody has scored in for a while, or once everyone has
    left it (game_engine_end_game, as the score limit does);
  - after each game, once the carnage report has shown a while, goes back
    to the pregame lobby (the host's A = pick game, game_engine.c) and sets
    the next entry;
  - leaves a team entry for the next one without teams while a single
    player waits (a team game needs players on both teams; joining players
    are put on the smaller team, network_server_manager.c).
With mpbots.dedicated on, the multiplayer bots wait in the lobby
(port/common/modes/mpbots/game/mpbots_lobby.c); the director counts people without
them: no countdown until a person is in (with them, the bots count toward
the players a game waits for), and a game the people left ends as an empty
one does, so a server with only bots waits on its entry as an empty one.
The game list (port/linux/src/browser.c) lists the game as it does any
hosted game, and a finished game's carnage report goes out as usual. Unless
HALO_DEDICATED_PUBLIC is false, the game is public too: its signed listing
is published on internet play's brokers (port/linux/src/p2p_lobby.c), so it
shows in every OpenCE and ChupathingyCE server browser (Join Game > Server
Browser), and is withdrawn when the server stops.

The playlist: one entry a line, a map (its name, "bloodgulch", its path, a
Custom Edition map in maps_ce as <name>@ce, "timberland@ce", a HaloMD map
in maps_md as <name>@md, "phoenix3_15@md", a Halo PC retail map in
maps_pc as <name>@pc, or an Xbox map pack's map in maps_<pack> as
<name>@<pack>, Halo CE+'s "wizard@cex": halo_map_families.h) and a game
type (game_engine_get_variant_by_name's names: slayer, team_slayer, ctf,
king, oddball, race, ...); # starts a comment.

A game type is a built-in's name, or a game type file's in the data
folder's admin/gametypes (server_admin.c: server_gametype_resolve), whose
settings the lobby is given with the game type's PC options, as the game's
own editor gives them (player_ui_set_game_variant_options).

The server's commands (server_commands.c: its console, its startup
commands and its control API, server/docs/admin.md) change what the
director does through dedicated.h: a map and game type played at once
(after which the playlist goes on where it was), the next entry at once,
the game ending, the seats, the name and the idle limit, which the lobby
takes, and another playlist (or the same one saved again), from the next
game.

The settings: the environment's (HALO_DEDICATED_*), else the settings file's
(admin/settings.toml, which the web admin page and sv_set write), else their
defaults. The playlist sv_playlist_use chose (kept in the settings file) is
played instead of HALO_DEDICATED's until HALO_DEDICATED is changed.
*/

#ifdef HALO_GAME_BROWSER

#include "cseries.h"
#include "cseries/errors.h"
#include "game/game_engine.h"
#include "interface/player_ui.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_client_manager.h"
#include "text/unicode.h"
#include "networking/network_server_manager.h"
#include "mcc_ui_network.h" /* (an MCC map whose package check failed: mcc_ui_network_map_refused) */
#include "../../../linux/host/dedicated.h"
#include "../../../linux/host/command_line.h"
#include "../../../linux/host/server_admin.h"
#include "../../../linux/host/server_conduct.h"
#include "../../../linux/host/server_votes.h"
#ifdef HALO_SERVER
#include "../../../linux/host/combat_log.h"
#include "../../../linux/host/server_combat.h"
#include "network_damage_checks.h"
#endif
#include "../../../linux/host/server_config.h"
#include "../../../linux/host/server_matchmaking.h"
#include "voice_game.h"
#ifdef HALO_SERVER
/* (the server program's control unit, built with the host's ABI: plain
types only) */
#include "../../../linux/host/server_control.h"
#endif
#include "networking/opence_wire.h" /* OpenCE's optional rules */
/* (cseries_windows.c's: the game's clock, in milliseconds) */
unsigned long system_milliseconds(void);
#ifdef HALO_GAME_BROWSER
/* (text chat's, port/linux/game/chat.h) */
void chat_host_set(int mode, int filter);
void chat_host_set_cooldown(int seconds);
void chat_host_set_cooldown_grows(int grows);
void chat_host_set_legacy(int legacy);
void chat_host_set_welcome(char const *text);
void chat_host_set_opence_welcome(int on, char const *text);
char const *chat_host_opence_welcome_text(void);
void chat_host_set_welcome_everyone(int everyone);
void chat_host_set_announcer(int on);
/* (network_distributed.c's) */
void network_distributed_set_shield_look_allowed(boolean allowed);
void network_distributed_set_kill_feed_allowed(boolean allowed);
#endif
/* (team changes', port/linux/game/team_change.h: 0 off, 1 balanced, 2 allow) */
void team_change_host_set(int policy, int margin);
/* (the host's rules', port/linux/game/host_rules.h) */
void host_rules_set_player_names(boolean allowed);
void host_rules_set_follow_camera(boolean allowed);
void host_rules_set_late_join_hold(boolean wait);
void host_rules_set_air_turn_aim(boolean fixed);
/* (OpenSauce's multiplayer maps hosted online, port/linux/include/opensauce_maps.h) */
void opensauce_maps_set_online_hosting(int on);
#ifdef HALO_SERVER
/* (the shared ban lists', server_bans.h) */
void server_bans_set_sharing(int sharing);
/* (delta_only's, server_delta_only.h) */
void server_delta_only_set(boolean on);
/* (the bans file several servers share, server_shared_bans.h) */
boolean server_shared_bans_set(char const *path);
/* (the join history's) */
#include "../../../linux/host/server_identity.h"
#include "../../../linux/host/server_joins.h"
#endif
/* (the limit on machines of one address, port/linux/game/network_distributed.c) */
void network_distributed_set_address_limit(long maximum);
/* (network_distributed.c's: a game played, the bans for a number of games
counted down) */
void network_distributed_bans_game_ended(unsigned long started);
/* (parties kept on one team, port/linux/game/party_teams.h) */
void party_teams_host_set(boolean keep);

enum
{
	/* a player's chat paused this long once they say too much too fast,
	unless set (HALO_DEDICATED_CHAT_COOLDOWN) */
	DEFAULT_CHAT_COOLDOWN_SECONDS = 5,
};

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "halo_port_features.h"
#if HALO_MPBOTS
#include "mpbots.h"
#endif

/* ---------- constants */

enum
{
	MAXIMUM_ENTRIES = DEDICATED_MAXIMUM_ENTRIES,
	/* a failed start tried again this much later */
	RETRY_MILLISECONDS = 5000,
	/* every entry skipped in a row: tried again this much later, twice as
	long each time after, up to the most */
	SKIPPED_ALL_MILLISECONDS = 5000,
	SKIPPED_ALL_MOST_MILLISECONDS = 300000,
	/* a playlist none of whose maps the server has: looked at again this
	often, nothing hosted meanwhile */
	NONE_PLAYABLE_MILLISECONDS = 30000,
	/* the carnage report shown this long before the next game's lobby,
	unless set (HALO_DEDICATED_POSTGAME_SECONDS) */
	DEFAULT_POSTGAME_SECONDS = 20,
	/* skipping the lobby (HALO_DEDICATED_SKIP_LOBBY): the next game's
	countdown, long enough for every machine to take its map and game type */
	SKIP_LOBBY_COUNTDOWN_MILLISECONDS = 3000,
	/* (Halo 2 mode) the lobby's countdown: Halo 2's own lobby counts down
	ten seconds from its leader's start, not this engine's thirty; the
	server is its game's leader (Kirk's Halo 2 decompilation) */
	HALO2_LOBBY_COUNTDOWN_MILLISECONDS = 10999,
	/* a game with no players left ended this long after the last left */
	EMPTY_GAME_MILLISECONDS = 30000,
	/* a frame at most this often: with nothing drawn, no display's refresh
	paces the main loop (60 a second, twice the game's ticks) */
	FRAME_MILLISECONDS = 16,
};

/* (network_server_manager_internal.h's, and the menus') */
word network_game_server_get_state(struct network_game_server *server, short *state_data);
struct network_game *network_game_server_get_game(struct network_game_server *server);
boolean network_game_server_change_map_name(struct network_game_server *server, char const *map_name);
void network_game_server_change_game_variant(struct network_game_server *server, struct game_variant *variant);
/* (port/linux/game/chat.h: a server line to every Chupathingy player) */
int chat_server_say(char const *text);
void network_game_server_pause_countdown(struct network_game_server *server, boolean pause_countdown);
void network_game_server_dedicated_start_countdown(struct network_game_server *server);
boolean network_game_server_dedicated_start_countdown_now(struct network_game_server *server, long milliseconds);
/* (internet play's: port/linux/src/p2p.c, p2p_lobby.c) */
void p2p_set_hosting_allowed(int allowed);
void p2p_set_hosting_public(int public);
void p2p_set_hosting_dedicated(int dedicated);
void main_set_multiplayer_map_name(char const *map_name);
void game_engine_override_map_name(char const *map_name);
long game_engine_total_score(void);
boolean main_menu_is_active(void);
boolean bink_playback_active(void);
boolean network_game_server_lobby_is_open(struct network_game_server *server);
boolean network_game_server_game_is_loading(struct network_game_server *server);
#ifdef HALO_CUSTOM_EDITION
/* (cache_files_windows.c's) */
boolean cache_files_map_can_open(char const *map_name);
#endif
/* (server_commands.c's) */
void server_commands_update(void);
/* (port/linux/src/map_repo_game.c's: Chupathingy maps' index, whose
blacklist server_map_playable holds every map to) */
void map_repo_game_refresh_wait(int milliseconds);
/* (the port's log: standard error, which the server's console shows) */
void platform_log(char const *format, ...);
/* (the platform layer's, platform.h: the calling thread waits) */
void platform_sleep_ms(unsigned long milliseconds);

enum
{
	/* network_server_manager.c's server states */
	DEDICATED_SERVER_STATE_PREGAME = 0,
	DEDICATED_SERVER_STATE_INGAME = 1,
	DEDICATED_SERVER_STATE_POSTGAME = 2,
};

/* ---------- globals */

static struct
{
	boolean initialized;
	/* (the log's line of what the server plays: said once) */
	boolean said_what_it_plays;
	boolean active;
	long entry_count;
	char maps[MAXIMUM_ENTRIES][DEDICATED_MAP_SIZE];
	char variants[MAXIMUM_ENTRIES][DEDICATED_VARIANT_SIZE];
	/* each entry's game type is played in teams (read as the playlist is,
	and again when a game type's file changes) */
	boolean teams[MAXIMUM_ENTRIES];
	char playlist[DEDICATED_MAP_SIZE];
	/* a playlist to play from the next game (sv_playlist_use), from its
	first entry or where the one played was */
	boolean pending;
	boolean pending_keep_place;
	long pending_count;
	char pending_maps[MAXIMUM_ENTRIES][DEDICATED_MAP_SIZE];
	char pending_variants[MAXIMUM_ENTRIES][DEDICATED_VARIANT_SIZE];
	char pending_playlist[DEDICATED_MAP_SIZE];
	long entry;
	long minimum_players;
	long maximum_players;
	/* (minutes without a score; 0: none) */
	long idle_limit;
	wchar_t name[16];
	/* listed in the server browser (HALO_DEDICATED_PUBLIC) */
	boolean public_game;
	/* (the first-run setup held the server from hosting) */
	boolean setup_waited;
	/* blocked names kicked (sv_name_filter: server_commands.c) */
	boolean name_filter;
	/* the carnage report's seconds; and the lobby skipped after it when
	enough players stayed (set as it ends, until the next game starts) */
	long postgame_seconds;
	boolean skip_lobby;
	boolean skip_lobby_now;
	/* the playlist's order shuffled each time it starts over (HALO_DEDICATED_PLAYLIST_SHUFFLE) */
	boolean playlist_shuffle;
	unsigned long shuffle_state;

	boolean entry_set;
	boolean entry_teams;
	word last_state;
	/* (hosting tried, and when: tried again RETRY_MILLISECONDS on) */
	boolean tried;
	unsigned long tried_time;
	unsigned long postgame_time;
	unsigned long frame_time;
	unsigned long score_time;
	long score;
	unsigned long empty_time;
	unsigned long start_time;
	/* when the game being played started (Unix seconds): the bans for a
	number of games made before it count it (sv_ban <player> 3g) */
	unsigned long game_started;
	/* (a test's: its games start with nobody in them, HALO_DEDICATED_TEST_EMPTY_GAMES) */
	boolean test_empty_games;

	/* a map and game type a command chose (sv_map): to be played next, and
	being played (the playlist's entry is then the one after it) */
	boolean chosen_pending;
	boolean chosen_playing;
	char chosen_map[DEDICATED_MAP_SIZE];
	char chosen_variant[DEDICATED_VARIANT_SIZE];
	/* the game in progress to end (a command's), and its carnage report not
	waited out when the command wanted the next game at once */
	boolean end_requested;
	boolean postgame_skipped;
	/* the entry the lobby's vote chose to play next (server_votes.h), NONE
	for none: played in place of the next */
	long voted_entry;

	/* an entry set on the server whose game has not started yet (its lobby
	gone before then: the entry skipped, not hosted again forever) */
	boolean entry_hosted;
	/* the last entry skipped and why (sv_status, the panel's); entries
	skipped in a row, and every one of them skipped: when to try again */
	char skipped[DEDICATED_SKIPPED_SIZE];
	long skipped_in_a_row;
	long skipped_all_rounds;
	boolean skipped_all;
	unsigned long skipped_all_time;
	/* none of the playlist's maps playable here (told once), and when it
	was last looked at */
	boolean none_playable;
	unsigned long none_playable_time;
	/* (matchmaking's) the countdown held until the match's players are in */
	boolean hold_countdown;
	/* the people and bots in the game, as last logged */
	long people_said;
	long bots_said;
} dedicated;

/* ---------- private code */

/* (network_server_manager.c) whether this is a test's server, whose games
start with nobody in them (HALO_DEDICATED_TEST_EMPTY_GAMES) */
boolean dedicated_test_empty_games(
	void)
{
	return dedicated.test_empty_games;
}

/* the game's bots (mpbots.dedicated: mpbots_lobby.c), and its people: its
players without them */
static long game_bots(
	void)
{
#if HALO_MPBOTS
	return mpbots_lobby_bot_players();
#else
	return 0;
#endif
}

static long game_people(
	struct network_game const *game)
{
	long people = game ? game->player_count - game_bots() : 0;

	return people > 0 ? people : 0;
}

/* (said in the log when either changes, with bots in: what the game list
counts) */
static void say_people(
	struct network_game const *game)
{
	long people = game_people(game);
	long bots = game ? game_bots() : 0;

	if (people == dedicated.people_said && bots == dedicated.bots_said)
		return;
	if (bots || dedicated.bots_said > 0)
		error(_error_silent, "dedicated: %ld people and %ld bots in the game", people, bots);
	dedicated.people_said = people;
	dedicated.bots_said = bots;
}

/* a map as the game loads it (a bare name is a multiplayer level's:
levels\test\<name>\<name>; a Halo PC map's, <name>@ce, <name>@md or
<name>@pc, stays bare, as the menus' map list plays it: cache_files_windows.c) */
static void level_path(
	char const *map,
	char *path)
{
	if (!strchr(map, '\\') && !strchr(map, '@'))
		snprintf(path, DEDICATED_MAP_SIZE, "levels\\test\\%s\\%s", map, map);
	else
		snprintf(path, DEDICATED_MAP_SIZE, "%s", map);
}

/* a playlist, in the data folder (the game's d:, beside maps), into maps
and variants: how many entries, or -1 if it cannot be read */
static long read_playlist(
	char const *name,
	char maps[MAXIMUM_ENTRIES][DEDICATED_MAP_SIZE],
	char variants[MAXIMUM_ENTRIES][DEDICATED_VARIANT_SIZE])
{
	static char text[4 * SERVER_PLAYLIST_TEXT_SIZE];
	static struct server_playlist playlist;
	char path[256];
	char problem[SERVER_CONFIG_ERROR_SIZE];
	FILE *file;
	char *cursor;
	size_t length;
	long count;

	snprintf(path, sizeof(path), "d:\\%s", name);
	for (cursor = path; *cursor; cursor++)
	{
		if (*cursor == '/')
			*cursor = '\\';
	}
	file = fopen(path, "r");

	if (!file)
	{
		error(_error_silent, "dedicated: cannot read the playlist %s (a path in the data folder, such as "
			"playlists/free_for_all.txt)", name);
		return -1;
	}
	length = fread(text, 1, sizeof(text), file);
	fclose(file);
	/* (as the server has always read it: each line's first two words, a map
	in quotes if its name has a space, "skedar v2@ce": server_config.c) */
	server_playlist_parse(text, length, 0, &playlist, problem, sizeof(problem));
	for (count = 0; count < playlist.count && count < MAXIMUM_ENTRIES; count++)
	{
		level_path(playlist.entries[count].map, maps[count]);
		snprintf(variants[count], DEDICATED_VARIANT_SIZE, "%s", playlist.entries[count].game_type);
	}
	error(_error_silent, "dedicated: %ld playlist entries from %s", count, path);
	return count;
}

/* whether a game type (by its playlist name) is played in teams */
static boolean variant_has_teams(
	char const *name)
{
	struct game_variant variant;
	struct game_variant_options options;
	char problem[160];

	if (!server_gametype_resolve(name, &variant, &options, problem, sizeof(problem)))
		return FALSE;
	return variant.universal_variant.teams ? TRUE : FALSE;
}

static void read_teams(
	void)
{
	long entry;

	for (entry = 0; entry < dedicated.entry_count; entry++)
		dedicated.teams[entry] = variant_has_teams(dedicated.variants[entry]);
}

/* the playlist from a path: TRUE if it has entries */
static boolean load_playlist(
	char const *name)
{
	long count = read_playlist(name, dedicated.maps, dedicated.variants);

	dedicated.entry_count = count > 0 ? count : 0;
	dedicated.entry = 0;
	snprintf(dedicated.playlist, sizeof(dedicated.playlist), "%s", name);
	read_teams();
	network_game_server_mcc_playlist_changed();
	return dedicated.entry_count > 0;
}

/* a whole number setting: the environment's, else the settings file's, else
its default */
static long setting_number(
	char const *environment,
	struct server_settings const *settings,
	short setting,
	long default_value)
{
	char const *value = getenv(environment);

	if (value && value[0])
		return atol(value);
	if (settings->set[setting])
		return settings->values[setting];
	return default_value;
}

/* a yes or no setting: the environment's (true, 1, yes or on; anything
else no), else the settings file's, else the default */
static boolean setting_flag(
	char const *environment,
	struct server_settings const *settings,
	short setting,
	boolean default_value)
{
	char const *value = getenv(environment);

	if (value && value[0])
		return !_stricmp(value, "true") || !strcmp(value, "1") || !_stricmp(value, "yes") || !_stricmp(value, "on");
	if (settings->set[setting])
		return settings->values[setting] ? TRUE : FALSE;
	return default_value;
}

#ifdef HALO_SERVER
void dedicated_server_combat_settings(
	struct server_settings const *settings)
{
	static struct server_settings none;
	struct combat_log_settings combat;
	struct
	{
		short setting;
		int *value;
	} const numbers[] = {
		{ SERVER_SETTING_FLAG_FIRE_RATE, &combat.fire_rate_percent },
		{ SERVER_SETTING_FLAG_DAMAGE, &combat.damage_percent },
		{ SERVER_SETTING_FLAG_DISTANCE, &combat.distance_percent },
		{ SERVER_SETTING_FLAG_FAST_KILLS, &combat.fast_kill_percent },
		{ SERVER_SETTING_FLAG_FAST_KILLS_COUNT, &combat.fast_kill_count },
		{ SERVER_SETTING_FLAG_FAST_KILLS_MINUTES, &combat.fast_kill_minutes },
		{ SERVER_SETTING_FLAG_AIM_SNAP, &combat.aim_snap_degrees },
		{ SERVER_SETTING_FLAG_FIRE_RATE_ACTION, &combat.actions[_combat_log_rule_fire_rate] },
		{ SERVER_SETTING_FLAG_DAMAGE_ACTION, &combat.actions[_combat_log_rule_damage] },
		{ SERVER_SETTING_FLAG_NO_SHOTS_ACTION, &combat.actions[_combat_log_rule_no_shots] },
		{ SERVER_SETTING_FLAG_DISTANCE_ACTION, &combat.actions[_combat_log_rule_distance] },
		{ SERVER_SETTING_FLAG_FAST_KILLS_ACTION, &combat.actions[_combat_log_rule_fast_kills] },
		{ SERVER_SETTING_FLAG_AIM_SNAP_ACTION, &combat.actions[_combat_log_rule_aim_snap] },
		{ SERVER_SETTING_FLAG_HEADSHOT_SHARE, &combat.headshot_share_percent },
		{ SERVER_SETTING_FLAG_HEADSHOT_SHARE_HITS, &combat.headshot_share_hits },
		{ SERVER_SETTING_FLAG_REFUSED_SHARE, &combat.refused_share_percent },
		{ SERVER_SETTING_FLAG_NO_SIGHT, &combat.no_sight_distance },
		{ SERVER_SETTING_FLAG_KILLS_PER_MINUTE, &combat.kills_per_minute },
		{ SERVER_SETTING_FLAG_HEADSHOT_SHARE_ACTION, &combat.actions[_combat_log_rule_headshot_share] },
		{ SERVER_SETTING_FLAG_REFUSED_SHARE_ACTION, &combat.actions[_combat_log_rule_refused_share] },
		{ SERVER_SETTING_FLAG_NO_SIGHT_ACTION, &combat.actions[_combat_log_rule_no_sight] },
		{ SERVER_SETTING_FLAG_KILLS_PER_MINUTE_ACTION, &combat.actions[_combat_log_rule_kills_per_minute] },
		{ SERVER_SETTING_FLAG_BAN_MINUTES, &combat.ban_minutes },
	};
	long days;
	long index;

	if (!settings)
		settings = &none;
	/* (each the environment's, else the settings file's, else its default:
	combat_log_default_settings', the log and the flags on, every action
	none) */
	combat_log_default_settings(&combat);
	combat.enabled = setting_flag("HALO_DEDICATED_COMBAT_LOG", settings, SERVER_SETTING_COMBAT_LOG, TRUE);
	combat.flags = setting_flag("HALO_DEDICATED_COMBAT_FLAGS", settings, SERVER_SETTING_COMBAT_FLAGS, TRUE);
	combat.no_shots = setting_flag("HALO_DEDICATED_FLAG_NO_SHOTS", settings, SERVER_SETTING_FLAG_NO_SHOTS, TRUE);
	for (index = 0; index < (long)NUMBEROF(numbers); index++)
	{
		struct server_setting const *row = &server_settings_table[numbers[index].setting];
		long value = setting_number(row->environment, settings, numbers[index].setting, *numbers[index].value);

		*numbers[index].value = (int)PIN(value, row->minimum, row->maximum);
	}
	days = setting_number("HALO_DEDICATED_COMBAT_LOG_DAYS", settings, SERVER_SETTING_COMBAT_LOG_DAYS, 90);
	server_combat_configure(&combat, (int)PIN(days, 0, 3650));
	/* (the host's stricter checks of hit reports: each off unless set) */
	{
		struct network_damage_checks checks;
		struct
		{
			short setting;
			int *value;
		} const hit_numbers[] = {
			{ SERVER_SETTING_HIT_REPORT_RATE_PERCENT, &checks.rate_percent },
			{ SERVER_SETTING_HIT_REPORT_BURST_MS, &checks.burst_milliseconds },
			{ SERVER_SETTING_HIT_AIM_CONE, &checks.aim_degrees },
		};

		network_damage_checks_default(&checks);
		checks.region = setting_flag("HALO_DEDICATED_HIT_REGION_CHECK", settings, SERVER_SETTING_HIT_REGION_CHECK,
			FALSE);
		checks.shots = setting_flag("HALO_DEDICATED_HIT_SHOT_CHECK", settings, SERVER_SETTING_HIT_SHOT_CHECK, FALSE);
		checks.explosions = setting_flag("HALO_DEDICATED_HIT_EXPLOSION_CHECK", settings,
			SERVER_SETTING_HIT_EXPLOSION_CHECK, FALSE);
		checks.melee = setting_flag("HALO_DEDICATED_HIT_MELEE_CHECK", settings, SERVER_SETTING_HIT_MELEE_CHECK, FALSE);
		for (index = 0; index < (long)NUMBEROF(hit_numbers); index++)
		{
			struct server_setting const *row = &server_settings_table[hit_numbers[index].setting];
			long value = setting_number(row->environment, settings, hit_numbers[index].setting,
				*hit_numbers[index].value);

			*hit_numbers[index].value = (int)PIN(value, row->minimum, row->maximum);
		}
		network_damage_set_checks(&checks);
	}
}
#endif

static void initialize(
	void)
{
	char const *playlist = getenv("HALO_DEDICATED");
	char const *name = getenv("HALO_DEDICATED_NAME");
	char const *public_game = getenv("HALO_DEDICATED_PUBLIC");
	char const *name_filter = getenv("HALO_DEDICATED_NAME_FILTER");
	static struct server_settings settings;
	long index;

	dedicated.initialized = TRUE;
	dedicated.start_time = system_milliseconds();
	if (!playlist || !playlist[0])
		return;
	server_admin_first_start();
	/* (a settings file that cannot be read is left out, and logged: the
	server starts as it would without one) */
	if (!server_admin_read_settings(&settings))
		csmemset(&settings, 0, sizeof(settings));
	/* the playlist sv_playlist_use chose, while HALO_DEDICATED is what it was
	then; else HALO_DEDICATED's */
	if (settings.set[SERVER_SETTING_PLAYLIST] && !strcmp(settings.playlist_environment, playlist))
	{
		if (load_playlist(settings.playlist))
		{
			error(_error_silent, "dedicated: playing %s, which sv_playlist_use chose (HALO_DEDICATED is %s)",
				settings.playlist, playlist);
		}
		else
		{
			error(_error_silent, "dedicated: %s, which sv_playlist_use chose, has no games: playing HALO_DEDICATED's %s",
				settings.playlist, playlist);
			load_playlist(playlist);
		}
	}
	else
	{
		if (settings.set[SERVER_SETTING_PLAYLIST])
		{
			error(_error_silent, "dedicated: HALO_DEDICATED has changed since sv_playlist_use chose %s: playing %s",
				settings.playlist, playlist);
		}
		load_playlist(playlist);
	}
	dedicated.minimum_players = setting_number("HALO_DEDICATED_MINIMUM_PLAYERS", &settings,
		SERVER_SETTING_MINIMUM_PLAYERS, 1);
	/* (each 1 to 128, as sv_maxplayers takes: the game keeps them in a
	byte, where 256 was 0 and 300 was 44) */
	if (dedicated.minimum_players < 1)
		dedicated.minimum_players = 1;
	if (dedicated.minimum_players > HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		dedicated.minimum_players = HALO_PORT_MAXIMUM_NETWORK_PLAYERS;
	/* (16 unless set: retail's system link and Halo PC's most) */
	dedicated.maximum_players = setting_number("HALO_DEDICATED_MAXIMUM_PLAYERS", &settings,
		SERVER_SETTING_MAXIMUM_PLAYERS, 16);
	if (dedicated.maximum_players > HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		dedicated.maximum_players = HALO_PORT_MAXIMUM_NETWORK_PLAYERS;
	if (dedicated.maximum_players < dedicated.minimum_players)
		dedicated.maximum_players = dedicated.minimum_players;
	/* (a test's server - a playlist's level loads timed with no client -
	starts each game with nobody in it, which then ends as an empty game
	does. Its clock runs only with a player in the game: give it a bot,
	HALO_MPBOTS_COUNT=1 HALO_MPBOTS_DEDICATED=true. Off unless 1) */
	{
		char const *empty_games = getenv("HALO_DEDICATED_TEST_EMPTY_GAMES");

		dedicated.test_empty_games = empty_games && !strcmp(empty_games, "1");
		if (dedicated.test_empty_games)
		{
			dedicated.minimum_players = 0;
			error(_error_silent, "dedicated: a test's server: its games start with nobody in them");
		}
	}
	/* (a game nobody scores in ends: 5 minutes unless set) */
	dedicated.idle_limit = setting_number("HALO_DEDICATED_IDLE_LIMIT", &settings, SERVER_SETTING_IDLE_LIMIT, 5);
	if (dedicated.idle_limit < 0)
		dedicated.idle_limit = 0;
	dedicated.voted_entry = NONE;
	dedicated.postgame_seconds = setting_number("HALO_DEDICATED_POSTGAME_SECONDS", &settings,
		SERVER_SETTING_POSTGAME_SECONDS, DEFAULT_POSTGAME_SECONDS);
	if (dedicated.postgame_seconds < 0)
		dedicated.postgame_seconds = 0;
	if (dedicated.postgame_seconds > SERVER_SETTINGS_MAXIMUM_POSTGAME_SECONDS)
		dedicated.postgame_seconds = SERVER_SETTINGS_MAXIMUM_POSTGAME_SECONDS;
	/* (off unless true, 1, yes or on) */
	{
		char const *skip_lobby = getenv("HALO_DEDICATED_SKIP_LOBBY");

		if (skip_lobby && skip_lobby[0])
		{
			dedicated.skip_lobby = !_stricmp(skip_lobby, "true") || !strcmp(skip_lobby, "1") ||
				!_stricmp(skip_lobby, "yes") || !_stricmp(skip_lobby, "on");
		}
		else
			dedicated.skip_lobby = settings.set[SERVER_SETTING_SKIP_LOBBY] && settings.values[SERVER_SETTING_SKIP_LOBBY];
	}
	{
		char const *shuffle = getenv("HALO_DEDICATED_PLAYLIST_SHUFFLE");

		if (shuffle && shuffle[0])
		{
			dedicated.playlist_shuffle = !_stricmp(shuffle, "true") || !strcmp(shuffle, "1") ||
				!_stricmp(shuffle, "yes") || !_stricmp(shuffle, "on");
		}
		else
		{
			dedicated.playlist_shuffle = settings.set[SERVER_SETTING_PLAYLIST_SHUFFLE] &&
				settings.values[SERVER_SETTING_PLAYLIST_SHUFFLE];
		}
		if (dedicated.playlist_shuffle)
			error(_error_silent, "dedicated: the playlist is shuffled each time it starts over");
	}
	if (dedicated.postgame_seconds != DEFAULT_POSTGAME_SECONDS || dedicated.skip_lobby)
	{
		error(_error_silent, "dedicated: the carnage report shows %ld seconds%s", dedicated.postgame_seconds,
			dedicated.skip_lobby ? "; then the next game starts at once when enough players stayed" : "");
	}
	if ((!name || !name[0]) && settings.set[SERVER_SETTING_NAME])
		name = settings.name;
	if (!name || !name[0])
		name = "Dedicated";
	for (index = 0; index < 15 && name[index]; index++)
		dedicated.name[index] = (wchar_t)(unsigned char)name[index];
	dedicated.name[index] = 0;
	/* (public unless false, 0, no or off) */
	dedicated.public_game = !public_game || !public_game[0] ||
		!(!_stricmp(public_game, "false") || !strcmp(public_game, "0") || !_stricmp(public_game, "no") ||
			!_stricmp(public_game, "off"));
	if ((!public_game || !public_game[0]) && settings.set[SERVER_SETTING_PUBLIC])
		dedicated.public_game = settings.values[SERVER_SETTING_PUBLIC] ? TRUE : FALSE;
	error(_error_silent, "dedicated: %s game (HALO_DEDICATED_PUBLIC)", dedicated.public_game ? "a public" :
		"not a public");
	/* (off unless true, 1, yes or on) */
	if (name_filter && name_filter[0])
	{
		dedicated.name_filter = !_stricmp(name_filter, "true") || !strcmp(name_filter, "1") ||
			!_stricmp(name_filter, "yes") || !_stricmp(name_filter, "on");
	}
	else
		dedicated.name_filter = settings.set[SERVER_SETTING_NAME_FILTER] && settings.values[SERVER_SETTING_NAME_FILTER];
#ifdef HALO_GAME_BROWSER
	/* text chat: on, and filtered, unless set */
	{
		char const *chat_filter = getenv("HALO_DEDICATED_CHAT_FILTER");
		long mode = setting_number("HALO_DEDICATED_CHAT", &settings, SERVER_SETTING_CHAT, 2);
		boolean filter = settings.set[SERVER_SETTING_CHAT_FILTER] ? settings.values[SERVER_SETTING_CHAT_FILTER] != 0 :
			TRUE;

		if (chat_filter && chat_filter[0])
		{
			filter = !(!_stricmp(chat_filter, "false") || !strcmp(chat_filter, "0") || !_stricmp(chat_filter, "no") ||
				!_stricmp(chat_filter, "off"));
		}
		char const *chat_legacy = getenv("HALO_DEDICATED_CHAT_LEGACY");
		boolean legacy = settings.set[SERVER_SETTING_CHAT_LEGACY] ? settings.values[SERVER_SETTING_CHAT_LEGACY] != 0 :
			TRUE;

		if (chat_legacy && chat_legacy[0])
		{
			legacy = !(!_stricmp(chat_legacy, "false") || !strcmp(chat_legacy, "0") || !_stricmp(chat_legacy, "no") ||
				!_stricmp(chat_legacy, "off"));
		}
		chat_host_set((int)(mode < 0 || mode > 2 ? 2 : mode), filter);
		chat_host_set_legacy(legacy);
		error(_error_silent, "dedicated: text chat %s%s%s", mode == 0 ? "off" : mode == 1 ? "team only" : "on",
			filter ? ", blocked words filtered" : "", legacy ? "" : ", OpenCE players left out");
	}
	/* a player's chat paused after the rate limit trips: 5 seconds unless
	set; and the welcome, none unless set */
	{
		char const *welcome = getenv("HALO_DEDICATED_WELCOME");
		long cooldown = setting_number("HALO_DEDICATED_CHAT_COOLDOWN", &settings, SERVER_SETTING_CHAT_COOLDOWN,
			DEFAULT_CHAT_COOLDOWN_SECONDS);

		if (cooldown < 0)
			cooldown = 0;
		if (cooldown > SERVER_SETTINGS_MAXIMUM_CHAT_COOLDOWN)
			cooldown = SERVER_SETTINGS_MAXIMUM_CHAT_COOLDOWN;
		chat_host_set_cooldown((int)cooldown);
		/* (pauses that grow with repeat spam: off unless set) */
		chat_host_set_cooldown_grows(setting_flag("HALO_DEDICATED_CHAT_COOLDOWN_GROWS", &settings,
			SERVER_SETTING_CHAT_COOLDOWN_GROWS, FALSE));
		if ((!welcome || !welcome[0]) && settings.set[SERVER_SETTING_WELCOME])
			welcome = settings.welcome;
		/* (a donated server's welcome is its network's line alone:
		server_matchmaking.c) */
		if (server_matchmaking_donated())
		{
			if (welcome && welcome[0])
				error(_error_silent, "dedicated: a donated server's welcome is its network's: HALO_DEDICATED_WELCOME "
					"and the welcome setting are left out");
		}
		else
		{
			chat_host_set_welcome(welcome);
			if (welcome && welcome[0])
				error(_error_silent, "dedicated: a welcome message for each Chupathingy player");
		}
	}
	/* the line each OpenCE player gets that this is a Chupathingy server: off
	unless set, its text the built-in one unless set */
	{
		char const *text = getenv("HALO_DEDICATED_OPENCE_WELCOME_TEXT");
		boolean on = setting_flag("HALO_DEDICATED_OPENCE_WELCOME", &settings, SERVER_SETTING_OPENCE_WELCOME, FALSE);

		if ((!text || !text[0]) && settings.set[SERVER_SETTING_OPENCE_WELCOME_TEXT])
			text = settings.opence_welcome_text;
		chat_host_set_opence_welcome(on, text);
		if (text && text[0] && strcmp(text, chat_host_opence_welcome_text()))
			error(_error_silent, "dedicated: HALO_DEDICATED_OPENCE_WELCOME_TEXT is not 1 to 63 characters of printable "
				"ASCII without |: the built-in line");
		if (on)
			error(_error_silent, "dedicated: OpenCE players told this is a Chupathingy server: %s",
				chat_host_opence_welcome_text());
	}
	/* the welcome to every player (Custom Edition's and OpenCE's too): off
	unless set */
	{
		boolean everyone = setting_flag("HALO_DEDICATED_WELCOME_EVERYONE", &settings, SERVER_SETTING_WELCOME_EVERYONE,
			FALSE);

		chat_host_set_welcome_everyone(everyone);
		if (everyone)
			error(_error_silent, "dedicated: the welcome reaches every player");
	}
	/* the announcer's multi-kills and sprees in the chat: off unless set */
	{
		boolean announcer = setting_flag("HALO_DEDICATED_CHAT_ANNOUNCER", &settings, SERVER_SETTING_CHAT_ANNOUNCER,
			FALSE);

		chat_host_set_announcer(announcer);
		if (announcer)
			error(_error_silent, "dedicated: the chat repeats the announcer's multi-kills and sprees");
	}
#endif
	/* the Enhanced shield look: the Classic look for everyone unless set */
	{
		boolean allowed = setting_flag("HALO_DEDICATED_ALLOW_SHIELD_LOOK", &settings, SERVER_SETTING_ALLOW_SHIELD_LOOK,
			FALSE);

		network_distributed_set_shield_look_allowed(allowed);
		if (allowed)
			error(_error_silent, "dedicated: players may draw the Enhanced shield look");
	}
	/* the kill feed: each player's own choice unless set off */
	{
		boolean allowed = setting_flag("HALO_DEDICATED_KILL_FEED", &settings, SERVER_SETTING_KILL_FEED, TRUE);

		network_distributed_set_kill_feed_allowed(allowed);
		if (!allowed)
			error(_error_silent, "dedicated: the kill feed is off for every player");
	}
	/* players changing teams during a game: off (the Xbox's) unless set;
	the environment's as a word or a number */
	{
		char const *value = getenv("HALO_DEDICATED_TEAM_CHANGE");
		long policy = settings.set[SERVER_SETTING_TEAM_CHANGE] ? settings.values[SERVER_SETTING_TEAM_CHANGE] : 0;
		long margin = setting_number("HALO_DEDICATED_TEAM_CHANGE_MARGIN", &settings, SERVER_SETTING_TEAM_CHANGE_MARGIN,
			1);

		if (value && value[0])
		{
			policy = !_stricmp(value, "balanced") || !strcmp(value, "1") ? 1 : !_stricmp(value, "allow") ||
				!strcmp(value, "2") ? 2 : 0;
			if (_stricmp(value, "off") && _stricmp(value, "balanced") && _stricmp(value, "allow") &&
				strcmp(value, "0") && strcmp(value, "1") && strcmp(value, "2"))
			{
				error(_error_silent, "dedicated: HALO_DEDICATED_TEAM_CHANGE \"%s\" is not allow, balanced or off: "
					"off", value);
			}
		}
		if (policy < 0 || policy > 2)
			policy = 0;
		if (margin < 0)
			margin = 0;
		if (margin > SERVER_SETTINGS_MAXIMUM_TEAM_CHANGE_MARGIN)
			margin = SERVER_SETTINGS_MAXIMUM_TEAM_CHANGE_MARGIN;
		team_change_host_set((int)policy, (int)margin);
		error(_error_silent, "dedicated: team changes during a game %s", policy == 0 ? "off" : policy == 2 ? "allowed" :
			"while the teams stay balanced");
	}
	/* the host's rules for its players' extras: off (the Xbox's game)
	unless true, 1, yes or on */
	{
		char const *names = getenv("HALO_DEDICATED_ALLOW_PLAYER_NAMES");
		boolean allowed;

		if (names && names[0])
		{
			allowed = !_stricmp(names, "true") || !strcmp(names, "1") || !_stricmp(names, "yes") ||
				!_stricmp(names, "on");
		}
		else
			allowed = settings.set[SERVER_SETTING_ALLOW_PLAYER_NAMES] && settings.values[SERVER_SETTING_ALLOW_PLAYER_NAMES];
		host_rules_set_player_names(allowed);
		if (allowed)
			error(_error_silent, "dedicated: players may show names above heads");
	}
	{
		char const *camera = getenv("HALO_DEDICATED_ALLOW_FOLLOW_CAMERA");
		boolean allowed;

		if (camera && camera[0])
		{
			allowed = !_stricmp(camera, "true") || !strcmp(camera, "1") || !_stricmp(camera, "yes") ||
				!_stricmp(camera, "on");
		}
		else
		{
			allowed = settings.set[SERVER_SETTING_ALLOW_FOLLOW_CAMERA] &&
				settings.values[SERVER_SETTING_ALLOW_FOLLOW_CAMERA];
		}
		host_rules_set_follow_camera(allowed);
		if (allowed)
			error(_error_silent, "dedicated: players may watch a follow camera while they wait to respawn");
	}
	/* a party kept on one team: off (the Xbox's teams) unless true, 1, yes
	or on */
	{
		char const *keep = getenv("HALO_DEDICATED_KEEP_PARTIES_TOGETHER");
		boolean on;

		if (keep && keep[0])
			on = !_stricmp(keep, "true") || !strcmp(keep, "1") || !_stricmp(keep, "yes") || !_stricmp(keep, "on");
		else
		{
			on = settings.set[SERVER_SETTING_KEEP_PARTIES_TOGETHER] &&
				settings.values[SERVER_SETTING_KEEP_PARTIES_TOGETHER];
		}
		party_teams_host_set(on);
		if (on)
			error(_error_silent, "dedicated: a party's players go to one team where the teams stay even");
	}
	/* late joiners waiting for the next game, and the shared ban lists: off
	unless true, 1, yes or on */
	{
		char const *wait = getenv("HALO_DEDICATED_LATE_JOIN_HOLD");
		boolean on;

		if (wait && wait[0])
			on = !_stricmp(wait, "true") || !strcmp(wait, "1") || !_stricmp(wait, "yes") || !_stricmp(wait, "on");
		else
			on = settings.set[SERVER_SETTING_LATE_JOIN_HOLD] && settings.values[SERVER_SETTING_LATE_JOIN_HOLD];
		host_rules_set_late_join_hold(on);
		if (on)
			error(_error_silent, "dedicated: players who join a game in progress wait for the next game");
	}
	/* shots fired while turned in mid-air (the 180 glitch): the Xbox's
	unless true, 1, yes or on */
	{
		char const *fix = getenv("HALO_DEDICATED_AIR_TURN_AIM");
		boolean on;

		if (fix && fix[0])
			on = !_stricmp(fix, "true") || !strcmp(fix, "1") || !_stricmp(fix, "yes") || !_stricmp(fix, "on");
		else
			on = settings.set[SERVER_SETTING_AIR_TURN_AIM] && settings.values[SERVER_SETTING_AIR_TURN_AIM];
		host_rules_set_air_turn_aim(on);
		if (on)
			error(_error_silent, "dedicated: shots fired while turned in mid-air go where the player aims");
	}
	/* OpenCE's optional rules (source/networking/opence_wire.h): a
	dedicated server hosts them, by its game types' enemy_vehicle_entry or,
	with enemy_vehicle_entry_override_gametype, by enemy_vehicle_entry alone
	(both off unless set). Like every host of ours it advertises OpenCE's
	flag 0x08; while a round needs the rule it also advertises 45 and
	refuses machines that do not play it; otherwise it admits as ever */
	{
		boolean override = setting_flag("HALO_DEDICATED_ENEMY_VEHICLE_ENTRY_OVERRIDE_GAMETYPE", &settings,
			SERVER_SETTING_ENEMY_VEHICLE_ENTRY_OVERRIDE_GAMETYPE, FALSE);
		boolean value = setting_flag("HALO_DEDICATED_ENEMY_VEHICLE_ENTRY", &settings,
			SERVER_SETTING_ENEMY_VEHICLE_ENTRY, FALSE);

		opence_wire_host_configure(1, override, value);
		if (override)
			error(_error_silent, "dedicated: OpenCE's enemy vehicle entry %s on every map (the game types' rule "
				"overridden)", value ? "on" : "off");
	}
	/* OpenSauce's multiplayer maps (maps_os) hosted online: off unless true,
	1, yes or on. A game on one is played only by Chupathingy players whose
	file is the server's; the others are dropped from it with a line */
	{
		char const *hosted = getenv("HALO_DEDICATED_OPENSAUCE_MAPS");
		boolean on;

		if (hosted && hosted[0])
			on = !_stricmp(hosted, "true") || !strcmp(hosted, "1") || !_stricmp(hosted, "yes") ||
				!_stricmp(hosted, "on");
		else
			on = settings.set[SERVER_SETTING_OPENSAUCE_MAPS] && settings.values[SERVER_SETTING_OPENSAUCE_MAPS];
		opensauce_maps_set_online_hosting(on);
		if (on)
			error(_error_silent, "dedicated: OpenSauce multiplayer maps hosted, for Chupathingy players with the "
				"server's file of the map");
	}
#ifdef HALO_SERVER
	{
		char const *share = getenv("HALO_DEDICATED_BAN_SHARE");
		boolean on;

		if (share && share[0])
			on = !_stricmp(share, "true") || !strcmp(share, "1") || !_stricmp(share, "yes") || !_stricmp(share, "on");
		else
			on = settings.set[SERVER_SETTING_BAN_SHARE] && settings.values[SERVER_SETTING_BAN_SHARE];
		server_bans_set_sharing(on);
	}
	/* Delta players only: off unless set */
	server_delta_only_set(setting_flag("HALO_DEDICATED_DELTA_ONLY", &settings, SERVER_SETTING_DELTA_ONLY, FALSE));

	/* the bans file several servers share (a folder or a file; none unless
	set): read after bans.txt at every join, written by sv_ban_shared */
	server_shared_bans_set(getenv("HALO_DEDICATED_SHARED_BANS"));

	/* each join kept (join_history.txt): off unless set; its lines 90 days
	unless set */
	server_identity_set_join_history(
		setting_flag("HALO_DEDICATED_JOIN_HISTORY", &settings, SERVER_SETTING_JOIN_HISTORY, FALSE),
		setting_number("HALO_DEDICATED_JOIN_HISTORY_DAYS", &settings, SERVER_SETTING_JOIN_HISTORY_DAYS,
			SERVER_JOINS_DEFAULT_DAYS));
#endif
#ifdef HALO_PORT_VOICE
	/* voice chat: off unless set (relaying costs the server's upload); once
	on, relayed by team and by proximity, to parties and in the lobby unless
	set; everyone only when set */
	{
		struct voice_host_rules rules;

		rules.on = setting_flag("HALO_DEDICATED_VOICE", &settings, SERVER_SETTING_VOICE, FALSE);
		rules.team = setting_flag("HALO_DEDICATED_VOICE_TEAM", &settings, SERVER_SETTING_VOICE_TEAM, TRUE);
		rules.proximity = setting_flag("HALO_DEDICATED_VOICE_PROXIMITY", &settings, SERVER_SETTING_VOICE_PROXIMITY, TRUE);
		rules.everyone = setting_flag("HALO_DEDICATED_VOICE_EVERYONE", &settings, SERVER_SETTING_VOICE_EVERYONE, FALSE);
		rules.party = setting_flag("HALO_DEDICATED_VOICE_PARTY", &settings, SERVER_SETTING_VOICE_PARTY, TRUE);
		rules.lobby = setting_flag("HALO_DEDICATED_VOICE_LOBBY", &settings, SERVER_SETTING_VOICE_LOBBY, TRUE);
		rules.range = setting_number("HALO_DEDICATED_VOICE_RANGE", &settings, SERVER_SETTING_VOICE_RANGE, 15);
		rules.kbps = setting_number("HALO_DEDICATED_VOICE_KBPS", &settings, SERVER_SETTING_VOICE_KBPS, 24);
		voice_game_host_set(&rules);
		voice_game_host_get(&rules);
		error(_error_silent, "dedicated: voice chat %s", rules.on ? "relayed" : "off");
	}
#endif
	/* the machines of one internet address a game takes: 8 unless set */
	{
		long maximum = setting_number("HALO_DEDICATED_MAX_MACHINES_PER_ADDRESS", &settings,
			SERVER_SETTING_MAX_MACHINES_PER_ADDRESS, SERVER_SETTINGS_DEFAULT_MACHINES_PER_ADDRESS);

		if (maximum < 0)
			maximum = 0;
		if (maximum > SERVER_SETTINGS_MAXIMUM_MACHINES_PER_ADDRESS)
			maximum = SERVER_SETTINGS_MAXIMUM_MACHINES_PER_ADDRESS;
		network_distributed_set_address_limit(maximum);
		if (maximum)
			error(_error_silent, "dedicated: at most %ld machines from one internet address", maximum);
		else
			error(_error_silent, "dedicated: no limit on the machines from one internet address");
	}
#ifdef HALO_SERVER
	/* the combat log and its flags (server_combat.h): the log and the flags
	on unless set off, every action none unless set */
	dedicated_server_combat_settings(&settings);
	{
		struct combat_log_settings const *combat = combat_log_settings_get();

		if (!combat->enabled)
			error(_error_silent, "dedicated: no combat log (combat_log is off)");
		else
		{
			long rule;
			int acting = 0;

			for (rule = 0; rule < NUMBER_OF_COMBAT_LOG_RULES; rule++)
				acting += combat->actions[rule] != _combat_log_action_none;
			error(_error_silent, "dedicated: combat log on (logs/combat.log, kept %d days), flags %s%s",
				server_combat_keep_days(), combat->flags ? "on" : "off",
				combat->flags && acting ? ", some act (kick or ban)" : combat->flags ? ", logged only" : "");
		}
	}
#endif
	/* the reserved names (server_commands.c): on unless set off */
	server_commands_set_reserved_names(setting_flag("HALO_DEDICATED_RESERVED_NAMES", &settings,
		SERVER_SETTING_RESERVED_NAMES, TRUE));
	if (!server_commands_reserved_names())
		error(_error_silent, "dedicated: names that pass for the server's are let in (reserved_names is off)");
	/* the betrayal, team damage and AFK limits (server_conduct.h): off unless set */
	{
		long betrayals = setting_number("HALO_DEDICATED_BETRAYAL_KICK", &settings, SERVER_SETTING_BETRAYAL_KICK, 0);
		long minutes = setting_number("HALO_DEDICATED_AFK_KICK_MINUTES", &settings, SERVER_SETTING_AFK_KICK_MINUTES, 0);
		long team_hits = setting_number("HALO_DEDICATED_TEAM_DAMAGE_KICK", &settings, SERVER_SETTING_TEAM_DAMAGE_KICK, 0);

		server_conduct_set_betrayal_limit((int)PIN(betrayals, 0, SERVER_SETTINGS_MAXIMUM_BETRAYAL_KICK));
		server_conduct_set_afk_minutes((int)PIN(minutes, 0, SERVER_SETTINGS_MAXIMUM_AFK_KICK_MINUTES));
		server_conduct_set_team_damage_limit((int)PIN(team_hits, 0, SERVER_SETTINGS_MAXIMUM_TEAM_DAMAGE_KICK));
		if (server_conduct_betrayal_limit())
			error(_error_silent, "dedicated: a player is kicked after %d betrayals in a game", server_conduct_betrayal_limit());
		if (server_conduct_team_damage_limit())
		{
			error(_error_silent, "dedicated: a player is kicked after %d hits on teammates in a game",
				server_conduct_team_damage_limit());
		}
		if (server_conduct_afk_minutes())
		{
			error(_error_silent, "dedicated: a player is kicked after %d minutes without input in a game",
				server_conduct_afk_minutes());
		}
	}
#ifdef HALO_SERVER
	/* the chat votes (server_votes.h): each kind off unless set */
	{
		int kinds = 0;

		if (setting_flag("HALO_DEDICATED_VOTE_KICK", &settings, SERVER_SETTING_VOTE_KICK, FALSE))
			kinds |= SERVER_VOTES_KICK;
		if (setting_flag("HALO_DEDICATED_VOTE_SHUFFLE", &settings, SERVER_SETTING_VOTE_SHUFFLE, FALSE))
			kinds |= SERVER_VOTES_SHUFFLE;
		if (setting_flag("HALO_DEDICATED_VOTE_END_GAME", &settings, SERVER_SETTING_VOTE_END_GAME, FALSE))
			kinds |= SERVER_VOTES_END_GAME;
		server_votes_set_kinds(kinds);
		server_votes_set_seconds((int)setting_number("HALO_DEDICATED_VOTE_SECONDS", &settings,
			SERVER_SETTING_VOTE_SECONDS, server_votes_seconds()));
		server_votes_set_percent((int)setting_number("HALO_DEDICATED_VOTE_PERCENT", &settings,
			SERVER_SETTING_VOTE_PERCENT, server_votes_percent()));
		server_votes_set_minimum_players((int)setting_number("HALO_DEDICATED_VOTE_MINIMUM_PLAYERS", &settings,
			SERVER_SETTING_VOTE_MINIMUM_PLAYERS, server_votes_minimum_players()));
		server_votes_set_cooldown((int)setting_number("HALO_DEDICATED_VOTE_COOLDOWN", &settings,
			SERVER_SETTING_VOTE_COOLDOWN, server_votes_cooldown()));
		server_votes_set_kick_ban_minutes((int)setting_number("HALO_DEDICATED_VOTE_KICK_BAN_MINUTES", &settings,
			SERVER_SETTING_VOTE_KICK_BAN_MINUTES, server_votes_kick_ban_minutes()));
		/* (the vote on the next game: off unless set, as the Xbox's host
		picked) */
		server_votes_set_ballot(setting_flag("HALO_DEDICATED_MAP_VOTE", &settings, SERVER_SETTING_MAP_VOTE, FALSE));
		server_votes_set_ballot_choices((int)setting_number("HALO_DEDICATED_MAP_VOTE_CHOICES", &settings,
			SERVER_SETTING_MAP_VOTE_CHOICES, server_votes_ballot_choices()));
		server_votes_set_ballot_seconds((int)setting_number("HALO_DEDICATED_MAP_VOTE_SECONDS", &settings,
			SERVER_SETTING_MAP_VOTE_SECONDS, server_votes_ballot_seconds()));
		server_votes_set_ballot_revotes((int)setting_number("HALO_DEDICATED_MAP_VOTE_REVOTES", &settings,
			SERVER_SETTING_MAP_VOTE_REVOTES, server_votes_ballot_revotes()));
		if (server_votes_ballot())
		{
			error(_error_silent, "dedicated: players vote on the next game: %d choices, %d seconds, %d revotes",
				server_votes_ballot_choices(), server_votes_ballot_seconds(), server_votes_ballot_revotes());
		}
		if (kinds)
		{
			error(_error_silent, "dedicated: chat votes on:%s%s%s, %d seconds, %d%% passes", (kinds & SERVER_VOTES_KICK) ?
				" kick" : "", (kinds & SERVER_VOTES_SHUFFLE) ? " shuffle" : "", (kinds & SERVER_VOTES_END_GAME) ?
				" end game" : "", server_votes_seconds(), server_votes_percent());
		}
	}
#endif
	/* Chupathingy maps' blacklist, before the first map is chosen: a map on
	it is skipped (server_map_playable). The one kept from the last run is
	read back at once; a fresh one is fetched in the background, waited for
	a few seconds at most (a repository that doesn't answer never holds the
	server up), and refetched hourly after this */
	map_repo_game_refresh_wait(3000);
	dedicated.active = dedicated.entry_count > 0;
	/* (a matchmaking server is on no list: its games are the site's
	matches, joined by their players' private invites) */
	if (dedicated.active && server_matchmaking_active())
	{
		dedicated.public_game = FALSE;
		dedicated.hold_countdown = TRUE;
		error(_error_silent, "dedicated: matchmaking (%s): unlisted, its games are the site's matches",
			server_matchmaking_playlists());
	}
}

/* whether an entry's game type is played in teams */
static boolean entry_has_teams(
	long entry)
{
	return entry >= 0 && entry < dedicated.entry_count ? dedicated.teams[entry] : FALSE;
}

/* the playlist sv_playlist_use gave, now: from its first entry, or where
the one played was (the same playlist saved again) */
static void apply_pending_playlist(
	boolean advance)
{
	long entry = dedicated.entry;

	dedicated.pending = FALSE;
	csmemcpy(dedicated.maps, dedicated.pending_maps, sizeof(dedicated.maps));
	csmemcpy(dedicated.variants, dedicated.pending_variants, sizeof(dedicated.variants));
	dedicated.entry_count = dedicated.pending_count;
	snprintf(dedicated.playlist, sizeof(dedicated.playlist), "%s", dedicated.pending_playlist);
	read_teams();
	network_game_server_mcc_playlist_changed();
	if (dedicated.pending_keep_place)
		dedicated.entry = (entry + (advance ? 1 : 0)) % dedicated.entry_count;
	else
		dedicated.entry = 0;
	dedicated.entry_set = FALSE;
	error(_error_silent, "dedicated: the playlist is %s (%ld entries), from entry %ld", dedicated.playlist,
		dedicated.entry_count, dedicated.entry + 1);
}

/* a team game cannot start with one player (it needs a player on each of two
teams: server_needs_more_teams): the next entry played alone instead */
static void skip_team_entry_for_one_player(
	struct network_game *game)
{
	long offset;

	/* (a matchmaking server's game is its match's: its players come in
	one by one, and it starts only once they are in) */
	if (!dedicated.entry_teams || !game || game->player_count != 1 || game_people(game) != 1 ||
		server_matchmaking_active())
	{
		return;
	}
	/* (a team game a command chose too: the playlist's goes on, from its
	entry, if that one is played alone) */
	if (dedicated.chosen_playing)
	{
		error(_error_silent, "dedicated: one player: not %s on %s", dedicated.chosen_variant, dedicated.chosen_map);
		dedicated.chosen_playing = FALSE;
		dedicated.entry_set = FALSE;
		if (!entry_has_teams(dedicated.entry))
			return;
	}
	for (offset = 1; offset < dedicated.entry_count; offset++)
	{
		long entry = (dedicated.entry + offset) % dedicated.entry_count;

		if (!entry_has_teams(entry))
		{
			error(_error_silent, "dedicated: one player: %s instead of %s", dedicated.variants[entry],
				dedicated.variants[dedicated.entry]);
			dedicated.entry = entry;
			dedicated.entry_set = FALSE;
			return;
		}
	}
}

/* whether the map is a campaign level (its file's name, without a family's
suffix, as "a30" or "levels\\a30\\a30"): a dedicated server hosts only
multiplayer maps. A campaign level played as a multiplayer game has none of
its spawn points or flags, and loading one stopped the server; network
co-op is hosted from the game (Create Game) */
static boolean map_is_campaign_level(
	char const *map)
{
	static char const *const levels[] = { "a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40" };
	char const *base = map;
	char const *cursor;
	size_t length;
	short index;

	for (cursor = map; *cursor; cursor++)
	{
		if (*cursor == '\\' || *cursor == '/')
			base = cursor + 1;
	}
	length = strcspn(base, "@");
	for (index = 0; index < (short)NUMBEROF(levels); index++)
	{
		if (length == strlen(levels[index]) && !_strnicmp(base, levels[index], length))
			return TRUE;
	}
	return FALSE;
}

/* a random number below limit (a small generator, seeded from the clock) */
static unsigned long shuffle_random(
	unsigned long limit)
{
	if (!dedicated.shuffle_state)
		dedicated.shuffle_state = system_milliseconds() * 2654435761u + 1u;
	dedicated.shuffle_state ^= dedicated.shuffle_state << 13;
	dedicated.shuffle_state ^= dedicated.shuffle_state >> 17;
	dedicated.shuffle_state ^= dedicated.shuffle_state << 5;
	return dedicated.shuffle_state % limit;
}

static void swap_entries(
	long a,
	long b)
{
	char map[DEDICATED_MAP_SIZE];
	char variant[DEDICATED_VARIANT_SIZE];
	boolean teams = dedicated.teams[a];

	csmemcpy(map, dedicated.maps[a], sizeof(map));
	csmemcpy(dedicated.maps[a], dedicated.maps[b], sizeof(map));
	csmemcpy(dedicated.maps[b], map, sizeof(map));
	csmemcpy(variant, dedicated.variants[a], sizeof(variant));
	csmemcpy(dedicated.variants[a], dedicated.variants[b], sizeof(variant));
	csmemcpy(dedicated.variants[b], variant, sizeof(variant));
	dedicated.teams[a] = dedicated.teams[b];
	dedicated.teams[b] = teams;
}

/* whether the server can play a map (a playlist entry's, as set_entry
asks): FALSE with why in reason (size bytes) */
static boolean map_playable_here(
	char const *map,
	char *reason,
	long size)
{
	static char scratch[320];
	struct command_output output;

	if (map_is_campaign_level(map))
	{
		snprintf(reason, (size_t)size, "%s is a campaign level", map);
		return FALSE;
	}
	if (!network_game_client_map_name_is_valid(map, (long)strlen(map) + 1))
	{
		snprintf(reason, (size_t)size, "%s is not a map name the game takes", map);
		return FALSE;
	}
	command_output_begin(&output, scratch, sizeof(scratch));
	if (!server_map_playable(map, &output))
	{
		if (scratch[0] && scratch[strlen(scratch) - 1] == '\n')
			scratch[strlen(scratch) - 1] = 0;
		snprintf(reason, (size_t)size, "%s", scratch[0] ? scratch : "no such map");
		return FALSE;
	}
#ifdef HALO_CUSTOM_EDITION
	if (!cache_files_map_can_open(map))
	{
		snprintf(reason, (size_t)size, "%s is damaged or unsupported", map);
		return FALSE;
	}
#endif
	return TRUE;
}

/* whether the playlist has a game whose map the server can play: when
none has, the server hosts nothing (a lobby that never starts) and says so
once, on its console and in its log, looking again every
NONE_PLAYABLE_MILLISECONDS, as maps are added or another playlist chosen
(#1106) */
static boolean playlist_playable(
	void)
{
	unsigned long now = system_milliseconds();
	char reason[160];
	long entry;

	if (dedicated.none_playable && now - dedicated.none_playable_time < NONE_PLAYABLE_MILLISECONDS)
		return FALSE;
	dedicated.none_playable_time = now;
	reason[0] = 0;
	for (entry = 0; entry < dedicated.entry_count; entry++)
	{
		char why[160];

		if (map_playable_here(dedicated.maps[entry], why, sizeof(why)))
		{
			if (dedicated.none_playable)
				error(_error_silent, "dedicated: the playlist %s has a map this server can play now; hosting",
					dedicated.playlist);
			dedicated.none_playable = FALSE;
			return TRUE;
		}
		if (!reason[0])
			snprintf(reason, sizeof(reason), "%s", why);
	}
	if (!dedicated.none_playable)
	{
		error(_error_silent, "dedicated: not starting the playlist %s: none of its %ld games has a map this server "
			"can play (%s)", dedicated.playlist, dedicated.entry_count, reason);
		platform_log("dedicated: not starting the playlist %s: none of its %ld games has a map this server can play "
			"(%s). Install one of its maps, or choose another playlist (sv_playlist_use) or a map (sv_map); "
			"looked at again every %d seconds", dedicated.playlist, dedicated.entry_count, reason,
			NONE_PLAYABLE_MILLISECONDS / 1000);
	}
	dedicated.none_playable = TRUE;
	return FALSE;
}

/* the playlist's entries in a new random order, the entry just played (at
`last`) not first when another can be */
static void shuffle_playlist(
	long last)
{
	char map[DEDICATED_MAP_SIZE];
	char variant[DEDICATED_VARIANT_SIZE];
	long index;

	csmemcpy(map, dedicated.maps[last], sizeof(map));
	csmemcpy(variant, dedicated.variants[last], sizeof(variant));
	for (index = dedicated.entry_count - 1; index > 0; index--)
		swap_entries(index, (long)shuffle_random((unsigned long)index + 1));
	for (index = 0; index < dedicated.entry_count; index++)
	{
		if (strcmp(dedicated.maps[index], map) || strcmp(dedicated.variants[index], variant))
		{
			if (index)
				swap_entries(0, index);
			break;
		}
	}
}

/* the playlist's next entry; past the last, the playlist starts over
(shuffled, with HALO_DEDICATED_PLAYLIST_SHUFFLE) */
static void advance_entry(
	void)
{
	long last = dedicated.entry;

	dedicated.entry = (dedicated.entry + 1) % dedicated.entry_count;
	if (!dedicated.entry && dedicated.playlist_shuffle && dedicated.entry_count > 1)
	{
		shuffle_playlist(last);
		error(_error_silent, "dedicated: the playlist starts over, shuffled");
	}
}

/* the entry about to be played (or the command's game) skipped, and why,
told once: the playlist goes on with its next. Once every entry has been
skipped in a row, the server waits, longer each time, before trying again */
static void skip_entry(
	char const *map,
	char const *variant_name,
	char const *reason)
{
	/* (each entry's reason once: not again as every entry is tried again) */
	if (!dedicated.skipped_all_rounds || dedicated.chosen_playing)
		error(_error_silent, "dedicated: %s on %s: %s; skipping the entry", variant_name, map, reason);
	snprintf(dedicated.skipped, sizeof(dedicated.skipped), "%s on %s: %s", variant_name, map, reason);
	if (dedicated.chosen_playing)
		dedicated.chosen_playing = FALSE;
	else if (dedicated.entry_count)
	{
		advance_entry();
		dedicated.skipped_in_a_row++;
	}
	if (dedicated.skipped_in_a_row >= (dedicated.entry_count > 0 ? dedicated.entry_count : 1))
	{
		long wait = SKIPPED_ALL_MILLISECONDS;
		long round;

		for (round = 0; round < dedicated.skipped_all_rounds && wait < SKIPPED_ALL_MOST_MILLISECONDS; round++)
			wait *= 2;
		if (wait > SKIPPED_ALL_MOST_MILLISECONDS)
			wait = SKIPPED_ALL_MOST_MILLISECONDS;
		error(_error_silent, "dedicated: every entry of the playlist was skipped; trying again in %ld seconds",
			wait / 1000);
		dedicated.skipped_in_a_row = 0;
		dedicated.skipped_all_rounds++;
		dedicated.skipped_all = TRUE;
		dedicated.skipped_all_time = system_milliseconds() + (unsigned long)wait;
	}
}

/* (game_engine_shadowrun.c) a Shadowrun game type is being played */
boolean game_engine_shadowrun_running(void);

/* the playlist's entry (or the map and game type a command chose), set on
the server (in its pregame) */
static boolean set_entry(
	struct network_game_server *server)
{
	struct game_variant variant;
	struct game_variant_options options;
	char problem[160];
	char const *map = dedicated.maps[dedicated.entry];
	char const *variant_name = dedicated.variants[dedicated.entry];

	if (dedicated.chosen_pending)
	{
		dedicated.chosen_pending = FALSE;
		dedicated.chosen_playing = TRUE;
	}
	if (dedicated.chosen_playing)
	{
		map = dedicated.chosen_map;
		variant_name = dedicated.chosen_variant;
	}
	/* (every entry skipped: none tried again until the wait is over; a
	command's game is tried at once) */
	if (dedicated.skipped_all && !dedicated.chosen_playing)
	{
		if ((long)(system_milliseconds() - dedicated.skipped_all_time) < 0)
			return FALSE;
		dedicated.skipped_all = FALSE;
	}
	if (map_is_campaign_level(map))
	{
		skip_entry(map, variant_name, "a campaign level, which a dedicated server does not host");
		return FALSE;
	}
	/* (a name the game's clients refuse, the server's own among them: its
	lobby would close as it opened) */
	if (!network_game_client_map_name_is_valid(map, (long)strlen(map) + 1))
	{
		skip_entry(map, variant_name, "not a map name the game takes");
		return FALSE;
	}
	if (!server_gametype_resolve(variant_name, &variant, &options, problem, sizeof(problem)))
	{
		skip_entry(map, variant_name, problem);
		return FALSE;
	}
	/* (and a map that is there, and opens: one missing or refused as it
	loads would stop the server on the damaged disc error) */
	{
		static char scratch[320];
		struct command_output output;

		command_output_begin(&output, scratch, sizeof(scratch));
		if (!server_map_playable(map, &output))
		{
			if (scratch[0] && scratch[strlen(scratch) - 1] == '\n')
				scratch[strlen(scratch) - 1] = 0;
			skip_entry(map, variant_name, scratch[0] ? scratch : "no such map");
			return FALSE;
		}
#ifdef HALO_CUSTOM_EDITION
		if (!cache_files_map_can_open(map))
		{
			skip_entry(map, variant_name, "the map is damaged or unsupported (the line above says why)");
			return FALSE;
		}
#endif
	}
	main_set_multiplayer_map_name(map);
	game_engine_override_map_name(map);
	/* (refused when this machine hasn't got the map after all: skipped, the
	game type left as it was, #1106) */
	if (!network_game_server_change_map_name(server, map))
	{
		skip_entry(map, variant_name, "the map isn't installed on this server");
		return FALSE;
	}
	/* (the game type's PC options too, as the game's gametype editor gives
	them: the server's change of game type takes the menus' when they are
	for the same variant) */
	player_ui_set_game_variant(&variant);
	player_ui_set_game_variant_options(&options);
	/* (and its further options, the game modes layer's: docs/modes.md) */
	player_ui_set_game_mode_options(server_gametype_resolved_modes());
	network_game_server_change_game_variant(server, &variant);
	dedicated.entry_teams = variant.universal_variant.teams ? TRUE : FALSE;
	if (!dedicated.chosen_playing)
		dedicated.teams[dedicated.entry] = dedicated.entry_teams;
	error(_error_silent, "dedicated: next %s on %s", variant_name, map);
	dedicated.entry_hosted = TRUE;
	return TRUE;
}

/* hosting as the game's fast set-up does (player_ui.c): the server, its
client on this machine (without a player) and the pregame lobby's screen,
as a host that chose Create Game ends up */
static boolean host(
	void)
{
	/* (an internet game, reached through its invite; listed in the server
	browser if public) */
	p2p_set_hosting_allowed(TRUE);
	p2p_set_hosting_public(dedicated.public_game);
	p2p_set_hosting_dedicated(TRUE);
	player_ui_fast_setup_network_server();
	if (!global_network_game_server_get() || !global_network_game_client_get())
	{
		error(_error_silent, "dedicated: could not host; trying again");
		return FALSE;
	}
	return TRUE;
}

/* ---------- public code */

boolean dedicated_server_active(
	void)
{
	if (!dedicated.initialized)
		initialize();
	return dedicated.active;
}

void dedicated_server_update(
	void)
{
	struct network_game_server *server;
	word state;

	if (!dedicated_server_active())
		return;

	/* (the rest of the frame waits: the server spins otherwise) */
	{
		unsigned long now = system_milliseconds();
		unsigned long elapsed = now - dedicated.frame_time;

		if (dedicated.frame_time && elapsed < FRAME_MILLISECONDS)
			platform_sleep_ms(FRAME_MILLISECONDS - elapsed);
		dedicated.frame_time = system_milliseconds();
	}
	/* the commands that came in (the console's, the control API's), here on
	the main thread */
	server_commands_update();
	server_matchmaking_update();
	/* (once, as the game runs: its mode and files chosen by now) */
	if (!dedicated.said_what_it_plays)
	{
		dedicated.said_what_it_plays = TRUE;
		server_commands_say_what_it_plays();
	}

	server = global_network_game_server_get();
	if (!server)
	{
		/* (the lobby gone before its game started, as when the server's own
		client refuses the game's settings: the entry is skipped, not hosted
		again and again) */
		if (dedicated.entry_hosted)
		{
			char const *map = dedicated.chosen_playing ? dedicated.chosen_map : dedicated.maps[dedicated.entry];
			char const *variant = dedicated.chosen_playing ? dedicated.chosen_variant : dedicated.variants[dedicated.entry];

			dedicated.entry_hosted = FALSE;
			if (dedicated.entry_count || dedicated.chosen_playing)
				skip_entry(map, variant, "its lobby closed before the game started (see the lines above)");
		}
		dedicated.entry_set = FALSE;
		/* (not while a movie plays: the intro's end loads the main menu,
		which ends any network game) */
		/* (the time since, unsigned: the milliseconds wrap after 49.7 days) */
		if (!main_menu_is_active() || bink_playback_active() ||
			(dedicated.tried && system_milliseconds() - dedicated.tried_time < RETRY_MILLISECONDS))
		{
			return;
		}
#ifdef HALO_SERVER
		/* (a server started for the control panel's first-run setup hosts
		once its owner has finished it, listed as the setup chose) */
		if (server_control_setup_waiting())
		{
			dedicated.setup_waited = TRUE;
			return;
		}
		if (dedicated.setup_waited)
		{
			char const *public_game = getenv("HALO_DEDICATED_PUBLIC");
			static struct server_settings settings;

			dedicated.setup_waited = FALSE;
			if ((!public_game || !public_game[0]) && server_admin_read_settings(&settings) &&
				settings.set[SERVER_SETTING_PUBLIC])
			{
				dedicated.public_game = settings.values[SERVER_SETTING_PUBLIC] ? TRUE : FALSE;
			}
			error(_error_silent, "dedicated: the first-run setup is finished: hosting %s game",
				dedicated.public_game ? "a public" : "an unlisted");
		}
#endif
		/* (a playlist with no map this server has: nothing hosted, unless
		a command has chosen a game (one being played too, whose lobby
		closed) or another playlist) */
		if (!dedicated.chosen_pending && !dedicated.chosen_playing && !dedicated.pending && !playlist_playable())
			return;
		dedicated.tried = TRUE;
		dedicated.tried_time = system_milliseconds();
		host();
		return;
	}

	state = network_game_server_get_state(server, NULL);
	if (state == DEDICATED_SERVER_STATE_PREGAME)
	{
		/* (back from a game: the next entry; after a game a command chose,
		the entry that was next before it) */
		if (dedicated.last_state != DEDICATED_SERVER_STATE_PREGAME && dedicated.entry_set)
		{
			boolean chosen = dedicated.chosen_playing;

			if (dedicated.chosen_playing)
				dedicated.chosen_playing = FALSE;
			else if (!dedicated.pending && dedicated.voted_entry >= 0 && dedicated.voted_entry < dedicated.entry_count)
			{
				/* (the vote's game, then the playlist goes on after it) */
				dedicated.entry = dedicated.voted_entry;
				error(_error_silent, "dedicated: the vote chose %s on %s", dedicated.variants[dedicated.entry],
					dedicated.maps[dedicated.entry]);
			}
			else if (!dedicated.pending)
				advance_entry();
			dedicated.voted_entry = NONE;
			/* (another playlist, or this one saved again, from now) */
			if (dedicated.pending)
				apply_pending_playlist(!chosen);
			dedicated.entry_set = FALSE;
		}
		/* (one given in the lobby, or before the server first hosted) */
		if (dedicated.pending && (!dedicated.entry_set || network_game_server_lobby_is_open(server)))
			apply_pending_playlist(FALSE);
		if (dedicated.last_state != DEDICATED_SERVER_STATE_PREGAME)
			dedicated.postgame_skipped = FALSE;
		/* (a command's game, once the lobby takes it) */
		if (dedicated.chosen_pending && dedicated.entry_set && network_game_server_lobby_is_open(server))
			dedicated.entry_set = FALSE;
		if (!dedicated.entry_set)
			dedicated.entry_set = set_entry(server);
		/* (an MCC entry whose package check failed after it was set: the
		lobby stayed on its map, and waited for good before; skipped like any
		entry the server can't play, and the lobby told, #1132) */
		if (dedicated.entry_set)
		{
			char refused[64], reason[320];

			if (mcc_ui_network_map_refused(refused, sizeof(refused), reason, sizeof(reason)))
			{
				char const *map = dedicated.chosen_playing ? dedicated.chosen_map : dedicated.maps[dedicated.entry];
				char const *variant = dedicated.chosen_playing ? dedicated.chosen_variant : dedicated.variants[dedicated.entry];
				char line[400];

				snprintf(line, sizeof(line), "The next map, %s, can't be played on this server: %s", refused, reason);
				chat_server_say(line);
				skip_entry(map, variant, reason);
				dedicated.entry_hosted = FALSE;
				dedicated.entry_set = FALSE;
			}
		}
		if (dedicated.entry_set)
			skip_team_entry_for_one_player(network_game_server_get_game(server));
		if (!dedicated.entry_set)
			dedicated.entry_set = set_entry(server);
		if (dedicated.entry_set)
		{
			struct network_game *game = network_game_server_get_game(server);

			/* its name on the lists, and its seats */
			if (game)
			{
				ustrncpy(game->name, dedicated.name, NUMBEROF(game->name) - 1);
				game->name[NUMBEROF(game->name) - 1] = 0;
				if (game->maximum_players != dedicated.maximum_players)
					game->maximum_players = (byte)dedicated.maximum_players;
				/* (a game's lobby wants two players, network_game_manager.c:
				the server's own would have been one) */
				if (game->minimum_players != dedicated.minimum_players)
					game->minimum_players = (byte)dedicated.minimum_players;
			}
			/* the countdown, started once it may (enough players, teams): a
			lobby's players start it, and the server has none of its own
			(bots alone never: a person first) */
			network_game_server_pause_countdown(server,
				!game || ((game->player_count < dedicated.minimum_players || game_people(game) < 1) &&
				!dedicated.test_empty_games) || dedicated.hold_countdown);
			/* (after a carnage report, with the lobby skipped: the next game at
			once if enough players stayed, else the lobby as always) */
			if (dedicated.skip_lobby_now)
			{
				dedicated.skip_lobby_now = FALSE;
				if (network_game_server_dedicated_start_countdown_now(server, SKIP_LOBBY_COUNTDOWN_MILLISECONDS))
					error(_error_silent, "dedicated: the lobby skipped; the next game starts");
			}
			/* (Halo 2 mode: Halo 2's ten seconds once enough players are in;
			its players' A takes time off it, h2_menu.c) */
			HALO2(if (HALO2_MODE() &&
				network_game_server_dedicated_start_countdown_now(server, HALO2_LOBBY_COUNTDOWN_MILLISECONDS))
				error(_error_silent, "dedicated: Halo 2's lobby countdown started (%d seconds)",
					HALO2_LOBBY_COUNTDOWN_MILLISECONDS / 1000);)
			network_game_server_dedicated_start_countdown(server);
		}
	}
	else if (state == DEDICATED_SERVER_STATE_INGAME)
	{
		struct network_game *game = network_game_server_get_game(server);
		unsigned long now = system_milliseconds();

		if (dedicated.last_state != DEDICATED_SERVER_STATE_INGAME)
		{
			dedicated.entry_hosted = FALSE;
			dedicated.skipped_in_a_row = 0;
			dedicated.skipped_all_rounds = 0;
			dedicated.game_started = (unsigned long)time(NULL);
			dedicated.score_time = now;
			dedicated.score = 0;
			dedicated.empty_time = 0;
		}
		/* a command ended it (sv_end_game, sv_map, sv_mapcycle_next), once it
		can end */
		if (dedicated.end_requested && game_engine_running() && game_engine_can_score())
		{
			dedicated.end_requested = FALSE;
			error(_error_silent, "dedicated: a command ends the game");
			game_engine_end_game();
		}
		/* everyone left (the bots aside): the game ends (as the score limit
		ends it) and the next entry's lobby opens */
		if (game && game_people(game) == 0)
		{
			if (!dedicated.empty_time)
				dedicated.empty_time = now;
			else if (now - dedicated.empty_time >= EMPTY_GAME_MILLISECONDS && game_engine_running() && game_engine_can_score())
			{
				error(_error_silent, "dedicated: everyone left; ending the game");
				game_engine_end_game();
			}
		}
		else
			dedicated.empty_time = 0;
		/* nobody has scored for a while (idle players, or no one fighting):
		the game ends rather than sitting there */
		if (game_engine_running())
		{
			long score = game_engine_total_score();

			if (score != dedicated.score)
			{
				dedicated.score = score;
				dedicated.score_time = now;
			}
			/* (not a Shadowrun game: its rounds end on their clock and its
			game after its rounds, and a round won adds to no score) */
			else if (dedicated.idle_limit && game_engine_can_score() && !game_engine_shadowrun_running() &&
				now - dedicated.score_time >= (unsigned long)dedicated.idle_limit * 60000)
			{
				error(_error_silent, "dedicated: no score in %ld minutes; ending the game", dedicated.idle_limit);
				game_engine_end_game();
			}
		}
	}
	else if (state == DEDICATED_SERVER_STATE_POSTGAME)
	{
		/* (the host's A on the carnage report: the server has no one to press
		it; at once when a command wanted the next game) */
		dedicated.end_requested = FALSE;
		/* (a game played: the bans for a number of games count it) */
		if (dedicated.last_state != DEDICATED_SERVER_STATE_POSTGAME && dedicated.game_started)
		{
			network_distributed_bans_game_ended(dedicated.game_started);
			dedicated.game_started = 0;
		}
		if (dedicated.postgame_skipped)
		{
			dedicated.postgame_skipped = FALSE;
			dedicated.voted_entry = NONE;
#ifdef HALO_SERVER
			server_votes_postgame_end();
#endif
			error(_error_silent, "dedicated: back to the lobby at once");
			network_game_server_reset_to_pregame(server);
		}
		else if (dedicated.last_state != DEDICATED_SERVER_STATE_POSTGAME)
		{
			dedicated.postgame_time = system_milliseconds() + (unsigned long)dedicated.postgame_seconds * 1000;
			dedicated.voted_entry = NONE;
#ifdef HALO_SERVER
			/* (the lobby's vote on the next game, while the report shows) */
			server_votes_postgame_begin();
#endif
		}
#ifdef HALO_SERVER
		/* (a vote still running, or its winner still shown: the report
		waits for it) */
		else if (server_votes_ballot_holds())
		{
		}
#endif
		else if ((long)(system_milliseconds() - dedicated.postgame_time) >= 0)
		{
			error(_error_silent, "dedicated: back to the lobby");
			/* (a command's next game, at once, keeps its lobby) */
			dedicated.skip_lobby_now = dedicated.skip_lobby;
			network_game_server_reset_to_pregame(server);
		}
	}
	say_people(network_game_server_get_game(server));
	dedicated.last_state = state;
}

/* ---------- the commands' (dedicated.h) */

void dedicated_server_get_status(
	struct dedicated_status *status)
{
	struct network_game_server *server = global_network_game_server_get();
	long index;

	csmemset(status, 0, sizeof(*status));
	status->state = _dedicated_state_starting;
	if (server)
	{
		word state = network_game_server_get_state(server, NULL);

		if (state == DEDICATED_SERVER_STATE_INGAME)
			status->state = _dedicated_state_in_game;
		else if (state == DEDICATED_SERVER_STATE_POSTGAME)
			status->state = _dedicated_state_postgame;
		else if (network_game_server_game_is_loading(server))
			status->state = _dedicated_state_loading;
		else
			status->state = _dedicated_state_lobby;
	}
	status->entry = dedicated.entry;
	status->entry_count = dedicated.entry_count;
	if (dedicated.chosen_playing || (dedicated.chosen_pending && status->state != _dedicated_state_in_game &&
		status->state != _dedicated_state_loading && status->state != _dedicated_state_postgame))
	{
		status->chosen = TRUE;
		snprintf(status->map, sizeof(status->map), "%s", dedicated.chosen_map);
		snprintf(status->variant, sizeof(status->variant), "%s", dedicated.chosen_variant);
	}
	else if (dedicated.entry_count)
	{
		snprintf(status->map, sizeof(status->map), "%s", dedicated.maps[dedicated.entry]);
		snprintf(status->variant, sizeof(status->variant), "%s", dedicated.variants[dedicated.entry]);
	}
	/* (and a command's game to follow the one in progress) */
	if (dedicated.chosen_pending && !status->chosen)
	{
		snprintf(status->next_map, sizeof(status->next_map), "%s", dedicated.chosen_map);
		snprintf(status->next_variant, sizeof(status->next_variant), "%s", dedicated.chosen_variant);
	}
	snprintf(status->playlist, sizeof(status->playlist), "%s", dedicated.playlist);
	if (dedicated.pending)
		snprintf(status->next_playlist, sizeof(status->next_playlist), "%s", dedicated.pending_playlist);
	status->minimum_players = dedicated.minimum_players;
	status->maximum_players = dedicated.maximum_players;
	status->idle_limit = dedicated.idle_limit;
	status->public_game = dedicated.public_game;
	status->name_filter = dedicated.name_filter;
	status->postgame_seconds = dedicated.postgame_seconds;
	status->skip_lobby = dedicated.skip_lobby;
	status->playlist_shuffle = dedicated.playlist_shuffle;
	for (index = 0; index < (long)NUMBEROF(status->name) - 1 && dedicated.name[index]; index++)
		status->name[index] = (char)dedicated.name[index];
	status->name[index] = 0;
	status->uptime_seconds = (system_milliseconds() - dedicated.start_time) / 1000;
	snprintf(status->skipped, sizeof(status->skipped), "%s", dedicated.skipped);
}

long dedicated_playlist_count(
	void)
{
	return dedicated.entry_count;
}

char const *dedicated_playlist_map(
	long entry)
{
	return entry >= 0 && entry < dedicated.entry_count ? dedicated.maps[entry] : "";
}

char const *dedicated_playlist_variant(
	long entry)
{
	return entry >= 0 && entry < dedicated.entry_count ? dedicated.variants[entry] : "";
}

long dedicated_playlist_entry(
	void)
{
	return dedicated.chosen_playing || !dedicated.entry_count ? NONE : dedicated.entry;
}

void dedicated_server_vote_next(
	long entry)
{
	dedicated.voted_entry = entry >= 0 && entry < dedicated.entry_count ? entry : NONE;
}

/* the game in progress (or loading) to end at once, and the next lobby to
open without waiting out the carnage report; in the lobby, the next entry
(or the command's game) set now */
static void next_game_now(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	word state;

	if (!server)
		return;
	state = network_game_server_get_state(server, NULL);
	if (state == DEDICATED_SERVER_STATE_PREGAME && network_game_server_lobby_is_open(server))
	{
		dedicated.entry_set = FALSE;
		return;
	}
	dedicated.postgame_skipped = TRUE;
	if (state != DEDICATED_SERVER_STATE_POSTGAME)
		dedicated.end_requested = TRUE;
}

void dedicated_server_play(
	char const *map,
	char const *variant)
{
	level_path(map, dedicated.chosen_map);
	snprintf(dedicated.chosen_variant, sizeof(dedicated.chosen_variant), "%s", variant);
	dedicated.chosen_pending = TRUE;
	/* (a game a command chose before, set in the lobby, is replaced; one being
	played ends, and as it ends the playlist's entry stays the one after the
	last it played) */
	{
		struct network_game_server *server = global_network_game_server_get();

		if (server && network_game_server_get_state(server, NULL) == DEDICATED_SERVER_STATE_PREGAME &&
			network_game_server_lobby_is_open(server))
		{
			dedicated.chosen_playing = FALSE;
		}
	}
	next_game_now();
}

void dedicated_server_skip(
	void)
{
	struct network_game_server *server = global_network_game_server_get();

	/* (a command's game waiting or in the lobby: dropped, and the playlist's
	entry it came before played instead) */
	dedicated.chosen_pending = FALSE;
	if (server && network_game_server_get_state(server, NULL) == DEDICATED_SERVER_STATE_PREGAME &&
		network_game_server_lobby_is_open(server))
	{
		if (dedicated.chosen_playing)
			dedicated.chosen_playing = FALSE;
		else if (dedicated.entry_count)
			advance_entry();
	}
	next_game_now();
}

boolean dedicated_server_end_game(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	word state;

	if (!server)
		return FALSE;
	state = network_game_server_get_state(server, NULL);
	if (state == DEDICATED_SERVER_STATE_INGAME || network_game_server_game_is_loading(server))
	{
		dedicated.end_requested = TRUE;
		return TRUE;
	}
	return FALSE;
}

void dedicated_server_set_maximum_players(
	long maximum_players)
{
	dedicated.maximum_players = maximum_players;
}

/* the lobby's game started after the short countdown, as with the lobby
skipped (a Custom Edition player waiting for a game: server_ce.c) */
void dedicated_server_start_soon(
	void)
{
	dedicated.skip_lobby_now = TRUE;
}

void dedicated_server_set_minimum_players(
	long minimum_players)
{
	dedicated.minimum_players = minimum_players;
}

void dedicated_server_set_idle_limit(
	long idle_limit)
{
	dedicated.idle_limit = idle_limit;
}

void dedicated_server_set_name_filter(
	boolean name_filter)
{
	dedicated.name_filter = name_filter;
}

void dedicated_server_set_postgame_seconds(
	long seconds)
{
	dedicated.postgame_seconds = seconds < 0 ? 0 : seconds > SERVER_SETTINGS_MAXIMUM_POSTGAME_SECONDS ?
		SERVER_SETTINGS_MAXIMUM_POSTGAME_SECONDS : seconds;
}

void dedicated_server_set_playlist_shuffle(
	boolean shuffle)
{
	dedicated.playlist_shuffle = shuffle;
}

void dedicated_server_set_skip_lobby(
	boolean skip_lobby)
{
	dedicated.skip_lobby = skip_lobby;
	if (!skip_lobby)
		dedicated.skip_lobby_now = FALSE;
}

boolean dedicated_server_use_playlist(
	char const *path,
	boolean keep_place,
	char *problem,
	long problem_size)
{
	long count = read_playlist(path, dedicated.pending_maps, dedicated.pending_variants);

	if (count <= 0)
	{
		snprintf(problem, (size_t)problem_size, count < 0 ? "cannot read %s" : "%s has no games", path);
		return FALSE;
	}
	dedicated.pending = TRUE;
	dedicated.pending_count = count;
	/* (the same playlist again goes on where it was) */
	dedicated.pending_keep_place = keep_place && !_stricmp(path, dedicated.playlist);
	snprintf(dedicated.pending_playlist, sizeof(dedicated.pending_playlist), "%s", path);
	/* (in the lobby, or before the server hosts: now) */
	{
		struct network_game_server *server = global_network_game_server_get();

		if (!server || (network_game_server_get_state(server, NULL) == DEDICATED_SERVER_STATE_PREGAME &&
			network_game_server_lobby_is_open(server) && !dedicated.chosen_playing))
		{
			apply_pending_playlist(FALSE);
		}
	}
	return TRUE;
}

void dedicated_server_gametypes_changed(
	void)
{
	read_teams();
}

boolean dedicated_server_can_play(
	char const *map,
	char const *variant,
	char *reason,
	long reason_size)
{
	struct game_variant game_variant;
	struct game_variant_options options;
	char path[DEDICATED_MAP_SIZE];
	char problem[160];

	level_path(map, path);
	if (!map_playable_here(path, reason, reason_size))
		return FALSE;
	if (!server_gametype_resolve(variant, &game_variant, &options, problem, sizeof(problem)))
	{
		snprintf(reason, (size_t)reason_size, "%s", problem);
		return FALSE;
	}
	return TRUE;
}

void dedicated_server_hold_countdown(
	boolean hold)
{
	dedicated.hold_countdown = hold;
}

void dedicated_server_set_name(
	char const *name)
{
	long index;

	for (index = 0; index < (long)NUMBEROF(dedicated.name) - 1 && name[index]; index++)
		dedicated.name[index] = (wchar_t)(unsigned char)name[index];
	dedicated.name[index] = 0;
}

#endif
