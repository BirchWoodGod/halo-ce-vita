/*
LUA_SAPP.H

The dedicated server's Lua scripts, written for SAPP's Lua API (the Halo PC
and Custom Edition server mod's), run by the server program
(port/linux/game/lua_sapp.c): the server's and the game's calls into them.
Only the server program (HALO_SERVER) with Lua (HALO_LUA) has them; every
other build compiles each call to nothing. Nothing runs until the server's
operator loads a script (sapp/init.txt, or lua_load on the console).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef LUA_SAPP_H
#define LUA_SAPP_H

#if defined(HALO_LUA) && defined(HALO_SERVER)

/* where a command came from, as SAPP's EVENT_COMMAND tells it */
enum
{
	LUA_SAPP_FROM_CONSOLE = 0,
	LUA_SAPP_FROM_RCON = 1,
	LUA_SAPP_FROM_CHAT = 2,
};

/* what lua_sapp_command did with a command line */
enum
{
	/* nothing: not a script's or SAPP's command, the server's own runs it */
	LUA_SAPP_COMMAND_NOT_OURS = 0,
	/* done (its output in the output given) */
	LUA_SAPP_COMMAND_DONE,
	/* refused, or a script's EVENT_COMMAND blocked it */
	LUA_SAPP_COMMAND_REFUSED,
};

/* each frame of the server (server_commands_update): sapp/init.txt once the
server first hosts, the scripts' timers, players joining and leaving, and
the game's start and end */
void lua_sapp_update(void);
/* a map's game started and ends (lua_scripting_map_load, _map_unload) */
void lua_sapp_map_load(void);
void lua_sapp_map_unload(void);
/* the end of each game tick (lua_scripting_tick): EVENT_TICK, and what
changed of each player this tick (spawns, vehicles, weapons, teams, scores) */
void lua_sapp_tick(void);

/* a command line (the console's, environment LUA_SAPP_FROM_CONSOLE, player
0; or a player's, by their number 1 up): the scripts' EVENT_COMMAND first,
which may block it (TRUE: go on). Then, if the server has no command of
that name, lua_sapp_command: SAPP's own commands (lua_load, k, st, ...);
LUA_SAPP_COMMAND_* */
boolean lua_sapp_command_event(char const *text, int environment, long player_number);
int lua_sapp_command(char const *text, long player_number, char *output, long output_size);

/* a player's rcon command (script_rcon.c: a Chupathingy player's over Delta
Peer, a Custom Edition player's rcon request), by their machine: the
scripts' EVENT_COMMAND (environment LUA_SAPP_FROM_RCON, with the password
as given), then, if no script blocked it, SAPP's own commands for a player
of a role, as from chat. Never the server's own commands. FALSE when no
script or player took it */
boolean lua_sapp_rcon(long machine_index, char const *password, char const *command);

/* a player's chat line (their place in the player list, 0 up; scope 0
everyone, 1 their team), before it is passed on: FALSE when a script blocked
it, or it was a command (a line beginning with / or \), which nobody else
sees */
boolean lua_sapp_chat(long player_list_index, int scope, char const *text, int length);

/* players.c: whether a script keeps this player (their handle) from
picking anything up (block_all_objects) or, with vehicles, from entering a
vehicle (block_all_vehicles) */
boolean lua_sapp_player_blocked(long player_index, boolean vehicles);

/* game_engine_player_killed: a player died (players by their handles; the
killing object NONE for none); EVENT_KILL, _BETRAY, _SUICIDE, _DIE */
void lua_sapp_player_killed(long killing_player_index, long killing_object_index, long dead_player_index,
	int friendly_fire);

/* object_cause_damage: damage (its tag's handle, its amount) about to be done
to an object, by a player (handle, NONE for none) or another object; if the
object is a player's unit, EVENT_DAMAGE_APPLICATION, which may change the
amount or block it (FALSE) */
int lua_sapp_damage(long object_index, long definition_index, long owner_player_index, long owner_object_index,
	float *amount, char const *material, int backtap);

/* object_new: an object about to be made, of the tag definition_index, by
a player (handle, NONE for none) or with a parent (NONE for none); the
scripts' EVENT_OBJECT_SPAWN may block it (FALSE) or give another tag */
int lua_sapp_object_new(long *definition_index, long owner_player_index, long owner_object_index);

#else

#define lua_sapp_update() ((void)0)
#define lua_sapp_map_load() ((void)0)
#define lua_sapp_map_unload() ((void)0)
#define lua_sapp_tick() ((void)0)
#define lua_sapp_command_event(text, environment, player_number) \
	((void)(text), (void)(environment), (void)(player_number), 1)
#define lua_sapp_command(text, player_number, output, output_size) \
	((void)(text), (void)(player_number), (void)(output), (void)(output_size), 0)
#define lua_sapp_rcon(machine_index, password, command) \
	((void)(machine_index), (void)(password), (void)(command), 0)
#define lua_sapp_chat(player_list_index, scope, text, length) \
	((void)(player_list_index), (void)(scope), (void)(text), (void)(length), 1)
#define lua_sapp_player_blocked(player_index, vehicles) ((void)(player_index), (void)(vehicles), 0)
#define lua_sapp_player_killed(killing_player_index, killing_object_index, dead_player_index, friendly_fire) \
	((void)(killing_player_index), (void)(killing_object_index), (void)(dead_player_index), (void)(friendly_fire))
#define lua_sapp_damage(object_index, definition_index, owner_player_index, owner_object_index, amount, material, \
	backtap) ((void)(object_index), (void)(definition_index), (void)(owner_player_index), \
	(void)(owner_object_index), (void)(amount), (void)(material), (void)(backtap), 1)
#define lua_sapp_object_new(definition_index, owner_player_index, owner_object_index) \
	((void)(definition_index), (void)(owner_player_index), (void)(owner_object_index), 1)

#endif

#endif
