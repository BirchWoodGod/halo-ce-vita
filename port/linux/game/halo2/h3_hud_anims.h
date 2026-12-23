/*
H3_HUD_ANIMS.H

The animations of Halo 3's HUD widgets (h3_hud_anims.c): each widget's six
animation slots read from the map, and what they make of the widget a frame.
*/

#ifndef __H3_HUD_ANIMS_H
#define __H3_HUD_ANIMS_H

#include "cseries.h"

struct h3_cache;

/* what a widget's animations make of it this frame: added to its point
(canvas units; forward toward the eye), turned about it (radians), its size
and alpha multiplied, its flash scalar, the window of its texture drawn (a
share of the sprite: scale and offset), a colour source (NONE: its own) */
struct h3_hud_anim_pose
{
	float position[3];
	float rotation[3];
	float scale[2];
	float alpha;
	float flash;
	float texture_scale[2], texture_offset[2];
	short color;
	boolean textured;
};

/* whether the widgets' animations are played (HALO_H3_HUD_ANIMS=0: not) */
boolean h3_hud_anims_enabled(void);

/* the map's HUD is read again: every animation read is let go */
void h3_hud_anims_discard(void);
/* a widget's animation data (the block at field) read: its index (NONE:
the animations are not played, or it could not be read) */
long h3_hud_anims_read(struct h3_cache *cache, unsigned long field, char const *name);

/* a local player's HUD begins a frame for his unit */
void h3_hud_anims_begin(short local_player_index, long unit_index, long weapon_index, short const *grenade_counts);
/* the weapon whose HUD is drawn next (NONE: the unit's own) and the rounds
it holds, loaded and spare */
void h3_hud_anims_weapon(long weapon_index, long rounds);

/* the pickups whose animations are still played: bits 0..3 a grenade of
the kind, bit 4 rounds for the weapon whose HUD is drawn */
unsigned short h3_hud_anims_pickups(void);
/* what the last pickup gave: grenades of the kind (NONE: rounds for the
weapon whose HUD is drawn) */
long h3_hud_anims_gained(short grenade);

/* a widget this frame: shown - its states hold -, flashing - one of its
warnings is on -, its grenade kind (NONE: not a grenade's), its two external
inputs (0..1), swaps - its appearing is played again when the weapon in hand
changes -, dies - it is gone once its first animation has ended. FALSE: it
is not drawn (not shown and not leaving, ended, or clear) */
boolean h3_hud_anims_widget(long index, boolean shown, boolean flashing, short grenade, float const *externals, boolean swaps,
	boolean dies, struct h3_hud_anim_pose *pose);

/* the log's measure of the HUD's sprite making (HALO_H3_HUD_ANIMS_LOG=1):
the clock (seconds; 0 when not logged), and the time since a reading of it
added */
double h3_hud_anims_clock(void);
void h3_hud_anims_measure(double since);

/* the motion sensor drawn on Halo 3's HUD, its ping the map's own (TRUE)
or not: while it is, the engine's sweep is not drawn */
void h3_hud_anims_sensor(boolean own_ping);
boolean h3_hud_anims_sweep_hidden(void);

#endif
