/*
CE_OBJECTS_READ_TEST.C

Tests of how our client reads a Custom Edition server's object and player
deltas (port/linux/src/ce_objects_read.c): objects and actions written by
our own dedicated server's writers (port/common/server/host/ce_messages.c) read
back, and fields made hostile by hand refused or left out. Run by
tools/test_ce_client.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_objects_read.h"
#include "../src/ce_reader.h"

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

#define NEAR(a, b) (fabsf((a) - (b)) < 0.01f)

static struct ce_delta deltas[8];
static int delta_count;

static void keep(void *context, const struct ce_delta *delta)
{
	(void)context;
	if (delta_count < 8)
		deltas[delta_count++] = *delta;
}

/* the payload's deltas, read as our client reads them */
static void read_back(struct ce_payload *payload, unsigned char *out)
{
	struct ce_reader_visitor visitor;
	int length = ce_payload_end(payload);

	memset(&visitor, 0, sizeof(visitor));
	visitor.delta = keep;
	delta_count = 0;
	CHECK(ce_read_server_payload(out, length, &visitor, NULL) >= 0);
}

static void put_float(struct ce_delta *delta, int field, int component, float value)
{
	memcpy(&delta->word[delta->field[field].first + component], &value, sizeof(value));
}

static void test_biped(void)
{
	unsigned char out[512];
	struct ce_payload payload;
	struct ce_biped_create biped;
	struct ce_object_new read;
	struct ce_delta hostile;
	float up[3] = { 0.0f, 0.0f, 1.0f }, forward[3] = { 1.0f, 0.0f, 0.0f };
	int index;

	memset(&biped, 0, sizeof(biped));
	biped.object.definition = 0xe1740123u;
	biped.object.object = 7;
	biped.object.owner = 1;
	biped.object.player = 2;
	biped.object.position[0] = 10.0f;
	biped.object.position[1] = 20.0f;
	biped.object.position[2] = 3.0f;
	ce_direction(forward, biped.object.forward);
	ce_direction(up, biped.object.up);
	for (index = 0; index < 12; index++)
		biped.change_colors[index] = 0.5f;
	biped.grenades[0] = 2;
	biped.grenades[1] = 3;
	biped.body = 7;
	biped.shield = 21;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_biped_create(&payload, &biped);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_OBJECTS_BIPED_NEW);
	CHECK(ce_object_new_read(&deltas[0], &read) == 1);
	CHECK(read.definition == 0xe1740123u && read.number == 7 && read.owner_team == 1 && read.owner_player == 2);
	CHECK(read.have_position && NEAR(read.position[0], 10.0f) && NEAR(read.position[1], 20.0f) &&
		NEAR(read.position[2], 3.0f));
	CHECK(read.have_up && NEAR(read.up[2], 1.0f) && read.have_forward && NEAR(read.forward[0], 1.0f));
	CHECK(read.have_colors && NEAR(read.colors[5], 0.5f));
	CHECK(read.have_grenades && read.grenades[0] == 2 && read.grenades[1] == 3);
	CHECK(read.have_body && NEAR(read.body, 1.0f) && read.have_shield && NEAR(read.shield, 1.0f));
	/* (hostile: object number 0, a place out of the world or not a number,
	a color past 1, a team past 15) */
	hostile = deltas[0];
	hostile.word[hostile.field[1].first] = 0;
	CHECK(ce_object_new_read(&hostile, &read) == 0);
	hostile = deltas[0];
	put_float(&hostile, 11, 0, 6000.0f);
	CHECK(ce_object_new_read(&hostile, &read) == 0);
	hostile = deltas[0];
	put_float(&hostile, 11, 1, NAN);
	CHECK(ce_object_new_read(&hostile, &read) == 0);
	hostile = deltas[0];
	put_float(&hostile, 7, 3, 7.0f);
	hostile.word[hostile.field[2].first] = 0xffff;
	CHECK(ce_object_new_read(&hostile, &read) == 1 && NEAR(read.colors[3], 1.0f) && read.owner_team == -1);
}

static void test_weapon(void)
{
	unsigned char out[512];
	struct ce_payload payload;
	struct ce_weapon_create weapon;
	struct ce_object_new read;

	memset(&weapon, 0, sizeof(weapon));
	weapon.object.definition = 0xe1740200u;
	weapon.object.object = 511;
	weapon.object.owner = 0xffff;
	weapon.baseline = 1;
	weapon.ammunition[0] = 120;
	weapon.magazine[0] = 60;
	weapon.age = 63;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_weapon_create(&payload, &weapon);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_OBJECTS_WEAPON_NEW);
	CHECK(ce_object_new_read(&deltas[0], &read) == 1);
	CHECK(read.number == 511 && read.owner_team == -1);
	CHECK(read.have_total[0] && read.total[0] == 120 && read.have_loaded[0] && read.loaded[0] == 60);
	CHECK(read.have_age && NEAR(read.age, 1.0f));
}

static void test_deletion(void)
{
	unsigned char out[64];
	struct ce_payload payload;

	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_object_delete(&payload, 300);
	read_back(&payload, out);
	CHECK(delta_count == 1 && ce_object_deletion_read(&deltas[0]) == 300);
	deltas[0].word[deltas[0].field[0].first] = 0;
	CHECK(ce_object_deletion_read(&deltas[0]) == 0);
}

static void test_actions(void)
{
	unsigned char out[256];
	struct ce_payload payload;
	struct ce_remote_actions actions;
	struct ce_remote_action action;
	float facing[3] = { 0.0f, 1.0f, 0.0f };

	memset(&actions, 0, sizeof(actions));
	actions.player = 3;
	actions.ticks = 1;
	actions.control_flags = 1u << 0 | 1u << 14;
	ce_direction(facing, actions.facing);
	actions.throttle = 2;
	actions.primary_trigger = 1;
	/* (out of range: weapon 5, grenade 2) */
	actions.weapon = 5;
	actions.grenade = 2;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_remote_player_actions(&payload, &actions);
	read_back(&payload, out);
	CHECK(delta_count == 1);
	ce_remote_action_reset(&action);
	action.weapon = 1;
	action.grenade = 0;
	CHECK(ce_remote_action_read(&deltas[0], &action) == 3);
	CHECK(action.control_flags == (1u << 0 | 1u << 14));
	CHECK(NEAR(action.yaw, 1.5708f) && NEAR(action.pitch, 0.0f));
	CHECK(action.primary_trigger == 1);
	/* (a bad choice doesn't stay: none) */
	CHECK(action.weapon == -1 && action.grenade == -1);
	/* (none on the wire, 7 and 3, is none too; 0 to 3 and 0 to 1 stay) */
	actions.weapon = 2;
	actions.grenade = 1;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_remote_player_actions(&payload, &actions);
	read_back(&payload, out);
	CHECK(ce_remote_action_read(&deltas[0], &action) == 3 && action.weapon == 2 && action.grenade == 1);
	actions.weapon = 7;
	actions.grenade = 3;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_remote_player_actions(&payload, &actions);
	read_back(&payload, out);
	CHECK(ce_remote_action_read(&deltas[0], &action) == 3 && action.weapon == -1 && action.grenade == -1);
}

/* a super remote players action update (38) for player 2: whole or
partial, its update number and baseline id, and its control flags (the
wire's 10 bits) or none sent (-1) */
static void action_update(struct ce_delta *delta, int partial, int update_id, int baseline_id, int flags)
{
	int index;

	memset(delta, 0, sizeof(*delta));
	delta->type = 38;
	delta->partial = partial;
	delta->entries = 1;
	delta->fields = 10;
	for (index = 0; index < 10; index++)
		delta->field[index].form = CE_FORM_NOT_SENT;
	for (index = 0; index < 3; index++)
	{
		delta->field[index].form = CE_FORM_WHOLE;
		delta->field[index].count = 1;
		delta->field[index].first = (unsigned short)delta->words;
		delta->word[delta->words++] = index == 0 ? 2u : index == 1 ? (unsigned int)update_id : (unsigned int)baseline_id;
	}
	if (flags >= 0)
	{
		delta->field[4].form = CE_FORM_WHOLE;
		delta->field[4].count = 1;
		delta->field[4].first = (unsigned short)delta->words;
		delta->word[delta->words++] = (unsigned int)flags;
	}
}

/* the trigger (the wire's bit 6) as player 2's action has it */
static int trigger(const struct ce_remote_player *players)
{
	return (players[2].action.control_flags >> 11) & 1;
}

static void test_action_baselines(void)
{
	static struct ce_remote_player players[CE_OBJECTS_PLAYERS];
	struct ce_delta delta;
	int index;

	for (index = 0; index < CE_OBJECTS_PLAYERS; index++)
		ce_remote_player_reset(&players[index]);
	/* (the first update only sets where the numbers start; a partial one
	with no baseline yet is thrown away) */
	action_update(&delta, 1, 1, 0, 1 << 6);
	CHECK(ce_remote_action_take(players, &delta) == -1);
	action_update(&delta, 0, 1, 0, 0);
	CHECK(ce_remote_action_take(players, &delta) == -1 && players[2].baseline_id == 0);
	/* (whole: baseline 0, not firing) */
	action_update(&delta, 0, 2, 0, 0);
	CHECK(ce_remote_action_take(players, &delta) == 2 && !trigger(players));
	/* (partial, firing; then the flags left out: the baseline's, released,
	not the last update's firing) */
	action_update(&delta, 1, 3, 0, 1 << 6);
	CHECK(ce_remote_action_take(players, &delta) == 2 && trigger(players));
	action_update(&delta, 1, 4, 0, -1);
	CHECK(ce_remote_action_take(players, &delta) == 2 && !trigger(players));
	/* (another baseline id than ours: thrown away, the action as it was) */
	action_update(&delta, 1, 5, 1, 1 << 6);
	CHECK(ce_remote_action_take(players, &delta) == -1 && !trigger(players));
	/* (an update not ahead of the last: thrown away) */
	action_update(&delta, 1, 4, 0, 1 << 6);
	CHECK(ce_remote_action_take(players, &delta) == -1);
	action_update(&delta, 1, 4 + 32, 0, 1 << 6);
	CHECK(ce_remote_action_take(players, &delta) == -1);
	/* (a whole update, firing, as baseline 1 (whole ones aren't held to the
	order): the partial ones on it keep firing until one releases it; the
	numbers wrap from 63 to 0) */
	action_update(&delta, 0, 62, 1, 1 << 6);
	CHECK(ce_remote_action_take(players, &delta) == 2 && trigger(players) && players[2].baseline_id == 1);
	action_update(&delta, 1, 63, 1, -1);
	CHECK(ce_remote_action_take(players, &delta) == 2 && trigger(players));
	action_update(&delta, 1, 1, 1, 0);
	CHECK(ce_remote_action_take(players, &delta) == 2 && !trigger(players));
	action_update(&delta, 1, 2, 1, -1);
	CHECK(ce_remote_action_take(players, &delta) == 2 && trigger(players));
	/* (another player's untouched; a number past 31 is none) */
	CHECK(!players[3].action.control_flags && players[3].baseline_id == -1);
	delta.word[delta.field[0].first] = 40;
	CHECK(ce_remote_action_take(players, &delta) == -1);
}

/* a field's one word set by hand (a hostile server's) */
static void put_word(struct ce_delta *delta, int field, unsigned int value)
{
	delta->word[delta->field[field].first] = value;
}

static void test_player_create(void)
{
	unsigned char out[64];
	struct ce_payload payload;
	struct ce_player_create read;
	struct ce_delta hostile;

	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_player_add(&payload, 3, 0xec700003u, 17, 1);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_OBJECTS_PLAYER_CREATE);
	CHECK(ce_player_create_read(&deltas[0], &read) == 1 && read.slot == 3 && read.number == 17 && read.team == 1 &&
		read.handle == 0xec700003u);
	/* (a handle with no salt, or none: no handle) */
	hostile = deltas[0];
	put_word(&hostile, 1, 3);
	CHECK(ce_player_create_read(&hostile, &read) == 1 && read.handle == 0);
	hostile = deltas[0];
	put_word(&hostile, 1, 0xffffffffu);
	CHECK(ce_player_create_read(&hostile, &read) == 1 && read.handle == 0);
	/* (a slot past the roster's 16: refused; a team past 15: none) */
	hostile = deltas[0];
	put_word(&hostile, 0, 16);
	CHECK(ce_player_create_read(&hostile, &read) == 0);
	hostile = deltas[0];
	put_word(&hostile, 0, 255);
	CHECK(ce_player_create_read(&hostile, &read) == 0);
	hostile = deltas[0];
	put_word(&hostile, 2, 32);
	CHECK(ce_player_create_read(&hostile, &read) == 0);
	hostile = deltas[0];
	put_word(&hostile, 3, 0xffffffffu);
	CHECK(ce_player_create_read(&hostile, &read) == 1 && read.team == -1);
	/* (another delta: not one) */
	hostile = deltas[0];
	hostile.type = CE_OBJECTS_PLAYER_SPAWN;
	CHECK(ce_player_create_read(&hostile, &read) == 0);
}

static void test_player_spawn(void)
{
	unsigned char out[128];
	struct ce_payload payload;
	struct ce_player_spawn spawn;
	struct ce_player_spawn_read read;
	struct ce_delta hostile;

	memset(&spawn, 0, sizeof(spawn));
	spawn.player = 5;
	spawn.biped = 40;
	spawn.team = 1;
	spawn.weapons[0] = 41;
	spawn.weapons[1] = 42;
	spawn.unknown_mediums[0] = 1;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_player_spawn(&payload, &spawn);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_OBJECTS_PLAYER_SPAWN);
	CHECK(ce_player_spawn_read(&deltas[0], &read) == 1);
	CHECK(read.number == 5 && read.biped == 40 && read.weapons[0] == 41 && read.weapons[1] == 42 &&
		read.weapons[2] == 0 && read.weapons[3] == 0 && read.weapon == 1);
	/* (on foot: no vehicle, no seat) */
	CHECK(read.vehicle == 0 && read.seat == -1);
	/* (in a vehicle's seat) */
	spawn.unknown_object = 60;
	spawn.unknown_medium = 2;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_player_spawn(&payload, &spawn);
	read_back(&payload, out);
	CHECK(ce_player_spawn_read(&deltas[0], &read) == 1 && read.vehicle == 60 && read.seat == 2);
	/* (a seat past any vehicle's: no seat, and no vehicle with it) */
	hostile = deltas[0];
	put_word(&hostile, 4, 0xffff);
	CHECK(ce_player_spawn_read(&hostile, &read) == 1 && read.vehicle == 0 && read.seat == -1);
	/* (no biped (0): refused; a weapon index past 3: the unit's own) */
	hostile = deltas[0];
	put_word(&hostile, 1, 0);
	CHECK(ce_player_spawn_read(&hostile, &read) == 0);
	hostile = deltas[0];
	put_word(&hostile, 9, 7);
	CHECK(ce_player_spawn_read(&hostile, &read) == 1 && read.weapon == -1);
	hostile = deltas[0];
	put_word(&hostile, 9, 0xffff);
	CHECK(ce_player_spawn_read(&hostile, &read) == 1 && read.weapon == -1);
	/* (a player number past 31, or a weapon's number past 511: refused, none) */
	hostile = deltas[0];
	put_word(&hostile, 0, 40);
	CHECK(ce_player_spawn_read(&hostile, &read) == 0);
	hostile = deltas[0];
	put_word(&hostile, 6, 600);
	CHECK(ce_player_spawn_read(&hostile, &read) == 1 && read.weapons[1] == 0);
}

static void test_remote_places(void)
{
	unsigned char out[256];
	struct ce_payload payload;
	struct ce_vehicle_motion motion;
	struct ce_remote_place read;
	struct ce_delta hostile;
	float position[3] = { 50.0f, -60.0f, 2.5f }, last[3] = { 0.0f, 0.0f, 0.0f };
	float forward[3] = { 0.0f, 1.0f, 0.0f }, up[3] = { 0.0f, 0.0f, 1.0f };

	/* (on foot) */
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_remote_player_position(&payload, 9, 4, 1, position);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_OBJECTS_REMOTE_POSITION);
	CHECK(ce_remote_place_vehicle(&deltas[0]) == 0);
	CHECK(ce_remote_place_read(&deltas[0], last, &read) == 1 && read.number == 9 && read.vehicle == 0 &&
		NEAR(read.position[0], 50.0f) && NEAR(read.position[1], -60.0f) && NEAR(read.position[2], 2.5f));
	CHECK(!read.have_velocity && !read.have_forward);
	/* (the wire's whole positions can't pass the world's edge: its largest
	is the edge, taken) */
	hostile = deltas[0];
	put_word(&hostile, 3, 0x7fffffffu);
	CHECK(ce_remote_place_read(&hostile, last, &read) == 1 && read.position[0] <= 5000.0f);
	hostile = deltas[0];
	put_word(&hostile, 0, 32);
	CHECK(ce_remote_place_read(&hostile, last, &read) == 0);
	/* (a whole position doesn't depend on where the unit is now, even
	nowhere) */
	{
		float lost[3] = { NAN, INFINITY, 0.0f };

		CHECK(ce_remote_place_read(&deltas[0], lost, &read) == 1 && NEAR(read.position[0], 50.0f) &&
			isfinite(read.position[1]));
	}
	/* (driving) */
	memset(&motion, 0, sizeof(motion));
	memcpy(motion.position, position, sizeof(position));
	motion.velocity[0] = 3.0f;
	motion.angular_velocity[2] = 0.5f;
	ce_direction(forward, motion.forward);
	ce_direction(up, motion.up);
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_remote_vehicle_position(&payload, 9, 5, 2, 77, &motion);
	read_back(&payload, out);
	CHECK(delta_count == 1 && deltas[0].type == CE_OBJECTS_REMOTE_VEHICLE);
	CHECK(ce_remote_place_vehicle(&deltas[0]) == 77);
	CHECK(ce_remote_place_read(&deltas[0], last, &read) == 1 && read.vehicle == 77 && NEAR(read.position[1], -60.0f));
	CHECK(read.have_velocity && NEAR(read.velocity[0], 3.0f) && read.have_angular_velocity);
	CHECK(read.have_forward && NEAR(read.forward[1], 1.0f) && read.have_up && NEAR(read.up[2], 1.0f));
	/* (no vehicle (0) or one past 511: not taken) */
	hostile = deltas[0];
	put_word(&hostile, 3, 0);
	CHECK(ce_remote_place_vehicle(&hostile) == 0 && ce_remote_place_read(&hostile, last, &read) == 0);
	hostile = deltas[0];
	put_word(&hostile, 3, 512);
	CHECK(ce_remote_place_read(&hostile, last, &read) == 0);
	/* (other deltas: not places) */
	hostile = deltas[0];
	hostile.type = CE_OBJECTS_BIPED_UPDATE;
	CHECK(ce_remote_place_read(&hostile, last, &read) == 0 && ce_remote_place_vehicle(&hostile) == 0);
}

int main(void)
{
	test_biped();
	test_weapon();
	test_deletion();
	test_actions();
	test_action_baselines();
	test_player_create();
	test_player_spawn();
	test_remote_places();
	if (failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("ok\n");
	return 0;
}
