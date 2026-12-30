/*
CE_JOIN_FUZZ.C

libFuzzer's entry for our client's join of a Custom Edition server
(port/linux/src/ce_join.c, with ce_reader.c and ce_client.c): what a
server, or anyone posing as one, sends it through a join. Built by
tools/test_host_fuzz.py (target ce_join). Each input is a list of steps
against a fresh join: [kind][length][bytes], the bytes of a step cut at
its length.

  0  a packet from the server as it came (any bytes)
  1  the server's side of the handshake done as a real server does it
  2  a payload the server sealed and sent reliably, in sequence
  3  one game message (the bytes: version first, type last) in such a
     payload: a challenge, a refusal, hold up, begin game, a pong,
     reconnect...
  4  a payload sealed and sent unreliably
  5  the game's settings (our server's writer, the bytes over its fields)
     and begin game, reliably
  6  a step of time (the bytes: milliseconds)
  7  our side: loaded, a payload sent, left, or started again

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_join.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct ce_join join;
static unsigned char last_packet[CE_PACKET_SIZE + 64];
static int last_length;
static unsigned int now;
static unsigned int server_key[4];
static unsigned int server_sequence;
static int have_map;

static void send_function(void *context, const unsigned char *packet, int length)
{
	(void)context;
	if (length > 0 && length <= (int)sizeof(last_packet))
	{
		memcpy(last_packet, packet, (size_t)length);
		last_length = length;
	}
}

static int map_function(void *context, const char *map, unsigned int *checksum)
{
	(void)context;
	if (strlen(map) >= CE_JOIN_MAP_SIZE)
		__builtin_trap();
	*checksum = 0x7b309554u;
	return have_map;
}

static void event_function(void *context, int event, const struct ce_join *which)
{
	(void)context;
	(void)event;
	if (strlen(which->map) >= CE_JOIN_MAP_SIZE)
		__builtin_trap();
}

static void start(unsigned int seed)
{
	struct ce_join_identity identity;

	memset(&identity, 0, sizeof(identity));
	snprintf(identity.name, sizeof(identity.name), "Fuzz");
	memcpy(identity.key, "0123456789abcdef0123456789abcdef", 33);
	ce_join_start(&join, &identity, send_function, map_function, event_function, NULL, NULL, seed, now);
	memset(server_key, 0, sizeof(server_key));
	server_sequence = 2;
}

static void handshake(unsigned char pick)
{
	unsigned char packet[96], theirs[CE_CHALLENGE_SIZE];
	unsigned int random = 1u + pick, exponent, client_value, value;

	if (join.client.state != CE_CLIENT_CHALLENGING || last_length != 7 + CE_CHALLENGE_SIZE)
		return;
	memset(packet, 0, sizeof(packet));
	packet[0] = 0xfe;
	packet[1] = 0xfe;
	packet[2] = CE_PACKET_SERVER_CHALLENGE;
	packet[6] = 1;
	ce_challenge_answer(last_packet + 7, packet + 7, &random);
	ce_challenge_new(&random, theirs);
	memcpy(packet + 7 + CE_CHALLENGE_SIZE, theirs, CE_CHALLENGE_SIZE);
	ce_join_packet(&join, packet, 7 + 2 * CE_CHALLENGE_SIZE, now);
	if (join.client.state != CE_CLIENT_RESPONDING || last_length != 7 + CE_CHALLENGE_SIZE + 20)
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
	value = ce_power(CE_GENERATOR, exponent);
	packet[7 + 13] = (unsigned char)(value >> 16);
	packet[7 + 14] = (unsigned char)(value >> 8);
	packet[7 + 15] = (unsigned char)value;
	ce_join_packet(&join, packet, 7 + 16, now);
}

static void sealed(const unsigned char *payload, int length, int reliable)
{
	unsigned char packet[CE_PACKET_SIZE + 32];
	int sealed_length;

	if (length <= 0)
		return;
	if (!reliable)
	{
		sealed_length = ce_seal(server_key, payload, length, packet + 2, CE_PACKET_SIZE + 4);
		if (!sealed_length)
			return;
		if (packet[2] == 0xfe && packet[3] == 0xfe)
		{
			packet[0] = 0xfe;
			packet[1] = 0xfe;
			ce_join_packet(&join, packet, sealed_length + 2, now);
		}
		else
			ce_join_packet(&join, packet + 2, sealed_length, now);
		return;
	}
	sealed_length = ce_seal(server_key, payload, length, packet + 7, CE_PACKET_SIZE + 4);
	if (!sealed_length)
		return;
	packet[0] = 0xfe;
	packet[1] = 0xfe;
	packet[2] = CE_PACKET_DATA;
	ce_write_u16(packet + 3, server_sequence);
	ce_write_u16(packet + 5, join.client.out_sequence);
	ce_join_packet(&join, packet, 7 + sealed_length, now);
	server_sequence = (server_sequence + 1) & 0xffff;
}

static void settings(const uint8_t *bytes, int length)
{
	static const unsigned char begin_game[] = { 1, 0, 0, 0, 0, 10 };
	struct ce_game_settings game;
	struct ce_payload payload;
	unsigned char out[CE_PACKET_SIZE];
	unsigned char *fields = (unsigned char *)&game;

	ce_game_settings_slayer(&game);
	memcpy(game.map, "bloodgulch", 11);
	if (length > (int)sizeof(game))
		length = (int)sizeof(game);
	if (length > 0)
		memcpy(fields, bytes, (size_t)length);
	game.name[64] = 0;
	game.map[128] = 0;
	game.variant_name[24] = 0;
	{
		int index;

		for (index = 0; index < CE_GAME_PLAYERS; index++)
			game.players[index].name[12] = 0;
	}
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_game_settings(&payload, &game);
	ce_payload_put_message(&payload, begin_game, sizeof(begin_game));
	sealed(out, ce_payload_end(&payload), 1);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	size_t at = 0;

	now = 1000;
	last_length = 0;
	have_map = size ? data[0] & 1 : 1;
	start(7);
	while (at + 2 <= size)
	{
		int kind = data[at] & 7;
		int length = data[at + 1];
		const uint8_t *bytes = data + at + 2;

		if (data[at] & 0x80)
			length *= 8;
		if (at + 2 + (size_t)length > size)
			length = (int)(size - at - 2);
		at += 2 + (size_t)length;
		switch (kind)
		{
		case 0:
			ce_join_packet(&join, bytes, length, now);
			break;
		case 1:
			handshake(length ? bytes[0] : 0);
			break;
		case 2:
			sealed(bytes, length, 1);
			break;
		case 3:
		{
			unsigned char payload[CE_PACKET_SIZE];

			sealed(payload, ce_payload_from_message(bytes, length, payload, sizeof(payload)), 1);
			break;
		}
		case 4:
			sealed(bytes, length, 0);
			break;
		case 5:
			settings(bytes, length);
			break;
		case 6:
			now += length ? (unsigned int)bytes[0] * 256u + (length > 1 ? bytes[1] : 0) : 1000u;
			ce_join_tick(&join, now);
			break;
		case 7:
			switch (length ? bytes[0] % 4 : 0)
			{
			case 0:
				ce_join_loaded(&join, now);
				break;
			case 1:
				ce_join_send(&join, bytes + 1, length - 1, length & 1, now);
				break;
			case 2:
				ce_join_leave(&join);
				break;
			case 3:
				start(length > 1 ? bytes[1] : 0);
				break;
			}
			break;
		}
		now += 33;
		ce_join_tick(&join, now);
	}
	return 0;
}
