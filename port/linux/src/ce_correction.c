/*
CE_CORRECTION.C

Our player's position against a Custom Edition 1.0.10 server's word on
it, as the retail client takes it (ce_correction.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ce_correction.h"

#include <math.h>
#include <string.h>

enum
{
	LOCAL_PLAYER_UPDATE = 35,
	LOCAL_VEHICLE_UPDATE = 36,
	/* the sequence number's range (5 bits): a newer one is 1 to 15 ahead
	(the retail client's own test) */
	SEQUENCES = 32,
	SEQUENCE_AHEAD = 16,
};

void ce_correction_reset(struct ce_correction *correction)
{
	memset(correction, 0, sizeof(*correction));
	correction->sequence = -1;
	correction->taken = -1;
}

void ce_correction_sent(struct ce_correction *correction, int update_id, int ticks,
	const struct ce_input_action *action, const void *state, int state_size)
{
	struct ce_correction_record *record;

	if (!correction)
		return;
	/* (full: the oldest goes; numbers repeat only after 64) */
	if (correction->count == CE_CORRECTION_RECORDS)
	{
		memmove(correction->records, correction->records + 1,
			(CE_CORRECTION_RECORDS - 1) * sizeof(correction->records[0]));
		correction->count--;
	}
	record = &correction->records[correction->count++];
	memset(record, 0, sizeof(*record));
	record->update_id = update_id & (CE_CORRECTION_RECORDS - 1);
	record->ticks = ticks < 0 ? 0 : ticks > CE_CORRECTION_TICKS ? CE_CORRECTION_TICKS : ticks;
	if (action)
		record->action = *action;
	if (state && state_size > 0 && state_size <= CE_CORRECTION_STATE_SIZE)
	{
		memcpy(record->state, state, (size_t)state_size);
		record->state_size = state_size;
	}
	correction->sent_since_replay++;
}

/* a place in the world: each axis a number within -5000 to 5000 world
units (all a whole position on the wire can say) */
static int in_world(const float vector[3])
{
	int axis;

	for (axis = 0; axis < 3; axis++)
	{
		if (!isfinite(vector[axis]) || vector[axis] > CE_CORRECTION_WORLD || vector[axis] < -CE_CORRECTION_WORLD)
			return 0;
	}
	return 1;
}

static int number(const struct ce_delta *delta, int index, unsigned int *value)
{
	int count;
	const unsigned int *numbers = ce_delta_value(delta, index, &count);

	if (!numbers || count != 1)
		return 0;
	*value = numbers[0];
	return 1;
}

/* the vehicle's motion from a local player vehicle update: 1, or 0 */
static int vehicle_motion(const struct ce_correction *correction, const struct ce_delta *delta,
	struct ce_correction_motion *motion)
{
	unsigned int vehicle;

	*motion = correction->vehicle;
	if (!number(delta, 2, &vehicle))
		return 0;
	/* (a new vehicle: its last motion is not this one's, so its position
	must come whole) */
	if (!correction->have_vehicle || motion->vehicle != (int)vehicle)
	{
		memset(motion, 0, sizeof(*motion));
		motion->vehicle = (int)vehicle;
		if (delta->field[3].form != CE_FORM_WHOLE)
			return 0;
	}
	/* (each part sent; one not sent keeps the last) */
	if (delta->field[3].form != CE_FORM_NOT_SENT && !ce_delta_position(delta, 3, motion->position))
		return 0;
	if (delta->field[4].form != CE_FORM_NOT_SENT && !ce_delta_velocity(delta, 4, motion->velocity))
		return 0;
	if (delta->field[5].form != CE_FORM_NOT_SENT && !ce_delta_velocity(delta, 5, motion->angular_velocity))
		return 0;
	if (delta->field[6].form != CE_FORM_NOT_SENT && !ce_delta_direction(delta, 6, motion->forward))
		return 0;
	if (delta->field[7].form != CE_FORM_NOT_SENT && !ce_delta_direction(delta, 7, motion->up))
		return 0;
	return in_world(motion->position);
}

static int ignore(struct ce_correction *correction)
{
	correction->ignored++;
	return CE_CORRECTION_IGNORED;
}

int ce_correction_update(struct ce_correction *correction, const struct ce_delta *delta, int *taken)
{
	struct ce_correction_motion motion;
	unsigned int sequence, update_id;
	float position[3];
	int index, found = -1;

	if (taken)
		*taken = -1;
	if (!correction)
		return CE_CORRECTION_IGNORED;
	if (!delta || (delta->type != LOCAL_PLAYER_UPDATE && delta->type != LOCAL_VEHICLE_UPDATE) ||
		!number(delta, 0, &sequence) || !number(delta, 1, &update_id))
	{
		return ignore(correction);
	}
	/* (sent unreliably: one not 1 to 15 ahead of the last is late; after
	CE_CORRECTION_LATE_RETAKE late ones in a row, ours: the next is taken
	anyway, so a long loss doesn't stop corrections until the numbers come
	round) */
	if (correction->sequence >= 0)
	{
		int ahead = ((int)sequence - correction->sequence + SEQUENCES) % SEQUENCES;

		if ((!ahead || ahead >= SEQUENCE_AHEAD) && correction->late < CE_CORRECTION_LATE_RETAKE)
		{
			correction->late++;
			return ignore(correction);
		}
	}
	/* (the server's position; a part a partial update doesn't send stays
	as the server last said) */
	memcpy(position, correction->position, sizeof(position));
	memset(&motion, 0, sizeof(motion));
	if (delta->type == LOCAL_PLAYER_UPDATE)
	{
		if (delta->field[2].form != CE_FORM_NOT_SENT &&
			(ce_delta_reals(delta, 2, position) != 3 || !in_world(position)))
		{
			return ignore(correction);
		}
	}
	else
	{
		if (!vehicle_motion(correction, delta, &motion))
			return ignore(correction);
		memcpy(position, motion.position, sizeof(position));
	}
	/* (kept as the server's last word, records or not, as the retail
	client keeps it) */
	correction->sequence = (int)sequence;
	correction->late = 0;
	memcpy(correction->position, position, sizeof(position));
	if (delta->type == LOCAL_VEHICLE_UPDATE)
	{
		correction->vehicle = motion;
		correction->have_vehicle = 1;
	}
	if (taken)
		*taken = (int)update_id;
	/* (the update named, on record: else nothing to run from) */
	for (index = 0; index < correction->count; index++)
	{
		if (correction->records[index].update_id == (int)update_id)
			found = index;
	}
	/* (the same update as the last replay, nothing sent since: nothing new
	to run) */
	if (found < 0 || ((int)update_id == correction->taken && !correction->sent_since_replay))
		return ignore(correction);
	/* (the records before it are done with) */
	memmove(correction->records, correction->records + found,
		(size_t)(correction->count - found) * sizeof(correction->records[0]));
	correction->count -= found;
	correction->taken = (int)update_id;
	correction->in_vehicle = delta->type == LOCAL_VEHICLE_UPDATE;
	correction->sent_since_replay = 0;
	correction->replays++;
	return CE_CORRECTION_REPLAY;
}

int ce_correction_replays(const struct ce_correction *correction)
{
	return correction && correction->taken >= 0 ? correction->count : 0;
}

const struct ce_correction_record *ce_correction_replay(const struct ce_correction *correction, int index)
{
	if (!correction || index < 0 || index >= ce_correction_replays(correction))
		return NULL;
	return &correction->records[index];
}
