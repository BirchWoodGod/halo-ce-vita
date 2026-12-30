/*
SERVER_IDENTITY.C

Who joined the dedicated server (server_identity.h). Each player of the
game is looked at twice a second: a player new to their slot, or with a
new name, is recorded once the server knows what their client is (Delta
Peer's handshake decided, and a Delta player's proof of their account
come, or a few seconds gone by), in join_history.txt (server/platform/
server_joins.c), when join_history is on. Computer players are not.

Only the file names an address; the log says a join was recorded and
nothing of it, and sv_history shows an address as a tag.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#if defined(HALO_GAME_BROWSER) && defined(HALO_SERVER)

#include "cseries.h"
#include "cseries/errors.h"
#include "game/players.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_server_manager.h"
#include "../../../linux/host/command_line.h"
#include "../../../linux/host/dedicated.h"
#include "../../../linux/host/server_matchmaking.h"
#include "../../../linux/host/server_identity.h"
#include "../../../linux/host/server_joins.h"
#include "../../../linux/host/server_moderation.h"
#include "../../../linux/host/server_config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* (network_server_manager_internal.h's) */
struct network_game *network_game_server_get_game(struct network_game_server *server);
/* (server_ce.c's: a Custom Edition player, and their address) */
boolean server_ce_player(long machine_index, long controller_index, unsigned long *address);
/* (delta_peer_game.c's: whether a machine speaks Delta with this host, -1
not known yet; its HELLO's network version and build) */
int delta_peer_game_machine_session(int machine_index);
int delta_peer_game_machine_legacy_version(int machine_index);
int delta_peer_game_machine_build(int machine_index, char *text, int size);
/* (p2p.c's: an internet play peer's real address, network byte order) */
unsigned long p2p_peer_endpoint_address(unsigned long virtual_address);
/* (the platform layer's: the data folder) */
const char *platform_data_root(void);
unsigned long system_milliseconds(void);
void platform_log(const char *format, ...);

/* ---------- constants */

#define JOIN_HISTORY_FILE "join_history.txt"

enum
{
	CHECK_MILLISECONDS = 500,
	/* how long a join waits for Delta Peer's handshake to decide what its
	client is, and a Delta player's proof of their account */
	DECIDE_MILLISECONDS = 15000,
	PROOF_MILLISECONDS = 20000,
};

/* ---------- globals */

static struct
{
	boolean configured;
	boolean on;
	long days;
	unsigned long check_time;
	struct
	{
		boolean present;
		boolean recorded;
		long machine_index;
		long controller_index;
		long name_length;
		wchar_t name[16];
		unsigned long first_seen;
	} slots[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
} identity;

/* ---------- private code */

/* a machine's address as the internet has it (an internet play peer's
stand-in, 100.64.0.0/10, its real one where known), dotted; empty if none */
static void machine_address(
	long machine_index,
	long controller_index,
	char *text,
	long size)
{
	unsigned long address = 0;

	text[0] = 0;
	if (!server_ce_player(machine_index, controller_index, &address))
		address = network_game_server_machine_address(machine_index);
	if (!address)
		return;
	if ((address & 0xFFC00000UL) == 0x64400000UL)
	{
		unsigned long network = ((address >> 24) & 0xFF) | ((address >> 8) & 0xFF00) | ((address << 8) & 0xFF0000) |
			((address << 24) & 0xFF000000UL);
		unsigned long real = p2p_peer_endpoint_address(network) & 0xFFFFFFFFUL;

		if (real)
			address = (real >> 24) | ((real >> 8) & 0xFF00) | ((real << 8) & 0xFF0000) | ((real << 24) & 0xFF000000UL);
	}
	snprintf(text, (size_t)size, "%lu.%lu.%lu.%lu", (address >> 24) & 255, (address >> 16) & 255, (address >> 8) & 255,
		address & 255);
	/* (a donated server's join history keeps it masked) */
	server_matchmaking_mask_address(text);
}

/* a machine's hardware id, its hex digits alone (empty: none told) */
static void machine_hwid(
	long machine_index,
	char *text,
	long size)
{
	char const *hwid = network_game_server_machine_hardware_id(machine_index);
	long length = 0;

	for (; hwid && *hwid && length < size - 1; hwid++)
	{
		char character = *hwid;

		if ((character >= '0' && character <= '9') || (character >= 'a' && character <= 'f'))
			text[length++] = character;
		else if (character >= 'A' && character <= 'F')
			text[length++] = (char)(character - 'A' + 'a');
	}
	text[length] = 0;
}

static void hex(
	unsigned char const *bytes,
	long count,
	char *text)
{
	static char const digits[] = "0123456789abcdef";
	long index;

	for (index = 0; index < count; index++)
	{
		text[2 * index] = digits[bytes[index] >> 4];
		text[2 * index + 1] = digits[bytes[index] & 15];
	}
	text[2 * count] = 0;
}

/* what a player's client is: 1 and the join's client, account and version
filled in, 0 not known yet (wait), -1 never to be recorded (a computer
player) */
static int decide_client(
	long machine_index,
	long controller_index,
	unsigned long waited,
	struct server_join *join)
{
	unsigned char account[16];
	char build[SERVER_JOINS_VERSION_SIZE];
	int session;

	if (server_ce_player(machine_index, controller_index, NULL))
	{
		snprintf(join->client, sizeof(join->client), "ce");
		snprintf(join->version, sizeof(join->version), "Custom Edition 1.0.10");
		return 1;
	}
	/* (a computer player: a machine with no address) */
	if (!network_game_server_machine_address(machine_index))
		return -1;
	session = delta_peer_game_machine_session((int)machine_index);
	if (session < 0)
	{
		if (waited < DECIDE_MILLISECONDS)
			return 0;
		snprintf(join->client, sizeof(join->client), "unknown");
		return 1;
	}
	if (!session)
	{
		snprintf(join->client, sizeof(join->client), "legacy");
		return 1;
	}
	snprintf(join->client, sizeof(join->client), "delta");
	if (server_moderation_machine_account(machine_index, controller_index, account, join->handle,
		(int)sizeof(join->handle)))
	{
		hex(account, 16, join->account);
	}
	else if (waited < PROOF_MILLISECONDS)
		return 0;
	build[0] = 0;
	delta_peer_game_machine_build((int)machine_index, build, (int)sizeof(build));
	snprintf(join->version, sizeof(join->version), "%s%snetwork %d", build, build[0] ? ", " : "",
		delta_peer_game_machine_legacy_version((int)machine_index));
	return 1;
}

static void configure(
	void)
{
	if (identity.configured)
		return;
	identity.configured = TRUE;
	if (!identity.days)
		identity.days = SERVER_JOINS_DEFAULT_DAYS;
	if (identity.on)
	{
		char path[1024];
		char const *root = platform_data_root();

		snprintf(path, sizeof(path), "%s%s%s", root ? root : "", root && root[0] ? "/" : "", JOIN_HISTORY_FILE);
		server_joins_set(path, (int)identity.days, (long long)time(NULL));
		error(_error_silent, "dedicated: joins kept in %s for %ld days (join_history)", JOIN_HISTORY_FILE, identity.days);
	}
	else
		server_joins_set(NULL, (int)identity.days, 0);
}

/* ---------- public code */

void server_identity_set_join_history(
	boolean on,
	long days)
{
	identity.on = on;
	identity.days = days < 1 ? SERVER_JOINS_DEFAULT_DAYS : days > SERVER_JOINS_MAXIMUM_DAYS ? SERVER_JOINS_MAXIMUM_DAYS :
		days;
	identity.configured = FALSE;
	configure();
}

boolean server_identity_join_history(
	void)
{
	return identity.on;
}

long server_identity_join_history_days(
	void)
{
	return identity.days ? identity.days : SERVER_JOINS_DEFAULT_DAYS;
}

void server_identity_update(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	unsigned long now = system_milliseconds();
	long index;

	configure();
	if (identity.check_time && now - identity.check_time < CHECK_MILLISECONDS)
		return;
	identity.check_time = now;
	if (!identity.on || !game)
	{
		csmemset(identity.slots, 0, sizeof(identity.slots));
		return;
	}
	/* (old lines dropped while nobody plays: a rewrite of the file is
	never in someone's game) */
	if (!game->player_count)
		server_joins_prune((long long)time(NULL), FALSE);
	for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player *player = &game->players[index];
		long length;
		boolean same;

		if (!network_player_is_valid(player))
		{
			identity.slots[index].present = FALSE;
			continue;
		}
		for (length = 0; length < (long)NUMBEROF(player->name) && length < (long)NUMBEROF(identity.slots[index].name) &&
			player->name[length]; length++)
			;
		same = identity.slots[index].present && identity.slots[index].machine_index == player->machine_index &&
			identity.slots[index].controller_index == player->controller_index &&
			identity.slots[index].name_length == length &&
			!memcmp(identity.slots[index].name, player->name, (size_t)length * sizeof(player->name[0]));
		if (!same)
		{
			identity.slots[index].present = TRUE;
			identity.slots[index].recorded = FALSE;
			identity.slots[index].machine_index = player->machine_index;
			identity.slots[index].controller_index = player->controller_index;
			identity.slots[index].name_length = length;
			csmemcpy(identity.slots[index].name, player->name, (size_t)length * sizeof(player->name[0]));
			identity.slots[index].first_seen = now;
		}
		if (identity.slots[index].recorded)
			continue;
		{
			struct server_join join;
			long character;
			int decided;

			csmemset(&join, 0, sizeof(join));
			decided = decide_client(player->machine_index, player->controller_index,
				now - identity.slots[index].first_seen, &join);
			if (!decided)
				continue;
			identity.slots[index].recorded = TRUE;
			if (decided < 0)
				continue;
			join.when = (long long)time(NULL);
			for (character = 0; character < length && character < (long)sizeof(join.name) - 1; character++)
				join.name[character] = player_name_character_ascii(player->name[character]);
			join.name[character] = 0;
			machine_hwid(player->machine_index, join.hwid, sizeof(join.hwid));
			machine_address(player->machine_index, player->controller_index, join.address, sizeof(join.address));
			if (server_joins_record(&join))
				error(_error_silent, "dedicated: player %ld's join recorded (%s)", index + 1, join.client);
			else
				error(_error_silent, "dedicated: could not write %s", JOIN_HISTORY_FILE);
		}
	}
}

/* a day and time, UTC, as sv_history shows it */
static void when_text(
	long long when,
	char *text,
	long size)
{
	time_t seconds = (time_t)when;
	struct tm *parts = gmtime(&seconds);

	if (!parts || !strftime(text, (size_t)size, "%Y-%m-%d %H:%M", parts))
		snprintf(text, (size_t)size, "-");
}

static boolean all_digits(
	char const *text,
	long count)
{
	long index;

	for (index = 0; text[index]; index++)
	{
		if (!(text[index] >= '0' && text[index] <= '9') &&
			!(count == 32 && ((text[index] >= 'a' && text[index] <= 'f') || (text[index] >= 'A' && text[index] <= 'F'))))
		{
			return FALSE;
		}
	}
	return index > 0 && (count <= 0 || index == count);
}

boolean server_identity_command_history(
	struct command_line const *line,
	boolean json,
	struct command_output *output)
{
	static struct server_joins_machine machines[SERVER_JOINS_MACHINES];
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	char const *query = line->words[1];
	char name[SERVER_JOINS_NAME_SIZE] = "";
	char hwid[SERVER_JOINS_HWID_SIZE] = "";
	char address[SERVER_JOINS_ADDRESS_SIZE] = "";
	char shown[96];
	long total, count, index;

	configure();
	if (!server_joins_on())
	{
		command_output_printf(output, "joins are not kept here: sv_set join_history true keeps them (in %s, for %ld "
			"days)\n", JOIN_HISTORY_FILE, server_identity_join_history_days());
		return FALSE;
	}
	/* (a player in the game, by their number or their whole name: their
	machine and their name) */
	if (game)
	{
		long number = 0;

		if (all_digits(query, 0))
			number = atol(query);
		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && !hwid[0] && !address[0]; index++)
		{
			struct network_player *player = &game->players[index];
			char player_name[SERVER_JOINS_NAME_SIZE];
			long character;

			if (!network_player_is_valid(player))
				continue;
			for (character = 0; character < (long)NUMBEROF(player->name) && player->name[character] &&
				character < (long)sizeof(player_name) - 1; character++)
			{
				player_name[character] = player_name_character_ascii(player->name[character]);
			}
			player_name[character] = 0;
			if (number ? number != index + 1 : _stricmp(player_name, query) != 0)
				continue;
			snprintf(name, sizeof(name), "%s", player_name);
			machine_hwid(player->machine_index, hwid, sizeof(hwid));
			machine_address(player->machine_index, player->controller_index, address, sizeof(address));
		}
		if (number && !name[0] && strlen(query) < 32)
		{
			command_output_printf(output, "no player %ld in the game (sv_players)\n", number);
			return FALSE;
		}
	}
	if (!name[0] && !hwid[0] && !address[0])
	{
		if (all_digits(query, 32))
		{
			for (index = 0; query[index] && index < (long)sizeof(hwid) - 1; index++)
				hwid[index] = (char)(query[index] >= 'A' && query[index] <= 'F' ? query[index] - 'A' + 'a' : query[index]);
			hwid[index] = 0;
		}
		else if (!_strnicmp(query, "addr#", 5))
			snprintf(address, sizeof(address), "%s", query);
		else
			snprintf(name, sizeof(name), "%s", query);
	}
	total = server_joins_lookup(name, hwid, address, machines, SERVER_JOINS_MACHINES);
	count = total < SERVER_JOINS_MACHINES ? total : SERVER_JOINS_MACHINES;
	snprintf(shown, sizeof(shown), "%s", query);
	if (json)
	{
		command_output_printf(output, "{\"query\": ");
		command_output_json_string(output, shown);
		command_output_printf(output, ", \"days\": %ld, \"machines\": [", server_identity_join_history_days());
	}
	else if (!count)
	{
		command_output_printf(output, "no joins of %s in the last %ld days\n", shown, server_identity_join_history_days());
		return TRUE;
	}
	else
	{
		command_output_printf(output, "%s: %ld machine%s in the last %ld days (newest first)\n", shown, total,
			total == 1 ? "" : "s", server_identity_join_history_days());
	}
	for (index = 0; index < count; index++)
	{
		struct server_joins_machine const *machine = &machines[index];
		char first[24], last[24];
		long entry;

		when_text(machine->first, first, sizeof(first));
		when_text(machine->last, last, sizeof(last));
		if (json)
		{
			command_output_printf(output, "%s{\"hwid\": ", index ? ", " : "");
			if (machine->hwid[0])
				command_output_json_string(output, machine->hwid);
			else
				command_output_printf(output, "null");
			command_output_printf(output, ", \"address\": ");
			command_output_json_string(output, machine->address_tag);
			command_output_printf(output, ", \"addresses\": %d, \"first\": %lld, \"last\": %lld, \"joins\": %d, "
				"\"more_names\": %s, \"names\": [", machine->addresses + 1, machine->first, machine->last, machine->joins,
				machine->more_names ? "true" : "false");
			for (entry = 0; entry < machine->name_count; entry++)
			{
				struct server_joins_name const *used = &machine->names[entry];

				command_output_printf(output, "%s{\"name\": ", entry ? ", " : "");
				command_output_json_string(output, used->name);
				command_output_printf(output, ", \"client\": ");
				command_output_json_string(output, used->client);
				command_output_printf(output, ", \"account\": ");
				if (used->account[0])
					command_output_json_string(output, used->account);
				else
					command_output_printf(output, "null");
				command_output_printf(output, ", \"handle\": ");
				if (used->handle[0])
					command_output_json_string(output, used->handle);
				else
					command_output_printf(output, "null");
				command_output_printf(output, ", \"version\": ");
				command_output_json_string(output, used->version);
				command_output_printf(output, ", \"first\": %lld, \"last\": %lld, \"joins\": %d}", used->first, used->last,
					used->joins);
			}
			command_output_printf(output, "]}");
			continue;
		}
		command_output_printf(output, "machine %ld: hardware id %s, address %s%s, %d join%s, %s to %s UTC\n", index + 1,
			machine->hwid[0] ? machine->hwid : "none", machine->address_tag,
			machine->addresses ? " (and others before)" : "", machine->joins, machine->joins == 1 ? "" : "s", first, last);
		for (entry = 0; entry < machine->name_count; entry++)
		{
			struct server_joins_name const *used = &machine->names[entry];
			char used_last[24];

			when_text(used->last, used_last, sizeof(used_last));
			command_output_printf(output, "  %-16s %-7s %3d %s, last %s%s%s%s%s\n", used->name, used->client,
				used->joins, used->joins == 1 ? "join" : "joins", used_last, used->handle[0] ? ", verified as " : "",
				used->handle, used->version[0] ? ", " : "", used->version);
		}
		if (machine->more_names)
			command_output_printf(output, "  (more names than shown)\n");
	}
	if (json)
		command_output_printf(output, "], \"count\": %ld}", total);
	else if (total > count)
		command_output_printf(output, "(%ld more machines not shown)\n", total - count);
	return TRUE;
}

#endif
