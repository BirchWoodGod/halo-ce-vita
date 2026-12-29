/*
VITA_UPDATE.C

The Vita's side of the app's self-updater (update/vita_update_core.h has how
it works): the update folder on the card, the network, the step at the app's
start that hands over to an updated program, the question before the game
starts, and what the game's menus ask (the game's port/linux/src/update.h:
Settings > Network Setup > Updates).

- vita_update_boot_step, first thing in main: the journal read, and when a
  slot holds a newer version than this program, that slot's eboot.bin started
  in this one's place (sceAppMgrLoadExec).
- vita_update_before_game, from the first start's hooks (vita_setup.c): says
  when a version was put back, and asks about an update a check found
  earlier, on the setup screens. Yes downloads it there and restarts into it.
- vita_update_frames, from the renderer once the game has drawn for a while:
  a version on trial is kept, and the one check of this launch starts on a
  thread of its own (update.auto).
- updater_check_now, updater_install_begin and the rest: the menus' rows.

Everything it writes is in VITA_DATA_DIRECTORY/update (the journal, the
feed's notes, the offer) and ux0:app/<title ID>/update (the two slots: the
system starts a program only from the app's own folder): the port's file
functions refuse any other path. It never opens the maps, the made levels
or the saves, and never writes the installed app's own files. One step
reads the saves: before a version that changes their format starts, they
are copied whole to a new folder beside them (saves_backup below:
VITA_DATA_DIRECTORY/saves-backup-<day>-b<build>), which is all that step
writes.

A test build (configure.py --vita-update-test) also takes http:// addresses
and env.txt's HALO_UPDATE_TEST_DIE=<step>[:n] (the app ends there, as a
power cut would), HALO_UPDATE_TEST_NO_OK=1 (never says it started well),
HALO_UPDATE_TEST_ANSWER=yes|no|never|later (the question's answer, later
for no question at all; and no notice waits for a button),
HALO_UPDATE_TEST_INSTALL=1 (an update found by the check is downloaded at
once, as INSTALL UPDATE would) and HALO_UPDATE_TEST_MANUAL=1 (the launch's
check is one asked for by hand).
*/

#include <psp2/appmgr.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "posix.h"
#include "update.h"
#include "update_signature.h"
#include "vita_host.h"
#include "vita_update.h"
#include "vita_update_core.h"
#include "vita_update_http.h"
#include "vita_version.h"

#ifndef VITA_DATA_DIRECTORY
#define VITA_DATA_DIRECTORY "ux0:data/warthog-vita"
#endif
#ifndef VITA_TITLE_ID
#define VITA_TITLE_ID "WRTV00001"
#endif
#ifndef VITA_BUILD_NUMBER
#define VITA_BUILD_NUMBER 1
#endif
/* the format of the saves this build writes (configure.py
--vita-save-format): raised when a version changes it, and named in that
version's list of files, so the saves are copied before it starts */
#ifndef VITA_SAVE_FORMAT
#define VITA_SAVE_FORMAT 1
#endif

#define UPDATE_ROOT VITA_DATA_DIRECTORY "/update"
/* the slots: in the app's folder, which this program sees as app0: and the
system starts programs from */
#define APP_FOLDER "ux0:app/" VITA_TITLE_ID "/"
#define SLOT_ROOT APP_FOLDER "update"
/* the checking and downloading thread's stack: the HTTPS session's arena is
on it (console_https.h) */
#define UPDATE_THREAD_STACK (192 * 1024)
#define UPDATE_THREAD_PRIORITY 0x10000100
/* the room kept free beyond a copy of the saves */
#define SPACE_MARGIN (4ll * 1024 * 1024)

const char *config_string(const char *name);
int config_boolean(const char *name);
int config_write_boolean(const char *name, int value);

/* the setup screens (vita_setup.c) */
void *console_setup_screen_open(void);
void console_setup_screen_progress(void *screen, float fraction, const char *title, const char *line);
void console_setup_screen_close(void *screen);
void console_setup_notice(const char *first, const char *second);
int console_setup_update_question(const char *latest, const char *current);

static struct
{
	/* what vita_update_boot_step found */
	struct vita_update_boot boot;
	int boot_done;
	/* the settings a check or a download runs with (copied on the game's
	thread before its thread starts) */
	struct vita_update_settings settings;
	char api[160], repository[96], downloads[200];
	/* a thread is checking or downloading */
	volatile int busy;
	/* what the menus are told (UPDATER_*, UPDATER_INSTALL_*) */
	volatile int check_state, install_state;
	int checked;
	int manual;
	char latest[VITA_UPDATE_VERSION_SIZE];
	char line[200];
	unsigned long long done, total;
	int frames_done;
} update;

static pthread_mutex_t update_lock = PTHREAD_MUTEX_INITIALIZER;

/* (the start's step runs before the log is opened: its lines are kept
until vita_update_boot_log) */
static char boot_lines[1536];
static int boot_logging;

static void log_text(const char *line)
{
	if (boot_logging)
	{
		size_t length = strlen(boot_lines);

		snprintf(boot_lines + length, sizeof(boot_lines) - length, "%s\n", line);
	}
	else
		vita_host_log(line);
}

void vita_update_boot_log(void)
{
	char *line = boot_lines, *end;

	boot_logging = 0;
	while ((end = strchr(line, '\n')) != NULL)
	{
		*end = 0;
		vita_host_log(line);
		line = end + 1;
	}
	boot_lines[0] = 0;
}

/* the start's lines so far into the update folder's boot.log: the program
handed over to opens the log anew, and this one must not open it first */
static void boot_lines_keep(void)
{
	SceUID file = sceIoOpen(UPDATE_ROOT "/boot.log", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);

	if (file >= 0)
	{
		sceIoWrite(file, boot_lines, strlen(boot_lines));
		sceIoClose(file);
	}
}

static const char *test_setting(const char *name)
{
#ifdef VITA_UPDATE_TEST
	/* (the start's step runs before env.txt is read: its line is read here) */
	static char values[8][64];
	static int next;
	const char *value = getenv(name);
	size_t length = strlen(name);
	char line[256];
	FILE *file;

	if (value)
		return *value ? value : NULL;
	file = fopen(VITA_DATA_DIRECTORY "/env.txt", "r");
	while (file && fgets(line, sizeof(line), file))
	{
		if (!strncmp(line, name, length) && line[length] == '=')
		{
			char *kept = values[next++ & 7];

			snprintf(kept, sizeof(values[0]), "%s", line + length + 1);
			kept[strcspn(kept, "\r\n")] = 0;
			fclose(file);
			return *kept ? kept : NULL;
		}
	}
	if (file)
		fclose(file);
	return NULL;
#else
	(void)name;
	return NULL;
#endif
}

/* ---------- the card: the update folder, the slot folder and nothing else */

static int inside(const char *path)
{
	static const char root[] = UPDATE_ROOT, slot_root[] = SLOT_ROOT;

	if (!strstr(path, "..") &&
		((!strncmp(path, root, sizeof(root) - 1) && (!path[sizeof(root) - 1] || path[sizeof(root) - 1] == '/')) ||
		(!strncmp(path, slot_root, sizeof(slot_root) - 1) &&
		(!path[sizeof(slot_root) - 1] || path[sizeof(slot_root) - 1] == '/'))))
	{
		return 1;
	}
	log_text("update: a path outside the update folders was refused");
	return 0;
}

/* a path in the app's folder as this program reads and starts it: app0: */
static void app_path(const char *path, char *out, int size)
{
	if (!strncmp(path, APP_FOLDER, sizeof(APP_FOLDER) - 1))
		snprintf(out, (size_t)size, "app0:%s", path + sizeof(APP_FOLDER) - 1);
	else
		snprintf(out, (size_t)size, "%s", path);
}

static void *port_open(const char *path, int mode)
{
	SceUID file;

	if (!inside(path))
		return NULL;
	file = sceIoOpen(path, mode == _vita_update_open_read ? SCE_O_RDONLY :
		mode == _vita_update_open_write ? SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC :
		SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
	return file < 0 ? NULL : (void *)(file + 1);
}

static long port_read(void *file, void *buffer, unsigned long size)
{
	int count = sceIoRead((SceUID)file - 1, buffer, size);

	return count < 0 ? -1 : count;
}

static long port_write(void *file, const void *data, unsigned long size)
{
	int count = sceIoWrite((SceUID)file - 1, data, size);

	return count < 0 ? -1 : count;
}

static int port_close(void *file)
{
	/* (the bytes on the card before the journal says they are) */
	sceIoSyncByFd((SceUID)file - 1, 0);
	return sceIoClose((SceUID)file - 1) >= 0;
}

static long long port_size(const char *path)
{
	SceIoStat status;

	if (!inside(path) || sceIoGetstat(path, &status) < 0 || SCE_S_ISDIR(status.st_mode))
		return -1;
	return (long long)status.st_size;
}

static int port_remove(const char *path)
{
	return inside(path) && sceIoRemove(path) >= 0;
}

static int port_rename(const char *from, const char *to)
{
	SceIoStat status;

	if (!inside(from) || !inside(to) || sceIoGetstat(to, &status) >= 0)
		return 0;
	return sceIoRename(from, to) >= 0;
}

static int port_make_folder(const char *path)
{
	SceIoStat status;

	if (!inside(path))
		return 0;
	sceIoMkdir(path, 0777);
	return sceIoGetstat(path, &status) >= 0 && SCE_S_ISDIR(status.st_mode);
}

static void port_list(const char *folder, void (*each)(void *context, const char *name), void *context)
{
	SceIoDirent entry;
	SceUID directory;

	if (!inside(folder))
		return;
	directory = sceIoDopen(folder);
	if (directory < 0)
		return;
	memset(&entry, 0, sizeof(entry));
	while (sceIoDread(directory, &entry) > 0)
	{
		if (!SCE_S_ISDIR(entry.d_stat.st_mode))
			each(context, entry.d_name);
		memset(&entry, 0, sizeof(entry));
	}
	sceIoDclose(directory);
}

static long long port_free_space(void)
{
	uint64_t maximum = 0, free_bytes = 0;
	const char *test = test_setting("HALO_UPDATE_TEST_FREE_MB");

	if (test)
		return atoll(test) << 20;
	if (sceAppMgrGetDevInfo("ux0:", &maximum, &free_bytes) < 0 || !maximum)
		return -1;
	return (long long)free_bytes;
}

static long long port_unix_seconds(void)
{
	long long now = (long long)time(NULL);

	/* (a clock that was never set says a year long past) */
	return now > 1700000000ll ? now : 0;
}

static void port_test_point(const char *name)
{
#ifdef VITA_UPDATE_TEST
	static int reached;
	const char *die = test_setting("HALO_UPDATE_TEST_DIE");
	size_t length = strlen(name);

	if (die && !strncmp(die, name, length) && (!die[length] || die[length] == ':') &&
		++reached >= (die[length] ? atoi(die + length + 1) : 1))
	{
		char line[120];

		snprintf(line, sizeof(line), "update: (test) the app ends at %s", name);
		log_text(line);
		if (boot_logging)
			boot_lines_keep();
		vita_host_log_flush();
		sceKernelExitProcess(77);
	}
#else
	(void)name;
#endif
}

/* ---------- the saves' copy, before a version that changes their format.
It reads VITA_DATA_DIRECTORY/saves and writes only inside the new folder */

#define SAVES_FOLDER VITA_DATA_DIRECTORY "/saves"
#define BACKUP_PREFIX VITA_DATA_DIRECTORY "/saves-backup-"
#define COPY_BUFFER (64 * 1024)

static int backup_path(const char *path)
{
	return !strncmp(path, BACKUP_PREFIX, sizeof(BACKUP_PREFIX) - 1) && !strstr(path, "..");
}

static long long folder_size(const char *folder, int depth)
{
	SceIoDirent entry;
	SceUID directory = sceIoDopen(folder);
	long long size = 0;
	char path[400];

	if (directory < 0 || depth > 8)
		return 0;
	memset(&entry, 0, sizeof(entry));
	while (sceIoDread(directory, &entry) > 0)
	{
		snprintf(path, sizeof(path), "%s/%s", folder, entry.d_name);
		size += SCE_S_ISDIR(entry.d_stat.st_mode) ? folder_size(path, depth + 1) : (long long)entry.d_stat.st_size;
		memset(&entry, 0, sizeof(entry));
	}
	sceIoDclose(directory);
	return size;
}

/* one file copied, then read back and compared with the one it came from */
static int file_copy(const char *from, const char *to, unsigned char *buffer)
{
	SceUID in = sceIoOpen(from, SCE_O_RDONLY, 0), out;
	int count, good = in >= 0;

	if (!backup_path(to))
		good = 0;
	out = good ? sceIoOpen(to, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666) : -1;
	good = good && out >= 0;
	while (good && (count = sceIoRead(in, buffer, COPY_BUFFER)) > 0)
		good = sceIoWrite(out, buffer, count) == count;
	if (out >= 0)
	{
		sceIoSyncByFd(out, 0);
		good = sceIoClose(out) >= 0 && good;
	}
	out = good ? sceIoOpen(to, SCE_O_RDONLY, 0) : -1;
	good = good && out >= 0 && sceIoLseek(in, 0, SCE_SEEK_SET) >= 0;
	while (good && (count = sceIoRead(in, buffer, COPY_BUFFER)) > 0)
		good = sceIoRead(out, buffer + COPY_BUFFER, count) == count && !memcmp(buffer, buffer + COPY_BUFFER, (size_t)count);
	good = good && sceIoRead(out, buffer, 1) == 0;
	if (in >= 0)
		sceIoClose(in);
	if (out >= 0)
		sceIoClose(out);
	return good;
}

static int folder_copy(const char *from, const char *to, unsigned char *buffer, int depth)
{
	SceIoDirent entry;
	SceUID directory;
	char source[400], target[400];
	int good = 1;

	if (!backup_path(to) || depth > 8 || sceIoMkdir(to, 0777) < 0)
		return 0;
	directory = sceIoDopen(from);
	if (directory < 0)
		return 0;
	memset(&entry, 0, sizeof(entry));
	while (good && sceIoDread(directory, &entry) > 0)
	{
		snprintf(source, sizeof(source), "%s/%s", from, entry.d_name);
		snprintf(target, sizeof(target), "%s/%s", to, entry.d_name);
		good = SCE_S_ISDIR(entry.d_stat.st_mode) ? folder_copy(source, target, buffer, depth + 1) :
			file_copy(source, target, buffer);
		memset(&entry, 0, sizeof(entry));
	}
	sceIoDclose(directory);
	return good;
}

/* (a copy that failed part way: what it wrote, in its own folder, removed) */
static void backup_remove(const char *folder, int depth)
{
	SceIoDirent entry;
	SceUID directory;
	char path[400];

	if (!backup_path(folder) || depth > 8)
		return;
	directory = sceIoDopen(folder);
	memset(&entry, 0, sizeof(entry));
	while (directory >= 0 && sceIoDread(directory, &entry) > 0)
	{
		snprintf(path, sizeof(path), "%s/%s", folder, entry.d_name);
		if (SCE_S_ISDIR(entry.d_stat.st_mode))
			backup_remove(path, depth + 1);
		else
			sceIoRemove(path);
		memset(&entry, 0, sizeof(entry));
	}
	if (directory >= 0)
		sceIoDclose(directory);
	sceIoRmdir(folder);
}

static long long port_free_space(void);

static int port_saves_backup(const char *folder, char *why, int why_size)
{
	SceIoStat status;
	unsigned char *buffer;
	char backup[300];
	long long needed, free_bytes;
	int good;

	snprintf(backup, sizeof(backup), VITA_DATA_DIRECTORY "/%s", folder);
	if (!backup_path(backup) || strchr(folder, '/'))
		return 0;
	if (sceIoGetstat(backup, &status) >= 0)
		return 2;
	needed = folder_size(SAVES_FOLDER, 0) + SPACE_MARGIN;
	free_bytes = port_free_space();
	if (free_bytes >= 0 && free_bytes < needed)
	{
		snprintf(why, (size_t)why_size, "The memory card is full: a copy of your saves needs %lld MB free, and there are %lld.",
			(needed + 1048575) >> 20, free_bytes >> 20);
		return 0;
	}
	buffer = malloc(2 * COPY_BUFFER);
	good = buffer && folder_copy(SAVES_FOLDER, backup, buffer, 0);
	free(buffer);
	if (!good)
	{
		backup_remove(backup, 0);
		snprintf(why, (size_t)why_size, "Your saves could not be copied.");
		return 0;
	}
	return 1;
}

/* ---------- the network */

#ifdef VITA_UPDATE_TEST
static void *socket_connect(const char *host, int port, unsigned long timeout_ms)
{
	SceNetSockaddrIn address;
	unsigned long resolved = (unsigned long)posix_resolve_ipv4(host);
	int handle, microseconds = (int)(timeout_ms * 1000);

	if (!resolved)
		return NULL;
	handle = sceNetSocket("update", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
	if (handle < 0)
		return NULL;
	memset(&address, 0, sizeof(address));
	address.sin_len = sizeof(address);
	address.sin_family = SCE_NET_AF_INET;
	address.sin_port = sceNetHtons((unsigned short)port);
	address.sin_addr.s_addr = (unsigned int)resolved;
	sceNetSetsockopt(handle, SCE_NET_SOL_SOCKET, SCE_NET_SO_SNDTIMEO, &microseconds, sizeof(microseconds));
	sceNetSetsockopt(handle, SCE_NET_SOL_SOCKET, SCE_NET_SO_RCVTIMEO, &microseconds, sizeof(microseconds));
	if (sceNetConnect(handle, (SceNetSockaddr *)&address, sizeof(address)) < 0)
	{
		sceNetSocketClose(handle);
		return NULL;
	}
	return (void *)(handle + 1);
}

static int socket_send(void *socket, const void *data, int size)
{
	int sent = 0;

	while (sent < size)
	{
		int count = sceNetSend((int)socket - 1, (const char *)data + sent, (unsigned int)(size - sent), 0);

		if (count <= 0)
			return 0;
		sent += count;
	}
	return 1;
}

static int socket_receive(void *socket, void *buffer, int size, unsigned long timeout_ms)
{
	int microseconds = (int)(timeout_ms * 1000);
	int count;

	sceNetSetsockopt((int)socket - 1, SCE_NET_SOL_SOCKET, SCE_NET_SO_RCVTIMEO, &microseconds, sizeof(microseconds));
	count = sceNetRecv((int)socket - 1, buffer, (unsigned int)size, 0);
	return count < 0 ? -1 : count;
}

static void socket_close(void *socket)
{
	sceNetSocketClose((int)socket - 1);
}

static const struct vita_update_sockets update_sockets = { socket_connect, socket_send, socket_receive, socket_close,
	"Warthog-Vita" };
#endif

int vita_update_https_fetch(const struct vita_update_request *request, struct vita_update_reply *reply);

static int port_fetch(const struct vita_update_request *request, struct vita_update_reply *reply)
{
#ifdef VITA_UPDATE_TEST
	if (!strncmp(request->url, "http://", 7))
		return vita_update_http_fetch(&update_sockets, request, reply);
#endif
	return vita_update_https_fetch(request, reply);
}

/* the installed app's own files, by name: read from app0:, where nothing
can be written */
static int installed_path(const char *name, char *path, int size)
{
	return vita_update_name_valid(name) && snprintf(path, (size_t)size, "app0:%s", name) < size;
}

static long long port_installed_size(const char *name)
{
	char path[VITA_UPDATE_NAME_SIZE + 8];
	SceIoStat status;

	if (!installed_path(name, path, sizeof(path)) || sceIoGetstat(path, &status) < 0 || SCE_S_ISDIR(status.st_mode))
		return -1;
	return (long long)status.st_size;
}

static void *port_installed_open(const char *name)
{
	char path[VITA_UPDATE_NAME_SIZE + 8];
	SceUID file = installed_path(name, path, sizeof(path)) ? sceIoOpen(path, SCE_O_RDONLY, 0) : -1;

	return file < 0 ? NULL : (void *)(file + 1);
}

static const struct vita_update_port update_port =
{
	UPDATE_ROOT, SLOT_ROOT, port_open, port_read, port_write, port_close, port_size, port_remove, port_rename, port_make_folder,
	port_list, port_free_space, port_unix_seconds, port_fetch, log_text, port_saves_backup, port_test_point,
	port_installed_size, port_installed_open,
};

/* ---------- starting */

int vita_update_boot_step(char *path, int size)
{
	SceIoStat status;
	char line[420], described[320];

	path[0] = 0;
	boot_logging = !update.boot_done;
	update.boot_done = 1;
	/* (no update folder: nothing was ever downloaded, nothing to read) */
	if (sceIoGetstat(UPDATE_ROOT, &status) < 0)
	{
		update.boot.first_start = 1;
		return 0;
	}
	vita_update_boot(&update_port, VITA_BUILD_NUMBER, VITA_SAVE_FORMAT, &update.boot);
	vita_update_describe(&update_port, described, sizeof(described));
	snprintf(line, sizeof(line), "update: build %d %s; journal: %s", VITA_BUILD_NUMBER,
		update.boot.from_slot ? "from its slot" : "as installed", described);
	log_text(line);
	if (update.boot.action != _vita_update_boot_chain)
		return 0;
	app_path(update.boot.path, path, size);
	return 1;
}

void vita_update_chain(const char *path)
{
	char line[400];
	int result;

	snprintf(line, sizeof(line), "update: handing over to %s", path);
	log_text(line);
	if (boot_logging)
		boot_lines_keep();
	else
		vita_host_log_flush();
	result = sceAppMgrLoadExec(path, NULL, NULL);
	/* (a start that was taken ends this program; one that was not returns) */
	if (result >= 0)
		sceKernelDelayThread(10 * 1000 * 1000);
	snprintf(line, sizeof(line), "update: the slot's program could not be started (0x%08x): this one goes on", result);
	log_text(line);
	vita_update_chain_failed(&update_port);
	update.boot.action = _vita_update_boot_continue;
}

int vita_update_app_file(const char *name, char *path, int size)
{
	SceIoStat status;

	if (update.boot_done && update.boot.from_slot && vita_update_name_valid(name))
	{
		char folder[VITA_UPDATE_PATH_SIZE];

		app_path(update.boot.folder, folder, sizeof(folder));
		snprintf(path, (size_t)size, "%s/%s", folder, name);
		if (sceIoGetstat(path, &status) >= 0)
			return 1;
	}
	snprintf(path, (size_t)size, "app0:%s", name);
	return 0;
}

int vita_update_first_start(void)
{
	return update.boot.first_start;
}

/* ---------- the settings */

static int settings_read(void)
{
	const char *channel = config_string("update.channel");

	snprintf(update.api, sizeof(update.api), "%s", config_string("update.api"));
	snprintf(update.repository, sizeof(update.repository), "%s", config_string("update.repository"));
	snprintf(update.downloads, sizeof(update.downloads), "%s", config_string("update.downloads"));
	memset(&update.settings, 0, sizeof(update.settings));
	update.settings.api = update.api;
	update.settings.repository = update.repository;
	update.settings.downloads = update.downloads;
	update.settings.channel = channel && !strcmp(channel, "nightly") ? _vita_update_channel_nightly :
		channel && !strcmp(channel, "beta") ? _vita_update_channel_beta : _vita_update_channel_stable;
	update.settings.title_id = VITA_TITLE_ID;
	update.settings.build = VITA_BUILD_NUMBER;
#ifdef VITA_UPDATE_TEST
	update.settings.plain_http = 1;
#endif
	return update.api[0] && update.repository[0];
}

static void status_set(int check_state, int install_state, const struct vita_update_result *result)
{
	pthread_mutex_lock(&update_lock);
	if (check_state >= 0)
		update.check_state = check_state;
	if (install_state >= 0)
		update.install_state = install_state;
	if (result)
	{
		if (result->version[0])
			snprintf(update.latest, sizeof(update.latest), "%s", result->version);
		snprintf(update.line, sizeof(update.line), "%s", result->line);
	}
	pthread_mutex_unlock(&update_lock);
}

static void result_log(const char *what, const struct vita_update_result *result)
{
	char line[400], copied[48] = "";

	if (result->reused)
		snprintf(copied, sizeof(copied), ", %d file%s copied on the card", result->reused, result->reused == 1 ? "" : "s");
	snprintf(line, sizeof(line), "update: %s: %s (%d request%s%s)%s%s", what, vita_update_result_name(result->result),
		result->requests, result->requests == 1 ? "" : "s", copied, result->line[0] ? ": " : "", result->line);
	log_text(line);
}

/* what a check's or the kept offer's result means to the menus */
static void result_show(const struct vita_update_result *result)
{
	switch (result->result)
	{
	case _vita_update_newer:
		status_set(UPDATER_NEWER, UPDATER_INSTALL_IDLE, result);
		break;
	case _vita_update_ready:
		status_set(UPDATER_NEWER, UPDATER_INSTALL_WAITING, result);
		break;
	case _vita_update_unreachable:
		status_set(UPDATER_UNREACHABLE, -1, result);
		break;
	case _vita_update_latest:
		status_set(UPDATER_LATEST, UPDATER_INSTALL_IDLE, result);
		break;
	default:
		/* (asked to wait, refused, needs an install: said on the row's line) */
		status_set(UPDATER_LATEST, -1, result);
		break;
	}
}

/* ---------- before the game */

static int progress_screen(void *context, unsigned long long done, unsigned long long total)
{
	char line[96];

	snprintf(line, sizeof(line), "%.1f of %.1f MB", (double)done / 1048576.0, (double)total / 1048576.0);
	console_setup_screen_progress(context, total ? (float)((double)done / (double)total) : 0.0f, "Downloading the update...",
		line);
	return 1;
}

int vita_update_before_game(char *path, int size)
{
	struct vita_update_result result;
	SceIoStat status;
	const char *test = test_setting("HALO_UPDATE_TEST_ANSWER");
	char line[200];
	int answer;

	path[0] = 0;
	/* the first start of a new version: the card's compiled levels it no
	longer takes as they are, said before one is opened */
	if (update.boot.first_start)
	{
		char listed[160];
		int made_here = 0, stale = vita_made_levels_check(listed, sizeof(listed), &made_here);

		snprintf(line, sizeof(line), "update: the first start of build %d: %d compiled level%s to send again, %d made anew here",
			VITA_BUILD_NUMBER, stale, stale == 1 ? "" : "s", made_here);
		log_text(line);
		if (stale && !test)
			console_setup_notice("Send updated levels from your PC (Setup):", listed);
	}
	if (update.boot.rolled_back)
	{
		/* (nothing of the saves is put back: a copy made before that version
		is where it was made) */
		if (update.boot.backup[0])
		{
			snprintf(line, sizeof(line), "Build %lu was put back. Your saves from before it are in %s.",
				update.boot.rolled_back_build, update.boot.backup);
		}
		else
			snprintf(line, sizeof(line), "Build %lu did not start on this Vita, so Warthog went back.", update.boot.rolled_back_build);
		log_text("update: the player is told the new version was put back");
		if (!test)
			console_setup_notice("The new version did not start. Warthog is as it was before:", line);
	}
	if (update.boot.backup_failed)
	{
		log_text("update: the player is told the update was not installed (no copy of the saves)");
		if (!test)
			console_setup_notice("The update was not installed. Your saves could not be copied first:", update.boot.backup_why);
	}
	/* (an offer is on the card only after a check found one) */
	if (sceIoGetstat(UPDATE_ROOT "/offer.json", &status) < 0 || !update_signature_required())
		return 0;
	if (!config_boolean("update.auto") || !settings_read())
		return 0;
	if (vita_update_offer(&update_port, &update.settings, 0, &result) != _vita_update_newer)
		return 0;
	result_log("an update found earlier", &result);
	/* (test: no question now, and no answer kept) */
	if (test && !strcmp(test, "later"))
		return 0;
	if (test)
		answer = !strcmp(test, "yes") ? 1 : !strcmp(test, "never") ? 2 : 0;
	else
		answer = console_setup_update_question(result.version, HALO_VITA_VERSION);
	if (answer != 1)
	{
		vita_update_decline(&update_port, &update.settings);
		if (answer == 2)
		{
			config_write_boolean("update.auto", 0);
			log_text("update: automatic checks turned off by the player");
		}
		else
			log_text("update: declined by the player");
		return 0;
	}
	{
		void *screen = console_setup_screen_open();

		vita_update_download(&update_port, &update.settings, progress_screen, screen, &result);
		console_setup_screen_close(screen);
	}
	result_log("download", &result);
	if (result.result != _vita_update_ready)
	{
		if (!test)
			console_setup_notice("The update was not installed. Warthog is as it was before:", result.line);
		return 0;
	}
	/* downloaded and checked: the start's step again, which makes the slot
	the one that starts and hands over to it. That step is the installed
	program's: one running from a slot starts the installed program again */
	if (update.boot.from_slot)
	{
		snprintf(path, (size_t)size, "app0:eboot.bin");
		return 1;
	}
	return vita_update_boot_step(path, size);
}

/* ---------- the game running */

static void check_thread(void *unused)
{
	struct vita_update_result result;
	int manual = update.manual;

	(void)unused;
	vita_update_check(&update_port, &update.settings, manual, &result);
	result_log(manual ? "check (asked for)" : "check (at start)", &result);
	result_show(&result);
	/* (found by the check at start, or asked for by hand: the menus' row
	offers it either way, a declined one too) */
	if (result.result == _vita_update_latest)
	{
		struct vita_update_result offer;

		if (vita_update_offer(&update_port, &update.settings, 1, &offer) == _vita_update_newer)
			status_set(UPDATER_NEWER, UPDATER_INSTALL_IDLE, &offer);
	}
	update.busy = 0;
	if (result.result == _vita_update_newer && test_setting("HALO_UPDATE_TEST_INSTALL"))
		updater_install_begin();
}

static int progress_menus(void *context, unsigned long long done, unsigned long long total)
{
	(void)context;
	update.done = done;
	update.total = total;
	return 1;
}

void vita_host_awake_hold(int on);

static void download_thread(void *unused)
{
	struct vita_update_result result;

	(void)unused;
	/* (the system's standby held off for the download: vita_main.c) */
	vita_host_awake_hold(1);
	vita_update_download(&update_port, &update.settings, progress_menus, NULL, &result);
	vita_host_awake_hold(0);
	result_log("download", &result);
	status_set(-1, result.result == _vita_update_ready ? UPDATER_INSTALL_WAITING : UPDATER_INSTALL_FAILED, &result);
	update.busy = 0;
}

static int thread_start(const char *name, void (*function)(void *))
{
	if (update.busy || !update_signature_required() || !settings_read())
		return 0;
	update.busy = 1;
	if (vita_host_thread_start_stack(name, function, NULL, -1, UPDATE_THREAD_PRIORITY, UPDATE_THREAD_STACK) != 0)
	{
		update.busy = 0;
		return 0;
	}
	return 1;
}

void vita_update_frames(void)
{
	struct vita_update_result offer;

	if (update.frames_done)
		return;
	update.frames_done = 1;
	if (!test_setting("HALO_UPDATE_TEST_NO_OK"))
		vita_update_boot_ok(&update_port, VITA_BUILD_NUMBER);
	if (!update_signature_required())
	{
		log_text("update: this build has no release key: it does not update itself");
		return;
	}
	/* what an earlier check found, for the menus (nothing is asked) */
	if (settings_read() && vita_update_offer(&update_port, &update.settings, 1, &offer) != _vita_update_latest)
	{
		result_log("the Updates rows show", &offer);
		result_show(&offer);
	}
	if (!config_boolean("update.auto") && !test_setting("HALO_UPDATE_TEST_MANUAL"))
	{
		log_text("update: automatic checks are off (update.auto)");
		return;
	}
	/* the one check of this launch */
	if (update.checked)
		return;
	update.checked = 1;
	update.manual = test_setting("HALO_UPDATE_TEST_MANUAL") != NULL;
	if (thread_start("update check", check_thread))
		status_set(UPDATER_CHECKING, -1, NULL);
}

/* ---------- the menus (the game's port/linux/src/update.h) */

int updater_can_check(void)
{
	return update_signature_required();
}

int updater_check_now(void)
{
	update.manual = 1;
	if (!thread_start("update check", check_thread))
		return 0;
	status_set(UPDATER_CHECKING, -1, NULL);
	return 1;
}

int updater_check_state(char *latest, int size)
{
	int state;

	pthread_mutex_lock(&update_lock);
	state = update.check_state;
	if (latest && size > 0)
		snprintf(latest, (size_t)size, "%s", update.latest);
	pthread_mutex_unlock(&update_lock);
	return state;
}

int updater_ready(char *latest, int size)
{
	return updater_check_state(latest, size) == UPDATER_NEWER;
}

int updater_install_begin(void)
{
	if (update.check_state != UPDATER_NEWER || update.install_state == UPDATER_INSTALL_WAITING ||
		!thread_start("update download", download_thread))
	{
		return 0;
	}
	update.done = update.total = 0;
	status_set(-1, UPDATER_INSTALL_DOWNLOADING, NULL);
	return 1;
}

int updater_install_status(char *line, int size)
{
	int state;

	pthread_mutex_lock(&update_lock);
	state = update.install_state;
	if (line && size > 0)
	{
		if (state == UPDATER_INSTALL_DOWNLOADING)
			snprintf(line, (size_t)size, "Downloading %s. You can keep playing.", update.latest);
		else
			snprintf(line, (size_t)size, "%s", update.line);
	}
	pthread_mutex_unlock(&update_lock);
	return state;
}

const char *updater_install_amount(char *text, int size)
{
	unsigned long long done = update.done, total = update.total;

	if (!total)
		snprintf(text, (size_t)size, "Starting");
	else
		snprintf(text, (size_t)size, "%llu / %llu MB", done >> 20, (total + 1048575) >> 20);
	return text;
}

/* CHECK NOW's help line: what the last check said (the game's
halo_console_features.h, HALO_CONSOLE_PORT_UPDATER) */
const char *console_updater_check_line(char *text, int size)
{
	pthread_mutex_lock(&update_lock);
	snprintf(text, (size_t)size, "%s", update.check_state == UPDATER_CHECKING ? "Checking..." : update.line);
	pthread_mutex_unlock(&update_lock);
	return text;
}

const char *updater_channel(void)
{
	return "release";
}

void updater_install_restart(void)
{
}
