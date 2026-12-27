/*
H3_FILM.H

Halo 3's saved films: recorded from the players' actions, played back
through the same game (h3_film.c). Each entry returns at once outside
Halo 3 and ODST.
*/

#ifndef __H3_FILM_H
#define __H3_FILM_H

struct player_action;

/* (determinism_check.c's game load) the game's seed kept for the film, or
the film's put in its place */
void h3_film_game_load(unsigned long *random_seed);
/* (determinism_check.c, players_update_before_game) whether the tick's
update queue had an update: a film starts with the game's first tick, and
records it, or plays the film's */
boolean h3_film_dequeued(boolean dequeued);
/* (players_update_before_game, after the bots') the tick's actions
recorded, or the film's put in their place */
void h3_film_actions(struct player_action *actions);
/* (determinism_check_tick_end) after each tick: a film's check written or
compared; a film ends with its game */
void h3_film_tick_end(void);
/* (main.c, each frame) a film ends when its game is left; a film played
back sets its lobby up */
void h3_film_frame(void);
/* whether a film is being played back */
boolean h3_film_playing(void);

#endif
