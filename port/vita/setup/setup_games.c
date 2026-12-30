/*
SETUP_GAMES.C

What is ready to play on the card (setup_games.h).

A compiled level's folder is judged the way the game judges it when the
level is opened, but only by what can be read in a moment:

- its manifest.txt names the map it was made from (source_map, source_size,
  set): that map has to be in the title's maps folder for its set
  (maps_halo3_xbox360, maps_halo3_mcc, maps_halo3; maps_halo2_xbox,
  maps_halo2_mcc, maps_halo2) at that size. The game also checks the map's
  sum, which reads the whole map: not done here;
- a Halo 3 level's tag image (<level>.h3level, version 4) names each of its
  modules' maker's version in its head: the BSP, the bitmaps, the light (the
  heavy ones: minutes of making on the Vita) and the tags (which the Vita
  makes itself in seconds when the level is opened). A level without the
  image is an older folder's;
- a Halo 2 level's manifest names its format and make version (the Vita
  cannot make a campaign level itself).

A level's name is read from the player's own files as the desktop Setup's
MAKE VITA MAPS reads it (the game's port/linux/src/launcher.c,
vita_map_shown_name): Halo 3's from the maps folder's info/<level>.mapinfo,
Halo 2's from its Xbox map's scenario.
*/

#include "setup_games.h"
#include "setup_words.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the tag image's head, as the game's h3_level.c writes it: "3lvl", the
version, and at 168 the module count, then each module's number, version
and key (16 bytes), in SETUP_GAMES_VERSION_*'s order */
#define IMAGE_MAGIC 0x6C766C33UL
#define IMAGE_VERSION 4
#define IMAGE_MODULES 168
#define IMAGE_HEAD 256
#define IMAGE_MODULE_COUNT 4

static const char *const title_folders[SETUP_GAMES_TITLES] = { "halo2", "halo3" };
/* a title's maps folders: its sets' (the manifest's "set"), then the older
single folder */
static const struct { const char *set, *folder; } map_folders[SETUP_GAMES_TITLES][3] =
{
	{ { "xbox", "maps_halo2_xbox" }, { "mcc", "maps_halo2_mcc" }, { "", "maps_halo2" } },
	{ { "xbox360", "maps_halo3_xbox360" }, { "mcc", "maps_halo3_mcc" }, { "", "maps_halo3" } },
};

static unsigned long word_at(const unsigned char *bytes)
{
	return (unsigned long)bytes[0] | (unsigned long)bytes[1] << 8 | (unsigned long)bytes[2] << 16 |
		(unsigned long)bytes[3] << 24;
}

/* a manifest's "key value" line; 0 if it has none */
static int manifest_value(const char *text, const char *key, char *value, size_t size)
{
	size_t length = strlen(key);
	const char *line = text;

	value[0] = 0;
	while (line && *line)
	{
		if (!strncmp(line, key, length) && line[length] == ' ')
		{
			snprintf(value, size, "%.*s", (int)strcspn(line + length + 1, "\r\n"), line + length + 1);
			return 1;
		}
		line = strchr(line, '\n');
		if (line)
			line++;
	}
	return 0;
}

static int manifest_read(const char *folder, const char *name, char *text, size_t size)
{
	char path[640];
	FILE *file;
	size_t length;

	snprintf(path, sizeof(path), "%s/%s/manifest.txt", folder, name);
	file = fopen(path, "rb");
	if (!file)
		return 0;
	length = fread(text, 1, size - 1, file);
	text[length] = 0;
	fclose(file);
	return 1;
}

static int halo3_level_made(const char *folder, const char *name, const unsigned long *versions, int *image)
{
	unsigned char head[IMAGE_HEAD];
	char path[640];
	FILE *file;
	int module, state = 0;

	*image = 0;
	snprintf(path, sizeof(path), "%s/%s/%s.h3level", folder, name, name);
	file = fopen(path, "rb");
	if (!file)
		return 0;
	if (fread(head, 1, sizeof(head), file) != sizeof(head) || word_at(head) != IMAGE_MAGIC)
	{
		fclose(file);
		return 0;
	}
	fclose(file);
	*image = 1;
	/* (an image from before the modules: all of it is one version's) */
	if (word_at(head + 4) != IMAGE_VERSION || word_at(head + IMAGE_MODULES) != IMAGE_MODULE_COUNT)
		return 2;
	for (module = 0; module < IMAGE_MODULE_COUNT; module++)
	{
		const unsigned char *entry = head + IMAGE_MODULES + 4 + module * 16;

		if (word_at(entry) != (unsigned long)module)
			return 2;
		if (word_at(entry + 4) != versions[module])
			state = module == SETUP_GAMES_VERSION_TAGS ? (state > 1 ? state : 1) : 2;
	}
	return state;
}

static int halo2_level_made(const char *folder, const char *name, const unsigned long *versions)
{
	char text[2048], format[32], make[32];

	if (!manifest_read(folder, name, text, sizeof(text)) || !manifest_value(text, "format", format, sizeof(format)) ||
		!manifest_value(text, "make_version", make, sizeof(make)))
		return 0;
	return strtoul(format, NULL, 10) != versions[SETUP_GAMES_VERSION_HALO2_FORMAT] ||
		strtoul(make, NULL, 10) != versions[SETUP_GAMES_VERSION_HALO2_MAKE] ? 2 : 0;
}

int setup_games_level_made(int title, const char *folder, const char *name, const unsigned long *versions)
{
	int image;

	return title == SETUP_GAMES_HALO3 ? halo3_level_made(folder, name, versions, &image) :
		halo2_level_made(folder, name, versions);
}

/* ---------- a level's map and name */

static long long file_size(const char *path)
{
	FILE *file = fopen(path, "rb");
	long long size = -1;

	if (!file)
		return -1;
	if (!fseek(file, 0, SEEK_END))
		size = (long long)ftell(file);
	fclose(file);
	return size;
}

/* 32 UTF-16 characters as plain text: the faces' ASCII, '?' for the rest */
static void text16(const unsigned char *at, int big, char *out, size_t size)
{
	size_t used = 0;
	int index;

	for (index = 0; index < 32 && used + 1 < size; index++)
	{
		unsigned int c = big ? (unsigned int)at[2 * index] << 8 | at[2 * index + 1] :
			(unsigned int)at[2 * index + 1] << 8 | at[2 * index];

		if (!c)
			break;
		out[used++] = c >= 0x20 && c < 0x7F ? (char)c : '?';
	}
	out[used] = 0;
}

/* Halo 3: the maps folder's info/<level>.mapinfo, 'levl' at 0x30, its
English name at 0x44 (32 UTF-16 big-endian characters); a "$..." placeholder
is no name */
static void halo3_name(const char *maps, const char *level, char *out, size_t size)
{
	unsigned char data[0x84];
	char path[640];
	FILE *file;

	snprintf(path, sizeof(path), "%s/info/%s.mapinfo", maps, level);
	file = fopen(path, "rb");
	if (!file)
		return;
	if (fread(data, 1, sizeof(data), file) == sizeof(data) && !memcmp(data + 0x30, "levl", 4) &&
		!(data[0x44] == 0 && data[0x45] == '$'))
		text16(data + 0x44, 1, out, size);
	fclose(file);
}

/* Halo 2's Xbox maps: the scenario's level data (scenario +0x398, a block
of count and address), its multiplayer block (+0x10), the element's English
name at +0x0C (32 UTF-16 characters). The map's header gives the tag index
(offset 0x10, size 0x14) and the tag data's size and the resident size
(0x18, 0x1C): the tag data follows the index in the file and lies at
0x80061000 + resident - its size in the map's addresses; the index's word 8
is the tag table's address, word 12 the scenario's handle (its low half the
entry, 16 bytes: group, handle, address, size). MCC's maps (compressed) give
no name */
static void halo2_name(const char *map, char *out, size_t size)
{
	const unsigned long base = 0x80061000UL;
	unsigned char header[0x20], index[0x20], entry[16], block[8], element[0x4C];
	unsigned long index_offset, index_size, data_size, resident, data_address, tags, handle, address;
	FILE *file = fopen(map, "rb");
	int ok;

	if (!file)
		return;
#define MAP_AT(at, into) ((at) >= data_address && (at) - data_address < data_size && \
	!fseek(file, (long)(index_offset + index_size + ((at) - data_address)), SEEK_SET) && \
	fread(into, 1, sizeof(into), file) == sizeof(into))
	ok = fread(header, 1, sizeof(header), file) == sizeof(header) && !memcmp(header, "daeh", 4);
	index_offset = ok ? word_at(header + 0x10) : 0;
	index_size = word_at(header + 0x14);
	data_size = word_at(header + 0x18);
	resident = word_at(header + 0x1C);
	data_address = (base + resident - data_size) & 0xFFFFFFFFUL;
	ok = ok && index_size >= sizeof(index) && resident >= data_size && !fseek(file, (long)index_offset, SEEK_SET) &&
		fread(index, 1, sizeof(index), file) == sizeof(index) && !memcmp(index + 0x1C, "sgat", 4);
	tags = ok ? word_at(index + 8) : 0;
	handle = word_at(index + 12);
	ok = ok && tags >= base && tags - base + 16 * ((handle & 0xFFFF) + 1) <= index_size &&
		!fseek(file, (long)(index_offset + tags - base + 16 * (handle & 0xFFFF)), SEEK_SET) &&
		fread(entry, 1, sizeof(entry), file) == sizeof(entry) && !memcmp(entry, "rncs", 4);
	address = ok ? (word_at(entry + 8) + 0x398) & 0xFFFFFFFFUL : 0;
	ok = ok && MAP_AT(address, block) && word_at(block) >= 1;
	address = ok ? (word_at(block + 4) + 0x10) & 0xFFFFFFFFUL : 0;
	ok = ok && MAP_AT(address, block) && word_at(block) >= 1;
	address = ok ? word_at(block + 4) : 0;
	if (ok && MAP_AT(address, element))
		text16(element + 0x0C, 0, out, size);
#undef MAP_AT
	fclose(file);
}

/* the level's map found at the manifest's size (and its name read from the
files beside it); 0: not on the card */
static int level_map(const struct setup_games_places *places, struct setup_games_level *level, const char *manifest)
{
	char source[128], size_text[32], set[32], maps[600], path[800];
	long long size;
	int pass, index, found = 0;

	if (!manifest_value(manifest, "source_map", source, sizeof(source)) || strchr(source, '/') || strchr(source, '\\'))
		snprintf(source, sizeof(source), "%s.map", level->folder);
	manifest_value(manifest, "source_size", size_text, sizeof(size_text));
	manifest_value(manifest, "set", set, sizeof(set));
	/* (the manifest's set's folder first, then the others) */
	for (pass = 0; pass < 2 && !found; pass++)
	{
		for (index = 0; index < 3 && !found; index++)
		{
			if ((pass == 0) != !strcmp(set, map_folders[level->title][index].set))
				continue;
			snprintf(maps, sizeof(maps), "%s/%s", places->data_folder, map_folders[level->title][index].folder);
			snprintf(path, sizeof(path), "%s/%s", maps, source);
			size = file_size(path);
			if (size < 0)
				continue;
			if (level->title == SETUP_GAMES_HALO3)
				halo3_name(maps, level->folder, level->name, sizeof(level->name));
			else
				halo2_name(path, level->name, sizeof(level->name));
			found = !size_text[0] || strtoull(size_text, NULL, 10) == (unsigned long long)size;
			if (found)
				snprintf(level->set, sizeof(level->set), "%s", map_folders[level->title][index].set);
		}
	}
	/* (a Halo 3 level whose map is gone may still have its name on the card) */
	for (index = 0; !found && !level->name[0] && level->title == SETUP_GAMES_HALO3 && index < 3; index++)
	{
		snprintf(maps, sizeof(maps), "%s/%s", places->data_folder, map_folders[level->title][index].folder);
		halo3_name(maps, level->folder, level->name, sizeof(level->name));
	}
	return found;
}

static int level_order(const void *a, const void *b)
{
	const struct setup_games_level *first = a, *second = b;

	return first->title != second->title ? first->title - second->title : strcmp(first->folder, second->folder);
}

static int halo_maps_ready(const char *folder)
{
	unsigned char header[0x800];
	char path[640];
	FILE *file;
	int ready = 0;

	snprintf(path, sizeof(path), "%s/ui.map", folder);
	file = fopen(path, "rb");
	if (!file)
		return 0;
	/* (an Xbox map: "head", cache version 5, "foot") */
	if (fread(header, 1, sizeof(header), file) == sizeof(header))
		ready = !memcmp(header, "daeh", 4) && !memcmp(header + 0x7FC, "toof", 4) && word_at(header + 4) == 5;
	fclose(file);
	return ready;
}

/* (build.py: the campaigns off, Halo 3's maps that do not fit the Vita yet) */
#ifndef VITA_CAMPAIGN_OFF
#define VITA_CAMPAIGN_OFF 0
#endif
#ifndef VITA_H3_HIDDEN_MAPS
#define VITA_H3_HIDDEN_MAPS ""
#endif

/* whether a comma list names a level, case aside */
static int list_names(const char *list, const char *level)
{
	const size_t length = strlen(level);

	while (length && *list)
	{
		const char *end = strchr(list, ',');
		const size_t size = end ? (size_t)(end - list) : strlen(list);
		size_t at;

		for (at = 0; at < size && at < length && (list[at] | 0x20) == (level[at] | 0x20); at++)
			;
		if (size == length && at == length)
			return 1;
		list += size + (end ? 1 : 0);
	}
	return 0;
}

int setup_games_level_closed(int title, const char *level, int campaign, const char **why)
{
	if (why)
		*why = NULL;
	if (!level || !level[0])
		return 0;
	if (title == SETUP_GAMES_HALO3 && list_names(VITA_H3_HIDDEN_MAPS, level))
	{
		if (why)
			*why = WORDS_MAP_LATER;
		return 2;
	}
	if (VITA_CAMPAIGN_OFF && (campaign > 0 || (campaign < 0 && level[0] >= '0' && level[0] <= '9')))
	{
		if (why)
			*why = WORDS_CAMPAIGN_LATER;
		return 1;
	}
	return 0;
}

void setup_games_scan(const struct setup_games_places *places, struct setup_games *games)
{
	int title;

	memset(games, 0, sizeof(*games));
	games->halo_ready = places->halo_maps && halo_maps_ready(places->halo_maps);
	games->modes = places->versions != NULL;
	for (title = 0; title < SETUP_GAMES_TITLES; title++)
	{
		char folder[600], manifest[2048];
		DIR *directory;
		struct dirent *entry;

		snprintf(folder, sizeof(folder), "%s/vitamaps/%s", places->data_folder, title_folders[title]);
		directory = opendir(folder);
		while (directory && (entry = readdir(directory)) != NULL && games->count < SETUP_GAMES_MAXIMUM_LEVELS)
		{
			struct setup_games_level *level = &games->levels[games->count];
			int image = 0, made;

			/* (a level's folder is its name: no dot in it) */
			if (strchr(entry->d_name, '.') || strlen(entry->d_name) > 48 ||
				!manifest_read(folder, entry->d_name, manifest, sizeof(manifest)))
				continue;
			memset(level, 0, sizeof(*level));
			level->title = title;
			snprintf(level->folder, sizeof(level->folder), "%s", entry->d_name);
			if (!level_map(places, level, manifest))
				level->state = SETUP_LEVEL_NO_MAP;
			else if (!places->versions)
				level->state = SETUP_LEVEL_READY;
			else
			{
				made = title == SETUP_GAMES_HALO3 ? halo3_level_made(folder, level->folder, places->versions, &image) :
					halo2_level_made(folder, level->folder, places->versions);
				level->state = made == 2 || (title == SETUP_GAMES_HALO3 && !image) ? SETUP_LEVEL_SEND_AGAIN :
					SETUP_LEVEL_READY;
			}
			if (setup_games_level_closed(title, level->folder, -1, NULL))
				level->state = SETUP_LEVEL_CLOSED;
			if (!level->name[0])
				memcpy(level->name, level->folder, sizeof(level->name));
			games->count++;
		}
		if (directory)
			closedir(directory);
	}
	qsort(games->levels, (size_t)games->count, sizeof(games->levels[0]), level_order);
	for (title = 0; title < games->count; title++)
	{
		const struct setup_games_level *level = &games->levels[title];

		if (level->state == SETUP_LEVEL_READY)
			games->ready[level->title]++;
		else if (level->state == SETUP_LEVEL_SEND_AGAIN)
			games->send_again[level->title]++;
		else if (level->state == SETUP_LEVEL_CLOSED)
			games->closed[level->title]++;
		else
			games->no_map[level->title]++;
	}
}
