/*
MOD_HUD_PICTURES.C

A mod's high-res pictures of the map's HUD bitmaps: an 8-bit RGB or RGBA
PNG beside where the bitmap's tag file would be, named after it with
.hires.png in place of .bitmap (tags\ui\hud\bitmaps\combined\
hud_waypoints.hires.png). With the high-res HUD on (display.high_res_hud)
it is drawn in place of the bitmap's first bitmap, as the HUD's own
high-res redraws are (port/linux/src/hud_hires.c): laid out as that bitmap
is, a whole multiple of its size, the same multiple both ways. The game
still sizes and places the bitmap by its tag, so nothing it plays changes.

Only the HUD's bitmaps (tags under ui\hud\) are looked for, so a world
texture is never drawn from a picture. They are found as the mods are
(mods.c: as the map loads, and when the mods are reloaded or reordered),
in the mod played last that has one. A picture that cannot be read, or is
not a multiple of its bitmap, is logged and the bitmap drawn as it is.

Based on work by Guven and chester (OpenCE #918), relicensed under their
12-05 grant: the picture beside the tag, its layout and fit rules, and
checking a bitmap's pixels by their place in the texture cache.
*/

#ifdef HALO_MODS

/* ---------- headers */

#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmap_group_lookup.h"
#include "cache/cache_files.h"
#include "tag_files/tag_groups.h"
#include "../../../linux/game/mods.h"

#include <string.h>

/* ---------- the platform layer's (port/linux/src) */

char *tag_get_name(long tag_index);
void platform_log(char const *format, ...);
/* (hud_hires.c) the mods' pictures changed: the texture cache asks again */
void hud_hires_mod_pictures_changed(void);

/* ---------- constants */

/* the picture's file, beside the tag's */
#define HIRES_FILE_EXTENSION ".hires.png"
/* the HUD's tags: the only ones looked for */
#define HUD_TAG_PREFIX "ui\\hud\\"

enum
{
	/* a mod replaces few of the HUD's bitmaps */
	MAXIMUM_MOD_HUD_PICTURES = 64,
};

/* ---------- globals */

static struct
{
	struct bitmap_data const *bitmap;
	long file;
} mod_hud_pictures[MAXIMUM_MOD_HUD_PICTURES];
static long mod_hud_picture_count = 0;

/* ---------- public code */

long mod_hud_pictures_update(
	boolean remove_all)
{
	struct tag_iterator iterator;
	long tag_index;
	long count = 0;
	boolean full_told = FALSE;

	if (!remove_all)
	{
		tag_iterator_new(&iterator, BITMAP_GROUP_TAG);
		while ((tag_index = tag_iterator_next(&iterator)) != NONE)
		{
			char const *name = tag_get_name(tag_index);
			struct bitmap_data *bitmap;
			long file;

			if (!name || strncmp(name, HUD_TAG_PREFIX, sizeof(HUD_TAG_PREFIX) - 1))
				continue;
			file = mods_tag_file_find(tag_index, HIRES_FILE_EXTENSION);
			if (file == NONE)
				continue;
			/* (a 2D first bitmap's only, as the HUD's own redraws) */
			bitmap = bitmap_group_try_and_get_bitmap(tag_index, 0);
			if (!bitmap || bitmap->type != 0 || bitmap->depth > 1)
			{
				platform_log("mods: %s%s left out: its bitmap is not a 2D picture", name, HIRES_FILE_EXTENSION);
				continue;
			}
			if (count >= MAXIMUM_MOD_HUD_PICTURES)
			{
				if (!full_told)
					platform_log("mods: more than %d HUD pictures: the rest are left out", MAXIMUM_MOD_HUD_PICTURES);
				full_told = TRUE;
				continue;
			}
			mod_hud_pictures[count].bitmap = bitmap;
			mod_hud_pictures[count].file = file;
			count++;
			platform_log("mods: %s is drawn from %s%s with the high-res HUD (its bitmap %dx%d)", name, name,
				HIRES_FILE_EXTENSION, bitmap->width, bitmap->height);
		}
	}
	if (count || mod_hud_picture_count)
	{
		mod_hud_picture_count = count;
		hud_hires_mod_pictures_changed();
	}

	return count;
}

long mod_hud_picture_at(
	unsigned long address,
	long width,
	long height)
{
	long index;

	for (index = 0; address && index < mod_hud_picture_count; index++)
	{
		struct bitmap_data const *bitmap = mod_hud_pictures[index].bitmap;

		/* (its pixels where the texture cache has them, as hud_hires_tags.c
		finds the HUD's own) */
		if (bitmap->cache_block_index != NONE &&
			(unsigned long)bitmap->base_address == address &&
			bitmap->width == width &&
			bitmap->height == height)
		{
			return mod_hud_pictures[index].file;
		}
	}

	return NONE;
}

#endif /* HALO_MODS */
