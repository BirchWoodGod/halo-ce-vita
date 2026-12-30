/*
H3_EMBLEM.C

(Halo 3 mode) a player's emblem made from the open map's tags for the
screens that have a place for one: see h3_emblem.h.
*/

#include "cseries.h"
#include "h3_cache.h"
#include "h3_emblem.h"

#include <stdlib.h>
#include <string.h>

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)

long h3_emblem_palette(struct h3_cache *cache, unsigned long *colours, long most) { (void)cache; (void)colours; (void)most; return 0; }
long h3_emblem_level_palette(unsigned long *colours, long most) { (void)colours; (void)most; return 0; }
unsigned char *h3_emblem_rgba(struct h3_cache *cache, unsigned char const *emblem, unsigned long const *palette, long palette_count,
	unsigned long *side) { (void)cache; (void)emblem; (void)palette; (void)palette_count; *side = 0; return NULL; }
void h3_emblem_free(unsigned char *rgba) { (void)rgba; }
void h3_emblem_colours(unsigned char const *emblem, unsigned long const *palette, long palette_count, unsigned long *colours)
{
	(void)emblem; (void)palette; (void)palette_count;
	colours[0] = colours[1] = colours[2] = 0;
}

#else

/* (the C library's heap, as the other Halo 3 interface files': this engine's free halts on NULL) */
#undef malloc
#undef free

void h3_bitmap_image_read_rgba(struct h3_cache *cache, long tag, long image, unsigned char **pixels, unsigned long *width,
	unsigned long *height);
void h3_bitmap_free(unsigned char *pixels);
void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);

enum
{
	/* the background shapes' sheet: 66 x 66 cells, seven across, each shape a texel in from its cell's edges */
	H3_EMBLEM_SHAPE_CELL = 66,
	H3_EMBLEM_SHAPE_ACROSS = 7,
	/* the most texels an emblem's image is made with, a side */
	H3_EMBLEM_LARGEST = 256,
};

long h3_emblem_palette(struct h3_cache *cache, unsigned long *colours, long most)
{
	long tag, count = 0, i, made = 0;
	struct h3_cache_tag t;
	unsigned long elements = 0;

	if (!cache)
		return 0;
	/* (the globals' profile colours: matg's block at 0x470 as the tags are read - the 360's at 0x188, which h3_cache.c
	reads as MCC's -, 0xC each: red, green, blue, Steel first) */
	tag = h3_cache_find_tag(cache, 'matg', NULL);
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !t.address || !h3_cache_block(cache, t.address + 0x470, 0xC, &count, &elements) ||
		count <= 0 || count > 64)
	{
		return 0;
	}
	for (i = 0; i < count && made < most; i++)
	{
		unsigned long rgb = 0;
		int c;

		for (c = 0; c < 3; c++)
		{
			float v = h3_cache_readf(cache, elements + 0xC * (unsigned long)i + 4 * (unsigned long)c);

			rgb = (rgb << 8) | (unsigned long)(255.0f * (v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v) + 0.5f);
		}
		colours[made++] = rgb;
	}
	return made;
}

long h3_emblem_level_palette(unsigned long *colours, long most)
{
	extern unsigned long halo_map_generation;
	struct h3_cache *h3_hud_parts_cache(void);
	static unsigned long generation;
	static boolean read;
	static unsigned long palette[H3_EMBLEM_PALETTE];
	static long count;
	static unsigned long tried_at;
	long k;

	if (!read || generation != halo_map_generation)
	{
		struct h3_cache *cache;

		/* (no Halo 3 level in yet, or its file not opened: asked again a second later) */
		count = 0;
		if (tried_at && system_milliseconds() - tried_at < 1000)
			return 0;
		tried_at = system_milliseconds();
		if (!(cache = h3_hud_parts_cache()))
			return 0;
		tried_at = 0;
		read = TRUE;
		generation = halo_map_generation;
		count = h3_emblem_palette(cache, palette, H3_EMBLEM_PALETTE);
		h3_cache_close(cache);
	}
	for (k = 0; k < count && k < most; k++)
		colours[k] = palette[k];
	return k;
}

void h3_emblem_colours(unsigned char const *emblem, unsigned long const *palette, long palette_count, unsigned long *colours)
{
	int k;

	/* (no emblem chosen - all six numbers 0, the appearance's default -: the colours the front end shows a profile
	that has chosen none in, h3_menu.c's stand-in, so every machine draws it as its owner sees it) */
	for (k = 0; k < H3_EMBLEM_NUMBERS && !emblem[k]; k++)
		;
	if (k == H3_EMBLEM_NUMBERS)
	{
		colours[0] = 0xE8E8E8UL, colours[1] = 0x5A7590UL, colours[2] = 0x2C3A4CUL;
		return;
	}
	for (k = 0; k < 3; k++)
	{
		long number = emblem[3 + k];

		colours[k] = palette_count > 0 ? palette[number < palette_count ? number : 0] : 0x5E6A73UL;
	}
	if (emblem[2])
		colours[1] = colours[0];
}

unsigned char *h3_emblem_rgba(struct h3_cache *cache, unsigned char const *emblem, unsigned long const *palette, long palette_count,
	unsigned long *side)
{
	long sheet, shapes;
	unsigned char *icon = NULL, *shape = NULL, *rgba;
	unsigned long w = 0, h = 0, shape_w = 0, shape_h = 0, n, i, drawn = 0;
	unsigned long colours[3];
	short sprite;

	*side = 0;
	if (!cache || !emblem)
		return NULL;
	sheet = h3_cache_find_tag(cache, 'bitm', "ui\\halox\\common\\common_bitmaps\\emblems");
	if (sheet == NONE)
		return NULL;
	h3_bitmap_image_read_rgba(cache, sheet, emblem[0], &icon, &w, &h);
	/* (an icon number past the sheet's: its first, as a new profile's) */
	if (!icon && emblem[0])
		h3_bitmap_image_read_rgba(cache, sheet, 0, &icon, &w, &h);
	if (!icon || !w || w != h || (w & (w - 1)) || w > H3_EMBLEM_LARGEST)
	{
		if (icon)
			h3_bitmap_free(icon);
		return NULL;
	}
	/* (the background's shape: the EMBLEM pane's sheet, in the background list's order but for its first and its
	twenty-fifth, which stand the other way round - "Blank" is the empty cell) */
	sprite = emblem[1] == 0 ? 24 : emblem[1] == 24 ? 0 : (short)emblem[1];
	shapes = h3_cache_find_tag(cache, 'bitm', "ui\\halox\\start_menu\\panes\\settings_appearance_emblem\\emblem_backgrounds_ui");
	if (shapes != NONE)
		h3_bitmap_image_read_rgba(cache, shapes, 0, &shape, &shape_w, &shape_h);
	h3_emblem_colours(emblem, palette, palette_count, colours);
	n = w * h;
	if ((rgba = malloc(4 * (size_t)n)) == NULL)
	{
		h3_bitmap_free(icon);
		if (shape)
			h3_bitmap_free(shape);
		return NULL;
	}
	for (i = 0; i < n; i++)
	{
		unsigned char const *q = icon + 4 * i;
		unsigned char *out = rgba + 4 * i;
		float m[3] = { q[0] / 255.0f, q[1] / 255.0f, q[2] / 255.0f }, o[3] = { 0.0f, 0.0f, 0.0f };
		float cover = m[0] > m[1] ? (m[0] > m[2] ? m[0] : m[2]) : (m[1] > m[2] ? m[1] : m[2]);
		float field = 1.0f;
		int j, c;

		if (shape)
		{
			/* (the cell's inside, a texel in from its edges, stretched over the emblem) */
			float fx = ((float)(i % w) + 0.5f) / (float)w, fy = ((float)(i / w) + 0.5f) / (float)h;
			unsigned long sx = (unsigned long)((float)H3_EMBLEM_SHAPE_CELL * (float)(sprite % H3_EMBLEM_SHAPE_ACROSS) + 1.0f +
				(float)(H3_EMBLEM_SHAPE_CELL - 2) * fx);
			unsigned long sy = (unsigned long)((float)H3_EMBLEM_SHAPE_CELL * (float)(sprite / H3_EMBLEM_SHAPE_ACROSS) + 1.0f +
				(float)(H3_EMBLEM_SHAPE_CELL - 2) * fy);

			field = sx < shape_w && sy < shape_h ? shape[4 * (sy * shape_w + sx) + 3] / 255.0f : 0.0f;
		}
		/* (each mask in its colour, and the field where the icon is not in the background's) */
		for (j = 0; j < 3; j++)
			for (c = 0; c < 3; c++)
				o[c] += m[j] * (float)((colours[j] >> (16 - 8 * c)) & 0xFF);
		for (c = 0; c < 3; c++)
		{
			o[c] += (1.0f - cover) * (float)((colours[2] >> (16 - 8 * c)) & 0xFF);
			out[c] = (unsigned char)(o[c] > 255.0f ? 255 : o[c]);
		}
		out[3] = shape ? (unsigned char)(255.0f * (cover > field ? cover : field)) : 255;
		drawn += out[3] > 0;
	}
	h3_bitmap_free(icon);
	if (shape)
		h3_bitmap_free(shape);
	platform_log("h3 emblem: %s: icon %d, background %d, colours %d %d %d: %lu of %lu texels drawn", h3_cache_name(cache), (int)emblem[0],
		(int)emblem[1], (int)emblem[3], (int)emblem[4], (int)emblem[5], drawn, n);
	/* (a sheet whose images this map holds no pixels of: none, so the screen draws its stand-in) */
	if (!drawn)
	{
		free(rgba);
		return NULL;
	}
	*side = w;
	return rgba;
}

void h3_emblem_free(unsigned char *rgba)
{
	if (rgba)
		free(rgba);
}

#endif
