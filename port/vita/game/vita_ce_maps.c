/*
VITA_CE_MAPS.C

The Vita's side of the game's Custom Edition map loader (configure.py
--vita-ce-maps: HALO_CUSTOM_EDITION with a console's switches, the game's
halo_port_features.h), as warthog-xbox's port/xbox/src/xbox_ce_files.c is the
original Xbox's.

A Custom Edition map's tags are linked to a tag cache of their own at
0x40440000. The Vita's memory is the translated window alone (host/
vita_memory.c): nothing can be mapped there, so no such map is opened yet
(the platform layer's platform_ce_tag_cache_ready stays 0, and
platform_ce_alias here: the game refuses the map and says so). What the
loader asks of a console while one loads is answered from the C heap.
*/

#ifdef HALO_CUSTOM_EDITION

#include "cseries.h"
#include "bitmaps/bitmap_group.h"

#include <stdlib.h>

/* 1 once a Custom Edition map's tag cache is the console's own
(HALO_CONSOLE_CE_SHARED_TAG_CACHE): not yet */
int platform_ce_alias = 0;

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

/* the load's own memory (its checks' buffers, its model data), and the
bitmaps' stand-in list that outlives it */
void *platform_ce_scratch_malloc(size_t size)
{
	return malloc(size);
}

void platform_ce_scratch_free(void *address)
{
	free(address);
}

void *platform_ce_heap_realloc(void *address, size_t size)
{
	return realloc(address, size);
}

/* a bitmap of a Custom Edition map whose pixels were just read (the game's
xbox_texture_cache.c): left as Halo PC laid it out */
void platform_ce_bitmap_loaded(struct bitmap_data *bitmap)
{
	(void)bitmap;
}

/* whether a HUD meter's bitmap still has Halo PC's channels: every one does,
as on the desktop builds (the game's ce_hud.c) */
boolean platform_ce_meter_in_pc_channels(struct bitmap_data const *bitmap)
{
	extern boolean ce_hud_bitmap_is_meter(void const *bitmap);

	return ce_hud_bitmap_is_meter(bitmap);
}

#endif
