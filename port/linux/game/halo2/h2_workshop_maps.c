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

/* the item id of a Workshop folder (d:\maps_halo2_workshop\<id>\...), 0 if none */
static int folder_item(char const *folder, char *id)
{
	unsigned long start = (unsigned long)strlen(H2_MAP_WORKSHOP_PATH), length = 0;

	if (!h2_map_storage_workshop_folder(folder))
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
static long item_slot(char const *id)
{
	char path[H2_WORKSHOP_FOLDER_SIZE + 32];
	long k, slot;
	unsigned long place;

	for (k = 0; k < KEPT_ITEMS; k++)
	{
		if (kept.items[k].id[0] && !strcmp(kept.items[k].id, id))
			return k;
	}
	slot = (long)(kept.next++ % KEPT_ITEMS);
	memset(&kept.items[slot], 0, sizeof(kept.items[slot]));
	snprintf(kept.items[slot].id, sizeof(kept.items[slot].id), "%s", id);
	/* (shared.map first in each place, then textures.dat alone) */
	for (k = 0; k < 2 && !kept.items[slot].base[0]; k++)
	{
		for (place = 0; place < sizeof(base_places) / sizeof(base_places[0]); place++)
		{
			snprintf(path, sizeof(path), "%s%s\\%s\\%s", H2_MAP_WORKSHOP_PATH, id, base_places[place],
				k == 0 ? "shared.map" : "textures.dat");
			if (game_file_exists(path))
			{
				snprintf(kept.items[slot].base, sizeof(kept.items[slot].base), "%s%s\\%s\\", H2_MAP_WORKSHOP_PATH, id,
					base_places[place]);
				kept.items[slot].own_shared = k == 0;
				break;
			}
		}
	}
	platform_log("h2 workshop: item %s: %s%s", id, kept.items[slot].base[0] ? "its own shared files in " : "MCC's shared files",
		kept.items[slot].base);
	return slot;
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
	static char folders[KEPT_ITEMS][H2_WORKSHOP_FOLDER_SIZE];
	static unsigned next;
	char id[H2_WORKSHOP_ID_SIZE], stem[H2_WORKSHOP_STEM_SIZE], folder[H2_WORKSHOP_FOLDER_SIZE];
	char const *answer = NULL;
	long k;

	if (!h2_workshop_level_parse(level, id, stem, sizeof(stem)))
		return NULL;
	snprintf(folder, sizeof(folder), "%s%s\\", H2_MAP_WORKSHOP_PATH, id);
	pthread_mutex_lock(&kept_lock);
	for (k = 0; k < KEPT_ITEMS && !answer; k++)
	{
		if (!strcmp(folders[k], folder))
			answer = folders[k];
	}
	if (!answer)
	{
		k = (long)(next++ % KEPT_ITEMS);
		snprintf(folders[k], sizeof(folders[k]), "%s", folder);
		answer = folders[k];
	}
	pthread_mutex_unlock(&kept_lock);
	return answer;
}

char const *h2_workshop_base_folder(char const *map_folder, char const *file, char const *stock)
{
	char id[H2_WORKSHOP_ID_SIZE], path[H2_WORKSHOP_FOLDER_SIZE + 64];
	char const *answer = stock;
	long slot, name;

	if (!file || !folder_item(map_folder, id))
		return stock;
	for (name = 0; name < BASE_FILES && base_names[name][0] && !same_letters(base_names[name], file); name++)
		;
	pthread_mutex_lock(&kept_lock);
	slot = item_slot(id);
	if (kept.items[slot].base[0])
	{
		/* (a file that isn't one of the shared files: asked each time) */
		if (name >= BASE_FILES || !base_names[name][0])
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

int h2_workshop_has_own_shared(char const *map_folder)
{
	char id[H2_WORKSHOP_ID_SIZE];
	int own;

	if (!folder_item(map_folder, id))
		return 0;
	pthread_mutex_lock(&kept_lock);
	own = kept.items[item_slot(id)].own_shared;
	pthread_mutex_unlock(&kept_lock);
	return own;
}
