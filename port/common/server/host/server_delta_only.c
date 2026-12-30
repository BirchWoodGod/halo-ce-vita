/*
SERVER_DELTA_ONLY.C

delta_only, the dedicated server's side (delta_only.h has the decisions):
each few frames, every machine of the game is looked at as Delta knows it
(delta_peer_game_machine_session: a Delta session, none after the
handshake's window, or not known yet). A Legacy machine is told, in OpenCE's
chat: as the host's notice once its player has spawned in a game (as the
OpenCE welcome goes), or in the lobby while OpenCE's chat is bridged. Then
it's dropped as a closed game drops it, which every client already knows.
Nothing on the wire is new. Custom Edition players are the server's own
players to the game, so delta_only never touches them: ce_joins decides
those.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#if defined(HALO_GAME_BROWSER) && defined(HALO_SERVER)

#include "cseries.h"
#include "game/game.h"
#include "game/players.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_game_protocol.h"
#include "networking/network_server_manager.h"
#include "../../../linux/host/delta_only.h"
#include "../../../linux/host/server_delta_only.h"

#include <string.h>

/* (network_server_manager_internal.h's) */
struct network_game *network_game_server_get_game(struct network_game_server *server);
/* (delta_peer_game.c's: 1 a Delta session, 0 none after the handshake's
window, -1 not known) */
int delta_peer_game_machine_session(int machine_index);
/* (chat.c's: a server line to one machine; network_distributed.c's: the
host's notice to one machine, which OpenCE shows in its chat) */
int chat_host_notice(int machine_index, char const *text);
void distributed_send_notice_to_machine(long machine_index, char const *text);
unsigned long system_milliseconds(void);
void platform_log(const char *format, ...);

enum
{
	UPDATE_MILLISECONDS = 250,
};

static struct
{
	boolean on;
	unsigned long last_update;
	struct delta_only rules;
} server_delta_only_globals;

/* ---------- public code */

void server_delta_only_set(
	boolean on)
{
	if (on == server_delta_only_globals.on)
		return;
	server_delta_only_globals.on = on;
	delta_only_reset(&server_delta_only_globals.rules);
	platform_log(on ? "delta only: players without Delta are told how to get it, then dropped" :
		"delta only: off, every client may join");
}

boolean server_delta_only(void)
{
	return server_delta_only_globals.on;
}

void server_delta_only_update(void)
{
	static boolean present[DELTA_ONLY_MACHINES];
	static boolean spawned[DELTA_ONLY_MACHINES];
	struct network_game_server *server;
	struct network_game *game;
	unsigned long now;
	long index;

	if (!server_delta_only_globals.on)
		return;
	now = system_milliseconds();
	if (now - server_delta_only_globals.last_update < UPDATE_MILLISECONDS)
		return;
	server_delta_only_globals.last_update = now;
	server = global_network_game_server_get();
	game = server ? network_game_server_get_game(server) : NULL;
	memset(present, 0, sizeof(present));
	memset(spawned, 0, sizeof(spawned));
	if (game)
	{
		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
		{
			long machine = game->players[index].machine_index;

			if (network_player_is_valid(&game->players[index]) && machine >= 0 && machine < DELTA_ONLY_MACHINES)
				present[machine] = TRUE;
		}
	}
	if (game && game_in_progress() && player_data)
	{
		struct data_iterator iterator;
		struct player_datum *player;

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			short machine = player->network_player_data.machine_index;

			if (!player->quit_out_of_game && player->unit_index != NONE && machine >= 0 && machine < DELTA_ONLY_MACHINES)
				spawned[machine] = TRUE;
		}
	}
	for (index = 0; index < DELTA_ONLY_MACHINES; index++)
	{
		int session = present[index] ? delta_peer_game_machine_session((int)index) : -1;
		int kind = session > 0 ? _delta_only_delta : session == 0 ? _delta_only_legacy : _delta_only_unknown;

		switch (delta_only_step(&server_delta_only_globals.rules, (int)index, present[index], kind, now))
		{
		case _delta_only_tell:
			/* (in a game, once their player is in it, as OpenCE's welcome
			goes; in the lobby, while OpenCE's chat is bridged) */
			if (spawned[index])
			{
				distributed_send_notice_to_machine(index, delta_only_text);
				delta_only_told(&server_delta_only_globals.rules, (int)index, now);
				platform_log("delta only: machine %ld has no Delta: told, dropped in a few seconds", index);
			}
			else if (!game_in_progress() && chat_host_notice((int)index, delta_only_text))
			{
				delta_only_told(&server_delta_only_globals.rules, (int)index, now);
				platform_log("delta only: machine %ld has no Delta: told in the lobby, dropped in a few seconds",
					index);
			}
			break;
		case _delta_only_drop:
			delta_only_dropped(&server_delta_only_globals.rules, (int)index, now);
			if (network_game_server_drop_machine(index, _rejection_code_game_is_closed))
				platform_log("delta only: machine %ld dropped (no Delta)", index);
			break;
		default:
			break;
		}
	}
}

#endif
