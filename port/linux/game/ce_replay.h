/*
CE_REPLAY.H

Our biped's ticks run again from a Custom Edition 1.0.10 server's word on
where it is (ce_replay.c), the way the retail 1.0.10 client does it: the
records of our updates (port/linux/src/ce_correction.c) each keep the
biped's movement state as the update began (struct ce_replay_state); a
correction puts that state back, puts the biped where the server says, and
runs each update's ticks again with its action. Only the biped's own
movement runs (biped_replaying): no footsteps, falling damage, bumps or
melee, which the first run already did.

The state's fields are the ones the retail client keeps, each by its
name in our layout (the PC's offsets differ: see the table in ce_replay.c).
It stays in this process and this build, so the bytes are its own.

Only in desktop builds with the game browser and Custom Edition maps
(HALO_GAME_BROWSER, HALO_CUSTOM_EDITION; not the consoles), as the
session's.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_REPLAY_H
#define CE_REPLAY_H

#include "cseries.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "units/units.h"

struct ce_correction;
struct ce_input_action;
struct player_action;

/* a biped's movement state as an update began */
struct ce_replay_state
{
	/* the object's */
	real_vector3d translational_velocity;
	real_vector3d forward;
	struct object_animation_state animation;
	/* the unit's */
	struct unit_animation unit_animation;
	real_point3d seat_last_position;
	real_vector3d seat_last_velocity;
	real_vector3d seat_acceleration;
	real_vector3d seat_desired_acceleration;
	/* the biped's */
	unsigned long biped_flags;
	char landing_recovery_counter;
	char landing_recovery_time;
	char biped_state;
	long support_surface_index;
	char airborne_ticks;
	char slipping_ticks;
	char stop_ticks;
	char jump_recovery_timer;
	short landing;
	real crouch;
	real_plane3d ground_plane;
	/* ours, not retail's: whose state it is (the unit, its definition) and
	whether it sat in something, so a state is never put on another biped
	(a respawn's) or a seated one on a biped on foot */
	long unit_index;
	long definition_index;
	long parent_object_index;
};

enum
{
	/* what ce_replay_run did */
	/* ran the records again: the biped is where they take it */
	CE_REPLAY_RAN = 0,
	/* not on foot, or entering or leaving a seat (retail leaves those) */
	CE_REPLAY_NOT_ON_FOOT,
	/* the first record has no state of this build's size, or one of
	another unit (or definition), or one taken in a seat or entering or
	leaving one */
	CE_REPLAY_NO_STATE,
	/* more ticks than the cap: nothing changed */
	CE_REPLAY_TOO_LONG,
	/* nothing to run */
	CE_REPLAY_NONE,
};

/* the biped's state now: TRUE, or FALSE for a unit that isn't a biped */
boolean ce_replay_snapshot(long unit_index, struct ce_replay_state *state);
/* our player's action as the client update's (players.h's player_action) */
void ce_replay_action_from(struct player_action const *action, struct ce_input_action *out);
/* a correction taken (ce_correction_update said CE_CORRECTION_REPLAY): the
unit's state put back from the first record, at position, then every
record's ticks run again with its action, at most maximum_ticks in all.
ticks: how many ran. One of the CE_REPLAY_ values */
int ce_replay_run(long unit_index, struct ce_correction const *correction, real_point3d const *position,
	int maximum_ticks, int *ticks);

/* debug.ce_replay_check: each game tick of a solo game played here (never
in a Custom Edition session, nor a game with other players). It runs a
replay inside the tick and puts back only the state and the position, so
it changes the game it checks: a test's only */
void ce_replay_check_tick(void);

#endif
