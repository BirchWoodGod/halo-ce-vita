/*
WORKSHOP_MAP_LIST.H

(port) The Halo 2 and Halo 3 maps of the player's installed MCC Workshop
items, as the games' own map pickers list them: Halo 2's map select and level
select (h2_menu_make.c), Halo 3's SELECT MAP (h3_menu.c) and its basic front
end's maps (h3_menu_basic.c). Each row is a level the game plays by name,
<file>@<item id> (h2_workshop_maps.h), read where the item lies.

What a row is:
- a multiplayer map: each entry of the item's MultiplayerMaps whose
  ScenarioFile names a .map in the item. Its name, description and pictures
  are the per-map JSON's (Title, Description, Images: Large, Thumbnail,
  LoadingScreen), in the player's language where the JSON has it, else
  Neutral; the item's own Title and Description when the map's are empty;
- (Halo 2) a campaign item: one row for the item, its levels the stock
  levels they replace. Its name and description are CampaignInfo.json's,
  else ModInfo.json's; it starts at its first level in the campaign's order,
  and plays on through the item's next levels (h2_campaign.c).

Which rows there are, and in what order:
- an item whose author asked that it stay in MCC (hooks->opted_out, the map
  blacklist's Workshop ids) has no rows at all, and is only counted;
- a map the game can't play (hooks->refused, with its one line: the loaders'
  checks, halo2_mode.c's halo2_mode_workshop_map) is kept with refused set,
  for the caller to leave out or show as it shows such maps;
- the multiplayer maps first, by name (any case; then item id, then file),
  then the campaign items by name. Only an item's Engine's title is read
  (Halo2, Halo3: never Halo2A or Halo3ODST).

The JSON is the item makers' text: odd or missing values are passed over.
Plain C over host paths, for tools/test_workshop_map_list.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __WORKSHOP_MAP_LIST_H
#define __WORKSHOP_MAP_LIST_H

/* ---------- constants */

enum
{
	/* the most rows a list holds */
	WORKSHOP_MAP_LIST_MOST = 64,
	WORKSHOP_MAP_LIST_LEVEL_SIZE = 64,
	WORKSHOP_MAP_LIST_ID_SIZE = 24,
	WORKSHOP_MAP_LIST_STEM_SIZE = 64,
	WORKSHOP_MAP_LIST_NAME_SIZE = 128,
	WORKSHOP_MAP_LIST_DESCRIPTION_SIZE = 512,
	WORKSHOP_MAP_LIST_PATH_SIZE = 1024,
	WORKSHOP_MAP_LIST_WHY_SIZE = 160,
	/* a row's pictures: Images' Large, Thumbnail and LoadingScreen, in that order */
	WORKSHOP_MAP_LIST_PICTURES = 3,
	/* a level's name holds 31 letters (h2_workshop_maps.h's H2_WORKSHOP_LEVEL_LETTERS) */
	WORKSHOP_MAP_LIST_LEVEL_LETTERS = 31,
	/* the largest picture file read (workshop_map_list_read_file) */
	WORKSHOP_MAP_LIST_LARGEST_PICTURE = 16 << 20,
};

/* ---------- structures */

struct workshop_map_entry
{
	/* the level the game plays: <file>@<item id> (a campaign item's: its first level's) */
	char level[WORKSHOP_MAP_LIST_LEVEL_SIZE];
	char item_id[WORKSHOP_MAP_LIST_ID_SIZE];
	/* the .map file's name, without .map, as the JSON names it */
	char stem[WORKSHOP_MAP_LIST_STEM_SIZE];
	/* 0: a multiplayer map; 1: (Halo 2) a campaign item */
	int campaign;
	/* (UTF-8) */
	char name[WORKSHOP_MAP_LIST_NAME_SIZE];
	char description[WORKSHOP_MAP_LIST_DESCRIPTION_SIZE];
	/* the pictures that are there (host paths), "" for none */
	char pictures[WORKSHOP_MAP_LIST_PICTURES][WORKSHOP_MAP_LIST_PATH_SIZE];
	/* the game can't play it: why, in one line */
	int refused;
	char why[WORKSHOP_MAP_LIST_WHY_SIZE];
};

struct workshop_map_list_hooks
{
	/* whether the item's author asked that it stay in MCC */
	int (*opted_out)(char const *item_id, void *context);
	/* whether the game can't play the level (title 2 or 3): 1 and why */
	int (*refused)(int title, char const *level, char *why, unsigned long why_size, void *context);
	/* the player's language code ("en", "es-MX"; NULL: Neutral) */
	char const *language;
	void *context;
};

/* ---------- prototypes/WORKSHOP_MAP_LIST.C */

/* title's (2, 3) rows of the items in content folders (each a Steam
library's steamapps/workshop/content/976730, host paths; an item seen in
two is the first's), at most `most`, into entries: how many. *opted_out
(if not NULL): the items left out because their authors asked */
int workshop_map_list_build(int title, char const *const *content_folders, int folder_count,
	struct workshop_map_list_hooks const *hooks, struct workshop_map_entry *entries, int most, int *opted_out);

/* a picture file's bytes (a host path), at most WORKSHOP_MAP_LIST_LARGEST_PICTURE:
NULL if it can't be read. Freed with workshop_map_list_free_file */
unsigned char *workshop_map_list_read_file(char const *path, long *size);
void workshop_map_list_free_file(unsigned char *data);

/* the entry's first picture that decodes (decode: the image decoder, as
posix_ui_image_decode_up_to), halved while a side is over largest: RGBA,
freed as decode's are; NULL for none */
unsigned char *workshop_map_list_picture(struct workshop_map_entry const *entry, int largest,
	unsigned char *(*decode)(unsigned char const *data, int size, int largest, int *width, int *height), int *width, int *height);

/* ---------- prototypes/HALO2_MODE.C */

/* (builds with the modes and MCC's maps) the rows of title's (2, 3) map
pickers while that game is played: the Steam libraries' items (the game's
own only with STEAM'S MCC MAPS off), opted-out items left out, and the maps
the game can't play left out too, each said once in the log: how many,
at most `most`, into entries. 0 elsewhere */
int halo2_mode_workshop_maps(int title, struct workshop_map_entry *entries, int most);

#endif
