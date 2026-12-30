/*
H3_HUD_TRACKER.H

Halo 3's motion tracker contacts (h3_hud_tracker.c).
*/

#ifndef __H3_HUD_TRACKER_H
#define __H3_HUD_TRACKER_H

#include "cseries.h"

/* whether this file draws the tracker's contacts (HALO_H3_HUD_TRACKER=0: this engine's motion sensor, as before) */
boolean h3_hud_tracker_enabled(void);
/* the contacts of a local player on the tracker's disc, at the HUD's alpha; FALSE when not drawn here (this
engine's motion sensor then) */
boolean h3_hud_tracker_draw(short local_player_index, float alpha);

#endif
