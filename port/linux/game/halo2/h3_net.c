/*
H3_NET.C

Halo 3 mode's custom games over this engine's network game (h3_net.h).

Halo 3's front end (h3_menu.c) is a level of its own, played as a local game.
Its Custom Games lobby hosts this engine's game - a server and its client, as
this engine's own lobby makes them (network_test.c's server without a lobby
screen) - while that level plays on: the connection is the server's (or, a game
joined, the client's), so the main loop runs the lobby (main.c), and the level's
ticks go on as this engine's main menu's do under its own lobby. START GAME is
the lobby's start (network_game_client_request_immediate_start): every machine
loads the map over the front end's level (network_game_create_game_objects lets
a game in progress go). After the game (the host's A on the scores:
network_game_server_reset_to_pregame) every machine is back at this engine's
main menu, its lobby kept; the front end's level is loaded again as a local game
(h3_net_menu_loading: the connection set local for that load alone, main.c loads
no level on a network connection), the connection the lobby's again once it is
up, and h3_menu.c opens the lobby it left.

- LOCAL: a split screen game (no remote machine: network_game_is_splitscreen_local),
  the multiplayer bots' game (mpbots_lobby.c: mpbots.count of them join).
- SYSTEM LINK, HOST GAME: the LAN's game (its advertisement heard by other
  machines' FIND GAME...); the bots join it too (Halo 3 mode: mpbots_lobby.c).
- SYSTEM LINK, FIND GAME...: a client listening for the LAN's advertisements
  (the rows of SYSTEM LINK GAMES); one chosen is joined as this engine's own
  browser joins (h2_menu.c's AVAILABLE GAMES does the same).

Halo 3 mode alone (halo3_mode_active); none of it in the null build. The Vita
runs it under the basic front end (h3_menu_basic.c).
*/

#include "cseries.h"
#include "h3_net.h"

#if defined(HALO_GXM_NULL)

short h3_net_mode(void) { return H3_NET_NONE; }
boolean h3_net_host(short mode, struct h3_net_game const *game) { (void)mode; (void)game; return FALSE; }
void h3_net_set_game(struct h3_net_game const *game) { (void)game; }
boolean h3_net_start(void) { return FALSE; }
void h3_net_leave(char const *why) { (void)why; }
void h3_net_search(boolean on) { (void)on; }
long h3_net_games(struct h3_net_listed *games, long maximum) { (void)games; (void)maximum; return 0; }
boolean h3_net_join(long row) { (void)row; return FALSE; }
boolean h3_net_join_invite(char const *invite, int open) { (void)invite; (void)open; return FALSE; }
boolean h3_net_outside_join_take(void) { return FALSE; }
long h3_net_players(struct h3_net_player *players, long maximum) { (void)players; (void)maximum; return 0; }
boolean h3_net_change_team(void) { return FALSE; }
boolean h3_net_is_host(void) { return FALSE; }
short h3_net_seconds_to_start(void) { return NONE; }
boolean h3_net_game_get(struct h3_net_game *game) { (void)game; return FALSE; }
void h3_net_update(void) {}
void h3_net_menu_loading(void) {}
void h3_net_outside_game_keep(void) {}
boolean h3_net_lobby_kept(boolean *forge) { (void)forge; return FALSE; }
void h3_net_lobby_forge(boolean forge) { (void)forge; }
int h3_net_bots_hosted(void) { return 0; }
int h3_net_score_seconds(void) { return 0; }

#else

#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "interface/player_ui.h"
#include "saved games/player_profile.h"
#include "interface/ui_widget.h"
#include "main/main.h"
#include "cache/cache_files.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_client_manager.h"
#include "networking/network_server_manager.h"
#include "networking/network_server_manager_internal.h"
#include "networking/network_game_protocol.h"
#include "bungie_net/network/transport.h"
#include "bungie_net/network/transport_endpoint_winsock.h"
#include "mpbots.h"
#include "memory/data.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
boolean halo3_mode_active(void);
boolean h3_menu_scene(void);
boolean h3_menu_basic_active(void);
boolean main_menu_is_active(void);
void forge_variant_build(struct game_variant *variant);
long network_game_client_join_invite_host(char const *invite);

/* the client's list of the games it hears (network_client_manager.c's struct
network_advertised_game, 0xE4 bytes; as h2_menu.c's AVAILABLE GAMES reads it -
no shared header owns it) */
struct h3_net_advertised
{
	byte key_id[8];
	byte key[16];
	byte xnaddr[12];
	byte nonce[8];
	unsigned long update_time;
	wchar_t game_name[16];
	long map_version;
	char map_name[0x80];
	short engine_type;
	word machine_count;
	word player_count;
	short maximum_player_count;
	short unknown;
	short platform;
	boolean open;
	boolean valid;
	boolean has_teams;
	boolean oddball_variant;
};

typedef char h3_net_advertised_size_assert[sizeof(struct h3_net_advertised) == 0xE4 ? 1 : -1];

enum
{
	H3_NET_ADVERTISED_GAMES = 9,    /* (the client's list: MAXIMUM_NETWORK_ADVERTISED_GAMES) */
	H3_NET_JOIN_MS = 20000,
	/* (an invite's game: its host reached over the internet first, as Halo 2 mode's invite join waits) */
	H3_NET_INVITE_JOIN_MS = 45000,
	H3_NET_INVITE_DIGITS = 64,
};

/* a game joined by its invite from outside the front end (another title's game list, a link opened: h3_net_join_invite),
kept until the front end's level is up - a network connection set before that level loads keeps it from loading -;
then the lobby the front end opens for it (h3_net_outside_join_take) */
static struct
{
	char invite[H3_NET_INVITE_DIGITS + 1];
	int open;
	boolean pending;            /* (asked for, not begun yet: the front end not up) */
	boolean lobby_wanted;       /* (begun: the front end opens the custom games lobby) */
} h3_invite;

static struct
{
	short mode;
	struct h3_net_game game;
	boolean game_set;           /* (the host's map and game set on its server) */
	boolean player_added;       /* (this machine's player in the lobby) */
	unsigned long since;        /* (the lobby's start, ms) */
	/* the connection the lobby plays under (the server's, the client's), set
	local while the front end's level loads after a game */
	short connection;
	boolean loading;
	/* a game started from the lobby is under way (the front end's level gone) */
	boolean away;
	/* the front end opens the lobby when it is up again: the Forge's */
	boolean forge;
	/* a join asked for: when, and the game's (its SYSTEM LINK GAMES row's: key id and address) and name */
	unsigned long join_time;
	unsigned char join_id[20];
	char join_name[H3_NET_NAME];
	/* a join by an invite (h3_net_join_invite): its digits, joined once its host advertises the game through the
	tunnel (network_game_client_join_invite_host) */
	char invite[H3_NET_INVITE_DIGITS + 1];
	/* the rows of SYSTEM LINK GAMES: each one's game in the client's list */
	short listed[H3_NET_ADVERTISED_GAMES];
	long listed_count;
	long said_count;
	long said_players;
	boolean join_initiated;
	boolean named;
	/* (SYSTEM LINK GAMES' rows kept a few seconds after their game was last heard) */
	struct h3_net_listed kept[H3_NET_ADVERTISED_GAMES];
	short kept_listed[H3_NET_ADVERTISED_GAMES];
	long kept_count;
	unsigned long kept_at;
	unsigned long said_time;
} h3n = { H3_NET_NONE };

static char const *mode_name(short mode)
{
	switch (mode)
	{
	case H3_NET_LOCAL: return "local";
	case H3_NET_SYSTEM_LINK: return "system link (host)";
	case H3_NET_JOINED: return "system link (joined)";
	case H3_NET_SEARCHING: return "system link (searching)";
	}
	return "none";
}

short h3_net_mode(void)
{
	return h3n.mode;
}

/* this machine's server and client let go: its own local game again */
static void let_go(void)
{
	if (global_network_game_client_get())
		dispose_global_network_game_client();
	if (global_network_game_server_get())
		dispose_global_network_game_server();
	network_game_accept_remote_connections(FALSE);
	game_connection_set(_game_connection_local);
}

boolean h3_net_host(short mode, struct h3_net_game const *game)
{
	if (mode != H3_NET_LOCAL && mode != H3_NET_SYSTEM_LINK)
		return FALSE;
	if (h3n.mode != H3_NET_NONE)
		h3_net_leave("another lobby hosted");
	/* (as this engine's lobby makes its game - network_test.c's server without a lobby screen -: the playlist begun,
	the server and its client made; LOCAL takes no remote machine) */
	let_go();
	/* (this machine's player joined to multiplayer first, as a player picking their profile: the game is then named
	after that profile - its Delta handle where it is linked -, the name SYSTEM LINK GAMES lists as its Party Leader;
	else the system's nickname) */
	player_ui_local_player_joined_multiplayer_game(0);
	/* (no ui.map, nor Halo's other Xbox maps: the server begins on the lobby's map, not this engine's default,
	carousel, which a machine joining it - this one's own client first - does not have, and is refused) */
	{
		boolean halo3_mode_without_ui_map(void);

		if (halo3_mode_without_ui_map() && game && game->map[0] && cache_files_map_installed(game->map))
			main_set_multiplayer_map_name(game->map);
	}
	game_engine_playlist_initialize();
	network_game_accept_remote_connections(mode == H3_NET_SYSTEM_LINK);
	if (!create_global_network_game_server() || !create_global_network_game_client())
	{
		platform_log("h3 net: no %s lobby: its server could not be made (the port taken by another copy?)", mode_name(mode));
		let_go();
		return FALSE;
	}
	game_engine_playlist_begin();
	game_connection_set(_game_connection_network_server);
	memset(&h3n, 0, sizeof(h3n));
	h3n.mode = mode;
	h3n.connection = _game_connection_network_server;
	h3n.since = system_milliseconds();
	h3n.said_count = h3n.said_players = NONE;
	if (game)
		h3n.game = *game;
	platform_log("h3 net: a %s lobby hosted (%s on %s)", mode_name(mode), h3n.game.variant, h3n.game.map);
	return TRUE;
}

/* the host's server set to the lobby's game: its map, its variant (score to win, teams) and options (time limit) */
static void game_apply(void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct game_variant variant;
	struct game_variant_options options;

	if (!server || !h3n.game.map[0])
		return;
	if (!cache_files_map_installed(h3n.game.map))
	{
		platform_log("h3 net: %s is not installed here", h3n.game.map);
		return;
	}
	main_set_multiplayer_map_name(h3n.game.map);
	network_game_server_change_map_name(server, h3n.game.map);
	memset(&variant, 0, sizeof(variant));
	/* (the variant of that name - team_slayer, team_king... are the team games -; a name this engine has not: Slayer) */
	/* ("forge": Forge's own - free for all, no score reached: forge.c) */
	if (!strcmp(h3n.game.variant, "forge"))
		forge_variant_build(&variant);
	else
		game_engine_get_variant_by_name(&variant, h3n.game.variant[0] ? h3n.game.variant : "slayer");
	if (!variant.game_engine_index)
		game_engine_get_variant_by_name(&variant, "slayer");
	if (h3n.game.score_to_win > 0)
		variant.universal_variant.score_to_win = h3n.game.score_to_win;
	game_variant_options_default(&variant, &options);
	options.time_limit = h3n.game.time_limit;
	options.friendly_fire = h3n.game.no_friendly_fire ? _friendly_fire_off : _friendly_fire_on;
	/* (the variant first: player_ui_set_game_variant sets its options to their defaults) */
	player_ui_set_game_variant(&variant);
	player_ui_set_game_variant_options(&options);
	network_game_server_change_game_variant(server, &variant);
	/* (named after this machine's profile at once - the name its player will have -: a machine listening hears the
	game named before the host's player is in, which the game's name, the system's nickname, showed as "???") */
	if (!h3n.named)
	{
		struct network_game *game = network_game_server_get_game(server);
		struct player_profile profile;
		wchar_t name[16];

		/* (the name network_game_client_add_player gives this machine's player: its active profile's, or its Delta
		profile's handle where linked) */
		memset(name, 0, sizeof(name));
		memset(&profile, 0, sizeof(profile));
		player_ui_get_active_player_profile(0, &profile);
		memcpy(name, profile.player_name, sizeof(name) - sizeof(wchar_t));
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
		{
			extern boolean profile_names_local_game_name(long local_player, wchar_t *name, long size);

			profile_names_local_game_name(0, name, NUMBEROF(name));
		}
#endif
		/* (no name: the server's for a nameless player, network_game_server_clean_name's "Player") */
		if (!name[0])
		{
			static wchar_t const nameless[] = { 'P', 'l', 'a', 'y', 'e', 'r', 0 };

			memcpy(name, nameless, sizeof(nameless));
		}
		if (game && name[0])
		{
			memset(game->name, 0, sizeof(game->name));
			memcpy(game->name, name, sizeof(game->name) - sizeof(wchar_t));
			network_game_server_send_game_data_pregame(server);
		}
	}
	h3n.game_set = TRUE;
	platform_log("h3 net: the lobby's game: %s on %s, score to win %ld, %s, time limit %d min, friendly fire %s", h3n.game.variant,
		h3n.game.map, (long)variant.universal_variant.score_to_win, variant.universal_variant.teams ? "teams" : "free for all",
		(int)options.time_limit, options.friendly_fire == _friendly_fire_off ? "off" : "on");
}

void h3_net_set_game(struct h3_net_game const *game)
{
	if (!game)
		return;
	if (!memcmp(game, &h3n.game, sizeof(*game)) && h3n.game_set)
		return;
	h3n.game = *game;
	if (h3n.mode == H3_NET_LOCAL || h3n.mode == H3_NET_SYSTEM_LINK)
		game_apply();
}

boolean h3_net_start(void)
{
	if ((h3n.mode != H3_NET_LOCAL && h3n.mode != H3_NET_SYSTEM_LINK) || !global_network_game_server_get() ||
		!global_network_game_client_get())
	{
		return FALSE;
	}
	if (!h3n.game_set)
		game_apply();
	if (!h3n.player_added)
		h3n.player_added = network_game_client_add_player(global_network_game_client_get(), 0);
	platform_log("h3 net: START GAME (%s): %s on %s", mode_name(h3n.mode), h3n.game.variant, h3n.game.map);
	/* (a lobby back from a game: this engine's main menu, which every machine passes through after a game, holds a
	hosted game's countdown for its own lobby screen - network_game_reset_to_pregame_ui -, which held the second START
	GAME for good: let go, as network_test.c's host lets it go) */
	network_game_server_pause_countdown(global_network_game_server_get(), FALSE);
	network_game_client_request_immediate_start();
	return TRUE;
}

void h3_net_leave(char const *why)
{
	if (h3n.mode == H3_NET_NONE)
		return;
	platform_log("h3 net: the %s lobby left (%s)", mode_name(h3n.mode), why ? why : "");
	if (h3n.mode == H3_NET_JOINED && global_network_game_client_get())
		network_game_client_local_player_quit(0);
	let_go();
	h3n.mode = H3_NET_NONE;
	h3n.away = h3n.loading = FALSE;
}

void h3_net_search(boolean on)
{
	if (on)
	{
		if (h3n.mode == H3_NET_SEARCHING && global_network_game_client_get())
			return;
		if (h3n.mode != H3_NET_NONE)
			h3_net_leave("FIND GAME...");
		let_go();
		if (!create_global_network_game_client())
		{
			platform_log("h3 net: FIND GAME...: no system link client");
			return;
		}
		/* (the main loop hears advertisements for a network client's connection alone: the front end's level plays on
		under it, h2_menu.c's AVAILABLE GAMES likewise) */
		game_connection_set(_game_connection_network_client);
		memset(&h3n, 0, sizeof(h3n));
		h3n.mode = H3_NET_SEARCHING;
		h3n.connection = _game_connection_network_client;
		h3n.since = system_milliseconds();
		h3n.said_count = h3n.said_players = NONE;
		platform_log("h3 net: FIND GAME...: listening for system link games");
		return;
	}
	if (h3n.mode == H3_NET_SEARCHING)
	{
		let_go();
		h3n.mode = H3_NET_NONE;
		platform_log("h3 net: FIND GAME...: stopped listening");
	}
}

static void ascii_of(wchar_t const *from, char *to, long size, long most)
{
	long c;

	for (c = 0; c < size - 1 && c < most && from[c]; c++)
		to[c] = from[c] >= 32 && from[c] < 127 ? (char)from[c] : '?';
	to[c] = 0;
}

long h3_net_games(struct h3_net_listed *games, long maximum)
{
	struct network_game_client *client = global_network_game_client_get();
	struct h3_net_advertised *advertised;
	long k, count = 0;

	h3n.listed_count = 0;
	if (h3n.mode != H3_NET_SEARCHING || !client)
		return 0;
	advertised = (struct h3_net_advertised *)network_game_client_get_available_games(client);
	for (k = 0; advertised && k < H3_NET_ADVERTISED_GAMES && count < maximum; k++)
	{
		struct h3_net_advertised *game = &advertised[k];
		struct h3_net_listed *row = &games[count];
		char const *name;

		/* (a game whose host has not set it up yet - no game engine, its name the system's: "???" - is not listed:
		its host sets it up within a second) */
		if (!network_game_client_advertised_game_is_valid((struct network_advertised_game *)game) || game->engine_type <= 0)
			continue;
		/* (Halo 3's games alone: each title its own list, titles.h) */
		if (!network_game_client_advertised_game_own_title(client, (struct network_advertised_game const *)game))
			continue;
		memset(row, 0, sizeof(*row));
		ascii_of(game->game_name, row->leader, sizeof(row->leader), 16);
		name = strrchr(game->map_name, '\\');
		snprintf(row->map, sizeof(row->map), "%s", name ? name + 1 : game->map_name);
		row->engine = game->engine_type;
		row->players = (short)game->player_count;
		row->maximum = game->maximum_player_count;
		row->open = game->open;
		row->playing = network_game_client_advertised_game_in_progress(client, (struct network_advertised_game const *)game);
		row->compatible = network_game_client_advertised_game_compatible(client, (struct network_advertised_game const *)game, FALSE);
		memcpy(row->id, game->key_id, sizeof(game->key_id));
		memcpy(row->id + sizeof(game->key_id), game->xnaddr, sizeof(game->xnaddr));
		h3n.listed[count] = (short)k;
		count++;
	}
	/* (a game not heard a moment - its host loading, a packet lost - is listed as it was for 5 s) */
	if (count > 0 || system_milliseconds() - h3n.kept_at > 5000)
	{
		memcpy(h3n.kept, games, sizeof(*games) * (size_t)count);
		memcpy(h3n.kept_listed, h3n.listed, sizeof(h3n.listed[0]) * (size_t)count);
		h3n.kept_count = count;
		if (count > 0)
			h3n.kept_at = system_milliseconds();
	}
	else if (h3n.kept_count > 0 && h3n.kept_count <= maximum)
	{
		count = h3n.kept_count;
		memcpy(games, h3n.kept, sizeof(*games) * (size_t)count);
		memcpy(h3n.listed, h3n.kept_listed, sizeof(h3n.listed[0]) * (size_t)count);
	}
	h3n.listed_count = count;
	if (count != h3n.said_count)
	{
		h3n.said_count = count;
		platform_log("h3 net: SYSTEM LINK GAMES: %ld heard", count);
		for (k = 0; k < count; k++)
			platform_log("h3 net: SYSTEM LINK GAMES: \"%s\" %s, engine %d, %d/%d players, %s%s", games[k].leader, games[k].map,
				(int)games[k].engine, (int)games[k].players, (int)games[k].maximum, games[k].open ? "open" : "closed",
				games[k].playing ? ", in progress" : "");
	}
	return count;
}

/* whether an advertised game is the one a row was: its key id and address (each host's session key is its own) */
static boolean advertised_is(struct h3_net_advertised const *game, unsigned char const id[20])
{
	return !memcmp(game->key_id, id, sizeof(game->key_id)) && !memcmp(game->xnaddr, id + sizeof(game->key_id), sizeof(game->xnaddr));
}

/* the game of the row chosen joined once its advertisement is heard (FALSE: not heard, or not joinable) */
static boolean join_chosen(struct network_game_client *client)
{
	struct h3_net_advertised *advertised = (struct h3_net_advertised *)network_game_client_get_available_games(client);
	long k;

	for (k = 0; advertised && k < H3_NET_ADVERTISED_GAMES; k++)
	{
		struct h3_net_advertised *game = &advertised[k];
		struct transport_address address;
		struct
		{
			word unknown0, unknown2;
			byte unknown4[0xE];
			byte join_token[0x10];
		} parameters;

		if (!network_game_client_advertised_game_is_valid((struct network_advertised_game *)game) || !game->open ||
			!advertised_is(game, h3n.join_id) ||
			!network_game_client_advertised_game_compatible(client, (struct network_advertised_game const *)game, FALSE))
		{
			continue;
		}
		memset(&address, 0, sizeof(address));
		memset(&parameters, 0, sizeof(parameters));
		transport_client_start((XNADDR const *)game->xnaddr, (XNKEY const *)game->key, (XNKID const *)game->key_id,
			NETWORK_GAME_SERVER_PORT, &address);
		if (!address.address.long_words[0] || !address.port)
			continue;
		network_game_generate_join_game_token(parameters.join_token);
		if (network_game_client_initiate_join_game(client, (struct network_advertised_game *)game,
			(struct network_join_parameters *)&parameters, &address))
		{
			return TRUE;
		}
	}
	return FALSE;
}

boolean h3_net_join(long row)
{
	struct network_game_client *client = global_network_game_client_get();
	struct h3_net_advertised *advertised;
	struct h3_net_advertised *game;
	char name[H3_NET_NAME];

	if (h3n.mode != H3_NET_SEARCHING || !client || row < 0 || row >= h3n.listed_count || row >= h3n.kept_count)
		return FALSE;
	/* (the row as SYSTEM LINK GAMES shows it - h3n.kept holds the rows last listed -: its game is joined by its key id
	and address, never by its name: two hosts both named "Player" are two games) */
	memcpy(h3n.join_id, h3n.kept[row].id, sizeof(h3n.join_id));
	snprintf(name, sizeof(name), "%s", h3n.kept[row].leader);
	snprintf(h3n.join_name, sizeof(h3n.join_name), "%s", name);
	advertised = (struct h3_net_advertised *)network_game_client_get_available_games(client);
	/* (test: HALO_H3_TEST_LAPSE=1 forgets every advertisement heard as A is pressed, as a host busy loading or a lost
	packet lets one lapse: the row's game is joined once its host is heard again) */
	{
		char const *lapse = getenv("HALO_H3_TEST_LAPSE");

		if (lapse && atoi(lapse) && advertised)
		{
			long k;

			for (k = 0; k < H3_NET_ADVERTISED_GAMES; k++)
				advertised[k].valid = FALSE;
			platform_log("h3 net: test: the advertisements heard forgotten as A is pressed (HALO_H3_TEST_LAPSE)");
		}
	}
	game = advertised ? &advertised[h3n.listed[row]] : NULL;
	if (game && network_game_client_advertised_game_is_valid((struct network_advertised_game *)game) && advertised_is(game, h3n.join_id))
	{
		if (!game->open ||
			!network_game_client_advertised_game_compatible(client, (struct network_advertised_game const *)game, TRUE))
		{
			platform_log("h3 net: \"%s\" can't be joined (%s)", name, game->open ? "another version" : "closed");
			return FALSE;
		}
	}
	/* (this machine's player joined to multiplayer first, as a player picking their profile) */
	player_ui_local_player_joined_multiplayer_game(0);
	/* (joined once its advertisement is heard - now, or again within H3_NET_JOIN_MS: a host busy loading or a lost
	packet lets the advertisement lapse a moment, its row kept meanwhile: h3_net_update) */
	h3n.join_initiated = join_chosen(client);
	if (!h3n.join_initiated)
		platform_log("h3 net: \"%s\" not heard just now: joining once it is", name);
	h3n.mode = H3_NET_JOINED;
	h3n.connection = _game_connection_network_client;
	h3n.join_time = h3n.since = system_milliseconds();
	h3n.player_added = FALSE;
	h3n.said_players = NONE;
	platform_log("h3 net: joining \"%s\" (row %ld, game %02x%02x%02x%02x)", name, row + 1, h3n.join_id[0], h3n.join_id[1],
		h3n.join_id[2], h3n.join_id[3]);
	return TRUE;
}

/* whether Halo 3's front end is up: its own level (h3_menu.c), or, with no mainmenu.map in the player's files, this
engine's main menu under the basic front end (h3_menu_basic.c) */
#if defined(HALO_GAME_BROWSER)
static boolean front_end_up(void)
{
	return h3_menu_scene() || (h3_menu_basic_active() && main_menu_is_active());
}
#endif

/* a game joined by its invite from outside the front end - a game of Halo 3 picked in another title's game list (this
copy started again in Halo 3 mode for it: HALO_TITLE_JOIN, p2p.c), an invite link opened -, as Halo 2 mode's front end
takes one (halo2_mode.c's halo2_mode_join_invite): kept until the front end's level is up, then the network searching,
the invite's host reached through the internet play's tunnel (browser_join), and its game joined once the host
advertises it there - as SYSTEM LINK GAMES' rows are joined, the lobby the host's (H3_NET_JOINED: its player added, its
map loaded at the host's start or at once for a game under way) */
boolean h3_net_join_invite(char const *invite, int open)
{
	long length = 0;

#if !defined(HALO_GAME_BROWSER)
	(void)open;
	(void)length;
	(void)invite;
	return FALSE;
#else
	if (!invite || !halo3_mode_active())
		return FALSE;
	while (length < H3_NET_INVITE_DIGITS && ((invite[length] >= '0' && invite[length] <= '9') ||
		((invite[length] | 0x20) >= 'a' && (invite[length] | 0x20) <= 'f')))
	{
		h3_invite.invite[length] = (char)(invite[length] | 0x20);
		length++;
	}
	h3_invite.invite[length] = 0;
	/* (at least the host's identifier, an invite's first 12 digits; the join needs the whole invite) */
	if (length < 12)
		return FALSE;
	h3_invite.open = open;
	h3_invite.pending = TRUE;
	h3_invite.lobby_wanted = FALSE;
	platform_log("h3 net: an invite to join (%.8s...): joined once the front end is up", h3_invite.invite);
	return TRUE;
#endif
}

#if defined(HALO_GAME_BROWSER)
/* (h3_net_update) the invite's join begun: the front end's level is up */
static void invite_begin(void)
{
	int browser_join(const char *invite, int open);

	h3_invite.pending = FALSE;
	if (h3n.mode != H3_NET_NONE)
		h3_net_leave("an invite joined");
	/* (a client searching, as FIND GAME... makes one: the tunnel's host advertises its game to it) */
	let_go();
	if (!create_global_network_game_client())
	{
		platform_log("h3 net: the invite's game not joined: no network client");
		return;
	}
	game_connection_set(_game_connection_network_client);
	if (!browser_join(h3_invite.invite, h3_invite.open))
	{
		platform_log("h3 net: the invite's game not joined (internet play is off, or the invite is cut short)");
		let_go();
		return;
	}
	memset(&h3n, 0, sizeof(h3n));
	snprintf(h3n.invite, sizeof(h3n.invite), "%s", h3_invite.invite);
	snprintf(h3n.join_name, sizeof(h3n.join_name), "%.12s", h3_invite.invite);
	/* (this machine's player joined to multiplayer first, as a player picking their profile) */
	player_ui_local_player_joined_multiplayer_game(0);
	h3n.mode = H3_NET_JOINED;
	h3n.connection = _game_connection_network_client;
	h3n.join_time = h3n.since = system_milliseconds();
	h3n.said_count = h3n.said_players = NONE;
	h3_invite.lobby_wanted = TRUE;
	platform_log("h3 net: joining an invite's game (%.8s...) from Halo 3's front end", h3n.invite);
}
#endif

/* (h3_menu.c, each frame) TRUE once, as an invite's join has begun: the front end opens the custom games lobby */
boolean h3_net_outside_join_take(void)
{
	if (!h3_invite.lobby_wanted || h3n.mode != H3_NET_JOINED)
		return FALSE;
	h3_invite.lobby_wanted = FALSE;
	return TRUE;
}

static struct network_game *lobby_game(void)
{
	struct network_game_client *client = global_network_game_client_get();

	if ((h3n.mode != H3_NET_LOCAL && h3n.mode != H3_NET_SYSTEM_LINK && h3n.mode != H3_NET_JOINED) || !client)
		return NULL;
	return network_game_client_get_game(client);
}

long h3_net_players(struct h3_net_player *players, long maximum)
{
	struct network_game *game = lobby_game();
	struct network_game_client *client = global_network_game_client_get();
	short machine = client ? network_game_client_get_machine_index(client) : NONE;
	long slot, count = 0;

	if (!game)
		return 0;
	for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && count < maximum; slot++)
	{
		struct network_player *player = &game->players[slot];
		struct h3_net_player *row = &players[count];
		long c;

		if (!network_player_is_valid(player))
			continue;
		memset(row, 0, sizeof(*row));
		for (c = 0; c < 12 && player->name[c]; c++)
			row->name[c] = player->name[c];
		row->name[c] = 0;
		row->team = game->variant.universal_variant.teams ? player->team_index : (char)NONE;
		row->bot = mpbots_machine_is_bot(player->machine_index) != 0;
		row->local = machine != NONE && player->machine_index == machine;
		row->host = player->machine_index == 0;
		count++;
	}
	return count;
}

boolean h3_net_change_team(void)
{
	struct network_game *game = lobby_game();

	struct h3_net_player players[16];
	long count, k;

	if (!game || !game->variant.universal_variant.teams)
		return FALSE;
	/* (this machine's player to the team it is not on: NONE would be "the other team from the host's") */
	count = h3_net_players(players, 16);
	for (k = 0; k < count; k++)
	{
		if (players[k].local && !players[k].bot)
			return network_game_client_set_team((char)(players[k].team == 1 ? 0 : 1));
	}
	return FALSE;
}

boolean h3_net_is_host(void)
{
	return (h3n.mode == H3_NET_LOCAL || h3n.mode == H3_NET_SYSTEM_LINK) && global_network_game_server_get() != NULL;
}

short h3_net_seconds_to_start(void)
{
	struct network_game_client *client = global_network_game_client_get();

	if (!lobby_game() || !client)
		return NONE;
	return network_game_client_get_seconds_to_game_start(client);
}

boolean h3_net_game_get(struct h3_net_game *out)
{
	struct network_game *game = lobby_game();
	static char const *const engines[] = { "none", "ctf", "slayer", "oddball", "king", "race", "bomb" };
	char const *h3_gametypes_variant_name(struct game_variant const *variant);
	char const *name;

	if (!game || !out)
		return FALSE;
	memset(out, 0, sizeof(*out));
	snprintf(out->map, sizeof(out->map), "%s", game->map.name);
	name = h3_gametypes_variant_name(&game->variant);
	snprintf(out->variant, sizeof(out->variant), "%s", name ? name : game->variant.game_engine_index >= 0 &&
		game->variant.game_engine_index < (long)NUMBEROF(engines) ? engines[game->variant.game_engine_index] : "none");
	out->score_to_win = game->variant.universal_variant.score_to_win;
	out->teams = game->variant.universal_variant.teams;
	out->time_limit = game->variant_options.time_limit;
	out->no_friendly_fire = game->variant_options.friendly_fire == _friendly_fire_off;
	return TRUE;
}

/* (halo2_mode.c, this engine's main menu up in Halo 3 mode) a game this machine joined past the front end - this
engine's game list, an address, a test - is back in its host's lobby between two games: kept as a lobby joined from
the front end is, so that Halo 3's lobby comes up for it. Before, no lobby was known here, the front end's level was not
loaded over the connection, and this engine's own lobby was shown until the next game */
void h3_net_outside_game_keep(void)
{
	struct network_game_client *client = global_network_game_client_get();

	if (h3n.mode != H3_NET_NONE || !client || global_network_game_server_get() ||
		game_connection() != _game_connection_network_client || network_game_client_get_state(client, NULL) < 2)
	{
		return;
	}
	memset(&h3n, 0, sizeof(h3n));
	h3n.mode = H3_NET_JOINED;
	h3n.connection = _game_connection_network_client;
	h3n.join_time = h3n.since = system_milliseconds();
	h3n.said_count = h3n.said_players = NONE;
	/* (joined, its player added, before the front end knew of it) */
	h3n.join_initiated = h3n.player_added = TRUE;
	platform_log("h3 net: a game joined past the front end: its lobby kept");
}

void h3_net_menu_loading(void)
{
	if (h3n.mode == H3_NET_NONE || game_connection() == _game_connection_local)
		return;
	/* (main.c loads no level asked for on a network connection: the front end's level is loaded as a local game, the
	lobby's connection back once it is up - h3_net_update) */
	h3n.loading = TRUE;
	game_connection_set(_game_connection_local);
	platform_log("h3 net: the front end loaded again, the %s lobby kept", mode_name(h3n.mode));
}

boolean h3_net_lobby_kept(boolean *forge)
{
	if (forge)
		*forge = h3n.forge;
	return h3n.mode == H3_NET_LOCAL || h3n.mode == H3_NET_SYSTEM_LINK || h3n.mode == H3_NET_JOINED;
}

void h3_net_lobby_forge(boolean forge)
{
	h3n.forge = forge;
}

/* (game_engine_king.c, game_engine_oddball.c, Halo 3 mode) a game of Halo 3's lobby counts King of the Hill's and
Oddball's score to win in seconds, as Halo 3's points are (50, 100): this engine's in minutes */
int h3_net_score_seconds(void)
{
	return halo3_mode_active() && (h3n.mode == H3_NET_LOCAL || h3n.mode == H3_NET_SYSTEM_LINK || h3n.mode == H3_NET_JOINED);
}

/* (mpbots_lobby.c, Halo 3 mode) the bots join a system link game hosted from Halo 3's lobby too */
int h3_net_bots_hosted(void)
{
	return halo3_mode_active() && h3n.mode == H3_NET_SYSTEM_LINK && global_network_game_server_get() != NULL;
}

/* the game's scores, one line: each player's name, score, kills, deaths, team; the teams' scores */
static void scores_log(void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	char line[1600];
	int length = 0;

	line[0] = 0;
	if (game_engine_running() && player_data)
	{
		struct game_variant const *variant = game_engine_get_variant();
		boolean timed = variant->game_engine_index == game_engine_king || (variant->game_engine_index == game_engine_oddball &&
			variant->game_engine_variant.oddball.oddball_ball_type != 2 /* (terminator: kills) */);

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL && length < (int)sizeof(line) - 80)
		{
			char name[13];

			ascii_of(player->name, name, sizeof(name), 12);
			long score = game_engine && game_engine->get_player_score ?
				game_engine->get_player_score(iterator.datum_index, _get_score_individual) : -1L;

			/* (King's and Oddball's scores are ticks held: in seconds here, as the score to win is) */
			if (timed)
				length += snprintf(line + length, sizeof(line) - (size_t)length, " %s s%lds k%d d%d t%ld;", name,
					score / TICKS_PER_SECOND, (int)player->statistics.kills[0], (int)player->statistics.deaths, (long)player->team_index);
			else
				length += snprintf(line + length, sizeof(line) - (size_t)length, " %s s%ld k%d d%d t%ld;", name, score,
					(int)player->statistics.kills[0], (int)player->statistics.deaths, (long)player->team_index);
		}
		if (game_engine_get_variant()->universal_variant.teams)
			length += snprintf(line + length, sizeof(line) - (size_t)length, " teams %ld-%ld%s",
				game_engine_get_team_score(0) / (timed ? TICKS_PER_SECOND : 1), game_engine_get_team_score(1) / (timed ? TICKS_PER_SECOND : 1),
				timed ? " s" : "");
	}
	platform_log("h3 net: the %s lobby's game at %ld s, %s to %ld:%s", mode_name(h3n.mode), (long)(game_time_get() / TICKS_PER_SECOND),
		!game_engine_running() ? "no game engine" : game_engine_can_score() ? "playing" : "game over",
		game_engine_running() ? (long)game_engine_get_variant()->universal_variant.score_to_win : 0L, line);
}

void h3_net_update(void)
{
	unsigned long now = system_milliseconds();
	struct network_game_client *client = global_network_game_client_get();
	struct network_game_server *server = global_network_game_server_get();

#if defined(HALO_GAME_BROWSER)
	/* (an invite to join: begun once the front end's level is up and plays as the local game) */
	if (h3_invite.pending && front_end_up() && game_in_progress() && game_connection() == _game_connection_local)
	{
		/* (its client followed from the next frame) */
		invite_begin();
		return;
	}
#endif
	if (h3n.mode == H3_NET_NONE)
		return;
	/* (the lobby's game gone - the host left, the connection lost, a game ended with B -: this machine's own again) */
	if ((h3n.mode == H3_NET_SEARCHING || h3n.mode == H3_NET_JOINED) && !client)
	{
		platform_log("h3 net: the %s lobby's client is gone: Local again", mode_name(h3n.mode));
		let_go();
		h3n.mode = H3_NET_NONE;
		return;
	}
	if ((h3n.mode == H3_NET_LOCAL || h3n.mode == H3_NET_SYSTEM_LINK) && (!server || !client))
	{
		platform_log("h3 net: the %s lobby's server is gone: Local again", mode_name(h3n.mode));
		let_go();
		h3n.mode = H3_NET_NONE;
		return;
	}
	/* (the front end's level up again after a game: the lobby's connection back; the host's game set on its server
	again - this engine's main menu, which the machines pass through after a game, sets up its own net game, its map
	the engine's default, carousel -, so that the lobby advertises and starts the game it shows) */
	/* (the front end without a level of its own, h3_menu_basic.c: back at this engine's main menu, the connection the
	lobby's all along) */
	if ((h3_menu_scene() && game_in_progress() && game_connection() == _game_connection_local && h3n.connection != _game_connection_local) ||
		(h3_menu_basic_active() && h3n.away && main_menu_is_active() && game_in_progress()))
	{
		if (game_connection() == _game_connection_local)
		{
			/* (the level's objects are made at its first tick, and a lobby kept over the network has none: after a game
			the lobby's Spartan, Elite and flag were missing) */
			void h3_campaign_level_objects_make(void);

			h3_campaign_level_objects_make();
			game_connection_set(h3n.connection);
		}
		if (h3n.loading || h3n.away)
		{
			platform_log("h3 net: the front end is up: the %s lobby again", mode_name(h3n.mode));
			h3n.game_set = FALSE;
			h3n.named = FALSE;
			/* (the teams as the lobby had them: this engine's server swaps red and blue as it goes back to the pregame
			- network_game_server_reset_to_pregame, Halo CE's sides changed each game -; Halo 3's lobby keeps them) */
			if (server && (h3n.mode == H3_NET_LOCAL || h3n.mode == H3_NET_SYSTEM_LINK))
			{
				struct network_game *game = network_game_server_get_game(server);
				long slot, swapped = 0;

				for (slot = 0; game && game->variant.universal_variant.teams && slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
				{
					if (network_player_is_valid(&game->players[slot]) && (game->players[slot].team_index == 0 ||
						game->players[slot].team_index == 1))
					{
						game->players[slot].team_index = (char)(1 - game->players[slot].team_index);
						swapped++;
					}
				}
				if (swapped)
				{
					network_game_server_send_game_data_pregame(server);
					platform_log("h3 net: %ld players' teams as the lobby had them (this engine swaps red and blue after a game)",
						swapped);
				}
			}
		}
		h3n.loading = FALSE;
		h3n.away = FALSE;
	}
	/* (a game of the lobby's under way: the front end's level gone) */
	if (!h3_menu_scene() && !main_menu_is_active() && game_in_progress() && !h3n.away)
	{
		h3n.away = TRUE;
		platform_log("h3 net: the %s lobby's game is under way", mode_name(h3n.mode));
	}
	/* (the game's progress in the log, every 15 s: its time, its scores, whether they are shown) */
	if (h3n.away && game_in_progress() && now - h3n.said_time >= 15000)
	{
		h3n.said_time = now;
		scores_log();
	}
	if (h3n.mode == H3_NET_LOCAL || h3n.mode == H3_NET_SYSTEM_LINK)
	{
		/* (the lobby's game on the server, and this machine's player in it, as this engine's lobby adds one when A is
		pressed: network_test.c's host) */
		if (!h3n.game_set && now - h3n.since >= 500)
			game_apply();
		if (!h3n.player_added && now - h3n.since >= 1000 && client)
		{
			h3n.player_added = network_game_client_add_player(client, 0);
			if (h3n.player_added)
				platform_log("h3 net: this machine's player is in the lobby");
		}
		/* (the game named after its host's player - SYSTEM LINK GAMES' Party Leader, as Halo 3 lists a party by its
		leader's gamertag -: this engine names it after the machine, its system's nickname when no profile is linked) */
		if (h3n.player_added && server && !h3n.named)
		{
			struct network_game *game = network_game_server_get_game(server);
			long slot;

			for (slot = 0; game && slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
			{
				if (network_player_is_valid(&game->players[slot]) && game->players[slot].machine_index == 0 &&
					game->players[slot].name[0])
				{
					char name[16];

					memset(game->name, 0, sizeof(game->name));
					memcpy(game->name, game->players[slot].name, sizeof(game->players[slot].name));
					network_game_server_send_game_data_pregame(server);
					h3n.named = TRUE;
					ascii_of(game->name, name, sizeof(name), 12);
					platform_log("h3 net: the game named after its host: %s", name);
					break;
				}
			}
		}
	}
	else if (h3n.mode == H3_NET_JOINED)
	{
		short state = network_game_client_get_state(client, NULL);

#if defined(HALO_GAME_BROWSER)
		/* (an invite's game: joined once its host advertises it through the tunnel - by the host's identifier, the
		invite's first digits -; refused, another version: given up) */
		if (h3n.invite[0] && !h3n.join_initiated && state < 1)
		{
			long joined = network_game_client_join_invite_host(h3n.invite);

			if (joined > 0)
			{
				h3n.join_initiated = TRUE;
				platform_log("h3 net: the invite's game heard through the tunnel: joining it (%lu ms)", now - h3n.join_time);
			}
			else if (joined < 0)
			{
				platform_log("h3 net: the invite's game can't be joined (%s)", network_game_client_refusal()[0] ?
					network_game_client_refusal() : "refused");
				let_go();
				h3n.mode = H3_NET_NONE;
				return;
			}
		}
		else
#endif
		if (!h3n.join_initiated && state < 1)
		{
			h3n.join_initiated = join_chosen(client);
			if (h3n.join_initiated)
				platform_log("h3 net: joining \"%s\" (its advertisement heard again)", h3n.join_name);
		}

		/* (joined: its player added once the client is in the host's lobby) */
		if (!h3n.player_added && state >= 2)
		{
			h3n.player_added = network_game_client_add_player(client, 0);
			if (h3n.player_added)
				platform_log("h3 net: joined: this machine's player is in the host's lobby");
		}
		/* (not reached in time: SYSTEM LINK GAMES again - h3_menu.c sees the mode) */
		if (state < 2 && now - h3n.join_time > (unsigned long)(h3n.invite[0] ? H3_NET_INVITE_JOIN_MS : H3_NET_JOIN_MS))
		{
			platform_log("h3 net: the game was not reached in %d s", (h3n.invite[0] ? H3_NET_INVITE_JOIN_MS : H3_NET_JOIN_MS) / 1000);
			let_go();
			h3n.mode = H3_NET_NONE;
			return;
		}
	}
	{
		struct h3_net_player players[16];
		long count = h3_net_players(players, 16), k, said = count;

		/* (said again as the roster or a player's team changes: LB/RB seen in the log) */
		for (k = 0; k < count; k++)
			said = said * 31 + (long)players[k].team + 2;
		if (said != h3n.said_players)
		{
			h3n.said_players = said;
			platform_log("h3 net: the lobby has %ld players (its map %s)", count, lobby_game() ? lobby_game()->map.name : "-");
			for (k = 0; k < count; k++)
			{
				char name[16];

				ascii_of(players[k].name, name, sizeof(name), 12);
				platform_log("h3 net: lobby player %ld: %s%s%s%s team %d", k + 1, name, players[k].bot ? " (bot)" : "",
					players[k].local ? " (this machine)" : "", players[k].host ? " (host)" : "", (int)players[k].team);
			}
		}
	}
}

#endif
