/*
SHIELD_LOOK.H

The player shield's look, Classic or Enhanced (shield_look.c).
*/

#ifndef SHIELD_LOOK_H
#define SHIELD_LOOK_H

struct render_model_effect;

#ifdef HALO_CONSOLE_NO_SHIELD_LOOK
/* (a console keeps Classic: halo_port_features.h) */
#define shield_look_update() ((void)0)
#define shield_look_apply(object_index, model_index, nodes, effect) ((void)0)
#define shield_look_reset() ((void)0)
#define shield_look_wanted() FALSE
#else
/* (each frame, before any view is drawn) the player's choice and the host's
permission, read once for the frame */
void shield_look_update(void);
/* a unit's shield modifier, as it is about to be drawn: Enhanced changes a
copy of the stock player shield's plasma, and draws its arcs while it is
down */
void shield_look_apply(long object_index, long model_index, real_matrix4x3 const *nodes,
	struct render_model_effect *effect);
/* (with a map's lights) the arcs' sheet let go and the checks forgotten */
void shield_look_reset(void);
/* the player's choice, display.shield_look = "enhanced" */
boolean shield_look_wanted(void);
#endif

#endif
