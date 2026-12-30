/* tools/test_unit_change_rules.py's program: port/linux/game/
unit_change_rules.h, checked; prints "ok" or the failures. */

#include <stdio.h>

#include "unit_change_rules.h"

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
	struct unit_change_state sent = { { 0.0f, 0.0f, 0.0f }, { 3.0f, 0.0f, 0.0f }, 0.0f };
	struct unit_change_state now = { { 0.3f, 0.0f, 0.0f }, { 3.0f, 0.0f, 0.0f }, 0.0f };
	float here[3] = { 0.0f, 0.0f, 0.0f };
	float small[3] = { 0.1f, 0.0f, 0.0f }, mid[3] = { 1.0f, 0.0f, 0.0f }, big[3] = { 2.5f, 0.0f, 0.0f };
	float huge[3] = { 6.0f, 0.0f, 0.0f };

	/* (moving as guessed: 3 ticks at 3 units a second is 0.3: not sent) */
	CHECK(!unit_change_send(&sent, 3, 1.0f / 30.0f, &now, 0, 0, 0));
	/* (it stopped: the guess is 0.3 off, past half of 0.2) */
	now.position[0] = 0.0f;
	CHECK(unit_change_send(&sent, 3, 1.0f / 30.0f, &now, 0, 0, 0));
	/* (moving freely, the limit is 0.8: half is 0.4, and 0.3 is within) */
	CHECK(!unit_change_send(&sent, 3, 1.0f / 30.0f, &now, 1, 0, 0));
	/* (a turn, the refresh, a forced change, nothing sent yet) */
	now.position[0] = 0.3f;
	now.facing = 0.1f;
	CHECK(unit_change_send(&sent, 3, 1.0f / 30.0f, &now, 0, 0, 0));
	now.facing = 0.0f;
	CHECK(unit_change_send(&sent, UNIT_CHANGE_REFRESH_TICKS, 1.0f / 30.0f, &now, 0, 0, 0));
	CHECK(unit_change_send(&sent, 1, 1.0f / 30.0f, &now, 0, 0, 1));
	CHECK(unit_change_send(NULL, 1, 1.0f / 30.0f, &now, 0, 0, 0));

	/* (the receiver, as simulation_object_choose_correction) */
	CHECK(unit_change_correction(here, small, UNIT_CHANGE_MODE_REMOTE, 0, 0, 0, 0, 1) == UNIT_CHANGE_STEER);
	CHECK(unit_change_correction(here, small, UNIT_CHANGE_MODE_REMOTE, 0, 0, 0, 0, 0) == UNIT_CHANGE_SNAP);
	CHECK(unit_change_correction(here, mid, UNIT_CHANGE_MODE_REMOTE, 0, 0, 0, 0, 1) == UNIT_CHANGE_SNAP);
	CHECK(unit_change_correction(here, mid, UNIT_CHANGE_MODE_REMOTE, 0, 1, 1, 0, 1) == UNIT_CHANGE_STEER);
	CHECK(unit_change_correction(here, big, UNIT_CHANGE_MODE_LOCAL, 0, 0, 0, 0, 1) == UNIT_CHANGE_IGNORE);
	CHECK(unit_change_correction(here, huge, UNIT_CHANGE_MODE_LOCAL, 0, 0, 0, 0, 1) == UNIT_CHANGE_SNAP);
	CHECK(unit_change_correction(here, huge, UNIT_CHANGE_MODE_LOCAL, 1, 0, 0, 0, 1) == UNIT_CHANGE_IGNORE);
	CHECK(unit_change_correction(here, big, UNIT_CHANGE_MODE_OWN_MOTION, 0, 0, 0, 0, 1) == UNIT_CHANGE_IGNORE);
	CHECK(unit_change_correction(here, mid, UNIT_CHANGE_MODE_OWN_MOTION, 0, 0, 0, 0, 1) == UNIT_CHANGE_SNAP);
	CHECK(unit_change_correction(here, huge, UNIT_CHANGE_MODE_REMOTE, 0, 0, 0, 1, 1) == UNIT_CHANGE_IGNORE);
	if (!failures)
		printf("ok\n");
	return failures != 0;
}
