/*
APPEARANCE_SYNC.C

(Halo 2 mode) appearance sync (appearance_sync.h): the first profile's
Halo 2 and Halo 3 looks kept on its Delta profile
(src/delta_services/delta_appearance.h), so they come back on any device.

Each title's look stays where it is, in the profile's titles.txt
(title_profile.h); two more fields keep where its sync is:

	<title> synced <serial>   (the site's serial this copy last matched)
	<title> edited 1          (changed here since)

An edit is kept at once and marked; a few seconds later the looks are read
from the site and each title's goes up, or the site's newer one is written
here (delta_appearance_decide). They are read again every few minutes in
the menus. No profile here, no Delta profile, internet play off: nothing is
sent, and the edits wait. Nothing here is on the game's wire: in a match
the host still decides.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "cseries_windows.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "appearance_sync.h"
#include "h3_appearance.h"
#include "player_models.h"
#include "title_profile.h"
#include "../../src/browser.h"
#include "../../src/delta_services/delta_appearance.h"

void platform_log(char const *format, ...);
boolean player_profile_emblem_set(long player_profile_index, byte const *values);

enum
{
	/* an edit goes up this long after it */
	APPEARANCE_SYNC_EDIT_DELAY = 3000,
	/* the looks read again this often in the menus */
	APPEARANCE_SYNC_READ_INTERVAL = 5 * 60 * 1000,
	/* after a refusal or no answer, tried again after this */
	APPEARANCE_SYNC_RETRY = 60 * 1000,
};

static int const appearance_sync_titles[] = { TITLE_PROFILE_HALO2, TITLE_PROFILE_HALO3 };
#define APPEARANCE_SYNC_TITLE_COUNT ((int)(sizeof(appearance_sync_titles) / sizeof(appearance_sync_titles[0])))

static struct
{
	/* what is out: nothing, the read, or a title's save */
	enum { _sync_idle, _sync_reading, _sync_saving } state;
	long profile;
	unsigned long due;
	boolean started;
	/* (while a look from the site is written: not an edit) */
	boolean applying;
	/* the site's looks from the last read, and the titles still to save */
	struct delta_appearance_look site[DELTA_APPEARANCE_TITLES];
	int site_count;
	int saves[APPEARANCE_SYNC_TITLE_COUNT];
	int save_count;
	int saving;
	/* the looks written here from the site, so far */
	unsigned long taken;
} appearance_sync;

static long appearance_sync_number(long profile, int title, char const *field)
{
	char text[TITLE_PROFILE_VALUE_LENGTH];

	if (!title_profile_get(profile, title, field, text, sizeof(text)))
		return 0;
	return strtol(text, NULL, 10);
}

static void appearance_sync_mark(long profile, int title, long synced, boolean edited)
{
	char text[24];

	snprintf(text, sizeof(text), "%ld", synced);
	title_profile_set(profile, title, "synced", text);
	title_profile_set(profile, title, "edited", edited ? "1" : "0");
}

/* the profile's look for the title, as titles.txt keeps it: TRUE with one */
static boolean appearance_sync_local(long profile, int title, struct delta_appearance_look *look)
{
	char text[TITLE_PROFILE_VALUE_LENGTH];
	char const *field;
	int k;

	memset(look, 0, sizeof(*look));
	look->title = title;
	for (k = 0; (field = delta_appearance_field(title, k)) != NULL; k++)
	{
		if (title_profile_get(profile, title, field, text, sizeof(text)))
			delta_appearance_add(look, field, text);
	}
	return look->count > 0;
}

static struct delta_appearance_look const *appearance_sync_site(int title)
{
	int k;

	for (k = 0; k < appearance_sync.site_count; k++)
	{
		if (appearance_sync.site[k].title == title)
			return &appearance_sync.site[k];
	}
	return NULL;
}

/* the site's look written here, checked as the title's own code checks
it; TRUE when it was */
static boolean appearance_sync_take(long profile, struct delta_appearance_look const *look)
{
	boolean taken = FALSE;
	char const *field;
	int k;

	appearance_sync.applying = TRUE;
	if (look->title == TITLE_PROFILE_HALO2)
	{
		char const *text = delta_appearance_value(look, "appearance");
		unsigned int v[8];
		byte values[8];

		if (text && sscanf(text, "%u %u %u %u %u %u %u %u", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]) == 8)
		{
			for (k = 0; k < 8 && v[k] <= 255; k++)
				values[k] = (byte)v[k];
			taken = k == 8 && player_profile_emblem_set(profile, values);
		}
	}
	else if (look->title == TITLE_PROFILE_HALO3)
	{
		struct h3_appearance appearance;

		/* (its fields written, then read back through Halo 3's own check
		and kept as it keeps them: a bad field is the default's) */
		for (k = 0; (field = delta_appearance_field(look->title, k)) != NULL; k++)
		{
			char const *value = delta_appearance_value(look, field);

			if (value)
				title_profile_set(profile, look->title, field, value);
		}
		h3_appearance_profile_get(profile, &appearance);
		taken = h3_appearance_profile_set(profile, &appearance);
	}
	appearance_sync.applying = FALSE;
	if (taken)
		appearance_sync.taken++;
	return taken;
}

static void appearance_sync_next_save(void);

static void appearance_sync_read_answer(int status, char const *text)
{
	long profile = appearance_sync.profile;
	int k, count;

	appearance_sync.state = _sync_idle;
	if (status != 200)
	{
		appearance_sync.due = system_milliseconds() + (status ? APPEARANCE_SYNC_RETRY : APPEARANCE_SYNC_READ_INTERVAL);
		return;
	}
	count = delta_appearance_answer(text, (int)strlen(text), appearance_sync.site, DELTA_APPEARANCE_TITLES);
	if (count < 0)
	{
		platform_log("appearance sync: the site's answer wasn't read");
		appearance_sync.due = system_milliseconds() + APPEARANCE_SYNC_RETRY;
		return;
	}
	appearance_sync.site_count = count;
	appearance_sync.save_count = 0;
	for (k = 0; k < APPEARANCE_SYNC_TITLE_COUNT; k++)
	{
		int title = appearance_sync_titles[k];
		struct delta_appearance_look local;
		struct delta_appearance_look const *site = appearance_sync_site(title);
		long synced = appearance_sync_number(profile, title, "synced");
		boolean edited = appearance_sync_number(profile, title, "edited") != 0;
		boolean has = appearance_sync_local(profile, title, &local);

		switch (delta_appearance_decide(synced, edited, has, site))
		{
		case DELTA_APPEARANCE_TAKE:
			if (appearance_sync_take(profile, site))
			{
				appearance_sync_mark(profile, title, site->serial, FALSE);
				platform_log("appearance sync: title %d's look came from Delta", title);
			}
			break;
		case DELTA_APPEARANCE_SEND:
			appearance_sync.saves[appearance_sync.save_count++] = title;
			break;
		default:
			break;
		}
	}
	appearance_sync.due = system_milliseconds() + APPEARANCE_SYNC_READ_INTERVAL;
	appearance_sync_next_save();
}

static void appearance_sync_next_save(void)
{
	char fields[1024];
	struct delta_appearance_look local;
	struct delta_appearance_look const *site;
	int title;

	while (appearance_sync.save_count > 0)
	{
		title = appearance_sync.saves[--appearance_sync.save_count];
		site = appearance_sync_site(title);
		if (!appearance_sync_local(appearance_sync.profile, title, &local) ||
			delta_appearance_save_fields(fields, sizeof(fields), &local, site ? site->serial : 0) < 0)
		{
			continue;
		}
		if (!browser_appearance_send(fields))
		{
			appearance_sync.due = system_milliseconds() + APPEARANCE_SYNC_RETRY;
			appearance_sync.save_count = 0;
			return;
		}
		appearance_sync.state = _sync_saving;
		appearance_sync.saving = title;
		return;
	}
}

static void appearance_sync_save_answer(int status, char const *text)
{
	struct delta_appearance_look answer;
	long profile = appearance_sync.profile;
	int title = appearance_sync.saving;
	int count = delta_appearance_answer(text, (int)strlen(text), &answer, 1);

	appearance_sync.state = _sync_idle;
	if (status == 200 && count == 1 && answer.title == title)
	{
		appearance_sync_mark(profile, title, answer.serial, FALSE);
		platform_log("appearance sync: title %d's look kept on Delta", title);
	}
	else if (status == 409 && count == 1 && answer.title == title)
	{
		/* (a newer look there: it wins) */
		if (appearance_sync_take(profile, &answer))
			appearance_sync_mark(profile, title, answer.serial, FALSE);
	}
	else
	{
		/* (refused, or no answer: the whole read again later) */
		appearance_sync.save_count = 0;
		appearance_sync.due = system_milliseconds() + APPEARANCE_SYNC_RETRY;
		return;
	}
	appearance_sync_next_save();
}

void appearance_sync_edited(long profile_index, int title)
{
	if (appearance_sync.applying || profile_index == NONE || profile_index != player_models_first_profile())
		return;
	title_profile_set(profile_index, title, "edited", "1");
	if (appearance_sync.state == _sync_idle)
		appearance_sync.profile = profile_index;
	appearance_sync.due = system_milliseconds() + APPEARANCE_SYNC_EDIT_DELAY;
	appearance_sync.started = TRUE;
}

void appearance_sync_update(void)
{
	static char text[4096];
	unsigned long now = system_milliseconds();
	long profile = player_models_first_profile();
	int status;

	if (appearance_sync.state != _sync_idle)
	{
		if (!browser_appearance_answer(&status, text, sizeof(text)))
			return;
		if (appearance_sync.state == _sync_reading)
			appearance_sync_read_answer(status, text);
		else
			appearance_sync_save_answer(status, text);
		return;
	}
	if (profile == NONE)
		return;
	/* (another profile first: its looks read at once) */
	if (!appearance_sync.started || profile != appearance_sync.profile)
	{
		appearance_sync.profile = profile;
		appearance_sync.started = TRUE;
		appearance_sync.due = now;
	}
	if ((long)(now - appearance_sync.due) < 0)
		return;
	if (!browser_appearance_send(""))
		return;
	appearance_sync.state = _sync_reading;
	appearance_sync.site_count = 0;
}

unsigned long appearance_sync_taken(void)
{
	return appearance_sync.taken;
}
