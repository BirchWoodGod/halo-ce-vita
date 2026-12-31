/* Provenance: see h2_menu_make.c (the glyph code,
re-cited to the retail font files). */

/*
H2_FONT.C

The text of a Halo 2 level in Halo 2's own font (h2_font.h).

Every line of in-game text goes through two of the level's font tags: the
HUD's (hud_get_font_index: the pickup and checkpoint messages, kill lines,
the scripts' text, subtitles, the HUD's labels) and the terminal's (the
game engine's lines). Their characters come from the Custom Edition kit the
level is made on. Once a Halo 2 level is loaded, each is remade here from the
player's own h2_fonts file (conduit-13, as the Halo 2 HUD's text is): its
glyphs 32..126 and 160..255 rasterised at the screen's size, in the tag's own
format (a table of 256 character indices, the characters, one byte of alpha a
pixel), pointed to from the font tag, so the engine's text layout, colours,
shadows and justification all go on as they were, with Halo 2's letters. The
memory is let go when the level is.

Layout from Halo 2's HUD in MCC (1080p footage, mcc-h2-campaign-20261025.mkv):
"Checkpoint... done" 272 pixels wide at 1080 high, light blue, 56 pixels from
the left and its middle 190 down.
*/

#include "cseries.h"
#include "h2_map_source.h"
#include "h2_font.h"
#include "h2_level.h"
#include "text/font_group.h"
#include "tag_files/tag_groups.h"
#include "render/render.h"
#include "interface/interface.h"
#include "cseries_windows.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "bitmaps/bitmap_group.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef HALO_LINUX
#include "render_epoch.h" /* HALO_ENV_ONCE */
#endif

#undef malloc
#undef free
#undef calloc
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

#pragma push_macro("fopen")
#undef fopen
#if defined(__linux__) || defined(__APPLE__)
char *realpath(char const *path, char *resolved);
#endif
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
void platform_log(const char *format, ...);
long hud_get_font_index(void);
long interface_get_tag_index(short interface_tag_index);

#ifndef H2F_SCALE_AT_1080
#define H2F_SCALE_AT_1080 1.27f
#endif

enum
{
	H2F_FIRST_GLYPH = 32,
	H2F_FONT_HEADER = 0x200,
	H2F_FONT_INDEX = 0x400,
	H2F_FONT_GLYPHS = 0x40400,
	H2F_CHARACTER_SIZE = 0x14,
	H2F_MAXIMUM_GLYPHS = 224,
	/* (Halo 2's weapon and item pictures: the font file's characters
	U+E110..U+E12F, which the prompts' texts name - "Hold X to pick up" and
	the picture. The tag's table here is the first 256 characters' only, so
	they sit in its unused 0x80..0x9F) */
	H2F_PICTURE_FIRST = 0xE110,
	H2F_PICTURES = 32,
	H2F_PICTURE_SLOT = 0x80,
	H2F_GLYPHS = 95 + 96 + H2F_PICTURES,
	/* the table of the font file the HUD's text is in (font_table.txt: conduit-13) */
	H2F_HUD_FONT = 4,
	H2F_FONTS = 2,
};

struct h2f_character
{
	word character;
	short character_width, bitmap_width, bitmap_height, bitmap_origin_x, bitmap_origin_y, hardware_character_index;
	word pad;
	long pixels_offset;
};

struct h2f_made
{
	struct font_header *font;
	short *table;
	struct h2f_character *characters;
	unsigned char *pixels;
	real scale;
	void *characters_address;
	long pixels_size;
	short ascent, descent, leading;
	/* (the tag and size a making found no font file for) */
	struct font_header *missing_font;
	real missing_scale;
};

static struct h2f_made h2f_made[H2F_FONTS];
/* (HALO_GPU_STATS on the Vita tier: how many times a font was made, d3d8_gxm.c) */
unsigned long h2_font_remakes, h2_font_repoints, h2_font_missing;

static unsigned long h2f_read32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static unsigned long h2f_read16(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8);
}

static unsigned short h2f_font_pixel(long alpha, long color)
{
	return (unsigned short)((((alpha << 1) | (alpha & 1)) << 12) | color);
}

/* a glyph's run-length coded pixels to A4R4G4B4 (as h2m_font_decode,
h2_menu_make.c) */
static long h2f_font_decode(unsigned char const *source, long size, unsigned short *out, long out_count)
{
	long count = 0, color = 0xFFF;

#define H2F_PUT(v) do { if (count < out_count) out[count] = (unsigned short)(v); count++; } while (0)
	while (size > 0)
	{
		unsigned long code = source[0], type = code >> 6;
		long length = 1, i;

		if (type > 1)
		{
			if (type != 2)
			{
				H2F_PUT(h2f_font_pixel((code >> 3) & 7, color));
				H2F_PUT(h2f_font_pixel(code & 7, color));
			}
			else
			{
				static signed char const runs[8] = { 0, 4, 3, 2, 5, 4, 3, 2 };
				static unsigned char const opaque[8] = { 0, 1, 1, 1, 0, 0, 0, 0 };
				long run = runs[code & 7], pixel = opaque[code & 7] ? (color | 0xF000) : color;

				H2F_PUT(h2f_font_pixel((code >> 3) & 7, color));
				for (i = 0; i < run; i++)
					H2F_PUT(pixel);
			}
		}
		else
		{
			long run = (long)(code & 0x3F);

			if (run == 0 && type == 0)
			{
				unsigned short value;

				if (size < 3)
					break;
				value = (unsigned short)((source[1] << 8) | source[2]);
				color = value & 0xFFF;
				H2F_PUT(value);
				length = 3;
			}
			else
			{
				long pixel = h2f_font_pixel(type == 0 ? 0 : 7, color);

				for (i = 0; i < run; i++)
					H2F_PUT(pixel);
			}
		}
		size -= length;
		source += length;
	}
#undef H2F_PUT
	return count;
}

/* the player's h2_fonts folder: HALO_H2_FONTS; the Xbox disc's fonts folder
in the maps folder, as retail reads it (Kirk's Halo 2 decompilation,
font_loading.cpp: fonts_get_source_directory, d:\\maps\\fonts\\); Halo 2's own
folder's (d:\\halo2\\h2_fonts); else beside the folder of the maps (as
h2_menu_make.c finds it): FALSE if not there */
/* (the font files' units, h2f_fonts_directory: the Xbox disc's fonts are
made for its 640x480 screens - conduit-13's ascent 16 to MCC's h2_fonts' 32,
the menus' menu_units, h2_map_source.h -, so drawn at twice their size) */
static short h2f_fonts_units = 1;

/* Halo 2's own folder's fonts, where Setup sends MCC's: d:\\halo2\\h2_fonts
(FALSE: none there) */
static boolean h2f_own_fonts_directory(char *out, long out_size)
{
	char host[1024], resolved[1024];
	FILE *file;

	host[0] = 0;
	platform_translate_path("d:\\halo2\\h2_fonts", host, sizeof(host));
	if (!host[0])
		return FALSE;
	snprintf(resolved, sizeof(resolved), "%s/font_table.txt", host);
	if ((file = fopen(resolved, "rb")) != NULL)
	{
		fclose(file);
		snprintf(out, (size_t)out_size, "%s", host);
		return TRUE;
	}
	/* (the Vita's insider app: its own folder has no font, the stable app's - where
	Setup sends it - is only read, HALO_READ_FALLBACK) */
	{
		extern int xbox_files_read_fallback_directory(const char *host_directory, char *out, unsigned long out_size);
		char other[1024];

		if (xbox_files_read_fallback_directory(host, other, sizeof(other)))
		{
			snprintf(resolved, sizeof(resolved), "%s/font_table.txt", other);
			if ((file = fopen(resolved, "rb")) != NULL)
			{
				fclose(file);
				snprintf(out, (size_t)out_size, "%s", other);
				return TRUE;
			}
		}
	}
	return FALSE;
}

static boolean h2f_fonts_directory(char *out, long out_size)
{
	char const *override = getenv("HALO_H2_FONTS");
	char guest[600], host[1024], resolved[1024];
	char *slash;
	boolean maps_folder = FALSE;
	FILE *file;

	h2f_fonts_units = 1;
	if (override && *override)
	{
		snprintf(out, (size_t)out_size, "%s", override);
		return TRUE;
	}
	/* (the folder that holds Halo 2's maps) */
	snprintf(guest, sizeof(guest), "%smainmenu.map", h2_level_maps_directory());
	host[0] = 0;
	platform_translate_path(guest, host, sizeof(host));
	if (host[0])
	{
		snprintf(resolved, sizeof(resolved), "%s", host);
#if defined(__linux__) || defined(__APPLE__)
		{
			char real[1024];

			if (realpath(host, real))
				snprintf(resolved, sizeof(resolved), "%s", real);
		}
#endif
		if ((slash = strrchr(resolved, '/')) != NULL || (slash = strrchr(resolved, '\\')) != NULL)
		{
			*slash = 0;
			maps_folder = TRUE;
		}
	}
	/* (the Xbox's maps: their disc's own fonts first, h2_map_source.h. MCC's
	h2_fonts in Halo 2's folder are another size, so the Xbox's menus drawn
	with them lost words that no longer fit their boxes: AVAILABLE GAMES'
	game names) */
	if (maps_folder && h2_map_source_fonts_folder(resolved, out, out_size))
	{
		h2f_fonts_units = 2;
		return TRUE;
	}
	/* (then Halo 2's own folder, where Setup sends the font; then beside the
	maps folder that holds Halo 2's maps - a card set up before, its maps in
	maps\, has it beside that if anywhere) */
	if (h2f_own_fonts_directory(out, out_size))
		return TRUE;
	if (!maps_folder || (!(slash = strrchr(resolved, '/')) && !(slash = strrchr(resolved, '\\'))))
		return FALSE;
	*slash = 0;
	snprintf(out, (size_t)out_size, "%s/h2_fonts", resolved);
	snprintf(host, sizeof(host), "%s/font_table.txt", out);
	file = fopen(host, "rb");
	if (!file)
		return FALSE;
	fclose(file);
	return TRUE;
}

/* the font file the table names for a font index */
static boolean h2f_font_file(char const *directory, long custom_font, char *name, long name_size)
{
	/* (either map source's folder: h2_map_source.h) */
	return h2_map_source_font_file(directory, (long)custom_font, name, name_size);
}


/* (the pixels of an earlier making let go; the characters and the table are kept, one for good
for each font: the text cache points to its characters until it is flushed, and a pointer to
let-go memory would be written) */
static void h2f_let_go(struct h2f_made *made)
{
	free(made->pixels);
	made->pixels = NULL;
	made->font = NULL;
	made->characters_address = NULL;
}

/* the glyph of a character: its index in the font file (0xFFFF: none) */
static long h2f_glyph_char(long k)
{
	return k < 95 ? H2F_FIRST_GLYPH + k : k < 95 + 96 ? 160 + (k - 95) : H2F_PICTURE_FIRST + (k - 95 - 96);
}

/* the table's entry of a character of the font file */
static long h2f_table_slot(long c)
{
	return c >= H2F_PICTURE_FIRST ? H2F_PICTURE_SLOT + (c - H2F_PICTURE_FIRST) : c;
}

static boolean h2f_point(struct h2f_made *made, struct font_header *font);

/* font `font` remade from Halo 2's font file at `scale` times its size */
static boolean h2f_make(struct h2f_made *made, struct font_header *font, real requested)
{
	real scale = requested;
	char directory[1024], name[64], path[1200];
	FILE *file;
	unsigned char head[12], record[16];
	unsigned long file_size;
	long k, total = 0, glyphs = H2F_GLYPHS;
	struct h2f_character *characters;
	short *table;
	unsigned char *pixels = NULL;
	long capacity = 0;
	short ascent, descent, leading;

	if (!h2f_fonts_directory(directory, sizeof(directory)) || !h2f_font_file(directory, H2F_HUD_FONT, name, sizeof(name)))
		return FALSE;
	snprintf(path, sizeof(path), "%s/%s", directory, name);
	if (!(file = fopen(path, "rb")))
		return FALSE;
	/* (the file's own units: h2f_fonts_units) */
	scale = requested * (real)h2f_fonts_units;
	platform_log("h2 font: Halo 2's font file %s (units %d)", path, (int)h2f_fonts_units);
	fseek(file, 0, SEEK_END);
	file_size = (unsigned long)ftell(file);
	if (file_size <= H2F_FONT_GLYPHS || fseek(file, H2F_FONT_HEADER, SEEK_SET) != 0 || fread(head, 1, sizeof(head), file) != sizeof(head))
	{
		fclose(file);
		return FALSE;
	}
	ascent = (short)h2f_read16(head + 4);
	descent = (short)h2f_read16(head + 6);
	leading = (short)h2f_read16(head + 8);
	if (!made->characters)
		made->characters = calloc((size_t)glyphs, sizeof(*characters));
	if (!made->table)
		made->table = calloc(256, sizeof(*table));
	characters = made->characters;
	table = made->table;
	if (!characters || !table)
	{
		fclose(file);
		return FALSE;
	}
	memset(characters, 0, (size_t)glyphs * sizeof(*characters));
	for (k = 0; k < 256; k++)
		table[k] = -1;
	for (k = 0; k < glyphs; k++)
	{
		long c = h2f_glyph_char(k), w, h;
		unsigned char raw[4];
		unsigned long index, offset, size;
		unsigned short *texels;
		unsigned char *source, *alpha, *out;
		long sw, sh, x, y;
		struct h2f_character *ch = &characters[k];

		if (fseek(file, (long)(H2F_FONT_INDEX + 4 * c), SEEK_SET) != 0 || fread(raw, 1, 4, file) != 4)
			continue;
		index = h2f_read32(raw);
		if (H2F_FONT_GLYPHS + 16UL * index + 16 > file_size || fseek(file, (long)(H2F_FONT_GLYPHS + 16UL * index), SEEK_SET) != 0 ||
			fread(record, 1, 16, file) != 16)
		{
			continue;
		}
		w = (long)h2f_read16(record + 4);
		h = (long)h2f_read16(record + 6);
		size = h2f_read16(record + 2);
		offset = h2f_read32(record + 12);
		if (w > 128 || h > 128 || offset + size > file_size)
			continue;
		ch->character = (word)c;
		ch->hardware_character_index = NONE;
		/* (the Xbox disc's Conduit: the game's layout steps on by the glyph's
		origin too where that is to the right, as h2f_text_run draws it) */
		ch->character_width = (short)floor(scale * (real)((short)h2f_read16(record) +
			(h2_font_files_xbox() && !strncmp(name, "conduit", 7) && (short)h2f_read16(record + 8) > 0 ? (short)h2f_read16(record + 8) : 0)) + 0.5f);
		table[h2f_table_slot(c)] = (short)k;
		if (!w || !h || !size)
			continue;
		texels = calloc((size_t)(w * h), 2);
		source = malloc(size);
		if (!texels || !source || fseek(file, (long)offset, SEEK_SET) != 0 || fread(source, 1, size, file) != size)
		{
			free(texels);
			free(source);
			continue;
		}
		h2f_font_decode(source, (long)size, texels, w * h);
		free(source);
		sw = (long)floor(scale * (real)w + 0.5f);
		sh = (long)floor(scale * (real)h + 0.5f);
		sw = sw < 1 ? 1 : sw;
		sh = sh < 1 ? 1 : sh;
		alpha = malloc((size_t)(w * h));
		out = malloc((size_t)(sw * sh));
		if (!alpha || !out)
		{
			free(texels);
			free(alpha);
			free(out);
			continue;
		}
		for (x = 0; x < w * h; x++)
			alpha[x] = (unsigned char)(((texels[x] >> 12) & 0xF) * 17);
		free(texels);
		/* (bilinear, to the glyph's size at this screen's) */
		for (y = 0; y < sh; y++)
		{
			real fy = ((real)y + 0.5f) / scale - 0.5f;
			long y0 = fy < 0 ? 0 : (long)fy, y1 = y0 + 1 < h ? y0 + 1 : y0;
			real ty = fy < 0 ? 0 : fy - (real)y0;

			if (y0 >= h)
				y0 = y1 = h - 1;
			for (x = 0; x < sw; x++)
			{
				real fx = ((real)x + 0.5f) / scale - 0.5f;
				long x0 = fx < 0 ? 0 : (long)fx, x1 = x0 + 1 < w ? x0 + 1 : x0;
				real tx = fx < 0 ? 0 : fx - (real)x0, v;

				if (x0 >= w)
					x0 = x1 = w - 1;
				v = ((real)alpha[y0 * w + x0] * (1 - tx) + (real)alpha[y0 * w + x1] * tx) * (1 - ty) +
					((real)alpha[y1 * w + x0] * (1 - tx) + (real)alpha[y1 * w + x1] * tx) * ty;
				out[y * sw + x] = (unsigned char)(v + 0.5f);
			}
		}
		free(alpha);
		if (total + sw * sh > capacity)
		{
			unsigned char *grown;

			capacity = (total + sw * sh) * 2 + 4096;
			grown = realloc(pixels, (size_t)capacity);
			if (!grown)
			{
				free(out);
				continue;
			}
			pixels = grown;
		}
		memcpy(pixels + total, out, (size_t)(sw * sh));
		free(out);
		ch->bitmap_width = (short)sw;
		ch->bitmap_height = (short)sh;
		ch->bitmap_origin_x = (short)floor(-scale * (real)(short)h2f_read16(record + 8) - 0.5f + 0.5f);
		ch->bitmap_origin_y = (short)floor(scale * (real)(short)h2f_read16(record + 10) + 0.5f);
		ch->pixels_offset = total;
		total += sw * sh;
	}
	fclose(file);
	made->pixels = pixels;
	made->pixels_size = total;
	made->scale = requested;
	made->ascent = (short)floor(scale * (real)ascent + 0.5f);
	made->descent = (short)floor(scale * (real)descent + 0.5f);
	made->leading = (short)floor(scale * (real)leading + 0.5f);
	return h2f_point(made, font);
}

/* font tag `font` pointed at what `made` holds (its characters, table and
pixels, made once): cheap, no file read */
static boolean h2f_point(struct h2f_made *made, struct font_header *font)
{
	long glyphs = H2F_GLYPHS;

	made->font = font;
	font->ascending_height = made->ascent;
	font->descending_height = made->descent;
	font->leading_height = made->leading;
	font->leading_width = 0;
	{
		struct font_character_table *tables = (struct font_character_table *)tag_block_get_element_with_size(&font->character_tables, 0, sizeof(struct font_character_table));

		if (font->character_tables.count < 1 || !tables)
			return FALSE;
		tables->character_indices.count = 256;
		tables->character_indices.address = XBOX_ADDRESS(made->table);
	}
	/* (the characters keep this alone: tables 1.. point to none, past 255) */
	{
		long t;

		for (t = 1; t < font->character_tables.count; t++)
		{
			struct font_character_table *extra = (struct font_character_table *)tag_block_get_element_with_size(&font->character_tables, t, sizeof(struct font_character_table));

			extra->character_indices.count = 0;
		}
	}
	made->characters_address = made->characters;
	font->characters.count = glyphs;
	font->characters.address = XBOX_ADDRESS(made->characters);
	font->pixels.size = made->pixels_size;
	font->pixels.address = XBOX_ADDRESS(made->pixels ? made->pixels : (void *)made->characters);
	return TRUE;
}

static real h2f_scale(void)
{
	/* Halo 2's text at the screen's size: its pixels at 1080 high, each a pixel of this screen's 1080 */
	real height = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	real scale = height / 1080.0f * H2F_SCALE_AT_1080;

	/* (in 32nds: a viewport a few pixels taller or shorter is the same
	font, which is made again only when its step changes) */
	return (real)floor(scale * 32.0f + 0.5f) / 32.0f;
}

/* (tests: HALO_H2_FONT_TEST="text" prints that line on the HUD every 3 seconds) */
void hud_print_message(short local_player_index, wchar_t const *message);
static void h2f_test_message(void)
{
	static unsigned long last;
	char const *text = HALO_ENV_ONCE("HALO_H2_FONT_TEST");
	unsigned long now = system_milliseconds();
	wchar_t wide[128];
	long k;

	if (!text || !text[0] || now - last < 3000)
		return;
	last = now;
	for (k = 0; text[k] && k < 127; k++)
		wide[k] = text[k] == '_' ? L' ' : (wchar_t)(unsigned char)text[k];
	wide[k] = 0;
	hud_print_message(0, wide);
}

boolean h2_font_is_halo2(long font_index)
{
	struct font_header *font;
	long k;

	if (font_index == NONE)
		return FALSE;
	font = font_definition_get(font_index);
	for (k = 0; k < H2F_FONTS; k++)
	{
		if (h2f_made[k].characters && h2f_made[k].font == font && font->characters.address == H2_XA(h2f_made[k].characters_address))
			return TRUE;
	}
	return FALSE;
}

/* (ui_widget.c) where a prompt's button's middle goes on a text line in
font `font_index`, made from Halo 2's font file, from the line's cursor
(draw_unicode_string_compute_bounds: its top the ascent above the
baseline): Halo 2's button glyph's (conduit-13's U+E45A, 34x34, its origin
the ascent) top is the line's ascent, its foot a sixteenth of the ascent
below the baseline, so its middle 17/32 of the ascent down from the
ascent's line. FALSE in another font */
boolean h2_font_button_middle(long font_index, rectangle2d const *cursor, real *middle)
{
	struct font_header *font;

	if (!h2_font_is_halo2(font_index) || !cursor || !middle)
		return FALSE;
	font = font_definition_get(font_index);
	if (font->ascending_height <= 0)
		return FALSE;
	*middle = (real)cursor->y0 + (real)font->ascending_height * 17.0f / 32.0f;
	return TRUE;
}

boolean h2_font_files_xbox(void)
{
	return h2f_fonts_units >= 2;
}

/* (h2_hud.c) the screen's pixels a pixel of Halo 2's font file is drawn
at in font `font_index` (made from the file here); 0 where it is not */
real h2_font_file_scale(long font_index)
{
	struct font_header *font;
	long k;

	if (!h2_font_is_halo2(font_index))
		return 0.0f;
	font = font_definition_get(font_index);
	for (k = 0; k < H2F_FONTS; k++)
	{
		if (h2f_made[k].font == font)
			return h2f_made[k].scale * (real)h2f_fonts_units;
	}
	return 0.0f;
}

/* the character a Halo 2 text's picture (U+E110..U+E12F: a weapon's,
a flag's, a skull's) is drawn by in font `font_index`, made from Halo 2's
font file; 0 where it has none */
wchar_t h2_font_picture_character(long font_index, wchar_t c)
{
	struct font_header *font;
	long k;

	if (c < H2F_PICTURE_FIRST || c >= H2F_PICTURE_FIRST + H2F_PICTURES || !h2_font_is_halo2(font_index))
		return 0;
	font = font_definition_get(font_index);
	for (k = 0; k < H2F_FONTS; k++)
	{
		if (h2f_made[k].font == font && h2f_made[k].table && h2f_made[k].table[h2f_table_slot(c)] >= 0)
			return (wchar_t)h2f_table_slot(c);
	}
	return 0;
}

void h2_font_ensure(void)
{
	long fonts[H2F_FONTS], k;
	real scale = h2f_scale();

	fonts[0] = hud_get_font_index();
	fonts[1] = interface_get_tag_index(_interface_font_terminal);
	if (HALO_ENV_ONCE("HALO_H2_FONT") && !strcmp(HALO_ENV_ONCE("HALO_H2_FONT"), "0"))
		return;
	for (k = 0; k < H2F_FONTS; k++)
	{
		struct font_header *font;
		boolean same_scale;

		if (fonts[k] == NONE || (k && fonts[k] == fonts[0]))
			continue;
		font = font_definition_get(fonts[k]);
		same_scale = h2f_made[k].characters && fabs((double)(h2f_made[k].scale - scale)) < 0.001;
		/* (already ours, at this size) */
		if (same_scale && h2f_made[k].font == font && font->characters.address == H2_XA(h2f_made[k].characters_address))
			continue;
		/* (made at this size, the tag another's - a new map's, or put back
		as it was: pointed at what is made again, no file read) */
		if (same_scale && h2f_made[k].pixels)
		{
			if (h2f_point(&h2f_made[k], font))
			{
				h2_font_repoints++;
				if (h2_font_repoints <= 4 || !(h2_font_repoints % 1000))
					platform_log("h2 font: tag %ld (%s) pointed at its font again (%s; %lu times)", fonts[k], k ? "terminal" : "HUD",
						h2f_made[k].font != font ? "another tag" : "its characters another's", h2_font_repoints);
				continue;
			}
		}
		/* (tried already for this tag at this size, and Halo 2's font file
		was not there: not tried again until the tag or the size changes -
		the Vita, whose Setup sent no h2_fonts, looked for it every frame,
		20-30 ms of each, Nov 2026) */
		if (h2f_made[k].missing_font == font && fabs((double)(h2f_made[k].missing_scale - scale)) < 0.001)
			continue;
		/* (a new size, or none made yet: made from the font file) */
		if (h2f_made[k].characters)
			platform_log("h2 font: tag %ld (%s) made again: scale %.3f to %.3f", fonts[k], k ? "terminal" : "HUD", h2f_made[k].scale, scale);
		h2f_let_go(&h2f_made[k]);
		if (h2f_make(&h2f_made[k], font, scale))
		{
			h2_font_remakes++;
			platform_log("h2 font: tag %ld (%s) in Halo 2's font at %.2f: ascent %d descent %d", fonts[k], k ? "terminal" : "HUD", scale,
				font->ascending_height, font->descending_height);
		}
		else
		{
			h2f_made[k].missing_font = font;
			h2f_made[k].missing_scale = scale;
			h2_font_missing++;
			platform_log("h2 font: tag %ld not remade (no Halo 2 font file: d:\\halo2\\h2_fonts or h2_fonts beside "
				"the maps folder, font_table.txt and its fonts); not tried again for this map", fonts[k]);
		}
	}
	h2f_test_message();
}


/* (h2_hud.c's line pictures) a character of Halo 2's HUD font file (conduit-13)
as B G R A bytes, width x height of them, its colours its own (the medals'
pictures, U+E030 on, are drawn in colour); NULL none. The caller frees it. */
unsigned char *h2_font_glyph_bgra(long character, short *width, short *height, short *units)
{
	char directory[1024], name[64], path[1200];
	FILE *file;
	unsigned char raw[4], record[16], *source = NULL, *bgra = NULL;
	unsigned short *texels = NULL;
	unsigned long file_size, index, offset, size;
	long w, h, k;

	*width = *height = 0;
	*units = 1;
	if (character < 0 || character > 0xFFFF || !h2f_fonts_directory(directory, sizeof(directory)) ||
		!h2f_font_file(directory, H2F_HUD_FONT, name, sizeof(name)))
	{
		return NULL;
	}
	*units = h2f_fonts_units;
	snprintf(path, sizeof(path), "%s/%s", directory, name);
	if (!(file = fopen(path, "rb")))
		return NULL;
	fseek(file, 0, SEEK_END);
	file_size = (unsigned long)ftell(file);
	if (file_size <= H2F_FONT_GLYPHS || fseek(file, (long)(H2F_FONT_INDEX + 4 * character), SEEK_SET) != 0 || fread(raw, 1, 4, file) != 4)
	{
		fclose(file);
		return NULL;
	}
	index = h2f_read32(raw);
	if (H2F_FONT_GLYPHS + 16UL * index + 16 > file_size || fseek(file, (long)(H2F_FONT_GLYPHS + 16UL * index), SEEK_SET) != 0 ||
		fread(record, 1, 16, file) != 16)
	{
		fclose(file);
		return NULL;
	}
	w = (long)h2f_read16(record + 4);
	h = (long)h2f_read16(record + 6);
	size = h2f_read16(record + 2);
	offset = h2f_read32(record + 12);
	if (!w || !h || !size || w > 256 || h > 256 || offset + size > file_size || !(texels = calloc((size_t)(w * h), 2)) ||
		!(source = malloc(size)) || !(bgra = malloc((size_t)(w * h * 4))) || fseek(file, (long)offset, SEEK_SET) != 0 ||
		fread(source, 1, size, file) != size)
	{
		fclose(file);
		free(texels);
		free(source);
		free(bgra);
		return NULL;
	}
	fclose(file);
	h2f_font_decode(source, (long)size, texels, w * h);
	for (k = 0; k < w * h; k++)
	{
		unsigned short v = texels[k];

		bgra[4 * k + 0] = (unsigned char)((v & 0xF) * 17);
		bgra[4 * k + 1] = (unsigned char)(((v >> 4) & 0xF) * 17);
		bgra[4 * k + 2] = (unsigned char)(((v >> 8) & 0xF) * 17);
		bgra[4 * k + 3] = (unsigned char)(((v >> 12) & 0xF) * 17);
	}
	free(texels);
	free(source);
	*width = (short)w;
	*height = (short)h;
	return bgra;
}

/* ---------- a font of the table at a screen's size (h2_font.h's atlas)

Halo 2's fonts come in sizes, each drawn for its own (conduit-9, 12 and 13,
handel_gothic-11, 13 and 24...; the Xbox's at half MCC's pixels). A text is
made here from the size of the font's family nearest above what the screen
wants (or the largest there is), its glyphs resampled once by their areas to
the screen's pixels, so drawn a texel a pixel at whole pixels: a size made
smaller stays sharp, and one made a little bigger is not smeared. */

/* a font file's ascent (0: no such file) */
static short h2f_file_ascent(char const *directory, char const *name)
{
	char path[1200];
	unsigned char head[12];
	FILE *file;
	short ascent = 0;

	snprintf(path, sizeof(path), "%s/%s", directory, name);
	if (!(file = fopen(path, "rb")))
		return 0;
	if (fseek(file, H2F_FONT_HEADER, SEEK_SET) == 0 && fread(head, 1, sizeof(head), file) == sizeof(head))
		ascent = (short)h2f_read16(head + 4);
	fclose(file);
	return ascent;
}

/* a font file's letters' and figures' advances, added (0: no such file) */
static long h2f_file_letters_advance(char const *directory, char const *name)
{
	char path[1200];
	unsigned char raw[4], record[2];
	FILE *file;
	long c, sum = 0;

	snprintf(path, sizeof(path), "%s/%s", directory, name);
	if (!(file = fopen(path, "rb")))
		return 0;
	for (c = '0'; c <= 'z'; c++)
	{
		if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')))
			continue;
		if (fseek(file, (long)(H2F_FONT_INDEX + 4 * c), SEEK_SET) != 0 || fread(raw, 1, 4, file) != 4 ||
			fseek(file, (long)(H2F_FONT_GLYPHS + 16UL * h2f_read32(raw)), SEEK_SET) != 0 || fread(record, 1, 2, file) != 2)
		{
			sum = 0;
			break;
		}
		sum += (long)(short)h2f_read16(record);
	}
	fclose(file);
	return sum;
}

/* a font file's advance of each character of an atlas (its glyph k; 0x7FFF
where the file has none): FALSE no such file */
static boolean h2f_file_advances(char const *directory, char const *name, long glyphs, short *advances)
{
	char path[1200];
	unsigned char raw[4], record[2];
	FILE *file;
	long k;

	snprintf(path, sizeof(path), "%s/%s", directory, name);
	if (!(file = fopen(path, "rb")))
		return FALSE;
	for (k = 0; k < glyphs; k++)
	{
		advances[k] = 0x7FFF;
		if (fseek(file, (long)(H2F_FONT_INDEX + 4 * h2f_glyph_char(k)), SEEK_SET) == 0 && fread(raw, 1, 4, file) == 4 &&
			fseek(file, (long)(H2F_FONT_GLYPHS + 16UL * h2f_read32(raw)), SEEK_SET) == 0 && fread(record, 1, 2, file) == 2)
		{
			advances[k] = (short)h2f_read16(record);
		}
	}
	fclose(file);
	return TRUE;
}

/* a glyph's ink's middle across, in its own pixels from its picture's left
(each column weighed by its coverage); below 0 where it has no picture */
static real h2f_glyph_middle(unsigned char const *data, long size, unsigned char const *r)
{
	long w = (long)h2f_read16(r + 4), h = (long)h2f_read16(r + 6), i;
	unsigned long pixels_size = h2f_read16(r + 2), offset = h2f_read32(r + 12);
	unsigned short *texels;
	real sum = 0.0f, weighed = 0.0f;

	if (!w || !h || w > 256 || h > 256 || offset > (unsigned long)size || pixels_size > (unsigned long)size - offset || !(texels = calloc((size_t)(w * h), 2)))
		return -1.0f;
	h2f_font_decode(data + offset, (long)pixels_size, texels, w * h);
	for (i = 0; i < w * h; i++)
	{
		real coverage = (real)((texels[i] >> 12) & 0xF);

		sum += coverage;
		weighed += coverage * ((real)(i % w) + 0.5f);
	}
	free(texels);
	return sum > 0.0f ? weighed / sum : -1.0f;
}

/* a font file, whole (free it): NULL no such file */
static unsigned char *h2f_file_read(char const *directory, char const *name, long *size)
{
	char path[1200];
	unsigned char *data = NULL;
	FILE *file;

	snprintf(path, sizeof(path), "%s/%s", directory, name);
	if (!(file = fopen(path, "rb")))
		return NULL;
	fseek(file, 0, SEEK_END);
	*size = ftell(file);
	fseek(file, 0, SEEK_SET);
	if (*size <= H2F_FONT_GLYPHS || !(data = malloc((size_t)*size)) || fread(data, 1, (size_t)*size, file) != (size_t)*size)
	{
		free(data);
		data = NULL;
	}
	fclose(file);
	return data;
}

/* the family's file for `wanted` screen pixels of ascent: the smallest of
the family's sizes at least that tall (within 3%), else its tallest; FALSE
none */
static boolean h2f_family_file(char const *directory, char const *name, real wanted, char *out, long out_size, short *out_ascent)
{
	char family[64], candidate[80];
	char const *dash = strrchr(name, '-');
	short best_ascent = 0, ascent;
	boolean best_fits = FALSE;
	long size;

	snprintf(out, (size_t)out_size, "%s", name);
	*out_ascent = h2f_file_ascent(directory, name);
	if (!dash || dash == name || (size_t)(dash - name) >= sizeof(family) || HALO_ENV_ONCE("HALO_H2_FONT_ONE_SIZE"))
		return *out_ascent > 0;
	memcpy(family, name, (size_t)(dash - name));
	family[dash - name] = 0;
	for (size = 6; size <= 48; size++)
	{
		boolean fits;

		snprintf(candidate, sizeof(candidate), "%s-%ld", family, size);
		if ((ascent = h2f_file_ascent(directory, candidate)) <= 0)
			continue;
		fits = (real)ascent >= wanted * 0.97f;
		if (!best_ascent || (fits && (!best_fits || ascent < best_ascent)) || (!fits && !best_fits && ascent > best_ascent))
		{
			best_ascent = ascent;
			best_fits = fits;
			snprintf(out, (size_t)out_size, "%s", candidate);
		}
	}
	if (best_ascent)
		*out_ascent = best_ascent;
	return *out_ascent > 0;
}

/* a glyph's coverage (w x h bytes) resampled by area to `scale` times its
size: sw x sh bytes */
static void h2f_area_resample(unsigned char const *source, long w, long h, real scale, unsigned char *out, long sw, long sh)
{
	long x, y, i, j;
	real step = 1.0f / scale;

	for (y = 0; y < sh; y++)
	{
		real y0 = (real)y * step, y1 = y0 + step;
		long j0 = (long)floor(y0), j1 = (long)ceil(y1);

		for (x = 0; x < sw; x++)
		{
			real x0 = (real)x * step, x1 = x0 + step, sum = 0.0f;
			long i0 = (long)floor(x0), i1 = (long)ceil(x1);

			for (j = j0; j < j1 && j < h; j++)
			{
				real cy = (y1 < (real)(j + 1) ? y1 : (real)(j + 1)) - (y0 > (real)j ? y0 : (real)j);

				if (j < 0 || cy <= 0.0f)
					continue;
				for (i = i0; i < i1 && i < w; i++)
				{
					real cx = (x1 < (real)(i + 1) ? x1 : (real)(i + 1)) - (x0 > (real)i ? x0 : (real)i);

					if (i >= 0 && cx > 0.0f)
						sum += cx * cy * (real)source[j * w + i];
				}
			}
			sum *= scale * scale;
			out[y * sw + x] = (unsigned char)(sum > 255.0f ? 255 : sum + 0.5f);
		}
	}
}

/* a plane (w x h bytes) made `scale` times larger, sw x sh bytes: each
texel from the sixteen about its place in the plane, weighed by a
Catmull-Rom curve (nothing beyond the plane's edges) - smooth where the
area's resampling of a plane made much larger shows its texels as blocks,
and less soft than a straight line between them */
static void h2f_cubic_resample(unsigned char const *source, long w, long h, real scale, unsigned char *out, long sw, long sh)
{
	long x, y, i, j;

	for (y = 0; y < sh; y++)
	{
		real fy = ((real)y + 0.5f) / scale - 0.5f;
		long y0 = (long)floor(fy);
		real ty = fy - (real)y0, wy[4];

		wy[0] = ((-0.5f * ty + 1.0f) * ty - 0.5f) * ty;
		wy[1] = (1.5f * ty - 2.5f) * ty * ty + 1.0f;
		wy[2] = ((-1.5f * ty + 2.0f) * ty + 0.5f) * ty;
		wy[3] = (0.5f * ty - 0.5f) * ty * ty;
		for (x = 0; x < sw; x++)
		{
			real fx = ((real)x + 0.5f) / scale - 0.5f, sum = 0.0f;
			long x0 = (long)floor(fx);
			real tx = fx - (real)x0, wx[4];

			wx[0] = ((-0.5f * tx + 1.0f) * tx - 0.5f) * tx;
			wx[1] = (1.5f * tx - 2.5f) * tx * tx + 1.0f;
			wx[2] = ((-1.5f * tx + 2.0f) * tx + 0.5f) * tx;
			wx[3] = (0.5f * tx - 0.5f) * tx * tx;
			for (j = 0; j < 4; j++)
			{
				long sy = y0 - 1 + j;

				if (sy < 0 || sy >= h)
					continue;
				for (i = 0; i < 4; i++)
				{
					long sx = x0 - 1 + i;

					if (sx >= 0 && sx < w)
						sum += wy[j] * wx[i] * (real)source[sy * w + sx];
				}
			}
			out[y * sw + x] = (unsigned char)(sum <= 0.0f ? 0 : sum >= 255.0f ? 255 : sum + 0.5f);
		}
	}
}

unsigned char *h2_font_glyph_bgra_scaled(long character, real scale, short *width, short *height)
{
	short w = 0, h = 0, units = 1;
	unsigned char *glyph = h2_font_glyph_bgra(character, &w, &h, &units), *plane, *scaled, *out;
	long sw, sh, k, c;

	*width = *height = 0;
	if (!glyph)
		return NULL;
	sw = (long)((real)w * scale + 0.5f);
	sh = (long)((real)h * scale + 0.5f);
	if (!(scale > 0.0f) || sw < 1 || sh < 1 || sw > 1024 || sh > 1024)
	{
		free(glyph);
		return NULL;
	}
	plane = malloc((size_t)(w * h));
	scaled = malloc((size_t)(sw * sh));
	out = malloc((size_t)(sw * sh * 4));
	if (!plane || !scaled || !out)
	{
		free(glyph);
		free(plane);
		free(scaled);
		free(out);
		return NULL;
	}
	/* (the alpha, then each colour weighed by it: a clear texel's colour
	counts for nothing in the ones beside it) */
	for (c = 3; c >= 0; c--)
	{
		for (k = 0; k < w * h; k++)
			plane[k] = c == 3 ? glyph[4 * k + 3] : (unsigned char)(((long)glyph[4 * k + c] * glyph[4 * k + 3] + 127) / 255);
		/* (made smaller, or hardly larger: by its area) */
		if (scale <= 1.25f)
			h2f_area_resample(plane, w, h, scale, scaled, sw, sh);
		else
			h2f_cubic_resample(plane, w, h, scale, scaled, sw, sh);
		for (k = 0; k < sw * sh; k++)
		{
			long alpha = out[4 * k + 3], v;

			if (c == 3)
				out[4 * k + 3] = scaled[k];
			else
			{
				v = alpha ? ((long)scaled[k] * 255 + alpha / 2) / alpha : 0;
				out[4 * k + c] = (unsigned char)(v > 255 ? 255 : v);
			}
		}
	}
	free(glyph);
	free(plane);
	free(scaled);
	*width = (short)sw;
	*height = (short)sh;
	return out;
}

real h2_font_cap_height(long table_index)
{
	char directory[1024], name[64], path[1200];
	unsigned char raw[4], record[16], *source = NULL;
	unsigned short *texels = NULL;
	unsigned long index, offset, size;
	long w, h, y, x, first = -1, last = -1;
	FILE *file;

	if (!h2f_fonts_directory(directory, sizeof(directory)) || !h2f_font_file(directory, table_index, name, sizeof(name)))
		return 0.0f;
	snprintf(path, sizeof(path), "%s/%s", directory, name);
	if (!(file = fopen(path, "rb")))
		return 0.0f;
	if (fseek(file, (long)(H2F_FONT_INDEX + 4 * 'H'), SEEK_SET) != 0 || fread(raw, 1, 4, file) != 4 ||
		fseek(file, (long)(H2F_FONT_GLYPHS + 16UL * h2f_read32(raw)), SEEK_SET) != 0 || fread(record, 1, 16, file) != 16)
	{
		fclose(file);
		return 0.0f;
	}
	w = (long)h2f_read16(record + 4);
	h = (long)h2f_read16(record + 6);
	size = h2f_read16(record + 2);
	offset = h2f_read32(record + 12);
	if (w && h && w <= 256 && h <= 256 && size && (texels = calloc((size_t)(w * h), 2)) && (source = malloc(size)) &&
		fseek(file, (long)offset, SEEK_SET) == 0 && fread(source, 1, size, file) == size)
	{
		h2f_font_decode(source, (long)size, texels, w * h);
		for (y = 0; y < h; y++)
		{
			for (x = 0; x < w; x++)
			{
				if (((texels[y * w + x] >> 12) & 0xF) > 7)
				{
					if (first < 0)
						first = y;
					last = y;
					break;
				}
			}
		}
	}
	fclose(file);
	free(texels);
	free(source);
	return first < 0 ? 0.0f : (real)(last - first + 1) * (real)h2f_fonts_units;
}

/* (the atlas's first `glyphs` characters: H2_FONT_ATLAS_GLYPHS, or all of
the font tag's, H2_FONT_ATLAS_ALL) */
static boolean h2f_atlas_make(long table_index, real scale, long glyphs, struct h2_font_atlas *atlas)
{
	char directory[1024], name[64], chosen[80], path[1200];
	unsigned char *data = NULL, *page = NULL;
	/* (the font's own size's advances, when another size draws it) */
	short base_advances[512];
	boolean base_spacing = FALSE;
	/* (the font's own size's file, where the Xbox disc's Conduit is laid out as that size is: below) */
	unsigned char *base_data = NULL;
	long base_size = 0;
	long size, k, x = 1, y = 1, row = 0, page_height, page_width = H2_FONT_ATLAS_WIDTH;
	short base_ascent, chosen_ascent;
	real s;
	FILE *file;

	memset(atlas, 0, sizeof(*atlas));
	if (scale <= 0.0f || !h2f_fonts_directory(directory, sizeof(directory)) || !h2f_font_file(directory, table_index, name, sizeof(name)) ||
		(base_ascent = h2f_file_ascent(directory, name)) <= 0)
	{
		return FALSE;
	}
	/* (the file's pixels at its units, h2f_fonts_units) */
	scale *= (real)h2f_fonts_units;
	if (!h2f_family_file(directory, name, (real)base_ascent * scale, chosen, sizeof(chosen), &chosen_ascent))
		return FALSE;
	s = (real)base_ascent * scale / (real)chosen_ascent;
	/* (another size of the family: the same letters, so as much smaller as
	its letters and figures are wider than the font's own - their advances,
	added. The files' ascents are whole pixels and do not say it: the Xbox
	disc's conduit-16 by its ascent is drawn 4 to 7% wider than conduit-13
	steps on, its letters crowded) */
	if (strcmp(chosen, name))
	{
		long base_letters = h2f_file_letters_advance(directory, name), chosen_letters = h2f_file_letters_advance(directory, chosen);

		real by_ascent = s;

		if (base_letters > 0 && chosen_letters > 0)
			s = scale * (real)base_letters / (real)chosen_letters;
		/* (and each character's advance kept within what the font's own
		size's whole-pixel advance allows - half a pixel of that size either
		way -, the glyph centred in the step: the sizes are drawn each for
		its own pixels, so one letter's advance is not another's times the
		same - conduit-16's t is 7 of its pixels to conduit-13's 5, a gap
		after it, its c and k a pixel narrower) */
		base_spacing = glyphs <= (long)NUMBEROF(base_advances) && h2f_file_advances(directory, name, glyphs, base_advances);
		/* (the Xbox disc's Conduit: laid out as the font's own size is, each
		letter stepping on by that size's advance, its ink's middle where
		that size's is. The Xbox drew the size itself, so that is the
		spacing it had; held only near it, a bigger size's own origins
		still opened its words - conduit-16's e starts a pixel in where
		conduit-13's starts at the pen, "splatt ered".
		HALO_H2_FONT_STEPS_OLD: held near it as before, a test) */
		if (base_spacing && h2_font_files_xbox() && !strncmp(name, "conduit", 7) && !getenv("HALO_H2_FONT_STEPS_OLD"))
			base_data = h2f_file_read(directory, name, &base_size);
		/* (and at its own height, by the ascents: stepping as the font's own
		size does, it has no need to be made smaller to keep its letters
		apart, and at that size its ink is as wide as the font's own) */
		if (base_data)
			s = by_ascent;
	}
	snprintf(path, sizeof(path), "%s/%s", directory, chosen);
	if (!(file = fopen(path, "rb")))
	{
		free(base_data);
		return FALSE;
	}
	fseek(file, 0, SEEK_END);
	size = ftell(file);
	fseek(file, 0, SEEK_SET);
	if (size <= H2F_FONT_GLYPHS || !(data = malloc((size_t)size)) || fread(data, 1, (size_t)size, file) != (size_t)size)
	{
		fclose(file);
		free(data);
		free(base_data);
		return FALSE;
	}
	fclose(file);
	atlas->scale = s;
	atlas->ascent = (real)(short)h2f_read16(data + H2F_FONT_HEADER + 4) * s;
	atlas->descent = (real)(short)h2f_read16(data + H2F_FONT_HEADER + 6) * s;
	snprintf(atlas->file, sizeof(atlas->file), "%s", chosen);
	/* (placed in rows first, at their resampled sizes: on a page as wide
	as keeps it no taller than wide) */
place:
	x = y = 1;
	row = 0;
	for (k = 0; k < glyphs; k++)
	{
		struct h2_font_atlas_glyph *g = &atlas->glyphs[k];
		unsigned long index = h2f_read32(data + H2F_FONT_INDEX + 4 * h2f_glyph_char(k));
		unsigned char const *r;
		long w, h, sw, sh;

		memset(g, 0, sizeof(*g));
		if (H2F_FONT_GLYPHS + 16UL * index + 16 > (unsigned long)size)
			continue;
		r = data + H2F_FONT_GLYPHS + 16 * index;
		w = (long)h2f_read16(r + 4);
		h = (long)h2f_read16(r + 6);
		g->advance = (real)(short)h2f_read16(r) * s;
		g->origin_x = (real)(short)h2f_read16(r + 8) * s;
		if (base_spacing && k < 95 + 96 && base_advances[k] != 0x7FFF)
		{
			real low = ((real)base_advances[k] - 0.5f) * scale, high = ((real)base_advances[k] + 0.5f) * scale;
			real advance = g->advance < low ? low : g->advance > high ? high : g->advance;

			g->origin_x += 0.5f * (advance - g->advance);
			g->advance = advance;
		}
		g->origin_step = g->origin_x > 0.0f ? g->origin_x : 0.0f;
		if (base_data && base_spacing && k < 95 + 96 && base_advances[k] != 0x7FFF)
		{
			unsigned long base_index = h2f_read32(base_data + H2F_FONT_INDEX + 4 * h2f_glyph_char(k));

			if (H2F_FONT_GLYPHS + 16UL * base_index + 16 <= (unsigned long)base_size)
			{
				unsigned char const *b = base_data + H2F_FONT_GLYPHS + 16 * base_index;
				real base_origin = (real)(short)h2f_read16(b + 8);
				real base_middle = h2f_glyph_middle(base_data, base_size, b), middle = h2f_glyph_middle(data, size, r);

				g->advance = (real)base_advances[k] * scale;
				g->origin_step = base_origin > 0.0f ? base_origin * scale : 0.0f;
				g->origin_x = base_middle >= 0.0f && middle >= 0.0f ? (base_origin + base_middle) * scale - middle * s : base_origin * scale;
			}
		}
		g->origin_y = (real)(short)h2f_read16(r + 10) * s;
		if (!w || !h || w > 256 || h > 256)
			continue;
		sw = (long)ceil((real)w * s - 0.01f);
		sh = (long)ceil((real)h * s - 0.01f);
		sw = sw < 1 ? 1 : sw;
		sh = sh < 1 ? 1 : sh;
		if (x + sw + 1 > page_width)
		{
			x = 1;
			y += row + 1;
			row = 0;
		}
		g->x = (short)x;
		g->y = (short)y;
		g->width = (short)sw;
		g->height = (short)sh;
		x += sw + 1;
		row = sh > row ? sh : row;
	}
	for (page_height = 1; page_height < y + row + 1; page_height *= 2)
		;
	if (page_height > page_width && page_width < 4 * H2_FONT_ATLAS_WIDTH)
	{
		page_width *= 2;
		goto place;
	}
	atlas->width = (short)page_width;
	if (page_height > page_width || !(page = calloc((size_t)(page_width * page_height), 4)))
	{
		free(data);
		free(base_data);
		return FALSE;
	}
	for (k = 0; k < glyphs; k++)
	{
		struct h2_font_atlas_glyph const *g = &atlas->glyphs[k];
		unsigned long index = h2f_read32(data + H2F_FONT_INDEX + 4 * h2f_glyph_char(k));
		unsigned char const *r = data + H2F_FONT_GLYPHS + 16 * index;
		unsigned long pixels_size, offset;
		unsigned short *texels;
		unsigned char *alpha, *out;
		long w, h, i, line;

		if (!g->width)
			continue;
		w = (long)h2f_read16(r + 4);
		h = (long)h2f_read16(r + 6);
		pixels_size = h2f_read16(r + 2);
		offset = h2f_read32(r + 12);
		if (offset > (unsigned long)size || pixels_size > (unsigned long)size - offset)
			continue;
		texels = calloc((size_t)(w * h), 2);
		alpha = malloc((size_t)(w * h));
		out = malloc((size_t)(g->width * g->height));
		if (texels && alpha && out)
		{
			h2f_font_decode(data + offset, (long)pixels_size, texels, w * h);
			for (i = 0; i < w * h; i++)
				alpha[i] = (unsigned char)(((texels[i] >> 12) & 0xF) * 17);
			h2f_area_resample(alpha, w, h, s, out, g->width, g->height);
			/* (white, the coverage its alpha: no dark edges blended) */
			for (line = 0; line < g->height; line++)
			{
				unsigned char *p = page + 4 * ((g->y + line) * page_width + g->x);

				for (i = 0; i < g->width; i++, p += 4)
				{
					p[0] = p[1] = p[2] = 255;
					p[3] = out[line * g->width + i];
				}
			}
		}
		free(texels);
		free(alpha);
		free(out);
	}
	free(data);
	free(base_data);
	atlas->height = (short)page_height;
	atlas->bgra = page;
	platform_log("h2 font: table font %ld (%s) at %.3f: made from %s at %.3f, %dx%ld", table_index, name, scale, chosen, s,
		(int)page_width, page_height);
	return TRUE;
}

boolean h2_font_atlas_make(long table_index, real scale, struct h2_font_atlas *atlas)
{
	return h2f_atlas_make(table_index, scale, H2_FONT_ATLAS_GLYPHS, atlas);
}

/* (the fonts made so far, each on its page: the HUD's and the menus' - a few
fonts at a size or two) */
void platform_contiguous_side_begin(void);
void platform_contiguous_side_end(void);

enum
{
	H2F_ATLASES = 16,
};

static struct
{
	long table_index;
	boolean all;                        /* (every character of the font tag: h2_font_tag_atlas) */
	long scale_key;                     /* (the scale in 64ths) */
	unsigned long used;
	struct bitmap_data *page;           /* (NULL: tried, none made) */
	struct h2_font_atlas atlas;
} h2f_atlases[H2F_ATLASES];
static unsigned long h2f_atlases_clock;

void h2_font_atlases_let_go(void)
{
	long k;

	for (k = 0; k < H2F_ATLASES; k++)
	{
		if (h2f_atlases[k].page)
		{
			rasterizer_bitmap_delete(h2f_atlases[k].page);
			free(h2f_atlases[k].page);
		}
		memset(&h2f_atlases[k], 0, sizeof(h2f_atlases[k]));
	}
}

static struct bitmap_data *h2f_atlas_page(unsigned char *bgra, short width, short height)
{
	struct bitmap_data *bitmap = malloc(sizeof(*bitmap));
	void *copy = NULL;
	boolean ok;

	if (!bitmap)
		return NULL;
	memset(bitmap, 0, sizeof(*bitmap));
	bitmap->signature = BITMAP_GROUP_TAG;
	bitmap->width = width;
	bitmap->height = height;
	bitmap->depth = 1;
	bitmap->type = 0;
	bitmap->format = 11;                /* (A8R8G8B8, linear) */
	bitmap->flags = FLAG(0);            /* (power of two) */
	bitmap->tag_index = NONE;
	bitmap->cache_block_index = NONE;
	bitmap->base_address = (unsigned long)(__UINTPTR_TYPE__)h2_heap_address_for(bgra, (size_t)width * height * 4, &copy);
	platform_contiguous_side_begin();
	ok = bitmap->base_address && rasterizer_bitmap_new(bitmap) && bitmap->hardware_format;
	if (ok)
		rasterizer_bitmap_changed(bitmap);
	platform_contiguous_side_end();
	bitmap->base_address = XBOX_NULL;
	if (copy)
		h2_heap_free(copy);
	if (!ok)
	{
		free(bitmap);
		return NULL;
	}
	return bitmap;
}

/* font `table_index` at the HUD's scale (made the first time; the least
used let go for a new one): NULL none */
static struct h2_font_atlas const *h2f_atlas_get(long table_index, real scale, boolean all, struct bitmap_data **page);

struct h2_font_atlas const *h2_font_atlas_get(long table_index, real scale, struct bitmap_data **page)
{
	return h2f_atlas_get(table_index, scale, FALSE, page);
}

static struct h2_font_atlas const *h2f_atlas_get(long table_index, real scale, boolean all, struct bitmap_data **page)
{
	long key = (long)floor(scale * 64.0f + 0.5f), k, slot = 0;

	if (table_index < 0 || key <= 0 || (HALO_ENV_ONCE("HALO_H2_SHARP_FONTS") && !strcmp(HALO_ENV_ONCE("HALO_H2_SHARP_FONTS"), "0")))
		return NULL;
	h2f_atlases_clock++;
	for (k = 0; k < H2F_ATLASES; k++)
	{
		if (h2f_atlases[k].used && h2f_atlases[k].table_index == table_index && h2f_atlases[k].all == all && h2f_atlases[k].scale_key == key)
		{
			h2f_atlases[k].used = h2f_atlases_clock;
			*page = h2f_atlases[k].page;
			return *page ? &h2f_atlases[k].atlas : NULL;
		}
		if (h2f_atlases[k].used < h2f_atlases[slot].used)
			slot = k;
	}
	if (h2f_atlases[slot].page)
	{
		rasterizer_bitmap_delete(h2f_atlases[slot].page);
		free(h2f_atlases[slot].page);
	}
	memset(&h2f_atlases[slot], 0, sizeof(h2f_atlases[slot]));
	h2f_atlases[slot].table_index = table_index;
	h2f_atlases[slot].all = all;
	h2f_atlases[slot].scale_key = key;
	h2f_atlases[slot].used = h2f_atlases_clock;
	if (h2f_atlas_make(table_index, (real)key / 64.0f, all ? H2_FONT_ATLAS_ALL : H2_FONT_ATLAS_GLYPHS, &h2f_atlases[slot].atlas))
	{
		h2f_atlases[slot].page = h2f_atlas_page(h2f_atlases[slot].atlas.bgra, h2f_atlases[slot].atlas.width,
			h2f_atlases[slot].atlas.height);
		free(h2f_atlases[slot].atlas.bgra);
		h2f_atlases[slot].atlas.bgra = NULL;
	}
	*page = h2f_atlases[slot].page;
	return *page ? &h2f_atlases[slot].atlas : NULL;
}

struct h2_font_atlas_glyph const *h2_font_atlas_glyph(struct h2_font_atlas const *atlas, long character)
{
	long k = character >= 32 && character < 127 ? character - 32 : character >= 160 && character < 256 ? 95 + (character - 160) :
		character >= H2F_PICTURE_FIRST && character < H2F_PICTURE_FIRST + H2F_PICTURES ? 95 + 96 + (character - H2F_PICTURE_FIRST) : NONE;

	return atlas && k != NONE ? &atlas->glyphs[k] : NULL;
}

#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
float halo_screen_pixel_scale(void);
#else
#define halo_screen_pixel_scale() 1.0f
#endif

struct h2_font_atlas const *h2_font_tag_atlas(long font_index, struct bitmap_data **page, real *pixels)
{
	real display = (real)halo_screen_pixel_scale();
	struct font_header *font;
	long k;

	*page = NULL;
	*pixels = 1.0f;
	if (!h2_font_is_halo2(font_index) || !(display > 0.0f && display < 16.0f))
		return NULL;
	font = font_definition_get(font_index);
	for (k = 0; k < H2F_FONTS; k++)
	{
		/* (the tag's characters are the file's at made->scale units of
		the 480 lines a pixel of MCC's: the atlas's at that many of the
		display's) */
		if (h2f_made[k].font == font && h2f_made[k].scale > 0.0f)
		{
			*pixels = display;
			return h2f_atlas_get(H2F_HUD_FONT, h2f_made[k].scale * display, TRUE, page);
		}
	}
	return NULL;
}

/* ---------- the engine's text at the display's pixels (rasterizer_text.c)

The game lays a text out by the font tag's characters, whose widths are
whole units of the 480 lines; a display of 1080 lines has 2.25 pixels to
each. The characters of each line (as the game placed them: their pens,
their baseline, where its box cut them) are kept here until the text is
done, then placed again from the first one's pen by the font file's own
advances in the display's pixels - a run of spaces the file's spaces -,
the line moved as it is justified by what that changed of its width, and
drawn from the atlas, each glyph on whole pixels. A gap that is no run of
spaces (a tab stop, a picture drawn between) starts again at the game's
pen. */
enum
{
	H2F_TEXT_CHARACTERS = 512,
};

static struct
{
	struct h2_font_atlas const *atlas;
	real pixels;
	long count;
	struct
	{
		long character;
		real width, pen_x, baseline, clip[4];
		unsigned long color, shadow_color;
		short justification;
	} characters[H2F_TEXT_CHARACTERS];
	void (*quad)(real const *bounds, real const *texels, unsigned long color);
	boolean shadow;
	real space_width;                   /* (the tag's space, the 480 lines' units) */
} h2f_text;

void h2_font_text_begin(struct h2_font_atlas const *atlas, real pixels, real space_width)
{
	h2f_text.atlas = atlas;
	h2f_text.pixels = pixels;
	h2f_text.space_width = space_width;
	h2f_text.count = 0;
}

void h2_font_text_character(long character, real width, real pen_x, real baseline, real const *clip, unsigned long color,
	unsigned long shadow_color, short justification)
{
	long k = h2f_text.count;

	if (k >= H2F_TEXT_CHARACTERS || !h2f_text.atlas)
		return;
	h2f_text.characters[k].character = character;
	h2f_text.characters[k].width = width;
	h2f_text.characters[k].pen_x = pen_x;
	h2f_text.characters[k].baseline = baseline;
	memcpy(h2f_text.characters[k].clip, clip, sizeof(h2f_text.characters[k].clip));
	h2f_text.characters[k].color = color;
	h2f_text.characters[k].shadow_color = shadow_color;
	h2f_text.characters[k].justification = justification;
	h2f_text.count++;
}

/* a glyph's quad cut to the box (the 480 lines' units), then drawn */
static void h2f_text_quad(struct h2_font_atlas_glyph const *g, real left, real top, real const *clip, real offset, unsigned long color)
{
	real unit = 1.0f / h2f_text.pixels;
	real bounds[4], texels[4];

	bounds[0] = left * unit;
	bounds[1] = top * unit;
	bounds[2] = (left + (real)g->width) * unit;
	bounds[3] = (top + (real)g->height) * unit;
	texels[0] = (real)g->x;
	texels[1] = (real)g->y;
	texels[2] = (real)(g->x + g->width);
	texels[3] = (real)(g->y + g->height);
	if (bounds[0] < clip[0])
	{
		texels[0] += (clip[0] - bounds[0]) * h2f_text.pixels;
		bounds[0] = clip[0];
	}
	if (bounds[1] < clip[1])
	{
		texels[1] += (clip[1] - bounds[1]) * h2f_text.pixels;
		bounds[1] = clip[1];
	}
	if (bounds[2] > clip[2])
	{
		texels[2] -= (bounds[2] - clip[2]) * h2f_text.pixels;
		bounds[2] = clip[2];
	}
	if (bounds[3] > clip[3])
	{
		texels[3] -= (bounds[3] - clip[3]) * h2f_text.pixels;
		bounds[3] = clip[3];
	}
	if (bounds[2] <= bounds[0] || bounds[3] <= bounds[1])
		return;
	bounds[0] += offset;
	bounds[1] += offset;
	bounds[2] += offset;
	bounds[3] += offset;
	h2f_text.quad(bounds, texels, color);
}

/* the characters [first, end): one run on a line, placed from its first
pen (the display's pixels from here on) */
static void h2f_text_run(long first, long end)
{
	struct h2_font_atlas const *atlas = h2f_text.atlas;
	struct h2_font_atlas_glyph const *space = h2_font_atlas_glyph(atlas, ' ');
	real pixels = h2f_text.pixels, start = h2f_text.characters[first].pen_x * pixels, pen = start, game_end, shift = 0.0f, line;
	/* (the shadow a unit of the 480 lines down and right, as the tag's: on whole pixels) */
	real shadow = (real)floor(pixels + 0.5f) / pixels;
	real pens[H2F_TEXT_CHARACTERS];
	/* (the Xbox disc's Conduit: a glyph steps on by its origin too where that
	is to the right, as the HUD's and the menus' own lines place it - h2_hud.c,
	h2_menu.c. Halo 2 adds a character's left bearing to the pen before its
	advance; without it this font's space, most of which is its bearing, was a
	sliver: "to flipWarthog") */
	boolean origin_steps = h2_font_files_xbox() && !strncmp(atlas->file, "conduit", 7);
	long k;

	for (k = first; k < end; k++)
	{
		struct h2_font_atlas_glyph const *g = h2_font_atlas_glyph(atlas, h2f_text.characters[k].character);

		if (k > first)
		{
			/* (the spaces between it and the one before: the game drew none) */
			real gap = h2f_text.characters[k].pen_x - (h2f_text.characters[k - 1].pen_x + h2f_text.characters[k - 1].width);
			real space_width = h2f_text.space_width;

			pen += space_width > 0.0f && space ?
				(real)floor(gap / space_width + 0.5f) * (space->advance + (origin_steps ? space->origin_step : 0.0f)) : gap * pixels;
		}
		pens[k - first] = pen;
		pen += g ? g->advance + (origin_steps ? g->origin_step : 0.0f) : h2f_text.characters[k].width * pixels;
	}
	game_end = (h2f_text.characters[end - 1].pen_x + h2f_text.characters[end - 1].width) * pixels;
	if (h2f_text.characters[first].justification == 1)
		shift = game_end - pen;
	else if (h2f_text.characters[first].justification == 2)
		shift = 0.5f * (game_end - pen);
	start = (real)floor(start + shift + 0.5f) - start;
	line = (real)floor(h2f_text.characters[first].baseline * pixels + 0.5f);
	for (k = first; k < end; k++)
	{
		struct h2_font_atlas_glyph const *g = h2_font_atlas_glyph(atlas, h2f_text.characters[k].character);
		real left, top;

		if (!g || !g->width)
			continue;
		left = (real)floor(pens[k - first] + start + g->origin_x + 0.5f);
		top = line - (real)floor(g->origin_y + 0.5f);
		if (h2f_text.shadow)
			h2f_text_quad(g, left, top, h2f_text.characters[k].clip, shadow, h2f_text.characters[k].shadow_color);
		h2f_text_quad(g, left, top, h2f_text.characters[k].clip, 0.0f, h2f_text.characters[k].color);
	}
}

void h2_font_text_flush(void (*quad)(real const *bounds, real const *texels, unsigned long color), boolean shadow)
{
	long first = 0, k;

	h2f_text.quad = quad;
	h2f_text.shadow = shadow;
	for (k = 1; k <= h2f_text.count; k++)
	{
		boolean joined = FALSE;

		if (k < h2f_text.count && h2f_text.characters[k].baseline == h2f_text.characters[k - 1].baseline &&
			h2f_text.characters[k].justification == h2f_text.characters[first].justification)
		{
			real gap = h2f_text.characters[k].pen_x - (h2f_text.characters[k - 1].pen_x + h2f_text.characters[k - 1].width);
			real spaces = h2f_text.space_width > 0.0f ? gap / h2f_text.space_width : -1.0f;

			/* (next to the one before, or a few spaces on) */
			joined = gap == 0.0f || (spaces > 0.0f && spaces <= 8.0f && spaces == (real)floor(spaces));
		}
		if (!joined)
		{
			h2f_text_run(first, k);
			first = k;
		}
	}
	h2f_text.count = 0;
	h2f_text.atlas = NULL;
}

#pragma pop_macro("fopen")
