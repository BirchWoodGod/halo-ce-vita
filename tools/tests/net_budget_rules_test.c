/* tools/test_net_budget_rules.py's program: port/linux/game/
net_budget_rules.h, checked; prints "ok" or the failures. */

#include <stdio.h>

#include "net_budget_rules.h"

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
	long samples[8] = { 900, 100, 400, 300, 200, 500, 10000, 600 };
	long one[1] = { 7 };
	long budget;
	int round;

	/* (8 samples: 2 off each end, the mean of 300 400 500 600) */
	CHECK(net_budget_trimmed_mean(samples, 8) == 450);
	CHECK(net_budget_trimmed_mean(one, 1) == 7);
	CHECK(net_budget_trimmed_mean(samples, 3) == 466);
	CHECK(net_budget_trimmed_mean(samples, 0) == 0);
	/* (the estimate: the lower of the peak and smoothed less 20480, at least 51200) */
	CHECK(net_budget_estimate(0, 500000) == -1);
	CHECK(net_budget_estimate(300000, 500000) == 300000);
	CHECK(net_budget_estimate(600000, 500000) == 500000 - 20480);
	CHECK(net_budget_estimate(30000, 500000) == 51200);
	/* (Halo 2's thresholds: 2 players 23552, 4 players 39936, 16 players 309248) */
	CHECK(net_budget_player_threshold(1) == 0);
	CHECK(net_budget_player_threshold(2) == 23552);
	CHECK(net_budget_player_threshold(4) == 39936);
	CHECK(net_budget_player_threshold(16) == 15 * 17408 + 15360);
	CHECK(net_budget_player_limit(-1) == 16);
	CHECK(net_budget_player_limit(51200) == 5);
	CHECK(net_budget_player_limit(1000000) == 16);
	CHECK(net_budget_player_limit(10) == 1);
	/* (backoff past a tenth lost; growth toward the cap, at most 3072 a round) */
	CHECK(net_budget_update(100000, 0.2f, 0) == 80000);
	CHECK(net_budget_update(100000, 0.0f, 0) == 100000 + 3072);
	CHECK(net_budget_update(122000, 0.0f, 0) == 122000 + 176);
	CHECK(net_budget_update(122880, 0.0f, 0) == 122880);
	CHECK(net_budget_update(11000, 0.5f, 1) == 10240);
	for (budget = 30720, round = 0; round < 400; round++)
		budget = net_budget_update(budget, 0.0f, 1);
	CHECK(budget <= 512000 && budget > 500000);
	if (!failures)
		printf("ok\n");
	return failures != 0;
}
