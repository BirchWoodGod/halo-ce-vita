/*
FILM_RULES_TEST.C

The film file's rules (port/linux/game/film_rules.h), for
tools/test_film_rules.py: each command prints what it checked.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "film_rules.h"

static unsigned long random_state = 12345;

static unsigned char next_byte(void)
{
	random_state = random_state * 1103515245UL + 12345UL;
	return (unsigned char)(random_state >> 16);
}

/* a game of players over ticks: each player's action changes now and then,
some groups often (the aim), some rarely; players come and go. Encoded,
then decoded, every tick must come back whole. Prints the bytes it took */
static int round_trip(int players, int ticks)
{
	static unsigned char film[1 << 24];
	static struct film_actions writer, reader;
	static unsigned char actions[FILM_MAXIMUM_PLAYERS][FILM_ACTION_SIZE];
	static unsigned char expected[1 << 14][FILM_MAXIMUM_PLAYERS][FILM_ACTION_SIZE];
	static int expected_count[1 << 14];
	static unsigned char expected_players[1 << 14][FILM_MAXIMUM_PLAYERS];
	unsigned char present[FILM_MAXIMUM_PLAYERS];
	unsigned long size = 0, offset = 0;
	int tick, index, count = players;

	if (ticks > (1 << 14))
		return 1;
	film_actions_reset(&writer);
	film_actions_reset(&reader);
	memset(actions, 0, sizeof(actions));
	for (index = 0; index < count; index++)
		present[index] = (unsigned char)(index * 3 % FILM_MAXIMUM_PLAYERS);
	for (tick = 0; tick < ticks; tick++)
	{
		unsigned char packed[FILM_MAXIMUM_PLAYERS * FILM_ACTION_SIZE];
		int length;

		/* (one leaves, then comes back, now and then) */
		if (players > 1 && tick % 97 == 50)
			count = players - 1;
		else if (tick % 97 == 80)
			count = players;
		for (index = 0; index < count; index++)
		{
			unsigned char *action = actions[present[index]];

			/* (the aim most ticks, the sticks often, buttons now and then) */
			if (next_byte() < 200)
				action[4 + next_byte() % 8] = next_byte();
			if (next_byte() < 60)
				action[12 + next_byte() % 8] = next_byte();
			if (next_byte() < 20)
				action[next_byte() % 4] ^= (unsigned char)(1 << (next_byte() % 8));
			if (next_byte() < 5)
				action[20 + next_byte() % 12] = next_byte();
			memcpy(packed + index * FILM_ACTION_SIZE, action, FILM_ACTION_SIZE);
			memcpy(expected[tick][index], action, FILM_ACTION_SIZE);
		}
		expected_count[tick] = count;
		memcpy(expected_players[tick], present, (size_t)count);
		length = film_tick_encode(&writer, tick % 2 == 0, count, present, packed, tick % 30 == 0,
			0x0123456789abcdefULL ^ (unsigned long long)tick, film + size);
		if (length < 1 || length > FILM_TICK_MOST)
			return 2;
		size += (unsigned long)length;
	}
	for (tick = 0; tick < ticks; tick++)
	{
		struct film_tick read;
		int length = film_tick_decode(&reader, film + offset, size - offset, &read);

		if (length < 1)
			return 3;
		offset += (unsigned long)length;
		if (!!(read.flags & FILM_TICK_DEQUEUED) != (tick % 2 == 0) || !!(read.flags & FILM_TICK_HASH) !=
			(tick % 30 == 0))
		{
			return 4;
		}
		if ((read.flags & FILM_TICK_HASH) && read.hash != (0x0123456789abcdefULL ^ (unsigned long long)tick))
			return 5;
		if (read.count != expected_count[tick] || memcmp(read.players, expected_players[tick], (size_t)read.count))
			return 6;
		for (index = 0; index < read.count; index++)
		{
			if (memcmp(read.actions[index], expected[tick][index], FILM_ACTION_SIZE))
				return 7;
		}
	}
	if (offset != size)
		return 8;
	printf("%lu\n", size);
	return 0;
}

/* every cut of a short film is refused or read short, never read past */
static int cut_short(void)
{
	unsigned char film[4096], packed[4 * FILM_ACTION_SIZE], players[4] = { 0, 1, 2, 3 };
	struct film_actions writer, reader;
	struct film_tick read;
	int length, cut, refused = 0;

	film_actions_reset(&writer);
	memset(packed, 0x5a, sizeof(packed));
	length = film_tick_encode(&writer, 1, 4, players, packed, 1, 42, film);
	for (cut = 0; cut < length; cut++)
	{
		film_actions_reset(&reader);
		if (film_tick_decode(&reader, film, (unsigned long)cut, &read) < 0)
			refused++;
	}
	film_actions_reset(&reader);
	if (film_tick_decode(&reader, film, (unsigned long)length, &read) != length)
		return 1;
	printf("%d %d\n", length, refused);
	return 0;
}

static int bad_player(void)
{
	unsigned char film[FILM_TICK_MOST], packed[FILM_ACTION_SIZE] = { 0 }, players[1] = { FILM_MAXIMUM_PLAYERS };
	struct film_actions writer;

	film_actions_reset(&writer);
	printf("%d\n", film_tick_encode(&writer, 1, 1, players, packed, 0, 0, film));
	return 0;
}

/* a preamble and three chunks, the last cut short */
static int chunks(void)
{
	unsigned char film[256];
	unsigned long size = FILM_PREAMBLE_SIZE, offset = FILM_PREAMBLE_SIZE, tag, length;
	unsigned char const *bytes;
	int result;

	film_preamble(film);
	if (!film_preamble_valid(film, sizeof(film)))
		return 1;
	film_chunk_header(film + size, FILM_TAG_BUILD, 5);
	memcpy(film + size + 8, "0.9.3", 5);
	size += 13;
	film_chunk_header(film + size, FILM_TAG_INFO, 0);
	size += 8;
	film_chunk_header(film + size, FILM_TAG_TICKS, 100);
	size += 8 + 10;
	while ((result = film_chunk_next(film, size, &offset, &tag, &bytes, &length)) > 0)
		printf("%c%c%c%c %lu\n", (int)(tag & 0xff), (int)(tag >> 8 & 0xff), (int)(tag >> 16 & 0xff),
			(int)(tag >> 24 & 0xff), length);
	printf("end %d\n", result);
	film[0] = 'X';
	printf("valid %d\n", film_preamble_valid(film, sizeof(film)));
	return 0;
}

int main(int argc, char **argv)
{
	if (argc >= 4 && !strcmp(argv[1], "round"))
		return round_trip(atoi(argv[2]), atoi(argv[3]));
	if (argc >= 2 && !strcmp(argv[1], "cut"))
		return cut_short();
	if (argc >= 2 && !strcmp(argv[1], "bad"))
		return bad_player();
	if (argc >= 2 && !strcmp(argv[1], "chunks"))
		return chunks();
	if (argc >= 3 && !strcmp(argv[1], "name"))
	{
		char name[FILM_NAME_SIZE];

		film_name(name, 2026, 12, 29, 7, 5, 9, argv[2]);
		printf("%s %d\n", name, film_name_recorded(name));
		return 0;
	}
	if (argc >= 3 && !strcmp(argv[1], "recorded"))
	{
		printf("%d\n", film_name_recorded(argv[2]));
		return 0;
	}
	if (argc >= 4 && !strcmp(argv[1], "prune"))
	{
		printf("%d\n", film_prune_count(atoi(argv[2]), atoi(argv[3])));
		return 0;
	}
	return 9;
}
