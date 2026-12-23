/*
HALO2_FILES.C

Where the player's own Halo 2 files are, for Halo 2 mode
(port/linux/game/halo2_mode.c), and Halo 3's for Halo 3 mode. Halo 3: ODST's
too: its maps are Halo 3's engine's (the same cache files, a few tag layouts
apart: port/linux/game/halo2/h3_level.c), so with ODST's id picked Halo 3
mode plays them, and halo3_files_folder gives ODST's folder.

Two places, in this order:
- a folder beside maps in the data root, one per set of files: maps_halo2_mcc
  (a copy of, or a link to, MCC's halo2/h2_maps_win64_dx11 folder) and
  maps_halo2_xbox (the Xbox game's maps); Halo 3's maps_halo3_mcc and
  maps_halo3_xbox360. The older single folder, maps_halo2 or maps_halo3,
  still counts, its files' set told by its shared.map. With more than one
  here: the set HALO_FILES_SET names (mcc, xbox, xbox360), else MCC's, else
  the first found;
- MCC's install in a Steam library, found as the Workshop maps' shared files
  are (steam_workshop.c), and read in place: nothing is copied.

A folder counts once it holds shared.map, which every Halo 2 map needs, and
that shared.map is the game's own (content_map_kind_of: all three MCC
games' maps are version 13, told apart by where the header ends); a Halo 3
folder also holds one of Halo 3's own levels. In MCC's install, when its
usual folder isn't the game's, a game folder or one below it that is.
What a found folder lacks that the game uses (mainmenu.map; textures.dat
for MCC's Halo 2) is logged and asked of halo2_files_missing; a place
passed over is logged with why.
*/

#include "halo2_files.h"
#include "platform.h"
#include "posix.h"
#include "steam_workshop.h"
#include "../game/content_map_header.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#ifdef HALO_HALO2

const char *config_string(const char *name);

/* (per game: [0] Halo 2's, [1] Halo 3's, [2] Halo 3: ODST's) */
static struct
{
	int searched;
	int found_local;
	char found[STEAM_WORKSHOP_PATH_SIZE];
	/* the found folder is the data root's older single folder itself (its
	game paths then need no translating: halo2_files_in_place), and its
	files' set (CONTENT_MAP_KIND_*) */
	int found_in_place;
	int kind;
	char found_name[64];
	/* what the found folder lacks that the game's maps use, by file name
	(", " between): mainmenu.map, textures.dat */
	char missing[64];
} games[3];
static const char *const game_folders[3] = {HALO2_FILES_FOLDER, HALO3_FILES_FOLDER, HALO3ODST_FILES_FOLDER};
/* each game's folders in the data root by set, newest names first (the
older single folder last, holding either set) */
static const char *const game_set_folders[3][3] =
{
	{ HALO2_FILES_FOLDER_MCC, HALO2_FILES_FOLDER_XBOX, HALO2_FILES_FOLDER },
	{ HALO3_FILES_FOLDER_MCC, HALO3_FILES_FOLDER_XBOX360, HALO3_FILES_FOLDER },
	{ HALO3ODST_FILES_FOLDER, NULL, NULL },
};
static const char *const game_mcc_folders[3] = {HALO2_FILES_MCC_FOLDER, HALO3_FILES_MCC_FOLDER, HALO3ODST_FILES_MCC_FOLDER};
static const char *const game_names[3] = {"halo2: the player's Halo 2", "halo3: the player's Halo 3",
	"halo3odst: the player's Halo 3: ODST"};
static const char *const game_titles[3] = {"Halo 2", "Halo 3", "Halo 3: ODST"};

/* Halo 3's own levels by their files' names, its campaign's and its
multiplayer maps': none is the name of a level of Halo 2, ODST, Reach or
Halo 4 (Halo 2's zanzibar, lockout and midship, which Halo 3 reused, are
left out). MCC's Halo 3 and ODST headers may be alike, so a Halo 3 folder
also holds one of these (Project Ark's ark_files.c) */
static const char *const halo3_levels[] =
{
	"010_jungle.map", "020_base.map", "030_outskirts.map", "040_voi.map", "050_floodvoi.map",
	"070_waste.map", "100_citadel.map", "110_hc.map", "120_halo.map",
	"armory.map", "bunkerworld.map", "chill.map", "chillout.map", "construct.map", "cyberdyne.map",
	"deadlock.map", "descent.map", "docks.map", "fortress.map", "ghosttown.map", "guardian.map",
	"isolation.map", "riverworld.map", "salvation.map", "sandbox.map", "shrine.map", "sidewinder.map",
	"snowbound.map", "spacecamp.map", "warehouse.map"
};

/* ODST's own levels by their files' names (the hub, its missions and its
two cinematics): none is a level of Halo 2, Halo 3, Reach or Halo 4. Its
shared.map reads as Halo 3's (the same header), so an ODST folder holds one
of these, and a Halo 3 folder one of Halo 3's */
static const char *const halo3odst_levels[] =
{
	"c100.map", "c200.map", "h100.map", "l200.map", "l300.map",
	"sc100.map", "sc110.map", "sc120.map", "sc130.map", "sc140.map", "sc150.map"
};

static int has_file(const char *folder, const char *name)
{
	char on_disk[256];

	return posix_find_entry_case_insensitive(folder, name, on_disk, sizeof(on_disk));
}

static int holds_any(const char *folder, const char *const *names, size_t count)
{
	size_t index;

	for (index = 0; index < count; index++)
	{
		if (has_file(folder, names[index]))
			return 1;
	}
	return 0;
}

static int holds_halo3_level(const char *folder)
{
	return holds_any(folder, halo3_levels, sizeof(halo3_levels) / sizeof(*halo3_levels));
}

static int holds_halo3odst_level(const char *folder)
{
	return holds_any(folder, halo3odst_levels, sizeof(halo3odst_levels) / sizeof(*halo3odst_levels));
}

static int is_folder(const char *path)
{
	struct posix_file_information information;

	return posix_stat(path, &information) == 0 && (information.flags & _posix_file_is_directory);
}

/* the kind (content_map_kind_of) of the folder's shared.map, or
CONTENT_MAP_KIND_UNKNOWN when it has none or it is no cache file */
static int shared_map_kind(const char *folder)
{
	static unsigned char header[CONTENT_MAP_KIND_HEADER_SIZE];
	char on_disk[256], path[STEAM_WORKSHOP_PATH_SIZE];
	FILE *file;
	size_t got;

	if (!posix_find_entry_case_insensitive(folder, "shared.map", on_disk, sizeof(on_disk)) ||
		snprintf(path, sizeof(path), "%s/%s", folder, on_disk) >= (int)sizeof(path) || !(file = fopen(path, "rb")))
	{
		return CONTENT_MAP_KIND_UNKNOWN;
	}
	got = fread(header, 1, sizeof(header), file);
	fclose(file);
	return content_map_kind_of(header, got, NULL);
}

/* whether a folder holds the game's maps: its shared.map is that game's
(Halo 2's from MCC or the Xbox; Halo 3's from MCC or the Xbox 360, with one
of Halo 3's own levels beside it; ODST's as Halo 3's, with one of ODST's
own levels beside it); why not in why (why_size bytes) */
static int holds_maps(int game, const char *folder, char *why, size_t why_size)
{
	int kind, ok;
	const char *other;

	if (!has_file(folder, "shared.map"))
	{
		snprintf(why, why_size, "no shared.map");
		return 0;
	}
	kind = shared_map_kind(folder);
	ok = game == 0 ? kind == CONTENT_MAP_KIND_HALO2_MCC || kind == CONTENT_MAP_KIND_HALO2_XBOX :
		kind == CONTENT_MAP_KIND_HALO3_MCC || kind == CONTENT_MAP_KIND_HALO3_X360;
	if (!ok)
	{
		other = content_map_kind_game(kind);
		if (other)
			snprintf(why, why_size, "its shared.map is %s's", other);
		else
			snprintf(why, why_size, "its shared.map is not %s's", game_titles[game]);
		return 0;
	}
	if (game == 1 && !holds_halo3_level(folder))
	{
		snprintf(why, why_size, "none of Halo 3's own levels");
		return 0;
	}
	if (game == 2 && !holds_halo3odst_level(folder))
	{
		snprintf(why, why_size, "none of ODST's own levels");
		return 0;
	}
	return 1;
}

/* what the folder lacks that the game's maps use, into missing (", "
between, "" for nothing): mainmenu.map (Halo 2's and Halo 3's front end;
MCC's Halo 3 has none), textures.dat (MCC's Halo 2 keeps its levels'
textures there; the Xbox's maps carry their own) */
static void missing_of(int game, const char *folder, char *missing, size_t size)
{
	missing[0] = 0;
	if (!has_file(folder, "mainmenu.map"))
		snprintf(missing, size, "mainmenu.map");
	if (game == 0 && shared_map_kind(folder) == CONTENT_MAP_KIND_HALO2_MCC && !has_file(folder, "textures.dat"))
	{
		size_t used = strlen(missing);

		snprintf(missing + used, size - used, "%stextures.dat", used ? ", " : "");
	}
}

/* a folder below an MCC install (a game's folder, or one below it) holding
the game's maps: 1 and its path in found */
static int search_install(int game, const char *install, char *found, size_t size)
{
	void *folders = posix_directory_open(install);
	char name[256], below[256], path[STEAM_WORKSHOP_PATH_SIZE], inner[STEAM_WORKSHOP_PATH_SIZE], why[96];
	int result = 0;

	while (folders && !result && posix_directory_next(folders, name, sizeof(name)))
	{
		void *inside;

		if (snprintf(path, sizeof(path), "%s/%s", install, name) >= (int)sizeof(path) || !is_folder(path))
			continue;
		if (holds_maps(game, path, why, sizeof(why)))
		{
			snprintf(found, size, "%s", path);
			result = 1;
			break;
		}
		inside = posix_directory_open(path);
		while (inside && !result && posix_directory_next(inside, below, sizeof(below)))
		{
			if (snprintf(inner, sizeof(inner), "%s/%s", path, below) < (int)sizeof(inner) && is_folder(inner) &&
				holds_maps(game, inner, why, sizeof(why)))
			{
				snprintf(found, size, "%s", inner);
				result = 1;
			}
		}
		if (inside)
			posix_directory_close(inside);
	}
	if (folders)
		posix_directory_close(folders);
	return result;
}

/* the places in the data root a game's folders are looked in, in order:
each set's folder (game_set_folders) beside maps, then each in assets_halo
(where 0.9.3 puts Halo's maps, so a player puts these there too), then the
older single folder there by the name game_assets.h gives it (maps_halo3:
assets_halo/halo3); each place's own, then a maps folder in it (the disc's
or MCC's maps folder copied whole). 1 and the place's path (path_size
bytes; NULL to only ask) and the name it is shown by, or 0 when it isn't
here */
#define PLACE_SETS 3
#define PLACE_COUNT ((PLACE_SETS * 2 + 1) * 2)

static int place_path(int game, int place, const char *root, char *path, size_t path_size, char *shown,
	size_t shown_size)
{
	int base = place / 2, nested = place % 2;
	const char *name, *inside = NULL;
	char on_disk[256], here[STEAM_WORKSHOP_PATH_SIZE], shown_here[96];

	if (base < PLACE_SETS)
		name = game_set_folders[game][base];
	else if (base < PLACE_SETS * 2)
	{
		inside = "assets_halo";
		name = game_set_folders[game][base - PLACE_SETS];
	}
	else
	{
		inside = "assets_halo";
		name = game_folders[game] + 5;
	}
	if (!name || !root || !root[0])
		return 0;
	snprintf(here, sizeof(here), "%s", root);
	shown_here[0] = 0;
	if (inside)
	{
		if (!posix_find_entry_case_insensitive(here, inside, on_disk, sizeof(on_disk)) ||
			strlen(here) + strlen(on_disk) + 2 > sizeof(here))
		{
			return 0;
		}
		strcat(here, "/");
		strcat(here, on_disk);
		snprintf(shown_here, sizeof(shown_here), "%s/", on_disk);
	}
	if (!posix_find_entry_case_insensitive(here, name, on_disk, sizeof(on_disk)) ||
		strlen(here) + strlen(on_disk) + 2 > sizeof(here))
	{
		return 0;
	}
	strcat(here, "/");
	strcat(here, on_disk);
	snprintf(shown_here + strlen(shown_here), sizeof(shown_here) - strlen(shown_here), "%s", on_disk);
	if (nested)
	{
		if (!posix_find_entry_case_insensitive(here, "maps", on_disk, sizeof(on_disk)) ||
			strlen(here) + strlen(on_disk) + 2 > sizeof(here))
		{
			return 0;
		}
		strcat(here, "/");
		strcat(here, on_disk);
		snprintf(shown_here + strlen(shown_here), sizeof(shown_here) - strlen(shown_here), "/%s", on_disk);
	}
	if (!is_folder(here))
		return 0;
	if (path)
		snprintf(path, path_size, "%s", here);
	if (shown)
		snprintf(shown, shown_size, "%s", shown_here);
	return 1;
}

/* the place that is the older single folder beside maps itself (maps_halo2,
maps_halo3), whose files the game's own paths name: -1 for none (ODST's) */
static int place_older_single(int game)
{
	int base;

	for (base = 0; base < PLACE_SETS; base++)
	{
		if (game_set_folders[game][base] && !strcasecmp(game_set_folders[game][base], game_folders[game]))
			return base * 2;
	}
	return -1;
}

/* a set's name (HALO2_FILES_SET_*) for a kind, NULL for none */
static const char *kind_set(int kind)
{
	switch (kind)
	{
	case CONTENT_MAP_KIND_HALO2_MCC: case CONTENT_MAP_KIND_HALO3_MCC: return HALO2_FILES_SET_MCC;
	case CONTENT_MAP_KIND_HALO2_XBOX: return HALO2_FILES_SET_XBOX;
	case CONTENT_MAP_KIND_HALO3_X360: return HALO2_FILES_SET_XBOX360;
	default: return NULL;
	}
}

static int kind_is_mcc(int kind)
{
	return kind == CONTENT_MAP_KIND_HALO2_MCC || kind == CONTENT_MAP_KIND_HALO3_MCC;
}

/* the kind HALO_FILES_SET asks of a game (CONTENT_MAP_KIND_UNKNOWN: none) */
static int wanted_kind(int game)
{
	const char *set = getenv("HALO_FILES_SET");

	if (!set || !set[0])
		return CONTENT_MAP_KIND_UNKNOWN;
	if (!strcasecmp(set, HALO2_FILES_SET_MCC))
		return game == 0 ? CONTENT_MAP_KIND_HALO2_MCC : CONTENT_MAP_KIND_HALO3_MCC;
	if (!strcasecmp(set, HALO2_FILES_SET_XBOX) && game == 0)
		return CONTENT_MAP_KIND_HALO2_XBOX;
	if (!strcasecmp(set, HALO2_FILES_SET_XBOX360) && game != 0)
		return CONTENT_MAP_KIND_HALO3_X360;
	return CONTENT_MAP_KIND_UNKNOWN;
}

/* the game's maps: the data root's own folder, else MCC's folder for them
in a Steam library, else a folder below any MCC install that holds them.
Each place that doesn't is logged with why, and the found folder with what
it lacks */
static void search(int game)
{
	char on_disk[256], path[STEAM_WORKSHOP_PATH_SIZE], why[96], tried[320];
	const char *root = platform_data_root();
	int which;

	games[game].searched = 1;
	games[game].found[0] = 0;
	games[game].found_local = 0;
	games[game].found_in_place = 0;
	games[game].kind = CONTENT_MAP_KIND_UNKNOWN;
	games[game].found_name[0] = 0;
	games[game].missing[0] = 0;
	tried[0] = 0;
	{
		/* (the data root's folders by set: the wanted set's first, else
		MCC's, else the first found) */
		int wanted = wanted_kind(game), best_score = -1, place, best_in_place = 0, best_kind = 0;
		char best_path[STEAM_WORKSHOP_PATH_SIZE], best_shown[sizeof(games[game].found_name)];

		for (place = 0; place < PLACE_COUNT && root && root[0]; place++)
		{
			char candidate[STEAM_WORKSHOP_PATH_SIZE], shown[sizeof(games[game].found_name)];
			int kind, score;
			size_t used;

			if (!place_path(game, place, root, candidate, sizeof(candidate), shown, sizeof(shown)))
				continue;
			if (!holds_maps(game, candidate, why, sizeof(why)))
			{
				/* (a maps folder inside one is looked in next: no need to
				say this one hasn't them, unless it is the one place) */
				if (!(place % 2) && place + 1 < PLACE_COUNT &&
					place_path(game, place + 1, root, NULL, 0, NULL, 0))
				{
					continue;
				}
				used = strlen(tried);
				snprintf(tried + used, sizeof(tried) - used, "%s%s: %s", used ? "; " : "", shown, why);
				continue;
			}
			kind = shared_map_kind(candidate);
			score = kind == wanted ? 3 : kind_is_mcc(kind) ? 2 : 1;
			if (score > best_score)
			{
				best_score = score;
				best_kind = kind;
				snprintf(best_path, sizeof(best_path), "%s", candidate);
				snprintf(best_shown, sizeof(best_shown), "%s", shown);
				/* (the older single folder beside maps: the game's own
				paths name it) */
				best_in_place = place == place_older_single(game);
			}
		}
		if (best_score >= 0)
		{
			snprintf(games[game].found, sizeof(games[game].found), "%s", best_path);
			snprintf(games[game].found_name, sizeof(games[game].found_name), "%s", best_shown);
			games[game].found_local = 1;
			games[game].found_in_place = best_in_place;
			games[game].kind = best_kind;
		}
	}
	if (!games[game].found[0] && steam_workshop_mcc_folder(game_mcc_folders[game], path, sizeof(path)))
	{
		if (holds_maps(game, path, why, sizeof(why)))
			snprintf(games[game].found, sizeof(games[game].found), "%s", path);
		else
		{
			size_t used = strlen(tried);

			snprintf(tried + used, sizeof(tried) - used, "%sMCC's %s: %s", used ? "; " : "", game_mcc_folders[game], why);
		}
	}
	for (which = 0; !games[game].found[0] && steam_workshop_mcc_install(which, path, sizeof(path)); which++)
		search_install(game, path, games[game].found, sizeof(games[game].found));
	if (games[game].found[0])
	{
		if (games[game].kind == CONTENT_MAP_KIND_UNKNOWN)
			games[game].kind = shared_map_kind(games[game].found);
		missing_of(game, games[game].found, games[game].missing, sizeof(games[game].missing));
		platform_log("%s files (%s) are in %s%s%s", game_names[game], kind_set(games[game].kind),
			games[game].found_local ? games[game].found_name : "MCC's install",
			games[game].missing[0] ? "; missing: " : "", games[game].missing);
	}
	else
		platform_log("%s files: none found%s%s%s", game_names[game], tried[0] ? " (" : "", tried, tried[0] ? ")" : "");
	if (tried[0] && games[game].found[0])
		platform_log("%s files: passed over %s", game_names[game], tried);
}

static int folder_of(int game, char *path, unsigned long size)
{
	if (!games[game].searched)
		search(game);
	if (!games[game].found[0] || strlen(games[game].found) >= size)
		return 0;
	if (path)
		snprintf(path, size, "%s", games[game].found);
	return 1;
}

static int local_of(int game)
{
	if (!games[game].searched)
		search(game);
	return games[game].found_local;
}

static const char *missing_from(int game)
{
	if (!games[game].searched)
		search(game);
	return games[game].missing;
}

const char *halo2_files_missing(void)
{
	return missing_from(0);
}

const char *halo3_files_missing(void)
{
	return missing_from(halo3odst_files_picked() ? 2 : 1);
}

int halo2_files_folder(char *path, unsigned long size)
{
	return folder_of(0, path, size);
}

int halo2_files_local(void)
{
	return local_of(0);
}

static int in_place_of(int game)
{
	if (!games[game].searched)
		search(game);
	return games[game].found_in_place;
}

static const char *set_of(int game)
{
	if (!games[game].searched)
		search(game);
	return games[game].found[0] ? kind_set(games[game].kind) : NULL;
}

int halo2_files_in_place(void)
{
	return in_place_of(0);
}

const char *halo2_files_set(void)
{
	return set_of(0);
}

/* (ODST's folder is never the mode's maps_halo3 itself) */
int halo3_files_in_place(void)
{
	return halo3odst_files_picked() ? 0 : in_place_of(1);
}

const char *halo3_files_set(void)
{
	return set_of(halo3odst_files_picked() ? 2 : 1);
}

/* whether ODST's id is the mode picked (game.pack_menus, --mode, HALO_PACK_MENUS) */
int halo3odst_files_picked(void)
{
	const char *pack = config_string("game.pack_menus");

	return pack && (!strcasecmp(pack, HALO3ODST_FILES_MODE_ID) || !strcasecmp(pack, HALO3ODST_FILES_FOLDER));
}

/* (with ODST's id picked, Halo 3 mode's folder is ODST's) */
int halo3_files_folder(char *path, unsigned long size)
{
	return folder_of(halo3odst_files_picked() ? 2 : 1, path, size);
}

int halo3odst_files_folder(char *path, unsigned long size)
{
	return folder_of(2, path, size);
}

const char *halo3odst_files_missing(void)
{
	return missing_from(2);
}

int halo2_files_mcc_install(char *path, unsigned long size)
{
	static int searched, found;
	static char install[STEAM_WORKSHOP_PATH_SIZE];

	if (!searched)
	{
		char halo1[STEAM_WORKSHOP_PATH_SIZE];
		char *slash = NULL, *back;

		searched = 1;
		/* (its halo1 folder's parent; Windows' separators too) */
		if (steam_workshop_mcc_folder("halo1", halo1, sizeof(halo1)))
		{
			slash = strrchr(halo1, '/');
			back = strrchr(halo1, '\\');
			if (back && (!slash || back > slash))
				slash = back;
		}
		if (slash && slash > halo1)
		{
			*slash = 0;
			snprintf(install, sizeof(install), "%s", halo1);
			found = 1;
		}
	}
	if (!found || strlen(install) >= size)
		return 0;
	if (path)
		snprintf(path, size, "%s", install);
	return 1;
}

int halo2_files_kit_source(void)
{
	static const char *const folders[] = { "d:\\maps", "d:\\maps_ce", "d:\\mcc\\halo1\\maps" };
	char folder[STEAM_WORKSHOP_PATH_SIZE + 32], on_disk[256];
	size_t index;

	for (index = 0; index < sizeof(folders) / sizeof(*folders); index++)
	{
		platform_translate_path(folders[index], folder, sizeof(folder));
		if (posix_find_entry_case_insensitive(folder, HALO2_FILES_KIT_MAP, on_disk, sizeof(on_disk)))
		{
			platform_log("halo2: the kit can be made from %s's %s", folders[index], on_disk);
			return 1;
		}
	}
	if (halo2_files_mcc_install(folder, STEAM_WORKSHOP_PATH_SIZE) &&
		strlen(folder) + sizeof("/halo1/maps") < sizeof(folder))
	{
		strcat(folder, "/halo1/maps");
		if (posix_find_entry_case_insensitive(folder, HALO2_FILES_KIT_MAP, on_disk, sizeof(on_disk)))
		{
			platform_log("halo2: the kit can be made from MCC's own %s", on_disk);
			return 1;
		}
	}
	platform_log("halo2: no %s here to make the kit from", HALO2_FILES_KIT_MAP);
	return 0;
}

/* (with ODST's id picked, never: Halo 3 mode's maps_halo3 paths are then
always given ODST's folder, the data root's maps_halo3odst or MCC's) */
int halo3_files_local(void)
{
	return halo3odst_files_picked() ? 0 : local_of(1);
}

void halo2_files_forget(void)
{
	games[0].searched = games[1].searched = games[2].searched = 0;
}

#else

void halo2_files_forget(void)
{
}

int halo2_files_in_place(void)
{
	return 0;
}

int halo3_files_in_place(void)
{
	return 0;
}

const char *halo2_files_set(void)
{
	return NULL;
}

const char *halo3_files_set(void)
{
	return NULL;
}

int halo2_files_folder(char *path, unsigned long size)
{
	(void)path;
	(void)size;
	return 0;
}

int halo2_files_local(void)
{
	return 0;
}

int halo2_files_mcc_install(char *path, unsigned long size)
{
	(void)path;
	(void)size;
	return 0;
}

int halo2_files_kit_source(void)
{
	return 0;
}

int halo3_files_folder(char *path, unsigned long size)
{
	(void)path;
	(void)size;
	return 0;
}

int halo3_files_local(void)
{
	return 0;
}

const char *halo2_files_missing(void)
{
	return "";
}

const char *halo3_files_missing(void)
{
	return "";
}

int halo3odst_files_picked(void)
{
	return 0;
}

int halo3odst_files_folder(char *path, unsigned long size)
{
	(void)path;
	(void)size;
	return 0;
}

const char *halo3odst_files_missing(void)
{
	return "";
}

#endif
