/*
H2_LEVEL_RULES.H

(Halo 2 mode) Halo 2's matchmaking levels, as the Xbox game kept them,
for Delta's ranks (the ratings service) and the OptiMatch screen
(h2_match.c). From Kirk's Halo 2 decomp, as a map of the original:

- a player's level in a playlist comes from a rating, one threshold per
  level (network_tuning_defaults.cpp, the network configuration's
  level_thresholds): 50 levels, kept 0 to 49 and shown 1 to 50, and a
  level held until the rating falls half a level under it
  (online_session_and_ratings.cpp:matchmaking_rating_get_level);
- each level matches up to a highest level, a table per playlist; the
  built-in one starts five levels up and widens to ten
  (matchmaking_hopper_defaults.cpp:matchmaking_hopper_build_common), and
  the lowest level a level matches is read back from it
  (matchmaking_hopper_list.cpp:matchmaking_hopper_lowest_matched_rating);
- a party's levels are its lowest, highest and average, guests left out
  (network_session_codecs.cpp:matchmaking_session_rate_players), a
  player counted at least as high as the lowest its machine's highest
  level matches (summary_get_player_value), and its search runs from the
  lowest level its highest matches to the highest its lowest does
  (online_session_search.cpp:session_search_start);
- a playlist with a required level is listed only to a player whose
  access level (the Bungie.net level, 0 to 7, Delta's plate grant here:
  h2_nameplate.c) reaches it, unless it is always listed
  (settings_and_options_screens.cpp:c_playlist_saved_game_file_list::fill),
  and no party with a player under it can search it
  (session_local_users.cpp, the hopper check's result 15).

The site decides: its ratings service keeps the ratings and levels and
its matchmaking matches the searches. The game only shows them, and checks
the same rules before it asks. Header only, no game dependency
(tools/test_h2_level_rules.py).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H2_LEVEL_RULES_H
#define H2_LEVEL_RULES_H

enum
{
	/* the levels a player can reach, shown 1 to 50 */
	H2_LEVELS = 50,
	/* a level as the game keeps it, 7 bits (its tables are 128 long) */
	H2_LEVEL_MOST = 127,
	H2_LEVEL_TABLE = 128,
	/* no level: an unrated player, or a guest */
	H2_LEVEL_NONE = -1,
	/* the access levels (Bungie.net's, 3 bits) */
	H2_ACCESS_MOST = 7,
};

/* the highest rating there is (g_matchmaking_statistic_bounds_table) */
#define H2_RATING_MOST 0x3fffffffL

/* the rating a level starts at (levels 50 and up: none reaches them) */
static inline long h2_level_threshold(int level)
{
	static const long first[8] = { 0, 100, 200, 400, 600, 900, 1200, 1600 };
	/* (levels 40 to 49: each step up longer than the last) */
	static const long steps[10] = { 600, 800, 1100, 1500, 2000, 2600, 3300, 4100, 5000, 6000 };
	long value;
	int k;

	if (level < 0)
		return 0;
	if (level < 8)
		return first[level];
	if (level < 40)
		return 2000 + 500L * (level - 8);
	if (level < H2_LEVELS)
	{
		value = 2000 + 500L * (39 - 8);
		for (k = 40; k <= level; k++)
			value += steps[k - 40];
		return value;
	}
	return H2_RATING_MOST;
}

/* a rating's level, the level before it kept until the rating is half a
level under it (previous H2_LEVEL_NONE or 0: none kept) */
static inline int h2_level_for_rating(long rating, int previous)
{
	int level = 0, k;

	for (k = 1; k < H2_LEVEL_TABLE; k++)
	{
		if (rating < h2_level_threshold(k))
		{
			if (level == previous - 1 && rating > (h2_level_threshold(level) + h2_level_threshold(level + 1)) / 2)
				level = previous;
			return level;
		}
		level++;
	}
	return level;
}

/* a level as a player reads it (1 to 50), 0 for none */
static inline int h2_level_shown(int level)
{
	if (level < 0)
		return 0;
	return level >= H2_LEVELS ? H2_LEVELS : level + 1;
}

/* the level kept for one shown (1 to 50), H2_LEVEL_NONE for none (0) */
static inline int h2_level_kept(int shown)
{
	if (shown <= 0)
		return H2_LEVEL_NONE;
	return shown > H2_LEVELS ? H2_LEVELS - 1 : shown - 1;
}

/* the built-in table: the highest level each level matches */
static inline int h2_level_default_highest(int level)
{
	int gap, highest;

	if (level < 0)
		return 0;
	if (level > H2_LEVEL_MOST)
		return H2_LEVEL_MOST;
	gap = level <= 5 ? 5 : level <= 15 ? 6 : level <= 25 ? 7 : level <= 30 ? 8 : level <= 35 ? 9 : 10;
	highest = level + gap;
	return highest > H2_LEVEL_MOST ? H2_LEVEL_MOST : highest;
}

/* the highest level a level matches in a playlist's table (NULL: the
built-in one) */
static inline int h2_level_highest_matched(int level, const signed char *table)
{
	if (level < 0)
		level = 0;
	if (level > H2_LEVEL_MOST)
		level = H2_LEVEL_MOST;
	return table ? table[level] : h2_level_default_highest(level);
}

/* the lowest level that matches up to this one */
static inline int h2_level_lowest_matched(int level, const signed char *table)
{
	int index = level;

	if (index > H2_LEVEL_TABLE)
		index = H2_LEVEL_TABLE;
	while (index > 0)
	{
		if (h2_level_highest_matched(index - 1, table) < level)
			break;
		index--;
	}
	return index;
}

/* whether a table is one the game takes: every level matches itself, and
none past H2_LEVEL_MOST (matchmaking_hopper.cpp:matchmaking_hopper_verify_common) */
static inline int h2_level_table_valid(const signed char *table)
{
	int k;

	for (k = 0; k < H2_LEVEL_TABLE; k++)
	{
		if (table[k] < k || table[k] > H2_LEVEL_MOST)
			return 0;
	}
	return 1;
}

/* a player counted in a playlist: at least the lowest level its machine's
highest level matches (machine_highest H2_LEVEL_NONE: as it is) */
static inline int h2_level_counted(int level, int machine_highest, const signed char *table)
{
	int lowest;

	if (level == H2_LEVEL_NONE || machine_highest == H2_LEVEL_NONE)
		return level;
	lowest = h2_level_lowest_matched(machine_highest, table);
	return level > lowest ? level : lowest;
}

struct h2_level_party
{
	/* H2_LEVEL_NONE each when no player is rated */
	int minimum;
	int maximum;
	int average;
	/* the players counted (guests are not) */
	int rated;
};

/* a party's levels (guests[k] nonzero: a guest, not counted; NULL: none);
an unrated player is not counted either */
static inline void h2_level_party_of(const int *levels, const int *guests, int count, struct h2_level_party *party)
{
	long total = 0;
	int k;

	party->minimum = H2_LEVEL_MOST;
	party->maximum = 0;
	party->rated = 0;
	for (k = 0; k < count; k++)
	{
		if ((guests && guests[k]) || levels[k] == H2_LEVEL_NONE)
			continue;
		if (levels[k] < party->minimum)
			party->minimum = levels[k];
		if (levels[k] > party->maximum)
			party->maximum = levels[k];
		total += levels[k];
		party->rated++;
	}
	if (!party->rated)
	{
		party->minimum = party->maximum = party->average = H2_LEVEL_NONE;
		return;
	}
	party->average = (int)(total / party->rated);
}

/* the levels a party's search takes in a playlist: from the lowest its
highest matches (or its lowest, when that is higher: *start) up to the
highest that one matches; 0 when the party has no level */
static inline int h2_level_search_range(const struct h2_level_party *party, const signed char *table, int *lowest,
	int *start, int *highest)
{
	if (party->rated <= 0)
		return 0;
	*lowest = h2_level_lowest_matched(party->maximum, table);
	*start = party->minimum > *lowest ? party->minimum : *lowest;
	*highest = h2_level_highest_matched(*start, table);
	return 1;
}

/* whether a playlist is listed to a player of that access level (0 to 7) */
static inline int h2_playlist_listed(int required_level, int always_listed, int access_level)
{
	return always_listed || access_level >= required_level;
}

/* whether a party can search a playlist: every player's access level
reaches its required level */
static inline int h2_playlist_party_allowed(int required_level, const int *access_levels, int count)
{
	int k;

	for (k = 0; k < count; k++)
	{
		if (access_levels[k] < required_level)
			return 0;
	}
	return 1;
}

#endif
