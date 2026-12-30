/*
WORKSHOP_MAP_LIST.C

(port) The Halo 2 and Halo 3 maps of the player's installed MCC Workshop
items, for the games' map pickers: see workshop_map_list.h.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "workshop_map_list.h"
#include "mcc_custom_map.h"
#include "../../src/mcc_json.h" /* port: our own JSON lookups, json_reader.h */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (the C library's own files: these are host paths, never the game's d:\
paths that the port's fopen takes) */
#undef fopen

/* (posix_files.c and the Windows platform's) */
void *posix_directory_open(const char *path);
int posix_directory_next(void *directory, char *name, unsigned long name_size);
void posix_directory_close(void *directory);

/* ---------- constants */

enum
{
	/* the most items looked at, and their ids' and folders' sizes */
	MOST_ITEMS = 1024,
	/* the most MultiplayerMaps or CampaignMaps entries read from one item */
	MOST_ITEM_MAPS = 128,
	/* how far below the item's folder its maps are looked for (maps, Maps,
	halo2, h2_maps_win64_dx11, halo3\maps: steam_workshop_item_map's) */
	MAP_DEPTH = 3,
};

/* Halo 2's campaign levels, in the campaign's order (h2_campaign.c's) */
static char const *const campaign_levels[] =
{
	"00a_introduction", "01a_tutorial", "01b_spacestation", "03a_oldmombasa", "03b_newmombasa", "04a_gasgiant",
	"04b_floodlab", "05a_deltaapproach", "05b_deltatowers", "06a_sentinelwalls", "06b_floodzone", "07a_highcharity",
	"08a_deltacliffs", "07b_forerunnership", "08b_deltacontrol",
};
enum { CAMPAIGN_LEVELS = sizeof(campaign_levels) / sizeof(*campaign_levels) };

/* the shared files an item may ship beside its maps: never a level */
static char const *const shared_maps[] = { "shared", "single_player_shared", "mainmenu", "campaign" };

/* ---------- small helpers */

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

static int compare_letters(char const *a, char const *b)
{
	while (*a && lower(*a) == lower(*b))
	{
		a++;
		b++;
	}
	return (int)(unsigned char)lower(*a) - (int)(unsigned char)lower(*b);
}

static int digits(char const *text)
{
	size_t length = strlen(text), k;

	if (!length || length >= WORKSHOP_MAP_LIST_ID_SIZE)
		return 0;
	for (k = 0; k < length; k++)
	{
		if (text[k] < '0' || text[k] > '9')
			return 0;
	}
	return 1;
}

static void copy_text(char *out, size_t size, char const *text)
{
	snprintf(out, size, "%s", text ? text : "");
}

/* whether a file's stem is one a level's name can hold: letters, digits, _ - . */
static int level_letters(char const *stem)
{
	char const *c;

	for (c = stem; *c; c++)
	{
		if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_' || *c == '-' ||
			*c == '.'))
		{
			return 0;
		}
	}
	return stem[0] != 0;
}

static int is_shared_map(char const *name, size_t length)
{
	size_t k;

	for (k = 0; k < sizeof(shared_maps) / sizeof(*shared_maps); k++)
	{
		if (strlen(shared_maps[k]) == length && !strncmp(name, shared_maps[k], length))
			return 1;
	}
	return 0;
}

/* a folder's .map files named stem (any case), depth folders below too:
how many; the first's name as it is spelled, without .map, into spelled */
static int maps_named(char const *folder, int depth, char const *stem, char *spelled, size_t spelled_size)
{
	void *directory = posix_directory_open(folder);
	char name[256], child[WORKSHOP_MAP_LIST_PATH_SIZE], lowered[256];
	size_t stem_length = strlen(stem);
	int count = 0;

	if (!directory)
		return 0;
	while (posix_directory_next(directory, name, sizeof(name)))
	{
		size_t length = strlen(name), k;

		if (!length || name[0] == '.' || snprintf(child, sizeof(child), "%s/%s", folder, name) >= (int)sizeof(child))
			continue;
		for (k = 0; k <= length && k < sizeof(lowered); k++)
			lowered[k] = lower(name[k]);
		lowered[sizeof(lowered) - 1] = 0;
		if (length > 4 && !strcmp(lowered + length - 4, ".map"))
		{
			if (length - 4 == stem_length && !is_shared_map(lowered, length - 4) && !strncmp(lowered, stem, stem_length))
			{
				if (!count && stem_length < spelled_size)
				{
					memcpy(spelled, name, stem_length);
					spelled[stem_length] = 0;
				}
				count++;
			}
			continue;
		}
		if (depth > 0)
		{
			void *inside = posix_directory_open(child);

			if (inside)
			{
				char other[WORKSHOP_MAP_LIST_STEM_SIZE];

				posix_directory_close(inside);
				count += maps_named(child, depth - 1, stem, count ? other : spelled, count ? sizeof(other) : spelled_size);
			}
		}
	}
	posix_directory_close(directory);
	return count;
}

/* ---------- the items */

struct item_folder
{
	char id[WORKSHOP_MAP_LIST_ID_SIZE];
	char folder[WORKSHOP_MAP_LIST_PATH_SIZE];
};

static int item_compare(void const *a, void const *b)
{
	char const *x = ((struct item_folder const *)a)->id, *y = ((struct item_folder const *)b)->id;
	size_t lx = strlen(x), ly = strlen(y);

	return lx != ly ? (lx < ly ? -1 : 1) : strcmp(x, y);
}

/* (a list being built) */
struct build
{
	int title;
	struct workshop_map_list_hooks const *hooks;
	struct workshop_map_entry *entries;
	int most, count;
};

/* the level of a file's stem in item id: <stem>@<id>, the stem cut to fit
WORKSHOP_MAP_LIST_LEVEL_LETTERS (h2_workshop_level_name's rule) */
static int level_name(char const *id, char const *stem, char *level, size_t size)
{
	size_t id_length = strlen(id), room;

	if (!digits(id) || !stem[0] || id_length + 2 > WORKSHOP_MAP_LIST_LEVEL_LETTERS)
		return 0;
	room = WORKSHOP_MAP_LIST_LEVEL_LETTERS - 1 - id_length;
	return snprintf(level, size, "%.*s@%s", (int)room, stem, id) < (int)size;
}

/* a row for a map of an item: its level, its texts and pictures, whether it
can't be played; NULL if the list is full or the level is listed already */
static struct workshop_map_entry *row_add(struct build *build, char const *id, char const *stem, int found, int campaign)
{
	struct workshop_map_entry *entry;
	char level[WORKSHOP_MAP_LIST_LEVEL_SIZE];
	int k;

	if (build->count >= build->most)
		return NULL;
	level[0] = 0;
	if (level_letters(stem))
		level_name(id, stem, level, sizeof(level));
	for (k = 0; level[0] && k < build->count; k++)
	{
		if (same_letters(build->entries[k].level, level))
			return NULL;
	}
	entry = &build->entries[build->count++];
	memset(entry, 0, sizeof(*entry));
	copy_text(entry->level, sizeof(entry->level), level);
	copy_text(entry->item_id, sizeof(entry->item_id), id);
	copy_text(entry->stem, sizeof(entry->stem), stem);
	entry->campaign = campaign;
	if (found == 0)
		snprintf(entry->why, sizeof(entry->why), "Workshop item %s has no map named %s.", id, stem);
	else if (found > 1)
		snprintf(entry->why, sizeof(entry->why), "Workshop item %s has more than one map named %s.", id, stem);
	else if (!level[0])
		snprintf(entry->why, sizeof(entry->why), "Its file name has characters a level name can't have.");
	entry->refused = entry->why[0] != 0;
	return entry;
}

/* a per-map JSON's pictures (Images' Large, Thumbnail, LoadingScreen) that are in the item */
static void pictures_read(char const *item, char const *text, int length, struct workshop_map_entry *entry)
{
	static char const *const names[WORKSHOP_MAP_LIST_PICTURES] = { "Large", "Thumbnail", "LoadingScreen" };
	char const *path[3];
	char relative[MCC_CUSTOM_MAP_RELATIVE_SIZE];
	int k;

	path[0] = "Images";
	path[2] = NULL;
	for (k = 0; k < WORKSHOP_MAP_LIST_PICTURES; k++)
	{
		path[1] = names[k];
		entry->pictures[k][0] = 0;
		if (mcc_json_string(text, length, path, relative, sizeof(relative)) && relative[0] &&
			!mcc_custom_map_package_path(item, relative, entry->pictures[k], sizeof(entry->pictures[k])))
		{
			entry->pictures[k][0] = 0;
		}
	}
}

/* an item's JSON file (its folder's relative path): its text and length; NULL if there is none */
static char *item_json(char const *item, char const *relative, int *length)
{
	char path[WORKSHOP_MAP_LIST_PATH_SIZE];
	char *text;

	*length = 0;
	if (!mcc_custom_map_package_path(item, relative, path, sizeof(path)) || !(text = mcc_custom_map_read_text(path, length)))
		return NULL;
	if (!mcc_json_valid(text, *length))
	{
		mcc_custom_map_free_text(text);
		return NULL;
	}
	return text;
}

/* the entries of a list in a JSON (MultiplayerMaps, CampaignMaps): how many, into a calloc'd array (freed by the caller) */
static int json_list(char const *text, int length, char const *const *path, char (**list)[MCC_CUSTOM_MAP_RELATIVE_SIZE])
{
	int count;

	*list = (char (*)[MCC_CUSTOM_MAP_RELATIVE_SIZE])calloc(MOST_ITEM_MAPS, sizeof(**list));
	if (!*list)
		return 0;
	count = mcc_json_strings(text, length, path, (*list)[0], sizeof((*list)[0]), sizeof((*list)[0]), MOST_ITEM_MAPS);
	return count > 0 ? count : 0;
}

static void multiplayer_rows(struct build *build, char const *id, char const *item, char const *mod_info, int mod_length,
	char const *item_name, char const *item_description)
{
	static char const *const maps_path[] = { "GameModContents", "MultiplayerMaps", NULL };
	static char const *const scenario_path[] = { "ScenarioFile", NULL };
	char (*list)[MCC_CUSTOM_MAP_RELATIVE_SIZE];
	int count = json_list(mod_info, mod_length, maps_path, &list), k;

	for (k = 0; k < count; k++)
	{
		char scenario[256], stem[MCC_CUSTOM_MAP_STEM_SIZE], spelled[WORKSHOP_MAP_LIST_STEM_SIZE];
		struct workshop_map_entry *entry;
		char *text;
		int length, found;

		if (!(text = item_json(item, list[k], &length)))
			continue;
		if (mcc_json_string(text, length, scenario_path, scenario, sizeof(scenario)) && mcc_custom_map_scenario_stem(scenario, stem))
		{
			found = maps_named(item, MAP_DEPTH, stem, spelled, sizeof(spelled));
			if ((entry = row_add(build, id, found >= 1 ? spelled : stem, found, 0)) != NULL)
			{
				if (!mcc_custom_map_localized(text, length, "Title", build->hooks ? build->hooks->language : NULL, entry->name,
					sizeof(entry->name)))
				{
					copy_text(entry->name, sizeof(entry->name), item_name[0] ? item_name : entry->stem);
				}
				if (!mcc_custom_map_localized(text, length, "Description", build->hooks ? build->hooks->language : NULL,
					entry->description, sizeof(entry->description)))
				{
					copy_text(entry->description, sizeof(entry->description), item_description);
				}
				pictures_read(item, text, length, entry);
			}
		}
		mcc_custom_map_free_text(text);
	}
	free(list);
}

static int campaign_index(char const *stem)
{
	int k;

	for (k = 0; k < CAMPAIGN_LEVELS; k++)
	{
		if (same_letters(stem, campaign_levels[k]))
			return k;
	}
	return -1;
}

/* (Halo 2) a campaign item's row: its first level in the campaign's order
that is in the item, CampaignInfo.json's texts (else ModInfo.json's), the
first level's pictures (else any of its levels') */
static void campaign_row(struct build *build, char const *id, char const *item, char const *item_name,
	char const *item_description)
{
	static char const *const maps_path[] = { "CampaignMaps", NULL };
	static char const *const scenario_path[] = { "ScenarioFile", NULL };
	char const *language = build->hooks ? build->hooks->language : NULL;
	char name[WORKSHOP_MAP_LIST_NAME_SIZE], description[WORKSHOP_MAP_LIST_DESCRIPTION_SIZE];
	char spelled[WORKSHOP_MAP_LIST_STEM_SIZE], first[WORKSHOP_MAP_LIST_STEM_SIZE];
	char (*list)[MCC_CUSTOM_MAP_RELATIVE_SIZE] = NULL;
	struct workshop_map_entry *entry, pictures;
	int length, count = 0, k, best = -1, pictures_of = -1;
	char *info = item_json(item, "CampaignInfo.json", &length);

	copy_text(name, sizeof(name), item_name);
	copy_text(description, sizeof(description), item_description);
	memset(&pictures, 0, sizeof(pictures));
	if (info)
	{
		char text[WORKSHOP_MAP_LIST_NAME_SIZE];

		if (mcc_custom_map_localized(info, length, "Title", language, text, sizeof(text)))
			copy_text(name, sizeof(name), text);
		if (mcc_custom_map_localized(info, length, "Description", language, description, sizeof(description)))
			;
		else
			copy_text(description, sizeof(description), item_description);
		count = json_list(info, length, maps_path, &list);
	}
	/* (its levels, by their JSON: the first in the campaign's order whose map is in the item) */
	for (k = 0; k < count; k++)
	{
		char scenario[256], stem[MCC_CUSTOM_MAP_STEM_SIZE];
		char *text;
		int map_length, index;

		if (!(text = item_json(item, list[k], &map_length)))
			continue;
		if (mcc_json_string(text, map_length, scenario_path, scenario, sizeof(scenario)) &&
			mcc_custom_map_scenario_stem(scenario, stem) && (index = campaign_index(stem)) >= 0 &&
			maps_named(item, MAP_DEPTH, stem, spelled, sizeof(spelled)) == 1)
		{
			struct workshop_map_entry these;

			memset(&these, 0, sizeof(these));
			pictures_read(item, text, map_length, &these);
			if (best < 0 || index < best)
			{
				best = index;
				copy_text(first, sizeof(first), spelled);
			}
			/* (the pictures: the first level's that has any) */
			if ((these.pictures[0][0] || these.pictures[1][0] || these.pictures[2][0]) && (pictures_of < 0 || index < pictures_of))
			{
				pictures = these;
				pictures_of = index;
			}
		}
		mcc_custom_map_free_text(text);
	}
	free(list);
	if (info)
		mcc_custom_map_free_text(info);
	/* (no level its JSON names is there - H2A Third Person's names "all" -: its maps by their files, stock levels' names) */
	for (k = 0; best < 0 && k < CAMPAIGN_LEVELS; k++)
	{
		if (maps_named(item, MAP_DEPTH, campaign_levels[k], spelled, sizeof(spelled)) == 1)
		{
			best = k;
			copy_text(first, sizeof(first), spelled);
		}
	}
	if (best < 0)
		return;
	if ((entry = row_add(build, id, first, 1, 1)) == NULL)
		return;
	copy_text(entry->name, sizeof(entry->name), name[0] ? name : id);
	copy_text(entry->description, sizeof(entry->description), description);
	memcpy(entry->pictures, pictures.pictures, sizeof(entry->pictures));
}

static void item_rows(struct build *build, char const *id, char const *item, int *opted_out)
{
	static char const *const engine_path[] = { "Engine", NULL };
	static char const *const has_campaign_path[] = { "GameModContents", "HasCampaign", NULL };
	char engine[32], item_name[WORKSHOP_MAP_LIST_NAME_SIZE], item_description[WORKSHOP_MAP_LIST_DESCRIPTION_SIZE];
	char path[WORKSHOP_MAP_LIST_PATH_SIZE];
	char const *language = build->hooks ? build->hooks->language : NULL;
	int length, has_campaign = 0, first = build->count, k;
	char *mod_info = item_json(item, "ModInfo.json", &length);

	if (!mod_info)
		return;
	if (!mcc_json_string(mod_info, length, engine_path, engine, sizeof(engine)) ||
		strcmp(engine, build->title == 3 ? "Halo3" : "Halo2"))
	{
		mcc_custom_map_free_text(mod_info);
		return;
	}
	/* (its author asked that it stay in MCC: none of its maps) */
	if (build->hooks && build->hooks->opted_out && build->hooks->opted_out(id, build->hooks->context))
	{
		if (opted_out)
			(*opted_out)++;
		mcc_custom_map_free_text(mod_info);
		return;
	}
	if (!mcc_custom_map_localized(mod_info, length, "Title", language, item_name, sizeof(item_name)))
		item_name[0] = 0;
	if (!mcc_custom_map_localized(mod_info, length, "Description", language, item_description, sizeof(item_description)))
		item_description[0] = 0;
	multiplayer_rows(build, id, item, mod_info, length, item_name, item_description);
	mcc_json_boolean(mod_info, length, has_campaign_path, &has_campaign);
	mcc_custom_map_free_text(mod_info);
	if (build->title == 2 && (has_campaign || mcc_custom_map_package_path(item, "CampaignInfo.json", path, sizeof(path))))
		campaign_row(build, id, item, item_name, item_description);
	/* (whether the game can play each: the loaders' own checks) */
	for (k = first; k < build->count; k++)
	{
		struct workshop_map_entry *entry = &build->entries[k];

		if (!entry->refused && build->hooks && build->hooks->refused &&
			build->hooks->refused(build->title, entry->level, entry->why, sizeof(entry->why), build->hooks->context))
		{
			entry->refused = 1;
			if (!entry->why[0])
				copy_text(entry->why, sizeof(entry->why), "It can't be played here.");
		}
	}
}

static int entry_compare(void const *a, void const *b)
{
	struct workshop_map_entry const *x = (struct workshop_map_entry const *)a, *y = (struct workshop_map_entry const *)b;
	size_t lx = strlen(x->item_id), ly = strlen(y->item_id);
	int order;

	if (x->campaign != y->campaign)
		return x->campaign ? 1 : -1;
	if ((order = compare_letters(x->name, y->name)) != 0)
		return order;
	if (lx != ly)
		return lx < ly ? -1 : 1;
	if ((order = strcmp(x->item_id, y->item_id)) != 0)
		return order;
	return compare_letters(x->stem, y->stem);
}

/* ---------- public code */

int workshop_map_list_build(int title, char const *const *content_folders, int folder_count,
	struct workshop_map_list_hooks const *hooks, struct workshop_map_entry *entries, int most, int *opted_out)
{
	struct item_folder *items;
	struct build build;
	int item_count = 0, f, k;

	if (opted_out)
		*opted_out = 0;
	if ((title != 2 && title != 3) || !entries || most <= 0)
		return 0;
	if (!(items = (struct item_folder *)calloc(MOST_ITEMS, sizeof(*items))))
		return 0;
	/* (each library's items, an id seen in an earlier library passed over) */
	for (f = 0; content_folders && f < folder_count; f++)
	{
		void *directory = content_folders[f] ? posix_directory_open(content_folders[f]) : NULL;
		char name[256];

		while (directory && posix_directory_next(directory, name, sizeof(name)) && item_count < MOST_ITEMS)
		{
			struct item_folder *item = &items[item_count];

			if (!digits(name))
				continue;
			for (k = 0; k < item_count && strcmp(items[k].id, name); k++)
				;
			if (k < item_count ||
				snprintf(item->folder, sizeof(item->folder), "%s/%s", content_folders[f], name) >= (int)sizeof(item->folder))
			{
				continue;
			}
			copy_text(item->id, sizeof(item->id), name);
			item_count++;
		}
		if (directory)
			posix_directory_close(directory);
	}
	qsort(items, (size_t)item_count, sizeof(*items), item_compare);
	build.title = title;
	build.hooks = hooks;
	build.entries = entries;
	build.most = most;
	build.count = 0;
	for (k = 0; k < item_count && build.count < most; k++)
		item_rows(&build, items[k].id, items[k].folder, opted_out);
	free(items);
	qsort(entries, (size_t)build.count, sizeof(*entries), entry_compare);
	return build.count;
}

unsigned char *workshop_map_list_read_file(char const *path, long *size)
{
	FILE *file = path && path[0] ? fopen(path, "rb") : NULL;
	unsigned char *data = NULL;
	long length;

	*size = 0;
	if (!file)
		return NULL;
	if (fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) > 0 && length <= WORKSHOP_MAP_LIST_LARGEST_PICTURE &&
		fseek(file, 0, SEEK_SET) == 0 && (data = (unsigned char *)malloc((size_t)length)) != NULL)
	{
		if (fread(data, 1, (size_t)length, file) == (size_t)length)
			*size = length;
		else
		{
			free(data);
			data = NULL;
		}
	}
	fclose(file);
	return data;
}

void workshop_map_list_free_file(unsigned char *data)
{
	free(data);
}

unsigned char *workshop_map_list_picture(struct workshop_map_entry const *entry, int largest,
	unsigned char *(*decode)(unsigned char const *data, int size, int largest, int *width, int *height), int *width, int *height)
{
	unsigned char *rgba = NULL;
	int p, w = 0, h = 0;

	*width = *height = 0;
	for (p = 0; entry && decode && p < WORKSHOP_MAP_LIST_PICTURES && !rgba; p++)
	{
		long size = 0;
		unsigned char *data = workshop_map_list_read_file(entry->pictures[p], &size);

		if (data)
		{
			rgba = decode(data, (int)size, 4096, &w, &h);
			workshop_map_list_free_file(data);
			if (rgba && (w <= 0 || h <= 0))
				rgba = NULL;
		}
	}
	/* (halved, each pixel the mean of four, in place: the decoder's buffer kept) */
	while (rgba && largest > 0 && (w > largest || h > largest) && w > 1 && h > 1)
	{
		int half_w = w / 2, half_h = h / 2, x, y, c;

		for (y = 0; y < half_h; y++)
		{
			for (x = 0; x < half_w; x++)
			{
				for (c = 0; c < 4; c++)
				{
					unsigned char const *top = rgba + 4 * ((2 * y) * w + 2 * x) + c, *bottom = top + 4 * w;

					rgba[4 * (y * half_w + x) + c] = (unsigned char)(((unsigned)top[0] + top[4] + bottom[0] + bottom[4] + 2) / 4);
				}
			}
		}
		w = half_w, h = half_h;
	}
	if (rgba)
		*width = w, *height = h;
	return rgba;
}
