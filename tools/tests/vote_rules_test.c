/* vote_rules.h's votes (tools/test_vote_rules.py): each scenario named on
the command line is run, and prints "ok" or what went wrong */

#include <stdio.h>
#include <string.h>

#include "vote_rules.h"

static int failed;

#define CHECK(condition) \
	do { if (!(condition)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); failed = 1; } } while (0)

static unsigned char everyone[VOTE_RULES_MAXIMUM_VOTERS];

static void players(int count)
{
	int index;

	memset(everyone, 0, sizeof(everyone));
	for (index = 0; index < count; index++)
		everyone[index] = 1;
}

static struct vote_rules_settings settings(enum vote_rules_kind kind, int choices, int deals_again, int percent)
{
	struct vote_rules_settings made;

	memset(&made, 0, sizeof(made));
	made.kind = kind;
	made.choices = choices;
	made.seconds = 15;
	made.shown_seconds = 4;
	made.deals_again = deals_again;
	made.pass_percent = percent;
	made.minimum_players = 2;
	return made;
}

static void ballot_most_votes_win(void)
{
	struct vote_rules vote;
	struct vote_rules_settings set = settings(_vote_rules_ballot, 4, 0, 50);

	players(5);
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 1000));
	CHECK(vote_rules_cast(&vote, 0, 1));
	CHECK(vote_rules_cast(&vote, 1, 1));
	CHECK(vote_rules_cast(&vote, 2, 3));
	CHECK(vote_rules_update(&vote, 15999) == _vote_rules_running);
	CHECK(vote_rules_seconds_left(&vote, 15001) == 1);
	CHECK(vote_rules_update(&vote, 16000) == _vote_rules_winner);
	CHECK(vote.winner == 1);
	/* (shown 4 seconds, then played) */
	CHECK(!vote_rules_shown(&vote, 19999));
	CHECK(vote_rules_shown(&vote, 20000));
	/* (no more votes once decided) */
	CHECK(!vote_rules_cast(&vote, 3, 2));
}

static void ballot_tie_goes_to_the_later_choice(void)
{
	struct vote_rules vote;
	struct vote_rules_settings set = settings(_vote_rules_ballot, 3, 0, 50);

	players(4);
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote_rules_cast(&vote, 0, 0));
	CHECK(vote_rules_cast(&vote, 1, 2));
	CHECK(vote_rules_update(&vote, 15000) == _vote_rules_winner);
	CHECK(vote.winner == 2);
	/* (nobody voted: every choice ties, the last plays) */
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote_rules_update(&vote, 15000) == _vote_rules_winner);
	CHECK(vote.winner == 2);
}

static void ballot_vote_changed_and_left(void)
{
	struct vote_rules vote;
	struct vote_rules_settings set = settings(_vote_rules_ballot, 2, 0, 50);

	players(3);
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote_rules_cast(&vote, 0, 0));
	CHECK(vote_rules_cast(&vote, 1, 0));
	CHECK(vote_rules_cast(&vote, 1, 1));
	CHECK(vote_rules_count(&vote, 0) == 1 && vote_rules_count(&vote, 1) == 1);
	/* (the one who voted 0 left: 1 wins alone) */
	CHECK(!vote_rules_leave(&vote, 0));
	CHECK(vote_rules_update(&vote, 15000) == _vote_rules_winner);
	CHECK(vote.winner == 1);
	/* (a choice past the ballot's, and Revote with none allowed, refused) */
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(!vote_rules_cast(&vote, 0, 2));
	CHECK(!vote_rules_cast(&vote, 0, VOTE_RULES_REVOTE));
	CHECK(!vote_rules_cast(&vote, 5, 0));
	/* (a player who joins a ballot votes) */
	CHECK(vote_rules_join(&vote, 5));
	CHECK(vote_rules_cast(&vote, 5, 0));
}

static void ballot_revote(void)
{
	struct vote_rules vote;
	struct vote_rules_settings set = settings(_vote_rules_ballot, 3, 1, 50);

	players(4);
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote_rules_cast(&vote, 0, VOTE_RULES_REVOTE));
	CHECK(vote_rules_cast(&vote, 1, VOTE_RULES_REVOTE));
	CHECK(vote_rules_cast(&vote, 2, 1));
	CHECK(vote_rules_update(&vote, 15000) == _vote_rules_deal_again);
	vote_rules_restart(&vote, 15000);
	CHECK(vote.dealt_again == 1 && vote_rules_count(&vote, VOTE_RULES_REVOTE) == 0);
	/* (no revote left) */
	CHECK(!vote_rules_cast(&vote, 0, VOTE_RULES_REVOTE));
	CHECK(vote_rules_cast(&vote, 0, 0));
	CHECK(vote_rules_update(&vote, 29999) == _vote_rules_running);
	CHECK(vote_rules_update(&vote, 30000) == _vote_rules_winner);
	CHECK(vote.winner == 0);
	/* (Revote tied with a choice: the choice plays) */
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote_rules_cast(&vote, 0, VOTE_RULES_REVOTE));
	CHECK(vote_rules_cast(&vote, 1, 2));
	CHECK(vote_rules_update(&vote, 15000) == _vote_rules_winner);
	CHECK(vote.winner == 2);
}

static void veto_passes_at_the_share(void)
{
	struct vote_rules vote;
	struct vote_rules_settings set = settings(_vote_rules_veto, 1, 2, 50);

	/* (8 players, half: 4 vetoes) */
	players(8);
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote_rules_needed(&vote) == 4);
	CHECK(vote_rules_cast(&vote, 0, VOTE_RULES_VETO));
	CHECK(vote_rules_cast(&vote, 1, VOTE_RULES_VETO));
	CHECK(vote_rules_cast(&vote, 2, VOTE_RULES_VETO));
	CHECK(vote_rules_update(&vote, 100) == _vote_rules_running);
	CHECK(vote_rules_cast(&vote, 3, VOTE_RULES_VETO));
	CHECK(vote_rules_update(&vote, 200) == _vote_rules_deal_again);
	vote_rules_restart(&vote, 200);
	/* (a second veto, nobody: the pick stands when the time is up) */
	CHECK(vote_rules_update(&vote, 15199) == _vote_rules_running);
	CHECK(vote_rules_update(&vote, 15200) == _vote_rules_winner);
	/* (7 players, half rounded up: 4) */
	players(7);
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote_rules_needed(&vote) == 4);
}

static void veto_after_the_last_one_plays(void)
{
	struct vote_rules vote;
	struct vote_rules_settings set = settings(_vote_rules_veto, 1, 1, 50);

	players(2);
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote_rules_cast(&vote, 0, VOTE_RULES_VETO));
	CHECK(vote_rules_update(&vote, 10) == _vote_rules_deal_again);
	vote_rules_restart(&vote, 10);
	/* (no veto left: the new pick is shown and played at once) */
	CHECK(!vote_rules_cast(&vote, 1, VOTE_RULES_VETO));
	CHECK(vote_rules_update(&vote, 11) == _vote_rules_winner);
	/* (a playlist with vetoes off never takes one) */
	set.deals_again = 0;
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(!vote_rules_cast(&vote, 0, VOTE_RULES_VETO));
}

static void kick_passes_and_target_cant_vote(void)
{
	struct vote_rules vote;
	struct vote_rules_settings set = settings(_vote_rules_yes_no, 1, 0, 60);

	/* (5 players, one is the target: 4 vote, 60% is 3) */
	players(5);
	CHECK(vote_rules_start(&vote, &set, everyone, 4, 7, 0));
	CHECK(vote_rules_voters(&vote) == 4 && vote_rules_needed(&vote) == 3);
	CHECK(!vote_rules_cast(&vote, 4, VOTE_RULES_NO));
	CHECK(vote_rules_cast(&vote, 0, VOTE_RULES_YES));
	CHECK(vote_rules_cast(&vote, 1, VOTE_RULES_YES));
	CHECK(vote_rules_update(&vote, 10) == _vote_rules_running);
	CHECK(vote_rules_cast(&vote, 2, VOTE_RULES_YES));
	CHECK(vote_rules_update(&vote, 20) == _vote_rules_passed);
	/* (players who join don't vote on a chat vote) */
	CHECK(vote_rules_start(&vote, &set, everyone, 4, 7, 0));
	CHECK(!vote_rules_join(&vote, 9));
	/* (the target leaves: the caller ends the vote) */
	CHECK(vote_rules_leave(&vote, 4));
}

static void yes_no_fails(void)
{
	struct vote_rules vote;
	struct vote_rules_settings set = settings(_vote_rules_yes_no, 1, 0, 60);

	players(4);
	/* (60% of 4 is 3: two no's and it can't pass) */
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote_rules_cast(&vote, 0, VOTE_RULES_NO));
	CHECK(vote_rules_update(&vote, 10) == _vote_rules_running);
	CHECK(vote_rules_cast(&vote, 1, VOTE_RULES_NO));
	CHECK(vote_rules_update(&vote, 20) == _vote_rules_failed);
	/* (too few yes when the time is up) */
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote_rules_cast(&vote, 0, VOTE_RULES_YES));
	CHECK(vote_rules_update(&vote, 15000) == _vote_rules_failed);
	/* (below the fewest players, no vote) */
	players(1);
	CHECK(!vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote.state == _vote_rules_idle);
}

static void clock_wraps(void)
{
	struct vote_rules vote;
	struct vote_rules_settings set = settings(_vote_rules_ballot, 2, 0, 50);
	unsigned long start = 0xFFFFF000UL;

	players(2);
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, start));
	CHECK(vote_rules_update(&vote, (start + 14999UL) & 0xFFFFFFFFUL) == _vote_rules_running);
	CHECK(vote_rules_seconds_left(&vote, start) == 15);
	CHECK(vote_rules_update(&vote, (start + 15000UL) & 0xFFFFFFFFUL) == _vote_rules_winner);
}

static void deal_different_and_fresh(void)
{
	struct vote_rules vote;
	struct vote_rules_settings set = settings(_vote_rules_ballot, 4, 1, 50);
	int dealt[VOTE_RULES_MAXIMUM_CHOICES];
	int again[VOTE_RULES_MAXIMUM_CHOICES];
	int count;
	int index;
	int other;

	players(2);
	vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 12345, 0);
	/* (10 entries, 5 just played: four different ones, never 5) */
	count = vote_rules_deal(&vote, 10, 5, NULL, 0, dealt, 4);
	CHECK(count == 4);
	for (index = 0; index < count; index++)
	{
		CHECK(dealt[index] >= 0 && dealt[index] < 10 && dealt[index] != 5);
		for (other = 0; other < index; other++)
			CHECK(dealt[index] != dealt[other]);
	}
	/* (a revote's set: none of the last set while 5 others are left) */
	count = vote_rules_deal(&vote, 10, 5, dealt, 4, again, 4);
	CHECK(count == 4);
	for (index = 0; index < count; index++)
	{
		CHECK(again[index] != 5);
		for (other = 0; other < 4; other++)
			CHECK(again[index] != dealt[other]);
	}
	/* (a pool of 3 for 4 choices: 3, the one played among them last) */
	count = vote_rules_deal(&vote, 3, 1, NULL, 0, dealt, 4);
	CHECK(count == 3);
	CHECK(dealt[2] == 1);
	/* (the same seed, the same deal) */
	vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 99, 0);
	vote_rules_deal(&vote, 50, VOTE_RULES_NONE, NULL, 0, dealt, 4);
	vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 99, 0);
	vote_rules_deal(&vote, 50, VOTE_RULES_NONE, NULL, 0, again, 4);
	CHECK(!memcmp(dealt, again, sizeof(int) * 4));
	/* (no pool, nothing) */
	CHECK(vote_rules_deal(&vote, 0, VOTE_RULES_NONE, NULL, 0, dealt, 4) == 0);
}

static void settings_clamped(void)
{
	struct vote_rules vote;
	struct vote_rules_settings set = settings(_vote_rules_ballot, 9, -1, 400);

	set.seconds = 0;
	players(2);
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote.settings.choices == VOTE_RULES_MAXIMUM_CHOICES);
	CHECK(vote.settings.deals_again == 0 && vote.settings.pass_percent == 100 && vote.settings.seconds == 1);
	set = settings(_vote_rules_yes_no, 4, 3, 0);
	CHECK(vote_rules_start(&vote, &set, everyone, VOTE_RULES_NONE, 7, 0));
	CHECK(vote.settings.choices == 1 && vote.settings.deals_again == 0 && vote.settings.pass_percent == 1);
}

static struct
{
	char const *name;
	void (*run)(void);
} const scenarios[] =
{
	{ "ballot_most_votes_win", ballot_most_votes_win },
	{ "ballot_tie_goes_to_the_later_choice", ballot_tie_goes_to_the_later_choice },
	{ "ballot_vote_changed_and_left", ballot_vote_changed_and_left },
	{ "ballot_revote", ballot_revote },
	{ "veto_passes_at_the_share", veto_passes_at_the_share },
	{ "veto_after_the_last_one_plays", veto_after_the_last_one_plays },
	{ "kick_passes_and_target_cant_vote", kick_passes_and_target_cant_vote },
	{ "yes_no_fails", yes_no_fails },
	{ "clock_wraps", clock_wraps },
	{ "deal_different_and_fresh", deal_different_and_fresh },
	{ "settings_clamped", settings_clamped },
};

int main(int argc, char **argv)
{
	int argument;

	for (argument = 1; argument < argc; argument++)
	{
		size_t index;
		int found = 0;

		for (index = 0; index < sizeof(scenarios) / sizeof(scenarios[0]); index++)
		{
			if (!strcmp(argv[argument], scenarios[index].name))
			{
				scenarios[index].run();
				found = 1;
			}
		}
		if (!found)
		{
			printf("no scenario %s\n", argv[argument]);
			failed = 1;
		}
	}
	if (!failed)
		printf("ok\n");
	return failed;
}
