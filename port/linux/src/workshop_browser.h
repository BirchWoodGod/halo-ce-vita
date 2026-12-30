/*
WORKSHOP_BROWSER.H

The Guide's WORKSHOP section's data (port/linux/game/guide_workshop.c draws
it): Halo: MCC's Steam Workshop items for Halo CE, Halo 2 and Halo 3 (one
game's at a time: workshop_browser_game; which item is whose:
workshop_games.h), as Steam lists them,
and where each stands in the player's own Steam libraries. No Steamworks:
SUBSCRIBE opens the item's page in the Steam client
(steam://url/CommunityFilePage/<id>), the player subscribes there, and Steam
downloads it into MCC's Workshop folder,
<library>/steamapps/workshop/content/976730/<id>/. That folder is watched:
an item shows INSTALLING while Steam fills it and INSTALLED once its
ModInfo.json is there, and its maps then join the map lists (mcc_maps.c,
steam_workshop.c).

The list is a GET of network.workshop_url (empty: no list, only the items
already installed), read by workshop_browser_read_list:

	{
		"version": 1,
		"items": [
			{
				"id": "2962107814",
				"title": "Blood Gulch Remastered",
				"author": "Someone",
				"kind": "map",
				"size": 48211968,
				"updated": 1730764800,
				"description": "A remake of the classic."
			}
		]
	}

- version: 1. A document of another version is refused whole.
- id: the Workshop item's id (publishedfileid), 1 to 20 digits. Required.
- title: required; author, kind, description optional. Strings are UTF-8
  as it is; \u escapes only for ASCII (json_reader.h). Longer text is cut.
- kind: "map", "maps", "campaign" or "gametypes" (anything else shows as
  an item).
- size (bytes) and updated (Unix seconds): whole numbers, optional.
- Any other field is passed over, for later additions.
At most WORKSHOP_BROWSER_MAXIMUM_ITEMS items are read; the site sends them
in the order the Guide lists them.

The parsing (workshop_list.c) has no game, SDL or file system, so its tests
build anywhere (port/linux/tests/workshop_list_test.c,
tools/test_workshop_list.py).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef WORKSHOP_BROWSER_H
#define WORKSHOP_BROWSER_H

enum
{
	WORKSHOP_BROWSER_MAXIMUM_ITEMS = 128,
	WORKSHOP_BROWSER_ID_SIZE = 24,
	/* (Steam's titles are at most 128 characters: kept whole) */
	WORKSHOP_BROWSER_TITLE_SIZE = 160,
	WORKSHOP_BROWSER_AUTHOR_SIZE = 48,
	WORKSHOP_BROWSER_KIND_SIZE = 32,
	/* an item's description in its row: its start, for search */
	WORKSHOP_BROWSER_DESCRIPTION_SIZE = 400,
	/* the whole description, for its page (workshop_browser_description):
	Steam takes at most 8000 characters, kept whole with the markup out;
	longer, cut ending "..." */
	WORKSHOP_BROWSER_FULL_DESCRIPTION_SIZE = 8192,
	/* the largest list document read */
	WORKSHOP_BROWSER_MAXIMUM_DOCUMENT = 128 * 1024,
	WORKSHOP_BROWSER_PREVIEW_WIDTH = 768,
	/* the most pages of Steam's list the browser goes to */
	WORKSHOP_BROWSER_MAXIMUM_PAGES = 100,
};

/* where an item stands on this computer */
enum
{
	WORKSHOP_ITEM_NOT_INSTALLED = 0,
	/* SUBSCRIBE was pressed this run; Steam hasn't started it yet */
	WORKSHOP_ITEM_WAITING,
	/* its folder is there (or in Steam's downloads), its ModInfo.json not yet */
	WORKSHOP_ITEM_INSTALLING,
	WORKSHOP_ITEM_INSTALLED,
	/* the Steam bridge (steam_client_bridge.h) says Steam is downloading it */
	WORKSHOP_ITEM_DOWNLOADING,
	/* the game's own download of it stopped partway (STOP, the game closed,
	or a failure): its part kept in the game's own library for a GET to go on from */
	WORKSHOP_ITEM_STOPPED,
};

/* the setup rows at the top of the list, in order, while one isn't Ready */
enum
{
	WORKSHOP_SETUP_STEAM = 1,
	WORKSHOP_SETUP_SIGN_IN,
	WORKSHOP_SETUP_MCC,
	WORKSHOP_SETUP_FILES,
	/* the row of search, filters and sorts (not a setup step) */
	WORKSHOP_ROW_FIND,
	/* what blocks GET (no Steam link): LINK goes to SETTINGS' STEAM ACCOUNT */
	WORKSHOP_ROW_LINK,
	/* the list's end: Steam's next page (and the one before) */
	WORKSHOP_ROW_PAGE,
};

/* Steam's own tags on Halo CE's items, the ones that are something to play */
enum
{
	WORKSHOP_TAG_MULTIPLAYER = 1,
	WORKSHOP_TAG_CAMPAIGN = 2,
};

/* the list's filters (a chip shows only while some item has it) and sorts */
enum
{
	WORKSHOP_FILTER_ALL = 0,
	WORKSHOP_FILTER_MULTIPLAYER,
	WORKSHOP_FILTER_CAMPAIGN,
	WORKSHOP_FILTER_INSTALLED,
	WORKSHOP_FILTER_COUNT,
};

enum
{
	WORKSHOP_SORT_POPULAR = 0,
	WORKSHOP_SORT_NEW,
	WORKSHOP_SORT_TOP_RATED,
	WORKSHOP_SORT_UPDATED,
	WORKSHOP_SORT_NAME,
	WORKSHOP_SORT_COUNT,
};

enum
{
	WORKSHOP_STEP_READY = 0,
	WORKSHOP_STEP_TO_DO,
	WORKSHOP_STEP_WORKING,
	WORKSHOP_STEP_NOT_AVAILABLE,
};

/* the list */
enum
{
	WORKSHOP_LIST_NOT_SET_UP = 0,
	WORKSHOP_LIST_LOADING,
	WORKSHOP_LIST_LOADED,
	WORKSHOP_LIST_FAILED,
};

struct workshop_browser_item
{
	char id[WORKSHOP_BROWSER_ID_SIZE];
	char title[WORKSHOP_BROWSER_TITLE_SIZE];
	char author[WORKSHOP_BROWSER_AUTHOR_SIZE];
	char kind[WORKSHOP_BROWSER_KIND_SIZE];
	char description[WORKSHOP_BROWSER_DESCRIPTION_SIZE];
	long long size;
	long long updated;
	/* WORKSHOP_ITEM_*: the watcher's */
	int state;
	/* found installed, not on the site's list */
	int local;
	/* SUBSCRIBE pressed this run, and when (the downloader's word from
before it, a failure, not taken for the new try's) */
	int subscribed;
	unsigned long asked_time;
	/* the Steam bridge's: subscribed in Steam, and a download's bytes (or percent of 100) */
	int steam_subscribed;
	unsigned long long downloaded;
	unsigned long long total;
	/* the game's own download is trying a chunk again (the page says Retrying) */
	int retrying;
	/* the download's failure in a word or two ("Not owned"); "" none */
	char steam_error[16];
	/* Steam's tags it has (WORKSHOP_TAG_*) */
	int tags;
	/* a setup row (WORKSHOP_SETUP_*), not a Workshop item: 0 for an item */
	int setup;
	/* a setup row's WORKSHOP_STEP_* */
	int step;
	/* Steam's picture of it (its CDN, https only); "" none */
	char preview_url[200];
	/* who made it: Steam's id of its creator (the details'), "" unknown; its
	name goes in author once Steam says it */
	char creator[WORKSHOP_BROWSER_ID_SIZE];
	/* the games it is for (WORKSHOP_GAME_*, workshop_games.h): Steam's tags,
	or an installed item's ModInfo.json Engine; 0 unknown (our own list's) */
	int games;
};

/* an item of Steam's browse page and who made it (the page's own words) */
struct workshop_browser_author
{
	char id[WORKSHOP_BROWSER_ID_SIZE];
	char creator[WORKSHOP_BROWSER_ID_SIZE];
	/* "" when the page doesn't name them */
	char name[WORKSHOP_BROWSER_AUTHOR_SIZE];
};

/* ---------- the list's text (workshop_list.c) */

/* a list document: how many items were written to items, or -1 if it is not
one (not JSON of this form, or another version). An item without an id of
digits or a title is passed over */
int workshop_browser_read_list(const char *text, int length, struct workshop_browser_item *items, int maximum);
/* Steam's answer to ISteamRemoteStorage/GetPublishedFileDetails (no key):
how many Halo CE, Halo 2 or Halo 3 items of MCC's (consumer app 976730,
result 1, tagged for a game as workshop_games.h keeps them: their games in
games) were written, with their title, kind (campaign, multiplayer or, tagged both,
campaign+multiplayer), size when Steam
gives one, update time, creator's id and a plain description; -1 if it is not one */
int workshop_browser_read_details(const char *text, int length, struct workshop_browser_item *items, int maximum);
/* the same, with each item's whole plain description in full[index] (up to
WORKSHOP_BROWSER_FULL_DESCRIPTION_SIZE; NULL when it has none): the
caller frees each; all NULL when it returns -1 */
int workshop_browser_read_details_full(const char *text, int length, struct workshop_browser_item *items,
	int maximum, char **full);
/* Steam's result for the answer's first item (1: there; 9: Steam doesn't
show it, an item that is private, friends-only or removed), -1 when the
answer is not one */
long long workshop_browser_read_details_result(const char *text, int length);
/* the item ids on a page of Steam's public Workshop browse page, each once,
in the page's order: its list's items (the page carries the list as data),
or, on a page without it, the digits after each "filedetails/?id=": how many */
int workshop_browser_read_browse_ids(const char *text, int length, char (*ids)[WORKSHOP_BROWSER_ID_SIZE], int maximum);
/* the browse page's items with their creators and, where the page names
them, the creators' Steam names (the page carries its list as data: each
item's creator, and each creator's name): how many, in the page's order */
int workshop_browser_read_browse_authors(const char *text, int length, struct workshop_browser_author *authors,
	int maximum);
/* the browse page's count of pages (at most WORKSHOP_BROWSER_MAXIMUM_PAGES)
and of items for its search: 1 when it says (0 otherwise, both left as they
were) */
int workshop_browser_read_browse_pages(const char *text, int length, int *pages, int *total);
/* a Steam profile's public XML (steamcommunity.com/profiles/<id>/?xml=1): its
name, 1 when it has one */
int workshop_browser_read_profile_name(const char *text, int length, char *name, int size);
/* whether text is a Workshop item id: 1 to 20 digits */
int workshop_browser_id_valid(const char *text);
/* the page of an item in the Steam client: steam://url/CommunityFilePage/<id>; 0 for a bad id */
int workshop_browser_steam_url(const char *id, char *url, int size);
/* an item's picture address asking Steam's picture host for it at most
WORKSHOP_BROWSER_PREVIEW_WIDTH wide and as high (its own query, Steam's
"?imw=...&imh=...&ima=fit&impolicy=Letterbox"): pictures past
POSIX_UI_IMAGE_LARGEST can't be decoded, and the smaller copy is a tenth of
the bytes. 0 when it doesn't fit in out */
int workshop_browser_picture_url(const char *url, char *out, int size);
/* a kind's words ("Multiplayer", "Campaign", "Campaign + Multiplayer", "Game types", "Item") */
const char *workshop_browser_kind_name(const char *kind);
/* a state's word ("Installed") */
const char *workshop_browser_state_name(int state);
/* a size in bytes as "48 MB" ("" when unknown) */
void workshop_browser_size_text(long long size, char *text, int size_of_text);

/* ---------- the browser (workshop_browser.c) */

#ifndef WORKSHOP_LIST_ONLY

/* whether the section shows: on every desktop (its setup rows say what's missing) */
int workshop_browser_offered(void);
/* the section came into view: the list asked for (once a run unless it
failed, or again with force), the installed items looked for */
void workshop_browser_open(int force);
/* each frame while the section shows: the site's answer taken in, the
folders looked at every second or so. Returns how many items became
installed since the last call (their maps: mcc_maps_rescan) */
int workshop_browser_poll(void);
int workshop_browser_status(void);
int workshop_browser_count(void);
const struct workshop_browser_item *workshop_browser_item(int index);
/* an item's whole description (Steam's details, plain), copied into out
(WORKSHOP_BROWSER_FULL_DESCRIPTION_SIZE holds any): 1, or 0 when it isn't
known this run (the item's own, its start, is all there is) */
int workshop_browser_description(const char *id, char *out, int size);
/* SUBSCRIBE: through the Steam bridge when it is on and ready, else the
item's Steam page opened (platform_open_url); 0 for a bad index. For the
MCC row, steamcmd asked to install MCC's Halo CE files */
int workshop_browser_subscribe(int index);
/* the game's own Steam download is the downloader here (Steam's link is in SETTINGS) */
int workshop_browser_link_offered(void);
/* Steam's browse page shown (1 the first), and the next or the one before
asked for (each kept ten minutes); 0 when there is none that way */
int workshop_browser_page(void);
/* how many pages Steam has for the list's search (0: not known) */
int workshop_browser_page_count(void);
/* the game's own Steam download, once Steam is linked: turned on (the
link is the player's yes) and connected while the tab is open. Each frame */
void workshop_browser_link_follow(void);
/* an item's page in the Steam client: the way out when the game's own
download can't get it ("Not owned"); 0 for a setup row */
int workshop_browser_open_in_steam(int index);
int workshop_browser_page_next(void);
/* the list failed: asked again now (RETRY), 0 while a busy Steam asked to
be left alone (its seconds left in workshop_browser_busy_seconds, 0 when
it isn't busy) */
int workshop_browser_retry(void);
int workshop_browser_busy_seconds(void);
/* whether the list can go a page on (step 1) or back (-1) */
int workshop_browser_page_offered(int step);
int workshop_browser_page_previous(void);
/* a setup row's button: its word ("SIGN IN"), NULL for none; and pressing it */
const char *workshop_browser_setup_button(int index);
int workshop_browser_setup_press(int index);

/* ---------- a game's files from the player's own MCC (steam_bridge_title):
the Workshop tab's row for each game shown, and Halo 2's setup screen */

enum
{
	/* not offered here (a hidden game, no Steam way here) */
	WORKSHOP_TITLE_OFF = 0,
	/* its files are here */
	WORKSHOP_TITLE_READY,
	/* GET: the game's own Steam download takes them */
	WORKSHOP_TITLE_GET,
	/* Steam isn't linked yet: LINK first */
	WORKSHOP_TITLE_LINK,
	WORKSHOP_TITLE_GETTING,
	WORKSHOP_TITLE_FAILED,
	/* this Steam account has no MCC: the store page */
	WORKSHOP_TITLE_NOT_OWNED,
	/* the Steam client installs them (MCC > Properties > DLC) */
	WORKSHOP_TITLE_STEAM,
	/* STOP pressed: RESUME goes on from its part, DELETE deletes it */
	WORKSHOP_TITLE_STOPPED,
	/* the Android app: Steam being asked whether the account owns the game,
	and how much is to come (GET only once it says) */
	WORKSHOP_TITLE_CHECKING,
	/* that asking failed (offline, Steam busy): RETRY asks again */
	WORKSHOP_TITLE_CHECK_FAILED,
};

/* where a game's files stand (WORKSHOP_TITLE_*), and its value in words
("42%", "NOT OWNED", "READY") into value. WORKSHOP_TITLE_OFF for a game
no mode of the build plays (Halo: Reach; Halo 3: ODST unless its hidden pick
is the mode). Each frame is fine: the folders are
looked at again only after a download, or every few seconds */
int workshop_browser_title(int title, char *value, int value_size);
/* the button for it ("GET", "STOP", "RESUME", "RETRY", "STORE", "LINK", "OPEN STEAM"),
NULL for none; and pressing it (LINK is the caller's: 0 then) */
const char *workshop_browser_title_button(int title);
int workshop_browser_title_press(int title);
/* whether the game's files are here (its mode's own finder; MCC's install) */
int workshop_browser_title_found(int title);
/* whether a stopped or failed download of the game's files left its part
(the game's own download, none running); DELETE: that part deleted (after a
confirm: the Guide's) */
int workshop_browser_title_part_kept(int title);
int workshop_browser_title_discard(int title);
/* the list as shown: the setup rows, the find row, then the items the
filter and search keep, in the sort's order: Steam's page alone, its
installed items marked by their state; INSTALLED every installed item,
from any library, whatever the page. Popular, New, Top rated and
Updated ask Steam's page for that order (and the search's words), once per
change; A-Z sorts what is loaded. The search also keeps only the
loaded items (under INSTALLED, the installed ones) whose title, kind or
description has the words. While another page of Steam's is coming, the
list has none of the last one's */
int workshop_browser_filter(void);
int workshop_browser_sort(void);
const char *workshop_browser_search(void);
void workshop_browser_set_filter(int filter);
void workshop_browser_set_sort(int sort);
void workshop_browser_set_search(const char *text);
const char *workshop_browser_filter_name(int filter);
const char *workshop_browser_sort_name(int sort);
/* the game whose items the list shows (WORKSHOP_GAME_*): the game being
played when the section opens (Halo 2 or Halo 3 mode, else Halo CE), until
the player picks another; the games offered here (bits: Halo CE always,
Halo 2 and Halo 3 in a build with their mode); a pick of another, Steam's
page asked for it (page 1) */
int workshop_browser_game(void);
int workshop_browser_games(void);
void workshop_browser_set_game(int game);
/* whether an item's author asked that it not be played outside MCC: its
Workshop id on the map blacklist (the signed index's, map_repo.h). Such an
item never shows, can't be got, and its maps are never read */
int workshop_browser_opted_out(const char *id);
/* a step's word ("Ready", "To do", "Working", "Not available") */
const char *workshop_browser_step_name(int step);
/* the game's own Steam library and steamcmd's folder set (each frame is fine) */
void workshop_browser_own_library(void);
/* whether the item is in the game's own library (what its Workshop got),
not only in a Steam library of Steam's */
int workshop_browser_in_own_library(int index);
/* STOP on a GET: the download stopped, its part kept (GET goes on from
it); the Steam client's subscription undone where the GET made one (0 when
it isn't being got) */
int workshop_browser_cancel(int index);
/* whether the game's own download left a part of the item (stopped, or
failed) with no download of it running; DELETE: that part deleted (after a
confirm: the Guide's), the item back to Not installed */
int workshop_browser_part_kept(int index);
int workshop_browser_discard(int index);
/* the list failed, or the last page asked for did and the list is the one
before: "Offline" (no answer) or "Failed"; "" when it didn't */
const char *workshop_browser_list_why(void);
/* WORKSHOP FOLDER: the system's folder picker opened (0 where there is
none), and its answer taken each frame (the downloads' folder set) */
int workshop_browser_choose_folder(void);
void workshop_browser_folder_follow(void);
/* an installed item of steamcmd's, in the game's own library: REMOVE deletes
its folder (after a confirm: the Guide's), UPDATE downloads it again (Steam
says it changed since). Steam's own folders are never touched here */
int workshop_browser_removable(int index);
int workshop_browser_remove(int index);
int workshop_browser_update_offered(int index);
int workshop_browser_update(int index);
/* any Workshop item's picture by its id (installed, kept, else fetched from
Steam by its details): RGBA pixels, NULL until there is one */
const unsigned char *workshop_browser_picture_of(const char *id, int *width, int *height, int *serial);
/* the map lists' picture of a Workshop item's map (level mcc_maps\<id>\...)
whose package has none: Steam's picture of the item, when the Workshop tab
has kept one in the cache folder (never fetched for this). Pixels as
mcc_preview_image's, freed with mcc_preview_image_free; 0 if none */
struct mcc_preview_image;
int workshop_browser_cached_picture(const char *level, struct mcc_preview_image *image);

/* ---------- a join's missing Workshop map (browser_screen.c's offer) */

enum
{
	WORKSHOP_JOIN_IDLE = 0,
	WORKSHOP_JOIN_CONNECTING,
	WORKSHOP_JOIN_DOWNLOADING,
	WORKSHOP_JOIN_INSTALLED,
	WORKSHOP_JOIN_FAILED,
	/* waiting on Steam's link (the Guide's QR, scanned with the Steam app) */
	WORKSHOP_JOIN_LINKING,
};

/* network.workshop_downloads: WORKSHOP_JOIN_ASK, ALWAYS or NEVER */
enum { WORKSHOP_JOIN_ASK = 0, WORKSHOP_JOIN_ALWAYS, WORKSHOP_JOIN_NEVER };
int workshop_join_setting(void);
void workshop_join_set_setting(int setting);
/* the item fetched through the player's Steam (the client: subscribed;
steamcmd: downloaded), the bridge turned on for it (the player's yes):
0 with why (one or two words and what to do) when it can't be */
/* WORKSHOP_CHECK_*: the item asked of Steam (its details, no key) before
the player is asked: OK with Steam's own title and size for an item of
MCC's (consumer app 976730) tagged for the game being played (Halo1, or
Halo2 or Halo3 in those modes: halo2/h2_workshop_join.c); HIDDEN when Steam doesn't show
the item to everyone (private, friends-only or removed); REFUSED otherwise;
FAILED without an answer. workshop_join_check starts it (0: a bad id) */
enum { WORKSHOP_CHECK_NONE = 0, WORKSHOP_CHECK_ASKING, WORKSHOP_CHECK_OK, WORKSHOP_CHECK_REFUSED, WORKSHOP_CHECK_FAILED,
	WORKSHOP_CHECK_HIDDEN };
int workshop_join_check(const char *id);
int workshop_join_checked(char *title, int title_size, long long *size);
int workshop_join_start(const char *id, char *why, int size);
/* whether a download could start now without a step of the player's (the
game's own Steam download signed in, steamcmd installed and signed in, or
the Steam client open): 0 with why, a plain line, when not. Nothing is
started */
int workshop_join_ready(char *why, int size);
/* where it stands (WORKSHOP_JOIN_*), its bytes when Steam says, and why it
failed; INSTALLED once its folder has its ModInfo.json (the maps read
again: the join then checks the host's map as for any map) */
int workshop_join_poll(unsigned long long *done, unsigned long long *total, char *why, int size);
void workshop_join_cancel(void);

/* UNSUBSCRIBE (the bridge's Steam client backend only) */
int workshop_browser_unsubscribe(int index);
/* the picture of an item for its page, RGBA rows from the top, at most
WORKSHOP_BROWSER_PREVIEW_WIDTH wide and as high: an installed item's own (its
first map's thumbnail), else Steam's (its CDN), fetched only when asked for
here, on a thread, kept in the cache folder by item and update time. NULL
while there is none (yet); serial changes with the picture */
const unsigned char *workshop_browser_preview(int index, int *width, int *height, int *serial);
/* the section went out of view: the Steam bridge stopped */
void workshop_browser_close(void);
/* the Steam bridge's status for this computer (STEAM_BRIDGE_OFF when the
setting is off) */
int workshop_browser_bridge_status(void);

#if defined(HALO_MCC) && !HALO_MCC
/* no MCC maps in this build (HALO_MCC, halo_port_features.h): no Workshop,
the shared code's calls doing nothing, their arguments unevaluated */
#define workshop_browser_offered() 0
#define workshop_browser_picture_of(a0, a1, a2, a3) ((void)sizeof(a0), (void)sizeof(a1), (void)sizeof(a2), (void)sizeof(a3), (const unsigned char *)0)
#define workshop_browser_cached_picture(a0, a1) ((void)sizeof(a0), (void)sizeof(a1), 0)
#define workshop_join_setting() WORKSHOP_JOIN_NEVER
#define workshop_join_set_setting(a0) ((void)sizeof(a0), (void)0)
#define workshop_join_start(a0, a1, a2) ((void)sizeof(a0), (void)sizeof(a1), (void)sizeof(a2), 0)
#define workshop_join_check(a0) ((void)sizeof(a0), 0)
#define workshop_join_ready(a0, a1) ((void)sizeof(a0), (void)sizeof(a1), 0)
#define workshop_join_checked(a0, a1, a2) ((void)sizeof(a0), (void)sizeof(a1), (void)sizeof(a2), WORKSHOP_CHECK_FAILED)
#define workshop_join_poll(a0, a1, a2, a3) ((void)sizeof(a0), (void)sizeof(a1), (void)sizeof(a2), (void)sizeof(a3), WORKSHOP_JOIN_FAILED)
#define workshop_join_cancel() ((void)0)
#endif

#endif

#endif
