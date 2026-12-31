/*
STEAM_BRIDGE_PIPE.C

The bridge's built-in downloader (steam_client_bridge.h): the game's own
Steam content client (steam_content/steam_content.h) in the downloader's
place, where steamcmd was, so the Workshop tab's GET, UPDATE, REMOVE,
progress and a join's missing map need no Steam client and no steamcmd.
The player links Steam once by scanning a QR code with the Steam app (the
Guide draws it: steam_link_*), or with the account's name and password and
Steam Guard's code (steam_link_start_password: the password goes only to
Steam, encrypted, and is never kept). steamcmd
stays as a fallback behind debug.workshop_steamcmd.

Items land in the game's own Steam library (steam_bridge_set_download_folder),
<folder>/steamapps/workshop/content/976730/<id>, as steamcmd's did.

The Steam name shown ("Linked to Steam: <name>") is for this screen only:
never logged, never sent to Delta, servers or reports.

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h): a console builds this to nothing */

#include "steam_client_bridge.h"

#include <stdio.h>
#include <string.h>

/* (the Android app's too: __ANDROID__, not iOS's, which also sets HALO_ANDROID) */
#if defined(HALO_STEAM_CONTENT) && (!defined(HALO_ANDROID) || defined(__ANDROID__))

#include "steam_content/steam_content.h"
#ifdef HALO_GAME_BROWSER
#include "browser_http.h"
#endif
#include "qrcodegen.h"

#include <stdlib.h>
#ifdef _WIN32
#include <sys/utime.h> /* Windows keeps utime() here */
#else
#include <utime.h>
#endif

const char *platform_data_root(void);
void platform_log(const char *format, ...);
int config_boolean(const char *name);
long config_integer(const char *name);
const char *config_string(const char *name);

#ifdef __ANDROID__
int android64_steam_secret_put(const char *account, const char *token);
int android64_steam_secret_get(const char *account, char *token, int size);
void android64_steam_secret_delete(const char *account);
#endif

static char pipe_folder[STEAM_BRIDGE_PATH_SIZE];
static int pipe_ready;

unsigned long system_milliseconds(void);

/* ---------- debug.steam_link_fake: Steam's link and downloads played out
without Steam, for the Workshop's screenshot runs (never in a release
build). Its words: "linked" (else not linked at first), "link=offline" or
"link=expire" (else the scan goes through), "link=wait" (the code shown
until cancelled; a password sign-in asks for a code, "12345" taken, by
email when the account name has "email" in it), "get=ok", "get=offline",
"get=notowned", "get=diskfull", "get=toolarge", "get=busy" or "get=failed"
(else ok), or "get=retry" (ok, held at Retrying for a few seconds on the
way). A fake GET counts up for eight seconds; an ok one moves
<folder>/steamapps/workshop/fake/976730/<id> in as the item, if it's there */
#ifndef HALO_RELEASE
static struct
{
	int checked, on, linked;
	unsigned long link_started;
	/* a password sign-in: the code asked for (by email), sent, or wrong */
	int password, code_email, code_sent, code_wrong;
	char link_outcome[16], get_outcome[16];
	int count;
	struct
	{
		unsigned long long id;
		unsigned long started;
		int state, done;
	} items[8];
} fake;

static void fake_word(const char *setting, const char *name, char *out, int size)
{
	const char *at = strstr(setting, name);
	int length = 0;

	out[0] = 0;
	if (!at)
		return;
	at += strlen(name);
	while (at[length] && at[length] != ',' && length < size - 1)
	{
		out[length] = at[length];
		length++;
	}
	out[length] = 0;
}

static int fake_on(void)
{
	if (!fake.checked)
	{
		const char *setting = config_string("debug.steam_link_fake");

		fake.checked = 1;
		fake.on = setting && setting[0];
		if (fake.on)
		{
			fake.linked = strstr(setting, "linked") && !strstr(setting, "unlinked");
			fake_word(setting, "link=", fake.link_outcome, sizeof(fake.link_outcome));
			fake_word(setting, "get=", fake.get_outcome, sizeof(fake.get_outcome));
			platform_log("Steam: debug.steam_link_fake: %s", setting);
		}
	}
	return fake.on;
}

static int fake_link_poll(char *qr_text, int size, char *error, int error_size)
{
	unsigned long elapsed = system_milliseconds() - fake.link_started;

	if (error && error_size > 0)
		error[0] = 0;
	if (qr_text && size > 0)
		snprintf(qr_text, (size_t)size, "https://s.team/q/1/1234567890123456789");
	if (!fake.link_started)
		return STEAM_LINK_IDLE;
	if (fake.password)
	{
		if (qr_text && size > 0)
			qr_text[0] = 0;
		if (elapsed < 1000)
			return STEAM_LINK_STARTING;
		if (!fake.code_sent)
		{
			if (fake.code_wrong && error && error_size > 0)
				snprintf(error, (size_t)error_size, "Wrong code");
			return STEAM_LINK_CODE;
		}
		fake.linked = 1;
		return STEAM_LINK_DONE;
	}
	if (elapsed < 1500)
		return STEAM_LINK_STARTING;
	/* ("link=wait": the code shown until cancelled) */
	if (!strcmp(fake.link_outcome, "wait"))
		return STEAM_LINK_WAITING;
	if (!strcmp(fake.link_outcome, "offline"))
	{
		if (error && error_size > 0)
			snprintf(error, (size_t)error_size, "Offline");
		return STEAM_LINK_FAILED;
	}
	if (elapsed < 5000 || (!strcmp(fake.link_outcome, "expire") && elapsed < 8000))
		return STEAM_LINK_WAITING;
	if (!strcmp(fake.link_outcome, "expire"))
	{
		if (error && error_size > 0)
			snprintf(error, (size_t)error_size, "Failed");
		return STEAM_LINK_FAILED;
	}
	if (elapsed < 7000)
		return STEAM_LINK_SCANNED;
	fake.linked = 1;
	return STEAM_LINK_DONE;
}

static int fake_find(unsigned long long id)
{
	int index;

	for (index = 0; index < fake.count; index++)
	{
		if (fake.items[index].id == id)
			return index;
	}
	return -1;
}

static int fake_get(unsigned long long id)
{
	int index = fake_find(id);

	if (index < 0)
	{
		if (fake.count >= (int)(sizeof(fake.items) / sizeof(fake.items[0])))
			return 0;
		index = fake.count++;
	}
	fake.items[index].id = id;
	fake.items[index].started = system_milliseconds();
	fake.items[index].done = 0;
	return 1;
}

static void fake_cancel(unsigned long long id)
{
	int index = fake_find(id);

	if (index >= 0)
		fake.items[index] = fake.items[--fake.count];
}

int steam_bridge_platform_merge_folder(const char *from, const char *to);
int posix_make_directory(const char *path);

/* the folders up to and including path made (a fake title's install) */
static void mkdir_parents(const char *path)
{
	char copy[STEAM_BRIDGE_PATH_SIZE + 96];
	char *at;

	snprintf(copy, sizeof(copy), "%s", path);
	for (at = copy + 1; ; at++)
	{
		if (*at == '/' || !*at)
		{
			char was = *at;

			*at = 0;
			posix_make_directory(copy);
			if (!was)
				break;
			*at = was;
		}
	}
}

/* an item's fake progress: 1 if known (state as STEAM_CONTENT_ITEM_*) */
static int fake_progress(unsigned long long id, int *state, unsigned long long *done, unsigned long long *total,
	int *retrying, const char **error)
{
	int index = fake_find(id);
	unsigned long elapsed;
	const char *outcome = fake.get_outcome;

	*error = "";
	*retrying = 0;
	if (index < 0)
		return 0;
	elapsed = system_milliseconds() - fake.items[index].started;
	/* (get=retry: held at 25% and Retrying from 3.5 to 8.5 seconds, the rest after) */
	if (!strcmp(outcome, "retry"))
	{
		*retrying = elapsed >= 3500 && elapsed < 8500;
		elapsed = elapsed < 3500 ? elapsed : elapsed < 8500 ? 3500 : elapsed - 5000;
	}
	*total = 145ull << 20;
	*done = 0;
	if (elapsed < 1500)
	{
		*state = STEAM_CONTENT_ITEM_QUEUED;
		return 1;
	}
	if ((!strcmp(outcome, "notowned") && elapsed >= 2500) || (outcome[0] && strcmp(outcome, "ok") &&
		strcmp(outcome, "notowned") && strcmp(outcome, "retry") && elapsed >= 4500))
	{
		*state = STEAM_CONTENT_ITEM_FAILED;
		*error = !strcmp(outcome, "notowned") ? "Not owned" : !strcmp(outcome, "offline") ? "Offline" :
			!strcmp(outcome, "diskfull") ? "Disk full" : !strcmp(outcome, "toolarge") ? "Too large" :
			!strcmp(outcome, "busy") ? "Steam busy" : "Failed";
		return 1;
	}
	if (elapsed < 9500)
	{
		*state = STEAM_CONTENT_ITEM_DOWNLOADING;
		*done = *total * (elapsed - 1500) / 8000;
		return 1;
	}
	/* (a title's depot: <folder>/steamapps/fake/976730/depot_<depot>'s
	folders moved into MCC's install, if they're there) */
	if (!fake.items[index].done && (id & STEAM_CONTENT_DEPOT_BIT))
	{
		char from[STEAM_BRIDGE_PATH_SIZE + 64], to[STEAM_BRIDGE_PATH_SIZE + 96];
		static const char *const tops[] = { "halo1", "halo2", "halo3", "halo3odst", "haloreach" };
		size_t top;

		fake.items[index].done = 1;
		for (top = 0; top < sizeof(tops) / sizeof(tops[0]); top++)
		{
			snprintf(from, sizeof(from), "%s/steamapps/fake/976730/depot_%u/%s", pipe_folder,
				(unsigned)(id & 0xFFFFFFFFu), tops[top]);
			snprintf(to, sizeof(to), "%s/steamapps/common/" STEAM_BRIDGE_MCC_INSTALL, pipe_folder);
			if (!steam_bridge_platform_is_folder(from))
				continue;
			mkdir_parents(to);
			snprintf(to + strlen(to), sizeof(to) - strlen(to), "/%s", tops[top]);
			if (!steam_bridge_platform_is_folder(to))
				rename(from, to);
		}
	}
	if (!fake.items[index].done)
	{
		char from[STEAM_BRIDGE_PATH_SIZE + 64], to[STEAM_BRIDGE_PATH_SIZE + 64];

		fake.items[index].done = 1;
		snprintf(from, sizeof(from), "%s/steamapps/workshop/fake/976730/%llu", pipe_folder, id);
		snprintf(to, sizeof(to), "%s/steamapps/workshop/content/976730/%llu", pipe_folder, id);
		/* (no folder for this item: the one called "any") */
		if (!steam_bridge_platform_is_folder(from))
			snprintf(from, sizeof(from), "%s/steamapps/workshop/fake/976730/any", pipe_folder);
		if (steam_bridge_platform_is_folder(from) && !steam_bridge_platform_is_folder(to))
			rename(from, to);
		/* (an update: the copy as new as Steam's now) */
		else
		{
			char info[STEAM_BRIDGE_PATH_SIZE + 96];

			snprintf(info, sizeof(info), "%s/ModInfo.json", to);
			utime(info, NULL);
		}
	}
	*state = STEAM_CONTENT_ITEM_INSTALLED;
	*done = *total;
	return 1;
}
#endif

void steam_bridge_pipe_set_folder(const char *path)
{
	snprintf(pipe_folder, sizeof(pipe_folder), "%s", path ? path : "");
}

static void pipe_init(void)
{
	struct steam_content_host host;
	const char *data;

	if (pipe_ready)
		return;
	memset(&host, 0, sizeof(host));
	data = platform_data_root();
	snprintf(host.data_folder, sizeof(host.data_folder), "%s", data ? data : "");
#ifdef HALO_GAME_BROWSER
	host.tls_lock = posix_browser_lock;
	host.tls_unlock = posix_browser_unlock;
	host.certificates = posix_browser_certificates;
#endif
	host.log = platform_log;
	host.file_only = config_boolean("debug.steam_link_file");
#ifdef __ANDROID__
	/* (the phone: the token sealed by a key in the Android Keystore, in the
	app's private storage; never in the data folder, which is shared storage:
	port/android/native64/android64_steam_secret.c) */
	host.secret_store_name = "the Android Keystore";
	host.secret_put = android64_steam_secret_put;
	host.secret_get = android64_steam_secret_get;
	host.secret_delete = android64_steam_secret_delete;
	host.store_required = 1;
	host.file_only = 0;
	/* (and 256 MB of the phone's storage always left free, as the app's import leaves) */
	host.keep_free = 256ull << 20;
#endif
	/* (the size limits, in MB: 0 or less keeps the content client's defaults) */
	if (config_integer("game.workshop_item_limit_mb") > 0)
		host.item_limit = (unsigned long long)config_integer("game.workshop_item_limit_mb") << 20;
	if (config_integer("game.workshop_file_limit_mb") > 0)
		host.file_limit = (unsigned long long)config_integer("game.workshop_file_limit_mb") << 20;
	steam_content_init(&host);
	pipe_ready = 1;
}

static int pipe_linked(char *persona, int size)
{
#ifndef HALO_RELEASE
	if (fake_on())
	{
		if (persona && size > 0)
			snprintf(persona, (size_t)size, "%s", fake.linked ? "Tester" : "");
		return fake.linked;
	}
#endif
	return steam_content_linked(persona, size);
}

static int pipe_connect(void)
{
	pipe_init();
	return pipe_linked(NULL, 0) ? STEAM_BRIDGE_READY : STEAM_BRIDGE_SIGN_IN;
}

static void pipe_disconnect(void)
{
	/* (a download under way finishes: it is the player's, not the tab's) */
}

static int pipe_subscribe(unsigned long long id)
{
	if (!pipe_folder[0])
	{
		platform_log("Workshop: no folder to download item %llu into", id);
		return 0;
	}
#ifndef HALO_RELEASE
	if (fake_on())
		return fake_get(id);
#endif
	return steam_content_get_item(id, pipe_folder);
}

static void content_cancel(unsigned long long id)
{
#ifndef HALO_RELEASE
	if (fake_on())
	{
		fake_cancel(id);
		return;
	}
#endif
	steam_content_cancel(id);
}

static int content_progress(unsigned long long id, struct steam_content_progress *progress, const char **error)
{
	*error = "";
#ifndef HALO_RELEASE
	if (fake_on())
	{
		memset(progress, 0, sizeof(*progress));
		return fake_progress(id, &progress->state, &progress->done, &progress->total, &progress->retrying, error);
	}
#endif
	if (!steam_content_progress(id, progress))
		return 0;
	if (progress->state == STEAM_CONTENT_ITEM_FAILED)
		*error = steam_content_error_text(progress->error);
	return 1;
}

static int pipe_unsubscribe(unsigned long long id)
{
	content_cancel(id);
	return 1;
}

static int pipe_query(unsigned long long id, struct steam_bridge_item *item)
{
	struct steam_content_progress progress;
	const char *error;

	memset(item, 0, sizeof(*item));
	if (!content_progress(id, &progress, &error))
		return 0;
	switch (progress.state)
	{
	case STEAM_CONTENT_ITEM_QUEUED: item->state = STEAM_BRIDGE_ITEM_QUEUED; break;
	case STEAM_CONTENT_ITEM_DOWNLOADING: item->state = STEAM_BRIDGE_ITEM_DOWNLOADING; break;
	case STEAM_CONTENT_ITEM_INSTALLED: item->state = STEAM_BRIDGE_ITEM_INSTALLED; break;
	case STEAM_CONTENT_ITEM_FAILED: item->state = STEAM_BRIDGE_ITEM_FAILED; break;
	default: return 0;
	}
	item->downloaded = progress.done;
	item->total = progress.total;
	item->retrying = progress.state == STEAM_CONTENT_ITEM_DOWNLOADING && progress.retrying;
	if (progress.state == STEAM_CONTENT_ITEM_FAILED)
		snprintf(item->error, sizeof(item->error), "%s", error);
	return 1;
}

static void pipe_tick(void)
{
}

static int pipe_needs_sign_in(void)
{
	return !pipe_linked(NULL, 0);
}

/* (a title's files: steam_link_get_title, outside the bridge's turns) */
static int pipe_title_state(int title)
{
	(void)title;
	return STEAM_BRIDGE_ITEM_NONE;
}

/* the item's folder in the game's own library; 1 if it is there */
static int own_folder(unsigned long long id, char *path, int size)
{
	return pipe_folder[0] &&
		snprintf(path, (size_t)size, "%s/steamapps/workshop/content/976730/%llu", pipe_folder, id) < size &&
		steam_bridge_platform_is_folder(path);
}

static int pipe_holds(unsigned long long id)
{
	char path[STEAM_BRIDGE_PATH_SIZE + 64];

	return own_folder(id, path, sizeof(path));
}

/* REMOVE: the game's own copy deleted (never anything outside its own library) */
static int pipe_remove(unsigned long long id)
{
	char path[STEAM_BRIDGE_PATH_SIZE + 64];

	content_cancel(id);
	/* (a download put together halfway, too) */
	if (pipe_folder[0] && snprintf(path, sizeof(path), "%s/steamapps/workshop/downloads/976730/%llu", pipe_folder, id) <
		(int)sizeof(path) && steam_bridge_platform_is_folder(path))
	{
		steam_bridge_platform_remove_folder(path);
	}
	if (!own_folder(id, path, sizeof(path)))
		return 0;
	platform_log("Workshop: removing item %llu", id);
	return steam_bridge_platform_remove_folder(path);
}

/* UPDATE: fetched again over its copy (files already whole are kept) */
static int pipe_update(unsigned long long id)
{
	return pipe_subscribe(id);
}

const struct steam_bridge_backend steam_bridge_pipe_backend =
{
	pipe_connect,
	pipe_disconnect,
	pipe_subscribe,
	pipe_unsubscribe,
	pipe_query,
	pipe_tick,
	pipe_needs_sign_in,
	NULL,
	pipe_title_state,
	pipe_remove,
	pipe_update,
	pipe_holds,
};

int steam_link_available(void)
{
	return 1;
}

/* the game's own library, where the Workshop tab hasn't set it (a dedicated
server): paths.steam_downloads, else steam/ in the data folder */
static void folder_default(void)
{
	const char *setting = config_string("paths.steam_downloads"), *data = platform_data_root();

	if (pipe_folder[0])
		return;
	if (setting && setting[0])
		snprintf(pipe_folder, sizeof(pipe_folder), "%s", setting);
	else if (data && data[0])
		snprintf(pipe_folder, sizeof(pipe_folder), "%s/steam", data);
}

static int id_of(const char *text, unsigned long long *id)
{
	char *end;

	if (!text || !text[0] || strlen(text) > 20)
		return 0;
	*id = strtoull(text, &end, 10);
	return !*end && *id;
}

int steam_link_get(const char *id_text)
{
	unsigned long long id;

	pipe_init();
	folder_default();
	if (!id_of(id_text, &id) || !pipe_folder[0])
		return 0;
#ifndef HALO_RELEASE
	if (fake_on())
		return fake_get(id);
#endif
	return steam_content_get_item(id, pipe_folder);
}

/* ---------- a game's files from MCC (steam_bridge_title) */

/* the depot's content id (STEAM_CONTENT_DEPOT_ID) of a title's which-th depot; 0 past the last */
static unsigned long long title_depot(int title, int which)
{
	const struct steam_bridge_title *known = steam_bridge_title(title);

	if (!known || which < 0 || which >= known->depot_count || !known->depots[which].depot)
		return 0;
	return STEAM_CONTENT_DEPOT_ID(known->depots[which].depot);
}

#ifdef __ANDROID__
/* ---------- the phone: a title's files where the app's import puts them

(port/android/app/.../Halo2Files.java): Halo 2's maps in maps_halo2_mcc
and its fonts in h2_fonts, Halo 3's maps (with their info and fonts
folders) in maps_halo3_mcc, beside assets_halo. Halo CE's go where they do
on a computer, MCC's install in the game's own library (NULL here), where
the Workshop's maps find MCC's shared files and Halo 2 and Halo 3 find
MCC's bloodgulch.map for their kit (halo2_files_kit_source). Each depot's
parts are steam_bridge_title's, in its order */
static const struct
{
	int title;
	const char *folders[STEAM_TITLE_MAXIMUM_PARTS];
} android_places[] =
{
	{ STEAM_TITLE_HALO1, { NULL } },
	{ STEAM_TITLE_HALO2, { "maps_halo2_mcc", "h2_fonts" } },
	{ STEAM_TITLE_HALO3, { "maps_halo3_mcc" } },
};

/* (MCC's folders beside its maps that the game never reads, and the kinds
of file it never reads there: the app's import leaves the same out,
Halo2Files.Import) */
static const char *const android_unread_folders[] =
{
	"preload", "prebuild", "terminals", "game_variants", "hopper_game_variants", "map_variants",
	"hopper_map_variants", "screenshots", "movie", "bink", "fmod", "waves",
};
static const char *const android_unread_kinds[] = { ".txt", ".lua", ".zip", ".dll", ".cfg", ".exe", ".pdb" };

static int same_text(const char *a, const char *b, size_t length)
{
	size_t index;

	for (index = 0; index < length; index++)
	{
		char x = a[index], y = b[index];

		if (x >= 'A' && x <= 'Z')
			x = (char)(x + 32);
		if (y >= 'A' && y <= 'Z')
			y = (char)(y + 32);
		if (x != y)
			return 0;
		if (!x)
			return 1;
	}
	return 1;
}

/* whether the game reads a file of a title's depot (by its name in the
depot): not MCC's Halo 2 sounds_remastered.dat (1.5 GB, never read), nor
what is in a folder it never reads, nor a program, script or note */
int steam_bridge_android_keeps(const char *name)
{
	const char *part = name, *leaf = strrchr(name, '/');
	size_t index, length;

	leaf = leaf ? leaf + 1 : name;
	length = strlen(leaf);
	if (same_text(leaf, "sounds_remastered.dat", sizeof("sounds_remastered.dat")))
		return 0;
	for (index = 0; index < sizeof(android_unread_kinds) / sizeof(*android_unread_kinds); index++)
	{
		size_t kind = strlen(android_unread_kinds[index]);

		if (length >= kind && same_text(leaf + length - kind, android_unread_kinds[index], kind + 1))
			return 0;
	}
	while (part < leaf)
	{
		const char *slash = strchr(part, '/');
		size_t size = (size_t)(slash - part);

		for (index = 0; index < sizeof(android_unread_folders) / sizeof(*android_unread_folders); index++)
		{
			if (strlen(android_unread_folders[index]) == size && same_text(part, android_unread_folders[index], size))
				return 0;
		}
		part = slash + 1;
	}
	return 1;
}

/* a title's which-th depot's place on the phone (its folders' whole paths in folders): 0 when it has none */
static int android_place(int title, int which, struct steam_content_place *place,
	char (*folders)[STEAM_BRIDGE_PATH_SIZE], const char **targets)
{
	const struct steam_bridge_title *known = steam_bridge_title(title);
	const char *data = platform_data_root();
	size_t index;
	int part;

	if (!known || which < 0 || which >= known->depot_count || !data || !data[0])
		return 0;
	for (index = 0; index < sizeof(android_places) / sizeof(*android_places); index++)
	{
		if (android_places[index].title != title)
			continue;
		for (part = 0; part < known->depots[which].part_count; part++)
		{
			const char *folder = android_places[index].folders[part];
			int length;

			/* (MCC's install in the game's own library: the part's own path there) */
			if (!folder)
			{
				length = (int)strlen(known->depots[which].parts[part]);
				if (!pipe_folder[0] || snprintf(folders[part], STEAM_BRIDGE_PATH_SIZE, "%s/steamapps/common/"
					STEAM_BRIDGE_MCC_INSTALL "/%.*s", pipe_folder, length > 0 ? length - 1 : 0,
					known->depots[which].parts[part]) >= STEAM_BRIDGE_PATH_SIZE)
				{
					return 0;
				}
			}
			else if (snprintf(folders[part], STEAM_BRIDGE_PATH_SIZE, "%s/%s", data, folder) >= STEAM_BRIDGE_PATH_SIZE)
				return 0;
			targets[part] = folders[part];
		}
		place->parts = known->depots[which].parts;
		place->targets = targets;
		place->count = known->depots[which].part_count;
		place->keep = steam_bridge_android_keeps;
		return 1;
	}
	return 0;
}

/* which titles' checks were asked for this run (a failed one may be asked again) */
static int android_checks_asked[STEAM_TITLE_COUNT];

void steam_link_title_check(int title)
{
	const struct steam_bridge_title *known = steam_bridge_title(title);
	int which;

	pipe_init();
	folder_default();
	if (!known || title >= STEAM_TITLE_COUNT || !pipe_folder[0] ||
		steam_link_title_checked(title, NULL, NULL, 0) == STEAM_LINK_CHECK_CHECKING)
	{
		return;
	}
	if (android_checks_asked[title] && steam_link_title_checked(title, NULL, NULL, 0) != STEAM_LINK_CHECK_FAILED)
		return;
	android_checks_asked[title] = 1;
	for (which = 0; which < known->depot_count; which++)
	{
		struct steam_content_place place;
		char folders[STEAM_TITLE_MAXIMUM_PARTS][STEAM_BRIDGE_PATH_SIZE];
		const char *targets[STEAM_TITLE_MAXIMUM_PARTS];

		if (android_place(title, which, &place, folders, targets))
			steam_content_check_depot(known->depots[which].depot, &place, pipe_folder);
	}
}

int steam_link_title_checked(int title, unsigned long long *bytes, char *error, int error_size)
{
	const struct steam_bridge_title *known = steam_bridge_title(title);
	unsigned long long need = 0;
	int which, checking = 0, owned = 0, not_owned = 0, failed = 0;

	if (bytes)
		*bytes = 0;
	if (error && error_size > 0)
		error[0] = 0;
	if (!known)
		return STEAM_LINK_CHECK_NONE;
	for (which = 0; which < known->depot_count; which++)
	{
		struct steam_content_progress progress;

		if (!steam_content_progress(STEAM_CONTENT_CHECK_ID(known->depots[which].depot), &progress))
			continue;
		if (progress.state == STEAM_CONTENT_ITEM_QUEUED || progress.state == STEAM_CONTENT_ITEM_DOWNLOADING)
			checking++;
		else if (progress.state == STEAM_CONTENT_ITEM_INSTALLED)
		{
			owned++;
			need += progress.total > progress.done ? progress.total - progress.done : 0;
		}
		else if (progress.state == STEAM_CONTENT_ITEM_FAILED && progress.error == STEAM_CONTENT_NOT_OWNED)
			not_owned++;
		else if (progress.state == STEAM_CONTENT_ITEM_FAILED)
		{
			if (!failed++ && error && error_size > 0)
				snprintf(error, (size_t)error_size, "%s", steam_content_error_text(progress.error));
		}
	}
	if (checking)
		return STEAM_LINK_CHECK_CHECKING;
	/* (any depot the account doesn't own: not offered) */
	if (not_owned)
		return STEAM_LINK_CHECK_NOT_OWNED;
	if (failed)
		return STEAM_LINK_CHECK_FAILED;
	if (owned == known->depot_count)
	{
		if (bytes)
			*bytes = need;
		return STEAM_LINK_CHECK_OWNED;
	}
	return STEAM_LINK_CHECK_NONE;
}
#else
void steam_link_title_check(int title)
{
	(void)title;
}

int steam_link_title_checked(int title, unsigned long long *bytes, char *error, int error_size)
{
	(void)title;
	if (bytes)
		*bytes = 0;
	if (error && error_size > 0)
		error[0] = 0;
	return STEAM_LINK_CHECK_OWNED;
}
#endif

/* each of a title's depots asked for, in its order: the downloads go one
after another, a file the depots share fetched once (the second finds it
whole in the install) */
int steam_link_get_title(int title)
{
	const struct steam_bridge_title *known = steam_bridge_title(title);
	int which, asked = 0;

	pipe_init();
	folder_default();
	if (!title_depot(title, 0) || !pipe_folder[0])
		return 0;
	for (which = 0; which < known->depot_count; which++)
	{
		platform_log("Steam: %s's files from MCC asked for (depot %u)", known->name, known->depots[which].depot);
#ifndef HALO_RELEASE
		if (fake_on())
		{
			asked += fake_get(title_depot(title, which));
			continue;
		}
#endif
#ifdef __ANDROID__
		/* (the phone: where the app's import puts them, only what the game reads) */
		{
			struct steam_content_place place;
			char folders[STEAM_TITLE_MAXIMUM_PARTS][STEAM_BRIDGE_PATH_SIZE];
			const char *targets[STEAM_TITLE_MAXIMUM_PARTS];

			if (android_place(title, which, &place, folders, targets))
			{
				asked += steam_content_get_depot_placed(known->depots[which].depot, &place, pipe_folder);
				continue;
			}
			/* (a game with no place on the phone: none asked for) */
			continue;
		}
#endif
		asked += steam_content_get_depot(known->depots[which].depot, known->depots[which].parts,
			known->depots[which].part_count, pipe_folder, STEAM_BRIDGE_MCC_INSTALL);
	}
	return asked == known->depot_count;
}

/* the title's state from its depots': getting while any is, failed when one
did, installed once all are; the bytes summed */
int steam_link_title_progress(int title, unsigned long long *done, unsigned long long *total, char *error,
	int error_size)
{
	const struct steam_bridge_title *known = steam_bridge_title(title);
	int which, getting = 0, failed = 0, installed = 0, none = 0;

	*done = *total = 0;
	if (error && error_size > 0)
		error[0] = 0;
	if (!title_depot(title, 0))
		return STEAM_BRIDGE_ITEM_UNKNOWN;
	for (which = 0; which < known->depot_count; which++)
	{
		char text[STEAM_BRIDGE_ID_SIZE], why[32];
		unsigned long long depot_done = 0, depot_total = 0;
		int state;

		snprintf(text, sizeof(text), "%llu", title_depot(title, which));
		state = steam_link_progress(text, &depot_done, &depot_total, why, sizeof(why));
		*done += state == STEAM_BRIDGE_ITEM_INSTALLED ? depot_total : depot_done;
		*total += depot_total;
		if (state == STEAM_BRIDGE_ITEM_QUEUED || state == STEAM_BRIDGE_ITEM_DOWNLOADING)
			getting = state;
		else if (state == STEAM_BRIDGE_ITEM_FAILED)
		{
			/* (the first depot's word: Not owned, Cancelled) */
			if (!failed++ && error && error_size > 0)
				snprintf(error, (size_t)error_size, "%s", why);
		}
		else if (state == STEAM_BRIDGE_ITEM_INSTALLED)
			installed++;
		else
			none++;
	}
	if (getting)
		return STEAM_BRIDGE_ITEM_DOWNLOADING;
	if (failed)
		return STEAM_BRIDGE_ITEM_FAILED;
	if (installed == known->depot_count)
		return STEAM_BRIDGE_ITEM_INSTALLED;
	return installed || !none ? STEAM_BRIDGE_ITEM_NONE : STEAM_BRIDGE_ITEM_UNKNOWN;
}

void steam_link_title_stop(int title)
{
	int which;

	for (which = 0; title_depot(title, which); which++)
		content_cancel(title_depot(title, which));
}

/* where a title's depot is put together before it is moved into MCC's install */
static int title_part_path(unsigned long long id, char *path, int size)
{
	return pipe_folder[0] && snprintf(path, (size_t)size, "%s/steamapps/downloading/976730/%u", pipe_folder,
		(unsigned)(id & ~STEAM_CONTENT_DEPOT_BIT)) < size;
}

int steam_link_title_part_kept(int title)
{
	int which;

	folder_default();
	for (which = 0; title_depot(title, which); which++)
	{
		struct steam_content_progress progress;
		const char *why;
		unsigned long long id = title_depot(title, which);

		if (!content_progress(id, &progress, &why))
			progress.state = STEAM_CONTENT_ITEM_NONE;
		/* (none while any of its depots is being got) */
		if (progress.state == STEAM_CONTENT_ITEM_DOWNLOADING || progress.state == STEAM_CONTENT_ITEM_QUEUED)
			return 0;
	}
	for (which = 0; title_depot(title, which); which++)
	{
		char path[STEAM_BRIDGE_PATH_SIZE + 64];

		if (title_part_path(title_depot(title, which), path, sizeof(path)) && steam_bridge_platform_is_folder(path))
			return 1;
	}
	return 0;
}

void steam_link_title_discard(int title)
{
	int which;

	for (which = 0; title_depot(title, which); which++)
	{
		char text[STEAM_BRIDGE_ID_SIZE];

		snprintf(text, sizeof(text), "%llu", title_depot(title, which));
		steam_link_discard(text);
	}
}

/* ---------- STOP on a GET: stopped, what it had put together kept (a GET
goes on from it: steam_content.c keeps each chunk already there) */
void steam_link_stop(const char *id_text)
{
	unsigned long long id;

	if (id_of(id_text, &id))
		content_cancel(id);
}

/* DELETE on a stopped GET: stopped if it isn't, and once the download has
let go of its files, what it had put together deleted */
static unsigned long long discard_ids[8];

void steam_link_discard(const char *id_text)
{
	unsigned long long id;
	int slot;

	if (!id_of(id_text, &id))
		return;
	content_cancel(id);
	for (slot = 0; slot < (int)(sizeof(discard_ids) / sizeof(discard_ids[0])); slot++)
	{
		if (!discard_ids[slot] || discard_ids[slot] == id)
		{
			discard_ids[slot] = id;
			break;
		}
	}
}

void steam_link_discard_follow(void)
{
	int slot;

	folder_default();
	for (slot = 0; slot < (int)(sizeof(discard_ids) / sizeof(discard_ids[0])); slot++)
	{
		struct steam_content_progress progress;
		const char *why;
		char path[STEAM_BRIDGE_PATH_SIZE + 64];
		unsigned long long id = discard_ids[slot];

		if (!id || (content_progress(id, &progress, &why) && (progress.state == STEAM_CONTENT_ITEM_DOWNLOADING)))
			continue;
		discard_ids[slot] = 0;
		/* (a title's depot: its part in MCC's downloading folder) */
		if ((id & STEAM_CONTENT_DEPOT_BIT) && title_part_path(id, path, sizeof(path)) &&
			steam_bridge_platform_is_folder(path))
		{
			platform_log("Steam: depot %u's download stopped; its part deleted", (unsigned)(id & ~STEAM_CONTENT_DEPOT_BIT));
			steam_bridge_platform_remove_folder(path);
		}
		else if (!(id & STEAM_CONTENT_DEPOT_BIT) && pipe_folder[0] && snprintf(path, sizeof(path),
			"%s/steamapps/workshop/downloads/976730/%llu", pipe_folder, id) < (int)sizeof(path) &&
			steam_bridge_platform_is_folder(path))
		{
			platform_log("Workshop: item %llu's download stopped; its part deleted", id);
			steam_bridge_platform_remove_folder(path);
		}
	}
}

int steam_link_progress(const char *id_text, unsigned long long *done, unsigned long long *total, char *error,
	int error_size)
{
	struct steam_content_progress progress;
	unsigned long long id;

	if (error && error_size > 0)
		error[0] = 0;
	const char *why;

	if (!id_of(id_text, &id) || !content_progress(id, &progress, &why))
		return STEAM_BRIDGE_ITEM_UNKNOWN;
	*done = progress.done;
	*total = progress.total;
	switch (progress.state)
	{
	case STEAM_CONTENT_ITEM_QUEUED: return STEAM_BRIDGE_ITEM_QUEUED;
	case STEAM_CONTENT_ITEM_DOWNLOADING: return STEAM_BRIDGE_ITEM_DOWNLOADING;
	case STEAM_CONTENT_ITEM_INSTALLED: return STEAM_BRIDGE_ITEM_INSTALLED;
	case STEAM_CONTENT_ITEM_FAILED:
		if (error && error_size > 0)
			snprintf(error, (size_t)error_size, "%s", why);
		return STEAM_BRIDGE_ITEM_FAILED;
	default: return STEAM_BRIDGE_ITEM_NONE;
	}
}

int steam_link_qr_text(const char *text, char *out, int size)
{
	uint8_t qr[qrcodegen_BUFFER_LEN_MAX], work[qrcodegen_BUFFER_LEN_MAX];
	int modules, x, y, used = 0;

	if (!out || size <= 0)
		return 0;
	out[0] = 0;
	if (!qrcodegen_encodeText(text, work, qr, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX,
		qrcodegen_Mask_AUTO, true))
	{
		return 0;
	}
	modules = qrcodegen_getSize(qr);
	/* (two rows a line, light modules drawn: a dark terminal's background is
	the dark modules; a quiet edge of two modules around) */
	for (y = -2; y < modules + 2; y += 2)
	{
		for (x = -2; x < modules + 2; x++)
		{
			int top = !(y >= 0 && y < modules && x >= 0 && x < modules && qrcodegen_getModule(qr, x, y));
			int bottom = !(y + 1 >= 0 && y + 1 < modules && x >= 0 && x < modules && qrcodegen_getModule(qr, x, y + 1));
			const char *cell = top && bottom ? "\xE2\x96\x88" : top ? "\xE2\x96\x80" : bottom ? "\xE2\x96\x84" : " ";
			int length = (int)strlen(cell);

			if (used + length + 2 >= size)
				return 0;
			memcpy(out + used, cell, (size_t)length);
			used += length;
		}
		out[used++] = '\n';
	}
	out[used] = 0;
	return 1;
}

int steam_link_linked(char *persona, int size)
{
	pipe_init();
	return pipe_linked(persona, size);
}

void steam_link_start(void)
{
	pipe_init();
#ifndef HALO_RELEASE
	if (fake_on())
	{
		fake.link_started = system_milliseconds() | 1;
		fake.password = 0;
		return;
	}
#endif
	steam_content_sign_in_qr();
}

int steam_link_poll(char *qr_text, int size, char *error, int error_size)
{
	int code = 0, state;

#ifndef HALO_RELEASE
	if (fake_on())
		return fake_link_poll(qr_text, size, error, error_size);
#endif
	state = steam_content_sign_in_poll(qr_text, size, &code);

	if (error && error_size > 0)
		snprintf(error, (size_t)error_size, "%s", state == STEAM_CONTENT_QR_FAILED || state == STEAM_CONTENT_QR_CODE ?
			steam_content_error_text(code) : "");
	switch (state)
	{
	case STEAM_CONTENT_QR_CODE: return STEAM_LINK_CODE;
	case STEAM_CONTENT_QR_STARTING: return STEAM_LINK_STARTING;
	case STEAM_CONTENT_QR_WAITING: return STEAM_LINK_WAITING;
	case STEAM_CONTENT_QR_SCANNED: return STEAM_LINK_SCANNED;
	case STEAM_CONTENT_QR_DONE: return STEAM_LINK_DONE;
	case STEAM_CONTENT_QR_FAILED: return STEAM_LINK_FAILED;
	default: return STEAM_LINK_IDLE;
	}
}

void steam_link_cancel(void)
{
#ifndef HALO_RELEASE
	if (fake_on())
	{
		fake.link_started = 0;
		return;
	}
#endif
	steam_content_sign_in_cancel();
}

void steam_link_start_password(const char *account, const char *password)
{
	pipe_init();
#ifndef HALO_RELEASE
	if (fake_on())
	{
		/* (the fake: the password never looked at; a code asked for, "12345" right) */
		(void)password;
		fake.link_started = system_milliseconds() | 1;
		fake.password = 1;
		fake.code_sent = 0;
		fake.code_wrong = 0;
		fake.code_email = account && strstr(account, "email") != NULL;
		return;
	}
#endif
	steam_content_sign_in_password(account, password);
}

int steam_link_code_kind(void)
{
#ifndef HALO_RELEASE
	if (fake_on())
		return fake.password && !fake.code_sent ? (fake.code_email ? STEAM_LINK_CODE_EMAIL : STEAM_LINK_CODE_APP) :
			STEAM_LINK_CODE_NONE;
#endif
	switch (steam_content_sign_in_code_kind())
	{
	case STEAM_CONTENT_CODE_APP: return STEAM_LINK_CODE_APP;
	case STEAM_CONTENT_CODE_EMAIL: return STEAM_LINK_CODE_EMAIL;
	default: return STEAM_LINK_CODE_NONE;
	}
}

void steam_link_send_code(const char *code)
{
#ifndef HALO_RELEASE
	if (fake_on())
	{
		fake.code_wrong = !code || strcmp(code, "12345");
		fake.code_sent = !fake.code_wrong;
		fake.link_started = system_milliseconds() | 1;
		return;
	}
#endif
	steam_content_sign_in_code(code);
}

static int armed;

void steam_link_set_armed(int value)
{
	armed = value;
}

int steam_link_armed(void)
{
	return armed;
}

int steam_link_store_secure(void)
{
	pipe_init();
	return steam_content_store_secure();
}

void steam_link_unlink(void)
{
	pipe_init();
#ifndef HALO_RELEASE
	if (fake_on())
	{
		fake.linked = 0;
		fake.link_started = 0;
		return;
	}
#endif
	steam_content_sign_out();
}

#else

/* ---------- no built-in client here: steamcmd stays the downloader */

void steam_bridge_pipe_set_folder(const char *path)
{
	(void)path;
}

static int none_connect(void) { return STEAM_BRIDGE_FAILED; }
static void none_disconnect(void) {}
static int none_id(unsigned long long id) { (void)id; return 0; }
static int none_query(unsigned long long id, struct steam_bridge_item *item) { (void)id; (void)item; return 0; }
static void none_tick(void) {}
static int none_needs_sign_in(void) { return 0; }
static int none_title_state(int title) { (void)title; return 0; }

const struct steam_bridge_backend steam_bridge_pipe_backend =
{
	none_connect, none_disconnect, none_id, none_id, none_query, none_tick, none_needs_sign_in, NULL, none_title_state,
	none_id, none_id, none_id,
};

int steam_link_available(void) { return 0; }
int steam_link_get(const char *id_text) { (void)id_text; return 0; }
int steam_link_get_title(int title) { (void)title; return 0; }
int steam_link_title_progress(int title, unsigned long long *done, unsigned long long *total, char *error,
	int error_size)
{
	(void)title; (void)done; (void)total;
	if (error && error_size > 0)
		error[0] = 0;
	return STEAM_BRIDGE_ITEM_UNKNOWN;
}
void steam_link_title_stop(int title) { (void)title; }
void steam_link_title_check(int title) { (void)title; }
int steam_link_title_checked(int title, unsigned long long *bytes, char *error, int error_size)
{
	(void)title;
	if (bytes)
		*bytes = 0;
	if (error && error_size > 0)
		error[0] = 0;
	return STEAM_LINK_CHECK_NONE;
}
int steam_link_title_part_kept(int title) { (void)title; return 0; }
void steam_link_title_discard(int title) { (void)title; }
int steam_link_progress(const char *id_text, unsigned long long *done, unsigned long long *total, char *error,
	int error_size)
{
	(void)id_text; (void)done; (void)total;
	if (error && error_size > 0)
		error[0] = 0;
	return STEAM_BRIDGE_ITEM_UNKNOWN;
}
int steam_link_qr_text(const char *text, char *out, int size)
{
	(void)text;
	if (out && size > 0)
		out[0] = 0;
	return 0;
}
void steam_link_start_password(const char *account, const char *password) { (void)account; (void)password; }
int steam_link_code_kind(void) { return STEAM_LINK_CODE_NONE; }
void steam_link_send_code(const char *code) { (void)code; }
int steam_link_linked(char *persona, int size)
{
	if (persona && size > 0)
		persona[0] = 0;
	return 0;
}
void steam_link_start(void) {}
int steam_link_poll(char *qr_text, int size, char *error, int error_size)
{
	if (qr_text && size > 0)
		qr_text[0] = 0;
	if (error && error_size > 0)
		error[0] = 0;
	return STEAM_LINK_IDLE;
}
void steam_link_cancel(void) {}
void steam_link_stop(const char *id_text) { (void)id_text; }
void steam_link_discard(const char *id_text) { (void)id_text; }
void steam_link_discard_follow(void) {}
int steam_link_store_secure(void) { return 1; }
void steam_link_set_armed(int value) { (void)value; }
int steam_link_armed(void) { return 0; }
void steam_link_unlink(void) {}

#endif
#endif /* HALO_MCC */
