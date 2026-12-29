/*
VOTE_RULES.H

One vote, for every vote Delta runs (docs/delta/peer.md, Votes): the
lobby's map and game vote between games (#4165), matchmaking's veto
(#4166) and the chat votes, kick, shuffle and end game (#4167). Halo 1's
postgame ballot on the Legacy vote messages (#2799) counts with the same
rules. The host keeps
the vote; players only ever send their choice.

Three kinds:

- A ballot: two to six choices dealt from a pool, and optionally Revote,
  shown after them. Each player has one vote and may change it until the
  time is up. The choice with the most votes wins; a tie goes to the later
  choice, as in Reach, so a ballot nobody voted on plays its last choice.
  Revote wins only with more votes than every choice, and only while
  revotes are left: then a fresh set is dealt and the vote runs again.
- A veto: one pick, and players vote to veto it. It passes once the share
  of the players set for it have voted (rounded up), and a fresh pick is
  dealt, up to the vetoes allowed; after the last one the pick is played.
- A yes or no vote (the chat votes): it passes once the share of the
  players set for it said yes (rounded up), and fails when the time is up
  or it can no longer pass. A player a vote is about (a kick's) is not
  counted and can't vote. Below the fewest players set for it, a vote
  doesn't start.

Who may vote is fixed when the vote starts (players who join later can join
a ballot or a veto, not a chat vote); a player who leaves takes their vote
with them. Times are in milliseconds of any clock that only goes forward,
compared so that its wrapping doesn't matter.

Dealing uses its own small random numbers from a seed the host picks, never
the game's, so a vote can't change a game's simulation.

Header only, no game dependency. C89, for every build.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef VOTE_RULES_H
#define VOTE_RULES_H

/* (room for every player slot any build has: halo_port_limits.h's 128) */
#define VOTE_RULES_MAXIMUM_VOTERS 128
/* a ballot's choices, Revote not counted (Halo 3 and Reach dealt up to 4,
OpenCE's ballot up to 6) */
#define VOTE_RULES_MAXIMUM_CHOICES 6
#define VOTE_RULES_MINIMUM_CHOICES 2
/* no vote: a player's choice before they voted, a result not reached */
#define VOTE_RULES_NONE (-1)

enum vote_rules_kind
{
	_vote_rules_ballot = 0,
	_vote_rules_veto,
	_vote_rules_yes_no
};

enum vote_rules_state
{
	/* no vote */
	_vote_rules_idle = 0,
	/* players are voting */
	_vote_rules_voting,
	/* decided: the result is shown until shown_until, then played */
	_vote_rules_decided
};

enum vote_rules_result
{
	_vote_rules_running = 0,
	/* a ballot's choice won (vote.winner), or a veto's pick stands */
	_vote_rules_winner,
	/* a ballot's Revote, or a veto that passed: deal again */
	_vote_rules_deal_again,
	/* a yes or no vote passed */
	_vote_rules_passed,
	/* a yes or no vote failed */
	_vote_rules_failed
};

/* a ballot's choice for Revote, and a veto's vote to veto */
#define VOTE_RULES_REVOTE VOTE_RULES_MAXIMUM_CHOICES
#define VOTE_RULES_VETO 0
/* a yes or no vote's choices */
#define VOTE_RULES_YES 1
#define VOTE_RULES_NO 0

struct vote_rules_settings
{
	enum vote_rules_kind kind;
	/* a ballot's choices (2 to 6) */
	int choices;
	/* how long players vote, and how long the result is shown before it is
	played, in seconds */
	int seconds;
	int shown_seconds;
	/* a ballot's revotes, a veto's vetoes */
	int deals_again;
	/* the share of the players that passes a veto or a yes or no vote, in
	percent (1 to 100) */
	int pass_percent;
	/* the fewest players a vote starts with */
	int minimum_players;
};

struct vote_rules
{
	struct vote_rules_settings settings;
	enum vote_rules_state state;
	enum vote_rules_result result;
	/* the winning choice (a ballot), else VOTE_RULES_NONE */
	int winner;
	/* revotes or vetoes used */
	int dealt_again;
	/* the player a vote is about (a kick's), else VOTE_RULES_NONE */
	int about;
	unsigned long ends;
	unsigned long shown_until;
	/* who may vote, and each one's choice (VOTE_RULES_NONE before they do) */
	unsigned char may_vote[VOTE_RULES_MAXIMUM_VOTERS];
	signed char choice[VOTE_RULES_MAXIMUM_VOTERS];
	/* a small random number state for dealing (never 0) */
	unsigned long random;
};

/* ---------- small helpers */

/* whether a clock's time is at or past another, as the clock wraps */
static inline int vote_rules_reached(unsigned long now, unsigned long when)
{
	return ((now - when) & 0xFFFFFFFFUL) < 0x80000000UL;
}

/* the next of the vote's random numbers (xorshift, 32 bits) */
static inline unsigned long vote_rules_next_random(struct vote_rules *vote)
{
	unsigned long x = vote->random & 0xFFFFFFFFUL;

	if (!x)
		x = 0x9E3779B9UL;
	x ^= (x << 13) & 0xFFFFFFFFUL;
	x ^= x >> 17;
	x ^= (x << 5) & 0xFFFFFFFFUL;
	vote->random = x & 0xFFFFFFFFUL;
	return vote->random;
}

/* the settings made sane: a ballot of 2 to 6 choices, a share from 1 to 100,
times and counts never below zero */
static inline void vote_rules_settings_clamp(struct vote_rules_settings *settings)
{
	if (settings->choices < VOTE_RULES_MINIMUM_CHOICES)
		settings->choices = VOTE_RULES_MINIMUM_CHOICES;
	if (settings->choices > VOTE_RULES_MAXIMUM_CHOICES)
		settings->choices = VOTE_RULES_MAXIMUM_CHOICES;
	if (settings->kind != _vote_rules_ballot)
		settings->choices = 1;
	if (settings->seconds < 1)
		settings->seconds = 1;
	if (settings->shown_seconds < 0)
		settings->shown_seconds = 0;
	if (settings->deals_again < 0)
		settings->deals_again = 0;
	if (settings->kind == _vote_rules_yes_no)
		settings->deals_again = 0;
	if (settings->pass_percent < 1)
		settings->pass_percent = 1;
	if (settings->pass_percent > 100)
		settings->pass_percent = 100;
	if (settings->minimum_players < 1)
		settings->minimum_players = 1;
}

/* how many may vote */
static inline int vote_rules_voters(struct vote_rules const *vote)
{
	int index;
	int count = 0;

	for (index = 0; index < VOTE_RULES_MAXIMUM_VOTERS; index++)
		count += vote->may_vote[index] ? 1 : 0;
	return count;
}

/* how many voted for a choice */
static inline int vote_rules_count(struct vote_rules const *vote, int choice)
{
	int index;
	int count = 0;

	for (index = 0; index < VOTE_RULES_MAXIMUM_VOTERS; index++)
		count += vote->may_vote[index] && vote->choice[index] == choice ? 1 : 0;
	return count;
}

/* the votes a veto or a yes or no vote needs to pass: the share of the
players, rounded up, and at least one */
static inline int vote_rules_needed(struct vote_rules const *vote)
{
	int voters = vote_rules_voters(vote);
	int needed = (voters * vote->settings.pass_percent + 99) / 100;

	return needed < 1 ? 1 : needed;
}

/* ---------- dealing */

/* choices dealt from a pool of pool_count entries into dealt (up to count
of them, each a pool index): different entries where the pool has enough,
never the entry avoid (the one just played; VOTE_RULES_NONE for none) unless
the pool has nothing else, and none of the previous deal's (the set a revote
replaces; previous_count 0 for none) while enough others are left. How many
were dealt */
static inline int vote_rules_deal(
	struct vote_rules *vote,
	int pool_count,
	int avoid,
	int const *previous,
	int previous_count,
	int *dealt,
	int count)
{
	int dealt_count = 0;
	int pass;

	if (pool_count <= 0 || count <= 0)
		return 0;
	/* (pass 0 keeps off the one played and the last deal, pass 1 off the
	one played alone, pass 2 takes anything not dealt yet) */
	for (pass = 0; pass < 3 && dealt_count < count; pass++)
	{
		int left = 0;
		int entry;

		for (entry = 0; entry < pool_count; entry++)
		{
			int taken = 0;
			int index;

			for (index = 0; index < dealt_count; index++)
				taken |= dealt[index] == entry;
			if (pass < 2 && entry == avoid)
				taken = 1;
			for (index = 0; pass == 0 && index < previous_count; index++)
				taken |= previous[index] == entry;
			left += taken ? 0 : 1;
		}
		while (left > 0 && dealt_count < count)
		{
			int pick = (int)(vote_rules_next_random(vote) % (unsigned long)left);

			for (entry = 0; entry < pool_count; entry++)
			{
				int taken = 0;
				int index;

				for (index = 0; index < dealt_count; index++)
					taken |= dealt[index] == entry;
				if (pass < 2 && entry == avoid)
					taken = 1;
				for (index = 0; pass == 0 && index < previous_count; index++)
					taken |= previous[index] == entry;
				if (taken)
					continue;
				if (pick-- == 0)
				{
					dealt[dealt_count++] = entry;
					left--;
					break;
				}
			}
		}
	}
	return dealt_count;
}

/* ---------- the vote */

/* a vote started at now with these players (may_vote[slot] nonzero for each
who may vote) and the dealing seed; about, the player a yes or no vote is
about (VOTE_RULES_NONE for none). FALSE, and no vote, when fewer players than
the settings' fewest may vote */
static inline int vote_rules_start(
	struct vote_rules *vote,
	struct vote_rules_settings const *settings,
	unsigned char const *may_vote,
	int about,
	unsigned long seed,
	unsigned long now)
{
	int index;

	vote->settings = *settings;
	vote_rules_settings_clamp(&vote->settings);
	vote->state = _vote_rules_idle;
	vote->result = _vote_rules_running;
	vote->winner = VOTE_RULES_NONE;
	vote->dealt_again = 0;
	vote->about = about >= 0 && about < VOTE_RULES_MAXIMUM_VOTERS ? about : VOTE_RULES_NONE;
	vote->random = seed & 0xFFFFFFFFUL;
	for (index = 0; index < VOTE_RULES_MAXIMUM_VOTERS; index++)
	{
		vote->may_vote[index] = may_vote[index] && index != vote->about ? 1 : 0;
		vote->choice[index] = VOTE_RULES_NONE;
	}
	if (vote_rules_voters(vote) < vote->settings.minimum_players)
		return 0;
	vote->state = _vote_rules_voting;
	vote->ends = (now + (unsigned long)vote->settings.seconds * 1000UL) & 0xFFFFFFFFUL;
	return 1;
}

/* the vote again after a deal again (a revote or a passed veto): the same
players, every choice forgotten, the time from now */
static inline void vote_rules_restart(struct vote_rules *vote, unsigned long now)
{
	int index;

	for (index = 0; index < VOTE_RULES_MAXIMUM_VOTERS; index++)
		vote->choice[index] = VOTE_RULES_NONE;
	vote->dealt_again++;
	vote->state = _vote_rules_voting;
	vote->result = _vote_rules_running;
	vote->winner = VOTE_RULES_NONE;
	vote->ends = (now + (unsigned long)vote->settings.seconds * 1000UL) & 0xFFFFFFFFUL;
}

/* whether a choice is one this vote takes */
static inline int vote_rules_choice_valid(struct vote_rules const *vote, int choice)
{
	switch (vote->settings.kind)
	{
	case _vote_rules_ballot:
		return (choice >= 0 && choice < vote->settings.choices) ||
			(choice == VOTE_RULES_REVOTE && vote->dealt_again < vote->settings.deals_again);
	case _vote_rules_veto:
		return choice == VOTE_RULES_VETO && vote->dealt_again < vote->settings.deals_again;
	case _vote_rules_yes_no:
		return choice == VOTE_RULES_YES || choice == VOTE_RULES_NO;
	}
	return 0;
}

/* decided at now: the result shown until shown_seconds from now */
static inline void vote_rules_decide(
	struct vote_rules *vote,
	enum vote_rules_result result,
	int winner,
	unsigned long now)
{
	vote->state = _vote_rules_decided;
	vote->result = result;
	vote->winner = winner;
	vote->shown_until = (now + (unsigned long)vote->settings.shown_seconds * 1000UL) & 0xFFFFFFFFUL;
}

/* what the vote is now: a veto or a yes or no vote passes as soon as enough
voted; a yes or no vote fails as soon as it can't pass; everything else is
counted when the time is up. The vote stays decided until its caller starts
another or deals again */
static inline enum vote_rules_result vote_rules_update(struct vote_rules *vote, unsigned long now)
{
	if (vote->state != _vote_rules_voting)
		return vote->state == _vote_rules_decided ? vote->result : _vote_rules_running;
	switch (vote->settings.kind)
	{
	case _vote_rules_ballot:
		if (vote_rules_reached(now, vote->ends))
		{
			int best = VOTE_RULES_NONE;
			int best_count = -1;
			int choice;
			int revotes = vote->dealt_again < vote->settings.deals_again ?
				vote_rules_count(vote, VOTE_RULES_REVOTE) : 0;

			/* (the later of a tie: >=) */
			for (choice = 0; choice < vote->settings.choices; choice++)
			{
				int count = vote_rules_count(vote, choice);

				if (count >= best_count)
				{
					best = choice;
					best_count = count;
				}
			}
			if (revotes > best_count)
				vote_rules_decide(vote, _vote_rules_deal_again, VOTE_RULES_NONE, now);
			else
				vote_rules_decide(vote, _vote_rules_winner, best, now);
		}
		break;
	case _vote_rules_veto:
		if (vote->dealt_again < vote->settings.deals_again &&
			vote_rules_count(vote, VOTE_RULES_VETO) >= vote_rules_needed(vote))
		{
			vote_rules_decide(vote, _vote_rules_deal_again, VOTE_RULES_NONE, now);
		}
		else if (vote_rules_reached(now, vote->ends) || vote->dealt_again >= vote->settings.deals_again)
		{
			vote_rules_decide(vote, _vote_rules_winner, 0, now);
		}
		break;
	case _vote_rules_yes_no:
		{
			int needed = vote_rules_needed(vote);
			int yes = vote_rules_count(vote, VOTE_RULES_YES);
			int no = vote_rules_count(vote, VOTE_RULES_NO);

			if (yes >= needed)
				vote_rules_decide(vote, _vote_rules_passed, VOTE_RULES_NONE, now);
			else if (vote_rules_voters(vote) - no < needed || vote_rules_reached(now, vote->ends))
				vote_rules_decide(vote, _vote_rules_failed, VOTE_RULES_NONE, now);
		}
		break;
	}
	return vote->state == _vote_rules_decided ? vote->result : _vote_rules_running;
}

/* a player's choice (their vote changed if they had one): FALSE when the
vote isn't running, they may not vote, or the choice is none of this vote's */
static inline int vote_rules_cast(struct vote_rules *vote, int slot, int choice)
{
	if (vote->state != _vote_rules_voting || slot < 0 || slot >= VOTE_RULES_MAXIMUM_VOTERS ||
		!vote->may_vote[slot] || !vote_rules_choice_valid(vote, choice))
	{
		return 0;
	}
	vote->choice[slot] = (signed char)choice;
	return 1;
}

/* a player who joined while a ballot or a veto runs: they may vote. A chat
vote's players are the ones it started with. FALSE when they may not */
static inline int vote_rules_join(struct vote_rules *vote, int slot)
{
	if (vote->state != _vote_rules_voting || slot < 0 || slot >= VOTE_RULES_MAXIMUM_VOTERS ||
		vote->settings.kind == _vote_rules_yes_no || slot == vote->about)
	{
		return 0;
	}
	vote->may_vote[slot] = 1;
	vote->choice[slot] = VOTE_RULES_NONE;
	return 1;
}

/* a player who left: their vote goes with them. TRUE when they were the one
a chat vote was about (the caller ends that vote: there's no one to kick) */
static inline int vote_rules_leave(struct vote_rules *vote, int slot)
{
	if (slot < 0 || slot >= VOTE_RULES_MAXIMUM_VOTERS)
		return 0;
	vote->may_vote[slot] = 0;
	vote->choice[slot] = VOTE_RULES_NONE;
	return vote->state == _vote_rules_voting && slot == vote->about;
}

/* whether the decided result has been shown long enough to play it */
static inline int vote_rules_shown(struct vote_rules const *vote, unsigned long now)
{
	return vote->state == _vote_rules_decided && vote_rules_reached(now, vote->shown_until);
}

/* the seconds left to vote (rounded up), 0 when the vote isn't running */
static inline int vote_rules_seconds_left(struct vote_rules const *vote, unsigned long now)
{
	unsigned long left;

	if (vote->state != _vote_rules_voting || vote_rules_reached(now, vote->ends))
		return 0;
	left = (vote->ends - now) & 0xFFFFFFFFUL;
	return (int)((left + 999UL) / 1000UL);
}

/* no vote */
static inline void vote_rules_stop(struct vote_rules *vote)
{
	vote->state = _vote_rules_idle;
	vote->result = _vote_rules_running;
	vote->winner = VOTE_RULES_NONE;
}

#endif
