/*
SETUP_GAMES.H

What is ready to play on this memory card (setup_games.c), for the YOUR
GAMES screen (setup_first.c) and the look ahead after an update
(host/vita_made_levels.c): Halo CE's maps, and each Halo 2 and Halo 3 level
compiled on a PC (the data folder's vitamaps/halo2/<level>/ and
vitamaps/halo3/<level>/: the game's port/linux/game/halo2/h3_vita_maps.c).

It reads the first bytes of a level's manifest and tag image, the size of
the map the level was made from and, for the level's name, a few bytes of
the player's own map files. It writes nothing. Plain C with no Vita in it:
tests/first_test.c runs it on a PC.
*/

#ifndef WARTHOG_VITA_SETUP_GAMES_H
#define WARTHOG_VITA_SETUP_GAMES_H

enum
{
	SETUP_GAMES_MAXIMUM_LEVELS = 96,
	SETUP_GAMES_NAME_SIZE = 64,
};

/* a build's versions of a compiled level's makers, in the order
setup_games_versions's caller fills them: Halo 3's BSP, bitmaps, light and
tags, then Halo 2's make and its folder's format */
enum
{
	SETUP_GAMES_VERSION_BSP,
	SETUP_GAMES_VERSION_BITMAPS,
	SETUP_GAMES_VERSION_LIGHT,
	SETUP_GAMES_VERSION_TAGS,
	SETUP_GAMES_VERSION_HALO2_MAKE,
	SETUP_GAMES_VERSION_HALO2_FORMAT,
	SETUP_GAMES_VERSIONS
};

enum
{
	SETUP_GAMES_HALO2,
	SETUP_GAMES_HALO3,
	SETUP_GAMES_TITLES
};

/* a level's state, the worst first */
enum
{
	/* a level this build keeps closed (setup_games_level_closed): never
	started, whatever its files */
	SETUP_LEVEL_CLOSED,
	/* the map it was made from is not on the card (or is another copy of
	it, by its size): the game would not take the level */
	SETUP_LEVEL_NO_MAP,
	/* made by another version of the makers: sent again from the PC */
	SETUP_LEVEL_SEND_AGAIN,
	SETUP_LEVEL_READY,
};

struct setup_games_level
{
	int title;
	int state;
	/* its folder's name (guardian) and the name players know it by, from
	the player's own files (Guardian), else the folder's */
	char folder[SETUP_GAMES_NAME_SIZE];
	char name[SETUP_GAMES_NAME_SIZE];
	/* the set of the player's files it was made from, as its manifest says
	(xbox, xbox360, mcc; none: the older single folder) */
	char set[16];
};

struct setup_games_places
{
	/* the app's data folder (no closing slash) */
	const char *data_folder;
	/* the folder Halo CE's maps are read from */
	const char *halo_maps;
	/* this build's versions, or NULL: a build without the Halo 2 and Halo 3
	modes, which plays none of the levels */
	const unsigned long *versions;
};

struct setup_games
{
	int halo_ready;
	/* the build has the Halo 2 and Halo 3 modes */
	int modes;
	int count;
	/* by title: levels ready, to send again, without their map, closed in
	this build */
	int ready[SETUP_GAMES_TITLES], send_again[SETUP_GAMES_TITLES], no_map[SETUP_GAMES_TITLES];
	int closed[SETUP_GAMES_TITLES];
	struct setup_games_level levels[SETUP_GAMES_MAXIMUM_LEVELS];
};

/* whether this build keeps a level closed: the campaigns' levels while
the campaigns are off (build.py --vita-campaign off: VITA_CAMPAIGN_OFF), and
Halo 3's levels named in --vita-h3-hidden-maps (VITA_H3_HIDDEN_MAPS, a
comma list of file names). title: SETUP_GAMES_HALO2 or _HALO3; level: its
file's name (guardian); campaign: 1 when its scenario is known to be a
campaign's, 0 when known not to be, -1 not known (a stock campaign's levels
are named by their mission's number first: 03a_oldmombasa, 010_jungle).
0 open, 1 closed and shown greyed, 2 closed and left off the game's own
lists; why: its words, or NULL */
int setup_games_level_closed(int title, const char *level, int campaign, const char **why);

/* the card looked at: the levels in name order, Halo 2's first */
void setup_games_scan(const struct setup_games_places *places, struct setup_games *games);

/* a level's makers against this build's, by its folder
(<folder>/<name>/...): 0 this build's or not a compiled level to judge, 1
its tags alone are another version's (a Halo 3 level's: made on the Vita
when it is opened), 2 another version's */
int setup_games_level_made(int title, const char *folder, const char *name, const unsigned long *versions);

#endif
