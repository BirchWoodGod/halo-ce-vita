/*
CE_CLIENT.H

Our client's side of Halo Custom Edition 1.0.10's connection to a Custom
Edition server: the transport's handshake (its challenges, the key
agreement and the connect message with the 1.0.10 version), then
enciphered payloads both ways, reliable ones in order with their
acknowledgements and resends, unreliable ones as they come, and the
connection's close. The wire's pieces are ce_wire.c's, the same our
dedicated server's side (port/common/server/host/ce_transport.c) uses.

What the payloads carry (the join, the game's messages) is the caller's.
Nothing here owns a socket, keeps an address or reads a clock: the caller
sends what it is given to the server's address, hands in every packet from
that address and the time, and calls ce_client_tick often (each frame).
One connection a struct, used from one thread.

No game types, so that the build machine can test it
(port/linux/tests/ce_client_test.c, ce_client_fuzz.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_CLIENT_H
#define CE_CLIENT_H

#include "ce_wire.h"

enum
{
	/* reliable payloads sent and not yet acknowledged, at most (the client
	sends its updates reliably, each tick) */
	CE_CLIENT_OUTGOING = 32,
	/* a handshake packet, and a reliable payload not acknowledged, sent
	again this often */
	CE_CLIENT_RESEND_MILLISECONDS = 1000,
	/* reliable payloads sent again in one tick, at most (the longest
	waiting first) */
	CE_CLIENT_RESENDS_PER_TICK = 4,
	/* no answer to the handshake this long: given up */
	CE_CLIENT_CONNECT_MILLISECONDS = 10000,
	/* nothing heard from the server this long: the connection is lost */
	CE_CLIENT_IDLE_MILLISECONDS = 30000,
};

enum
{
	CE_CLIENT_IDLE,
	/* our challenge sent, waiting for the server's answer and its own */
	CE_CLIENT_CHALLENGING,
	/* our answer and key agreement value sent, waiting for the acceptance */
	CE_CLIENT_RESPONDING,
	/* accepted: payloads flow */
	CE_CLIENT_CONNECTED,
	CE_CLIENT_CLOSED,
};

/* why a connection closed */
enum
{
	CE_CLIENT_OPEN,
	/* the server closed it (after refusing a join, a kick, its own end) */
	CE_CLIENT_CLOSED_BY_SERVER,
	/* we closed it (ce_client_close) */
	CE_CLIENT_CLOSED_HERE,
	/* no answer to the handshake */
	CE_CLIENT_NO_ANSWER,
	/* the server's answer to our challenge was wrong (not Custom Edition's
	transport, or not 1.0.10's) */
	CE_CLIENT_WRONG_ANSWER,
	/* nothing heard from it for too long */
	CE_CLIENT_LOST,
};

/* a packet to the server (the caller sends it to the server's address) */
typedef void (*ce_client_send_function)(void *context, const unsigned char *packet, int length);
/* a payload from the server, opened (its CRC checked): reliable ones in the
order the server sent them, each once */
typedef void (*ce_client_payload_function)(void *context, const unsigned char *payload, int length, int reliable);

struct ce_client_outgoing
{
	int used;
	unsigned int sequence;
	unsigned int sent_time;
	int length;
	unsigned char packet[7 + CE_PACKET_SIZE + 4];
};

struct ce_client
{
	int state;
	int closed_reason;
	ce_client_send_function send;
	ce_client_payload_function payload;
	void *context;
	unsigned int random;
	unsigned int started_time;
	unsigned int heard_time;
	unsigned int handshake_time;
	/* our challenge, the answer we expect to it, and the handshake packet
	we send again until it is answered */
	unsigned char challenge[CE_CHALLENGE_SIZE];
	unsigned char expected[CE_CHALLENGE_SIZE];
	unsigned char handshake[7 + 2 * CE_CHALLENGE_SIZE];
	int handshake_length;
	unsigned int exponent;
	unsigned int key[4];
	/* the next sequence to send, and the next one expected */
	unsigned int out_sequence;
	unsigned int in_sequence;
	struct ce_client_outgoing outgoing[CE_CLIENT_OUTGOING];
	/* counts, for the log and the tests */
	int resends;
	int dropped;
};

/* a connection started: our challenge sent (seed: any random number; now:
the caller's clock in milliseconds) */
void ce_client_start(struct ce_client *client, ce_client_send_function send, ce_client_payload_function payload,
	void *context, unsigned int seed, unsigned int now);
/* a packet from the server's address */
void ce_client_packet(struct ce_client *client, const unsigned char *packet, int length, unsigned int now);
/* resends and timeouts */
void ce_client_tick(struct ce_client *client, unsigned int now);
/* a payload to the server, reliably or not: 1 when it is on its way (0:
not connected, too long, or too many reliable ones unacknowledged) */
int ce_client_send(struct ce_client *client, const unsigned char *payload, int length, int reliable, unsigned int now);
/* one game message (its bytes: version first, type last) as a payload,
reliably */
int ce_client_send_message(struct ce_client *client, const unsigned char *message, int length, unsigned int now);
/* how many reliable payloads wait for the server's acknowledgement */
int ce_client_unacknowledged(const struct ce_client *client);
/* the server told the connection is closed (if it was open), and closed */
void ce_client_close(struct ce_client *client);

#endif
