/*
CE_HUD.C

Custom Edition maps' HUD (cache_files.c, Custom Edition maps). Halo PC's HUD
interfaces are the Xbox's but for two things the Xbox's renderer does not
know, which are put right when the map's tags load:

  - Halo PC added a third scaling flag to a HUD element's placement, "use
    high resolution scale", and draws a flagged element at half its bitmap's
    size. Custom Edition's HUD bitmaps are made for that: a flagged element's
    bitmap is twice the size of the one its Xbox counterpart draws (the
    shield meter's, the ammunition meters'), with the same scale. The Xbox
    draws a bitmap at its size times the scale (hud_draw.c), so a flagged
    placement's scale is halved and the flag cleared. Two bitmap flags made
    since do the same from the bitmap an element draws: Chimera's "force HUD
    use high resolution scale" draws it as if its placement had the flag,
    and MCC's "0.5 HUD scale" halves its scale again, after that. (What the
    HUD draws with no placement of its own to scale, the digits, the
    waypoints' arrows, the messages' icons, the damage indicators and the
    zoomed view's mask, is scaled by those flags as it is drawn:
    hud_bitmap_group_scale, hud_draw.c.) A number's digits are drawn at the
    HUD's scale, not its placement's, so a number keeps the flag, and
    hud_draw_numbers draws a flagged number's digits at half size (a custom
    HUD's ammunition and grenade counts: grifball's Halo 3 HUD drew them
    twice Halo PC's size, over its panels). A weapon's or grenade's
    overlays' and crosshairs' items keep their scale with the flag: Halo PC
    scales only elements by it (Custom Edition draws a Halo 2 anniversary
    map's flagged grenade icons at their full scale).
  - A HUD meter's bitmap: the meter shader (rasterizer_xbox_dynavobgeom.c)
    compares the texel's color with the meter's value (the order the meter
    fills in) and draws only where there is alpha (its shape). Halo PC keeps
    those the other way round, the shape in the color and the fill order in
    alpha. Every bitmap a unit or weapon HUD interface draws as a meter is
    listed (ce_hud_bitmap_is_meter), and the meter shader reads its
    channels where Halo PC keeps them (rasterizer_xbox_dynavobgeom.c), and
    draws it as Chimera does (hud_draw.c, hud_meter_custom_edition). The
    bitmap itself is drawn as it is, since many custom HUDs draw the same
    one as a static element too (the meter's empty marks). On the original
    Xbox, a 32-bit one's channels are swapped as it loads, and the meter
    shader reads a compressed one's where they are (xbox_texture_cache.c
    still marks a meter's texture, D3DCOMMON_PORT_PC_METER). A meter
    flagged "use Xbox shading" (MCC's flag, which Chimera reads too) has
    its bitmap in the Xbox's order, as halopc-restored's Xbox order meters
    and custom HUDs do, so its bitmap is not listed and is drawn as the
    Xbox draws it.

And for one thing Halo PC's HUD has not: a HUD message's controller
buttons ("Hold %action to swap"). Its HUD globals name the Xbox's button
icons, but its message icons bitmap has none of the Xbox's pictures of the
buttons (13 sequences to the Xbox's 24), so the sequences they name are
other pictures there (the X button drew the rocket launcher). The Xbox's
button icons and their pictures are read once from ui.map (its HUD
globals' and its message icons bitmap's) and added to each Custom Edition
map's: its message icons bitmap gets the Xbox's sequences and bitmaps
after its own (the weapons' icons keep theirs), and its HUD globals the
Xbox's button icons, which name them (ce_hud_button_icons). The Xbox's
bitmaps are textures of their own, made from ui.map's pixels, not read
from the map's files.

Offsets are those of unit_hud_interface_definition.h, hud_definitions.h and
hud_weapon.c's weapon and grenade HUD interfaces (OpenSauce's
hud_definitions.hpp agrees).
*/

#ifdef HALO_CUSTOM_EDITION

#include "cseries.h"
#include "cseries_windows.h"
#include "errors.h"
#include "ce_map_checks.h"
#include "ce_gearbox_maps.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "interface/hud_definitions.h"
#include "rasterizer/rasterizer_swizzle.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"

/* (the port's zlib, as cache_files_decompress_windows.c inflates the maps with) */
#include "../../port/third_party/zlib/zlib_prefixed.h"

#include <stdio.h>
#include <stdlib.h>
#include "content_bytes.h"
#include "content_map_header.h"

/* ---------- constants */

enum
{
	/* a tag block: its count and its elements' address; a tag reference:
	its tag index */
	TAG_BLOCK_COUNT_OFFSET = 0x00,
	TAG_BLOCK_ADDRESS_OFFSET = 0x04,
	TAG_REFERENCE_INDEX_OFFSET = 0x0c,

	/* a placement (hud_placement_definition): its scale and scaling flags */
	PLACEMENT_SCALE_X_OFFSET = 0x04,
	PLACEMENT_SCALE_Y_OFFSET = 0x08,
	PLACEMENT_SCALING_FLAGS_OFFSET = 0x0c,
	PLACEMENT_HIGH_RESOLUTION_SCALE_FLAG = 1 << 2,
	/* a static or meter element (static_hud_element_definition,
	meter_hud_element_definition): its placement, then its bitmap; a
	meter's flags, and the one saying its bitmap is in the Xbox's order
	(after the Xbox's five: MCC's "use Xbox shading") */
	ELEMENT_BITMAP_OFFSET = 0x24,
	METER_FLAGS_OFFSET = 0x44,
	METER_USE_XBOX_SHADING_FLAG = 1 << 5,

	/* the unit HUD interface (unit_hud_interface_definition) */
	UNIT_HUD_BACKGROUND_OFFSET = 0x24,
	UNIT_HUD_SHIELD_BACKGROUND_OFFSET = 0x8c,
	UNIT_HUD_SHIELD_METER_OFFSET = 0xf4,
	UNIT_HUD_HEALTH_BACKGROUND_OFFSET = 0x17c,
	UNIT_HUD_HEALTH_METER_OFFSET = 0x1e4,
	UNIT_HUD_MOTION_SENSOR_BACKGROUND_OFFSET = 0x26c,
	UNIT_HUD_MOTION_SENSOR_FOREGROUND_OFFSET = 0x2d4,
	UNIT_HUD_BLIP_PLACEMENT_OFFSET = 0x35c,
	UNIT_HUD_AUXILARY_OVERLAYS_OFFSET = 0x3a4,
	AUXILARY_OVERLAY_SIZE = 0x84,
	UNIT_HUD_AUXILARY_METERS_OFFSET = 0x3cc,
	AUXILARY_METER_SIZE = 0x144,
	AUXILARY_METER_BACKGROUND_OFFSET = 0x14,
	AUXILARY_METER_METER_OFFSET = 0x7c,

	/* the weapon HUD interface: its blocks of statics, meters, numbers
	(each element a 0x24-byte header, then the element), crosshairs and
	overlays (each a bitmap and a block of items, an item's placement
	first) */
	WEAPON_HUD_STATICS_OFFSET = 0x60,
	WEAPON_HUD_METERS_OFFSET = 0x6c,
	WEAPON_HUD_NUMBERS_OFFSET = 0x78,
	WEAPON_HUD_CROSSHAIRS_OFFSET = 0x84,
	WEAPON_HUD_OVERLAYS_OFFSET = 0x90,
	WEAPON_HUD_STATIC_SIZE = 0xb4,
	WEAPON_HUD_METER_SIZE = 0xb4,
	WEAPON_HUD_NUMBER_SIZE = 0xa0,
	WEAPON_HUD_ELEMENT_OFFSET = 0x24,
	WEAPON_HUD_CROSSHAIRS_SIZE = 0x68,
	WEAPON_HUD_OVERLAYS_SIZE = 0x68,
	WEAPON_HUD_BITMAP_OFFSET = 0x24,
	WEAPON_HUD_ITEMS_OFFSET = 0x34,
	WEAPON_HUD_CROSSHAIR_ITEM_SIZE = 0x6c,
	WEAPON_HUD_OVERLAY_ITEM_SIZE = 0x88,

	/* the grenade HUD interface: its background, its count's background
	and numbers, and its overlays' bitmap and items */
	GRENADE_HUD_BACKGROUND_OFFSET = 0x24,
	GRENADE_HUD_COUNT_BACKGROUND_OFFSET = 0x8c,
	GRENADE_HUD_COUNT_NUMBERS_OFFSET = 0xf4,
	GRENADE_HUD_OVERLAY_BITMAP_OFFSET = 0x14c,
	GRENADE_HUD_OVERLAY_ITEMS_OFFSET = 0x15c,

	/* the HUD globals' messages' placement, their icons' bitmap and their
	button icons (hud_messaging_parameters_definition) */
	HUD_GLOBALS_MESSAGING_PLACEMENT_OFFSET = 0x24,
	HUD_GLOBALS_MESSAGING_ICONS_OFFSET = 0xa4,
	HUD_GLOBALS_BUTTON_ICONS_OFFSET = 0xc4,
	HUD_GLOBALS_BUTTON_ICON_SIZE = 0x10,

	/* the globals' interface bitmaps (one element), its HUD digits (a HUD
	number: its digits' bitmap, then its six widths and offsets, a byte
	each) */
	GLOBALS_INTERFACE_BITMAPS_OFFSET = 0x140,
	GLOBALS_INTERFACE_BITMAPS_SIZE = 0x130,
	GLOBALS_INTERFACE_HUD_DIGITS_OFFSET = 0xb0,
	HUD_NUMBER_SIZE = 0x64,
	HUD_NUMBER_BITMAP_OFFSET = 0x00,
	HUD_NUMBER_WIDTHS_OFFSET = 0x10,
	HUD_NUMBER_WIDTHS_COUNT = 6,
	/* a bitmap group: its header, sequences (each a block of sprites) and
	bitmaps */
	BITMAP_GROUP_SIZE = 0x6c,
	BITMAP_GROUP_FLAGS_OFFSET = 0x06,
	/* (its flags after the tag set's four: MCC's "0.5 HUD scale" and
	Chimera's "force HUD use high resolution scale") */
	BITMAP_GROUP_HALF_HUD_SCALE_FLAG = FLAG(_bitmap_group_half_hud_scale_bit),
	BITMAP_GROUP_FORCE_HIGH_RESOLUTION_SCALE_FLAG = FLAG(_bitmap_group_force_hud_high_resolution_scale_bit),
	BITMAP_GROUP_SEQUENCES_OFFSET = 0x54,
	BITMAP_GROUP_BITMAPS_OFFSET = 0x60,
	BITMAP_SEQUENCE_SIZE = 0x40,
	BITMAP_SEQUENCE_FIRST_BITMAP_OFFSET = 0x20,
	BITMAP_SEQUENCE_SPRITES_OFFSET = 0x34,
	BITMAP_SPRITE_SIZE = 0x20,
	BITMAP_SIZE = 0x30,

	/* ui.map, an Xbox cache file (content_map_header.h): its header, its
	body after the header compressed (zlib), its tags at the Xbox's tag
	cache's address; its tags' header (the tag instances' address and
	count) */
	XBOX_MAP_HEADER_SIZE = CONTENT_MAP_HEADER_SIZE,
	XBOX_MAP_MAXIMUM_LENGTH = 0x10000000,
	XBOX_TAG_CACHE_BASE = CONTENT_MAP_TAG_BASE_XBOX,
	XBOX_TAGS_INSTANCES_OFFSET = 0x00,
	XBOX_TAGS_COUNT_OFFSET = 0x0c,
	XBOX_MAXIMUM_TAGS = 0x10000,

	/* the most of the Xbox's button icons and of its message icons'
	sequences, sprites and bitmaps kept (ui.map has 18, 24, 28 and 4) */
	MAXIMUM_XBOX_BUTTON_ICONS = 64,
	MAXIMUM_XBOX_MESSAGE_SEQUENCES = 256,
	MAXIMUM_XBOX_MESSAGE_SPRITES = 1024,
	MAXIMUM_XBOX_MESSAGE_BITMAPS = 16,
	/* (the bitmaps' flags: bitmaps.c's) */
	BITMAP_POWER_OF_TWO_FLAG = 1 << 0,
	BITMAP_COMPRESSED_FLAG = 1 << 1,
	BITMAP_PALETTIZED_FLAG = 1 << 2,
	BITMAP_SWIZZLED_FLAG = 1 << 3,
	BITMAP_LINEAR_FLAG = 1 << 4,
	BITMAP_ALLOCATED_FLAG = 1 << 6,
	BITMAP_TYPE_2D = 0,

	/* the most meter bitmaps listed (Blood Gulch has 2) */
	MAXIMUM_CE_HUD_METER_BITMAPS = 64,

	/* (for the checks: a tag block's and a placement's sizes, and the most
	elements of a HUD block checked, more than any would hold) */
	TAG_BLOCK_SIZE = 0x0c,
	PLACEMENT_SIZE = 0x10,
	CE_HUD_MAXIMUM_ELEMENTS = 0x1000,
	/* (and of a bitmap group's bitmaps: ce_resources.c's most) */
	CE_HUD_MAXIMUM_BITMAPS = 0x10000,
};

/* ---------- globals */

static void *ce_hud_tag_instances;
static long ce_hud_tag_count;
static long ce_hud_placements_halved;
/* the bitmaps (bitmap_data) drawn as meters, whose channels are Halo PC's
meter channels: the shape in the color, the fill order in alpha */
static void const *ce_hud_meter_bitmaps[MAXIMUM_CE_HUD_METER_BITMAPS];
static long ce_hud_meter_bitmap_count;

/* the Xbox's button icons (ui.map's), read once: its HUD globals' button
icons, and its message icons bitmap's sequences (each with its first sprite
here), sprites and bitmaps (textures of their own). About 50 KB, so it is
allocated at the first Custom Edition map that needs them, not kept in
every build's memory from the start */
static struct ce_xbox_button_icons
{
	boolean read;
	boolean ready;
	long icon_count;
	byte icons[MAXIMUM_XBOX_BUTTON_ICONS * HUD_GLOBALS_BUTTON_ICON_SIZE];
	long sequence_count;
	byte sequences[MAXIMUM_XBOX_MESSAGE_SEQUENCES * BITMAP_SEQUENCE_SIZE];
	long first_sprites[MAXIMUM_XBOX_MESSAGE_SEQUENCES];
	long sprite_count;
	byte sprites[MAXIMUM_XBOX_MESSAGE_SPRITES * BITMAP_SPRITE_SIZE];
	long bitmap_count;
	struct bitmap_data *bitmaps[MAXIMUM_XBOX_MESSAGE_BITMAPS];
} *ce_xbox_button_icons_data;
/* (only once ce_hud_xbox_button_icons has allocated it: everything else
that reads it runs after it said they are ready) */
#define ce_xbox_button_icons (*ce_xbox_button_icons_data)

/* the message icons bitmaps given the Xbox's (a map's HUD globals may share
one), and where the Xbox's sequences begin in each */
static struct
{
	void const *bitmap_group;
	long first_sequence;
	/* (the Xbox's bitmaps in it, drawn at their own size whatever its
	flags: ce_hud_bitmap_is_xbox_button) */
	byte const *xbox_bitmaps;
} ce_hud_button_icon_groups[4];
static long ce_hud_button_icon_group_count;
/* a Custom Edition map's HUD is loaded: its weapon HUD elements' own
anchors are honored (ce_hud_child_anchor) */
static boolean ce_hud_child_anchors;

/* ---------- private code */

boolean ce_hud_bitmap_is_meter(void const *bitmap);
char const *cache_files_map_directory(void);
unsigned long ce_resources_allocate(unsigned long size);
unsigned long ce_resources_free_mark(void);
void ce_resources_free_to(unsigned long mark);

/* the bitmap group a tag reference names in this map's tags, or NULL */
static byte *ce_hud_bitmap_group(
	byte const *reference)
{
	long tag_index = (long)content_u32(reference + TAG_REFERENCE_INDEX_OFFSET);
	struct ce_tag_instance *instance;

	if (tag_index == -1 || (tag_index & 0xffff) >= ce_hud_tag_count)
		return NULL;
	instance = (struct ce_tag_instance *)((byte *)ce_hud_tag_instances + (tag_index & 0xffff) * CE_TAG_INSTANCE_SIZE);
	if (instance->group_tag != 'bitm' || instance->tag_index != (unsigned long)tag_index || !instance->base_address)
		return NULL;
	return ce_loaded_pointer(instance->base_address, BITMAP_GROUP_SIZE);
}

/* a block's count elements (each element_size bytes) in the tag cache, or
NULL (and logged: ce_map_checks.h) */
static byte *ce_hud_block_elements(
	byte const *block,
	unsigned long element_size,
	long *count)
{
	unsigned long address = content_u32(block + TAG_BLOCK_ADDRESS_OFFSET);
	byte *elements;

	*count = (long)content_u32(block + TAG_BLOCK_COUNT_OFFSET);
	if (*count <= 0 || !address)
		return NULL;
	elements = *count <= CE_HUD_MAXIMUM_ELEMENTS ? ce_loaded_pointer(address, (unsigned long)*count * element_size) :
		NULL;
	if (!elements)
		ce_contained("a HUD's %ld elements at %08lx are outside its tag cache", *count, address);
	return elements;
}

/* a placement, drawing the bitmap the reference `bitmap` names (NULL: none):
with the high resolution scale, its own (if `own_flag`) or forced by its
bitmap, drawn at half its scale, and with its bitmap's 0.5 HUD scale at
half that */
static void ce_hud_placement(
	byte *placement,
	byte const *bitmap,
	boolean own_flag)
{
	unsigned short *flags = (unsigned short *)(placement + PLACEMENT_SCALING_FLAGS_OFFSET);
	byte const *bitmap_group = bitmap ? ce_hud_bitmap_group(bitmap) : NULL;
	unsigned short bitmap_flags = bitmap_group ?
		*(unsigned short const *)(bitmap_group + BITMAP_GROUP_FLAGS_OFFSET) : 0;
	float scale = 1.0f;

	if ((own_flag && (*flags & PLACEMENT_HIGH_RESOLUTION_SCALE_FLAG)) ||
		(bitmap_flags & BITMAP_GROUP_FORCE_HIGH_RESOLUTION_SCALE_FLAG))
	{
		scale *= 0.5f;
	}
	if (bitmap_flags & BITMAP_GROUP_HALF_HUD_SCALE_FLAG)
		scale *= 0.5f;
	/* (not over the tag header or tag index: ce_map_checks.h) */
	if (scale != 1.0f && ce_tags_writable(placement, PLACEMENT_SIZE))
	{
		*(float *)(placement + PLACEMENT_SCALE_X_OFFSET) *= scale;
		*(float *)(placement + PLACEMENT_SCALE_Y_OFFSET) *= scale;
		*flags &= (unsigned short)~PLACEMENT_HIGH_RESOLUTION_SCALE_FLAG;
		ce_hud_placements_halved++;
	}
}

/* a static or meter element's placement, drawing its own bitmap */
static void ce_hud_element_placement(
	byte *element)
{
	ce_hud_placement(element, element + ELEMENT_BITMAP_OFFSET, TRUE);
}

/* the placement at `offset` in each element of a block: a static or meter
element's (each drawing its own bitmap), or an overlay's item, drawing
`bitmap`. Halo PC draws an overlay's item at its scale, flagged for the high
resolution scale or not (a Halo 2 anniversary map's grenade icons, which
Custom Edition draws at their full scale): only its bitmap's flags scale it */
static void ce_hud_block_placements(
	byte *block,
	unsigned long element_size,
	unsigned long offset,
	boolean elements,
	byte const *bitmap)
{
	long count, index;
	byte *placements = ce_hud_block_elements(block, element_size, &count);

	for (index = 0; placements && index < count; index++)
	{
		byte *placement = placements + index * element_size + offset;

		if (elements)
			ce_hud_element_placement(placement);
		else
			ce_hud_placement(placement, bitmap, FALSE);
	}
}

/* the items of each crosshair or overlay of a weapon HUD's block of them,
each drawing its crosshair's or overlay's bitmap */
static void ce_hud_items_placements(
	byte *block,
	unsigned long element_size,
	unsigned long item_size)
{
	long count, index;
	byte *elements = ce_hud_block_elements(block, element_size, &count);

	for (index = 0; elements && index < count; index++)
	{
		byte *element = elements + index * element_size;

		ce_hud_block_placements(element + WEAPON_HUD_ITEMS_OFFSET, item_size, 0, FALSE,
			element + WEAPON_HUD_BITMAP_OFFSET);
	}
}

/* the bitmap a meter element draws: each of its bitmaps listed (once),
unless the meter says they are in the Xbox's order */
static void ce_hud_meter_bitmap(
	byte const *element)
{
	byte *bitmap_group, *bitmaps;
	long count;
	unsigned long address;
	long index;

	if (element[METER_FLAGS_OFFSET] & METER_USE_XBOX_SHADING_FLAG)
		return;
	bitmap_group = ce_hud_bitmap_group(element + ELEMENT_BITMAP_OFFSET);
	if (!bitmap_group)
		return;
	count = (long)content_u32(bitmap_group + BITMAP_GROUP_BITMAPS_OFFSET + TAG_BLOCK_COUNT_OFFSET);
	address = content_u32(bitmap_group + BITMAP_GROUP_BITMAPS_OFFSET + TAG_BLOCK_ADDRESS_OFFSET);
	if (count <= 0 || !address)
		return;
	bitmaps = count <= CE_HUD_MAXIMUM_BITMAPS ? ce_loaded_pointer(address, (unsigned long)count * BITMAP_SIZE) : NULL;
	if (!bitmaps)
	{
		ce_contained("a meter's %ld bitmaps at %08lx are outside its tag cache", count, address);
		return;
	}
	for (index = 0; index < count; index++)
	{
		void const *bitmap = bitmaps + index * BITMAP_SIZE;

		if (ce_hud_bitmap_is_meter(bitmap))
			continue;
		if (ce_hud_meter_bitmap_count == MAXIMUM_CE_HUD_METER_BITMAPS)
		{
			error(_error_silent, "Custom Edition maps: more than %d meter bitmaps; the others keep their channels",
				MAXIMUM_CE_HUD_METER_BITMAPS);
			return;
		}
		ce_hud_meter_bitmaps[ce_hud_meter_bitmap_count++] = bitmap;
	}
}

/* the meter elements of a block, at `offset` in each element */
static void ce_hud_block_meter_bitmaps(
	byte *block,
	unsigned long element_size,
	unsigned long offset)
{
	long count, index;
	byte *elements = ce_hud_block_elements(block, element_size, &count);

	for (index = 0; elements && index < count; index++)
		ce_hud_meter_bitmap(elements + index * element_size + offset);
}

static void ce_hud_unit_interface(
	byte *hud)
{
	static unsigned long const placements[] =
	{
		UNIT_HUD_BACKGROUND_OFFSET,
		UNIT_HUD_SHIELD_BACKGROUND_OFFSET,
		UNIT_HUD_SHIELD_METER_OFFSET,
		UNIT_HUD_HEALTH_BACKGROUND_OFFSET,
		UNIT_HUD_HEALTH_METER_OFFSET,
		UNIT_HUD_MOTION_SENSOR_BACKGROUND_OFFSET,
		UNIT_HUD_MOTION_SENSOR_FOREGROUND_OFFSET,
	};
	unsigned long index;

	/* (meters first: a meter's bitmap is read from its element, which the
	placements do not move) */
	ce_hud_meter_bitmap(hud + UNIT_HUD_SHIELD_METER_OFFSET);
	ce_hud_meter_bitmap(hud + UNIT_HUD_HEALTH_METER_OFFSET);
	ce_hud_block_meter_bitmaps(hud + UNIT_HUD_AUXILARY_METERS_OFFSET, AUXILARY_METER_SIZE,
		AUXILARY_METER_METER_OFFSET);
	for (index = 0; index < NUMBEROF(placements); index++)
		ce_hud_element_placement(hud + placements[index]);
	/* (the blips' placement draws no bitmap of its own) */
	ce_hud_placement(hud + UNIT_HUD_BLIP_PLACEMENT_OFFSET, NULL, TRUE);
	ce_hud_block_placements(hud + UNIT_HUD_AUXILARY_OVERLAYS_OFFSET, AUXILARY_OVERLAY_SIZE, 0, TRUE, NULL);
	ce_hud_block_placements(hud + UNIT_HUD_AUXILARY_METERS_OFFSET, AUXILARY_METER_SIZE,
		AUXILARY_METER_BACKGROUND_OFFSET, TRUE, NULL);
	ce_hud_block_placements(hud + UNIT_HUD_AUXILARY_METERS_OFFSET, AUXILARY_METER_SIZE,
		AUXILARY_METER_METER_OFFSET, TRUE, NULL);
}

static void ce_hud_weapon_interface(
	byte *hud)
{
	ce_hud_block_meter_bitmaps(hud + WEAPON_HUD_METERS_OFFSET, WEAPON_HUD_METER_SIZE, WEAPON_HUD_ELEMENT_OFFSET);
	ce_hud_block_placements(hud + WEAPON_HUD_STATICS_OFFSET, WEAPON_HUD_STATIC_SIZE, WEAPON_HUD_ELEMENT_OFFSET,
		TRUE, NULL);
	ce_hud_block_placements(hud + WEAPON_HUD_METERS_OFFSET, WEAPON_HUD_METER_SIZE, WEAPON_HUD_ELEMENT_OFFSET,
		TRUE, NULL);
	/* (numbers keep their flag: hud_draw_numbers draws a flagged number's
	digits at half size) */
	ce_hud_items_placements(hud + WEAPON_HUD_CROSSHAIRS_OFFSET, WEAPON_HUD_CROSSHAIRS_SIZE,
		WEAPON_HUD_CROSSHAIR_ITEM_SIZE);
	ce_hud_items_placements(hud + WEAPON_HUD_OVERLAYS_OFFSET, WEAPON_HUD_OVERLAYS_SIZE, WEAPON_HUD_OVERLAY_ITEM_SIZE);
}

static void ce_hud_grenade_interface(
	byte *hud)
{
	ce_hud_element_placement(hud + GRENADE_HUD_BACKGROUND_OFFSET);
	ce_hud_element_placement(hud + GRENADE_HUD_COUNT_BACKGROUND_OFFSET);
	ce_hud_block_placements(hud + GRENADE_HUD_OVERLAY_ITEMS_OFFSET, WEAPON_HUD_OVERLAY_ITEM_SIZE, 0, FALSE,
		hud + GRENADE_HUD_OVERLAY_BITMAP_OFFSET);
}

/* ---------- the Xbox's button icons */

/* a tag's instance in an image of an Xbox map's or this map's tags, if its
index is one of them and its group the one asked for */
static struct ce_tag_instance const *ce_hud_instance(
	struct ce_image const *image,
	unsigned long instances,
	long tag_count,
	unsigned long tag_index,
	unsigned long group_tag)
{
	struct ce_tag_instance const *instance;

	if (tag_index == 0xffffffffUL || (long)(tag_index & 0xffff) >= tag_count)
		return NULL;
	instance = ce_image_pointer(image, instances + (tag_index & 0xffff) * CE_TAG_INSTANCE_SIZE,
		CE_TAG_INSTANCE_SIZE);
	if (!instance || instance->group_tag != group_tag || instance->tag_index != tag_index)
		return NULL;
	return instance;
}

/* one of ui.map's message icons bitmaps made a texture of its own, from
its pixels (in the inflated map, swizzled as the Xbox keeps them); NULL if
it is not one this can be (uncompressed 2D ones, as ui.map's are) */
static struct bitmap_data *ce_hud_xbox_bitmap(
	byte const *data,
	byte const *map,
	unsigned long map_length)
{
	struct bitmap_data source;
	struct bitmap_data *bitmap;
	short bytes_per_pixel;
	unsigned long offset = 0;
	short level;

	memcpy(&source, data, sizeof(source));
	bytes_per_pixel = bitmap_format_get_bits_per_pixel(source.format) / 8;
	if (source.type != BITMAP_TYPE_2D || source.depth != 1 ||
		(source.flags & (BITMAP_COMPRESSED_FLAG | BITMAP_PALETTIZED_FLAG | BITMAP_LINEAR_FLAG)) ||
		!(source.flags & BITMAP_POWER_OF_TWO_FLAG) || source.width <= 0 || source.height <= 0 ||
		source.width > 1024 || source.height > 1024 || source.mipmap_count < 0 || source.mipmap_count > 10 ||
		(bytes_per_pixel != 1 && bytes_per_pixel != 2 && bytes_per_pixel != 4) ||
		source.pixels_offset < 0 || source.pixels_size < 0 ||
		!ce_range_within((unsigned long)source.pixels_offset, (unsigned long)source.pixels_size, map_length))
	{
		return NULL;
	}
	bitmap = bitmap_2d_new(source.width, source.height, source.mipmap_count, source.format);
	if (!bitmap)
		return NULL;
	bitmap->registration_point = source.registration_point;
	for (level = 0; level <= bitmap->mipmap_count; level++)
	{
		short width = bitmap_mipmap_get_width(bitmap, level);
		short height = bitmap_mipmap_get_height(bitmap, level);
		unsigned long size = (unsigned long)bitmap_mipmap_get_pixel_data_size(bitmap, level);
		byte const *pixels = map + source.pixels_offset + offset;
		byte *destination = bitmap_mipmap_address(bitmap, level);
		short x, y;

		if (!ce_range_within(offset, size, (unsigned long)source.pixels_size))
		{
			bitmap_delete(bitmap);
			return NULL;
		}
		/* (the texture is made from the bitmap's pixels in rows:
		rasterizer_bitmap_changed swizzles them again) */
		if (source.flags & BITMAP_SWIZZLED_FLAG)
		{
			for (y = 0; y < height; y++)
			{
				for (x = 0; x < width; x++)
				{
					long swizzled[2];

					bitmap_swizzle_vector2d(width, height, x, y, swizzled);
					memcpy(destination + ((long)y * width + x) * bytes_per_pixel,
						pixels + (swizzled[0] | swizzled[1]) * bytes_per_pixel, bytes_per_pixel);
				}
			}
		}
		else
			memcpy(destination, pixels, size);
		offset += size;
	}
	if (!rasterizer_bitmap_new(bitmap))
	{
		bitmap_delete(bitmap);
		return NULL;
	}
	rasterizer_bitmap_changed(bitmap);
	return bitmap;
}

/* ui.map's HUD globals' button icons and its message icons bitmap, from the
inflated map; FALSE if they are not there as the Xbox's are */
static boolean ce_hud_xbox_button_icons_parse(
	byte const *map,
	unsigned long map_length)
{
	struct ce_image image;
	unsigned long instances;
	long tag_count, index;
	struct ce_tag_instance const *instance = NULL;
	byte *hud = NULL, *group, *icons, *sequences, *bitmaps;
	long icon_count, sequence_count, bitmap_count;

	image.data = (byte *)map + ce_read_long(map + 0x10);
	image.base = XBOX_TAG_CACHE_BASE;
	image.size = ce_read_long(map + 0x14);
	if (!ce_image_pointer(&image, XBOX_TAG_CACHE_BASE, XBOX_TAGS_COUNT_OFFSET + 4))
		return FALSE;
	instances = ce_read_long(image.data + XBOX_TAGS_INSTANCES_OFFSET);
	tag_count = (long)ce_read_long(image.data + XBOX_TAGS_COUNT_OFFSET);
	if (tag_count <= 0 || tag_count > XBOX_MAXIMUM_TAGS ||
		!ce_image_pointer(&image, instances, (unsigned long)tag_count * CE_TAG_INSTANCE_SIZE))
	{
		return FALSE;
	}
	for (index = 0; index < tag_count && !hud; index++)
	{
		instance = ce_image_pointer(&image, instances + index * CE_TAG_INSTANCE_SIZE, CE_TAG_INSTANCE_SIZE);
		if (instance->group_tag == 'hudg')
			hud = ce_image_pointer(&image, instance->base_address, HUD_GLOBALS_BUTTON_ICONS_OFFSET + TAG_BLOCK_SIZE);
	}
	if (!hud)
		return FALSE;
	instance = ce_hud_instance(&image, instances, tag_count,
		ce_read_long(hud + HUD_GLOBALS_MESSAGING_ICONS_OFFSET + TAG_REFERENCE_INDEX_OFFSET), 'bitm');
	group = instance ? ce_image_pointer(&image, instance->base_address, BITMAP_GROUP_SIZE) : NULL;
	if (!group ||
		!ce_image_block(&image, hud + HUD_GLOBALS_BUTTON_ICONS_OFFSET, HUD_GLOBALS_BUTTON_ICON_SIZE,
			MAXIMUM_XBOX_BUTTON_ICONS, "ui.map's button icons", &icon_count, &icons) ||
		!ce_image_block(&image, group + BITMAP_GROUP_SEQUENCES_OFFSET, BITMAP_SEQUENCE_SIZE,
			MAXIMUM_XBOX_MESSAGE_SEQUENCES, "ui.map's message icons", &sequence_count, &sequences) ||
		!ce_image_block(&image, group + BITMAP_GROUP_BITMAPS_OFFSET, BITMAP_SIZE,
			MAXIMUM_XBOX_MESSAGE_BITMAPS, "ui.map's message icons", &bitmap_count, &bitmaps) ||
		!icon_count || !sequence_count || !bitmap_count)
	{
		return FALSE;
	}
	ce_xbox_button_icons.sprite_count = 0;
	for (index = 0; index < sequence_count; index++)
	{
		byte *sequence = sequences + index * BITMAP_SEQUENCE_SIZE;
		byte *sprites;
		long sprite_count;

		if (!ce_image_block(&image, sequence + BITMAP_SEQUENCE_SPRITES_OFFSET, BITMAP_SPRITE_SIZE,
			MAXIMUM_XBOX_MESSAGE_SPRITES - ce_xbox_button_icons.sprite_count, "ui.map's message icons' sprites",
			&sprite_count, &sprites))
		{
			return FALSE;
		}
		memcpy(ce_xbox_button_icons.sequences + index * BITMAP_SEQUENCE_SIZE, sequence, BITMAP_SEQUENCE_SIZE);
		ce_xbox_button_icons.first_sprites[index] = ce_xbox_button_icons.sprite_count;
		if (sprite_count)
		{
			memcpy(ce_xbox_button_icons.sprites + ce_xbox_button_icons.sprite_count * BITMAP_SPRITE_SIZE, sprites,
				(size_t)sprite_count * BITMAP_SPRITE_SIZE);
		}
		ce_xbox_button_icons.sprite_count += sprite_count;
	}
	ce_xbox_button_icons.sequence_count = sequence_count;
	memcpy(ce_xbox_button_icons.icons, icons, (size_t)icon_count * HUD_GLOBALS_BUTTON_ICON_SIZE);
	ce_xbox_button_icons.icon_count = icon_count;
	for (index = 0; index < bitmap_count; index++)
	{
		struct bitmap_data *bitmap = ce_hud_xbox_bitmap(bitmaps + index * BITMAP_SIZE, map, map_length);

		if (!bitmap)
		{
			while (--index >= 0)
			{
				rasterizer_bitmap_delete(ce_xbox_button_icons.bitmaps[index]);
				bitmap_delete(ce_xbox_button_icons.bitmaps[index]);
				ce_xbox_button_icons.bitmaps[index] = NULL;
			}
			return FALSE;
		}
		ce_xbox_button_icons.bitmaps[index] = bitmap;
	}
	ce_xbox_button_icons.bitmap_count = bitmap_count;
	return TRUE;
}

/* the Xbox's button icons read from ui.map, the first time a Custom
Edition map loads: its body inflated (about 32 MB, let go once they are
read). FALSE if they could not be, said once */
static boolean ce_hud_xbox_button_icons(
	void)
{
	char path[256];
	HANDLE file;
	unsigned long file_size, file_size_high = 0, bytes_read = 0;
	struct content_map_info header;
	byte *compressed = NULL, *map = NULL;
	z_stream stream;
	boolean inflated = FALSE;

	if (!ce_xbox_button_icons_data)
	{
		ce_xbox_button_icons_data = system_malloc(sizeof(*ce_xbox_button_icons_data));
		if (!ce_xbox_button_icons_data)
		{
			error(_error_silent, "Custom Edition maps: no memory for the Xbox's button icons; HUD messages draw no "
				"controller buttons");
			return FALSE;
		}
		memset(ce_xbox_button_icons_data, 0, sizeof(*ce_xbox_button_icons_data));
	}
	if (ce_xbox_button_icons.read)
		return ce_xbox_button_icons.ready;
	ce_xbox_button_icons.read = TRUE;
#ifdef HALO_CONSOLE_CE_NO_XBOX_BUTTON_ICONS
	/* (a console with no memory to read ui.map whole and inflate it, 46 MB
	for the Xbox's: halo_port_features.h) */
	error(_error_silent, "Custom Edition maps: the Xbox's button icons are not read on this console; HUD messages "
		"draw no controller buttons");
	return FALSE;
#endif
	snprintf(path, sizeof(path), "%sui.map", cache_files_map_directory());
	file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE)
	{
		error(_error_silent, "Custom Edition maps: no %s; HUD messages draw no controller buttons", path);
		return FALSE;
	}
	file_size = GetFileSize(file, &file_size_high);
	if (file_size != INVALID_FILE_SIZE && !file_size_high && file_size > XBOX_MAP_HEADER_SIZE &&
		file_size <= XBOX_MAP_MAXIMUM_LENGTH)
	{
		compressed = system_malloc(file_size);
	}
	if (compressed && ReadFile(file, compressed, file_size, &bytes_read, NULL) && bytes_read == file_size)
	{
		if (content_map_probe(compressed, file_size, &header) && !header.compressed &&
			header.family == CONTENT_MAP_FAMILY_XBOX && header.file_length > XBOX_MAP_HEADER_SIZE &&
			header.file_length <= XBOX_MAP_MAXIMUM_LENGTH &&
			ce_range_within(header.tag_data_offset, header.tag_data_size, header.file_length))
		{
			map = system_malloc(header.file_length);
		}
	}
	CloseHandle(file);
	if (map)
	{
		memcpy(map, compressed, XBOX_MAP_HEADER_SIZE);
		memset(&stream, 0, sizeof(stream));
		stream.next_in = compressed + XBOX_MAP_HEADER_SIZE;
		stream.avail_in = file_size - XBOX_MAP_HEADER_SIZE;
		stream.next_out = map + XBOX_MAP_HEADER_SIZE;
		stream.avail_out = header.file_length - XBOX_MAP_HEADER_SIZE;
		if (inflateInit(&stream) == Z_OK)
		{
			int result = inflate(&stream, Z_FINISH);

			inflated = (result == Z_STREAM_END || result == Z_BUF_ERROR) &&
				stream.total_out == header.file_length - XBOX_MAP_HEADER_SIZE;
			inflateEnd(&stream);
		}
	}
	system_free(compressed);
	ce_xbox_button_icons.ready = inflated && ce_hud_xbox_button_icons_parse(map, header.file_length);
	system_free(map);
	if (!ce_xbox_button_icons.ready)
		error(_error_silent, "Custom Edition maps: %s has no button icons this can read; HUD messages draw no "
			"controller buttons", path);
	else
	{
		error(_error_silent, "Custom Edition maps: the Xbox's button icons (%ld, %ld sequences, %ld bitmaps) read "
			"from %s", ce_xbox_button_icons.icon_count, ce_xbox_button_icons.sequence_count,
			ce_xbox_button_icons.bitmap_count, path);
	}
	return ce_xbox_button_icons.ready;
}

/* a map's HUD globals given the Xbox's button icons: its message icons
bitmap the Xbox's sequences and bitmaps after its own, and its button icons
the Xbox's, naming them. Left as it is if it has no message icons bitmap or
the map's tag cache has no room */
static void ce_hud_button_icons(
	byte *hud,
	struct ce_image const *image)
{
	struct ce_tag_instance const *instance;
	byte *group, *sequences, *bitmaps, *icons;
	long sequence_count, bitmap_count, icon_count;
	long first_sequence = NONE;
	unsigned long mark, new_sequences, new_sprites, new_bitmaps, new_icons;
	long index;

	if (!ce_image_pointer(image, (unsigned long)xbox_address(hud), HUD_GLOBALS_BUTTON_ICONS_OFFSET + TAG_BLOCK_SIZE))
		return;
	instance = ce_hud_instance(image, (unsigned long)xbox_address(ce_hud_tag_instances), ce_hud_tag_count,
		ce_read_long(hud + HUD_GLOBALS_MESSAGING_ICONS_OFFSET + TAG_REFERENCE_INDEX_OFFSET), 'bitm');
	group = instance ? ce_image_pointer(image, instance->base_address, BITMAP_GROUP_SIZE) : NULL;
	/* (the blocks it writes: not over the tag header or tag index,
	ce_map_checks.h) */
	if (!group || !ce_tags_writable(hud + HUD_GLOBALS_BUTTON_ICONS_OFFSET, TAG_BLOCK_SIZE) ||
		!ce_tags_writable(group + BITMAP_GROUP_SEQUENCES_OFFSET, BITMAP_GROUP_SIZE - BITMAP_GROUP_SEQUENCES_OFFSET) ||
		!ce_hud_xbox_button_icons())
	{
		return;
	}
	for (index = 0; index < ce_hud_button_icon_group_count; index++)
	{
		if (ce_hud_button_icon_groups[index].bitmap_group == group)
			first_sequence = ce_hud_button_icon_groups[index].first_sequence;
	}
	mark = ce_resources_free_mark();
	if (first_sequence == NONE)
	{
		if (ce_hud_button_icon_group_count == NUMBEROF(ce_hud_button_icon_groups) ||
			!ce_image_block(image, group + BITMAP_GROUP_SEQUENCES_OFFSET, BITMAP_SEQUENCE_SIZE, 0x7fff,
				"message icons", &sequence_count, &sequences) ||
			!ce_image_block(image, group + BITMAP_GROUP_BITMAPS_OFFSET, BITMAP_SIZE, 0x7fff,
				"message icons", &bitmap_count, &bitmaps) ||
			sequence_count + ce_xbox_button_icons.sequence_count > 0x7fff ||
			bitmap_count + ce_xbox_button_icons.bitmap_count > 0x7fff)
		{
			return;
		}
		new_sequences = ce_resources_allocate(
			(unsigned long)(sequence_count + ce_xbox_button_icons.sequence_count) * BITMAP_SEQUENCE_SIZE);
		new_sprites = ce_resources_allocate((unsigned long)ce_xbox_button_icons.sprite_count * BITMAP_SPRITE_SIZE);
		new_bitmaps = ce_resources_allocate(
			(unsigned long)(bitmap_count + ce_xbox_button_icons.bitmap_count) * BITMAP_SIZE);
		new_icons = ce_resources_allocate((unsigned long)ce_xbox_button_icons.icon_count * HUD_GLOBALS_BUTTON_ICON_SIZE);
		if (!new_sequences || !new_sprites || !new_bitmaps || !new_icons)
		{
			ce_resources_free_to(mark);
			error(_error_silent, "Custom Edition maps: no room for the Xbox's button icons; HUD messages draw no "
				"controller buttons");
			return;
		}
		/* (tag data, which the meters' bitmaps are then read from:
		ce_loaded_pointer) */
		ce_loaded_tags_add(new_sequences,
			(unsigned long)(sequence_count + ce_xbox_button_icons.sequence_count) * BITMAP_SEQUENCE_SIZE);
		ce_loaded_tags_add(new_sprites, (unsigned long)ce_xbox_button_icons.sprite_count * BITMAP_SPRITE_SIZE);
		ce_loaded_tags_add(new_bitmaps, (unsigned long)(bitmap_count + ce_xbox_button_icons.bitmap_count) * BITMAP_SIZE);
		ce_loaded_tags_add(new_icons, (unsigned long)ce_xbox_button_icons.icon_count * HUD_GLOBALS_BUTTON_ICON_SIZE);
		/* (the map's sequences and bitmaps, then the Xbox's: their sprites'
		bitmaps after the map's) */
		if (sequence_count)
			memcpy(xbox_pointer(new_sequences), sequences, (size_t)sequence_count * BITMAP_SEQUENCE_SIZE);
		for (index = 0; index < ce_xbox_button_icons.sequence_count; index++)
		{
			byte *sequence = (byte *)xbox_pointer(new_sequences) + (sequence_count + index) * BITMAP_SEQUENCE_SIZE;
			long first_sprite = ce_xbox_button_icons.first_sprites[index];
			long sprite_count = (index + 1 < ce_xbox_button_icons.sequence_count ?
				ce_xbox_button_icons.first_sprites[index + 1] : ce_xbox_button_icons.sprite_count) - first_sprite;
			long sprite;

			memcpy(sequence, ce_xbox_button_icons.sequences + index * BITMAP_SEQUENCE_SIZE, BITMAP_SEQUENCE_SIZE);
			ce_write_short(sequence + BITMAP_SEQUENCE_FIRST_BITMAP_OFFSET,
				(short)(ce_read_short(sequence + BITMAP_SEQUENCE_FIRST_BITMAP_OFFSET) + bitmap_count));
			ce_write_long(sequence + BITMAP_SEQUENCE_SPRITES_OFFSET + TAG_BLOCK_COUNT_OFFSET, (unsigned long)sprite_count);
			ce_write_long(sequence + BITMAP_SEQUENCE_SPRITES_OFFSET + TAG_BLOCK_ADDRESS_OFFSET,
				sprite_count ? new_sprites + (unsigned long)first_sprite * BITMAP_SPRITE_SIZE : 0);
			for (sprite = first_sprite; sprite < first_sprite + sprite_count; sprite++)
			{
				byte *at = (byte *)xbox_pointer(new_sprites) + sprite * BITMAP_SPRITE_SIZE;

				memcpy(at, ce_xbox_button_icons.sprites + sprite * BITMAP_SPRITE_SIZE, BITMAP_SPRITE_SIZE);
				ce_write_short(at, (short)(ce_read_short(at) + bitmap_count));
			}
		}
		if (bitmap_count)
			memcpy(xbox_pointer(new_bitmaps), bitmaps, (size_t)bitmap_count * BITMAP_SIZE);
		for (index = 0; index < ce_xbox_button_icons.bitmap_count; index++)
		{
			struct bitmap_data bitmap = *ce_xbox_button_icons.bitmaps[index];

			/* (drawn from its own texture: not the texture cache's, and not
			let go with the map) */
			bitmap.flags &= (unsigned short)~BITMAP_ALLOCATED_FLAG;
			bitmap.tag_index = (long)instance->tag_index;
			memcpy((byte *)xbox_pointer(new_bitmaps) + (bitmap_count + index) * BITMAP_SIZE, &bitmap, BITMAP_SIZE);
		}
		ce_write_long(group + BITMAP_GROUP_SEQUENCES_OFFSET + TAG_BLOCK_COUNT_OFFSET,
			(unsigned long)(sequence_count + ce_xbox_button_icons.sequence_count));
		ce_write_long(group + BITMAP_GROUP_SEQUENCES_OFFSET + TAG_BLOCK_ADDRESS_OFFSET, new_sequences);
		ce_write_long(group + BITMAP_GROUP_BITMAPS_OFFSET + TAG_BLOCK_COUNT_OFFSET,
			(unsigned long)(bitmap_count + ce_xbox_button_icons.bitmap_count));
		ce_write_long(group + BITMAP_GROUP_BITMAPS_OFFSET + TAG_BLOCK_ADDRESS_OFFSET, new_bitmaps);
		first_sequence = sequence_count;
		ce_hud_button_icon_groups[ce_hud_button_icon_group_count].bitmap_group = group;
		ce_hud_button_icon_groups[ce_hud_button_icon_group_count].first_sequence = first_sequence;
		ce_hud_button_icon_groups[ce_hud_button_icon_group_count].xbox_bitmaps =
			(byte const *)xbox_pointer(new_bitmaps) + bitmap_count * BITMAP_SIZE;
		ce_hud_button_icon_group_count++;
	}
	else
	{
		new_icons = ce_resources_allocate((unsigned long)ce_xbox_button_icons.icon_count * HUD_GLOBALS_BUTTON_ICON_SIZE);
		if (!new_icons)
			return;
		ce_loaded_tags_add(new_icons, (unsigned long)ce_xbox_button_icons.icon_count * HUD_GLOBALS_BUTTON_ICON_SIZE);
	}
	/* (the Xbox's button icons, each naming its sequence after the map's) */
	icons = xbox_pointer(new_icons);
	icon_count = ce_xbox_button_icons.icon_count;
	memcpy(icons, ce_xbox_button_icons.icons, (size_t)icon_count * HUD_GLOBALS_BUTTON_ICON_SIZE);
	for (index = 0; index < icon_count; index++)
	{
		byte *icon = icons + index * HUD_GLOBALS_BUTTON_ICON_SIZE;

		ce_write_short(icon, (short)(ce_read_short(icon) + first_sequence));
	}
	ce_write_long(hud + HUD_GLOBALS_BUTTON_ICONS_OFFSET + TAG_BLOCK_COUNT_OFFSET, (unsigned long)icon_count);
	ce_write_long(hud + HUD_GLOBALS_BUTTON_ICONS_OFFSET + TAG_BLOCK_ADDRESS_OFFSET, new_icons);
}

/* a map on Chimera's list whose bitmaps' HUD scale flags were set by
mistake (ce_gearbox_maps.c): cleared on its own bitmaps (not those of the
resource maps), as Chimera clears them (fix/jason_jones_hacks.cpp,
SnowyMouse; GPL-3.0), before the placements below are scaled by them */
static void ce_hud_bitmap_scale_flags_clear(
	void *tag_instances,
	long tag_count)
{
	long index, cleared = 0;

	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance const *instance = (struct ce_tag_instance const *)((byte const *)tag_instances +
			index * CE_TAG_INSTANCE_SIZE);
		byte *group;
		unsigned short *flags;

		if (instance->group_tag != 'bitm' || instance->indexed || !instance->base_address)
			continue;
		group = ce_loaded_pointer(instance->base_address, BITMAP_GROUP_SIZE);
		if (!group || !ce_tags_writable(group + BITMAP_GROUP_FLAGS_OFFSET, sizeof(*flags)))
			continue;
		flags = (unsigned short *)(group + BITMAP_GROUP_FLAGS_OFFSET);
		if (*flags & (BITMAP_GROUP_HALF_HUD_SCALE_FLAG | BITMAP_GROUP_FORCE_HIGH_RESOLUTION_SCALE_FLAG))
		{
			*flags &= (unsigned short)~(BITMAP_GROUP_HALF_HUD_SCALE_FLAG | BITMAP_GROUP_FORCE_HIGH_RESOLUTION_SCALE_FLAG);
			cleared++;
		}
	}
	error(_error_silent, "Custom Edition maps: HUD scale flags cleared on %ld bitmaps, as Chimera does for this map",
		cleared);
}

/* a map on Chimera's list whose HUD numbers were made for an older scale
(ce_gearbox_maps.c, hud_number_scale): its digits' bitmap is twice the
size, so that bitmap is given the 0.5 HUD scale, and the HUD number's
widths and offsets are halved (rounded up), as Chimera does for it
(fix/jason_jones_hacks.cpp, SnowyMouse; GPL-3.0). A number's own high
resolution flag then no longer halves it (hud_draw_numbers). The HUD
number is the one the globals' interface bitmaps name */
static void ce_hud_number_scale(
	void *tag_instances,
	long tag_count)
{
	long index;

	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance const *instance = (struct ce_tag_instance const *)((byte const *)tag_instances +
			index * CE_TAG_INSTANCE_SIZE);
		struct ce_tag_instance const *number_instance;
		byte *globals, *references, *number, *group;
		long count, number_index, field;
		unsigned short flags;

		if (instance->group_tag != 'matg' || !instance->base_address)
			continue;
		globals = ce_loaded_pointer(instance->base_address, GLOBALS_INTERFACE_BITMAPS_OFFSET + TAG_BLOCK_SIZE);
		references = globals ? ce_hud_block_elements(globals + GLOBALS_INTERFACE_BITMAPS_OFFSET,
			GLOBALS_INTERFACE_BITMAPS_SIZE, &count) : NULL;
		if (!references)
			return;
		number_index = (long)content_u32(references + GLOBALS_INTERFACE_HUD_DIGITS_OFFSET + TAG_REFERENCE_INDEX_OFFSET);
		if (number_index == -1 || (number_index & 0xffff) >= tag_count)
			return;
		number_instance = (struct ce_tag_instance const *)((byte const *)tag_instances +
			(number_index & 0xffff) * CE_TAG_INSTANCE_SIZE);
		if (number_instance->group_tag != 'hud#' || number_instance->tag_index != (unsigned long)number_index ||
			!number_instance->base_address)
		{
			return;
		}
		number = ce_loaded_pointer(number_instance->base_address, HUD_NUMBER_SIZE);
		group = number ? ce_hud_bitmap_group(number + HUD_NUMBER_BITMAP_OFFSET) : NULL;
		if (!group || !ce_tags_writable(group + BITMAP_GROUP_FLAGS_OFFSET, sizeof(flags)) ||
			!ce_tags_writable(number + HUD_NUMBER_WIDTHS_OFFSET, HUD_NUMBER_WIDTHS_COUNT))
		{
			return;
		}
		flags = (unsigned short)ce_read_short(group + BITMAP_GROUP_FLAGS_OFFSET);
		ce_write_short(group + BITMAP_GROUP_FLAGS_OFFSET, (short)(flags | BITMAP_GROUP_HALF_HUD_SCALE_FLAG));
		for (field = 0; field < HUD_NUMBER_WIDTHS_COUNT; field++)
		{
			signed char *value = (signed char *)(number + HUD_NUMBER_WIDTHS_OFFSET + field);

			/* (half, rounded up) */
			*value = (signed char)(*value > 0 ? (*value + 1) / 2 : *value / 2);
		}
		error(_error_silent, "Custom Edition maps: HUD numbers at half their scale, as Chimera draws them for this map");
		return;
	}
}

/* ---------- public code */

/* a Custom Edition map's HUD interfaces made the Xbox's (cache_files.c),
after its resources are copied in (ce_resources.c), its bitmaps' flags
among them */
void ce_hud_tags_loaded(
	void *tag_instances,
	long tag_count)
{
	struct ce_image image;
	long index;

	ce_hud_tag_instances = tag_instances;
	ce_hud_tag_count = tag_count;
	ce_hud_placements_halved = 0;
	ce_tags_guard_begin_loaded(tag_instances, tag_count);
	if (ce_gearbox_map_relies_on(_ce_look_disable_bitmap_hud_scale_flags))
		ce_hud_bitmap_scale_flags_clear(tag_instances, tag_count);
	if (ce_gearbox_map_relies_on(_ce_look_hud_number_scale))
		ce_hud_number_scale(tag_instances, tag_count);
	ce_hud_meter_bitmap_count = 0;
	/* (the button icons first: a message icons bitmap's bitmaps are moved,
	and the meters' are listed by where they are) */
	/* (and the room above it, where the moved blocks may be:
	ce_resources_allocate) */
	image.data = xbox_pointer(CE_IMAGE_TAG_CACHE_BASE);
	image.base = CE_IMAGE_TAG_CACHE_BASE;
	image.size = CE_IMAGE_TAG_CACHE_SIZE + CE_CONVERSION_ROOM;
	ce_hud_button_icon_group_count = 0;
	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance *instance = (struct ce_tag_instance *)((byte *)tag_instances +
			index * CE_TAG_INSTANCE_SIZE);

		byte *hud;

		if (instance->group_tag != 'hudg' || !instance->base_address)
			continue;
		hud = ce_loaded_pointer(instance->base_address, HUD_GLOBALS_BUTTON_ICONS_OFFSET + TAG_BLOCK_SIZE);
		if (hud)
			ce_hud_button_icons(hud, &image);
		else
			ce_contained("HUD globals %08lx are outside its tag cache", instance->base_address);
	}
	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance *instance = (struct ce_tag_instance *)((byte *)tag_instances +
			index * CE_TAG_INSTANCE_SIZE);
		unsigned long size;
		byte *hud;

		/* (as much of each as is read: ce_hud_check's) */
		switch (instance->group_tag)
		{
		case 'unhi': size = UNIT_HUD_AUXILARY_METERS_OFFSET + TAG_BLOCK_SIZE; break;
		case 'wphi': size = WEAPON_HUD_OVERLAYS_OFFSET + TAG_BLOCK_SIZE; break;
		case 'grhi': size = GRENADE_HUD_OVERLAY_ITEMS_OFFSET + TAG_BLOCK_SIZE; break;
		case 'hudg': size = HUD_GLOBALS_MESSAGING_PLACEMENT_OFFSET + PLACEMENT_SIZE; break;
		default: continue;
		}
		if (!instance->base_address)
			continue;
		hud = ce_loaded_pointer(instance->base_address, size);
		if (!hud)
		{
			ce_contained("HUD %08lx is outside its tag cache", instance->base_address);
			continue;
		}
		switch (instance->group_tag)
		{
		case 'unhi':
			ce_hud_unit_interface(hud);
			break;
		case 'wphi':
			ce_hud_weapon_interface(hud);
			break;
		case 'grhi':
			ce_hud_grenade_interface(hud);
			break;
		case 'hudg':
			/* (the messages' placement places their text as well as
			their icons: only its own flag scales it) */
			ce_hud_placement(hud + HUD_GLOBALS_MESSAGING_PLACEMENT_OFFSET, NULL, TRUE);
			break;
		}
	}
	ce_hud_child_anchors = TRUE;
	error(_error_silent, "Custom Edition maps: %ld HUD placements at half their scale or less, %ld meter bitmaps sampled in "
		"Halo PC's channels", ce_hud_placements_halved, ce_hud_meter_bitmap_count);
	ce_tags_guard_end();
	ce_hud_tag_instances = NULL;
	ce_hud_tag_count = 0;
}

/* the map unloaded (cache_files.c): no bitmaps are meters, nor the Xbox's
button icons */
void ce_hud_tags_unloaded(
	void)
{
	ce_hud_meter_bitmap_count = 0;
	ce_hud_button_icon_group_count = 0;
	ce_hud_child_anchors = FALSE;
}

/* a weapon HUD element's own anchor (the "anchor" MCC put in its header's
pad: 0 from its parent's, 1 to 9 the nine anchors) on the Custom Edition
map loaded: the corner it is drawn from (_hud_anchor_top_left to
_hud_anchor_center), or NONE to keep its parent's. As Chimera reads them
(SnowyMouse's, GPL-3.0; its behavior, not its code): the four corners and
the middle. The middles of the edges (6 to 9), which the Xbox's renderer
has no case for, and any other value keep the parent's, as they did */
short ce_hud_child_anchor(
	short child_anchor)
{
	if (!ce_hud_child_anchors || child_anchor < 1 || child_anchor > _hud_anchor_center + 1)
		return NONE;
	return (short)(child_anchor - 1);
}

/* the blocks of a weapon HUD interface's crosshairs or overlays, and their
items' blocks: in the tags */
static boolean ce_hud_check_items(
	struct ce_image const *image,
	byte const *block,
	unsigned long element_size,
	unsigned long item_size,
	char const *name)
{
	byte *elements, *items;
	long count, item_count, index;

	if (!ce_image_block(image, block, element_size, CE_HUD_MAXIMUM_ELEMENTS, name, &count, &elements))
		return FALSE;
	for (index = 0; index < count; index++)
	{
		if (!ce_image_block(image, elements + index * element_size + WEAPON_HUD_ITEMS_OFFSET, item_size,
			CE_HUD_MAXIMUM_ELEMENTS, name, &item_count, &items))
		{
			return FALSE;
		}
	}
	return TRUE;
}

/* a Custom Edition map being checked (ce_map_checks.c): every HUD
interface ce_hud_tags_loaded reads in the tags, and each block it walks */
boolean ce_hud_check(
	struct ce_image const *image,
	void const *tag_instances,
	long tag_count)
{
	long index;

	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance const *instance = (struct ce_tag_instance const *)((byte const *)tag_instances +
			index * CE_TAG_INSTANCE_SIZE);
		char const *name = ce_image_tag_name(image, instance);
		unsigned long size;
		byte *hud, *elements;
		long count;

		switch (instance->group_tag)
		{
		case 'unhi': size = UNIT_HUD_AUXILARY_METERS_OFFSET + TAG_BLOCK_SIZE; break;
		case 'wphi': size = WEAPON_HUD_OVERLAYS_OFFSET + TAG_BLOCK_SIZE; break;
		case 'grhi': size = GRENADE_HUD_OVERLAY_ITEMS_OFFSET + TAG_BLOCK_SIZE; break;
		case 'hudg': size = HUD_GLOBALS_MESSAGING_PLACEMENT_OFFSET + PLACEMENT_SIZE; break;
		default: continue;
		}
		hud = ce_image_pointer(image, instance->base_address, size);
		if (!hud)
			return ce_refuse("HUD %s is not in the tags", name);
		switch (instance->group_tag)
		{
		case 'unhi':
			if (!ce_image_block(image, hud + UNIT_HUD_AUXILARY_OVERLAYS_OFFSET, AUXILARY_OVERLAY_SIZE,
				CE_HUD_MAXIMUM_ELEMENTS, name, &count, &elements) ||
				!ce_image_block(image, hud + UNIT_HUD_AUXILARY_METERS_OFFSET, AUXILARY_METER_SIZE,
				CE_HUD_MAXIMUM_ELEMENTS, name, &count, &elements))
			{
				return FALSE;
			}
			break;
		case 'wphi':
			if (!ce_image_block(image, hud + WEAPON_HUD_STATICS_OFFSET, WEAPON_HUD_STATIC_SIZE,
				CE_HUD_MAXIMUM_ELEMENTS, name, &count, &elements) ||
				!ce_image_block(image, hud + WEAPON_HUD_METERS_OFFSET, WEAPON_HUD_METER_SIZE,
				CE_HUD_MAXIMUM_ELEMENTS, name, &count, &elements) ||
				!ce_image_block(image, hud + WEAPON_HUD_NUMBERS_OFFSET, WEAPON_HUD_NUMBER_SIZE,
				CE_HUD_MAXIMUM_ELEMENTS, name, &count, &elements) ||
				!ce_hud_check_items(image, hud + WEAPON_HUD_CROSSHAIRS_OFFSET, WEAPON_HUD_CROSSHAIRS_SIZE,
					WEAPON_HUD_CROSSHAIR_ITEM_SIZE, name) ||
				!ce_hud_check_items(image, hud + WEAPON_HUD_OVERLAYS_OFFSET, WEAPON_HUD_OVERLAYS_SIZE,
					WEAPON_HUD_OVERLAY_ITEM_SIZE, name))
			{
				return FALSE;
			}
			break;
		case 'grhi':
			if (!ce_image_block(image, hud + GRENADE_HUD_OVERLAY_ITEMS_OFFSET, WEAPON_HUD_OVERLAY_ITEM_SIZE,
				CE_HUD_MAXIMUM_ELEMENTS, name, &count, &elements))
			{
				return FALSE;
			}
			break;
		}
	}
	return TRUE;
}

/* whether a bitmap (bitmap_data) of the map loaded is one of the Xbox's
button icons added to its message icons (ce_hud_button_icons), which are
drawn at their own size: not the map's, whose bitmap flags may scale them
(render_state_bitmap, hud_messaging.c) */
boolean ce_hud_bitmap_is_xbox_button(
	void const *bitmap)
{
	long index;

	for (index = 0; index < ce_hud_button_icon_group_count; index++)
	{
		byte const *first = ce_hud_button_icon_groups[index].xbox_bitmaps;

		if ((byte const *)bitmap >= first &&
			(byte const *)bitmap < first + ce_xbox_button_icons.bitmap_count * BITMAP_SIZE)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* whether a bitmap (bitmap_data) of the map loaded is a Custom Edition
meter's, its channels Halo PC's (xbox_texture_cache.c) */
boolean ce_hud_bitmap_is_meter(
	void const *bitmap)
{
	long index;

	for (index = 0; index < ce_hud_meter_bitmap_count; index++)
	{
		if (ce_hud_meter_bitmaps[index] == bitmap)
			return TRUE;
	}
	return FALSE;
}

#endif
