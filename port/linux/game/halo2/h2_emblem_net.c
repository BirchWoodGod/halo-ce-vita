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

#include "h2_emblem.h"
#include "h2_emblem_net.h"
#include "emblem_net.h"
#include "network_distributed.h"
#include "network_wire.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);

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

/* (a new game: a new table, and everything told again) */
static void h2_emblem_net_game_check(void)
{
	extern unsigned long halo_map_generation;

	if (h2_emblem_net.game != (long)halo_map_generation)
	{
		h2_emblem_net.game = (long)halo_map_generation;
		emblem_net_table_reset(&h2_emblem_net.table);
		h2_emblem_net.sent_serial = 0;
		memset(h2_emblem_net.own_known, 0, sizeof(h2_emblem_net.own_known));
		h2_emblem_net.told_at = 0;
	}
}

static boolean h2_emblem_net_wanted(void)
{
	return !network_wire_crossplay() && game_in_progress();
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
	if (network_wire_crossplay())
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
				platform_log("h2 emblem net: machine %ld player %d: foreground %d background %d", machine_index, controller,
					emblem.foreground, emblem.background);
		}
		else if (!host)
		{
			/* (the host's word, for any machine) */
			if ((present ? emblem_net_table_set(&h2_emblem_net.table, machine, controller, &emblem) :
				emblem_net_table_clear(&h2_emblem_net.table, machine, controller)) && h2_emblem_net_log())
			{
				platform_log("h2 emblem net: the host says machine %d player %d: %s foreground %d background %d", machine, controller,
					present ? "has" : "gone,", emblem.foreground, emblem.background);
			}
		}
	}
}
