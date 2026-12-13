/*
CE_INPUT_TEST.C

Our player's client updates to a Custom Edition server (port/linux/src/
ce_input.c), read back by our dedicated server's reader of a real
client's updates (port/linux/host/ce_messages.c) and by our own payload
reader (ce_reader.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_input.h"
#include "../src/ce_reader.h"
#include "../src/ce_wire.h"

#include <math.h>
#include <stdio.h>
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

/* the server's view: each update read onto the last */
static struct ce_client_update server_view;
static int server_updates;

static void server_took(void *context, const struct ce_client_update *update)
{
	(void)context;
	(void)update;
	server_updates++;
}

static int server_reads(const unsigned char *payload, int length)
{
	server_updates = 0;
	return ce_payload_read_client_updates(payload, length, &server_view, server_took, NULL);
}

/* our reader's view: the delta's fields sent */
static struct ce_delta read_delta;
static int deltas;

static void on_delta(void *context, const struct ce_delta *delta)
{
	(void)context;
	read_delta = *delta;
	deltas++;
}

static int fields_sent(const unsigned char *payload, int length)
{
	struct ce_reader_visitor visitor;
	int index, sent = 0;

	memset(&visitor, 0, sizeof(visitor));
	visitor.delta = on_delta;
	deltas = 0;
	if (ce_read_server_payload(payload, length, &visitor, NULL) != 1 || deltas != 1 || read_delta.type != 13 ||
		!read_delta.partial)
	{
		return -1;
	}
	for (index = 1; index < read_delta.fields; index++)
		sent += read_delta.field[index].form != CE_FORM_NOT_SENT;
	return sent;
}

/* an update written and sent (ce_input_sent after it) */
static int send_one(struct ce_input *input, unsigned char *payload, int size)
{
	int length = ce_input_payload(input, payload, size);

	if (length > 0)
		ce_input_sent(input);
	return length;
}

static void test_updates_read_back(void)
{
	struct ce_input input;
	struct ce_input_action action;
	unsigned char payload[64];
	float forward, left;
	int length, index;

	memset(&server_view, 0, sizeof(server_view));
	ce_input_reset(&input);
	/* (nothing until a tick) */
	CHECK(!send_one(&input, payload, sizeof(payload)));
	memset(&action, 0, sizeof(action));
	/* (jump, crouch and the flashlight among the 15: crouch, bit 0, and the
	melee, bit 6, are sent; bit 2 isn't) */
	action.control_flags = 1u << 0 | 1u << 2 | 1u << 6 | 1u << 14;
	action.yaw = 1.25f;
	action.pitch = -0.5f;
	action.forward = 1.0f;
	action.left = -1.0f;
	action.primary_trigger = 1;
	action.weapon = 1;
	action.grenade = CE_INPUT_NONE;
	action.zoom = CE_INPUT_NONE;
	ce_input_tick(&input, &action);
	length = send_one(&input, payload, sizeof(payload));
	CHECK(length > 0 && server_reads(payload, length) == 1);
	CHECK(server_view.update_id == 0 && server_view.ticks == 1);
	CHECK(server_view.control_flags == (1u << 0 | 1u << 6 | 1u << 14));
	CHECK(server_view.yaw == 1.25f && server_view.pitch == -0.5f);
	ce_throttle(server_view.throttle, &forward, &left);
	CHECK(forward > 0.7f && left < -0.7f);
	CHECK(server_view.primary_trigger == 1 && server_view.weapon == 1 && server_view.grenade == 3 &&
		server_view.zoom == 0xffff);
	/* (every field changed from nothing: all sent, partial) */
	CHECK(fields_sent(payload, length) == 9);
	/* (the same again: only its number) */
	ce_input_tick(&input, &action);
	length = send_one(&input, payload, sizeof(payload));
	CHECK(fields_sent(payload, length) == 0 && server_reads(payload, length) == 1 && server_view.update_id == 1);
	CHECK(server_view.yaw == 1.25f && server_view.weapon == 1);
	/* (turning: only the yaw) */
	action.yaw = 7.0f;
	ce_input_tick(&input, &action);
	length = send_one(&input, payload, sizeof(payload));
	CHECK(fields_sent(payload, length) == 1 && server_reads(payload, length) == 1);
	CHECK(fabsf(server_view.yaw - (7.0f - 6.2831853f)) < 0.0001f);
	/* (a stall of 40 ticks: one update covering 31, then steady again) */
	for (index = 0; index < 40; index++)
		ce_input_tick(&input, &action);
	length = send_one(&input, payload, sizeof(payload));
	CHECK(server_reads(payload, length) == 1 && server_view.ticks == CE_INPUT_TICKS);
	CHECK(!send_one(&input, payload, sizeof(payload)));
	ce_input_tick(&input, &action);
	length = send_one(&input, payload, sizeof(payload));
	CHECK(server_reads(payload, length) == 1 && server_view.ticks == 1);
	/* (a facing that is no number: the last one sent, unchanged, so not
	sent again) */
	action.yaw = NAN;
	action.pitch = INFINITY;
	ce_input_tick(&input, &action);
	length = send_one(&input, payload, sizeof(payload));
	CHECK(fields_sent(payload, length) == 0 && server_reads(payload, length) == 1);
	CHECK(fabsf(server_view.yaw - (7.0f - 6.2831853f)) < 0.0001f && server_view.pitch == -0.5f);
}

static void test_failed_send(void)
{
	struct ce_input input;
	struct ce_input_action action;
	unsigned char payload[64];
	int length;

	memset(&server_view, 0, sizeof(server_view));
	memset(&action, 0, sizeof(action));
	action.weapon = action.grenade = action.zoom = CE_INPUT_NONE;
	ce_input_reset(&input);
	ce_input_tick(&input, &action);
	length = send_one(&input, payload, sizeof(payload));
	CHECK(length > 0 && server_reads(payload, length) == 1 && server_view.update_id == 0);
	/* (written, but the send failed (its slots full): not counted; three
	ticks later the update covers all four and keeps its number) */
	ce_input_tick(&input, &action);
	CHECK(ce_input_payload(&input, payload, sizeof(payload)) > 0 && input.next_id == 1 && ce_input_untaken(&input) == 1);
	ce_input_tick(&input, &action);
	ce_input_tick(&input, &action);
	ce_input_tick(&input, &action);
	length = ce_input_payload(&input, payload, sizeof(payload));
	CHECK(length > 0 && server_reads(payload, length) == 1 && server_view.update_id == 1 && server_view.ticks == 4);
	ce_input_sent(&input);
	CHECK(input.next_id == 2 && ce_input_untaken(&input) == 2);
	/* (sent twice by mistake: counted once) */
	ce_input_sent(&input);
	CHECK(input.next_id == 2 && ce_input_untaken(&input) == 2);
}

static void test_untaken(void)
{
	struct ce_input input;
	unsigned char payload[64];
	int index, sent = 0;

	ce_input_reset(&input);
	/* (no answer from the server: 63 updates, then none) */
	for (index = 0; index < 80; index++)
	{
		ce_input_tick(&input, NULL);
		if (send_one(&input, payload, sizeof(payload)))
			sent++;
	}
	CHECK(sent == CE_INPUT_UNTAKEN && ce_input_untaken(&input) == CE_INPUT_UNTAKEN);
	/* (with 63 untaken, the next number is the only one never sent: not
	taken. The one after it goes round to the oldest untaken, 0) */
	ce_input_taken(&input, input.next_id);
	CHECK(ce_input_untaken(&input) == CE_INPUT_UNTAKEN && input.taken == -1);
	CHECK((input.next_id + 1) % CE_INPUT_UPDATE_IDS == 0);
	/* (the server took up to update 59: 3 left untaken, sending again) */
	ce_input_taken(&input, 59);
	CHECK(ce_input_untaken(&input) == 3 && input.taken == 59);
	ce_input_tick(&input, NULL);
	CHECK(send_one(&input, payload, sizeof(payload)) > 0 && ce_input_untaken(&input) == 4);
	/* (an older number, or the same: nothing changes) */
	ce_input_taken(&input, 40);
	ce_input_taken(&input, 59);
	CHECK(ce_input_untaken(&input) == 4);
	/* (all taken; numbers go round from 63 to 0) */
	ce_input_taken(&input, 63);
	CHECK(ce_input_untaken(&input) == 0);
	for (index = 0; index < 5; index++)
	{
		ce_input_tick(&input, NULL);
		CHECK(send_one(&input, payload, sizeof(payload)) > 0);
	}
	ce_input_taken(&input, 2);
	CHECK(ce_input_untaken(&input) == 2 && input.next_id == 5);
	/* (a number never sent: the next one, with 63 untaken or with 2) */
	ce_input_taken(&input, input.next_id);
	CHECK(ce_input_untaken(&input) == 2);
	ce_input_taken(&input, (input.next_id + 1) % CE_INPUT_UPDATE_IDS);
	CHECK(ce_input_untaken(&input) == 2);
	/* (no room in out: nothing sent, nothing lost) */
	ce_input_tick(&input, NULL);
	CHECK(!send_one(&input, payload, 4) && ce_input_untaken(&input) == 2);
}

static void test_wire_numbers(void)
{
	float forward, left;
	unsigned int bits;
	int forward_wish, left_wish;

	CHECK(ce_input_control_bits(0x7fff) == 0x3ff && ce_input_control_bits(1u << 14) == 1u << 9);
	CHECK(ce_input_control_bits(1u << 2 | 1u << 3 | 1u << 5 | 1u << 8 | 1u << 9) == 0);
	/* (each throttle reads back as itself in our server's reading) */
	for (forward_wish = -1; forward_wish <= 1; forward_wish++)
	{
		for (left_wish = -1; left_wish <= 1; left_wish++)
		{
			ce_throttle((int)ce_input_throttle((float)forward_wish, (float)left_wish), &forward, &left);
			CHECK((forward > 0.5f) == (forward_wish > 0) && (forward < -0.5f) == (forward_wish < 0));
			CHECK((left > 0.5f) == (left_wish > 0) && (left < -0.5f) == (left_wish < 0));
		}
	}
	bits = ce_input_facing(100.0f);
	CHECK(bits == 0);
}

/* ---------- rcon: our client's request read by our server, our server's
response read by our client, and each read by the definitions' reader (so
the widths agree with Custom Edition's own table: ce_deltas.c) */

static struct ce_rcon_request rcon_heard;
static int rcon_requests;

static void server_rcon(void *context, const struct ce_rcon_request *request)
{
	(void)context;
	rcon_heard = *request;
	rcon_requests++;
}

static void text_of_field(const struct ce_delta *delta, int field, char *out, int size)
{
	int count, index;
	const unsigned int *values = ce_delta_value(delta, field, &count);

	for (index = 0; values && index < count && index < size - 1; index++)
		out[index] = (char)values[index];
	out[index] = 0;
}

static void test_rcon(void)
{
	unsigned char payload[128];
	struct ce_reader_visitor visitor;
	struct ce_payload response;
	char text[128];
	int length;

	/* the request: the password cut at 8, the command at 64, the rest as '?' */
	length = ce_input_rcon_payload("password", "i_have_chimera", payload, sizeof(payload));
	CHECK(length > 0);
	rcon_requests = 0;
	memset(&server_view, 0, sizeof(server_view));
	CHECK(ce_payload_read_client_messages(payload, length, &server_view, NULL, server_rcon, NULL) == 0);
	CHECK(rcon_requests == 1 && !strcmp(rcon_heard.password, "password") &&
		!strcmp(rcon_heard.command, "i_have_chimera"));
	length = ce_input_rcon_payload("longer_than_8", "x\tz", payload, sizeof(payload));
	CHECK(length > 0 && ce_payload_read_client_messages(payload, length, &server_view, NULL, server_rcon, NULL) == 0);
	CHECK(rcon_requests == 2 && !strcmp(rcon_heard.password, "longer_t") && !strcmp(rcon_heard.command, "x?z"));
	memset(&visitor, 0, sizeof(visitor));
	visitor.delta = on_delta;
	deltas = 0;
	CHECK(ce_read_server_payload(payload, length, &visitor, NULL) == 1 && deltas == 1 && read_delta.type == 55);
	text_of_field(&read_delta, 0, text, sizeof(text));
	CHECK(!strcmp(text, "longer_t"));
	text_of_field(&read_delta, 1, text, sizeof(text));
	CHECK(!strcmp(text, "x?z"));
	/* the response: up to 80 characters, read back by our client */
	ce_payload_begin(&response, payload, sizeof(payload));
	ce_payload_put_rcon_response(&response, "|ngot_chimera?");
	length = ce_payload_end(&response);
	deltas = 0;
	CHECK(length > 0 && ce_read_server_payload(payload, length, &visitor, NULL) == 1 && deltas == 1 &&
		read_delta.type == 56);
	text_of_field(&read_delta, 0, text, sizeof(text));
	CHECK(!strcmp(text, "|ngot_chimera?"));
	ce_payload_begin(&response, payload, sizeof(payload));
	ce_payload_put_rcon_response(&response,
		"0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890");
	length = ce_payload_end(&response);
	deltas = 0;
	CHECK(length > 0 && ce_read_server_payload(payload, length, &visitor, NULL) == 1 && deltas == 1);
	text_of_field(&read_delta, 0, text, sizeof(text));
	CHECK(strlen(text) == 80);
}

int main(void)
{
	test_updates_read_back();
	test_failed_send();
	test_untaken();
	test_wire_numbers();
	test_rcon();
	if (failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("ok\n");
	return 0;
}
