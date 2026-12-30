/* tools/test_delta_chat_strikes.py: port/linux/src/delta_chat_strikes.h */
#include <stdio.h>
#include "delta_chat_strikes.h"

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)

int main(void)
{
	struct delta_chat_strikes strikes = { 0, 0 };
	delta_u32 now = 1000;

	/* off: the cooldown every time */
	CHECK(delta_chat_strikes_pause(&strikes, now, 5000, 0) == 5000);
	CHECK(delta_chat_strikes_pause(&strikes, now, 5000, 0) == 5000);
	CHECK(strikes.count == 0);
	CHECK(delta_chat_strikes_cost(300, 0) == 1);
	/* on: short, then longer, then longer */
	CHECK(delta_chat_strikes_pause(&strikes, now, 5000, 1) == 5000);
	now += 6000;
	CHECK(delta_chat_strikes_pause(&strikes, now, 5000, 1) == 10000);
	now += 11000;
	CHECK(delta_chat_strikes_pause(&strikes, now, 5000, 1) == 20000);
	/* capped */
	{
		int index;
		delta_u32 pause = 0;

		for (index = 0; index < 20; index++)
			pause = delta_chat_strikes_pause(&strikes, now, 5000, 1);
		CHECK(pause == DELTA_CHAT_STRIKES_MOST_PAUSE);
	}
	/* a quiet stretch after the last pause: short again */
	now = strikes.ended + DELTA_CHAT_STRIKES_QUIET;
	CHECK(delta_chat_strikes_pause(&strikes, now, 5000, 1) == 5000);
	/* (just short of it: still growing) */
	now = strikes.ended + DELTA_CHAT_STRIKES_QUIET - 1;
	CHECK(delta_chat_strikes_pause(&strikes, now, 5000, 1) == 10000);
	/* the clock wrapping */
	strikes.count = 0;
	now = 0xFFFFF000u;
	CHECK(delta_chat_strikes_pause(&strikes, now, 5000, 1) == 5000);
	now += 8000;
	CHECK(delta_chat_strikes_pause(&strikes, now, 5000, 1) == 10000);
	/* no cooldown: no pause */
	CHECK(delta_chat_strikes_pause(&strikes, now, 0, 1) == 0);
	/* long lines */
	CHECK(delta_chat_strikes_cost(99, 1) == 1 && delta_chat_strikes_cost(100, 1) == 2);
	printf(failures ? "FAILED\n" : "ok\n");
	return failures ? 1 : 0;
}
