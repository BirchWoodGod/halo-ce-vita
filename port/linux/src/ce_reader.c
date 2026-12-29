/*
CE_READER.C

Our client's reader of a Custom Edition 1.0.10 server's payloads
(ce_reader.h). The game settings, keep-alive and game's end are read in
the layouts our dedicated server writes (port/common/server/host/ce_messages.c,
which describes the bit stream); every other delta by ce_deltas.c.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "ce_reader.h"
#include "ce_wire.h"

#include <string.h>

/* the universal variant's field widths, in the wire's order (as
ce_messages.c writes them) */
static const unsigned char universal_widths[CE_UNIVERSAL_FIELDS] =
{
	1, 8, 8, 8, 9, 32, 1, 8, 8, 8, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 8, 32, 1, 32,
};

static int width_for(int most)
{
	int width = 0;

	while (most >> width)
		width++;
	return width;
}

static int get(struct ce_bits *bits, int count, unsigned int *value)
{
	return ce_bits_read(bits, count, value);
}

static int get_int(struct ce_bits *bits, int count, int *value)
{
	unsigned int read;

	if (!ce_bits_read(bits, count, &read))
		return 0;
	*value = (int)read;
	return 1;
}

/* a string of at most most characters, each character_bits wide, as
printable ASCII (anything else as '?') into out (most + 1 bytes) */
static int get_text(struct ce_bits *bits, int most, int character_bits, char *out)
{
	unsigned int length, character;
	unsigned int index;

	out[0] = 0;
	if (!get(bits, width_for(most), &length) || (int)length > most)
		return 0;
	for (index = 0; index < length; index++)
	{
		if (!get(bits, character_bits, &character))
			return 0;
		out[index] = character >= 0x20 && character < 0x7f ? (char)character : '?';
	}
	out[length] = 0;
	return 1;
}

static int read_game_settings(struct ce_bits *bits, struct ce_game_settings *settings)
{
	unsigned int value;
	int index;

	memset(settings, 0, sizeof(*settings));
	if (!get_text(bits, 64, 16, settings->name) || !get_int(bits, 32, &settings->map_version) ||
		!get_text(bits, 128, 8, settings->map) || !get_text(bits, 24, 16, settings->variant_name) ||
		!get_int(bits, 32, &settings->engine))
	{
		return 0;
	}
	for (index = 0; index < CE_UNIVERSAL_FIELDS; index++)
	{
		if (!get(bits, universal_widths[index], &settings->universal[index]))
			return 0;
	}
	for (index = 0; index < CE_ENGINE_VARIANT_SIZE; index++)
	{
		if (!get(bits, 8, &value))
			return 0;
		settings->engine_variant[index] = (unsigned char)value;
	}
	if (!get_int(bits, 1, &settings->variant_flags) || !get_int(bits, 8, &settings->minimum_players) ||
		!get_int(bits, 8, &settings->maximum_players) || !get_int(bits, 16, &settings->difficulty) ||
		!get_int(bits, 16, &settings->player_count))
	{
		return 0;
	}
	for (index = 0; index < CE_GAME_PLAYERS; index++)
	{
		struct ce_network_player *player = &settings->players[index];

		if (!get_text(bits, 12, 16, player->name) || !get_int(bits, 16, &player->color) ||
			!get_int(bits, 16, &player->icon) || !get_int(bits, 8, &player->machine) ||
			!get_int(bits, 8, &player->controller) || !get_int(bits, 8, &player->team) ||
			!get_int(bits, 8, &player->list_index))
		{
			return 0;
		}
	}
	return get(bits, 32, &settings->random_seed) && get_int(bits, 32, &settings->games_played) &&
		get_int(bits, 32, &settings->local_data);
}

static int read_keep_alive(struct ce_bits *bits, int *count, int slots[CE_KEEP_ALIVE_ENTRIES],
	unsigned int values[CE_KEEP_ALIVE_ENTRIES])
{
	unsigned int less_one;
	int index;

	if (!get(bits, 4, &less_one))
		return 0;
	*count = (int)less_one + 1;
	for (index = 0; index < *count; index++)
	{
		if (!get_int(bits, 8, &slots[index]) || !get(bits, 32, &values[index]))
			return 0;
	}
	return 1;
}

int ce_read_server_payload(const unsigned char *payload, int length, const struct ce_reader_visitor *visitor,
	void *context)
{
	struct ce_bits bits;
	unsigned int total, kind, some_fields, type, header;
	int count = 0;

	if (!payload || length <= 0 || length > CE_PACKET_SIZE)
		return -1;
	ce_bits_begin(&bits, (unsigned char *)payload, length);
	if (!get(&bits, 11, &total) || (int)total != length)
		return -1;
	/* (fewer than 8 bits left: the last byte's padding) */
	while (ce_bits_left(&bits) >= 8)
	{
		if (!get(&bits, 1, &kind))
			break;
		if (!kind)
		{
			unsigned char message[CE_PACKET_SIZE];
			int size, index;

			if (!get(&bits, 16, &header))
				return -1;
			size = (int)(header >> 4) - 2;
			if (size < 2 || size * 8 > ce_bits_left(&bits))
				return -1;
			for (index = 0; index < size; index++)
			{
				unsigned int byte;

				get(&bits, 8, &byte);
				message[index] = (unsigned char)byte;
			}
			if (visitor && visitor->message)
				visitor->message(context, message, size);
			count++;
			continue;
		}
		if (!get(&bits, 1, &some_fields) || !get(&bits, 6, &type))
			return -1;
		if (type == CE_DELTA_GAME_SETTINGS && !some_fields)
		{
			struct ce_game_settings settings;

			if (!read_game_settings(&bits, &settings))
				return -1;
			if (visitor && visitor->game_settings)
				visitor->game_settings(context, &settings);
		}
		else if (type == CE_DELTA_SERVER_KEEP_ALIVE && !some_fields)
		{
			int slots[CE_KEEP_ALIVE_ENTRIES], entries;
			unsigned int values[CE_KEEP_ALIVE_ENTRIES];

			if (!read_keep_alive(&bits, &entries, slots, values))
				return -1;
			if (visitor && visitor->server_keep_alive)
				visitor->server_keep_alive(context, entries, slots, values);
		}
		else if (type == CE_DELTA_POSTGAME_MODE && !some_fields)
		{
			unsigned int mode;

			if (!get(&bits, 32, &mode))
				return -1;
			if (visitor && visitor->postgame_mode)
				visitor->postgame_mode(context, mode);
		}
		else if (ce_delta_readable((int)type))
		{
			struct ce_delta delta;
			unsigned int less_one = 0;
			int entry;

			/* (a delta sent as entries: their count, less one, first) */
			if (type == CE_DELTA_SUPER_REMOTE_PLAYERS_ACTIONS || type == CE_DELTA_SERVER_KEEP_ALIVE)
			{
				if (!get(&bits, 4, &less_one))
					return -1;
			}
			for (entry = 0; entry <= (int)less_one; entry++)
			{
				if (!ce_delta_read(&bits, (int)type, (int)some_fields, visitor ? visitor->compact : 0, &delta))
					return -1;
				delta.entry = entry;
				delta.entries = (int)less_one + 1;
				if (visitor && visitor->delta)
					visitor->delta(context, &delta);
			}
		}
		else
		{
			if (visitor && visitor->unknown_delta)
				visitor->unknown_delta(context, (int)type, (int)some_fields);
			break;
		}
		count++;
	}
	return count;
}
