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
	{ "custom", "Custom game" },
	{ "matchmaking", "Matchmaking" },
};

static const char *const lobby_keys[NUMBER_OF_DELTA_LOBBIES] = { "", "open", "friends", "invite", "closed" };

const char *delta_presence_lobby_key(int lobby)
{
	return lobby > 0 && lobby < NUMBER_OF_DELTA_LOBBIES ? lobby_keys[lobby] : "";
}

int delta_presence_lobby_of(const char *key)
{
	int lobby;

	for (lobby = 1; key && key[0] && lobby < NUMBER_OF_DELTA_LOBBIES; lobby++)
	{
		if (!strcmp(key, lobby_keys[lobby]))
			return lobby;
	}
	return DELTA_LOBBY_NONE;
}

int delta_presence_activity_of(const char *key)
{
	int activity;

	for (activity = 1; key && key[0] && activity < NUMBER_OF_DELTA_ACTIVITIES; activity++)
	{
		if (!strcmp(key, activity_keys[activity][0]))
			return activity;
	}
	return DELTA_ACTIVITY_NONE;
}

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
	{
		/* (Halo 1 without a game: what it is doing alone, the title the
		site's default) */
		if (activity <= 0 || activity >= NUMBER_OF_DELTA_ACTIVITIES)
			return -1;
		length = snprintf(fields, (size_t)size, "\"activity\": \"%s\"", delta_presence_activity_key(activity));
		if (length < 0 || length >= size)
		{
			fields[0] = 0;
			return -1;
		}
		return length;
	}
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

int delta_presence_fields_lobby(char *fields, int size, int title, int activity, const char *invite, int lobby)
{
	int length = delta_presence_fields(fields, size, title, activity, invite), added;

	if (length < 0 || lobby <= 0 || lobby >= NUMBER_OF_DELTA_LOBBIES || !delta_title_field(titles_known(title)))
		return length;
	added = snprintf(fields + length, (size_t)(size - length), ", \"lobby\": \"%s\"", lobby_keys[lobby]);
	if (added < 0 || added >= size - length)
	{
		fields[0] = 0;
		return -1;
	}
	return length + added;
}

int delta_presence_detail_plain(const char *detail)
{
	size_t length;

	if (!detail || !detail[0])
		return 0;
	for (length = 0; detail[length]; length++)
	{
		unsigned char c = (unsigned char)detail[length];

		if (length >= 64 || c < 0x20 || c == 0x7f || c == '"' || c == '\\')
			return 0;
	}
	return 1;
}

int delta_presence_add_detail(char *fields, int size, int length, const char *detail)
{
	int added;

	if (!fields || length < 0 || !delta_presence_detail_plain(detail))
		return length;
	added = snprintf(fields + length, (size_t)(size - length), ", \"detail\": \"%s\"", detail);
	if (added < 0 || added >= size - length)
	{
		fields[0] = 0;
		return -1;
	}
	return length + added;
}

const char *delta_presence_difficulty_words(int difficulty)
{
	static const char *const words[] = { "Easy", "Normal", "Heroic", "Legendary" };

	return difficulty >= 0 && difficulty < 4 ? words[difficulty] : "";
}

int delta_presence_due(struct delta_presence_schedule *schedule, const char *fields, unsigned long now)
{
	int changed;

	if (!schedule || !fields || !fields[0])
		return 0;
	changed = strcmp(schedule->said, fields) != 0;
	if (schedule->sent && !(changed && now - schedule->last >= DELTA_PRESENCE_GAP) &&
		now - schedule->last < DELTA_PRESENCE_HEARTBEAT)
		return 0;
	schedule->sent = 1;
	schedule->last = now;
	delta_services_copy(schedule->said, (int)sizeof(schedule->said), fields);
	return 1;
}

void delta_presence_restart(struct delta_presence_schedule *schedule)
{
	if (schedule)
		memset(schedule, 0, sizeof(*schedule));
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
