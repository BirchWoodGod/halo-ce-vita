/*
H3_HOST_MIGRATION.C

(Halo 3 mode) Host migration for a game a player hosts: when the host's
machine leaves or is lost, one of the other machines becomes the host and
the game goes on - the same map, players, scores, clock and objects.
network.host_migration, on by default. A dedicated server's game is never
moved, nor a split screen game, nor a Halo 1 or Halo 2 game.

The game is a star: each client talks to the host alone, and only the host
knows the other machines' addresses. So while the game runs, a host with
the setting on sends its clients a roster (_distributed_message_h3_host_
migration, reliably, when the machines change and every few seconds): the
game's key, and each machine's index, its address as the host has it, and
its place in the order the machines would take the game over in. A client
with the setting on offers itself for that order (the same kind, to the
host).

When a client's connection to the host fails in a running game
(main.c: h3_host_migration_host_lost), it goes down the last roster's
order. The first machine in it becomes the host; every other machine
connects to it. A machine that cannot be reached, or does not answer in
H3HM_ANSWER_WAIT, is passed over for the next. With nobody left, the game
is left as before ("connection lost").

The new host loads nothing and is sent nothing: every client runs the whole
game and has the host's objects at the host's own indices, the players'
statistics, the game type's state and the clock. It makes a server that is
in the game at once, with every machine of the game at its old index
waiting for its connection (network_server_manager.c:
network_game_server_port_adopt_game), turns its own role
(game_connection(), network_distributed_take_over), and joins its own
server as any host's client does. The other machines keep their games
running and only move their connections (network_client_manager.c:
network_game_client_port_move_to_host), each saying which machine it is
(the rejoin message below). The new host then tells every machine all of
the game again, as a machine that joins a game in progress gets it: each
client lets go of what the old host told it (network_distributed_host_
changed) and says its ready again, which the new host - every machine new
to it - answers with every object, the inventories, the statistics, the
game type's state and Halo 3's own (appearance, equipment). What a client
already has at the same index is kept. (A wire layout with checkpoint
epochs: the new host's is the old host's plus one, its boundary sent at
each ready.)

The old host's machine, and any machine that has not come within
H3HM_REJOIN_WAIT, leaves the game as a machine that timed out does: its
players quit, their units die, what they carried drops. A machine that
comes after that is refused (its connection closed), and leaves the game
as one that lost its host always did: it never makes a second game of its
own.

The host's bots (mpbots_lobby.c: each the one player of a machine of the
game with no connection) go with the game: the roster names each bot's
machine, which bot it is and the skill they play at, and the new host runs
them from its next tick, their players, scores and units as they were.

The lobby and the scores too. In the lobby no game's netcode runs: the
roster and the offer ride the machines' connection streams there, as the
lobby's appearances do (h3_host_migration_lobby_tick, _lobby_message; the
same at the scores, where the game's netcode tells nothing new), and
the machine that takes the lobby over makes its server in the pregame with
the lobby's map, game type and players; the others move their connections
as in a game and get the lobby's settings from it. At the scores the server
is made in its postgame, and goes back to the lobby from there as any
host's.

Not yet: internet games (a tunnel belongs to one host and one joiner:
p2p.c); a host lost while the level loads (the roster is the loaded map's).

HALO_H3_HOST_MIGRATION_LOG=1: every roster sent and heard, in the log.
*/

#include "cseries.h"
#include "math/real_math.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_client_manager.h"
#include "networking/network_connection.h"
#include "bungie_net/network/transport_address_constants.h"
#include "main/main.h"
#include "game/game_engine.h"
#include "interface/player_ui.h"
#include "game/game.h"
#include "objects/objects.h"

#include "networking/network_server_manager.h"
#include "networking/network_server_manager_internal.h"
#include "bungie_net/common/message_header.h"
#include "halo_port_features.h"
#include "network_distributed.h"
#include "halo2_mode.h"
#if HALO_MPBOTS
#include "mpbots.h"
#endif

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

enum
{
	H3HM_VERSION = 1,
	H3HM_ENTRY_SIZE = 16,
	/* (the machines a roster names: every machine of a 16 player game, each on its own) */
	H3HM_MACHINES = 24,
	/* (how many of them are in the order) */
	H3HM_CANDIDATES = 4,
	/* (the roster every this many ticks, and at once when it changes) */
	H3HM_ROSTER_TICKS = 150,
	/* (a client: how long the machine it moved to may take to answer, in milliseconds) */
	H3HM_ANSWER_WAIT = 6000,
	/* (the new host: how long a machine of the game may take to come, in milliseconds) */
	H3HM_REJOIN_WAIT = 15000,
	/* (a round trip's step in the order, in milliseconds: machines within one step are alike) */
	H3HM_ROUND_TRIP_STEP = 30,

	/* an entry's kind (its first byte) */
	H3HM_ENTRY_GAME = 1,
	H3HM_ENTRY_MACHINE = 2,
	H3HM_ENTRY_OFFER = 3,
	/* (a bot of the host's: its machine, which bot it is, the skill the bots play at) */
	H3HM_ENTRY_BOT = 4,
	H3HM_BOTS = 15,
	/* (the lobby's roster again this often, in milliseconds) */
	H3HM_LOBBY_ROSTER_MS = 5000,

	/* where the game is (network_client_manager.c's client states: the third to the fifth) */
	H3HM_PHASE_NONE = 0,
	H3HM_PHASE_LOBBY = 2,
	H3HM_PHASE_GAME = 3,
	H3HM_PHASE_SCORES = 4,
	/* (network_server_manager.c's server states) */
	H3HM_SERVER_LOBBY = 0,
	H3HM_SERVER_GAME = 1,

	/* the rejoin message's size: the header's eight bytes, then "H3HM", the version, the machine, where its
	client is (the lobby 2, the game 3, the scores 4), a 0, the key's eight */
	H3HM_REJOIN_SIZE = 24,

	H3HM_NOT_IN_ORDER = 0xFF,
	/* (a client: a connection to the machine that should be the host is tried again this often, in
	milliseconds, until H3HM_ANSWER_WAIT: that machine may find the host gone a moment later than this one) */
	H3HM_CONNECT_INTERVAL = 250,
	/* (the main menu's "failed to join" error: a game left for the host's build, not for a host lost) */
	H3HM_ERROR_FAILED_TO_JOIN = 7,
};

enum
{
	_h3hm_idle,
	/* a client: moved to another machine, waiting for it to answer as the host */
	_h3hm_moving,
	/* the new host: waiting for the game's machines to come */
	_h3hm_gathering,
};

struct h3hm_machine
{
	unsigned char machine_index;
	/* its place in the order (0 first), or H3HM_NOT_IN_ORDER */
	unsigned char order;
	/* host byte order */
	unsigned long address;
	unsigned short port;
};

struct h3hm_message
{
	struct distributed_message_header header;
	unsigned char entries[1 + H3HM_MACHINES][H3HM_ENTRY_SIZE];
};

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
int config_boolean(char const *name);
boolean halo3_mode_active(void);
boolean h3_level_direct_loaded(void);
boolean dedicated_server_active(void);
boolean game_in_progress(void);
long game_time_get(void);
#ifdef HALO_GUIDE
void guide_toast(char const *title, char const *line);
#endif
void transport_get_nonce(void *nonce, long size);
short distributed_client_machines(long *machine_indices, short maximum);
long distributed_host_silent_milliseconds(void);
void display_error_when_main_menu_loaded(short error_code);
short ui_widget_port_take_main_menu_error(void);
void h3_net_took_over(void);

/* (network_server_manager.c, network_client_manager.c, player_queues_new.c, network_distributed.c) */
struct network_game_server_client_machine;
boolean network_game_server_port_adopt_game(struct network_game const *game, long update_number, short client_state);
boolean network_game_server_port_adopt_connection(struct network_game_server_client_machine *connected, long machine_index,
	short client_state);
unsigned long network_game_server_port_machine_address(long machine_index);
boolean network_game_server_port_machine_is_virtual(long machine_index);
void network_game_server_port_remove_virtual_machine(long machine_index);
word network_game_server_local_port(void);
boolean network_game_client_port_move_to_host(unsigned long address, word port);
boolean network_game_client_port_in_game(void);
long update_server_port_take_over(void);
long network_distributed_machine_round_trip(long machine_index);
boolean network_distributed_machine_is_ready(long machine_index);
void network_distributed_take_over(void);
void network_distributed_host_changed(void);
boolean network_distributed_client_send_reliably(void *message, word size);
boolean network_distributed_server_send_to_machine_reliably(long machine_index, void *message, word size);
int network_distributed_share_widen(boolean hosting, void const *message, int size, void *out, int room);
int network_distributed_share_narrow(boolean hosting, void const *message, int size, void *out, int room);
void network_game_client_request_immediate_start(void);
#if HALO_MPBOTS
void mpbots_set_machine(long bot_index, long machine_index);
long mpbots_machine(long bot_index);
void mpbots_lobby_take_over(long count);
void mpbots_keep_skill(short skill);
#endif

extern unsigned long halo_map_generation;

static struct
{
	short state;
	/* the game's key: made by its first host, kept by every host after it */
	unsigned char key[8];
	boolean key_known;
	unsigned long key_generation;

	/* the host: the machines that offered to take the game over, what the last roster said, and when it went */
	boolean offered[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	unsigned char sent[1 + H3HM_MACHINES][H3HM_ENTRY_SIZE];
	short sent_count;
	long sent_time;

	/* a client: the host's last roster (of the map loaded when it came) */
	struct h3hm_machine machines[H3HM_MACHINES];
	short machine_count;
	short host_machine_index;
	boolean roster_known;
	/* (the host's bots: each one's machine and which bot it is; the skill they play at) */
	struct { unsigned char machine_index, bot_index, skill; } bots[H3HM_BOTS];
	short bot_count;
	unsigned long roster_generation;
	unsigned long offer_time;

	/* a migration under way: the places in the order tried, since when the current one is waited for,
	the machine tried, and whether its roster has come (it is the host) */
	unsigned long tried;
	unsigned long since;
	boolean answered;
	short target_machine_index;
	unsigned long target_address;
	unsigned short target_port;
	/* (a connection to the machine tried was made, and when one was last tried) */
	boolean connected;
	unsigned long tried_at;
	/* (a machine of the order took this machine's connection and closed it without answering: the game has a
	host, which does not expect this machine any more - it came after the wait. It does not make itself a host) */
	boolean refused;

	/* the new host: the machines still to come, the old host's machine, and when they are given up on */
	boolean expected[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	short old_host_machine_index;
	unsigned long gather_since;
	/* (the host, in its lobby: when the roster last went) */
	unsigned long lobby_sent_at;
	/* (a test's: the lobby taken over starts its game this many milliseconds after its machines came; 0: no) */
	unsigned long test_start_at;
} h3hm;

static boolean h3hm_log(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H3_HOST_MIGRATION_LOG") != NULL && atoi(getenv("HALO_H3_HOST_MIGRATION_LOG")) != 0;
	return on != 0;
}

/* where this machine's client is in its game: the lobby, the game, the scores (H3HM_PHASE_NONE: in no game) */
static short h3hm_phase(void)
{
	struct network_game_client *client = global_network_game_client_get();
	short state = client ? network_game_client_get_state(client, NULL) : H3HM_PHASE_NONE;

	return state >= H3HM_PHASE_LOBBY && state <= H3HM_PHASE_SCORES ? state : H3HM_PHASE_NONE;
}

/* Halo 3 mode's lobby: this machine's client in its pregame (a host's server too) */
static boolean h3hm_lobby(void)
{
	struct network_game_server *server = global_network_game_server_get();

	return halo3_mode_active() && h3hm_phase() == H3HM_PHASE_LOBBY &&
		(!server || network_game_server_get_state(server, NULL) == H3HM_SERVER_LOBBY);
}

/* where the kind rides the machines' connection streams, not the game's netcode: Halo 3 mode's lobby, and the scores
after a game (this machine's client in its pregame or its postgame; a host's server out of its game too) */
static boolean h3hm_streams(void)
{
	struct network_game_server *server = global_network_game_server_get();
	short phase = h3hm_phase();

	return halo3_mode_active() && (phase == H3HM_PHASE_LOBBY || phase == H3HM_PHASE_SCORES) &&
		(!server || network_game_server_get_state(server, NULL) != H3HM_SERVER_GAME);
}

/* a Halo 3 level's game, or Halo 3 mode's lobby */
static boolean h3hm_here(void)
{
	return halo3_mode_active() && (h3_level_direct_loaded() || h3hm_lobby());
}

/* a Halo 3 level's game (or its lobby) in Halo 3 mode with the setting on, this copy not a dedicated server */
static boolean h3hm_on(void)
{
	return h3hm_here() && !dedicated_server_active() && config_boolean("network.host_migration");
}

unsigned short h3_host_migration_entry_size(void)
{
	return H3HM_ENTRY_SIZE;
}

static void h3hm_say(char const *line)
{
	platform_log("h3 host migration: %s", line);
#ifdef HALO_GUIDE
	guide_toast("HALO 3", line);
#endif
}

/* the name of a machine's first player in the game as this machine has it */
static void h3hm_machine_name(struct network_game *game, long machine_index, char *name, size_t size)
{
	long index;
	size_t c;

	snprintf(name, size, "Another player");
	for (index = 0; game && index < (long)NUMBEROF(game->players); index++)
	{
		struct network_player *player = &game->players[index];

		if (!network_player_is_valid(player) || player->machine_index != machine_index || !player->name[0])
			continue;
		for (c = 0; c + 1 < size && c < NUMBEROF(player->name) && player->name[c]; c++)
			name[c] = player->name[c] < 0x80 ? (char)player->name[c] : '?';
		name[c] = 0;
		return;
	}
}

/* (the log) every five seconds, what a migration has to keep: the clock, the players' units and the map's objects */
static void h3hm_log_state(void)
{
	static long said = NONE;
	struct object_iterator iterator;
	long tick = game_time_get(), limit = game_variant_options_get()->time_limit;
	int bipeds = 0, vehicles = 0, weapons = 0, equipment = 0;

	if (!h3hm_log() || !halo3_mode_active() || !h3_level_direct_loaded() || tick % 150 || tick == said)
		return;
	said = tick;
	object_iterator_new(&iterator, _object_mask_biped | _object_mask_vehicle | _object_mask_weapon | _object_mask_equipment, 0);
	while (object_iterator_next(&iterator))
	{
		switch (object_get(iterator.index)->object.type)
		{
		case _object_type_biped: bipeds++; break;
		case _object_type_vehicle: vehicles++; break;
		case _object_type_weapon: weapons++; break;
		default: equipment++; break;
		}
	}
	platform_log("h3 host migration: tick %ld: state: %s, time limit %ld min, %ld ticks left, game %s; "
		"%d bipeds, %d vehicles, %d weapons, %d equipment", tick,
		game_connection() == _game_connection_network_server ? "host" : "client", limit,
		limit > 0 ? limit * 60L * TICKS_PER_SECOND - tick : -1L, game_engine_running() ? "running" : "over",
		bipeds, vehicles, weapons, equipment);
}

/* ---------- the host: the roster */

static void h3hm_key_make(void)
{
	if (h3hm.key_known && h3hm.key_generation == halo_map_generation)
		return;
	transport_get_nonce(h3hm.key, sizeof(h3hm.key));
	h3hm.key_known = TRUE;
	h3hm.key_generation = halo_map_generation;
}

static void h3hm_entry_machine(unsigned char *entry, long machine_index, unsigned char order, unsigned long address,
	unsigned short port)
{
	memset(entry, 0, H3HM_ENTRY_SIZE);
	entry[0] = H3HM_ENTRY_MACHINE;
	entry[1] = (unsigned char)machine_index;
	entry[2] = order;
	entry[4] = (unsigned char)(address >> 24);
	entry[5] = (unsigned char)(address >> 16);
	entry[6] = (unsigned char)(address >> 8);
	entry[7] = (unsigned char)address;
	entry[8] = (unsigned char)(port & 0xFF);
	entry[9] = (unsigned char)(port >> 8);
}

/* the machines that still have to come, or the old host's still in the game: no roster yet */
static boolean h3hm_gathering(void)
{
	return h3hm.state == _h3hm_gathering;
}

static void h3hm_gather_tick(void);
void h3_host_migration_lobby_tick(void);

/* the roster as this host has it now: the game's entry, each machine with a connection, each bot. The machines
are `machine_indices`; `ready` asks each for the game's netcode's ready (a game under way). Its entries */
static short h3hm_roster_build(struct h3hm_message *message, long const *machine_indices, short machine_count, boolean ready,
	short *order_count_out, long *first_out)
{
	long order_machines[H3HM_CANDIDATES], order_trips[H3HM_CANDIDATES];
	short count = 0, order_count = 0, index, place;
	struct network_game_client *client = global_network_game_client_get();

	/* (the order: the machines that offered and have the game, by their round trip in steps, then by index;
	the machines are listed by index) */
	for (index = 0; index < machine_count; index++)
	{
		long machine_index = machine_indices[index];
		long trip;

		if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
			!network_game_server_port_machine_address(machine_index))
		{
			continue;
		}
		if (!h3hm.offered[machine_index] || (ready && !network_distributed_machine_is_ready(machine_index)))
			continue;
		trip = network_distributed_machine_round_trip(machine_index);
		trip = trip == NONE ? 0x7FFF : trip / H3HM_ROUND_TRIP_STEP;
		for (place = order_count; place > 0 && order_trips[place - 1] > trip; place--)
		{
			if (place < H3HM_CANDIDATES)
			{
				order_machines[place] = order_machines[place - 1];
				order_trips[place] = order_trips[place - 1];
			}
		}
		if (place < H3HM_CANDIDATES)
		{
			order_machines[place] = machine_index;
			order_trips[place] = trip;
			if (order_count < H3HM_CANDIDATES)
				order_count++;
		}
	}
	memset(message->entries, 0, sizeof(message->entries));
	message->entries[0][0] = H3HM_ENTRY_GAME;
	message->entries[0][1] = H3HM_VERSION;
	message->entries[0][2] = (unsigned char)order_count;
	message->entries[0][3] = (unsigned char)network_game_client_get_machine_index(client);
	memcpy(&message->entries[0][4], h3hm.key, sizeof(h3hm.key));
	count = 1;
	for (index = 0; index < machine_count && count < 1 + H3HM_MACHINES; index++)
	{
		long machine_index = machine_indices[index];
		unsigned long address = machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES ?
			network_game_server_port_machine_address(machine_index) : 0;
		unsigned char order = H3HM_NOT_IN_ORDER;

		if (!address)
			continue;
		for (place = 0; place < order_count; place++)
		{
			if (order_machines[place] == machine_index)
				order = (unsigned char)place;
		}
		/* (a machine that takes the game over listens where every host does) */
		h3hm_entry_machine(message->entries[count++], machine_index, order, address, network_game_server_local_port());
	}
#if HALO_MPBOTS
	/* (this host's bots: the machine that takes the game over runs them on) */
	for (index = 0; index < H3HM_BOTS && index < MPBOTS_MAXIMUM && count < 1 + H3HM_MACHINES; index++)
	{
		long machine_index = mpbots_machine(index);
		unsigned char *entry;

		if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
			!network_game_server_port_machine_is_virtual(machine_index))
		{
			continue;
		}
		entry = message->entries[count++];
		entry[0] = H3HM_ENTRY_BOT;
		entry[1] = (unsigned char)machine_index;
		entry[2] = (unsigned char)index;
		entry[3] = (unsigned char)mpbots_skill();
	}
#endif
	*order_count_out = order_count;
	*first_out = order_count ? order_machines[0] : NONE;
	return count;
}

/* (the host) an offer is its machine's: gone with its connection */
static void h3hm_offers_check(void)
{
	short index;

	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_MACHINES; index++)
	{
		if (h3hm.offered[index] && !network_game_server_port_machine_address(index))
			h3hm.offered[index] = FALSE;
	}
}

/* (network_distributed.c, the host's tick: a game under way, or its scores) */
void h3_host_migration_host_tick(void)
{
	struct h3hm_message message;
	long machine_indices[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	short machine_count, count, order_count;
	long first;
	struct network_game_client *client = global_network_game_client_get();
	struct network_game_server *server = global_network_game_server_get();

	h3hm_log_state();
	/* (the lobby's roster and the scores' go over the streams: h3_host_migration_lobby_tick) */
	if (!h3hm_on() || !server || !client || network_game_is_splitscreen_local() ||
		network_game_server_get_state(server, NULL) != H3HM_SERVER_GAME)
	{
		h3_host_migration_lobby_tick();
		return;
	}
	/* (the roster goes on meanwhile: a machine that came knows by it that this one is the host) */
	if (h3hm_gathering())
		h3hm_gather_tick();
	h3hm_key_make();
	h3hm_offers_check();
	machine_count = distributed_client_machines(machine_indices, HALO_PORT_MAXIMUM_NETWORK_MACHINES);
	count = h3hm_roster_build(&message, machine_indices, machine_count, TRUE, &order_count, &first);
	/* (the same as the last, and not yet time for it again: nothing) */
	if (count == h3hm.sent_count && !memcmp(message.entries, h3hm.sent, (size_t)count * H3HM_ENTRY_SIZE) &&
		game_time_get() >= h3hm.sent_time && game_time_get() - h3hm.sent_time < H3HM_ROSTER_TICKS)
	{
		return;
	}
	memcpy(h3hm.sent, message.entries, sizeof(h3hm.sent));
	h3hm.sent_count = count;
	h3hm.sent_time = game_time_get();
	/* (a game of this machine alone has nobody to tell) */
	if (count < 2 || !machine_count)
		return;
	if (h3hm_log())
	{
		platform_log("h3 host migration: tick %ld: roster sent: %d entries for %d machine(s), %d in the order (first: machine %ld)",
			(long)game_time_get(), (int)count - 1, (int)machine_count, (int)order_count, first);
	}
	distributed_send(&message, _distributed_message_h3_host_migration, count,
		(word)(sizeof(message.header) + (size_t)count * H3HM_ENTRY_SIZE), _distributed_to_clients_reliably);
}

/* ---------- the lobby: the roster and the offer over the machines' connection streams */

/* a message of the kind to a machine of the lobby, or (NONE) to its host */
static void h3hm_lobby_send(struct h3hm_message *message, short count, long machine_index)
{
	word size = (word)(sizeof(message->header) + (size_t)count * H3HM_ENTRY_SIZE);
	unsigned char wide[sizeof(*message) + 64];
	word header = 0;
	int wide_size;

	build_message_header(&header, size, 2, 0);
	memcpy(&message->header.header, &header, sizeof(header));
	message->header.type = _distributed_message_h3_host_migration;
	message->header.count = (byte)count;
	message->header.game_time = 0;
	wide_size = network_distributed_share_widen(machine_index != NONE, message, (int)size, wide, (int)sizeof(wide));
	if (!wide_size)
		return;
	if (machine_index == NONE)
		network_distributed_client_send_reliably(wide, (word)wide_size);
	else
		network_distributed_server_send_to_machine_reliably(machine_index, wide, (word)wide_size);
}

static void h3hm_moving_step(void);

/* (the host, out of a game) the roster over the machines' streams: to every machine with a connection when it
changed or it is time again; to one machine (`only_machine`, not NONE) at once - the answer to its rejoin */
static void h3hm_stream_roster(long only_machine)
{
	struct h3hm_message message;
	long machine_indices[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	short machine_count = 0, count, order_count, index;
	long first, own;
	unsigned long now = system_milliseconds();
	struct network_game_client *client = global_network_game_client_get();

	if (!client)
		return;
	h3hm_key_make();
	h3hm_offers_check();
	own = network_game_client_get_machine_index(client);
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_MACHINES; index++)
	{
		if (index != own && network_game_server_port_machine_address(index))
			machine_indices[machine_count++] = index;
	}
	count = h3hm_roster_build(&message, machine_indices, machine_count, FALSE, &order_count, &first);
	if (only_machine != NONE)
	{
		if (count >= 2)
			h3hm_lobby_send(&message, count, only_machine);
		return;
	}
	if (count == h3hm.sent_count && !memcmp(message.entries, h3hm.sent, (size_t)count * H3HM_ENTRY_SIZE) &&
		now - h3hm.lobby_sent_at < H3HM_LOBBY_ROSTER_MS)
	{
		return;
	}
	memcpy(h3hm.sent, message.entries, sizeof(h3hm.sent));
	h3hm.sent_count = count;
	h3hm.lobby_sent_at = now;
	if (count < 2 || !machine_count)
		return;
	if (h3hm_log())
	{
		platform_log("h3 host migration: lobby: roster sent: %d entries for %d machine(s), %d in the order (first: machine %ld)",
			(int)count - 1, (int)machine_count, (int)order_count, first);
	}
	for (index = 0; index < machine_count; index++)
		h3hm_lobby_send(&message, count, machine_indices[index]);
}

/* (halo2_mode.c, every frame the menus are up in Halo 3 mode; the host's tick at the scores) the lobby and the
scores: the host's roster to its machines; a machine on its way to the next host; that host waiting for the machines */
void h3_host_migration_lobby_tick(void)
{
	unsigned long now = system_milliseconds();
	struct network_game_client *client = global_network_game_client_get();
	struct network_game_server *server = global_network_game_server_get();

	if (!h3hm_streams() || !client)
		return;
	h3hm_moving_step();
	if (!h3hm_on() || !server || network_game_is_splitscreen_local())
		return;
	if (h3hm_gathering())
		h3hm_gather_tick();
	/* (a test's: the lobby taken over starts its game) */
	if (h3hm.test_start_at && !h3hm_gathering() && h3hm_lobby() && now - h3hm.test_start_at < 0x80000000UL)
	{
		h3hm.test_start_at = 0;
		platform_log("h3 host migration: (test) the lobby taken over starts its game");
		network_game_client_request_immediate_start();
	}
	h3hm_stream_roster(NONE);
}

/* (h2_emblem_net.c's lobby hook, on the host and on a client) a message of the kind in the lobby: TRUE, read here.
In a game it is the game's netcode's (FALSE) */
boolean h3_host_migration_lobby_message(long machine_index, void const *message, long size)
{
	unsigned char narrow[sizeof(struct h3hm_message) + 64];
	struct distributed_message_header const *header;
	int narrow_size;

	if (!h3hm_streams() || size < (long)sizeof(struct distributed_message_header) || size > (long)sizeof(narrow))
		return FALSE;
	/* (a rejoin, from a connection that has not joined, is not this hook's) */
	if (size == H3HM_REJOIN_SIZE && !memcmp((unsigned char const *)message + 8, "H3HM", 4))
		return FALSE;
	narrow_size = network_distributed_share_narrow(machine_index != NONE, message, (int)size, narrow, (int)sizeof(narrow));
	if (narrow_size < (int)sizeof(struct distributed_message_header))
		return FALSE;
	header = (struct distributed_message_header const *)narrow;
	if (header->type != _distributed_message_h3_host_migration)
		return FALSE;
	if (header->count >= 1 && header->count <= 1 + H3HM_MACHINES &&
		narrow_size >= (int)(sizeof(*header) + (size_t)header->count * H3HM_ENTRY_SIZE))
	{
		h3_host_migration_handle(narrow + sizeof(*header), header->count, machine_index);
	}
	return TRUE;
}

/* ---------- a client: the roster heard, its offer */

static struct h3hm_machine const *h3hm_in_order(short place)
{
	short index;

	for (index = 0; index < h3hm.machine_count; index++)
	{
		if (h3hm.machines[index].order == place)
			return &h3hm.machines[index];
	}
	return NULL;
}

static boolean h3hm_roster_usable(void)
{
	return h3hm.roster_known && h3hm.roster_generation == halo_map_generation && h3hm.key_known &&
		h3hm_in_order(0) != NULL;
}

/* (network_distributed.c) a message of the kind: the host's roster, on a client; a client's offer, on the host */
void h3_host_migration_handle(void const *entries, short count, long machine_index)
{
	unsigned char const *bytes = (unsigned char const *)entries;
	struct network_game_client *client = global_network_game_client_get();
	short index, own_order = H3HM_NOT_IN_ORDER;
	long own_machine_index;

	boolean lobby = h3hm_streams();

	if (count < 1 || !h3hm_here())
		return;
	if (machine_index != NONE)
	{
		/* (the host: a client offers to take the game over) */
		if (bytes[0] != H3HM_ENTRY_OFFER || bytes[1] != H3HM_VERSION || !global_network_game_server_get() ||
			machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES || !h3hm_on())
		{
			return;
		}
		if (!h3hm.offered[machine_index])
			platform_log("h3 host migration: machine %ld offers to take the game over", machine_index);
		h3hm.offered[machine_index] = TRUE;
		return;
	}
	if ((lobby ? global_network_game_server_get() != NULL : !network_game_distributed_client()) || !client ||
		bytes[0] != H3HM_ENTRY_GAME || bytes[1] != H3HM_VERSION)
	{
		return;
	}
	own_machine_index = network_game_client_get_machine_index(client);
	memcpy(h3hm.key, &bytes[4], sizeof(h3hm.key));
	h3hm.key_known = TRUE;
	h3hm.key_generation = halo_map_generation;
	h3hm.host_machine_index = bytes[3];
	/* (the roster of the machine this one moved to: it is the host) */
	if (h3hm.state == _h3hm_moving && h3hm.connected && h3hm.host_machine_index == h3hm.target_machine_index)
		h3hm.answered = TRUE;
	h3hm.machine_count = 0;
	h3hm.bot_count = 0;
	for (index = 1; index < count && h3hm.machine_count < H3HM_MACHINES; index++)
	{
		unsigned char const *entry = bytes + (size_t)index * H3HM_ENTRY_SIZE;
		struct h3hm_machine *machine;

		if (entry[0] == H3HM_ENTRY_BOT && h3hm.bot_count < H3HM_BOTS)
		{
			h3hm.bots[h3hm.bot_count].machine_index = entry[1];
			h3hm.bots[h3hm.bot_count].bot_index = entry[2];
			h3hm.bots[h3hm.bot_count].skill = entry[3];
			h3hm.bot_count++;
		}
		if (entry[0] != H3HM_ENTRY_MACHINE)
			continue;
		machine = &h3hm.machines[h3hm.machine_count++];
		machine->machine_index = entry[1];
		machine->order = entry[2];
		machine->address = (unsigned long)entry[4] << 24 | (unsigned long)entry[5] << 16 | (unsigned long)entry[6] << 8 |
			(unsigned long)entry[7];
		machine->port = (unsigned short)(entry[8] | entry[9] << 8);
		if (machine->machine_index == own_machine_index)
			own_order = machine->order;
	}
	h3hm.roster_known = TRUE;
	h3hm.roster_generation = halo_map_generation;
	if (h3hm_log())
	{
		struct h3hm_machine const *first = h3hm_in_order(0);

		platform_log("h3 host migration: %s %ld: roster heard: %d machine(s), %d bot(s), host machine %d, first in the order: machine %d",
			lobby ? "lobby, tick" : "tick", (long)game_time_get(), (int)h3hm.machine_count, (int)h3hm.bot_count,
			(int)h3hm.host_machine_index, first ? (int)first->machine_index : -1);
	}
	/* (this machine would take the game over, and the host does not have it in the order: its offer, no more
	than once in two seconds - a machine past the order's length stays out of it) */
	if (h3hm_on() && own_order == H3HM_NOT_IN_ORDER && system_milliseconds() - h3hm.offer_time > 2000)
	{
		struct h3hm_message offer;

		h3hm.offer_time = system_milliseconds() | 1;
		memset(offer.entries, 0, sizeof(offer.entries));
		offer.entries[0][0] = H3HM_ENTRY_OFFER;
		offer.entries[0][1] = H3HM_VERSION;
		if (lobby)
			h3hm_lobby_send(&offer, 1, NONE);
		else
			distributed_send(&offer, _distributed_message_h3_host_migration, 1,
				(word)(sizeof(offer.header) + H3HM_ENTRY_SIZE), _distributed_to_host_reliably);
	}
}

/* ---------- the move */

/* this machine's client tells the host it has just connected to which machine of the game it is */
static boolean h3hm_send_rejoin(long machine_index)
{
	union
	{
		struct distributed_message_header header;
		unsigned char bytes[H3HM_REJOIN_SIZE];
	} message;

	memset(&message, 0, sizeof(message));
	message.header.type = _distributed_message_h3_host_migration;
	message.header.count = 0;
	message.header.game_time = game_time_get();
	build_message_header(&message.header.header, H3HM_REJOIN_SIZE, 2, 0);
	memcpy(&message.bytes[8], "H3HM", 4);
	message.bytes[12] = H3HM_VERSION;
	message.bytes[13] = (unsigned char)machine_index;
	/* (where this machine's client is - the lobby, the game, the scores -: a host whose game has moved on tells it) */
	message.bytes[14] = (unsigned char)h3hm_phase();
	memcpy(&message.bytes[16], h3hm.key, sizeof(h3hm.key));
	return network_distributed_client_send_reliably(&message, H3HM_REJOIN_SIZE);
}

/* this machine becomes the host of the game it is in */
static boolean h3hm_take_over(void)
{
	struct network_game_client *client = global_network_game_client_get();
	struct network_game *game = network_game_client_get_game(client);
	long own_machine_index = network_game_client_get_machine_index(client);
	long update_number = 0;
	long index, bots = 0;
	short phase = h3hm_phase();

	network_game_accept_remote_connections(TRUE);
	if (!create_global_network_game_server())
	{
		platform_log("h3 host migration: this machine cannot host the game (its port is taken?)");
		network_game_accept_remote_connections(FALSE);
		return FALSE;
	}
	/* (a game under way, or over with its scores up: the host's player queues; the lobby has none) */
	if (phase != H3HM_PHASE_LOBBY)
		update_number = update_server_port_take_over();
	if (update_number == NONE || !network_game_server_port_adopt_game(game, update_number, phase))
	{
		platform_log("h3 host migration: this machine's server did not take the game");
		dispose_global_network_game_server();
		network_game_accept_remote_connections(FALSE);
		return FALSE;
	}
	game_connection_set(_game_connection_network_server);
	/* (and what a machine that hosts has set from its lobby: the map and the game type its server goes back to
	the lobby with when this game is over - network_game_server_reset_to_pregame takes them from the playlist's
	stage, empty on a machine that only ever joined) */
	main_set_multiplayer_map_name(game->map.name);
	player_ui_set_game_variant(&game->variant);
	player_ui_set_game_variant_options(&game->variant_options);
	game_engine_playlist_initialize();
	if (phase != H3HM_PHASE_LOBBY)
		network_distributed_take_over();
	h3_net_took_over();
	memset(h3hm.expected, 0, sizeof(h3hm.expected));
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_MACHINES; index++)
		h3hm.expected[index] = network_game_server_port_machine_is_virtual(index);
#if HALO_MPBOTS
	/* (the old host's bots: this machine's to run now, each at its machine; no connection of theirs is waited for) */
	for (index = 0; index < MPBOTS_MAXIMUM; index++)
		mpbots_set_machine(index, NONE);
	for (index = 0; index < h3hm.bot_count; index++)
	{
		long machine_index = h3hm.bots[index].machine_index;

		if (machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES || machine_index == h3hm.host_machine_index ||
			h3hm.bots[index].bot_index >= MPBOTS_MAXIMUM || !h3hm.expected[machine_index] ||
			mpbots_machine(h3hm.bots[index].bot_index) != NONE)
		{
			continue;
		}
		h3hm.expected[machine_index] = FALSE;
		mpbots_set_machine(h3hm.bots[index].bot_index, machine_index);
		mpbots_keep_skill(h3hm.bots[index].skill);
		bots++;
	}
	mpbots_lobby_take_over(bots);
#endif
	if (phase == H3HM_PHASE_LOBBY && getenv("HALO_H3_HOST_MIGRATION_TEST_START"))
		h3hm.test_start_at = (system_milliseconds() + (unsigned long)(atof(getenv("HALO_H3_HOST_MIGRATION_TEST_START")) * 1000.0)) | 1;
	h3hm.old_host_machine_index = h3hm.host_machine_index;
	h3hm.gather_since = system_milliseconds();
	h3hm.state = _h3hm_gathering;
	memset(h3hm.offered, 0, sizeof(h3hm.offered));
	h3hm.sent_count = 0;
	h3hm.roster_known = FALSE;
	/* (its own client, as a host's joins its own server: over this machine's loopback) */
	if (!network_game_client_port_move_to_host(IPV4_LOOPBACK_ADDRESS, network_game_server_local_port()) ||
		!h3hm_send_rejoin(own_machine_index))
	{
		platform_log("h3 host migration: this machine's client did not reach its own server");
		return FALSE;
	}
	platform_log("h3 host migration: tick %ld: this machine (machine %ld) is the host now (%s); update #%ld; %ld bot(s) kept",
		(long)game_time_get(), own_machine_index, phase == H3HM_PHASE_LOBBY ? "the lobby" : phase == H3HM_PHASE_SCORES ?
		"the scores" : "the game", update_number, bots);
	h3hm_say("You are now the host.");
	return TRUE;
}

/* (a client, moving) a connection to the machine that should be the host, and this machine's rejoin over it */
static void h3hm_connect(void)
{
	struct network_game_client *client = global_network_game_client_get();

	h3hm.tried_at = system_milliseconds();
	if (!client || !network_game_client_port_move_to_host(h3hm.target_address, h3hm.target_port) ||
		!h3hm_send_rejoin(network_game_client_get_machine_index(client)))
	{
		return;
	}
	h3hm.connected = TRUE;
	/* (a game under way: everything the old host told is asked of the new one) */
	if (h3hm_phase() == H3HM_PHASE_GAME)
		network_distributed_host_changed();
	platform_log("h3 host migration: tick %ld: connected to machine %d after %lu ms", (long)game_time_get(),
		(int)h3hm.target_machine_index, system_milliseconds() - h3hm.since);
}

/* down the order from the first place not tried: TRUE once this machine is the host, or has connected to the
machine that should be */
static boolean h3hm_next(void)
{
	struct network_game_client *client = global_network_game_client_get();
	long own_machine_index = client ? network_game_client_get_machine_index(client) : NONE;
	short place;

	for (place = 0; place < H3HM_CANDIDATES; place++)
	{
		struct h3hm_machine const *machine = h3hm_in_order(place);

		if (!machine)
			break;
		if (h3hm.tried & (1UL << place))
			continue;
		h3hm.tried |= 1UL << place;
		h3hm.target_machine_index = machine->machine_index;
		if (machine->machine_index == own_machine_index)
		{
			/* (the game went on without this machine: no second game of its own) */
			if (h3hm.refused)
			{
				platform_log("h3 host migration: the game has a host that no longer expects this machine: it does not take the game over");
				continue;
			}
			if (h3hm_take_over())
				return TRUE;
			/* (half way: a server made and the role turned, but no connection to it: the game cannot go on here) */
			if (global_network_game_server_get())
				return FALSE;
			continue;
		}
		platform_log("h3 host migration: tick %ld: moving to machine %d (place %d in the order)", (long)game_time_get(),
			(int)machine->machine_index, (int)place);
		h3hm.target_address = machine->address;
		h3hm.target_port = machine->port;
		h3hm.since = system_milliseconds();
		h3hm.state = _h3hm_moving;
		h3hm.connected = FALSE;
		h3hm.answered = FALSE;
		h3hm_connect();
		return TRUE;
	}
	return FALSE;
}

/* (main.c: a client's frame failed in a network game - its host is gone) TRUE: the game goes on, this machine
its host or on its way to the machine that is; FALSE: the game is left, as it always was */
boolean h3_host_migration_host_lost(void)
{
	struct network_game_client *client = global_network_game_client_get();
	short error;

	if (!h3hm_on() || !client || global_network_game_server_get() || h3hm_phase() == H3HM_PHASE_NONE ||
		(h3hm.state == _h3hm_idle && !h3hm_roster_usable()))
	{
		return FALSE;
	}
	/* (the error the failed frame queued for the main menu: forgotten if the game goes on) */
	error = ui_widget_port_take_main_menu_error();
	if (error == H3HM_ERROR_FAILED_TO_JOIN)
	{
		display_error_when_main_menu_loaded(error);
		return FALSE;
	}
	if (h3hm.state == _h3hm_moving && !h3hm.connected && system_milliseconds() - h3hm.since < H3HM_ANSWER_WAIT)
	{
		/* (not listening yet: again in a moment) */
		if (system_milliseconds() - h3hm.tried_at >= H3HM_CONNECT_INTERVAL)
			h3hm_connect();
		return TRUE;
	}
	if (h3hm.state == _h3hm_idle)
	{
		h3hm.tried = 0;
		h3hm.refused = FALSE;
		h3hm_say("Host left. Finding a new host...");
	}
	else if (h3hm.state == _h3hm_moving)
	{
		platform_log("h3 host migration: machine %d %s", (int)h3hm.target_machine_index,
			h3hm.connected ? "closed the connection" : "could not be reached");
		if (h3hm.connected)
			h3hm.refused = TRUE;
	}
	if (!h3hm_next())
	{
		platform_log("h3 host migration: nobody in the order could take the game over: the game is left");
		h3hm.state = _h3hm_idle;
		if (error != NONE)
			display_error_when_main_menu_loaded(error);
		return FALSE;
	}
	return TRUE;
}

/* (network_client_message_handler.c: the host said it is going down - it quit in the lobby or at the scores,
its graceful exit) TRUE: the host's word is let go of and its game is kept, so that the connection's close,
which follows at once, is taken as the host's loss and the game moves on as above; FALSE: the client shuts its
game down, as it always did (the setting off, no roster yet, or a game nobody here can take over). In a game the
host says nothing and only closes its connection */
boolean h3_host_migration_host_leaving(void)
{
	struct network_game_client *client = global_network_game_client_get();

	if (!h3hm_on() || !client || global_network_game_server_get() || h3hm_phase() == H3HM_PHASE_NONE ||
		h3hm.state != _h3hm_idle || !h3hm_roster_usable())
	{
		return FALSE;
	}
	platform_log("h3 host migration: tick %ld: the host is leaving; its game is kept for the next host",
		(long)game_time_get());
	return TRUE;
}

/* (network_distributed.c, a client's tick) the machine this one moved to: the host once its roster came;
passed over when it has not answered in time */
void h3_host_migration_client_tick(void)
{
	h3hm_log_state();
	h3hm_moving_step();
}

/* (a client's tick, in a game or in the lobby) */
static void h3hm_moving_step(void)
{
	char name[32], line[96];

	if (h3hm.state != _h3hm_moving)
		return;
	if (h3hm.answered)
	{
		struct network_game_client *client = global_network_game_client_get();

		h3hm_machine_name(client ? network_game_client_get_game(client) : NULL, h3hm.target_machine_index, name, sizeof(name));
		snprintf(line, sizeof(line), "%s is now the host.", name);
		platform_log("h3 host migration: tick %ld: machine %d answered as the host after %lu ms", (long)game_time_get(),
			(int)h3hm.target_machine_index, system_milliseconds() - h3hm.since);
		h3hm_say(line);
		h3hm.state = _h3hm_idle;
		h3hm.tried = 0;
		return;
	}
	/* (not listening yet: again in a moment - here too, a failed frame is not every state's every frame: at the
	scores the client's frame fails once, then waits out its timeout) */
	if (!h3hm.connected && system_milliseconds() - h3hm.since < H3HM_ANSWER_WAIT)
	{
		if (system_milliseconds() - h3hm.tried_at >= H3HM_CONNECT_INTERVAL)
			h3hm_connect();
		return;
	}
	if (system_milliseconds() - h3hm.since < H3HM_ANSWER_WAIT)
		return;
	if (h3hm.connected)
		platform_log("h3 host migration: machine %d did not answer as the host in %d s", (int)h3hm.target_machine_index,
			(int)(H3HM_ANSWER_WAIT / 1000));
	else
		platform_log("h3 host migration: machine %d could not be reached", (int)h3hm.target_machine_index);
	if (!h3hm_next())
	{
		platform_log("h3 host migration: nobody in the order could take the game over: the game is left");
		h3hm.state = _h3hm_idle;
		display_error_when_main_menu_loaded(6);
		network_game_abort();
	}
}

/* ---------- the new host: the game's machines come */

/* (network_server_message_handler.c: a message of the distributed netcode's from a connection that has not
joined) the rejoin of a machine of the game this machine took over: its connection takes that machine's place.
FALSE: a rejoin this host refuses (the connection is dropped); TRUE otherwise (any other message, left as it
always was: unread) */
boolean h3_host_migration_rejoin_message(struct network_game_server_client_machine *machine, void const *message, long size)
{
	unsigned char const *bytes = (unsigned char const *)message;
	long machine_index;

	if (size != H3HM_REJOIN_SIZE || bytes[2] != _distributed_message_h3_host_migration || memcmp(&bytes[8], "H3HM", 4) ||
		!h3hm_here())
	{
		return TRUE;
	}
	machine_index = bytes[13];
	if (!h3hm_on() || h3hm.state != _h3hm_gathering || bytes[12] != H3HM_VERSION || !h3hm.key_known ||
		memcmp(&bytes[16], h3hm.key, sizeof(h3hm.key)) || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
		!h3hm.expected[machine_index] || !network_game_server_port_adopt_connection(machine, machine_index, bytes[14]))
	{
		platform_log("h3 host migration: a rejoin as machine %ld refused", machine_index);
		return FALSE;
	}
	h3hm.expected[machine_index] = FALSE;
	platform_log("h3 host migration: tick %ld: machine %ld is back, %lu ms after this machine took the game over",
		(long)game_time_get(), machine_index, system_milliseconds() - h3hm.gather_since);
	/* (the lobby, the scores: this host's roster to the machine at once - its answer; a game's goes with its next tick) */
	if (h3hm_streams())
		h3hm_stream_roster(machine_index);
	return TRUE;
}

/* (the new host's tick) once every machine but the old host's has come, or the wait is over: the old host's
machine and those that did not come leave the game */
static void h3hm_gather_tick(void)
{
	boolean waiting = FALSE;
	long index;

	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_MACHINES; index++)
	{
		if (h3hm.expected[index] && index != h3hm.old_host_machine_index)
			waiting = TRUE;
	}
	if (waiting && system_milliseconds() - h3hm.gather_since < H3HM_REJOIN_WAIT)
		return;
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_MACHINES; index++)
	{
		if (!h3hm.expected[index])
			continue;
		h3hm.expected[index] = FALSE;
		if (!network_game_server_port_machine_is_virtual(index))
			continue;
		platform_log("h3 host migration: tick %ld: machine %ld leaves the game (%s)", (long)game_time_get(), index,
			index == h3hm.old_host_machine_index ? "the old host" : "it did not come to the new host");
		network_game_server_port_remove_virtual_machine(index);
	}
	platform_log("h3 host migration: tick %ld: the game goes on with this machine as its host (%lu ms)",
		(long)game_time_get(), system_milliseconds() - h3hm.gather_since);
	h3hm.state = _h3hm_idle;
	h3hm.tried = 0;
}
