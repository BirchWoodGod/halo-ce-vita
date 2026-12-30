/*
CE_INPUT.C

Our player's client updates to a Custom Edition 1.0.10 server
(ce_input.h), written with ce_deltas.c's writer.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ce_input.h"
#include "ce_deltas.h"

#include <math.h>
#include <string.h>

enum
{
	CLIENT_UPDATE = 13,
	/* an rcon request (delta 55): its password's and command's characters,
	at most */
	RCON_REQUEST = 55,
	RCON_PASSWORD_SIZE = 8,
	RCON_COMMAND_SIZE = 64,
	/* the update's fields: its number (header), then ticks, control flags,
	yaw, pitch, throttle, trigger, weapon, grenade, zoom */
	UPDATE_FIELDS = 10,
	/* none, as sent: the weapon's 3 bits all set, the grenade's 2, the
	zoom's 16 */
	NO_WEAPON = 7,
	NO_GRENADE = 3,
	NO_ZOOM = 0xffff,
	/* a payload's length field */
	LENGTH_BITS = 11,
};

#define PI 3.14159265358979323846

unsigned int ce_input_control_bits(unsigned int control_flags)
{
	unsigned int bits = 0;
	int flag, sent = 0;

	for (flag = 0; flag < 15; flag++)
	{
		if (!(CE_INPUT_SENT_FLAGS >> flag & 1))
			continue;
		bits |= (control_flags >> flag & 1) << sent;
		sent++;
	}
	return bits;
}

unsigned int ce_input_throttle(float forward, float left)
{
	/* (2 bits a direction, left/right in the low two: 1 for -1, 2 for +1) */
	unsigned int bits = 0;

	if (left > 0.5f)
		bits |= 2;
	else if (left < -0.5f)
		bits |= 1;
	if (forward > 0.5f)
		bits |= 2 << 2;
	else if (forward < -0.5f)
		bits |= 1 << 2;
	return bits;
}

unsigned int ce_input_facing(float angle)
{
	unsigned int bits;

	if (!isfinite(angle) || angle > (float)(2.0 * PI) || angle < (float)(-2.0 * PI))
		angle = 0.0f;
	memcpy(&bits, &angle, sizeof(bits));
	return bits;
}

void ce_input_reset(struct ce_input *input)
{
	memset(input, 0, sizeof(*input));
	input->taken = -1;
}

void ce_input_tick(struct ce_input *input, const struct ce_input_action *action)
{
	if (input->ticks < CE_INPUT_TICKS)
		input->ticks++;
	if (action)
	{
		input->action = *action;
		input->have_action = 1;
	}
}

int ce_input_untaken(const struct ce_input *input)
{
	return input->untaken;
}

void ce_input_taken(struct ce_input *input, int update_id)
{
	/* (the updates after that one, of those sent: the newest is next_id - 1) */
	int newest = (input->next_id + CE_INPUT_UPDATE_IDS - 1) % CE_INPUT_UPDATE_IDS;
	int still = (newest - (update_id & (CE_INPUT_UPDATE_IDS - 1)) + CE_INPUT_UPDATE_IDS) % CE_INPUT_UPDATE_IDS;

	/* (a number older than what was already taken, or one never sent:
	nothing changes) */
	if (still < input->untaken)
	{
		input->untaken = still;
		input->taken = update_id & (CE_INPUT_UPDATE_IDS - 1);
	}
}

static void now_update(const struct ce_input *input, struct ce_input_update *update)
{
	const struct ce_input_action *action = &input->action;
	float yaw = action->yaw, pitch = action->pitch;

	memset(update, 0, sizeof(*update));
	update->ticks = (unsigned int)input->ticks;
	if (!input->have_action)
	{
		update->weapon = NO_WEAPON;
		update->grenade = NO_GRENADE;
		update->zoom = NO_ZOOM;
		return;
	}
	update->control_bits = ce_input_control_bits(action->control_flags);
	/* (yaw within a turn, pitch from straight down to straight up) */
	if (isfinite(yaw))
	{
		yaw = fmodf(yaw, (float)(2.0 * PI));
		if (yaw < 0.0f)
			yaw += (float)(2.0 * PI);
	}
	if (isfinite(pitch))
		pitch = pitch > (float)(PI / 2.0) ? (float)(PI / 2.0) : pitch < (float)(-PI / 2.0) ? (float)(-PI / 2.0) : pitch;
	/* (a facing that is not a number: the last one sent again; a jump to
	0 would look like an aimbot's turn) */
	update->yaw = isfinite(yaw) ? ce_input_facing(yaw) : input->last.yaw;
	update->pitch = isfinite(pitch) ? ce_input_facing(pitch) : input->last.pitch;
	update->throttle = ce_input_throttle(action->forward, action->left);
	update->primary_trigger = action->primary_trigger ? 1 : 0;
	update->weapon = action->weapon >= 0 && action->weapon <= 3 ? (unsigned int)action->weapon : NO_WEAPON;
	update->grenade = action->grenade >= 0 && action->grenade <= 1 ? (unsigned int)action->grenade : NO_GRENADE;
	update->zoom = action->zoom >= 0 && action->zoom < NO_ZOOM ? (unsigned int)action->zoom : NO_ZOOM;
}

int ce_input_payload(struct ce_input *input, unsigned char *out, int size)
{
	static const unsigned char types[UPDATE_FIELDS] = { CE_FIELD_UPDATE_ID, CE_FIELD_UPDATE_TICK_COUNT,
		CE_FIELD_CONTROL_FLAGS, CE_FIELD_REAL, CE_FIELD_REAL, CE_FIELD_DIGITAL_THROTTLE, CE_FIELD_FIXED_WIDTH_1BIT,
		CE_FIELD_FIXED_WIDTH_WEAPON_INDEX, CE_FIELD_FIXED_WIDTH_GRENADE_INDEX, CE_FIELD_INTEGER_MEDIUM };
	struct ce_input_update update;
	unsigned int now[UPDATE_FIELDS], before[UPDATE_FIELDS];
	struct ce_delta delta;
	struct ce_bits bits;
	int index, length;

	if (!input || !out || size < 16 || input->ticks <= 0 || input->untaken >= CE_INPUT_UNTAKEN)
		return 0;
	now_update(input, &update);
	now[0] = before[0] = (unsigned int)input->next_id;
	now[1] = update.ticks;
	now[2] = update.control_bits;
	now[3] = update.yaw;
	now[4] = update.pitch;
	now[5] = update.throttle;
	now[6] = update.primary_trigger;
	now[7] = update.weapon;
	now[8] = update.grenade;
	now[9] = update.zoom;
	before[1] = input->last.ticks;
	before[2] = input->last.control_bits;
	before[3] = input->last.yaw;
	before[4] = input->last.pitch;
	before[5] = input->last.throttle;
	before[6] = input->last.primary_trigger;
	before[7] = input->last.weapon;
	before[8] = input->last.grenade;
	before[9] = input->last.zoom;
	/* (partial: the fields that changed) */
	memset(&delta, 0, sizeof(delta));
	delta.type = CLIENT_UPDATE;
	delta.partial = 1;
	delta.entries = 1;
	delta.fields = UPDATE_FIELDS;
	for (index = 0; index < UPDATE_FIELDS; index++)
	{
		struct ce_delta_field *field = &delta.field[index];

		field->type = types[index];
		field->first = (unsigned short)delta.words;
		if (index && now[index] == before[index])
		{
			field->form = CE_FORM_NOT_SENT;
			continue;
		}
		field->form = CE_FORM_WHOLE;
		field->count = 1;
		delta.word[delta.words++] = now[index];
	}
	memset(out, 0, (size_t)size);
	ce_bits_begin(&bits, out, size);
	ce_bits_write(&bits, LENGTH_BITS, 0);
	if (!ce_bits_write(&bits, 1, 1) || !ce_bits_write(&bits, 1, 1) || !ce_bits_write(&bits, 6, CLIENT_UPDATE) ||
		!ce_delta_write(&bits, &delta, 0))
	{
		return 0;
	}
	length = (bits.position + 7) / 8;
	ce_bits_begin(&bits, out, size);
	ce_bits_write(&bits, LENGTH_BITS, (unsigned int)length);
	/* (kept until ce_input_sent says it went) */
	input->pending = update;
	input->have_pending = 1;
	return length;
}

/* (rcon text: its length in the bits its longest needs, then 8-bit
characters) */
static int rcon_text(struct ce_bits *bits, const char *text, int length_bits, int most)
{
	int length = 0, index;

	while (text && text[length] && length < most)
		length++;
	if (!ce_bits_write(bits, length_bits, (unsigned int)length))
		return 0;
	for (index = 0; index < length; index++)
	{
		unsigned char character = (unsigned char)text[index];

		if (!ce_bits_write(bits, 8, character >= 0x20 && character < 0x7f ? character : '?'))
			return 0;
	}
	return 1;
}

int ce_input_rcon_payload(const char *password, const char *command, unsigned char *out, int size)
{
	struct ce_bits bits;
	int length;

	if (!out || size < 16)
		return 0;
	memset(out, 0, (size_t)size);
	ce_bits_begin(&bits, out, size);
	ce_bits_write(&bits, LENGTH_BITS, 0);
	/* (a whole delta: every field) */
	if (!ce_bits_write(&bits, 1, 1) || !ce_bits_write(&bits, 1, 0) || !ce_bits_write(&bits, 6, RCON_REQUEST) ||
		!rcon_text(&bits, password, 4, RCON_PASSWORD_SIZE) || !rcon_text(&bits, command, 7, RCON_COMMAND_SIZE))
	{
		return 0;
	}
	length = (bits.position + 7) / 8;
	ce_bits_begin(&bits, out, size);
	ce_bits_write(&bits, LENGTH_BITS, (unsigned int)length);
	return length;
}

void ce_input_sent(struct ce_input *input)
{
	if (!input || !input->have_pending)
		return;
	input->last = input->pending;
	input->have_pending = 0;
	input->next_id = (input->next_id + 1) % CE_INPUT_UPDATE_IDS;
	input->ticks = 0;
	input->untaken++;
}
