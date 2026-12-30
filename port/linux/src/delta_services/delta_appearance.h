/*
DELTA_APPEARANCE.H

Appearance sync, part of the identity service: each title's look (Halo 1's
color, Halo 2's appearance, Halo 3's model, armor, colors and emblem) kept
on the Delta profile, so it comes back on any device it signs in on.

The look is the title's own fields as the profile's titles.txt keeps them
(title_profile.h), each a short line of plain text. The site keeps one per
profile and title with a serial (POST /v1/game/appearance: {} reads them
all, {"title", "base_serial", "look"} saves one); a save made on an older
serial than the site's is refused with the site's look, which wins.

This file only makes the requests, reads the answers and decides what to
do; the files and the network are the caller's (game/halo2/appearance_sync.c
and browser.c). Nothing here is on any game's wire: in a match the host
still decides, and Halo 1's wire is unchanged.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_APPEARANCE_H
#define DELTA_APPEARANCE_H

enum
{
	/* a title's most fields (Halo 3's four) */
	DELTA_APPEARANCE_FIELDS = 4,
	DELTA_APPEARANCE_NAME = 16,
	/* a field's value's most bytes, its end included (the site takes 96) */
	DELTA_APPEARANCE_VALUE = 97,
	/* the titles a look is kept for, at most in one answer */
	DELTA_APPEARANCE_TITLES = 4
};

struct delta_appearance_look
{
	int title;
	long serial;
	int count;
	char field[DELTA_APPEARANCE_FIELDS][DELTA_APPEARANCE_NAME];
	char value[DELTA_APPEARANCE_FIELDS][DELTA_APPEARANCE_VALUE];
};

/* what a title's look comes to, as delta_appearance_decide says */
enum
{
	/* nothing to do */
	DELTA_APPEARANCE_KEEP = 0,
	/* this copy's look goes up, on the site's serial */
	DELTA_APPEARANCE_SEND,
	/* the site's look is newer: it is written here */
	DELTA_APPEARANCE_TAKE
};

/* a title's field's name (index 0 up), NULL past its last; NULL for a
title with no look */
const char *delta_appearance_field(int title, int index);
/* 1 when the value is one the site takes: 1 to 96 of A-Z a-z 0-9, space,
_ and - */
int delta_appearance_value_plain(const char *value);
/* a field added to a look (1), or 0: not the title's, not plain, or no room */
int delta_appearance_add(struct delta_appearance_look *look, const char *field, const char *value);
/* a field's value in a look, NULL with none */
const char *delta_appearance_value(const struct delta_appearance_look *look, const char *field);

/* a save's JSON members (no braces: the caller adds its key): its length,
or -1 (no room, or an empty look) */
int delta_appearance_save_fields(char *fields, int size, const struct delta_appearance_look *look, long base_serial);
/* the site's answer read: {"looks": [entry, ...]} or one entry, an entry
{"title", "serial", "look": {field: value}} (any other member passed
over; a field not the title's, or not plain, leaves the look out). The
looks kept (up to most), or -1 when it isn't JSON of that shape */
int delta_appearance_answer(const char *text, int length, struct delta_appearance_look *looks, int most);

/* what to do with a title's look: synced the site's serial this copy last
matched, edited whether it changed here since, local whether it has one;
site the site's look (NULL: none kept) */
int delta_appearance_decide(long synced, int edited, int local, const struct delta_appearance_look *site);

#endif
