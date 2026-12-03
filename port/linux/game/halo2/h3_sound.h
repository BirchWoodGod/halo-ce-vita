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
