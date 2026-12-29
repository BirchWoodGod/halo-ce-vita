/*
TITLE_REPORT.H

A Halo 2 or Halo 3 game's own carnage report in its report to Delta: a
line's "carnage" member, the counts the title's own postgame report shows
that Halo 1's lines do not have (docs/delta/services.md, The services).
The game's statistics recorder (port/linux/game/game_stats.c) adds it to a
line that goes in full; a minimal line (a player not on Chupathingy) gets
none, as in a Halo 1 report.

    "carnage": {"set": "halo2", "medals": {"multiple_kill_2": 2, ...},
                "best_spree": 4, "head_shots": 3, "alive": 245}
    "carnage": {"set": "halo3", "medals": {"double_kill": 1, ...}}

A Halo 2 level's medals are Halo 2's own 24 (h2_medals_protocol.h), by the
names of its postgame report's counters; a Halo 3 level's are the player's
map's medals (h3_medals.h), by their names without "medal_". Nothing is
counted here: title_report_game.c reads the game's own records, and this
file only writes them, so the host tests build it alone
(tools/test_title_report.py).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef TITLE_REPORT_H
#define TITLE_REPORT_H

#include "h2_medals_protocol.h"

/* the most medals a line's "carnage" names (the site takes 64) */
#define TITLE_REPORT_MEDALS 64
/* a medal's report key at most, with its terminator */
#define TITLE_REPORT_KEY_SIZE 33

/* a Halo 2 medal's report key ("multiple_kill_2"), "" past the last */
char const *title_report_h2_key(int medal);

/* a Halo 3 map's medal name as a report key, into key
(TITLE_REPORT_KEY_SIZE): lowercase, "medal_" taken off, letters, digits and
"_" alone, a letter first; 0 for a name that makes none */
int title_report_h3_key(char const *name, char *key);

/* a line's member from a Halo 2 record: '"carnage": {...}' into text (size
bytes, terminated), its length, or 0 (and "") when it does not fit.
seconds_alive: the record's ticks alive, in seconds */
long title_report_h2_member(struct h2_medal_record const *record, long seconds_alive, char *text, long size);

/* a line's member from a Halo 3 player's medals: names[i] (the map's) and
counts[i], count of them; a medal of no count, or of no key, left out */
long title_report_h3_member(char const *const *names, long const *counts, long count, char *text, long size);

/* (title_report_game.c) a line's member for the game being reported, by
the player's datum index: a Halo 2 level's game's or a Halo 3 level's, else
"" */
long title_report_line(long player_index, char *text, long size);

#endif
