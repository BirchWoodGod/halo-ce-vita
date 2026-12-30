/*
H3_SOUND.H

Halo 3's sounds from the player's Xbox 360 maps in a Halo 3 level
(h3_sound.c): the level's stand-in sounds given Halo 3's permutations, made
Xbox ADPCM by the sound cache as they load.
*/

#ifndef __H3_SOUND_H
#define __H3_SOUND_H

#include "cseries.h"

struct sound_permutation;

/* a Halo 3 level loaded (its map's name): its stand-in sounds given Halo 3's */
void h3_sounds_map_loaded(
	char const *map_name);
void h3_sounds_unloaded(void);

/* (the main menu's level) the stand-ins that carry Halo 3's main menu
music - its track's in, then its loop (h3_menu.c plays them in turn) - and
a stand-in's Halo 3 sound's seconds (0: not one) */
#define H3_MENU_MUSIC_IN "sound\\sfx\\weapons\\pistol\\fire"
#define H3_MENU_MUSIC_LOOP "sound\\sfx\\weapons\\assault rifle\\fire"
/* (and its interface sounds: the cursor's, A, B, Start, the error's - h3_menu.c plays them -,
the scene's lightning and its air's loop) */
#define H3_MENU_SOUND_CURSOR "sound\\sfx\\weapons\\pistol\\dryfire"
#define H3_MENU_SOUND_ACCEPT "sound\\sfx\\weapons\\pistol\\eject"
#define H3_MENU_SOUND_BACK "sound\\sfx\\weapons\\weapon_pickup_ammo\\pistol_ammo"
#define H3_MENU_SOUND_START "sound\\sfx\\weapons\\sniper rifle\\sniper_2x_zoom"
#define H3_MENU_SOUND_ERROR "sound\\sfx\\weapons\\plasma rifle\\overheat"
#define H3_MENU_SOUND_CURSOR_HORIZONTAL "sound\\sfx\\weapons\\needler\\dryfire"
#define H3_MENU_SOUND_LIGHTNING "sound\\sfx\\weapons\\plasma grenade\\plasmagrenexpl"
#define H3_MENU_SOUND_AMBIENCE "sound\\sfx\\weapons\\rocket launcher\\fire"
float h3_sound_stand_in_seconds(
	char const *stand_in);

/* whether a permutation is one of Halo 3's (made by h3_sound.c) */
boolean h3_sound_permutation(
	struct sound_permutation const *permutation);

/* (h2_sound_cache_load's) a Halo 3 permutation made into the sound cache's
block: FALSE if it is not one */
boolean h3_sound_cache_load(
	struct sound_permutation *permutation,
	void *buffer,
	boolean *loaded);

#endif
