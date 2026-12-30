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
	{ "forge", "Forge" },
	{ "theater", "Theater" },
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

int delta_presence_add_voice(char *fields, int size, int length, int title, int voice)
{
	int added;

	if (!fields || length < 0 || !voice || !delta_title_field(titles_known(title)))
		return length;
	added = snprintf(fields + length, (size_t)(size - length), ", \"voice\": true");
	if (added < 0 || added >= size - length)
	{
		fields[0] = 0;
		return -1;
	}
	return length + added;
}

/* whether text is a key: [a-z0-9_], 1 to DELTA_PRESENCE_KEY_SIZE - 1 of them */
static int presence_key_valid(const char *text)
{
	int length = 0;

	for (; text[length]; length++)
	{
		char c = text[length];

		if (length >= DELTA_PRESENCE_KEY_SIZE - 1 || !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
			return 0;
	}
	return length > 0;
}

int delta_presence_detail_fields(char *fields, int size, int title, const struct delta_presence_detail *detail)
{
	static const char *const names[] = { "stage", "difficulty", "game_type", "map" };
	const char *values[4];
	int length = 0, added, member;

	if (!fields || size <= 0)
		return -1;
	fields[0] = 0;
	if (!detail || !delta_title_field(titles_known(title)))
		return 0;
	values[0] = detail->stage, values[1] = detail->difficulty, values[2] = detail->game_type, values[3] = detail->map;
	for (member = 0; member < 4; member++)
	{
		if (!values[member] || !values[member][0])
			continue;
		if (!presence_key_valid(values[member]))
		{
			fields[0] = 0;
			return -1;
		}
		added = snprintf(fields + length, (size_t)(size - length), ", \"%s\": \"%s\"", names[member], values[member]);
		if (added < 0 || added >= size - length)
		{
			fields[0] = 0;
			return -1;
		}
		length += added;
	}
	if (detail->coop)
	{
		added = snprintf(fields + length, (size_t)(size - length), "%s", ", \"coop\": true");
		if (added < 0 || added >= size - length)
		{
			fields[0] = 0;
			return -1;
		}
		length += added;
	}
	return length;
}

static const char *const difficulty_keys[] = { "easy", "normal", "heroic", "legendary" };

const char *delta_presence_difficulty_key(int difficulty)
{
	return difficulty >= 0 && difficulty < 4 ? difficulty_keys[difficulty] : "";
}

const char *delta_presence_difficulty_words(const char *key)
{
	static const char *const words[] = { "Easy", "Normal", "Heroic", "Legendary" };
	int index;

	for (index = 0; key && index < 4; index++)
	{
		if (!strcmp(key, difficulty_keys[index]))
			return words[index];
	}
	return "";
}

const char *delta_presence_game_type_words(const char *key)
{
	static const struct
	{
		const char *key;
		const char *words;
	} types[] =
	{
		{ "slayer", "Slayer" }, { "team_slayer", "Team Slayer" }, { "ctf", "Capture the Flag" },
		{ "oddball", "Oddball" }, { "king", "King of the Hill" }, { "race", "Race" }, { "bomb", "Bomb" },
		{ "grifball", "Grifball" }, { "juggernaut", "Juggernaut" }, { "assault", "Assault" },
		{ "territories", "Territories" }, { "vip", "VIP" }, { "infection", "Infection" },
	};
	int index;

	for (index = 0; key && index < (int)(sizeof(types) / sizeof(types[0])); index++)
	{
		if (!strcmp(key, types[index].key))
			return types[index].words;
	}
	return "";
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
