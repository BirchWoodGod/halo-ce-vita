/*
TITLE_REPORT_TEST.C

A Halo 2 or Halo 3 report line's "carnage" member
(port/linux/game/halo2/title_report.c), written from records made here:
each case printed as "case NAME {...}" for tools/test_title_report.py to
read as JSON, and the cases that must not fit printed as "empty NAME" when
they wrote nothing.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../game/halo2/title_report.h"

#include <stdio.h>
#include <string.h>

static char text[4096];

static void show(char const *name, long length)
{
	if (length > 0 && (long)strlen(text) == length)
		printf("case %s {%s}\n", name, text);
	else if (length == 0 && !text[0])
		printf("empty %s\n", name);
	else
		printf("FAIL %s (%ld, \"%s\")\n", name, length, text);
}

int main(void)
{
	struct h2_medal_record record;
	char key[TITLE_REPORT_KEY_SIZE];
	int medal;

	/* a Halo 2 line of no medals */
	memset(&record, 0, sizeof(record));
	show("h2_none", title_report_h2_member(&record, 0, text, sizeof(text)));

	/* a Halo 2 line: two Double Kills, a Killing Spree's 5 in a row, a
	sniper kill, a spree of 6, 2 head shots, 245 seconds alive */
	record.counts[H2_MEDAL_MULTIPLE_KILL_2] = 2;
	record.counts[H2_MEDAL_5_KILLS_IN_A_ROW] = 1;
	record.counts[H2_MEDAL_SNIPER_KILL] = 1;
	record.best_spree = 6;
	record.head_shots = 2;
	show("h2_some", title_report_h2_member(&record, 245, text, sizeof(text)));
	/* with our extra medals: a Killjoy and two kills from the grave, after Halo 2's */
	record.extras[H2_EXTRA_MEDAL_KILLJOY] = 1;
	record.extras[H2_EXTRA_MEDAL_KILL_FROM_THE_GRAVE] = 2;
	show("h2_extras", title_report_h2_member(&record, 245, text, sizeof(text)));
	memset(record.extras, 0, sizeof(record.extras));

	/* every medal at its most */
	for (medal = 0; medal < H2_MEDAL_COUNT; medal++)
		record.counts[medal] = 255;
	show("h2_all", title_report_h2_member(&record, 999999, text, sizeof(text)));
	/* too little room: nothing */
	show("h2_small", title_report_h2_member(&record, 1, text, 64));

	/* each key a report key */
	for (medal = 0; medal < H2_MEDAL_COUNT; medal++)
		printf("key %s\n", title_report_h2_key(medal));
	printf("key-past [%s]\n", title_report_h2_key(H2_MEDAL_COUNT));
	for (medal = 0; medal < H2_EXTRA_MEDAL_COUNT; medal++)
		printf("extra %s\n", h2_extra_medal_key(medal));
	printf("extra-past [%s]\n", h2_extra_medal_key(H2_EXTRA_MEDAL_COUNT));

	/* Halo 3's names as the map has them */
	{
		static char const *const names[] =
		{
			"medal_double_kill", "medal_Triple_Kill", "medal_extermination", "medal_double_kill", "medal_9lives",
			"", NULL, "medal_steaktacular", "medal_this name has spaces and runs on far past thirty-two letters",
		};
		static long const counts[] = { 3, 1, 0, 2, 1, 5, 5, 1200, 1 };

		show("h3_some", title_report_h3_member(names, counts, (long)(sizeof(counts) / sizeof(counts[0])), text,
			sizeof(text)));
		show("h3_none", title_report_h3_member(names, counts, 0, text, sizeof(text)));
		show("h3_small", title_report_h3_member(names, counts, 3, text, 40));
	}
	printf("h3key %d [%s]\n", title_report_h3_key("medal_Killjoy", key), key);
	printf("h3key %d [%s]\n", title_report_h3_key("medal_", key), key);
	printf("h3key %d [%s]\n", title_report_h3_key("_9_lives", key), key);
	return 0;
}
