/*
SCRIPT_RCON.C

The scripts' rcon (script_rcon.h): a server's Lua scripts (SAPP's API) and
its players' Chimera scripts talking, as they do on Custom Edition.

On Custom Edition a server script's rprint(player, text) is that player's
rcon response: their console shows it, and first their Chimera scripts'
"rcon message" callback reads it (and may hide it: a marker line such as
"|ngot_chimera?" is read, never shown). A Chimera script answers with
execute_script("rcon <password> <command>"), the console's rcon, which the
server's scripts get as EVENT_COMMAND (environment 1, with the password).
Game modes are built on it: prop hunt and fake forge, and every script that
asks "$has_chimera" that way.

Here:
  - between Chupathingy machines, over Delta Peer (script_rcon): the
    host's lines go out in order, at most DELTA_PEER_SCRIPT_RATE a second
    to a machine (the rest wait, up to SCRIPT_RCON_QUEUE); a client's
    commands go to the host at most as often (the rest dropped);
  - with a Custom Edition player, Custom Edition's own rcon request and
    response (server_ce.c, ce_session.c);
  - a machine with neither (an OpenCE player's, an older build's) gets the
    server's chat line, as before (lua_sapp.c).
A player's command reaches the server's scripts and nothing else: the
password is the scripts' to read, and never runs a server command. A
player of a role here may run SAPP's own commands with it, as from chat
(lua_sapp_rcon). What a script sends has no address in it (lua_sapp.c
takes them out before it gets here).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifdef HALO_LUA

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "interface/terminal.h"

#include "halo_port_limits.h"
#include "lua_internal.h"
#include "lua_sapp.h"
#include "lua_scripting.h"
#include "script_rcon.h"

#ifdef HALO_GAME_BROWSER
#include "../src/delta_peer.h"
#endif
#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && \
	!defined(HALO_SWITCH_CONSOLE)
#include "ce_session.h"
#define SCRIPT_RCON_CE_SESSION
#endif
#ifdef HALO_SERVER
#include "../host/server_admin.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	/* a line's and a command's characters, at most (Delta Peer's) */
	SCRIPT_RCON_TEXT_SIZE = 255,
	SCRIPT_RCON_PASSWORD_SIZE = 31,
	/* (a player's game) the host's lines waiting for the scripts */
	SCRIPT_RCON_LINES = 128,
	/* (the server) a machine's lines waiting to go, and the commands
	waiting for the scripts */
	SCRIPT_RCON_QUEUE = 512,
	SCRIPT_RCON_COMMANDS = 64,
	/* a machine's lines a second, and at once (Delta Peer's
	DELTA_PEER_SCRIPT_RATE and _BURST) */
	SCRIPT_RCON_RATE = 30,
	SCRIPT_RCON_BURST = 30,
};

/* ---------- a player's game: the host's lines */

static struct
{
	char lines[SCRIPT_RCON_LINES][SCRIPT_RCON_TEXT_SIZE + 1];
	int first;
	int count;
	unsigned long dropped;
	boolean registered;
} client;

/* a line as the console shows it: SAPP's codes taken out (|l |r |c |t
|n, and a color, |nc and 6 hex digits), which Chimera's console reads and
ours doesn't */
static void script_rcon_shown(
	char const *text,
	char *shown,
	size_t size)
{
	size_t length = 0;

	while (*text && length + 1 < size)
	{
		if (text[0] == '|' && text[1] == 'n' && text[2] == 'c')
		{
			int digits = 0;

			text += 3;
			while (digits < 6 && ((*text >= '0' && *text <= '9') || (*text >= 'a' && *text <= 'f') ||
				(*text >= 'A' && *text <= 'F')))
			{
				text++;
				digits++;
			}
			continue;
		}
		if (text[0] == '|' && text[1] && strchr("lrctn", text[1]))
		{
			text += 2;
			continue;
		}
		shown[length++] = *text++;
	}
	shown[length] = 0;
}

void script_rcon_line(
	char const *text)
{
	char *line;

	if (!text)
		return;
	if (client.count == SCRIPT_RCON_LINES)
	{
		/* (the scripts far behind: the oldest goes) */
		client.first = (client.first + 1) % SCRIPT_RCON_LINES;
		client.count--;
		if (!client.dropped++)
			lua_log("rcon: the host's lines came faster than the scripts took them: the oldest dropped");
	}
	line = client.lines[(client.first + client.count) % SCRIPT_RCON_LINES];
	snprintf(line, SCRIPT_RCON_TEXT_SIZE + 1, "%s", text);
	client.count++;
}

/* each line to the scripts, then to the console unless one hid it */
static void script_rcon_client_update(
	void)
{
	while (client.count)
	{
		char line[SCRIPT_RCON_TEXT_SIZE + 1];
		char shown[SCRIPT_RCON_TEXT_SIZE + 1];

		csmemcpy(line, client.lines[client.first], sizeof(line));
		client.first = (client.first + 1) % SCRIPT_RCON_LINES;
		client.count--;
		if (!lua_scripting_rcon_message(line))
			continue;
		script_rcon_shown(line, shown, sizeof(shown));
		terminal_printf(NULL, "%s", shown);
	}
}

#if defined(HALO_GAME_BROWSER) && !defined(HALO_SERVER)
static void script_rcon_delta_line(
	void *context,
	struct delta_wire_script_line const *line)
{
	(void)context;
	script_rcon_line(line->text);
}
#endif

boolean script_rcon_send(
	char const *arguments)
{
	char password[SCRIPT_RCON_PASSWORD_SIZE + 1];
	char const *command;
	size_t length;

	if (!arguments)
		return FALSE;
	/* (the password: the first word; the command: the rest, as typed) */
	arguments += strspn(arguments, " \t");
	length = strcspn(arguments, " \t");
	if (!length || length > SCRIPT_RCON_PASSWORD_SIZE)
		return FALSE;
	csmemcpy(password, arguments, length);
	password[length] = 0;
	command = arguments + length;
	command += strspn(command, " \t");
	length = strlen(command);
	while (length && (command[length - 1] == ' ' || command[length - 1] == '\t'))
		length--;
	if (!length)
		return FALSE;
#if defined(HALO_GAME_BROWSER) && !defined(HALO_SERVER)
	if (delta_peer_game_script_ready())
	{
		struct delta_wire_script_command sent;
		size_t index;

		csmemset(&sent, 0, sizeof(sent));
		sent.password_length = (int)strlen(password);
		csmemcpy(sent.password, password, (size_t)sent.password_length);
		sent.length = (int)MIN(length, (size_t)SCRIPT_RCON_TEXT_SIZE);
		csmemcpy(sent.text, command, (size_t)sent.length);
		for (index = 0; index < (size_t)sent.length; index++)
		{
			if ((unsigned char)sent.text[index] < 0x20 || (unsigned char)sent.text[index] > 0x7e)
				sent.text[index] = '?';
		}
		for (index = 0; index < (size_t)sent.password_length; index++)
		{
			if ((unsigned char)sent.password[index] <= 0x20 || (unsigned char)sent.password[index] > 0x7e)
				sent.password[index] = '?';
		}
		return delta_peer_game_script_command(&sent) != 0;
	}
#endif
#ifdef SCRIPT_RCON_CE_SESSION
	if (ce_session_active())
	{
		char text[SCRIPT_RCON_TEXT_SIZE + 1];

		snprintf(text, sizeof(text), "%.*s", (int)length, command);
		return ce_session_rcon(password, text);
	}
#endif
	return FALSE;
}

/* ---------- the server: its scripts' lines and its players' commands */

#ifdef HALO_SERVER

struct script_rcon_queue
{
	char lines[SCRIPT_RCON_QUEUE][SCRIPT_RCON_TEXT_SIZE + 1];
	int first;
	int count;
	/* the lines it may send now (up to SCRIPT_RCON_BURST), and when that
	was counted */
	int allowance;
	unsigned long counted;
};

static struct
{
	boolean registered;
	struct script_rcon_queue *queues[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	struct
	{
		long machine_index;
		char password[SCRIPT_RCON_PASSWORD_SIZE + 1];
		char text[SCRIPT_RCON_TEXT_SIZE + 1];
	} commands[SCRIPT_RCON_COMMANDS];
	int command_first;
	int command_count;
} server;

static void script_rcon_forget(
	long machine_index)
{
	free(server.queues[machine_index]);
	server.queues[machine_index] = NULL;
}

void script_rcon_command(
	long machine_index,
	char const *password,
	char const *command)
{
	int slot;

	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES || !command || !command[0])
		return;
	if (server.command_count == SCRIPT_RCON_COMMANDS)
	{
		lua_log_once("rcon commands", "rcon: players' commands came faster than the scripts took them: some dropped");
		return;
	}
	slot = (server.command_first + server.command_count) % SCRIPT_RCON_COMMANDS;
	server.commands[slot].machine_index = machine_index;
	snprintf(server.commands[slot].password, sizeof(server.commands[slot].password), "%s", password ? password : "");
	snprintf(server.commands[slot].text, sizeof(server.commands[slot].text), "%s", command);
	server.command_count++;
}

#ifdef HALO_GAME_BROWSER
static void script_rcon_delta_command(
	void *context,
	int machine_index,
	struct delta_wire_script_command const *command)
{
	(void)context;
	script_rcon_command(machine_index, command->password, command->text);
}
#endif

boolean script_rcon_tell(
	long machine_index,
	long controller_index,
	char const *text)
{
	struct script_rcon_queue *queue;

	if (!text || !text[0] || machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES)
		return FALSE;
	/* (a Custom Edition player: their rcon's response) */
	if (server_ce_rcon(machine_index, controller_index, text))
		return TRUE;
#ifdef HALO_GAME_BROWSER
	if (!delta_peer_game_script_capable((int)machine_index))
		return FALSE;
	queue = server.queues[machine_index];
	if (!queue)
	{
		/* (the game's memory, as this unit's malloc and free are) */
		queue = (struct script_rcon_queue *)malloc(sizeof(*queue));
		if (!queue)
			return FALSE;
		csmemset(queue, 0, sizeof(*queue));
		queue->allowance = SCRIPT_RCON_BURST;
		queue->counted = system_milliseconds();
		server.queues[machine_index] = queue;
	}
	if (queue->count == SCRIPT_RCON_QUEUE)
	{
		lua_log_once("rcon lines", "rcon: more lines for a player than %d a second keeps up with: some dropped",
			SCRIPT_RCON_RATE);
		return TRUE;
	}
	snprintf(queue->lines[(queue->first + queue->count) % SCRIPT_RCON_QUEUE], SCRIPT_RCON_TEXT_SIZE + 1, "%s", text);
	queue->count++;
	return TRUE;
#else
	(void)queue;
	return FALSE;
#endif
}

static void script_rcon_server_update(
	void)
{
	long machine_index;

#ifdef HALO_GAME_BROWSER
	if (!server.registered)
	{
		static struct delta_peer_script_host const host = { NULL, script_rcon_delta_command };

		server.registered = TRUE;
		delta_peer_game_set_script_host(&host);
	}
#endif
	/* the players' commands, to the scripts */
	while (server.command_count)
	{
		int slot = server.command_first;

		server.command_first = (server.command_first + 1) % SCRIPT_RCON_COMMANDS;
		server.command_count--;
		lua_sapp_rcon(server.commands[slot].machine_index, server.commands[slot].password, server.commands[slot].text);
	}
	/* the scripts' lines, to the players, as fast as each machine may take
	them */
	for (machine_index = 0; machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES; machine_index++)
	{
		struct script_rcon_queue *queue = server.queues[machine_index];
#ifdef HALO_GAME_BROWSER
		unsigned long now = system_milliseconds();
		unsigned long earned;

		if (!queue)
			continue;
		/* (the machine gone, or no longer speaking it: its lines too) */
		if (!delta_peer_game_script_capable((int)machine_index))
		{
			script_rcon_forget(machine_index);
			continue;
		}
		earned = (now - queue->counted) * SCRIPT_RCON_RATE / 1000;
		if (earned)
		{
			queue->allowance = (int)MIN((unsigned long)SCRIPT_RCON_BURST, (unsigned long)queue->allowance + earned);
			queue->counted += earned * 1000 / SCRIPT_RCON_RATE;
		}
		if (queue->allowance >= SCRIPT_RCON_BURST)
			queue->counted = now;
		while (queue->count && queue->allowance > 0)
		{
			struct delta_wire_script_line line;
			char const *text = queue->lines[queue->first];

			line.length = (int)strlen(text);
			csmemcpy(line.text, text, (size_t)line.length + 1);
			delta_peer_game_send_script_line((int)machine_index, &line);
			queue->first = (queue->first + 1) % SCRIPT_RCON_QUEUE;
			queue->count--;
			queue->allowance--;
		}
		if (!queue->count && queue->allowance >= SCRIPT_RCON_BURST)
			script_rcon_forget(machine_index);
#else
		if (queue)
			script_rcon_forget(machine_index);
#endif
	}
}

#endif

/* ---------- public code */

void script_rcon_update(
	void)
{
#ifdef HALO_SERVER
	script_rcon_server_update();
#elif defined(HALO_GAME_BROWSER)
	if (!client.registered)
	{
		static struct delta_peer_script_client const delta_client = { NULL, script_rcon_delta_line };

		client.registered = TRUE;
		delta_peer_game_set_script_client(&delta_client);
	}
#endif
	script_rcon_client_update();
}

#endif
