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

/* a machine that asks to join with someone else's addresses has this one
send them a few rounds of pings, not half a minute's; and an address
inside a network is reached only for a machine behind the same public
address */
static void check_pings_to_unanswered_addresses(void)
{
	/* (network byte order on a little-endian machine: 203.0.113.7, and
	198.51.100.9 to .12, 192.168.1.30, 127.0.0.1) */
	const unsigned long public_address = 0x077100CB, inside = 0x1E01A8C0, loopback = 0x0100007F;
	static const unsigned char joiner[P2P_IDENTIFIER_SIZE] = { 0x21, 0x22, 0x23 };
	static const unsigned char joiner2[P2P_IDENTIFIER_SIZE] = { 0x31, 0x32, 0x33 };
	unsigned char secret[P2P_SHA256_SIZE];
	struct p2p_candidate others[4];
	struct peer *peer;
	int index;

	set_up(0);
	p2p.peers[0].used = 0;
	p2p.stun_count = 1;
	p2p.stun[0].has_mapped = 1;
	p2p.stun[0].mapped.address = public_address;
	p2p.stun[0].mapped.port = 0x2222;
	for (index = 0; index < 4; index++)
	{
		others[index].address = 0x096433C6 + ((unsigned long)index << 24);
		others[index].port = 0x4444;
	}
	memset(secret, 0x77, sizeof(secret));
	check(p2p_peer_offered(joiner, secret, others, 4, 0), "a joiner is taken");
	peer = find_peer(joiner);
	check(peer && peer->candidate_count == 4, "a joiner's public addresses are kept");
	sent_datagrams = 0;
	for (index = 0; index < 3500 && peer->used; index++)
	{
		update_peers();
		clock_now += 10;
	}
	check(sent_datagrams >= 4 * PUNCH_FAST_ROUNDS, "the first rounds of pings go out");
	check(sent_datagrams <= 4 * MAXIMUM_PUNCH_ROUNDS, "pings to addresses that never answer stay few");

	set_up(0);
	p2p.peers[0].used = 0;
	p2p.stun_count = 1;
	p2p.stun[0].has_mapped = 1;
	p2p.stun[0].mapped.address = public_address;
	p2p.stun[0].mapped.port = 0x2222;
	others[0].address = inside;
	others[2].address = loopback;
	p2p_peer_offered(joiner, secret, others, 3, 0);
	peer = find_peer(joiner);
	check(peer && peer->candidate_count == 1 && peer->candidates[0].address == others[1].address,
		"a machine on another network is reached at its public address alone");
	others[1].address = public_address;
	memset(secret, 0x78, sizeof(secret));
	p2p_peer_offered(joiner2, secret, others, 2, 0);
	peer = find_peer(joiner2);
	check(peer && peer->candidate_count == 2, "a machine behind the same public address is reached inside it too");

	/* (one that knows no public address of its own gives only its home
	address: it is reached there, as two machines on one network whose
	router does not loop back need) */
	{
		static const unsigned char joiner3[P2P_IDENTIFIER_SIZE] = { 0x41, 0x42, 0x43 };
		struct p2p_candidate home = { 0, 0x4444 };
		struct p2p_candidate late = { 0, 0x5555 };

		home.address = inside;
		memset(secret, 0x79, sizeof(secret));
		p2p_peer_offered(joiner3, secret, &home, 1, 0);
		peer = find_peer(joiner3);
		check(peer && peer->candidate_count == 1 && peer->candidates[0].address == inside,
			"a machine with no public address is reached at its home address");
		/* (an address that comes late gets the fast rounds again) */
		if (peer)
		{
			peer->punch_rounds = MAXIMUM_PUNCH_ROUNDS;
			late.address = 0x0D6433C6;
			p2p_peer_reoffered(joiner3, secret, &late, 1);
			check(peer->punch_rounds == 0, "a new address starts the rounds of pings again");
		}
	}
}

/* a chosen port the system won't give (under 1024 on Linux, or in use)
leaves internet play on, on a port the system picks, not fixed */
static void check_chosen_port_falls_back(void)
{
	static const int errors[] = { WSAEACCES, WSAEADDRINUSE };
	int index;

	for (index = 0; index < 2; index++)
	{
		int socket;

		bind_error = errors[index];
		p2p.port_fixed = 1;
		p2p.tunnel_port = 0;
		socket = open_tunnel_socket(1);
		check(socket >= 0, "a chosen port the system refuses falls back to one it picks");
		check(open_socket_error == errors[index], "why the chosen port was refused is kept for the log");
		check(p2p.tunnel_port == (unsigned short)(socket * 7) && !p2p.port_fixed,
			"the tunnel is on the picked port, not a fixed one");
	}
	/* (0 is the system's pick already: nothing to fall back to) */
	bind_error = 0;
	p2p.port_fixed = 0;
	check(open_tunnel_socket(0) >= 0, "port 0 opens as before");
	p2p.tunnel_port = 0;
}

int main(void)
{
	check_reads_pass_bad_datagrams();
	check_home_address_stays_home();
	check_pings_to_unanswered_addresses();
	check_chosen_port_falls_back();
	if (failures)
		return 1;
	printf("PASS\n");
	return 0;
}
