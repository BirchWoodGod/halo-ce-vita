/*
CE_REPLAY.C

Our biped's ticks run again from a Custom Edition 1.0.10 server's word on
where it is (ce_replay.h).

The retail client's record of an update keeps these of the unit as the
update began, and its replay puts them back; here each is our field of
that name (the PC's object header is 0x50 bytes longer than the Xbox's, and
its unit 0x58 longer from the seat's numbers on, so the biped's part is
0xa8 further on):

    PC offset          ours
    object +0x68       object.translational_velocity
    object +0x74       object.forward
    object +0xcc       object.animation (graph, state, interpolation)
    unit +0x298 (72 B) unit.animation (struct unit_animation)
    unit +0x34c        unit.seat_last_position
    unit +0x358        unit.seat_last_velocity
    unit +0x364        unit.seat_acceleration
    unit +0x370        unit.seat_desired_acceleration
    biped +0x4cc       biped.flags
    biped +0x4d0..4d2  biped.landing_recovery_counter, landing_recovery_time, state
    biped +0x4d8       biped.support_surface_index
    biped +0x501..504  biped.airborne_ticks, slipping_ticks, stop_ticks, jump_recovery_timer
    biped +0x508       biped.landing
    biped +0x50c       biped.crouch
    biped +0x514       biped.ground_plane

The position is not kept: the server's is used. Retail leaves a unit
entering or leaving a seat (its unit.animation.state) as it is. Each record
then gives the unit its action (unit_control, as players.c does each tick)
and runs its ticks: retail runs the unit's and the biped's updates with
its replay flag up, which skips everything but the movement. Here only the
biped's update runs (biped_replaying): the unit's own update moves the
aim and runs the weapons, which a replay doesn't need.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../include/halo_port_features.h"

#include "cseries.h"

#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE)

#include "ce_replay.h"
#include "ce_session.h"
#include "game/game.h"
#include "game/players.h"
#include "game/player_queues_new.h"
#include "units/bipeds.h"
#include "units/unit_control_data.h"
#include "../src/ce_correction.h"
#include "../src/ce_input.h"
#include "../src/port_config.h"

#include <math.h>

/* (elsewhere in the port) */
void platform_log(char const *format, ...);

enum
{
	/* debug.ce_replay_check: the ticks run, then run again */
	CHECK_TICKS = 15,
};

/* a biped on foot, alive and not entering or leaving a seat: the unit's
biped, or NULL */
static struct biped_datum *replayable(long unit_index)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get_and_verify_type(unit_index,
		_object_mask_biped);

	if (!biped || biped->object.parent_object_index != NONE ||
		TEST_FLAG(biped->object.damage_flags, _object_dead_bit) ||
		biped->unit.animation.state == _unit_state_entering_seat ||
		biped->unit.animation.state == _unit_state_exiting_seat)
	{
		return NULL;
	}
	return biped;
}

boolean ce_replay_snapshot(long unit_index, struct ce_replay_state *state)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get_and_verify_type(unit_index,
		_object_mask_biped);

	csmemset(state, 0, sizeof(*state));
	if (!biped)
		return FALSE;
	state->translational_velocity = biped->object.translational_velocity;
	state->forward = biped->object.forward;
	state->animation = biped->object.animation;
	state->unit_animation = biped->unit.animation;
	state->seat_last_position = biped->unit.seat_last_position;
	state->seat_last_velocity = biped->unit.seat_last_velocity;
	state->seat_acceleration = biped->unit.seat_acceleration;
	state->seat_desired_acceleration = biped->unit.seat_desired_acceleration;
	state->biped_flags = biped->biped.flags;
	state->landing_recovery_counter = biped->biped.landing_recovery_counter;
	state->landing_recovery_time = biped->biped.landing_recovery_time;
	state->biped_state = biped->biped.state;
	state->support_surface_index = biped->biped.support_surface_index;
	state->airborne_ticks = biped->biped.airborne_ticks;
	state->slipping_ticks = biped->biped.slipping_ticks;
	state->stop_ticks = biped->biped.stop_ticks;
	state->jump_recovery_timer = biped->biped.jump_recovery_timer;
	state->landing = biped->biped.landing;
	state->crouch = biped->biped.crouch;
	state->ground_plane = biped->biped.ground_plane;
	state->unit_index = unit_index;
	state->definition_index = biped->definition_index;
	state->parent_object_index = biped->object.parent_object_index;
	return TRUE;
}

static void restore(struct biped_datum *biped, struct ce_replay_state const *state)
{
	biped->object.translational_velocity = state->translational_velocity;
	biped->object.forward = state->forward;
	biped->object.animation = state->animation;
	biped->unit.animation = state->unit_animation;
	biped->unit.seat_last_position = state->seat_last_position;
	biped->unit.seat_last_velocity = state->seat_last_velocity;
	biped->unit.seat_acceleration = state->seat_acceleration;
	biped->unit.seat_desired_acceleration = state->seat_desired_acceleration;
	biped->biped.flags = state->biped_flags;
	biped->biped.landing_recovery_counter = state->landing_recovery_counter;
	biped->biped.landing_recovery_time = state->landing_recovery_time;
	biped->biped.state = state->biped_state;
	biped->biped.support_surface_index = state->support_surface_index;
	biped->biped.airborne_ticks = state->airborne_ticks;
	biped->biped.slipping_ticks = state->slipping_ticks;
	biped->biped.stop_ticks = state->stop_ticks;
	biped->biped.jump_recovery_timer = state->jump_recovery_timer;
	biped->biped.landing = state->landing;
	biped->biped.crouch = state->crouch;
	biped->biped.ground_plane = state->ground_plane;
}

void ce_replay_action_from(struct player_action const *action, struct ce_input_action *out)
{
	csmemset(out, 0, sizeof(*out));
	out->control_flags = (unsigned int)(action->control_flags & ~FLAG(UNIT_CONTROL_PORT_ACTION_ONLY_BIT));
	out->yaw = action->desired_facing.yaw;
	out->pitch = action->desired_facing.pitch;
	out->forward = action->throttle.i;
	out->left = action->throttle.j;
	out->primary_trigger = action->primary_trigger > 0.f;
	out->weapon = action->desired_weapon_index == NONE ? CE_INPUT_NONE : action->desired_weapon_index;
	out->grenade = action->desired_grenade_index == NONE ? CE_INPUT_NONE : action->desired_grenade_index;
	out->zoom = action->desired_zoom_level == NONE ? CE_INPUT_NONE : action->desired_zoom_level;
}

/* a record's action given to the unit, as players_update_before_game gives
a player's each tick */
static void control(long unit_index, struct ce_input_action const *action)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct unit_control_data control_data;
	real_euler_angles2d facing;

	csmemset(&control_data, 0, sizeof(control_data));
	facing.yaw = __builtin_isfinite(action->yaw) ? action->yaw : 0.f;
	facing.pitch = __builtin_isfinite(action->pitch) ? action->pitch : 0.f;
	if (unit->unit.player_index != NONE)
		player_aiming_vector_from_facing(unit->unit.player_index, &control_data.aiming_vector, &facing);
	else
		vector3d_from_euler_angles2d(&control_data.aiming_vector, &facing);
	control_data.control_flags = (word)action->control_flags;
	control_data.facing_vector = control_data.looking_vector = control_data.aiming_vector;
	control_data.throttle.i = __builtin_isfinite(action->forward) ? PIN(action->forward, -1.f, 1.f) : 0.f;
	control_data.throttle.j = __builtin_isfinite(action->left) ? PIN(action->left, -1.f, 1.f) : 0.f;
	control_data.throttle.k = 0.f;
	control_data.primary_trigger = action->primary_trigger ? 1.f : 0.f;
	control_data.animation_state = _unit_animation_state_in_combat;
	control_data.aiming_speed = 0;
	control_data.weapon_index = action->weapon >= 0 && action->weapon < MAXIMUM_WEAPONS_PER_UNIT ?
		(short)action->weapon : NONE;
	control_data.grenade_index = action->grenade >= 0 && action->grenade < NUMBER_OF_UNIT_GRENADE_TYPES ?
		(short)action->grenade : NONE;
	control_data.zoom_level = action->zoom >= 0 && action->zoom < 0x7fff ? (short)action->zoom : NONE;
	unit_control(unit_index, &control_data);
}

static void step(long unit_index)
{
	biped_replaying = TRUE;
	biped_update(unit_index);
	biped_replaying = FALSE;
}

int ce_replay_run(long unit_index, struct ce_correction const *correction, real_point3d const *position,
	int maximum_ticks, int *ticks)
{
	struct ce_correction_record const *first = ce_correction_replay(correction, 0);
	struct biped_datum *biped = replayable(unit_index);
	int count = ce_correction_replays(correction), index, total = 0;

	if (ticks)
		*ticks = 0;
	if (!first)
		return CE_REPLAY_NONE;
	if (!biped)
		return CE_REPLAY_NOT_ON_FOOT;
	/* (bytes of this build's own state, or none) */
	if (first->state_size != (int)sizeof(struct ce_replay_state))
		return CE_REPLAY_NO_STATE;
	for (index = 0; index < count; index++)
		total += ce_correction_replay(correction, index)->ticks;
	if (total > maximum_ticks)
		return CE_REPLAY_TOO_LONG;
	{
		struct ce_replay_state state;

		csmemcpy(&state, first->state, sizeof(state));
		/* (this biped's, on foot then too) */
		if (state.unit_index != unit_index || state.definition_index != biped->definition_index ||
			state.parent_object_index != NONE ||
			state.unit_animation.state == _unit_state_entering_seat ||
			state.unit_animation.state == _unit_state_exiting_seat)
		{
			return CE_REPLAY_NO_STATE;
		}
		restore(biped, &state);
	}
	object_translate(unit_index, position, NULL);
	for (index = 0; index < count; index++)
	{
		struct ce_correction_record const *record = ce_correction_replay(correction, index);
		int tick;

		control(unit_index, &record->action);
		for (tick = 0; tick < record->ticks; tick++)
			step(unit_index);
	}
	if (ticks)
		*ticks = total;
	return CE_REPLAY_RAN;
}

/* ---------- debug.ce_replay_check */

/* In a game hosted here (tools/test_ce_replay.py: the scripted bot's), our
player's biped is followed for CHECK_TICKS ticks from a snapshot, then put
back and run again through the records as a correction would, at its own
position: the replay's end should be the live run's. Each check's distance
goes to the log, then the live state is put back. A run where the biped was
hurt isn't checked (a hit's push isn't the biped's own movement). It runs
inside the tick and puts back only the state and position (not the up
vector, the spin, the unit's control): a test's only, never in a Custom
Edition session or a game with other players. */
static struct
{
	int enabled;
	long unit_index;
	int count;
	struct ce_correction correction;
	struct ce_replay_state start;
	real_point3d start_position;
	real start_body, start_shield;
	long checks, refused, hurt;
	real worst;
} check;

/* one player in the game (the check changes the game it checks: never
one with others in it) */
static boolean solo_game(void)
{
	struct data_iterator iterator;
	int players = 0;

	if (!player_data)
		return FALSE;
	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator))
		players++;
	return players == 1;
}

void ce_replay_check_tick(void)
{
	struct player_action const *actions;
	struct ce_input_action action;
	struct ce_replay_state live;
	real_point3d live_position, replayed;
	long player_index, unit_index;
	short action_count;
	int result, ticks;
	real distance;

	if (!check.enabled)
		check.enabled = config_boolean("debug.ce_replay_check") ? 1 : -1;
	if (check.enabled < 0 || !game_in_progress() || ce_session_active() || !solo_game())
		return;
	player_index = local_player_get_player_index(0);
	unit_index = player_index != NONE ? player_get(player_index)->unit_index : NONE;
	actions = update_server_update_actions(update_server_ticked_update_number(), &action_count);
	if (unit_index == NONE || !replayable(unit_index) || !actions ||
		DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) >= action_count)
	{
		check.count = 0;
		return;
	}
	/* (a new run: from the state after this tick) */
	if (!check.count || unit_index != check.unit_index)
	{
		check.unit_index = unit_index;
		ce_correction_reset(&check.correction);
		ce_replay_snapshot(unit_index, &check.start);
		check.start_position = object_get(unit_index)->object.position;
		check.start_body = object_get(unit_index)->object.body_vitality;
		check.start_shield = object_get(unit_index)->object.shield_vitality;
		check.count = 1;
		return;
	}
	/* (this tick ran with this action: one record a tick, the first with
	the state it began from) */
	ce_replay_action_from(&actions[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)], &action);
	ce_correction_sent(&check.correction, check.count - 1, 1, &action, check.count == 1 ? &check.start : NULL,
		check.count == 1 ? (int)sizeof(check.start) : 0);
	if (check.count++ < CHECK_TICKS)
		return;
	check.count = 0;
	/* (hurt on the way: a hit's push came from outside the biped, which a
	replay can't run; the server's word would have it) */
	if (object_get(unit_index)->object.body_vitality != check.start_body ||
		object_get(unit_index)->object.shield_vitality != check.start_shield)
	{
		check.hurt++;
		platform_log("ce replay check: hurt on the way, not checked (%ld)", check.hurt);
		return;
	}
	/* (the live run's end, then the same ticks again) */
	ce_replay_snapshot(unit_index, &live);
	live_position = object_get(unit_index)->object.position;
	{
		struct ce_delta word;
		int taken;

		/* (a correction naming the first record, at the start position, as
		a local player update would) */
		csmemset(&word, 0, sizeof(word));
		word.type = 35;
		word.fields = 3;
		word.field[0].type = CE_FIELD_INTEGER_SMALL;
		word.field[0].form = CE_FORM_WHOLE;
		word.field[0].count = 1;
		word.field[0].first = 0;
		word.word[0] = 1;
		word.field[1].type = CE_FIELD_UPDATE_ID;
		word.field[1].form = CE_FORM_WHOLE;
		word.field[1].count = 1;
		word.field[1].first = 1;
		word.word[1] = 0;
		word.field[2].form = CE_FORM_NOT_SENT;
		word.words = 2;
		if (ce_correction_update(&check.correction, &word, &taken) != CE_CORRECTION_REPLAY)
		{
			check.refused++;
			platform_log("ce replay check: the correction was not taken");
			return;
		}
	}
	result = ce_replay_run(unit_index, &check.correction, &check.start_position, CE_CORRECTION_RECORDS, &ticks);
	replayed = object_get(unit_index)->object.position;
	/* (the live run back) */
	{
		struct biped_datum *biped = biped_get(unit_index);

		restore(biped, &live);
		object_translate(unit_index, &live_position, NULL);
	}
	if (result != CE_REPLAY_RAN)
	{
		check.refused++;
		platform_log("ce replay check: refused (%d)", result);
		return;
	}
	distance = distance3d(&replayed, &live_position);
	check.checks++;
	if (distance > check.worst)
		check.worst = distance;
	platform_log("ce replay check: %d ticks, moved %.4f, the replay %.6f off (checks %ld, worst %.6f)", ticks,
		distance3d(&check.start_position, &live_position), distance, check.checks, check.worst);
}

#else

void ce_replay_check_tick(void)
{
}

#endif
