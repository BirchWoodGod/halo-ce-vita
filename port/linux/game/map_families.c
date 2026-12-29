/*
MAP_FAMILIES.C

The families of maps the native builds play, by their names' suffixes, and
where each family's files are (halo_map_families.h). The names are read on
every build (the server browser names a game's map on builds that cannot
play it); the files are looked for only on the builds that play such maps
(HALO_CUSTOM_EDITION).
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "halo_map_families.h"
#include "game_assets.h"
#include "halo_join_reasons.h"
#ifdef HALO_MAP_LIST
#include "halo_map_packs.h"
#include "map_kind.h"
#endif
#include "../src/map_archive.h"
#include "../src/map_file_hash.h"
#ifdef HALO_COMPRESSED_MAPS
#include "../src/map_compressed.h"
#endif
#include "map_stock_pairs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "content_resource_map.h"
#include "content_map_header.h"

/* ---------- constants */

enum
{
	/* a map file's name, at most (the menus' and the browser's) */
	MAP_FAMILY_FILE_LENGTH = 64,
	/* the file names one family's folders hold, at most, listed once each */
	MAXIMUM_LISTED_FILES = 256,
};

/* ---------- globals */

static struct
{
	char const *suffix;
	char const *badge;
	char const *folder;
	char const *kind;
	/* the short tag on a listed game's map, what the tag stands for, and
	its color (map_family_tag) */
	char const *tag;
	char const *title;
	unsigned long color;
} const map_families[NUMBER_OF_MAP_FAMILIES] =
{
	{ "", "", GAME_ASSETS_SHOWN_XBOX, "Xbox", "XBX", "Xbox map", 0x8CCB7A },
	{ "@ce", "HALO PC", GAME_ASSETS_SHOWN_CE, "Custom Edition", "HCE", "Custom Edition map", 0x6FB2FF },
	{ "@md", "HALOMD", GAME_ASSETS_SHOWN_MD, "HaloMD", "HMD", "HaloMD map", 0xB59BFF },
	{ "@pc", "HALO PC RETAIL", GAME_ASSETS_SHOWN_PC, "Halo PC", "GBX", "Halo PC map", 0xD9B45A },
	/* (a pack's suffix and folder are its own: @cex, assets_halo/cex) */
	{ "", "MAP PACK", GAME_ASSETS_SHOWN_XBOX, "map pack", "PAK", "Map pack map", 0xE88A5A },
};

/* the names a game's map has in the game's protocol (its settings and its
advertisement), for each family past the Xbox's: a folder before the file's
name and an ending after it. A Custom Edition map's is OpenCE's
(custom_maps\<name>, since its build-145), which its clients look for in
their custom_maps folder; HaloMD's and Halo PC retail's are ChupathingyCE's
alone, named so that OpenCE's clients find no map of theirs by them and tell
their players the map is missing (their names take letters, digits, _ - .
and spaces) */
static struct
{
	char const *folder;
	char const *ending;
} const map_family_wire_names[NUMBER_OF_MAP_FAMILIES] =
{
	{ "", "" },
	{ "custom_maps\\", "" },
	{ "maps_md\\", ".md" },
	{ "maps_pc\\", ".pc" },
	/* (a pack's: maps_<pack>\<file>.<pack>, map_family_wire_name; with its
	ending, since maps_cex\<file> alone would be the retail <file> to a build
	that reads the folder off, as builds before packs do) */
	{ "", "" },
};

/* ---------- public code */

short map_family_parse(
	char const *map,
	char *file,
	long size)
{
	char const *base = map;
	char const *cursor;
	long length;
	short family;

	for (cursor = map; *cursor; cursor++)
	{
		if (*cursor == '\\' || *cursor == '/')
			base = cursor + 1;
	}
	length = (long)strlen(base);
	for (family = NUMBER_OF_MAP_FAMILIES - 1; family > _map_family_xbox; family--)
	{
		long suffix_length = (long)strlen(map_families[family].suffix);

		if (suffix_length && length > suffix_length &&
			!_stricmp(base + length - suffix_length, map_families[family].suffix))
		{
			length -= suffix_length;
			break;
		}
	}
	/* (a pack's map: <file>@<pack>) */
	if (family == _map_family_xbox)
	{
		char const *at = strrchr(base, '@');

		if (at && at > base && map_pack_id_valid(at + 1, (long)strlen(at + 1)))
		{
			family = _map_family_pack;
			length = (long)(at - base);
		}
	}
	if (file && size > 0)
		snprintf(file, (size_t)size, "%.*s", (int)length, base);
	return family;
}

/* the maps the Xbox plays, by their file names (a name past these, with no
folder or suffix, is a Halo PC map: OpenCE's hosts announce one by its file
name alone) */
static char const *const xbox_map_files[] =
{
	"beavercreek", "bloodgulch", "boardingaction", "carousel", "chillout", "damnation", "hangemhigh", "longest",
	"prisoner", "putput", "ratrace", "sidewinder", "wizard",
	"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40", "ui",
};

short map_family_parse_listed(
	char const *map,
	char *file,
	long size)
{
	short family = map_family_parse(map, file, size);
	long index;

	if (family != _map_family_xbox || !map[0] || strpbrk(map, "\\/@"))
		return family;
	for (index = 0; index < NUMBEROF(xbox_map_files); index++)
	{
		if (!_stricmp(map, xbox_map_files[index]))
			return family;
	}
	return _map_family_custom_edition;
}

boolean map_family_listed_mcc(
	char const *map,
	long version,
	boolean ce_present,
	char const *(*level_at)(long index, void *context),
	long count,
	void *context,
	char *level,
	long size)
{
	long index;

	if (!map || version < MAP_FAMILY_OPENCE_MCC_VERSION || ce_present || !level_at || !level || size <= 0 ||
		map_family_parse_listed(map, NULL, 0) != _map_family_custom_edition || strpbrk(map, "\\/@"))
	{
		return FALSE;
	}
	for (index = 0; index < count; index++)
	{
		char const *candidate = level_at(index, context);
		char const *leaf = candidate ? strrchr(candidate, '\\') : NULL;

		/* (mcc_maps\<package>\<map>: its last part the file's name) */
		if (!leaf || _strnicmp(candidate, "mcc_maps\\", 9) || _stricmp(leaf + 1, map))
			continue;
		if ((long)strlen(candidate) >= size)
			continue;
		snprintf(level, (size_t)size, "%s", candidate);
		return TRUE;
	}
	return FALSE;
}

boolean map_family_opence_unknown(
	char const *map,
	long version,
	boolean has_platform,
	boolean ce_present,
	boolean mcc_found)
{
	return map && map[0] && version >= MAP_FAMILY_OPENCE_MCC_VERSION && !has_platform && !ce_present && !mcc_found &&
		!strpbrk(map, "\\/@") && map_family_parse_listed(map, NULL, 0) == _map_family_custom_edition;
}

short map_family_missing_kind(
	boolean stock,
	boolean downloadable,
	boolean opence_unknown)
{
	if (stock)
		return _map_family_missing_stock;
	if (downloadable)
		return _map_family_missing_download;
	if (opence_unknown)
		return _map_family_missing_ask_host;
	return _map_family_missing_blocked;
}

boolean map_family_asked_host_gives_up(
	boolean asked_host,
	short advertised_family,
	boolean present,
	boolean stock,
	boolean downloadable)
{
	return asked_host && advertised_family == _map_family_custom_edition && !present && !stock && !downloadable;
}

boolean map_family_is_xbox_format(
	short family)
{
	return family == _map_family_xbox || family == _map_family_pack;
}

/* the names no pack may have: the other families' suffixes, and the Xbox's
language folders (maps_de, ...) */
static char const *const reserved_pack_ids[] = { "ce", "md", "pc", "de", "fr", "es", "it" };

boolean map_pack_id_valid(
	char const *id,
	long length)
{
	long index;

	if (!id || length < 1 || length > MAP_PACK_ID_LENGTH)
		return FALSE;
	for (index = 0; index < length; index++)
	{
		char character = id[index];

		if (!((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
			(character >= '0' && character <= '9')))
		{
			return FALSE;
		}
	}
	for (index = 0; index < (long)NUMBEROF(reserved_pack_ids); index++)
	{
		if ((long)strlen(reserved_pack_ids[index]) == length && !_strnicmp(id, reserved_pack_ids[index], (size_t)length))
			return FALSE;
	}
	return TRUE;
}

boolean map_family_pack_id(
	char const *map,
	char *pack,
	long size)
{
	char const *at;
	long index;

	if (size > 0)
		pack[0] = 0;
	if (!map || map_family_parse(map, NULL, 0) != _map_family_pack || size <= MAP_PACK_ID_LENGTH)
		return FALSE;
	at = strrchr(map, '@') + 1;
	for (index = 0; at[index]; index++)
		pack[index] = (char)(at[index] >= 'A' && at[index] <= 'Z' ? at[index] - 'A' + 'a' : at[index]);
	pack[index] = 0;
	return TRUE;
}

/* (cache_files.c's) */
char const *cache_files_map_directory(void);

boolean map_family_xbox_path(
	char const *map_name,
	char *path,
	long size)
{
	char file[MAP_FAMILY_FILE_LENGTH], pack[MAP_PACK_ID_LENGTH + 1];
	int length;

	if (size <= 0)
		return FALSE;
	if (map_family_parse(map_name, file, sizeof(file)) == _map_family_pack &&
		map_family_pack_id(map_name, pack, sizeof(pack)))
	{
#ifdef HALO_MAP_LIST
		/* (the folder that has it: a pack is not its folder's name,
		halo_map_packs.h) */
		length = map_pack_file_path(pack, file, path, size) ? (int)strlen(path) : -1;
#else
		length = snprintf(path, (size_t)size, "d:\\maps_%s\\%s.map", pack, file);
#endif
	}
#ifdef HALO_MAP_LIST
	/* (a pack's own menus, game.pack_menus: its ui.map for the game's) */
	else if (!_stricmp(map_name, "ui") && map_pack_menus())
		length = map_pack_file_path(map_pack_menus(), "ui", path, size) ? (int)strlen(path) : -1;
#endif
	else
		length = snprintf(path, (size_t)size, "%s%s.map", cache_files_map_directory(), map_name);
	if (length < 0 || length >= size)
	{
		path[0] = 0;
		return FALSE;
	}
	return TRUE;
}

char const *map_family_suffix(
	short family)
{
	return family > _map_family_xbox && family < NUMBER_OF_MAP_FAMILIES ? map_families[family].suffix : "";
}

char const *map_family_badge(
	short family)
{
	return family > _map_family_xbox && family < NUMBER_OF_MAP_FAMILIES ? map_families[family].badge : "";
}

char const *map_family_tag(
	short family)
{
	return family >= _map_family_xbox && family < NUMBER_OF_MAP_FAMILIES ? map_families[family].tag : "";
}

char const *map_family_title(
	short family)
{
	return family >= _map_family_xbox && family < NUMBER_OF_MAP_FAMILIES ? map_families[family].title : "";
}

unsigned long map_family_color(
	short family)
{
	return family >= _map_family_xbox && family < NUMBER_OF_MAP_FAMILIES ? map_families[family].color :
		MAP_FAMILY_COLOR_MCC;
}

char const *map_family_folder(
	short family)
{
	return family >= _map_family_xbox && family < NUMBER_OF_MAP_FAMILIES ? map_families[family].folder : GAME_ASSETS_SHOWN_XBOX;
}

char const *map_family_kind(
	short family)
{
	return family >= _map_family_xbox && family < NUMBER_OF_MAP_FAMILIES ? map_families[family].kind : "unknown";
}

void map_family_wire_name(
	char const *map,
	char *wire,
	long size)
{
	char file[MAP_FAMILY_FILE_LENGTH];
	short family = map_family_parse(map, file, sizeof(file));

	if (size <= 0)
		return;
	if (family == _map_family_xbox)
		snprintf(wire, (size_t)size, "%s", map);
	else if (family == _map_family_pack)
	{
		char pack[MAP_PACK_ID_LENGTH + 1];

		map_family_pack_id(map, pack, sizeof(pack));
		snprintf(wire, (size_t)size, "maps_%s\\%s.%s", pack, file, pack);
	}
	else
		snprintf(wire, (size_t)size, "%s%s%s", map_family_wire_names[family].folder, file,
			map_family_wire_names[family].ending);
}

short map_family_from_wire_name(
	char const *wire,
	char *map,
	long size)
{
	short family;

	for (family = _map_family_custom_edition; family < NUMBER_OF_MAP_FAMILIES; family++)
	{
		char const *folder = map_family_wire_names[family].folder;
		char const *ending = map_family_wire_names[family].ending;

		if (!folder[0])
			continue;
		size_t folder_length = strlen(folder);
		size_t ending_length = strlen(ending);
		size_t length = strlen(wire);
		char const *file = wire + folder_length;
		size_t file_length;

		if (length <= folder_length + ending_length || _strnicmp(wire, folder, folder_length) ||
			_stricmp(wire + length - ending_length, ending))
		{
			continue;
		}
		file_length = length - folder_length - ending_length;
		/* (a file's name alone: no folder in it, nor a family's suffix) */
		if (file_length >= MAP_FAMILY_FILE_LENGTH || memchr(file, '\\', file_length) || memchr(file, '/', file_length) ||
			memchr(file, '@', file_length))
		{
			continue;
		}
		if (size > 0)
			snprintf(map, (size_t)size, "%.*s%s", (int)file_length, file, map_families[family].suffix);
		return family;
	}
	/* (a pack's map: maps_<pack>\<file>.<pack>, read back as <file>@<pack>,
	the pack's name in lowercase as its folder's) */
	if (!_strnicmp(wire, "maps_", 5))
	{
		char const *pack = wire + 5;
		char const *separator = strchr(pack, '\\');
		char const *file = separator ? separator + 1 : NULL;
		char const *dot = file ? strrchr(file, '.') : NULL;
		long pack_length = separator ? (long)(separator - pack) : 0;
		long file_length = dot ? (long)(dot - file) : 0;

		if (dot && file_length > 0 && file_length < MAP_FAMILY_FILE_LENGTH && map_pack_id_valid(pack, pack_length) &&
			(long)strlen(dot + 1) == pack_length && !_strnicmp(dot + 1, pack, (size_t)pack_length) &&
			!memchr(file, '\\', (size_t)file_length) && !memchr(file, '/', (size_t)file_length) &&
			!memchr(file, '@', (size_t)file_length))
		{
			long index;

			if (size > 0)
			{
				snprintf(map, (size_t)size, "%.*s@", (int)file_length, file);
				for (index = 0; index < pack_length && (long)strlen(map) < size - 1; index++)
				{
					char character = pack[index];
					long length = (long)strlen(map);

					map[length] = (char)(character >= 'A' && character <= 'Z' ? character - 'A' + 'a' : character);
					map[length + 1] = 0;
				}
			}
			return _map_family_pack;
		}
	}
	if (size > 0)
		snprintf(map, (size_t)size, "%s", wire);
	return map_family_parse(wire, NULL, 0);
}

/* Halo: The Master Chief Collection's Halo CE maps are cache files of
version 13, the header of Custom Edition's with a 16-bit flags field at 0x68 */
#define MCC_CACHE_VERSION ((unsigned long)CONTENT_MAP_VERSION_MCC)

#ifdef HALO_CUSTOM_EDITION

/* ---------- constants */

enum
{
	/* a cache file's header (content_map_header.h): its version, its type
	(0 campaign, 1 multiplayer) */
	CACHE_HEADER_READ = CONTENT_MAP_TYPE_OFFSET + 4,
	CACHE_TYPE_ANY = -1,
	CACHE_TYPE_CAMPAIGN = CONTENT_MAP_TYPE_CAMPAIGN,
	CACHE_TYPE_MULTIPLAYER = CONTENT_MAP_TYPE_MULTIPLAYER,
	CUSTOM_EDITION_CACHE_VERSION = CONTENT_MAP_VERSION_CUSTOM_EDITION,
	HALO_PC_CACHE_VERSION = CONTENT_MAP_VERSION_HALO_PC,
	XBOX_CACHE_VERSION = CONTENT_MAP_VERSION_XBOX,
};

/* each family's places, in the order they are looked in: a folder (under
the maps folder, or the data root's) and the suffix its files' names have.
Each family's own folder beside maps first; then the older places, read as
they were: maps\\ce (ChupathingyCE 0.6 and 0.7.0b's Custom Edition maps, and
HaloMD's first), md_maps (their HaloMD maps), OpenCE's custom_maps (its
Custom Edition maps, since build-145), and a file named for its family in
maps itself (<name>@ce.map). The older folders are offered a move into the
new ones (platform_old_map_folders, xbox_files.c) */
struct map_family_place
{
	boolean under_maps;
	char const *folder;
	char const *suffix;
};

static struct map_family_place const custom_edition_places[] =
{
	{ FALSE, "maps_ce\\", "" },
	{ FALSE, "maps_ce\\", "@ce" },
	{ TRUE, "ce\\", "" },
	{ TRUE, "ce\\", "@ce" },
	{ FALSE, "custom_maps\\", "" },
	{ TRUE, "", "@ce" },
};

static struct map_family_place const halomd_places[] =
{
	{ FALSE, "maps_md\\", "" },
	{ FALSE, "maps_md\\", "@md" },
	{ FALSE, "md_maps\\", "" },
	{ FALSE, "md_maps\\", "@md" },
	{ TRUE, "", "@md" },
	/* (where they were first played, beside Custom Edition's) */
	{ FALSE, "maps_ce\\", "" },
	{ FALSE, "maps_ce\\", "@md" },
	{ TRUE, "ce\\", "" },
	{ TRUE, "ce\\", "@md" },
};

static struct map_family_place const halo_pc_places[] =
{
	{ FALSE, "maps_pc\\", "" },
	{ FALSE, "maps_pc\\", "@pc" },
	{ TRUE, "", "@pc" },
};

/* where Custom Edition's resource maps (bitmaps.map, sounds.map, loc.map)
and Halo PC's ui.map are, for every family past the Xbox's: Custom
Edition's maps folder, then its older places */
static struct map_family_place const resource_places[] =
{
	{ FALSE, "maps_ce\\", "" },
	{ TRUE, "ce\\", "" },
	{ FALSE, "custom_maps\\", "" },
};

/* where Halo PC retail's own resource maps (bitmaps.map, sounds.map) are,
which HaloMD's and Halo PC's maps read their stock bitmaps and sounds from
when a player has them: Halo PC's maps folder */
static struct map_family_place const halo_pc_resource_places[] =
{
	{ FALSE, "maps_pc\\", "" },
};

/* ---------- prototypes */

void platform_log(char const *format, ...);

/* ---------- private code */

static struct map_family_place const *family_places(
	short family,
	long *count)
{
	switch (family)
	{
	case _map_family_custom_edition:
		*count = NUMBEROF(custom_edition_places);
		return custom_edition_places;
	case _map_family_halomd:
		*count = NUMBEROF(halomd_places);
		return halomd_places;
	case _map_family_halo_pc:
		*count = NUMBEROF(halo_pc_places);
		return halo_pc_places;
	default:
		*count = 0;
		return NULL;
	}
}

static long family_cache_version(
	short family)
{
	if (map_family_is_xbox_format(family))
		return XBOX_CACHE_VERSION;
	return family == _map_family_custom_edition ? CUSTOM_EDITION_CACHE_VERSION : HALO_PC_CACHE_VERSION;
}

/* a place's folder, as a path ending in its separator */
static void place_folder(
	struct map_family_place const *place,
	char *path,
	long size)
{
	snprintf(path, (size_t)size, "%s%s", place->under_maps ? cache_files_map_directory() : "d:\\", place->folder);
}

/* whether a file is a cache file of a version (and of a scenario type, if
one is asked: CACHE_TYPE_ANY for any); on the desktop, a map of the version compressed with Chimera's
chimera-compress too (port/linux/src/map_compressed.h), which keeps its
header but for its version */
static boolean cache_file_is(
	char const *path,
	long version,
	long type)
{
	unsigned char header[CACHE_HEADER_READ];
	unsigned long bytes_read = 0;
	HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	struct content_map_info map;
	boolean result = FALSE;

	if (file == INVALID_HANDLE_VALUE)
		return FALSE;
	if (ReadFile(file, header, sizeof(header), &bytes_read, NULL) && bytes_read == sizeof(header))
	{
		result = content_map_probe(header, sizeof(header), &map) && (map.cache_version == (unsigned long)version
#ifdef HALO_CE_MCC_MAPS
			/* (an MCC map among Halo PC's is played as one of them:
			cache_files_windows.c's ce_map_open) */
			|| (version == HALO_PC_CACHE_VERSION && map.cache_version == MCC_CACHE_VERSION)
#endif
			) && (type == CACHE_TYPE_ANY || map.type == type);
#ifndef HALO_COMPRESSED_MAPS
		/* (a build that doesn't expand them) */
		result = result && !map.compressed;
#endif
	}
	CloseHandle(file);
	return result;
}

#ifdef HALO_MAP_LIST
/* whether a mode says a cache is for local play only (struct map_kind_mode's
header_local_only: an OpenSauce map whose header asks for something,
opensauce_maps.c); the file is read only when a mode asks */
static boolean cache_file_local_only(
	char const *path)
{
	unsigned char header[0x78];
	unsigned long bytes_read = 0;
	HANDLE file;
	boolean result = FALSE;
	struct map_kind_mode const *mode;
	long index;

	for (index = 0; (mode = map_kind_mode_get(index)) != NULL && !mode->header_local_only; index++)
		;
	if (!mode)
		return FALSE;
	file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return FALSE;
	if (ReadFile(file, header, sizeof(header), &bytes_read, NULL) && bytes_read == sizeof(header))
	{
		for (index = 0; !result && (mode = map_kind_mode_get(index)) != NULL; index++)
			result = mode->header_local_only && mode->header_local_only(header);
	}
	CloseHandle(file);
	return result;
}
#endif

/* whether a file is an MCC map's (MCC_CACHE_VERSION) */
static boolean mcc_cache_file(
	char const *path)
{
	return cache_file_is(path, (long)MCC_CACHE_VERSION, CACHE_TYPE_ANY);
}

/* whether a file in a place is a cache file of a version (cache_file_is); a
compressed map's is played from its expanded copy, which path then names
(map_compressed_file_resolve: in the save root's cache, made once) */
static boolean place_cache_file(
	char *path,
	long size,
	long version)
{
	if (!cache_file_is(path, version, CACHE_TYPE_ANY))
		return FALSE;
#ifdef HALO_COMPRESSED_MAPS
	return map_compressed_file_resolve(path, (int)size) ? TRUE : FALSE;
#else
	(void)size;
	return TRUE;
#endif
}

/* a hashed name's map (<base>_<8 hex digits>, the naming other builds use
for the maps their hosts share: port/linux/src/map_archive.h) found by its
base name: the first <base>.map in the places whose whole-file hash begins
with the name's digits. The game plays it under the hashed name, which the
host's game names it by */
static boolean hashed_name_find(
	struct map_family_place const *places,
	long count,
	char const *file,
	char *path,
	long size)
{
	static char logged[MAP_FAMILY_FILE_LENGTH + 256];
	char base[MAP_FAMILY_FILE_LENGTH];
	char line[sizeof(logged)];
	unsigned int prefix, found;
	long index;

	if (!map_archive_hashed_name(file, base, sizeof(base), &prefix))
		return FALSE;
	for (index = 0; index < count; index++)
	{
		char folder[256];

		place_folder(&places[index], folder, sizeof(folder));
		snprintf(path, (size_t)size, "%s%s%s.map", folder, base, places[index].suffix);
		if (!place_cache_file(path, size, CUSTOM_EDITION_CACHE_VERSION) || !map_file_hash_prefix(path, &found) ||
			found != prefix)
		{
			continue;
		}
		/* (said once, not at every look for it) */
		snprintf(line, sizeof(line), "%s %s", file, path);
		if (strcmp(line, logged))
		{
			snprintf(logged, sizeof(logged), "%s", line);
			platform_log("map: %s is %s (hash matches)", file, strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path);
		}
		return TRUE;
	}
	return FALSE;
}

/* the network game's map and the version of it the host plays
(map_family_set_game_version), whose file map_family_find gives */
static struct
{
	short family;
	char file[MAP_FAMILY_FILE_LENGTH];
	unsigned long version;
} map_family_game;

/* whether the map file at path is of a host's version (cache_files_map_version
on the host: since network version 29 its whole-file hash's first 32 bits,
before then its header's checksum; 0 for any). The checksum first: no file
is hashed for a host that sends it */
static boolean version_matches(
	char const *path,
	unsigned long version)
{
	unsigned char header[MAP_ARCHIVE_HEADER_SIZE];
	unsigned long bytes_read = 0;
	unsigned int checksum = 0;
	unsigned int hash_version = 0;
	HANDLE file;

	if (!version)
		return TRUE;
	file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return FALSE;
	if (ReadFile(file, header, sizeof(header), &bytes_read, NULL) && bytes_read == sizeof(header))
		checksum = map_archive_header_checksum(header);
	CloseHandle(file);
	if (map_archive_version_matches((unsigned int)version, checksum, 0))
		return TRUE;
	return map_file_hash_version(path, &hash_version) &&
		map_archive_version_matches((unsigned int)version, checksum, hash_version);
}

/* a Custom Edition map's file in a mode's folder (struct map_kind_mode's
map_path_first, looked at before Custom Edition's own places, or with last
its map_path_last, after them: SPV3's maps_spv3, an OpenSauce mod's
maps_<pack>, maps_os), of a host's version when version isn't 0 */
static boolean mode_file(
	short family,
	char const *file,
	boolean last,
	unsigned long version,
	char *path,
	long size)
{
#ifdef HALO_MAP_LIST
	struct map_kind_mode const *mode;
	long index;

	for (index = 0; family == _map_family_custom_edition && (mode = map_kind_mode_get(index)) != NULL; index++)
	{
		boolean (*map_path)(char const *, char *, long) = last ? mode->map_path_last : mode->map_path_first;

		if (map_path && map_path(file, path, size) && place_cache_file(path, size, family_cache_version(family)) &&
			version_matches(path, version))
		{
			return TRUE;
		}
	}
#else
	(void)family;
	(void)file;
	(void)last;
	(void)version;
	(void)path;
	(void)size;
#endif
	return FALSE;
}

/* the first file of a map's name in the family's places (or, for a Custom
Edition map's hashed name, its base's whose hash is the name's) */
static boolean place_file(
	short family,
	char const *file,
	char *path,
	long size)
{
	long count, index;
	struct map_family_place const *places = family_places(family, &count);
	/* (a mode's maps first: in SPV3 mode, maps_spv3\<file>.yelo, spv3_mode.c;
	with an OpenSauce mod's menus, maps_<pack>\<file>.yelo, opensauce_maps.c) */
	if (mode_file(family, file, FALSE, 0, path, size))
		return TRUE;
	for (index = 0; index < count; index++)
	{
		char folder[256];

		place_folder(&places[index], folder, sizeof(folder));
		snprintf(path, (size_t)size, "%s%s%s.map", folder, file, places[index].suffix);
		if (place_cache_file(path, size, family_cache_version(family)))
			return TRUE;
	}
	/* (then a mode's after Custom Edition's own places, so none of theirs
	changes: any OpenSauce map's, maps_os\<file>.yelo, opensauce_maps.c) */
	return mode_file(family, file, TRUE, 0, path, size);
}

boolean map_family_find_mcc(
	short family,
	char const *file,
	char *path,
	long size)
{
	long count, index;
	struct map_family_place const *places;

	if (family == _map_family_xbox || family == _map_family_pack)
		return FALSE;
	places = family_places(family, &count);
	for (index = 0; index < count; index++)
	{
		char folder[256];

		place_folder(&places[index], folder, sizeof(folder));
		snprintf(path, (size_t)size, "%s%s%s.map", folder, file, places[index].suffix);
		if (mcc_cache_file(path))
			return TRUE;
	}
	return FALSE;
}

static boolean find_any(
	short family,
	char const *file,
	char *path,
	long size)
{
	long count;
	struct map_family_place const *places = family_places(family, &count);

	if (place_file(family, file, path, size))
		return TRUE;
	/* (a Custom Edition map by a hashed name another build's host gave it:
	its base name's file, in the same places, if its hash is the name's) */
	if (family == _map_family_custom_edition && hashed_name_find(places, count, file, path, size))
		return TRUE;
	/* (one of Halo PC's own maps, which a Custom Edition game names
	custom_maps\<name> whichever edition its host has: the Halo PC file will
	do for presence; whether it is the host's version is find_version's) */
	if (family == _map_family_custom_edition && map_archive_stock_name(file) == MAP_ARCHIVE_STOCK_MAP)
		return find_any(_map_family_halo_pc, file, path, size);
	path[0] = 0;
	return FALSE;
}

/* a stock map's file of the host's version in the other edition's places, or
checked to be the same as it (map_stock_pairs): the player's file of either
edition whose version is the host's, or is the pair of it */
static boolean stock_find(
	char const *file,
	unsigned long version,
	char *path,
	long size)
{
	short edition;
	long pair;

	for (edition = _map_family_custom_edition; edition <= _map_family_halo_pc; edition += _map_family_halo_pc - _map_family_custom_edition)
	{
		long count, index;
		struct map_family_place const *places = family_places(edition, &count);

		for (index = 0; index < count; index++)
		{
			char folder[256];
			unsigned int local;

			place_folder(&places[index], folder, sizeof(folder));
			snprintf(path, (size_t)size, "%s%s%s.map", folder, file, places[index].suffix);
			if (!place_cache_file(path, size, family_cache_version(edition)))
				continue;
			if (version_matches(path, version))
				return TRUE;
			if (!map_file_hash_version(path, &local))
				continue;
			for (pair = 0; map_stock_pairs[pair].file; pair++)
			{
				unsigned long here = edition == _map_family_halo_pc ? map_stock_pairs[pair].halo_pc_version :
					map_stock_pairs[pair].custom_edition_version;
				unsigned long there = edition == _map_family_halo_pc ? map_stock_pairs[pair].custom_edition_version :
					map_stock_pairs[pair].halo_pc_version;

				if (!_stricmp(file, map_stock_pairs[pair].file) && local == here && (version & 0xffffffffUL) == there)
					return TRUE;
			}
		}
	}
	path[0] = 0;
	return FALSE;
}

static boolean find_version(
	short family,
	char const *file,
	unsigned long version,
	char *path,
	long size)
{
	long count, index;
	struct map_family_place const *places = family_places(family, &count);

	/* (a mode's file first and last, as place_file looks: an SPV3 mission
	hosted for co-op is its maps_spv3 file on the host, and its own client
	and a joining player's look for the same) */
	if (mode_file(family, file, FALSE, version, path, size))
		return TRUE;
	for (index = 0; index < count; index++)
	{
		char folder[256];

		place_folder(&places[index], folder, sizeof(folder));
		snprintf(path, (size_t)size, "%s%s%s.map", folder, file, places[index].suffix);
		if (place_cache_file(path, size, family_cache_version(family)) && version_matches(path, version))
			return TRUE;
	}
	if (mode_file(family, file, TRUE, version, path, size))
		return TRUE;
	if (family == _map_family_custom_edition)
	{
		/* (another version of the map beside the one of its name, named
		for its hash: <file>_<8 hex digits>.map, the version's, as a
		download beside it is named: map_download.c) */
		for (index = 0; index < count; index++)
		{
			char folder[256];

			place_folder(&places[index], folder, sizeof(folder));
			snprintf(path, (size_t)size, "%s%s_%08lx%s.map", folder, file, version & 0xffffffffUL,
				places[index].suffix);
			if (place_cache_file(path, size, CUSTOM_EDITION_CACHE_VERSION) && version_matches(path, version))
				return TRUE;
		}
		/* (a hashed name an older host gave the map: its base's file) */
		if (hashed_name_find(places, count, file, path, size) && version_matches(path, version))
			return TRUE;
		/* (one of Halo PC's own maps: the host's edition of it may be the
		Halo PC file, or the other edition's file that is checked to play
		the same: map_stock_pairs) */
		if (map_archive_stock_name(file) == MAP_ARCHIVE_STOCK_MAP && stock_find(file, version, path, size))
			return TRUE;
	}
	path[0] = 0;
	return FALSE;
}

/* a map file's name a map can be found by: no folder in it */
static boolean file_name_valid(
	char const *file)
{
	return file[0] && strlen(file) < MAP_FAMILY_FILE_LENGTH && !strchr(file, '\\') && !strchr(file, '/') &&
		!strchr(file, ':');
}

/* what a resource map is, as map_family_resources_ready finds it */
enum
{
	_resource_map_ready,
	_resource_map_missing,
	/* not a resource map of its kind (its type, its table) */
	_resource_map_unreadable,
	/* Halo PC retail's own (its resources not named as Custom Edition's) */
	_resource_map_halo_pc,
};

/* whether a resource map's paths (size bytes) name one resource ending with
ending: Custom Edition's bitmaps.map names each bitmap's pixels
<path>__pixels and its sounds.map each sound's <path>__permutations, where
Halo PC retail's name them <path>_0 and <path>__0__0 */
static boolean resource_paths_end_with(
	char const *paths,
	unsigned long size,
	char const *ending)
{
	size_t ending_length = strlen(ending);
	unsigned long start = 0, at;

	for (at = 0; at < size; at++)
	{
		if (paths[at])
			continue;
		if (at - start >= ending_length && !memcmp(paths + at - ending_length, ending, ending_length))
			return TRUE;
		start = at + 1;
	}
	return FALSE;
}

/* a resource map (type: 1 bitmaps, 2 sounds, 3 strings and fonts) at path:
its header (its type, its paths' and its table's offsets, how many
resources), its table in the file, and its paths those of Custom Edition's */
static short resource_map_state(
	char const *path,
	unsigned long type,
	char const *ending)
{
	unsigned char header_bytes[CONTENT_RESOURCE_HEADER_SIZE];
	struct content_resource_header header;
	unsigned long bytes_read = 0, file_size;
	short state = _resource_map_unreadable;
	HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

	if (file == INVALID_HANDLE_VALUE)
		return _resource_map_missing;
	file_size = GetFileSize(file, NULL);
	memset(&header, 0, sizeof(header));
	if (file_size != INVALID_FILE_SIZE && ReadFile(file, header_bytes, sizeof(header_bytes), &bytes_read, NULL) &&
		bytes_read == sizeof(header_bytes))
	{
		content_resource_header_read(header_bytes, &header);
	}
	if (header.type == type && header.count && header.count <= 0x10000 &&
		header.paths_offset >= CONTENT_RESOURCE_HEADER_SIZE && content_resource_header_within(&header, file_size))
	{
		unsigned long paths_size = header.table_offset - header.paths_offset;
		char *paths;

		state = _resource_map_ready;
		/* (no more than 4 MB of paths: Custom Edition's are under 100 KB) */
		if (ending && paths_size && paths_size <= 0x400000 && (paths = malloc(paths_size)) != NULL)
		{
			bytes_read = 0;
			if (SetFilePointer(file, (long)header.paths_offset, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER ||
				!ReadFile(file, paths, paths_size, &bytes_read, NULL) || bytes_read != paths_size)
			{
				state = _resource_map_unreadable;
			}
			else if (!resource_paths_end_with(paths, paths_size, ending))
				state = _resource_map_halo_pc;
			free(paths);
		}
		else if (ending)
			state = _resource_map_unreadable;
	}
	CloseHandle(file);
	return state;
}

/* a resource map's path (as the game names it) as the host names it, after
separator, into text */
static void resource_host_path(
	char const *path,
	char *text,
	size_t size,
	char const *separator)
{
	/* (a console names its paths as the game does: HALO_CONSOLE_PLAYERS is
	every console port's, console_build.py) */
#if !defined(HALO_CONSOLE) && !defined(HALO_CONSOLE_PLAYERS)
	void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
	char host[256];

	platform_translate_path(path, host, sizeof(host));
	snprintf(text, size, "%s%s", separator, host);
#else
	snprintf(text, size, "%s%s", separator, path);
#endif
}

/* ---------- public code */

long map_family_cache_version(
	short family)
{
	return family_cache_version(family);
}

boolean map_family_resource(
	char const *name,
	char *path,
	long size)
{
	long index;

#ifdef HALO_MAP_LIST
	/* (a mode's own: in SPV3 mode, maps_spv3\bitmaps.map and the rest, which
	its maps' resources are offsets into, spv3_mode.c; with an OpenSauce
	mod's menus, its own, opensauce_maps.c) */
	{
		struct map_kind_mode const *mode;

		for (index = 0; (mode = map_kind_mode_get(index)) != NULL; index++)
		{
			if (mode->resource_path && mode->resource_path(name, path, size))
				return TRUE;
		}
	}
#endif
	for (index = 0; index < NUMBEROF(resource_places); index++)
	{
		char folder[256];
		HANDLE file;

		place_folder(&resource_places[index], folder, sizeof(folder));
		snprintf(path, (size_t)size, "%s%s.map", folder, name);
		file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		if (file != INVALID_HANDLE_VALUE)
		{
			CloseHandle(file);
			return TRUE;
		}
	}
	/* (where it goes: the first place) */
	snprintf(path, (size_t)size, "d:\\%s%s.map", resource_places[0].folder, name);
	return FALSE;
}

boolean map_family_halo_pc_resource(
	char const *name,
	char *path,
	long size)
{
	long index;

	for (index = 0; index < NUMBEROF(halo_pc_resource_places); index++)
	{
		char folder[256];
		HANDLE file;

		place_folder(&halo_pc_resource_places[index], folder, sizeof(folder));
		snprintf(path, (size_t)size, "%s%s.map", folder, name);
		file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		if (file != INVALID_HANDLE_VALUE)
		{
			CloseHandle(file);
			return TRUE;
		}
	}
	snprintf(path, (size_t)size, "d:\\%s%s.map", halo_pc_resource_places[0].folder, name);
	return FALSE;
}

boolean map_family_resources_ready(
	char *message,
	long size)
{
	static char const *const names[] = { "bitmaps", "sounds", "loc" };
	static char const *const endings[] = { "__pixels", "__permutations", NULL };
	static char const *const states[] = { "Custom Edition's", "missing", "not a resource map of its kind",
		"Halo PC's own, not Custom Edition's" };
	/* (the last answer, and the files it was of: each one's path and size) */
	static boolean answered, ready;
	static char last_paths[NUMBEROF(names)][256];
	static unsigned long last_sizes[NUMBEROF(names)];
	char paths[NUMBEROF(names)][256];
	unsigned long sizes[NUMBEROF(names)];
	short index;
	boolean changed = !answered;

	for (index = 0; index < (short)NUMBEROF(names); index++)
	{
		sizes[index] = 0;
		if (map_family_resource(names[index], paths[index], sizeof(paths[index])))
		{
			HANDLE file = CreateFileA(paths[index], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
				NULL);

			if (file != INVALID_HANDLE_VALUE)
			{
				sizes[index] = GetFileSize(file, NULL);
				CloseHandle(file);
			}
		}
		else
			paths[index][0] = 0;
		changed |= strcmp(paths[index], last_paths[index]) || sizes[index] != last_sizes[index];
	}
	if (changed)
	{
		short states_found[NUMBEROF(names)];

		ready = TRUE;
		for (index = 0; index < (short)NUMBEROF(names); index++)
		{
			states_found[index] = paths[index][0] ?
				resource_map_state(paths[index], (unsigned long)index + 1, endings[index]) : _resource_map_missing;
			ready &= states_found[index] == _resource_map_ready;
			memcpy(last_paths[index], paths[index], sizeof(paths[index]));
			last_sizes[index] = sizes[index];
		}
		answered = TRUE;
		/* (the file found, or every place looked at, as the host names them) */
		for (index = 0; index < (short)NUMBEROF(names); index++)
		{
			char looked[800];
			long place;

			looked[0] = 0;
			for (place = 0; place < NUMBEROF(resource_places); place++)
			{
				char folder[256], at[256];
				size_t length = strlen(looked);

				if (paths[index][0])
					snprintf(at, sizeof(at), "%s", paths[index]);
				else
				{
					place_folder(&resource_places[place], folder, sizeof(folder));
					snprintf(at, sizeof(at), "%s%s.map", folder, names[index]);
				}
				resource_host_path(at, looked + length, sizeof(looked) - length, length ? ", " : "");
				if (paths[index][0])
					break;
			}
			if (paths[index][0])
				platform_log("Custom Edition resource maps: %s.map is %s: %s", names[index], states[states_found[index]],
					looked);
			else
				platform_log("Custom Edition resource maps: %s.map is missing: looked in %s", names[index], looked);
		}
		if (!ready)
			platform_log("Custom Edition resource maps: Custom Edition, HaloMD and Halo PC maps can't be played "
				"until bitmaps.map, sounds.map and loc.map from Custom Edition are in " GAME_ASSETS_SHOWN_CE);
	}
	if (!ready && message && size > 0)
	{
		snprintf(message, (size_t)size, "%s %s", MAP_REASON_CE_RESOURCES,
#if defined(HALO_CONSOLE) || defined(HALO_CONSOLE_PLAYERS) || defined(HALO_ANDROID) || defined(HALO_IOS) || \
	defined(HALO_SERVER)
			MAP_REASON_CE_RESOURCES_COPY
#else
			MAP_REASON_CE_RESOURCES_SETUP
#endif
		);
	}
	return ready;
}

long map_family_stock_need(
	char const *file,
	unsigned long version,
	char *first,
	long first_size,
	char *second,
	long second_size,
	char *blocker,
	long blocker_size)
{
	short edition;
	boolean held[NUMBER_OF_MAP_FAMILIES] = { FALSE };
	char display[MAP_FAMILY_FILE_LENGTH], shown[MAP_FAMILY_FILE_LENGTH + 48];
	long needed = _map_family_xbox;

	map_archive_display_name(file, display, (int)sizeof(display));
	for (edition = _map_family_custom_edition; edition <= _map_family_halo_pc; edition += _map_family_halo_pc - _map_family_custom_edition)
	{
		char path[256];

		held[edition] = place_file(edition, display, path, sizeof(path));
	}
	/* (a file of one edition that is not the host's: the host plays the other) */
	if (version && held[_map_family_halo_pc] && !held[_map_family_custom_edition])
		needed = _map_family_custom_edition;
	else if (version && held[_map_family_custom_edition] && !held[_map_family_halo_pc])
		needed = _map_family_halo_pc;
	if (needed == _map_family_custom_edition)
	{
		snprintf(first, (size_t)first_size, "This game needs the Custom Edition %s.map.", display);
		snprintf(second, (size_t)second_size, "Copy it from the Custom Edition installer\ninto " GAME_ASSETS_SHOWN_CE ", then join again.");
		snprintf(shown, sizeof(shown), GAME_ASSETS_SHOWN_CE "/%s.map", display);
		snprintf(blocker, (size_t)blocker_size, JOIN_REASON_MAP_MISSING, shown);
	}
	else if (needed == _map_family_halo_pc)
	{
		snprintf(first, (size_t)first_size, "This game needs the Halo PC %s.map.", display);
		snprintf(second, (size_t)second_size, "Copy it from your Halo PC install\ninto " GAME_ASSETS_SHOWN_PC ", then join again.");
		snprintf(shown, sizeof(shown), GAME_ASSETS_SHOWN_PC "/%s.map", display);
		snprintf(blocker, (size_t)blocker_size, JOIN_REASON_MAP_MISSING, shown);
	}
	else
	{
		snprintf(first, (size_t)first_size, "%s.map comes with Halo PC.", display);
		snprintf(second, (size_t)second_size, "Copy it into " GAME_ASSETS_SHOWN_PC " or " GAME_ASSETS_SHOWN_CE ",\nthen join again.");
		snprintf(shown, sizeof(shown), "%s.map", display);
		snprintf(blocker, (size_t)blocker_size, JOIN_REASON_MAP_FROM_HALO_PC, shown);
	}
	return needed;
}

boolean map_family_find(
	short family,
	char const *file,
	char *path,
	long size)
{
	if (!file_name_valid(file))
		return FALSE;
	/* (the network game's map: the file of the host's version, if there is
	one; any other is found as before, and cache_files_map_present has told
	the player it is not the host's) */
	if (map_family_game.version && map_family_game.family == family && !_stricmp(map_family_game.file, file) &&
		find_version(family, file, map_family_game.version, path, size))
	{
		return TRUE;
	}
	return find_any(family, file, path, size);
}

boolean map_family_find_version(
	short family,
	char const *file,
	unsigned long version,
	char *path,
	long size)
{
	if (!file_name_valid(file))
		return FALSE;
	return version ? find_version(family, file, version, path, size) : find_any(family, file, path, size);
}

void map_family_set_game_version(
	char const *map,
	unsigned long version)
{
	char file[MAP_FAMILY_FILE_LENGTH];
	short family = map_family_parse(map ? map : "", file, sizeof(file));

	if (!map || family == _map_family_xbox || !version)
	{
		map_family_game.version = 0;
		return;
	}
	map_family_game.family = family;
	snprintf(map_family_game.file, sizeof(map_family_game.file), "%s", file);
	map_family_game.version = version;
}

/* every map of a scenario type of a family in its folders of a cache
version (the family's own, or MCC's) */
static void list_files(
	short family,
	long version,
	long type,
	void (*found)(char const *file, void *context),
	void *context)
{
#ifdef HALO_CONSOLE_TRANSIENT_TABLES
	/* (a console's: from the heap while it lists, not 16 KB held for good) */
	char (*listed)[MAP_FAMILY_FILE_LENGTH] = malloc(MAXIMUM_LISTED_FILES * sizeof(*listed));
#else
	static char listed[MAXIMUM_LISTED_FILES][MAP_FAMILY_FILE_LENGTH];
#endif
	long listed_count = 0;
	struct map_family_place const *places;
	long count, index;

#ifdef HALO_CONSOLE_TRANSIENT_TABLES
	if (!listed)
		return;
#endif
	places = family_places(family, &count);
	for (index = 0; index < count; index++)
	{
		char folder[256], pattern[288];
		WIN32_FIND_DATAA data;
		HANDLE find;
		size_t suffix_length = strlen(places[index].suffix);

		place_folder(&places[index], folder, sizeof(folder));
		snprintf(pattern, sizeof(pattern), "%s*.map", folder);
		find = FindFirstFileA(pattern, &data);
		if (find == INVALID_HANDLE_VALUE)
			continue;
		do
		{
			char file[MAP_FAMILY_FILE_LENGTH], path[384];
			size_t length = strlen(data.cFileName);
			long other;

			/* (<file><suffix>.map, its file's name not empty, and in a
			place without a suffix not one named for a family: that is
			another place's) */
			if (length < 4 + suffix_length + 1 || _stricmp(data.cFileName + length - 4, ".map"))
				continue;
			length -= 4;
			if (suffix_length && _strnicmp(data.cFileName + length - suffix_length, places[index].suffix, suffix_length))
				continue;
			length -= suffix_length;
			if (length >= MAP_FAMILY_FILE_LENGTH)
				continue;
			snprintf(file, sizeof(file), "%.*s", (int)length, data.cFileName);
			if (!suffix_length && map_family_parse(file, NULL, 0) != _map_family_xbox)
				continue;
			for (other = 0; other < listed_count && _stricmp(listed[other], file); other++)
				;
			if (other < listed_count || listed_count >= MAXIMUM_LISTED_FILES)
				continue;
			snprintf(path, sizeof(path), "%s%s", folder, data.cFileName);
			if (!cache_file_is(path, version, type))
				continue;
#ifdef HALO_MAP_LIST
			/* (a map that needs OpenSauce's memory upgrades, which only
			this game reads: never in the lists games are hosted from, for
			now; Load Level lists the campaigns) */
			if (type != CACHE_TYPE_CAMPAIGN && cache_file_local_only(path))
				continue;
#endif
			snprintf(listed[listed_count++], MAP_FAMILY_FILE_LENGTH, "%s", file);
			found(file, context);
		}
		while (FindNextFileA(find, &data));
		CloseHandle(find);
	}
#ifdef HALO_MAP_LIST
	/* (and the campaigns in a mode's folder, <file>.yelo or .map: maps_os,
	OpenSauce's, in the campaign's lists only, for now; opensauce_maps.c) */
	if (family == _map_family_custom_edition && version == family_cache_version(family) &&
		type == CACHE_TYPE_CAMPAIGN)
	{
		struct map_kind_mode const *mode;
		long mode_index;

		for (mode_index = 0; (mode = map_kind_mode_get(mode_index)) != NULL; mode_index++)
		{
			if (!mode->campaign_folder || !mode->map_path_last)
				continue;
			for (index = 0; index < 2; index++)
			{
				WIN32_FIND_DATAA data;
				char pattern[128];
				HANDLE find;
				size_t ending = index ? 4 : 5;

				snprintf(pattern, sizeof(pattern), "d:\\%s\\*%s", mode->campaign_folder, index ? ".map" : ".yelo");
				find = FindFirstFileA(pattern, &data);
				if (find == INVALID_HANDLE_VALUE)
					continue;
				do
				{
					char file[MAP_FAMILY_FILE_LENGTH], path[384];
					size_t length = strlen(data.cFileName);
					long other;

					if (length <= ending || length - ending >= MAP_FAMILY_FILE_LENGTH ||
						_stricmp(data.cFileName + length - ending, index ? ".map" : ".yelo"))
					{
						continue;
					}
					snprintf(file, sizeof(file), "%.*s", (int)(length - ending), data.cFileName);
					for (other = 0; other < listed_count && _stricmp(listed[other], file); other++)
						;
					if (other < listed_count || listed_count >= MAXIMUM_LISTED_FILES ||
						!mode->map_path_last(file, path, sizeof(path)) ||
						_stricmp(path + strlen(path) - ending, data.cFileName + length - ending) ||
						!cache_file_is(path, version, type))
					{
						continue;
					}
					snprintf(listed[listed_count++], MAP_FAMILY_FILE_LENGTH, "%s", file);
					found(file, context);
				}
				while (FindNextFileA(find, &data));
				CloseHandle(find);
			}
		}
	}
#endif
#ifdef HALO_CONSOLE_TRANSIENT_TABLES
	free(listed);
#endif
}

void map_family_list(
	short family,
	void (*found)(char const *file, void *context),
	void *context)
{
	list_files(family, family_cache_version(family), CACHE_TYPE_MULTIPLAYER, found, context);
}

void map_family_list_campaign(
	short family,
	void (*found)(char const *file, void *context),
	void *context)
{
	list_files(family, family_cache_version(family), CACHE_TYPE_CAMPAIGN, found, context);
}

void map_family_list_mcc(
	short family,
	void (*found)(char const *file, void *context),
	void *context)
{
	if (family == _map_family_custom_edition || family == _map_family_halo_pc)
		list_files(family, (long)MCC_CACHE_VERSION, CACHE_TYPE_MULTIPLAYER, found, context);
}

#elif defined(HALO_GAME_BROWSER)

/* (the game list without Custom Edition and Halo PC maps, a console's: one
of Halo PC's own maps is never here, nor a version of one) */
long map_family_stock_need(
	char const *file,
	unsigned long version,
	char *first,
	long first_size,
	char *second,
	long second_size,
	char *blocker,
	long blocker_size)
{
	char display[MAP_FAMILY_FILE_LENGTH];

	(void)version;
	map_archive_display_name(file, display, (int)sizeof(display));
	snprintf(first, (size_t)first_size, "%s.map comes with Halo PC.", display);
	snprintf(second, (size_t)second_size, "This build plays the Xbox's maps:\nHalo PC's maps can't be joined here.");
	snprintf(blocker, (size_t)blocker_size, JOIN_REASON_MAP_MISSING, display);
	return _map_family_xbox;
}

boolean map_family_find_version(
	short family,
	char const *file,
	unsigned long version,
	char *path,
	long size)
{
	(void)family;
	(void)file;
	(void)version;
	(void)path;
	(void)size;
	return FALSE;
}

#endif

/* ---------- downloaded maps

Maps that came from elsewhere than the player's own disc or folders (a map
download, once there is one) are played as any other, but their scripts are
held to tighter rules (hs.c, hs_scenario_functions_check): they may not call
what changes the player's settings or other players' games, nor set the
globals that outlive the map. A map is downloaded if the downloader marked
it so (map_downloaded_remember: Custom Edition maps from the community map
repositories, port/linux/src/map_download.c, listed in
maps_ce/downloaded_maps.txt for the next runs), or if game.downloaded_maps
names it (or is "*", every map). */

enum
{
#ifdef HALO_XBOX_CONSOLE
	/* (the console downloads none: only a game.downloaded_maps' names) */
	MAXIMUM_DOWNLOADED_MAPS = 8,
#else
	MAXIMUM_DOWNLOADED_MAPS = 512,
#endif
	DOWNLOADED_MAP_NAME_LENGTH = 64,
};

/* the maps the downloader put in maps_ce, one name a line (map_download.c):
they stay downloaded maps when the game starts again */
#define DOWNLOADED_MAPS_LIST "d:\\maps_ce\\downloaded_maps.txt"

static char map_downloaded_names[MAXIMUM_DOWNLOADED_MAPS][DOWNLOADED_MAP_NAME_LENGTH];
static long map_downloaded_count;
static boolean map_downloaded_list_read;

const char *config_string(const char *name);

/* (a name compared as the game names maps: its file's, any case) */
static boolean map_downloaded_name_is(
	char const *name,
	long length,
	char const *map_name)
{
	char const *stripped = strrchr(map_name, '\\');

	stripped = stripped ? stripped + 1 : map_name;
	return length > 0 && (long)strlen(stripped) == length && !_strnicmp(name, stripped, length);
}

/* the list of the maps the downloader put in maps_ce, read once */
static void map_downloaded_read_list(
	void)
{
#ifdef HALO_XBOX_CONSOLE
	/* (the console downloads no maps: no list, and no 32 KB to read one in) */
	map_downloaded_list_read = TRUE;
}
#else
	static char text[MAXIMUM_DOWNLOADED_MAPS * DOWNLOADED_MAP_NAME_LENGTH];
	unsigned long bytes_read = 0;
	HANDLE file;
	char *line;

	if (map_downloaded_list_read)
		return;
	map_downloaded_list_read = TRUE;
	file = CreateFileA(DOWNLOADED_MAPS_LIST, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return;
	if (!ReadFile(file, text, sizeof(text) - 1, &bytes_read, NULL))
		bytes_read = 0;
	CloseHandle(file);
	text[bytes_read] = 0;
	for (line = text; *line;)
	{
		size_t length = strcspn(line, "\r\n");
		char name[DOWNLOADED_MAP_NAME_LENGTH];

		if (length && length < sizeof(name))
		{
			snprintf(name, sizeof(name), "%.*s", (int)length, line);
			map_downloaded_mark(name);
		}
		line += length;
		line += strspn(line, "\r\n");
	}
}
#endif

void map_downloaded_remember(
	char const *map_name)
{
	unsigned long written = 0;
	char line[DOWNLOADED_MAP_NAME_LENGTH + 2];
	HANDLE file;

	if (!map_name || !*map_name || strlen(map_name) >= DOWNLOADED_MAP_NAME_LENGTH)
		return;
	map_downloaded_read_list();
	if (map_is_downloaded(map_name))
		return;
	map_downloaded_mark(map_name);
	file = CreateFileA(DOWNLOADED_MAPS_LIST, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return;
	SetFilePointer(file, 0, NULL, FILE_END);
	snprintf(line, sizeof(line), "%s\n", map_name);
	WriteFile(file, line, (unsigned long)strlen(line), &written, NULL);
	CloseHandle(file);
}

void map_downloaded_mark(
	char const *map_name)
{
	long index;

	map_downloaded_read_list();
	if (!map_name || !*map_name || map_is_downloaded(map_name))
		return;
	index = map_downloaded_count < MAXIMUM_DOWNLOADED_MAPS ? map_downloaded_count++ : MAXIMUM_DOWNLOADED_MAPS - 1;
	snprintf(map_downloaded_names[index], DOWNLOADED_MAP_NAME_LENGTH, "%s", map_name);
}

boolean map_is_downloaded(
	char const *map_name)
{
	char const *setting = config_string("game.downloaded_maps");
	long index;

	if (!map_name || !*map_name)
		return FALSE;
	map_downloaded_read_list();
	for (index = 0; index < map_downloaded_count; index++)
	{
		if (map_downloaded_name_is(map_downloaded_names[index], (long)strlen(map_downloaded_names[index]), map_name))
			return TRUE;
	}
	/* (game.downloaded_maps: names separated by commas or spaces, or "*") */
	while (setting && *setting)
	{
		long length = (long)strcspn(setting, ", ");

		if ((length == 1 && *setting == '*') || map_downloaded_name_is(setting, length, map_name))
			return TRUE;
		setting += length;
		setting += strspn(setting, ", ");
	}
	return FALSE;
}
