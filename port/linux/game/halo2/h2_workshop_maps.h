/*
H2_WORKSHOP_MAPS.H

(port) Halo 2 maps from MCC's Steam Workshop, played where they lie: the
item's folder in the player's Steam library (steamapps/workshop/content/
976730/<item id>/), never copied.

A Workshop map is the level <file>@<item id>: the map file's name (the part
of it that fits a level's 31 letters with the id) and its item, so it is
never taken for a stock level or another item's of the same file name. Its
file, d:\maps_halo2_workshop\<id>\<level>.map, is the item's .map of that
name wherever the item keeps it (maps\, Maps\, halo2\, ...): the port's
path translation finds it (xbox_files.c, steam_workshop_item_map).

Its shared files (shared.map, single_player_shared.map, mainmenu.map,
textures.dat, the sounds_*.dat) come from one place, decided from the files
the item has, never from ModInfo.json's HasSharedFiles or its app versions,
which don't match the files (220 items surveyed):
- an item that ships shared.map (10.5% of items with their own changed one,
  1.4% with a stock copy): that folder, for that item's own maps only. It
  is looked for in halo2\h2_maps_win64_dx11\, then h2_maps_win64_dx11\,
  then maps\. A file it doesn't ship (sounds, often) is MCC's;
- an item that ships textures.dat but no shared.map (one item): its
  textures.dat, MCC's for the rest;
- every other item (85%): MCC's. Most of those maps are stored whole and
  read no shared file at all.
A map whose tags don't line up with the shared.map chosen is refused when
it is opened (h2_cache.c's mcc_shared_tags_match).

Halo 3's Workshop maps the same way: the level <file>@<item id>, its
folder d:\maps_halo3_workshop\<id>\, its shared files (shared.map and
campaign.map) the item's own when it ships shared.map (in halo3\maps\ or
maps\), else MCC's (272 items surveyed: 85.7% ship no base and keep every
page in the map itself; 8.8% ship their own shared.map, which their maps
read clean only against).

Plain C over the game's file paths (d:\...) and the port's directory reads.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H2_WORKSHOP_MAPS_H
#define __H2_WORKSHOP_MAPS_H

/* ---------- constants */

enum
{
	H2_WORKSHOP_ID_SIZE = 24,
	H2_WORKSHOP_FOLDER_SIZE = 256,
	H2_WORKSHOP_STEM_SIZE = 64,
	/* a level's name, as a cache file's header holds it: 31 letters */
	H2_WORKSHOP_LEVEL_LETTERS = 31,
	H2_WORKSHOP_WHY_SIZE = 160,
};

/* ---------- prototypes/H2_WORKSHOP_MAPS.C */

/* a level's name (its last part after \), <file>@<item id>: the item's id
(digits, H2_WORKSHOP_ID_SIZE) and the file's name as written (possibly cut
short, stem_size bytes); 0 if it is not one */
int h2_workshop_level_parse(char const *level, char *id, char *stem, unsigned long stem_size);

/* the level's name for an item's map file stem: <stem>@<id>, the stem cut to
fit H2_WORKSHOP_LEVEL_LETTERS; 0 if it doesn't fit at all */
int h2_workshop_level_name(char const *id, char const *stem, char *level, unsigned long size);

/* a Workshop level's folder, d:\maps_halo2_workshop\<item id>\ (the port
finds <level>.map in it wherever the item keeps the file: xbox_files.c,
steam_workshop_item_map); NULL for another level. The pointer stays good */
char const *h2_workshop_level_folder(char const *level);

/* the folder (the game's name, '\' at its end) a map in Workshop folder
`map_folder` reads shared file `file` (shared.map, textures.dat, ...) from:
its item's when the item ships it, else `stock` (MCC's). The pointer stays
good for the run */
char const *h2_workshop_base_folder(char const *map_folder, char const *file, char const *stock);

/* whether the item of Workshop folder `map_folder` ships its own shared.map */
int h2_workshop_has_own_shared(char const *map_folder);

/* Halo 3's: a Workshop level's folder, d:\maps_halo3_workshop\<item id>\ */
char const *h3_workshop_level_folder(char const *level);

/* Halo 3's: the folder a map in Workshop folder `map_folder` reads shared file
`file` (shared.map, campaign.map) from: its item's when the item ships it,
else `stock` (MCC's) */
char const *h3_workshop_base_folder(char const *map_folder, char const *file, char const *stock);

/* Halo 3's: whether the item ships its own shared.map */
int h3_workshop_has_own_shared(char const *map_folder);

/* (h3_cache.c) the folder a Halo 3 map in `map_folder` reads shared file
`file` from: a Workshop item's map's h3_workshop_base_folder (MCC's Halo 3
folder the stock one), any other map's own folder */
char const *h3_workshop_shared_folder(char const *map_folder, char const *file);

#endif
