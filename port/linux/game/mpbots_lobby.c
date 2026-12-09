/*
MPBOTS_LOBBY.C

The multiplayer bots (mpbots.c) in a local (split screen) game's lobby: who
joins, who leaves, and on which team. Each bot is the one player of a
virtual machine of the game's server (network_server_manager.c's "virtual
machines": a machine slot with no connection, as a dedicated server's
Custom Edition client has). This machine alone runs the bots
(mpbots_update_actions).

- mpbots.count bots join a split screen game's lobby (0, the default, none),
  on teams as mpbots.teams says: "even" evens the teams with the players,
  "against" puts every bot on the team the players are not on. The players
  may change teams in the lobby, and the bots follow.
- Not in the games other machines join (system link, internet), nor on a
  dedicated server. In co-op (no game engine) the bots play nothing.

The bots' machine indices are mpbots.c's (mpbots_set_machine): only this host
knows which players are bots.
*/

#include "halo_port_features.h"

#if HALO_MPBOTS

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_server_manager.h"
#include "networking/network_server_manager_internal.h"
#include "networking/network_server_message_handler.h"
#include "mpbots.h"

/* (network_messages.h's) */
void network_event(char *format, ...);

#include <string.h>

void platform_log(char const *format, ...);

enum
{
	/* network_server_manager.c's server state: the lobby */
	_mpbots_lobby_server_pregame = 0,
	/* (network_server_manager.c's: red and blue) */
	NUMBER_OF_MULTIPLAYER_TEAMS = 2,
};

static struct
{
	/* the server the bots were added to (a new one: none of them) */
	struct network_game_server *server;
	/* the most bots, as last logged (NONE: never) */
	long said;
} mpbots_lobby = { NULL, NONE };

/* the bots in the game: each bot's slot of the game's players (NONE: not
in it yet, its player queued to join the game in progress), and how many
(those queued too); bots whose virtual machine is gone are forgotten */
static long mpbots_lobby_slots(struct network_game *game, long *slot_of_bot)
{
	long bot_index, slot, count = 0;

	for (bot_index = 0; bot_index < MPBOTS_MAXIMUM; bot_index++)
	{
		slot_of_bot[bot_index] = NONE;
		if (mpbots_machine(bot_index) != NONE && !network_game_server_port_machine_is_virtual(mpbots_machine(bot_index)))
			mpbots_set_machine(bot_index, NONE);
		count += mpbots_machine(bot_index) != NONE;
	}
	for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
	{
		struct network_player *player = &game->players[slot];

		if (!network_player_is_valid(player))
			continue;
		bot_index = mpbots_bot_of_machine(player->machine_index);
		if (bot_index != NONE)
			slot_of_bot[bot_index] = slot;
	}
	return count;
}

/* the players of each team, and of them the bots; the people */
static long mpbots_lobby_counts(struct network_game *game, long *team_counts, long *bot_team_counts, long *human_team)
{
	long slot, people = 0;

	team_counts[0] = team_counts[1] = 0;
	bot_team_counts[0] = bot_team_counts[1] = 0;
	*human_team = NONE;
	for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
	{
		struct network_player *player = &game->players[slot];
		boolean bot;

		if (!network_player_is_valid(player))
			continue;
		bot = mpbots_machine_is_bot(player->machine_index);
		if (!bot)
			people++;
		if (!VALID_INDEX(player->team_index, NUMBER_OF_MULTIPLAYER_TEAMS))
			continue;
		team_counts[player->team_index]++;
		if (bot)
			bot_team_counts[player->team_index]++;
		else if (*human_team == NONE)
			*human_team = player->team_index;
	}
	return people;
}

/* the most bots the game takes now (0: none) */
static long mpbots_lobby_wanted(struct network_game_server *server, struct network_game *game, long people)
{
	long wanted = 0;

	(void)server;
	(void)game;
#ifndef HALO_SERVER
	if (network_game_is_splitscreen_local())
		wanted = mpbots_wanted_count();
#ifdef HALO_HALO2
	/* (Halo 3 mode: a system link game hosted from Halo 3's Custom Games lobby takes them too - halo2/h3_net.c) */
	else
	{
		int h3_net_bots_hosted(void);

		if (h3_net_bots_hosted())
			wanted = mpbots_wanted_count();
	}
#endif
	/* (no bots before a person is in: the lobby's own first player) */
	if (people <= 0)
		wanted = 0;
	if (wanted != mpbots_lobby.said)
	{
		mpbots_lobby.said = wanted;
		platform_log("mpbots: %ld wanted in this %s game", wanted, network_game_is_splitscreen_local() ? "local" : "hosted");
	}
#endif
	return PIN(wanted, 0, MPBOTS_MAXIMUM);
}

/* bot number `bot_index` into the game: its virtual machine and player, on
`team_index` (NONE: the server's choice); FALSE if it found no room */
static boolean mpbots_lobby_join(struct network_game_server *server, long bot_index, long team_index)
{
	struct network_player joining;
	long machine_index;

	mpbots_network_player(bot_index, &joining);
	machine_index = network_game_server_port_add_virtual_machine(joining.name, 0);
	if (machine_index == NONE)
		return FALSE;
	mpbots_set_machine(bot_index, machine_index);
	if (!network_game_server_port_add_virtual_player(machine_index, joining.name, NONE))
	{
		network_game_server_port_remove_virtual_machine(machine_index);
		mpbots_set_machine(bot_index, NONE);
		return FALSE;
	}
	/* (the lobby: on the team asked for) */
	if (team_index != NONE && network_game_server_lobby_is_open(server))
	{
		struct network_game *game = network_game_server_get_game(server);
		long slot;

		for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
		{
			struct network_player *player = &game->players[slot];

			if (network_player_is_valid(player) && player->machine_index == machine_index &&
				player->team_index != team_index)
			{
				player->team_index = (char)team_index;
				network_game_server_send_game_data_pregame(server);
			}
		}
	}
	network_event("mpbots: bot %ld joined (machine #%ld, team %ld)", bot_index + 1, machine_index, team_index);
	return TRUE;
}

/* the bot leaves (its virtual machine and player: every machine told) */
static void mpbots_lobby_leave(long bot_index, char const *why)
{
	long machine_index = mpbots_machine(bot_index);

	if (machine_index != NONE)
		network_game_server_port_remove_virtual_machine(machine_index);
	mpbots_set_machine(bot_index, NONE);
	network_event("mpbots: bot %ld left (%s)", bot_index + 1, why);
}

void mpbots_lobby_update(void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game;
	long slot_of_bot[MPBOTS_MAXIMUM];
	long team_counts[NUMBER_OF_MULTIPLAYER_TEAMS], bot_team_counts[NUMBER_OF_MULTIPLAYER_TEAMS];
	long human_team, people, bots, wanted, bot_index;
	boolean teams;
	word state;

	if (server != mpbots_lobby.server)
	{
		/* (a new game: no bot of the old one is in it) */
		for (bot_index = 0; bot_index < MPBOTS_MAXIMUM; bot_index++)
			mpbots_set_machine(bot_index, NONE);
		mpbots_lobby.server = server;
		mpbots_lobby.said = NONE;
	}
	if (!server)
		return;
	game = network_game_server_get_game(server);
	state = network_game_server_get_state(server, NULL);
	if (state != _mpbots_lobby_server_pregame || !network_game_server_lobby_is_open(server))
		return;
	bots = mpbots_lobby_slots(game, slot_of_bot);
	people = mpbots_lobby_counts(game, team_counts, bot_team_counts, &human_team);
	wanted = mpbots_lobby_wanted(server, game, people);
	teams = game->variant.universal_variant.teams ? TRUE : FALSE;

	/* those not wanted leave: of the larger team in a team game, else the last */
	while (bots > wanted)
	{
		long leaving = NONE;
		long larger = team_counts[1] > team_counts[0] ? 1 : 0;

		for (bot_index = MPBOTS_MAXIMUM - 1; bot_index >= 0 && leaving == NONE; bot_index--)
		{
			if (slot_of_bot[bot_index] != NONE &&
				(!teams || !bot_team_counts[larger] || game->players[slot_of_bot[bot_index]].team_index == larger))
			{
				leaving = bot_index;
			}
		}
		if (leaving == NONE)
			break;
		if (teams && VALID_INDEX(game->players[slot_of_bot[leaving]].team_index, NUMBER_OF_MULTIPLAYER_TEAMS))
		{
			team_counts[game->players[slot_of_bot[leaving]].team_index]--;
			bot_team_counts[game->players[slot_of_bot[leaving]].team_index]--;
		}
		slot_of_bot[leaving] = NONE;
		mpbots_lobby_leave(leaving, "fewer bots wanted");
		bots--;
	}

	/* the bots' teams follow the players' */
	if (teams)
	{
		boolean changed = FALSE;
		long counts[NUMBER_OF_MULTIPLAYER_TEAMS];

		counts[0] = team_counts[0] - bot_team_counts[0];
		counts[1] = team_counts[1] - bot_team_counts[1];
		for (bot_index = 0; bot_index < MPBOTS_MAXIMUM; bot_index++)
		{
			struct network_player *player;
			long team_index;

			if (slot_of_bot[bot_index] == NONE)
				continue;
			player = &game->players[slot_of_bot[bot_index]];
			if (mpbots_teams() == _mpbots_teams_against && human_team != NONE)
				team_index = human_team == 0 ? 1 : 0;
			else
				team_index = counts[1] < counts[0] ? 1 : 0;
			if (player->team_index != team_index)
			{
				player->team_index = (char)team_index;
				changed = TRUE;
			}
			counts[team_index]++;
		}
		if (changed)
			network_game_server_send_game_data_pregame(server);
	}

	/* one more joins, if wanted */
	if (bots < wanted)
	{
		long team_index = NONE;

		if (teams)
		{
			if (mpbots_teams() == _mpbots_teams_against && human_team != NONE)
				team_index = human_team == 0 ? 1 : 0;
			else
				team_index = team_counts[1] < team_counts[0] ? 1 : 0;
		}
		for (bot_index = 0; bot_index < MPBOTS_MAXIMUM; bot_index++)
		{
			if (slot_of_bot[bot_index] == NONE && mpbots_machine(bot_index) == NONE)
				break;
		}
		if (bot_index < MPBOTS_MAXIMUM)
			mpbots_lobby_join(server, bot_index, team_index);
	}
}

#endif
