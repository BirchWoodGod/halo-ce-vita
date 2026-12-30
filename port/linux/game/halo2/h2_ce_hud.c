/*
H2_CE_HUD.C

(port) The HUD interfaces of a Custom Edition or MCC Halo 1 map the kit is
made from (h2_ce_map.h), drawn on the Xbox's canvas as the game draws the
same map's when it plays it:

- a Custom Edition map's as the game makes them when it loads one
  (port/common/content/game/ce_hud.c): Halo PC draws an element whose placement is
  flagged "use high resolution scale" at half its bitmap's size, and its
  HUD bitmaps are made for that; a bitmap flagged "force HUD use high
  resolution scale" (Chimera's) does the same for every element drawing
  it, and one flagged "0.5 HUD scale" (MCC's) halves it again. The Xbox
  draws a bitmap at its size times its placement's scale, so the scale
  takes them in and the flag is cleared. A number keeps its flag (its
  digits are drawn at the HUD's scale, halved for the flag: hud_draw.c),
  and an overlay's or crosshair's item is scaled by its bitmap's flags
  alone, as Halo PC scales it;
- an MCC map's brought to the Xbox's canvas, as the game brings them when
  it loads one (port/common/mcc/game/mcc_hud.c) but for what its draw does for
  an MCC map, which a kit's HUD is not to it: MCC lays its HUD out on a
  canvas twice the Xbox's, so each placement's offset is halved (but one
  flagged "use high resolution scale", whose offset MCC reads as the Xbox
  canvas's) and its scale halved, or quartered when its bitmap has the
  half HUD scale or forced high resolution flag - the numbers' and the
  motion sensor's blips' too, which draw no bitmap of their own; the HUD
  globals' messages are placed so too, and their waypoint and damage
  indicator margins halved; every HUD number's metrics halved.

Every block is checked to lie in the tags (h2_ce_tags_block), and a tag
whose root does not is passed over. Offsets: unit_hud_interface_definition.h,
weapon_hud_interface_definition.h, hud_definitions.h (c20 agrees).
*/

#include "cseries.h"

#include "h2_ce_map.h"

#include <string.h>

/* ---------- constants */

enum
{
	INSTANCE_GROUP_OFFSET = 0x00,
	INSTANCE_HANDLE_OFFSET = 0x0c,
	INSTANCE_ADDRESS_OFFSET = 0x14,
	REFERENCE_INDEX_OFFSET = 0x0c,

	/* a placement: its offset (two shorts), scale (two floats) and
	scaling flags */
	PLACEMENT_BYTES = 0x10,
	PLACEMENT_SCALE_OFFSET = 0x04,
	PLACEMENT_FLAGS_OFFSET = 0x0c,
	HIGH_RESOLUTION_SCALE_FLAG = 1 << 2,
	/* a static or meter element: its placement, then its bitmap */
	ELEMENT_BITMAP_OFFSET = 0x24,

	/* a bitmap group's flags */
	BITMAP_GROUP_FLAGS_OFFSET = 0x06,
	BITMAP_GROUP_BYTES = 0x6c,
	HALF_HUD_SCALE_FLAG = 1 << 4,
	FORCE_HIGH_RESOLUTION_SCALE_FLAG = 1 << 7,

	/* the unit HUD interface */
	UNIT_HUD_BYTES = 0x56c,
	UNIT_HUD_BLIPS_OFFSET = 0x35c,
	UNIT_HUD_OVERLAYS_OFFSET = 0x3a4,
	UNIT_HUD_OVERLAY_BYTES = 0x84,
	UNIT_HUD_METERS_OFFSET = 0x3cc,
	UNIT_HUD_METER_BYTES = 0x144,
	UNIT_HUD_METER_BACKGROUND_OFFSET = 0x14,
	UNIT_HUD_METER_METER_OFFSET = 0x7c,

	/* the weapon HUD interface: statics, meters, numbers (a 0x24-byte
	header, then the element), crosshairs and overlays (a bitmap, then
	items, an item's placement first) */
	WEAPON_HUD_BYTES = 0x17c,
	WEAPON_HUD_STATICS_OFFSET = 0x60,
	WEAPON_HUD_METERS_OFFSET = 0x6c,
	WEAPON_HUD_NUMBERS_OFFSET = 0x78,
	WEAPON_HUD_CROSSHAIRS_OFFSET = 0x84,
	WEAPON_HUD_OVERLAYS_OFFSET = 0x90,
	WEAPON_HUD_ELEMENT_BYTES = 0xb4,
	WEAPON_HUD_NUMBER_BYTES = 0xa0,
	WEAPON_HUD_ELEMENT_OFFSET = 0x24,
	WEAPON_HUD_ITEMS_BYTES = 0x68,
	WEAPON_HUD_ITEMS_BITMAP_OFFSET = 0x24,
	WEAPON_HUD_ITEMS_OFFSET = 0x34,
	CROSSHAIR_ITEM_BYTES = 0x6c,
	OVERLAY_ITEM_BYTES = 0x88,

	/* the grenade HUD interface */
	GRENADE_HUD_BYTES = 0x1f8,
	GRENADE_HUD_BACKGROUND_OFFSET = 0x24,
	GRENADE_HUD_COUNT_BACKGROUND_OFFSET = 0x8c,
	GRENADE_HUD_NUMBERS_OFFSET = 0xf4,
	GRENADE_HUD_OVERLAY_BITMAP_OFFSET = 0x14c,
	GRENADE_HUD_OVERLAY_ITEMS_OFFSET = 0x15c,

	/* the HUD globals: their messages' placement, waypoint margins (four
	floats) and damage indicator margins (four shorts) */
	HUD_GLOBALS_BYTES = 0x450,
	HUD_GLOBALS_MESSAGING_OFFSET = 0x24,
	HUD_GLOBALS_WAYPOINT_MARGINS_OFFSET = 0x120,
	HUD_GLOBALS_DAMAGE_MARGINS_OFFSET = 0x310,
	MARGIN_COUNT = 4,

	/* a HUD number's metrics (a byte each: its digits' width and screen
	width, x and y offsets, decimal point and colon widths) */
	HUD_NUMBER_BYTES = 0x64,
	HUD_NUMBER_METRICS_OFFSET = 0x10,
	HUD_NUMBER_METRIC_COUNT = 6,
};

#define GROUP(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

/* the unit and grenade interfaces' own elements that draw a bitmap */
static uint32_t const unit_elements[] = { 0x24, 0x8c, 0xf4, 0x17c, 0x1e4, 0x26c, 0x2d4 };
static uint32_t const grenade_elements[] = { GRENADE_HUD_BACKGROUND_OFFSET, GRENADE_HUD_COUNT_BACKGROUND_OFFSET };

/* how a placement is made the Xbox's */
struct hud_pass
{
	struct h2_ce_map_tags const *tags;
	boolean mcc;
	struct h2_ce_hud_report *report;
};

/* ---------- private code */

static float get_float(unsigned char const *at)
{
	uint32_t bits = h2_ce_u32(at);
	float value;

	memcpy(&value, &bits, sizeof(value));
	return value;
}

static void put_float(unsigned char *at, float value)
{
	uint32_t bits;

	memcpy(&bits, &value, sizeof(bits));
	h2_ce_put_u32(at, bits);
}

/* the flags of the bitmap a tag reference names, 0 for none */
static uint16_t bitmap_flags(struct hud_pass const *pass, unsigned char const *reference)
{
	uint32_t handle;
	unsigned char *instance, *group;

	if (!reference)
		return 0;
	handle = h2_ce_u32(reference + REFERENCE_INDEX_OFFSET);
	if (handle == 0xffffffff || !(instance = h2_ce_tags_instance(pass->tags, (int32_t)(handle & 0xffff))) ||
		h2_ce_u32(instance + INSTANCE_GROUP_OFFSET) != GROUP('b', 'i', 't', 'm') ||
		h2_ce_u32(instance + INSTANCE_HANDLE_OFFSET) != handle ||
		!(group = h2_ce_tags_at(pass->tags, h2_ce_u32(instance + INSTANCE_ADDRESS_OFFSET), BITMAP_GROUP_BYTES)))
	{
		return 0;
	}
	return h2_ce_u16(group + BITMAP_GROUP_FLAGS_OFFSET);
}

static void scale_by(unsigned char *placement, float scale)
{
	put_float(placement + PLACEMENT_SCALE_OFFSET, get_float(placement + PLACEMENT_SCALE_OFFSET) * scale);
	put_float(placement + PLACEMENT_SCALE_OFFSET + 4, get_float(placement + PLACEMENT_SCALE_OFFSET + 4) * scale);
}

/* an MCC placement's offset brought to the Xbox's canvas, and its flag
taken in */
static void mcc_offset(unsigned char *placement)
{
	uint16_t flags = h2_ce_u16(placement + PLACEMENT_FLAGS_OFFSET);

	if (!(flags & HIGH_RESOLUTION_SCALE_FLAG))
	{
		h2_ce_put_u16(placement, (uint16_t)((int16_t)h2_ce_u16(placement) / 2));
		h2_ce_put_u16(placement + 2, (uint16_t)((int16_t)h2_ce_u16(placement + 2) / 2));
	}
	h2_ce_put_u16(placement + PLACEMENT_FLAGS_OFFSET, (uint16_t)(flags & ~HIGH_RESOLUTION_SCALE_FLAG));
}

/* a placement drawing the bitmap reference names (NULL: none); own: its
own flag scales it (an element's, not an item's) */
static void placement_convert(struct hud_pass *pass, unsigned char *placement, unsigned char const *reference,
	boolean own)
{
	uint16_t flags = h2_ce_u16(placement + PLACEMENT_FLAGS_OFFSET);
	uint16_t of_bitmap = bitmap_flags(pass, reference);

	if (pass->mcc)
	{
		mcc_offset(placement);
		scale_by(placement, of_bitmap & (HALF_HUD_SCALE_FLAG | FORCE_HIGH_RESOLUTION_SCALE_FLAG) ? 0.25f : 0.5f);
		pass->report->placements++;
		return;
	}
	{
		float scale = 1.0f;

		if ((own && (flags & HIGH_RESOLUTION_SCALE_FLAG)) || (of_bitmap & FORCE_HIGH_RESOLUTION_SCALE_FLAG))
			scale *= 0.5f;
		if (of_bitmap & HALF_HUD_SCALE_FLAG)
			scale *= 0.5f;
		if (scale == 1.0f)
			return;
		scale_by(placement, scale);
		h2_ce_put_u16(placement + PLACEMENT_FLAGS_OFFSET, (uint16_t)(flags & ~HIGH_RESOLUTION_SCALE_FLAG));
		pass->report->placements++;
	}
}

/* each element's placement (at offset in it) in a block of elements_size
ones: a static or meter element's, drawing its own bitmap */
static void block_elements(struct hud_pass *pass, unsigned char const *block, uint32_t element_size, uint32_t offset)
{
	uint32_t count, k;
	unsigned char *element = h2_ce_tags_block(pass->tags, block, element_size, &count);

	if (!element)
		return;
	for (k = 0; k < count; k++, element += element_size)
		placement_convert(pass, element + offset, element + offset + ELEMENT_BITMAP_OFFSET, TRUE);
}

/* the items of a block of crosshairs or overlays, each drawing its
crosshair's or overlay's bitmap */
static void block_items(struct hud_pass *pass, unsigned char const *block, uint32_t item_size)
{
	uint32_t count, k;
	unsigned char *items = h2_ce_tags_block(pass->tags, block, WEAPON_HUD_ITEMS_BYTES, &count);

	if (!items)
		return;
	for (k = 0; k < count; k++, items += WEAPON_HUD_ITEMS_BYTES)
	{
		uint32_t item_count, i;
		unsigned char *item = h2_ce_tags_block(pass->tags, items + WEAPON_HUD_ITEMS_OFFSET, item_size, &item_count);

		if (!item)
			continue;
		for (i = 0; i < item_count; i++, item += item_size)
			placement_convert(pass, item, items + WEAPON_HUD_ITEMS_BITMAP_OFFSET, FALSE);
	}
}

static void unit_hud(struct hud_pass *pass, unsigned char *hud)
{
	size_t k;

	for (k = 0; k < sizeof(unit_elements) / sizeof(unit_elements[0]); k++)
		placement_convert(pass, hud + unit_elements[k], hud + unit_elements[k] + ELEMENT_BITMAP_OFFSET, TRUE);
	/* (the motion sensor's blips: a placement drawing no bitmap of its own) */
	placement_convert(pass, hud + UNIT_HUD_BLIPS_OFFSET, NULL, TRUE);
	block_elements(pass, hud + UNIT_HUD_OVERLAYS_OFFSET, UNIT_HUD_OVERLAY_BYTES, 0);
	block_elements(pass, hud + UNIT_HUD_METERS_OFFSET, UNIT_HUD_METER_BYTES, UNIT_HUD_METER_BACKGROUND_OFFSET);
	block_elements(pass, hud + UNIT_HUD_METERS_OFFSET, UNIT_HUD_METER_BYTES, UNIT_HUD_METER_METER_OFFSET);
}

static void weapon_hud(struct hud_pass *pass, unsigned char *hud)
{
	block_elements(pass, hud + WEAPON_HUD_STATICS_OFFSET, WEAPON_HUD_ELEMENT_BYTES, WEAPON_HUD_ELEMENT_OFFSET);
	block_elements(pass, hud + WEAPON_HUD_METERS_OFFSET, WEAPON_HUD_ELEMENT_BYTES, WEAPON_HUD_ELEMENT_OFFSET);
	/* (a number keeps its flag on Halo PC's canvas: its digits are drawn at
	half size for it; on MCC's, it is brought to the Xbox's as any placement
	drawing no bitmap of its own, its digits halved with the HUD digits) */
	if (pass->mcc)
	{
		uint32_t count, k;
		unsigned char *number = h2_ce_tags_block(pass->tags, hud + WEAPON_HUD_NUMBERS_OFFSET, WEAPON_HUD_NUMBER_BYTES,
			&count);

		for (k = 0; number && k < count; k++, number += WEAPON_HUD_NUMBER_BYTES)
			placement_convert(pass, number + WEAPON_HUD_ELEMENT_OFFSET, NULL, TRUE);
	}
	block_items(pass, hud + WEAPON_HUD_CROSSHAIRS_OFFSET, CROSSHAIR_ITEM_BYTES);
	block_items(pass, hud + WEAPON_HUD_OVERLAYS_OFFSET, OVERLAY_ITEM_BYTES);
}

static void grenade_hud(struct hud_pass *pass, unsigned char *hud)
{
	size_t k;
	uint32_t count, i;
	unsigned char *item;

	for (k = 0; k < sizeof(grenade_elements) / sizeof(grenade_elements[0]); k++)
		placement_convert(pass, hud + grenade_elements[k], hud + grenade_elements[k] + ELEMENT_BITMAP_OFFSET, TRUE);
	if (pass->mcc)
		placement_convert(pass, hud + GRENADE_HUD_NUMBERS_OFFSET, NULL, TRUE);
	item = h2_ce_tags_block(pass->tags, hud + GRENADE_HUD_OVERLAY_ITEMS_OFFSET, OVERLAY_ITEM_BYTES, &count);
	if (!item)
		return;
	for (i = 0; i < count; i++, item += OVERLAY_ITEM_BYTES)
		placement_convert(pass, item, hud + GRENADE_HUD_OVERLAY_BITMAP_OFFSET, FALSE);
}

static void hud_globals(struct hud_pass *pass, unsigned char *globals)
{
	int k;

	/* (Halo PC's messages are placed as the Xbox's; MCC's on its canvas) */
	if (!pass->mcc)
		return;
	placement_convert(pass, globals + HUD_GLOBALS_MESSAGING_OFFSET, NULL, TRUE);
	for (k = 0; k < MARGIN_COUNT; k++)
	{
		unsigned char *waypoint = globals + HUD_GLOBALS_WAYPOINT_MARGINS_OFFSET + 4 * k;
		unsigned char *damage = globals + HUD_GLOBALS_DAMAGE_MARGINS_OFFSET + 2 * k;

		put_float(waypoint, get_float(waypoint) * 0.5f);
		h2_ce_put_u16(damage, (uint16_t)((int16_t)h2_ce_u16(damage) / 2));
	}
	pass->report->globals++;
}

static void hud_number(struct hud_pass *pass, unsigned char *number)
{
	int k;

	if (!pass->mcc)
		return;
	/* (each metric half its size, a half pixel up: the kit's numbers are
	drawn as the Xbox's, with no MCC canvas the draw knows of) */
	for (k = 0; k < HUD_NUMBER_METRIC_COUNT; k++)
	{
		int metric = (signed char)number[HUD_NUMBER_METRICS_OFFSET + k];

		number[HUD_NUMBER_METRICS_OFFSET + k] = (unsigned char)(metric < 0 ? metric / 2 : (metric + 1) / 2);
	}
	pass->report->numbers++;
}

/* ---------- public code */

void h2_ce_hud_convert(
	struct h2_ce_map_tags const *tags,
	boolean mcc,
	struct h2_ce_hud_report *report)
{
	struct hud_pass pass;
	int32_t index;

	memset(report, 0, sizeof(*report));
	pass.tags = tags;
	pass.mcc = mcc;
	pass.report = report;
	for (index = 0; index < tags->tag_count; index++)
	{
		unsigned char *instance = h2_ce_tags_instance(tags, index);
		unsigned char *root;
		uint32_t group;

		if (!instance)
			return;
		group = h2_ce_u32(instance + INSTANCE_GROUP_OFFSET);
		if (group == GROUP('u', 'n', 'h', 'i') && (root = h2_ce_tags_root(tags, index, UNIT_HUD_BYTES)) != NULL)
			unit_hud(&pass, root);
		else if (group == GROUP('w', 'p', 'h', 'i') && (root = h2_ce_tags_root(tags, index, WEAPON_HUD_BYTES)) != NULL)
			weapon_hud(&pass, root);
		else if (group == GROUP('g', 'r', 'h', 'i') && (root = h2_ce_tags_root(tags, index, GRENADE_HUD_BYTES)) != NULL)
			grenade_hud(&pass, root);
		else if (group == GROUP('h', 'u', 'd', 'g') && (root = h2_ce_tags_root(tags, index, HUD_GLOBALS_BYTES)) != NULL)
			hud_globals(&pass, root);
		else if (group == GROUP('h', 'u', 'd', '#') && (root = h2_ce_tags_root(tags, index, HUD_NUMBER_BYTES)) != NULL)
			hud_number(&pass, root);
	}
}
