/*
CE_MAP_TAGS.H

A Custom Edition map's tags for a reader of its own (Halo 2 and Halo 3
modes' kit, port/linux/game/halo2/scene_pack_ce.c), read off the game's
thread by the game's own checks (ce_map_checks.c, ce_map_check): what the
check copied into its image of the tag cache - the map's tags, then its
resource maps' tags copied in after them and relocated, and what Halo PC
let be repaired as it is when the map loads (ce_repairs.c) - kept for the
reader rather than freed. A map the check refuses gives nothing, and the
reason.

The game's own state is left as it was: the map last checked to be opened
stays the one checked (its digests, its structure BSPs' references, the
message for a player, its mod data set), and no check of the game's runs
while this one does. Such a check tells the game nothing (no survey, no
console line, no note for the open map): it is only logged.

The lock is the checks' alone: the game thread's readers of what the last
check left (ce_checked_bsps, ce_checked_digests, ce_checked_stale,
ce_map_cache_version, as a map loads) do not take it. While this check
runs they could see its values, which are put back when it ends. That is
safe because the kit is made only in Halo 2 and Halo 3 modes, which open
no Custom Edition map of their own while it is made.
*/

#ifndef __CE_MAP_TAGS_H
#define __CE_MAP_TAGS_H
#pragma once

#include <stdint.h>

struct ce_map_tags
{
	/* the image (malloc's: ce_map_tags_free), whose first byte is at base,
	an Xbox address (CE_IMAGE_TAG_CACHE_BASE): the map's own tags
	(tags_size of them, with what ce_tags_tail read after them), then its
	resource maps' to size */
	unsigned char *data;
	uint32_t base;
	uint32_t size;
	uint32_t tags_size;
	/* its tag header's */
	uint32_t tag_instances;
	uint32_t scenario_tag_index;
	uint32_t checksum;
	int32_t tag_count;
	uint32_t model_data_file_offset;
	uint32_t model_data_size;
	uint32_t vertex_data_size;
	/* its cache file header's */
	uint32_t file_size;
	uint32_t header_checksum;
	char name[32];
	/* why it was refused ("" if it was not) */
	char reason[256];
};

/* the Custom Edition map (cache version 609) at path (the game's path, as
CreateFileA takes it: d:\maps_ce\...) checked as the game checks a map it
opens, its resource maps the maps folder's (map_family_resource), and its
tags kept in tags: 1, or 0 (tags->reason says why) if it is not one or is
refused */
int ce_map_tags_read(char const *path, char const *map_name, struct ce_map_tags *tags);
void ce_map_tags_free(struct ce_map_tags *tags);

#endif
