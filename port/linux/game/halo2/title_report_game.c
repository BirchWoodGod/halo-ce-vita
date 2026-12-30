/*
TITLE_REPORT_GAME.C

title_report_line (title_report.h): a report line's "carnage" member from
the game's own records - a Halo 2 level's h2_medals.c record (the host's
own, or the host's as a joiner was sent it), a Halo 3 level's h3_medals.c
counts. Nothing is counted here.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "game/game.h"

#include "title_report.h"
#include "h2_medals.h"
#include "h3_medals.h"

long title_report_line(long player_index, char *text, long size)
{
	if (size > 0)
		text[0] = 0;
	if (player_index == NONE || size <= 0)
		return 0;
	if (h2_medals_active())
	{
		struct h2_medal_record record;

		if (!h2_medals_record(player_index, &record))
			return 0;
		return title_report_h2_member(&record, (long)(record.life_ticks / TICKS_PER_SECOND), text, size);
	}
	if (h3_medals_level())
	{
		static char const *names[H3_MEDALS_MAXIMUM];
		static long counts[H3_MEDALS_MAXIMUM];
		long count = h3_medals_count(), medal;

		if (count > H3_MEDALS_MAXIMUM)
			count = H3_MEDALS_MAXIMUM;
		for (medal = 0; medal < count; medal++)
		{
			names[medal] = h3_medals_name(medal);
			counts[medal] = h3_medals_player_count(player_index, medal);
		}
		return title_report_h3_member(names, counts, count, text, size);
	}
	return 0;
}
