/*
CE_CLIENT_TEST.C

Tests our client's side of Custom Edition 1.0.10's connection
(port/linux/src/ce_client.c) against our dedicated server's side of the
same wire (server/platform/ce_transport.c), in one process on a made-up
clock, with packets lost on the way: the handshake, the server's first
message, a join taken, payloads both ways in order, a refusal, "hold up",
and the ways a connection ends. Also the known values from our captures
of Custom Edition 1.0.10's server. Run by tools/test_ce_client.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_client.h"
#include "../../../server/platform/ce_messages.h"
#include "../../../server/platform/ce_transport.h"

#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* ---------- the made-up network: a queue each way, a share lost */

enum
{
	QUEUE = 512,
	TICK = 33,
};

struct queued
{
	int length;
	unsigned char data[CE_PACKET_SIZE + 32];
};

struct queue
{
	struct queued packets[QUEUE];
	int count;
};

static struct queue to_server, to_client;
static unsigned int now;
static unsigned int loss_random = 1;
/* out of 100 */
static int loss;
static struct sockaddr_in client_address;
static struct ce_client client;

/* what the client was given */
static unsigned char payloads[256][CE_PACKET_SIZE];
static int payload_lengths[256];
static int payload_reliable[256];
static int payload_count;

static void push(struct queue *queue, const unsigned char *packet, int length)
{
	if (loss && (int)(ce_random(&loss_random) % 100) < loss)
		return;
	if (queue->count == QUEUE || length <= 0 || length > (int)sizeof(queue->packets[0].data))
		return;
	memcpy(queue->packets[queue->count].data, packet, (size_t)length);
	queue->packets[queue->count].length = length;
	queue->count++;
}

static void server_send(void *context, const void *address, const unsigned char *packet, int length)
{
	(void)context;
	(void)address;
	push(&to_client, packet, length);
}

static void client_send(void *context, const unsigned char *packet, int length)
{
	(void)context;
	push(&to_server, packet, length);
}

static void client_payload(void *context, const unsigned char *payload, int length, int reliable)
{
	(void)context;
	if (payload_count < 256 && length <= CE_PACKET_SIZE)
	{
		memcpy(payloads[payload_count], payload, (size_t)length);
		payload_lengths[payload_count] = length;
		payload_reliable[payload_count] = reliable;
		payload_count++;
	}
}

static void notice(const char *format, const char *a)
{
	if (getenv("CE_CLIENT_TEST_VERBOSE"))
	{
		fprintf(stderr, format, a);
		fputc('\n', stderr);
	}
}

/* one tick: every packet on its way delivered, the clock on, both sides'
resends and timeouts */
static void tick(void)
{
	static struct queue taken;
	int index;

	taken = to_server;
	to_server.count = 0;
	for (index = 0; index < taken.count; index++)
		ce_transport_packet(taken.packets[index].data, taken.packets[index].length, &client_address, now);
	taken = to_client;
	to_client.count = 0;
	for (index = 0; index < taken.count; index++)
		ce_client_packet(&client, taken.packets[index].data, taken.packets[index].length, now);
	now += TICK;
	ce_transport_update(now);
	ce_client_tick(&client, now);
}

static void reset(int loss_percent, int accept)
{
	struct ce_event event;

	ce_transport_stop();
	ce_transport_start(server_send, NULL, notice);
	ce_transport_set_game("test", "bloodgulch", 16);
	ce_transport_set_accept(accept);
	ce_transport_set_hold_up(0, NULL, 0);
	while (ce_transport_next_event(&event))
		;
	memset(&to_server, 0, sizeof(to_server));
	memset(&to_client, 0, sizeof(to_client));
	memset(&client_address, 0, sizeof(client_address));
	client_address.sin_family = AF_INET;
	client_address.sin_addr.s_addr = htonl(0x7f000001);
	client_address.sin_port = htons(2303);
	loss = loss_percent;
	payload_count = 0;
	now += 100000;
}

/* the messages of a payload (the last one's bytes into out): the count */
static unsigned char last_message[CE_PACKET_SIZE];
static int last_message_length;

static void visit(void *context, const unsigned char *message, int length)
{
	(void)context;
	memcpy(last_message, message, (size_t)length);
	last_message_length = length;
}

static int last_type(int index)
{
	last_message_length = 0;
	if (ce_payload_messages(payloads[index], payload_lengths[index], visit, NULL) < 1 || last_message_length < 2)
		return -1;
	return last_message[last_message_length - 1];
}

static int wait_for(int (*done)(void), int ticks)
{
	while (ticks-- > 0)
	{
		if (done())
			return 1;
		tick();
	}
	return done();
}

static int connected(void)
{
	return client.state == CE_CLIENT_CONNECTED;
}

static int has_payload(void)
{
	return payload_count > 0;
}

static int is_closed(void)
{
	return client.state == CE_CLIENT_CLOSED;
}

static int all_acknowledged(void)
{
	return ce_client_unacknowledged(&client) == 0;
}

/* a join request as the 1.0.10 client sends it (its CD key field made up) */
static int join_request(unsigned char *out)
{
	static const char name[] = "Tester";
	int index;

	memset(out, 0, 146);
	out[0] = 1;
	memcpy(out + 1, "message in a bot", 16);
	memcpy(out + 35, "0123456789abcdef0123456789abcdef", 32);
	memset(out + 67, '7', 40);
	out[108] = 1;
	for (index = 0; name[index]; index++)
		out[109 + index * 2 + 1] = (unsigned char)name[index];
	memset(out + 133, 0xff, 4);
	out[139] = 0xff;
	out[140] = 0xff;
	out[141] = 0x12;
	out[142] = 0x34;
	out[143] = 0x56;
	out[144] = 0x78;
	out[145] = 14;
	return 146;
}

static int join_payload(unsigned char *out, int size)
{
	unsigned char message[300];
	struct ce_payload payload;
	int length = join_request(message);

	ce_payload_begin(&payload, out, size);
	ce_payload_put_message(&payload, message, length);
	memset(message, 0, sizeof(message));
	message[0] = 1;
	memcpy(message + 1, "bloodgulch", 10);
	message[257] = 21;
	ce_payload_put_message(&payload, message, 258);
	return ce_payload_end(&payload);
}

static int next_event(int type, struct ce_event *event)
{
	int ticks;

	for (ticks = 0; ticks < 600; ticks++)
	{
		while (ce_transport_next_event(event))
		{
			if (event->type == type)
				return 1;
		}
		tick();
	}
	return 0;
}

/* ---------- the tests */

static void test_capture_values(void)
{
	/* (made-up values, sealed and answered by tools/test_ce_joins.py's own
	cipher and challenge answer, which match our captures of Custom
	Edition 1.0.10: an agreed secret, a new client challenge's payload,
	and a challenge with its answer) */
	static const char sealed_hex[] = "01273bd7dd297a9d87114f4e45555290bfe984b12e5e795a1593590e29171a8a68972eeb";
	static const char plain_hex[] = "20c01e1010775726479757070000000000000000000020174627173656064000";
	static const unsigned char challenge[] = "mIRoSM|n1'n|]gj#6ij3P](1hqu&js-=";
	static const unsigned char answer[] = "!}i#sRva0uB$T!L#1tMRXSQ#'ycR}qd,";
	unsigned char sealed[64], plain[64], out[64], expected[CE_CHALLENGE_SIZE];
	unsigned int key[4], random = 5;
	int index, length;

	for (index = 0; index < 36; index++)
		sscanf(sealed_hex + index * 2, "%2hhx", &sealed[index]);
	for (index = 0; index < 32; index++)
		sscanf(plain_hex + index * 2, "%2hhx", &plain[index]);
	ce_key_from_secret(0x5a17, key);
	length = ce_open(key, sealed, 36, out, sizeof(out));
	CHECK(length == 32 && !memcmp(out, plain, 32));
	CHECK(ce_seal(key, plain, 32, out, sizeof(out)) == 36 && !memcmp(out, sealed, 36));
	CHECK(ce_challenge_valid(challenge));
	ce_challenge_answer(challenge, expected, &random);
	CHECK(ce_response_matches(expected, answer));
}

static void test_handshake_matches_capture_layout(void)
{
	unsigned char *first = to_server.packets[0].data;

	reset(0, 1);
	ce_client_start(&client, client_send, client_payload, NULL, 11, now);
	/* (the 1.0.10 client's first packet: 39 bytes, sequence 0, next 0, a
	valid challenge) */
	CHECK(to_server.count == 1 && to_server.packets[0].length == 39);
	CHECK(first[0] == 0xfe && first[1] == 0xfe && first[2] == 1 && !first[3] && !first[4] && !first[5] && !first[6]);
	CHECK(ce_challenge_valid(first + 7));
	tick();
	/* (the server's answer taken: ours is 59 bytes, sequence 1, next 1, the
	version last) */
	CHECK(client.state == CE_CLIENT_RESPONDING);
	CHECK(to_server.count == 1 && to_server.packets[0].length == 59);
	CHECK(first[2] == 3 && first[4] == 1 && first[6] == 1);
	CHECK(ce_read_u32_le(first + 55) == CE_CLIENT_VERSION);
	CHECK(wait_for(connected, 10));
	CHECK(client.out_sequence == 2 && client.in_sequence >= 2);
	ce_client_close(&client);
}

static void test_join_taken(int loss_percent)
{
	unsigned char payload[CE_PACKET_SIZE];
	struct ce_event event;
	int length, index, sent, received, previous;

	reset(loss_percent, 1);
	ce_client_start(&client, client_send, client_payload, NULL, 1234u + (unsigned int)loss_percent, now);
	CHECK(wait_for(connected, 400));
	/* (the server's first message: the challenge and the map's name) */
	CHECK(wait_for(has_payload, 400));
	CHECK(payload_count >= 1 && payload_reliable[0] && last_type(0) == CE_MESSAGE_NEW_CLIENT_CHALLENGE);
	CHECK(last_message_length > 18 && !strcmp((const char *)last_message + 18, "bloodgulch"));
	length = join_payload(payload, sizeof(payload));
	CHECK(length > 0 && ce_client_send(&client, payload, length, 1, now));
	CHECK(next_event(CE_EVENT_JOIN, &event) && !strcmp(event.name, "Tester"));
	/* (taken: a reliable first payload, a begin game) */
	{
		static const unsigned char begin[] = { 1, 0, 0, 0, 0, CE_MESSAGE_BEGIN_GAME };

		length = ce_payload_from_message(begin, sizeof(begin), payload, sizeof(payload));
		CHECK(ce_transport_accept(event.peer, payload, length));
	}
	{
		static const unsigned char loaded[] = { 1, CE_MESSAGE_CLIENT_LOADED };

		CHECK(ce_client_send_message(&client, loaded, sizeof(loaded), now));
	}
	CHECK(next_event(CE_EVENT_LOADED, &event));
	/* (reliable payloads from the server, each a counted message, all
	there once and in order however many are lost) */
	payload_count = 0;
	for (sent = 0, index = 0; sent < 40 && index < 3000; index++)
	{
		unsigned char message[6] = { 1, 0, 0, 0, (unsigned char)sent, CE_MESSAGE_POSTGAME_KEEP_ALIVE };

		length = ce_payload_from_message(message, sizeof(message), payload, sizeof(payload));
		if (ce_transport_send(event.peer, payload, length, 1))
			sent++;
		else
			tick();
	}
	for (index = 0; index < 600 && client.state == CE_CLIENT_CONNECTED; index++)
	{
		int reliable = 0, which;

		for (which = 0; which < payload_count; which++)
			reliable += payload_reliable[which] && last_type(which) == CE_MESSAGE_POSTGAME_KEEP_ALIVE;
		if (reliable >= 40)
			break;
		tick();
	}
	received = 0;
	previous = -1;
	for (index = 0; index < payload_count; index++)
	{
		if (payload_reliable[index] && last_type(index) == CE_MESSAGE_POSTGAME_KEEP_ALIVE)
		{
			CHECK(last_message[4] == previous + 1);
			previous = last_message[4];
			received++;
		}
	}
	CHECK(received == 40);
	/* (unreliable ones: the server's keep-alives, every 3 seconds) */
	{
		int unreliable = 0;

		/* (ours too, unreliable, as a joined client sends its keep-alive:
		a bare acknowledgement doesn't tell the server we're there) */
		static const unsigned char keep_alive[2] = { 2, 0 };

		payload_count = 0;
		for (index = 0; index < 400; index++)
		{
			if (index % 90 == 0)
				ce_client_send(&client, keep_alive, sizeof(keep_alive), 0, now);
			tick();
		}
		for (index = 0; index < payload_count; index++)
			unreliable += !payload_reliable[index];
		CHECK(unreliable > 0);
	}

	/* (reliable payloads to the server: every one acknowledged) */
	for (sent = 0, index = 0; sent < 60 && index < 3000; index++)
	{
		static const unsigned char keep[] = { 1, 0, 0, 0, 0, CE_MESSAGE_POSTGAME_KEEP_ALIVE };

		if (ce_client_send_message(&client, keep, sizeof(keep), now))
			sent++;
		else
			tick();
	}
	CHECK(wait_for(all_acknowledged, 1200));
	CHECK(client.state == CE_CLIENT_CONNECTED);

	/* (closed: the server told, the player gone) */
	loss = 0;
	ce_client_close(&client);
	CHECK(client.state == CE_CLIENT_CLOSED && client.closed_reason == CE_CLIENT_CLOSED_HERE);
	CHECK(next_event(CE_EVENT_LEFT, &event));
}

static void test_join_refused(void)
{
	unsigned char payload[CE_PACKET_SIZE];
	int length, index, refused = 0;

	reset(10, 0);
	ce_client_start(&client, client_send, client_payload, NULL, 77, now);
	CHECK(wait_for(has_payload, 400));
	length = join_payload(payload, sizeof(payload));
	CHECK(ce_client_send(&client, payload, length, 1, now));
	CHECK(wait_for(is_closed, 1200));
	/* (the server's one "closed" can be lost too: then the silence ends it) */
	CHECK(client.closed_reason == CE_CLIENT_CLOSED_BY_SERVER || client.closed_reason == CE_CLIENT_LOST);
	for (index = 0; index < payload_count; index++)
		refused += last_type(index) == CE_MESSAGE_MACHINE_REJECTED;
	CHECK(refused == 1);
}

static void test_hold_up(void)
{
	int index, held = 0;

	reset(0, 1);
	ce_transport_set_hold_up(1, NULL, 0);
	ce_client_start(&client, client_send, client_payload, NULL, 99, now);
	CHECK(wait_for(is_closed, 400));
	CHECK(client.closed_reason == CE_CLIENT_CLOSED_BY_SERVER);
	for (index = 0; index < payload_count; index++)
		held += last_type(index) == 7;
	CHECK(held == 1);
}

static void test_no_answer(void)
{
	int sent = 0;

	reset(0, 1);
	ce_client_start(&client, client_send, client_payload, NULL, 5, now);
	while (client.state != CE_CLIENT_CLOSED && sent < 100)
	{
		sent += to_server.count;
		to_server.count = 0;
		now += TICK;
		ce_client_tick(&client, now);
	}
	/* (once a second, gently, then given up) */
	CHECK(client.closed_reason == CE_CLIENT_NO_ANSWER);
	CHECK(sent >= 9 && sent <= 11);
}

static void test_wrong_answer(void)
{
	unsigned char reply[71];

	reset(0, 1);
	ce_client_start(&client, client_send, client_payload, NULL, 6, now);
	to_server.count = 0;
	memset(reply, 'A', sizeof(reply));
	reply[0] = 0xfe;
	reply[1] = 0xfe;
	reply[2] = 2;
	ce_client_packet(&client, reply, sizeof(reply), now);
	CHECK(client.state == CE_CLIENT_CLOSED && client.closed_reason == CE_CLIENT_WRONG_ANSWER);
	CHECK(to_server.count == 1 && to_server.packets[0].length == 3 && to_server.packets[0].data[2] == 0x68);
}

static void test_lost_and_odd_packets(void)
{
	unsigned char packet[CE_PACKET_SIZE + 16], payload[64];
	int length = 0, sealed = 0, index;

	reset(0, 1);
	ce_client_start(&client, client_send, client_payload, NULL, 8, now);
	CHECK(wait_for(has_payload, 100));
	payload_count = 0;
	/* (a marked unreliable payload: one whose sealed bytes start FE FE,
	found by trying counts, comes as FE FE FE FE ...) */
	for (index = 0; index < 0x1000000; index++)
	{
		unsigned char counted[6] = { 1, (unsigned char)(index >> 16), (unsigned char)(index >> 8), (unsigned char)index, 0,
			CE_MESSAGE_POSTGAME_KEEP_ALIVE };

		length = ce_payload_from_message(counted, sizeof(counted), payload, sizeof(payload));
		sealed = ce_seal(client.key, payload, length, packet + 2, CE_PACKET_SIZE);
		if (packet[2] == 0xfe && packet[3] == 0xfe)
			break;
	}
	packet[0] = 0xfe;
	packet[1] = 0xfe;
	ce_client_packet(&client, packet, sealed + 2, now);
	CHECK(payload_count == 1 && !payload_reliable[0] && last_type(0) == CE_MESSAGE_POSTGAME_KEEP_ALIVE);
	/* (and odd ones dropped without harm) */
	for (index = 0; index < 64; index++)
	{
		memset(packet, index, sizeof(packet));
		packet[0] = 0xfe;
		packet[1] = 0xfe;
		packet[2] = (unsigned char)(index & 1 ? 0 : index);
		ce_client_packet(&client, packet, index, now);
		ce_client_packet(&client, packet + 1, index, now);
	}
	ce_client_packet(&client, packet, (int)sizeof(packet), now);
	CHECK(payload_count == 1 && client.state == CE_CLIENT_CONNECTED);
	/* (then nothing at all: lost) */
	for (index = 0; index < 2000 && client.state == CE_CLIENT_CONNECTED; index++)
	{
		now += TICK;
		ce_client_tick(&client, now);
	}
	CHECK(client.state == CE_CLIENT_CLOSED && client.closed_reason == CE_CLIENT_LOST);
	/* (closed: nothing more taken or sent) */
	CHECK(!ce_client_send(&client, payload, length, 1, now));
}

static void test_resends_spread(void)
{
	unsigned char payload[16];
	int index, ticks, total = 0, most = 0;

	reset(0, 1);
	ce_client_start(&client, client_send, client_payload, NULL, 7, now);
	CHECK(wait_for(connected, 20));
	memset(payload, 0, sizeof(payload));
	payload[0] = sizeof(payload);
	/* (the reliable slots filled while the server is silent: the next send
	fails) */
	for (index = 0; index < CE_CLIENT_OUTGOING; index++)
		CHECK(ce_client_send(&client, payload, sizeof(payload), 1, now));
	CHECK(!ce_client_send(&client, payload, sizeof(payload), 1, now));
	to_server.count = 0;
	/* (a stall of 2 s, then ticks again: every overdue one is sent again,
	a few a tick, never all at once) */
	now += 2000;
	for (ticks = 0; ticks < 12; ticks++)
	{
		to_server.count = 0;
		ce_client_tick(&client, now);
		if (to_server.count > most)
			most = to_server.count;
		total += to_server.count;
		now += TICK;
	}
	CHECK(most == CE_CLIENT_RESENDS_PER_TICK && total == CE_CLIENT_OUTGOING);
	ce_client_close(&client);
}

/* ---------- how long a silent client is kept */

/* the server's clock on with no word from the client (the server's own
packets dropped on the way): whether the client was let go by then (its
LEFT event) */
static int silent_until(unsigned int until, int bare_acks, int junk)
{
	struct ce_event event;
	unsigned int step = 0;

	to_client.count = 0;
	to_server.count = 0;
	while ((int)(until - now) > 0)
	{
		now += 500;
		step++;
		/* (what anyone can send in its name: a bare, repeated
		acknowledgement, and junk that doesn't open with the key, every
		2.5 s) */
		if (step % 5 == 0)
		{
			unsigned char packet[40];

			if (bare_acks)
			{
				static const unsigned char ack[5] = { 0xfe, 0xfe, 0x64, 0x00, 0x02 };

				ce_transport_packet(ack, sizeof(ack), &client_address, now);
			}
			if (junk)
			{
				memset(packet, 0x5a, sizeof(packet));
				packet[0] = 0xfe;
				packet[1] = 0xfe;
				packet[2] = 0x00;
				packet[3] = 0x00;
				packet[4] = (unsigned char)(step & 0xff);
				ce_transport_packet(packet, sizeof(packet), &client_address, now);
				ce_transport_packet(packet + 8, sizeof(packet) - 8, &client_address, now);
			}
		}
		ce_transport_update(now);
		to_client.count = 0;
		while (ce_transport_next_event(&event))
		{
			if (event.type == CE_EVENT_LEFT)
				return 1;
		}
	}
	return 0;
}

/* a client joined and taken into the game: its join's answer acknowledged
(acknowledge_answer) or never delivered; loaded (loaded) or not. The
clock's time when it last said anything, 0 when the join failed */
static unsigned int joined(int acknowledge_answer, int loaded, struct ce_event *event)
{
	unsigned char payload[CE_PACKET_SIZE];
	static const unsigned char begin[] = { 1, 0, 0, 0, 0, CE_MESSAGE_BEGIN_GAME };
	int length;

	reset(0, 1);
	ce_client_start(&client, client_send, client_payload, NULL, 77, now);
	if (!wait_for(connected, 400) || !wait_for(has_payload, 400))
		return 0;
	length = join_payload(payload, sizeof(payload));
	if (length <= 0 || !ce_client_send(&client, payload, length, 1, now) || !next_event(CE_EVENT_JOIN, event))
		return 0;
	length = ce_payload_from_message(begin, sizeof(begin), payload, sizeof(payload));
	if (!ce_transport_accept(event->peer, payload, length))
		return 0;
	if (!acknowledge_answer)
	{
		/* (its answer lost on the way, every time: never acknowledged) */
		to_client.count = 0;
		return now;
	}
	if (!wait_for(all_acknowledged, 200))
		return 0;
	/* (the answer delivered and acknowledged) */
	tick();
	tick();
	tick();
	if (loaded)
	{
		static const unsigned char message[] = { 1, CE_MESSAGE_CLIENT_LOADED };

		if (!ce_client_send_message(&client, message, sizeof(message), now) || !next_event(CE_EVENT_LOADED, event))
			return 0;
		tick();
		tick();
	}
	return now;
}

static void test_silent_clients(void)
{
	struct ce_event event;
	unsigned int last;

	/* (taken into the game, its settings and begin game acknowledged, still
	loading: kept 120 s; by the server's own clock, from a moment no later
	than its last word) */
	last = joined(1, 0, &event);
	CHECK(last != 0);
	CHECK(!silent_until(last + 118000, 0, 0));
	CHECK(silent_until(last + 121000, 0, 0));
	/* (its settings never acknowledged: let go after 15 s, as Custom
	Edition's own server lets it go) */
	last = joined(0, 0, &event);
	CHECK(last != 0);
	CHECK(!silent_until(last + 14000, 0, 0));
	CHECK(silent_until(last + 16000, 0, 0));
	/* (loaded, then silent: 30 s) */
	last = joined(1, 1, &event);
	CHECK(last != 0);
	CHECK(!silent_until(last + 28000, 0, 0));
	CHECK(silent_until(last + 31000, 0, 0));
	/* (bare repeated acknowledgements and junk in its name keep nothing
	alive: still 30 s after it loaded, and 120 s while loading) */
	last = joined(1, 1, &event);
	CHECK(last != 0);
	CHECK(silent_until(last + 31000, 1, 1));
	last = joined(1, 0, &event);
	CHECK(last != 0);
	CHECK(!silent_until(last + 118000, 1, 1));
	CHECK(silent_until(last + 121000, 1, 1));
}

/* a close is unsealed: from a connected client that keeps talking, it
changes nothing; from one that then says nothing, the connection goes a
little later; still in the handshake, at once */
static void test_closes_checked(void)
{
	static const unsigned char close_packet[3] = { 0xfe, 0xfe, 0x68 };
	struct ce_event event;
	unsigned int last;
	int index, left = 0;

	last = joined(1, 1, &event);
	CHECK(last != 0);
	/* (a close in its name, then its pings and keep-alives as ever: kept) */
	ce_transport_packet(close_packet, sizeof(close_packet), &client_address, now);
	for (index = 0; index < 300; index++)
	{
		static const unsigned char keep_alive[] = { 1, 0, 0, 0, 0, CE_MESSAGE_POSTGAME_KEEP_ALIVE };
		unsigned char payload[64];
		int length = ce_payload_from_message(keep_alive, sizeof(keep_alive), payload, sizeof(payload));

		if (index % 10 == 0)
			ce_client_send(&client, payload, length, 0, now);
		tick();
		while (ce_transport_next_event(&event))
			left |= event.type == CE_EVENT_LEFT;
	}
	CHECK(!left && client.state == CE_CLIENT_CONNECTED);
	/* (the same for a first packet of a new connection from its address:
	kept while it talks) */
	{
		unsigned char challenge[7 + CE_CHALLENGE_SIZE];
		unsigned int random = 5;

		memset(challenge, 0, sizeof(challenge));
		challenge[0] = 0xfe;
		challenge[1] = 0xfe;
		challenge[2] = 0x01;
		ce_challenge_new(&random, challenge + 7);
		ce_transport_packet(challenge, sizeof(challenge), &client_address, now);
		for (index = 0; index < 300; index++)
		{
			static const unsigned char keep_alive[] = { 1, 0, 0, 0, 0, CE_MESSAGE_POSTGAME_KEEP_ALIVE };
			unsigned char payload[64];
			int length = ce_payload_from_message(keep_alive, sizeof(keep_alive), payload, sizeof(payload));

			if (index % 10 == 0)
				ce_client_send(&client, payload, length, 0, now);
			tick();
			while (ce_transport_next_event(&event))
				left |= event.type == CE_EVENT_LEFT;
		}
		CHECK(!left && client.state == CE_CLIENT_CONNECTED);
	}
	/* (a close, then nothing: gone within a few seconds) */
	ce_client_close(&client);
	CHECK(next_event(CE_EVENT_LEFT, &event));
	/* (a client restarted on the same address and port, its old
	connection silent: the old one goes, and the new one is answered once it
	has) */
	last = joined(1, 1, &event);
	CHECK(last != 0);
	to_server.count = 0;
	to_client.count = 0;
	ce_client_start(&client, client_send, client_payload, NULL, 33, now);
	CHECK(wait_for(connected, 400));
	/* (in the handshake: a close ends it, and the next challenge is
	answered as a new one) */
	reset(0, 1);
	ce_client_start(&client, client_send, client_payload, NULL, 31, now);
	CHECK(to_server.count == 1);
	tick();
	CHECK(to_client.count == 0 && client.state != CE_CLIENT_CHALLENGING);
	to_server.count = 0;
	ce_transport_packet(close_packet, sizeof(close_packet), &client_address, now);
	ce_client_start(&client, client_send, client_payload, NULL, 32, now);
	CHECK(wait_for(connected, 400));
}

/* one address's handshakes: a few answered a second, a few places held */
static void test_handshakes_limited(void)
{
	struct sockaddr_in squatter = client_address;
	unsigned char challenge[7 + CE_CHALLENGE_SIZE];
	unsigned int random = 99;
	int index, answers = 0, second;

	reset(0, 1);
	squatter.sin_addr.s_addr = htonl(0x0a000002);
	memset(challenge, 0, sizeof(challenge));
	challenge[0] = 0xfe;
	challenge[1] = 0xfe;
	challenge[2] = 0x01;
	/* (twenty from one address, each from another port, in one moment) */
	now = (now / 1000 + 1) * 1000;
	for (index = 0; index < 20; index++)
	{
		squatter.sin_port = htons((unsigned short)(4000 + index));
		ce_challenge_new(&random, challenge + 7);
		ce_transport_packet(challenge, sizeof(challenge), &squatter, now);
	}
	answers = to_client.count;
	CHECK(answers == 8);
	/* (another address the same moment: its own count) */
	{
		struct sockaddr_in other = squatter;

		other.sin_addr.s_addr = htonl(0x0a000003);
		other.sin_port = htons(4999);
		ce_challenge_new(&random, challenge + 7);
		ce_transport_packet(challenge, sizeof(challenge), &other, now);
		CHECK(to_client.count == answers + 1);
	}
	to_client.count = 0;
	/* (and a pending one's challenge again and again: answered again a few
	times a second at most) */
	squatter.sin_port = htons(4000);
	for (second = 0; second < 3; second++)
	{
		now = (now / 1000 + 1) * 1000;
		for (index = 0; index < 40; index++)
		{
			ce_transport_packet(challenge, sizeof(challenge), &squatter, now + (unsigned int)index * 20);
		}
	}
	CHECK(to_client.count <= 3 * 4);
	to_client.count = 0;
	/* (seconds of it, from many ports: the others' places stay theirs, and
	a player from another address gets in) */
	for (second = 0; second < 40; second++)
	{
		now += 1000;
		for (index = 0; index < 8; index++)
		{
			squatter.sin_port = htons((unsigned short)(5000 + second * 8 + index));
			ce_challenge_new(&random, challenge + 7);
			ce_transport_packet(challenge, sizeof(challenge), &squatter, now);
		}
	}
	/* (the server's clock on: what it closes goes to their addresses, not
	this harness's one client) */
	ce_transport_update(now);
	to_client.count = 0;
	ce_client_start(&client, client_send, client_payload, NULL, 41, now);
	CHECK(wait_for(connected, 400));
}

/* a key agreement value of small order is turned away */
static void test_weak_values(void)
{
	static const unsigned int weak[] = { 1, 256, 65281, 65536 };
	int index;

	for (index = 0; index < (int)(sizeof(weak) / sizeof(weak[0])); index++)
	{
		unsigned char *response;
		int closed = 0, packet;

		reset(0, 1);
		ce_client_start(&client, client_send, client_payload, NULL, 51 + (unsigned int)index, now);
		tick();
		/* (the client's answer on its way: its value made weak) */
		CHECK(to_server.count == 1 && to_server.packets[0].data[2] == 0x03);
		if (to_server.count != 1)
			continue;
		response = to_server.packets[0].data + 7 + CE_CHALLENGE_SIZE;
		response[13] = (unsigned char)(weak[index] >> 16);
		response[14] = (unsigned char)(weak[index] >> 8);
		response[15] = (unsigned char)weak[index];
		ce_transport_packet(to_server.packets[0].data, to_server.packets[0].length, &client_address, now);
		to_server.count = 0;
		for (packet = 0; packet < to_client.count; packet++)
			closed |= to_client.packets[packet].length == 3 && to_client.packets[packet].data[2] == 0x68;
		CHECK(closed);
	}
	/* (an ordinary one still joins) */
	reset(0, 1);
	ce_client_start(&client, client_send, client_payload, NULL, 60, now);
	CHECK(wait_for(connected, 400));
}

/* ---------- many clients from one address */

enum
{
	MANY = 8,
};

static struct ce_client many[MANY];
static struct queue many_to_server[MANY], many_to_client[MANY];

static int many_index(const void *address)
{
	const struct sockaddr_in *to = address;
	int index = (int)ntohs(to->sin_port) - 4100;

	return index >= 0 && index < MANY ? index : -1;
}

static void many_server_send(void *context, const void *address, const unsigned char *packet, int length)
{
	int index = many_index(address);

	(void)context;
	if (index >= 0)
		push(&many_to_client[index], packet, length);
}

static void many_client_send(void *context, const unsigned char *packet, int length)
{
	push(&many_to_server[(int)(long)context], packet, length);
}

static void many_tick(int talking)
{
	static struct queue taken;
	struct sockaddr_in address = client_address;
	int index, packet;

	for (index = 0; index < MANY; index++)
	{
		address.sin_port = htons((unsigned short)(4100 + index));
		taken = many_to_server[index];
		many_to_server[index].count = 0;
		for (packet = 0; packet < taken.count; packet++)
			ce_transport_packet(taken.packets[packet].data, taken.packets[packet].length, &address, now);
		taken = many_to_client[index];
		many_to_client[index].count = 0;
		for (packet = 0; packet < taken.count; packet++)
			ce_client_packet(&many[index], taken.packets[packet].data, taken.packets[packet].length, now);
	}
	now += TICK;
	ce_transport_update(now);
	for (index = 0; index < MANY; index++)
	{
		/* (a connected client's keep-alives, while it talks) */
		if (talking && many[index].state == CE_CLIENT_CONNECTED && (now / TICK) % 10 == (unsigned int)index)
		{
			static const unsigned char keep_alive[] = { 1, 0, 0, 0, 0, CE_MESSAGE_POSTGAME_KEEP_ALIVE };
			unsigned char payload[64];
			int length = ce_payload_from_message(keep_alive, sizeof(keep_alive), payload, sizeof(payload));

			ce_client_send(&many[index], payload, length, 0, now);
		}
		if (talking || many[index].state != CE_CLIENT_CONNECTED)
			ce_client_tick(&many[index], now);
	}
}

static int many_connected(void)
{
	int index, count = 0;

	for (index = 0; index < MANY; index++)
		count += many[index].state == CE_CLIENT_CONNECTED;
	return count;
}

/* eight players behind one address, in a game, told to reconnect for the
next one: their old connections go quiet, and a second later all eight
start again from the same ports at once. All are back within a few
seconds */
static void test_many_reconnect_together(void)
{
	int index, ticks;

	ce_transport_stop();
	ce_transport_start(many_server_send, NULL, notice);
	ce_transport_set_game("test", "bloodgulch", 16);
	ce_transport_set_accept(1);
	loss = 0;
	now += 100000;
	memset(many_to_server, 0, sizeof(many_to_server));
	memset(many_to_client, 0, sizeof(many_to_client));
	for (index = 0; index < MANY; index++)
		ce_client_start(&many[index], many_client_send, NULL, (void *)(long)index, 200u + (unsigned int)index, now);
	for (ticks = 0; ticks < 600 && many_connected() < MANY; ticks++)
		many_tick(1);
	CHECK(many_connected() == MANY);
	for (ticks = 0; ticks < 60; ticks++)
		many_tick(1);
	/* (told to reconnect: a second of quiet, then all at once) */
	for (ticks = 0; ticks < 1000 / TICK; ticks++)
		many_tick(0);
	for (index = 0; index < MANY; index++)
	{
		many_to_server[index].count = 0;
		many_to_client[index].count = 0;
		ce_client_start(&many[index], many_client_send, NULL, (void *)(long)index, 300u + (unsigned int)index, now);
	}
	for (ticks = 0; ticks < 5000 / TICK && many_connected() < MANY; ticks++)
		many_tick(1);
	fprintf(stderr, "many: %d of %d back in %d ms\n", many_connected(), MANY, ticks * TICK);
	CHECK(many_connected() == MANY);
}

/* the server's reliable data packets sent in the next milliseconds, the
client hearing none of them */
static int server_resends(unsigned int milliseconds)
{
	unsigned int end = now + milliseconds;
	int index, count = 0;

	to_client.count = 0;
	to_server.count = 0;
	while (now < end)
	{
		now += TICK;
		ce_transport_update(now);
		for (index = 0; index < to_client.count; index++)
			count += to_client.packets[index].length > 7 && to_client.packets[index].data[2] == 0x00;
		to_client.count = 0;
	}
	return count;
}

/* an acknowledgement past what was sent frees nothing; and one in a data
packet that doesn't open, nothing either */
static void test_acknowledgements_checked(void)
{
	struct ce_event event;
	unsigned char payload[16], packet[64];
	unsigned int last;
	int length;

	last = joined(1, 1, &event);
	CHECK(last != 0);
	CHECK(wait_for(all_acknowledged, 200));
	/* (a message of ours outstanding: the client's acknowledgements
	held back) */
	length = ce_payload_from_message((const unsigned char[]){ 1, 0, 0, 0, 0, CE_MESSAGE_POSTGAME_KEEP_ALIVE }, 6, payload,
		sizeof(payload));
	CHECK(ce_transport_send(event.peer, payload, length, 1));
	to_client.count = 0;
	/* (a bare acknowledgement far past what was sent) */
	packet[0] = 0xfe;
	packet[1] = 0xfe;
	packet[2] = 0x64;
	packet[3] = 0x70;
	packet[4] = 0x00;
	ce_transport_packet(packet, 5, &client_address, now);
	/* (a data packet naming every sequence acknowledged, that doesn't
	open) */
	memset(packet, 0x41, sizeof(packet));
	packet[0] = 0xfe;
	packet[1] = 0xfe;
	packet[2] = 0x00;
	packet[3] = 0x00;
	packet[4] = 0x02;
	packet[5] = 0x7f;
	packet[6] = 0xff;
	ce_transport_packet(packet, sizeof(packet), &client_address, now);
	/* (still outstanding: sent again within a second and a bit) */
	CHECK(server_resends(1500) >= 1);
}

/* a close, then only packets that don't open with the connection's key
(data and unreliable junk, bare acknowledgements): none takes the close
back, and the connection goes */
static void test_close_not_taken_back_by_junk(void)
{
	static const unsigned char close_packet[3] = { 0xfe, 0xfe, 0x68 };
	struct ce_event event;
	unsigned char junk[48];
	int index, left = 0;

	CHECK(joined(1, 1, &event) != 0);
	CHECK(wait_for(all_acknowledged, 200));
	ce_transport_packet(close_packet, sizeof(close_packet), &client_address, now);
	for (index = 0; index < 120 && !left; index++)
	{
		memset(junk, 0x40 + index, sizeof(junk));
		junk[0] = 0xfe;
		junk[1] = 0xfe;
		junk[2] = 0x00;
		junk[3] = 0x00;
		junk[4] = (unsigned char)index;
		ce_transport_packet(junk, sizeof(junk), &client_address, now);
		ce_transport_packet(junk + 8, sizeof(junk) - 8, &client_address, now);
		junk[2] = 0x64;
		ce_transport_packet(junk, 5, &client_address, now);
		now += TICK;
		ce_transport_update(now);
		to_client.count = 0;
		to_server.count = 0;
		while (ce_transport_next_event(&event))
			left |= event.type == CE_EVENT_LEFT;
	}
	CHECK(left && index * TICK < 3000);
}

int main(void)
{
	test_capture_values();
	test_handshake_matches_capture_layout();
	test_join_taken(0);
	test_join_taken(20);
	test_join_taken(30);
	test_join_refused();
	test_hold_up();
	test_no_answer();
	test_wrong_answer();
	test_lost_and_odd_packets();
	test_resends_spread();
	test_silent_clients();
	test_closes_checked();
	test_handshakes_limited();
	test_weak_values();
	test_many_reconnect_together();
	test_acknowledgements_checked();
	test_close_not_taken_back_by_junk();
	ce_transport_stop();
	if (failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("ok\n");
	return 0;
}
