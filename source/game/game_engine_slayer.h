/*
GAME_ENGINE_SLAYER.H
*/

#ifndef __GAME_ENGINE_SLAYER_H
#define __GAME_ENGINE_SLAYER_H
#pragma once

/* ---------- headers */

#include "game/game_engine.h"

/* ---------- prototypes/GAME_ENGINE_SLAYER.C */

void update_speed_for_score(
	long dead_player_index,
	long killing_player_index);

/* port: the game modes layer's (game_modes.c): a player's own score, and the
host's change of it */
long game_engine_slayer_player_score(
	long player_index);
void game_engine_slayer_adjust_player_score(
	long player_index,
	long score_delta);
long game_engine_slayer_team_score(
	long team_index);
/* ... and a mode's own scores in Slayer's place (Infection's) */
void game_engine_slayer_mode_scores(
	long const *individual_scores,
	long count,
	long first_team_score,
	long second_team_score);

/* ---------- globals */

extern struct game_engine slayer_engine;

#endif // __GAME_ENGINE_SLAYER_H
