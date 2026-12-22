/*
DELTA_PRESENCE.C

Service 5, presence (delta_presence.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_presence.h"
#include "delta_titles.h"
#include "../social.h"

#include <stdio.h>
#include <string.h>

static const char *const activity_keys[NUMBER_OF_DELTA_ACTIVITIES][2] =
{
	{ "", "" },
	{ "menus", "In the menus" },
	{ "campaign", "Campaign" },
	{ "multiplayer", "Multiplayer" },
	{ "splitscreen", "Split screen" },
};

const char *delta_presence_activity_key(int activity)
{
	return activity > 0 && activity < NUMBER_OF_DELTA_ACTIVITIES ? activity_keys[activity][0] : "";
}

const char *delta_presence_activity_words(int activity)
{
	return activity > 0 && activity < NUMBER_OF_DELTA_ACTIVITIES ? activity_keys[activity][1] : "";
}

int delta_presence_fields(char *fields, int size, int title, int activity, const char *invite)
{
	const char *key = delta_title_field(titles_known(title));
	int length = 0, added;

	if (!fields || size <= 0)
		return -1;
	fields[0] = 0;
	if (invite && invite[0])
	{
		/* (Halo 1's: social.c's own, as it is) */
		length = social_presence_fields(fields, size, invite);
		if (length < 0)
			return -1;
	}
	else if (!key)
		return -1;
	if (!key)
		return length;
	if (delta_title_append_field(fields, size, title) < 0)
	{
		fields[0] = 0;
		return -1;
	}
	length = (int)strlen(fields);
	if (activity > 0 && activity < NUMBER_OF_DELTA_ACTIVITIES)
	{
		added = snprintf(fields + length, (size_t)(size - length), ", \"activity\": \"%s\"",
			delta_presence_activity_key(activity));
		if (added < 0 || added >= size - length)
		{
			fields[0] = 0;
			return -1;
		}
		length += added;
	}
	return length;
}

int delta_presence_line(int title, int activity, char *text, int size)
{
	const struct delta_title *row = delta_title(titles_known(title));
	const char *words = delta_presence_activity_words(activity);
	char full[160];

	if (!text || size <= 0)
		return 0;
	if (words[0])
		snprintf(full, sizeof(full), "%s \xC2\xB7 %s", row ? row->name : "Halo", words);
	else
		snprintf(full, sizeof(full), "%s", row ? row->name : "Halo");
	delta_services_copy(text, size, full);
	return (int)strlen(text);
}
