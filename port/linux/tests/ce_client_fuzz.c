/*
CE_CLIENT_FUZZ.C

libFuzzer's entry for our client's side of Custom Edition 1.0.10's
connection (port/linux/src/ce_client.c): what a Custom Edition server, or
anyone posing as one, can send it. Built by tools/test_host_fuzz.py
(target ce_client). Each input is a list of steps against a freshly
started connection: [kind][length][bytes], the bytes of a step cut at its
length.

  0  a packet from the server as it came (any bytes)
  1  the server's side of the handshake done as a real server does it (its
     answer to our challenge, then its acceptance), so what follows reaches
     the enciphered paths; the step's first byte picks its exponent
  2  a payload the server sealed and sent reliably, in sequence
  3  the same with the sequence from the step's first two bytes
  4  the same, unreliably
  5  the same, marked with FE FE
  6  an acknowledgement, its number from the bytes
  7  our side: a payload sent (reliably or not), a message, a step of time,
     closed, or started again, chosen by the bytes

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_client.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct ce_client client;
static unsigned char last_packet[CE_PACKET_SIZE + 64];
static int last_length;
static unsigned int now;
/* the server's side, as the fuzzer plays it */
static unsigned int server_key[4];
static unsigned int server_sequence;
static unsigned long long delivered;

static void send_function(void *context, const unsigned char *packet, int length)
{
	(void)context;
	if (length > 0 && length <= (int)sizeof(last_packet))
	{
		memcpy(last_packet, packet, (size_t)length);
		last_length = length;
	}
}

static void payload_function(void *context, const unsigned char *payload, int length, int reliable)
{
	(void)context;
	(void)reliable;
	/* (every byte it was given is there to read) */
	if (length > 0)
		delivered += payload[0] + payload[length - 1];
	if (length < 0 || length > CE_PACKET_SIZE + 4)
		__builtin_trap();
}

static void start(unsigned int seed)
{
	ce_client_start(&client, send_function, payload_function, NULL, seed, now);
	memset(server_key, 0, sizeof(server_key));
	server_sequence = 2;
}

static void handshake(unsigned char pick)
{
	unsigned char packet[96], theirs[CE_CHALLENGE_SIZE];
	unsigned int random = 1u + pick, exponent, client_value;

	if (client.state != CE_CLIENT_CHALLENGING || last_length != 7 + CE_CHALLENGE_SIZE)
		return;
	memset(packet, 0, sizeof(packet));
	packet[0] = 0xfe;
	packet[1] = 0xfe;
	packet[2] = CE_PACKET_SERVER_CHALLENGE;
	packet[6] = 1;
	ce_challenge_answer(last_packet + 7, packet + 7, &random);
	ce_challenge_new(&random, theirs);
	memcpy(packet + 7 + CE_CHALLENGE_SIZE, theirs, CE_CHALLENGE_SIZE);
	ce_client_packet(&client, packet, 7 + 2 * CE_CHALLENGE_SIZE, now);
	if (client.state != CE_CLIENT_RESPONDING || last_length != 7 + CE_CHALLENGE_SIZE + 20)
		return;
	client_value = ((unsigned int)last_packet[7 + CE_CHALLENGE_SIZE + 13] << 16) |
		((unsigned int)last_packet[7 + CE_CHALLENGE_SIZE + 14] << 8) | last_packet[7 + CE_CHALLENGE_SIZE + 15];
	exponent = 2 + pick;
	ce_key_from_secret(ce_power(client_value, exponent), server_key);
	memset(packet, 0, 7 + 16);
	packet[0] = 0xfe;
	packet[1] = 0xfe;
	packet[2] = CE_PACKET_ACCEPT;
	packet[4] = 1;
	packet[6] = 2;
	{
		unsigned int value = ce_power(CE_GENERATOR, exponent);

		packet[7 + 13] = (unsigned char)(value >> 16);
		packet[7 + 14] = (unsigned char)(value >> 8);
		packet[7 + 15] = (unsigned char)value;
	}
	ce_client_packet(&client, packet, 7 + 16, now);
}

static void sealed(int kind, const uint8_t *bytes, int length)
{
	unsigned char packet[CE_PACKET_SIZE + 32];
	int sealed_length, sequence = (int)server_sequence;

	if (kind == 3)
	{
		if (length < 2)
			return;
		sequence = (bytes[0] << 8) | bytes[1];
		bytes += 2;
		length -= 2;
	}
	if (kind == 4 || kind == 5)
	{
		sealed_length = ce_seal(server_key, bytes, length, packet + 2, CE_PACKET_SIZE + 4);
		if (!sealed_length)
			return;
		if (kind == 5)
		{
			packet[0] = 0xfe;
			packet[1] = 0xfe;
			ce_client_packet(&client, packet, sealed_length + 2, now);
		}
		else
			ce_client_packet(&client, packet + 2, sealed_length, now);
		return;
	}
	sealed_length = ce_seal(server_key, bytes, length, packet + 7, CE_PACKET_SIZE + 4);
	if (!sealed_length)
		return;
	packet[0] = 0xfe;
	packet[1] = 0xfe;
	packet[2] = CE_PACKET_DATA;
	ce_write_u16(packet + 3, (unsigned int)sequence);
	ce_write_u16(packet + 5, client.out_sequence);
	ce_client_packet(&client, packet, 7 + sealed_length, now);
	if (kind == 2)
		server_sequence = (server_sequence + 1) & 0xffff;
}

static void ours(const uint8_t *bytes, int length)
{
	int choice = length ? bytes[0] % 6 : 0;

	if (length)
	{
		bytes++;
		length--;
	}
	switch (choice)
	{
	case 0:
	case 1:
		ce_client_send(&client, bytes, length, choice, now);
		break;
	case 2:
		ce_client_send_message(&client, bytes, length, now);
		break;
	case 3:
		now += length ? (unsigned int)bytes[0] * 256u + (length > 1 ? bytes[1] : 0) : 1000u;
		ce_client_tick(&client, now);
		break;
	case 4:
		ce_client_close(&client);
		break;
	case 5:
		start(length ? bytes[0] : 0);
		break;
	}
	if (ce_client_unacknowledged(&client) > CE_CLIENT_OUTGOING)
		__builtin_trap();
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	size_t at = 0;

	now = 1000;
	last_length = 0;
	start(7);
	while (at + 2 <= size)
	{
		int kind = data[at] & 7;
		int length = data[at + 1];
		const uint8_t *bytes = data + at + 2;

		/* (a long packet: the length byte counts 8 bytes a step) */
		if (data[at] & 0x80)
			length *= 8;
		if (at + 2 + (size_t)length > size)
			length = (int)(size - at - 2);
		at += 2 + (size_t)length;
		switch (kind)
		{
		case 0:
			ce_client_packet(&client, bytes, length, now);
			break;
		case 1:
			handshake(length ? bytes[0] : 0);
			break;
		case 2:
		case 3:
		case 4:
		case 5:
			sealed(kind, bytes, length);
			break;
		case 6:
		{
			unsigned char ack[5] = { 0xfe, 0xfe, CE_PACKET_ACK, length > 0 ? bytes[0] : 0, length > 1 ? bytes[1] : 0 };

			ce_client_packet(&client, ack, 5, now);
			break;
		}
		case 7:
			ours(bytes, length);
			break;
		}
		now += 33;
		ce_client_tick(&client, now);
	}
	return 0;
}
