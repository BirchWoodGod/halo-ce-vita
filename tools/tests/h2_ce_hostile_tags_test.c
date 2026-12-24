/* tools/test_halo2_kit_hostile_tags.py's program: the Halo 2 kit reader's
walks over a map's tags (port/linux/game/halo2/h2_ce_hud.c, h2_ce_convert.c,
h2_ce_map.c) given tags made up to lie, each a tag whose block says it has
one element at an address outside the tags (as an MCC map's HUD can and
still pass its reader's checks). Each case prints its name and "ok" if the
walks come through it; one that reads outside the tags stops the program.

	h2_ce_hostile_tags_test <case>
	cases: crosshairs, weapon-numbers, unit-overlays, unit-meters,
	grenade-overlays, bitmaps, pitch-ranges, permutations, block */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "h2_ce_map.h"
#include "../ce_map_tags.h"
#include "../mcc_cache_format.h"

/* (the readers h2_ce_map.c calls to load a map, which these cases do not) */
int ce_map_tags_read(char const *path, char const *map_name, struct ce_map_tags *tags)
{
	(void)path;
	(void)map_name;
	(void)tags;
	return 0;
}

void ce_map_tags_free(struct ce_map_tags *tags)
{
	(void)tags;
}

enum mcc_cache_status mcc_cache_load(struct mcc_cache_source const *source, void *tag_data, size_t capacity,
	struct mcc_cache_report *report)
{
	(void)source;
	(void)tag_data;
	(void)capacity;
	(void)report;
	return (enum mcc_cache_status)1;
}

char const *mcc_cache_other_game(void const *header, size_t header_bytes)
{
	(void)header;
	(void)header_bytes;
	return NULL;
}

char const *mcc_cache_status_string(enum mcc_cache_status status)
{
	(void)status;
	return "";
}

enum
{
	BASE = 0x40440000,
	ROOM = 0x4000,
	INSTANCES = 0x28,
	ROOT = 0x100,
	/* outside the tags */
	LYING_ADDRESS = 0x1234,
};

static unsigned char tag_area[ROOM];

static void put(uint32_t offset, uint32_t value)
{
	h2_ce_put_u32(tag_area + offset, value);
}

/* one tag of group, its root at ROOT, with a block at field in it of one
element at LYING_ADDRESS; or, with inner, a block of one element in the tags
at ROOT + 0x1000 whose own block at inner lies */
static void one_tag(struct h2_ce_map_tags *tags, char const *group, uint32_t field, long inner)
{
	memset(tag_area, 0, sizeof(tag_area));
	memset(tags, 0, sizeof(*tags));
	tags->data = tag_area;
	tags->bytes = ROOM;
	tags->linked_address = BASE;
	tags->tag_count = 1;
	put(0, BASE + INSTANCES);
	put(INSTANCES, ((uint32_t)group[0] << 24) | ((uint32_t)group[1] << 16) | ((uint32_t)group[2] << 8) | (uint32_t)group[3]);
	put(INSTANCES + 0x0c, 0xe1740000);
	put(INSTANCES + 0x14, BASE + ROOT);
	put(ROOT + field, 1);
	if (inner < 0)
		put(ROOT + field + 4, LYING_ADDRESS);
	else
	{
		put(ROOT + field + 4, BASE + ROOT + 0x1000);
		put(ROOT + 0x1000 + (uint32_t)inner, 1);
		put(ROOT + 0x1000 + (uint32_t)inner + 4, LYING_ADDRESS);
	}
}

int main(int argc, char **argv)
{
	struct h2_ce_map_tags tags;
	struct h2_ce_hud_report hud;
	struct h2_ce_conversion conversion;
	char const *name = argc > 1 ? argv[1] : "";

	if (!strcmp(name, "block"))
	{
		/* (a block not in the tags: none, and no elements) */
		uint32_t count = 99;
		unsigned char field[12] = { 0 };

		one_tag(&tags, "wphi", 0, -1);
		h2_ce_put_u32(field, 1);
		h2_ce_put_u32(field + 4, LYING_ADDRESS);
		if (h2_ce_tags_block(&tags, field, 0x6c, &count) || count != 0)
			return 1;
		h2_ce_put_u32(field + 4, BASE + ROOM - 0x10);
		if (h2_ce_tags_block(&tags, field, 0x6c, &count) || count != 0)
			return 1;
	}
	else if (!strcmp(name, "crosshairs"))
		one_tag(&tags, "wphi", 0x84, -1);
	else if (!strcmp(name, "crosshair-items"))
		one_tag(&tags, "wphi", 0x84, 0x34);
	else if (!strcmp(name, "weapon-numbers"))
		one_tag(&tags, "wphi", 0x78, -1);
	else if (!strcmp(name, "unit-overlays"))
		one_tag(&tags, "unhi", 0x3a4, -1);
	else if (!strcmp(name, "unit-meters"))
		one_tag(&tags, "unhi", 0x3cc, -1);
	else if (!strcmp(name, "grenade-overlays"))
		one_tag(&tags, "grhi", 0x15c, -1);
	else if (!strcmp(name, "bitmaps"))
		one_tag(&tags, "bitm", 0x60, -1);
	else if (!strcmp(name, "pitch-ranges"))
		one_tag(&tags, "snd!", 0x98, -1);
	else if (!strcmp(name, "permutations"))
		one_tag(&tags, "snd!", 0x98, 0x3c);
	else
	{
		fprintf(stderr, "no case %s\n", name);
		return 2;
	}
	if (strcmp(name, "block"))
	{
		h2_ce_hud_convert(&tags, TRUE, &hud);
		h2_ce_hud_convert(&tags, FALSE, &hud);
		h2_ce_convert(&tags, &conversion);
		h2_ce_map_combine(&tags, 0x10000000, 0x20000000);
	}
	printf("%s ok\n", name);
	return 0;
}
