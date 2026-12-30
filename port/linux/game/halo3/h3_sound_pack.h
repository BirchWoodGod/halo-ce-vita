/*
H3_SOUND_PACK.H

A Halo 3 level's sounds made on a PC for a build with no XMA2 decoder (the
Vita): the sound pack, <level>.h3sound in the level's compiled folder
(vitamaps/halo3/<level>/, h3_vita_maps.c), beside the pixel pack, the tag
image and the bind (h3_sound_pack.c says what it holds).

The PC writes it from the player's Xbox 360 map, every permutation of the
map's sound gestalt that a sound tag names decoded from its XMA2 and made Xbox
ADPCM at its own rate and channels. A build without the decoder reads a
permutation's bytes from it when the sound first plays (h3_sound1.c) and the
mixer plays them as they are.
*/

#ifndef __H3_SOUND_PACK_H
#define __H3_SOUND_PACK_H

#include "cseries.h"

struct h3_cache;

enum
{
	/* the maker's version: raised when the bytes it writes for a map change */
	H3_SOUND_PACK_VERSION = 1,
};

/* ---------- the PC's maker */

/* (h3_sound.c, a copy of the PC's --make-vita-maps with
HALO_H3_SOUND_PACK_WRITE) the pack of the level's map written to path, and
the sounds it names in shared.map added to the shared pack at shared_path
(paths of the computer's own; shared_path NULL: the level's pack holds them
all): TRUE made, else why; what it holds, for the manifest, into summary */
boolean h3_sound_pack_write(
	struct h3_cache *cache,
	char const *map_name,
	char const *path,
	char const *shared_path,
	char *summary,
	long summary_size,
	char *why,
	long why_size);

/* ---------- the reader (a build with no XMA2 decoder) */

/* whether the level has a pack in its compiled folder (the file is there:
its header is read by h3_sound_pack_open) */
boolean h3_sound_pack_present(
	char const *map_name);
/* the level's pack opened, its header checked against the card's map (its
size and check, as the folder's manifest gives them) and the gestalt's
permutation count, its index read, its shared sounds found in the shared
pack (vitamaps/halo3/sounds/shared.h3sound): FALSE (why) if it is not this
map's */
boolean h3_sound_pack_open(
	char const *map_name,
	long permutation_count,
	char *why,
	long why_size);
void h3_sound_pack_close(void);
boolean h3_sound_pack_is_open(void);
/* a permutation's Xbox ADPCM in the pack: its bytes and channels (0: none) */
unsigned long h3_sound_pack_bytes(
	long permutation,
	int *channels);
/* its bytes read into out (at least h3_sound_pack_bytes; any thread) */
boolean h3_sound_pack_read(
	long permutation,
	void *out,
	unsigned long size);

/* ---------- the sound pool (a build with no XMA2 decoder) */

/* one block of memory of its own (not the C heap) for the permutations read:
made once (bytes), its parts given and taken back; NULL when full */
boolean h3_sound_pool_make(
	unsigned long bytes);
void *h3_sound_pool_alloc(
	unsigned long bytes);
void h3_sound_pool_free(
	void *pointer);
unsigned long h3_sound_pool_size(void);

#endif
