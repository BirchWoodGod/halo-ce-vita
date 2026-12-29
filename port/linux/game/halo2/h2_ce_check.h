/*
H2_CE_CHECK.H

(port) The tag check of the Custom Edition reader (scene_pack_ce.c), which
builds Halo 2 mode's kit from a Custom Edition map or MCC's own Halo 1 map:
what it gives the check, and the check (h2_ce_check.c), made of the game's
own validator (port/common/content/game/tag_validate.c, Halo PC's layout).
*/

#ifndef __H2_CE_CHECK_H
#define __H2_CE_CHECK_H

#include "cseries.h"

enum
{
	/* the largest tag cache the reader loads a map's tags in (an
	OpenSauce map's with its memory upgrade; a Custom Edition map's is
	0x01700000) */
	TAG_VALIDATE_MAXIMUM_TAG_CACHE_SIZE = 0x02280000,
	/* the most file ranges the reader gives */
	MAXIMUM_TAG_VALIDATE_FILE_RANGES = 4
};

/* bytes a tag's data in a file may be at: offset to offset + size (a
Custom Edition map's offsets count in one space of several files: the map,
bitmaps.map, sounds.map) */
struct tag_validate_file_range
{
	unsigned long offset;
	unsigned long size;
};

/* a range at this offset says the map's sounds may be streams of MCC's
CELT banks (MCC's own maps), within the range's size */
#define TAG_VALIDATE_MCC_CELT_STREAMS 0xFFFFFFFFUL

/* A map's tags, loaded and converted by the reader and moved where they
are (tag_header, loaded_size of them in a tag cache of tag_cache_size),
checked as the game checks a Custom Edition map's, with the game's own
check state kept as it was. file_ranges[0] is the map's own file. The
corrections made into corrections (if not NULL); FALSE if the tags are
refused. */
boolean tag_validate_custom_edition_tags_isolated(
	void *tag_header,
	long loaded_size,
	unsigned long tag_cache_size,
	struct tag_validate_file_range const *file_ranges,
	short file_range_count,
	char const *map_name,
	long *corrections);

#endif
