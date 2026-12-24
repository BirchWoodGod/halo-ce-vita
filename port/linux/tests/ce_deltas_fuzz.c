/*
CE_DELTAS_FUZZ.C

libFuzzer's entry for the deltas of a Custom Edition server's object
stream (port/linux/src/ce_deltas.c), one group of delta types a target
(CE_DELTA_GROUP: 1 objects, 2 players, 3 the game's state, 4 texts): the
input's first byte picks a type of the group, its second whether the
delta is partial and the compact motion, the rest are the delta's bits.

Each delta read must stay within its own numbers, and written back
(ce_delta_write) must give the very bits it was read from. Built by
tools/test_host_fuzz.py (targets ce_deltas_objects, ce_deltas_players,
ce_deltas_game, ce_deltas_texts).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_deltas.h"

#include <stdint.h>
#include <string.h>

#ifndef CE_DELTA_GROUP
#define CE_DELTA_GROUP 1
#endif

#if CE_DELTA_GROUP == 1
/* objects: deletion, updates, new objects, reloads, items, projectiles */
static const unsigned char group[] = { 0, 1, 2, 3, 4, 5, 9, 27, 28, 29, 30, 31, 32, 43, 44, 45, 46, 47, 48, 49, 50,
	51 };
#elif CE_DELTA_GROUP == 2
/* players: joins, spawns, actions, damage and deaths, client updates, positions */
static const unsigned char group[] = { 6, 7, 8, 10, 11, 12, 13, 14, 21, 26, 35, 36, 37, 38, 39, 40, 41, 42 };
#elif CE_DELTA_GROUP == 3
/* the game's state: game types' scores, the engine's mode, HUD messages and
sounds, parameters, pongs and pings */
static const unsigned char group[] = { 16, 17, 18, 19, 20, 22, 23, 24, 25, 34, 52, 53 };
#else
/* texts: chat, the message of the day, remote console */
static const unsigned char group[] = { 15, 54, 55, 56 };
#endif

static unsigned long long seen;

static void check(const struct ce_delta *delta)
{
	int index;

	if (delta->fields > CE_DELTA_FIELDS || delta->words > CE_DELTA_WORDS)
		__builtin_trap();
	for (index = 0; index < delta->fields; index++)
	{
		const struct ce_delta_field *field = &delta->field[index];

		if (field->first + field->count > delta->words)
			__builtin_trap();
		if (field->count)
			seen += delta->word[field->first];
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	unsigned char input[CE_PACKET_SIZE], output[CE_PACKET_SIZE];
	struct ce_bits in, out;
	struct ce_delta delta;
	int type, partial, compact, length, entries = 1, entry, bit;

	if (size < 3)
		return 0;
	type = group[data[0] % sizeof(group)];
	partial = data[1] & 1;
	compact = data[1] >> 1 & 1;
	length = size - 2 > CE_PACKET_SIZE ? CE_PACKET_SIZE : (int)size - 2;
	memcpy(input, data + 2, (size_t)length);
	ce_bits_begin(&in, input, length);
	memset(output, 0, sizeof(output));
	ce_bits_begin(&out, output, sizeof(output));
	/* (other players' actions and the keep-alive: entries) */
	if (type == CE_DELTA_SUPER_REMOTE_PLAYERS_ACTIONS || type == 53)
	{
		unsigned int less_one;

		if (!ce_bits_read(&in, 4, &less_one))
			return 0;
		entries = (int)less_one + 1;
		ce_bits_write(&out, 4, less_one);
	}
	for (entry = 0; entry < entries; entry++)
	{
		if (!ce_delta_read(&in, type, partial, compact, &delta))
			return 0;
		check(&delta);
		/* (written back: the same bits) */
		if (!ce_delta_write(&out, &delta, compact) || out.position != in.position)
			__builtin_trap();
	}
	for (bit = 0; bit < in.position; bit++)
	{
		if (((input[bit >> 3] ^ output[bit >> 3]) >> (bit & 7)) & 1)
			__builtin_trap();
	}
	return 0;
}
