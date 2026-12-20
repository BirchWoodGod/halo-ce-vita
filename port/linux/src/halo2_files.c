/*
HALO2_FILES.C

Where the player's own Halo 2 files are, for Halo 2 mode
(port/linux/game/halo2_mode.c), and Halo 3's for Halo 3 mode.

Two places, in this order:
- maps_halo2 beside maps in the data root: a copy of (or a link to) MCC's
  halo2/h2_maps_win64_dx11 folder;
- MCC's install in a Steam library, found as the Workshop maps' shared files
  are (steam_workshop.c), and read in place: nothing is copied.

A folder counts once it holds shared.map, which every Halo 2 map needs.
*/

#include "halo2_files.h"
#include "platform.h"
#include "posix.h"
#include "steam_workshop.h"

#include <stdio.h>
#include <string.h>

#ifdef HALO_HALO2

/* (per game: [0] Halo 2's, [1] Halo 3's) */
static struct
{
	int searched;
	int found_local;
	char found[STEAM_WORKSHOP_PATH_SIZE];
} games[2];
static const char *const game_folders[2] = {HALO2_FILES_FOLDER, HALO3_FILES_FOLDER};
static const char *const game_mcc_folders[2] = {HALO2_FILES_MCC_FOLDER, HALO3_FILES_MCC_FOLDER};
static const char *const game_names[2] = {"halo2: the player's Halo 2", "halo3: the player's Halo 3"};

static int holds_maps(const char *folder)
{
	char on_disk[256];

	return posix_find_entry_case_insensitive(folder, "shared.map", on_disk, sizeof(on_disk));
}

static void search(int game)
{
	char on_disk[256], path[STEAM_WORKSHOP_PATH_SIZE];
	const char *root = platform_data_root();

	games[game].searched = 1;
	games[game].found[0] = 0;
	games[game].found_local = 0;
	if (root && root[0] && posix_find_entry_case_insensitive(root, game_folders[game], on_disk, sizeof(on_disk)) &&
		snprintf(path, sizeof(path), "%s/%s", root, on_disk) < (int)sizeof(path) && holds_maps(path))
	{
		snprintf(games[game].found, sizeof(games[game].found), "%s", path);
		games[game].found_local = 1;
	}
	else if (steam_workshop_mcc_folder(game_mcc_folders[game], path, sizeof(path)) && holds_maps(path))
		snprintf(games[game].found, sizeof(games[game].found), "%s", path);
	if (games[game].found[0])
		platform_log("%s files are in %s", game_names[game], games[game].found_local ? game_folders[game] : "MCC's install");
}

static int folder_of(int game, char *path, unsigned long size)
{
	if (!games[game].searched)
		search(game);
	if (!games[game].found[0] || strlen(games[game].found) >= size)
		return 0;
	if (path)
		snprintf(path, size, "%s", games[game].found);
	return 1;
}

static int local_of(int game)
{
	if (!games[game].searched)
		search(game);
	return games[game].found_local;
}

int halo2_files_folder(char *path, unsigned long size)
{
	return folder_of(0, path, size);
}

int halo2_files_local(void)
{
	return local_of(0);
}

int halo3_files_folder(char *path, unsigned long size)
{
	return folder_of(1, path, size);
}

int halo2_files_mcc_install(char *path, unsigned long size)
{
	static int searched, found;
	static char install[STEAM_WORKSHOP_PATH_SIZE];

	if (!searched)
	{
		char halo1[STEAM_WORKSHOP_PATH_SIZE];
		char *slash = NULL, *back;

		searched = 1;
		/* (its halo1 folder's parent; Windows' separators too) */
		if (steam_workshop_mcc_folder("halo1", halo1, sizeof(halo1)))
		{
			slash = strrchr(halo1, '/');
			back = strrchr(halo1, '\\');
			if (back && (!slash || back > slash))
				slash = back;
		}
		if (slash && slash > halo1)
		{
			*slash = 0;
			snprintf(install, sizeof(install), "%s", halo1);
			found = 1;
		}
	}
	if (!found || strlen(install) >= size)
		return 0;
	if (path)
		snprintf(path, size, "%s", install);
	return 1;
}

int halo2_files_kit_source(void)
{
	static const char *const folders[] = { "d:\\maps", "d:\\maps_ce", "d:\\mcc\\halo1\\maps" };
	char folder[STEAM_WORKSHOP_PATH_SIZE + 32], on_disk[256];
	size_t index;

	for (index = 0; index < sizeof(folders) / sizeof(*folders); index++)
	{
		platform_translate_path(folders[index], folder, sizeof(folder));
		if (posix_find_entry_case_insensitive(folder, HALO2_FILES_KIT_MAP, on_disk, sizeof(on_disk)))
		{
			platform_log("halo2: the kit can be made from %s's %s", folders[index], on_disk);
			return 1;
		}
	}
	if (halo2_files_mcc_install(folder, STEAM_WORKSHOP_PATH_SIZE) &&
		strlen(folder) + sizeof("/halo1/maps") < sizeof(folder))
	{
		strcat(folder, "/halo1/maps");
		if (posix_find_entry_case_insensitive(folder, HALO2_FILES_KIT_MAP, on_disk, sizeof(on_disk)))
		{
			platform_log("halo2: the kit can be made from MCC's own %s", on_disk);
			return 1;
		}
	}
	platform_log("halo2: no %s here to make the kit from", HALO2_FILES_KIT_MAP);
	return 0;
}

int halo3_files_local(void)
{
	return local_of(1);
}

#else

int halo2_files_folder(char *path, unsigned long size)
{
	(void)path;
	(void)size;
	return 0;
}

int halo2_files_local(void)
{
	return 0;
}

int halo2_files_mcc_install(char *path, unsigned long size)
{
	(void)path;
	(void)size;
	return 0;
}

int halo2_files_kit_source(void)
{
	return 0;
}

int halo3_files_folder(char *path, unsigned long size)
{
	(void)path;
	(void)size;
	return 0;
}

int halo3_files_local(void)
{
	return 0;
}

#endif
