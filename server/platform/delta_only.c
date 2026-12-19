/*
DELTA_ONLY.C

delta_only's decisions (port/linux/host/delta_only.h). A machine goes
through: unknown, then (Legacy) waiting to be told, told, dropping; a Delta
machine is done for its join. A machine that leaves is forgotten, so its
next join starts over.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../port/linux/host/delta_only.h"

#include <string.h>

enum
{
	_state_none,
	_state_delta,
	_state_waiting,
	_state_told,
	_state_dropping,
};

/* milliseconds from since to now, the clock's 32 bits wrapping */
static unsigned long elapsed(unsigned long now, unsigned long since)
{
	return (unsigned long)(unsigned int)(now - since);
}

char const delta_only_text[] = "Delta players only here. Get Chupathingy: chupathingy.org";

void delta_only_reset(
	struct delta_only *rules)
{
	memset(rules, 0, sizeof(*rules));
}

int delta_only_step(
	struct delta_only *rules,
	int machine,
	int present,
	int kind,
	unsigned long now)
{
	if (machine < 0 || machine >= DELTA_ONLY_MACHINES)
		return _delta_only_nothing;
	if (!present)
	{
		rules->state[machine] = _state_none;
		return _delta_only_nothing;
	}
	switch (rules->state[machine])
	{
	case _state_none:
		/* (a Delta machine never: not even if its session drops later) */
		if (kind == _delta_only_delta)
			rules->state[machine] = _state_delta;
		else if (kind == _delta_only_legacy)
		{
			rules->state[machine] = _state_waiting;
			rules->since[machine] = now;
			return _delta_only_tell;
		}
		return _delta_only_nothing;
	case _state_waiting:
		if (elapsed(now, rules->since[machine]) >= DELTA_ONLY_TELL_WAIT)
			return _delta_only_drop;
		return _delta_only_tell;
	case _state_told:
		return elapsed(now, rules->since[machine]) >= DELTA_ONLY_TELL_DELAY ? _delta_only_drop : _delta_only_nothing;
	case _state_dropping:
		return elapsed(now, rules->since[machine]) >= DELTA_ONLY_DROP_RETRY ? _delta_only_drop : _delta_only_nothing;
	default:
		return _delta_only_nothing;
	}
}

void delta_only_told(
	struct delta_only *rules,
	int machine,
	unsigned long now)
{
	if (machine < 0 || machine >= DELTA_ONLY_MACHINES || rules->state[machine] != _state_waiting)
		return;
	rules->state[machine] = _state_told;
	rules->since[machine] = now;
}

void delta_only_dropped(
	struct delta_only *rules,
	int machine,
	unsigned long now)
{
	if (machine < 0 || machine >= DELTA_ONLY_MACHINES)
		return;
	rules->state[machine] = _state_dropping;
	rules->since[machine] = now;
}
