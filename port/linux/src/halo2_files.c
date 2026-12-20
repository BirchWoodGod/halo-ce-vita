/*
HALO2_FILES.C

Where the player's own Halo 2 files are, for Halo 2 mode
(port/linux/game/halo2_mode.c), and Halo 3's for Halo 3 mode.

Two places, in this order:
- maps_halo2 beside maps in the data root: a copy of (or a link to) MCC's
  halo2/h2_maps_win64_dx11 folder;
- MCC's install in a Steam library, found as the Workshop maps' shared files
  are (steam_workshop.c), and read in place: nothing is copied.

A folder counts once it holds shared.map, which every Halo 2 map needs, and
that shared.map is the game's own (content_map_kind_of: all three MCC
games' maps are version 13, told apart by where the header ends).
*/

#include "halo2_files.h"
#include "platform.h"
#include "posix.h"
#include "steam_workshop.h"
#include "../game/content_map_header.h"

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

/* the kind (content_map_kind_of) of the folder's shared.map, or
CONTENT_MAP_KIND_UNKNOWN when it has none or it is no cache file */
static int shared_map_kind(const char *folder)
{
	static unsigned char header[CONTENT_MAP_KIND_HEADER_SIZE];
	char on_disk[256], path[STEAM_WORKSHOP_PATH_SIZE];
	FILE *file;
	size_t got;

	if (!posix_find_entry_case_insensitive(folder, "shared.map", on_disk, sizeof(on_disk)) ||
		snprintf(path, sizeof(path), "%s/%s", folder, on_disk) >= (int)sizeof(path) || !(file = fopen(path, "rb")))
	{
		return CONTENT_MAP_KIND_UNKNOWN;
	}
	got = fread(header, 1, sizeof(header), file);
	fclose(file);
	return content_map_kind_of(header, got, NULL);
}

/* whether a folder holds the game's maps: its shared.map is that game's
(Halo 2's from MCC or the Xbox; Halo 3's from MCC or the Xbox 360) */
static int holds_maps(int game, const char *folder)
{
	int kind = shared_map_kind(folder);

	return game == 0 ? kind == CONTENT_MAP_KIND_HALO2_MCC || kind == CONTENT_MAP_KIND_HALO2_XBOX :
		kind == CONTENT_MAP_KIND_HALO3_MCC || kind == CONTENT_MAP_KIND_HALO3_X360;
}

static void search(int game)
{
	char on_disk[256], path[STEAM_WORKSHOP_PATH_SIZE];
	const char *root = platform_data_root();

	games[game].searched = 1;
	games[game].found[0] = 0;
	games[game].found_local = 0;
	if (root && root[0] && posix_find_entry_case_insensitive(root, game_folders[game], on_disk, sizeof(on_disk)) &&
		snprintf(path, sizeof(path), "%s/%s", root, on_disk) < (int)sizeof(path) && holds_maps(game, path))
	{
		snprintf(games[game].found, sizeof(games[game].found), "%s", path);
		games[game].found_local = 1;
	}
	else if (steam_workshop_mcc_folder(game_mcc_folders[game], path, sizeof(path)) && holds_maps(game, path))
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
