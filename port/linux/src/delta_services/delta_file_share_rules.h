/*
DELTA_FILE_SHARE_RULES.H

Service 13, file share (delta_file_share.h): the rules a file follows
before the game asks the site to keep it, the same as the site's own
(/v2/fileshare, docs: "File Share"), so a refusal is rare and the menus
can say why before anything is sent. Halo 3's File Share is the original
(online_files.cpp: slots and a quota per profile, one list for every
kind).

- A profile has 24 slots (48 with Pro) and 100 MB, for every title
  together.
- Each title shares its own kinds: Halo 1 its Forge layouts, game types
  and screenshots; Halo 2 its game types and screenshots (a Delta extra:
  Halo 2 had no File Share); Halo 3 and ODST every kind. Films and clips
  come for Halo 1 with its recorder.
- Each kind has a largest size; a name is 1 to 32 characters (runs of
  spaces made one), a map's name 0 to 48 of a-z, 0-9, space, _ . and -.
- A screenshot's share name comes from its file's (capture.c's
  <map>_<YYYY-MM-DD_HH-MM-SS>.png): "<map> <YYYY-MM-DD>", and its map.

Header only, no game dependency (tools/test_delta_file_share_rules.py).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_FILE_SHARE_RULES_H
#define DELTA_FILE_SHARE_RULES_H

#include <stdio.h>
#include <string.h>

#include "delta_file_share.h"

enum
{
	DELTA_FILE_SHARE_SLOTS = 24,
	DELTA_FILE_SHARE_PRO_SLOTS = 48,
	/* a share's name and its map's, their longest */
	DELTA_FILE_SHARE_NAME_MOST = 32,
	DELTA_FILE_SHARE_MAP_MOST = 48,
	/* Halo 1's and Halo 2's saved game types, their largest */
	DELTA_FILE_SHARE_BINARY_GAME_TYPE_MOST = 16 * 1024,
};

#define DELTA_FILE_SHARE_BYTES (100LL * 1024 * 1024)

/* what a share comes to before it is asked for */
enum
{
	DELTA_FILE_SHARE_CAN = 0,
	/* not a kind this title shares (yet) */
	DELTA_FILE_SHARE_NOT_THIS_GAME,
	/* larger than the kind's largest, or empty */
	DELTA_FILE_SHARE_TOO_LARGE,
	DELTA_FILE_SHARE_NO_SLOT,
	DELTA_FILE_SHARE_NO_SPACE,
	DELTA_FILE_SHARE_NO_NAME,
};

/* a profile's slots and space (pro: the Pro role) */
static inline void delta_file_share_limits(int pro, struct delta_file_share *share)
{
	share->slots = pro ? DELTA_FILE_SHARE_PRO_SLOTS : DELTA_FILE_SHARE_SLOTS;
	share->used = 0;
	share->quota_bytes = DELTA_FILE_SHARE_BYTES;
}

/* a kind's word on the site ("screenshot"), NULL for none */
static inline const char *delta_file_share_kind_word(int kind)
{
	switch (kind)
	{
	case DELTA_FILE_FILM: return "film";
	case DELTA_FILE_CLIP: return "clip";
	case DELTA_FILE_SCREENSHOT: return "screenshot";
	case DELTA_FILE_GAME_VARIANT: return "gametype";
	/* (a map variant and a Forge layout are both the site's map) */
	case DELTA_FILE_MAP_VARIANT:
	case DELTA_FILE_FORGE_LAYOUT: return "map";
	}
	return NULL;
}

/* a kind as a player reads it */
static inline const char *delta_file_share_kind_name(int kind)
{
	switch (kind)
	{
	case DELTA_FILE_FILM: return "Film";
	case DELTA_FILE_CLIP: return "Clip";
	case DELTA_FILE_SCREENSHOT: return "Screenshot";
	case DELTA_FILE_GAME_VARIANT: return "Game type";
	case DELTA_FILE_MAP_VARIANT: return "Map";
	case DELTA_FILE_FORGE_LAYOUT: return "Forge map";
	}
	return "";
}

/* a kind from the site's word, 0 for none */
static inline int delta_file_share_kind_of(const char *word)
{
	if (!word)
		return 0;
	if (!strcmp(word, "film"))
		return DELTA_FILE_FILM;
	if (!strcmp(word, "clip"))
		return DELTA_FILE_CLIP;
	if (!strcmp(word, "screenshot"))
		return DELTA_FILE_SCREENSHOT;
	if (!strcmp(word, "gametype"))
		return DELTA_FILE_GAME_VARIANT;
	if (!strcmp(word, "map"))
		return DELTA_FILE_MAP_VARIANT;
	return 0;
}

/* a kind's largest file, in bytes */
static inline long long delta_file_share_kind_most(int kind)
{
	switch (kind)
	{
	case DELTA_FILE_SCREENSHOT: return 2LL * 1024 * 1024;
	case DELTA_FILE_FILM:
	case DELTA_FILE_CLIP: return 8LL * 1024 * 1024;
	case DELTA_FILE_MAP_VARIANT:
	case DELTA_FILE_FORGE_LAYOUT: return 512LL * 1024;
	case DELTA_FILE_GAME_VARIANT: return 64LL * 1024;
	}
	return 0;
}

/* whether a title shares a kind (title by its Delta number: 1 Halo 1, 2
Halo 2, 3 Halo 3, 6 ODST, as titles.h numbers them) */
static inline int delta_file_share_title_kind(int title, int kind)
{
	switch (title)
	{
	case 1:
		return kind == DELTA_FILE_SCREENSHOT || kind == DELTA_FILE_GAME_VARIANT || kind == DELTA_FILE_FORGE_LAYOUT;
	case 2:
		return kind == DELTA_FILE_SCREENSHOT || kind == DELTA_FILE_GAME_VARIANT;
	case 3:
	case 6:
		return delta_file_share_kind_word(kind) != NULL;
	}
	return 0;
}

/* a share's name cleaned as the site keeps it: runs of white space made
one, none at either end, at most 32 characters (cut at a whole UTF-8
character); its length */
static inline int delta_file_share_name_clean(const char *name, char *out, int size)
{
	int length = 0, characters = 0, space = 0;
	const unsigned char *at = (const unsigned char *)(name ? name : "");

	if (!out || size <= 0)
		return 0;
	out[0] = 0;
	while (*at)
	{
		int bytes = *at < 0x80 ? 1 : (*at & 0xE0) == 0xC0 ? 2 : (*at & 0xF0) == 0xE0 ? 3 : (*at & 0xF8) == 0xF0 ? 4 : 1;
		int k;

		if (*at == ' ' || *at == '\t' || *at == '\n' || *at == '\r')
		{
			space = length > 0;
			at++;
			continue;
		}
		if (*at < 0x20 || *at == 0x7F)
		{
			at++;
			continue;
		}
		for (k = 1; k < bytes; k++)
		{
			if ((at[k] & 0xC0) != 0x80)
				break;
		}
		if (k < bytes)
		{
			at++;
			continue;
		}
		if (characters + space + 1 > DELTA_FILE_SHARE_NAME_MOST || length + space + bytes >= size)
			break;
		if (space)
		{
			out[length++] = ' ';
			characters++;
			space = 0;
		}
		memcpy(out + length, at, (size_t)bytes);
		length += bytes;
		characters++;
		at += bytes;
	}
	out[length] = 0;
	return length;
}

/* whether a map's name is one the site takes (empty: none) */
static inline int delta_file_share_map_valid(const char *map)
{
	size_t k, length;

	if (!map)
		return 0;
	length = strlen(map);
	if (length > DELTA_FILE_SHARE_MAP_MOST)
		return 0;
	for (k = 0; k < length; k++)
	{
		char c = map[k];

		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ' || c == '_' || c == '.' || c == '-'))
			return 0;
	}
	return 1;
}

/* whether a file can be shared: DELTA_FILE_SHARE_CAN, else why not */
static inline int delta_file_share_check(const struct delta_file_share *share, long long bytes_used, int title,
	int kind, long long size, const char *name)
{
	char clean[4 * DELTA_FILE_SHARE_NAME_MOST + 1];

	if (!delta_file_share_title_kind(title, kind))
		return DELTA_FILE_SHARE_NOT_THIS_GAME;
	if (size <= 0 || size > delta_file_share_kind_most(kind) ||
		((title == 1 || title == 2) && kind == DELTA_FILE_GAME_VARIANT && size > DELTA_FILE_SHARE_BINARY_GAME_TYPE_MOST))
	{
		return DELTA_FILE_SHARE_TOO_LARGE;
	}
	if (!delta_file_share_name_clean(name, clean, (int)sizeof(clean)))
		return DELTA_FILE_SHARE_NO_NAME;
	if (share->used >= share->slots)
		return DELTA_FILE_SHARE_NO_SLOT;
	if (bytes_used + size > share->quota_bytes)
		return DELTA_FILE_SHARE_NO_SPACE;
	return DELTA_FILE_SHARE_CAN;
}

/* why not, as a player reads it ("" for one that can) */
static inline const char *delta_file_share_check_text(int result)
{
	switch (result)
	{
	case DELTA_FILE_SHARE_NOT_THIS_GAME: return "This game can't share that yet.";
	case DELTA_FILE_SHARE_TOO_LARGE: return "That file is too large to share.";
	case DELTA_FILE_SHARE_NO_SLOT: return "Every slot is in use. Delete a file first.";
	case DELTA_FILE_SHARE_NO_SPACE: return "That file won't fit in your space. Delete a file first.";
	case DELTA_FILE_SHARE_NO_NAME: return "Give it a name first.";
	}
	return "";
}

/* the slots and space line ("3 of 24 slots, 12.5 of 100 MB"): its length */
static inline int delta_file_share_usage_line(const struct delta_file_share *share, long long bytes_used, char *text,
	int size)
{
	double used = (double)bytes_used / (1024.0 * 1024.0), most = (double)share->quota_bytes / (1024.0 * 1024.0);
	int length;

	if (!text || size <= 0)
		return 0;
	/* (whole megabytes once past ten, else one place: never 0.0 for a
	file that is there) */
	if (bytes_used > 0 && used < 0.1)
		used = 0.1;
	length = snprintf(text, (size_t)size, used >= 10.0 || used == 0.0 ? "%d of %d slots, %.0f of %.0f MB" :
		"%d of %d slots, %.1f of %.0f MB", share->used, share->slots, used, most);
	return length < 0 ? 0 : length < size ? length : size - 1;
}

/* a screenshot's share name and map from its file's name (capture.c's
<map>_<YYYY-MM-DD_HH-MM-SS>.png, a folder before it or not): 1 with them
("bloodgulch 2026-12-29", "bloodgulch"), 0 for a name of another shape */
static inline int delta_file_share_screenshot_name(const char *file, char *name, int name_size, char *map,
	int map_size)
{
	const char *base, *slash, *date;
	size_t length, map_length, k;

	if (!file || !name || !map || name_size <= 0 || map_size <= 0)
		return 0;
	name[0] = map[0] = 0;
	base = file;
	if ((slash = strrchr(base, '/')) != NULL)
		base = slash + 1;
	if ((slash = strrchr(base, '\\')) != NULL)
		base = slash + 1;
	length = strlen(base);
	/* (_YYYY-MM-DD_HH-MM-SS.png: 24 characters after the map) */
	if (length < 25 || strcmp(base + length - 4, ".png"))
		return 0;
	date = base + length - 23;
	map_length = (size_t)(date - 1 - base);
	if (date[-1] != '_' || !map_length || map_length > DELTA_FILE_SHARE_MAP_MOST || (int)map_length >= map_size)
		return 0;
	for (k = 0; k < 19; k++)
	{
		char c = date[k];
		int digit = c >= '0' && c <= '9';

		if ((k == 4 || k == 7 || k == 13 || k == 16) ? c != '-' : k == 10 ? c != '_' : !digit)
			return 0;
	}
	for (k = 0; k < map_length; k++)
	{
		char c = base[k];

		map[k] = (char)(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
	}
	map[map_length] = 0;
	if (!delta_file_share_map_valid(map))
	{
		map[0] = 0;
		return 0;
	}
	snprintf(name, (size_t)name_size, "%.*s %.10s", (int)map_length, map, date);
	return 1;
}

#endif
