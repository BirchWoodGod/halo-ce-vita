/*
LUA_SAPP.C

The dedicated server's Lua scripts, written for SAPP's Lua API (lua_sapp.h):
what server mods made for Halo PC's and Custom Edition's servers (aLTis's
game modes, Chalwk's admin and game type scripts, anyone's own) run here as
they are, on the same runtime and sandbox as the game's Chimera scripts
(lua_scripting.c: Lua 5.4, a second a call, 20 ms a tick, 64 MB, no C
modules, no package paths, no io but a jailed data folder).

SAPP is closed; this is written from its public documentation and from what
public scripts do with it, and checked against Chalwk's list of SAPP 10.2.1's
API (SPCLib's reference/apis/sapp/sapp.lua, MIT, by Jericho Crosby). No part
of SAPP itself is used.

Where scripts are, in the server's data folder (the one holding maps/), as
SAPP lays them out beside its server:
  sapp\init.txt            commands run once the server first hosts (lua_load
                           and the like; SAPP's own settings it has no use
                           for are logged once and skipped)
  sapp\lua\<name>.lua      a script, loaded by lua_load <name>, kept loaded
                           across games until lua_unload <name>
  sapp\lua\                where require finds a script's modules (json.lua,
                           SPCLib's libraries)
  sapp\lua\data\<name>\    the script's own data folder: io.open's relative
                           paths are under it, and so is the server's
                           profile folder the scripts look up (sig_scan of
                           SAPP's path), so a script's bans, stats and
                           aliases are saved there and nowhere else
Nothing loads unless the server's operator names a script: the server runs
none by default.

Players are numbered as SAPP numbers them, 1 up: their place in the game's
player list plus one, as sv_players numbers them. Addresses a script is
given are Twiddlings' stand-ins (lua_twiddlings.h): reads and writes there are
moved from Halo PC's object and player layouts onto this game's, and anything
unknown is refused and logged once. Nothing a script writes is ever written
as it is.

What a script says (say, say_all, rprint, cprint, print, the log) has every
IP address but loopback taken out, wherever it shows (lua_redact). $ip gives
a player's real address to the script alone, so bans and alias lists work.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#if defined(HALO_LUA) && defined(HALO_SERVER)

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "cache/cache_files.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "items/weapons.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_server_manager.h"
#include "objects/object_types.h"
#include "objects/objects.h"
#include "physics/collision_usage.h"
#include "physics/collisions.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"

#include "../host/dedicated.h"

#include "lua_internal.h"
#include "lua_sapp.h"
#include "lua_twiddlings.h"
#include "script_rcon.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- what it needs of the server (port/linux/host) */

struct network_game *network_game_server_get_game(struct network_game_server *server);
long distributed_player_ping(short player_index);
long server_ce_player_ping(long player_index);
boolean server_ce_player(long machine_index, long controller_index, unsigned long *address);
boolean server_ce_tell(long machine_index, long controller_index, char const *text);
int server_ce_say(char const *text);
int chat_server_say(char const *text);
int chat_host_notice(int machine_index, char const *text);
boolean server_moderation_machine_profile(long machine_index, long local_player, char *handle, int handle_size,
	char const **platform, int *role);
boolean server_commands_execute_lua(char const *text, char *result, long result_size);
int team_change_move(long list_index, short team, char *text, int size);
void platform_log(char const *format, ...);
boolean player_handle_powerup(long player_index, short powerup_type, short duration);
boolean player_take_powerup(long player_index, long equipment_index);

/* ---------- constants */

#define SAPP_ROOT "d:\\sapp"
#define SAPP_SCRIPTS "d:\\sapp\\lua"
#define SAPP_INIT "d:\\sapp\\init.txt"
/* the API version this is (SAPP 10.2.1's), and the major one a script's
api_version must name */
#define SAPP_API_VERSION "1.12.0.0"
#define SAPP_API_MAJOR 1
#define SAPP_VERSION "10.2.1"
#define SAPP_MAXIMUM_TIMERS 64
#define SAPP_MAXIMUM_VARIABLES 64
#define SAPP_VARIABLE_NAME_LENGTH 32
#define SAPP_VARIABLE_VALUE_LENGTH 128
#define SAPP_MAXIMUM_PLAYERS 128
#define SAPP_OUTPUT_SIZE 2048
#define SAPP_INIT_LINES 256
/* a player's rprint lines a second, at most (a script printing a HUD each
tick to SAPP's console would flood a chat line) */
#define SAPP_RPRINT_PER_SECOND 3
/* the profile folder the server's path is answered with (lua_scripting.c's
LUA_VIRTUAL_PROFILE is under it, so io.open finds it in the data folder) */
#define SAPP_VIRTUAL_PROFILE "C:\\Users\\Player\\Documents\\My Games\\Halo CE"

/* SAPP's events, cb's names (all of SAPP 10.2.1's) */
enum sapp_event
{
	_sapp_alive,
	_sapp_area_enter,
	_sapp_area_exit,
	_sapp_assist,
	_sapp_betray,
	_sapp_camp,
	_sapp_chat,
	_sapp_command,
	_sapp_custom,
	_sapp_damage_application,
	_sapp_die,
	_sapp_echo,
	_sapp_game_end,
	_sapp_game_start,
	_sapp_join,
	_sapp_kill,
	_sapp_leave,
	_sapp_login,
	_sapp_map_reset,
	_sapp_object_spawn,
	_sapp_prejoin,
	_sapp_prespawn,
	_sapp_score,
	_sapp_snap,
	_sapp_spawn,
	_sapp_stick,
	_sapp_suicide,
	_sapp_team_switch,
	_sapp_tick,
	_sapp_vehicle_enter,
	_sapp_vehicle_exit,
	_sapp_warp,
	_sapp_weapon_drop,
	_sapp_weapon_pickup,
	number_of_sapp_events
};

static char const *const sapp_event_names[number_of_sapp_events] =
{
	"EVENT_ALIVE", "EVENT_AREA_ENTER", "EVENT_AREA_EXIT", "EVENT_ASSIST", "EVENT_BETRAY", "EVENT_CAMP", "EVENT_CHAT",
	"EVENT_COMMAND", "EVENT_CUSTOM", "EVENT_DAMAGE_APPLICATION", "EVENT_DIE", "EVENT_ECHO", "EVENT_GAME_END",
	"EVENT_GAME_START", "EVENT_JOIN", "EVENT_KILL", "EVENT_LEAVE", "EVENT_LOGIN", "EVENT_MAP_RESET",
	"EVENT_OBJECT_SPAWN", "EVENT_PREJOIN", "EVENT_PRESPAWN", "EVENT_SCORE", "EVENT_SNAP", "EVENT_SPAWN", "EVENT_STICK",
	"EVENT_SUICIDE", "EVENT_TEAM_SWITCH", "EVENT_TICK", "EVENT_VEHICLE_ENTER", "EVENT_VEHICLE_EXIT", "EVENT_WARP",
	"EVENT_WEAPON_DROP", "EVENT_WEAPON_PICKUP",
};

/* the events this server never raises: SAPP's own detectors and features
(aim snaps, camping, custom areas, cevent, command echoes), which it does not
have. Accepted, logged once */
static boolean const sapp_event_never_raised[number_of_sapp_events] =
{
	FALSE, TRUE, TRUE, FALSE, FALSE, TRUE, FALSE, FALSE, TRUE, FALSE, FALSE, TRUE, FALSE, FALSE, FALSE, FALSE, FALSE,
	TRUE, FALSE, FALSE, FALSE, FALSE, FALSE, TRUE, FALSE, TRUE, FALSE, FALSE, FALSE, FALSE, FALSE, TRUE, FALSE, FALSE,
};

/* ---------- types */

struct sapp_timer
{
	boolean used;
	long id;
	unsigned long delay;
	unsigned long due;
	char function[LUA_FUNCTION_NAME_LENGTH];
	/* its arguments (a table in the registry, by reference) */
	int arguments;
};

/* a SAPP script's own (struct lua_script's extension) */
struct sapp_script
{
	char callbacks[number_of_sapp_events][LUA_FUNCTION_NAME_LENGTH];
	struct sapp_timer timers[SAPP_MAXIMUM_TIMERS];
	long next_timer_id;
	/* lua_unload of itself while it runs: closed after */
	boolean unload;
	/* in its OnError (no other is called from there) */
	boolean in_error;
	/* its callbacks' calls and errors, for the log as it closes */
	unsigned long calls[number_of_sapp_events];
	unsigned long errors;
};

enum sapp_variable_type
{
	_sapp_variable_global_string,
	_sapp_variable_global_integer,
	_sapp_variable_global_float,
	_sapp_variable_player_string,
	_sapp_variable_player_integer,
	_sapp_variable_player_float,
	number_of_sapp_variable_types
};

/* a variable a script made (add_var), shared by every script as SAPP's are */
struct sapp_variable
{
	boolean used;
	char name[SAPP_VARIABLE_NAME_LENGTH];
	short type;
	char global[SAPP_VARIABLE_VALUE_LENGTH];
	char players[SAPP_MAXIMUM_PLAYERS][24];
};

/* what the server knew of a player as it last looked */
struct sapp_player
{
	boolean present;
	boolean joined;
	long machine_index;
	long handle;
	long unit_index;
	long vehicle_index;
	long weapons[4];
	long team_index;
	long score;
	short alive_ticks;
	/* kept from picking anything up (block_all_objects) and out of vehicles
	(block_all_vehicles) */
	boolean block_objects;
	boolean block_vehicles;
	/* rprint's lines this second, and when the second began */
	short rprint_count;
	unsigned long rprint_second;
	char last_rprint[64];
};

/* ---------- globals */

static struct
{
	boolean init_run;
	boolean game_running;
	boolean game_ended;
	/* SAPP's lua setting (lua 0 unloads every script) */
	boolean enabled;
	char msg_prefix[64];
	struct sapp_player players[SAPP_MAXIMUM_PLAYERS];
	struct sapp_variable variables[SAPP_MAXIMUM_VARIABLES];
	/* while an event runs: its own variables ($killer, $killed, $type,
	$index), else NONE */
	long event_killer;
	long event_killed;
	long event_type;
	long event_index;
	/* spawn_object's own objects (EVENT_OBJECT_SPAWN's sapp_spawning) */
	boolean spawning;
	/* the ticks since the game began ($ticks) */
	long game_start_tick;
	/* the object tags the game doesn't make this game (disable_object),
	and whether it makes no vehicles or no items of the map's at all */
	long disabled_tags[32];
	short disabled_tag_count;
	boolean no_vehicles;
	boolean no_objects;
	/* commands waiting after a w8 (execute_command_sequence) */
	struct
	{
		unsigned long due;
		long player;
		char text[256];
	} waiting[16];
	short waiting_count;
} sapp = { FALSE, FALSE, FALSE, TRUE, "", { { 0 } }, { { 0 } }, NONE, NONE, NONE, NONE, FALSE, 0 };

/* ---------- random numbers (the scripts' own: the game's are the game's) */

static unsigned long long sapp_random_state = 0x9E3779B97F4A7C15ULL;

static unsigned long sapp_random(
	void)
{
	if (sapp_random_state == 0x9E3779B97F4A7C15ULL)
		sapp_random_state ^= (unsigned long long)system_milliseconds() << 17;
	sapp_random_state ^= sapp_random_state << 13;
	sapp_random_state ^= sapp_random_state >> 7;
	sapp_random_state ^= sapp_random_state << 17;
	return (unsigned long)(sapp_random_state >> 33);
}

/* ---------- the scripts */

static struct sapp_script *sapp_extension(
	struct lua_script *script)
{
	return script && script->kind == _lua_script_sapp ? (struct sapp_script *)script->extension : NULL;
}

static struct sapp_script *sapp_of_state(
	lua_State *state)
{
	return sapp_extension(lua_script_from_state(state));
}

static int sapp_script_index(
	char const *name)
{
	int index;

	for (index = 0; index < lua_script_count; index++)
	{
		if (lua_scripts[index].kind == _lua_script_sapp && !_stricmp(lua_scripts[index].name, name))
			return index;
	}
	return -1;
}

/* a call into a script, its error logged and given to its OnError */
static int sapp_pcall(
	struct lua_script *script,
	int arguments,
	int results,
	char const *what)
{
	lua_State *state = script->state;
	int result = lua_script_pcall(state, arguments, results);

	if (result != LUA_OK)
	{
		struct sapp_script *sapp_script = sapp_extension(script);
		char const *message = lua_tostring(state, -1);
		char text[512];
		char where[LUA_SCRIPT_NAME_LENGTH + 64];

		if (sapp_script)
			sapp_script->errors++;

		snprintf(text, sizeof(text), "%s", message ? message : "(no message)");
		snprintf(where, sizeof(where), "%s (%s)", script->name, what);
		lua_log_error(state, where);
		if (sapp_script && !sapp_script->in_error && !script->stopped &&
			lua_getglobal(state, "OnError") == LUA_TFUNCTION)
		{
			sapp_script->in_error = TRUE;
			lua_pushstring(state, text);
			if (lua_script_pcall(state, 1, 0) != LUA_OK)
				lua_pop(state, 1);
			sapp_script->in_error = FALSE;
		}
		else
		{
			lua_pop(state, 1);
		}
	}
	return result;
}

static void sapp_script_closed(
	struct lua_script *script)
{
	struct sapp_script *sapp_script = sapp_extension(script);

	if (!sapp_script)
		return;
	{
		char text[1024];
		size_t length = 0;
		int event;

		text[0] = 0;
		for (event = 0; event < number_of_sapp_events && length < sizeof(text) - 48; event++)
		{
			if (sapp_script->calls[event])
				length += (size_t)snprintf(text + length, sizeof(text) - length, " %s=%lu",
					sapp_event_names[event] + 6, sapp_script->calls[event]);
		}
		lua_log("%s: callbacks called:%s; errors: %lu", script->name, text[0] ? text : " none", sapp_script->errors);
	}
	if (script->loaded && !script->stopped && lua_getglobal(script->state, "OnScriptUnload") == LUA_TFUNCTION)
		sapp_pcall(script, 0, 0, "OnScriptUnload");
	else
		lua_settop(script->state, 0);
	free(sapp_script);
	script->extension = NULL;
}

/* ---------- players */

static struct network_game *sapp_game(
	void)
{
	struct network_game_server *server = global_network_game_server_get();

	return server ? network_game_server_get_game(server) : NULL;
}

static long sapp_maximum_players(
	void)
{
	return MIN(SAPP_MAXIMUM_PLAYERS, HALO_PORT_MAXIMUM_NETWORK_PLAYERS);
}

/* the network player numbered so (1 up), or NULL */
static struct network_player *sapp_network_player(
	long number)
{
	struct network_game *game = sapp_game();
	struct network_player *player;

	if (!game || number < 1 || number > sapp_maximum_players())
		return NULL;
	player = &game->players[number - 1];
	return network_player_is_valid(player) ? player : NULL;
}

/* the player in the game numbered so, as a handle, or NONE */
static long sapp_player_handle(
	long number)
{
	long handle;
	struct player_datum *player;

	if (!sapp_network_player(number) || !game_time_initialized() || !player_data)
		return NONE;
	handle = twiddlings_player_by_list_index(number - 1);
	if (handle == NONE)
		return NONE;
	player = (struct player_datum *)datum_try_and_get(player_data, handle);
	return player && !player->quit_out_of_game ? handle : NONE;
}

static struct player_datum *sapp_player_datum(
	long number)
{
	long handle = sapp_player_handle(number);

	return handle == NONE ? NULL : (struct player_datum *)datum_get(player_data, handle);
}

/* a player's number by their handle, 0 for none */
static long sapp_number_of_handle(
	long handle)
{
	struct player_datum *player;

	if (handle == NONE || !player_data || !game_time_initialized())
		return 0;
	player = (struct player_datum *)datum_try_and_get(player_data, handle);
	if (!player || player->network_player_data.player_list_index < 0)
		return 0;
	return (long)player->network_player_data.player_list_index + 1;
}

static long sapp_check_number(
	lua_State *state,
	int argument)
{
	return (long)luaL_checkinteger(state, argument);
}

/* the player's living unit, or NONE */
static long sapp_player_unit(
	long number)
{
	struct player_datum *player = sapp_player_datum(number);
	struct unit_datum *unit;

	if (!player || player->unit_index == NONE)
		return NONE;
	unit = (struct unit_datum *)object_try_and_get(player->unit_index);
	if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		return NONE;
	return player->unit_index;
}

static void sapp_player_name(
	long number,
	char *name,
	size_t size)
{
	struct network_player *player = sapp_network_player(number);
	size_t index;

	name[0] = 0;
	if (!player || !size)
		return;
	for (index = 0; index < NUMBEROF(player->name) && player->name[index] && index + 1 < size; index++)
		name[index] = player_name_character_ascii(player->name[index]);
	name[index] = 0;
}

/* the player's machine's address (as the server's tables keep it: its
first byte the highest), 0 for none */
static unsigned long sapp_player_address(
	long number)
{
	struct network_player *player = sapp_network_player(number);
	unsigned long address = 0;

	if (!player)
		return 0;
	if (server_ce_player(player->machine_index, player->controller_index, &address))
		return address;
	return network_game_server_machine_address(player->machine_index);
}

/* SAPP's admin level: -1 none, 1 a moderator, 3 an admin, 4 the owner */
static long sapp_player_level(
	long number)
{
	struct network_player *player = sapp_network_player(number);
	char handle[64];
	char const *platform = NULL;
	int role = 0;

	if (!player || !server_moderation_machine_profile(player->machine_index, player->controller_index, handle,
		(int)sizeof(handle), &platform, &role))
	{
		return -1;
	}
	switch (role)
	{
	case 1: return 1;
	case 2: return 3;
	case 3: return 4;
	default: return -1;
	}
}

static unsigned long long sapp_hash64(
	char const *text,
	unsigned long long hash)
{
	while (*text)
	{
		hash ^= (unsigned char)*text++;
		hash *= 1099511628211ULL;
	}
	return hash;
}

/* SAPP's $hash (Halo PC's CD key's hash, 32 hex digits): here a hash of the
machine's hardware id, which stays the same for a player's copy; a Custom
Edition player's, of their address. Never the id itself */
static void sapp_player_hash(
	long number,
	char *text,
	size_t size)
{
	struct network_player *player = sapp_network_player(number);
	char source[128];
	char const *hardware_id;
	unsigned long address = 0;

	if (!player)
	{
		snprintf(text, size, "%s", "");
		return;
	}
	if (server_ce_player(player->machine_index, player->controller_index, &address))
	{
		snprintf(source, sizeof(source), "ce %lu", address);
	}
	else
	{
		hardware_id = network_game_server_machine_hardware_id(player->machine_index);
		if (hardware_id && hardware_id[0])
			snprintf(source, sizeof(source), "hw %s", hardware_id);
		else
			snprintf(source, sizeof(source), "address %lu", network_game_server_machine_address(player->machine_index));
	}
	snprintf(text, size, "%016llx%016llx", sapp_hash64(source, 1469598103934665603ULL),
		sapp_hash64(source, 0x84222325CBF29CE4ULL));
}

/* ---------- saying */

/* a script's text, as players and the log may see it: no address in it, no
SAPP console codes (|n |c |r |t at its start), printable */
static void sapp_clean_text(
	char const *given,
	char *text,
	size_t size)
{
	size_t index;

	while (given[0] == '|' && given[1] && strchr("ncrlt", given[1]))
		given += 2;
	snprintf(text, size, "%s", given);
	for (index = 0; text[index]; index++)
	{
		if ((unsigned char)text[index] < 0x20 && text[index] != '\t')
			text[index] = ' ';
		if (text[index] == '|' && text[index + 1] == 't')
		{
			text[index] = ' ';
			text[index + 1] = ' ';
		}
	}
	lua_redact(text, size);
}

/* a script's text as it goes to a player's scripts (rprint's line over
rcon: script_rcon.c): as the script wrote it, SAPP's codes and all, as
Custom Edition's rcon carries it, but printable ASCII and no address */
static void sapp_script_text(
	char const *given,
	char *text,
	size_t size)
{
	size_t index;

	snprintf(text, size, "%s", given);
	for (index = 0; text[index]; index++)
	{
		if ((unsigned char)text[index] < 0x20 || (unsigned char)text[index] > 0x7e)
			text[index] = (unsigned char)text[index] < 0x20 ? ' ' : '?';
	}
	lua_redact(text, size);
}

/* a line to one player: their chat, as the server's line (Chupathingy and
OpenCE players over the chat, Custom Edition players over theirs); FALSE if
their game cannot be told */
static boolean sapp_tell(
	long number,
	char const *text)
{
	struct network_player *player = sapp_network_player(number);

	if (!player || !text[0])
		return FALSE;
	if (server_ce_tell(player->machine_index, player->controller_index, text))
		return TRUE;
	return chat_host_notice(player->machine_index, text) != 0;
}

static void sapp_say_all(
	char const *text)
{
	if (!text[0])
		return;
	chat_server_say(text);
	server_ce_say(text);
}

/* the console's line (the server's log and its standard output) */
static void sapp_console(
	char const *text)
{
	platform_log("lua: %s", text);
}

/* say(player, message) */
static int sapp_lua_say(
	lua_State *state)
{
	long number = sapp_check_number(state, 1);
	char text[512], line[640];

	sapp_clean_text(luaL_checkstring(state, 2), text, sizeof(text));
	snprintf(line, sizeof(line), "%s%s", sapp.msg_prefix, text);
	sapp_tell(number, line);
	return 0;
}

/* say_all(message) */
static int sapp_lua_say_all(
	lua_State *state)
{
	char text[512], line[640];

	sapp_clean_text(luaL_checkstring(state, 1), text, sizeof(text));
	snprintf(line, sizeof(line), "%s%s", sapp.msg_prefix, text);
	sapp_say_all(line);
	return 0;
}

/* rprint(player, message): SAPP's line in a player's console. To a player
whose game has scripts' rcon (a Chupathingy player's over Delta Peer, a
Custom Edition player's as their rcon's response: script_rcon.c), the line
as the script wrote it, for their Chimera scripts' "rcon message" and their
console. To any other, their chat's server line, at most
SAPP_RPRINT_PER_SECOND a second, a line the same as the last within that
second dropped (scripts that draw a HUD this way print it every tick);
player 0 is the server's console */
static int sapp_lua_rprint(
	lua_State *state)
{
	long number = sapp_check_number(state, 1);
	char const *given = luaL_checkstring(state, 2);
	char text[512];
	struct sapp_player *player;
	struct network_player *rcon_player;
	unsigned long now = system_milliseconds();

	if (number >= 1 && number <= sapp_maximum_players() && (rcon_player = sapp_network_player(number)) != NULL)
	{
		sapp_script_text(given, text, sizeof(text));
		if (text[0] && script_rcon_tell(rcon_player->machine_index, rcon_player->controller_index, text))
			return 0;
	}
	sapp_clean_text(given, text, sizeof(text));
	if (number == 0)
	{
		sapp_console(text);
		return 0;
	}
	if (number < 1 || number > sapp_maximum_players() || !text[strspn(text, " \t")])
		return 0;
	player = &sapp.players[number - 1];
	if ((unsigned long)(now - player->rprint_second) >= 1000)
	{
		player->rprint_second = now;
		player->rprint_count = 0;
	}
	else if (!strncmp(player->last_rprint, text, sizeof(player->last_rprint) - 1))
	{
		return 0;
	}
	if (player->rprint_count >= SAPP_RPRINT_PER_SECOND)
	{
		lua_log_once("rprint flood", "%s: rprint: more than %d lines a second to a player: the rest dropped",
			lua_script_from_state(state)->name, SAPP_RPRINT_PER_SECOND);
		return 0;
	}
	player->rprint_count++;
	snprintf(player->last_rprint, sizeof(player->last_rprint), "%s", text);
	sapp_tell(number, text);
	return 0;
}

/* cprint(message, [color]) */
static int sapp_lua_cprint(
	lua_State *state)
{
	char text[512];

	sapp_clean_text(luaL_checkstring(state, 1), text, sizeof(text));
	sapp_console(text);
	return 0;
}

/* ---------- callbacks */

static enum sapp_event sapp_event_of(
	lua_State *state,
	int argument)
{
	lua_Integer event = luaL_checkinteger(state, argument);

	if (event < 0 || event >= number_of_sapp_events)
		luaL_error(state, "invalid event %d", (int)event);
	return (enum sapp_event)event;
}

/* register_callback(event, function name) */
static int sapp_lua_register_callback(
	lua_State *state)
{
	struct sapp_script *sapp_script = sapp_of_state(state);
	enum sapp_event event = sapp_event_of(state, 1);
	char const *name = luaL_checkstring(state, 2);

	if (!sapp_script)
		return 0;
	csstrncpy(sapp_script->callbacks[event], name, LUA_FUNCTION_NAME_LENGTH - 1);
	if (sapp_event_never_raised[event])
	{
		char key[64];

		snprintf(key, sizeof(key), "never %s", sapp_event_names[event]);
		lua_log_once(key, "%s: %s is SAPP's own feature, which this server does not have: it is never raised",
			lua_script_from_state(state)->name, sapp_event_names[event]);
	}
	return 0;
}

/* unregister_callback(event) */
static int sapp_lua_unregister_callback(
	lua_State *state)
{
	struct sapp_script *sapp_script = sapp_of_state(state);
	enum sapp_event event = sapp_event_of(state, 1);

	if (sapp_script)
		sapp_script->callbacks[event][0] = 0;
	return 0;
}

/* an event's arguments: integers or strings */
struct sapp_argument
{
	boolean is_string;
	boolean is_number;
	lua_Integer integer;
	lua_Number number;
	char const *text;
};

static struct sapp_argument sapp_integer(
	lua_Integer value)
{
	struct sapp_argument argument;

	memset(&argument, 0, sizeof(argument));
	argument.integer = value;
	return argument;
}

static struct sapp_argument sapp_string(
	char const *text)
{
	struct sapp_argument argument;

	memset(&argument, 0, sizeof(argument));
	argument.is_string = TRUE;
	argument.text = text;
	return argument;
}

static struct sapp_argument sapp_number(
	lua_Number value)
{
	struct sapp_argument argument;

	memset(&argument, 0, sizeof(argument));
	argument.is_number = TRUE;
	argument.number = value;
	return argument;
}

/* whether any script wants this event */
static boolean sapp_wanted(
	enum sapp_event event)
{
	int index;

	for (index = 0; index < lua_script_count; index++)
	{
		struct sapp_script *sapp_script = sapp_extension(&lua_scripts[index]);

		if (sapp_script && lua_scripts[index].loaded && !lua_scripts[index].stopped &&
			sapp_script->callbacks[event][0])
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* every script's callback of an event, in the order they were loaded, with
the arguments; FALSE if one of them returned false (for the events that may
block). A number one returned second (EVENT_DAMAGE_APPLICATION's damage,
EVENT_OBJECT_SPAWN's tag) in *changed */
static boolean sapp_raise(
	enum sapp_event event,
	struct sapp_argument const *arguments,
	int count,
	boolean *has_changed,
	lua_Number *changed)
{
	boolean allow = TRUE;
	int index;

	if (has_changed)
		*has_changed = FALSE;
	for (index = 0; index < lua_script_count; index++)
	{
		struct lua_script *script = &lua_scripts[index];
		struct sapp_script *sapp_script = sapp_extension(script);
		lua_State *state;
		int argument;

		if (!sapp_script || !script->loaded || script->stopped || !sapp_script->callbacks[event][0])
			continue;
		state = script->state;
		if (lua_getglobal(state, sapp_script->callbacks[event]) != LUA_TFUNCTION)
		{
			char key[LUA_SCRIPT_NAME_LENGTH + LUA_FUNCTION_NAME_LENGTH + 16];

			lua_pop(state, 1);
			snprintf(key, sizeof(key), "no function %s %s", script->name, sapp_script->callbacks[event]);
			lua_log_once(key, "%s: %s's function %s is not there", script->name, sapp_event_names[event],
				sapp_script->callbacks[event]);
			continue;
		}
		for (argument = 0; argument < count; argument++)
		{
			if (arguments[argument].is_string)
				lua_pushstring(state, arguments[argument].text);
			else if (arguments[argument].is_number)
				lua_pushnumber(state, arguments[argument].number);
			else
				lua_pushinteger(state, arguments[argument].integer);
		}
		sapp_script->calls[event]++;
		if (sapp_pcall(script, count, 2, sapp_event_names[event]) != LUA_OK)
			continue;
		if (lua_isboolean(state, -2) && !lua_toboolean(state, -2))
			allow = FALSE;
		if (has_changed && lua_isnumber(state, -1))
		{
			*has_changed = TRUE;
			*changed = lua_tonumber(state, -1);
		}
		lua_pop(state, 2);
	}
	return allow;
}

static void sapp_raise_player(
	enum sapp_event event,
	long number)
{
	struct sapp_argument argument = sapp_integer(number);

	if (sapp_wanted(event))
		sapp_raise(event, &argument, 1, NULL, NULL);
}

/* ---------- timers */

/* timer(milliseconds, function name, ...): the function called once that
much later, with the arguments (as strings, as SAPP gives them); again each
time it returns true */
static int sapp_lua_timer(
	lua_State *state)
{
	struct sapp_script *sapp_script = sapp_of_state(state);
	lua_Number delay = luaL_checknumber(state, 1);
	char const *function = luaL_checkstring(state, 2);
	int arguments = lua_gettop(state), index;
	short slot;

	if (!sapp_script)
		return 0;
	for (slot = 0; slot < SAPP_MAXIMUM_TIMERS && sapp_script->timers[slot].used; slot++)
		;
	if (slot == SAPP_MAXIMUM_TIMERS)
	{
		lua_log_once("timers full", "%s: timer: more than %d timers at once: not started",
			lua_script_from_state(state)->name, SAPP_MAXIMUM_TIMERS);
		return 0;
	}
	lua_createtable(state, arguments > 2 ? arguments - 2 : 0, 0);
	for (index = 3; index <= arguments; index++)
	{
		if (lua_isnil(state, index))
			lua_pushnil(state);
		else
			luaL_tolstring(state, index, NULL);
		lua_rawseti(state, -2, index - 2);
	}
	sapp_script->timers[slot].arguments = luaL_ref(state, LUA_REGISTRYINDEX);
	sapp_script->timers[slot].used = TRUE;
	sapp_script->timers[slot].id = ++sapp_script->next_timer_id;
	sapp_script->timers[slot].delay = delay > 0 ? (unsigned long)delay : 0;
	sapp_script->timers[slot].due = system_milliseconds() + sapp_script->timers[slot].delay;
	csstrncpy(sapp_script->timers[slot].function, function, LUA_FUNCTION_NAME_LENGTH - 1);
	return 0;
}

static void sapp_timers(
	void)
{
	unsigned long now = system_milliseconds();
	int index;

	for (index = 0; index < lua_script_count; index++)
	{
		struct lua_script *script = &lua_scripts[index];
		struct sapp_script *sapp_script = sapp_extension(script);
		short slot;

		if (!sapp_script || !script->loaded || script->stopped)
			continue;
		for (slot = 0; slot < SAPP_MAXIMUM_TIMERS; slot++)
		{
			struct sapp_timer *timer = &sapp_script->timers[slot];
			lua_State *state = script->state;
			int count, argument;
			long id;
			boolean again = FALSE;

			if (!timer->used || (long)(now - timer->due) < 0)
				continue;
			id = timer->id;
			lua_getglobal(state, timer->function);
			lua_rawgeti(state, LUA_REGISTRYINDEX, timer->arguments);
			count = (int)luaL_len(state, -1);
			for (argument = 1; argument <= count; argument++)
				lua_rawgeti(state, -1 - (argument - 1), argument);
			lua_remove(state, -1 - count);
			if (sapp_pcall(script, count, 1, timer->function) == LUA_OK)
			{
				again = lua_toboolean(state, -1) ? TRUE : FALSE;
				lua_pop(state, 1);
			}
			/* (the script may have been closed, or the timer gone) */
			if (index >= lua_script_count || &lua_scripts[index] != script || script->extension != sapp_script ||
				!timer->used || timer->id != id)
			{
				break;
			}
			if (again && !script->stopped)
			{
				timer->due = now + timer->delay;
			}
			else
			{
				luaL_unref(state, LUA_REGISTRYINDEX, timer->arguments);
				timer->used = FALSE;
			}
		}
	}
}

/* ---------- variables */

static char const *sapp_game_type_name(
	void)
{
	if (!game_engine_running() || !game_engine)
		return "n/a";
	switch (game_engine->type)
	{
	case game_engine_ctf: return "ctf";
	case game_engine_slayer: return "slayer";
	case game_engine_oddball: return "oddball";
	case game_engine_king: return "king";
	case game_engine_race: return "race";
	case game_engine_bomb: return "bomb";
	default: return "n/a";
	}
}

static boolean sapp_teams(
	void)
{
	struct game_variant *variant = game_engine_running() ? game_engine_get_variant() : NULL;

	return variant && variant->universal_variant.teams ? TRUE : FALSE;
}

static struct sapp_variable *sapp_variable_find(
	char const *name)
{
	short index;

	if (name[0] == '$')
		name++;
	for (index = 0; index < SAPP_MAXIMUM_VARIABLES; index++)
	{
		if (sapp.variables[index].used && !_stricmp(sapp.variables[index].name, name))
			return &sapp.variables[index];
	}
	return NULL;
}

static long sapp_statistic_sum(
	short const *values,
	short count)
{
	long total = 0;
	short index;

	for (index = 0; index < count; index++)
		total += values[index];
	return total;
}

/* get_var's answer for a player (number 1 up) or the game (0) */
static boolean sapp_get_var(
	long number,
	char const *name,
	char *text,
	size_t size)
{
	struct player_datum *player = number > 0 ? sapp_player_datum(number) : NULL;
	struct sapp_variable *variable;

	text[0] = 0;
	/* the game's */
	if (!_stricmp(name, "$gt"))
		snprintf(text, size, "%s", sapp_game_type_name());
	else if (!_stricmp(name, "$map"))
	{
		void const *header = cache_file_loaded_header();
		char map[0x21];

		map[0] = 0;
		if (header)
		{
			memcpy(map, (char const *)header + 0x20, 0x20);
			map[0x20] = 0;
		}
		snprintf(text, size, "%s", map);
	}
	else if (!_stricmp(name, "$mode"))
	{
		/* (the game type's name, as the playlist names it) */
		struct dedicated_status status;

		dedicated_server_get_status(&status);
		snprintf(text, size, "%s", game_engine_running() ? status.variant : "");
	}
	else if (!_stricmp(name, "$ffa"))
		snprintf(text, size, "%d", sapp_teams() ? 0 : 1);
	else if (!_stricmp(name, "$running"))
		snprintf(text, size, "%d", game_engine_running() && !sapp.game_ended ? 1 : 0);
	else if (!_stricmp(name, "$ticks"))
		snprintf(text, size, "%ld", game_time_initialized() ? (long)game_time_get() - sapp.game_start_tick : 0L);
	else if (!_stricmp(name, "$rand"))
		snprintf(text, size, "%d", (int)(1 + sapp_random() % 16));
	else if (!_stricmp(name, "$pn") || !_stricmp(name, "$reds") || !_stricmp(name, "$blues"))
	{
		long count = 0, index;
		short team = (short)(!_stricmp(name, "$reds") ? 0 : !_stricmp(name, "$blues") ? 1 : NONE);

		for (index = 1; index <= sapp_maximum_players(); index++)
		{
			struct network_player *network_player = sapp_network_player(index);
			struct player_datum *datum = sapp_player_datum(index);

			if (!network_player)
				continue;
			if (team == NONE || (datum ? datum->team_index : network_player->team_index) == team)
				count++;
		}
		snprintf(text, size, "%ld", count);
	}
	else if (!_stricmp(name, "$redscore") || !_stricmp(name, "$bluescore"))
		snprintf(text, size, "%ld", game_engine_running() ? (long)game_engine_get_team_score(
			!_stricmp(name, "$redscore") ? 0 : 1) : 0L);
	else if (!_stricmp(name, "$svname"))
	{
		struct network_game *game = sapp_game();
		size_t index = 0;

		if (game)
		{
			for (index = 0; index < NUMBEROF(game->name) && game->name[index] && index + 1 < size; index++)
				text[index] = player_name_character_ascii(game->name[index]);
		}
		text[index] = 0;
	}
	/* an event's */
	else if (!_stricmp(name, "$killer"))
		snprintf(text, size, "%ld", sapp.event_killer == NONE ? -1L : sapp.event_killer);
	else if (!_stricmp(name, "$killed"))
		snprintf(text, size, "%ld", sapp.event_killed == NONE ? -1L : sapp.event_killed);
	else if (!_stricmp(name, "$type"))
		snprintf(text, size, "%ld", sapp.event_type == NONE ? 0L : sapp.event_type);
	else if (!_stricmp(name, "$index"))
		snprintf(text, size, "%ld", sapp.event_index == NONE ? 0L : sapp.event_index);
	else if (!_stricmp(name, "$area") || !_stricmp(name, "$ename") || !_stricmp(name, "$snapscore"))
		snprintf(text, size, "%s", "");
	/* a player's */
	else if (number > 0 && !sapp_network_player(number))
		return FALSE;
	else if (!_stricmp(name, "$n"))
		snprintf(text, size, "%ld", number);
	else if (!_stricmp(name, "$name"))
		sapp_player_name(number, text, size);
	else if (!_stricmp(name, "$team") || !_stricmp(name, "$oteam"))
	{
		long team = player ? player->team_index : sapp_network_player(number) ?
			sapp_network_player(number)->team_index : NONE;

		if (!_stricmp(name, "$oteam") && (team == 0 || team == 1))
			team = 1 - team;
		snprintf(text, size, "%s", !sapp_teams() ? "" : team == 0 ? "red" : team == 1 ? "blue" : "");
	}
	else if (!_stricmp(name, "$ip"))
	{
		/* (the script's alone: whatever it shows of it is redacted) */
		unsigned long address = sapp_player_address(number);

		snprintf(text, size, "%lu.%lu.%lu.%lu:2302", (address >> 24) & 0xFF, (address >> 16) & 0xFF,
			(address >> 8) & 0xFF, address & 0xFF);
	}
	else if (!_stricmp(name, "$hash"))
		sapp_player_hash(number, text, size);
	else if (!_stricmp(name, "$lvl"))
		snprintf(text, size, "%ld", sapp_player_level(number));
	else if (!_stricmp(name, "$ping"))
	{
		long handle = sapp_player_handle(number);
		long ping = handle == NONE ? NONE : server_ce_player_ping(handle);

		if (handle != NONE && ping == NONE)
			ping = distributed_player_ping((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(handle));
		snprintf(text, size, "%ld", ping == NONE ? 0L : ping);
	}
	else if (!_stricmp(name, "$score"))
	{
		long handle = sapp_player_handle(number);

		snprintf(text, size, "%ld", handle != NONE && game_engine && game_engine->get_player_score ?
			(long)game_engine->get_player_score(handle, _get_score_individual) : 0L);
	}
	else if (!_stricmp(name, "$kills"))
		snprintf(text, size, "%ld", player ? sapp_statistic_sum(player->statistics.kills, 4) : 0L);
	else if (!_stricmp(name, "$assists"))
		snprintf(text, size, "%ld", player ? sapp_statistic_sum(player->statistics.assists, 4) : 0L);
	else if (!_stricmp(name, "$deaths"))
		snprintf(text, size, "%ld", player ? (long)player->statistics.deaths : 0L);
	else if (!_stricmp(name, "$suicides"))
		snprintf(text, size, "%ld", player ? (long)player->statistics.suicides : 0L);
	else if (!_stricmp(name, "$tk"))
		snprintf(text, size, "%ld", player ? (long)player->statistics.friendly_fire_kills : 0L);
	else if (!_stricmp(name, "$streak") || !_stricmp(name, "$combo"))
		snprintf(text, size, "%ld", player ? (long)player->statistics.kills_in_a_row : 0L);
	else if (!_stricmp(name, "$hp") || !_stricmp(name, "$sh") || !_stricmp(name, "$invis") ||
		!_stricmp(name, "$x") || !_stricmp(name, "$y") || !_stricmp(name, "$z"))
	{
		long unit_index = sapp_player_unit(number);
		struct unit_datum *unit = unit_index == NONE ? NULL : (struct unit_datum *)object_get(unit_index);

		if (!unit)
			snprintf(text, size, "%s", "0");
		else if (!_stricmp(name, "$hp"))
			snprintf(text, size, "%g", (double)unit->object.body_vitality);
		else if (!_stricmp(name, "$sh"))
			snprintf(text, size, "%g", (double)unit->object.shield_vitality);
		else if (!_stricmp(name, "$invis"))
			snprintf(text, size, "%d", unit->unit.active_camouflage > 0.f ? 1 : 0);
		else
		{
			real_point3d position;

			object_get_origin(unit_index, &position);
			snprintf(text, size, "%g", (double)(!_stricmp(name, "$x") ? position.x : !_stricmp(name, "$y") ?
				position.y : position.z));
		}
	}
	else if (!_stricmp(name, "$afk") || !_stricmp(name, "$app") || !_stricmp(name, "$botscore") ||
		!_stricmp(name, "$campkills"))
		snprintf(text, size, "%s", "0");
	else if (!_stricmp(name, "$valid"))
		snprintf(text, size, "%s", "1");
	/* a script's own (add_var) */
	else if ((variable = sapp_variable_find(name)) != NULL)
	{
		if (variable->type < _sapp_variable_player_string)
			snprintf(text, size, "%s", variable->global);
		else if (number >= 1 && number <= SAPP_MAXIMUM_PLAYERS)
			snprintf(text, size, "%s", variable->players[number - 1]);
	}
	else
		return FALSE;
	return TRUE;
}

/* get_var(player, name): always a string, as SAPP's */
static int sapp_lua_get_var(
	lua_State *state)
{
	long number = sapp_check_number(state, 1);
	char const *name = luaL_checkstring(state, 2);
	char text[256];

	if (!sapp_get_var(number, name, text, sizeof(text)))
	{
		char key[96];

		snprintf(key, sizeof(key), "var %s", name);
		if (name[0] == '$' && !sapp_variable_find(name))
			lua_log_once(key, "%s: get_var: no variable %s", lua_script_from_state(state)->name, name);
		/* (SAPP gives the name back for what it does not know) */
		lua_pushstring(state, number > 0 && !sapp_network_player(number) ? "" : name);
		return 1;
	}
	lua_pushstring(state, text);
	return 1;
}

/* add_var(name, type) */
static int sapp_lua_add_var(
	lua_State *state)
{
	char const *name = luaL_checkstring(state, 1);
	lua_Integer type = luaL_checkinteger(state, 2);
	short index;

	if (name[0] == '$')
		name++;
	if (type < 0 || type >= number_of_sapp_variable_types || sapp_variable_find(name))
		return 0;
	for (index = 0; index < SAPP_MAXIMUM_VARIABLES; index++)
	{
		struct sapp_variable *variable = &sapp.variables[index];

		if (variable->used)
			continue;
		memset(variable, 0, sizeof(*variable));
		variable->used = TRUE;
		variable->type = (short)type;
		csstrncpy(variable->name, name, SAPP_VARIABLE_NAME_LENGTH - 1);
		if (type == _sapp_variable_global_integer || type == _sapp_variable_global_float)
			snprintf(variable->global, sizeof(variable->global), "%s", "0");
		return 0;
	}
	lua_log_once("variables full", "%s: add_var: more than %d variables", lua_script_from_state(state)->name,
		SAPP_MAXIMUM_VARIABLES);
	return 0;
}

/* set_var(player, name, value): false if there is no such variable */
static int sapp_lua_set_var(
	lua_State *state)
{
	long number = sapp_check_number(state, 1);
	struct sapp_variable *variable = sapp_variable_find(luaL_checkstring(state, 2));
	char const *value = luaL_checkstring(state, 3);

	if (!variable)
	{
		lua_pushboolean(state, 0);
		return 1;
	}
	if (variable->type < _sapp_variable_player_string)
		snprintf(variable->global, sizeof(variable->global), "%s", value);
	else if (number >= 1 && number <= SAPP_MAXIMUM_PLAYERS)
		snprintf(variable->players[number - 1], sizeof(variable->players[0]), "%s", value);
	lua_pushboolean(state, 1);
	return 1;
}

/* del_var(name) */
static int sapp_lua_del_var(
	lua_State *state)
{
	struct sapp_variable *variable = sapp_variable_find(luaL_checkstring(state, 1));

	if (variable)
		variable->used = FALSE;
	return 0;
}

/* ---------- players and objects */

static int sapp_lua_player_present(
	lua_State *state)
{
	lua_pushboolean(state, sapp_network_player(sapp_check_number(state, 1)) != NULL);
	return 1;
}

static int sapp_lua_player_alive(
	lua_State *state)
{
	lua_pushboolean(state, sapp_player_unit(sapp_check_number(state, 1)) != NONE);
	return 1;
}

/* get_player(player): the player's memory (Twiddlings' stand-in), 0 none */
static int sapp_lua_get_player(
	lua_State *state)
{
	long handle = sapp_player_handle(sapp_check_number(state, 1));

	lua_pushinteger(state, handle == NONE ? 0 : twiddlings_player_address(handle));
	return 1;
}

/* get_dynamic_player(player): their living unit's memory, 0 none */
static int sapp_lua_get_dynamic_player(
	lua_State *state)
{
	long unit_index = sapp_player_unit(sapp_check_number(state, 1));

	lua_pushinteger(state, unit_index == NONE ? 0 : twiddlings_object_address(unit_index));
	return 1;
}

/* get_object_memory(object id): its memory, 0 none */
static int sapp_lua_get_object_memory(
	lua_State *state)
{
	lua_Integer id = luaL_checkinteger(state, 1);

	lua_pushinteger(state, (unsigned int)id == 0xFFFFFFFFu ? 0 :
		twiddlings_object_address((long)(unsigned int)id));
	return 1;
}

static int sapp_lua_to_real_index(
	lua_State *state)
{
	lua_pushinteger(state, luaL_checkinteger(state, 1) - 1);
	return 1;
}

static int sapp_lua_to_player_index(
	lua_State *state)
{
	lua_pushinteger(state, luaL_checkinteger(state, 1) + 1);
	return 1;
}

/* rand([min], [max]): min up to max - 1 (SAPP's upper bound is left out) */
static int sapp_lua_rand(
	lua_State *state)
{
	lua_Integer minimum = luaL_optinteger(state, 1, 0);
	lua_Integer maximum = luaL_optinteger(state, 2, minimum + 32768);

	if (maximum <= minimum)
		lua_pushinteger(state, minimum);
	else
		lua_pushinteger(state, minimum + (lua_Integer)(sapp_random() % (unsigned long)(maximum - minimum)));
	return 1;
}

/* kill(player): their unit dies (a death counted) */
static int sapp_lua_kill(
	lua_State *state)
{
	long unit_index = sapp_player_unit(sapp_check_number(state, 1));

	if (unit_index != NONE)
		unit_kill(unit_index);
	return 0;
}

/* the tag handle of a group's tag by its path, NONE for none (CE maps:
Twiddlings' tag index) */
static long sapp_tag_by_name(
	char const *group,
	char const *path)
{
	unsigned long group_tag = 0;
	unsigned int instance, tag_index = 0xFFFFFFFFu;
	short index;

	for (index = 0; index < 4; index++)
		group_tag = (group_tag << 8) | (unsigned char)(index < (short)strlen(group) ? group[index] : ' ');
	instance = twiddlings_tag_instance_address_by_name(group_tag, path);
	if (!instance || !twiddlings_read(instance + 0xC, &tag_index, sizeof(tag_index)) || tag_index == 0xFFFFFFFFu)
	{
		/* (an Xbox map's, which has no Halo PC tag index: the game's own) */
		return path[0] ? tag_loaded((long)group_tag, path) : NONE;
	}
	return (long)tag_index;
}

/* lookup_tag(group, path) or lookup_tag(tag id): the tag's entry in Halo
PC's tag index, 0 for none */
static int sapp_lua_lookup_tag(
	lua_State *state)
{
	unsigned int address = 0;

	if (lua_gettop(state) == 1 && lua_isnumber(state, 1))
	{
		address = twiddlings_tag_instance_address((long)(unsigned int)luaL_checkinteger(state, 1));
	}
	else
	{
		char const *group = luaL_checkstring(state, 1);
		char const *path = luaL_checkstring(state, 2);
		unsigned long group_tag = 0;
		short index;

		for (index = 0; index < 4; index++)
			group_tag = (group_tag << 8) | (unsigned char)(index < (short)strlen(group) ? group[index] : ' ');
		address = twiddlings_tag_instance_address_by_name(group_tag, path);
	}
	lua_pushinteger(state, address);
	return 1;
}

/* spawn_object(group, path, [x, y, z, rotation, tag id]): the new object's
id, 0 if none was made */
static int sapp_lua_spawn_object(
	lua_State *state)
{
	char const *group = luaL_optstring(state, 1, "");
	char const *path = luaL_optstring(state, 2, "");
	long tag_index = NONE;
	struct object_placement_data data;
	real rotation;
	long object_index;

	if (lua_gettop(state) >= 7 && !lua_isnil(state, 7))
		tag_index = (long)(unsigned int)luaL_checkinteger(state, 7);
	else
		tag_index = sapp_tag_by_name(group, path);
	if (tag_index == NONE || !game_time_initialized() || !game_engine_running())
	{
		lua_pushinteger(state, 0);
		return 1;
	}
	object_placement_data_new(&data, tag_index, NONE);
	data.position.x = (real)luaL_optnumber(state, 3, 0);
	data.position.y = (real)luaL_optnumber(state, 4, 0);
	data.position.z = (real)luaL_optnumber(state, 5, 0);
	rotation = (real)luaL_optnumber(state, 6, 0);
	data.forward.i = (real)cos(rotation);
	data.forward.j = (real)sin(rotation);
	data.forward.k = 0.f;
	data.up.i = 0.f;
	data.up.j = 0.f;
	data.up.k = 1.f;
	sapp.spawning = TRUE;
	object_index = object_new(&data);
	sapp.spawning = FALSE;
	lua_pushinteger(state, object_index == NONE ? 0 : (lua_Integer)(unsigned int)object_index);
	return 1;
}

/* destroy_object(object id) */
static int sapp_lua_destroy_object(
	lua_State *state)
{
	long object_index = (long)(unsigned int)luaL_checkinteger(state, 1);

	if (object_index != NONE && game_time_initialized() && object_try_and_get(object_index))
		object_delete(object_index);
	return 0;
}

/* assign_weapon(weapon id, player): into their hands, TRUE if it went */
static int sapp_lua_assign_weapon(
	lua_State *state)
{
	long weapon_index = (long)(unsigned int)luaL_checkinteger(state, 1);
	long unit_index = sapp_player_unit(sapp_check_number(state, 2));
	boolean done = FALSE;

	if (unit_index != NONE && weapon_try_and_get(weapon_index))
		done = unit_add_weapon_to_inventory(unit_index, weapon_index, _unit_add_weapon_normal);
	lua_pushboolean(state, done);
	return 1;
}

/* drop_weapon(player): the weapon in their hands */
static int sapp_lua_drop_weapon(
	lua_State *state)
{
	long unit_index = sapp_player_unit(sapp_check_number(state, 1));

	if (unit_index != NONE)
		unit_drop_current_weapon(unit_index, TRUE);
	return 0;
}

/* enter_vehicle(vehicle id, player, seat) */
static int sapp_lua_enter_vehicle(
	lua_State *state)
{
	long vehicle_index = (long)(unsigned int)luaL_checkinteger(state, 1);
	long unit_index = sapp_player_unit(sapp_check_number(state, 2));
	lua_Integer seat = luaL_optinteger(state, 3, 0);

	if (unit_index != NONE && unit_try_and_get(vehicle_index) && seat >= 0)
		unit_enter_seat(unit_index, vehicle_index, (short)seat);
	return 0;
}

/* exit_vehicle(player) */
static int sapp_lua_exit_vehicle(
	lua_State *state)
{
	long unit_index = sapp_player_unit(sapp_check_number(state, 1));

	if (unit_index != NONE)
		unit_try_and_exit_seat(unit_index);
	return 0;
}

/* camo(player, [seconds]): active camouflage for that long (SAPP's seconds;
its documentation calls them ticks in one place) */
static int sapp_lua_camo(
	lua_State *state)
{
	long number = sapp_check_number(state, 1);
	lua_Number seconds = luaL_optnumber(state, 2, 0);
	long handle = sapp_player_handle(number);

	if (handle != NONE && sapp_player_unit(number) != NONE)
	{
		long ticks = seconds > 0 ? (long)(seconds * TICKS_PER_SECOND) : 0x7FFF;

		player_handle_powerup(handle, _player_powerup_active_camouflage, (short)MIN(ticks, 0x7FFF));
	}
	return 0;
}

/* powerup_interact(object id, player): the powerup given to the player as
if they had picked it up (and gone), TRUE if it was */
static int sapp_lua_powerup_interact(
	lua_State *state)
{
	long object_index = (long)(unsigned int)luaL_checkinteger(state, 1);
	long handle = sapp_player_handle(sapp_check_number(state, 2));

	lua_pushboolean(state, handle != NONE && object_index != NONE && game_time_initialized() &&
		player_take_powerup(handle, object_index));
	return 1;
}

/* intersect(x, y, z, vx, vy, vz, [ignore]): a ray (the vector's length its
reach) against the map and its objects: whether it hit, where, and the
object hit (0xFFFFFFFF: the map, or nothing) */
static int sapp_lua_intersect(
	lua_State *state)
{
	real_point3d origin;
	real_vector3d vector;
	long ignore = lua_gettop(state) >= 7 && !lua_isnil(state, 7) ?
		(long)(unsigned int)luaL_checkinteger(state, 7) : NONE;
	struct collision_result collision;
	boolean hit = FALSE;

	origin.x = (real)luaL_checknumber(state, 1);
	origin.y = (real)luaL_checknumber(state, 2);
	origin.z = (real)luaL_checknumber(state, 3);
	vector.i = (real)luaL_checknumber(state, 4);
	vector.j = (real)luaL_checknumber(state, 5);
	vector.k = (real)luaL_checknumber(state, 6);
	memset(&collision, 0, sizeof(collision));
	if (game_time_initialized() && global_current_collision_user_depth < MAXIMUM_COLLISION_USER_STACK_DEPTH)
	{
		global_current_collision_users[global_current_collision_user_depth++] = 21;
		hit = collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) |
			FLAG(_collision_test_objects_bipeds_bit) | FLAG(_collision_test_objects_vehicles_bit) |
			FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit),
			&origin, &vector, ignore, &collision);
		--global_current_collision_user_depth;
	}
	lua_pushboolean(state, hit);
	lua_pushnumber(state, hit ? collision.point.x : origin.x + vector.i);
	lua_pushnumber(state, hit ? collision.point.y : origin.y + vector.j);
	lua_pushnumber(state, hit ? collision.point.z : origin.z + vector.k);
	lua_pushinteger(state, hit && collision.object_index != NONE ? (lua_Integer)(unsigned int)collision.object_index :
		(lua_Integer)0xFFFFFFFFu);
	return 5;
}

/* spawn_projectile(tag id, player, x, y, z, [rx, ry, rz]): a projectile
of that tag there, the player's, headed along the rotation (yaw rz,
pitch ry); its id, 0 for none */
static int sapp_lua_spawn_projectile(
	lua_State *state)
{
	long tag_index = (long)(unsigned int)luaL_checkinteger(state, 1);
	long number = sapp_check_number(state, 2);
	long handle = sapp_player_handle(number);
	long unit_index = sapp_player_unit(number);
	struct object_placement_data data;
	real pitch = (real)luaL_optnumber(state, 7, 0), yaw = (real)luaL_optnumber(state, 8, 0);
	long object_index;

	if (tag_index == NONE || !game_time_initialized() || !game_engine_running() ||
		!twiddlings_tag_instance_address(tag_index))
	{
		lua_pushinteger(state, 0);
		return 1;
	}
	object_placement_data_new(&data, tag_index, unit_index);
	data.owner_player_index = handle;
	data.position.x = (real)luaL_checknumber(state, 3);
	data.position.y = (real)luaL_checknumber(state, 4);
	data.position.z = (real)luaL_checknumber(state, 5);
	data.forward.i = (real)(cos(yaw) * cos(pitch));
	data.forward.j = (real)(sin(yaw) * cos(pitch));
	data.forward.k = (real)sin(pitch);
	data.up.i = (real)(-cos(yaw) * sin(pitch));
	data.up.j = (real)(-sin(yaw) * sin(pitch));
	data.up.k = (real)cos(pitch);
	sapp.spawning = TRUE;
	object_index = object_new(&data);
	sapp.spawning = FALSE;
	lua_pushinteger(state, object_index == NONE ? 0 : (lua_Integer)(unsigned int)object_index);
	return 1;
}

/* sync_ammo(weapon): this game sends ammunition itself; nothing to do */
static int sapp_lua_nothing(
	lua_State *state)
{
	(void)state;
	return 0;
}

/* a function of SAPP's this server does not do: logged once, nothing */
static int sapp_lua_unsupported(
	lua_State *state)
{
	char const *name = lua_tostring(state, lua_upvalueindex(1));
	char key[96];

	snprintf(key, sizeof(key), "sapp function %s", name);
	lua_log_once(key, "%s: %s is not supported yet: it does nothing", lua_script_from_state(state)->name, name);
	lua_pushinteger(state, 0);
	return 1;
}

/* ---------- memory, through Twiddlings */

enum sapp_memory_type
{
	_sapp_u8,
	_sapp_i8,
	_sapp_u16,
	_sapp_i16,
	_sapp_u32,
	_sapp_i32,
	_sapp_f32,
	_sapp_f64,
};

static unsigned int sapp_memory_size(
	int type)
{
	switch (type)
	{
	case _sapp_u8: case _sapp_i8: return 1;
	case _sapp_u16: case _sapp_i16: return 2;
	case _sapp_f64: return 8;
	default: return 4;
	}
}

/* the server program's addresses SAPP scripts look up, answered here (the
data folder's path, so far); FALSE for one that is not */
static boolean sapp_server_read(
	unsigned int address,
	void *value,
	unsigned int size);

static boolean sapp_write(unsigned int address, void const *value, unsigned int size);
static long sapp_statistic_sum(short const *values, short count);

static boolean sapp_read(
	unsigned int address,
	void *value,
	unsigned int size)
{
	if (sapp_server_read(address, value, size))
		return TRUE;
	return twiddlings_read(address, value, size);
}

static int sapp_lua_read(
	lua_State *state)
{
	int type = (int)lua_tointeger(state, lua_upvalueindex(1));
	unsigned int address = (unsigned int)luaL_checkinteger(state, 1);
	union { unsigned char u8; signed char i8; unsigned short u16; short i16; unsigned int u32; int i32; float f32;
		double f64; } value;

	memset(&value, 0, sizeof(value));
	sapp_read(address, &value, sapp_memory_size(type));
	switch (type)
	{
	case _sapp_u8: lua_pushinteger(state, value.u8); break;
	case _sapp_i8: lua_pushinteger(state, value.i8); break;
	case _sapp_u16: lua_pushinteger(state, value.u16); break;
	case _sapp_i16: lua_pushinteger(state, value.i16); break;
	case _sapp_u32: lua_pushinteger(state, value.u32); break;
	case _sapp_i32: lua_pushinteger(state, value.i32); break;
	case _sapp_f32: lua_pushnumber(state, value.f32); break;
	default: lua_pushnumber(state, value.f64); break;
	}
	return 1;
}

static lua_Integer sapp_check_integer(
	lua_State *state,
	int argument)
{
	/* (LuaJIT took a float for an integer, its fraction dropped) */
	if (lua_isinteger(state, argument))
		return lua_tointeger(state, argument);
	return (lua_Integer)luaL_checknumber(state, argument);
}

static int sapp_lua_write(
	lua_State *state)
{
	int type = (int)lua_tointeger(state, lua_upvalueindex(1));
	unsigned int address = (unsigned int)luaL_checkinteger(state, 1);
	union { unsigned char u8; signed char i8; unsigned short u16; short i16; unsigned int u32; int i32; float f32;
		double f64; } value;

	switch (type)
	{
	case _sapp_u8: value.u8 = (unsigned char)sapp_check_integer(state, 2); break;
	case _sapp_i8: value.i8 = (signed char)sapp_check_integer(state, 2); break;
	case _sapp_u16: value.u16 = (unsigned short)sapp_check_integer(state, 2); break;
	case _sapp_i16: value.i16 = (short)sapp_check_integer(state, 2); break;
	case _sapp_u32: value.u32 = (unsigned int)sapp_check_integer(state, 2); break;
	case _sapp_i32: value.i32 = (int)sapp_check_integer(state, 2); break;
	case _sapp_f32: value.f32 = (float)luaL_checknumber(state, 2); break;
	default: value.f64 = (double)luaL_checknumber(state, 2); break;
	}
	lua_pushboolean(state, sapp_write(address, &value, sapp_memory_size(type)));
	return 1;
}

static int sapp_lua_read_bit(
	lua_State *state)
{
	unsigned int address = (unsigned int)luaL_checkinteger(state, 1);
	lua_Integer bit = luaL_checkinteger(state, 2);
	unsigned char value = 0;

	/* (SAPP's bit is of the byte at address and on: bit 9 is the next
	byte's second) */
	if (bit < 0 || bit > 255)
		return luaL_error(state, "invalid bit in read_bit");
	sapp_read(address + (unsigned int)(bit >> 3), &value, 1);
	lua_pushinteger(state, (value >> (bit & 7)) & 1);
	return 1;
}

static int sapp_lua_write_bit(
	lua_State *state)
{
	unsigned int address = (unsigned int)luaL_checkinteger(state, 1);
	lua_Integer bit = luaL_checkinteger(state, 2);
	int set = lua_isboolean(state, 3) ? lua_toboolean(state, 3) : (int)sapp_check_integer(state, 3) != 0;
	unsigned char value = 0;

	if (bit < 0 || bit > 255)
		return luaL_error(state, "invalid bit in write_bit");
	address += (unsigned int)(bit >> 3);
	if (!sapp_read(address, &value, 1))
	{
		lua_pushboolean(state, sapp_write(address, &value, 1));
		return 1;
	}
	if (set)
		value |= (unsigned char)(1u << (bit & 7));
	else
		value &= (unsigned char)~(1u << (bit & 7));
	lua_pushboolean(state, sapp_write(address, &value, 1));
	return 1;
}

static int sapp_lua_read_vector3d(
	lua_State *state)
{
	unsigned int address = (unsigned int)luaL_checkinteger(state, 1);
	float vector[3] = { 0.f, 0.f, 0.f };
	short index;

	for (index = 0; index < 3; index++)
		sapp_read(address + (unsigned int)index * 4, &vector[index], 4);
	for (index = 0; index < 3; index++)
		lua_pushnumber(state, vector[index]);
	return 3;
}

static int sapp_lua_write_vector3d(
	lua_State *state)
{
	unsigned int address = (unsigned int)luaL_checkinteger(state, 1);
	boolean done = TRUE;
	short index;

	for (index = 0; index < 3; index++)
	{
		float value = (float)luaL_checknumber(state, 2 + index);

		done &= sapp_write(address + (unsigned int)index * 4, &value, 4) ? TRUE : FALSE;
	}
	lua_pushboolean(state, done);
	return 1;
}

static int sapp_lua_read_string(
	lua_State *state)
{
	unsigned int address = (unsigned int)luaL_checkinteger(state, 1);
	char text[1024];
	unsigned int index;

	text[0] = 0;
	for (index = 0; index + 1 < sizeof(text); index++)
	{
		char character = 0;

		if (!sapp_server_read(address + index, &character, 1))
			break;
		text[index] = character;
		if (!character)
			break;
	}
	if (index == 0 && !text[0])
		twiddlings_read_string(address, text, sizeof(text));
	else
		text[MIN(index, (unsigned int)sizeof(text) - 1)] = 0;
	lua_pushstring(state, text);
	return 1;
}

static int sapp_lua_write_string(
	lua_State *state)
{
	unsigned int address = (unsigned int)luaL_checkinteger(state, 1);

	lua_pushboolean(state, twiddlings_write_string(address, luaL_checkstring(state, 2)));
	return 1;
}

/* ---------- the server's addresses (Twiddlings' server table) */

/* Halo PC's and Custom Edition's dedicated servers (haloded.exe,
haloceded.exe) keep things scripts read by address: found by a signature
(sig_scan) or at the address Custom Edition's server has them. Each one
known is answered here with this server's own value, in Halo PC's layout,
at a stand-in address in the range scripts check (0x400000 to 0x800000);
nothing of either program is copied or run. Writes are taken where they
mean something this server can do natively (the time limit, the server's
name), and refused (logged once) everywhere else, code above all: a script
that patches the server's code is told no. The signatures and addresses are
those Chalwk's SPCLib helpers name (MIT), as facts about the two programs */

/* the stand-ins: a signature's (where the pointer the script reads at +N
is), and the globals they point at */
#define SAPP_STAND_IN_BASE 0x00700000u
#define SAPP_STAND_IN_STRIDE 0x40u
#define SAPP_GLOBALS_BASE 0x00710000u
/* the globals' stand-ins */
#define SAPP_PROFILE_PATH (SAPP_GLOBALS_BASE + 0x0000)
#define SAPP_TICK_POINTER (SAPP_GLOBALS_BASE + 0x0400)
#define SAPP_TICK_GLOBALS (SAPP_GLOBALS_BASE + 0x0410)
#define SAPP_RESET_TICK (SAPP_GLOBALS_BASE + 0x0430)
#define SAPP_TIME_LIMIT (SAPP_GLOBALS_BASE + 0x0440)
#define SAPP_GAME_VARIANT (SAPP_GLOBALS_BASE + 0x0500)
#define SAPP_NETWORK_STRUCT (SAPP_GLOBALS_BASE + 0x1000)
#define SAPP_SERVER_PORT (SAPP_GLOBALS_BASE + 0x2000)
/* each player's statistics, 0x30 bytes a player (Halo PC's: the player's
handle at +0x4, kills +0x8, assists +0x10, betrayals and suicides +0x18,
deaths +0x1A, suicides +0x1C, the game type's own at +0x1E to +0x22) */
#define SAPP_STATISTICS (SAPP_GLOBALS_BASE + 0x3000)
#define SAPP_STATISTICS_STRIDE 0x30u
#define SAPP_STATISTICS_PLAYERS 16u
/* the carnage report's two timers (floats, seconds) and whether the game
is over (1 while it shows) */
#define SAPP_POSTGAME_TIMER (SAPP_GLOBALS_BASE + 0x3800)
#define SAPP_POSTGAME_TIMER_2 (SAPP_GLOBALS_BASE + 0x3810)
#define SAPP_GAME_OVER (SAPP_GLOBALS_BASE + 0x3820)
/* Halo PC's game variant (0xD8 bytes) and the network struct's parts:
the server's name (wide, at +0x8) and each player's (wide, 0x20 bytes
apart, Custom Edition's from +0x1EA) */
#define SAPP_GAME_VARIANT_SIZE 0xD8u
#define SAPP_NETWORK_STRUCT_SIZE 0x800u
#define SAPP_SERVER_NAME_OFFSET 0x8u
#define SAPP_SERVER_NAME_CHARACTERS 0x21u
#define SAPP_PLAYER_NAMES_OFFSET 0x1EAu
#define SAPP_PLAYER_NAME_STRIDE 0x20u
/* the client Twiddlings' answers this table points at (lua_twiddlings.c):
haloce.exe's pointer to the object table, and Race's globals */
#define SAPP_PC_OBJECT_TABLE_POINTER 0x007FB710u
#define SAPP_PC_RACE_GLOBALS 0x0064C1C0u

struct sapp_signature
{
	char const *pattern;
	/* where the script reads the pointer (sig + this), and what it is */
	unsigned int offset;
	unsigned int pointer;
	char const *name;
};

static struct sapp_signature const sapp_signatures[] =
{
	/* the profile folder, SAPP's files under it: the script's data folder */
	{ "68??????008D54245468", 1, SAPP_PROFILE_PATH, "profile path" },
	/* the object table's pointer (Twiddlings' stand-in table) */
	{ "8B0D????????8B513425FFFF00008D", 2, SAPP_PC_OBJECT_TABLE_POINTER, "object table" },
	/* the game's ticks: read_dword(read_dword(sig + 2)) + 0xC */
	{ "8B2D????????807D0000C644240600", 2, SAPP_TICK_POINTER, "tick counter" },
	/* the tick the map was last reset (the game began) */
	{ "8B510C6A018915????????E8????????83C404", 7, SAPP_RESET_TICK, "map reset tick" },
	/* the time limit, in ticks */
	{ "8B0D????????83C8FF85C97E17", 2, SAPP_TIME_LIMIT, "time limit" },
	/* the game variant (Custom Edition's) */
	{ "B9360000008BF3BF????????", 8, SAPP_GAME_VARIANT, "game variant" },
	/* the network struct: the server's and players' names */
	{ "F3ABA1????????BA????????C740??????????E8????????668B0D", 3, SAPP_NETWORK_STRUCT, "network struct" },
	/* the server's port */
	{ "668B0D??????000BF2C605", 3, SAPP_SERVER_PORT, "server port" },
	/* Race's globals */
	{ "BF??????00F3ABB952000000", 1, SAPP_PC_RACE_GLOBALS, "race globals" },
	/* each player's statistics */
	{ "33C0BF??????00F3AB881D", 3, SAPP_STATISTICS, "statistics" },
	/* the carnage report's timers, and the game's being over */
	{ "C3D905????????D864240CD915????????D81D", 3, SAPP_POSTGAME_TIMER, "postgame timer" },
	{ "74??D905????????D864240CD915????????D81D", 4, SAPP_POSTGAME_TIMER_2, "postgame timer" },
	{ "C705????????03??????75??C6", 2, SAPP_GAME_OVER, "game over" },
};

/* Custom Edition's server's fixed addresses for the same, which scripts use
when a scan fails, and their stand-ins here */
struct sapp_fixed
{
	unsigned int address;
	unsigned int size;
	unsigned int stand_in;
	char const *name;
};

static struct sapp_fixed const sapp_fixed[] =
{
	{ 0x006C69F0u, 4, 0, "object table pointer" },
	{ 0x005B9630u, 0x100, SAPP_PROFILE_PATH, "profile path" },
	{ 0x005AA5B0u, 4, SAPP_TIME_LIMIT, "time limit" },
	{ 0x005F5478u, SAPP_GAME_VARIANT_SIZE, SAPP_GAME_VARIANT, "game variant" },
	{ 0x006C7960u, SAPP_NETWORK_STRUCT_SIZE, SAPP_NETWORK_STRUCT, "network struct" },
	{ 0x005A91A0u, 2, SAPP_SERVER_PORT, "server port" },
	{ 0x005BDFA0u, 0xCC, SAPP_PC_RACE_GLOBALS, "race globals" },
	{ 0x005BD898u, SAPP_STATISTICS_STRIDE * SAPP_STATISTICS_PLAYERS, SAPP_STATISTICS, "statistics" },
};

/* the network struct's name bytes a script wrote, until a name is whole */
static unsigned char sapp_name_written[SAPP_SERVER_NAME_CHARACTERS * 2];
static boolean sapp_name_writing = FALSE;

static void sapp_refused_once(
	boolean write,
	unsigned int address,
	char const *what)
{
	char key[96];

	snprintf(key, sizeof(key), "server %c %08x", write ? 'w' : 'r', address);
	lua_log_once(key, "twiddlings: %s at the server's 0x%08x (%s): %s", write ? "write" : "read", address, what,
		write ? "refused" : "not known, 0");
}

/* Halo PC's game variant, made from this game's: its name (24 wide
characters), its game type at 0x30, the universal variant's fields from
0x34 (Halo PC's order is the Xbox's), the time limit and the game type's
own fields after them */
static void sapp_game_variant(
	unsigned char *bytes)
{
	struct game_variant *variant = game_engine_running() ? game_engine_get_variant() : NULL;
	struct dedicated_status status;
	unsigned int engine;
	short index;

	memset(bytes, 0, SAPP_GAME_VARIANT_SIZE);
	if (!variant)
		return;
	dedicated_server_get_status(&status);
	for (index = 0; index < 24 && status.variant[index]; index++)
		bytes[index * 2] = (unsigned char)status.variant[index];
	engine = (unsigned int)variant->game_engine_index;
	memcpy(bytes + 0x30, &engine, 4);
	memcpy(bytes + 0x34, &variant->universal_variant, MIN(sizeof(variant->universal_variant), (size_t)0x34));
	{
		struct game_variant_options const *options = game_variant_options_get();

		if (options)
		{
			unsigned int value = (unsigned int)options->vehicle_respawn_time * TICKS_PER_SECOND;

			memcpy(bytes + 0x68, &value, 4);
			bytes[0x6C] = options->friendly_fire ? 1 : 0;
			value = (unsigned int)options->friendly_fire_penalty * TICKS_PER_SECOND;
			memcpy(bytes + 0x70, &value, 4);
			bytes[0x74] = options->auto_team_balance ? 1 : 0;
			value = (unsigned int)options->time_limit * 60u * TICKS_PER_SECOND;
			memcpy(bytes + 0x78, &value, 4);
		}
	}
	memcpy(bytes + 0x7C, &variant->game_engine_variant, sizeof(variant->game_engine_variant));
}

/* the network struct: the server's name, and each player's in the game's
player list order (wide) */
static void sapp_network_struct(
	unsigned int offset,
	unsigned char *value,
	unsigned int size)
{
	struct network_game *game = sapp_game();
	unsigned int at;

	memset(value, 0, size);
	if (!game)
		return;
	for (at = offset; at < offset + size; at++)
	{
		unsigned int character;
		unsigned short wide = 0;

		if (at >= SAPP_SERVER_NAME_OFFSET && at < SAPP_SERVER_NAME_OFFSET + SAPP_SERVER_NAME_CHARACTERS * 2)
		{
			character = (at - SAPP_SERVER_NAME_OFFSET) / 2;
			if (character < NUMBEROF(game->name))
				wide = (unsigned short)game->name[character];
		}
		else if (at >= SAPP_PLAYER_NAMES_OFFSET)
		{
			unsigned int slot = (at - SAPP_PLAYER_NAMES_OFFSET) / SAPP_PLAYER_NAME_STRIDE;
			struct network_player *player = sapp_network_player((long)slot + 1);

			character = ((at - SAPP_PLAYER_NAMES_OFFSET) % SAPP_PLAYER_NAME_STRIDE) / 2;
			if (player && character < NUMBEROF(player->name))
				wide = (unsigned short)player->name[character];
		}
		value[at - offset] = (unsigned char)((at & 1) ? wide >> 8 : wide);
	}
}

/* a stand-in global's bytes at an address; FALSE if it is none of them */
static boolean sapp_global_read(
	unsigned int address,
	unsigned char *value,
	unsigned int size)
{
	static char const path[] = SAPP_VIRTUAL_PROFILE;
	unsigned char bytes[SAPP_GAME_VARIANT_SIZE];
	unsigned int pointer, number;

	if (address >= SAPP_PROFILE_PATH && address + size <= SAPP_PROFILE_PATH + 0x100)
	{
		unsigned int at;

		for (at = 0; at < size; at++)
		{
			unsigned int offset = address - SAPP_PROFILE_PATH + at;

			value[at] = offset < sizeof(path) ? (unsigned char)path[offset] : 0;
		}
		return TRUE;
	}
	if (address >= SAPP_TICK_POINTER && address + size <= SAPP_TICK_POINTER + 4)
	{
		pointer = SAPP_TICK_GLOBALS;
		memcpy(value, (unsigned char *)&pointer + (address - SAPP_TICK_POINTER), size);
		return TRUE;
	}
	if (address >= SAPP_TICK_GLOBALS && address + size <= SAPP_TICK_GLOBALS + 0x20)
	{
		memset(bytes, 0, 0x20);
		number = game_time_initialized() ? (unsigned int)game_time_get() : 0;
		memcpy(bytes + 0xC, &number, 4);
		memcpy(value, bytes + (address - SAPP_TICK_GLOBALS), size);
		return TRUE;
	}
	if (address >= SAPP_RESET_TICK && address + size <= SAPP_RESET_TICK + 4)
	{
		number = (unsigned int)sapp.game_start_tick;
		memcpy(value, (unsigned char *)&number + (address - SAPP_RESET_TICK), size);
		return TRUE;
	}
	if (address >= SAPP_TIME_LIMIT && address + size <= SAPP_TIME_LIMIT + 4)
	{
		struct game_variant_options const *options = game_engine_running() ? game_variant_options_get() : NULL;

		/* (no limit: 0xFFFFFFFF, as Halo PC's -1) */
		number = options && options->time_limit > 0 ? (unsigned int)options->time_limit * 60u * TICKS_PER_SECOND :
			0xFFFFFFFFu;
		memcpy(value, (unsigned char *)&number + (address - SAPP_TIME_LIMIT), size);
		return TRUE;
	}
	if (address >= SAPP_GAME_VARIANT && address + size <= SAPP_GAME_VARIANT + SAPP_GAME_VARIANT_SIZE)
	{
		sapp_game_variant(bytes);
		memcpy(value, bytes + (address - SAPP_GAME_VARIANT), size);
		return TRUE;
	}
	if (address >= SAPP_NETWORK_STRUCT && address + size <= SAPP_NETWORK_STRUCT + SAPP_NETWORK_STRUCT_SIZE)
	{
		sapp_network_struct(address - SAPP_NETWORK_STRUCT, value, size);
		return TRUE;
	}
	if (address >= SAPP_STATISTICS && address + size <= SAPP_STATISTICS + SAPP_STATISTICS_STRIDE *
		SAPP_STATISTICS_PLAYERS)
	{
		unsigned int at;

		for (at = 0; at < size; at++)
		{
			unsigned int offset = address + at - SAPP_STATISTICS;
			unsigned int slot = offset / SAPP_STATISTICS_STRIDE, field = offset % SAPP_STATISTICS_STRIDE;
			long handle = sapp_player_handle((long)slot + 1);
			struct player_datum *player = handle == NONE ? NULL : (struct player_datum *)datum_get(player_data, handle);
			unsigned char row[SAPP_STATISTICS_STRIDE];
			unsigned int word;

			memset(row, 0, sizeof(row));
			word = handle == NONE ? 0xFFFFFFFFu : (unsigned int)handle;
			memcpy(row + 0x4, &word, 4);
			if (player)
			{
				unsigned short value;

				value = (unsigned short)sapp_statistic_sum(player->statistics.kills, 4);
				memcpy(row + 0x8, &value, 2);
				value = (unsigned short)sapp_statistic_sum(player->statistics.assists, 4);
				memcpy(row + 0x10, &value, 2);
				value = (unsigned short)(player->statistics.friendly_fire_kills + player->statistics.suicides);
				memcpy(row + 0x18, &value, 2);
				value = (unsigned short)player->statistics.deaths;
				memcpy(row + 0x1A, &value, 2);
				value = (unsigned short)player->statistics.suicides;
				memcpy(row + 0x1C, &value, 2);
			}
			value[at] = row[field];
		}
		return TRUE;
	}
	if (address >= SAPP_POSTGAME_TIMER && address + size <= SAPP_GAME_OVER + 4)
	{
		unsigned char row[0x24];

		memset(row, 0, sizeof(row));
		number = game_engine_running() && game_engine_postgame_mode() != 0 ? 1 : 0;
		memcpy(row + (SAPP_GAME_OVER - SAPP_POSTGAME_TIMER), &number, 4);
		memcpy(value, row + (address - SAPP_POSTGAME_TIMER), size);
		return TRUE;
	}
	if (address >= SAPP_SERVER_PORT && address + size <= SAPP_SERVER_PORT + 2)
	{
		/* (the game's port, 2302 as Halo PC's; this server's own goes over
		its own transport) */
		unsigned short port = 2302;

		memcpy(value, (unsigned char *)&port + (address - SAPP_SERVER_PORT), size);
		return TRUE;
	}
	return FALSE;
}

/* the signatures' stand-ins: what a scan found (only the pointer at
sig + N reads as anything) */
static boolean sapp_signature_read(
	unsigned int address,
	unsigned char *value,
	unsigned int size)
{
	unsigned int index, at;

	if (address < SAPP_STAND_IN_BASE || address >= SAPP_STAND_IN_BASE + NUMBEROF(sapp_signatures) *
		SAPP_STAND_IN_STRIDE)
	{
		return FALSE;
	}
	index = (address - SAPP_STAND_IN_BASE) / SAPP_STAND_IN_STRIDE;
	for (at = 0; at < size; at++)
	{
		unsigned int offset = address + at - SAPP_STAND_IN_BASE - index * SAPP_STAND_IN_STRIDE;
		unsigned int pointer = sapp_signatures[index].pointer;

		value[at] = offset >= sapp_signatures[index].offset && offset < sapp_signatures[index].offset + 4 ?
			(unsigned char)(pointer >> (8 * (offset - sapp_signatures[index].offset))) : 0;
	}
	return TRUE;
}

static boolean sapp_server_read(
	unsigned int address,
	void *value,
	unsigned int size)
{
	short index;

	if (sapp_signature_read(address, (unsigned char *)value, size) ||
		sapp_global_read(address, (unsigned char *)value, size))
	{
		return TRUE;
	}
	for (index = 0; index < (short)NUMBEROF(sapp_fixed); index++)
	{
		struct sapp_fixed const *fixed = &sapp_fixed[index];

		if (address < fixed->address || address + size > fixed->address + fixed->size)
			continue;
		/* (the object table's pointer: Twiddlings' stand-in table) */
		if (!fixed->stand_in)
		{
			unsigned int table = 0;

			twiddlings_read(SAPP_PC_OBJECT_TABLE_POINTER, &table, 4);
			memcpy(value, (unsigned char *)&table + (address - fixed->address), size);
			return TRUE;
		}
		return sapp_read(fixed->stand_in + (address - fixed->address), value, size);
	}
	return FALSE;
}

/* a write to a server address: -1 if it is none of the table's, else
whether it was done */
static int sapp_server_write(
	unsigned int address,
	void const *value,
	unsigned int size)
{
	short index;

	for (index = 0; index < (short)NUMBEROF(sapp_fixed); index++)
	{
		if (address >= sapp_fixed[index].address && address + size <= sapp_fixed[index].address +
			sapp_fixed[index].size && sapp_fixed[index].stand_in)
		{
			address = sapp_fixed[index].stand_in + (address - sapp_fixed[index].address);
			break;
		}
	}
	/* the time limit: the game's, in whole minutes (the next up) */
	if (address == SAPP_TIME_LIMIT && size == 4)
	{
		struct game_variant_options *options = game_engine_running() ?
			(struct game_variant_options *)game_variant_options_get() : NULL;
		unsigned int ticks;

		memcpy(&ticks, value, 4);
		if (!options)
			return FALSE;
		options->time_limit = ticks == 0xFFFFFFFFu ? 0 :
			(short)MIN((ticks + 60u * TICKS_PER_SECOND - 1) / (60u * TICKS_PER_SECOND), 0x7FFFu);
		lua_log_once("time limit set", "the time limit set by a script: %d minutes", (int)options->time_limit);
		return TRUE;
	}
	/* the carnage report's timers: the server's own (postgame_seconds)
	decides; a script moving on calls sv_map_next */
	if (address >= SAPP_POSTGAME_TIMER && address + size <= SAPP_POSTGAME_TIMER_2 + 4)
		return TRUE;
	/* the server's name (wide), once its end is written */
	if (address >= SAPP_NETWORK_STRUCT + SAPP_SERVER_NAME_OFFSET &&
		address + size <= SAPP_NETWORK_STRUCT + SAPP_SERVER_NAME_OFFSET + sizeof(sapp_name_written))
	{
		unsigned int at = address - SAPP_NETWORK_STRUCT - SAPP_SERVER_NAME_OFFSET;
		char name[SAPP_SERVER_NAME_CHARACTERS + 1];
		unsigned int character;

		if (!sapp_name_writing)
		{
			sapp_network_struct(SAPP_SERVER_NAME_OFFSET, sapp_name_written, sizeof(sapp_name_written));
			sapp_name_writing = TRUE;
		}
		memcpy(sapp_name_written + at, value, size);
		for (character = 0; character < SAPP_SERVER_NAME_CHARACTERS; character++)
		{
			unsigned short wide = (unsigned short)(sapp_name_written[character * 2] |
				sapp_name_written[character * 2 + 1] << 8);

			if (!wide)
				break;
			name[character] = wide >= 0x20 && wide < 0x7F ? (char)wide : '?';
		}
		name[character] = 0;
		/* (a whole name: its end written, or 15 characters, the game's) */
		if (character < SAPP_SERVER_NAME_CHARACTERS && (at + size > character * 2 || character >= 15) && name[0])
		{
			name[MIN(character, 15u)] = 0;
			dedicated_server_set_name(name);
			sapp_name_writing = FALSE;
		}
		return TRUE;
	}
	if ((address >= SAPP_STAND_IN_BASE && address < SAPP_GLOBALS_BASE + 0x4000) ||
		(address >= 0x00400000u && address < 0x00800000u))
	{
		sapp_refused_once(TRUE, address, address < 0x005A0000u ? "the server's code" : "a server global");
		return FALSE;
	}
	return -1;
}

static boolean sapp_write(
	unsigned int address,
	void const *value,
	unsigned int size)
{
	int done = sapp_server_write(address, value, size);

	if (done >= 0)
		return done ? TRUE : FALSE;
	return twiddlings_write(address, value, size);
}

/* sig_scan(pattern): a stand-in address for the signatures this server
answers, 0 for the rest (logged once) */
static int sapp_lua_sig_scan(
	lua_State *state)
{
	char const *pattern = luaL_checkstring(state, 1);
	short index;

	for (index = 0; index < (short)NUMBEROF(sapp_signatures); index++)
	{
		if (!_stricmp(sapp_signatures[index].pattern, pattern))
		{
			lua_pushinteger(state, SAPP_STAND_IN_BASE + (unsigned int)index * SAPP_STAND_IN_STRIDE);
			return 1;
		}
	}
	{
		char key[160];

		snprintf(key, sizeof(key), "sig %s", pattern);
		lua_log_once(key, "%s: sig_scan: %s is not one this server answers: 0", lua_script_from_state(state)->name,
			pattern);
	}
	lua_pushinteger(state, 0);
	return 1;
}

/* ---------- commands */

static void sapp_output(
	char *output,
	long size,
	char const *format,
	...)
{
	va_list arguments;
	size_t length;

	if (!output || size <= 0)
		return;
	length = strlen(output);
	if ((long)length >= size - 1)
		return;
	va_start(arguments, format);
	vsnprintf(output + length, (size_t)(size - (long)length), format, arguments);
	va_end(arguments);
}

/* a command line's words (quotes keep spaces), at most maximum */
static int sapp_words(
	char const *text,
	char words[][128],
	int maximum)
{
	int count = 0;

	while (*text && count < maximum)
	{
		size_t length = 0;

		while (*text == ' ' || *text == '\t')
			text++;
		if (!*text)
			break;
		if (*text == '"')
		{
			text++;
			while (*text && *text != '"')
			{
				if (length < 127)
					words[count][length++] = *text;
				text++;
			}
			if (*text == '"')
				text++;
		}
		else
		{
			while (*text && *text != ' ' && *text != '\t')
			{
				if (length < 127)
					words[count][length++] = *text;
				text++;
			}
		}
		words[count][length] = 0;
		count++;
	}
	return count;
}

static boolean sapp_script_load(char const *name, char *output, long output_size);
static void sapp_close_unloaded(void);
static void sapp_script_unload(char const *name, char *output, long output_size);

/* a player a SAPP command names: a number 1 up, or "*" (everyone) and "me"
(the one who ran it); the numbers, at most SAPP_MAXIMUM_PLAYERS; how many */
static int sapp_targets(
	char const *word,
	long executor,
	long *numbers)
{
	int count = 0;
	long number;

	if (!strcmp(word, "*") || !_stricmp(word, "all"))
	{
		for (number = 1; number <= sapp_maximum_players(); number++)
		{
			if (sapp_network_player(number))
				numbers[count++] = number;
		}
		return count;
	}
	if (!_stricmp(word, "me"))
		number = executor;
	else
		number = strtol(word, NULL, 10);
	if (sapp_network_player(number))
		numbers[count++] = number;
	return count;
}

/* the server's own command, run for a script (or for SAPP's command of
another name) */
static boolean sapp_server_command(
	char const *text,
	char *output,
	long output_size)
{
	char result[SAPP_OUTPUT_SIZE];
	boolean ok;

	result[0] = 0;
	ok = server_commands_execute_lua(text, result, (long)sizeof(result));
	sapp_output(output, output_size, "%s", result);
	return ok;
}

/* SAPP's commands that do nothing here (its netcode's knobs, which this
game's netcode has no need of, and its own detectors): accepted */
static char const *const sapp_accepted_commands[] =
{
	"use_new_vehicle_update_scheme", "vehicle_incremental_rate", "projectile_incremental_rate", "no_lead",
	"antispam", "anticheat", "aimbot_ban", "antiwarp", "anticamp", "sv_tk_ban", "sv_tk_cooldown", "sv_tk_grace",
	"sapp_console", "sapp_rcon", "sapp_mapcycle", "save_scores", "max_idle", "afk_kick", "msg_prefix_disable",
	"motd", "set_ccolor", "admin_prefix", "log", "log_name", "log_note", "zombies", "kill_feed", "block_tc",
	"disable_sj",
};

int lua_sapp_command(
	char const *text,
	long player_number,
	char *output,
	long output_size)
{
	char words[8][128];
	int count = sapp_words(text, words, (int)NUMBEROF(words));
	long numbers[SAPP_MAXIMUM_PLAYERS];
	int targets, index;
	char line[512];
	char const *name;

	if (output && output_size > 0)
		output[0] = 0;
	if (!count)
		return LUA_SAPP_COMMAND_NOT_OURS;
	name = words[0];
	/* the scripts' own */
	if (!_stricmp(name, "lua"))
	{
		if (count >= 2)
		{
			sapp.enabled = strtol(words[1], NULL, 10) != 0 || !_stricmp(words[1], "true");
			if (!sapp.enabled)
			{
				for (index = 0; index < lua_script_count; index++)
				{
					struct sapp_script *sapp_script = sapp_extension(&lua_scripts[index]);

					if (sapp_script)
						sapp_script->unload = TRUE;
				}
				if (!lua_running_script)
					sapp_close_unloaded();
			}
		}
		sapp_output(output, output_size, "lua: %d\n", sapp.enabled ? 1 : 0);
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "lua_load"))
	{
		if (count < 2)
		{
			sapp_output(output, output_size, "usage: lua_load <script>\n");
			return LUA_SAPP_COMMAND_REFUSED;
		}
		return sapp_script_load(words[1], output, output_size) ? LUA_SAPP_COMMAND_DONE : LUA_SAPP_COMMAND_REFUSED;
	}
	if (!_stricmp(name, "lua_unload"))
	{
		if (count < 2)
		{
			sapp_output(output, output_size, "usage: lua_unload <script>\n");
			return LUA_SAPP_COMMAND_REFUSED;
		}
		sapp_script_unload(words[1], output, output_size);
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "lua_list"))
	{
		for (index = 0; index < lua_script_count; index++)
		{
			if (lua_scripts[index].kind == _lua_script_sapp)
				sapp_output(output, output_size, "%s\n", lua_scripts[index].name);
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "lua_call"))
	{
		int script_index = count >= 3 ? sapp_script_index(words[1]) : -1;
		struct lua_script *script;
		int argument;

		if (script_index < 0)
		{
			sapp_output(output, output_size, "usage: lua_call <loaded script> <function> [arguments]\n");
			return LUA_SAPP_COMMAND_REFUSED;
		}
		script = &lua_scripts[script_index];
		if (lua_getglobal(script->state, words[2]) != LUA_TFUNCTION)
		{
			lua_pop(script->state, 1);
			sapp_output(output, output_size, "%s has no function %s\n", script->name, words[2]);
			return LUA_SAPP_COMMAND_REFUSED;
		}
		for (argument = 3; argument < count; argument++)
			lua_pushstring(script->state, words[argument]);
		sapp_pcall(script, count - 3, 0, words[2]);
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "msg_prefix"))
	{
		if (count >= 2)
			snprintf(sapp.msg_prefix, sizeof(sapp.msg_prefix), "%s%s", words[1], words[1][0] ? " " : "");
		else
			sapp.msg_prefix[0] = 0;
		return LUA_SAPP_COMMAND_DONE;
	}
	for (index = 0; index < (int)NUMBEROF(sapp_accepted_commands); index++)
	{
		if (!_stricmp(name, sapp_accepted_commands[index]))
		{
			char key[96];

			snprintf(key, sizeof(key), "accepted %s", name);
			lua_log_once(key, "SAPP's %s: nothing to do on this server", name);
			return LUA_SAPP_COMMAND_DONE;
		}
	}
	/* SAPP's own names for what the server has */
	if (!_stricmp(name, "say_all") && count >= 2)
	{
		char text_clean[512];

		sapp_clean_text(words[1], text_clean, sizeof(text_clean));
		snprintf(line, sizeof(line), "%s%s", sapp.msg_prefix, text_clean);
		sapp_say_all(line);
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "say") && count >= 3)
	{
		char text_clean[512];

		sapp_clean_text(words[2], text_clean, sizeof(text_clean));
		snprintf(line, sizeof(line), "%s%s", sapp.msg_prefix, text_clean);
		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
			sapp_tell(numbers[index], line);
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "rprint") && count >= 3)
	{
		char text_clean[512];

		sapp_clean_text(words[2], text_clean, sizeof(text_clean));
		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
			sapp_tell(numbers[index], text_clean);
		return LUA_SAPP_COMMAND_DONE;
	}
	if ((!_stricmp(name, "k") || !_stricmp(name, "sv_kick")) && count >= 2)
	{
		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			snprintf(line, sizeof(line), "sv_kick %ld%s%s%s", numbers[index], count >= 3 ? " \"" : "",
				count >= 3 ? words[2] : "", count >= 3 ? "\"" : "");
			sapp_server_command(line, output, output_size);
		}
		return targets ? LUA_SAPP_COMMAND_DONE : LUA_SAPP_COMMAND_REFUSED;
	}
	if ((!_stricmp(name, "b") || !_stricmp(name, "ipban") || !_stricmp(name, "sv_ban")) && count >= 2)
	{
		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			/* (SAPP's time: minutes, or with a unit as ours; none is forever) */
			char duration[32];

			duration[0] = 0;
			if (count >= 3 && words[2][0])
			{
				size_t length = strlen(words[2]);

				if (words[2][length - 1] >= '0' && words[2][length - 1] <= '9')
					snprintf(duration, sizeof(duration), "%sm", words[2]);
				else
					snprintf(duration, sizeof(duration), "%s", words[2]);
			}
			snprintf(line, sizeof(line), "sv_ban %ld %s%s%s%s", numbers[index], duration[0] ? duration : "forever",
				count >= 4 ? " \"" : "", count >= 4 ? words[3] : "", count >= 4 ? "\"" : "");
			sapp_server_command(line, output, output_size);
		}
		return targets ? LUA_SAPP_COMMAND_DONE : LUA_SAPP_COMMAND_REFUSED;
	}
	if (!_stricmp(name, "kill") && count >= 2)
	{
		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			long unit_index = sapp_player_unit(numbers[index]);

			if (unit_index != NONE)
				unit_kill(unit_index);
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "st") && count >= 2)
	{
		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			struct player_datum *player = sapp_player_datum(numbers[index]);
			struct network_player *network_player = sapp_network_player(numbers[index]);
			long team = player ? player->team_index : network_player ? network_player->team_index : NONE;
			char text_out[160];

			if (count >= 3)
				team = !_stricmp(words[2], "red") || !strcmp(words[2], "0") ? 0 : 1;
			else
				team = team == 0 ? 1 : 0;
			text_out[0] = 0;
			team_change_move(numbers[index] - 1, (short)team, text_out, (int)sizeof(text_out));
			sapp_output(output, output_size, "%s\n", text_out);
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "sv_map_next"))
		return sapp_server_command("sv_mapcycle_next", output, output_size) ? LUA_SAPP_COMMAND_DONE :
			LUA_SAPP_COMMAND_REFUSED;
	if (!_stricmp(name, "sv_end_game"))
		return LUA_SAPP_COMMAND_NOT_OURS;
	if ((!_stricmp(name, "map") || !_stricmp(name, "map_load") || !_stricmp(name, "sv_map")) && count >= 2)
	{
		snprintf(line, sizeof(line), "sv_map %s %s", words[1], count >= 3 ? words[2] : "slayer");
		return sapp_server_command(line, output, output_size) ? LUA_SAPP_COMMAND_DONE : LUA_SAPP_COMMAND_REFUSED;
	}
	if (!_stricmp(name, "sv_map_reset") || !_stricmp(name, "reset"))
	{
		/* the map played again from its start (the game ends; SAPP resets it
		in place) */
		if (game_engine_running())
		{
			sapp_raise(_sapp_map_reset, NULL, 0, NULL, NULL);
			sapp_server_command("sv_end_game", output, output_size);
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "wdel") && count >= 2)
	{
		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			long unit_index = sapp_player_unit(numbers[index]);
			struct unit_datum *unit = unit_index == NONE ? NULL : unit_try_and_get(unit_index);
			short slot;

			if (!unit)
				continue;
			for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
			{
				long weapon_index = unit->unit.weapon_object_indices[slot];

				/* (wdel <player> [slot]: 0 every weapon, else that slot, 1 up) */
				if (weapon_index == NONE || (count >= 3 && strtol(words[2], NULL, 10) > 0 &&
					strtol(words[2], NULL, 10) - 1 != slot))
				{
					continue;
				}
				object_delete(weapon_index);
			}
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "nades") && count >= 3)
	{
		long amount = strtol(words[2], NULL, 10);
		long type = count >= 4 ? strtol(words[3], NULL, 10) : 0;

		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			long unit_index = sapp_player_unit(numbers[index]);
			struct unit_datum *unit = unit_index == NONE ? NULL : unit_try_and_get(unit_index);
			short grenade;

			if (!unit)
				continue;
			/* (no more than a Custom Edition client counts: 7) */
			for (grenade = 0; grenade < NUMBER_OF_UNIT_GRENADE_TYPES; grenade++)
			{
				if (type == 0 || type - 1 == grenade)
					unit->unit.grenade_counts[grenade] = (char)PIN(amount, 0, 7);
			}
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "set") && count >= 3)
	{
		/* (a script's own variable, add_var's, made if need be) */
		struct sapp_variable *variable = sapp_variable_find(words[1]);
		short slot;

		for (slot = 0; !variable && slot < SAPP_MAXIMUM_VARIABLES; slot++)
		{
			if (sapp.variables[slot].used)
				continue;
			variable = &sapp.variables[slot];
			memset(variable, 0, sizeof(*variable));
			variable->used = TRUE;
			variable->type = _sapp_variable_global_string;
			csstrncpy(variable->name, words[1][0] == '$' ? words[1] + 1 : words[1], SAPP_VARIABLE_NAME_LENGTH - 1);
		}
		if (!variable)
			return LUA_SAPP_COMMAND_REFUSED;
		if (variable->type < _sapp_variable_player_string)
			snprintf(variable->global, sizeof(variable->global), "%s", words[2]);
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "rider_ejection") && count >= 2)
	{
		/* (the game's own setting: riders thrown from a flipped vehicle) */
		extern boolean rider_ejection;

		rider_ejection = strtol(words[1], NULL, 10) != 0 || !_stricmp(words[1], "true");
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "s") && count >= 3)
	{
		/* (a player's speed, 1 normal) */
		real speed = (real)atof(words[2]);

		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			struct player_datum *player = sapp_player_datum(numbers[index]);

			if (player)
				player->speed_multiplier = PIN(speed, 0.f, 10.f);
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if ((!_stricmp(name, "god") || !_stricmp(name, "ungod")) && count >= 2)
	{
		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			long unit_index = sapp_player_unit(numbers[index]);
			struct unit_datum *unit = unit_index == NONE ? NULL : unit_try_and_get(unit_index);

			if (unit)
				SET_FLAG(unit->object.damage_flags, _object_cannot_take_damage_bit, !_stricmp(name, "god"));
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if ((!_stricmp(name, "kills") || !_stricmp(name, "deaths") || !_stricmp(name, "assists")) && count >= 3)
	{
		long value = strtol(words[2], NULL, 10);

		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			struct player_datum *player = sapp_player_datum(numbers[index]);
			short slot;

			if (!player)
				continue;
			if (!_stricmp(name, "deaths"))
				player->statistics.deaths = (short)PIN(value, 0, 0x7FFF);
			for (slot = 0; slot < 4 && _stricmp(name, "deaths"); slot++)
			{
				short *values = !_stricmp(name, "kills") ? player->statistics.kills : player->statistics.assists;

				values[slot] = (short)(slot ? 0 : PIN(value, 0, 0x7FFF));
			}
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "scorelimit") && count >= 2)
	{
		struct game_variant *variant = game_engine_running() ? game_engine_get_variant() : NULL;

		if (variant)
			variant->universal_variant.score_to_win = PIN(strtol(words[1], NULL, 10), 1, 0x7FFF);
		return LUA_SAPP_COMMAND_DONE;
	}
	if ((!_stricmp(name, "ammo") || !_stricmp(name, "mag") || !_stricmp(name, "battery")) && count >= 3)
	{
		long amount = strtol(words[2], NULL, 10);
		long slot_wanted = count >= 4 ? strtol(words[3], NULL, 10) : 5;

		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			long unit_index = sapp_player_unit(numbers[index]);
			struct unit_datum *unit = unit_index == NONE ? NULL : unit_try_and_get(unit_index);
			short slot;

			if (!unit)
				continue;
			for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
			{
				struct weapon_datum *weapon;

				/* (SAPP's slot: 1 to 4; 5, every weapon; none, the one in hand) */
				if (count >= 4 ? (slot_wanted != 5 && slot_wanted - 1 != slot) : slot != unit->unit.current_weapon_index)
					continue;
				weapon = unit->unit.weapon_object_indices[slot] == NONE ? NULL :
					weapon_try_and_get(unit->unit.weapon_object_indices[slot]);
				if (!weapon)
					continue;
				if (!_stricmp(name, "battery"))
					weapon->weapon.age = PIN(1.f - (real)amount / 100.f, 0.f, 1.f);
				else if (!_stricmp(name, "mag"))
					weapon->weapon.magazines[0].rounds_loaded = (short)PIN(amount, 0, 0x7FFF);
				else
					weapon->weapon.magazines[0].rounds_total = (short)PIN(amount, 0, 0x7FFF);
			}
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "m") && count >= 5)
	{
		/* (a player moved by so much) */
		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			long unit_index = sapp_player_unit(numbers[index]);
			real_point3d position;

			if (unit_index == NONE)
				continue;
			object_get_origin(unit_index, &position);
			position.x += (real)atof(words[2]);
			position.y += (real)atof(words[3]);
			position.z += (real)atof(words[4]);
			object_set_position(unit_index, &position, NULL, NULL);
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "vexit") && count >= 2)
	{
		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			long unit_index = sapp_player_unit(numbers[index]);

			if (unit_index != NONE)
				unit_try_and_exit_seat(unit_index);
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if ((!_stricmp(name, "disable_object") || !_stricmp(name, "enable_object")) && count >= 2)
	{
		/* (a tag by its path, of any object group) */
		static char const *const groups[] = { "weap", "vehi", "eqip", "bipd", "scen", "mach", "ctrl", "garb", "proj" };
		long tag_index = NONE;
		short group, slot;

		for (group = 0; group < (short)NUMBEROF(groups) && tag_index == NONE; group++)
			tag_index = sapp_tag_by_name(groups[group], words[1]);
		if (tag_index == NONE)
		{
			sapp_output(output, output_size, "%s: no such object tag\n", words[1]);
			return LUA_SAPP_COMMAND_REFUSED;
		}
		for (slot = 0; slot < sapp.disabled_tag_count && sapp.disabled_tags[slot] != tag_index; slot++)
			;
		if (!_stricmp(name, "disable_object") && slot == sapp.disabled_tag_count &&
			sapp.disabled_tag_count < (short)NUMBEROF(sapp.disabled_tags))
		{
			sapp.disabled_tags[sapp.disabled_tag_count++] = tag_index;
		}
		else if (!_stricmp(name, "enable_object") && slot < sapp.disabled_tag_count)
		{
			sapp.disabled_tags[slot] = sapp.disabled_tags[--sapp.disabled_tag_count];
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "disable_all_vehicles"))
	{
		/* (disable_all_vehicles [team] <0|1>: every team's here) */
		sapp.no_vehicles = count < 2 || strtol(words[count - 1], NULL, 10) != 0;
		return LUA_SAPP_COMMAND_DONE;
	}
	if ((!_stricmp(name, "block_all_objects") || !_stricmp(name, "block_all_vehicles")) && count >= 2)
	{
		/* (block_all_objects <player> [0|1]: kept from picking up weapons,
		ammunition, grenades and powerups; block_all_vehicles: from entering
		vehicles; until they leave) */
		boolean block = count < 3 || strtol(words[2], NULL, 10) != 0;

		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			struct sapp_player *player = &sapp.players[numbers[index] - 1];

			if (!_stricmp(name, "block_all_objects"))
				player->block_objects = block;
			else
				player->block_vehicles = block;
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "gravity") && count >= 2)
	{
		/* (gravity <value>: Halo's own global, a world unit a tick a tick,
		0.003565 as the game starts; through Twiddlings, as a script's write
		of Halo PC's address is, and back as it was when the map ends) */
		float value = (float)strtod(words[1], NULL);

		if (!twiddlings_write(0x00637BE4u, &value, sizeof(value)))
		{
			sapp_output(output, output_size, "gravity: %s is not a gravity this server takes\n", words[1]);
			return LUA_SAPP_COMMAND_REFUSED;
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "disable_all_objects"))
	{
		sapp.no_objects = count < 2 || strtol(words[count - 1], NULL, 10) != 0;
		return LUA_SAPP_COMMAND_DONE;
	}
	if (!_stricmp(name, "camo") && count >= 2)
	{
		targets = sapp_targets(words[1], player_number, numbers);
		for (index = 0; index < targets; index++)
		{
			long handle = sapp_player_handle(numbers[index]);
			long seconds = count >= 3 ? strtol(words[2], NULL, 10) : 0;

			if (handle != NONE && sapp_player_unit(numbers[index]) != NONE)
				player_handle_powerup(handle, _player_powerup_active_camouflage,
					(short)(seconds > 0 ? MIN(seconds * TICKS_PER_SECOND, 0x7FFF) : 0x7FFF));
		}
		return LUA_SAPP_COMMAND_DONE;
	}
	return LUA_SAPP_COMMAND_NOT_OURS;
}

/* a command a script runs: SAPP's own, else the server's; TRUE if done */
static boolean sapp_execute(
	char const *text,
	long player_number,
	char *output,
	long output_size)
{
	int result = lua_sapp_command(text, player_number, output, output_size);
	char words[1][128];

	if (result == LUA_SAPP_COMMAND_DONE)
		return TRUE;
	if (result == LUA_SAPP_COMMAND_REFUSED)
		return FALSE;
	if (sapp_words(text, words, 1) && !_strnicmp(words[0], "sv_", 3))
		return sapp_server_command(text, output, output_size);
	{
		char key[160];

		snprintf(key, sizeof(key), "command %s", words[0]);
		lua_log_once(key, "execute_command: %s is not a command this server has: skipped", words[0]);
	}
	return FALSE;
}

/* execute_command(command, [player], [echo]) */
static int sapp_lua_execute_command(
	lua_State *state)
{
	char const *text = luaL_checkstring(state, 1);
	long number = (long)luaL_optinteger(state, 2, 0);
	char output[SAPP_OUTPUT_SIZE];
	boolean ok;

	output[0] = 0;
	ok = sapp_execute(text, number, output, (long)sizeof(output));
	if (output[0])
	{
		char clean[SAPP_OUTPUT_SIZE];

		sapp_clean_text(output, clean, sizeof(clean));
		lua_log("%s: execute_command(%s): %s", lua_script_from_state(state)->name, text, clean);
	}
	lua_pushboolean(state, ok);
	return 1;
}

static boolean sapp_run_sequence(
	char const *text,
	long number)
{
	char command[512];
	boolean ok = TRUE;

	while (*text)
	{
		size_t length = strcspn(text, ";");
		char output[SAPP_OUTPUT_SIZE];

		snprintf(command, sizeof(command), "%.*s", (int)MIN(length, sizeof(command) - 1), text);
		output[0] = 0;
		/* (w8 <seconds>: the rest of the sequence that much later) */
		if (!_strnicmp(command + strspn(command, " "), "w8", 2) && (command[strspn(command, " ") + 2] == ' ' ||
			!command[strspn(command, " ") + 2]))
		{
			double seconds = atof(command + strspn(command, " ") + 2);
			char const *rest = text + length + (text[length] == ';' ? 1 : 0);

			if (*rest && sapp.waiting_count < (short)NUMBEROF(sapp.waiting))
			{
				sapp.waiting[sapp.waiting_count].due = system_milliseconds() + (unsigned long)(seconds * 1000.0);
				sapp.waiting[sapp.waiting_count].player = number;
				snprintf(sapp.waiting[sapp.waiting_count].text, sizeof(sapp.waiting[0].text), "%s", rest);
				sapp.waiting_count++;
			}
			break;
		}
		if (command[strspn(command, " ")])
			ok &= sapp_execute(command, number, output, (long)sizeof(output)) ? TRUE : FALSE;
		text += length;
		if (*text == ';')
			text++;
	}
	return ok;
}

/* execute_command_sequence(commands, [player], [echo]): split at ; */
static int sapp_lua_execute_command_sequence(
	lua_State *state)
{
	lua_pushboolean(state, sapp_run_sequence(luaL_checkstring(state, 1), (long)luaL_optinteger(state, 2, 0)));
	return 1;
}

/* ---------- the API in a script's state */

/* what SAPP's scripts took from LuaJIT on top of the sandbox's Lua 5.1
shims (lua_scripting.c's lua_compat_shims: bit, unpack, loadstring,
math.pow, table.getn): string.format taking a number with a fraction for
%d (dropped, as LuaJIT does), and require of "bit" (and of "ffi", which
explains itself: native code is never loaded) */
static char const sapp_prelude[] =
	"do local format = string.format\n"
	" string.format = function(f, ...) local a = table.pack(...) local i = 0\n"
	"  for spec, conv in tostring(f):gmatch('%%([-+ #0]*%d*%.?%d*)([%a%%])') do\n"
	"   if conv ~= '%' then i = i + 1\n"
	"    if (conv == 'd' or conv == 'i' or conv == 'x' or conv == 'X' or conv == 'o' or conv == 'c' or conv == 'u') "
	"and type(a[i]) == 'number' and math.type(a[i]) == 'float' then\n"
	"     local v = a[i] a[i] = math.tointeger(v >= 0 and math.floor(v) or math.ceil(v)) or 0 end end end\n"
	"  return format(f, table.unpack(a, 1, a.n)) end end\n"
	"if package and package.preload then\n"
	" package.preload['bit'] = function() return bit end\n"
	" package.preload['ffi'] = function() error('ffi: native code is never loaded on this server', 2) end end\n";

static void sapp_register_memory(
	lua_State *state)
{
	static struct { char const *name; int type; } const names[] =
	{
		{ "byte", _sapp_u8 }, { "char", _sapp_i8 }, { "word", _sapp_u16 }, { "short", _sapp_i16 },
		{ "dword", _sapp_u32 }, { "int", _sapp_i32 }, { "float", _sapp_f32 }, { "double", _sapp_f64 },
	};
	short index;

	for (index = 0; index < (short)NUMBEROF(names); index++)
	{
		char name[32];

		snprintf(name, sizeof(name), "read_%s", names[index].name);
		lua_pushinteger(state, names[index].type);
		lua_pushcclosure(state, sapp_lua_read, 1);
		lua_setglobal(state, name);
		snprintf(name, sizeof(name), "write_%s", names[index].name);
		lua_pushinteger(state, names[index].type);
		lua_pushcclosure(state, sapp_lua_write, 1);
		lua_setglobal(state, name);
	}
	lua_register(state, "read_bit", sapp_lua_read_bit);
	lua_register(state, "write_bit", sapp_lua_write_bit);
	lua_register(state, "read_vector3d", sapp_lua_read_vector3d);
	lua_register(state, "write_vector3d", sapp_lua_write_vector3d);
	lua_register(state, "read_string", sapp_lua_read_string);
	lua_register(state, "write_string", sapp_lua_write_string);
	lua_register(state, "safe_read", sapp_lua_nothing);
	lua_register(state, "safe_write", sapp_lua_nothing);
	lua_register(state, "sig_scan", sapp_lua_sig_scan);
}

static void sapp_register_unsupported(
	lua_State *state,
	char const *name)
{
	lua_pushstring(state, name);
	lua_pushcclosure(state, sapp_lua_unsupported, 1);
	lua_setglobal(state, name);
}

static void sapp_api_register(
	lua_State *state)
{
	static luaL_Reg const functions[] =
	{
		{ "register_callback", sapp_lua_register_callback },
		{ "unregister_callback", sapp_lua_unregister_callback },
		{ "say", sapp_lua_say },
		{ "say_all", sapp_lua_say_all },
		{ "rprint", sapp_lua_rprint },
		{ "cprint", sapp_lua_cprint },
		{ "timer", sapp_lua_timer },
		{ "get_var", sapp_lua_get_var },
		{ "set_var", sapp_lua_set_var },
		{ "add_var", sapp_lua_add_var },
		{ "del_var", sapp_lua_del_var },
		{ "player_present", sapp_lua_player_present },
		{ "player_alive", sapp_lua_player_alive },
		{ "get_player", sapp_lua_get_player },
		{ "get_dynamic_player", sapp_lua_get_dynamic_player },
		{ "get_object_memory", sapp_lua_get_object_memory },
		{ "to_real_index", sapp_lua_to_real_index },
		{ "to_player_index", sapp_lua_to_player_index },
		{ "rand", sapp_lua_rand },
		{ "kill", sapp_lua_kill },
		{ "lookup_tag", sapp_lua_lookup_tag },
		{ "spawn_object", sapp_lua_spawn_object },
		{ "destroy_object", sapp_lua_destroy_object },
		{ "assign_weapon", sapp_lua_assign_weapon },
		{ "drop_weapon", sapp_lua_drop_weapon },
		{ "enter_vehicle", sapp_lua_enter_vehicle },
		{ "exit_vehicle", sapp_lua_exit_vehicle },
		{ "camo", sapp_lua_camo },
		{ "powerup_interact", sapp_lua_powerup_interact },
		{ "sync_ammo", sapp_lua_nothing },
		{ "intersect", sapp_lua_intersect },
		{ "spawn_projectile", sapp_lua_spawn_projectile },
		{ "execute_command", sapp_lua_execute_command },
		{ "execute_command_sequence", sapp_lua_execute_command_sequence },
	};
	static char const *const unsupported[] =
	{
		"spawn_object_location",
	};
	short index;
	int event;

	for (index = 0; index < (short)NUMBEROF(functions); index++)
		lua_register(state, functions[index].name, functions[index].func);
	sapp_register_memory(state);
	for (index = 0; index < (short)NUMBEROF(unsupported); index++)
		sapp_register_unsupported(state, unsupported[index]);
	lua_createtable(state, 0, number_of_sapp_events);
	for (event = 0; event < number_of_sapp_events; event++)
	{
		lua_pushinteger(state, event);
		lua_setfield(state, -2, sapp_event_names[event]);
	}
	lua_setglobal(state, "cb");
	lua_pushstring(state, "CE");
	lua_setglobal(state, "halo_type");
	lua_pushstring(state, SAPP_API_VERSION);
	lua_setglobal(state, "lua_api_version");
	lua_pushstring(state, SAPP_VERSION);
	lua_setglobal(state, "sapp_version");
	lua_pushinteger(state, 1);
	lua_setglobal(state, "pid");
	if (luaL_loadbufferx(state, sapp_prelude, sizeof(sapp_prelude) - 1, "=sapp", "t") != LUA_OK ||
		lua_pcall(state, 0, 0, 0) != LUA_OK)
	{
		lua_log_error(state, "sapp prelude");
	}
}

/* the script's chunk run, its api_version checked, then its OnScriptLoad */
static boolean sapp_api_run(
	struct lua_script *script,
	char const *chunk,
	unsigned int size)
{
	lua_State *state = script->state;
	char chunk_name[LUA_SCRIPT_NAME_LENGTH + 1];
	char const *version;

	/* (the game's malloc and free, cseries.h's: no calloc of the C
	library's, which the game's free would not know) */
	script->extension = malloc(sizeof(struct sapp_script));
	script->close = sapp_script_closed;
	if (!script->extension)
		return FALSE;
	memset(script->extension, 0, sizeof(struct sapp_script));
	/* its modules: the scripts' folder (json.lua, SPCLib's libraries); its
	data: a folder of its own */
	snprintf(script->modules, sizeof(script->modules), "%s", SAPP_SCRIPTS);
	snprintf(script->data, sizeof(script->data), "%s\\data\\%s", SAPP_SCRIPTS, script->name);
	snprintf(chunk_name, sizeof(chunk_name), "=%s", script->name);
	if (luaL_loadbufferx(state, chunk, size, chunk_name, "t") != LUA_OK)
	{
		lua_log_error(state, script->name);
		lua_log("%s: did not load", script->name);
		return FALSE;
	}
	if (lua_script_pcall(state, 0, 0) != LUA_OK)
	{
		lua_log_error(state, script->name);
		lua_log("%s: did not load", script->name);
		return FALSE;
	}
	lua_getglobal(state, "api_version");
	version = lua_tostring(state, -1);
	if (!version)
	{
		lua_pop(state, 1);
		lua_log("%s: has no api_version (SAPP refuses such a script): not loaded", script->name);
		return FALSE;
	}
	if (strtol(version, NULL, 10) != SAPP_API_MAJOR)
		lua_log("%s: asks for SAPP's Lua API %s; this server's is %s: it may not work", script->name, version,
			SAPP_API_VERSION);
	lua_pop(state, 1);
	script->loaded = TRUE;
	if (lua_getglobal(state, "OnScriptLoad") == LUA_TFUNCTION)
	{
		if (sapp_pcall(script, 0, 0, "OnScriptLoad") != LUA_OK)
		{
			script->loaded = FALSE;
			lua_log("%s: its OnScriptLoad failed: not loaded", script->name);
			return FALSE;
		}
	}
	else
	{
		lua_pop(state, 1);
		lua_log("%s: has no OnScriptLoad", script->name);
	}
	return TRUE;
}

static boolean sapp_name_valid(
	char const *name)
{
	size_t index;

	if (!name[0] || strlen(name) + 5 >= LUA_SCRIPT_NAME_LENGTH)
		return FALSE;
	for (index = 0; name[index]; index++)
	{
		char character = name[index];

		if (!((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
			(character >= '0' && character <= '9') || character == '_' || character == '-' || character == '.' ||
			character == ' '))
		{
			return FALSE;
		}
	}
	return !strstr(name, "..");
}

static boolean sapp_script_load(
	char const *given,
	char *output,
	long output_size)
{
	char name[LUA_SCRIPT_NAME_LENGTH], path[LUA_PATH_LENGTH * 2], where[LUA_PATH_LENGTH];
	char *text;
	unsigned int size = 0;
	struct lua_script *script;
	size_t length;

	snprintf(name, sizeof(name), "%s", given);
	length = strlen(name);
	if (length > 4 && !_stricmp(name + length - 4, ".lua"))
		name[length - 4] = 0;
	if (!sapp_name_valid(name))
	{
		sapp_output(output, output_size, "%s: not a script's name\n", given);
		return FALSE;
	}
	if (!sapp.enabled)
	{
		sapp_output(output, output_size, "lua is 0: lua 1 turns scripts on\n");
		return FALSE;
	}
	if (sapp_script_index(name) >= 0)
	{
		sapp_output(output, output_size, "%s is loaded already\n", name);
		return FALSE;
	}
	snprintf(path, sizeof(path), "%s\\%s.lua", SAPP_SCRIPTS, name);
	text = lua_script_read_file(path, &size);
	if (!text)
	{
		sapp_output(output, output_size, "sapp/lua/%s.lua: not found\n", name);
		return FALSE;
	}
	snprintf(where, sizeof(where), "sapp\\lua\\%s.lua", name);
	{
		/* (its own state, then its folders set before it runs: its modules
		are the scripts' folder's, its data its own) */
		script = lua_script_load_api(SAPP_ROOT, name, where, _lua_script_sapp, FALSE, text, size,
			sapp_api_register, sapp_api_run);
	}
	free(text);
	if (!script)
	{
		sapp_output(output, output_size, "%s did not load (the log says why)\n", name);
		return FALSE;
	}
	sapp_output(output, output_size, "%s loaded\n", name);
	return TRUE;
}

static void sapp_script_unload(
	char const *given,
	char *output,
	long output_size)
{
	char name[LUA_SCRIPT_NAME_LENGTH];
	size_t length;
	int index;

	snprintf(name, sizeof(name), "%s", given);
	length = strlen(name);
	if (length > 4 && !_stricmp(name + length - 4, ".lua"))
		name[length - 4] = 0;
	index = sapp_script_index(name);
	if (index < 0)
	{
		sapp_output(output, output_size, "%s is not loaded\n", name);
		return;
	}
	/* (from a script's call: once it is over, so that no script moves
	while one runs) */
	if (lua_running_script)
	{
		struct sapp_script *sapp_script = sapp_extension(&lua_scripts[index]);

		if (sapp_script)
			sapp_script->unload = TRUE;
		sapp_output(output, output_size, "%s unloads once its call is over\n", name);
		return;
	}
	lua_script_close_index(index);
	sapp_output(output, output_size, "%s unloaded\n", name);
}

/* the scripts that asked to be unloaded (or are stopped) closed */
static void sapp_close_unloaded(
	void)
{
	int index;

	for (index = lua_script_count - 1; index >= 0; index--)
	{
		struct sapp_script *sapp_script = sapp_extension(&lua_scripts[index]);

		if (sapp_script && sapp_script->unload && !lua_running_script)
			lua_script_close_index(index);
	}
}

/* sapp/init.txt, once the server first hosts */
static void sapp_run_init(
	void)
{
	FILE *file = fopen(SAPP_INIT, "r");
	char line[512];
	int lines = 0;

	if (!file)
		return;
	platform_log("lua: running sapp/init.txt");
	while (fgets(line, sizeof(line), file) && lines++ < SAPP_INIT_LINES)
	{
		char output[SAPP_OUTPUT_SIZE];
		size_t length = strlen(line);
		char const *start = line + strspn(line, " \t");

		while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r'))
			line[--length] = 0;
		if (!*start || *start == '#' || (start[0] == '/' && start[1] == '/') || *start == ';')
			continue;
		output[0] = 0;
		if (!sapp_execute(start, 0, output, (long)sizeof(output)) && !output[0])
			continue;
		if (output[0])
		{
			char clean[SAPP_OUTPUT_SIZE];

			sapp_clean_text(output, clean, sizeof(clean));
			platform_log("lua: init.txt: %s: %s", start, clean);
		}
	}
	fclose(file);
}

/* ---------- the server's and the game's events */

static boolean sapp_any_script(
	void)
{
	int index;

	for (index = 0; index < lua_script_count; index++)
	{
		if (lua_scripts[index].kind == _lua_script_sapp)
			return TRUE;
	}
	return FALSE;
}

static void sapp_game_start(
	void)
{
	sapp.game_running = TRUE;
	sapp.disabled_tag_count = 0;
	sapp.no_vehicles = FALSE;
	sapp.no_objects = FALSE;
	sapp.game_ended = FALSE;
	sapp.game_start_tick = game_time_initialized() ? (long)game_time_get() : 0;
	if (sapp_wanted(_sapp_game_start))
		sapp_raise(_sapp_game_start, NULL, 0, NULL, NULL);
}

static void sapp_game_end(
	void)
{
	if (!sapp.game_running || sapp.game_ended)
		return;
	sapp.game_ended = TRUE;
	if (sapp_wanted(_sapp_game_end))
		sapp_raise(_sapp_game_end, NULL, 0, NULL, NULL);
}

void lua_sapp_map_load(
	void)
{
	long number;

	/* (each player's units and weapons begin anew) */
	for (number = 0; number < SAPP_MAXIMUM_PLAYERS; number++)
	{
		struct sapp_player *player = &sapp.players[number];
		short slot;

		player->unit_index = NONE;
		player->vehicle_index = NONE;
		player->handle = NONE;
		player->score = 0;
		player->alive_ticks = 0;
		for (slot = 0; slot < 4; slot++)
			player->weapons[slot] = NONE;
	}
	if (!game_engine_running())
		return;
	sapp_game_start();
}

void lua_sapp_map_unload(
	void)
{
	sapp_game_end();
	sapp.game_running = FALSE;
}

/* players joining and leaving (every frame, a game running or not) */
static void sapp_update_players(
	void)
{
	long number;

	for (number = 1; number <= sapp_maximum_players(); number++)
	{
		struct sapp_player *player = &sapp.players[number - 1];
		struct network_player *network_player = sapp_network_player(number);
		boolean present = network_player != NULL;

		/* (a player in the slot gone and another come in one frame: the
		other's machine) */
		if (present && player->present && player->machine_index != network_player->machine_index)
		{
			player->present = FALSE;
			if (player->joined)
				sapp_raise_player(_sapp_leave, number);
			player->joined = FALSE;
		}
		/* (a player joins a game being played, as on SAPP's servers, which
		have no lobby: one who came in in the lobby joins as the game starts,
		after its EVENT_GAME_START) */
		if (present && !player->present && (!sapp.game_running || sapp.game_ended || !game_engine_running()))
			continue;
		if (present && !player->present)
		{
			memset(player, 0, sizeof(*player));
			player->present = TRUE;
			player->machine_index = network_player->machine_index;
			player->unit_index = NONE;
			player->vehicle_index = NONE;
			player->handle = NONE;
			player->weapons[0] = player->weapons[1] = player->weapons[2] = player->weapons[3] = NONE;
			player->team_index = network_player->team_index;
			sapp_raise_player(_sapp_prejoin, number);
			/* (kicked by its EVENT_PREJOIN: no join) */
			if (!sapp_network_player(number))
			{
				player->present = FALSE;
				continue;
			}
			player->joined = TRUE;
			sapp_raise_player(_sapp_join, number);
		}
		else if (!present && player->present)
		{
			player->present = FALSE;
			if (player->joined)
				sapp_raise_player(_sapp_leave, number);
			player->joined = FALSE;
		}
	}
}

/* the sequences' commands whose w8 is over */
static void sapp_run_waiting(
	void)
{
	short index;

	for (index = 0; index < sapp.waiting_count; index++)
	{
		char text[256];
		long player = sapp.waiting[index].player;

		if ((long)(system_milliseconds() - sapp.waiting[index].due) < 0)
			continue;
		snprintf(text, sizeof(text), "%s", sapp.waiting[index].text);
		sapp.waiting[index] = sapp.waiting[--sapp.waiting_count];
		index--;
		sapp_run_sequence(text, player);
	}
}

void lua_sapp_update(
	void)
{
	/* (the scripts' rcon: players' commands in, lines to them out) */
	script_rcon_update();
	if (!sapp.init_run && global_network_game_server_get())
	{
		sapp.init_run = TRUE;
		sapp_run_init();
	}
	if (!sapp_any_script())
	{
		/* (no script: what players are here is still known, so a script
		loaded later is not told of them as joining) */
		long number;

		for (number = 1; number <= sapp_maximum_players(); number++)
		{
			struct network_player *network_player = sapp_network_player(number);

			sapp.players[number - 1].present = network_player != NULL;
			sapp.players[number - 1].joined = network_player != NULL;
			if (network_player)
				sapp.players[number - 1].machine_index = network_player->machine_index;
		}
		return;
	}
	sapp_update_players();
	sapp_timers();
	sapp_run_waiting();
	if (sapp.game_running && !sapp.game_ended && game_engine_running() && game_engine_postgame_mode() != 0)
		sapp_game_end();
	sapp_close_unloaded();
}

/* what changed of each player in a tick: spawns, deaths' ends, vehicles,
weapons, teams and scores */
static void sapp_tick_players(
	void)
{
	long number;

	for (number = 1; number <= sapp_maximum_players(); number++)
	{
		struct sapp_player *player = &sapp.players[number - 1];
		struct player_datum *datum;
		long unit_index, vehicle_index = NONE, team, score = 0;
		long weapons[4] = { NONE, NONE, NONE, NONE };
		struct unit_datum *unit = NULL;
		short slot;

		if (!player->present || !player->joined)
			continue;
		datum = sapp_player_datum(number);
		if (!datum)
		{
			player->unit_index = NONE;
			continue;
		}
		player->handle = sapp_player_handle(number);
		unit_index = sapp_player_unit(number);
		if (unit_index != NONE)
		{
			unit = (struct unit_datum *)object_get(unit_index);
			vehicle_index = unit->object.parent_object_index;
			for (slot = 0; slot < 4 && slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
				weapons[slot] = unit->unit.weapon_object_indices[slot];
		}
		team = datum->team_index;
		if (game_engine && game_engine->get_player_score && player->handle != NONE)
			score = game_engine->get_player_score(player->handle, _get_score_individual);

		/* a spawn: its unit new */
		if (unit_index != NONE && unit_index != player->unit_index)
		{
			player->unit_index = unit_index;
			player->vehicle_index = vehicle_index;
			for (slot = 0; slot < 4; slot++)
				player->weapons[slot] = weapons[slot];
			player->alive_ticks = 0;
			sapp_raise_player(_sapp_prespawn, number);
			sapp_raise_player(_sapp_spawn, number);
			continue;
		}
		if (unit_index == NONE)
		{
			player->unit_index = NONE;
			player->vehicle_index = NONE;
		}
		else
		{
			/* once a second alive */
			if (++player->alive_ticks >= TICKS_PER_SECOND)
			{
				player->alive_ticks = 0;
				sapp_raise_player(_sapp_alive, number);
			}
			if (vehicle_index != player->vehicle_index)
			{
				long was = player->vehicle_index;

				player->vehicle_index = vehicle_index;
				if (was != NONE)
					sapp_raise_player(_sapp_vehicle_exit, number);
				if (vehicle_index != NONE && sapp_wanted(_sapp_vehicle_enter))
				{
					struct sapp_argument arguments[2];
					char seat[8];

					snprintf(seat, sizeof(seat), "%d", (int)unit->unit.parent_seat_index);
					arguments[0] = sapp_integer(number);
					arguments[1] = sapp_string(seat);
					sapp_raise(_sapp_vehicle_enter, arguments, 2, NULL, NULL);
				}
			}
			for (slot = 0; slot < 4; slot++)
			{
				if (weapons[slot] == player->weapons[slot])
					continue;
				if (player->weapons[slot] != NONE && sapp_wanted(_sapp_weapon_drop))
				{
					struct sapp_argument arguments[2];
					char text[8];

					snprintf(text, sizeof(text), "%d", slot + 1);
					arguments[0] = sapp_integer(number);
					arguments[1] = sapp_string(text);
					sapp.event_index = slot + 1;
					sapp_raise(_sapp_weapon_drop, arguments, 2, NULL, NULL);
					sapp.event_index = NONE;
				}
				if (weapons[slot] != NONE && sapp_wanted(_sapp_weapon_pickup))
				{
					struct sapp_argument arguments[3];
					char text[8];

					snprintf(text, sizeof(text), "%d", slot + 1);
					arguments[0] = sapp_integer(number);
					arguments[1] = sapp_string(text);
					arguments[2] = sapp_string("1");
					sapp.event_index = slot + 1;
					sapp.event_type = 1;
					sapp_raise(_sapp_weapon_pickup, arguments, 3, NULL, NULL);
					sapp.event_index = NONE;
					sapp.event_type = NONE;
				}
				player->weapons[slot] = weapons[slot];
			}
		}
		if (team != player->team_index)
		{
			player->team_index = team;
			if (sapp_teams())
				sapp_raise_player(_sapp_team_switch, number);
		}
		if (score > player->score)
		{
			player->score = score;
			sapp_raise_player(_sapp_score, number);
		}
		else
		{
			player->score = score;
		}
	}
}

void lua_sapp_tick(
	void)
{
	if (!sapp_any_script() || !game_engine_running())
		return;
	if (!sapp.game_running)
		sapp_game_start();
	/* (the players who came in before it began join now) */
	sapp_update_players();
	if (sapp.game_ended)
		return;
	sapp_tick_players();
	if (sapp_wanted(_sapp_tick))
		sapp_raise(_sapp_tick, NULL, 0, NULL, NULL);
	sapp_close_unloaded();
}

boolean lua_sapp_command_event(
	char const *text,
	int environment,
	long player_number)
{
	struct sapp_argument arguments[4];

	if (!sapp_wanted(_sapp_command))
		return TRUE;
	arguments[0] = sapp_integer(player_number);
	arguments[1] = sapp_string(text);
	arguments[2] = sapp_integer(environment);
	arguments[3] = sapp_string("");
	return sapp_raise(_sapp_command, arguments, 4, NULL, NULL);
}

boolean lua_sapp_player_blocked(
	long player_index,
	boolean vehicles)
{
	long number = sapp_number_of_handle(player_index);
	struct sapp_player *player;

	if (number < 1 || number > sapp_maximum_players())
		return FALSE;
	player = &sapp.players[number - 1];
	return player->present && (vehicles ? player->block_vehicles : player->block_objects);
}

/* a player's command (from chat, or rcon) that no script blocked: SAPP's
own, for a player of a role, and its output back to them */
static void sapp_player_command(
	long number,
	char const *command)
{
	char output[SAPP_OUTPUT_SIZE];

	if (sapp_player_level(number) < 1)
		return;
	output[0] = 0;
	if (lua_sapp_command(command, number, output, (long)sizeof(output)) != LUA_SAPP_COMMAND_NOT_OURS && output[0])
	{
		struct network_player *player = sapp_network_player(number);
		char clean[256];

		sapp_clean_text(output, clean, sizeof(clean));
		if (!player || !script_rcon_tell(player->machine_index, player->controller_index, clean))
			sapp_tell(number, clean);
	}
}

boolean lua_sapp_rcon(
	long machine_index,
	char const *password,
	char const *command)
{
	struct sapp_argument arguments[4];
	long number;

	if (!sapp_any_script() || !command || !command[0])
		return FALSE;
	/* (the machine's first player is its rcon's: SAPP knows one player a
	client) */
	for (number = 1; number <= sapp_maximum_players(); number++)
	{
		struct network_player *player = sapp_network_player(number);

		if (player && player->machine_index == machine_index)
			break;
	}
	if (number > sapp_maximum_players())
		return FALSE;
	if (sapp_wanted(_sapp_command))
	{
		arguments[0] = sapp_integer(number);
		arguments[1] = sapp_string(command);
		arguments[2] = sapp_integer(LUA_SAPP_FROM_RCON);
		arguments[3] = sapp_string(password ? password : "");
		if (!sapp_raise(_sapp_command, arguments, 4, NULL, NULL))
			return TRUE;
	}
	/* (no script took it: SAPP's own, for a player of a role; never the
	server's own commands, whatever the password) */
	sapp_player_command(number, command);
	return TRUE;
}

boolean lua_sapp_chat(
	long player_list_index,
	int scope,
	char const *text,
	int length)
{
	char line[256];
	long number = player_list_index + 1;
	boolean allow = TRUE;

	if (!sapp_any_script() || number < 1 || number > sapp_maximum_players())
		return TRUE;
	snprintf(line, sizeof(line), "%.*s", MIN(length, (int)sizeof(line) - 1), text);
	if (sapp_wanted(_sapp_chat))
	{
		struct sapp_argument arguments[3];

		arguments[0] = sapp_integer(number);
		arguments[1] = sapp_string(line);
		arguments[2] = sapp_integer(scope);
		allow = sapp_raise(_sapp_chat, arguments, 3, NULL, NULL);
	}
	/* a command: the scripts', and nobody hears it */
	if (line[0] == '/' || line[0] == '\\')
	{
		/* (no script took it: SAPP's own, for a player of a role) */
		if (line[1] && lua_sapp_command_event(line + 1, LUA_SAPP_FROM_CHAT, number))
			sapp_player_command(number, line + 1);
		return FALSE;
	}
	return allow;
}

void lua_sapp_player_killed(
	long killing_player_index,
	long killing_object_index,
	long dead_player_index,
	int friendly_fire)
{
	long victim = sapp_number_of_handle(dead_player_index);
	long killer = sapp_number_of_handle(killing_player_index);
	struct sapp_argument arguments[2];
	char victim_text[16], killer_text[16];

	if (!sapp_any_script() || !victim)
		return;
	/* (SAPP's killer: a player's number, 0 for a vehicle's or the AI's, -1
	for none: a fall, the server) */
	if (!killer)
		killer = killing_object_index != NONE ? 0 : -1;
	snprintf(victim_text, sizeof(victim_text), "%ld", victim);
	snprintf(killer_text, sizeof(killer_text), "%ld", killer);
	sapp.event_killer = killer;
	sapp.event_killed = victim;
	if (killer > 0 && killer != victim)
	{
		arguments[0] = sapp_integer(killer);
		arguments[1] = sapp_string(victim_text);
		if (sapp_wanted(_sapp_kill))
			sapp_raise(_sapp_kill, arguments, 2, NULL, NULL);
		if (friendly_fire && sapp_wanted(_sapp_betray))
			sapp_raise(_sapp_betray, arguments, 2, NULL, NULL);
	}
	if (killer == victim)
		sapp_raise_player(_sapp_suicide, victim);
	arguments[0] = sapp_integer(victim);
	arguments[1] = sapp_string(killer_text);
	if (sapp_wanted(_sapp_die))
		sapp_raise(_sapp_die, arguments, 2, NULL, NULL);
	sapp.event_killer = NONE;
	sapp.event_killed = NONE;
}

int lua_sapp_damage(
	long object_index,
	long definition_index,
	long owner_player_index,
	long owner_object_index,
	float *amount,
	char const *material,
	int backtap)
{
	struct unit_datum *unit;
	struct sapp_argument arguments[6];
	long victim, causer;
	boolean has_changed = FALSE;
	lua_Number changed = 0;
	boolean allow;

	if (!sapp_any_script() || !sapp_wanted(_sapp_damage_application))
		return TRUE;
	unit = unit_try_and_get(object_index);
	if (!unit || unit->unit.player_index == NONE)
		return TRUE;
	victim = sapp_number_of_handle(unit->unit.player_index);
	if (!victim)
		return TRUE;
	causer = sapp_number_of_handle(owner_player_index);
	(void)owner_object_index;
	arguments[0] = sapp_integer(victim);
	arguments[1] = sapp_integer(causer);
	arguments[2] = sapp_integer((lua_Integer)(unsigned int)definition_index);
	arguments[3] = sapp_number(*amount);
	arguments[4] = sapp_string(material ? material : "");
	arguments[5] = sapp_integer(backtap ? 1 : 0);
	allow = sapp_raise(_sapp_damage_application, arguments, 6, &has_changed, &changed);
	if (allow && has_changed && changed >= 0)
		*amount = (float)changed;
	return allow;
}

int lua_sapp_object_new(
	long *definition_index,
	long owner_player_index,
	long owner_object_index)
{
	struct sapp_argument arguments[5];
	boolean has_changed = FALSE;
	lua_Number changed = 0;
	boolean allow;

	if (!game_engine_running())
		return TRUE;
	/* (SAPP's disable_object and the like, for the game's own objects) */
	if (!sapp.spawning && (sapp.disabled_tag_count || sapp.no_vehicles || sapp.no_objects))
	{
		short index;
		short type = object_definition_index_to_object_type(*definition_index);

		for (index = 0; index < sapp.disabled_tag_count; index++)
		{
			if (sapp.disabled_tags[index] == *definition_index)
				return FALSE;
		}
		if (sapp.no_vehicles && type == _object_type_vehicle && owner_player_index == NONE)
			return FALSE;
		if (sapp.no_objects && owner_player_index == NONE && owner_object_index == NONE &&
			(type == _object_type_weapon || type == _object_type_equipment || type == _object_type_vehicle))
		{
			return FALSE;
		}
	}
	if (!sapp_any_script() || !sapp_wanted(_sapp_object_spawn))
		return TRUE;
	arguments[0] = sapp_integer(sapp_number_of_handle(owner_player_index));
	arguments[1] = sapp_integer((lua_Integer)(unsigned int)*definition_index);
	arguments[2] = sapp_integer((lua_Integer)(unsigned int)owner_object_index);
	arguments[3] = sapp_integer((lua_Integer)0xFFFFFFFFu);
	arguments[4] = sapp_integer(sapp.spawning ? 1 : 0);
	allow = sapp_raise(_sapp_object_spawn, arguments, 5, &has_changed, &changed);
	/* (another tag: an object's, Twiddlings' tag index says) */
	if (allow && has_changed && changed > 0 && changed < 4294967296.0)
	{
		long replacement = (long)(unsigned int)(unsigned long long)changed;

		if (twiddlings_tag_instance_address(replacement))
			*definition_index = replacement;
	}
	return allow;
}

#endif
