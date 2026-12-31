/*
BROWSER_SCREEN.C

The in-game server browser (configure.py
--game-browser): every game on the game list (port/linux/src/browser.c),
on a screen of its own over the menus, as the game's virtual keyboard is
(interface/virtual_keyboard.c): drawn and driven by code, not a widget of
the user interface's tags.

The list is the main source; the games heard on the brokers that it lacks
come after its own (browser_get_games), marked OpenCE (legacy) while it
answers. While it is down, the screen shows the games found directly and
says so in the footer (BROWSER_LIST_OFFLINE_NOTE). A game with a password
(never on the list: only its host's listing on the brokers has it) is
listed with a lock, and A asks for its password before joining it
(password_join).

The Multiplayer menu's ONLINE GAMES item opens it (ui_widget.c). Up and
down pick a game, left and right turn the page, A joins it through its
invite, as a web page's Join or an invite link would, and B goes back. Once
the invite's host answers and advertises its game through the tunnel, the
game is joined and its lobby opened (wait_for_host).

A game on a Custom Edition map (Halo PC's, announced as <file>@ce) or a
HaloMD map (announced as <file>@md: halo_map_families.h) is named as the
menus' map list names it (ui_map_list.c: Halo PC's own names, HaloMD's mod
list's, or the file's made readable), marked HALO PC or HALOMD as the game
list's web pages mark it, and pictured by Halo PC's own picture of it (one
of Halo PC's maps), else the site's (map_art.c: a stock map without Halo
PC's ui.map), else a card with its name in its family's color. It is
joined only with the map in its family's folders (and on a build with Halo
PC map support, HALO_CUSTOM_EDITION): else its details say what is missing,
and A says so rather than join. A Custom Edition map can instead be
downloaded from the community map repositories (map_download.c, as
network.map_downloads says): A joins the game's invite, and once its host
advertises the game, the screen offers the map (Yes, No, Don't ask again),
downloads it with its progress shown (B cancels), checks it against the
host's version of it, and joins. When the repositories don't give it, the
game's host may, as network.map_downloads_from_host says (map_download.c,
"From the host"): at its default the first time asks whether maps may come
from other players at all (Allow or Don't allow, the answer written:
"always" or "off"); "ask" chosen offers it from the host each time with a
word that the file comes from the host, not from us, and isn't checked as
our site checks maps (Yes, No, Don't ask again, which turns "always" on);
"always" goes on without asking. That download
(map_share_client.c's map_share_player_start) joins the host as a machine
with no player, shows its progress the same way (B cancels), leaves the
host's game once the file is whole, and joins again once it passes its
checks. A game left for want of such a map
(cache_files_map_present: a join through another screen, or the host moving
its game on to the map, as a dedicated server's playlist does) opens this
screen over the main menu with the same offer, and joins that host again,
in its next lobby or its game in progress (the game's protocol has the host
wait a minute at most for a machine to load a map, too short for most
downloads, so the game is left and joined again). If the map is not
downloaded after all, Online Games closes and the main menu says the map is
missing, as without the downloader.

LB and RB switch between the list's views (_view_*): ALL, CHUPATHINGY +
PUBLIC (every game but OpenCE's dedicated servers; the first a session
shows, as display.online_games_view says), CHUPATHINGY (our servers and
Delta hosts) and OPENCE (OpenCE's dedicated servers). Each is sorted with
the most players first, the chosen order breaking ties. In ALL and OPENCE
the empty OpenCE dedicated servers are one row at the end, EMPTY SERVERS,
which A opens and closes (display.opence_empty_servers "shown" lists them
instead).

Start opens Delta Profile (profile_screen.c), which links an unlinked copy;
with display.delta_profile off, Start opens Link Profile over the list
while this copy is not linked to a profile (browser_profile_linked), else
the web page. Link Profile is for where no web browser opens: a code (and a
QR code) to type at the game list's /connect page on another device, then
the profile it was typed for, to confirm with A or refuse with B
(browser.c).

The menus' pointer (the mouse, or the touchscreen's taps and drags:
halo_ui_pointer.h) works it as the PC menus' lists: a click on a game picks
it and a click on the picked game joins it, the wheel steps through the
pages of games (a drag through the games), a click on a button's prompt
presses that button, and the right button is B.
*/

#ifdef HALO_GAME_BROWSER

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "cseries/errors.h"
#include "cutscene/cinematics.h"
#include "halo_map_families.h"
#include "mcc_cache.h"
#include "mcc_maps.h"
#include "mcc_workshop.h"
#include "input/input.h"
#include "interface/event_manager.h"
#include "interface/interface.h"
#include "rasterizer/rasterizer.h"
#include "text/draw_string.h"
#include "bitmaps/bitmap_group.h"
#include "interface/ui_widget.h"
#include "interface/virtual_keyboard.h"
#include "tag_files/tag_groups.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "interface/player_ui.h"
#include "saved games/player_profile.h"
#include "saved games/saved_game_files.h"
#include "networking/network_game_globals.h"
#include "networking/network_client_manager.h"
#include "../src/browser.h"
#include "network_service.h"
#include "delta.h"
#include "halo_port_limits.h"
#include "halo_join_reasons.h"
#include "game_assets.h"
#include "network_rules.h"
#include "shadowrun_mode.h"
#include "../src/browser_ping.h"
#include "../src/campaign_levels.h"
#include "../src/map_art.h"
#include "../src/map_download.h"
#include "../src/map_repo.h"
#include "../src/workshop_browser.h"
#include "../src/workshop_decisions.h"
#include <time.h>
#include "../src/playlist_download.h"
#include "../src/ui_overlay.h"
#include "loading_screen.h"
#include "lobby_screen.h"
#include "halo_ui_map_list.h"
#include "halo_ui_pointer.h"
#include "titles.h" /* port: port/linux/game/titles.c */
#include "halo2_mode.h" /* port: port/linux/game/halo2_mode.c */
#ifdef HALO_HOST_MAP_DOWNLOADS
#include "map_share.h"
#endif
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
#include "halo_profile_screen.h"

boolean pc_menus_chupathingy(void);
boolean pc_menu_delta_profile_open(void);
#endif
/* the screens drawn over this one (ui_widget.c's, after it) */
boolean moderation_screen_active(void);
boolean invite_prompt_active(void);
#ifndef HALO_CONSOLE_NO_CONTROLS
boolean controls_screen_active(void);
#endif
#ifdef HALO_GUIDE
boolean guide_active(void);
/* guide.c's: the Guide opened on SETTINGS' row of a key (STEAM ACCOUNT, its QR up) */
void guide_open_setting(char const *key);
/* ... and on its Workshop page (the store link there) */
void guide_open_workshop(void);
#endif

/* ---------- constants */

enum
{
	/* (event_manager.c's event types, which it keeps to itself) */
	BROWSER_EVENT_LEFT_STICK = 1,
	BROWSER_EVENT_BUTTON = 3,

	SOUND_CURSOR = 1,

	ROWS_PER_PAGE = 8,
	STATUS_DURATION = 6000,
	/* a picked game's host answers this soon, or it is given up on */
	CONNECT_TIMEOUT = 15000,
	/* the screen takes no A this soon after it opens */
	OPEN_SETTLE = 600,
	/* nor a button this soon after Link Profile's panel opens or closes (a
	press seen twice would close it, or the screen) */
	CONNECT_SETTLE = 400,
	/* a held direction: the first repeat waits this long, then it repeats
	this often; a gap longer than the last is a new press */
	STEP_FIRST_REPEAT_DELAY = 350,
	STEP_REPEAT_INTERVAL = 110,
	STEP_RELEASE_GAP = 150,
	/* whether the selected game's Halo PC map is in its family's folders,
	asked again this often */
	CE_MAP_CHECK_INTERVAL = 1000,
	/* and a list's names (opence_names) asked again one at a time, at
	least this long after the last one's asking ended */
	CE_MAP_REFRESH_SPACING = 50,
	/* names never asked about, asked in one look at the list for at most
	this long (one at least); the rest the next frame (name_opence_mcc_maps) */
	CE_MAP_FIRST_ASK_BUDGET = 4,
	/* a failed download of the map a game was left for, shown this long
	before the join is given up (A or B sooner) */
	OFFER_FAILED_REJOIN_MILLISECONDS = 8000,
	/* the places the pointer presses a button, drawn each frame */
	MAXIMUM_TARGETS = 24,
	/* the list fetched again this often while the screen is up */
	BROWSER_SCREEN_FETCH_MILLISECONDS = 250,
};

/* OpenCE's bare name of a map this machine has neither as a Custom Edition
nor as an MCC map (ce_map_ask_host): the list's words for it */
#define ASK_HOST_TEXT "Map not installed."
#define ASK_HOST_TITLE "Custom Edition or MCC map"

/* whether a game's map can be played here (ce_map_state) */
enum
{
	/* an Xbox map */
	_ce_map_none,
	/* a Halo PC (Custom Edition or HaloMD) map, in its family's folders */
	_ce_map_present,
	/* a Halo PC map this machine lacks */
	_ce_map_missing,
	/* a Halo PC map, on a build without HALO_CUSTOM_EDITION */
	_ce_map_unsupported,
	/* a Halo PC map, without Custom Edition's resource maps here
	(map_family_resources_ready): never downloaded, since it could not be
	played */
	_ce_map_no_resources,
};

/* a Custom Edition map offered for the game being joined (map_download.c) */
enum
{
	_offer_none,
	/* asking whether to download it */
	_offer_asking,
	/* the repositories didn't give it: asking whether to download it from
	the game's host (network.map_downloads_from_host "ask") */
	_offer_asking_host,
	_offer_downloading,
	/* the download failed: why, until B */
	_offer_failed,
	/* one of Halo PC's own maps, never downloaded: where to copy it from,
	until B (map_archive_stock_name) */
	_offer_stock,
};

/* a playlist's map set offered for the game being joined
(playlist_download.c; docs/playlist-maps.md) */
enum
{
	_playlist_none,
	/* its manifest fetched and the folders looked through */
	_playlist_checking,
	/* asking whether to download the missing files (or, with none to
	download, saying which are the player's own to copy) */
	_playlist_asking,
	_playlist_downloading,
	/* done with some not installed, or failed: why, then A joins */
	_playlist_result,
};

/* the multiplayer maps' names in the menus */
static char const *const map_names[][2] =
{
	{ "beavercreek", "Battle Creek" }, { "bloodgulch", "Blood Gulch" }, { "boardingaction", "Boarding Action" },
	{ "carousel", "Derelict" }, { "chillout", "Chill Out" }, { "damnation", "Damnation" },
	{ "hangemhigh", "Hang 'Em High" }, { "longest", "Longest" }, { "prisoner", "Prisoner" },
	{ "putput", "Chiron TL34" }, { "ratrace", "Rat Race" }, { "sidewinder", "Sidewinder" }, { "wizard", "Wizard" },
};

/* the list's orders, after the players (RT steps through them, LT back;
LB and RB are the views') */
enum
{
	SORT_PLAYERS,
	SORT_NAME,
	SORT_MAP,
	SORT_TYPE,
	/* (the shortest round trip first; games not measured last) */
	SORT_PING,

	NUMBER_OF_SORTS
};

/* the list's views, LB and RB between them (display.online_games_view the
first a session shows): every game; ours and every player's public game
(OpenCE players' too), without OpenCE's dedicated servers; ours alone (our
servers and Delta hosts); and OpenCE's dedicated servers alone */
enum
{
	_view_all,
	_view_public,
	_view_chupathingy,
	_view_opence,

	NUMBER_OF_VIEWS
};

static char const *const view_names[NUMBER_OF_VIEWS] = { "ALL", "CHUPATHINGY + PUBLIC", "CHUPATHINGY", "LEGACY" };
/* (display.online_games_view's words for them) */
static char const *const view_keys[NUMBER_OF_VIEWS] = { "all", "public", "chupathingy", "opence" };

/* the longest password (Server Setup's, menu_functions.c), and a key
stroke's modifier for control (input_xbox.c's, as menu_functions.c has it) */
#define PASSWORD_LENGTH 32
#define KEY_MODIFIER_CONTROL_BIT 1

/* ---------- globals */

static struct
{
	boolean active;
	short selected;
	short count;
	/* (and room for the empty servers' row: fold_row) */
	struct browser_game games[BROWSER_MAXIMUM_GAMES + 1];
	/* when the list was last fetched (system_milliseconds; 0: never), and
	whether its view folded the empty servers then (view_folds, read once
	a fetch: compare_games asks it of every pair) */
	unsigned long fetch_time;
	boolean folds;
	/* the view shown (_view_*), kept for the session once chosen (the
	first from display.online_games_view); the games in it (the empty
	servers' row not one), and their players */
	boolean view_chosen;
	short view;
	short listed;
	long listed_players;
	/* the empty OpenCE dedicated servers of the ALL and OPENCE views: their
	row (NONE: none, or display.opence_empty_servers "shown"), how many, and
	whether A opened it (closed each session) */
	short fold_row;
	short empty_count;
	boolean empty_open;
	char status[96];
	unsigned long status_time;
	short sort;
	/* a game picked: its invite, while its host's game is waited for */
	boolean connecting;
	char connecting_invite[BROWSER_INVITE_LENGTH + 1];
	char connecting_name[64];
	unsigned long connecting_time;
	/* when the screen opened (the menu's A that opened it picks nothing) */
	unsigned long opened_time;
	/* the last game's map asked of its family's folders, and the answer
	(ce_map_state) */
	char ce_map[BROWSER_MAP_LENGTH];
	short ce_map_answer;
	unsigned long ce_map_time;
	/* Link Profile's panel up, and what it shows (browser.c's, each frame);
	when it last opened, closed or asked for a code */
	boolean connect_open;
	unsigned long connect_changed_time;
	struct browser_connect connect;
	/* the game being joined: whether its host's advertised map was checked
	(wait_for_host) */
	boolean connecting_map_checked;
	/* the host's advertisement, once found, and whether the lobby's preview
	of a game under way was shown for this join (lobby_screen.c) */
	struct network_invite_advertisement connecting_advertisement;
	boolean connecting_advertised;
	boolean connecting_previewed;
	/* it was let through only to ask its host which map it plays
	(ce_map_ask_host): a Custom Edition map that can't be had is given up
	when the host names it (wait_for_host) */
	boolean connecting_asked_host;
	/* the join screen (display.join_screen: draw_join_screen): up last
frame (a new one starts its loop from black), and debug.join_screen's
preview (_join_screen_connecting or _join_screen_downloading, its start) */
	boolean join_screen_up;
	short join_preview;
	unsigned long join_preview_time;
	/* a Custom Edition map the game being joined needs (_offer_*): its
	file's name, the host's version of it (its header's checksum, 0 if not
	known), "Don't ask again" ticked, and the download's progress */
	short offer;
	char offer_file[32];
	/* (the name the player knows it by: a hashed name's base, map_archive.h;
	a Workshop item's whole Steam title, which can be long) */
	char offer_display[132];
	/* (a stock map's panel: heading and two lines, from map_family_stock_need) */
	char offer_stock_first[96];
	char offer_stock_second[160];
	unsigned long offer_version;
	/* (Chupathingy maps has it too, as the index held says: the offer names
	it beside the community repositories) */
	boolean offer_ours;
	/* the map is an MCC Workshop item (browser_screen_workshop_missing): its
	id; offer_display is its title */
	boolean offer_workshop;
	char offer_workshop_id[24];
	/* (why a Workshop item wasn't fetched: the Workshop's own short sentence) */
	char offer_workshop_why[96];
	/* (a game picked in the list whose MCC map is missing: its invite, the
	game joined once Steam has put the item in place; empty for none) */
	char offer_join_invite[BROWSER_INVITE_LENGTH + 1];
	/* (Steam's own word on the item, asked before the player is:
	WORKSHOP_CHECK_*, and its size in bytes, 0 unknown) */
	int offer_workshop_check;
	long long offer_workshop_size;
	boolean offer_dont_ask;
	/* the first map from a host, the setting never chosen: Allow or Don't
	allow, the answer kept (map_download_host_first) */
	boolean offer_host_first;
	struct map_download_progress offer_progress;
	/* when it was offered (the A that joined, still held, answers nothing) */
	unsigned long offer_time;
	/* a join left for want of that map (browser_screen_map_missing), to be
	joined again once it is downloaded: its invite (empty: a game of the
	local network) and its host's identifier (12 hex digits, as an invite
	starts) */
	boolean rejoin_pending;
	/* a game left for one of Halo PC's own maps (browser_screen_map_missing):
	its panel opened over the main menu, and Online Games closed with it */
	boolean stock_pending;
	boolean offer_closes_screen;
	/* (the Steam Deck build) the join left was lost to this machine's sleep
	or stop, not for a map: joined again at once (browser_screen_host_lost) */
	boolean wake_rejoin;
	char rejoin_invite[BROWSER_INVITE_LENGTH + 1];
	char rejoin_host[13];
	/* what the last frame drew for the pointer: the button each prompt
	presses, and the list's first game (none: the list not drawn) */
	short target_count;
	struct
	{
		float x0, y0, x1, y1;
		short button;
		/* a column's head: the order it puts the list in (NONE: a button) */
		short sort;
		/* a view's tab: the view it shows (NONE: none) */
		short view;
	} targets[MAXIMUM_TARGETS];
	short drawn_first;
	/* where the pointer was last (a game under it is chosen when it
	moves) */
	short pointer_x, pointer_y;
	/* a playlist's map set (_playlist_*): the game's invite it is offered
	for, the playlist answered last (its offer not made again this run),
	"Don't ask again" ticked, and what the check and download say */
	short playlist_offer;
	char playlist_invite[BROWSER_INVITE_LENGTH + 1];
	char playlist_answered[33];
	boolean playlist_dont_ask;
	unsigned long playlist_time;
	struct playlist_status playlist_status;
	/* a game with a password picked (its listing's lock: browser.c's
	browser_unlock_game): its panel up while the password is typed, the
	game's invite and name, what is typed, whether the last one was wrong,
	and when the panel opened */
	boolean password_open;
	boolean password_wrong;
	char password_invite[BROWSER_INVITE_LENGTH + 1];
	char password_name[64];
	char password_text[PASSWORD_LENGTH + 1];
	unsigned long password_time;
	/* the on-screen keyboard up for it (a controller's A on the empty
	box), and what it types */
	boolean password_keyboard;
	wchar_t password_keyboard_text[PASSWORD_LENGTH + 1];
} browser_screen;

/* ---------- private code */

static void set_status(
	char const *text)
{
	csstrncpy(browser_screen.status, text, sizeof(browser_screen.status) - 1);
	browser_screen.status[sizeof(browser_screen.status) - 1] = 0;
	browser_screen.status_time = system_milliseconds();
}

static void utf8_text(unsigned short const *name, long length, char *text, long size);
static void utf8_whole(char *text);

/* a game's map: its file's name (the path's last part, without a Halo PC
map's @ce or @md), and its family (halo_map_families.h) */
static short map_file(
	char const *path,
	char *file,
	long size)
{
	return map_family_parse_listed(path, file, size);
}

static short map_family(
	char const *path)
{
	return map_family_parse_listed(path, NULL, 0);
}

#ifdef HALO_HALO2
/* (halo2/h3_menu_basic.c) a Halo 3 map's name and picture as Halo 3's menus
have them */
char const *h3_menu_basic_map_title(char const *file);
unsigned char const *h3_menu_basic_map_picture(char const *file, int *width, int *height, int *serial);
#ifdef HALO_REACH
#include "reach/reach_level.h"
#endif

/* a Halo 3 map's file (<file>@halo3, Halo 3 mode's own) into file: FALSE
for any other map, or outside Halo 3 mode */
static boolean halo3_map_file(
	char const *path,
	char *file,
	long size)
{
	char pack[MAP_PACK_ID_LENGTH + 1];

	if (!halo3_mode_active() || !map_family_pack_id(path, pack, sizeof(pack)) || _stricmp(pack, HALO3_MODE_PACK_ID))
		return FALSE;
	map_file(path, file, size);
	return TRUE;
}
#endif

/* the campaign's levels in the menus' words, for the co-op games the list
shows (a level's scenario is its file's name), in campaign_levels.h's order */
static char const *const campaign_names[CAMPAIGN_LEVEL_COUNT] =
{
	"The Pillar of Autumn", "Halo", "The Truth and Reconciliation", "The Silent Cartographer",
	"Assault on the Control Room", "343 Guilty Spark", "The Library", "Two Betrayals", "Keyes", "The Maw",
};

/* a campaign level's name from its file's, or NULL for a map that is not one */
static char const *campaign_name(
	char const *file)
{
	int level = campaign_level_index(file);

	return level >= 0 ? campaign_names[level] : NULL;
}

static boolean mcc_map_item(char const *map, char *id, long size);

/* a game's map as players name it: an Xbox map's name in the menus, or a
Custom Edition map's as the menus' map list names it */
static char const *map_display_name(
	char const *path,
	char *text,
	long size)
{
	char file[BROWSER_MAP_LENGTH];
	long index;
	short family = map_file(path, file, sizeof(file));

	/* (the Shadowrun mode's arenas: Halo Classic Hub's names) */
	if (shadowrun_mode_map_name(file))
		return shadowrun_mode_map_name(file);
#ifdef HALO_HALO2
	/* (Halo 3 mode's maps, <file>@halo3: the names its menus give them, "The
	Pit" for cyberdyne, not the file's) */
	{
		char halo3_file[BROWSER_MAP_LENGTH];

		if (halo3_map_file(path, halo3_file, sizeof(halo3_file)) && h3_menu_basic_map_title(halo3_file))
		{
			snprintf(text, (size_t)size, "%s", h3_menu_basic_map_title(halo3_file));
			return text;
		}
	}
#endif

	/* (an MCC map, mcc_maps\<package>\<map>: this machine's catalog's name
	for it (a Workshop item's title, "Blood Gulch" for 20.map) or its Steam
	item's, else as the map list names it, or its file's name with the [MCC]
	mark when this machine has not got it; a file that is just a number, "20"
	for mcc_maps\3477809506\20, names nothing, so it says what it is) */
	if (mcc_level_name(path))
	{
		wchar_t name[48];
		unsigned short characters[48];
		char const *last = path;
		char item_id[24], item_title[64] = "";
		short catalog = mcc_maps_find(path);
		long length;

		if (mcc_map_item(path, item_id, sizeof(item_id)) &&
			!mcc_maps_workshop_title(item_id, item_title, sizeof(item_title)))
		{
			item_title[0] = 0;
		}
		if (mcc_workshop_map_title(path, catalog != NONE ? mcc_maps_name(catalog) : NULL, item_title, text,
			(unsigned)size))
		{
			return text;
		}
		ui_map_list_map_name(path, name, NUMBEROF(name));
		for (length = 0; length < NUMBEROF(name) && name[length]; length++)
			characters[length] = (unsigned short)name[length];
		utf8_text(characters, length, text, size);
		while (strpbrk(last, "\\/"))
			last = strpbrk(last, "\\/") + 1;
		if (text[0] ? !text[strspn(text, "0123456789")] : last[0] && !last[strspn(last, "0123456789")])
			snprintf(text, (size_t)size, "Workshop map");
		else if (!text[0])
			snprintf(text, (size_t)size, "%s [MCC]", last);
		return text;
	}
	if (family != _map_family_xbox)
	{
		wchar_t name[48];
		unsigned short characters[48];
		long length;

		ui_map_list_map_name(path, name, NUMBEROF(name));
		for (length = 0; length < NUMBEROF(name) && name[length]; length++)
			characters[length] = (unsigned short)name[length];
		utf8_text(characters, length, text, size);
		/* (the file's name as it is, if nothing else names it) */
		if (!text[0])
			snprintf(text, (size_t)size, "%s", file);
		return text;
	}
	for (index = 0; index < NUMBEROF(map_names); index++)
	{
		if (!csstrcmp(file, map_names[index][0]))
			return map_names[index][1];
	}
	if (campaign_name(file))
		return campaign_name(file);
	/* (the path's last part, as it was) */
	snprintf(text, (size_t)size, "%s", file);
	return text;
}

/* a listed game's map as players name it: an Xbox map pack's by the name
its host announces ("Gothra": a player without the pack has no other), any
other as map_display_name names it */
static char const *game_map_display_name(
	struct browser_game const *game,
	char *text,
	long size)
{
	if (map_family(game->map) == _map_family_pack && game->map_title[0])
	{
		snprintf(text, (size_t)size, "%s", game->map_title);
		return text;
	}
	/* (an MCC map this machine hasn't got: its name as the host or the
	list says it, "Blood Gulch", in place of its file's. Its MCC badge
	shows beside it) */
	if (mcc_level_name(game->map) && mcc_maps_find(game->map) == NONE && game->map_title[0])
	{
		snprintf(text, (size_t)size, "%s", game->map_title);
		return text;
	}
	return map_display_name(game->map, text, size);
}

/* (map_family_listed_mcc's levels: this machine's MCC catalog) */
static char const *mcc_level_at(
	long index,
	void *context)
{
	(void)context;
	return mcc_maps_level_name((short)index);
}

/* OpenCE's hosts list a game on an MCC map by the map's file alone, as they
do a Custom Edition map (tools/tests/opence_mcc: "portent" for
mcc_maps\<item id>\portent). What this machine makes of each such name,
asked of its folders at most every CE_MAP_CHECK_INTERVAL: its MCC level of
that file (map_family_listed_mcc), else whether it has a Custom Edition
map by it. One for each game a list holds, so a list's every name is kept.
A name not asked about before is asked at once; one whose answer is old is
asked again only CE_MAP_REFRESH_SPACING after the last asking ended, and
keeps its old answer till then. Asked together, a list's names all came due
in the same frame, which then asked about each of them again, every second:
a map's six places and the three resource maps' three each, some fifteen
files a name. A stutter each second on a desktop's disk; on the Switch's
card, where a list of twenty took longer than a second to ask about, every
frame */
static struct
{
	char listed[BROWSER_MAP_LENGTH];
	char level[BROWSER_MAP_LENGTH];
	boolean ce_present;
	/* (as ce_map_stock and ce_map_downloadable say of a missing one: one
	of Halo PC's own, or one that may be downloaded) */
	boolean stock;
	boolean downloadable;
	unsigned long time;
} opence_names[BROWSER_MAXIMUM_GAMES];

/* whether a game is one OpenCE lists by a bare file name from network
version 42 on (when its hosts play MCC maps); a game our own hosts list
(they say their platform, and name an MCC map in full) never is */
static boolean opence_bare_name(
	struct browser_game const *game)
{
	return game->version >= MAP_FAMILY_OPENCE_MCC_VERSION && !game->has_platform && game->map[0] &&
		!strpbrk(game->map, "\\/@") && map_family(game->map) == _map_family_custom_edition;
}

/* a bare name's slot in opence_names (NONE: never asked about) */
static long opence_name_find(
	char const *map)
{
	long entry;

	for (entry = 0; entry < (long)NUMBEROF(opence_names); entry++)
	{
		if (opence_names[entry].listed[0] && !csstrcasecmp(opence_names[entry].listed, map))
			return entry;
	}
	return NONE;
}

/* the answer for a bare name (opence_names), asked of the folders when
never asked or old; past the last slot, the oldest name's slot taken */
static long opence_name_entry(
	char const *map,
	long version)
{
	static long next;
	/* (when the last asking ended) */
	static unsigned long asked;
#ifdef HALO_CUSTOM_EDITION
	/* (whether Custom Edition's resource maps are there, the same for every
	name: asked of their files once a CE_MAP_CHECK_INTERVAL, not again for
	each name. A list's first names, all asked in the frame the screen
	opened, asked it each time: nine files a name, #2932) */
	static boolean resources_ready;
	static unsigned long resources_time;
	static boolean resources_known;
#endif
	long found = opence_name_find(map);

	if (found != NONE && (system_milliseconds() - opence_names[found].time <= CE_MAP_CHECK_INTERVAL ||
		system_milliseconds() - asked < CE_MAP_REFRESH_SPACING))
	{
		return found;
	}
	if (found == NONE)
	{
		found = next;
		next = (next + 1) % (long)NUMBEROF(opence_names);
	}
	csstrncpy(opence_names[found].listed, map, sizeof(opence_names[found].listed) - 1);
	opence_names[found].listed[sizeof(opence_names[found].listed) - 1] = 0;
	opence_names[found].ce_present = FALSE;
	opence_names[found].stock = map_archive_stock_name(map) != 0;
	opence_names[found].downloadable = FALSE;
#ifdef HALO_CUSTOM_EDITION
	opence_names[found].ce_present = ui_map_list_map_present(map);
	if (!resources_known || system_milliseconds() - resources_time > CE_MAP_CHECK_INTERVAL)
	{
		resources_ready = map_family_resources_ready(NULL, 0);
		resources_time = system_milliseconds();
		resources_known = TRUE;
	}
	opence_names[found].downloadable = resources_ready && map_download_possible(map);
#endif
	if (!map_family_listed_mcc(map, version, opence_names[found].ce_present, mcc_level_at, mcc_maps_count(FALSE),
		NULL, opence_names[found].level, sizeof(opence_names[found].level)))
	{
		opence_names[found].level[0] = 0;
	}
	opence_names[found].time = asked = system_milliseconds();
	return found;
}

/* such games named by this machine's MCC level of their map's file, so
the list marks them MCC, shows their Workshop item and lets them be
joined; the join checks the host's content fingerprint as for any MCC game
(mcc_identity.c). A name with no MCC level here, or a Custom Edition map
here by it, stays as it was. Names never asked about are asked for at most
CE_MAP_FIRST_ASK_BUDGET a look (one at least), and a game whose name waits
is left out of the list till it is asked, a frame or a few later, never
shown by a name this machine may know better. All asked at once, the
first list's names locked up the frame the screen opened in (#2932).
spread FALSE: every name asked now, every game kept (a link's game, looked
up once). The games kept, from the first */
static long name_opence_mcc_maps(
	struct browser_game *games,
	long count,
	boolean spread)
{
	long index, entry, kept = 0;
	unsigned long started = system_milliseconds();
	boolean asked_new = FALSE;

	for (index = 0; index < count; index++)
	{
		if (opence_bare_name(&games[index]))
		{
			if (opence_name_find(games[index].map) == NONE)
			{
				if (spread && asked_new && system_milliseconds() - started >= CE_MAP_FIRST_ASK_BUDGET)
					continue;
				asked_new = TRUE;
			}
			entry = opence_name_entry(games[index].map, games[index].version);
			if (opence_names[entry].level[0])
				snprintf(games[index].map, sizeof(games[index].map), "%s", opence_names[entry].level);
		}
		if (kept != index)
			games[kept] = games[index];
		kept++;
	}
	return kept;
}

/* whether a listed game's map is a bare name of OpenCE's that this machine
has neither as an MCC map nor as a Custom Edition map
(map_family_opence_unknown): either it may be, and only its host's own name
for it says which (ce_map_ask_host) */
static boolean opence_map_unknown(
	struct browser_game const *game)
{
	long entry;

	if (!opence_bare_name(game))
		return FALSE;
	entry = opence_name_entry(game->map, game->version);
	return map_family_opence_unknown(game->map, game->version, game->has_platform != 0,
		opence_names[entry].ce_present, opence_names[entry].level[0] != 0);
}

/* whether a game's map can be played here: an Xbox map, or a Custom Edition
or HaloMD map in its family's folders, missing, or on a build without them;
the folders asked again when fresh, or for another map, or now and then */
static short ce_map_state(
	struct browser_game const *game,
	boolean fresh)
{
	char file[BROWSER_MAP_LENGTH];
	short family = map_file(game->map, file, sizeof(file));

	/* (an MCC map: in this machine's MCC catalog, or missing; never
	downloaded: an MCC Workshop item comes from Steam) */
	if (mcc_level_name(game->map))
	{
		if (fresh)
			mcc_maps_rescan();
		return mcc_maps_find(game->map) != NONE ? _ce_map_present : _ce_map_missing;
	}
	if (family == _map_family_xbox)
		return _ce_map_none;
#ifdef HALO_CUSTOM_EDITION
	if (fresh || strcmp(browser_screen.ce_map, game->map) ||
		system_milliseconds() - browser_screen.ce_map_time > CE_MAP_CHECK_INTERVAL)
	{
		csstrncpy(browser_screen.ce_map, game->map, sizeof(browser_screen.ce_map) - 1);
		browser_screen.ce_map[sizeof(browser_screen.ce_map) - 1] = 0;
		browser_screen.ce_map_answer = family != _map_family_pack && !map_family_resources_ready(NULL, 0) ?
			_ce_map_no_resources : ui_map_list_map_present(game->map) ? _ce_map_present : _ce_map_missing;
		browser_screen.ce_map_time = system_milliseconds();
	}
	return browser_screen.ce_map_answer;
#else
	(void)fresh;
	(void)family;
	return _ce_map_unsupported;
#endif
}

/* whether a game's missing map may be downloaded (a Custom Edition map,
as network.map_downloads says: map_download.c) */
static boolean ce_map_downloadable(
	struct browser_game const *game)
{
	char file[BROWSER_MAP_LENGTH];

	return map_file(game->map, file, sizeof(file)) == _map_family_custom_edition &&
		ce_map_state(game, FALSE) == _ce_map_missing && map_download_possible(file);
}

/* whether a game's missing map is one of Halo PC's own (map_archive.h):
never downloaded, the player told to copy it from their install */
static boolean ce_map_stock(
	struct browser_game const *game)
{
	char file[BROWSER_MAP_LENGTH];

	return map_file(game->map, file, sizeof(file)) == _map_family_custom_edition &&
		ce_map_state(game, FALSE) == _ce_map_missing && map_archive_stock_name(file);
}


/* whether a game's missing MCC map is a Steam Workshop item this machine can
get through the player's own Steam (network.workshop_downloads): the list
offers it on A, and joins the game once it is in place. Never shared by a
host: Workshop content comes from Steam */
static boolean mcc_workshop_offerable(
	struct browser_game const *game)
{
#if defined(HALO_CUSTOM_EDITION) && !defined(HALO_SERVER) && (!defined(HALO_ANDROID) || defined(HALO_PORT_ANDROID_STEAM))
	char id[24];

	return mcc_map_item(game->map, id, sizeof(id)) && ce_map_state(game, FALSE) == _ce_map_missing &&
		workshop_join_setting() != WORKSHOP_JOIN_NEVER && workshop_browser_offered();
#else
	(void)game;
	return FALSE;
#endif
}

/* whether a game's missing map is OpenCE's bare name of one this machine
has neither as a Custom Edition nor as an MCC map, and is neither one of
Halo PC's own nor one that may be downloaded (map_family_missing_kind:
those come first, as they always did): the list says it may be either,
and lets it be joined so the host's own name for it decides (wait_for_host:
a Custom Edition map that can't be had given up there, an MCC map's
Workshop item offered when the join is refused, mcc_identity.c) */
static boolean ce_map_ask_host(
	struct browser_game const *game)
{
	long entry;

	/* (only OpenCE's bare names, each asked of the folders at most every
	CE_MAP_CHECK_INTERVAL: opence_names) */
	if (!opence_map_unknown(game))
		return FALSE;
	entry = opence_name_entry(game->map, game->version);
	return map_family_missing_kind(opence_names[entry].stock, opence_names[entry].downloadable, TRUE) ==
		_map_family_missing_ask_host;
}

/* (network_client_manager.c: the game whose host's identifier the invite
starts with, joined once it is advertised) */
long network_game_client_join_invite_host(char const *invite);
boolean create_global_network_game_client(void);
void game_connection_set(short connection);
/* (interface/: the network, as System Link's list starts it, and a game of
this machine's, as its Y makes one) */
boolean ui_online_games_start_network(void);
boolean ui_widget_online_games_create_game(void);
boolean ui_widget_online_games_create_game_from_list(void);

static void utf8_name(unsigned short const *name, char *text, long size);

/* the first player in the game to be joined or made, with the profile
System Link's Start would pick: the one last used, else the first saved.
(A profile's index is the saved game files' (saved_game_files.c), its valid
bit set: 0 is none, and player_profile_get made of it a profile named for
whichever saved file came first, a game type on a new install.) Its index
and profile, or NONE for none saved */
static long first_player_profile(
	struct player_profile *profile)
{
	long profile_index = player_ui_get_player1_last_used_profile_index();

	if (profile_index == NONE || !TEST_FLAG(profile_index, _saved_game_file_index_valid_bit))
	{
		long profile_indices[100];
		word profile_count = NUMBEROF(profile_indices);

		player_profiles_enumerate_available_to_local_player_index(0, &profile_count, profile_indices, FALSE);
		profile_index = profile_count ? profile_indices[0] : NONE;
	}
	if (profile_index != NONE && TEST_FLAG(profile_index, _saved_game_file_index_valid_bit) &&
		player_profile_get(profile_index, profile))
	{
		return profile_index;
	}
	return NONE;
}

/* the first player joined with it (none saved: the player keeps the profile
it has) */
static void join_first_player(
	void)
{
	struct player_profile profile;
	long profile_index;

	player_ui_local_player_joined_multiplayer_game(0);
	profile_index = first_player_profile(&profile);
	if (profile_index != NONE)
		player_ui_set_active_player_profile(0, profile_index, &profile);
}

/* ---------- a Custom Edition map the game being joined needs */

/* (p2p.c: the invite this machine joined last, its hex digits) */
int p2p_joined_invite(char *text, int size);
/* p2p.c's: the hosted game's invite link (0: hosting none on the internet),
and whether players can reach this host */
int p2p_invite_link(char *link, int size);
char const *p2p_invite_link_digits(char const *text);
int p2p_hosting_status(char *text, int size);
/* p2p.c's: why the invite joined has not reached its host (2: the host
answered, but no connection got through; p2p.h's P2P_JOIN_NO_CONNECTION) */
int p2p_join_failure(void);
int platform_clipboard_get(char *text, int size);
void platform_text_field(int typing);
void platform_log(char const *format, ...);
int config_boolean(char const *name);
char const *config_string(char const *name);
long config_integer(char const *name);
void display_error_text_deferred(wchar_t const *text, short local_player_index);

/* a game left for want of the map, which is not downloaded after all (the
player said no, cancelled it, or it failed: why, or NULL): Online Games
closed, and the main menu's error says the map is missing, as it does with
network.map_downloads "never" (cache_files_map_present's words) */
/* a Workshop fetch's reason, in plain words with what to do: Steam's
"Not owned" and "Link Steam first." are the two a player can act on, and
the Delta Guide has the actions (the store link on its Workshop page, the
code to scan on its Steam setting), so those are opened for them */
enum { _workshop_why_other, _workshop_why_not_owned, _workshop_why_not_linked };

static int workshop_why_kind(
	char const *why)
{
	if (!why)
		return _workshop_why_other;
	if (!strncmp(why, "Not owned", 9))
		return _workshop_why_not_owned;
	if (!strncmp(why, "Link Steam", 10))
		return _workshop_why_not_linked;
	return _workshop_why_other;
}

static char const *workshop_why_sentence(
	char const *why)
{
	switch (workshop_why_kind(why))
	{
	case _workshop_why_not_owned:
		return "This Steam account doesn't own Halo: The Master Chief Collection. "
			"The Delta Guide's Workshop has the store link.";
	case _workshop_why_not_linked:
		return "Link Steam in the Delta Guide's Workshop.";
	default:
		return why && why[0] ? why : "Steam didn't answer.";
	}
}

/* ... the Guide's page for it, where there is one */
static void workshop_why_open(
	char const *why)
{
#ifdef HALO_GUIDE
	switch (workshop_why_kind(why))
	{
	case _workshop_why_not_owned: guide_open_workshop(); break;
	case _workshop_why_not_linked: guide_open_setting("game.workshop_steam"); break;
	default: break;
	}
#else
	(void)why;
#endif
}

static void rejoin_given_up(
	char const *why)
{
	/* (room for a Workshop item's whole title: the dialog wraps it) */
	static wchar_t message[384];
	char text[384];
	long index;
	/* (what a failed download failed on: a map you can't copy in yourself
	is never told to be copied) */
	int refusal = browser_screen.offer == _offer_failed ? browser_screen.offer_progress.refusal :
		MAP_DOWNLOAD_REFUSAL_NONE;

	/* (a Workshop item's own reason, when the caller had none: "Link Steam
	first", "Steam didn't answer") */
	if (!why && browser_screen.offer_workshop && browser_screen.offer_workshop_why[0])
		why = browser_screen.offer_workshop_why;
	platform_log("map download: %s not downloaded (%s): the game is not joined again", browser_screen.offer_display,
		why ? why : "not wanted");
	browser_screen.offer = _offer_none;
	browser_screen.connecting = FALSE;
	browser_screen.rejoin_pending = FALSE;
	browser_screen.active = FALSE;
	map_download_reset();
	/* (the words the error has without the downloader: why the download
	failed is in the log, the dialog having no room for more) */
	if (browser_screen.offer_workshop && why)
	{
		snprintf(text, sizeof(text), "Couldn't get %s. %.160s", browser_screen.offer_display,
			workshop_why_sentence(why));
	}
	else if (browser_screen.offer_workshop)
		snprintf(text, sizeof(text), "You don't have %s. Get it in the Delta Guide's Workshop.",
			browser_screen.offer_display);
	else if (refusal == MAP_DOWNLOAD_REFUSAL_BLOCKED || refusal == MAP_DOWNLOAD_REFUSAL_MISMATCH ||
		refusal == MAP_DOWNLOAD_REFUSAL_DAMAGED)
		snprintf(text, sizeof(text), "Could not download %.31s.map. %s.", browser_screen.offer_display,
			map_download_refusal_label(refusal));
	else
		snprintf(text, sizeof(text), "You don't have the %s map %.31s. Copy %.31s.map into %s.",
			map_family_kind(_map_family_custom_edition), browser_screen.offer_file, browser_screen.offer_file,
			map_family_folder(_map_family_custom_edition));
	browser_screen.offer_workshop = FALSE;
	for (index = 0; text[index] && index < NUMBEROF(message) - 1; index++)
		message[index] = (wchar_t)(unsigned char)text[index];
	message[index] = 0;
	display_error_text_deferred(message, NONE);
}

static void start_offered_download(
	void)
{
	if (browser_screen.offer_workshop)
	{
		csmemset(&browser_screen.offer_progress, 0, sizeof(browser_screen.offer_progress));
		browser_screen.offer_workshop_why[0] = 0;
		if (workshop_join_start(browser_screen.offer_workshop_id, browser_screen.offer_workshop_why,
			(int)sizeof(browser_screen.offer_workshop_why)))
		{
			unsigned long long done, total;

			browser_screen.offer = _offer_downloading;
#ifdef HALO_GUIDE
			/* (Steam not linked yet: the Guide's QR, the download after the scan) */
			if (workshop_join_poll(&done, &total, browser_screen.offer_workshop_why,
				(int)sizeof(browser_screen.offer_workshop_why)) == WORKSHOP_JOIN_LINKING)
			{
				guide_open_setting("game.workshop_steam");
			}
#else
			(void)done;
			(void)total;
#endif
		}
		else
			browser_screen.offer = _offer_failed;
		return;
	}
	if (map_download_start(browser_screen.offer_file, (unsigned int)browser_screen.offer_version))
	{
		browser_screen.offer = _offer_downloading;
		map_download_get(&browser_screen.offer_progress);
	}
	else if (browser_screen.rejoin_pending)
		rejoin_given_up("another download is running");
	else
	{
		browser_screen.offer = _offer_failed;
		csmemset(&browser_screen.offer_progress, 0, sizeof(browser_screen.offer_progress));
		snprintf(browser_screen.offer_progress.message, sizeof(browser_screen.offer_progress.message),
			"another download is running");
		platform_log("map download: %s.map not downloaded: another download is running", browser_screen.offer_file);
	}
}

#ifdef HALO_HOST_MAP_DOWNLOADS
/* the map downloaded from the game's host (map_share_player_start): the
host of the game being joined, or of the one left for want of the map
(through its invite again, as rejoin does) */
static void start_host_download(
	void)
{
	char const *host = browser_screen.rejoin_pending ? browser_screen.rejoin_host : browser_screen.connecting_invite;
	char why[160];

	/* (no map from a host without the blacklist in force) */
	if (!map_download_host_allowed(why, (int)sizeof(why)))
	{
		if (browser_screen.rejoin_pending)
			rejoin_given_up(why);
		else
		{
			browser_screen.offer = _offer_failed;
			csmemset(&browser_screen.offer_progress, 0, sizeof(browser_screen.offer_progress));
			snprintf(browser_screen.offer_progress.message, sizeof(browser_screen.offer_progress.message), "%s", why);
			platform_log("map download: %s.map not downloaded from the host: %s", browser_screen.offer_file, why);
		}
		return;
	}
	if (browser_screen.rejoin_pending && browser_screen.rejoin_invite[0])
		browser_join(browser_screen.rejoin_invite, FALSE);
	if (map_share_player_start(host, browser_screen.offer_file, browser_screen.offer_version))
	{
		browser_screen.offer = _offer_downloading;
		map_download_get(&browser_screen.offer_progress);
	}
	else if (browser_screen.rejoin_pending)
		rejoin_given_up("the host's game could not be joined to ask for it");
	else
	{
		browser_screen.offer = _offer_failed;
		csmemset(&browser_screen.offer_progress, 0, sizeof(browser_screen.offer_progress));
		snprintf(browser_screen.offer_progress.message, sizeof(browser_screen.offer_progress.message),
			"the host's game could not be joined to ask for it");
		platform_log("map download: %s.map not downloaded from the host: its game could not be joined",
			browser_screen.offer_file);
	}
}
#endif

#ifdef HALO_HOST_MAP_DOWNLOADS
/* each frame, from the main loop (main.c), whatever screen is up: the
quarantine folder swept once, at start, and a download from the host
driven (map_share_player_update). One the screen no longer shows (it
closed, or its panel moved on) is cancelled: the host's game is left
within a frame or two, and nothing is left joined without a player */
void browser_screen_host_download_update(
	void)
{
	static boolean swept;

	if (!swept)
	{
		swept = TRUE;
		map_download_host_sweep();
	}
	if (!map_share_player_busy())
		return;
	if ((!browser_screen.active || browser_screen.offer != _offer_downloading) && !map_download_host_cancelled())
	{
		platform_log("map download: the download from the host is no longer shown: cancelling it");
		map_download_cancel();
	}
	map_share_player_update();
}
#endif

/* one of Halo PC's own maps a game needs: its panel says to copy it from
the player's install (never downloaded) */
static void offer_stock(
	char const *file,
	unsigned long version)
{
	char blocker[160];

	csstrncpy(browser_screen.offer_file, file, sizeof(browser_screen.offer_file) - 1);
	browser_screen.offer_file[sizeof(browser_screen.offer_file) - 1] = 0;
	map_archive_display_name(browser_screen.offer_file, browser_screen.offer_display,
		(int)sizeof(browser_screen.offer_display));
	/* (the install's file names, lowercase) */
	{
		char *cursor;

		for (cursor = browser_screen.offer_display; *cursor; cursor++)
		{
			if (*cursor >= 'A' && *cursor <= 'Z')
				*cursor = (char)(*cursor + 32);
		}
	}
	map_family_stock_need(file, version, browser_screen.offer_stock_first, sizeof(browser_screen.offer_stock_first),
		browser_screen.offer_stock_second, sizeof(browser_screen.offer_stock_second), blocker, sizeof(blocker));
	browser_screen.offer = _offer_stock;
	browser_screen.offer_time = system_milliseconds();
	browser_screen.offer_closes_screen = FALSE;
	browser_screen.connecting = FALSE;
	platform_log("map download: %s is one of the game's own maps; not downloaded", file);
}

/* the map offered (asked about, or downloaded without asking, as
network.map_downloads says) */
static void offer_map(
	char const *file,
	unsigned long version)
{
	csstrncpy(browser_screen.offer_file, file, sizeof(browser_screen.offer_file) - 1);
	browser_screen.offer_file[sizeof(browser_screen.offer_file) - 1] = 0;
	map_archive_display_name(browser_screen.offer_file, browser_screen.offer_display,
		(int)sizeof(browser_screen.offer_display));
	browser_screen.offer_version = version;
	browser_screen.offer_workshop = FALSE;
	{
		char base[32];
		unsigned int prefix = 0;

		if (map_archive_hashed_name(file, base, (int)sizeof(base), &prefix))
			browser_screen.offer_ours = map_repo_has(base, prefix ? prefix : 1, (long long)time(NULL)) != 0;
		else
			browser_screen.offer_ours = map_repo_has(file, (unsigned int)version, (long long)time(NULL)) != 0;
	}
	browser_screen.offer_dont_ask = FALSE;
	browser_screen.offer_time = system_milliseconds();
	map_download_reset();
	if (map_download_setting() == MAP_DOWNLOADS_ALWAYS)
		start_offered_download();
	else
		browser_screen.offer = _offer_asking;
}

/* a picked game's MCC map offered from its Workshop item (mcc_workshop_offerable):
Steam asked for the item's details first, as a refused join's offer is
(follow_workshop_check), then got as network.workshop_downloads says, and
the game joined once it is in place (join_offered_game) */
static void offer_workshop_item(
	struct browser_game const *game)
{
	char id[24];

	if (!mcc_map_item(game->map, id, sizeof(id)))
		return;
	csstrncpy(browser_screen.offer_workshop_id, id, sizeof(browser_screen.offer_workshop_id) - 1);
	browser_screen.offer_workshop_id[sizeof(browser_screen.offer_workshop_id) - 1] = 0;
	/* (the list's name for it until Steam answers with the item's own) */
	snprintf(browser_screen.offer_display, sizeof(browser_screen.offer_display), "%s",
		game->map_title[0] ? game->map_title : "a Workshop map");
	browser_screen.offer_file[0] = 0;
	browser_screen.offer_workshop = TRUE;
	browser_screen.offer_workshop_size = 0;
	browser_screen.offer_workshop_why[0] = 0;
	browser_screen.offer_workshop_check = workshop_join_check(id) ? WORKSHOP_CHECK_ASKING : WORKSHOP_CHECK_FAILED;
	browser_screen.offer_dont_ask = FALSE;
	browser_screen.offer_closes_screen = FALSE;
	browser_screen.rejoin_pending = FALSE;
	csmemset(&browser_screen.offer_progress, 0, sizeof(browser_screen.offer_progress));
	csstrncpy(browser_screen.offer_join_invite, game->invite, sizeof(browser_screen.offer_join_invite) - 1);
	browser_screen.offer_join_invite[sizeof(browser_screen.offer_join_invite) - 1] = 0;
	/* (the panel's "<game> plays a map you don't have") */
	utf8_name(game->name, browser_screen.connecting_name, sizeof(browser_screen.connecting_name));
	browser_screen.offer_time = system_milliseconds();
	browser_screen.offer = _offer_asking;
	platform_log("workshop: the game's MCC map is Workshop item %s; Steam is asked for its details", id);
}

static void join_offered_game(void);

/* the offer ended without the map: the join given up, with why (a game
left for want of it: the main menu's error, rejoin_given_up) */
/* while a Workshop item is asked about: Steam's answer for it taken in.
A Halo CE item shows Steam's title and size, and with "always" is got at
once when it is within network.workshop_downloads_limit_mb (else asked);
anything else is given up */
static void follow_workshop_check(
	void)
{
	char title[sizeof(browser_screen.offer_display)];
	long long size;
	long limit;
	int state;

	if (browser_screen.offer_workshop_check != WORKSHOP_CHECK_ASKING)
		return;
	state = workshop_join_checked(title, (int)sizeof(title), &size);
	if (state == WORKSHOP_CHECK_ASKING)
		return;
	browser_screen.offer_workshop_check = state;
	if (state != WORKSHOP_CHECK_OK)
	{
		char const *why = state == WORKSHOP_CHECK_REFUSED ? "Steam says it isn't a Halo CE item." :
			state == WORKSHOP_CHECK_HIDDEN ? "This Workshop map is private or removed." : "Steam didn't answer.";

		csstrncpy(browser_screen.offer_workshop_why, why, sizeof(browser_screen.offer_workshop_why) - 1);
		if (browser_screen.rejoin_pending)
			rejoin_given_up(why);
		else
		{
			browser_screen.offer = _offer_failed;
			browser_screen.offer_time = system_milliseconds();
		}
		return;
	}
	if (title[0])
	{
		csstrncpy(browser_screen.offer_display, title, sizeof(browser_screen.offer_display) - 1);
		browser_screen.offer_display[sizeof(browser_screen.offer_display) - 1] = 0;
		/* (Steam's title may have been cut to the check's buffer mid-character) */
		utf8_whole(browser_screen.offer_display);
	}
	browser_screen.offer_workshop_size = size;
	limit = config_integer("network.workshop_downloads_limit_mb");
	if (workshop_join_setting() == WORKSHOP_JOIN_ALWAYS && size > 0 && limit > 0 &&
		(unsigned long long)size <= ((unsigned long long)limit << 20))
	{
		start_offered_download();
	}
}

static void offer_given_up(
	char const *why)
{
	char text[96];

	if (browser_screen.rejoin_pending)
	{
		rejoin_given_up(why);
		return;
	}
	browser_screen.offer = _offer_none;
	browser_screen.connecting = FALSE;
	browser_screen.rejoin_pending = FALSE;
	browser_screen.offer_join_invite[0] = 0;
	map_download_reset();
	if (why)
		set_status(why);
	/* (a Workshop item offered from the list: where to get it later) */
	else if (browser_screen.offer_workshop)
	{
		/* (the status line is one line: a title too long for it isn't cut,
		it is left out) */
		if (strlen(browser_screen.offer_display) <= 40)
			snprintf(text, sizeof(text), "Get %s in the Delta Guide's Workshop.", browser_screen.offer_display);
		else
			snprintf(text, sizeof(text), "Get the map in the Delta Guide's Workshop.");
		set_status(text);
		browser_screen.offer_workshop = FALSE;
	}
	else
	{
		char file[BROWSER_MAP_LENGTH + 16];

		snprintf(file, sizeof(file), GAME_ASSETS_SHOWN_CE "/%s.map", browser_screen.offer_display);
		snprintf(text, sizeof(text), JOIN_REASON_MAP_MISSING, file);
		set_status(text);
	}
}

/* the host of a join left for want of the map joined again: through its
invite (the tunnel to it), or on the local network, as a picked game is */
static void rejoin(
	void)
{
	boolean wake = browser_screen.wake_rejoin;

	browser_screen.rejoin_pending = FALSE;
	if (wake)
		platform_log("steam deck: joining the game again after the sleep%s",
			browser_screen.rejoin_invite[0] ? " (through its invite)" : " (on the local network)");
	else
		platform_log("map download: %s in place: joining the game again%s", browser_screen.offer_display,
			browser_screen.rejoin_invite[0] ? " (through its invite)" : " (on the local network)");
	browser_screen.wake_rejoin = FALSE;
	browser_screen.offer_workshop = FALSE;
	join_first_player();
	if (browser_screen.rejoin_invite[0] && !browser_join(browser_screen.rejoin_invite, FALSE))
	{
		set_status("Turn on Internet Play in Settings.");
		return;
	}
	browser_screen.connecting = TRUE;
	browser_screen.connecting_map_checked = FALSE;
	/* (after a sleep, straight back into the game under way, without the
	lobby's preview of it: the player was in it a moment ago) */
	if (wake)
		browser_screen.connecting_previewed = TRUE;
	csstrncpy(browser_screen.connecting_invite, browser_screen.rejoin_host, sizeof(browser_screen.connecting_invite) - 1);
	browser_screen.connecting_invite[sizeof(browser_screen.connecting_invite) - 1] = 0;
	browser_screen.connecting_time = system_milliseconds();
}

/* the download followed, each frame: once the map is in place, the game is
joined */
static void follow_download(
	void)
{
	char text[96];

	if (browser_screen.offer_workshop)
	{
		unsigned long long done, total;
		struct map_download_progress *progress = &browser_screen.offer_progress;

		switch (workshop_join_poll(&done, &total, browser_screen.offer_workshop_why,
			(int)sizeof(browser_screen.offer_workshop_why)))
		{
		case WORKSHOP_JOIN_INSTALLED:
			browser_screen.offer = _offer_none;
			snprintf(text, sizeof(text), "Got %s", browser_screen.offer_display);
			set_status(text);
			if (browser_screen.rejoin_pending)
				rejoin();
			else if (browser_screen.offer_join_invite[0])
				join_offered_game();
			else
				browser_screen.connecting_time = system_milliseconds();
			break;
		case WORKSHOP_JOIN_FAILED:
			/* (why, with its buttons: BACK, and the Guide's page for a
			reason the player can act on; a game left for it gives up into
			the main menu's error after a few seconds unless there is one,
			browser_screen_process) */
			browser_screen.offer = _offer_failed;
			browser_screen.offer_time = system_milliseconds();
			break;
		default:
			/* (Steam's bytes, in KB past 4 GB's reach) */
			progress->phase = total ? MAP_DOWNLOAD_RECEIVING : 0;
			progress->received = (unsigned int)(done > 0xFFFFFFFFull ? 0xFFFFFFFFu : done);
			progress->total = (unsigned int)(total > 0xFFFFFFFFull ? 0xFFFFFFFFu : total);
			break;
		}
		return;
	}

#ifdef HALO_HOST_MAP_DOWNLOADS
	/* (a download from the host: its transfer runs each frame from the main
	loop, browser_screen_host_download_update, and what it ended in waits
	until the host's game is left) */
	map_download_get(&browser_screen.offer_progress);
	if (map_share_player_busy())
		return;
#else
	map_download_get(&browser_screen.offer_progress);
#endif
	switch (browser_screen.offer_progress.state)
	{
	case MAP_DOWNLOAD_DONE:
		browser_screen.offer = _offer_none;
		map_download_reset();
		/* (the map's folder asked again: it is there now) */
		browser_screen.ce_map_time = system_milliseconds() - CE_MAP_CHECK_INTERVAL - 1;
		snprintf(text, sizeof(text), "Downloaded %s.map", browser_screen.offer_display);
		set_status(text);
		if (browser_screen.rejoin_pending)
			rejoin();
		else
			browser_screen.connecting_time = system_milliseconds();
		break;
	case MAP_DOWNLOAD_FAILED:
#ifdef HALO_HOST_MAP_DOWNLOADS
		/* (the repositories didn't give it: the host next, if the player
		allows it, network.map_downloads_from_host) */
		switch (map_download_host_next(&browser_screen.offer_progress))
		{
		case MAP_HOST_STEP_ASK:
			browser_screen.offer = _offer_asking_host;
			browser_screen.offer_dont_ask = FALSE;
			browser_screen.offer_host_first = map_download_host_first() != 0;
			browser_screen.offer_time = system_milliseconds();
			return;
		case MAP_HOST_STEP_START:
			start_host_download();
			return;
		default: break;
		}
#endif
		/* (what it failed on, in a word, until it is closed or a few
		seconds pass; a game left for want of it then gives up, the main
		menu's error: offer_given_up) */
		platform_log("map download: %s.map: %s (%s)", browser_screen.offer_file,
			map_download_refusal_label(browser_screen.offer_progress.refusal),
			browser_screen.offer_progress.message[0] ? browser_screen.offer_progress.message : "no answer");
		browser_screen.offer = _offer_failed;
		browser_screen.offer_time = system_milliseconds();
		break;
	case MAP_DOWNLOAD_CANCELLED:
		offer_given_up("Download cancelled.");
		break;
	default: break;
	}
}

/* the offer's buttons: while asking, A downloads, B doesn't, Y ticks
"Don't ask again" (kept with the answer: network.map_downloads); while
downloading, B cancels; once failed, A or B closes */
static void offer_button(
	short button)
{
	switch (browser_screen.offer)
	{
	case _offer_asking:
		/* (a Workshop item: no yes before Steam has said what it is) */
		if (button == _gamepad_analog_button_a && browser_screen.offer_workshop &&
			browser_screen.offer_workshop_check != WORKSHOP_CHECK_OK)
		{
			break;
		}
		if (button == _gamepad_analog_button_a)
		{
			if (browser_screen.offer_dont_ask && browser_screen.offer_workshop)
				workshop_join_set_setting(WORKSHOP_JOIN_ALWAYS);
			else if (browser_screen.offer_dont_ask)
				map_download_set_setting(MAP_DOWNLOADS_ALWAYS);
			start_offered_download();
		}
		else if (button == _gamepad_analog_button_b)
		{
			if (browser_screen.offer_dont_ask && browser_screen.offer_workshop)
				workshop_join_set_setting(WORKSHOP_JOIN_NEVER);
			else if (browser_screen.offer_dont_ask)
				map_download_set_setting(MAP_DOWNLOADS_NEVER);
			offer_given_up(NULL);
		}
		/* (a Workshop item, WORKSHOP_JOIN_ALWAYS_BUTTON: Y is ALWAYS, MAPS
		WHEN JOINING set to Always and the item got) */
		else if (button == _gamepad_analog_button_y && WORKSHOP_JOIN_ALWAYS_BUTTON && browser_screen.offer_workshop)
		{
			if (browser_screen.offer_workshop_check == WORKSHOP_CHECK_OK)
			{
				workshop_join_set_setting(WORKSHOP_JOIN_ALWAYS);
				start_offered_download();
			}
		}
		else if (button == _gamepad_analog_button_y)
			browser_screen.offer_dont_ask = !browser_screen.offer_dont_ask;
		break;
#ifdef HALO_HOST_MAP_DOWNLOADS
	/* (from the host: A downloads, B doesn't; "Don't ask again" ticked
	with A turns network.map_downloads_from_host to "always", with B to
	"off", the disclaimer having been on the screen) */
	case _offer_asking_host:
		if (button == _gamepad_analog_button_a)
		{
			if (browser_screen.offer_dont_ask || browser_screen.offer_host_first)
				map_download_host_set_setting(MAP_HOST_DOWNLOADS_ALWAYS);
			start_host_download();
		}
		else if (button == _gamepad_analog_button_b)
		{
			if (browser_screen.offer_dont_ask || browser_screen.offer_host_first)
				map_download_host_set_setting(MAP_HOST_DOWNLOADS_OFF);
			offer_given_up(NULL);
		}
		/* (the first time: no tick, the answer is kept either way) */
		else if (button == _gamepad_analog_button_y && !browser_screen.offer_host_first)
			browser_screen.offer_dont_ask = !browser_screen.offer_dont_ask;
		break;
#endif
	case _offer_downloading:
		if (button == _gamepad_analog_button_b && browser_screen.offer_workshop)
		{
			workshop_join_cancel();
			offer_given_up("Cancelled.");
		}
		else if (button == _gamepad_analog_button_b)
			map_download_cancel();
		break;
	case _offer_failed:
		if (button == _gamepad_analog_button_a || button == _gamepad_analog_button_b)
			offer_given_up(NULL);
		/* (a Workshop fetch Steam refused for want of the game or the link:
		the player's choice of the Guide's page for it, the offer closed
		without the error; a game left for it is not joined again) */
		else if (button == _gamepad_analog_button_y && browser_screen.offer_workshop &&
			workshop_why_kind(browser_screen.offer_workshop_why) != _workshop_why_other)
		{
			char why[sizeof(browser_screen.offer_workshop_why)];

			csstrncpy(why, browser_screen.offer_workshop_why, sizeof(why) - 1);
			why[sizeof(why) - 1] = 0;
			platform_log("map download: %s not downloaded (%s): the player went to the Delta Guide for it",
				browser_screen.offer_display, why);
			if (browser_screen.rejoin_pending)
			{
				browser_screen.rejoin_pending = FALSE;
				browser_screen.active = FALSE;
			}
			browser_screen.offer_workshop = FALSE;
			offer_given_up(NULL);
			workshop_why_open(why);
		}
		break;
	case _offer_stock:
		if (button == _gamepad_analog_button_a || button == _gamepad_analog_button_b)
		{
			browser_screen.offer = _offer_none;
			set_status("");
			/* (a game left for it: back to the main menu) */
			if (browser_screen.offer_closes_screen)
				browser_screen.active = FALSE;
			browser_screen.offer_closes_screen = FALSE;
		}
		break;
	default: break;
	}
}

static char const *game_type_blocker(struct browser_game const *game);
static char const *version_blocker(struct browser_game const *game, char *text, long size);

/* a join that timed out: the host never answered, or it did but strict
NATs kept the connection out (with what helps) */
static char const *no_answer_reason(
	void)
{
	return p2p_join_failure() == 2 ? JOIN_REASON_NO_CONNECTION_LINE : JOIN_REASON_NO_ANSWER;
}

/* ---------- a playlist's map set the game being joined plays */

static void join_selected(void);
static void toggle_fold(void);
static boolean fold_selected(void);
static short find_game(char const *invite, long length);
static void join_invite(char const *invite, unsigned short const *name, boolean open);
static void password_open(struct browser_game const *game);
static void fetch_games(void);

/* a game's playlist's map set checked, if it has one this run has not
answered and MAP DOWNLOADS is not "never": TRUE while it is
(the join waits) */
static boolean playlist_offer_begin(
	struct browser_game const *game)
{
	if (!game->playlist[0] || !playlist_download_possible() || !strcmp(browser_screen.playlist_answered, game->playlist))
		return FALSE;
	if (!playlist_check_start(game->playlist))
		return FALSE;
	csstrncpy(browser_screen.playlist_invite, game->invite, sizeof(browser_screen.playlist_invite) - 1);
	browser_screen.playlist_invite[sizeof(browser_screen.playlist_invite) - 1] = 0;
	browser_screen.playlist_offer = _playlist_checking;
	browser_screen.playlist_dont_ask = FALSE;
	browser_screen.playlist_time = system_milliseconds();
	playlist_get(&browser_screen.playlist_status);
	return TRUE;
}

/* the offer done with: the playlist answered, and its game joined (join:
FALSE, back to the list) */
static void playlist_offer_end(
	boolean join)
{
	short index;

	csstrncpy(browser_screen.playlist_answered, browser_screen.playlist_status.playlist,
		sizeof(browser_screen.playlist_answered) - 1);
	browser_screen.playlist_answered[sizeof(browser_screen.playlist_answered) - 1] = 0;
	browser_screen.playlist_offer = _playlist_none;
	playlist_reset();
	/* (the maps' folders asked again: some may be there now) */
	browser_screen.ce_map_time = system_milliseconds() - CE_MAP_CHECK_INTERVAL - 1;
	if (!join)
		return;
	fetch_games();
	index = find_game(browser_screen.playlist_invite, BROWSER_INVITE_LENGTH + 1);
	if (index != NONE)
	{
		browser_screen.selected = index;
		join_selected();
		return;
	}
	set_status("The game is no longer listed.");
}

/* the download started (or, with nothing to download, the game joined) */
static void playlist_download(
	void)
{
	if (browser_screen.playlist_status.missing && playlist_download_start())
	{
		browser_screen.playlist_offer = _playlist_downloading;
		playlist_get(&browser_screen.playlist_status);
	}
	else
		playlist_offer_end(TRUE);
}

/* the check and the download followed, each frame */
static void playlist_offer_follow(
	void)
{
	struct playlist_status *status = &browser_screen.playlist_status;
	char text[96];

	playlist_get(status);
	switch (browser_screen.playlist_offer)
	{
	case _playlist_checking:
		if (status->state == PLAYLIST_FAILED)
		{
			/* (no map set, or none that checks: the join goes on as before) */
			platform_log("playlist maps: %s: %s; joining as before", status->playlist, status->message);
			playlist_offer_end(TRUE);
		}
		else if (status->state == PLAYLIST_READY)
		{
			if (!status->missing && !status->own_missing)
				playlist_offer_end(TRUE);
			else if (status->missing && playlist_download_setting() == MAP_DOWNLOADS_ALWAYS)
				playlist_download();
			else if (!status->missing && playlist_download_setting() == MAP_DOWNLOADS_ALWAYS)
				playlist_offer_end(TRUE);
			else
			{
				browser_screen.playlist_offer = _playlist_asking;
				browser_screen.playlist_time = system_milliseconds();
			}
		}
		break;
	case _playlist_downloading:
		if (status->state == PLAYLIST_CANCELLED)
		{
			playlist_offer_end(FALSE);
			set_status("Download cancelled.");
		}
		else if (status->state == PLAYLIST_DONE && !status->message[0])
		{
			snprintf(text, sizeof(text), "Installed %d %s.", status->total, status->total == 1 ? "file" : "files");
			set_status(text);
			playlist_offer_end(TRUE);
		}
		else if (status->state == PLAYLIST_DONE || status->state == PLAYLIST_FAILED)
		{
			browser_screen.playlist_offer = _playlist_result;
			browser_screen.playlist_time = system_milliseconds();
		}
		break;
	default: break;
	}
}

/* the offer's buttons: while checking, B skips it; while asking, A
downloads, B joins without, Y ticks "Don't ask again" (kept with the
answer: network.map_downloads); while downloading, B cancels; once
done with some not installed, A joins and B goes back */
static void playlist_offer_button(
	short button)
{
	switch (browser_screen.playlist_offer)
	{
	case _playlist_checking:
		if (button == _gamepad_analog_button_b)
			playlist_offer_end(TRUE);
		break;
	case _playlist_asking:
		if (button == _gamepad_analog_button_a)
		{
			if (browser_screen.playlist_dont_ask && browser_screen.playlist_status.missing)
				playlist_download_set_setting(MAP_DOWNLOADS_ALWAYS);
			playlist_download();
		}
		else if (button == _gamepad_analog_button_b)
		{
			if (browser_screen.playlist_dont_ask)
				playlist_download_set_setting(MAP_DOWNLOADS_NEVER);
			playlist_offer_end(TRUE);
		}
		else if (button == _gamepad_analog_button_y && browser_screen.playlist_status.missing)
			browser_screen.playlist_dont_ask = !browser_screen.playlist_dont_ask;
		break;
	case _playlist_downloading:
		if (button == _gamepad_analog_button_b)
			playlist_download_cancel();
		break;
	case _playlist_result:
		if (button == _gamepad_analog_button_a)
			playlist_offer_end(TRUE);
		else if (button == _gamepad_analog_button_b)
			playlist_offer_end(FALSE);
		break;
	default: break;
	}
}

/* a game picked: its invite joined (the tunnel to its host), then its game
joined once advertised through it (browser_screen_process) */
static void join_selected(
	void)
{
	struct browser_game const *game;

	if (browser_screen.selected < 0 || browser_screen.selected >= browser_screen.count)
		return;
	/* (the empty servers' row: opened or closed) */
	if (fold_selected())
	{
		toggle_fold();
		return;
	}
	game = &browser_screen.games[browser_screen.selected];
	{
		char text[96];

		if (version_blocker(game, text, sizeof(text)))
		{
			set_status(text);
			return;
		}
	}
	if (!game->open)
	{
		set_status(JOIN_REASON_NOT_OPEN);
		return;
	}
	if (game_type_blocker(game))
	{
		set_status(game_type_blocker(game));
		return;
	}
	/* (a verified playlist's game: its map set checked first, the missing
	maps offered, and the game joined after: playlist_offer_follow) */
	if (playlist_offer_begin(game))
		return;
	/* (a Custom Edition map's game, only with the map: a join without it
	would fail at its loading; the list's footer says what is missing. A
	map that may be downloaded is offered once the host advertises it:
	wait_for_host) */
	if (ce_map_state(game, TRUE) >= _ce_map_missing && !ce_map_downloadable(game) && !ce_map_ask_host(game))
	{
		/* (an MCC map's Workshop item: got through the player's Steam, then
		the game joined: offer_workshop_item) */
		if (mcc_workshop_offerable(game))
			offer_workshop_item(game);
		/* (one of Halo PC's own maps: where to copy it from) */
		else if (ce_map_stock(game))
		{
			char file[BROWSER_MAP_LENGTH];

			map_file(game->map, file, sizeof(file));
			offer_stock(file, 0);
		}
		return;
	}
	/* a network client searching, as System Link's (the advertisement comes
	to it: browser_screen_open started it) */
	if (!global_network_game_client_get())
	{
		if (!create_global_network_game_client())
		{
			set_status("Could not start the network.");
			return;
		}
		game_connection_set(_game_connection_network_client);
	}
	/* (a game with a password: its panel asks for it, then joins:
	password_join) */
	if (game->locked)
	{
		password_open(game);
		return;
	}
	join_invite(game->invite, game->name, TRUE);
	/* (a join let through only to ask the host which map it is) */
	browser_screen.connecting_asked_host = ce_map_ask_host(game);
}

/* the game whose MCC map was offered, joined now that the map is in place,
as A on it does; gone from the list,
nothing joined */
static void join_offered_game(
	void)
{
	short index = find_game(browser_screen.offer_join_invite, BROWSER_INVITE_LENGTH + 1);

	if (index == NONE)
	{
		platform_log("workshop: the game the item was got for is no longer listed; not joined");
		browser_screen.offer_join_invite[0] = 0;
		browser_screen.offer_workshop = FALSE;
		return;
	}
	browser_screen.selected = index;
	browser_screen.offer_join_invite[0] = 0;
	browser_screen.offer_workshop = FALSE;
	platform_log("workshop: the item is in place; joining the game");
	join_selected();
}

/* a game's invite joined (the tunnel to its host), its game joined once
advertised through it (wait_for_host); open: an open listing's (not one a
password opened: browser_join) */
static void join_invite(
	char const *invite,
	unsigned short const *name,
	boolean open)
{
	join_first_player();
	if (!browser_join(invite, open))
	{
		set_status("Turn on Internet Play in Settings.");
		return;
	}
	browser_screen.connecting = TRUE;
	browser_screen.connecting_map_checked = FALSE;
	browser_screen.connecting_advertised = FALSE;
	browser_screen.connecting_previewed = FALSE;
	browser_screen.connecting_asked_host = FALSE;
	browser_screen.rejoin_pending = FALSE;
	csstrncpy(browser_screen.connecting_invite, invite, sizeof(browser_screen.connecting_invite) - 1);
	browser_screen.connecting_invite[sizeof(browser_screen.connecting_invite) - 1] = 0;
	if (name)
		utf8_name(name, browser_screen.connecting_name, sizeof(browser_screen.connecting_name));
	browser_screen.connecting_time = system_milliseconds();
}

/* ---------- a game's password: typed on the keyboard (Ctrl+V pastes) into
a panel over the list, shown as stars, as the Server Browser's password
screen (menu_functions.c) takes it; A (or Enter) joins with it, B (or
Escape) gives up. A controller's A on the empty box brings up the game's
on-screen keyboard, whose Done joins with what it typed */

static void password_open(
	struct browser_game const *game)
{
	struct key_stroke key;

	browser_screen.password_open = TRUE;
	browser_screen.password_wrong = FALSE;
	browser_screen.password_text[0] = 0;
	csstrncpy(browser_screen.password_invite, game->invite, sizeof(browser_screen.password_invite) - 1);
	browser_screen.password_invite[sizeof(browser_screen.password_invite) - 1] = 0;
	utf8_name(game->name, browser_screen.password_name, sizeof(browser_screen.password_name));
	browser_screen.password_time = system_milliseconds();
	/* (the keys typed before it do not count) */
	while (input_get_key(&key))
		;
	platform_text_field(TRUE);
}

static void password_close(
	void)
{
	if (!browser_screen.password_open)
		return;
	csmemset(browser_screen.password_text, 0, sizeof(browser_screen.password_text));
	csmemset(browser_screen.password_keyboard_text, 0, sizeof(browser_screen.password_keyboard_text));
	browser_screen.password_keyboard = FALSE;
	browser_screen.password_open = FALSE;
	platform_text_field(FALSE);
}

/* the keys typed since the last frame */
static void password_type(
	void)
{
	struct key_stroke key;

	while (input_get_key(&key))
	{
		size_t length = strlen(browser_screen.password_text);

		if (key.key_code == _key_backspace)
		{
			if (length)
				browser_screen.password_text[length - 1] = 0;
		}
		else if (TEST_FLAG(key.modifier_flags, KEY_MODIFIER_CONTROL_BIT) && key.key_code == _key_v)
		{
			char clipboard[PASSWORD_LENGTH + 1];
			char const *character;

			if (!platform_clipboard_get(clipboard, sizeof(clipboard)))
				continue;
			for (character = clipboard; *character && length < PASSWORD_LENGTH; character++)
			{
				if (*character >= ' ' && *character <= '~')
					browser_screen.password_text[length++] = *character;
			}
			browser_screen.password_text[length] = 0;
			csmemset(clipboard, 0, sizeof(clipboard));
		}
		else if ((unsigned char)key.ascii_code >= ' ' && (unsigned char)key.ascii_code <= '~' && length < PASSWORD_LENGTH)
		{
			browser_screen.password_text[length] = key.ascii_code;
			browser_screen.password_text[length + 1] = 0;
		}
		if (length != strlen(browser_screen.password_text))
			browser_screen.password_wrong = FALSE;
	}
}

/* the password tried: the game joined with the invite it opens, or the
panel says it is wrong and takes another */
static void password_join(
	void)
{
	char code[BROWSER_INVITE_LENGTH + 1];
	int opened = browser_unlock_game(browser_screen.password_invite, browser_screen.password_text, code, sizeof(code));

	if (opened > 0)
	{
		char name[sizeof(browser_screen.password_name)];

		csstrncpy(name, browser_screen.password_name, sizeof(name) - 1);
		name[sizeof(name) - 1] = 0;
		password_close();
		join_invite(code, NULL, FALSE);
		csstrncpy(browser_screen.connecting_name, name, sizeof(browser_screen.connecting_name) - 1);
		browser_screen.connecting_name[sizeof(browser_screen.connecting_name) - 1] = 0;
		csmemset(code, 0, sizeof(code));
		return;
	}
	if (opened < 0)
	{
		password_close();
		set_status("That game is no longer listed.");
		return;
	}
	browser_screen.password_wrong = TRUE;
	csmemset(browser_screen.password_text, 0, sizeof(browser_screen.password_text));
}

/* the on-screen keyboard for it, over the menus: TRUE once it is up */
static boolean password_keyboard_open(
	void)
{
#if defined(HALO_CONSOLE_MAP_BROWSER) || defined(HALO_MAP_LIST)
	csmemset(browser_screen.password_keyboard_text, 0, sizeof(browser_screen.password_keyboard_text));
	browser_screen.password_keyboard = virtual_keyboard_launch_plain(browser_screen.password_keyboard_text,
		sizeof(browser_screen.password_keyboard_text), L"Enter the password.");
	return browser_screen.password_keyboard;
#else
	return FALSE;
#endif
}

/* the on-screen keyboard done: its Done joins with what it typed; given up
(B), the box is as it was */
static void password_keyboard_follow(
	void)
{
	short index;

	if (!browser_screen.password_keyboard || virtual_keyboard_active())
		return;
	browser_screen.password_keyboard = FALSE;
	browser_screen.password_time = system_milliseconds();
	if (browser_screen.password_open && virtual_keyboard_last_exit_saved_text())
	{
		for (index = 0; index < PASSWORD_LENGTH && browser_screen.password_keyboard_text[index]; index++)
		{
			wchar_t character = browser_screen.password_keyboard_text[index];

			browser_screen.password_text[index] = character >= ' ' && character <= '~' ? (char)character : '?';
		}
		browser_screen.password_text[index] = 0;
		browser_screen.password_wrong = FALSE;
		if (index)
			password_join();
	}
	csmemset(browser_screen.password_keyboard_text, 0, sizeof(browser_screen.password_keyboard_text));
}

static void password_button(
	short button)
{
	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		/* (nothing typed, and a controller in hand: the on-screen keyboard) */
		if (!browser_screen.password_text[0] && !ui_overlay_keyboard() && password_keyboard_open())
			break;
		password_join();
		break;
	case _gamepad_analog_button_b:
		password_close();
		break;
	default: break;
	}
}

static boolean browser_screen_hidden(void);

/* the picked game's host: its game joined once it is advertised, and its
lobby opened */
static void wait_for_host(
	void)
{
	long joined;

	/* (the map its host advertises, first: a Custom Edition map this
	machine lacks offered for download before the game is joined) */
	if (!browser_screen.connecting_map_checked)
	{
		struct network_invite_advertisement advertisement;
		long found = network_game_client_invite_host_advertisement(browser_screen.connecting_invite, &advertisement);

		if (found == 0)
		{
			if (system_milliseconds() - browser_screen.connecting_time > CONNECT_TIMEOUT)
			{
				browser_screen.connecting = FALSE;
				set_status(no_answer_reason());
			}
			return;
		}
		browser_screen.connecting_map_checked = TRUE;
		browser_screen.connecting_advertised = found > 0;
		if (found > 0)
			browser_screen.connecting_advertisement = advertisement;
#ifdef HALO_CUSTOM_EDITION
		if (found > 0)
		{
			char file[BROWSER_MAP_LENGTH];
			short family = map_family_parse(advertisement.map_name, file, sizeof(file));

			/* (a map past the Xbox's without Custom Edition's resource
			maps here: given up now, before it is downloaded or loaded) */
			if (!map_family_is_xbox_format(family) && !map_family_resources_ready(NULL, 0))
			{
				browser_screen.connecting = FALSE;
				set_status(JOIN_REASON_CE_RESOURCES);
				return;
			}
			if (family == _map_family_custom_edition && !ui_map_list_family_present(family, file) &&
				map_archive_stock_name(file))
			{
				offer_stock(file, advertisement.map_version);
				return;
			}
			if (family == _map_family_custom_edition && !ui_map_list_family_present(family, file) &&
				map_download_possible(file))
			{
				offer_map(file, advertisement.map_version);
				return;
			}
			/* (a join let through only to ask the host (ce_map_ask_host),
			whose map is a Custom Edition map that can't be had: given up
			before it is loaded; any other join goes on as it did) */
			if (map_family_asked_host_gives_up(browser_screen.connecting_asked_host, family,
				ui_map_list_family_present(family, file), map_archive_stock_name(file), map_download_possible(file)))
			{
				char path[BROWSER_MAP_LENGTH + 16], text[BROWSER_MAP_LENGTH + 64];

				browser_screen.connecting = FALSE;
				snprintf(path, sizeof(path), "%s/%s.map", map_family_folder(family), file);
				snprintf(text, sizeof(text), JOIN_REASON_MAP_MISSING, path);
				set_status(text);
				return;
			}
		}
#endif
	}
	/* (a game under way: the lobby's preview of it first, with what the
	list and the host say; JOIN THE GAME goes on, B gives the join up) */
	if (browser_screen.connecting_advertised && browser_screen.connecting_advertisement.in_progress &&
		!browser_screen.connecting_previewed && !browser_screen_hidden())
	{
		struct browser_game const *listed = NULL;
		short index;

		for (index = 0; index < browser_screen.count; index++)
		{
			if (!strcmp(browser_screen.games[index].invite, browser_screen.connecting_invite))
				listed = &browser_screen.games[index];
		}
		browser_screen.connecting_previewed = TRUE;
		if (lobby_screen_preview_open(listed, &browser_screen.connecting_advertisement,
			browser_screen.connecting_invite))
			return;
	}
	if (lobby_screen_preview_active())
	{
		int answer = lobby_screen_preview_answer();

		if (answer < 0)
		{
			browser_screen.connecting = FALSE;
			set_status("");
			return;
		}
		if (!answer)
			return;
	}
	joined = network_game_client_join_invite_host(browser_screen.connecting_invite);
	if (joined > 0)
	{
		platform_log("online games: joined; the pregame screen asks the host for P1 %d, P2 %d, P3 %d, P4 %d "
			"(1: joining)", (int)player_ui_local_player_wants_to_play_multiplayer(0),
			(int)player_ui_local_player_wants_to_play_multiplayer(1),
			(int)player_ui_local_player_wants_to_play_multiplayer(2),
			(int)player_ui_local_player_wants_to_play_multiplayer(3));
		browser_screen.connecting = FALSE;
		browser_screen.active = FALSE;
		ui_widgets_close_all();
		lobby_screen_joined_from_list();
		ui_widget_load_by_name_or_tag(
			"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen",
			NONE, NULL, NONE, NONE, NONE, NONE);
	}
	else if (joined < 0)
	{
		browser_screen.connecting = FALSE;
		/* (the reason the join check gave, as the lists say it) */
		set_status(network_game_client_refusal()[0] ? network_game_client_refusal() : JOIN_REASON_NEEDS_UPDATE);
	}
	else if (system_milliseconds() - browser_screen.connecting_time > CONNECT_TIMEOUT)
	{
		browser_screen.connecting = FALSE;
		set_status(no_answer_reason());
	}
}

static long compare_names(
	unsigned short const *a,
	unsigned short const *b)
{
	long index;

	for (index = 0; index < BROWSER_NAME_LENGTH; index++)
	{
		unsigned short x = a[index] >= 'a' && a[index] <= 'z' ? (unsigned short)(a[index] - 32) : a[index];
		unsigned short y = b[index] >= 'a' && b[index] <= 'z' ? (unsigned short)(b[index] - 32) : b[index];

		if (x != y || !x)
			return (long)x - (long)y;
	}
	return 0;
}

/* whether a game is listed at all: in Shadowrun mode (shadowrun_mode.c)
only the games of hosts that play its game type (Delta's shadowrun
capability, which a host lists only in Shadowrun mode); outside it, every
game */
static boolean mode_has(
	struct browser_game const *game)
{
	if (!shadowrun_mode_active())
		return TRUE;
	return (game->capabilities & 1ul << _delta_capability_shadowrun) != 0;
}

/* whether a game is in the view shown */
static boolean view_has(
	struct browser_game const *game)
{
	switch (browser_screen.view)
	{
	case _view_public: return !game->opence_server;
	case _view_chupathingy:
		return !game->opence_server &&
			(game->hosting == BROWSER_HOSTING_OFFICIAL || game->protocol == BROWSER_PROTOCOL_DELTA);
	case _view_opence: return game->opence_server != 0;
	default: return TRUE;
	}
}

/* whether the view folds its empty OpenCE dedicated servers into one row */
static boolean view_folds(
	void)
{
	return (browser_screen.view == _view_all || browser_screen.view == _view_opence) &&
		strcmp(config_string("display.opence_empty_servers"), "shown") != 0;
}

/* an empty OpenCE dedicated server, in a view that folds them: after every
other game, in their row */
static boolean folded_game(
	struct browser_game const *game)
{
	return !game->players && game->opence_server && browser_screen.folds;
}

/* an OpenCE game no one is in (a player's or a dedicated server's): after
the other empty games */
static boolean empty_opence_game(
	struct browser_game const *game)
{
	return !game->players && (game->opence_server || game->protocol == BROWSER_PROTOCOL_OPENCE);
}

/* the selected row: the empty servers' (fold_row) */
static boolean fold_selected(
	void)
{
	return browser_screen.fold_row != NONE && browser_screen.selected == browser_screen.fold_row;
}

static long compare_games(
	struct browser_game const *a,
	struct browser_game const *b)
{
	long order;

	/* (the folded servers last, then by players, most first, whatever the
	order: it breaks ties; empty OpenCE games after the other empty games) */
	if (folded_game(a) != folded_game(b))
		return folded_game(a) ? 1 : -1;
	if (a->players != b->players)
		return (long)b->players - (long)a->players;
	if (empty_opence_game(a) != empty_opence_game(b))
		return empty_opence_game(a) ? 1 : -1;
	/* (closed games last, those of another version after them, whatever the order) */
	if (!browser_game_version_state(a) != !browser_game_version_state(b))
		return browser_game_version_state(a) ? 1 : -1;
	if (a->open != b->open)
		return a->open ? -1 : 1;
	switch (browser_screen.sort)
	{
	case SORT_NAME: order = compare_names(a->name, b->name); break;
	case SORT_MAP:
	{
		char a_name[64], b_name[64];

		order = strcmp(game_map_display_name(a, a_name, sizeof(a_name)), game_map_display_name(b, b_name, sizeof(b_name)));
		/* (an Xbox map before Halo PC's of the same name, Custom Edition's
		before HaloMD's) */
		if (!order)
			order = (long)map_family(a->map) - (long)map_family(b->map);
		break;
	}
	case SORT_TYPE: order = (long)a->engine * 2 + a->teams - ((long)b->engine * 2 + b->teams); break;
	case SORT_PING:
		/* (measured, then estimated, then none) */
		order = browser_ping_order(a->ping, a->ping_estimated, b->ping, b->ping_estimated);
		break;
	default: order = (long)b->players - (long)a->players; break;
	}
	return order ? order : compare_names(a->name, b->name);
}

/* whether two invites are the same host's: their first halves, its key
hash in hexadecimal, alike in either case */
static boolean same_key_hash(
	char const *a,
	char const *b)
{
	short index;

	for (index = 0; index < BROWSER_INVITE_LENGTH / 2; index++)
	{
		char x = a[index] >= 'A' && a[index] <= 'F' ? (char)(a[index] - 'A' + 'a') : a[index];
		char y = b[index] >= 'A' && b[index] <= 'F' ? (char)(b[index] - 'A' + 'a') : b[index];

		if (!x || x != y)
			return FALSE;
	}
	return TRUE;
}

/* the game list's games, in the screen's order; the selection stays on its
game, the list's order changing under it as players come and go: by its
invite, or by its host's key hash (an invite's first half) when the second
half, its token, is new (a host that listed its game again) */
static void fetch_games(
	void)
{
	char invite[BROWSER_INVITE_LENGTH + 1];
#if !defined(HALO_VITA)
	static struct browser_game sorted[BROWSER_MAXIMUM_GAMES];
#endif
	short order[BROWSER_MAXIMUM_GAMES];
	short index, other;

	boolean fold = view_folds();

	browser_screen.folds = fold;
	browser_screen.fetch_time = system_milliseconds();
	if (!browser_screen.fetch_time)
		browser_screen.fetch_time = 1;

	invite[0] = 0;
	if (browser_screen.selected >= 0 && browser_screen.selected < browser_screen.count && !fold_selected())
		csstrncpy(invite, browser_screen.games[browser_screen.selected].invite, sizeof(invite) - 1);
	invite[sizeof(invite) - 1] = 0;
	browser_screen.count = (short)browser_get_games(browser_screen.games, BROWSER_MAXIMUM_GAMES);
	browser_screen.count = (short)name_opence_mcc_maps(browser_screen.games, browser_screen.count, TRUE);
	/* (co-op games are listed with the others, whatever list they came from;
	the filter, Back, picks which kind, in either list) */
	for (index = other = 0; index < browser_screen.count; index++)
	{
		if ((shadowrun_mode_active() || browser_list_filter_allows(browser_screen.games[index].map)) &&
			mode_has(&browser_screen.games[index]) &&
			view_has(&browser_screen.games[index]))
			browser_screen.games[other++] = browser_screen.games[index];
	}
	browser_screen.count = other;
	/* (insertion, of their indexes: a few dozen games, and a game is a
	large record; stable, as the records' own sort was) */
	for (index = 0; index < browser_screen.count; index++)
	{
		short game = index;

		for (other = index; other > 0 && compare_games(&browser_screen.games[order[other - 1]],
			&browser_screen.games[game]) > 0; other--)
		{
			order[other] = order[other - 1];
		}
		order[other] = game;
	}
#if defined(HALO_VITA)
	/* (the Vita: the order put in place a cycle at a time, one game held aside, not through a copy of the list -
	108 KB of its static memory) */
	for (index = 0; index < browser_screen.count; index++)
	{
		struct browser_game held;
		short at = index;

		if (order[index] == index)
			continue;
		held = browser_screen.games[index];
		while (order[at] != index)
		{
			short from = order[at];

			browser_screen.games[at] = browser_screen.games[from];
			order[at] = at;
			at = from;
		}
		browser_screen.games[at] = held;
		order[at] = at;
	}
#else
	for (index = 0; index < browser_screen.count; index++)
		sorted[index] = browser_screen.games[order[index]];
	csmemcpy(browser_screen.games, sorted, sizeof(sorted[0]) * (size_t)browser_screen.count);
#endif
	browser_screen.listed = browser_screen.count;
	browser_screen.listed_players = 0;
	browser_screen.empty_count = 0;
	for (index = 0; index < browser_screen.count; index++)
	{
		browser_screen.listed_players += browser_screen.games[index].players;
		if (folded_game(&browser_screen.games[index]))
			browser_screen.empty_count++;
	}
	/* the empty servers (last, compare_games) in one row of their own, and
	under it once opened */
	browser_screen.fold_row = NONE;
	if (fold && browser_screen.empty_count)
	{
		browser_screen.fold_row = (short)(browser_screen.count - browser_screen.empty_count);
		if (browser_screen.empty_open)
		{
			for (index = browser_screen.count; index > browser_screen.fold_row; index--)
				browser_screen.games[index] = browser_screen.games[index - 1];
			browser_screen.count++;
		}
		else
			browser_screen.count = (short)(browser_screen.fold_row + 1);
		csmemset(&browser_screen.games[browser_screen.fold_row], 0, sizeof(browser_screen.games[0]));
	}
	if (invite[0])
	{
		short same_host = NONE;

		for (index = 0; index < browser_screen.count; index++)
		{
			if (index == browser_screen.fold_row)
				continue;
			if (!strcmp(browser_screen.games[index].invite, invite))
				break;
			if (same_host == NONE &&
				same_key_hash(browser_screen.games[index].invite, invite))
			{
				same_host = index;
			}
		}
		if (index < browser_screen.count)
			browser_screen.selected = index;
		else if (same_host != NONE)
			browser_screen.selected = same_host;
	}
}

/* another view (LB, RB, or the pointer on its tab), on its first game, its
empty servers closed */
static void show_view(
	short view)
{
	browser_screen.view = (short)((view + NUMBER_OF_VIEWS) % NUMBER_OF_VIEWS);
	browser_screen.selected = 0;
	browser_screen.empty_open = FALSE;
	fetch_games();
}

/* A on the empty servers' row: opened, or closed */
static void toggle_fold(
	void)
{
	browser_screen.empty_open = !browser_screen.empty_open;
	fetch_games();
	browser_screen.selected = browser_screen.fold_row == NONE ? 0 : browser_screen.fold_row;
}

/* a game picked by its invite (its first length characters, any case):
the view shown, else ALL, with its empty servers opened if it is one of
them. Its index, else NONE */
static short find_game(
	char const *invite,
	long length)
{
	short attempt, index;

	for (attempt = 0; attempt < 2; attempt++)
	{
		if (attempt)
		{
			browser_screen.view = _view_all;
			browser_screen.empty_open = TRUE;
			fetch_games();
		}
		for (index = 0; index < browser_screen.count; index++)
		{
			if (index != browser_screen.fold_row && !_strnicmp(browser_screen.games[index].invite, invite, length))
				return index;
		}
	}
	return NONE;
}

/* the game types this build plays: the Xbox's (0 is co-op), and Bomb
(game_engine_bomb.c) in a build with it; a game of another (a newer
build's) is listed, marked and not joined */
/* a Shadowrun server's game: its game type's, from a host with the
Shadowrun capability (shadowrun_mode.c's) */
static boolean shadowrun_game(
	struct browser_game const *game)
{
	return game->engine == game_engine_shadowrun && (game->capabilities & 1ul << _delta_capability_shadowrun) != 0;
}

static char const *game_type_blocker(
	struct browser_game const *game)
{
#ifdef HALO_GAME_BROWSER
	long last = game_engine_bomb;
#else
	long last = game_engine_race;
#endif

	/* (a game of OpenCE's own game types this build does not play, by the
	kind its listing says, as the game's own message says it on joining:
	network_client_message_handler.c; SWAT and Hardcore are played,
	docs/modes.md) */
	{
		static char opence_text[96];
		char const *kind = network_rules_kind_name(game->kind, game->engine, 0);

		if (kind && network_rules_modes_unplayed(network_rules_kind_needed(game->kind, game->engine)))
		{
			snprintf(opence_text, sizeof(opence_text), JOIN_REASON_OPENCE_GAME_TYPE, kind);
			return opence_text;
		}
	}
	if (game->engine >= 0 && game->engine <= last)
		return NULL;
	/* (a Shadowrun game: joined in Shadowrun mode; outside the mode a
	Shadowrun server's game, which says so, needs the mode, not an update:
	one line for it, shadowrun_mode.h) */
	if (game->engine == game_engine_shadowrun && shadowrun_mode_active())
		return NULL;
	if (shadowrun_game(game))
		return SHADOWRUN_MODE_NEEDS_MODE;
	return game->engine == game_engine_bomb ? JOIN_REASON_NEEDS_BOMB : JOIN_REASON_NEEDS_UPDATE;
}

/* why a game of another network version is not joined, or NULL for one this
build can: it is listed and marked, not hidden */
static char const *version_blocker(
	struct browser_game const *game,
	char *text,
	long size)
{
	int state = browser_game_version_state(game);

	if (!state)
		return NULL;
	snprintf(text, (size_t)size, "%s", JOIN_REASON_TEXT(JOIN_REASON_OF_VERSION_STATE(state)));
	return text;
}

/* what this machine lacks to join a game on a Custom Edition map, or NULL
when nothing (ce_map_state) */
static char const *ce_map_blocker(
	struct browser_game const *game,
	char *text,
	long size)
{
	char file[BROWSER_MAP_LENGTH], display[BROWSER_MAP_LENGTH];
	short family = map_file(game->map, file, sizeof(file));

	/* (and in Halo 2 or Halo 3 mode, its own title's game on a map of its
	own files) */
	if (title_current() != TITLE_HALO1 && halo2_mode_title_of_map(game->map) == title_current())
		return NULL;
	/* (OpenCE's bare name of a map that may be either kind: said so, and
	joined to find out) */
	if (ce_map_ask_host(game))
	{
		snprintf(text, (size_t)size, "%s", ASK_HOST_TEXT);
		return text;
	}
	switch (ce_map_state(game, FALSE))
	{
	case _ce_map_missing:
		/* (an MCC map: its file in maps_mcc, or the Workshop item it is from,
		mcc_maps\<item id>\<map>, to subscribe to in Steam) */
		if (mcc_level_name(game->map))
		{
			char const *package = game->map + 9, *end = strpbrk(package, "\\/");
			long digits = end ? (long)(end - package) : 0, index;
			char path[BROWSER_MAP_LENGTH + 16];

			for (index = 0; index < digits && package[index] >= '0' && package[index] <= '9'; index++)
				;
			/* (A gets it through the player's Steam: offer_workshop_item) */
			if (mcc_workshop_offerable(game))
				snprintf(text, (size_t)size, "Not installed. JOIN gets it from the Steam Workshop.");
			else if (digits && index == digits && digits < 24)
				snprintf(text, (size_t)size, "Missing: Steam Workshop item %.*s", (int)digits, package);
			else
			{
				snprintf(path, sizeof(path), GAME_ASSETS_SHOWN_MCC "/%s.map", package);
				snprintf(text, (size_t)size, JOIN_REASON_MAP_MISSING, path);
			}
			return text;
		}
		/* (a hashed name by the file the player knows: map_archive.h) */
		map_archive_display_name(file, display, (int)sizeof(display));
		if (ce_map_stock(game))
		{
			char first[96], second[160];

			map_family_stock_need(file, 0, first, sizeof(first), second, sizeof(second), text, size);
		}
		else if (ce_map_downloadable(game))
		{
			char path[BROWSER_MAP_LENGTH + 16];

			snprintf(path, sizeof(path), "%s/%s.map", map_family_folder(family), display);
			snprintf(text, (size_t)size, JOIN_REASON_MAP_DOWNLOAD, path);
		}
		/* (a pack's map: its pack's folder, assets_halo/<pack>) */
		else if (family == _map_family_pack)
		{
			char pack[MAP_PACK_ID_LENGTH + 1], path[GAME_ASSETS_NAME_LENGTH + BROWSER_MAP_LENGTH + 16];
			char folder[GAME_ASSETS_NAME_LENGTH + 1];

			map_family_pack_id(game->map, pack, sizeof(pack));
			snprintf(path, sizeof(path), "%s/%s.map", game_assets_pack_shown(pack, folder, sizeof(folder)), file);
			snprintf(text, (size_t)size, JOIN_REASON_MAP_MISSING, path);
		}
		else
		{
			char path[BROWSER_MAP_LENGTH + 16];

			snprintf(path, sizeof(path), "%s/%s.map", map_family_folder(family), display);
			snprintf(text, (size_t)size, JOIN_REASON_MAP_MISSING, path);
		}
		return text;
	case _ce_map_unsupported:
		snprintf(text, (size_t)size, JOIN_REASON_MAPS_UNSUPPORTED, family == _map_family_halomd ? "HaloMD" : "Halo PC");
		return text;
	case _ce_map_no_resources:
		snprintf(text, (size_t)size, "%s", JOIN_REASON_CE_RESOURCES);
		return text;
	default:
		return NULL;
	}
}

/* whether this copy is linked to a profile (browser.c), and its name */
static boolean profile_linked(
	char *handle,
	long size)
{
	return browser_profile_linked(handle, (int)size) != 0;
}

/* whether Start opens Link Profile: no Delta Profile screen to do it
(display.delta_profile off) and this copy not linked */
static boolean start_links(
	void)
{
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	if (profile_screen_available())
		return FALSE;
#endif
	return !profile_linked(NULL, 0);
}

/* Start (start_links): a Link Profile code, for the profile the screen's games are joined
with (its name goes to the page, to say who it links) */
static void open_link_profile(
	void)
{
	struct player_profile profile;
	unsigned short name[BROWSER_PLAYER_NAME_LENGTH];
	long index;

	csmemset(name, 0, sizeof(name));
	/* (the profile join_first_player takes: no saved file that is not one) */
	if (first_player_profile(&profile) != NONE)
	{
		for (index = 0; index < NUMBEROF(name) - 1 && index < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH &&
			profile.player_name[index]; index++)
		{
			name[index] = (unsigned short)profile.player_name[index];
		}
	}
	browser_screen.connect_open = TRUE;
	browser_screen.connect_changed_time = system_milliseconds();
	browser_connect_start(name);
	browser_connect_get(&browser_screen.connect);
}

static void close_link_profile(
	void)
{
	browser_screen.connect_open = FALSE;
	browser_screen.connect_changed_time = system_milliseconds();
	browser_connect_stop();
}

/* the panel's buttons: A and B answer its question while it asks one, RB
asks for a new code once the last is done with, B closes it */
static void link_profile_button(
	short button)
{
	struct browser_connect const *connect = &browser_screen.connect;
	boolean asking = connect->state == BROWSER_CONNECT_CONFIRM;
	boolean done = connect->state == BROWSER_CONNECT_EXPIRED || connect->state == BROWSER_CONNECT_DECLINED ||
		connect->state == BROWSER_CONNECT_FAILED;

	switch (button)
	{
	case _gamepad_analog_button_a:
		if (asking && !connect->answered)
			browser_connect_answer(TRUE);
		break;
	case _gamepad_analog_button_b:
		if (asking)
		{
			if (!connect->answered)
				browser_connect_answer(FALSE);
		}
		else
			close_link_profile();
		break;
	case _gamepad_analog_button_black:
		if (done)
			open_link_profile();
		break;
	default: break;
	}
}

/* ---------- public code */

boolean browser_screen_active(
	void)
{
	/* (the preview's SELECT PROFILE is up in its place: lobby_screen.c) */
	return browser_screen.active && !lobby_screen_adding_players();
}

/* the screen opened (the Multiplayer menu's ONLINE GAMES, interface/ui_widget.c) */
/* (browser.c's browser_mcc_campaign: an MCC map's kind, from the MCC
catalog) */
static int mcc_campaign(
	const char *map)
{
	return mcc_maps_level_campaign(map) != 0;
}

void browser_screen_open(
	void)
{
	browser_screen.active = TRUE;
	browser_mcc_campaign = mcc_campaign;
	/* (Chupathingy maps' index and blacklist, fresh for the games joined
	from here: map_repo.h) */
	map_repo_game_refresh_soon();
	browser_screen.selected = 0;
	/* (the session's first: the config's view, else CHUPATHINGY + PUBLIC) */
	if (!browser_screen.view_chosen)
	{
		short view;

		browser_screen.view = _view_public;
		for (view = 0; view < NUMBER_OF_VIEWS; view++)
		{
			if (!strcmp(config_string("display.online_games_view"), view_keys[view]))
				browser_screen.view = view;
		}
		browser_screen.view_chosen = TRUE;
	}
	browser_screen.status[0] = 0;
	browser_screen.connecting = FALSE;
	if (browser_screen.connect_open)
		close_link_profile();
	password_close();
	browser_screen.opened_time = system_milliseconds();
	/* (the menu's A, still queued, is not a pick) */
	event_manager_flush();
	/* the network searching, as System Link's list starts it: a game left
	behind (a lobby backed out of) ended */
	if (!ui_online_games_start_network())
		set_status("Could not start the network.");
	fetch_games();
}

static void browser_screen_map_rejoin_set(void);

void browser_screen_map_missing(
	char const *file,
	unsigned long version)
{
#if defined(HALO_CUSTOM_EDITION) && !defined(HALO_SERVER)
	if (browser_screen.offer != _offer_none)
		return;
	/* (one of Halo PC's own maps: its panel says where to copy it from, in
	place of the main menu's error, whose dialog is too small for it) */
	if (map_archive_stock_name(file))
	{
		csstrncpy(browser_screen.offer_file, file, sizeof(browser_screen.offer_file) - 1);
		browser_screen.offer_file[sizeof(browser_screen.offer_file) - 1] = 0;
		browser_screen.offer_version = version;
		browser_screen.stock_pending = TRUE;
		return;
	}
	if (!map_download_possible(file))
		return;
	csstrncpy(browser_screen.offer_file, file, sizeof(browser_screen.offer_file) - 1);
	browser_screen.offer_file[sizeof(browser_screen.offer_file) - 1] = 0;
	map_archive_display_name(browser_screen.offer_file, browser_screen.offer_display,
		(int)sizeof(browser_screen.offer_display));
	browser_screen.offer_version = version;
	browser_screen.offer_workshop = FALSE;
	browser_screen_map_rejoin_set();
	error(_error_silent, "map download: the join left for %s.map; offered over the main menu, then the game joined again%s",
		file, browser_screen.rejoin_invite[0] ? " (through its invite)" : " (on the local network)");
#else
	(void)file;
	(void)version;
#endif
}

/* the host left, to join again once the map is here: its identifier, and its
invite when the one last joined is its */
static void browser_screen_map_rejoin_set(
	void)
{
#if defined(HALO_CUSTOM_EDITION) && !defined(HALO_SERVER)
	char invite[BROWSER_INVITE_LENGTH + 1];

	network_game_client_joined_host_identifier(browser_screen.rejoin_host, sizeof(browser_screen.rejoin_host));
	browser_screen.rejoin_invite[0] = 0;
	/* (the invite last joined, if it is this host's: its first 12 hex
	digits are the host's identifier, the first byte's two low bits set as
	an identifier's are: network_client_manager.c) */
	if (p2p_joined_invite(invite, sizeof(invite)) && strlen(invite) >= 12 &&
		!_strnicmp(invite + 2, browser_screen.rejoin_host + 2, 10))
	{
		char first[3];
		unsigned int value = 0;

		first[0] = invite[0];
		first[1] = invite[1];
		first[2] = 0;
		if (sscanf(first, "%2x", &value) == 1)
		{
			snprintf(first, sizeof(first), "%02x", (value & 0xFC) | 0x02);
			if (!_strnicmp(first, browser_screen.rejoin_host, 2))
				csstrncpy(browser_screen.rejoin_invite, invite, sizeof(browser_screen.rejoin_invite) - 1);
		}
	}
	browser_screen.rejoin_invite[sizeof(browser_screen.rejoin_invite) - 1] = 0;
	browser_screen.rejoin_pending = TRUE;
#endif
}

/* (the Steam Deck build) the stalls and sleeps longer than a host waits
for a silent machine (the Halo 1 host's 15 s, network_server_manager.c),
and how soon after a wake the game lost still counts as lost to it */
#ifdef HALO_STEAM_DECK
/* port/linux/src/sdl_platform.c */
unsigned int platform_slept_recently(unsigned int within_milliseconds);
#endif
#define WAKE_REJOIN_MILLISECONDS 10000
#define WAKE_REJOIN_WINDOW_MILLISECONDS 30000

/* the game host lost (main.c), stalled_milliseconds the frame's time since
the last when it was long: in the Steam Deck build, a game lost to this
machine's own sleep (platform_slept_recently) or stop (a frame of 10 s or
more: the process stopped, as a sleep that a system's clock leaves out
would be) is joined again from the main menu, as a join left for a map is
once it is in place (rejoin), in place of the error. Only Halo 1's games
of the local network or of an invite: the host this machine joined */
void browser_screen_host_lost(
	unsigned long stalled_milliseconds)
{
#if defined(HALO_STEAM_DECK) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_SERVER)
	unsigned int slept = platform_slept_recently(WAKE_REJOIN_WINDOW_MILLISECONDS);

	if (stalled_milliseconds < WAKE_REJOIN_MILLISECONDS && slept < WAKE_REJOIN_MILLISECONDS)
		return;
	if (browser_screen_hidden() || browser_screen.offer != _offer_none || browser_screen.rejoin_pending ||
		global_network_game_server_get())
	{
		return;
	}
	browser_screen_map_rejoin_set();
	if (!browser_screen.rejoin_host[0])
	{
		browser_screen.rejoin_pending = FALSE;
		return;
	}
	browser_screen.wake_rejoin = TRUE;
	platform_log("steam deck: the game was lost after %s of %.1f s: it is joined again from the main menu",
		stalled_milliseconds >= WAKE_REJOIN_MILLISECONDS ? "a stop" : "a sleep",
		(double)(stalled_milliseconds >= WAKE_REJOIN_MILLISECONDS ? stalled_milliseconds : slept) / 1000.0);
#else
	(void)stalled_milliseconds;
#endif
}

/* a join refused for want of an MCC Workshop map (mcc_identity.c): offered
over the main menu as a missing Custom Edition map is, through the player's
own Steam (network.workshop_downloads), then the game joined again */
void browser_screen_workshop_missing(
	char const *id,
	char const *title)
{
#if defined(HALO_CUSTOM_EDITION) && !defined(HALO_SERVER) && (!defined(HALO_ANDROID) || defined(HALO_PORT_ANDROID_STEAM))
	if (browser_screen.offer != _offer_none || browser_screen.rejoin_pending ||
		workshop_join_setting() == WORKSHOP_JOIN_NEVER || !workshop_browser_offered())
	{
		return;
	}
	csstrncpy(browser_screen.offer_workshop_id, id, sizeof(browser_screen.offer_workshop_id) - 1);
	browser_screen.offer_workshop_id[sizeof(browser_screen.offer_workshop_id) - 1] = 0;
	browser_screen.offer_join_invite[0] = 0;
	/* (the host's name for it until Steam answers with its own title, never
	the bare number; printable characters only) */
	{
		long index, used = 0;

		for (index = 0; title && title[index] && used < (long)sizeof(browser_screen.offer_display) - 1; index++)
		{
			if ((unsigned char)title[index] >= ' ' && (unsigned char)title[index] < 0x7F)
				browser_screen.offer_display[used++] = title[index];
		}
		browser_screen.offer_display[used] = 0;
		if (!used)
			snprintf(browser_screen.offer_display, sizeof(browser_screen.offer_display), "a Workshop map");
	}
	browser_screen.offer_file[0] = 0;
	browser_screen.offer_workshop = TRUE;
	browser_screen.offer_workshop_size = 0;
	browser_screen.offer_workshop_check = workshop_join_check(id) ? WORKSHOP_CHECK_ASKING : WORKSHOP_CHECK_FAILED;
	platform_log("workshop: the host names item %s \"%.64s\"; Steam is asked for its own details", id,
		title ? title : "");
	/* (the host joined again as browser_screen_map_missing has it) */
	browser_screen_map_rejoin_set();
	error(_error_silent, "workshop: the join left for item %s; offered over the main menu, then the game joined again", id);
#else
	(void)id;
	(void)title;
#endif
}

boolean browser_screen_open_map_offer(
	void)
{
	if (browser_screen.stock_pending)
	{
		char file[sizeof(browser_screen.offer_file)];

		browser_screen.stock_pending = FALSE;
		csstrncpy(file, browser_screen.offer_file, sizeof(file) - 1);
		file[sizeof(file) - 1] = 0;
		browser_screen_open();
		offer_stock(file, browser_screen.offer_version);
		browser_screen.offer_closes_screen = TRUE;
		return TRUE;
	}
	if (!browser_screen.rejoin_pending)
		return FALSE;
	browser_screen_open();
	csstrncpy(browser_screen.connecting_name, "the game", sizeof(browser_screen.connecting_name) - 1);
	if (browser_screen.wake_rejoin)
	{
		/* (no map to get: the game joined again at once) */
		rejoin();
		return TRUE;
	}
	if (browser_screen.offer_workshop)
	{
		browser_screen.offer_dont_ask = FALSE;
		browser_screen.offer_time = system_milliseconds();
		/* (asked, or got at once with "always", only once Steam has
		answered for it: follow_workshop_check) */
		browser_screen.offer = _offer_asking;
		return TRUE;
	}
	offer_map(browser_screen.offer_file, browser_screen.offer_version);
	return TRUE;
}

/* a game joined by its invite link from outside the screen (DELTA's party
following its leader, guide.c): the screen opens over the menus and joins
it as a pasted link does, saying who it follows. FALSE for text with no
invite, or with no menus up */
boolean browser_screen_join_link_listed(char const *link, char const *name, boolean open);

boolean browser_screen_join_link(
	char const *link,
	char const *name)
{
	return browser_screen_join_link_listed(link, name, FALSE);
}

/* browser_screen_join_link, open TRUE for a public game's invite (a
listing's, which Discord's Join gives: p2p_join_listed_invite) */
boolean browser_screen_join_link_listed(
	char const *link,
	char const *name,
	boolean open)
{
	char code[BROWSER_INVITE_LENGTH + 1];
	char const *start = link;
	long length = 0;

	if (!link || !main_menu_is_active())
		return FALSE;
	if (p2p_invite_link_digits(link))
		start = p2p_invite_link_digits(link);
	while (length < BROWSER_INVITE_LENGTH && ((start[length] >= '0' && start[length] <= '9') ||
		((start[length] | 0x20) >= 'a' && (start[length] | 0x20) <= 'f')))
	{
		code[length] = start[length];
		length++;
	}
	code[length] = 0;
	if (length != 44 && length != 64)
		return FALSE;
	if (!browser_screen.active)
		browser_screen_open();
	join_invite(code, NULL, open);
	if (name && name[0])
	{
		csstrncpy(browser_screen.connecting_name, name, sizeof(browser_screen.connecting_name) - 1);
		browser_screen.connecting_name[sizeof(browser_screen.connecting_name) - 1] = 0;
	}
	return TRUE;
}

/* the listed game an invite (its link, or the text around it) is for, if
the game list knows it: its name and its map as players name it, for the
clipboard's invite (invite_prompt.c) */
boolean browser_screen_invite_game(
	char const *link,
	char *name,
	long name_size,
	char *map,
	long map_size)
{
	static struct browser_game games[BROWSER_MAXIMUM_GAMES];
	char invite[BROWSER_INVITE_LENGTH + 1];
	char const *start;
	long length = 0;
	short count, index;

	/* (halo://join/, or the site's join page) */
	start = p2p_invite_link_digits(link);
	if (!start)
		return FALSE;
	while (length < BROWSER_INVITE_LENGTH && ((start[length] >= '0' && start[length] <= '9') ||
		((start[length] | 0x20) >= 'a' && (start[length] | 0x20) <= 'f')))
	{
		invite[length] = start[length];
		length++;
	}
	invite[length] = 0;
	if (length < BROWSER_INVITE_LENGTH)
		return FALSE;
	count = (short)browser_get_games(games, BROWSER_MAXIMUM_GAMES);
	name_opence_mcc_maps(games, count, FALSE);
	for (index = 0; index < count; index++)
	{
		if (strlen(games[index].invite) == BROWSER_INVITE_LENGTH &&
			!_strnicmp(games[index].invite, invite, BROWSER_INVITE_LENGTH))
		{
			char text[64];

			utf8_name(games[index].name, name, name_size);
			snprintf(map, (size_t)map_size, "%s", game_map_display_name(&games[index], text, sizeof(text)));
			return TRUE;
		}
	}
	return FALSE;
}

/* a game the PC menus' Server Browser joins (menu_functions.c), by its
invite (a link, or its hex digits): if the game list says it plays a
verified playlist whose map set this run has not answered, Online Games
opens over the menus with the offer, and joins the game itself after it
(TRUE: the browser's join is left to it) */
boolean browser_screen_playlist_offer(
	char const *link)
{
	char invite[BROWSER_INVITE_LENGTH + 1];
	char const *start = link;
	long length = 0;
	short index;

	if (!link || !playlist_download_possible() || browser_screen.active)
		return FALSE;
	if (p2p_invite_link_digits(link))
		start = p2p_invite_link_digits(link);
	while (length < BROWSER_INVITE_LENGTH && ((start[length] >= '0' && start[length] <= '9') ||
		((start[length] | 0x20) >= 'a' && (start[length] | 0x20) <= 'f')))
	{
		invite[length] = start[length];
		length++;
	}
	invite[length] = 0;
	if (length < BROWSER_INVITE_LENGTH)
		return FALSE;
	browser_screen_open();
	index = find_game(invite, BROWSER_INVITE_LENGTH);
	if (index != NONE && browser_screen.games[index].playlist[0])
	{
		browser_screen.selected = index;
		if (playlist_offer_begin(&browser_screen.games[index]))
			return TRUE;
	}
	browser_screen.active = FALSE;
	return FALSE;
}

/* Y: a game of this machine's, as System Link's Y makes one (the new game's
map chosen next; once it starts, the game list lists it) */
static void create_game(
	void)
{
	join_first_player();
	if (ui_widget_online_games_create_game_from_list())
		browser_screen.active = FALSE;
	else
		set_status("Could not create a game.");
}

/* port: the Delta Guide's Workshop PLAY of a multiplayer item
(menu_functions.c's pc_menu_workshop_play): Create Game, as Y makes one */
boolean browser_screen_create_game(
	void)
{
	join_first_player();
	return ui_widget_online_games_create_game();
}

/* the Multiplayer menu's ONLINE CO-OP (menu_functions.c's
pc_menus_coop_online): Create Game, as Y makes one, from ONLINE CO-OP */
boolean browser_screen_create_coop_game(
	void)
{
	boolean ui_widget_online_games_create_coop_game(void);

	join_first_player();
	return ui_widget_online_games_create_coop_game();
}

/* the selection moved by move games, kept on the list */
static void step(
	short move)
{
	browser_screen.selected = (short)PIN(browser_screen.selected + move, 0,
		MAX(0, browser_screen.count - 1));
}

/* a step held down: the event manager sends the d-pad's and the stick's
direction every frame while it's held, so the list moved a row a frame.
The first press moves at once; held, it waits, then repeats at a steady
pace, as the menus do */
static void held_step(
	short move)
{
	static unsigned long last_event_time, last_step_time;
	static short last_move;
	static boolean repeating;
	unsigned long now = system_milliseconds();

	if (move != last_move || now - last_event_time > STEP_RELEASE_GAP)
	{
		step(move);
		last_step_time = now;
		repeating = FALSE;
	}
	else if (now - last_step_time >= (repeating ? STEP_REPEAT_INTERVAL : STEP_FIRST_REPEAT_DELAY))
	{
		step(move);
		last_step_time = now;
		repeating = TRUE;
	}
	last_move = move;
	last_event_time = now;
}

/* the public listings followed while the screen is up, for which games
have a password (browser_follow_listings); it closes in a press or a frame
of browser_screen_process, which then stops following them */
static void follow_listings(
	void)
{
	static boolean following;

	if (following != browser_screen.active)
	{
		following = browser_screen.active;
		browser_follow_listings(following);
	}
}

/* a button pressed: the controller's, or the pointer's on its prompt */
static void press(
	short button)
{
	if (system_milliseconds() - browser_screen.connect_changed_time < CONNECT_SETTLE)
		return;
	/* (debug.join_screen's preview: B closes it, back to the list) */
	if (browser_screen.join_preview)
	{
		if (button == _gamepad_analog_button_b)
			browser_screen.join_preview = 0;
		return;
	}
	/* (Link Profile's panel takes the buttons while it is up, and the map
offer's while it is) */
	if (browser_screen.connect_open)
	{
		link_profile_button(button);
		return;
	}
	if (browser_screen.offer != _offer_none)
	{
		if (system_milliseconds() - browser_screen.offer_time >= CONNECT_SETTLE)
			offer_button(button);
		return;
	}
	if (browser_screen.playlist_offer != _playlist_none)
	{
		if (system_milliseconds() - browser_screen.playlist_time >= CONNECT_SETTLE)
			playlist_offer_button(button);
		return;
	}
	if (browser_screen.password_open)
	{
		if (system_milliseconds() - browser_screen.password_time >= CONNECT_SETTLE)
			password_button(button);
		return;
	}
	switch (button)
	{
	case _gamepad_binary_button_dpad_up: held_step(-1); break;
	case _gamepad_binary_button_dpad_down: held_step(1); break;
	case _gamepad_binary_button_dpad_left: held_step(-ROWS_PER_PAGE); break;
	case _gamepad_binary_button_dpad_right: held_step(ROWS_PER_PAGE); break;
	case _gamepad_analog_button_a:
		if (!browser_screen.connecting && system_milliseconds() - browser_screen.opened_time > OPEN_SETTLE)
			join_selected();
		break;
	case _gamepad_binary_button_start:
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
		/* (Delta Profile's screen: the Chupathingy menus' own, else the
		screen of code, which links an unlinked copy itself) */
		if (profile_screen_available())
		{
			if (pc_menus_chupathingy() ? pc_menu_delta_profile_open() : (profile_screen_open(TRUE), TRUE))
				browser_screen.active = FALSE;
			break;
		}
#endif
		/* (without it, with display.delta_profile off: Link Profile while
		this copy is not linked, else the web page) */
		if (start_links())
		{
			if (!browser_screen.connecting)
				open_link_profile();
			break;
		}
		browser_open_profile();
		set_status("Opening your profile in the web browser");
		break;
	case _gamepad_analog_button_x:
		fetch_games();
		set_status("Refreshed");
		break;
	case _gamepad_analog_button_y:
		if (!browser_screen.connecting && system_milliseconds() - browser_screen.opened_time > OPEN_SETTLE)
			create_game();
		break;
	case _gamepad_binary_button_back:
		/* (Back: the filter, All / Multiplayer / Co-op; none in Shadowrun
		mode) */
		if (shadowrun_mode_active())
			break;
		browser_list_filter_cycle();
		fetch_games();
		browser_screen.selected = 0;
		break;
	case _gamepad_analog_button_left_trigger:
		browser_screen.sort = (short)((browser_screen.sort + NUMBER_OF_SORTS - 1) % NUMBER_OF_SORTS);
		fetch_games();
		break;
	/* (LB and RB: the views) */
	case _gamepad_analog_button_white:
		show_view((short)(browser_screen.view - 1));
		break;
	case _gamepad_analog_button_right_trigger:
		browser_screen.sort = (short)((browser_screen.sort + 1) % NUMBER_OF_SORTS);
		fetch_games();
		break;
	case _gamepad_analog_button_black:
		show_view((short)(browser_screen.view + 1));
		break;
	case _gamepad_analog_button_b:
		/* (B while a host is waited for: the wait given up) */
		if (browser_screen.connecting)
			browser_screen.connecting = FALSE;
		else
			browser_screen.active = FALSE;
		break;
	default: break;
	}
}

static short badge_family(char const *map);
static char const *family_badge_tag(short family, char const *map);

/* (the network test's browse, network_test.c) the screen's index'th game:
its map as listed, its name and tag as the list shows them, and what stops
a join ("-" for nothing), as a line; FALSE past the last */
boolean browser_screen_debug_game(
	long index,
	char *text,
	long size)
{
	char name[BROWSER_MAP_LENGTH], blocker[160];
	struct browser_game const *game;
	short family;

	if (index < 0 || index >= browser_screen.count)
		return FALSE;
	game = &browser_screen.games[index];
	family = badge_family(game->map);
	if (!ce_map_blocker(game, blocker, sizeof(blocker)))
		snprintf(blocker, sizeof(blocker), "-");
	snprintf(text, (size_t)size, "map %s, shown as %s [%s], version %u, join: %s", game->map,
		game_map_display_name(game, name, sizeof(name)), ce_map_ask_host(game) ? "no tag" : family_badge_tag(family, game->map),
		(unsigned)game->version, blocker);
	return TRUE;
}

/* (the server monitor, net_monitor.c) the screen's index'th game as the
screen lists it; FALSE past the last */
boolean browser_screen_debug_listing(
	long index,
	struct browser_game *game)
{
	if (index < 0 || index >= browser_screen.count)
		return FALSE;
	*game = browser_screen.games[index];
	return TRUE;
}

/* (the network test's browse:join) the screen's index'th game picked, as A
on it does */
void browser_screen_debug_join(
	long index)
{
	if (index < 0 || index >= browser_screen.count)
		return;
	browser_screen.selected = (short)index;
	join_selected();
}

/* debug.workshop_offer "<id>:<title>": the join's Workshop offer over the
main menu once, as a refused join leaves it, for tests and screenshots
(each frame: guide_workshop.c) */
void browser_screen_debug_workshop_offer(
	void)
{
	static boolean debug_offer_done;
	char const *offer = config_string("debug.workshop_offer");
	boolean main_menu_is_active(void);

	if (!debug_offer_done && offer && offer[0] && main_menu_is_active())
	{
		char id[24], title[48];
		char const *colon = strchr(offer, ':');

		debug_offer_done = TRUE;
		snprintf(id, sizeof(id), "%.*s", colon ? (int)(colon - offer) : (int)strlen(offer), offer);
		snprintf(title, sizeof(title), "%s", colon ? colon + 1 : "");
		browser_screen_workshop_missing(id, title);
		browser_screen_open_map_offer();
	}
}

/* (Halo 2 and 3 modes) this screen is never shown: their own front ends
are the player's, and a join it makes for them goes on unseen */
static boolean browser_screen_hidden(
	void)
{
	return halo2_mode_active();
}

void browser_screen_process(
	void)
{

	struct event_record event;

	/* (the list again a few times a second, not every frame: it is up to
	BROWSER_MAXIMUM_GAMES records to copy, filter and sort; what the player
	does that changes it fetches it at once) */
	if (!browser_screen.fetch_time || system_milliseconds() - browser_screen.fetch_time >= BROWSER_SCREEN_FETCH_MILLISECONDS)
		fetch_games();
	if (browser_screen.join_preview)
	{
		/* (debug.join_screen's preview: nothing joined to follow) */
	}
	else if (browser_screen.offer == _offer_asking && browser_screen.offer_workshop)
		follow_workshop_check();
	if (browser_screen.offer == _offer_downloading)
		follow_download();
	/* (a Workshop fetch with a reason the player can act on waits for their
	choice: the Guide's page, or back) */
	else if (browser_screen.offer == _offer_failed && browser_screen.rejoin_pending &&
		system_milliseconds() - browser_screen.offer_time > OFFER_FAILED_REJOIN_MILLISECONDS &&
		!(browser_screen.offer_workshop && workshop_why_kind(browser_screen.offer_workshop_why) != _workshop_why_other))
		offer_given_up(NULL);
	else if (browser_screen.playlist_offer != _playlist_none)
		playlist_offer_follow();
	else if (browser_screen.connecting && browser_screen.offer == _offer_none)
		wait_for_host();
	if (browser_screen.connect_open)
		browser_connect_get(&browser_screen.connect);
	password_keyboard_follow();
	if (browser_screen.password_open)
		password_type();
	/* (the lobby's preview of a game under way takes the buttons while it
	is up: lobby_screen.c) */
	if (lobby_screen_preview_active())
	{
		lobby_screen_process();
		if (!lobby_screen_preview_active())
			wait_for_host();
	}
	/* (Halo 2 mode: a join this screen makes is followed unseen, its
presses dropped - Halo 2's own screens are the player's) */
	if (browser_screen_hidden())
	{
		while (get_next_event(&event, NONE))
			;
		return;
	}
	while (browser_screen.active && !lobby_screen_preview_active() && get_next_event(&event, NONE))
	{
		/* (a d-pad direction held steps at the menus' pace, held_step; every
		other button acts once a press, as the menus' buttons do: a held
		trigger went through the sorts a frame at a time) */
		if (event.type == BROWSER_EVENT_BUTTON &&
			(event.data.button.value == 1 ||
				(event.data.button.index >= _gamepad_binary_button_dpad_up &&
					event.data.button.index <= _gamepad_binary_button_dpad_right)))
			press(event.data.button.index);
		else if (event.type == BROWSER_EVENT_LEFT_STICK && !browser_screen.connect_open &&
			browser_screen.offer == _offer_none && browser_screen.playlist_offer == _playlist_none &&
			!browser_screen.password_open)
		{
			if (event.data.stick.y == SHORT_MAX)
				held_step(-1);
			else if (event.data.stick.y == SHORT_MIN)
				held_step(1);
			else if (event.data.stick.x == SHORT_MIN)
				held_step(-ROWS_PER_PAGE);
			else if (event.data.stick.x == SHORT_MAX)
				held_step(ROWS_PER_PAGE);
		}
	}
	if (browser_screen.selected >= browser_screen.count)
		browser_screen.selected = (short)MAX(0, browser_screen.count - 1);
	/* (the panel goes with the screen) */
	if (!browser_screen.active)
		password_close();
	/* (the widgets behind take nothing while the browser is up) */
	event_manager_flush();
	follow_listings();
}

/* ---------- drawing: the Online Games screen (the overlay, ui_overlay.c) */

/* The screen is drawn as the Xbox's menus are: the title in the menus' title
face with its glow, the band under it over the menus' own background
(ui_widget.c leaves the screen behind undrawn), Xbox panels for the list and
the details, the menus' text faces, and the four prompts along the prompt
bar, the Xbox's buttons drawn by code (ui_overlay_button). */

/* the screen's colors (0xRRGGBBAA): the Xbox menus' blues */
enum
{
	COLOR_TITLE = 0x3D8BFFFF,
	COLOR_TITLE_GLOW = 0x3D8BFFFF,
	/* a row's text, and the selected row's */
	COLOR_ROW = 0x5AAEFFFF,
	COLOR_ROW_GLOW = 0x5AAEFFFF,
	COLOR_ROW_SELECTED = 0xFFFFFFFF,
	COLOR_SELECTION_FILL = 0x2A62C850,
	COLOR_SELECTION_EDGE = 0x6FB2FFFF,
	/* what can't be picked, greyed as the Xbox greys it; a closed game's
	players in a muted warm tint */
	COLOR_ROW_DIM = 0x56698AFF,
	COLOR_CLOSED = 0xB08A6EFF,
	COLOR_HEAD = 0x8FA6C8FF,
	COLOR_TEXT = 0xFFFFFFFF,
	COLOR_DIM = 0x8FA6C8FF,
	/* a neutral label's plain gray (HOST_LABEL_OPENCE_SERVER) */
	COLOR_NEUTRAL = 0x9AA0A8FF,
	/* a server's signed badge */
	COLOR_BADGE = 0xE8C766FF,
	COLOR_LABEL = 0x7FB8FFFF,
	COLOR_RULE = 0x2F6DD0A0,
	/* the roster's players of each team, the Xbox's softened red and blue */
	COLOR_RED_TEAM = 0xFF8A80FF,
	COLOR_BLUE_TEAM = 0x8CC4FFFF,
	COLOR_PROMPT = 0x4AA3FFFF,
	/* a prompt that does nothing for the selected game */
	COLOR_PROMPT_OFF = 0x4A5E80FF,
	COLOR_BUTTON_OFF = 0xFFFFFF55,
	/* what keeps the selected game from being joined yet, and a message */
	COLOR_WARN = 0xF0A070FF,
	/* the list under a dialog */
	COLOR_SHADE = 0x02081AA0,
	/* the header's halo over the menus' background */
	COLOR_HALO = 0x000814FF,
};

/* the screen's places, in the 640x480 layout */
enum
{
	/* the band under the title, and the prompt bar */
	BAND_Y = 70, BAR_Y = 409, BAR_BOTTOM = 445,
	/* the views' tabs over the list */
	TABS_Y = 76, TABS_HEIGHT = 18,
	LIST_X = 32, LIST_Y = 97, LIST_WIDTH = 576, LIST_HEAD = 21, LIST_ROW = 19, LIST_FOOT = 20,
	DETAIL_Y = 297, DETAIL_HEIGHT = 106,
	/* the roster's places in the details */
	ROSTER_COLUMNS = 2, ROSTER_ROWS = 7,
	COLUMN_TAG = 59, COLUMN_NAME = 76, COLUMN_MAP = 268, COLUMN_TYPE = 400, COLUMN_PLAYERS = 558, COLUMN_PING = 600,
	/* the details' lines: the first's top, and each next's */
	DETAIL_TEXT_X = 250, DETAIL_FIRST_LINE = 23, DETAIL_LINE_STEP = 14,
	/* the pictures' frames, each the shape of its picture (the map's
	140x116; the game type's 140x114, its left 132, whose middle is the
	figure's), in the middle of the details' height */
	PICTURE_HEIGHT = 80, PICTURE_Y = DETAIL_Y + (DETAIL_HEIGHT - PICTURE_HEIGHT) / 2,
	MAP_PICTURE_X = 42, MAP_PICTURE_WIDTH = 97,
	TYPE_PICTURE_X = MAP_PICTURE_X + MAP_PICTURE_WIDTH + 8, TYPE_PICTURE_WIDTH = 93,
	ROSTER_X = 471,
	/* the prompts' right end; the most My Profile's prompt takes with the
	profile's name in it */
	PROMPTS_RIGHT = 608,
	PROFILE_PROMPT_ROOM = 200,
};

/* the list's text sizes: a row's, the column heads' and the footer's */
#define ROW_SIZE 12.0f
#define HEAD_SIZE 8.0f
#define FOOT_SIZE 8.0f
#define DETAIL_SIZE 9.5f
/* the map's family tag (map_family_tag): its text's size */
#define BADGE_SIZE 6.0f
/* the prompt bar's buttons and words, and the smaller prompts' */
#define PROMPT_BUTTON UI_PROMPT_BUTTON_SIZE
#define PROMPT_TEXT 13.0f
#define SMALL_BUTTON 14.0f
#define SMALL_TEXT 9.5f

/* the map pictures (the menus' mp_map_grafix, in their order:
ui_widget_game_data_input_functions.c) and the game types' (game_type_grafix) */
static char const *const map_picture_order[] =
{
	"beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh", "chillout",
	"carousel", "boardingaction", "bloodgulch", "wizard", "putput", "longest",
};
static short const engine_picture[] = { 5, 0, 2, 3, 1, 4 };

static char const *const sort_names[NUMBER_OF_SORTS] = { "PLAYERS", "NAME", "MAP", "TYPE", "PING" };

static void utf8_name(
	unsigned short const *name,
	char *text,
	long size)
{
	utf8_text(name, BROWSER_NAME_LENGTH, text, size);
}

/* UTF-16 text, up to length characters, as UTF-8 */
static void utf8_text(
	unsigned short const *name,
	long length,
	char *text,
	long size)
{
	long used = 0, index;

	for (index = 0; index < length && name[index] && used < size - 4; index++)
	{
		unsigned int character = name[index];

		if (character < 0x80)
			text[used++] = (char)character;
		else if (character < 0x800)
		{
			text[used++] = (char)(0xC0 | (character >> 6));
			text[used++] = (char)(0x80 | (character & 0x3F));
		}
		else
		{
			text[used++] = (char)(0xE0 | (character >> 12));
			text[used++] = (char)(0x80 | ((character >> 6) & 0x3F));
			text[used++] = (char)(0x80 | (character & 0x3F));
		}
	}
	text[used] = 0;
}

static char const *type_name(
	struct browser_game const *game,
	char *text,
	long size)
{
	char const *engine;
	static char const *const difficulties[] = { "Easy", "Normal", "Heroic", "Legendary" };
	char file[BROWSER_MAP_LENGTH];

	/* (a campaign level is co-op, whatever variant its host had chosen last) */
	if (map_file(game->map, file, sizeof(file)) == _map_family_xbox && campaign_name(file))
	{
		if (game->difficulty >= 1 && game->difficulty <= NUMBEROF(difficulties))
			snprintf(text, (size_t)size, "Co-op (%s)", difficulties[game->difficulty - 1]);
		else
			snprintf(text, (size_t)size, "Co-op");
		return text;
	}
	/* (OpenCE's game types and Hardcore, by name) */
	engine = network_rules_kind_name(game->kind, game->engine, 1);
	if (engine)
	{
		snprintf(text, (size_t)size, "%s", engine);
		return text;
	}
	/* (Shadowrun mode's own game type: shadowrun_mode.c; a Shadowrun
	server's, outside the mode too) */
	if (game->engine == game_engine_shadowrun && (shadowrun_mode_active() || shadowrun_game(game)))
	{
		/* (its variant's name as its host lists it: Assault) */
		snprintf(text, (size_t)size, "%s", game->gametype[0] ? game->gametype : "Shadowrun");
		return text;
	}
	/* (as the game list names it: network_rules_engine_name) */
	network_rules_engine_name(game->engine, game->teams, text, (size_t)size);
	if (!text[0])
		snprintf(text, (size_t)size, "New game type");
	return text;
}

/* ---------- a listed game's host, as the list says it (docs/delta/list.md, Delta
List: a ChupathingyCE host's own word; nothing of an older or OpenCE host) */

/* its platform (delta.h's registry), short for the row's tag and in full
for the details */
#define PLATFORM_TAG(platform, key, tag, name, caps_name) tag,
#define PLATFORM_NAME(platform, key, tag, name, caps_name) name,
static char const *const platform_tags[] = { DELTA_PLATFORM_NAMES(PLATFORM_TAG) };
static char const *const platform_names[] = { DELTA_PLATFORM_NAMES(PLATFORM_NAME) };
#undef PLATFORM_TAG
#undef PLATFORM_NAME

/* the row's tag before the name: the host's platform, SRV for a dedicated
server; "" when the list does not say */
static char const *host_tag(
	struct browser_game const *game)
{
	if (game->hosting == BROWSER_HOSTING_DEDICATED || game->hosting == BROWSER_HOSTING_OFFICIAL)
		return "SRV";
	if (game->has_platform && game->host_platform < NUMBEROF(platform_tags))
		return platform_tags[game->host_platform];
	return "";
}

/* the details' Host line ("Linux, Delta", "Official server (Linux), Delta",
"Legacy (network 26)"); NULL when the list does not say */
static char const *host_text(
	struct browser_game const *game,
	char *text,
	long size)
{
	/* (a Delta host that does not say its platform: none named) */
	char const *platform = game->has_platform && game->host_platform > 0 &&
		game->host_platform < NUMBEROF(platform_names) ? platform_names[game->host_platform] : NULL;
	char const *protocol = game->protocol == BROWSER_PROTOCOL_DELTA ? "Delta" :
		game->protocol == BROWSER_PROTOCOL_OPENCE ? "Legacy" : NULL;
	char host[64], with_version[40];

	/* (its network version: an OpenCE host's always, a Delta host's when it
	is not this build's) */
	if (game->protocol == BROWSER_PROTOCOL_OPENCE && game->version)
	{
		snprintf(with_version, sizeof(with_version), "Legacy (network %d)", game->version);
		protocol = with_version;
	}
	else if (game->protocol == BROWSER_PROTOCOL_DELTA && game->version && game->version != delta_legacy_announce())
	{
		snprintf(with_version, sizeof(with_version), "Delta, network %d", game->version);
		protocol = with_version;
	}

	/* (a signed badge names the server; else the list's own word) */
	if (browser_badge_name(game->badge))
	{
		snprintf(host, sizeof(host), "%s%s%s%s", browser_badge_name(game->badge), platform ? " (" : "",
			platform ? platform : "", platform ? ")" : "");
	}
	else if (game->hosting == BROWSER_HOSTING_DEDICATED || game->hosting == BROWSER_HOSTING_OFFICIAL)
	{
		snprintf(host, sizeof(host), "%s%s%s%s", game->hosting == BROWSER_HOSTING_OFFICIAL ? "Official server" :
			"Dedicated", platform ? " (" : "", platform ? platform : "", platform ? ")" : "");
	}
	else
		snprintf(host, sizeof(host), "%s", platform ? platform : "");
	/* (a game heard on the brokers while the list is down: nothing said of its host) */
	if (!protocol && game->direct)
		protocol = "Found directly";
	if (!host[0] && !protocol)
		return NULL;
	snprintf(text, (size_t)size, "%s%s%s", host, host[0] && protocol ? ", " : "", protocol ? protocol : "");
	return text;
}

/* the game's machines by platform, as its Delta host counts them ("2 PC,
1 Xbox"; counts only); "" when the list does not say. Every platform of
delta.h's registry is named from it (the PCs together), so a new one is too;
then those whose machine didn't say, and those without Delta */
#define PLATFORM_KEY(platform, key, tag, name, caps_name) key,
static char const *const platform_keys[] = { DELTA_PLATFORM_NAMES(PLATFORM_KEY) };
#undef PLATFORM_KEY
static char const *machines_text(
	struct browser_game const *game,
	char *text,
	long size)
{
	long used = 0;
	int count = 0, kind;

	text[0] = 0;
	for (kind = 1; kind < NUMBER_OF_DELTA_PLATFORMS; kind++)
		if (!strncmp(platform_keys[kind], "pc_", 3))
			count += game->machines[kind];
	if (count)
		used += snprintf(text, (size_t)size, "%d PC", count);
	for (kind = 1; kind <= NUMBER_OF_DELTA_PLATFORMS && used < size - 24; kind++)
	{
		char const *name;

		if (kind < NUMBER_OF_DELTA_PLATFORMS && !strncmp(platform_keys[kind], "pc_", 3))
			continue;
		/* (the registry's, then unknown's, then those without Delta) */
		count = kind < NUMBER_OF_DELTA_PLATFORMS ? game->machines[kind] : game->machines[0];
		name = kind < NUMBER_OF_DELTA_PLATFORMS ? platform_names[kind] : "other";
		if (count)
			used += snprintf(text + used, (size_t)(size - used), "%s%d %s", used ? ", " : "", count, name);
	}
	count = game->machines[BROWSER_MACHINE_KINDS - 1];
	if (count && used < size - 24)
		used += snprintf(text + used, (size_t)(size - used), "%s%d legacy", used ? ", " : "", count);
	return text;
}

static void draw_bitmap_picture(struct bitmap_data *bitmap, short art_width, short art_height, short x0, short y0,
	short x1, short y1);

/* a game's picture from the game's own bitmaps, in a cut-out of the overlay:
FALSE (nothing drawn) when the menus' ui.map has none */
static boolean draw_picture(
	char const *tag,
	short frame,
	short art_width,
	short art_height,
	short x0,
	short y0,
	short x1,
	short y1)
{
	long bitmap_index = tag_loaded('bitm', tag);
	struct bitmap_data *bitmap = bitmap_index != NONE ? bitmap_group_get_bitmap_from_sequence(bitmap_index, 0, frame) : NULL;

	if (!bitmap)
		return FALSE;
	draw_bitmap_picture(bitmap, art_width, art_height, x0, y0, x1, y1);
	return TRUE;
}

/* a picture of the overlay's own (the site's: map_art.c) in a frame, its
shape kept and its middle the frame's */
static void draw_art_picture(
	unsigned char const *pixels,
	int width,
	int height,
	int serial,
	float x,
	float y,
	float frame_width,
	float frame_height)
{
	float scale = MIN(frame_width / (float)width, frame_height / (float)height);
	float drawn_width = (float)width * scale, drawn_height = (float)height * scale;

	ui_overlay_rect(x, y, frame_width, frame_height, 0, 0x0A1A33FF);
	ui_overlay_picture(serial, pixels, width, height, x + (frame_width - drawn_width) * 0.5f,
		y + (frame_height - drawn_height) * 0.5f, drawn_width, drawn_height, 0xFFFFFFFF);
}

/* a card in a picture's frame, when there is no picture: the name in white
over a field of the color (0xRRGGBB), in one line or two, and under it the
subtitle (or none) in the color */
static void draw_card(
	char const *title,
	char const *subtitle,
	unsigned long rgb,
	float x,
	float y,
	float width,
	float height)
{
	unsigned int color = (unsigned int)(rgb << 8);
	float room = width - 10.0f;
	float size = 12.0f, sub_size = 7.5f, line_step, top;
	char lines[2][64];
	short line_count = 1, index;

	ui_overlay_rect(x, y, width, height, 0, 0x0A1A33FF);
	ui_overlay_gradient(x, y, width, height, 0, color | 0x78, color | 0x1C);
	snprintf(lines[0], sizeof(lines[0]), "%s", title);
	lines[1][0] = 0;
	/* (too wide: in two lines, broken at the space nearest its middle) */
	if (ui_overlay_text_width(UI_FONT_MENU, size, title) > room && strchr(title, ' '))
	{
		long length = (long)strlen(title), best = NONE, at;

		for (at = 0; at < length; at++)
		{
			if (title[at] == ' ' && (best == NONE || labs(at - length / 2) < labs(best - length / 2)))
				best = at;
		}
		snprintf(lines[0], sizeof(lines[0]), "%.*s", (int)best, title);
		snprintf(lines[1], sizeof(lines[1]), "%s", title + best + 1);
		line_count = 2;
	}
	for (index = 0; index < line_count; index++)
	{
		while (size > 7.0f && ui_overlay_text_width(UI_FONT_MENU, size, lines[index]) > room)
			size -= 0.5f;
	}
	line_step = size * 1.15f;
	top = y + (height - (line_step * line_count + (subtitle ? sub_size + 5.0f : 0.0f))) * 0.5f;
	for (index = 0; index < line_count; index++)
	{
		ui_overlay_text_glow(UI_FONT_MENU, size, x + width * 0.5f, top + index * line_step, UI_ALIGN_CENTER, 0xFFFFFFFF,
			color | 0x90, lines[index]);
	}
	if (subtitle)
	{
		ui_overlay_text(UI_FONT_MENU_SMALL, sub_size, x + width * 0.5f, top + line_count * line_step + 5.0f,
			UI_ALIGN_CENTER, color | 0xFF, subtitle);
	}
}

/* whether a screen drawn after this one covers it: the Guide, the profile, the
controls, moderation or an invite. A cut-out is the whole overlay's, not
this screen's, so the game's pictures under it would show through them */
static boolean browser_screen_covered(
	void)
{
#ifdef HALO_GUIDE
	if (guide_active())
		return TRUE;
#endif
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	if (profile_screen_active())
		return TRUE;
#endif
#ifndef HALO_CONSOLE_NO_CONTROLS
	if (controls_screen_active())
		return TRUE;
#endif
	return moderation_screen_active() || invite_prompt_active();
}

/* a picture (or none: the box alone), in a cut-out of the overlay; nothing
while another screen covers this one (browser_screen_covered) */
static void draw_bitmap_picture(
	struct bitmap_data *bitmap,
	short art_width,
	short art_height,
	short x0,
	short y0,
	short x1,
	short y1)
{
	rectangle2d bounds;

	if (browser_screen_covered())
		return;
	ui_overlay_cutout(x0, y0, (float)(x1 - x0), (float)(y1 - y0));
	bounds.x0 = x0;
	bounds.y0 = y0;
	bounds.x1 = x1;
	bounds.y1 = y1;
	draw_quad(&bounds, 0xFF0A1A33);
	if (bitmap)
	{
		/* (the picture fills the bitmap's top left; the rest is margin. The
		box is the picture's shape, so that it is drawn whole, its middle in
		the box's: draw_bitmap_in_rect takes a part's size, not its place) */
		rectangle2d art;
		float box_shape = (float)(x1 - x0) / (float)MAX(1, y1 - y0);
		short shown_width = (short)MIN(art_width, bitmap->width), shown_height = (short)MIN(art_height, bitmap->height);

		art.x0 = 0;
		art.y0 = 0;
		art.x1 = shown_width;
		art.y1 = shown_height;
		/* (a box of another shape than the picture's, the game lobby's wide
		card: the picture's middle cropped to the box's shape, not stretched;
		the part's place is draw_bitmap_texel_x and _y, its size the art rect) */
		if (box_shape > (float)shown_width / (float)shown_height + 0.05f)
		{
			short height = (short)((float)shown_width / box_shape);

			draw_bitmap_texel_y = (short)((shown_height - height) / 2);
			art.y1 = height;
		}
		else if (box_shape < (float)shown_width / (float)shown_height - 0.05f)
		{
			short width = (short)((float)shown_height * box_shape);

			draw_bitmap_texel_x = (short)((shown_width - width) / 2);
			art.x1 = width;
		}
		draw_bitmap_in_rect(bitmap, &bounds, &art, NULL, 0xFFFFFFFF, NULL, FALSE);
		draw_bitmap_texel_x = 0;
		draw_bitmap_texel_y = 0;
	}
}

/* the game's button for each of the overlay's glyphs (UI_BUTTON_A...) */
static short const glyph_buttons[NUMBER_OF_UI_BUTTONS] =
{
	_gamepad_analog_button_a, _gamepad_analog_button_b, _gamepad_analog_button_x, _gamepad_analog_button_y,
	_gamepad_binary_button_start, _gamepad_analog_button_left_trigger, _gamepad_analog_button_right_trigger,
	_gamepad_analog_button_white, _gamepad_analog_button_black, _gamepad_binary_button_dpad_left,
	_gamepad_binary_button_dpad_right, _gamepad_binary_button_back,
};

/* a place the pointer presses a button (a glyph's: UI_BUTTON_A...), for
the next frame (browser_screen_pointer) */
static void add_target(
	float x0,
	float y0,
	float x1,
	float y1,
	int button)
{
	if (browser_screen.target_count < MAXIMUM_TARGETS)
	{
		browser_screen.targets[browser_screen.target_count].x0 = x0;
		browser_screen.targets[browser_screen.target_count].y0 = y0;
		browser_screen.targets[browser_screen.target_count].x1 = x1;
		browser_screen.targets[browser_screen.target_count].y1 = y1;
		browser_screen.targets[browser_screen.target_count].button = glyph_buttons[button];
		browser_screen.targets[browser_screen.target_count].sort = NONE;
		browser_screen.targets[browser_screen.target_count].view = NONE;
		browser_screen.target_count++;
	}
}

/* a column's head, which puts the list in its order */
static void add_sort_target(
	float x0,
	float y0,
	float x1,
	float y1,
	short sort)
{
	if (browser_screen.target_count < MAXIMUM_TARGETS)
	{
		browser_screen.targets[browser_screen.target_count].x0 = x0;
		browser_screen.targets[browser_screen.target_count].y0 = y0;
		browser_screen.targets[browser_screen.target_count].x1 = x1;
		browser_screen.targets[browser_screen.target_count].y1 = y1;
		browser_screen.targets[browser_screen.target_count].button = NONE;
		browser_screen.targets[browser_screen.target_count].sort = sort;
		browser_screen.targets[browser_screen.target_count].view = NONE;
		browser_screen.target_count++;
	}
}

/* ---------- drawing: the prompts */

static float prompt_width_sized(
	int button,
	char const *words,
	float button_size,
	float text_size)
{
	return ui_overlay_button_width(button, button_size) + 3.0f + ui_overlay_text_width(UI_FONT_MENU, text_size, words);
}

/* a button's prompt (its glyph, then =WORD in the menus' face), x its left
and y its glyph's top; pressed by the pointer from top to bottom and a
little to either side. Its right end */
static float prompt_sized(
	int button,
	char const *words,
	float x,
	float y,
	float button_size,
	float text_size,
	boolean on,
	float top,
	float bottom)
{
	float left = x;

	x += ui_overlay_button(button, button_size, x, y, on ? 0xFFFFFFFF : COLOR_BUTTON_OFF) + 3.0f;
	x += ui_overlay_text_glow(UI_FONT_MENU, text_size, x, y + (button_size - text_size) * 0.5f + 0.5f, UI_ALIGN_LEFT,
		on ? COLOR_PROMPT : COLOR_PROMPT_OFF, on ? 0x3D8BFF80 : 0x00000000, words);
	add_target(left - 6.0f, top, x + 6.0f, bottom, button);
	return x;
}

/* a row of prompts (count of them) from x, PROMPT_GAP apart: their right
end. on: which do something now (NULL: all) */
#define PROMPT_GAP 14.0f

static float prompts_width(
	short count,
	int const *buttons,
	char const *const *words,
	float button_size,
	float text_size)
{
	float width = 0.0f;
	short index;

	for (index = 0; index < count; index++)
		width += prompt_width_sized(buttons[index], words[index], button_size, text_size) + (index ? PROMPT_GAP : 0.0f);
	return width;
}

static float prompts(
	short count,
	int const *buttons,
	char const *const *words,
	boolean const *on,
	float x,
	float y,
	float button_size,
	float text_size,
	float top,
	float bottom)
{
	short index;

	for (index = 0; index < count; index++)
	{
		x = prompt_sized(buttons[index], words[index], x, y, button_size, text_size, on ? on[index] : TRUE, top,
			bottom) + PROMPT_GAP;
	}
	return x - PROMPT_GAP;
}

/* a line of text with a button's glyph in it, centred on x */
static void text_with_button(
	int font,
	float size,
	float x,
	float y,
	unsigned int color,
	char const *before,
	int button,
	char const *after)
{
	float glyph = size * 1.45f;
	float width = ui_overlay_text_width(font, size, before) + 4 + ui_overlay_button_width(button, glyph) + 4 +
		ui_overlay_text_width(font, size, after);

	x -= width / 2;
	x += ui_overlay_text(font, size, x, y, UI_ALIGN_LEFT, color, before) + 4;
	x += ui_overlay_button(button, glyph, x, y - (glyph - size) * 0.5f, 0xFFFFFFFF) + 4;
	ui_overlay_text(font, size, x, y, UI_ALIGN_LEFT, color, after);
}

/* ---------- drawing: the list's pieces */

/* (an MCC map's badge, MCC: not a family of its own on the wire) */
#define BADGE_FAMILY_MCC (-2)

/* the Workshop item of an MCC map (mcc_maps\<item id>\<map>): 1 and its id */
static boolean mcc_map_item(
	char const *map,
	char *id,
	long size)
{
	long length = 0;

	if (!map || strncmp(map, "mcc_maps\\", 9))
		return FALSE;
	for (map += 9; map[length] >= '0' && map[length] <= '9' && length < size - 1; length++)
		id[length] = map[length];
	id[length] = 0;
	return length > 0 && map[length] == '\\';
}

/* a game's map's badge family: the map's (map_family), or BADGE_FAMILY_MCC for an MCC map */
static short badge_family(
	char const *map)
{
	if (map && !strncmp(map, "mcc_maps\\", 9))
		return BADGE_FAMILY_MCC;
	return map_family(map);
}

/* a game's map's tag (XBX, HCE, HMD, GBX: map_family_tag; a pack's map its
pack's, CE+: ui_map_list_map_tag; MCC), by the map's name (NULL: the family's) */
static char const *family_badge_tag(
	short family,
	char const *map)
{
	static char tag[16];
	char title[64];

	if (family == BADGE_FAMILY_MCC)
		return MAP_FAMILY_TAG_MCC;
	if (!map || family != _map_family_pack)
		return map_family_tag(family);
	ui_map_list_map_tag(map, tag, sizeof(tag), title, sizeof(title));
	return tag;
}

/* a map's family tag, size its text's height: its width */
static float family_badge_width(
	short family,
	char const *map,
	float size)
{
	return ui_overlay_text_width(UI_FONT_MENU, size, family_badge_tag(family, map)) + size * 1.1f;
}

/* the tag at x (its left), centred on text whose top is text_y and height
text_size: a thin pill in the family's color */
static void draw_family_badge(
	short family,
	char const *map,
	float size,
	float x,
	float text_y,
	float text_size,
	boolean dim)
{
	unsigned int color = (unsigned int)(map_family_color(family) << 8);
	float height = size * 1.7f;
	float y = text_y + text_size * 0.5f - height * 0.5f;
	float width = family_badge_width(family, map, size);

	ui_overlay_rect(x, y, width, height, height * 0.3f, color | (dim ? 0x0C : 0x1C));
	ui_overlay_outline(x, y, width, height, height * 0.3f, 0.75f, color | (dim ? 0x50 : 0xA8));
	ui_overlay_text(UI_FONT_MENU, size, x + width * 0.5f, y + (height - size) * 0.5f + 0.2f, UI_ALIGN_CENTER,
		color | (dim ? 0x80 : 0xFF), family_badge_tag(family, map));
}

/* a padlock, size high, at x (its left), y (its top): a game with a
password */
static float draw_lock(
	float x,
	float y,
	float size,
	unsigned int color)
{
	float width = size * 0.72f;

	ui_overlay_outline(x + width * 0.2f, y, width * 0.6f, size * 0.7f, width * 0.3f, size * 0.13f, color);
	ui_overlay_rect(x, y + size * 0.42f, width, size * 0.58f, size * 0.1f, color);
	return width;
}

/* the active order's mark beside its column's head: a small arrow down */
static void draw_sort_mark(
	float x,
	float y,
	unsigned int color)
{
	ui_overlay_rect(x, y, 5.0f, 1.0f, 0, color);
	ui_overlay_rect(x + 1.0f, y + 1.0f, 3.0f, 1.0f, 0, color);
	ui_overlay_rect(x + 2.0f, y + 2.0f, 1.0f, 1.0f, 0, color);
}

/* a column's head: white with the mark when the list is in its order; the
pointer puts the list in it (sort NONE: not now, under a dialog) */
static void column_head(
	float x,
	int align,
	char const *text,
	boolean active,
	short sort)
{
	float y = LIST_Y + 7.0f;
	float width = ui_overlay_text(UI_FONT_MENU_SMALL, HEAD_SIZE, x, y, align, active ? 0xFFFFFFFF : COLOR_HEAD, text);

	if (active)
	{
		draw_sort_mark(align == UI_ALIGN_RIGHT ? x + 3.0f : x + width + 3.0f, y + HEAD_SIZE * 0.4f, 0xFFFFFFFF);
	}
	if (sort != NONE)
	{
		/* (the mark's room on both sides, and the head's whole height) */
		float left = align == UI_ALIGN_RIGHT ? x - width : x;

		add_sort_target(left - 4.0f, LIST_Y, left + width + 12.0f, LIST_Y + LIST_HEAD, sort);
	}
}

/* ---------- drawing: the dialogs */

enum
{
	CONNECT_X = 100, CONNECT_Y = 84, CONNECT_WIDTH = 440, CONNECT_HEIGHT = 312,
	CONNECT_QR_X = 382, CONNECT_QR_Y = 150, CONNECT_QR_WIDTH = 138,
	COLOR_CONNECTED = 0x8CE68AFF,
	COLOR_QR_DARK = 0x081020FF,
};

/* a dialog's frame: a lit Xbox panel, its title in the menus' title face
(over the list, shaded: ui_overlay_layer) */
static void dialog_frame(
	float x,
	float y,
	float width,
	float height,
	char const *title)
{
	char capitals[64];
	long index;

	ui_overlay_panel(x, y, width, height, TRUE);
	if (!title)
		return;
	/* (in capitals, as the menus' titles) */
	for (index = 0; title[index] && index < NUMBEROF(capitals) - 1; index++)
		capitals[index] = title[index] >= 'a' && title[index] <= 'z' ? (char)(title[index] - 32) : title[index];
	capitals[index] = 0;
	ui_overlay_text_glow(UI_FONT_TITLE, 11.0f, x + 22, y + 22, UI_ALIGN_LEFT, COLOR_TITLE, COLOR_TITLE_GLOW, capitals);
}

/* the dialog's buttons (count of them), centred along its foot, B before A
as the Xbox's dialogs have them */
static void dialog_prompts(
	short count,
	int const *buttons,
	char const *const *words)
{
	float y = CONNECT_Y + CONNECT_HEIGHT - 34;
	float width = prompts_width(count, buttons, words, PROMPT_BUTTON - 2, PROMPT_TEXT - 1);

	prompts(count, buttons, words, NULL, 320 - width / 2, y, PROMPT_BUTTON - 2, PROMPT_TEXT - 1,
		CONNECT_Y + CONNECT_HEIGHT - 44, CONNECT_Y + CONNECT_HEIGHT);
}

static void dialog_prompt(
	int button,
	char const *words)
{
	dialog_prompts(1, &button, &words);
}

/* the page with the code as a QR code: dark modules on a light square with
its quiet zone, each row's dark runs one rectangle (overlapping a little,
so that no seam shows between them) */
static void draw_qr(
	struct browser_connect const *connect)
{
	short size = (short)connect->qr_size;
	float module = (float)CONNECT_QR_WIDTH / (size + 8);
	short x, y, run;

	ui_overlay_rect(CONNECT_QR_X, CONNECT_QR_Y, CONNECT_QR_WIDTH, CONNECT_QR_WIDTH, 4, 0xFFFFFFFF);
	for (y = 0; y < size; y++)
	{
		for (x = 0; x < size; x = (short)(x + run))
		{
			for (run = 0; x + run < size && connect->qr[y * size + x + run] == connect->qr[y * size + x]; run++)
				;
			if (connect->qr[y * size + x])
			{
				ui_overlay_rect(CONNECT_QR_X + (x + 4) * module, CONNECT_QR_Y + (y + 4) * module,
					run * module + 0.3f, module + 0.3f, 0, COLOR_QR_DARK);
			}
		}
	}
	ui_overlay_text(UI_FONT_MENU_SMALL, 9.0f, CONNECT_QR_X + CONNECT_QR_WIDTH / 2, CONNECT_QR_Y + CONNECT_QR_WIDTH + 6,
		UI_ALIGN_CENTER, COLOR_DIM, "or scan this code");
}

static void draw_link_profile(
	void)
{
	struct browser_connect const *connect = &browser_screen.connect;
	char text[192];
	float center = CONNECT_X + CONNECT_WIDTH / 2;

	dialog_frame(CONNECT_X, CONNECT_Y, CONNECT_WIDTH, CONNECT_HEIGHT, "LINK PROFILE");

	switch (connect->state)
	{
	case BROWSER_CONNECT_WAITING:
	{
		float left = CONNECT_X + 22;
		float y = CONNECT_Y + 60;

		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, left, y, UI_ALIGN_LEFT, COLOR_DIM, "On your phone or computer, go to");
		ui_overlay_text_glow(UI_FONT_MENU, 13.0f, left, y + 16, UI_ALIGN_LEFT, COLOR_LABEL, 0x3D8BFF60, connect->page);
		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, left, y + 38, UI_ALIGN_LEFT, COLOR_DIM, "and enter:");
		ui_overlay_panel(left, y + 56, 238, 62, FALSE);
		ui_overlay_text_glow(UI_FONT_MENU, 34.0f, left + 119, y + 69, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFFFF,
			connect->code);
		snprintf(text, sizeof(text), "Good for %d:%02d", connect->seconds / 60, connect->seconds % 60);
		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, left, y + 130, UI_ALIGN_LEFT, COLOR_DIM, text);
		ui_overlay_text(UI_FONT_MENU, 10.0f, left, y + 150, UI_ALIGN_LEFT, COLOR_TEXT, "Waiting\xE2\x80\xA6");
		if (connect->qr_size)
			draw_qr(connect);
		dialog_prompt(UI_BUTTON_B, "=CLOSE");
		break;
	}
	case BROWSER_CONNECT_CONFIRM:
		/* (the profile the code was typed for: the player says whether it
		is theirs) */
		if (connect->previous[0])
			snprintf(text, sizeof(text), "Move this game from %s to %s?", connect->previous, connect->handle);
		else
			snprintf(text, sizeof(text), "Connect this game to %s?", connect->handle);
		ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 96, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90, text);
		snprintf(text, sizeof(text), "Not %s? Cancel.", connect->handle);
		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 130, UI_ALIGN_CENTER, COLOR_DIM, text);
		if (connect->answered)
		{
			ui_overlay_text(UI_FONT_MENU, 11.0f, center, CONNECT_Y + 196, UI_ALIGN_CENTER, COLOR_TEXT,
				"Sending your answer\xE2\x80\xA6");
		}
		else
		{
			static int const buttons[] = { UI_BUTTON_B, UI_BUTTON_A };
			static char const *const words[] = { "=CANCEL", "=CONNECT" };

			snprintf(text, sizeof(text), "%d:%02d to answer", connect->seconds / 60, connect->seconds % 60);
			ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 196, UI_ALIGN_CENTER, COLOR_LABEL, text);
			dialog_prompts(NUMBEROF(buttons), buttons, words);
		}
		break;
	case BROWSER_CONNECT_CONNECTED:
		snprintf(text, sizeof(text), "Connected as %s", connect->handle);
		ui_overlay_text_glow(UI_FONT_MENU, 17.0f, center, CONNECT_Y + 106, UI_ALIGN_CENTER, COLOR_CONNECTED, 0x6BE38A80,
			text);
		dialog_prompt(UI_BUTTON_B, "=DONE");
		break;
	case BROWSER_CONNECT_EXPIRED:
	case BROWSER_CONNECT_DECLINED:
	case BROWSER_CONNECT_FAILED:
	{
		static int const buttons[] = { UI_BUTTON_B, UI_BUTTON_RIGHT_SHOULDER };
		static char const *const words[] = { "=CLOSE", "=NEW CODE" };

		if (connect->state == BROWSER_CONNECT_EXPIRED)
			text_with_button(UI_FONT_MENU, 12.0f, center, CONNECT_Y + 116, COLOR_TEXT, "Code expired. Press",
				UI_BUTTON_RIGHT_SHOULDER, "for a new code.");
		else if (connect->state == BROWSER_CONNECT_DECLINED)
			text_with_button(UI_FONT_MENU, 12.0f, center, CONNECT_Y + 116, COLOR_TEXT, "Cancelled. Press",
				UI_BUTTON_RIGHT_SHOULDER, "for a new code.");
		else
		{
			ui_overlay_text(UI_FONT_MENU, 11.0f, center, CONNECT_Y + 100, UI_ALIGN_CENTER, COLOR_WARN, connect->message);
			text_with_button(UI_FONT_MENU, 12.0f, center, CONNECT_Y + 128, COLOR_TEXT, "Press", UI_BUTTON_RIGHT_SHOULDER,
				"to try again.");
		}
		dialog_prompts(NUMBEROF(buttons), buttons, words);
		break;
	}
	default:
		ui_overlay_text(UI_FONT_MENU, 11.0f, center, CONNECT_Y + 116, UI_ALIGN_CENTER, COLOR_TEXT,
			"Getting a code\xE2\x80\xA6");
		dialog_prompt(UI_BUTTON_B, "=CLOSE");
		break;
	}
}

#ifdef HALO_CONSOLE_CACHE_SCREEN
/* (steamlink_cache_screen.c: the first start's ring, behind a map's download) */
void console_ring_picture(float fraction);
#endif

/* (UTF-8) the start of the character at or before text[length]: a cut there
never splits a character */
static long utf8_boundary(
	char const *text,
	long length)
{
	while (length > 0 && ((unsigned char)text[length] & 0xC0) == 0x80)
		length--;
	return length;
}

/* (UTF-8) text with a last character that was cut short (a title cut to its
buffer elsewhere) dropped */
static void utf8_whole(
	char *text)
{
	long length = (long)strlen(text), start, need;
	unsigned char lead;

	if (!length)
		return;
	start = utf8_boundary(text, length - 1);
	lead = (unsigned char)text[start];
	need = lead < 0x80 ? 1 : lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 0;
	if (length - start != need)
		text[start] = 0;
}

/* text in the offer's big glowing lines, centered at x from y down, split at
spaces into lines that fit width (at most lines of them, the last ending in
an ellipsis when the rest doesn't fit); the next line's y */
static float draw_fitted_lines(
	char const *text,
	float x,
	float y,
	float width,
	int lines)
{
	char line[192];
	char const *cursor = text;
	int count;

	for (count = 0; count < lines && *cursor; count++)
	{
		long length = 0, fits = 0;
		long rest = (long)strlen(cursor);

		/* (the longest run of whole words that fits: a word too long for a
		line alone is cut where it stops fitting) */
		while (length < rest && length < (long)sizeof(line) - 4)
		{
			long next = length;

			while (next < rest && cursor[next] == ' ')
				next++;
			while (next < rest && cursor[next] != ' ')
				next++;
			if (next >= (long)sizeof(line) - 8)
				break;
			snprintf(line, sizeof(line), "%.*s", (int)next, cursor);
			if (ui_overlay_text_width(UI_FONT_MENU, 15.0f, line) > width)
				break;
			length = next;
			fits = 1;
		}
		if (!fits)
		{
			/* (whole characters: at least one, so the text moves on) */
			length = 1;
			while (length < rest && ((unsigned char)cursor[length] & 0xC0) == 0x80)
				length++;
			while (length < rest && length < (long)sizeof(line) - 8)
			{
				long next = length + 1;

				while (next < rest && ((unsigned char)cursor[next] & 0xC0) == 0x80)
					next++;
				snprintf(line, sizeof(line), "%.*s", (int)next, cursor);
				if (ui_overlay_text_width(UI_FONT_MENU, 15.0f, line) > width)
					break;
				length = next;
			}
		}
		snprintf(line, sizeof(line), "%.*s", (int)length, cursor);
		cursor += length;
		while (*cursor == ' ')
			cursor++;
		/* (the last line, with more to come: as much as fits beside "...") */
		if (count == lines - 1 && *cursor)
		{
			char shown[sizeof(line) + 4];

			for (;;)
			{
				snprintf(shown, sizeof(shown), "%s\xE2\x80\xA6", line);
				if (!length || ui_overlay_text_width(UI_FONT_MENU, 15.0f, shown) <= width)
					break;
				length = utf8_boundary(line, length - 1);
				line[length] = 0;
				while (length && line[length - 1] == ' ')
					line[--length] = 0;
			}
			snprintf(line, sizeof(line), "%s", shown);
		}
		ui_overlay_text_glow(UI_FONT_MENU, 15.0f, x, y, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90, line);
		y += 20;
	}
	return y;
}

/* (the tick of the map offers and the playlist offer, whose answer is MAP
DOWNLOADS's for both: config_map_downloads_choose) */
#define DONT_ASK_MAPS "DON'T ASK AGAIN FOR MAPS"

/* the offer's "Don't ask again" (label) at y, ticked or not (Y, or a click on it) */
static void draw_dont_ask(
	float y,
	char const *label)
{
	float center = CONNECT_X + CONNECT_WIDTH / 2;
	float glyph = 15.0f, box = 10.0f;
	float width, x;

	width = ui_overlay_button_width(UI_BUTTON_Y, glyph) + 6 + box + 6 +
		ui_overlay_text_width(UI_FONT_MENU, 11.0f, label);
	x = center - width / 2;
	x += ui_overlay_button(UI_BUTTON_Y, glyph, x, y, 0xFFFFFFFF) + 6;
	ui_overlay_outline(x, y + (glyph - box) / 2, box, box, 2, 1.0f, COLOR_PROMPT);
	if (browser_screen.offer_dont_ask)
		ui_overlay_rect(x + 2.5f, y + (glyph - box) / 2 + 2.5f, box - 5, box - 5, 1, COLOR_PROMPT);
	ui_overlay_text_glow(UI_FONT_MENU, 11.0f, x + box + 6, y + (glyph - 11.0f) / 2 + 0.5f, UI_ALIGN_LEFT,
		COLOR_PROMPT, 0x3D8BFF60, label);
	add_target(center - width / 2 - 6, y - 6, center + width / 2 + 6, y + glyph + 6, UI_BUTTON_Y);
}

/* a download's words, as it goes (the map offer's and the join screen's):
its title ("Downloading bloodgulch.map"), the detail under it ("12.3 of
29.0 MB", "Checking..."), and how much of it is done (0 to 1) */
static void download_words(
	char *title,
	size_t title_size,
	char *detail,
	size_t detail_size,
	float *done)
{
	struct map_download_progress const *progress = &browser_screen.offer_progress;
	char text[192];

	*done = 0.0f;
	if (browser_screen.offer_workshop)
		snprintf(text, sizeof(text), "Getting %s", browser_screen.offer_display);
	else if (progress->source == MAP_DOWNLOAD_SOURCE_CHUPATHINGY)
		snprintf(text, sizeof(text), "Downloading %s.map from " MAP_REPO_TITLE, browser_screen.offer_display);
	else if (progress->source == MAP_DOWNLOAD_SOURCE_HOST)
		snprintf(text, sizeof(text), "Downloading %s.map from the host", browser_screen.offer_display);
	else
		snprintf(text, sizeof(text), "Downloading %s.map", browser_screen.offer_display);
	snprintf(title, title_size, "%s", text);
	switch (progress->phase)
	{
	case MAP_DOWNLOAD_RECEIVING:
		if (progress->total)
		{
			snprintf(text, sizeof(text), "%.1f of %.1f MB", progress->received / 1048576.0,
				progress->total / 1048576.0);
			*done = (float)progress->received / (float)progress->total;
		}
		else
			snprintf(text, sizeof(text), "%.1f MB", progress->received / 1048576.0);
		break;
	case MAP_DOWNLOAD_UNPACKING:
		snprintf(text, sizeof(text), "Unpacking\xE2\x80\xA6 %.1f MB", progress->received / 1048576.0);
		*done = 1.0f;
		break;
	case MAP_DOWNLOAD_CHECKING:
		snprintf(text, sizeof(text), "Checking\xE2\x80\xA6");
		*done = 1.0f;
		break;
	default:
		if (browser_screen.offer_workshop)
		{
			snprintf(text, sizeof(text), "Asking Steam\xE2\x80\xA6");
			break;
		}
		snprintf(text, sizeof(text), progress->source == MAP_DOWNLOAD_SOURCE_CHUPATHINGY ?
			"Connecting to " MAP_REPO_TITLE "\xE2\x80\xA6" : progress->source == MAP_DOWNLOAD_SOURCE_HOST ?
			"Joining the host's game\xE2\x80\xA6" : "Connecting to the map repository\xE2\x80\xA6");
		break;
	}
	snprintf(detail, detail_size, "%s", text);
}

static void draw_map_offer(
	void)
{
	struct map_download_progress const *progress = &browser_screen.offer_progress;
	float center = CONNECT_X + CONNECT_WIDTH / 2;
	char text[192];

#ifdef HALO_CONSOLE_CACHE_SCREEN
	if (browser_screen.offer == _offer_downloading)
	{
		console_ring_picture(progress->total ? (float)progress->received / (float)progress->total : 0.0f);
	}
#endif

	dialog_frame(CONNECT_X, CONNECT_Y, CONNECT_WIDTH, CONNECT_HEIGHT,
		browser_screen.offer == _offer_stock ? MAP_ARCHIVE_STOCK_TITLE : "MISSING MAP");
	/* (a Workshop item is no Custom Edition map: no badge) */
	if (!browser_screen.offer_workshop)
	{
		draw_family_badge(_map_family_custom_edition, NULL, BADGE_SIZE + 1.5f,
			CONNECT_X + CONNECT_WIDTH - 22 - family_badge_width(_map_family_custom_edition, NULL, BADGE_SIZE + 1.5f),
			CONNECT_Y + 20, 12.0f, FALSE);
	}

	switch (browser_screen.offer)
	{
	case _offer_asking:
	{
		static int const buttons[] = { UI_BUTTON_B, UI_BUTTON_A };
		static char const *const words[] = { "=NO", "=YES" };
		float y = CONNECT_Y + 196;

		snprintf(text, sizeof(text), "%s plays a map you don't have.", browser_screen.connecting_name);
		/* (the game being joined, or "the game": a sentence's start) */
		if (text[0] >= 'a' && text[0] <= 'z')
			text[0] = (char)(text[0] - 32);
		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 62, UI_ALIGN_CENTER, COLOR_DIM, text);
		/* (an MCC Workshop item: through the player's own Steam) */
		if (browser_screen.offer_workshop)
		{
			/* (Steam's own title and size, once Steam has answered) */
			if (browser_screen.offer_workshop_check != WORKSHOP_CHECK_OK)
			{
				ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 86, UI_ALIGN_CENTER, 0xFFFFFFFF,
					0x3D8BFF90, "Asking Steam about the map\xE2\x80\xA6");
				dialog_prompt(UI_BUTTON_B, "=CANCEL");
				break;
			}
			/* (a long Steam title wraps, two lines at most, rather than being cut) */
			snprintf(text, sizeof(text), "Get %s", browser_screen.offer_display);
			{
				float next = draw_fitted_lines(text, center, CONNECT_Y + 86, CONNECT_WIDTH - 40, 2);

				if (browser_screen.offer_workshop_size > 0)
					snprintf(text, sizeof(text), "from the Steam Workshop (%.1f MB)?",
						(double)browser_screen.offer_workshop_size / 1048576.0);
				else
					snprintf(text, sizeof(text), "from the Steam Workshop?");
				ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, next, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90,
					text);
			}
			/* (YES, ALWAYS and NO: WORKSHOP_JOIN_ALWAYS_BUTTON; else the tick box) */
			if (WORKSHOP_JOIN_ALWAYS_BUTTON)
			{
				static int const workshop_buttons[] = { UI_BUTTON_B, UI_BUTTON_Y, UI_BUTTON_A };
				static char const *const workshop_words[] = { "=NO", "=ALWAYS", "=YES" };

				dialog_prompts(NUMBEROF(workshop_buttons), workshop_buttons, workshop_words);
				break;
			}
			draw_dont_ask(y, "DON'T ASK AGAIN");
			dialog_prompts(NUMBEROF(buttons), buttons, words);
			break;
		}
		/* (where it comes from: the community repositories first, then
		Chupathingy maps when its index has it) */
		snprintf(text, sizeof(text), browser_screen.offer_ours ? "Download %s.map from" : "Download %s.map from the",
			browser_screen.offer_display);
		ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 86, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90, text);
		ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 106, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90,
			browser_screen.offer_ours ? "HaloNet or " MAP_REPO_TITLE "?" : "community map repository?");
		draw_dont_ask(y, DONT_ASK_MAPS);
		dialog_prompts(NUMBEROF(buttons), buttons, words);
		break;
	}
#ifdef HALO_HOST_MAP_DOWNLOADS
	case _offer_asking_host:
	{
		static int const buttons[] = { UI_BUTTON_B, UI_BUTTON_A };
		static char const *const words[] = { "=NO", "=YES" };
		static char const *const first_words[] = { "=DON'T ALLOW", "=ALLOW" };

		/* (the disclaimer: where the file comes from, and that we don't check
		it as we do our site's maps) */
		snprintf(text, sizeof(text), "The map sites don't have %s.map.", browser_screen.offer_display);
		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 62, UI_ALIGN_CENTER, COLOR_DIM, text);
		/* (the first time, the setting never chosen: whether maps may come
		from hosts at all, the answer kept, MAP_HOST_FIRST_*) */
		if (browser_screen.offer_host_first)
		{
			ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 92, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90,
				MAP_HOST_FIRST_QUESTION);
			ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 128, UI_ALIGN_CENTER, COLOR_WARN,
				MAP_HOST_FIRST_WARNING_FIRST);
			ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 144, UI_ALIGN_CENTER, COLOR_WARN,
				MAP_HOST_FIRST_WARNING_SECOND);
			dialog_prompts(NUMBEROF(buttons), buttons, first_words);
			break;
		}
		snprintf(text, sizeof(text), "Download %s.map from the host?", browser_screen.offer_display);
		ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 92, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90, text);
		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 128, UI_ALIGN_CENTER, COLOR_WARN,
			MAP_HOST_DISCLAIMER_FIRST);
		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 144, UI_ALIGN_CENTER, COLOR_WARN,
			MAP_HOST_DISCLAIMER_SECOND);
		draw_dont_ask(CONNECT_Y + 196, "DON'T ASK AGAIN");
		dialog_prompts(NUMBEROF(buttons), buttons, words);
		break;
	}
#endif
	case _offer_downloading:
	{
		float bar_x = CONNECT_X + 40, bar_width = CONNECT_WIDTH - 80;
		float done = 0.0f;
		char detail[192];

		download_words(text, sizeof(text), detail, sizeof(detail), &done);
		if (browser_screen.offer_workshop)
			/* (one line over the progress bar: a long title ends in "...") */
			draw_fitted_lines(text, center, CONNECT_Y + 88, CONNECT_WIDTH - 40, 1);
		else
			ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 88, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90, text);
		snprintf(text, sizeof(text), "%s", detail);
		ui_overlay_rect(bar_x, CONNECT_Y + 126, bar_width, 12, 6, 0x0A1E44FF);
		if (done > 0.0f)
		{
			ui_overlay_gradient(bar_x, CONNECT_Y + 126, bar_width * (done < 1.0f ? done : 1.0f), 12, 6, 0x8FC4FFFF,
				0x2A62C8FF);
		}
		ui_overlay_outline(bar_x, CONNECT_Y + 126, bar_width, 12, 6, 1.0f, 0x4F9DFFFF);
		ui_overlay_text(UI_FONT_MENU, 10.0f, center, CONNECT_Y + 150, UI_ALIGN_CENTER, COLOR_TEXT, text);
		dialog_prompt(UI_BUTTON_B, "=CANCEL");
		break;
	}
	case _offer_stock:
	{
		/* (map_family_stock_need's words, a line at a time) */
		char second[sizeof(browser_screen.offer_stock_second)];
		char *newline;

		snprintf(text, sizeof(text), "%s", browser_screen.offer_stock_first);
		ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 92, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90, text);
		snprintf(second, sizeof(second), "%s", browser_screen.offer_stock_second);
		newline = strchr(second, '\n');
		if (newline)
			*newline++ = 0;
		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 142, UI_ALIGN_CENTER, COLOR_DIM, second);
		if (newline)
			ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 158, UI_ALIGN_CENTER, COLOR_DIM, newline);
		dialog_prompt(UI_BUTTON_B, "=CLOSE");
		break;
	}
	default:
		if (browser_screen.offer_workshop)
		{
			char const *why = browser_screen.offer_workshop_why;
			int kind = workshop_why_kind(why);

			snprintf(text, sizeof(text), "Could not get %s", browser_screen.offer_display);
			ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 92, UI_ALIGN_CENTER, COLOR_WARN, 0xF0A07060,
				text);
			/* (Steam's own words, then what to do: the Guide's page on Y) */
			ui_overlay_text(UI_FONT_MENU, 10.0f, center, CONNECT_Y + 126, UI_ALIGN_CENTER, COLOR_TEXT,
				why[0] ? why : "Steam didn't answer.");
			if (kind != _workshop_why_other)
			{
				static int const why_buttons[] = { UI_BUTTON_B, UI_BUTTON_Y };
				static char const *const owned_words[] = { "=BACK", "=GET IT" };
				static char const *const linked_words[] = { "=BACK", "=LINK STEAM" };

				ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 150, UI_ALIGN_CENTER, COLOR_DIM,
					kind == _workshop_why_not_owned ?
					"Workshop maps need Halo: The Master Chief Collection on this Steam account." :
					"The Delta Guide shows a code to scan with the Steam app.");
				dialog_prompts(NUMBEROF(why_buttons), why_buttons,
					kind == _workshop_why_not_owned ? owned_words : linked_words);
				break;
			}
			dialog_prompt(UI_BUTTON_B, "=CLOSE");
			break;
		}
		snprintf(text, sizeof(text), "Could not download %s.map", browser_screen.offer_display);
		ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 92, UI_ALIGN_CENTER, COLOR_WARN, 0xF0A07060, text);
		/* (what it failed on, in a word or two: why in full is the log's) */
		ui_overlay_text(UI_FONT_MENU, 10.0f, center, CONNECT_Y + 126, UI_ALIGN_CENTER, COLOR_TEXT,
			map_download_refusal_label(progress->refusal));
		dialog_prompt(UI_BUTTON_B, "=CLOSE");
		break;
	}
}

static void draw_password(
	void)
{
	static int const buttons[] = { UI_BUTTON_B, UI_BUTTON_A };
	static char const *const words[] = { "=CANCEL", "=JOIN" };
	float center = CONNECT_X + CONNECT_WIDTH / 2;
	float field_x = CONNECT_X + 60, field_width = CONNECT_WIDTH - 120, field_y = CONNECT_Y + 118;
	char text[160], stars[PASSWORD_LENGTH + 2];
	size_t index, length = strlen(browser_screen.password_text);
	float width;

	dialog_frame(CONNECT_X, CONNECT_Y, CONNECT_WIDTH, CONNECT_HEIGHT, "Password");
	snprintf(text, sizeof(text), "%s has a password.", browser_screen.password_name[0] ? browser_screen.password_name :
		"This game");
	ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 76, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90, text);
	for (index = 0; index < length && index < PASSWORD_LENGTH; index++)
		stars[index] = '*';
	stars[index] = 0;
	ui_overlay_rect(field_x, field_y, field_width, 26, 6, 0x0A1E44FF);
	ui_overlay_outline(field_x, field_y, field_width, 26, 6, 1.0f, 0x4F9DFFFF);
	width = ui_overlay_text(UI_FONT_MENU, 13.0f, field_x + 10, field_y + 7, UI_ALIGN_LEFT, 0xFFFFFFFF, stars);
	if (system_milliseconds() / 500 % 2 == 0)
		ui_overlay_rect(field_x + 11 + width, field_y + 6, 1.5f, 14, 0, 0xFFFFFFFF);
	if (browser_screen.password_wrong)
	{
		ui_overlay_text(UI_FONT_MENU, 10.0f, center, field_y + 40, UI_ALIGN_CENTER, COLOR_WARN,
			"Wrong password. Try again.");
	}
	else
	{
		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, field_y + 40, UI_ALIGN_CENTER, COLOR_DIM,
			"Enter the password.");
	}
	dialog_prompts(NUMBEROF(buttons), buttons, words);
}

/* a size in bytes as players read it: "74 MB", "1.2 GB" */
static void size_text(
	unsigned long long bytes,
	char *text,
	long size)
{
	if (bytes >= 1024ULL * 1024 * 1024)
		snprintf(text, (size_t)size, "%.1f GB", bytes / (1024.0 * 1024 * 1024));
	else
		snprintf(text, (size_t)size, "%llu MB", (bytes + 1024 * 1024 - 1) / (1024 * 1024));
}

static void draw_playlist_offer(
	void)
{
	struct playlist_status const *status = &browser_screen.playlist_status;
	float center = CONNECT_X + CONNECT_WIDTH / 2;
	char text[256], bytes[32];
	long line;
	float y;

	dialog_frame(CONNECT_X, CONNECT_Y, CONNECT_WIDTH, CONNECT_HEIGHT, "PLAYLIST MAPS");
	switch (browser_screen.playlist_offer)
	{
	case _playlist_checking:
		ui_overlay_text_glow(UI_FONT_MENU, 13.0f, center, CONNECT_Y + 120, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90,
			"Checking this playlist's maps\xE2\x80\xA6");
		dialog_prompt(UI_BUTTON_B, "=SKIP");
		break;
	case _playlist_asking:
	{
		static int const buttons[] = { UI_BUTTON_B, UI_BUTTON_A };
		static char const *const download_words[] = { "=NO", "=YES" };
		static char const *const join_words[] = { "=CANCEL", "=JOIN" };

		snprintf(text, sizeof(text), "This playlist uses %d %s.", status->maps, status->maps == 1 ? "map" : "maps");
		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, CONNECT_Y + 54, UI_ALIGN_CENTER, COLOR_DIM, text);
		y = CONNECT_Y + 74;
		if (status->missing)
		{
			size_text(status->missing_bytes, bytes, sizeof(bytes));
			snprintf(text, sizeof(text), "%d %s installed (%s):", status->missing,
				status->missing == 1 ? "isn't" : "aren't", bytes);
			ui_overlay_text_glow(UI_FONT_MENU, 13.0f, center, y, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90, text);
			y += 24;
			for (line = 0; line < status->line_count && line < 4; line++, y += 15)
				ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, y, UI_ALIGN_CENTER, COLOR_TEXT, status->lines[line]);
			if (status->missing > line)
			{
				snprintf(text, sizeof(text), "and %d more", status->missing - (int)line);
				ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, y, UI_ALIGN_CENTER, COLOR_DIM, text);
				y += 15;
			}
			y += 6;
		}
		if (status->own_missing)
		{
			snprintf(text, sizeof(text), "Needs your own copy of %s.", status->own_packs);
			ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, y, UI_ALIGN_CENTER, COLOR_WARN, text);
			y += 16;
		}
		if (status->other_versions)
		{
			snprintf(text, sizeof(text), "%d %s another version: left as %s.", status->other_versions,
				status->other_versions == 1 ? "is" : "are", status->other_versions == 1 ? "it is" : "they are");
			ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, y, UI_ALIGN_CENTER, COLOR_DIM, text);
			y += 16;
		}
		if (status->credits[0])
		{
			snprintf(text, sizeof(text), "%.90s%s", status->credits, strlen(status->credits) > 90 ? "\xE2\x80\xA6" : "");
			ui_overlay_text(UI_FONT_MENU_SMALL, 8.5f, center, y, UI_ALIGN_CENTER, COLOR_DIM, text);
		}
		if (status->missing)
		{
			float glyph = 15.0f, box = 10.0f, width, x;

			ui_overlay_text_glow(UI_FONT_MENU, 14.0f, center, CONNECT_Y + 236, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90,
				"Download from Chupathingy?");
			y = CONNECT_Y + 262;
			width = ui_overlay_button_width(UI_BUTTON_Y, glyph) + 6 + box + 6 +
				ui_overlay_text_width(UI_FONT_MENU, 11.0f, DONT_ASK_MAPS);
			x = center - width / 2;
			x += ui_overlay_button(UI_BUTTON_Y, glyph, x, y, 0xFFFFFFFF) + 6;
			ui_overlay_outline(x, y + (glyph - box) / 2, box, box, 2, 1.0f, COLOR_PROMPT);
			if (browser_screen.playlist_dont_ask)
				ui_overlay_rect(x + 2.5f, y + (glyph - box) / 2 + 2.5f, box - 5, box - 5, 1, COLOR_PROMPT);
			ui_overlay_text_glow(UI_FONT_MENU, 11.0f, x + box + 6, y + (glyph - 11.0f) / 2 + 0.5f, UI_ALIGN_LEFT,
				COLOR_PROMPT, 0x3D8BFF60, DONT_ASK_MAPS);
			add_target(center - width / 2 - 6, y - 6, center + width / 2 + 6, y + glyph + 6, UI_BUTTON_Y);
			dialog_prompts(NUMBEROF(buttons), buttons, download_words);
		}
		else
			dialog_prompts(NUMBEROF(buttons), buttons, join_words);
		break;
	}
	case _playlist_downloading:
	{
		float bar_x = CONNECT_X + 40, bar_width = CONNECT_WIDTH - 80;
		float done = status->current_total ? (float)status->received / (float)status->current_total : 0.0f;

		snprintf(text, sizeof(text), "Downloading %s", status->current[0] ? status->current : "\xE2\x80\xA6");
		ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 88, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90, text);
		ui_overlay_rect(bar_x, CONNECT_Y + 126, bar_width, 12, 6, 0x0A1E44FF);
		if (done > 0.0f)
		{
			ui_overlay_gradient(bar_x, CONNECT_Y + 126, bar_width * (done < 1.0f ? done : 1.0f), 12, 6, 0x8FC4FFFF,
				0x2A62C8FF);
		}
		ui_overlay_outline(bar_x, CONNECT_Y + 126, bar_width, 12, 6, 1.0f, 0x4F9DFFFF);
		snprintf(text, sizeof(text), "File %d of %d, %.1f of %.1f MB", status->done + 1 > status->total ? status->total :
			status->done + 1, status->total, status->received / 1048576.0, status->current_total / 1048576.0);
		ui_overlay_text(UI_FONT_MENU, 10.0f, center, CONNECT_Y + 150, UI_ALIGN_CENTER, COLOR_TEXT, text);
		dialog_prompt(UI_BUTTON_B, "=CANCEL");
		break;
	}
	default:
	{
		static int const buttons[] = { UI_BUTTON_B, UI_BUTTON_A };
		static char const *const words[] = { "=BACK", "=JOIN" };

		ui_overlay_text_glow(UI_FONT_MENU, 15.0f, center, CONNECT_Y + 92, UI_ALIGN_CENTER, COLOR_WARN, 0xF0A07060,
			status->state == PLAYLIST_DONE ? "Some maps weren't installed" : "Could not download the maps");
		snprintf(text, sizeof(text), "%.120s.", status->message[0] ? status->message : "the download failed");
		if (text[0] >= 'a' && text[0] <= 'z')
			text[0] = (char)(text[0] - 32);
		ui_overlay_text(UI_FONT_MENU_SMALL, 9.5f, center, CONNECT_Y + 126, UI_ALIGN_CENTER, COLOR_TEXT, text);
		dialog_prompts(NUMBEROF(buttons), buttons, words);
		break;
	}
	}
}

/* ---------- drawing: the screen */

/* the title, the counts and the header's two prompts */
static void draw_header(
	float left,
	float right)
{
	long players = 0, index;
	char text[160];
	float x, y;

	players = browser_screen.listed_players;
	ui_overlay_band(left, right, BAND_Y, BAR_Y);
	/* (the size and place of the Xbox screens' titles, MULTIPLAYER's) */
	ui_overlay_text_glow(UI_FONT_TITLE, 13.5f, 64, 45.0f, UI_ALIGN_LEFT, COLOR_TITLE, COLOR_TITLE_GLOW, "ONLINE GAMES");

	/* servers and players, then the list they come from, at the right (a
	dark halo keeps them clear of a bright background) */
	x = PROMPTS_RIGHT;
	y = 11;
	snprintf(text, sizeof(text), "%ld", players);
	x -= ui_overlay_text_glow(UI_FONT_MENU, 9.5f, x, y, UI_ALIGN_RIGHT, COLOR_TEXT, COLOR_HALO, text) + 3;
	x -= ui_overlay_text_glow(UI_FONT_MENU, 9.5f, x, y, UI_ALIGN_RIGHT, COLOR_HEAD, COLOR_HALO, "PLAYERS") + 10;
	snprintf(text, sizeof(text), "%d", browser_screen.listed);
	x -= ui_overlay_text_glow(UI_FONT_MENU, 9.5f, x, y, UI_ALIGN_RIGHT, COLOR_TEXT, COLOR_HALO, text) + 3;
	ui_overlay_text_glow(UI_FONT_MENU, 9.5f, x, y, UI_ALIGN_RIGHT, COLOR_HEAD, COLOR_HALO, "SERVERS");
	/* (the game list's name, in capitals as the rest: a site's name only,
	never an address or a port; a list at an address goes unnamed) */
	browser_server_name(text, sizeof(text));
	{
		boolean named = FALSE;

		text[strcspn(text, ":/")] = 0;
		for (index = 0; text[index]; index++)
		{
			if ((text[index] >= 'a' && text[index] <= 'z') || (text[index] >= 'A' && text[index] <= 'Z'))
				named = TRUE;
			if (text[index] >= 'a' && text[index] <= 'z')
				text[index] = (char)(text[index] - 32);
		}
		if (!named || !strchr(text, '.') || !strcmp(text, "LOCALHOST"))
			text[0] = 0;
	}
	/* (no list: no line; the list itself says why it is empty) */
	if (text[0])
	{
		x = PROMPTS_RIGHT;
		y = 27;
		x -= ui_overlay_text_glow(UI_FONT_MENU, 9.5f, x, y, UI_ALIGN_RIGHT, COLOR_TEXT, COLOR_HALO, text) + 3;
		ui_overlay_text_glow(UI_FONT_MENU, 9.5f, x, y, UI_ALIGN_RIGHT, COLOR_HEAD, COLOR_HALO, "MASTER");
	}

	/* Start, the prompt past the bar's four: My Profile with its name when
	known and there is room, or Link Profile (start_links) */
	if (browser_screen.offer == _offer_none && !browser_screen.connect_open)
	{
		int button = UI_BUTTON_START;
		char const *word = "=MY PROFILE";
		boolean on = TRUE;
		char handle[64], mine[96];
		float width;

		if (start_links())
		{
			word = "=LINK PROFILE";
			on = !browser_screen.connecting;
		}
		else if (profile_linked(handle, sizeof(handle)) && handle[0])
		{
			snprintf(mine, sizeof(mine), "=MY PROFILE (%s)", handle);
			word = mine;
			if (prompts_width(1, &button, &word, SMALL_BUTTON, SMALL_TEXT) > PROFILE_PROMPT_ROOM)
				word = "=MY PROFILE";
		}
		width = prompts_width(1, &button, &word, SMALL_BUTTON, SMALL_TEXT);
		prompts(1, &button, &word, &on, PROMPTS_RIGHT - width, 43, SMALL_BUTTON, SMALL_TEXT, 38, 60);
	}
}

/* the views' tabs, as the Guide draws its sections': LB and RB at the
ends, the tabs between them, the view shown lit; the pointer shows the view
of the tab it is on (dialog: none, under one). Each tab has a dark backing,
so that its name reads over the menus' moving background (the ring's
bright edge passed behind OPENCE), and the tabs fit between LB and RB, their
words smaller if they must */
static void draw_tabs(
	boolean dialog)
{
	float size = TABS_HEIGHT * 0.45f, pad = TABS_HEIGHT * 0.45f, gap = 3.0f, glyph = TABS_HEIGHT * 0.72f;
	float total = 0.0f, x, width, left, right;
	short view;

	x = LIST_X + 4;
	width = ui_overlay_button(UI_BUTTON_LEFT_SHOULDER, glyph, x, TABS_Y + (TABS_HEIGHT - glyph) * 0.5f, 0xFFFFFFFF);
	if (!dialog)
		add_target(x - 4, TABS_Y, x + width + 4, TABS_Y + TABS_HEIGHT, UI_BUTTON_LEFT_SHOULDER);
	left = x + width + 6;
	width = ui_overlay_button_width(UI_BUTTON_RIGHT_SHOULDER, glyph);
	x = LIST_X + LIST_WIDTH - 4 - width;
	ui_overlay_button(UI_BUTTON_RIGHT_SHOULDER, glyph, x, TABS_Y + (TABS_HEIGHT - glyph) * 0.5f, 0xFFFFFFFF);
	if (!dialog)
		add_target(x - 4, TABS_Y, x + width + 4, TABS_Y + TABS_HEIGHT, UI_BUTTON_RIGHT_SHOULDER);
	right = x - 6;
	for (view = 0; view < NUMBER_OF_VIEWS; view++)
		total += ui_overlay_text_width(UI_FONT_MENU, size, view_names[view]) + 2 * pad + gap;
	total -= gap;
	/* (wider than the room between LB and RB, a larger button's: smaller) */
	if (total > right - left && total > 0.0f)
	{
		float scale = (right - left) / total;

		size *= scale;
		pad *= scale;
		gap *= scale;
		total = right - left;
	}
	x = LIST_X + LIST_WIDTH * 0.5f - total * 0.5f;
	for (view = 0; view < NUMBER_OF_VIEWS; view++)
	{
		float text_y = TABS_Y + (TABS_HEIGHT - size) * 0.5f + 0.5f;

		width = ui_overlay_text_width(UI_FONT_MENU, size, view_names[view]) + 2 * pad;
		if (view == browser_screen.view)
		{
			short ring;

			for (ring = 1; ring <= 3; ring++)
				ui_overlay_outline(x - ring, TABS_Y - ring, width + 2 * ring, TABS_HEIGHT + 2 * ring, 6 + ring, 1.0f,
					(unsigned int)(0x2F8FFF00 | (0x40 / ring)));
			ui_overlay_rect(x, TABS_Y, width, TABS_HEIGHT, 6, 0x2F7FD68C);
			ui_overlay_outline(x, TABS_Y, width, TABS_HEIGHT, 6, 1.0f, 0x9FD4FFFF);
			ui_overlay_text_glow(UI_FONT_MENU, size, x + width * 0.5f, text_y, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF80,
				view_names[view]);
		}
		else
		{
			ui_overlay_rect(x, TABS_Y, width, TABS_HEIGHT, 6, 0x06122A99);
			ui_overlay_text(UI_FONT_MENU, size, x + width * 0.5f, text_y, UI_ALIGN_CENTER, 0x7FB6EEFF, view_names[view]);
		}
		if (!dialog && browser_screen.target_count < MAXIMUM_TARGETS)
		{
			browser_screen.targets[browser_screen.target_count].x0 = x;
			browser_screen.targets[browser_screen.target_count].y0 = TABS_Y;
			browser_screen.targets[browser_screen.target_count].x1 = x + width;
			browser_screen.targets[browser_screen.target_count].y1 = TABS_Y + TABS_HEIGHT;
			browser_screen.targets[browser_screen.target_count].button = NONE;
			browser_screen.targets[browser_screen.target_count].sort = NONE;
			browser_screen.targets[browser_screen.target_count].view = view;
			browser_screen.target_count++;
		}
		x += width + gap;
	}
}

/* the empty servers' row (fold_row): how many, and an arrow, right while
closed and down while open */
static void draw_fold_row(
	short row,
	boolean picked)
{
	float y = (float)(LIST_Y + LIST_HEAD + row * LIST_ROW);
	float text_y = y + (LIST_ROW - ROW_SIZE) * 0.5f + 0.5f;
	unsigned int color = picked ? COLOR_ROW_SELECTED : COLOR_ROW_DIM;
	float mark_x = COLUMN_TAG - 2.5f, mark_y = y + LIST_ROW * 0.5f;
	char text[48];
	short step;

	if (picked)
	{
		ui_overlay_rect(LIST_X + 5, y, LIST_WIDTH - 10, LIST_ROW, 7, COLOR_SELECTION_FILL);
		ui_overlay_outline(LIST_X + 4, y - 1, LIST_WIDTH - 8, LIST_ROW + 2, 8, 1.0f, 0x6FB2FF40);
		ui_overlay_outline(LIST_X + 5, y, LIST_WIDTH - 10, LIST_ROW, 7, 1.25f, COLOR_SELECTION_EDGE);
	}
	for (step = 0; step < 4; step++)
	{
		if (browser_screen.empty_open)
			ui_overlay_rect(mark_x + step, mark_y - 2 + step, 7.0f - 2 * step, 1.0f, 0, color);
		else
			ui_overlay_rect(mark_x + step, mark_y - 3.5f + step, 1.0f, 7.0f - 2 * step, 0, color);
	}
	snprintf(text, sizeof(text), "EMPTY SERVERS (%d)", browser_screen.empty_count);
	ui_overlay_text_glow(UI_FONT_MENU, ROW_SIZE, COLUMN_NAME, text_y, UI_ALIGN_LEFT, color, picked ? 0x6FB2FFC0 : 0,
		text);
}

/* a listed game's row (row: its place on the page) */
static void draw_row(
	struct browser_game const *game,
	short row,
	boolean picked)
{
	float y = (float)(LIST_Y + LIST_HEAD + row * LIST_ROW);
	float text_y = y + (LIST_ROW - ROW_SIZE) * 0.5f + 0.5f;
	char text[160], name[64];
	char const *map_name;
	int version_state = browser_game_version_state(game);
	unsigned int color = picked ? COLOR_ROW_SELECTED : game->open && !version_state ? COLOR_ROW : COLOR_ROW_DIM;
	unsigned int glow = picked ? 0x6FB2FFC0 : 0;
	short family = badge_family(game->map);
	/* (no tag for OpenCE's bare name of a map that may be either kind) */
	boolean tagged = !ce_map_ask_host(game);
	float badge_x = COLUMN_TYPE - 10 - (tagged ? family_badge_width(family, game->map, BADGE_SIZE) : 0.0f);
	float size, width;

	if (picked)
	{
		/* the Xbox's selection: a lit rounded outline over a lighter fill */
		ui_overlay_rect(LIST_X + 5, y, LIST_WIDTH - 10, LIST_ROW, 7, COLOR_SELECTION_FILL);
		ui_overlay_outline(LIST_X + 4, y - 1, LIST_WIDTH - 8, LIST_ROW + 2, 8, 1.0f, 0x6FB2FF40);
		ui_overlay_outline(LIST_X + 5, y, LIST_WIDTH - 10, LIST_ROW, 7, 1.25f, COLOR_SELECTION_EDGE);
	}
	/* (the host's platform, small and dim in the room before the name) */
	if (host_tag(game)[0])
	{
		ui_overlay_text(UI_FONT_MENU, 6.5f, COLUMN_TAG, y + (LIST_ROW - 6.5f) * 0.5f + 0.5f, UI_ALIGN_CENTER,
			picked ? 0xC8D8F0FF : COLOR_HEAD, host_tag(game));
	}
	utf8_name(game->name, name, sizeof(name));
	width = ui_overlay_text_glow(UI_FONT_MENU, ROW_SIZE, COLUMN_NAME, text_y, UI_ALIGN_LEFT, color, glow, name);
	if (game->locked)
	{
		draw_lock(COLUMN_NAME + width + 4, text_y + 1, ROW_SIZE * 0.75f, color);
		width += ROW_SIZE;
	}
	/* (a co-op game: marked, as the version's is) */
	if (browser_map_is_campaign(game->map))
	{
		width += 5 + ui_overlay_text(UI_FONT_MENU, 6.5f, COLUMN_NAME + width + 5,
			y + (LIST_ROW - 6.5f) * 0.5f + 0.5f, UI_ALIGN_LEFT, picked ? 0xC8D8F0FF : COLOR_HEAD, "CO-OP");
	}
	/* (a server's signed badge: marked, as co-op is) */
	if (game->badge)
	{
		static char const *const tags[] = { "", "OFFICIAL", "DEVELOPER", "COMMUNITY" };

		if (game->badge < NUMBEROF(tags))
		{
			width += 5 + ui_overlay_text(UI_FONT_MENU, 6.5f, COLUMN_NAME + width + 5,
				y + (LIST_ROW - 6.5f) * 0.5f + 0.5f, UI_ALIGN_LEFT, picked ? 0xC8D8F0FF : COLOR_BADGE, tags[game->badge]);
		}
	}
	/* (a game this build can't join, by its network version: marked) */
	if (version_state)
	{
		ui_overlay_text(UI_FONT_MENU, 6.5f, COLUMN_NAME + width + 5, y + (LIST_ROW - 6.5f) * 0.5f + 0.5f, UI_ALIGN_LEFT,
			COLOR_CLOSED, version_state < 0 ? "OLD VERSION" : "NEW VERSION");
	}
	/* the map: a name too long for the room left of its family's tag smaller,
	its middle where the others' is */
	map_name = game_map_display_name(game, text, sizeof(text));
	size = ROW_SIZE;
	while (size > 8.0f && ui_overlay_text_width(UI_FONT_MENU, size, map_name) > badge_x - 4 - COLUMN_MAP)
		size -= 0.5f;
	ui_overlay_text_glow(UI_FONT_MENU, size, COLUMN_MAP, text_y + (ROW_SIZE - size) / 2, UI_ALIGN_LEFT, color, glow,
		map_name);
	if (tagged)
		draw_family_badge(family, game->map, BADGE_SIZE, badge_x, text_y, ROW_SIZE, !game->open && !picked);
	ui_overlay_text_glow(UI_FONT_MENU, ROW_SIZE, COLUMN_TYPE, text_y, UI_ALIGN_LEFT, color, glow,
		type_name(game, text, sizeof(text)));
	snprintf(text, sizeof(text), "%d/%d", game->players, game->maximum_players);
	ui_overlay_text_glow(UI_FONT_MENU, ROW_SIZE, COLUMN_PLAYERS, text_y, UI_ALIGN_RIGHT,
		game->open || picked ? color : COLOR_CLOSED, glow, text);
	/* (the round trip: the tunnel's while it reaches the host, or a ping
	before joining, browser.c; "~" before an estimate, from the host's region;
	nothing where neither is known) */
	if (game->ping >= 0)
	{
		snprintf(text, sizeof(text), game->ping_estimated ? "~%d" : "%d", game->ping);
		ui_overlay_text_glow(UI_FONT_MENU, ROW_SIZE, COLUMN_PING, text_y, UI_ALIGN_RIGHT, color, glow, text);
	}
}

/* the list with no game in it: why, in plain words, and what to do */
static void draw_empty_list(
	void)
{
	float center = LIST_X + LIST_WIDTH / 2;
	float y = LIST_Y + LIST_HEAD + 60;
	char const *title, *line;

	switch (browser_list_status())
	{
	case BROWSER_LIST_NONE:
		title = "The game list is off.";
		line = NULL;
		break;
	case BROWSER_LIST_OFF:
		title = "Internet play is off.";
		line = "Turn on Internet Play in Settings.";
		break;
	case BROWSER_LIST_UNAVAILABLE:
		title = NETWORK_SERVICE_UNAVAILABLE_LINE;
		line = "Pick Delta in Network Settings.";
		break;
	case BROWSER_LIST_FAILED:
		title = "The game list is offline.";
		line = "No games found directly either. Check your internet connection.";
		break;
	case BROWSER_LIST_WAITING:
		title = "Looking for games\xE2\x80\xA6";
		line = NULL;
		break;
	default:
		if (browser_list_filter() != BROWSER_LIST_FILTER_ALL)
		{
			ui_overlay_text_glow(UI_FONT_MENU, 14.0f, center, y, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFFA0,
				browser_list_filter() == BROWSER_LIST_FILTER_COOP ? "No co-op games right now." :
				"No multiplayer games right now.");
			text_with_button(UI_FONT_MENU_SMALL, 10.0f, center, y + 24, COLOR_DIM, "Press", UI_BUTTON_BACK,
				"to change the filter.");
			return;
		}
		if (browser_screen.view == _view_opence || browser_screen.view == _view_chupathingy)
		{
			ui_overlay_text_glow(UI_FONT_MENU, 14.0f, center, y, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFFA0,
				browser_screen.view == _view_opence ? "No legacy servers right now." :
				"No Chupathingy games right now.");
			return;
		}
		ui_overlay_text_glow(UI_FONT_MENU, 14.0f, center, y, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFFA0,
			"No one is hosting right now.");
		text_with_button(UI_FONT_MENU_SMALL, 10.0f, center, y + 24, COLOR_DIM, "Press", UI_BUTTON_Y,
			"to host a game.");
		return;
	}
	ui_overlay_text_glow(UI_FONT_MENU, 14.0f, center, y, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFFA0, title);
	if (line)
		ui_overlay_text(UI_FONT_MENU_SMALL, 10.0f, center, y + 24, UI_ALIGN_CENTER, COLOR_DIM, line);
}

/* the host's reachability (p2p_hosting_status), while this machine hosts a
game on the internet */
static boolean hosting_status(
	char *text,
	long size)
{
	char link[160];

	return global_network_game_server_get() && p2p_invite_link(link, sizeof(link)) &&
		p2p_hosting_status(text, (int)size);
}

/* the list's footer: the order (or a message, or what the selected game
lacks to be joined), and the page */
static void draw_list_footer(
	struct browser_game const *selected,
	short page_first,
	short page_count)
{
	float y = (float)(LIST_Y + LIST_HEAD + ROWS_PER_PAGE * LIST_ROW) + 3;
	float text_y = y + (LIST_FOOT - FOOT_SIZE) * 0.5f;
	char blocker_text[BROWSER_MAP_LENGTH + 64];
	char const *blocker = !selected ? NULL : version_blocker(selected, blocker_text, sizeof(blocker_text)) ?
		blocker_text : game_type_blocker(selected) ? game_type_blocker(selected) :
		ce_map_blocker(selected, blocker_text, sizeof(blocker_text));
	char text[96];
	char status[192];
	float width;

	if (!browser_screen.connecting && browser_screen.status[0] &&
		system_milliseconds() - browser_screen.status_time < STATUS_DURATION)
	{
		ui_overlay_text(UI_FONT_MENU, FOOT_SIZE + 0.5f, LIST_X + 14, text_y - 0.25f, UI_ALIGN_LEFT, COLOR_WARN,
			browser_screen.status);
	}
	else if (blocker)
		ui_overlay_text(UI_FONT_MENU, FOOT_SIZE + 0.5f, LIST_X + 14, text_y - 0.25f, UI_ALIGN_LEFT, COLOR_WARN, blocker);
	/* (the list is down: its games are those heard directly) */
	else if (browser_list_status() == BROWSER_LIST_FAILED)
	{
		ui_overlay_text(UI_FONT_MENU_SMALL, FOOT_SIZE, LIST_X + 14, text_y, UI_ALIGN_LEFT, COLOR_WARN,
			BROWSER_LIST_OFFLINE_NOTE);
	}
	/* (this machine hosts an internet game: whether players can reach it) */
	else if (hosting_status(status, sizeof(status)))
		ui_overlay_text(UI_FONT_MENU_SMALL, FOOT_SIZE, LIST_X + 14, text_y, UI_ALIGN_LEFT, COLOR_HEAD, status);
	else
	{
		/* (RT steps to the next order, and so does the pointer on it) */
		float x = LIST_X + 12;

		x += ui_overlay_button(UI_BUTTON_RIGHT_TRIGGER, SMALL_BUTTON, x, text_y - (SMALL_BUTTON - FOOT_SIZE) / 2,
			0xFFFFFFFF) + 6;
		/* (most players first in every view: the order breaks ties) */
		snprintf(text, sizeof(text), "SORTED BY PLAYERS%s%s%s%s",
			browser_screen.sort == SORT_PLAYERS ? "" : ", THEN ",
			browser_screen.sort == SORT_PLAYERS ? "" : sort_names[browser_screen.sort],
			browser_list_filter() && !shadowrun_mode_active() ? "  \xC2\xB7  ONLY " : "",
			browser_list_filter() && !shadowrun_mode_active() ? browser_list_filter_name() : "");
		width = ui_overlay_text(UI_FONT_MENU_SMALL, FOOT_SIZE, x, text_y, UI_ALIGN_LEFT, COLOR_HEAD, text);
		add_target(LIST_X, y, x + width + 10, y + LIST_FOOT, UI_BUTTON_RIGHT_TRIGGER);
	}
	snprintf(text, sizeof(text), "\xE2\x80\xB9  PAGE %d OF %d  \xE2\x80\xBA", page_first / ROWS_PER_PAGE + 1, page_count);
	width = ui_overlay_text_glow(UI_FONT_MENU, FOOT_SIZE, LIST_X + LIST_WIDTH - 14, text_y, UI_ALIGN_RIGHT, COLOR_PROMPT,
		0x3D8BFF50, text);
	/* (the pointer turns the page back on its left half, on with its right) */
	add_target(LIST_X + LIST_WIDTH - 24 - width, y, LIST_X + LIST_WIDTH - 14 - width / 2, y + LIST_FOOT,
		UI_BUTTON_DPAD_LEFT);
	add_target(LIST_X + LIST_WIDTH - 14 - width / 2, y, LIST_X + LIST_WIDTH, y + LIST_FOOT, UI_BUTTON_DPAD_RIGHT);
}

/* the selected game's details: its pictures, its lines and who is in it */
/* a map's picture in a box (x, y, width, height): the menus' own, else the
site's (a stock map's, while it loads or without one: map_art.c), else a
card with the map's name over its family's color (a custom map's); the
box's outline over it. The details' and the game lobby's
(browser_screen_map_picture) */
static void draw_map_picture(
	char const *map,
	char const *map_label,
	float x,
	float y,
	float width,
	float height)
{
	short map_frame = NUMBEROF(map_picture_order);
	char file[BROWSER_MAP_LENGTH];
	char item_id[24];
	short family = map_family(map);
	short x0 = (short)x, y0 = (short)y, x1 = (short)(x + width), y1 = (short)(y + height);
	long index;

	map_file(map, file, sizeof(file));
	{
		boolean drawn = FALSE;
		char art_path[64];

		/* (a map pack's map has its stock map's file name, and the menus' Select Map
		its stock map's picture: the same here) */
		if (family == _map_family_xbox || family == _map_family_pack)
		{
			for (index = 0; index < NUMBEROF(map_picture_order); index++)
			{
				if (!strcmp(file, map_picture_order[index]))
					map_frame = (short)index;
			}
			/* (the menus' picture of an unknown map is a question mark: none) */
			if (map_frame < NUMBEROF(map_picture_order))
			{
				drawn = draw_picture("ui\\shell\\bitmaps\\mp_map_grafix", map_frame, 140, 116, x0, y0,
					x1, y1);
			}
			/* (a co-op game's level: the level select menus' picture of it,
			its frame the level's place) */
			else if (campaign_level_index(file) >= 0)
			{
				drawn = draw_picture("ui\\shell\\bitmaps\\sp_levels", (short)campaign_level_index(file), 140, 116,
					x0, y0, x1, y1);
			}
		}
#ifdef HALO_CUSTOM_EDITION
		else
		{
			/* (Halo PC's picture of one of its own maps) */
			struct bitmap_data *bitmap = ui_map_list_family_picture(family, file);

			if (bitmap)
			{
				draw_bitmap_picture(bitmap, 140, 116, x0, y0, x1,
					y1);
				drawn = TRUE;
			}
		}
#endif
		/* (an MCC map: the site's picture of its Workshop item, else the
		item's own, kept or Steam's, before it is downloaded too) */
		if (!drawn && mcc_map_item(map, item_id, sizeof(item_id)))
		{
			unsigned char const *pixels;
			int art_width, art_height, serial;
			char site_path[48];

			/* (the site's picture of it first, maps/mcc/<item id>; then Steam's) */
			if (snprintf(site_path, sizeof(site_path), "maps/mcc/%s", item_id) < (int)sizeof(site_path) &&
				map_art_get(site_path, &pixels, &art_width, &art_height, &serial) == MAP_ART_READY)
			{
				draw_art_picture(pixels, art_width, art_height, serial, x, y, width, height);
				drawn = TRUE;
			}
			else if ((pixels = workshop_browser_picture_of(item_id, &art_width, &art_height, &serial)) != NULL)
			{
				draw_art_picture(pixels, art_width, art_height, serial, x, y, width, height);
				drawn = TRUE;
			}
		}
#ifdef HALO_HALO2
		/* (a Halo 3 map: Halo 3's own picture of it, maps\images, as its
		loading screen and pause show it) */
		if (!drawn)
		{
			char halo3_file[BROWSER_MAP_LENGTH];
			unsigned char const *pixels;
			int art_width, art_height, serial;

			if (halo3_map_file(map, halo3_file, sizeof(halo3_file)) &&
				(pixels = h3_menu_basic_map_picture(halo3_file, &art_width, &art_height, &serial)) != NULL)
			{
				draw_art_picture(pixels, art_width, art_height, serial, x, y, width, height);
				drawn = TRUE;
			}
		}
#endif
		/* (a map pack's or a custom map's: the site's own picture of it, if
		it has one) */
		if (!drawn && ui_map_list_site_path(family, file, art_path, (long)sizeof(art_path)))
		{
			unsigned char const *pixels;
			int art_width, art_height, serial;

			if (map_art_get(art_path, &pixels, &art_width, &art_height, &serial) == MAP_ART_READY)
			{
				draw_art_picture(pixels, art_width, art_height, serial, x, y, width, height);
				drawn = TRUE;
			}
		}
		/* (an MCC map's card says MCC, as its badge does, not its family's
		word) */
		if (!drawn)
		{
			char const *kind = mcc_level_name(map) ? MAP_FAMILY_TAG_MCC : map_family_kind(family);

#ifdef HALO_HALO2
			/* (a Halo 3 map without its picture, MCC's: Halo 3, not a map pack) */
			{
				char halo3_file[BROWSER_MAP_LENGTH];

				if (halo3_map_file(map, halo3_file, sizeof(halo3_file)))
				{
					kind = "Halo 3";
#ifdef HALO_REACH
					/* (Reach's maps, read in Halo 3 mode: reach_level.h) */
					if (reach_map_game(halo3_file))
						kind = reach_map_game(halo3_file);
#endif
				}
			}
#endif
			draw_card(map_label, kind, map_family_color(family), x, y, width, height);
		}
	}
	ui_overlay_outline(x - 1, y - 1, width + 2, height + 2, 2, 1.0f, 0x4F9DFFC0);
}

void browser_screen_map_picture(
	char const *map,
	float x,
	float y,
	float width,
	float height)
{
	char map_name[64];

	draw_map_picture(map, map_display_name(map, map_name, sizeof(map_name)), x, y, width, height);
}

/* a listed game's map's name as players know it (game_map_display_name:
the host's word on a map this machine hasn't got), for the game lobby's
preview */
char const *browser_screen_game_map_name(
	struct browser_game const *game,
	char *text,
	long size)
{
	char const *name = game_map_display_name(game, text, size);

	if (name != text && size > 0)
		snprintf(text, (size_t)size, "%s", name);
	return text;
}

/* a map's name as players know it (map_display_name), for the game lobby */
char const *browser_screen_map_name(
	char const *map,
	char *text,
	long size)
{
	char const *name = map_display_name(map, text, size);

	/* (a stock map's name is the table's own, not written into text) */
	if (name != text && size > 0)
		snprintf(text, (size_t)size, "%s", name);
	return text;
}

static void draw_details(
	struct browser_game const *selected)
{
	char file[BROWSER_MAP_LENGTH], map_name[64], text[160], name[64];
	char const *map_label;
	char item_id[24];
	short family = map_family(selected->map);
	float y = DETAIL_Y + DETAIL_FIRST_LINE;
	float x, line_y;
	long index;

	/* the pictures, in framed insets: the menus' own, else the site's (a
stock map's, while it loads or without one: map_art.c), else a card with
the map's name over its family's color (a custom map's) */
	map_file(selected->map, file, sizeof(file));
	map_label = game_map_display_name(selected, map_name, sizeof(map_name));
	draw_map_picture(selected->map, map_label, MAP_PICTURE_X, PICTURE_Y, MAP_PICTURE_WIDTH, PICTURE_HEIGHT);
	/* (the game type's: a card with its name for one the menus have no
	picture of) */
	if (selected->engine <= 0 || selected->engine >= NUMBEROF(engine_picture) ||
		!draw_picture("ui\\shell\\bitmaps\\game_type_grafix", engine_picture[selected->engine], 132, 114,
			TYPE_PICTURE_X, PICTURE_Y, TYPE_PICTURE_X + TYPE_PICTURE_WIDTH, PICTURE_Y + PICTURE_HEIGHT))
	{
		draw_card(type_name(selected, text, sizeof(text)), NULL, 0x3D8BFF, TYPE_PICTURE_X, PICTURE_Y,
			TYPE_PICTURE_WIDTH, PICTURE_HEIGHT);
	}
	ui_overlay_outline(TYPE_PICTURE_X - 1, PICTURE_Y - 1, TYPE_PICTURE_WIDTH + 2, PICTURE_HEIGHT + 2, 2, 1.0f,
		0x4F9DFFC0);

	utf8_name(selected->name, name, sizeof(name));
	x = DETAIL_TEXT_X + ui_overlay_text_glow(UI_FONT_MENU, 13.0f, DETAIL_TEXT_X, DETAIL_Y + 6, UI_ALIGN_LEFT, 0xFFFFFFFF,
		0x6FB2FFA0, name);
	if (selected->locked)
		draw_lock(x + 5, DETAIL_Y + 8, 10.0f, 0xFFFFFFFF);
#define DETAIL_LINE(label, value) \
		line_y = y; \
		x = DETAIL_TEXT_X + ui_overlay_text(UI_FONT_MENU_SMALL, DETAIL_SIZE, DETAIL_TEXT_X, y, UI_ALIGN_LEFT, COLOR_LABEL, \
			label) + 4; \
		x += ui_overlay_text(UI_FONT_MENU, DETAIL_SIZE, x, y, UI_ALIGN_LEFT, COLOR_TEXT, value); \
		y += DETAIL_LINE_STEP;
	/* (a game this build can't join by its version: the reason, as the
	footer says it) */
	if (browser_game_version_state(selected))
		snprintf(text, sizeof(text), "%s", JOIN_REASON_TEXT(JOIN_REASON_OF_VERSION_STATE(browser_game_version_state(selected))));
	else
		snprintf(text, sizeof(text), "%s%s", selected->joins_locked ? "Locked" : selected->open ? "Accepting players" :
			"In progress", selected->locked ? ", password" : "");
	DETAIL_LINE("Status:", text);
	/* (a host whose console and cheats may change its game, as it says:
	network.host_cheats) */
	if (browser_game_host_cheats(selected))
	{
		ui_overlay_text(UI_FONT_MENU_SMALL, DETAIL_SIZE, x + 6, line_y + 0.5f, UI_ALIGN_LEFT, COLOR_NEUTRAL,
			"Host cheats on");
	}
	DETAIL_LINE("Map:", map_label);
	/* (OpenCE's bare name of a map that may be either kind: no tag, said so) */
	if (ce_map_ask_host(selected))
	{
		ui_overlay_text(UI_FONT_MENU_SMALL, DETAIL_SIZE - 1.0f, x + 6, line_y + 0.5f, UI_ALIGN_LEFT, COLOR_DIM,
			ASK_HOST_TITLE);
	}
	else
	{
	/* (its family, spelled out beside its tag) */
	draw_family_badge(mcc_map_item(selected->map, item_id, sizeof(item_id)) ? BADGE_FAMILY_MCC : family, selected->map,
		BADGE_SIZE, x + 6, line_y, DETAIL_SIZE, FALSE);
	{
		char tag[16], title[64];

		ui_map_list_map_tag(selected->map, tag, sizeof(tag), title, sizeof(title));
		/* (an Xbox map pack's as its host names it) */
		if (family == _map_family_pack && selected->map_pack[0])
			snprintf(title, sizeof(title), "%s", selected->map_pack);
		if (mcc_map_item(selected->map, item_id, sizeof(item_id)))
			snprintf(title, sizeof(title), "%s", MAP_FAMILY_TITLE_MCC);
		ui_overlay_text(UI_FONT_MENU_SMALL, DETAIL_SIZE - 1.0f, x + 10 + family_badge_width(
			mcc_map_item(selected->map, item_id, sizeof(item_id)) ? BADGE_FAMILY_MCC : family, selected->map, BADGE_SIZE),
			line_y + 0.5f, UI_ALIGN_LEFT, COLOR_DIM, title);
	}
	}
	type_name(selected, text, sizeof(text));
	if (selected->score_limit)
		snprintf(text + strlen(text), sizeof(text) - strlen(text), " to %d", selected->score_limit);
	DETAIL_LINE("Rules:", text);
	/* (its machines by platform, as its Delta host counts them) */
	snprintf(text, sizeof(text), "%d of %d", selected->players, selected->maximum_players);
	if (selected->bots > 0)
	{
		snprintf(text + strlen(text), sizeof(text) - strlen(text), selected->bots == 1 ? ", 1 bot" : ", %d bots",
			selected->bots);
	}
	{
		char machines[96];

		if (machines_text(selected, machines, sizeof(machines))[0])
			snprintf(text + strlen(text), sizeof(text) - strlen(text), " (%s)", machines);
	}
	DETAIL_LINE("Players:", text);
	if (host_text(selected, text, sizeof(text)) || selected->opence_server)
	{
		if (!host_text(selected, text, sizeof(text)))
			text[0] = 0;
		DETAIL_LINE("Host:", text);
		/* (an OpenCE dedicated server's neutral label, in gray beside the
		host; under it when the line has no room) */
		if (selected->opence_server)
		{
			float label_x = text[0] ? x + 6 : x;
			float label_y = line_y;

			if (label_x + ui_overlay_text_width(UI_FONT_MENU_SMALL, DETAIL_SIZE, HOST_LABEL_OPENCE_SERVER) >
				ROSTER_X - 14)
			{
				label_x = DETAIL_TEXT_X + ui_overlay_text_width(UI_FONT_MENU_SMALL, DETAIL_SIZE, "Host:") + 4;
				label_y = y;
			}
			ui_overlay_text(UI_FONT_MENU_SMALL, DETAIL_SIZE, label_x, label_y + 0.5f, UI_ALIGN_LEFT, COLOR_NEUTRAL,
				HOST_LABEL_OPENCE_SERVER);
		}
		/* (a badge's label: the developer or group running it) */
		if (selected->badge && selected->badge_label[0])
		{
			DETAIL_LINE("Run by:", selected->badge_label);
		}
	}
#undef DETAIL_LINE
	(void)line_y;

	/* who is in it (the host's roster, when it sends one: two columns of
	seven, the last place saying how many more), behind a thin rule */
	ui_overlay_rect(ROSTER_X - 10, DETAIL_Y + 10, 1.0f, DETAIL_HEIGHT - 20, 0, COLOR_RULE);
	ui_overlay_text_glow(UI_FONT_MENU, 8.5f, ROSTER_X, DETAIL_Y + 9, UI_ALIGN_LEFT, COLOR_LABEL, 0x3D8BFF50, "IN GAME");
	if (!selected->players && !selected->roster_count)
		ui_overlay_text(UI_FONT_MENU_SMALL, 8.5f, ROSTER_X, DETAIL_Y + 24, UI_ALIGN_LEFT, COLOR_DIM, "No one yet");
	else if (!selected->roster_count)
	{
		ui_overlay_text(UI_FONT_MENU_SMALL, 8.5f, ROSTER_X, DETAIL_Y + 24, UI_ALIGN_LEFT, COLOR_DIM,
			"This host doesn't share names");
	}
	else
	{
		long kept = selected->roster_count < BROWSER_LISTED_ROSTER ? selected->roster_count : BROWSER_LISTED_ROSTER;
		long places = ROSTER_COLUMNS * ROSTER_ROWS;
		long shown = selected->roster_count > places ? places - 1 : kept;

		for (index = 0; index < shown; index++)
		{
			struct browser_roster_player const *player = &selected->roster[index];
			unsigned long color = !selected->teams || player->team < 0 ? COLOR_TEXT :
				player->team == 0 ? COLOR_RED_TEAM : COLOR_BLUE_TEAM;

			utf8_name(player->name, name, sizeof(name));
			ui_overlay_text(UI_FONT_MENU, 8.5f, ROSTER_X + (index / ROSTER_ROWS) * 66,
				DETAIL_Y + 24 + (index % ROSTER_ROWS) * 11, UI_ALIGN_LEFT, (unsigned int)color, name);
		}
		if (selected->roster_count > shown)
		{
			snprintf(text, sizeof(text), "+%d more", selected->roster_count - (int)shown);
			ui_overlay_text(UI_FONT_MENU_SMALL, 8.5f, ROSTER_X + (shown / ROSTER_ROWS) * 66,
				DETAIL_Y + 24 + (shown % ROSTER_ROWS) * 11, UI_ALIGN_LEFT, COLOR_DIM, text);
		}
	}
}

/* the prompt bar's four, right to left as the Xbox reads them: A joins, B
backs out, X refreshes, Y makes a game */
static void draw_bar_prompts(
	struct browser_game const *selected)
{
	static int const buttons[] = { UI_BUTTON_BACK, UI_BUTTON_Y, UI_BUTTON_X, UI_BUTTON_B, UI_BUTTON_A };
	static char filter_word[32];
	char const *words[] = { filter_word, "=CREATE GAME", "=REFRESH", "=BACK", "=JOIN" };
	/* (A greyed for a game whose Halo PC map or game type can't be played
	here, and with no game to join) */
	boolean on[] = { TRUE, TRUE, TRUE, TRUE, selected != NULL && !browser_game_version_state(selected) &&
		!(ce_map_state(selected, FALSE) >= _ce_map_missing && !ce_map_downloadable(selected) && !ce_map_stock(selected) &&
		!ce_map_ask_host(selected) && !mcc_workshop_offerable(selected)) &&
		!game_type_blocker(selected) };
	short count = selected ? 5 : 4;
	float width;

	/* (the empty servers' row: A opens or closes it) */
	if (fold_selected())
	{
		words[4] = browser_screen.empty_open ? "=HIDE" : "=SHOW";
		on[4] = TRUE;
		count = 5;
	}

	snprintf(filter_word, sizeof(filter_word), "=%s", browser_list_filter_label());
	/* (Shadowrun mode: no co-op filter, its games are its game type's) */
	{
		short first = shadowrun_mode_active() ? 1 : 0;

		width = prompts_width((short)(count - first), buttons + first, words + first, PROMPT_BUTTON, PROMPT_TEXT);
		prompts((short)(count - first), buttons + first, words + first, on + first, PROMPTS_RIGHT - width,
			BAR_Y + (BAR_BOTTOM - BAR_Y - PROMPT_BUTTON) / 2, PROMPT_BUTTON, PROMPT_TEXT, BAR_Y, 480);
	}
}

/* ---------- the join screen: the Xbox's loading screen while a game is
joined or its map downloads (display.join_screen), with what is going on
and B to cancel, in place of the list (OpenRift's idea, #992) */

enum
{
	_join_screen_none,
	_join_screen_connecting,
	_join_screen_downloading,
};

/* debug.join_screen "connecting" or "downloading" (":<name>" the game's):
the join screen over the main menu once, with nothing joined, for tests and
screenshots; B closes it */
void browser_screen_debug_join_screen(
	void)
{
	static boolean debug_join_done;
	char const *preview = config_string("debug.join_screen");
	boolean main_menu_is_active(void);
	char const *colon;

	if (debug_join_done || !preview || !preview[0] || !main_menu_is_active())
		return;
	debug_join_done = TRUE;
	browser_screen_open();
	colon = strchr(preview, ':');
	/* ("password": the password's panel for a game that is not listed) */
	if (!strncmp(preview, "password", 8))
	{
		struct browser_game game;

		csmemset(&game, 0, sizeof(game));
		password_open(&game);
		snprintf(browser_screen.password_name, sizeof(browser_screen.password_name), "%s",
			colon ? colon + 1 : "Blood Gulch Bash");
		return;
	}
	browser_screen.join_preview = !strncmp(preview, "downloading", 11) ? _join_screen_downloading :
		_join_screen_connecting;
	browser_screen.join_preview_time = system_milliseconds();
	snprintf(browser_screen.connecting_name, sizeof(browser_screen.connecting_name), "%s",
		colon ? colon + 1 : "Blood Gulch Bash");
	snprintf(browser_screen.offer_display, sizeof(browser_screen.offer_display), "%s", "bloodgorge3");
}

/* what the join screen shows now, or _join_screen_none for the screen as
it was (the setting off, a question asked, nothing joined) */
static short join_screen_mode(
	void)
{
#if defined(HALO_CONSOLE_NO_LOADING_PICTURE)
	return _join_screen_none;
#else
	if (!config_boolean("display.join_screen"))
		return _join_screen_none;
	if (browser_screen.join_preview)
		return browser_screen.join_preview;
	if (browser_screen.offer == _offer_downloading)
		return _join_screen_downloading;
	if (browser_screen.connecting && browser_screen.offer == _offer_none && !browser_screen.connect_open &&
		browser_screen.playlist_offer == _playlist_none && !browser_screen.password_open)
	{
		return _join_screen_connecting;
	}
	return _join_screen_none;
#endif
}

/* whether the join screen covers the menus now (guide.c holds its toasts
until it closes, so a hint never sits on its prompts) */
boolean browser_screen_join_screen_shown(
	void)
{
	return browser_screen.active && join_screen_mode() != _join_screen_none;
}

#if !defined(HALO_CONSOLE_NO_LOADING_PICTURE)
static void draw_join_screen(
	short mode,
	float margin)
{
	static int serial;
	unsigned char const *picture = loading_screen_join_frame(!browser_screen.join_screen_up);
	char title[192];
	char detail[192];
	float done = 0.0f;
	float width;

	browser_screen.join_screen_up = TRUE;
	ui_overlay_layer(0);
	/* the loading screen, 4:3 in the middle and black beside it, as the
	game's own is drawn */
	ui_overlay_rect(-margin, 0, 640 + 2 * margin, 480, 0, 0x000000FF);
	serial = serial == 0x7FFFFFFF ? 2 : serial + 1;
	ui_overlay_picture(serial, picture, 640, 480, 0, 0, 640, 480, 0xFFFFFFFF);

	/* what is going on, low on it, and B to cancel under that */
	if (mode == _join_screen_downloading && browser_screen.join_preview)
	{
		/* (debug.join_screen's: a download of 29 MB that loops) */
		done = (float)((system_milliseconds() - browser_screen.join_preview_time) % 12000) / 12000.0f;
		snprintf(title, sizeof(title), "Downloading %s.map", browser_screen.offer_display);
		snprintf(detail, sizeof(detail), "%.1f of %.1f MB", done * 29.0f, 29.0f);
	}
	else if (mode == _join_screen_downloading)
		download_words(title, sizeof(title), detail, sizeof(detail), &done);
	else
	{
		snprintf(title, sizeof(title), "Connecting to %s", browser_screen.connecting_name);
		detail[0] = 0;
	}
	ui_overlay_text_glow(UI_FONT_MENU, 15.0f, 320, 384, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90, title);
	if (mode == _join_screen_downloading)
	{
		float bar_x = 190, bar_width = 260;
		char percent[16];

		ui_overlay_rect(bar_x, 408, bar_width, 6, 3, 0x0A1E44C0);
		if (done > 0.0f)
			ui_overlay_gradient(bar_x, 408, bar_width * (done < 1.0f ? done : 1.0f), 6, 3, 0x8FC4FFFF, 0x2A62C8FF);
		ui_overlay_outline(bar_x, 408, bar_width, 6, 3, 1.0f, 0x4F9DFFC0);
		snprintf(percent, sizeof(percent), "%d%%", (int)(done * 100.0f + 0.5f));
		ui_overlay_text(UI_FONT_MENU, 10.0f, bar_x - 8, 405, UI_ALIGN_RIGHT, COLOR_TEXT, percent);
		ui_overlay_text(UI_FONT_MENU, 10.0f, 320, 420, UI_ALIGN_CENTER, COLOR_TEXT, detail);
	}
	width = prompt_width_sized(UI_BUTTON_B, "=CANCEL", PROMPT_BUTTON, PROMPT_TEXT);
	prompt_sized(UI_BUTTON_B, "=CANCEL", 320 - width / 2, 442, PROMPT_BUTTON, PROMPT_TEXT, TRUE, 436, 470);
}
#endif

void browser_screen_render(
	void)
{
	short page_first, page_count, row;
	float margin = (float)((halo_screen_width() - 640) / 2 + 2);
	struct browser_game const *selected = browser_screen.count && !fold_selected() ?
		&browser_screen.games[browser_screen.selected] : NULL;
	boolean dialog = browser_screen.connect_open || browser_screen.offer != _offer_none ||
		browser_screen.playlist_offer != _playlist_none ||
		browser_screen.password_open;

	/* (what the pointer may press, as this frame draws it) */
	browser_screen.target_count = 0;
	browser_screen.drawn_first = NONE;
	if (!ui_overlay_available() || browser_screen_hidden())
		return;
	/* (the password's on-screen keyboard: the menus' own, with nothing of
	this screen over it) */
	if (browser_screen.password_keyboard && virtual_keyboard_active())
		return;
	/* (the lobby's preview of a game under way, in the list's place) */
	if (lobby_screen_preview_active())
	{
		lobby_screen_render();
		return;
	}

#if !defined(HALO_CONSOLE_NO_LOADING_PICTURE)
	/* (joining, or the map downloading: the join screen in the list's place) */
	{
		short join_mode = join_screen_mode();

		if (join_mode != _join_screen_none)
		{
			draw_join_screen(join_mode, margin);
			return;
		}
		browser_screen.join_screen_up = FALSE;
	}
#endif

	/* the title and the band, over the menus' own background, its
	widescreen margins too */
	draw_header(-margin, 640 + margin);
	ui_overlay_prompt_bar(-margin, 640 + margin, BAR_Y, BAR_BOTTOM);

	/* the views, then the list */
	draw_tabs(dialog);
	ui_overlay_panel(LIST_X, LIST_Y, LIST_WIDTH, LIST_HEAD + ROWS_PER_PAGE * LIST_ROW + 3 + LIST_FOOT, FALSE);
	column_head(COLUMN_NAME, UI_ALIGN_LEFT, "SERVER", browser_screen.sort == SORT_NAME, dialog ? NONE : SORT_NAME);
	column_head(COLUMN_MAP, UI_ALIGN_LEFT, "MAP", browser_screen.sort == SORT_MAP, dialog ? NONE : SORT_MAP);
	column_head(COLUMN_TYPE, UI_ALIGN_LEFT, "TYPE", browser_screen.sort == SORT_TYPE, dialog ? NONE : SORT_TYPE);
	column_head(COLUMN_PLAYERS - (browser_screen.sort == SORT_PLAYERS ? 9 : 0), UI_ALIGN_RIGHT, "PLAYERS",
		browser_screen.sort == SORT_PLAYERS, dialog ? NONE : SORT_PLAYERS);
	column_head(COLUMN_PING - (browser_screen.sort == SORT_PING ? 9 : 0), UI_ALIGN_RIGHT, "PING",
		browser_screen.sort == SORT_PING, dialog ? NONE : SORT_PING);
	page_first = (short)(browser_screen.selected - browser_screen.selected % ROWS_PER_PAGE);
	page_count = (short)MAX(1, (browser_screen.count + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE);
	if (!dialog)
		browser_screen.drawn_first = page_first;
	if (!browser_screen.count)
		draw_empty_list();
	for (row = 0; row < ROWS_PER_PAGE && page_first + row < browser_screen.count; row++)
	{
		if (page_first + row == browser_screen.fold_row)
			draw_fold_row(row, page_first + row == browser_screen.selected && !dialog);
		else
			draw_row(&browser_screen.games[page_first + row], row, page_first + row == browser_screen.selected && !dialog);
	}
	if (!dialog)
		draw_list_footer(selected, page_first, page_count);

	/* the selected game (not under a dialog: its pictures would show through
	it) */
	if (!dialog)
	{
		ui_overlay_panel(LIST_X, DETAIL_Y, LIST_WIDTH, DETAIL_HEIGHT, FALSE);
		if (selected)
			draw_details(selected);
		draw_bar_prompts(selected);
	}
	else
	{
		/* a dialog over the list, shaded, its buttons alone (the bar empties) */
		ui_overlay_layer(1);
		ui_overlay_rect(-margin, BAND_Y + 1, 640 + 2 * margin, BAR_Y - BAND_Y - 2, 0, COLOR_SHADE);
		if (browser_screen.connect_open)
			draw_link_profile();
		else if (browser_screen.offer != _offer_none)
			draw_map_offer();
		else if (browser_screen.password_open)
			draw_password();
		else
			draw_playlist_offer();
		ui_overlay_layer(0);
		return;
	}

	if (browser_screen.connecting && browser_screen.offer == _offer_none)
	{
		char line[160];
		long dots = (long)((system_milliseconds() - browser_screen.connecting_time) / 400 % 4);
		float x;

		ui_overlay_layer(1);
		snprintf(line, sizeof(line), "Connecting to %s%.*s", browser_screen.connecting_name, (int)dots, "...");
		ui_overlay_panel(170, 196, 300, 70, TRUE);
		ui_overlay_text_glow(UI_FONT_MENU, 12.0f, 320, 208, UI_ALIGN_CENTER, 0xFFFFFFFF, 0x3D8BFF90, line);
		x = 320 - prompt_width_sized(UI_BUTTON_B, "=CANCEL", 15.0f, 11.0f) / 2;
		/* (the pointer cancels on the panel's lower half, its prompt's) */
		prompt_sized(UI_BUTTON_B, "=CANCEL", x, 234, 15.0f, 11.0f, TRUE, 230, 266);
		add_target(170, 230, 470, 266, UI_BUTTON_B);
		ui_overlay_layer(0);
	}
}

/* the menus' pointer, each frame while the screen is up (ui_widget.c), in
the menus' 640x480: a click presses the button whose prompt it is on, or
picks the game it is on, or joins that game if it is the one picked; the
wheel steps through the pages of games (a drag on the touchscreen through
the games); the right button is B */
/* whether the list's games take the pointer: drawn, and no panel of a game
being joined or offer over them */
static boolean list_open_to_pointer(
	void)
{
	return browser_screen.drawn_first != NONE && !browser_screen.connect_open && !browser_screen.connecting &&
		!browser_screen.join_preview && browser_screen.offer == _offer_none &&
		browser_screen.playlist_offer == _playlist_none;
}

void browser_screen_pointer(
	struct halo_ui_pointer const *pointer)
{
	short index;

	if (!browser_screen.active)
		return;
	if (lobby_screen_preview_active())
	{
		lobby_screen_pointer(pointer);
		return;
	}
	if (pointer->right_clicks)
		press(_gamepad_analog_button_b);
	/* (positive: away from the player, or a finger moving down: back. The
	wheel moves a page a notch, as the d-pad's left and right; a drag a game
	a step) */
	if (pointer->wheel_steps && !browser_screen.connect_open && browser_screen.offer == _offer_none &&
		browser_screen.playlist_offer == _playlist_none)
		step((short)(-pointer->wheel_steps * (pointer->touch ? 1 : ROWS_PER_PAGE)));
	/* (the mouse moved over a game: chosen, as the menus' rows are; not
	through the panel of a game being joined, and not a touch) */
	if (pointer->moved && !pointer->touch &&
		(pointer->x != browser_screen.pointer_x || pointer->y != browser_screen.pointer_y))
	{
		browser_screen.pointer_x = pointer->x;
		browser_screen.pointer_y = pointer->y;
		if (list_open_to_pointer() && pointer->x >= LIST_X && pointer->x < LIST_X + LIST_WIDTH &&
			pointer->y >= LIST_Y + LIST_HEAD && pointer->y < LIST_Y + LIST_HEAD + ROWS_PER_PAGE * LIST_ROW)
		{
			short game = (short)(browser_screen.drawn_first + (pointer->y - LIST_Y - LIST_HEAD) / LIST_ROW);

			/* (the cursor's sound on a change of the choice, as the menus'
			rows have it) */
			if (game < browser_screen.count && game != browser_screen.selected)
			{
				browser_screen.selected = game;
				ui_play_audio_feedback_sound(SOUND_CURSOR);
			}
		}
	}
	if (!pointer->left_clicks || !browser_screen.active)
		return;
	/* (debug.touch_targets: each tap, as the menus' are logged) */
	if (config_boolean("debug.touch_targets"))
	{
		for (index = 0; index < browser_screen.target_count; index++)
		{
			if (pointer->click_x >= browser_screen.targets[index].x0 && pointer->click_x < browser_screen.targets[index].x1 &&
				pointer->click_y >= browser_screen.targets[index].y0 && pointer->click_y < browser_screen.targets[index].y1)
				break;
		}
		if (index < browser_screen.target_count)
		{
			platform_log("touch targets: Online Games tap at %d,%d hit %s %d [%.0f,%.0f,%.0f,%.0f]", pointer->click_x,
				pointer->click_y, browser_screen.targets[index].sort == NONE ? "button" : "column",
				browser_screen.targets[index].sort == NONE ? browser_screen.targets[index].button :
				browser_screen.targets[index].sort, browser_screen.targets[index].x0, browser_screen.targets[index].y0,
				browser_screen.targets[index].x1, browser_screen.targets[index].y1);
		}
		else
			platform_log("touch targets: Online Games tap at %d,%d hit no button", pointer->click_x, pointer->click_y);
	}
	for (index = 0; index < browser_screen.target_count; index++)
	{
		if (pointer->click_x >= browser_screen.targets[index].x0 && pointer->click_x < browser_screen.targets[index].x1 &&
			pointer->click_y >= browser_screen.targets[index].y0 && pointer->click_y < browser_screen.targets[index].y1)
		{
			if (browser_screen.targets[index].view != NONE)
			{
				if (browser_screen.view != browser_screen.targets[index].view)
					show_view(browser_screen.targets[index].view);
			}
			else if (browser_screen.targets[index].sort == NONE)
				press(browser_screen.targets[index].button);
			else if (browser_screen.sort != browser_screen.targets[index].sort)
			{
				browser_screen.sort = browser_screen.targets[index].sort;
				fetch_games();
			}
			return;
		}
	}
	/* (not through the panel of a game being joined) */
	if (list_open_to_pointer() &&
		pointer->click_x >= LIST_X && pointer->click_x < LIST_X + LIST_WIDTH &&
		pointer->click_y >= LIST_Y + LIST_HEAD && pointer->click_y < LIST_Y + LIST_HEAD + ROWS_PER_PAGE * LIST_ROW)
	{
		short game = (short)(browser_screen.drawn_first + (pointer->click_y - LIST_Y - LIST_HEAD) / LIST_ROW);

		if (game == browser_screen.selected)
			press(_gamepad_analog_button_a);
		else if (game < browser_screen.count)
			browser_screen.selected = game;
	}
}

#endif
