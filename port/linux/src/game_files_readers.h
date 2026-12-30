/*
GAME_FILES_READERS.H

The readers of the game files' JSON kinds (docs/delta/services.md, "Game
files", "The JSON kinds"): network settings, playlists, game sets and ban
texts. Each reads a file's bytes, already checked against its verified
manifest (game_files.c), and answers one question of it.

A file is read whole or not at all: one that doesn't read (not JSON of its
kind, another version, a known setting out of its range, a text with a
control character, past a limit) answers nothing, and the caller keeps its
built-in values, as with no file. A member a reader doesn't know is passed
over, so a later file still reads here.

Header-only, no dependency past json_reader.h: the game's
(delta_config_files.c) and the tests' (tools/tests/game_files_readers_test.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef GAME_FILES_READERS_H
#define GAME_FILES_READERS_H

#include "json_reader.h"

#include <stddef.h>
#include <string.h>

enum
{
	/* the version of every JSON kind this build reads */
	GAME_FILES_READERS_VERSION = 1,
	GAME_FILES_READERS_ID_SIZE = 40,
	GAME_FILES_READERS_SETTING_SIZE = 40,
	GAME_FILES_READERS_NAME_SIZE = 48,
	GAME_FILES_READERS_DESCRIPTION_SIZE = 256,
	GAME_FILES_READERS_BAN_TEXT_SIZE = 160,
	GAME_FILES_READERS_MAP_SIZE = 32,
	GAME_FILES_READERS_VARIANT_SIZE = 32,
	/* the most of each a file may have (past one, it doesn't read) */
	GAME_FILES_READERS_SETTINGS_MOST = 64,
	GAME_FILES_READERS_PLAYLISTS_MOST = 64,
	GAME_FILES_READERS_GAME_SETS_MOST = 64,
	GAME_FILES_READERS_ENTRIES_MOST = 32,
	GAME_FILES_READERS_BAN_TEXTS_MOST = 256,
	GAME_FILES_READERS_REASON_MOST = 65535,
	GAME_FILES_READERS_WEIGHT_MOST = 1000,
};

/* a setting network.json may set: its name, its built-in value (the
original's, or ours today) and the range a file's value must be in */
struct game_files_setting
{
	const char *name;
	long long fallback;
	long long minimum;
	long long maximum;
};

struct game_files_game_set_entry
{
	char map[GAME_FILES_READERS_MAP_SIZE];
	char variant[GAME_FILES_READERS_VARIANT_SIZE];
	int weight;
};

struct game_files_game_set
{
	char id[GAME_FILES_READERS_ID_SIZE];
	int count;
	struct game_files_game_set_entry entries[GAME_FILES_READERS_ENTRIES_MOST];
};

/* ---------- pieces */

/* a string with no control character once read (a menu shows it) */
static inline int game_files_readers_text(struct json *json, char *text, size_t size)
{
	const unsigned char *at;

	if (!json_string(json, text, size))
		return 0;
	for (at = (const unsigned char *)text; *at; at++)
	{
		if (*at < 0x20 || *at == 0x7F)
			return 0;
	}
	return 1;
}

/* an ID (a playlist's, a game set's): 1 to 39 of a-z, 0-9 and _ */
static inline int game_files_readers_id(struct json *json, char *id)
{
	const char *at;

	if (!json_string(json, id, GAME_FILES_READERS_ID_SIZE) || !id[0])
		return 0;
	for (at = id; *at; at++)
	{
		if (!((*at >= 'a' && *at <= 'z') || (*at >= '0' && *at <= '9') || *at == '_'))
			return 0;
	}
	return 1;
}

/* IDs a list has named so far: an ID named twice and the file doesn't read */
struct game_files_readers_seen
{
	int count;
	char ids[GAME_FILES_READERS_PLAYLISTS_MOST][GAME_FILES_READERS_ID_SIZE];
};

/* id noted: 0 when it was named before or the list is past its most */
static inline int game_files_readers_once(struct game_files_readers_seen *seen, const char *id)
{
	int index;

	for (index = 0; index < seen->count; index++)
	{
		if (!strcmp(seen->ids[index], id))
			return 0;
	}
	if (seen->count >= GAME_FILES_READERS_PLAYLISTS_MOST)
		return 0;
	memcpy(seen->ids[seen->count++], id, GAME_FILES_READERS_ID_SIZE);
	return 1;
}

/* a whole number, a minus sign allowed */
static inline int game_files_readers_signed(struct json *json, long long *value)
{
	int negative = take(json, '-');

	if (!json_integer(json, 0, 1000000000000LL, value))
		return 0;
	if (negative)
		*value = -*value;
	return 1;
}

/* the top object's start and its "version" member, wherever it is: 1 when
the document is an object whose version is this build's. The walk itself
is each reader's: this checks the version before anything is taken */
static inline int game_files_readers_version(const char *data, size_t size)
{
	struct json json = { data, data + size };
	char key[GAME_FILES_READERS_SETTING_SIZE];
	int found = 0;

	if (!data || !take(&json, '{'))
		return 0;
	if (take(&json, '}'))
		return 0;
	do
	{
		if (!json_string(&json, key, sizeof(key)) || !take(&json, ':'))
			return 0;
		if (!strcmp(key, "version"))
		{
			long long version;

			if (found || !json_integer(&json, 0, 1000000, &version) || version != GAME_FILES_READERS_VERSION)
				return 0;
			found = 1;
		}
		else if (!json_skip(&json, 1))
			return 0;
	} while (take(&json, ','));
	if (!take(&json, '}'))
		return 0;
	skip_space(&json);
	return found && json.at == json.end;
}

/* ---------- network.json

	{"version": 1,
	 "settings": {"<setting>": <whole number>, ...},
	 "playlists": {"<playlist ID>": {"<setting>": <whole number>, ...}, ...}}

A title's own settings (each title's table: delta_config_files.c); a
playlist's override the title's while that playlist is played. */

/* one settings object read: each known one's value into values (set[i]
1), each checked against its range */
static inline int game_files_readers_settings(struct json *json, const struct game_files_setting *settings, int count,
	long long *values, unsigned char *set)
{
	char name[GAME_FILES_READERS_SETTING_SIZE];
	int seen = 0;

	if (!take(json, '{'))
		return 0;
	if (take(json, '}'))
		return 1;
	do
	{
		long long value;
		int index;

		if (++seen > GAME_FILES_READERS_SETTINGS_MOST || !json_string(json, name, sizeof(name)) || !take(json, ':'))
			return 0;
		for (index = 0; index < count && strcmp(settings[index].name, name); index++)
			;
		/* (a setting this build doesn't have: passed over, whatever it is) */
		if (index == count)
		{
			if (!json_skip(json, 2))
				return 0;
			continue;
		}
		if (set[index] || !game_files_readers_signed(json, &value) || value < settings[index].minimum ||
			value > settings[index].maximum)
		{
			return 0;
		}
		if (values)
			values[index] = value;
		set[index] = 1;
	} while (take(json, ','));
	return take(json, '}');
}

/* every setting's value for playlist (NULL or "": the title's alone) into
values (count of them): the file's playlist's, else the file's title's,
else the built-in one. 1 when the file read, else 0 (values the built-in
ones) */
static inline int game_files_network(const char *data, size_t size, const struct game_files_setting *settings,
	int count, const char *playlist, long long *values)
{
	struct json json = { data, data + size };
	long long wide[GAME_FILES_READERS_SETTINGS_MOST], own[GAME_FILES_READERS_SETTINGS_MOST];
	unsigned char wide_set[GAME_FILES_READERS_SETTINGS_MOST] = { 0 }, own_set[GAME_FILES_READERS_SETTINGS_MOST] = { 0 };
	char key[GAME_FILES_READERS_SETTING_SIZE];
	int index, sections = 0, playlists = 0;

	if (count < 0 || count > GAME_FILES_READERS_SETTINGS_MOST)
		return 0;
	for (index = 0; index < count; index++)
		values[index] = settings[index].fallback;
	if (!game_files_readers_version(data, size) || !take(&json, '{'))
		return 0;
	do
	{
		if (!json_string(&json, key, sizeof(key)) || !take(&json, ':'))
			return 0;
		if (!strcmp(key, "settings"))
		{
			if (sections & 1 || !game_files_readers_settings(&json, settings, count, wide, wide_set))
				return 0;
			sections |= 1;
		}
		else if (!strcmp(key, "playlists"))
		{
			char id[GAME_FILES_READERS_ID_SIZE] = "";
			struct game_files_readers_seen seen = { 0 };

			if (sections & 2 || !take(&json, '{'))
				return 0;
			sections |= 2;
			if (!take(&json, '}'))
			{
				do
				{
					unsigned char ignored[GAME_FILES_READERS_SETTINGS_MOST] = { 0 };
					int mine;

					if (++playlists > GAME_FILES_READERS_PLAYLISTS_MOST || !game_files_readers_id(&json, id) ||
						!game_files_readers_once(&seen, id) || !take(&json, ':'))
					{
						return 0;
					}
					mine = playlist && playlist[0] && !strcmp(id, playlist);
					/* (another playlist's: read for its ranges, not taken) */
					if (!game_files_readers_settings(&json, settings, count, mine ? own : NULL, mine ? own_set : ignored))
						return 0;
				} while (take(&json, ','));
				if (!take(&json, '}'))
					return 0;
			}
		}
		else if (!json_skip(&json, 1))
			return 0;
	} while (take(&json, ','));
	if (!take(&json, '}'))
		return 0;
	for (index = 0; index < count; index++)
		values[index] = own_set[index] ? own[index] : wide_set[index] ? wide[index] : settings[index].fallback;
	return 1;
}

/* ---------- playlists.json

	{"version": 1,
	 "playlists": [{"id": "<playlist ID>", "name": "<name>",
	                "description": "<a line>"}, ...]}

The playlists' names and lines in the set's language, by the IDs the
playlists service lists them under. A playlist the file doesn't name keeps
the service's name. */

/* the playlist's name and description (either "" when the file has none)
into name and description (NULL: not wanted): 1 when the file read and
names the playlist, else 0 (both "") */
static inline int game_files_playlist(const char *data, size_t size, const char *playlist, char *name,
	size_t name_size, char *description, size_t description_size)
{
	struct json json = { data, data + size };
	char key[GAME_FILES_READERS_SETTING_SIZE], found_name[GAME_FILES_READERS_NAME_SIZE] = "";
	char found_description[GAME_FILES_READERS_DESCRIPTION_SIZE] = "";
	struct game_files_readers_seen seen = { 0 };
	int found = 0, listed = 0, count = 0;

	if (name && name_size)
		name[0] = 0;
	if (description && description_size)
		description[0] = 0;
	if (!playlist || !game_files_readers_version(data, size) || !take(&json, '{'))
		return 0;
	do
	{
		if (!json_string(&json, key, sizeof(key)) || !take(&json, ':'))
			return 0;
		if (strcmp(key, "playlists"))
		{
			if (!json_skip(&json, 1))
				return 0;
			continue;
		}
		if (listed++ || !take(&json, '['))
			return 0;
		if (take(&json, ']'))
			continue;
		do
		{
			char id[GAME_FILES_READERS_ID_SIZE] = "", one_name[GAME_FILES_READERS_NAME_SIZE] = "";
			char one_description[GAME_FILES_READERS_DESCRIPTION_SIZE] = "";

			if (++count > GAME_FILES_READERS_PLAYLISTS_MOST || !take(&json, '{'))
				return 0;
			do
			{
				if (!json_string(&json, key, sizeof(key)) || !take(&json, ':'))
					return 0;
				if (!strcmp(key, "id"))
				{
					if (id[0] || !game_files_readers_id(&json, id))
						return 0;
				}
				else if (!strcmp(key, "name"))
				{
					if (!game_files_readers_text(&json, one_name, sizeof(one_name)) || !one_name[0])
						return 0;
				}
				else if (!strcmp(key, "description"))
				{
					if (!game_files_readers_text(&json, one_description, sizeof(one_description)))
						return 0;
				}
				else if (!json_skip(&json, 2))
					return 0;
			} while (take(&json, ','));
			if (!take(&json, '}') || !id[0] || !one_name[0] || !game_files_readers_once(&seen, id))
				return 0;
			if (!strcmp(id, playlist))
			{
				found = 1;
				memcpy(found_name, one_name, sizeof(found_name));
				memcpy(found_description, one_description, sizeof(found_description));
			}
		} while (take(&json, ','));
		if (!take(&json, ']'))
			return 0;
	} while (take(&json, ','));
	if (!take(&json, '}') || !found)
		return 0;
	if (name && name_size)
	{
		strncpy(name, found_name, name_size - 1);
		name[name_size - 1] = 0;
	}
	if (description && description_size)
	{
		strncpy(description, found_description, description_size - 1);
		description[description_size - 1] = 0;
	}
	return 1;
}

/* ---------- game_sets.json

	{"version": 1,
	 "game_sets": [{"id": "<game set ID>",
	                "entries": [{"map": "<map>", "variant": "<game variant>",
	                             "weight": 1}, ...]}, ...]}

What a playlist plays, by game set ID: maps by their file names (no
extension) and game variants by name, each entry's weight from 1 to 1000
(1 when left out). Never a map's or a variant's bytes: a player plays what
they have. */

static inline int game_files_readers_entry(struct json *json, struct game_files_game_set_entry *entry)
{
	char key[GAME_FILES_READERS_SETTING_SIZE];
	int weight_seen = 0;

	memset(entry, 0, sizeof(*entry));
	entry->weight = 1;
	if (!take(json, '{'))
		return 0;
	do
	{
		if (!json_string(json, key, sizeof(key)) || !take(json, ':'))
			return 0;
		if (!strcmp(key, "map"))
		{
			if (entry->map[0] || !game_files_readers_text(json, entry->map, sizeof(entry->map)) || !entry->map[0])
				return 0;
		}
		else if (!strcmp(key, "variant"))
		{
			if (entry->variant[0] || !game_files_readers_text(json, entry->variant, sizeof(entry->variant)) ||
				!entry->variant[0])
			{
				return 0;
			}
		}
		else if (!strcmp(key, "weight"))
		{
			long long weight;

			if (weight_seen++ || !json_integer(json, 1, GAME_FILES_READERS_WEIGHT_MOST, &weight))
				return 0;
			entry->weight = (int)weight;
		}
		else if (!json_skip(json, 3))
			return 0;
	} while (take(json, ','));
	return take(json, '}') && entry->map[0] && entry->variant[0];
}

/* the game set of that ID into set: 1 when the file read and has it, else
0 (set empty) */
static inline int game_files_game_set(const char *data, size_t size, const char *id,
	struct game_files_game_set *set)
{
	struct json json = { data, data + size };
	char key[GAME_FILES_READERS_SETTING_SIZE];
	struct game_files_game_set one, found_set;
	struct game_files_readers_seen seen = { 0 };
	int found = 0, listed = 0, count = 0;

	if (set)
		memset(set, 0, sizeof(*set));
	if (!id || !set || !game_files_readers_version(data, size) || !take(&json, '{'))
		return 0;
	do
	{
		if (!json_string(&json, key, sizeof(key)) || !take(&json, ':'))
			return 0;
		if (strcmp(key, "game_sets"))
		{
			if (!json_skip(&json, 1))
				return 0;
			continue;
		}
		if (listed++ || !take(&json, '['))
			return 0;
		if (take(&json, ']'))
			continue;
		do
		{
			int entries_seen = 0;

			memset(&one, 0, sizeof(one));
			if (++count > GAME_FILES_READERS_GAME_SETS_MOST || !take(&json, '{'))
				return 0;
			do
			{
				if (!json_string(&json, key, sizeof(key)) || !take(&json, ':'))
					return 0;
				if (!strcmp(key, "id"))
				{
					if (one.id[0] || !game_files_readers_id(&json, one.id))
						return 0;
				}
				else if (!strcmp(key, "entries"))
				{
					if (entries_seen++ || !take(&json, '['))
						return 0;
					do
					{
						if (one.count >= GAME_FILES_READERS_ENTRIES_MOST ||
							!game_files_readers_entry(&json, &one.entries[one.count]))
						{
							return 0;
						}
						one.count++;
					} while (take(&json, ','));
					if (!take(&json, ']'))
						return 0;
				}
				else if (!json_skip(&json, 2))
					return 0;
			} while (take(&json, ','));
			if (!take(&json, '}') || !one.id[0] || !one.count || !game_files_readers_once(&seen, one.id))
				return 0;
			if (!strcmp(one.id, id))
			{
				found = 1;
				found_set = one;
			}
		} while (take(&json, ','));
		if (!take(&json, ']'))
			return 0;
	} while (take(&json, ','));
	if (!take(&json, '}') || !found)
		return 0;
	*set = found_set;
	return 1;
}

/* ---------- ban_texts.json

	{"version": 1, "texts": {"<reason number>": "<text>", ...}}

What a title shows when the network keeps a player out, by the reason
number a ban carries (1 to 65535). */

/* reason's text into text: 1 when the file read and has it, else 0 ("") */
static inline int game_files_ban_text(const char *data, size_t size, long long reason, char *text, size_t text_size)
{
	struct json json = { data, data + size };
	char key[GAME_FILES_READERS_SETTING_SIZE], one[GAME_FILES_READERS_BAN_TEXT_SIZE],
		found_text[GAME_FILES_READERS_BAN_TEXT_SIZE] = "";
	unsigned short reasons[GAME_FILES_READERS_BAN_TEXTS_MOST];
	int found = 0, listed = 0, count = 0;

	if (text && text_size)
		text[0] = 0;
	if (!text || !text_size || !game_files_readers_version(data, size) || !take(&json, '{'))
		return 0;
	do
	{
		if (!json_string(&json, key, sizeof(key)) || !take(&json, ':'))
			return 0;
		if (strcmp(key, "texts"))
		{
			if (!json_skip(&json, 1))
				return 0;
			continue;
		}
		if (listed++ || !take(&json, '{'))
			return 0;
		if (take(&json, '}'))
			continue;
		do
		{
			struct json number;
			long long value;
			int index;

			if (++count > GAME_FILES_READERS_BAN_TEXTS_MOST || !json_string(&json, key, sizeof(key)) ||
				!take(&json, ':') || !game_files_readers_text(&json, one, sizeof(one)) || !one[0])
			{
				return 0;
			}
			number.at = key;
			number.end = key + strlen(key);
			if (!json_integer(&number, 1, GAME_FILES_READERS_REASON_MOST, &value) || number.at != number.end)
				return 0;
			/* (a reason twice: the file doesn't read) */
			for (index = 0; index < count - 1; index++)
			{
				if (reasons[index] == value)
					return 0;
			}
			reasons[count - 1] = (unsigned short)value;
			if (value == reason)
			{
				found = 1;
				memcpy(found_text, one, sizeof(found_text));
			}
		} while (take(&json, ','));
		if (!take(&json, '}'))
			return 0;
	} while (take(&json, ','));
	if (!take(&json, '}') || !found)
		return 0;
	strncpy(text, found_text, text_size - 1);
	text[text_size - 1] = 0;
	return 1;
}

#endif
