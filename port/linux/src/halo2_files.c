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

/* the Play picks by set (their ids are their folders' names less maps_),
and the bare ids from before, which name the game alone */
static const struct
{
	const char *id;
	int game;
	const char *set;
	const char *folder;
} picks[] =
{
	{ HALO2_FILES_MODE_ID_MCC, 2, HALO2_FILES_SET_MCC, HALO2_FILES_FOLDER_MCC },
	{ HALO2_FILES_MODE_ID_XBOX, 2, HALO2_FILES_SET_XBOX, HALO2_FILES_FOLDER_XBOX },
	{ HALO3_FILES_MODE_ID_MCC, 3, HALO2_FILES_SET_MCC, HALO3_FILES_FOLDER_MCC },
	{ HALO3_FILES_MODE_ID_XBOX360, 3, HALO2_FILES_SET_XBOX360, HALO3_FILES_FOLDER_XBOX360 },
	{ HALO2_FILES_MODE_ID, 2, NULL, HALO2_FILES_FOLDER },
	{ HALO3_FILES_MODE_ID, 3, NULL, HALO3_FILES_FOLDER },
};

int halo2_files_pick(const char *id, const char **set)
{
	size_t index;

	if (set)
		*set = NULL;
	if (!id || !id[0])
		return 0;
	for (index = 0; index < sizeof(picks) / sizeof(*picks); index++)
	{
		if (!strcasecmp(id, picks[index].id) || !strcasecmp(id, picks[index].folder))
		{
			if (set)
				*set = picks[index].set;
			return picks[index].game;
		}
	}
	return 0;
}

const char *halo2_files_pick_id(int game, const char *set)
{
	size_t index;

	for (index = 0; index < sizeof(picks) / sizeof(*picks); index++)
	{
		if (picks[index].game == game && picks[index].set && set && !strcasecmp(picks[index].set, set))
			return picks[index].id;
	}
	return NULL;
}

const char *halo2_files_set_folder_name(int game, const char *set)
{
	const char *id = halo2_files_pick_id(game, set);
	size_t index;

	for (index = 0; id && index < sizeof(picks) / sizeof(*picks); index++)
	{
		if (picks[index].id == id)
			return picks[index].folder;
	}
	return NULL;
}


/* ---------- one Play row for each game (halo2_files.h) */

/* (plain C: tools/test_launcher_game_rows.py) */
int halo2_files_row_choose(int wanted_mcc, int base_here, int mcc_here)
{
	return mcc_here && (wanted_mcc || !base_here);
}
/* (end of the plain C) */

const char *halo2_files_menus_key(int game)
{
	return game == 2 ? "halo2.menus" : game == 3 ? "halo3.menus" : NULL;
}

#ifdef HALO_HALO2

const char *config_string(const char *name);

/* (per game: [0] Halo 2's, [1] Halo 3's, [2] Halo 3: ODST's; and per set
asked for: [0] none (MCC's first), then SET_MCC, SET_XBOX, SET_XBOX360) */
#define SET_ANY 0
#define SET_MCC 1
#define SET_XBOX 2
#define SET_XBOX360 3
#define SET_COUNT 4

struct game_files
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
	/* the places passed over, and why ("maps_halo3: no shared.map; ...") */
	char tried[320];
};
static struct game_files games[3][SET_COUNT];
static const char *const game_folders[3] = {HALO2_FILES_FOLDER, HALO3_FILES_FOLDER, HALO3ODST_FILES_FOLDER};
/* each game's folders in the data root by set, newest names first (the
older single folder last, holding either set) */
static const char *const game_set_folders[3][3] =
{
	{ HALO2_FILES_FOLDER_MCC, HALO2_FILES_FOLDER_XBOX, HALO2_FILES_FOLDER },
	{ HALO3_FILES_FOLDER_MCC, HALO3_FILES_FOLDER_XBOX360, HALO3_FILES_FOLDER },
	{ HALO3ODST_FILES_FOLDER, HALO3ODST_FILES_FOLDER_XBOX360, NULL },
};
static const char *const game_mcc_folders[3] = {HALO2_FILES_MCC_FOLDER, HALO3_FILES_MCC_FOLDER, HALO3ODST_FILES_MCC_FOLDER};
static const char *const game_names[3] = {"halo2: the player's Halo 2", "halo3: the player's Halo 3",
	"halo3odst: the player's Halo 3: ODST"};
static const char *const game_titles[3] = {"Halo 2", "Halo 3", "Halo 3: ODST"};

/* Halo 3's own levels (halo2_files.h) */
static const char *const halo3_levels[] = { HALO3_FILES_LEVELS };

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

/* the kind (content_map_kind_of) of a map of the folder, or
CONTENT_MAP_KIND_UNKNOWN when it has none of that name or it is no cache file */
static int map_kind(const char *folder, const char *name)
{
	static unsigned char header[CONTENT_MAP_KIND_HEADER_SIZE];
	char on_disk[256], path[STEAM_WORKSHOP_PATH_SIZE];
	FILE *file;
	size_t got;

	if (!posix_find_entry_case_insensitive(folder, name, on_disk, sizeof(on_disk)) ||
		snprintf(path, sizeof(path), "%s/%s", folder, on_disk) >= (int)sizeof(path) || !(file = fopen(path, "rb")))
	{
		return CONTENT_MAP_KIND_UNKNOWN;
	}
	got = fread(header, 1, sizeof(header), file);
	fclose(file);
	return content_map_kind_of(header, got, NULL);
}

/* the folder's shared.map's, which tells its set of files */
static int shared_map_kind(const char *folder)
{
	return map_kind(folder, "shared.map");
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
	/* (with configure.py --reach and HALO_REACH=1: a folder of Reach's maps has none of Halo 3's levels) */
#ifdef HALO_REACH
	if (game == 1 && !holds_halo3_level(folder) && !reach_mode())
#else
	if (game == 1 && !holds_halo3_level(folder))
#endif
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
	/* (Halo 3's: one of the folder's own set, its shared.map's. The disc's
	mainmenu.map in a folder of MCC's files is not the menu of MCC's maps,
	and the game does not use it: halo2_mode.c) */
	if (!has_file(folder, "mainmenu.map") || (game != 0 && map_kind(folder, "mainmenu.map") != shared_map_kind(folder)))
		snprintf(missing, size, "mainmenu.map");
	if (game == 0 && shared_map_kind(folder) == CONTENT_MAP_KIND_HALO2_MCC && !has_file(folder, "textures.dat"))
	{
		size_t used = strlen(missing);

		snprintf(missing + used, size - used, "%stextures.dat", used ? ", " : "");
	}
	/* (Halo 3's info folder: its maps' names and pictures for the menus) */
	if (game != 0 && !has_file(folder, "info"))
	{
		size_t used = strlen(missing);

		snprintf(missing + used, size - used, "%sinfo", used ? ", " : "");
	}
}

/* whether a name ends with an ending, in any case */
static int ends_with(const char *name, const char *ending)
{
	size_t length = strlen(name), ending_length = strlen(ending);

	return length >= ending_length && !strcasecmp(name + length - ending_length, ending);
}

/* what a folder that holds no maps holds instead, that a player may have
put there: a disc image (.iso) the setup screen imports, or a Games on
Demand package (its 00007000 folder, or the .data folder of Data0000 files
beside the package) that must be unpacked first; looked at in the folder
and in the folders right below it. A sentence for why, or 0 */
static const char *holds_instead(const char *folder, int depth)
{
	void *entries = posix_directory_open(folder);
	char name[256], path[STEAM_WORKSHOP_PATH_SIZE];
	const char *instead = NULL;

	while (entries && !instead && posix_directory_next(entries, name, sizeof(name)))
	{
		if (ends_with(name, ".iso"))
			instead = "a disc image: add it in MAPS with ADD MAPS FROM A FILE";
		else if (!strcmp(name, "00007000") || ends_with(name, ".data"))
			instead = "a Games on Demand package: unpack it to a folder first";
		else if (depth > 0 && snprintf(path, sizeof(path), "%s/%s", folder, name) < (int)sizeof(path) && is_folder(path))
			instead = holds_instead(path, depth - 1);
	}
	if (entries)
		posix_directory_close(entries);
	return instead;
}

/* a folder right below one (or its maps folder) holding the game's maps:
the disc's files kept in a folder of their own inside the pick's folder
(maps_halo3_xbox360/Halo 3/maps/shared.map, as extracting a disc image to
a folder of its name gives). 1 and its path in found, and its name below
folder (shown_size bytes) in shown */
static int search_below(int game, const char *folder, char *found, size_t size, char *shown, size_t shown_size)
{
	void *entries = posix_directory_open(folder);
	char name[256], path[STEAM_WORKSHOP_PATH_SIZE], inner[STEAM_WORKSHOP_PATH_SIZE], on_disk[256], why[96];
	int result = 0;

	while (entries && !result && posix_directory_next(entries, name, sizeof(name)))
	{
		if (name[0] == '.' || snprintf(path, sizeof(path), "%s/%s", folder, name) >= (int)sizeof(path) ||
			!is_folder(path))
		{
			continue;
		}
		if (holds_maps(game, path, why, sizeof(why)))
		{
			snprintf(found, size, "%s", path);
			snprintf(shown, shown_size, "%s", name);
			result = 1;
		}
		else if (posix_find_entry_case_insensitive(path, "maps", on_disk, sizeof(on_disk)) &&
			snprintf(inner, sizeof(inner), "%s/%s", path, on_disk) < (int)sizeof(inner) && is_folder(inner) &&
			holds_maps(game, inner, why, sizeof(why)))
		{
			snprintf(found, size, "%s", inner);
			snprintf(shown, shown_size, "%s/%s", name, on_disk);
			result = 1;
		}
	}
	if (entries)
		posix_directory_close(entries);
	return result;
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

/* a set as players read it: "MCC", "Xbox", "Xbox 360" */
static const char *kind_shown(int kind)
{
	const char *set = kind_set(kind);

	return !set ? "other" : !strcmp(set, HALO2_FILES_SET_MCC) ? "MCC" : !strcmp(set, HALO2_FILES_SET_XBOX) ? "Xbox" :
		"Xbox 360";
}

static int kind_is_mcc(int kind)
{
	return kind == CONTENT_MAP_KIND_HALO2_MCC || kind == CONTENT_MAP_KIND_HALO3_MCC;
}

/* a set's index (SET_*) by its name (HALO2_FILES_SET_*) for a game: SET_ANY
for none, or one the game has no files of (Halo 2 none from the 360, Halo 3
none from the Xbox) */
static int set_named(int game, const char *set)
{
	if (!set || !set[0] || game > 1)
		return SET_ANY;
	if (!strcasecmp(set, HALO2_FILES_SET_MCC))
		return SET_MCC;
	if (!strcasecmp(set, HALO2_FILES_SET_XBOX) && game == 0)
		return SET_XBOX;
	if (!strcasecmp(set, HALO2_FILES_SET_XBOX360) && game == 1)
		return SET_XBOX360;
	return SET_ANY;
}

/* the kind (CONTENT_MAP_KIND_*) of a game's set (CONTENT_MAP_KIND_UNKNOWN
for SET_ANY) */
static int set_kind(int game, int set)
{
	switch (set)
	{
	case SET_MCC: return game == 0 ? CONTENT_MAP_KIND_HALO2_MCC : CONTENT_MAP_KIND_HALO3_MCC;
	case SET_XBOX: return CONTENT_MAP_KIND_HALO2_XBOX;
	case SET_XBOX360: return CONTENT_MAP_KIND_HALO3_X360;
	default: return CONTENT_MAP_KIND_UNKNOWN;
	}
}

/* the set this run plays a game's files from: the one its Play pick names
(game.pack_menus: halo2_xbox, halo3_mcc ...), else the one HALO_FILES_SET
names (a dedicated server's), else none (MCC's first, else the first found) */
static int run_set(int game)
{
	const char *set = NULL;
	int picked;

	if (game > 1)
		return SET_ANY;
	picked = halo2_files_pick(config_string("game.pack_menus"), &set);
	if (picked == game + 2 && set)
		return set_named(game, set);
	return set_named(game, getenv("HALO_FILES_SET"));
}

/* the game's maps: the data root's own folder, else MCC's folder for them
in a Steam library, else a folder below any MCC install that holds them.
Each place that doesn't is logged with why, and the found folder with what
it lacks */
static void search(int game, int set)
{
	char on_disk[256], path[STEAM_WORKSHOP_PATH_SIZE], why[96], tried[320];
	const char *root = platform_data_root();
	int which;
	struct game_files *e = &games[game][set];

	e->searched = 1;
	e->found[0] = 0;
	e->found_local = 0;
	e->found_in_place = 0;
	e->kind = CONTENT_MAP_KIND_UNKNOWN;
	e->found_name[0] = 0;
	e->missing[0] = 0;
	tried[0] = 0;
	{
		/* (Setup's Vita page: the folder the player's game is read from for this run alone, HALO_FILES_FOLDER_HALO2
		or _HALO3, when it holds the game's maps of the set asked for; read in place, as MCC's install is) */
		static const char *const names[] = { "HALO_FILES_FOLDER_HALO2", "HALO_FILES_FOLDER_HALO3" };
		const char *named = game < 2 ? getenv(names[game]) : NULL;

		if (named && named[0] && strlen(named) < sizeof(e->found) && holds_maps(game, named, why, sizeof(why)) &&
			(set_kind(game, set) == CONTENT_MAP_KIND_UNKNOWN || shared_map_kind(named) == set_kind(game, set)))
		{
			snprintf(e->found, sizeof(e->found), "%s", named);
			goto searched;
		}
	}
	{
		/* (the data root's folders by set: the wanted set's first, else
		MCC's, else the first found) */
		int wanted = set_kind(game, set), best_score = -1, place, best_in_place = 0, best_kind = 0;
		char best_path[STEAM_WORKSHOP_PATH_SIZE], best_shown[sizeof(e->found_name)];

		for (place = 0; place < PLACE_COUNT && root && root[0]; place++)
		{
			char candidate[STEAM_WORKSHOP_PATH_SIZE], shown[sizeof(e->found_name)];
			int kind, score, deeper = 0;
			size_t used;

			if (!place_path(game, place, root, candidate, sizeof(candidate), shown, sizeof(shown)))
				continue;
			if (!holds_maps(game, candidate, why, sizeof(why)))
			{
				char below[STEAM_WORKSHOP_PATH_SIZE], below_shown[sizeof(e->found_name)];
				const char *instead;

				/* (a maps folder inside one is looked in next: no need to
				say this one hasn't them, unless it is the one place) */
				if (!(place % 2) && place + 1 < PLACE_COUNT &&
					place_path(game, place + 1, root, NULL, 0, NULL, 0))
				{
					continue;
				}
				/* (the files in a folder of their own one down: the disc's,
				extracted to a folder of its name) */
				if (search_below(game, candidate, below, sizeof(below), below_shown, sizeof(below_shown)))
				{
					size_t length = strlen(shown);

					snprintf(candidate, sizeof(candidate), "%s", below);
					snprintf(shown + length, sizeof(shown) - length, "/%s", below_shown);
					deeper = 1;
				}
				else
				{
					/* (no maps, but what a player may have put there
					instead: said so) */
					if (!strcmp(why, "no shared.map") && (instead = holds_instead(candidate, 2)) != NULL)
						snprintf(why, sizeof(why), "%s", instead);
					used = strlen(tried);
					snprintf(tried + used, sizeof(tried) - used, "%s%s: %s", used ? "; " : "", shown, why);
					continue;
				}
			}
			kind = shared_map_kind(candidate);
			/* (a set asked for: that set's files alone) */
			if (wanted != CONTENT_MAP_KIND_UNKNOWN && kind != wanted)
			{
				used = strlen(tried);
				snprintf(tried + used, sizeof(tried) - used, "%s%s: the %s files, not the %s files", used ? "; " : "", shown,
					kind_shown(kind), kind_shown(wanted));
				continue;
			}
			score = kind == wanted ? 3 : kind_is_mcc(kind) ? 2 : 1;
			if (score > best_score)
			{
				best_score = score;
				best_kind = kind;
				snprintf(best_path, sizeof(best_path), "%s", candidate);
				snprintf(best_shown, sizeof(best_shown), "%s", shown);
				/* (the older single folder beside maps: the game's own
				paths name it) */
				best_in_place = !deeper && place == place_older_single(game);
			}
		}
		if (best_score >= 0)
		{
			snprintf(e->found, sizeof(e->found), "%s", best_path);
			snprintf(e->found_name, sizeof(e->found_name), "%s", best_shown);
			e->found_local = 1;
			e->found_in_place = best_in_place;
			e->kind = best_kind;
		}
	}
	/* (MCC's install: only when no set, or MCC's, is asked for) */
	if (set != SET_ANY && set != SET_MCC)
		goto searched;
	if (!e->found[0] && steam_workshop_mcc_folder(game_mcc_folders[game], path, sizeof(path)))
	{
		if (holds_maps(game, path, why, sizeof(why)))
			snprintf(e->found, sizeof(e->found), "%s", path);
		else
		{
			size_t used = strlen(tried);

			snprintf(tried + used, sizeof(tried) - used, "%sMCC's %s: %s", used ? "; " : "", game_mcc_folders[game], why);
		}
	}
	for (which = 0; !e->found[0] && steam_workshop_mcc_install(which, path, sizeof(path)); which++)
		search_install(game, path, e->found, sizeof(e->found));
searched:
	if (e->found[0])
	{
		if (e->kind == CONTENT_MAP_KIND_UNKNOWN)
			e->kind = shared_map_kind(e->found);
		missing_of(game, e->found, e->missing, sizeof(e->missing));
		platform_log("%s files (%s%s) are in %s%s%s", game_names[game], kind_set(e->kind), set == SET_ANY ? "" : ", asked for",
			e->found_local ? e->found_name : "MCC's install",
			e->missing[0] ? "; missing: " : "", e->missing);
	}
	else
		platform_log("%s files%s%s: none found%s%s%s", game_names[game], set == SET_ANY ? "" : " of the set ",
			set == SET_ANY ? "" : kind_set(set_kind(game, set)), tried[0] ? " (" : "", tried, tried[0] ? ")" : "");
	if (tried[0] && e->found[0])
		platform_log("%s files: passed over %s", game_names[game], tried);
	snprintf(e->tried, sizeof(e->tried), "%s", tried);
}

/* a game's files for a set (SET_ANY: as found without one), looked for once */
static struct game_files *files_of(int game, int set)
{
	if (!games[game][set].searched)
		search(game, set);
	return &games[game][set];
}

/* the run's (run_set) */
static struct game_files *run_files(int game)
{
	return files_of(game, run_set(game));
}

static int folder_of(int game, char *path, unsigned long size)
{
	if (!run_files(game)->found[0] || strlen(run_files(game)->found) >= size)
		return 0;
	if (path)
		snprintf(path, size, "%s", run_files(game)->found);
	return 1;
}

static int local_of(int game)
{
	return run_files(game)->found_local;
}

static const char *missing_from(int game)
{
	return run_files(game)->missing;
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
	return run_files(game)->found_in_place;
}

static const char *set_of(int game)
{
	return run_files(game)->found[0] ? kind_set(run_files(game)->kind) : NULL;
}

int halo2_files_in_place(void)
{
	return in_place_of(0);
}

const char *halo2_files_none_why(int game, const char *set)
{
	static char why[400];
	int index = game == 2 ? 0 : game == 3 ? 1 : -1;
	struct game_files *files;
	const char *folder;

	why[0] = 0;
	if (index < 0)
		return why;
	files = files_of(index, set ? set_named(index, set) : SET_ANY);
	if (files->found[0])
		return why;
	folder = set ? halo2_files_set_folder_name(game, set) : NULL;
	if (files->tried[0])
		snprintf(why, sizeof(why), "Looked in %s.", files->tried);
	else
		snprintf(why, sizeof(why), "No %s folder here.", folder ? folder : game_folders[index]);
	return why;
}

int halo2_files_set_local(int game, const char *set)
{
	int index = game == 2 ? 0 : game == 3 ? 1 : -1, which;

	if (index < 0 || (which = set_named(index, set)) == SET_ANY)
		return 0;
	return files_of(index, which)->found[0] && files_of(index, which)->found_local;
}

const char *halo2_files_set_missing(int game, const char *set)
{
	int index = game == 2 ? 0 : game == 3 ? 1 : -1, which;

	if (index < 0 || (which = set_named(index, set)) == SET_ANY)
		return "";
	return files_of(index, which)->found[0] ? files_of(index, which)->missing : "";
}

int halo2_files_set_folder(int game, const char *set, char *path, unsigned long size)
{
	int index = game == 2 ? 0 : game == 3 ? 1 : -1, which;
	struct game_files *files;

	if (index < 0 || (which = set_named(index, set)) == SET_ANY)
		return 0;
	files = files_of(index, which);
	if (!files->found[0] || strlen(files->found) >= size)
		return 0;
	if (path)
		snprintf(path, size, "%s", files->found);
	return 1;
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

/* whether the bloodgulch.map at path is one the kit can be made of from a
folder of kind (0: the Xbox maps folder, which kit_open takes an Xbox map
from, else a Custom Edition or MCC one as the others; 1: the others): its
header, as kit_open asks it (content_map_header.h) */
static int kit_map_usable(const char *path, int kind)
{
	unsigned char header[CONTENT_MAP_HEADER_SIZE];
	struct content_map_info info;
	FILE *file = fopen(path, "rb");
	size_t got;

	if (!file)
		return 0;
	got = fread(header, 1, sizeof(header), file);
	fclose(file);
	if (got != sizeof(header) || !content_map_probe(header, sizeof(header), &info) || info.compressed)
		return 0;
	if (kind == 0 && info.family == CONTENT_MAP_FAMILY_XBOX)
		return 1;
	return info.footer == 1 &&
		(info.family == CONTENT_MAP_FAMILY_CUSTOM_EDITION || info.family == CONTENT_MAP_FAMILY_MCC);
}

int halo2_files_kit_source(void)
{
	/* (kit_open's folders, in its order: the Xbox maps, Custom Edition's,
	MCC's own Halo 1 maps - the data root's mcc folder, else MCC's install,
	xbox_files.c's translate_mcc_install) */
	static const char *const folders[] = { "d:\\maps", "d:\\maps_ce", "d:\\mcc\\halo1\\maps" };
	char folder[STEAM_WORKSHOP_PATH_SIZE + 32], on_disk[256], path[STEAM_WORKSHOP_PATH_SIZE + 300];
	size_t index;

	for (index = 0; index < sizeof(folders) / sizeof(*folders); index++)
	{
		platform_translate_path(folders[index], folder, sizeof(folder));
		if (!posix_find_entry_case_insensitive(folder, HALO2_FILES_KIT_MAP, on_disk, sizeof(on_disk)))
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, on_disk);
		if (kit_map_usable(path, index == 0 ? 0 : 1))
		{
			platform_log("halo2: the kit can be made from %s's %s", folders[index], on_disk);
			return 1;
		}
		platform_log("halo2: %s's %s is not a map the kit is made of", folders[index], on_disk);
	}
	if (halo2_files_mcc_install(folder, STEAM_WORKSHOP_PATH_SIZE) &&
		strlen(folder) + sizeof("/halo1/maps") < sizeof(folder))
	{
		strcat(folder, "/halo1/maps");
		if (posix_find_entry_case_insensitive(folder, HALO2_FILES_KIT_MAP, on_disk, sizeof(on_disk)))
		{
			snprintf(path, sizeof(path), "%s/%s", folder, on_disk);
			if (kit_map_usable(path, 1))
			{
				platform_log("halo2: the kit can be made from MCC's own %s", on_disk);
				return 1;
			}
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

/* ---------- the older single folders moved into the folders by set

Each start (it is a few looks in the data root), a real folder (not a
link: one may lead into MCC's install, never moved) of Halo 2's or Halo 3's
maps by an older name - maps_halo2, maps_halo3 beside maps, or halo2,
halo3, maps_halo2, maps_halo3 in assets_halo - is renamed to its set's
folder beside maps (maps_halo2_mcc, maps_halo3_xbox360 ...), judged by its
shared.map (its own, or a maps folder's in it: a disc's or MCC's maps
folder copied whole). A link is left at its old name, to the new place, for
older builds. Never over a folder there already (it is left where it is,
and still read), never where no link can be made (put back). Each move,
and each folder left, is logged */
static const char *const move_names[2][2] = { { "maps_halo2", "halo2" }, { "maps_halo3", "halo3" } };

static void move_one(int game, const char *root, const char *inside, const char *name)
{
	char base[STEAM_WORKSHOP_PATH_SIZE], on_disk[256], from[STEAM_WORKSHOP_PATH_SIZE], maps[STEAM_WORKSHOP_PATH_SIZE],
		to[STEAM_WORKSHOP_PATH_SIZE], target[STEAM_WORKSHOP_PATH_SIZE], shown[96], why[96];
	const char *folder, *set, *judged;
	int kind;

	snprintf(base, sizeof(base), "%s", root);
	shown[0] = 0;
	if (inside)
	{
		if (!posix_find_entry_case_insensitive(base, inside, on_disk, sizeof(on_disk)) ||
			strlen(base) + strlen(on_disk) + 2 > sizeof(base))
		{
			return;
		}
		strcat(base, "/");
		strcat(base, on_disk);
		snprintf(shown, sizeof(shown), "%s/", on_disk);
	}
	if (!posix_find_entry_case_insensitive(base, name, on_disk, sizeof(on_disk)) ||
		snprintf(from, sizeof(from), "%s/%s", base, on_disk) >= (int)sizeof(from))
	{
		return;
	}
	snprintf(shown + strlen(shown), sizeof(shown) - strlen(shown), "%s", on_disk);
	if (posix_is_link(from))
		return;
	if (!is_folder(from))
		return;
	/* (its own shared.map, else a maps folder's in it) */
	judged = from;
	if (!holds_maps(game, from, why, sizeof(why)))
	{
		if (!posix_find_entry_case_insensitive(from, "maps", on_disk, sizeof(on_disk)) ||
			snprintf(maps, sizeof(maps), "%s/%s", from, on_disk) >= (int)sizeof(maps) ||
			!holds_maps(game, maps, why, sizeof(why)))
		{
			platform_log("map folders: %s stays where it is: no %s maps in it (%s)", shown, game_titles[game], why);
			return;
		}
		judged = maps;
	}
	kind = shared_map_kind(judged);
	set = kind_set(kind);
	folder = halo2_files_set_folder_name(game + 2, set);
	if (!folder)
		return;
	if (snprintf(to, sizeof(to), "%s/%s", root, folder) >= (int)sizeof(to))
		return;
	if (posix_find_entry_case_insensitive(root, folder, on_disk, sizeof(on_disk)) || posix_is_link(to))
	{
		platform_log("map folders: %s (%s's %s files) stays where it is: %s is there already (both are read)", shown,
			game_titles[game], set, folder);
		return;
	}
	if (posix_rename_directory(from, to) != 0)
	{
		platform_log("map folders: could not move %s to %s; it stays where it is, and still plays", shown, folder);
		return;
	}
	/* (the link, relative: it moves with the data folder) */
	snprintf(target, sizeof(target), "%s%s", inside ? "../" : "", folder);
	if (posix_make_directory_link(target, from) != 0)
	{
		if (posix_rename_directory(to, from) == 0)
			platform_log("map folders: %s stays where it is: no link could be made at its name", shown);
		else
			platform_log("map folders: moved %s to %s, but no link could be made at %s: older builds won't find it "
				"there", shown, folder, shown);
		return;
	}
	platform_log("map folders: moved %s (%s's %s files) to %s (%s is a link to it now)", shown, game_titles[game], set,
		folder, shown);
}

void halo2_files_move_sets(const char *root)
{
	int game, which;

	if (!root || !root[0])
		return;
	/* (never on a dedicated server, whose data folder pinned servers and
	other images share: it reads the older folders where they are) */
	if (getenv("HALO_DEDICATED") && getenv("HALO_DEDICATED")[0])
		return;
	/* (nor in a source checkout's assets folder, whose maps tools and other
	checkouts link to: xbox_files.c's 0.9.3 move leaves it too) */
	{
		char git[STEAM_WORKSHOP_PATH_SIZE];
		struct posix_file_information information;
		size_t length = strlen(root);

		snprintf(git, sizeof(git), "%s/../.git", root);
		if (length >= 6 && !strcmp(root + length - 6, "assets") && (length == 6 || root[length - 7] == '/') &&
			posix_stat(git, &information) == 0)
		{
			return;
		}
	}
	for (game = 0; game < 2; game++)
	{
		move_one(game, root, NULL, move_names[game][0]);
		for (which = 0; which < 2; which++)
			move_one(game, root, "assets_halo", move_names[game][which]);
	}
}

void halo2_files_forget(void)
{
	int game, set;

	for (game = 0; game < 3; game++)
	{
		for (set = 0; set < SET_COUNT; set++)
			games[game][set].searched = 0;
	}
}

/* a game's (2 or 3) base set: the console's */
static const char *row_base_set(int game)
{
	return game == 3 ? HALO2_FILES_SET_XBOX360 : HALO2_FILES_SET_XBOX;
}

const char *halo2_files_row_set(int game)
{
	const char *wanted = halo2_files_menus_key(game) ? config_string(halo2_files_menus_key(game)) : NULL;

	if (game != 2 && game != 3)
		return NULL;
	return halo2_files_row_choose(wanted && !strcasecmp(wanted, HALO2_FILES_SET_MCC),
		halo2_files_set_folder(game, row_base_set(game), NULL, 1024),
		halo2_files_set_folder(game, HALO2_FILES_SET_MCC, NULL, 1024)) ? HALO2_FILES_SET_MCC : row_base_set(game);
}

const char *halo2_files_row_pick(int game)
{
	const char *set = halo2_files_row_set(game);

	return set ? halo2_files_pick_id(game, set) : NULL;
}

/* the Xbox's Halo 2 map packs' maps (MCC has them too): Containment and
Warlock, Sanctuary and Turf, Backwash, Elongation, Gemini, Relic and
Terminal, Desolation and Tombstone, by their files' names */
static const char *const halo2_map_pack_maps[] =
{
	"containment.map", "warlock.map", "deltatap.map", "turf.map", "backwash.map", "elongation.map", "gemini.map",
	"dune.map", "triplicate.map", "derelict.map", "highplains.map",
};

int halo2_files_map_packs(void)
{
	char folder[STEAM_WORKSHOP_PATH_SIZE];
	size_t index;

	if (!halo2_files_folder(folder, sizeof(folder)))
		return 0;
	for (index = 0; index < sizeof(halo2_map_pack_maps) / sizeof(*halo2_map_pack_maps); index++)
	{
		if (!has_file(folder, halo2_map_pack_maps[index]))
			return 0;
	}
	return 1;
}

int halo2_files_row_choices(int game)
{
	if (game != 2 && game != 3)
		return 0;
	return halo2_files_set_folder(game, row_base_set(game), NULL, 1024) +
		halo2_files_set_folder(game, HALO2_FILES_SET_MCC, NULL, 1024);
}

#else

void halo2_files_move_sets(const char *root)
{
	(void)root;
}

const char *halo2_files_set_missing(int game, const char *set)
{
	(void)game;
	(void)set;
	return "";
}

int halo2_files_set_local(int game, const char *set)
{
	(void)game;
	(void)set;
	return 0;
}

const char *halo2_files_row_set(int game)
{
	(void)game;
	return NULL;
}

const char *halo2_files_row_pick(int game)
{
	(void)game;
	return NULL;
}

int halo2_files_row_choices(int game)
{
	(void)game;
	return 0;
}

const char *halo2_files_none_why(int game, const char *set)
{
	(void)game;
	(void)set;
	return "";
}

int halo2_files_map_packs(void)
{
	return 0;
}

void halo2_files_forget(void)
{
}

int halo2_files_set_folder(int game, const char *set, char *path, unsigned long size)
{
	(void)game;
	(void)set;
	(void)path;
	(void)size;
	return 0;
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
