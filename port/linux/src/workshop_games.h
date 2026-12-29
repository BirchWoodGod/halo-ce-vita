/*
WORKSHOP_GAMES.H

Which game a Steam Workshop item of MCC's (app 976730) is for: the shared
core of the Workshop's Halo CE, Halo 2 and Halo 3 lists, with one small
adapter per game. MCC's Workshop mixes its games; an item says which one
twice, in Steam's tags (Halo1, Halo2, Halo3, with Multiplayer or Campaign)
and in its ModInfo.json's Engine. Both are read here, nowhere else.

- Halo CE: tag Halo1, Engine "Halo1"; multiplayer and campaign items.
- Halo 2: tag Halo2 with Multiplayer, Engine "Halo2".
- Halo 3: tag Halo3 with Multiplayer, Engine "Halo3".
- Halo 2 Anniversary multiplayer (tag Halo2A) and Halo 3: ODST (tag
  Halo3ODST) are never kept: an item with either tag is no item of ours,
  whatever else it is tagged, and their Engine values are none of the three.

Matches are exact (Steam's tags and MCC's Engine values are case as
written). No game, SDL or file system: workshop_list.c, steam_workshop.c
and mcc_workshop.c read through it, and its tests build anywhere
(port/linux/tests/workshop_list_test.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef WORKSHOP_GAMES_H
#define WORKSHOP_GAMES_H

#include <string.h>

/* the games, as bits (an item tagged for two is in both lists) */
enum
{
	WORKSHOP_GAME_HALO1 = 1,
	WORKSHOP_GAME_HALO2 = 2,
	WORKSHOP_GAME_HALO3 = 4,
	WORKSHOP_GAMES_ALL = 7,
	WORKSHOP_GAME_COUNT = 3,
};

/* the per-game adapter */
struct workshop_game_adapter
{
	int game;
	/* ModInfo.json's Engine, and Steam's tag */
	const char *engine;
	const char *tag;
	/* only Steam's Multiplayer items are kept */
	int multiplayer_only;
	/* the list's word for it */
	const char *name;
};

/* the which-th game's adapter (0 Halo CE, 1 Halo 2, 2 Halo 3), NULL past the last */
static inline const struct workshop_game_adapter *workshop_game_adapter(int which)
{
	static const struct workshop_game_adapter adapters[WORKSHOP_GAME_COUNT] =
	{
		{ WORKSHOP_GAME_HALO1, "Halo1", "Halo1", 0, "HALO CE" },
		{ WORKSHOP_GAME_HALO2, "Halo2", "Halo2", 1, "HALO 2" },
		{ WORKSHOP_GAME_HALO3, "Halo3", "Halo3", 1, "HALO 3" },
	};

	return which >= 0 && which < WORKSHOP_GAME_COUNT ? &adapters[which] : NULL;
}

/* a game's adapter by its bit, NULL for none */
static inline const struct workshop_game_adapter *workshop_game_of(int game)
{
	int which;

	for (which = 0; which < WORKSHOP_GAME_COUNT; which++)
	{
		if (workshop_game_adapter(which)->game == game)
			return workshop_game_adapter(which);
	}
	return NULL;
}

/* ModInfo.json's Engine: the game's bit, 0 for any other (Halo2A, Halo3ODST, HaloReach...) */
static inline int workshop_game_of_engine(const char *engine)
{
	int which;

	for (which = 0; engine && which < WORKSHOP_GAME_COUNT; which++)
	{
		if (!strcmp(engine, workshop_game_adapter(which)->engine))
			return workshop_game_adapter(which)->game;
	}
	return 0;
}

/* a Steam tag: the game's bit, 0 for any other */
static inline int workshop_game_of_tag(const char *tag)
{
	int which;

	for (which = 0; tag && which < WORKSHOP_GAME_COUNT; which++)
	{
		if (!strcmp(tag, workshop_game_adapter(which)->tag))
			return workshop_game_adapter(which)->game;
	}
	return 0;
}

/* a Steam tag that makes an item none of ours (Halo 2 Anniversary
multiplayer, Halo 3: ODST) */
static inline int workshop_game_tag_refused(const char *tag)
{
	return tag && (!strcmp(tag, "Halo2A") || !strcmp(tag, "Halo3ODST"));
}

/* the games an item of Steam's is kept for: its games' tags (bits), less
the multiplayer-only games' when it isn't tagged Multiplayer; none when it
has a refused tag */
static inline int workshop_games_kept(int tagged, int refused, int multiplayer)
{
	int which, kept = 0;

	if (refused)
		return 0;
	for (which = 0; which < WORKSHOP_GAME_COUNT; which++)
	{
		const struct workshop_game_adapter *adapter = workshop_game_adapter(which);

		if ((tagged & adapter->game) && (multiplayer || !adapter->multiplayer_only))
			kept |= adapter->game;
	}
	return kept;
}

#endif
