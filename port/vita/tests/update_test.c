/*
UPDATE_TEST.C

The Vita updater's core (update/vita_update_core.c, vita_update_http.c) on a
PC, for tools/test_vita_update.py: a folder stands in for the memory card,
and a local feed (tools/vita_update_feed.py) for the release server.

	update_test CARD boot BUILD [SAVE_FORMAT]
	update_test CARD ok BUILD
	update_test CARD chainfail
	update_test CARD describe
	update_test CARD check|offer|download|decline BUILD stable|beta|nightly API REPOSITORY [manual]
	update_test - list FILE SIGNATURE
	update_test - release FILE stable|beta|nightly
	update_test - name NAME

The update folder is CARD/data/update and the slot folder CARD/app/update;
the installed app's own files are CARD/app's, read by name alone ("installed
<name>" in the audit).
Every path the core hands the port is written to $UPDATE_TEST_AUDIT, and one
outside those two folders ends the run with 99. $UPDATE_TEST_DIE=point[:n] ends the run with 77 at the n-th
time the core reaches that point (a power cut), $UPDATE_TEST_FREE is the
card's free bytes, $UPDATE_TEST_NOW the clock. The saves are CARD/data/saves;
a copy of them is made beside them, and what it writes is in the audit too
("backup <path>").
*/

#include "vita_update_core.h"
#include "vita_update_http.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef TEST_TITLE_ID
#define TEST_TITLE_ID "WRTD00001"
#endif

static char root[512], slot_root[512];

static void audit(const char *call, const char *path)
{
	const char *file = getenv("UPDATE_TEST_AUDIT");
	size_t length = strlen(root), slot_length = strlen(slot_root);

	if (file)
	{
		FILE *out = fopen(file, "a");

		if (out)
		{
			fprintf(out, "%s %s\n", call, path);
			fclose(out);
		}
	}
	if (((strncmp(path, root, length) || (path[length] && path[length] != '/')) &&
		(strncmp(path, slot_root, slot_length) || (path[slot_length] && path[slot_length] != '/'))) || strstr(path, ".."))
	{
		fprintf(stderr, "OUTSIDE THE UPDATE AND SLOT FOLDERS: %s %s\n", call, path);
		_exit(99);
	}
}

/* (a path the saves' copy writes: only ever inside its own new folder) */
static void note_backup(const char *path)
{
	const char *file = getenv("UPDATE_TEST_AUDIT");
	FILE *out = file ? fopen(file, "a") : NULL;

	if (out)
	{
		fprintf(out, "backup %s\n", path);
		fclose(out);
	}
}

static void *port_open(const char *path, int mode)
{
	audit(mode == _vita_update_open_read ? "read" : "write", path);
	return fopen(path, mode == _vita_update_open_read ? "rb" : mode == _vita_update_open_write ? "wb" : "ab");
}

static long port_read(void *file, void *buffer, unsigned long size)
{
	return (long)fread(buffer, 1, size, file);
}

static long port_write(void *file, const void *data, unsigned long size)
{
	return (long)fwrite(data, 1, size, file);
}

static int port_close(void *file)
{
	int good = !fflush(file) && !ferror(file);

	return !fclose(file) && good;
}

static long long port_size(const char *path)
{
	struct stat status;

	audit("size", path);
	return !stat(path, &status) && S_ISREG(status.st_mode) ? (long long)status.st_size : -1;
}

static int port_remove(const char *path)
{
	audit("remove", path);
	return !remove(path);
}

static int port_rename(const char *from, const char *to)
{
	struct stat status;

	audit("rename", from);
	audit("rename-to", to);
	/* (as on the Vita: never onto a file that exists) */
	if (!stat(to, &status))
		return 0;
	return !rename(from, to);
}

static int port_make_folder(const char *path)
{
	audit("folder", path);
	return !mkdir(path, 0777) || errno == EEXIST;
}

static void port_list(const char *folder, void (*each)(void *context, const char *name), void *context)
{
	DIR *directory;
	struct dirent *entry;

	audit("list", folder);
	directory = opendir(folder);
	while (directory && (entry = readdir(directory)) != NULL)
	{
		if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
			each(context, entry->d_name);
	}
	if (directory)
		closedir(directory);
}

static long long port_free_space(void)
{
	return getenv("UPDATE_TEST_FREE") ? atoll(getenv("UPDATE_TEST_FREE")) : 1ll << 30;
}

static long long port_unix_seconds(void)
{
	return getenv("UPDATE_TEST_NOW") ? atoll(getenv("UPDATE_TEST_NOW")) : (long long)time(NULL);
}

static void port_log(const char *line)
{
	fprintf(stderr, "%s\n", line);
}

static void port_test_point(const char *name)
{
	static int reached;
	const char *die = getenv("UPDATE_TEST_DIE");
	size_t length = strlen(name);

	if (die && !strncmp(die, name, length) && (!die[length] || die[length] == ':'))
	{
		if (++reached >= (die[length] ? atoi(die + length + 1) : 1))
		{
			fprintf(stderr, "(the run ends at %s)\n", name);
			_exit(77);
		}
	}
}

/* ---------- the saves' copy: CARD/data/saves into CARD/data/<folder> */

static char data_root[512];

static long long tree_size(const char *folder)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	struct stat status;
	long long size = 0;
	char path[1024];

	while (directory && (entry = readdir(directory)) != NULL)
	{
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
		if (!stat(path, &status))
			size += S_ISDIR(status.st_mode) ? tree_size(path) : (long long)status.st_size;
	}
	if (directory)
		closedir(directory);
	return size;
}

static int file_copy(const char *from, const char *to)
{
	static char one[65536], other[65536];
	FILE *in = fopen(from, "rb"), *out;
	size_t count;
	int good = in != NULL;

	note_backup(to);
	out = good ? fopen(to, "wb") : NULL;
	good = good && out;
	while (good && (count = fread(one, 1, sizeof(one), in)) > 0)
		good = fwrite(one, 1, count, out) == count;
	if (out)
		good = !fclose(out) && good;
	/* (read back and compared) */
	out = good ? fopen(to, "rb") : NULL;
	good = good && out && !fseek(in, 0, SEEK_SET);
	while (good && (count = fread(one, 1, sizeof(one), in)) > 0)
		good = fread(other, 1, count, out) == count && !memcmp(one, other, count);
	good = good && fread(other, 1, 1, out) == 0;
	if (in)
		fclose(in);
	if (out)
		fclose(out);
	return good;
}

/* from's files and folders into to (made here); 0 at the first that fails */
static int tree_copy(const char *from, const char *to)
{
	DIR *directory;
	struct dirent *entry;
	struct stat status;
	char source[1024], target[1024];
	int good = 1;

	note_backup(to);
	if (mkdir(to, 0777))
		return 0;
	directory = opendir(from);
	while (good && directory && (entry = readdir(directory)) != NULL)
	{
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		snprintf(source, sizeof(source), "%s/%s", from, entry->d_name);
		snprintf(target, sizeof(target), "%s/%s", to, entry->d_name);
		good = !stat(source, &status) && (S_ISDIR(status.st_mode) ? tree_copy(source, target) : file_copy(source, target));
	}
	if (directory)
		closedir(directory);
	return good && directory;
}

static void tree_remove(const char *folder)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	struct stat status;
	char path[1024];

	while (directory && (entry = readdir(directory)) != NULL)
	{
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
		note_backup(path);
		if (!lstat(path, &status) && S_ISDIR(status.st_mode))
			tree_remove(path);
		else
			remove(path);
	}
	if (directory)
		closedir(directory);
	rmdir(folder);
}

static int port_saves_backup(const char *folder, char *why, int why_size)
{
	char saves[600], backup[600];
	struct stat status;
	long long needed;

	snprintf(saves, sizeof(saves), "%s/saves", data_root);
	snprintf(backup, sizeof(backup), "%s/%s", data_root, folder);
	if (strncmp(folder, "saves-backup-", 13) || strchr(folder, '/'))
		return 0;
	if (!stat(backup, &status))
		return 2;
	needed = tree_size(saves) + (4 << 20);
	if (port_free_space() < needed)
	{
		snprintf(why, (size_t)why_size, "The memory card is full: a copy of your saves needs %lld MB free, and there are %lld.",
			(needed + 1048575) >> 20, port_free_space() >> 20);
		return 0;
	}
	if (!tree_copy(saves, backup))
	{
		tree_remove(backup);
		snprintf(why, (size_t)why_size, "Your saves could not be copied.");
		return 0;
	}
	return 1;
}

/* ---------- sockets */

static void *socket_connect(const char *host, int port, unsigned long timeout_ms)
{
	struct sockaddr_in address;
	int handle = socket(AF_INET, SOCK_STREAM, 0);

	(void)timeout_ms;
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons((unsigned short)port);
	if (handle < 0 || inet_pton(AF_INET, host, &address.sin_addr) != 1 ||
		connect(handle, (struct sockaddr *)&address, sizeof(address)))
	{
		if (handle >= 0)
			close(handle);
		return NULL;
	}
	return (void *)(long)(handle + 1);
}

static int socket_send(void *socket, const void *data, int size)
{
	return send((int)(long)socket - 1, data, (size_t)size, MSG_NOSIGNAL) == size;
}

static int socket_receive(void *socket, void *buffer, int size, unsigned long timeout_ms)
{
	struct pollfd wait = { (int)(long)socket - 1, POLLIN, 0 };
	int count;

	if (poll(&wait, 1, (int)timeout_ms) <= 0)
		return -1;
	count = (int)recv(wait.fd, buffer, (size_t)size, 0);
	return count < 0 ? -1 : count;
}

static void socket_close(void *socket)
{
	close((int)(long)socket - 1);
}

static const struct vita_update_sockets sockets = { socket_connect, socket_send, socket_receive, socket_close,
	"Warthog-Vita-Test" };

static int port_fetch(const struct vita_update_request *request, struct vita_update_reply *reply)
{
	return vita_update_http_fetch(&sockets, request, reply);
}

/* ---------- the installed app's files: CARD/app/<name>, read alone */

static int installed_path(const char *name, char *path, size_t size)
{
	const char *file = getenv("UPDATE_TEST_AUDIT");
	FILE *out = file ? fopen(file, "a") : NULL;

	if (out)
	{
		fprintf(out, "installed %s\n", name);
		fclose(out);
	}
	if (!vita_update_name_valid(name))
	{
		fprintf(stderr, "NOT A NAME OF THE INSTALLED APP'S: %s\n", name);
		_exit(99);
	}
	return snprintf(path, size, "%.*s/%s", (int)(strlen(slot_root) - strlen("/update")), slot_root, name) < (int)size;
}

static long long port_installed_size(const char *name)
{
	char path[600];
	struct stat status;

	return installed_path(name, path, sizeof(path)) && !stat(path, &status) && S_ISREG(status.st_mode) ?
		(long long)status.st_size : -1;
}

static void *port_installed_open(const char *name)
{
	char path[600];

	return installed_path(name, path, sizeof(path)) ? fopen(path, "rb") : NULL;
}

static const struct vita_update_port port =
{
	root, slot_root, port_open, port_read, port_write, port_close, port_size, port_remove, port_rename, port_make_folder,
	port_list, port_free_space, port_unix_seconds, port_fetch, port_log, port_saves_backup, port_test_point,
	port_installed_size, port_installed_open,
};

static int progress(void *context, unsigned long long done, unsigned long long total)
{
	unsigned long long *last = context;

	if (done - *last >= 1024 * 1024 || done == total)
	{
		fprintf(stderr, "progress %llu of %llu\n", done, total);
		*last = done;
	}
	return 1;
}

static int channel_of(const char *name)
{
	return !strcmp(name, "nightly") ? _vita_update_channel_nightly : !strcmp(name, "beta") ? _vita_update_channel_beta :
		_vita_update_channel_stable;
}

static char *file_whole(const char *path, unsigned long *size)
{
	FILE *file = fopen(path, "rb");
	char *data = malloc(1 << 20);

	*size = file ? (unsigned long)fread(data, 1, (1 << 20) - 1, file) : 0;
	data[*size] = 0;
	if (file)
		fclose(file);
	return data;
}

int main(int argc, char **argv)
{
	struct vita_update_settings settings;
	struct vita_update_result result;
	const char *command = argc > 2 ? argv[2] : "";

	if (argc < 3)
		return 2;
	snprintf(root, sizeof(root), "%s/data/update", argv[1]);
	snprintf(slot_root, sizeof(slot_root), "%s/app/update", argv[1]);
	snprintf(data_root, sizeof(data_root), "%s/data", argv[1]);
	memset(&result, 0, sizeof(result));
	if (!strcmp(command, "name") && argc > 3)
	{
		printf("%s\n", vita_update_name_valid(argv[3]) ? "valid" : "refused");
		return 0;
	}
	if (!strcmp(command, "list") && argc > 4)
	{
		struct vita_update_list list;
		unsigned long size, signature_size;
		char *text = file_whole(argv[3], &size), *signature = file_whole(argv[4], &signature_size);
		char error[200] = "";
		int is_signed = vita_update_list_signed(text, size, signature, signature_size, error, sizeof(error));
		int parsed;

		printf("signed %d %s\n", is_signed, error);
		parsed = vita_update_list_parse(text, size, &list, error, sizeof(error));
		printf("parsed %d %s\n", parsed, error);
		if (parsed)
			printf("build %lu version %s tag %s files %d\n", list.build, list.version, list.tag, list.file_count);
		return 0;
	}
	if (!strcmp(command, "release") && argc > 4)
	{
		struct vita_update_release release;
		unsigned long size;
		char *text = file_whole(argv[3], &size);
		int found = vita_update_feed_release(text, size, channel_of(argv[4]), &release);

		printf("found %d tag %s list_id %s prerelease %d channel %d build %lu\n", found, release.tag, release.list_id,
			release.prerelease, release.channel, release.build);
		return 0;
	}
	if (!strcmp(command, "describe"))
	{
		char text[400];

		vita_update_describe(&port, text, sizeof(text));
		printf("%s\n", text);
		return 0;
	}
	if (!strcmp(command, "chainfail"))
	{
		vita_update_chain_failed(&port);
		return 0;
	}
	if (argc < 4)
		return 2;
	if (!strcmp(command, "boot"))
	{
		struct vita_update_boot boot;

		vita_update_boot(&port, strtoul(argv[3], NULL, 10), argc > 4 ? atoi(argv[4]) : 1, &boot);
		printf("%s path %s from_slot %d rolled_back %d rolled_back_build %lu first_start %d backup_made %d backup_failed %d "
			"backup %s why %s\n",
			boot.action == _vita_update_boot_chain ? "chain" : "continue", boot.path[0] ? boot.path : "-",
			boot.from_slot, boot.rolled_back, boot.rolled_back_build, boot.first_start, boot.backup_made, boot.backup_failed,
			boot.backup[0] ? boot.backup : "-", boot.backup_why[0] ? boot.backup_why : "-");
		return 0;
	}
	if (!strcmp(command, "ok"))
	{
		printf("trial_end %d\n", vita_update_boot_ok(&port, strtoul(argv[3], NULL, 10)));
		return 0;
	}
	if (argc < 7)
		return 2;
	memset(&settings, 0, sizeof(settings));
	settings.build = strtoul(argv[3], NULL, 10);
	settings.channel = channel_of(argv[4]);
	settings.api = argv[5];
	settings.repository = argv[6];
	settings.title_id = TEST_TITLE_ID;
#ifdef VITA_UPDATE_TEST
	settings.plain_http = 1;
#endif
	if (!strcmp(command, "check"))
		vita_update_check(&port, &settings, argc > 7 && !strcmp(argv[7], "manual"), &result);
	else if (!strcmp(command, "offer"))
		vita_update_offer(&port, &settings, argc > 7 && !strcmp(argv[7], "manual"), &result);
	else if (!strcmp(command, "decline"))
		vita_update_decline(&port, &settings);
	else if (!strcmp(command, "download"))
	{
		unsigned long long last = 0;

		vita_update_download(&port, &settings, progress, &last, &result);
	}
	else
		return 2;
	printf("%s build %lu version %s requests %d reused %d wait_until %lld line %s\n",
		vita_update_result_name(result.result), result.build, result.version[0] ? result.version : "-", result.requests,
		result.reused, result.wait_until, result.line);
	return 0;
}
