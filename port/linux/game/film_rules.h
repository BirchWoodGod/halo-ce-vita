/*
FILM_RULES.H

A film's file (films.c records them): the start of a game and each tick's
player actions, as the original's film playback took them (the network
game it began from, then the update queue's actions: main.c's
playback_last_recording, game_connection's _game_connection_film_playback).

The file is a preamble and then chunks, each a tag, its size and its
bytes, so a reader skips what it doesn't know:

	"HFILM1\0\0", 0x01020304 (the writer's byte order), FILM_VERSION
	BILD  the build that made it, and the sizes it was made with
	INFO  the title, the kind of game, when, the seeds and the host's rules
	GAME  the network game it began from (up to its local data)
	MODE  the game modes layer's options
	TBLK  a block of ticks: its first tick, how many, then each tick
	END   how many ticks, why it ended, the last state hash

A tick is a flags byte (the queue had an update, the players changed, a
state hash follows), the players present when they changed (a count, then
each one's absolute index), the hash, then each present player's action as
it changed from that player's last: a byte of the groups that changed
(flags, facing, throttle, trigger, the weapon, grenade and zoom) and those
groups' bytes. A player standing still is one byte a tick.

An action is the game's player_action, 32 bytes (players.h asserts it),
kept as bytes: a film plays only on the build that made it.

Header only, no game dependency (tools/tests/film_rules_test.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef FILM_RULES_H
#define FILM_RULES_H

#include <string.h>

enum
{
	FILM_VERSION = 1,
	FILM_PREAMBLE_SIZE = 16,
	FILM_CHUNK_HEADER_SIZE = 8,
	/* the game's player_action */
	FILM_ACTION_SIZE = 32,
	FILM_ACTION_GROUPS = 5,
	/* the most players a film holds (the desktops' network game) */
	FILM_MAXIMUM_PLAYERS = 128,
	/* a tick's most bytes: flags, the players, the hash, every action whole */
	FILM_TICK_MOST = 1 + 1 + FILM_MAXIMUM_PLAYERS + 8 + FILM_MAXIMUM_PLAYERS * (1 + FILM_ACTION_SIZE),
	/* a recorded film's name: film-YYYYMMDD-HHMMSS-<map>.film */
	FILM_MAP_NAME_MOST = 32,
	FILM_NAME_SIZE = 64,
};

/* a tick's flags */
enum
{
	FILM_TICK_DEQUEUED = 1 << 0,
	FILM_TICK_PLAYERS = 1 << 1,
	FILM_TICK_HASH = 1 << 2,
	FILM_TICK_FLAGS = FILM_TICK_DEQUEUED | FILM_TICK_PLAYERS | FILM_TICK_HASH,
};

/* INFO's title and kind */
enum
{
	FILM_TITLE_HALO1 = 1,
	FILM_TITLE_HALO2 = 2,
};

enum
{
	/* a game this machine ran alone (split screen, bots) */
	FILM_KIND_LOCAL = 1,
	/* the host's game, with what it took from its clients */
	FILM_KIND_HOST,
};

/* INFO's set of files (Halo 2's: a film plays only on the same files) */
enum
{
	FILM_FILE_SET_NONE = 0,
	FILM_FILE_SET_XBOX,
	FILM_FILE_SET_MCC,
};

/* END's reasons */
enum
{
	FILM_END_GAME_OVER = 1,
	FILM_END_LEFT,
	FILM_END_TOO_LONG,
	/* another machine joined: what it sends the host isn't in a local film */
	FILM_END_JOINED,
};

#define FILM_TAG(a, b, c, d) \
	((unsigned long)(unsigned char)(a) | ((unsigned long)(unsigned char)(b) << 8) | \
	((unsigned long)(unsigned char)(c) << 16) | ((unsigned long)(unsigned char)(d) << 24))
#define FILM_TAG_BUILD FILM_TAG('B', 'I', 'L', 'D')
#define FILM_TAG_INFO FILM_TAG('I', 'N', 'F', 'O')
#define FILM_TAG_GAME FILM_TAG('G', 'A', 'M', 'E')
#define FILM_TAG_MODE FILM_TAG('M', 'O', 'D', 'E')
#define FILM_TAG_TICKS FILM_TAG('T', 'B', 'L', 'K')
#define FILM_TAG_END FILM_TAG('E', 'N', 'D', ' ')

/* an action's groups: their first bytes, and the end */
static const unsigned char film_action_group_offsets[FILM_ACTION_GROUPS + 1] = { 0, 4, 12, 20, 24, 32 };

/* the players' actions as the last tick left them, the writer's and the
reader's alike */
struct film_actions
{
	int count;
	unsigned char players[FILM_MAXIMUM_PLAYERS];
	unsigned char last[FILM_MAXIMUM_PLAYERS][FILM_ACTION_SIZE];
};

/* a tick, read */
struct film_tick
{
	int flags;
	unsigned long long hash;
	int count;
	unsigned char players[FILM_MAXIMUM_PLAYERS];
	unsigned char actions[FILM_MAXIMUM_PLAYERS][FILM_ACTION_SIZE];
};

/* ---------- numbers in the file (little-endian) */

static void film_put32(unsigned char *out, unsigned long value)
{
	out[0] = (unsigned char)value;
	out[1] = (unsigned char)(value >> 8);
	out[2] = (unsigned char)(value >> 16);
	out[3] = (unsigned char)(value >> 24);
}

static unsigned long film_get32(unsigned char const *in)
{
	return (unsigned long)in[0] | ((unsigned long)in[1] << 8) | ((unsigned long)in[2] << 16) |
		((unsigned long)in[3] << 24);
}

static void film_put64(unsigned char *out, unsigned long long value)
{
	film_put32(out, (unsigned long)(value & 0xffffffffUL));
	film_put32(out + 4, (unsigned long)(value >> 32));
}

static unsigned long long film_get64(unsigned char const *in)
{
	return (unsigned long long)film_get32(in) | ((unsigned long long)film_get32(in + 4) << 32);
}

/* ---------- the preamble and the chunks */

/* the preamble, FILM_PREAMBLE_SIZE bytes; the byte order marker is the
writer's own (an int's bytes as they lie) */
static void film_preamble(unsigned char *out)
{
	unsigned int native = 0x01020304U;

	memcpy(out, "HFILM1\0\0", 8);
	memcpy(out + 8, &native, 4);
	film_put32(out + 12, FILM_VERSION);
}

/* whether the preamble is a film this machine reads: its version, and the
byte order of its actions this machine's */
static int film_preamble_valid(unsigned char const *in, unsigned long size)
{
	unsigned int native = 0x01020304U, marker;

	if (size < FILM_PREAMBLE_SIZE || memcmp(in, "HFILM1\0\0", 8))
		return 0;
	memcpy(&marker, in + 8, 4);
	return marker == native && film_get32(in + 12) == FILM_VERSION;
}

static void film_chunk_header(unsigned char *out, unsigned long tag, unsigned long size)
{
	film_put32(out, tag);
	film_put32(out + 4, size);
}

/* the chunk at *offset in a film's bytes (past the preamble): its tag, its
bytes and their size, and *offset moved past it. 1, 0 at the end, -1 for a
chunk cut short (a film whose recording stopped mid-write: what came
before it still plays) */
static int film_chunk_next(unsigned char const *film, unsigned long size, unsigned long *offset,
	unsigned long *tag, unsigned char const **bytes, unsigned long *bytes_size)
{
	unsigned long length;

	if (*offset >= size)
		return 0;
	if (size - *offset < FILM_CHUNK_HEADER_SIZE)
		return -1;
	*tag = film_get32(film + *offset);
	length = film_get32(film + *offset + 4);
	if (length > size - *offset - FILM_CHUNK_HEADER_SIZE)
		return -1;
	*bytes = film + *offset + FILM_CHUNK_HEADER_SIZE;
	*bytes_size = length;
	*offset += FILM_CHUNK_HEADER_SIZE + length;
	return 1;
}

/* ---------- actions */

/* action written as it changed from last (FILM_ACTION_SIZE bytes each):
the changed groups' byte, then their bytes; last becomes action. Returns
the bytes written (1 to 1 + FILM_ACTION_SIZE) */
static int film_action_encode(unsigned char *last, unsigned char const *action, unsigned char *out)
{
	int group, size = 1;

	out[0] = 0;
	for (group = 0; group < FILM_ACTION_GROUPS; group++)
	{
		int first = film_action_group_offsets[group];
		int length = film_action_group_offsets[group + 1] - first;

		if (memcmp(last + first, action + first, (size_t)length))
		{
			out[0] |= (unsigned char)(1 << group);
			memcpy(out + size, action + first, (size_t)length);
			size += length;
		}
	}
	memcpy(last, action, FILM_ACTION_SIZE);
	return size;
}

/* an action read from in (size bytes left) over last, which becomes it.
The bytes read, or -1 for a short or bad one */
static int film_action_decode(unsigned char *last, unsigned char const *in, unsigned long size)
{
	int group, used = 1;

	if (size < 1 || in[0] >> FILM_ACTION_GROUPS)
		return -1;
	for (group = 0; group < FILM_ACTION_GROUPS; group++)
	{
		int first = film_action_group_offsets[group];
		int length = film_action_group_offsets[group + 1] - first;

		if (!(in[0] & (1 << group)))
			continue;
		if ((unsigned long)(used + length) > size)
			return -1;
		memcpy(last + first, in + used, (size_t)length);
		used += length;
	}
	return used;
}

/* ---------- ticks */

static void film_actions_reset(struct film_actions *actions)
{
	memset(actions, 0, sizeof(*actions));
}

/* a tick written to out (FILM_TICK_MOST bytes at most): whether the queue
had an update, the players with actions (count of them, by absolute index,
each below FILM_MAXIMUM_PLAYERS) and theirs (FILM_ACTION_SIZE bytes each),
and a state hash when has_hash. The bytes written, or -1 for a bad player */
static int film_tick_encode(struct film_actions *state, int dequeued, int count, unsigned char const *players,
	unsigned char const *actions, int has_hash, unsigned long long hash, unsigned char *out)
{
	int index, size = 1, changed;

	if (count < 0 || count > FILM_MAXIMUM_PLAYERS)
		return -1;
	for (index = 0; index < count; index++)
	{
		if (players[index] >= FILM_MAXIMUM_PLAYERS)
			return -1;
	}
	changed = count != state->count || memcmp(players, state->players, (size_t)count);
	out[0] = (unsigned char)((dequeued ? FILM_TICK_DEQUEUED : 0) | (changed ? FILM_TICK_PLAYERS : 0) |
		(has_hash ? FILM_TICK_HASH : 0));
	if (changed)
	{
		out[size++] = (unsigned char)(count == FILM_MAXIMUM_PLAYERS ? 0 : count);
		memcpy(out + size, players, (size_t)count);
		size += count;
		state->count = count;
		memcpy(state->players, players, (size_t)count);
	}
	if (has_hash)
	{
		film_put64(out + size, hash);
		size += 8;
	}
	for (index = 0; index < count; index++)
		size += film_action_encode(state->last[players[index]], actions + index * FILM_ACTION_SIZE, out + size);
	return size;
}

/* a tick read from in (size bytes left) into tick, the players as the last
tick left them in state. The bytes read, or -1 for a short or bad one */
static int film_tick_decode(struct film_actions *state, unsigned char const *in, unsigned long size,
	struct film_tick *tick)
{
	unsigned long used = 1;
	int index;

	if (size < 1 || (in[0] & ~FILM_TICK_FLAGS))
		return -1;
	tick->flags = in[0];
	tick->hash = 0;
	if (in[0] & FILM_TICK_PLAYERS)
	{
		int count;

		if (used >= size)
			return -1;
		count = in[used] ? in[used] : FILM_MAXIMUM_PLAYERS;
		used++;
		if (size - used < (unsigned long)count)
			return -1;
		for (index = 0; index < count; index++)
		{
			if (in[used + index] >= FILM_MAXIMUM_PLAYERS)
				return -1;
		}
		state->count = count;
		memcpy(state->players, in + used, (size_t)count);
		used += (unsigned long)count;
	}
	if (in[0] & FILM_TICK_HASH)
	{
		if (size - used < 8)
			return -1;
		tick->hash = film_get64(in + used);
		used += 8;
	}
	tick->count = state->count;
	memcpy(tick->players, state->players, (size_t)state->count);
	for (index = 0; index < state->count; index++)
	{
		unsigned char *last = state->last[state->players[index]];
		int length = film_action_decode(last, in + used, size - used);

		if (length < 0)
			return -1;
		memcpy(tick->actions[index], last, FILM_ACTION_SIZE);
		used += (unsigned long)length;
	}
	return (int)used;
}

/* ---------- names */

/* a recorded film's name: film-YYYYMMDD-HHMMSS-<map>.film, the map's file
name (past its last folder) in lower case letters, digits, '-' and '_'
(others '_'), at most FILM_MAP_NAME_MOST of them. out: FILM_NAME_SIZE */
static void film_name(char *out, int year, int month, int day, int hour, int minute, int second,
	char const *map)
{
	char const *base = map ? map : "";
	char clean[FILM_MAP_NAME_MOST + 1];
	int length = 0;
	char const *c;

	for (c = base; *c; c++)
	{
		if (*c == '\\' || *c == '/')
			base = c + 1;
	}
	for (c = base; *c && length < FILM_MAP_NAME_MOST; c++)
	{
		char ch = *c;

		if (ch >= 'A' && ch <= 'Z')
			ch = (char)(ch - 'A' + 'a');
		if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_'))
			ch = '_';
		clean[length++] = ch;
	}
	clean[length] = 0;
	if (!length)
	{
		memcpy(clean, "game", 5);
		length = 4;
	}
	/* (each part bounded: the name always fits) */
	year = year < 0 ? 0 : year % 10000;
	month = month < 0 ? 0 : month % 100;
	day = day < 0 ? 0 : day % 100;
	hour = hour < 0 ? 0 : hour % 100;
	minute = minute < 0 ? 0 : minute % 100;
	second = second < 0 ? 0 : second % 100;
	{
		char digits[16];
		int n = 0, part, value[6];
		static const int widths[6] = { 4, 2, 2, 2, 2, 2 };
		int i;

		value[0] = year;
		value[1] = month;
		value[2] = day;
		value[3] = hour;
		value[4] = minute;
		value[5] = second;
		for (part = 0; part < 6; part++)
		{
			for (i = widths[part] - 1; i >= 0; i--)
			{
				int v = value[part], k;

				for (k = 0; k < i; k++)
					v /= 10;
				digits[n++] = (char)('0' + v % 10);
			}
			if (part == 2)
				digits[n++] = '-';
		}
		digits[n] = 0;
		memcpy(out, "film-", 5);
		memcpy(out + 5, digits, (size_t)n);
		out[5 + n] = '-';
		memcpy(out + 6 + n, clean, (size_t)length);
		memcpy(out + 6 + n + length, ".film", 6);
	}
}

/* whether name is one the recorder made (film-<8 digits>-<6 digits>-...
.film): only those are ever deleted to keep the newest */
static int film_name_recorded(char const *name)
{
	size_t length = strlen(name);
	int index;

	if (length < 5 + 15 + 1 + 1 + 5 || memcmp(name, "film-", 5) || strcmp(name + length - 5, ".film"))
		return 0;
	for (index = 0; index < 15; index++)
	{
		char ch = name[5 + index];

		if (index == 8 ? ch != '-' : !(ch >= '0' && ch <= '9'))
			return 0;
	}
	return name[20] == '-';
}

/* of count recorded films, how many of the oldest go to keep the newest
keep (keep below 1: one) */
static int film_prune_count(int count, int keep)
{
	if (keep < 1)
		keep = 1;
	return count > keep ? count - keep : 0;
}

#endif
