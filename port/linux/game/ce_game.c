/*
CE_GAME.C

A Custom Edition 1.0.10 server's word on the game itself, in our game
(ce_game.h): the game type's scores and state, the players' statistics,
the game's end, units killed, who killed whom (a HUD message names the
killer), what players' actions did, and reloads.

The numbers are read in range first (port/linux/src/ce_game_state.c). Our
game runs as a network client's (ce_session.c), whose game engine counts
no score of its own: the server's are put in place. A roster slot is our
player's absolute index (the session makes each player at its slot), a
team the server's team.

The game's end goes through the game engine's own reading of a host's
state (game_engine_read_network_state): our state as it is, with the
server's word that the game is over, so the end shows as a network
client's does, the carnage report after it.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../include/halo_port_features.h"

#include "cseries.h"
#include "ce_game.h"

#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE)

#include "ce_objects.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "items/weapons.h"
#include "../src/ce_game_state.h"

#include <stdio.h>

/* (elsewhere in the port) */
void platform_log(char const *format, ...);
void game_engine_slayer_set_scores(long const *team_scores, long const *individual_scores, long count);
void game_engine_ctf_set_state(long const scores[2], long flag_swap_timer);
void game_engine_oddball_set_state(long const *team_scores, long const *individual_scores, long count,
	long const ball_owners[MAXIMUM_ODDBALLS]);
void game_engine_king_set_scores(long const *scores, long count);
void game_engine_king_set_hill(long hill_id, boolean sound);
void game_engine_race_set_state(long const *team_laps, long const *first_flags, long const *lap_flags, long count,
	unsigned long lap_completed_value, long rally_flag);
long game_engine_write_network_state(byte *buffer, long size);
void game_engine_read_network_state(byte const *buffer, long size);
long game_engine_postgame_mode(void);
void network_objects_foreign_set_weapon(long unit_index, short weapon_slot, long weapon_index);
void network_objects_set_seat(long unit_index, long vehicle_index, short seat_index);
/* network_distributed.c's: how a player died, for the death the game
shows (its killer by absolute index, 0xff: none) */
void distributed_set_death(short dead_player_index, byte killing_player_index, boolean friendly_fire,
	boolean killed_by_vehicle, boolean killed_by_biped);

enum
{
	SLOTS = CE_GAME_STATE_SLOTS,
	/* the game's state as a host sends it, at most (game_engine.h) */
	STATE_SIZE = GAME_ENGINE_MAXIMUM_NETWORK_STATE_SIZE + 4,
	/* (network_distributed.h's NO_PLAYER) */
	NO_KILLER = 0xff,
	/* a HUD message's word on a death holds for a kill this soon after */
	DEATH_TOLD_TICKS = 2 * TICKS_PER_SECOND,
	PLAYERS = CE_GAME_STATE_PLAYERS,
};

static struct
{
	/* counts, for the log */
	long states, statistics, kills, results, reloads, refused, deaths_told;
	int mode;
	/* King of the Hill: the hill had (first: none yet) */
	boolean have_hill;
	int hill;
	/* by our player's absolute index: when a HUD message told its death
	(NONE: not since its last) */
	long death_told_time[PLAYERS];
} ce_game;

static void refuse(const struct ce_delta *delta, char const *why)
{
	ce_game.refused++;
	if (ce_game.refused <= 16)
		platform_log("ce game: delta %d refused: %s", delta->type, why);
}

/* the game type the game plays (NONE: none) */
static long engine_type(void)
{
	return game_engine ? game_engine->type : NONE;
}

/* ---------- the game type's state */

static void game_type_state(const struct ce_delta *delta)
{
	struct ce_game_type_state read;
	long team[SLOTS], individual[SLOTS];
	int index;

	if (!ce_game_type_state_read(delta, &read))
		return;
	/* (only the game type the game plays: another's state is a server's
	mistake, or its game changing) */
	switch (read.type)
	{
	case CE_GAME_STATE_SLAYER:
		if (engine_type() != game_engine_slayer)
			break;
		for (index = 0; index < SLOTS; index++)
		{
			team[index] = read.team[index];
			individual[index] = read.individual[index];
		}
		game_engine_slayer_set_scores(read.have_team ? team : NULL, read.have_individual ? individual : NULL, SLOTS);
		ce_game.states++;
		return;
	case CE_GAME_STATE_CTF:
	{
		long scores[2];

		if (engine_type() != game_engine_ctf)
			break;
		scores[0] = read.ctf_scores[0];
		scores[1] = read.ctf_scores[1];
		game_engine_ctf_set_state(read.have_ctf_scores ? scores : NULL, read.have_swap_timer ? read.swap_timer : NONE);
		ce_game.states++;
		return;
	}
	case CE_GAME_STATE_ODDBALL:
	{
		long owners[MAXIMUM_ODDBALLS];

		if (engine_type() != game_engine_oddball)
			break;
		/* (seconds as ticks; a slot's ball, the ball's carrier) */
		for (index = 0; index < SLOTS; index++)
		{
			team[index] = (long)read.team[index] * TICKS_PER_SECOND;
			individual[index] = (long)read.individual[index] * TICKS_PER_SECOND;
		}
		for (index = 0; index < MAXIMUM_ODDBALLS; index++)
			owners[index] = NONE;
		for (index = 0; read.have_ball_owners && index < SLOTS; index++)
		{
			int ball = read.ball_owner[index] - 1;

			if (ball >= 0 && ball < MAXIMUM_ODDBALLS)
				owners[ball] = ce_objects_slot_player(index);
		}
		game_engine_oddball_set_state(read.have_team ? team : NULL, read.have_individual ? individual : NULL, SLOTS,
			read.have_ball_owners ? owners : NULL);
		ce_game.states++;
		return;
	}
	case CE_GAME_STATE_KING:
		if (engine_type() != game_engine_king || !read.have_team)
			break;
		for (index = 0; index < SLOTS; index++)
			team[index] = (long)read.team[index] * TICKS_PER_SECOND;
		game_engine_king_set_scores(team, SLOTS);
		/* (the hill the server has; the first is no move) */
		if (read.hill >= 0)
		{
			if (!ce_game.have_hill || read.hill != ce_game.hill)
				platform_log("ce game: the hill is %d", read.hill);
			game_engine_king_set_hill(read.hill, ce_game.have_hill);
			ce_game.have_hill = TRUE;
			ce_game.hill = read.hill;
		}
		ce_game.states++;
		return;
	case CE_GAME_STATE_RACE:
	{
		long first[SLOTS], laps[SLOTS];

		if (engine_type() != game_engine_race)
			break;
		for (index = 0; index < SLOTS; index++)
		{
			team[index] = read.team[index];
			first[index] = read.first_flag[index];
			laps[index] = (long)read.lap_flags[index];
		}
		game_engine_race_set_state(read.have_team ? team : NULL, read.have_race ? first : NULL,
			read.have_race ? laps : NULL, SLOTS, read.lap_completed, read.rally_flag);
		ce_game.states++;
		return;
	}
	}
	refuse(delta, "another game type's state");
}

/* ---------- players */

/* a count (0 to 65535 on the wire) as the game's 16 bits hold it: never
negative */
static short count_short(int count)
{
	return (short)(count < 0 ? 0 : count > 32767 ? 32767 : count);
}

static void statistics(const struct ce_delta *delta)
{
	struct ce_player_statistics_read read;
	struct player_datum *player;
	long player_index;
	int index;

	if (!ce_player_statistics_read(delta, &read) || (player_index = ce_objects_player(read.number)) == NONE)
	{
		refuse(delta, "statistics of no player here");
		return;
	}
	player = player_get(player_index);
	for (index = 0; index < 4; index++)
	{
		player->statistics.kills[index] = count_short(read.kills[index]);
		player->statistics.assists[index] = count_short(read.assists[index]);
	}
	player->statistics.friendly_fire_kills = count_short(read.betrayals);
	player->statistics.deaths = count_short(read.deaths);
	player->statistics.suicides = count_short(read.suicides);
	{
		/* (the game type's own three, as the server's writer reads them:
		the first shorts of the union) */
		short *specific = (short *)&player->statistics.multiplayer_statistics;

		for (index = 0; index < 3; index++)
			specific[index] = count_short(read.game_specific[index]);
		/* (the ball's and the hill's time: seconds on the wire) */
		if (engine_type() == game_engine_oddball || engine_type() == game_engine_king)
			specific[0] = (short)MIN((long)read.game_specific[0] * TICKS_PER_SECOND, 32767L);
	}
	player->multiplayer_special = read.special >= 0 ? ce_objects_player(read.special) : NONE;
	if (read.have_speed)
		player->speed_multiplier = read.speed;
	ce_game.statistics++;
}

static void unit_killed(const struct ce_delta *delta)
{
	struct ce_unit_kill read;
	struct unit_datum *unit;
	long unit_index;

	if (!ce_unit_kill_read(delta, &read) || (unit_index = ce_objects_object(read.unit)) == NONE ||
		!(unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit)))
	{
		refuse(delta, "a kill of no unit here");
		return;
	}
	/* (its player's wait to spawn again, as the server counts it) */
	if (unit->unit.player_index != NONE && player_try_and_get(unit->unit.player_index) && read.respawn_ticks >= 0)
		player_get(unit->unit.player_index)->respawn_timer = read.respawn_ticks;
	/* (a player's death the server's HUD message didn't name a killer
	for: a death of no player's, not one of its own) */
	if (unit->unit.player_index != NONE && player_try_and_get(unit->unit.player_index) &&
		!TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);

		if (absolute < PLAYERS)
		{
			long told = ce_game.death_told_time[absolute];

			if (told == NONE || game_time_get() - told > DEATH_TOLD_TICKS)
				distributed_set_death((short)absolute, NO_KILLER, FALSE, FALSE, FALSE);
			ce_game.death_told_time[absolute] = NONE;
		}
	}
	if (!TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		/* (the statistics are the server's: a player's unit dies with none
		counted here) */
		if (unit->unit.player_index != NONE)
			unit_kill_no_statistics(unit_index);
		else
			unit_kill(unit_index);
	}
	ce_game.kills++;
}

/* a message on a player's HUD: who killed whom, for the death our game
shows (its own message: game_engine_player_killed); the message itself
is our game's to show */
static void hud_message(const struct ce_delta *delta)
{
	struct ce_hud_message read;
	struct ce_hud_death death;
	long shown_to, other, dead, killer;

	if (!ce_hud_message_read(delta, &read))
	{
		refuse(delta, "a HUD message of no player");
		return;
	}
	if (!ce_hud_death_of(&read, &death))
		return;
	if ((shown_to = ce_objects_player(read.number)) == NONE)
	{
		refuse(delta, "a HUD message to no player here");
		return;
	}
	other = death.handle ? ce_objects_player_handle(death.handle) : NONE;
	switch (death.kind)
	{
	case CE_HUD_DEATH_SELF:
		dead = killer = shown_to;
		break;
	case CE_HUD_DEATH_KILLED_BY:
		dead = shown_to;
		killer = other;
		break;
	case CE_HUD_DEATH_KILLED:
		dead = other;
		killer = shown_to;
		break;
	default:
		dead = shown_to;
		killer = NONE;
		break;
	}
	if (dead == NONE || DATUM_INDEX_TO_ABSOLUTE_INDEX(dead) >= PLAYERS)
	{
		refuse(delta, "a death of no player here");
		return;
	}
	/* (a killer the roster doesn't have here: no player's kill) */
	distributed_set_death((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(dead),
		killer != NONE && DATUM_INDEX_TO_ABSOLUTE_INDEX(killer) < PLAYERS ?
			(byte)DATUM_INDEX_TO_ABSOLUTE_INDEX(killer) : (byte)NO_KILLER,
		death.friendly_fire ? TRUE : FALSE, death.by_vehicle ? TRUE : FALSE, FALSE);
	ce_game.death_told_time[DATUM_INDEX_TO_ABSOLUTE_INDEX(dead)] = game_time_get();
	ce_game.deaths_told++;
	if (ce_game.deaths_told <= 8)
	{
		platform_log("ce game: message %d: player %ld died, killer %ld", read.message,
			(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(dead), killer != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(killer) : -1L);
	}
}

/* the slot of a unit's weapons holding weapon_index (NONE: none) */
static short weapon_slot(long unit_index, long weapon_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	short slot;

	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		if (unit->unit.weapon_object_indices[slot] == weapon_index)
			return slot;
	}
	return NONE;
}

static void action_result(const struct ce_delta *delta)
{
	struct ce_player_action_result read;
	struct player_datum *player;
	long player_index, unit_index, object_index;
	short slot;

	if (!ce_action_result_read(delta, &read) || (player_index = ce_objects_player(read.number)) == NONE)
	{
		refuse(delta, "an action of no player here");
		return;
	}
	player = player_get(player_index);
	unit_index = player->unit_index;
	if (unit_index == NONE || !object_try_and_get_and_verify_type(unit_index, _object_mask_unit))
		return;
	object_index = read.object ? ce_objects_object(read.object) : NONE;
	switch (read.result)
	{
	case _player_action_result_pickup_weapon:
	case _player_action_result_add_weapon_to_inventory:
	case _player_action_result_swap_for_weapon:
		if (object_index == NONE || !object_try_and_get_and_verify_type(object_index, _object_mask_weapon))
			break;
		/* (a swap: the dropped weapon's slot; else the first free one) */
		slot = read.dropped ? weapon_slot(unit_index, ce_objects_object(read.dropped)) : NONE;
		if (slot == NONE)
			slot = weapon_slot(unit_index, NONE);
		if (slot == NONE)
			break;
		network_objects_foreign_set_weapon(unit_index, slot, object_index);
		if (unit_get(unit_index)->unit.weapon_object_indices[slot] == object_index)
			unit_get(unit_index)->unit.desired_weapon_index = slot;
		break;
	case _player_action_result_enter_vehicle:
		if (object_index != NONE && read.seat >= 0)
			network_objects_set_seat(unit_index, object_index, (short)read.seat);
		break;
	case _player_action_result_exit_vehicle:
	case _player_action_result_evict_from_vehicle:
		if (object_get(unit_index)->object.parent_object_index != NONE)
			network_objects_set_seat(unit_index, NONE, NONE);
		break;
	default:
		/* (a powerup or grenades taken: the server deletes the item and
		says what the unit has; a reload: its own deltas) */
		break;
	}
	ce_game.results++;
}

static void reload(const struct ce_delta *delta)
{
	struct ce_reload read;
	long weapon_index;

	if (!ce_reload_read(delta, &read) || (weapon_index = ce_objects_object(read.weapon)) == NONE ||
		!object_try_and_get_and_verify_type(weapon_index, _object_mask_weapon))
	{
		refuse(delta, "a reload of no weapon here");
		return;
	}
	/* (the rounds as the server has them: mid-reload a pickup's are more
	in reserve) */
	if (read.type == CE_GAME_STATE_RELOAD_PICKUP)
	{
		struct weapon_datum *weapon = weapon_get(weapon_index);

		ce_objects_weapon_rounds(weapon_index, read.magazine,
			weapon->weapon.magazines[read.magazine].rounds_total + read.total, FALSE, 0);
	}
	else
		ce_objects_weapon_rounds(weapon_index, read.magazine, read.total, read.have_loaded, read.loaded);
	ce_game.reloads++;
}

/* the game's mode (mode: 0 to 3, or -1): past 0, the game is over (as a
host's state says it, game_engine_read_network_state) */
static void game_mode(long mode)
{
	static byte state[STATE_SIZE];
	long size;

	if (mode < 0)
	{
		ce_game.refused++;
		return;
	}
	ce_game.mode = (int)mode;
	if (!game_engine || mode == 0 || game_engine_postgame_mode() != 0)
		return;
	size = game_engine_write_network_state(state, sizeof(state));
	if (size < (long)sizeof(long))
		return;
	csmemcpy(state, &mode, sizeof(mode));
	game_engine_read_network_state(state, size);
	platform_log("ce game: the server ended the game");
}

/* ---------- public code */

void ce_game_begin(void)
{
	int index;

	csmemset(&ce_game, 0, sizeof(ce_game));
	for (index = 0; index < PLAYERS; index++)
		ce_game.death_told_time[index] = NONE;
}

boolean ce_game_delta(const struct ce_delta *delta)
{
	switch (delta->type)
	{
	case CE_GAME_STATE_SLAYER:
	case CE_GAME_STATE_CTF:
	case CE_GAME_STATE_ODDBALL:
	case CE_GAME_STATE_KING:
	case CE_GAME_STATE_RACE:
		game_type_state(delta);
		return TRUE;
	case CE_GAME_STATE_STATISTICS:
		statistics(delta);
		return TRUE;
	case CE_GAME_STATE_MODE:
		game_mode(ce_game_mode_read(delta));
		return TRUE;
	case CE_GAME_STATE_UNIT_KILL:
		unit_killed(delta);
		return TRUE;
	case CE_GAME_STATE_HUD_MESSAGE:
		hud_message(delta);
		return TRUE;
	case CE_GAME_STATE_ACTION_RESULT:
		action_result(delta);
		return TRUE;
	case CE_GAME_STATE_RELOAD_START:
	case CE_GAME_STATE_RELOAD_PICKUP:
	case CE_GAME_STATE_RELOAD_FINISH:
	case CE_GAME_STATE_RELOAD_CANCEL:
		reload(delta);
		return TRUE;
	}
	return FALSE;
}

void ce_game_mode(unsigned int mode)
{
	game_mode(ce_game_mode_value(mode));
}

void ce_game_summary(char *out, int size)
{
	snprintf(out, (size_t)size, "game: %ld states, %ld statistics, %ld kills, %ld action results, %ld reloads, "
		"%ld deaths told, %ld refused, mode %d", ce_game.states, ce_game.statistics, ce_game.kills, ce_game.results,
		ce_game.reloads, ce_game.deaths_told, ce_game.refused, ce_game.mode);
}

#else

void ce_game_begin(void)
{
}

boolean ce_game_delta(const struct ce_delta *delta)
{
	(void)delta;
	return FALSE;
}

void ce_game_mode(unsigned int mode)
{
	(void)mode;
}

void ce_game_summary(char *out, int size)
{
	if (size > 0)
		out[0] = 0;
}

#endif
