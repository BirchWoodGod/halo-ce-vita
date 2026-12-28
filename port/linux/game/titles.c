/*
TITLES.C

This copy's title (titles.h): the mode it plays. Project Ark's Halo 2 or
Halo 3 while Halo 2 mode is on (picked, with its files here), Stubbs while
Stubbs mode is, the Shadowrun prototype while its mode is, else Halo 1:
vanilla, the packs, SPV3, Custom Edition and MCC's Halo 1 maps all play
Halo 1. Asked once a run, as each mode is.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "game/game_engine.h"
#include "halo2_mode.h"
#include "stubbs_mode.h"
#include "shadowrun_mode.h"
#include "delta.h"
#include "titles.h"
#include "halo_map_families.h"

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
		return halo3odst_mode_active() ? TITLE_HALO3ODST : TITLE_HALO3;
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

/* the title of an advertised game (titles.h): what its host says, else what
it says of itself (titles_of_listing); and, for a closed game whose host is
a build of our code that says no title (0.9.3's Project Ark hosts, until
every one is on a build that says it), the title whose maps this copy has
its map among */
int title_of_advertised_game(
	int engine,
	const unsigned char *reserved,
	int size,
	int ours,
	char const *map_name)
{
	int title = titles_of_listing(titles_advertised_said(reserved, size), engine, 0);
	unsigned int version = reserved && size >= 2 ? (unsigned int)(reserved[0] | reserved[1] << 8) : 0;

	if (title == TITLE_HALO1 && ours && titles_advertised_said(reserved, size) == TITLE_UNKNOWN &&
		(version & TITLES_CLOSED_VERSION) && version < TITLES_ADVERTISED_OTHER_LAYOUT && map_name && map_name[0])
	{
		/* (an advertisement names its map as the game's protocol does: a
		Halo 2 menus' lockout@halo2 as maps_halo2\lockout.halo2,
		map_family_wire_name; read back first, or the joiner takes a Halo 2
		host's game for Halo 1's and its settings for another layout) */
		char name[128];
		int other;

		map_family_from_wire_name(map_name, name, (long)sizeof(name));
		other = halo2_mode_title_of_map(name);

		if (other == 2)
			return TITLE_HALO2;
		if (other == 3)
			return TITLE_HALO3;
	}
	return title;
}
