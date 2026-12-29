/*
H3_PLACEMENT_RULES.H

What a Halo 3 multiplayer map's placements say about the games they are for, kept as the map is opened and asked as the
game makes its objects: a placement's symmetry (every game, symmetric games only, asymmetric games only) and, with a
map variant laid over the map, a weapon's spare clips.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H3_PLACEMENT_RULES_H
#define __H3_PLACEMENT_RULES_H

#include "cseries.h"

struct h3_cache;

/* (h3_map_variant_cache_opened) a multiplayer map opened, its map variant - if one is chosen - laid over it: its
placements' rules read. variant_positions: the places (three numbers each) of the variant_count placements the variant
wrote - the map's it moved or changed and its own -, whose weapons' spare clips are the variant's (NULL, 0: no variant) */
void h3_placement_rules_read(
	struct h3_cache *cache,
	unsigned long scenario,
	float const *variant_positions,
	long variant_count);

/* whether what the loaded map places at a point is left out of the game played: placed for symmetric games only in an
asymmetric game, or for asymmetric games only in a symmetric one. Never in a Forge game, which shows every object */
boolean h3_placement_rules_withheld(
	float const *position);

/* (the game's vehicle placements) the same of a scenario's vehicle placement */
boolean h3_placement_rules_vehicle_withheld(
	void const *placement);

/* (the game's thread) a map loaded; each tick: the map's scenery and crates placed for the other kind of game taken
away as the game starts - a joined machine a moment later, once it knows the game is not a Forge game */
void h3_placement_rules_map_loaded(
	void);
void h3_placement_rules_update(
	void);

/* (an item spawn's item just made at a point) a weapon's rounds as the map variant's spare clips say */
void h3_placement_rules_item_made(
	float const *position,
	long item_index);

#endif
