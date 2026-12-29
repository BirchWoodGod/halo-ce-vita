/*
H2_FIRE_EVENT_RULES.H

Halo 2's host-decided shots, first part (chupathingyce #4116): the fire
event a client sends instead of a hit report, and the host's checks on it,
as rules alone, so tools/tests/h2_fire_event_rules_test.c tests them. On the
Xbox, Halo 2's clients reported no hits: the host played every shot itself
(the reason #4042's wall check had nothing to check there). Here a client
says "I fired, from here, this way, at this tick"; the host rewinds only
the targets to that tick (target_rewind_rules.h, #4226), never the level,
and decides the hit, so a shot through a wall can't happen by design.

The record (little-endian, H2_FIRE_EVENT_SIZE bytes):

	0  version (1)
	1  the shooter's player, its absolute index
	2  trigger (0 primary, 1 secondary), flags (bit 0: dual wielded left)
	3  the fraction of a tick the shooter's view stood at (0 to 255)
	4  the tick the shooter saw (32 bits)
	8  the weapon's tag index (32 bits)
	12 origin: three 32-bit floats
	24 direction: three 16-bit signed, a unit vector times 32767
	30 the projectile spread seed (16 bits)

The host's checks (h2_fire_event_check): a version it knows, the shooter
one of the sending machine's players, alive, with that weapon; the origin
within H2_FIRE_EVENT_REACH of where the host has the shooter's eye; a
direction of about unit length; the tick no newer than the host's (a tick
older than the rewind cap is decided at the cap, not refused); and no
faster than the weapon fires.

Not wired: the record needs a distributed message kind of the Halo 2 range,
which is not assigned yet.

SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H2_FIRE_EVENT_RULES_H
#define H2_FIRE_EVENT_RULES_H

#include <string.h>

enum
{
	H2_FIRE_EVENT_VERSION = 1,
	H2_FIRE_EVENT_SIZE = 32,
};

/* world units: how far a fire event's origin may be from the shooter's eye
as the host has it (a running player's lead at 200 ms, and a little) */
#define H2_FIRE_EVENT_REACH 1.5f
/* how far from 1 a direction's length may be */
#define H2_FIRE_EVENT_UNIT_SLACK 0.02f

/* the host's verdicts */
enum
{
	H2_FIRE_EVENT_ACCEPTED = 0,
	H2_FIRE_EVENT_BAD_VERSION,
	H2_FIRE_EVENT_NOT_YOURS,
	H2_FIRE_EVENT_DEAD,
	H2_FIRE_EVENT_WRONG_WEAPON,
	H2_FIRE_EVENT_FAR_ORIGIN,
	H2_FIRE_EVENT_BAD_DIRECTION,
	H2_FIRE_EVENT_FROM_THE_FUTURE,
	H2_FIRE_EVENT_TOO_FAST,
};

struct h2_fire_event
{
	unsigned char version;
	unsigned char shooter;
	unsigned char trigger;
	unsigned char flags;
	unsigned char fraction;
	unsigned int tick;
	unsigned int weapon;
	float origin[3];
	short direction[3];
	unsigned short seed;
};

static void h2_fire_event_put32(unsigned char *at, unsigned int value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
	at[2] = (unsigned char)(value >> 16);
	at[3] = (unsigned char)(value >> 24);
}

static unsigned int h2_fire_event_get32(unsigned char const *at)
{
	return (unsigned int)at[0] | (unsigned int)at[1] << 8 | (unsigned int)at[2] << 16 | (unsigned int)at[3] << 24;
}

static void h2_fire_event_encode(struct h2_fire_event const *event, unsigned char bytes[H2_FIRE_EVENT_SIZE])
{
	int index;

	bytes[0] = event->version;
	bytes[1] = event->shooter;
	bytes[2] = (unsigned char)((event->trigger & 0x0F) | (event->flags & 0x0F) << 4);
	bytes[3] = event->fraction;
	h2_fire_event_put32(bytes + 4, event->tick);
	h2_fire_event_put32(bytes + 8, event->weapon);
	for (index = 0; index < 3; index++)
	{
		unsigned int word;

		memcpy(&word, &event->origin[index], sizeof(word));
		h2_fire_event_put32(bytes + 12 + 4 * index, word);
	}
	for (index = 0; index < 3; index++)
	{
		unsigned short word = (unsigned short)event->direction[index];

		bytes[24 + 2 * index] = (unsigned char)word;
		bytes[25 + 2 * index] = (unsigned char)(word >> 8);
	}
	bytes[30] = (unsigned char)event->seed;
	bytes[31] = (unsigned char)(event->seed >> 8);
}

/* 0 for a record too short */
static int h2_fire_event_decode(unsigned char const *bytes, int size, struct h2_fire_event *event)
{
	int index;

	if (!bytes || size < H2_FIRE_EVENT_SIZE)
		return 0;
	event->version = bytes[0];
	event->shooter = bytes[1];
	event->trigger = (unsigned char)(bytes[2] & 0x0F);
	event->flags = (unsigned char)(bytes[2] >> 4);
	event->fraction = bytes[3];
	event->tick = h2_fire_event_get32(bytes + 4);
	event->weapon = h2_fire_event_get32(bytes + 8);
	for (index = 0; index < 3; index++)
	{
		unsigned int word = h2_fire_event_get32(bytes + 12 + 4 * index);

		memcpy(&event->origin[index], &word, sizeof(word));
	}
	for (index = 0; index < 3; index++)
		event->direction[index] = (short)(unsigned short)(bytes[24 + 2 * index] | bytes[25 + 2 * index] << 8);
	event->seed = (unsigned short)(bytes[30] | bytes[31] << 8);
	return 1;
}

/* what the host knows of the shooter */
struct h2_fire_event_shooter
{
	/* the shooter is one of the sending machine's players */
	int theirs;
	int alive;
	/* the weapon the host has in that hand */
	unsigned int weapon;
	float eye[3];
	/* the tick of its last accepted shot with this trigger (0: none), and
	the fewest ticks between two by the weapon's rate of fire */
	unsigned int last_tick;
	unsigned int fewest_ticks;
};

static int h2_fire_event_check(struct h2_fire_event const *event, struct h2_fire_event_shooter const *shooter,
	unsigned int host_tick)
{
	float i, j, k, length;

	if (event->version != H2_FIRE_EVENT_VERSION)
		return H2_FIRE_EVENT_BAD_VERSION;
	if (!shooter->theirs)
		return H2_FIRE_EVENT_NOT_YOURS;
	if (!shooter->alive)
		return H2_FIRE_EVENT_DEAD;
	if (event->weapon != shooter->weapon)
		return H2_FIRE_EVENT_WRONG_WEAPON;
	i = event->origin[0] - shooter->eye[0];
	j = event->origin[1] - shooter->eye[1];
	k = event->origin[2] - shooter->eye[2];
	if (!(i * i + j * j + k * k <= H2_FIRE_EVENT_REACH * H2_FIRE_EVENT_REACH))
		return H2_FIRE_EVENT_FAR_ORIGIN;
	i = (float)event->direction[0] / 32767.0f;
	j = (float)event->direction[1] / 32767.0f;
	k = (float)event->direction[2] / 32767.0f;
	length = i * i + j * j + k * k;
	if (length < (1.0f - H2_FIRE_EVENT_UNIT_SLACK) * (1.0f - H2_FIRE_EVENT_UNIT_SLACK) ||
		length > (1.0f + H2_FIRE_EVENT_UNIT_SLACK) * (1.0f + H2_FIRE_EVENT_UNIT_SLACK))
	{
		return H2_FIRE_EVENT_BAD_DIRECTION;
	}
	if ((int)(event->tick - host_tick) > 0)
		return H2_FIRE_EVENT_FROM_THE_FUTURE;
	if (shooter->last_tick && (int)(event->tick - shooter->last_tick) < (int)shooter->fewest_ticks)
		return H2_FIRE_EVENT_TOO_FAST;
	return H2_FIRE_EVENT_ACCEPTED;
}

#endif
