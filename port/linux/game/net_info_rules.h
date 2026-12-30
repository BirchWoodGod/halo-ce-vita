/*
NET_INFO_RULES.H

The network info overlay's numbers (latency_meter.c, display.net_info), as
pure rules with no game in them, so tools/tests/net_info_rules_test.c tests
them alone: the host's ticks that never came (loss), bytes a second as
kbit/s, and the NAT's kind in Xbox Live's three words.

Halo 2 had the same facts as debug text tokens and never drew them:
probes sent and received, the round trip, download and upload bandwidth,
and the NAT type (src/user_interface_text_parser.cpp, qprs, qprr, qpime,
qbwd, qbwu and qnat). Ours are measured on this machine: nothing is sent
for them.

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef NET_INFO_RULES_H
#define NET_INFO_RULES_H

/* the host's ticks as a client heard them: the newest, how many new ones
came, and how many were skipped between them (a datagram lost, or one the
host never sent). An older tick (one that came late) counts for nothing */
struct net_info_ticks
{
	long newest;
	long heard;
	long skipped;
};

static void net_info_ticks_reset(
	struct net_info_ticks *ticks)
{
	ticks->newest = -1;
	ticks->heard = 0;
	ticks->skipped = 0;
}

static void net_info_tick_heard(
	struct net_info_ticks *ticks,
	long tick)
{
	if (tick < 0 || tick <= ticks->newest)
		return;
	/* (a gap of more than a few seconds is a level loading, or a new game:
	not loss) */
	if (ticks->newest >= 0 && tick - ticks->newest > 1 && tick - ticks->newest <= 90)
		ticks->skipped += tick - ticks->newest - 1;
	ticks->newest = tick;
	ticks->heard++;
}

/* the share of the host's ticks lost, whole percent rounded, -1 with none
heard */
static long net_info_loss_percent(
	long heard,
	long skipped)
{
	long total = heard + skipped;

	if (heard <= 0 || skipped < 0)
		return -1;
	return (skipped * 100 + total / 2) / total;
}

/* bytes in so many milliseconds as kbit/s, rounded; 0 for no time */
static long net_info_kbits(
	unsigned long bytes,
	unsigned long milliseconds)
{
	if (!milliseconds)
		return 0;
	return (long)((bytes * 8UL + milliseconds / 2) / milliseconds);
}

/* the NAT's kind, from what internet play learned (p2p.h's struct
p2p_reach): Open when the router forwards the port, Strict when two STUN
servers saw different ports, Moderate when one or more answered and saw the
same, else not known yet */
enum
{
	NET_INFO_NAT_UNKNOWN,
	NET_INFO_NAT_OPEN,
	NET_INFO_NAT_MODERATE,
	NET_INFO_NAT_STRICT,
};

static int net_info_nat(
	int forwarded,
	int strict,
	int settled,
	int answers)
{
	if (forwarded)
		return NET_INFO_NAT_OPEN;
	if (strict)
		return NET_INFO_NAT_STRICT;
	if (answers > 0 && settled)
		return NET_INFO_NAT_MODERATE;
	return NET_INFO_NAT_UNKNOWN;
}

static char const *net_info_nat_word(
	int nat)
{
	switch (nat)
	{
	case NET_INFO_NAT_OPEN:
		return "Open";
	case NET_INFO_NAT_MODERATE:
		return "Moderate";
	case NET_INFO_NAT_STRICT:
		return "Strict";
	default:
		return "--";
	}
}

#endif
