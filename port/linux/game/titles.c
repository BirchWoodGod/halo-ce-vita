/*
TITLES.C

This copy's title (titles.h): the mode it plays. Project Ark's Halo 2 or
Halo 3 while that mode is on (picked, with its files here), Stubbs while
Stubbs mode is, the Shadowrun prototype while its mode is, else Halo 1:
vanilla, the packs, SPV3, Custom Edition and MCC's Halo 1 maps all play
Halo 1. Asked once a run, as each mode is.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "game/game_engine.h"
#include "ark_mode.h"
#include "halo2_mode.h"
#include "stubbs_mode.h"
#include "shadowrun_mode.h"
#include "delta.h"
#include "titles.h"

/* (what titles.h says of the Shadowrun prototype is the game's) */
typedef char titles_shadowrun_engine_check[TITLES_SHADOWRUN_ENGINE == game_engine_shadowrun ? 1 : -1];
typedef char titles_shadowrun_capability_check[TITLES_SHADOWRUN_CAPABILITY_BIT == _delta_capability_shadowrun ? 1 : -1];

int title_current(
	void)
{
	/* (Project Ark's Halo 2 mode, the desktop builds' --halo2: Halo 2's or
	Halo 3's) */
	switch (halo2_mode_game())
	{
	case 2:
		return TITLE_HALO2;
	case 3:
		return TITLE_HALO3;
	}
	switch (ark_mode_game())
	{
	case _ark_game_halo2:
		return TITLE_HALO2;
	case _ark_game_halo3:
		return TITLE_HALO3;
	}
	if (stubbs_mode_active())
		return TITLE_STUBBS;
	if (shadowrun_mode_active())
		return TITLE_SHADOWRUN;
	return TITLE_HALO1;
}

/* the network version this host advertises, by its title (titles.h) */
unsigned int title_advertised_version(
	unsigned int version)
{
	return titles_advertised_version(version, title_current());
}

/* the title of a listed or advertised game (titles.h): what it says of
itself (titles_listed_title), else, when its host set the closed bit, the
title whose maps this copy has its map among (a Halo 2 host's game on
zanzibar, with the player's Halo 2 files here; a Halo 3 host's on
riverworld, to a copy in Halo 3 mode); else Halo 1 */
int title_of_listed_game(
	int engine,
	unsigned long capabilities,
	unsigned int version,
	char const *map_name)
{
	int title = titles_listed_title(engine, capabilities);

	if (title == TITLE_HALO1 && (version & TITLES_CLOSED_VERSION) && map_name && map_name[0])
	{
		int other = halo2_mode_title_of_map(map_name);

		if (other == 2)
			return TITLE_HALO2;
#ifdef HALO_HALO2
		if (other == 3)
			return TITLE_HALO3;
#endif
	}
	return title;
}
