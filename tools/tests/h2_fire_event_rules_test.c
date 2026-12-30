/* tools/test_h2_fire_event_rules.py's program: port/linux/game/halo2/
h2_fire_event_rules.h, checked; prints "ok" or the failures. */

#include <stdio.h>
#include <string.h>

#include "h2_fire_event_rules.h"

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

int main(void)
{
	struct h2_fire_event event = { H2_FIRE_EVENT_VERSION, 3, 1, 1, 128, 1000, 0xE1230045u,
		{ 10.0f, -2.5f, 0.75f }, { 32767, 0, 0 }, 0xBEEF };
	struct h2_fire_event back, check;
	struct h2_fire_event_shooter shooter = { 1, 1, 0xE1230045u, { 10.2f, -2.5f, 0.7f }, 990, 5 };
	unsigned char bytes[H2_FIRE_EVENT_SIZE];

	h2_fire_event_encode(&event, bytes);
	CHECK(bytes[0] == 1 && bytes[1] == 3 && bytes[2] == 0x11 && bytes[3] == 128);
	CHECK(bytes[4] == 0xE8 && bytes[5] == 0x03 && bytes[8] == 0x45 && bytes[11] == 0xE1);
	CHECK(bytes[24] == 0xFF && bytes[25] == 0x7F && bytes[30] == 0xEF && bytes[31] == 0xBE);
	CHECK(h2_fire_event_decode(bytes, sizeof(bytes), &back));
	CHECK(back.version == event.version && back.shooter == 3 && back.trigger == 1 && back.flags == 1);
	CHECK(back.tick == 1000 && back.weapon == 0xE1230045u && back.seed == 0xBEEF);
	CHECK(back.origin[0] == 10.0f && back.origin[1] == -2.5f && back.origin[2] == 0.75f);
	CHECK(back.direction[0] == 32767 && back.direction[1] == 0);
	{
		struct h2_fire_event other;

		CHECK(!h2_fire_event_decode(bytes, H2_FIRE_EVENT_SIZE - 1, &other));
		event.direction[1] = -32767;
		event.direction[0] = 0;
		h2_fire_event_encode(&event, bytes);
		CHECK(h2_fire_event_decode(bytes, sizeof(bytes), &other) && other.direction[1] == -32767);
		event.direction[0] = 32767;
		event.direction[1] = 0;
	}

	CHECK(h2_fire_event_check(&event, &shooter, 1002) == H2_FIRE_EVENT_ACCEPTED);
	check = event;
	check.version = 2;
	CHECK(h2_fire_event_check(&check, &shooter, 1002) == H2_FIRE_EVENT_BAD_VERSION);
	shooter.theirs = 0;
	CHECK(h2_fire_event_check(&event, &shooter, 1002) == H2_FIRE_EVENT_NOT_YOURS);
	shooter.theirs = 1;
	shooter.alive = 0;
	CHECK(h2_fire_event_check(&event, &shooter, 1002) == H2_FIRE_EVENT_DEAD);
	shooter.alive = 1;
	check = event;
	check.weapon = 7;
	CHECK(h2_fire_event_check(&check, &shooter, 1002) == H2_FIRE_EVENT_WRONG_WEAPON);
	check = event;
	check.origin[0] = 12.0f;
	CHECK(h2_fire_event_check(&check, &shooter, 1002) == H2_FIRE_EVENT_FAR_ORIGIN);
	check = event;
	check.direction[0] = 16000;
	CHECK(h2_fire_event_check(&check, &shooter, 1002) == H2_FIRE_EVENT_BAD_DIRECTION);
	check.direction[0] = 23170;
	check.direction[1] = 23170;
	CHECK(h2_fire_event_check(&check, &shooter, 1002) == H2_FIRE_EVENT_ACCEPTED);
	CHECK(h2_fire_event_check(&event, &shooter, 999) == H2_FIRE_EVENT_FROM_THE_FUTURE);
	shooter.last_tick = 997;
	CHECK(h2_fire_event_check(&event, &shooter, 1002) == H2_FIRE_EVENT_TOO_FAST);
	shooter.last_tick = 995;
	CHECK(h2_fire_event_check(&event, &shooter, 1002) == H2_FIRE_EVENT_ACCEPTED);
	/* (a very old tick isn't refused: it's decided at the rewind cap) */
	shooter.last_tick = 0;
	CHECK(h2_fire_event_check(&event, &shooter, 5000) == H2_FIRE_EVENT_ACCEPTED);
	if (!failures)
		printf("ok\n");
	return failures != 0;
}
