/*
MCC_CUSTOM_MAP.H

(port) What a Halo 2 or Halo 3 map file is: one of the title's stock maps,
or a custom map (an MCC Workshop item's, or one copied in by hand). A map's
identity is its package and its file's stem, never its header's name or its
scenario's path: Coldsnap's header says snowbound and its scenario is
levels\multi\snowbound\snowbound, and it is still Coldsnap.

- The package: the map file (links followed) in a folder named maps whose
  parent holds a ModInfo.json for the title's engine (Halo2, Halo3), the
  layout of a Workshop item (steamapps/workshop/content/976730/<item>/).
  Its ModVersion and HostedModIds.SteamWorkshopId (else the folder's name,
  when it is a number) are read, and the per-map JSON of MultiplayerMaps
  whose ScenarioFile's last part is the file's stem. ScenarioFile is either
  a stem ("coldsnap") or a path with / or \ ("levels/mod_levels/koi_r9_walk/
  koi_swamp"): both come to the same stem.
- Custom: the map has a package, or its stem is not one of the title's
  stock maps (mcc_custom_map_stock). A stock stem with no package is the
  stock map.
- The shown name, description and pictures come from the per-map JSON
  (Title, Description, Images), in the player's language where the JSON has
  it, else Neutral; the item's own Title when the map's has none.

The JSON is the item makers' text: files too large, odd values or paths
that leave the package are passed over, never followed.

Plain C, for tools/test_mcc_custom_map.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __MCC_CUSTOM_MAP_H
#define __MCC_CUSTOM_MAP_H

/* ---------- constants */

enum
{
	MCC_CUSTOM_MAP_STEM_SIZE = 64,
	MCC_CUSTOM_MAP_NAME_SIZE = 256,
	MCC_CUSTOM_MAP_DESCRIPTION_SIZE = 2048,
	MCC_CUSTOM_MAP_RELATIVE_SIZE = 128,
	MCC_CUSTOM_MAP_PATH_SIZE = 1024,
	/* the largest ModInfo.json or per-map JSON read */
	MCC_CUSTOM_MAP_MAXIMUM_JSON = 256 * 1024,
	/* the most MultiplayerMaps entries looked through */
	MCC_CUSTOM_MAP_MAXIMUM_MAPS = 256,
};

/* ---------- structures */

struct mcc_custom_map
{
	/* 2 (Halo 2) or 3 (Halo 3) */
	int title;
	/* not the title's stock map */
	int custom;
	/* the file's name without .map, in lower case */
	char stem[MCC_CUSTOM_MAP_STEM_SIZE];
	/* the package folder (host path), "" for none */
	char package[MCC_CUSTOM_MAP_PATH_SIZE];
	/* its Workshop item, 0 for none */
	unsigned long long workshop_id;
	/* its ModVersion: major, minor, patch */
	unsigned short version[3];
	/* the per-map JSON (package-relative, / separators), "" for none:
	listed in MultiplayerMaps, so a multiplayer map */
	char map_json[MCC_CUSTOM_MAP_RELATIVE_SIZE];
	/* the name and description shown (UTF-8), "" for none */
	char name[MCC_CUSTOM_MAP_NAME_SIZE];
	char description[MCC_CUSTOM_MAP_DESCRIPTION_SIZE];
	/* Images: Large, Thumbnail, LoadingScreen (package-relative, /
	separators), "" for none */
	char large[MCC_CUSTOM_MAP_RELATIVE_SIZE];
	char thumbnail[MCC_CUSTOM_MAP_RELATIVE_SIZE];
	char loading[MCC_CUSTOM_MAP_RELATIVE_SIZE];
};

/* ---------- prototypes/MCC_CUSTOM_MAP.C */

/* whether stem (any case) is one of title's stock maps (2: Halo 2's, the
Xbox's and MCC's; 3: Halo 3's, ODST's and their menus and shared maps) */
int mcc_custom_map_stock(int title, char const *stem);

/* ScenarioFile's stem: its last part after / or \, without ".map", in lower
case, into stem (MCC_CUSTOM_MAP_STEM_SIZE); 0 if it isn't a plain name */
int mcc_custom_map_scenario_stem(char const *scenario_file, char *stem);

/* what the map file at path (a host path) is, for title; language is the
player's language code ("en", "es", "pt-BR"; NULL or "": Neutral only).
0 if path has no file name; else 1, map filled */
int mcc_custom_map_read(int title, char const *path, char const *language, struct mcc_custom_map *map);

/* the same, kept: read again when the file's size changes, or after a few seconds */
int mcc_custom_map_find(int title, char const *path, char const *language, struct mcc_custom_map *map);

/* (joins: halo2_mode_map_identity) SHA-256 of the map's package metadata,
made as Halo 1's MCC maps' is (docs/mcc.md): the text "MCC package metadata
1", then ModInfo.json and the map's JSON, sorted by their paths (lower case,
/ separators), each as its path, a zero byte, its length (4 bytes,
little-endian) and its bytes. All zero for a map with no package or no JSON
of its own: 1 if made */
int mcc_custom_map_metadata_digest(struct mcc_custom_map const *map, unsigned char digest[32]);

/* the map's whole digest: SHA-256 over the text "MCC custom map 1", the
file's size (8 bytes, little-endian), every byte of the file at path, then
the metadata digest (above). Kept for the path while the file's size and
its first and last 64 KB stay the same. 0 if the file can't be read */
int mcc_custom_map_digest(char const *path, struct mcc_custom_map const *map, unsigned char digest[32]);

/* (workshop_map_list.c) a package-relative path (/ or \ between plain
names, never absolute or "..") found in package, each part in any case: its
host path into out (size); 0 if it isn't there */
int mcc_custom_map_package_path(char const *package, char const *relative, char *out, unsigned long size);

/* a JSON file's text (NUL ended, a byte order mark left out) and its length;
NULL if it can't be read or is over MCC_CUSTOM_MAP_MAXIMUM_JSON. Freed with
mcc_custom_map_free_text */
char *mcc_custom_map_read_text(char const *path, int *length);
void mcc_custom_map_free_text(char *text);

/* a localized text of the JSON's root (member: Title, Description) in the
player's language, else Neutral, into out (size); 0 if neither is there */
int mcc_custom_map_localized(char const *text, int length, char const *member, char const *language, char *out,
	unsigned long size);

#endif
