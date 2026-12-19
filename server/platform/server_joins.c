/*
SERVER_JOINS.C

The dedicated server's join history (port/linux/host/server_joins.h). A
line a join, its fields apart by tabs, appended to the file as it comes:

  <unix seconds>	<UTC time>	name=...	hwid=...	ip=...	client=...	account=...	handle=...	version=...

"none" for a field that has nothing. Every value is kept to printable ASCII
without tabs, so no line a player's name is in breaks or runs on.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../port/linux/host/server_joins.h"

#include "monocypher.h"

/* (the files, on Linux and Windows) */
#include "../../port/linux/host/server_host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------- constants */

enum
{
	LINE_SIZE = 1024,
	/* the file is pruned at most this often (and at the start) */
	PRUNE_SECONDS = 6 * 60 * 60,
	/* the hardware ids and addresses a lookup follows, at most */
	LOOKUP_KEYS = 64,
	SALT_BYTES = 32,
	TAG_BYTES = 3,
};

/* ---------- globals */

static struct
{
	char path[1024];
	int days;
	long long pruned;
	int salted;
	unsigned char salt[SALT_BYTES];
} joins;

/* ---------- private code */

/* text kept to printable ASCII without tabs ("?" in place of the rest),
"none" for nothing */
static void kept(char *out, size_t size, const char *text)
{
	size_t length = 0;

	if (!size)
		return;
	for (; text && *text && length + 1 < size; text++)
		out[length++] = (unsigned char)*text >= 32 && (unsigned char)*text < 127 ? *text : '?';
	out[length] = 0;
	if (!length)
		snprintf(out, size, "none");
}

/* a field of a line ("name=" at its start or after a tab), up to the next
tab or its end, into text ("none" read as nothing): 1, else 0 */
static int field(const char *line, const char *name, char *text, size_t size)
{
	const char *cursor = line;
	size_t name_length = strlen(name), length = 0;

	if (size)
		text[0] = 0;
	while (cursor && *cursor)
	{
		if ((cursor == line || cursor[-1] == '\t') && !strncmp(cursor, name, name_length))
			break;
		cursor = strchr(cursor, '\t');
		if (cursor)
			cursor++;
	}
	if (!cursor || !*cursor)
		return 0;
	for (cursor += name_length; *cursor && *cursor != '\t' && *cursor != '\r' && *cursor != '\n' && length + 1 < size;
		cursor++)
	{
		text[length++] = *cursor;
	}
	if (size)
		text[length] = 0;
	if (!strcmp(text, "none"))
		text[0] = 0;
	return 1;
}

static int same_text(const char *a, const char *b)
{
	return a[0] && !strcasecmp(a, b);
}

/* ---------- public code */

void server_joins_set(const char *path, int days, long long now)
{
	snprintf(joins.path, sizeof(joins.path), "%s", path ? path : "");
	joins.days = days < 1 ? SERVER_JOINS_DEFAULT_DAYS : days > SERVER_JOINS_MAXIMUM_DAYS ? SERVER_JOINS_MAXIMUM_DAYS :
		days;
	joins.pruned = 0;
	if (joins.path[0])
		server_joins_prune(now, 1);
}

int server_joins_on(void)
{
	return joins.path[0] != 0;
}

int server_joins_days(void)
{
	return joins.days ? joins.days : SERVER_JOINS_DEFAULT_DAYS;
}

int server_joins_parse_line(const char *line, struct server_join *join)
{
	char *end;

	memset(join, 0, sizeof(*join));
	if (!line || line[0] < '0' || line[0] > '9')
		return 0;
	join->when = strtoll(line, &end, 10);
	if (*end != '\t' || join->when <= 0)
		return 0;
	if (!field(line, "name=", join->name, sizeof(join->name)))
		return 0;
	field(line, "hwid=", join->hwid, sizeof(join->hwid));
	field(line, "ip=", join->address, sizeof(join->address));
	field(line, "client=", join->client, sizeof(join->client));
	field(line, "account=", join->account, sizeof(join->account));
	field(line, "handle=", join->handle, sizeof(join->handle));
	field(line, "version=", join->version, sizeof(join->version));
	if (!join->client[0])
		snprintf(join->client, sizeof(join->client), "unknown");
	return 1;
}

int server_joins_record(const struct server_join *join)
{
	char line[LINE_SIZE], when[32] = "", name[SERVER_JOINS_NAME_SIZE], hwid[SERVER_JOINS_HWID_SIZE];
	char address[SERVER_JOINS_ADDRESS_SIZE], client[SERVER_JOINS_CLIENT_SIZE], account[SERVER_JOINS_ACCOUNT_SIZE];
	char handle[SERVER_JOINS_HANDLE_SIZE], version[SERVER_JOINS_VERSION_SIZE];
	time_t seconds = (time_t)join->when;
	struct tm parts;
	int length, fd, done;

	if (!joins.path[0])
		return 0;
	if (gmtime_r(&seconds, &parts))
		strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S UTC", &parts);
	kept(name, sizeof(name), join->name);
	kept(hwid, sizeof(hwid), join->hwid);
	kept(address, sizeof(address), join->address);
	kept(client, sizeof(client), join->client[0] ? join->client : "unknown");
	kept(account, sizeof(account), join->account);
	kept(handle, sizeof(handle), join->handle);
	kept(version, sizeof(version), join->version);
	length = snprintf(line, sizeof(line), "%lld\t%s\tname=%s\thwid=%s\tip=%s\tclient=%s\taccount=%s\thandle=%s\t"
		"version=%s\n", join->when, when, name, hwid, address, client, account, handle, version);
	if (length <= 0 || length >= (int)sizeof(line))
		return 0;
	/* (the server's user's alone: the file names addresses) */
	fd = open(joins.path, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0600);
	if (fd < 0)
		return 0;
	host_restrict_file(fd, 0600);
	done = (int)write(fd, line, (size_t)length) == length;
	close(fd);
	return done;
}

int server_joins_prune(long long now, int force)
{
	char temporary[1100], line[LINE_SIZE];
	long long oldest = now - (long long)server_joins_days() * 24 * 60 * 60;
	FILE *in, *out;
	int fd, dropped = 0, failed = 0;

	if (!joins.path[0] || (!force && joins.pruned && now - joins.pruned < PRUNE_SECONDS))
		return 0;
	joins.pruned = now;
	in = fopen(joins.path, "r");
	if (!in)
		return 0;
	/* (a look first: nothing to drop, nothing written) */
	while (fgets(line, sizeof(line), in))
	{
		struct server_join join;

		if (!server_joins_parse_line(line, &join) || join.when < oldest)
		{
			dropped = 1;
			break;
		}
	}
	if (!dropped)
	{
		fclose(in);
		return 0;
	}
	rewind(in);
	snprintf(temporary, sizeof(temporary), "%s.new", joins.path);
	fd = open(temporary, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	out = fd < 0 ? NULL : fdopen(fd, "w");
	if (!out)
	{
		if (fd >= 0)
			close(fd);
		fclose(in);
		return 0;
	}
	host_restrict_file(fd, 0600);
	while (fgets(line, sizeof(line), in))
	{
		struct server_join join;

		/* (a line cut short, or not one of ours, goes too) */
		if (!strchr(line, '\n') || !server_joins_parse_line(line, &join) || join.when < oldest)
			continue;
		if (fputs(line, out) < 0)
			failed = 1;
	}
	fclose(in);
	if (fflush(out) != 0 || fsync(fileno(out)) != 0)
		failed = 1;
	if (fclose(out) != 0)
		failed = 1;
	if (failed || rename(temporary, joins.path) != 0)
	{
		remove(temporary);
		return 0;
	}
	return 1;
}

void server_joins_address_tag(const char *address, char *tag, int size)
{
	static const char digits[] = "0123456789abcdef";
	unsigned char hash[TAG_BYTES];
	char text[sizeof("addr#") + 2 * TAG_BYTES];
	int index;

	if (size <= 0)
		return;
	if (!address || !address[0])
	{
		snprintf(tag, (size_t)size, "none");
		return;
	}
	if (!joins.salted)
	{
		if (!host_random_bytes(joins.salt, sizeof(joins.salt)))
			memset(joins.salt, 0x5A, sizeof(joins.salt));
		joins.salted = 1;
	}
	crypto_blake2b_keyed(hash, sizeof(hash), joins.salt, sizeof(joins.salt), (const uint8_t *)address, strlen(address));
	memcpy(text, "addr#", 5);
	for (index = 0; index < TAG_BYTES; index++)
	{
		text[5 + 2 * index] = digits[hash[index] >> 4];
		text[6 + 2 * index] = digits[hash[index] & 15];
	}
	text[5 + 2 * TAG_BYTES] = 0;
	snprintf(tag, (size_t)size, "%s", text);
}

/* the hardware ids and addresses a lookup follows */
struct keys
{
	int hwid_count;
	char hwids[LOOKUP_KEYS][SERVER_JOINS_HWID_SIZE];
	int address_count;
	char addresses[LOOKUP_KEYS][SERVER_JOINS_ADDRESS_SIZE];
};

static int has_hwid(const struct keys *keys, const char *hwid)
{
	int index;

	for (index = 0; hwid[0] && index < keys->hwid_count; index++)
	{
		if (!strcasecmp(keys->hwids[index], hwid))
			return 1;
	}
	return 0;
}

static int has_address(const struct keys *keys, const char *address)
{
	int index;

	for (index = 0; address[0] && index < keys->address_count; index++)
	{
		if (!strcmp(keys->addresses[index], address))
			return 1;
	}
	return 0;
}

static void add_hwid(struct keys *keys, const char *hwid)
{
	if (hwid[0] && !has_hwid(keys, hwid) && keys->hwid_count < LOOKUP_KEYS)
		snprintf(keys->hwids[keys->hwid_count++], SERVER_JOINS_HWID_SIZE, "%s", hwid);
}

static void add_address(struct keys *keys, const char *address)
{
	if (address[0] && !has_address(keys, address) && keys->address_count < LOOKUP_KEYS)
		snprintf(keys->addresses[keys->address_count++], SERVER_JOINS_ADDRESS_SIZE, "%s", address);
}

/* a machine's group in a lookup: its hardware id, else its address */
static struct server_joins_machine *machine_for(struct server_joins_machine *machines, int *count, int most,
	char group_keys[][SERVER_JOINS_ADDRESS_SIZE + 8], int *total, const struct server_join *join)
{
	char key[SERVER_JOINS_ADDRESS_SIZE + 8];
	int index;

	if (join->hwid[0])
		snprintf(key, sizeof(key), "h:%s", join->hwid);
	else
		snprintf(key, sizeof(key), "a:%s", join->address);
	for (index = 0; index < *count; index++)
	{
		if (!strcasecmp(group_keys[index], key))
			return &machines[index];
	}
	(*total)++;
	if (*count >= most)
		return NULL;
	snprintf(group_keys[*count], SERVER_JOINS_ADDRESS_SIZE + 8, "%s", key);
	memset(&machines[*count], 0, sizeof(machines[*count]));
	snprintf(machines[*count].hwid, sizeof(machines[*count].hwid), "%s", join->hwid);
	machines[*count].first = join->when;
	return &machines[(*count)++];
}

static void machine_add(struct server_joins_machine *machine, const struct server_join *join, char *last_address)
{
	struct server_joins_name *name = NULL;
	int index;

	if (join->when < machine->first)
		machine->first = join->when;
	if (join->when >= machine->last)
	{
		machine->last = join->when;
		if (join->address[0] && strcmp(last_address, join->address))
		{
			if (last_address[0])
				machine->addresses++;
			snprintf(last_address, SERVER_JOINS_ADDRESS_SIZE, "%s", join->address);
			server_joins_address_tag(join->address, machine->address_tag, sizeof(machine->address_tag));
		}
	}
	machine->joins++;
	for (index = 0; index < machine->name_count && !name; index++)
	{
		if (!strcasecmp(machine->names[index].name, join->name))
			name = &machine->names[index];
	}
	if (!name)
	{
		if (machine->name_count >= SERVER_JOINS_NAMES)
		{
			machine->more_names = 1;
			return;
		}
		name = &machine->names[machine->name_count++];
		memset(name, 0, sizeof(*name));
		snprintf(name->name, sizeof(name->name), "%s", join->name);
		name->first = join->when;
	}
	if (join->when < name->first)
		name->first = join->when;
	if (join->when >= name->last)
	{
		name->last = join->when;
		snprintf(name->client, sizeof(name->client), "%s", join->client);
		snprintf(name->account, sizeof(name->account), "%s", join->account);
		snprintf(name->handle, sizeof(name->handle), "%s", join->handle);
		snprintf(name->version, sizeof(name->version), "%s", join->version);
	}
	name->joins++;
}

static int by_last(const void *a, const void *b)
{
	long long x = ((const struct server_joins_machine *)a)->last, y = ((const struct server_joins_machine *)b)->last;

	return x < y ? 1 : x > y ? -1 : 0;
}

static int name_by_last(const void *a, const void *b)
{
	long long x = ((const struct server_joins_name *)a)->last, y = ((const struct server_joins_name *)b)->last;

	return x < y ? 1 : x > y ? -1 : 0;
}

int server_joins_lookup(const char *name, const char *hwid, const char *address, struct server_joins_machine *machines,
	int most)
{
	static struct keys keys;
	static char group_keys[SERVER_JOINS_MACHINES][SERVER_JOINS_ADDRESS_SIZE + 8];
	static char last_addresses[SERVER_JOINS_MACHINES][SERVER_JOINS_ADDRESS_SIZE];
	char line[LINE_SIZE];
	struct server_join join;
	int tag_asked = address && !strncmp(address, "addr#", 5);
	int count = 0, total = 0, pass, index;
	FILE *file;

	if (most > SERVER_JOINS_MACHINES)
		most = SERVER_JOINS_MACHINES;
	memset(&keys, 0, sizeof(keys));
	if (hwid && hwid[0])
		add_hwid(&keys, hwid);
	if (address && address[0] && !tag_asked)
		add_address(&keys, address);
	if (!joins.path[0] || !(file = fopen(joins.path, "r")))
		return 0;
	/* (1: the machines the name was used from, and the address a tag
	stands for; 2: the hardware ids seen at those addresses and the
	addresses those hardware ids came from; 3: every line of them) */
	for (pass = 1; pass <= 3; pass++)
	{
		struct keys found;

		if (pass == 2)
			memcpy(&found, &keys, sizeof(found));
		rewind(file);
		while (fgets(line, sizeof(line), file))
		{
			if (!server_joins_parse_line(line, &join))
				continue;
			if (pass == 1)
			{
				if (name && name[0] && same_text(join.name, name))
				{
					add_hwid(&keys, join.hwid);
					add_address(&keys, join.address);
				}
				if (tag_asked && join.address[0])
				{
					char tag[SERVER_JOINS_TAG_SIZE];

					server_joins_address_tag(join.address, tag, sizeof(tag));
					if (!strcasecmp(tag, address))
						add_address(&keys, join.address);
				}
				continue;
			}
			if (pass == 2)
			{
				if (has_hwid(&found, join.hwid))
					add_address(&keys, join.address);
				if (has_address(&found, join.address))
					add_hwid(&keys, join.hwid);
				continue;
			}
			if (has_hwid(&keys, join.hwid) || has_address(&keys, join.address))
			{
				struct server_joins_machine *machine = machine_for(machines, &count, most, group_keys, &total, &join);

				if (machine)
					machine_add(machine, &join, last_addresses[machine - machines]);
			}
		}
		if (pass == 1 && !keys.hwid_count && !keys.address_count)
			break;
		if (pass == 2)
			memset(last_addresses, 0, sizeof(last_addresses));
	}
	fclose(file);
	qsort(machines, (size_t)count, sizeof(machines[0]), by_last);
	for (index = 0; index < count; index++)
		qsort(machines[index].names, (size_t)machines[index].name_count, sizeof(machines[index].names[0]), name_by_last);
	return total;
}
