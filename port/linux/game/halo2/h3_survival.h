/*
H3_SURVIVAL.H

port: Firefight on a Halo 3: ODST level (h3_survival.c).

ODST has no Firefight maps: eight of its campaign levels carry survival
scripts and survival squads, and the level's own scripts run the game (sets,
rounds, waves, timers, the bonus round). They ask the engine for the state
this file keeps: which set, round and wave it is, the lives left, the score,
which squad the wave is made of. h3_campaign.c walks the scripts and calls
here for every survival_mode_* function and the few others Firefight needs.

Picked from ODST's menu (FIREFIGHT: h3_survival_pick), or for tests with
HALO_H3_SURVIVAL=1, on an ODST level only. Nothing here runs on a Halo 3
level, or with neither the pick nor the switch.

Desktop only (PC, not the Vita, not the null renderer build): elsewhere the
calls do nothing.
*/

#ifndef __H3_SURVIVAL_H
#define __H3_SURVIVAL_H

#include "cseries.h"

/* Firefight is asked for and the level is ODST's */
boolean h3_survival_asked(void);

/* (h3_menu_basic.c) Firefight picked from the menu, at an insertion point
(NONE: the level's first Firefight start), or the campaign picked (FALSE) */
void h3_survival_pick(boolean on, long insertion);

/* the insertion point asked for: HALO_H3_INSERTION where it is set (tests),
else the menu's Firefight pick's, else (Firefight with none picked) the
insertion point of the level's first Firefight start, else NONE */
long h3_insertion_asked(void);

/* (h3_level.c, as it makes an ODST level for Firefight with no insertion
point picked) the insertion point of the first Firefight start, whose
starts alone are then the players': NONE when the make begins */
void h3_survival_level_insertion(long insertion);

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
	float bonus_multiplier; /* (the bonus round's: survival_mode_bonus_multiplier_set) */
	long waves_begun;
	long deaths;
	long bonus_target;
	/* (the bonus round's clock, as the scripts' chud_bonus_round_* set it: its ticks when stopped, the tick it
	started at - NONE stopped -, shown; the score when it started) */
	long bonus_timer_ticks, bonus_timer_since;
	boolean bonus_timer_shown;
	long bonus_score_start;      /* (the bonus round's points for its lives, as the scripts set it: chud_bonus_round_set_target_score) */
	short wave_squad;            /* (the wave's squad type, the game variant's: the survival globals' list; NONE none) */
};

struct h3_survival_state const *h3_survival_state(void);
short h3_survival_wave_kind(void);

/* Halo 3's primary skulls on now, bit n skull n (iron, black eye, tough luck, catch, fog, famine, thunderstorm, tilt,
mythic): the game variant's for the set, the round and the bonus round, else the ones the scripts turned on */
unsigned short h3_survival_skulls(void);

/* Halo 3's primary skulls, by their bit */
enum
{
	_h3_skull_iron,
	_h3_skull_black_eye,
	_h3_skull_tough_luck,
	_h3_skull_catch,
	_h3_skull_fog,
	_h3_skull_famine,
	_h3_skull_thunderstorm,
	_h3_skull_tilt,
	_h3_skull_mythic
};

/* whether a game of Firefight has Halo 3's primary skull `skull` on now */
boolean h3_survival_skull_on(short skull);

/* (actions.c, actor_perception.c) whether a game of Firefight has Tough Luck on */
boolean h3_survival_tough_luck(void);

/* (mcc_skulls.c) whether a game of Firefight has on the Halo 3 skull that is the engine's MCC skull `skull` (enum mcc_skull) */
boolean h3_survival_mcc_skull(short skull);

/* (h3_campaign.c) points for a kill, the score's scale applied (h3_survival_score_scale) */
void h3_survival_award(long points);

/* (h3_hud.c, as it reads the map's HUD for Firefight) the map's campaign metagame scale: the difficulty's and the skulls'
multipliers */
struct h3_cache;
void h3_survival_metagame_read(struct h3_cache *cache);

/* what a kill's points are multiplied by now (the HUD's multiplier) */
float h3_survival_score_scale(void);

/* the skulls on's score bonus (the HUD's skull multiplier) */
float h3_survival_skull_bonus(void);

/* (h3_campaign.c) the scripts' survival_mode_event_new: the event's name - "survival_new_wave" -, shown on the HUD */
void h3_survival_event(char const *name);

/* (h3_hud.c) the events' names, NONE-ended at count; and the one shown now (NONE: none), how long it has been up in ticks */
long h3_survival_event_count(void);
char const *h3_survival_event_name(long event);
long h3_survival_event_shown(long *ticks);

/* (h3_campaign.c, each tick) the kills the players made scored: each enemy's metagame points */
void h3_survival_kills_update(void);

/* (main.c: the solo player's death, its wait over) FALSE: no game of Firefight is on - the engine's own revert. TRUE: handled
here - a life taken and the player made again at a start, or none left and he stays dead */
boolean h3_survival_death(void);
long h3_survival_bonus_ticks_left(void);

/* (h3_campaign.c, ai_place_wave) whether the wave squad type the scripts give lists the squad template template_tag (a tag
index): the survival globals' list. FALSE: the type is not in it, or names no templates */
boolean h3_survival_type_lists_template(short type, long template_tag);
char const *h3_survival_type_name(short type);
/* its templates' count, and template j's tag (NONE none) with the most and fewest squads of it a wave places */
long h3_survival_type_templates(short type);
long h3_survival_type_template(short type, long j, short *most, short *fewest);

#endif /* __H3_SURVIVAL_H */
