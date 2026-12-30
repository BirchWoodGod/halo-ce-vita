/*
UNIT_CHANGE_RULES.H

Halo 1 on Delta: unit states as changes (chupathingyce #4228), as rules
alone, so tools/tests/unit_change_rules_test.c tests them. Today a host
sends every player's unit every tick (_distributed_message_unit_states).
Between our copies that agreed to Delta's unit_changes capability, the
host sends a unit only when a client's guess of it (the last state sent,
carried on by its velocity) has drifted past a limit, or when its refresh
is due; the receiver then picks how to take the correction. Legacy
machines get every tick as today, and nothing in the simulation changes:
only what is sent, and how a client draws another player's unit.

The limits are Halo 2's (Kirk's Halo 2 decomp,
src/simulation_object_correction_choice.cpp,
simulation_object_choose_correction): a small error of 0.2 world units
(0.8 for a biped moving freely, 1.5 for one with the wider flag), a large
one of 2 (5 for a vehicle), or 3 (8) for a locally controlled unit.

- unit_change_send: whether the host sends the unit this tick;
- unit_change_correction: how the receiver takes it: UNIT_CHANGE_IGNORE,
  UNIT_CHANGE_SNAP (at once) or UNIT_CHANGE_STEER (blend over a few
  ticks), as simulation_object_choose_correction picks (its modes:
  0 another machine's unit, 1 this machine's own, 2 the motion its own
  player sent).

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef UNIT_CHANGE_RULES_H
#define UNIT_CHANGE_RULES_H

enum
{
	/* a unit is sent at least this often (ticks: half a second at 30) */
	UNIT_CHANGE_REFRESH_TICKS = 15,
};

/* the receiver's choice (simulation_object_choose_correction's 0, 1, 2) */
enum
{
	UNIT_CHANGE_IGNORE = 0,
	UNIT_CHANGE_SNAP = 1,
	UNIT_CHANGE_STEER = 2,
};

/* simulation_object_choose_correction's modes */
enum
{
	UNIT_CHANGE_MODE_REMOTE = 0,
	UNIT_CHANGE_MODE_LOCAL = 1,
	UNIT_CHANGE_MODE_OWN_MOTION = 2,
};

#define UNIT_CHANGE_NEAR 0.2f
#define UNIT_CHANGE_NEAR_MOVING 0.8f
#define UNIT_CHANGE_NEAR_MOVING_WIDE 1.5f
#define UNIT_CHANGE_FAR 2.0f
#define UNIT_CHANGE_FAR_VEHICLE 5.0f
#define UNIT_CHANGE_FAR_LOCAL 3.0f
#define UNIT_CHANGE_FAR_LOCAL_VEHICLE 8.0f
/* (radians: a turn a client would see, about 3 degrees) */
#define UNIT_CHANGE_FACING 0.05f

struct unit_change_state
{
	float position[3];
	float velocity[3];
	float facing;
};

static float unit_change_near(int moving_freely, int wide)
{
	if (!moving_freely)
		return UNIT_CHANGE_NEAR;
	return wide ? UNIT_CHANGE_NEAR_MOVING_WIDE : UNIT_CHANGE_NEAR_MOVING;
}

static float unit_change_far(int mode, int vehicle)
{
	if (mode == UNIT_CHANGE_MODE_LOCAL)
		return vehicle ? UNIT_CHANGE_FAR_LOCAL_VEHICLE : UNIT_CHANGE_FAR_LOCAL;
	return vehicle ? UNIT_CHANGE_FAR_VEHICLE : UNIT_CHANGE_FAR;
}

static float unit_change_distance_squared(float const a[3], float const b[3])
{
	float i = a[0] - b[0], j = a[1] - b[1], k = a[2] - b[2];

	return i * i + j * j + k * k;
}

/* the host: whether to send the unit now. sent: the state last sent,
ticks ago; now: the unit's state now; forced: something a guess can't
carry changed (its weapon, a seat, its death) */
static int unit_change_send(struct unit_change_state const *sent, unsigned int ticks, float seconds_per_tick,
	struct unit_change_state const *now, int moving_freely, int wide, int forced)
{
	float guess[3], turn, near;
	int index;

	if (forced || !sent || ticks >= UNIT_CHANGE_REFRESH_TICKS)
		return 1;
	for (index = 0; index < 3; index++)
		guess[index] = sent->position[index] + sent->velocity[index] * seconds_per_tick * (float)ticks;
	/* (a guess off by half the small limit is sent before the receiver
	would correct it) */
	near = unit_change_near(moving_freely, wide) * 0.5f;
	if (unit_change_distance_squared(guess, now->position) > near * near)
		return 1;
	turn = now->facing - sent->facing;
	if (turn < 0.0f)
		turn = -turn;
	return turn > UNIT_CHANGE_FACING;
}

/* the receiver: how to take a state that says the unit is at position
while it draws it at current (simulation_object_choose_correction; its
contact test, steering a biped that would snap into a wall, is the
caller's). steers: a biped, vehicle or crate (the others snap) */
static int unit_change_correction(float const current[3], float const position[3], int mode, int vehicle,
	int moving_freely, int wide, int attached, int steers)
{
	float distance = unit_change_distance_squared(current, position);
	float near = unit_change_near(moving_freely, wide), far = unit_change_far(mode, vehicle);
	int is_far = distance > far * far, is_near = distance > near * near;

	if (attached)
		return UNIT_CHANGE_IGNORE;
	if (mode == UNIT_CHANGE_MODE_LOCAL)
		return is_far ? UNIT_CHANGE_SNAP : UNIT_CHANGE_IGNORE;
	/* (the motion its own player sent: a large error ignored, else as
	another machine's) */
	if (mode == UNIT_CHANGE_MODE_OWN_MOTION && is_far)
		return UNIT_CHANGE_IGNORE;
	if (is_near)
		return UNIT_CHANGE_SNAP;
	return steers ? UNIT_CHANGE_STEER : UNIT_CHANGE_SNAP;
}

#endif
