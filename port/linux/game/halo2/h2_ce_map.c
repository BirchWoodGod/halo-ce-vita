/*
H2_CE_MAP.C

(port) The Halo 1 map Halo 2 and Halo 3 modes make their kit from, when it
is a Custom Edition map (cache version 609) or one of MCC's own Halo 1
maps (version 13), read for the kit's builder (scene_pack_ce.c) by the
game's own readers of those maps (h2_ce_map.h):

- a Custom Edition map by the game's checks (port/linux/game/
  ce_map_checks.c, ce_map_tags_read): what the game checks before it opens
  any Custom Edition map - the header, the tag index, the scenario and its
  structure BSPs, the resource maps' tags copied in and relocated, every
  bitmap, sound, model, shader, animation graph and HUD the game reads -
  with Halo PC's leniencies repaired as when it loads (ce_repairs.c);
- an MCC map by the game's MCC reader (port/common/mcc/game/mcc_cache_format.c,
  mcc_cache_load): its header, tag index, scenario, BSPs and external
  bitmaps and sounds against the file.

Either way the tags are then the kit's alone, in its own memory, off the
game's thread, and checked again against Halo PC's tag layout once they
are made what the builder reads (h2_ce_check.c). What is here is only
what lies between: the map's header read for its identity, and the tags'
pixels and samples given offsets in one space over the map and the files
beside it (h2_ce_map_combine).

The map's formats as Reclaimers' c20 describes them (the cache file
header, the tag data header, the tag instances; a bitmap's data, a sound's
pitch ranges and permutations).
*/

#include "cseries.h"

#include "cache_file_formats.h"
#include "h2_ce_map.h"
#include "../ce_map_tags.h"
#include "../content_map_header.h"
#include "../mcc_cache_format.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

/* ---------- constants */

enum
{
	/* the cache file header (c20: map file header) */
	HEADER_BYTES = 0x800,
	HEADER_NAME_OFFSET = 0x20,
	HEADER_NAME_BYTES = 0x20,
	HEADER_CHECKSUM_OFFSET = 0x64,

	/* the tag data header (c20: tag data header, Custom Edition's) and a
	tag instance */
	TAG_HEADER_BYTES = 0x28,
	TAG_HEADER_INSTANCES_OFFSET = 0x00,
	INSTANCE_BYTES = 0x20,
	INSTANCE_GROUP_OFFSET = 0x00,
	INSTANCE_NAME_OFFSET = 0x10,
	INSTANCE_ADDRESS_OFFSET = 0x14,
	MAXIMUM_TAGS = 0x10000,

	GROUP_BITMAP = 0x6269746d, /* 'bitm' */
	GROUP_SOUND = 0x736e6421,  /* 'snd!' */

	/* a tag block (count, address, definition) and a tag data (size,
	flags, file offset, address, definition) */
	BLOCK_BYTES = 12,
	DATA_FLAGS_OFFSET = 4,
	DATA_FILE_OFFSET_OFFSET = 8,

	/* a bitmap tag's bitmaps, and one's flags and pixels' offset */
	BITMAP_BITMAPS_OFFSET = 0x60,
	BITMAP_BYTES = 0x30,
	BITMAP_FLAGS_OFFSET = 0x0e,
	BITMAP_PIXELS_OFFSET_OFFSET = 0x18,
	/* (Halo PC's: its pixels are in bitmaps.map) */
	BITMAP_EXTERNAL_FLAG = 0x100,

	/* a sound's pitch ranges, a pitch range's permutations, and a
	permutation's samples */
	SOUND_PITCH_RANGES_OFFSET = 0x98,
	PITCH_RANGE_BYTES = 0x48,
	PITCH_RANGE_PERMUTATIONS_OFFSET = 0x3c,
	PERMUTATION_BYTES = 0x7c,
	PERMUTATION_SAMPLES_OFFSET = 0x40,
	/* (Halo PC's: its samples are in sounds.map) */
	SAMPLES_EXTERNAL_FLAG = 1,

	/* the most of one block this reads */
	MAXIMUM_ELEMENTS = 0x10000,
};

/* ---------- private code */

/* the readers' adapters over a cache_file_source */
static int mcc_source_read(void *context, uint32_t offset, uint32_t size, void *out)
{
	struct cache_file_source *source = context;

	return source->read(source->context, offset, size, out);
}

/* ---------- public code */

unsigned char *h2_ce_tags_at(
	struct h2_ce_map_tags const *tags,
	uint32_t address,
	uint32_t size)
{
	uint32_t offset = address - tags->linked_address;

	if (address < tags->linked_address || offset > tags->bytes || size > tags->bytes - offset)
		return NULL;
	return tags->data + offset;
}

unsigned char *h2_ce_tags_block(
	struct h2_ce_map_tags const *tags,
	unsigned char const *field,
	uint32_t element_size,
	uint32_t *count)
{
	uint32_t elements = h2_ce_u32(field);
	unsigned char *first;

	/* (a block that is empty, too long or not all in the tags is no block:
	its count is 0 whenever this gives NULL) */
	*count = 0;
	if (elements == 0 || elements > MAXIMUM_ELEMENTS ||
		!(first = h2_ce_tags_at(tags, h2_ce_u32(field + 4), elements * element_size)))
	{
		return NULL;
	}
	*count = elements;
	return first;
}

unsigned char *h2_ce_tags_instance(
	struct h2_ce_map_tags const *tags,
	int32_t index)
{
	unsigned char *header = h2_ce_tags_at(tags, tags->linked_address, TAG_HEADER_BYTES);
	unsigned char *instances;

	if (!header || index < 0 || index >= tags->tag_count || tags->tag_count > MAXIMUM_TAGS ||
		!(instances = h2_ce_tags_at(tags, h2_ce_u32(header + TAG_HEADER_INSTANCES_OFFSET),
			(uint32_t)tags->tag_count * INSTANCE_BYTES)))
	{
		return NULL;
	}
	return instances + (uint32_t)index * INSTANCE_BYTES;
}

unsigned char *h2_ce_tags_root(
	struct h2_ce_map_tags const *tags,
	int32_t index,
	uint32_t size)
{
	unsigned char *instance = h2_ce_tags_instance(tags, index);

	return instance ? h2_ce_tags_at(tags, h2_ce_u32(instance + INSTANCE_ADDRESS_OFFSET), size) : NULL;
}

char const *h2_ce_tags_name(
	struct h2_ce_map_tags const *tags,
	int32_t index)
{
	unsigned char *instance = h2_ce_tags_instance(tags, index);
	uint32_t address, offset;

	if (!instance)
		return NULL;
	address = h2_ce_u32(instance + INSTANCE_NAME_OFFSET);
	offset = address - tags->linked_address;
	if (address < tags->linked_address || offset >= tags->bytes ||
		!memchr(tags->data + offset, 0, tags->bytes - offset))
	{
		return NULL;
	}
	return (char const *)tags->data + offset;
}

boolean h2_ce_map_identify(
	struct cache_file_source *source,
	struct h2_ce_map_identity *identity)
{
	unsigned char header[HEADER_BYTES];
	struct content_map_info info;

	memset(identity, 0, sizeof(*identity));
	if (source->size < HEADER_BYTES || !source->read(source->context, 0, HEADER_BYTES, header) ||
		!content_map_probe(header, HEADER_BYTES, &info) || info.footer != 1 || info.compressed)
	{
		return FALSE;
	}
	if (info.family == CONTENT_MAP_FAMILY_MCC)
	{
		/* (MCC's Halo 2 and Halo 3 maps are version 13 too) */
		if (mcc_cache_other_game(header, HEADER_BYTES))
			return FALSE;
		identity->mcc = TRUE;
	}
	else if (info.family != CONTENT_MAP_FAMILY_CUSTOM_EDITION)
		return FALSE;
	identity->file_size = source->size;
	identity->tag_data_offset = info.tag_data_offset;
	identity->tag_data_size = info.tag_data_size;
	identity->checksum = h2_ce_u32(header + HEADER_CHECKSUM_OFFSET);
	identity->scenario_type = (short)info.type;
	memcpy(identity->name, header + HEADER_NAME_OFFSET, HEADER_NAME_BYTES);
	identity->name[HEADER_NAME_BYTES] = 0;
	if (identity->tag_data_offset < HEADER_BYTES || identity->tag_data_size < TAG_HEADER_BYTES ||
		identity->tag_data_offset > identity->file_size ||
		identity->tag_data_size > identity->file_size - identity->tag_data_offset)
	{
		return FALSE;
	}
	return TRUE;
}

uint32_t h2_ce_map_resource_maps_needed(
	struct h2_ce_map_identity const *identity)
{
	/* (the bloodgulch.map the kit takes is Custom Edition's own, which
	takes tags from all three of its resource maps: its bitmaps, its sounds
	and its strings and fonts. MCC's map holds its tags whole. Which of a
	map's tags a resource map holds is the game's check's to say, as it
	reads them, ce_resources.c) */
	if (identity->mcc)
		return 0;
	return (1UL << _resource_map_bitmaps) | (1UL << _resource_map_sounds) | (1UL << _resource_map_locale);
}

boolean h2_ce_map_load(
	char const *path,
	char const *map_name,
	struct cache_file_source *source,
	struct h2_ce_map_identity const *identity,
	unsigned char *buffer,
	uint32_t room,
	struct h2_ce_map_tags *tags,
	char *why,
	long why_size)
{
	memset(tags, 0, sizeof(*tags));
	tags->data = buffer;
	if (!identity->mcc)
	{
		struct ce_map_tags checked;

		if (!ce_map_tags_read(path, map_name, &checked))
		{
			snprintf(why, (size_t)why_size, "%s", checked.reason);
			return FALSE;
		}
		if (checked.size > room)
		{
			snprintf(why, (size_t)why_size, "its tags (%lu bytes) are more than the room for them (%lu)",
				(unsigned long)checked.size, (unsigned long)room);
			ce_map_tags_free(&checked);
			return FALSE;
		}
		memcpy(buffer, checked.data, checked.size);
		tags->linked_address = checked.base;
		tags->bytes = checked.size;
		tags->resource_tag_bytes = checked.size - checked.tags_size;
		tags->tag_count = checked.tag_count;
		tags->model_data_offset = checked.model_data_file_offset;
		tags->model_index_data_offset = checked.vertex_data_size;
		tags->model_data_bytes = checked.model_data_size;
		ce_map_tags_free(&checked);
	}
	else
	{
		struct mcc_cache_source mcc;
		struct mcc_cache_report *report = malloc(sizeof(*report));
		enum mcc_cache_status status;
		uint32_t index;

		if (!report)
		{
			snprintf(why, (size_t)why_size, "there is no memory to read it");
			return FALSE;
		}
		mcc.context = source;
		mcc.read = mcc_source_read;
		mcc.size = source->size;
		status = mcc_cache_load(&mcc, buffer, room, report);
		if (status != MCC_CACHE_OK)
		{
			snprintf(why, (size_t)why_size, "%s (tag %lu, 0x%08lX)", mcc_cache_status_string(status),
				(unsigned long)report->problem_tag, (unsigned long)report->problem_location);
			free(report);
			return FALSE;
		}
		tags->linked_address = report->tag_base;
		tags->bytes = report->identity.tag_data_size;
		tags->tag_count = (int32_t)report->tag_count;
		tags->model_data_offset = report->model_file_offset;
		tags->model_index_data_offset = report->model_vertex_bytes;
		tags->model_data_bytes = report->model_bytes;
		tags->bsp_count = report->bsp_count < H2_CE_MAP_MAXIMUM_BSPS ? (long)report->bsp_count : H2_CE_MAP_MAXIMUM_BSPS;
		for (index = 0; index < (uint32_t)tags->bsp_count; index++)
		{
			tags->bsps[index].file_offset = report->bsps[index].file_offset;
			tags->bsps[index].size = report->bsps[index].size;
			tags->bsps[index].linked_address = report->bsps[index].address;
			tags->bsps[index].vertices_offset = report->bsps[index].vertex_file_offset;
			tags->bsps[index].vertices_size = report->bsps[index].vertex_bytes;
		}
		free(report);
	}
	return TRUE;
}

void h2_ce_map_combine(
	struct h2_ce_map_tags const *tags,
	uint32_t bitmaps_offset,
	uint32_t sounds_offset)
{
	int32_t index;

	for (index = 0; index < tags->tag_count; index++)
	{
		unsigned char const *instance = h2_ce_tags_instance(tags, index);
		uint32_t group, address;

		if (!instance)
			return;
		group = h2_ce_u32(instance + INSTANCE_GROUP_OFFSET);
		address = h2_ce_u32(instance + INSTANCE_ADDRESS_OFFSET);
		if (group == GROUP_BITMAP)
		{
			/* each bitmap whose pixels bitmaps.map holds: its offset made
			one past bitmaps_offset, and the flag that said so cleared */
			unsigned char *tag = h2_ce_tags_at(tags, address, BITMAP_BITMAPS_OFFSET + BLOCK_BYTES);
			unsigned char *bitmap;
			uint32_t count, k;

			if (!tag || !(bitmap = h2_ce_tags_block(tags, tag + BITMAP_BITMAPS_OFFSET, BITMAP_BYTES, &count)))
				continue;
			for (k = 0; k < count; k++, bitmap += BITMAP_BYTES)
			{
				uint16_t flags = h2_ce_u16(bitmap + BITMAP_FLAGS_OFFSET);

				if (!(flags & BITMAP_EXTERNAL_FLAG))
					continue;
				h2_ce_put_u32(bitmap + BITMAP_PIXELS_OFFSET_OFFSET, h2_ce_u32(bitmap + BITMAP_PIXELS_OFFSET_OFFSET) + bitmaps_offset);
				h2_ce_put_u16(bitmap + BITMAP_FLAGS_OFFSET, (uint16_t)(flags & ~BITMAP_EXTERNAL_FLAG));
			}
		}
		else if (group == GROUP_SOUND)
		{
			/* each permutation whose samples sounds.map holds: the same,
			past sounds_offset */
			unsigned char *tag = h2_ce_tags_at(tags, address, SOUND_PITCH_RANGES_OFFSET + BLOCK_BYTES);
			unsigned char *range;
			uint32_t range_count, r;

			if (!tag || !(range = h2_ce_tags_block(tags, tag + SOUND_PITCH_RANGES_OFFSET, PITCH_RANGE_BYTES, &range_count)))
				continue;
			for (r = 0; r < range_count; r++, range += PITCH_RANGE_BYTES)
			{
				unsigned char *permutation;
				uint32_t count, k;

				if (!(permutation = h2_ce_tags_block(tags, range + PITCH_RANGE_PERMUTATIONS_OFFSET, PERMUTATION_BYTES, &count)))
					continue;
				for (k = 0; k < count; k++, permutation += PERMUTATION_BYTES)
				{
					unsigned char *samples = permutation + PERMUTATION_SAMPLES_OFFSET;
					uint32_t flags = h2_ce_u32(samples + DATA_FLAGS_OFFSET);

					if (!(flags & SAMPLES_EXTERNAL_FLAG))
						continue;
					h2_ce_put_u32(samples + DATA_FILE_OFFSET_OFFSET, h2_ce_u32(samples + DATA_FILE_OFFSET_OFFSET) + sounds_offset);
					h2_ce_put_u32(samples + DATA_FLAGS_OFFSET, flags & ~(uint32_t)SAMPLES_EXTERNAL_FLAG);
				}
			}
		}
	}
}
