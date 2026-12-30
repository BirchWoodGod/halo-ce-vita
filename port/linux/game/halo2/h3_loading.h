/*
H3_LOADING.H

Halo 3's loading screen for a Halo 3 level (h3_loading_ui.inc, in h3_menu.c),
in Halo CE's place: the level's own picture, name and description from the
player's maps folder, and the load's progress.
*/

#ifndef __H3_LOADING_H
#define __H3_LOADING_H

#include "cseries.h"

/* (halo2_mode.c) a Halo 3 level's load begun: its screen up (not the main
menu's level, nor the shared maps'); FALSE leaves Halo CE's */
boolean h3_loading_level_begin(char const *name);

/* whether Halo 3's loading screen is up */
boolean h3_loading_active(void);

/* (render_frame_pregame, in Halo CE's loading screen's place) the screen at
this progress (0..1; it never goes back) over the view */
void h3_loading_draw(float progress);

/* the level is in: the screen down, its picture let go */
void h3_loading_end(void);

/* (halo2_mode.c) a level let go: its screen down if it is that level's (a
load that failed) */
void h3_loading_level_gone(char const *name);

#endif
