/*
SERVER_BAN_FILE.C

The bans file several servers share (port/linux/host/server_ban_file.h). A
line a ban, or a lift, its fields apart by tabs:

  ban	id=<16 hex>	when=<unix>	time=<UTC>	server=<name>	ip=b2:<hex>	hwid=<hex>	players=...	reason=...	[until=<unix>]	[account=...	device=...]
  lift	id=<16 hex>	when=<unix>	server=<name>	by=...

A line without an id (one written by hand) has one made of its text, so it
can be lifted too. Every value a player could put in is kept to printable
ASCII without tabs.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../port/linux/host/server_ban_file.h"

#include "monocypher.h"

/* (the files, on Linux and Windows) */
#include "../../port/linux/host/server_host.h"

#ifndef _WIN32
#include <sys/file.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------- constants */

#define FOLDER_FILE "shared_bans.txt"

enum
{
	KEY_BYTES = 32,
	HASH_BYTES = 16,
	ID_BYTES = 8,
	LINE_SIZE = 2048,
	/* the file read whole, at most */
	MAXIMUM_FILE_SIZE = 8 * 1024 * 1024,
	/* the lifts it holds, at most */
	MAXIMUM_LIFTS = 4096,
	PATH_SIZE = 1024,
};

/* ---------- globals */

static struct
{
	char path[PATH_SIZE];
	char key_path[PATH_SIZE + 8];
	int key_read;
	uint8_t key[KEY_BYTES];
} file;

/* ---------- private code */

/* the file's lock, while fd is open: shared to read, exclusive to write */
static int lock(int fd, int exclusive)
{
#ifdef _WIN32
	OVERLAPPED overlapped;
	HANDLE handle = (HANDLE)_get_osfhandle(fd);

	memset(&overlapped, 0, sizeof(overlapped));
	return handle != INVALID_HANDLE_VALUE &&
		LockFileEx(handle, exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0, 0, MAXDWORD, MAXDWORD, &overlapped) ? 1 : 0;
#else
	while (flock(fd, exclusive ? LOCK_EX : LOCK_SH) != 0)
	{
		if (errno != EINTR)
			return 0;
	}
	return 1;
#endif
}

static void unlock(int fd)
{
#ifdef _WIN32
	OVERLAPPED overlapped;
	HANDLE handle = (HANDLE)_get_osfhandle(fd);

	memset(&overlapped, 0, sizeof(overlapped));
	if (handle != INVALID_HANDLE_VALUE)
		UnlockFileEx(handle, 0, MAXDWORD, MAXDWORD, &overlapped);
#else
	flock(fd, LOCK_UN);
#endif
}

static void hex(const uint8_t *bytes, int count, char *text)
{
	static const char digits[] = "0123456789abcdef";
	int index;

	for (index = 0; index < count; index++)
	{
		text[2 * index] = digits[bytes[index] >> 4];
		text[2 * index + 1] = digits[bytes[index] & 15];
	}
	text[2 * count] = 0;
}

/* text kept to printable ASCII without tabs ("?" for the rest) */
static void kept(char *out, size_t size, const char *text)
{
	size_t length = 0;

	if (!size)
		return;
	for (; text && *text && length + 1 < size; text++)
		out[length++] = (unsigned char)*text >= 32 && (unsigned char)*text < 127 ? *text : '?';
	out[length] = 0;
}

/* a field of a line ("name=" at its start or after a tab), up to the next
tab or its end, as it is written: 1, else 0 */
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
	return 1;
}

static int has_field(const char *line, const char *name)
{
	char text[4];

	return field(line, name, text, sizeof(text));
}

/* the key (key_path: read, else made under the file's lock): 1, else 0 */
static int read_key(void)
{
	int fd, done = 0, attempt;

	if (file.key_read)
		return 1;
	if (!file.path[0])
		return 0;
	for (attempt = 0; attempt < 2 && !done; attempt++)
	{
		fd = open(file.key_path, O_RDONLY | O_CLOEXEC);
		if (fd >= 0)
		{
			done = (int)read(fd, file.key, KEY_BYTES) == KEY_BYTES;
			close(fd);
		}
		if (done || attempt)
			break;
		/* (made once, by whichever server comes first: under the bans file's
		lock, so a second one waits and reads it) */
		{
			int bans = open(file.path, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0600);

			if (bans < 0)
				return 0;
			if (lock(bans, 1))
			{
				fd = open(file.key_path, O_RDONLY | O_CLOEXEC);
				if (fd >= 0)
				{
					done = (int)read(fd, file.key, KEY_BYTES) == KEY_BYTES;
					close(fd);
				}
				else if (host_random_bytes(file.key, KEY_BYTES))
				{
					fd = open(file.key_path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
					if (fd >= 0)
					{
						host_restrict_file(fd, 0600);
						done = (int)write(fd, file.key, KEY_BYTES) == KEY_BYTES && fsync(fd) == 0;
						close(fd);
						if (!done)
							remove(file.key_path);
					}
				}
				unlock(bans);
			}
			close(bans);
		}
	}
	file.key_read = done;
	return done;
}

int server_ban_file_address_hash(const char *address, char *text, int size)
{
	uint8_t hash[HASH_BYTES];
	char digits[2 * HASH_BYTES + 1];

	if (size <= 0)
		return 0;
	text[0] = 0;
	if (!address || !address[0] || !read_key())
		return 0;
	crypto_blake2b_keyed(hash, sizeof(hash), file.key, sizeof(file.key), (const uint8_t *)address, strlen(address));
	hex(hash, HASH_BYTES, digits);
	snprintf(text, (size_t)size, "b2:%s", digits);
	return 1;
}

/* the whole file, under its shared lock (NUL-terminated; free it), or NULL */
static char *read_all(void)
{
	char *contents;
	size_t used = 0, room;
	struct stat information;
	int fd;

	if (!file.path[0])
		return NULL;
	fd = open(file.path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return NULL;
	if (!lock(fd, 0))
	{
		close(fd);
		return NULL;
	}
	/* (its size under the lock: no line is half written) */
	room = fstat(fd, &information) == 0 && information.st_size > 0 ? (size_t)information.st_size : 0;
	if (room > MAXIMUM_FILE_SIZE)
		room = MAXIMUM_FILE_SIZE;
	contents = malloc(room + 1);
	if (!contents)
	{
		unlock(fd);
		close(fd);
		return NULL;
	}
	while (used < room)
	{
		ssize_t count = read(fd, contents + used, room - used);

		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			break;
		used += (size_t)count;
	}
	unlock(fd);
	close(fd);
	contents[used] = 0;
	return contents;
}

/* a line (one, without its end) as a ban: 1 and the entry, else 0 (a
comment, a lift, or a line with nothing to ban by) */
static int parse_ban(const char *line, struct server_ban_file_entry *entry)
{
	char text[64];

	memset(entry, 0, sizeof(*entry));
	if (line[0] == '#' || !strncmp(line, "lift\t", 5))
		return 0;
	if (!has_field(line, "ip=") && !has_field(line, "hwid=") && !has_field(line, "account=") &&
		!has_field(line, "device=") && !has_field(line, "name="))
	{
		return 0;
	}
	if (!field(line, "id=", entry->id, sizeof(entry->id)) || strlen(entry->id) != 2 * ID_BYTES)
	{
		uint8_t hash[ID_BYTES];

		/* (a line written by hand: an id of its text) */
		crypto_blake2b(hash, sizeof(hash), (const uint8_t *)line, strlen(line));
		hex(hash, ID_BYTES, entry->id);
	}
	if (field(line, "when=", text, sizeof(text)))
		entry->when = strtoll(text, NULL, 10);
	if (field(line, "until=", text, sizeof(text)))
		entry->until = strtoll(text, NULL, 10);
	field(line, "server=", entry->server, sizeof(entry->server));
	if (field(line, "hwid=", entry->hwid, sizeof(entry->hwid)) && !strcmp(entry->hwid, "none"))
		entry->hwid[0] = 0;
	if (field(line, "ip=", text, sizeof(text)) && text[0] && strcmp(text, "none"))
		entry->has_address = 1;
	field(line, "players=", entry->players, sizeof(entry->players));
	field(line, "reason=", entry->reason, sizeof(entry->reason));
	field(line, "name=", entry->name, sizeof(entry->name));
	field(line, "account=", entry->accounts, sizeof(entry->accounts));
	if (field(line, "device=", entry->device, sizeof(entry->device)) && !strcmp(entry->device, "none"))
		entry->device[0] = 0;
	kept(entry->players, sizeof(entry->players), entry->players);
	kept(entry->reason, sizeof(entry->reason), entry->reason);
	kept(entry->server, sizeof(entry->server), entry->server);
	return 1;
}

/* the ids lifted, of the file's lines */
struct lifts
{
	int count;
	char ids[MAXIMUM_LIFTS][SERVER_BAN_FILE_ID_SIZE];
};

static void read_lifts(char *contents, struct lifts *lifts)
{
	char *line = contents;

	lifts->count = 0;
	while (line && *line)
	{
		char *end = strchr(line, '\n');

		if (end)
			*end = 0;
		if (!strncmp(line, "lift\t", 5) && lifts->count < MAXIMUM_LIFTS &&
			field(line, "id=", lifts->ids[lifts->count], SERVER_BAN_FILE_ID_SIZE))
		{
			lifts->count++;
		}
		if (end)
			*end = '\n';
		line = end ? end + 1 : NULL;
	}
}

static int lifted(const struct lifts *lifts, const char *id)
{
	int index;

	for (index = 0; index < lifts->count; index++)
	{
		if (!strcmp(lifts->ids[index], id))
			return 1;
	}
	return 0;
}

/* each ban in force at now, in the file's order: visit's answer (nonzero:
stop) */
typedef int (*visit_ban)(void *context, const char *line, const struct server_ban_file_entry *entry);

static int each_ban(long long now, visit_ban visit, void *context)
{
	static struct lifts lifts;
	char *contents = read_all();
	char *line;
	int stopped = 0;

	if (!contents)
		return 0;
	read_lifts(contents, &lifts);
	for (line = contents; line && *line && !stopped; )
	{
		char *end = strchr(line, '\n');
		struct server_ban_file_entry entry;

		if (end)
			*end = 0;
		/* (a line written by hand on Windows: its \r) */
		if (end && end > line && end[-1] == '\r')
			end[-1] = 0;
		if (parse_ban(line, &entry) && !lifted(&lifts, entry.id) && (!entry.until || now < entry.until))
			stopped = visit(context, line, &entry);
		line = end ? end + 1 : NULL;
	}
	free(contents);
	return stopped;
}

/* whether an id is one of a comma list's */
static int listed(const char *list, const char *id)
{
	size_t length = strlen(id);
	const char *cursor = list;

	while (length && cursor && *cursor)
	{
		if (!strncasecmp(cursor, id, length) && (cursor[length] == ',' || cursor[length] == 0))
			return 1;
		cursor = strchr(cursor, ',');
		if (cursor)
			cursor++;
	}
	return 0;
}

struct match
{
	const char *address;
	char hashed[48];
	const char *hardware_id;
	char accounts[SERVER_BAN_FILE_ACCOUNTS_SIZE];
	char device[SERVER_BAN_FILE_HWID_SIZE];
	struct server_ban_file_entry *found;
};

static int match_ban(void *context, const char *line, const struct server_ban_file_entry *entry)
{
	struct match *match = context;
	char ip[64];
	int banned = 0;

	if (match->hardware_id[0] && entry->hwid[0] && !strcasecmp(entry->hwid, match->hardware_id))
		banned = 1;
	if (!banned && match->address[0] && field(line, "ip=", ip, sizeof(ip)) &&
		(!strcmp(ip, match->address) || (match->hashed[0] && !strcmp(ip, match->hashed))))
	{
		banned = 1;
	}
	if (!banned && match->device[0] && entry->device[0] && !strcasecmp(entry->device, match->device))
		banned = 1;
	if (!banned && match->accounts[0] && entry->accounts[0])
	{
		const char *cursor = match->accounts;

		while (cursor && *cursor && !banned)
		{
			char one[40];
			size_t length = strcspn(cursor, ",");

			if (length < sizeof(one))
			{
				memcpy(one, cursor, length);
				one[length] = 0;
				banned = listed(entry->accounts, one);
			}
			cursor = strchr(cursor, ',');
			if (cursor)
				cursor++;
		}
	}
	if (banned && match->found)
		*match->found = *entry;
	return banned;
}

struct list
{
	struct server_ban_file_entry *entries;
	int most;
	int count;
};

static int list_ban(void *context, const char *line, const struct server_ban_file_entry *entry)
{
	struct list *list = context;

	(void)line;
	if (list->entries && list->count < list->most)
		list->entries[list->count] = *entry;
	list->count++;
	return 0;
}

struct find
{
	const char *prefix;
	int count;
	struct server_ban_file_entry entry;
};

static int find_ban(void *context, const char *line, const struct server_ban_file_entry *entry)
{
	struct find *find = context;

	(void)line;
	if (!strncasecmp(entry->id, find->prefix, strlen(find->prefix)))
	{
		if (!find->count)
			find->entry = *entry;
		find->count++;
	}
	return 0;
}

/* a line added whole, under the file's exclusive lock (after a line end,
if a line written by hand has none): 1, else 0 */
static int append(const char *line, size_t length)
{
	int fd = open(file.path, O_RDWR | O_APPEND | O_CREAT | O_CLOEXEC, 0600);
	int done = 0;

	if (fd < 0)
		return 0;
	host_restrict_file(fd, 0600);
	if (lock(fd, 1))
	{
		char last = '\n';
		off_t end = lseek(fd, 0, SEEK_END);

		if (end > 0 && lseek(fd, end - 1, SEEK_SET) == end - 1 && read(fd, &last, 1) != 1)
			last = '\n';
		done = (last == '\n' || write(fd, "\n", 1) == 1) && (size_t)write(fd, line, length) == length && fsync(fd) == 0;
		unlock(fd);
	}
	close(fd);
	return done;
}

/* ---------- public code */

int server_ban_file_set(const char *path)
{
	struct stat information;

	memset(&file, 0, sizeof(file));
	if (!path || !path[0])
		return 0;
	/* (a folder: its shared_bans.txt) */
	if (stat(path, &information) == 0 && (information.st_mode & S_IFMT) == S_IFDIR)
	{
		size_t length = strlen(path);

		snprintf(file.path, sizeof(file.path), "%s%s%s", path, length && (path[length - 1] == '/' ||
			path[length - 1] == '\\') ? "" : "/", FOLDER_FILE);
	}
	else
		snprintf(file.path, sizeof(file.path), "%s", path);
	snprintf(file.key_path, sizeof(file.key_path), "%s.key", file.path);
	if (!read_key())
	{
		memset(&file, 0, sizeof(file));
		return 0;
	}
	return 1;
}

int server_ban_file_on(void)
{
	return file.path[0] != 0;
}

const char *server_ban_file_path(void)
{
	return file.path;
}

int server_ban_file_match(const char *address, const char *hardware_id, const char *identity, long long now,
	struct server_ban_file_entry *entry)
{
	struct match match;

	if (!file.path[0])
		return 0;
	memset(&match, 0, sizeof(match));
	match.address = address && strcmp(address, "unknown") ? address : "";
	match.hardware_id = hardware_id ? hardware_id : "";
	if (match.address[0])
		server_ban_file_address_hash(match.address, match.hashed, sizeof(match.hashed));
	if (identity)
	{
		field(identity, "account=", match.accounts, sizeof(match.accounts));
		field(identity, "device=", match.device, sizeof(match.device));
	}
	if (!match.address[0] && !match.hardware_id[0] && !match.accounts[0] && !match.device[0])
		return 0;
	match.found = entry;
	return each_ban(now, match_ban, &match);
}

int server_ban_file_add(const char *address, const char *hardware_id, const char *identity, const char *players,
	const char *reason, const char *server, long long now, long long until, char *id, int id_size)
{
	char line[LINE_SIZE], when[32] = "", hashed[48] = "", kept_hwid[SERVER_BAN_FILE_HWID_SIZE];
	char kept_players[SERVER_BAN_FILE_PLAYERS_SIZE], kept_reason[SERVER_BAN_FILE_REASON_SIZE];
	char kept_server[SERVER_BAN_FILE_SERVER_SIZE], kept_identity[256] = "", ban_id[SERVER_BAN_FILE_ID_SIZE];
	uint8_t random_id[ID_BYTES];
	time_t seconds = (time_t)now;
	struct tm parts;
	int length;

	if (id_size > 0)
		id[0] = 0;
	if (!file.path[0])
		return 0;
	if (address && address[0] && strcmp(address, "unknown") && !server_ban_file_address_hash(address, hashed,
		sizeof(hashed)))
	{
		return 0;
	}
	kept(kept_hwid, sizeof(kept_hwid), hardware_id);
	/* (the identity as delta_peer_game_machine_identity_text writes it:
	its tab kept) */
	if (identity)
	{
		char accounts[SERVER_BAN_FILE_ACCOUNTS_SIZE], device[SERVER_BAN_FILE_HWID_SIZE];

		field(identity, "account=", accounts, sizeof(accounts));
		field(identity, "device=", device, sizeof(device));
		kept(accounts, sizeof(accounts), accounts);
		kept(device, sizeof(device), device);
		if (accounts[0])
			snprintf(kept_identity, sizeof(kept_identity), "\taccount=%s%s%s", accounts, device[0] ? "\tdevice=" : "",
				device);
	}
	if (!hashed[0] && !kept_hwid[0] && !kept_identity[0])
		return 0;
	kept(kept_players, sizeof(kept_players), players && players[0] ? players : "-");
	kept(kept_reason, sizeof(kept_reason), reason);
	kept(kept_server, sizeof(kept_server), server && server[0] ? server : "-");
	if (!host_random_bytes(random_id, sizeof(random_id)))
		return 0;
	hex(random_id, ID_BYTES, ban_id);
	if (gmtime_r(&seconds, &parts))
		strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S UTC", &parts);
	length = snprintf(line, sizeof(line), "ban\tid=%s\twhen=%lld\ttime=%s\tserver=%s\tip=%s\thwid=%s\tplayers=%s\t"
		"reason=%s", ban_id, now, when, kept_server, hashed[0] ? hashed : "none", kept_hwid[0] ? kept_hwid : "none",
		kept_players, kept_reason);
	if (until > 0 && length > 0 && length < (int)sizeof(line))
		length += snprintf(line + length, sizeof(line) - (size_t)length, "\tuntil=%lld", until);
	if (length > 0 && length < (int)sizeof(line))
		length += snprintf(line + length, sizeof(line) - (size_t)length, "%s\n", kept_identity);
	if (length <= 0 || length >= (int)sizeof(line) || !append(line, (size_t)length))
		return 0;
	if (id_size > 0)
		snprintf(id, (size_t)id_size, "%s", ban_id);
	return 1;
}

int server_ban_file_lift(const char *id_prefix, const char *server, const char *by, long long now,
	struct server_ban_file_entry *lifted_entry)
{
	struct find find;
	char line[LINE_SIZE], kept_server[SERVER_BAN_FILE_SERVER_SIZE], kept_by[96];
	int length;

	if (!file.path[0] || !id_prefix || strlen(id_prefix) < 4 || strlen(id_prefix) > 2 * ID_BYTES ||
		strspn(id_prefix, "0123456789abcdefABCDEF") != strlen(id_prefix))
	{
		return 0;
	}
	memset(&find, 0, sizeof(find));
	find.prefix = id_prefix;
	each_ban(now, find_ban, &find);
	if (find.count != 1)
		return find.count ? -1 : 0;
	kept(kept_server, sizeof(kept_server), server && server[0] ? server : "-");
	kept(kept_by, sizeof(kept_by), by && by[0] ? by : "-");
	length = snprintf(line, sizeof(line), "lift\tid=%s\twhen=%lld\tserver=%s\tby=%s\n", find.entry.id, now, kept_server,
		kept_by);
	if (length <= 0 || length >= (int)sizeof(line) || !append(line, (size_t)length))
		return -2;
	if (lifted_entry)
		*lifted_entry = find.entry;
	return 1;
}

int server_ban_file_list(long long now, struct server_ban_file_entry *entries, int most)
{
	struct list list;

	list.entries = entries;
	list.most = most;
	list.count = 0;
	each_ban(now, list_ban, &list);
	return list.count;
}
