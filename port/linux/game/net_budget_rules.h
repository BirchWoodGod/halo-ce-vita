/*
NET_BUDGET_RULES.H

One bandwidth and relevance module for every title (chupathingyce #4227),
its rules alone, so tools/tests/net_budget_rules_test.c tests them. Halo 2
(and Halo 3 after it, and Halo 1 on Delta) take one link budget from here.
Legacy Halo 1 keeps its wire as it is. Halo 2's own pieces, from Kirk's
Halo 2 decomp, with its tuning (src/network_tuning_defaults.cpp,
network_configuration_set_defaults and the observer's defaults):

- net_budget_trimmed_mean: src/network_bandwidth_estimate.cpp
  samples_trimmed_mean, a quarter off each end of the sorted samples;
- net_budget_estimate: bandwidth_estimate_recalculate's start, the lower
  of the peak and the smoothed rate less the 20480 reserve, no lower than
  51200 (bits a second);
- net_budget_player_limit: the most players a rate supports, by
  player_bandwidth_thresholds (16 with no estimate);
- net_budget_update: the observer's backoff and growth: past a tenth of
  packets lost, the budget falls to 0.8 of itself; else it grows by a
  fifth of the room to the cap, at most 3072 bits a second a round,
  between 10240 and the cap (122880 unmeasured, 512000 measured).

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef NET_BUDGET_RULES_H
#define NET_BUDGET_RULES_H

enum
{
	NET_BUDGET_MOST_SAMPLES = 128,
	NET_BUDGET_RESERVE = 20480,
	NET_BUDGET_MINIMUM_ESTIMATE = 51200,
	NET_BUDGET_MINIMUM = 10240,
	NET_BUDGET_UNMEASURED_CAP = 122880,
	NET_BUDGET_MEASURED_CAP = 512000,
	NET_BUDGET_MOST_GROWTH = 3072,
	NET_BUDGET_PLAYERS = 16,
};

#define NET_BUDGET_TRIM 0.25f
#define NET_BUDGET_BACKOFF_LOSS 0.1f
#define NET_BUDGET_BACKOFF_SCALE 0.8f
#define NET_BUDGET_GROWTH 0.2f

/* samples' mean with NET_BUDGET_TRIM of them off each end (count 1 to
NET_BUDGET_MOST_SAMPLES; at least one left) */
static long net_budget_trimmed_mean(long const *samples, int count)
{
	long sorted[NET_BUDGET_MOST_SAMPLES];
	long long total = 0;
	int trim, index, at, used;

	if (count <= 0)
		return 0;
	if (count > NET_BUDGET_MOST_SAMPLES)
		count = NET_BUDGET_MOST_SAMPLES;
	for (index = 0; index < count; index++)
	{
		for (at = index; at > 0 && sorted[at - 1] > samples[index]; at--)
			sorted[at] = sorted[at - 1];
		sorted[at] = samples[index];
	}
	trim = (int)((float)count * NET_BUDGET_TRIM);
	if (trim * 2 >= count)
		trim = (count - 1) / 2;
	used = count - trim * 2;
	for (index = trim; index < trim + used; index++)
		total += sorted[index];
	return (long)(total / used);
}

/* the link's estimate (bits a second) from its peak and smoothed rates;
-1 with none measured */
static long net_budget_estimate(long peak, long smoothed)
{
	long estimate;

	if (peak <= 0)
		return -1;
	estimate = smoothed - NET_BUDGET_RESERVE;
	if (peak < estimate)
		estimate = peak;
	return estimate < NET_BUDGET_MINIMUM_ESTIMATE ? NET_BUDGET_MINIMUM_ESTIMATE : estimate;
}

/* player_bandwidth_thresholds[players]: the rate a game of that many
players needs (network_configuration_set_defaults) */
static long net_budget_player_threshold(int players)
{
	long step;

	if (players <= 1)
		return 0;
	if (players < 4)
		step = 8192;
	else
	{
		float t = (float)(players - 4) * 0.083333336f;
		float value = t * 9216.0f + 8192.0f;

		step = (long)(value + (value >= 0.0f ? 0.5f : -0.5f));
	}
	return (long)(players - 1) * step + 15360;
}

/* the most players an estimate supports (-1: no estimate, 16) */
static int net_budget_player_limit(long estimate)
{
	int players;

	if (estimate < 0)
		return NET_BUDGET_PLAYERS;
	for (players = NET_BUDGET_PLAYERS; players > 0; players--)
	{
		if (estimate >= net_budget_player_threshold(players))
			return players;
	}
	return 0;
}

/* a round's new budget (bits a second) from the last, the round's lost
fraction of packets, and whether the link was measured */
static long net_budget_update(long budget, float lost, int measured)
{
	long cap = measured ? NET_BUDGET_MEASURED_CAP : NET_BUDGET_UNMEASURED_CAP;
	long growth;

	if (lost > NET_BUDGET_BACKOFF_LOSS)
		budget = (long)((float)budget * NET_BUDGET_BACKOFF_SCALE);
	else if (budget < cap)
	{
		growth = (long)((float)(cap - budget) * NET_BUDGET_GROWTH);
		if (growth > NET_BUDGET_MOST_GROWTH)
			growth = NET_BUDGET_MOST_GROWTH;
		if (growth < 1)
			growth = 1;
		budget += growth;
	}
	if (budget > cap)
		budget = cap;
	return budget < NET_BUDGET_MINIMUM ? NET_BUDGET_MINIMUM : budget;
}

#endif
