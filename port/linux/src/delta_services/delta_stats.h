/*
DELTA_STATS.H

Service 9, stats: each game's carnage report, per title and playlist.
Today Halo CE's reports (game_stats.c: POST /v1/report, events, claims and
medals) are this service for Halo CE, and Project Ark's say their title
("title": "halo2") so they are never read as Halo CE's. Unchanged here.

Next (schema v3): per title fields (Halo 2's and Halo 3's own medals and
game types), per playlist records, the service record by title. A native
core's carnage upload and stat writes (Halo 2's XOnlineQuerySearch to one
"server", XOnlineStatWrite) become one report.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_STATS_H
#define DELTA_STATS_H

/* a carnage report's player line, the parts every title has */
struct delta_stats_line
{
	unsigned long long player;
	int team;
	int score;
	int kills;
	int deaths;
	int assists;
	int betrayals;
	int suicides;
};

/* how a title's report is sent today: 1 by game_stats.c (Halo CE, and
Project Ark's with its title), 0 not at all */
int delta_stats_reported_today(int title);
/* not yet: a report in schema v3 (title, playlist, per-title fields);
NOT_YET */
int delta_stats_report(int title, const char *playlist, const struct delta_stats_line *lines, int count);
/* not yet: a player's record in a title and playlist; NOT_YET */
int delta_stats_record(int title, const char *playlist, unsigned long long player);

#endif
