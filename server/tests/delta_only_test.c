/*
DELTA_ONLY_TEST.C

delta_only's decisions (server/platform/delta_only.c): Delta machines and
machines not yet known are never touched, a Legacy machine is told and
then dropped, one that can't be told is dropped after the wait, a drop is
tried again, and a machine that leaves is forgotten. Run by
tools/test_server_control.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../port/linux/host/delta_only.h"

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

int main(void)
{
	struct delta_only rules;
	unsigned long now = 1000;
	int step;

	delta_only_reset(&rules);
	/* (the line fits one line of OpenCE's chat, printable, no '|') */
	CHECK(strlen(delta_only_text) > 0 && strlen(delta_only_text) <= DELTA_ONLY_TEXT_LENGTH);
	CHECK(!strchr(delta_only_text, '|'));

	/* not known yet (the handshake window), not present, out of range:
	nothing */
	CHECK(delta_only_step(&rules, 1, 1, _delta_only_unknown, now) == _delta_only_nothing);
	CHECK(delta_only_step(&rules, 1, 0, _delta_only_legacy, now) == _delta_only_nothing);
	CHECK(delta_only_step(&rules, -1, 1, _delta_only_legacy, now) == _delta_only_nothing);
	CHECK(delta_only_step(&rules, DELTA_ONLY_MACHINES, 1, _delta_only_legacy, now) == _delta_only_nothing);

	/* a Delta machine: never, even if its session is lost later */
	CHECK(delta_only_step(&rules, 2, 1, _delta_only_delta, now) == _delta_only_nothing);
	for (step = 0; step < 100; step++)
		CHECK(delta_only_step(&rules, 2, 1, _delta_only_legacy, now + (unsigned long)step * 1000) == _delta_only_nothing);

	/* a Legacy machine: told, then dropped once its game had time to show
	the line, then tried again until it's gone */
	CHECK(delta_only_step(&rules, 3, 1, _delta_only_legacy, now) == _delta_only_tell);
	delta_only_told(&rules, 3, now);
	CHECK(delta_only_step(&rules, 3, 1, _delta_only_legacy, now + DELTA_ONLY_TELL_DELAY - 1) == _delta_only_nothing);
	CHECK(delta_only_step(&rules, 3, 1, _delta_only_legacy, now + DELTA_ONLY_TELL_DELAY) == _delta_only_drop);
	delta_only_dropped(&rules, 3, now + DELTA_ONLY_TELL_DELAY);
	CHECK(delta_only_step(&rules, 3, 1, _delta_only_legacy, now + DELTA_ONLY_TELL_DELAY + 1) == _delta_only_nothing);
	CHECK(delta_only_step(&rules, 3, 1, _delta_only_legacy, now + DELTA_ONLY_TELL_DELAY + DELTA_ONLY_DROP_RETRY) ==
		_delta_only_drop);
	/* ... gone: forgotten; its next join starts over */
	CHECK(delta_only_step(&rules, 3, 0, _delta_only_unknown, now + 20000) == _delta_only_nothing);
	CHECK(delta_only_step(&rules, 3, 1, _delta_only_unknown, now + 21000) == _delta_only_nothing);
	CHECK(delta_only_step(&rules, 3, 1, _delta_only_legacy, now + 22000) == _delta_only_tell);
	/* (a told() for a machine not waiting changes nothing) */
	delta_only_told(&rules, 4, now);
	CHECK(delta_only_step(&rules, 4, 1, _delta_only_unknown, now) == _delta_only_nothing);

	/* a Legacy machine that can't be told (the lobby, OpenCE's chat not
	bridged): asked again each step, dropped untold after the wait */
	CHECK(delta_only_step(&rules, 5, 1, _delta_only_legacy, now) == _delta_only_tell);
	CHECK(delta_only_step(&rules, 5, 1, _delta_only_legacy, now + 1000) == _delta_only_tell);
	CHECK(delta_only_step(&rules, 5, 1, _delta_only_legacy, now + DELTA_ONLY_TELL_WAIT - 1) == _delta_only_tell);
	CHECK(delta_only_step(&rules, 5, 1, _delta_only_legacy, now + DELTA_ONLY_TELL_WAIT) == _delta_only_drop);

	/* the clock wrapping (milliseconds since start, 32 bits) */
	delta_only_reset(&rules);
	CHECK(delta_only_step(&rules, 6, 1, _delta_only_legacy, 0xFFFFF000UL) == _delta_only_tell);
	delta_only_told(&rules, 6, 0xFFFFF000UL);
	CHECK(delta_only_step(&rules, 6, 1, _delta_only_legacy, 0x00000010UL) == _delta_only_nothing);
	CHECK(delta_only_step(&rules, 6, 1, _delta_only_legacy, (0xFFFFF000UL + DELTA_ONLY_TELL_DELAY) & 0xFFFFFFFFUL) ==
		_delta_only_drop);

	if (failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("delta only: ok\n");
	return 0;
}
