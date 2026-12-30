/*
SERVER_SHARED_BANS.C

The dedicated server's side of the bans file several servers share
(server_shared_bans.h). The file itself, its lock and its format are
server_ban_file.c's; here is what the server gives it: each join's
address, hardware id and Delta proofs (network_distributed.c asks after
bans.txt), a banned machine's, and sv_banlist's and sv_unban's part.

The address goes to the file only as its keyed hash, and never to the log:
the log says a machine was refused by the shared file, and which ban.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#if defined(HALO_GAME_BROWSER) && defined(HALO_SERVER)

#include "cseries.h"
#include "networking/network_server_manager.h"
#include "../../../linux/host/command_line.h"
#include "../../../linux/host/dedicated.h"
#include "../../../linux/host/server_ban_file.h"
#include "../../../linux/host/server_shared_bans.h"
#include "../../../linux/src/server_names.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

/* (network_distributed.c's: the more bans it checks after bans.txt) */
void network_distributed_set_more_bans(
	boolean (*check)(char const *address, char const *hardware_id, char const *identity));
/* (p2p.c's: an internet play peer's real address, of its stand-in) */
unsigned long p2p_peer_endpoint_address(unsigned long virtual_address);
/* (delta_peer_game.c's: a machine's bound accounts and device, as a ban
line's fields) */
int delta_peer_game_machine_identity_text(int machine_index, char *text, int size);
void platform_log(const char *format, ...);

enum
{
	/* the bans sv_banlist lists of the file, at most */
	MAXIMUM_LISTED = 200,
	/* a refusal of the same ban logged once in this long */
	REFUSAL_LOG_SECONDS = 60,
};

static struct
{
	char last_refused[SERVER_BAN_FILE_ID_SIZE];
	time_t last_refused_time;
} server_shared_bans_globals;

/* ---------- private code */

/* this server's name, for the file's server= */
static void server_name(char *text, int size)
{
	struct dedicated_status status;

	memset(&status, 0, sizeof(status));
	dedicated_server_get_status(&status);
	snprintf(text, (size_t)size, "%s", status.name[0] ? status.name : "server");
}

static boolean check(char const *address, char const *hardware_id, char const *identity)
{
	struct server_ban_file_entry entry;
	time_t now = time(NULL);

	if (!server_ban_file_match(address, hardware_id, identity, (long long)now, &entry))
		return FALSE;
	/* (a machine asks again and again while it is refused: logged once a
	minute) */
	if (strcmp(server_shared_bans_globals.last_refused, entry.id) ||
		now - server_shared_bans_globals.last_refused_time >= REFUSAL_LOG_SECONDS)
	{
		snprintf(server_shared_bans_globals.last_refused, sizeof(server_shared_bans_globals.last_refused), "%s",
			entry.id);
		server_shared_bans_globals.last_refused_time = now;
		platform_log("refused a machine banned in the shared bans file (G%.8s, %s: %s)", entry.id,
			entry.players[0] ? entry.players : "-", entry.reason[0] ? entry.reason : "-");
	}
	return TRUE;
}

static void dotted(unsigned long address, char *text, int size)
{
	text[0] = 0;
	if (!address)
		return;
	/* (an internet play peer's stand-in, 100.64.0.0/10: its real address) */
	if ((address & 0xffc00000UL) == 0x64400000UL)
	{
		unsigned long real = p2p_peer_endpoint_address(address);

		if (real)
			address = real;
	}
	snprintf(text, (size_t)size, "%lu.%lu.%lu.%lu", (address >> 24) & 255, (address >> 16) & 255,
		(address >> 8) & 255, address & 255);
}

static void left_text(long long until, unsigned long now, char *text, int size)
{
	if (!until)
		snprintf(text, (size_t)size, "forever");
	else if ((unsigned long)until <= now)
		snprintf(text, (size_t)size, "over");
	else
	{
		char duration[24];

		command_line_duration_text((long)((unsigned long)until - now), duration, sizeof(duration));
		snprintf(text, (size_t)size, "%s left", duration);
	}
}

/* ---------- public code */

boolean server_shared_bans_set(
	char const *path)
{
	if (!path || !path[0])
	{
		server_ban_file_set(NULL);
		network_distributed_set_more_bans(NULL);
		return FALSE;
	}
	if (!server_ban_file_set(path))
	{
		network_distributed_set_more_bans(NULL);
		platform_log("the shared bans file (HALO_DEDICATED_SHARED_BANS) can't be used: its folder must exist and be "
			"writable by this server");
		return FALSE;
	}
	network_distributed_set_more_bans(check);
	platform_log("shared bans: %s (%d in force)", server_ban_file_path(),
		server_ban_file_list((long long)time(NULL), NULL, 0));
	return TRUE;
}

boolean server_shared_bans_on(void)
{
	return server_ban_file_on() ? TRUE : FALSE;
}

boolean server_shared_bans_ban_machine(
	long machine_index,
	unsigned long address,
	char const *names,
	char const *reason,
	unsigned long until,
	char *id,
	int id_size)
{
	char address_text[32], identity[256] = "", server[SERVER_BAN_FILE_SERVER_SIZE];
	char const *hardware_id = NULL;

	if (id_size > 0)
		id[0] = 0;
	if (!server_ban_file_on())
		return FALSE;
	dotted(address, address_text, sizeof(address_text));
	if (machine_index != NONE)
	{
		hardware_id = network_game_server_machine_hardware_id(machine_index);
		delta_peer_game_machine_identity_text((int)machine_index, identity, sizeof(identity));
	}
	server_name(server, sizeof(server));
	if (!server_ban_file_add(address_text, hardware_id ? hardware_id : "", identity, names, reason, server,
		(long long)time(NULL), (long long)until, id, id_size))
	{
		platform_log("the shared bans file could not be written: %s is banned on this server alone",
			names && names[0] ? names : "the player");
		return FALSE;
	}
	platform_log("banned %s on every server sharing the bans file (G%.8s)", names && names[0] ? names : "-", id);
	return TRUE;
}

boolean server_shared_bans_name_banned(
	unsigned int const *name,
	int count,
	char *rule,
	long rule_size)
{
	static struct server_ban_file_entry entries[SERVER_BAN_FILE_MOST];
	int total, index;

	if (rule_size > 0)
		rule[0] = 0;
	if (!server_ban_file_on() || !name || count <= 0)
		return FALSE;
	total = server_ban_file_list((long long)time(NULL), entries, SERVER_BAN_FILE_MOST);
	for (index = 0; index < total && index < SERVER_BAN_FILE_MOST; index++)
	{
		char const *text;
		long at = 0;

		if (!entries[index].name[0] || !server_names_rule_matches(entries[index].name, name, count))
			continue;
		/* (printable, as bans.txt's rules are told) */
		for (text = entries[index].name; *text && at + 1 < rule_size; text++)
			rule[at++] = (char)((unsigned char)*text >= 32 && (unsigned char)*text < 127 ? *text : '?');
		if (rule_size > 0)
			rule[at] = 0;
		return TRUE;
	}
	return FALSE;
}

void server_shared_bans_list(
	boolean json,
	struct command_output *output)
{
	static struct server_ban_file_entry entries[MAXIMUM_LISTED];
	unsigned long now = (unsigned long)time(NULL);
	int total = server_ban_file_on() ? server_ban_file_list((long long)now, entries, MAXIMUM_LISTED) : 0;
	int index;

	for (index = 0; index < total && index < MAXIMUM_LISTED; index++)
	{
		struct server_ban_file_entry const *entry = &entries[index];
		char left[32];
		char players[SERVER_BAN_FILE_NAME_SIZE + 8];

		left_text(entry->until, now, left, sizeof(left));
		if (entry->name[0])
			snprintf(players, sizeof(players), "name=%s", entry->name);
		else
			snprintf(players, sizeof(players), "%s", entry->players);
		if (json)
		{
			command_output_printf(output, "%s{\"number\": \"G%.8s\", \"id\": \"%s\", \"server\": ", index ? ", " : "",
				entry->id, entry->id);
			command_output_json_string(output, entry->server);
			command_output_printf(output, ", \"hwid\": ");
			if (entry->hwid[0])
				command_output_json_string(output, entry->hwid);
			else
				command_output_printf(output, "null");
			command_output_printf(output, ", \"players\": ");
			command_output_json_string(output, players);
			command_output_printf(output, ", \"reason\": ");
			command_output_json_string(output, entry->reason);
			command_output_printf(output, ", \"when\": %lld, \"until\": ", entry->when);
			if (entry->until)
				command_output_printf(output, "%lld", entry->until);
			else
				command_output_printf(output, "null");
			command_output_printf(output, "}");
			continue;
		}
		if (!index)
			command_output_printf(output, "shared bans file (every server sharing it):\n");
		command_output_printf(output, " G%.8s  %-24s  %-32s  %-14s  %s  (%s)\n", entry->id,
			entry->server[0] ? entry->server : "by hand", entry->hwid[0] ? entry->hwid : "-", left,
			players[0] ? players : "-", entry->reason[0] ? entry->reason : "-");
	}
	if (total > MAXIMUM_LISTED && !json)
		command_output_printf(output, " (and %d more)\n", total - MAXIMUM_LISTED);
	if (json)
		command_output_printf(output, "], \"file_count\": %d, \"file_on\": %s", total,
			server_ban_file_on() ? "true" : "false");
}

boolean server_shared_bans_unban(
	char const *word,
	char const *by,
	struct command_output *output)
{
	struct server_ban_file_entry entry;
	char server[SERVER_BAN_FILE_SERVER_SIZE];
	int lifted;

	if (!server_ban_file_on())
	{
		command_output_printf(output, "no shared bans file here (HALO_DEDICATED_SHARED_BANS)\n");
		return FALSE;
	}
	server_name(server, sizeof(server));
	lifted = server_ban_file_lift(word + 1, server, by, (long long)time(NULL), &entry);
	if (lifted == -1)
	{
		command_output_printf(output, "more than one shared ban starts %s: give more of its digits\n", word);
		return FALSE;
	}
	if (lifted == -2)
	{
		command_output_printf(output, "the shared bans file could not be written: nothing changed\n");
		return FALSE;
	}
	if (lifted != 1)
	{
		command_output_printf(output, "no shared ban %s (sv_banlist shows each as G and 8 hex digits)\n", word);
		return FALSE;
	}
	platform_log("shared ban G%.8s (%s) lifted on every server sharing the file", entry.id,
		entry.players[0] ? entry.players : entry.name);
	command_output_printf(output, "shared ban G%.8s (%s) lifted on every server sharing the file\n", entry.id,
		entry.players[0] ? entry.players : entry.name[0] ? entry.name : "-");
	return TRUE;
}

#endif
