/*
ARK_FILES.C

Where the player's own files for Project Ark are, for the mode
(port/linux/game/ark_mode.c). Two places, in this order:
- maps_ark beside maps in the data root: a copy of (or a link to) the
  player's own folder of them from MCC;
- MCC's install in a Steam library (steam_workshop.c finds it, as it does for
  the Workshop maps' shared files), read in place: nothing is copied.

A folder counts once it holds shared.map, which every one of its maps needs,
as an MCC cache file of the mode's version, and textures.dat beside it (MCC's
Halo 1 maps have the same version, but neither file). In MCC's install the
folder is found by what it holds, a game's folder or one folder below it.

Halo 3's maps, for the mode's Halo 3, the same two ways: maps_halo3 beside
maps (a copy of, or a link to, MCC's halo3/maps or the Xbox 360 disc's maps
folder), else MCC's halo3/maps. Its shared.map is the 360's (big-endian,
version 11) or MCC's (version 13 as Halo 2's, but with no textures.dat). That
header alone doesn't tell Halo 3 from its neighbors (MCC's Reach maps have
the same signature and version, and ODST's may as well), so the folder
also has to hold one of Halo 3's own levels (halo3_levels below), which no
other game's maps folder has.
*/

#include "ark_files.h"
#include "posix.h"
#include "steam_workshop.h"

#include <stdio.h>
#include <string.h>

/* (platform.h's, without the rest of it) */
const char *platform_data_root(void);
void platform_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

#ifdef HALO_ARK

#define ARK_FILES_PATH_SIZE STEAM_WORKSHOP_PATH_SIZE

/* an MCC cache file's header: its signature ('head', little-endian) and the
mode's maps' version */
#define ARK_CACHE_SIGNATURE 0x68656164UL
#define ARK_CACHE_VERSION 13UL
/* (the Xbox 360's cache files: the same signature stored big-endian, and
their version) */
#define ARK_CACHE_VERSION_X360 11UL

static int searched;
static int found_local;
static char found[ARK_FILES_PATH_SIZE];

static unsigned long read_le32(const unsigned char *bytes)
{
	return (unsigned long)bytes[0] | ((unsigned long)bytes[1] << 8) | ((unsigned long)bytes[2] << 16) |
		((unsigned long)bytes[3] << 24);
}

static int holds_ark(const char *folder)
{
	char on_disk[256], path[ARK_FILES_PATH_SIZE];
	unsigned char header[8];
	FILE *file;
	int result = 0;

	if (!posix_find_entry_case_insensitive(folder, "textures.dat", on_disk, sizeof(on_disk)) ||
		!posix_find_entry_case_insensitive(folder, "shared.map", on_disk, sizeof(on_disk)) ||
		snprintf(path, sizeof(path), "%s/%s", folder, on_disk) >= (int)sizeof(path))
	{
		return 0;
	}
	file = fopen(path, "rb");
	if (file)
	{
		result = fread(header, 1, sizeof(header), file) == sizeof(header) &&
			read_le32(header) == ARK_CACHE_SIGNATURE && read_le32(header + 4) == ARK_CACHE_VERSION;
		fclose(file);
	}
	return result;
}

static unsigned long read_be32(const unsigned char *bytes)
{
	return ((unsigned long)bytes[0] << 24) | ((unsigned long)bytes[1] << 16) | ((unsigned long)bytes[2] << 8) |
		(unsigned long)bytes[3];
}

/* Halo 3's own levels by their files' names, its campaign's and its
multiplayer maps': none is the name of a level of Halo 2, ODST, Reach or
Halo 4 (Halo 2's zanzibar, lockout and midship, which Halo 3 reused, are
left out) */
static const char *const halo3_levels[] =
{
	"010_jungle.map", "020_base.map", "030_outskirts.map", "040_voi.map", "050_floodvoi.map",
	"070_waste.map", "100_citadel.map", "110_hc.map", "120_halo.map",
	"armory.map", "bunkerworld.map", "chill.map", "chillout.map", "construct.map", "cyberdyne.map",
	"deadlock.map", "descent.map", "docks.map", "fortress.map", "ghosttown.map", "guardian.map",
	"isolation.map", "riverworld.map", "salvation.map", "sandbox.map", "shrine.map", "sidewinder.map",
	"snowbound.map", "spacecamp.map", "warehouse.map"
};

/* whether folder holds one of Halo 3's own levels */
static int holds_halo3_level(const char *folder)
{
	char on_disk[256];
	size_t index;

	for (index = 0; index < sizeof(halo3_levels) / sizeof(*halo3_levels); index++)
	{
		if (posix_find_entry_case_insensitive(folder, halo3_levels[index], on_disk, sizeof(on_disk)))
			return 1;
	}
	return 0;
}

/* whether folder holds Halo 3's maps: its shared.map the 360's, or MCC's
with no textures.dat beside it (Halo 2's folder, which has one, is Ark's),
and one of Halo 3's own levels beside it (MCC's Reach folder has the same
shared.map header, but none of these, nor does ODST's) */
static int holds_halo3(const char *folder)
{
	char on_disk[256], path[ARK_FILES_PATH_SIZE];
	unsigned char header[8];
	FILE *file;
	int result = 0;

	if (!holds_halo3_level(folder) ||
		!posix_find_entry_case_insensitive(folder, "shared.map", on_disk, sizeof(on_disk)) ||
		snprintf(path, sizeof(path), "%s/%s", folder, on_disk) >= (int)sizeof(path))
	{
		return 0;
	}
	file = fopen(path, "rb");
	if (file)
	{
		if (fread(header, 1, sizeof(header), file) == sizeof(header))
		{
			if (read_be32(header) == ARK_CACHE_SIGNATURE && read_be32(header + 4) == ARK_CACHE_VERSION_X360)
				result = 1;
			else if (read_le32(header) == ARK_CACHE_SIGNATURE && read_le32(header + 4) == ARK_CACHE_VERSION)
				result = !posix_find_entry_case_insensitive(folder, "textures.dat", on_disk, sizeof(on_disk));
		}
		fclose(file);
	}
	return result;
}

static int is_folder(const char *path)
{
	struct posix_file_information information;

	return posix_stat(path, &information) == 0 && (information.flags & _posix_file_is_directory);
}

/* a folder in MCC's install (a game's, or one below it) holding the mode's
maps: 1 and its path in found */
static int search_install(const char *install)
{
	void *games = posix_directory_open(install);
	char game[256], below[256], path[ARK_FILES_PATH_SIZE], inner[ARK_FILES_PATH_SIZE];
	int result = 0;

	while (games && !result && posix_directory_next(games, game, sizeof(game)))
	{
		void *folders;

		if (snprintf(path, sizeof(path), "%s/%s", install, game) >= (int)sizeof(path) || !is_folder(path))
			continue;
		if (holds_ark(path))
		{
			snprintf(found, sizeof(found), "%s", path);
			result = 1;
			break;
		}
		folders = posix_directory_open(path);
		while (folders && !result && posix_directory_next(folders, below, sizeof(below)))
		{
			if (snprintf(inner, sizeof(inner), "%s/%s", path, below) < (int)sizeof(inner) && is_folder(inner) &&
				holds_ark(inner))
			{
				snprintf(found, sizeof(found), "%s", inner);
				result = 1;
			}
		}
		if (folders)
			posix_directory_close(folders);
	}
	if (games)
		posix_directory_close(games);
	return result;
}

static void search(void)
{
	char on_disk[256], path[ARK_FILES_PATH_SIZE];
	const char *root = platform_data_root();

	searched = 1;
	found[0] = 0;
	found_local = 0;
	if (root && root[0] && posix_find_entry_case_insensitive(root, ARK_FILES_FOLDER, on_disk, sizeof(on_disk)) &&
		snprintf(path, sizeof(path), "%s/%s", root, on_disk) < (int)sizeof(path) && holds_ark(path))
	{
		snprintf(found, sizeof(found), "%s", path);
		found_local = 1;
	}
	else
	{
		char install[ARK_FILES_PATH_SIZE];
		int which;

		for (which = 0; !found[0] && steam_workshop_mcc_install(which, install, sizeof(install)); which++)
			search_install(install);
	}
	if (found[0])
		platform_log("ark: the player's files are in %s", found_local ? ARK_FILES_FOLDER : "MCC's install");
}

/* Halo 3's, the same way: maps_halo3, else MCC's halo3/maps */
static int halo3_searched;
static int halo3_found_local;
static char halo3_found[ARK_FILES_PATH_SIZE];

static void halo3_search(void)
{
	char on_disk[256], path[ARK_FILES_PATH_SIZE];
	const char *root = platform_data_root();

	halo3_searched = 1;
	halo3_found[0] = 0;
	halo3_found_local = 0;
	if (root && root[0] &&
		posix_find_entry_case_insensitive(root, ARK_FILES_HALO3_FOLDER, on_disk, sizeof(on_disk)) &&
		snprintf(path, sizeof(path), "%s/%s", root, on_disk) < (int)sizeof(path) && holds_halo3(path))
	{
		snprintf(halo3_found, sizeof(halo3_found), "%s", path);
		halo3_found_local = 1;
	}
	else
	{
		char install[ARK_FILES_PATH_SIZE];
		int which;

		for (which = 0; !halo3_found[0] && steam_workshop_mcc_install(which, install, sizeof(install)); which++)
		{
			if (snprintf(path, sizeof(path), "%s/%s", install, ARK_FILES_HALO3_MCC_FOLDER) < (int)sizeof(path) &&
				is_folder(path) && holds_halo3(path))
			{
				snprintf(halo3_found, sizeof(halo3_found), "%s", path);
			}
		}
	}
	if (halo3_found[0])
		platform_log("ark: the player's Halo 3 maps are in %s", halo3_found_local ? ARK_FILES_HALO3_FOLDER :
			"MCC's install");
}

int ark_files_halo3_folder(char *path, unsigned long size)
{
	if (!halo3_searched)
		halo3_search();
	if (!halo3_found[0] || strlen(halo3_found) >= size)
		return 0;
	if (path)
		snprintf(path, size, "%s", halo3_found);
	return 1;
}

int ark_files_halo3_local(void)
{
	if (!halo3_searched)
		halo3_search();
	return halo3_found_local;
}

int ark_files_folder(char *path, unsigned long size)
{
	if (!searched)
		search();
	if (!found[0] || strlen(found) >= size)
		return 0;
	if (path)
		snprintf(path, size, "%s", found);
	return 1;
}

int ark_files_local(void)
{
	if (!searched)
		search();
	return found_local;
}

#else

int ark_files_folder(char *path, unsigned long size)
{
	(void)path;
	(void)size;
	return 0;
}

int ark_files_local(void)
{
	return 0;
}

int ark_files_halo3_folder(char *path, unsigned long size)
{
	(void)path;
	(void)size;
	return 0;
}

int ark_files_halo3_local(void)
{
	return 0;
}

#endif
