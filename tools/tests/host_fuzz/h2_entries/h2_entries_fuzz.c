/*
H2_ENTRIES_FUZZ.C

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later

libFuzzer's entry for Halo 2's emblem and medal entries as another machine
sends them (tools/test_host_fuzz.py builds it). The input's first byte
picks the kind (even: emblems, odd: medals), the second the machine it came
from; the rest is cut into whole entries, each copied into an allocation of
its own size (so that a read past it is caught), decoded and taken into the
kind's table as network_distributed.c's handlers do. What a table keeps is
checked to be what its decoder lets through.
*/

#include "../../../../port/linux/game/halo2/h2_emblem_protocol.h"
#include "../../../../port/linux/game/halo2/h2_medals_protocol.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static void emblems(uint8_t const *data, size_t size, int from)
{
	static struct emblem_net_table table;
	static struct emblem_net_rate rates[EMBLEM_NET_MACHINES];
	size_t at;
	uint32_t now = 0;

	emblem_net_table_reset(&table);
	memset(rates, 0, sizeof(rates));
	for (at = 0; at + sizeof(struct emblem_net_message) <= size; at += sizeof(struct emblem_net_message))
	{
		struct emblem_net_message *message = malloc(sizeof(*message));
		struct h2_emblem emblem;
		int machine, controller, present;

		if (!message)
			return;
		memcpy(message, data + at, sizeof(*message));
		if (emblem_net_decode(message, &machine, &controller, &present, &emblem))
		{
			struct h2_emblem const *kept;

			if (machine < 0 || machine >= EMBLEM_NET_MACHINES || controller < 0 || controller >= EMBLEM_NET_PLAYERS ||
				(present && !h2_emblem_valid(&emblem)))
			{
				__builtin_trap();
			}
			/* (a joiner's own, at its rate, as the host takes it; else the host's word) */
			if (from < EMBLEM_NET_MACHINES && emblem_net_rate_take(&rates[from], now))
				emblem_net_table_set(&table, from, controller, &emblem);
			else if (present)
				emblem_net_table_set(&table, machine, controller, &emblem);
			else
				emblem_net_table_clear(&table, machine, controller);
			kept = emblem_net_table_get(&table, machine, controller);
			if (kept && !h2_emblem_valid(kept))
				__builtin_trap();
		}
		free(message);
		now += 7;
	}
	/* (out of range: nothing) */
	if (emblem_net_table_get(&table, -1, 0) || emblem_net_table_get(&table, EMBLEM_NET_MACHINES, 0) ||
		emblem_net_table_get(&table, 0, EMBLEM_NET_PLAYERS))
	{
		__builtin_trap();
	}
}

static void medals(uint8_t const *data, size_t size)
{
	static struct h2_medals_table table;
	size_t at;
	uint32_t now = 0;
	int player;

	h2_medals_table_reset(&table);
	for (at = 0; at + sizeof(struct h2_medals_net_entry) <= size; at += sizeof(struct h2_medals_net_entry))
	{
		struct h2_medals_net_entry *entry = malloc(sizeof(*entry));

		if (!entry)
			return;
		memcpy(entry, data + at, sizeof(*entry));
		h2_medals_table_take(&table, entry, now);
		free(entry);
		now += 50;
	}
	for (player = -1; player <= H2_MEDALS_PLAYERS; player++)
	{
		if ((player < 0 || player >= H2_MEDALS_PLAYERS) && h2_medals_table_get(&table, player))
			__builtin_trap();
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 2)
		return 0;
	if (data[0] & 1)
		medals(data + 2, size - 2);
	else
		emblems(data + 2, size - 2, data[1]);
	return 0;
}
