/*
CE_CORRECTION.H

Our player's position as a Custom Edition 1.0.10 server has it, the way
the retail 1.0.10 client takes it (ce_correction.c). The server sends,
unreliably, a local player update (delta 35: a 5-bit sequence number,
the update of ours it is at, and where our biped is), or in a vehicle a
local player vehicle update (36: the vehicle and its whole motion).

The retail client keeps a record of each update it sent (its ticks and
the player's action). When the server's word comes, it:
  - drops the word if its sequence number is not 1 to 15 ahead of the
    last one taken (sent unreliably: a late one);
  - drops it if it has no record of the update named (nothing to start
    from), and otherwise forgets the records before that update;
  - puts the player back as it was when that update began (the record
    holds the unit's whole movement state then: velocities, its control
    and animation state, and its vehicle's), then where the server says,
    and runs that update and every later one again at once, tick by
    tick, from their records.
There is no threshold and no smoothing: the replayed result stands at
once. Two rules here are ours, not retail's: after
CE_CORRECTION_LATE_RETAKE words in a row dropped as late, the next one is
taken anyway (retail waits for the 5-bit numbers to come round after a
long loss); and a word naming the update the last replay started from,
with no update sent since, is dropped (nothing new to run: a server can't
make us replay over and over). This module keeps the records (the game's
state as opaque bytes) and says what to replay; the game does the
running. A correction moves only the player (and its vehicle):
never the facing, and never what our client sends (the server moves the
player from our wishes alone), so it can't look like a warp or an
aimbot's turn to a server's checks (SAPP's antiwarp, aimbot_ban).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_CORRECTION_H
#define CE_CORRECTION_H

#include "ce_deltas.h"
#include "ce_input.h"

enum
{
	/* updates kept: the update number's range (6 bits) */
	CE_CORRECTION_RECORDS = 64,
	/* late words in a row before the next is taken anyway (ours) */
	CE_CORRECTION_LATE_RETAKE = 8,
	/* the game's state kept with a record, at most (bytes) */
	CE_CORRECTION_STATE_SIZE = 1024,
	/* the ticks one update covers, at most (5 bits) */
	CE_CORRECTION_TICKS = 31,

	/* what a server's update did */
	/* not used: late, not a local player update, an update of ours not on
	record, or a position that is not a number or out of the world */
	CE_CORRECTION_IGNORED = 0,
	/* put the player at the server's position and run the records again
	(ce_correction_replay) */
	CE_CORRECTION_REPLAY,
};

/* a position further out on any axis is not used */
#define CE_CORRECTION_WORLD 5000.0f

/* an update of ours, as sent */
struct ce_correction_record
{
	int update_id;
	int ticks;
	struct ce_input_action action;
	/* the game's state of our unit (and vehicle) as the update began */
	int state_size;
	unsigned char state[CE_CORRECTION_STATE_SIZE];
};

/* a vehicle's motion, as the game's numbers */
struct ce_correction_motion
{
	int vehicle;
	float position[3];
	float velocity[3];
	float angular_velocity[3];
	float forward[3];
	float up[3];
};

/* (one is about 67 KB: keep it in static or heap storage, never on the
stack) */
struct ce_correction
{
	/* the records, oldest first */
	struct ce_correction_record records[CE_CORRECTION_RECORDS];
	int count;
	/* the last sequence number taken (-1: none yet), and late words since */
	int sequence;
	int late;
	/* the server's last word: our position, the update it is at, and our
	vehicle's motion */
	float position[3];
	int taken;
	struct ce_correction_motion vehicle;
	int in_vehicle;
	int have_vehicle;
	/* updates sent since the last replay */
	int sent_since_replay;
	/* counts: replays, and words not used */
	int replays;
	int ignored;
};

void ce_correction_reset(struct ce_correction *correction);
/* an update of ours went (its number, the ticks it covers (0 to 31), the
action, and the game's state as it began: state_size bytes, at most
CE_CORRECTION_STATE_SIZE, else none kept), in the order sent */
void ce_correction_sent(struct ce_correction *correction, int update_id, int ticks,
	const struct ce_input_action *action, const void *state, int state_size);
/* a local player update (35) or local player vehicle update (36), read
(ce_reader.c): CE_CORRECTION_REPLAY (the server's position in
correction->position, its vehicle's motion in correction->vehicle when
in_vehicle; the records to run again from ce_correction_replay) or
CE_CORRECTION_IGNORED. taken: the update the server is at (for
ce_input_taken), or -1 */
int ce_correction_update(struct ce_correction *correction, const struct ce_delta *delta, int *taken);
/* after a replay: how many records to run again, in order (that update
and every later one) */
int ce_correction_replays(const struct ce_correction *correction);
const struct ce_correction_record *ce_correction_replay(const struct ce_correction *correction, int index);

#endif
