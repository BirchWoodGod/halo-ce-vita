/*
CE_OBJECTS_READ_FUZZ.C

libFuzzer's entry for how our client reads a Custom Edition server's
object and player deltas (port/linux/src/ce_objects_read.c), behind the
payload reader (ce_reader.c) as the game has it: each input one payload
(its length field set to match half the time, the compact motion half
the time), each delta read as an object's creation, update or deletion
and as a player's action, and every number that comes out checked against
its range. Built by tools/test_host_fuzz.py (target ce_objects_read).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_objects_read.h"
#include "../src/ce_reader.h"
#include "../src/ce_wire.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static struct ce_remote_action actions[CE_OBJECTS_PLAYERS];
static struct ce_remote_player players[CE_OBJECTS_PLAYERS];

static void check_place(const float point[3])
{
	int index;

	for (index = 0; index < 3; index++)
	{
		if (!(fabsf(point[index]) <= CE_OBJECTS_WORLD))
			__builtin_trap();
	}
}

static void check_finite(const float vector[3])
{
	if (!isfinite(vector[0]) || !isfinite(vector[1]) || !isfinite(vector[2]))
		__builtin_trap();
}

static void check_unit(const float vector[3])
{
	float length = vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2];

	if (!(length > 0.5f && length < 1.5f))
		__builtin_trap();
}

static void delta(void *context, const struct ce_delta *read)
{
	struct ce_object_new made;
	struct ce_object_update update;
	static const float last[3] = { 100.0f, -200.0f, 4.0f };
	int index, player;

	(void)context;
	if (ce_object_new_read(read, &made))
	{
		if (made.number < 1 || made.number >= CE_OBJECTS_NUMBERS || made.owner_team < -1 ||
			made.owner_team >= CE_OBJECTS_TEAMS || made.owner_player < -1 || made.owner_player >= CE_OBJECTS_PLAYERS ||
			made.netgame_item < 0 || made.netgame_item > 0xffff)
		{
			__builtin_trap();
		}
		if (made.have_position)
			check_place(made.position);
		else if (made.type != CE_OBJECTS_WEAPON_NEW && made.type != CE_OBJECTS_NETGAME_EQUIPMENT_NEW)
			__builtin_trap();
		if (made.have_forward)
			check_unit(made.forward);
		if (made.have_up)
			check_unit(made.up);
		if (made.have_velocity)
			check_finite(made.velocity);
		if (made.have_angular_velocity)
			check_finite(made.angular_velocity);
		for (index = 0; made.have_colors && index < 12; index++)
		{
			if (!(made.colors[index] >= 0.0f && made.colors[index] <= 1.0f))
				__builtin_trap();
		}
		if ((made.have_grenades && (made.grenades[0] < 0 || made.grenades[0] > 7 || made.grenades[1] < 0 ||
			made.grenades[1] > 7)) || (made.have_body && !(made.body >= 0.0f && made.body <= 1.0f)) ||
			(made.have_shield && !(made.shield >= 0.0f && made.shield <= 3.0f)) ||
			(made.have_age && !(made.age >= 0.0f && made.age <= 1.0f)))
		{
			__builtin_trap();
		}
		for (index = 0; index < 2; index++)
		{
			if ((made.have_total[index] && (made.total[index] < 0 || made.total[index] > 0xffff)) ||
				(made.have_loaded[index] && (made.loaded[index] < 0 || made.loaded[index] > 0xffff)))
			{
				__builtin_trap();
			}
		}
	}
	if (ce_object_update_read(read, last, &update))
	{
		if (update.number < 1 || update.number >= CE_OBJECTS_NUMBERS)
			__builtin_trap();
		if (update.have_position)
			check_place(update.position);
		if (update.have_velocity)
			check_finite(update.velocity);
		if (update.have_angular_velocity)
			check_finite(update.angular_velocity);
		if (update.have_forward)
			check_unit(update.forward);
		if (update.have_up)
			check_unit(update.up);
		if ((update.have_grenades && (update.grenades[0] > 7 || update.grenades[1] > 7)) ||
			(update.have_body && !(update.body >= 0.0f && update.body <= 1.0f)) ||
			(update.have_shield && !(update.shield >= 0.0f && update.shield <= 3.0f)))
		{
			__builtin_trap();
		}
	}
	index = ce_object_deletion_read(read);
	if (index < 0 || index >= CE_OBJECTS_NUMBERS)
		__builtin_trap();
	/* (players: a slot, a number, a spawn's objects and seat, a remote
	player's place, each in range) */
	{
		struct ce_player_create create;
		struct ce_player_spawn_read spawn;
		struct ce_remote_place place;
		/* (where the unit is now: sometimes at the world's edge, so an offset
		can pass it) */
		float last[3] = { read->type & 1 ? 4999.0f : 0.0f, -4999.0f, 0.0f };
		int weapon, vehicle;

		if (ce_player_create_read(read, &create) && (create.slot < 0 || create.slot >= CE_OBJECTS_SLOTS ||
			create.number < 0 || create.number >= CE_OBJECTS_PLAYERS || create.team < -1 ||
			create.team >= CE_OBJECTS_TEAMS || (create.handle && !(create.handle >> 16)) || create.handle == 0xffffffffu))
		{
			__builtin_trap();
		}
		if (ce_player_spawn_read(read, &spawn))
		{
			if (spawn.number < 0 || spawn.number >= CE_OBJECTS_PLAYERS || spawn.biped < 1 ||
				spawn.biped >= CE_OBJECTS_NUMBERS || spawn.vehicle < 0 || spawn.vehicle >= CE_OBJECTS_NUMBERS ||
				(spawn.vehicle ? spawn.seat < 0 || spawn.seat >= CE_OBJECTS_SEATS : spawn.seat != -1) ||
				spawn.weapon < -1 || spawn.weapon >= CE_OBJECTS_WEAPONS)
			{
				__builtin_trap();
			}
			for (weapon = 0; weapon < CE_OBJECTS_WEAPONS; weapon++)
			{
				if (spawn.weapons[weapon] < 0 || spawn.weapons[weapon] >= CE_OBJECTS_NUMBERS)
					__builtin_trap();
			}
		}
		vehicle = ce_remote_place_vehicle(read);
		if (vehicle < 0 || vehicle >= CE_OBJECTS_NUMBERS)
			__builtin_trap();
		if (ce_remote_place_read(read, last, &place))
		{
			if (place.number < 0 || place.number >= CE_OBJECTS_PLAYERS || place.vehicle != vehicle)
				__builtin_trap();
			check_place(place.position);
			if (place.have_velocity)
				check_finite(place.velocity);
			if (place.have_angular_velocity)
				check_finite(place.angular_velocity);
			if (place.have_forward)
				check_unit(place.forward);
			if (place.have_up)
				check_unit(place.up);
		}
	}
	/* (an action taken onto its baseline, as the game takes them: the
number in range, the action's choices in range) */
	index = ce_remote_action_take(players, read);
	if (index >= CE_OBJECTS_PLAYERS || (index >= 0 && (players[index].action.weapon < -1 ||
		players[index].action.weapon > 3 || players[index].action.grenade < -1 || players[index].action.grenade > 1 ||
		(players[index].action.control_flags & ~0x7fffu) || players[index].baseline_id < -1 ||
		players[index].baseline_id > 1)))
	{
		__builtin_trap();
	}
	/* (an action onto the player's kept one, as the game keeps them) */
	if (read->fields > 0 && read->field[0].form != CE_FORM_NOT_SENT && read->field[0].count == 1)
	{
		player = (int)(read->word[read->field[0].first] & 31);
		index = ce_remote_action_read(read, &actions[player]);
		if (index >= 0)
		{
			struct ce_remote_action *action = &actions[index];

			if (index >= CE_OBJECTS_PLAYERS || action->weapon < -1 || action->weapon > 3 || action->grenade < -1 ||
				action->grenade > 1 || (action->control_flags & ~0x7fffu) ||
				!(action->yaw >= 0.0f && action->yaw < 6.2832f) || !(action->pitch >= -1.5708f && action->pitch <= 1.5708f) ||
				!(action->forward >= -1.0f && action->forward <= 1.0f) || !(action->left >= -1.0f && action->left <= 1.0f))
			{
				__builtin_trap();
			}
		}
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	unsigned char payload[CE_PACKET_SIZE];
	struct ce_reader_visitor visitor;
	int length = size > CE_PACKET_SIZE ? CE_PACKET_SIZE : (int)size;

	memset(&visitor, 0, sizeof(visitor));
	visitor.delta = delta;
	if (!length)
		return 0;
	{
		int index;

		for (index = 0; index < CE_OBJECTS_PLAYERS; index++)
			ce_remote_player_reset(&players[index]);
	}
	/* (the compact motion half the time) */
	visitor.compact = data[0] >> 1 & 1;
	memcpy(payload, data, (size_t)length);
	if (data[0] & 1 && length >= 2)
	{
		payload[0] = (unsigned char)length;
		payload[1] = (unsigned char)((payload[1] & 0xf8) | ((length >> 8) & 7));
	}
	ce_read_server_payload(payload, length, &visitor, NULL);
	return 0;
}
