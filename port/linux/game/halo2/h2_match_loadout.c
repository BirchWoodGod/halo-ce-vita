/*
H2_MATCH_LOADOUT.C

A matchmaking game's starting weapons on a Halo 2 or Halo 3 level: the
battle rifle, when the site's match says "loadout": "br" (a dedicated
server in matchmaking, server_matchmaking.c; docs/delta/control.md,
Matchmaking).

As the originals' battle rifle starts did it: the variant's primary weapon
is the battle rifle, and its secondary stays what the game would have given.
- Halo 2 (multiplayer_starting_weapons.cpp, unit_give_starting_weapons): a
  variant's primary and secondary weapon settings stand in for the two the
  map's starting equipment gives for the game type; a secondary left at the
  map's keeps the map's second weapon (the SMG where it gives one).
- Halo 3 (game_engine_spawning.cpp, game_engine_add_starting_equipment;
  game_engine_util.cpp): a trait set's initial primary and secondary weapons,
  the secondary left at the map's default being the map's starting profile's
  second weapon - none on the multiplayer maps.
So a new body's weapon in hand becomes the battle rifle, and the weapon it
holds besides stays (none if that was the battle rifle). On Halo 2's maps,
whose starting equipment gives most game types the SMG alone, the SMG goes
besides the rifle: the BR and SMG start players knew from its matchmaking
(the variants themselves came from Bungie's servers, not the files). On
Halo 3's, whose starting profile is the assault rifle alone, the rifle is
alone too: the default trait set's secondary weapon is none. A player whose
Halo 3 role or built-in variant gives weapons of its own (a zombie's sword, a
VIP's magnum, a set's loadout) keeps them. Host only: the weapons are the
host's objects, which every machine is sent.

HALO_TEST_MATCH_LOADOUT=br: a test's loadout, without a match (a local or
network test game). HALO_LOADOUT_LOG=1: every new body's weapons logged,
with a loadout or without.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "cache/cache_files.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "items/weapons.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean network_game_distributed_client(void);
boolean h2_rules_level(void);
boolean h3_level_direct_loaded(void);
/* (h3_gametypes.c) a player's role or the built-in variant gives him weapons of its own */
boolean h3_gametypes_gives_weapons(long player_index);
/* (h3_gameplay.c) a Halo 3 level's starting weapon made where its player stands */
void h3_gameplay_starting_weapon_place(long unit_index, struct object_placement_data *placement);

enum
{
	_match_loadout_none = 0,
	_match_loadout_br,
};

#define MATCH_LOADOUT_PLAYERS 64

static struct
{
	/* the match's loadout (the site's), _match_loadout_* */
	long loadout;
	/* each player's body last seen, and the tick last seen (a new game: an earlier one) */
	long body[MATCH_LOADOUT_PLAYERS];
	long last_tick;
	/* the battle rifle's tag, and the scenario it was looked up for */
	long battle_rifle;
	long battle_rifle_scenario;
	long battle_rifle_logged;
} match_loadout = { .last_tick = 0x7FFFFFFF, .battle_rifle = NONE, .battle_rifle_scenario = NONE, .battle_rifle_logged = NONE };

static long loadout_named(char const *name)
{
	if (!name || !name[0] || !strcmp(name, "default"))
		return _match_loadout_none;
	if (!strcmp(name, "br"))
		return _match_loadout_br;
	return NONE;
}

/* (server_matchmaking.c) the loadout of the match the server took ("" or NULL: none, the game's own) */
void h2_match_loadout_set(char const *name)
{
	long loadout = loadout_named(name);

	if (loadout == NONE)
	{
		platform_log("match loadout: '%s' is not one this server knows: the game's own weapons", name);
		loadout = _match_loadout_none;
	}
	if (loadout != match_loadout.loadout)
		platform_log("match loadout: %s", loadout == _match_loadout_br ? "the battle rifle start" : "the game's own weapons");
	match_loadout.loadout = loadout;
}

static long loadout_now(void)
{
	static long test = -2;

	if (test == -2)
	{
		char const *name = getenv("HALO_TEST_MATCH_LOADOUT");

		test = name && name[0] ? loadout_named(name) : NONE;
	}
	return test != NONE ? test : match_loadout.loadout;
}

static char const *leaf_of(char const *name)
{
	char const *slash = name ? strrchr(name, '\\') : NULL;

	return slash ? slash + 1 : name;
}

/* the level's battle rifle: its weapon tag whose last name is battle_rifle (the made one's - "h3_" before it - first) */
static long battle_rifle(void)
{
	struct tag_iterator tags;
	long tag_index, found = NONE;
	int pass;

	if (match_loadout.battle_rifle_scenario == global_scenario_index)
		return match_loadout.battle_rifle;
	for (pass = 0; pass < 2 && found == NONE; pass++)
	{
		tag_iterator_new(&tags, 'weap');
		while ((tag_index = tag_iterator_next(&tags)) != NONE)
		{
			char const *leaf = leaf_of(tag_get_name(tag_index));

			if (leaf && (pass ? !strcmp(leaf, "battle_rifle") : !strcmp(leaf, "h3_battle_rifle")))
			{
				found = tag_index;
				break;
			}
		}
	}
	match_loadout.battle_rifle = found;
	match_loadout.battle_rifle_scenario = global_scenario_index;
	return found;
}

static char const *weapon_name(long weapon_index)
{
	struct object_datum *weapon = weapon_index != NONE ? object_try_and_get(weapon_index) : NULL;

	return weapon ? tag_get_name(weapon->definition_index) : "none";
}

/* a body's weapon in hand and the one it holds besides (NONE: none) */
static void body_weapons(struct unit_datum *unit, long *primary, long *secondary)
{
	short k;

	*primary = *secondary = NONE;
	if (VALID_INDEX(unit->unit.current_weapon_index, MAXIMUM_WEAPONS_PER_UNIT))
		*primary = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
	for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++)
	{
		long weapon = unit->unit.weapon_object_indices[k];

		if (weapon == NONE)
			continue;
		if (*primary == NONE)
			*primary = weapon;
		else if (weapon != *primary && *secondary == NONE)
			*secondary = weapon;
	}
}

static boolean give(long unit_index, long definition_index, boolean in_hand)
{
	struct object_placement_data placement;
	long weapon_index;

	object_placement_data_new(&placement, definition_index, NONE);
	h3_gameplay_starting_weapon_place(unit_index, &placement);
	weapon_index = object_new(&placement);
	if (weapon_index == NONE)
		return FALSE;
	if (unit_add_weapon_to_inventory(unit_index, weapon_index, in_hand ? 2 : 0))
		return TRUE;
	object_delete(weapon_index);
	return FALSE;
}

/* a new body's weapon in hand made the battle rifle, the other it holds kept */
static void give_battle_rifle(long player_index, long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	long rifle = battle_rifle(), primary, secondary, secondary_definition;
	struct object_datum *object;

	if (rifle == NONE)
	{
		if (match_loadout.battle_rifle_logged != global_scenario_index)
			platform_log("match loadout: this level has no battle rifle: the game's own weapons");
		match_loadout.battle_rifle_logged = global_scenario_index;
		return;
	}
	body_weapons(unit, &primary, &secondary);
	object = primary != NONE ? object_try_and_get(primary) : NULL;
	if (object && object->definition_index == rifle)
		return;
	object = secondary != NONE ? object_try_and_get(secondary) : NULL;
	secondary_definition = object ? object->definition_index : NONE;
	/* (Halo 2: a start of one weapon - the SMG of most of its maps - keeps it besides the rifle, the BR and SMG
	start of its matchmaking games) */
	if (secondary_definition == NONE && h2_rules_level() && primary != NONE && (object = object_try_and_get(primary)) != NULL)
		secondary_definition = object->definition_index;
	if (secondary_definition == rifle)
		secondary_definition = NONE;
	unit_delete_all_weapons(unit_index);
	give(unit_index, rifle, TRUE);
	if (secondary_definition != NONE)
		give(unit_index, secondary_definition, FALSE);
	if (getenv("HALO_LOADOUT_LOG"))
		platform_log("match loadout %ld: player %ld given the battle rifle (%s)%s%s", (long)game_time_get(),
			(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index), tag_get_name(rifle), secondary_definition != NONE ? ", kept " : "",
			secondary_definition != NONE ? tag_get_name(secondary_definition) : "");
}

/* (game_engine.c's update, every tick) */
void h2_match_loadout_update(void)
{
	struct data_iterator iterator;
	long loadout, now;
	boolean log;

	if (!game_engine_running() || (!h2_rules_level() && !h3_level_direct_loaded()) || network_game_distributed_client())
		return;
	loadout = loadout_now();
	log = getenv("HALO_LOADOUT_LOG") != NULL;
	if (loadout == _match_loadout_none && !log)
		return;
	now = (long)game_time_get();
	if (now < match_loadout.last_tick)
		csmemset(match_loadout.body, 0xFF, sizeof(match_loadout.body));
	match_loadout.last_tick = now;
	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator))
	{
		struct player_datum *player = player_get(iterator.datum_index);
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

		if (absolute < 0 || absolute >= MATCH_LOADOUT_PLAYERS || player->unit_index == NONE ||
			match_loadout.body[absolute] == player->unit_index)
		{
			continue;
		}
		match_loadout.body[absolute] = player->unit_index;
		if (log)
		{
			long primary, secondary;

			body_weapons(unit_get(player->unit_index), &primary, &secondary);
			platform_log("match loadout %ld: player %ld's new body: %s in hand, %s besides (game engine %d)", now, absolute,
				weapon_name(primary), weapon_name(secondary), (int)game_engine_get_variant()->game_engine_index);
		}
		if (loadout != _match_loadout_br)
			continue;
		if (h3_level_direct_loaded() && h3_gametypes_gives_weapons(iterator.datum_index))
			continue;
		give_battle_rifle(iterator.datum_index, player->unit_index);
	}
}
