/*
DELTA_CHAT_STRIKES.H

The host's chat pauses that grow with repeat spam (docs/delta/peer.md, Chat;
server/docs/moderation.md, Chat timeouts). A machine past its budget is
paused for the cooldown; with growing pauses on, each pause after the
first within a quiet stretch is twice the last (at most
DELTA_CHAT_STRIKES_MOST_PAUSE), and one quiet stretch after the last pause
ended, it starts from the cooldown again. A long line counts for two
against the budget. Plain C, no allocation: Delta Peer's sessions and the
OpenCE bridge's budgets keep one each.
*/

#ifndef HALO_DELTA_CHAT_STRIKES_H
#define HALO_DELTA_CHAT_STRIKES_H

#include "delta_wire.h"

enum
{
	/* the longest pause, and the quiet after a pause that starts them over */
	DELTA_CHAT_STRIKES_MOST_PAUSE = 10 * 60 * 1000,
	DELTA_CHAT_STRIKES_QUIET = 5 * 60 * 1000,
	/* a line this long (bytes) or longer counts for two */
	DELTA_CHAT_STRIKES_LONG_LINE = 100,
	/* the doublings, at most (5 s doubled 7 times is past 10 minutes) */
	DELTA_CHAT_STRIKES_MOST = 8
};

struct delta_chat_strikes
{
	int count;
	/* when the last pause ended (valid with count) */
	delta_u32 ended;
};

/* the pause for a machine just past its budget at now: the cooldown
(milliseconds; 0 none), or with grows, twice the last within a quiet
stretch. The strike is counted */
static inline delta_u32 delta_chat_strikes_pause(struct delta_chat_strikes *strikes, delta_u32 now, delta_u32 cooldown,
	int grows)
{
	delta_u32 pause = cooldown;
	int index;

	if (!cooldown || !grows)
		return cooldown;
	/* (quiet long enough since the last pause ended: from the start) */
	if (strikes->count && now - strikes->ended < 0x80000000u && now - strikes->ended >= DELTA_CHAT_STRIKES_QUIET)
		strikes->count = 0;
	for (index = 0; index < strikes->count && pause < DELTA_CHAT_STRIKES_MOST_PAUSE; index++)
		pause *= 2;
	if (pause > DELTA_CHAT_STRIKES_MOST_PAUSE)
		pause = DELTA_CHAT_STRIKES_MOST_PAUSE;
	if (strikes->count < DELTA_CHAT_STRIKES_MOST)
		strikes->count++;
	strikes->ended = now + pause;
	return pause;
}

/* how many of the budget a line of length bytes takes: 1, or 2 when long
and grows is on */
static inline int delta_chat_strikes_cost(int length, int grows)
{
	return grows && length >= DELTA_CHAT_STRIKES_LONG_LINE ? 2 : 1;
}

#endif
