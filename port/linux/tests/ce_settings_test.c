/*
CE_SETTINGS_TEST.C

Tests of the clean-up of a Custom Edition server's game settings
(port/linux/src/ce_settings.c): the map must be the challenge's, the game
type one Custom Edition has, and every roster number comes out in range.
Run by tools/test_ce_client.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/ce_settings.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition) \
	do \
	{ \
		if (!(condition)) \
		{ \
			fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static void make(struct ce_game_settings *settings)
{
	memset(settings, 0, sizeof(*settings));
	strcpy(settings->name, "a server");
	strcpy(settings->map, "bloodgulch");
	strcpy(settings->variant_name, "Slayer");
	settings->engine = 2;
	settings->maximum_players = 16;
	settings->difficulty = 1;
	settings->player_count = 1;
	strcpy(settings->players[0].name, "One");
	settings->players[0].color = 3;
	settings->players[0].team = 1;
}

static void test_map(void)
{
	struct ce_game_settings settings;
	struct ce_settings_clean clean;

	make(&settings);
	CHECK(ce_settings_clean(&settings, "bloodgulch", &clean) == CE_SETTINGS_OK);
	CHECK(strcmp(clean.map, "bloodgulch") == 0);
	/* (another map than the challenge's, or a name the join wouldn't take) */
	CHECK(ce_settings_clean(&settings, "dangercanyon", &clean) == CE_SETTINGS_OTHER_MAP);
	strcpy(settings.map, "../bloodgulch");
	CHECK(ce_settings_clean(&settings, "../bloodgulch", &clean) == CE_SETTINGS_OTHER_MAP);
	strcpy(settings.map, "blood\\gulch");
	CHECK(ce_settings_clean(&settings, "blood\\gulch", &clean) == CE_SETTINGS_OTHER_MAP);
	CHECK(ce_settings_clean(&settings, "", &clean) == CE_SETTINGS_OTHER_MAP);
	CHECK(ce_settings_clean(&settings, NULL, &clean) == CE_SETTINGS_OTHER_MAP);
	/* (a settings map with no end) */
	make(&settings);
	memset(settings.map, 'a', sizeof(settings.map));
	CHECK(ce_settings_clean(&settings, "bloodgulch", &clean) == CE_SETTINGS_OTHER_MAP);
}

static void test_engine(void)
{
	struct ce_game_settings settings;
	struct ce_settings_clean clean;
	int engine;

	make(&settings);
	for (engine = -1; engine <= 7; engine++)
	{
		settings.engine = engine;
		CHECK((ce_settings_clean(&settings, "bloodgulch", &clean) == CE_SETTINGS_OK) == (engine >= 1 && engine <= 5));
	}
}

static void test_ranges(void)
{
	struct ce_game_settings settings;
	struct ce_settings_clean clean;

	make(&settings);
	settings.maximum_players = 255;
	settings.difficulty = 9;
	settings.player_count = 40;
	/* (slot 1: past every table) */
	strcpy(settings.players[1].name, "Two");
	settings.players[1].color = 40;
	settings.players[1].team = 99;
	settings.players[1].machine = 3;
	/* (slot 2: a machine past 15, and one negative: empty) */
	strcpy(settings.players[2].name, "Three");
	settings.players[2].machine = 200;
	strcpy(settings.players[3].name, "Four");
	settings.players[3].machine = -1;
	/* (slot 4: a name with control characters) */
	memcpy(settings.players[4].name, "F\x01ve\x7f", 6);
	settings.players[4].color = -2;
	settings.players[4].team = -1;
	CHECK(ce_settings_clean(&settings, "bloodgulch", &clean) == CE_SETTINGS_OK);
	CHECK(clean.maximum_players == 16 && clean.difficulty == 1);
	CHECK(clean.players[0].present && clean.players[0].color == 3 && clean.players[0].team == 1);
	CHECK(clean.players[1].present && clean.players[1].color == 0 && clean.players[1].team == 1 &&
		clean.players[1].machine == 3);
	CHECK(!clean.players[2].present && !clean.players[3].present);
	CHECK(clean.players[4].present && strcmp(clean.players[4].name, "F?ve?") == 0 && clean.players[4].color == 0 &&
		clean.players[4].team == 4);
	CHECK(clean.player_count == 5);
	settings.maximum_players = 0;
	CHECK(ce_settings_clean(&settings, "bloodgulch", &clean) == CE_SETTINGS_OK && clean.maximum_players == 1);
	/* (the friendly fire penalty and time limit in the game's 16 bits:
	never negative, at most 32767) */
	settings.universal[21] = 0xffffffffu;
	settings.universal[23] = 0xffffffffu;
	CHECK(ce_settings_clean(&settings, "bloodgulch", &clean) == CE_SETTINGS_OK &&
		clean.friendly_fire_penalty == 32767 && clean.time_limit == 32767);
	settings.universal[21] = 5 * 30;
	settings.universal[23] = 10 * 60 * 30;
	CHECK(ce_settings_clean(&settings, "bloodgulch", &clean) == CE_SETTINGS_OK &&
		clean.friendly_fire_penalty == 5 && clean.time_limit == 10);
	settings.universal[21] = 32768u * 30;
	settings.universal[23] = 0;
	CHECK(ce_settings_clean(&settings, "bloodgulch", &clean) == CE_SETTINGS_OK &&
		clean.friendly_fire_penalty == 32767 && clean.time_limit == 0);
}

/* a roster slot's player (machine) in settings, or none (machine -1) */
static void seat(struct ce_game_settings *settings, int slot, int machine)
{
	memset(&settings->players[slot], 0, sizeof(settings->players[slot]));
	if (machine >= 0)
	{
		snprintf(settings->players[slot].name, sizeof(settings->players[slot].name), "P%d", machine);
		settings->players[slot].machine = machine;
	}
	if (slot + 1 > settings->player_count)
		settings->player_count = slot + 1;
}

static void test_roster(void)
{
	struct ce_game_settings settings;
	struct ce_settings_clean before, after;
	struct ce_roster_change changes[CE_ROSTER_CHANGES];
	int count;

	make(&settings);
	settings.players[0].machine = 0;
	CHECK(ce_settings_clean(&settings, "bloodgulch", &before) == CE_SETTINGS_OK);
	/* (nothing changed: none) */
	CHECK(ce_settings_roster_changes(&before, &before, changes) == 0);
	/* (a late joiner at slot 1) */
	seat(&settings, 1, 3);
	CHECK(ce_settings_clean(&settings, "bloodgulch", &after) == CE_SETTINGS_OK);
	count = ce_settings_roster_changes(&before, &after, changes);
	CHECK(count == 1 && changes[0].slot == 1 && changes[0].change == CE_ROSTER_JOINED);
	/* (and gone again) */
	count = ce_settings_roster_changes(&after, &before, changes);
	CHECK(count == 1 && changes[0].slot == 1 && changes[0].change == CE_ROSTER_LEFT);
	/* (a team or color changed: the same player) */
	before = after;
	settings.players[1].team = 1;
	settings.players[1].color = 5;
	CHECK(ce_settings_clean(&settings, "bloodgulch", &after) == CE_SETTINGS_OK);
	CHECK(ce_settings_roster_changes(&before, &after, changes) == 0);
	/* (another name on the same machine: a newcomer given the machine
	number of one who left, in one update) */
	strcpy(settings.players[1].name, "Newcomer");
	CHECK(ce_settings_clean(&settings, "bloodgulch", &after) == CE_SETTINGS_OK);
	count = ce_settings_roster_changes(&before, &after, changes);
	CHECK(count == 2 && changes[0].change == CE_ROSTER_LEFT && changes[1].change == CE_ROSTER_JOINED &&
		changes[0].slot == 1 && changes[1].slot == 1);
	before = after;
	/* (the count is how many, not the last slot: a gap at slot 0, two
	players after it, counted 2) */
	{
		struct ce_game_settings gap = settings;
		struct ce_settings_clean read;

		memset(&gap.players[0], 0, sizeof(gap.players[0]));
		seat(&gap, 3, 7);
		gap.player_count = 2;
		CHECK(ce_settings_clean(&gap, "bloodgulch", &read) == CE_SETTINGS_OK);
		CHECK(!read.players[0].present && read.players[1].present && !read.players[2].present &&
			read.players[3].present && read.player_count == 4);
	}
	/* (slot 1 another machine's now, slot 2 new: the leaver first) */
	seat(&settings, 1, 5);
	seat(&settings, 2, 6);
	CHECK(ce_settings_clean(&settings, "bloodgulch", &after) == CE_SETTINGS_OK);
	count = ce_settings_roster_changes(&before, &after, changes);
	CHECK(count == 3);
	CHECK(changes[0].slot == 1 && changes[0].change == CE_ROSTER_LEFT);
	CHECK(changes[1].slot == 1 && changes[1].change == CE_ROSTER_JOINED);
	CHECK(changes[2].slot == 2 && changes[2].change == CE_ROSTER_JOINED);
	/* (a slot the clean-up empties (a machine past 15) is a leave) */
	before = after;
	settings.players[2].machine = 40;
	CHECK(ce_settings_clean(&settings, "bloodgulch", &after) == CE_SETTINGS_OK);
	count = ce_settings_roster_changes(&before, &after, changes);
	CHECK(count == 1 && changes[0].slot == 2 && changes[0].change == CE_ROSTER_LEFT);
	/* (a player leaves and comes back to the same slot with the same
	machine and name, an update apart: gone, then joined; and a join the
	game couldn't take, not recorded, is a join again on the next roster) */
	{
		struct ce_game_settings back;
		struct ce_settings_clean full, gap;

		make(&back);
		back.players[0].machine = 0;
		seat(&back, 1, 4);
		CHECK(ce_settings_clean(&back, "bloodgulch", &full) == CE_SETTINGS_OK);
		memset(&back.players[1], 0, sizeof(back.players[1]));
		CHECK(ce_settings_clean(&back, "bloodgulch", &gap) == CE_SETTINGS_OK);
		count = ce_settings_roster_changes(&full, &gap, changes);
		CHECK(count == 1 && changes[0].slot == 1 && changes[0].change == CE_ROSTER_LEFT);
		count = ce_settings_roster_changes(&gap, &full, changes);
		CHECK(count == 1 && changes[0].slot == 1 && changes[0].change == CE_ROSTER_JOINED);
		count = ce_settings_roster_changes(&gap, &full, changes);
		CHECK(count == 1 && changes[0].slot == 1 && changes[0].change == CE_ROSTER_JOINED);
	}
	/* (all sixteen in, then all out: at most the table's size) */
	memset(&before, 0, sizeof(before));
	for (count = 0; count < CE_SETTINGS_PLAYERS; count++)
		seat(&settings, count, count);
	CHECK(ce_settings_clean(&settings, "bloodgulch", &after) == CE_SETTINGS_OK);
	CHECK(ce_settings_roster_changes(&before, &after, changes) == CE_SETTINGS_PLAYERS);
	for (count = 0; count < CE_SETTINGS_PLAYERS; count++)
		seat(&settings, count, (count + 1) % CE_SETTINGS_PLAYERS);
	CHECK(ce_settings_clean(&settings, "bloodgulch", &before) == CE_SETTINGS_OK);
	CHECK(ce_settings_roster_changes(&after, &before, changes) == CE_ROSTER_CHANGES);
}

int main(void)
{
	test_map();
	test_engine();
	test_ranges();
	test_roster();
	if (failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("ok\n");
	return 0;
}
