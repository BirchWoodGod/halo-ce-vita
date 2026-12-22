/*
DELTA_PLANNED.C

The services not built yet (game files, stats v3, ranks, matchmaking bans,
the inbox, file share, achievements): each call says DELTA_SERVICE_NOT_YET
with its outputs empty, so a title's menus show nothing rather than
something made up. delta_service_not_yet() has the line a player reads.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_titles.h"
#include "delta_config_files.h"
#include "delta_stats.h"
#include "delta_ratings.h"
#include "delta_bans.h"
#include "delta_inbox.h"
#include "delta_file_share.h"
#include "delta_achievements.h"

#include <string.h>

/* ---------- config files (delta_config_files.h) */

int delta_config_file_get(int title, int kind, const char *language, struct delta_config_file *file)
{
	(void)title;
	(void)kind;
	(void)language;
	if (file)
		memset(file, 0, sizeof(*file));
	return DELTA_SERVICE_NOT_YET;
}

int delta_config_file_refresh(int title)
{
	(void)title;
	return DELTA_SERVICE_NOT_YET;
}

/* ---------- stats (delta_stats.h) */

int delta_stats_reported_today(int title)
{
	title = titles_known(title);
	return title == TITLE_HALO1 || title == TITLE_HALO2 || title == TITLE_HALO3;
}

int delta_stats_report(int title, const char *playlist, const struct delta_stats_line *lines, int count)
{
	(void)title;
	(void)playlist;
	(void)lines;
	(void)count;
	return DELTA_SERVICE_NOT_YET;
}

int delta_stats_record(int title, const char *playlist, unsigned long long player)
{
	(void)title;
	(void)playlist;
	(void)player;
	return DELTA_SERVICE_NOT_YET;
}

/* ---------- ratings (delta_ratings.h) */

int delta_ratings_get(int title, const char *playlist, unsigned long long player, struct delta_rating *rating)
{
	(void)playlist;
	(void)player;
	if (rating)
	{
		memset(rating, 0, sizeof(*rating));
		rating->title = titles_known(title);
	}
	return DELTA_SERVICE_NOT_YET;
}

/* ---------- bans (delta_bans.h) */

int delta_bans_matchmaking(int title, unsigned long long player, struct delta_ban *ban)
{
	(void)title;
	(void)player;
	if (ban)
		memset(ban, 0, sizeof(*ban));
	return DELTA_SERVICE_NOT_YET;
}

/* ---------- inbox (delta_inbox.h) */

int delta_inbox_messages(int title, struct delta_inbox_message *rows, int most)
{
	(void)title;
	(void)rows;
	(void)most;
	return DELTA_SERVICE_NOT_YET;
}

int delta_inbox_clan(int title, char *clan, int size, int *level)
{
	(void)title;
	if (clan && size > 0)
		clan[0] = 0;
	if (level)
		*level = 0;
	return DELTA_SERVICE_NOT_YET;
}

/* ---------- file share (delta_file_share.h) */

int delta_file_share_get(int title, unsigned long long player, struct delta_file_share *share)
{
	(void)title;
	(void)player;
	if (share)
		memset(share, 0, sizeof(*share));
	return DELTA_SERVICE_NOT_YET;
}

/* ---------- achievements (delta_achievements.h) */

int delta_achievements_award(int title, unsigned long long player, int achievement)
{
	(void)title;
	(void)player;
	(void)achievement;
	return DELTA_SERVICE_NOT_YET;
}
