/*
P2P_TUNNEL_CHECK.C

Checks of the tunnel (port/linux/src/p2p.c) on the fuzz harness's stand-in
sockets (p2p_tunnel_fuzz.c, included whole): tools/test_host_fuzz.py
builds it without libFuzzer and runs it. It prints PASS, or what failed
(and exits 1).
*/

#include "p2p_tunnel_fuzz.c"

#include <stdio.h>

static int failures;

static void check(int passed, const char *what)
{
	if (!passed)
	{
		printf("FAIL: %s\n", what);
		failures++;
	}
}

static void queue_errors(const int *errors, int count)
{
	memcpy(queued_errors, errors, (size_t)count * sizeof(*errors));
	queued_error_count = count;
	queued_error_next = 0;
	reads = 0;
}

/* a datagram too big for the buffer, or Windows' word that one found no
one, leaves the ones behind it to be read in the same pass; would-block
ends the pass, and a flood of bad ones ends at the pass's bound */
static void check_reads_pass_bad_datagrams(void)
{
	static const int bad[] = { WSAEMSGSIZE, WSAECONNRESET, WSAEMSGSIZE };
	static int flood[300];
	int index;

	set_up(1);
	queue_errors(bad, 3);
	tunnel_readable();
	check(reads == 4, "the tunnel reads past an oversized datagram until it would block");
	queue_errors(bad, 3);
	proxy_readable(&p2p.proxies[0]);
	check(reads == 4, "a stand-in reads past an oversized datagram until it would block");
	for (index = 0; index < 300; index++)
		flood[index] = WSAEMSGSIZE;
	queue_errors(flood, 300);
	tunnel_readable();
	check(reads == 256, "the tunnel's reads stay bounded in a flood of oversized datagrams");
	flood[0] = 10038; /* WSAENOTSOCK */
	queue_errors(flood, 1);
	tunnel_readable();
	check(reads == 1, "another error ends the tunnel's reads");
	queue_errors(flood, 0);
}

/* whether an address is among the candidates */
static int offers(const struct p2p_candidate *candidates, int count, unsigned long address)
{
	int index;

	for (index = 0; index < count; index++)
	{
		if (candidates[index].address == address)
			return 1;
	}
	return 0;
}

/* the address on the home network goes only to a machine behind the same
public address (or anywhere while no public address is known); the public
one goes to every machine */
static void check_home_address_stays_home(void)
{
	/* (network byte order, as the candidates hold them, on a little-endian
	machine: 192.168.1.20, 203.0.113.7, 198.51.100.9, 192.168.1.30) */
	const unsigned long lan = 0x1401A8C0, public_address = 0x077100CB, other = 0x096433C6, other_lan = 0x1E01A8C0;
	struct p2p_candidate candidates[P2P_MAXIMUM_CANDIDATES];
	struct p2p_candidate peer[2];
	int count;

	set_up(0);
	local_ipv4 = lan;
	count = p2p_local_candidates(candidates, P2P_MAXIMUM_CANDIDATES, NULL, 0);
	check(offers(candidates, count, lan), "with no public address known, the home address is offered");
	p2p.stun_count = 1;
	p2p.stun[0].has_mapped = 1;
	p2p.stun[0].mapped.address = public_address;
	p2p.stun[0].mapped.port = 0x2222;
	count = p2p_local_candidates(candidates, P2P_MAXIMUM_CANDIDATES, NULL, 0);
	check(!offers(candidates, count, lan) && offers(candidates, count, public_address),
		"a first request offers the public address alone");
	peer[0].address = other_lan;
	peer[0].port = 0x3333;
	peer[1].address = other;
	peer[1].port = 0x3333;
	count = p2p_local_candidates(candidates, P2P_MAXIMUM_CANDIDATES, peer, 2);
	check(!offers(candidates, count, lan) && offers(candidates, count, public_address),
		"a machine on another network gets the public address alone");
	peer[1].address = public_address;
	count = p2p_local_candidates(candidates, P2P_MAXIMUM_CANDIDATES, peer, 2);
	check(offers(candidates, count, lan) && offers(candidates, count, public_address),
		"a machine behind the same public address gets the home address too");
	local_ipv4 = 0x0100007F;
}

int main(void)
{
	check_reads_pass_bad_datagrams();
	check_home_address_stays_home();
	if (failures)
		return 1;
	printf("PASS\n");
	return 0;
}
