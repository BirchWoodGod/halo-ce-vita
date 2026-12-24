/*
MAP_SWAP_CACHE.H

A big-endian console's copies of a map's parts in its own byte order, kept
on its drive the first time a map loads, so that later loads read them as
they are instead of swapping them again (HALO_CONSOLE_MAP_SWAP_CACHE, the
setting console.map_swap_cache). The parts are the ones the game swaps in
place as they are read (source/cache/cache_files.c): the tag data (its
header, its index and every tag: tag_byte_swap.h) and each structure BSP.
Nothing else of a map is swapped where it lies: textures, sounds and
vertices are read in the map's own byte order as they are used. The map
itself is never written.

The game fills in what a copy is of; the console's port keeps the copies
(the Xbox 360's port/xbox360/src/x360_map_swap_cache.c). Only plain C types
cross: the port is compiled against the console's own SDK.
*/

#ifndef __MAP_SWAP_CACHE_H
#define __MAP_SWAP_CACHE_H

/* what a copy is of: a copy is used only when all of it matches */
struct map_swap_cache_part
{
	/* the map's file name, without .map ("bloodgulch") */
	char map_name[32];
	/* the map: a hash of its header (which has its own checksum), its
	file's size and last write time; and the swap code's version
	(tag_byte_swap_version) */
	unsigned long map_hash;
	unsigned long map_size;
	unsigned long swap_version;
	/* the part: where it is in the map's file, its size, and the Xbox
	address it is read to (the pointers in it are that address's) */
	unsigned long file_offset;
	unsigned long size;
	unsigned long address;
	/* 0 the tag data, 1 a structure BSP */
	unsigned long kind;
};

enum
{
	MAP_SWAP_CACHE_TAGS,
	MAP_SWAP_CACHE_STRUCTURE_BSP,
};

/* (defined by the console's port) */

/* whether console.map_swap_cache is on */
int map_swap_cache_enabled(void);

/* the part's copy read into destination (part->size bytes), checked whole
against what it is of and against its own hash; idle (may be NULL) is called
between reads. 0 when there is none, or it does not match: destination may
then hold anything, and the part is read from the map and swapped, as
without a cache */
int map_swap_cache_read(const struct map_swap_cache_part *part, void *destination, void (*idle)(void));

/* the part's swapped bytes kept for the next load, unless the drive is short
of room. load_milliseconds is what reading and swapping it took, for the
line that says what a later load saved */
void map_swap_cache_write(const struct map_swap_cache_part *part, const void *data,
	unsigned long load_milliseconds);

#endif
