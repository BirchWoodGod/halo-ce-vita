/*
PARTY_VOICE_RULES.H

Party voice outside a game (#4200): the rules, kept apart from the sockets
so a test can hold them. Members of a Delta party talk to each other peer
to peer, each pair on its own link: straight to each other first, through
our relay when the pair can't reach each other. Nothing here sends
anything; the mesh that uses these rules comes later, behind
audio.party_voice (off unless the player turns it on).

- Every member links to every other member who listens (a full mesh: a
  party is small).
- A pair tries the direct way first; with no answer within
  PARTY_VOICE_DIRECT_WAIT, or when either side says its network can't take
  a direct link, that pair goes through the relay. A relayed pair tries
  direct again after PARTY_VOICE_RETRY_DIRECT.
- While every member who talks is in the same Delta game as this player,
  that game's PARTY channel carries them (its host relays it), so party
  voice pauses: never the same voice twice.
- Big parties: past PARTY_VOICE_FULL_RATE_MEMBERS the bitrate steps down
  and at most PARTY_VOICE_BIG_TALKERS talk at once, so a talker's upload
  stays under PARTY_VOICE_UPLOAD_BUDGET.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef PARTY_VOICE_RULES_H
#define PARTY_VOICE_RULES_H

enum
{
	/* a party's most members (Halo 2's squad) */
	PARTY_VOICE_MEMBERS = 16,
	/* milliseconds a pair waits for the direct way before the relay */
	PARTY_VOICE_DIRECT_WAIT = 3000,
	/* a relayed pair tries the direct way again this often */
	PARTY_VOICE_RETRY_DIRECT = 60000,
	/* the bitrates (kbit/s): up to this many members the full one */
	PARTY_VOICE_FULL_RATE_MEMBERS = 6,
	PARTY_VOICE_FULL_KBPS = 24,
	PARTY_VOICE_BIG_KBPS = 16,
	PARTY_VOICE_LOWEST_KBPS = 8,
	/* talkers at once in a big party */
	PARTY_VOICE_BIG_TALKERS = 4,
	/* a talker's upload for party voice, at most (kbit/s) */
	PARTY_VOICE_UPLOAD_BUDGET = 400,
};

/* how a pair's link stands */
enum
{
	_party_voice_link_none = 0,
	_party_voice_link_trying_direct,
	_party_voice_link_direct,
	_party_voice_link_relayed,
};

/* the link a pair goes on next, from how it stands: whether the direct
way answered, how long it has tried (ms), whether either side can't take a
direct link (strict), how long it has been relayed (ms) */
static inline int
party_voice_link_next(
	int state,
	int answered,
	unsigned long trying,
	int strict,
	unsigned long relayed)
{
	switch (state)
	{
	case _party_voice_link_none:
		return strict ? _party_voice_link_relayed : _party_voice_link_trying_direct;
	case _party_voice_link_trying_direct:
		if (answered)
			return _party_voice_link_direct;
		return strict || trying >= PARTY_VOICE_DIRECT_WAIT ? _party_voice_link_relayed : _party_voice_link_trying_direct;
	case _party_voice_link_relayed:
		return !strict && relayed >= PARTY_VOICE_RETRY_DIRECT ? _party_voice_link_trying_direct : _party_voice_link_relayed;
	default:
		return state;
	}
}

/* whether member a links to member b: two members of the party, not the
same one, b listening */
static inline int
party_voice_links(
	int a,
	int b,
	int members,
	int b_listens)
{
	return members > 1 && members <= PARTY_VOICE_MEMBERS && a >= 0 && b >= 0 && a < members && b < members &&
		a != b && b_listens;
}

/* whether party voice pauses: every member who talks (talkers of them) is
in this player's Delta game (in_game of them), whose host relays PARTY */
static inline int
party_voice_paused(
	int talkers,
	int in_game,
	int host_relays_party)
{
	return host_relays_party && talkers > 0 && in_game >= talkers;
}

/* the bitrate (kbit/s) a talker sends at to listeners of them: the full
one in a small party, a lower step in a big one, and lower still while the
upload budget would be passed (never under PARTY_VOICE_LOWEST_KBPS) */
static inline int
party_voice_kbps(
	int members,
	int listeners)
{
	int kbps = members > PARTY_VOICE_FULL_RATE_MEMBERS ? PARTY_VOICE_BIG_KBPS : PARTY_VOICE_FULL_KBPS;

	if (listeners <= 0)
		return 0;
	while (kbps > PARTY_VOICE_LOWEST_KBPS && kbps * listeners > PARTY_VOICE_UPLOAD_BUDGET)
		kbps -= 4;
	return kbps;
}

/* the most members who talk at once */
static inline int
party_voice_talkers_most(
	int members)
{
	return members > PARTY_VOICE_FULL_RATE_MEMBERS ? PARTY_VOICE_BIG_TALKERS : members;
}

#endif
