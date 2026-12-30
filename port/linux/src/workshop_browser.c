/*
WORKSHOP_BROWSER.C

The Guide's WORKSHOP section's data (workshop_browser.h): the site's list,
asked for on a thread of its own, and the watcher of MCC's Workshop folders
in the player's Steam libraries. Nothing is downloaded here and nothing is
written to Steam's folders: Steam does both, asked through its page or,
with game.workshop_steam on, through the Steam bridge
(steam_client_bridge.h), which runs only while the section shows.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/
#ifndef HALO_MCC
#include "../include/halo_port_features.h"
#endif
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h, above): a console builds this to nothing */

#include "retry_backoff.h"
#include "workshop_browser.h"
#include "workshop_decisions.h"
#include "steam_workshop.h"
#include "steam_client_bridge.h"
#include "posix.h"
#include "ui_font.h"
#include "mcc_preview_image.h"
#include "preview_cache.h"
#include "workshop_games.h"
#include "map_repo.h"
#ifdef HALO_GAME_BROWSER
#include "browser_http.h"
#include "http_url_rules.h"
#include "build_identity.h"
#ifdef HALO_HALO2
#include "halo2_files.h"
#endif
#endif

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *config_string(const char *name);
int config_boolean(const char *name);
unsigned long system_milliseconds(void);
void platform_open_url(const char *url);
void platform_clipboard_set(const char *text);
int config_write_boolean(const char *name, int value);
void platform_log(const char *format, ...);
const char *platform_save_root(void);
const char *platform_data_root(void);
void mcc_maps_rescan(void);

#define STEAM_APP "976730"
#define APP_MANIFEST "steamapps/appmanifest_" STEAM_APP ".acf"
#define CONTENT_FOLDER "steamapps/workshop/content/" STEAM_APP
#define DOWNLOADS_FOLDER "steamapps/workshop/downloads/" STEAM_APP
/* MCC's Halo CE files (from Steam, or steamcmd's depots: steam_bridge_cmd.c) */
#define MCC_HALO1_FOLDER "steamapps/common/Halo The Master Chief Collection/halo1"

enum
{
	MAXIMUM_LIBRARIES = 2 * STEAM_WORKSHOP_MAXIMUM_LIBRARIES,
	/* the libraries looked for again this often (Steam may add one) */
	LIBRARIES_INTERVAL = 15000,
	/* the item folders looked at this often while the section shows */
	WATCH_INTERVAL = 1000,
	/* a failed list asked for again no sooner than this */
	RETRY_INTERVAL = 30000,
	/* Steam's details: ids asked at once, and remembered this run */
	DETAILS_BATCH = 16,
	DETAILS_CACHE = 160,
	DETAILS_DOCUMENT = 1024 * 1024,
	/* the browse page: its largest, how long its list is kept, and how long
	Steam's "too many requests" (429) holds it off */
	BROWSE_PAGE_DOCUMENT = 2 * 1024 * 1024,
	BROWSE_PAGE_ITEMS = 32,
	BROWSE_KEEP = 10 * 60 * 1000,
	/* Steam's pages kept (each BROWSE_KEEP) */
	PAGE_CACHE = 6,
	BROWSE_BACKOFF = 10 * 60 * 1000,
	/* the creators' names known this run (the browse pages', their profiles') */
	AUTHOR_CACHE = 256,
	PROFILE_DOCUMENT = 256 * 1024,
	/* the least time between two profiles asked for */
	PROFILE_GAP = 1500,
};

/* Steam's public Workshop browse page: MCC's items of the game shown (its
tag, and Multiplayer for a multiplayer-only game: workshop_games.h, put
after it by web_url_make), trending first; only the item ids are taken
from it (the details call gives everything shown) */
#define BROWSE_PAGE_URL "https://steamcommunity.com/workshop/browse/?appid=976730"
#define BROWSE_PAGE_TAG "&requiredtags%5B%5D="
#define DETAILS_URL "https://api.steampowered.com/ISteamRemoteStorage/GetPublishedFileDetails/v1/"
/* a creator's public profile, as XML (no key): their name, where the browse
page didn't give it (an installed item no page has shown) */
#define PROFILE_URL "https://steamcommunity.com/profiles/%s/?xml=1"

#ifdef HALO_GAME_BROWSER
/* Steam is asked only with internet play on (network.online), or at an
address on this computer (a test's). Off, a request fails as one Steam did
not answer: the list shows what is installed, and nothing leaves */
static int steam_asked(const char *url)
{
	return config_boolean("network.online") || http_url_on_this_computer(url);
}

static int steam_request_as(const char *url, const char *body, const char *content_type, const char *user_agent,
	char *response, int response_size, char *error, int error_size)
{
	if (!steam_asked(url))
	{
		if (error && error_size > 0)
			snprintf(error, (size_t)error_size, "internet play is off");
		return 0;
	}
	return posix_browser_request_as(url, body, content_type, user_agent, response, response_size, error, error_size);
}

static int steam_download_open(const char *url, const char *user_agent, int *status, int *length, char *error,
	int error_size)
{
	if (!steam_asked(url))
	{
		*status = 0;
		if (error && error_size > 0)
			snprintf(error, (size_t)error_size, "internet play is off");
		return 0;
	}
	return posix_browser_download_open(url, user_agent, status, length, error, error_size);
}
#endif

/* an item's details from Steam's public, keyless GetPublishedFileDetails:
the item page's text where nothing else gives it (macOS, whose Steam won't
answer the client's queries; items found only on disk). This run's only */
struct details_entry
{
	char id[WORKSHOP_BROWSER_ID_SIZE];
	/* asked; answered (filled, or not a Halo CE item: nothing to show) */
	int answered;
	int filled;
	struct workshop_browser_item item;
};

/* (workshop's lock, apart from it: its initializer is not zeros, and
would put the whole of it in the data segment instead of bss) */
static pthread_mutex_t workshop_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	/* the thread's: asking, and its answer waiting to be taken */
	int fetching;
	int answered;
	int answer_count;
	struct workshop_browser_item answer[WORKSHOP_BROWSER_MAXIMUM_ITEMS];
	/* the browse page's count of pages and items for its search (0 unknown) */
	int answer_pages;
	/* the browse page's creators and their names, for the names known */
	int answer_author_count;
	struct workshop_browser_author answer_authors[BROWSE_PAGE_ITEMS];

	/* the main thread's */
	int status;
	int asked;
	unsigned long asked_time;
	int count;
	struct workshop_browser_item items[WORKSHOP_BROWSER_MAXIMUM_ITEMS];
	int libraries_looked;
	unsigned long libraries_time;
	int library_count;
	char libraries[MAXIMUM_LIBRARIES][STEAM_WORKSHOP_PATH_SIZE];
	/* what the list shows: WORKSHOP_FILTER_*, WORKSHOP_SORT_*, the search's
	words; the page's address for them, and the one last fetched */
	int filter;
	int sort;
	char search[64];
	char web_url[512];
	char web_fetched[512];
	/* the page whose items the list holds, and its search's count of pages
	(0 unknown); another asked for (web_url) and not here yet: its items
	not shown (no other page's under its number), "Loading" instead */
	char shown_url[512];
	int shown_page, shown_sort;
	char shown_search[64];
	int page_count;
	int awaiting;
	/* the page asked for failed with another's items kept: why, said on top */
	int kept_failed;
	/* the list as shown: indices into items, -1 the find row */
	int view[WORKSHOP_BROWSER_MAXIMUM_ITEMS + 3];
	int view_count;
	struct workshop_browser_item find_row;
	/* what blocks GET (no Steam link), first when it does */
	struct workshop_browser_item link_row;
	/* Steam's browse page: which (1 the first), the list's end row, and the
	pages seen in the last ten minutes, by their address */
	int page;
	struct workshop_browser_item page_row;
	struct
	{
		char url[512];
		unsigned long time;
		int count;
		int page_count;
		struct workshop_browser_item items[BROWSE_PAGE_ITEMS];
	} pages[PAGE_CACHE];
	int page_next_slot;
	/* the browse page: when its list came (0 never); asked again after a
	failure only as retry_backoff.h says (Steam's 429 and Retry-After
	honored), the thread's last status and Retry-After */
	unsigned long web_time;
	struct retry_backoff web_retry;
	int web_status;
	long web_retry_after;
	int web_answer;
	/* Steam's details the same way */
	struct retry_backoff details_retry;
	int details_status;
	long details_retry_after;
	/* Steam's details: the thread's, then the cache (the main thread's) */
	int details_fetching;
	int details_answered;
	int details_answer_count;
	char details_asked[DETAILS_BATCH][WORKSHOP_BROWSER_ID_SIZE];
	int details_asked_count;
	struct workshop_browser_item details_answer[DETAILS_BATCH];
	int details_count;
	struct details_entry details[DETAILS_CACHE];
	/* the creators' names (main thread's): asked of their profiles one at a
	time (failed: not again this run), the thread's answer */
	struct
	{
		char creator[WORKSHOP_BROWSER_ID_SIZE];
		char name[WORKSHOP_BROWSER_AUTHOR_SIZE];
		/* asked of the profile (and answered or not) */
		int asked;
	} authors[AUTHOR_CACHE];
	int author_count;
	int author_next;
	int profile_fetching;
	int profile_answered;
	char profile_creator[WORKSHOP_BROWSER_ID_SIZE];
	char profile_name[WORKSHOP_BROWSER_AUTHOR_SIZE];
	int profile_status;
	long profile_retry_after;
	unsigned long profile_time;
	struct retry_backoff profile_retry;
	/* the section shows (workshop_browser_open until _close) */
	int tab_open;
	/* GET on the Halo CE files row: asked of steamcmd once the bridge is up */
	int install_pending;
	/* the libraries holding MCC: from the Steam client (its app manifest), or its Halo CE files at all */
	int client_mcc_count;
	int mcc_count;
	unsigned long watch_time;
	/* the game whose items show (WORKSHOP_GAME_*; 0 not set yet), and the
	game being played when the section last opened (it follows a change) */
	int game;
	int mode_game;
} workshop;

/* ---------- files */

static int join(char *out, unsigned size, const char *folder, const char *name)
{
	int written = snprintf(out, size, "%s/%s", folder, name);

	return written > 0 && (unsigned)written < size;
}

static int is_directory(const char *path)
{
	struct posix_file_information information;

	return posix_stat(path, &information) == 0 && (information.flags & _posix_file_is_directory);
}

static int is_file(const char *path)
{
	struct posix_file_information information;

	return posix_stat(path, &information) == 0 && !(information.flags & _posix_file_is_directory);
}

/* the libraries again when they are old; MCC's ones first */
static void libraries_look(int force)
{
	unsigned long now = system_milliseconds();
	char (*found)[STEAM_WORKSHOP_PATH_SIZE];
	int count, index;

	if (workshop.libraries_looked && !force && now - workshop.libraries_time < LIBRARIES_INTERVAL)
		return;
	workshop.libraries_looked = 1;
	workshop.libraries_time = now;
	found = malloc(sizeof(*found) * MAXIMUM_LIBRARIES);
	if (!found)
		return;
	count = steam_workshop_libraries(found, MAXIMUM_LIBRARIES);
	workshop.library_count = 0;
	workshop.client_mcc_count = 0;
	workshop.mcc_count = 0;
	/* (twice: the libraries with MCC, then the others, whose Workshop
	folders may still hold items from before MCC moved) */
	for (index = 0; index < count; index++)
	{
		char manifest[STEAM_WORKSHOP_PATH_SIZE], halo1[STEAM_WORKSHOP_PATH_SIZE];
		int client = join(manifest, sizeof(manifest), found[index], APP_MANIFEST) && is_file(manifest);

		if (client || (join(halo1, sizeof(halo1), found[index], MCC_HALO1_FOLDER) && is_directory(halo1)))
		{
			snprintf(workshop.libraries[workshop.library_count++], STEAM_WORKSHOP_PATH_SIZE, "%s", found[index]);
			workshop.client_mcc_count += client;
			workshop.mcc_count++;
			found[index][0] = 0;
		}
	}
	for (index = 0; index < count; index++)
	{
		if (found[index][0])
			snprintf(workshop.libraries[workshop.library_count++], STEAM_WORKSHOP_PATH_SIZE, "%s", found[index]);
	}
	free(found);
}

/* the game's own Steam library's folder (own_library's) */
static char own_library_path[STEAM_WORKSHOP_PATH_SIZE];

/* whether the game's own download has the item under way or waiting its turn */
static int own_download_running(const char *id)
{
	unsigned long long done = 0, total = 0;
	int state = steam_link_progress(id, &done, &total, NULL, 0);

	return state == STEAM_BRIDGE_ITEM_QUEUED || state == STEAM_BRIDGE_ITEM_DOWNLOADING;
}

/* where an item's folders stand, in any library */
static int item_state(const char *id)
{
	int library, state = WORKSHOP_ITEM_NOT_INSTALLED;

	for (library = 0; library < workshop.library_count; library++)
	{
		char folder[STEAM_WORKSHOP_PATH_SIZE], item[STEAM_WORKSHOP_PATH_SIZE], found[256];

		if (join(folder, sizeof(folder), workshop.libraries[library], CONTENT_FOLDER) &&
			join(item, sizeof(item), folder, id) && is_directory(item))
		{
			/* (ModInfo.json is the last thing an item needs: Steam moves the
			whole folder in when it is done, so it is there or not) */
			if (posix_find_entry_case_insensitive(item, "ModInfo.json", found, sizeof(found)))
				return WORKSHOP_ITEM_INSTALLED;
			state = WORKSHOP_ITEM_INSTALLING;
		}
		if (join(folder, sizeof(folder), workshop.libraries[library], DOWNLOADS_FOLDER) &&
			join(item, sizeof(item), folder, id) && is_directory(item))
		{
			/* (the game's own library: a part its own download left, stopped
			unless that download is running; any other: Steam installing it) */
			if (own_library_path[0] && !strcmp(workshop.libraries[library], own_library_path) &&
				!own_download_running(id))
			{
				if (state == WORKSHOP_ITEM_NOT_INSTALLED)
					state = WORKSHOP_ITEM_STOPPED;
			}
			else
				state = WORKSHOP_ITEM_INSTALLING;
		}
	}
	return state;
}

/* an installed item (of one of the games) that the list lacks: its title and
game from its ModInfo.json */
static void local_item_add(const char *item_folder, const char *id)
{
	static struct steam_workshop_item_text text;
	struct workshop_browser_item *item;
	char path[STEAM_WORKSHOP_PATH_SIZE], found[256];
	char *document;
	FILE *file;
	long length;
	int game;

	if (workshop.count >= WORKSHOP_BROWSER_MAXIMUM_ITEMS ||
		!posix_find_entry_case_insensitive(item_folder, "ModInfo.json", found, sizeof(found)) ||
		!join(path, sizeof(path), item_folder, found) || !(file = fopen(path, "rb")))
	{
		return;
	}
	document = malloc(STEAM_WORKSHOP_MAXIMUM_JSON + 1);
	length = document ? (long)fread(document, 1, STEAM_WORKSHOP_MAXIMUM_JSON + 1, file) : 0;
	fclose(file);
	game = length > 0 && length <= STEAM_WORKSHOP_MAXIMUM_JSON &&
		steam_workshop_read_item(document, (int)length, &text) ? text.game : 0;
	free(document);
	/* (another game's, as Halo 2 Anniversary's or ODST's: none of ours) */
	if (!game)
		return;
	item = &workshop.items[workshop.count++];
	memset(item, 0, sizeof(*item));
	snprintf(item->id, sizeof(item->id), "%s", id);
	snprintf(item->title, sizeof(item->title), "%s", text.title[0] ? text.title : id);
	snprintf(item->kind, sizeof(item->kind), "%s", text.has_campaign && text.map_count > 0 ? "campaign+multiplayer" :
		text.has_campaign ? "campaign" : "multiplayer");
	item->tags = (text.has_campaign ? WORKSHOP_TAG_CAMPAIGN : 0) | (text.map_count > 0 ? WORKSHOP_TAG_MULTIPLAYER : 0);
	item->size = -1;
	item->local = 1;
	item->state = WORKSHOP_ITEM_INSTALLED;
	item->games = game;
}

static int item_listed(const char *id)
{
	int index;

	for (index = 0; index < workshop.count; index++)
	{
		if (!strcmp(workshop.items[index].id, id))
			return 1;
	}
	return 0;
}

/* the installed items the list lacks, after its own: shown only under
INSTALLED (kept), never on Steam's pages */
static void local_items_look(void)
{
	int library;

	for (library = 0; library < workshop.library_count; library++)
	{
		char folder[STEAM_WORKSHOP_PATH_SIZE], item_folder[STEAM_WORKSHOP_PATH_SIZE], name[256];
		void *directory;

		if (!join(folder, sizeof(folder), workshop.libraries[library], CONTENT_FOLDER) ||
			!(directory = posix_directory_open(folder)))
		{
			continue;
		}
		while (workshop.count < WORKSHOP_BROWSER_MAXIMUM_ITEMS && posix_directory_next(directory, name, sizeof(name)))
		{
			if (workshop_browser_id_valid(name) && !item_listed(name) &&
				join(item_folder, sizeof(item_folder), folder, name) && is_directory(item_folder))
			{
				local_item_add(item_folder, name);
			}
		}
		posix_directory_close(directory);
	}
}

/* ---------- the Steam bridge */

#define CLIENT_CONNECTED (1 << STEAM_BRIDGE_BACKEND_CLIENT)

/* the bridge offered here: the Steam client (Windows, and Linux with MCC
from Steam, under Proton: Steam downloads its items itself); steamcmd as
the downloader where the client won't (macOS: Steam.app subscribes to MCC
items but never downloads them; Linux without MCC from Steam), with the
client still tried for the list and the subscriptions */
static int bridge_backend(void)
{
#if defined(HALO_ANDROID) && !defined(HALO_PORT_ANDROID_STEAM)
	return STEAM_BRIDGE_BACKEND_NONE;
#elif defined(HALO_PORT_ANDROID_STEAM)
	/* (the phone: the game's own Steam download, nothing else) */
	return steam_bridge_backend();
#else
	int backend = steam_bridge_backend();

	/* (MCC from the Steam client: the client subscribes, unless the game's
	own Steam download is here, which installs on every platform) */
	if (backend == STEAM_BRIDGE_BACKEND_STEAMCMD && workshop.client_mcc_count > 0 &&
		(!steam_link_available() || config_boolean("debug.workshop_steamcmd")) &&
		!steam_bridge_platform_client_blocked())
		return STEAM_BRIDGE_BACKEND_CLIENT;
	return backend;
#endif
}

static int bridge_uses_steamcmd(void)
{
	return steam_bridge_backend() == STEAM_BRIDGE_BACKEND_STEAMCMD && bridge_backend() == STEAM_BRIDGE_BACKEND_STEAMCMD;
}

static int bridge_ready(void)
{
	return steam_bridge_enabled() && bridge_backend() != STEAM_BRIDGE_BACKEND_NONE &&
		steam_bridge_status() == STEAM_BRIDGE_READY;
}

/* ---------- Steam's link (the built-in downloader) */

/* the link row shows: the game's own Steam download is the downloader here */
static int link_offered(void)
{
	return steam_link_available() && !config_boolean("debug.workshop_steamcmd") &&
		bridge_backend() == STEAM_BRIDGE_BACKEND_STEAMCMD;
}

/* the items of Steam's page (not the installed ones found beside it, nor setup rows) */
static int page_item_count(void)
{
	int index, count = 0;

	for (index = 0; index < workshop.count; index++)
		count += !workshop.items[index].setup && !workshop.items[index].local;
	return count;
}

/* the list's end: Steam's page, and the way to the next */
static int page_row_offered(void)
{
	const char *setting = config_string("network.workshop_url");

	if (workshop.filter == WORKSHOP_FILTER_INSTALLED || (setting && setting[0]))
		return 0;
	/* (the search's count of pages known: the row stays while one loads) */
	if (workshop.page_count > 1 || (workshop.page > 1 && workshop.status != WORKSHOP_LIST_NOT_SET_UP))
		return 1;
	return workshop.status == WORKSHOP_LIST_LOADED && !workshop.page_count && page_item_count() >= 20;
}

static void page_row_make(void)
{
	struct workshop_browser_item *item = &workshop.page_row;

	memset(item, 0, sizeof(*item));
	snprintf(item->id, sizeof(item->id), "page");
	snprintf(item->title, sizeof(item->title), "More items");
	snprintf(item->kind, sizeof(item->kind), "Page %d", workshop.page > 0 ? workshop.page : 1);
	snprintf(item->description, sizeof(item->description), "Press NEXT PAGE for more.");
	item->size = -1;
	item->setup = WORKSHOP_ROW_PAGE;
	item->step = -1;
}

int workshop_browser_page(void)
{
	return workshop.page > 0 ? workshop.page : 1;
}

int workshop_browser_page_count(void)
{
	return workshop.page_count;
}

int workshop_browser_page_next(void);
int workshop_browser_page_previous(void);

int workshop_browser_link_offered(void)
{
	return link_offered();
}

/* ---------- the setup rows */

#define STEAMCMD_BREW "brew install --cask steamcmd"
#define STEAMCMD_PAGE "https://developer.valvesoftware.com/wiki/SteamCMD"
#define MCC_STORE "https://store.steampowered.com/app/976730"

static int link_offered(void);

/* steamcmd (or the built-in Steam download) does the installing here (macOS; Linux without MCC from Steam; Windows without MCC's steam_api) */
static int setup_steamcmd(void)
{
	const char *debug = config_string("debug.workshop_setup");

	/* (debug.workshop_setup with "client": the Steam client's rows, for screenshots) */
	if (debug && strstr(debug, "client"))
		return 0;
	/* (the built-in Steam download, where it is the downloader: every platform) */
	if (link_offered())
		return 1;
#if defined(_WIN32)
	return 0;
#elif defined(__APPLE__)
	return 1;
#else
	return !workshop.client_mcc_count && !steam_bridge_steam_present();
#endif
}

/* (debug.workshop_setup: the rows as named, "row=step,...", for screenshots) */
static int setup_forced(int row, int step)
{
	static const char *const names[] = { "", "steam", "signin", "mcc", "files" };
	const char *setting = config_string("debug.workshop_setup"), *at;
	size_t length = strlen(names[row]);

	if (!setting || !setting[0])
		return step;
	for (at = setting; (at = strstr(at, names[row])) != NULL; at += length)
	{
		if (at[length] == '=' && (at == setting || at[-1] == ','))
		{
			int forced = at[length + 1] - '0';

			return forced >= WORKSHOP_STEP_READY && forced <= WORKSHOP_STEP_NOT_AVAILABLE ? forced : step;
		}
	}
	return step;
}

static void setup_rows_remove(void)
{
	int index = 0;

	while (index < workshop.count)
	{
		if (workshop.items[index].setup)
		{
			memmove(&workshop.items[index], &workshop.items[index + 1],
				sizeof(workshop.items[0]) * (size_t)(workshop.count - index - 1));
			workshop.count--;
		}
		else
			index++;
	}
}

static void setup_row(struct workshop_browser_item *item, int row, int step, const char *title, const char *steps)
{
	memset(item, 0, sizeof(*item));
	snprintf(item->id, sizeof(item->id), "setup%d", row);
	snprintf(item->title, sizeof(item->title), "%s", title);
	snprintf(item->kind, sizeof(item->kind), "setup");
	snprintf(item->description, sizeof(item->description), "%s", steps);
	item->size = -1;
	item->setup = row;
	item->step = setup_forced(row, step);
}

/* an installed Halo CE item (the account owns MCC: Steam fetched it) */
static int installed_any(void)
{
	int index;

	for (index = 0; index < workshop.count; index++)
	{
		if (!workshop.items[index].setup && workshop.items[index].state == WORKSHOP_ITEM_INSTALLED)
			return 1;
	}
	return 0;
}

/* the setup rows, at the top, while one of them isn't Ready */
static void setup_rows_update(void)
{
	struct workshop_browser_item rows[4];
	int count = 0, ready = 1, index, steamcmd = setup_steamcmd();
	int mcc_state = steam_bridge_title_state(STEAM_TITLE_HALO1);
	int files = workshop.mcc_count > 0, steam;

	setup_rows_remove();
	if (steamcmd && link_offered())
	{
		/* (the built-in download: no setup rows in the list; Steam's link,
		what blocks GET, is the link row's, and lives in SETTINGS) */
		(void)files;
		(void)mcc_state;
		return;
	}
	else if (steamcmd)
	{
#ifdef __APPLE__
		steam = steam_bridge_backend() == STEAM_BRIDGE_BACKEND_STEAMCMD;
		setup_row(&rows[count++], WORKSHOP_SETUP_STEAM, steam ? WORKSHOP_STEP_READY : WORKSHOP_STEP_TO_DO, "steamcmd",
			"Open Terminal.\nRun: " STEAMCMD_BREW);
#else
		steam = steam_bridge_backend() == STEAM_BRIDGE_BACKEND_STEAMCMD;
		setup_row(&rows[count++], WORKSHOP_SETUP_STEAM, steam ? WORKSHOP_STEP_READY : WORKSHOP_STEP_TO_DO, "steamcmd",
			"Install steamcmd from your distribution, or from Valve's page.");
#endif
		setup_row(&rows[count++], WORKSHOP_SETUP_SIGN_IN, !steam ? WORKSHOP_STEP_NOT_AVAILABLE :
			steamcmd_signed_in() ? WORKSHOP_STEP_READY : WORKSHOP_STEP_TO_DO, "Sign in",
			"Press SIGN IN.\nType your Steam name, password and code in the window.\n"
			"Chupathingy never sees your password.");
		/* (owning MCC: shown by its files, or by an item steamcmd could fetch for it) */
		setup_row(&rows[count++], WORKSHOP_SETUP_MCC, files || installed_any() ? WORKSHOP_STEP_READY :
			WORKSHOP_STEP_TO_DO, "MCC", "Own Halo: The Master Chief Collection on Steam.");
		/* (MCC's shared Halo CE files: most items carry their own; only when one needed them) */
		if (steam_workshop_shared_missing() || mcc_state == STEAM_BRIDGE_ITEM_DOWNLOADING ||
			mcc_state == STEAM_BRIDGE_ITEM_QUEUED || workshop.install_pending || setup_forced(WORKSHOP_SETUP_FILES, -1) >= 0)
		{
			setup_row(&rows[count++], WORKSHOP_SETUP_FILES, files && mcc_state != STEAM_BRIDGE_ITEM_DOWNLOADING ?
				WORKSHOP_STEP_READY : mcc_state == STEAM_BRIDGE_ITEM_DOWNLOADING || mcc_state == STEAM_BRIDGE_ITEM_QUEUED ||
				workshop.install_pending ? WORKSHOP_STEP_WORKING : !steam ? WORKSHOP_STEP_NOT_AVAILABLE :
				WORKSHOP_STEP_TO_DO, "Halo CE files", "A map needs MCC's Halo CE files.\nPress GET. About 4.3 GB.");
		}
	}
	else
	{
		steam = steam_bridge_steam_present() && !steam_bridge_offline();
		setup_row(&rows[count++], WORKSHOP_SETUP_STEAM, steam ? WORKSHOP_STEP_READY : WORKSHOP_STEP_TO_DO,
			steam_bridge_offline() ? "Steam offline" : "Steam", steam_bridge_offline() ?
			"Open Steam and sign in." : "Install Steam and sign in.");
		setup_row(&rows[count++], WORKSHOP_SETUP_MCC, workshop.client_mcc_count ? WORKSHOP_STEP_READY :
			WORKSHOP_STEP_TO_DO, "MCC", "Get Halo: The Master Chief Collection on Steam.");
		if (steam_workshop_shared_missing() || setup_forced(WORKSHOP_SETUP_FILES, -1) >= 0)
			setup_row(&rows[count++], WORKSHOP_SETUP_FILES, files ? WORKSHOP_STEP_READY : WORKSHOP_STEP_TO_DO,
				"Halo CE files", "A map needs MCC's Halo CE files.\nIn Steam: MCC > Properties > DLC.\n"
				"Check Halo: Combat Evolved Anniversary.");
	}
	for (index = 0; index < count; index++)
		ready &= rows[index].step == WORKSHOP_STEP_READY;
	if (ready || workshop.count + count > WORKSHOP_BROWSER_MAXIMUM_ITEMS)
		return;
	memmove(&workshop.items[count], &workshop.items[0], sizeof(workshop.items[0]) * (size_t)workshop.count);
	memcpy(&workshop.items[0], rows, sizeof(rows[0]) * (size_t)count);
	workshop.count += count;
}

const char *workshop_browser_setup_button(int index)
{
	const struct workshop_browser_item *item = workshop_browser_item(index);

	if (!item || !item->setup || item->setup == WORKSHOP_ROW_FIND || item->setup == WORKSHOP_ROW_LINK ||
		item->step == WORKSHOP_STEP_READY ||
		item->step == WORKSHOP_STEP_WORKING)
	{
		return NULL;
	}
	switch (item->setup)
	{
	case WORKSHOP_SETUP_STEAM:
#ifdef __APPLE__
		return setup_steamcmd() ? "COPY" : "OPEN STEAM";
#else
		return setup_steamcmd() ? "OPEN" : "OPEN STEAM";
#endif
	case WORKSHOP_SETUP_SIGN_IN: return item->step == WORKSHOP_STEP_TO_DO ? "SIGN IN" : NULL;
	case WORKSHOP_SETUP_MCC: return "STORE";
	default: return setup_steamcmd() ? (item->step == WORKSHOP_STEP_TO_DO ? "GET" : NULL) : "OPEN STEAM";
	}
}

int workshop_browser_setup_press(int index)
{
	const struct workshop_browser_item *item = workshop_browser_item(index);

	if (!workshop_browser_setup_button(index))
		return 0;
	switch (item->setup)
	{
	case WORKSHOP_SETUP_STEAM:
#ifdef __APPLE__
		if (setup_steamcmd())
		{
			platform_clipboard_set(STEAMCMD_BREW);
			return 1;
		}
#endif
		platform_open_url(setup_steamcmd() ? STEAMCMD_PAGE : "steam://open/main");
		return 1;
	case WORKSHOP_SETUP_SIGN_IN:
		return steam_bridge_sign_in();
	case WORKSHOP_SETUP_MCC:
		platform_open_url(MCC_STORE);
		return 1;
	default:
		if (!setup_steamcmd())
		{
			platform_open_url("steam://nav/games/details/976730");
			return 1;
		}
		/* (GET is the player's yes to steamcmd: the bridge on, MCC's files asked once it's up) */
		if (!steam_bridge_enabled())
			config_write_boolean("game.workshop_steam", 1);
		steam_bridge_open(1);
		workshop.install_pending = 1;
		return 1;
	}
}

/* ---------- a game's files from the player's own MCC (steam_bridge_title) */

static struct
{
	unsigned long looked;
	int found[STEAM_TITLE_COUNT];
	/* the last state seen, to look at the folders again once one is in */
	int was[STEAM_TITLE_COUNT];
} titles_seen;

static int title_look(int title)
{
	const struct steam_bridge_title *known = steam_bridge_title(title);

	if (!known)
		return 0;
	if (title == STEAM_TITLE_HALO1 && workshop.mcc_count > 0)
		return 1;
#ifdef HALO_HALO2
	/* (Halo CE: also MCC's install as the setup screen's rows find it, its
	halo1/maps/bloodgulch.map, below. The Workshop tab's own count of MCC's
	libraries is only made once that tab opens, so on the setup screen MCC's
	install found through Steam still said "Link Steam first") */
	/* (MCC's set alone: the Xbox or Xbox 360 files are their own rows' on PLAY) */
	if (title == STEAM_TITLE_HALO2)
		return halo2_files_set_folder(2, HALO2_FILES_SET_MCC, NULL, 1024);
	if (title == STEAM_TITLE_HALO3)
		return halo2_files_set_folder(3, HALO2_FILES_SET_MCC, NULL, 1024);
	{
		char folder[STEAM_BRIDGE_PATH_SIZE], relative[128], on_disk[256];
		char *slash;

		snprintf(relative, sizeof(relative), "%s", known->check);
		slash = strrchr(relative, '/');
		if (!slash)
			return 0;
		*slash = 0;
		return steam_workshop_mcc_folder(relative, folder, sizeof(folder)) &&
			posix_find_entry_case_insensitive(folder, slash + 1, on_disk, sizeof(on_disk));
	}
#else
	return 0;
#endif
}

int workshop_browser_title_found(int title)
{
	unsigned long now = system_milliseconds();
	int index;

	if (title < 0 || title >= STEAM_TITLE_COUNT)
		return 0;
	if (!titles_seen.looked || now - titles_seen.looked >= 5000)
	{
		titles_seen.looked = now | 1;
		for (index = 0; index < STEAM_TITLE_COUNT; index++)
			titles_seen.found[index] = title_look(index);
	}
	return titles_seen.found[title];
}

/* the game's own Steam download's state for a title (STEAM_BRIDGE_ITEM_*), its bytes and error's word */
static int title_download(int title, unsigned long long *done, unsigned long long *total, char *error, int size)
{
	int state;

	*done = *total = 0;
	if (link_offered())
		state = steam_link_title_progress(title, done, total, error, size);
	else
	{
		state = steam_bridge_title_state(title);
		if (error && size > 0)
			error[0] = 0;
	}
	/* (just in: the finders look again, and the Halo CE maps' list) */
	if (state == STEAM_BRIDGE_ITEM_INSTALLED && titles_seen.was[title] != STEAM_BRIDGE_ITEM_INSTALLED)
	{
#ifdef HALO_HALO2
		halo2_files_forget();
#endif
		titles_seen.looked = 0;
		workshop.libraries_time = 0;
		platform_log("Workshop: MCC's %s files are in", steam_bridge_title(title)->name);
	}
	titles_seen.was[title] = state;
	return state;
}

int workshop_browser_title(int title, char *value, int value_size)
{
	const struct steam_bridge_title *known = steam_bridge_title(title);
	unsigned long long done, total;
	char error[32] = "";
	int state;

	if (value && value_size > 0)
		value[0] = 0;
	if (!known || !known->shown || !known->depot_count)
		return WORKSHOP_TITLE_OFF;
#ifdef HALO_HALO2
	/* (a row only for a game the build plays: none for Halo: Reach, and
	Halo 3: ODST's only while its hidden pick is the mode) */
	if (!known->playable && !(title == STEAM_TITLE_ODST && halo3odst_files_picked()))
		return WORKSHOP_TITLE_OFF;
#endif
	state = title_download(title, &done, &total, error, sizeof(error));
	if (state == STEAM_BRIDGE_ITEM_QUEUED || state == STEAM_BRIDGE_ITEM_DOWNLOADING)
	{
		if (value && value_size > 0)
		{
			if (total)
				snprintf(value, (size_t)value_size, "%d%%", (int)(done * 100 / total));
			else
				snprintf(value, (size_t)value_size, "STARTING");
		}
		return WORKSHOP_TITLE_GETTING;
	}
	if (workshop_browser_title_found(title))
	{
		if (value && value_size > 0)
			snprintf(value, (size_t)value_size, "READY");
		return WORKSHOP_TITLE_READY;
	}
	if (!link_offered())
		return setup_steamcmd() ? WORKSHOP_TITLE_GET : WORKSHOP_TITLE_STEAM;
	if (state == STEAM_BRIDGE_ITEM_FAILED && !strcmp(error, "Not owned"))
		return WORKSHOP_TITLE_NOT_OWNED;
	if (state == STEAM_BRIDGE_ITEM_FAILED && strcmp(error, "Cancelled"))
	{
		if (value && value_size > 0)
		{
			int index;

			for (index = 0; error[index] && index < value_size - 1; index++)
				value[index] = (char)(error[index] >= 'a' && error[index] <= 'z' ? error[index] - 32 : error[index]);
			value[index] = 0;
		}
		return WORKSHOP_TITLE_FAILED;
	}
	if (!steam_link_linked(NULL, 0))
		return WORKSHOP_TITLE_LINK;
	if (steam_link_title_part_kept(title))
	{
		if (value && value_size > 0)
			snprintf(value, (size_t)value_size, "STOPPED");
		return WORKSHOP_TITLE_STOPPED;
	}
#ifdef HALO_PORT_ANDROID_STEAM
	/* (the phone: Steam asked first whether the account owns the game and
	how much is to come; GET only then, its size the value) */
	{
		unsigned long long bytes = 0;
		char why[32] = "";

		steam_link_title_check(title);
		switch (steam_link_title_checked(title, &bytes, why, sizeof(why)))
		{
		case STEAM_LINK_CHECK_OWNED:
		{
			posix_ulong free_low, free_high, total_low, total_high;
			const char *data = platform_data_root();
			unsigned long long room;

			/* (the phone keeps 256 MB free: a download that wouldn't leave it says so first) */
			if (data && posix_disk_space(data, &free_low, &free_high, &total_low, &total_high))
			{
				room = ((unsigned long long)free_high << 32) | (unsigned long long)free_low;
				if (room < bytes + (256ull << 20))
				{
					if (value && value_size > 0)
						snprintf(value, (size_t)value_size, "NEEDS %.1f GB FREE",
							(double)(bytes + (256ull << 20)) / (1024.0 * 1024.0 * 1024.0));
					return WORKSHOP_TITLE_CHECK_FAILED;
				}
			}
			if (value && value_size > 0)
				snprintf(value, (size_t)value_size, "UP TO %.1f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0));
			return WORKSHOP_TITLE_GET;
		}
		case STEAM_LINK_CHECK_NOT_OWNED:
			return WORKSHOP_TITLE_NOT_OWNED;
		case STEAM_LINK_CHECK_FAILED:
			if (value && value_size > 0)
			{
				int index;

				for (index = 0; why[index] && index < value_size - 1; index++)
					value[index] = (char)(why[index] >= 'a' && why[index] <= 'z' ? why[index] - 32 : why[index]);
				value[index] = 0;
			}
			return WORKSHOP_TITLE_CHECK_FAILED;
		default:
			if (value && value_size > 0)
				snprintf(value, (size_t)value_size, "CHECKING");
			return WORKSHOP_TITLE_CHECKING;
		}
	}
#endif
	return WORKSHOP_TITLE_GET;
}

int workshop_browser_title_part_kept(int title)
{
	int state = workshop_browser_title(title, NULL, 0);

	return (state == WORKSHOP_TITLE_STOPPED || state == WORKSHOP_TITLE_FAILED) && link_offered() &&
		steam_link_title_part_kept(title);
}

int workshop_browser_title_discard(int title)
{
	if (!workshop_browser_title_part_kept(title))
		return 0;
	/* (deleted once nothing holds its files: steam_link_discard_follow) */
	steam_link_title_discard(title);
	platform_log("Workshop: MCC's %s download deleted", steam_bridge_title(title)->name);
	return 1;
}

const char *workshop_browser_title_button(int title)
{
	switch (workshop_browser_title(title, NULL, 0))
	{
	case WORKSHOP_TITLE_GET: return "GET";
	case WORKSHOP_TITLE_LINK: return "LINK";
	case WORKSHOP_TITLE_GETTING: return link_offered() ? "STOP" : NULL;
	case WORKSHOP_TITLE_FAILED: return "RETRY";
	case WORKSHOP_TITLE_STOPPED: return "RESUME";
	case WORKSHOP_TITLE_NOT_OWNED: return "STORE";
	case WORKSHOP_TITLE_STEAM: return "OPEN STEAM";
	case WORKSHOP_TITLE_CHECK_FAILED: return "RETRY";
	default: return NULL;
	}
}

int workshop_browser_title_press(int title)
{
	switch (workshop_browser_title(title, NULL, 0))
	{
	case WORKSHOP_TITLE_GET:
	case WORKSHOP_TITLE_FAILED:
	case WORKSHOP_TITLE_STOPPED:
		if (link_offered())
			return steam_link_get_title(title);
		/* (steamcmd: GET is the player's yes to it, as the Halo CE files row's) */
		if (!steam_bridge_enabled())
			config_write_boolean("game.workshop_steam", 1);
		steam_bridge_open(1);
		return steam_bridge_install_title(title);
	case WORKSHOP_TITLE_GETTING:
		steam_link_title_stop(title);
		return 1;
	case WORKSHOP_TITLE_CHECK_FAILED:
		steam_link_title_check(title);
		return 1;
	case WORKSHOP_TITLE_NOT_OWNED:
		platform_open_url(MCC_STORE);
		return 1;
	case WORKSHOP_TITLE_STEAM:
		platform_open_url("steam://nav/games/details/976730");
		return 1;
	default:
		return 0;
	}
}

static const char *failed_why(const char *id);

/* an item's state with the bridge's word on it: the folders win for
Installed (the maps come from them), the bridge tells the rest */
static int bridge_state(struct workshop_browser_item *item, int folder_state)
{
	struct steam_bridge_item known;

	item->steam_subscribed = 0;
	item->downloaded = item->total = 0;
	item->retrying = 0;
	item->steam_error[0] = 0;
	/* (a GET or UPDATE the game's own download refused: its word stays
	until asked again) */
	if (failed_why(item->id))
	{
		snprintf(item->steam_error, sizeof(item->steam_error), "%s", failed_why(item->id));
		if (folder_state != WORKSHOP_ITEM_INSTALLED)
			item->subscribed = 0;
		return folder_state;
	}
	if (!bridge_ready() || !steam_bridge_item(item->id, &known))
		return folder_state;
	item->steam_subscribed = known.subscribed;
	/* (a GET the player cancelled: not a failure, the item as it was) */
	if (known.state == STEAM_BRIDGE_ITEM_FAILED && !strcmp(known.error, "Cancelled"))
		return folder_state;
	/* (asked again a moment ago: the failure is the last try's) */
	if (known.state == STEAM_BRIDGE_ITEM_FAILED && item->subscribed &&
		system_milliseconds() - item->asked_time < 2500)
	{
		return folder_state == WORKSHOP_ITEM_NOT_INSTALLED ? WORKSHOP_ITEM_WAITING : folder_state;
	}
	if (known.state == STEAM_BRIDGE_ITEM_FAILED)
		snprintf(item->steam_error, sizeof(item->steam_error), "%s", known.error);
	switch (known.state)
	{
	case STEAM_BRIDGE_ITEM_DOWNLOADING:
		item->downloaded = known.downloaded;
		item->total = known.total;
		item->retrying = known.retrying;
		return folder_state == WORKSHOP_ITEM_INSTALLED ? folder_state : WORKSHOP_ITEM_DOWNLOADING;
	case STEAM_BRIDGE_ITEM_QUEUED:
		return folder_state == WORKSHOP_ITEM_NOT_INSTALLED ? WORKSHOP_ITEM_WAITING : folder_state;
	case STEAM_BRIDGE_ITEM_INSTALLED:
		/* (Steam's own word comes from appworkshop_976730.acf, which keeps
		items whose files have gone: the folders decide) */
		return folder_state;
	default:
		return folder_state;
	}
}

/* ---------- items' whole descriptions */

/* the whole descriptions Steam's details gave (an item keeps only their
start): by id, on the heap, the one kept longest ago given up for a new one
past DESCRIPTION_STORE. Under workshop_lock, from any thread */
enum { DESCRIPTION_STORE = DETAILS_CACHE };
static struct
{
	char id[WORKSHOP_BROWSER_ID_SIZE];
	char *text;
	unsigned long kept;
} descriptions[DESCRIPTION_STORE];

#ifdef HALO_GAME_BROWSER
static unsigned long descriptions_kept;

/* items' whole descriptions kept, under workshop_lock: each of full taken
(left NULL), the caller frees what is left */
static void descriptions_keep(const struct workshop_browser_item *items, char **full, int count)
{
	int index, slot;

	for (index = 0; index < count; index++)
	{
		int oldest = 0;

		if (!full[index] || !items[index].id[0])
			continue;
		for (slot = 0; slot < DESCRIPTION_STORE; slot++)
		{
			if (!strcmp(descriptions[slot].id, items[index].id) || !descriptions[slot].text)
				break;
			if (descriptions[slot].kept < descriptions[oldest].kept)
				oldest = slot;
		}
		if (slot == DESCRIPTION_STORE)
			slot = oldest;
		free(descriptions[slot].text);
		snprintf(descriptions[slot].id, sizeof(descriptions[slot].id), "%s", items[index].id);
		descriptions[slot].text = full[index];
		descriptions[slot].kept = ++descriptions_kept;
		full[index] = NULL;
	}
}
#endif

int workshop_browser_description(const char *id, char *out, int size)
{
	int slot, found = 0;

	if (!id || !id[0] || !out || size <= 0)
		return 0;
	pthread_mutex_lock(&workshop_lock);
	for (slot = 0; slot < DESCRIPTION_STORE && !found; slot++)
	{
		if (descriptions[slot].text && !strcmp(descriptions[slot].id, id))
		{
			snprintf(out, (size_t)size, "%s", descriptions[slot].text);
			found = 1;
		}
	}
	pthread_mutex_unlock(&workshop_lock);
	return found;
}

/* ---------- Steam's details */

#ifdef HALO_GAME_BROWSER
static void *details_thread(void *context)
{
	char *body = context, *response = malloc(DETAILS_DOCUMENT + 1);
	static struct workshop_browser_item found[DETAILS_BATCH];
	char *full[DETAILS_BATCH], error[128];
	int status = 0, count = -1, index;

	error[0] = 0;
	if (response)
	{
		status = steam_request_as(DETAILS_URL, body, "application/x-www-form-urlencoded",
			build_identity_user_agent(), response, DETAILS_DOCUMENT + 1, error, sizeof(error));
		if (status == 200)
			count = workshop_browser_read_details_full(response, (int)strlen(response), found, DETAILS_BATCH, full);
	}
	if (count < 0)
		platform_log("Workshop: Steam's item details could not be read (HTTP %d)", status);
	pthread_mutex_lock(&workshop_lock);
	workshop.details_status = status;
	workshop.details_retry_after = retry_backoff_after(error);
	workshop.details_answer_count = count;
	if (count > 0)
	{
		memcpy(workshop.details_answer, found, sizeof(found[0]) * (size_t)count);
		descriptions_keep(found, full, count);
	}
	workshop.details_answered = 1;
	workshop.details_fetching = 0;
	pthread_mutex_unlock(&workshop_lock);
	for (index = 0; index < count; index++)
		free(full[index]);
	free(response);
	free(body);
	return NULL;
}
#endif

static struct details_entry *details_find(const char *id)
{
	int index;

	for (index = 0; index < workshop.details_count; index++)
	{
		if (!strcmp(workshop.details[index].id, id))
			return &workshop.details[index];
	}
	return NULL;
}

/* what Steam said of an item, put on its page where the page lacks it */
static void details_apply(struct workshop_browser_item *item)
{
	struct details_entry *entry = details_find(item->id);

	if (!entry || !entry->filled)
		return;
	if (!item->description[0])
		snprintf(item->description, sizeof(item->description), "%s", entry->item.description);
	if (item->size < 0)
		item->size = entry->item.size;
	if (!item->updated)
		item->updated = entry->item.updated;
	if (item->local || !strcmp(item->kind, "item"))
		snprintf(item->kind, sizeof(item->kind), "%s", entry->item.kind);
	if (item->local && entry->item.title[0])
		snprintf(item->title, sizeof(item->title), "%s", entry->item.title);
	if (!item->preview_url[0])
		snprintf(item->preview_url, sizeof(item->preview_url), "%s", entry->item.preview_url);
	if (!item->tags)
		item->tags = entry->item.tags;
	if (!item->games)
		item->games = entry->item.games;
	if (!item->creator[0])
		snprintf(item->creator, sizeof(item->creator), "%s", entry->item.creator);
}

/* ---------- the creators' names */

static int author_find(const char *creator)
{
	int index;

	for (index = 0; creator[0] && index < workshop.author_count; index++)
	{
		if (!strcmp(workshop.authors[index].creator, creator))
			return index;
	}
	return -1;
}

/* a creator's name kept (the oldest let go once full) */
static void author_put(const char *creator, const char *name, int asked)
{
	int index = author_find(creator);

	if (!workshop_browser_id_valid(creator))
		return;
	if (index < 0)
	{
		if (workshop.author_count < AUTHOR_CACHE)
			index = workshop.author_count++;
		else
		{
			index = workshop.author_next;
			workshop.author_next = (workshop.author_next + 1) % AUTHOR_CACHE;
		}
		memset(&workshop.authors[index], 0, sizeof(workshop.authors[index]));
		snprintf(workshop.authors[index].creator, sizeof(workshop.authors[index].creator), "%s", creator);
	}
	if (name && name[0])
		snprintf(workshop.authors[index].name, sizeof(workshop.authors[index].name), "%s", name);
	workshop.authors[index].asked |= asked;
}

/* the name of the item's creator, where it is known */
static void author_apply(struct workshop_browser_item *item)
{
	int index;

	if (item->setup || item->author[0] || (index = author_find(item->creator)) < 0 || !workshop.authors[index].name[0])
		return;
	snprintf(item->author, sizeof(item->author), "%s", workshop.authors[index].name);
}

#ifdef HALO_GAME_BROWSER
static void *profile_thread(void *context)
{
	char *creator = context, url[128], error[128], name[WORKSHOP_BROWSER_AUTHOR_SIZE];
	char *response = malloc(PROFILE_DOCUMENT + 1);
	int status = 0;

	error[0] = name[0] = 0;
	snprintf(url, sizeof(url), PROFILE_URL, creator);
	if (response)
	{
		status = steam_request_as(url, NULL, NULL, build_identity_user_agent(), response, PROFILE_DOCUMENT + 1,
			error, sizeof(error));
		if (status == 200 && !workshop_browser_read_profile_name(response, (int)strlen(response), name, sizeof(name)))
			name[0] = 0;
	}
	pthread_mutex_lock(&workshop_lock);
	snprintf(workshop.profile_creator, sizeof(workshop.profile_creator), "%s", creator);
	snprintf(workshop.profile_name, sizeof(workshop.profile_name), "%s", name);
	workshop.profile_status = status;
	workshop.profile_retry_after = retry_backoff_after(error);
	workshop.profile_answered = 1;
	workshop.profile_fetching = 0;
	pthread_mutex_unlock(&workshop_lock);
	free(response);
	free(creator);
	return NULL;
}
#endif

/* the answer taken in, and the next creator without a name asked for: one
at a time, PROFILE_GAP apart, never on the main thread, each once a run
(once answered: no answer, a busy Steam's 429 or a 5xx asked again after
the wait) */
static void profile_step(void)
{
	int index;

	pthread_mutex_lock(&workshop_lock);
	if (workshop.profile_answered)
	{
		workshop.profile_answered = 0;
		if (workshop.profile_status == 200)
			retry_backoff_answered(&workshop.profile_retry);
		else
			retry_backoff_failed(&workshop.profile_retry, system_milliseconds(), workshop.profile_status,
				workshop.profile_retry_after);
		{
			int again = workshop.profile_status == 0 || workshop.profile_status == 429 ||
				workshop.profile_status >= 500;

			author_put(workshop.profile_creator, workshop.profile_name, !again);
			if (again && (index = author_find(workshop.profile_creator)) >= 0)
				workshop.authors[index].asked = 0;
		}
		for (index = 0; index < workshop.count; index++)
			author_apply(&workshop.items[index]);
	}
	if (workshop.profile_fetching)
	{
		pthread_mutex_unlock(&workshop_lock);
		return;
	}
	pthread_mutex_unlock(&workshop_lock);
#ifdef HALO_GAME_BROWSER
	if (config_boolean("debug.workshop_no_steam") || !retry_backoff_ready(&workshop.profile_retry, system_milliseconds()) ||
		(workshop.profile_time && system_milliseconds() - workshop.profile_time < PROFILE_GAP))
	{
		return;
	}
	for (index = 0; index < workshop.count; index++)
	{
		struct workshop_browser_item *item = &workshop.items[index];
		int known = author_find(item->creator);
		pthread_t thread;
		char *creator;

		if (item->setup || item->author[0] || !workshop_browser_id_valid(item->creator) ||
			(known >= 0 && (workshop.authors[known].asked || workshop.authors[known].name[0])))
		{
			/* (a name known since: put on the item, nothing asked) */
			if (known >= 0 && !item->author[0])
				author_apply(item);
			continue;
		}
		if (!(creator = malloc(strlen(item->creator) + 1)))
			return;
		author_put(item->creator, NULL, 1);
		workshop.profile_time = system_milliseconds();
		strcpy(creator, item->creator);
		pthread_mutex_lock(&workshop_lock);
		workshop.profile_fetching = 1;
		pthread_mutex_unlock(&workshop_lock);
		if (pthread_create(&thread, NULL, profile_thread, creator) == 0)
			pthread_detach(thread);
		else
		{
			free(creator);
			pthread_mutex_lock(&workshop_lock);
			workshop.profile_fetching = 0;
			pthread_mutex_unlock(&workshop_lock);
			/* (not asked after all: asked on a later step) */
			if ((known = author_find(item->creator)) >= 0)
				workshop.authors[known].asked = 0;
		}
		return;
	}
#endif
}

/* ---------- pictures */

enum
{
	PREVIEW_FILE_LARGEST = 8 * 1024 * 1024,
	/* a download's whole time */
	PREVIEW_DEADLINE = 20000,
	/* the overlay's serials of the pictures (ui_overlay_picture) */
	PREVIEW_SERIAL_BASE = 0x57000000,
};

/* why a picture wasn't had (failure_say) */
struct preview_failure
{
	char why[64];
	int transient, status;
	long retry_after;
};

static struct
{
	/* the thread's: asked for, and its answer (the pixels, else why not) */
	int busy;
	int done;
	char id[WORKSHOP_BROWSER_ID_SIZE];
	unsigned char *pixels;
	int width, height;
	struct preview_failure failure;
	/* the main thread's: the pictures kept, so that an item gone back to
	shows its picture again, and the items whose picture failed */
	struct preview_cache cache;
	/* counted up each time the list or Steam's details change (an item
	waiting on them for its picture's address looked at again then) */
	unsigned long changes;
} preview;

struct preview_job
{
	char id[WORKSHOP_BROWSER_ID_SIZE];
	/* (no address known: Steam's details asked for it first) */
	int ask_details;
	char url[200];
	char local[STEAM_WORKSHOP_PATH_SIZE];
	char cache[STEAM_WORKSHOP_PATH_SIZE];
};

static unsigned char *file_read(const char *path, int *size)
{
	FILE *file = fopen(path, "rb");
	unsigned char *data;
	long length;

	*size = 0;
	if (!file)
		return NULL;
	data = malloc(PREVIEW_FILE_LARGEST + 1);
	length = data ? (long)fread(data, 1, PREVIEW_FILE_LARGEST + 1, file) : 0;
	fclose(file);
	if (length <= 0 || length > PREVIEW_FILE_LARGEST)
	{
		free(data);
		return NULL;
	}
	*size = (int)length;
	return data;
}

/* (a picture's first bytes: PNG or JPEG, nothing else is decoded) */
static int picture_bytes(const unsigned char *data, int size)
{
	return size > 8 && ((data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') ||
		(data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF));
}

/* why a picture wasn't had: its words for debug.txt (never an address:
Steam's are Steam's to give), and whether to ask again after a wait (no
answer, a busy host: retry_backoff.h's, its Retry-After honored) or never
this run (404, too large, not a picture) */
static void failure_say(struct preview_failure *failure, int transient, int status, long retry_after,
	const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(failure->why, sizeof(failure->why), format, arguments);
	va_end(arguments);
	failure->transient = transient;
	failure->status = status;
	failure->retry_after = retry_after;
}

/* a kept file's picture (the item's own, or the cache's): NULL when it
isn't there or isn't a PNG or JPEG, so that the next place is tried */
static unsigned char *picture_file(const char *path, int *size, struct preview_failure *failure)
{
	unsigned char *data = path[0] ? file_read(path, size) : NULL;

	if (data && !picture_bytes(data, *size))
	{
		failure_say(failure, 0, 0, 0, "a kept file is not a PNG or JPEG");
		free(data);
		data = NULL;
		*size = 0;
	}
	return data;
}

#ifdef HALO_GAME_BROWSER
/* Steam's picture; why not in failure */
static unsigned char *download(const char *url, int *size, struct preview_failure *failure)
{
	unsigned char *data;
	int status = 0, length = -1, handle, got, ended;
	unsigned long started;
	char error[128];

	*size = 0;
	error[0] = 0;
	handle = steam_download_open(url, build_identity_user_agent(), &status, &length, error, sizeof(error));
	if (!handle)
	{
		long after = retry_backoff_after(error);

		if (status)
			failure_say(failure, preview_cache_transient(status), status, after,
				"Steam's picture host answered HTTP %d", status);
		else
			failure_say(failure, 1, 0, after, "no answer from Steam's picture host");
		return NULL;
	}
	posix_browser_download_deadline(handle, PREVIEW_DEADLINE);
	started = system_milliseconds();
	data = length <= PREVIEW_FILE_LARGEST ? malloc(PREVIEW_FILE_LARGEST + 1) : NULL;
	got = 0;
	while (data && (got = posix_browser_download_read(handle, data + *size, PREVIEW_FILE_LARGEST + 1 - *size)) > 0)
	{
		*size += got;
		if (*size > PREVIEW_FILE_LARGEST)
			break;
	}
	posix_browser_download_close(handle);
	/* (the deadline passed, or a read failed: cut off, not a bad picture) */
	ended = data ? preview_cache_download(length, *size, got < 0 || system_milliseconds() - started >= PREVIEW_DEADLINE,
		PREVIEW_FILE_LARGEST, picture_bytes(data, *size)) : PREVIEW_DOWNLOAD_CUT;
	if (ended != PREVIEW_DOWNLOAD_WHOLE)
	{
		if (ended == PREVIEW_DOWNLOAD_TOO_LARGE)
			failure_say(failure, 0, status, 0, "larger than %d MB", PREVIEW_FILE_LARGEST >> 20);
		else if (!data)
			failure_say(failure, 1, status, 0, "out of memory");
		else if (ended == PREVIEW_DOWNLOAD_CUT)
			failure_say(failure, 1, 0, 0, "the download was cut off (%d of %d bytes)", *size, length);
		else
			failure_say(failure, 0, status, 0, "not a PNG or JPEG (%d bytes)", *size);
		free(data);
		*size = 0;
		return NULL;
	}
	return data;
}
#endif

/* RGBA pixels made at most WORKSHOP_BROWSER_PREVIEW_WIDTH wide and as high
(box filter): no larger than the picture boxes show on a 4K or Retina
window, about 2.3 MB at most */
static unsigned char *shrink(const unsigned char *pixels, int width, int height, int *out_width, int *out_height)
{
	int step = (width + WORKSHOP_BROWSER_PREVIEW_WIDTH - 1) / WORKSHOP_BROWSER_PREVIEW_WIDTH, x, y;
	int high = (height + WORKSHOP_BROWSER_PREVIEW_WIDTH - 1) / WORKSHOP_BROWSER_PREVIEW_WIDTH;
	unsigned char *out;

	if (step < high)
		step = high;
	if (step < 1)
		step = 1;
	*out_width = width / step;
	*out_height = height / step;
	if (*out_width < 1 || *out_height < 1 || !(out = malloc((size_t)*out_width * (size_t)*out_height * 4)))
		return NULL;
	for (y = 0; y < *out_height; y++)
	{
		for (x = 0; x < *out_width; x++)
		{
			unsigned sum[4] = { 0, 0, 0, 0 };
			int dx, dy, channel;

			for (dy = 0; dy < step; dy++)
			{
				const unsigned char *row = pixels + ((size_t)(y * step + dy) * (size_t)width + (size_t)(x * step)) * 4;

				for (dx = 0; dx < step * 4; dx++)
					sum[dx & 3] += row[dx];
			}
			for (channel = 0; channel < 4; channel++)
				out[((size_t)y * (size_t)*out_width + (size_t)x) * 4 + (size_t)channel] =
					(unsigned char)(sum[channel] / (unsigned)(step * step));
		}
	}
	return out;
}

/* a picture's bytes decoded (and let go of); why not in failure */
static unsigned char *picture_decode(unsigned char *data, int size, int *width, int *height,
	struct preview_failure *failure)
{
	/* (the pictures' decoder, posix_ui_font.c, is the game browser's: none
	without it, as workshop_browser_cached_picture) */
#ifdef HALO_GAME_BROWSER
	unsigned char *pixels = data ? posix_ui_image_decode(data, size, width, height) : NULL;
#else
	unsigned char *pixels = NULL;
#endif

	if (data && !pixels)
		failure_say(failure, 0, 0, 0, "it couldn't be decoded (%d bytes)", size);
	free(data);
	return pixels;
}

static void *preview_thread(void *context)
{
	struct preview_job *job = context;
	unsigned char *data, *pixels = NULL, *small = NULL;
	int size = 0, width = 0, height = 0, small_width = 0, small_height = 0;
	struct preview_failure failure;
#ifdef HALO_GAME_BROWSER
	char sized[256];
#endif

	memset(&failure, 0, sizeof(failure));
	/* (the item's own picture first, then the cache, then Steam's: one that
	can't be read or decoded leaves it to the next) */
	data = picture_file(job->local, &size, &failure);
	pixels = picture_decode(data, size, &width, &height, &failure);
	if (!pixels)
	{
		data = picture_file(job->cache, &size, &failure);
		pixels = picture_decode(data, size, &width, &height, &failure);
	}
#ifdef HALO_GAME_BROWSER
	/* (an item the list hasn't shown: its picture's address from Steam's details) */
	if (!pixels && !job->url[0] && job->ask_details)
	{
		struct workshop_browser_item found;
		char *answer = malloc(DETAILS_DOCUMENT + 1), form[96], error[128];
		int status = 0;

		error[0] = 0;
		snprintf(form, sizeof(form), "itemcount=1&publishedfileids%%5B0%%5D=%s", job->id);
		if (answer)
			status = steam_request_as(DETAILS_URL, form, "application/x-www-form-urlencoded",
				build_identity_user_agent(), answer, DETAILS_DOCUMENT + 1, error, sizeof(error));
		if (status == 200 && workshop_browser_read_details(answer, (int)strlen(answer), &found, 1) == 1 &&
			!strncmp(found.preview_url, "https://", 8))
		{
			snprintf(job->url, sizeof(job->url), "%s", found.preview_url);
		}
		else if (status == 200)
			failure_say(&failure, 0, status, 0, "Steam's details have no picture for it");
		else
			failure_say(&failure, !answer || preview_cache_transient(status), status, retry_backoff_after(error),
				"Steam's details didn't come (HTTP %d)", status);
		free(answer);
	}
	data = NULL;
	/* (Steam's picture host asked for it at the size it is shown: the
	pictures larger than the decoder takes come too) */
	if (job->url[0] && !workshop_browser_picture_url(job->url, sized, sizeof(sized)))
		snprintf(sized, sizeof(sized), "%s", job->url);
	if (!pixels && job->url[0] && !(data = download(sized, &size, &failure)) && failure.transient && job->cache[0])
	{
		/* (cut off or no answer: nothing half kept, the next try starts clean) */
		remove(job->cache);
	}
	if (!pixels && job->url[0] && data)
	{
		/* (kept in the cache only once it decodes) */
		pixels = posix_ui_image_decode(data, size, &width, &height);
		if (!pixels)
			failure_say(&failure, 0, 0, 0, "Steam's picture couldn't be decoded (%d bytes)", size);
		else if (job->cache[0])
		{
			FILE *file = fopen(job->cache, "wb");

			if (file)
			{
				fwrite(data, 1, (size_t)size, file);
				fclose(file);
			}
		}
		free(data);
	}
#endif
	if (!pixels && !failure.why[0])
		failure_say(&failure, 0, 0, 0, "none kept and no address to fetch it from");
	if (pixels)
	{
		small = shrink(pixels, width, height, &small_width, &small_height);
		if (!small)
			failure_say(&failure, 1, 0, 0, "out of memory (%dx%d)", width, height);
#ifdef HALO_GAME_BROWSER
		posix_ui_image_free(pixels);
#endif
	}
	pthread_mutex_lock(&workshop_lock);
	snprintf(preview.id, sizeof(preview.id), "%s", job->id);
	preview.pixels = small;
	preview.width = small_width;
	preview.height = small_height;
	preview.failure = failure;
	preview.done = 1;
	preview.busy = 0;
	pthread_mutex_unlock(&workshop_lock);
	free(job);
	return NULL;
}

/* the thread's answer taken in: its picture kept, or the item remembered as
having none (for good, or until its wait is over), with one line in
debug.txt saying why (main thread) */
static void preview_take(void)
{
	char id[WORKSHOP_BROWSER_ID_SIZE] = "";
	struct preview_failure failure;
	unsigned char *pixels = NULL;
	int width = 0, height = 0, done;

	pthread_mutex_lock(&workshop_lock);
	done = preview.done;
	if (done)
	{
		preview.done = 0;
		snprintf(id, sizeof(id), "%s", preview.id);
		failure = preview.failure;
		pixels = preview.pixels;
		width = preview.width;
		height = preview.height;
		preview.pixels = NULL;
	}
	pthread_mutex_unlock(&workshop_lock);
	if (!done)
		return;
	if (pixels)
		preview_cache_put(&preview.cache, id, pixels, width, height);
	else
	{
		preview_cache_fail(&preview.cache, id, system_milliseconds(), !failure.transient, failure.status,
			failure.retry_after);
		platform_log("Workshop: item %s's picture couldn't be shown: %s%s", id, failure.why,
			failure.transient ? " (asked again later)" : "");
	}
}

/* a kept picture of the item, as workshop_browser_preview gives it */
static const unsigned char *preview_kept(const char *id, int *width, int *height, int *serial)
{
	const unsigned char *pixels = preview_cache_get(&preview.cache, id, width, height, serial);

	if (pixels)
		*serial += PREVIEW_SERIAL_BASE;
	return pixels;
}

/* the job on its thread (one at a time) */
static void preview_start(struct preview_job *job)
{
	pthread_t thread;

	preview.busy = 1;
	if (pthread_create(&thread, NULL, preview_thread, job) == 0)
		pthread_detach(thread);
	else
	{
		preview.busy = 0;
		free(job);
	}
}

static int file_there(const char *path)
{
	FILE *file = path[0] ? fopen(path, "rb") : NULL;

	if (!file)
		return 0;
	fclose(file);
	return 1;
}

/* an installed item's own picture: its first map's thumbnail */
static int local_preview(const char *id, char *path, int size)
{
	int index, count = steam_workshop_count();

	for (index = 0; index < count; index++)
	{
		const struct steam_workshop_map *map = steam_workshop_map(index);

		if (map && !strcmp(map->item_id, id) && map->preview[0])
			return snprintf(path, (size_t)size, "%s", map->preview) < size;
	}
	return 0;
}

const unsigned char *workshop_browser_preview(int index, int *width, int *height, int *serial)
{
#if defined(HALO_ANDROID) && !defined(HALO_PORT_ANDROID_STEAM)
	(void)index; (void)width; (void)height; (void)serial;
	return NULL;
#else
	const struct workshop_browser_item *item = workshop_browser_item(index);
	const unsigned char *kept;
	struct preview_job *job;

	if (!item || item->setup)
		return NULL;
	preview_take();
	if ((kept = preview_kept(item->id, width, height, serial)) != NULL)
		return kept;
	/* (one at a time; a failed item only once its wait is over, never when
	it failed for good; one waiting on Steam's details once they changed) */
	if (preview.busy || !preview_cache_ready(&preview.cache, item->id, system_milliseconds()) ||
		preview_cache_waiting(&preview.cache, item->id, preview.changes) ||
		!(job = calloc(1, sizeof(*job))))
	{
		return NULL;
	}
	snprintf(job->id, sizeof(job->id), "%s", item->id);
	if (item->state == WORKSHOP_ITEM_INSTALLED)
		local_preview(item->id, job->local, sizeof(job->local));
	if (!config_boolean("debug.workshop_no_steam"))
		snprintf(job->url, sizeof(job->url), "%s", item->preview_url);
	{
		const char *save = platform_save_root();
		char folder[STEAM_WORKSHOP_PATH_SIZE];

		if (save && snprintf(folder, sizeof(folder), "%s/cache", save) < (int)sizeof(folder))
		{
			posix_make_directory(folder);
			if (snprintf(folder, sizeof(folder), "%s/cache/workshop", save) < (int)sizeof(folder))
			{
				posix_make_directory(folder);
				snprintf(job->cache, sizeof(job->cache), "%s/%s-%lld.picture", folder, item->id, item->updated);
			}
		}
	}
	/* (nowhere to get it from yet: asked for once Steam's details give its
	address, unless they came without one) */
	if (!job->local[0] && !job->url[0] && !file_there(job->cache))
	{
		struct details_entry *entry = details_find(item->id);
		int coming = !config_boolean("debug.workshop_no_steam") &&
			(entry ? !entry->answered : !(item->description[0] && item->size >= 0));

		free(job);
		if (coming)
		{
			preview_cache_wait(&preview.cache, item->id, preview.changes);
		}
		else
		{
			preview_cache_fail(&preview.cache, item->id, system_milliseconds(), 1, 0, 0);
			platform_log("Workshop: item %s's picture couldn't be shown: Steam gave no address for it", item->id);
		}
		return NULL;
	}
	preview_start(job);
	return NULL;
#endif
}

/* the picture of any Workshop item, by its id (a game's MCC map, mcc_maps\<id>\<map>, in Online
Games): its own installed picture, else the one kept in the cache, else Steam's (its details asked
for, then the picture, kept in the cache): one at a time, a failed id again only once its wait is over. RGBA
pixels as workshop_browser_preview's; NULL until there is one */
const unsigned char *workshop_browser_picture_of(const char *id, int *width, int *height, int *serial)
{
#if defined(HALO_ANDROID) && !defined(HALO_PORT_ANDROID_STEAM)
	(void)id; (void)width; (void)height; (void)serial;
	return NULL;
#else
	const unsigned char *kept;
	struct preview_job *job;
	const char *save = platform_save_root();
	char folder[STEAM_WORKSHOP_PATH_SIZE], name[256];

	if (!workshop_browser_id_valid(id))
		return NULL;
	preview_take();
	if ((kept = preview_kept(id, width, height, serial)) != NULL)
		return kept;
	if (preview.busy || !preview_cache_ready(&preview.cache, id, system_milliseconds()) ||
		!(job = calloc(1, sizeof(*job))))
	{
		return NULL;
	}
	snprintf(job->id, sizeof(job->id), "%s", id);
	local_preview(id, job->local, sizeof(job->local));
	{
		struct details_entry *known = details_find(id);

		if (known && known->filled)
			snprintf(job->url, sizeof(job->url), "%s", known->item.preview_url);
	}
	job->ask_details = !job->url[0] && !config_boolean("debug.workshop_no_steam");
	if (save && snprintf(folder, sizeof(folder), "%s/cache/workshop", save) < (int)sizeof(folder))
	{
		void *directory;

		/* (any picture of the item's kept, else a new one under its id) */
		if ((directory = posix_directory_open(folder)) != NULL)
		{
			size_t length = strlen(id);

			while (!job->cache[0] && posix_directory_next(directory, name, sizeof(name)))
			{
				if (!strncmp(name, id, length) && name[length] == '-' && strstr(name, ".picture"))
					snprintf(job->cache, sizeof(job->cache), "%s/%s", folder, name);
			}
			posix_directory_close(directory);
		}
		if (!job->cache[0])
		{
			char cache_folder[STEAM_WORKSHOP_PATH_SIZE];

			if (snprintf(cache_folder, sizeof(cache_folder), "%s/cache", save) < (int)sizeof(cache_folder))
				posix_make_directory(cache_folder);
			posix_make_directory(folder);
			snprintf(job->cache, sizeof(job->cache), "%s/%s-0.picture", folder, id);
		}
	}
	preview_start(job);
	return NULL;
#endif
}

/* the answer taken in, and the next ids without details asked for */
static void details_step(void)
{
	int index, count = 0;

	pthread_mutex_lock(&workshop_lock);
	if (workshop.details_answered)
	{
		workshop.details_answered = 0;
		preview.changes++;
		/* (failed: asked again only after a wait, 2 s doubling to a minute) */
		if (workshop.details_answer_count < 0)
			retry_backoff_failed(&workshop.details_retry, system_milliseconds(), workshop.details_status,
				workshop.details_retry_after);
		else
			retry_backoff_answered(&workshop.details_retry);
		for (index = 0; index < workshop.details_asked_count; index++)
		{
			struct details_entry *entry = details_find(workshop.details_asked[index]);
			int other;

			if (!entry)
				continue;
			/* (a failed request: asked again on the next open) */
			if (workshop.details_answer_count < 0)
			{
				entry->id[0] = 0;
				continue;
			}
			entry->answered = 1;
			for (other = 0; other < workshop.details_answer_count; other++)
			{
				if (!strcmp(workshop.details_answer[other].id, entry->id))
				{
					entry->item = workshop.details_answer[other];
					entry->filled = 1;
				}
			}
		}
		for (index = 0; index < workshop.count; index++)
		{
			details_apply(&workshop.items[index]);
			author_apply(&workshop.items[index]);
		}
	}
	if (workshop.details_fetching)
	{
		pthread_mutex_unlock(&workshop_lock);
		return;
	}
	pthread_mutex_unlock(&workshop_lock);
#ifdef HALO_GAME_BROWSER
	{
		char *body;
		int length;
		size_t size;

		if (config_boolean("debug.workshop_no_steam") || !retry_backoff_ready(&workshop.details_retry,
			system_milliseconds()))
		{
			return;
		}
		for (index = 0; index < workshop.count && count < DETAILS_BATCH; index++)
		{
			struct workshop_browser_item *item = &workshop.items[index];
			struct details_entry *entry;

			if (item->setup || !workshop_browser_id_valid(item->id) || (item->description[0] && item->size >= 0))
				continue;
			if ((entry = details_find(item->id)) != NULL)
				continue;
			/* (the cache full: its first empty slot, else nothing more asked) */
			for (entry = NULL, length = 0; length < workshop.details_count && workshop.details[length].id[0]; length++)
				;
			if (length < workshop.details_count)
				entry = &workshop.details[length];
			else if (workshop.details_count < DETAILS_CACHE)
				entry = &workshop.details[workshop.details_count++];
			if (!entry)
				break;
			memset(entry, 0, sizeof(*entry));
			snprintf(entry->id, sizeof(entry->id), "%s", item->id);
			snprintf(workshop.details_asked[count++], WORKSHOP_BROWSER_ID_SIZE, "%s", item->id);
		}
		if (!count)
			return;
		size = 64 + (size_t)count * (WORKSHOP_BROWSER_ID_SIZE + 32);
		body = malloc(size);
		if (!body)
			return;
		length = snprintf(body, size, "itemcount=%d", count);
		for (index = 0; index < count; index++)
			length += snprintf(body + length, size - (size_t)length, "&publishedfileids%%5B%d%%5D=%s", index,
				workshop.details_asked[index]);
		pthread_mutex_lock(&workshop_lock);
		workshop.details_asked_count = count;
		workshop.details_fetching = 1;
		pthread_mutex_unlock(&workshop_lock);
		{
			pthread_t thread;

			if (pthread_create(&thread, NULL, details_thread, body) == 0)
				pthread_detach(thread);
			else
			{
				free(body);
				pthread_mutex_lock(&workshop_lock);
				workshop.details_fetching = 0;
				pthread_mutex_unlock(&workshop_lock);
			}
		}
	}
#else
	(void)count;
#endif
}

/* ---------- Steam's public browse page */

#ifdef HALO_GAME_BROWSER
static void *web_thread(void *context)
{
	char *url = context;
	static struct workshop_browser_item found[BROWSE_PAGE_ITEMS];
	static char ids[BROWSE_PAGE_ITEMS][WORKSHOP_BROWSER_ID_SIZE];
	static struct workshop_browser_author authors[BROWSE_PAGE_ITEMS];
	char *full[BROWSE_PAGE_ITEMS] = {NULL};
	char *response = malloc(BROWSE_PAGE_DOCUMENT + 1), *body = NULL, error[128];
	int status = 0, count = -1, id_count = 0, author_count = 0, pages = 0, total = 0, index, length;
	size_t size;

	error[0] = 0;
	if (response)
		status = steam_request_as(url, NULL, NULL, build_identity_user_agent(), response,
			BROWSE_PAGE_DOCUMENT + 1, error, sizeof(error));
	if (status == 200)
	{
		id_count = workshop_browser_read_browse_ids(response, (int)strlen(response), ids, BROWSE_PAGE_ITEMS);
		/* (who made each: the page's own list names them; and how many pages
		its search has) */
		author_count = workshop_browser_read_browse_authors(response, (int)strlen(response), authors, BROWSE_PAGE_ITEMS);
		workshop_browser_read_browse_pages(response, (int)strlen(response), &pages, &total);
	}
	if (status == 200 && !id_count)
		platform_log("Workshop: Steam's browse page had no items (%d bytes)", response ? (int)strlen(response) : 0);
	/* (no item on a page without a search: not Steam's list after all, a
	busy page or another one; the list kept) */
	if (status == 200 && id_count == 0 && strstr(url, "searchtext="))
		count = 0;
	size = 64 + (size_t)id_count * (WORKSHOP_BROWSER_ID_SIZE + 32);
	if (id_count > 0 && (body = malloc(size)) != NULL)
	{
		length = snprintf(body, size, "itemcount=%d", id_count);
		for (index = 0; index < id_count; index++)
			length += snprintf(body + length, size - (size_t)length, "&publishedfileids%%5B%d%%5D=%s", index, ids[index]);
		status = steam_request_as(DETAILS_URL, body, "application/x-www-form-urlencoded",
			build_identity_user_agent(), response, BROWSE_PAGE_DOCUMENT + 1, error, sizeof(error));
		if (status == 200)
			count = workshop_browser_read_details_full(response, (int)strlen(response), found, BROWSE_PAGE_ITEMS,
				full);
	}
	for (index = 0; index < count; index++)
	{
		int author;

		for (author = 0; author < author_count; author++)
		{
			if (!strcmp(authors[author].id, found[index].id) && authors[author].name[0])
				snprintf(found[index].author, sizeof(found[index].author), "%s", authors[author].name);
		}
	}
	/* (Steam's "too many requests": -2, held off a while) */
	if (status == 429)
		count = -2;
	platform_log("Workshop: Steam's browse page: %d items (HTTP %d)", count, status);
	pthread_mutex_lock(&workshop_lock);
	workshop.web_status = status;
	workshop.web_retry_after = retry_backoff_after(error);
	workshop.answer_count = count;
	if (count > 0)
	{
		memcpy(workshop.answer, found, sizeof(found[0]) * (size_t)count);
		descriptions_keep(found, full, count);
	}
	workshop.answer_pages = pages;
	workshop.answer_author_count = author_count;
	if (author_count > 0)
		memcpy(workshop.answer_authors, authors, sizeof(authors[0]) * (size_t)author_count);
	workshop.answered = 1;
	workshop.web_answer = 1;
	workshop.fetching = 0;
	pthread_mutex_unlock(&workshop_lock);
	/* (what wasn't kept: Steam's 429 after all, or a page cut short) */
	for (index = 0; index < BROWSE_PAGE_ITEMS; index++)
		free(full[index]);
	free(body);
	free(response);
	free(url);
	return NULL;
}
#endif

/* the browse page's address for the sort and the search (Steam's own words:
trend, mostrecent, toprated, lastupdated; searchtext) */
static void web_url_make(void)
{
	static const char *const sorts[] = { "trend", "mostrecent", "toprated", "lastupdated", "trend" };
	const struct workshop_game_adapter *game = workshop_game_of(workshop_browser_game());
	int length = snprintf(workshop.web_url, sizeof(workshop.web_url), "%s%s%s%s%s&section=readytouseitems&p=%d&browsesort=%s",
		BROWSE_PAGE_URL, BROWSE_PAGE_TAG, game->tag, game->multiplayer_only ? BROWSE_PAGE_TAG : "",
		game->multiplayer_only ? "Multiplayer" : "", workshop.page > 0 ? workshop.page : 1, sorts[workshop.sort]);
	const unsigned char *c;

	if (workshop.search[0] && length < (int)sizeof(workshop.web_url) - 16)
	{
		length += snprintf(workshop.web_url + length, sizeof(workshop.web_url) - (size_t)length, "&searchtext=");
		for (c = (const unsigned char *)workshop.search; *c && length < (int)sizeof(workshop.web_url) - 4; c++)
		{
			if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9'))
				workshop.web_url[length++] = (char)*c;
			else if (*c == ' ')
				workshop.web_url[length++] = '+';
			else
				length += snprintf(workshop.web_url + length, 4, "%%%02X", *c);
		}
		workshop.web_url[length] = 0;
	}
}

/* the page asked for can't come now (it failed, or Steam holds us off): the
list's own page, sort and search back, as its items are, its heading saying
why (workshop_browser_list_why) */
static void shown_again(void)
{
	workshop.page = workshop.shown_page;
	workshop.sort = workshop.shown_sort;
	snprintf(workshop.search, sizeof(workshop.search), "%s", workshop.shown_search);
	web_url_make();
	workshop.awaiting = 0;
	workshop.kept_failed = 1;
	workshop.status = WORKSHOP_LIST_LOADED;
}

/* the list from Steam's public browse page: once, then kept ten minutes,
and not while Steam holds us off */
static void web_ask(void)
{
	unsigned long now = system_milliseconds();

#ifdef HALO_GAME_BROWSER
	pthread_t thread;

	web_url_make();
	/* (another page than the list's: its items hidden until it comes) */
	workshop.awaiting = strcmp(workshop.web_url, workshop.shown_url) != 0;
	/* (a page seen in the last ten minutes: taken as it was) */
	{
		int slot;

		for (slot = 0; slot < PAGE_CACHE; slot++)
		{
			if (workshop.pages[slot].time && now - workshop.pages[slot].time < BROWSE_KEEP &&
				!strcmp(workshop.pages[slot].url, workshop.web_url) && strcmp(workshop.web_url, workshop.web_fetched))
			{
				pthread_mutex_lock(&workshop_lock);
				if (!workshop.fetching)
				{
					workshop.answer_count = workshop.pages[slot].count;
					workshop.answer_pages = workshop.pages[slot].page_count;
					workshop.answer_author_count = 0;
					memcpy(workshop.answer, workshop.pages[slot].items,
						sizeof(workshop.answer[0]) * (size_t)workshop.pages[slot].count);
					workshop.answered = 1;
					workshop.web_answer = 1;
					snprintf(workshop.web_fetched, sizeof(workshop.web_fetched), "%s", workshop.web_url);
				}
				pthread_mutex_unlock(&workshop_lock);
				return;
			}
		}
	}
	if ((workshop.web_time && now - workshop.web_time < BROWSE_KEEP && !strcmp(workshop.web_url, workshop.web_fetched)) ||
		!retry_backoff_ready(&workshop.web_retry, now) ||
		config_boolean("debug.workshop_no_steam"))
	{
		int fetching;

		/* (the list's own page: as it was; another one not asked for now:
		the list's own kept, saying why; one on its way: left to come) */
		pthread_mutex_lock(&workshop_lock);
		fetching = workshop.fetching;
		pthread_mutex_unlock(&workshop_lock);
		if (fetching)
			return;
		if (workshop.awaiting && workshop.shown_url[0])
			shown_again();
		else if (workshop.status == WORKSHOP_LIST_LOADING || workshop.status == WORKSHOP_LIST_NOT_SET_UP)
			workshop.status = workshop.web_time ? WORKSHOP_LIST_LOADED : WORKSHOP_LIST_FAILED;
		return;
	}
	pthread_mutex_lock(&workshop_lock);
	if (workshop.fetching)
	{
		pthread_mutex_unlock(&workshop_lock);
		return;
	}
	workshop.fetching = 1;
	pthread_mutex_unlock(&workshop_lock);
	workshop.status = WORKSHOP_LIST_LOADING;
	snprintf(workshop.web_fetched, sizeof(workshop.web_fetched), "%s", workshop.web_url);
	{
		char *url = malloc(strlen(workshop.web_url) + 1);

		if (url)
		{
			strcpy(url, workshop.web_url);
			if (pthread_create(&thread, NULL, web_thread, url) == 0)
			{
				pthread_detach(thread);
				return;
			}
			free(url);
		}
	}
	pthread_mutex_lock(&workshop_lock);
	workshop.fetching = 0;
	pthread_mutex_unlock(&workshop_lock);
	workshop.status = WORKSHOP_LIST_FAILED;
#else
	(void)now;
	workshop.status = WORKSHOP_LIST_NOT_SET_UP;
#endif
}

/* ---------- the list */

#ifdef HALO_GAME_BROWSER
static void *fetch_thread(void *context)
{
	char *url = context, *response = malloc(WORKSHOP_BROWSER_MAXIMUM_DOCUMENT + 1);
	static struct workshop_browser_item items[WORKSHOP_BROWSER_MAXIMUM_ITEMS];
	char error[128];
	int status = 0, count = -1;

	error[0] = 0;
	if (response)
	{
		status = steam_request_as(url, NULL, NULL, build_identity_user_agent(), response,
			WORKSHOP_BROWSER_MAXIMUM_DOCUMENT + 1, error, sizeof(error));
		if (status == 200)
			count = workshop_browser_read_list(response, (int)strlen(response), items, WORKSHOP_BROWSER_MAXIMUM_ITEMS);
	}
	if (count < 0)
		platform_log("Workshop: the list could not be read (HTTP %d%s%s)", status, error[0] ? ": " : "", error);
	else
		platform_log("Workshop: %d items listed", count);
	pthread_mutex_lock(&workshop_lock);
	workshop.answer_count = count;
	if (count > 0)
		memcpy(workshop.answer, items, sizeof(items[0]) * (size_t)count);
	workshop.answered = 1;
	workshop.fetching = 0;
	pthread_mutex_unlock(&workshop_lock);
	free(response);
	free(url);
	return NULL;
}
#endif

static void list_ask(void)
{
	const char *setting = config_string("network.workshop_url");

	workshop.asked = 1;
	workshop.asked_time = system_milliseconds();
#ifdef HALO_GAME_BROWSER
	if (setting && (!strncmp(setting, "https://", 8) || !strncmp(setting, "http://", 7)))
	{
		pthread_t thread;
		char *url = malloc(strlen(setting) + 1);

		pthread_mutex_lock(&workshop_lock);
		if (workshop.fetching || !url)
		{
			pthread_mutex_unlock(&workshop_lock);
			free(url);
			return;
		}
		strcpy(url, setting);
		workshop.fetching = 1;
		pthread_mutex_unlock(&workshop_lock);
		workshop.status = WORKSHOP_LIST_LOADING;
		if (pthread_create(&thread, NULL, fetch_thread, url) == 0)
		{
			pthread_detach(thread);
			return;
		}
		pthread_mutex_lock(&workshop_lock);
		workshop.fetching = 0;
		pthread_mutex_unlock(&workshop_lock);
		free(url);
		workshop.status = WORKSHOP_LIST_FAILED;
		return;
	}
#else
	(void)setting;
#endif
	/* (no list of ours: Steam's public browse page, the same everywhere) */
	web_ask();
}


/* the thread's answer, kept with what this run knows of each item */
static void list_take(void)
{
	static struct workshop_browser_item before[WORKSHOP_BROWSER_MAXIMUM_ITEMS];
	int before_count = workshop.count, index, other;

	pthread_mutex_lock(&workshop_lock);
	if (!workshop.answered)
	{
		pthread_mutex_unlock(&workshop_lock);
		return;
	}
	workshop.answered = 0;
	if (workshop.web_answer)
	{
		workshop.web_answer = 0;
		preview.changes++;
		/* (the page's creators' names, kept for the installed items too) */
		for (index = 0; index < workshop.answer_author_count; index++)
			author_put(workshop.answer_authors[index].creator, workshop.answer_authors[index].name, 0);
		workshop.answer_author_count = 0;
		if (workshop.answer_count >= 0)
		{
			workshop.web_time = system_milliseconds();
			retry_backoff_answered(&workshop.web_retry);
		}
		else
		{
			/* (Steam's 429 without a Retry-After: left alone ten minutes, as before) */
			long after = workshop.web_retry_after;

			if (workshop.answer_count == -2 && !after)
				after = BROWSE_BACKOFF / 1000;
			retry_backoff_failed(&workshop.web_retry, system_milliseconds(), workshop.web_status, after);
		}
		/* (a failed answer for a page no longer asked for: the one asked for
		now asked, after the wait just set, never the player's newer choice
		undone) */
		if (workshop.answer_count < 0 && workshop.web_fetched[0] && strcmp(workshop.web_fetched, workshop.web_url))
		{
			pthread_mutex_unlock(&workshop_lock);
			web_ask();
			return;
		}
		/* (a failed page keeps the list it had, if any, under its own page,
		sort and search, the heading saying why) */
		if (workshop.answer_count < 0 && workshop.web_time && workshop.shown_url[0])
		{
			shown_again();
			pthread_mutex_unlock(&workshop_lock);
			return;
		}
	}
	memcpy(before, workshop.items, sizeof(before[0]) * (size_t)before_count);
	/* (a page of Steam's kept for the next ten minutes) */
	if (workshop.answer_count >= 0 && workshop.answer_count <= BROWSE_PAGE_ITEMS && workshop.web_fetched[0])
	{
		int slot, found = -1;

		for (slot = 0; slot < PAGE_CACHE; slot++)
		{
			if (!strcmp(workshop.pages[slot].url, workshop.web_fetched))
				found = slot;
		}
		if (found < 0)
		{
			found = workshop.page_next_slot;
			workshop.page_next_slot = (workshop.page_next_slot + 1) % PAGE_CACHE;
			snprintf(workshop.pages[found].url, sizeof(workshop.pages[found].url), "%s", workshop.web_fetched);
			workshop.pages[found].time = system_milliseconds();
		}
		workshop.pages[found].count = workshop.answer_count;
		workshop.pages[found].page_count = workshop.answer_pages;
		memcpy(workshop.pages[found].items, workshop.answer, sizeof(workshop.answer[0]) * (size_t)workshop.answer_count);
	}
	/* (an answer for a page no longer asked for: the player turned on, or
	changed the sort, while it came. Kept, and the one asked for now asked) */
	if (workshop.answer_count >= 0 && workshop.web_fetched[0] && strcmp(workshop.web_fetched, workshop.web_url))
	{
		pthread_mutex_unlock(&workshop_lock);
		web_ask();
		return;
	}
	if (workshop.answer_count >= 0)
	{
		workshop.count = workshop.answer_count;
		memcpy(workshop.items, workshop.answer, sizeof(workshop.items[0]) * (size_t)workshop.count);
		workshop.status = WORKSHOP_LIST_LOADED;
		snprintf(workshop.shown_url, sizeof(workshop.shown_url), "%s", workshop.web_fetched);
		workshop.shown_page = workshop_browser_page();
		workshop.shown_sort = workshop.sort;
		snprintf(workshop.shown_search, sizeof(workshop.shown_search), "%s", workshop.search);
		workshop.page_count = workshop.answer_pages;
		workshop.awaiting = 0;
		workshop.kept_failed = 0;
	}
	else
		workshop.status = WORKSHOP_LIST_FAILED;
	pthread_mutex_unlock(&workshop_lock);
	if (workshop.status != WORKSHOP_LIST_LOADED)
		return;
	for (index = 0; index < workshop.count; index++)
	{
		for (other = 0; other < before_count && strcmp(before[other].id, workshop.items[index].id); other++)
			;
		workshop.items[index].subscribed = other < before_count && before[other].subscribed;
		workshop.items[index].state = item_state(workshop.items[index].id);
	}
	local_items_look();
	setup_rows_update();
	for (index = 0; index < workshop.count; index++)
	{
		details_apply(&workshop.items[index]);
		author_apply(&workshop.items[index]);
	}
}

/* ---------- public code */


/* (own_library's: set, or set again once WORKSHOP FOLDER changed it) */
static int own_library_set;

/* the game's own Steam library: steamcmd's downloads (paths.steam_downloads,
else steam/ in the data folder), read in place as any other library */
static void own_library(void)
{
#define set own_library_set
	const char *setting = config_string("paths.steam_downloads"), *data = platform_data_root();
	char path[STEAM_WORKSHOP_PATH_SIZE];

	if (set)
		return;
	set = 1;
	if (setting && setting[0])
		snprintf(path, sizeof(path), "%s", setting);
	else if (!data || snprintf(path, sizeof(path), "%s/steam", data) >= (int)sizeof(path))
		return;
	snprintf(own_library_path, sizeof(own_library_path), "%s", path);
	steam_workshop_set_own_library(path);
	steam_bridge_set_download_folder(path);
#undef set
}

/* ---------- WORKSHOP FOLDER: the system's folder picker */

#if !defined(HALO_ANDROID) && !defined(HALO_IOS) && !defined(HALO_CONSOLE) && !defined(HALO_SERVER)
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_atomic.h>

SDL_Window *platform_sdl_window(void);
int config_write(const char *name, const char *value);

static struct
{
	SDL_AtomicInt open, done;
	char path[STEAM_WORKSHOP_PATH_SIZE];
} folder_picker;

static void SDLCALL folder_picked(void *userdata, const char *const *files, int filter)
{
	(void)userdata;
	(void)filter;
	folder_picker.path[0] = 0;
	if (files && files[0])
		snprintf(folder_picker.path, sizeof(folder_picker.path), "%s", files[0]);
	SDL_SetAtomicInt(&folder_picker.done, 1);
}

int workshop_browser_choose_folder(void)
{
	if (SDL_GetAtomicInt(&folder_picker.open))
		return 1;
	own_library();
	SDL_SetAtomicInt(&folder_picker.done, 0);
	SDL_SetAtomicInt(&folder_picker.open, 1);
	SDL_ShowOpenFolderDialog(folder_picked, NULL, platform_sdl_window(),
		own_library_path[0] ? own_library_path : NULL, false);
	return 1;
}

void workshop_browser_folder_follow(void)
{
	if (!SDL_GetAtomicInt(&folder_picker.open) || !SDL_GetAtomicInt(&folder_picker.done))
		return;
	SDL_SetAtomicInt(&folder_picker.open, 0);
	/* (picked: the downloads go there from now on; cancelled: as it was) */
	if (!folder_picker.path[0])
		return;
	config_write("paths.steam_downloads", folder_picker.path);
	platform_log("Workshop: the Workshop folder is now the one picked");
	own_library_set = 0;
	own_library();
	libraries_look(1);
	mcc_maps_rescan();
	workshop.watch_time = 0;
}
#else
int workshop_browser_choose_folder(void)
{
	return 0;
}

void workshop_browser_folder_follow(void)
{
}
#endif

int workshop_browser_offered(void)
{
#if defined(HALO_ANDROID) && !defined(HALO_PORT_ANDROID_STEAM)
	return 0;
#else
	/* (every desktop, and the Android app: the list works before setup,
	whose rows say what's needed) */
	return 1;
#endif
}

int workshop_browser_bridge_status(void)
{
	if (!steam_bridge_enabled() || bridge_backend() == STEAM_BRIDGE_BACKEND_NONE)
		return STEAM_BRIDGE_OFF;
	return steam_bridge_status();
}

void workshop_browser_own_library(void)
{
#if !defined(HALO_ANDROID) || defined(HALO_PORT_ANDROID_STEAM)
	own_library();
#endif
}

void workshop_browser_close(void)
{
	workshop.tab_open = 0;
	steam_bridge_close();
}

static void game_follow(void);

void workshop_browser_open(int force)
{
	int index;

	libraries_look(1);
	workshop.tab_open = 1;
	game_follow();
	/* (only while the section shows: Steam shows MCC as running then) */
	if (steam_bridge_enabled() && bridge_backend() != STEAM_BRIDGE_BACKEND_NONE)
		steam_bridge_open(bridge_uses_steamcmd());
	for (index = 0; index < workshop.count; index++)
		workshop.items[index].state = item_state(workshop.items[index].id);
	local_items_look();
	setup_rows_update();
	for (index = 0; index < workshop.count; index++)
		details_apply(&workshop.items[index]);
	workshop.watch_time = system_milliseconds();
	if (force || !workshop.asked ||
		(workshop.status == WORKSHOP_LIST_FAILED && system_milliseconds() - workshop.asked_time >= RETRY_INTERVAL))
	{
		list_ask();
	}
}

static void pending_run(void);

int workshop_browser_poll(void)
{
	unsigned long now = system_milliseconds();
	int index, installed = 0;

	/* (the bridge's connect timed out here: steam_bridge_status) */
	workshop_browser_bridge_status();
	/* (GET on the Halo CE files row, once steamcmd is up) */
	if (workshop.install_pending)
	{
		int status = steam_bridge_status();

		if (status == STEAM_BRIDGE_READY)
		{
			steam_bridge_install_title(STEAM_TITLE_HALO1);
			workshop.install_pending = 0;
		}
		else if (status != STEAM_BRIDGE_CONNECTING)
			workshop.install_pending = 0;
	}
	list_take();
	details_step();
	profile_step();
	pending_run();
	steam_link_discard_follow();
	if (now - workshop.watch_time < WATCH_INTERVAL)
		return 0;
	workshop.watch_time = now;
	libraries_look(0);
	for (index = 0; index < workshop.count; index++)
	{
		struct workshop_browser_item *item = &workshop.items[index];
		int state;

		if (item->setup)
			continue;
		state = bridge_state(item, item_state(item->id));
		if (state == WORKSHOP_ITEM_NOT_INSTALLED && item->subscribed)
			state = WORKSHOP_ITEM_WAITING;
		if (state == WORKSHOP_ITEM_INSTALLED && item->state != WORKSHOP_ITEM_INSTALLED)
		{
			platform_log("Workshop: item %s installed", item->id);
			installed++;
			preview.changes++;
		}
		item->state = state;
	}
	/* (an item subscribed in Steam itself shows up too) */
	setup_rows_remove();
	index = workshop.count;
	local_items_look();
	installed += workshop.count - index;
	for (; index < workshop.count; index++)
		details_apply(&workshop.items[index]);
	index = workshop.mcc_count;
	setup_rows_update();
	/* (MCC's Halo CE files arrived from steamcmd: the maps read again) */
	if (!index && workshop.mcc_count)
		installed++;
	return installed;
}

int workshop_browser_status(void)
{
	return workshop.status;
}

/* ---------- the list as shown */

static int contains_words(const char *text, const char *words)
{
	char word[64];
	const char *at = words;

	/* (every word somewhere, case aside) */
	while (*at)
	{
		int length = 0;
		const char *hay;
		int found = 0;

		while (*at == ' ')
			at++;
		while (*at && *at != ' ' && length < (int)sizeof(word) - 1)
			word[length++] = *at++;
		word[length] = 0;
		if (!length)
			break;
		for (hay = text; *hay && !found; hay++)
		{
			int index;

			for (index = 0; index < length && hay[index]; index++)
			{
				char a = hay[index], b = word[index];

				if ((a | 0x20) != (b | 0x20) || ((a | 0x20) < 'a' && a != b))
					break;
			}
			found = index == length;
		}
		if (!found)
			return 0;
	}
	return 1;
}

static int kept(const struct workshop_browser_item *item)
{
	/* (the game shown's items alone: our own list's, without tags, Halo CE's) */
	if (!((item->games ? item->games : WORKSHOP_GAME_HALO1) & workshop_browser_game()))
		return 0;
	/* (an item whose author asked that it stay in MCC: never shown) */
	if (workshop_browser_opted_out(item->id))
		return 0;
	/* (an installed item Steam's page lacks: only under INSTALLED; one on the
	page stays where Steam put it, its row saying Installed) */
	if (item->local && workshop.filter != WORKSHOP_FILTER_INSTALLED)
		return 0;
	switch (workshop.filter)
	{
	case WORKSHOP_FILTER_MULTIPLAYER: if (!(item->tags & WORKSHOP_TAG_MULTIPLAYER)) return 0; break;
	case WORKSHOP_FILTER_CAMPAIGN: if (!(item->tags & WORKSHOP_TAG_CAMPAIGN)) return 0; break;
	case WORKSHOP_FILTER_INSTALLED: if (item->state != WORKSHOP_ITEM_INSTALLED) return 0; break;
	default: break;
	}
	return !workshop.search[0] || contains_words(item->title, workshop.search) ||
		contains_words(item->description, workshop.search) || contains_words(item->kind, workshop.search);
}

static void find_row_make(void)
{
	struct workshop_browser_item *item = &workshop.find_row;

	memset(item, 0, sizeof(*item));
	snprintf(item->id, sizeof(item->id), "find");
	snprintf(item->title, sizeof(item->title), "%s", workshop.search[0] ? workshop.search : "Search");
	snprintf(item->kind, sizeof(item->kind), "%s - %s", workshop_browser_filter_name(workshop.filter),
		workshop_browser_sort_name(workshop.sort));
	item->size = -1;
	item->setup = WORKSHOP_ROW_FIND;
	item->step = -1;
}

/* whether title a comes after b, case aside */
static int title_after(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
	{
		char x = *a >= 'A' && *a <= 'Z' ? (char)(*a + 32) : *a, y = *b >= 'A' && *b <= 'Z' ? (char)(*b + 32) : *b;

		if (x != y)
			return x > y;
	}
	return *a != 0;
}

static void view_build(void)
{
	int index, other, count = 0;

	find_row_make();
	/* (no row for Steam's link: only GET and UPDATE need it, and say so) */
	for (index = 0; index < workshop.count; index++)
	{
		if (workshop.items[index].setup)
			workshop.view[count++] = index;
	}
	workshop.view[count++] = -1;
	for (index = 0; index < workshop.count && count < (int)(sizeof(workshop.view) / sizeof(workshop.view[0])); index++)
	{
		/* (another page asked for: this one's items not shown under its number) */
		if (workshop.awaiting && !workshop.items[index].local && workshop.filter != WORKSHOP_FILTER_INSTALLED)
			continue;
		if (!workshop.items[index].setup && kept(&workshop.items[index]))
			workshop.view[count++] = index;
	}
	/* (A-Z: by title, in place; the others keep Steam's order) */
	if (workshop.sort == WORKSHOP_SORT_NAME)
	{
		for (index = 1; index < count; index++)
		{
			int value = workshop.view[index];

			if (value < 0 || workshop.items[value].setup)
				continue;
			for (other = index; other > 0 && workshop.view[other - 1] >= 0 &&
				!workshop.items[workshop.view[other - 1]].setup &&
				title_after(workshop.items[workshop.view[other - 1]].title, workshop.items[value].title); other--)
			{
				workshop.view[other] = workshop.view[other - 1];
			}
			workshop.view[other] = value;
		}
	}
	if (page_row_offered() && count < (int)(sizeof(workshop.view) / sizeof(workshop.view[0])))
	{
		page_row_make();
		workshop.view[count++] = -4;
	}
	workshop.view_count = count;
}

/* a shown row's index into items: -1 the find row, -3 the link row, -2 none */
static int real_index(int index)
{
	return index >= 0 && index < workshop.view_count ? workshop.view[index] : -2;
}

int workshop_browser_count(void)
{
	view_build();
	return workshop.view_count;
}

const struct workshop_browser_item *workshop_browser_item(int index)
{
	int real = real_index(index);

	if (real == -3)
		return &workshop.link_row;
	if (real == -4)
		return &workshop.page_row;
	return real == -1 ? &workshop.find_row : real >= 0 && real < workshop.count ? &workshop.items[real] : NULL;
}

int workshop_browser_filter(void)
{
	return workshop.filter;
}

int workshop_browser_sort(void)
{
	return workshop.sort;
}

const char *workshop_browser_search(void)
{
	return workshop.search;
}

/* (another page of Steam's: asked for, or taken from the pages kept) */
static void list_again(void);

int workshop_browser_busy_seconds(void)
{
	unsigned long left = retry_backoff_left(&workshop.web_retry, system_milliseconds());

	if (!left || !(workshop.web_retry.status == 429 || workshop.web_retry.status >= 500))
		return 0;
	return (int)((left + 999) / 1000);
}

int workshop_browser_retry(void)
{
	/* (the player's own try: any wait dropped, but a busy Steam's) */
	if (workshop_browser_busy_seconds())
		return 0;
	retry_backoff_answered(&workshop.web_retry);
	workshop.web_fetched[0] = 0;
	list_ask();
	return 1;
}

int workshop_browser_page_offered(int step)
{
	if (step > 0)
		return page_row_offered() && workshop_browser_page() < (workshop.page_count > 0 &&
			workshop.page_count < WORKSHOP_BROWSER_MAXIMUM_PAGES ? workshop.page_count : WORKSHOP_BROWSER_MAXIMUM_PAGES);
	return workshop_browser_page() > 1 && workshop.filter != WORKSHOP_FILTER_INSTALLED;
}

int workshop_browser_page_next(void)
{
	if (!workshop_browser_page_offered(1))
		return 0;
	workshop.page = workshop_browser_page() + 1;
	list_again();
	return 1;
}

int workshop_browser_page_previous(void)
{
	if (!workshop_browser_page_offered(-1))
		return 0;
	workshop.page = workshop_browser_page() - 1;
	list_again();
	return 1;
}

/* ---------- the game shown */

/* the game being played: Halo 2's or Halo 3's mode, else Halo CE */
static int mode_game(void)
{
#ifdef HALO_HALO2
	int halo2_mode_game(void);

	switch (halo2_mode_game())
	{
	case 2: return WORKSHOP_GAME_HALO2;
	case 3: return WORKSHOP_GAME_HALO3;
	default: break;
	}
#endif
	return WORKSHOP_GAME_HALO1;
}

int workshop_browser_games(void)
{
#ifdef HALO_HALO2
	return WORKSHOP_GAMES_ALL;
#else
	return WORKSHOP_GAME_HALO1;
#endif
}

int workshop_browser_game(void)
{
	return workshop.game && (workshop.game & workshop_browser_games()) ? workshop.game : WORKSHOP_GAME_HALO1;
}

static void list_again(void);

void workshop_browser_set_game(int game)
{
	if (!workshop_game_of(game) || !(game & workshop_browser_games()) || game == workshop_browser_game())
		return;
	workshop.game = game;
	workshop.page = 1;
	workshop.page_count = 0;
	/* (Halo 2's and Halo 3's items are all multiplayer: no CAMPAIGN there) */
	if (workshop.filter == WORKSHOP_FILTER_CAMPAIGN && workshop_game_of(game)->multiplayer_only)
		workshop.filter = WORKSHOP_FILTER_ALL;
	platform_log("Workshop: %s items shown", workshop_game_of(game)->engine);
	list_again();
}

/* the game shown follows the game being played: set when the section first
opens, and again when the mode is another than at the last open */
static void game_follow(void)
{
	int playing = mode_game();

	if (workshop.game && playing == workshop.mode_game)
		return;
	workshop.mode_game = playing;
	if (!workshop.game)
		workshop.game = playing;
	else
		workshop_browser_set_game(playing);
}

int workshop_browser_opted_out(const char *id)
{
	/* (each id's answer kept until another index is held: the list asks
	every frame) */
	enum { OPT_OUT_KEPT = 2 * WORKSHOP_BROWSER_MAXIMUM_ITEMS };
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	static struct
	{
		char id[WORKSHOP_BROWSER_ID_SIZE];
		int blocked;
	} kept_answers[OPT_OUT_KEPT];
	static unsigned int generation, next;
	unsigned int now;
	int index, blocked;

	if (!workshop_browser_id_valid(id))
		return 0;
#ifndef HALO_RELEASE
	/* (debug.workshop_opted_out: these ids, by commas, taken as on the list,
	for tests; debug builds only) */
	{
		const char *listed = config_string("debug.workshop_opted_out"), *at;
		size_t length = strlen(id);

		for (at = listed; at && (at = strstr(at, id)) != NULL; at += length)
		{
			if ((at == listed || at[-1] == ',') && (!at[length] || at[length] == ','))
				return 1;
		}
	}
#endif
	if (!map_repo_enabled())
		return 0;
	now = map_repo_generation();
	pthread_mutex_lock(&lock);
	if (now != generation)
	{
		generation = now;
		memset(kept_answers, 0, sizeof(kept_answers));
	}
	for (index = 0; index < OPT_OUT_KEPT; index++)
	{
		if (!strcmp(kept_answers[index].id, id))
		{
			blocked = kept_answers[index].blocked;
			pthread_mutex_unlock(&lock);
			return blocked;
		}
	}
	pthread_mutex_unlock(&lock);
	blocked = map_repo_workshop_blocked(id, NULL, 0);
	pthread_mutex_lock(&lock);
	if (generation == now)
	{
		index = (int)(next++ % OPT_OUT_KEPT);
		snprintf(kept_answers[index].id, sizeof(kept_answers[index].id), "%s", id);
		kept_answers[index].blocked = blocked;
	}
	pthread_mutex_unlock(&lock);
	if (blocked)
		platform_log("Workshop: item %s skipped: its author asked that it stay in MCC", id);
	return blocked;
}

void workshop_browser_set_filter(int filter)
{
	workshop.filter = filter >= 0 && filter < WORKSHOP_FILTER_COUNT ? filter : WORKSHOP_FILTER_ALL;
	view_build();
}

/* (a change of game, order or words: Steam's page asked again, once; the
network list of ours, when set, is not Steam's and is only filtered) */
static void list_again(void)
{
	const char *setting = config_string("network.workshop_url");

	view_build();
	if (!setting || !setting[0])
		web_ask();
}

void workshop_browser_set_sort(int sort)
{
	workshop.page = 1;
	/* (the new order's count of pages comes with it) */
	workshop.page_count = 0;
	workshop.sort = sort >= 0 && sort < WORKSHOP_SORT_COUNT ? sort : WORKSHOP_SORT_POPULAR;
	list_again();
}

void workshop_browser_set_search(const char *text)
{
	size_t length;

	workshop.page = 1;
	/* (the new search's count of pages comes with it) */
	workshop.page_count = 0;
	/* (spaces around the words dropped: only spaces is no search, the find
	row saying "Search" rather than a blank title) */
	for (text = text ? text : ""; *text == ' '; text++)
		;
	snprintf(workshop.search, sizeof(workshop.search), "%s", text);
	for (length = strlen(workshop.search); length > 0 && workshop.search[length - 1] == ' '; length--)
		workshop.search[length - 1] = 0;
	list_again();
}

/* GETs pressed while the game's own Steam download was still connecting:
asked for once it is up (workshop_browser_poll) */
static char pending_gets[8][WORKSHOP_BROWSER_ID_SIZE];

/* GETs the game's own download refused, and its word for each: shown on the
item (TRY AGAIN, OPEN IN STEAM) until it is asked again */
static struct
{
	char id[WORKSHOP_BROWSER_ID_SIZE];
	char why[16];
} failed_gets[8];
static int failed_next;

static struct workshop_browser_item *item_by_id(const char *id)
{
	int index;

	for (index = 0; index < workshop.count; index++)
	{
		if (!workshop.items[index].setup && !strcmp(workshop.items[index].id, id))
			return &workshop.items[index];
	}
	return NULL;
}

static const char *failed_why(const char *id)
{
	int slot;

	for (slot = 0; slot < (int)(sizeof(failed_gets) / sizeof(failed_gets[0])); slot++)
	{
		if (failed_gets[slot].id[0] && !strcmp(failed_gets[slot].id, id))
			return failed_gets[slot].why;
	}
	return NULL;
}

static void failed_clear(const char *id)
{
	int slot;

	for (slot = 0; slot < (int)(sizeof(failed_gets) / sizeof(failed_gets[0])); slot++)
	{
		if (!strcmp(failed_gets[slot].id, id))
			failed_gets[slot].id[0] = 0;
	}
}

/* a GET that didn't go: the item back to Not installed with the word why */
static void get_failed(const char *id, const char *why)
{
	struct workshop_browser_item *item = item_by_id(id);
	int slot = failed_next;

	failed_clear(id);
	failed_next = (failed_next + 1) % (int)(sizeof(failed_gets) / sizeof(failed_gets[0]));
	snprintf(failed_gets[slot].id, sizeof(failed_gets[slot].id), "%s", id);
	snprintf(failed_gets[slot].why, sizeof(failed_gets[slot].why), "%s", why);
	platform_log("Workshop: item %s not taken by the Steam download: %s", id, why);
	if (item)
	{
		if (item->state != WORKSHOP_ITEM_INSTALLED)
		{
			item->subscribed = 0;
			item->state = WORKSHOP_ITEM_NOT_INSTALLED;
		}
		snprintf(item->steam_error, sizeof(item->steam_error), "%s", why);
	}
}

/* 1: waiting; 0: no room (the item says so) */
static int pending_add(const char *id)
{
	int slot, free_slot = -1;

	for (slot = 0; slot < (int)(sizeof(pending_gets) / sizeof(pending_gets[0])); slot++)
	{
		if (!strcmp(pending_gets[slot], id))
			return 1;
		if (!pending_gets[slot][0] && free_slot < 0)
			free_slot = slot;
	}
	if (free_slot < 0)
	{
		get_failed(id, "Too many at once");
		return 0;
	}
	snprintf(pending_gets[free_slot], sizeof(pending_gets[free_slot]), "%s", id);
	return 1;
}

static void pending_run(void)
{
	int slot;

	if (!bridge_ready())
		return;
	for (slot = 0; slot < (int)(sizeof(pending_gets) / sizeof(pending_gets[0])); slot++)
	{
		if (!pending_gets[slot][0])
			continue;
		if (!steam_bridge_subscribe(pending_gets[slot]))
			get_failed(pending_gets[slot], "Failed");
		pending_gets[slot][0] = 0;
	}
}

void workshop_browser_link_follow(void)
{
	/* (linked: the game's own download on, the link being the player's yes) */
	if (!link_offered() || !steam_link_linked(NULL, 0))
		return;
	if (!steam_bridge_enabled())
	{
		config_write_boolean("game.workshop_steam", 1);
		platform_log("Workshop: Steam linked, downloads in the game on");
	}
	if (workshop.tab_open && steam_bridge_status() != STEAM_BRIDGE_READY &&
		steam_bridge_status() != STEAM_BRIDGE_CONNECTING)
	{
		steam_bridge_open(bridge_uses_steamcmd());
	}
	/* (open since before the link, waiting on that sign-in: begun again, so
	that the GET asked for once linked goes, not "Failed") */
	else if (steam_bridge_sign_in_needed())
	{
		platform_log("Workshop: Steam linked; the bridge connects again");
		steam_bridge_restart(bridge_uses_steamcmd());
	}
}

int workshop_browser_open_in_steam(int index)
{
	char url[96];

	index = real_index(index);
	if (index < 0 || index >= workshop.count || workshop.items[index].setup ||
		!workshop_browser_steam_url(workshop.items[index].id, url, sizeof(url)))
	{
		return 0;
	}
	platform_open_url(url);
	return 1;
}

int workshop_browser_subscribe(int index)
{
	char url[96];
	int shown = index;

	index = real_index(index);
	if (index < 0 || index >= workshop.count)
		return 0;
	if (workshop.items[index].setup)
		return workshop_browser_setup_press(shown);
	if (!workshop_browser_steam_url(workshop.items[index].id, url, sizeof(url)) ||
		workshop_browser_opted_out(workshop.items[index].id))
	{
		return 0;
	}
	/* (OPEN: an item Steam has, or is fetching: its page, nothing asked;
	the game's own download shows its progress instead) */
	if (workshop.items[index].state != WORKSHOP_ITEM_NOT_INSTALLED && workshop.items[index].state != WORKSHOP_ITEM_STOPPED)
	{
		if (!link_offered() && !config_boolean("debug.workshop_no_steam"))
			platform_open_url(url);
		return 1;
	}
	/* (the game's own Steam download: linked, it downloads here once its
	connection is up; never Steam's page) */
	if (link_offered())
	{
		if (!steam_link_linked(NULL, 0))
			return 0;
		failed_clear(workshop.items[index].id);
		workshop.items[index].steam_error[0] = 0;
		if (!bridge_ready())
		{
			workshop_browser_link_follow();
			if (pending_add(workshop.items[index].id))
			{
				workshop.items[index].subscribed = 1;
				workshop.items[index].asked_time = system_milliseconds();
				workshop.items[index].state = WORKSHOP_ITEM_WAITING;
			}
			return 1;
		}
		/* (refused: Failed on the item, TRY AGAIN; Steam's page only when
		the player picks OPEN IN STEAM) */
		if (!steam_bridge_subscribe(workshop.items[index].id))
		{
			get_failed(workshop.items[index].id, "Failed");
			return 1;
		}
		workshop.items[index].subscribed = 1;
		workshop.items[index].asked_time = system_milliseconds();
		workshop.items[index].state = WORKSHOP_ITEM_WAITING;
		return 1;
	}
	/* (the bridge's: subscribed in Steam from here, no page) */
	if (bridge_ready() && steam_bridge_subscribe(workshop.items[index].id))
	{
		/* (steamcmd downloads, but only the Steam client subscribes: its page
		too when the bridge couldn't reach the client) */
		if (!(steam_bridge_connected() & CLIENT_CONNECTED) && steam_bridge_steam_present() &&
			!config_boolean("debug.workshop_no_steam"))
		{
			platform_open_url(url);
		}
		workshop.items[index].subscribed = 1;
		workshop.items[index].asked_time = system_milliseconds();
		if (workshop.items[index].state == WORKSHOP_ITEM_NOT_INSTALLED)
			workshop.items[index].state = WORKSHOP_ITEM_WAITING;
		return 1;
	}
	/* (debug.workshop_no_steam: the page not opened, for tests) */
	if (!config_boolean("debug.workshop_no_steam"))
		platform_open_url(url);
	workshop.items[index].subscribed = 1;
	workshop.items[index].asked_time = system_milliseconds();
	if (workshop.items[index].state == WORKSHOP_ITEM_NOT_INSTALLED)
		workshop.items[index].state = WORKSHOP_ITEM_WAITING;
	return 1;
}

int workshop_browser_unsubscribe(int index)
{
	index = real_index(index);
	if (index < 0 || index >= workshop.count || workshop.items[index].setup || !bridge_ready() ||
		!steam_bridge_unsubscribe(workshop.items[index].id))
	{
		return 0;
	}
	workshop.items[index].subscribed = 0;
	workshop.items[index].steam_subscribed = 0;
	return 1;
}

/* ---------- REMOVE, UPDATE (PLAY: the Guide's, guide_workshop.c) */

void mcc_maps_rescan(void);

/* REMOVE: the install backend's (the client unsubscribes; a downloader
deletes its own copy), only while the bridge is up */
/* an item's folder in the game's own library (what its Workshop got, never
Steam's): 1 if it is there */
static int own_folder(const char *id, char *path, int size)
{
	return own_library_path[0] && workshop_browser_id_valid(id) &&
		snprintf(path, (size_t)size, "%s/" CONTENT_FOLDER "/%s", own_library_path, id) < size && is_directory(path);
}

int workshop_browser_in_own_library(int index)
{
	const struct workshop_browser_item *item = workshop_browser_item(index);
	char path[STEAM_WORKSHOP_PATH_SIZE];

	own_library();
	return item && !item->setup && own_folder(item->id, path, sizeof(path));
}

int workshop_browser_removable(int index)
{
	const struct workshop_browser_item *item = workshop_browser_item(index);

	if (!item || item->setup)
		return 0;
	/* (the game's own copy: deleted here, linked or not; the client's
	subscription, through the bridge, only behind the old paths) */
	if (workshop_browser_in_own_library(index))
		return 1;
	return !WORKSHOP_OLD_INSTALL_PATHS_DEBUG_ONLY && bridge_ready() && steam_bridge_removable(item->id);
}

int workshop_browser_remove(int index)
{
	const struct workshop_browser_item *item = workshop_browser_item(index);
	char path[STEAM_WORKSHOP_PATH_SIZE];

	if (!workshop_browser_removable(index))
		return 0;
	/* (the game's own copy first, so a Steam subscription to the same item
	is left alone; the bridge only behind the old paths) */
	if (workshop_browser_in_own_library(index))
	{
		if (!own_folder(item->id, path, sizeof(path)) || !steam_bridge_platform_remove_folder(path))
			return 0;
	}
	else if (WORKSHOP_OLD_INSTALL_PATHS_DEBUG_ONLY || !bridge_ready() || !steam_bridge_removable(item->id) ||
		!steam_bridge_remove(item->id))
	{
		return 0;
	}
	platform_log("Workshop: item %s asked to be removed", item->id);
	{
		struct workshop_browser_item *own = item_by_id(item->id);

		if (own)
		{
			own->subscribed = 0;
			own->steam_error[0] = 0;
		}
	}
	failed_clear(item->id);
	mcc_maps_rescan();
	workshop.watch_time = 0;
	return 1;
}

int workshop_browser_cancel(int index)
{
	const struct workshop_browser_item *shown = workshop_browser_item(index);
	struct workshop_browser_item *item = shown && !shown->setup ? item_by_id(shown->id) : NULL;
	int slot;

	if (!item || item->state == WORKSHOP_ITEM_INSTALLED)
		return 0;
	for (slot = 0; slot < (int)(sizeof(pending_gets) / sizeof(pending_gets[0])); slot++)
	{
		if (!strcmp(pending_gets[slot], item->id))
			pending_gets[slot][0] = 0;
	}
	/* (the Steam client's subscription undone if the GET made it: the
	client stops downloading as the game's own download does, which keeps
	its part for a GET to go on from) */
	if (bridge_ready())
		steam_bridge_cancel(item->id);
	steam_link_stop(item->id);
	failed_clear(item->id);
	platform_log("Workshop: item %s's GET stopped", item->id);
	item->subscribed = 0;
	item->steam_error[0] = 0;
	item->downloaded = item->total = 0;
	item->state = WORKSHOP_ITEM_NOT_INSTALLED;
	/* (the watcher's next look finds the part: Stopped) */
	workshop.watch_time = 0;
	return 1;
}

/* the item's part in the game's own library: 1 if it is there */
static int own_part(const char *id, char *path, int size)
{
	return own_library_path[0] && workshop_browser_id_valid(id) &&
		snprintf(path, (size_t)size, "%s/" DOWNLOADS_FOLDER "/%s", own_library_path, id) < size && is_directory(path);
}

int workshop_browser_part_kept(int index)
{
	const struct workshop_browser_item *item = workshop_browser_item(index);
	char path[STEAM_WORKSHOP_PATH_SIZE];

	return item && !item->setup && item->state != WORKSHOP_ITEM_INSTALLED && link_offered() &&
		own_part(item->id, path, sizeof(path)) && !own_download_running(item->id);
}

int workshop_browser_discard(int index)
{
	const struct workshop_browser_item *shown = workshop_browser_item(index);
	struct workshop_browser_item *item = shown && !shown->setup ? item_by_id(shown->id) : NULL;

	if (!item || !workshop_browser_part_kept(index))
		return 0;
	/* (deleted once nothing holds its files: steam_link_discard_follow) */
	steam_link_discard(item->id);
	failed_clear(item->id);
	item->subscribed = 0;
	item->steam_error[0] = 0;
	item->downloaded = item->total = 0;
	item->state = WORKSHOP_ITEM_NOT_INSTALLED;
	workshop.watch_time = system_milliseconds();
	return 1;
}

const char *workshop_browser_list_why(void)
{
	if (workshop.status != WORKSHOP_LIST_FAILED && !workshop.kept_failed)
		return "";
	/* (no answer at all: offline; an answer that wasn't a list: failed) */
	return workshop.web_retry.status <= 0 ? "Offline" : "Failed";
}

int workshop_browser_update_offered(int index)
{
	const struct workshop_browser_item *item = workshop_browser_item(index);
	char folder[STEAM_WORKSHOP_PATH_SIZE], path[STEAM_WORKSHOP_PATH_SIZE], found[256];
	struct posix_file_information information;
	int library;

	/* (Steam's update time after the installed copy's own, in the game's
	own library: Steam updates its own copies) */
	if (!item || item->setup || item->state != WORKSHOP_ITEM_INSTALLED || item->updated <= 0 ||
		!workshop_browser_in_own_library(index))
		return 0;
	for (library = 0; library < workshop.library_count; library++)
	{
		if (snprintf(folder, sizeof(folder), "%s/" CONTENT_FOLDER "/%s", workshop.libraries[library], item->id) <
			(int)sizeof(folder) && posix_find_entry_case_insensitive(folder, "ModInfo.json", found, sizeof(found)) &&
			join(path, sizeof(path), folder, found) && posix_stat(path, &information) == 0)
		{
			return (long long)information.modification_seconds < item->updated;
		}
	}
	return 0;
}

int workshop_browser_update(int index)
{
	const struct workshop_browser_item *item = workshop_browser_item(index);

	if (!workshop_browser_update_offered(index))
		return 0;
	failed_clear(item->id);
	/* (not connected yet, or refused: Failed on the item with RETRY, never silence) */
	if (!bridge_ready())
	{
		workshop_browser_link_follow();
		get_failed(item->id, "Not connected");
		return 0;
	}
	if (!steam_bridge_update(item->id))
	{
		get_failed(item->id, "Update failed");
		return 0;
	}
	return 1;
}

/* ---------- a join's missing Workshop map */

static struct
{
	int state;
	int asked;
	char id[WORKSHOP_BROWSER_ID_SIZE];
	char why[64];
	unsigned long time;
	unsigned long started;
} joining;

enum { JOIN_LOOK_INTERVAL = 1000, JOIN_TIMEOUT = 45 * 60 * 1000 };

int workshop_join_setting(void)
{
	const char *setting = config_string("network.workshop_downloads");

	if (setting && !strcmp(setting, "always"))
		return WORKSHOP_JOIN_ALWAYS;
	if (setting && !strcmp(setting, "never"))
		return WORKSHOP_JOIN_NEVER;
	return WORKSHOP_JOIN_ASK;
}

int config_write(const char *name, const char *value);

void workshop_join_set_setting(int setting)
{
	config_write("network.workshop_downloads", setting == WORKSHOP_JOIN_ALWAYS ? "always" :
		setting == WORKSHOP_JOIN_NEVER ? "never" : "ask");
}

static void join_fail(const char *why)
{
	joining.state = WORKSHOP_JOIN_FAILED;
	snprintf(joining.why, sizeof(joining.why), "%s", why);
	platform_log("Workshop: the join's item %s not fetched: %s", joining.id, why);
}

/* the item checked with Steam before the player is asked: Steam's own
title and size, and that it is an item of MCC's for the game being played
(Halo CE's, or Halo 2's or Halo 3's in their modes: mode_game; the host's
word for it is never taken) */
static struct
{
	pthread_mutex_t lock;
	int state;
	int game;
	char id[WORKSHOP_BROWSER_ID_SIZE];
	char title[WORKSHOP_BROWSER_TITLE_SIZE];
	long long size;
} checking = { PTHREAD_MUTEX_INITIALIZER, WORKSHOP_CHECK_NONE, WORKSHOP_GAME_HALO1, "", "", 0 };

static int mode_game(void);

/* a game's name in the join's lines ("Halo CE", "Halo 2", "Halo 3") */
static const char *join_game_words(int game)
{
	return game == WORKSHOP_GAME_HALO2 ? "Halo 2" : game == WORKSHOP_GAME_HALO3 ? "Halo 3" : "Halo CE";
}

#ifdef HALO_GAME_BROWSER
static void *check_thread(void *context)
{
	char *id = context, body[96], error[128];
	static struct workshop_browser_item found;
	char *response = malloc(BROWSE_PAGE_DOCUMENT + 1);
	int status = 0, count = -1;

	snprintf(body, sizeof(body), "itemcount=1&publishedfileids%%5B0%%5D=%s", id);
	if (response)
		status = steam_request_as(DETAILS_URL, body, "application/x-www-form-urlencoded",
			build_identity_user_agent(), response, BROWSE_PAGE_DOCUMENT + 1, error, sizeof(error));
	pthread_mutex_lock(&checking.lock);
	memset(&found, 0, sizeof(found));
	if (status == 200)
		count = workshop_browser_read_details(response, (int)strlen(response), &found, 1);
	if (!strcmp(checking.id, id))
	{
		/* (kept only when Steam says it is MCC's, tagged for the game being
		played (Halo1, Halo2 or Halo3), and this id: a join's item is that
		game's) */
		if (count == 1 && !strcmp(found.id, id) && (found.games & checking.game) &&
			!workshop_browser_opted_out(id))
		{
			checking.state = WORKSHOP_CHECK_OK;
			snprintf(checking.title, sizeof(checking.title), "%s", found.title);
			checking.size = found.size;
		}
		/* (an item Steam doesn't show, result 9 and no fields: private,
		friends-only or removed, not "not a Halo CE item") */
		else if (status == 200 && count >= 0)
		{
			long long result = workshop_browser_read_details_result(response, (int)strlen(response));

			checking.state = result > 1 ? WORKSHOP_CHECK_HIDDEN : WORKSHOP_CHECK_REFUSED;
		}
		else
			checking.state = WORKSHOP_CHECK_FAILED;
		platform_log("Workshop: the join's item %s checked with Steam: %s%s%s", id,
			checking.state == WORKSHOP_CHECK_OK || checking.state == WORKSHOP_CHECK_REFUSED ?
			(checking.state == WORKSHOP_CHECK_OK ? "a " : "not a ") : "",
			checking.state == WORKSHOP_CHECK_OK || checking.state == WORKSHOP_CHECK_REFUSED ?
			join_game_words(checking.game) : "",
			checking.state == WORKSHOP_CHECK_OK ? " item" : checking.state == WORKSHOP_CHECK_REFUSED ?
			" item of MCC's" : checking.state == WORKSHOP_CHECK_HIDDEN ?
			"Steam doesn't show it to everyone (private, friends-only or removed)" : "no answer");
	}
	pthread_mutex_unlock(&checking.lock);
	free(response);
	free(id);
	return NULL;
}
#endif

int workshop_join_check(const char *id)
{
	pthread_mutex_lock(&checking.lock);
	memset(checking.title, 0, sizeof(checking.title));
	checking.size = 0;
	checking.state = WORKSHOP_CHECK_FAILED;
	checking.game = mode_game();
	snprintf(checking.id, sizeof(checking.id), "%s", workshop_browser_id_valid(id) ? id : "");
	pthread_mutex_unlock(&checking.lock);
	if (!workshop_browser_id_valid(id))
		return 0;
#ifdef HALO_GAME_BROWSER
	{
		pthread_t thread;
		char *copy = malloc(strlen(id) + 1);

		if (!copy)
			return 0;
		strcpy(copy, id);
		pthread_mutex_lock(&checking.lock);
		checking.state = WORKSHOP_CHECK_ASKING;
		pthread_mutex_unlock(&checking.lock);
		if (pthread_create(&thread, NULL, check_thread, copy) == 0)
			pthread_detach(thread);
		else
		{
			free(copy);
			pthread_mutex_lock(&checking.lock);
			checking.state = WORKSHOP_CHECK_FAILED;
			pthread_mutex_unlock(&checking.lock);
			return 0;
		}
	}
	return 1;
#else
	return 0;
#endif
}

int workshop_join_checked(char *title, int title_size, long long *size)
{
	int state;

	pthread_mutex_lock(&checking.lock);
	state = checking.state;
	if (title && title_size > 0)
		snprintf(title, (size_t)title_size, "%s", checking.title);
	if (size)
		*size = checking.size;
	pthread_mutex_unlock(&checking.lock);
	return state;
}

/* the item the player said yes to: only one Steam called an item of the
game's */
static int join_checked(const char *id)
{
	int ok;

	pthread_mutex_lock(&checking.lock);
	ok = checking.state == WORKSHOP_CHECK_OK && !strcmp(checking.id, id);
	pthread_mutex_unlock(&checking.lock);
	return ok;
}

int workshop_join_start(const char *id, char *why, int size)
{
	why[0] = 0;
	memset(&joining, 0, sizeof(joining));
	if (!workshop_browser_id_valid(id))
	{
		snprintf(why, (size_t)size, "Not a Workshop item.");
		return 0;
	}
	if (!join_checked(id))
	{
		snprintf(why, (size_t)size, "Steam didn't say it is a %s item.", join_game_words(checking.game));
		return 0;
	}
	snprintf(joining.id, sizeof(joining.id), "%s", id);
	own_library();
	libraries_look(1);
	joining.started = joining.time = system_milliseconds();
	if (item_state(id) == WORKSHOP_ITEM_INSTALLED)
	{
		joining.state = WORKSHOP_JOIN_INSTALLED;
		return 1;
	}
	/* (the step that is missing, as the setup rows name it) */
	if (setup_steamcmd() && link_offered())
	{
		/* (not linked: the Guide's QR, and the download once it's scanned) */
		if (!steam_link_linked(NULL, 0))
		{
			int link = steam_link_poll(NULL, 0, NULL, 0);

			if (link != STEAM_LINK_STARTING && link != STEAM_LINK_WAITING && link != STEAM_LINK_SCANNED)
				steam_link_start();
			joining.state = WORKSHOP_JOIN_LINKING;
			return 1;
		}
	}
	else if (setup_steamcmd())
	{
		if (steam_bridge_backend() != STEAM_BRIDGE_BACKEND_STEAMCMD)
		{
			snprintf(why, (size_t)size, "Install steamcmd in WORKSHOP first.");
			return 0;
		}
		if (!steamcmd_signed_in())
		{
			snprintf(why, (size_t)size, "Sign in to steamcmd in WORKSHOP first.");
			return 0;
		}
	}
	else if (bridge_backend() == STEAM_BRIDGE_BACKEND_NONE)
	{
		snprintf(why, (size_t)size, "Open Steam first.");
		return 0;
	}
	/* (the player's yes: the bridge on, as USE STEAM turns it on) */
	if (!steam_bridge_enabled())
		config_write_boolean("game.workshop_steam", 1);
	steam_bridge_open(bridge_uses_steamcmd());
	joining.state = WORKSHOP_JOIN_CONNECTING;
	return 1;
}

int workshop_join_ready(char *why, int size)
{
	why[0] = 0;
	own_library();
	libraries_look(0);
	/* (the step a download would stop at, as workshop_join_start says it;
	nothing started, no QR asked for) */
	if (setup_steamcmd() && link_offered())
	{
		if (!steam_link_linked(NULL, 0))
		{
			snprintf(why, (size_t)size, "Sign in to Steam in the Delta Guide's Workshop first.");
			return 0;
		}
	}
	else if (setup_steamcmd())
	{
		if (steam_bridge_backend() != STEAM_BRIDGE_BACKEND_STEAMCMD)
		{
			snprintf(why, (size_t)size, "Install steamcmd in the Delta Guide's Workshop first.");
			return 0;
		}
		if (!steamcmd_signed_in())
		{
			snprintf(why, (size_t)size, "Sign in to steamcmd in the Delta Guide's Workshop first.");
			return 0;
		}
	}
	else if (bridge_backend() == STEAM_BRIDGE_BACKEND_NONE)
	{
		snprintf(why, (size_t)size, "Open Steam first.");
		return 0;
	}
	return 1;
}

static int join_poll(unsigned long long *done, unsigned long long *total);

int workshop_join_poll(unsigned long long *done, unsigned long long *total, char *why, int size)
{
	int state = join_poll(done, total);

	/* (the reason as it stands after this poll: a failure's own words go
	out with the FAILED that says it, not a poll later) */
	if (why && size > 0)
		snprintf(why, (size_t)size, "%s", joining.why);
	return state;
}

static int join_poll(unsigned long long *done, unsigned long long *total)
{
	unsigned long now = system_milliseconds();
	struct steam_bridge_item known;
	int status;

	*done = *total = 0;
	if (joining.state == WORKSHOP_JOIN_LINKING)
	{
		int link = steam_link_poll(NULL, 0, NULL, 0);

		if (steam_link_linked(NULL, 0) && link != STEAM_LINK_STARTING && link != STEAM_LINK_WAITING &&
			link != STEAM_LINK_SCANNED)
		{
			/* (scanned: the download goes on as if linked from the start) */
			workshop_browser_link_follow();
			steam_bridge_open(bridge_uses_steamcmd());
			joining.started = joining.time = now;
			joining.state = WORKSHOP_JOIN_CONNECTING;
		}
		else if (link == STEAM_LINK_IDLE || link == STEAM_LINK_FAILED)
			join_fail("Steam isn't linked.");
		return joining.state;
	}
	if (joining.state != WORKSHOP_JOIN_CONNECTING && joining.state != WORKSHOP_JOIN_DOWNLOADING)
		return joining.state;
	if (now - joining.started > JOIN_TIMEOUT)
	{
		join_fail("Steam took too long.");
		return joining.state;
	}
	status = steam_bridge_status();
	if (status == STEAM_BRIDGE_CONNECTING)
		return joining.state;
	if (status != STEAM_BRIDGE_READY)
	{
		join_fail("Steam closed.");
		return joining.state;
	}
	if (!joining.asked)
	{
		if (steam_bridge_sign_in_needed())
		{
			join_fail(link_offered() ? "Link Steam first." : "Sign in to steamcmd first.");
			return joining.state;
		}
		if (!steam_bridge_subscribe(joining.id))
		{
			join_fail("Steam didn't take it.");
			return joining.state;
		}
		joining.asked = 1;
		joining.state = WORKSHOP_JOIN_DOWNLOADING;
	}
	if (steam_bridge_item(joining.id, &known))
	{
		*done = known.downloaded;
		*total = known.total;
		if (known.state == STEAM_BRIDGE_ITEM_FAILED)
		{
			join_fail(steam_bridge_sign_in_needed() ? (link_offered() ? "Link Steam first." : "Sign in to steamcmd first.") :
				known.error[0] ? known.error : "Download failed.");
			return joining.state;
		}
	}
	if (now - joining.time >= JOIN_LOOK_INTERVAL)
	{
		joining.time = now;
		libraries_look(0);
		if (item_state(joining.id) == WORKSHOP_ITEM_INSTALLED)
		{
			char folder[STEAM_WORKSHOP_PATH_SIZE];

			joining.state = WORKSHOP_JOIN_INSTALLED;
			platform_log("Workshop: the join's item %s installed", joining.id);
			/* (Halo 2's and Halo 3's: read where it lies, its maps checked
			as the join's level is made, halo2_mode.c; the catalog's list
			of Halo CE maps is no place of theirs) */
			if (checking.game != WORKSHOP_GAME_HALO1)
			{
				if (!steam_workshop_item_folder(joining.id, folder, sizeof(folder)))
					join_fail("Download failed.");
			}
			/* (its ModInfo.json says Halo1, as Steam's tag did: only then are
			its maps read; anything else is no map of this game's) */
			else
			{
				mcc_maps_rescan();
				if (!steam_workshop_package_folder(joining.id, folder, sizeof(folder)))
					join_fail("Not a Halo CE item.");
			}
			if (!workshop.tab_open)
				steam_bridge_close();
		}
	}
	return joining.state;
}

void workshop_join_cancel(void)
{
	if (joining.state == WORKSHOP_JOIN_LINKING)
		steam_link_cancel();
	if (joining.state == WORKSHOP_JOIN_CONNECTING || joining.state == WORKSHOP_JOIN_DOWNLOADING)
	{
		/* (asked of Steam: the Steam client's subscription undone if this
		join made it, so the client stops downloading too, and the game's
		own download stopped with its part kept, as the tab's STOP: the
		Workshop tab shows it Stopped, to get or delete) */
		if (joining.asked)
		{
			if (bridge_ready())
				steam_bridge_cancel(joining.id);
			if (link_offered())
				steam_link_stop(joining.id);
			platform_log("Workshop: the join's item %s cancelled", joining.id);
		}
		if (!workshop.tab_open)
			steam_bridge_close();
	}
	joining.state = WORKSHOP_JOIN_IDLE;
}

/* ---------- the map lists' pictures */

int workshop_browser_cached_picture(const char *level, struct mcc_preview_image *image)
{
	const char *save = platform_save_root(), *start;
	char id[WORKSHOP_BROWSER_ID_SIZE], folder[STEAM_WORKSHOP_PATH_SIZE], name[256], path[STEAM_WORKSHOP_PATH_SIZE];
	unsigned char *data, *pixels;
	void *directory;
	int length = 0, size = 0, width = 0, height = 0, found = 0;
	unsigned index;

	memset(image, 0, sizeof(*image));
	if (!level || strncmp(level, "mcc_maps\\", 9) || !save)
		return 0;
	for (start = level + 9; start[length] >= '0' && start[length] <= '9' && length < (int)sizeof(id) - 1; length++)
		id[length] = start[length];
	id[length] = 0;
	if (!length || start[length] != '\\' ||
		snprintf(folder, sizeof(folder), "%s/cache/workshop", save) >= (int)sizeof(folder) ||
		!(directory = posix_directory_open(folder)))
	{
		return 0;
	}
	/* (<id>-<update time>.picture: any one of the item's) */
	while (!found && posix_directory_next(directory, name, sizeof(name)))
	{
		found = !strncmp(name, id, (size_t)length) && name[length] == '-' && strstr(name, ".picture") &&
			snprintf(path, sizeof(path), "%s/%s", folder, name) < (int)sizeof(path);
	}
	posix_directory_close(directory);
	if (!found || !(data = file_read(path, &size)))
		return 0;
	/* (the pictures' decoder, posix_ui_font.c, is the game browser's) */
#ifdef HALO_GAME_BROWSER
	pixels = picture_bytes(data, size) ? posix_ui_image_decode(data, size, &width, &height) : NULL;
#else
	pixels = NULL;
#endif
	free(data);
	if (!pixels)
		return 0;
	image->pixels = malloc((size_t)width * (size_t)height * sizeof(*image->pixels));
	if (image->pixels)
	{
		/* (RGBA bytes to the native ARGB words the map lists draw) */
		for (index = 0; index < (unsigned)(width * height); index++)
		{
			const unsigned char *pixel = pixels + (size_t)index * 4;

			image->pixels[index] = (uint32_t)pixel[3] << 24 | (uint32_t)pixel[0] << 16 | (uint32_t)pixel[1] << 8 | pixel[2];
		}
		image->width = (unsigned)width;
		image->height = (unsigned)height;
	}
#ifdef HALO_GAME_BROWSER
	posix_ui_image_free(pixels);
#endif
	return image->pixels != NULL;
}
#endif /* HALO_MCC */
