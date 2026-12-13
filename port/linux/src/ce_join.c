/*
CE_JOIN.C

Our client joining a Custom Edition 1.0.10 server (ce_join.h), as our
captures of the 1.0.10 client joining Custom Edition's own server show it:

  server  new client challenge (4): a 7-letter challenge, at 9 whether it
          sends the compact motion, at 13 our machine number, from 18
          the map's name
  client  join request (14) and map is precached (21) in one payload
  server  game settings (delta 33) and begin game (10), or machine
          rejected (6) with a reason, or "the game is ending, hold up" (7)
  client  loaded (26) once the map is up; then, unreliably, a ping (1,
          our time) and a keep-alive (delta 52, one 8-bit 0) each 3 seconds
  server  pong (3: our time back and its own), game over (25), the scores'
          keep-alive (13), reconnect (33: a delay in milliseconds, then we
          connect again for the next game)

The join request (146 bytes): version 1, "message in a bot" (16), the
password (9 big-endian 16-bit characters), the CD key field (73: 32 hex
digits, an 8-hex-digit nonce, a 32-hex-digit digest, a NUL), a 1, the
name (12 16-bit characters), ff ff ff ff 00 00 ff ff, the answer (32 bits)
and its type, 14. The answer is the map's checksum, as 4 little-endian
bytes, with the challenge's letters XORed in turn over them, sent
big-endian: our capture's bloodgulch (0x7B309554) and "pcrhxfj" gave
13 28 90 5c.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ce_join.h"

#include <string.h>

enum
{
	MESSAGE_CLIENT_PING = 1,
	MESSAGE_SERVER_PONG = 3,
	MESSAGE_NEW_CLIENT_CHALLENGE = 4,
	MESSAGE_MACHINE_REJECTED = 6,
	MESSAGE_HOLD_UP = 7,
	MESSAGE_BEGIN_GAME = 10,
	MESSAGE_POSTGAME_KEEP_ALIVE = 13,
	MESSAGE_JOIN_GAME_REQUEST = 14,
	MESSAGE_MAP_IS_PRECACHED = 21,
	MESSAGE_GAME_OVER = 25,
	MESSAGE_CLIENT_LOADED = 26,
	MESSAGE_RECONNECT = 33,
	/* a client leaving the game: its player's removal (the player as the
	game settings' roster has it), then its leave (our capture of the 1.0.10
	client quitting a game: both in one reliable payload, then the close once
	the server has acknowledged it) */
	MESSAGE_REMOVE_PLAYER = 29,
	MESSAGE_LEAVING = 30,
	REMOVE_PLAYER_SIZE = 34,
	LEAVING_SIZE = 6,
	/* the leave's acknowledgement waited for, at most */
	LEAVE_MILLISECONDS = 1000,

	DELTA_CLIENT_KEEP_ALIVE = 52,

	JOIN_REQUEST_SIZE = 146,
	PRECACHED_SIZE = 258,
	/* a reconnect's delay, kept within these (never two connections
	within a second: a server can ban an address that joins too often) */
	RECONNECT_LEAST = 1000,
	RECONNECT_MOST = 5000,
	/* a round trip longer than this is no measure */
	PING_MOST = 60000,
};

static const char hex_digits[] = "0123456789abcdef";

static unsigned int read_u32_be(const unsigned char *data)
{
	return ((unsigned int)data[0] << 24) | ((unsigned int)data[1] << 16) | ((unsigned int)data[2] << 8) | data[3];
}

static void write_u32_be(unsigned char *data, unsigned int value)
{
	data[0] = (unsigned char)(value >> 24);
	data[1] = (unsigned char)(value >> 16);
	data[2] = (unsigned char)(value >> 8);
	data[3] = (unsigned char)value;
}

static void put_hex(char *out, unsigned int value)
{
	int index;

	for (index = 0; index < 8; index++)
		out[index] = hex_digits[(value >> (28 - index * 4)) & 15];
}

void ce_join_new_key(const unsigned char random[16], char key[33])
{
	int index;

	for (index = 0; index < 16; index++)
	{
		key[index * 2] = hex_digits[random[index] >> 4];
		key[index * 2 + 1] = hex_digits[random[index] & 15];
	}
	key[32] = 0;
}

unsigned int ce_join_answer(unsigned int checksum, const char challenge[7])
{
	unsigned char bytes[4];
	int index;

	bytes[0] = (unsigned char)checksum;
	bytes[1] = (unsigned char)(checksum >> 8);
	bytes[2] = (unsigned char)(checksum >> 16);
	bytes[3] = (unsigned char)(checksum >> 24);
	for (index = 0; index < 7; index++)
		bytes[index % 4] ^= (unsigned char)challenge[index];
	return (unsigned int)bytes[0] | ((unsigned int)bytes[1] << 8) | ((unsigned int)bytes[2] << 16) |
		((unsigned int)bytes[3] << 24);
}

static void put_wide(unsigned char *out, const char *text, int most)
{
	int index;

	for (index = 0; index < most && text[index]; index++)
	{
		unsigned char character = (unsigned char)text[index];

		out[index * 2] = 0;
		out[index * 2 + 1] = character >= 0x20 && character < 0x7f ? character : '?';
	}
}

int ce_join_request(const struct ce_join_identity *identity, int machine, unsigned int answer, unsigned int nonce,
	const char challenge[7], unsigned char out[146])
{
	unsigned char mixed[33 + 8 + 7];
	char *field = (char *)out + 35;
	int index;

	memset(out, 0, JOIN_REQUEST_SIZE);
	out[0] = CE_MESSAGE_VERSION;
	memcpy(out + 1, "message in a bot", 16);
	put_wide(out + 17, identity->password, 9);
	/* (the CD key field: our number, a nonce, and a digest over them and the
	challenge in its place; a master holding real keys can tell it's none) */
	for (index = 0; index < 32; index++)
	{
		char digit = identity->key[index];

		field[index] = (digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f') ? digit : '0';
	}
	put_hex(field + 32, nonce);
	memcpy(mixed, field, 40);
	memcpy(mixed + 40, challenge, 7);
	for (index = 0; index < 4; index++)
	{
		mixed[40 + 7] = (unsigned char)index;
		put_hex(field + 40 + index * 8, ce_crc32(mixed, 48));
	}
	out[108] = 1;
	/* (the player: name, color and icon (none), the machine the server gave
	us (its challenge's byte 13: the server refuses a join that names
	another one, as "game full"), controller 0, team and list slot none) */
	put_wide(out + 109, identity->name, 12);
	memset(out + 133, 0xff, 4);
	out[137] = (unsigned char)machine;
	out[139] = 0xff;
	out[140] = 0xff;
	write_u32_be(out + 141, answer);
	out[145] = MESSAGE_JOIN_GAME_REQUEST;
	return JOIN_REQUEST_SIZE;
}

/* ---------- the session */

static void ce_join_tell(struct ce_join *join, int event)
{
	if (join->event)
		join->event(join->context, event, join);
}

static void end(struct ce_join *join, int reason)
{
	if (join->state == CE_JOIN_ENDED)
		return;
	ce_client_close(&join->client);
	join->state = CE_JOIN_ENDED;
	join->ended_reason = reason;
	ce_join_tell(join, CE_JOIN_EVENT_ENDED);
}

/* the connection closed by us, to connect again at a time */
static void wait_then_connect(struct ce_join *join, unsigned int delay)
{
	ce_client_close(&join->client);
	join->state = CE_JOIN_WAITING;
	join->wait_until = join->now + delay;
	join->have_settings = 0;
	ce_join_tell(join, CE_JOIN_EVENT_WAITING);
}

static void send_join(struct ce_join *join, const unsigned char *message, int length)
{
	unsigned char request[JOIN_REQUEST_SIZE], precached[PRECACHED_SIZE], payload[CE_PACKET_SIZE];
	char challenge[7];
	unsigned int checksum;
	struct ce_bits bits;
	int index, map_length = 0;

	memcpy(challenge, message + 1, 7);
	join->machine = message[13];
	join->compact = message[9] == 1;
	/* (the map's name: from 18 to its NUL, printable) */
	while (18 + map_length < length - 1 && message[18 + map_length] && map_length < CE_JOIN_MAP_SIZE - 1)
	{
		unsigned char character = message[18 + map_length];

		/* (a name the server chose, used to find a file: letters, digits,
		'_', '-' and '.', never first, never two together) */
		if (!((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
			(character >= '0' && character <= '9') || character == '_' || character == '-' ||
			(character == '.' && map_length > 0 && join->map[map_length - 1] != '.')))
		{
			end(join, CE_JOIN_NO_MAP);
			return;
		}
		join->map[map_length++] = (char)character;
	}
	join->map[map_length] = 0;
	ce_join_tell(join, CE_JOIN_EVENT_MAP);
	if (!map_length || !join->map_checksum || !join->map_checksum(join->context, join->map, &checksum))
	{
		end(join, CE_JOIN_NO_MAP);
		return;
	}
	ce_join_request(&join->identity, join->machine, ce_join_answer(checksum, challenge), ce_random(&join->random),
		challenge, request);
	memset(precached, 0, sizeof(precached));
	precached[0] = CE_MESSAGE_VERSION;
	memcpy(precached + 1, join->map, (size_t)map_length);
	precached[PRECACHED_SIZE - 1] = MESSAGE_MAP_IS_PRECACHED;
	/* (both in one payload, as the 1.0.10 client sends them) */
	memset(payload, 0, sizeof(payload));
	ce_bits_begin(&bits, payload, sizeof(payload));
	ce_bits_write(&bits, 11, 0);
	ce_bits_write(&bits, 1, 0);
	ce_bits_write(&bits, 16, CE_MESSAGE_FLAGS | ((JOIN_REQUEST_SIZE + 2) << 4));
	for (index = 0; index < JOIN_REQUEST_SIZE; index++)
		ce_bits_write(&bits, 8, request[index]);
	ce_bits_write(&bits, 1, 0);
	ce_bits_write(&bits, 16, CE_MESSAGE_FLAGS | ((PRECACHED_SIZE + 2) << 4));
	for (index = 0; index < PRECACHED_SIZE; index++)
		ce_bits_write(&bits, 8, precached[index]);
	{
		int total = (bits.position + 7) / 8;

		bits.position = 0;
		ce_bits_write(&bits, 11, (unsigned int)total);
		ce_client_send(&join->client, payload, total, 1, join->now);
	}
	join->state = CE_JOIN_ASKING;
	join->asked_time = join->now;
}

static void on_message(void *context, const unsigned char *message, int length)
{
	struct ce_join *join = context;
	int type = message[length - 1];

	if (join->state == CE_JOIN_ENDED || join->state == CE_JOIN_WAITING || message[0] != CE_MESSAGE_VERSION)
		return;
	switch (type)
	{
	case MESSAGE_NEW_CLIENT_CHALLENGE:
		if (join->state == CE_JOIN_CONNECTING && length >= 20)
			send_join(join, message, length);
		break;
	case MESSAGE_MACHINE_REJECTED:
		if (length == 6)
		{
			join->refusal = (int)read_u32_be(message + 1);
			end(join, CE_JOIN_REFUSED);
		}
		break;
	case MESSAGE_HOLD_UP:
		if (join->state == CE_JOIN_CONNECTING || join->state == CE_JOIN_ASKING)
		{
			if (++join->hold_ups >= CE_JOIN_HOLD_UP_TRIES)
				end(join, CE_JOIN_HELD_UP);
			else
				wait_then_connect(join, CE_JOIN_HOLD_UP_RETRY_MILLISECONDS);
		}
		break;
	case MESSAGE_BEGIN_GAME:
		if (join->state == CE_JOIN_ASKING && join->have_settings)
		{
			join->state = CE_JOIN_LOADING;
			join->hold_ups = 0;
			join->game_over = 0;
			ce_join_tell(join, CE_JOIN_EVENT_BEGIN);
		}
		break;
	case MESSAGE_SERVER_PONG:
		if (length == 10)
		{
			unsigned int round_trip = join->now - read_u32_be(message + 1);

			if (round_trip < PING_MOST)
			{
				join->ping = (int)round_trip;
				ce_join_tell(join, CE_JOIN_EVENT_PING);
			}
		}
		break;
	case MESSAGE_GAME_OVER:
		if (!join->game_over && (join->state == CE_JOIN_PLAYING || join->state == CE_JOIN_LOADING))
		{
			join->game_over = 1;
			ce_join_tell(join, CE_JOIN_EVENT_GAME_OVER);
		}
		break;
	case MESSAGE_RECONNECT:
		if (length == 10 && (join->state == CE_JOIN_PLAYING || join->state == CE_JOIN_LOADING))
		{
			unsigned int delay = read_u32_be(message + 5);

			if (delay < RECONNECT_LEAST)
				delay = RECONNECT_LEAST;
			if (delay > RECONNECT_MOST)
				delay = RECONNECT_MOST;
			wait_then_connect(join, delay);
		}
		break;
	}
}

static void on_settings(void *context, const struct ce_game_settings *settings)
{
	struct ce_join *join = context;

	if (join->state == CE_JOIN_ENDED || join->state == CE_JOIN_WAITING)
		return;
	join->settings = *settings;
	join->have_settings = 1;
	ce_join_tell(join, CE_JOIN_EVENT_SETTINGS);
}

static void on_payload(void *context, const unsigned char *payload, int length, int reliable)
{
	struct ce_join *join = context;
	struct ce_reader_visitor visitor;

	memset(&visitor, 0, sizeof(visitor));
	visitor.message = on_message;
	visitor.game_settings = on_settings;
	visitor.compact = join->compact;
	ce_read_server_payload(payload, length, &visitor, join);
	/* (the game's stream, for the game) */
	if (join->payload && (join->state == CE_JOIN_LOADING || join->state == CE_JOIN_PLAYING))
		join->payload(join->context, payload, length, reliable);
}

static void client_send(void *context, const unsigned char *packet, int length)
{
	struct ce_join *join = context;

	if (join->send)
		join->send(join->context, packet, length);
}

static void start_connection(struct ce_join *join)
{
	join->state = CE_JOIN_CONNECTING;
	join->have_settings = 0;
	join->game_over = 0;
	ce_client_start(&join->client, client_send, on_payload, join, ce_random(&join->random), join->now);
}

/* the install's number: 32 lowercase hex digits, not all zero */
static int key_valid(const char *key)
{
	int index, nonzero = 0;

	for (index = 0; index < 32; index++)
	{
		char digit = key[index];

		if (!((digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f')))
			return 0;
		nonzero |= digit != '0';
	}
	return key[32] == 0 && nonzero;
}

int ce_join_start(struct ce_join *join, const struct ce_join_identity *identity, ce_join_send_function send,
	ce_join_map_function map_checksum, ce_join_event_function event, ce_join_payload_function payload,
	void *context, unsigned int seed, unsigned int now)
{
	memset(join, 0, sizeof(*join));
	join->identity = *identity;
	join->identity.name[sizeof(join->identity.name) - 1] = 0;
	join->identity.password[sizeof(join->identity.password) - 1] = 0;
	join->identity.key[sizeof(join->identity.key) - 1] = 0;
	join->send = send;
	join->map_checksum = map_checksum;
	join->event = event;
	join->payload = payload;
	join->context = context;
	join->random = seed;
	join->now = now;
	join->ping = -1;
	ce_random(&join->random);
	if (!key_valid(join->identity.key))
	{
		join->state = CE_JOIN_ENDED;
		join->ended_reason = CE_JOIN_BAD_KEY;
		return 0;
	}
	start_connection(join);
	return 1;
}

void ce_join_packet(struct ce_join *join, const unsigned char *packet, int length, unsigned int now)
{
	join->now = now;
	if (join->state == CE_JOIN_ENDED || join->state == CE_JOIN_WAITING || join->state == CE_JOIN_IDLE)
		return;
	ce_client_packet(&join->client, packet, length, now);
}

static void send_ping(struct ce_join *join)
{
	unsigned char message[6], payload[16];

	message[0] = CE_MESSAGE_VERSION;
	write_u32_be(message + 1, join->now);
	message[5] = MESSAGE_CLIENT_PING;
	ce_client_send(&join->client, payload, ce_payload_from_message(message, sizeof(message), payload, sizeof(payload)), 0,
		join->now);
	join->ping_time = join->now;
}

static void send_keep_alive(struct ce_join *join)
{
	unsigned char payload[4];
	struct ce_bits bits;

	/* (a delta of every field, its type, its one 8-bit field 0) */
	memset(payload, 0, sizeof(payload));
	ce_bits_begin(&bits, payload, sizeof(payload));
	ce_bits_write(&bits, 11, sizeof(payload));
	ce_bits_write(&bits, 1, 1);
	ce_bits_write(&bits, 1, 0);
	ce_bits_write(&bits, 6, DELTA_CLIENT_KEEP_ALIVE);
	ce_bits_write(&bits, 8, 0);
	ce_client_send(&join->client, payload, sizeof(payload), 0, join->now);
	join->keep_alive_time = join->now;
}

void ce_join_tick(struct ce_join *join, unsigned int now)
{
	join->now = now;
	if (join->state == CE_JOIN_ENDED || join->state == CE_JOIN_IDLE)
		return;
	if (join->state == CE_JOIN_WAITING)
	{
		if ((int)(now - join->wait_until) >= 0)
			start_connection(join);
		return;
	}
	ce_client_tick(&join->client, now);
	if (join->state == CE_JOIN_ENDED || join->state == CE_JOIN_WAITING)
		return;
	/* (leaving: closed once the server has our leave, or after a while) */
	if (join->leaving)
	{
		if (!ce_client_unacknowledged(&join->client) || now - join->leave_time >= LEAVE_MILLISECONDS ||
			join->client.state == CE_CLIENT_CLOSED)
		{
			end(join, CE_JOIN_LEFT);
		}
		return;
	}
	if (join->client.state == CE_CLIENT_CLOSED)
	{
		join->connection_reason = join->client.closed_reason;
		end(join, CE_JOIN_CONNECTION);
		return;
	}
	if (join->state == CE_JOIN_ASKING && now - join->asked_time >= CE_JOIN_ANSWER_MILLISECONDS)
	{
		end(join, CE_JOIN_NO_ANSWER);
		return;
	}
	if (join->state == CE_JOIN_PLAYING)
	{
		if (now - join->ping_time >= CE_JOIN_PING_MILLISECONDS)
			send_ping(join);
		if (now - join->keep_alive_time >= CE_JOIN_KEEP_ALIVE_MILLISECONDS)
			send_keep_alive(join);
	}
}

void ce_join_loaded(struct ce_join *join, unsigned int now)
{
	static const unsigned char loaded[] = { CE_MESSAGE_VERSION, 0, 0, 0, 0, MESSAGE_CLIENT_LOADED };

	join->now = now;
	if (join->state != CE_JOIN_LOADING)
		return;
	ce_client_send_message(&join->client, loaded, sizeof(loaded), now);
	join->state = CE_JOIN_PLAYING;
	/* (the first ping at once, as the 1.0.10 client does; the keep-alive
	a period later) */
	send_ping(join);
	join->keep_alive_time = now;
}

int ce_join_send(struct ce_join *join, const unsigned char *payload, int length, int reliable, unsigned int now)
{
	join->now = now;
	if (join->state != CE_JOIN_PLAYING || join->leaving)
		return 0;
	return ce_client_send(&join->client, payload, length, reliable, now);
}

/* our player's removal, as the 1.0.10 client sends it: the version, the
name (12 big-endian 16-bit characters), color, icon (none), machine,
controller, team and roster slot, then the type */
static int remove_player_message(const struct ce_join *join, unsigned char out[REMOVE_PLAYER_SIZE])
{
	int slot, index;

	for (slot = 0; slot < CE_GAME_PLAYERS; slot++)
	{
		const struct ce_network_player *player = &join->settings.players[slot];

		if (!player->name[0] || player->machine != join->machine)
			continue;
		memset(out, 0, REMOVE_PLAYER_SIZE);
		out[0] = CE_MESSAGE_VERSION;
		for (index = 0; index < 12 && player->name[index]; index++)
			out[2 + index * 2] = (unsigned char)player->name[index];
		out[25] = (unsigned char)((unsigned int)player->color >> 8);
		out[26] = (unsigned char)player->color;
		out[27] = 0xff;
		out[28] = 0xff;
		out[29] = (unsigned char)player->machine;
		out[30] = (unsigned char)player->controller;
		out[31] = (unsigned char)player->team;
		out[32] = (unsigned char)slot;
		out[REMOVE_PLAYER_SIZE - 1] = MESSAGE_REMOVE_PLAYER;
		return 1;
	}
	return 0;
}

void ce_join_leave(struct ce_join *join)
{
	unsigned char remove[REMOVE_PLAYER_SIZE], leaving[LEAVING_SIZE] = { CE_MESSAGE_VERSION, 0, 0, 0, 0, MESSAGE_LEAVING };
	unsigned char payload[CE_PACKET_SIZE];
	struct ce_bits bits;
	int index, have_player;

	/* (in a game: said first, as the 1.0.10 client says it, and the close
	once the server has it (ce_join_tick); else closed at once) */
	if (join->leaving || (join->state != CE_JOIN_PLAYING && join->state != CE_JOIN_LOADING))
	{
		if (!join->leaving)
			end(join, CE_JOIN_LEFT);
		return;
	}
	have_player = remove_player_message(join, remove);
	memset(payload, 0, sizeof(payload));
	ce_bits_begin(&bits, payload, sizeof(payload));
	ce_bits_write(&bits, 11, 0);
	if (have_player)
	{
		ce_bits_write(&bits, 1, 0);
		ce_bits_write(&bits, 16, CE_MESSAGE_FLAGS | ((REMOVE_PLAYER_SIZE + 2) << 4));
		for (index = 0; index < REMOVE_PLAYER_SIZE; index++)
			ce_bits_write(&bits, 8, remove[index]);
	}
	ce_bits_write(&bits, 1, 0);
	ce_bits_write(&bits, 16, CE_MESSAGE_FLAGS | ((LEAVING_SIZE + 2) << 4));
	for (index = 0; index < LEAVING_SIZE; index++)
		ce_bits_write(&bits, 8, leaving[index]);
	{
		int total = (bits.position + 7) / 8;

		bits.position = 0;
		ce_bits_write(&bits, 11, (unsigned int)total);
		if (!ce_client_send(&join->client, payload, total, 1, join->now))
		{
			end(join, CE_JOIN_LEFT);
			return;
		}
	}
	join->leaving = 1;
	join->leave_time = join->now;
}
