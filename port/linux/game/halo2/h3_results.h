/*
H3_RESULTS.H

A Halo 3 game's results as the original kept them for its stats service
(h3_results.c): the counts of its statistics that this engine's game types
make (rounds, flag carrier kills, the hill's, the VIP's, the territories',
the infection's), its medals under the original's 58 slots, who carries
an objective, and the damage reporting type of a weapon's tags. The game
types (h3_gametypes.c, h2_assault.c, h2_territories.c) and h3_medals.c
tell it; title_results_game.c reads it when the game ends.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H3_RESULTS_H
#define __H3_RESULTS_H

#include "cseries.h"

enum
{
	/* the original's medal slots */
	H3_RESULTS_MEDAL_SLOTS = 58,
};

/* the statistics counted here, by the original's names (snake_case of
game_results.cpp's statistic table; the King's two kills by Halo 2's) */
enum h3_results_statistic
{
	_h3_results_rounds_completed = 0,
	_h3_results_rounds_won,
	_h3_results_in_round_score,
	_h3_results_ctf_flag_carrier_kills,
	_h3_results_oddball_kills_as_carrier,
	_h3_results_oddball_ball_carrier_kills,
	_h3_results_juggernaut_total_control_time,
	_h3_results_king_total_control_time,
	_h3_results_king_kills_on_hill,
	_h3_results_king_kills_from_hill,
	_h3_results_vip_takedowns,
	_h3_results_vip_kills_as_vip,
	_h3_results_vip_guard_time,
	_h3_results_vip_time_as_vip,
	_h3_results_vip_lives_as_vip,
	_h3_results_territories_captures,
	_h3_results_territories_ousts,
	_h3_results_territories_time_in_territory,
	_h3_results_infection_zombie_kills,
	_h3_results_infection_infections,
	_h3_results_infection_time_as_human,
	NUMBER_OF_H3_RESULTS_STATISTICS
};

/* the game type a Halo 3 level plays, as the original names its engines */
enum h3_results_game_type
{
	_h3_results_game_none = 0,
	_h3_results_game_slayer,
	_h3_results_game_ctf,
	_h3_results_game_assault,
	_h3_results_game_oddball,
	_h3_results_game_king,
	_h3_results_game_vip,
	_h3_results_game_juggernaut,
	_h3_results_game_territories,
	_h3_results_game_infection,
};

/* what a player carries (h3_results_carrying) */
enum h3_results_carried
{
	_h3_results_carries_nothing = 0,
	_h3_results_carries_flag,
	_h3_results_carries_bomb,
	_h3_results_carries_vip,
	_h3_results_carries_juggernaut,
};

/* (title_results_game.c, a game's start) everything cleared */
void h3_results_clear(void);
/* the game type played, on a Halo 3 level (none on another) */
long h3_results_game_type(void);

/* (the game types) a statistic of a player's added to; a round over that
is not the game's last (the game's end counts its own) */
void h3_results_add(long player_index, long statistic, long amount);
void h3_results_round_ended(void);
/* (h3_medals.c) a medal's time message told for its cause player: the
original's slot of the same number */
void h3_results_medal_slot_add(long player_index, long slot);

/* (title_results_game.c) the host's game: a player's death, before the game
types take it (the dead still hold what they carried), and each frame
(elapsed: the ticks since the last); the game's end (its last round) */
void h3_results_player_killed(long killing_player_index, long dead_player_index, boolean friendly_fire);
void h3_results_update(long elapsed);
void h3_results_game_ended(void);

/* a statistic's key and its count (times in whole seconds); whether it is
the game type's; a medal slot's key ("" an unused slot) and its count */
char const *h3_results_statistic_key(long statistic);
long h3_results_statistic(long player_index, long statistic);
boolean h3_results_statistic_applies(long statistic, long game_type);
/* whether a round ended before the game's last (in_round_score is then the
last round's, else the game's score) */
boolean h3_results_rounds_ended(void);
char const *h3_results_medal_slot_key(long slot);
long h3_results_medal_slot(long player_index, long slot);
/* what a player carries now */
long h3_results_carrying(long player_index);
/* the damage reporting type of the tag a weapon's key names (title_results_game.c's
weapon_key), NONE: none known */
long h3_results_damage_type(char const *weapon_key);

#endif
