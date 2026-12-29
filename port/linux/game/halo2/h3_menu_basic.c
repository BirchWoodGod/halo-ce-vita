/*
H3_MENU_BASIC.C

Halo 3 mode's front end for a player whose Halo 3 files hold no mainmenu.map
(MCC's Halo 3 ships none; the Xbox 360's front end, h3_menu.c, is drawn from
that map's own screens). With none, this engine's main menu stays up - its
level, ui.map - and over it, in its lobby's place (halo2_mode.c's lobby
hooks: this engine's own menus hidden and not pressed under it), custom games
alone are offered:

- the main screen: HOST GAME, FIND GAME;
- the custom games lobby, this engine's network game under it as under the
  Xbox 360's (h3_net.c): GAME, MAP, the full front end's options (SCORE TO
  WIN - CAPTURES or DETONATIONS -, TIME LIMIT, FRIENDLY FIRE; this port's
  BOTS and BOT SKILL, the settings mpbots.count and mpbots.skill), START GAME
  for its host, the roster; a joined machine sees its host's game and options;
- the maps, from the files themselves: each maps\info\<name>.mapinfo whose
  map is in the folder and is a multiplayer level (its name and description
  as the file gives them, English);
- the games heard on the local network, one joined with A;
- the game list's games of Halo 3 (ONLINE GAMES, where the build has the
  game list), one joined by its invite;
- CONTROLS: this engine's controls page on Halo 3's keys and layout
  (menu_controls.c), where the build has it.

A game picked in another title's game list, or an invite link opened, opens
the lobby on that game (h3_net.c's invite join).

B on the main screen: this engine's own menus, until the game is started
again (as B on the Xbox 360's main menu).
HALO_TEST_H3_MENU="d,a,w,h,...": scripted presses, as h3_menu.c's.

Drawn with the overlay's text where there is one, else in this engine's
interface font.

A console whose port's own screens pick the game (HALO_CONSOLE_GAME_PICKER,
halo_console_features.h) has this front end whatever its files hold - the
Xbox 360's is not in its build -, and with it:

- B on the main screen asks the port for its picker (launcher_restart_to_setup)
  in place of this engine's menus, which are another game's there;
- a level the port says cannot be started (console_level_refused: sent by
  another version, or without the map it was made from) is listed dimmed with
  the port's reason, and is not chosen;
- CAMPAIGN, a dimmed row with the port's words for a campaign none of whose
  missions are on the console.
*/

#include "halo_console_features.h"
#include "halo_port_features.h"
#include "cseries.h"
#include "h3_level.h"
#include "h3_net.h"
#include "halo2_mode.h"
#include "mpbots.h"
#include "h3_menu_basic_look.h"
#include "game/game.h"
#include "input/input.h"
#include "interface/interface.h"
#include "interface/ui_widget.h"
#include "text/draw_string.h"
#include "rasterizer/rasterizer.h"
#include "../../src/ui_overlay.h"
#if defined(HALO_GAME_BROWSER)
#include "../../src/browser.h"
#include "titles.h"
#endif

#ifndef _WIN32
#include <dirent.h>
#else
#include "cseries_windows.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

boolean h3_menu_basic_active(void);
boolean h3_menu_basic_shown(void);
void h3_menu_basic_update(void);
int h3_menu_basic_draw(void const *bounds);
char const *h3_menu_basic_map_title(char const *file);
unsigned char const *h3_menu_basic_map_picture(char const *file, int *width, int *height, int *serial);

#if defined(HALO_GXM_NULL)

boolean h3_menu_basic_active(void) { return FALSE; }
boolean h3_menu_basic_shown(void) { return FALSE; }
void h3_menu_basic_update(void) {}
int h3_menu_basic_draw(void const *bounds) { (void)bounds; return FALSE; }
char const *h3_menu_basic_map_title(char const *file) { (void)file; return NULL; }
unsigned char const *h3_menu_basic_map_picture(char const *file, int *width, int *height, int *serial) { (void)file; *width = *height = *serial = 0; return NULL; }

#else

void platform_log(char const *format, ...);
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
unsigned long system_milliseconds(void);
boolean halo3_mode_active(void);
boolean h3_menu_wanted(void);
boolean halo3_mode_without_ui_map(void);
boolean halo2_mode_join_invite(char const *link, int open);
void draw_quad(rectangle2d *rectangle, pixel32 color);
const char *config_string(char const *name);
int config_write_string(char const *name, char const *value);

#ifdef HALO_CONSOLE_GAME_PICKER
#define BASIC_GAME_PICKER 1
int launcher_restart_to_setup(void);
int console_level_refused(int title, char const *level, char *why, unsigned long why_size);
int console_level_without_map(int title, int index, char *level, unsigned long level_size, char *name, unsigned long name_size);
char const *console_campaign_missing_words(void);
#ifdef HALO_CONSOLE_LEVELS_CLOSED
int console_level_closed(int title, char const *level, int campaign, char *why, unsigned long why_size);
#endif
#else
#define BASIC_GAME_PICKER 0
#endif

enum
{
	_basic_screen_main,
	_basic_screen_lobby,
	_basic_screen_maps,
	_basic_screen_browser,
	_basic_screen_online,
	NUMBER_OF_BASIC_SCREENS,

	_basic_up = 0,
	_basic_down,
	_basic_left,
	_basic_right,
	_basic_accept,
	_basic_back,
	NUMBER_OF_BASIC_INPUTS,

	_basic_main_host = 0,
	_basic_main_find,
	_basic_main_online,
	_basic_main_controls,
	_basic_main_campaign,
	NUMBER_OF_BASIC_MAIN_ROWS,

	_basic_lobby_game = 0,
	_basic_lobby_map,
	_basic_lobby_score,
	_basic_lobby_time_limit,
	_basic_lobby_friendly_fire,
	_basic_lobby_bots,
	_basic_lobby_bot_skill,
	_basic_lobby_start,
	NUMBER_OF_BASIC_LOBBY_ROWS,

	BASIC_MAXIMUM_MAPS = 64,
	BASIC_LISTED_GAMES = 9,
	BASIC_ONLINE_GAMES = 32,
	BASIC_ROWS_SHOWN = 12,
	BASIC_REPEAT_FIRST_MS = 400,
	BASIC_REPEAT_MS = 120,
	BASIC_STICK_PUSH = 20000,
	BASIC_STICK_LET_GO = 12000,
};

/* the games offered: this engine's variant of that name set on the host's server (h3_net.c), with the score choices of
the full front end's OPTIONS (h3_menu_net.inc's h3o_scores: Slayer kills, Oddball and King seconds held, captures,
detonations) and Halo 3's built-in variant's score to win first */
enum { BASIC_SCORES = 14 };
static long const basic_kills[BASIC_SCORES] = { 5, 10, 15, 20, 25, 30, 40, 50, 75, 100, 150, 200, 250, 0 };
static long const basic_counts[BASIC_SCORES] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0 };
static long const basic_points[BASIC_SCORES] = { 25, 50, 75, 100, 150, 200, 250, 300, 500, 0 };
/* (Infection ends by its rounds, not its score: the one value is the variant's own) */
static long const basic_infection[BASIC_SCORES] = { 1000, 0 };
static struct
{
	char const *label;
	char const *variant;
	boolean teams;
	char const *score_label;
	long const *scores;
	long score;
} const basic_games[] =
{
	{ "SLAYER", "slayer", FALSE, "SCORE TO WIN", basic_kills, 25 },
	{ "TEAM SLAYER", "team_slayer", TRUE, "SCORE TO WIN", basic_kills, 50 },
	{ "CAPTURE THE FLAG", "ctf", TRUE, "CAPTURES TO WIN", basic_counts, 3 },
	{ "ODDBALL", "oddball", FALSE, "SCORE TO WIN", basic_points, 50 },
	{ "TEAM ODDBALL", "team_oddball", TRUE, "SCORE TO WIN", basic_points, 100 },
	{ "KING OF THE HILL", "king", FALSE, "SCORE TO WIN", basic_points, 100 },
	{ "TEAM KING", "team_king", TRUE, "SCORE TO WIN", basic_points, 150 },
	{ "ASSAULT", "bomb", TRUE, "DETONATIONS TO WIN", basic_counts, 3 },
	{ "TERRITORIES", "territories", TRUE, "SCORE TO WIN", basic_points, 300 },
	{ "JUGGERNAUT", "juggernaut", FALSE, "SCORE TO WIN", basic_counts, 10 },
	{ "INFECTION", "infection", TRUE, "SCORE TO WIN", basic_infection, 1000 },
	{ "VIP", "vip", TRUE, "SCORE TO WIN", basic_counts, 10 },
};
#define BASIC_GAMES 12
/* (TIME LIMIT's minutes, 0 no limit; BOT SKILL's names, mpbots.skill's) */
static short const basic_time_limits[] = { 0, 1, 2, 3, 4, 5, 8, 10, 15, 20, 25, 30, 45, 60 };
static char const *const basic_skills[] = { "easy", "normal", "heroic", "legendary" };

/* a game of the game list (ONLINE GAMES' row) */
struct basic_online
{
	char invite[80];
	char name[40];
	char map[48];
	short players, maximum;
	boolean closed;
	/* (its files' tag, "MCC" or "360", and when they are not this copy's,
	the line saying so: browser.h's browser_files_differ) */
	char files[8];
	char files_differ[96];
	/* (or, with those files here too under their own pick, that pick, which
	the join starts again in, and its line: browser.h's browser_files_switch) */
	char files_pick[16];
	char files_switch[48];
};

struct basic_map
{
	char file[32];
	char title[100];         /* UTF-8, at most 32 characters of the file's */
	char description[400];   /* UTF-8, at most 128 */
	char refused[160];       /* (a console's picker) why it cannot be started, in the port's words; none: it can */
};

static struct
{
	boolean looked, without_menu_map;
	boolean maps_read;
	boolean on;               /* shown this frame: this engine's main menu up, the front end wanted */
	boolean declined;         /* B on the main screen: this engine's menus till the game is started again */
	short screen;
	short focus[NUMBER_OF_BASIC_SCREENS];
	short game, map;
	/* the options: each game's score to win (0: not chosen yet, its default) */
	long score[BASIC_GAMES];
	short time_limit;
	boolean no_friendly_fire;
	struct basic_map maps[BASIC_MAXIMUM_MAPS];
	short map_count;
	struct h3_net_listed listed[BASIC_LISTED_GAMES];
	long listed_count;
	struct basic_online online[BASIC_ONLINE_GAMES];
	long online_count;
	unsigned long online_at;
	boolean held[NUMBER_OF_BASIC_INPUTS];
	unsigned long next_repeat[NUMBER_OF_BASIC_INPUTS];
	boolean pushed[NUMBER_OF_BASIC_INPUTS];
	unsigned long shown_at;
	char note[160];
	unsigned long note_at;
} basic;

/* ---------- private code: the maps */

static long utf8_put(char *out, long at, long size, unsigned long c)
{
	if (c < 0x80 && at + 1 < size)
		out[at++] = (char)c;
	else if (c >= 0x80 && c < 0x800 && at + 2 < size)
	{
		out[at++] = (char)(0xC0 | (c >> 6));
		out[at++] = (char)(0x80 | (c & 0x3F));
	}
	else if (c >= 0x800 && at + 3 < size)
	{
		out[at++] = (char)(0xE0 | (c >> 12));
		out[at++] = (char)(0x80 | ((c >> 6) & 0x3F));
		out[at++] = (char)(0x80 | (c & 0x3F));
	}
	return at;
}

/* big-endian UTF-16 (at most `most` characters, to its zero) as UTF-8 */
static void utf8_of_be16(unsigned char const *in, long most, char *out, long size)
{
	long k, at = 0;

	for (k = 0; k < most; k++)
	{
		unsigned long c = ((unsigned long)in[2 * k] << 8) | in[2 * k + 1];

		if (!c)
			break;
		/* (a line break in a description: a space) */
		at = utf8_put(out, at, size, c == '\r' || c == '\n' ? ' ' : c);
	}
	out[at] = 0;
}

static void utf8_of_wide(wchar_t const *in, long most, char *out, long size)
{
	long k, at = 0;

	for (k = 0; k < most && in[k]; k++)
		at = utf8_put(out, at, size, (unsigned long)in[k] & 0xFFFF);
	out[at] = 0;
}

/* a map of the info folder (suffix ".mapinfo"), or of the maps folder itself (".map": a copy of the files without
their info folder): listed if its .map is one of Halo 3's multiplayer levels here. Its .mapinfo (the same file on the
Xbox 360's disc and in MCC: big-endian, 'levl' at 0x30) names it in English at 0x44, 32 characters, and describes it
at 0x344, 128; without one, the name the game shows for it */
static void map_found(char const *file_name, char const *suffix)
{
	size_t length = strlen(file_name), suffix_length = strlen(suffix);
	struct basic_map *map;
	char path[300];
	unsigned char data[0x444];
	FILE *file;

	if (length <= suffix_length || length - suffix_length >= sizeof(map->file) ||
		_stricmp(file_name + length - suffix_length, suffix) || basic.map_count >= BASIC_MAXIMUM_MAPS)
	{
		return;
	}
	map = &basic.maps[basic.map_count];
	memset(map, 0, sizeof(*map));
	memcpy(map->file, file_name, length - suffix_length);
	if (!halo2_mode_multiplayer_map(map->file))
		return;
	snprintf(map->title, sizeof(map->title), "%s", map->file);
	{
		/* (MCC's three newer levels' files hold "$..." placeholders, not names: the names MCC shows; and the
		names of the Xbox 360's and MCC's multiplayer maps, for files with no info folder) */
		static char const *const named[][2] =
		{
			{ "s3d_edge", "Edge" }, { "s3d_turf", "Icebox" }, { "s3d_waterfall", "Waterfall" },
			{ "armory", "Rat's Nest" }, { "bunkerworld", "Standoff" }, { "chill", "Narrows" },
			{ "chillout", "Cold Storage" }, { "construct", "Construct" }, { "cyberdyne", "The Pit" },
			{ "deadlock", "High Ground" }, { "descent", "Assembly" }, { "docks", "Longshore" },
			{ "fortress", "Citadel" }, { "ghosttown", "Ghost Town" }, { "guardian", "Guardian" },
			{ "isolation", "Isolation" }, { "lockout", "Blackout" }, { "midship", "Heretic" },
			{ "riverworld", "Valhalla" }, { "salvation", "Epitaph" }, { "sandbox", "Sandbox" },
			{ "shrine", "Sandtrap" }, { "sidewinder", "Avalanche" }, { "snowbound", "Snowbound" },
			{ "spacecamp", "Orbital" }, { "warehouse", "Foundry" }, { "zanzibar", "Last Resort" }
		};
		short n;

		for (n = 0; n < (short)NUMBEROF(named); n++)
			if (!_stricmp(named[n][0], map->file))
				snprintf(map->title, sizeof(map->title), "%s", named[n][1]);
	}
	snprintf(path, sizeof(path), "%sinfo\\%s.mapinfo", H3_MAPS_FOLDER, map->file);
	if ((file = fopen(path, "rb")) != NULL)
	{
		if (fread(data, 1, sizeof(data), file) == sizeof(data) && !memcmp(data + 0x30, "levl", 4))
		{
			/* (a name left as its "$..." placeholder, as some of MCC's files have it: the file's name, no description) */
			if ((data[0x44] || data[0x45]) && !(data[0x44] == 0 && data[0x45] == '$'))
			{
				utf8_of_be16(data + 0x44, 0x20, map->title, sizeof(map->title));
				utf8_of_be16(data + 0x344, 0x80, map->description, sizeof(map->description));
			}
		}
		fclose(file);
	}
	basic.map_count++;
}

static int map_compare(void const *a, void const *b)
{
	return _stricmp(((struct basic_map const *)a)->title, ((struct basic_map const *)b)->title);
}

/* each file of a folder of Halo 3's files (folder: its game path, ending in a separator) with suffix, map_found */
static void maps_list(char const *folder, char const *suffix)
{
#ifdef _WIN32
	/* (the port's FindFirstFileA takes the game's path and finds its folder itself, xbox_files.c: never a host path;
	its handle closed with CloseHandle, the XDK's FindClose) */
	char pattern[300];
	WIN32_FIND_DATAA data;
	HANDLE find;

	snprintf(pattern, sizeof(pattern), "%s*%s", folder, suffix);
	if ((find = FindFirstFileA(pattern, &data)) != INVALID_HANDLE_VALUE)
	{
		do
			map_found(data.cFileName, suffix);
		while (FindNextFileA(find, &data));
		CloseHandle(find);
	}
#else
	char host[1024];
	DIR *directory;
	struct dirent *entry;

	platform_translate_path(folder, host, sizeof(host));
	directory = opendir(host);
	while (directory && (entry = readdir(directory)) != NULL)
		map_found(entry->d_name, suffix);
	if (directory)
		closedir(directory);
#endif
}

/* whether the Halo 3 files' folder has a folder of that name (info, fonts, images) */
static boolean maps_folder_has(char const *name)
{
	char path[300];

#ifdef _WIN32
	{
		/* (any file in it, through the port's FindFirstFileA as maps_list's) */
		WIN32_FIND_DATAA data;
		HANDLE find;

		snprintf(path, sizeof(path), "%s%s\\*", H3_MAPS_FOLDER, name);
		if ((find = FindFirstFileA(path, &data)) == INVALID_HANDLE_VALUE)
			return FALSE;
		CloseHandle(find);
		return TRUE;
	}
#else
	snprintf(path, sizeof(path), "%s%s", H3_MAPS_FOLDER, name);
	{
		char host[1024];
		DIR *directory;

		platform_translate_path(path, host, sizeof(host));
		if ((directory = opendir(host)) == NULL)
			return FALSE;
		closedir(directory);
		return TRUE;
	}
#endif
}

static short map_of_file(char const *name);

static void maps_read(void)
{
	boolean named_by_files = FALSE;
	short k;

	if (basic.maps_read)
		return;
	basic.maps_read = TRUE;
	basic.map_count = 0;
	maps_list(H3_MAPS_FOLDER "info\\", ".mapinfo");
	/* (files copied without their info folder: the maps themselves, by their names) */
	if (!basic.map_count)
	{
		named_by_files = TRUE;
		maps_list(H3_MAPS_FOLDER, ".map");
		platform_log("h3 menu: the Halo 3 files have no maps\\info%s%s: the maps listed by their files%s",
			maps_folder_has("fonts") ? "" : ", no fonts", maps_folder_has("images") ? "" : ", no images",
			maps_folder_has("fonts") && maps_folder_has("images") ? "" :
			" (without fonts, this engine's font; without images, no map pictures)");
	}
#if BASIC_GAME_PICKER
	/* (the port's word on each level, and the levels sent to it whose map is not in the files: listed, not started) */
	for (k = 0; k < basic.map_count; k++)
	{
		if (!console_level_refused(3, basic.maps[k].file, basic.maps[k].refused, sizeof(basic.maps[k].refused)))
			basic.maps[k].refused[0] = 0;
	}
#ifdef HALO_CONSOLE_LEVELS_CLOSED
	/* (and the levels the console's build keeps closed and unlisted: off the list) */
	{
		short kept = 0;

		for (k = 0; k < basic.map_count; k++)
		{
			if (console_level_closed(3, basic.maps[k].file, 0, NULL, 0) == 2)
			{
				platform_log("h3 menu: basic: %s left off the map list (closed in this build)", basic.maps[k].file);
				continue;
			}
			if (kept != k)
				basic.maps[kept] = basic.maps[k];
			kept++;
		}
		basic.map_count = kept;
	}
#endif
	for (k = 0; basic.map_count < BASIC_MAXIMUM_MAPS; k++)
	{
		struct basic_map *map = &basic.maps[basic.map_count];

		memset(map, 0, sizeof(*map));
		if (!console_level_without_map(3, k, map->file, sizeof(map->file), map->title, sizeof(map->title)))
			break;
		if (map_of_file(map->file) != NONE)
			continue;
#ifdef HALO_CONSOLE_LEVELS_CLOSED
		if (console_level_closed(3, map->file, 0, NULL, 0) == 2)
			continue;
#endif
		if (!console_level_refused(3, map->file, map->refused, sizeof(map->refused)))
			continue;
		basic.map_count++;
	}
#endif
	qsort(basic.maps, (size_t)basic.map_count, sizeof(basic.maps[0]), map_compare);
	/* (the lobby's first map: Valhalla where it is there, as a new lobby's on the Xbox 360 is its own first; never one
	that cannot be started) */
	basic.map = NONE;
	for (k = 0; k < basic.map_count; k++)
	{
		if (basic.maps[k].refused[0])
			continue;
		if (basic.map == NONE || !strcmp(basic.maps[k].file, "riverworld"))
			basic.map = k;
	}
	platform_log("h3 menu: the basic front end: %d multiplayer maps named by %s", (int)basic.map_count,
		named_by_files ? "their files" : "maps\\info");
}

static short map_of_file(char const *name)
{
	char const *file = name ? strrchr(name, '\\') : NULL;
	short k;

	for (k = 0; name && k < basic.map_count; k++)
	{
		if (!_stricmp(basic.maps[k].file, file ? file + 1 : name))
			return k;
	}
	return NONE;
}

/* ---------- public code: a map's name and picture for this engine's lobby (browser_screen.c)

After a game started outside Halo 3's front end (a split screen game this engine's lobby made) the lobby's card
named the map by its file, "CYBERDYNE", on a plain card. Its name is the menus' (maps\info's, else the names
above) and its picture the one Halo 3's loading screen and pause show, maps\images\m_<file>.blf (a JPEG in its
"mapi" chunk: size at 0x40, data at 0x44), read once a map */

#if defined(HALO_GAME_BROWSER)
unsigned char *posix_ui_image_decode(const unsigned char *data, int size, int *width, int *height);
void posix_ui_image_free(unsigned char *pixels);
char const *h3_maps_directory_of(char const *name);
#endif

char const *h3_menu_basic_map_title(char const *file)
{
	short k;

	if (!halo3_mode_active() || !file || !file[0])
		return NULL;
	maps_read();
	k = map_of_file(file);
	return k != NONE ? basic.maps[k].title : NULL;
}

unsigned char const *h3_menu_basic_map_picture(char const *file, int *width, int *height, int *serial)
{
#if defined(HALO_GAME_BROWSER)
	static struct
	{
		char file[32];
		unsigned char *pixels;
		int width, height, serial;
	} picture;
	static int serials;

	*width = *height = *serial = 0;
	if (!halo3_mode_active() || !file || !file[0] || strlen(file) >= sizeof(picture.file) || map_of_file(file) == NONE)
		return NULL;
	if (_stricmp(picture.file, file))
	{
		char path[512];
		unsigned char header[0x44], *data = NULL;
		unsigned long size;
		FILE *in;

		if (picture.pixels)
			posix_ui_image_free(picture.pixels);
		memset(&picture, 0, sizeof(picture));
		snprintf(picture.file, sizeof(picture.file), "%s", file);
		snprintf(path, sizeof(path), "%simages\\m_%s.blf", h3_maps_directory_of(file), file);
		if ((in = fopen(path, "rb")) != NULL)
		{
			if (fread(header, 1, sizeof(header), in) == sizeof(header) && !memcmp(header + 0x30, "mapi", 4) &&
				(size = ((unsigned long)header[0x40] << 24) | ((unsigned long)header[0x41] << 16) |
				((unsigned long)header[0x42] << 8) | header[0x43]) > 0 && size < (4UL << 20) &&
				(data = malloc(size)) != NULL && fread(data, 1, size, in) == size)
			{
				picture.pixels = posix_ui_image_decode(data, (int)size, &picture.width, &picture.height);
			}
			fclose(in);
		}
		/* (this engine's free halts on NULL: none read without the file) */
		if (data)
			free(data);
		if (picture.pixels && (picture.width <= 0 || picture.height <= 0 || picture.width > 2048 || picture.height > 2048))
		{
			posix_ui_image_free(picture.pixels);
			picture.pixels = NULL;
		}
		/* (a serial of its own for each picture read, ui_overlay_picture's) */
		picture.serial = 0x48330000 + (++serials & 0xFFFF);
		platform_log("h3 menu: the lobby's picture of %s: %dx%d%s", file, picture.width, picture.height,
			picture.pixels ? "" : " (none)");
	}
	if (!picture.pixels)
		return NULL;
	*width = picture.width;
	*height = picture.height;
	*serial = picture.serial;
	return picture.pixels;
#else
	(void)file;
	*width = *height = *serial = 0;
	return NULL;
#endif
}

/* ---------- private code: the game list */

/* whether this build lists the game list's games */
static boolean online_offered(void)
{
#if defined(HALO_GAME_BROWSER)
	return TRUE;
#else
	return FALSE;
#endif
}

/* ONLINE GAMES' rows, each second: the game list's games this copy plays as its own title - Halo 3's -, as Halo 2
mode's front end lists Halo 2's */
static void online_fill(void)
{
#if defined(HALO_GAME_BROWSER)
	static struct browser_game games[BROWSER_MAXIMUM_GAMES];
	unsigned long now = system_milliseconds();
	int count, k;

	if (basic.online_at && now - basic.online_at < 1000)
		return;
	basic.online_at = now | 1;
	basic.online_count = 0;
	count = browser_get_games(games, BROWSER_MAXIMUM_GAMES);
	for (k = 0; k < count && basic.online_count < BASIC_ONLINE_GAMES; k++)
	{
		struct basic_online *row = &basic.online[basic.online_count];
		short map;
		long c;

		if ((games[k].version & TITLES_CLOSED_VERSION) || !browser_game_shown(&games[k]) ||
			!halo2_mode_multiplayer_map(games[k].map))
			continue;
		memset(row, 0, sizeof(*row));
		snprintf(row->invite, sizeof(row->invite), "%s", games[k].invite);
		for (c = 0; c < (long)sizeof(row->name) - 1 && c < BROWSER_NAME_LENGTH && games[k].name[c]; c++)
			row->name[c] = games[k].name[c] >= 32 && games[k].name[c] < 127 ? (char)games[k].name[c] : '?';
		map = map_of_file(games[k].map);
		snprintf(row->map, sizeof(row->map), "%s", map != NONE ? basic.maps[map].title : games[k].map);
		row->players = games[k].players;
		row->maximum = games[k].maximum_players;
		row->closed = games[k].joins_locked || games[k].locked;
		snprintf(row->files, sizeof(row->files), "%s", browser_files_tag(games[k].files) ? browser_files_tag(games[k].files) : "");
		browser_files_differ(&games[k], TITLE_HALO3, row->files_differ, (int)sizeof(row->files_differ));
		{
			char const *pick = browser_files_switch(&games[k], TITLE_HALO3, row->files_switch, (int)sizeof(row->files_switch));

			snprintf(row->files_pick, sizeof(row->files_pick), "%s", pick ? pick : "");
		}
		basic.online_count++;
	}
#else
	basic.online_count = 0;
#endif
}

/* ---------- private code: the lobby */

static void lobby_game(struct h3_net_game *out)
{
	memset(out, 0, sizeof(*out));
	if (basic.map >= 0 && basic.map < basic.map_count)
		snprintf(out->map, sizeof(out->map), "levels\\multi\\%s\\%s", basic.maps[basic.map].file, basic.maps[basic.map].file);
	snprintf(out->variant, sizeof(out->variant), "%s", basic_games[basic.game].variant);
	out->teams = basic_games[basic.game].teams;
	out->score_to_win = basic.score[basic.game] ? basic.score[basic.game] : basic_games[basic.game].score;
	out->time_limit = basic.time_limit;
	out->no_friendly_fire = basic.no_friendly_fire;
}

static short skill_index(void)
{
	char const *skill = config_string("mpbots.skill");
	short k;

	for (k = 0; skill && k < (short)NUMBEROF(basic_skills); k++)
		if (!strcmp(skill, basic_skills[k]))
			return k;
	return 1;
}

/* a lobby row's value one choice on (delta 1) or back (-1), the host's; TRUE if the row has values */
static boolean option_change(short row, short delta)
{
	struct h3_net_game game;
	short k, count;

	switch (row)
	{
	case _basic_lobby_game:
		basic.game = (short)((basic.game + delta + BASIC_GAMES) % BASIC_GAMES);
		break;
	case _basic_lobby_score:
	{
		long const *scores = basic_games[basic.game].scores;
		long now = basic.score[basic.game] ? basic.score[basic.game] : basic_games[basic.game].score;

		for (count = 0; count < BASIC_SCORES && scores[count]; count++)
			;
		for (k = 0; k < count && scores[k] != now; k++)
			;
		k = (short)(k >= count ? 0 : (k + delta + count) % count);
		basic.score[basic.game] = scores[k];
		break;
	}
	case _basic_lobby_time_limit:
		count = (short)NUMBEROF(basic_time_limits);
		for (k = 0; k < count && basic_time_limits[k] != basic.time_limit; k++)
			;
		k = (short)(k >= count ? 0 : (k + delta + count) % count);
		basic.time_limit = basic_time_limits[k];
		break;
	case _basic_lobby_friendly_fire:
		basic.no_friendly_fire = (boolean)!basic.no_friendly_fire;
		break;
	case _basic_lobby_bots:
	{
		/* (from none to the most the build lets join: MPBOTS_WANTED_MOST, a handheld's fewer) */
#ifdef MPBOTS_WANTED_MOST
		long const most = MPBOTS_WANTED_MOST;
#else
		long const most = MPBOTS_MAXIMUM;
#endif
		long bots = (mpbots_wanted_count() + delta + most + 1) % (most + 1);
		char text[8];

		snprintf(text, sizeof(text), "%ld", bots);
		platform_log("h3 menu: basic: bots %ld (%s)", bots, config_write_string("mpbots.count", text) ? "written" : "not written");
		break;
	}
	case _basic_lobby_bot_skill:
		k = (short)((skill_index() + delta + (short)NUMBEROF(basic_skills)) % (short)NUMBEROF(basic_skills));
		platform_log("h3 menu: basic: bot skill %s (%s)", basic_skills[k], config_write_string("mpbots.skill", basic_skills[k]) ?
			"written" : "not written");
		break;
	default:
		return FALSE;
	}
	lobby_game(&game);
	h3_net_set_game(&game);
	platform_log("h3 menu: basic: %s, score to win %ld, time limit %d, friendly fire %s", game.variant, game.score_to_win,
		(int)game.time_limit, game.no_friendly_fire ? "off" : "on");
	return TRUE;
}

static void note(char const *text)
{
	snprintf(basic.note, sizeof(basic.note), "%s", text);
	basic.note_at = system_milliseconds();
}

static void screen_open(short screen)
{
	basic.screen = screen;
	if (screen == _basic_screen_maps)
		basic.focus[screen] = (short)(basic.map != NONE ? basic.map : 0);
	else if (screen == _basic_screen_lobby)
		basic.focus[screen] = h3_net_mode() == H3_NET_JOINED ? 0 : _basic_lobby_start;
	else if (screen == _basic_screen_browser)
		basic.focus[screen] = 0;
}

/* this engine's controls page (menu_controls.c), where the build has it: Halo 3's keys and layout */
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_CONTROLS)
#define BASIC_CONTROLS_PAGE 1
boolean menu_controls_open(int game, int device, boolean mouse_settings);
boolean menu_controls_up(void);
#else
#define BASIC_CONTROLS_PAGE 0
#endif

/* the main screen's row at a place: ONLINE GAMES only where it is offered, CONTROLS after it where the build has the
page, then a console's CAMPAIGN */
static short main_row(short place)
{
	if (place >= _basic_main_online && !online_offered())
		place++;
	if (place >= _basic_main_controls && !BASIC_CONTROLS_PAGE)
		place++;
	return place;
}

/* (a console's picker) why the main screen's CAMPAIGN is not opened: the port's words */
static char const *campaign_refused(void)
{
#if BASIC_GAME_PICKER
	return console_campaign_missing_words();
#else
	return "";
#endif
}

static short row_count(void)
{
	switch (basic.screen)
	{
	case _basic_screen_main: return (short)(_basic_main_online + (online_offered() ? 1 : 0) + BASIC_CONTROLS_PAGE + BASIC_GAME_PICKER);
	case _basic_screen_lobby: return h3_net_mode() == H3_NET_JOINED ? 0 : NUMBER_OF_BASIC_LOBBY_ROWS;
	case _basic_screen_maps: return basic.map_count;
	case _basic_screen_browser: return (short)basic.listed_count;
	case _basic_screen_online: return (short)basic.online_count;
	}
	return 0;
}

static void basic_accept(void)
{
	short focus = basic.focus[basic.screen];
	struct h3_net_game game;

	switch (basic.screen)
	{
	case _basic_screen_main:
		focus = main_row(focus);
#if BASIC_CONTROLS_PAGE
		if (focus == _basic_main_controls)
		{
			platform_log("h3 menu: basic: CONTROLS: the controls page, Halo 3's (%s)",
				menu_controls_open(3, -1, FALSE) ? "opened" : "not available");
			break;
		}
#endif
		if (focus == _basic_main_campaign)
		{
			note(campaign_refused());
			break;
		}
		if (focus == _basic_main_host)
		{
			if (basic.map == NONE)
			{
				/* (none that can be started: the first one's reason, where the port gave one) */
				note(basic.map_count ? basic.maps[0].refused : "No Halo 3 multiplayer maps were found.");
				break;
			}
			lobby_game(&game);
			if (!h3_net_host(H3_NET_SYSTEM_LINK, &game))
			{
				note("The game could not be hosted.");
				break;
			}
			platform_log("h3 menu: basic: HOST GAME: %s on %s", game.variant, game.map);
			screen_open(_basic_screen_lobby);
		}
		else if (focus == _basic_main_find)
		{
			h3_net_search(TRUE);
			platform_log("h3 menu: basic: FIND GAME");
			screen_open(_basic_screen_browser);
		}
		else
		{
			basic.online_at = 0;
			platform_log("h3 menu: basic: ONLINE GAMES");
			screen_open(_basic_screen_online);
		}
		break;
	case _basic_screen_lobby:
		if (h3_net_mode() == H3_NET_JOINED || option_change(focus, 1))
			break;
		if (focus == _basic_lobby_map)
			screen_open(_basic_screen_maps);
		else if (focus == _basic_lobby_start)
		{
			lobby_game(&game);
			h3_net_set_game(&game);
			if (h3_net_start())
				platform_log("h3 menu: basic: START GAME: %s on %s", game.variant, game.map);
		}
		break;
	case _basic_screen_maps:
		if (focus >= 0 && focus < basic.map_count && basic.maps[focus].refused[0])
		{
			note(basic.maps[focus].refused);
			break;
		}
		if (focus >= 0 && focus < basic.map_count)
		{
			basic.map = focus;
			lobby_game(&game);
			h3_net_set_game(&game);
			platform_log("h3 menu: basic: map %s", basic.maps[basic.map].file);
		}
		basic.screen = _basic_screen_lobby;
		break;
	case _basic_screen_browser:
		if (focus < 0 || focus >= basic.listed_count)
			break;
		if (!basic.listed[focus].compatible || !basic.listed[focus].open)
		{
			note(basic.listed[focus].open ? "That game is another version's." : "That game is closed.");
			break;
		}
		if (map_of_file(basic.listed[focus].map) == NONE)
		{
			note("That game's map isn't in your Halo 3 files.");
			break;
		}
		if (h3_net_join(focus))
		{
			platform_log("h3 menu: basic: joining \"%s\"", basic.listed[focus].leader);
			screen_open(_basic_screen_lobby);
		}
		break;
	case _basic_screen_online:
		if (focus < 0 || focus >= basic.online_count)
			break;
		if (basic.online[focus].closed)
		{
			note("That game takes no new players now.");
			break;
		}
		if (basic.online[focus].files_differ[0])
		{
			note(basic.online[focus].files_differ);
			break;
		}
		/* (on the other set of Halo 3's files, which this copy has too: started
		again in that set's pick, which joins it) */
		if (basic.online[focus].files_pick[0])
		{
			platform_log("h3 menu: basic: joining the listed game \"%s\" with the %s pick", basic.online[focus].name,
				basic.online[focus].files_pick);
			note(basic.online[focus].files_switch);
			if (!halo2_mode_switch_to_files(basic.online[focus].files_pick, basic.online[focus].invite, 0))
				note("That game could not be joined.");
			break;
		}
		/* (joined by its invite, as one picked in another title's list: the lobby opens once the join has begun) */
		platform_log("h3 menu: basic: joining the listed game \"%s\"", basic.online[focus].name);
		if (!halo2_mode_join_invite(basic.online[focus].invite, 0))
			note("That game could not be joined.");
		else
			note("Joining the game...");
		break;
	}
}

static void back(void)
{
	switch (basic.screen)
	{
	case _basic_screen_main:
#if BASIC_GAME_PICKER
		/* (this engine's menus are another game's on a console that picks the game on its port's screen: that
		screen, the game started again on it) */
		platform_log("h3 menu: basic: B: the console's game picker");
		if (!launcher_restart_to_setup())
			note("The list of games could not be opened.");
		break;
#endif
		/* (no ui.map: this engine's main menu has nothing of its own to show, halo2_mode.c - B stays here) */
		if (halo3_mode_without_ui_map())
		{
			platform_log("h3 menu: basic: B: no ui.map, no other menus to go back to");
			break;
		}
		basic.declined = TRUE;
		platform_log("h3 menu: basic: B: this engine's menus");
		break;
	case _basic_screen_lobby:
		h3_net_leave("B in the lobby");
		screen_open(_basic_screen_main);
		break;
	case _basic_screen_maps:
		basic.screen = _basic_screen_lobby;
		break;
	case _basic_screen_browser:
		h3_net_search(FALSE);
		screen_open(_basic_screen_main);
		break;
	case _basic_screen_online:
		screen_open(_basic_screen_main);
		break;
	}
}

/* ---------- private code: the buttons */

static boolean stick_toward(short input, short value, int sign)
{
	long along = sign * (long)value;

	basic.pushed[input] = along > BASIC_STICK_PUSH || (basic.pushed[input] && along > BASIC_STICK_LET_GO);
	return basic.pushed[input];
}

static boolean input_down(short input)
{
	struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;
	static int scripted_player = -1;

	/* (tests: HALO_TEST_INPUT=bot:<seed>'s scripted pad plays the games, never the menus - as h3_menu.c) */
	if (scripted_player < 0)
		scripted_player = getenv("HALO_TEST_INPUT") && !strncmp(getenv("HALO_TEST_INPUT"), "bot", 3);
	if (scripted_player)
		pad = NULL;
	switch (input)
	{
	case _basic_up:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].y, 1) | (pad->buttons[_gamepad_binary_button_dpad_up] != 0))) ||
			input_key_is_down(_key_up_arrow);
	case _basic_down:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].y, -1) | (pad->buttons[_gamepad_binary_button_dpad_down] != 0))) ||
			input_key_is_down(_key_down_arrow);
	case _basic_left:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].x, -1) | (pad->buttons[_gamepad_binary_button_dpad_left] != 0))) ||
			input_key_is_down(_key_left_arrow);
	case _basic_right:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].x, 1) | (pad->buttons[_gamepad_binary_button_dpad_right] != 0))) ||
			input_key_is_down(_key_right_arrow);
	case _basic_accept:
		return (pad && pad->buttons[_gamepad_analog_button_a]) || input_key_is_down(_key_return);
	case _basic_back:
		return (pad && (pad->buttons[_gamepad_analog_button_b] || pad->buttons[_gamepad_binary_button_back])) || input_key_is_down(_key_escape);
	}
	return FALSE;
}

static boolean pressed(short input, unsigned long now)
{
	boolean down = input_down(input), result = FALSE;

	if (down && !basic.held[input])
	{
		result = TRUE;
		basic.next_repeat[input] = now + BASIC_REPEAT_FIRST_MS;
	}
	else if (down && input <= _basic_right && (long)(now - basic.next_repeat[input]) >= 0)
	{
		result = TRUE;
		basic.next_repeat[input] = now + BASIC_REPEAT_MS;
	}
	basic.held[input] = down;
	return result;
}

/* HALO_TEST_H3_MENU's presses, as h3_menu.c plays them: one each 1.5 s (HALO_TEST_H3_MENU_STEP_MS) from the fourth
second the front end is shown; ";" parts, the next each time it is shown again after a game; "h" holds until another
machine's player is in the lobby - on the games' list, until a game is listed */
static short test_press(void)
{
	char const *script = getenv("HALO_TEST_H3_MENU");
	static long done, segment = -1, held_ms;
	static unsigned long shown;
	long due, k, step;
	char const *p;

	if (!script || !script[0] || !basic.shown_at)
		return NONE;
	if (basic.shown_at != shown)
	{
		shown = basic.shown_at;
		segment++;
		done = 0;
		held_ms = 0;
	}
	for (p = script, k = 0; *p && k < segment; p++)
	{
		if (*p == ';')
			k++;
	}
	script = p;
	step = getenv("HALO_TEST_H3_MENU_STEP_MS") && atol(getenv("HALO_TEST_H3_MENU_STEP_MS")) > 100 ? atol(getenv("HALO_TEST_H3_MENU_STEP_MS")) : 1500;
	due = ((long)(system_milliseconds() - basic.shown_at) - 4000 - held_ms) / step;
	if (due < done)
		return NONE;
	for (p = script, k = 0; *p && *p != ';' && k < done; p++)
	{
		if (*p == ',')
			k++;
	}
	if (!*p || *p == ';')
		return NONE;
	if (*p == 'h')
	{
		struct h3_net_player players[16];
		long count = h3_net_players(players, 16), j, others = 0;

		for (j = 0; j < count; j++)
			others += !players[j].local && !players[j].bot;
		if (basic.screen == _basic_screen_browser)
			others = basic.listed_count;
		if (basic.screen == _basic_screen_online)
			others = basic.online_count;
		if (!others)
		{
			held_ms = (long)(system_milliseconds() - basic.shown_at) - 4000 - done * step;
			return NONE;
		}
	}
	done++;
	platform_log("h3 menu: basic: test press %c", *p);
	switch (*p)
	{
	case 'u': return _basic_up;
	case 'd': return _basic_down;
	case 'l': return _basic_left;
	case 'r': return _basic_right;
	case 'a': return _basic_accept;
	case 'b': return _basic_back;
	}
	return NONE;
}

/* ---------- private code: drawn */

#define BASIC_WHITE 0xFFFFFFFFu
#define BASIC_TEXT 0xC9DCF5FFu
#define BASIC_DIM 0x7F95B4FFu
#define BASIC_PANEL 0x0B1A30D8u
#define BASIC_BAR 0x3F6FB4FFu
#define BASIC_LINE 0x5F8FD060u

static boolean basic_overlay;
/* (drawn with Halo 3's look, h3_menu_basic_look.c: HALO_H3_BASIC_PLAIN=1 the plain panel) */
static boolean basic_look;

static void rect_draw(float x, float y, float width, float height, unsigned int rgba)
{
#if defined(HALO_GAME_BROWSER)
	if (basic_overlay)
	{
		ui_overlay_rect(x, y, width, height, 0.0f, rgba);
		return;
	}
#endif
	{
		rectangle2d r;

		r.x0 = (short)x;
		r.y0 = (short)y;
		r.x1 = (short)(x + width);
		r.y1 = (short)(y + height);
		draw_quad(&r, (pixel32)((rgba >> 8) | (rgba << 24)));
	}
}

/* text on one line, `size` high from y down (this engine's font, the overlay's absent: its own size) */
static void text_draw(boolean title, float size, float x, float y, int align, unsigned int rgba, char const *text)
{
	if (!text || !text[0])
		return;
#if defined(HALO_GAME_BROWSER)
	if (basic_overlay)
	{
		ui_overlay_text(title ? UI_FONT_TITLE : UI_FONT_MENU, size, x, y, align, rgba, text);
		return;
	}
#endif
	{
		long font = interface_get_tag_index(title ? _interface_font_terminal : _interface_font_system);
		real_argb_color color;
		rectangle2d r;
		wchar_t wide[200];
		long k;

		if (font == NONE && (font = interface_get_tag_index(_interface_font_terminal)) == NONE)
			return;
		for (k = 0; k < (long)NUMBEROF(wide) - 1 && text[k]; k++)
			wide[k] = (wchar_t)(unsigned char)text[k] < 0x80 ? (wchar_t)text[k] : '?';
		wide[k] = 0;
		color.alpha = (real)(rgba & 0xFF) / 255.0f;
		color.red = (real)((rgba >> 24) & 0xFF) / 255.0f;
		color.green = (real)((rgba >> 16) & 0xFF) / 255.0f;
		color.blue = (real)((rgba >> 8) & 0xFF) / 255.0f;
		r.x0 = (short)(align == UI_ALIGN_LEFT ? x : align == UI_ALIGN_CENTER ? x - 320.0f : x - 640.0f);
		r.x1 = (short)(align == UI_ALIGN_LEFT ? x + 640.0f : align == UI_ALIGN_CENTER ? x + 320.0f : x);
		r.y0 = (short)y;
		r.y1 = (short)(y + size + 12.0f);
		/* (this engine's justification: 0 left, 1 right, 2 centre) */
		draw_string_set_draw_mode(font, NONE, (short)(align == UI_ALIGN_LEFT ? 0 : align == UI_ALIGN_CENTER ? 2 : 1), 0, &color);
		rasterizer_draw_unicode_string(&r, NULL, NULL, 0, wide);
	}
}

/* a list's row: its bar when focused */
static void row_draw(float x, float y, float width, boolean focused, boolean enabled, char const *text, char const *value)
{
	if (focused && !(basic_look && h3_menu_basic_look_band(x, y, width, 20.0f)))
		rect_draw(x, y, width, 20.0f, BASIC_BAR);
	text_draw(FALSE, 12.0f, x + 8.0f, y + 4.0f, UI_ALIGN_LEFT, !enabled ? BASIC_DIM : focused ? BASIC_WHITE : BASIC_TEXT, text);
	if (value)
		text_draw(FALSE, 12.0f, x + width - 8.0f, y + 4.0f, UI_ALIGN_RIGHT, !enabled ? BASIC_DIM : focused ? BASIC_WHITE : BASIC_TEXT, value);
}

static float prompt_draw(float x, float y, int button, char const *key, char const *text)
{
#if defined(HALO_GAME_BROWSER)
	if (basic_overlay)
	{
		if (ui_overlay_keyboard())
			x += ui_overlay_key(key, 14.0f, x, y, BASIC_WHITE) + 5.0f;
		else
			x += ui_overlay_button(button, 14.0f, x, y, BASIC_WHITE) + 5.0f;
		return x + ui_overlay_text(UI_FONT_MENU, 10.0f, x, y + 2.0f, UI_ALIGN_LEFT, BASIC_TEXT, text) + 16.0f;
	}
#endif
	{
		char line[64];
		float width = 110.0f;

#if defined(HALO_VITA)
		/* (no keyboard there: the button by its name, which is longer) */
		key = button == UI_BUTTON_A ? "CROSS" : "CIRCLE";
		width = 170.0f;
#else
		(void)button;
#endif
		snprintf(line, sizeof(line), "%s: %s", key, text);
		text_draw(FALSE, 10.0f, x, y, UI_ALIGN_LEFT, BASIC_TEXT, line);
		x += width;
	}
	return x;
}

/* text wrapped at spaces, `columns` characters a line at most, in a size and colour */
static void wrapped_draw_in(float x, float y, long columns, long lines, float size, unsigned int rgba, char const *text)
{
	char line[160];
	long at = 0, length = (long)strlen(text), n;

	for (n = 0; n < lines && at < length; n++)
	{
		long take = length - at, k;

		if (take > columns)
		{
			take = columns;
			for (k = columns; k > columns / 2; k--)
			{
				if (text[at + k] == ' ')
				{
					take = k;
					break;
				}
			}
			/* (never inside a UTF-8 character) */
			while (take > 1 && ((unsigned char)text[at + take] & 0xC0) == 0x80)
				take--;
		}
		snprintf(line, sizeof(line), "%.*s", (int)take, text + at);
		/* (the interface font is one size, taller than the overlay's small text) */
		text_draw(FALSE, size, x, y + (basic_overlay ? size + 4.0f : 18.0f) * (float)n, UI_ALIGN_LEFT, rgba, line);
		at += take;
		while (text[at] == ' ')
			at++;
	}
}

/* a description: small and dim */
static void wrapped_draw(float x, float y, long columns, long lines, char const *text)
{
	wrapped_draw_in(x, y, columns, lines, 10.0f, BASIC_DIM, text);
}

static char const *host_game_label(struct h3_net_game const *game)
{
	if (!strcmp(game->variant, "slayer")) return game->teams ? "TEAM SLAYER" : "SLAYER";
	if (!strcmp(game->variant, "ctf")) return "CAPTURE THE FLAG";
	if (!strcmp(game->variant, "oddball")) return game->teams ? "TEAM ODDBALL" : "ODDBALL";
	if (!strcmp(game->variant, "king")) return game->teams ? "TEAM KING" : "KING OF THE HILL";
	if (!strcmp(game->variant, "bomb")) return "ASSAULT";
	if (!strcmp(game->variant, "territories")) return "TERRITORIES";
	if (!strcmp(game->variant, "juggernaut")) return "JUGGERNAUT";
	if (!strcmp(game->variant, "infection")) return "INFECTION";
	if (!strcmp(game->variant, "vip")) return "VIP";
	if (!strcmp(game->variant, "race")) return "RACE";
	return "CUSTOM GAME";
}

static void roster_draw(float x, float y)
{
	struct h3_net_player players[16];
	long count = h3_net_players(players, 16), k;
	char line[64];

	snprintf(line, sizeof(line), "%ld %s (16 max)", count, count == 1 ? "Player" : "Players");
	text_draw(FALSE, 10.0f, x + 200.0f, y, UI_ALIGN_RIGHT, BASIC_TEXT, line);
	for (k = 0; k < count; k++)
	{
		char name[64];
		float top = y + 16.0f + 20.0f * (float)k;

		float emblem = 0.0f;

		utf8_of_wide(players[k].name, 12, name, sizeof(name));
		rect_draw(x, top, 200.0f, 18.0f, players[k].team == 0 ? 0x8E2A2AD0u : players[k].team == 1 ? 0x2A4E9AD0u : 0x30405CD0u);
		if (basic_look && players[k].local && !players[k].bot)
			emblem = h3_menu_basic_look_roster_own(x, top, 200.0f, 18.0f);
		text_draw(FALSE, 11.0f, x + 8.0f + emblem, top + 3.0f, UI_ALIGN_LEFT, players[k].local ? BASIC_WHITE : BASIC_TEXT, name[0] ? name : "Player");
		if (players[k].host)
			text_draw(FALSE, 9.0f, x + 192.0f, top + 4.0f, UI_ALIGN_RIGHT, BASIC_DIM, "HOST");
	}
}

/* (a list's row callback clears it for a row that is listed but cannot be chosen: drawn dimmed) */
static boolean list_row_enabled;

static void list_draw(float x, float y, float width, short count, short focus, void (*row)(short k, char *text, long size, char *value, long value_size))
{
	short first = 0, k;

	if (focus >= BASIC_ROWS_SHOWN)
		first = (short)(focus - BASIC_ROWS_SHOWN + 1);
	for (k = first; k < count && k < first + BASIC_ROWS_SHOWN; k++)
	{
		char text[128], value[64];

		text[0] = value[0] = 0;
		list_row_enabled = TRUE;
		row(k, text, sizeof(text), value, sizeof(value));
		row_draw(x, y + 22.0f * (float)(k - first), width, k == focus, list_row_enabled, text, value[0] ? value : NULL);
	}
	if (first > 0)
		text_draw(FALSE, 9.0f, x + width + 6.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "^");
	if (count > first + BASIC_ROWS_SHOWN)
		text_draw(FALSE, 9.0f, x + width + 6.0f, y + 22.0f * (float)(BASIC_ROWS_SHOWN - 1) + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "v");
}

static void map_row(short k, char *text, long size, char *value, long value_size)
{
	(void)value;
	(void)value_size;
	snprintf(text, (size_t)size, "%s", basic.maps[k].title);
	list_row_enabled = !basic.maps[k].refused[0];
}

static void online_row(short k, char *text, long size, char *value, long value_size)
{
	struct basic_online const *game = &basic.online[k];

	snprintf(text, (size_t)size, "%s  -  %s%s%s", game->name[0] ? game->name : "Halo 3", game->map,
		game->files[0] ? "  " : "", game->files);
	snprintf(value, (size_t)value_size, "%d/%d%s", (int)game->players, (int)(game->maximum > 16 ? 16 : game->maximum),
		game->closed ? "  CLOSED" : game->files_differ[0] ? "  OTHER FILES" : "");
}

static void game_row(short k, char *text, long size, char *value, long value_size)
{
	struct h3_net_listed const *game = &basic.listed[k];
	short map = map_of_file(game->map);

	snprintf(text, (size_t)size, "%s  -  %s", game->leader[0] ? game->leader : "Player", map != NONE ? basic.maps[map].title : game->map);
	/* (Halo 3's games hold 16 players: this engine advertises its own most) */
	snprintf(value, (size_t)value_size, "%d/%d%s", (int)game->players, (int)(game->maximum > 16 ? 16 : game->maximum),
		game->playing ? "  IN GAME" : "");
}

/* ---------- public code */

/* whether the basic front end is this copy's Halo 3 front end: Halo 3 mode, a front end wanted, no mainmenu.map in
the player's Halo 3 files */
boolean h3_menu_basic_active(void)
{
	char const *mission = getenv("HALO_H3_START_MISSION");

	if (!halo3_mode_active() || !h3_menu_wanted() || (mission && mission[0]))
		return FALSE;
#if defined(HALO_VITA)
	/* (the Xbox 360's front end, h3_menu.c, is not in this build: this one whatever the files hold) */
	if (!basic.looked)
	{
		basic.looked = basic.without_menu_map = TRUE;
		platform_log("h3 menu: the basic front end (custom games from maps\\info)");
	}
#endif
	if (!basic.looked)
	{
		FILE *file = fopen(H3_MAPS_FOLDER "mainmenu.map", "rb");

		basic.looked = TRUE;
		basic.without_menu_map = file == NULL;
		if (file)
			fclose(file);
		else
			platform_log("h3 menu: no mainmenu.map in the Halo 3 files: the basic front end (custom games from maps\\info)");
	}
	return basic.without_menu_map;
}

/* (halo2_mode.c's lobby hooks) drawn over this engine's main menu, which is neither drawn nor pressed under it */
boolean h3_menu_basic_shown(void)
{
	return basic.on && !basic.declined && main_menu_is_active();
}

/* (halo2_mode.c, each frame, after h3_menu_update - which runs the lobby's network game, h3_net_update) */
void h3_menu_basic_update(void)
{
	unsigned long now = system_milliseconds();
	boolean was_on = basic.on;
	short rows, input, scripted;

	basic.on = h3_menu_basic_active() && main_menu_is_active() && game_in_progress();
#ifdef HALO_WINDOW_TRANSLATED
	if (basic.on && !was_on)
	{
		void h2_heap_ledger(char const *what);

		/* (debug, HALO_HEAP_LEDGER: the memory at the front end - before the first level, and after each) */
		h2_heap_ledger("Halo 3's front end shown");
	}
#endif
	if (!basic.on)
		return;
	maps_read();
	/* (a game joined by its invite - another title's game list, a link opened, ONLINE GAMES' row -: the lobby, that
	game's) */
	if (h3_net_outside_join_take())
	{
		basic.declined = FALSE;
		basic.note[0] = 0;
		screen_open(_basic_screen_lobby);
		platform_log("h3 menu: basic: the custom games lobby for a game joined by its invite");
	}
	if (basic.declined)
		return;
	if (!was_on)
	{
		basic.shown_at = now | 1;
		memset(basic.held, TRUE, sizeof(basic.held));
		/* (back from a game: its lobby, kept; none: the main screen) */
		if (h3_net_lobby_kept(NULL))
			screen_open(_basic_screen_lobby);
		else if (basic.screen != _basic_screen_browser || h3_net_mode() != H3_NET_SEARCHING)
			screen_open(_basic_screen_main);
		platform_log("h3 menu: basic: shown (%s)", basic.screen == _basic_screen_lobby ? "the lobby" : "the main screen");
	}
	/* (the lobby's game gone - its host left, the join not reached: the main screen) */
	if ((basic.screen == _basic_screen_lobby || basic.screen == _basic_screen_maps) && !h3_net_lobby_kept(NULL))
	{
		note("The game is no longer available.");
		screen_open(_basic_screen_main);
	}
	if (basic.screen == _basic_screen_browser)
	{
		if (h3_net_mode() != H3_NET_SEARCHING)
			h3_net_search(TRUE);
		basic.listed_count = h3_net_games(basic.listed, BASIC_LISTED_GAMES);
	}
	if (basic.screen == _basic_screen_online)
		online_fill();
	/* (a joined machine's lobby shows its host's map) */
	if (h3_net_mode() == H3_NET_JOINED)
	{
		struct h3_net_game joined;
		short map;

		if (h3_net_game_get(&joined) && (map = map_of_file(joined.map)) != NONE)
			basic.map = map;
	}
	rows = row_count();
	if (basic.focus[basic.screen] >= rows)
		basic.focus[basic.screen] = (short)(rows > 0 ? rows - 1 : 0);
#if BASIC_CONTROLS_PAGE
	/* (the controls page over this screen takes the presses; those held as it closes are not this screen's) */
	if (menu_controls_up())
	{
		memset(basic.held, TRUE, sizeof(basic.held));
		return;
	}
#endif
	scripted = test_press();
	for (input = 0; input < NUMBER_OF_BASIC_INPUTS; input++)
	{
		if (!pressed(input, now) && scripted != input)
			continue;
		switch (input)
		{
		case _basic_up:
			if (rows > 0)
				basic.focus[basic.screen] = (short)((basic.focus[basic.screen] + rows - 1) % rows);
			break;
		case _basic_down:
			if (rows > 0)
				basic.focus[basic.screen] = (short)((basic.focus[basic.screen] + 1) % rows);
			break;
		case _basic_left:
		case _basic_right:
			if (basic.screen == _basic_screen_lobby && h3_net_is_host())
				option_change(basic.focus[basic.screen], (short)(input == _basic_left ? -1 : 1));
			break;
		case _basic_accept:
			basic_accept();
			break;
		case _basic_back:
			back();
			break;
		}
		/* (one press a frame: the screen may have changed under the rest) */
		break;
	}
}

int h3_menu_basic_draw(void const *bounds)
{
	static char const *const titles[NUMBER_OF_BASIC_SCREENS] = { "CUSTOM GAMES", "CUSTOM GAMES LOBBY", "SELECT MAP", "FIND GAME", "ONLINE GAMES" };
	short focus = basic.focus[basic.screen];
	float x = 56.0f, y = 112.0f;
	char line[160];

	(void)bounds;
	if (!h3_menu_basic_shown())
		return FALSE;
#if defined(HALO_GAME_BROWSER) && !defined(HALO_VITA)
	basic_overlay = ui_overlay_available() != 0;
#else
	/* (the Vita: in this engine's interface font, drawn with the menus' own pass at the display's size) */
	basic_overlay = FALSE;
#endif
	basic_look = basic_overlay && h3_menu_basic_look_on();
	if (basic_look)
	{
		h3_menu_basic_look_backdrop();
		h3_menu_basic_look_panel(40.0f, 36.0f, 560.0f, 408.0f, 60.0f);
		if (!h3_menu_basic_look_line(40.0f, 96.0f, 560.0f))
			rect_draw(40.0f, 96.0f, 560.0f, 1.0f, BASIC_LINE);
		if (!h3_menu_basic_look_line(40.0f, 410.0f, 560.0f))
			rect_draw(40.0f, 410.0f, 560.0f, 1.0f, BASIC_LINE);
		h3_menu_basic_look_title(x, 48.0f, 20.0f, "HALO 3");
	}
	else
	{
		rect_draw(40.0f, 36.0f, 560.0f, 408.0f, BASIC_PANEL);
		rect_draw(40.0f, 96.0f, 560.0f, 1.0f, BASIC_LINE);
		rect_draw(40.0f, 410.0f, 560.0f, 1.0f, BASIC_LINE);
		text_draw(TRUE, 20.0f, x, 48.0f, UI_ALIGN_LEFT, BASIC_WHITE, "HALO 3");
	}
	text_draw(FALSE, 12.0f, 584.0f, 72.0f, UI_ALIGN_RIGHT, BASIC_TEXT, titles[basic.screen]);
	switch (basic.screen)
	{
	case _basic_screen_main:
		row_draw(x, y, 260.0f, focus == _basic_main_host, TRUE, "HOST GAME", NULL);
		row_draw(x, y + 22.0f, 260.0f, focus == _basic_main_find, TRUE, "FIND GAME", NULL);
		if (online_offered())
			row_draw(x, y + 44.0f, 260.0f, focus == _basic_main_online, TRUE, "ONLINE GAMES", NULL);
#if BASIC_CONTROLS_PAGE
		row_draw(x, y + (online_offered() ? 66.0f : 44.0f), 260.0f, main_row(focus) == _basic_main_controls, TRUE, "CONTROLS", NULL);
#endif
		{
			float rows = 2.0f + (online_offered() ? 1.0f : 0.0f) + (float)BASIC_CONTROLS_PAGE;

#if BASIC_GAME_PICKER
			row_draw(x, y + 22.0f * rows, 260.0f, main_row(focus) == _basic_main_campaign, FALSE, "CAMPAIGN", NULL);
			if (main_row(focus) == _basic_main_campaign)
				wrapped_draw(x + 8.0f, y + 22.0f * rows + 64.0f, 58, 3, campaign_refused());
			rows += 1.0f;
#endif
			if (basic_look)
				h3_menu_basic_look_card(496.0f, y, 72.0f);
			snprintf(line, sizeof(line), "%d multiplayer maps in your Halo 3 files.", (int)basic.map_count);
			text_draw(FALSE, 10.0f, x + 8.0f, BASIC_GAME_PICKER ? y + 22.0f * rows + 16.0f : y + (BASIC_CONTROLS_PAGE ? 104.0f : 82.0f),
				UI_ALIGN_LEFT, BASIC_DIM, line);
		}
		break;
	case _basic_screen_lobby:
	{
		boolean joined = h3_net_mode() == H3_NET_JOINED;
		struct h3_net_game game;
		short seconds = h3_net_seconds_to_start();
		struct basic_map const *map = basic.map >= 0 && basic.map < basic.map_count ? &basic.maps[basic.map] : NULL;
		char const *game_label = basic_games[basic.game].label;

		memset(&game, 0, sizeof(game));
		if (joined)
		{
			game_label = h3_net_game_get(&game) && game.map[0] ? host_game_label(&game) : "";
		}
		else
			lobby_game(&game);
		row_draw(x, y, 300.0f, !joined && focus == _basic_lobby_game, !joined, "GAME", game_label);
		row_draw(x, y + 22.0f, 300.0f, !joined && focus == _basic_lobby_map, !joined, "MAP", joined && !game.map[0] ? "" : map ? map->title : "");
		{
			/* (the options: a joined machine's, its host's as sent; the bots are the host's own settings) */
			char value[32];
			char const *score_label = "SCORE TO WIN";
			short g, row = 2;

			for (g = 0; g < BASIC_GAMES; g++)
				if (!strcmp(basic_games[g].variant, game.variant))
					score_label = basic_games[g].score_label;
			snprintf(value, sizeof(value), "%ld", game.score_to_win);
			row_draw(x, y + 22.0f * row++, 300.0f, !joined && focus == _basic_lobby_score, !joined, score_label, joined && !game.map[0] ? "" : value);
			if (game.time_limit)
				snprintf(value, sizeof(value), "%d MINUTE%s", (int)game.time_limit, game.time_limit == 1 ? "" : "S");
			else
				snprintf(value, sizeof(value), "NO LIMIT");
			row_draw(x, y + 22.0f * row++, 300.0f, !joined && focus == _basic_lobby_time_limit, !joined, "TIME LIMIT", joined && !game.map[0] ? "" : value);
			row_draw(x, y + 22.0f * row++, 300.0f, !joined && focus == _basic_lobby_friendly_fire, !joined, "FRIENDLY FIRE",
				joined && !game.map[0] ? "" : game.no_friendly_fire ? "DISABLED" : "ENABLED");
			if (!joined)
			{
				char const *skill = basic_skills[skill_index()];
				long c;

				if (mpbots_wanted_count() > 0)
					snprintf(value, sizeof(value), "%ld", mpbots_wanted_count());
				else
					snprintf(value, sizeof(value), "OFF");
				row_draw(x, y + 22.0f * row++, 300.0f, focus == _basic_lobby_bots, TRUE, "BOTS", value);
				for (c = 0; skill[c] && c < (long)sizeof(value) - 1; c++)
					value[c] = (char)(skill[c] >= 'a' && skill[c] <= 'z' ? skill[c] - 32 : skill[c]);
				value[c] = 0;
				row_draw(x, y + 22.0f * row++, 300.0f, focus == _basic_lobby_bot_skill, TRUE, "BOT SKILL", value);
			}
			row_draw(x, y + 22.0f * row, 300.0f, !joined && focus == _basic_lobby_start, !joined, "START GAME", NULL);
		}
		if (seconds > 0)
		{
			snprintf(line, sizeof(line), "Game starting in %d", (int)seconds);
			text_draw(FALSE, 11.0f, x + 8.0f, y + 186.0f, UI_ALIGN_LEFT, BASIC_WHITE, line);
		}
		else if (joined)
			text_draw(FALSE, 11.0f, x + 8.0f, y + 186.0f, UI_ALIGN_LEFT, BASIC_TEXT, game.map[0] ? "The party leader starts the game." : "Joining the game...");
		if (map && !(joined && !game.map[0]))
		{
			snprintf(line, sizeof(line), "%s on %s", game_label, map->title);
			text_draw(FALSE, 11.0f, x + 8.0f, y + 210.0f, UI_ALIGN_LEFT, BASIC_TEXT, line);
			wrapped_draw(x + 8.0f, y + 228.0f, 52, 3, map->description);
		}
		roster_draw(384.0f, y);
		break;
	}
	case _basic_screen_maps:
		list_draw(x, y, 260.0f, basic.map_count, focus, map_row);
		if (focus >= 0 && focus < basic.map_count)
		{
			text_draw(FALSE, 12.0f, 340.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_WHITE, basic.maps[focus].title);
			/* (the interface font is wider than the overlay's small text: shorter lines) */
			if (basic.maps[focus].refused[0])
				wrapped_draw_in(340.0f, y + 26.0f, basic_overlay ? 40 : 30, 8, 10.0f, 0xFFD27FFFu, basic.maps[focus].refused);
			else
				wrapped_draw(340.0f, y + 26.0f, basic_overlay ? 40 : 30, 8, basic.maps[focus].description);
		}
		break;
	case _basic_screen_browser:
		if (!basic.listed_count)
			text_draw(FALSE, 11.0f, x + 8.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "Looking for games on the local network...");
		list_draw(x, y, 500.0f, (short)basic.listed_count, focus, game_row);
		break;
	case _basic_screen_online:
		if (!basic.online_count)
			text_draw(FALSE, 11.0f, x + 8.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "No Halo 3 games on the game list.");
		list_draw(x, y, 500.0f, (short)basic.online_count, focus, online_row);
		break;
	}
	/* (a long one - a console's reason - on two lines, the first where the one line is) */
	if (basic.note[0] && system_milliseconds() - basic.note_at < (strlen(basic.note) > 72 ? 9000UL : 5000UL))
	{
		/* (the interface font is wider than the overlay's small text: three shorter lines) */
		if (strlen(basic.note) > 72 && !basic_overlay)
			wrapped_draw_in(x + 8.0f, 356.0f, 58, 3, 11.0f, 0xFFD27FFFu, basic.note);
		else if (strlen(basic.note) > 72)
			wrapped_draw_in(x + 8.0f, 376.0f, 72, 2, 11.0f, 0xFFD27FFFu, basic.note);
		else
			text_draw(FALSE, 11.0f, x + 8.0f, 388.0f, UI_ALIGN_LEFT, 0xFFD27FFFu, basic.note);
	}
	{
		float px = x;

		if (!(basic.screen == _basic_screen_lobby && h3_net_mode() == H3_NET_JOINED))
			px = prompt_draw(px, 420.0f, UI_BUTTON_A, "ENTER", basic.screen == _basic_screen_browser || basic.screen == _basic_screen_online ? "Join Game" : "Select");
		/* (no ui.map: no Halo menus to go back to, so no B on the main screen) */
		if (basic.screen != _basic_screen_main || BASIC_GAME_PICKER || !halo3_mode_without_ui_map())
			prompt_draw(px, 420.0f, UI_BUTTON_B, "ESC", basic.screen != _basic_screen_main ? basic.screen == _basic_screen_lobby ? "Leave" : "Back" :
				BASIC_GAME_PICKER ? "Other Games" : "Halo's Menus");
	}
	return TRUE;
}

#endif
