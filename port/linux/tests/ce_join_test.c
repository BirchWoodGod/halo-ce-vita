/*
CE_JOIN_TEST.C

Tests our client's join of a Custom Edition 1.0.10 server
(port/linux/src/ce_join.c, ce_reader.c, ce_map_checksum.c) against our
dedicated server's side of the wire (server/platform/ce_transport.c,
ce_messages.c), with a stand-in for the server's game that takes or
refuses joins as server_ce.c does, in one process on a made-up clock with
packets lost on the way. Also the known values from our captures of
Custom Edition 1.0.10's client and server. Run by tools/test_ce_client.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_join.h"
#include "../src/ce_map_checksum.h"
#include "../../../server/platform/ce_transport.h"

#include <math.h>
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
static unsigned int now = 5000;
static unsigned int loss_random = 3;
static int loss;
static struct sockaddr_in client_address;
static struct ce_join join;
static int have_map = 1;
static int events[16];
static int connections;
/* the stand-in game: takes joins (1) or not */
static int game_takes = 1;
static struct ce_event last_join;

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
	if (length == 39 && packet[0] == 0xfe && packet[1] == 0xfe && packet[2] == 1)
		connections++;
	push(&to_server, packet, length);
}

static int map_checksum(void *context, const char *map, unsigned int *checksum)
{
	(void)context;
	*checksum = 0x7b309554u;
	return have_map && !strcmp(map, "bloodgulch");
}

static void on_event(void *context, int event, const struct ce_join *which)
{
	(void)context;
	(void)which;
	if (event > 0 && event < 16)
		events[event]++;
}

static void notice(const char *format, const char *a)
{
	if (getenv("CE_CLIENT_TEST_VERBOSE"))
	{
		fprintf(stderr, format, a);
		fputc('\n', stderr);
	}
}

/* the server's game: a join taken with the settings of a free-for-all
Slayer game on bloodgulch and begin game, as server_ce.c's accept_join */
static void game(void)
{
	struct ce_event event;

	while (ce_transport_next_event(&event))
	{
		if (event.type != CE_EVENT_JOIN)
			continue;
		last_join = event;
		if (!game_takes)
		{
			ce_transport_refuse(event.peer, CE_REJECT_FULL);
			continue;
		}
		{
			static const unsigned char begin_game[] = { 1, 0, 0, 0, 0, CE_MESSAGE_BEGIN_GAME };
			struct ce_game_settings settings;
			struct ce_payload payload;
			unsigned char out[CE_PACKET_SIZE];

			ce_game_settings_slayer(&settings);
			snprintf(settings.name, sizeof(settings.name), "test server");
			snprintf(settings.map, sizeof(settings.map), "bloodgulch");
			snprintf(settings.players[0].name, sizeof(settings.players[0].name), "%s", event.name);
			settings.players[0].machine = event.peer;
			settings.player_count = 1;
			ce_payload_begin(&payload, out, sizeof(out));
			ce_payload_put_game_settings(&payload, &settings);
			ce_payload_put_message(&payload, begin_game, sizeof(begin_game));
			CHECK(ce_transport_accept(event.peer, out, ce_payload_end(&payload)));
		}
	}
}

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
		ce_join_packet(&join, taken.packets[index].data, taken.packets[index].length, now);
	game();
	now += TICK;
	ce_transport_update(now);
	ce_join_tick(&join, now);
	if (join.state == CE_JOIN_LOADING)
		ce_join_loaded(&join, now);
}

static void reset(int loss_percent, int accept)
{
	struct ce_event event;
	struct ce_join_identity identity;
	static const unsigned char random[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };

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
	memset(events, 0, sizeof(events));
	memset(&last_join, 0, sizeof(last_join));
	connections = 0;
	have_map = 1;
	game_takes = 1;
	now += 100000;
	memset(&identity, 0, sizeof(identity));
	snprintf(identity.name, sizeof(identity.name), "Chupa");
	ce_join_new_key(random, identity.key);
	CHECK(ce_join_start(&join, &identity, client_send, map_checksum, on_event, NULL, NULL, 42u + (unsigned int)loss_percent,
		now));
}

static int run_until(int state, int ticks)
{
	while (ticks-- > 0 && join.state != state)
		tick();
	return join.state == state;
}

static int leave_messages_sent(void);

/* ---------- known values */

static int from_hex(const char *hex, unsigned char *out, int size)
{
	int length = 0;

	while (hex[0] && hex[1] && length < size)
	{
		sscanf(hex, "%2hhx", &out[length++]);
		hex += 2;
	}
	return length;
}

static void test_answer_and_request_match_capture(void)
{
	/* (our capture of the 1.0.10 client's join: bloodgulch, challenge
	"pcrhxfj", its request, with its CD key field (number, nonce,
	digest) replaced by made-up digits) */
	static const char captured[] =
		"016d65737361676520696e206120626f740000000000000000000000000000000000003031323334353637383961626364656630313233"
		"34353637383961626364656631323334616263646665646362613938373635343332313066656463626139383736353433323130000100"
		"0000000000000000000000000000000000000000000000ffffffff0000ffff1328905c0e";
	unsigned char real[146], ours[146];
	struct ce_join_identity identity;
	int index;

	CHECK(ce_join_answer(0x7b309554u, "pcrhxfj") == 0x1328905cu);
	CHECK(from_hex(captured, real, sizeof(real)) == 146);
	memset(&identity, 0, sizeof(identity));
	memcpy(identity.key, real + 35, 32);
	CHECK(ce_join_request(&identity, 0, 0x1328905cu, 0x1234abcdu, "pcrhxfj", ours) == 146);
	/* (all but the digest: the nonce, our number, the layout around them) */
	CHECK(!memcmp(ours, real, 35 + 40));
	CHECK(!memcmp(ours + 107, real + 107, 146 - 107));
	for (index = 35; index < 107; index++)
		CHECK((ours[index] >= '0' && ours[index] <= '9') || (ours[index] >= 'a' && ours[index] <= 'f'));
	/* (a second machine names itself: the server refuses one that doesn't) */
	CHECK(ce_join_request(&identity, 1, 0x1328905cu, 0x1234abcdu, "pcrhxfj", ours) == 146);
	CHECK(ours[137] == 1 && ours[138] == 0 && ours[136] == 0xff && ours[139] == 0xff);
}

/* what the reader gave */
static int read_messages[64];
static int read_message_count;
static struct ce_game_settings read_settings;
static int read_settings_count;
static int read_keep_alive_count;
static int read_keep_alive_slots[CE_KEEP_ALIVE_ENTRIES];
static unsigned int read_keep_alive_values[CE_KEEP_ALIVE_ENTRIES];
static int read_unknown = -1;
/* (the deltas read, in turn) */
static struct ce_delta read_deltas[24];
static int read_delta_count;
static int read_compact;

static void read_message(void *context, const unsigned char *message, int length)
{
	(void)context;
	if (read_message_count < 64)
		read_messages[read_message_count++] = message[length - 1];
}

static void read_game_settings(void *context, const struct ce_game_settings *settings)
{
	(void)context;
	read_settings = *settings;
	read_settings_count++;
}

static void read_keep_alive(void *context, int count, const int slots[CE_KEEP_ALIVE_ENTRIES],
	const unsigned int values[CE_KEEP_ALIVE_ENTRIES])
{
	(void)context;
	read_keep_alive_count = count;
	memcpy(read_keep_alive_slots, slots, sizeof(read_keep_alive_slots));
	memcpy(read_keep_alive_values, values, sizeof(read_keep_alive_values));
}

static void read_unknown_delta(void *context, int type, int some_fields)
{
	(void)context;
	(void)some_fields;
	read_unknown = type;
}

static void read_delta(void *context, const struct ce_delta *delta)
{
	(void)context;
	if (read_delta_count < 24)
		read_deltas[read_delta_count++] = *delta;
}

static int read_payload(const unsigned char *payload, int length)
{
	struct ce_reader_visitor visitor;

	memset(&visitor, 0, sizeof(visitor));
	visitor.message = read_message;
	visitor.game_settings = read_game_settings;
	visitor.server_keep_alive = read_keep_alive;
	visitor.delta = read_delta;
	visitor.unknown_delta = read_unknown_delta;
	visitor.compact = read_compact;
	read_message_count = 0;
	read_settings_count = 0;
	read_keep_alive_count = 0;
	read_delta_count = 0;
	read_unknown = -1;
	return ce_read_server_payload(payload, length, &visitor, NULL);
}

/* a delta's field's numbers, when it has count of them (else NULL) */
static const unsigned int *value_of(const struct ce_delta *delta, int index, int count)
{
	int has;
	const unsigned int *value = ce_delta_value(delta, index, &has);

	return value && has == count ? value : NULL;
}

static void test_reader_reads_captured_settings(void)
{
	/* (our capture of Custom Edition 1.0.10's own server answering a join:
	the game settings delta, then begin game) */
	static const char captured[] =
		"54293ca0018c019401d0019401cc01d001000000002888b1bdbd919dd5b18da1992900368030803c8032003900010000"
		"00000000030100000000000000000000000000005802000000000000000000fe64000000000000000049920000499200"
		"201c00000400000000006504000808000000000000000000000000000000000000000000000000000000000000000000"
		"000000000000000000000000000000000000000000084010001000604e006f006f0064006c0065000000ffff00000000"
		"f0ffffffffffffff0ffffffffffffffffff0ffffffffffffff0ffffffffffffffffff0ffffffffffffff0fffffffffff"
		"fffffff0ffffffffffffff0ffffffffffffffffff0ffffffffffffff0ffffffffffffffffff0ffffffffffffff0fffff"
		"fffffffffffff0ffffffffffffff0ffffffffffffffffff0ffffffffffffff9fa00c0010000000100000008011200000"
		"00004001";
	unsigned char payload[400], out[CE_PACKET_SIZE];
	struct ce_game_settings written;
	struct ce_payload writer;
	int length = from_hex(captured, payload, sizeof(payload)), cut;

	CHECK(read_payload(payload, length) == 2);
	CHECK(read_settings_count == 1 && read_message_count == 1 && read_messages[0] == CE_MESSAGE_BEGIN_GAME);
	CHECK(!strcmp(read_settings.map, "bloodgulch") && read_settings.maximum_players > 0);
	CHECK(read_settings.players[0].name[0] != 0);
	/* (and what our server writes reads back the same) */
	ce_game_settings_slayer(&written);
	snprintf(written.name, sizeof(written.name), "a server");
	snprintf(written.map, sizeof(written.map), "dangercanyon");
	snprintf(written.players[3].name, sizeof(written.players[3].name), "Someone");
	written.players[3].team = 1;
	ce_payload_begin(&writer, out, sizeof(out));
	ce_payload_put_game_settings(&writer, &written);
	{
		static const struct ce_ping pings[2] = { { 5, 77 }, { 9, 140 } };

		ce_payload_put_server_keep_alive(&writer, pings, 2);
	}
	ce_payload_put_postgame_mode(&writer, 2);
	ce_payload_put_chat(&writer, CE_CHAT_SERVER, CE_CHAT_NO_PLAYER, "hello");
	length = ce_payload_end(&writer);
	CHECK(read_payload(out, length) == 4);
	CHECK(read_settings_count == 1 && !strcmp(read_settings.name, "a server") &&
		!strcmp(read_settings.map, "dangercanyon"));
	CHECK(!strcmp(read_settings.players[3].name, "Someone") && read_settings.players[3].team == 1);
	CHECK(!memcmp(read_settings.universal, written.universal, sizeof(written.universal)));
	CHECK(read_settings.random_seed == written.random_seed);
	CHECK(read_keep_alive_count == 2 && read_keep_alive_slots[0] == 5 && read_keep_alive_values[0] == 77 &&
		read_keep_alive_slots[1] == 9 && read_keep_alive_values[1] == 140);
	/* (the chat line: its kind, no player, its characters) */
	CHECK(read_unknown == -1 && read_delta_count == 1 && read_deltas[0].type == CE_DELTA_CHAT);
	CHECK(*value_of(&read_deltas[0], 0, 1) == CE_CHAT_SERVER && *value_of(&read_deltas[0], 1, 1) == CE_CHAT_NO_PLAYER);
	CHECK(value_of(&read_deltas[0], 2, 5) && value_of(&read_deltas[0], 2, 5)[0] == 'h' &&
		value_of(&read_deltas[0], 2, 5)[4] == 'o');
	/* (cut anywhere, or its length wrong: no harm, no more than was there) */
	for (cut = 1; cut < length; cut++)
	{
		int at = cut;

		out[0] = (unsigned char)((out[0] & 0) | (cut & 0xff));
		out[1] = (unsigned char)((out[1] & 0xf8) | ((cut >> 8) & 7));
		CHECK(read_payload(out, at) <= 4);
	}
	CHECK(read_payload(out, 0) == -1);
}

/* a payload's bits, written by hand: the length's 11 bits first */
static struct ce_bits hand;
static unsigned char hand_payload[256];

static void hand_begin(void)
{
	memset(hand_payload, 0, sizeof(hand_payload));
	ce_bits_begin(&hand, hand_payload, sizeof(hand_payload));
	ce_bits_write(&hand, 11, 0);
}

static void put(unsigned int value, int count)
{
	ce_bits_write(&hand, count, value);
}

static int hand_end(void)
{
	int length = (hand.position + 7) / 8;

	hand_payload[0] = (unsigned char)length;
	hand_payload[1] = (unsigned char)((hand_payload[1] & 0xf8) | ((length >> 8) & 7));
	return length;
}

static void test_reader_reads_object_stream(void)
{
	unsigned char out[CE_PACKET_SIZE];
	struct ce_payload writer;
	struct ce_weapon_create weapon;
	struct ce_vehicle_update vehicle;
	struct ce_remote_actions actions;
	struct ce_player_statistics statistics;
	int players[CE_GAME_PLAYERS], teams[CE_GAME_PLAYERS];
	const unsigned int *value;
	float real;
	int length, index;

	/* (what our server writes, the object stream's every kind it sends,
	reads back field for field) */
	memset(&weapon, 0, sizeof(weapon));
	weapon.object.definition = 0xe1740123u;
	weapon.object.object = 300;
	weapon.object.owner = 0xffff;
	weapon.object.position[0] = 12.5f;
	weapon.baseline = 2;
	weapon.ammunition[0] = 132;
	weapon.magazine[0] = 32;
	weapon.age = 63;
	memset(&vehicle, 0, sizeof(vehicle));
	vehicle.object = 17;
	vehicle.baseline = 3;
	vehicle.time = 123456;
	vehicle.motion.velocity[1] = 2.0f;
	vehicle.motion.forward[0] = 0x12345;
	vehicle.motion.up[1] = 0xfffff;
	memset(&actions, 0, sizeof(actions));
	actions.player = 3;
	actions.update_id = 41;
	actions.control_flags = 1u << 14;
	actions.facing[1] = 0xabcde;
	actions.weapon = 7;
	memset(&statistics, 0, sizeof(statistics));
	statistics.kills[0] = 9;
	statistics.deaths = 4;
	statistics.speed_multiplier = 1.5f;
	for (index = 0; index < CE_GAME_PLAYERS; index++)
	{
		players[index] = index;
		teams[index] = 100 + index;
	}
	ce_payload_begin(&writer, out, sizeof(out));
	ce_payload_put_weapon_create(&writer, &weapon);
	ce_payload_put_vehicle_update(&writer, &vehicle);
	ce_payload_put_remote_player_actions(&writer, &actions);
	ce_payload_put_player_statistics(&writer, 6, &statistics);
	ce_payload_put_slayer_scores(&writer, players, teams);
	ce_payload_put_unit_killed(&writer, 300, 150);
	ce_payload_put_object_delete(&writer, 300);
	length = ce_payload_end(&writer);
	read_compact = 0;
	CHECK(read_payload(out, length) == 7 && read_delta_count == 7 && read_unknown == -1);
	/* (weapon_new: its definition, object, position's x, velocity none,
	rounds, age, rounds loaded) */
	CHECK(read_deltas[0].type == CE_DELTA_WEAPON_CREATE && !read_deltas[0].partial);
	CHECK((value = value_of(&read_deltas[0], 0, 1)) && *value == 0xe1740123u);
	CHECK((value = value_of(&read_deltas[0], 1, 1)) && *value == 300);
	CHECK((value = value_of(&read_deltas[0], 9, 3)));
	memcpy(&real, value, sizeof(real));
	CHECK(real == 12.5f);
	CHECK(read_deltas[0].field[10].form == CE_FORM_ZERO);
	CHECK(*value_of(&read_deltas[0], 11, 1) == 132 && *value_of(&read_deltas[0], 13, 1) == 63 &&
		*value_of(&read_deltas[0], 14, 1) == 32);
	/* (vehicle_update: header, then the whole motion) */
	CHECK(read_deltas[1].type == CE_DELTA_VEHICLE_UPDATE);
	CHECK(*value_of(&read_deltas[1], 1, 1) == 3 && *value_of(&read_deltas[1], 2, 1) == 17 &&
		*value_of(&read_deltas[1], 3, 1) == 123456);
	CHECK(read_deltas[1].field[7].form == CE_FORM_WHOLE && read_deltas[1].field[8].form == CE_FORM_ZERO);
	CHECK((value = value_of(&read_deltas[1], 7, 3)) && value[1] > value[0] && value[0] == value[2]);
	CHECK((value = value_of(&read_deltas[1], 9, 2)) && value[0] == 0x12345);
	CHECK((value = value_of(&read_deltas[1], 10, 2)) && value[1] == 0xfffff);
	/* (remote_player_action_update: 10 control flags, the last the 15th) */
	CHECK(read_deltas[2].type == CE_DELTA_REMOTE_PLAYER_ACTIONS);
	CHECK(*value_of(&read_deltas[2], 0, 1) == 3 && *value_of(&read_deltas[2], 1, 1) == 41);
	CHECK(*value_of(&read_deltas[2], 4, 1) == 1u << 9);
	CHECK((value = value_of(&read_deltas[2], 5, 2)) && value[1] == 0xabcde);
	CHECK(*value_of(&read_deltas[2], 8, 1) == 7);
	/* (player_score_update, slayer_update, unit_kill, object_deletion) */
	CHECK(read_deltas[3].type == CE_DELTA_PLAYER_STATISTICS && *value_of(&read_deltas[3], 0, 1) == 6 &&
		*value_of(&read_deltas[3], 1, 1) == 9 && *value_of(&read_deltas[3], 10, 1) == 4);
	CHECK(ce_delta_real(&read_deltas[3], 17, &real) && real == 1.5f);
	CHECK(read_deltas[4].type == CE_DELTA_SLAYER_SCORES && (value = value_of(&read_deltas[4], 1, 16)) &&
		value[15] == 115);
	CHECK(read_deltas[5].type == CE_DELTA_UNIT_KILLED && *value_of(&read_deltas[5], 11, 1) == 150);
	CHECK(read_deltas[6].type == CE_DELTA_OBJECT_DELETE && *value_of(&read_deltas[6], 0, 1) == 300);
	/* (cut anywhere: never more than was there) */
	for (index = 2; index < length; index++)
	{
		out[0] = (unsigned char)index;
		out[1] = (unsigned char)((out[1] & 0xf8) | ((index >> 8) & 7));
		CHECK(read_payload(out, index) <= 7);
	}

	/* (a partial vehicle update: the body's bits, the header whole, an
	offset position, velocities with no bit first, a direction) */
	hand_begin();
	put(1, 1);
	put(1, 1);
	put(CE_DELTA_VEHICLE_UPDATE, 6);
	put(0x1e, 6); /* (at rest no, then position, both velocities, forward; not up) */
	put(4, 8);
	put(5, 8);
	put(17, 9);
	put(999, 32);
	put(0, 1);
	put(0, 1); /* (an offset) */
	put(1, 1);
	put(7, 9);
	put(0, 1);
	put(511, 9);
	put(0, 1);
	put(0, 9);
	put(0x7fffffff, 31);
	put(0, 31);
	put(1, 31);
	put(1, 31);
	put(2, 31);
	put(3, 31);
	put(0xfffff, 20);
	put(1, 20);
	length = hand_end();
	CHECK(read_payload(hand_payload, length) == 1 && read_delta_count == 1 && read_deltas[0].partial);
	CHECK(read_deltas[0].field[5].form == CE_FORM_NOT_SENT && read_deltas[0].field[10].form == CE_FORM_NOT_SENT);
	CHECK(read_deltas[0].field[6].form == CE_FORM_OFFSET && (value = value_of(&read_deltas[0], 6, 3)) &&
		value[0] == (1u << 9 | 7) && value[1] == 511 && value[2] == 0);
	CHECK((value = value_of(&read_deltas[0], 7, 3)) && value[0] == 0x7fffffff && value[2] == 1);
	CHECK((value = value_of(&read_deltas[0], 8, 3)) && value[2] == 3);
	CHECK((value = value_of(&read_deltas[0], 9, 2)) && value[0] == 0xfffff && value[1] == 1);

	/* (a partial weapon update: its position's components, each a bit
	first; only y sent) */
	hand_begin();
	put(1, 1);
	put(1, 1);
	put(CE_DELTA_WEAPON_UPDATE, 6);
	put(0x1, 5); /* (position only) */
	put(300, 9);
	put(2, 8);
	put(1, 8);
	put(0, 1);
	put(2, 3); /* (y only) */
	put(0x41200000, 32);
	length = hand_end();
	CHECK(read_payload(hand_payload, length) == 1 && read_deltas[0].field[4].form == CE_FORM_SOME);
	CHECK((value = value_of(&read_deltas[0], 4, 3)) && value[1] == 0x41200000 &&
		!read_deltas[0].word_sent[read_deltas[0].field[4].first] &&
		read_deltas[0].word_sent[read_deltas[0].field[4].first + 1]);

	/* (the compact motion: a whole vehicle update's position 25 bits a
	number, velocities 16, directions 8) */
	hand_begin();
	put(1, 1);
	put(0, 1);
	put(CE_DELTA_VEHICLE_UPDATE, 6);
	put(0, 8);
	put(1, 8);
	put(17, 9);
	put(5, 32);
	put(1, 1);
	put(1, 1);
	put(0x1ffffff, 25);
	put(1, 25);
	put(2, 25);
	put(0, 1);
	put(0xffff, 16);
	put(0, 16);
	put(0x8000, 16);
	put(1, 1);
	put(0xab, 8);
	put(0xcd, 8);
	put(0x12, 8);
	put(0x34, 8);
	length = hand_end();
	read_compact = 1;
	CHECK(read_payload(hand_payload, length) == 1 && read_delta_count == 1);
	CHECK((value = value_of(&read_deltas[0], 6, 3)) && value[0] == 0x1ffffff && value[2] == 2);
	CHECK((value = value_of(&read_deltas[0], 7, 3)) && value[0] == 0xffff && value[2] == 0x8000);
	CHECK(read_deltas[0].field[8].form == CE_FORM_ZERO);
	CHECK((value = value_of(&read_deltas[0], 10, 2)) && value[0] == 0x12 && value[1] == 0x34);
	/* (the same bits read as the full motion run out) */
	read_compact = 0;
	CHECK(read_payload(hand_payload, length) == -1);

	/* (other players' actions, as entries; the message of the day; a text
	too long for its field breaks the payload) */
	hand_begin();
	put(1, 1);
	put(1, 1);
	put(38, 6);
	put(1, 4);
	for (index = 0; index < 2; index++)
	{
		put(0, 7);
		put((unsigned int)index + 4, 5);
		put(9, 6);
		put(0, 1);
	}
	put(1, 1);
	put(0, 1);
	put(54, 6);
	put(2, 8);
	put('h', 8);
	put('i', 8);
	put(1, 1);
	put(0, 1);
	put(55, 6);
	put(9, 4);
	length = hand_end();
	CHECK(read_payload(hand_payload, length) == -1 && read_delta_count == 3);
	CHECK(read_deltas[0].type == 38 && read_deltas[0].entry == 0 && read_deltas[0].entries == 2 &&
		*value_of(&read_deltas[0], 0, 1) == 4 && read_deltas[0].field[3].form == CE_FORM_NOT_SENT);
	CHECK(read_deltas[1].entry == 1 && *value_of(&read_deltas[1], 0, 1) == 5);
	CHECK(read_deltas[2].type == 54 && (value = value_of(&read_deltas[2], 0, 2)) && value[1] == 'i');

	/* (types past the definitions, and partial game settings: not read,
	the payload stops there) */
	hand_begin();
	put(1, 1);
	put(0, 1);
	put(57, 6);
	length = hand_end();
	CHECK(read_payload(hand_payload, length) == 0 && read_unknown == 57);
	hand_begin();
	put(1, 1);
	put(1, 1);
	put(CE_DELTA_GAME_SETTINGS, 6);
	length = hand_end();
	CHECK(read_payload(hand_payload, length) == 0 && read_unknown == CE_DELTA_GAME_SETTINGS);
}

static int near(const float *a, const float *b, int count, float within)
{
	int index;

	for (index = 0; index < count; index++)
	{
		if (fabsf(a[index] - b[index]) > within)
			return 0;
	}
	return 1;
}

static void test_reader_numbers(void)
{
	static const float forward[3] = { 0.6f, -0.8f, 0.0f }, up[3] = { 0.0f, 0.0f, 1.0f };
	unsigned char out[CE_PACKET_SIZE];
	struct ce_payload writer;
	struct ce_vehicle_update vehicle;
	struct ce_weapon_create weapon;
	float got[3], last[3];
	int length;

	/* (what our server writes, as the game's numbers again: a vehicle's
	position, velocities and directions, a weapon's place) */
	memset(&vehicle, 0, sizeof(vehicle));
	vehicle.object = 5;
	vehicle.motion.position[0] = 12.5f;
	vehicle.motion.position[1] = -300.25f;
	vehicle.motion.position[2] = 1000.0f;
	vehicle.motion.velocity[0] = 1.0f;
	vehicle.motion.velocity[1] = -2.0f;
	vehicle.motion.velocity[2] = 99.0f;
	vehicle.motion.angular_velocity[2] = 0.5f;
	ce_direction(forward, vehicle.motion.forward);
	ce_direction(up, vehicle.motion.up);
	memset(&weapon, 0, sizeof(weapon));
	weapon.object.object = 7;
	weapon.object.position[0] = -1.25f;
	weapon.object.position[1] = 3.0f;
	weapon.object.position[2] = 0.5f;
	ce_payload_begin(&writer, out, sizeof(out));
	ce_payload_put_vehicle_update(&writer, &vehicle);
	ce_payload_put_weapon_create(&writer, &weapon);
	length = ce_payload_end(&writer);
	read_compact = 0;
	CHECK(read_payload(out, length) == 2 && read_delta_count == 2);
	CHECK(ce_delta_position(&read_deltas[0], 6, got) && near(got, vehicle.motion.position, 3, 0.001f));
	CHECK(ce_delta_velocity(&read_deltas[0], 7, got) && near(got, vehicle.motion.velocity, 3, 0.0001f));
	CHECK(ce_delta_velocity(&read_deltas[0], 8, got) && near(got, vehicle.motion.angular_velocity, 3, 0.0001f));
	CHECK(ce_delta_direction(&read_deltas[0], 9, got) && near(got, forward, 3, 0.0001f));
	CHECK(ce_delta_direction(&read_deltas[0], 10, got) && near(got, up, 3, 0.0001f));
	/* (a field of another kind, or none) */
	CHECK(!ce_delta_velocity(&read_deltas[0], 6, got) && !ce_delta_position(&read_deltas[0], 40, got));
	CHECK(ce_delta_reals(&read_deltas[1], 9, got) == 3 && near(got, weapon.object.position, 3, 0.0f));
	/* (its velocity: none) */
	CHECK(ce_delta_velocity(&read_deltas[1], 10, got) && got[0] == 0.0f && got[1] == 0.0f && got[2] == 0.0f);

	/* (a partial update's offset, onto the last position: -8 on x, +8 * 7 /
	511 on y, nothing on z) */
	hand_begin();
	put(1, 1);
	put(1, 1);
	put(39, 6);
	put(1, 1);
	put(2, 5);
	put(3, 6);
	put(1, 3);
	put(0, 1);
	put(1, 1);
	put(511, 9);
	put(0, 1);
	put(7, 9);
	put(0, 1);
	put(0, 9);
	length = hand_end();
	CHECK(read_payload(hand_payload, length) == 1 && read_delta_count == 1);
	last[0] = 10.0f;
	last[1] = 20.0f;
	last[2] = 30.0f;
	CHECK(ce_delta_position(&read_deltas[0], 3, last));
	CHECK(fabsf(last[0] - 2.0f) < 0.0001f && fabsf(last[1] - (20.0f + 8.0f * 7.0f / 511.0f)) < 0.0001f &&
		last[2] == 30.0f);

	/* (the compact motion: 25-bit positions, 16-bit velocities, 8-bit angles) */
	hand_begin();
	put(1, 1);
	put(0, 1);
	put(CE_DELTA_VEHICLE_UPDATE, 6);
	put(0, 8);
	put(1, 8);
	put(17, 9);
	put(5, 32);
	put(1, 1);
	put(1, 1);
	put(0x1ffffff, 25);
	put(0, 25);
	put(0x1000000, 25);
	put(0, 1);
	put(0xffff, 16);
	put(0, 16);
	put(0x8000, 16);
	put(1, 1);
	put(0, 8);
	put(0, 8);
	put(0xff, 8);
	put(0, 8);
	length = hand_end();
	read_compact = 1;
	CHECK(read_payload(hand_payload, length) == 1 && read_delta_count == 1);
	CHECK(ce_delta_position(&read_deltas[0], 6, got) && got[0] == 5000.0f && got[1] == -5000.0f &&
		fabsf(got[2]) < 0.001f);
	CHECK(ce_delta_velocity(&read_deltas[0], 7, got) && got[0] == 100.0f && got[1] == -100.0f &&
		fabsf(got[2]) < 0.01f);
	/* (straight up; straight down) */
	CHECK(ce_delta_direction(&read_deltas[0], 9, got) && got[0] == 0.0f && got[1] == 0.0f && got[2] == 1.0f);
	CHECK(ce_delta_direction(&read_deltas[0], 10, got) && got[2] == -1.0f);
	read_compact = 0;

	/* (reals that are not numbers, or infinite, from a server: refused, and
	what the caller had is kept) */
	hand_begin();
	put(1, 1);
	put(1, 1);
	put(48, 6);
	put(3, 2);
	put(9, 9);
	put(7, 3);
	put(0x3f800000, 32);
	put(0x7fc00000, 32);
	put(0x40000000, 32);
	put(1, 1);
	put(0, 1);
	put(CE_DELTA_UNIT_KILLED, 6);
	put(9, 9);
	put(0, 7);
	put(0xffff, 16);
	put(0x7f800000, 32);
	put(0, 32);
	put(0, 32);
	put(0, 32);
	length = hand_end();
	CHECK(read_payload(hand_payload, length) == 2 && read_delta_count == 2);
	last[0] = last[1] = last[2] = 4.0f;
	CHECK(!ce_delta_reals(&read_deltas[0], 1, last) && last[0] == 4.0f && last[1] == 4.0f && last[2] == 4.0f);
	CHECK(!ce_delta_real(&read_deltas[1], 9, &last[0]) && last[0] == 4.0f);
	CHECK(ce_delta_reals(&read_deltas[1], 10, got) == 2 && got[0] == 0.0f);
	/* (not a real field) */
	CHECK(!ce_delta_real(&read_deltas[1], 0, &last[0]));
}

static void test_map_checksum_bounds(void)
{
	static unsigned char map[4096];
	unsigned int checksum;

	/* (a header alone: its checksum, the parts not followed) */
	memset(map, 0, sizeof(map));
	memcpy(map, "daeh", 4);
	map[4] = 0x61;
	map[5] = 0x02;
	map[0x64] = 0x78;
	map[0x65] = 0x56;
	map[0x66] = 0x34;
	map[0x67] = 0x12;
	CHECK(ce_map_checksum_memory(map, sizeof(map), &checksum) == CE_MAP_CHECKSUM_HEADER && checksum == 0x12345678u);
	/* (tag data past the end) */
	map[16] = 0xff;
	map[19] = 0x7f;
	CHECK(ce_map_checksum_memory(map, sizeof(map), &checksum) == CE_MAP_CHECKSUM_HEADER);
	/* (not a Custom Edition map) */
	map[4] = 5;
	CHECK(ce_map_checksum_memory(map, sizeof(map), &checksum) == CE_MAP_CHECKSUM_NONE);
	CHECK(ce_map_checksum_memory(map, 100, &checksum) == CE_MAP_CHECKSUM_NONE);
	CHECK(ce_map_crc32(0, (const unsigned char *)"123456789", 9) == 0xcbf43926u);
}

static void put32(unsigned char *at, unsigned int value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
	at[2] = (unsigned char)(value >> 16);
	at[3] = (unsigned char)(value >> 24);
}

static void test_map_checksum_parts(void)
{
	static unsigned char map[8192];
	unsigned int checksum, index;
	const unsigned int tag_data = 4096, address = 0x40440000u;

	/* (a small map of our own: tag data, one scenario tag, one BSP) */
	memset(map, 0, sizeof(map));
	memcpy(map, "daeh", 4);
	put32(map + 4, 609);
	put32(map + 16, tag_data);
	put32(map + 20, 4096);
	put32(map + 0x64, 0x12345678u);
	put32(map + tag_data, address + 64);
	put32(map + tag_data + 4, 0xe1740000u);
	put32(map + tag_data + 12, 1);
	put32(map + tag_data + 20, 2048);
	put32(map + tag_data + 32, 512);
	put32(map + tag_data + 64 + 12, 0xe1740000u);
	put32(map + tag_data + 64 + 20, address + 256);
	put32(map + tag_data + 256 + 0x5a4, 1);
	put32(map + tag_data + 256 + 0x5a8, address + 2048 + 0x700);
	put32(map + tag_data + 2048 + 0x700, 2560);
	put32(map + tag_data + 2048 + 0x704, 512);
	CHECK(ce_map_checksum_memory(map, sizeof(map), &checksum) == CE_MAP_CHECKSUM_COMPUTED);
	CHECK(checksum == ~ce_map_crc32(ce_map_crc32(ce_map_crc32(0, map + 2560, 512), map + 2048, 512), map + tag_data, 4096));
	/* (a BSP list naming the whole file again and again: not followed past
	the file's size, its header's number taken) */
	put32(map + tag_data + 256 + 0x5a4, 64);
	for (index = 0; index < 64; index++)
	{
		put32(map + tag_data + 1800 + index * 32, 0);
		put32(map + tag_data + 1800 + index * 32 + 4, sizeof(map));
	}
	put32(map + tag_data + 256 + 0x5a8, address + 1800);
	CHECK(ce_map_checksum_memory(map, sizeof(map), &checksum) == CE_MAP_CHECKSUM_HEADER && checksum == 0x12345678u);
}

/* ---------- joins */

/* a payload the client sent, opened (its key known here): its kinds */
static int sent_pings, sent_keep_alives;

static void count_sent(void)
{
	int index;

	for (index = 0; index < to_server.count; index++)
	{
		const unsigned char *packet = to_server.packets[index].data;
		int length = to_server.packets[index].length;
		unsigned char payload[CE_PACKET_SIZE + 8];
		int opened;

		if (length >= 2 && packet[0] == 0xfe && packet[1] == 0xfe)
		{
			if (length >= 4 && packet[2] == 0xfe && packet[3] == 0xfe)
			{
				packet += 2;
				length -= 2;
			}
			else
				continue;
		}
		opened = ce_open(join.client.key, packet, length, payload, sizeof(payload));
		if (opened <= 0)
			continue;
		{
			struct ce_bits bits;
			unsigned int total = 0, kind = 0, some = 1, type = 0, value = 1;

			ce_bits_begin(&bits, payload, opened);
			if (opened == 4 && ce_bits_read(&bits, 11, &total) && total == 4 && ce_bits_read(&bits, 1, &kind) && kind &&
				ce_bits_read(&bits, 1, &some) && !some && ce_bits_read(&bits, 6, &type) && type == 52 &&
				ce_bits_read(&bits, 8, &value) && !value)
			{
				sent_keep_alives++;
				continue;
			}
		}
		if (read_payload(payload, opened) == 1 && read_message_count == 1 && read_messages[0] == 1)
			sent_pings++;
	}
}

static void test_join(int loss_percent)
{
	int index;

	reset(loss_percent, 1);
	CHECK(run_until(CE_JOIN_PLAYING, 1200));
	CHECK(!strcmp(join.map, "bloodgulch") && join.have_settings && !strcmp(join.settings.map, "bloodgulch"));
	CHECK(events[CE_JOIN_EVENT_MAP] == 1 && events[CE_JOIN_EVENT_SETTINGS] >= 1 && events[CE_JOIN_EVENT_BEGIN] == 1);
	CHECK(!strcmp(last_join.name, "Chupa"));
	/* (in the game: a ping and a keep-alive each 3 seconds, unreliably) */
	sent_pings = sent_keep_alives = 0;
	loss = 0;
	for (index = 0; index < 600; index++)
	{
		count_sent();
		tick();
	}
	CHECK(sent_pings >= 5 && sent_pings <= 8);
	CHECK(sent_keep_alives >= 5 && sent_keep_alives <= 8);
	CHECK(join.state == CE_JOIN_PLAYING);
	/* (our server answers each ping: a round trip measured) */
	CHECK(events[CE_JOIN_EVENT_PING] >= 5 && join.ping >= 0 && join.ping < 1000);
	/* (a pong of our own: its round trip) */
	{
		int pings_before = events[CE_JOIN_EVENT_PING];

		unsigned char pong[10] = { 1 }, payload[32], packet[64];
		int length, sealed;

		pong[1] = (unsigned char)((now - 120) >> 24);
		pong[2] = (unsigned char)((now - 120) >> 16);
		pong[3] = (unsigned char)((now - 120) >> 8);
		pong[4] = (unsigned char)(now - 120);
		pong[9] = 3;
		length = ce_payload_from_message(pong, sizeof(pong), payload, sizeof(payload));
		sealed = ce_seal(join.client.key, payload, length, packet, sizeof(packet));
		if (packet[0] == 0xfe && packet[1] == 0xfe)
		{
			memmove(packet + 2, packet, (size_t)sealed);
			sealed += 2;
		}
		ce_join_packet(&join, packet, sealed, now);
		CHECK(join.ping == 120 && events[CE_JOIN_EVENT_PING] == pings_before + 1);
	}
	/* (leaving a game: our player's removal and the leave first, as the
	1.0.10 client sends them, then the close once the server has them) */
	to_server.count = 0;
	ce_join_leave(&join);
	CHECK(join.state != CE_JOIN_ENDED && join.leaving);
	CHECK(leave_messages_sent());
	CHECK(run_until(CE_JOIN_ENDED, 40));
	CHECK(join.ended_reason == CE_JOIN_LEFT);
	CHECK(to_server.count >= 1 && to_server.packets[to_server.count - 1].length == 3 &&
		to_server.packets[to_server.count - 1].data[2] == 0x68);
	/* (and with the server gone silent: closed after a second all the same) */
	reset(0, 1);
	CHECK(run_until(CE_JOIN_PLAYING, 1200));
	ce_join_leave(&join);
	{
		int ticks = 0;

		while (join.state != CE_JOIN_ENDED && ticks < 100)
		{
			to_server.count = 0;
			to_client.count = 0;
			now += TICK;
			ce_join_tick(&join, now);
			ticks++;
		}
		CHECK(join.state == CE_JOIN_ENDED && ticks * TICK >= 900 && ticks * TICK <= 1100);
	}
	/* (outside a game, still joining: closed at once) */
	reset(0, 1);
	CHECK(run_until(CE_JOIN_ASKING, 600));
	ce_join_leave(&join);
	CHECK(join.state == CE_JOIN_ENDED && join.ended_reason == CE_JOIN_LEFT);
}

/* the leave's payload among what went to the server: its messages 29 (our
player, by name) and 30 */
static int leave_types[4], leave_count;
static char leave_name[13];

static void leave_message(void *context, const unsigned char *message, int length)
{
	(void)context;
	if (leave_count < 4)
		leave_types[leave_count++] = message[length - 1];
	if (message[length - 1] == 29 && length == 34)
	{
		int index;

		for (index = 0; index < 12; index++)
			leave_name[index] = (char)message[2 + index * 2];
		leave_name[12] = 0;
	}
}

static int leave_messages_sent(void)
{
	int index;

	for (index = 0; index < to_server.count; index++)
	{
		const struct queued *packet = &to_server.packets[index];
		unsigned char payload[CE_PACKET_SIZE];
		int length;

		if (packet->length < 8 || packet->data[0] != 0xfe || packet->data[1] != 0xfe || packet->data[2] != 0x00)
			continue;
		length = ce_open(join.client.key, packet->data + 7, packet->length - 7, payload, sizeof(payload));
		if (length <= 0)
			continue;
		leave_count = 0;
		leave_name[0] = 0;
		ce_payload_messages(payload, length, leave_message, NULL);
		if (leave_count == 2 && leave_types[0] == 29 && leave_types[1] == 30 && leave_name[0])
			return 1;
	}
	return 0;
}

static void test_refused(void)
{
	reset(10, 1);
	game_takes = 0;
	CHECK(run_until(CE_JOIN_ENDED, 1200));
	CHECK(join.ended_reason == CE_JOIN_REFUSED && join.refusal == CE_REJECT_FULL);
}

static void test_no_map(void)
{
	reset(0, 1);
	have_map = 0;
	CHECK(run_until(CE_JOIN_ENDED, 300));
	CHECK(join.ended_reason == CE_JOIN_NO_MAP && !strcmp(join.map, "bloodgulch"));
	/* (the server told the connection is closed) */
	CHECK(to_server.count >= 1 && to_server.packets[to_server.count - 1].length == 3 &&
		to_server.packets[to_server.count - 1].data[2] == 0x68);
}

static void test_hold_up(void)
{
	unsigned int started;
	int index;

	/* (held up, then the next game: in on a later try, a gentle one) */
	reset(0, 1);
	ce_transport_set_hold_up(1, NULL, 0);
	started = now;
	CHECK(run_until(CE_JOIN_WAITING, 300));
	for (index = 0; index < 400; index++)
		tick();
	ce_transport_set_hold_up(0, NULL, 0);
	CHECK(run_until(CE_JOIN_PLAYING, 1200));
	CHECK(connections >= 2 && connections <= 3);
	CHECK(now - started >= CE_JOIN_HOLD_UP_RETRY_MILLISECONDS);
	/* (held up every time: given up after a few tries, spaced out) */
	reset(0, 1);
	ce_transport_set_hold_up(1, NULL, 0);
	started = now;
	CHECK(run_until(CE_JOIN_ENDED, 6000));
	CHECK(join.ended_reason == CE_JOIN_HELD_UP);
	CHECK(connections == CE_JOIN_HOLD_UP_TRIES);
	CHECK(now - started >= (CE_JOIN_HOLD_UP_TRIES - 1) * CE_JOIN_HOLD_UP_RETRY_MILLISECONDS);
}

static void test_reconnect(void)
{
	static const unsigned char game_over[] = { 1, 0, 0, 0, 0, CE_MESSAGE_GAME_OVER };
	static const unsigned char reconnect[] = { 1, 0, 0, 0, 0, 0, 0, 3, 0xe8, CE_MESSAGE_RECONNECT };
	unsigned char out[64];
	int length;

	reset(0, 1);
	CHECK(run_until(CE_JOIN_PLAYING, 600));
	length = ce_payload_from_message(game_over, sizeof(game_over), out, sizeof(out));
	CHECK(ce_transport_send(last_join.peer, out, length, 1));
	length = ce_payload_from_message(reconnect, sizeof(reconnect), out, sizeof(out));
	CHECK(ce_transport_send(last_join.peer, out, length, 1));
	CHECK(run_until(CE_JOIN_WAITING, 300));
	CHECK(events[CE_JOIN_EVENT_GAME_OVER] == 1);
	/* (a second later: joined again, a new connection) */
	CHECK(run_until(CE_JOIN_PLAYING, 600));
	CHECK(connections == 2 && events[CE_JOIN_EVENT_BEGIN] == 2);
}

static void test_bad_keys(void)
{
	static const char *const keys[] = {
		"00000000000000000000000000000000", "0123456789ABCDEF0123456789abcdef", "0123456789abcdef0123456789abcde",
		"0123456789abcdef0123456789abcdeg", "",
	};
	struct ce_join_identity identity;
	unsigned int index;

	for (index = 0; index < sizeof(keys) / sizeof(keys[0]); index++)
	{
		memset(&identity, 0, sizeof(identity));
		snprintf(identity.key, sizeof(identity.key), "%s", keys[index]);
		to_server.count = 0;
		CHECK(!ce_join_start(&join, &identity, client_send, map_checksum, on_event, NULL, NULL, 1, now));
		CHECK(join.state == CE_JOIN_ENDED && join.ended_reason == CE_JOIN_BAD_KEY && to_server.count == 0);
	}
}

static void test_unsafe_map_names(void)
{
	static const char *const names[] = { "../bloodgulch", ".bloodgulch", "blood..gulch", "c:bloodgulch", "blood gulch",
		"maps/bloodgulch", "maps\\bloodgulch" };
	unsigned int index;

	for (index = 0; index < sizeof(names) / sizeof(names[0]); index++)
	{
		reset(0, 1);
		ce_transport_set_game("test", names[index], 16);
		CHECK(run_until(CE_JOIN_ENDED, 300));
		CHECK(join.ended_reason == CE_JOIN_NO_MAP && events[CE_JOIN_EVENT_MAP] == 0);
	}
	/* (a dot inside is a name's own) */
	reset(0, 1);
	ce_transport_set_game("test", "blood.gulch_2-b", 16);
	CHECK(run_until(CE_JOIN_ENDED, 300));
	CHECK(join.ended_reason == CE_JOIN_NO_MAP && !strcmp(join.map, "blood.gulch_2-b") && events[CE_JOIN_EVENT_MAP] == 1);
}

static void test_no_server(void)
{
	reset(0, 1);
	while (join.state != CE_JOIN_ENDED && now < 0xfffff000u)
	{
		to_server.count = 0;
		now += TICK;
		ce_join_tick(&join, now);
		if (connections > 20)
			break;
	}
	CHECK(join.ended_reason == CE_JOIN_CONNECTION && join.connection_reason == CE_CLIENT_NO_ANSWER);
}

int main(void)
{
	test_answer_and_request_match_capture();
	test_reader_reads_captured_settings();
	test_reader_reads_object_stream();
	test_reader_numbers();
	test_map_checksum_bounds();
	test_map_checksum_parts();
	test_bad_keys();
	test_unsafe_map_names();
	test_join(0);
	test_join(20);
	test_refused();
	test_no_map();
	test_hold_up();
	test_reconnect();
	test_no_server();
	ce_transport_stop();
	if (failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("ok\n");
	return 0;
}
