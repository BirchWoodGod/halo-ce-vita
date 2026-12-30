/*
CE_READER_DUMP.C

Our client's reader of a Custom Edition server's payloads
(port/linux/src/ce_reader.c, ce_deltas.c), printing what it read in the
lines tools/ce_delta_oracle.py reads the same payloads into: one payload
a line on its input ("<compact> <hex>"), its lines out, then "=".

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_reader.h"
#include "../src/ce_wire.h"

#include <stdio.h>
#include <string.h>

static void message(void *context, const unsigned char *data, int length)
{
	int index;

	(void)context;
	printf("m ");
	for (index = 0; index < length; index++)
		printf("%02x", data[index]);
	printf("\n");
}

static void settings(void *context, const struct ce_game_settings *game)
{
	(void)context;
	(void)game;
	printf("s\n");
}

static void keep_alive(void *context, int count, const int slots[CE_KEEP_ALIVE_ENTRIES],
	const unsigned int values[CE_KEEP_ALIVE_ENTRIES])
{
	int index;

	(void)context;
	printf("k %d", count);
	for (index = 0; index < count; index++)
		printf(" %d:%u", slots[index], values[index]);
	printf("\n");
}

static void postgame(void *context, unsigned int mode)
{
	(void)context;
	printf("p %u\n", mode);
}

static void delta(void *context, const struct ce_delta *read)
{
	int index, number;

	(void)context;
	printf("d %d %d %d/%d\n", read->type, read->partial, read->entry, read->entries);
	for (index = 0; index < read->fields; index++)
	{
		const struct ce_delta_field *field = &read->field[index];

		printf("f %d", field->form);
		if (field->form != CE_FORM_NOT_SENT)
		{
			printf(" ");
			for (number = 0; number < field->count; number++)
				printf("%s%u", number ? "," : "", read->word[field->first + number]);
		}
		if (field->form == CE_FORM_SOME)
		{
			printf(" ");
			for (number = 0; number < field->count; number++)
				printf("%d", read->word_sent[field->first + number]);
		}
		printf("\n");
	}
}

static void unknown(void *context, int type, int some_fields)
{
	(void)context;
	printf("u %d %d\n", type, some_fields);
}

static int hex_value(int character)
{
	if (character >= '0' && character <= '9')
		return character - '0';
	if (character >= 'a' && character <= 'f')
		return character - 'a' + 10;
	return -1;
}

int main(void)
{
	static char line[2 * CE_PACKET_SIZE + 64];
	unsigned char payload[CE_PACKET_SIZE];
	struct ce_reader_visitor visitor;

	memset(&visitor, 0, sizeof(visitor));
	visitor.message = message;
	visitor.game_settings = settings;
	visitor.server_keep_alive = keep_alive;
	visitor.postgame_mode = postgame;
	visitor.delta = delta;
	visitor.unknown_delta = unknown;
	while (fgets(line, sizeof(line), stdin))
	{
		int length = 0, result;
		const char *hex = line + 2;

		if (line[0] != '0' && line[0] != '1')
			continue;
		visitor.compact = line[0] == '1';
		while (length < CE_PACKET_SIZE && hex_value(hex[0]) >= 0 && hex_value(hex[1]) >= 0)
		{
			payload[length++] = (unsigned char)(hex_value(hex[0]) << 4 | hex_value(hex[1]));
			hex += 2;
		}
		result = ce_read_server_payload(payload, length, &visitor, NULL);
		if (result < 0)
			printf("error\n");
		else
			printf("end %d\n", result);
		printf("=\n");
	}
	return 0;
}
