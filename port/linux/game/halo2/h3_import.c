/*
H3_IMPORT.C

A player's own Halo 3 files from an Xbox 360 brought in (h3_import.h).

The file is read whole (16 MB at most). It is either a bare saved file - its first bytes a start-of-file chunk - or
an Xbox 360 content package, read through its own tables with every block checked (h3_package.c), its saved file taken
out of its blocks. Then it must be a game variant or a map variant the Xbox 360 wrote, every value inside the
original's range (h3_saved_files.c); a map variant must also be one this engine lays over a map (h3_map_variant_read).
Anything else is refused whole and the reason logged and given back.

An imported file is kept as it is, its own bytes from its start-of-file chunk to its end-of-file chunk, under a name
made from its title (lower-case letters, digits and '_'; a number added when another file has it; never a name
Windows keeps for a device): a map variant in <save root>/forge/imported, which the map variant folders include (a
game or Forge selects it by that name or its title, h3_map_variant.c), a game variant in <save root>/gametypes/halo3
(a game is started on it by that name, h3_gametypes.c). The same file imported again is the file already there.

The tests' commands ("@equip import ..."):
- "@equip import PATH": the file imported, the result logged.
- "@equip import write TYPE NAME PATH": the level's built-in game variant NAME of TYPE (slayer, oddball, ctf, assault,
  infection, king, territories, juggernaut, vip) written as an Xbox 360 game variant file.
- "@equip import roundtrip": every built-in game variant of the level written as a 360 file, read back and compared,
  setting by setting and trait by trait.

Going the other way (h3_export_command, Forge's "export"): a layout written as a 360 map variant file with the 360 map's
own numbers (h3_map_variant_export_x360), a game type as a 360 game variant file, and either put in a content package
under the name Halo 3 gives its kind (the original's saved_game_files_get_saved_game_file_name), not signed. The tests'
"@equip export ..." are the same commands, and "@equip export all DIR" writes every built-in game variant of the level.
*/

#include "cseries.h"

#include "h3_import.h"
#include "h3_map_variant.h"
#include "h3_package.h"
#include "h3_saved_files.h"
#include "h3_variants.h"
#include "../../src/port_folders.h"
#include "../../src/posix.h"

#include <ctype.h>
#ifndef _WIN32
#include <dirent.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef _WIN32
#include "cseries_windows.h"
#endif

/* (the C heap's calls, as h3_map_variant.c's) */
#undef malloc
#undef calloc
#undef realloc
#undef free
#include "h2_heap.h"

void platform_log(const char *format, ...);
const char *platform_folder(enum port_folder folder);

enum
{
	H3I_MAXIMUM_FILE_SIZE = 16 * 1024 * 1024,
	H3I_NAME_SIZE = 48,
};

/* ---------- files */

static FILE *h3i_open(char const *path, char const *mode)
{
#ifdef _WIN32
	return fopen(path, mode);
#else
#pragma push_macro("fopen")
#undef fopen
	return fopen(path, mode);
#pragma pop_macro("fopen")
#endif
}

static unsigned char *h3i_read(char const *path, size_t *size, char *why, size_t why_size)
{
	FILE *file = h3i_open(path, "rb");
	unsigned char *data = NULL;
	long length;

	*size = 0;
	if (!file)
	{
		snprintf(why, why_size, "it can't be opened");
		return NULL;
	}
	if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) < 0 || fseek(file, 0, SEEK_SET) != 0)
		snprintf(why, why_size, "it can't be read");
	else if (length == 0)
		snprintf(why, why_size, "it is empty");
	else if (length > H3I_MAXIMUM_FILE_SIZE)
		snprintf(why, why_size, "it is %ld bytes, bigger than any saved file or save package", length);
	else if (!(data = malloc((size_t)length)))
		snprintf(why, why_size, "out of memory");
	else if (fread(data, 1, (size_t)length, file) != (size_t)length)
	{
		snprintf(why, why_size, "it can't be read whole");
		free(data);
		data = NULL;
	}
	else
		*size = (size_t)length;
	fclose(file);
	return data;
}

static boolean h3i_same(char const *path, unsigned char const *data, size_t size)
{
	char why[64];
	size_t have;
	unsigned char *there = h3i_read(path, &have, why, sizeof(why));
	boolean same = there && have == size && !memcmp(there, data, size);

	free(there);
	return same;
}

static boolean h3i_exists(char const *path)
{
	FILE *file = h3i_open(path, "rb");

	if (file)
		fclose(file);
	return file != NULL;
}

static boolean h3i_write(char const *path, unsigned char const *data, size_t size)
{
	FILE *file = h3i_open(path, "wb");
	boolean written = file && fwrite(data, 1, size, file) == size;

	if (file && fclose(file) != 0)
		written = FALSE;
	return written;
}

void h3_import_game_variant_folder(char *out, size_t size)
{
	char const *gametypes = platform_folder(_port_folder_gametypes);

	snprintf(out, size, "%s/halo3", gametypes && gametypes[0] ? gametypes : "/nonexistent");
}

/* a file's name made from a title: lower-case letters, digits and '_', never a device's name */
static void h3i_stem(char const *title, char *stem, size_t size)
{
	static char const *const devices[] =
	{
		"con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
		"lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9",
	};
	size_t k = 0, i;

	for (i = 0; title[i] && k + 1 < size && k < H3I_NAME_SIZE - 8; i++)
	{
		unsigned char c = (unsigned char)title[i];

		if (isalnum(c))
			stem[k++] = (char)tolower(c);
		else if (k > 0 && stem[k - 1] != '_')
			stem[k++] = '_';
	}
	while (k > 0 && stem[k - 1] == '_')
		k--;
	stem[k] = 0;
	if (!stem[0])
		snprintf(stem, size, "imported");
	for (i = 0; i < NUMBEROF(devices); i++)
	{
		if (!strcmp(stem, devices[i]))
		{
			strncat(stem, "_1", size - strlen(stem) - 1);
			break;
		}
	}
}

/* ---------- importing */

static void h3i_text(char const *in, size_t in_size, char *out, size_t out_size)
{
	size_t k = 0, i;

	for (i = 0; i < in_size && in[i] && k + 1 < out_size; i++)
		out[k++] = in[i] >= 0x20 && in[i] < 0x7F ? in[i] : '?';
	out[k] = 0;
}

static char const *h3i_engine_name(long engine)
{
	static char const *const names[NUMBER_OF_H3SF_ENGINES] =
	{
		"none", "ctf", "slayer", "oddball", "king", "forge", "vip", "juggernaut", "territories", "assault", "infection",
	};

	return engine >= 0 && engine < NUMBER_OF_H3SF_ENGINES ? names[engine] : "?";
}

static boolean h3i_refuse(struct h3_import_result *result, char const *path, char const *why)
{
	snprintf(result->why, sizeof(result->why), "%s", why);
	platform_log("h3 import: %s is refused: %s", path, why);
	return FALSE;
}

boolean h3_import_file(char const *path, struct h3_import_result *result)
{
	struct h3_import_result scratch;
	char why[H3SF_WHY_SIZE];
	unsigned char *data;
	size_t size;
	boolean imported;

	if (!result)
		result = &scratch;
	memset(result, 0, sizeof(*result));
	if (!path || !path[0])
		return h3i_refuse(result, "(no file)", "no file was named");
	data = h3i_read(path, &size, why, sizeof(why));
	if (!data)
		return h3i_refuse(result, path, why);
	imported = h3_import_bytes(path, data, size, result);
	free(data);
	return imported;
}

/* a saved file read whole (a bare one, or the one a package held) checked, then kept */
static boolean h3i_import_saved_file(char const *path, unsigned char const *data, size_t size, struct h3_import_result *result)
{
	char why[H3SF_WHY_SIZE], folder[700], stem[H3I_NAME_SIZE], target[H3_IMPORT_PATH_SIZE];
	struct h3sf_blf blf;
	int kind, n;
	boolean ok = FALSE;

	if (!h3sf_blf_read(data, size, &blf, why, sizeof(why)))
	{
		char line[H3_IMPORT_WHY_SIZE];

		/* (a file that begins as a saved file is one, refused for its own reason) */
		if (result->from_package || (size >= 4 && (!memcmp(data, "_blf", 4) || !memcmp(data, "flb_", 4))))
		{
			snprintf(line, sizeof(line), "%s%s", result->from_package ? "the Halo 3 file inside the package doesn't read: " : "", why);
			return h3i_refuse(result, path, line);
		}
		return h3i_refuse(result, path, "it is neither a Halo 3 saved file nor an Xbox 360 content package holding one");
	}
	kind = h3sf_kind(&blf, why, sizeof(why));
	if (kind == _h3sf_kind_game_variant)
	{
		struct h3sf_game_variant *variant = malloc(sizeof(*variant));

		if (!variant)
			snprintf(why, sizeof(why), "out of memory");
		else if (h3sf_game_variant_read(data, &blf, variant, why, sizeof(why)))
		{
			if (variant->engine == _h3sf_engine_sandbox)
				snprintf(why, sizeof(why), "it is a Forge game type (the editor's own), not one to play");
			else
			{
				result->kind = _h3_import_game_variant;
				h3sf_name_text(variant->metadata.name, result->title, sizeof(result->title));
				h3i_text(variant->metadata.author, sizeof(variant->metadata.author), result->author, sizeof(result->author));
				h3i_text(variant->metadata.description, sizeof(variant->metadata.description), result->description, sizeof(result->description));
				snprintf(result->game_type, sizeof(result->game_type), "%s", h3i_engine_name(variant->engine));
				result->map_id = NONE;
				ok = TRUE;
			}
		}
		free(variant);
		h3_import_game_variant_folder(folder, sizeof(folder));
	}
	else if (kind == _h3sf_kind_map_variant)
	{
		struct h3sf_map_variant *file = malloc(sizeof(*file));
		struct h3_map_variant *variant = malloc(sizeof(*variant));

		if (!file || !variant)
			snprintf(why, sizeof(why), "out of memory");
		else if (h3sf_map_variant_read(data, &blf, file, why, sizeof(why)) &&
			h3_map_variant_read(data + blf.start, (unsigned long)blf.size, variant, why, sizeof(why)))
		{
			result->kind = _h3_import_map_variant;
			h3sf_name_text(file->metadata.name, result->title, sizeof(result->title));
			h3i_text(file->metadata.author, sizeof(file->metadata.author), result->author, sizeof(result->author));
			h3i_text(file->metadata.description, sizeof(file->metadata.description), result->description, sizeof(result->description));
			result->map_id = file->map_id;
			ok = TRUE;
		}
		free(variant);
		free(file);
		h3_map_variant_import_folder(folder, sizeof(folder));
	}
	if (!ok)
		return h3i_refuse(result, path, why);
	/* kept under a name of its own in the folder for its kind */
	{
		char const *forge = platform_folder(_port_folder_forge);
		char const *gametypes = platform_folder(_port_folder_gametypes);

		if (result->kind == _h3_import_map_variant && forge && forge[0])
			posix_make_directory(forge);
		if (result->kind == _h3_import_game_variant && gametypes && gametypes[0])
			posix_make_directory(gametypes);
		posix_make_directory(folder);
	}
	h3i_stem(result->title, stem, sizeof(stem));
	for (n = 1; n < 1000; n++)
	{
		char numbered[H3I_NAME_SIZE + 8];

		if (n == 1)
			snprintf(numbered, sizeof(numbered), "%s", stem);
		else
			snprintf(numbered, sizeof(numbered), "%s_%d", stem, n);
		snprintf(target, sizeof(target), "%s/%s.%s", folder, numbered, result->kind == _h3_import_map_variant ? "mvar" : "mpvr");
		/* (a map variant is selected by its file's name; a game variant played by it with its ".mpvr") */
		if (h3i_exists(target) && h3i_same(target, data + blf.start, blf.size))
		{
			result->already = TRUE;
			snprintf(result->name, sizeof(result->name), "%s%s", numbered, result->kind == _h3_import_map_variant ? "" : ".mpvr");
			break;
		}
		if (!h3i_exists(target))
		{
			snprintf(result->name, sizeof(result->name), "%s%s", numbered, result->kind == _h3_import_map_variant ? "" : ".mpvr");
			break;
		}
	}
	if (!result->name[0] || (!result->already && !h3i_write(target, data + blf.start, blf.size)))
	{
		snprintf(why, sizeof(why), "it can't be written to %s", folder);
		return h3i_refuse(result, path, why);
	}
	snprintf(result->path, sizeof(result->path), "%s", target);
	if (result->kind == _h3_import_map_variant)
	{
		platform_log("h3 import: %s%s: the map variant \"%s\" by %s (map %ld) %s %s: select it as %s", path,
			result->from_package ? " (inside a save package)" : "", result->title, result->author[0] ? result->author : "(no author)",
			result->map_id, result->already ? "was imported already as" : "imported as", target, result->name);
	}
	else
	{
		platform_log("h3 import: %s%s: the %s game variant \"%s\" by %s %s %s: play it as %s", path,
			result->from_package ? " (inside a save package)" : "", result->game_type, result->title,
			result->author[0] ? result->author : "(no author)", result->already ? "was imported already as" : "imported as", target,
			result->name);
	}
	return TRUE;
}

boolean h3_import_bytes(char const *path, unsigned char const *data, size_t size, struct h3_import_result *result)
{
	struct h3_import_result scratch;
	struct h3pkg_info info;
	unsigned char *inner = NULL;
	size_t inner_size = 0;
	char why[H3PKG_WHY_SIZE];
	boolean imported;

	if (!result)
		result = &scratch;
	memset(result, 0, sizeof(*result));
	if (!path)
		path = "(the file)";
	if (!data || !size)
		return h3i_refuse(result, path, "it is empty");
	if (!h3pkg_is_package(data, size))
		return h3i_import_saved_file(path, data, size, result);
	/* a content package: its tables read and every block checked, its one saved file taken out */
	if (!h3pkg_read(data, size, &info, &inner, &inner_size, why, sizeof(why)))
	{
		char line[H3_IMPORT_WHY_SIZE];

		snprintf(line, sizeof(line), "it is an Xbox 360 content package that doesn't read: %s", why);
		return h3i_refuse(result, path, line);
	}
	result->from_package = TRUE;
	platform_log("h3 import: %s: an Xbox 360 content package (%s, %ld file%s, %s hash table%s a level, %s): its file %s, %lu bytes, "
		"from block %lu%s", path, info.title_id == H3PKG_TITLE_ODST ? "Halo 3: ODST" : "Halo 3", info.file_count,
		info.file_count == 1 ? "" : "s", info.one_table ? "one" : "two", info.one_table ? "" : "s",
		info.top_level ? "two levels" : "one level", info.file_name, (unsigned long)info.file_size,
		(unsigned long)info.file_first_block, info.file_consecutive ? "" : ", its blocks chained");
	imported = h3i_import_saved_file(path, inner, inner_size, result);
	free(inner);
	return imported;
}

/* ---------- an imported game variant by its name */

static boolean h3i_game_variant_read(char const *path, struct h3sf_game_variant *file, char *why, size_t why_size)
{
	size_t size;
	unsigned char *data = h3i_read(path, &size, why, why_size);
	struct h3sf_blf blf;
	boolean read;

	if (!data)
		return FALSE;
	read = h3sf_blf_read(data, size, &blf, why, why_size) && h3sf_game_variant_read(data, &blf, file, why, why_size);
	free(data);
	return read;
}

static void h3i_leaf_stem(char const *path, char *stem, size_t size)
{
	char const *slash = strrchr(path, '/');
	char const *back = strrchr(path, '\\');
	char const *leaf = slash && (!back || slash > back) ? slash + 1 : back ? back + 1 : path;
	size_t length;

	snprintf(stem, size, "%s", leaf);
	length = strlen(stem);
	if (length > 5 && !strcasecmp(stem + length - 5, ".mpvr"))
		stem[length - 5] = 0;
}

boolean h3_import_game_variant_find(char const *name, struct h3sf_game_variant *file, char *stem, size_t stem_size, char *why,
	size_t why_size)
{
	char folder[700], path[H3_IMPORT_PATH_SIZE];

	why[0] = 0;
	if (!name || !name[0] || !file)
		return FALSE;
	/* (only a name with its ".mpvr", or a path: a bare name is a stock game type's, which a file's title must never
	take the place of - many a 360 file is titled "Slayer") */
	if (!(strlen(name) > 5 && !strcasecmp(name + strlen(name) - 5, ".mpvr")) && !strchr(name, '/') && !strchr(name, '\\'))
		return FALSE;
	/* a path */
	if (strchr(name, '/') || strchr(name, '\\'))
	{
		if (!h3i_exists(name))
			return FALSE;
		h3i_leaf_stem(name, stem, stem_size);
		return h3i_game_variant_read(name, file, why, why_size);
	}
	h3_import_game_variant_folder(folder, sizeof(folder));
	/* the file of that name */
	snprintf(path, sizeof(path), "%s/%s", folder, name);
	if (h3i_exists(path))
	{
		h3i_leaf_stem(path, stem, stem_size);
		return h3i_game_variant_read(path, file, why, why_size);
	}
	/* a file of that title (with ".mpvr" after it) */
#ifndef _WIN32
	{
		DIR *directory = opendir(folder);
		struct dirent *entry;
		boolean found = FALSE;

		while (directory && !found && (entry = readdir(directory)) != NULL)
		{
			size_t length = strlen(entry->d_name);
			char title[64], why_not[H3SF_WHY_SIZE];

			if (length <= 5 || strcasecmp(entry->d_name + length - 5, ".mpvr"))
				continue;
			snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
			if (!h3i_game_variant_read(path, file, why_not, sizeof(why_not)))
				continue;
			h3sf_name_text(file->metadata.name, title, sizeof(title));
			if (strlen(title) + 5 == strlen(name) && !strncasecmp(title, name, strlen(title)))
			{
				h3i_leaf_stem(path, stem, stem_size);
				found = TRUE;
			}
		}
		if (directory)
			closedir(directory);
		return found;
	}
#else
	{
		char pattern[H3_IMPORT_PATH_SIZE];
		WIN32_FIND_DATAA data;
		HANDLE find;
		boolean found = FALSE;

		snprintf(pattern, sizeof(pattern), "%s\\*.mpvr", folder);
		if ((find = FindFirstFileA(pattern, &data)) == INVALID_HANDLE_VALUE)
			return FALSE;
		do
		{
			char title[64], why_not[H3SF_WHY_SIZE];

			snprintf(path, sizeof(path), "%s/%s", folder, data.cFileName);
			if (!h3i_game_variant_read(path, file, why_not, sizeof(why_not)))
				continue;
			h3sf_name_text(file->metadata.name, title, sizeof(title));
			if (strlen(title) + 5 == strlen(name) && !strncasecmp(title, name, strlen(title)))
			{
				h3i_leaf_stem(path, stem, stem_size);
				found = TRUE;
			}
		} while (!found && FindNextFileA(find, &data));
		CloseHandle(find);
		return found;
	}
#endif
}

/* ---------- the tests' commands */

static short h3i_type_by_word(char const *word)
{
	static char const *const words[NUMBER_OF_H3_VARIANT_TYPES] =
	{
		"slayer", "oddball", "ctf", "assault", "infection", "king", "territories", "juggernaut", "vip",
	};
	short k;

	for (k = 0; k < NUMBER_OF_H3_VARIANT_TYPES; k++)
	{
		if (!strcmp(word, words[k]))
			return k;
	}
	return NONE;
}

static boolean h3i_traits_equal(struct h3_variant_traits const *a, struct h3_variant_traits const *b)
{
	struct h3_variant_traits x, y;

	/* (no set and a set of nothing but "unchanged" are one) */
	memset(&x, 0, sizeof(x));
	memset(&y, 0, sizeof(y));
	if (a)
		x = *a;
	else
	{
		x.damage_resistance = x.shield_percent = x.shield_recharge_percent = x.damage_percent = x.speed_percent = x.gravity_percent = NONE;
		x.headshot_immunity = x.recharging_grenades = x.weapon_pick_up = x.infinite_ammo = x.grenades = x.waypoint = NONE;
	}
	if (b)
		y = *b;
	else
	{
		y.damage_resistance = y.shield_percent = y.shield_recharge_percent = y.damage_percent = y.speed_percent = y.gravity_percent = NONE;
		y.headshot_immunity = y.recharging_grenades = y.weapon_pick_up = y.infinite_ammo = y.grenades = y.waypoint = NONE;
	}
	memset(x.name, 0, sizeof(x.name));
	memset(y.name, 0, sizeof(y.name));
	/* (the weapons' names as text: a level's set keeps what followed a name it cut) */
	{
		char primary[2][H3_VARIANT_NAME_SIZE], secondary[2][H3_VARIANT_NAME_SIZE];

		snprintf(primary[0], sizeof(primary[0]), "%s", x.primary_weapon);
		snprintf(primary[1], sizeof(primary[1]), "%s", y.primary_weapon);
		snprintf(secondary[0], sizeof(secondary[0]), "%s", x.secondary_weapon);
		snprintf(secondary[1], sizeof(secondary[1]), "%s", y.secondary_weapon);
		memset(x.primary_weapon, 0, sizeof(x.primary_weapon));
		memset(y.primary_weapon, 0, sizeof(y.primary_weapon));
		memset(x.secondary_weapon, 0, sizeof(x.secondary_weapon));
		memset(y.secondary_weapon, 0, sizeof(y.secondary_weapon));
		if (strcmp(primary[0], primary[1]) || strcmp(secondary[0], secondary[1]))
			return FALSE;
	}
	return !memcmp(&x, &y, sizeof(x));
}

static struct h3_variant_traits const *h3i_set(char const *name)
{
	return name[0] && strcmp(name, "unchanged") ? h3_variants_traits(name) : NULL;
}

/* one built-in variant: written as a 360 file, read back, its settings and traits compared. why: the first difference */
static boolean h3i_round_trip(struct h3_variant_settings const *builtin, char *why, size_t why_size)
{
	struct h3_variant_settings original = *builtin, imported;
	struct h3_variant_traits traits[2 + NUMBER_OF_H3_VARIANT_ROLES];
	struct h3sf_game_variant *file = malloc(sizeof(*file)), *back = malloc(sizeof(*back));
	unsigned char *bytes = malloc(H3SF_GAME_VARIANT_FILE_SIZE);
	struct h3sf_blf blf;
	boolean same = FALSE;
	short role;

	why[0] = 0;
	if (!file || !back || !bytes)
		snprintf(why, why_size, "out of memory");
	else if (!h3_variants_to_file(original.type, original.name, file) ||
		h3sf_game_variant_write(file, bytes, H3SF_GAME_VARIANT_FILE_SIZE) != H3SF_GAME_VARIANT_FILE_SIZE)
	{
		snprintf(why, why_size, "not written");
	}
	else if (!h3sf_blf_read(bytes, H3SF_GAME_VARIANT_FILE_SIZE, &blf, why, why_size) || !h3sf_game_variant_read(bytes, &blf, back, why, why_size))
		;
	else
	{
		struct h3_variant_traits const *imported_set;

		/* (the original's trait sets, kept before the imported variant's take the names' place) */
		memset(traits, 0, sizeof(traits));
		if (h3i_set(original.player_traits))
			traits[0] = *h3i_set(original.player_traits);
		else
			traits[0].damage_resistance = -2;
		if (h3i_set(original.respawn_traits))
			traits[1] = *h3i_set(original.respawn_traits);
		else
			traits[1].damage_resistance = -2;
		for (role = 0; role < NUMBER_OF_H3_VARIANT_ROLES; role++)
		{
			if (h3i_set(original.role_traits[role]))
				traits[2 + role] = *h3i_set(original.role_traits[role]);
			else
				traits[2 + role].damage_resistance = -2;
		}
		h3_variants_imported_set("roundtrip", back);
		if (!h3_variants_find(original.type, "roundtrip"))
		{
			snprintf(why, why_size, "read back as another game type");
			free(bytes);
			free(back);
			free(file);
			return FALSE;
		}
		imported = *h3_variants_find(original.type, "roundtrip");
		same = TRUE;
#define H3I_SAME(field) if (same && original.field != imported.field) { same = FALSE; snprintf(why, why_size, #field " %d, read back %d", \
			(int)original.field, (int)imported.field); }
		H3I_SAME(type) H3I_SAME(teams) H3I_SAME(round_minutes) H3I_SAME(rounds) H3I_SAME(early_victory_rounds) H3I_SAME(round_reset)
		H3I_SAME(lives) H3I_SAME(team_lives) H3I_SAME(respawn_seconds) H3I_SAME(suicide_seconds) H3I_SAME(betrayal_seconds)
		H3I_SAME(respawn_growth_seconds) H3I_SAME(friendly_fire) H3I_SAME(grenades_on_map) H3I_SAME(indestructible_vehicles)
		H3I_SAME(respawn_traits_seconds) H3I_SAME(kill_points) H3I_SAME(suicide_points) H3I_SAME(betrayal_points) H3I_SAME(ctf_game)
		H3I_SAME(ctf_flag_reset_seconds) H3I_SAME(king_hill_seconds)
#undef H3I_SAME
		if (same && (original.score_to_win > 0 ? original.score_to_win : 0) != (imported.score_to_win > 0 ? imported.score_to_win : 0))
		{
			same = FALSE;
			snprintf(why, why_size, "score to win %d, read back %d", original.score_to_win, imported.score_to_win);
		}
		if (same && (original.ctf_touch_return_seconds > 0 ? original.ctf_touch_return_seconds : 0) !=
			(imported.ctf_touch_return_seconds > 0 ? imported.ctf_touch_return_seconds : 0))
		{
			same = FALSE;
			snprintf(why, why_size, "touch return %d s, read back %d s", original.ctf_touch_return_seconds, imported.ctf_touch_return_seconds);
		}
		if (same && strcmp(original.weapon_set, imported.weapon_set))
		{
			same = FALSE;
			snprintf(why, why_size, "weapon set '%s', read back '%s'", original.weapon_set, imported.weapon_set);
		}
		if (same && strcmp(original.vehicle_set, imported.vehicle_set))
		{
			same = FALSE;
			snprintf(why, why_size, "vehicle set '%s', read back '%s'", original.vehicle_set, imported.vehicle_set);
		}
		imported_set = h3_variants_traits(imported.player_traits);
		if (same && !h3i_traits_equal(traits[0].damage_resistance == -2 ? NULL : &traits[0], imported_set))
		{
			same = FALSE;
			snprintf(why, why_size, "the players' traits '%s' differ", original.player_traits);
		}
		imported_set = imported.respawn_traits[0] ? h3_variants_traits(imported.respawn_traits) : NULL;
		if (same && original.respawn_traits_seconds > 0 && !h3i_traits_equal(traits[1].damage_resistance == -2 ? NULL : &traits[1], imported_set))
		{
			same = FALSE;
			snprintf(why, why_size, "the respawn traits '%s' differ", original.respawn_traits);
		}
		for (role = 0; same && role < NUMBER_OF_H3_VARIANT_ROLES; role++)
		{
			struct h3_variant_traits const *had = traits[2 + role].damage_resistance == -2 ? NULL : &traits[2 + role];

			imported_set = imported.role_traits[role][0] ? h3_variants_traits(imported.role_traits[role]) : NULL;
			if (!original.role_traits[role][0] && !imported.role_traits[role][0])
				continue;
			if (!h3i_traits_equal(had, imported_set))
			{
				same = FALSE;
				snprintf(why, why_size, "role %d's traits '%s' differ", (int)role, original.role_traits[role]);
			}
		}
	}
	free(bytes);
	free(back);
	free(file);
	return same;
}

/* ---------- exporting for an Xbox 360 */

/* the name Halo 3 gives a saved file of a type inside its package (the original's saved_game_files_get_saved_game_file_name) */
static char const *h3i_package_file_name(int32_t file_type)
{
	static char const *const names[] =
	{
		"mmiof.bmf", "variant.ctf", "variant.slayer", "variant.oddball", "variant.koth", "variant.jugg", "variant.terries",
		"variant.assault", "variant.zombiez", "variant.vip", "sandbox.map",
	};

	return file_type >= 1 && file_type < (int32_t)NUMBEROF(names) ? names[file_type] : NULL;
}

boolean h3_export_package(char const *in, char const *out, char *why, size_t why_size)
{
	char reason[H3SF_WHY_SIZE];
	unsigned char *data = NULL, *package = NULL;
	size_t size, package_size;
	struct h3sf_blf blf;
	struct h3sf_metadata metadata;
	char const *name = NULL;
	boolean ok = FALSE;
	int kind;

	if (!in || !in[0] || !out || !out[0])
	{
		snprintf(why, why_size, "a saved file and a package to write are both needed");
		return FALSE;
	}
	if (!(data = h3i_read(in, &size, reason, sizeof(reason))))
	{
		snprintf(why, why_size, "%s: %s", in, reason);
		return FALSE;
	}
	memset(&metadata, 0, sizeof(metadata));
	if (h3pkg_is_package(data, size))
		snprintf(why, why_size, "%s is a package already", in);
	else if (!h3sf_blf_read(data, size, &blf, reason, sizeof(reason)))
		snprintf(why, why_size, "%s is not a Halo 3 saved file: %s", in, reason);
	else if ((kind = h3sf_kind(&blf, reason, sizeof(reason))) == _h3sf_kind_game_variant)
	{
		struct h3sf_game_variant *variant = malloc(sizeof(*variant));

		if (variant && h3sf_game_variant_read(data, &blf, variant, reason, sizeof(reason)))
			metadata = variant->metadata;
		else
			snprintf(why, why_size, "%s doesn't read: %s", in, variant ? reason : "out of memory");
		free(variant);
	}
	else if (kind == _h3sf_kind_map_variant)
	{
		struct h3sf_map_variant *variant = malloc(sizeof(*variant));

		if (variant && h3sf_map_variant_read(data, &blf, variant, reason, sizeof(reason)))
			metadata = variant->metadata;
		else
			snprintf(why, why_size, "%s doesn't read: %s", in, variant ? reason : "out of memory");
		free(variant);
	}
	else
		snprintf(why, why_size, "%s: %s", in, reason);
	if (metadata.file_type && !(name = h3i_package_file_name(metadata.file_type)))
		snprintf(why, why_size, "%s's file type (%d) is no game or map variant's", in, (int)metadata.file_type);
	if (name)
	{
		/* (the whole file, as the Xbox 360 keeps it: its padding after the end chunk too) */
		package_size = h3pkg_write(data, size, name, metadata.name, NULL, NULL, 0);
		if (!package_size || !(package = malloc(package_size)) ||
			h3pkg_write(data, size, name, metadata.name, NULL, package, package_size) != package_size)
		{
			snprintf(why, why_size, "the package can't be made");
		}
		else if (!h3i_write(out, package, package_size))
			snprintf(why, why_size, "%s can't be written", out);
		else
		{
			char title[64];

			h3sf_name_text(metadata.name, title, sizeof(title));
			platform_log("h3 export: \"%s\" (%s) put in an Xbox 360 content package, %lu bytes, not signed: %s", title, name,
				(unsigned long)package_size, out);
			ok = TRUE;
		}
	}
	if (!ok)
		platform_log("h3 export: no package made: %s", why);
	free(package);
	free(data);
	return ok;
}

boolean h3_export_game_variant(char const *name, char const *path, char *why, size_t why_size)
{
	struct h3sf_game_variant *file = malloc(sizeof(*file));
	unsigned char *bytes = malloc(H3SF_GAME_VARIANT_FILE_SIZE);
	char stem[64], reason[H3SF_WHY_SIZE], word[32];
	boolean ok = FALSE;

	if (!file || !bytes)
		snprintf(why, why_size, "out of memory");
	else if (!name || !name[0] || !path || !path[0])
		snprintf(why, why_size, "a game type and a file to write are both needed");
	/* an imported game variant, by its ".mpvr" name or path: written back as it came */
	else if ((strlen(name) > 5 && !strcasecmp(name + strlen(name) - 5, ".mpvr")) || strchr(name, '/') || strchr(name, '\\'))
	{
		if (!h3_import_game_variant_find(name, file, stem, sizeof(stem), reason, sizeof(reason)))
			snprintf(why, why_size, "%s %s", name, reason[0] ? reason : "is no imported game variant");
		else
			ok = TRUE;
	}
	/* a built-in variant of the level loaded: "<type> <name>" */
	else
	{
		char const *space = strchr(name, ' ');
		size_t length = space ? (size_t)(space - name) : 0;
		short type;

		if (!space || length >= sizeof(word))
			snprintf(why, why_size, "%s: a built-in game type is \"<type> <name>\", an imported one \"<name>.mpvr\"", name);
		else
		{
			memcpy(word, name, length);
			word[length] = 0;
			while (*space == ' ')
				space++;
			if ((type = h3i_type_by_word(word)) == NONE)
				snprintf(why, why_size, "%s is no Halo 3 game type", word);
			else if (!h3_variants_to_file(type, space, file))
				snprintf(why, why_size, "the level has no %s variant %s", word, space);
			else
				ok = TRUE;
		}
	}
	if (ok)
	{
		ok = FALSE;
		if (h3sf_game_variant_write(file, bytes, H3SF_GAME_VARIANT_FILE_SIZE) != H3SF_GAME_VARIANT_FILE_SIZE)
			snprintf(why, why_size, "it can't be made");
		else if (!h3i_write(path, bytes, H3SF_GAME_VARIANT_FILE_SIZE))
			snprintf(why, why_size, "%s can't be written", path);
		else
		{
			char title[64];

			h3sf_name_text(file->metadata.name, title, sizeof(title));
			platform_log("h3 export: the %s game variant \"%s\" written as an Xbox 360 file: %s", h3i_engine_name(file->engine), title, path);
			ok = TRUE;
		}
	}
	if (!ok)
		platform_log("h3 export: no game variant written: %s", why);
	free(bytes);
	free(file);
	return ok;
}

/* "<words...> <last>": the last word cut off (FALSE: fewer than two) */
static boolean h3i_last_word(char const *text, char *first, size_t first_size, char *last, size_t last_size)
{
	char const *end, *space;

	while (*text == ' ')
		text++;
	end = text + strlen(text);
	while (end > text && end[-1] == ' ')
		end--;
	for (space = end; space > text && space[-1] != ' '; space--)
		;
	if (space == end)
		return FALSE;
	snprintf(last, last_size, "%.*s", (int)(end - space), space);
	while (space > text && space[-1] == ' ')
		space--;
	snprintf(first, first_size, "%.*s", (int)(space - text), text);
	return TRUE;
}

boolean h3_export_command(char const *rest, char *why, size_t why_size)
{
	char what[H3_IMPORT_PATH_SIZE], path[H3_IMPORT_PATH_SIZE], how[400];

	while (rest && *rest == ' ')
		rest++;
	if (!rest || !rest[0])
	{
		snprintf(why, why_size, "export map [<layout>] <file> | export gametype <type> <name> <file> | export gametype <name>.mpvr <file> | "
			"export package <saved file> <package>");
		return FALSE;
	}
	if (!strncmp(rest, "map ", 4) || !strcmp(rest, "map"))
	{
		if (!h3i_last_word(rest + 3, what, sizeof(what), path, sizeof(path)))
		{
			snprintf(why, why_size, "export map [<layout>] <file>");
			return FALSE;
		}
		return h3_map_variant_export_x360(what, path, why, why_size, how, sizeof(how));
	}
	if (!strncmp(rest, "gametype ", 9))
	{
		if (!h3i_last_word(rest + 9, what, sizeof(what), path, sizeof(path)) || !what[0])
		{
			snprintf(why, why_size, "export gametype <type> <name> <file>, or <name>.mpvr <file>");
			return FALSE;
		}
		return h3_export_game_variant(what, path, why, why_size);
	}
	if (!strncmp(rest, "package ", 8))
	{
		if (!h3i_last_word(rest + 8, what, sizeof(what), path, sizeof(path)) || !what[0])
		{
			snprintf(why, why_size, "export package <saved file> <package>");
			return FALSE;
		}
		return h3_export_package(what, path, why, why_size);
	}
	snprintf(why, why_size, "export what? map, gametype or package");
	return FALSE;
}

/* ---------- the menus' import and export */

static void h3i_forge_folder(char const *leaf, char *out, size_t size)
{
	char const *forge = platform_folder(_port_folder_forge);

	snprintf(out, size, "%s/%s", forge && forge[0] ? forge : "/nonexistent", leaf);
	if (forge && forge[0])
	{
		posix_make_directory(forge);
		posix_make_directory(out);
	}
}

void h3_import_inbox_folder(char *out, size_t size)
{
	/* (HALO_H3_IMPORT_FOLDER: another folder of the player's to read - a memory stick's, say) */
	char const *setting = getenv("HALO_H3_IMPORT_FOLDER");

	if (setting && setting[0])
		snprintf(out, size, "%s", setting);
	else
		h3i_forge_folder("from_xbox360", out, size);
}

void h3_export_outbox_folder(char *out, size_t size)
{
	h3i_forge_folder("for_xbox360", out, size);
}

boolean h3_import_inbox(struct h3_import_summary *summary)
{
	char folder[H3_IMPORT_PATH_SIZE], name[256];
	struct h3_import_result *result = malloc(sizeof(*result));
	void *directory;

	memset(summary, 0, sizeof(*summary));
	h3_import_inbox_folder(folder, sizeof(folder));
	directory = result ? posix_directory_open(folder) : NULL;
	if (!directory)
	{
		snprintf(summary->why, sizeof(summary->why), "the folder %s can't be read", folder);
		free(result);
		return FALSE;
	}
	while (posix_directory_next(directory, name, sizeof(name)))
	{
		char path[H3_IMPORT_PATH_SIZE];

		/* (hidden files and a copy still being written are not the player's saved files) */
		if (name[0] == '.' || snprintf(path, sizeof(path), "%s/%s", folder, name) >= (int)sizeof(path))
			continue;
		summary->found++;
		if (!h3_import_file(path, result))
		{
			summary->refused++;
			snprintf(summary->refused_name, sizeof(summary->refused_name), "%s", name);
			snprintf(summary->why, sizeof(summary->why), "%s", result->why);
			continue;
		}
		if (result->already)
			summary->already++;
		else
			summary->imported++;
		if (result->kind == _h3_import_map_variant)
			summary->map_variants++;
		else
			summary->game_variants++;
	}
	posix_directory_close(directory);
	free(result);
	platform_log("h3 import: %s: %ld files: %ld imported, %ld here already, %ld refused (%ld map variants, %ld game variants kept)",
		folder, summary->found, summary->imported, summary->already, summary->refused, summary->map_variants,
		summary->game_variants);
	return TRUE;
}

/* (a file's name made of a title: letters, digits, '-' and '_' kept, the rest '_') */
static void h3i_file_stem(char const *title, char *out, size_t size)
{
	size_t length = 0;

	for (; title && *title && length + 1 < size; title++)
	{
		unsigned char c = (unsigned char)*title;

		out[length++] = (char)(isalnum(c) || c == '-' || c == '_' ? c : '_');
	}
	out[length] = 0;
	if (!length)
		snprintf(out, size, "unnamed");
}

boolean h3_export_outbox(char const *layout, struct h3_export_summary *summary)
{
	static char const *const words[NUMBER_OF_H3_VARIANT_TYPES] =
	{
		"slayer", "oddball", "ctf", "assault", "infection", "king", "territories", "juggernaut", "vip",
	};
	char folder[H3_IMPORT_PATH_SIZE], gametypes[H3_IMPORT_PATH_SIZE], imported[H3_IMPORT_PATH_SIZE], path[H3_IMPORT_PATH_SIZE];
	char stem[H3I_NAME_SIZE], why[H3_IMPORT_WHY_SIZE], how[400], name[256];
	long k, count = h3_variants_count();
	void *directory;

	memset(summary, 0, sizeof(*summary));
	h3_export_outbox_folder(folder, sizeof(folder));
	snprintf(summary->folder, sizeof(summary->folder), "%s", folder);
	if (snprintf(gametypes, sizeof(gametypes), "%s/gametypes", folder) >= (int)sizeof(gametypes))
	{
		snprintf(summary->why, sizeof(summary->why), "the export folder's path is too long");
		return FALSE;
	}
	posix_make_directory(gametypes);
	/* the layout: its map variant file, and a package of it */
	if (layout)
	{
		char package[H3_IMPORT_PATH_SIZE];

		h3i_file_stem(layout[0] ? layout : "map_variant", stem, sizeof(stem));
		snprintf(path, sizeof(path), "%s/%s.mvar", folder, stem);
		snprintf(package, sizeof(package), "%s/%s.pkg", folder, stem);
		if (!h3_map_variant_export_x360(layout, path, why, sizeof(why), how, sizeof(how)))
		{
			summary->failed++;
			snprintf(summary->why, sizeof(summary->why), "%s", why);
		}
		else
		{
			summary->map_variants++;
			if (h3_export_package(path, package, why, sizeof(why)))
				summary->packages++;
			else
			{
				summary->failed++;
				snprintf(summary->why, sizeof(summary->why), "%s", why);
			}
		}
	}
	/* the imported game variants, as they came */
	h3_import_game_variant_folder(imported, sizeof(imported));
	if ((directory = posix_directory_open(imported)) != NULL)
	{
		while (posix_directory_next(directory, name, sizeof(name)))
		{
			size_t length = strlen(name);

			if (length <= 5 || strcasecmp(name + length - 5, ".mpvr") ||
				snprintf(path, sizeof(path), "%s/%s", gametypes, name) >= (int)sizeof(path))
			{
				continue;
			}
			if (h3_export_game_variant(name, path, why, sizeof(why)))
				summary->game_variants++;
			else
			{
				summary->failed++;
				snprintf(summary->why, sizeof(summary->why), "%s", why);
			}
		}
		posix_directory_close(directory);
	}
	/* the level's built-in variants */
	for (k = 0; k < count; k++)
	{
		struct h3_variant_settings const *builtin = h3_variants_at(k);
		char asked[H3_VARIANT_NAME_SIZE + 16], file[H3_VARIANT_NAME_SIZE];

		if (!builtin || builtin->type < 0 || builtin->type >= NUMBER_OF_H3_VARIANT_TYPES)
			continue;
		snprintf(asked, sizeof(asked), "%s %s", words[builtin->type], builtin->name);
		h3i_file_stem(builtin->name, file, sizeof(file));
		if (snprintf(path, sizeof(path), "%s/%s_%s.mpvr", gametypes, words[builtin->type], file) >= (int)sizeof(path))
			continue;
		if (h3_export_game_variant(asked, path, why, sizeof(why)))
			summary->game_variants++;
		else
		{
			summary->failed++;
			snprintf(summary->why, sizeof(summary->why), "%s", why);
		}
	}
	platform_log("h3 export: %s: %ld map variant, %ld package, %ld game variants written as Xbox 360 files (not signed), %ld not "
		"written%s%s", folder, summary->map_variants, summary->packages, summary->game_variants, summary->failed,
		summary->failed ? ": " : "", summary->failed ? summary->why : "");
	return summary->map_variants + summary->packages + summary->game_variants > 0;
}

boolean h3_import_test_command(char const *command)
{
	char a[64], b[64], path[H3_IMPORT_PATH_SIZE];

	/* ("@equip export all DIR": every built-in variant of the level written as an Xbox 360 file in DIR, <type>_<name>.mpvr) */
	if (!strncmp(command, "@equip export all ", 18))
	{
		static char const *const words[NUMBER_OF_H3_VARIANT_TYPES] =
		{
			"slayer", "oddball", "ctf", "assault", "infection", "king", "territories", "juggernaut", "vip",
		};
		long k, written = 0, count = h3_variants_count();

		for (k = 0; k < count; k++)
		{
			struct h3_variant_settings const *builtin = h3_variants_at(k);
			char name[H3_VARIANT_NAME_SIZE + 16], why[H3_IMPORT_WHY_SIZE];

			if (!builtin || builtin->type < 0 || builtin->type >= NUMBER_OF_H3_VARIANT_TYPES)
				continue;
			snprintf(name, sizeof(name), "%s %s", words[builtin->type], builtin->name);
			snprintf(path, sizeof(path), "%s/%s_%s.mpvr", command + 18, words[builtin->type], builtin->name);
			written += h3_export_game_variant(name, path, why, sizeof(why));
		}
		platform_log("h3 export: %ld of the level's %ld built-in game variants written as Xbox 360 files in %s", written, count, command + 18);
		return TRUE;
	}
	/* ("@equip export ...": as Forge's "export", h3_export_command) */
	if (!strncmp(command, "@equip export ", 14))
	{
		char why[H3_IMPORT_WHY_SIZE];

		if (!h3_export_command(command + 14, why, sizeof(why)))
			platform_log("h3 export: %s: %s", command + 14, why);
		return TRUE;
	}
	if (strncmp(command, "@equip import", 13))
		return FALSE;
	if (sscanf(command, "@equip import write %63s %63s %899s", a, b, path) == 3)
	{
		struct h3sf_game_variant *file = malloc(sizeof(*file));
		unsigned char *bytes = malloc(H3SF_GAME_VARIANT_FILE_SIZE);
		short type = h3i_type_by_word(a);

		if (file && bytes && type != NONE && h3_variants_to_file(type, b, file) &&
			h3sf_game_variant_write(file, bytes, H3SF_GAME_VARIANT_FILE_SIZE) == H3SF_GAME_VARIANT_FILE_SIZE &&
			h3i_write(path, bytes, H3SF_GAME_VARIANT_FILE_SIZE))
		{
			platform_log("h3 import: the level's %s variant %s written as an Xbox 360 game variant file: %s", a, b, path);
		}
		else
			platform_log("h3 import: the level's %s variant %s not written (no such variant, or %s can't be written)", a, b, path);
		free(bytes);
		free(file);
		return TRUE;
	}
	if (!strcmp(command, "@equip import roundtrip"))
	{
		long k, same = 0, count = h3_variants_count();
		char saved[H3_VARIANT_NAME_SIZE];
		struct h3sf_game_variant *kept = NULL;

		/* (the imported variant set before is set again after) */
		snprintf(saved, sizeof(saved), "%s", h3_variants_imported_name());
		if (saved[0] && (kept = malloc(sizeof(*kept))) != NULL)
		{
			char stem[H3_VARIANT_NAME_SIZE], why[H3SF_WHY_SIZE], asked[H3_VARIANT_NAME_SIZE + 8];

			snprintf(asked, sizeof(asked), "%s.mpvr", saved);
			if (!h3_import_game_variant_find(asked, kept, stem, sizeof(stem), why, sizeof(why)))
			{
				free(kept);
				kept = NULL;
			}
		}
		for (k = 0; k < count; k++)
		{
			struct h3_variant_settings const *builtin = h3_variants_at(k);
			char why[200];

			if (h3i_round_trip(builtin, why, sizeof(why)))
				same++;
			else
				platform_log("h3 import: round trip: the level's variant %s (type %d) differs: %s", builtin->name, (int)builtin->type, why);
		}
		platform_log("h3 import: round trip: %ld of the level's %ld built-in game variants written as Xbox 360 files read back the same", same,
			count);
		h3_variants_imported_set(saved, kept);
		free(kept);
		return TRUE;
	}
	if (!strncmp(command, "@equip import ", 14) && command[14])
	{
		struct h3_import_result result;

		/* (the rest of the line: a path may have spaces) */
		snprintf(path, sizeof(path), "%s", command + 14);
		h3_import_file(path, &result);
		return TRUE;
	}
	return FALSE;
}
