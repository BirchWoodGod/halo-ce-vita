/*
CE_GAME_STATE.H

A Custom Edition 1.0.10 server's word on the game itself, read into plain
numbers in the ranges our game takes (ce_game_state.c), for the game's side
(port/linux/game/ce_game.c): the game type's scores and state (16 to 20),
a player's statistics (21), the game's end (22), a unit killed (12), what
a player's action did (10: a pickup, a swap, a seat), a weapon's
reloads (43 to 46) and a message on a player's HUD (24), which names who
killed whom. Pure: no game state, so it is tested and fuzzed on its
own (port/linux/tests/ce_game_state_test.c, ce_game_state_fuzz.c).

What a server sends is anyone's. Here:
  - a player's number is 0 to 31, an object's 1 to 511 (0 none), a roster
    slot or team 0 to 15;
  - a score is within CE_GAME_STATE_SCORE either way, a time (seconds)
    0 to CE_GAME_STATE_SECONDS, a count of kills or deaths 0 to 65535;
  - the game's mode is 0 to 3 (else not taken), a respawn time 0 to
    CE_GAME_STATE_RESPAWN_TICKS ticks, a speed 0 to 10 (else 1);
  - an action's result one of the game's twelve (else refused), a seat 0
    to 63 (else none), a magazine 0 or 1 (else refused);
  - a HUD message's number below CE_GAME_STATE_HUD_MESSAGES (else
    refused); a player it names is a handle the server gave in a player's
    create (7), its upper half never 0 (else none).
A delta that breaks a rule its use needs is refused whole; a field that
breaks one is left out (not had) or put in range.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_GAME_STATE_H
#define CE_GAME_STATE_H

#include "ce_deltas.h"

enum
{
	/* the delta types read here */
	CE_GAME_STATE_ACTION_RESULT = 10,
	CE_GAME_STATE_UNIT_KILL = 12,
	CE_GAME_STATE_SLAYER = 16,
	CE_GAME_STATE_CTF = 17,
	CE_GAME_STATE_ODDBALL = 18,
	CE_GAME_STATE_KING = 19,
	CE_GAME_STATE_RACE = 20,
	CE_GAME_STATE_STATISTICS = 21,
	CE_GAME_STATE_MODE = 22,
	CE_GAME_STATE_HUD_MESSAGE = 24,
	CE_GAME_STATE_RELOAD_START = 43,
	CE_GAME_STATE_RELOAD_PICKUP = 44,
	CE_GAME_STATE_RELOAD_FINISH = 45,
	CE_GAME_STATE_RELOAD_CANCEL = 46,

	/* a roster's slots and teams, a wire's player numbers, its objects */
	CE_GAME_STATE_SLOTS = 16,
	CE_GAME_STATE_PLAYERS = 32,
	CE_GAME_STATE_OBJECTS = 512,
	/* the most a score may be either way, and a time in seconds (a day) */
	CE_GAME_STATE_SCORE = 1000000,
	CE_GAME_STATE_SECONDS = 86400,
	/* a respawn's time, at most (ten minutes of ticks) */
	CE_GAME_STATE_RESPAWN_TICKS = 30 * 600,
	/* the game's modes: playing, then the end's three steps */
	CE_GAME_STATE_LAST_MODE = 3,
	/* the game's action results (players.h: reload to flip vehicle) */
	CE_GAME_STATE_ACTION_RESULTS = 12,
	CE_GAME_STATE_SEATS = 64,
	/* the HUD messages a server may send (the game's own, then the game
	types'), at most */
	CE_GAME_STATE_HUD_MESSAGES = 256,
};

/* the HUD messages that tell a death (the game's own numbers, the same on
Custom Edition's wire: game_engine.c's enum game_engine_message) */
enum
{
	CE_HUD_KILLED_BY_UNKNOWN = 1,
	CE_HUD_KILLED_BY_BIPED = 2,
	CE_HUD_KILLED_BY_VEHICLE = 3,
	CE_HUD_KILLED_BY_PLAYER = 4,
	CE_HUD_KILLED_BY_FRIENDLY_FIRE = 5,
	CE_HUD_KILLED_BY_SELF = 6,
	CE_HUD_DOUBLE_KILL = 7,
	CE_HUD_KILLED_ENEMY = 8,
	CE_HUD_KILLED_FRIENDLY = 13,
	CE_HUD_KILLED_ENEMY_WITH_SCORE = 19,
};

/* what a HUD message tells of a death */
enum
{
	/* none */
	CE_HUD_DEATH_NONE = 0,
	/* the player it is shown to died, no player's kill */
	CE_HUD_DEATH_DIED,
	/* the player it is shown to killed themself */
	CE_HUD_DEATH_SELF,
	/* the player it is shown to was killed by the one it names */
	CE_HUD_DEATH_KILLED_BY,
	/* the player it is shown to killed the one it names */
	CE_HUD_DEATH_KILLED,
};

/* a game type's state (16 to 20): each part had or not, by the type */
struct ce_game_type_state
{
	int type;
	/* by roster slot (Slayer, Oddball: seconds), and by team (Slayer,
	Oddball: seconds, King: seconds, Race: laps) */
	int have_individual, have_team;
	int individual[CE_GAME_STATE_SLOTS];
	int team[CE_GAME_STATE_SLOTS];
	/* Capture the Flag: the two teams' captures, the flag swap timer
	(ticks), the team whose flag it is (one flag: 0 or 1; -1 none) */
	int have_ctf_scores, have_swap_timer, have_team_with_flag;
	int ctf_scores[2];
	int swap_timer;
	int team_with_flag;
	/* Oddball: each roster slot's ball (0: none, else the ball's number
	plus one, 1 to 16) */
	int have_ball_owners;
	int ball_owner[CE_GAME_STATE_SLOTS];
	/* King of the Hill: the hill (0 to 15), or -1 */
	int hill;
	/* Race: by slot, the first flag touched (-1 none, else 0 to 31) and the
	flags touched this lap (bits); the lap's value; the rally flag (-1, or
	0 to 31) */
	int have_race;
	int first_flag[CE_GAME_STATE_SLOTS];
	unsigned int lap_flags[CE_GAME_STATE_SLOTS];
	unsigned int lap_completed;
	int rally_flag;
};

/* a player's statistics (21) */
struct ce_player_statistics_read
{
	/* 0 to 31 */
	int number;
	/* each 0 to 65535 */
	int kills[4], assists[4];
	int betrayals, deaths, suicides;
	/* the game type's own three (a flag's grabs, returns and captures; the
	ball's or the hill's time in seconds; ...) */
	int game_specific[3];
	/* the player it hunts (Slayer's kill in order): its number 0 to 31, or
	-1 */
	int special;
	int have_odd_man_out, odd_man_out;
	/* 0 to 10 */
	int have_speed;
	float speed;
};

/* a unit killed (12) */
struct ce_unit_kill
{
	/* 1 to 511 */
	int unit;
	int died;
	/* ticks until its player may spawn again (0 to CE_GAME_STATE_RESPAWN_TICKS),
	or -1: not had */
	int respawn_ticks;
};

/* what a player's action did (10) */
struct ce_player_action_result
{
	/* 0 to 31 */
	int number;
	/* 0 to 11 (players.h's enum player_action_result) */
	int result;
	/* the object it was done to: a weapon, powerup or vehicle (1 to 511),
	or 0 */
	int object;
	/* a vehicle's seat (0 to 63), or -1 */
	int seat;
	/* the weapon dropped for it (a swap: 1 to 511), or 0 */
	int dropped;
};

/* a weapon's reload (43 to 46) */
struct ce_reload
{
	int type;
	/* 1 to 511 */
	int weapon;
	/* 0 or 1 */
	int magazine;
	/* rounds (each 0 to 65535): in the magazine's reserve and loaded at
	the start or end, or picked up mid-reload (44: in total) */
	int total, have_loaded, loaded;
};

/* a message on a player's HUD (24) */
struct ce_hud_message
{
	/* the player it is shown to: 0 to 31 */
	int number;
	/* 0 to CE_GAME_STATE_HUD_MESSAGES - 1 */
	int message;
	/* the handle of the player it names, or 0: none */
	unsigned int handle;
};

/* the death a HUD message tells */
struct ce_hud_death
{
	/* CE_HUD_DEATH_* */
	int kind;
	/* the other player (KILLED_BY: the killer, KILLED: the dead): a
	handle, never 0 */
	unsigned int handle;
	int friendly_fire;
	int by_vehicle;
};

/* a game type's state: 1 and out filled, or 0 (not one) */
int ce_game_type_state_read(const struct ce_delta *delta, struct ce_game_type_state *out);
/* a player's statistics: 1 and out filled, or 0 (not one, or no player) */
int ce_player_statistics_read(const struct ce_delta *delta, struct ce_player_statistics_read *out);
/* the game's mode (22, as the reader's postgame_mode gives it whole): 0
to 3, or -1 (past them) */
int ce_game_mode_value(unsigned int mode);
/* the same, from a delta 22 read field by field: 0 to 3, or -1 (not one,
or past them) */
int ce_game_mode_read(const struct ce_delta *delta);
/* a unit killed: 1 and out filled, or 0 (not one, or no unit) */
int ce_unit_kill_read(const struct ce_delta *delta, struct ce_unit_kill *out);
/* an action's result: 1 and out filled, or 0 (not one, no player, or a
result the game doesn't have) */
int ce_action_result_read(const struct ce_delta *delta, struct ce_player_action_result *out);
/* a reload: 1 and out filled, or 0 (not one, no weapon, or a magazine past
the second) */
int ce_reload_read(const struct ce_delta *delta, struct ce_reload *out);
/* a HUD message: 1 and out filled, or 0 (not one, no player, or a message
past the most) */
int ce_hud_message_read(const struct ce_delta *delta, struct ce_hud_message *out);
/* the death a HUD message tells: 1 and out filled, or 0 (none, or a kill
that names no player) */
int ce_hud_death_of(const struct ce_hud_message *message, struct ce_hud_death *out);

#endif
