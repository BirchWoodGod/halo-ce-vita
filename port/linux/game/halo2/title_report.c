/*
TITLE_REPORT.C

See title_report.h. Plain C, no game in it.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "title_report.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* Halo 2's medals as the report names them: its postgame report's counters
(h2_medals_protocol.h's order), spelled as report keys (a letter first) */
static char const *const h2_keys[H2_MEDAL_COUNT] =
{
	"multiple_kill_2", "multiple_kill_3", "multiple_kill_4", "multiple_kill_5", "multiple_kill_6", "multiple_kill_7",
	"sniper_kill", "collision_kill", "bash_kill", "stealth_kill", "killed_vehicle", "boarded_vehicle", "plasma_stick",
	"kills_in_a_row_5", "kills_in_a_row_10", "kills_in_a_row_15", "kills_in_a_row_20", "kills_in_a_row_25",
	"flag_grab", "flag_carrier_kill", "flag_return", "bomb_plant", "bomb_carrier_kill", "bomb_defused",
};

char const *title_report_h2_key(int medal)
{
	return medal >= 0 && medal < H2_MEDAL_COUNT ? h2_keys[medal] : "";
}

int title_report_h3_key(char const *name, char *key)
{
	size_t used = 0;

	key[0] = 0;
	if (!name)
		return 0;
	if (!strncmp(name, "medal_", 6))
		name += 6;
	for (; *name; name++)
	{
		char c = *name;

		if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
			continue;
		if (!used && !(c >= 'a' && c <= 'z'))
			continue;
		if (used + 1 >= TITLE_REPORT_KEY_SIZE)
			break;
		key[used++] = c;
	}
	key[used] = 0;
	return used > 0;
}

/* (text, size, used) with more written on; used past size - 1 when it does
not fit */
static long append(char *text, long size, long used, char const *format, ...)
{
	va_list arguments;
	int wrote;

	if (used < 0 || used >= size)
		return size;
	va_start(arguments, format);
	wrote = vsnprintf(text + used, (size_t)(size - used), format, arguments);
	va_end(arguments);
	return wrote < 0 || used + wrote >= size ? size : used + wrote;
}

/* the member's end: its length, or 0 and "" when it did not fit */
static long finish(char *text, long size, long used)
{
	if (used >= size - 1)
	{
		if (size > 0)
			text[0] = 0;
		return 0;
	}
	return used;
}

long title_report_h2_member(struct h2_medal_record const *record, long seconds_alive, char *text, long size)
{
	long used = 0;
	int medal, any = 0;

	if (size <= 0)
		return 0;
	text[0] = 0;
	used = append(text, size, used, "\"carnage\": {\"set\": \"halo2\", \"medals\": {");
	for (medal = 0; medal < H2_MEDAL_COUNT; medal++)
	{
		if (!record->counts[medal])
			continue;
		used = append(text, size, used, "%s\"%s\": %u", any ? ", " : "", h2_keys[medal], (unsigned)record->counts[medal]);
		any = 1;
	}
	/* (our extra medals, after Halo 2's: h2_medals_protocol.h) */
	for (medal = 0; medal < H2_EXTRA_MEDAL_COUNT; medal++)
	{
		if (!record->extras[medal])
			continue;
		used = append(text, size, used, "%s\"%s\": %u", any ? ", " : "", h2_extra_medal_key(medal),
			(unsigned)record->extras[medal]);
		any = 1;
	}
	used = append(text, size, used, "}, \"best_spree\": %u, \"head_shots\": %u, \"alive\": %ld}",
		(unsigned)record->best_spree, (unsigned)record->head_shots, seconds_alive < 0 ? 0L : seconds_alive);
	return finish(text, size, used);
}

long title_report_h3_member(char const *const *names, long const *counts, long count, char *text, long size)
{
	long used = 0, index, named = 0;

	if (size <= 0)
		return 0;
	text[0] = 0;
	used = append(text, size, used, "\"carnage\": {\"set\": \"halo3\", \"medals\": {");
	for (index = 0; index < count && named < TITLE_REPORT_MEDALS; index++)
	{
		char key[TITLE_REPORT_KEY_SIZE];
		long earlier;
		int repeated = 0;

		if (counts[index] <= 0 || !title_report_h3_key(names[index], key))
			continue;
		/* (a map naming one medal twice: its first) */
		for (earlier = 0; earlier < index && !repeated; earlier++)
		{
			char other[TITLE_REPORT_KEY_SIZE];

			repeated = counts[earlier] > 0 && title_report_h3_key(names[earlier], other) && !strcmp(key, other);
		}
		if (repeated)
			continue;
		used = append(text, size, used, "%s\"%s\": %ld", named ? ", " : "", key, counts[index] > 999 ? 999L : counts[index]);
		named++;
	}
	used = append(text, size, used, "}}");
	return finish(text, size, used);
}
