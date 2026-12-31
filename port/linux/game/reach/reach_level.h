/*
REACH_LEVEL.H

Where Reach's maps meet Halo 3 mode (built only with configure.py --reach,
read only with HALO_REACH=1: reach_cache.h). The level make (h3_level.c)
stops at a Reach map with a plain reason, and the lobby's map card names
Reach's maps as Reach's (browser_screen.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef REACH_LEVEL_H
#define REACH_LEVEL_H

struct h3_cache;

/* a Reach map at the level make: what is read of it (its geometry) said in
the log, and why the make stops into why */
void reach_level_refuse(
	struct h3_cache *cache,
	char const *name,
	char *why,
	long why_size);

/* the game a Halo 3 mode map's file (its name, no .map) is, if Reach's:
"Halo: Reach"; NULL for any other, and out of Reach mode */
char const *reach_map_game(
	char const *file);

#endif
