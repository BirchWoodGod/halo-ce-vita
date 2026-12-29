/*
H2_WORKSHOP_MAPS.C

(port) Halo 2 maps from MCC's Steam Workshop, played where they lie
(h2_workshop_maps.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "h2_workshop_maps.h"
#include "h2_map_storage.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (the port's: the game's d:\ paths to the host's, and its directory reads,
which take host paths) */
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
void platform_log(const char *format, ...);

/* ---------- constants */

/* MCC's Halo 3 folder, as the game names it (h3_level.h's H3_MAPS_FOLDER) */
#define H3_WORKSHOP_STOCK_FOLDER "d:\\maps_halo3\\"

enum
{
	/* the items whose shared files are kept looked up */
	KEPT_ITEMS = 16,
	/* the shared files a map reads (see names below) */
	BASE_FILES = 16,
};

/* where an item keeps its own shared files, the first that has shared.map
(else textures.dat) taken: MCC's own layout, then without its halo2\, then
an older kit's maps\ (Halo 2 XL's, OP Weapons Mod's) */
static char const *const base_places[] = { "halo2\\h2_maps_win64_dx11", "h2_maps_win64_dx11", "maps" };

/* the shared files a Halo 2 map reads, by name (any case) */
static char const *const base_names[BASE_FILES] =
{
	"shared.map", "single_player_shared.map", "mainmenu.map", "textures.dat", "sounds_neutral.dat",
	"sounds_remastered.dat", "sounds_en.dat", "sounds_sp.dat", "sounds_de.dat", "sounds_fr.dat", "sounds_it.dat",
	"sounds_jpn.dat", "sounds_kor.dat", "sounds_cht.dat", "campaign.map", "",
};

/* Halo 3's: an item that ships shared.map keeps it in MCC's layout
(halo3\maps\, 23 of the 24 surveyed) or in maps\ (one); its shared files
are shared.map and campaign.map (20 items ship a 16 KB campaign.map) */
static char const *const h3_base_places[] = { "halo3\\maps", "maps" };
static char const *const h3_base_names[BASE_FILES] = { "shared.map", "campaign.map", "" };

/* each title's: its Workshop folder, its places, its shared files, whether
an item with textures.dat alone has a base (Halo 2's) */
struct workshop_game
{
	char const *prefix;
	char const *const *places;
	unsigned long place_count;
	char const *const *names;
	int textures_alone;
};

static struct workshop_game const games[2] =
{
	{ H2_MAP_WORKSHOP_PATH, base_places, sizeof(base_places) / sizeof(base_places[0]), base_names, 1 },
	{ H3_MAP_WORKSHOP_PATH, h3_base_places, sizeof(h3_base_places) / sizeof(h3_base_places[0]), h3_base_names, 0 },
};

/* ---------- private code */

static char lower(char c)
{
	return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

static int same_letters(char const *a, char const *b)
{
	while (*a && *b && lower(*a) == lower(*b))
		a++, b++;
	return !*a && !*b;
}

static int digits_only(char const *text, unsigned long length)
{
	unsigned long k;

	if (!length || length >= H2_WORKSHOP_ID_SIZE)
		return 0;
	for (k = 0; k < length; k++)
	{
		if (text[k] < '0' || text[k] > '9')
			return 0;
	}
	return 1;
}

/* whether the file at a game path opens */
static int game_file_exists(char const *path)
{
	FILE *file = fopen(path, "rb");

	if (!file)
		return 0;
	fclose(file);
	return 1;
}

/* the item id of a Workshop folder (d:\maps_halo2_workshop\<id>\..., or
Halo 3's), 0 if none */
static int folder_item(int game, char const *folder, char *id)
{
	unsigned long start = (unsigned long)strlen(games[game].prefix), length = 0;

	if (!h2_map_storage_folder_under(folder, games[game].prefix))
		return 0;
	while (folder[start + length] >= '0' && folder[start + length] <= '9')
		length++;
	if (!digits_only(folder + start, length) || (folder[start + length] && folder[start + length] != '\\'))
		return 0;
	memcpy(id, folder + start, length);
	id[length] = 0;
	return 1;
}

static pthread_mutex_t kept_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	struct
	{
		int game;
		char id[H2_WORKSHOP_ID_SIZE];
		/* the item's base folder (its game path, '\' at its end), "" for none */
		char base[H2_WORKSHOP_FOLDER_SIZE];
		int own_shared;
		/* each base name: 0 not asked, 1 the item has it, 2 it hasn't */
		unsigned char has[BASE_FILES];
	} items[KEPT_ITEMS];
	unsigned next;
} kept;

/* the item's slot, its base folder found the first time (the lock held) */
static long item_slot(int game, char const *id)
{
	char path[H2_WORKSHOP_FOLDER_SIZE + 32];
	long k, slot;
	unsigned long place;

	for (k = 0; k < KEPT_ITEMS; k++)
	{
		if (kept.items[k].id[0] && kept.items[k].game == game && !strcmp(kept.items[k].id, id))
			return k;
	}
	slot = (long)(kept.next++ % KEPT_ITEMS);
	memset(&kept.items[slot], 0, sizeof(kept.items[slot]));
	kept.items[slot].game = game;
	snprintf(kept.items[slot].id, sizeof(kept.items[slot].id), "%s", id);
	/* (shared.map first in each place, then textures.dat alone: Halo 2's) */
	for (k = 0; k < 1 + games[game].textures_alone && !kept.items[slot].base[0]; k++)
	{
		for (place = 0; place < games[game].place_count; place++)
		{
			snprintf(path, sizeof(path), "%s%s\\%s\\%s", games[game].prefix, id, games[game].places[place],
				k == 0 ? "shared.map" : "textures.dat");
			if (game_file_exists(path))
			{
				snprintf(kept.items[slot].base, sizeof(kept.items[slot].base), "%s%s\\%s\\", games[game].prefix, id,
					games[game].places[place]);
				kept.items[slot].own_shared = k == 0;
				break;
			}
		}
	}
	platform_log("%s workshop: item %s: %s%s", game ? "h3" : "h2", id,
		kept.items[slot].base[0] ? "its own shared files in " : "MCC's shared files", kept.items[slot].base);
	return slot;
}

/* a level's folder, prefix<item id>\ (kept: the pointer stays good) */
static char const *level_folder(int game, char const *level)
{
	static char folders[2][KEPT_ITEMS][H2_WORKSHOP_FOLDER_SIZE];
	static unsigned next[2];
	char id[H2_WORKSHOP_ID_SIZE], stem[H2_WORKSHOP_STEM_SIZE], folder[H2_WORKSHOP_FOLDER_SIZE];
	char const *answer = NULL;
	long k;

	if (!h2_workshop_level_parse(level, id, stem, sizeof(stem)))
		return NULL;
	snprintf(folder, sizeof(folder), "%s%s\\", games[game].prefix, id);
	pthread_mutex_lock(&kept_lock);
	for (k = 0; k < KEPT_ITEMS && !answer; k++)
	{
		if (!strcmp(folders[game][k], folder))
			answer = folders[game][k];
	}
	if (!answer)
	{
		k = (long)(next[game]++ % KEPT_ITEMS);
		snprintf(folders[game][k], sizeof(folders[game][k]), "%s", folder);
		answer = folders[game][k];
	}
	pthread_mutex_unlock(&kept_lock);
	return answer;
}

static char const *base_folder(int game, char const *map_folder, char const *file, char const *stock)
{
	char id[H2_WORKSHOP_ID_SIZE], path[H2_WORKSHOP_FOLDER_SIZE + 64];
	char const *answer = stock;
	long slot, name;

	if (!file || !folder_item(game, map_folder, id))
		return stock;
	for (name = 0; name < BASE_FILES && games[game].names[name][0] && !same_letters(games[game].names[name], file); name++)
		;
	pthread_mutex_lock(&kept_lock);
	slot = item_slot(game, id);
	if (kept.items[slot].base[0])
	{
		/* (a file that isn't one of the shared files: asked each time) */
		if (name >= BASE_FILES || !games[game].names[name][0])
		{
			snprintf(path, sizeof(path), "%s%s", kept.items[slot].base, file);
			if (game_file_exists(path))
				answer = kept.items[slot].base;
		}
		else
		{
			if (!kept.items[slot].has[name])
			{
				snprintf(path, sizeof(path), "%s%s", kept.items[slot].base, file);
				kept.items[slot].has[name] = game_file_exists(path) ? 1 : 2;
			}
			if (kept.items[slot].has[name] == 1)
				answer = kept.items[slot].base;
		}
	}
	pthread_mutex_unlock(&kept_lock);
	return answer;
}

static int has_own_shared(int game, char const *map_folder)
{
	char id[H2_WORKSHOP_ID_SIZE];
	int own;

	if (!folder_item(game, map_folder, id))
		return 0;
	pthread_mutex_lock(&kept_lock);
	own = kept.items[item_slot(game, id)].own_shared;
	pthread_mutex_unlock(&kept_lock);
	return own;
}

/* ---------- public code */

int h2_workshop_level_parse(char const *level, char *id, char *stem, unsigned long stem_size)
{
	char const *name = level, *at, *separator;
	unsigned long length;

	if (!level || !level[0])
		return 0;
	if ((separator = strrchr(level, '\\')) != NULL)
		name = separator + 1;
	if (!(at = strrchr(name, '@')) || at == name || !digits_only(at + 1, (unsigned long)strlen(at + 1)))
		return 0;
	length = (unsigned long)(at - name);
	if (length >= stem_size)
		return 0;
	memcpy(stem, name, length);
	stem[length] = 0;
	snprintf(id, H2_WORKSHOP_ID_SIZE, "%s", at + 1);
	return 1;
}

int h2_workshop_level_name(char const *id, char const *stem, char *level, unsigned long size)
{
	unsigned long id_length = id ? (unsigned long)strlen(id) : 0, room;

	if (!digits_only(id, id_length) || !stem || !stem[0] || id_length + 2 > H2_WORKSHOP_LEVEL_LETTERS)
		return 0;
	room = H2_WORKSHOP_LEVEL_LETTERS - 1 - id_length;
	return snprintf(level, size, "%.*s@%s", (int)room, stem, id) < (int)size;
}

char const *h2_workshop_level_folder(char const *level)
{
	return level_folder(0, level);
}

char const *h2_workshop_base_folder(char const *map_folder, char const *file, char const *stock)
{
	return base_folder(0, map_folder, file, stock);
}

int h2_workshop_has_own_shared(char const *map_folder)
{
	return has_own_shared(0, map_folder);
}

char const *h3_workshop_level_folder(char const *level)
{
	return level_folder(1, level);
}

char const *h3_workshop_base_folder(char const *map_folder, char const *file, char const *stock)
{
	return base_folder(1, map_folder, file, stock);
}

int h3_workshop_has_own_shared(char const *map_folder)
{
	return has_own_shared(1, map_folder);
}

char const *h3_workshop_shared_folder(char const *map_folder, char const *file)
{
	if (!h3_map_storage_workshop_folder(map_folder))
		return map_folder;
	return base_folder(1, map_folder, file, H3_WORKSHOP_STOCK_FOLDER);
}
