/*
NETWORK_BAN_WORDS.H

What a banned player of ours is told when a game keeps them out
(chupathingyce #4132), from the services' answer to GET /v1/bans/me (puma's
docs/bans.md: each ban's kind, title, ends, permanent, reason, code,
can_appeal, appeal_from and appeal). Words alone, no game, so
tools/tests/network_ban_words_test.c tests them; the Delta Guide's ban
card shows them for every title, and Halo 2's own error dialog takes the
same lines. A Legacy client keeps the plain refusal it already knows.

- the kind: "Banned from Delta games", "Banned from matchmaking", "Voice
  muted", "Chat muted", "Profile locked";
- the end: "For good", or "Ends in" days, hours or minutes (rounded up);
- the appeal: "Appeal at chupathingy.org with code ABCD-EFGH" when the
  player can appeal now; "You can appeal in N days" when not yet (a
  permanent ban's 30 days); "Your appeal A-12 is waiting" once made; an
  answered appeal shows its answer instead (not here).

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef NETWORK_BAN_WORDS_H
#define NETWORK_BAN_WORDS_H

#include <stdio.h>
#include <string.h>

#define NETWORK_BAN_APPEAL_SITE "chupathingy.org"

static char const *network_ban_words_kind(char const *kind)
{
	if (kind && !strcmp(kind, "play"))
		return "Banned from Delta games";
	if (kind && !strcmp(kind, "matchmaking"))
		return "Banned from matchmaking";
	if (kind && !strcmp(kind, "voice"))
		return "Voice muted";
	if (kind && !strcmp(kind, "chat"))
		return "Chat muted";
	if (kind && !strcmp(kind, "lock"))
		return "Profile locked";
	return "Banned";
}

/* a time to come, from now (seconds), in its largest whole unit, rounded
up: "3 days", "1 hour", "12 minutes" */
static void network_ban_words_wait(char *text, int size, unsigned long long seconds)
{
	unsigned long long count;
	char const *unit;

	if (seconds >= 86400ULL)
	{
		count = (seconds + 86399ULL) / 86400ULL;
		unit = "day";
	}
	else if (seconds >= 3600ULL)
	{
		count = (seconds + 3599ULL) / 3600ULL;
		unit = "hour";
	}
	else
	{
		count = (seconds + 59ULL) / 60ULL;
		if (count == 0)
			count = 1;
		unit = "minute";
	}
	snprintf(text, (size_t)size, "%llu %s%s", count, unit, count == 1 ? "" : "s");
}

static void network_ban_words_end(char *text, int size, int permanent, unsigned long long ends,
	unsigned long long now)
{
	char wait[32];

	if (permanent || ends == 0)
	{
		snprintf(text, (size_t)size, "For good");
		return;
	}
	network_ban_words_wait(wait, sizeof(wait), ends > now ? ends - now : 0);
	snprintf(text, (size_t)size, "Ends in %s", wait);
}

/* appeal: the ticket of an appeal made ("A-12"), or empty or NULL for none */
static void network_ban_words_appeal(char *text, int size, char const *code, int can_appeal,
	unsigned long long appeal_from, char const *appeal, unsigned long long now)
{
	char wait[32];

	if (appeal && appeal[0])
		snprintf(text, (size_t)size, "Your appeal %s is waiting", appeal);
	else if (can_appeal)
		snprintf(text, (size_t)size, "Appeal at %s with code %s", NETWORK_BAN_APPEAL_SITE, code ? code : "");
	else if (appeal_from > now)
	{
		network_ban_words_wait(wait, sizeof(wait), appeal_from - now);
		snprintf(text, (size_t)size, "You can appeal in %s", wait);
	}
	else
		text[0] = 0;
}

#endif
