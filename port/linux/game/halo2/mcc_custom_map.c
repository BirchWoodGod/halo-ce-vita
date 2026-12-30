/*
MCC_CUSTOM_MAP.C

(port) What a Halo 2 or Halo 3 map file is: stock, or custom with its
package (mcc_custom_map.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "mcc_custom_map.h"
#include "../content_sha256.h"
#include "../../src/mcc_json.h" /* port: our own JSON lookups, json_reader.h */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* (a map file may be past 2 GB: Windows' long is 32 bits) */
#ifdef _WIN32
long long __cdecl _ftelli64(FILE *file);
int __cdecl _fseeki64(FILE *file, long long offset, int origin);
#define file_tell(file) _ftelli64(file)
#define file_seek(file, offset, origin) _fseeki64((file), (offset), (origin))
#else
#define file_tell(file) ((long long)ftell(file))
#define file_seek(file, offset, origin) fseek((file), (offset), (origin))
#endif

/* (the C library's own files: these are host paths, never the game's
d:\ paths that the port's fopen takes - h2_port.h, halo_linux_prefix.h) */
#undef fopen

/* (the game units build in strict C, which hides these: their own
prototypes, as h2_font.c's; Windows' realpath is h2_port.h's _fullpath) */
#if !defined(_WIN32)
#include <sys/types.h>
char *realpath(char const *path, char *resolved);
ssize_t readlink(char const *path, char *buffer, size_t size);
unsigned long long strtoull(char const *string, char **end, int base);
#endif

/* (posix_files.c and the Windows platform's) */
void *posix_directory_open(const char *path);
int posix_directory_next(void *directory, char *name, unsigned long name_size);
void posix_directory_close(void *directory);

/* ---------- the stock maps */

static char const *const mcc_custom_map_halo2_stock[] =
{
	/* (multiplayer: the Xbox's and MCC's) */
	"ascension", "backwash", "beavercreek", "burial_mounds", "coagulation", "colossus", "containment", "cyclotron",
	"deltatap", "derelict", "dune", "elongation", "foundation", "gemini", "headlong", "highplains", "lockout",
	"midship", "needle", "street_sweeper", "triplicate", "turf", "warlock", "waterworks", "zanzibar",
	/* (the campaign, the menus and the shared maps) */
	"00a_introduction", "01a_tutorial", "01b_spacestation", "03a_oldmombasa", "03b_newmombasa", "04a_gasgiant",
	"04b_floodlab", "05a_deltaapproach", "05b_deltatowers", "06a_sentinelwalls", "06b_floodzone", "07a_highcharity",
	"07b_forerunnership", "08a_deltacliffs", "08b_deltacontrol", "mainmenu", "shared", "single_player_shared",
};

static char const *const mcc_custom_map_halo3_stock[] =
{
	/* (multiplayer: the disc's eleven, the map packs' sixteen) */
	"construct", "riverworld", "deadlock", "guardian", "isolation", "salvation", "shrine", "snowbound", "zanzibar",
	"chill", "cyberdyne", "armory", "bunkerworld", "chillout", "descent", "docks", "fortress", "ghosttown", "lockout",
	"midship", "sandbox", "sidewinder", "spacecamp", "warehouse", "s3d_edge", "s3d_turf", "s3d_waterfall",
	/* (the campaign, the menus and the shared maps) */
	"005_intro", "010_jungle", "020_base", "030_outskirts", "040_voi", "050_floodvoi", "070_waste", "100_citadel",
	"110_hc", "120_halo", "130_epilogue", "mainmenu", "shared", "campaign",
	/* (ODST's, played in the same mode) */
	"c100", "c200", "h100", "l200", "l300", "sc100", "sc110", "sc120", "sc130", "sc140", "sc150",
};

static char lower(char c)
{
	return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

static int same_letters(char const *a, char const *b)
{
	while (*a && *b && lower(*a) == lower(*b))
	{
		a++;
		b++;
	}
	return !*a && !*b;
}

int mcc_custom_map_stock(int title, char const *stem)
{
	char const *const *list = title == 3 ? mcc_custom_map_halo3_stock : mcc_custom_map_halo2_stock;
	size_t count = title == 3 ? sizeof(mcc_custom_map_halo3_stock) / sizeof(*mcc_custom_map_halo3_stock) :
		sizeof(mcc_custom_map_halo2_stock) / sizeof(*mcc_custom_map_halo2_stock);
	size_t index;

	if ((title != 2 && title != 3) || !stem || !stem[0])
		return 0;
	for (index = 0; index < count; index++)
	{
		if (same_letters(stem, list[index]))
			return 1;
	}
	return 0;
}

/* ---------- names and paths */

/* a plain file name: not empty, no separator, colon, wildcard, quote or
control character, not only dots, not ending in a dot or a space */
static int plain_name(char const *name, size_t length)
{
	size_t index;
	int dots = 1;

	if (!length || name[0] == ' ' || name[length - 1] == '.' || name[length - 1] == ' ')
		return 0;
	for (index = 0; index < length; index++)
	{
		unsigned char c = (unsigned char)name[index];

		if (c < 0x20 || c == 0x7F || strchr("/\\:*?\"<>|", c))
			return 0;
		if (c != '.')
			dots = 0;
	}
	return !dots;
}

/* a package-relative path made of plain names (/ or \ between them), never
absolute, never "..": / separators into out (size bytes); 0 if not one */
static int relative_path(char const *path, char *out, size_t size)
{
	char const *start = path, *c;

	if (!path || !path[0] || strlen(path) >= size || path[0] == '/' || path[0] == '\\')
		return 0;
	for (c = path; ; c++)
	{
		if (!*c || *c == '/' || *c == '\\')
		{
			size_t length = (size_t)(c - start);

			if (!plain_name(start, length) || (length == 2 && start[0] == '.' && start[1] == '.'))
				return 0;
			if (!*c)
				break;
			start = c + 1;
		}
	}
	for (c = path; *c; c++)
		*out++ = *c == '\\' ? '/' : *c;
	*out = 0;
	return 1;
}

int mcc_custom_map_scenario_stem(char const *scenario_file, char *stem)
{
	char const *name, *c;
	size_t length, index;

	stem[0] = 0;
	if (!scenario_file)
		return 0;
	for (name = c = scenario_file; *c; c++)
	{
		if (*c == '/' || *c == '\\')
			name = c + 1;
	}
	length = strlen(name);
	if (length > 4 && same_letters(name + length - 4, ".map"))
		length -= 4;
	if (!plain_name(name, length) || length >= MCC_CUSTOM_MAP_STEM_SIZE)
		return 0;
	for (index = 0; index < length; index++)
		stem[index] = lower(name[index]);
	stem[length] = 0;
	return 1;
}

/* path's folder and its last part: folder into out (size), "" for none */
static void folder_of(char const *path, char *out, size_t size)
{
	char const *last = NULL, *c;
	size_t length;

	for (c = path; *c; c++)
	{
		if (*c == '/' || *c == '\\')
			last = c;
	}
	length = last ? (size_t)(last - path) : 0;
	if (length >= size)
		length = 0;
	memcpy(out, path, length);
	out[length] = 0;
}

static char const *last_part(char const *path)
{
	char const *last = path, *c;

	for (c = path; *c; c++)
	{
		if (*c == '/' || *c == '\\')
			last = c + 1;
	}
	return last;
}

/* the entry of folder named name in any case: its path into out (size); 0
if there is none */
static int entry_path(char const *folder, char const *name, char *out, size_t size)
{
	void *directory = posix_directory_open(folder);
	char found[256];
	int got = 0;

	if (!directory)
		return 0;
	while (!got && posix_directory_next(directory, found, sizeof(found)))
	{
		if (same_letters(found, name) && snprintf(out, size, "%s/%s", folder, found) < (int)size)
			got = 1;
	}
	posix_directory_close(directory);
	return got;
}

/* a package-relative path's file (each part found in any case): its path
into out (size); 0 if it isn't there */
static int package_file(char const *package, char const *relative, char *out, size_t size)
{
	char at[MCC_CUSTOM_MAP_PATH_SIZE], next[MCC_CUSTOM_MAP_PATH_SIZE], part[256];
	char const *c = relative;

	if (strlen(package) >= sizeof(at))
		return 0;
	strcpy(at, package);
	while (*c)
	{
		size_t length = strcspn(c, "/");

		if (length >= sizeof(part))
			return 0;
		memcpy(part, c, length);
		part[length] = 0;
		if (!entry_path(at, part, next, sizeof(next)))
			return 0;
		strcpy(at, next);
		c += length;
		if (*c)
			c++;
	}
	if (strlen(at) >= size)
		return 0;
	strcpy(out, at);
	return 1;
}

/* a JSON file's text (NUL ended) and its length; NULL if it can't be read
or is too large. The caller frees it */
static char *read_text(char const *path, int *length)
{
	FILE *file = fopen(path, "rb");
	char *text;
	size_t got;

	*length = 0;
	if (!file)
		return NULL;
	text = (char *)malloc(MCC_CUSTOM_MAP_MAXIMUM_JSON + 1);
	if (!text)
	{
		fclose(file);
		return NULL;
	}
	got = fread(text, 1, MCC_CUSTOM_MAP_MAXIMUM_JSON + 1, file);
	fclose(file);
	if (!got || got > MCC_CUSTOM_MAP_MAXIMUM_JSON)
	{
		free(text);
		return NULL;
	}
	text[got] = 0;
	/* (a byte order mark, as some editors write) */
	if (got >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
	{
		memmove(text, text + 3, got - 2);
		got -= 3;
	}
	*length = (int)got;
	return text;
}

/* ---------- the JSON */

/* MCC's names for the languages its JSON's localized text has, by the
player's language code; Neutral is every text's fallback */
static char const *language_key(char const *language)
{
	static char const *const keys[][2] =
	{
		{ "en", "English" }, { "ja", "Japanese" }, { "de", "German" }, { "fr", "French" }, { "es-mx", "Mexican" },
		{ "es", "Spanish" }, { "it", "Italian" }, { "ko", "Korean" }, { "zh-tw", "ChineseTraditional" },
		{ "zh", "ChineseSimplified" }, { "pt", "Portuguese" }, { "pl", "Polish" }, { "ru", "Russian" },
	};
	size_t index;

	if (!language || !language[0])
		return NULL;
	for (index = 0; index < sizeof(keys) / sizeof(*keys); index++)
	{
		size_t length = strlen(keys[index][0]);
		size_t k;

		for (k = 0; k < length && language[k] && lower(language[k]) == keys[index][0][k]; k++)
			;
		if (k == length && (!language[k] || language[k] == '-' || language[k] == '_'))
			return keys[index][1];
	}
	return NULL;
}

/* a localized text (member of the root, as Title) in the language, else
Neutral, into out (size); 0 if neither is there */
static int localized(char const *text, int length, char const *member, char const *language, char *out,
	size_t size)
{
	char const *path[3];
	char base[3];
	char const *keys[2];
	int k;

	out[0] = 0;
	path[0] = member;
	path[2] = NULL;
	/* (the language with its region, as es-MX's Mexican; then the language's own, Spanish) */
	keys[0] = language_key(language);
	base[0] = language && language[0] ? language[0] : 0;
	base[1] = base[0] ? language[1] : 0;
	base[2] = 0;
	keys[1] = language_key(base);
	for (k = 0; k < 2; k++)
	{
		if (!keys[k] || (k && keys[1] == keys[0]))
			continue;
		path[1] = keys[k];
		if (mcc_json_string(text, length, path, out, size) && out[0])
			return 1;
	}
	path[1] = "Neutral";
	if (mcc_json_string(text, length, path, out, size) && out[0])
		return 1;
	out[0] = 0;
	return 0;
}

static unsigned long long json_number(char const *text, int length, char const *const *path)
{
	struct json json;
	long long value = 0;

	if (!mcc_json_find(text, length, path, &json) || !json_integer(&json, 0, 0x7FFFFFFFFFFFFFFFLL, &value))
		return 0;
	return (unsigned long long)value;
}

static int title_engine(char const *text, int length, int title)
{
	static char const *const engine_path[] = { "Engine", NULL };
	char engine[32];

	return mcc_json_string(text, length, engine_path, engine, sizeof(engine)) &&
		!strcmp(engine, title == 3 ? "Halo3" : "Halo2");
}

/* the per-map JSON of the package's MultiplayerMaps (ModInfo's text) whose
ScenarioFile is file_stem (the item's map file's), read into map: 1 if
found */
static int read_map_json(char const *mod_info, int mod_length, char const *language, char const *file_stem,
	struct mcc_custom_map *map)
{
	static char const *const maps_path[] = { "GameModContents", "MultiplayerMaps", NULL };
	static char const *const scenario_path[] = { "ScenarioFile", NULL };
	static char const *const large_path[] = { "Images", "Large", NULL };
	static char const *const thumbnail_path[] = { "Images", "Thumbnail", NULL };
	static char const *const loading_path[] = { "Images", "LoadingScreen", NULL };
	char (*entries)[MCC_CUSTOM_MAP_RELATIVE_SIZE];
	int count, index, found = 0;

	entries = (char (*)[MCC_CUSTOM_MAP_RELATIVE_SIZE])calloc(MCC_CUSTOM_MAP_MAXIMUM_MAPS, sizeof(*entries));
	if (!entries)
		return 0;
	count = mcc_json_strings(mod_info, mod_length, maps_path, entries[0], sizeof(entries[0]), sizeof(entries[0]),
		MCC_CUSTOM_MAP_MAXIMUM_MAPS);
	for (index = 0; !found && index < count; index++)
	{
		char relative[MCC_CUSTOM_MAP_RELATIVE_SIZE], path[MCC_CUSTOM_MAP_PATH_SIZE], scenario[256],
			stem[MCC_CUSTOM_MAP_STEM_SIZE], image[MCC_CUSTOM_MAP_RELATIVE_SIZE];
		char *text;
		int length;

		if (!relative_path(entries[index], relative, sizeof(relative)) ||
			!package_file(map->package, relative, path, sizeof(path)) || !(text = read_text(path, &length)))
		{
			continue;
		}
		if (mcc_json_valid(text, length) && mcc_json_string(text, length, scenario_path, scenario, sizeof(scenario)) &&
			mcc_custom_map_scenario_stem(scenario, stem) && !strcmp(stem, file_stem))
		{
			found = 1;
			strcpy(map->map_json, relative);
			localized(text, length, "Title", language, map->name, sizeof(map->name));
			localized(text, length, "Description", language, map->description, sizeof(map->description));
			if (mcc_json_string(text, length, large_path, image, sizeof(image)))
				relative_path(image, map->large, sizeof(map->large));
			if (mcc_json_string(text, length, thumbnail_path, image, sizeof(image)))
				relative_path(image, map->thumbnail, sizeof(map->thumbnail));
			if (mcc_json_string(text, length, loading_path, image, sizeof(image)))
				relative_path(image, map->loading, sizeof(map->loading));
		}
		free(text);
	}
	free(entries);
	return found;
}

/* ---------- a map */

/* path with its links followed, into out (size); path itself if that can't
be done */
static void resolved(char const *path, char *out, size_t size)
{
	char full[4096];

	if (realpath(path, full) && strlen(full) < size)
		strcpy(out, full);
	else
		snprintf(out, size, "%s", path);
}

/* whether the map file at path is in a package of title's engine (a Workshop
item's layout: <item>/maps/<file>.map beside <item>/ModInfo.json): its folder
into package (MCC_CUSTOM_MAP_PATH_SIZE) and ModInfo.json's text (freed by the
caller) */
static char *package_of(int title, char const *path, char *package, int *length)
{
	char folder[MCC_CUSTOM_MAP_PATH_SIZE], mod_info_path[MCC_CUSTOM_MAP_PATH_SIZE];
	char *mod_info;

	folder_of(path, folder, sizeof(folder));
	folder_of(folder, package, MCC_CUSTOM_MAP_PATH_SIZE);
	if (!folder[0] || !package[0] || !same_letters(last_part(folder), "maps") ||
		!entry_path(package, "ModInfo.json", mod_info_path, sizeof(mod_info_path)) ||
		!(mod_info = read_text(mod_info_path, length)))
	{
		package[0] = 0;
		return NULL;
	}
	if (!mcc_json_valid(mod_info, *length) || !title_engine(mod_info, *length, title))
	{
		free(mod_info);
		package[0] = 0;
		return NULL;
	}
	return mod_info;
}

/* the package path's map file is in, its links followed one at a time (the
first package found on the way: the mode's folder may link to an item's
map, which may itself link elsewhere), else its final target's: its
ModInfo.json's text (freed by the caller), the package's folder and the map
file there into package and found (MCC_CUSTOM_MAP_PATH_SIZE each); NULL if
none */
static char *package_found(int title, char const *path, char *package, char *found, int *length)
{
	char at[MCC_CUSTOM_MAP_PATH_SIZE];
	char *mod_info = NULL;
	int hop;

	snprintf(at, sizeof(at), "%s", path);
	for (hop = 0; hop < 8 && !mod_info; hop++)
	{
		if ((mod_info = package_of(title, at, package, length)) != NULL)
			break;
#ifndef _WIN32
		{
			char target[MCC_CUSTOM_MAP_PATH_SIZE], folder[MCC_CUSTOM_MAP_PATH_SIZE];
			ssize_t got = readlink(at, target, sizeof(target) - 1);

			if (got <= 0 || got >= (ssize_t)sizeof(target) - 1)
				break;
			target[got] = 0;
			/* (a relative link is from the link's own folder) */
			if (target[0] == '/')
				snprintf(at, sizeof(at), "%s", target);
			else
			{
				folder_of(at, folder, sizeof(folder));
				if (snprintf(at, sizeof(at), "%s/%s", folder[0] ? folder : ".", target) >= (int)sizeof(at))
					break;
			}
		}
#else
		break;
#endif
	}
	if (!mod_info)
	{
		resolved(path, at, sizeof(at));
		mod_info = package_of(title, at, package, length);
	}
	if (mod_info)
		snprintf(found, MCC_CUSTOM_MAP_PATH_SIZE, "%s", at);
	return mod_info;
}

int mcc_custom_map_read(int title, char const *path, char const *language, struct mcc_custom_map *map)
{
	static char const *const id_path[] = { "ModIdentifier", "HostedModIds", "SteamWorkshopId", NULL };
	static char const *const major_path[] = { "ModVersion", "Major", NULL };
	static char const *const minor_path[] = { "ModVersion", "Minor", NULL };
	static char const *const patch_path[] = { "ModVersion", "Patch", NULL };
	char package[MCC_CUSTOM_MAP_PATH_SIZE], found[MCC_CUSTOM_MAP_PATH_SIZE], stem[MCC_CUSTOM_MAP_STEM_SIZE];
	char *mod_info;
	int length;

	memset(map, 0, sizeof(*map));
	if ((title != 2 && title != 3) || !path || !mcc_custom_map_scenario_stem(last_part(path), map->stem))
		return 0;
	map->title = title;
	if ((mod_info = package_found(title, path, package, found, &length)) != NULL)
	{
		{
			char const *name = last_part(package);
			size_t k;

			strcpy(map->package, package);
			map->workshop_id = json_number(mod_info, length, id_path);
			/* (an item with no id in its ModInfo.json: its folder's, Steam's own name for it) */
			for (k = 0; !map->workshop_id && name[k] >= '0' && name[k] <= '9'; k++)
				;
			if (!map->workshop_id && k && !name[k] && k < 20)
				map->workshop_id = strtoull(name, NULL, 10);
			map->version[0] = (unsigned short)(json_number(mod_info, length, major_path) & 0xFFFF);
			map->version[1] = (unsigned short)(json_number(mod_info, length, minor_path) & 0xFFFF);
			map->version[2] = (unsigned short)(json_number(mod_info, length, patch_path) & 0xFFFF);
			/* (the map's JSON by the item's own file of it, which a link to it may name otherwise) */
			if (mcc_custom_map_scenario_stem(last_part(found), stem))
				read_map_json(mod_info, length, language, stem, map);
			/* (the map's own name, else the item's) */
			if (!map->name[0])
				localized(mod_info, length, "Title", language, map->name, sizeof(map->name));
		}
		free(mod_info);
	}
	map->custom = map->package[0] || !mcc_custom_map_stock(title, map->stem);
	return 1;
}

/* ---------- kept */

enum
{
#if defined(HALO_VITA)
	/* (the Vita has no MCC files: 150 KB less of its static memory) */
	MCC_CUSTOM_MAP_KEPT = 2,
#else
	MCC_CUSTOM_MAP_KEPT = 32,
#endif
	/* (an answer kept this many seconds: a package's files changed are read again then) */
	MCC_CUSTOM_MAP_KEPT_SECONDS = 10,
};

static struct
{
	int used;
	char path[MCC_CUSTOM_MAP_PATH_SIZE];
	char language[16];
	long long size;
	time_t read_at;
	struct mcc_custom_map map;
} mcc_custom_map_kept[MCC_CUSTOM_MAP_KEPT];
static int mcc_custom_map_next;

/* the file's size, -1 if it can't be opened */
static long long file_size(char const *path)
{
	FILE *file = fopen(path, "rb");
	long long size = -1;

	if (!file)
		return -1;
	if (!file_seek(file, 0, SEEK_END))
		size = file_tell(file);
	fclose(file);
	return size;
}

int mcc_custom_map_find(int title, char const *path, char const *language, struct mcc_custom_map *map)
{
	char const *code = language ? language : "";
	long long size = path ? file_size(path) : -1;
	time_t now = time(NULL);
	int index;

	for (index = 0; path && index < MCC_CUSTOM_MAP_KEPT; index++)
	{
		if (mcc_custom_map_kept[index].used && mcc_custom_map_kept[index].map.title == title &&
			mcc_custom_map_kept[index].size == size && now >= mcc_custom_map_kept[index].read_at &&
			now - mcc_custom_map_kept[index].read_at < MCC_CUSTOM_MAP_KEPT_SECONDS &&
			!strcmp(mcc_custom_map_kept[index].path, path) && !strcmp(mcc_custom_map_kept[index].language, code))
		{
			*map = mcc_custom_map_kept[index].map;
			return 1;
		}
	}
	if (!mcc_custom_map_read(title, path, language, map))
		return 0;
	if (strlen(path) < MCC_CUSTOM_MAP_PATH_SIZE && strlen(code) < sizeof(mcc_custom_map_kept[0].language))
	{
		index = mcc_custom_map_next;
		mcc_custom_map_next = (mcc_custom_map_next + 1) % MCC_CUSTOM_MAP_KEPT;
		mcc_custom_map_kept[index].used = 1;
		strcpy(mcc_custom_map_kept[index].path, path);
		strcpy(mcc_custom_map_kept[index].language, code);
		mcc_custom_map_kept[index].size = size;
		mcc_custom_map_kept[index].read_at = now;
		mcc_custom_map_kept[index].map = *map;
	}
	return 1;
}

/* ---------- digests */

/* a file's bytes whole (at most MCC_CUSTOM_MAP_MAXIMUM_JSON), as they are:
NULL if it can't be read. The caller frees them */
static unsigned char *read_bytes(char const *path, int *length)
{
	FILE *file = fopen(path, "rb");
	unsigned char *bytes;
	size_t got;

	*length = 0;
	if (!file)
		return NULL;
	bytes = (unsigned char *)malloc(MCC_CUSTOM_MAP_MAXIMUM_JSON + 1);
	if (!bytes)
	{
		fclose(file);
		return NULL;
	}
	got = fread(bytes, 1, MCC_CUSTOM_MAP_MAXIMUM_JSON + 1, file);
	fclose(file);
	if (got > MCC_CUSTOM_MAP_MAXIMUM_JSON)
	{
		free(bytes);
		return NULL;
	}
	*length = (int)got;
	return bytes;
}

int mcc_custom_map_metadata_digest(struct mcc_custom_map const *map, unsigned char digest[32])
{
	char paths[2][MCC_CUSTOM_MAP_RELATIVE_SIZE], file[MCC_CUSTOM_MAP_PATH_SIZE];
	unsigned char *bytes[2] = { NULL, NULL };
	int sizes[2] = { 0, 0 }, order[2] = { 0, 1 }, index, made = 0;
	struct content_sha256 sha;
	char *c;

	memset(digest, 0, 32);
	if (!map->package[0] || !map->map_json[0] ||
		!entry_path(map->package, "ModInfo.json", file, sizeof(file)) || !(bytes[0] = read_bytes(file, &sizes[0])) ||
		!package_file(map->package, map->map_json, file, sizeof(file)) || !(bytes[1] = read_bytes(file, &sizes[1])))
	{
		goto done;
	}
	strcpy(paths[0], "modinfo.json");
	strcpy(paths[1], map->map_json);
	for (c = paths[1]; *c; c++)
		*c = *c == '\\' ? '/' : lower(*c);
	/* (by path, bytewise) */
	if (strcmp(paths[0], paths[1]) > 0)
	{
		order[0] = 1;
		order[1] = 0;
	}
	content_sha256_begin(&sha);
	content_sha256_add(&sha, "MCC package metadata 1", 22);
	for (index = 0; index < 2; index++)
	{
		int which = order[index];
		unsigned char length[4];

		length[0] = (unsigned char)sizes[which];
		length[1] = (unsigned char)(sizes[which] >> 8);
		length[2] = (unsigned char)(sizes[which] >> 16);
		length[3] = (unsigned char)(sizes[which] >> 24);
		content_sha256_add(&sha, paths[which], strlen(paths[which]) + 1);
		content_sha256_add(&sha, length, 4);
		content_sha256_add(&sha, bytes[which], (size_t)sizes[which]);
	}
	content_sha256_end(&sha, digest);
	made = 1;
done:
	free(bytes[0]);
	free(bytes[1]);
	return made;
}

enum
{
	/* (a kept digest's file checked by its size and this many bytes of each end) */
	MCC_CUSTOM_MAP_SAMPLE = 0x10000,
	MCC_CUSTOM_MAP_READ = 1 << 20,
	MCC_CUSTOM_MAP_DIGESTS = 8,
};

static struct
{
	int used;
	char path[MCC_CUSTOM_MAP_PATH_SIZE];
	long long size;
	unsigned char sample[32], metadata[32], digest[32];
} mcc_custom_map_digests[MCC_CUSTOM_MAP_DIGESTS];
static int mcc_custom_map_digest_next;

/* the file's size and a digest of its first and last MCC_CUSTOM_MAP_SAMPLE
bytes: 0 if it can't be read */
static int file_sample(FILE *file, long long *size, unsigned char sample[32], unsigned char *buffer)
{
	struct content_sha256 sha;
	size_t got;

	if (file_seek(file, 0, SEEK_END) || (*size = file_tell(file)) < 0 || file_seek(file, 0, SEEK_SET))
		return 0;
	content_sha256_begin(&sha);
	got = fread(buffer, 1, MCC_CUSTOM_MAP_SAMPLE, file);
	content_sha256_add(&sha, buffer, got);
	if (*size > MCC_CUSTOM_MAP_SAMPLE)
	{
		if (file_seek(file, -MCC_CUSTOM_MAP_SAMPLE, SEEK_END))
			return 0;
		got = fread(buffer, 1, MCC_CUSTOM_MAP_SAMPLE, file);
		content_sha256_add(&sha, buffer, got);
	}
	content_sha256_end(&sha, sample);
	return 1;
}

int mcc_custom_map_digest(char const *path, struct mcc_custom_map const *map, unsigned char digest[32])
{
	unsigned char sample[32], metadata[32], size_bytes[8];
	unsigned char *buffer;
	struct content_sha256 sha;
	long long size = 0, total = 0;
	FILE *file;
	int index, k, ok = 1;

	memset(digest, 0, 32);
	if (!path || !map || strlen(path) >= MCC_CUSTOM_MAP_PATH_SIZE || !(file = fopen(path, "rb")))
		return 0;
	if (!(buffer = (unsigned char *)malloc(MCC_CUSTOM_MAP_READ)))
	{
		fclose(file);
		return 0;
	}
	mcc_custom_map_metadata_digest(map, metadata);
	if (!file_sample(file, &size, sample, buffer))
		ok = 0;
	for (index = 0; ok && index < MCC_CUSTOM_MAP_DIGESTS; index++)
	{
		if (mcc_custom_map_digests[index].used && mcc_custom_map_digests[index].size == size &&
			!strcmp(mcc_custom_map_digests[index].path, path) &&
			!memcmp(mcc_custom_map_digests[index].sample, sample, 32) &&
			!memcmp(mcc_custom_map_digests[index].metadata, metadata, 32))
		{
			memcpy(digest, mcc_custom_map_digests[index].digest, 32);
			free(buffer);
			fclose(file);
			return 1;
		}
	}
	if (ok && file_seek(file, 0, SEEK_SET))
		ok = 0;
	if (ok)
	{
		content_sha256_begin(&sha);
		content_sha256_add(&sha, "MCC custom map 1", 16);
		for (k = 0; k < 8; k++)
			size_bytes[k] = (unsigned char)((unsigned long long)size >> (8 * k));
		content_sha256_add(&sha, size_bytes, 8);
		for (;;)
		{
			size_t got = fread(buffer, 1, MCC_CUSTOM_MAP_READ, file);

			if (!got)
				break;
			content_sha256_add(&sha, buffer, got);
			total += (long long)got;
		}
		ok = !ferror(file) && total == size;
		content_sha256_add(&sha, metadata, 32);
		content_sha256_end(&sha, digest);
	}
	free(buffer);
	fclose(file);
	if (!ok)
	{
		memset(digest, 0, 32);
		return 0;
	}
	index = mcc_custom_map_digest_next;
	mcc_custom_map_digest_next = (mcc_custom_map_digest_next + 1) % MCC_CUSTOM_MAP_DIGESTS;
	mcc_custom_map_digests[index].used = 1;
	strcpy(mcc_custom_map_digests[index].path, path);
	mcc_custom_map_digests[index].size = size;
	memcpy(mcc_custom_map_digests[index].sample, sample, 32);
	memcpy(mcc_custom_map_digests[index].metadata, metadata, 32);
	memcpy(mcc_custom_map_digests[index].digest, digest, 32);
	return 1;
}

/* ---------- the helpers the Workshop map list shares (workshop_map_list.c) */

int mcc_custom_map_package_path(char const *package, char const *relative, char *out, unsigned long size)
{
	char plain[MCC_CUSTOM_MAP_RELATIVE_SIZE];

	if (!package || !package[0] || !relative_path(relative, plain, sizeof(plain)))
		return 0;
	return package_file(package, plain, out, (size_t)size);
}

char *mcc_custom_map_read_text(char const *path, int *length)
{
	return read_text(path, length);
}

void mcc_custom_map_free_text(char *text)
{
	free(text);
}

int mcc_custom_map_localized(char const *text, int length, char const *member, char const *language, char *out,
	unsigned long size)
{
	return localized(text, length, member, language, out, (size_t)size);
}
