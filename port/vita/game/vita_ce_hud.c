/*
VITA_CE_HUD.C

An MCC Halo CE map's HUD laid out as the game's Custom Edition maps' HUD
expects it (configure.py --vita-ce-maps; called by vita_ce_tags.c once the
map's tags are moved, before the game reads them).

MCC lays its HUD out on a screen twice the Xbox's each way (960 lines for
480): a placement's anchor offset is doubled unless it is flagged for the
high resolution scale, the HUD number's spacing and the damage indicators'
offsets are doubled, and every element is drawn at half its placement's
scale, a quarter if its bitmap has the 0.5 HUD scale (or the forced high
resolution scale). The game's Custom Edition HUD (port/linux/game/ce_hud.c)
knows Halo PC's rules instead: the Xbox's screen, half scale only for a
flagged placement or bitmap. Played with those, MCC's stock HUD came out
twice its size and twice as far from the screen's corners.

So the tags are rewritten to what ce_hud.c then turns into MCC's result:
the rules are those of the game's own MCC maps (port/linux/game/mcc_hud.c,
mcc_hud_bitmaps_prepare, which a console build leaves out with the rest of
its MCC map loading), and the layouts' offsets are that file's and
ce_hud.c's.

  - each placement's offset is halved unless it is flagged, and the flag
    cleared;
  - each placement that draws a bitmap has its scale multiplied by what MCC
    draws it at over what ce_hud.c will make of its bitmap's flags;
  - the HUD digits' and the message icons' sheets are four times the
    Xbox's with the 0.5 HUD scale, and are drawn with no placement of their
    own: they are given the forced high resolution scale too, which draws
    them at a quarter (hud_bitmap_group_scale); the waypoints', damage
    indicators' and zoom masks' sheets are twice the Xbox's and keep their
    flags;
  - the HUD number's screen width and decimal point width, the damage
    indicators' offsets and the waypoints' are halved.

Not done here: MCC's stock layouts' own safe frame and its score hint's
text (mcc_hud.c's MCC_HUD_NATIVE_FRAME and mcc_hud_multiplayer_text).

(debug) HALO_CE_MCC_HUD=0 leaves the tags as the map has them.
*/

#ifdef HALO_CUSTOM_EDITION

#include "cseries.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

/* ---------- constants */

enum
{
	TAG_INSTANCE_SIZE = 0x20,
	TAG_INSTANCE_INDEX = 0x0c,
	TAG_INSTANCE_ADDRESS = 0x14,
	TAG_INSTANCE_INDEXED = 0x18,

	BITMAP_GROUP_FLAGS = 0x06,
	BITMAP_GROUP_SIZE = 0x6c,
	BITMAP_HALF_HUD_SCALE = 0x10,
	BITMAP_FORCE_HIGH_RESOLUTION_SCALE = 0x80,

	/* a placement: its offset (two shorts), its scale (two reals) and
	its scaling flags */
	PLACEMENT_SCALE = 0x04,
	PLACEMENT_FLAGS = 0x0c,
	PLACEMENT_SIZE = 0x10,
	PLACEMENT_HIGH_RESOLUTION_SCALE = 0x04,
	/* an element: its placement, then its bitmap's reference (the tag's
	index its last word) */
	ELEMENT_BITMAP_INDEX = 0x30,

	MAXIMUM_QUARTER_SHEETS = 16,
	MAXIMUM_ELEMENTS = 4096,
};

/* ---------- globals */

static struct
{
	unsigned char *tags;
	unsigned long base, size;
	unsigned char *instances;
	unsigned long tag_count;
	/* the bitmap groups drawn at a quarter (their tags' indices) */
	unsigned long quarter_sheets[MAXIMUM_QUARTER_SHEETS];
	long quarter_sheet_count;
	long placements, moved, scaled;
} hud;

/* ---------- private code */

static unsigned long word_at(void const *bytes)
{
	uint32_t word;

	memcpy(&word, bytes, 4);
	return word;
}

static unsigned char *at(unsigned long address, unsigned long bytes)
{
	unsigned long offset = address - hud.base;

	if (address < hud.base || offset > hud.size || bytes > hud.size - offset)
		return NULL;
	return hud.tags + offset;
}

static unsigned char *block_at(unsigned char const *block, unsigned long element_size, unsigned long *count)
{
	unsigned char *elements;

	*count = word_at(block);
	if (!*count || *count > MAXIMUM_ELEMENTS)
	{
		*count = 0;
		return NULL;
	}
	elements = at(word_at(block + 4), *count * element_size);
	if (!elements)
		*count = 0;
	return elements;
}

/* a bitmap group's tag by its index; NULL if it is none of the map's own */
static unsigned char *bitmap_group(unsigned long tag_index)
{
	unsigned char *instance;

	if (tag_index == 0xffffffffUL || (tag_index & 0xffff) >= hud.tag_count)
		return NULL;
	instance = hud.instances + (tag_index & 0xffff) * TAG_INSTANCE_SIZE;
	if (word_at(instance) != 'bitm' || word_at(instance + TAG_INSTANCE_INDEX) != tag_index ||
		word_at(instance + TAG_INSTANCE_INDEXED))
	{
		return NULL;
	}
	return at(word_at(instance + TAG_INSTANCE_ADDRESS), BITMAP_GROUP_SIZE);
}

static unsigned short bitmap_flags(unsigned long tag_index)
{
	unsigned char *group = bitmap_group(tag_index);
	unsigned short flags = 0;

	if (group)
		memcpy(&flags, group + BITMAP_GROUP_FLAGS, 2);
	return flags;
}

static boolean quarter_sheet(unsigned long tag_index)
{
	long index;

	for (index = 0; index < hud.quarter_sheet_count; index++)
	{
		if (hud.quarter_sheets[index] == tag_index)
			return TRUE;
	}
	return FALSE;
}

static void quarter_sheet_add(unsigned long tag_index)
{
	if ((bitmap_flags(tag_index) & BITMAP_HALF_HUD_SCALE) && !quarter_sheet(tag_index) &&
		hud.quarter_sheet_count < MAXIMUM_QUARTER_SHEETS)
	{
		hud.quarter_sheets[hud.quarter_sheet_count++] = tag_index;
	}
}

/* a placement's offset on the Xbox's screen, its flag cleared */
static void placement_offset(unsigned char *placement)
{
	unsigned short flags;
	short offset[2];

	memcpy(&flags, placement + PLACEMENT_FLAGS, 2);
	if (!(flags & PLACEMENT_HIGH_RESOLUTION_SCALE))
	{
		memcpy(offset, placement, 4);
		if (offset[0] || offset[1])
			hud.moved++;
		offset[0] /= 2;
		offset[1] /= 2;
		memcpy(placement, offset, 4);
	}
	flags &= (unsigned short)~PLACEMENT_HIGH_RESOLUTION_SCALE;
	memcpy(placement + PLACEMENT_FLAGS, &flags, 2);
	hud.placements++;
}

/* a placement that draws the bitmap group `tag_index`: its offset, and its
scale what MCC draws it at over what ce_hud.c makes of the bitmap's flags */
static void placement_drawing(unsigned char *placement, unsigned long tag_index)
{
	unsigned short flags = bitmap_flags(tag_index);
	float mcc = flags & (BITMAP_HALF_HUD_SCALE | BITMAP_FORCE_HIGH_RESOLUTION_SCALE) ? 0.25f : 0.5f;
	float game = 1.0f;
	float scale[2];

	if (quarter_sheet(tag_index))
		flags |= BITMAP_FORCE_HIGH_RESOLUTION_SCALE;
	if (flags & BITMAP_FORCE_HIGH_RESOLUTION_SCALE)
		game *= 0.5f;
	if (flags & BITMAP_HALF_HUD_SCALE)
		game *= 0.5f;
	placement_offset(placement);
	if (mcc != game)
	{
		memcpy(scale, placement + PLACEMENT_SCALE, 8);
		scale[0] *= mcc / game;
		scale[1] *= mcc / game;
		memcpy(placement + PLACEMENT_SCALE, scale, 8);
		hud.scaled++;
	}
}

static void element(unsigned char *element_placement)
{
	placement_drawing(element_placement, word_at(element_placement + ELEMENT_BITMAP_INDEX));
}

/* the element at `offset` in each element of a block */
static void block_elements(unsigned char const *block, unsigned long element_size, unsigned long offset)
{
	unsigned long count, index;
	unsigned char *elements = block_at(block, element_size, &count);

	for (index = 0; index < count; index++)
		element(elements + index * element_size + offset);
}

/* a crosshair's or overlay's items (a bitmap's reference, then a block of
items, each a placement first), all drawing its bitmap */
static void items(unsigned char const *definition, unsigned long item_size)
{
	unsigned long count, index;
	unsigned char *elements = block_at(definition + 0x10, item_size, &count);

	for (index = 0; index < count; index++)
		placement_drawing(elements + index * item_size, word_at(definition + 0x0c));
}

static void unit_interface(unsigned char *tag)
{
	static unsigned const elements[] = { 0x24, 0x8c, 0xf4, 0x17c, 0x1e4, 0x26c, 0x2d4 };
	unsigned long count, index;
	unsigned char *block;

	for (index = 0; index < NUMBEROF(elements); index++)
		element(tag + elements[index]);
	/* (the blips' placement) */
	placement_offset(tag + 0x35c);
	block_elements(tag + 0x3a4, 0x84, 0);
	block = block_at(tag + 0x3cc, 0x144, &count);
	for (index = 0; index < count; index++)
	{
		element(block + index * 0x144 + 0x14);
		element(block + index * 0x144 + 0x7c);
	}
}

static void weapon_interface(unsigned char *tag)
{
	unsigned long count, index, kind;
	unsigned char *block;

	for (kind = 0; kind < 2; kind++)
	{
		/* (statics and meters; then crosshairs and overlays) */
		block_elements(tag + 0x60 + kind * 12, 0xb4, 0x24);
		block = block_at(tag + 0x84 + kind * 12, 0x68, &count);
		for (index = 0; index < count; index++)
			items(block + index * 0x68 + 0x24, kind ? 0x88 : 0x6c);
	}
	/* (numbers: the digits are drawn at their sheet's scale) */
	block = block_at(tag + 0x78, 0xa0, &count);
	for (index = 0; index < count; index++)
		placement_offset(block + index * 0xa0 + 0x24);
}

static void grenade_interface(unsigned char *tag)
{
	element(tag + 0x24);
	element(tag + 0x8c);
	placement_offset(tag + 0xf4);
	items(tag + 0x14c, 0x88);
}

static void globals(unsigned char *tag)
{
	float offsets[4];
	short indicator_offsets[4];
	long index;

	/* (the messages' placement, the waypoints' offsets from the screen's
	edges and the damage indicators') */
	placement_offset(tag + 0x24);
	memcpy(offsets, tag + 0x120, sizeof(offsets));
	memcpy(indicator_offsets, tag + 0x310, sizeof(indicator_offsets));
	for (index = 0; index < 4; index++)
	{
		offsets[index] *= 0.5f;
		indicator_offsets[index] /= 2;
	}
	memcpy(tag + 0x120, offsets, sizeof(offsets));
	memcpy(tag + 0x310, indicator_offsets, sizeof(indicator_offsets));
}

/* ---------- public code */

/* the map's tags, moved to `base`: its HUD's tags rewritten (above) */
void vita_ce_mcc_hud(unsigned char *tags, unsigned long base, unsigned long size, unsigned char *instances,
	unsigned long tag_count)
{
	static int on = -1;
	unsigned long index;
	long pass;

	if (on < 0)
		on = !getenv("HALO_CE_MCC_HUD") || atoi(getenv("HALO_CE_MCC_HUD")) != 0;
	if (!on)
		return;
	memset(&hud, 0, sizeof(hud));
	hud.tags = tags;
	hud.base = base;
	hud.size = size;
	hud.instances = instances;
	hud.tag_count = tag_count;
	/* (the sheets drawn at a quarter first: the placements that draw them
	are scaled by what their flags will be; then their flags, last) */
	for (pass = 0; pass < 2; pass++)
	{
		for (index = 0; index < tag_count; index++)
		{
			unsigned char const *instance = instances + index * TAG_INSTANCE_SIZE;
			unsigned long group = word_at(instance);
			unsigned long tag_size = group == 'unhi' ? 0x56c : group == 'wphi' ? 0x17c : group == 'grhi' ? 0x1f8 :
				group == 'hudg' ? 0x318 : group == 'hud#' ? 0x64 : 0;
			unsigned char *tag;

			if (!tag_size || word_at(instance + TAG_INSTANCE_INDEXED))
				continue;
			tag = at(word_at(instance + TAG_INSTANCE_ADDRESS), tag_size);
			if (!tag)
				continue;
			if (!pass)
			{
				/* (a HUD number's digits; the messages' icons) */
				if (group == 'hud#')
					quarter_sheet_add(word_at(tag + 0x0c));
				else if (group == 'hudg')
					quarter_sheet_add(word_at(tag + 0xa4 + 0x0c));
				continue;
			}
			switch (group)
			{
			case 'unhi': unit_interface(tag); break;
			case 'wphi': weapon_interface(tag); break;
			case 'grhi': grenade_interface(tag); break;
			case 'hudg': globals(tag); break;
			case 'hud#':
				/* (its screen width and decimal point width) */
				tag[0x11] = (unsigned char)((signed char)tag[0x11] / 2);
				tag[0x14] = (unsigned char)((signed char)tag[0x14] / 2);
				break;
			}
		}
	}
	for (index = 0; index < (unsigned long)hud.quarter_sheet_count; index++)
	{
		unsigned char *group = bitmap_group(hud.quarter_sheets[index]);
		unsigned short flags;

		if (!group)
			continue;
		memcpy(&flags, group + BITMAP_GROUP_FLAGS, 2);
		flags |= BITMAP_FORCE_HIGH_RESOLUTION_SCALE;
		memcpy(group + BITMAP_GROUP_FLAGS, &flags, 2);
	}
	platform_log("custom edition: an MCC map's HUD on the Xbox's screen: %ld placements (%ld moved, %ld scaled), %ld "
		"sheets at a quarter", hud.placements, hud.moved, hud.scaled, hud.quarter_sheet_count);
	memset(&hud, 0, sizeof(hud));
}

#endif
