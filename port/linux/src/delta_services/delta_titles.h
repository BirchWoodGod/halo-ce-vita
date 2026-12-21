/*
DELTA_TITLES.H

Service 1, titles: which game a record is for, shared by the game list,
invites, presence, downloads and profiles. The numbers, keys and names are
titles.h's (the registry's titles); this adds what each title can do on
Delta (players, local players, the gamertag's length, whether it plays
online yet), the original console title ID a native core asks about, and the
titles reserved for later, hidden from every list until they play.

A record that says no title is Halo CE's: every old client and record.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_TITLES_H
#define DELTA_TITLES_H

#include "titles.h"

/* hidden: ODST is titles.h's (Halo 3 mode on ODST's maps, offline); Reach
is reserved, no mode plays it yet (docs/delta/registry.json) */
enum
{
	DELTA_TITLE_ODST = TITLE_HALO3ODST,
	DELTA_TITLE_REACH = NUMBER_OF_TITLES,
	DELTA_TITLE_ROWS
};

struct delta_title
{
	int title;
	/* titles.h's key, name and tag (the hidden ones' own) */
	const char *key;
	const char *name;
	const char *tag;
	/* the original game's console title ID (0: none) */
	unsigned long console_title_id;
	/* not shown in any list, and never a copy's title yet */
	int hidden;
	/* its games can be listed and joined over the internet now */
	int online;
	/* the most players in a game, and on one machine */
	int players;
	int local_players;
	/* the longest name the title's menus show (a gamertag's 15) */
	int name_length;
	/* the launcher mode that plays it ("" none) */
	const char *mode;
};

/* a title's row; NULL out of range */
const struct delta_title *delta_title(int title);
/* the title of a console title ID (a native core's XOnlineTitleIdIsSameTitle);
NULL for none */
const struct delta_title *delta_title_by_console_id(unsigned long console_title_id);
/* the rows a list shows, the hidden ones only with_hidden: the index-th,
NULL past the last */
const struct delta_title *delta_title_at(int index, int with_hidden);
/* this copy's title (the backend's; Halo 1 with none) */
int delta_title_current(void);
/* the "title" member a request of this title says: its key, or NULL for
Halo 1 and the titles that say none (titles.h's titles_report_key) */
const char *delta_title_field(int title);
/* fields (a JSON object's members, as social.c makes them, length bytes so
far) with the title's ", \"title\": \"halo2\"" added when it says one:
its new length, -1 if it does not fit (fields as it was). A Halo 1 request
is left byte for byte as it was */
int delta_title_append_field(char *fields, int size, int title);

#endif
