/*
H3_FONT.C

Halo 3's own fonts, from the player's disc: maps\fonts\font_package.bin (the
English package; little-endian on the Xbox 360 as well). Read once, each
font's characters unpacked into one texture (white, the glyphs' coverage its
alpha), drawn as quads by h3_menu.c with Halo 3's metrics: each character's
advance, bitmap origin, the font's ascent and descent and its kerning pairs.

The file (worked out from the retail maps; field names as the public
TagTool's FontPackage.cs reads the same format, Halo Online's - read as a
reference only, nothing taken from it):
- header: version 0xC0000003, font count, 16 font entries of 12 bytes (font
  header offset, size, first block, block count), a font id -> font map of
  16 longs (the text widgets' "custom font" ids), the font headers' offset
  and size, the block table's offset and count (first, last key).
- a font header: version, name[32], ascend, descend, lead height, lead width
  (shorts), kerning pairs' offset (from the header) and count, 256 bytes of
  each first character's first pair; a pair is (second character, offset).
- blocks of 0x8000 after the first: table offset, count, data offset, data
  size (shorts), then (key = font << 16 | character, data offset) pairs; a
  character: advance, packed size, width, height, origin x, origin y
  (shorts), then the packed pixels.
- packed pixels, a byte each: 00nnnnnn (n > 0) n clear; 0x00 and two bytes a
  literal A4R4G4B4 pixel (its colour the base after); 01nnnnnn n at full
  cover; 10aaaccc one at level a, then by c: 1, 2, 3 = 4, 3, 2 full, 4..7 =
  5, 4, 3, 2 clear; 11aaabbb two pixels at levels a and b. A level L (0..7)
  is the 4-bit alpha 2L + (L & 1).

HALO_H3_FONT=0: this engine's interface font instead.
*/

#include "cseries.h"
#include "h3_cache.h"
#include "h3_level.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "bitmaps/bitmap_group.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static float font_wide(void);

#include "h3_font.h"

#if defined(HALO_GAME_BROWSER)
#include "../../src/ui_font.h"
#endif

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)

boolean h3_font_ready(void) { return FALSE; }
void h3_font_discard(void) {}
void h3_font_transform(float const *matrix) { (void)matrix; }
float h3_font_measure(short font_id, wchar_t const *text, long count) { (void)font_id; (void)text; (void)count; return 0.0f; }
short h3_font_ascent(short font_id) { (void)font_id; return 0; }
short h3_font_descent(short font_id) { (void)font_id; return 0; }
boolean h3_font_draw(short font_id, wchar_t const *text, long count, float x, float baseline, float scale, pixel32 color, short blend)
{
	(void)font_id; (void)text; (void)count; (void)x; (void)baseline; (void)scale; (void)color; (void)blend;
	return FALSE;
}
boolean h3_font_glyph(short font_id, wchar_t character, struct h3_font_glyph *glyph)
{
	(void)font_id; (void)character; (void)glyph;
	return FALSE;
}

#else

#undef malloc
#undef free
#undef calloc
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

void platform_log(char const *format, ...);
void platform_contiguous_side_begin(void);
void platform_contiguous_side_end(void);

enum
{
	H3F_MAXIMUM_FONTS = 16,
	H3F_BLOCK = 0x8000,
	H3F_ATLAS_WIDTH = 1024,
	H3F_MAXIMUM_SIDE = 2048,
};

struct h3f_glyph
{
	unsigned short character;
	short advance;
	short width, height;
	short origin_x, origin_y;
	short x, y;                  /* (in the atlas) */
};

struct h3f_font
{
	char name[32];
	short ascend, descend, lead_height, lead_width;
	unsigned char kerning_first[256];
	short kerning_count;
	unsigned char (*kerning)[2];  /* (second character, signed offset) */
	long glyph_count;
	struct h3f_glyph *glyphs;    /* (by character) */
	struct bitmap_data *atlas;
	long atlas_width, atlas_height;
	/* (font pixels a texel of the atlas: 1, but our own font's, drawn finer) */
	float unit;
};

static struct
{
	boolean tried, ready;
	long font_count;
	long map[H3F_MAXIMUM_FONTS];
	struct h3f_font fonts[H3F_MAXIMUM_FONTS];
	/* (H3_FONT_OURS: tried, and made) */
	boolean ours_tried;
	struct h3f_font ours;
	/* (H3_FONT_ICONS: MCC's icon package's menu font, tried, and read) */
	boolean icons_tried;
	struct h3f_font icons;
} h3f;

static unsigned long le32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static unsigned short le16(unsigned char const *p)
{
	return (unsigned short)(p[0] | (p[1] << 8));
}

/* packed pixels to count B, G, R, A texels (the colour the base: white, or a literal pixel's) */
static void unpack(unsigned char const *data, long size, unsigned char *out, long count)
{
	static signed char const runs[8][2] = { { 0, 0 }, { 4, 7 }, { 3, 7 }, { 2, 7 }, { 5, 0 }, { 4, 0 }, { 3, 0 }, { 2, 0 } };
	unsigned char base[3] = { 255, 255, 255 };
	long i = 0, n = 0, k;

#define PUT(alpha) (out[4 * n] = base[0], out[4 * n + 1] = base[1], out[4 * n + 2] = base[2], out[4 * n + 3] = (unsigned char)(alpha), n++)
#define LEVEL(l) (17 * (2 * (l) + ((l) & 1)))
	memset(out, 0, 4 * (size_t)count);
	while (i < size && n < count)
	{
		unsigned char c = data[i];

		switch (c >> 6)
		{
		case 0:
			if (!c)
			{
				/* (a literal A4R4G4B4 pixel, high byte first: its colour the base from here) */
				if (i + 2 < size)
				{
					base[2] = (unsigned char)(17 * (data[i + 1] & 15));
					base[1] = (unsigned char)(17 * (data[i + 2] >> 4));
					base[0] = (unsigned char)(17 * (data[i + 2] & 15));
					PUT(17 * (data[i + 1] >> 4));
				}
				i += 3;
				continue;
			}
			for (k = 0; k < (c & 63) && n < count; k++)
				PUT(0);
			break;
		case 1:
			for (k = 0; k < (c & 63) && n < count; k++)
				PUT(255);
			break;
		case 2:
			PUT(LEVEL((c >> 3) & 7));
			for (k = 0; k < runs[c & 7][0] && n < count; k++)
				PUT(LEVEL(runs[c & 7][1]));
			break;
		default:
			PUT(LEVEL((c >> 3) & 7));
			if (n < count)
				PUT(LEVEL(c & 7));
			break;
		}
		i++;
	}
#undef LEVEL
#undef PUT
}

static int glyph_compare(void const *a, void const *b)
{
	return (int)((struct h3f_glyph const *)a)->character - (int)((struct h3f_glyph const *)b)->character;
}

static struct h3f_glyph const *glyph_of(struct h3f_font const *font, unsigned short character)
{
	long low = 0, high = font->glyph_count - 1;

	while (low <= high)
	{
		long middle = (low + high) / 2;

		if (font->glyphs[middle].character == character)
			return &font->glyphs[middle];
		if (font->glyphs[middle].character < character)
			low = middle + 1;
		else
			high = middle - 1;
	}
	return NULL;
}

static struct bitmap_data *atlas_new(long width, long height, unsigned char const *bgra)
{
	struct bitmap_data *bitmap = malloc(sizeof(*bitmap));
	boolean made;
	void *staged = NULL;

	if (!bitmap)
		return NULL;
	memset(bitmap, 0, sizeof(*bitmap));
	bitmap->signature = BITMAP_GROUP_TAG;
	bitmap->width = (short)width;
	bitmap->height = (short)height;
	bitmap->depth = 1;
	bitmap->format = 11;   /* (A8R8G8B8) */
	bitmap->flags = FLAG(0);
	bitmap->tag_index = NONE;
	bitmap->cache_block_index = NONE;
	/* (the pixels by an address a 32-bit field holds while they upload: a
	copy in the mode's heap where they lie outside it, h2_heap.h) */
	bitmap->base_address = (unsigned long)(__UINTPTR_TYPE__)h2_heap_address_for(bgra, (size_t)width * height * 4, &staged);
	platform_contiguous_side_begin();
	made = rasterizer_bitmap_new(bitmap) && bitmap->hardware_format;
	if (made)
		rasterizer_bitmap_changed(bitmap);
	platform_contiguous_side_end();
	bitmap->base_address = XBOX_NULL;
	if (staged)
		h2_heap_free(staged);
	if (!made)
	{
		free(bitmap);
		return NULL;
	}
	return bitmap;
}

/* a font's characters (all its blocks') unpacked into its atlas */
/* (a package's blocks: 0x8000 bytes each in the disc's (0xC0000003), 0xC000 in MCC's icon package (0xC0000004),
whose characters' advance and packed size are longs - a 16-byte head before the pixels, not 12) */
struct h3f_layout
{
	unsigned long block;
	boolean wide;
};

static unsigned long character_packed(unsigned char const *file, unsigned long character, struct h3f_layout const *layout)
{
	return layout->wide ? le32(file + character + 4) : le16(file + character + 2);
}

static void font_build(unsigned char const *file, unsigned long size, long font_index, struct h3f_font *font, unsigned long table, long blocks,
	struct h3f_layout const *layout)
{
	unsigned long head = layout->wide ? 16 : 12, fields = layout->wide ? 8 : 4;
	long b, count = 0, k, x = 1, y = 1, row = 0, height;
	unsigned char *bgra, *alpha;
	boolean linear = !getenv("HALO_H3_MENU_LINEAR") || atoi(getenv("HALO_H3_MENU_LINEAR")) != 0;

	/* (the characters: counted, then placed in rows of the atlas's width) */
	for (b = 0; b < blocks; b++)
	{
		unsigned long at = (unsigned long)(b + 1) * layout->block;
		long n;

		if (at + 8 > size || (le32(file + table + 8 * b) >> 16) > (unsigned long)font_index ||
			(le32(file + table + 8 * b + 4) >> 16) < (unsigned long)font_index)
		{
			continue;
		}
		n = (short)le16(file + at + 2);
		for (k = 0; k < n; k++)
		{
			unsigned long entry = at + le16(file + at) + 8 * (unsigned long)k;

			if (entry + 8 <= size && (long)(le32(file + entry) >> 16) == font_index)
				count++;
		}
	}
	if (!count || !(font->glyphs = calloc((size_t)count, sizeof(*font->glyphs))))
		return;
	for (b = 0; b < blocks; b++)
	{
		unsigned long at = (unsigned long)(b + 1) * layout->block;
		long n;

		if (at + 8 > size)
			continue;
		n = (short)le16(file + at + 2);
		for (k = 0; k < n && font->glyph_count < count; k++)
		{
			unsigned long entry = at + le16(file + at) + 8 * (unsigned long)k, character;
			struct h3f_glyph *g;

			if (entry + 8 > size || (long)(le32(file + entry) >> 16) != font_index)
				continue;
			character = at + le32(file + entry + 4);
			if (character > size || size - character < head)
				continue;
			g = &font->glyphs[font->glyph_count];
			g->character = (unsigned short)(le32(file + entry) & 0xFFFF);
			g->advance = (short)le16(file + character);
			g->width = (short)le16(file + character + fields);
			g->height = (short)le16(file + character + fields + 2);
			g->origin_x = (short)le16(file + character + fields + 4);
			g->origin_y = (short)le16(file + character + fields + 6);
			if (g->width < 0 || g->height < 0 || g->width > 256 || g->height > 256)
				continue;
			if (x + g->width + 1 > H3F_ATLAS_WIDTH)
			{
				x = 1;
				y += row + 1;
				row = 0;
			}
			g->x = (short)x;
			g->y = (short)y;
			x += g->width + 1;
			if (g->height > row)
				row = g->height;
			font->glyph_count++;
		}
	}
	qsort(font->glyphs, (size_t)font->glyph_count, sizeof(*font->glyphs), glyph_compare);
	for (height = 64; height < y + row + 1 && height < H3F_MAXIMUM_SIDE; height <<= 1)
		;
	if (y + row + 1 > height || !(bgra = calloc((size_t)(H3F_ATLAS_WIDTH * height), 4)))
		return;
	/* (white where no letter is too, at no cover: a letter's edge, filtered with the clear texels round it, stays its
	colour rather than darkening) */
	for (k = 0; k < H3F_ATLAS_WIDTH * height; k++)
		bgra[4 * k] = bgra[4 * k + 1] = bgra[4 * k + 2] = 255;
	alpha = malloc(4 * 256 * 256);
	/* (each character's pixels again, by its key) */
	for (b = 0; alpha && b < blocks; b++)
	{
		unsigned long at = (unsigned long)(b + 1) * layout->block;
		long n;

		if (at + 8 > size)
			continue;
		n = (short)le16(file + at + 2);
		for (k = 0; k < n; k++)
		{
			unsigned long entry = at + le16(file + at) + 8 * (unsigned long)k, character, packed;
			struct h3f_glyph const *g;
			long gx, gy;

			if (entry + 8 > size || (long)(le32(file + entry) >> 16) != font_index ||
				!(g = glyph_of(font, (unsigned short)(le32(file + entry) & 0xFFFF))))
			{
				continue;
			}
			character = at + le32(file + entry + 4);
			if (character > size || size - character < head)
				continue;
			packed = character_packed(file, character, layout);
			if (packed > size - character - head || !g->width || !g->height)
				continue;
			unpack(file + character + head, (long)packed, alpha, (long)g->width * g->height);
			for (gy = 0; gy < g->height; gy++)
			{
				for (gx = 0; gx < g->width; gx++)
				{
					unsigned char *p = bgra + 4 * ((g->y + gy) * H3F_ATLAS_WIDTH + g->x + gx);

					memcpy(p, alpha + 4 * (gy * g->width + gx), 4);
					/* (a letter white - its edges' literal pixels' colours are off-white: the text
					is tinted -; the private ones, the controller's buttons, in their colours) */
					if (g->character < 0xE000)
						p[0] = p[1] = p[2] = 255;
					/* (Halo 3 blends text in linear light: over a dark ground a
					letter's edge at coverage a shows sqrt a of its colour -
					h3_menu.c's ui_linear. HALO_H3_MENU_LINEAR=0: as before) */
					if (linear)
						p[3] = (unsigned char)(255.0f * sqrtf(p[3] / 255.0f) + 0.5f);
				}
			}
		}
	}
	free(alpha);
	font->atlas = atlas_new(H3F_ATLAS_WIDTH, height, bgra);
	font->atlas_width = H3F_ATLAS_WIDTH;
	font->atlas_height = height;
	free(bgra);
}

static void h3f_load(void)
{
	char path[512];
	FILE *stream;
	unsigned char *file = NULL;
	long size = 0, k;
	unsigned long table;
	long blocks;
	char const *setting = getenv("HALO_H3_FONT");
	static struct h3f_layout const disc_layout = { H3F_BLOCK, FALSE };

	h3f.tried = TRUE;
	if (setting && !atoi(setting))
		return;
	snprintf(path, sizeof(path), "%sfonts\\font_package.bin", H3_MAPS_FOLDER);
	if (!(stream = fopen(path, "rb")))
	{
		platform_log("h3 font: %s: not found (this engine's font)", path);
		return;
	}
	if (fseek(stream, 0, SEEK_END) == 0 && (size = ftell(stream)) > 0x1000 && size < (16L << 20) && fseek(stream, 0, SEEK_SET) == 0 &&
		(file = malloc((size_t)size)) != NULL && fread(file, 1, (size_t)size, stream) != (size_t)size)
	{
		free(file);
		file = NULL;
	}
	fclose(stream);
	if (!file || le32(file) != 0xC0000003UL || (h3f.font_count = (long)le32(file + 4)) < 1 || h3f.font_count > H3F_MAXIMUM_FONTS)
	{
		platform_log("h3 font: %s: not a Halo 3 font package", path);
		free(file);
		h3f.font_count = 0;
		return;
	}
	for (k = 0; k < H3F_MAXIMUM_FONTS; k++)
		h3f.map[k] = (long)le32(file + 8 + 12 * H3F_MAXIMUM_FONTS + 4 * k);
	table = le32(file + 8 + 16 * H3F_MAXIMUM_FONTS + 8);
	blocks = (long)le32(file + 8 + 16 * H3F_MAXIMUM_FONTS + 12);
	if (blocks < 1 || (unsigned long)blocks >= (unsigned long)size / H3F_BLOCK || table > (unsigned long)size ||
		8UL * (unsigned long)blocks > (unsigned long)size - table || (unsigned long)(blocks + 1) * H3F_BLOCK > (unsigned long)size)
		blocks = 0;
	for (k = 0; k < h3f.font_count; k++)
	{
		struct h3f_font *font = &h3f.fonts[k];
		unsigned long header = le32(file + 8 + 12 * k), pairs;

		if (header > (unsigned long)size || (unsigned long)size - header < 0x15C)
			continue;
		snprintf(font->name, sizeof(font->name), "%.31s", (char const *)file + header + 4);
		font->ascend = (short)le16(file + header + 0x24);
		font->descend = (short)le16(file + header + 0x26);
		font->lead_height = (short)le16(file + header + 0x28);
		font->lead_width = (short)le16(file + header + 0x2A);
		pairs = header + le32(file + header + 0x2C);
		font->kerning_count = (short)le32(file + header + 0x30);
		memcpy(font->kerning_first, file + header + 0x34, 256);
		if (font->kerning_count > 0 && pairs + 2UL * (unsigned long)font->kerning_count <= (unsigned long)size &&
			(font->kerning = malloc(2 * (size_t)font->kerning_count)) != NULL)
		{
			memcpy(font->kerning, file + pairs, 2 * (size_t)font->kerning_count);
		}
		else
			font->kerning_count = 0;
		font->unit = 1.0f;
		font_build(file, (unsigned long)size, k, font, table, blocks, &disc_layout);
		platform_log("h3 font: %s: ascend %d descend %d, %ld characters, %d kerning pairs, atlas %ldx%ld", font->name, font->ascend,
			font->descend, font->glyph_count, font->kerning_count, font->atlas_width, font->atlas_height);
	}
	free(file);
	h3f.ready = TRUE;
}

/* (H3_FONT_ICONS) MCC's maps\fonts\font_package_icon.bin: its fonts hold only pictures - the controller's
buttons at Halo 3's characters (U+E100 A ... U+E111 the right stick), the mouse's, a few keys', medals' and
weapons' - and no letters. Laid out as the disc's package with these differences (read from the file):
version 0xC0000004; 64 font entries and a 64-long font id map (16 each in the disc's), so the font headers'
offset and size and the block table's offset and count sit at 0x408; blocks of 0xC000; a character's
advance and packed size are longs. Its font "icon\fixedsys-ui" is the one read (the menus' size: the
buttons 21 pixels square), else its second. The disc's files have no such package (their pictures are in
the fonts themselves). HALO_H3_FONT_ICONS=0: not read */
enum { H3F_ICON_FONTS = 64 };

static void icons_load(void)
{
	static struct h3f_layout const icon_layout = { 0xC000, TRUE };
	char path[512];
	FILE *stream;
	unsigned char *file = NULL;
	long size = 0, count, k, chosen = NONE, blocks;
	unsigned long table;
	char const *setting = getenv("HALO_H3_FONT_ICONS");

	h3f.icons_tried = TRUE;
	if (setting && !atoi(setting))
		return;
	snprintf(path, sizeof(path), "%sfonts\\font_package_icon.bin", H3_MAPS_FOLDER);
	if (!(stream = fopen(path, "rb")))
		return;
	if (fseek(stream, 0, SEEK_END) == 0 && (size = ftell(stream)) > 0x1000 && size < (16L << 20) && fseek(stream, 0, SEEK_SET) == 0 &&
		(file = malloc((size_t)size)) != NULL && fread(file, 1, (size_t)size, stream) != (size_t)size)
	{
		free(file);
		file = NULL;
	}
	fclose(stream);
	if (!file || le32(file) != 0xC0000004UL || (count = (long)le32(file + 4)) < 1 || count > H3F_ICON_FONTS)
	{
		platform_log("h3 font: %s: not an icon package", path);
		free(file);
		return;
	}
	table = le32(file + 8 + 16 * H3F_ICON_FONTS + 8);
	blocks = (long)le32(file + 8 + 16 * H3F_ICON_FONTS + 12);
	if (table + 8UL * (unsigned long)blocks > (unsigned long)size || blocks < 1 ||
		(unsigned long)(blocks + 1) * icon_layout.block > (unsigned long)size)
	{
		free(file);
		return;
	}
	for (k = 0; k < count; k++)
	{
		unsigned long header = le32(file + 8 + 12 * k);

		if (header + 0x2C <= (unsigned long)size && !strncmp((char const *)file + header + 4, "icon\\fixedsys-ui", 32))
			chosen = k;
	}
	if (chosen == NONE)
		chosen = count > 1 ? 1 : 0;
	{
		struct h3f_font *font = &h3f.icons;
		unsigned long header = le32(file + 8 + 12 * chosen);

		if (header + 0x2C <= (unsigned long)size)
		{
			snprintf(font->name, sizeof(font->name), "%.31s", (char const *)file + header + 4);
			font->ascend = (short)le16(file + header + 0x24);
			font->descend = (short)le16(file + header + 0x26);
			font->unit = 1.0f;
			font_build(file, (unsigned long)size, chosen, font, table, blocks, &icon_layout);
			platform_log("h3 font: %s: %s, %ld pictures, atlas %ldx%ld", path, font->name, font->glyph_count, font->atlas_width,
				font->atlas_height);
		}
	}
	free(file);
}

/* the glyph of a character in font, else - a button's picture the font lacks (MCC's files: no font has
them) - in MCC's icon package, its size there in the font's pixels (*unit: font pixels an icon pixel, the
picture as tall as the font's line and a half: the package's own line is 15 pixels, its buttons 21); the
font its texture is in */
static struct h3f_font const *glyph_find(struct h3f_font const *font, wchar_t character, struct h3f_glyph const **glyph, float *unit)
{
	/* (MCC's sandbox legends - "A Place  B Done  X Summary" - give X as U+E464, a character none of its
	fonts has; the Xbox 360's same strings have U+E102, X's picture) */
	wchar_t icon = character == 0xE464 ? 0xE102 : character;

	*glyph = glyph_of(font, (unsigned short)character);
	*unit = font->unit;
	if (!*glyph && font == &h3f.icons && icon != character)
		*glyph = glyph_of(font, (unsigned short)icon);
	if (*glyph || character < 0xE000 || character >= 0xF900 || font == &h3f.icons)
		return font;
	if (!h3f.icons_tried)
		icons_load();
	if (!h3f.icons.atlas || !(*glyph = glyph_of(&h3f.icons, (unsigned short)icon)) || h3f.icons.ascend + h3f.icons.descend <= 0)
	{
		*glyph = NULL;
		return font;
	}
	*unit = (float)(font->ascend + font->descend) * font->unit / (float)(h3f.icons.ascend + h3f.icons.descend);
	return &h3f.icons;
}

/* (H3_FONT_OURS) our small-text face as a Halo 3 font: printable ASCII and Latin-1, white with the coverage as alpha
(as font_build, its edges' alpha in linear light), drawn H3F_OURS_FINE texels a font pixel, a capital 11 font pixels tall
(Halo 3's HUD lines', h3_hud_messages.c: their capitals 11 pixels on a 720 line screen) */
enum { H3F_OURS_FINE = 3, H3F_OURS_CAPITAL = 11 };

static void ours_make(void)
{
#if defined(HALO_GAME_BROWSER)
	struct h3f_font *font = &h3f.ours;
	int font_id = POSIX_UI_FONT_MENU_SMALL, w, h, xo, yo;
	unsigned char *probe;
	unsigned char *bgra;
	float pixels, ascent = 0.0f, descent = 0.0f;
	long x = 1, y = 1, row = 0, height, k, c;
	boolean linear = !getenv("HALO_H3_MENU_LINEAR") || atoi(getenv("HALO_H3_MENU_LINEAR")) != 0;

	h3f.ours_tried = TRUE;
	if (getenv("HALO_H3_FONT_OURS") && !atoi(getenv("HALO_H3_FONT_OURS")))
		return;
	/* (the size: the one whose H is the capital's height) */
	probe = posix_ui_font_glyph(font_id, 100.0f, 'H', &w, &h, &xo, &yo);
	if (!probe || h < 10)
	{
		if (probe)
			posix_ui_font_free(probe);
		return;
	}
	posix_ui_font_free(probe);
	pixels = 100.0f * (float)(H3F_OURS_CAPITAL * H3F_OURS_FINE) / (float)h;
	if (!posix_ui_font_metrics(font_id, pixels, &ascent, &descent) ||
		!(font->glyphs = calloc(95 + 96, sizeof(*font->glyphs))))
	{
		return;
	}
	snprintf(font->name, sizeof(font->name), "ours");
	font->unit = 1.0f / (float)H3F_OURS_FINE;
	font->ascend = (short)(ascent / (float)H3F_OURS_FINE + 0.5f);
	font->descend = (short)(descent / (float)H3F_OURS_FINE + 0.5f);
	font->lead_height = (short)(font->ascend + font->descend);
	/* (the characters placed in rows of the atlas's width) */
	for (c = 32; c < 256; c++)
	{
		struct h3f_glyph *g;
		unsigned char *coverage;

		if ((c > 126 && c < 160) || !posix_ui_font_has(font_id, (unsigned int)c))
			continue;
		coverage = posix_ui_font_glyph(font_id, pixels, (unsigned int)c, &w, &h, &xo, &yo);
		if (coverage)
			posix_ui_font_free(coverage);
		if (w < 0 || h < 0 || w > 250 || h > 250)
			continue;
		g = &font->glyphs[font->glyph_count++];
		g->character = (unsigned short)c;
		g->advance = (short)(posix_ui_font_advance(font_id, pixels, (unsigned int)c, 0) + 0.5f);
		g->width = (short)w;
		g->height = (short)h;
		g->origin_x = (short)xo;
		g->origin_y = (short)-yo;
		if (x + w + 1 > H3F_ATLAS_WIDTH)
		{
			x = 1;
			y += row + 1;
			row = 0;
		}
		g->x = (short)x;
		g->y = (short)y;
		x += w + 1;
		if (h > row)
			row = h;
	}
	for (height = 64; height < y + row + 1 && height < H3F_MAXIMUM_SIDE; height <<= 1)
		;
	if (!font->glyph_count || y + row + 1 > height || !(bgra = calloc((size_t)(H3F_ATLAS_WIDTH * height), 4)))
	{
		free(font->glyphs);
		memset(font, 0, sizeof(*font));
		return;
	}
	for (k = 0; k < H3F_ATLAS_WIDTH * height; k++)
		bgra[4 * k] = bgra[4 * k + 1] = bgra[4 * k + 2] = 255;
	for (k = 0; k < font->glyph_count; k++)
	{
		struct h3f_glyph const *g = &font->glyphs[k];
		unsigned char *coverage = g->width && g->height ? posix_ui_font_glyph(font_id, pixels, g->character, &w, &h, &xo, &yo) : NULL;
		long gx, gy;

		if (!coverage)
			continue;
		for (gy = 0; gy < g->height && gy < h; gy++)
		{
			for (gx = 0; gx < g->width && gx < w; gx++)
			{
				unsigned char a = coverage[gy * w + gx];

				bgra[4 * ((g->y + gy) * H3F_ATLAS_WIDTH + g->x + gx) + 3] = linear ? (unsigned char)(255.0f * sqrtf((float)a / 255.0f) + 0.5f) : a;
			}
		}
		posix_ui_font_free(coverage);
	}
	font->atlas = atlas_new(H3F_ATLAS_WIDTH, height, bgra);
	font->atlas_width = H3F_ATLAS_WIDTH;
	font->atlas_height = height;
	free(bgra);
	platform_log("h3 font: our own (Cyborg Interface Gothic) at %.1f pixels: ascend %d descend %d, %ld characters, atlas %ldx%ld%s", pixels,
		(int)font->ascend, (int)font->descend, font->glyph_count, font->atlas_width, font->atlas_height, font->atlas ? "" : " (not made)");
#else
	h3f.ours_tried = TRUE;
#endif
}

static struct h3f_font const *font_of(short font_id)
{
	long index;

	if (font_id == H3_FONT_OURS)
	{
		if (!h3f.ours_tried)
			ours_make();
		return h3f.ours.atlas ? &h3f.ours : NULL;
	}
	if (font_id == H3_FONT_ICONS)
	{
		if (!h3f.icons_tried)
			icons_load();
		return h3f.icons.atlas ? &h3f.icons : NULL;
	}
	if (!h3f.tried)
		h3f_load();
	if (!h3f.ready || font_id < 0 || font_id >= H3F_MAXIMUM_FONTS)
		return NULL;
	index = h3f.map[font_id];
	if (index < 0 || index >= h3f.font_count || !h3f.fonts[index].atlas)
		return NULL;
	return &h3f.fonts[index];
}

/* the kerning between two characters (Latin-1 firsts only, as stored) */
static short kerning(struct h3f_font const *font, wchar_t first, wchar_t second)
{
	long k, end;

	if (!font->kerning_count || first < 0 || first > 255 || second > 255)
		return 0;
	end = font->kerning_count;
	for (k = first + 1; k < 256; k++)
	{
		if (font->kerning_first[k] > font->kerning_first[first])
		{
			end = font->kerning_first[k];
			break;
		}
	}
	for (k = font->kerning_first[first]; k < end && k < font->kerning_count; k++)
	{
		if (font->kerning[k][0] == (unsigned char)second)
			return (short)(signed char)font->kerning[k][1];
	}
	return 0;
}

/* ---------- public code */

boolean h3_font_ready(void)
{
	if (!h3f.tried)
		h3f_load();
	return h3f.ready;
}

boolean h3_font_has(short font_id, wchar_t character)
{
	struct h3f_font const *font = font_of(font_id);
	struct h3f_glyph const *g = NULL;
	float unit;

	if (font)
		glyph_find(font, character, &g, &unit);
	return g != NULL;
}

short h3_font_ascent(short font_id)
{
	struct h3f_font const *font = font_of(font_id);

	return font ? font->ascend : 0;
}

short h3_font_descent(short font_id)
{
	struct h3f_font const *font = font_of(font_id);

	return font ? font->descend : 0;
}

float h3_font_measure(short font_id, wchar_t const *text, long count)
{
	struct h3f_font const *font = font_of(font_id);
	float width = 0.0f;
	long k;

	if (!font)
		return 0.0f;
	for (k = 0; k < count && text[k]; k++)
	{
		struct h3f_glyph const *g;
		float unit;

		glyph_find(font, text[k], &g, &unit);
		width += g ? (float)g->advance * unit : (float)(font->ascend / 3);
		if (k + 1 < count && text[k + 1])
			width += (float)kerning(font, text[k], text[k + 1]);
	}
	return width * (font == &h3f.ours ? 1.0f : font_wide());
}

/* (the 360's text is wider than this build's by about 7% at the same height - Xenia's main menu rows
against ours at the same camera, fitted per row by correlating their column profiles: START SOLO GAME 1.072,
CAMPAIGN 1.075, MATCHMAKING 1.062, CUSTOM GAMES 1.075, THEATER 1.050, Settings 1.092; FORGE 1.135 left out).
Its cause - a scale in the font package or the text widgets - is not found: a STAND-IN, the glyphs and their
advances drawn and measured that much wider (so lines wrap as the 360's). HALO_H3_FONT_WIDE, 1 as before) */
static float font_wide(void)
{
	static float wide = -1.0f;

	if (wide < 0.0f)
	{
		char const *v = getenv("HALO_H3_FONT_WIDE");

		wide = v ? (float)atof(v) : 1.07f;
		if (!(wide > 0.5f && wide < 2.0f))
			wide = 1.0f;
	}
	return wide;
}

/* (a transform of the view's pixels for the texts drawn next - x' = m0 x + m1 y + m2, y' = m3 x +
m4 y + m5 -, NULL none: a text widget's scale and rotation animations) */
static boolean h3f_transformed;
static float h3f_matrix[6];

void h3_font_transform(float const *matrix)
{
	h3f_transformed = matrix != NULL;
	if (matrix)
		memcpy(h3f_matrix, matrix, sizeof(h3f_matrix));
}

/* count characters of text from the pen (x, baseline), in pixels of the view, scale
pixels a font pixel; FALSE without the font */
boolean h3_font_draw(short font_id, wchar_t const *text, long count, float x, float baseline, float scale, pixel32 color, short blend)
{
	struct h3f_font const *font = font_of(font_id);
	float across, unit;
	long k;

	if (!font)
		return FALSE;
	/* (our own font is not the 360's: drawn as wide as it is) */
	across = scale * (font == &h3f.ours ? 1.0f : font_wide());
	for (k = 0; k < count && text[k]; k++)
	{
		struct h3f_glyph const *g;
		struct h3f_font const *in = glyph_find(font, text[k], &g, &unit);

		if (g && g->width && g->height)
		{
			struct dynamic_screen_vertex vertices[4];
			struct rasterizer_dynamic_screen_geometry_parameters parameters;
			/* (origin x: the left bearing - the pen plus it; origin y: the baseline down from the top) */
			float x0 = x + across * unit * (float)g->origin_x, y0 = baseline - scale * unit * (float)g->origin_y;
			float x1 = x0 + across * unit * (float)g->width, y1 = y0 + scale * unit * (float)g->height;
			float u0 = (float)g->x / (float)in->atlas_width, v0 = (float)g->y / (float)in->atlas_height;
			float u1 = (float)(g->x + g->width) / (float)in->atlas_width, v1 = (float)(g->y + g->height) / (float)in->atlas_height;
			float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
			short v;

			for (v = 0; v < 4; v++)
			{
				/* (a button's picture in its own colours: only the text's alpha) */
				vertices[v].color = text[k] >= 0xE000 ? (color | 0x00FFFFFFUL) : color;
				vertices[v].position.x = h3f_transformed ? h3f_matrix[0] * xs[v] + h3f_matrix[1] * ys[v] + h3f_matrix[2] : xs[v];
				vertices[v].position.y = h3f_transformed ? h3f_matrix[3] * xs[v] + h3f_matrix[4] * ys[v] + h3f_matrix[5] : ys[v];
				vertices[v].texture_coordinates.x = v == 1 || v == 2 ? u1 : u0;
				vertices[v].texture_coordinates.y = v >= 2 ? v1 : v0;
			}
			csmemset(&parameters, 0, sizeof(parameters));
			parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
			parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
			parameters.framebuffer_blend_function = blend;
			parameters.map[0] = in->atlas;
			rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
		}
		x += across * (g ? unit * (float)g->advance : (float)(font->ascend / 3));
		if (k + 1 < count && text[k + 1])
			x += across * (float)kerning(font, text[k], text[k + 1]);
	}
	return TRUE;
}

boolean h3_font_glyph(short font_id, wchar_t character, struct h3_font_glyph *glyph)
{
	struct h3f_font const *font = font_of(font_id);
	struct h3f_glyph const *g = font ? glyph_of(font, (unsigned short)character) : NULL;

	/* (its sizes in font pixels: not our own font's, finer) */
	if (!g || font->unit != 1.0f)
		return FALSE;
	glyph->advance = g->advance;
	glyph->width = g->width;
	glyph->height = g->height;
	glyph->origin_x = g->origin_x;
	glyph->origin_y = g->origin_y;
	glyph->u0 = (float)g->x / (float)font->atlas_width;
	glyph->v0 = (float)g->y / (float)font->atlas_height;
	glyph->u1 = (float)(g->x + g->width) / (float)font->atlas_width;
	glyph->v1 = (float)(g->y + g->height) / (float)font->atlas_height;
	glyph->texture = font->atlas;
	return TRUE;
}

void h3_font_discard(void)
{
	long k;

	for (k = 0; k < h3f.font_count; k++)
	{
		struct h3f_font *font = &h3f.fonts[k];

		if (font->atlas)
		{
			if (font->atlas->hardware_format)
				rasterizer_bitmap_delete(font->atlas);
			free(font->atlas);
		}
		free(font->glyphs);
		free(font->kerning);
	}
	if (h3f.ours.atlas)
	{
		if (h3f.ours.atlas->hardware_format)
			rasterizer_bitmap_delete(h3f.ours.atlas);
		free(h3f.ours.atlas);
	}
	free(h3f.ours.glyphs);
	if (h3f.icons.atlas)
	{
		if (h3f.icons.atlas->hardware_format)
			rasterizer_bitmap_delete(h3f.icons.atlas);
		free(h3f.icons.atlas);
	}
	free(h3f.icons.glyphs);
	memset(&h3f, 0, sizeof(h3f));
}

#endif
