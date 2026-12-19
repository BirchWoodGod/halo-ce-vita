/*
BAN_FILE_TEST.C

The bans file several servers share (server/platform/server_ban_file.c):
a ban made by one is found by another, by hardware id, address (kept
hashed, or written by hand), account or device; lifting is a line too;
a ban for a while ends; lines written by hand count; and many processes
writing at once lose no line and break none. Run by
tools/test_server_control.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../port/linux/host/server_ban_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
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
	NOW = 1800000000,
	WRITERS = 8,
	BANS_EACH = 50,
};

static const char hwid_a[] = "0123456789abcdef0123456789abcdef";
static const char hwid_b[] = "fedcba9876543210fedcba9876543210";
static const char account[] = "00112233445566778899aabbccddeeff";
static const char device[] = "ffeeddccbbaa99887766554433221100";

static int contains(const char *path, const char *text)
{
	char line[4096];
	int found = 0;
	FILE *in = fopen(path, "r");

	if (!in)
		return 0;
	while (!found && fgets(line, sizeof(line), in))
		found = strstr(line, text) != NULL;
	fclose(in);
	return found;
}

int main(void)
{
	static struct server_ban_file_entry entries[SERVER_BAN_FILE_MOST];
	char directory[] = "/tmp/ban_file_test.XXXXXX";
	char path[256], key[300], id[SERVER_BAN_FILE_ID_SIZE], hashed[64], prefix[16], line[4096];
	struct server_ban_file_entry entry;
	struct stat information;
	FILE *out;
	int count, writer, index;

	if (!mkdtemp(directory))
	{
		perror("mkdtemp");
		return 1;
	}

	/* none: nothing banned, nothing written */
	CHECK(!server_ban_file_set(NULL));
	CHECK(!server_ban_file_on());
	CHECK(!server_ban_file_match("198.51.100.7", hwid_a, "", NOW, &entry));
	CHECK(!server_ban_file_add("198.51.100.7", hwid_a, "", "x", "y", "s", NOW, 0, id, sizeof(id)));

	/* a folder: its shared_bans.txt and key, made, the server's account's
	alone */
	CHECK(server_ban_file_set(directory));
	CHECK(server_ban_file_on());
	snprintf(path, sizeof(path), "%s/shared_bans.txt", directory);
	snprintf(key, sizeof(key), "%s.key", path);
	CHECK(!strcmp(server_ban_file_path(), path));
	CHECK(stat(key, &information) == 0 && information.st_size == 32 && (information.st_mode & 0077) == 0);
	CHECK(stat(path, &information) == 0 && (information.st_mode & 0077) == 0);

	/* server one bans a machine by its hardware id and address */
	CHECK(server_ban_file_add("198.51.100.7", hwid_a, "", "ifty", "banned by Milenko: cheating", "[C] Red vs Blue", NOW,
		0, id, sizeof(id)));
	CHECK(strlen(id) == 16);
	/* (the address is never in the file) */
	CHECK(!contains(path, "198.51.100.7"));
	CHECK(server_ban_file_address_hash("198.51.100.7", hashed, sizeof(hashed)) && !strncmp(hashed, "b2:", 3));
	CHECK(contains(path, hashed));

	/* server two (the same folder, its own process in life: here the same
	key read again) finds it by either */
	CHECK(server_ban_file_set(path));
	CHECK(server_ban_file_match("", hwid_a, "", NOW, &entry));
	CHECK(!strcmp(entry.id, id) && !strcmp(entry.players, "ifty") && !strcmp(entry.server, "[C] Red vs Blue"));
	CHECK(entry.has_address && !entry.until && entry.when == NOW);
	CHECK(server_ban_file_match("198.51.100.7", "", "", NOW, &entry));
	/* (the whole address and hardware id only) */
	CHECK(!server_ban_file_match("198.51.100.70", hwid_b, "", NOW, &entry));
	CHECK(!server_ban_file_match("198.51.100", "0123456789abcdef", "", NOW, &entry));
	CHECK(server_ban_file_set(directory));

	/* a ban for a while, by a Delta account and device, from a machine
	with no address told */
	CHECK(server_ban_file_add("", "", "account=" "00112233445566778899aabbccddeeff\tdevice=" "ffeeddccbbaa99887766554433221100",
		"Grif", "banned for 2h", "[C] Chupathingy", NOW, NOW + 7200, id, sizeof(id)));
	CHECK(server_ban_file_match("", "", "account=aaaabbbbccccddddeeeeffff00001111,00112233445566778899aabbccddeeff",
		NOW, &entry));
	CHECK(entry.until == NOW + 7200);
	CHECK(server_ban_file_match("", "", "account=aaaabbbbccccddddeeeeffff00001111\tdevice=ffeeddccbbaa99887766554433221100",
		NOW, &entry));
	CHECK(!server_ban_file_match("", "", "account=aaaabbbbccccddddeeeeffff00001111", NOW, &entry));
	/* ... over once its time is */
	CHECK(!server_ban_file_match("", "", "device=ffeeddccbbaa99887766554433221100", NOW + 7200, &entry));
	(void)account;
	(void)device;

	/* nothing to ban by: refused */
	CHECK(!server_ban_file_add("", "", "", "nobody", "x", "s", NOW, 0, id, sizeof(id)));
	CHECK(!server_ban_file_add("unknown", "", NULL, "nobody", "x", "s", NOW, 0, id, sizeof(id)));

	/* lines written by hand: a plain address, a name rule, a comment */
	out = fopen(path, "a");
	CHECK(out != NULL);
	if (out)
	{
		fprintf(out, "# by hand\n");
		fprintf(out, "ip=203.0.113.9\treason=by hand\n");
		fprintf(out, "name=BOT_SERVER\treason=cheating\n");
		/* (a last line with no end) */
		fprintf(out, "hwid=%s", hwid_b);
		fclose(out);
	}
	CHECK(server_ban_file_match("203.0.113.9", "", "", NOW, &entry));
	CHECK(strlen(entry.id) == 16 && !strcmp(entry.reason, "by hand"));
	CHECK(server_ban_file_match("", hwid_b, "", NOW, &entry));
	count = server_ban_file_list(NOW, entries, SERVER_BAN_FILE_MOST);
	CHECK(count == 5);
	CHECK(count == 5 && !strcmp(entries[3].name, "BOT_SERVER"));

	/* a player's text can't make a line of its own */
	CHECK(server_ban_file_add("192.0.2.1", "", "", "evil\tname\nhwid=" "fedcba9876543210fedcba9876543210", "x\ny",
		"s", NOW, 0, id, sizeof(id)));
	out = fopen(path, "a");
	if (out)
	{
		fprintf(out, "\n");
		fclose(out);
	}
	CHECK(server_ban_file_list(NOW, NULL, 0) == 6);

	/* lifting: by the first digits, on every server; another lift of it
	finds none */
	CHECK(server_ban_file_match("", hwid_a, "", NOW, &entry));
	snprintf(prefix, sizeof(prefix), "%.8s", entry.id);
	CHECK(server_ban_file_lift(prefix, "[C] Chupathingy", "Milenko", NOW + 60, &entry) == 1);
	CHECK(!server_ban_file_match("198.51.100.7", hwid_a, "", NOW + 60, &entry));
	CHECK(server_ban_file_lift(prefix, "[C] Chupathingy", "Milenko", NOW + 60, &entry) == 0);
	CHECK(server_ban_file_lift("zz", "s", "b", NOW, &entry) == 0);
	CHECK(server_ban_file_lift("", "s", "b", NOW, &entry) == 0);
	CHECK(contains(path, "lift\tid="));
	CHECK(server_ban_file_list(NOW + 60, NULL, 0) == 5);

	/* many servers writing at once: every line whole, none lost */
	fflush(NULL);
	for (writer = 0; writer < WRITERS; writer++)
	{
		pid_t child = fork();

		if (child == 0)
		{
			int ok = server_ban_file_set(directory);

			for (index = 0; index < BANS_EACH && ok; index++)
			{
				char hwid[40];

				snprintf(hwid, sizeof(hwid), "%08x%08x%016x", writer + 1, index + 1, 0xabcdef);
				ok = server_ban_file_add("192.0.2.200", hwid, "", "racer", "a ban made at the same time as others",
					"writer", NOW, 0, id, sizeof(id));
			}
			_exit(ok ? 0 : 1);
		}
		CHECK(child > 0);
	}
	for (writer = 0; writer < WRITERS; writer++)
	{
		int status = 0;

		CHECK(wait(&status) > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0);
	}
	CHECK(server_ban_file_list(NOW + 60, NULL, 0) == 5 + WRITERS * BANS_EACH);
	{
		FILE *in = fopen(path, "r");
		int racers = 0;

		while (in && fgets(line, sizeof(line), in))
		{
			if (!strstr(line, "players=racer"))
				continue;
			racers++;
			CHECK(!strncmp(line, "ban\tid=", 7) && strchr(line, '\n') && strstr(line, "\treason=a ban made at the same"));
		}
		if (in)
			fclose(in);
		CHECK(racers == WRITERS * BANS_EACH);
	}
	{
		char hwid[40];

		snprintf(hwid, sizeof(hwid), "%08x%08x%016x", WRITERS, BANS_EACH, 0xabcdef);
		CHECK(server_ban_file_match("", hwid, "", NOW, &entry));
	}

	remove(path);
	remove(key);
	rmdir(directory);
	if (failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("ban file: ok\n");
	return 0;
}
