/*
H3_RESULTS.C

A Halo 3 game's results as the original kept them for its stats service
(h3_results.h): the counts of its statistics that this engine's game types
make, its medals under the original's slots, who carries an objective, and
the damage reporting type of the tags a weapon's damage comes from. Halo 3's
results upload (docs/delta/title-results.md) sends them from
title_results_game.c when the game ends. Nothing here changes the game.

Which statistic counts what, as Halo 3 counts it (docs/delta/title-results.md
lists each with the original's index):
- rounds_completed: every player in the game, at each round's end;
  rounds_won: the round's winners - a team game's side with the most points
  that round, else the player with the most, none on a tie. A game of one
  round counts its end. in_round_score: the points of the last round.
- ctf_flag_carrier_kills: a kill of a player holding a flag.
- Oddball: oddball_ball_carrier_kills, a kill of the ball's carrier;
  oddball_kills_as_carrier, a kill made carrying it (the engine counts
  these only where the ball passes by killing). Juggernaut:
  juggernaut_total_control_time, the seconds as the juggernaut.
- King: the kills of a player on the hill and from it (the original keeps
  them in its slots named for the hill's times; here they have Halo 2's
  names, king_kills_on_hill and king_kills_from_hill), and
  king_total_control_time: the seconds on a hill no other side is on (the
  seconds on the hill are this engine's king_time_on_hill).
- VIP: vip_takedowns, a kill of the other team's VIP; vip_kills_as_vip, any
  kill made as the VIP; vip_time_as_vip, the seconds alive as the VIP;
  vip_guard_time, the seconds near a teammate's living VIP;
  vip_lives_as_vip, a body spawned as the VIP.
- Territories: territories_captures, the territory taken (h2_territories.c
  tells it); territories_ousts, a kill of a player inside a territory the
  killer's side holds; territories_time_in_territory, the seconds inside one.
- Infection: infection_infections, a zombie's kill of a human;
  infection_zombie_kills, a human's kill of a zombie;
  infection_time_as_human, the seconds a human while a round's sides are set.
- the medal slots: Halo 3 counts a medal under the number of its event in
  the level's flavor event list; h3_medals.c tells each flavor event it
  raises, counted here for its cause player under that number.
  h3_medals.c tells a kill of or by a ball's or bomb's carrier as the flag's;
  those slots are Oddball's and Assault's own here.
- the damage reporting type: the byte each weapon and projectile tag of the
  level's map keeps it in, by the tag's last name.

Not from the files: the VIP's influence radius (a variant's setting this
engine does not read) is a stand-in, H3R_VIP_GUARD_RADIUS.

Kept on every machine; only the host's are sent. The counts are by absolute
player index and the player's datum, cleared at each game's start.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "items/weapons.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"

#include "h2_assault.h"
#include "h2_territories.h"
#include "h3_cache.h"
#include "h3_level.h"
#include "h3_results.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern unsigned long halo_map_generation;

boolean h3_level_direct_loaded(void);
boolean player_has_ball(long player_index);
/* h3_gametypes.c's */
long h3_gametypes_kind_played(void);
long h3_gametypes_vip_of_team(long team);
long h3_gametypes_infection_zombies(void);
boolean h3_gametypes_scored_by_player(void);
#if defined(HALO_GAME_BROWSER)
boolean game_engine_king_player_on_hill(long player_index);
#endif

/* ---------- constants */

enum
{
	H3R_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	H3R_TEAMS = 16,
	/* this engine's Juggernaut: the oddball engine's ball type that is it (h3_gametypes.c's) */
	H3R_ODDBALL_JUGGERNAUT = 2,
	/* the reporting type's byte in a weapon's tag (before its zoom levels) and
	a projectile's (after its detonation sound), and the types there are */
	H3R_WEAP_REPORTING_TYPE = 0x31C,
	H3R_PROJ_REPORTING_TYPE = 0x1A8,
	/* a weapon's barrels (0x134 each), a barrel's own reporting type and its projectile */
	H3R_WEAP_BARRELS = 0x43C,
	H3R_BARREL_SIZE = 0x134,
	H3R_BARREL_REPORTING_TYPE = 0x94,
	H3R_BARREL_PROJECTILE = 0x98,
	H3R_DAMAGE_REPORTING_TYPES = 61,
	H3R_TYPES = 512,
	H3R_TYPE_NAME = 64,
		/* the medal slots told for another game type's carrier */
	H3R_SLOT_ASSAULT_PLAYER_KILL_CARRIER = 47,
	H3R_SLOT_ODDBALL_CARRIER_KILL_PLAYER = 50,
	H3R_SLOT_FLAG_PLAYER_KILL_CARRIER = 52,
	H3R_SLOT_FLAG_CARRIER_KILL_PLAYER = 53,
	/* the Slayer variants' kinds (h3_gametypes.c's) */
	H3R_KIND_INFECTION = 1,
	H3R_KIND_VIP = 2,
};

/* (a stand-in, not from the files: the VIP's influence radius, world units) */
#define H3R_VIP_GUARD_RADIUS 5.0f

/* ---------- tables */

static struct
{
	char const *key;
	/* counted in ticks, sent in seconds */
	boolean time;
	/* the game type it is of (none: every one) */
	long game_type;
} const h3r_statistics[NUMBER_OF_H3_RESULTS_STATISTICS] =
{
	{ "rounds_completed", FALSE, _h3_results_game_none },
	{ "rounds_won", FALSE, _h3_results_game_none },
	{ "in_round_score", FALSE, _h3_results_game_none },
	{ "ctf_flag_carrier_kills", FALSE, _h3_results_game_ctf },
	{ "oddball_kills_as_carrier", FALSE, _h3_results_game_oddball },
	{ "oddball_ball_carrier_kills", FALSE, _h3_results_game_oddball },
	{ "juggernaut_total_control_time", TRUE, _h3_results_game_juggernaut },
	{ "king_total_control_time", TRUE, _h3_results_game_king },
	{ "king_kills_on_hill", FALSE, _h3_results_game_king },
	{ "king_kills_from_hill", FALSE, _h3_results_game_king },
	{ "vip_takedowns", FALSE, _h3_results_game_vip },
	{ "vip_kills_as_vip", FALSE, _h3_results_game_vip },
	{ "vip_guard_time", TRUE, _h3_results_game_vip },
	{ "vip_time_as_vip", TRUE, _h3_results_game_vip },
	{ "vip_lives_as_vip", FALSE, _h3_results_game_vip },
	{ "territories_captures", FALSE, _h3_results_game_territories },
	{ "territories_ousts", FALSE, _h3_results_game_territories },
	{ "territories_time_in_territory", TRUE, _h3_results_game_territories },
	{ "infection_zombie_kills", FALSE, _h3_results_game_infection },
	{ "infection_infections", FALSE, _h3_results_game_infection },
	{ "infection_time_as_human", TRUE, _h3_results_game_infection },
};

/* the original's medal slots, by its names (snake_case, "medeal-" left off;
"" an unused slot) */
static char const *const h3r_medal_slots[H3_RESULTS_MEDAL_SLOTS] =
{
	"extermination", "perfection",
	"multiple_kill_2", "multiple_kill_3", "multiple_kill_4", "multiple_kill_5", "multiple_kill_6",
	"multiple_kill_7", "multiple_kill_8", "multiple_kill_9", "multiple_kill_10",
	"5_kills_in_a_row", "10_kills_in_a_row", "15_kills_in_a_row", "20_kills_in_a_row", "25_kills_in_a_row",
	"30_kills_in_a_row",
	"sniper_kill_5", "sniper_kill_10", "shotgun_kill_5", "shotgun_kill_10", "collision_kill_5", "collision_kill_10",
	"sword_kill_5", "sword_kill_10", "juggernaut_kill_5", "juggernaut_kill_10", "zombie_kill_5", "zombie_kill_10",
	"human_kill_5", "human_kill_10", "human_kill_15", "koth_kill_5",
	"shotgun_kill_sword", "vehicle_impact_kill", "vehicle_hijack", "aircraft_hijack", "deadplayer_kill",
	"player_kill_spreeplayer", "spartanlaser_kill", "stickygrenade_kill", "sniper_kill", "bashbehind_kill",
	"bash_kill", "flame_kill", "driver_assist_gunner", "assault_bomb_planted", "assault_player_kill_carrier",
	"vip_player_kill_vip", "juggernaut_player_kill_juggernaut", "oddball_carrier_kill_player", "ctf_flag_captured",
	"ctf_flag_player_kill_carrier", "ctf_flag_carrier_kill_player", "infection_survive",
	"", "", "",
};

/* ---------- globals */

static struct
{
	/* each absolute index's player (NONE: none yet) */
	long datum[H3R_PLAYERS];
	long counts[H3R_PLAYERS][NUMBER_OF_H3_RESULTS_STATISTICS];
	unsigned short medal_slots[H3R_PLAYERS][H3_RESULTS_MEDAL_SLOTS];
	/* the body each player last had (a new one: a spawn) */
	long last_unit[H3R_PLAYERS];
	/* the scores when the round began */
	long player_base[H3R_PLAYERS];
	long team_base[H3R_TEAMS];
	boolean rounds_ended;
	boolean game_ended;
} h3r;

static struct
{
	boolean tried;
	long scenario_index;
	unsigned long generation;
	long count;
	struct
	{
		char name[H3R_TYPE_NAME];
		boolean weapon;
		unsigned char type;
	} tags[H3R_TYPES];
} h3r_types;

/* ---------- private code */

static boolean h3r_log(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = getenv("HALO_H3_RESULTS_LOG") && atoi(getenv("HALO_H3_RESULTS_LOG")) ? 1 : 0;
	return wanted > 0;
}

static long h3r_absolute(long player_index)
{
	long absolute = player_index == NONE ? NONE : DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);

	return absolute >= 0 && absolute < H3R_PLAYERS ? absolute : NONE;
}

/* a player's row: made for a new player (made: when asked), NONE none */
static long h3r_row(long player_index, boolean make)
{
	long absolute = h3r_absolute(player_index);

	if (absolute == NONE)
		return NONE;
	if (h3r.datum[absolute] != player_index)
	{
		if (!make)
			return NONE;
		h3r.datum[absolute] = player_index;
		csmemset(h3r.counts[absolute], 0, sizeof(h3r.counts[absolute]));
		csmemset(h3r.medal_slots[absolute], 0, sizeof(h3r.medal_slots[absolute]));
		h3r.last_unit[absolute] = NONE;
		h3r.player_base[absolute] = 0;
	}
	return absolute;
}

static boolean h3r_living_unit(struct player_datum const *player)
{
	struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;

	return unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);
}

static boolean h3r_unit_carries_flag(long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	long k;

	if (!unit)
		return FALSE;
	for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++)
	{
		long weapon_index = unit->unit.weapon_object_indices[k];

		if (weapon_index != NONE && object_try_and_get(weapon_index) && weapon_is_flag(weapon_index))
			return TRUE;
	}
	return FALSE;
}

/* whether a player is his team's VIP now */
static boolean h3r_is_vip(long player_index, struct player_datum const *player)
{
	return VALID_INDEX(player->team_index, 2) && h3_gametypes_vip_of_team(player->team_index) == player_index;
}

static long h3r_player_score(long player_index)
{
	return game_engine && game_engine->get_player_score ? game_engine->get_player_score(player_index, _get_score_individual) : 0;
}

/* a round over: everyone in it completed it, its winners won it; the next round's scores start here */
static void h3r_round_over(void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	boolean teams = game_engine_has_teams() && !h3_gametypes_scored_by_player();
	long best = 0, winner = NONE, team;
	boolean tied = FALSE, any = FALSE;

	/* (the winner: the side, or the player, that gained the most this round; nobody on a tie) */
	if (teams)
	{
		for (team = 0; team < H3R_TEAMS; team++)
		{
			long gained = game_engine_get_team_score((short)team) - h3r.team_base[team];
			boolean playing = FALSE;

			data_iterator_new(&iterator, player_data);
			while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
				playing |= !player->quit_out_of_game && player->team_index == team;
			if (!playing)
				continue;
			if (!any || gained > best)
				best = gained, winner = team, tied = FALSE;
			else if (gained == best)
				tied = TRUE;
			any = TRUE;
		}
	}
	else
	{
		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			long row = h3r_row(iterator.datum_index, TRUE);
			long gained;

			if (player->quit_out_of_game || row == NONE)
				continue;
			gained = h3r_player_score(iterator.datum_index) - h3r.player_base[row];
			if (!any || gained > best)
				best = gained, winner = iterator.datum_index, tied = FALSE;
			else if (gained == best)
				tied = TRUE;
			any = TRUE;
		}
	}
	if (tied)
		winner = NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long row = h3r_row(iterator.datum_index, TRUE);

		if (player->quit_out_of_game || row == NONE)
			continue;
		h3r.counts[row][_h3_results_rounds_completed]++;
		if (winner != NONE && (teams ? player->team_index == winner : iterator.datum_index == winner))
			h3r.counts[row][_h3_results_rounds_won]++;
		h3r.counts[row][_h3_results_in_round_score] = h3r_player_score(iterator.datum_index) - h3r.player_base[row];
		h3r.player_base[row] = h3r_player_score(iterator.datum_index);
	}
	for (team = 0; team < H3R_TEAMS; team++)
		h3r.team_base[team] = game_engine_get_team_score((short)team);
}

/* ---------- public code */

void h3_results_clear(void)
{
	long k;

	csmemset(&h3r, 0, sizeof(h3r));
	for (k = 0; k < H3R_PLAYERS; k++)
	{
		h3r.datum[k] = NONE;
		h3r.last_unit[k] = NONE;
	}
}

long h3_results_game_type(void)
{
	struct game_variant const *variant;

	if (!h3_level_direct_loaded() || !game_engine_running())
		return _h3_results_game_none;
	variant = game_engine_get_variant();
	switch (variant->game_engine_index)
	{
	case game_engine_slayer:
		switch (h3_gametypes_kind_played())
		{
		case H3R_KIND_INFECTION: return _h3_results_game_infection;
		case H3R_KIND_VIP: return _h3_results_game_vip;
		default: return _h3_results_game_slayer;
		}
	case game_engine_ctf:
		return assault_active() ? _h3_results_game_assault : _h3_results_game_ctf;
	case game_engine_oddball:
		return variant->game_engine_variant.oddball.oddball_ball_type == H3R_ODDBALL_JUGGERNAUT ? _h3_results_game_juggernaut :
			_h3_results_game_oddball;
	case game_engine_king:
		return territories_active() ? _h3_results_game_territories : _h3_results_game_king;
	default:
		return _h3_results_game_none;
	}
}

void h3_results_add(long player_index, long statistic, long amount)
{
	long row;

	if (!VALID_INDEX(statistic, NUMBER_OF_H3_RESULTS_STATISTICS) || !h3_level_direct_loaded() || !game_engine_can_score())
		return;
	row = h3r_row(player_index, TRUE);
	if (row != NONE)
		h3r.counts[row][statistic] += amount;
}

void h3_results_round_ended(void)
{
	if (!h3_level_direct_loaded() || h3r.game_ended)
		return;
	h3r_round_over();
	h3r.rounds_ended = TRUE;
}

void h3_results_game_ended(void)
{
	if (h3r.game_ended || h3_results_game_type() == _h3_results_game_none)
		return;
	h3r_round_over();
	h3r.game_ended = TRUE;
}

void h3_results_medal_slot_add(long player_index, long slot)
{
	long row;

	/* (h3_medals.c tells a kill of or by any carrier of a weapon that is a flag as the flag's: Oddball's ball and
	Assault's bomb are such weapons. Halo 3 counts the ball carrier's kill as Oddball's own medal, the bomb
	carrier's death as Assault's, and the rest as no medal) */
	switch (h3_results_game_type())
	{
	case _h3_results_game_oddball:
	case _h3_results_game_juggernaut:
		if (slot == H3R_SLOT_FLAG_PLAYER_KILL_CARRIER)
			return;
		if (slot == H3R_SLOT_FLAG_CARRIER_KILL_PLAYER)
			slot = H3R_SLOT_ODDBALL_CARRIER_KILL_PLAYER;
		break;
	case _h3_results_game_assault:
		if (slot == H3R_SLOT_FLAG_CARRIER_KILL_PLAYER)
			return;
		if (slot == H3R_SLOT_FLAG_PLAYER_KILL_CARRIER)
			slot = H3R_SLOT_ASSAULT_PLAYER_KILL_CARRIER;
		break;
	}
	if (!VALID_INDEX(slot, H3_RESULTS_MEDAL_SLOTS) || !h3r_medal_slots[slot][0])
		return;
	row = h3r_row(player_index, TRUE);
	if (row != NONE && h3r.medal_slots[row][slot] < 0xFFFF)
		h3r.medal_slots[row][slot]++;
}

#if defined(HALO_GAME_BROWSER)
void h3_results_player_killed(long killing_player_index, long dead_player_index, boolean friendly_fire)
{
	long type = h3_results_game_type();
	struct player_datum *killer, *dead;

	if (type == _h3_results_game_none || killing_player_index == NONE || dead_player_index == NONE ||
		killing_player_index == dead_player_index || friendly_fire || !game_engine_can_score())
	{
		return;
	}
	killer = player_try_and_get(killing_player_index);
	dead = player_try_and_get(dead_player_index);
	if (!killer || !dead)
		return;
	switch (type)
	{
	case _h3_results_game_ctf:
		if (h3r_unit_carries_flag(dead->unit_index))
			h3_results_add(killing_player_index, _h3_results_ctf_flag_carrier_kills, 1);
		break;
	/* (the ball in the unit's hands, as Halo 3 asks for the carried weapon: the oddball engine's owner can
	lag behind it) */
	case _h3_results_game_oddball:
		if (h3r_unit_carries_flag(dead->unit_index))
			h3_results_add(killing_player_index, _h3_results_oddball_ball_carrier_kills, 1);
		else if (h3r_unit_carries_flag(killer->unit_index))
			h3_results_add(killing_player_index, _h3_results_oddball_kills_as_carrier, 1);
		break;
	case _h3_results_game_king:
		if (game_engine_king_player_on_hill(dead_player_index))
			h3_results_add(killing_player_index, _h3_results_king_kills_on_hill, 1);
		if (game_engine_king_player_on_hill(killing_player_index))
			h3_results_add(killing_player_index, _h3_results_king_kills_from_hill, 1);
		break;
	case _h3_results_game_vip:
		if (h3r_is_vip(dead_player_index, dead))
			h3_results_add(killing_player_index, _h3_results_vip_takedowns, 1);
		if (h3r_is_vip(killing_player_index, killer))
			h3_results_add(killing_player_index, _h3_results_vip_kills_as_vip, 1);
		break;
	case _h3_results_game_territories:
	{
		long territory = h2_territories_player_in(dead_player_index);

		if (territory != NONE && h2_territories_side_holds(territory, killing_player_index))
			h3_results_add(killing_player_index, _h3_results_territories_ousts, 1);
		break;
	}
	case _h3_results_game_infection:
	{
		long zombies = h3_gametypes_infection_zombies();

		if (zombies == NONE)
			break;
		if (killer->team_index == zombies && dead->team_index != zombies)
			h3_results_add(killing_player_index, _h3_results_infection_infections, 1);
		else if (killer->team_index != zombies && dead->team_index == zombies)
			h3_results_add(killing_player_index, _h3_results_infection_zombie_kills, 1);
		break;
	}
	}
}

void h3_results_update(long elapsed)
{
	long type = h3_results_game_type();
	struct data_iterator iterator;
	struct player_datum *player;
	boolean contested = FALSE;

	if (type == _h3_results_game_none || !game_engine_can_score())
		return;
	/* (King: a hill with two sides on it is contested) */
	if (type == _h3_results_game_king)
	{
		long first = NONE;

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			long side = game_engine_has_teams() ? (long)player->team_index : iterator.datum_index;

			if (player->quit_out_of_game || !game_engine_king_player_on_hill(iterator.datum_index))
				continue;
			if (first == NONE)
				first = side;
			else if (side != first)
				contested = TRUE;
		}
	}
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long player_index = iterator.datum_index;
		long row = h3r_row(player_index, TRUE);
		boolean living;

		if (row == NONE || player->quit_out_of_game)
			continue;
		living = h3r_living_unit(player);
		/* (a new body: a spawn) */
		if (living && player->unit_index != h3r.last_unit[row])
		{
			h3r.last_unit[row] = player->unit_index;
			if (type == _h3_results_game_vip && h3r_is_vip(player_index, player))
				h3r.counts[row][_h3_results_vip_lives_as_vip]++;
		}
		if (!living || elapsed <= 0)
			continue;
		switch (type)
		{
		case _h3_results_game_king:
			if (!contested && game_engine_king_player_on_hill(player_index))
				h3r.counts[row][_h3_results_king_total_control_time] += elapsed;
			break;
		case _h3_results_game_vip:
			if (h3r_is_vip(player_index, player))
				h3r.counts[row][_h3_results_vip_time_as_vip] += elapsed;
			else if (VALID_INDEX(player->team_index, 2))
			{
				long vip_index = h3_gametypes_vip_of_team(player->team_index);
				struct player_datum *vip = vip_index != NONE ? player_try_and_get(vip_index) : NULL;
				real_point3d here, there;

				if (vip && h3r_living_unit(vip))
				{
					object_get_origin(player->unit_index, &here);
					object_get_origin(vip->unit_index, &there);
					if (distance_squared3d(&here, &there) <= H3R_VIP_GUARD_RADIUS * H3R_VIP_GUARD_RADIUS)
						h3r.counts[row][_h3_results_vip_guard_time] += elapsed;
				}
			}
			break;
		case _h3_results_game_juggernaut:
			if (player_has_ball(player_index))
				h3r.counts[row][_h3_results_juggernaut_total_control_time] += elapsed;
			break;
		case _h3_results_game_territories:
			if (h2_territories_player_in(player_index) != NONE)
				h3r.counts[row][_h3_results_territories_time_in_territory] += elapsed;
			break;
		case _h3_results_game_infection:
		{
			long zombies = h3_gametypes_infection_zombies();

			if (zombies != NONE && player->team_index != zombies)
				h3r.counts[row][_h3_results_infection_time_as_human] += elapsed;
			break;
		}
		}
	}
}
#else
void h3_results_player_killed(long killing_player_index, long dead_player_index, boolean friendly_fire)
{
	(void)killing_player_index;
	(void)dead_player_index;
	(void)friendly_fire;
}

void h3_results_update(long elapsed)
{
	(void)elapsed;
}
#endif

char const *h3_results_statistic_key(long statistic)
{
	return VALID_INDEX(statistic, NUMBER_OF_H3_RESULTS_STATISTICS) ? h3r_statistics[statistic].key : "";
}

long h3_results_statistic(long player_index, long statistic)
{
	long row = h3r_row(player_index, FALSE);
	long value;

	if (row == NONE || !VALID_INDEX(statistic, NUMBER_OF_H3_RESULTS_STATISTICS))
		return 0;
	value = h3r.counts[row][statistic];
	return h3r_statistics[statistic].time ? value / TICKS_PER_SECOND : value;
}

boolean h3_results_statistic_applies(long statistic, long game_type)
{
	if (!VALID_INDEX(statistic, NUMBER_OF_H3_RESULTS_STATISTICS) || game_type == _h3_results_game_none)
		return FALSE;
	return h3r_statistics[statistic].game_type == _h3_results_game_none || h3r_statistics[statistic].game_type == game_type;
}

boolean h3_results_rounds_ended(void)
{
	return h3r.rounds_ended;
}

char const *h3_results_medal_slot_key(long slot)
{
	return VALID_INDEX(slot, H3_RESULTS_MEDAL_SLOTS) ? h3r_medal_slots[slot] : "";
}

long h3_results_medal_slot(long player_index, long slot)
{
	long row = h3r_row(player_index, FALSE);

	return row != NONE && VALID_INDEX(slot, H3_RESULTS_MEDAL_SLOTS) ? (long)h3r.medal_slots[row][slot] : 0;
}

long h3_results_carrying(long player_index)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	if (!player || !h3r_living_unit(player))
		return _h3_results_carries_nothing;
	switch (h3_results_game_type())
	{
	case _h3_results_game_ctf:
		return h3r_unit_carries_flag(player->unit_index) ? _h3_results_carries_flag : _h3_results_carries_nothing;
	case _h3_results_game_assault:
		return h2_assault_carrying(player_index) ? _h3_results_carries_bomb : _h3_results_carries_nothing;
	case _h3_results_game_vip:
		return h3r_is_vip(player_index, player) ? _h3_results_carries_vip : _h3_results_carries_nothing;
	case _h3_results_game_juggernaut:
		return player_has_ball(player_index) ? _h3_results_carries_juggernaut : _h3_results_carries_nothing;
	default:
		return _h3_results_carries_nothing;
	}
}

/* the level's tags' reporting types, read from its map once a level: each
weapon's and projectile's, by the tag's last name */
static void h3r_types_read(void)
{
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	struct h3_cache *cache;
	char why[H3_CACHE_WHY_SIZE];
	long count, index;

	if (h3r_types.tried && h3r_types.scenario_index == global_scenario_index && h3r_types.generation == halo_map_generation)
		return;
	csmemset(&h3r_types, 0, sizeof(h3r_types));
	h3r_types.tried = TRUE;
	h3r_types.scenario_index = global_scenario_index;
	h3r_types.generation = halo_map_generation;
	/* (ODST's object tags lie 0x10 further on: not read) */
	if (!scenario || strncmp(scenario, "h3\\", 3) || !h3_level_direct_loaded() || h3_level_direct_odst())
		return;
	why[0] = 0;
	cache = h3_cache_open(h3_maps_directory_of(scenario + 3), scenario + 3, why, sizeof(why));
	if (!cache)
	{
		platform_log("h3 results: %s: %s: no damage reporting types", scenario + 3, why);
		return;
	}
	count = h3_cache_tag_count(cache);
	for (index = 0; index < count && h3r_types.count < H3R_TYPES; index++)
	{
		struct h3_cache_tag tag;
		unsigned long offset;
		unsigned char type;
		char const *name, *last;

		if (!h3_cache_tag_get(cache, index, &tag) || !tag.address)
			continue;
		if (tag.group_tag == 'weap')
			offset = H3R_WEAP_REPORTING_TYPE;
		else if (tag.group_tag == 'proj')
			offset = H3R_PROJ_REPORTING_TYPE;
		else
			continue;
		if (!h3_cache_read(cache, tag.address + offset, 1, &type) || type >= H3R_DAMAGE_REPORTING_TYPES)
			continue;
		/* (a weapon reports as Halo 3 names it: its first barrel's projectile's type, else the barrel's own - a
		barrel that hits with no projectile -, else the weapon's: its melee's) */
		if (tag.group_tag == 'weap')
		{
			long barrels, projectile;
			unsigned long block;
			struct h3_cache_tag shot;
			unsigned char barrel_type = 0, projectile_type = 0;

			if (h3_cache_block(cache, tag.address + H3R_WEAP_BARRELS, H3R_BARREL_SIZE, &barrels, &block) && barrels > 0)
			{
				projectile = h3_cache_reference(cache, block + H3R_BARREL_PROJECTILE);
				if (projectile != NONE && h3_cache_tag_get(cache, projectile, &shot) && shot.group_tag == 'proj' && shot.address &&
					h3_cache_read(cache, shot.address + H3R_PROJ_REPORTING_TYPE, 1, &projectile_type) &&
					projectile_type < H3R_DAMAGE_REPORTING_TYPES && projectile_type)
				{
					type = projectile_type;
				}
				else if (h3_cache_read(cache, block + H3R_BARREL_REPORTING_TYPE, 1, &barrel_type) && barrel_type &&
					barrel_type < H3R_DAMAGE_REPORTING_TYPES)
				{
					type = barrel_type;
				}
			}
		}
		name = h3_cache_tag_name(cache, index);
		last = strrchr(name, '\\');
		last = last ? last + 1 : name;
		snprintf(h3r_types.tags[h3r_types.count].name, sizeof(h3r_types.tags[0].name), "%s", last);
		h3r_types.tags[h3r_types.count].weapon = tag.group_tag == 'weap';
		h3r_types.tags[h3r_types.count].type = type;
		if (h3r_log())
			platform_log("h3 results: %s %s: damage reporting type %d", tag.group_tag == 'weap' ? "weapon" : "projectile", name, (int)type);
		h3r_types.count++;
	}
	h3_cache_close(cache);
}

/* the type of the level's tag named name (its weapon's first), NONE none */
static long h3r_type_named(char const *name)
{
	long k, found = NONE;

	for (k = 0; k < h3r_types.count; k++)
	{
		if (strcmp(h3r_types.tags[k].name, name))
			continue;
		found = h3r_types.tags[k].type;
		if (h3r_types.tags[k].weapon)
			break;
	}
	return found;
}

long h3_results_damage_type(char const *weapon_key)
{
	char const *last;
	char name[H3R_TYPE_NAME];
	char *at;
	long found;

	if (!weapon_key || !weapon_key[0])
		return NONE;
	h3r_types_read();
	/* (the key's last name: a Halo 3 weapon made here is "h3_" and its tag's
	name, its damage named after it up to a space; a stand-in grenade has the
	kit's name, "frag grenade" for the level's "frag_grenade") */
	last = strrchr(weapon_key, '\\');
	last = last ? last + 1 : weapon_key;
	if (!strncmp(last, "h3_", 3))
		last += 3;
	snprintf(name, sizeof(name), "%s", last);
	if ((found = h3r_type_named(name)) != NONE)
		return found;
	for (at = name; *at; at++)
	{
		if (*at == ' ')
			*at = '_';
	}
	return h3r_type_named(name);
}
