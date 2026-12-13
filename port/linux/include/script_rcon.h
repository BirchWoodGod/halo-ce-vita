/*
SCRIPT_RCON.H

The scripts' rcon (port/linux/game/script_rcon.c): what a server's Lua
scripts (SAPP's API, lua_sapp.c) and its players' Chimera scripts
(lua_scripting.c) say to each other, as they do on Custom Edition, where a
server script's rprint is the player's rcon response and a client script's
execute_script("rcon <password> <command>") reaches the server's
EVENT_COMMAND. Between Chupathingy machines it rides Delta Peer (SCRIPT_LINE,
SCRIPT_COMMAND: server/docs/lua.md, Scripts' rcon); with a Custom Edition
player, Custom Edition's own rcon messages. Only builds with Lua (HALO_LUA)
have it; the server's half only the server program (HALO_SERVER).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SCRIPT_RCON_H
#define SCRIPT_RCON_H

#ifdef HALO_LUA

/* each frame (lua_sapp_update on the server, main.c's frame on a player's
game): the lines and commands that came in go to the scripts, and the
server's lines waiting go out, at most DELTA_PEER_SCRIPT_RATE a second to
a machine */
void script_rcon_update(void);

/* (a player's game) a line its host's scripts sent (over Delta Peer, or a
Custom Edition server's rcon response): its scripts' "rcon message", then,
unless one hid it, the console */
void script_rcon_line(char const *text);
/* (a player's game) rcon's arguments, "<password> <command>" (the console's
rcon, a Chimera script's execute_script): to the host's scripts. TRUE when
it went */
boolean script_rcon_send(char const *arguments);

#ifdef HALO_SERVER
/* a script's line (printable ASCII, no address: lua_sapp.c's) to a
player's machine, where their scripts read it: a Custom Edition player's
rcon response, or a Chupathingy player's SCRIPT_LINE (kept in order and
paced, up to SCRIPT_RCON_QUEUE waiting). FALSE when their game has neither
(an OpenCE player's, an older build's): the caller says it in chat */
boolean script_rcon_tell(long machine_index, long controller_index, char const *text);
/* a player's rcon command, from their machine (server_ce.c's Custom
Edition players, Delta Peer's): to the scripts on the next update */
void script_rcon_command(long machine_index, char const *password, char const *command);
#else
#define script_rcon_tell(machine_index, controller_index, text) \
	((void)(machine_index), (void)(controller_index), (void)(text), (boolean)0)
#define script_rcon_command(machine_index, password, command) \
	((void)(machine_index), (void)(password), (void)(command))
#endif

#else

#define script_rcon_update() ((void)0)
#define script_rcon_line(text) ((void)(text))
#define script_rcon_send(arguments) ((void)(arguments), (boolean)0)
#define script_rcon_tell(machine_index, controller_index, text) \
	((void)(machine_index), (void)(controller_index), (void)(text), (boolean)0)
#define script_rcon_command(machine_index, password, command) \
	((void)(machine_index), (void)(password), (void)(command))

#endif

#endif
