/*
TARGET_REWIND_RULES.H

Target rewind for host-decided shots (chupathingyce #4226, after #4116), as
rules alone, so tools/tests/target_rewind_rules_test.c tests them. The host
keeps where each target was on its last ticks; a client's fire event says
the tick its shooter saw; the host puts only the targets back where they
were then (never the level: a wall is always a wall) and decides the shot.

- the history: TARGET_REWIND_TICKS ticks of a target's place (a ring, its
  newest last), enough for TARGET_REWIND_MOST_MILLISECONDS at 30 ticks a
  second and 60;
- the tick to rewind to: the shooter's seen tick, no older than the cap
  allows (the host's tick less TARGET_REWIND_MOST_MILLISECONDS) and never
  newer than the host's own;
- the place then: the history's place at that tick, between two ticks by
  the fraction a client's interpolation stood at, or the oldest kept when
  the tick is older than the history (a target that spawned since: none).

No game types here: a place is three floats, a tick a 32-bit count.

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef TARGET_REWIND_RULES_H
#define TARGET_REWIND_RULES_H

enum
{
	/* the most a shot is rewound: about 200 ms of ping (#4226) */
	TARGET_REWIND_MOST_MILLISECONDS = 200,
	/* ticks kept: 200 ms at 60 ticks a second, and a little over */
	TARGET_REWIND_TICKS = 16,
};

struct target_rewind_place
{
	unsigned int tick;
	float position[3];
	/* 0: none kept in this slot */
	int kept;
};

struct target_rewind_history
{
	struct target_rewind_place places[TARGET_REWIND_TICKS];
	/* the next slot written */
	int next;
};

static void target_rewind_clear(struct target_rewind_history *history)
{
	int index;

	for (index = 0; index < TARGET_REWIND_TICKS; index++)
		history->places[index].kept = 0;
	history->next = 0;
}

/* (each host tick) where the target is now */
static void target_rewind_keep(struct target_rewind_history *history, unsigned int tick, float const position[3])
{
	struct target_rewind_place *place = &history->places[history->next];

	place->tick = tick;
	place->position[0] = position[0];
	place->position[1] = position[1];
	place->position[2] = position[2];
	place->kept = 1;
	history->next = (history->next + 1) % TARGET_REWIND_TICKS;
}

/* the tick a shot is decided at: the shooter's, within the cap
(ticks_per_second: the game's, 30 or 60) */
static unsigned int target_rewind_tick(unsigned int host_tick, unsigned int seen_tick, unsigned int ticks_per_second)
{
	unsigned int most = (TARGET_REWIND_MOST_MILLISECONDS * ticks_per_second + 999) / 1000;

	/* (ticks wrap: differences, not comparisons) */
	if ((int)(seen_tick - host_tick) > 0)
		return host_tick;
	if (host_tick - seen_tick > most)
		return host_tick - most;
	return seen_tick;
}

/* where the target was at tick plus fraction (0 to 1: toward the next
tick); 0 when nothing kept is that old or older (it wasn't there) */
static int target_rewind_place_at(struct target_rewind_history const *history, unsigned int tick, float fraction,
	float position[3])
{
	struct target_rewind_place const *before = 0, *after = 0;
	int index;

	for (index = 0; index < TARGET_REWIND_TICKS; index++)
	{
		struct target_rewind_place const *place = &history->places[index];

		if (!place->kept)
			continue;
		if ((int)(place->tick - tick) <= 0 && (!before || (int)(place->tick - before->tick) > 0))
			before = place;
		if ((int)(place->tick - tick) > 0 && (!after || (int)(place->tick - after->tick) < 0))
			after = place;
	}
	if (!before)
	{
		/* (older than the history: its oldest, if the target was there) */
		if (!after)
			return 0;
		position[0] = after->position[0];
		position[1] = after->position[1];
		position[2] = after->position[2];
		return 1;
	}
	if (!after || after->tick != before->tick + 1 || fraction <= 0.0f)
	{
		position[0] = before->position[0];
		position[1] = before->position[1];
		position[2] = before->position[2];
		return 1;
	}
	if (fraction > 1.0f)
		fraction = 1.0f;
	for (index = 0; index < 3; index++)
		position[index] = before->position[index] + (after->position[index] - before->position[index]) * fraction;
	return 1;
}

#endif
