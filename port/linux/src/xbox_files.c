/*
XBOX_FILES.C

Win32 file API for the Linux build, over POSIX descriptors.

Xbox paths are translated below two roots. d:\ is the data root, the
directory holding the game's maps/ folder: paths.data (port_config.c), else the current
directory when it has maps/, else assets/ in the current directory or two
levels above the executable (the repository root for build/linux/chupathingy).
Every other drive letter X:\ is the subdirectory X/ of the save root (z:\ holds the persistent cache and saves,
u:\ user data, t:\ title data): paths.saves, else the game's own folder
(save_folder.c): $XDG_DATA_HOME/chupathingyce or ~/.local/share/chupathingyce,
%APPDATA%/ChupathingyCE on Windows. Path components are
matched case-insensitively, like the Xbox's FATX volumes.

The game's own folders are beside them (port_folders.h): data/ and logs/ in
the data root, cache/ and private/ in the save root (platform_folder). The
game's log, d:\debug.txt (and debug.old.txt), is in logs/.
*/

#include "platform.h"
#include "posix.h"
#include "port_config.h"
#include "port_folders.h"
#include "save_folder.h"
#include "steam_workshop.h"
#include "halo2_files.h"
#include "mcc_local_package.h"
#include "../game/content_map_header.h"
#include "../game/game_assets.h"

#include <ctype.h>
#include <stdarg.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#ifdef _WIN32
#define strncasecmp _strnicmp
#define strcasecmp _stricmp
#endif

/* ---------- paths */

static BOOL directory_exists(const char *path)
{
	struct posix_file_information information;

	return posix_stat(path, &information) == 0;
}

/* whether directory has a maps folder, in any case: assets_halo/maps, or
maps itself as before 0.9.3 (game_assets.h) */
static BOOL has_maps(const char *directory)
{
	char on_disk[256];

	if (!directory_exists(directory))
		return FALSE;
	if (posix_find_entry_case_insensitive(directory, "maps", on_disk, sizeof(on_disk)))
		return TRUE;
#ifndef HALO_CONSOLE_MAP_FOLDERS
	if (posix_find_entry_case_insensitive(directory, GAME_ASSETS_HALO, on_disk, sizeof(on_disk)))
	{
		char game[1100];

		snprintf(game, sizeof(game), "%s/%s", directory, on_disk);
		return posix_find_entry_case_insensitive(game, "maps", on_disk, sizeof(on_disk)) != 0;
	}
#endif
	return FALSE;
}

#if defined(HALO_HALO2) && !defined(HALO_ANDROID)
/* whether a folder (a data root to be) has the player's Halo 2 files beside
where its maps would be (maps_halo2_mcc, maps_halo2_xbox or maps_halo2 with
shared.map), or MCC's install
has them: the first start's Welcome, which asks for Halo's Xbox maps, is
not needed for Halo 2 mode (halo2_files.c finds them once the data root
is known) */
static BOOL has_halo2_files(const char *directory)
{
	/* (Halo 3's too: its pick says what it needs of Halo's, launcher.c) */
	static const char *const folders[] = { HALO2_FILES_FOLDER_MCC, HALO2_FILES_FOLDER_XBOX, HALO2_FILES_FOLDER,
		HALO3_FILES_FOLDER_MCC, HALO3_FILES_FOLDER_XBOX360, HALO3_FILES_FOLDER };
	char on_disk[256], folder[STEAM_WORKSHOP_PATH_SIZE + 300];
	size_t index;

	/* (a folder per set of files, or the older single one) */
	for (index = 0; index < sizeof(folders) / sizeof(*folders); index++)
	{
		if (directory_exists(directory) && posix_find_entry_case_insensitive(directory, folders[index], on_disk,
			sizeof(on_disk)))
		{
			snprintf(folder, sizeof(folder), "%s/%s", directory, on_disk);
			if (posix_find_entry_case_insensitive(folder, "shared.map", on_disk, sizeof(on_disk)))
				return TRUE;
		}
	}
	return (steam_workshop_mcc_folder(HALO2_FILES_MCC_FOLDER, folder, sizeof(folder)) &&
		posix_find_entry_case_insensitive(folder, "shared.map", on_disk, sizeof(on_disk))) ||
		(steam_workshop_mcc_folder(HALO3_FILES_MCC_FOLDER, folder, sizeof(folder)) &&
		posix_find_entry_case_insensitive(folder, "shared.map", on_disk, sizeof(on_disk)));
}
#endif

#ifdef HALO_64BIT
char platform_log_path[MAX_PATH];
#endif

static void trim_separators(char *path)
{
	while (strlen(path) > 1 && path[strlen(path) - 1] == '/')
		path[strlen(path) - 1] = '\0';
}

#if !defined(HALO_CONSOLE_MAP_FOLDERS) && !defined(HALO_SERVER)
static BOOL child_path(const char *directory, const char *name, char *path, unsigned long size);
static void assets_move(const char *root, BOOL logs_before);
static int map_file_family(const char *path, long *version);
#endif

const char *platform_data_root(void)
{
	static char root[MAX_PATH];

	if (!root[0])
	{
		const char *environment = config_string("paths.data");

		if (*environment)
		{
			snprintf(root, sizeof(root), "%s", environment);
		}
		else if (has_maps("."))
		{
			snprintf(root, sizeof(root), ".");
		}
		else
		{
			char executable[MAX_PATH];
			char executable_directory[MAX_PATH] = "";
#ifdef __APPLE__
			uint32_t ex_size = sizeof(executable);
			ssize_t length = _NSGetExecutablePath(executable, &ex_size) == 0 ? (ssize_t)strlen(executable) : -1;
#else
			ssize_t length = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
#endif

			if (length > 0)
			{
				char *slash;

				executable[length] = '\0';
				snprintf(executable_directory, sizeof(executable_directory), "%s", executable);
				slash = strrchr(executable_directory, '/');
				if (slash)
					*slash = '\0';
			}
			snprintf(root, sizeof(root), ".");
			if (executable_directory[0] && has_maps(executable_directory))
			{
				/* next to the executable, where the desktop ports' first start
				extracts it (platform_offer_game_data) */
				snprintf(root, sizeof(root), "%s", executable_directory);
			}
			else if (has_maps("assets"))
			{
				snprintf(root, sizeof(root), "assets");
			}
			else if (length > 0)
			{
				/* <repository>/build/linux/chupathingy -> <repository>/assets */
				char *slash;
				int level;

				executable[length] = '\0';
#ifdef __APPLE__
				/* ... and <repository>/build/macos/ChupathingyCE.app/Contents/MacOS/chupathingy:
				the nearest assets folder up to five levels up */
				for (level = 0; level < 6 && (slash = strrchr(executable, '/')); level++)
				{
					char test_assets[MAX_PATH];

					*slash = '\0';
					snprintf(test_assets, sizeof(test_assets), "%s/assets", executable);
					if (has_maps(test_assets))
					{
						snprintf(root, sizeof(root), "%s", test_assets);
						break;
					}
				}
#else
				for (level = 0; level < 3 && (slash = strrchr(executable, '/')); level++)
					*slash = '\0';
				if (level == 3 && strlen(executable) + sizeof("/assets") <= sizeof(executable))
				{
					strcat(executable, "/assets");
					if (has_maps(executable))
						snprintf(root, sizeof(root), "%s", executable);
				}
#endif
			}
#ifndef HALO_ANDROID
			{
				/* (the macOS application's data goes in its folder in
				Application Support, not in the application, and an
				AppImage's or a packaged install's in the save root's
				place: port_config.c, packaged_install.h) */
				char app_folder[MAX_PATH];
				char offered[MAX_PATH];
				const char *destination = platform_app_folder(app_folder, sizeof(app_folder))
					? app_folder : executable_directory;

				snprintf(offered, sizeof(offered), "%s", destination);
				if (!has_maps(root) && destination[0] && has_maps(destination))
					snprintf(root, sizeof(root), "%s", destination);
#ifdef HALO_HALO2
				/* (Halo 2 mode's files here or in MCC's install: no Welcome,
				data_check_maps and the setup screen say what Halo 2 mode
				still needs) */
				else if (!has_maps(root) && destination[0] && has_halo2_files(destination))
				{
					platform_log("no maps/ folder, but Halo 2's or Halo 3's files are here: no Welcome");
					snprintf(root, sizeof(root), "%s", destination);
				}
#endif
				else if (!has_maps(root) && destination[0] && platform_offer_game_data(offered, sizeof(offered)) &&
					has_maps(offered))
				{
					snprintf(root, sizeof(root), "%s", offered);
				}
				/* (with no maps anywhere, the log still goes where it can
				be written) */
				else if (!has_maps(root) && destination == app_folder)
					snprintf(root, sizeof(root), "%s", destination);
			}
#endif
			if (!has_maps(root))
				platform_log("no maps/ folder found; set paths.data in config.toml to the folder that holds maps/");
		}
		trim_separators(root);
#if !defined(HALO_CONSOLE_MAP_FOLDERS) && !defined(HALO_SERVER)
		{
			char logs_path[MAX_PATH + 8];
			BOOL logs_before;

			/* (whether Chupathingy has used it before: its logs folder
			there before this start makes one, game_assets.h) */
			logs_before = child_path(root, GAME_ASSETS_CHUPATHINGY_MARKER, logs_path, sizeof(logs_path)) &&
				directory_exists(logs_path);
#endif
		/* (the logs folder first, the log's place: "logs folder: ...", the
		game's log, debug.txt, in it) */
		platform_folder(_port_folder_logs);
		platform_log("data root: %s", root);
#if !defined(HALO_CONSOLE_MAP_FOLDERS) && !defined(HALO_SERVER)
			/* (the folders from before 0.9.3 into each game's: game_assets.h.
			Not on a dedicated server, whose data folder several images and
			pinned servers share: it reads the old folders where they are) */
			/* (nor on a dedicated server run of this build, HALO_DEDICATED:
			the same shared data folders) */
			if (getenv("HALO_DEDICATED") && getenv("HALO_DEDICATED")[0])
				platform_log("map folders: a dedicated server: every folder stays where it is and plays there");
			else
				assets_move(root, logs_before);
			/* (then Halo 2's and Halo 3's older single folders into their
			folders by set, each start: halo2_files.c) */
			halo2_files_move_sets(root);
		}
#endif
	}
	return root;
}

/* creates every missing directory along path */
static void make_directories(const char *path)
{
	char partial[MAX_PATH];
	unsigned long index;

	snprintf(partial, sizeof(partial), "%s", path);
	for (index = 1; partial[index]; index++)
	{
		/* (Windows' separators too, but not a drive's: C:\) */
		if ((partial[index] == '/' || partial[index] == '\\') && partial[index - 1] != ':')
		{
			char separator = partial[index];

			partial[index] = '\0';
			if (!directory_exists(partial))
				posix_make_directory(partial);
			partial[index] = separator;
		}
	}
	if (!directory_exists(partial))
		posix_make_directory(partial);
}

/* ---------- the game's own folders */

const char *platform_folder(enum port_folder folder)
{
	static char paths[k_port_folder_count][MAX_PATH];
	char path[MAX_PATH];
	char logs[MAX_PATH];
	const char *override = "";

	if ((int)folder < 0 || (int)folder >= k_port_folder_count)
		return ".";
	if (paths[folder][0])
		return paths[folder];
	/* (paths.logs, else a named save root's logs/: port_folders.h) */
	if (folder == _port_folder_logs && port_folder_logs_override(config_string("paths.logs"),
			PLATFORM_LOGS_FOLLOW_SAVES ? config_string("paths.saves") : "", logs, sizeof(logs)))
		override = logs;
	else if (folder == _port_folder_cache)
		override = config_string("paths.cache");
	if (!port_folder_path(folder, override, platform_data_root(),
			port_folder_in_save_root(folder) ? platform_save_root() : "", path, sizeof(path)))
	{
		snprintf(path, sizeof(path), "%s", port_folder_name(folder));
	}
	make_directories(path);
#ifdef HALO_64BIT
	/* the platform layer's log goes to the game's (xbox_kernel.c) */
	if (folder == _port_folder_logs)
		snprintf(platform_log_path, sizeof(platform_log_path), "%s/debug.txt", path);
#endif
	/* (the first caller's: they are the same) */
	if (!paths[folder][0])
	{
		snprintf(paths[folder], sizeof(paths[folder]), "%s", path);
#ifdef HALO_SERVER
		/* (a server plays the data folder's admin/gametypes, never the
		save folder's: naming that one sends a host to the wrong place) */
		if (folder != _port_folder_gametypes)
#endif
		platform_log("%s folder: %s", port_folder_name(folder), path);
	}
	return paths[folder];
}

/* the executable's folder, without its separator; 0 when it is not known */
static int executable_folder(char *path, unsigned long size)
{
	char executable[MAX_PATH];
	char *slash;
#ifdef __APPLE__
	uint32_t executable_size = sizeof(executable);
	ssize_t length = _NSGetExecutablePath(executable, &executable_size) == 0 ? (ssize_t)strlen(executable) : -1;
#else
	ssize_t length = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
#endif

	if (length <= 0)
		return 0;
	executable[length] = '\0';
	slash = strrchr(executable, '/');
#ifdef _WIN32
	if (!slash || (strrchr(executable, '\\') && strrchr(executable, '\\') > slash))
		slash = strrchr(executable, '\\');
#endif
	if (!slash)
		return 0;
	*slash = '\0';
	snprintf(path, (size_t)size, "%s", executable);
	return 1;
}

int platform_logs_folder_early(char *path, unsigned long size)
{
	const char *data = config_string("paths.data");
	char folder[MAX_PATH];

	/* (paths.logs, else a named save root's logs/, as platform_folder) */
	if (port_folder_logs_override(config_string("paths.logs"),
			PLATFORM_LOGS_FOLLOW_SAVES ? config_string("paths.saves") : "", folder, sizeof(folder)))
		snprintf(path, (size_t)size, "%s", folder);
	/* (where platform_data_root looks, without asking the player anything) */
	else if (*data)
		snprintf(path, (size_t)size, "%s/logs", data);
	else if (has_maps("."))
		snprintf(path, (size_t)size, "logs");
	else if (executable_folder(folder, sizeof(folder)) && has_maps(folder))
		snprintf(path, (size_t)size, "%s/logs", folder);
	else if (has_maps("assets"))
		snprintf(path, (size_t)size, "assets/logs");
#ifndef HALO_ANDROID
	else if (platform_app_folder(folder, sizeof(folder)))
		snprintf(path, (size_t)size, "%s/logs", folder);
#endif
	/* (where the first start puts the maps: platform_offer_game_data) */
	else if (executable_folder(folder, sizeof(folder)))
		snprintf(path, (size_t)size, "%s/logs", folder);
	else
		return 0;
	trim_separators(path);
	make_directories(path);
	return 1;
}

/* once, on the first start with the game's own save root: the saves of the
folder it shared with other builds (on macOS, the one the game used before
the application had its own), copied into it (never moved: they may still
use it) */
static void copy_shared_saves(const char *shared, const char *root)
{
	unsigned long files = 0;

	switch (save_folder_copy_once(shared, root, &files))
	{
	case _save_folder_copy_copied:
		platform_log("copied %lu files of saves (profiles, saved games, game types) from %s, "
			"the save folder shared with other builds; it is left as it was", files, shared);
		break;
	case _save_folder_copy_failed:
		platform_log("could not copy the saves from %s; the next start tries again", shared);
		break;
	default:
		break;
	}
}

const char *platform_save_root(void)
{
	static char root[MAX_PATH];

	if (!root[0])
	{
		const char *environment = config_string("paths.saves");
		const char *data_home = getenv("XDG_DATA_HOME");
		const char *home = getenv("HOME");
#ifdef __APPLE__
		char shared[MAX_PATH];

		if (*environment)
			snprintf(root, sizeof(root), "%s", environment);
		/* the macOS application keeps everything in its folder in
		Application Support (platform_app_folder), with the saves (and the
		player key: browser.c) of the folder it used before,
		~/.local/share/halo-linux, copied once, as on Linux */
		else if (platform_app_folder(root, sizeof(root)))
		{
			strncat(root, "/saves", sizeof(root) - strlen(root) - 1);
			if (save_folder_shared(_save_folder_linux, NULL, data_home, home, shared, sizeof(shared)))
				copy_shared_saves(shared, root);
		}
		else if (data_home && *data_home)
			snprintf(root, sizeof(root), "%s/halo-linux", data_home);
		else if (home && *home)
			snprintf(root, sizeof(root), "%s/.local/share/halo-linux", home);
#else
		char shared[MAX_PATH];
#ifdef _WIN32
		const enum save_folder_system system = _save_folder_windows;
#else
		const enum save_folder_system system = _save_folder_linux;
#endif

		/* paths.saves (or HALO_SAVE_ROOT) as it is, else the game's own
		folder (save_folder.c), with the saves copied from the folder it
		shared with other builds before, once */
		if (save_folder_choose(system, environment, getenv("APPDATA"), data_home, home,
				root, sizeof(root), shared, sizeof(shared)))
		{
			if (shared[0])
				copy_shared_saves(shared, root);
		}
#endif
		else
			snprintf(root, sizeof(root), "%s", platform_data_root());
		trim_separators(root);
		make_directories(root);
		platform_log("save root: %s", root);
	}
	return root;
}

/* whether an Xbox path is d:\<one of names>: its name, or NULL */
static const char *d_file_name(const char *xbox_path, const char *const *names, unsigned long count)
{
	const char *name = xbox_path;
	unsigned long index;

	if ((name[0] != 'd' && name[0] != 'D') || name[1] != ':')
		return NULL;
	name += 2;
	while (*name == '\\' || *name == '/')
		name++;
	for (index = 0; index < count; index++)
	{
		const char *a = name, *b = names[index];

		while (*a && tolower((unsigned char)*a) == *b)
		{
			a++;
			b++;
		}
		if (!*a && !*b)
			return names[index];
	}
	return NULL;
}

/* whether an Xbox path is the game's log, d:\debug.txt or d:\debug.old.txt
(errors.c), which is in logs/: its name, or NULL */
static const char *log_file_name(const char *xbox_path)
{
	static const char *const names[] = { "debug.txt", "debug.old.txt" };

	return d_file_name(xbox_path, names, sizeof(names) / sizeof(*names));
}

/* whether an Xbox path is one of the player's own files the game keeps on
d:\, which are in the save root (a test's HALO_SAVE_ROOT keeps them
there): the debug camera's d:\camera.txt (director.c's
debug_camera_save and debug_camera_load): its name, or NULL */
static const char *save_root_file_name(const char *xbox_path)
{
	static const char *const names[] = { "camera.txt" };

	return d_file_name(xbox_path, names, sizeof(names) / sizeof(*names));
}
#ifdef HALO_WINDOW_REBASE
/* A saved game is the game state written out raw, pointers and all
(saved games/game_state_xbox.c): z:\savegame.bin, the checkpoint the game
reverts to, and savegame.bin in the player's profile folder on u:\, the one
"save and quit" leaves for the next run. Its pointers are into the window
where it was written, and its header does not say where that was, so read
with the window elsewhere it points at memory the process is not using.
With the window moved (cseries/xbox_address.h) the file is named for the
window's address, savegame-20000000.bin: a run with the window elsewhere
does not see it and starts the level over, and a later run at that address
finds it again. Nothing else the game keeps holds a pointer, and stays where
it is. With the window at its linked address the name is the game's own.
Returns xbox_path, or the renamed path in buffer. */
static const char *window_save_path(const char *xbox_path, char *buffer, unsigned long buffer_size)
{
	static const char save_name[] = "savegame.bin";
	const char *name = xbox_path;
	const char *cursor;
	unsigned long index;

	if (PLATFORM_CONTIGUOUS_BASE == 0x80000000UL)
		return xbox_path;
	for (cursor = xbox_path; *cursor; cursor++)
	{
		if (*cursor == '\\' || *cursor == '/' || *cursor == ':')
			name = cursor + 1;
	}
	/* (in any case; Windows has no strcasecmp) */
	for (index = 0; index < sizeof(save_name); index++)
	{
		if (tolower((unsigned char)name[index]) != save_name[index])
			return xbox_path;
	}
	snprintf(buffer, buffer_size, "%.*ssavegame-%08lx.bin", (int)(name - xbox_path), xbox_path,
		(unsigned long)PLATFORM_CONTIGUOUS_BASE);
	return buffer;
}
#endif

/* MCC maps' folder in a path: maps_mcc, or GulchCE's mcc_maps (mcc_maps.h),
its length when cursor starts with one and a separator follows; else 0 */
static unsigned long mcc_folder_prefix(const char *cursor)
{
	static const char *const names[] = { "maps_mcc", "mcc_maps" };
	unsigned long name, index;

	for (name = 0; name < 2; name++)
	{
		for (index = 0; index < 8 && tolower((unsigned char)cursor[index]) == names[name][index]; index++)
			;
		if (index == 8 && (cursor[8] == '\\' || cursor[8] == '/'))
			return 8;
	}
	return 0;
}

/* maps_mcc\<Workshop item id>\... where the data root has no such package folder: the item's maps folder in the
player's Steam library (steam_workshop.h). The rest of the path after the id in rest (PeterRichardsonGolf's and
chester's, from GulchCE, on our path translation) */
static int translate_workshop(const char *cursor, char *resolved, unsigned long size, const char **rest)
{
	char id[STEAM_WORKSHOP_ID_SIZE], package[1024], data_folder[1100], local_name[256], folder[16];
	unsigned long length = 0, prefix;

	while (*cursor == '\\' || *cursor == '/')
		cursor++;
	/* a Workshop folder copied whole into the data root, with its nested
	maps (mcc_local_package.c); no Steam needed */
	if (mcc_local_package_path(cursor, platform_data_root(), resolved, size))
	{
		*rest = cursor + strlen(cursor);
		return 1;
	}
	prefix = mcc_folder_prefix(cursor);
	if (!prefix)
		return 0;
	memcpy(folder, cursor, prefix);
	folder[prefix] = 0;
	cursor += prefix + 1;
	/* MCC-owned resource discovery also serves the virtual fopen path. */
	if (steam_workshop_resource_path(cursor, platform_data_root(), resolved, size))
	{
		*rest = cursor + strlen(cursor);
		return 1;
	}
	while (cursor[length] >= '0' && cursor[length] <= '9' && length + 1 < sizeof(id))
	{
		id[length] = cursor[length];
		length++;
	}
	id[length] = 0;
	if (!length || (cursor[length] && cursor[length] != '\\' && cursor[length] != '/'))
		return 0;
	/* a package folder of that name in the data root wins */
	if (posix_find_entry_case_insensitive(platform_data_root(), folder, local_name, sizeof(local_name)))
	{
		snprintf(data_folder, sizeof(data_folder), "%s/%s", platform_data_root(), local_name);
		if (posix_find_entry_case_insensitive(data_folder, id, local_name, sizeof(local_name)))
			return 0;
	}
	/* (in maps_mcc's new place too: assets_halo/mcc, game_assets.h) */
	if (platform_assets_folder(platform_data_root(), folder, data_folder, sizeof(data_folder)) &&
		posix_find_entry_case_insensitive(data_folder, id, local_name, sizeof(local_name)))
	{
		return 0;
	}
	if (!steam_workshop_package_folder(id, package, sizeof(package)) ||
		strlen(package) >= size)
		return 0;
	snprintf(resolved, size, "%s", package);
	trim_separators(resolved);
	*rest = cursor + length;
	return 1;
}

#ifdef HALO_HALO2
/* maps_halo2\... where the data root has no such folder with Halo 2's maps: the found one, a set's own
(maps_halo2_mcc, maps_halo2_xbox) or MCC's own folder of them in the player's Steam library (halo2_files.h),
read in place. The rest of the path after the folder in rest. Halo 3
mode's maps_halo3\... the same way */
static void translate_game_folder(const char *cursor, char *resolved, unsigned long size, const char **rest,
	const char *folder, int (*local)(void), int (*found_folder)(char *, unsigned long))
{
	char found[1024];
	unsigned long length = (unsigned long)strlen(folder);

	while (*cursor == '\\' || *cursor == '/')
		cursor++;
	if (strncasecmp(cursor, folder, length) || (cursor[length] && cursor[length] != '\\' && cursor[length] != '/'))
		return;
	if (local() || !found_folder(found, sizeof(found)) || strlen(found) >= size)
		return;
	snprintf(resolved, size, "%s", found);
	*rest = cursor + length;
}

static void translate_halo2(const char *cursor, char *resolved, unsigned long size, const char **rest)
{
	translate_game_folder(cursor, resolved, size, rest, HALO2_FILES_FOLDER, halo2_files_in_place, halo2_files_folder);
	if (*rest != cursor)
		return;
	translate_game_folder(cursor, resolved, size, rest, HALO3_FILES_FOLDER, halo3_files_in_place, halo3_files_folder);
}

/* maps_halo2_workshop\<item id>\... (or maps_halo3_workshop\...): an MCC Workshop item's own folder (a Halo 2 or
Halo 3 item's maps and shared files), in the Steam library that has it, read in place (halo2/h2_map_storage.h,
steam_workshop_item_folder). The rest of the path after the id in rest */
static void translate_halo2_workshop(const char *cursor, char *resolved, unsigned long size, const char **rest)
{
	static const char halo2[] = "maps_halo2_workshop", halo3[] = "maps_halo3_workshop";
	char id[STEAM_WORKSHOP_ID_SIZE], found[1024];
	unsigned long length = (unsigned long)strlen(halo2), digits = 0;

	while (*cursor == '\\' || *cursor == '/')
		cursor++;
	if ((strncasecmp(cursor, halo2, length) && strncasecmp(cursor, halo3, length)) ||
		(cursor[length] != '\\' && cursor[length] != '/'))
	{
		return;
	}
	cursor += length + 1;
	while (cursor[digits] >= '0' && cursor[digits] <= '9' && digits + 1 < sizeof(id))
	{
		id[digits] = cursor[digits];
		digits++;
	}
	id[digits] = 0;
	if (!digits || (cursor[digits] && cursor[digits] != '\\' && cursor[digits] != '/') ||
		!steam_workshop_item_folder(id, found, sizeof(found)) || strlen(found) >= size)
	{
		return;
	}
	cursor += digits;
	/* (a level's map, <file>@<item id>.map right below the item: its .map
	file wherever it is in the item, h2_workshop_maps.h; its name may be cut
	short to fit a level's 31 letters) */
	{
		const char *name = cursor + 1;
		unsigned long name_length = (unsigned long)strlen(cursor[0] ? name : ""), stem_length;
		char stem[64], map[1024];

		if (cursor[0] && !strchr(name, '\\') && !strchr(name, '/') && name_length > digits + 5 &&
			!strcasecmp(name + name_length - 4, ".map") && name[name_length - 5 - digits] == '@' &&
			!strncmp(name + name_length - 4 - digits, id, digits))
		{
			stem_length = name_length - 5 - digits;
			if (!stem_length || stem_length >= sizeof(stem))
				return;
			memcpy(stem, name, stem_length);
			stem[stem_length] = 0;
			/* (more than one, or none: no such file, the read fails) */
			if (steam_workshop_item_map(id, stem, name_length - 4 >= 31, map, sizeof(map)) != 1 || strlen(map) >= size)
				snprintf(map, sizeof(map), "%s/%s", found, name);
			snprintf(resolved, size, "%s", map);
			*rest = name + name_length;
			return;
		}
	}
	snprintf(resolved, size, "%s", found);
	trim_separators(resolved);
	*rest = cursor;
}

/* mcc\... (the Halo content folder Halo 2 and Halo 3 modes' kit looks in for
MCC's own bloodgulch.map, h2_level.c) where the data root has no mcc folder:
MCC's install in the player's Steam library, read in place. Those modes only */
static void translate_mcc_install(const char *cursor, char *resolved, unsigned long size, const char **rest)
{
	const char *pack = config_string("game.pack_menus");
	char found[1024], on_disk[256];

	while (*cursor == '\\' || *cursor == '/')
		cursor++;
	if (!pack || !halo2_files_pick(pack, NULL))
		return;
	if (strncasecmp(cursor, "mcc", 3) || (cursor[3] && cursor[3] != '\\' && cursor[3] != '/'))
		return;
	if (posix_find_entry_case_insensitive(platform_data_root(), "mcc", on_disk, sizeof(on_disk)) ||
		!halo2_files_mcc_install(found, sizeof(found)) || strlen(found) >= size)
	{
		return;
	}
	snprintf(resolved, size, "%s", found);
	*rest = cursor + 3;
}
#endif

/* the games in folders of their own, assets_<game> (one folder per game:
its maps in assets_<game>/maps), by the pack id their maps are read as
(maps_<pack>, still read where assets_<game>/maps is not). Halo's and
Stubbs' move here with their own change */
static const struct
{
	const char *pack;
	const char *game;
} platform_game_assets[] =
{
	/* the Shadowrun prototype (port/common/modes/shadowrun/game/shadowrun_mode.c): one
	folder per build of it, all read as its pack's: its 2004 build
	(02.03.22.0274, the multiplayer arenas), its 2005 build (01.12.07.0132,
	The Artifact) and Halo Classic Hub's RNA Yard R6 of the 2005 build (its
	own carousel.map and ui.map). A file is taken from the first of them
	that has it, in this order unless HALO_SHADOWRUN_BUILD (2005 or r6)
	puts that build's first (its ui.map then the menus') */
	{ "s", "shadowrun" },
	{ "s", "shadowrun_2005" },
	{ "s", "shadowrun_r6" },
};

#define PLATFORM_GAME_ASSETS_COUNT ((int)(sizeof(platform_game_assets) / sizeof(platform_game_assets[0])))

/* a file of one game's folder read under a name of its own, where another
of its pack's folders has a file of the same name first: RNA Yard R6's
carousel.map, which the 2004 build's carousel.map would hide, played as
carousel_r6. Only the name in the game changes: the file on disk keeps its
own (and its hash, launcher.c's) */
static const struct
{
	const char *pack;
	const char *alias;
	const char *game;
	const char *file;
	const char *title;
} platform_game_assets_aliases[] =
{
	{ "s", "carousel_r6", "shadowrun_r6", "carousel", "RNA Yard R6" },
	/* (the 2004 build's menus, whose logo the newer menus show:
	shadowrun_content.c; no map of the lists, no title) */
	{ "s", "ui_2004", "shadowrun", "ui", NULL },
};

#define PLATFORM_GAME_ASSETS_ALIAS_COUNT \
	((int)(sizeof(platform_game_assets_aliases) / sizeof(platform_game_assets_aliases[0])))

const char *platform_game_assets_alias(int index, const char **pack, const char **title)
{
	if (index < 0 || index >= PLATFORM_GAME_ASSETS_ALIAS_COUNT)
		return NULL;
	if (pack)
		*pack = platform_game_assets_aliases[index].pack;
	if (title)
		*title = platform_game_assets_aliases[index].title;
	return platform_game_assets_aliases[index].alias;
}

/* the file an alias of a pack's is read from (its name without .map), NULL
for a name that is no alias */
const char *platform_game_assets_alias_file(const char *pack, const char *alias)
{
	int index;

	for (index = 0; index < PLATFORM_GAME_ASSETS_ALIAS_COUNT; index++)
	{
		if (pack && alias && !strcasecmp(pack, platform_game_assets_aliases[index].pack) &&
			!strcasecmp(alias, platform_game_assets_aliases[index].alias))
		{
			return platform_game_assets_aliases[index].file;
		}
	}
	return NULL;
}

/* the folder whose menus (ui.map) the Shadowrun mode plays, by its setting
shadowrun.menus (2004, 2005 or r6: the newest, R6's, by default), NULL
where HALO_SHADOWRUN_BUILD puts one build's folder first for every file */
static const char *game_assets_menus_game(void)
{
	const char *build = getenv("HALO_SHADOWRUN_BUILD");
	const char *menus;

	if (build && build[0])
		return NULL;
	menus = config_string("shadowrun.menus");
	if (menus && !strcasecmp(menus, "2004"))
		return "shadowrun";
	if (menus && !strcasecmp(menus, "2005"))
		return "shadowrun_2005";
	return "shadowrun_r6";
}

const char *platform_game_assets_game(int index, const char **pack)
{
	if (index < 0 || index >= PLATFORM_GAME_ASSETS_COUNT)
		return NULL;
	if (pack)
		*pack = platform_game_assets[index].pack;
	return platform_game_assets[index].game;
}

/* the order a pack's folders are tried in: the table's, with the game
HALO_SHADOWRUN_BUILD names (assets_shadowrun_<it>) first */
static int game_assets_order(int position)
{
	static int order[PLATFORM_GAME_ASSETS_COUNT];
	static int ready = 0;

	if (!ready)
	{
		const char *build = getenv("HALO_SHADOWRUN_BUILD");
		char wanted[64];
		int index, count = 0;

		snprintf(wanted, sizeof(wanted), "shadowrun_%s", build ? build : "");
		for (index = 0; index < PLATFORM_GAME_ASSETS_COUNT; index++)
		{
			if (build && build[0] && !strcasecmp(platform_game_assets[index].game, wanted))
				order[count++] = index;
		}
		for (index = 0; index < PLATFORM_GAME_ASSETS_COUNT; index++)
		{
			if (!(build && build[0] && !strcasecmp(platform_game_assets[index].game, wanted)))
				order[count++] = index;
		}
		if (build && build[0])
			platform_log("Shadowrun: HALO_SHADOWRUN_BUILD %s: assets_%s first", build, wanted);
		ready = 1;
	}
	return order[position];
}

/* the data root's assets_<game>/maps folder for a pack id, its host path
in folder: FALSE where the pack is no such game's or no folder of it is
there. Of a pack with several, the first (game_assets_order) whose folder
has file (its first part: a name in the folder) when one is given, else
the first there; its game in game */
static int game_assets_maps_folder(const char *pack, unsigned long pack_length, const char *file,
	char *folder, unsigned long size, const char **found_game, char *alias_file)
{
	const char *game;
	char name[64], on_disk[256], assets[1100], candidate[1400], file_name[256];
	int position, index, found = 0;
	unsigned long length;

	file_name[0] = 0;
	if (file)
	{
		while (*file == '\\' || *file == '/')
			file++;
		for (length = 0; file[length] && file[length] != '\\' && file[length] != '/' && length < sizeof(file_name) - 1;
			length++)
		{
			file_name[length] = file[length];
		}
		file_name[length] = 0;
	}
	/* (a name of its own of one folder's file: platform_game_assets_aliases) */
	for (index = 0; file_name[0] && index < PLATFORM_GAME_ASSETS_ALIAS_COUNT; index++)
	{
		char alias[80];

		snprintf(alias, sizeof(alias), "%s.map", platform_game_assets_aliases[index].alias);
		if (strlen(platform_game_assets_aliases[index].pack) != pack_length ||
			strncasecmp(platform_game_assets_aliases[index].pack, pack, pack_length) || strcasecmp(file_name, alias))
		{
			continue;
		}
		snprintf(name, sizeof(name), "assets_%s", platform_game_assets_aliases[index].game);
		if (!posix_find_entry_case_insensitive(platform_data_root(), name, on_disk, sizeof(on_disk)))
			return 0;
		snprintf(assets, sizeof(assets), "%s/%s", platform_data_root(), on_disk);
		if (!posix_find_entry_case_insensitive(assets, "maps", on_disk, sizeof(on_disk)))
			return 0;
		if (found_game)
			*found_game = platform_game_assets_aliases[index].game;
		if (alias_file)
			snprintf(alias_file, 64, "%s.map", platform_game_assets_aliases[index].file);
		return snprintf(folder, size, "%s/%s", assets, on_disk) < (int)size;
	}
	/* (the Shadowrun mode's menus from the build its setting names, where
	that folder has them) */
	if (file_name[0] && !strcasecmp(file_name, "ui.map") && pack_length == 1 && !strncasecmp(pack, "s", 1) &&
		(game = game_assets_menus_game()) != NULL)
	{
		snprintf(name, sizeof(name), "assets_%s", game);
		if (posix_find_entry_case_insensitive(platform_data_root(), name, on_disk, sizeof(on_disk)))
		{
			snprintf(assets, sizeof(assets), "%s/%s", platform_data_root(), on_disk);
			if (posix_find_entry_case_insensitive(assets, "maps", on_disk, sizeof(on_disk)))
			{
				snprintf(candidate, sizeof(candidate), "%s/%s", assets, on_disk);
				if (posix_find_entry_case_insensitive(candidate, file_name, on_disk, sizeof(on_disk)))
				{
					if (found_game)
						*found_game = game;
					return snprintf(folder, size, "%s", candidate) < (int)size;
				}
			}
		}
	}
	for (position = 0; position < PLATFORM_GAME_ASSETS_COUNT; position++)
	{
		index = game_assets_order(position);
		game = platform_game_assets[index].game;
		if (strlen(platform_game_assets[index].pack) != pack_length ||
			strncasecmp(platform_game_assets[index].pack, pack, pack_length))
		{
			continue;
		}
		snprintf(name, sizeof(name), "assets_%s", game);
		if (!posix_find_entry_case_insensitive(platform_data_root(), name, on_disk, sizeof(on_disk)))
			continue;
		snprintf(assets, sizeof(assets), "%s/%s", platform_data_root(), on_disk);
		if (!posix_find_entry_case_insensitive(assets, "maps", on_disk, sizeof(on_disk)))
			continue;
		snprintf(candidate, sizeof(candidate), "%s/%s", assets, on_disk);
		if (file_name[0] && !posix_find_entry_case_insensitive(candidate, file_name, on_disk, sizeof(on_disk)))
		{
			/* (the first there, should no folder have the file) */
			if (!found)
			{
				found = snprintf(folder, size, "%s", candidate) < (int)size;
				if (found && found_game)
					*found_game = game;
			}
			continue;
		}
		if (found_game)
			*found_game = game;
		return snprintf(folder, size, "%s", candidate) < (int)size;
	}
	return found;
}

int platform_game_assets_present(const char *pack, char *game, unsigned long game_size)
{
	char folder[1200];
	const char *found_game = NULL;

	if (!pack || !game_assets_maps_folder(pack, (unsigned long)strlen(pack), NULL, folder, sizeof(folder), &found_game,
		NULL))
		return 0;
	snprintf(game, game_size, "%s", found_game ? found_game : "");
	return 1;
}

/* whether Stubbs the Zombie's maps folder (assets_stubbs/maps, else
maps_stubbs) holds its PC release's maps rather than the Xbox's. Both are
cache version 5, but the PC's are stored whole (the header's length is the
file's own; the Xbox's are compressed) and have no build string (the
Xbox's is "400"). The game reads only the Xbox's (stubbs_mode.c): the
PC's ui.map failed to decompress, and the game sat on a black screen with
nothing said (#4084) */
#define STUBBS_PACK "stubbs" /* (stubbs_mode.h's STUBBS_MODE_PACK_ID) */
int platform_stubbs_pc_maps(void)
{
	char folder[1200], on_disk[256], path[1500];
	unsigned char header[CONTENT_MAP_BUILD_OFFSET + 1];
	unsigned long version, length;
	long size = -1;
	FILE *file;

	if (!game_assets_maps_folder(STUBBS_PACK, (unsigned long)strlen(STUBBS_PACK), "ui.map", folder, sizeof(folder),
			NULL, NULL) ||
		!posix_find_entry_case_insensitive(folder, "ui.map", on_disk, sizeof(on_disk)))
	{
		if (!posix_find_entry_case_insensitive(platform_data_root(), "maps_" STUBBS_PACK, on_disk, sizeof(on_disk)))
			return 0;
		snprintf(folder, sizeof(folder), "%s/%s", platform_data_root(), on_disk);
		if (!posix_find_entry_case_insensitive(folder, "ui.map", on_disk, sizeof(on_disk)))
			return 0;
	}
	snprintf(path, sizeof(path), "%s/%s", folder, on_disk);
	file = fopen(path, "rb");
	if (!file)
		return 0;
	if (fread(header, 1, sizeof(header), file) != sizeof(header) || fseek(file, 0, SEEK_END) != 0 ||
		(size = ftell(file)) <= 0)
	{
		fclose(file);
		return 0;
	}
	fclose(file);
	version = (unsigned long)header[CONTENT_MAP_VERSION_OFFSET] |
		((unsigned long)header[CONTENT_MAP_VERSION_OFFSET + 1] << 8) |
		((unsigned long)header[CONTENT_MAP_VERSION_OFFSET + 2] << 16) |
		((unsigned long)header[CONTENT_MAP_VERSION_OFFSET + 3] << 24);
	length = (unsigned long)header[CONTENT_MAP_FILE_LENGTH_OFFSET] |
		((unsigned long)header[CONTENT_MAP_FILE_LENGTH_OFFSET + 1] << 8) |
		((unsigned long)header[CONTENT_MAP_FILE_LENGTH_OFFSET + 2] << 16) |
		((unsigned long)header[CONTENT_MAP_FILE_LENGTH_OFFSET + 3] << 24);
	if (version != CONTENT_MAP_VERSION_XBOX || length != (unsigned long)size || header[CONTENT_MAP_BUILD_OFFSET])
		return 0;
	platform_log("Stubbs: %s holds Stubbs the Zombie's PC maps (ui.map stored whole, %lu bytes, no build); "
		"Stubbs plays from its Xbox maps", folder, length);
	return 1;
}

/* the rest of the path of a file read by a name of its own (below), the
calling thread's: in the block the port keeps for each thread on a console
whose executables have no thread-local storage (the Wii U's) */
typedef char game_assets_alias_rest_t[80];
#ifdef HALO_CONSOLE_NO_THREAD_LOCAL
PLATFORM_THREAD_LOCAL_SLOT(game_assets_alias_rest_t, game_assets_alias_rest)
#define game_assets_alias_rest (*game_assets_alias_rest_slot())
#else
static __thread game_assets_alias_rest_t game_assets_alias_rest;
#endif

/* d:\maps_<pack>\... of a game in assets_<game>: its assets_<game>/maps,
where the data root has it. The rest of the path after the folder in rest */
static void translate_game_assets(const char *cursor, char *resolved, unsigned long size, const char **rest)
{
	unsigned long length;

	while (*cursor == '\\' || *cursor == '/')
		cursor++;
	if (strncasecmp(cursor, "maps_", 5))
		return;
	for (length = 5; cursor[length] && cursor[length] != '\\' && cursor[length] != '/'; length++)
		;
	{
		/* (a file read by a name of its own: the rest is its own name) */
		char alias_file[64];

		alias_file[0] = 0;
		if (game_assets_maps_folder(cursor + 5, length - 5, cursor + length, resolved, size, NULL, alias_file))
		{
			*rest = cursor + length;
			if (alias_file[0])
			{
				snprintf(game_assets_alias_rest, sizeof(game_assets_alias_rest), "/%s", alias_file);
				*rest = game_assets_alias_rest;
			}
		}
	}
}

/* the save root's folder of the drives (platform_save_drive_folder) */
static char save_drive_folder[32];

void platform_save_drive_folder(const char *folder)
{
	snprintf(save_drive_folder, sizeof(save_drive_folder), "%s", folder ? folder : "");
}

/* a file by the host's own path (one under a folder platform_folder names),
opened as it is: the game's units' fopen takes Xbox paths, which a host
path is not (console.c's history) */
FILE *platform_host_fopen(const char *path, const char *mode)
{
	return fopen(path, mode);
}

int platform_file_exists(const char *xbox_path)
{
	struct posix_file_information information;
	char path[1024];

	platform_translate_path(xbox_path, path, sizeof(path));
	return posix_stat(path, &information) == 0 && !(information.flags & _posix_file_is_directory);
}

/* each part of an Xbox path after a folder (resolved, size bytes) added to
it, in the case each part has on disk */
static void append_components(char *resolved, unsigned long size, const char *cursor)
{
	unsigned long length;

	while (*cursor)
	{
		char component[256];
		char on_disk[256];
		unsigned long component_length = 0;

		while (*cursor == '\\' || *cursor == '/')
			cursor++;
		while (*cursor && *cursor != '\\' && *cursor != '/' && component_length + 1 < sizeof(component))
			component[component_length++] = *cursor++;
		component[component_length] = '\0';
		/* . and .. (and Windows' spellings of them, with trailing dots and
		spaces) are skipped: FATX names are never only dots, and .. would
		leave the root */
		if (!component_length || strspn(component, ". ") == component_length)
			continue;

		if (posix_find_entry_case_insensitive(resolved, component, on_disk, sizeof(on_disk)))
		{
			/* prefer an exact match when several spellings exist */
			char exact[1100];
			struct posix_file_information information;

			snprintf(exact, sizeof(exact), "%s/%s", resolved, component);
			if (posix_stat(exact, &information) == 0)
				snprintf(on_disk, sizeof(on_disk), "%s", component);
		}
		else
		{
			snprintf(on_disk, sizeof(on_disk), "%s", component);
		}
		length = strlen(resolved);
		snprintf(resolved + length, size - length, "/%s", on_disk);
	}
}

/* ---------- each game's folder (game_assets.h) */

#ifndef HALO_CONSOLE_MAP_FOLDERS
/* an entry of directory by its name, in the case it has on disk (or as
named, when there is none), into path; whether it is there */
static BOOL child_path(const char *directory, const char *name, char *path, unsigned long size)
{
	char on_disk[256];
	BOOL found = posix_find_entry_case_insensitive(directory, name, on_disk, sizeof(on_disk)) != 0;

	snprintf(path, size, "%s/%s", directory, found ? on_disk : name);
	return found;
}

/* the two places of the root's folder of an old name (length characters of
name: maps_ce): its new one (root/assets_halo/ce) into new_path, its old
one (root/maps_ce) into old_path, each in the case it has on disk. FALSE for
a name that is no one's */
static BOOL assets_places(const char *root, const char *name, size_t length, char *new_path, char *old_path,
	unsigned long size)
{
	char game[GAME_ASSETS_NAME_LENGTH + 1], folder[GAME_ASSETS_NAME_LENGTH + 1], old[GAME_ASSETS_NAME_LENGTH + 1];
	char game_path[1024];

	if (length > GAME_ASSETS_NAME_LENGTH || !game_assets_place(name, length, game, folder))
		return FALSE;
	memcpy(old, name, length);
	old[length] = '\0';
	child_path(root, game, game_path, sizeof(game_path));
	child_path(game_path, folder, new_path, size);
	child_path(root, old, old_path, size);
	return TRUE;
}

/* an Xbox path under the data root (root, cursor just after d:) whose first
part is a folder's old name: its host path, in the folder's new place when
the file is there or the old place doesn't have it, else in the old place
(a copy by hand, a move that was left: still read). FALSE for any other
path */
static BOOL assets_translate(const char *root, const char *cursor, char *host_path, unsigned long host_path_size)
{
	char new_path[1024], old_path[1024];
	size_t length;
	BOOL new_there, old_there;
	struct posix_file_information information;

	while (*cursor == '\\' || *cursor == '/')
		cursor++;
	length = strcspn(cursor, "\\/");
	if (!length || !assets_places(root, cursor, length, new_path, old_path, sizeof(new_path)))
		return FALSE;
	/* (the folder's own: the new place unless only the old one is there) */
	new_there = posix_stat(new_path, &information) == 0;
	old_there = !new_there && posix_stat(old_path, &information) == 0;
	append_components(new_path, sizeof(new_path), cursor + length);
	append_components(old_path, sizeof(old_path), cursor + length);
	if (posix_stat(new_path, &information) == 0)
		old_there = FALSE;
	else if (posix_stat(old_path, &information) == 0)
		old_there = TRUE;
	if (old_there)
	{
		snprintf(host_path, host_path_size, "%s", old_path);
		return TRUE;
	}
	/* (where neither place is: the new one, but nothing made for it. A
	lookup never makes a folder; CreateDirectoryA makes the game's folder
	when it is asked for a folder in it) */
	snprintf(host_path, host_path_size, "%s", new_path);
	return TRUE;
}

/* the game's folder (root/assets_halo) of a host path in it (path: root's
folder of an old name in its new place, or anything in that), made when it
isn't there, for a folder asked for in it (CreateDirectoryA, a move of the
older map folders). TRUE when it was made here */
static BOOL assets_make_game_folder(const char *root, const char *path)
{
	int index;
	size_t root_length = strlen(root);

	if (strncmp(path, root, root_length) || path[root_length] != '/')
		return FALSE;
	for (index = 0; index < GAME_ASSETS_GAME_COUNT; index++)
	{
		const char *game = game_assets_games[index];
		size_t length = strlen(game);
		char game_path[1100];

		if (strncasecmp(path + root_length + 1, game, length) || path[root_length + 1 + length] != '/')
			continue;
		if (child_path(root, game, game_path, sizeof(game_path)) || !directory_exists(root))
			return FALSE;
		return posix_make_directory(game_path) == 0;
	}
	return FALSE;
}
#endif

#if !defined(HALO_CONSOLE_MAP_FOLDERS) && !defined(HALO_SERVER)
/* (the move's record, in the data root's data folder: once it is there, the
move is done) */
#define ASSETS_MOVED_FILE "assets_moved.txt"

/* the move's line in the log, and in its record (moves, size bytes) */
static void assets_moved_line(char *moves, size_t size, const char *format, ...)
	__attribute__((format(printf, 3, 4)));
static void assets_moved_line(char *moves, size_t size, const char *format, ...)
{
	char line[1400];
	size_t length = strlen(moves);
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(line, sizeof(line), format, arguments);
	va_end(arguments);
	platform_log("map folders: %s", line);
	if (length + strlen(line) + 2 < size)
		snprintf(moves + length, size - length, "%s\n", line);
}

/* whether a folder is a link (or, on Windows, a junction) */
static BOOL is_link(const char *path)
{
	return posix_is_link(path) != 0;
}

/* the old folder from (its name in the root: shown) put into its new place
to, a folder there already: each of its entries moved in, when none of them
is there by its name (in any case), and from then taken away, being empty;
else nothing moved. TRUE when it was */
static BOOL assets_merge(const char *from, const char *to, const char *shown, const char *to_shown, char *moves,
	size_t size)
{
	char name[256], on_disk[256], first[256] = "";
	long entries = 0, clashes = 0, moved = 0;
	void *directory;

	/* (into a link: its folder may be on another drive, or another game's) */
	if (is_link(to))
	{
		assets_moved_line(moves, size, "left %s where it is: %s is a link", shown, to_shown);
		return FALSE;
	}
	directory = posix_directory_open(from);
	if (!directory)
		return FALSE;
	while (posix_directory_next(directory, name, sizeof(name)))
	{
		entries++;
		if (posix_find_entry_case_insensitive(to, name, on_disk, sizeof(on_disk)))
		{
			if (!clashes++)
				snprintf(first, sizeof(first), "%s", name);
		}
	}
	posix_directory_close(directory);
	if (clashes)
	{
		assets_moved_line(moves, size, "left %s where it is: %s has %s%s too (still read from %s)", shown,
			to_shown, first, clashes > 1 ? " and more of its files" : "", shown);
		return FALSE;
	}
	directory = posix_directory_open(from);
	if (!directory)
		return FALSE;
	/* (one entry moved at a time: the next read again from the start) */
	while (posix_directory_next(directory, name, sizeof(name)))
	{
		char entry[1400], destination[1400];

		snprintf(entry, sizeof(entry), "%s/%s", from, name);
		snprintf(destination, sizeof(destination), "%s/%s", to, name);
		if (posix_rename_directory(entry, destination) != 0)
		{
			assets_moved_line(moves, size, "could not move %s/%s into %s; the rest of %s stays where it is, and "
				"still plays", shown, name, to_shown, shown);
			posix_directory_close(directory);
			return moved > 0;
		}
		moved++;
		posix_directory_close(directory);
		directory = posix_directory_open(from);
		if (!directory)
			break;
	}
	if (directory)
		posix_directory_close(directory);
	/* (empty now: rmdir takes nothing else) */
	rmdir(from);
	assets_moved_line(moves, size, "moved %s into %s (%ld of %ld)", shown, to_shown, moved, entries);
	return TRUE;
}

/* the first thing in root that says OpenCE uses it too (custom_maps,
game_assets.h), its name on disk into marker (size bytes); FALSE for none */
static BOOL assets_opence_marker(const char *root, char *marker, unsigned long size)
{
	int index;

	for (index = 0; index < GAME_ASSETS_OPENCE_MARKER_COUNT; index++)
	{
		if (posix_find_entry_case_insensitive(root, game_assets_opence_markers[index], marker, size))
			return TRUE;
	}
	return FALSE;
}

/* the first thing in root that says it is a Halo PC or Custom Edition
install (haloce.exe, Strings.dll, controls: game_assets.h), as above */
static BOOL assets_halo_pc_marker(const char *root, char *marker, unsigned long size)
{
	int index;

	for (index = 0; index < GAME_ASSETS_HALO_PC_MARKER_COUNT; index++)
	{
		if (posix_find_entry_case_insensitive(root, game_assets_halo_pc_markers[index], marker, size))
			return TRUE;
	}
	return FALSE;
}

/* whether root is the platform's own Chupathingy folder (macOS'
Application Support/ChupathingyCE, a packaged Linux install's
~/.local/share/chupathingyce: platform_app_folder) */
static BOOL assets_own_folder(const char *root)
{
#if !defined(_WIN32) && !defined(HALO_ANDROID)
	char app_folder[MAX_PATH], real_root[PATH_MAX], real_app[PATH_MAX];

	return platform_app_folder(app_folder, sizeof(app_folder)) && realpath(root, real_root) &&
		realpath(app_folder, real_app) && !strcmp(real_root, real_app);
#else
	(void)root;
	return FALSE;
#endif
}

/* whether the Xbox maps' ui.map is in root's maps folder (either place):
an Xbox cache by its header, not Halo PC's or MCC's */
static BOOL assets_xbox_ui_map(const char *root)
{
	char maps[1100], on_disk[256], ui[1400];

	if (!platform_assets_folder(root, "maps", maps, sizeof(maps)) ||
		!posix_find_entry_case_insensitive(maps, "ui.map", on_disk, sizeof(on_disk)))
	{
		return FALSE;
	}
	snprintf(ui, sizeof(ui), "%s/%s", maps, on_disk);
	return map_file_family(ui, NULL) == CONTENT_MAP_FAMILY_XBOX;
}

/* whether links can be made in root, and followed: one made, read through
and taken away again. (Read through, not only looked at: on Windows a link
can be made where it can't be followed, on a network share with remote
links turned off, and a stat of it reads the link itself) */
static BOOL assets_links_work(const char *root)
{
	char check[1100], name[256];
	struct posix_file_information information;
	void *directory;
	BOOL works;

	snprintf(check, sizeof(check), "%s/.assets_link_check", root);
	if (is_link(check))
		posix_remove_link(check);
	if (posix_make_directory_link(".", check) != 0)
		return FALSE;
	works = is_link(check) && posix_stat(check, &information) == 0 &&
		(information.flags & _posix_file_is_directory);
	/* (the link leads to root itself, so its own name is in what it lists) */
	if (works)
	{
		works = FALSE;
		directory = posix_directory_open(check);
		while (directory && !works && posix_directory_next(directory, name, sizeof(name)))
			works = !strcmp(name, ".assets_link_check");
		if (directory)
			posix_directory_close(directory);
	}
	posix_remove_link(check);
	return works;
}

/* the link at a folder's old name, made under another name first (staged)
before anything moves, so a move never ends with no link at the old name:
root/.<name>.assets_link */
static void assets_staged_link_path(const char *root, const char *name, char *path, size_t size)
{
	snprintf(path, size, "%s/.%s.assets_link", root, name);
}

/* a folder of the old names missing from the data root while its new place
is there (a start stopped between a folder's move and its link): the link
made, so older builds find it again */
static void assets_links_missing(const char *root, BOOL opence, char *moves, size_t size)
{
	int game;

	for (game = 0; game < GAME_ASSETS_GAME_COUNT; game++)
	{
		char game_path[1100], name[256], old[GAME_ASSETS_NAME_LENGTH + 1], from[1100], to[1100], relative[256],
			staged[1200];
		struct posix_file_information information;
		void *directory;

		if (!child_path(root, game_assets_games[game], game_path, sizeof(game_path)) || is_link(game_path) ||
			!(directory = posix_directory_open(game_path)))
		{
			continue;
		}
		while (posix_directory_next(directory, name, sizeof(name)))
		{
			if (name[0] == '.' || !game_assets_old_name(game_assets_games[game], name, old) ||
				(opence && game_assets_opence_reads(old, strlen(old))))
			{
				continue;
			}
			snprintf(to, sizeof(to), "%s/%s", game_path, name);
			/* (any case: maps or Maps is there already) */
			if (child_path(root, old, from, sizeof(from)) || is_link(from) || posix_stat(to, &information) != 0 ||
				!(information.flags & _posix_file_is_directory))
			{
				continue;
			}
			snprintf(relative, sizeof(relative), "%s/%s", game_assets_games[game], name);
			assets_staged_link_path(root, old, staged, sizeof(staged));
			if (is_link(staged))
				posix_remove_link(staged);
			if (posix_make_directory_link(relative, from) == 0)
				assets_moved_line(moves, size, "%s is a link to %s now (it was missing)", old, relative);
			else
				assets_moved_line(moves, size, "no link could be made at %s for %s: older builds won't find it "
					"there", old, relative);
		}
		posix_directory_close(directory);
	}
}

/* the move's record (record, its lines moves) written: once it is there,
the move is done */
static void assets_moved_record(const char *data, const char *record, const char *moves)
{
	struct posix_file_information information;
	FILE *file;

	if (posix_stat(data, &information) != 0)
		posix_make_directory(data);
	file = fopen(record, "wb");
	if (!file)
	{
		platform_log("map folders: could not write %s; the move is tried again at the next start", record);
		return;
	}
	fputs("Chupathingy 0.9.3 puts each game's files in its own folder: assets_halo, assets_stubbs.\n"
		"Each folder moved left a link at its old name (maps, maps_ce, ...), so older builds, OpenCE and\n"
		"older servers sharing this folder still find it; a later release takes those links away.\n"
		"A folder that was left still plays where it is.\n\n", file);
	fputs(moves[0] ? moves : "Nothing to move.\n", file);
	fclose(file);
}

/* the data root's folders of the old names (maps, maps_ce, maps_<pack>,
maps_stubbs, bink) moved into each game's folder (game_assets.h), once, each
leaving a link at its old name for the builds that read it there (0.9.2c,
OpenCE, older servers: TRANSITION, those links go again in a later release,
about 0.9.4). Only in a data folder Chupathingy has clearly used before (its
logs folder there before this start, logs_before, or the platform's own
Chupathingy folder) whose maps/ui.map is the Xbox's, and never in a Halo PC
or Custom Edition install. Each folder is renamed whole (a link moved as a
link, a relative one with its target fixed; one that leads nowhere left
where it is), never copied; into a folder there already only when none of
its files is there too. Where links can't be made, nothing moves and every
folder is read where it is. A data root OpenCE uses too keeps the folders
OpenCE reads (maps, bink) where they are. What moved and what was left is
logged and kept in data/assets_moved.txt, whose being there says it is done
(it is safe to run again: what was left is still read where it is) */
static void assets_move(const char *root, BOOL logs_before)
{
	char data[1100], record[1200], names[64][GAME_ASSETS_NAME_LENGTH + 1], moves[4096] = "", opence[256] = "",
		marker[256];
	int count = 0, index;
	void *directory;
	struct posix_file_information information;
	BOOL links;

	child_path(root, port_folder_name(_port_folder_data), data, sizeof(data));
	snprintf(record, sizeof(record), "%s/%s", data, ASSETS_MOVED_FILE);
	if (posix_stat(record, &information) == 0)
		return;
	/* (a source checkout's assets folder, a developer's maps that tools and
	other checkouts link to: read where they are, never moved) */
	{
		char git[1200];
		size_t length = strlen(root);

		snprintf(git, sizeof(git), "%s/../.git", root);
		if (length >= 6 && !strcmp(root + length - 6, "assets") && (length == 6 || root[length - 7] == '/') &&
			posix_stat(git, &information) == 0)
		{
			platform_log("map folders: %s is a source checkout's assets folder; its folders stay where they are",
				root);
			return;
		}
	}
	/* (only a data root: one with the Xbox's maps, in either place) */
	if (!has_maps(root))
		return;
	/* (a Halo PC or Custom Edition install, Chupathingy run from it or
	pointed at it: its maps are Halo PC's own, never ours to move) */
	if (assets_halo_pc_marker(root, marker, sizeof(marker)))
	{
		platform_log("map folders: %s is a Halo PC or Custom Edition install (it has %s); its folders stay where "
			"they are", root, marker);
		return;
	}
	/* (a folder Chupathingy hasn't clearly used before: OpenCE's with none
	of its markers yet, someone else's. Kept as it is for good, since this
	start's own logs folder would say otherwise next time) */
	if (!logs_before && !assets_own_folder(root))
	{
		assets_moved_line(moves, sizeof(moves), "nothing moved: Chupathingy has not used %s before (no %s folder), "
			"so every folder stays where it is and plays there", root, GAME_ASSETS_CHUPATHINGY_MARKER);
		assets_moved_record(data, record, moves);
		return;
	}
	/* (Xbox maps only: a maps folder of another game's maps is left, and
	looked at again at the next start) */
	if (!assets_xbox_ui_map(root))
	{
		platform_log("map folders: %s has no Xbox ui.map; its folders stay where they are", root);
		return;
	}
	/* (OpenCE's too: its maps and the movies stay where it reads them, and
	nothing of its own is touched; ours move) */
	if (assets_opence_marker(root, opence, sizeof(opence)))
	{
		assets_moved_line(moves, sizeof(moves), "OpenCE uses this folder too (it has %s): maps and bink stay where "
			"they are and still play; only Chupathingy's own folders move", opence);
	}
	directory = posix_directory_open(root);
	if (!directory)
		return;
	{
		char name[256], game[GAME_ASSETS_NAME_LENGTH + 1], folder[GAME_ASSETS_NAME_LENGTH + 1];

		while (count < 64 && posix_directory_next(directory, name, sizeof(name)))
		{
			if (strlen(name) <= GAME_ASSETS_NAME_LENGTH && game_assets_place(name, strlen(name), game, folder) &&
				!(opence[0] && game_assets_opence_reads(name, strlen(name))))
			{
				snprintf(names[count++], sizeof(names[0]), "%s", name);
			}
		}
	}
	posix_directory_close(directory);
	/* (each move leaves a link at the old name: where none can be made,
	nothing moves) */
	links = assets_links_work(root);
	if (count && !links)
	{
		assets_moved_line(moves, sizeof(moves), "nothing moved: links can't be made in %s, so every folder stays "
			"where it is and plays there", root);
		count = 0;
	}
	for (index = 0; index < count; index++)
	{
		char from[1100], to[1100], game_path[1100], game[GAME_ASSETS_NAME_LENGTH + 1],
			folder[GAME_ASSETS_NAME_LENGTH + 1], to_shown[GAME_ASSETS_NAME_LENGTH * 2 + 2], staged[1200];
		const char *name = names[index], *relative;
		BOOL link, made = FALSE, moved = FALSE;

		game_assets_place(name, strlen(name), game, folder);
		snprintf(from, sizeof(from), "%s/%s", root, name);
		snprintf(to_shown, sizeof(to_shown), "%s/%s", game, folder);
		link = is_link(from);
		/* (a link that leads nowhere: moved, it would never lead anywhere
		again; it stays, and is read there if its target comes back) */
		if (link && posix_stat(from, &information) != 0)
		{
			assets_moved_line(moves, sizeof(moves), "left %s (a link) where it is: it leads nowhere now", name);
			continue;
		}
		if (!link && (posix_stat(from, &information) != 0 || !(information.flags & _posix_file_is_directory)))
			continue;
		/* (the game's folder made only for a folder that moves into it) */
		if (!child_path(root, game, game_path, sizeof(game_path)))
		{
			if (posix_make_directory(game_path) != 0)
			{
				assets_moved_line(moves, sizeof(moves), "could not make %s; %s stays where it is, and still plays",
					game, name);
				continue;
			}
			made = TRUE;
		}
		if (is_link(game_path))
		{
			assets_moved_line(moves, sizeof(moves), "left %s where it is: %s is a link", name, game);
			continue;
		}
		/* (the link at the old name made first, under another name: where it
		can't be, nothing moves. Its target is the folder's place to come) */
		child_path(game_path, folder, to, sizeof(to));
		relative = to + strlen(root) + 1;
		assets_staged_link_path(root, name, staged, sizeof(staged));
		if (is_link(staged))
			posix_remove_link(staged);
		if (posix_make_directory_link(relative, staged) != 0)
		{
			assets_moved_line(moves, sizeof(moves), "left %s where it is: no link could be made at its name", name);
			if (made)
				rmdir(game_path);
			continue;
		}
		/* (nothing there by that name: the folder renamed, a link as itself) */
		if (!child_path(game_path, folder, to, sizeof(to)) && !is_link(to))
		{
			if (link)
				moved = posix_move_link(from, to, 1) != 0;
			else
				moved = posix_rename_directory(from, to) == 0;
			if (!moved)
			{
				assets_moved_line(moves, sizeof(moves), "could not move %s%s to %s; it stays where it is, and still "
					"plays", name, link ? " (a link)" : "", to_shown);
				posix_remove_link(staged);
				/* (the game's folder made for it taken away again, being empty) */
				if (made)
					rmdir(game_path);
				continue;
			}
		}
		else if (link)
		{
			assets_moved_line(moves, sizeof(moves), "left %s (a link) where it is: %s is there already (both are "
				"read)", name, to_shown);
			posix_remove_link(staged);
			continue;
		}
		else if (posix_stat(to, &information) != 0 || !(information.flags & _posix_file_is_directory))
		{
			assets_moved_line(moves, sizeof(moves), "left %s where it is: %s is not a folder", name, to_shown);
			posix_remove_link(staged);
			continue;
		}
		else
		{
			assets_merge(from, to, name, to_shown, moves, sizeof(moves));
			/* (a merge left part way stays a folder, read where it is) */
			if (posix_stat(from, &information) == 0 || is_link(from))
			{
				posix_remove_link(staged);
				continue;
			}
		}
		/* (the old name a link to the new place, for the builds that read
		it there; relative, so it moves with the data folder: the staged
		link renamed to it, else one made there) */
		if (posix_rename_directory(staged, from) != 0)
			posix_remove_link(staged);
		if (is_link(from) || posix_make_directory_link(relative, from) == 0)
		{
			if (moved)
				assets_moved_line(moves, sizeof(moves), "moved %s%s to %s (%s is a link to it now)", name,
					link ? " (a link)" : "", to_shown, name);
			else
				assets_moved_line(moves, sizeof(moves), "%s is a link to %s now", name, to_shown);
			continue;
		}
		/* (no link: the folder put back where it was, when it was moved
		whole) */
		if (moved && (link ? posix_move_link(to, from, -1) != 0 : posix_rename_directory(to, from) == 0))
		{
			assets_moved_line(moves, sizeof(moves), "left %s where it is: no link could be made at its name", name);
			if (made)
				rmdir(game_path);
			continue;
		}
		assets_moved_line(moves, sizeof(moves), "moved %s to %s, but no link could be made at %s: older builds "
			"won't find it there", name, to_shown, name);
	}
	/* (a link a stopped start didn't make) */
	if (links)
		assets_links_missing(root, opence[0] != 0, moves, sizeof(moves));
	/* (the record, which also says it is done) */
	assets_moved_record(data, record, moves);
	if (!moves[0])
		platform_log("map folders: nothing to move into assets_halo");
}
#endif

int platform_assets_folder(const char *root, const char *name, char *path, unsigned long size)
{
	struct posix_file_information information;
#ifndef HALO_CONSOLE_MAP_FOLDERS
	char old_path[1024];

	if (assets_places(root, name, strlen(name), path, old_path, size))
	{
		if (posix_stat(path, &information) == 0)
			return 1;
		if (posix_stat(old_path, &information) == 0)
		{
			snprintf(path, size, "%s", old_path);
			return 1;
		}
		return 0;
	}
#endif
	{
		char on_disk[256];

		if (!posix_find_entry_case_insensitive(root, name, on_disk, sizeof(on_disk)))
			snprintf(on_disk, sizeof(on_disk), "%s", name);
		snprintf(path, size, "%s/%s", root, on_disk);
	}
	return posix_stat(path, &information) == 0;
}

int platform_assets_folder_make(const char *root, const char *name, char *path, unsigned long size)
{
	if (platform_assets_folder(root, name, path, size))
		return 1;
#ifndef HALO_CONSOLE_MAP_FOLDERS
	{
		char game[GAME_ASSETS_NAME_LENGTH + 1], folder[GAME_ASSETS_NAME_LENGTH + 1], game_path[1024];

		if (game_assets_place(name, strlen(name), game, folder) && !child_path(root, game, game_path, sizeof(game_path)))
			posix_make_directory(game_path);
	}
#endif
	posix_make_directory(path);
	return directory_exists(path);
}

void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size)
{
	char resolved[1024];
#ifdef HALO_WINDOW_REBASE
	char renamed[1024];
	const char *cursor = window_save_path(xbox_path, renamed, sizeof(renamed));
#else
	const char *cursor = xbox_path;
#endif
	const char *log_name = log_file_name(xbox_path);
	const char *save_name = save_root_file_name(xbox_path);

	if (log_name)
	{
		snprintf(host_path, host_path_size, "%s/%s", platform_folder(_port_folder_logs), log_name);
		return;
	}
	if (save_name)
	{
		snprintf(host_path, host_path_size, "%s/%s", platform_save_root(), save_name);
		return;
	}
	snprintf(resolved, sizeof(resolved), "%s", platform_data_root());
	if (((cursor[0] >= 'a' && cursor[0] <= 'z') || (cursor[0] >= 'A' && cursor[0] <= 'Z')) && cursor[1] == ':')
	{
		char drive = (char)(cursor[0] | 0x20);

		if (drive != 'd')
		{
			struct posix_file_information information;

			if (save_drive_folder[0])
			{
				/* (a mode's own folder: platform_save_drive_folder) */
				snprintf(resolved, sizeof(resolved), "%s/%s", platform_save_root(), save_drive_folder);
				if (posix_stat(resolved, &information) != 0)
					posix_make_directory(resolved);
				snprintf(resolved, sizeof(resolved), "%s/%s/%c", platform_save_root(), save_drive_folder, drive);
			}
			else
				snprintf(resolved, sizeof(resolved), "%s/%c", platform_save_root(), drive);
			/* every Xbox drive always exists; create its directory on first use */
			if (posix_stat(resolved, &information) != 0)
				posix_make_directory(resolved);
		}
		cursor += 2;
		/* port: a game's own folder, assets_<game> (platform_game_assets) */
		if (drive == 'd')
			translate_game_assets(cursor, resolved, sizeof(resolved), &cursor);
		/* port: an MCC Workshop item's maps, in place (steam_workshop.c) */
		if (drive == 'd')
			translate_workshop(cursor, resolved, sizeof(resolved), &cursor);
#ifdef HALO_HALO2
		/* port: an MCC Workshop item's Halo 2 and Halo 3 maps, in place */
		if (drive == 'd')
			translate_halo2_workshop(cursor, resolved, sizeof(resolved), &cursor);
		/* port: Halo 2 mode's files in MCC's install, in place (halo2_files.c) */
		if (drive == 'd')
			translate_halo2(cursor, resolved, sizeof(resolved), &cursor);
		/* (and MCC's Halo CE maps for its kit) */
		if (drive == 'd')
			translate_mcc_install(cursor, resolved, sizeof(resolved), &cursor);
#endif
	}
	else
	{
		/* (a path without a drive, as the MCC package resources are named) */
		translate_workshop(cursor, resolved, sizeof(resolved), &cursor);
	}

#ifndef HALO_CONSOLE_MAP_FOLDERS
	/* port: a folder of the data root by its old name (maps, maps_ce,
	maps_<pack>), in its assets_<game> folder, else where it was
	(game_assets.h) */
	if (!strcmp(resolved, platform_data_root()) && assets_translate(resolved, cursor, host_path, host_path_size))
		return;
#endif
	append_components(resolved, sizeof(resolved), cursor);
	snprintf(host_path, host_path_size, "%s", resolved);
}

/* ---------- the maps folder's maps */

/* a map file's family by its header (content_map_header.h; a compressed
map's is none here, as the game can't read it from maps/); version its
version as the header has it, 0 if it is not a cache file */
static int map_file_family(const char *path, long *version)
{
	unsigned char header[8];
	FILE *file = fopen(path, "rb");
	struct content_map_info map;
	int family = CONTENT_MAP_FAMILY_UNKNOWN;

	if (version)
		*version = 0;
	if (!file)
		return family;
	if (fread(header, 1, sizeof(header), file) == sizeof(header) && content_map_probe(header, sizeof(header), &map))
	{
		if (version)
			*version = (long)map.version;
		if (!map.compressed)
			family = map.family;
	}
	fclose(file);
	return family;
}

static BOOL name_ends_with(const char *name, const char *ending)
{
	size_t length = strlen(name);
	size_t ending_length = strlen(ending);
	size_t index;

	if (length < ending_length)
		return FALSE;
	for (index = 0; index < ending_length; index++)
	{
		if (tolower((unsigned char)name[length - ending_length + index]) != tolower((unsigned char)ending[index]))
			return FALSE;
	}
	return TRUE;
}

/* the Halo PC maps in a folder (an Xbox path): how many, and the first
few's names after names' (the maps named <name>@ce.map, <name>@md.map or
<name>@pc.map, which are played from maps/ as Halo PC's, left out if asked) */
static long pc_maps_in(const char *xbox_folder, BOOL skip_suffixed, char *names, unsigned long names_size)
{
	char folder[1024];
	char name[256];
	long count = 0;
	void *directory;

	platform_translate_path(xbox_folder, folder, sizeof(folder));
	directory = posix_directory_open(folder);
	if (!directory)
		return 0;
	while (posix_directory_next(directory, name, sizeof(name)))
	{
		char path[1300];

		if (!name_ends_with(name, ".map") ||
			(skip_suffixed && (name_ends_with(name, "@ce.map") || name_ends_with(name, "@md.map") ||
				name_ends_with(name, "@pc.map"))))
		{
			continue;
		}
		snprintf(path, sizeof(path), "%s/%s", folder, name);
		if (!content_map_family_is_halo_pc(map_file_family(path, NULL)))
			continue;
		if (names && count < PLATFORM_MAPS_FOLDER_NAMED)
		{
			size_t length = strlen(names);

			snprintf(names + length, names_size - length, "%s%s", length ? ", " : "", name);
		}
		count++;
	}
	posix_directory_close(directory);
	return count;
}

void platform_maps_folder_check(struct platform_maps_folder *maps)
{
	const char *root = platform_data_root();
	char path[1024];

	memset(maps, 0, sizeof(*maps));
	/* the data root as the player finds it (whole: Windows' is the
	executable's folder's, or paths.data's) */
#ifndef _WIN32
	if (root[0] != '/' && getcwd(maps->root, sizeof(maps->root)))
	{
		size_t length = strlen(maps->root);

		if (strcmp(root, "."))
			snprintf(maps->root + length, sizeof(maps->root) - length, "/%s", root);
	}
	else
#endif
	{
		snprintf(maps->root, sizeof(maps->root), "%s", root);
	}
	/* (the Xbox maps' folder where it is: the data root's part of its path
	given whole) */
	platform_translate_path("d:\\maps", path, sizeof(path));
	snprintf(maps->maps_folder, sizeof(maps->maps_folder), "%s%s", maps->root,
		strncmp(path, root, strlen(root)) ? "/maps" : path + strlen(root));
	platform_translate_path("d:\\maps\\ui.map", path, sizeof(path));
	maps->ui_family = map_file_family(path, &maps->ui_version);
	maps->stray_pc_maps = pc_maps_in("d:\\maps", TRUE, maps->stray_names, sizeof(maps->stray_names));
	maps->pc_maps_beside = pc_maps_in("d:\\maps_ce", FALSE, NULL, 0) + pc_maps_in("d:\\maps_md", FALSE, NULL, 0) +
		pc_maps_in("d:\\maps_pc", FALSE, NULL, 0) + pc_maps_in("d:\\maps\\ce", FALSE, NULL, 0) +
		pc_maps_in("d:\\md_maps", FALSE, NULL, 0) + pc_maps_in("d:\\custom_maps", FALSE, NULL, 0);
	if (maps->ui_family == CONTENT_MAP_FAMILY_XBOX)
		maps->state = _maps_folder_xbox;
	else if (content_map_family_is_halo_pc(maps->ui_family))
		maps->state = _maps_folder_halo_pc;
	else
		maps->state = _maps_folder_no_ui;
}

/* ---------- the older map folders */

static const struct
{
	const char *from;
	const char *to;
	/* the folder from is in, which must be no link either (or NULL: the
	data root) */
	const char *parent;
} old_map_folders[] =
{
	{ "d:\\maps\\ce", "d:\\maps_ce", "d:\\maps" },
	{ "d:\\md_maps", "d:\\maps_md", NULL },
};

/* the two folders' paths, and whether the old one can be moved to the new */
static BOOL old_map_folder_movable(int index, char *from, char *to, unsigned long size)
{
	struct posix_file_information information;
	char parent[1024];

	platform_translate_path(old_map_folders[index].from, from, size);
	platform_translate_path(old_map_folders[index].to, to, size);
	if (posix_stat(from, &information) != 0 || !(information.flags & _posix_file_is_directory))
		return FALSE;
	if (posix_stat(to, &information) == 0 || posix_is_link(to))
		return FALSE;
	if (posix_is_link(from))
		return FALSE;
	if (old_map_folders[index].parent)
	{
		platform_translate_path(old_map_folders[index].parent, parent, sizeof(parent));
		if (posix_is_link(parent))
			return FALSE;
	}
	return TRUE;
}

int platform_old_map_folders(char *description, unsigned long size)
{
	int count = 0;
	int index;

	if (size)
		description[0] = 0;
	for (index = 0; index < (int)(sizeof(old_map_folders) / sizeof(old_map_folders[0])); index++)
	{
		char from[1024], to[1024];

		if (!old_map_folder_movable(index, from, to, sizeof(from)))
			continue;
		if (size)
		{
			size_t length = strlen(description);
			char maps[GAME_ASSETS_NAME_LENGTH * 2 + 2], to_shown[GAME_ASSETS_NAME_LENGTH * 2 + 2];

			/* (as the player sees them: assets_halo/maps/ce, assets_halo/ce) */
			snprintf(description + length, size - length, "%s%s%s to %s", length ? "\n" : "",
				index == 0 ? game_assets_shown("maps", maps, sizeof(maps)) : "md_maps", index == 0 ? "/ce" : "",
				game_assets_shown(index == 0 ? "maps_ce" : "maps_md", to_shown, sizeof(to_shown)));
		}
		count++;
	}
	return count;
}

int platform_old_map_folders_move(void)
{
	int moved = 0;
	int index;

	for (index = 0; index < (int)(sizeof(old_map_folders) / sizeof(old_map_folders[0])); index++)
	{
		char from[1024], to[1024];

		BOOL made;

		if (!old_map_folder_movable(index, from, to, sizeof(from)))
			continue;
#ifndef HALO_CONSOLE_MAP_FOLDERS
		/* (into its game's folder, made for it if need be: game_assets.h) */
		made = assets_make_game_folder(platform_data_root(), to);
#else
		made = FALSE;
#endif
		if (posix_rename_directory(from, to) == 0)
		{
			platform_log("map folders: moved %s to %s", from, to);
			moved++;
		}
		else
		{
			platform_log("map folders: could not move %s to %s; its maps stay there and still play", from, to);
			/* (the game's folder made for it taken away again, being empty) */
			if (made)
			{
				char game[1024];

				snprintf(game, sizeof(game), "%s", to);
				if (strrchr(game, '/'))
					*strrchr(game, '/') = '\0';
				rmdir(game);
			}
		}
	}
	return moved;
}

/* ---------- file handles */

struct platform_file
{
	int descriptor;
	char path[1024];
};

#ifdef HALO_CONSOLE_COPY_OVERLAP
static void copy_stream_forget(struct platform_file *file);
static void copy_stream_settle(struct platform_file *file);
#endif

static void file_destroy(struct platform_handle *handle)
{
	struct platform_file *file = handle->data;

#ifdef HALO_CONSOLE_COPY_OVERLAP
	copy_stream_forget(file);
#endif
	close(file->descriptor);
	free(file);
}

static struct platform_file *file_from_handle(HANDLE handle)
{
	struct platform_handle *record = platform_handle_get(handle, _platform_handle_file);

	return record ? record->data : NULL;
}

/* The game is about to write a new map over one of its map cache files
(source/cache/cache_files_windows.c). The Switch's host keeps those files in
memory (port/switch/host/host_memory_files.c): the file is emptied and given
its size back, so the old map's memory goes before the new map's is taken.
A file on a disk is written over as it is, and the other builds have no
such call. */
#ifdef HALO_SWITCH_CONSOLE
void platform_file_discard(HANDLE handle)
{
	struct platform_file *file = file_from_handle(handle);
	struct posix_file_information information;

	if (file && posix_fstat(file->descriptor, &information) == 0)
	{
		posix_truncate(file->descriptor, 0, 0);
		posix_truncate(file->descriptor, information.size_low, information.size_high);
	}
}
#endif

HANDLE WINAPI CreateFileA(LPCSTR file_name, DWORD desired_access, DWORD share_mode,
	LPSECURITY_ATTRIBUTES security_attributes, DWORD creation_disposition,
	DWORD flags_and_attributes, HANDLE template_file)
{
	struct platform_file *file;
	struct platform_handle *handle;
	struct posix_file_information information;
	char path[1024];
	int flags = 0;
	int existed;
	int descriptor;

	(void)share_mode;
	(void)security_attributes;
	(void)flags_and_attributes;
	(void)template_file;

	platform_translate_path(file_name, path, sizeof(path));
	existed = posix_stat(path, &information) == 0;

	if ((desired_access & GENERIC_READ) && (desired_access & GENERIC_WRITE))
		flags = O_RDWR;
	else if (desired_access & GENERIC_WRITE)
		flags = O_WRONLY;
	else
		flags = O_RDONLY;

	switch (creation_disposition)
	{
	case CREATE_NEW:
		flags |= O_CREAT | O_EXCL;
		break;
	case CREATE_ALWAYS:
		flags |= O_CREAT | O_TRUNC;
		break;
	case OPEN_EXISTING:
		break;
	case OPEN_ALWAYS:
		flags |= O_CREAT;
		break;
	case TRUNCATE_EXISTING:
		flags |= O_TRUNC;
		break;
	default:
		SetLastError(ERROR_INVALID_PARAMETER);
		return INVALID_HANDLE_VALUE;
	}
	if ((flags & O_TRUNC) && (flags & O_ACCMODE) == O_RDONLY)
		flags = (flags & ~O_ACCMODE) | O_RDWR;

	if (existed && (information.flags & _posix_file_is_directory))
	{
		SetLastError(ERROR_ACCESS_DENIED);
		return INVALID_HANDLE_VALUE;
	}

	descriptor = open(path, flags | O_CLOEXEC, 0644);
	if (descriptor < 0)
	{
		platform_set_last_error_from_errno(errno);
		if (errno == ENOENT && !existed && (flags & O_CREAT))
			SetLastError(ERROR_PATH_NOT_FOUND);
		return INVALID_HANDLE_VALUE;
	}

	file = calloc(1, sizeof(*file));
	handle = file ? platform_handle_new(_platform_handle_file, file, file_destroy) : NULL;
	if (!handle)
	{
		close(descriptor);
		free(file);
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return INVALID_HANDLE_VALUE;
	}
	file->descriptor = descriptor;
	snprintf(file->path, sizeof(file->path), "%s", path);

	/* Win32 reports whether an OPEN_ALWAYS/CREATE_ALWAYS target existed */
	SetLastError((existed && (creation_disposition == OPEN_ALWAYS || creation_disposition == CREATE_ALWAYS)) ?
		ERROR_ALREADY_EXISTS : ERROR_SUCCESS);
	return handle;
}

#define READ_BOUNCE_SIZE 0x40000UL

static ssize_t read_some(struct platform_file *file, void *buffer, size_t count, BOOL positioned,
	unsigned long long offset)
{
	return positioned ?
		pread(file->descriptor, buffer, count, (off_t)offset) :
		read(file->descriptor, buffer, count);
}

static BOOL read_at(struct platform_file *file, LPVOID buffer, DWORD count, LPDWORD bytes_read,
	BOOL positioned, unsigned long long offset)
{
	DWORD total = 0;
	/* The renderer write-protects guest memory it caches (memory_watch.c),
	and the kernel fails a read() into a protected page instead of
	faulting. Guest memory is therefore filled through a bounce buffer: the
	copy faults like any other write, at the moment the data really lands,
	so a texture uploaded while the read is in flight is refreshed. */
#ifdef HALO_CONSOLE_NO_WRITE_WATCH
	/* The console will not write-protect guest memory (the first, the
	Switch: its host's host_mman.c), so there is no watch for a bounce to keep honest, and the
	staging buffer was a 128 KB malloc and free per read - each one a map and
	an unmap in the host - that made loading a map crawl. */
	BOOL bounce = FALSE;
#else
	BOOL bounce = platform_is_contiguous(buffer) ||
		platform_is_contiguous((char *)buffer + (count ? count - 1 : 0));
#endif
	char *staging = bounce ? malloc(count < READ_BOUNCE_SIZE ? count : READ_BOUNCE_SIZE) : NULL;

	if (bounce && !staging)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return FALSE;
	}
	while (total < count)
	{
		size_t wanted = count - total;
		ssize_t result;

		if (bounce && wanted > READ_BOUNCE_SIZE)
			wanted = READ_BOUNCE_SIZE;
		result = read_some(file, bounce ? staging : (char *)buffer + total, wanted, positioned, offset + total);
		if (result < 0)
		{
			if (errno == EINTR)
				continue;
			platform_set_last_error_from_errno(errno);
			if (bytes_read)
				*bytes_read = total;
			free(staging);
			return FALSE;
		}
		if (result == 0)
			break;
		if (bounce)
#ifdef HALO_64BIT
			/* (read-only guest pages, which a host page holds with others) */
			platform_contiguous_write((char *)buffer + total, staging, (size_t)result);
#else
			memcpy((char *)buffer + total, staging, (size_t)result);
#endif
		total += (DWORD)result;
	}
	free(staging);
#ifdef HALO_CONSOLE_NO_WRITE_WATCH
	/* read straight into guest memory, past the write watch (above): if it
	was texture memory, its textures are drawn again from it */
	if (total && platform_is_contiguous(buffer))
		memory_watch_prepare_write(buffer, total);
#endif
	if (bytes_read)
		*bytes_read = total;
	return TRUE;
}

static BOOL write_at(struct platform_file *file, LPCVOID buffer, DWORD count, LPDWORD bytes_written,
	BOOL positioned, unsigned long long offset)
{
	DWORD total = 0;

	while (total < count)
	{
		ssize_t result = positioned ?
			pwrite(file->descriptor, (const char *)buffer + total, count - total, (off_t)(offset + total)) :
			write(file->descriptor, (const char *)buffer + total, count - total);

		if (result < 0)
		{
			if (errno == EINTR)
				continue;
			platform_set_last_error_from_errno(errno);
			if (bytes_written)
				*bytes_written = total;
			return FALSE;
		}
		/* (a write that takes nothing ends the loop, which would otherwise ask
		for it again forever) */
		if (result == 0)
		{
			SetLastError(ERROR_DISK_FULL);
			if (bytes_written)
				*bytes_written = total;
			return FALSE;
		}
		total += (DWORD)result;
	}
	if (bytes_written)
		*bytes_written = total;
	return TRUE;
}

static unsigned long long overlapped_offset(LPOVERLAPPED overlapped)
{
	return ((unsigned long long)overlapped->OffsetHigh << 32) | overlapped->Offset;
}

#ifdef HALO_CONSOLE_COPY_OVERLAP
/* ---------- a map's copy: its reads ahead, its writes behind

A map copied into its cache file (source/cache/cache_files_decompress_windows.c)
is read, unpacked and written by one thread, and this file's ReadFileEx and
WriteFileEx are done as they are issued: the drive and the unpacking took
turns. During a copy its map file is read ahead, a megabyte at a time, by a
thread of this file's (the copy's reads are then copies out of memory), and
its cache file's writes are handed to another (a copy of the data is taken,
and the write is complete for the copy at once; the next waits for it). A
write that failed fails the next one, and platform_file_written. Only the
copy's two files, while it runs; every other file is read and written as
before. */

#include <time.h>

enum
{
	READ_AHEAD_CHUNK_SIZE = 0x100000,
	READ_AHEAD_CHUNKS = 4,

	_chunk_free = 0,
	_chunk_reading,
	_chunk_ready,
};

struct read_ahead_chunk
{
	char *data;
	unsigned long long offset;
	DWORD size;
	int state;
};

static struct
{
	pthread_mutex_t lock;
	pthread_cond_t changed;
	int started;
	/* the reads */
	struct platform_file *read_file;
	unsigned long long read_next;
	unsigned long long read_end;
	DWORD read_error;
	struct read_ahead_chunk chunks[READ_AHEAD_CHUNKS];
	/* the writes */
	struct platform_file *write_file;
	char *write_data;
	size_t write_capacity;
	unsigned long long write_offset;
	DWORD write_count;
	int write_pending;
	DWORD write_error;
	/* the threads' time at the drive */
	unsigned long long read_nanoseconds;
	unsigned long long write_nanoseconds;
} copy_stream = { PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER };

static unsigned long long copy_stream_now(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned long long)now.tv_sec * 1000000000ULL + (unsigned long long)now.tv_nsec;
}

static void *copy_stream_reader(void *unused)
{
	(void)unused;
	pthread_mutex_lock(&copy_stream.lock);
	for (;;)
	{
		struct read_ahead_chunk *chunk = NULL;
		struct platform_file *file;
		unsigned long long start;
		DWORD done = 0;
		BOOL result;
		int index;

		if (copy_stream.read_file && copy_stream.read_next < copy_stream.read_end && !copy_stream.read_error)
		{
			for (index = 0; index < READ_AHEAD_CHUNKS; index++)
			{
				if (copy_stream.chunks[index].state == _chunk_free)
				{
					chunk = &copy_stream.chunks[index];
					break;
				}
			}
		}
		if (!chunk)
		{
			pthread_cond_wait(&copy_stream.changed, &copy_stream.lock);
			continue;
		}
		file = copy_stream.read_file;
		chunk->state = _chunk_reading;
		chunk->offset = copy_stream.read_next;
		chunk->size = copy_stream.read_end - chunk->offset < READ_AHEAD_CHUNK_SIZE ?
			(DWORD)(copy_stream.read_end - chunk->offset) : READ_AHEAD_CHUNK_SIZE;
		copy_stream.read_next += chunk->size;
		pthread_mutex_unlock(&copy_stream.lock);
		start = copy_stream_now();
		result = read_at(file, chunk->data, chunk->size, &done, TRUE, chunk->offset);
		pthread_mutex_lock(&copy_stream.lock);
		copy_stream.read_nanoseconds += copy_stream_now() - start;
		if (!result)
			copy_stream.read_error = GetLastError() ? GetLastError() : ERROR_GEN_FAILURE;
		/* (a file cut short: the rest is not there to read) */
		chunk->size = done;
		chunk->state = _chunk_ready;
		pthread_cond_broadcast(&copy_stream.changed);
	}
	return NULL;
}

static void *copy_stream_writer(void *unused)
{
	(void)unused;
	pthread_mutex_lock(&copy_stream.lock);
	for (;;)
	{
		struct platform_file *file;
		unsigned long long start;
		BOOL result;

		if (copy_stream.write_pending != 1)
		{
			pthread_cond_wait(&copy_stream.changed, &copy_stream.lock);
			continue;
		}
		copy_stream.write_pending = 2;
		file = copy_stream.write_file;
		pthread_mutex_unlock(&copy_stream.lock);
		start = copy_stream_now();
		result = write_at(file, copy_stream.write_data, copy_stream.write_count, NULL, TRUE,
			copy_stream.write_offset);
		pthread_mutex_lock(&copy_stream.lock);
		copy_stream.write_nanoseconds += copy_stream_now() - start;
		if (!result && !copy_stream.write_error)
			copy_stream.write_error = GetLastError() ? GetLastError() : ERROR_GEN_FAILURE;
		copy_stream.write_pending = 0;
		pthread_cond_broadcast(&copy_stream.changed);
	}
	return NULL;
}

/* (with the lock held) */
static BOOL copy_stream_start(void)
{
	pthread_t thread;

	if (copy_stream.started)
		return copy_stream.started > 0;
	copy_stream.started = -1;
	if (pthread_create(&thread, NULL, copy_stream_reader, NULL) != 0)
		return FALSE;
	pthread_detach(thread);
	if (pthread_create(&thread, NULL, copy_stream_writer, NULL) != 0)
		return FALSE;
	pthread_detach(thread);
	copy_stream.started = 1;
	return TRUE;
}

/* (with the lock held) the writes handed over, done */
static void copy_stream_wait_for_write(void)
{
	while (copy_stream.write_pending)
		pthread_cond_wait(&copy_stream.changed, &copy_stream.lock);
}

/* (with the lock held) the reads ahead stopped and their memory freed */
static void copy_stream_stop_reads(void)
{
	int index;

	copy_stream.read_file = NULL;
	for (index = 0; index < READ_AHEAD_CHUNKS; index++)
	{
		while (copy_stream.chunks[index].state == _chunk_reading)
			pthread_cond_wait(&copy_stream.changed, &copy_stream.lock);
		free(copy_stream.chunks[index].data);
		copy_stream.chunks[index].data = NULL;
		copy_stream.chunks[index].state = _chunk_free;
	}
}

BOOL platform_file_read_ahead(HANDLE handle, BOOL on)
{
	struct platform_file *file = file_from_handle(handle);
	struct posix_file_information information;
	BOOL result = FALSE;
	int index;

	pthread_mutex_lock(&copy_stream.lock);
	copy_stream_stop_reads();
	if (on && file && posix_fstat(file->descriptor, &information) == 0 && copy_stream_start())
	{
		for (index = 0; index < READ_AHEAD_CHUNKS; index++)
		{
			copy_stream.chunks[index].data = malloc(READ_AHEAD_CHUNK_SIZE);
			if (!copy_stream.chunks[index].data)
				break;
		}
		if (index == READ_AHEAD_CHUNKS)
		{
			copy_stream.read_file = file;
			copy_stream.read_next = 0;
			copy_stream.read_end = ((unsigned long long)information.size_high << 32) | information.size_low;
			copy_stream.read_error = 0;
			copy_stream.read_nanoseconds = 0;
			copy_stream.write_nanoseconds = 0;
			result = TRUE;
		}
		else
		{
			/* (no memory for it: read as before) */
			copy_stream_stop_reads();
		}
		pthread_cond_broadcast(&copy_stream.changed);
	}
	pthread_mutex_unlock(&copy_stream.lock);
	return result;
}

BOOL platform_file_write_behind(HANDLE handle, BOOL on)
{
	struct platform_file *file = file_from_handle(handle);
	BOOL result = FALSE;

	pthread_mutex_lock(&copy_stream.lock);
	copy_stream_wait_for_write();
	copy_stream.write_file = NULL;
	if (on && file && copy_stream_start())
	{
		copy_stream.write_file = file;
		copy_stream.write_error = 0;
		result = TRUE;
	}
	else if (!on)
	{
		free(copy_stream.write_data);
		copy_stream.write_data = NULL;
		copy_stream.write_capacity = 0;
	}
	pthread_mutex_unlock(&copy_stream.lock);
	return result;
}

BOOL platform_file_written(HANDLE handle, BOOL flush)
{
	struct platform_file *file = file_from_handle(handle);
	DWORD error = 0;

	if (!file)
		return FALSE;
	pthread_mutex_lock(&copy_stream.lock);
	if (copy_stream.write_file == file)
	{
		copy_stream_wait_for_write();
		error = copy_stream.write_error;
	}
	pthread_mutex_unlock(&copy_stream.lock);
	if (!error && flush)
	{
		unsigned long long start = copy_stream_now();

		if (posix_sync(file->descriptor) != 0)
			error = ERROR_GEN_FAILURE;
		pthread_mutex_lock(&copy_stream.lock);
		copy_stream.write_nanoseconds += copy_stream_now() - start;
		pthread_mutex_unlock(&copy_stream.lock);
	}
	if (error)
	{
		SetLastError(error);
		return FALSE;
	}
	return TRUE;
}

void platform_file_copy_times(unsigned long *read_milliseconds, unsigned long *write_milliseconds)
{
	pthread_mutex_lock(&copy_stream.lock);
	*read_milliseconds = (unsigned long)(copy_stream.read_nanoseconds / 1000000ULL);
	*write_milliseconds = (unsigned long)(copy_stream.write_nanoseconds / 1000000ULL);
	pthread_mutex_unlock(&copy_stream.lock);
}

/* (with the lock held) the file's writes handed over, done, before it is
used otherwise */
static void copy_stream_settle_locked(struct platform_file *file)
{
	if (copy_stream.write_file == file)
		copy_stream_wait_for_write();
}

static void copy_stream_settle(struct platform_file *file)
{
	pthread_mutex_lock(&copy_stream.lock);
	copy_stream_settle_locked(file);
	pthread_mutex_unlock(&copy_stream.lock);
}

/* a file closed: no more of the copy's */
static void copy_stream_forget(struct platform_file *file)
{
	pthread_mutex_lock(&copy_stream.lock);
	if (copy_stream.write_file == file)
	{
		copy_stream_wait_for_write();
		copy_stream.write_file = NULL;
	}
	if (copy_stream.read_file == file)
		copy_stream_stop_reads();
	pthread_mutex_unlock(&copy_stream.lock);
}

/* a read of the file being read ahead, from the chunks read (waiting for
the one being read); a part they no longer hold is read as before. 1 read,
0 not the file read ahead, -1 failed */
static int copy_stream_read(struct platform_file *file, LPVOID buffer, DWORD count, LPDWORD bytes_read,
	unsigned long long offset)
{
	DWORD total = 0;
	DWORD rest = 0;
	BOOL result;

	pthread_mutex_lock(&copy_stream.lock);
	if (copy_stream.read_file != file)
	{
		pthread_mutex_unlock(&copy_stream.lock);
		return 0;
	}
	while (total < count)
	{
		unsigned long long position = offset + total;
		struct read_ahead_chunk *chunk = NULL;
		int index;

		if (position >= copy_stream.read_end)
			break;
		for (index = 0; index < READ_AHEAD_CHUNKS; index++)
		{
			struct read_ahead_chunk *candidate = &copy_stream.chunks[index];

			if (candidate->state != _chunk_free && position >= candidate->offset &&
				position < candidate->offset + candidate->size)
			{
				chunk = candidate;
				break;
			}
		}
		if (!chunk)
		{
			/* (still to be read: waited for) */
			if (position >= copy_stream.read_next && !copy_stream.read_error)
			{
				pthread_cond_wait(&copy_stream.changed, &copy_stream.lock);
				continue;
			}
			/* (read and gone, cut short, or failed: the rest read as before) */
			break;
		}
		if (chunk->state == _chunk_reading)
		{
			pthread_cond_wait(&copy_stream.changed, &copy_stream.lock);
			continue;
		}
		{
			DWORD available = (DWORD)(chunk->offset + chunk->size - position);
			DWORD wanted = count - total < available ? count - total : available;

			memcpy((char *)buffer + total, chunk->data + (position - chunk->offset), wanted);
#ifdef HALO_CONSOLE_NO_WRITE_WATCH
			/* (as read_at says of a read into the window) */
			if (platform_is_contiguous((char *)buffer + total))
				memory_watch_prepare_write((char *)buffer + total, wanted);
#endif
			total += wanted;
			/* (read to its end: free for the next) */
			if (position + wanted >= chunk->offset + chunk->size)
			{
				chunk->state = _chunk_free;
				pthread_cond_broadcast(&copy_stream.changed);
			}
		}
	}
	pthread_mutex_unlock(&copy_stream.lock);
	result = TRUE;
	if (total < count && offset + total < copy_stream.read_end)
		result = read_at(file, (char *)buffer + total, count - total, &rest, TRUE, offset + total);
	if (bytes_read)
		*bytes_read = total + rest;
	return result ? 1 : -1;
}

/* a write of the file written behind, handed to its thread. 1 handed over,
0 not the file written behind (or no memory for it: written as before), -1
failed (a write before it failed) */
static int copy_stream_write(struct platform_file *file, LPCVOID buffer, DWORD count, unsigned long long offset)
{
	pthread_mutex_lock(&copy_stream.lock);
	if (copy_stream.write_file != file)
	{
		pthread_mutex_unlock(&copy_stream.lock);
		return 0;
	}
	copy_stream_wait_for_write();
	if (copy_stream.write_error)
	{
		SetLastError(copy_stream.write_error);
		pthread_mutex_unlock(&copy_stream.lock);
		return -1;
	}
	if (count > copy_stream.write_capacity)
	{
		char *data = realloc(copy_stream.write_data, count);

		if (!data)
		{
			pthread_mutex_unlock(&copy_stream.lock);
			return 0;
		}
		copy_stream.write_data = data;
		copy_stream.write_capacity = count;
	}
	memcpy(copy_stream.write_data, buffer, count);
	copy_stream.write_offset = offset;
	copy_stream.write_count = count;
	copy_stream.write_pending = 1;
	pthread_cond_broadcast(&copy_stream.changed);
	pthread_mutex_unlock(&copy_stream.lock);
	return 1;
}
#endif

BOOL WINAPI ReadFile(HANDLE handle, LPVOID buffer, DWORD count, LPDWORD bytes_read, LPOVERLAPPED overlapped)
{
	struct platform_file *file = file_from_handle(handle);
	BOOL result;
	DWORD done = 0;

	if (!file)
		return FALSE;
#ifdef HALO_CONSOLE_COPY_OVERLAP
	copy_stream_settle(file);
#endif
	result = read_at(file, buffer, count, &done, overlapped != NULL, overlapped ? overlapped_offset(overlapped) : 0);
	if (bytes_read)
		*bytes_read = done;
	if (overlapped)
	{
		overlapped->Internal = result ? 0 : GetLastError();
		overlapped->InternalHigh = done;
		if (overlapped->hEvent)
			SetEvent(overlapped->hEvent);
	}
	return result;
}

BOOL WINAPI WriteFile(HANDLE handle, LPCVOID buffer, DWORD count, LPDWORD bytes_written, LPOVERLAPPED overlapped)
{
	struct platform_file *file = file_from_handle(handle);
	BOOL result;
	DWORD done = 0;

	if (!file)
		return FALSE;
#ifdef HALO_CONSOLE_COPY_OVERLAP
	copy_stream_settle(file);
#endif
	result = write_at(file, buffer, count, &done, overlapped != NULL, overlapped ? overlapped_offset(overlapped) : 0);
	if (bytes_written)
		*bytes_written = done;
	if (overlapped)
	{
		overlapped->Internal = result ? 0 : GetLastError();
		overlapped->InternalHigh = done;
		if (overlapped->hEvent)
			SetEvent(overlapped->hEvent);
	}
	return result;
}

/* ReadFileEx/WriteFileEx complete immediately; as on Win32, the completion
routine runs during the issuing thread's next alertable wait. */

static void file_completion_apc(void *routine, void *overlapped, void *unused)
{
	LPOVERLAPPED request = overlapped;

	(void)unused;
	((LPOVERLAPPED_COMPLETION_ROUTINE)routine)((DWORD)request->Internal, (DWORD)request->InternalHigh, request);
}

BOOL WINAPI ReadFileEx(HANDLE handle, LPVOID buffer, DWORD count, LPOVERLAPPED overlapped,
	LPOVERLAPPED_COMPLETION_ROUTINE completion_routine)
{
	struct platform_file *file = file_from_handle(handle);
	DWORD done = 0;
	BOOL result;

	if (!file || !overlapped)
	{
		if (file)
			SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}
#ifdef HALO_CONSOLE_COPY_OVERLAP
	/* (a map's copy reading its map: copy_stream_read) */
	{
		int streamed = copy_stream_read(file, buffer, count, &done, overlapped_offset(overlapped));

		if (streamed)
			result = streamed > 0;
		else
		{
			copy_stream_settle(file);
			result = read_at(file, buffer, count, &done, TRUE, overlapped_offset(overlapped));
		}
	}
#else
	result = read_at(file, buffer, count, &done, TRUE, overlapped_offset(overlapped));
#endif
	overlapped->Internal = result ? ERROR_SUCCESS : GetLastError();
	if (result && done == 0 && count > 0)
		overlapped->Internal = ERROR_HANDLE_EOF;
	overlapped->InternalHigh = done;
	platform_queue_apc(file_completion_apc, (void *)completion_routine, overlapped, NULL);
	SetLastError(ERROR_SUCCESS);
	return TRUE;
}

BOOL WINAPI WriteFileEx(HANDLE handle, LPCVOID buffer, DWORD count, LPOVERLAPPED overlapped,
	LPOVERLAPPED_COMPLETION_ROUTINE completion_routine)
{
	struct platform_file *file = file_from_handle(handle);
	DWORD done = 0;
	BOOL result;

	if (!file || !overlapped)
	{
		if (file)
			SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}
#ifdef HALO_CONSOLE_COPY_OVERLAP
	/* (a map's copy writing its cache file: copy_stream_write; the write is
	complete for the copy once it is handed over) */
	{
		int streamed = copy_stream_write(file, buffer, count, overlapped_offset(overlapped));

		if (streamed)
		{
			result = streamed > 0;
			done = result ? count : 0;
		}
		else
			result = write_at(file, buffer, count, &done, TRUE, overlapped_offset(overlapped));
	}
#else
	result = write_at(file, buffer, count, &done, TRUE, overlapped_offset(overlapped));
#endif
	overlapped->Internal = result ? ERROR_SUCCESS : GetLastError();
	overlapped->InternalHigh = done;
	platform_queue_apc(file_completion_apc, (void *)completion_routine, overlapped, NULL);
	SetLastError(ERROR_SUCCESS);
	return TRUE;
}

DWORD WINAPI SetFilePointer(HANDLE handle, LONG distance, PLONG distance_high, DWORD method)
{
	struct platform_file *file = file_from_handle(handle);
	unsigned long low, high;
	int whence;

	if (!file)
		return INVALID_SET_FILE_POINTER;
	switch (method)
	{
	case FILE_BEGIN: whence = SEEK_SET; break;
	case FILE_CURRENT: whence = SEEK_CUR; break;
	case FILE_END: whence = SEEK_END; break;
	default:
		SetLastError(ERROR_INVALID_PARAMETER);
		return INVALID_SET_FILE_POINTER;
	}
	if (posix_seek(file->descriptor, distance,
		distance_high ? *distance_high : (distance < 0 ? -1 : 0), whence, &low, &high) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return INVALID_SET_FILE_POINTER;
	}
	if (distance_high)
		*distance_high = (LONG)high;
	SetLastError(ERROR_SUCCESS);
	return (DWORD)low;
}

DWORD WINAPI GetFileSize(HANDLE handle, LPDWORD size_high)
{
	struct platform_file *file = file_from_handle(handle);
	struct posix_file_information information;

	if (!file)
		return INVALID_FILE_SIZE;
	if (posix_fstat(file->descriptor, &information) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return INVALID_FILE_SIZE;
	}
	if (size_high)
		*size_high = information.size_high;
	SetLastError(ERROR_SUCCESS);
	return information.size_low;
}

BOOL WINAPI SetEndOfFile(HANDLE handle)
{
	struct platform_file *file = file_from_handle(handle);
	unsigned long low, high;

	if (!file)
		return FALSE;
#ifdef HALO_CONSOLE_COPY_OVERLAP
	copy_stream_settle(file);
#endif
	if (posix_seek(file->descriptor, 0, 0, SEEK_CUR, &low, &high) != 0 ||
		posix_truncate(file->descriptor, low, high) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	return TRUE;
}

BOOL WINAPI GetFileTime(HANDLE handle, LPFILETIME creation_time, LPFILETIME last_access_time, LPFILETIME last_write_time)
{
	struct platform_file *file = file_from_handle(handle);
	struct posix_file_information information;

	if (!file)
		return FALSE;
	if (posix_fstat(file->descriptor, &information) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	if (creation_time)
		platform_unix_time_to_filetime(information.creation_seconds, information.creation_nanoseconds, creation_time);
	if (last_access_time)
		platform_unix_time_to_filetime(information.access_seconds, information.access_nanoseconds, last_access_time);
	if (last_write_time)
		platform_unix_time_to_filetime(information.modification_seconds, information.modification_nanoseconds, last_write_time);
	return TRUE;
}

BOOL WINAPI SetFileTime(HANDLE handle, CONST FILETIME *creation_time, CONST FILETIME *last_access_time,
	CONST FILETIME *last_write_time)
{
	struct platform_file *file = file_from_handle(handle);
	unsigned long access_seconds = 0, access_nanoseconds = 0;
	unsigned long write_seconds = 0, write_nanoseconds = 0;

	(void)creation_time;
	if (!file)
		return FALSE;
	if (last_access_time)
		platform_filetime_to_unix_time(last_access_time, &access_seconds, &access_nanoseconds);
	if (last_write_time)
		platform_filetime_to_unix_time(last_write_time, &write_seconds, &write_nanoseconds);
	if (posix_set_file_times(file->path, access_seconds, access_nanoseconds, write_seconds, write_nanoseconds) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	return TRUE;
}

/* ---------- operations on paths */

static void fill_attribute_data(const struct posix_file_information *information, WIN32_FILE_ATTRIBUTE_DATA *data)
{
	data->dwFileAttributes = 0;
	if (information->flags & _posix_file_is_directory)
		data->dwFileAttributes |= FILE_ATTRIBUTE_DIRECTORY;
	if (information->flags & _posix_file_is_read_only)
		data->dwFileAttributes |= FILE_ATTRIBUTE_READONLY;
	if (!data->dwFileAttributes)
		data->dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
	platform_unix_time_to_filetime(information->creation_seconds, information->creation_nanoseconds, &data->ftCreationTime);
	platform_unix_time_to_filetime(information->access_seconds, information->access_nanoseconds, &data->ftLastAccessTime);
	platform_unix_time_to_filetime(information->modification_seconds, information->modification_nanoseconds, &data->ftLastWriteTime);
	data->nFileSizeHigh = information->size_high;
	data->nFileSizeLow = information->size_low;
}

DWORD WINAPI GetFileAttributesA(LPCSTR file_name)
{
	struct posix_file_information information;
	WIN32_FILE_ATTRIBUTE_DATA data;
	char path[1024];

	platform_translate_path(file_name, path, sizeof(path));
	if (posix_stat(path, &information) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return (DWORD)-1;
	}
	fill_attribute_data(&information, &data);
	return data.dwFileAttributes;
}

BOOL WINAPI GetFileAttributesExA(LPCSTR file_name, GET_FILEEX_INFO_LEVELS level, LPVOID file_information)
{
	struct posix_file_information information;
	char path[1024];

	if (level != GetFileExInfoStandard)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}
	platform_translate_path(file_name, path, sizeof(path));
	if (posix_stat(path, &information) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	fill_attribute_data(&information, file_information);
	return TRUE;
}

BOOL WINAPI SetFileAttributesA(LPCSTR file_name, DWORD attributes)
{
	char path[1024];
	struct posix_file_information information;

	platform_translate_path(file_name, path, sizeof(path));
	if (posix_stat(path, &information) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	/* only the read-only bit has a POSIX equivalent */
	if (posix_set_read_only(path, (attributes & FILE_ATTRIBUTE_READONLY) != 0) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	return TRUE;
}

BOOL WINAPI DeleteFileA(LPCSTR file_name)
{
	char path[1024];

	platform_translate_path(file_name, path, sizeof(path));
	if (unlink(path) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	return TRUE;
}

BOOL WINAPI MoveFileA(LPCSTR existing_file_name, LPCSTR new_file_name)
{
	char from[1024], to[1024];
	struct posix_file_information information;

	platform_translate_path(existing_file_name, from, sizeof(from));
	platform_translate_path(new_file_name, to, sizeof(to));
	if (posix_stat(to, &information) == 0)
	{
		SetLastError(ERROR_ALREADY_EXISTS);
		return FALSE;
	}
	if (rename(from, to) != 0)
	{
		/* another file system (a maps folder that is a link to another
		drive, as Linux players point maps_ce at their Custom Edition
		install): copied and the original removed, as Windows's MoveFileA
		does across volumes; a copy that fails leaves nothing behind, but a
		file that appeared there since the check above is not ours and stays */
		if (errno == EXDEV)
		{
			if (!CopyFileA(existing_file_name, new_file_name, TRUE))
			{
				DWORD error = GetLastError();

				if (error != ERROR_ALREADY_EXISTS)
					unlink(to);
				SetLastError(error);
				return FALSE;
			}
			unlink(from);
			return TRUE;
		}
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	return TRUE;
}

BOOL WINAPI CopyFileA(LPCSTR existing_file_name, LPCSTR new_file_name, BOOL fail_if_exists)
{
	/* (the copy's buffer is on the heap: 64 KB on the stack overflowed the
	small stacks of handheld threads, the PSP's profile save among them) */
	enum { COPY_BUFFER_SIZE = 65536 };
	char from[1024], to[1024];
	char *buffer;
	int source, destination;
	BOOL success = TRUE;

	platform_translate_path(existing_file_name, from, sizeof(from));
	platform_translate_path(new_file_name, to, sizeof(to));
	buffer = (char *)malloc(COPY_BUFFER_SIZE);
	if (!buffer)
	{
		platform_set_last_error_from_errno(ENOMEM);
		return FALSE;
	}
	source = open(from, O_RDONLY | O_CLOEXEC);
	if (source < 0)
	{
		platform_set_last_error_from_errno(errno);
		free(buffer);
		return FALSE;
	}
	destination = open(to, O_WRONLY | O_CREAT | O_CLOEXEC | (fail_if_exists ? O_EXCL : O_TRUNC), 0644);
	if (destination < 0)
	{
		platform_set_last_error_from_errno(errno);
		close(source);
		free(buffer);
		return FALSE;
	}
	for (;;)
	{
		ssize_t count = read(source, buffer, COPY_BUFFER_SIZE);

		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
		{
			if (count < 0)
			{
				platform_set_last_error_from_errno(errno);
				success = FALSE;
			}
			break;
		}
		if (write(destination, buffer, (size_t)count) != count)
		{
			platform_set_last_error_from_errno(errno);
			success = FALSE;
			break;
		}
	}
	close(source);
	close(destination);
	free(buffer);
	return success;
}

#ifdef HALO_PORT_SAFE_SAVES
/* ---------- files written whole or not at all

halo_file_write_whole (halo_linux_source_fixups.h): the data goes to
path.tmp, is flushed to the disk and read back, and only then takes the
file's name, in one step (posix_replace_file). Whenever the game stops,
the file is the old one or the new one, never a part of either; a .tmp left
by a stop is written over by the next write. A debug build stops itself at
one of the steps for the tests, as a crash or a power cut would there
(HALO_TEST_SAVE_CRASH = written, verified or replaced, and removed on a
console whose rename never replaces; or step:name, the step of the file of
that name alone, such as verified:blam.sav) */

static void write_whole_step(const char *step, const char *path)
{
#ifndef HALO_RELEASE
	const char *asked = getenv("HALO_TEST_SAVE_CRASH");
	size_t length = strlen(step);
	const char *name = path;
	const char *at;

	for (at = path; *at; at++)
	{
		if (*at == '/' || *at == '\\')
			name = at + 1;
	}
	if (asked && !strncmp(asked, step, length) &&
		(!asked[length] || (asked[length] == ':' && !strcmp(asked + length + 1, name))))
	{
		_exit(86);
	}
#else
	(void)step;
	(void)path;
#endif
}

static BOOL write_whole_all(int descriptor, const void *data, unsigned long size)
{
	unsigned long total = 0;

	while (total < size)
	{
		ssize_t count = write(descriptor, (const char *)data + total, size - total);

		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			return FALSE;
		total += (unsigned long)count;
	}
	return TRUE;
}

/* whether the file at path holds exactly size bytes of data */
static BOOL write_whole_matches(const char *path, const void *data, unsigned long size)
{
	char *contents = (char *)malloc(size + 1);
	unsigned long total = 0;
	int descriptor;
	BOOL matches;

	if (!contents)
		return FALSE;
	descriptor = open(path, O_RDONLY | O_CLOEXEC);
	if (descriptor < 0)
	{
		free(contents);
		return FALSE;
	}
	/* (one byte more than asked for: a longer file is not this one) */
	while (total < size + 1)
	{
		ssize_t count = read(descriptor, contents + total, size + 1 - total);

		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			break;
		total += (unsigned long)count;
	}
	close(descriptor);
	matches = total == size && !memcmp(contents, data, size);
	free(contents);
	return matches;
}

int halo_file_write_whole(const char *xbox_path, const void *data, unsigned long size)
{
	char path[1024], temporary[1040];
	int descriptor;
	BOOL written;

	platform_translate_path(xbox_path, path, sizeof(path));
	if ((size_t)snprintf(temporary, sizeof(temporary), "%s.tmp", path) >= sizeof(temporary))
		return FALSE;
	descriptor = open(temporary, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (descriptor < 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	written = write_whole_all(descriptor, data, size) && posix_sync(descriptor) == 0;
	if (!written)
		platform_set_last_error_from_errno(errno);
	written = close(descriptor) == 0 && written;
	write_whole_step("written", path);
	written = written && write_whole_matches(temporary, data, size);
	write_whole_step("verified", path);
	if (written && posix_replace_file(temporary, path) != 0)
	{
#ifdef HALO_CONSOLE_SAFE_SAVES
		/* (a console's file layer whose rename never replaces a file, as the
		Vita's: the old file goes, then the new one takes its name. A stop
		between leaves no file but the whole, verified .tmp, which the
		profiles' listing takes back: saved_game_file_restore_backup) */
		if (unlink(path) == 0)
		{
			write_whole_step("removed", path);
			if (posix_replace_file(temporary, path) == 0)
			{
				write_whole_step("replaced", path);
				return TRUE;
			}
			/* (the .tmp is the only whole file now: kept) */
			platform_set_last_error_from_errno(errno);
			return FALSE;
		}
#endif
		platform_set_last_error_from_errno(errno);
		written = FALSE;
	}
	if (!written)
	{
		unlink(temporary);
		return FALSE;
	}
	write_whole_step("replaced", path);
	return TRUE;
}
#endif

int platform_make_folder(const char *xbox_path)
{
	char path[1024];

	platform_translate_path(xbox_path, path, sizeof(path));
	if (posix_make_directory(path) != 0)
	{
		int error = errno;

#ifndef HALO_CONSOLE_MAP_FOLDERS
		/* port: a folder in a game's folder (d:\maps_ce: assets_halo/ce)
		asked for before the game's folder is there: that made first
		(game_assets.h; a lookup never makes it) */
		if (error == ENOENT && assets_make_game_folder(platform_data_root(), path))
		{
			platform_log("map folders: made the game's folder for %s", xbox_path);
			if (posix_make_directory(path) == 0)
				return 0;
			error = errno;
		}
#endif
		errno = error;
		return -1;
	}
	return 0;
}

BOOL WINAPI CreateDirectoryA(LPCSTR path_name, LPSECURITY_ATTRIBUTES security_attributes)
{
	(void)security_attributes;
	if (platform_make_folder(path_name) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	return TRUE;
}

BOOL WINAPI RemoveDirectoryA(LPCSTR path_name)
{
	char path[1024];

	platform_translate_path(path_name, path, sizeof(path));
	if (rmdir(path) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	return TRUE;
}

BOOL WINAPI GetDiskFreeSpaceExA(LPCSTR directory_name, PULARGE_INTEGER free_bytes_available,
	PULARGE_INTEGER total_bytes, PULARGE_INTEGER total_free_bytes)
{
	char path[1024];
	unsigned long free_low, free_high, total_low, total_high;

	platform_translate_path(directory_name ? directory_name : "d:\\", path, sizeof(path));
	if (posix_disk_space(path, &free_low, &free_high, &total_low, &total_high) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	if (free_bytes_available)
	{
		free_bytes_available->LowPart = free_low;
		free_bytes_available->HighPart = free_high;
	}
	if (total_free_bytes)
	{
		total_free_bytes->LowPart = free_low;
		total_free_bytes->HighPart = free_high;
	}
	if (total_bytes)
	{
		total_bytes->LowPart = total_low;
		total_bytes->HighPart = total_high;
	}
	return TRUE;
}

/* ---------- directory enumeration */

struct platform_find
{
	void *directory;
	char directory_path[1024];
	char pattern[MAX_PATH];
	/* port: after it, a folder's other place (game_assets.h: its old one,
	or its new one when only the old one was there), whose entries the first
	didn't have; or, for the data root itself, each game's folders by their
	old names (maps_ce for assets_halo/ce), that the root didn't have. stage
	1 is the other place's, 2 and up the games' (game index + 2) */
	char other_path[1024];
	int stage;
	BOOL data_root;
};

static void find_free(struct platform_find *find)
{
	if (find->directory)
		posix_directory_close(find->directory);
	free(find);
}

static void find_destroy(struct platform_handle *handle)
{
	find_free(handle->data);
}

/* Win32 wildcard match: '*' any run, '?' one character, case-insensitive;
"*.*" also matches names without a dot */
static BOOL wildcard_match(const char *pattern, const char *name)
{
	if (!strcmp(pattern, "*.*") || !strcmp(pattern, "*"))
		return TRUE;
	while (*pattern)
	{
		if (*pattern == '*')
		{
			while (*pattern == '*')
				pattern++;
			if (!*pattern)
				return TRUE;
			for (; *name; name++)
			{
				if (wildcard_match(pattern, name))
					return TRUE;
			}
			return FALSE;
		}
		if (!*name)
			return FALSE;
		if (*pattern != '?' && tolower((unsigned char)*pattern) != tolower((unsigned char)*name))
			return FALSE;
		pattern++;
		name++;
	}
	return *name == '\0';
}

#ifndef HALO_CONSOLE_MAP_FOLDERS
/* the next place a find reads, once the one it read is done (struct
platform_find's stage): FALSE when there is none */
static BOOL find_next_place(struct platform_find *find)
{
	if (find->directory)
		posix_directory_close(find->directory);
	find->directory = NULL;
	while (!find->directory)
	{
		find->stage++;
		if (find->stage == 1)
		{
			if (!find->other_path[0])
				continue;
			find->directory = posix_directory_open(find->other_path);
		}
		else if (find->data_root && find->stage - 2 < GAME_ASSETS_GAME_COUNT)
		{
			char game[1100];

			if (child_path(platform_data_root(), game_assets_games[find->stage - 2], game, sizeof(game)))
				find->directory = posix_directory_open(game);
		}
		else
			return FALSE;
	}
	return TRUE;
}

/* an entry of the place a find reads (name, its own spelling there): FALSE
to skip it, else its path into full_path and the name the find gives it
into shown */
static BOOL find_entry_shown(struct platform_find *find, const char *name, char *full_path, unsigned long size,
	char *shown, unsigned long shown_size)
{
	char on_disk[256];

	snprintf(shown, shown_size, "%s", name);
	if (find->stage == 0)
	{
		snprintf(full_path, size, "%s/%s", find->directory_path, name);
		return TRUE;
	}
	if (find->stage == 1)
	{
		/* (the other place's: those the first didn't have) */
		if (posix_find_entry_case_insensitive(find->directory_path, name, on_disk, sizeof(on_disk)))
			return FALSE;
		snprintf(full_path, size, "%s/%s", find->other_path, name);
		return TRUE;
	}
	/* (a game's folder: by its old name, when the root has none of that
	name) */
	{
		char game[1100];

		if (!game_assets_old_name(game_assets_games[find->stage - 2], name, shown) ||
			posix_find_entry_case_insensitive(find->directory_path, shown, on_disk, sizeof(on_disk)))
		{
			return FALSE;
		}
		child_path(platform_data_root(), game_assets_games[find->stage - 2], game, sizeof(game));
		snprintf(full_path, size, "%s/%s", game, name);
	}
	return TRUE;
}
#endif

static BOOL find_next_entry(struct platform_find *find, LPWIN32_FIND_DATAA data)
{
	char name[MAX_PATH];

	for (;;)
	{
		char full_path[1400];
		char shown[MAX_PATH];
		struct posix_file_information information;
		WIN32_FILE_ATTRIBUTE_DATA attributes;

		if (!find->directory || !posix_directory_next(find->directory, name, sizeof(name)))
		{
#ifndef HALO_CONSOLE_MAP_FOLDERS
			if (find_next_place(find))
				continue;
#endif
			break;
		}
#ifndef HALO_CONSOLE_MAP_FOLDERS
		if (!find_entry_shown(find, name, full_path, sizeof(full_path), shown, sizeof(shown)))
			continue;
#else
		snprintf(shown, sizeof(shown), "%s", name);
		snprintf(full_path, sizeof(full_path), "%s/%s", find->directory_path, name);
#endif
		if (!wildcard_match(find->pattern, shown))
			continue;
		if (posix_stat(full_path, &information) != 0)
			continue;
		fill_attribute_data(&information, &attributes);
		memset(data, 0, sizeof(*data));
		data->dwFileAttributes = attributes.dwFileAttributes;
		data->ftCreationTime = attributes.ftCreationTime;
		data->ftLastAccessTime = attributes.ftLastAccessTime;
		data->ftLastWriteTime = attributes.ftLastWriteTime;
		data->nFileSizeHigh = attributes.nFileSizeHigh;
		data->nFileSizeLow = attributes.nFileSizeLow;
		snprintf(data->cFileName, sizeof(data->cFileName), "%s", shown);
		return TRUE;
	}
	SetLastError(ERROR_NO_MORE_FILES);
	return FALSE;
}

#ifndef HALO_CONSOLE_MAP_FOLDERS
/* the places a find of an Xbox folder reads after its own (struct
platform_find): the folder's other place, when it is a data root folder's
by its old name; each game's folders, when it is the data root itself */
static void find_places(struct platform_find *find, const char *xbox_directory)
{
	const char *cursor = xbox_directory;
	char root[1024], new_path[1024], old_path[1024];
	size_t length;

	if (((cursor[0] | 0x20) == 'd') && cursor[1] == ':')
		cursor += 2;
	else if (cursor[0] && cursor[1] == ':')
		return;
	platform_translate_path("d:\\", root, sizeof(root));
	while (*cursor == '\\' || *cursor == '/')
		cursor++;
	if (!*cursor)
	{
		find->data_root = !strcmp(find->directory_path, root);
		return;
	}
	length = strcspn(cursor, "\\/");
	if (!assets_places(root, cursor, length, new_path, old_path, sizeof(new_path)))
		return;
	append_components(new_path, sizeof(new_path), cursor + length);
	append_components(old_path, sizeof(old_path), cursor + length);
	/* (the one translated is read first: the other after it) */
	snprintf(find->other_path, sizeof(find->other_path), "%s",
		!strcmp(find->directory_path, new_path) ? old_path : new_path);
	if (!strcmp(find->other_path, find->directory_path) || !directory_exists(find->other_path))
		find->other_path[0] = '\0';
}
#endif

/* a find of an Xbox path's folder, its last part the pattern (FindFirstFileA's
and platform_find_open's): NULL, with the last error set, if the folder
can't be read */
static struct platform_find *find_open(const char *file_name)
{
	struct platform_find *find = calloc(1, sizeof(*find));
	char xbox_directory[MAX_PATH];
	const char *separator = strrchr(file_name, '\\');

	if (!find)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	if (!separator)
		separator = strrchr(file_name, '/');
	if (separator)
	{
		snprintf(xbox_directory, sizeof(xbox_directory), "%.*s", (int)(separator - file_name), file_name);
		snprintf(find->pattern, sizeof(find->pattern), "%s", separator + 1);
	}
	else
	{
		xbox_directory[0] = '\0';
		snprintf(find->pattern, sizeof(find->pattern), "%s", file_name);
	}
	platform_translate_path(xbox_directory, find->directory_path, sizeof(find->directory_path));
#ifndef HALO_CONSOLE_MAP_FOLDERS
	find_places(find, xbox_directory);
#endif
	find->directory = posix_directory_open(find->directory_path);
#ifndef HALO_CONSOLE_MAP_FOLDERS
	/* (a folder only in its other place, or no root folder but the games') */
	if (!find->directory && (find->other_path[0] || find->data_root))
		find_next_place(find);
#endif
	if (!find->directory)
	{
		platform_set_last_error_from_errno(errno);
		free(find);
		return NULL;
	}
	return find;
}

void *platform_find_open(const char *xbox_pattern)
{
	return find_open(xbox_pattern);
}

int platform_find_next(void *find, char *name, unsigned long size)
{
	WIN32_FIND_DATAA data;

	if (!find || !find_next_entry(find, &data))
		return 0;
	snprintf(name, size, "%s", data.cFileName);
	return 1;
}

void platform_find_close(void *find)
{
	if (find)
		find_free(find);
}

HANDLE WINAPI FindFirstFileA(LPCSTR file_name, LPWIN32_FIND_DATAA data)
{
	struct platform_find *find = find_open(file_name);
	struct platform_handle *handle;

	if (!find)
		return INVALID_HANDLE_VALUE;
	handle = platform_handle_new(_platform_handle_find, find, find_destroy);
	if (!handle)
	{
		find_free(find);
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return INVALID_HANDLE_VALUE;
	}
	if (!find_next_entry(find, data))
	{
		CloseHandle(handle);
		SetLastError(ERROR_FILE_NOT_FOUND);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

BOOL WINAPI FindNextFileA(HANDLE find_file, LPWIN32_FIND_DATAA data)
{
	struct platform_handle *handle = platform_handle_get(find_file, _platform_handle_find);

	if (!handle)
		return FALSE;
	return find_next_entry(handle->data, data);
}

/* FindClose is an XDK macro for CloseHandle */
