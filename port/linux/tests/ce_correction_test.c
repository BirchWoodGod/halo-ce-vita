/*
CE_CORRECTION_TEST.C

Our player's corrections from a Custom Edition server's local player
updates (port/linux/src/ce_correction.c), the updates written by our
dedicated server's writers (port/common/server/host/ce_messages.c) and read by
our client's reader (ce_reader.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_correction.h"
#include "../src/ce_reader.h"
#include "../src/ce_wire.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition) \
	do \
	{ \
		if (!(condition)) \
		{ \
			fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static struct ce_delta read_delta;
static int deltas;

static void on_delta(void *context, const struct ce_delta *delta)
{
	(void)context;
	read_delta = *delta;
	deltas++;
}

static void read_one(const unsigned char *payload, int length)
{
	struct ce_reader_visitor visitor;

	memset(&visitor, 0, sizeof(visitor));
	visitor.delta = on_delta;
	deltas = 0;
	CHECK(ce_read_server_payload(payload, length, &visitor, NULL) == 1 && deltas == 1);
}

/* the server's local player update, read */
static const struct ce_delta *local(int sequence, int update_id, float x, float y, float z)
{
	unsigned char out[64];
	struct ce_payload writer;
	float position[3];

	position[0] = x;
	position[1] = y;
	position[2] = z;
	ce_payload_begin(&writer, out, sizeof(out));
	ce_payload_put_local_player_update(&writer, sequence, update_id, position);
	read_one(out, ce_payload_end(&writer));
	return &read_delta;
}

static void test_player(void)
{
	/* (about 67 KB: never on the stack) */
	static struct ce_correction correction;
	struct ce_input_action action;
	const struct ce_correction_record *record;
	int taken, index;

	ce_correction_reset(&correction);
	memset(&action, 0, sizeof(action));
	/* (nothing on record: the word is kept but nothing runs again) */
	CHECK(ce_correction_update(&correction, local(1, 63, 10.0f, 20.0f, 3.0f), &taken) == CE_CORRECTION_IGNORED);
	CHECK(taken == 63 && correction.position[0] == 10.0f && !ce_correction_replays(&correction));
	/* (our updates 0 to 5, the fourth covering 3 ticks) */
	for (index = 0; index <= 5; index++)
	{
		unsigned char state[4] = { (unsigned char)index, 1, 2, 3 };

		action.forward = (float)index;
		ce_correction_sent(&correction, index, index == 3 ? 3 : 1, &action, state, sizeof(state));
	}
	/* (the server is at update 3: there, and 3, 4, 5 run again; 0 to 2
	forgotten) */
	CHECK(ce_correction_update(&correction, local(2, 3, 13.0f, 20.0f, 3.0f), &taken) == CE_CORRECTION_REPLAY);
	CHECK(taken == 3 && correction.position[0] == 13.0f && ce_correction_replays(&correction) == 3);
	CHECK((record = ce_correction_replay(&correction, 0)) && record->update_id == 3 && record->ticks == 3 &&
		record->action.forward == 3.0f);
	/* (with the game's state as that update began) */
	CHECK(record && record->state_size == 4 && record->state[0] == 3 && record->state[3] == 3);
	CHECK((record = ce_correction_replay(&correction, 2)) && record->update_id == 5);
	CHECK(!ce_correction_replay(&correction, 3) && !ce_correction_replay(&correction, -1));
	/* (a late word, by its sequence number: not used, and nothing kept) */
	CHECK(ce_correction_update(&correction, local(2, 5, 99.0f, 0.0f, 0.0f), &taken) == CE_CORRECTION_IGNORED);
	CHECK(taken == -1 && correction.position[0] == 13.0f);
	/* (16 ahead is behind; 15 ahead is new) */
	CHECK(ce_correction_update(&correction, local(18, 5, 15.0f, 20.0f, 3.0f), &taken) == CE_CORRECTION_IGNORED);
	CHECK(ce_correction_update(&correction, local(17, 5, 15.0f, 20.0f, 3.0f), &taken) == CE_CORRECTION_REPLAY);
	CHECK(ce_correction_replays(&correction) == 1);
	/* (the same update again with nothing sent since: nothing new to run;
	once one more is sent it is taken again) */
	CHECK(ce_correction_update(&correction, local(18, 5, 15.0f, 20.0f, 3.0f), &taken) == CE_CORRECTION_IGNORED);
	ce_correction_sent(&correction, 6, 1, &action, NULL, 0);
	/* (sequence numbers go round: 31, then 0) */
	CHECK(ce_correction_update(&correction, local(31, 5, 15.0f, 20.0f, 3.0f), &taken) == CE_CORRECTION_REPLAY);
	ce_correction_sent(&correction, 7, 1, &action, NULL, 0);
	CHECK(ce_correction_update(&correction, local(0, 5, 15.0f, 20.0f, 3.0f), &taken) == CE_CORRECTION_REPLAY);
	ce_correction_sent(&correction, 8, 1, &action, NULL, 0);
	/* (a long loss: 8 late words in a row, then the next is taken) */
	for (index = 0; index < CE_CORRECTION_LATE_RETAKE; index++)
		CHECK(ce_correction_update(&correction, local(20, 5, 15.0f, 20.0f, 3.0f), &taken) == CE_CORRECTION_IGNORED);
	CHECK(ce_correction_update(&correction, local(20, 5, 15.0f, 20.0f, 3.0f), &taken) == CE_CORRECTION_REPLAY);
	CHECK(correction.late == 0 && correction.sequence == 20);
	CHECK(ce_correction_update(&correction, local(21, 6, 15.0f, 20.0f, 3.0f), &taken) == CE_CORRECTION_REPLAY);
	/* (a position that is not a number, or far out of the world: not used) */
	CHECK(ce_correction_update(&correction, local(22, 5, NAN, 20.0f, 3.0f), &taken) == CE_CORRECTION_IGNORED);
	CHECK(ce_correction_update(&correction, local(22, 5, 3.0e38f, 20.0f, 3.0f), &taken) == CE_CORRECTION_IGNORED);
	CHECK(ce_correction_update(&correction, local(22, 5, 15.0f, -5001.0f, 3.0f), &taken) == CE_CORRECTION_IGNORED);
	CHECK(correction.position[0] == 15.0f && correction.position[1] == 20.0f);
	/* (64 records at most: the oldest goes) */
	for (index = 9; index < 9 + 70; index++)
		ce_correction_sent(&correction, index, 1, &action, NULL, 0);
	CHECK(correction.count == CE_CORRECTION_RECORDS && correction.records[0].update_id == (9 + 70 - 64) % 64);
	/* (ticks within 0 to 31; a state too big is not kept) */
	ce_correction_sent(&correction, 1, 99, &action, NULL, 0);
	CHECK(correction.records[correction.count - 1].ticks == CE_CORRECTION_TICKS);
	ce_correction_sent(&correction, 2, -4, &action, &correction, CE_CORRECTION_STATE_SIZE + 1);
	CHECK(correction.records[correction.count - 1].ticks == 0 && !correction.records[correction.count - 1].state_size);
	/* (a state of exactly the most is kept whole) */
	{
		static unsigned char state[CE_CORRECTION_STATE_SIZE];
		const struct ce_correction_record *record;

		for (index = 0; index < CE_CORRECTION_STATE_SIZE; index++)
			state[index] = (unsigned char)(index * 7 + 1);
		ce_correction_sent(&correction, 3, 1, &action, state, CE_CORRECTION_STATE_SIZE);
		record = &correction.records[correction.count - 1];
		CHECK(record->state_size == CE_CORRECTION_STATE_SIZE && !memcmp(record->state, state, sizeof(state)));
		ce_correction_sent(&correction, 4, 1, &action, state, 0);
		CHECK(!correction.records[correction.count - 1].state_size);
	}
}

static void test_vehicle(void)
{
	/* (about 67 KB: never on the stack) */
	static struct ce_correction correction;
	struct ce_vehicle_motion motion;
	unsigned char out[128];
	struct ce_payload writer;
	static const float forward[3] = { 1.0f, 0.0f, 0.0f }, up[3] = { 0.0f, 0.0f, 1.0f };
	int taken;

	ce_correction_reset(&correction);
	ce_correction_sent(&correction, 12, 1, NULL, NULL, 0);
	ce_correction_sent(&correction, 13, 1, NULL, NULL, 0);
	memset(&motion, 0, sizeof(motion));
	motion.position[0] = 30.0f;
	motion.position[1] = -40.0f;
	motion.position[2] = 2.0f;
	motion.velocity[0] = 0.5f;
	ce_direction(forward, motion.forward);
	ce_direction(up, motion.up);
	ce_payload_begin(&writer, out, sizeof(out));
	ce_payload_put_local_vehicle_update(&writer, 7, 12, 40, &motion);
	read_one(out, ce_payload_end(&writer));
	CHECK(ce_correction_update(&correction, &read_delta, &taken) == CE_CORRECTION_REPLAY);
	CHECK(taken == 12 && correction.in_vehicle && correction.vehicle.vehicle == 40 &&
		ce_correction_replays(&correction) == 2);
	CHECK(fabsf(correction.position[0] - 30.0f) < 0.001f && fabsf(correction.position[1] + 40.0f) < 0.001f);
	CHECK(fabsf(correction.vehicle.velocity[0] - 0.5f) < 0.0001f && fabsf(correction.vehicle.forward[0] - 1.0f) < 0.0001f);
	/* (not a local update) */
	ce_payload_begin(&writer, out, sizeof(out));
	ce_payload_put_object_delete(&writer, 40);
	read_one(out, ce_payload_end(&writer));
	CHECK(ce_correction_update(&correction, &read_delta, &taken) == CE_CORRECTION_IGNORED);
}

int main(void)
{
	test_player();
	test_vehicle();
	if (failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("ok\n");
	return 0;
}
