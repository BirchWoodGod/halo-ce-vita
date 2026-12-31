/*
HALO2_MODE.C

An early look at Halo 2's maps on this engine, as a mode beside Vanilla, the
packs, Stubbs and SPV3. Bring your own copy: none of its files ship. The
maps are MCC's (Halo: The Master Chief Collection on Steam), read from a
maps_halo2 folder beside maps or in place from MCC's install
(port/linux/src/halo2_files.c).

The mode is picked as a pack's menus are (game.pack_menus = "halo2": the
setup screen's Play list, --mode halo2, HALO_PACK_MENUS), but it has no
ui.map, so map_pack_menus() stays empty and the menus are the game's own.
The Halo 2 code itself is in port/linux/game/halo2 (h2_*.c, from Project
Ark), built only with HALO_HALO2 (configure.py --halo2).

Everything here is an early first look, off unless picked: stock Halo,
Custom Edition, MCC's Halo 1 maps and the packs never take these paths.
Offline and split screen only for now, as Stubbs mode is.
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "errors.h"
#include "halo_join_reasons.h"
#include "halo2_mode.h"
#include "bungie_net/network/transport.h"
#include "networking/network_client_manager.h"
#include "networking/network_game_globals.h"
#include "network_rules.h"
#include "content_sha256.h"
#include "titles.h"
#include "../src/delta_services/delta_content.h"
/* (HALO_LAUNCHER: the setup screen, which starts the game again in another
mode; the builds without it - Android - stay in the mode they started in) */
#include "../src/launcher.h"
#if defined(HALO_HALO2)
#include "input/input.h"
#include "input/input_abstraction.h"
#include "../src/controller_layout.h"
#include "halo_keyboard.h"
#include "units/dual_wield.h"
#endif
#ifdef HALO_HALO2
#include "math/real_math.h"
#include "tag_files/tag_files.h"
#include "cache/cache_files.h"
#include "game/players.h"
#include "objects/objects.h"
#include "interface/attract_mode.h"
#include "saved games/player_profile.h"
#include "interface/player_ui.h"
#include "memory/data.h"
#include <math.h>
#endif

#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#if defined(HALO_HALO2) && defined(__APPLE__)
#include <dlfcn.h>
#endif

#define HALO2_JOIN_FROM_HALO2_MODE "Halo 2 mode doesn't join online games yet. " \
	"Pick another mode in the setup screen to play online."

char const *config_string(char const *name);
int halo2_files_folder(char *path, unsigned long size);
void *posix_directory_open(const char *path);
int posix_directory_next(void *directory, char *name, unsigned long name_size);
void posix_directory_close(void *directory);
void platform_log(char const *format, ...);
void platform_show_message(char const *title, char const *text);

int halo3_files_folder(char *path, unsigned long size);
int halo2_files_pick(const char *id, const char **set);
int halo2_files_set_folder(int game, const char *set, char *path, unsigned long size);
const char *halo2_files_set(void);
const char *halo3_files_set(void);
const char *halo2_files_none_why(int game, const char *set);
int halo3odst_files_folder(char *path, unsigned long size);
void h2_memory_mode_started(void);
void h3_memory_mode_started(void);
void h3_cache_check_folder(char const *maps_directory);
int platform_gamepad_describe(int index, char *name, size_t size);

/* (halo2_mode_game's: Halo 3 mode on ODST's maps) */
static boolean halo2_mode_odst;
/* (the mode picked whose files are not here: 2 or 3; the menus say so once) */
static int halo2_mode_files_missing;

#ifdef HALO_HALO2
#if !defined(HALO_SERVER)
int launcher_restart_to_setup(void);
#ifdef _WIN32
int _putenv_s(char const *name, char const *value);
#define setenv(name, value, overwrite) _putenv_s((name), (value))
#else
int setenv(const char *name, const char *value, int overwrite);
#endif
#endif
int platform_run_is_unwatched(void);

/* a pick (value, its set: NULL for a bare id) whose files are not here: the
setup screen again, on Play with why (HALO_SETUP_STATUS, launcher.c), or in
a run no one watches or a server, the start refused with why - never Halo:
Combat Evolved in its place */
static void halo2_mode_files_refused(
	int game,
	char const *value,
	char const *set)
{
	char line[512];

	snprintf(line, sizeof(line), "Halo %d's files aren't here. %s", game, halo2_files_none_why(game, set));
#if defined(HALO_LAUNCHER)
	if (!(getenv("HALO_DEDICATED") && getenv("HALO_DEDICATED")[0]) && !platform_run_is_unwatched())
	{
		setenv("HALO_SETUP_STATUS", line, 1);
		if (launcher_restart_to_setup())
			return;
	}
#endif
	platform_log("halo%d: not starting: the %s pick has no files here", game, value ? value : "?");
	platform_show_message("Chupathingy", line);
	exit(EXIT_FAILURE);
}

/* the files a pick plays, in a line: a bare id's (halo2, halo3) are the set
found, MCC's first */
static void halo2_mode_log_set(
	char const *game,
	char const *value,
	char const *asked,
	char const *found)
{
	if (asked)
		platform_log("%s: the %s pick plays the %s files", game, value, found ? found : "?");
	else if (getenv("HALO_FILES_SET") && getenv("HALO_FILES_SET")[0])
		platform_log("%s: the bare %s id plays the %s files (HALO_FILES_SET)", game, value, found ? found : "?");
	else
		platform_log("%s: the bare %s id plays the %s files (the data folder's first, MCC's set first among them; "
			"MCC's install only with none there)", game, value, found ? found : "?");
}
#endif

int halo2_mode_game(
	void)
{
#if !defined(HALO_HALO2)
	return 0;
#else
	static int game = -1;

	if (game < 0)
	{
		char const *value = config_string("game.pack_menus");

		/* (the id, or its folder's name) */
		game = 0;
		/* (a pick by its set, halo2_xbox ..., or the bare id: halo2_files.h) */
		char const *set = NULL;
		int picked = halo2_files_pick(value, &set);

		if (picked == 2)
		{
			game = 2;
			if (!halo2_files_folder(NULL, 1024))
			{
				platform_log("halo2: the %s pick, but no Halo 2 files are here: %s", value, halo2_files_none_why(2, set));
				/* (never Halo: Combat Evolved in its place - the setup screen
				says why, else the start is refused) */
				halo2_mode_files_refused(2, value, set);
				game = 0;
				halo2_mode_files_missing = 2;
			}
			else
			{
				platform_log("halo2: Halo 2 mode is on (an early look: offline and split screen)");
				halo2_mode_log_set("halo2", value, set, halo2_files_set());
				h2_memory_mode_started();
			}
		}
		else if (picked == 3)
		{
			game = 3;
			if (!halo3_files_folder(NULL, 1024))
			{
				platform_log("halo3: the %s pick, but no Halo 3 files are here: %s", value, halo2_files_none_why(3, set));
				/* (never Halo: Combat Evolved in its place - the setup screen
				says why, else the start is refused) */
				halo2_mode_files_refused(3, value, set);
				game = 0;
				halo2_mode_files_missing = 3;
			}
			else
			{
				platform_log("halo3: Halo 3 mode is on (an early look: offline)");
				halo2_mode_log_set("halo3", value, set, halo3_files_set());
				/* (Halo 3 mode only: its threads' stacks sized before most
				are made - h3_memory.c) */
				h3_memory_mode_started();
				/* (HALO_H3_CACHE_CHECK=1, debug only: each of its maps read
				once, a line on what was read - halo2/h3_cache_check.c) */
				h3_cache_check_folder(HALO3_MODE_MAPS_PATH);
			}
		}
		/* (Halo 3: ODST, hidden: picked only by its id, never listed; Halo 3
		mode on ODST's maps, offline) */
		else if (value && (!_stricmp(value, HALO3ODST_MODE_PACK_ID) || !_stricmp(value, HALO3ODST_MODE_FOLDER)))
		{
			game = 3;
			if (!halo3odst_files_folder(NULL, 1024))
			{
				platform_log("halo3odst: the mode is picked, but no ODST files are here (a " HALO3ODST_MODE_FOLDER
					" folder, or MCC's install): playing Halo");
				game = 0;
			}
			else
			{
				halo2_mode_odst = TRUE;
				platform_log("halo3odst: Halo 3 mode on ODST's maps (an early look: offline)");
				h3_memory_mode_started();
			}
		}
		/* (each game's own controls: port/common/input/host/controller_layout.c; Halo 2's
		layout kept in config.toml, Halo 3's in its profile - h3_menu.c) */
		controller_layout_set_game(game);
		if (game == 2)
			controller_layout_set_game_preset(2, controller_layout_game_preset_named(2, config_string("controls_halo2.button_layout")));
	}
	return game;
#endif
}

boolean halo2_mode_active(
	void)
{
	return halo2_mode_game() != 0;
}

/* (rasterizer_transparent_geometry.c, rasterizer_memory_pool.c) whether a
Halo 2 or Halo 3 frame keeps the desktop's transparent groups and rasterizer
pool, as before they were raised (halo_port_capacity.h):
HALO_H2_FRAME_LIMITS_OLD=1, a test */
boolean halo2_frame_limits_old(
	void)
{
	static int old = -1;

	if (old < 0)
		old = getenv("HALO_H2_FRAME_LIMITS_OLD") && atoi(getenv("HALO_H2_FRAME_LIMITS_OLD"));
	return old != 0;
}

boolean halo3_mode_active(
	void)
{
	return halo2_mode_game() == 3;
}

boolean halo3odst_mode_active(
	void)
{
	return halo2_mode_game() == 3 && halo2_mode_odst;
}

#ifdef HALO_HALO2
boolean halo3_mode_sky_depth(
	void)
{
	static int setting = -1;

	if (setting < 0)
	{
		char const *value = getenv("HALO_H3_SKY_DEPTH");

		setting = !value || atoi(value) != 0;
	}
	return setting && halo3_mode_active();
}

/* the near plane the depth-tested sky is drawn with: Halo CE's own sky near (1/256, what its sky draw without depth
sets). The made sky model stands round the eye at a small fraction of its size (render_sky.c's 1/1024 of the made
model's), so a near layer - Guardian's tree bark and branches, 24 to 103 units from the sky's middle - came inside the
scene's near plane (1/16) and was clipped away whole. HALO_H3_SKY_NEAR: another near plane; 0 the scene's, as before */
float halo3_mode_sky_z_near(
	void)
{
	static float setting = -1.0f;

	if (setting < 0.0f)
	{
		char const *value = getenv("HALO_H3_SKY_NEAR");

		setting = value ? (float)atof(value) : 1.0f / 256.0f;
		if (setting < 0.0f)
			setting = 0.0f;
	}
	return halo3_mode_sky_depth() ? setting : 0.0f;
}
#endif

void halo2_mode_log(
	char const *format,
	...)
{
	char text[512];
	va_list arguments;

	if (!halo2_mode_active())
		return;
	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	error(_error_silent, "halo2: %s", text);
}

#ifdef HALO_HALO2
#include "halo2/h2_map_storage.h"
#include "halo2/h2_workshop_maps.h"
#include "halo2/h2_workshop_join.h"
#include "halo2/map_loaders.h"
#include <pthread.h>

#include "../include/halo_port_features.h"
#if HALO_MCC
int workshop_browser_opted_out(const char *id);
int steam_workshop_item_folder(const char *item_id, char *folder, unsigned long size);
int steam_workshop_item_map(const char *item_id, const char *stem, int cut, char *path, unsigned long size);
int steam_workshop_item_files(const char *item_id, const char *ending);
#endif
#include "halo2/h3_cache.h"
boolean h2_cache_file_is_mcc(char const *path);
unsigned long long vita_host_time_us(void);
void platform_log(const char *format, ...);

/* ---------- (port) MCC Workshop maps: <file>@<item id>

A Halo 2 or Halo 3 level named <file>@<item id> is that Workshop item's map,
read where the item lies (h2_workshop_maps.h). It plays only when: its
author hasn't asked that it stay in MCC (the map blacklist's Workshop ids,
workshop_browser_opted_out); the item is installed and has the map; the
mode's files are MCC's (a Workshop map is built on MCC's shared files); and
the file is an MCC map of the mode's game this reader can read (Halo 2's:
h2_map_storage.h). A Halo 3 map is also opened once and its pages in shared
files read (halo3_workshop_check): it is refused when they don't read
against the shared.map it plays with. Else it is refused with one plain
line (halo2_mode_refuses_map). The answers are kept 2 s (the menus and the
HUD ask each frame) */

enum { WORKSHOP_KEPT = 8, WORKSHOP_KEPT_US = 2000000 };

struct halo2_mode_workshop
{
	char level[64];
	boolean ok;
	char folder[H2_WORKSHOP_FOLDER_SIZE];
	char stem[H2_WORKSHOP_STEM_SIZE];
	char why[H2_WORKSHOP_WHY_SIZE];
	unsigned long long asked;
};

struct halo2_mode_workshop;
static void halo3_workshop_map(struct halo2_mode_workshop *made, char const *id, char const *stem, char const *level);

static struct halo2_mode_workshop const *halo2_mode_workshop_map(
	char const *map_name)
{
	static struct halo2_mode_workshop kept[WORKSHOP_KEPT];
	static unsigned next;
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	static struct halo2_mode_workshop answer;
	char const *level = map_name && strrchr(map_name, '\\') ? strrchr(map_name, '\\') + 1 : map_name;
	char id[H2_WORKSHOP_ID_SIZE], stem[H2_WORKSHOP_STEM_SIZE], path[400], host[1024];
	unsigned long long now = vita_host_time_us();
	int found;
	struct halo2_mode_workshop made;
	long k;

	int game = halo2_mode_game();

#if !HALO_MCC
	/* (a build without MCC's maps, a console's: none of them) */
	(void)kept, (void)next, (void)lock, (void)answer, (void)id, (void)stem, (void)path, (void)host, (void)now, (void)made,
		(void)k, (void)found, (void)level, (void)game;
	return NULL;
#else
	if ((game != 2 && game != 3) || !level || strlen(level) >= sizeof(made.level) ||
		!h2_workshop_level_parse(level, id, stem, sizeof(stem)))
	{
		return NULL;
	}
	pthread_mutex_lock(&lock);
	for (k = 0; k < WORKSHOP_KEPT; k++)
	{
		if (kept[k].asked && now - kept[k].asked < WORKSHOP_KEPT_US && !_stricmp(kept[k].level, level))
		{
			answer = kept[k];
			pthread_mutex_unlock(&lock);
			return &answer;
		}
	}
	pthread_mutex_unlock(&lock);
	memset(&made, 0, sizeof(made));
	snprintf(made.level, sizeof(made.level), "%s", level);
	if (workshop_browser_opted_out(id))
		snprintf(made.why, sizeof(made.why), "Its author asked that it be played only in MCC.");
	else if (!steam_workshop_item_folder(id, host, sizeof(host)))
		snprintf(made.why, sizeof(made.why), "Workshop item %s is not installed.", id);
	else if ((found = steam_workshop_item_map(id, stem, strlen(level) >= H2_WORKSHOP_LEVEL_LETTERS, host, sizeof(host))) != 1)
		snprintf(made.why, sizeof(made.why), found ? "Workshop item %s has more than one map named %s." :
			"Workshop item %s has no map named %s.", id, stem);
	else if (game == 3)
		halo3_workshop_map(&made, id, stem, level);
	else if (snprintf(path, sizeof(path), "%sshared.map", HALO2_MODE_MAPS_PATH) >= (int)sizeof(path) ||
		!h2_cache_file_is_mcc(path))
	{
		snprintf(made.why, sizeof(made.why), "Halo 2 Workshop maps play on Halo 2's MCC files.");
	}
	else
	{
		unsigned char header[H2_MAP_STORAGE_HEADER_SIZE];
		long long size = -1;
		FILE *file;

		snprintf(made.folder, sizeof(made.folder), "%s", h2_workshop_level_folder(level));
		snprintf(made.stem, sizeof(made.stem), "%s", level);
		snprintf(path, sizeof(path), "%s%s.map", made.folder, made.stem);
		if ((file = fopen(path, "rb")) != NULL)
		{
			if (fread(header, 1, sizeof(header), file) == sizeof(header) && fseek(file, 0, SEEK_END) == 0)
				size = (long long)ftell(file);
			fclose(file);
		}
		if (size < 0 || map_format_of_file(path) != _map_format_halo2_mcc)
			snprintf(made.why, sizeof(made.why), "%s is not a Halo 2 MCC map.", stem);
		else if (h2_map_storage(header, sizeof(header), (unsigned long long)size) == _h2_map_stored_none)
			snprintf(made.why, sizeof(made.why), "%s is stored in a way this game can't read.", stem);
		else
			made.ok = TRUE;
	}
	if (!made.ok)
		made.folder[0] = made.stem[0] = 0;
	made.asked = now ? now : 1;
	pthread_mutex_lock(&lock);
	/* (each answer said once a run while it stays the same) */
	for (k = 0; k < WORKSHOP_KEPT && (_stricmp(kept[k].level, level) || kept[k].ok != made.ok); k++)
		;
	if (k == WORKSHOP_KEPT)
		platform_log("%s: Workshop map %s: %s", game == 3 ? "halo3" : "halo2", level, made.ok ? "found in its item" : made.why);
	for (k = 0; k < WORKSHOP_KEPT && _stricmp(kept[k].level, level); k++)
		;
	if (k == WORKSHOP_KEPT)
		k = (long)(next++ % WORKSHOP_KEPT);
	kept[k] = made;
	answer = made;
	pthread_mutex_unlock(&lock);
	return &answer;
#endif
}

/* (port) the file a level of this mode's is (path, its .map) and its stem:
a stock or set map's in the mode's folder, or an MCC Workshop item's map in
its item (halo2_mode_workshop_map). FALSE if the name is neither, or is a
Workshop map that can't be played */
static boolean halo2_mode_map_source(
	char const *map_name,
	char *path,
	size_t size,
	char const **stem);

#if HALO_MCC
/* (halo3_workshop_map) a Halo 3 Workshop map opened and its pages in shared
files read, once a run for each level (the check opens the map, about a second):
NULL if it plays, else why not. The survey's rules (272 items, #4414):
- A, 85.7%: no base files, every page in the map itself: nothing to check;
- B, 5.5%: the play tag's layout, its pages on MCC's shared.map: plays
  when they read; one built for an older MCC build fails ~half of them
  (an outdated item, 46%) and is refused;
- C, 7.7%: its own shared.map, read clean only against itself: that
  shared.map, for the item's own maps (h2_workshop_maps.h);
- D, 1.1%: the zone's layout with its shared pages stored (codec -1) at
  file offsets in its own shared.map, whose section table is all zero: read
  as they are, inside that file (h3_cache.c's page_get). A stored page in a
  shared file of MCC's layout can't be told right, so such a map is refused */
static char const *halo3_workshop_check(char const *folder, char const *level, char *why, size_t why_size)
{
	enum { CHECKED = 16 };
	static struct
	{
		char level[64];
		char why[H2_WORKSHOP_WHY_SIZE];
	} checked[CHECKED];
	static unsigned next;
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	char opened[160] = "";
	struct h3_cache *cache;
	struct h3_cache_shared_check check;
	long k;

	pthread_mutex_lock(&lock);
	for (k = 0; k < CHECKED; k++)
	{
		if (checked[k].level[0] && !_stricmp(checked[k].level, level))
		{
			snprintf(why, why_size, "%s", checked[k].why);
			pthread_mutex_unlock(&lock);
			return why[0] ? why : NULL;
		}
	}
	pthread_mutex_unlock(&lock);
	why[0] = 0;
	if (!(cache = h3_cache_open(folder, level, opened, sizeof(opened))))
		snprintf(why, why_size, "It can't be read: %s.", opened[0] ? opened : "its header is damaged");
	else
	{
		h3_cache_shared_pages_check(cache, &check);
		if (check.failed)
		{
			snprintf(why, why_size, "It was made for a different %s (%ld of %ld reads failed).",
				check.failed_file[0] ? check.failed_file : "shared.map", check.failed, check.sampled);
		}
		else if (check.stored_in_sectioned)
			snprintf(why, why_size, "Its shared pages are stored for a shared.map its item doesn't ship.");
		platform_log("halo3: Workshop map %s: %s layout, %ld of its pages in shared files (%ld stored), %ld read, %ld failed",
			level, check.zone_layout ? "the zone's" : "the play tag's", check.shared_pages, check.stored_pages, check.sampled,
			check.failed);
		h3_cache_close(cache);
	}
	pthread_mutex_lock(&lock);
	k = (long)(next++ % CHECKED);
	snprintf(checked[k].level, sizeof(checked[k].level), "%s", level);
	snprintf(checked[k].why, sizeof(checked[k].why), "%s", why);
	pthread_mutex_unlock(&lock);
	return why[0] ? why : NULL;
}

/* (halo2_mode_workshop_map) a Halo 3 Workshop map: the mode's files MCC's,
no changed halo3.dll asked for (4 of the 272 items surveyed: this game
can't use one), an MCC Halo 3 map whose pages read (halo3_workshop_check).
Its FMOD sound banks (22% of items) aren't read by Halo 3's sound here: it
plays without them, and says so once */
static void halo3_workshop_map(struct halo2_mode_workshop *made, char const *id, char const *stem, char const *level)
{
	char path[400], why[H2_WORKSHOP_WHY_SIZE];
	long banks;

	if (snprintf(path, sizeof(path), "%sshared.map", HALO3_MODE_MAPS_PATH) >= (int)sizeof(path) || !h3_cache_file_is_halo3(path))
	{
		snprintf(made->why, sizeof(made->why), "Halo 3 Workshop maps play on Halo 3's MCC files.");
		return;
	}
	if (steam_workshop_item_files(id, "halo3.dll") > 0)
	{
		snprintf(made->why, sizeof(made->why), "It needs a changed halo3.dll, which this game can't use.");
		return;
	}
	snprintf(made->folder, sizeof(made->folder), "%s", h3_workshop_level_folder(level));
	snprintf(made->stem, sizeof(made->stem), "%s", level);
	snprintf(path, sizeof(path), "%s%s.map", made->folder, made->stem);
	if (map_format_of_file(path) != _map_format_halo3_mcc)
	{
		snprintf(made->why, sizeof(made->why), "%s is not a Halo 3 MCC map.", stem);
		return;
	}
	if (halo3_workshop_check(made->folder, made->stem, why, sizeof(why)))
	{
		snprintf(made->why, sizeof(made->why), "%s", why);
		return;
	}
	if ((banks = steam_workshop_item_files(id, ".fsb")) > 0)
	{
		static char said[8][H2_WORKSHOP_ID_SIZE];
		static unsigned next;
		unsigned k;

		for (k = 0; k < 8 && strcmp(said[k], id); k++)
			;
		if (k == 8)
		{
			snprintf(said[next++ % 8], H2_WORKSHOP_ID_SIZE, "%s", id);
			platform_log("halo3: Workshop item %s ships %ld FMOD sound banks: Halo 3's sound here doesn't read them, so its maps "
				"play without their own sounds", id, banks);
		}
	}
	made->ok = TRUE;
}
#else
static void halo3_workshop_map(struct halo2_mode_workshop *made, char const *id, char const *stem, char const *level)
{
	(void)made, (void)id, (void)stem, (void)level;
}
#endif
#endif

#ifdef HALO_HALO2
/* the map's file name in the mode's folder: the last part of a level's
path (levels\test\zanzibar\zanzibar), less "@halo2" (the pack notation
the menus' rows use); NULL for another pack's or family's map. The level
names this mode plays are made from file names, so this is the file's
name, never the map's own scenario path or header name, which a custom map
may share with a stock one (halo2_mode_map_custom) */
static char const *halo2_mode_file_name(
	char const *map_name,
	char *buffer,
	size_t size)
{
	char const *name = map_name;
	char const *separator;
	char const *at;
	size_t length;

	if (!map_name || !map_name[0])
		return NULL;
	if ((separator = strrchr(map_name, '\\')) != NULL)
		name = separator + 1;
	at = strchr(name, '@');
	if (!at)
		length = strlen(name);
	else if (!_stricmp(at + 1, halo2_mode_game() == 3 ? HALO3_MODE_PACK_ID : HALO2_MODE_PACK_ID))
		length = (size_t)(at - name);
	/* (port: an MCC Workshop item's map, <file>@<item id>: its file's stem,
	the level the mode makes; its folder is halo2_mode_map_source's) */
	else if (halo2_mode_workshop_map(name))
	{
		struct halo2_mode_workshop const *workshop = halo2_mode_workshop_map(name);

		if (!workshop->ok || strlen(workshop->stem) >= size)
			return NULL;
		snprintf(buffer, size, "%s", workshop->stem);
		return buffer;
	}
	else
		return NULL;
	if (!length || length >= size)
		return NULL;
	memcpy(buffer, name, length);
	buffer[length] = 0;
	return buffer;
}

static boolean halo2_mode_map_source(
	char const *map_name,
	char *path,
	size_t size,
	char const **stem)
{
	static char file[64];
	struct halo2_mode_workshop const *workshop;
	char const *name;

	if (stem)
		*stem = NULL;
	if (!map_name || !map_name[0])
		return FALSE;
	if ((workshop = halo2_mode_workshop_map(map_name)) != NULL)
	{
		if (!workshop->ok || snprintf(path, size, "%s%s.map", workshop->folder, workshop->stem) >= (int)size)
			return FALSE;
		if (stem)
		{
			snprintf(file, sizeof(file), "%s", workshop->stem);
			*stem = file;
		}
		return TRUE;
	}
	if (!(name = halo2_mode_file_name(map_name, file, sizeof(file))) ||
		snprintf(path, size, "%s%s.map", halo2_mode_game() == 3 ? HALO3_MODE_MAPS_PATH : HALO2_MODE_MAPS_PATH, name) >=
			(int)size)
	{
		return FALSE;
	}
	if (stem)
		*stem = name;
	return TRUE;
}

/* a cache header's name (0x20, 32 bytes) the map's as the game names it:
<file>@halo2 for a menus' row (its slot found by that name,
cached_map_files_find_map); a bare name's as made */
static void halo2_mode_header_name(
	void *header,
	char const *map_name)
{
	char const *name = map_name;
	char const *separator;

	if ((separator = strrchr(map_name, '\\')) != NULL)
		name = separator + 1;
	if (strchr(name, '@') && strlen(name) < 32)
	{
		memset((char *)header + 0x20, 0, 32);
		memcpy((char *)header + 0x20, name, strlen(name));
	}
}
#endif

#ifdef HALO_HALO2
#include "halo2/map_loaders.h"
#include "halo2/mcc_custom_map.h"
#include "halo2/lang.h"
#ifdef HALO_HALO2
#include "halo2/h3_pause.h"
#endif

extern unsigned long halo_map_generation;
extern unsigned long halo_scenario_generation;
#endif

boolean halo2_mode_map_path(
	char const *map_name,
	char *path,
	long size)
{
#ifdef HALO_HALO2
	char source[300], why[MAP_LOADER_WHY_SIZE], file[64], folder[300];
	char const *stem;
	short format;

	/* (the map's file: the mode's folder's, or an MCC Workshop item's,
	halo2_mode_map_source; the folder its loader reads it and its shared
	files from) */
	if (!halo2_mode_active() || !halo2_mode_map_source(map_name, source, sizeof(source), &stem) || !stem ||
		strlen(stem) >= sizeof(file))
	{
		return FALSE;
	}
	snprintf(file, sizeof(file), "%s", stem);
	map_name = file;
	snprintf(folder, sizeof(folder), "%.*s", (int)(strlen(source) - strlen(file) - 4), source);
	format = map_format_of_file(source);
	if (halo2_mode_game() == 3 ? (format != _map_format_halo3_mcc && format != _map_format_halo3_xbox360) :
		(format != _map_format_halo2_mcc && format != _map_format_halo2_xbox))
	{
		return FALSE;
	}
	if (!map_loaders_resolve(folder, map_name, path, size, why, sizeof(why)))
	{
		halo2_mode_log("%s could not be made playable: %s", map_name, why);
		platform_log("halo2: %s could not be made playable: %s", map_name, why);
		path[0] = 0;
	}
	return TRUE;
#else
	(void)map_name;
	(void)path;
	(void)size;
	return FALSE;
#endif
}

#ifdef HALO_HALO2
#include "halo2/h2_level_keep.h"
boolean h2_level_direct_header(char const *name, void *header);
boolean h2_level_direct_read(unsigned long offset, unsigned long size, void *buffer);
void h2_level_direct_unload_named(char const *name);
boolean h2_level_direct_make(char const *name, unsigned char *tags, unsigned long room, void *header, char *why,
	long why_size);
void h2_level_direct_room_remember(char const *name, unsigned long room);
boolean h2_load_tags_make(unsigned char const *file_header, unsigned char *tags, unsigned long *tag_data_size,
	unsigned long tag_cache_size, char const *map_name);
void h2_files_memory_usage(unsigned long *bytes, unsigned long *peak);
/* (Halo 3 mode's levels the same way: Project Ark's h3_level.c) */
boolean h3_level_direct_header(char const *name, void *header);
boolean h3_level_direct_read(unsigned long offset, unsigned long size, void *buffer);
void h3_level_direct_unload_named(char const *name);
boolean h3_level_direct_make(char const *name, unsigned char *tags, unsigned long room, void *header, char *why,
	long why_size);
void h3_level_direct_room_remember(char const *name, unsigned long room);
unsigned long h3_level_direct_written_take(void);
#endif

/* ---------- Halo 3 mode's tag cache, filled

The loader fills the tag cache with 0xCD before a map's tags are read or
made, and again around each structure BSP it loads: the whole of it, so all
of it is memory in use whatever the level's size. The 64-bit desktop
clients' Halo 3 tag cache (halo_port_capacity.h, a Halo 3 level's room) is
address space for the largest levels, more than most need: filled whole,
every level would take all of it.

There the fill is 0xCD up to the size the other builds have, as ever, and
past that zeros, and only as far as a level has written (the furthest of
its tags' end, a BSP the maker put in place, and the end of each BSP the
loader read). Past that the cache has never been written and reads as
zeros already. So what is in the tag cache outside a level's own bytes is
the same on every load, whatever was loaded before, and a level that fits
the other builds' size uses the memory it did. On Linux the pages cleared
are given back to the system, which hands them out again as zeros. */

#ifdef HALO_PORT_H3_WHOLE_LEVELS
#ifdef __linux__
#include <stdint.h>
#include <unistd.h>
/* (sys/mman.h's, which this unit's strict C does not declare) */
int madvise(void *address, size_t length, int advice);
#ifndef MADV_DONTNEED
#define MADV_DONTNEED 4
#endif
#endif

enum
{
	/* (the other builds' Halo 3 tag cache: halo_port_capacity.h) */
	H3_TAG_CACHE_FILLED_SIZE = 0x6000000
};

/* (an offset in the tag cache) nothing past it has been written since it was last cleared */
static unsigned long h3_tag_cache_written;

/* size bytes at at zeros again, written the first of them that may hold anything else (at or past at) */
static void h3_tag_cache_zero(unsigned char *at, unsigned long size, unsigned long written)
{
#ifdef __linux__
	uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE);
	uintptr_t start = (uintptr_t)at, end = start + size;
	uintptr_t first = (start + page - 1) & ~(page - 1), last = end & ~(page - 1);

	/* (the window is the process's own anonymous memory, port/linux/src/xbox_memory.c: pages let go read as zeros
	and are no longer in use - all of them to the end, written or not, at no cost) */
	if (last > first && !madvise((void *)first, last - first, MADV_DONTNEED))
	{
		memset(at, 0, first - start);
		memset((void *)last, 0, end - last);
		return;
	}
#endif
	memset(at, 0, written < size ? written : size);
}
#endif

#ifdef HALO_HALO2
boolean halo3_mode_tag_cache_fill(
	void *tag_cache,
	void *start,
	unsigned long size)
{
#ifdef HALO_PORT_H3_WHOLE_LEVELS
	unsigned char *base = tag_cache;
	unsigned long from, to, low, high;

	if (!halo3_mode_active() || (unsigned char *)start < base)
		return FALSE;
	from = (unsigned long)((unsigned char *)start - base);
	to = from + size;
	/* (a fill that starts inside the cache starts where a level's bytes end) */
	if (from > h3_tag_cache_written)
		h3_tag_cache_written = from;
	if (from < H3_TAG_CACHE_FILLED_SIZE)
		memset(base + from, 0xCD, (to < H3_TAG_CACHE_FILLED_SIZE ? to : H3_TAG_CACHE_FILLED_SIZE) - from);
	low = from > H3_TAG_CACHE_FILLED_SIZE ? from : H3_TAG_CACHE_FILLED_SIZE;
	high = to < h3_tag_cache_written ? to : h3_tag_cache_written;
	if (to > low)
		h3_tag_cache_zero(base + low, to - low, high > low ? high - low : 0);
	/* (the whole cache filled: nothing written is left) */
	if (!from && to >= h3_tag_cache_written)
		h3_tag_cache_written = 0;
	return TRUE;
#else
	(void)tag_cache;
	(void)start;
	(void)size;
	return FALSE;
#endif
}
#endif

#ifdef HALO_HALO2
/* (the renderer's, NULL with none: a level's load begins - bgfx makes the
pipelines of its passes it listed before while the loading screen is up,
d3d8_bgfx.inl's bg_h2_pipelines_frame) */
void (*halo_gpu_level_loading)(char const *name) = NULL;
/* (game.c) a map's blocking load under way: the game's start, not the
lobby's precache before it */
static boolean halo2_mode_level_loading;
#endif

void halo2_mode_level_load(
	char const *map_name,
	boolean on)
{
#ifdef HALO_HALO2
	static unsigned char probe[0x800];
	char const *name;
	char file[64];

	halo2_mode_level_loading = on;
	/* (a level whose header the lobby's precache read: Halo 3's loading
	screen up now, as its load begins - in the lobby it stood over the host's
	countdown, 10 s of a bar at 0%, h2_loading.c) */
	if (on && halo3_mode_active() && (name = halo2_mode_file_name(map_name, file, sizeof(file))) != NULL &&
		h3_level_direct_header(name, probe))
	{
		void game_loading_screen_h3_begin(char const *name);

		game_loading_screen_h3_begin(name);
		if (halo_gpu_level_loading)
			halo_gpu_level_loading(name);
	}
#else
	(void)map_name;
	(void)on;
#endif
}

boolean halo2_mode_direct_header(
	char const *map_name,
	void *header)
{
#ifdef HALO_HALO2
	char const *name;
	char file[64];

	if (!halo2_mode_active() || !(name = halo2_mode_file_name(map_name, file, sizeof(file))))
		return FALSE;
	if (halo3_mode_active())
	{
		void game_loading_screen_h3_begin(char const *name);

		if (!h3_level_direct_header(name, header))
			return FALSE;
		/* (its load begins: Halo 3's loading screen up for it, h3_loading_ui.inc -
		for a blocking load alone, halo2_mode_level_load: the lobby's precache
		reads the header too, long before its load; the renderer makes the
		level's listed pipelines then too) */
		if (halo2_mode_level_loading)
			game_loading_screen_h3_begin(name);
		if (halo2_mode_level_loading && halo_gpu_level_loading)
			halo_gpu_level_loading(name);
		return TRUE;
	}
	if (!h2_level_direct_header(name, header))
		return FALSE;
	/* (its load begins: Halo 2's loading screen up for it, h2_loading.c) */
	{
		void h2_loading_level_begin(char const *name);

		h2_loading_level_begin(name);
	}
	if (halo_gpu_level_loading)
		halo_gpu_level_loading(name);
	return TRUE;
#else
	(void)map_name;
	(void)header;
	return FALSE;
#endif
}

boolean halo2_mode_direct_read(
	unsigned long offset,
	unsigned long size,
	void *buffer)
{
#ifdef HALO_HALO2
	return halo3_mode_active() ? h3_level_direct_read(offset, size, buffer) : h2_level_direct_read(offset, size, buffer);
#else
	(void)offset;
	(void)size;
	(void)buffer;
	return FALSE;
#endif
}

void halo2_mode_direct_unload(
	char const *map_name)
{
#ifdef HALO_HALO2
	char file[64];
	char const *name = halo2_mode_file_name(map_name, file, sizeof(file));

	if (name && halo3_mode_active())
	{
		void h3_loading_level_gone(char const *name);

		/* (a level let go before it was in - a load that failed: its loading screen with it) */
		h3_loading_level_gone(name);
		h3_level_direct_unload_named(name);
	}
	else if (name)
		h2_level_direct_unload_named(name);
#else
	(void)map_name;
#endif
}

boolean halo2_mode_direct_make(
	char const *map_name,
	void *tags,
	unsigned long room,
	void *header,
	char *why,
	long why_size)
{
#ifdef HALO_HALO2
	unsigned long held = 0, peak = 0;
	char file[64];
	char const *name = halo2_mode_file_name(map_name, file, sizeof(file));
	boolean made, kept;

	if (!name)
	{
		snprintf(why, (size_t)why_size, "%s is no Halo 2 map's name", map_name ? map_name : "?");
		return FALSE;
	}
	/* (a Halo 3 level whose cache slot was kept from an earlier load - the main menu's after a
	game (END GAME back to the Forge lobby): the slot said "cached", so its resolve, the prepare, was not run
	again and the direct level was another's: "no direct Halo 3 level was prepared for mainmenu", the
	"Couldn't load the map" box. Prepared here as its resolve would have, as h2_level.c does for Halo 2's) */
	if (halo3_mode_active())
	{
		static unsigned char probe[0x800];
		char path[300];

		if (!h3_level_direct_header(name, probe))
		{
			platform_log("halo3: %s: its slot kept from an earlier load, prepared again", name);
			halo2_mode_map_path(map_name, path, sizeof(path));
		}
	}
	/* (a dedicated server: the level it made before and kept, if it is
	still what a make would make - h2_level_keep.h; else made, and kept) */
	{
		char before[80];

		/* (a test's: the program's memory before and after, tools/level_keep_audit.py) */
		snprintf(before, sizeof(before), "pre-%s", name);
		h2_level_keep_audit(before);
	}
	kept = h2_level_keep_take(halo3_mode_active() ? 3 : 2, name, tags, room, header);
	made = kept || (halo3_mode_active() ? h3_level_direct_make(name, tags, room, header, why, why_size) :
		h2_level_direct_make(name, tags, room, header, why, why_size));
	{
		char after[80];

		snprintf(after, sizeof(after), "post-%s", name);
		h2_level_keep_audit(after);
	}
	{
		unsigned long written = halo3_mode_active() ? h3_level_direct_written_take() : 0;

		if (made && !kept)
			h2_level_keep_put(halo3_mode_active() ? 3 : 2, name, tags, room, header, written);
#ifdef HALO_PORT_H3_WHOLE_LEVELS
		/* (how far the make wrote, made or not: the tag cache's next fill clears that much) */
		if (halo3_mode_active())
		{
			if (written > room)
				written = room;
			if (written > h3_tag_cache_written)
				h3_tag_cache_written = written;
		}
#endif
	}
	if (made)
	{
		halo2_mode_header_name(header, map_name);
		unsigned long came_to;

		/* (the room it came to, for its next make this run: header 0x730) */
		memcpy(&came_to, (unsigned char const *)header + 0x730, sizeof(came_to));
		if (halo3_mode_active())
			h3_level_direct_room_remember(name, came_to);
		else
			h2_level_direct_room_remember(name, came_to);
	}
	h2_files_memory_usage(&held, &peak);
	platform_log("%s: %s %s in memory from the player's MCC map, nothing written (the mode's files in memory: "
		"%lu KB, %lu KB at most)%s%s", halo3_mode_active() ? "halo3" : "halo2", map_name,
		kept ? "kept from an earlier make" : made ? "made" : "not made", held / 1024, peak / 1024, made || !why[0] ? "" : ": ",
		made ? "" : why);
	return made;
#else
	(void)map_name;
	(void)tags;
	(void)room;
	(void)header;
	(void)why;
	(void)why_size;
	return FALSE;
#endif
}

#ifdef HALO_HALO2
void h2_sounds_map_loaded(char const *map_name);
void h2_sounds_unloaded(void);
void h2_texture_sidecar_map_loaded(char const *map_name);
void h2_texture_sidecar_unloaded(void);
void h2_texture_source_map_loaded(char const *map_name);
void h2_texture_source_unloaded(void);
int h2_texture_source_owns(long tag_index, long offset);
int h2_texture_source_read(long tag_index, long offset, long size, void *buffer);
int h2_texture_sidecar_owns(long tag_index);
int h2_texture_sidecar_read(long tag_index, long offset, long size, void *buffer);

/* (a Halo 2 level's sources open: its sounds, its bitmaps' pixels) */
static boolean halo2_mode_sources_open;
#endif

#ifdef HALO_HALO2
#include "tag_files/tag_groups.h"

/* this process's resident memory in KB (0 where it is not known) */
#ifdef __linux__
#include <sys/syscall.h>
#include <unistd.h>
#endif
static unsigned long halo2_mode_resident_kb(
	void)
{
	unsigned long kb = 0;
#ifdef __linux__
	/* (read by the system calls themselves: the game's fopen and open take a
	path as one of the game's own files and found no /proc there - the log
	said 0 KB; Android's unistd.h always declares syscall, the C library's
	only for _DEFAULT_SOURCE, which the game's units don't have) */
#ifndef __ANDROID__
	long syscall(long number, ...);
#endif
	char text[2048];
	int fd = (int)syscall(SYS_openat, -100L /* AT_FDCWD */, "/proc/self/status", 0L /* O_RDONLY */);
	long got = fd >= 0 ? read(fd, text, sizeof(text) - 1) : -1;
	char const *at;

	if (fd >= 0)
		close(fd);
	if (got > 0)
	{
		text[got] = 0;
		if ((at = strstr(text, "VmRSS:")) != NULL)
			kb = strtoul(at + 6, NULL, 10);
	}
#endif
	return kb;
}

/* (a Halo 2 or Halo 3 level loaded) its tags' list in the log as one number:
each tag's group, index and name, in order. A joiner makes the level's
objects as the host does, by these indices (h2_net_stamp.c), so two
machines - or a dedicated server made without what only a screen needs
(h2_map_source_headless) and a player's machine - agree on a level when
this number does */
static void halo2_mode_tags_fingerprint(
	char const *map_name)
{
	void *cache_files_tag_instances(long *count);
	unsigned long long hash = 14695981039346656037ULL;
	long i, count = 0;
	struct cache_file_tag_instance const *tags = cache_files_tag_instances(&count);

	if (!tags || count <= 0)
		return;
	for (i = 0; i < count; i++)
	{
		struct cache_file_tag_instance const *tag = &tags[i];
		unsigned long words[2];
		char const *text = tag->name ? (char const *)xbox_pointer(tag->name) : NULL;
		unsigned char const *b;
		int k;

		/* (each word's four bytes low first: the same number on every platform) */
		words[0] = (unsigned long)tag->group_tag & 0xFFFFFFFFUL;
		words[1] = (unsigned long)tag->tag_index & 0xFFFFFFFFUL;
		for (k = 0; k < 8; k++)
			hash = (hash ^ ((words[k / 4] >> (8 * (k % 4))) & 0xFF)) * 1099511628211ULL;
		for (b = (unsigned char const *)(text ? text : ""); *b; b++)
			hash = (hash ^ *b) * 1099511628211ULL;
		hash = (hash ^ 0xFF) * 1099511628211ULL;
	}
	platform_log("halo2: %s: its tags' fingerprint %016llx (%ld tags)", map_name ? map_name : "?", hash, count);
}
#endif

void halo2_mode_level_loaded(
	char const *map_name,
	long scenario_tag_index)
{
#ifdef HALO_HALO2
	char file[64];
	char const *name;

	if (halo2_mode_active())
	{
		boolean h2_map_source_headless(void);

		halo2_mode_tags_fingerprint(map_name);
		h2_level_keep_audit(map_name);
		/* (a dedicated server: what the make freed given back to the system -
		the C heap's free blocks, the Xbox memory's free pages -, which a
		player's machine soon takes again for its textures and sounds) */
		if (h2_map_source_headless())
		{
			unsigned long h2_heap_trim(void);
			unsigned long platform_contiguous_trim(void);
			unsigned long before = halo2_mode_resident_kb(), heap, pages;

			heap = h2_heap_trim();
			pages = platform_contiguous_trim();
			platform_log("halo2: %s: a dedicated server gave back what the level's make freed: %lu KB resident, %lu KB before "
				"(the heap's free blocks %lu KB, the Xbox memory's free pages %lu KB)", map_name ? map_name : "?",
				halo2_mode_resident_kb(), before, heap, pages);
		}
	}

	/* (the last map's physics props' kinds forgotten, whatever this map is:
	a Halo 2 level reads its own below, ragdolls_props.c) */
	ragdolls_props_map_loaded(NULL);
	/* (a map loaded: the mode's per-map answers asked again - consecutive
	maps' scenarios can have the same tag index; Halo 2's loading screen, if
	it was up for the load, taken down) */
	if (halo2_mode_active())
	{
		void game_loading_screen_end(void);

		halo2_mode_map_loaded();
		/* (Halo 3's loading screen its own, h3_loading_ui.inc) */
		if (!halo3_mode_active())
			game_loading_screen_end();
		else
		{
			void h3_loading_level_in(void);

			/* (kept up to the level's first frame, its bar on: h2_loading.c) */
			h3_loading_level_in();
		}
	}
	/* (a Halo 3 level's pixels are its make's, h3_level.c; its sounds are
	given Halo 3's here, h3_sound.c) */
	if (halo3_mode_active())
	{
		void h3_sounds_map_loaded(char const *map_name);
		void h3_phantoms_level_loaded(char const *map_name);

		if ((name = halo2_mode_file_name(map_name, file, sizeof(file))) != NULL)
			h3_sounds_map_loaded(name);
		/* (and its gravity lifts and man cannons: h2_phantoms.c) */
		h3_phantoms_level_loaded(name);
		/* (and Halo 3's gravity: h3_gameplay.c) */
		{
			void h3_gameplay_map_loaded(char const *map_name);

			h3_gameplay_map_loaded(name);
		}
		return;
	}
	/* (installed: the level's own name asked, an MCC Workshop map's too) */
	if (!(name = halo2_mode_file_name(map_name, file, sizeof(file))) ||
		!halo2_mode_map_installed(map_name))
	{
		return;
	}
	/* (as Project Ark's cache_files.c: the sounds, then the bitmaps full
	size made again on demand - the PC's -, then those left in the
	player's textures.dat, read from there) */
	/* (and, as Ark's cache_files.c, in its order: the characters' part
	palettes; the level's AI, before its sounds, which carry its dialogue;
	the large textures' bases; Halo 2's gravity; the gravity lifts; the
	multiplayer rules - spawn influences, zones, starting grenades - and the
	HUD's multiplayer images; the weapons' dual wielding, recoil and heat;
	the overshields; the globals' player values; then the shared open of the
	MCC map let go; its crates' physics after the player physics
	(ragdolls_props.c)) */
	{
		void h2_bipeds_part_palettes(void);
		void h2_ai_map_loaded(char const *map_name);
		void h2_texture_stream_map_loaded(char const *map_name);
		void h2_texture_source_report(void);
		void h2_player_physics_map_loaded(char const *scenario_name);
		void h2_phantoms_map_loaded(char const *map_name);
		void h2_rules_map_loaded(char const *map_name);
		void h2_hud_mp_preload(void);
		void h2_weapon_fields_map_loaded(char const *map_name);
		void h2_bipeds_overshields_map_loaded(void);
		void h2_bipeds_globals_map_loaded(char const *map_name);
		void h2_cache_keep_end(void);

		h2_bipeds_part_palettes();
		h2_ai_map_loaded(name);
		h2_sounds_map_loaded(name);
		h2_texture_sidecar_map_loaded(name);
		h2_texture_source_map_loaded(name);
		h2_texture_stream_map_loaded(name);
		h2_texture_source_report();
		/* (the scenario just loaded, as Ark's cache_files.c gives it: the
		global scenario index is set only once the load returns - it was the
		menu's, and every Halo 2 level played with Halo CE's gravity and none
		of the h2_player_physics_level rules) */
		h2_player_physics_map_loaded(scenario_tag_index != NONE ? tag_get_name(scenario_tag_index) : "");
		ragdolls_props_map_loaded(name);
		h2_phantoms_map_loaded(name);
		h2_rules_map_loaded(name);
		h2_hud_mp_preload();
		h2_weapon_fields_map_loaded(name);
		h2_bipeds_overshields_map_loaded();
		h2_bipeds_globals_map_loaded(name);
		h2_cache_keep_end();
	}
	/* (what the make freed given back to the system - h3_memory.c) */
	{
		void h2_memory_level_loaded(void);

		h2_memory_level_loaded();
	}
	halo2_mode_sources_open = TRUE;
#else
	(void)map_name;
#endif
}

void halo2_mode_level_sounds_unloaded(
	void)
{
#ifdef HALO_HALO2
	if (halo2_mode_sources_open)
		h2_sounds_unloaded();
	/* (a Halo 3 level's own sound stopped: h3_sound1.c) */
	{
		void h3_sound1_level_unloaded(void);

		h3_sound1_level_unloaded();
	}
#endif
}

void halo2_mode_level_unloaded(
	void)
{
#ifdef HALO_HALO2
	/* (the sound tables, now that the sound cache has let go of their
	permutations: h2_sound.c) */
	{
		void h2_sounds_released(void);

		h2_sounds_released();
	}
	{
		void h2_menu_map_unloaded(void);

		/* (the level's menu textures go with it) */
		if (halo2_mode_game() == 2)
			h2_menu_map_unloaded();
	}
	{
		void h2_emblem_map_unloaded(void);

		/* (the players' emblems' textures, with its texture memory) */
		h2_emblem_map_unloaded();
	}
	if (!halo2_mode_sources_open)
		return;
	{
		void h2_dialogue_dispose(void);
		void h2_cache_keep_end(void);

		/* (the AI's dialogue with the level, as Ark's) */
		h2_dialogue_dispose();
		h2_cache_keep_end();
	}
	h2_texture_sidecar_unloaded();
	h2_texture_source_unloaded();
	halo2_mode_sources_open = FALSE;
#endif
}

boolean halo2_mode_bitmap_read(
	long tag_index,
	long offset,
	long size,
	void *buffer,
	boolean *read)
{
#ifdef HALO_HALO2
	boolean h2_map_source_headless(void);

	if (!halo2_mode_sources_open || tag_index == NONE)
		return FALSE;
	/* (a dedicated server draws nothing: its textures' reads are zeros, none
	made again from the map - h2_map_source_headless) */
	if (h2_map_source_headless() && (h2_texture_sidecar_owns(tag_index) || h2_texture_source_owns(tag_index, offset)))
	{
		memset(buffer, 0, (size_t)size);
		*read = TRUE;
		return TRUE;
	}
	if (h2_texture_sidecar_owns(tag_index))
	{
		*read = h2_texture_sidecar_read(tag_index, offset, size, buffer) ? TRUE : FALSE;
		return TRUE;
	}
	if (h2_texture_source_owns(tag_index, offset))
	{
		*read = h2_texture_source_read(tag_index, offset, size, buffer) ? TRUE : FALSE;
		return TRUE;
	}
	return FALSE;
#else
	(void)tag_index;
	(void)offset;
	(void)size;
	(void)buffer;
	(void)read;
	return FALSE;
#endif
}

boolean halo2_mode_pixels_range_contains(
	long offset,
	long size)
{
#ifdef HALO_HALO2
	extern boolean cache_file_open_is_direct(void);
	unsigned long base = 0x40000000UL, range = 0x30000000UL; /* (h2_texture_source.h) */

	return halo2_mode_active() && cache_file_open_is_direct() && size >= 0 && (unsigned long)offset >= base &&
		(unsigned long)offset - base < range && (unsigned long)size <= range - ((unsigned long)offset - base);
#else
	(void)offset;
	(void)size;
	return FALSE;
#endif
}

boolean halo2_mode_tags_made(
	void const *header,
	void *tags,
	unsigned long *tag_data_size,
	unsigned long room,
	char const *map_name)
{
#ifdef HALO_HALO2
	if (!halo2_mode_active())
		return TRUE;
	return h2_load_tags_make(header, tags, tag_data_size, room, map_name);
#else
	(void)header;
	(void)tags;
	(void)tag_data_size;
	(void)room;
	(void)map_name;
	return TRUE;
#endif
}

long halo2_mode_file_length_limit(
	void const *header)
{
	unsigned long marker;

	memcpy(&marker, (unsigned char const *)header + 0x700, sizeof(marker));
	return halo3_mode_active() && marker == 0x68336C76UL /* 'h3lv' */ ? 0x7F000000L : 0x11600000L;
}

void halo2_mode_tags_check_begin(
	void)
{
#ifdef HALO_HALO2
	void tag_validate_allow_graph_animations(boolean allowed);
	boolean h3_level_direct_loaded(void);

	/* (Project Ark's cache_files.c: a Halo 3 level's animation graphs past
	the Xbox's 256 animations - its player graph's 591-599 -, the rest of its
	blocks at the game's maximums; HALO_H3_TOOL_MAXIMUMS=0 cuts them) */
	{
		char const *setting = getenv("HALO_H3_TOOL_MAXIMUMS");

		tag_validate_allow_graph_animations(halo3_mode_active() && h3_level_direct_loaded() &&
			!(setting && !atoi(setting)) ? TRUE : FALSE);
	}
#endif
}

long halo2_mode_tags_check_size(
	long tag_data_size)
{
#ifdef HALO_HALO2
	long h3_level_parts_check_size(long tag_data_size);

	if (halo3_mode_active())
		return h3_level_parts_check_size(tag_data_size);
#endif
	return tag_data_size;
}

void halo2_mode_tags_checked(
	long tag_data_size)
{
#ifdef HALO_HALO2
	void tag_validate_tag_data_size_set(long tag_data_size);
	void tag_validate_allow_graph_animations(boolean allowed);

	if (halo3_mode_active())
		tag_validate_tag_data_size_set(tag_data_size);
	tag_validate_allow_graph_animations(FALSE);
#else
	(void)tag_data_size;
#endif
}

unsigned long halo2_mode_tag_cache_size(
	unsigned long halo_size)
{
#ifdef HALO_HALO2
	/* (TAG_CACHE_MAXIMUM_SIZE: physical_memory_map.h. Halo 3 mode's, 96 MB:
	a Halo 3 mission's own tags are 45-60 MB - its whole sandbox -, and a
	structure BSP's part goes after them: The Ark's 60 MB of tags and 22 MB
	BSP and The Covenant's 49 MB and 28 MB were "too big for the tag cache"
	at 64 MB. HALO3_MODE_TAG_CACHE_SIZE, halo2_mode.h: more in the 64-bit
	desktop clients, for the multiplayer levels whose instanced geometry
	did not fit) */
	if (halo3_mode_active())
		return HALO3_MODE_TAG_CACHE_SIZE;
	return halo2_mode_active() ? HALO2_MODE_TAG_CACHE_SIZE : halo_size;
#else
	return halo_size;
#endif
}

unsigned long halo2_mode_game_state_base(
	unsigned long halo_base)
{
#ifdef HALO_HALO2
	/* (the tag cache 0x803A6000 to 0x843A6000; Project Ark's place. Halo 3
	mode's larger one ends at 0x863A6000 - higher in the 64-bit desktop
	clients -: the game state just above it) */
	if (halo3_mode_active())
		return (0x803A6000UL + HALO3_MODE_TAG_CACHE_SIZE + 0xFFFFFUL) & ~0xFFFFFUL;
	return halo2_mode_active() ? (0x803A6000UL + HALO2_MODE_TAG_CACHE_SIZE + 0xFFFFFUL) & ~0xFFFFFUL : halo_base;
#else
	return halo_base;
#endif
}

#ifdef HALO_HALO2
/* Halo 3's files in use are one set, MCC's or the Xbox 360's (halo2_files.h:
the found folder's, told by its shared.map), and a map plays only with its
own set's shared maps. A folder may hold files of both (MCC's maps with the
disc's mainmenu.map, a disc's folder with some of MCC's maps): whether a
Halo 3 map's format is the set's in use. Either when the set isn't known; the
sets' names are halo2_files.h's HALO2_FILES_SET_* */
static boolean halo3_mode_format_in_use(
	short format)
{
	char const *set = halo3_files_set();

	if (format != _map_format_halo3_mcc && format != _map_format_halo3_xbox360)
		return FALSE;
	if (!set)
		return TRUE;
	return format == (!strcmp(set, "xbox360") ? _map_format_halo3_xbox360 : _map_format_halo3_mcc);
}
#endif

boolean halo2_mode_map_installed(
	char const *map_name)
{
#ifdef HALO_HALO2
	char source[300];
	short format;

	if (!halo2_mode_active() || !halo2_mode_map_source(map_name, source, sizeof(source), NULL))
		return FALSE;
	format = map_format_of_file(source);
	if (halo3_mode_active())
		return halo3_mode_format_in_use(format);
	return format == _map_format_halo2_mcc || format == _map_format_halo2_xbox;
#else
	(void)map_name;
	return FALSE;
#endif
}

#if defined(HALO_HALO2) && defined(HALO_CONSOLE_LEVELS_CLOSED)
static boolean halo2_mode_level_closed(char const *map_name, char *reason, long reason_size);
#endif

/* (cache_files_map_loadable) a map the mode does not play: Halo 1's own, a
Custom Edition or MCC Halo 1 map, named at the console (map_name), in
init.txt or by a game's settings. Its game would run Halo 1's level with
the mode's hooks on, which ask for the mode rather than the level, so it
would not play as Halo 1 does. Halo's ui map stays: Halo 3 mode's menus
are on it */
boolean halo2_mode_refuses_map(
	char const *map_name,
	char *reason,
	long reason_size)
{
#ifdef HALO_HALO2
	char const *name, *slash;
	int title;

	if (!halo2_mode_active() || !map_name || !map_name[0])
		return FALSE;
	slash = strrchr(map_name, '\\');
	name = slash ? slash + 1 : map_name;
	if (!_stricmp(name, "ui"))
		return FALSE;
#ifdef HALO_CONSOLE_LEVELS_CLOSED
	/* (a level the console's build keeps closed: its reason, whatever asked for it) */
	if (halo2_mode_level_closed(map_name, reason, reason_size))
		return TRUE;
#endif
	if (halo2_mode_map_installed(map_name))
		return FALSE;
	/* (an MCC Workshop map that can't be played: why, in one line) */
	{
		struct halo2_mode_workshop const *workshop = halo2_mode_workshop_map(map_name);

		if (workshop && !workshop->ok)
		{
			error(_error_silent, "halo2: Workshop map %s refused: %s", map_name, workshop->why);
			if (reason && reason_size > 0)
				snprintf(reason, (size_t)reason_size, "%s", workshop->why);
			return TRUE;
		}
	}
	/* (Halo 3's, of the set of files not in use: said so) */
	if (halo3_mode_active())
	{
		char source[300], file[64];
		char const *own = halo2_mode_file_name(map_name, file, sizeof(file));
		short format = own && snprintf(source, sizeof(source), "%s%s.map", HALO3_MODE_MAPS_PATH, own) < (int)sizeof(source) ?
			map_format_of_file(source) : NONE;

		if (format == _map_format_halo3_mcc || format == _map_format_halo3_xbox360)
		{
			boolean mcc = format == _map_format_halo3_mcc;

			error(_error_silent, "halo3: %s is one of %s Halo 3 files, and the files in use are %s: refused", map_name,
				mcc ? "MCC's" : "the Xbox 360's", mcc ? "the Xbox 360's" : "MCC's");
			if (reason && reason_size > 0)
				snprintf(reason, (size_t)reason_size, "%s is one of %s Halo 3 files. This game is playing %s.", name,
					mcc ? "MCC's" : "the Xbox 360's", mcc ? "the Xbox 360 files" : "MCC's files");
			return TRUE;
		}
	}
	title = halo3_mode_active() ? 3 : 2;
	error(_error_silent, "halo2: %s is no Halo %d map: refused (Halo %d mode plays its own maps)", map_name, title, title);
	if (reason && reason_size > 0)
		snprintf(reason, (size_t)reason_size, "%s is not a Halo %d map.", name, title);
	return TRUE;
#else
	(void)map_name;
	(void)reason;
	(void)reason_size;
	return FALSE;
#endif
}

#ifdef HALO_HALO2
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
char const *cache_file_loaded_map_name(void);

/* what map_name's file (a level name's last part, or a file's stem) in a
title's (2, 3) folder is: a stock map, or a custom map with its package
(halo2/mcc_custom_map.h); FALSE if the name is no file's. Its identity is
the package and the file's stem, never the header's name or scenario path:
Coldsnap's header says snowbound and it is still Coldsnap */
static boolean halo2_mode_custom_map_of(
	int title,
	char const *map_name,
	struct mcc_custom_map *map)
{
	char source[300], path[1024], file[64];
	char const *name;

	/* (an MCC Workshop item's: its own file, halo2_mode_map_source) */
	if (title == halo2_mode_game() && halo2_mode_workshop_map(map_name))
	{
		if (!halo2_mode_map_source(map_name, source, sizeof(source), NULL))
			return FALSE;
	}
	else if (!(name = halo2_mode_file_name(map_name, file, sizeof(file))) ||
		snprintf(source, sizeof(source), "%s%s.map", title == 3 ? HALO3_MODE_MAPS_PATH : HALO2_MODE_MAPS_PATH,
			name) >= (int)sizeof(source))
	{
		return FALSE;
	}
	platform_translate_path(source, path, sizeof(path));
	if (!mcc_custom_map_find(title, path, lang_current(), map))
		return FALSE;
	/* (said once a run for each custom map) */
	if (map->custom)
	{
		static char said[32][MCC_CUSTOM_MAP_STEM_SIZE + 4];
		static int said_count;
		int k;

		for (k = 0; k < said_count && (said[k][0] != (char)title || strcmp(said[k] + 1, map->stem)); k++)
			;
		if (k == said_count && said_count < 32)
		{
			said[said_count][0] = (char)title;
			snprintf(said[said_count] + 1, MCC_CUSTOM_MAP_STEM_SIZE + 3, "%s", map->stem);
			said_count++;
			if (map->package[0])
				platform_log("halo%d: %s is a custom map, not a stock one: \"%s\", Workshop item %llu, version %u.%u.%u%s", title,
					map->stem, map->name, map->workshop_id, map->version[0], map->version[1], map->version[2],
					map->map_json[0] ? "" : " (no map JSON names it)");
			else
				platform_log("halo%d: %s is a custom map, not a stock one (no package beside it)", title, map->stem);
		}
	}
	return TRUE;
}
#endif

boolean halo2_mode_map_custom(
	char const *map_name)
{
#ifdef HALO_HALO2
	struct mcc_custom_map map;

	return halo2_mode_active() && halo2_mode_map_installed(map_name) &&
		halo2_mode_custom_map_of(halo3_mode_active() ? 3 : 2, map_name, &map) && map.custom;
#else
	(void)map_name;
	return FALSE;
#endif
}

#ifdef HALO_HALO2
/* text into out (size bytes), cut where it doesn't fit, never inside a
UTF-8 character */
static void halo2_mode_copy_utf8(
	char *out,
	long size,
	char const *text)
{
	size_t length = strlen(text);

	if (!out || size <= 0)
		return;
	if (length >= (size_t)size)
	{
		length = (size_t)size - 1;
		while (length && ((unsigned char)text[length] & 0xC0) == 0x80)
			length--;
	}
	memcpy(out, text, length);
	out[length] = 0;
}
#endif

boolean halo2_mode_custom_map_text(
	char const *map_name,
	char *name,
	long name_size,
	char *description,
	long description_size)
{
#ifdef HALO_HALO2
	struct mcc_custom_map map;

	if (!halo2_mode_map_custom(map_name) || !halo2_mode_custom_map_of(halo3_mode_active() ? 3 : 2, map_name, &map))
		return FALSE;
	halo2_mode_copy_utf8(name, name_size, map.name[0] ? map.name : map.stem);
	halo2_mode_copy_utf8(description, description_size, map.description);
	return TRUE;
#else
	(void)map_name;
	(void)name;
	(void)name_size;
	(void)description;
	(void)description_size;
	return FALSE;
#endif
}

boolean halo2_mode_loaded_map_custom(
	void)
{
#ifdef HALO_HALO2
	static unsigned long generation = 0xFFFFFFFFUL;
	static boolean custom;

	/* (asked again once another map loads) */
	if (generation != halo_map_generation)
	{
		generation = halo_map_generation;
		custom = halo2_mode_map_custom(cache_file_loaded_map_name());
	}
	return halo2_mode_active() && custom;
#else
	return FALSE;
#endif
}

/* whether map_name is one of a title's (2: Halo 2, 3: Halo 3) multiplayer
maps in the player's files of that title, whichever game this copy plays now
(the game list's games: titles.c; a Halo 3 mode server's playlist) */
static boolean halo2_mode_title_files_multiplayer_map(
	int title,
	char const *map_name)
{
#ifdef HALO_HALO2
	char const *name;
	char path[300], file[64];
	struct map_loader_entry entry;
	struct mcc_custom_map custom;

	if (!(title == 3 ? halo3_files_folder(NULL, 1024) : halo2_files_folder(NULL, 1024)))
		return FALSE;
	/* (an MCC Workshop item's: its own file, halo2_mode_map_source) */
	if (title == halo2_mode_game() && halo2_mode_workshop_map(map_name))
	{
		if (!halo2_mode_map_source(map_name, path, sizeof(path), NULL) || !map_loader_for_file(path, &entry))
			return FALSE;
	}
	else if (!(name = halo2_mode_file_name(map_name, file, sizeof(file))) ||
		snprintf(path, sizeof(path), "%s%s.map", title == 3 ? HALO3_MODE_MAPS_PATH : HALO2_MODE_MAPS_PATH,
			name) >= (int)sizeof(path) ||
		!map_loader_for_file(path, &entry))
	{
		return FALSE;
	}
	if (title == 3)
	{
		/* (the scenario's own type, its header's copy: 1 for every stock
		multiplayer level, under levels\multi or levels\dlc, and for the
		ones built with the Editing Kit, whose scenarios may be anywhere; 0
		for the campaign's, 2 for the front end's, 3 and 4 for the shared
		maps) */
		if (!halo3_mode_format_in_use(entry.format))
			return FALSE;
		/* (a custom map listed in its package's MultiplayerMaps is one, wherever
		its scenario's path is: Koi Swamp's is levels\mod_levels\...) */
		if (halo2_mode_custom_map_of(title, map_name, &custom) && custom.custom && custom.map_json[0])
			return TRUE;
		return entry.scenario[0] && entry.scenario_type == _map_loader_scenario_multiplayer;
	}
	if (entry.format != _map_format_halo2_mcc && entry.format != _map_format_halo2_xbox)
	{
		return FALSE;
	}
	if (halo2_mode_custom_map_of(title, map_name, &custom) && custom.custom && custom.map_json[0])
		return TRUE;
	/* (a campaign level's scenario is under scenarios\solo; the shared maps
	hold none) */
	return entry.scenario[0] && !strstr(entry.scenario, "\\solo\\");
#else
	(void)title;
	(void)map_name;
	return FALSE;
#endif
}

boolean halo2_mode_multiplayer_map(
	char const *map_name)
{
	int game = halo2_mode_game();

	return (game == 2 || game == 3) && halo2_mode_title_files_multiplayer_map(game, map_name);
}

int halo2_mode_title_has_map(
	int title,
	char const *map_name)
{
	return (title == 2 || title == 3) && halo2_mode_title_files_multiplayer_map(title, map_name);
}

int halo2_mode_title_of_map(
	char const *map_name)
{
	/* (a map of both, zanzibar, is this copy's own title's in Halo 3 mode,
	else Halo 2's) */
#ifdef HALO_HALO2
	/* (a Halo 3 campaign level: a network co-op game's, h3_coop.c) */
	{
		extern boolean h3_coop_campaign_level(char const *map_name);

		if (halo2_mode_game() == 3 && h3_coop_campaign_level(map_name))
			return 3;
	}
#endif
	if (halo2_mode_game() == 3)
		return halo2_mode_title_files_multiplayer_map(3, map_name) ? 3 :
			halo2_mode_title_files_multiplayer_map(2, map_name) ? 2 : 0;
	if (halo2_mode_title_files_multiplayer_map(2, map_name))
		return 2;
	if (halo2_mode_title_files_multiplayer_map(3, map_name))
		return 3;
#ifdef HALO_HALO2
	/* (a Halo 2 campaign level: a network co-op game's, by its scenario's
	path - the campaign's level names, not the files here) */
	{
		extern long h2_campaign_level_index(char const *map_name);

		if (h2_campaign_level_index(map_name) != NONE)
			return 2;
	}
#endif
	return 0;
}

#ifdef HALO_HALO2
/* (tests, HALO_MADE_TAGS_LOG=1: a Halo 2 or Halo 3 level's tags as made
and loaded, by number - their group and name -, for two machines' tags
to be compared: a network game needs the same numbers on each; logged when
a map loads and again by the network test once its game is under way) */
void halo2_mode_made_tags_log(
	void)
{
	if ((halo2_mode_active() || halo3_mode_active()) && getenv("HALO_MADE_TAGS_LOG") && atoi(getenv("HALO_MADE_TAGS_LOG")))
	{
		struct tag_iterator iterator;
		long tag, count = 0;

		tag_iterator_new(&iterator, NONE);
		while ((tag = tag_iterator_next(&iterator)) != NONE)
		{
			unsigned long group = tag_get_group_tag(tag);
			char const *name = tag_get_name(tag);

			platform_log("made tag %ld %c%c%c%c %s", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(tag), (int)(group >> 24 & 0xFF),
				(int)(group >> 16 & 0xFF), (int)(group >> 8 & 0xFF), (int)(group & 0xFF), name ? name : "");
			count++;
		}
		platform_log("made tags: %ld", count);
	}
}
#endif

void halo2_mode_map_loaded(
	void)
{
#ifdef HALO_HALO2
	halo_map_generation++;
	halo_scenario_generation++;
	halo2_mode_made_tags_log();
#endif
}

/* Halo 2's multiplayer and campaign levels as its menus name them, by file;
a map not here is named by its file */
static struct
{
	char const *file;
	char const *title;
} const halo2_mode_titles[] =
{
	{ "ascension", "Ascension" }, { "backwash", "Backwash" }, { "beavercreek", "Beaver Creek" },
	{ "burial_mounds", "Burial Mounds" }, { "coagulation", "Coagulation" }, { "colossus", "Colossus" },
	{ "containment", "Containment" }, { "cyclotron", "Ivory Tower" }, { "deltatap", "Sanctuary" },
	{ "derelict", "Desolation" }, { "dune", "Relic" }, { "elongation", "Elongation" }, { "foundation", "Foundation" },
	{ "gemini", "Gemini" }, { "headlong", "Headlong" }, { "highplains", "Tombstone" }, { "lockout", "Lockout" },
	{ "midship", "Midship" }, { "needle", "Uplift" }, { "street_sweeper", "District" }, { "triplicate", "Terminal" },
	{ "turf", "Turf" }, { "warlock", "Warlock" }, { "waterworks", "Waterworks" }, { "zanzibar", "Zanzibar" },
	{ "00a_introduction", "The Heretic" }, { "01a_tutorial", "The Armory" }, { "01b_spacestation", "Cairo Station" },
	{ "03a_oldmombasa", "Outskirts" }, { "03b_newmombasa", "Metropolis" }, { "04a_gasgiant", "The Arbiter" },
	{ "04b_floodlab", "The Oracle" }, { "05a_deltaapproach", "Delta Halo" }, { "05b_deltatowers", "Regret" },
	{ "06a_sentinelwalls", "Sacred Icon" }, { "06b_floodzone", "Quarantine Zone" }, { "07a_highcharity", "Gravemind" },
	{ "07b_forerunnership", "High Charity" }, { "08a_deltacliffs", "Uprising" }, { "08b_deltacontrol", "The Great Journey" },
};

/* Halo 3's multiplayer maps as its menus name them, by file */
static struct
{
	char const *file;
	char const *title;
} const halo2_mode_halo3_titles[] =
{
	{ "riverworld", "Valhalla" }, { "cyberdyne", "The Pit" }, { "construct", "Construct" },
	{ "guardian", "Guardian" }, { "isolation", "Isolation" }, { "salvation", "Epitaph" },
	{ "snowbound", "Snowbound" }, { "chill", "Narrows" }, { "deadlock", "High Ground" },
	{ "shrine", "Sandtrap" }, { "zanzibar", "Last Resort" },
};

/* a listed game's map as its title's menus name it: Halo 3's (3) or Halo
2's (else), by file; a map not known is named by its file */
#ifdef HALO_HALO2
/* a custom map's own name (its JSON's Title), kept a while for the caller;
NULL for a stock map or one with no name. A custom map never takes a stock
map's name, even with a stock map's file name */
static char const *halo2_mode_custom_map_title(
	int title,
	char const *file,
	boolean *custom)
{
	static char names[4][MCC_CUSTOM_MAP_NAME_SIZE];
	static int next;
	struct mcc_custom_map map;
	char *name;

	*custom = FALSE;
	if (!file || !file[0] || !halo2_mode_custom_map_of(title, file, &map) || !map.custom)
		return NULL;
	*custom = TRUE;
	if (!map.name[0])
		return NULL;
	name = names[next];
	next = (next + 1) % 4;
	snprintf(name, MCC_CUSTOM_MAP_NAME_SIZE, "%s", map.name);
	return name;
}
#endif

char const *halo2_mode_title_map_title(
	int title,
	char const *file)
{
	size_t index;
#ifdef HALO_HALO2
	boolean custom;
	char const *named;

	if (title == 3 && ((named = halo2_mode_custom_map_title(3, file, &custom)) != NULL || custom))
		return named ? named : file;
#endif

	if (title != 3)
		return halo2_mode_map_title(file);
	for (index = 0; file && index < sizeof(halo2_mode_halo3_titles) / sizeof(*halo2_mode_halo3_titles); index++)
		if (!_stricmp(halo2_mode_halo3_titles[index].file, file))
			return halo2_mode_halo3_titles[index].title;
	return file;
}

char const *halo2_mode_map_title(
	char const *file)
{
	size_t index;
#ifdef HALO_HALO2
	boolean custom;
	char const *named = halo2_mode_custom_map_title(2, file, &custom);

	if (named || custom)
		return named ? named : file;
#endif

	for (index = 0; file && index < sizeof(halo2_mode_titles) / sizeof(*halo2_mode_titles); index++)
		if (!_stricmp(halo2_mode_titles[index].file, file))
			return halo2_mode_titles[index].title;
	return file;
}

#ifdef HALO_HALO2
struct halo2_mode_list
{
	boolean campaign;
	void (*found)(char const *file, char const *title, void *context);
	void *context;
	long count;
};

static void halo2_mode_list_found(
	struct map_loader_entry const *entry,
	char const *name,
	struct halo2_mode_list *list)
{
	char file[64];
	size_t length = strlen(name);
	boolean campaign;

	if (entry->format != _map_format_halo2_mcc && entry->format != _map_format_halo2_xbox)
		return;
	if (length < 5 || length - 4 >= sizeof(file))
		return;
	memcpy(file, name, length - 4);
	file[length - 4] = 0;
	/* (a campaign level's scenario is under scenarios\solo) */
	campaign = strstr(entry->scenario, "\\solo\\") != NULL;
	if (campaign != list->campaign)
		return;
	list->found(file, halo2_mode_map_title(file), list->context);
	list->count++;
}
#endif

long halo2_mode_list_maps(
	boolean campaign,
	void (*found)(char const *file, char const *title, void *context),
	void *context)
{
#ifdef HALO_HALO2
	char folder[1024], name[256], path[1300];
	struct halo2_mode_list list;
	void *directory;

	if (halo2_mode_game() != 2 || !halo2_files_folder(folder, sizeof(folder) - 1))
		return 0;
	strcat(folder, "/");
	list.campaign = campaign;
	list.found = found;
	list.context = context;
	list.count = 0;
	/* (the folder read by its own path - the port's directory reads: a
	32-bit readdir fails on a folder of 64-bit inode numbers -, each map by
	its Xbox path, as the game opens it) */
	if ((directory = posix_directory_open(folder)) != NULL)
	{
		while (posix_directory_next(directory, name, sizeof(name)))
		{
			struct map_loader_entry entry;
			size_t length = strlen(name);

			/* (the shared maps hold no scenario of their own) */
			if (length < 5 || _stricmp(name + length - 4, ".map") || !_stricmp(name, "shared.map") ||
				!_stricmp(name, "single_player_shared.map") || !_stricmp(name, "mainmenu.map") ||
				!_stricmp(name, "campaign.map") ||
				snprintf(path, sizeof(path), "%s%s", HALO2_MODE_MAPS_PATH, name) >= (int)sizeof(path))
			{
				continue;
			}
			if (map_loader_for_file(path, &entry))
				halo2_mode_list_found(&entry, name, &list);
		}
		posix_directory_close(directory);
	}
	return list.count;
#else
	(void)campaign;
	(void)found;
	(void)context;
	return 0;
#endif
}

#ifdef HALO_HALO2
#include "halo2/workshop_map_list.h"
#if HALO_MCC
int steam_workshop_content_folders(char (*folders)[512], int maximum);

/* (halo2_mode_workshop_maps) the list's checks: the map blacklist's
Workshop ids, and the loaders' own (halo2_mode_workshop_map) for the game
being played */
static int halo2_mode_workshop_opted_out(char const *item_id, void *context)
{
	(void)context;
	return workshop_browser_opted_out(item_id);
}

static int halo2_mode_workshop_refused(int title, char const *level, char *why, unsigned long why_size, void *context)
{
	struct halo2_mode_workshop const *workshop;

	(void)context;
	if (title != halo2_mode_game() || !(workshop = halo2_mode_workshop_map(level)))
		return 0;
	if (!workshop->ok)
	{
		snprintf(why, (size_t)why_size, "%s", workshop->why);
		return 1;
	}
	/* (Halo 3's: MCC's maps, which the Xbox 360's set of files doesn't play - halo2_mode_map_installed) */
	if (title == 3)
	{
		char path[160];

		snprintf(path, sizeof(path), "levels\\multi\\%s\\%s", level, level);
		if (!halo2_mode_map_installed(path))
		{
			snprintf(why, (size_t)why_size, "It is one of MCC's Halo 3 maps. This game is playing the Xbox 360 files.");
			return 1;
		}
	}
	return 0;
}
#endif
#endif

int halo2_mode_workshop_maps(
	int title,
	struct workshop_map_entry *entries,
	int most)
{
#if defined(HALO_HALO2) && HALO_MCC
	enum { FOLDERS = 32 };
	static char folders[FOLDERS][512];
	char const *folder_list[FOLDERS];
	struct workshop_map_list_hooks hooks;
	int folder_count, count, kept = 0, opted_out = 0, k;

	if ((title != 2 && title != 3) || title != halo2_mode_game() || !entries || most <= 0)
		return 0;
	folder_count = steam_workshop_content_folders(folders, FOLDERS);
	for (k = 0; k < folder_count; k++)
		folder_list[k] = folders[k];
	memset(&hooks, 0, sizeof(hooks));
	hooks.opted_out = halo2_mode_workshop_opted_out;
	hooks.refused = halo2_mode_workshop_refused;
	hooks.language = lang_current();
	count = workshop_map_list_build(title, folder_list, folder_count, &hooks, entries, most, &opted_out);
	/* (a map that can't be played isn't listed, as a map not in the folder
	isn't: its one line said once a run, h2_menu_make.c's and h3_menu.c's) */
	for (k = 0; k < count; k++)
	{
		if (!entries[k].refused)
		{
			if (kept != k)
				entries[kept] = entries[k];
			kept++;
			continue;
		}
		{
			static char said[32][WORKSHOP_MAP_LIST_LEVEL_SIZE + WORKSHOP_MAP_LIST_ID_SIZE];
			static int said_count;
			char key[WORKSHOP_MAP_LIST_LEVEL_SIZE + WORKSHOP_MAP_LIST_ID_SIZE];
			int s;

			snprintf(key, sizeof(key), "%s %s", entries[k].item_id, entries[k].level);
			for (s = 0; s < said_count && strcmp(said[s], key); s++)
				;
			if (s == said_count && said_count < 32)
			{
				snprintf(said[said_count++], sizeof(said[0]), "%s", key);
				platform_log("halo%d: Workshop map %s (item %s) not listed: %s", title, entries[k].level[0] ? entries[k].level :
					entries[k].stem, entries[k].item_id, entries[k].why);
			}
		}
	}
	platform_log("halo%d: %d Workshop maps listed in %d libraries (%d not playable, %d items kept in MCC by their authors)", title,
		kept, folder_count, count - kept, opted_out);
	return kept;
#else
	(void)title;
	(void)entries;
	(void)most;
	return 0;
#endif
}

#ifdef HALO_HALO2
short h2_map_picture_frame(char const *name, boolean campaign);
boolean h2_map_picture_for_frame(short frame, struct bitmap_data **picture);
#endif

short halo2_mode_map_picture_frame(
	char const *file)
{
#ifdef HALO_HALO2
	return halo2_mode_game() == 2 ? h2_map_picture_frame(file, FALSE) : NONE;
#else
	(void)file;
	return NONE;
#endif
}

boolean halo2_mode_map_picture(
	short frame,
	void **bitmap)
{
#ifdef HALO_HALO2
	*bitmap = NULL;
	return halo2_mode_game() == 2 && h2_map_picture_for_frame(frame, (struct bitmap_data **)bitmap);
#else
	(void)frame;
	*bitmap = NULL;
	return FALSE;
#endif
}

#ifdef HALO_HALO2
boolean h2_menu_scene(void);
int h2_menu_draw(void);
void h2_menu_main_menu_update(void);
int h2_menu_lobby_shown(void);
boolean h2_menu_shell_standing_in(void);
boolean h3_menu_basic_active(void);
boolean h3_menu_basic_shown(void);
/* (h3_menu.c) whether the level up is Halo 3's own front end's, mainmenu.map */
boolean h3_menu_scene(void);
int h3_menu_basic_draw(void const *bounds);
int h2_menu_lobby_draw(void const *bounds);
int h2_menu_lobby_holds_input(void);
boolean h2_menu_pause_open(void);
#endif

/* ---------- the shell: Halo 2's main menu in this engine's main menu's place

In Halo 2 mode the main menu's map is Halo 2's own (scenarios\ui\mainmenu\
mainmenu), loaded as this engine's main menu loads its ui map: every return
to the menus - the start, a game's end, a game left, a join or a load that
failed - comes back to it, and a join begins from it as from this engine's
main menu. Halo's own ui map and its screens are never loaded. Not on a
dedicated server, which has no menus, nor when the player's files have no
Halo 2 main menu (this engine's menus then, as before). HALO_H2_SHELL=0:
the ui map under Halo 2's main menu, as before (a test's comparison) */

#ifdef HALO_HALO2
#define HALO2_MODE_SHELL_MAP "scenarios\\ui\\mainmenu\\mainmenu"

boolean h2_menu_wanted(void);
boolean h2_level_textures_missing(void);

/* Halo 3 mode with no ui.map in the maps folder: this engine's main menu's
map is another in its place - the kit's Xbox bloodgulch.map where it is in
the maps folder, else one of Halo 3's own multiplayer levels (the kit made
from a Custom Edition or MCC bloodgulch.map elsewhere, h2_level.c's
kit_open). It is never seen, heard or pressed - Halo 3's front end stands
over it as over ui.map (h3_shell_standing_in, the basic front end's dark
quad) - and no player is made in it (no game variant, the main menu's).
With ui.map there, as before. HALO_H3_SHELL_LEVEL=<Halo 3 map>: that level
in bloodgulch.map's place (tests) */
static char halo3_mode_shell_map[128];

static boolean halo2_mode_file(char const *folder, char const *name)
{
	char path[160];
	FILE *file;

	snprintf(path, sizeof(path), "%s%s.map", folder, name);
	if (!(file = fopen(path, "rb")))
		return FALSE;
	fclose(file);
	return TRUE;
}

boolean halo3_mode_without_ui_map(void)
{
	static int without = -1;

	if (halo2_mode_game() != 3 || (getenv("HALO_DEDICATED") && getenv("HALO_DEDICATED")[0]))
		return FALSE;
	if (without < 0)
	{
		/* (Halo 3's smaller multiplayer levels first: the main menu's map is loaded at each return to it) */
		static char const *const levels[] = { "cyberdyne", "chill", "guardian", "riverworld", "construct", "isolation",
			"deadlock", "shrine", "salvation", "snowbound", "zanzibar", "armory", "bunkerworld", "chillout", "descent",
			"docks", "fortress", "ghosttown", "lockout", "midship", "sandbox", "sidewinder", "spacecamp", "warehouse" };
		char const *asked = getenv("HALO_H3_SHELL_LEVEL");
		size_t k;

		without = 0;
		if (!halo2_mode_file("d:\\maps\\", "ui"))
		{
			if (asked && asked[0] && strlen(asked) < 40 && !strchr(asked, '\\') && !strchr(asked, '/') &&
				halo2_mode_map_installed(asked))
			{
				snprintf(halo3_mode_shell_map, sizeof(halo3_mode_shell_map), "levels\\multi\\%s\\%s", asked, asked);
			}
			else if (halo2_mode_file("d:\\maps\\", "bloodgulch"))
				snprintf(halo3_mode_shell_map, sizeof(halo3_mode_shell_map), "levels\\test\\bloodgulch\\bloodgulch");
			/* (one of the set of files in use: a folder may hold the other set's too) */
			for (k = 0; !halo3_mode_shell_map[0] && k < sizeof(levels) / sizeof(*levels); k++)
			{
				if (halo2_mode_map_installed(levels[k]))
					snprintf(halo3_mode_shell_map, sizeof(halo3_mode_shell_map), "levels\\multi\\%s\\%s", levels[k], levels[k]);
			}
			without = halo3_mode_shell_map[0] != 0;
			platform_log("halo3: no ui.map in the maps folder: the main menu's map is %s, under Halo 3's front end",
				without ? halo3_mode_shell_map : "none (no bloodgulch.map, no Halo 3 multiplayer level)");
		}
	}
	return without != 0;
}

/* (Halo 3 mode, Chupathingy's own front end - halo3/h3_front_scene.inc -: a multiplayer level of the player's files as
the main menu's map, its background, also where ui.map is there; NULL: none) */
char const *h3_front_scene_map(void);

boolean halo2_mode_shell_active(void)
{
	static int dedicated = -1, off = -1;

	if (halo2_mode_game() == 3)
		return halo3_mode_without_ui_map() || h3_front_scene_map() != NULL;
	if (halo2_mode_game() != 2)
		return FALSE;
	if (dedicated < 0)
	{
		dedicated = getenv("HALO_DEDICATED") && getenv("HALO_DEDICATED")[0];
		off = getenv("HALO_H2_SHELL") && !strcmp(getenv("HALO_H2_SHELL"), "0");
	}
	return !dedicated && !off && h2_menu_wanted() && !h2_level_textures_missing();
}

/* (the caller of a request for the menus, as debug.txt names it: its
function on macOS, its address elsewhere - Dl_info is a GNU extension
there, which this file's headers don't ask for) */
static void halo2_mode_shell_caller(void const *caller, char *text, size_t size)
{
#ifdef __APPLE__
	Dl_info info;

	if (caller && dladdr(caller, &info) && info.dli_sname)
	{
		snprintf(text, size, "%s+0x%lx", info.dli_sname, (unsigned long)((char const *)caller - (char const *)info.dli_saddr));
		return;
	}
#endif
	snprintf(text, size, "%p", caller);
}

/* (main.c, main_load_ui_scenario) the main menu's map: Halo 2's in the
mode, ui_map_name otherwise */
char const *halo2_mode_shell_map(char const *ui_map_name)
{
	if (!halo2_mode_shell_active())
		return ui_map_name;
	if (halo2_mode_game() == 3)
	{
		char const *scene = h3_front_scene_map();

		return scene ? scene : halo3_mode_shell_map;
	}
	return HALO2_MODE_SHELL_MAP;
}

/* (main.c) the menus asked for (what: the request; caller: its return
address) - logged with the caller in the mode. TRUE when Halo 2's main menu
is already this engine's main menu, with no level asked for: nothing to
load again (main_goto_main_menu) */
boolean halo2_mode_shell_note(char const *what, void const *caller, boolean menu_loaded)
{
	extern boolean main_menu_is_active(void);
	boolean h2_menu_scene(void);
	char text[160];
	boolean up;

	if (!halo2_mode_shell_active())
		return FALSE;
	up = menu_loaded && main_menu_is_active() && h2_menu_scene();
	halo2_mode_shell_caller(caller, text, sizeof(text));
	platform_log("halo2 shell: %s from %s: %s", what, text, up ? "Halo 2's main menu is up already" : "Halo 2's main menu");
	return up;
}

/* (main.c, main_set_map_name) a level asked for by name that is Halo's
own ui map: TRUE in the mode - the menus asked for in its place (logged with
the caller) */
boolean halo2_mode_shell_map_name(char const *map_name, void const *caller)
{
	char const *name;
	char text[160];

	if (!map_name || !halo2_mode_shell_active())
		return FALSE;
	name = strrchr(map_name, '\\') ? strrchr(map_name, '\\') + 1 : map_name;
	if (_stricmp(name, "ui"))
		return FALSE;
	halo2_mode_shell_caller(caller, text, sizeof(text));
	platform_log("halo2 shell: the map %s asked for from %s: Halo 2's main menu in its place", map_name, text);
	return TRUE;
}

/* a game joined by its invite from Halo 2's main menu - an invite link
opened, a game picked in Halo 2's game list -, as Online Games joins one
but with none of its screens: the network searching, the invite's host
reached (browser_join), and its game joined once the host advertises it
through the tunnel; Halo 2's menu takes the join as its own
(h2_menu_join_from_outside) and adds its player. Given up, the network let
go, if the host is not reached in HALO2_MODE_INVITE_JOIN_WAIT */
#if !defined(HALO_SERVER)
#define HALO2_MODE_INVITE_JOIN_WAIT 40000UL
#define HALO2_MODE_INVITE_DIGITS 64

static struct
{
	boolean on;
	unsigned long since;
	char invite[HALO2_MODE_INVITE_DIGITS + 1];
} halo2_mode_invite_join;

boolean halo2_mode_join_invite(char const *link, int open)
{
	char const *p2p_invite_link_digits(char const *text);
	int browser_join(const char *invite, int open);
	boolean ui_online_games_start_network(void);
	void h2_menu_join_from_outside(int system_link);
	unsigned long system_milliseconds(void);
	char const *start;
	long length = 0;

	/* (Halo 3 mode: joined from Halo 3's own front end - halo2/h3_net.c -, its custom games lobby the joined game's) */
	if (link && halo3_mode_active() && !(getenv("HALO_DEDICATED") && getenv("HALO_DEDICATED")[0]))
	{
		boolean h3_menu_wanted(void);
		boolean h3_net_join_invite(char const *invite, int open);

		return h3_menu_wanted() && h3_net_join_invite(p2p_invite_link_digits(link) ? p2p_invite_link_digits(link) : link, open);
	}
	if (!link || !halo2_mode_shell_active())
		return FALSE;
	start = p2p_invite_link_digits(link) ? p2p_invite_link_digits(link) : link;
	while (length < HALO2_MODE_INVITE_DIGITS && ((start[length] >= '0' && start[length] <= '9') ||
		((start[length] | 0x20) >= 'a' && (start[length] | 0x20) <= 'f')))
	{
		halo2_mode_invite_join.invite[length] = start[length];
		length++;
	}
	halo2_mode_invite_join.invite[length] = 0;
	/* (at least the host's identifier, an invite's first 12 digits; a join
	needs the whole invite, which a game list's row keeps) */
	if (length < 12)
		return FALSE;
	if (!ui_online_games_start_network())
		platform_log("halo2 shell: the network could not be started for the join");
	if (!browser_join(halo2_mode_invite_join.invite, open))
	{
		platform_log("halo2 shell: the invite was not joined (internet play is off, or the invite is cut short)");
		return FALSE;
	}
	halo2_mode_invite_join.on = TRUE;
	halo2_mode_invite_join.since = system_milliseconds();
	h2_menu_join_from_outside(0);
	platform_log("halo2 shell: joining an invite (%.8s...) from Halo 2's main menu, no screen of this engine's",
		halo2_mode_invite_join.invite);
	return TRUE;
}

/* (each pass of the main loop) that join followed */
static void halo2_mode_invite_join_update(void)
{
	void game_connection_set(short connection);
	long network_game_client_join_invite_host(char const *invite);
	unsigned long system_milliseconds(void);
	long joined;

	if (!halo2_mode_invite_join.on)
		return;
	joined = network_game_client_join_invite_host(halo2_mode_invite_join.invite);
	if (joined > 0)
	{
		halo2_mode_invite_join.on = FALSE;
		platform_log("halo2 shell: the invite's game joined (%lu ms)", system_milliseconds() - halo2_mode_invite_join.since);
	}
	else if (joined < 0 || system_milliseconds() - halo2_mode_invite_join.since > HALO2_MODE_INVITE_JOIN_WAIT)
	{
		halo2_mode_invite_join.on = FALSE;
		platform_log("halo2 shell: the invite's game not joined: %s", joined < 0 ? (network_game_client_refusal()[0] ?
			network_game_client_refusal() : "refused") : "its host did not answer");
		/* (the network let go: Halo 2's menu says the join failed) */
		if (global_network_game_client_get())
			dispose_global_network_game_client();
		game_connection_set(_game_connection_local);
	}
}
#else
/* (a dedicated server joins no game) */
boolean halo2_mode_join_invite(char const *link, int open)
{
	(void)link;
	(void)open;
	return FALSE;
}

static void halo2_mode_invite_join_update(void)
{
}
#endif
#endif

/* ---------- Halo 2's own front end (port/linux/game/halo2/h2_menu.c), the
mode's menus: the engine's calls (halo2_hooks.h), nothing outside the mode */

/* ---------- a Halo 2 level's objects' light (port/linux/game/halo2/h2_lighting.c),
as Project Ark's object_lights.c asks for it */

void halo2_mode_object_lightmap_color(float *color)
{
#ifdef HALO_HALO2
	void h2_lighting_object_lightmap_color(float color[3]);

	if (halo2_mode_game() == 2)
		h2_lighting_object_lightmap_color(color);
#else
	(void)color;
#endif
}

void halo2_mode_object_sky(float const *sky_ambient)
{
#ifdef HALO_HALO2
	void h2_lighting_object_sky(float const rgb[3]);

	/* (its cluster's sky's outdoor ambient, which h2_level.c writes into
	this engine's sky at 0x48: object_lights.c reads it) */
	if (halo2_mode_game() == 2)
		h2_lighting_object_sky(sky_ambient);
#else
	(void)sky_ambient;
#endif
}

int halo2_mode_object_terms(float const *light, float accuracy, float const *diffuse, float *ambient, float *direct,
	float *bounce, float *shadow, float *reflection_tint, float *reflection_alpha)
{
#ifdef HALO_HALO2
	boolean h2_lighting_object_terms(float const light[3], float accuracy, float const diffuse[3], float ambient[3],
		float direct[3], float bounce[3], float shadow[3]);
	boolean h2_lighting_object_halo2(void);
	float h2_lighting_object_env(void);

	if (halo2_mode_game() != 2 || !h2_lighting_object_terms(light, accuracy, diffuse, ambient, direct, bounce, shadow))
		return 0;
	/* (Halo 2's secondary light from the side away from the primary, and
	its reflection: its object env brightness doubled by its pass, the map,
	the shader's tints and the fresnel alone colouring it) */
	if (!h2_lighting_object_halo2())
	{
		/* (the reflection's strength the shader's alone: its env tints and
		brightnesses - the soso's perpendicular and parallel - times the
		cube, not this engine's reflection tint from the object's light
		(object_lights.c: diffuse x3 + 0.5 by the lightmap x2 + 0.25, alpha
		the brightness x1.5 + 0.25), which drew the SMG's bare metal at
		about a third in shade. HALO_H2_MODEL_REFLECTION=ce: as before) */
		static int ce = -1;

		if (ce < 0)
		{
			char const *setting = getenv("HALO_H2_MODEL_REFLECTION");

			ce = setting && !strcmp(setting, "ce");
		}
		if (!ce)
		{
			*reflection_alpha = 1.0f;
			reflection_tint[0] = reflection_tint[1] = reflection_tint[2] = 1.0f;
		}
		return 0;
	}
	*reflection_alpha = 2.0f * h2_lighting_object_env();
	reflection_tint[0] = reflection_tint[1] = reflection_tint[2] = 1.0f;
	return 1;
#else
	(void)light; (void)accuracy; (void)diffuse; (void)ambient; (void)direct; (void)bounce; (void)shadow;
	(void)reflection_tint; (void)reflection_alpha;
	return 0;
#endif
}

/* ---------- a Halo 2 level's game rules (port/linux/game/halo2/h2_rules.c) */

/* a Halo 3 level's vehicles are made as placed, not remapped to the kit's
multiplayer vehicles (game_engine_remap_vehicle made every one NONE: the
placements were allowed, then no vehicle was made) */
int halo2_mode_rules_vehicle_remap(void)
{
#ifdef HALO_HALO2
	char const *setting = getenv("HALO_H3_VARIANT_VEHICLES");

	return halo2_mode_game() == 3 && !(setting && atoi(setting));
#else
	return 0;
#endif
}

int halo2_mode_rules_vehicle_placement(void const *placement, int *allowed)
{
#ifdef HALO_HALO2
	boolean h2_rules_level(void);
	boolean h2_rules_vehicle_placement_allowed(void const *placement);
	boolean h3_placement_rules_vehicle_withheld(void const *placement);

	/* (a Halo 3 level: its map's own vehicles, every one, whatever the
	variant's vehicle set - as Halo 3's game types place a map's vehicles;
	HALO_H3_VARIANT_VEHICLES=1: the variant's set, as before) */
	if (halo2_mode_game() == 3)
	{
		char const *setting = getenv("HALO_H3_VARIANT_VEHICLES");

		if (setting && atoi(setting))
			return 0;
		/* (but one placed for games of the other symmetry: h3_placement_rules.c) */
		if (h3_placement_rules_vehicle_withheld(placement))
		{
			*allowed = 0;
			return 1;
		}
		if (getenv("HALO_H3_VEHICLE_LOG"))
			platform_log("halo3: vehicle placement %p allowed", placement);
		*allowed = 1;
		return 1;
	}
	if (halo2_mode_game() != 2 || !h2_rules_level())
		return 0;
	*allowed = h2_rules_vehicle_placement_allowed(placement) ? 1 : 0;
	return 1;
#else
	(void)placement;
	(void)allowed;
	return 0;
#endif
}

/* (game_engine.c game_engine_remap_vehicle) whether a Halo 2 level's
vehicles are the ones its placements make (1), as Halo 2's "map default"
vehicle set has them: Coagulation's Warthogs, Ghosts and Banshees. This
engine's remap kept only the globals' three multiplayer vehicles (Halo
CE's stand-ins) and, under the stock variants' Warthog set, the stand-in
Warthog alone, so no Halo 2 vehicle was ever made in a multiplayer game.
Which placements a game type gets is h2_rules_vehicle_placement_allowed's;
a variant with no vehicles still has none */
int halo2_mode_rules_vehicles_by_placement(void)
{
#ifdef HALO_HALO2
	boolean h2_rules_level(void);

	return halo2_mode_game() == 2 && h2_rules_level() && !getenv("HALO_H2_VEHICLE_REMAP_OLD");
#else
	return 0;
#endif
}

/* (game_engine.c game_engine_remap_vehicle, combined build) the vehicle a Halo 2
level's placement makes under the variant's vehicle set, or -2 where Halo's own remap decides: "none" makes none; the
stock sets - "map default", and the Warthog set the stock Slayer/CTF variants carry with their teams' sets untouched -
make the map's own vehicles (h2_rules picks them per game type); a set the variant names - Ghosts, the tank, or the
Warthog set with its teams' sets changed - keeps the Halo 2 vehicles of that kind only (Warthog: "warthog"; Ghost:
"ghost"; tank: "scorpion" or "wraith"). set: universal_variant's (game_engine_race.c's _game_engine_vehicles_*:
0 default, 1 none, 2 warthog, 3 ghost, 4 tank); team0/team1: the per-team sets (0 untouched).
HALO_H2_VEHICLE_SET_ALL=1: every placement whatever the set, as mp1 had it */
long halo2_mode_rules_vehicle_set_remap(long vehicle_definition_index, int set, int team0, int team1)
{
#ifdef HALO_HALO2
	char const *name;
	char const *kinds[2] = { NULL, NULL };

	/* (a Halo 3 level: a built-in variant's vehicle set, from the level's own settings - halo2/h3_gametypes.c) */
	if (halo2_mode_game() == 3)
	{
		long h3_gametypes_set_vehicle(long definition_index);

		return h3_gametypes_set_vehicle(vehicle_definition_index);
	}
	if (!halo2_mode_rules_vehicles_by_placement())
		return -2;
	if (set == 1)
		return NONE;
	{
		static int logged_set = -100, logged_team0 = -100, logged_team1 = -100;

		if (set != logged_set || team0 != logged_team0 || team1 != logged_team1)
		{
			platform_log("halo2: vehicles by the variant's set %d (teams %d %d)", set, team0, team1);
			logged_set = set;
			logged_team0 = team0;
			logged_team1 = team1;
		}
	}
	/* (the stock variants carry the Warthog set on the teams too: "untouched" is 0 or the set itself. Halo's own
	"Warthogs" set cannot be told from the stock one: both make the map's vehicles) */
	if (set == 0 || (set == 2 && (team0 == 0 || team0 == 2) && (team1 == 0 || team1 == 2)) ||
		(getenv("HALO_H2_VEHICLE_SET_ALL") && atoi(getenv("HALO_H2_VEHICLE_SET_ALL"))))
	{
		return vehicle_definition_index;
	}
	/* (the teams' own sets, not the variant's: h2_rules.c has chosen the
	placements side by side) */
	if ((team0 && team0 != set) || (team1 && team1 != set))
		return vehicle_definition_index;
	if (set == 2)
		kinds[0] = "warthog";
	else if (set == 3)
		kinds[0] = "ghost";
	else if (set == 4)
	{
		kinds[0] = "scorpion";
		kinds[1] = "wraith";
	}
	else
		return vehicle_definition_index;
	name = vehicle_definition_index != NONE ? tag_get_name(vehicle_definition_index) : NULL;
	if (name && ((kinds[0] && strstr(name, kinds[0])) || (kinds[1] && strstr(name, kinds[1]))))
		return vehicle_definition_index;
	return NONE;
#else
	(void)vehicle_definition_index;
	(void)set;
	(void)team0;
	(void)team1;
	return -2;
#endif
}

int halo2_mode_rules_update_items(void)
{
#ifdef HALO_HALO2
	boolean h2_rules_update_items(void);

	return halo2_mode_game() == 2 && h2_rules_update_items();
#else
	return 0;
#endif
}

void halo2_mode_rules_starting_grenades(int nine_or_more_players, long *fragmentation, long *plasma)
{
#ifdef HALO_HALO2
	boolean h2_rules_starting_grenades(boolean nine_or_more_players, long *fragmentation, long *plasma);

	if (halo2_mode_game() == 2)
		h2_rules_starting_grenades(nine_or_more_players ? TRUE : FALSE, fragmentation, plasma);
	/* (a Halo 3 level: its starting profile's, h3_gameplay.c) */
	else if (halo3_mode_active())
	{
		boolean h3_gameplay_starting_grenades(long *fragmentation, long *plasma);

		h3_gameplay_starting_grenades(fragmentation, plasma);
	}
#else
	(void)nine_or_more_players;
	(void)fragmentation;
	(void)plasma;
#endif
}

/* (the HUD drawn last: a Halo 2 level's own or not) */
static int halo2_mode_hud_last;

int halo2_mode_hud_draw(short local_player_index, long unit_index)
{
#ifdef HALO_HALO2
	int h2_hud_draw(short local_player_index, long unit_index);
	int h3_hud_draw(short local_player_index, long unit_index);
	void h2_font_ensure(void);

	/* (a Halo 3 level's own HUD: Project Ark's h3_hud.c) */
	if (halo3_mode_active())
		halo2_mode_hud_last = h3_hud_draw(local_player_index, unit_index);
	else
	{
		halo2_mode_hud_last = halo2_mode_active() && h2_hud_draw(local_player_index, unit_index);
		if (halo2_mode_hud_last)
			h2_font_ensure();
	}
#else
	(void)local_player_index;
	(void)unit_index;
	halo2_mode_hud_last = 0;
#endif
	return halo2_mode_hud_last;
}

int halo2_mode_hud_shown(void)
{
	return halo2_mode_hud_last;
}

/* (the environment's texture pass doubled where the level's lightmap was baked at half
its light - a Halo 2 level's, and a Halo 3 level's made for the overbright pass (h2_lighting_h3_overbright: the texel
sqrt(light x exposure) / 2, h3_level.c light_texel). Halo 3's never took the doubling (this asked Halo 2's game alone),
so its static light reached the frame at a quarter - two stops under the lightmap's own scale. HALO_H3_LIGHT_ROUND5=0:
not doubled, as before) */
int halo2_mode_lighting_overbright(void);

#ifdef HALO_HALO2
int halo2_mode_environment_overbright(void)
{
	boolean h2_lighting_overbright(void);
	static int round5 = -1;

	if (round5 < 0)
	{
		char const *setting = getenv("HALO_H3_LIGHT_ROUND5");

		round5 = !(setting && *setting && !atoi(setting));
	}
	/* (not the main menu's level: its light's stand-ins were fitted to Xenia's captures through
	the quarter; doubled it came out +0.94 stop over the live golden frames, +0.44 undoubled) */
	/* (STAND-IN: the main menu keeps the quarter. On the 360 the menu and the levels share one output path
	(h3_frame.c); it stays out until the menu's light - fitted at the quarter - is redone.
	And only where the frame pass draws this frame (one window, the pass on) - split screen and
	HALO_H3_FRAME=0 have no exposure, tone curve or transfer to take the doubled light back) */
	if (halo2_mode_game() == 3)
	{
		int h3_frame_pass_drawing(void);

#if defined(HALO_VITA)
		/* (the Vita has no frame pass but bakes its levels for this pass too - the texel half the light's root, the
		object light doubled to match (h2_lighting_object_lightmap_color): undoubled, a level's surfaces showed a
		quarter of their static light, two stops under its objects and under the bake's own exposure. Doubled, the
		light is clamped at white in the Vita's 8-bit frame, the screen curve (vita_gxm.c) taking it from there.
		HALO_H3_VITA_DOUBLING=0: not doubled, as before) */
		{
			static int vita_doubling = -1;

			if (vita_doubling < 0)
			{
				char const *setting = getenv("HALO_H3_VITA_DOUBLING");

				vita_doubling = !(setting && *setting && !atoi(setting));
			}
			if (vita_doubling)
				return round5 && !h3_menu_scene() && h2_lighting_overbright();
		}
#endif
		return round5 && !h3_menu_scene() && h3_frame_pass_drawing() && h2_lighting_overbright();
	}
	return halo2_mode_lighting_overbright();
}
#endif

int halo2_mode_lighting_overbright(void)
{
#ifdef HALO_HALO2
	boolean h2_lighting_overbright(void);

	return halo2_mode_game() == 2 && h2_lighting_overbright();
#else
	return 0;
#endif
}

#ifdef HALO_HALO2
/* (a test's, for views matched with a capture of the retail Xbox game:
HALO_H2_VIEW="tick:x:y:z:yaw:pitch[:fov]" - from that game tick on, each
pass, the camera held at x y z (the eye, as the Xbox's camera block holds
it, read from the emulator's memory) facing yaw/pitch degrees, fov
degrees across the 4:3 frame (default 64.08: the Xbox's projection, its
tangent 0.6258 at rest - this engine's fov lines up with it as it is);
the HUD and the first-person weapon go with the scripted camera. The first
player's unit is kept 2 units behind the eye each pass, out of the view
(its arm and body were in the frame; HALO_H2_VIEW_PLAYER=stay leaves it).
HALO_H2_VIEW_PLAYER=watch:<n>: the camera instead follows player n's unit (n counted
in the players' table)
(a joined client's view of another player), x y z then where it stands from the
unit (ahead along its facing, to its left, up), the camera facing it; the local player left where it is.
Halo 2 mode only, main menu scene and levels alike) */
static void halo2_mode_view_hold(void)
{
	static int parsed;
	static long tick;
	static float x, y, z, yaw, pitch, fov = 64.08f;
	extern boolean game_in_progress(void);
	extern long game_time_get(void);
	void director_script_camera(boolean scripted);
	void scripted_camera_set_camera_point_absolute(real_point3d const *position, real_vector3d const *forward,
		real_vector3d const *up, real field_of_view, word transition_time);
	real_point3d at;
	real_vector3d forward, up;
	float a, p;
	static long said = -1;

	if (!parsed)
	{
		char const *view = getenv("HALO_H2_VIEW");

		parsed = view && sscanf(view, "%ld:%f:%f:%f:%f:%f:%f", &tick, &x, &y, &z, &yaw, &pitch, &fov) >= 6 ? 1 : -1;
	}
	if (parsed < 0 || halo2_mode_game() != 2 || !game_in_progress() || game_time_get() < tick)
		return;
	{
		char const *setting = getenv("HALO_H2_VIEW_PLAYER");
		int watched;

		if (setting && sscanf(setting, "watch:%d", &watched) == 1)
		{
			struct player_datum *player = NULL;
			struct data_iterator iterator;
			int place = 0;
			struct object_datum *object;

			data_iterator_new(&iterator, player_data);
			while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL && place++ < watched)
				;
			object = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
			real_point3d center;
			float length;

			if (!object)
				return;
			object_get_origin(player->unit_index, &center);
			center.z += 0.6f;
			if (said != game_time_get() / 300)
			{
				said = game_time_get() / 300;
				platform_log("h2 view: watching player %d at %.3f %.3f %.3f", watched, center.x, center.y, center.z - 0.6f);
			}
			{
				/* (x ahead of the unit along its facing, y to its left, z up) */
				real_vector3d const *ahead = &object->object.forward;
				float flat = sqrtf(ahead->i * ahead->i + ahead->j * ahead->j);
				float fi = flat > 0.01f ? ahead->i / flat : 1.0f, fj = flat > 0.01f ? ahead->j / flat : 0.0f;

				at.x = center.x + x * fi - y * fj, at.y = center.y + x * fj + y * fi, at.z = center.z + z;
			}
			forward.i = center.x - at.x, forward.j = center.y - at.y, forward.k = center.z - at.z;
			length = sqrtf(forward.i * forward.i + forward.j * forward.j + forward.k * forward.k);
			if (length < 0.01f)
				return;
			forward.i /= length, forward.j /= length, forward.k /= length;
			a = atan2f(forward.j, forward.i), p = asinf(forward.k);
			up.i = -cosf(a) * sinf(p), up.j = -sinf(a) * sinf(p), up.k = cosf(p);
			director_script_camera(TRUE);
			scripted_camera_set_camera_point_absolute(&at, &forward, &up, fov * 0.01745329f, 0);
			return;
		}
	}
	a = yaw * 0.01745329f, p = pitch * 0.01745329f;
	at.x = x, at.y = y, at.z = z;
	forward.i = cosf(a) * cosf(p), forward.j = sinf(a) * cosf(p), forward.k = sinf(p);
	up.i = -cosf(a) * sinf(p), up.j = -sinf(a) * sinf(p), up.k = cosf(p);
	if (said != tick)
	{
		said = tick;
		platform_log("h2 view: camera at %.3f %.3f %.3f yaw %.2f pitch %.2f fov %.1f from tick %ld", x, y, z, yaw, pitch, fov, tick);
	}
	director_script_camera(TRUE);
	scripted_camera_set_camera_point_absolute(&at, &forward, &up, fov * 0.01745329f, 0);
	if (!(getenv("HALO_H2_VIEW_PLAYER") && !strcmp(getenv("HALO_H2_VIEW_PLAYER"), "stay")) && local_player_get_player_index(0) != NONE)
	{
		long unit = player_get(local_player_get_player_index(0))->unit_index;
		struct object_datum *object = unit != NONE ? object_try_and_get(unit) : NULL;

		if (object)
		{
			real_point3d behind;

			behind.x = x - 2.0f * cosf(a), behind.y = y - 2.0f * sinf(a), behind.z = z - 0.6f;
			object_set_position(unit, &behind, NULL, NULL);
			object->object.translational_velocity.i = object->object.translational_velocity.j =
				object->object.translational_velocity.k = 0.0f;
		}
	}
}
#endif

/* ---------- a game of another title, joined from outside its lists

Each title has its own game lists: none shows another title's games. A copy
of one title that can play another's (titles.h: this build has Halo 2
mode, and the player's Halo 2 files are here) joins one it is sent to (an
invite, an address) by starting again in that mode (launcher.c's
launcher_switch_title), and comes back to its own once the player leaves
that game */

int halo2_mode_title_playable(
	int title)
{
#ifdef HALO_HALO2
	return (title == 2 && halo2_files_folder(NULL, 1024)) || (title == 3 && halo3_files_folder(NULL, 1024));
#else
	(void)title;
	return FALSE;
#endif
}

#if defined(HALO_HALO2) && !defined(HALO_SERVER)
int launcher_switch_title(const char *mode, const char *link, const char *address);
int launcher_title_switched(void);
void launcher_title_return(void);
void launcher_title_return_name(char *text, size_t size);
#endif

boolean halo2_mode_switch_to_title(
	int title,
	char const *link,
	unsigned long address)
{
#if defined(HALO_HALO2) && defined(HALO_LAUNCHER)
	char text[24];

	if (!halo2_mode_title_playable(title) || title == halo2_mode_game())
		return FALSE;
	text[0] = 0;
	if (address)
	{
		snprintf(text, sizeof(text), "%lu.%lu.%lu.%lu", (address >> 24) & 0xFF, (address >> 16) & 0xFF,
			(address >> 8) & 0xFF, address & 0xFF);
	}
	return launcher_switch_title(title == 3 ? HALO3_MODE_PACK_ID : HALO2_MODE_PACK_ID, link,
		text[0] ? text : NULL) != 0;
#else
	(void)title;
	(void)link;
	(void)address;
	return FALSE;
#endif
}

#ifdef HALO_HALO2
/* (each pass of the main loop) a copy started for another title's game:
back to the mode it came from once the player is at the menus after that
game, or when no game was joined in JOIN_WAIT seconds */
/* (the question after the game: A starts the game again in the mode it came
from, B stays in this one) */
static void halo2_mode_switch_answer(
	boolean yes)
{
#if defined(HALO_LAUNCHER)
	if (yes)
	{
		launcher_title_return();
		return;
	}
	platform_log("halo2: staying in Halo 2 mode after the game list's game");
#ifdef _WIN32
	{
		int _putenv_s(char const *name, char const *value);
		_putenv_s("HALO_TITLE_RETURN", "");
	}
#else
	{
		int unsetenv(char const *name);
		unsetenv("HALO_TITLE_RETURN");
	}
#endif
#else
	(void)yes;
#endif
}

static void halo2_mode_switch_update(
	void)
{
#if defined(HALO_LAUNCHER)
	enum { JOIN_WAIT = 90000, TEST_ANSWER_WAIT = 4000 };
	extern boolean main_menu_is_active(void);
	extern boolean game_in_progress(void);
	unsigned long system_milliseconds(void);
	void invite_prompt_ask_words(char const *title, char const *question, char const *detail,
		char const *yes, char const *no, void (*answer_function)(boolean yes));
	static boolean played;
	/* (a client seen; one that reached the game's lobby or the game) */
	static boolean tried;
	static boolean joined;
	static boolean asked;
	static unsigned long menu_since;
	boolean h2_menu_scene(void);

	if (!launcher_title_switched() || !halo2_mode_active())
		return;
	/* (Halo 2's main menu is a level of its own, played as a game: at the
	menus too) */
	boolean at_menus = main_menu_is_active() || (halo2_mode_game() == 2 && h2_menu_scene());

	if (global_network_game_client_get())
	{
		short state_data = 0;

		tried = TRUE;
		if (network_game_client_get_state(global_network_game_client_get(), &state_data) >= 2)
			joined = TRUE;
	}

	if (game_in_progress() && !at_menus)
	{
		played = TRUE;
		menu_since = 0;
		return;
	}
	if (!at_menus)
		return;
	if (!menu_since)
		menu_since = system_milliseconds();
	/* (the server left - the player quit, was kicked, or the server went
	away -, not a game's end, after which the server carries its players to
	its next map: asked once whether to go back, over this mode's own main
	menu once it is up) */
	if ((played || joined) && !asked && global_network_game_client_get() == NULL &&
		(halo2_mode_game() != 2 || h2_menu_scene() || system_milliseconds() - menu_since > 10000) &&
		system_milliseconds() - menu_since > 1000)
	{
		/* (the pick it came from, which launcher_title_return starts again
		in: Halo, or Halo 2 or 3 on its other set of files) */
		char back[64], detail[96];

		launcher_title_return_name(back, sizeof(back));
		snprintf(detail, sizeof(detail), "Chupathingy restarts in %s.", back);
		asked = TRUE;
		platform_log("halo2: the game list's server left: asking whether to go back (to %s)", back);
		invite_prompt_ask_words(halo2_mode_game() == 3 ? "HALO 3 (BETA)" : "HALO 2 (BETA)", "Back to the game list?",
			detail, "YES", "STAY", halo2_mode_switch_answer);
		return;
	}
	/* (tests: the network test answers yes after a moment) */
	if ((played || joined) && asked && getenv("HALO_NETWORK_TEST") && getenv("HALO_NETWORK_TEST")[0] &&
		system_milliseconds() - menu_since > TEST_ANSWER_WAIT)
	{
		platform_log("halo2: the network test answers: back");
		launcher_title_return();
		return;
	}
	/* (a join that failed is said on Halo 2's main menu - h2_menu.c -, and
	the player stays) */
	if (!played && !joined && !tried && global_network_game_client_get() == NULL && system_milliseconds() - menu_since > JOIN_WAIT)
	{
		platform_log("halo2: no game joined for the game list's pick: going back");
		launcher_title_return();
	}
#endif
}
#endif

/* (network_client_manager.c, HALO2_HOOK_JOIN_PROFILE) Halo 2 mode's menus
choose no Halo profile for the first player: a join asked for with the one
its appearance belongs to, and with the game's colour nearest the
appearance's primary when the profile leaves its colour random - so the
host gives the player the armour chosen in Halo 2's menus */
void halo2_mode_join_profile(short local_player_index, struct player_profile *profile)
{
#ifdef HALO_HALO2
	long player_models_first_profile(void);
	short h2_emblem_profile_classic_color(long profile_index);
	boolean title_profile_name_get(long player_profile_index, int title, char *name, size_t size);
	long first, index;
	char name[64];

	if (halo2_mode_game() != 2)
		return;
	index = local_player_index == 0 ? player_models_first_profile() : player_ui_get_active_player_profile_index(local_player_index);
	if (local_player_index == 0 && player_ui_get_active_player_profile_index(0) == NONE)
	{
		first = index;
		if (first != NONE && player_profile_get(first, profile))
		{
			if (profile->primary_color_index == NONE)
				profile->primary_color_index = h2_emblem_profile_classic_color(first);
			platform_log("halo2: a join with profile %ld, colour %d", first, (int)profile->primary_color_index);
		}
	}
	/* (the name the player gave Halo 2's profile - PROFILE NAME -, which
	other players see: title_profile.c, Delta title 2) */
	if (title_profile_name_get(index, 2, name, sizeof(name)))
	{
		long c;

		for (c = 0; c < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 1 && name[c]; c++)
			profile->player_name[c] = (wchar_t)(unsigned char)name[c];
		profile->player_name[c] = 0;
		platform_log("halo2: player %d joins as %s", (int)local_player_index, name);
	}
#else
	(void)local_player_index;
	(void)profile;
#endif
}

#ifdef HALO_HALO2
static boolean front_end_testing(void)
{
	/* (an automated test's game - debug.network_test, set for the run - is
	played without the front end: the tests host their own) */
	static int testing = -1;

	if (testing < 0)
	{
		char const *test = config_string("debug.network_test");

		/* (and a scripted harness run, HALO_TEST_COMMANDS: it loads its own
		level) */
		testing = (test && test[0]) || (getenv("HALO_TEST_COMMANDS") && getenv("HALO_TEST_COMMANDS")[0]);
		/* (a test's copy started again for a game it picked in Halo's list
		joins as a player's does: through this mode's front end) */
		if (test && !strncmp(test, "browse", 6) && getenv("HALO_TITLE_RETURN") && getenv("HALO_TITLE_RETURN")[0])
			testing = FALSE;
		/* (tests: HALO_TEST_COMMANDS_FRONT_END=1 keeps the front end with them - Halo 3's START FORGE driven
		by HALO_TEST_H3_MENU, then "L<tick>:" commands in the level it starts) */
		if (testing && !(test && test[0]) && getenv("HALO_TEST_COMMANDS_FRONT_END") && atoi(getenv("HALO_TEST_COMMANDS_FRONT_END")))
			testing = 0;
		/* (HALO_TEST_FRONT_END=1: the front end all the same - the campaign
		harness on levels begun from Halo 2's menus, the saved game's test) */
		if (getenv("HALO_TEST_FRONT_END") && getenv("HALO_TEST_FRONT_END")[0] == '1' && !(test && test[0]))
			testing = FALSE;
		/* (HALO_TEST_FRONT_END=2: with debug.network_test too - a test's joined copy sees the front end between
		its server's games, as a player's does) */
		if (getenv("HALO_TEST_FRONT_END") && getenv("HALO_TEST_FRONT_END")[0] == '2')
			testing = FALSE;
		/* (and a dedicated server, HALO_DEDICATED: no one sits at its front
		end, and its playlist hosts the games) */
		if (getenv("HALO_DEDICATED") && getenv("HALO_DEDICATED")[0])
			testing = TRUE;
		/* (a copy started for a game picked in another title's game list
		keeps this mode's menu: its join is taken as the menu's own,
		h2_menu_join_from_outside, and once the server is left its question,
		halo2_mode_switch_update, is asked over this mode's main menu) */
	}
	return testing;
}

enum
{
	/* (the front end's level loads within this: past it this engine's menu is shown after all) */
	H3_STAND_IN_MS = 20000,
	/* (this engine's main menu a few frames old: a level asked for as it comes up was not loaded) */
	H3_FRONT_END_AFTER_MS = 200,
};

/* since when this engine's main menu has been up, 0 while it is not (Halo 3 mode) */
static unsigned long h3_shell_since;

/* (Halo 3 mode) whether this engine's main menu is up only as Halo 3's
front end's stand-in - its level (ui.map) up, the front end's not yet -:
then nothing of it is drawn, heard or pressed, as Halo 2's
(h2_menu_shell_standing_in). Before, it was shown for the 2.5 s it stood,
each time a game was left */
static boolean h3_shell_standing_in(void)
{
	extern boolean main_menu_is_active(void);
	boolean h3_menu_wanted(void);
	boolean h3_net_lobby_kept(boolean *forge);
	unsigned long system_milliseconds(void);
	char const *mission = getenv("HALO_H3_START_MISSION");

	if (halo2_mode_game() != 3 || !main_menu_is_active() || h3_menu_scene() || h3_menu_basic_active() || !h3_menu_wanted() ||
		(mission && mission[0]) || front_end_testing())
	{
		return FALSE;
	}
	/* (a network game this front end does not know - hosted from this engine's own screens -: main.c loads no level
	over its connection, so this engine's lobby is the one to see) */
	if (game_connection() != _game_connection_local && !h3_net_lobby_kept(NULL))
		return FALSE;
	return !h3_shell_since || system_milliseconds() - h3_shell_since < H3_STAND_IN_MS;
}
#endif

#ifdef HALO_HALO2
/* (Halo 3 mode) whether joins are made from Halo 3's front end - its own or the basic one -: the mode is Halo 3's, its
front end is in use (not declined, not an automated test's game played without it, no mission asked for in its place).
A join by address then opens the front end's lobby (direct_join.c), and a refused join is said in the front end's own
dialog (halo2_mode_join_message) */
boolean halo2_mode_front_end_joins(void)
{
	boolean h3_menu_wanted(void);
	char const *mission = getenv("HALO_H3_START_MISSION");

	return halo2_mode_game() == 3 && h3_menu_wanted() && !front_end_testing() && !(mission && mission[0]);
}

/* why a join was refused, said to the player: TRUE when Halo 3's front end takes it for its own dialog (h3_net.c's
h3_net_refused_say: shown at once, or as soon as the front end is up again); FALSE when the caller is to say it as
before (the system's message box). Before, Halo 3 mode raised the message box for every refusal, also beside the
front end's own line */
boolean halo2_mode_join_message(char const *text)
{
	void h3_net_refused_say(char const *text);

	if (!text || !text[0] || !halo2_mode_front_end_joins())
		return FALSE;
	platform_log("%s: %s", JOIN_FAILED_TITLE, text);
	h3_net_refused_say(text);
	return TRUE;
}
#endif

void halo2_mode_menu_update(void)
{
#ifdef HALO_HALO2
	/* (the mode picked, its files gone: Halo: Combat Evolved plays, and the
	menus say why, once) */
	{
		extern boolean main_menu_is_active(void);

		if (halo2_mode_files_missing && main_menu_is_active())
		{
#ifdef HALO_GUIDE
			void guide_toast(char const *title, char const *line);

			guide_toast(halo2_mode_files_missing == 3 ? "HALO 3 FILES NOT FOUND" : "HALO 2 FILES NOT FOUND",
				"Playing Halo: Combat Evolved");
#endif
			halo2_mode_files_missing = 0;
		}
	}
	halo2_mode_switch_update();
	halo2_mode_view_hold();
	/* (a join's Workshop map being got from Steam: halo2/h2_workshop_join.c) */
	if (halo2_mode_game() == 2 || halo2_mode_game() == 3)
		h2_workshop_join_update();
	/* (Halo 3's loading screen, a level in whose first frame drew no HUD: gone all the same, h2_loading.c) */
	if (halo2_mode_game() == 3)
	{
		void h3_loading_watch(void);
		void h3_level_settle_update(void);

		h3_loading_watch();
		/* (a console's level a few seconds in: its map's translation let go, halo3/h3_settle.c) */
		h3_level_settle_update();
	}
	/* (tests: HALO_H2_DUMP_MAP_PICTURES, halo2/h2_map_picture.c) */
	{
		extern void h2_map_picture_dump_update(void);

		if (halo2_mode_game() == 2)
			h2_map_picture_dump_update();
	}
	/* (each pass: every player's armour colours and emblem, the settings
	panel's choices taken: halo2/h2_emblem.c) */
	{
		extern void h2_emblem_update(void);

		if (halo2_mode_game() == 2)
			h2_emblem_update();
	}
	/* (Halo 3 mode: every player's armour and colours, halo2/h3_appearance.c) */
	{
		extern void h3_appearance_update(void);

		if (halo2_mode_game() == 3)
			h3_appearance_update();
	}
	/* (Halo 3's pause menu: its presses) */
	if (halo2_mode_game() == 3)
		h3_pause_update();
	boolean testing = front_end_testing();

	/* (Halo 2's own front end asked for at once, as the hub asks for it -
	not after this engine's main menu has stood 2.5 s, which showed it
	first; a scripted pad's run keeps that wait, its presses begin there) */
	{
		static boolean asked;

		boolean direct_join_command_line_pending(void);

		/* (not with a join from outside the menu to begin - the command
		line's address, another title's game's invite -: the menu is asked
		for after its game, h2_menu_join_from_outside) */
		if (!asked && (direct_join_command_line_pending() || (getenv("HALO_TITLE_JOIN") && getenv("HALO_TITLE_JOIN")[0])))
			asked = TRUE;
		if (halo2_mode_game() == 2 && !testing && !asked && !(getenv("HALO_TEST_PAD") && getenv("HALO_TEST_PAD")[0]))
		{
			void h2_menu_hub_request(void);

			asked = TRUE;
			h2_menu_hub_request();
		}
	}
	if (halo2_mode_game() == 2)
		halo2_mode_invite_join_update();
	{
		void h2_menu_outside_join_update(void);

		if (halo2_mode_game() == 2)
			h2_menu_outside_join_update();
	}
	/* (the lobby's emblems and player models before the first game, whichever
	menu the lobby is under) */
	{
		void h2_emblem_net_lobby_tick(void);
		void h3_appearance_net_lobby_tick(void);
		void h3_host_migration_lobby_tick(void);

		if (halo2_mode_game() == 2)
			h2_emblem_net_lobby_tick();
		if (halo2_mode_game() == 3)
			h3_appearance_net_lobby_tick();
		/* (network.host_migration: the lobby's roster, a lobby taken over) */
		if (halo2_mode_game() == 3)
			h3_host_migration_lobby_tick();
		/* (the host's map variant told to the machines that join, before they load: halo2/h3_map_variant_net.c) */
		{
			void h3_map_variant_net_tick(void);

			h3_map_variant_net_tick();
		}
	}
	/* (the lobby's nameplates, granted on Delta: h2_nameplate.c) */
	{
		void h2_nameplate_lobby_tick(void);

		if (halo2_mode_game() == 2 || halo2_mode_game() == 3)
			h2_nameplate_lobby_tick();
	}
	/* (a network co-op level won: the next one started, h2_progress.c -
the tests' games too, which have no front end) */
	if (halo2_mode_game() == 2)
	{
		void h2_progress_coop_next_tick(void);

		h2_progress_coop_next_tick();
	}
	if (halo2_mode_game() == 2 && !testing)
		h2_menu_main_menu_update();
	/* (Halo 3 mode: Halo 3's own front end - the Xbox 360 mainmenu.map's,
	h3_menu.c - as soon as this engine's main menu is up, unless a
	mission is asked for: HALO_H3_START_MISSION=<mission or map> opens that
	instead, as before (005_intro when the front end is off and none is
	asked for)) */
	if (halo2_mode_game() == 3 && !testing)
	{
		extern boolean main_menu_is_active(void);
		extern boolean game_in_progress(void);
		extern void main_set_map_name(char const *map_name);
		void h3_menu_update(void);
		boolean h3_menu_wanted(void);
		boolean h3_menu_basic_active(void);
		void h3_menu_basic_update(void);
		unsigned long system_milliseconds(void);
		static boolean started, menu_asked;
		boolean h3_net_lobby_kept(boolean *forge);
		char const *asked_mission = getenv("HALO_H3_START_MISSION");
		boolean menu_ready;

		/* (no ui.map: a network game's machines back at the main menu after a game - its pregame,
		network_game_reset_for_next_round, which ends the main menu's game time - have the time started again, as
		ui.map's pregame screen starts it (ui_widget.c) and main_menu_load at every other return: without it neither
		front end came back, a black screen) */
		if (halo2_mode_shell_active() && main_menu_is_active() && !game_in_progress() &&
			game_connection() != _game_connection_local)
		{
			void game_time_dispose_from_old_map(void);
			void game_time_initialize_for_new_map(void);
			void game_time_start(void);

			platform_log("halo3: no ui.map: the main menu's time started again (a network game's pregame)");
			game_time_dispose_from_old_map();
			game_time_initialize_for_new_map();
			game_time_start();
		}
		/* (Halo 3's own front end, h3_menu.c, when no mission is asked for:
		its main menu's level each time this engine's main menu comes up -
		until B on it chose this engine's menus) */
		h3_menu_update();
		if (!main_menu_is_active() || !game_in_progress())
			h3_shell_since = 0;
		else if (!h3_shell_since)
			h3_shell_since = system_milliseconds();
		/* (a game joined by its address - the command line's --connect, begun once this menu is up -: waited for,
		as the front end's level loaded now would leave it unjoined) */
		{
			boolean direct_join_command_line_pending(void);
			boolean direct_join_active(void);

			/* (the command line's address is joined from Halo 3's front end once that is up - direct_join.c -: its
			level is not held back for it) */
			if (h3_shell_since && ((direct_join_command_line_pending() && !halo2_mode_front_end_joins()) || direct_join_active()))
				h3_shell_since = system_milliseconds();
		}
		if (h3_shell_since && !h3_menu_basic_active() && h3_menu_wanted())
		{
			void h3_net_outside_game_keep(void);

			h3_net_outside_game_keep();
		}
		/* (HALO_H3_LOBBY_BACK_MS: another wait) */
		{
			char const *back = getenv("HALO_H3_LOBBY_BACK_MS");
			/* (a mission asked for in its place: this engine's main menu is shown, 2.5 s as before) */
			unsigned long wait = back && back[0] ? (unsigned long)atol(back) :
				h3_shell_standing_in() || h3_net_lobby_kept(NULL) ? H3_FRONT_END_AFTER_MS : 2500UL;

			menu_ready = h3_shell_since && system_milliseconds() - h3_shell_since >= wait;
		}
		/* (no mainmenu.map in the player's Halo 3 files, MCC's: no level to ask for - the basic front end over this
		engine's main menu, halo2/h3_menu_basic.c) */
		if (h3_menu_basic_active())
		{
			started = TRUE;
			h3_menu_basic_update();
		}
		else if (!main_menu_is_active())
			menu_asked = FALSE;
		/* (over a network game's connection only a lobby known to the front end has its level loaded: asked for once
		it is) */
		else if (!menu_asked && menu_ready && (!asked_mission || !asked_mission[0]) && h3_menu_wanted() &&
			(game_connection() == _game_connection_local || h3_net_lobby_kept(NULL)))
		{
			menu_asked = TRUE;
			started = TRUE;
			platform_log("halo3: Halo 3's front end (mainmenu.map), this engine's main menu up %lu ms",
				system_milliseconds() - h3_shell_since);
			{
				/* (a Custom Games lobby kept through a network game: the level loaded as the local game it plays
				under - halo2/h3_net.c) */
				void h3_net_menu_loading(void);

				h3_net_menu_loading();
			}
			main_set_map_name("levels\\ui\\mainmenu\\mainmenu");
		}
		if (!started && menu_ready)
		{
			char const *mission = asked_mission;
			char level[128];

			if (!mission || !mission[0] || strchr(mission, '\\') || strchr(mission, '/') || strlen(mission) > 40)
				mission = "005_intro";
			/* (a multiplayer map's name has no mission number: levels\multi) */
			snprintf(level, sizeof(level), "levels\\%s\\%s\\%s", mission[0] >= '0' && mission[0] <= '9' ? "solo" : "multi",
				mission, mission);
			started = TRUE;
			platform_log("halo3: Halo 3's %s, asked for (no front end)", mission);
			main_set_map_name(level);
		}
	}
#endif
}

int halo2_mode_menu_scene(void)
{
#ifdef HALO_HALO2
	/* (Halo 3's main menu scene: h3_menu.c) */
	if (halo2_mode_game() == 3)
		return h3_menu_scene();
	return halo2_mode_game() == 2 && h2_menu_scene();
#else
	return 0;
#endif
}

/* whether the last view's HUD was a Halo 2 or Halo 3 menu (its pause, its
front end) drawn in its place: halo2_mode_menu_over_hud */
static int menu_over_hud;

static int menu_draw(void)
{
#ifdef HALO_HALO2
	int h3_menu_draw(void);

	if (halo2_mode_game() == 3)
	{
		boolean h3_loading_cover_draw(void);

		/* (a level's first frame: Halo 3's loading screen over it at 100%, its last, h2_loading.c) */
		if (h3_loading_cover_draw())
			return 1;
		return h3_menu_draw() || h3_pause_draw();
	}
	return halo2_mode_game() == 2 && h2_menu_draw();
#else
	return 0;
#endif
}

int halo2_mode_menu_draw(void)
{
	menu_over_hud = menu_draw();
	return menu_over_hud;
}

/* (hud.c, the name of the player under the reticle, drawn after the HUD by
game_engine.c) whether the view's HUD was a menu drawn in its place: the
name then not drawn over it (Halo 1's pause screen is drawn after the HUD
and the names, over them) */
int halo2_mode_menu_over_hud(void)
{
	return menu_over_hud;
}

int halo2_mode_menu_lobby_shown(void)
{
#ifdef HALO_HALO2
	/* (and this engine's main menu as Halo 2's front end's stand-in: hidden
	under the same dark quad, h2_menu_shell_standing_in; Halo 3 mode's basic
	front end likewise, halo2/h3_menu_basic.c) */
	if (halo2_mode_game() == 3)
		return h3_menu_basic_shown() || h3_shell_standing_in();
	return halo2_mode_game() == 2 && (h2_menu_lobby_shown() || h2_menu_shell_standing_in());
#else
	return 0;
#endif
}

/* (menu_main.c, the overlay's main menu; ui_widget.c, the main menu's
music) Halo 2 mode: this engine's main menu is Halo 2's front end's
stand-in, never shown or heard */
/* (attract_mode.c, a movie's path) Halo 2 mode: Halo's own movies never -
its intro is Halo 2's, from the bink folder beside Halo 2's maps (MCC's
intro_60.bik) when there, else none (""); the attract and credits movies
none. NULL: not Halo 2 mode, Halo's as always */
char const *halo2_mode_movie_path(short movie)
{
#ifdef HALO_HALO2
	static char path[1100];
	char folder[1024];

	/* (Halo 3 mode's basic front end stands over this engine's main menu -
	halo2/h3_menu_basic.c -: Halo's attract and credits movies never over it) */
	if (halo2_mode_game() == 3 && movie != _bink_intro_movie && (h3_menu_basic_active() || h3_shell_standing_in()))
	{
		path[0] = 0;
		return path;
	}
	if (halo2_mode_game() != 2)
		return NULL;
	path[0] = 0;
	/* (a copy started again for another title's game: straight to that
	game, no intro - its end would bring the main menu back over the join) */
	/* (a dedicated server: no one watches it) */
	if (getenv("HALO_DEDICATED") && getenv("HALO_DEDICATED")[0])
	{
		platform_log("halo2: movie %d: none (a dedicated server)", (int)movie);
		return path;
	}
#if defined(HALO_LAUNCHER)
	if (movie == _bink_intro_movie && launcher_title_switched())
	{
		platform_log("halo2: movie %d: none (started again to join a game)", (int)movie);
		return path;
	}
#endif
	/* (the bink folder beside Halo 2's maps folder - a link to it resolved -,
	as Halo 3 mode's attract videos, h3_menu.c) */
	if (movie == _bink_intro_movie && halo2_files_folder(folder, sizeof(folder) - 1))
	{
		char resolved[1024];
#ifdef _WIN32
		char *real = _fullpath(resolved, folder, sizeof(resolved));
#else
		extern char *realpath(char const *, char *);
		char *real = realpath(folder, resolved);
#endif
		char *slash;
		extern int access(char const *, int);

		snprintf(path, sizeof(path), "%s", real ? real : folder);
		while ((slash = strrchr(path, '/')) != NULL && !slash[1])
			*slash = 0;
		if ((slash = strrchr(path, '/')) != NULL)
			snprintf(slash, sizeof(path) - (size_t)(slash - path), "/bink/intro_60.bik");
		else
			path[0] = 0;
		/* (the host's path, not an Xbox one: access, not the port's fopen) */
		if (path[0] && access(path, 4) != 0)
			path[0] = 0;
	}
	platform_log("halo2: movie %d: %s", (int)movie, path[0] ? path : "none (Halo's own not played)");
	return path;
#else
	(void)movie;
	return NULL;
#endif
}

/* the version on the menus in Halo 2 or Halo 3 mode: on Halo 2's main menu
itself alone, none on Halo 3's (its logo is there) or on any screen after
it; -1 outside those modes (this engine's own rule) */
int halo2_mode_version_shown(void)
{
#ifdef HALO_HALO2
	boolean h2_menu_version_shown(void);

	if (halo2_mode_game() == 2)
		return h2_menu_version_shown() ? 1 : 0;
	if (halo2_mode_game() == 3)
		return 0;
#endif
	return -1;
}

/* how far the version in the corner is drawn above its place (main.c): on Halo 3's own main menu, above its BUNGIE
logo, which is in that corner; 0 elsewhere */
int halo2_mode_version_raised(void)
{
#ifdef HALO_HALO2
	boolean h3_menu_main_up(void);

	if (halo2_mode_game() == 3 && h3_menu_main_up())
		return 40;
#if defined(HALO_VITA)
	/* (the Vita, Halo 2's main menu: in the top right corner - its list reaches the bottom, OTHER GAMES its last
	row -, the display's 544 lines up less the corner's 26) */
	if (halo2_mode_game() == 2)
		return 544 - 26;
#endif
#endif
	return 0;
}

/* (ui_widget.c, the main menu's music: Halo 1's title theme) never in Halo 2
or Halo 3 mode: this engine's main menu is only their front ends' stand-in
(Halo 2's h2_menu.c and Halo 3's menus play their own titles' music), and
Halo 3's full menu once let Halo 1's theme start under its own */
#ifdef HALO_HALO2
int halo2_mode_menu_music_off(void)
{
	return halo2_mode_game() != 0;
}
#endif

int halo2_mode_shell_hidden(void)
{
#ifdef HALO_HALO2
	if (halo2_mode_game() == 3)
		return h3_menu_basic_shown() || h3_shell_standing_in();
	return halo2_mode_game() == 2 && h2_menu_shell_standing_in();
#else
	return 0;
#endif
}

#ifdef HALO_HALO2
/* (ui_widget.c's lobby hook) whether the lobby drawn over this engine's main menu lets its map be seen: Chupathingy's own
Halo 3 front end over its background level (halo3/h3_front_scene.inc), drawn without the dark quad under it */
int halo2_mode_menu_lobby_see_through(void)
{
	boolean h3_front_ours(void);
	boolean h3_front_scene_up(void);

	return halo2_mode_game() == 3 && h3_front_ours() && h3_front_scene_up();
}
#endif

int halo2_mode_menu_lobby_draw(void const *bounds)
{
#ifdef HALO_HALO2
	if (halo2_mode_game() == 3)
		return h3_menu_basic_draw(bounds);
	return halo2_mode_game() == 2 && h2_menu_lobby_draw(bounds);
#else
	(void)bounds;
	return 0;
#endif
}

int halo2_mode_menu_lobby_holds_input(void)
{
#ifdef HALO_HALO2
	if (halo2_mode_game() == 3)
		return h3_menu_basic_shown() || h3_shell_standing_in();
	return halo2_mode_game() == 2 && (h2_menu_lobby_holds_input() || h2_menu_shell_standing_in());
#else
	return 0;
#endif
}

#ifdef HALO_HALO2
/* (halo2_hooks.h HALO2_HOOK_PAUSE, any controller's START in a game) */
int halo2_mode_menu_pause_open_controller(short controller)
{
	if (halo2_mode_game() == 3)
		return h3_pause_open_controller(controller);
	return controller == 0 && halo2_mode_game() == 2 && h2_menu_pause_open();
}
#endif

int halo2_mode_menu_pause_open(void)
{
#ifdef HALO_HALO2
	if (halo2_mode_game() == 3)
		return h3_pause_open();
	return halo2_mode_game() == 2 && h2_menu_pause_open();
#else
	return 0;
#endif
}

/* (chat.c) whether the title's own menus have the first controller in
Halo 2 or Halo 3 mode - a main menu level or front end, a pause and its
screens and dialogs, a lobby, a postgame report -: the d-pad is theirs, so
the quick chat lines neither open nor send. 0 in Halo 1 */
int halo2_mode_menu_takes_pad(void)
{
#ifdef HALO_HALO2
	boolean h2_menu_takes_pad(void);
	boolean h3_pause_has_controller(short gamepad_index);
	boolean h3_report_up(void);

	if (halo2_mode_game() == 3)
		return h3_menu_scene() || h3_menu_basic_shown() || h3_shell_standing_in() || h3_pause_has_controller(0) ||
			h3_report_up();
	return halo2_mode_game() == 2 && (h2_menu_takes_pad() || h2_menu_shell_standing_in());
#else
	return 0;
#endif
}

#ifdef HALO_HALO2
/* (ui_widget.c's menus check, Halo 2 and Halo 3 builds only) whether Halo 3's own front end - its main menu level's
menus, Chupathingy's or the basic one over this engine's main menu, the shell standing in for the menus - has the
keyboard: its keys are then the menus' (the arrows the d-pad, Enter A, Escape B, WASD the stick: xinput_sdl.c
keyboard_gamepad), not the game's controls, which none of those menus reads. And Halo 3's pause on a level
(h3_pause.c), as Halo 2's own pause has them (h2_menu_pointer_wanted): before, its arrows and Enter were the game's
controls under it, and only Escape - the game's Start - reached it. It keeps the keyboard until the key that closed
it is let go of (h3_pause_has_controller): an Escape still held is not the game's Start again, opening it anew. 0 in
Halo 1 and Halo 2 */
int halo2_mode_menu_takes_keyboard(void)
{
	return halo2_mode_game() == 3 && (h3_menu_scene() || h3_menu_basic_shown() || h3_shell_standing_in() || h3_pause_has_controller(0));
}

/* (ui_widget.c, each frame, Halo 2 and Halo 3 builds only) the mouse, handed to Halo 3's menu on the screen - the
pause, the basic front end, the Xbox 360's front end (h3_menu_pointer.h) -: TRUE when one took it, none of it then
left for this engine's menus hidden under it. FALSE in Halo 1 and Halo 2 */
int halo2_mode_menu_pointer_take(struct halo_ui_pointer *pointer)
{
	boolean h3_menu_basic_pointer_take(struct halo_ui_pointer *pointer);
	boolean h3_menu_pointer_take(struct halo_ui_pointer *pointer);

	extern boolean invite_prompt_active(void);

	if (halo2_mode_game() != 3 || invite_prompt_active())
		return FALSE;
	/* (the Guide, the Forge menu and this engine's controls page, drawn over Halo 3's menus, take the pointer
	themselves: ui_widget.c) */
#ifdef HALO_GUIDE
	{
		extern boolean guide_active(void);

		if (guide_active())
			return FALSE;
	}
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	{
		extern boolean forge_menu_active(void);

		if (forge_menu_active())
			return FALSE;
	}
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_CONTROLS)
	{
		boolean menu_controls_up(void);

		if (menu_controls_up())
			return FALSE;
	}
#endif
	return h3_pause_pointer_take(pointer) || h3_menu_basic_pointer_take(pointer) || h3_menu_pointer_take(pointer);
}

/* (halo2_mode_map_identity) the files' kinds, its top 4 bits */
enum
{
	IDENTITY_KIND_SHIFT = 28,
	IDENTITY_KIND_XBOX = 1,
	IDENTITY_KIND_MCC = 2,
	IDENTITY_KIND_XBOX360 = 3,
	/* (then 16 bits of the map file's digest, 12 of shared.map's) */
	IDENTITY_MAP_SHIFT = 12,
	IDENTITY_MAP_MASK = 0xFFFF,
	IDENTITY_SHARED_MASK = 0xFFF,
	/* (each file's first and last this many bytes, and its size: its
	header, whose sizes, offsets and build change with any other version of
	it, and its ends, read in a moment) */
	IDENTITY_SAMPLE = 0x10000,
};

/* (the same layout as the Delta content service's, delta_content.h) */
typedef char identity_layout_check[DELTA_CONTENT_KIND_SHIFT == IDENTITY_KIND_SHIFT &&
	DELTA_CONTENT_MAP_SHIFT == IDENTITY_MAP_SHIFT && DELTA_CONTENT_MAP_MASK == IDENTITY_MAP_MASK &&
	DELTA_CONTENT_SHARED_MASK == IDENTITY_SHARED_MASK && DELTA_CONTENT_KIND_XBOX == IDENTITY_KIND_XBOX &&
	DELTA_CONTENT_KIND_MCC == IDENTITY_KIND_MCC && DELTA_CONTENT_KIND_XBOX360 == IDENTITY_KIND_XBOX360 ? 1 : -1];

/* a file's sample (above) added to context; FALSE if it can't be read */
static boolean identity_add_file(
	struct content_sha256 *context,
	char const *path)
{
	static unsigned char buffer[IDENTITY_SAMPLE];
	HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	DWORD size, high = 0, bytes_read = 0, length;
	unsigned char size_bytes[8];
	boolean ok;
	int i;

	if (file == INVALID_HANDLE_VALUE)
		return FALSE;
	size = GetFileSize(file, &high);
	ok = size != INVALID_FILE_SIZE;
	for (i = 0; i < 4; i++)
	{
		size_bytes[i] = (unsigned char)(size >> (8 * i));
		size_bytes[4 + i] = (unsigned char)(high >> (8 * i));
	}
	content_sha256_add(context, size_bytes, sizeof(size_bytes));
	length = (!high && size < IDENTITY_SAMPLE) ? size : IDENTITY_SAMPLE;
	ok = ok && ReadFile(file, buffer, length, &bytes_read, NULL) && bytes_read == length;
	if (ok)
		content_sha256_add(context, buffer, length);
	if (ok && (high || size > IDENTITY_SAMPLE))
	{
		LONG back_high = -1;

		ok = SetFilePointer(file, -(LONG)IDENTITY_SAMPLE, &back_high, FILE_END) != INVALID_SET_FILE_POINTER &&
			ReadFile(file, buffer, IDENTITY_SAMPLE, &bytes_read, NULL) && bytes_read == IDENTITY_SAMPLE;
		if (ok)
			content_sha256_add(context, buffer, IDENTITY_SAMPLE);
	}
	CloseHandle(file);
	return ok;
}

/* a file's digest's first bits (mask), 0 if it can't be read */
static unsigned long identity_file_bits(
	char const *path,
	unsigned long mask)
{
	struct content_sha256 context;
	unsigned char digest[CONTENT_SHA256_SIZE];
	unsigned long bits;

	content_sha256_begin(&context);
	if (!identity_add_file(&context, path))
		return 0;
	content_sha256_end(&context, digest);
	bits = ((unsigned long)digest[0] << 8 | digest[1]) & mask;
	/* (never 0, which is no file) */
	return bits ? bits : 1;
}

void h2_tag_map_set_other_set(boolean other_set);

/* a custom map's whole identity (map_name's file in the mode's folder):
FALSE for a stock map, or one that can't be read */
static boolean halo2_mode_custom_identity(
	char const *map_name,
	struct delta_content_custom *custom)
{
	int title = halo2_mode_game() == 3 ? 3 : 2;
	struct mcc_custom_map map;
	char source[300], path[1024], file[64];
	char const *name;
	unsigned long system_milliseconds(void);
	unsigned long started;

	memset(custom, 0, sizeof(*custom));
	(void)file;
	/* (the map's own file: the mode's folder's, or an MCC Workshop item's,
	<file>@<item id>, halo2_mode_map_source) */
	if (!halo2_mode_map_custom(map_name) || !halo2_mode_custom_map_of(title, map_name, &map) ||
		!halo2_mode_map_source(map_name, source, sizeof(source), &name) || !name)
	{
		return FALSE;
	}
	platform_translate_path(source, path, sizeof(path));
	started = system_milliseconds();
	if (!mcc_custom_map_digest(path, &map, custom->digest))
	{
		platform_log("halo%d: the custom map %s couldn't be read whole: no identity", title, name);
		return FALSE;
	}
	if (system_milliseconds() - started > 250)
		platform_log("halo%d: the custom map %s read whole for its identity in %lu ms", title, name,
			system_milliseconds() - started);
	custom->title = title;
	custom->workshop_id = map.workshop_id;
	memcpy(custom->version, map.version, sizeof(custom->version));
	return TRUE;
}

/* why the mode refused the last join (halo2_mode_join_refused: the host's
files are not this machine's, its map is not here), as the player was told;
"" for none. Halo 3's front ends say it on their game lists (h3_net.c) */
static char halo2_mode_join_refusal_text[192];

char const *halo2_mode_join_refusal(void)
{
	return halo2_mode_join_refusal_text;
}

void halo2_mode_join_refusal_clear(void)
{
	halo2_mode_join_refusal_text[0] = 0;
}

/* a refused join's line said (Halo 2's front end: its own error dialog,
which shows in a full screen game too; Halo 3's front end: its own dialog;
without the front end, the message box) */
static void halo2_mode_join_refusal_say(
	char const *message)
{
	snprintf(halo2_mode_join_refusal_text, sizeof(halo2_mode_join_refusal_text), "%s", message);
	if (halo2_mode_game() == 2)
	{
		void h2_menu_join_refused(char const *text);

		platform_log("%s: %s", JOIN_FAILED_TITLE, message);
		h2_menu_join_refused(message);
	}
	else if (!halo2_mode_join_message(message))
		platform_show_message(JOIN_FAILED_TITLE, message);
}

void halo2_mode_join_refusal_show(
	char const *message)
{
	if (message && message[0])
		halo2_mode_join_refusal_say(message);
}

boolean halo2_mode_workshop_files_mcc(void)
{
	char path[300];

	if (halo2_mode_game() == 3)
		return snprintf(path, sizeof(path), "%sshared.map", HALO3_MODE_MAPS_PATH) < (int)sizeof(path) &&
			h3_cache_file_is_halo3(path);
	return halo2_mode_game() == 2 && snprintf(path, sizeof(path), "%sshared.map", HALO2_MODE_MAPS_PATH) < (int)sizeof(path) &&
		h2_cache_file_is_mcc(path);
}

/* (identity_refused) a game on a custom map - the host's identity has the
custom bit, or this machine's map of the name is custom -: its whole
identity (the record's map name's last 64 bytes: map_name is that field)
against this machine's. A host that sent none is refused, a map not here is
left to the join's own check (it isn't in the player's files) */
static boolean custom_identity_refused(
	char const *map_name,
	unsigned long version)
{
	int title = halo2_mode_game() == 3 ? TITLE_HALO3 : TITLE_HALO2;
	struct delta_content_custom host, mine;
	boolean host_sent, mine_custom;
	unsigned long identity;
	char message[192], shown[MCC_CUSTOM_MAP_NAME_SIZE], file[64];
	char const *name;
	int verdict;

	if (!halo2_mode_map_installed(map_name))
		return FALSE;
	host_sent = delta_content_custom_unpack(map_name, &host);
	mine_custom = halo2_mode_custom_identity(map_name, &mine);
	identity = halo2_mode_map_identity(map_name);
	verdict = delta_content_custom_check(title, version, host_sent ? &host : NULL, identity,
		mine_custom ? &mine : NULL);
	if (!delta_content_refused(verdict))
	{
		platform_log("halo%d: the game's custom map %s is this machine's: Workshop item %llu, version %u.%u.%u (%08lx)",
			title, map_name, mine.workshop_id, mine.version[0], mine.version[1], mine.version[2], identity);
		return FALSE;
	}
	name = halo2_mode_file_name(map_name, file, sizeof(file));
	if (!halo2_mode_custom_map_text(map_name, shown, (long)sizeof(shown), NULL, 0))
		snprintf(shown, sizeof(shown), "%s", name ? halo2_mode_title_map_title(title, name) : map_name);
	delta_content_custom_refusal(title, verdict, version, host_sent ? &host : NULL, identity,
		mine_custom ? &mine : NULL, shown, message, (int)sizeof(message));
	platform_log("halo%d: not joining the game on the custom map %s (verdict %d): its files are %08lx%s, ours %08lx: %s",
		title, map_name, verdict, version, host_sent ? "" : " with no custom identity", identity, message);
	halo2_mode_join_refusal_say(message);
	return TRUE;
}

/* whether a host's map identity (version: halo2_mode_map_identity on the
host; 0 from a host older than it, checked for nothing) is not this
machine's for the map: then the player is told which files differ (the
Delta content service's check and its line, delta_services/delta_content.h) */
static boolean identity_refused(
	char const *map_name,
	unsigned long version)
{
	int title = halo2_mode_game() == 3 ? TITLE_HALO3 : TITLE_HALO2;
	unsigned long mine;
	char message[192], file[64];
	char const *name;
	int verdict;

	h2_tag_map_set_other_set(FALSE);
	/* (a custom map, the host's or this machine's of the name: its whole
	identity checked, never joined unchecked) */
	if (((unsigned long)version & DELTA_CONTENT_CUSTOM) || halo2_mode_map_custom(map_name))
		return custom_identity_refused(map_name, version);
	/* (an older host's 0: nothing to check, and no file read) */
	if (!version || !(version >> DELTA_CONTENT_KIND_SHIFT))
		return FALSE;
	mine = halo2_mode_map_identity(map_name);
	verdict = delta_content_check(title, version, mine);
	if (!delta_content_refused(verdict))
		return FALSE;
	name = halo2_mode_file_name(map_name, file, sizeof(file));
	/* (the other set of a map measured to play the same - an Xbox host's
	Lockout on MCC's files, a 360 host's Guardian on MCC's, or the reverse -:
	joined, the game's messages naming tags by name, h2_tag_map.c; the host's
	level checked once it is loaded, by its digest with its build stamp,
	h2_net_stamp.c) */
	if (name && delta_content_other_set_playable(title, version, mine, name))
	{
		h2_tag_map_set_other_set(TRUE);
		platform_log("halo%d: joining the game on %s on the other set of its files (%08lx, ours %08lx): measured to play the same",
			title == TITLE_HALO3 ? 3 : 2, map_name, version, mine);
		return FALSE;
	}
	delta_content_refusal(title, verdict, version, mine, name ? halo2_mode_map_title(name) : map_name, message,
		(int)sizeof(message));
	platform_log("halo2: not joining the game on %s: its files are %08lx, ours %08lx", map_name, version, mine);
	halo2_mode_join_refusal_say(message);
	return TRUE;
}
#endif

unsigned long halo2_mode_map_identity(
	char const *map_name)
{
#ifdef HALO_HALO2
	char const *folder = halo3_mode_active() ? HALO3_MODE_MAPS_PATH : HALO2_MODE_MAPS_PATH;
	char path[300], file[64];
	char const *name;
	unsigned long kind, map_bits, shared_bits;

	(void)file;
	/* (the map's own file: the mode's folder's, or an MCC Workshop item's) */
	if (!halo2_mode_map_installed(map_name) || !halo2_mode_map_source(map_name, path, sizeof(path), &name) || !name)
		return 0;
	switch (map_format_of_file(path))
	{
	case _map_format_halo2_xbox: kind = IDENTITY_KIND_XBOX; break;
	case _map_format_halo2_mcc: case _map_format_halo3_mcc: kind = IDENTITY_KIND_MCC; break;
	case _map_format_halo3_xbox360: kind = IDENTITY_KIND_XBOX360; break;
	default: return 0;
	}
	/* (a custom map: its whole digest's first bits, and the custom bit; its
	whole identity rides in the record's map name, halo2_mode_map_name_identity) */
	{
		struct delta_content_custom custom;

		if (halo2_mode_custom_identity(map_name, &custom))
		{
			map_bits = ((unsigned long)custom.digest[0] << 8 | custom.digest[1]) & IDENTITY_MAP_MASK;
			kind |= DELTA_CONTENT_CUSTOM >> IDENTITY_KIND_SHIFT;
		}
		else if (halo2_mode_map_custom(map_name))
			return 0;
		else if (!(map_bits = identity_file_bits(path, IDENTITY_MAP_MASK)))
			return 0;
	}
	/* (and the shared.map it plays with: an MCC Workshop item's own, when it
	ships one, h2_resource_directory) */
	if (h2_map_storage_workshop_folder(path))
	{
		char const *h2_resource_directory(char const *preferred, char const *file);
		char map_folder[300];

		snprintf(map_folder, sizeof(map_folder), "%.*s", (int)(strlen(path) - strlen(name) - 4), path);
		snprintf(path, sizeof(path), "%sshared.map", h2_resource_directory(map_folder, "shared.map"));
	}
	else if (h3_map_storage_workshop_folder(path))
	{
		char map_folder[300];

		snprintf(map_folder, sizeof(map_folder), "%.*s", (int)(strlen(path) - strlen(name) - 4), path);
		snprintf(path, sizeof(path), "%sshared.map", h3_workshop_shared_folder(map_folder, "shared.map"));
	}
	else
		snprintf(path, sizeof(path), "%sshared.map", folder);
	/* (none: 0, as every copy without one has) */
	shared_bits = identity_file_bits(path, IDENTITY_SHARED_MASK);
	return (kind << IDENTITY_KIND_SHIFT | map_bits << IDENTITY_MAP_SHIFT | shared_bits) & 0xFFFFFFFFUL;
#else
	(void)map_name;
	return 0;
#endif
}

void halo2_mode_map_name_identity(
	char *map_name,
	long size)
{
#ifdef HALO_HALO2
	struct delta_content_custom custom;

	/* (outside the modes nothing is touched: Halo 1's record is as it was) */
	if (!halo2_mode_active() || !map_name || size < DELTA_CONTENT_CUSTOM_OFFSET + DELTA_CONTENT_CUSTOM_SIZE)
		return;
	delta_content_custom_pack(map_name, halo2_mode_custom_identity(map_name, &custom) ? &custom : NULL);
#else
	(void)map_name;
	(void)size;
#endif
}

boolean halo2_mode_join_refused(
	char const *map_name,
	unsigned long version,
	struct network_game_client *client)
{
	struct transport_address host;

	if (!halo2_mode_active())
		return FALSE;
	/* (Halo 3: ODST joins no game, not even on this network) */
	if (halo3odst_mode_active())
	{
		platform_log("halo3odst: not joining the game on %s: ODST plays offline", map_name ? map_name : "?");
#ifdef HALO_HALO2
		if (halo2_mode_join_message("ODST plays offline."))
			return TRUE;
#endif
		platform_show_message(JOIN_FAILED_TITLE, "ODST plays offline.");
		return TRUE;
	}
#ifdef HALO_HALO2
	/* (an MCC Workshop map the player doesn't have: the join left, and the
	item offered from Steam - never from the host -, the game joined again
	once it is in place and its map checked in full then, custom_identity_refused;
	or why not, in one line: halo2/h2_workshop_join.c) */
	if (map_name && map_name[0] && (halo2_mode_game() == 2 || halo2_mode_game() == 3) &&
		!halo2_mode_map_installed(map_name))
	{
		memset(&host, 0, sizeof(host));
		if (client)
			network_game_client_get_remote_server_address(client, &host);
		if (h2_workshop_join_offer(map_name, host.address_length == 4 ? (unsigned long)host.address.long_words[0] : 0,
			(unsigned short)host.port))
		{
			return TRUE;
		}
	}
#endif
	/* (the host's files not this machine's - MCC's and the Xbox's, or
	another version of the map: refused before the game starts, which would
	never load the level) */
#ifdef HALO_HALO2
	if (map_name && map_name[0] && identity_refused(map_name, version))
		return TRUE;
#else
	(void)version;
#endif
	/* (HALO_H3_TEST_JOIN=1: a Halo 3 mode test's second copy on this
	machine joins - the other player's third-person Spartan seen; the host
	takes only a loopback or local machine: halo2_mode_remote_machine_refused) */
#ifdef HALO_HALO2
	if (halo2_mode_game() == 3 && getenv("HALO_H3_TEST_JOIN") && atoi(getenv("HALO_H3_TEST_JOIN")))
		return FALSE;
#endif
	/* (Halo 2 mode: any host's game, a dedicated server's on the internet
	too, on a map the player's Halo 2 files have; never one asked of the
	host or a map repository, which have no Halo 2 maps to give. Halo 3
	mode likewise, on a map its Halo 3 files have) */
#ifdef HALO_HALO2
	if (halo2_mode_game() == 2 || halo2_mode_game() == 3)
	{
		int game = halo2_mode_game();
		char file[64];

		/* (Halo 2: a campaign level, a network co-op game's, whose file is
		in the player's Halo 2 files) */
		extern long h2_campaign_level_index(char const *map_name);
		extern boolean h3_coop_campaign_level(char const *map_name);
		/* (Halo 3 likewise: one of its missions, in the player's Halo 3 files - h3_coop.c) */
		boolean campaign = ((game == 2 && map_name && h2_campaign_level_index(map_name) != NONE) ||
			(game == 3 && h3_coop_campaign_level(map_name))) && halo2_mode_map_installed(map_name);

		if (map_name && map_name[0] && !campaign && !halo2_mode_multiplayer_map(map_name))
		{
			char message[192];
			char const *name = halo2_mode_file_name(map_name, file, sizeof(file));

			snprintf(message, sizeof(message), "%s isn't in your Halo %d files.",
				name ? halo2_mode_title_map_title(game, name) : map_name, game);
			snprintf(halo2_mode_join_refusal_text, sizeof(halo2_mode_join_refusal_text), "%s", message);
			platform_log("halo2: not joining the game on %s: no such Halo %d multiplayer map here", map_name, game);
			/* (Halo 2's front end: its own error dialog, as identity_refused's;
			Halo 3's: its own dialog) */
			if (game == 2)
			{
				void h2_menu_join_refused(char const *text);

				platform_log("%s: %s", JOIN_FAILED_TITLE, message);
				h2_menu_join_refused(message);
			}
			else if (!halo2_mode_join_message(message))
				platform_show_message(JOIN_FAILED_TITLE, message);
			return TRUE;
		}
		return FALSE;
	}
#endif
	/* (system link: a host on this network) */
	memset(&host, 0, sizeof(host));
	if (client)
		network_game_client_get_remote_server_address(client, &host);
	if (client && network_rules_address_is_local((uint32_t)host.address.long_words[0]))
		return FALSE;
	platform_log("halo2: not joining the game on %s: Halo 2 mode joins no online games yet", map_name ? map_name : "?");
	platform_show_message(JOIN_FAILED_TITLE, HALO2_JOIN_FROM_HALO2_MODE);
	return TRUE;
}

boolean halo2_mode_remote_machine_refused(
	unsigned long address)
{
	if (!halo2_mode_active())
		return FALSE;
	/* (Halo 2 and Halo 3 modes host any machine: one of another title is
	told apart by the closed bit its lists read, and, with the Delta wire's
	titles, by its HELLO) */
	if (halo2_mode_game() == 2 || halo2_mode_game() == 3)
		return FALSE;
	/* (Halo 3: ODST hosts no machine) */
	if (halo3odst_mode_active())
	{
		platform_log("halo3odst: refusing a machine: ODST plays offline");
		return TRUE;
	}
	/* (system link: a machine on this network) */
	if (network_rules_address_is_local((uint32_t)address))
		return FALSE;
	platform_log("halo2: refusing a machine from elsewhere: Halo 2 mode hosts no online games yet");
	return TRUE;
}

/* ---------- Halo 3 mode: Project Ark's Halo 3 units' updates */

/* (hs_runtime.c, each tick after the scripts: halo2_hooks.h) a Halo 3
mission's squads placed as its scripts place them and the playthrough
harness (h3_campaign.c), its allies (h3_ai.c), Halo 3's equipment
(h3_equipment.c) and the scenario's kill triggers, as Project Ark's
hs_runtime.c runs them */
void halo3_mode_update(
	void)
{
#ifdef HALO_HALO2
	void h3_campaign_update(void);
	void h3_ai_update(void);
	void h3_equipment_update(void);
	void h3_kill_volumes_update(void);
	void h3_auto_turrets_update(void);
	void h3_vehicle_stall_update(void);
	void h3_water_update(void);

	/* (hud1: each local player's zoom followed, both modes - hud1_zoom.c) */
	{
		void hud1_zoom_tick(void);

		hud1_zoom_tick();
	}
	if (!halo3_mode_active())
	{
		/* (hud1, tests only: the Halo 3 test pad's hold counted in Halo 2
		mode too - h3_gameplay.c; HALO_H2_HUD1=0 leaves it as before) */
		void h3_gameplay_h2_tick(void);
		boolean h2_hud1_enabled(void);

		if (halo2_mode_active() && h2_hud1_enabled())
			h3_gameplay_h2_tick();
		return;
	}
	h3_campaign_update();
	h3_ai_update();
	h3_equipment_update();
	h3_kill_volumes_update();
	h3_auto_turrets_update();
	h3_vehicle_stall_update();
	h3_water_update();
#endif
}

/* (game.c, each tick of a network co-op joiner, which runs no scripts - only
the host does, and with them Halo 3's campaign, AI, kill volumes and
automatic turrets: halo3_mode_update) a Halo 3 level's own updates a
multiplayer game's joiner runs too: equipment, vehicles' stalls, water; and
the co-op log (h3_coop.c) */
#ifdef HALO_HALO2
void halo3_mode_coop_client_update(
	void)
{
	void h3_equipment_update(void);
	void h3_vehicle_stall_update(void);
	void h3_water_update(void);
	void h3_coop_client_update(void);
	void hud1_zoom_tick(void);

	if (!halo3_mode_active())
		return;
	hud1_zoom_tick();
	h3_equipment_update();
	h3_vehicle_stall_update();
	h3_water_update();
	h3_coop_client_update();
}
#endif

#ifdef HALO_HALO2
/* (h3_campaign.c's cinematic frame bursts, HALO_H3_CINEMATIC_BURST: Ark's
main.c's "@shots"; this engine's screenshots take no burst, so they stay
unread) */
char halo_screenshot_burst_prefix[48];
volatile long halo_screenshot_burst_left, halo_screenshot_burst_index;
#endif

#ifdef HALO_HALO2
#include "game/cheats.h"

/* (players.c's death log in the mode) whether the deathless cheat is on */
boolean halo2_cheat_deathless(
	void)
{
	return cheat.deathless_player;
}
#endif

/* ---- each game's own controls (controller_layout.c), as Halo: The Master
Chief Collection keeps them: Halo 2's chosen on its BUTTONS screen, Halo 3's
on its BUTTON LAYOUT. One layout per game for every local player (Halo 2's
split screen too: its players share it, as this mode's one Halo 2 profile).
Halo's own stays its profile's, untouched */

#if defined(HALO_HALO2)
/* (HALO2_HOOK_GAME_BUTTONS: input_abstraction.c's defaults, player_ui.c's
controls from a profile) the game's buttons in place of Halo's */
void halo2_mode_controls_buttons(
	unsigned char *buttons)
{
	if (halo2_mode_game() != 0)
		controller_layout_game_buttons(buttons);
}

/* (input_abstraction.c's keyboard_controls_update) the keyboard and mouse's actions that only Halo 2 and Halo 3 have
(halo_keyboard.h; their keys are [controls_halo2]'s and [controls_halo3]'s),
given to the controls the game reads them from, here and nowhere else:
- the left hand's key is the switch weapon control held, which takes a weapon
  into the left hand and drops it (h2_dual_wield.c); by itself it never
  switches weapons (halo2_mode_controls_dual_key);
- the left weapon's trigger, when it has a key, is the grenade control while
  two weapons are held, in place of the grenade key (which throws nothing
  then); with no key the grenade key fires it, as before;
- the left weapon's reload, when it has a key, reloads the left weapon alone
  while two are held, and the reload key then reloads the right one alone
  (h2_dual_wield_reload_keys); with no key the reload key reloads both, as
  before;
- Halo 3's equipment key is the flashlight control, which deploys what is
  carried (h3_equipment.c).
Halo's own game has none of them. pad_switch: the controller's own switch
weapon button is down. HALO_CONTROLS_LOG=1: a line each time the keys held
change, before and after */
static boolean halo2_controls_dual_key[MAXIMUM_GAMEPADS];
/* the keyboard's actions down at the controller's last reading (h2_dual_wield.c: a Halo 3 pad's bumpers are the
pad's own, not the keys that share their controls) */
static unsigned long halo2_controls_keys[MAXIMUM_GAMEPADS];

unsigned long halo2_mode_controls_keyboard(
	short controller_index,
	unsigned long held,
	boolean pad_switch)
{
	static unsigned long logged[MAXIMUM_GAMEPADS][2];
	static int logging = -1;
	unsigned long keys = held;
	int game = halo2_mode_game();
	long player_index;
	struct player_datum *player;
	boolean dual = FALSE;

	held &= ~(FLAG(HALO_KEYBOARD_DUAL_WIELD) | FLAG(HALO_KEYBOARD_FIRE_LEFT) | FLAG(HALO_KEYBOARD_EQUIPMENT) |
		FLAG(HALO_KEYBOARD_RELOAD_LEFT));
	if (game == 0 || controller_index < 0 || controller_index >= MAXIMUM_GAMEPADS)
		return held;
	halo2_controls_keys[controller_index] = keys;
	halo2_controls_dual_key[controller_index] = FALSE;
	if (TEST_FLAG(keys, HALO_KEYBOARD_DUAL_WIELD))
	{
		halo2_controls_dual_key[controller_index] = !TEST_FLAG(held, HALO_KEYBOARD_SWITCH_WEAPON) && !pad_switch;
		held |= FLAG(HALO_KEYBOARD_SWITCH_WEAPON);
	}
	if (halo_keyboard_action_bound(HALO_KEYBOARD_FIRE_LEFT))
	{
		player_index = controller_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS ? local_player_get_player_index(controller_index) : NONE;
		player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		dual = player && player->unit_index != NONE && dual_wield_left_weapon(player->unit_index) != NONE;
		if (dual)
			SET_FLAG(held, HALO_KEYBOARD_THROW_GRENADE, TEST_FLAG(keys, HALO_KEYBOARD_FIRE_LEFT));
	}
	if (halo_keyboard_action_bound(HALO_KEYBOARD_RELOAD_LEFT))
	{
		void h2_dual_wield_reload_keys(long unit_index, boolean left, boolean right);

		player_index = controller_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS ? local_player_get_player_index(controller_index) : NONE;
		player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		if (player && player->unit_index != NONE && dual_wield_left_weapon(player->unit_index) != NONE &&
			(TEST_FLAG(keys, HALO_KEYBOARD_RELOAD_LEFT) || TEST_FLAG(keys, HALO_KEYBOARD_RELOAD)))
		{
			h2_dual_wield_reload_keys(player->unit_index, TEST_FLAG(keys, HALO_KEYBOARD_RELOAD_LEFT), TEST_FLAG(keys, HALO_KEYBOARD_RELOAD));
		}
	}
	if (game == 3 && TEST_FLAG(keys, HALO_KEYBOARD_EQUIPMENT))
		held |= FLAG(HALO_KEYBOARD_FLASHLIGHT);
	if (logging < 0)
		logging = getenv("HALO_CONTROLS_LOG") && atoi(getenv("HALO_CONTROLS_LOG")) ? 1 : 0;
	if (logging && (logged[controller_index][0] != keys || logged[controller_index][1] != held))
	{
		logged[controller_index][0] = keys;
		logged[controller_index][1] = held;
		platform_log("controls %ld: player %d keys %06lx%s%s%s%s -> game %06lx%s%s%s%s", (long)game_time_get(), (int)controller_index, keys,
			TEST_FLAG(keys, HALO_KEYBOARD_DUAL_WIELD) ? " dual_wield" : "",
			TEST_FLAG(keys, HALO_KEYBOARD_FIRE_LEFT) ? " fire_left" : "",
			TEST_FLAG(keys, HALO_KEYBOARD_RELOAD_LEFT) ? " reload_left" : "",
			TEST_FLAG(keys, HALO_KEYBOARD_EQUIPMENT) ? " equipment" : "", held,
			TEST_FLAG(held, HALO_KEYBOARD_SWITCH_WEAPON) ? " switch_weapon" : "",
			TEST_FLAG(held, HALO_KEYBOARD_THROW_GRENADE) ? " throw_grenade" : "",
			TEST_FLAG(held, HALO_KEYBOARD_FLASHLIGHT) ? " flashlight" : "",
			halo2_controls_dual_key[controller_index] ? " (left hand only: no switch)" : dual ? " (two weapons held)" : "");
	}
	return held;
}

/* (h2_dual_wield.c) the controller's switch weapon control is down by the
keyboard's left hand key alone: it takes and drops, and switches nothing */
boolean halo2_mode_controls_dual_key(
	short controller_index)
{
	return controller_index >= 0 && controller_index < MAXIMUM_GAMEPADS && halo2_controls_dual_key[controller_index];
}

unsigned long halo2_mode_controls_keys_down(
	short controller_index)
{
	return controller_index >= 0 && controller_index < MAXIMUM_GAMEPADS ? halo2_controls_keys[controller_index] : 0;
}

/* (h2_hud.c's dual wield prompt) the left hand's key as the prompts show a
key, "[LEFT SHIFT]", while they show the keyboard's (the first player's, as
input_abstraction_port_icon_key); FALSE: the switch weapon button's picture
or key, as before */
boolean halo2_mode_controls_dual_prompt(
	short local_player_index,
	wchar_t *text,
	long count)
{
	boolean input_abstraction_port_prompt_capitals(void);
	char shown[64] = "";
	long index;

	if (local_player_index != 0 || count < 4 || !halo_keyboard_prompts_player(local_player_index) ||
		!halo_keyboard_action_shown(HALO_KEYBOARD_DUAL_WIELD, shown, sizeof(shown)))
	{
		return FALSE;
	}
	text[0] = L'[';
	for (index = 0; shown[index] && index < count - 3; index++)
	{
		char c = shown[index];

		if (input_abstraction_port_prompt_capitals() && c >= 'a' && c <= 'z')
			c = (char)(c - 'a' + 'A');
		text[index + 1] = (wchar_t)(unsigned char)c;
	}
	text[index + 1] = L']';
	text[index + 2] = 0;
	return TRUE;
}

/* the game's layout changed on its menu: every controller's buttons */
void halo2_mode_controls_changed(
	void)
{
	short controller_index;

	if (halo2_mode_game() == 0)
		return;
	for (controller_index = 0; controller_index < MAXIMUM_GAMEPADS; controller_index++)
	{
		struct game_input_preferences preferences;

		input_abstraction_get_local_player_preferences(controller_index, &preferences);
		controller_layout_game_buttons(preferences.game_control_to_xbox_buttons);
		input_abstraction_update_local_player_preferences(controller_index, &preferences);
	}
}

/* (HALO2_PROMPT_BUTTON_TEXT: hud_messaging.c) a bumper in a prompt as the pad
in use names it - RB on an Xbox pad, R1 on a PlayStation one, R on a
Switch's - in place of Halo's bitmap of the Duke's black or white button
(which shows a black blob there); NULL for any other button, for Halo, and
for a Duke or Controller S, whose black and white buttons the bitmaps are */
#ifdef HALO_CONSOLE_PROMPT_BUTTON_NAMES
char const *halo_console_prompt_button_name(short gamepad_button);
#endif

wchar_t const *halo2_mode_prompt_button_text(
	short button)
{
	static wchar_t text[16];
	char const *name;
	int kind, k;

	if (halo2_mode_game() == 0 || (button != CONTROLLER_BUTTON_BLACK && button != CONTROLLER_BUTTON_WHITE))
		return NULL;
#ifdef HALO_HANDHELD_PROMPT_BUTTONS
	/* (a handheld: no word - the message's icon is drawn as its own shoulder button, as its face buttons are) */
	(void)text;
	(void)name;
	(void)kind;
	(void)k;
	return NULL;
#elif defined(HALO_CONSOLE_PROMPT_BUTTON_NAMES)
	/* (a console whose buttons are its own and can be moved: the control the button is on now, by the console's
	name for it) */
	(void)kind;
	name = halo_console_prompt_button_name(button);
	if (!name)
		return NULL;
#else
	kind = platform_gamepad_describe(-1, NULL, 0);
	if (kind == CONTROLLER_KIND_DUKE || kind == CONTROLLER_KIND_CONTROLLER_S)
		return NULL;
	if (kind < 0)
		kind = CONTROLLER_KIND_XBOX_360;
	name = controller_layout_button_name(kind, button);
#endif
#ifndef HALO_HANDHELD_PROMPT_BUTTONS
	for (k = 0; name[k] && k < (int)NUMBEROF(text) - 1; k++)
		text[k] = (wchar_t)(unsigned char)name[k];
	text[k] = 0;
	return text;
#endif
}
#endif

#if defined(HALO_HALO2) && defined(HALO_CONSOLE_LEVELS_CLOSED)
int console_level_closed(int title, char const *level, int campaign, char *why, unsigned long why_size);
void display_error_text_when_main_menu_loaded(wchar_t const *text);
void main_goto_main_menu(void);

/* (halo2_mode_refuses_map) whether the console's port keeps a level of the mode's game closed
(halo_console_features.h), with why: the port is told whether the level's scenario is a campaign one, read from
the player's map file when it is on the console (a campaign's scenario is under levels\solo or scenarios\solo) */
static boolean halo2_mode_level_closed(char const *map_name, char *reason, long reason_size)
{
	int const title = halo3_mode_active() ? 3 : 2;
	int campaign = -1;
	char path[300], file[64], why[200];
	char const *name = halo2_mode_file_name(map_name, file, sizeof(file));
	struct map_loader_entry entry;

	if (!name)
		return FALSE;
	if (snprintf(path, sizeof(path), "%s%s.map", title == 3 ? HALO3_MODE_MAPS_PATH : HALO2_MODE_MAPS_PATH, name) <
		(int)sizeof(path) && map_loader_for_file(path, &entry) && entry.scenario[0])
	{
		campaign = strstr(entry.scenario, "\\solo\\") != NULL;
	}
	why[0] = 0;
	if (!console_level_closed(title, name, campaign, why, sizeof(why)))
		return FALSE;
	error(_error_silent, "halo%d: %s is closed in this build: refused (%s)", title, name, why);
	if (reason && reason_size > 0)
		snprintf(reason, (size_t)reason_size, "%s", why);
	return TRUE;
}

/* (network_game_manager.c's network_game_map_load_failed, through mcc_main.h on a console without MCC maps) a game
another machine hosts on a level this build keeps closed: left with why said (the menus' error, and a toast where
the build has the Guide), back at the menus; FALSE for any other map, whose failure is the game's own */
boolean halo2_mode_closed_level_join_failed(char const *map_name)
{
	static wchar_t text[320];
	char why[200], message[320];
	short index;

	if (!halo2_mode_active() || !map_name || !halo2_mode_level_closed(map_name, why, sizeof(why)))
		return FALSE;
	error(_error_silent, "network game: %s is closed in this build: leaving the game", map_name);
	snprintf(message, sizeof(message), "This game can't be joined on this console: %s", why);
	for (index = 0; message[index] && index < (short)NUMBEROF(text) - 1; index++)
		text[index] = (wchar_t)(unsigned char)message[index];
	text[index] = 0;
	display_error_text_when_main_menu_loaded(text);
#ifdef HALO_GUIDE
	{
		void guide_toast(char const *title, char const *line);

		guide_toast(halo3_mode_active() ? "HALO 3" : "HALO 2", message);
	}
#endif
	errors_clear();
	network_game_abort();
	main_goto_main_menu();
	return TRUE;
}
#endif
