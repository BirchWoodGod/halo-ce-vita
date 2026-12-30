/*
SHADOWRUN_LAYOUTS.C

The Shadowrun prototype's 2005 campaign map, The Artifact (missionlet), as
a multiplayer arena: its scenario has one starting location and no
netgame flags, so in a Shadowrun game the mode gives it one of Punny88's
(HCH) layouts (port/assets/shadowrun/missionlet_layouts.json, made into
shadowrun_layouts_data.h by tools/shadowrun_layouts.py): Red's and Blue's
starting locations, Red's pickup (the artifact's home, a CTF flag of team
0) and Blue's goal (team 1's). Its blocks are new ones in the tag cache's
room after the tags (cache_files_tag_room, kept by
cache_files_reserved_after_tags until the next map); the map file and the
loaded tags' own blocks are not changed. Each point is set on the floor
under it.

Given as a game on it starts (game_engine.c, any game type in Shadowrun
mode): the ShadowRun game type takes an artifact layout (RNA Yard by
default), the others a Slayer one (Security Block by default; Halo's game
types spawn on its starts as on R6's, shadowrun_starts_prepare, and CTF's
flags are its two bases). HALO_SHADOWRUN_LAYOUT=<name> picks one
(rna_yard, freight_exchange, freight_line, vault_break, mask_vault,
service_loop, cathedral_court, security_block, pelican_apron); none leaves
the map as it is.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "math/real_math.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "game/players.h"
#include "game/game_globals.h"
#include "game/game_engine.h"
#include "items/weapon_definitions.h"
#include "shadowrun_mode.h"
#include "shadowrun_layouts.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef HALO_CONSOLE_NO_FORGE

/* ---------- structures */

struct shadowrun_layout
{
	char const *name;
	char const *title;
	boolean artifact;           /* an artifact layout (else Slayer's) */
	real pickup[3];
	real goal[3];
	short red_count;
	real red[16][4];
	short blue_count;
	real blue[16][4];
};

#include "../../../../linux/game/shadowrun_layouts_data.h"

enum
{
	/* the starting locations' game type (Punny88's R6: 6, ShadowRun) */
	SHADOWRUN_LAYOUT_GAME_TYPE = 6,
	SHADOWRUN_LAYOUT_FLOOR_FLAGS = FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) |
		FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit),
};

void *cache_files_tag_room(unsigned long *size);
extern unsigned long cache_files_reserved_after_tags;

/* ---------- globals */

/* (the room this took last: given back if nothing took more since) */
static unsigned long shadowrun_layout_room_from;
static unsigned long shadowrun_layout_room_to;

/* ---------- private code */

static struct shadowrun_layout const *layout_find(
	char const *name)
{
	long index;

	for (index = 0; index < (long)NUMBEROF(shadowrun_layouts); index++)
	{
		if (!strcmp(shadowrun_layouts[index].name, name))
			return &shadowrun_layouts[index];
	}
	return NULL;
}

/* the floor under a point: from 1.5 above it, 4.5 down */
static void layout_floor(
	real_point3d *point)
{
	struct collision_result collision;
	real_point3d from = *point;
	real_vector3d down = { 0.0f, 0.0f, -4.5f };

	from.z += 1.5f;
	if (collision_test_vector(SHADOWRUN_LAYOUT_FLOOR_FLAGS, &from, &down, NONE, &collision))
		point->z = collision.point.z + 0.05f;
	else
		shadowrun_mode_log("layout: no floor under (%.2f %.2f %.2f): kept", point->x, point->y, point->z);
}

static void layout_start(
	struct player_starting_location *location,
	real const values[4],
	short team_index)
{
	csmemset(location, 0, sizeof(*location));
	location->position.x = values[0];
	location->position.y = values[1];
	location->position.z = values[2];
	location->facing = values[3];
	location->team_index = team_index;
	location->game_types[0] = SHADOWRUN_LAYOUT_GAME_TYPE;
	layout_floor(&location->position);
}

static void layout_flag(
	struct scenario_netgame_flag *flag,
	real const values[3],
	short team_index)
{
	csmemset(flag, 0, sizeof(*flag));
	flag->position.x = values[0];
	flag->position.y = values[1];
	flag->position.z = values[2];
	flag->type = _netgame_flag_ctf_flag;
	flag->team_index = team_index;
	layout_floor(&flag->position);
}

/* a reference to a loaded tag, NONE if there is none */
static void layout_reference(
	struct tag_reference *reference,
	unsigned long group_tag,
	char const *name)
{
	long index = tag_loaded((long)group_tag, name);

	reference->group_tag = group_tag;
	reference->index = index;
	reference->name = index != NONE ? XBOX_ADDRESS(tag_get_name(index)) : 0;
	reference->name_length = index != NONE ? (long)strlen(name) : 0;
}

/* ---------- public code */

boolean shadowrun_layouts_apply(
	void)
{
	char const *chosen = getenv("HALO_SHADOWRUN_LAYOUT");
	struct shadowrun_layout const *layout;
	struct scenario *scenario;
	char const *name;
	char const *default_name;
	unsigned long room_size;
	byte *room;
	unsigned long starts_size;
	unsigned long flags_size;
	unsigned long size;
	byte *memory;
	struct player_starting_location *starts;
	struct scenario_netgame_flag *flags;
	struct game_globals *globals;
	unsigned long information_size;
	short index;

	if (!shadowrun_mode_active() || global_scenario_index == NONE)
		return FALSE;
	name = tag_get_name(global_scenario_index);
	if (!name || !strstr(name, SHADOWRUN_LAYOUTS_MAP))
		return FALSE;
	scenario = global_scenario_get();
	if (scenario->netgame_flags.count > 0)
		return FALSE;
	if (chosen && !strcmp(chosen, "none"))
	{
		shadowrun_mode_log("layout: %s kept as it is (HALO_SHADOWRUN_LAYOUT=none)", name);
		return FALSE;
	}
	default_name = game_engine && game_engine->type == game_engine_shadowrun ? SHADOWRUN_LAYOUTS_DEFAULT :
		SHADOWRUN_LAYOUTS_DEFAULT_SLAYER;
	layout = layout_find(chosen && *chosen ? chosen : default_name);
	if (!layout)
	{
		shadowrun_mode_log("layout: no layout \"%s\"; the default", chosen);
		layout = layout_find(default_name);
	}
	/* (the room this took for the last map's is free again) */
	if (cache_files_reserved_after_tags == shadowrun_layout_room_to && shadowrun_layout_room_to)
		cache_files_reserved_after_tags = shadowrun_layout_room_from;
	starts_size = (unsigned long)(layout->red_count + layout->blue_count) * sizeof(struct player_starting_location);
	flags_size = 2 * sizeof(struct scenario_netgame_flag);
	globals = scenario_get_game_globals();
	information_size = globals && globals->multiplayer_information.count <= 0 ?
		sizeof(struct game_globals_multiplayer_information) : 0;
	size = (starts_size + flags_size + information_size + 15) & ~15UL;
	room = (byte *)cache_files_tag_room(&room_size);
	if (!room || cache_files_reserved_after_tags + size > room_size)
	{
		shadowrun_mode_log("layout: no room after the tags for %s (%lu bytes)", layout->name, size);
		return FALSE;
	}
	memory = room + cache_files_reserved_after_tags;
	shadowrun_layout_room_from = cache_files_reserved_after_tags;
	cache_files_reserved_after_tags += size;
	shadowrun_layout_room_to = cache_files_reserved_after_tags;
	starts = (struct player_starting_location *)memory;
	flags = (struct scenario_netgame_flag *)(memory + starts_size);
	for (index = 0; index < layout->red_count; index++)
		layout_start(&starts[index], layout->red[index], 0);
	for (index = 0; index < layout->blue_count; index++)
		layout_start(&starts[layout->red_count + index], layout->blue[index], 1);
	layout_flag(&flags[0], layout->pickup, 0);
	layout_flag(&flags[1], layout->goal, 1);
	/* (its multiplayer globals, which the campaign map has none of: the
	artifact, shadowrun_content.c's, and the player's biped) */
	if (information_size)
	{
		struct game_globals_multiplayer_information *information =
			(struct game_globals_multiplayer_information *)(memory + starts_size + flags_size);

		csmemset(information, 0, sizeof(*information));
		layout_reference(&information->flag, 0x77656170 /* 'weap' */, "weapons\\flag\\flag");
		layout_reference(&information->unit, 0x62697064 /* 'bipd' */, "characters\\sr_player\\sr_player");
		globals->multiplayer_information.count = 1;
		globals->multiplayer_information.address = XBOX_ADDRESS(information);
		/* (no arena map to bring the 2004 build's artifact from,
		shadowrun_content.c: the ninja's katana (no ninja in an arena; a player
		can hold it, unit_can_use_weapon, as Halo's sword and the trolls' gun
		can't) stands in,
		made a flag for this map's load, weapon_is_flag's bit) */
		if (information->flag.index == NONE)
		{
			layout_reference(&information->flag, 0x77656170 /* 'weap' */, "shadowrunstuff\\katana\\ninja_katana");
			if (information->flag.index != NONE)
			{
				struct weapon_definition *sword = (struct weapon_definition *)tag_get(0x77656170, information->flag.index);

				sword->weapon.flags |= 1UL << 3;
				/* (and it stays when dropped) */
				SET_FLAG(sword->weapon.flags, _weapon_detonates_when_dropped_bit, FALSE);
				/* (taken by touch, as a flag is: past the weapons' count) */
				SET_FLAG(sword->weapon.flags, _weapon_must_be_picked_up_bit, FALSE);
				SET_FLAG(sword->weapon.flags, _weapon_doesnt_count_toward_maximum_bit, TRUE);
				shadowrun_mode_log("layout: no 2004 artifact to bring in: %s's ninja katana is the artifact", name);
			}
			else
				shadowrun_mode_log("layout: no artifact weapon (weapons\\flag\\flag) in %s", name);
		}
	}
	scenario->players.count = layout->red_count + layout->blue_count;
	scenario->players.address = XBOX_ADDRESS(starts);
	scenario->netgame_flags.count = 2;
	scenario->netgame_flags.address = XBOX_ADDRESS(flags);
	shadowrun_mode_log("layout: %s as %s, %s (%s's): %d red and %d blue starts, pickup (%.2f %.2f %.2f), goal (%.2f %.2f %.2f), "
		"%.1f apart", name, layout->title, layout->artifact ? "artifact" : "Slayer", SHADOWRUN_LAYOUTS_CREDIT, layout->red_count, layout->blue_count,
		flags[0].position.x, flags[0].position.y, flags[0].position.z, flags[1].position.x, flags[1].position.y,
		flags[1].position.z, sqrtf((flags[0].position.x - flags[1].position.x) * (flags[0].position.x - flags[1].position.x) +
		(flags[0].position.y - flags[1].position.y) * (flags[0].position.y - flags[1].position.y)));
	return TRUE;
}

boolean shadowrun_layouts_map(
	char const *file)
{
	return file && !strcmp(file, SHADOWRUN_LAYOUTS_MAP);
}

/* (the room the CTF flags took last: given back if nothing took more since) */
static unsigned long shadowrun_ctf_room_from;
static unsigned long shadowrun_ctf_room_to;

/* port: CTF on a Shadowrun map with no CTF flags of its own (the 2005-era
maps, ratrace): each team's flag at its own starting location nearest the
middle of that team's starts, on the floor. The map's other netgame flags
are kept; the new block is in the tag cache's room as the layouts' are.
Called after the starts are ready (shadowrun_starts_prepare). Logged */
boolean shadowrun_layouts_ctf_flags(
	void)
{
	struct scenario *scenario;
	struct scenario_netgame_flag *flags;
	boolean has[2] = { FALSE, FALSE };
	struct scenario_netgame_flag *map_flags[2] = { NULL, NULL };
	short best[2] = { NONE, NONE };
	real middle[2][2] = { { 0.0f, 0.0f }, { 0.0f, 0.0f } };
	long counts[2] = { 0, 0 };
	real best_distance[2] = { 0.0f, 0.0f };
	unsigned long room_size;
	unsigned long size;
	byte *room;
	short start_count;
	short index;
	long team;

	if (!shadowrun_mode_active() || global_scenario_index == NONE || !game_engine ||
		game_engine->type != game_engine_ctf)
		return FALSE;
	scenario = global_scenario_get();
	start_count = (short)scenario->players.count;
	for (index = 0; index < scenario->netgame_flags.count; index++)
	{
		struct scenario_netgame_flag *flag = TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, index,
			struct scenario_netgame_flag);

		if (flag->type == _netgame_flag_ctf_flag && flag->team_index >= 0 && flag->team_index < 2 &&
			!has[flag->team_index])
		{
			has[flag->team_index] = TRUE;
			map_flags[flag->team_index] = flag;
			shadowrun_mode_log("ctf: the map's %s flag at (%.2f %.2f %.2f)", flag->team_index ? "blue" : "red",
				flag->position.x, flag->position.y, flag->position.z);
		}
	}
	for (index = 0; index < start_count; index++)
	{
		struct player_starting_location *location = TAG_BLOCK_GET_ELEMENT(&scenario->players, index, struct player_starting_location);

		if (location->team_index < 0 || location->team_index > 1 ||
			!match_game_type(game_engine_ctf, 4, location->game_types))
			continue;
		middle[location->team_index][0] += location->position.x;
		middle[location->team_index][1] += location->position.y;
		counts[location->team_index]++;
	}
	if (counts[0] == 0 || counts[1] == 0)
	{
		if (!has[0] || !has[1])
		{
			shadowrun_mode_log("ctf: no flags on this map and no starts for %s to put them at",
				counts[0] == 0 ? "red" : "blue");
		}
		return FALSE;
	}
	for (team = 0; team < 2; team++)
	{
		middle[team][0] /= (real)counts[team];
		middle[team][1] /= (real)counts[team];
	}
	/* (a Shadowrun map's two CTF flags are its artifact's pickup and goal,
	which may stand among the other team's starts, as ratrace's do: every
	start of both teams nearer the enemy's flag, CTF's rule left nobody a
	spawn. The two swap teams where that puts each nearer its own) */
	if (has[0] && has[1])
	{
		real same = 0.0f, swapped = 0.0f;

		for (team = 0; team < 2; team++)
		{
			real dx = map_flags[team]->position.x - middle[team][0];
			real dy = map_flags[team]->position.y - middle[team][1];
			real ox = map_flags[team]->position.x - middle[1 - team][0];
			real oy = map_flags[team]->position.y - middle[1 - team][1];

			same += sqrtf(dx * dx + dy * dy);
			swapped += sqrtf(ox * ox + oy * oy);
		}
		if (swapped < same)
		{
			map_flags[0]->team_index = 1;
			map_flags[1]->team_index = 0;
			shadowrun_mode_log("ctf: the map's flags stand among the other team's starts: swapped, red's at (%.2f %.2f %.2f)",
				map_flags[1]->position.x, map_flags[1]->position.y, map_flags[1]->position.z);
		}
		return FALSE;
	}
	for (index = 0; index < start_count; index++)
	{
		struct player_starting_location *location = TAG_BLOCK_GET_ELEMENT(&scenario->players, index, struct player_starting_location);
		real dx, dy, distance;

		if (location->team_index < 0 || location->team_index > 1 ||
			!match_game_type(game_engine_ctf, 4, location->game_types))
			continue;
		team = location->team_index;
		dx = location->position.x - middle[team][0];
		dy = location->position.y - middle[team][1];
		distance = dx * dx + dy * dy;
		if (best[team] == NONE || distance < best_distance[team])
		{
			best[team] = index;
			best_distance[team] = distance;
		}
	}
	/* (the room this took for the last map's is free again) */
	if (cache_files_reserved_after_tags == shadowrun_ctf_room_to && shadowrun_ctf_room_to)
		cache_files_reserved_after_tags = shadowrun_ctf_room_from;
	size = ((unsigned long)(scenario->netgame_flags.count + 2) * sizeof(struct scenario_netgame_flag) + 15) & ~15UL;
	room = (byte *)cache_files_tag_room(&room_size);
	if (!room || cache_files_reserved_after_tags + size > room_size)
	{
		shadowrun_mode_log("ctf: no room after the tags for the flags (%lu bytes)", size);
		return FALSE;
	}
	flags = (struct scenario_netgame_flag *)(room + cache_files_reserved_after_tags);
	shadowrun_ctf_room_from = cache_files_reserved_after_tags;
	cache_files_reserved_after_tags += size;
	shadowrun_ctf_room_to = cache_files_reserved_after_tags;
	for (index = 0; index < scenario->netgame_flags.count; index++)
		flags[index] = *TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, index, struct scenario_netgame_flag);
	for (team = 0; team < 2; team++)
	{
		struct player_starting_location *location;
		real values[3];

		if (has[team])
			continue;
		location = TAG_BLOCK_GET_ELEMENT(&scenario->players, best[team], struct player_starting_location);
		values[0] = location->position.x;
		values[1] = location->position.y;
		values[2] = location->position.z;
		layout_flag(&flags[scenario->netgame_flags.count], values, (short)team);
		shadowrun_mode_log("ctf: no %s flag on this map: at %s's start nearest the middle of their starts, (%.2f %.2f %.2f)",
			team ? "blue" : "red", team ? "blue" : "red", flags[scenario->netgame_flags.count].position.x,
			flags[scenario->netgame_flags.count].position.y, flags[scenario->netgame_flags.count].position.z);
		scenario->netgame_flags.count++;
	}
	scenario->netgame_flags.address = XBOX_ADDRESS(flags);
	return TRUE;
}

#else

boolean shadowrun_layouts_ctf_flags(
	void)
{
	return FALSE;
}

boolean shadowrun_layouts_apply(
	void)
{
	return FALSE;
}

boolean shadowrun_layouts_map(
	char const *file)
{
	(void)file;
	return FALSE;
}

#endif
