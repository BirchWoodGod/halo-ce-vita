/* tools/test_target_rewind_rules.py's program: port/linux/game/
target_rewind_rules.h, checked; prints "ok" or the failures. */

#include <math.h>
#include <stdio.h>

#include "target_rewind_rules.h"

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

static int near(float a, float b)
{
	return fabsf(a - b) < 0.0001f;
}

int main(void)
{
	struct target_rewind_history history;
	float place[3];
	unsigned int tick;

	/* (the cap: 200 ms is 6 ticks at 30 a second, 12 at 60) */
	CHECK(target_rewind_tick(100, 97, 30) == 97);
	CHECK(target_rewind_tick(100, 90, 30) == 94);
	CHECK(target_rewind_tick(100, 90, 60) == 90);
	CHECK(target_rewind_tick(100, 80, 60) == 88);
	/* (a tick from the future is the host's own) */
	CHECK(target_rewind_tick(100, 105, 30) == 100);
	/* (across the wrap) */
	CHECK(target_rewind_tick(2, 0xFFFFFFFEu, 30) == 0xFFFFFFFEu);
	CHECK(TARGET_REWIND_TICKS >= (TARGET_REWIND_MOST_MILLISECONDS * 60 + 999) / 1000);

	target_rewind_clear(&history);
	CHECK(!target_rewind_place_at(&history, 5, 0.0f, place));
	for (tick = 0; tick < 40; tick++)
	{
		float now[3] = { (float)tick, 0.0f, 2.0f * (float)tick };

		target_rewind_keep(&history, tick, now);
	}
	/* (a kept tick, and between two) */
	CHECK(target_rewind_place_at(&history, 30, 0.0f, place) && near(place[0], 30.0f) && near(place[2], 60.0f));
	CHECK(target_rewind_place_at(&history, 30, 0.25f, place) && near(place[0], 30.25f) && near(place[2], 60.5f));
	/* (the newest: nothing after it) */
	CHECK(target_rewind_place_at(&history, 39, 0.5f, place) && near(place[0], 39.0f));
	/* (older than kept: the oldest, 24) */
	CHECK(target_rewind_place_at(&history, 10, 0.0f, place) && near(place[0], 24.0f));
	/* (a gap in the history: the tick before it, not a blend across) */
	target_rewind_clear(&history);
	{
		float a[3] = { 1.0f, 0.0f, 0.0f }, b[3] = { 9.0f, 0.0f, 0.0f };

		target_rewind_keep(&history, 10, a);
		target_rewind_keep(&history, 14, b);
		CHECK(target_rewind_place_at(&history, 12, 0.5f, place) && near(place[0], 1.0f));
	}
	if (!failures)
		printf("ok\n");
	return failures != 0;
}
