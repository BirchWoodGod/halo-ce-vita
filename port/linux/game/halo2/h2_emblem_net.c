/*
H2_EMBLEM_NET.C

See h2_emblem_net.h. Project Ark's emblem_net.c carried the same messages
in the game's own message types; Halo 2 mode's system link games run the
distributed netcode, so they ride on it here, between games' ticks only
(the pregame lobby draws what was known). The table is kept until the next
game begins, so the postgame carnage report has it.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/players.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"

#include "h2_emblem.h"
#include "h2_emblem_net.h"
#include "emblem_net.h"
#include "network_distributed.h"
#include "network_wire.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
boolean dedicated_server_active(void);

enum
{
	/* a joiner's own players told again this often (reliably: only to make
	up for a host that started a new table) */
	H2_EMBLEM_NET_RESEND_MS = 3000,
	H2_EMBLEM_NET_ENTRIES_PER_MESSAGE = 16,
};

struct h2_emblem_net_message
{
	struct distributed_message_header header;
	struct emblem_net_message entries[H2_EMBLEM_NET_ENTRIES_PER_MESSAGE];
};

static struct
{
	struct emblem_net_table table;
	struct emblem_net_rate rates[EMBLEM_NET_MACHINES];
	/* (the host) the table's serial each machine was sent up to: every
	machine is sent the same, so one */
	uint32_t sent_serial;
	/* (a joiner) its own last told, and when */
	struct h2_emblem own[EMBLEM_NET_PLAYERS];
	boolean own_known[EMBLEM_NET_PLAYERS];
	unsigned long told_at;
	/* the game the table is of */
	long game;
	boolean logged;
} h2_emblem_net;

static boolean h2_emblem_net_log(void)
{
	return getenv("HALO_H2_EMBLEM_NET_LOG") != NULL;
}

/* (a new game: everything told again. What the lobby knew of the machines
still in the game stays: the host picks each player's model at the first
spawn, before a joiner's first word in the game) */
static void h2_emblem_net_keep_present(void)
{
	struct network_game *game = network_game_get_game();
	int machine;
	short k;

	if (!game)
	{
		emblem_net_table_reset(&h2_emblem_net.table);
		return;
	}
	for (machine = 0; machine < EMBLEM_NET_MACHINES; machine++)
	{
		for (k = 0; k < game->player_count && game->players[k].machine_index != machine; k++)
			;
		if (k >= game->player_count)
			emblem_net_table_clear_machine(&h2_emblem_net.table, machine);
	}
}

static void h2_emblem_net_game_check(void)
{
	extern unsigned long halo_map_generation;

	if (h2_emblem_net.game != (long)halo_map_generation)
	{
		h2_emblem_net.game = (long)halo_map_generation;
		h2_emblem_net_keep_present();
		h2_emblem_net.sent_serial = 0;
		memset(h2_emblem_net.own_known, 0, sizeof(h2_emblem_net.own_known));
		h2_emblem_net.told_at = 0;
	}
}

/* (halo2/h2_net_kinds.c: a game of Halo 2 or Halo 3 mode; a Halo 1 game has
none of this, whoever its other machines are) */
boolean h2_net_kinds_on(void);

static boolean h2_emblem_net_wanted(void)
{
	return h2_net_kinds_on() && !network_wire_crossplay() && game_in_progress();
}

unsigned short h2_emblem_net_entry_size(void)
{
	return (unsigned short)sizeof(struct emblem_net_message);
}

/* (port/linux/game/emblem_net.c's, which this build has not: h2_emblem.c) */
struct h2_emblem const *emblem_net_player(int machine, int controller)
{
	return emblem_net_table_get(&h2_emblem_net.table, machine, controller);
}

static void h2_emblem_net_send(struct h2_emblem_net_message *message, short count, short destination, long machine_index)
{
	word size = (word)(sizeof(message->header) + (size_t)count * sizeof(struct emblem_net_message));

	if (count <= 0)
		return;
	if (machine_index != NONE)
		distributed_send_to_machine_reliably(machine_index, message, _distributed_message_h2_emblems, count, size);
	else
		distributed_send(message, _distributed_message_h2_emblems, count, size, destination);
}

/* (the host) entries of the table newer than since, to destination */
static void h2_emblem_net_send_table(uint32_t since, long machine_index)
{
	struct h2_emblem_net_message message;
	short count = 0;
	int machine, controller;

	for (machine = 0; machine < EMBLEM_NET_MACHINES; machine++)
	{
		for (controller = 0; controller < EMBLEM_NET_PLAYERS; controller++)
		{
			struct emblem_net_entry const *entry = &h2_emblem_net.table.entries[machine][controller];

			if (!entry->known || entry->serial <= since)
				continue;
			emblem_net_encode(&message.entries[count++], machine, controller, 1, &entry->emblem);
			if (count == H2_EMBLEM_NET_ENTRIES_PER_MESSAGE)
			{
				h2_emblem_net_send(&message, count, _distributed_to_clients_reliably, machine_index);
				count = 0;
			}
		}
	}
	h2_emblem_net_send(&message, count, _distributed_to_clients_reliably, machine_index);
}

void h2_emblem_net_host_tick(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	h2_emblem_net_game_check();
	if (!h2_emblem_net_wanted())
		return;
	/* (its own players, as this machine draws them) */
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct h2_emblem emblem;
		int machine = player->network_player_data.machine_index, controller = player->network_player_data.controller_index;

		if (player->local_player_index == NONE || machine < 0 || machine >= EMBLEM_NET_MACHINES || controller < 0 ||
			controller >= EMBLEM_NET_PLAYERS)
		{
			continue;
		}
		h2_emblem_local(player->local_player_index, &emblem);
		if (h2_emblem_valid(&emblem) && emblem_net_table_set(&h2_emblem_net.table, machine, controller, &emblem) && h2_emblem_net_log())
			platform_log("h2 emblem net: the host's machine %d player %d: foreground %d background %d", machine, controller,
				emblem.foreground, emblem.background);
	}
	/* (what changed, to every joiner) */
	if (h2_emblem_net.table.serial != h2_emblem_net.sent_serial)
	{
		h2_emblem_net_send_table(h2_emblem_net.sent_serial, NONE);
		h2_emblem_net.sent_serial = h2_emblem_net.table.serial;
	}
}

void h2_emblem_net_send_all(long machine_index)
{
	h2_emblem_net_game_check();
	if (!h2_emblem_net_wanted() || machine_index == NONE)
		return;
	h2_emblem_net_send_table(0, machine_index);
}

void h2_emblem_net_client_tick(void)
{
	struct h2_emblem_net_message message;
	struct data_iterator iterator;
	struct player_datum *player;
	unsigned long now = system_milliseconds();
	boolean changed = FALSE;
	short count = 0;

	h2_emblem_net_game_check();
	if (!h2_emblem_net_wanted())
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct h2_emblem emblem;
		int controller = player->network_player_data.controller_index;

		if (player->local_player_index == NONE || controller < 0 || controller >= EMBLEM_NET_PLAYERS)
			continue;
		h2_emblem_local(player->local_player_index, &emblem);
		if (!h2_emblem_valid(&emblem))
			continue;
		if (!h2_emblem_net.own_known[controller] || memcmp(&h2_emblem_net.own[controller], &emblem, sizeof(emblem)))
			changed = TRUE;
		h2_emblem_net.own[controller] = emblem;
		h2_emblem_net.own_known[controller] = TRUE;
		/* (its machine the host's to fill: the host takes it from the connection) */
		emblem_net_encode(&message.entries[count++], 0, controller, 1, &emblem);
		if (count == EMBLEM_NET_PLAYERS)
			break;
	}
	if (!count || (!changed && h2_emblem_net.told_at && now - h2_emblem_net.told_at < H2_EMBLEM_NET_RESEND_MS))
		return;
	h2_emblem_net.told_at = now;
	h2_emblem_net_send(&message, count, _distributed_to_host_reliably, NONE);
	if (changed && h2_emblem_net_log())
		platform_log("h2 emblem net: %d of this machine's players' emblems told the host", (int)count);
}

void h2_emblem_net_handle(void const *entries, short count, long machine_index)
{
	struct emblem_net_message const *message = (struct emblem_net_message const *)entries;
	boolean host = global_network_game_server_get() != NULL;
	short index;

	h2_emblem_net_game_check();
	if (network_wire_crossplay() || !h2_net_kinds_on())
		return;
	for (index = 0; index < count; index++)
	{
		struct h2_emblem emblem;
		int machine, controller, present;

		if (!emblem_net_decode(&message[index], &machine, &controller, &present, &emblem))
			continue;
		if (machine_index != NONE)
		{
			/* (a joiner's own players: its machine as this host has it, at
			its rate; never a removal) */
			if (!host || machine_index < 0 || machine_index >= EMBLEM_NET_MACHINES || !present ||
				!emblem_net_rate_take(&h2_emblem_net.rates[machine_index], (uint32_t)system_milliseconds()))
			{
				continue;
			}
			if (emblem_net_table_set(&h2_emblem_net.table, (int)machine_index, controller, &emblem) && h2_emblem_net_log())
				platform_log("h2 emblem net: machine %ld player %d: foreground %d background %d, colors %d %d %d %d, model %d",
					machine_index, controller, emblem.foreground, emblem.background, emblem.colors[0], emblem.colors[1],
					emblem.colors[2], emblem.colors[3], emblem.model);
		}
		else if (!host)
		{
			/* (the host's word, for any machine) */
			if ((present ? emblem_net_table_set(&h2_emblem_net.table, machine, controller, &emblem) :
				emblem_net_table_clear(&h2_emblem_net.table, machine, controller)) && h2_emblem_net_log())
			{
				platform_log("h2 emblem net: the host says machine %d player %d: %s foreground %d background %d, colors %d %d %d %d, "
					"model %d", machine, controller, present ? "has" : "gone,", emblem.foreground, emblem.background,
					emblem.colors[0], emblem.colors[1], emblem.colors[2], emblem.colors[3], emblem.model);
			}
		}
	}
}

/* ---------- the pregame lobby

The distributed netcode runs only in a game (network_distributed_handle_
message drops everything else), so before the first game the lobby's rows
of another machine's players had no emblem. In the lobby the same entries
ride the machines' connection streams, as map sharing's messages do there
(map_share_host.c): kind 54, the distributed header with the game's
layout's further bytes (network_distributed_share_widen), the host's own
players and every joiner's told to every joined machine, a joiner's own to
the host. The receiving ends: network_server_message_handler.c and
network_client_message_handler.c (one same-line hook each), then
h2_emblem_net_handle as in a game. HALO_H2_LOBBY_EMBLEMS=0: none, as
before. */

#include "game/game_engine.h"
#include "networking/network_game_manager.h"
#include "bungie_net/common/message_header.h"
#include "halo2_mode.h"
#include "networking/network_client_manager.h"
#include "interface/player_ui.h"

boolean network_distributed_client_send_reliably(void *message, word size);
boolean network_distributed_server_send_to_machine_reliably(long machine_index, void *message, word size);
int network_distributed_share_widen(boolean hosting, void const *message, int size, void *out, int room);
int network_distributed_share_narrow(boolean hosting, void const *message, int size, void *out, int room);

enum
{
	H2_EMBLEM_NET_LOBBY_KIND = 54,
	/* (everything told again this often: a host's new lobby table, a
	joiner that came in after) */
	H2_EMBLEM_NET_LOBBY_RESEND_MS = 2000,
	/* (network_game_globals.c's client states: searching, joining, pregame) */
	H2_EMBLEM_NET_CLIENT_PREGAME = 2,
};

static struct
{
	unsigned long told_at;
	uint32_t told_serial;
	/* (a joiner) players told of */
	short told_count;
	boolean logged;
} h2_emblem_net_lobby;

static boolean h2_emblem_net_lobby_wanted(void)
{
	char const *setting = getenv("HALO_H2_LOBBY_EMBLEMS");
	short connection = game_connection();
	static int said = -1;
	int now = (network_game_get_game() != NULL) | (global_network_game_server_get() != NULL) << 1 |
		(global_network_game_client_get() != NULL) << 2 | (int)connection << 3;

	if (now != said && h2_emblem_net_log())
		platform_log("h2 emblem net: lobby: game %d server %d client %d connection %d", now & 1, (now >> 1) & 1, (now >> 2) & 1, now >> 3);
	said = now;
	/* (the lobby: this machine's client - the host has one too - in its
	pregame state, network_game_globals.c's third: the level may be loaded
	already, the game not begun) */
	return !(setting && !atoi(setting)) && h2_net_kinds_on() && !network_wire_crossplay() && network_game_get_game() != NULL &&
		global_network_game_client_get() != NULL &&
		network_game_client_get_state(global_network_game_client_get(), NULL) == H2_EMBLEM_NET_CLIENT_PREGAME;
}

static void h2_emblem_net_lobby_send(struct h2_emblem_net_message *message, short count, long machine_index)
{
	word size = (word)(sizeof(message->header) + (size_t)count * sizeof(struct emblem_net_message));
	byte wide[sizeof(*message) + 64];
	int wide_size;
	word header = 0;

	if (count <= 0)
		return;
	build_message_header(&header, size, 2, 0);
	memcpy(&message->header.header, &header, sizeof(header));
	message->header.type = H2_EMBLEM_NET_LOBBY_KIND;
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

/* (the host) the lobby's whole table to every other machine of it, when it
changed and every so often */
static void h2_emblem_net_lobby_host_send(struct network_game *game, short own, unsigned long now)
{
	struct h2_emblem_net_message message;
	short k, count = 0;

	/* (the whole table to every other machine of the lobby, when it
	changed and every so often) */
	if (h2_emblem_net.table.serial == h2_emblem_net_lobby.told_serial && h2_emblem_net_lobby.told_at &&
		now - h2_emblem_net_lobby.told_at < H2_EMBLEM_NET_LOBBY_RESEND_MS)
	{
		return;
	}
	h2_emblem_net_lobby.told_at = now;
	h2_emblem_net_lobby.told_serial = h2_emblem_net.table.serial;
	for (k = 0; k < game->machine_count; k++)
	{
		long machine_index = game->machines[k].machine_index;
		int machine, controller;

		if (machine_index == own || machine_index < 0)
			continue;
		count = 0;
		for (machine = 0; machine < EMBLEM_NET_MACHINES; machine++)
		{
			for (controller = 0; controller < EMBLEM_NET_PLAYERS; controller++)
			{
				struct emblem_net_entry const *entry = &h2_emblem_net.table.entries[machine][controller];

				if (!entry->known)
					continue;
				emblem_net_encode(&message.entries[count++], machine, controller, 1, &entry->emblem);
				if (count == H2_EMBLEM_NET_ENTRIES_PER_MESSAGE)
				{
					h2_emblem_net_lobby_send(&message, count, machine_index);
					count = 0;
				}
			}
		}
		h2_emblem_net_lobby_send(&message, count, machine_index);
	}
	if (!h2_emblem_net_lobby.logged && h2_emblem_net_log())
		platform_log("h2 emblem net: the lobby's table told %d machines", (int)game->machine_count - 1);
	h2_emblem_net_lobby.logged = TRUE;
}

void h2_emblem_net_lobby_tick(void)
{
	struct network_game *game = network_game_get_game();
	struct h2_emblem_net_message message;
	unsigned long now = system_milliseconds();
	short own, k, count = 0, players = 0;
	boolean host = global_network_game_server_get() != NULL;
	boolean playing[EMBLEM_NET_PLAYERS];

	h2_emblem_net_game_check();
	if (!h2_emblem_net_lobby_wanted())
	{
		/* (the next lobby is told at once) */
		h2_emblem_net_lobby.told_at = 0;
		return;
	}
	/* (this machine's, as the lobby's rows find it: h2_menu.c) */
	own = network_game_client_get_machine_index(global_network_game_client_get());
	if (host)
	{
		/* (the host's own players, as this machine draws them) */
		for (k = 0; k < game->player_count; k++)
		{
			struct network_player const *player = &game->players[k];
			struct h2_emblem emblem;

			if (player->machine_index != own || player->machine_index < 0 || player->machine_index >= EMBLEM_NET_MACHINES ||
				player->controller_index < 0 || player->controller_index >= EMBLEM_NET_PLAYERS)
			{
				continue;
			}
			h2_emblem_local(player->controller_index, &emblem);
			if (h2_emblem_valid(&emblem))
				emblem_net_table_set(&h2_emblem_net.table, player->machine_index, player->controller_index, &emblem);
		}
		h2_emblem_net_lobby_host_send(game, own, now);
		return;
	}
	/* (a joiner: its own players to the host, now and then, and those it is
	about to ask for: a joiner of a game in progress loads its level as soon
	as the host takes its player, before a frame that finds it listed) */
	for (k = 0; k < EMBLEM_NET_PLAYERS; k++)
		playing[k] = k == 0 || player_ui_get_active_player_profile_index(k) != NONE;
	for (k = 0; k < game->player_count; k++)
	{
		struct network_player const *player = &game->players[k];

		if (player->machine_index == own && player->controller_index >= 0 && player->controller_index < EMBLEM_NET_PLAYERS)
			playing[player->controller_index] = TRUE;
	}
	for (k = 0; k < EMBLEM_NET_PLAYERS; k++)
		players += playing[k] != FALSE;
	if (own < 0 || (h2_emblem_net_lobby.told_at && players == h2_emblem_net_lobby.told_count &&
		now - h2_emblem_net_lobby.told_at < H2_EMBLEM_NET_LOBBY_RESEND_MS))
	{
		return;
	}
	h2_emblem_net_lobby.told_at = now;
	h2_emblem_net_lobby.told_count = players;
	for (k = 0; k < EMBLEM_NET_PLAYERS; k++)
	{
		struct h2_emblem emblem;

		if (!playing[k])
			continue;
		h2_emblem_local(k, &emblem);
		if (h2_emblem_valid(&emblem))
			emblem_net_encode(&message.entries[count++], 0, k, 1, &emblem);
	}
	if (getenv("HALO_H2_EMBLEM_NET_LOG") && atoi(getenv("HALO_H2_EMBLEM_NET_LOG")) >= 2)
		platform_log("h2 emblem net: lobby: this machine %d, %d players (the first's machine %d), %d told", (int)own, (int)game->player_count,
			game->player_count > 0 ? (int)game->players[0].machine_index : -1, (int)count);
	h2_emblem_net_lobby_send(&message, count, NONE);
	if (count && !h2_emblem_net_lobby.logged && h2_emblem_net_log())
		platform_log("h2 emblem net: %d of this machine's players' emblems told the lobby's host", (int)count);
	h2_emblem_net_lobby.logged = count > 0;
}

/* (network_server_message_handler.c, network_client_message_handler.c:
a machine's stream message in the lobby or the game, machine_index NONE on
a joiner) TRUE if it was the lobby's emblems (taken or dropped) */
boolean h2_emblem_net_lobby_message(long machine_index, void const *message, long size)
{
	byte narrow[sizeof(struct h2_emblem_net_message) + 64];
	int narrow_size;
	struct distributed_message_header const *header;
	boolean h3_appearance_net_lobby_message(long machine_index, void const *message, long size);
	boolean h2_nameplate_lobby_message(long machine_index, void const *message, long size);

	/* (the lobby's nameplates, both modes: h2_nameplate.c) */
	if (h2_nameplate_lobby_message(machine_index, message, size))
		return TRUE;
	/* (Halo 3 mode: a joiner's appearances, the same way) */
	if (h3_appearance_net_lobby_message(machine_index, message, size))
		return TRUE;
	/* (Halo 3 mode: the host's map variant, to a machine that joined: h3_map_variant_net.c) */
	{
		boolean h3_map_variant_net_message(long machine_index, void const *message, long size);

		if (h3_map_variant_net_message(machine_index, message, size))
			return TRUE;
	}
	/* (Halo 3 mode, network.host_migration: the lobby's roster and a machine's offer) */
	{
		boolean h3_host_migration_lobby_message(long machine_index, void const *message, long size);

		if (h3_host_migration_lobby_message(machine_index, message, size))
			return TRUE;
	}
	if (!halo2_mode_active() || size < (long)sizeof(struct distributed_message_header) || size > (long)sizeof(narrow))
		return FALSE;
	narrow_size = network_distributed_share_narrow(machine_index != NONE, message, (int)size, narrow, (int)sizeof(narrow));
	if (narrow_size < (int)sizeof(struct distributed_message_header))
		return FALSE;
	header = (struct distributed_message_header const *)narrow;
	if (header->type != H2_EMBLEM_NET_LOBBY_KIND)
		return FALSE;
	if (narrow_size < (int)(sizeof(*header) + (size_t)header->count * sizeof(struct emblem_net_message)) ||
		header->count > H2_EMBLEM_NET_ENTRIES_PER_MESSAGE)
	{
		return TRUE;
	}
	h2_emblem_net_handle(narrow + sizeof(*header), header->count, machine_index);
	/* (a dedicated server - no player of its own, no menus
	to tick its lobby - tells the table back as its joiners tell it theirs,
	every few seconds, so each joiner's lobby rows show the others' emblems
	before the first game) */
	if (machine_index != NONE && dedicated_server_active() && global_network_game_server_get() && network_game_get_game() &&
		!network_wire_crossplay() && !(getenv("HALO_H2_LOBBY_EMBLEMS") && !atoi(getenv("HALO_H2_LOBBY_EMBLEMS"))))
	{
		h2_emblem_net_game_check();
		h2_emblem_net_lobby_host_send(network_game_get_game(), NONE, system_milliseconds());
	}
	return TRUE;
}
