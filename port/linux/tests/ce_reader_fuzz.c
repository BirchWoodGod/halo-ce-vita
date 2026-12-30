/*
CE_READER_FUZZ.C

libFuzzer's entry for our client's reader of a Custom Edition server's
payloads (port/linux/src/ce_reader.c, ce_deltas.c): each input one
payload, its length field set to match half the time (so the messages and
deltas in it are read), the compact motion half the time. Built by
tools/test_host_fuzz.py (target ce_reader).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_reader.h"
#include "../src/ce_wire.h"

#include <stdint.h>
#include <string.h>

static unsigned long long seen;

static void message(void *context, const unsigned char *data, int length)
{
	(void)context;
	if (length < 2 || length > CE_PACKET_SIZE)
		__builtin_trap();
	seen += data[0] + data[length - 1];
}

static void settings(void *context, const struct ce_game_settings *game)
{
	int index;

	(void)context;
	/* (every string ends within its field) */
	if (strlen(game->name) > 64 || strlen(game->map) > 128 || strlen(game->variant_name) > 24)
		__builtin_trap();
	for (index = 0; index < CE_GAME_PLAYERS; index++)
	{
		if (strlen(game->players[index].name) > 12)
			__builtin_trap();
	}
}

static void delta(void *context, const struct ce_delta *read)
{
	int index;

	(void)context;
	if (read->type < 0 || read->type >= CE_DELTA_TYPES || read->fields > CE_DELTA_FIELDS ||
		read->words > CE_DELTA_WORDS || read->entry >= read->entries || read->entries > CE_DELTA_SUPER_ENTRIES)
	{
		__builtin_trap();
	}
	for (index = 0; index < read->fields; index++)
	{
		const struct ce_delta_field *field = &read->field[index];

		/* (every field's numbers within the delta's) */
		if (field->first + field->count > read->words)
			__builtin_trap();
		if (field->count)
			seen += read->word[field->first + field->count - 1];
	}
}

static void keep_alive(void *context, int count, const int slots[CE_KEEP_ALIVE_ENTRIES],
	const unsigned int values[CE_KEEP_ALIVE_ENTRIES])
{
	(void)context;
	if (count < 1 || count > CE_KEEP_ALIVE_ENTRIES)
		__builtin_trap();
	seen += (unsigned int)slots[count - 1] + values[count - 1];
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	unsigned char payload[CE_PACKET_SIZE];
	struct ce_reader_visitor visitor;
	int length = size > CE_PACKET_SIZE ? CE_PACKET_SIZE : (int)size;

	memset(&visitor, 0, sizeof(visitor));
	visitor.message = message;
	visitor.game_settings = settings;
	visitor.server_keep_alive = keep_alive;
	visitor.delta = delta;
	if (!length)
		return 0;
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
