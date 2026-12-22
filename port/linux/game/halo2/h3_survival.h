/*
H3_SURVIVAL.H

port: Firefight on a Halo 3: ODST level (h3_survival.c).

ODST has no Firefight maps: eight of its campaign levels carry survival
scripts and survival squads, and the level's own scripts run the game (sets,
rounds, waves, timers, the bonus round). They ask the engine for the state
this file keeps: which set, round and wave it is, the lives left, the score,
which squad the wave is made of. h3_campaign.c walks the scripts and calls
here for every survival_mode_* function and the few others Firefight needs.

Hidden: asked for with HALO_H3_SURVIVAL=1 on an ODST level only (no menu or
list entry). Nothing here runs on a Halo 3 level or with the switch unset.

Desktop only (PC, not the Vita, not the null renderer build): elsewhere the
calls do nothing.
*/

#ifndef __H3_SURVIVAL_H
#define __H3_SURVIVAL_H

#include "cseries.h"

/* Firefight is asked for and the level is ODST's */
boolean h3_survival_asked(void);

/* (the mission's start) a new game: no set begun, the lives the start has */
void h3_survival_begin(void);

/* whether name is a function this file answers or does */
boolean h3_survival_names(char const *name);

/* a function that answers (count arguments, numbers): FALSE not one, or not known */
boolean h3_survival_value(char const *name, float const *arguments, long count, float *value);

/* a function that does something: FALSE not one */
boolean h3_survival_statement(char const *name, float const *arguments, long count);

/* what a wave is, for the caller's choice of squads */
enum
{
	_h3_survival_wave_initial = 0,  /* a round's first */
	_h3_survival_wave_main,
	_h3_survival_wave_boss,         /* a round's last */
	_h3_survival_wave_bonus,        /* after a set's last round */
	NUMBER_OF_H3_SURVIVAL_WAVE_KINDS,
};

struct h3_survival_state
{
	boolean on;             /* a game is being played */
	boolean pregame, bonus, over;
	short set, round, wave; /* (from 0; -1 none begun) */
	short waves_per_round, rounds_per_set;
	long lives;             /* (-1: no limit) */
	long score;
	float multiplier;       /* (the set's) */
	long waves_begun;
	long deaths;
};

struct h3_survival_state const *h3_survival_state(void);
short h3_survival_wave_kind(void);

/* (h3_campaign.c) points for a kill, the set's multiplier applied */
void h3_survival_award(long points);

/* (main.c: the solo player's death, its wait over) FALSE: no game of Firefight is on - the engine's own revert. TRUE: handled
here - a life taken and the player made again at a start, or none left and he stays dead */
boolean h3_survival_death(void);

#endif /* __H3_SURVIVAL_H */
