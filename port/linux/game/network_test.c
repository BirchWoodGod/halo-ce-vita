/*
NETWORK_TEST.C

Automated system link sessions for testing the netcode without the menus
(debug.network_test in config.toml, HALO_NETWORK_TEST):

- "host:<map>[:<variant>[,<variant>...]]" hosts a game on that
  multiplayer map (bloodgulch, ...) with one of the built-in game variants
  (slayer by default; game_engine_get_variant_by_name), or "file:<name>",
  the save folder's game type file gametypes/<name>.toml, as the pregame
  screen's fast setup does, and starts it debug.network_test_start seconds
  later; with more variants, once a game is over (debug.network_test_score
  makes it short) the next, as the host's button on the scores does. A map
  with a path is that level (custom_maps\a30, a Custom Edition map's), and
  the variant "coop" makes the game network co-op on it, at normal
  difficulty, as the Map screen does for a campaign level; a Halo PC map
  may also be named as the menus name it (putput@ce). Maps joined by
  "+" (bloodgulch+putput@ce) are the games' maps in turn, the
  last for the games past them, as a dedicated server's playlist moves its
  players to the next map; a map that isn't installed here is skipped, as
  the playlist skips it, and with none installed the test ends with exit
  code 2; a map the menus refuse a hosted game (one on
  Chupathingy maps' blacklist) ends the test with exit code 2;
- "local:<map>[:<variant>...]" is the same with a local (split screen)
  game, as Multiplayer, Split Screen sets one up (its lobby, no remote
  connections): no other machine joins it, and nothing else about the test
  changes (the map, the variant, controller 1's player, the start);
- "join" searches for games and joins the first it finds, as picking it in
  the system link list does (HALO_NETWORK_TEST_ADDRESS, a.b.c.d: asks the
  host at that address, as Direct IP does, and joins its game once it
  answers: copies on one computer share the port announcements reach);
- "watch" (a dedicated server's) logs the game each second and plays the
  scripted bomb carry (debug.network_test_bomb), setting nothing up;
- "download:<name>[:<checksum>]" downloads the Custom Edition map <name>
  from the community map repositories once the main menu is up, as the
  Online Games screen does when a game needs it (map_download.c; the host's
  checksum, in hex, when given, is the version it must be), logs the result
  ("network test: map download ..."), and quits;
- "find:<name>" looks for the Custom Edition map <name> as a game on it
  does (map_family_find: a hashed name's map by its base name too), logs
  the file found ("network test: find ...") once the main menu is up, and
  quits;
- "offer:<name>[:<checksum>]" shows the Online Games screen's offer of that
  map over the main menu, as a join left for want of it does
  (browser_screen_map_missing), for its panel to be seen and driven;
- "fetch:<host>" is the map bot's fetch (map_share_client.c): it joins the
  game of the host at that system link address (a.b.c.d[:port]) or of that
  internet invite as a machine with no player, asks the host for its
  current Custom Edition map, downloads it, writes it and a result
  (debug.map_fetch_*), leaves and quits;
- "monitor:<listed name>" is the server monitor (net_monitor.c): it joins
  the game listed under that name from the Online Games screen, as a quiet
  guest that plays nothing, writes how the host behaves to
  debug.monitor_output, leaves and quits;
- "browse" opens the Online Games screen once the main menu is up, as the
  Multiplayer menu's ONLINE GAMES does, and logs each listed game's ping
  every few seconds (measured or estimated, never an address) with its
  invite's first digits (as the host's log has them), whether it
  came from the game list or was heard directly (the brokers), whether it
  has a password, and the list's state, for the pings before joining and a
  list outage to be seen, and each game as the screen shows it (its map's
  name and tag, and what stops a join); "browse:join" then joins the first
  game listed, as A on it does.

Once the game runs, every second each machine logs where every player's
unit is, so the machines' views of the game can be compared.

Scripted play for the netcode's parts the bots' wandering does not reach:
debug.network_test_kill (the host kills the last player every so often),
debug.network_test_shoot (every so often each machine's player hits the
next with their weapon's projectile: a client's through its report to the
host) and debug.network_test_vehicle (the host seats the last player as a
vehicle's driver that many seconds in, takes them out 15 seconds on, and 5
seconds later stands them at a vehicle's driver's entrance, where a joining
machine's player holds the action button, as getting in does),
debug.network_test_flip (the host turns the vehicle under its last player
over that many seconds in and stands them beside it, for the flip prompt) and
debug.network_test_enemy_entry (OpenCE's enemy vehicle entry, in a team
game: the host seats the first player as a vehicle's driver that many
seconds in, both machines stand the last player at another of its seats 5
seconds on, where a joining machine's player holds the action button for
six seconds, and every machine logs where the last player is 8 seconds later; with
debug.network_test_enemy_entry_rule the host hosts the rule, on for every
round as a dedicated server's override has it, so the last player gets in,
else it stays out)
and debug.network_test_pickup (the last player stands on a weapon lying
about that many seconds in, and a joining machine's player holds the action
button a second later, to pick it up; debug.network_test_pickup_every
repeats it), and debug.network_test_items (every machine logs every weapon,
equipment and vehicle it has every that many seconds, and the host the
map's item spawns, for tools/item_sync_check.py to compare), and
debug.network_test_bomb (in a
Bomb game, the last player stands on the bomb that many seconds in, and
three seconds later in the goal its team attacks, which scores; again each
time that long after: every machine logs the teams' scores and the round
each second, "network test: bomb ..."), and debug.network_test_fall (the
last player lifted 10 world units, for a landing that kills, each time
that many seconds pass); debug.network_test_bomb_in_goal has the host lay
the bomb in that goal first, so the pickup is the score, and
debug.network_test_bomb_throw has the joining machine's player hold the
trigger through each try's first four seconds (picking the bomb up with the
trigger down, throwing it down and picking it up again), and
debug.network_test_bomb_keep leaves the carrier where it picked the bomb
up (with debug.network_test_melee: blows at a carrier), and
debug.network_test_bomb_save has the host stand a defender on the bomb
planted in its goal as it arms, which saves it.
debug.network_test_vehicle_kill has the host destroy the vehicle the last
player rides that many seconds in (debug.network_test_vehicle seats him),
else one no one rides (HALO_NETWORK_TEST_VEHICLE_NAME: the first whose tag's
name has it), with damage enough to kill it, as a weapon's would, and
every machine log each dead vehicle and the regions destroyed on it every
second after ("network test: dead vehicle ..."), for the wrecks on the
clients to be compared with the host's (#4279).
debug.network_test_elevator rides a campaign level's elevator in co-op
(network_test_elevator: the host switches to its structure BSP, every
machine stands its players on it, the host sends it up and down, and each
machine logs its riders' heights over its floor each tick).
debug.network_test_team_change has each machine's player ask to change
teams every so often (team_change.c). debug.network_test_moderate has the
host take that action of its Moderation screen ("Kick", "Ban forever", ...:
moderation_screen.c) on its first other player,
debug.network_test_moderate_time seconds in, confirmed as a player confirms
it, with a reason ("network test: moderation ...").
debug.network_test_split_leave has a host with split screen players
(debug.network_test_local_players) take them out one by one as the game goes
on, the last first, as Quit on their pause menu does, and with :rejoin join
each again half that time later, as a player joining the game in progress
(for #1325, the crash some time after a split screen player leaves); with
:first, player 2 first, so the next game's players are not the first
controllers in a row; a joining machine with split screen players (join and
debug.network_test_local_players) takes its own out the same way.

Called from the main loop every frame (main.c).
*/

/* port: a console's build has none of this but network_test_update (nothing
there), or all of it for its menus' hosted games: halo_port_features.h */
#ifndef HALO_CONSOLE_NO_NETWORK_TEST

#include "cseries.h"
#include <stdio.h>
#include "main/main.h"
#include "bink/bink_playback.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "interface/ui_widget_definitions.h"
#include "networking/network_game_globals.h"
#include "networking/network_client_manager.h"
#include "networking/network_server_manager.h"
#include "networking/opence_wire.h"
#include "game/game.h"
#include "halo_port_features.h"
#include "ai_nav.h" /* port: port/linux/game/ai_nav.c (HALO_AI_NAV_TEST) */
#include "game/game_engine.h"
#ifdef HALO_HALO2
#include "halo2_mode.h"
#endif
#include "game/game_modes.h" /* the game modes layer's built-ins (swat, hardcore, ...) */
#include "gametype_files.h" /* "file:<name>", a game type file's game */
#include "game/players.h"
#include "objects/objects.h"
#include "devices/devices.h"
#include "ai/ai_script.h"
#include "cutscene/cinematics.h"
#include "network_coop.h"
#if defined(HALO_MCC) && HALO_MCC
#include "mcc_grenades.h"
#endif
#include "network_distributed.h"
#include "chat.h" /* HALO_NETWORK_TEST_SAY's lines */
#include "devices/device_definitions.h"
#include "units/bipeds.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "items/weapons.h"
#include "game/game_engine_slayer.h" /* a Gun Game's scores, logged */
#include "items/weapon_definitions.h"
#include "items/projectile_definitions.h"
#include "items/items.h"
#include "objects/damage.h"
#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "physics/collisions.h"
#include "physics/collision_usage.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_files.h"
#include "camera/observer.h"
#include "cache/cache_files.h"
#include "halo_map_families.h"
#include "../src/map_download.h"
#ifdef HALO_GAME_BROWSER
#include "map_share.h"
#include "net_monitor.h"
#endif
#ifdef HALO_GAME_BROWSER
#include "../src/browser.h"
#endif
#include "mcc_cache.h"
#include "mcc_network_messages.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

/* players.c's (not in players.h) */
boolean player_handle_powerup(long player_index, short powerup_type, short duration);
#include <string.h>

/* the platform layer's (port/linux/src/port_config.c) */
const char *config_string(char const *name);
double config_real(char const *name);
long config_integer(char const *name);
int config_boolean(char const *name);
void platform_log(char const *format, ...);
/* damage.c's */
void damage_kill_object_for_player(long object_index, long player_index);
/* network_distributed.c's */
void network_distributed_statistics(long *sent, long *received, long *corrections);
void network_distributed_item_statistics(long *creates, long *deletes, long *failures, long *removed);
void network_damage_statistics(long *sent_reports, long *dealt_reports, long *rejected_reports, long *replayed_events);
long network_damage_line_of_sight_refusals(void);
/* xinput_sdl.c's */
void test_input_hold_action(int hold);
void test_input_hold_melee(int hold);
void test_input_hold_fire(int hold);

enum
{
	_network_test_off,
	_network_test_host,
	_network_test_join,
	_network_test_download,
	_network_test_offer,
	_network_test_find,
	/* a host the test doesn't set up (the dedicated server): it only logs,
	and plays the scripted parts that need no host's menus (the bomb's) */
	_network_test_watch,
	_network_test_browse,
	/* the map bot's fetch (map_share_client.c) */
	_network_test_fetch,
	/* the server monitor (net_monitor.c) */
	_network_test_monitor,
};

static struct
{
	boolean checked;
	/* "local:": a local (split screen) game, not a system link one */
	boolean local;
#ifdef HALO_HALO2
	boolean request_local;  /* (Halo 2's menu's Split Screen, hosted without a lobby screen) */
#endif
	short mode;
	char map_name[64];
	char variant_name[64];
	/* ... the variant of this game, of variant_name's list; and the seconds
	the last game's scores have been shown */
	short variant_index;
	/* ... and the map of this game, of map_name's list (a map that isn't
	installed skipped: network_test_playable_map) */
	short map_entry;
	real postgame_seconds;
	boolean game_over;
	/* HALO_NETWORK_TEST_SAY's lines ("20:!1;45:!yes": the seconds since the
	test began, then the line, said to everyone), the seconds so far, and
	where the next is in the list */
	real say_seconds;
	long say_next;
	real start_delay;
	real menu_seconds;
	boolean set_up;
	real setup_seconds;
	/* (Halo 2's and Halo 3's menus asked for the game, network_test_request:
	a player's pick, not a test's script - its map, game type and player
	set as soon as its server and client are there, not on the tests' one
	and two second marks, which showed the player a lobby of "0 players in
	party" on a "Custom Game" with no score for two seconds) */
	boolean menu_request;
	boolean started;
	boolean joined;
	/* debug.network_test_preview's: the seconds to look at a game under way
	before joining it, those looked so far, and whether its players were
	written down */
	real preview_time;
	real preview_seconds;
	boolean preview_logged;
	boolean map_set;
	/* debug.network_test_lobby_map: the map a host changes to once another
	machine is in its lobby (an MCC map's game at 43, or back), and whether
	it has */
	char lobby_map[128];
	boolean lobby_map_set;
	real lobby_seconds;
	boolean player_added;
	/* debug.network_test_local_players: the host's players on this machine
	(2 or more: split screen), and how many it has added */
	short local_players;
	short local_players_added;
	/* debug.network_test_split_leave: the seconds between leaves, whether
	they join again, the game times of the next leave and rejoin, the
	controller who left last (0 none waiting), and those out of the game */
	real split_leave_seconds;
	boolean split_rejoin;
	boolean split_first;
	long split_leave_time;
	long split_rejoin_time;
	short split_left;
	boolean split_out[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	/* a game has run (a held start is asked again only before the first) */
	boolean played;
	real joined_seconds;
	boolean team_set;
	real kill_interval;
	/* debug.network_test_leave: a client's game left this many seconds in (once) */
	real leave_seconds;
	boolean left;
	/* debug.network_test_host_leave: the host's game (its lobby, its game or its scores) left this many
	seconds after the test began (once), and the time counted */
	real host_leave_seconds;
	real host_leave_elapsed;
	boolean host_left;
	real shoot_interval;
	boolean shoot_walls;
	/* debug.network_test_shoot_flight, debug.network_test_shoot_weapon: the
	shots land after their projectile's flight (each one fired, not yet
	landed: its shooter's player NONE for none), from the carried weapon whose
	tag's name has that in it */
	boolean shoot_flight;
	char shoot_weapon[64];
	struct
	{
		long player_index;
		long target_index;
		long damage_index;
		long land_time;
		long fired_host_time;
	} shots_in_flight[16];
	real vehicle_time;
	/* debug.network_test_enemy_entry, _rule; and the vehicle the first
	player drives */
	real enemy_entry_time;
	boolean enemy_entry_rule;
	boolean enemy_entry_rule_set;
	long enemy_entry_vehicle;
	long enemy_entry_stood_at;
	real pickup_time;
	/* debug.network_test_pickup_every, debug.network_test_items; and the
	game time the host's item spawns were logged at */
	real pickup_every;
	real items_interval;
	long spawns_logged_time;
	real bomb_interval;
	boolean bomb_in_goal;
	boolean bomb_throw;
	/* debug.network_test_mcc_request: the joining machine asks the host for
	its MCC map package once (OpenCE's 103), to see it declined */
	boolean mcc_request;
	boolean mcc_requested;
	boolean bomb_keep;
	boolean bomb_save;
	real fall_interval;
	/* debug.network_test_vehicle_kill, and whether the host has */
	real vehicle_kill_time;
	boolean vehicle_killed;
	long vehicle_log_tick;
	/* debug.network_test_place: where the first local player is put, facing
	which way (degrees), when (seconds); debug.network_test_camouflage: when
	every player gets active camouflage, for 20 seconds */
	char place[400];
	boolean placed;
	real camouflage_time;
	/* debug.network_test_flip: the seconds into the game the host turns the
	vehicle under its last player over, and the tick it did in this game (0
	not yet) */
	real flip_time;
	long flip_game_tick;
	/* debug.network_test_elevator: the seconds between the host's sends of
	the picked elevator (its ordinal among the map's elevators) to its other
	end, the elevators listed, and the last tick its riders were logged */
	real elevator_interval;
	short elevator_pick;
	real elevator_rise;
	short elevator_structure_bsp;
	boolean elevator_structure_bsp_set;
	boolean elevator_riders_placed;
	boolean elevators_listed;
	long elevator_logged_tick;
	long elevator_ticked;
	long elevator_sent_tick;
	long elevator_ready_tick;
	long elevator_start_tick;
	long elevator_settle_tick;
	real melee_interval;
	real team_change_interval;
	/* debug.network_test_pause: the pause menu opened then, once */
	real pause_time;
	boolean paused;
	/* debug.network_test_moderate: the host's action, then, once */
	char moderate[32];
	real moderate_time;
	boolean moderated;
	char pickup_weapon[64];
	long score_to_win;
	long logged_time;
	/* download: the host's checksum, and the download started */
	unsigned long download_version;
	boolean download_started;
	/* browse:join: the first listed game joined (browse_joined: once) */
	boolean browse_join;
	boolean browse_joined;
	/* debug.network_test_password: the host's set; debug.network_test_invite_file:
	the host's invite written */
	boolean password_set;
	boolean invite_written;
} network_test;

/* the map of the game at the index (of map_name's maps joined by "+", the
last for the games past them), copied to name */
static void network_test_map(
	short index,
	char *name,
	size_t size)
{
	char const *map = network_test.map_name;
	char const *next;

	for (; index > 0 && (next = strchr(map, '+')) != NULL; index--)
		map = next + 1;
	snprintf(name, size, "%.*s", (int)strcspn(map, "+"), map);
}

/* how many maps map_name names */
static short network_test_map_count(
	void)
{
	char const *map;
	short count = 1;

	for (map = network_test.map_name; (map = strchr(map, '+')) != NULL; map++)
		count++;
	return count;
}

/* a map of the list as the game loads it (copied to path): a level of its
own path, else a multiplayer map's name */
static void network_test_map_path(
	short index,
	char *path,
	size_t size)
{
	char map[64];

	network_test_map(index, map, sizeof(map));
	if (strchr(map, '\\') || strchr(map, '@'))
		snprintf(path, size, "%s", map);
	else
		snprintf(path, size, "levels\\test\\%s\\%s", map, map);
}

/* the map of this game (network_test.map_entry, copied to path), past maps
that aren't installed here, each said: the list goes on with its next, and
past its last holds on its last installed one, as the games past the list
play its last map. A host that set a game on a map it lacks would leave its
own game (#1106). FALSE if none of the list's maps is installed */
static boolean network_test_playable_map(
	char *path,
	size_t size)
{
	short count = network_test_map_count();
	short entry;

	for (entry = network_test.map_entry; entry < count; entry++)
	{
		network_test_map_path(entry, path, size);
		if (cache_files_map_installed(path))
		{
			network_test.map_entry = entry;
			return TRUE;
		}
		platform_log("network test: game %d: %s isn't installed here; skipping it", network_test.variant_index + 1,
			path);
	}
	for (entry = network_test.map_entry - 1; entry >= 0; entry--)
	{
		network_test_map_path(entry, path, size);
		if (cache_files_map_installed(path))
		{
			network_test.map_entry = entry;
			return TRUE;
		}
	}
	return FALSE;
}

/* the variant at the index of the list (copied to name), FALSE past its end */
static boolean network_test_variant(
	short index,
	char *name,
	size_t size)
{
	char const *variant = network_test.variant_name;

	for (; index > 0 && variant; index--)
	{
		variant = strchr(variant, ',');
		if (variant)
			variant++;
	}
	if (!variant || !*variant)
		return FALSE;
	if (name)
	{
		size_t length = strcspn(variant, ",");

		snprintf(name, size, "%.*s", (int)length, variant);
	}
	return TRUE;
}

/* port: a console's build that has this unit only for its menus' hosted
games (HALO_CONSOLE_NETWORK_TEST_MENU_ONLY, halo_port_features.h) reads none
of the tests' settings: each is as if never set, whatever config.toml or the
environment says */
#ifdef HALO_CONSOLE_NETWORK_TEST_MENU_ONLY
#define config_string(name) ""
#define config_real(name) 0.0
#define config_boolean(name) 0
#define config_integer(name) 0
#endif

static void network_test_read_settings(
	void)
{
	char const *setting = config_string("debug.network_test");

	network_test.checked = TRUE;
	if ((!strncmp(setting, "host:", 5) && setting[5]) || (!strncmp(setting, "local:", 6) && setting[6]))
	{
		char *colon;

		network_test.mode = _network_test_host;
		network_test.local = setting[0] == 'l';
		snprintf(network_test.map_name, sizeof(network_test.map_name), "%s", setting + (network_test.local ? 6 : 5));
		snprintf(network_test.variant_name, sizeof(network_test.variant_name), "slayer");
		colon = strchr(network_test.map_name, ':');
		if (colon)
		{
			*colon = 0;
			snprintf(network_test.variant_name, sizeof(network_test.variant_name), "%s", colon + 1);
		}
	}
	else if (!strcmp(setting, "join"))
	{
		network_test.mode = _network_test_join;
	}
	else if (!strcmp(setting, "watch"))
	{
		network_test.mode = _network_test_watch;
	}
	/* (a copy started again for another title's game it picked, which joins
	that game itself: it watches, launcher.c's launcher_switch_title) */
	else if ((!strcmp(setting, "browse") || !strcmp(setting, "browse:join")) && getenv("HALO_TITLE_RETURN") &&
		getenv("HALO_TITLE_RETURN")[0])
	{
		network_test.mode = _network_test_watch;
	}
	else if (!strcmp(setting, "browse") || !strcmp(setting, "browse:join"))
	{
		network_test.mode = _network_test_browse;
		/* (a copy back from another title's game: it lists, and joins nothing) */
		network_test.browse_join = setting[6] != 0 && !getenv("HALO_TITLE_RETURNED");
	}
#ifdef HALO_GAME_BROWSER
	else if (!strncmp(setting, "fetch:", 6) && setting[6])
	{
		network_test.mode = _network_test_fetch;
	}
	else if (!strncmp(setting, "monitor:", 8) && setting[8])
	{
		network_test.mode = _network_test_monitor;
	}
#endif
	else if (!strncmp(setting, "find:", 5) && setting[5])
	{
		network_test.mode = _network_test_find;
		snprintf(network_test.map_name, sizeof(network_test.map_name), "%s", setting + 5);
	}
	else if ((!strncmp(setting, "download:", 9) && setting[9]) || (!strncmp(setting, "offer:", 6) && setting[6]))
	{
		char *colon;

		network_test.mode = setting[0] == 'd' ? _network_test_download : _network_test_offer;
		snprintf(network_test.map_name, sizeof(network_test.map_name), "%s", strchr(setting, ':') + 1);
		colon = strchr(network_test.map_name, ':');
		if (colon)
		{
			*colon = 0;
			network_test.download_version = strtoul(colon + 1, NULL, 16);
		}
	}
	network_test.start_delay = (real)config_real("debug.network_test_start");
	network_test.kill_interval = (real)config_real("debug.network_test_kill");
	network_test.leave_seconds = (real)config_real("debug.network_test_leave");
	network_test.host_leave_seconds = (real)config_real("debug.network_test_host_leave");
	network_test.shoot_interval = (real)config_real("debug.network_test_shoot");
	network_test.shoot_walls = config_boolean("debug.network_test_shoot_walls") != 0;
	network_test.shoot_flight = config_boolean("debug.network_test_shoot_flight") != 0;
	snprintf(network_test.shoot_weapon, sizeof(network_test.shoot_weapon), "%s",
		config_string("debug.network_test_shoot_weapon"));
	{
		short shot;

		for (shot = 0; shot < NUMBEROF(network_test.shots_in_flight); shot++)
			network_test.shots_in_flight[shot].player_index = NONE;
	}
	network_test.preview_time = (real)config_real("debug.network_test_preview");
	network_test.vehicle_time = (real)config_real("debug.network_test_vehicle");
	network_test.enemy_entry_time = (real)config_real("debug.network_test_enemy_entry");
	network_test.enemy_entry_rule = config_boolean("debug.network_test_enemy_entry_rule") != 0;
	network_test.enemy_entry_vehicle = NONE;
	network_test.enemy_entry_stood_at = -1;
	network_test.pickup_time = (real)config_real("debug.network_test_pickup");
	network_test.pickup_every = (real)config_real("debug.network_test_pickup_every");
	network_test.items_interval = (real)config_real("debug.network_test_items");
	network_test.spawns_logged_time = NONE;
	network_test.bomb_interval = (real)config_real("debug.network_test_bomb");
	network_test.bomb_in_goal = config_boolean("debug.network_test_bomb_in_goal");
	network_test.bomb_throw = config_boolean("debug.network_test_bomb_throw");
	network_test.mcc_request = config_boolean("debug.network_test_mcc_request");
	network_test.bomb_keep = config_boolean("debug.network_test_bomb_keep");
	network_test.bomb_save = config_boolean("debug.network_test_bomb_save");
	network_test.fall_interval = (real)config_real("debug.network_test_fall");
	network_test.vehicle_kill_time = (real)config_real("debug.network_test_vehicle_kill");
	snprintf(network_test.place, sizeof(network_test.place), "%s", config_string("debug.network_test_place"));
	network_test.camouflage_time = (real)config_real("debug.network_test_camouflage");
	network_test.flip_time = (real)config_real("debug.network_test_flip");
	{
		char const *elevator = config_string("debug.network_test_elevator");
		float elevator_seconds = 0.0f;
		float rise = 0.0f;
		int pick = 0;
		int structure_bsp = -1;
		int fields = sscanf(elevator, "%f:%d:%f:%d", &elevator_seconds, &pick, &rise, &structure_bsp);

		if (fields >= 1 && elevator_seconds > 0.0f)
		{
			network_test.elevator_interval = elevator_seconds;
			network_test.elevator_pick = (short)MAX(pick, 0);
			network_test.elevator_rise = fields >= 3 ? rise : 0.0f;
			network_test.elevator_structure_bsp = fields >= 4 ? (short)MAX(structure_bsp, -1) : -2;
			network_test.elevator_sent_tick = NONE;
			network_test.elevator_start_tick = NONE;
			network_test.elevator_settle_tick = NONE;
		}
	}
	network_test.melee_interval = (real)config_real("debug.network_test_melee");
	network_test.local_players = (short)PIN(config_integer("debug.network_test_local_players"), 1, 4);
	{
		char const *split_leave = config_string("debug.network_test_split_leave");
		float split_seconds = 0.0f;

		if (sscanf(split_leave, "%f", &split_seconds) == 1 && split_seconds > 0.0f)
		{
			network_test.split_leave_seconds = split_seconds;
			network_test.split_rejoin = strstr(split_leave, ":rejoin") != NULL;
			network_test.split_first = strstr(split_leave, ":first") != NULL;
		}
	}
	network_test.team_change_interval = (real)config_real("debug.network_test_team_change");
	network_test.pause_time = (real)config_real("debug.network_test_pause");
	snprintf(network_test.moderate, sizeof(network_test.moderate), "%s", config_string("debug.network_test_moderate"));
	network_test.moderate_time = (real)config_real("debug.network_test_moderate_time");
	snprintf(network_test.pickup_weapon, sizeof(network_test.pickup_weapon), "%s",
		config_string("debug.network_test_pickup_weapon"));
	network_test.score_to_win = (long)config_integer("debug.network_test_score");
	snprintf(network_test.lobby_map, sizeof(network_test.lobby_map), "%s", config_string("debug.network_test_lobby_map"));
	if (network_test.mode != _network_test_off)
		platform_log("network test: %s", setting);
}

#ifdef HALO_CONSOLE_NETWORK_TEST_MENU_ONLY
#undef config_string
#undef config_real
#undef config_boolean
#undef config_integer
#endif

/* download: the map downloaded once the main menu is up, the result logged,
and the game quit */
static void network_test_download(
	boolean main_menu_loaded)
{
	struct map_download_progress progress;

	if (!main_menu_loaded)
		return;
	if (!network_test.download_started)
	{
		network_test.download_started = TRUE;
		if (!map_download_start(network_test.map_name, (unsigned int)network_test.download_version))
		{
			platform_log("network test: map download %s could not start", network_test.map_name);
			exit(1);
		}
		return;
	}
	map_download_get(&progress);
	if (progress.state == MAP_DOWNLOAD_RUNNING)
		return;
	if (progress.state == MAP_DOWNLOAD_DONE)
	{
		char path[256], map_name[80];

		snprintf(map_name, sizeof(map_name), "%s@ce", network_test.map_name);
		platform_log("network test: map download %s done; found in its family's folders: %s; downloaded: %s",
			network_test.map_name, map_family_find(_map_family_custom_edition, network_test.map_name, path,
			sizeof(path)) ? path : "no", map_is_downloaded(map_name) ? "yes" : "no");
		exit(0);
	}
	platform_log("network test: map download %s failed: %s", network_test.map_name, progress.message);
	exit(1);
}

/* appends to a line, cut short when it is full */
static void network_test_append(
	char *line,
	int size,
	int *length,
	char const *format,
	...)
{
	va_list arguments;
	int written;

	if (*length >= size - 1)
		return;
	va_start(arguments, format);
	written = vsnprintf(line + *length, (size_t)(size - *length), format, arguments);
	va_end(arguments);
	if (written > 0)
		*length = MIN(*length + written, size - 1);
}

/* every player's unit, as this machine sees it */
static void network_test_log_players(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	char line[4096];
	int length = 0;

	line[0] = 0;
	/* (each player's name, once a game: for tests that name a player, such
	as the host's ban command) */
	{
		static wchar_t named[HALO_PORT_MAXIMUM_NETWORK_PLAYERS][12];

		if (game_time_get() < 2 * TICKS_PER_SECOND)
			csmemset(named, 0, sizeof(named));
		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
			char name[13];
			short index;

			if (absolute_index >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS ||
				!csmemcmp(named[absolute_index], player->name, sizeof(named[absolute_index])))
			{
				continue;
			}
			csmemcpy(named[absolute_index], player->name, sizeof(named[absolute_index]));
			for (index = 0; index < 12 && player->name[index]; index++)
				name[index] = player->name[index] >= 32 && player->name[index] < 127 ? (char)player->name[index] : '?';
			name[index] = 0;
			platform_log("network test: player %ld is named %s", absolute_index, name);
		}
	}
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->unit_index != NONE)
		{
			struct object_datum *object = object_get(player->unit_index);
			struct unit_datum *unit = unit_get(player->unit_index);
			short slot;

			/* (riding: where its vehicle is) */
			struct object_datum *placed = object->object.parent_object_index != NONE ?
				object_get(object->object.parent_object_index) : object;

			network_test_append(line, (int)sizeof(line), &length, " player %ld: (%.3f %.3f %.3f) h%.2f/%.2f%s%s%s g%d/%d",
				(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index), placed->object.position.x,
				placed->object.position.y, placed->object.position.z, object->object.body_vitality,
				object->object.shield_vitality, placed != object ? " riding" : "",
				TEST_FLAG(unit->unit.flags, _unit_active_camouflaged_bit) ? " camo" : "",
				TEST_FLAG(unit->unit.flags, _unit_integrated_light_on_bit) ? " light" : "",
				unit->unit.grenade_counts[0], unit->unit.grenade_counts[1]);
#if defined(HALO_MCC) && HALO_MCC
			/* (an OpenSauce map's or MCC's third and fourth grenade types:
			their counts, as this machine has them) */
			if (mcc_grenades_active() && mcc_grenades_type_count() > 2)
			{
				network_test_append(line, (int)sizeof(line), &length, "/%d/%d",
					mcc_grenades_get(player->unit_index, 2), mcc_grenades_get(player->unit_index, 3));
			}
#endif
			network_test_append(line, (int)sizeof(line), &length, " w");
			/* where it aims (yaw and pitch, degrees), its animation state and
			how hard it is moving */
			network_test_append(line, (int)sizeof(line), &length, " a%.0f/%.0f f%.0f l%.0f/%.0f as%d/%d st%d thr%.2f",
				atan2(unit->unit.aiming_vector.j, unit->unit.aiming_vector.i) * 57.29578,
				asin(PIN(unit->unit.aiming_vector.k, -1.0f, 1.0f)) * 57.29578,
				atan2(object->object.forward.j, object->object.forward.i) * 57.29578,
				atan2(unit->unit.looking_vector.j, unit->unit.looking_vector.i) * 57.29578,
				asin(PIN(unit->unit.looking_vector.k, -1.0f, 1.0f)) * 57.29578,
				(int)unit->unit.animation.aiming_screen_index, (int)unit->unit.animation.looking_screen_index,
				(int)unit->unit.animation.state,
				sqrt(unit->unit.throttle.i * unit->unit.throttle.i + unit->unit.throttle.j * unit->unit.throttle.j));
			for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
			{
				long weapon_index = unit->unit.weapon_object_indices[slot];

				if (weapon_index != NONE)
				{
					struct weapon_datum *weapon = weapon_get(weapon_index);

					network_test_append(line, (int)sizeof(line), &length, " %lx:%d",
						(unsigned long)weapon->definition_index & 0xFFFF, weapon->weapon.magazines[0].rounds_total +
						weapon->weapon.magazines[0].rounds_loaded);
				}
			}
		}
		else
		{
			network_test_append(line, (int)sizeof(line), &length, " player %ld: dead",
				(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index));
		}
		/* the game type's score and the kills and deaths */
		network_test_append(line, (int)sizeof(line), &length, " s%ld k%d d%d f%d t%ld m%d",
			game_engine && game_engine->get_player_score ?
				game_engine->get_player_score(iterator.datum_index, _get_score_individual) : -1L,
			player->statistics.kills[0], player->statistics.deaths, player->statistics.friendly_fire_kills, (long)player->team_index,
			(int)player->network_player_data.machine_index);
	}
	{
		long sent, received, corrections;

		struct object_iterator objects;
		long ground_items = 0;

		object_iterator_new(&objects, _object_mask_weapon | _object_mask_equipment, 0);
		while (object_iterator_next(&objects))
		{
			struct item_datum *item = item_get(objects.index);

			if (item->object.parent_object_index == NONE &&
				TEST_FLAG(item->object.flags, _object_connected_to_map_bit) &&
				!TEST_FLAG(item->item.flags, _item_attached_to_unit_bit))
			{
				ground_items++;
			}
		}
		network_distributed_statistics(&sent, &received, &corrections);
		long creates, deletes, failures, removed;

		long sent_reports, dealt_reports, rejected_reports, replayed_events;

		network_distributed_item_statistics(&creates, &deletes, &failures, &removed);
		network_damage_statistics(&sent_reports, &dealt_reports, &rejected_reports, &replayed_events);
		/* this machine's player and where its camera is (a player that never
		spawns leaves it where it began) */
		long local_player_index = local_player_get_player_index(0);
		struct observer_result const *camera = observer_get_camera(0);

		platform_log("network test: tick %ld%s | items %ld (+%ld -%ld !%ld x%ld) | %s to %ld | sent %ld received %ld corrected %ld"
			" | hits %ld dealt %ld rejected %ld replayed %ld | local %ld camera (%.1f %.1f %.1f) respawn %ld | sight %ld",
			game_time_get(), line, ground_items, creates, deletes, failures, removed,
			game_engine_can_score() ? "playing" : "game over",
			game_engine_running() ? (long)game_engine_get_variant()->universal_variant.score_to_win : 0L,
			sent, received, corrections,
			sent_reports, dealt_reports, rejected_reports, replayed_events,
			local_player_index == NONE ? -1L : (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(local_player_index),
			camera ? camera->position.x : 0.0f, camera ? camera->position.y : 0.0f, camera ? camera->position.z : 0.0f,
			local_player_index == NONE ? 0L : (long)player_get(local_player_index)->respawn_timer,
			network_damage_line_of_sight_refusals());
	}
}

/* how many ticks the projectile takes to fly the distance, as projectiles.c
moves it in the air (its initial speed, slowed once its timer runs out
toward its final speed, its gravity aside); -1 when it does not get there
within ten seconds */
static real network_test_projectile_flight_ticks(
	struct projectile_definition const *projectile,
	real distance)
{
	real initial = projectile->projectile.initial_velocity;
	real final = projectile->projectile.final_velocity;
	real lower = projectile->projectile.air_damage_range_lower_bound;
	real span = projectile->projectile.air_damage_range_upper_bound - lower;
	real deceleration = initial != final && span != 0.0f ? (initial * initial - final * final) / (2.0f * span) : 0.0f;
	real timer = lower > 0.0f ? 0.0f : 1.0f;
	real timer_delta = lower > 0.0f && initial > 0.0f ? lower / initial : 0.0f;
	real speed = initial;
	real covered = 0.0f;
	long tick;

	for (tick = 0; tick < 10 * TICKS_PER_SECOND; tick++)
	{
		real next = speed;
		real average = speed;

		timer += timer_delta;
		if (timer >= 1.0f && speed > final && deceleration != 0.0f)
		{
			next = speed - deceleration;
			if (next <= final)
				next = final * 0.99f;
			average = 0.5f * (speed + next);
		}
		else if (speed < final && speed > 0.0f)
			next = average = final * 0.99f;
		if (average > 0.0f && covered + average >= distance)
			return (real)tick + (distance - covered) / average;
		covered += average;
		speed = next;
	}
	return -1.0f;
}

/* the shots in flight that land now: each hits its target as it is now,
from its shooter (as the shot's impact would), unless one of them is gone */
static void network_test_land_shots(
	void)
{
	short shot;

	for (shot = 0; shot < NUMBEROF(network_test.shots_in_flight); shot++)
	{
		long player_index = network_test.shots_in_flight[shot].player_index;
		struct player_datum *player;
		struct object_datum *target_object;
		struct damage_data damage;
		real_vector3d direction;

		if (player_index == NONE || game_time_get() < network_test.shots_in_flight[shot].land_time)
			continue;
		network_test.shots_in_flight[shot].player_index = NONE;
		player = (struct player_datum *)datum_try_and_get(player_data, player_index);
		target_object = (struct object_datum *)object_try_and_get_and_verify_type(
			network_test.shots_in_flight[shot].target_index, _object_mask_unit);
		if (!player || player->unit_index == NONE || !target_object ||
			TEST_FLAG(target_object->object.damage_flags, _object_dead_bit))
		{
			platform_log("network test: the shot fired at host tick %ld is lost",
				network_test.shots_in_flight[shot].fired_host_time);
			continue;
		}
		damage_data_new(&damage, network_test.shots_in_flight[shot].damage_index);
		damage.owner_player_index = player_index;
		damage.owner_object_index = player->unit_index;
		damage.owner_team_index = object_get(player->unit_index)->object.owner_team_index;
		damage.origin = target_object->object.position;
		damage.epicenter = target_object->object.position;
		direction.i = target_object->object.position.x - object_get(player->unit_index)->object.position.x;
		direction.j = target_object->object.position.y - object_get(player->unit_index)->object.position.y;
		direction.k = target_object->object.position.z - object_get(player->unit_index)->object.position.z;
		normalize3d(&direction);
		damage.direction = direction;
		damage.scale = 1.0f;
		scenario_location_from_point(&damage.location, &damage.epicenter);
		object_cause_damage(&damage, network_test.shots_in_flight[shot].target_index, NONE, NONE, NONE, NULL);
		platform_log("network test: the shot fired at host tick %ld lands (host tick %ld)",
			network_test.shots_in_flight[shot].fired_host_time, distributed_latest_host_time());
	}
}

/* each of this machine's players hits the next player with their weapon's
projectile, as its impact would, when it is within the projectile's reach
(as a real shot is: the host checks it) */
static void network_test_shoot(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct data_iterator targets;
		struct player_datum *target = NULL;
		struct player_datum *candidate;
		struct unit_datum *unit;
		long weapon_index;
		struct weapon_definition *weapon;
		struct weapon_trigger_definition *trigger;
		long damage_index = NONE;
		real reach = 0.0f;
		boolean melee;
		struct damage_data damage;
		struct object_datum *target_object;
		real_vector3d direction;
		boolean in_sight;
		boolean walled;
		long trigger_projectile_index = NONE;

		if (player->local_player_index == NONE || player->unit_index == NONE)
			continue;
		data_iterator_new(&targets, player_data);
		while ((candidate = (struct player_datum *)data_iterator_next(&targets)) != NULL)
		{
			if (candidate != player && candidate->unit_index != NONE)
			{
				target = candidate;
				break;
			}
		}
		unit = unit_get(player->unit_index);
		if (!target || unit->unit.current_weapon_index == NONE ||
			TEST_FLAG(object_get(target->unit_index)->object.damage_flags, _object_dead_bit))
		{
			continue;
		}
		weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
		/* (debug.network_test_shoot_weapon: a carried weapon whose tag's
		name has that in it, where one does) */
		if (network_test.shoot_weapon[0])
		{
			short slot;

			for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
			{
				long carried_index = unit->unit.weapon_object_indices[slot];

				if (carried_index != NONE &&
					strstr(tag_get_name(object_get(carried_index)->definition_index), network_test.shoot_weapon))
				{
					weapon_index = carried_index;
					break;
				}
			}
		}
		HALO2(if (!strcmp(network_test.shoot_weapon, "left")) { long dual_wield_left_weapon(long unit_index); weapon_index = dual_wield_left_weapon(player->unit_index); }) /* port (Halo 2 mode, debug.network_test_shoot_weapon "left"): the weapon in the left hand, or no shot */
		if (weapon_index == NONE)
			continue;
		weapon = weapon_definition_get(object_get(weapon_index)->definition_index);
		if (weapon->weapon.triggers.count > 0)
		{
			trigger = TAG_BLOCK_GET_ELEMENT(&weapon->weapon.triggers, 0, struct weapon_trigger_definition);
			if (trigger->projectile.index != NONE)
			{
				struct projectile_definition *projectile = projectile_definition_get(trigger->projectile.index);

				trigger_projectile_index = trigger->projectile.index;
				damage_index = projectile->projectile.impact_damage.index;
				/* (how far it flies: its range, or at its speed for as long as
				its timer runs; none for no bound, network_damage.c) */
				if (projectile->projectile.maximum_range > 0.0f)
					reach = projectile->projectile.maximum_range;
				else if (projectile->projectile.detonation_timer_starts == 0)
				{
					reach = projectile->projectile.timer_upper_bound * TICKS_PER_SECOND *
						MAX(projectile->projectile.initial_velocity, projectile->projectile.final_velocity);
				}
			}
		}
		/* (else its melee: a blow's epicenter is its striker's, as
		unit_cause_player_melee_damage has it) */
		melee = damage_index == NONE;
		if (melee)
			damage_index = weapon->weapon.melee_attack_damage.index;
		if (damage_index == NONE)
			continue;
		target_object = object_get(target->unit_index);
		/* (a blow reaches only a target at hand, as the host checks) */
		if (melee)
		{
			real dx = target_object->object.position.x - unit->object.position.x;
			real dy = target_object->object.position.y - unit->object.position.y;
			real dz = target_object->object.position.z - unit->object.position.z;

			if (dx * dx + dy * dy + dz * dz > 1.5f * 1.5f)
				continue;
		}
		/* (a shot reaches no further than its projectile flies, with a margin
		for how far the target is from where the shot started) */
		else if (reach > 0.0f)
		{
			real dx = target_object->object.position.x - unit->object.position.x;
			real dy = target_object->object.position.y - unit->object.position.y;
			real dz = target_object->object.position.z - unit->object.position.z;

			if (dx * dx + dy * dy + dz * dz > 0.9f * reach * 0.9f * reach)
				continue;
		}
		/* (a shot only with a clear line from the shooter's camera to the
		target, as a player's is; with debug.network_test_shoot_walls through
		what is between too, which the host logs, or refuses with
		network.hit_line_of_sight on) */
		in_sight = TRUE;
		if (!melee && global_current_collision_user_depth < MAXIMUM_COLLISION_USER_STACK_DEPTH)
		{
			struct collision_result collision;
			real_point3d camera;

			unit_get_camera_position(player->unit_index, &camera);
			global_current_collision_users[global_current_collision_user_depth++] = _collision_user_debugging;
			in_sight = !collision_test_line(_collision_test_for_line_of_sight_flags, &camera,
				&target_object->object.bounding_sphere_center, object_get_ultimate_parent(player->unit_index), &collision);
			--global_current_collision_user_depth;
		}
		if (!in_sight && !network_test.shoot_walls)
			continue;
		/* (for the host's line of sight check's log: a shot whose every line
		the map's structure or scenery cuts, to the target's center and the
		edges of its sphere and a little more, across and above and below,
		not only a vehicle or a machine between: nowhere to be seen from) */
		walled = FALSE;
		if (!in_sight && global_current_collision_user_depth < MAXIMUM_COLLISION_USER_STACK_DEPTH)
		{
			struct collision_result collision;
			real_point3d camera;
			real_point3d const *center = &target_object->object.bounding_sphere_center;
			real radius = target_object->object.bounding_sphere_radius + 0.1f;
			real across_i;
			real across_j;
			real length;
			unsigned long flags = FLAG(_collision_test_front_facing_surfaces_bit) |
				FLAG(_collision_test_ignore_two_sided_surfaces_bit) | FLAG(_collision_test_ignore_invisible_surfaces_bit) |
				FLAG(_collision_test_ignore_breakable_surfaces_bit) | FLAG(_collision_test_structure_bit) |
				FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit);
			short point;

			unit_get_camera_position(player->unit_index, &camera);
			across_i = -(center->y - camera.y);
			across_j = center->x - camera.x;
			length = (real)sqrt(across_i * across_i + across_j * across_j);
			if (length > 0.0001f)
				across_i /= length, across_j /= length;
			global_current_collision_users[global_current_collision_user_depth++] = _collision_user_debugging;
			walled = TRUE;
			for (point = 0; point < 5 && walled; point++)
			{
				real_point3d end = *center;

				if (point == 1)
					end.z += radius;
				else if (point == 2)
					end.z -= radius;
				else if (point == 3)
					end.x += across_i * radius, end.y += across_j * radius;
				else if (point == 4)
					end.x -= across_i * radius, end.y -= across_j * radius;
				walled = collision_test_line(flags, &camera, &end, object_get_ultimate_parent(player->unit_index),
					&collision);
			}
			--global_current_collision_user_depth;
		}
		/* (debug.network_test_shoot_flight: a projectile's lands as long
		after as it takes to fly there, at the target as it is then) */
		if (!melee && network_test.shoot_flight && trigger_projectile_index != NONE)
		{
			real_point3d camera;
			real ticks;
			short shot;

			unit_get_camera_position(player->unit_index, &camera);
			ticks = network_test_projectile_flight_ticks(projectile_definition_get(trigger_projectile_index),
				(real)sqrt(distance_squared3d(&camera, &target_object->object.position)));
			for (shot = 0; shot < NUMBEROF(network_test.shots_in_flight); shot++)
			{
				if (network_test.shots_in_flight[shot].player_index == NONE)
					break;
			}
			if (ticks < 0.0f || shot == NUMBEROF(network_test.shots_in_flight))
				continue;
			network_test.shots_in_flight[shot].player_index = iterator.datum_index;
			network_test.shots_in_flight[shot].target_index = target->unit_index;
			network_test.shots_in_flight[shot].damage_index = damage_index;
			network_test.shots_in_flight[shot].land_time = game_time_get() + (long)ceil(ticks);
			network_test.shots_in_flight[shot].fired_host_time = distributed_latest_host_time();
			platform_log("network test: player %ld fires at player %ld%s%s (host tick %ld), landing in %ld ticks",
				(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index),
				(long)(target - (struct player_datum *)xbox_pointer(player_data->data)),
				in_sight ? "" : " through a wall", walled ? " (hidden)" : "", distributed_latest_host_time(),
				(long)ceil(ticks));
			continue;
		}
		damage_data_new(&damage, damage_index);
		damage.owner_player_index = iterator.datum_index;
		damage.owner_object_index = player->unit_index;
		damage.owner_team_index = unit->object.owner_team_index;
		damage.origin = melee ? unit->object.bounding_sphere_center : target_object->object.position;
		damage.epicenter = melee ? unit->object.bounding_sphere_center : target_object->object.position;
		direction.i = target_object->object.position.x - unit->object.position.x;
		direction.j = target_object->object.position.y - unit->object.position.y;
		direction.k = target_object->object.position.z - unit->object.position.z;
		normalize3d(&direction);
		damage.direction = direction;
		damage.scale = 1.0f;
		scenario_location_from_point(&damage.location, &damage.epicenter);
		HALO2(if (!__extension__ ({ struct damage_data; boolean h2_medals_test_head_shot(struct damage_data *, long); h2_medals_test_head_shot(&damage, target->unit_index); }))) object_cause_damage(&damage, target->unit_index, NONE, NONE, NONE, NULL);
		platform_log("network test: player %ld shoots player %ld%s%s (host tick %ld)",
			(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index), (long)(target - (struct player_datum *)xbox_pointer(player_data->data)),
			in_sight ? "" : " through a wall", walled ? " (hidden)" : "", distributed_latest_host_time());
	}
}

/* the host seats the last player as the nearest vehicle's driver, or out */
/* the host brings the players far from the first (on foot) near it, so
that they are within their weapons' reach (network_test_shoot shoots only
so near, as a player does); the host moving a client's player, as a
teleporter does */
static void network_test_gather(
	boolean leave_last)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct player_datum *first = NULL;
	struct player_datum *last = NULL;
	short count = 0;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (!first)
			first = player;
		last = player;
	}
	if (!first || first->unit_index == NONE)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum const *center = object_get(first->unit_index);
		struct object_datum *unit;
		real_point3d position;
		real dx, dy, dz;

		if (player == first || player->unit_index == NONE || (leave_last && player == last))
			continue;
		count++;
		unit = object_get(player->unit_index);
		if (unit->object.parent_object_index != NONE || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			continue;
		dx = unit->object.position.x - center->object.position.x;
		dy = unit->object.position.y - center->object.position.y;
		dz = unit->object.position.z - center->object.position.z;
		if (dx * dx + dy * dy + dz * dz <= 20.0f * 20.0f)
			continue;
		/* (beside it, where the map is open: at its feet and its head) */
		{
			static real const offsets[][2] = { { 1.5f, 0.0f }, { -1.5f, 0.0f }, { 0.0f, 1.5f }, { 0.0f, -1.5f },
				{ 1.5f, 1.5f }, { -1.5f, -1.5f }, { 1.5f, -1.5f }, { -1.5f, 1.5f } };
			short try_index;

			for (try_index = 0; try_index < (short)NUMBEROF(offsets); try_index++)
			{
				short index = (short)((count + try_index) % (short)NUMBEROF(offsets));
				struct location feet, head;
				real_point3d above;

				position = center->object.position;
				position.x += offsets[index][0];
				position.y += offsets[index][1];
				position.z += 0.2f;
				above = position;
				above.z += 0.7f;
				scenario_location_from_point(&feet, &position);
				scenario_location_from_point(&head, &above);
				if (feet.cluster_index != NONE && head.cluster_index != NONE)
					break;
			}
			if (try_index >= (short)NUMBEROF(offsets))
				continue;
		}
		object_set_position(player->unit_index, &position, NULL, NULL);
		platform_log("network test: the host brings player %ld near the first",
			(long)(player - (struct player_datum *)xbox_pointer(player_data->data)));
	}
}

static void network_test_vehicle(
	boolean enter)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct player_datum *last = NULL;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		last = player;
	if (!last || last->unit_index == NONE)
		return;
	if (!enter)
	{
		if (object_get(last->unit_index)->object.parent_object_index != NONE)
		{
			unit_exit_seat_end(last->unit_index);
			platform_log("network test: the last player leaves the vehicle");
		}
		return;
	}
	{
		struct object_iterator vehicles;
		long nearest_index = NONE;
		real nearest_distance = 0.0f;
		real_point3d const *position = &object_get(last->unit_index)->object.position;
		short seat_index;

		/* (HALO_NETWORK_TEST_VEHICLE_NAME: the nearest whose tag's name has it) */
		char const *name = getenv("HALO_NETWORK_TEST_VEHICLE_NAME");

		object_iterator_new(&vehicles, _object_mask_vehicle, 0);
		while (object_iterator_next(&vehicles))
		{
			real_point3d const *vehicle_position = &object_get(vehicles.index)->object.position;
			real distance = distance_squared3d(position, vehicle_position);

			if (name && *name && !strstr(tag_get_name(object_get(vehicles.index)->definition_index), name))
				continue;
			if (nearest_index == NONE || distance < nearest_distance)
			{
				nearest_index = vehicles.index;
				nearest_distance = distance;
			}
		}
		if (nearest_index == NONE)
		{
			platform_log("network test: no vehicle");
			return;
		}
		for (seat_index = 0; seat_index < unit_definition_get(object_get(nearest_index)->definition_index)->unit.seats.count; seat_index++)
		{
			if (unit_seat_is_driver(nearest_index, seat_index) &&
				unit_enter_seat(last->unit_index, nearest_index, seat_index))
			{
				platform_log("network test: the last player drives vehicle %lx (%s, seat %d %s)", nearest_index,
					tag_get_name(object_get(nearest_index)->definition_index), (int)seat_index,
					TAG_BLOCK_GET_ELEMENT(&unit_definition_get(object_get(nearest_index)->definition_index)->unit.seats, seat_index,
						struct unit_seat)->label);
				return;
			}
		}
		/* (no driver's seat to take - a turret's one seat is its gunner's,
		Halo 3's machine gun turret -: the first seat that takes him) */
		for (seat_index = 0; seat_index < unit_definition_get(object_get(nearest_index)->definition_index)->unit.seats.count; seat_index++)
		{
			if (unit_enter_seat(last->unit_index, nearest_index, seat_index))
			{
				platform_log("network test: the last player drives vehicle %lx (%s, seat %d %s, not a driver's)", nearest_index,
					tag_get_name(object_get(nearest_index)->definition_index), (int)seat_index,
					TAG_BLOCK_GET_ELEMENT(&unit_definition_get(object_get(nearest_index)->definition_index)->unit.seats, seat_index,
						struct unit_seat)->label);
				return;
			}
		}
		platform_log("network test: the last player cannot drive vehicle %lx", nearest_index);
	}
}

/* debug.network_test_enemy_entry: the first player's and the last's, by
the players' order, which every machine has alike */
static void network_test_first_and_last(
	struct player_datum **first,
	struct player_datum **last)
{
	struct data_iterator iterator;
	struct player_datum *player;

	*first = *last = NULL;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (!*first)
			*first = player;
		*last = player;
	}
}

/* ... the vehicle nearest the first player no one rides, the same on every
machine (the lowest index) */
static long network_test_enemy_entry_find_vehicle(
	void)
{
	struct object_iterator vehicles;
	long found = NONE;

	object_iterator_new(&vehicles, _object_mask_vehicle, 0);
	while (object_iterator_next(&vehicles))
	{
		struct unit_datum *vehicle = unit_get(vehicles.index);

		if (vehicle->unit.driver_object_index != NONE || TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ||
			unit_definition_get(object_get(vehicles.index)->definition_index)->unit.seats.count < 2)
		{
			continue;
		}
		if (found == NONE || DATUM_INDEX_TO_ABSOLUTE_INDEX(vehicles.index) < DATUM_INDEX_TO_ABSOLUTE_INDEX(found))
			found = vehicles.index;
	}
	return found;
}

/* ... the host seats the first player as its driver */
static void network_test_enemy_entry_drive(
	void)
{
	struct player_datum *first, *last;
	long vehicle_index = network_test_enemy_entry_find_vehicle();
	short seat_index;

	network_test_first_and_last(&first, &last);
	if (!first || first == last || first->unit_index == NONE || vehicle_index == NONE)
	{
		platform_log("network test: enemy entry: no players or no vehicle");
		return;
	}
	for (seat_index = 0; seat_index < unit_definition_get(object_get(vehicle_index)->definition_index)->unit.seats.count;
		seat_index++)
	{
		if (unit_seat_is_driver(vehicle_index, seat_index) && unit_enter_seat(first->unit_index, vehicle_index, seat_index))
		{
			platform_log("network test: enemy entry: the first player (team %ld) drives vehicle %lx; the last is of team %ld",
				(long)first->team_index, vehicle_index, (long)last->team_index);
			return;
		}
	}
	platform_log("network test: enemy entry: the first player cannot drive vehicle %lx", vehicle_index);
}

/* ... every machine stands the last player at the entrance of the first
player's vehicle's first seat no one sits in (not the driver's) */
static void network_test_enemy_entry_approach(
	void)
{
	struct player_datum *first, *last;
	long vehicle_index;
	short seat_index;

	network_test_first_and_last(&first, &last);
	if (!first || !last || first == last || first->unit_index == NONE || last->unit_index == NONE ||
		(vehicle_index = object_get(first->unit_index)->object.parent_object_index) == NONE)
	{
		platform_log("network test: enemy entry: the first player drives nothing");
		return;
	}
	/* (once a window, as the update calls it each frame of one; and not
	once the last player is in) */
	if (object_get(last->unit_index)->object.parent_object_index != NONE ||
		network_test.enemy_entry_stood_at == game_time_get() / TICKS_PER_SECOND)
	{
		return;
	}
	network_test.enemy_entry_stood_at = game_time_get() / TICKS_PER_SECOND;
	network_test.enemy_entry_vehicle = vehicle_index;
	for (seat_index = 0; seat_index < unit_definition_get(object_get(vehicle_index)->definition_index)->unit.seats.count;
		seat_index++)
	{
		real_point3d entrance, seat;
		long occupant = NONE;

		if (unit_seat_is_driver(vehicle_index, seat_index))
			continue;
		unit_can_enter_seat(last->unit_index, vehicle_index, seat_index, &occupant);
		if (occupant == NONE && unit_get_seat_entrance_point(last->unit_index, vehicle_index, seat_index, &entrance, &seat, NULL))
		{
			object_set_position(last->unit_index, &entrance, NULL, NULL);
			platform_log("network test: enemy entry: the last player stands at seat %d (%s) of vehicle %lx (the rule %s, "
				"the seat %s)", (int)seat_index,
				TAG_BLOCK_GET_ELEMENT(&unit_definition_get(object_get(vehicle_index)->definition_index)->unit.seats, seat_index,
					struct unit_seat)->label, vehicle_index,
				opence_wire_rule_in_play(_opence_wire_rule_enemy_vehicle_entry) ? "on" : "off",
				unit_can_enter_seat(last->unit_index, vehicle_index, seat_index, NULL) ? "open" : "refused");
			return;
		}
	}
	platform_log("network test: enemy entry: vehicle %lx has no free seat", vehicle_index);
}

/* ... and logs where the last player is */
static void network_test_enemy_entry_result(
	void)
{
	struct player_datum *first, *last;
	long parent;

	network_test_first_and_last(&first, &last);
	if (!last || last->unit_index == NONE)
		return;
	parent = object_get(last->unit_index)->object.parent_object_index;
	if (parent == NONE && network_test.enemy_entry_vehicle != NONE)
	{
		short seat_index = NONE;
		short state = unit_find_nearby_seat(last->unit_index, network_test.enemy_entry_vehicle, &seat_index);

		platform_log("network test: enemy entry: the seat nearby: state %d, seat %d", (int)state, (int)seat_index);
	}
	if (parent != NONE && parent == network_test.enemy_entry_vehicle)
	{
		platform_log("network test: enemy entry: the last player rides the first player's vehicle (seat %d; the rule %s)",
			(int)unit_get(last->unit_index)->unit.parent_seat_index,
			opence_wire_rule_in_play(_opence_wire_rule_enemy_vehicle_entry) ? "on" : "off");
	}
	else
	{
		platform_log("network test: enemy entry: the last player is not in the first player's vehicle (the rule %s)",
			opence_wire_rule_in_play(_opence_wire_rule_enemy_vehicle_entry) ? "on" : "off");
	}
}

/* both machines stand the last player at the driver's entrance of the
nearest vehicle no one rides (a joining machine's player then holds the
action button, as a player getting in does) */
static void network_test_vehicle_approach(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct player_datum *last = NULL;
	struct object_iterator vehicles;
	long nearest_index = NONE;
	real nearest_distance = 0.0f;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		last = player;
	if (!last || last->unit_index == NONE || object_get(last->unit_index)->object.parent_object_index != NONE)
		return;
	object_iterator_new(&vehicles, _object_mask_vehicle, 0);
	while (object_iterator_next(&vehicles))
	{
		struct unit_datum *vehicle = unit_get(vehicles.index);
		/* (the same vehicle on every machine: the lowest index) */
		real distance = (real)DATUM_INDEX_TO_ABSOLUTE_INDEX(vehicles.index);

		short seat_index;
		boolean drivable = FALSE;

		if (vehicle->unit.driver_object_index != NONE || TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit))
			continue;
		/* (one with a driver's seat: a turret's gunner is no driver - Containment's turrets, the lowest
		indexes there, left the test with "no vehicle" beside its Warthogs and Banshees) */
		for (seat_index = 0; seat_index < unit_definition_get(object_get(vehicles.index)->definition_index)->unit.seats.count && !drivable; seat_index++)
			drivable = unit_seat_is_driver(vehicles.index, seat_index);
		if (!drivable)
			continue;
		if (nearest_index == NONE || distance < nearest_distance)
		{
			nearest_index = vehicles.index;
			nearest_distance = distance;
		}
	}
	if (nearest_index != NONE)
	{
		short seat_index;

		for (seat_index = 0; seat_index < unit_definition_get(object_get(nearest_index)->definition_index)->unit.seats.count;
			seat_index++)
		{
			real_point3d entrance;
			real_point3d seat;

			if (unit_seat_is_driver(nearest_index, seat_index) &&
				unit_get_seat_entrance_point(last->unit_index, nearest_index, seat_index, &entrance, &seat, NULL))
			{
				object_set_position(last->unit_index, &entrance, NULL, NULL);
				platform_log("network test: the last player stands at vehicle %lx's driver's entrance (%.2f %.2f %.2f)",
					nearest_index, entrance.x, entrance.y, entrance.z);
				return;
			}
		}
	}
	platform_log("network test: no vehicle to get into");
}

/* whether the last player carries a weapon whose tag's name has the text in it */
static boolean network_test_last_player_carries(
	char const *text)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct player_datum *last = NULL;
	struct unit_datum *unit;
	short slot;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		last = player;
	if (!last || last->unit_index == NONE)
		return TRUE;
	unit = unit_get(last->unit_index);
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		long weapon_index = unit->unit.weapon_object_indices[slot];

		if (weapon_index != NONE && strstr(tag_get_name(object_get(weapon_index)->definition_index), text))
			return TRUE;
	}
	return FALSE;
}

/* the host gives the last player a second weapon, lying about (one whose
tag's name has the filter in it, when there is one) */
static void network_test_second_weapon(
	char const *filter)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct player_datum *last = NULL;
	struct object_iterator weapons;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		last = player;
	if (!last || last->unit_index == NONE)
		return;
	object_iterator_new(&weapons, _object_mask_weapon, 0);
	while (object_iterator_next(&weapons))
	{
		struct object_datum *weapon = object_get(weapons.index);
		struct unit_datum *unit = unit_get(last->unit_index);
		long current_index = unit->unit.weapon_object_indices[0];

		if (filter && filter[0] && !strstr(tag_get_name(weapon->definition_index), filter))
			continue;
		if (weapon->object.parent_object_index == NONE && TEST_FLAG(weapon->object.flags, _object_connected_to_map_bit) &&
			(current_index == NONE || object_get(current_index)->definition_index != weapon->definition_index) &&
			unit_add_weapon_to_inventory(last->unit_index, weapons.index, TRUE))
		{
			platform_log("network test: the last player takes a second weapon (%lx)", weapon->definition_index);
			/* (and camouflage, as a powerup gives) */
			player_handle_powerup(DATUM_INDEX_NEW(last - (struct player_datum *)xbox_pointer(player_data->data), last->identifier),
				_player_powerup_active_camouflage, 10 * TICKS_PER_SECOND);
			return;
		}
	}
}

/* debug.network_test_items: every weapon, equipment and vehicle this
machine has ("network test: item <game time> <absolute index> <x> <y> <z>
<holder's absolute index or -1> <at rest> <tag>"), and the host's the
map's item spawns once a game ("network test: spawn <index> <flags> <game
types> <spawn time> <x> <y> <z> <game type now> <item collection>"), for
tools/item_sync_check.py to compare the machines' */
static void network_test_log_items(
	void)
{
	struct object_iterator iterator;
	long time = game_time_get();
	long count = 0;

	if (network_test.mode != _network_test_join &&
		(network_test.spawns_logged_time == NONE || time < network_test.spawns_logged_time))
	{
		struct scenario *scenario = global_scenario_get();
		long index;

		network_test.spawns_logged_time = time;
		for (index = 0; index < scenario->netgame_equipment.count; index++)
		{
			struct scenario_netgame_equipment *equipment = TAG_BLOCK_GET_ELEMENT(&scenario->netgame_equipment,
				index, struct scenario_netgame_equipment);

			platform_log("network test: spawn %ld %lx %d,%d,%d,%d %d %.2f %.2f %.2f %d %s", index,
				(unsigned long)equipment->flags, equipment->game_type[0], equipment->game_type[1],
				equipment->game_type[2], equipment->game_type[3], equipment->spawn_time,
				(double)equipment->position.x, (double)equipment->position.y, (double)equipment->position.z,
				game_engine ? (int)game_engine->type : -1,
				equipment->item_collection.index != NONE ? tag_get_name(equipment->item_collection.index) : "none");
		}
	}
#ifdef HALO_HALO2
	/* (the level's tags by number, once a game, HALO_MADE_TAGS_LOG=1:
	where a joining machine's make differs from the host's) */
	{
		static long tags_logged_time = NONE;

		if (tags_logged_time == NONE || time < tags_logged_time)
			halo2_mode_made_tags_log();
		tags_logged_time = time;
	}
#endif
	object_iterator_new(&iterator, _object_mask_weapon | _object_mask_equipment | _object_mask_vehicle, 0);
	while (object_iterator_next(&iterator))
	{
		struct object_datum *object = object_get(iterator.index);
		long parent = object->object.parent_object_index;

		platform_log("network test: item %ld %ld %.2f %.2f %.2f %ld %d %s", time,
			(long)iterator.absolute_index, (double)object->object.position.x,
			(double)object->object.position.y, (double)object->object.position.z,
			parent != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(parent) : -1L,
			TEST_FLAG(object->object.flags, _object_at_rest_bit) ? 1 : 0, tag_get_name(object->definition_index));
		count++;
	}
	platform_log("network test: items %ld %ld", time, count);
}

/* both machines stand the last player on the first weapon lying about that
it does not carry (the same object on both: a client's own player is where
it has it, within a tolerance) */
static void network_test_pickup(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct player_datum *last = NULL;
	struct object_iterator weapons;
	long nearest_index = NONE;
	real nearest_distance = 0.0f;
	struct unit_datum *unit;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		last = player;
	if (!last || last->unit_index == NONE)
		return;
	unit = unit_get(last->unit_index);
	object_iterator_new(&weapons, _object_mask_weapon, 0);
	while (object_iterator_next(&weapons))
	{
		struct object_datum *weapon = object_get(weapons.index);
		short slot;
		boolean carried = FALSE;
		real distance;

		if (weapon->object.parent_object_index != NONE ||
			!TEST_FLAG(weapon->object.flags, _object_connected_to_map_bit))
		{
			continue;
		}
		for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		{
			long carried_index = unit->unit.weapon_object_indices[slot];

			carried |= carried_index != NONE && object_get(carried_index)->definition_index == weapon->definition_index;
		}
		if (network_test.pickup_weapon[0] && !strstr(tag_get_name(weapon->definition_index), network_test.pickup_weapon))
			continue;
		distance = (real)DATUM_INDEX_TO_ABSOLUTE_INDEX(weapons.index);
		if (!carried && (nearest_index == NONE || distance < nearest_distance))
		{
			nearest_index = weapons.index;
			nearest_distance = distance;
		}
	}
	if (nearest_index != NONE)
	{
		real_point3d position = object_get(nearest_index)->object.position;

		position.z += 0.1f;
		object_set_position(last->unit_index, &position, NULL, NULL);
		platform_log("network test: the last player stands on weapon %lx (%lx)", nearest_index,
			object_get(nearest_index)->definition_index);
	}
}

#ifdef HALO_GAME_BROWSER
/* debug.network_test_bomb: both machines stand the last player on the bomb
(the host's object: the same on both; a client's own player is where it
has it), and three seconds later in the goal its team attacks, where the
host scores it */
static void network_test_bomb(
	boolean to_goal)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct player_datum *last = NULL;
	long bomb_index = game_engine_bomb_weapon();
	real_point3d position;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		last = player;
	if (!last || last->unit_index == NONE || bomb_index == NONE)
		return;
	if (to_goal)
	{
		if (!unit_has_weapon(last->unit_index, bomb_index) ||
			!game_engine_bomb_goal((last->team_index + 1) % 2, &position))
		{
			platform_log("network test: bomb: the last player has no bomb to carry");
			return;
		}
		position.z += 0.1f;
		object_set_position(last->unit_index, &position, NULL, NULL);
		platform_log("network test: bomb: the last player carries it into the goal of team %ld (weapon in hand: %s)",
			(long)((last->team_index + 1) % 2),
			unit_inventory_get_weapon(last->unit_index, unit_get(last->unit_index)->unit.current_weapon_index) == bomb_index ?
				"the bomb" : "another");
		return;
	}
	if (object_get(bomb_index)->object.parent_object_index != NONE)
	{
		platform_log("network test: bomb: someone carries it already");
		return;
	}
	/* (debug.network_test_bomb_in_goal: the host's bomb first lying in the
	goal the player's team attacks, as one thrown down there and picked up
	again: the pickup scores, while the player still holds its own weapon) */
	if (network_test.bomb_in_goal && network_test.mode == _network_test_host &&
		game_engine_bomb_goal((last->team_index + 1) % 2, &position))
	{
		game_engine_flag_reset(bomb_index, &position);
		platform_log("network test: bomb: the bomb lies in the goal of team %ld", (long)((last->team_index + 1) % 2));
	}
	position = object_get(bomb_index)->object.position;
	position.z += 0.1f;
	object_set_position(last->unit_index, &position, NULL, NULL);
	platform_log("network test: bomb: the last player stands on it (%.2f %.2f %.2f)", position.x, position.y,
		position.z);
}

/* debug.network_test_bomb_save: the host stands a living player of the
goal's team on the bomb planted there, arming */
static void network_test_bomb_save(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long goal_team = game_engine_bomb_planted_goal();
	long bomb_index = game_engine_bomb_weapon();
	real_point3d position;

	if (goal_team == NONE || bomb_index == NONE)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->team_index != goal_team || player->unit_index == NONE)
			continue;
		position = object_get(bomb_index)->object.position;
		position.z += 0.1f;
		object_set_position(player->unit_index, &position, NULL, NULL);
		platform_log("network test: bomb: a player of team %ld stands on the planted bomb", goal_team);
		return;
	}
}
#endif

/* debug.network_test_fall: both machines lift the last player this high
over where it stands (as the bomb's test moves it: a client's own player is
where it has it), for a fall a landing's damage kills (Blood Gulch's
globals: 6 world units and more), short of falling for too long (16.5) */
#define NETWORK_TEST_FALL_HEIGHT 10.0f

static void network_test_fall(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct player_datum *last = NULL;
	real_point3d position;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		last = player;
	if (!last || last->unit_index == NONE || object_get(last->unit_index)->object.parent_object_index != NONE)
		return;
	position = object_get(last->unit_index)->object.position;
	position.z += NETWORK_TEST_FALL_HEIGHT;
	object_set_position(last->unit_index, &position, NULL, NULL);
	platform_log("network test: fall: the last player lifted to (%.2f %.2f %.2f)", position.x, position.y, position.z);
}

#ifdef HALO_GAME_BROWSER
/* debug.network_test_vehicle_kill: kill (TRUE, the host's) the vehicle the
last player rides (debug.network_test_vehicle seats him), else the nearest no
one rides (with HALO_NETWORK_TEST_VEHICLE_NAME, the first whose tag's name
has it), with the damage effect that hurts most, scaled to kill it, as a
weapon's damage kills it (a campaign vehicle, which takes damage only with a driver,
with a unit standing in as its driver for that blow). Else
log (every machine) each dead vehicle and its destroyed regions, which each
client must show as the host does */
static void network_test_vehicle_kill(
	boolean kill)
{
	struct object_iterator vehicles;
	char const *name = getenv("HALO_NETWORK_TEST_VEHICLE_NAME");
	long target_index = NONE;

	object_iterator_new(&vehicles, _object_mask_vehicle, 0);
	while (object_iterator_next(&vehicles))
	{
		struct unit_datum *vehicle = unit_get(vehicles.index);

		if (!kill && TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit))
		{
			platform_log("network test: dead vehicle %ld (%s): regions destroyed 0x%02x",
				(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(vehicles.index),
				tag_get_name(object_get(vehicles.index)->definition_index),
				(unsigned int)vehicle->object.regions_destroyed_flags);
		}
	}
	if (!kill)
		return;
	{
		struct data_iterator iterator;
		struct player_datum *player;
		struct player_datum *last = NULL;

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			last = player;
		if (last && last->unit_index != NONE && object_get(last->unit_index)->object.parent_object_index != NONE &&
			object_try_and_get_and_verify_type(object_get(last->unit_index)->object.parent_object_index,
				_object_mask_vehicle))
		{
			long ride = object_get(last->unit_index)->object.parent_object_index;

			if (!name || !*name || strstr(tag_get_name(object_get(ride)->definition_index), name))
				target_index = ride;
		}
	}
	if (target_index == NONE)
	{
		real nearest = 0.0f;
		struct data_iterator iterator;
		struct player_datum *player;
		real_point3d const *near = NULL;

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (player->unit_index != NONE)
				near = &object_get(player->unit_index)->object.position;
		}
		object_iterator_new(&vehicles, _object_mask_vehicle, 0);
		while (object_iterator_next(&vehicles))
		{
			struct unit_datum *vehicle = unit_get(vehicles.index);
			long child_index = vehicle->object.first_child_object_index;

			if (TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ||
				(name && *name && !strstr(tag_get_name(object_get(vehicles.index)->definition_index), name)))
			{
				continue;
			}
			/* (no one riding it: a biped among its children; its own guns are
			children too) */
			while (child_index != NONE && object_get(child_index)->object.type != _object_type_biped)
				child_index = object_get(child_index)->object.next_object_index;
			/* Prefer the one nearest the last player. */
			if (child_index == NONE && (target_index == NONE || (near &&
				distance_squared3d(near, &vehicle->object.position) < nearest)))
			{
				if (near)
					nearest = distance_squared3d(near, &vehicle->object.position);
				target_index = vehicles.index;
			}
		}
	}
	if (target_index == NONE)
	{
		platform_log("network test: no vehicle to destroy");
		return;
	}
	{
		struct unit_datum *vehicle = unit_get(target_index);
		char const *vehicle_name = tag_get_name(object_get(target_index)->definition_index);
		struct tag_iterator tags;
		struct damage_data damage;
		long damage_index;

		long each_index;
		real most = 0.0f;

		/* (the damage effect that hurts most, a rocket's or a grenade's: the
		first may hurt nothing at all) */
		damage_index = NONE;
		tag_iterator_new(&tags, 'jpt!');
		while ((each_index = tag_iterator_next(&tags)) != NONE)
		{
			struct damage_effect_definition *effect = damage_effect_definition_get(each_index);

			if (effect->damage.damage_upper_bound > most)
			{
				most = effect->damage.damage_upper_bound;
				damage_index = each_index;
			}
		}
		if (damage_index == NONE)
			return;
		damage_data_new(&damage, damage_index);
		/* (damage enough to kill it, not an instant kill: that empties the
		body without destroying the regions that die with it, on the host
		too, where a weapon's damage destroys them) */
		damage.scale = 100.0f;
		object_get_origin(target_index, &damage.origin);
		damage.epicenter = damage.origin;
		/* (an empty campaign vehicle takes no damage, damage.c's "only hurt
		while occupied": a unit stands in as its driver for this one blow,
		not seated, so the vehicle's death doesn't kill it) */
		{
			long driver_index = vehicle->unit.driver_object_index;
			struct object_iterator units;

			if (driver_index == NONE)
			{
				object_iterator_new(&units, _object_mask_biped, 0);
				if (object_iterator_next(&units))
					vehicle->unit.driver_object_index = units.index;
			}
			object_cause_damage(&damage, target_index, NONE, NONE, NONE, NULL);
			if (object_try_and_get_and_verify_type(target_index, _object_mask_vehicle))
				vehicle->unit.driver_object_index = driver_index;
		}
		platform_log("network test: the host destroys vehicle %ld (%s, with %s): dead %d, regions destroyed 0x%02x",
			(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(target_index), vehicle_name,
			tag_get_name(damage_index),
			object_try_and_get_and_verify_type(target_index, _object_mask_vehicle) &&
				TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ? 1 : 0,
			object_try_and_get_and_verify_type(target_index, _object_mask_vehicle) ?
				(unsigned int)vehicle->object.regions_destroyed_flags : 0u);
	}
}
#endif


/* debug.network_test_place = "<x> <y> <z> <yaw> <pitch>[@<seconds>]": the
first local player put there, facing that way, that many seconds in (1 if not
given), once: pictures of one place (a camouflaged weapon against a wall,
OpenH1 #875). More places after it, split by ";", put the next local players
(split screen) there, at the first's time: several players posed for a
picture (developer flames side by side). With a "!" anywhere, everyone is
put there again whenever they respawn. Places after a "|" are the host's
for the other machines' players, in player order (their facing stays their
own machine's: give each its own debug.network_test_place for that): two
copies stood face to face for pictures from both sides */
static short network_test_place_others(
	char const *text)
{
	struct data_iterator iterator;
	struct player_datum *player;
	short placed = 0;

	if (game_connection() != _game_connection_network_server)
		return 1;
	data_iterator_new(&iterator, player_data);
	while (text && (player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		float x, y, z;
		real_point3d position;

		if (player->local_player_index != NONE || player->unit_index == NONE)
			continue;
		if (sscanf(text, "%f %f %f", &x, &y, &z) != 3)
			break;
		text = strchr(text, ';');
		if (text)
			text++;
		position.x = x;
		position.y = y;
		position.z = z;
		object_set_position(player->unit_index, &position, NULL, NULL);
		platform_log("network test: place: the host put player %ld at (%.2f %.2f %.2f)",
			(long)iterator.absolute_index, x, y, z);
		placed++;
	}
	return placed;
}

static void network_test_place(
	void)
{
	float seconds = 1.0f;
	char const *at;
	char const *text = network_test.place;
	short local_player_index;

	if (!network_test.place[0])
		return;
	/* (a "!" in it: everyone put there again each time they come back in -
	a new unit -, to fight on in the same place for a score) */
	if (network_test.placed)
	{
		static long units[64];
		struct data_iterator iterator;
		struct player_datum *player;
		boolean again = FALSE;

		if (!strchr(network_test.place, '!'))
			return;
		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			short index = iterator.absolute_index & 63;

			if (player->unit_index != NONE && player->unit_index != units[index])
			{
				again = units[index] != 0;
				units[index] = player->unit_index;
			}
		}
		if (!again)
			return;
	}
	at = strchr(network_test.place, '@');
	if (at)
		seconds = (float)atof(at + 1);
	if (game_time_get() < (long)(seconds * TICKS_PER_SECOND))
		return;
	for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS && text; local_player_index++)
	{
		float x, y, z, yaw, pitch;
		long player_index = local_player_get_player_index(local_player_index);
		struct player_datum *player;
		real_point3d position;
		real_vector3d facing;

		if (sscanf(text, "%f %f %f %f %f", &x, &y, &z, &yaw, &pitch) != 5)
			break;
		text = strchr(text, ';');
		if (text)
			text++;
		if (player_index == NONE)
			continue;
		player = player_get(player_index);
		if (player->unit_index == NONE)
		{
			/* (the first not yet in the game: tried again next tick) */
			if (!local_player_index)
				return;
			continue;
		}
		position.x = x;
		position.y = y;
		position.z = z;
		object_set_position(player->unit_index, &position, NULL, NULL);
		facing.i = cosf(yaw * 0.017453292f) * cosf(pitch * 0.017453292f);
		facing.j = sinf(yaw * 0.017453292f) * cosf(pitch * 0.017453292f);
		facing.k = sinf(pitch * 0.017453292f);
		player_control_set_facing(local_player_index, &facing);
		platform_log("network test: place: local player %d put at (%.2f %.2f %.2f), facing %.1f %.1f",
			local_player_index, x, y, z, yaw, pitch);
	}
	/* (the host: again each tick until another machine's player is in) */
	if (strchr(network_test.place, '|') && !network_test_place_others(strchr(network_test.place, '|') + 1))
		return;
	network_test.placed = TRUE;
}

/* debug.network_test_elevator = "<seconds>[:<elevator>[:<rise>[:<bsp>]]]":
a co-op ride on a campaign level's elevator (#839). Every machine lists the
map's elevators (machines of an elevator's definition, in object order, the
same on every machine) and picks one (the first, 0, if not given). The
level's opening cutscene is skipped (every machine votes, as the skip key
does), and five seconds later, with a structure BSP (-1: the one that holds
the elevator), the host switches to it (its clients follow) and erases the
AI, so the riders live through the ride. With a rise, each machine puts its
own players that high over the elevator's node (a little apart, out of a
vehicle first) once its structure BSP holds the elevator. Three seconds after
every player is in, the host sends the elevator to its other end (powered,
through its position group or the device's own), then again every that many
seconds. While it moves, and the second after, every machine logs each tick
where the node is and each player's height over it, with the elevator its
biped has (c: found this tick), a: airborne, s: a support surface. A rider
that falls through shows as a height that drops below 0 and stays down. */
static long network_test_elevator_find(
	short pick,
	boolean list)
{
	struct object_iterator iterator;
	struct machine_datum *machine;
	short ordinal = 0;
	long found = NONE;

	object_iterator_new(&iterator, _object_mask_machine, 0);
	while ((machine = (struct machine_datum *)object_iterator_next(&iterator)) != NULL)
	{
		struct machine_definition *definition = machine_definition_get(machine->definition_index);
		short node_index = definition->machine.elevator_node_index;

		if (!TEST_FLAG(definition->machine.flags, _machine_is_elevator_bit) || node_index < 0 ||
			node_index >= machine->object.node_matrices.size / (short)sizeof(real_matrix4x3))
		{
			continue;
		}
		if (list)
		{
			real_point3d const *node = &object_get_node_matrix(iterator.index, node_index)->position;

			platform_log("network test: elevator %d: object %d %s at (%.2f %.2f %.2f) node (%.2f %.2f %.2f) "
				"position %.3f power %.2f group %d%s", ordinal, (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.index),
				tag_get_name(machine->definition_index), machine->object.position.x, machine->object.position.y,
				machine->object.position.z, node->x, node->y, node->z, machine->device.position,
				machine->device.power, machine->device.position_group_index,
				scenario_leaf_index_from_point(node) == NONE ? " (outside this BSP)" : "");
		}
		if (ordinal == pick)
			found = iterator.index;
		ordinal++;
	}
	return found;
}

static void network_test_elevator(
	void)
{
	long interval = MAX(TICKS_PER_SECOND * 5, (long)(network_test.elevator_interval * TICKS_PER_SECOND));
	long now = game_time_get();
	long elevator_index;
	struct machine_datum *machine;
	struct machine_definition *definition;
	real_point3d const *node;

	if (now < 2 * TICKS_PER_SECOND)
		return;
	/* (the level's opening cutscene skipped first, every machine voting, as
	the skip key does: the skip reverts the game to the cutscene's start) */
	if (cinematic_in_progress())
	{
		if (network_test.mode == _network_test_host || network_coop_skip_offered())
		{
			short local_player_index;

			for (local_player_index = local_player_get_next(NONE); local_player_index != NONE;
				local_player_index = local_player_get_next(local_player_index))
			{
				network_coop_vote_skip(local_player_index);
			}
		}
		return;
	}
	/* (and the scripts given five seconds after it, which may switch the
	structure BSP themselves) */
	if (network_test.elevator_settle_tick == NONE)
		network_test.elevator_settle_tick = now + 5 * TICKS_PER_SECOND;
	if (now < network_test.elevator_settle_tick)
		return;
	if (network_test.elevator_structure_bsp != -2 && !network_test.elevator_structure_bsp_set)
	{
		network_test.elevator_structure_bsp_set = TRUE;
		network_test.elevator_ready_tick = now + 2 * TICKS_PER_SECOND;
		if (network_test.mode == _network_test_host)
		{
			/* (-1: the structure BSP that holds the elevator's node, each tried) */
			if (network_test.elevator_structure_bsp < 0)
			{
				short structure_bsp_index;

				for (structure_bsp_index = 0;
					structure_bsp_index < global_scenario_get()->structure_bsp_references.count;
					structure_bsp_index++)
				{
					long found;

					scenario_switch_structure_bsp(structure_bsp_index);
					found = network_test_elevator_find(network_test.elevator_pick, FALSE);
					if (found != NONE)
					{
						struct machine_datum *found_machine = (struct machine_datum *)object_get(found);
						struct machine_definition *found_definition = machine_definition_get(found_machine->definition_index);

						if (scenario_leaf_index_from_point(&object_get_node_matrix(found,
							found_definition->machine.elevator_node_index)->position) != NONE)
						{
							network_test.elevator_structure_bsp = structure_bsp_index;
							break;
						}
					}
				}
				if (network_test.elevator_structure_bsp < 0)
					network_test.elevator_structure_bsp = 0;
			}
			scenario_switch_structure_bsp(network_test.elevator_structure_bsp);
			ai_scripting_erase_all();
			platform_log("network test: elevator: structure BSP %d, the AI erased", network_test.elevator_structure_bsp);
		}
		return;
	}
	if (now < network_test.elevator_ready_tick)
		return;
	if (!network_test.elevators_listed)
		platform_log("network test: elevator: structure BSP %d of %d", global_structure_bsp_index_get(),
			(int)global_scenario_get()->structure_bsp_references.count);
	elevator_index = network_test_elevator_find(network_test.elevator_pick, !network_test.elevators_listed);
	network_test.elevators_listed = TRUE;
	if (elevator_index == NONE)
		return;
	machine = (struct machine_datum *)object_get_and_verify_type(elevator_index, _object_mask_machine);
	definition = machine_definition_get(machine->definition_index);
	node = &object_get_node_matrix(elevator_index, definition->machine.elevator_node_index)->position;

	/* (each machine's own players onto it, once its structure BSP holds the
	elevator: out of a vehicle first, as a level may start in one) */
	if (network_test.elevator_rise != 0.0f && !network_test.elevator_riders_placed &&
		scenario_leaf_index_from_point(node) != NONE)
	{
		short local_player_index;
		boolean waiting = FALSE;

		for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
		{
			long player_index = local_player_get_player_index(local_player_index);
			struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
			real_point3d position;

			if (!player)
				continue;
			if (player->unit_index == NONE)
			{
				waiting = TRUE;
				continue;
			}
			if (object_get(player->unit_index)->object.parent_object_index != NONE)
			{
				unit_exit_seat_end(player->unit_index);
				waiting = TRUE;
				continue;
			}
			position = *node;
			position.x += 0.6f * (real)(DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) % 4) - 0.9f;
			position.z += network_test.elevator_rise;
			object_set_position(player->unit_index, &position, NULL, NULL);
			platform_log("network test: elevator: local player %d put at (%.2f %.2f %.2f)", local_player_index,
				position.x, position.y, position.z);
		}
		if (!waiting)
			network_test.elevator_riders_placed = TRUE;
	}

	/* (the ride starts once every player is in the game, and this machine's
	own on the elevator) */
	if (network_test.elevator_start_tick == NONE)
	{
		struct data_iterator iterator;
		struct player_datum *player;

		if (network_test.elevator_rise != 0.0f && !network_test.elevator_riders_placed)
			return;
		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (player->unit_index == NONE)
				return;
		}
		network_test.elevator_start_tick = now;
		platform_log("network test: elevator: every player is in, tick %ld", now);
	}

	/* (the host: to its other end, each interval) */
	if (network_test.mode == _network_test_host && now >= network_test.elevator_start_tick + 3 * TICKS_PER_SECOND &&
		(network_test.elevator_sent_tick == NONE || now - network_test.elevator_sent_tick >= interval))
	{
		network_test.elevator_sent_tick = now;
		real target = machine->device.position < 0.5f ? 1.0f : 0.0f;
		real power = machine->device.power;
		boolean sent;

		/* (powered, whatever the level's scripts left it at) */
		if (power < 1.0f)
			device_set_power(elevator_index, 1.0f);
		sent = machine->device.position_group_index != NONE ?
			device_group_set_desired_value(machine->device.position_group_index, target) :
			device_set_desired_position(elevator_index, target);

		platform_log("network test: elevator: tick %ld sent to %.0f%s (power was %.2f)", now, target,
			sent ? "" : " (refused)", power);
	}

	/* (its riders each tick while it moves, and the second after) */
	if (machine->device.position_velocity != 0.0f)
		network_test.elevator_logged_tick = now + TICKS_PER_SECOND;
	if (now <= network_test.elevator_logged_tick)
	{
		struct data_iterator iterator;
		struct player_datum *player;
		char line[1024];
		int length = 0;

		line[0] = 0;
		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct biped_datum *biped = player->unit_index != NONE ?
				(struct biped_datum *)object_try_and_get_and_verify_type(player->unit_index, _object_mask_biped) : NULL;

			if (!biped)
				continue;
			network_test_append(line, (int)sizeof(line), &length, " p%ld %.3f/%+.3f e%d%s%s%s",
				(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index), biped->object.position.z,
				biped->object.position.z - node->z,
				biped->biped.elevator_object_index == NONE ? -1 :
					(int)DATUM_INDEX_TO_ABSOLUTE_INDEX(biped->biped.elevator_object_index),
				biped->biped.elevator_ticks == 60 ? "c" : "",
				TEST_FLAG(biped->biped.flags, _biped_airborne_bit) ? "a" : "",
				biped->biped.support_surface_index != NONE ? "s" : "");
		}
		platform_log("network test: elevator: tick %ld position %.4f node %.3f%s", now, machine->device.position,
			node->z, line);
	}
}

/* debug.network_test_camouflage: every player keeps active camouflage from
then, for 20 seconds (as cheat_active_camouflage gives it) */
static void network_test_camouflage(
	void)
{
	long start = (long)(network_test.camouflage_time * TICKS_PER_SECOND);
	struct data_iterator iterator;
	struct player_datum *player;

	if (game_time_get() < start || game_time_get() >= start + 20 * TICKS_PER_SECOND)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit;

		if (player->unit_index == NONE)
			continue;
		unit = unit_get(player->unit_index);
		unit->unit.active_camouflage = 1.0f;
		unit->unit.flags |= FLAG(_unit_active_camouflaged_bit);
	}
	if (game_time_get() == start)
		platform_log("network test: camouflage: every player camouflaged");
}

/* debug.network_test_flip: the vehicle under the host's last player (the
one they are seated in, else the nearest) is put on its back where it is,
at rest, and the player is stood beside it facing it, where the game offers
the flip. The player is taken out of the seat first, as a vehicle that
turns over puts its riders out */
static void network_test_flip(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct player_datum *last = NULL;
	struct object_iterator vehicles;
	struct object_datum *vehicle;
	long vehicle_index = NONE;
	real nearest_distance = 0.0f;
	real_point3d position, beside;
	real_vector3d forward, up = { 0.0f, 0.0f, -1.0f }, toward;
	real reach;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		last = player;
	if (!last || last->unit_index == NONE)
		return;
	vehicle_index = object_get(last->unit_index)->object.parent_object_index;
	if (vehicle_index != NONE)
	{
		unit_exit_seat_end(last->unit_index);
	}
	else
	{
		real_point3d const *player_position = &object_get(last->unit_index)->object.position;

		object_iterator_new(&vehicles, _object_mask_vehicle, 0);
		while (object_iterator_next(&vehicles))
		{
			real distance = distance_squared3d(player_position, &object_get(vehicles.index)->object.position);

			if (vehicle_index == NONE || distance < nearest_distance)
			{
				vehicle_index = vehicles.index;
				nearest_distance = distance;
			}
		}
	}
	if (vehicle_index == NONE || object_get(vehicle_index)->object.type != _object_type_vehicle)
	{
		platform_log("network test: flip: no vehicle");
		return;
	}
	vehicle = object_get(vehicle_index);
	position = vehicle->object.position;
	forward = vehicle->object.forward;
	/* (level, so that its back is flat on the ground it stood on) */
	forward.k = 0.0f;
	if (normalize3d(&forward) <= 0.0f)
		forward.i = 1.0f, forward.j = 0.0f;
	reach = vehicle->object.bounding_sphere_radius;
	position.z += reach * 0.5f;
	object_set_position(vehicle_index, &position, &forward, &up);
	vehicle->object.translational_velocity.i = vehicle->object.translational_velocity.j = vehicle->object.translational_velocity.k = 0.0f;
	vehicle->object.angular_velocity.i = vehicle->object.angular_velocity.j = vehicle->object.angular_velocity.k = 0.0f;
	/* (at its side, a step inside its bounding sphere) */
	beside.x = position.x - forward.j * reach * 0.9f;
	beside.y = position.y + forward.i * reach * 0.9f;
	beside.z = position.z;
	toward.i = position.x - beside.x, toward.j = position.y - beside.y, toward.k = 0.0f;
	normalize3d(&toward);
	object_set_position(last->unit_index, &beside, &toward, NULL);
	if (last->local_player_index != NONE)
		player_control_set_facing(last->local_player_index, &toward);
	platform_log("network test: flip: vehicle %lx (%s) turned over, the last player beside it", vehicle_index,
		tag_get_name(vehicle->definition_index));
}

/* debug.network_test_melee: in each interval's first second the host brings
its last player a step in front of its first; from its second to its fifth
the striking machine's player (the host's in even intervals, the joining
machine's in odd ones) faces the other and holds the melee button, as a
player does */
HALO2(static boolean network_test_melee_back(long player_index) { char const *setting = getenv("HALO_NETWORK_TEST_MELEE_BACK"); return setting && setting[0] && atol(setting) == (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index); }) static void network_test_melee(
	void)
{
	long interval = MAX(TICKS_PER_SECOND * 6, (long)(network_test.melee_interval * TICKS_PER_SECOND));
	long phase = game_time_get() % interval;
	boolean host_strikes = (game_time_get() / interval) % 2 == 0;
	boolean window = phase >= 2 * TICKS_PER_SECOND && phase < 5 * TICKS_PER_SECOND;
	boolean striking = window && host_strikes == (network_test.mode == _network_test_host);
	long local_player_index = local_player_get_player_index(0);
	struct data_iterator iterator;
	struct player_datum *player;
	struct player_datum *first = NULL;
	struct player_datum *last = NULL;
	struct player_datum *target = NULL;
	static boolean logged;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (!first)
			first = player;
		last = player;
		if (iterator.datum_index != local_player_index && player->unit_index != NONE && !target)
			target = player;
	}
	if ((network_test.mode == _network_test_host HALO2(|| network_test.mode == _network_test_watch)) && phase < TICKS_PER_SECOND && first && last != first && /* port (Halo 2 and Halo 3 modes: a dedicated server's too, which brings them together) */
		first->unit_index != NONE && last->unit_index != NONE)
	{
		struct object_datum *center = object_get(first->unit_index);
		real_point3d position = center->object.position;

		position.x += center->object.forward.i * HALO2_ELSE(getenv("HALO_NETWORK_TEST_MELEE_GAP") ? (real)atof(getenv("HALO_NETWORK_TEST_MELEE_GAP")) : 0.8f, 0.8f); /* port (HALO_NETWORK_TEST_MELEE_GAP: how far in front, for a lunge) */
		position.y += center->object.forward.j * HALO2_ELSE(getenv("HALO_NETWORK_TEST_MELEE_GAP") ? (real)atof(getenv("HALO_NETWORK_TEST_MELEE_GAP")) : 0.8f, 0.8f);
		position.z += 0.1f;
		object_set_position(last->unit_index, &position, NULL, NULL);
	}
	/* (the struck player faces the blow too) */
	if ((window HALO2(|| network_test_melee_back(local_player_index))) && target && local_player_index != NONE && player_get(local_player_index)->unit_index != NONE)
	{
		struct object_datum *unit = object_get(player_get(local_player_index)->unit_index);
		struct object_datum *target_object = object_get(target->unit_index);
		real_vector3d direction;

		direction.i = target_object->object.bounding_sphere_center.x - unit->object.bounding_sphere_center.x;
		direction.j = target_object->object.bounding_sphere_center.y - unit->object.bounding_sphere_center.y;
		direction.k = target_object->object.bounding_sphere_center.z - unit->object.bounding_sphere_center.z;
		if (normalize3d(&direction) > 0.0f)
			player_control_set_facing(0, HALO2_ELSE(network_test_melee_back(local_player_index) ? (direction.i = -direction.i, direction.j = -direction.j, direction.k = 0.0f, &direction) : &direction, &direction)); /* port (HALO_NETWORK_TEST_MELEE_BACK=N: player N turns his back and strikes no one, for an assassination) */
		if (!striking HALO2(|| network_test_melee_back(local_player_index)))
		{
			logged = FALSE;
			test_input_hold_melee(FALSE);
			return;
		}
		if (!logged)
			platform_log("network test: melee: player %ld strikes player %ld",
				(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(local_player_index),
				(long)(target - (struct player_datum *)xbox_pointer(player_data->data)));
		logged = TRUE;
		test_input_hold_melee(TRUE);
	}
	else
	{
		logged = FALSE;
		test_input_hold_melee(FALSE);
	}
}

#ifdef HALO_GAME_BROWSER
/* debug.network_test_kill's kill, credited to the player: the game's own (its
falling damage, killing at once), or with a level whose globals have none
(a Halo 2 level made in memory), the first damage effect killing at once */
static void network_test_kill(
	long unit_index,
	long player_index)
{
	struct tag_iterator tags;
	struct damage_data damage;
	struct player_datum *player = player_get(player_index);
	long damage_index;

	void network_damage_host_kill_for_player(long object_index, long player_index);
	void network_damage_host_deal_for_player(struct damage_data *damage, long object_index);

	/* (a Halo 2 level's test of a stuck plasma grenade's kill: its damage, HALO_H2_TEST_STICK) */
	HALO2({ long h2_medals_test_stick_damage(long); long stuck = h2_medals_test_stick_damage(unit_index); if (stuck != NONE) { damage_data_new(&damage, stuck); SET_FLAG(damage.flags, _damage_from_weapon_bit, TRUE); SET_FLAG(damage.flags, _damage_kill_instantly_bit, TRUE); object_get_origin(unit_index, &damage.origin); damage.epicenter = damage.origin; damage.owner_player_index = player_index; damage.owner_object_index = player->unit_index; damage.owner_team_index = (short)player->team_index; network_damage_host_deal_for_player(&damage, unit_index); return; } })
	/* (the host deals a client's player's damage only as that client's report: this is dealt as one) */
	network_damage_host_kill_for_player(unit_index, player_index);
	if (TEST_FLAG(object_get(unit_index)->object.damage_flags, _object_dead_bit))
		return;
	tag_iterator_new(&tags, 'jpt!');
	if ((damage_index = tag_iterator_next(&tags)) == NONE)
		return;
	damage_data_new(&damage, damage_index);
	damage.scale = 1.0f;
	SET_FLAG(damage.flags, _damage_kill_instantly_bit, TRUE);
	damage.owner_player_index = player_index;
	damage.owner_object_index = player->unit_index;
	damage.owner_team_index = (short)player->team_index;
	network_damage_host_deal_for_player(&damage, unit_index);
}

/* debug.network_test_password: the host's game's password, as Server Setup's
PASSWORD sets it (its invite link a locked one); a joining machine's, typed
as the password dialog would once its locked invite asks for it
(invite_prompt.c; a wrong one is refused, and the invite left).
debug.network_test_invite_file: the host's invite link written there once it
has one, for the joining machine's command line */
static void network_test_password(
	void)
{
	int p2p_invite_link(char *link, int size);
	void p2p_set_hosting_password(char const *password);
	int p2p_locked_invite_waiting(void);
	int p2p_locked_invite_unlock(char const *password);
	void p2p_locked_invite_cancel(void);
	char const *password = config_string("debug.network_test_password");
	char const *file = config_string("debug.network_test_invite_file");

	if (network_test.mode == _network_test_host HALO2(|| (network_test.mode == _network_test_watch && halo2_mode_active()))) /* (Halo 2 and Halo 3 modes: a dedicated server's too - its listing locked, for the game lists' password lines) */
	{
		char link[160];

		if (!network_test.password_set && password[0])
		{
			network_test.password_set = TRUE;
			p2p_set_hosting_password(password);
			platform_log("network test: the game has a password");
		}
		if (file[0] && !network_test.invite_written && p2p_invite_link(link, sizeof(link)))
		{
			FILE *out = fopen(file, "w");

			network_test.invite_written = TRUE;
			if (out)
			{
				fprintf(out, "%s\n", link);
				fclose(out);
			}
			platform_log("network test: invite written%s", out ? "" : " (the file could not be opened)");
		}
	}
	else if (network_test.mode == _network_test_join && password[0] && p2p_locked_invite_waiting())
	{
		boolean opened = (boolean)p2p_locked_invite_unlock(password);

		platform_log("network test: the password was %s", opened ? "taken" : "refused");
		if (!opened)
			p2p_locked_invite_cancel();
	}
}
#endif

/* debug.network_test_split_leave: every so often the last split screen
player still in the game leaves, as Quit on their pause menu does
(mcc_ui.c's MCC_PAUSE_ACTION_QUIT); with :rejoin, half the interval later
they join again, as a split screen player joining the game in progress.
Player 1 never leaves. Called once a second; the times are deadlines, so a
slow frame that jumps past one second still leaves or joins */
static void network_test_split_update(
	void)
{
	long interval = (long)(network_test.split_leave_seconds * TICKS_PER_SECOND);
	long now = game_time_get();
	short controller;

	/* (a joining machine's players are all joined in its lobby) */
	if (network_test.local_players < 2 ||
		(network_test.mode == _network_test_host && network_test.local_players_added < network_test.local_players) ||
		interval <= 0 || now < interval || !global_network_game_client_get())
	{
		return;
	}
	/* (a new game: its time starts over) */
	if (network_test.split_leave_time == 0 || network_test.split_leave_time > now + interval)
		network_test.split_leave_time = interval;
	if (now >= network_test.split_leave_time)
	{
		network_test.split_leave_time = now + interval;
		/* (with :first, player 2 first, the players after them staying) */
		if (network_test.split_first)
		{
			for (controller = 1; controller < network_test.local_players; controller++)
			{
				if (!network_test.split_out[controller])
					break;
			}
			if (controller >= network_test.local_players)
				controller = 0;
		}
		else
		{
			for (controller = network_test.local_players - 1; controller > 0; controller--)
			{
				if (!network_test.split_out[controller])
					break;
			}
		}
		if (controller > 0)
		{
			boolean split_screen = local_player_count() > 1;

			platform_log("network test: split screen player %d leaves (local players %d)", controller + 1,
				(int)local_player_count());
			network_game_client_local_player_quit(controller);
			if (split_screen)
				player_ui_local_player_left_multiplayer_game(controller);
			network_test.split_out[controller] = TRUE;
			network_test.split_left = controller;
			network_test.split_rejoin_time = now + interval / 2;
		}
	}
	if (network_test.split_rejoin && network_test.split_left > 0 && now >= network_test.split_rejoin_time)
	{
		controller = network_test.split_left;
		if (network_game_client_add_player(global_network_game_client_get(), controller))
		{
			player_ui_local_player_joined_multiplayer_game(controller);
			network_test.split_out[controller] = FALSE;
			platform_log("network test: split screen player %d joins again (local players %d)", controller + 1,
				(int)local_player_count());
		}
		else
		{
			platform_log("network test: split screen player %d could not join again", controller + 1);
		}
		network_test.split_left = 0;
	}
}

/* the server and client the fast setup makes (player_ui.c), without the
lobby screen it opens first: for menus that have none */
static boolean network_test_server_without_lobby(
	void)
{
	ui_widgets_close_all();
	dispose_global_network_game_server();
	dispose_global_network_game_client();
	game_connection_set(_game_connection_local);
	game_engine_playlist_initialize();
#ifdef HALO_HALO2
	/* (Halo 2's menu's Split Screen: this machine's players alone) */
	network_game_accept_remote_connections(!network_test.request_local);
#else
	network_game_accept_remote_connections(TRUE);
#endif
	if (create_global_network_game_server() && create_global_network_game_client())
	{
		game_engine_playlist_begin();
		game_connection_set(_game_connection_network_server);
		return TRUE;
	}
	dispose_global_network_game_server();
	dispose_global_network_game_client();
	network_game_accept_remote_connections(FALSE);
	return FALSE;
}

/* the network test's game to join: HALO_NETWORK_TEST_ADDRESS's host's
(asked at its address, system link port 5150, as Direct IP does) once it
answers, else the first game heard. TRUE once the join is under way */
static boolean network_test_join_game(void)
{
	static boolean asked;
	char const *address = getenv("HALO_NETWORK_TEST_ADDRESS");
	unsigned int bytes[4];
	unsigned long ipv4;

	if (!address || !address[0] ||
		sscanf(address, "%u.%u.%u.%u", &bytes[0], &bytes[1], &bytes[2], &bytes[3]) != 4 ||
		bytes[0] > 255 || bytes[1] > 255 || bytes[2] > 255 || bytes[3] > 255)
	{
		return network_game_client_join_first_available_game();
	}
	ipv4 = (unsigned long)bytes[0] << 24 | (unsigned long)bytes[1] << 16 | (unsigned long)bytes[2] << 8 |
		(unsigned long)bytes[3];
	if (!asked)
	{
		asked = TRUE;
		network_game_client_search_address(ipv4, 5150);
	}
	if (!network_game_client_join_address(ipv4, 5150, FALSE))
		return FALSE;
	network_game_client_search_address(0, 0);
	return TRUE;
}

/* HALO_NETWORK_TEST_SAY's next line, once its time has come (a joining
copy's: the tests of the server's chat votes, tools/test_server_votes_loopback.py) */
static void network_test_say(
	real seconds)
{
	char const *list = getenv("HALO_NETWORK_TEST_SAY");
	char line[128];
	long at;
	long length;
	char const *colon;
	char const *end;

	if (!list || !list[network_test.say_next])
		return;
	network_test.say_seconds += seconds;
	at = atol(list + network_test.say_next);
	if ((real)at > network_test.say_seconds)
		return;
	colon = strchr(list + network_test.say_next, ':');
	if (!colon)
	{
		network_test.say_next = (long)strlen(list);
		return;
	}
	end = strchr(colon + 1, ';');
	length = end ? (long)(end - colon - 1) : (long)strlen(colon + 1);
	if (length > (long)sizeof(line) - 1)
		length = (long)sizeof(line) - 1;
	csmemcpy(line, colon + 1, (size_t)length);
	line[length] = 0;
	network_test.say_next = end ? (long)(end - list + 1) : (long)strlen(list);
	if (line[0])
	{
		platform_log("network test: says %s", line);
		chat_test_say(line);
	}
}

void network_test_update(
	boolean main_menu_loaded,
	real seconds)
{
	void determinism_campaign_update(boolean menu_loaded);

	determinism_campaign_update(main_menu_loaded);
	if (!network_test.checked)
		network_test_read_settings();
	if (network_test.mode == _network_test_off)
		return;
	if (network_test.mode == _network_test_join)
		network_test_say(seconds);
#ifdef HALO_GAME_BROWSER
	network_test_password();
#endif
	/* (the host's reachability, as its menus show it, logged as it changes) */
	if (network_test.mode == _network_test_host)
	{
		int p2p_hosting_status(char *text, int size);
		static char shown[192];
		char status[192];

		if (p2p_hosting_status(status, sizeof(status)) && strcmp(status, shown))
		{
			snprintf(shown, sizeof(shown), "%s", status);
			platform_log("network test: host status: %s", status);
		}
	}
	if (network_test.mode == _network_test_download)
	{
		network_test_download(main_menu_loaded);
		return;
	}
#ifdef HALO_GAME_BROWSER
	if (network_test.mode == _network_test_fetch)
	{
		/* (the intro movie skipped first, as a button press does) */
		if (bink_playback_in_progress())
		{
			bink_playback_stop();
			return;
		}
		map_share_fetch_update(main_menu_loaded, seconds);
		return;
	}
	if (network_test.mode == _network_test_monitor)
	{
		/* (the intro movie skipped first, as a button press does) */
		if (bink_playback_in_progress())
		{
			bink_playback_stop();
			return;
		}
		net_monitor_update(main_menu_loaded, seconds);
		return;
	}
#endif
	if (network_test.mode == _network_test_find)
	{
		if (main_menu_loaded)
		{
			char path[256], map_name[80];

			snprintf(map_name, sizeof(map_name), "%s@ce", network_test.map_name);
			platform_log("network test: find %s: %s (version %08lx)", network_test.map_name,
				map_family_find(_map_family_custom_edition, network_test.map_name, path, sizeof(path)) ? path : "no",
				cache_files_map_version(map_name));
			exit(0);
		}
		return;
	}
	if (network_test.mode == _network_test_browse)
	{
#ifdef HALO_GAME_BROWSER
		if (main_menu_loaded)
		{
			void browser_screen_open(void);
			boolean browser_screen_active(void);

			network_test.menu_seconds += seconds;
			if (!network_test.download_started && network_test.menu_seconds > 3.0f)
			{
				network_test.download_started = TRUE;
				browser_screen_open();
				platform_log("network test: browse: Online Games open");
			}
			/* (each game's ping, every 5 seconds: its name and number only) */
			else if (network_test.download_started && browser_screen_active() &&
				(long)(network_test.menu_seconds / 5.0f) != (long)((network_test.menu_seconds - seconds) / 5.0f))
			{
				static char const *const states[] = { "answered", "waiting", "offline", "none", "off", "unavailable" };
				static struct browser_game games[BROWSER_MAXIMUM_GAMES];
				int count = browser_get_games(games, BROWSER_MAXIMUM_GAMES);
				int status = browser_list_status();
				int index;

				platform_log("network test: browse: list %s, %d games",
					status >= 0 && status < (int)NUMBEROF(states) ? states[status] : "?", count);
				for (index = 0; index < count; index++)
				{
					char name[BROWSER_NAME_LENGTH + 1];
					int character;

					for (character = 0; character < BROWSER_NAME_LENGTH && games[index].name[character]; character++)
						name[character] = games[index].name[character] < 127 ? (char)games[index].name[character] : '?';
					name[character] = 0;
					/* (the invite's first digits, as the host's own log shows them) */
					platform_log("network test: browse: %s (%.8s...) ping %s%d (%s%s)", name, games[index].invite,
						games[index].ping_estimated ? "~" : "", games[index].ping, games[index].direct ? "direct" : "list",
						games[index].locked ? ", password" : "");
				}
				{
					boolean browser_screen_debug_game(long index, char *text, long size);
					void browser_screen_debug_join(long index);
					char line[384];

					/* (as the screen shows each: its map's name and tag, and
					what stops a join) */
					for (index = 0; browser_screen_debug_game(index, line, sizeof(line)); index++)
						platform_log("network test: browse: game %d: %s", index, line);
					if (network_test.browse_join && !network_test.browse_joined && index > 0)
					{
						network_test.browse_joined = TRUE;
						platform_log("network test: browse: joining game 0");
						browser_screen_debug_join(0);
					}
				}
			}
		}
#endif
		return;
	}
	if (network_test.mode == _network_test_offer)
	{
		/* (once, a few seconds after the main menu is up) */
#ifdef HALO_GAME_BROWSER
		if (main_menu_loaded && !network_test.download_started)
		{
			network_test.menu_seconds += seconds;
			if (network_test.menu_seconds > 3.0f)
			{
				void browser_screen_map_missing(char const *file, unsigned long version);
				boolean browser_screen_open_map_offer(void);

				network_test.download_started = TRUE;
				browser_screen_map_missing(network_test.map_name, network_test.download_version);
				platform_log("network test: offer %s: %s", network_test.map_name,
					browser_screen_open_map_offer() ? "shown" : "not shown");
			}
		}
#endif
		return;
	}

	/* the game running: report (from the start of each game: the next
	game's time starts over) */
	if (game_engine_running() && !main_menu_loaded)
		network_test.played = TRUE;
#if HALO_AI_NAV
	/* (debug: HALO_AI_NAV_TEST, the map's navigation tested in this game:
	port/linux/game/ai_nav.c) */
	if (game_engine_running() && !main_menu_loaded)
		ai_nav_test_update();
#endif
	if (game_in_progress() && game_time_get() < network_test.logged_time)
		network_test.logged_time = 0;
#ifdef HALO_GAME_BROWSER
	/* (each frame: the planted bomb arms for a second) */
	if (network_test.bomb_save && network_test.mode == _network_test_host && game_in_progress() && !main_menu_loaded)
		network_test_bomb_save();
#endif
	if (network_test.melee_interval > 0.0f && game_in_progress() && !main_menu_loaded)
		network_test_melee(); HALO2(if (game_in_progress() && !main_menu_loaded) { void h3_hitreg_test_update(boolean host); /* port (HALO_NETWORK_TEST_DUEL: player 0 shoots player 1, halo3/h3_hitreg.c) */ h3_hitreg_test_update(network_test.mode == _network_test_host || network_test.mode == _network_test_watch); })
	/* (the host's game left, wherever it is - the lobby, the game, the scores -, as leaving it from the menus
	does: the next frame ends the game and lets go of its server, which tells its clients it is going down in the
	lobby and at the scores) */
	if (network_test.host_leave_seconds > 0.0f && !network_test.host_left && global_network_game_server_get())
	{
		network_test.host_leave_elapsed += seconds;
		if (network_test.host_leave_elapsed >= network_test.host_leave_seconds)
		{
			network_test.host_left = TRUE;
			platform_log("network test: the host leaves its game");
			network_game_abort();
		}
	}
	/* (a client's game left, as LEAVE GAME does) */
	if (network_test.leave_seconds > 0.0f && !network_test.left && game_in_progress() && !main_menu_loaded &&
		game_connection() == _game_connection_network_client &&
		game_time_get() > (long)(network_test.leave_seconds * TICKS_PER_SECOND))
	{
		void network_game_client_local_player_quit(short controller_index);

		network_test.left = TRUE;
		platform_log("network test: leaving the game");
		network_game_client_local_player_quit(0);
	}
	if (network_test.shoot_flight && game_in_progress() && !main_menu_loaded)
		network_test_land_shots();
	/* (once a tick: the elevator's riders are logged tick by tick) */
	if (network_test.elevator_interval > 0.0f && game_in_progress() && !main_menu_loaded &&
		game_time_get() != network_test.elevator_ticked)
	{
		network_test.elevator_ticked = game_time_get();
		network_test_elevator();
	}
	if (game_in_progress() && !main_menu_loaded && game_time_get() - network_test.logged_time >= TICKS_PER_SECOND)
	{
		network_test.logged_time = game_time_get();
		network_test_log_players();
		if ((network_test.mode == _network_test_host || network_test.mode == _network_test_join) &&
			network_test.split_leave_seconds > 0.0f)
		{
			network_test_split_update();
		}
		/* (debug.network_test_shoot_weapon: the host gives the last player
		that weapon, lying about, while they carry none) */
		if (network_test.mode == _network_test_host && network_test.shoot_interval > 0.0f && network_test.shoot_weapon[0] &&
			!network_test_last_player_carries(network_test.shoot_weapon))
		{
			network_test_second_weapon(network_test.shoot_weapon);
		}
		if (network_test.shoot_interval > 0.0f &&
			game_time_get() % MAX(1, (long)(network_test.shoot_interval * TICKS_PER_SECOND)) < TICKS_PER_SECOND)
		{
			network_test_shoot();
		}
		/* (the host brings the players near a second before they shoot;
		not the last while the vehicle test has it) */
		if ((network_test.mode == _network_test_host HALO2(|| (network_test.mode == _network_test_watch && getenv("HALO_NETWORK_TEST_GATHER")))) && network_test.shoot_interval > 0.0f && /* port (HALO_NETWORK_TEST_GATHER=1: a watching dedicated server gathers them too, tools/h2_loopback_match.py) */
			(game_time_get() + TICKS_PER_SECOND) % MAX(1, (long)(network_test.shoot_interval * TICKS_PER_SECOND)) <
				TICKS_PER_SECOND)
		{
			long vehicle_time = (long)(network_test.vehicle_time * TICKS_PER_SECOND);

			network_test_gather(network_test.vehicle_time > 0.0f && game_time_get() >= vehicle_time - 2 * TICKS_PER_SECOND);
		}
		if (network_test.items_interval > 0.0f &&
			game_time_get() % MAX(1, (long)(network_test.items_interval * TICKS_PER_SECOND)) < TICKS_PER_SECOND)
		{
			network_test_log_items();
		}
		if (network_test.pickup_time > 0.0f)
		{
			long pickup_time = (long)(network_test.pickup_time * TICKS_PER_SECOND);
			long every = (long)(network_test.pickup_every * TICKS_PER_SECOND);

			/* (debug.network_test_pickup_every: the last of the pickups so far) */
			if (every > 0 && game_time_get() > pickup_time)
				pickup_time += (game_time_get() - pickup_time) / every * every;

			/* (two weapons first: picking up a third swaps) */
			if (network_test.mode == _network_test_host && game_time_get() >= pickup_time - 3 * TICKS_PER_SECOND &&
				game_time_get() - (pickup_time - 3 * TICKS_PER_SECOND) < TICKS_PER_SECOND)
			{
				network_test_second_weapon(NULL);
			}

			if (game_time_get() >= pickup_time && game_time_get() - pickup_time < TICKS_PER_SECOND)
			{
				network_test_pickup();
			}
			/* (standing there for four seconds, the button held from a second
			on) */
			if (network_test.mode == _network_test_join)
			{
				boolean hold = game_time_get() >= pickup_time &&
					game_time_get() < pickup_time + 4 * TICKS_PER_SECOND;

				test_input_hold_action(hold);
			}
		}
#ifdef HALO_GAME_BROWSER
		/* (a Gun Game, as each machine has it: every player's score, the
		weapon of their level and the weapons they hold, for
		tools/test_gun_game_match.py) */
		if (game_mode_gun_game_levels() > 0)
		{
			struct data_iterator iterator;
			struct player_datum *player;

			data_iterator_new(&iterator, player_data);
			while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			{
				struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
				long wanted = game_mode_gun_game_weapon(iterator.datum_index);
				long held = NONE;
				short slot, count = 0;

				if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
					continue;
				for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
				{
					if (unit->unit.weapon_object_indices[slot] == NONE)
						continue;
					count++;
					held = weapon_get(unit->unit.weapon_object_indices[slot])->definition_index;
				}
				platform_log("network test: gun game: tick %ld player %ld score %ld of %ld level's weapon \"%s\" holds %d: \"%s\"",
					game_time_get(), (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index),
					game_engine_slayer_player_score(iterator.datum_index), game_mode_gun_game_levels(),
					wanted != NONE ? tag_get_name(wanted) : "none", (int)count,
					held != NONE ? tag_get_name(held) : "nothing");
			}
		}
		/* (an Infection game, as each machine has it: the round's phase and
		every player's role, team, score and speed, and whether a living one
		holds a skull, for tools/test_infection_match.py) */
		{
			struct data_iterator iterator;
			struct player_datum *player;
			long phase = 0, score = 0;

			data_iterator_new(&iterator, player_data);
			while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			{
				long role = game_mode_infection_report(iterator.datum_index, &phase, &score);
				struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
				long ball = get_ball_definition_index();
				short slot, weapons = 0, skulls = 0;

				if (role == NONE)
					break;
				for (slot = 0; unit && slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
				{
					if (unit->unit.weapon_object_indices[slot] == NONE)
						continue;
					weapons++;
					skulls += weapon_get(unit->unit.weapon_object_indices[slot])->definition_index == ball;
				}
				platform_log("network test: infection: tick %ld phase %ld player %ld role %ld team %ld score %ld speed %.2f "
					"%s weapons %d skulls %d shields %.2f slayer %ld teams %ld %ld left %ld",
					game_time_get(), phase, (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index), role,
					(long)player->team_index, score, player->speed_multiplier,
					unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ? "alive" : "dead", (int)weapons,
					(int)skulls, unit ? unit->object.maximum_shield_vitality : 0.0f,
					game_engine_slayer_player_score(iterator.datum_index),
					game_engine_slayer_team_score(0), game_engine_slayer_team_score(1),
					game_variant_options_get()->time_limit * 60L * TICKS_PER_SECOND - game_mode_time_played());
			}
		}
		/* (the teams' scores in a Bomb game, as each machine has them) */
		if (game_engine_bomb_round() > 0)
		{
			long bomb_index = game_engine_bomb_weapon();
			long carrier = NONE;
			struct data_iterator iterator;
			struct player_datum *player;

			data_iterator_new(&iterator, player_data);
			while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			{
				if (bomb_index != NONE && player->unit_index != NONE && unit_has_weapon(player->unit_index, bomb_index))
					carrier = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
			}
			platform_log("network test: bomb: tick %ld red %ld blue %ld round %ld carrier %ld", game_time_get(),
				game_engine_bomb_team_score(0), game_engine_bomb_team_score(1), game_engine_bomb_round(), carrier);
		}
		/* (debug.network_test_bomb_throw: the joining machine's player, the
		last, holds the trigger through each interval's first four seconds:
		the bomb it stands on is picked up with the trigger down, thrown
		down, picked up again) */
		if (network_test.bomb_throw && network_test.bomb_interval > 0.0f && network_test.mode == _network_test_join)
		{
			long interval = MAX(TICKS_PER_SECOND * 5, (long)(network_test.bomb_interval * TICKS_PER_SECOND));
			long phase = game_time_get() % interval;
			boolean hold = game_time_get() >= interval && phase < 4 * TICKS_PER_SECOND;

			test_input_hold_fire(hold);
			if (hold)
				platform_log("network test: bomb: the last player holds the trigger");
		}
		if (network_test.bomb_interval > 0.0f && game_engine_bomb_round() > 0)
		{
			long interval = MAX(TICKS_PER_SECOND * 5, (long)(network_test.bomb_interval * TICKS_PER_SECOND));
			long phase = game_time_get() % interval;

			if (game_time_get() >= interval && phase < TICKS_PER_SECOND)
				network_test_bomb(FALSE);
			if (!network_test.bomb_keep && game_time_get() >= interval && phase >= 3 * TICKS_PER_SECOND &&
				phase < 4 * TICKS_PER_SECOND)
			{
				network_test_bomb(TRUE);
			}
		}
#endif
		if (network_test.fall_interval > 0.0f)
		{
			long interval = MAX(TICKS_PER_SECOND * 5, (long)(network_test.fall_interval * TICKS_PER_SECOND));

			if (game_time_get() >= interval && game_time_get() % interval < TICKS_PER_SECOND)
				network_test_fall();
		}
#ifdef HALO_GAME_BROWSER
		if (network_test.vehicle_kill_time > 0.0f)
		{
			long when = (long)(network_test.vehicle_kill_time * TICKS_PER_SECOND);

			if (network_test.mode == _network_test_host && game_time_get() >= when && !network_test.vehicle_killed)
			{
				network_test.vehicle_killed = TRUE;
				network_test_vehicle_kill(TRUE);
			}
			else if (game_time_get() > when && game_time_get() >= network_test.vehicle_log_tick)
			{
				network_test.vehicle_log_tick = game_time_get() + TICKS_PER_SECOND;
				network_test_vehicle_kill(FALSE);
			}
		}
#endif
		network_test_place();
		if (network_test.camouflage_time > 0.0f)
			network_test_camouflage();
		if (network_test.mode == _network_test_host && network_test.flip_time > 0.0f)
		{
			long flip_tick = (long)(network_test.flip_time * TICKS_PER_SECOND);

			/* (once a game: a new game's time is behind the tick it was done at) */
			if (game_time_get() < flip_tick)
				network_test.flip_game_tick = 0;
			else if (!network_test.flip_game_tick)
			{
				network_test.flip_game_tick = game_time_get();
				network_test_flip();
			}
		}
		if (network_test.mode == _network_test_host && network_test.vehicle_time > 0.0f)
		{
			long enter_time = (long)(network_test.vehicle_time * TICKS_PER_SECOND);

			if (game_time_get() >= enter_time && game_time_get() - enter_time < TICKS_PER_SECOND)
				network_test_vehicle(TRUE);
			if (game_time_get() >= enter_time + 15 * TICKS_PER_SECOND &&
				game_time_get() - enter_time - 15 * TICKS_PER_SECOND < TICKS_PER_SECOND)
			{
				network_test_vehicle(FALSE);
			}
		}
		/* ... and 20 seconds on, the last player getting in as a player does:
		at the entrance, the button held for three seconds */
		if (network_test.vehicle_time > 0.0f)
		{
			long approach_time = (long)(network_test.vehicle_time * TICKS_PER_SECOND) + 20 * TICKS_PER_SECOND;

			if (game_time_get() >= approach_time && game_time_get() - approach_time < TICKS_PER_SECOND)
				network_test_vehicle_approach();
			if (network_test.mode == _network_test_join && network_test.pickup_time <= 0.0f)
			{
				test_input_hold_action(game_time_get() >= approach_time + TICKS_PER_SECOND &&
					game_time_get() < approach_time + 4 * TICKS_PER_SECOND);
			}
		}
		/* debug.network_test_enemy_entry: the first player drives, the last
		gets in beside them 5 seconds on (the button held for six), and
		8 seconds after that every machine says where the last player is */
		if (network_test.enemy_entry_time > 0.0f)
		{
			long drive_time = (long)(network_test.enemy_entry_time * TICKS_PER_SECOND);
			long approach_time = drive_time + 5 * TICKS_PER_SECOND;
			long result_time = approach_time + 8 * TICKS_PER_SECOND;

			if (network_test.mode == _network_test_host && game_time_get() >= drive_time &&
				game_time_get() - drive_time < TICKS_PER_SECOND)
			{
				network_test_enemy_entry_drive();
			}
			/* (again 2 and 4 seconds on while the last player is still out: a
			stand that slid off the entrance) */
			if ((game_time_get() >= approach_time && game_time_get() - approach_time < TICKS_PER_SECOND) ||
				(network_test.enemy_entry_vehicle != NONE &&
					((game_time_get() >= approach_time + 2 * TICKS_PER_SECOND &&
						game_time_get() - approach_time - 2 * TICKS_PER_SECOND < TICKS_PER_SECOND) ||
					(game_time_get() >= approach_time + 4 * TICKS_PER_SECOND &&
						game_time_get() - approach_time - 4 * TICKS_PER_SECOND < TICKS_PER_SECOND))))
			{
				network_test_enemy_entry_approach();
			}
			if (network_test.mode == _network_test_join)
			{
				test_input_hold_action(game_time_get() >= approach_time + TICKS_PER_SECOND &&
					game_time_get() < approach_time + 7 * TICKS_PER_SECOND);
			}
			if (game_time_get() >= result_time && game_time_get() - result_time < TICKS_PER_SECOND)
				network_test_enemy_entry_result();
		}
		/* debug.network_test_pause: the first player's pause menu opened
		that many seconds in, as START opens it (to see it) */
		if (network_test.pause_time > 0.0f && !network_test.paused &&
			game_time_get() >= (long)(network_test.pause_time * TICKS_PER_SECOND))
		{
			network_test.paused = TRUE;
			platform_log("network test: the pause menu opens");
			ui_widget_load_by_name_or_tag(network_test.local_players > 1 ?
				"ui\\shell\\multiplayer_game\\pause_game\\2p_pause_game" :
				"ui\\shell\\multiplayer_game\\pause_game\\1p_pause_game", NONE, NULL, 0, NONE, NONE, NONE);
		}
#ifdef HALO_GAME_BROWSER
		/* debug.network_test_moderate: the host's Moderation action on its
		first other player, as the pause menu's MODERATION takes it */
		if (network_test.mode == _network_test_host && network_test.moderate[0] && !network_test.moderated &&
			game_time_get() >= (long)(network_test.moderate_time * TICKS_PER_SECOND))
		{
			extern boolean moderation_screen_test_act(char const *action, char *status, long status_size);
			char status[128];

			network_test.moderated = TRUE;
			if (moderation_screen_test_act(network_test.moderate, status, sizeof(status)))
				platform_log("network test: moderation %s: %s", network_test.moderate, status);
			else
				platform_log("network test: moderation %s: not taken", network_test.moderate);
		}
#endif
		/* debug.network_test_team_change: every so often a player of each
		machine asks to change teams, as the pause menu's CHANGE TEAMS does
		(team_change.c); the joining machine's half an interval later */
		if (network_test.team_change_interval > 0.0f && game_engine_can_score())
		{
			static long asked_period = 0;
			long interval = MAX(1, (long)(network_test.team_change_interval * TICKS_PER_SECOND));
			long offset = network_test.mode == _network_test_join ? interval / 2 : 0;
			long period = MAX(0, game_time_get() - offset) / interval;

			if (period < asked_period)
				asked_period = period;
			if (period > asked_period)
			{
				asked_period = period;
				extern boolean team_change_ask(short local_player_index);

				/* (split screen: each player in turn) */
				platform_log("network test: player %d asks to change teams",
					(int)(period % network_test.local_players) + 1);
				team_change_ask((short)(period % network_test.local_players));
			}
		}
		/* debug.network_test_kill: the host kills the last player every so
		often, to test deaths and respawns reaching the clients (a dedicated
		server's watch too) */
		if ((network_test.mode == _network_test_host || network_test.mode == _network_test_watch) &&
			network_test.kill_interval > 0.0f &&
			game_time_get() % MAX(1, (long)(network_test.kill_interval * TICKS_PER_SECOND)) < TICKS_PER_SECOND)
		{
			struct data_iterator iterator;
			struct player_datum *player;
			struct player_datum *last = NULL;

			struct player_datum *first = NULL;
			long first_index = NONE;

			data_iterator_new(&iterator, player_data);
			while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			{
				if (!first)
				{
					first = player;
					first_index = iterator.datum_index;
				}
				last = player;
			}
			HALO2(if (getenv("HALO_H2_TEST_KILL_ALL") && first && first->unit_index != NONE) { struct data_iterator h2_iterator; struct player_datum *h2_player; data_iterator_new(&h2_iterator, player_data); while ((h2_player = (struct player_datum *)data_iterator_next(&h2_iterator)) != NULL) if (h2_player != first && h2_player != last && h2_player->unit_index != NONE) { platform_log("network test: the first player kills player %ld too", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(h2_iterator.datum_index)); damage_kill_object_for_player(h2_player->unit_index, first_index); } }) if (last && last != first && last->unit_index != NONE && first->unit_index != NONE)
			{
				/* killed by the first player: a kill that scores */
				platform_log("network test: the first player kills the last");
				network_test_kill(last->unit_index, first_index);
				/* and picks up a weapon lying about, and two grenades of each kind */
				{
					struct object_iterator objects;
					struct unit_datum *unit = unit_get(first->unit_index);
					long held_index = unit->unit.weapon_object_indices[0];
					long held_definition_index = held_index != NONE ? weapon_get(held_index)->definition_index : NONE;

					object_iterator_new(&objects, _object_mask_weapon, 0);
					while (object_iterator_next(&objects))
					{
						struct weapon_datum *weapon = weapon_get(objects.index);

						if (weapon->object.parent_object_index == NONE &&
							weapon->definition_index != held_definition_index)
						{
							if (unit_add_weapon_to_inventory(first->unit_index, objects.index, TRUE))
								platform_log("network test: the first player picks up a weapon");
							break;
						}
					}
					unit->unit.grenade_counts[0] = 2;
					unit->unit.grenade_counts[1] = 2;
				}
			}
		}
	}

	/* the next game of the list: once the scores have been shown a while,
	the host's button (the bots may press it first) */
	if (network_test.mode == _network_test_host && network_test.started && game_engine_running() &&
		!main_menu_loaded && !game_engine_can_score())
	{
		network_test.game_over = TRUE;
		if (game_engine_showing_postgame() && global_network_game_server_get())
		{
			network_test.postgame_seconds += seconds;
			if (network_test.postgame_seconds >= 3.0f && network_test_variant(network_test.variant_index + 1, NULL, 0))
			{
				network_test.postgame_seconds = 0.0f;
				network_game_server_reset_to_pregame(global_network_game_server_get());
			}
		}
	}
	/* (a joining machine's player: the other team again in the next game's
	lobby, whose variant may have teams where the last had none) */
	if (network_test.mode == _network_test_join && network_test.team_set && game_engine_running() &&
		!main_menu_loaded && !game_engine_can_score())
	{
		network_test.game_over = TRUE;
	}
	if (network_test.mode == _network_test_join && network_test.game_over && main_menu_loaded)
	{
		network_test.game_over = FALSE;
		network_test.team_set = FALSE;
		network_test.joined_seconds = 0.0f;
	}
	/* ... back in the lobby, set up as the first was */
	if (network_test.mode == _network_test_host && network_test.game_over && main_menu_loaded)
	{
		network_test.game_over = FALSE;
		network_test.postgame_seconds = 0.0f;
		if (network_test_variant(network_test.variant_index + 1, NULL, 0))
		{
			network_test.variant_index++;
			/* (the list's next map; its last for the games past them) */
			if (network_test.map_entry + 1 < network_test_map_count())
				network_test.map_entry++;
			network_test.started = FALSE;
			/* (and its start, if the lobby holds it, asked again as the
			first game's was: a team game waits for a player on each team) */
			network_test.played = FALSE;
			network_test.map_set = FALSE;
			network_test.setup_seconds = 0.0f;
			network_test.menu_seconds = 0.0f;
			/* (as picking the next game's map does: the scores' map choice
			holds the countdown) */
			if (global_network_game_server_get())
				network_game_server_pause_countdown(global_network_game_server_get(), FALSE);
			/* a join that arrived as the last game ended would refuse every
			later one, the server holding it behind the queued player */
			network_game_server_port_clear_queued_players(global_network_game_server_get());
			platform_log("network test: the next game");
		}
	}

	/* The real menu waits for profile enumeration before accepting input.
	Starting a lobby sooner can block its join on the profile mutex. */
	if (!main_menu_loaded || filesystem_check_thread_is_active())
		return;
	/* the intro movie skipped first, as a button press does: the movie
	holds the texture cache's spare memory, which starting the map
	takes too (texture_cache_steal_memory's assertion) */
	if (bink_playback_in_progress())
	{
		bink_playback_stop();
		network_test.menu_seconds = 0.0f;
		platform_log("network test: skipped the movie");
		return;
	}
	network_test.menu_seconds += seconds;
	/* (the main menu settling first) */
	if (network_test.menu_seconds < 2.0f)
		return;

	switch (network_test.mode)
	{
	case _network_test_host:
		if (!network_test.set_up)
		{
			char map[128];

			network_test.set_up = TRUE;
			network_test.map_entry = 0;
			/* (a rotation with no map installed here isn't started) */
			if (!network_test_playable_map(map, sizeof(map)))
			{
				platform_log("network test: not hosted: none of the maps %s is installed here", network_test.map_name);
				exit(2);
			}
			main_set_multiplayer_map_name(map);
			if (network_test.local)
			{
				/* as Multiplayer, Split Screen does (split_screen_game_initialize),
				on the split screen lobby the menus open */
				ui_widgets_close_all();
				dispose_global_network_game_server();
				dispose_global_network_game_client();
				network_game_accept_remote_connections(FALSE);
				game_engine_playlist_initialize();
				if (create_global_network_game_server())
				{
					game_engine_playlist_begin();
					game_connection_set(_game_connection_network_server);
				}
				if (!global_network_game_client_get())
					create_global_network_game_client();
				ui_widget_load_by_name_or_tag(
					"ui\\shell\\main_menu\\multiplayer_type_select\\split_screen\\pregame\\splitscreen_pregame_wrapper_normal",
					NONE, NULL, NONE, NONE, NONE, NONE);
				platform_log("network test: a local game on %s", map);
			}
			else
			{
				/* (a map pack's own menus, SPV3's, have no lobby screen for the
				fast setup to open, and it went back to the main menu without a
				server: the server is made as it makes it, without the screen,
				which the test doesn't need) */
				if (tag_loaded(UI_WIDGET_DEFINITION_TAG,
					"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen") != NONE)
				{
					player_ui_fast_setup_network_server();
#ifdef HALO_HALO2
					/* (Halo 2's menu's Split Screen: this machine's players
					alone, as the server made without the lobby) */
					if (network_test.request_local)
						network_game_accept_remote_connections(FALSE);
#endif
				}
				else if (network_test_server_without_lobby())
				{
					platform_log("network test: these menus have no lobby screen; hosted without one");
				}
				platform_log("network test: hosting %s", map);
			}
			/* (tests: HALO_NETWORK_TEST_SPLITSCREEN=1 makes the hosted game a
			split screen one - no remote machines -, the multiplayer bots'
			game, mpbots_lobby.c) */
			if (getenv("HALO_NETWORK_TEST_SPLITSCREEN") && atoi(getenv("HALO_NETWORK_TEST_SPLITSCREEN")))
			{
				void network_game_accept_remote_connections(boolean accept_remote_connections);

				network_game_accept_remote_connections(FALSE);
				platform_log("network test: the game is a split screen one (no remote machines)");
			}
			/* (a server that could not be made, its port taken by another
			copy or program: said, and the test stopped. Waiting left the
			menus up until the test's time limit, and a scripted player
			there wandered into them) */
			if (!global_network_game_server_get())
			{
				platform_log("network test: not hosted: its server could not be made (the port taken by another copy?)");
				exit(2);
			}
		}
		else if (!network_test.started)
		{
			network_test.setup_seconds += seconds;
			/* the map (fast setup clears it), and a player for controller 1, as
			pressing A in the lobby adds one */
			if (!network_test.map_set && (network_test.menu_request || network_test.setup_seconds >= 1.0f) && global_network_game_server_get())
			{
				char path[128];
				char variant_name[64];
				struct game_variant variant;
#ifdef HALO_GAME_BROWSER
				struct game_variant_options file_options;
				byte file_modes[16];
#endif

				/* (a level of its own path, else a multiplayer map's name;
				one not installed here skipped) */
				if (!network_test_playable_map(path, sizeof(path)))
				{
					platform_log("network test: not hosted: none of the maps %s is installed here", network_test.map_name);
					exit(2);
				}
				network_test_variant(network_test.variant_index, variant_name, sizeof(variant_name));
				if (!strcmp(variant_name, "coop"))
				{
					/* (the Map screen's co-op: menu_functions.c) */
					extern boolean ui_widget_port_cooperative_level_choose(char const *map_name, short difficulty);
					extern boolean ui_widget_port_mcc_cooperative_level_choose(char const *map_name, short difficulty);

					/* Exercise the same independent MCC route as its campaign menu. */
					if (!(mcc_level_name(path) ?
						ui_widget_port_mcc_cooperative_level_choose(path, _game_difficulty_level_normal) :
						ui_widget_port_cooperative_level_choose(path, _game_difficulty_level_normal)))
					{
						/* (and the test stopped: started, the game had no map
						set, and loading none halted) */
						platform_log("network test: not hosted: %s is not a campaign level, for co-op", path);
						exit(2);
					}
					platform_log("network test: game %d, co-op", network_test.variant_index + 1);
				}
				else
				{
					/* (a map the menus refuse a hosted game, one on Chupathingy
					maps' blacklist: said, and the game quit, as the menus' list
					would stay) */
					{
						extern boolean cache_files_map_host_refused(char const *map_name, char *message, long size);
						extern void map_repo_game_refresh_wait(int milliseconds);
						char refused[320];

						/* (the repository's answer in, or ten seconds given it) */
						map_repo_game_refresh_wait(10000);
						if (cache_files_map_host_refused(path, refused, sizeof(refused)))
						{
							platform_log("network test: not hosted: %s", refused);
							exit(2);
						}
					}
					network_game_server_change_map_name(global_network_game_server_get(), path);
					/* the variant, as picking the game settings does */
					variant = *game_engine_get_variant_by_name(&variant, variant_name);
#ifdef HALO_GAME_BROWSER
					/* ("file:<name>": the save folder's game type file
					gametypes/<name>.toml, with its PC and further options,
					given once the variant is below) */
					if (!strncmp(variant_name, "file:", 5) &&
						!gametype_files_read_game(variant_name + 5, &variant, &file_options, file_modes))
					{
						platform_log("network test: no game type file %s", variant_name + 5);
						exit(2);
					}
#endif
#ifdef HALO_HALO2
					/* (Halo 2 mode: Halo 2's menu asks for Juggernaut, which the names
					above don't hold - it came back an empty variant, a game with no
					game engine, "playing to 0", no score: this engine's own built-in
					Juggernaut. h2_rules.c then gives it MCC's 2-on-1 numbers. Halo 3
					mode's is among the names, with Halo 3's times) */
					boolean halo3_mode_active(void);

					if (halo2_mode_active() && !halo3_mode_active() && !strcmp(variant_name, "juggernaut"))
					{
						struct game_variant *build_game_variant_juggernaut(struct game_variant *variant);

						build_game_variant_juggernaut(&variant);
					}
#endif
					platform_log("network test: game %d, %s", network_test.variant_index + 1, variant_name);
					/* debug.network_test_score: a short game, to test the next */
					if (network_test.score_to_win > 0)
						variant.universal_variant.score_to_win = network_test.score_to_win;
					player_ui_set_game_variant(&variant);
#ifdef HALO_GAME_BROWSER
					if (!strncmp(variant_name, "file:", 5))
					{
						player_ui_set_game_variant_options(&file_options);
						player_ui_set_game_mode_options(file_modes);
					}
					/* (a game modes layer built-in: its PC options and further
					options too, as choosing it in the menus gives them) */
					{
						long builtin = game_mode_builtin_named(variant_name);

						if (builtin != NONE)
						{
							struct game_variant_options options;
							byte modes[16];

							game_mode_builtin_options(builtin, &variant, &options, modes);
							player_ui_set_game_variant_options(&options);
							player_ui_set_game_mode_options(modes);
						}
					}
#endif
					network_game_server_change_game_variant(global_network_game_server_get(), &variant);
				}
				network_test.map_set = TRUE;
			}
			if (!network_test.player_added && (network_test.menu_request ? network_test.map_set : network_test.setup_seconds >= 2.0f) &&
				global_network_game_client_get())
			{
				network_test.player_added = network_game_client_add_player(global_network_game_client_get(), 0);
				if (network_test.player_added)
					network_test.local_players_added = 1;
			}
			/* (split screen: the other controllers' players, a second on in
			turn, as pressing A on each does) */
			if (network_test.player_added && network_test.local_players_added < network_test.local_players &&
				network_test.setup_seconds >= 2.0f + network_test.local_players_added &&
				global_network_game_client_get() &&
				network_game_client_add_player(global_network_game_client_get(), network_test.local_players_added))
			{
				platform_log("network test: split screen player %d added", network_test.local_players_added + 1);
				network_test.local_players_added++;
			}
			/* (a split screen: its players on both teams, for a team game) */
			if (network_test.local_players > 1 && network_test.local_players_added == network_test.local_players &&
				network_test.setup_seconds >= network_test.start_delay - 1.0f && !network_test.team_set)
			{
				network_test.team_set = network_game_client_split_teams();
			}
			/* (and not before the map and the game variant are set: a host
			whose server could not be made started the fast setup's game, of
			no game type, where the players spawn with no weapons or
			grenades; it now stops, above) */
			/* (debug.network_test_lobby_map: the host's second map, picked once
			another machine is in the lobby; the start waits its delay again) */
			if (network_test.map_set && network_test.lobby_map[0] && !network_test.lobby_map_set &&
				global_network_game_server_get() &&
				network_game_server_machine_count(global_network_game_server_get()) >= 2 &&
				(network_test.lobby_seconds += seconds) >= 10.0f)
			{
				network_test.lobby_map_set = TRUE;
				main_set_multiplayer_map_name(network_test.lobby_map);
				network_game_server_change_map_name(global_network_game_server_get(), network_test.lobby_map);
				platform_log("network test: the lobby's map changed to %s", network_test.lobby_map);
				network_test.setup_seconds = 0.0f;
			}
			/* (debug.network_test_enemy_entry_rule: the host hosts the rule,
			on for every round, as a dedicated server's override does: 45
			advertised, the round's bit, and the admission) */
			if (network_test.enemy_entry_rule && !network_test.enemy_entry_rule_set && global_network_game_server_get() &&
				network_test.map_set)
			{
				network_test.enemy_entry_rule_set = TRUE;
				opence_wire_host_configure(1, 1, 1);
				platform_log("network test: enemy vehicle entry on for the round");
			}
			if (network_test.setup_seconds >= network_test.start_delay && network_test.map_set &&
				(!network_test.lobby_map[0] || network_test.lobby_map_set))
			{
				network_test.started = TRUE;
				network_test.setup_seconds = 0.0f;
				network_game_client_request_immediate_start();
				platform_log("network test: starting the game");
			}
		}
		/* (a start the lobby held, as a Bomb game's does while a machine's
		Delta handshake is under way, is asked again, as a player would
		press it again) */
		else if (!network_test.played && global_network_game_server_get())
		{
			network_test.setup_seconds += seconds;
			if (network_test.setup_seconds >= 5.0f)
			{
				extern boolean server_needs_more_teams(struct network_game_server *server);

				network_test.setup_seconds = 0.0f;
				/* (a team game the lobby holds for want of a team: the
				host's player takes the other team from the client's, as a
				player would; an OpenCE client's player may end up on the
				host's team after its own team change) */
				if (server_needs_more_teams(global_network_game_server_get()) && network_game_client_set_team(NONE))
					platform_log("network test: the host's player changes team, for a team on each side");
				network_game_client_request_immediate_start();
				platform_log("network test: starting the game again");
			}
		}
		break;
	case _network_test_join:
		if (!network_test.set_up)
		{
			network_test.set_up = TRUE;
			dispose_global_network_game_client();
			dispose_global_network_game_server();
			if (create_global_network_game_client())
			{
				game_connection_set(_game_connection_network_client);
				/* (the player joined to multiplayer first, as a player picking
				their profile: the pregame screen then asks for them every
				frame until they are in the settings) */
				{
					short controller;

					for (controller = 0; controller < network_test.local_players; controller++)
						player_ui_local_player_joined_multiplayer_game(controller);
				}
				platform_log("network test: searching for games");
			}
		}
		/* (debug.network_test_preview: a game under way looked at first, its
		players as its host's roster preview says them) */
		else if (!network_test.joined && network_test.preview_seconds < network_test.preview_time)
		{
			static struct opence_wire_preview_roster roster;

			network_test.preview_seconds += seconds;
			if (network_game_client_first_game_preview(&roster) && !network_test.preview_logged)
			{
				short pages = (short)((roster.total + OPENCE_WIRE_PREVIEW_ROWS - 1) / OPENCE_WIRE_PREVIEW_ROWS);
				short index, loaded = 0;

				for (index = 0; index < pages; index++)
					loaded = (short)(loaded + (roster.loaded[index] != 0));
				if (loaded == pages)
				{
					network_test.preview_logged = TRUE;
					platform_log("network test: the host's roster preview: %d players, %d on Red, %d minutes", (int)roster.total,
						(int)roster.red, (int)roster.minutes);
					for (index = 0; index < roster.total && index < OPENCE_WIRE_PREVIEW_PLAYERS; index++)
					{
						char name[OPENCE_WIRE_PREVIEW_NAME + 1];
						short i;

						for (i = 0; i < OPENCE_WIRE_PREVIEW_NAME; i++)
						{
							unsigned short c = roster.rows[index].name[i];

							name[i] = (char)(c >= ' ' && c < 0x7F ? c : c ? '?' : 0);
						}
						name[OPENCE_WIRE_PREVIEW_NAME] = 0;
						platform_log("network test: preview row %d: %s, %s, %d ms%s", (int)index, name,
							roster.rows[index].blue ? "Blue" : "Red", (int)roster.rows[index].ping,
							index == roster.host ? ", the host's" : "");
					}
				}
			}
		}
		else if (!network_test.joined && network_test_join_game())
		{
			network_test.joined = TRUE;
			ui_widgets_close_all();
			ui_widget_load_by_name_or_tag(
				"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen",
				NONE, NULL, NONE, NONE, NONE, NONE);
			platform_log("network test: joining");
		}
		else if (network_test.joined && !network_test.player_added)
		{
			network_test.joined_seconds += seconds;
			if (network_test.joined_seconds >= 3.0f && global_network_game_client_get())
			{
				network_test.player_added = TRUE;
				/* (a map pack's own menus, SPV3's, have no pregame screen to
				ask for the players: they are added as it adds them) */
				if (tag_loaded(UI_WIDGET_DEFINITION_TAG,
					"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen") == NONE)
				{
					short controller;

					for (controller = 0; controller < network_test.local_players; controller++)
					{
						if (network_game_client_add_player(global_network_game_client_get(), controller))
							network_test.local_players_added++;
					}
					platform_log("network test: these menus have no lobby screen; %d player(s) added without one",
						network_test.local_players_added);
				}
				/* (the probe: as OpenCE's client asks for a package it lacks,
				in the lobby; the host's answer is in its log and ours) */
				if (network_test.mcc_request && !network_test.mcc_requested)
				{
					network_test.mcc_requested = TRUE;
					if (!network_distributed_mcc_share_request("mcc_maps\\probe\\probe"))
						platform_log("network test: the MCC package request was not sent (no MCC messages at this number)");
				}
			}
		}
		/* (the other team from the host's player: a team game needs both) */
		else if (network_test.player_added && !network_test.team_set)
		{
			network_test.joined_seconds += seconds;
			/* (HALO_NETWORK_TEST_JOIN_TEAM: that team instead, 0 or 1) */
			if (network_test.joined_seconds >= 5.0f)
			{
				char const *join_team = getenv("HALO_NETWORK_TEST_JOIN_TEAM");

				/* (a split screen joining a host with no player of its own, a
				dedicated server: its players on both teams) */
				if (network_test.local_players > 1 && !join_team)
					network_test.team_set = network_game_client_split_teams();
				else
					network_test.team_set = network_game_client_set_team(join_team ? (char)atoi(join_team) : NONE);
			}
		}
		break;
	}
}

#else

#include "cseries.h"

/* (the main loop's call, answered with nothing) */
void network_test_update(
	boolean main_menu_loaded,
	real seconds)
{
	return;
}

#endif /* HALO_CONSOLE_NO_NETWORK_TEST */

#ifdef HALO_HALO2
/* ---------- Halo 2 mode's own front end (port/linux/game/halo2/h2_menu.c)

Last in the file, so that a build without the mode compiles it line for
line as before. Halo 2's menu starts its games through this test's host:
a game on `map` with `variant` hosted at once, its lobby left to the
player - Halo 2's lobby drawn over this engine's, its START GAME starting
it, none before. Split screen and system link games both host one here
(Halo 2 mode plays offline: no game is joined from elsewhere) */
void network_test_request(char const *map, char const *variant, int local)
{
	network_test.checked = TRUE;
	network_test.mode = _network_test_host;
	network_test.set_up = FALSE;
	network_test.menu_seconds = 0.0f;
	network_test.setup_seconds = 0.0f;
	network_test.started = FALSE;
	network_test.map_set = FALSE;
	network_test.player_added = FALSE;
	network_test.game_over = FALSE;
	network_test.start_delay = 1.0e9f;
	network_test.menu_request = TRUE;
	network_test.request_local = local != 0;
	network_test.variant_index = 0;
	network_test.map_entry = 0;
	if (network_test.local_players < 1)
		network_test.local_players = 1;
	snprintf(network_test.map_name, sizeof(network_test.map_name), "%s", map);
	snprintf(network_test.variant_name, sizeof(network_test.variant_name), "%s", variant && variant[0] ? variant : "slayer");
	platform_log("network test: %s:%s:%s asked for (Halo 2's menu)", local ? "local" : "host", map, network_test.variant_name);
}

/* (Halo 2's XBOX LIVE: Quickmatch while matchmaking is down, and a code
typed) no game joined here; a listed game is joined by its invite instead
(h2_menu.c, halo2_mode_join_invite) */
void network_test_request_join_public(void)
{
	platform_log("network test: Halo 2's Xbox Live: Halo 2 mode plays offline");
}

void network_test_request_join_code(char const *code)
{
	(void)code;
	network_test_request_join_public();
}

void network_test_request_cancel(void)
{
	network_test.mode = _network_test_off;
	platform_log("network test: Halo 2's menu gave up its game");
}
#endif
