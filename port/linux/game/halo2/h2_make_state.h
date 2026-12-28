/*
H2_MAKE_STATE.H

State that a Halo 2 or Halo 3 level's make leaves for the game outside the
tag cache: a module's table of the level's water, its object physics kinds,
its soft ceiling walls. A dedicated server that keeps its levels
(h2_level_keep.c) puts a kept level back without making it. Every block
registered here is saved with the kept level and put back with it, so the
game reads what the make would have left.

A module whose make writes a static the game reads later registers it,
beside its definition:

	static struct water h3_waters_live[64];
	static long h3_water_count_live;
	H2_MAKE_STATE(h3_waters_live);
	H2_MAKE_STATE(h3_water_count_live);

A block is plain data: no pointers (a kept level comes back in another run).
It must be all the make's: what is put back is the whole block as the make
left it. tools/level_keep_audit.py finds a static the make writes that no
block covers: it compares the program's memory after a kept level and after
a made one.
*/

#ifndef H2_MAKE_STATE_H
#define H2_MAKE_STATE_H

void h2_make_state_register(void *block, unsigned long size, char const *name);

#define H2_MAKE_STATE_JOIN2(a, b) a##b
#define H2_MAKE_STATE_JOIN(a, b) H2_MAKE_STATE_JOIN2(a, b)
#define H2_MAKE_STATE(block) H2_MAKE_STATE_SIZE(block, sizeof(block))
/* (a struct's fields first..last alone: the make's part of a module's state) */
#define H2_MAKE_STATE_FIELDS(object, first, last) \
	__attribute__((constructor)) static void H2_MAKE_STATE_JOIN(h2_make_state_at_, __COUNTER__)(void) \
	{ \
		h2_make_state_register((void *)&(object).first, \
			(unsigned long)((char const *)(&(object).last + 1) - (char const *)&(object).first), #object "." #first ".." #last); \
	}
#define H2_MAKE_STATE_SIZE(block, size) \
	__attribute__((constructor)) static void H2_MAKE_STATE_JOIN(h2_make_state_at_, __COUNTER__)(void) \
	{ \
		h2_make_state_register((void *)&(block), (unsigned long)(size), #block); \
	}

#endif
