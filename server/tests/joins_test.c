/*
JOINS_TEST.C

The join history's file (server/platform/server_joins.c): lines written
and read back, kept to one line whatever a name holds, the old ones
dropped, and the lookups moderators make: every name a machine used, every
machine a name was used from, by hardware id or address, an address only
as a tag. Run by tools/test_server_control.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../port/linux/host/server_joins.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;

#define CHECK(condition) \
	do \
	{ \
		if (!(condition)) \
		{ \
			fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

enum
{
	DAY = 24 * 60 * 60,
	NOW = 1800000000,
};

static void join(long long when, const char *name, const char *hwid, const char *address, const char *client,
	const char *account)
{
	struct server_join entry;

	memset(&entry, 0, sizeof(entry));
	entry.when = when;
	snprintf(entry.name, sizeof(entry.name), "%s", name);
	snprintf(entry.hwid, sizeof(entry.hwid), "%s", hwid);
	snprintf(entry.address, sizeof(entry.address), "%s", address);
	snprintf(entry.client, sizeof(entry.client), "%s", client);
	snprintf(entry.account, sizeof(entry.account), "%s", account);
	CHECK(server_joins_record(&entry));
}

static const struct server_joins_name *find_name(const struct server_joins_machine *machine, const char *name)
{
	int index;

	for (index = 0; index < machine->name_count; index++)
	{
		if (!strcmp(machine->names[index].name, name))
			return &machine->names[index];
	}
	return NULL;
}

static long lines_in(const char *path)
{
	char line[1024];
	long count = 0;
	FILE *file = fopen(path, "r");

	if (!file)
		return -1;
	while (fgets(line, sizeof(line), file))
		count++;
	fclose(file);
	return count;
}

int main(int argc, char **argv)
{
	static struct server_joins_machine machines[SERVER_JOINS_MACHINES];
	static const char hwid_a[] = "0123456789abcdef0123456789abcdef";
	static const char hwid_b[] = "fedcba9876543210fedcba9876543210";
	char directory[] = "/tmp/joins_test.XXXXXX";
	char path[256], line[1024], tag[SERVER_JOINS_TAG_SIZE], tag_again[SERVER_JOINS_TAG_SIZE];
	struct server_join parsed;
	struct stat information;
	FILE *file;
	int count;

	(void)argc;
	(void)argv;
	if (!mkdtemp(directory))
	{
		perror("mkdtemp");
		return 1;
	}
	snprintf(path, sizeof(path), "%s/join_history.txt", directory);

	/* off: nothing kept, nothing found */
	server_joins_set(NULL, 90, NOW);
	CHECK(!server_joins_on());
	memset(&parsed, 0, sizeof(parsed));
	parsed.when = NOW;
	snprintf(parsed.name, sizeof(parsed.name), "nobody");
	CHECK(!server_joins_record(&parsed));
	CHECK(server_joins_lookup("nobody", NULL, NULL, machines, SERVER_JOINS_MACHINES) == 0);

	server_joins_set(path, 0, NOW);
	CHECK(server_joins_on());
	CHECK(server_joins_days() == SERVER_JOINS_DEFAULT_DAYS);
	server_joins_set(path, 90, NOW);

	/* machine A: a cheater who renames; machine B shares A's address once
	(a household), and a Delta player */
	join(NOW - 100 * DAY, "ancient", hwid_a, "198.51.100.7", "legacy", "");
	join(NOW - 3 * DAY, "ifty", hwid_a, "198.51.100.7", "legacy", "");
	join(NOW - 2 * DAY, "BOT_SERVER", hwid_a, "198.51.100.8", "legacy", "");
	join(NOW - 2 * DAY + 60, "ifty", hwid_a, "198.51.100.8", "legacy", "");
	join(NOW - DAY, "Grif", hwid_b, "198.51.100.8", "delta", "00112233445566778899aabbccddeeff");
	/* (a Mac with no hardware id: its address alone) */
	join(NOW - 10, "Simmons", "", "203.0.113.9", "delta", "");
	/* (a name with a tab, a newline and a non-ASCII byte stays one line) */
	join(NOW - 5, "bad\tname\nx\xc3", "", "203.0.113.10", "legacy", "");

	/* the file is the server's user's alone */
	CHECK(stat(path, &information) == 0 && (information.st_mode & 0077) == 0);
	CHECK(lines_in(path) == 7);
	file = fopen(path, "r");
	CHECK(file != NULL);
	if (file)
	{
		CHECK(fgets(line, sizeof(line), file) != NULL);
		CHECK(server_joins_parse_line(line, &parsed));
		CHECK(parsed.when == NOW - 100 * DAY);
		CHECK(!strcmp(parsed.name, "ancient") && !strcmp(parsed.hwid, hwid_a) && !strcmp(parsed.address, "198.51.100.7"));
		CHECK(!strcmp(parsed.client, "legacy") && !parsed.account[0] && !parsed.handle[0]);
		CHECK(strstr(line, "UTC\t") != NULL);
		while (fgets(line, sizeof(line), file))
		{
			if (strstr(line, "203.0.113.10"))
			{
				CHECK(server_joins_parse_line(line, &parsed));
				CHECK(!strcmp(parsed.name, "bad?name?x?"));
			}
		}
		fclose(file);
	}
	CHECK(!server_joins_parse_line("junk", &parsed));
	CHECK(!server_joins_parse_line("12\tno name here", &parsed));

	/* the 90 days: the line from 100 days ago goes, the rest stay */
	CHECK(server_joins_prune(NOW, 1));
	CHECK(lines_in(path) == 6);
	CHECK(!server_joins_prune(NOW, 1));
	CHECK(stat(path, &information) == 0 && (information.st_mode & 0077) == 0);
	/* (not again within a few hours, unless forced) */
	CHECK(!server_joins_prune(NOW + 3600, 0));
	CHECK(lines_in(path) == 6);

	/* every machine "ifty" was used from, and every name of each: A by its
	hardware id (its two addresses), and B, which came from A's second
	address */
	count = server_joins_lookup("IFTY", NULL, NULL, machines, SERVER_JOINS_MACHINES);
	CHECK(count == 2);
	if (count == 2)
	{
		const struct server_joins_machine *a = !strcmp(machines[0].hwid, hwid_a) ? &machines[0] : &machines[1];
		const struct server_joins_machine *b = a == &machines[0] ? &machines[1] : &machines[0];
		const struct server_joins_name *ifty = find_name(a, "ifty");

		/* (newest first: B joined last) */
		CHECK(b == &machines[0]);
		CHECK(!strcmp(a->hwid, hwid_a) && a->joins == 3 && a->name_count == 2);
		CHECK(ifty && ifty->joins == 2 && ifty->first == NOW - 3 * DAY && ifty->last == NOW - 2 * DAY + 60);
		CHECK(find_name(a, "BOT_SERVER") != NULL);
		CHECK(find_name(a, "ancient") == NULL);
		CHECK(a->addresses == 1);
		CHECK(!strncmp(a->address_tag, "addr#", 5) && strlen(a->address_tag) == 11);
		CHECK(!strcmp(b->hwid, hwid_b) && b->name_count == 1 && !strcmp(b->names[0].name, "Grif"));
		CHECK(!strcmp(b->names[0].client, "delta") && !strcmp(b->names[0].account, "00112233445566778899aabbccddeeff"));
		/* (the same address, the same tag; never the address) */
		CHECK(!strcmp(a->address_tag, b->address_tag));
		CHECK(strstr(a->address_tag, "198.51") == NULL);
	}

	/* every name a machine used, by its hardware id */
	count = server_joins_lookup(NULL, hwid_a, NULL, machines, SERVER_JOINS_MACHINES);
	CHECK(count == 2);
	/* ... by its address (dotted, or as the tag a lookup showed) */
	count = server_joins_lookup(NULL, NULL, "203.0.113.9", machines, SERVER_JOINS_MACHINES);
	CHECK(count == 1 && !machines[0].hwid[0] && !strcmp(machines[0].names[0].name, "Simmons"));
	server_joins_address_tag("203.0.113.9", tag, sizeof(tag));
	server_joins_address_tag("203.0.113.9", tag_again, sizeof(tag_again));
	CHECK(!strcmp(tag, tag_again));
	count = server_joins_lookup(NULL, NULL, tag, machines, SERVER_JOINS_MACHINES);
	CHECK(count == 1 && !strcmp(machines[0].names[0].name, "Simmons"));
	server_joins_address_tag("203.0.113.10", tag_again, sizeof(tag_again));
	CHECK(strcmp(tag, tag_again));
	/* a name nobody used, and a tag nobody has */
	CHECK(server_joins_lookup("Church", NULL, NULL, machines, SERVER_JOINS_MACHINES) == 0);
	CHECK(server_joins_lookup(NULL, NULL, "addr#000000", machines, SERVER_JOINS_MACHINES) == 0);
	/* a whole name only */
	CHECK(server_joins_lookup("ift", NULL, NULL, machines, SERVER_JOINS_MACHINES) == 0);

	/* many machines: the most a lookup holds, and how many there were */
	{
		int index;

		for (index = 0; index < SERVER_JOINS_MACHINES + 6; index++)
		{
			char hwid[SERVER_JOINS_HWID_SIZE];

			snprintf(hwid, sizeof(hwid), "%032x", index + 1);
			join(NOW - 1, "shared name", hwid, "192.0.2.1", "legacy", "");
		}
		count = server_joins_lookup("shared name", NULL, NULL, machines, 4);
		CHECK(count == SERVER_JOINS_MACHINES + 6);
	}

	remove(path);
	rmdir(directory);
	if (failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("joins: ok\n");
	return 0;
}
