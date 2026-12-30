/*
VITA_CE_TAGS.C

A Custom Edition map's tags and structure BSPs moved into the Xbox tag cache
(configure.py --vita-ce-maps; the game's HALO_CONSOLE_CE_MOVED_TAG_CACHE,
halo_port_features.h).

Such a map's tags hold addresses in a tag cache of the map's own: Custom
Edition's and Halo PC's at 0x40440000, an MCC Halo CE map's at 0x50000000
with each structure BSP ending at 0x54000000. The Vita has memory only in
the translated window, so the game reads the tags to the start of the Xbox
tag cache and each BSP to the top of it, and calls here before it reads
anything of them: every pointer in them is moved by the game's own walk of
the tag layouts (port/linux/game/halo2/tag_relocate.c, which Halo CE Vita
v1.1.3's source/port/tag_relocate.c became), and the scenario's structure BSP
references are given the addresses the BSPs are read to.

The game calls twice for a map, with the same bytes: once as it checks the
map and once as it loads it.
*/

#ifdef HALO_CUSTOM_EDITION

#include "cseries.h"
#include "cache/physical_memory_map.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ---------- the game's walk, compiled here */

/* (the walk's bits for an Xbox map's own tag cache, one per word of the
largest: no Xbox map is moved on the Vita, so none are kept) */
#undef TAG_CACHE_LARGEST_SIZE
#define TAG_CACHE_LARGEST_SIZE 0x100
#define H2_XA(pointer) ((unsigned long)(uintptr_t)XBOX_ADDRESS(pointer))
/* (the walk's bits for a Custom Edition map's tag cache, 704 KB while such a
map is loaded: the game's heap's) */
#define halo_custom_edition_memory_alloc vita_ce_tags_bits_alloc
#define halo_custom_edition_memory_free vita_ce_tags_bits_free

void *vita_ce_tags_bits_alloc(unsigned long bytes)
{
	void *bits = malloc(bytes);

	if (bits)
		memset(bits, 0, bytes);
	return bits;
}

void vita_ce_tags_bits_free(void *address)
{
	if (address)
		free(address);
}

#include "halo2/tag_relocate.c"

/* ---------- constants */

enum
{
	VITA_CE_TAG_HEADER_SIZE = 0x28,
	VITA_CE_TAG_INSTANCE_SIZE = 0x20,
	VITA_CE_TAG_INSTANCE_ADDRESS = 0x14,
	/* a scenario's structure BSP references: their count and address in
	the scenario, and each one's file offset, size and address */
	VITA_CE_SCENARIO_BSPS = 0x5A4,
	VITA_CE_BSP_REFERENCE_SIZE = 0x20,
	VITA_CE_MAXIMUM_BSPS = 32,
	VITA_CE_PAGE = 0x1000,
};

/* the Xbox tag cache (the game's physical_memory_map.h) */
#define VITA_CE_TAG_CACHE 0x803A6000UL
#define VITA_CE_TAG_CACHE_SIZE 0x01600000UL
/* where a Custom Edition or Halo PC map links its tags, and an MCC one */
#define VITA_CE_LINK_HALO_PC 0x40440000UL
#define VITA_CE_LINK_MCC 0x50000000UL

/* ---------- globals */

static struct
{
	/* where the map links its tags */
	unsigned long link;
	long bsp_count;
	struct
	{
		/* where it is read to, where the map links it, and its bytes */
		unsigned long placed, linked, size;
	} bsps[VITA_CE_MAXIMUM_BSPS];
} vita_ce_tags;

void vita_ce_mcc_hud(unsigned char *tags, unsigned long base, unsigned long size, unsigned char *instances,
	unsigned long tag_count);
void vita_ce_mcc_scripts(unsigned char *tags, unsigned long base, unsigned long size, unsigned long scenario_address);

/* ---------- private code */

static unsigned long word_at(void const *bytes)
{
	unsigned long word;

	memcpy(&word, bytes, 4);
	return word & 0xffffffffUL;
}

static void word_set(void *bytes, unsigned long word)
{
	uint32_t value = (uint32_t)word;

	memcpy(bytes, &value, 4);
}

/* count elements of size bytes at a linked address, in the tags as read: a
pointer to them, or NULL if they are not all in the tags */
static unsigned char *linked_pointer(unsigned char *tags, unsigned long tags_size, unsigned long link,
	unsigned long address, unsigned long count, unsigned long size)
{
	unsigned long offset = address - link;

	if (address < link || offset > tags_size || (size && count > (tags_size - offset) / size))
		return NULL;
	return tags + offset;
}

/* ---------- public code */

/* a map's tags, size bytes just read to the start of the tag cache: moved
there. FALSE: they are not tags this can move, and the map is refused */
boolean platform_ce_tags_read(void *tags, unsigned long size)
{
	unsigned char *bytes = tags;
	unsigned long link, scenario_index, tag_count, tags_end;
	unsigned char *instances, *scenario, *references;
	unsigned long bsp_count;
	long index;

	vita_ce_tags.bsp_count = 0;
	vita_ce_tags.link = 0;
	if (tags != xbox_pointer(VITA_CE_TAG_CACHE) || size < VITA_CE_TAG_HEADER_SIZE || size > VITA_CE_TAG_CACHE_SIZE)
		return FALSE;
	/* (the tag instances follow the tag header) */
	link = word_at(bytes) - VITA_CE_TAG_HEADER_SIZE;
	if (link != VITA_CE_LINK_HALO_PC && link != VITA_CE_LINK_MCC)
	{
		platform_log("custom edition: a map's tags are linked to %08lx: not moved", link);
		return FALSE;
	}
	/* the scenario's structure BSPs, before anything is moved: where the map
	links each, and where each is read to (the top of the tag cache, on a
	page) */
	scenario_index = word_at(bytes + 4) & 0xffff;
	tag_count = word_at(bytes + 12);
	instances = linked_pointer(bytes, size, link, word_at(bytes), tag_count, VITA_CE_TAG_INSTANCE_SIZE);
	if (!instances || scenario_index >= tag_count)
		return FALSE;
	scenario = linked_pointer(bytes, size, link,
		word_at(instances + scenario_index * VITA_CE_TAG_INSTANCE_SIZE + VITA_CE_TAG_INSTANCE_ADDRESS),
		1, VITA_CE_SCENARIO_BSPS + 12);
	if (!scenario)
		return FALSE;
	bsp_count = word_at(scenario + VITA_CE_SCENARIO_BSPS);
	references = linked_pointer(bytes, size, link, word_at(scenario + VITA_CE_SCENARIO_BSPS + 4), bsp_count,
		VITA_CE_BSP_REFERENCE_SIZE);
	if (bsp_count > VITA_CE_MAXIMUM_BSPS || (bsp_count && !references))
		return FALSE;
	tags_end = VITA_CE_TAG_CACHE + ((size + VITA_CE_PAGE - 1) & ~(unsigned long)(VITA_CE_PAGE - 1));
	for (index = 0; index < (long)bsp_count; index++)
	{
		unsigned char *reference = references + index * VITA_CE_BSP_REFERENCE_SIZE;
		unsigned long bsp_size = word_at(reference + 4);
		unsigned long placed;

		if (!bsp_size || bsp_size > VITA_CE_TAG_CACHE_SIZE)
			return FALSE;
		placed = (VITA_CE_TAG_CACHE + VITA_CE_TAG_CACHE_SIZE - bsp_size) & ~(unsigned long)(VITA_CE_PAGE - 1);
		if (placed < tags_end)
		{
			platform_log("custom edition: no room in the tag cache for a structure BSP of %lu bytes above %lu bytes "
				"of tags", bsp_size, size);
			return FALSE;
		}
		vita_ce_tags.bsps[index].placed = placed;
		vita_ce_tags.bsps[index].linked = word_at(reference + 8);
		vita_ce_tags.bsps[index].size = bsp_size;
	}
	if (!halo_tag_relocate_linked_tags(tags, size, link, VITA_CE_TAG_CACHE_SIZE))
	{
		platform_log("custom edition: no memory to move a map's tags");
		return FALSE;
	}
	if (halo_tag_relocate_anomalies())
	{
		platform_log("custom edition: a map's tags are not consistent (%lu places): not moved",
			halo_tag_relocate_anomalies());
		return FALSE;
	}
	for (index = 0; index < (long)bsp_count; index++)
		word_set(references + index * VITA_CE_BSP_REFERENCE_SIZE + 8, vita_ce_tags.bsps[index].placed);
	vita_ce_tags.link = link;
	vita_ce_tags.bsp_count = (long)bsp_count;
	/* (an MCC map's HUD, laid out for a screen twice the Xbox's: vita_ce_hud.c) */
	if (link == VITA_CE_LINK_MCC)
	{
		vita_ce_mcc_hud(bytes, VITA_CE_TAG_CACHE, size, instances, tag_count);
		/* (and its script nodes, an array larger than the game's: vita_ce_scripts.c) */
		vita_ce_mcc_scripts(bytes, VITA_CE_TAG_CACHE, size,
			word_at(instances + scenario_index * VITA_CE_TAG_INSTANCE_SIZE + VITA_CE_TAG_INSTANCE_ADDRESS));
	}
	return TRUE;
}

/* a structure BSP of the map, size bytes just read to base_address (where
platform_ce_tags_read said): its pointers moved from where the map links it.
FALSE: not one of the map's, or not consistent */
boolean platform_ce_bsp_read(void *bsp, unsigned long size, unsigned long base_address)
{
	long index;

	for (index = 0; index < vita_ce_tags.bsp_count; index++)
	{
		if (vita_ce_tags.bsps[index].placed == base_address && vita_ce_tags.bsps[index].size == size)
			break;
	}
	if (index >= vita_ce_tags.bsp_count || bsp != xbox_pointer(base_address))
		return FALSE;
	/* (first to where it would be had the map linked it here, then with the
	tags: the walk's two steps for a BSP linked apart from its tags) */
	halo_tag_relocate_linked_structure_bsp_rebase(bsp, size, vita_ce_tags.bsps[index].linked,
		vita_ce_tags.link + (base_address - VITA_CE_TAG_CACHE));
	if (halo_tag_relocate_anomalies())
		return FALSE;
	halo_tag_relocate_linked_structure_bsp(xbox_pointer(VITA_CE_TAG_CACHE), bsp, size);
	return !halo_tag_relocate_anomalies();
}

#endif
