/*
APPEARANCE_SYNC.C

Appearance sync (appearance_sync.h): the first profile's looks kept on its
Delta profile (src/delta_services/delta_appearance.h), so they come back
on any device: Halo 1's armor color, and with the Halo 2 mode Halo 2's
and Halo 3's looks.

Halo 2's and Halo 3's looks stay where they are, in the profile's
titles.txt (title_profile.h). Halo 1's color stays in the profile itself
(player_profile.h's primary color), and titles.txt keeps the one this
copy last saw ("1 color <index>"), so a color picked in Halo 1's own
screens counts as an edit when it next looks. Two more fields per title
keep where its sync is:

	<title> synced <serial>   (the site's serial this copy last matched)
	<title> edited 1          (changed here since)

An edit is kept at once and marked; a few seconds later the looks are read
from the site and each title's goes up, or the site's newer one is written
here (delta_appearance_decide). They are read again every few minutes in
the menus. No profile here, no Delta profile, internet play off: nothing is
sent, and the edits wait. Nothing here is on any game's wire: in a match
the host still decides, and Halo 1's Legacy wire is unchanged (a random
color, NONE, isn't a look: nothing goes up for it).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)

#include "cseries.h"
#include "cseries_windows.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "saved games/player_profile.h"
#include "appearance_sync.h"
#include "title_profile.h"
#include "titles.h"
#include "../src/browser.h"
#include "../src/delta_services/delta_appearance.h"
#ifdef HALO_HALO2
#include "halo2/h3_appearance.h"
#include "halo2/player_models.h"
#endif

void platform_log(char const *format, ...);
#ifdef HALO_HALO2
boolean player_profile_emblem_set(long player_profile_index, byte const *values);
#endif

enum
{
	/* an edit goes up this long after it */
	APPEARANCE_SYNC_EDIT_DELAY = 3000,
	/* the looks read again this often in the menus */
	APPEARANCE_SYNC_READ_INTERVAL = 5 * 60 * 1000,
	/* after a refusal or no answer, tried again after this */
	APPEARANCE_SYNC_RETRY = 60 * 1000,
	/* Halo 1's color looked at this often (its own screens change it) */
	APPEARANCE_SYNC_HALO1_LOOK = 10 * 1000,
};

static int const appearance_sync_titles[] =
{
	TITLE_PROFILE_HALO1,
#ifdef HALO_HALO2
	TITLE_PROFILE_HALO2,
	TITLE_PROFILE_HALO3,
#endif
};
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
	/* when Halo 1's color was last looked at */
	unsigned long halo1_looked;
} appearance_sync;

/* the profile whose looks are synced: player 1's */
static long appearance_sync_first_profile(void)
{
#ifdef HALO_HALO2
	return player_models_first_profile();
#else
	long profile_index = player_ui_get_active_player_profile_index(0);

	return profile_index != NONE ? profile_index : player_ui_get_player1_last_used_profile_index();
#endif
}

/* Halo 1's color in the profile: its index as the site keeps it ("7"), or
FALSE for none (random, or no profile) */
static boolean appearance_sync_halo1_color(long profile, char *text, size_t size)
{
	struct player_profile player;

	if (profile == NONE || !player_profile_get(profile, &player) || player.primary_color_index < 0 ||
		player.primary_color_index >= (short)player_profile_number_of_available_primary_colors() ||
		player.primary_color_index > 99)
	{
		return FALSE;
	}
	snprintf(text, size, "%d", (int)player.primary_color_index);
	return TRUE;
}

/* (every few seconds) Halo 1's color picked in its own screens since the
last look: kept as the one seen, and marked as an edit */
static void appearance_sync_halo1_look(long profile)
{
	char color[8], seen[TITLE_PROFILE_VALUE_LENGTH];
	boolean has_seen;

	if (profile == NONE || !appearance_sync_halo1_color(profile, color, sizeof(color)))
		return;
	has_seen = title_profile_get(profile, TITLE_PROFILE_HALO1, "color", seen, sizeof(seen));
	if (has_seen && !strcmp(seen, color))
		return;
	title_profile_set(profile, TITLE_PROFILE_HALO1, "color", color);
	/* (a profile's first look: nothing to compare yet, so the read decides) */
	if (has_seen)
		appearance_sync_edited(profile, TITLE_PROFILE_HALO1);
}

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
	/* (Halo 1's from the profile itself) */
	if (title == TITLE_PROFILE_HALO1)
	{
		if (appearance_sync_halo1_color(profile, text, sizeof(text)))
			delta_appearance_add(look, "color", text);
		return look->count > 0;
	}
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
#ifdef HALO_HALO2
	char const *field;
	int k;
#endif

	appearance_sync.applying = TRUE;
	if (look->title == TITLE_PROFILE_HALO1)
	{
		char const *text = delta_appearance_value(look, "color");
		struct player_profile player;
		long color = text ? strtol(text, NULL, 10) : -1;

		/* (an index this game has, else left as it is) */
		if (color >= 0 && color < (long)player_profile_number_of_available_primary_colors() &&
			player_profile_get(profile, &player))
		{
			player.primary_color_index = (short)color;
			player_profile_save(profile, &player);
			title_profile_set(profile, TITLE_PROFILE_HALO1, "color", text);
			taken = TRUE;
		}
	}
#ifdef HALO_HALO2
	else if (look->title == TITLE_PROFILE_HALO2)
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
#endif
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
	if (appearance_sync.applying || profile_index == NONE || profile_index != appearance_sync_first_profile())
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
	long profile = appearance_sync_first_profile();
	int status;

	if (browser_dedicated())
		return;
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
	if ((long)(now - appearance_sync.halo1_looked) >= APPEARANCE_SYNC_HALO1_LOOK || !appearance_sync.halo1_looked)
	{
		appearance_sync.halo1_looked = now ? now : 1;
		appearance_sync_halo1_look(profile);
	}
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

void appearance_sync_halo1_update(void)
{
	if (title_current() == TITLE_HALO1 && main_menu_is_active())
		appearance_sync_update();
}

unsigned long appearance_sync_taken(void)
{
	return appearance_sync.taken;
}

#else

/* (a build without the game list's Delta profile: the looks stay here, and
nothing is read or sent) */
void appearance_sync_edited(long profile_index, int title)
{
	(void)profile_index;
	(void)title;
}

void appearance_sync_update(void)
{
}

void appearance_sync_halo1_update(void)
{
}

unsigned long appearance_sync_taken(void)
{
	return 0;
}

#endif
