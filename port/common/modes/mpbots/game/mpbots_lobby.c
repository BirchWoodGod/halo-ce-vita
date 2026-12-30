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
- A game this machine hosts for others (system link) takes them too, inside
  its player limit, people first: the bots fill the slots the players
  leave, up to mpbots.count, so BOTS at 15 fills a 16 player game (and a
  full game takes no one else). As people leave, bots come back, up to
  mpbots.count. In the lobby at once; in a game under way one at a time,
  a few seconds apart, the leaving bot from the larger team. Not in a public
  internet game (one anyone may join from the game list) unless
  mpbots.public says so, nor in co-op, nor on a dedicated server unless
  mpbots.dedicated says so (below), nor in a game this machine joined. Every other machine sees each bot as an
  ordinary machine with one player (no new message for an older build or
  OpenCE's); a Delta client that agreed to platform is told which
  machines are bots (delta_peer.c's roster, flag 0x08), to mark them.
- In co-op (no game engine) the bots play nothing.
- A dedicated server (the server program, HALO_SERVER, or a game browser
  build's director, HALO_DEDICATED: dedicated.c) takes them only with
  mpbots.dedicated on, and as a matchmaking server only in a match the
  site started short of its playlist's least (server_matchmaking.c says how
  many: at most 3 for each person, whatever mpbots.count is), nor with a server module's bots of its own
  (HALO_SERVER_BOTS). It took none at all before: its games are the ones
  the game list, the statistics and the swap-when-empty tools count
  people in, and the director starts, ends and moves its playlist on by
  its players. With bots, those count people alone: the game list's
  players (browser.c: the bots apart, as "bots"), the director's countdown
  and its empty game (dedicated.c: no game starts until a person is in,
  and a game everyone left ends as before), and Delta Stats never take a
  game with bots (mpbots_game_has_bots). The server has no player of its
  own, so the bots wait in its lobby before anyone is in, mpbots.count of
  them, and keep a slot free for the next person (one leaves once that
  person is in), so a joiner is never turned away for a bot.

The bots' machine indices are mpbots.c's (mpbots_set_machine): only this host
knows which players are bots.
*/

#include "halo_port_features.h"
#include "halo_port_limits.h"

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
int config_boolean(char const *name);
unsigned long system_milliseconds(void);
#ifdef HALO_GAME_BROWSER
/* (p2p.c's) this copy hosts an internet game anyone may join */
int p2p_hosting_public_game(void);
/* (delta_peer_game.c's) the most players the hosted game's machines take */
int delta_peer_host_player_limit(void);
/* (port/linux/host's: the dedicated server's director runs here) */
boolean dedicated_server_active(void);
/* (whether it is a matchmaking server, and the bots a match started short takes now) */
#include "../../../../linux/host/server_matchmaking.h"
#endif

enum
{
	/* network_server_manager.c's server state: the lobby */
	_mpbots_lobby_server_pregame = 0,
	_mpbots_lobby_server_ingame = 1,
	/* (network_server_manager.c's: red and blue) */
	NUMBER_OF_MULTIPLAYER_TEAMS = 2,
	/* a hosted game under way: one bot joins or leaves at a time, this far
	apart (ms) */
	MPBOTS_LOBBY_INGAME_GAP = 3000,
};

static struct
{
	/* the server the bots were added to (a new one: none of them) */
	struct network_game_server *server;
	/* the most bots, as last logged (NONE: never) */
	long said;
	/* why a hosted game takes none, as last logged */
	char const *refused;
	/* when a bot last joined or left a game under way */
	unsigned long changed_time;
#ifdef HALO_HALO2
	/* (Halo 3 mode's host migration) the bots of a game this machine took
	over from its host, and this machine's own setting then: that many are
	wanted in the game until the setting is changed here (NONE: no such game) */
	long kept;
	long kept_setting;
#endif
}
#ifdef HALO_HALO2
mpbots_lobby = { NULL, NONE, NULL, 0, NONE, 0 };
#else
mpbots_lobby = { NULL, NONE, NULL, 0 };
#endif

#ifdef HALO_HALO2
/* (Halo 3 mode's host migration, halo2/h3_host_migration.c) this machine
took a game over from its host with `count` of that host's bots in it, each
bound to its machine already (mpbots_set_machine): they are this machine's to
run from now on, and stay whatever its own mpbots.count says, until that is
changed here or the game's server is gone */
void mpbots_lobby_take_over(long count)
{
	mpbots_lobby.server = global_network_game_server_get();
	mpbots_lobby.said = NONE;
	mpbots_lobby.kept = count > 0 ? count : NONE;
	mpbots_lobby.kept_setting = mpbots_wanted_count();
	mpbots_lobby.changed_time = system_milliseconds();
	if (count > 0)
		platform_log("mpbots: %ld bots of the game taken over play on from this machine", count);
}
#endif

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

/* this machine is a dedicated server: the server program, or a game browser
build's director (HALO_DEDICATED) */
static boolean mpbots_lobby_dedicated(void)
{
#ifdef HALO_SERVER
	return TRUE;
#elif defined(HALO_GAME_BROWSER)
	return dedicated_server_active();
#else
	return FALSE;
#endif
}

char const *mpbots_lobby_refusal(void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game;
	boolean dedicated = mpbots_lobby_dedicated();

	if (dedicated)
	{
#ifdef HALO_SERVER_BOTS
		/* (the server module's bots play here: server_bots_hooks.h) */
		return "the server's own bots";
#endif
#ifdef HALO_GAME_BROWSER
		/* (a matchmaking server's games are its matches' people, but for a
		match the site started short: server_matchmaking.c says how many) */
		if (server_matchmaking_active())
		{
			if (server_matchmaking_bots() <= 0)
				return "matchmaking server";
		}
		else
#endif
		if (!config_boolean("mpbots.dedicated"))
			return "dedicated server";
	}
	if (!server)
		return "no game hosted here";
	if (network_game_is_splitscreen_local())
		return NULL;
	game = network_game_server_get_game(server);
	if (!game || !game->variant.game_engine_index)
		return "co-op";
#ifdef HALO_GAME_BROWSER
	/* (a dedicated server's game is public unless its owner says not:
	mpbots.dedicated is the say) */
	if (!dedicated && p2p_hosting_public_game() && !config_boolean("mpbots.public"))
		return "public game";
#endif
	return NULL;
}

long mpbots_lobby_bot_players(void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	long slot, bots = 0;

	if (!game)
		return 0;
	for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
	{
		struct network_player *player = &game->players[slot];

		if (network_player_is_valid(player) && mpbots_machine_is_bot(player->machine_index))
			bots++;
	}
	return bots;
}

/* the players and machines a hosted game has room for now, past those in
it (each bot is a machine and a player): its own limit, the most its
machines take (an Xbox's), and the slots */
static long mpbots_lobby_room(struct network_game *game)
{
	long players = MIN((long)game->maximum_players, (long)HALO_PORT_MAXIMUM_NETWORK_PLAYERS);
	long room;

#ifdef HALO_GAME_BROWSER
	players = MIN(players, (long)delta_peer_host_player_limit());
#endif
	room = players - game->player_count;
	room = MIN(room, (long)HALO_PORT_MAXIMUM_NETWORK_MACHINES - game->machine_count);
	return MAX(room, 0);
}

#if defined(HALO_HALO2) && defined(HALO_CONSOLE)
/* (a console's Halo 2 and Halo 3 modes) the most bots a map takes, where its
free memory takes fewer than the BOTS setting: HALO_MPBOTS_MAP_MOST in the
environment (env.txt on the Vita), else the build's MPBOTS_MAP_MOST, a list
of map:most by the map's file name, "riverworld:1,shrine:2"; a map not in
it takes the setting */
#include <stdlib.h>

#ifndef MPBOTS_MAP_MOST
#define MPBOTS_MAP_MOST ""
#endif
static long mpbots_lobby_map_most(char const *map_path, long wanted)
{
	char const *list = getenv("HALO_MPBOTS_MAP_MOST"), *name, *at;
	size_t length;

	if (!list)
		list = MPBOTS_MAP_MOST;
	if (!wanted || !*list || !map_path || !*map_path)
		return wanted;
	name = map_path;
	for (at = map_path; *at; at++)
	{
		if (*at == '\\' || *at == '/')
			name = at + 1;
	}
	length = strlen(name);
	for (at = list; *at;)
	{
		char const *colon = strchr(at, ':'), *comma = strchr(at, ',');

		if (!comma)
			comma = at + strlen(at);
		if (colon && colon < comma && (size_t)(colon - at) == length && !strncmp(at, name, length))
		{
			long most = atol(colon + 1);

			return most >= 0 && most < wanted ? most : wanted;
		}
		at = *comma ? comma + 1 : comma;
	}
	return wanted;
}
#endif

/* the most bots the game takes now (0: none) */
static long mpbots_lobby_wanted(struct network_game_server *server, struct network_game *game, long people, long bots)
{
	long wanted = 0;
	char const *refused = mpbots_lobby_refusal();
	boolean dedicated = mpbots_lobby_dedicated();

	(void)server;
	if (!refused)
		wanted = mpbots_wanted_count();
#ifdef HALO_GAME_BROWSER
	/* (a matchmaking server: the match's own count, whatever mpbots.count says) */
	if (!refused && dedicated && server_matchmaking_active())
		wanted = server_matchmaking_bots();
#endif
#ifdef HALO_HALO2
	/* (a game taken over with its host's bots: as many as it had, until this machine's setting is changed) */
	if (mpbots_lobby.kept != NONE && mpbots_lobby.kept_setting != mpbots_wanted_count())
		mpbots_lobby.kept = NONE;
	if (mpbots_lobby.kept != NONE)
		wanted = MAX(wanted, mpbots_lobby.kept);
#endif
#if defined(HALO_HALO2) && defined(HALO_CONSOLE)
	wanted = mpbots_lobby_map_most(game->map.name, wanted);
#endif
	/* (a hosted game: people first. The bots in it and the room left: BOTS
	at 15 fills a 16 player game, as split screen's does; public games take
	no bots at all. A dedicated server keeps a slot free for the next
	person: its players are all people who came from elsewhere) */
	if (wanted && !network_game_is_splitscreen_local())
		wanted = MIN(wanted, bots + mpbots_lobby_room(game) - (dedicated ? 1 : 0));
	/* (no bots before a person is in: the lobby's own first player. A
	dedicated server has no player of its own: the bots wait for people) */
	if (people <= 0 && !dedicated)
		wanted = 0;
	wanted = PIN(wanted, 0, MPBOTS_MAXIMUM);
	if (refused != mpbots_lobby.refused && refused && mpbots_wanted_count())
		platform_log("mpbots: no bots in this game (%s)", refused);
	mpbots_lobby.refused = refused;
	if (wanted != mpbots_lobby.said)
	{
		mpbots_lobby.said = wanted;
		platform_log("mpbots: %ld wanted in this %s game", wanted, network_game_is_splitscreen_local() ? "local" :
			dedicated ? "dedicated server's" : "hosted");
	}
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
	boolean teams, ingame;
	word state;

	if (server != mpbots_lobby.server)
	{
		/* (a new game: no bot of the old one is in it) */
		for (bot_index = 0; bot_index < MPBOTS_MAXIMUM; bot_index++)
			mpbots_set_machine(bot_index, NONE);
		mpbots_lobby.server = server;
		mpbots_lobby.said = NONE;
#ifdef HALO_HALO2
		mpbots_lobby.kept = NONE;
#endif
	}
	if (!server)
		return;
#ifdef HALO_HALO2
	/* (a Halo 3 film played back has its own players: halo2/h3_film.c) */
	{
		boolean h3_film_playing(void);

		if (h3_film_playing())
			return;
	}
#endif
	game = network_game_server_get_game(server);
	state = network_game_server_get_state(server, NULL);
	/* (a hosted game's under way too: people join and leave it) */
	ingame = state == _mpbots_lobby_server_ingame && !network_game_is_splitscreen_local();
	if (!ingame && (state != _mpbots_lobby_server_pregame || !network_game_server_lobby_is_open(server)))
		return;
	bots = mpbots_lobby_slots(game, slot_of_bot);
	people = mpbots_lobby_counts(game, team_counts, bot_team_counts, &human_team);
	wanted = mpbots_lobby_wanted(server, game, people, bots);
	teams = game->variant.universal_variant.teams ? TRUE : FALSE;
	if (ingame)
	{
		/* (one at a time, a few seconds apart: a bot's leaving is a
		player's quitting on every machine) */
		if (bots == wanted || system_milliseconds() - mpbots_lobby.changed_time < MPBOTS_LOBBY_INGAME_GAP)
			return;
		mpbots_lobby.changed_time = system_milliseconds();
	}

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
		if (ingame)
			return;
	}

	/* the bots' teams follow the players' (in the lobby: a game under way
	keeps its teams) */
	if (teams && !ingame)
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
