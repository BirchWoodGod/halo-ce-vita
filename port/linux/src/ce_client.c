/*
CE_CLIENT.C

Our client's side of a Custom Edition 1.0.10 connection (ce_client.h),
written from our own captures of Custom Edition 1.0.10's client joining
its dedicated server, and from our own server's side of the same wire
(port/common/server/host/ce_transport.c). No other project's code.

The handshake, as the 1.0.10 client does it (each FE FE <type>
<sequence:2> <next expected:2>, big-endian):
  01  ours: our challenge (32 characters), sequence 0, next expected 0
  02  the server's: its answer to ours and its own challenge (0, 1)
  03  ours: our answer to its challenge, our key agreement value (16 bytes,
      big-endian) and the connect message, the client's version (616999,
      4 bytes little-endian) (1, 1)
  04  the server's acceptance with its own value (1, 2)
Each side's first reliable message is then its sequence 2. A handshake
packet is sent again each second until answered.

After it: FE FE 00 <sequence> <next expected> and a sealed payload is a
reliable message (taken only in order, each acknowledged with FE FE 64
<next expected>; an early or repeated one is acknowledged again and
dropped, so the sender sends it again), FE FE 64 an acknowledgement, FE FE
68 closed, and anything else an unreliable sealed payload (one that would
start FE FE comes as FE FE FE FE ...).

Every length is checked before a byte is read: what a server sends is
anyone's.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ce_client.h"

#include <string.h>

enum
{
	HEADER = 7,
	CHALLENGE_PACKET = HEADER + CE_CHALLENGE_SIZE,
	SERVER_CHALLENGE_PACKET = HEADER + 2 * CE_CHALLENGE_SIZE,
	/* the key agreement value's bytes */
	VALUE_SIZE = 16,
	RESPONSE_PACKET = HEADER + CE_CHALLENGE_SIZE + VALUE_SIZE + 4,
	ACCEPT_PACKET = HEADER + VALUE_SIZE,
	/* a sealed payload, at most */
	SEALED_SIZE = CE_PACKET_SIZE + 4,
};

static void send_raw(struct ce_client *client, const unsigned char *packet, int length)
{
	if (client->send)
		client->send(client->context, packet, length);
}

static void put_header(unsigned char *packet, int type, unsigned int sequence, unsigned int next_expected)
{
	packet[0] = 0xfe;
	packet[1] = 0xfe;
	packet[2] = (unsigned char)type;
	ce_write_u16(packet + 3, sequence & 0xffff);
	ce_write_u16(packet + 5, next_expected & 0xffff);
}

static void send_control(struct ce_client *client, int type)
{
	unsigned char packet[5];

	packet[0] = 0xfe;
	packet[1] = 0xfe;
	packet[2] = (unsigned char)type;
	if (type == CE_PACKET_ACK)
	{
		ce_write_u16(packet + 3, client->in_sequence);
		send_raw(client, packet, 5);
	}
	else
		send_raw(client, packet, 3);
}

static void closed(struct ce_client *client, int reason)
{
	client->state = CE_CLIENT_CLOSED;
	client->closed_reason = reason;
	memset(client->outgoing, 0, sizeof(client->outgoing));
}

/* the value of a key agreement field (16 bytes, big-endian), or 0 when it
can't be one (Custom Edition's values are below 65537) */
static unsigned int agreement_value(const unsigned char *field)
{
	unsigned int value;
	int index;

	for (index = 0; index < VALUE_SIZE - 3; index++)
	{
		if (field[index])
			return 0;
	}
	value = ((unsigned int)field[13] << 16) | ((unsigned int)field[14] << 8) | field[15];
	return value < CE_MODULUS ? value : 0;
}

void ce_client_start(struct ce_client *client, ce_client_send_function send, ce_client_payload_function payload,
	void *context, unsigned int seed, unsigned int now)
{
	memset(client, 0, sizeof(*client));
	client->send = send;
	client->payload = payload;
	client->context = context;
	client->random = seed;
	ce_random(&client->random);
	client->state = CE_CLIENT_CHALLENGING;
	client->started_time = now;
	client->heard_time = now;
	client->handshake_time = now;
	ce_challenge_new(&client->random, client->challenge);
	ce_challenge_answer(client->challenge, client->expected, &client->random);
	put_header(client->handshake, CE_PACKET_CLIENT_CHALLENGE, 0, 0);
	memcpy(client->handshake + HEADER, client->challenge, CE_CHALLENGE_SIZE);
	client->handshake_length = CHALLENGE_PACKET;
	send_raw(client, client->handshake, client->handshake_length);
}

/* the server's answer to our challenge and its own: our answer, our key
agreement value and the version */
static void server_challenge(struct ce_client *client, const unsigned char *packet, int length, unsigned int now)
{
	unsigned char *reply = client->handshake;
	unsigned int value;

	if (length < SERVER_CHALLENGE_PACKET)
		return;
	if (client->state == CE_CLIENT_RESPONDING)
	{
		/* (its answer again: ours may be lost) */
		send_raw(client, client->handshake, client->handshake_length);
		return;
	}
	if (client->state != CE_CLIENT_CHALLENGING)
		return;
	if (!ce_response_matches(client->expected, packet + HEADER))
	{
		send_control(client, CE_PACKET_CLOSED);
		closed(client, CE_CLIENT_WRONG_ANSWER);
		return;
	}
	client->exponent = 2 + ce_random(&client->random) % (CE_MODULUS - 3);
	value = ce_power(CE_GENERATOR, client->exponent);
	memset(reply, 0, sizeof(client->handshake));
	put_header(reply, CE_PACKET_CLIENT_RESPONSE, 1, 1);
	ce_challenge_answer(packet + HEADER + CE_CHALLENGE_SIZE, reply + HEADER, &client->random);
	reply[HEADER + CE_CHALLENGE_SIZE + 13] = (unsigned char)(value >> 16);
	reply[HEADER + CE_CHALLENGE_SIZE + 14] = (unsigned char)(value >> 8);
	reply[HEADER + CE_CHALLENGE_SIZE + 15] = (unsigned char)value;
	ce_write_u32_le(reply + HEADER + CE_CHALLENGE_SIZE + VALUE_SIZE, CE_CLIENT_VERSION);
	client->handshake_length = RESPONSE_PACKET;
	client->handshake_time = now;
	client->state = CE_CLIENT_RESPONDING;
	send_raw(client, reply, client->handshake_length);
}

/* the server's acceptance: the key */
static void accepted(struct ce_client *client, const unsigned char *packet, int length)
{
	unsigned int value;

	if (client->state != CE_CLIENT_RESPONDING || length < ACCEPT_PACKET)
		return;
	value = agreement_value(packet + HEADER);
	if (!value)
	{
		send_control(client, CE_PACKET_CLOSED);
		closed(client, CE_CLIENT_WRONG_ANSWER);
		return;
	}
	ce_key_from_secret(ce_power(value, client->exponent), client->key);
	client->out_sequence = 2;
	client->in_sequence = 2;
	client->state = CE_CLIENT_CONNECTED;
}

static void acknowledged(struct ce_client *client, unsigned int next_expected)
{
	int index;

	for (index = 0; index < CE_CLIENT_OUTGOING; index++)
	{
		struct ce_client_outgoing *slot = &client->outgoing[index];

		/* (a sequence before the next expected one, allowing for the wrap;
		one we never sent is never in a slot) */
		if (slot->used && ((next_expected - slot->sequence - 1) & 0xffff) < 0x8000)
			slot->used = 0;
	}
}

static void deliver(struct ce_client *client, const unsigned char *sealed, int length, int reliable)
{
	unsigned char payload[SEALED_SIZE];
	int payload_length = ce_open(client->key, sealed, length, payload, sizeof(payload));

	if (payload_length < 0)
	{
		client->dropped++;
		return;
	}
	if (client->payload)
		client->payload(client->context, payload, payload_length, reliable);
}

static void reliable_data(struct ce_client *client, const unsigned char *packet, int length)
{
	unsigned char payload[SEALED_SIZE];
	unsigned int sequence;
	int payload_length;

	if (length < HEADER + 4)
		return;
	sequence = ce_read_u16(packet + 3);
	acknowledged(client, ce_read_u16(packet + 5));
	if (sequence != client->in_sequence)
	{
		/* (one already had, or one too early: the server sends it again) */
		send_control(client, CE_PACKET_ACK);
		return;
	}
	payload_length = ce_open(client->key, packet + HEADER, length - HEADER, payload, sizeof(payload));
	if (payload_length < 0)
	{
		/* (not taken: not acknowledged, so it comes again) */
		client->dropped++;
		return;
	}
	client->in_sequence = (client->in_sequence + 1) & 0xffff;
	send_control(client, CE_PACKET_ACK);
	if (client->payload)
		client->payload(client->context, payload, payload_length, 1);
}

void ce_client_packet(struct ce_client *client, const unsigned char *packet, int length, unsigned int now)
{
	if (client->state == CE_CLIENT_IDLE || client->state == CE_CLIENT_CLOSED || !packet || length <= 0)
		return;
	client->heard_time = now;
	if (length >= 3 && packet[0] == 0xfe && packet[1] == 0xfe)
	{
		/* (an unreliable payload that starts FE FE, marked) */
		if (length >= 4 && packet[2] == 0xfe && packet[3] == 0xfe)
		{
			if (client->state == CE_CLIENT_CONNECTED)
				deliver(client, packet + 2, length - 2, 0);
			return;
		}
		switch (packet[2])
		{
		case CE_PACKET_SERVER_CHALLENGE:
			server_challenge(client, packet, length, now);
			break;
		case CE_PACKET_ACCEPT:
			accepted(client, packet, length);
			break;
		case CE_PACKET_DATA:
			if (client->state == CE_CLIENT_CONNECTED)
				reliable_data(client, packet, length);
			break;
		case CE_PACKET_ACK:
			if (client->state == CE_CLIENT_CONNECTED && length >= 5)
				acknowledged(client, ce_read_u16(packet + 3));
			break;
		case CE_PACKET_CLOSED:
			closed(client, CE_CLIENT_CLOSED_BY_SERVER);
			break;
		}
		return;
	}
	if (client->state == CE_CLIENT_CONNECTED)
		deliver(client, packet, length, 0);
}

void ce_client_tick(struct ce_client *client, unsigned int now)
{
	int index, resent;

	if (client->state == CE_CLIENT_CHALLENGING || client->state == CE_CLIENT_RESPONDING)
	{
		if (now - client->started_time >= CE_CLIENT_CONNECT_MILLISECONDS)
		{
			if (client->state == CE_CLIENT_RESPONDING)
				send_control(client, CE_PACKET_CLOSED);
			closed(client, CE_CLIENT_NO_ANSWER);
		}
		else if (now - client->handshake_time >= CE_CLIENT_RESEND_MILLISECONDS)
		{
			client->handshake_time = now;
			client->resends++;
			send_raw(client, client->handshake, client->handshake_length);
		}
		return;
	}
	if (client->state != CE_CLIENT_CONNECTED)
		return;
	if (now - client->heard_time >= CE_CLIENT_IDLE_MILLISECONDS)
	{
		send_control(client, CE_PACKET_CLOSED);
		closed(client, CE_CLIENT_LOST);
		return;
	}
	/* (overdue payloads, the longest waiting first, a few a tick: after a
	stall they go out spread over ticks, not all at once, so a server's
	packet limit (SAPP's packet_limit) never sees a burst) */
	for (resent = 0; resent < CE_CLIENT_RESENDS_PER_TICK; resent++)
	{
		struct ce_client_outgoing *oldest = NULL;

		for (index = 0; index < CE_CLIENT_OUTGOING; index++)
		{
			struct ce_client_outgoing *slot = &client->outgoing[index];

			if (slot->used && now - slot->sent_time >= CE_CLIENT_RESEND_MILLISECONDS &&
				(!oldest || now - slot->sent_time > now - oldest->sent_time))
			{
				oldest = slot;
			}
		}
		if (!oldest)
			break;
		oldest->sent_time = now;
		/* (with what we expect now) */
		ce_write_u16(oldest->packet + 5, client->in_sequence);
		client->resends++;
		send_raw(client, oldest->packet, oldest->length);
	}
}

int ce_client_send(struct ce_client *client, const unsigned char *payload, int length, int reliable, unsigned int now)
{
	struct ce_client_outgoing *slot = NULL;
	int index, sealed;

	if (client->state != CE_CLIENT_CONNECTED || !payload || length <= 0 || length > CE_PACKET_SIZE)
		return 0;
	if (!reliable)
	{
		unsigned char packet[2 + SEALED_SIZE];

		sealed = ce_seal(client->key, payload, length, packet + 2, SEALED_SIZE);
		if (!sealed)
			return 0;
		/* (one that would start FE FE is marked with FE FE first) */
		if (packet[2] == 0xfe && packet[3] == 0xfe)
		{
			packet[0] = 0xfe;
			packet[1] = 0xfe;
			send_raw(client, packet, sealed + 2);
		}
		else
			send_raw(client, packet + 2, sealed);
		return 1;
	}
	for (index = 0; index < CE_CLIENT_OUTGOING; index++)
	{
		if (!client->outgoing[index].used)
		{
			slot = &client->outgoing[index];
			break;
		}
	}
	if (!slot)
		return 0;
	sealed = ce_seal(client->key, payload, length, slot->packet + HEADER, SEALED_SIZE);
	if (!sealed)
		return 0;
	put_header(slot->packet, CE_PACKET_DATA, client->out_sequence, client->in_sequence);
	slot->length = HEADER + sealed;
	slot->sequence = client->out_sequence;
	slot->sent_time = now;
	slot->used = 1;
	client->out_sequence = (client->out_sequence + 1) & 0xffff;
	send_raw(client, slot->packet, slot->length);
	return 1;
}

int ce_client_send_message(struct ce_client *client, const unsigned char *message, int length, unsigned int now)
{
	unsigned char payload[CE_PACKET_SIZE];

	if (!message)
		return 0;
	return ce_client_send(client, payload, ce_payload_from_message(message, length, payload, sizeof(payload)), 1, now);
}

int ce_client_unacknowledged(const struct ce_client *client)
{
	int index, count = 0;

	for (index = 0; index < CE_CLIENT_OUTGOING; index++)
		count += client->outgoing[index].used;
	return count;
}

void ce_client_close(struct ce_client *client)
{
	if (client->state == CE_CLIENT_CHALLENGING || client->state == CE_CLIENT_RESPONDING ||
		client->state == CE_CLIENT_CONNECTED)
	{
		send_control(client, CE_PACKET_CLOSED);
		closed(client, CE_CLIENT_CLOSED_HERE);
	}
}
