/*
H2_BETRAYAL.H

Halo 2's betrayal boot in a network game (h2_betrayal.c; the rules in
h2_betrayal_rules.h): the host's scores, each betrayed player's prompt, and
the boot.
*/

#ifndef __H2_BETRAYAL_H
#define __H2_BETRAYAL_H

/* (h2_medals.c, a game's start) the scores and prompts cleared */
void h2_betrayal_game_start(void);
/* (h2_medals.c, each tick) the scores' and boots' decay, a respawn ending
its player's prompt */
void h2_betrayal_update(void);
/* (h2_hud.c h2_hud_kill_told) a player's death: a team kill's betrayal */
void h2_betrayal_player_killed(long killing_player_index, long dead_player_index, boolean friendly_fire);
/* the betrayer the player is asked about now (its player index), NONE for
none (the host's) */
long h2_betrayal_prompt_betrayer(long player_index);
/* the betrayed player asks to boot the betrayer: TRUE when the betrayer's
machine was booted (the host's) */
boolean h2_betrayal_boot(long player_index);

#endif
