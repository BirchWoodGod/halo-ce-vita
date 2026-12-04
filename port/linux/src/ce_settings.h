/*
CE_SETTINGS.H

A Custom Edition 1.0.10 server's game settings (delta 33, as ce_reader.c
reads them), made safe for our game before anything of ours sees them
(ce_settings.c): every number the server sent is put in the range our
network game holds, or the settings are refused.

What a server sends is anyone's. The roster's slots, machines, teams and
colors index our tables; the map's name names a file. So:
  - the map must be the one the server's join challenge named (whose
    name the join checked and whose checksum we proved), else refused;
    its name is held to the join's rule again here;
  - the game type must be one Custom Edition has (1 to 5: CTF, Slayer,
    Oddball, King of the Hill, Race), else refused (6 would be our Bomb);
  - the most players at most 16; the difficulty one of the four;
  - every roster slot is read (the server's count is how many players
    there are, and one who left leaves a gap); a slot with no name, or on
    a machine past 15, is empty;
  - a team past 15 becomes the slot's own (a free-for-all's); a color
    past the table, the first; names only printable characters.

Pure: no game state, no allocation (fuzzed in port/linux/tests/
ce_settings_fuzz.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_SETTINGS_H
#define CE_SETTINGS_H

#include "../../../server/platform/ce_messages.h"

enum
{
	/* players, machines and teams: a Custom Edition game's 16 */
	CE_SETTINGS_PLAYERS = 16,
	CE_SETTINGS_MACHINES = 16,
	CE_SETTINGS_TEAMS = 16,
	/* the player colors our table has (NUMBER_OF_AVAILABLE_PRIMARY_COLORS) */
	CE_SETTINGS_COLORS = 18,
	/* the difficulty levels (NUMBER_OF_GAME_DIFFICULTY_LEVELS) */
	CE_SETTINGS_DIFFICULTIES = 4,
	/* Custom Edition's game types: 1 (CTF) to 5 (Race) */
	CE_SETTINGS_FIRST_ENGINE = 1,
	CE_SETTINGS_LAST_ENGINE = 5,
	/* a map's name, at most (as the join checks it) */
	CE_SETTINGS_MAP = 128,

	/* what ce_settings_clean says */
	CE_SETTINGS_OK = 0,
	/* the settings' map is not the challenge's (or the challenge's isn't a
	name the join takes) */
	CE_SETTINGS_OTHER_MAP,
	/* a game type Custom Edition doesn't have */
	CE_SETTINGS_ENGINE,
};

struct ce_settings_player
{
	/* the slot has a player */
	int present;
	/* printable characters, terminated */
	char name[13];
	/* 0 to 17 */
	int color;
	/* 0 to 15 */
	int machine;
	/* 0 to 15 */
	int team;
};

struct ce_settings_clean
{
	/* the challenge's map, terminated */
	char map[CE_SETTINGS_MAP + 1];
	/* printable, terminated */
	char name[65];
	char variant_name[25];
	int engine;
	/* 1 to 16 */
	int maximum_players;
	/* 0 to 3 */
	int difficulty;
	/* the last slot with a player, plus one (0 to 16) */
	int player_count;
	/* the team game's friendly fire penalty (seconds) and the time limit
	(minutes, 0 for none): each 0 to 32767, as the game's 16 bits hold */
	int friendly_fire_penalty;
	int time_limit;
	struct ce_settings_player players[CE_SETTINGS_PLAYERS];
};

/* the settings in, against the map the join challenge named (as the join
checked it): CE_SETTINGS_OK and clean filled, or a refusal (clean then
holds nothing to use) */
int ce_settings_clean(const struct ce_game_settings *settings, const char *challenge_map,
	struct ce_settings_clean *clean);

/* a roster slot's change between two settings of one game */
enum
{
	/* its player left (the slot is empty now, or another machine's) */
	CE_ROSTER_LEFT = 1,
	/* a player joined there (it was empty, or another machine's) */
	CE_ROSTER_JOINED,

	/* the changes there can be, at most: each slot left and joined */
	CE_ROSTER_CHANGES = 2 * CE_SETTINGS_PLAYERS,
};

struct ce_roster_change
{
	/* 0 to 15 */
	int slot;
	int change;
};

/* how the roster went from before to after (both from ce_settings_clean):
a slot's player is its machine and name (a slot another machine or name
has now is one player gone and another come: Custom Edition's server gives
a newcomer the machine number of one who left). The players who left first, then those who
joined, each by slot: their count (0 to CE_ROSTER_CHANGES) in out */
int ce_settings_roster_changes(const struct ce_settings_clean *before, const struct ce_settings_clean *after,
	struct ce_roster_change out[CE_ROSTER_CHANGES]);

#endif
