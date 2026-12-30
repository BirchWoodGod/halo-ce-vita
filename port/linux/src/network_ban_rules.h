/*
NETWORK_BAN_RULES.H

Delta's network bans at a join, as rules alone (no network, no game), so
tools/tests/network_ban_rules_test.c tests them (chupathingyce #4131). The
services' side is puma's bans (docs/bans.md there): a host asks
GET /v1/bans/standing?account=<the joiner's verified account> with its own
device token, and the answer's "bans" are the joiner's open bans, each
{"kind", "title", "ends"}.

- play or lock, for this title or "any": the joiner is refused, as a
  banned machine (the refusal every client knows: nothing new on the
  wire);
- voice or chat: the joiner plays, muted in that;
- matchmaking: nothing here (matchmaking checks it);
- a joiner with no Delta identity (a Legacy player, an older build, a
  guest without a verified copy) is never refused for it: a ban follows a
  key, and no key is no ban;
- no answer (the services can't be reached, are slow, or have bans off:
  501 not_yet) lets the joiner in, so an outage never closes games. A ban
  that ended (its end at or before now) is no ban.

A host keeps each account's answer for NETWORK_BAN_KEEP_SECONDS, so a
player who drops and comes back is not asked about again at once.

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef NETWORK_BAN_RULES_H
#define NETWORK_BAN_RULES_H

#include <string.h>

enum
{
	/* how long a host waits for the services' answer before letting the
	joiner in (milliseconds: within Delta's handshake window) */
	NETWORK_BAN_ASK_MILLISECONDS = 3000,
	/* how long an account's answer is kept */
	NETWORK_BAN_KEEP_SECONDS = 300,
};

enum network_ban_kind
{
	NETWORK_BAN_KIND_UNKNOWN = 0,
	NETWORK_BAN_KIND_PLAY,
	NETWORK_BAN_KIND_MATCHMAKING,
	NETWORK_BAN_KIND_VOICE,
	NETWORK_BAN_KIND_CHAT,
	NETWORK_BAN_KIND_LOCK,
};

/* what a host does with a joiner */
enum
{
	NETWORK_BAN_ADMIT = 0,
	/* refused as a banned machine */
	NETWORK_BAN_REFUSE = 1 << 0,
	NETWORK_BAN_MUTE_VOICE = 1 << 1,
	NETWORK_BAN_MUTE_CHAT = 1 << 2,
};

/* the answer a host got */
enum
{
	/* the joiner has no Delta identity: never asked */
	NETWORK_BAN_ANSWER_NO_IDENTITY = 0,
	/* 200 with the joiner's bans */
	NETWORK_BAN_ANSWER_BANS,
	/* no answer in time, an error, or bans off (501): let in */
	NETWORK_BAN_ANSWER_NONE,
};

struct network_ban
{
	int kind;
	/* "any" or a title's key ("halo1", "halo2", ...) */
	char title[16];
	/* Unix seconds; 0: for good */
	unsigned long long ends;
};

static int network_ban_kind_of(char const *word)
{
	if (!word)
		return NETWORK_BAN_KIND_UNKNOWN;
	if (!strcmp(word, "play"))
		return NETWORK_BAN_KIND_PLAY;
	if (!strcmp(word, "matchmaking"))
		return NETWORK_BAN_KIND_MATCHMAKING;
	if (!strcmp(word, "voice"))
		return NETWORK_BAN_KIND_VOICE;
	if (!strcmp(word, "chat"))
		return NETWORK_BAN_KIND_CHAT;
	if (!strcmp(word, "lock"))
		return NETWORK_BAN_KIND_LOCK;
	return NETWORK_BAN_KIND_UNKNOWN;
}

/* whether a ban holds here and now: this title's or every title's, not
ended */
static int network_ban_holds(struct network_ban const *ban, char const *title, unsigned long long now)
{
	if (strcmp(ban->title, "any") && (!title || strcmp(ban->title, title)))
		return 0;
	return ban->ends == 0 || ban->ends > now;
}

/* what to do with a joiner: NETWORK_BAN_ADMIT, or NETWORK_BAN_* bits */
static int network_ban_join(int answer, struct network_ban const *bans, int count, char const *title,
	unsigned long long now)
{
	int index, result = NETWORK_BAN_ADMIT;

	if (answer != NETWORK_BAN_ANSWER_BANS)
		return NETWORK_BAN_ADMIT;
	for (index = 0; bans && index < count; index++)
	{
		if (!network_ban_holds(&bans[index], title, now))
			continue;
		switch (bans[index].kind)
		{
		case NETWORK_BAN_KIND_PLAY:
		case NETWORK_BAN_KIND_LOCK:
			result |= NETWORK_BAN_REFUSE;
			break;
		case NETWORK_BAN_KIND_VOICE:
			result |= NETWORK_BAN_MUTE_VOICE;
			break;
		case NETWORK_BAN_KIND_CHAT:
			result |= NETWORK_BAN_MUTE_CHAT;
			break;
		}
	}
	return result;
}

/* whether a kept answer (asked at asked, Unix seconds) is still good */
static int network_ban_kept(unsigned long long asked, unsigned long long now)
{
	return asked != 0 && now >= asked && now - asked < NETWORK_BAN_KEEP_SECONDS;
}

#endif
