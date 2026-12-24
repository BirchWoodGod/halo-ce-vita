/*
CE_OBJECTS_READ.C

A Custom Edition server's object and player deltas as plain numbers in
range (ce_objects_read.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ce_objects_read.h"
#include "ce_input.h"

#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846

/* ---------- fields */

static int word_of(const struct ce_delta *delta, int field, unsigned int *out)
{
	int count;
	const unsigned int *value = ce_delta_value(delta, field, &count);

	if (!value || count != 1)
		return 0;
	*out = *value;
	return 1;
}

static int in_world(const float point[3])
{
	return fabsf(point[0]) <= CE_OBJECTS_WORLD && fabsf(point[1]) <= CE_OBJECTS_WORLD &&
		fabsf(point[2]) <= CE_OBJECTS_WORLD;
}

/* a point's reals (a partial one's components not sent kept from point) */
static int point_of(const struct ce_delta *delta, int field, float point[3])
{
	float values[3];

	memcpy(values, point, sizeof(values));
	if (ce_delta_reals(delta, field, values) != 3 || !in_world(values))
		return 0;
	memcpy(point, values, sizeof(values));
	return 1;
}

/* a position (whole, or an offset from point) */
static int position_of(const struct ce_delta *delta, int field, float point[3])
{
	float values[3];

	memcpy(values, point, sizeof(values));
	if (!ce_delta_position(delta, field, values) || !in_world(values))
		return 0;
	memcpy(point, values, sizeof(values));
	return 1;
}

static int velocity_of(const struct ce_delta *delta, int field, float out[3])
{
	float values[3];

	if (!ce_delta_velocity(delta, field, values) || !isfinite(values[0]) || !isfinite(values[1]) ||
		!isfinite(values[2]))
	{
		return 0;
	}
	memcpy(out, values, sizeof(values));
	return 1;
}

static int direction_of(const struct ce_delta *delta, int field, float out[3])
{
	float values[3];
	float length;

	if (!ce_delta_direction(delta, field, values))
		return 0;
	length = values[0] * values[0] + values[1] * values[1] + values[2] * values[2];
	if (!(length > 0.5f && length < 1.5f))
		return 0;
	memcpy(out, values, sizeof(values));
	return 1;
}

/* an object number field: 1 to 511, or 0 */
static int number_of(const struct ce_delta *delta, int field)
{
	unsigned int number;

	return word_of(delta, field, &number) && number > 0 && number < CE_OBJECTS_NUMBERS ? (int)number : 0;
}

/* the grenade counts' 6 bits: plasma in the low 3, frag in the high (as
Custom Edition's clients read our server's) */
static void grenades_of(unsigned int value, int grenades[2])
{
	grenades[0] = (int)(value >> 3 & 7);
	grenades[1] = (int)(value & 7);
}

/* ---------- new objects */

/* the fields every new object starts with */
static int start(const struct ce_delta *delta, struct ce_object_new *out)
{
	unsigned int value;

	if (!word_of(delta, 0, &out->definition) || !(out->number = number_of(delta, 1)))
		return 0;
	out->owner_team = word_of(delta, 2, &value) && value < CE_OBJECTS_TEAMS ? (int)value : -1;
	out->owner_player = word_of(delta, 3, &value) && value < CE_OBJECTS_PLAYERS ? (int)value : -1;
	return 1;
}

static void axes(const struct ce_delta *delta, int forward, int up, struct ce_object_new *out)
{
	out->have_forward = direction_of(delta, forward, out->forward);
	out->have_up = direction_of(delta, up, out->up);
}

int ce_object_new_read(const struct ce_delta *delta, struct ce_object_new *out)
{
	unsigned int value;
	int index;

	memset(out, 0, sizeof(*out));
	out->type = delta->type;
	out->owner_team = -1;
	out->owner_player = -1;
	switch (delta->type)
	{
	case CE_OBJECTS_VEHICLE_NEW:
		if (!start(delta, out) || !(out->have_position = point_of(delta, 10, out->position)))
			return 0;
		axes(delta, 11, 12, out);
		out->have_velocity = velocity_of(delta, 13, out->velocity);
		out->have_angular_velocity = velocity_of(delta, 14, out->angular_velocity);
		return 1;
	case CE_OBJECTS_BIPED_NEW:
	{
		int count;
		const unsigned int *colors;

		if (!start(delta, out) || !(out->have_position = point_of(delta, 11, out->position)))
			return 0;
		axes(delta, 5, 6, out);
		out->have_velocity = velocity_of(delta, 12, out->velocity);
		colors = ce_delta_value(delta, 7, &count);
		if (colors && count == 12)
		{
			out->have_colors = 1;
			for (index = 0; index < 12; index++)
			{
				float color;

				memcpy(&color, &colors[index], sizeof(color));
				out->colors[index] = color >= 0.0f && color <= 1.0f ? color : 1.0f;
			}
		}
		if ((out->have_grenades = word_of(delta, 13, &value)) != 0)
			grenades_of(value, out->grenades);
		if ((out->have_body = word_of(delta, 14, &value)) != 0)
			out->body = (float)(value & 7) / 7.0f;
		if ((out->have_shield = word_of(delta, 15, &value)) != 0)
			out->shield = (float)(value & 63) / 21.0f;
		return 1;
	}
	case CE_OBJECTS_PROJECTILE_NEW:
		if (!start(delta, out) || !(out->have_position = position_of(delta, 9, out->position)))
			return 0;
		axes(delta, 5, 6, out);
		out->have_angular_velocity = velocity_of(delta, 7, out->angular_velocity);
		out->have_velocity = velocity_of(delta, 10, out->velocity);
		return 1;
	case CE_OBJECTS_EQUIPMENT_NEW:
		if (!start(delta, out) || !(out->have_position = point_of(delta, 9, out->position)))
			return 0;
		axes(delta, 6, 7, out);
		out->have_velocity = velocity_of(delta, 10, out->velocity);
		out->have_angular_velocity = velocity_of(delta, 11, out->angular_velocity);
		return 1;
	case CE_OBJECTS_WEAPON_NEW:
		if (!start(delta, out))
			return 0;
		/* (a held weapon has no place of its own: its holder's) */
		out->have_position = point_of(delta, 9, out->position);
		axes(delta, 6, 7, out);
		out->have_velocity = velocity_of(delta, 10, out->velocity);
		for (index = 0; index < 2; index++)
		{
			if ((out->have_total[index] = word_of(delta, 11 + index, &value)) != 0)
				out->total[index] = (int)(value & 0xffff);
			if ((out->have_loaded[index] = word_of(delta, 14 + index, &value)) != 0)
				out->loaded[index] = (int)(value & 0xffff);
		}
		if ((out->have_age = word_of(delta, 13, &value)) != 0)
			out->age = (float)(value & 63) / 63.0f;
		return 1;
	case CE_OBJECTS_NETGAME_EQUIPMENT_NEW:
		if (!(out->number = number_of(delta, 0)) || !word_of(delta, 1, &out->definition) ||
			!word_of(delta, 2, &value) || value > 0xffff)
		{
			return 0;
		}
		out->netgame_item = (int)value;
		return 1;
	}
	return 0;
}

/* ---------- updates */

int ce_object_update_read(const struct ce_delta *delta, const float last[3], struct ce_object_update *out)
{
	unsigned int value;
	int index;

	memset(out, 0, sizeof(*out));
	out->type = delta->type;
	memcpy(out->position, last, sizeof(out->position));
	switch (delta->type)
	{
	case CE_OBJECTS_PROJECTILE_UPDATE:
		if (!(out->number = number_of(delta, 0)))
			return 0;
		out->have_position = position_of(delta, 4, out->position);
		out->have_velocity = velocity_of(delta, 5, out->velocity);
		return 1;
	case CE_OBJECTS_EQUIPMENT_UPDATE:
	case CE_OBJECTS_WEAPON_UPDATE:
		if (!(out->number = number_of(delta, 0)))
			return 0;
		out->have_position = point_of(delta, 4, out->position);
		out->have_velocity = velocity_of(delta, 5, out->velocity);
		if (delta->type == CE_OBJECTS_EQUIPMENT_UPDATE)
		{
			out->have_angular_velocity = velocity_of(delta, 6, out->angular_velocity);
			return 1;
		}
		for (index = 0; index < 2; index++)
		{
			if ((out->have_total[index] = word_of(delta, 6 + index, &value)) != 0)
				out->total[index] = (int)(value & 0xffff);
		}
		if ((out->have_age = word_of(delta, 8, &value)) != 0)
			out->age = (float)(value & 63) / 63.0f;
		return 1;
	case CE_OBJECTS_BIPED_UPDATE:
		if (!(out->number = number_of(delta, 0)))
			return 0;
		if ((out->have_grenades = word_of(delta, 5, &value)) != 0)
			grenades_of(value, out->grenades);
		if ((out->have_body = word_of(delta, 6, &value)) != 0)
			out->body = (float)(value & 7) / 7.0f;
		if ((out->have_shield = word_of(delta, 7, &value)) != 0)
			out->shield = (float)(value & 63) / 21.0f;
		return 1;
	case CE_OBJECTS_VEHICLE_UPDATE:
		if (!(out->number = number_of(delta, 2)))
			return 0;
		if ((out->have_at_rest = word_of(delta, 5, &value)) != 0)
			out->at_rest = value ? 1 : 0;
		out->have_position = position_of(delta, 6, out->position);
		out->have_velocity = velocity_of(delta, 7, out->velocity);
		out->have_angular_velocity = velocity_of(delta, 8, out->angular_velocity);
		out->have_forward = direction_of(delta, 9, out->forward);
		out->have_up = direction_of(delta, 10, out->up);
		return 1;
	}
	return 0;
}

int ce_object_deletion_read(const struct ce_delta *delta)
{
	return delta->type == CE_OBJECTS_DELETION ? number_of(delta, 0) : 0;
}

/* ---------- other players' actions */

void ce_remote_action_reset(struct ce_remote_action *action)
{
	memset(action, 0, sizeof(*action));
	action->weapon = -1;
	action->grenade = -1;
}

/* control flags of 10 bits (CE_INPUT_SENT_FLAGS), back to the unit's 15 */
static unsigned int control_flags_from(unsigned int bits)
{
	unsigned int flags = 0;
	int flag, sent = 0;

	for (flag = 0; flag < 16; flag++)
	{
		if (!(CE_INPUT_SENT_FLAGS >> flag & 1))
			continue;
		if (bits >> sent & 1)
			flags |= 1u << flag;
		sent++;
	}
	return flags;
}

/* a throttle of 4 bits (2 a component, left/right first: the low bit -1,
the high +1), as the server reads ours */
static void throttle_from(unsigned int bits, float *forward, float *left)
{
	float values[2] = { 0.0f, 0.0f };
	float length;
	int component;

	for (component = 1; component >= 0; component--)
	{
		if (bits & 1)
			values[component] = -1.0f;
		if (bits & 2)
			values[component] = 1.0f;
		bits >>= 2;
	}
	length = sqrtf(values[0] * values[0] + values[1] * values[1]);
	if (length > 0.0001f)
	{
		values[0] /= length;
		values[1] /= length;
	}
	*forward = values[0];
	*left = values[1];
}

void ce_remote_player_reset(struct ce_remote_player *player)
{
	ce_remote_action_reset(&player->baseline);
	ce_remote_action_reset(&player->action);
	player->baseline_id = -1;
	player->last_update = -1;
}

int ce_remote_action_take(struct ce_remote_player *players, const struct ce_delta *delta)
{
	struct ce_remote_player *player;
	struct ce_remote_action action;
	unsigned int number, update_id, baseline_id;
	int first;

	if ((delta->type != CE_OBJECTS_REMOTE_ACTION && delta->type != CE_OBJECTS_SUPER_REMOTE_ACTION &&
		delta->type != CE_OBJECTS_REMOTE_TOTAL_BIPED && delta->type != CE_OBJECTS_REMOTE_TOTAL_VEHICLE) ||
		!word_of(delta, 0, &number) || number >= CE_OBJECTS_PLAYERS || !word_of(delta, 1, &update_id) ||
		!word_of(delta, 2, &baseline_id))
	{
		return -1;
	}
	player = &players[number];
	update_id &= 63;
	baseline_id &= 1;
	if (!delta->partial)
	{
		/* (stateless: the new baseline) */
		ce_remote_action_reset(&action);
		if (ce_remote_action_read(delta, &action) < 0)
			return -1;
		player->baseline = action;
		player->baseline_id = (int)baseline_id;
	}
	else
	{
		int ahead;

		/* (incremental: on the baseline it names, newer than the last) */
		if ((int)baseline_id != player->baseline_id)
			return -1;
		if (player->last_update >= 0)
		{
			ahead = ((int)update_id - player->last_update + 64) % 64;
			if (!ahead || ahead > 31)
				return -1;
		}
		action = player->baseline;
		if (ce_remote_action_read(delta, &action) < 0)
			return -1;
	}
	first = player->last_update < 0;
	player->last_update = (int)update_id;
	if (first)
		return -1;
	player->action = action;
	return (int)number;
}

int ce_remote_action_read(const struct ce_delta *delta, struct ce_remote_action *action)
{
	unsigned int value, player;
	float facing[3];
	int first;

	switch (delta->type)
	{
	case CE_OBJECTS_REMOTE_ACTION:
	case CE_OBJECTS_SUPER_REMOTE_ACTION:
		first = 3;
		break;
	case CE_OBJECTS_REMOTE_TOTAL_BIPED:
	case CE_OBJECTS_REMOTE_TOTAL_VEHICLE:
		first = 4;
		break;
	default:
		return -1;
	}
	if (!word_of(delta, 0, &player) || player >= CE_OBJECTS_PLAYERS)
		return -1;
	if (word_of(delta, first + 1, &value))
		action->control_flags = control_flags_from(value);
	if (direction_of(delta, first + 2, facing))
	{
		float yaw = (float)atan2(facing[1], facing[0]);

		if (yaw < 0.0f)
			yaw += (float)(2.0 * PI);
		if (yaw >= (float)(2.0 * PI))
			yaw = 0.0f;
		action->yaw = yaw;
		action->pitch = (float)asin(facing[2] < -1.0f ? -1.0f : facing[2] > 1.0f ? 1.0f : facing[2]);
	}
	if (word_of(delta, first + 3, &value))
		throttle_from(value, &action->forward, &action->left);
	if (word_of(delta, first + 4, &value))
		action->primary_trigger = value ? 1 : 0;
	/* (a weapon past 3 or a grenade past 1, the wire's "none" among them:
	none, so a bad one doesn't stay) */
	if (word_of(delta, first + 5, &value))
		action->weapon = value <= 3 ? (int)value : -1;
	if (word_of(delta, first + 6, &value))
		action->grenade = value <= 1 ? (int)value : -1;
	return (int)player;
}

/* ---------- players */

int ce_player_create_read(const struct ce_delta *delta, struct ce_player_create *out)
{
	unsigned int slot, number, team, handle;

	memset(out, 0, sizeof(*out));
	if (delta->type != CE_OBJECTS_PLAYER_CREATE || !word_of(delta, 0, &slot) || !word_of(delta, 2, &number) ||
		slot >= CE_OBJECTS_SLOTS || number >= CE_OBJECTS_PLAYERS)
	{
		return 0;
	}
	out->slot = (int)slot;
	out->number = (int)number;
	out->team = word_of(delta, 3, &team) && team < CE_OBJECTS_TEAMS ? (int)team : -1;
	/* (a handle has its salt in the upper half: one without names no one) */
	if (word_of(delta, 1, &handle) && (handle >> 16) != 0 && handle != 0xffffffffu)
		out->handle = handle;
	return 1;
}

int ce_player_spawn_read(const struct ce_delta *delta, struct ce_player_spawn_read *out)
{
	unsigned int number, value;
	int index;

	memset(out, 0, sizeof(*out));
	out->seat = -1;
	out->weapon = -1;
	if (delta->type != CE_OBJECTS_PLAYER_SPAWN || !word_of(delta, 0, &number) || number >= CE_OBJECTS_PLAYERS ||
		!(out->biped = number_of(delta, 1)))
	{
		return 0;
	}
	out->number = (int)number;
	/* (a seat only with its vehicle) */
	out->vehicle = number_of(delta, 3);
	if (out->vehicle && word_of(delta, 4, &value) && value < CE_OBJECTS_SEATS)
		out->seat = (int)value;
	else
		out->vehicle = 0;
	for (index = 0; index < CE_OBJECTS_WEAPONS; index++)
		out->weapons[index] = number_of(delta, 5 + index);
	if (word_of(delta, 9, &value) && value < CE_OBJECTS_WEAPONS)
		out->weapon = (int)value;
	return 1;
}

int ce_remote_place_vehicle(const struct ce_delta *delta)
{
	if (delta->type == CE_OBJECTS_REMOTE_VEHICLE)
		return number_of(delta, 3);
	if (delta->type == CE_OBJECTS_REMOTE_TOTAL_VEHICLE)
		return number_of(delta, 11);
	return 0;
}

int ce_remote_place_read(const struct ce_delta *delta, const float last[3], struct ce_remote_place *out)
{
	unsigned int number;
	int position_field;

	memset(out, 0, sizeof(*out));
	switch (delta->type)
	{
	case CE_OBJECTS_REMOTE_POSITION:
		position_field = 3;
		break;
	case CE_OBJECTS_REMOTE_VEHICLE:
		position_field = 4;
		break;
	case CE_OBJECTS_REMOTE_TOTAL_BIPED:
		position_field = 11;
		break;
	case CE_OBJECTS_REMOTE_TOTAL_VEHICLE:
		position_field = 12;
		break;
	default:
		return 0;
	}
	if (!word_of(delta, 0, &number) || number >= CE_OBJECTS_PLAYERS)
		return 0;
	out->number = (int)number;
	if (delta->type == CE_OBJECTS_REMOTE_VEHICLE || delta->type == CE_OBJECTS_REMOTE_TOTAL_VEHICLE)
	{
		if (!(out->vehicle = ce_remote_place_vehicle(delta)))
			return 0;
		out->have_velocity = velocity_of(delta, position_field + 1, out->velocity);
		out->have_angular_velocity = velocity_of(delta, position_field + 2, out->angular_velocity);
		out->have_forward = direction_of(delta, position_field + 3, out->forward);
		out->have_up = direction_of(delta, position_field + 4, out->up);
	}
	memcpy(out->position, last, sizeof(out->position));
	return position_of(delta, position_field, out->position);
}
