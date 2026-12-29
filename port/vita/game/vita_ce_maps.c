/*
VITA_CE_MAPS.C

The Vita's side of the game's Custom Edition map loader (configure.py
--vita-ce-maps: HALO_CUSTOM_EDITION with a console's switches, the game's
halo_port_features.h), as warthog-xbox's port/xbox/src/xbox_ce_files.c is the
original Xbox's.

A Custom Edition map's tags are linked to a tag cache of their own at
0x40440000 (an MCC Halo CE map's to 0x50000000). The Vita's memory is the
translated window alone (host/vita_memory.c): nothing can be mapped there. So
the tag cache such a map loads into is the Xbox's own, in the window
(HALO_CONSOLE_CE_SHARED_TAG_CACHE, as on the original Xbox), and the map's
tags and structure BSPs are moved to it as they are read
(HALO_CONSOLE_CE_MOVED_TAG_CACHE: vita_ce_tags.c). What the loader asks of a
console while one loads is answered from the C heap.
*/

#ifdef HALO_CUSTOM_EDITION

#include "cseries.h"

#include <stdlib.h>

/* 1: a Custom Edition map's tag cache is the console's own
(HALO_CONSOLE_CE_SHARED_TAG_CACHE), and the map is checked as it loads */
int platform_ce_alias = 1;

/* (the platform layer's, the game's xbox_memory.c: whether there is a tag
cache for such a map; the Xbox's, always) */
extern int platform_ce_tag_cache_ready;

static void __attribute__((constructor)) vita_ce_maps_ready(void)
{
	platform_ce_tag_cache_ready = 1;
}

/* a map's load, from before it is checked to before anything of it is
drawn: nothing is lent for it */
void platform_ce_load_begin(void)
{
}

void platform_ce_load_end(void)
{
}

/* the whole tag cache the map's, before its tags are read */
void platform_ce_alias_whole(void)
{
}

/* the end of the room the loader may fill below the map's structure BSPs */
unsigned long platform_ce_room_end(unsigned long end_free)
{
	return end_free;
}

/* the load's own memory (its checks' buffers, its model data whole when
there is room for it): the game's heap's, asked without the halt a full heap
is on the Vita (the game's xbox_heap.c), so the loader gets its NULL and
reads the model data through its two small windows instead */
void *xbox_heap_try_allocate(size_t size);
void xbox_heap_free(void *pointer);

void *platform_ce_scratch_malloc(size_t size)
{
	return xbox_heap_try_allocate(size);
}

void platform_ce_scratch_free(void *address)
{
	xbox_heap_free(address);
}

/* (the bitmaps' stand-in list, which outlives the load) */
void *platform_ce_heap_realloc(void *address, size_t size)
{
	return realloc(address, size);
}

#endif
