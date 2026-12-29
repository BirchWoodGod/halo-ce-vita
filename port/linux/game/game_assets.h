/*
GAME_ASSETS.H

Where each game's files are in the data root: one folder per game, named
assets_<game>, with that game's kinds of maps in folders of their own.

	assets_halo/maps/   the Xbox's maps (with ui.map): the game's own
	assets_halo/ce/     Custom Edition's maps, with its bitmaps.map,
	                    sounds.map and loc.map
	assets_halo/pc/     Halo PC's maps, from the player's disc
	assets_halo/md/     HaloMD's maps
	assets_halo/os/     OpenSauce's maps
	assets_halo/spv3/   SPV3
	assets_halo/mcc/    Halo MCC's custom maps and Workshop items
	assets_halo/<pack>/ a map pack of Xbox maps: cex (Halo CE+ Xbox), ...
	assets_halo/bink/   the disc's movies (intro.bik, ...)
	assets_stubbs/maps/ Stubbs the Zombie's maps

(Halo 2's assets_halo2 and Shadowrun's assets_shadowrun are rows of this
table too, on the branches that play them.)

Before 0.9.3 each of them was a folder of its own in the data root: maps,
maps_ce, maps_pc, ... maps_<pack>, maps_stubbs, bink. The game's own paths
still name them so (d:\maps_ce\<file>.map: the game's code, the consoles' layouts
and the network's names never changed), and the desktop builds' file layer
(port/linux/src/xbox_files.c) finds each one in its assets_<game> folder,
else in its old place, which is still read: a folder copied there by hand,
or by an older guide, still plays. The first start of 0.9.3 moves the old
folders into their new places (platform_data_root), and only in a data
folder Chupathingy has clearly used before (its logs folder there, or the
platform's own Chupathingy folder) whose maps/ui.map is the Xbox's: never in
a Halo PC or Custom Edition install (haloce.exe, Strings.dll, controls), and
never OpenCE's: in a data folder OpenCE uses too, maps and bink (which its
builds read as well) stay where they are, and only our own folders move.

Each folder moved leaves a link at its old name (maps -> assets_halo/maps),
so an older build (0.9.2c), OpenCE and an older server sharing the folder
still find everything. Where no link can be made (a file system without
them, Android's shared storage, Windows without the right to make links)
nothing moves: every folder is read where it is. A link (the old name) is
never moved when it leads nowhere. TRANSITION: a later release (about 0.9.4)
takes the old names' links away again.

This is the one table of them. Header only (as content_map_header.h), C89,
no file system: the platform layer asks it where a folder is, the menus
what to call it. The consoles keep their own layouts
(HALO_CONSOLE_MAP_FOLDERS, halo_console_features.h): there every name is
its old one.
*/

#ifndef GAME_ASSETS_H
#define GAME_ASSETS_H

#include "content_bytes.h"

#include <stdio.h>
#include <string.h>

/* (a name in a folder of the data root, at most, without its terminator) */
#define GAME_ASSETS_NAME_LENGTH 63

/* the games' folders, in the data root */
#define GAME_ASSETS_HALO "assets_halo"
#define GAME_ASSETS_STUBBS "assets_stubbs"

/* the folders as the player is told of them ("Custom Edition maps go in
assets_halo/ce"): on the consoles, their old names */
#ifdef HALO_CONSOLE_MAP_FOLDERS
#define GAME_ASSETS_SHOWN(old, new) old
#else
#define GAME_ASSETS_SHOWN(old, new) new
#endif
#define GAME_ASSETS_SHOWN_XBOX GAME_ASSETS_SHOWN("maps", "assets_halo/maps")
#define GAME_ASSETS_SHOWN_CE GAME_ASSETS_SHOWN("maps_ce", "assets_halo/ce")
#define GAME_ASSETS_SHOWN_PC GAME_ASSETS_SHOWN("maps_pc", "assets_halo/pc")
#define GAME_ASSETS_SHOWN_MD GAME_ASSETS_SHOWN("maps_md", "assets_halo/md")
#define GAME_ASSETS_SHOWN_OS GAME_ASSETS_SHOWN("maps_os", "assets_halo/os")
#define GAME_ASSETS_SHOWN_SPV3 GAME_ASSETS_SHOWN("maps_spv3", "assets_halo/spv3")
#define GAME_ASSETS_SHOWN_MCC GAME_ASSETS_SHOWN("maps_mcc", "assets_halo/mcc")
#define GAME_ASSETS_SHOWN_CEX GAME_ASSETS_SHOWN("maps_cex", "assets_halo/cex")
#define GAME_ASSETS_SHOWN_STUBBS GAME_ASSETS_SHOWN("maps_stubbs", "assets_stubbs/maps")
/* what Stubbs with its PC release's maps says (platform_stubbs_pc_maps):
it plays from the Xbox's only */
#define STUBBS_PC_MAPS_WANTED \
	"These are Stubbs the Zombie's PC maps. Stubbs plays from its Xbox maps: put your Xbox disc's maps in " \
	GAME_ASSETS_SHOWN_STUBBS "."
#define GAME_ASSETS_SHOWN_QUARANTINE GAME_ASSETS_SHOWN("maps_quarantine", "assets_halo/quarantine")
#define GAME_ASSETS_SHOWN_BINK GAME_ASSETS_SHOWN("bink", "assets_halo/bink")

/* the folders that are a game's whole, by their old names. Every other
maps_<name> (a name of letters and digits) is Halo's: assets_halo/<name>.
opence: a folder OpenCE's builds read too (its maps, and the disc's movies
that the game's own code looks for in d:\bink), so in a data folder that
OpenCE uses as well it is never moved, only read where it is */
static const struct
{
	const char *old;
	const char *game;
	const char *folder;
	int opence;
} game_assets_rows[] =
{
	{ "maps", GAME_ASSETS_HALO, "maps", 1 },
	{ "bink", GAME_ASSETS_HALO, "bink", 1 },
	{ "maps_stubbs", GAME_ASSETS_STUBBS, "maps", 0 },
};

/* what in a data folder says OpenCE uses it too, by OpenCE's own documents
(its README and port/linux/README.md): custom_maps, where it keeps Custom
Edition maps and where its map sharing saves the maps it downloads;
mcc_maps, its folder for Halo MCC maps; debug.txt, the log it writes in the
data folder (ours has been in logs/ since 0.8.0). Any one of them, in any
case, is enough: a folder of ours taken for OpenCE's only keeps its maps
and movies where they are */
static const char *const game_assets_opence_markers[] = { "custom_maps", "mcc_maps", "debug.txt" };
#define GAME_ASSETS_OPENCE_MARKER_COUNT \
	((int)(sizeof(game_assets_opence_markers) / sizeof(game_assets_opence_markers[0])))

/* what in a data folder says it is a Halo PC or Custom Edition install
(the retail game's own files, in any case): its folders are never moved,
whatever else is there */
static const char *const game_assets_halo_pc_markers[] = { "haloce.exe", "halo.exe", "strings.dll", "controls" };
#define GAME_ASSETS_HALO_PC_MARKER_COUNT \
	((int)(sizeof(game_assets_halo_pc_markers) / sizeof(game_assets_halo_pc_markers[0])))

/* what says Chupathingy has used a data folder before (its logs folder,
there since 0.8.0, before this start made one): the move's evidence, beside
the platform's own Chupathingy folder */
#define GAME_ASSETS_CHUPATHINGY_MARKER "logs"

/* the games' folders, in the order they're looked in */
static const char *const game_assets_games[] = { GAME_ASSETS_HALO, GAME_ASSETS_STUBBS };
#define GAME_ASSETS_GAME_COUNT ((int)(sizeof(game_assets_games) / sizeof(game_assets_games[0])))

/* the maps_<name> folders that stay where they are: maps_ark (the retired
Project Ark test build's: a player's copy is left alone), and Halo 2's, Halo 3's
and ODST's older single folders, no Halo pack's (halo2_files.c moves the
first two into their folders by set, maps_halo2_mcc and the rest) */
static const char *const game_assets_kept[] = { "ark", "halo2", "halo3", "halo3odst" };

CONTENT_BYTES_INLINE int game_assets_same(const char *a, size_t a_length, const char *b)
{
	size_t index;

	if (strlen(b) != a_length)
		return 0;
	for (index = 0; index < a_length; index++)
	{
		char x = a[index], y = b[index];

		if (x >= 'A' && x <= 'Z')
			x = (char)(x - 'A' + 'a');
		if (y >= 'A' && y <= 'Z')
			y = (char)(y - 'A' + 'a');
		if (x != y)
			return 0;
	}
	return 1;
}

/* the name after maps_ of a Halo folder (assets_halo/<name>): letters and
digits, not one of the folders of the rows (maps, bink), nor one of the kept
ones */
CONTENT_BYTES_INLINE int game_assets_halo_name(const char *name, size_t length)
{
	size_t index;

	if (length < 1 || length + 5 > GAME_ASSETS_NAME_LENGTH)
		return 0;
	for (index = 0; index < sizeof(game_assets_rows) / sizeof(game_assets_rows[0]); index++)
	{
		if (game_assets_same(name, length, game_assets_rows[index].folder))
			return 0;
	}
	for (index = 0; index < length; index++)
	{
		char character = name[index];

		if (!((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
			(character >= '0' && character <= '9')))
		{
			return 0;
		}
	}
	for (index = 0; index < sizeof(game_assets_kept) / sizeof(game_assets_kept[0]); index++)
	{
		if (game_assets_same(name, length, game_assets_kept[index]))
			return 0;
	}
	return 1;
}

/* where the data root's folder of an old name (maps, maps_ce, maps_cex;
length characters of name, any case) is now: its game's folder into game
and its own in that into folder ("assets_halo" and "ce", the latter in
lowercase), each GAME_ASSETS_NAME_LENGTH + 1 bytes. 0 for a name that is
no one's (data, custom_maps, mcc_maps, maps_ark) */
CONTENT_BYTES_INLINE int game_assets_place(const char *name, size_t length, char *game, char *folder)
{
	size_t index;

	for (index = 0; index < sizeof(game_assets_rows) / sizeof(game_assets_rows[0]); index++)
	{
		if (game_assets_same(name, length, game_assets_rows[index].old))
		{
			snprintf(game, GAME_ASSETS_NAME_LENGTH + 1, "%s", game_assets_rows[index].game);
			snprintf(folder, GAME_ASSETS_NAME_LENGTH + 1, "%s", game_assets_rows[index].folder);
			return 1;
		}
	}
	if (length < 6 || !game_assets_same(name, 5, "maps_") || !game_assets_halo_name(name + 5, length - 5))
		return 0;
	snprintf(game, GAME_ASSETS_NAME_LENGTH + 1, "%s", GAME_ASSETS_HALO);
	for (index = 0; index < length - 5; index++)
	{
		char character = name[5 + index];

		folder[index] = character >= 'A' && character <= 'Z' ? (char)(character - 'A' + 'a') : character;
	}
	folder[length - 5] = '\0';
	return 1;
}

/* whether the data root's folder of an old name (length characters of
name, any case) is one OpenCE's builds read too (game_assets_rows' opence) */
CONTENT_BYTES_INLINE int game_assets_opence_reads(const char *name, size_t length)
{
	size_t index;

	for (index = 0; index < sizeof(game_assets_rows) / sizeof(game_assets_rows[0]); index++)
	{
		if (game_assets_same(name, length, game_assets_rows[index].old))
			return game_assets_rows[index].opence;
	}
	return 0;
}

/* the old name (into name, GAME_ASSETS_NAME_LENGTH + 1 bytes) of the folder
folder in the game's folder game (both any case): assets_halo/ce is maps_ce,
assets_stubbs/maps maps_stubbs. 0 for a folder that is no one's */
CONTENT_BYTES_INLINE int game_assets_old_name(const char *game, const char *folder, char *name)
{
	char place_game[GAME_ASSETS_NAME_LENGTH + 1], place_folder[GAME_ASSETS_NAME_LENGTH + 1];
	size_t index;

	name[0] = '\0';
	for (index = 0; index < sizeof(game_assets_rows) / sizeof(game_assets_rows[0]); index++)
	{
		if (game_assets_same(game, strlen(game), game_assets_rows[index].game) &&
			game_assets_same(folder, strlen(folder), game_assets_rows[index].folder))
		{
			snprintf(name, GAME_ASSETS_NAME_LENGTH + 1, "%s", game_assets_rows[index].old);
			return 1;
		}
	}
	if (!game_assets_same(game, strlen(game), GAME_ASSETS_HALO) || !game_assets_halo_name(folder, strlen(folder)))
		return 0;
	snprintf(name, GAME_ASSETS_NAME_LENGTH + 1, "maps_%s", folder);
	for (index = 5; name[index]; index++)
	{
		if (name[index] >= 'A' && name[index] <= 'Z')
			name[index] = (char)(name[index] - 'A' + 'a');
	}
	/* (and only if that name's place is this one: assets_halo/stubbs is no
	one's, Stubbs' being assets_stubbs/maps) */
	if (!game_assets_place(name, strlen(name), place_game, place_folder) ||
		!game_assets_same(game, strlen(game), place_game) || !game_assets_same(folder, strlen(folder), place_folder))
	{
		name[0] = '\0';
		return 0;
	}
	return 1;
}

/* a pack's folder (maps_<pack>) as the player is told of it, into shown
(size bytes): assets_halo/cex */
CONTENT_BYTES_INLINE const char *game_assets_pack_shown(const char *pack, char *shown, size_t size);

/* a folder's name as the player is told of it, by its old name (maps_ce:
"assets_halo/ce"), into shown (size bytes); a name that is no one's, and
every name on a console, as it is */
CONTENT_BYTES_INLINE const char *game_assets_shown(const char *name, char *shown, size_t size)
{
#ifndef HALO_CONSOLE_MAP_FOLDERS
	char game[GAME_ASSETS_NAME_LENGTH + 1], folder[GAME_ASSETS_NAME_LENGTH + 1];

	if (game_assets_place(name, strlen(name), game, folder))
	{
		snprintf(shown, size, "%s/%s", game, folder);
		return shown;
	}
#endif
	snprintf(shown, size, "%s", name);
	return shown;
}

CONTENT_BYTES_INLINE const char *game_assets_pack_shown(const char *pack, char *shown, size_t size)
{
	char name[GAME_ASSETS_NAME_LENGTH + 1];

	snprintf(name, sizeof(name), "maps_%s", pack ? pack : "");
	return game_assets_shown(name, shown, size);
}

#endif
