/*
DELTA_ONLY.H

A dedicated server's delta_only (server/docs/moderation.md, "Delta players
only"): when it's on, a machine that has no Delta session once Delta's
handshake window is over (an OpenCE or other Legacy game) is told why and
how to get Delta, then dropped. Delta machines, the server's own bots and
machines still in the handshake window are never touched; with it off
nothing here runs. The decisions alone, with no game: built with the
host's ABI (server/platform/delta_only.c), the glue is server_delta_only.c.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_ONLY_H
#define DELTA_ONLY_H

enum
{
	DELTA_ONLY_MACHINES = 128,
	/* after the line, the machine's game has this long to show it before
	the drop (milliseconds) */
	DELTA_ONLY_TELL_DELAY = 6000,
	/* a machine that can't be told (in the lobby, OpenCE's chat not
	bridged) waits for the game to start this long at most, then goes
	untold (milliseconds) */
	DELTA_ONLY_TELL_WAIT = 90000,
	/* a drop that didn't take (the machine still joining) tried again in
	this long (milliseconds) */
	DELTA_ONLY_DROP_RETRY = 2000,
	/* the line: one line of OpenCE's chat */
	DELTA_ONLY_TEXT_LENGTH = 63,
};

/* what the server knows a machine to be */
enum
{
	/* in Delta's handshake window, the server's own, or no Delta here */
	_delta_only_unknown,
	_delta_only_delta,
	/* no Delta session after the window */
	_delta_only_legacy,
};

/* what to do with a machine now */
enum
{
	_delta_only_nothing,
	/* try to tell it (delta_only_told if it could be) */
	_delta_only_tell,
	_delta_only_drop,
};

struct delta_only
{
	unsigned char state[DELTA_ONLY_MACHINES];
	unsigned long since[DELTA_ONLY_MACHINES];
};

/* the line a Legacy player is told */
extern char const delta_only_text[];

void delta_only_reset(struct delta_only *rules);

/* (every few frames, for each machine) present: it has a player in the
game; kind: the enum above; now: milliseconds. What to do */
int delta_only_step(struct delta_only *rules, int machine, int present, int kind, unsigned long now);

/* the line reached the machine's game at now: its drop follows */
void delta_only_told(struct delta_only *rules, int machine, unsigned long now);

/* the drop was asked for at now (it's tried again until the machine has
gone) */
void delta_only_dropped(struct delta_only *rules, int machine, unsigned long now);

#endif
