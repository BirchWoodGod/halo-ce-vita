/* Provenance: the font files' run-length glyph
code below was first written with a decompilation as a guide; it is
checked against observation - every glyph of the retail Xbox and MCC font
files decodes to the text every menu and HUD draws. */

/*
H2_MENU_MAKE.C

Halo 2's main menu screens, made with its level (a part of h2_level.c,
built alone it is empty): when the map is the main menu's (mainmenu.map),
its screen widgets - the main menu, settings, the campaign's difficulty and
level select (wgit ui\screens\game_shell\...) -, the list skins their
lists name (the shared UI globals' skins, wigl 0x138), the words of their
string lists (MCC: kept in the globals' language pack,
h2_cache_localized_string; the items Halo 2's code lists, h2m_items, and
the campaign levels' names from each level's own map), their
bitmaps (each image a bitmap tag of the level, "h2\menu\<bitmap>#<image>",
A8R8G8B8) and its fonts (the player's MCC h2_fonts files, as font_table.txt
lists them: their glyphs a page each, "h2\menu\font <name>") written to the
level's menu file (t:\h2\<map>.h2menu, h2_menu.h), which h2_menu.c draws.

The layouts (MCC's cache, checked against the H2EK's field names for the
same tags):
- wgit: flags 0 (bit 2 no header), screen ID 4, text colour 8 (argb),
  string list 0x18, header string id 0x2C, panes 0x20 (0x4C each: list blocks 0xC, text blocks 0x1C, bitmap blocks
  0x24);
- a list block (0x18): flags, skin index 4, visible items 6, bottom-left 8;
- a text block (0x2C): flags, animation 4, font 0xA, colour 0xC (argb),
  bounds 0x1C (top, left, bottom, right), string id 0x24, depth bias 0x28;
- a bitmap block (0x38): flags, animation 4, blend method 8, initial frame
  0xA, top-left 0xC, texture wraps a second 0x10, bitmap 0x18, depth bias
  0x20, render scale 0x30;
- skin: arrows 4, up and down arrows' offsets 0xC and 0x10, item
  animations 0x14 (0x10 each: flags, period 4, keyframes 8 - 0x14 each, the
  alpha at 4), text blocks 0x1C, bitmap blocks 0x24;
- unic (MCC): each language's first string and count at 0x10 (4 bytes a
  language, English first);
- a font file (h2_fonts): its header at 0x200 (version, ascent, descent,
  leading), each character's glyph's index at 0x400 (4 bytes, 65536 of
  them), the glyphs at 0x40400 (16 bytes: advance, its pixels' size, width,
  height, origin x and y, the pixels' file offset), the pixels run-length
  coded 16-bit A4R4G4B4 (the decoder below: every glyph of the retail
  Xbox and MCC font files decodes to the text every menu draws).
*/

#ifdef H2_LEVEL_INTERNAL

#include "h2_map_source.h"
#include "h2_menu.h"

void h2_level_folder_create(void);

enum
{
	H2M_WGIT_BUTTON_KEY = 0x06,
	H2M_WGIT_TEXT_COLOR = 0x08,
	H2M_WGIT_STRINGS = 0x18,
	H2M_WGIT_PANES = 0x20,
	H2M_WGIT_HEADER = 0x2C,
	H2M_PANE_SIZE = 0x4C,
	/* (a pane's button widgets - the virtual keyboard's keys -: 0x3C each, a
	text block's fields to its bounds, 0x1C, then its bitmap 0x24, its
	bitmap's offset 0x2C, its string id 0x30) */
	H2M_PANE_BUTTONS = 0x04,
	H2M_BUTTON_SIZE = 0x3C,
	H2M_PANE_LISTS = 0x0C,
	H2M_PANE_PLAYERS = 0x44,
	H2M_PLAYERS_SIZE = 0x18,
	H2M_PANE_TEXTS = 0x1C,
	H2M_PANE_BITMAPS = 0x24,
	H2M_LIST_SIZE = 0x18,
	H2M_TEXT_SIZE = 0x2C,
	H2M_BITMAP_SIZE = 0x38,
	H2M_SKIN_ARROWS = 0x04,
	H2M_SKIN_UP_ARROW = 0x0C,
	H2M_SKIN_DOWN_ARROW = 0x10,
	H2M_SKIN_ANIMATIONS = 0x14,
	H2M_WIGL_PROJECTION = 0x64,
	H2M_WIGL_TINT = 0x6C,
	H2M_WIGL_MOTIONS = 0x120,
	H2M_MOTION_SIZE = 0x2C,
	H2M_KEYFRAME_SIZE = 0x14,
	H2M_SKIN_TEXTS = 0x1C,
	H2M_SKIN_BITMAPS = 0x24,
	H2M_ANIMATION_SIZE = 0x10,
	H2M_WIGL_DIALOG_GROUPS = 0x88,
	H2M_DIALOG_GROUP_SIZE = 0x28,
	H2M_DIALOG_SIZE = 0x18,
	H2M_WIGL_SKINS = 0x138,
	H2M_UNIC_LANGUAGES = 0x10,
	/* (a font file's) */
	H2M_FONT_HEADER = 0x200,
	H2M_FONT_INDEX = 0x400,
	H2M_FONT_GLYPHS = 0x40400,
	H2M_FONT_PAGE_WIDTH = 512,
	H2M_MAXIMUM_IMAGE = 2048,
};

/* (the made bitmaps, once each) */
static struct
{
	long count;
	struct h2m_image { long bitmap_tag; short image; long made; unsigned short width, height, canvas_width, canvas_height; } images[256];
	/* (the art the pregame lobby is drawn with over this engine's lobby,
	on ui.map, where the level's bitmaps are not: kept as made, while
	keep is set, and the fonts' pages, for the art file) */
	boolean keep;
	/* (an image of another map's - a multiplayer map's picture -: made
	afresh, not kept for reuse: its tag index is that map's) */
	boolean fresh;
	/* (the menu made at load, h2_menu_make_loaded: no art kept - the build's
	bitmaps themselves are handed over) */
	boolean at_load;
	/* (made at load for the lobby, h2_menu_make_loaded's lobby: only the
	art file's images - halved as it holds them - made textures, the rest
	let go) */
	boolean lobby;
} h2m;

/* (a menu made at load, h2_menu_make_loaded) each bitmap handed to the
caller as it is made - made a texture there - and its pixels let go here at
once: no image is held past its own texture */
static struct
{
	h2_menu_texture_proc proc;
	h2_menu_lazy_proc lazy;
	void *context;
	/* (what is made: H2_MENU_MADE_... - the bitmaps' textures; the lobby's art's; none, the level's own bitmaps
	drawn) */
	short what;
	long given, failed;
	unsigned long bytes;
} h2m_texture;

H2_ALIGN static long h2m_hand_over(struct build *build, long made)
{
	struct bitmap *b;

	if (!h2m.at_load || made == NONE)
		return made;
	b = &build->bitmaps[made];
	/* (the lobby: its textures are the art's, h2m_art_add; none: the level's
	own bitmaps are drawn) */
	if (h2m_texture.what != H2_MENU_MADE_TEXTURES &&
		!(h2m_texture.what == H2_MENU_MADE_LAZY && !strncmp(b->path, "h2\\menu\\font ", 13)))
		;
	else if (b->format == 11 && b->pixels && b->pixels_size == (unsigned long)b->width * b->height * 4 &&
		h2m_texture.proc(h2m_texture.context, b->path, b->width, b->height, b->pixels))
	{
		h2m_texture.given++;
		h2m_texture.bytes += b->pixels_size;
	}
	else
		h2m_texture.failed++;
	if (b->pixels)
		free(b->pixels);
	b->pixels = NULL;
	return made;
}

/* an image kept for the art file: its canvas (linear A8R8G8B8), halved
while larger than 1024 (the frame's 2048: it is drawn at most ~1700
pixels across) */
H2_ALIGN static unsigned char *h2m_halved(unsigned char const *canvas, unsigned long width, unsigned long height,
	unsigned long *out_width, unsigned long *out_height)
{
	unsigned char *pixels;
	unsigned long x, y, w = width, h = height, step = 1;

	while (w > 1024 || h > 1024)
		w /= 2, h /= 2, step *= 2;
	if (!w || !h || !(pixels = malloc(w * h * 4)))
		return NULL;
	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++)
		{
			unsigned long sum[4] = { 0, 0, 0, 0 }, sx, sy;
			int c;

			for (sy = 0; sy < step; sy++)
				for (sx = 0; sx < step; sx++)
					for (c = 0; c < 4; c++)
						sum[c] += canvas[4 * ((y * step + sy) * width + x * step + sx) + c];
			for (c = 0; c < 4; c++)
				pixels[4 * (y * w + x) + c] = (unsigned char)(sum[c] / (step * step));
		}
	}
	*out_width = w;
	*out_height = h;
	return pixels;
}

H2_ALIGN static void h2m_art_add(char const *path, unsigned char const *canvas, unsigned long width, unsigned long height)
{
	unsigned char *pixels;
	unsigned long w, h;

	if (!h2m.at_load || !h2m.lobby || !(pixels = h2m_halved(canvas, width, height, &w, &h)))
		return;
	/* (the lobby's: a texture now, halved as the art file held it) */
	if (h2m_texture.proc && h2m_texture.proc(h2m_texture.context, path, (unsigned short)w, (unsigned short)h, pixels))
	{
		h2m_texture.given++;
		h2m_texture.bytes += w * h * 4;
	}
	else
		h2m_texture.failed++;
	free(pixels);
}

/* an image of a Halo 2 bitmap on a power-of-two canvas, linear A8R8G8B8
(X8R8G8B8 made opaque), its own size the corner of it: its sizes, and
(canvas not NULL) the canvas, calloc'd here; FALSE if it cannot be made */
H2_ALIGN static boolean h2m_canvas(struct build *build, long bitmap_tag, short image, unsigned long *width, unsigned long *height,
	unsigned long *canvas_width, unsigned long *canvas_height, unsigned char **canvas)
{
	struct h2_cache *cache = build->cache;
	struct h2_cache_tag t;
	long count;
	unsigned long images, reference, size, got = 0, w, h, cw, ch, y;
	unsigned char const *header;
	unsigned short format;
	unsigned char *pixels, *made;
	boolean decoded;

	if (bitmap_tag == NONE || !h2_cache_tag_get(cache, bitmap_tag, &t) ||
		!h2_cache_block(cache, t.address + 0x44, IMAGE_SIZE(build), &count, &images) || image < 0 || image >= count ||
		!(header = h2_cache_at(cache, images + IMAGE_SIZE(build) * image, IMAGE_SIZE(build))))
	{
		return FALSE;
	}
	w = (unsigned short)read16(header + 4);
	h = (unsigned short)read16(header + 6);
	format = (unsigned short)read16(header + 0xC);
	reference = read32(header + IMAGE_REFERENCE(build));
	size = read32(header + IMAGE_BYTES(build));
	/* (an Xbox map's image - its menus' DXT, and its 32-bit ones too, whose
	texels are swizzled or whose rows are 64 bytes apart -: decoded to 32-bit
	by the map source, h2_map_source_bitmap_bgra) */
	decoded = !h2_map_source_has(cache, _h2_map_feature_textures_dat);
	if (!w || !h || w > H2M_MAXIMUM_IMAGE || h > H2M_MAXIMUM_IMAGE || (!(format == 10 || format == 11) && !decoded))
	{
		platform_log("h2 menu: %s: image %d %lux%lu format %d not made", h2_cache_tag_name(cache, bitmap_tag), image, w, h, format);
		return FALSE;
	}
	for (cw = 1; cw < w; cw *= 2)
		;
	for (ch = 1; ch < h; ch *= 2)
		;
	*width = w, *height = h, *canvas_width = cw, *canvas_height = ch;
	if (!canvas)
		return TRUE;
	if (decoded)
	{
		struct h2_map_bitmap_image source;

		pixels = h2_map_source_bitmap_image(cache, t.address, image, &source) ? h2_map_source_bitmap_bgra(cache, &source) : NULL;
		got = pixels ? w * h * 4 : 0;
		/* (made 32-bit with its alpha) */
		format = 11;
	}
	else
		pixels = h2_cache_texture_read(cache, reference, size, &got);
	if (!pixels || got < w * h * 4)
	{
		free(pixels);
		return FALSE;
	}
	if (!(made = calloc(cw * ch * 4, 1)))
	{
		free(pixels);
		return FALSE;
	}
	for (y = 0; y < h; y++)
		memcpy(made + 4 * (y * cw), pixels + 4 * (y * w), 4 * w);
	/* (a test: HALO_H2_DUMP_BITMAPS=1 writes the image, B8G8R8A8, to
	t:\h2\dump\menu_width_height_name.raw) */
	if (getenv("HALO_H2_DUMP_BITMAPS"))
	{
		char dump[512];
		FILE *file;

		h2_level_folder_create(), CreateDirectoryA(H2_LEVEL_FOLDER "\\dump", NULL);
		snprintf(dump, sizeof(dump), "%s\\dump\\menu_%lu_%lu_%s_%d.raw", H2_LEVEL_FOLDER, w, h,
			tag_short_name(h2_cache_tag_name(cache, bitmap_tag)), image);
		if ((file = fopen(dump, "wb")) != NULL)
		{
			fwrite(pixels, 1, (size_t)w * h * 4, file);
			fclose(file);
		}
	}
	free(pixels);
	/* (X8R8G8B8: opaque) */
	if (format == 10)
	{
		unsigned long k;

		for (k = 0; k < cw * ch; k++)
			made[4 * k + 3] = 255;
	}
	*canvas = made;
	return TRUE;
}

/* an image of a Halo 2 bitmap made a bitmap tag of the level (A8R8G8B8 on
a power-of-two canvas, swizzled; its own size the corner of it): its index
among the build's bitmaps (NONE: not), its tag's name in path */
H2_ALIGN static long h2m_image(struct build *build, long bitmap_tag, short image, char *path, long path_size,
	unsigned short *width, unsigned short *height, unsigned short *canvas_width, unsigned short *canvas_height)
{
	struct h2_cache *cache = build->cache;
	long i, made;
	unsigned long w, h, cw, ch;
	unsigned char *canvas = NULL, *out;
	boolean lazy;

	/* (named by its folder and its own name: the list skins' "arrows" are
	several bitmaps) */
	{
		char const *name = bitmap_tag != NONE ? h2_cache_tag_name(cache, bitmap_tag) : "";
		char const *last = strrchr(name, '\\');
		long end = last ? (long)(last - name) : 0, start = end;

		while (start > 0 && name[start - 1] != '\\')
			start--;
		snprintf(path, (size_t)path_size, "h2\\menu\\%.*s%s%.30s#%d", (int)MIN(16, end - start), name + start,
			end > start ? "_" : "", last ? last + 1 : name, image);
	}
	for (i = 0; i < h2m.count && !h2m.fresh; i++)
	{
		if (h2m.images[i].bitmap_tag == bitmap_tag && h2m.images[i].image == image)
		{
			*width = h2m.images[i].width, *height = h2m.images[i].height;
			*canvas_width = h2m.images[i].canvas_width, *canvas_height = h2m.images[i].canvas_height;
			return h2m.images[i].made;
		}
	}
	if (h2m.count >= (long)NUMBEROF(h2m.images))
		return NONE;
	/* (made at load with no texture of it now - the main menu scene's and
	the lobby's, made when first drawn (h2_menu_image_make); the lobby's not
	kept for its art, not at all -: its place and size alone, no pixels
	read) */
	lazy = h2m.at_load && (h2m_texture.what == H2_MENU_MADE_LAZY || (h2m_texture.what == H2_MENU_MADE_ART && !h2m.fresh));
	if (!h2m_canvas(build, bitmap_tag, image, &w, &h, &cw, &ch, lazy ? NULL : &canvas))
		return NONE;
	if (lazy)
	{
		if (h2m_texture.lazy && (h2m_texture.what == H2_MENU_MADE_LAZY || h2m.keep))
			h2m_texture.lazy(h2m_texture.context, path, h2_cache_name(cache), bitmap_tag, image, h2m_texture.what == H2_MENU_MADE_ART);
		made = bitmap_made(build, path, (unsigned short)cw, (unsigned short)ch, 11, 0, 0, NULL, cw * ch * 4);
		goto recorded;
	}
	if (!(out = malloc(cw * ch * 4)))
	{
		free(canvas);
		return NONE;
	}
	if (h2m.keep)
		h2m_art_add(path, canvas, cw, ch);
	/* (made at load: linear, as the texture takes it - swizzled as the
	level's tags hold it otherwise) */
	if (h2m.at_load)
		memcpy(out, canvas, cw * ch * 4);
	else
		swizzle_into(out, canvas, cw, ch, 4);
	free(canvas);
	made = h2m_hand_over(build, bitmap_made(build, path, (unsigned short)cw, (unsigned short)ch, 11, 0, 0, out, cw * ch * 4));
recorded:
	if (made == NONE)
		return NONE;
	if (h2m.fresh)
	{
		*width = (unsigned short)w, *height = (unsigned short)h;
		*canvas_width = (unsigned short)cw, *canvas_height = (unsigned short)ch;
		return made;
	}
	h2m.images[h2m.count].bitmap_tag = bitmap_tag;
	h2m.images[h2m.count].image = image;
	h2m.images[h2m.count].made = made;
	*width = h2m.images[h2m.count].width = (unsigned short)w;
	*height = h2m.images[h2m.count].height = (unsigned short)h;
	*canvas_width = h2m.images[h2m.count].canvas_width = (unsigned short)cw;
	*canvas_height = h2m.images[h2m.count].canvas_height = (unsigned short)ch;
	h2m.count++;
	return made;
}

/* ---- fonts */

/* (the collection's files are the host's) */
#pragma push_macro("fopen")
#undef fopen
#if defined(__linux__) || defined(__APPLE__)
char *realpath(char const *path, char *resolved);
#endif
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);

/* the player's h2_fonts folder (HALO_H2_FONTS; the Xbox disc's fonts folder
in the maps folder of the map being made, as retail reads it - Kirk's Halo 2
decompilation, font_loading.cpp: fonts_get_source_directory, d:\\maps\\fonts\;
Halo 2's own folder's; else beside the maps folder the main menu's map is
in - the file it links to, a test's maps folder's links): FALSE if not
found */
/* (Halo 2's own folder's fonts, where Setup sends MCC's: d:\\halo2\\h2_fonts,
as h2_font.c. FALSE: none there) */
H2_ALIGN static boolean h2m_own_fonts_directory(char *out, long out_size)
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

H2_ALIGN static boolean h2m_fonts_directory(struct build *build, char *out, long out_size)
{
	char const *override = getenv("HALO_H2_FONTS");
	char guest[600], host[1024], resolved[1024];
	char *slash;
	boolean maps_folder = FALSE;
	FILE *file;

	if (override && *override)
	{
		snprintf(out, (size_t)out_size, "%s", override);
		return TRUE;
	}
	/* (the folder of the map being made - no Halo 2 level may have been
	loaded yet: a join's lobby made first) */
	/* (an MCC Workshop item's map: MCC's own folder's, its main menu's -
	an item ships no fonts) */
	if (h2_cache_is_workshop(build->cache))
		snprintf(guest, sizeof(guest), "%smainmenu.map", h2_maps_directory_of("mainmenu"));
	else
	{
		char const *directory = h2_maps_directory_of(h2_cache_name(build->cache));

		snprintf(guest, sizeof(guest), "%s%s.map", directory ? directory : h2_level_maps_directory(),
			h2_cache_name(build->cache));
	}
	host[0] = 0;
	platform_translate_path(guest, host, sizeof(host));
	if (host[0])
	{
		snprintf(resolved, sizeof(resolved), "%s", host);
		/* (a maps folder that is a link to MCC's: the fonts beside the real one) */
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
		return TRUE;
	if (h2m_own_fonts_directory(out, out_size))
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

/* the font file font_table.txt names for a font (its line, the first 0) */
H2_ALIGN static boolean h2m_font_file(char const *directory, short custom_font, char *name, long name_size)
{
	/* (either map source's folder: h2_map_source.h) */
	return h2_map_source_font_file(directory, (long)custom_font, name, name_size);
}

/* a glyph's run-length coded pixels to A4R4G4B4 (count of them; out NULL:
counted only) - the font files' run-length code, read off the retail
files */
static unsigned short h2m_font_pixel(long alpha, long color)
{
	return (unsigned short)((((alpha << 1) | (alpha & 1)) << 12) | color);
}

H2_ALIGN static long h2m_font_decode(unsigned char const *source, long size, unsigned short *out, long out_count)
{
	long count = 0, color = 0xFFF;

#define H2M_PUT(v) do { if (count < out_count) out[count] = (unsigned short)(v); count++; } while (0)
	while (size > 0)
	{
		unsigned long code = source[0], type = code >> 6;
		long length = 1, i;

		if (type > 1)
		{
			if (type != 2)
			{
				H2M_PUT(h2m_font_pixel((code >> 3) & 7, color));
				H2M_PUT(h2m_font_pixel(code & 7, color));
			}
			else
			{
				static signed char const runs[8] = { 0, 4, 3, 2, 5, 4, 3, 2 };
				static unsigned char const opaque[8] = { 0, 1, 1, 1, 0, 0, 0, 0 };
				long run = runs[code & 7], pixel = opaque[code & 7] ? (color | 0xF000) : color;

				H2M_PUT(h2m_font_pixel((code >> 3) & 7, color));
				for (i = 0; i < run; i++)
					H2M_PUT(pixel);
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
				H2M_PUT(value);
				length = 3;
			}
			else
			{
				long pixel = h2m_font_pixel(type == 0 ? 0 : 7, color);

				for (i = 0; i < run; i++)
					H2M_PUT(pixel);
			}
		}
		size -= length;
		source += length;
	}
#undef H2M_PUT
	return count;
}

/* a glyph slot's character: 32..127, then the button icons U+E100.., then
Halo 2's medals */
static long h2m_glyph_character(long slot)
{
	return slot < 96 ? H2_MENU_FIRST_GLYPH + slot : slot < H2_MENU_GLYPHS ? 0xE100 + (slot - 96) :
		H2_MENU_FIRST_MEDAL_CHARACTER + (slot - H2_MENU_GLYPHS);
}

static struct h2_menu_file_glyph *h2m_glyph_slot(struct h2_menu_file_font *font, long slot)
{
	return slot < H2_MENU_GLYPHS ? &font->glyphs[slot] : &font->medals[slot - H2_MENU_GLYPHS];
}

/* (h2_menu.h) a button icon's top at the font's ascent and its foot a
seventh of the ascent below the baseline, as Halo 2's own icons sit in
its smallest menu font (conduit-9: 22x25 icons, ascent 22); an icon
already inside that is drawn its own size, never bigger */
real h2_menu_icon_fit(short ascent, real height)
{
	real most = (real)ascent * 8.0f / 7.0f;

	if (ascent <= 0 || height <= most)
		return 1.0f;
	return most / height;
}

/* a font's glyphs (characters 32..127, the button icons; the report's font,
conduit-13, Halo 2's medals) made a page (a bitmap tag of the level) and
kept in font: FALSE if not */
H2_ALIGN static boolean h2m_font_make(struct build *build, char const *directory, short custom_font,
	struct h2_menu_file_font *font)
{
	char name[64], path[1200];
	FILE *file;
	unsigned char *data = NULL;
	long size = 0, c, x = 1, y = 1, row = 0, page_height, slots;
	unsigned char *page, *out;

	memset(font, 0, sizeof(*font));
	if (!h2m_font_file(directory, custom_font, name, sizeof(name)))
		return FALSE;
	snprintf(path, sizeof(path), "%s/%s", directory, name);
	if (!(file = fopen(path, "rb")))
		return FALSE;
	if (fseek(file, 0, SEEK_END) == 0 && (size = ftell(file)) > H2M_FONT_GLYPHS && size < 64L * 1024 * 1024 &&
		fseek(file, 0, SEEK_SET) == 0 && (data = malloc((size_t)size)) != NULL &&
		fread(data, 1, (size_t)size, file) != (size_t)size)
	{
		free(data);
		data = NULL;
	}
	fclose(file);
	if (!data)
		return FALSE;
	snprintf(font->name, sizeof(font->name), "%s", name);
	font->custom_font = custom_font;
	font->ascent = read16(data + H2M_FONT_HEADER + 4);
	font->descent = read16(data + H2M_FONT_HEADER + 6);
	font->leading = read16(data + H2M_FONT_HEADER + 8);
	slots = H2_MENU_GLYPHS + (strcmp(name, "conduit-13") ? 0 : H2_MENU_MEDAL_GLYPHS);
	/* (placed on the page in rows: where each goes, then the page's height) */
	for (c = 0; c < slots; c++)
	{
		struct h2_menu_file_glyph *glyph = h2m_glyph_slot(font, c);
		unsigned long index = read32(data + H2M_FONT_INDEX + 4 * h2m_glyph_character(c));
		unsigned char const *g = index < (unsigned long)(size - H2M_FONT_GLYPHS) / 16 ? data + H2M_FONT_GLYPHS + 16 * index : NULL;
		long w = g ? read16(g + 4) : 0, h = g ? read16(g + 6) : 0;

		if (!g || w < 0 || h < 0 || w > 256 || h > 256)
			continue;
		glyph->advance = read16(g);
		glyph->origin_x = (short)read16(g + 8);
		/* (the Xbox's files: the retail game's Conduit words
		are wider than their glyphs' advances by the sum of the glyphs' x
		origins - measured on native 640x480 captures, three strings of
		Conduit 12 and 13 within a pixel; its Handel Gothic headers are not -:
		a Conduit glyph steps on by its origin too) */
		if (h2_map_source_layout(build->cache)->menu_units >= 2 && !strncmp(name, "conduit", 7) && glyph->origin_x > 0)
			glyph->advance = (short)(glyph->advance + glyph->origin_x);
		glyph->origin_y = (short)read16(g + 10);
		/* (a button icon bigger than the letters: stepped on by the size
		it is drawn at, h2_menu_icon_fit - the lines measured as drawn) */
		if (c >= H2_MENU_FIRST_ICON - H2_MENU_FIRST_GLYPH && c < H2_MENU_GLYPHS)
		{
			real fit = h2_menu_icon_fit(font->ascent, (real)h);

			glyph->advance = (short)((real)glyph->advance * fit + (glyph->advance < 0 ? -0.5f : 0.5f));
			glyph->origin_x = (short)((real)glyph->origin_x * fit + (glyph->origin_x < 0 ? -0.5f : 0.5f));
		}
		glyph->width = (unsigned short)w;
		glyph->height = (unsigned short)h;
		if (x + w + 1 > H2M_FONT_PAGE_WIDTH)
		{
			x = 1;
			y += row + 1;
			row = 0;
		}
		glyph->x = (unsigned short)x;
		glyph->y = (unsigned short)y;
		x += w + 1;
		row = h > row ? h : row;
	}
	for (page_height = 1; page_height < y + row + 1; page_height *= 2)
		;
	page = calloc((size_t)H2M_FONT_PAGE_WIDTH * page_height * 4, 1);
	out = malloc((size_t)H2M_FONT_PAGE_WIDTH * page_height * 4);
	if (!page || !out || page_height > 2048)
	{
		free(page);
		free(out);
		free(data);
		return FALSE;
	}
	for (c = 0; c < slots; c++)
	{
		struct h2_menu_file_glyph const *glyph = h2m_glyph_slot(font, c);
		unsigned long index = read32(data + H2M_FONT_INDEX + 4 * h2m_glyph_character(c));
		unsigned char const *g;
		unsigned long pixels_size, offset;
		long count = (long)glyph->width * glyph->height, k;
		unsigned short *texels;

		if (!count || index >= (unsigned long)(size - H2M_FONT_GLYPHS) / 16)
			continue;
		g = data + H2M_FONT_GLYPHS + 16 * index;
		pixels_size = (unsigned short)read16(g + 2);
		offset = read32(g + 12);
		if (offset > (unsigned long)size || pixels_size > (unsigned long)size - offset || !(texels = calloc((size_t)count, 2)))
			continue;
		h2m_font_decode(data + offset, (long)pixels_size, texels, count);
		for (k = 0; k < count; k++)
		{
			unsigned char *p = page + 4 * ((glyph->y + k / glyph->width) * H2M_FONT_PAGE_WIDTH + glyph->x + k % glyph->width);
			unsigned short v = texels[k];

			p[0] = (unsigned char)((v & 0xF) * 17);
			p[1] = (unsigned char)(((v >> 4) & 0xF) * 17);
			p[2] = (unsigned char)(((v >> 8) & 0xF) * 17);
			p[3] = (unsigned char)(((v >> 12) & 0xF) * 17);
		}
		free(texels);
	}
	free(data);
	if (h2m.at_load)
		memcpy(out, page, (size_t)H2M_FONT_PAGE_WIDTH * page_height * 4);
	else
		swizzle_into(out, page, H2M_FONT_PAGE_WIDTH, (unsigned long)page_height, 4);
	snprintf(font->tag, sizeof(font->tag), "h2\\menu\\font %s", name);
	h2m_art_add(font->tag, page, H2M_FONT_PAGE_WIDTH, (unsigned long)page_height);
	free(page);
	font->page_width = H2M_FONT_PAGE_WIDTH;
	font->page_height = (unsigned short)page_height;
	return h2m_hand_over(build, bitmap_made(build, font->tag, H2M_FONT_PAGE_WIDTH, (unsigned short)page_height, 11, 0, 0, out,
		(unsigned long)H2M_FONT_PAGE_WIDTH * page_height * 4)) != NONE;
}

#pragma pop_macro("fopen")

/* the menu file's font for a Halo 2 font (made the first time): its index,
0xFF none */
H2_ALIGN static unsigned char h2m_font(struct build *build, struct h2_menu_file *menu, char const *directory, short custom_font)
{
	long i;

	for (i = 0; i < menu->font_count; i++)
	{
		if (menu->fonts[i].custom_font == custom_font)
			return (unsigned char)i;
	}
	if (!directory || menu->font_count >= H2_MENU_MAXIMUM_FONTS ||
		!h2m_font_make(build, directory, custom_font, &menu->fonts[menu->font_count]))
	{
		return 0xFF;
	}
	platform_log("h2 menu: font %d: %s (ascent %d, descent %d, page %dx%d)", custom_font, menu->fonts[menu->font_count].name,
		menu->fonts[menu->font_count].ascent, menu->fonts[menu->font_count].descent, menu->fonts[menu->font_count].page_width,
		menu->fonts[menu->font_count].page_height);
	return (unsigned char)menu->font_count++;
}

/* ---- words */

/* a string list's English strings: the first's index in the language pack
and their count (MCC) */
H2_ALIGN static void h2m_string_list(struct h2_cache *cache, long unic, long *first, long *count)
{
	struct h2_cache_tag list;
	unsigned char const *p;

	*first = *count = 0;
	if (unic != NONE && h2_cache_tag_get(cache, unic, &list) && list.group_tag == 'unic' &&
		(p = h2_cache_at(cache, list.address + H2M_UNIC_LANGUAGES, 4)) != NULL)
	{
		*first = (unsigned short)read16(p);
		*count = (unsigned short)read16(p + 2);
	}
}

/* the words of a string list's string, by its string id or (id NULL) by
its string id's name: FALSE if it has none */
H2_ALIGN static boolean h2m_words(struct h2_cache *cache, long first, long count, unsigned long string_id, char const *id,
	char *out, long out_size)
{
	long k;

	out[0] = 0;
	for (k = 0; k < count; k++)
	{
		unsigned long found = 0;
		char words[H2_MENU_DESCRIPTION], name[96];

		if (!h2_cache_localized_string(cache, 0, first + k, &found, words, sizeof(words)))
			continue;
		if (id ? (h2_cache_string(cache, found, name, sizeof(name)) && !strcmp(name, id)) : found == string_id)
		{
			snprintf(out, (size_t)out_size, "%s", words);
			return TRUE;
		}
	}
	return FALSE;
}

/* ---- widgets */

H2_ALIGN static void h2m_bitmaps(struct build *build, struct h2_menu_file *menu, unsigned long blocks, long count, unsigned char owner)
{
	struct h2_cache *cache = build->cache;
	long k;

	for (k = 0; k < count && menu->bitmap_count < H2_MENU_MAXIMUM_BITMAPS; k++)
	{
		unsigned char const *b = h2_cache_at(cache, blocks + H2M_BITMAP_SIZE * k, H2M_BITMAP_SIZE);
		struct h2_menu_file_bitmap *bitmap = &menu->bitmaps[menu->bitmap_count];
		long tag;

		if (!b)
			continue;
		memset(bitmap, 0, sizeof(*bitmap));
		tag = h2_cache_reference(cache, blocks + H2M_BITMAP_SIZE * k + 0x18);
		bitmap->owner = owner;
		bitmap->flags = read32(b);
		bitmap->blend = (unsigned char)read16(b + 8);
		bitmap->frame = read16(b + 0xA);
		bitmap->x = read16(b + 0xC);
		bitmap->y = read16(b + 0xE);
		bitmap->wraps[0] = readf(b + 0x10);
		bitmap->wraps[1] = readf(b + 0x14);
		bitmap->bias = read16(b + 0x20);
		bitmap->animation = read16(b + 4);
		bitmap->scale[0] = readf(b + 0x30);
		bitmap->scale[1] = readf(b + 0x34);
		if (tag == NONE || h2m_image(build, tag, bitmap->frame, bitmap->tag, sizeof(bitmap->tag), &bitmap->width, &bitmap->height,
				&bitmap->canvas_width, &bitmap->canvas_height) == NONE)
		{
			bitmap->tag[0] = 0;
		}
		/* (an item's image for the items not focused: its next one - the
		"swap on relative list position" flag, bit 1) */
		if ((owner & H2_MENU_OWNER_SKIN) && (bitmap->flags & 2) && tag != NONE)
		{
			unsigned short w, h, cw, ch;

			if (h2m_image(build, tag, (short)(bitmap->frame + 1), bitmap->tag_other, sizeof(bitmap->tag_other), &w, &h, &cw, &ch) == NONE)
				bitmap->tag_other[0] = 0;
		}
		if (bitmap->tag[0] && getenv("HALO_H2_DEBUG"))
			platform_log("h2 menu: bitmap %d %s frame %d at %d %d, %dx%d of %dx%d, scale %.3f, blend %d, bias %d, animation %d", owner, bitmap->tag,
				bitmap->frame, bitmap->x, bitmap->y, bitmap->width, bitmap->height, bitmap->canvas_width, bitmap->canvas_height,
				bitmap->scale[0], bitmap->blend, bitmap->bias, bitmap->animation);
		if (bitmap->tag[0])
			menu->bitmap_count++;
		/* (a player list skin's lobby bar - the pregame lobby's
		item_background, Halo 2's nameplates -: its seven images, each a bitmap
		of its own in its place, frame its image; a row draws its player's,
		h2_menu_lobby_contents, h2_nameplate.c) */
		if (bitmap->tag[0] && (owner & H2_MENU_OWNER_SKIN) && !bitmap->frame && strstr(bitmap->tag, "pregame_lobby_item_background"))
		{
			short image;

			for (image = 1; image < H2_MENU_NAMEPLATES && menu->bitmap_count < H2_MENU_MAXIMUM_BITMAPS; image++)
			{
				struct h2_menu_file_bitmap *other = &menu->bitmaps[menu->bitmap_count];

				*other = *bitmap;
				other->frame = image;
				other->flags &= ~2UL;
				other->tag_other[0] = 0;
				if (h2m_image(build, tag, image, other->tag, sizeof(other->tag), &other->width, &other->height,
						&other->canvas_width, &other->canvas_height) == NONE)
				{
					break;
				}
				menu->bitmap_count++;
			}
		}
		/* (the lobby's game type icon: every type's image - the block gives
		Slayer's, the first -, each a bitmap of its own in its place; the
		menu draws the one its game is, h2_menu_draw_bitmaps; and the
		network browser's card's, its focused game's) */
		if (bitmap->tag[0] && (owner == H2_MENU_SCREEN_LOBBY || owner == H2_MENU_SCREEN_SQUAD_BROWSER) && strstr(bitmap->tag, "mp_games2"))
		{
			short image;

			for (image = 0; image < H2_MENU_GAME_ICONS && menu->bitmap_count < H2_MENU_MAXIMUM_BITMAPS; image++)
			{
				struct h2_menu_file_bitmap *other = &menu->bitmaps[menu->bitmap_count];

				if (image == bitmap->frame)
					continue;
				*other = *bitmap;
				other->frame = image;
				if (h2m_image(build, tag, image, other->tag, sizeof(other->tag), &other->width, &other->height,
						&other->canvas_width, &other->canvas_height) == NONE)
				{
					break;
				}
				menu->bitmap_count++;
			}
		}
		/* (the co-op sign-in's controller picture, one a quarter: every
		image of it - none connected, a controller, the first Xbox controller -,
		the others marked (unused 1); the menu draws the one its quarter's
		controller is, h2_menu_signin_draw_icons) */
		if (bitmap->tag[0] && owner == H2_MENU_SCREEN_SIGNIN && strstr(bitmap->tag, "controller_signin"))
		{
			short image;

			for (image = 0; image < 3 && menu->bitmap_count < H2_MENU_MAXIMUM_BITMAPS; image++)
			{
				struct h2_menu_file_bitmap *other = &menu->bitmaps[menu->bitmap_count];

				if (image == bitmap->frame)
					continue;
				*other = *bitmap;
				other->frame = image;
				other->unused = 1;
				if (h2m_image(build, tag, image, other->tag, sizeof(other->tag), &other->width, &other->height,
						&other->canvas_width, &other->canvas_height) == NONE)
				{
					break;
				}
				menu->bitmap_count++;
			}
		}
	}
}

/* text blocks: a screen's its string list's words (first, count), the one
whose string id is a description's ("..._description") the focused
item's description; a skin's the item's words */
/* (a screen of many panes: a text's own string its words, never the
focused item's description's place) */
static boolean h2m_pane_literal;

H2_ALIGN static void h2m_texts(struct build *build, struct h2_menu_file *menu, char const *fonts, unsigned long blocks, long count,
	unsigned char owner, long first, long strings)
{
	struct h2_cache *cache = build->cache;
	long k, j;

	for (k = 0; k < count && menu->text_count < H2_MENU_MAXIMUM_TEXTS; k++)
	{
		unsigned char const *b = h2_cache_at(cache, blocks + H2M_TEXT_SIZE * k, H2M_TEXT_SIZE);
		struct h2_menu_file_text *text = &menu->texts[menu->text_count];
		unsigned long string_id;
		char name[96];

		if (!b)
			continue;
		memset(text, 0, sizeof(*text));
		text->owner = owner;
		text->flags = read32(b);
		text->custom_font = read16(b + 0xA);
		for (j = 0; j < 4; j++)
		{
			text->color[j] = readf(b + 0xC + 4 * j);
			text->bounds[j] = read16(b + 0x1C + 2 * j);
		}
		string_id = read32(b + 0x24);
		text->bias = read16(b + 0x28);
		text->animation = read16(b + 4);
		if (!(owner & H2_MENU_OWNER_SKIN))
		{
			size_t n;

			/* (none: left out - but the campaign pause's, its objectives'
			place, kept empty) */
			/* (the map select's variant tab - its text has no string id,
			Halo 2's code fills it -: the list's "default map" header, the
			tab's word for the game's own variant, the one this menu starts) */
			if (!string_id && owner == H2_MENU_SCREEN_MAP_SELECT)
			{
				if (!h2m_words(cache, first, strings, 0, "mp_base_map_select_default_map_header", text->words, sizeof(text->words)))
					continue;
				text->font = h2m_font(build, menu, fonts, text->custom_font);
				menu->text_count++;
				continue;
			}
			if (!string_id && owner != H2_MENU_SCREEN_SP_PAUSE && owner != H2_MENU_SCREEN_KEYBOARD && owner != H2_MENU_SCREEN_ERROR &&
				owner != H2_MENU_SCREEN_CONFIRM)
			{
				continue;
			}
			name[0] = 0;
			h2_cache_string(cache, string_id, name, sizeof(name));
			n = strlen(name);
			/* (the focused item's description: "..._description", or a
			dialog's "..._help") */
			text->description = !h2m_pane_literal &&
				((n > 12 && !strcmp(name + n - 12, "_description")) || (n > 5 && !strcmp(name + n - 5, "_help")));
			/* (the SUBTITLES popup's "subtitle_description" is
			its own words - "Automatically display subtitles when needed or
			force them on or off." -, its subheader as the other popups'
			"subheader": its items have none of their own) */
			if (owner == H2_MENU_SCREEN_SUBTITLES && !strcmp(name, "subtitle_description"))
				text->description = FALSE;
			/* (the map select's "no maps found" text, the level select's "not
			yet unlocked": the slot under the picture where the focused map's
			or level's description goes) */
			if ((owner == H2_MENU_SCREEN_MAP_SELECT && !strcmp(name, "mp_map_select_no_maps_found")) ||
				(owner == H2_MENU_SCREEN_LEVELS && !strcmp(name, "solo_level_select_unavailable")))
			{
				text->description = TRUE;
			}
			/* (the co-op sign-in's: each kept under its string id's name -
			"player2_profile_name", "press_a_to_join" -, the words h2_menu.c's
			sign-in puts in that place for the controller it is of) */
			if (owner == H2_MENU_SCREEN_SIGNIN)
			{
				text->description = FALSE;
				snprintf(text->words, sizeof(text->words), "%s", name);
			}
			else
			if (string_id && !text->description && !h2m_words(cache, first, strings, string_id, NULL, text->words, sizeof(text->words)))
				continue;
		}
		text->font = h2m_font(build, menu, fonts, text->custom_font);
		if (getenv("HALO_H2_DEBUG") && atoi(getenv("HALO_H2_DEBUG")) >= 2)
		{
			platform_log("h2 menu: owner %d text %ld: flags %lx font %d/%d bounds %d %d %d %d animation %d %s\"%s\"", owner, k, text->flags,
				text->custom_font, text->font, text->bounds[0], text->bounds[1], text->bounds[2], text->bounds[3], text->animation,
				text->description ? "(description) " : "", text->words);
		}
		menu->text_count++;
	}
}

/* the shared UI globals' element animations (wigl 0x120, 0x2C each: flags,
the transition in's period 4 and keyframes 8, the transition out's 0x10
and 0x14; a keyframe 0x14: alpha 4, x 8, y 0xC, z 0x10) - the screens'
texts, bitmaps and lists name them by index - and the
projection plane's distance (wigl 0x64), into the menu */
H2_ALIGN static void h2m_motions(struct build *build, struct h2_menu_file *menu)
{
	struct h2_cache *cache = build->cache;
	struct h2_cache_tag globals;
	unsigned long motions;
	long wigl = NONE, count, k;

	for (k = 0; k < h2_cache_tag_count(cache) && wigl == NONE; k++)
	{
		struct h2_cache_tag c;

		if (h2_cache_tag_get(cache, k, &c) && c.group_tag == 'wigl')
			wigl = k;
	}
	if (wigl == NONE || !h2_cache_tag_get(cache, wigl, &globals))
		return;
	{
		unsigned char const *p = h2_cache_at(cache, globals.address + H2M_WIGL_PROJECTION, 4);

		menu->projection = p ? readf(p) : 0.0f;
	}
	/* (the tint laid over the view behind a screen: wigl 0x6C, alpha, red,
	green, blue - Kirk's Halo 2 decompilation, window_channels.h's
	s_ui_globals_definition tint, which c_window_channel::render fills
	behind a screen as strong as the screen has faded in) */
	{
		unsigned char const *p = h2_cache_at(cache, globals.address + H2M_WIGL_TINT, 16);
		int c;

		for (c = 0; c < 4; c++)
			menu->tint[c] = p ? readf(p + 4 * c) : 0.0f;
		platform_log("h2 menu: the screens' tint %.3f (alpha) %.3f %.3f %.3f (%s)", menu->tint[0], menu->tint[1], menu->tint[2],
			menu->tint[3], h2_cache_tag_name(cache, wigl));
	}
	if (!h2_cache_block(cache, globals.address + H2M_WIGL_MOTIONS, H2M_MOTION_SIZE, &count, &motions))
		return;
	for (k = 0; k < count && menu->motion_count < H2_MENU_MAXIMUM_MOTIONS; k++)
	{
		struct h2_menu_file_motion *motion = &menu->motions[menu->motion_count++];
		unsigned long base = motions + H2M_MOTION_SIZE * (unsigned long)k;
		int which;

		memset(motion, 0, sizeof(*motion));
		for (which = 0; which < 2; which++)
		{
			struct h2_menu_file_motion_keys *keys = which ? &motion->out : &motion->in;
			unsigned long at = base + (which ? 0x10 : 4);
			unsigned char const *a = h2_cache_at(cache, at, 4);
			unsigned long keyframes;
			long frames, f;

			if (!a || !h2_cache_block(cache, at + 4, H2M_KEYFRAME_SIZE, &frames, &keyframes) || frames < 1)
				continue;
			keys->period = (long)read32(a);
			for (f = 0; f < frames && f < H2_MENU_MOTION_KEYFRAMES; f++)
			{
				unsigned char const *q = h2_cache_at(cache, keyframes + H2M_KEYFRAME_SIZE * (unsigned long)f, H2M_KEYFRAME_SIZE);

				if (!q)
					break;
				keys->alpha[f] = readf(q + 4);
				keys->x[f] = readf(q + 8);
				keys->y[f] = readf(q + 0xC);
				keys->z[f] = readf(q + 0x10);
				keys->count = (short)(f + 1);
			}
		}
	}
	platform_log("h2 menu: %ld element animations, projection plane %.0f", menu->motion_count, menu->projection);
}

/* a list skin (the shared UI globals' skins, wigl 0x138, by index) into the
menu, once: its index among the file's (NONE: none) */
H2_ALIGN static long h2m_skin_tag(struct build *build, struct h2_menu_file *menu, char const *fonts, long skin);

H2_ALIGN static long h2m_skin(struct build *build, struct h2_menu_file *menu, char const *fonts, short index)
{
	struct h2_cache *cache = build->cache;
	long wigl = NONE, skin = NONE, skin_count, k;
	struct h2_cache_tag globals;
	unsigned long skins;

	for (k = 0; k < h2_cache_tag_count(cache) && wigl == NONE; k++)
	{
		struct h2_cache_tag c;

		if (h2_cache_tag_get(cache, k, &c) && c.group_tag == 'wigl')
			wigl = k;
	}
	if (wigl != NONE && h2_cache_tag_get(cache, wigl, &globals) &&
		h2_cache_block(cache, globals.address + H2M_WIGL_SKINS, 8, &skin_count, &skins) && index >= 0 && index < skin_count)
	{
		skin = h2_cache_reference(cache, skins + 8 * index);
	}
	return h2m_skin_tag(build, menu, fonts, skin);
}

/* a skin - a list's or a player list's - into the menu, once, by its tag:
its index among the file's (NONE: none) */
H2_ALIGN static long h2m_skin_tag(struct build *build, struct h2_menu_file *menu, char const *fonts, long skin)
{
	struct h2_cache *cache = build->cache;
	long count, k, first_text = menu->text_count, first_bitmap = menu->bitmap_count;
	struct h2_cache_tag skin_tag;
	unsigned long blocks, animations;
	struct h2_menu_file_skin *made;

	if (skin == NONE || !h2_cache_tag_get(cache, skin, &skin_tag) || skin_tag.group_tag != 'skin')
		return NONE;
	for (k = 0; k < menu->skin_count; k++)
	{
		if (!strcmp(menu->skins[k].name, h2_cache_tag_name(cache, skin)))
			return k;
	}
	if (menu->skin_count >= H2_MENU_MAXIMUM_SKINS)
		return NONE;
	made = &menu->skins[menu->skin_count];
	memset(made, 0, sizeof(*made));
	snprintf(made->name, sizeof(made->name), "%s", h2_cache_tag_name(cache, skin));
	if (h2_cache_block(cache, skin_tag.address + H2M_SKIN_BITMAPS, H2M_BITMAP_SIZE, &count, &blocks))
		h2m_bitmaps(build, menu, blocks, count, (unsigned char)(H2_MENU_OWNER_SKIN | menu->skin_count));
	if (h2_cache_block(cache, skin_tag.address + H2M_SKIN_TEXTS, H2M_TEXT_SIZE, &count, &blocks))
		h2m_texts(build, menu, fonts, blocks, count, (unsigned char)(H2_MENU_OWNER_SKIN | menu->skin_count), 0, 0);
	/* (an item's height: its texts' bounds') */
	for (k = first_text; k < menu->text_count; k++)
	{
		short height = (short)abs(menu->texts[k].bounds[0] - menu->texts[k].bounds[2]);

		made->item_height = height > made->item_height ? height : made->item_height;
	}
	/* (the Xbox's files: an item's height as the retail game
	spaces its lists - measured on native 640x480 captures: 22 pixels the
	default skin's, 26 the setting lists', 28 the main menu's and
	APPEARANCE's -: the span of the skin's words' bounds and its item
	background, its bitmap of the lowest bias, together) */
	if (h2_map_source_layout(cache)->menu_units >= 2 && menu->text_count > first_text)
	{
		short low = 32767, high = -32768, bias = 32767;

		for (k = first_text; k < menu->text_count; k++)
		{
			low = MIN(low, MIN(menu->texts[k].bounds[0], menu->texts[k].bounds[2]));
			high = MAX(high, MAX(menu->texts[k].bounds[0], menu->texts[k].bounds[2]));
		}
		for (k = first_bitmap; k < menu->bitmap_count; k++)
			bias = MIN(bias, menu->bitmaps[k].bias);
		for (k = first_bitmap; k < menu->bitmap_count; k++)
		{
			if (menu->bitmaps[k].bias == bias && menu->bitmaps[k].tag[0])
			{
				low = MIN(low, menu->bitmaps[k].y);
				high = MAX(high, (short)(menu->bitmaps[k].y + menu->bitmaps[k].height));
			}
		}
		if (high - low > made->item_height && high - low < 2 * made->item_height + 16)
			made->item_height = (short)(high - low);
	}
	/* (MCC's files: a row as tall as everything in it - its words' bounds
	and every bitmap but those flagged out of the list's sizing (flags bit
	0) -, as Halo 2 stacks a list's rows: list_layout_items steps down by
	widget_get_child_bounds, each skin bitmap standing up from the row's
	point, widget_group_build_children. The words alone left APPEARANCE's
	and the setting lists' rows shorter than their own backgrounds, so they
	ran into each other. The game browsers' rows, laid out by h2_menu.c's
	browser code, keep theirs) */
	else if (h2_map_source_layout(cache)->menu_units < 2 && menu->text_count > first_text && !strstr(made->name, "game_browser"))
	{
		short low = 32767, high = -32768;

		for (k = first_text; k < menu->text_count; k++)
		{
			low = MIN(low, MIN(menu->texts[k].bounds[0], menu->texts[k].bounds[2]));
			high = MAX(high, MAX(menu->texts[k].bounds[0], menu->texts[k].bounds[2]));
		}
		for (k = first_bitmap; k < menu->bitmap_count; k++)
		{
			struct h2_menu_file_bitmap const *b = &menu->bitmaps[k];

			if (b->tag[0] && !(b->flags & 1) && b->y != 9999)
			{
				low = MIN(low, b->y);
				high = MAX(high, (short)(b->y + b->height));
			}
		}
		if (high - low > made->item_height)
			made->item_height = (short)(high - low);
	}
	/* (its scroll arrows: the arrows bitmap's first image up, its second
	down - or the first again -, at the up and down offsets) */
	{
		long arrows = h2_cache_reference(cache, skin_tag.address + H2M_SKIN_ARROWS);
		int a;

		for (a = 0; a < 2; a++)
		{
			unsigned char const *o = h2_cache_at(cache, skin_tag.address + (a ? H2M_SKIN_DOWN_ARROW : H2M_SKIN_UP_ARROW), 4);
			struct h2_menu_file_bitmap *bitmap = &menu->bitmaps[menu->bitmap_count];

			made->arrows[a] = NONE;
			if (arrows == NONE || !o || menu->bitmap_count >= H2_MENU_MAXIMUM_BITMAPS)
				continue;
			memset(bitmap, 0, sizeof(*bitmap));
			bitmap->owner = H2_MENU_OWNER_NONE;
			bitmap->animation = NONE;
			bitmap->frame = (short)a;
			if (h2m_image(build, arrows, bitmap->frame, bitmap->tag, sizeof(bitmap->tag), &bitmap->width, &bitmap->height,
				&bitmap->canvas_width, &bitmap->canvas_height) == NONE)
			{
				bitmap->frame = 0;
				if (h2m_image(build, arrows, 0, bitmap->tag, sizeof(bitmap->tag), &bitmap->width, &bitmap->height,
					&bitmap->canvas_width, &bitmap->canvas_height) == NONE)
				{
					continue;
				}
			}
			made->arrow_offsets[a][0] = read16(o);
			made->arrow_offsets[a][1] = read16(o + 2);
			made->arrows[a] = (short)menu->bitmap_count++;
		}
	}
	if (h2_cache_block(cache, skin_tag.address + H2M_SKIN_ANIMATIONS, H2M_ANIMATION_SIZE, &count, &animations))
	{
		for (k = 0; k < count && made->animation_count < H2_MENU_MAXIMUM_ANIMATIONS; k++)
		{
			unsigned char const *a = h2_cache_at(cache, animations + H2M_ANIMATION_SIZE * k, H2M_ANIMATION_SIZE);
			long frames;
			unsigned long keyframes;
			struct h2_menu_file_animation *animation = &made->animations[made->animation_count++];

			animation->alpha[0] = animation->alpha[1] = 1.0f;
			if (!a)
				continue;
			animation->period = (long)read32(a + 4);
			if (h2_cache_block(cache, animations + H2M_ANIMATION_SIZE * k + 8, 0x14, &frames, &keyframes) && frames > 0)
			{
				unsigned char const *f0 = h2_cache_at(cache, keyframes + 4, 0x10);
				unsigned char const *f1 = h2_cache_at(cache, keyframes + 0x14 * (unsigned long)(frames - 1) + 4, 0x10);

				if (f0)
					animation->alpha[0] = readf(f0), animation->x[0] = readf(f0 + 4), animation->y[0] = readf(f0 + 8);
				if (f1)
					animation->alpha[1] = readf(f1), animation->x[1] = readf(f1 + 4), animation->y[1] = readf(f1 + 8);
				platform_log("h2 menu: list skin %s animation %ld: %ld ms, %ld keyframes, alpha %.2f..%.2f, x %.1f..%.1f, y %.1f..%.1f",
					made->name, k, animation->period, frames, animation->alpha[0], animation->alpha[1], animation->x[0], animation->x[1],
					animation->y[0], animation->y[1]);
			}
		}
	}
	platform_log("h2 menu: list skin %s: item height %d, %d animations", made->name, made->item_height, made->animation_count);
	return menu->skin_count++;
}

/* the items a screen lists (Halo 2's code fills its lists, not its tags):
their string ids' names in its string list, and their descriptions' */
static struct
{
	short screen;
	char const *id;
	char const *description;
} const h2m_items[] =
{
	/* (the PC's main menu: no sign out, a quit) */
	/* (the pauses: Halo 2's items this engine does; B or Start resumes) */
	{ H2_MENU_SCREEN_MP_PAUSE, "leave_game", NULL },
	{ H2_MENU_SCREEN_MP_PAUSE, "settings", NULL },
	{ H2_MENU_SCREEN_MP_PAUSE, "change_teams", NULL },
	{ H2_MENU_SCREEN_SP_PAUSE, "continue", NULL },
	{ H2_MENU_SCREEN_SP_PAUSE, "revert_to_last_save", NULL },
	{ H2_MENU_SCREEN_SP_PAUSE, "restart_level", NULL },
	{ H2_MENU_SCREEN_SP_PAUSE, "controller_settings", NULL },
	{ H2_MENU_SCREEN_SP_PAUSE, "save_and_quit", NULL },
	/* (the lobby: its tabs, then the words h2_menu.c's lobby shows) */
	{ H2_MENU_SCREEN_LOBBY, "start_game", NULL },
	{ H2_MENU_SCREEN_LOBBY, "game_setup", NULL },
	{ H2_MENU_SCREEN_LOBBY, "game_start_when_you_get_off_your_ass", NULL },
	{ H2_MENU_SCREEN_LOBBY, "not_squad_leader", NULL },
	{ H2_MENU_SCREEN_LOBBY, "players_needed", NULL },
	{ H2_MENU_SCREEN_LOBBY, "game_start_countdown_in_progress", NULL },
	{ H2_MENU_SCREEN_LOBBY, "game_start_countdown_in_progress_not_leader", NULL },
	{ H2_MENU_SCREEN_LOBBY, "open", NULL },
	{ H2_MENU_SCREEN_LOBBY, "gametype_options_format", NULL },
	{ H2_MENU_SCREEN_LOBBY, "party_leader", NULL },
	{ H2_MENU_SCREEN_LOBBY, "button_key_squad_leader_teams_disabled", NULL },
	{ H2_MENU_SCREEN_LOBBY, "button_key_peon_teams_disabled", NULL },
	{ H2_MENU_SCREEN_LOBBY, "button_key_countdown_in_progress", NULL },
	{ H2_MENU_SCREEN_LOBBY, "button_key_countdown_in_progress_cancel", NULL },
	{ H2_MENU_SCREEN_CAMPAIGN_OPTIONS, "resume_solo_campaign", "resume_solo_help" },
	{ H2_MENU_SCREEN_CAMPAIGN_OPTIONS, "solo", "solo_help" },
	{ H2_MENU_SCREEN_CAMPAIGN_OPTIONS, "restart_solo_campaign", "restart_solo_help" },
	{ H2_MENU_SCREEN_CAMPAIGN_OPTIONS, "coop", "coop_help" },
	/* (the co-op sign-in: the words h2_menu.c's sign-in shows in a controller's quarter) */
	{ H2_MENU_SCREEN_SIGNIN, "press_a_to_join", NULL },
	{ H2_MENU_SCREEN_SIGNIN, "press_a_to_continue", NULL },
	{ H2_MENU_SCREEN_SIGNIN, "insert_controller", NULL },
	{ H2_MENU_SCREEN_SIGNIN, "profile_name_heading", NULL },
	{ H2_MENU_SCREEN_SIGNIN, "gamertag_heading", NULL },
	{ H2_MENU_SCREEN_SIGNIN, "guest", NULL },
	{ H2_MENU_SCREEN_SIGNIN, "not_signed_in", NULL },
	{ H2_MENU_SCREEN_MAIN, "campaign", NULL },
	{ H2_MENU_SCREEN_MAIN, "xbox_live", NULL },
	{ H2_MENU_SCREEN_MAIN, "splitscreen", NULL },
	{ H2_MENU_SCREEN_MAIN, "systemlink", NULL },
	{ H2_MENU_SCREEN_MAIN, "settings", NULL },
	{ H2_MENU_SCREEN_MAIN, "quit", NULL },
	{ H2_MENU_SCREEN_SETTINGS, "settings_player_profile", "settings_screen_edit_player_profile_description" },
	{ H2_MENU_SCREEN_SETTINGS, "settings_variant", "settings_screen_edit_game_variant_description" },
	{ H2_MENU_SCREEN_SETTINGS, "settings_playlist", "settings_screen_edit_playlist_description" },
	{ H2_MENU_SCREEN_SETTINGS, "settings_video", "settings_screen_video_description" },
	{ H2_MENU_SCREEN_SETTINGS, "settings_audio", "settings_screen_audio_description" },
	{ H2_MENU_SCREEN_SETTINGS, "settings_network", "settings_screen_network_description" },
	{ H2_MENU_SCREEN_SETTINGS, "settings_about", "settings_screen_about_description" },
	{ H2_MENU_SCREEN_DIFFICULTY, "easy", "easy_description" },
	{ H2_MENU_SCREEN_DIFFICULTY, "normal", "normal_description" },
	{ H2_MENU_SCREEN_DIFFICULTY, "heroic", "heroic_description" },
	{ H2_MENU_SCREEN_DIFFICULTY, "legendary", "legendary_description" },
	{ H2_MENU_SCREEN_PLAYER, "rename_profile", NULL },
	{ H2_MENU_SCREEN_PLAYER, "controller_settings", "controller_settings_description" },
	{ H2_MENU_SCREEN_PLAYER, "keyboard_menu_settings", "keyboard_menu_settings_description" },
	{ H2_MENU_SCREEN_PLAYER, "appearance_settings", "appearance_settings_description" },
	{ H2_MENU_SCREEN_PLAYER, "subtitles_settings", "subtitle_description" },
	{ H2_MENU_SCREEN_CONTROLLER, "look_sensitivity", "look_sensitivity_description" },
	{ H2_MENU_SCREEN_CONTROLLER, "invert_look", "invert_look_description" },
	{ H2_MENU_SCREEN_CONTROLLER, "vibration", "vibration_description" },
	{ H2_MENU_SCREEN_CONTROLLER, "thumbstick_settings", "thumbstick_settings_description" },
	{ H2_MENU_SCREEN_CONTROLLER, "button_settings", "button_settings_description" },
	{ H2_MENU_SCREEN_CONTROLLER, "restore_controller_defaults", NULL },
	{ H2_MENU_SCREEN_LOOK_SENSITIVITY, "look_sensitivity_1", NULL },
	{ H2_MENU_SCREEN_LOOK_SENSITIVITY, "look_sensitivity_2", NULL },
	{ H2_MENU_SCREEN_LOOK_SENSITIVITY, "look_sensitivity_3", NULL },
	{ H2_MENU_SCREEN_LOOK_SENSITIVITY, "look_sensitivity_4", NULL },
	{ H2_MENU_SCREEN_LOOK_SENSITIVITY, "look_sensitivity_5", NULL },
	{ H2_MENU_SCREEN_LOOK_SENSITIVITY, "look_sensitivity_6", NULL },
	{ H2_MENU_SCREEN_LOOK_SENSITIVITY, "look_sensitivity_7", NULL },
	{ H2_MENU_SCREEN_LOOK_SENSITIVITY, "look_sensitivity_8", NULL },
	{ H2_MENU_SCREEN_LOOK_SENSITIVITY, "look_sensitivity_9", NULL },
	{ H2_MENU_SCREEN_LOOK_SENSITIVITY, "look_sensitivity_10", NULL },
	{ H2_MENU_SCREEN_INVERT_LOOK, "enable", NULL },
	{ H2_MENU_SCREEN_INVERT_LOOK, "disable", NULL },
	{ H2_MENU_SCREEN_SUBTITLES, "default", NULL },
	{ H2_MENU_SCREEN_SUBTITLES, "on", NULL },
	{ H2_MENU_SCREEN_SUBTITLES, "off", NULL },
	{ H2_MENU_SCREEN_VIDEO, "resolution", NULL },
	{ H2_MENU_SCREEN_VIDEO, "aspect_ratio", NULL },
	{ H2_MENU_SCREEN_VIDEO, "display_mode", NULL },
	{ H2_MENU_SCREEN_VIDEO, "brightness_level", NULL },
	{ H2_MENU_SCREEN_VIDEO, "gamma_setting", NULL },
	{ H2_MENU_SCREEN_VIDEO, "anti_aliasing", NULL },
	{ H2_MENU_SCREEN_VIDEO, "resize_hud", NULL },
	{ H2_MENU_SCREEN_VIDEO, "level_of_detail", NULL },
	{ H2_MENU_SCREEN_VIDEO, "restore_video_defaults", NULL },
	{ H2_MENU_SCREEN_DISPLAY_MODE, "display_mode_full", NULL },
	{ H2_MENU_SCREEN_DISPLAY_MODE, "display_mode_window", NULL },
	{ H2_MENU_SCREEN_AUDIO, "volume", NULL },
	{ H2_MENU_SCREEN_AUDIO, "speaker_config", NULL },
	{ H2_MENU_SCREEN_AUDIO, "subtitles_settings", NULL },
	{ H2_MENU_SCREEN_AUDIO, "restore_audio_defaults", NULL },
	{ H2_MENU_SCREEN_VOLUME, "volume_0", NULL },
	{ H2_MENU_SCREEN_VOLUME, "volume_1", NULL },
	{ H2_MENU_SCREEN_VOLUME, "volume_2", NULL },
	{ H2_MENU_SCREEN_VOLUME, "volume_3", NULL },
	{ H2_MENU_SCREEN_VOLUME, "volume_4", NULL },
	{ H2_MENU_SCREEN_VOLUME, "volume_5", NULL },
	{ H2_MENU_SCREEN_VOLUME, "volume_6", NULL },
	{ H2_MENU_SCREEN_VOLUME, "volume_7", NULL },
	{ H2_MENU_SCREEN_VOLUME, "volume_8", NULL },
	{ H2_MENU_SCREEN_VOLUME, "volume_9", NULL },
	{ H2_MENU_SCREEN_VOLUME, "volume_10", NULL },
	{ H2_MENU_SCREEN_LIVE, "quickmatch", "quickmatch_help" },
	{ H2_MENU_SCREEN_LIVE, "optimatch", "optimatch_help" },
	{ H2_MENU_SCREEN_LIVE, "custom_game", "arranged_game" },
	{ H2_MENU_SCREEN_LIVE, "view_live_profile", "player_details" },
	{ H2_MENU_SCREEN_LIVE, "clan", "clan_details" },
	{ H2_MENU_SCREEN_GAME_SELECT, "slayer", "mp_game_select_slayer_description" },
	{ H2_MENU_SCREEN_GAME_SELECT, "koth", "mp_game_select_koth_description" },
	{ H2_MENU_SCREEN_GAME_SELECT, "oddball", "mp_game_select_oddball_description" },
	{ H2_MENU_SCREEN_GAME_SELECT, "juggernaut", "mp_game_select_juggernaut_description" },
	{ H2_MENU_SCREEN_GAME_SELECT, "ctf", "mp_game_select_ctf_description" },
	{ H2_MENU_SCREEN_GAME_SELECT, "assault", "mp_game_select_assault_description" },
	{ H2_MENU_SCREEN_GAME_SELECT, "territories", "mp_game_select_territories_description" },
	{ H2_MENU_SCREEN_VIBRATION, "on", NULL },
	{ H2_MENU_SCREEN_VIBRATION, "off", NULL },
	{ H2_MENU_SCREEN_THUMBSTICKS, "default", "default_description" },
	{ H2_MENU_SCREEN_THUMBSTICKS, "southpaw", "southpaw_description" },
	{ H2_MENU_SCREEN_THUMBSTICKS, "legacy", "legacy_description" },
	{ H2_MENU_SCREEN_THUMBSTICKS, "legacy_southpaw", "legacy_southpaw_description" },
	{ H2_MENU_SCREEN_BUTTONS, "default", "standard_help" },
	{ H2_MENU_SCREEN_BUTTONS, "south_paw", "southpaw_help" },
	{ H2_MENU_SCREEN_BUTTONS, "jumpy", "jumpy_help" },
	{ H2_MENU_SCREEN_BUTTONS, "boxer", "boxer_help" },
	{ H2_MENU_SCREEN_BUTTONS, "green_thumb", "greenthumb_help" },
	{ H2_MENU_SCREEN_RESTORE_CONTROLLER, "use_default_controller_settings", NULL },
	{ H2_MENU_SCREEN_RESTORE_CONTROLLER, "use_current_controller_settings", NULL },
	{ H2_MENU_SCREEN_BRIGHTNESS, "brightness_level_1", NULL },
	{ H2_MENU_SCREEN_BRIGHTNESS, "brightness_level_2", NULL },
	{ H2_MENU_SCREEN_BRIGHTNESS, "brightness_level_3", NULL },
	{ H2_MENU_SCREEN_BRIGHTNESS, "brightness_level_4", NULL },
	{ H2_MENU_SCREEN_BRIGHTNESS, "brightness_level_5", NULL },
	{ H2_MENU_SCREEN_BRIGHTNESS, "brightness_level_6", NULL },
	{ H2_MENU_SCREEN_BRIGHTNESS, "brightness_level_7", NULL },
	{ H2_MENU_SCREEN_BRIGHTNESS, "brightness_level_8", NULL },
	{ H2_MENU_SCREEN_BRIGHTNESS, "brightness_level_9", NULL },
	{ H2_MENU_SCREEN_BRIGHTNESS, "brightness_level_10", NULL },
	{ H2_MENU_SCREEN_HUD_SIZE, "resize_hud_large", NULL },
	{ H2_MENU_SCREEN_HUD_SIZE, "resize_hud_medium", NULL },
	{ H2_MENU_SCREEN_HUD_SIZE, "resize_hud_small", NULL },
	{ H2_MENU_SCREEN_RESTORE_VIDEO, "use_default_video_settings", NULL },
	{ H2_MENU_SCREEN_RESTORE_VIDEO, "use_current_video_settings", NULL },
	{ H2_MENU_SCREEN_RESTORE_AUDIO, "use_default_audio_settings", NULL },
	{ H2_MENU_SCREEN_RESTORE_AUDIO, "use_current_audio_settings", NULL },
};

/* the Xbox's own items, its files' alone - MCC's lists stay
as they were -, and its lists' order as the retail Xbox game shows them
(public captures of its menus; a screen of a pane an item
has its panes in this order): Edit Profile's Controls, Appearance, Voice
Output, Voice Masking, Online Status, Subtitles (Rename Profile, this
port's, after them); Controls' Thumbstick Layout, Button Layout, Look
Sensitivity, Look Inversion, Automatic Look Centering, Controller
Vibration; Button Layout's Default, Southpaw, Boxer, Green Thumb */
static struct
{
	short screen;
	char const *id, *description;
} const h2m_xbox_items[] =
{
	{ H2_MENU_SCREEN_PLAYER, "voice_output", "voice_through_tv_help" },
	{ H2_MENU_SCREEN_PLAYER, "voice_masking", "voice_mask_help" },
	{ H2_MENU_SCREEN_PLAYER, "xbox_live_settings", "xbox_live_settings_description" },
	{ H2_MENU_SCREEN_CONTROLLER, "auto_center", "autocenter_description" },
	{ H2_MENU_SCREEN_AUTO_CENTER, "enable", NULL },
	{ H2_MENU_SCREEN_AUTO_CENTER, "disable", NULL },
	/* (AVAILABLE GAMES' words - h2_menu.c makes its rows -) */
	{ H2_MENU_SCREEN_SQUAD_BROWSER, "create_new_game", NULL },
	{ H2_MENU_SCREEN_SQUAD_BROWSER, "unknown", NULL },
	{ H2_MENU_SCREEN_SQUAD_BROWSER, "idle_open", NULL },
	{ H2_MENU_SCREEN_SQUAD_BROWSER, "ingame_open", NULL },
	{ H2_MENU_SCREEN_SQUAD_BROWSER, "none_closed", NULL },
	{ H2_MENU_SCREEN_SQUAD_BROWSER, "slayer", NULL },
	{ H2_MENU_SCREEN_SQUAD_BROWSER, "koth", NULL },
	{ H2_MENU_SCREEN_SQUAD_BROWSER, "race", NULL },
	{ H2_MENU_SCREEN_SQUAD_BROWSER, "oddball", NULL },
	{ H2_MENU_SCREEN_SQUAD_BROWSER, "capture_the_flag", NULL },
	{ H2_MENU_SCREEN_SQUAD_BROWSER, "assault", NULL },
	{ H2_MENU_SCREEN_APPEARANCE, "player_model", NULL },
	{ H2_MENU_SCREEN_APPEARANCE, "change_color0_name", NULL },
	{ H2_MENU_SCREEN_APPEARANCE, "change_color1_name", NULL },
	{ H2_MENU_SCREEN_APPEARANCE, "change_color2_name", NULL },
	{ H2_MENU_SCREEN_APPEARANCE, "change_color3_name", NULL },
	{ H2_MENU_SCREEN_APPEARANCE, "emblem_foreground", NULL },
	{ H2_MENU_SCREEN_APPEARANCE, "emblem_background", NULL },
};

static struct
{
	short screen;
	char const *ids[8];
} const h2m_xbox_orders[] =
{
	{ H2_MENU_SCREEN_PLAYER, { "controller_settings", "appearance_settings", "voice_output", "voice_masking", "xbox_live_settings",
		"subtitles_settings", "rename_profile" } },
	{ H2_MENU_SCREEN_CONTROLLER, { "thumbstick_settings", "button_settings", "look_sensitivity", "invert_look", "auto_center",
		"vibration" } },
	{ H2_MENU_SCREEN_BUTTONS, { "default", "south_paw", "boxer", "green_thumb" } },
};

/* the screens' widget tags */
static char const *const h2m_screen_names[H2_MENU_SCREENS] =
{
	"ui\\screens\\game_shell\\main_menu_screen\\main_menu",
	"ui\\screens\\game_shell\\settings_screen\\settings",
	"ui\\screens\\game_shell\\difficulty\\difficulty",
	"ui\\screens\\game_shell\\load_level\\load_level",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\edit_profile_menu",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\controller_settings",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\look_sensitivity_settings",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\invert_look",
	"ui\\screens\\game_shell\\settings_screen\\video_settings\\video_settings",
	"ui\\screens\\game_shell\\settings_screen\\video_settings\\display_mode",
	"ui\\screens\\game_shell\\settings_screen\\audio_settings\\audio_settings",
	"ui\\screens\\game_shell\\settings_screen\\audio_settings\\volume_settings",
	"ui\\screens\\game_shell\\xbox_live\\xbox_live_main_menu\\xbox_live_main_menu",
	"ui\\screens\\game_shell\\mp_game_select\\game_engine_category_listing_lobby",
	"ui\\screens\\game_shell\\mp_map_select\\mp_map_select_lobby",
	"ui\\screens\\game_shell\\pregame_lobby\\pregame_lobby",
	"ui\\screens\\multiplayer\\mp_menu\\mp_menu",
	"ui\\screens\\singleplayer\\dialog_pause\\dialog_pause",
	"ui\\screens\\game_shell\\campaign_options\\campaign_options_dialog",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\subtitles",
	"ui\\screens\\game_shell\\virtual_keyboard\\virtual_keyboard",
	"ui\\screens\\misc\\error_dialog_ok",
	"ui\\screens\\game_shell\\live_game_browser\\live_game_browser",
	"ui\\screens\\game_shell\\start_screen\\start_screen",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\vibration",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\thumbstick_settings",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\button_settings",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\restore_default_controller_settings",
	"ui\\screens\\game_shell\\settings_screen\\video_settings\\brightness_level",
	"ui\\screens\\game_shell\\settings_screen\\video_settings\\resize_hud",
	"ui\\screens\\game_shell\\settings_screen\\video_settings\\restore_video_defaults",
	"ui\\screens\\game_shell\\settings_screen\\audio_settings\\restore_audio_defaults",
	"ui\\screens\\game_shell\\settings_screen\\about\\about_dialog",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\aim_assist",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\multiplayer_appearance_settings",
	"ui\\screens\\game_shell\\network_squad_browser_screen\\network_squad_browser",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\choose_primary_color",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\choose_emblem",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\choose_emblem_background",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\choose_player_model",
	"ui\\screens\\game_shell\\postgame_statistics\\pcr",
	"ui\\screens\\game_shell\\profile_picker\\profile_picker",
	"ui\\screens\\game_shell\\settings_screen\\player_profile\\handicap_settings",
	"ui\\screens\\misc\\loading_screen\\loading_screen",
	"ui\\screens\\misc\\error_dialog_ok_cancel",
	"ui\\screens\\game_shell\\4way_multiplayer_signin\\4way_signin_main",
};

/* (a level's map: the screens its pause opens are Halo 2's in-game ones,
under their own names - the main menu's are not in a level's map) */
static struct
{
	short screen;
	char const *name;
} const h2m_screen_names_in_game[] =
{
	{ H2_MENU_SCREEN_CONTROLLER, "ui\\screens\\multiplayer\\mp_menu\\controller_settings\\controller_settings" },
	{ H2_MENU_SCREEN_THUMBSTICKS, "ui\\screens\\game_shell\\settings_screen\\player_profile\\thumbstick_settings_ingame" },
	{ H2_MENU_SCREEN_BUTTONS, "ui\\screens\\game_shell\\settings_screen\\player_profile\\button_settings_ingame" },
};

/* a screen's widget tag in the build's map (NONE: not there), its name */
H2_ALIGN static long h2m_screen_tag(struct h2_cache *cache, short index, char const **name)
{
	long wgit = h2_cache_tag_find(cache, 'wgit', h2m_screen_names[index]), k;

	*name = h2m_screen_names[index];
	for (k = 0; wgit == NONE && k < (long)NUMBEROF(h2m_screen_names_in_game); k++)
	{
		if (h2m_screen_names_in_game[k].screen == index &&
			(wgit = h2_cache_tag_find(cache, 'wgit', h2m_screen_names_in_game[k].name)) != NONE)
		{
			*name = h2m_screen_names_in_game[k].name;
		}
	}
	return wgit;
}

/* the campaign's levels the maps folder has (the player's own maps, as MCC
names their files): their scenarios' paths, and their names - each
level's description string list's "name" (scenarios\descriptions\...) */
static char const *const h2m_levels[] =
{
	"00a_introduction", "01a_tutorial", "01b_spacestation", "03a_oldmombasa", "03b_newmombasa", "04a_gasgiant",
	"04b_floodlab", "05a_deltaapproach", "05b_deltatowers", "06a_sentinelwalls", "06b_floodzone", "07a_highcharity",
	"08a_deltacliffs", "07b_forerunnership", "08b_deltacontrol",
};

/* (and the multiplayer maps: each its file's name the item's id) */
/* (the maps looked for; listed by their own sort order, h2m_level_items) */
static char const *const h2m_multiplayer_maps[] =
{
	"ascension", "backwash", "beavercreek", "burial_mounds", "coagulation", "colossus", "containment", "cyclotron",
	"deltatap", "derelict", "dune", "elongation", "foundation", "gemini", "headlong", "highplains", "lockout", "midship",
	"needle", "street_sweeper", "triplicate", "turf", "warlock", "waterworks", "zanzibar",
};

/* a multiplayer map's own name and description: its scenario's level data
(scenario +0x398, a block) holds a multiplayer block (+0x10) whose element
has the map's id, its bitmap and then each language's name (wchar[32], English
first, +0x0C) and each language's description (wchar[256], English first,
+0x24C) - the multiplayer maps' description string lists have none */
enum
{
	H2M_SCNR_LEVEL_DATA = 0x398,
	H2M_LEVEL_DATA_SIZE = 0x18,
	H2M_LEVEL_MULTIPLAYER = 0x10,
	H2M_MULTIPLAYER_NAME = 0x0C,
	H2M_MULTIPLAYER_DESCRIPTION = 0x24C,
	/* (after the nine languages' descriptions (wchar[128] each) the map's
	path (char[256]) and its sort order, the map select's (MCC's files:
	Lockout 10, Ascension 20 ... - the Xbox's order; 0 none) */
	H2M_MULTIPLAYER_SORT_ORDER = 0xC4C,
	H2M_MULTIPLAYER_SIZE = H2M_MULTIPLAYER_SORT_ORDER + 4,
};

H2_ALIGN static void h2m_utf16(unsigned char const *p, long characters, char *out, size_t size)
{
	size_t n = 0;
	long k;

	for (k = 0; k < characters && size; k++)
	{
		unsigned c = (unsigned short)read16(p + 2 * k);

		if (!c)
			break;
		if (c < 0x80 && n + 1 < size)
			out[n++] = (char)c;
		else if (c < 0x800 && n + 2 < size)
		{
			out[n++] = (char)(0xC0 | (c >> 6));
			out[n++] = (char)(0x80 | (c & 0x3F));
		}
		else if (c >= 0x800 && n + 3 < size)
		{
			out[n++] = (char)(0xE0 | (c >> 12));
			out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
			out[n++] = (char)(0x80 | (c & 0x3F));
		}
		else
			break;
	}
	if (size)
		out[n] = 0;
}

H2_ALIGN static boolean h2m_multiplayer_level(struct h2_cache *level, char *name, size_t name_size,
	char *description, size_t description_size, long *picture, long *sort_order)
{
	long scenario = h2_cache_scenario_tag(level), count;
	struct h2_cache_tag t;
	unsigned long data, multiplayer;
	unsigned char const *p;

	if (scenario == NONE || !h2_cache_tag_get(level, scenario, &t) ||
		!h2_cache_block(level, t.address + H2M_SCNR_LEVEL_DATA, H2M_LEVEL_DATA_SIZE, &count, &data) || count < 1 ||
		!h2_cache_block(level, data + H2M_LEVEL_MULTIPLAYER, H2M_MULTIPLAYER_SIZE, &count, &multiplayer) || count < 1 ||
		!(p = h2_cache_at(level, multiplayer, H2M_MULTIPLAYER_SIZE)))
		return FALSE;
	if (picture)
		*picture = h2_cache_reference(level, multiplayer + 4);
	if (sort_order)
		memcpy(sort_order, p + H2M_MULTIPLAYER_SORT_ORDER, 4);
	h2m_utf16(p + H2M_MULTIPLAYER_NAME, 32, name, name_size);
	h2m_utf16(p + H2M_MULTIPLAYER_DESCRIPTION, 256, description, description_size);
	return name[0] != 0;
}

/* a campaign level's map shot: its scenario's level data's campaign
block (level data +8, its elements: campaign 0, map id 4, its bitmap 8, its
names from 0x10) - ui\\global_bitmaps\\map_shots\\<level> (NONE none) */
H2_ALIGN static long h2m_campaign_level_picture(struct h2_cache *level)
{
	long scenario = h2_cache_scenario_tag(level), count;
	struct h2_cache_tag t;
	unsigned long data, campaign;

	if (scenario == NONE || !h2_cache_tag_get(level, scenario, &t) ||
		!h2_cache_block(level, t.address + H2M_SCNR_LEVEL_DATA, H2M_LEVEL_DATA_SIZE, &count, &data) || count < 1 ||
		!h2_cache_block(level, data + 8, 0x10, &count, &campaign) || count < 1)
	{
		return NONE;
	}
	return h2_cache_reference(level, campaign + 8);
}

/* ---- (port) MCC Workshop maps in the map select and the level select (workshop_map_list.h) */

#include "workshop_map_list.h"
#ifdef HALO_GAME_BROWSER
unsigned char *posix_ui_image_decode_up_to(const unsigned char *data, int size, int largest, int *width, int *height);
void posix_ui_image_free(unsigned char *pixels);
#endif

/* (the largest picture side read: MCC's loading screens are up to 2560 wide, 4K ones seen) */
enum { H2M_WORKSHOP_PICTURE_LARGEST = 4096 };

/* text into out (size bytes), cut where it doesn't fit, never inside a UTF-8 character */
H2_ALIGN static void h2m_copy_utf8(char *out, size_t size, char const *text)
{
	size_t length = strlen(text);

	if (!size)
		return;
	if (length >= size)
	{
		length = size - 1;
		while (length && ((unsigned char)text[length] & 0xC0) == 0x80)
			length--;
	}
	memcpy(out, text, length);
	out[length] = 0;
}

/* a Workshop row's picture - its item's first of Large, Thumbnail and
LoadingScreen that decodes (PNG, JPEG) -, cut to the placeholder's shape
from its middle and made its size, a bitmap of the build's named path
(made a texture now when the menu is made at load): its index (NONE: none,
and the placeholder, the unknown map's question mark, stays) */
H2_ALIGN static long h2m_workshop_picture(struct build *build, struct workshop_map_entry const *entry, unsigned short width,
	unsigned short height, char *path, long path_size)
{
#ifdef HALO_GAME_BROWSER
	unsigned char *rgba = NULL, *canvas, *out;
	unsigned long cw, ch, x, y;
	int w = 0, h = 0, p;
	long made;
	double crop_w, crop_h, left, top;

	if (!width || !height || width > 1024 || height > 1024)
		return NONE;
	for (p = 0; p < WORKSHOP_MAP_LIST_PICTURES && !rgba; p++)
	{
		long size = 0;
		unsigned char *data = workshop_map_list_read_file(entry->pictures[p], &size);

		if (data)
		{
			rgba = posix_ui_image_decode_up_to(data, (int)size, H2M_WORKSHOP_PICTURE_LARGEST, &w, &h);
			workshop_map_list_free_file(data);
		}
	}
	if (!rgba)
		return NONE;
	for (cw = 1; cw < width; cw *= 2)
		;
	for (ch = 1; ch < height; ch *= 2)
		;
	if (!(canvas = calloc(cw * ch * 4, 1)))
	{
		posix_ui_image_free(rgba);
		return NONE;
	}
	/* (the middle of the picture in the placeholder's shape, each texel the
	average of the picture's pixels under it) */
	crop_w = (double)w, crop_h = (double)w * height / width;
	if (crop_h > h)
		crop_h = (double)h, crop_w = (double)h * width / height;
	left = ((double)w - crop_w) / 2.0, top = ((double)h - crop_h) / 2.0;
	for (y = 0; y < height; y++)
	{
		long y0 = (long)(top + crop_h * y / height), y1 = (long)(top + crop_h * (y + 1) / height);

		if (y1 <= y0)
			y1 = y0 + 1;
		for (x = 0; x < width; x++)
		{
			long x0 = (long)(left + crop_w * x / width), x1 = (long)(left + crop_w * (x + 1) / width), sx, sy;
			unsigned long sum[3] = { 0, 0, 0 }, n = 0;
			unsigned char *texel = canvas + 4 * (y * cw + x);

			if (x1 <= x0)
				x1 = x0 + 1;
			for (sy = y0; sy < y1 && sy < h; sy++)
			{
				for (sx = x0; sx < x1 && sx < w; sx++)
				{
					unsigned char const *in = rgba + 4 * ((size_t)sy * (size_t)w + (size_t)sx);

					sum[0] += in[0], sum[1] += in[1], sum[2] += in[2], n++;
				}
			}
			if (!n)
				n = 1;
			/* (B8G8R8A8, opaque) */
			texel[0] = (unsigned char)(sum[2] / n), texel[1] = (unsigned char)(sum[1] / n), texel[2] = (unsigned char)(sum[0] / n);
			texel[3] = 255;
		}
	}
	posix_ui_image_free(rgba);
	snprintf(path, (size_t)path_size, "h2\\menu\\workshop %.40s", entry->level);
	if (h2m.at_load)
	{
		/* (its texture made now, whatever the menu makes of the map's own: no tag of the map's to make it from later) */
		if (h2m_texture.proc && h2m_texture.proc(h2m_texture.context, path, (unsigned short)cw, (unsigned short)ch, canvas))
		{
			h2m_texture.given++;
			h2m_texture.bytes += cw * ch * 4;
		}
		else
			h2m_texture.failed++;
		free(canvas);
		made = bitmap_made(build, path, (unsigned short)cw, (unsigned short)ch, 11, 0, 0, NULL, cw * ch * 4);
	}
	else
	{
		if (!(out = malloc(cw * ch * 4)))
		{
			free(canvas);
			return NONE;
		}
		swizzle_into(out, canvas, cw, ch, 4);
		free(canvas);
		made = bitmap_made(build, path, (unsigned short)cw, (unsigned short)ch, 11, 0, 0, out, cw * ch * 4);
	}
	return made;
#else
	(void)build, (void)entry, (void)width, (void)height, (void)path, (void)path_size;
	return NONE;
#endif
}

/* the installed Workshop maps' rows after the stock ones: the map select's
multiplayer maps (each played by its level, <file>@<item id>), the level
select's campaign items (each its first level's scenario path, which the
level select loads; its next levels its item's, h2_campaign.c). A row's
name, description and picture are its item's; one with no picture keeps
the unknown map's question mark. Maps the game can't play aren't listed,
as a map not in the folder isn't (halo2_mode_workshop_maps) */
H2_ALIGN static void h2m_workshop_items(struct build *build, struct h2_menu_file *menu, short index,
	struct h2_menu_file_screen *screen, boolean multiplayer)
{
	static struct workshop_map_entry entries[WORKSHOP_MAP_LIST_MOST];
	long count = halo2_mode_workshop_maps(2, entries, WORKSHOP_MAP_LIST_MOST), k, b, added = 0;

	/* (the screen's placeholder picture: the map select's unknown map - the lobby's Zanzibar on the
	Xbox's files -, the level select's load_level) */
	for (b = 0; b < menu->bitmap_count; b++)
	{
		if (menu->bitmaps[b].owner == index && !menu->bitmaps[b].unused &&
			(strstr(menu->bitmaps[b].tag, multiplayer ? "unknown_map" : "load_level_load_level") ||
			(multiplayer && strstr(menu->bitmaps[b].tag, "temp_map_mp_"))))
		{
			break;
		}
	}
	for (k = 0; k < count && screen->item_count < H2_MENU_MAXIMUM_ITEMS; k++)
	{
		struct workshop_map_entry const *entry = &entries[k];
		long row = screen->item_count;

		if (entry->campaign == multiplayer)
			continue;
		h2m_copy_utf8(screen->items[row], H2_MENU_WORDS, entry->name[0] ? entry->name : entry->stem);
		h2m_copy_utf8(screen->descriptions[row], H2_MENU_DESCRIPTION, entry->description);
		if (multiplayer)
			snprintf(screen->item_ids[row], sizeof(screen->item_ids[row]), "%s", entry->level);
		else
			snprintf(screen->item_ids[row], sizeof(screen->item_ids[row]), "scenarios\\solo\\%s\\%s", entry->level, entry->level);
		screen->item_count++;
		added++;
		if (b < menu->bitmap_count && menu->bitmap_count < H2_MENU_MAXIMUM_BITMAPS)
		{
			struct h2_menu_file_bitmap *bitmap = &menu->bitmaps[menu->bitmap_count];

			*bitmap = menu->bitmaps[b];
			if (h2m_workshop_picture(build, entry, menu->bitmaps[b].width, menu->bitmaps[b].height, bitmap->tag,
				sizeof(bitmap->tag)) != NONE)
			{
				/* (its row's, bound now: the rows are in their order) */
				bitmap->unused = (short)(row + 1);
				bitmap->tag_other[0] = 0;
				menu->bitmap_count++;
			}
		}
	}
	if (added)
		platform_log("h2 menu: %s: %ld Workshop %s after the stock ones", screen->name, added, multiplayer ? "maps" : "campaigns");
}

H2_ALIGN static void h2m_level_items(struct build *build, struct h2_menu_file *menu, short index, struct h2_menu_file_screen *screen,
	boolean multiplayer)
{
	char const *const *names = multiplayer ? h2m_multiplayer_maps : h2m_levels;
	long name_count = multiplayer ? (long)NUMBEROF(h2m_multiplayer_maps) : (long)NUMBEROF(h2m_levels);
	long l, k, first_item = screen->item_count;
	long sort_orders[H2_MENU_MAXIMUM_ITEMS];

	for (l = 0; l < name_count && screen->item_count < H2_MENU_MAXIMUM_ITEMS; l++)
	{
		char why[H2_CACHE_WHY_SIZE];
		struct h2_cache *level;

		{
			char path[700];
			FILE *file;

			/* (a map not in the folder: not opened - quietly) */
			snprintf(path, sizeof(path), "%s%s.map", h2_level_maps_directory(), names[l]);
			if (!(file = fopen(path, "rb")))
				continue;
			fclose(file);
		}
		level = h2_cache_open(h2_level_maps_directory(), names[l], why, sizeof(why));
		char words[H2_MENU_WORDS];

		if (!level)
		{
			if (getenv("HALO_H2_DEBUG"))
				platform_log("h2 menu: level %s: %s", names[l], why);
			continue;
		}
		words[0] = 0;
		{
			long picture = NONE;

			if (multiplayer)
			{
				sort_orders[screen->item_count - first_item] = 0;
				h2m_multiplayer_level(level, words, sizeof(words), screen->descriptions[screen->item_count], H2_MENU_DESCRIPTION, &picture,
					&sort_orders[screen->item_count - first_item]);
			}
			else
				picture = h2m_campaign_level_picture(level);
			/* (its picture - its level data's bitmap, the map's own, a
			campaign level's map shot -: in place of the screen's
			placeholder - the map select's unknown map or, the lobby's on the
			Xbox's files, a picture of Zanzibar (global_bitmaps\\temp), the
			level select's load_level -, while it is focused) */
			if (picture != NONE && menu->bitmap_count < H2_MENU_MAXIMUM_BITMAPS)
			{
				long b;

				for (b = 0; b < menu->bitmap_count; b++)
				{
					if (menu->bitmaps[b].owner == index &&
						(strstr(menu->bitmaps[b].tag, multiplayer ? "unknown_map" : "load_level_load_level") ||
						(multiplayer && strstr(menu->bitmaps[b].tag, "temp_map_mp_"))))
					{
						break;
					}
				}
				if (b < menu->bitmap_count)
				{
					struct h2_menu_file_bitmap *bitmap = &menu->bitmaps[menu->bitmap_count];
					struct h2_cache *saved = build->cache;

					*bitmap = menu->bitmaps[b];
					build->cache = level;
					h2m.fresh = TRUE;
					if (h2m_image(build, picture, 0, bitmap->tag, sizeof(bitmap->tag), &bitmap->width, &bitmap->height,
						&bitmap->canvas_width, &bitmap->canvas_height) != NONE)
					{
						/* (its item's by its id once the items are in order) */
						bitmap->unused = 1;
						snprintf(bitmap->tag_other, sizeof(bitmap->tag_other), "%s", multiplayer ? names[l] : h2_cache_scenario_path(level));
						menu->bitmap_count++;
					}
					h2m.fresh = FALSE;
					build->cache = saved;
				}
			}
		}
		for (k = 0; k < h2_cache_tag_count(level) && !words[0]; k++)
		{
			struct h2_cache_tag t;
			long first, count;

			if (h2_cache_tag_get(level, k, &t) && t.group_tag == 'unic' &&
				!strncmp(h2_cache_tag_name(level, k), "scenarios\\descriptions\\", 23))
			{
				h2m_string_list(level, k, &first, &count);
				h2m_words(level, first, count, 0, "name", words, sizeof(words));
				h2m_words(level, first, count, 0, "description", screen->descriptions[screen->item_count], H2_MENU_DESCRIPTION);
			}
		}
		snprintf(screen->items[screen->item_count], H2_MENU_WORDS, "%s", words[0] ? words : names[l]);
		snprintf(screen->item_ids[screen->item_count], 96, "%s", multiplayer ? names[l] : h2_cache_scenario_path(level));
		screen->item_count++;
		h2_cache_close(level);
	}
	/* (the multiplayer maps in their files' sort order, as Halo 2's map
	select lists them - none (0) last -, not their names' or files') */
	if (multiplayer)
	{
		for (l = first_item + 1; l < screen->item_count; l++)
		{
			for (k = l; k > first_item; k--)
			{
				long a = sort_orders[k - 1 - first_item], b = sort_orders[k - first_item];
				char words[H2_MENU_WORDS], id[96], description[H2_MENU_DESCRIPTION];

				if (!((a <= 0 && b > 0) || (a > 0 && b > 0 && b < a)))
					break;
				sort_orders[k - 1 - first_item] = b, sort_orders[k - first_item] = a;
				memcpy(words, screen->items[k], sizeof(words));
				memcpy(screen->items[k], screen->items[k - 1], sizeof(words));
				memcpy(screen->items[k - 1], words, sizeof(words));
				memcpy(id, screen->item_ids[k], sizeof(id));
				memcpy(screen->item_ids[k], screen->item_ids[k - 1], sizeof(id));
				memcpy(screen->item_ids[k - 1], id, sizeof(id));
				memcpy(description, screen->descriptions[k], sizeof(description));
				memcpy(screen->descriptions[k], screen->descriptions[k - 1], sizeof(description));
				memcpy(screen->descriptions[k - 1], description, sizeof(description));
			}
		}
	}
	/* (port: the installed MCC Workshop maps, after the stock ones) */
	h2m_workshop_items(build, menu, index, screen, multiplayer);
	/* (the pictures to their items, as they now are) */
	for (l = 0; l < menu->bitmap_count; l++)
	{
		struct h2_menu_file_bitmap *bitmap = &menu->bitmaps[l];

		if (bitmap->owner != index || !bitmap->unused || !bitmap->tag_other[0])
			continue;
		for (k = first_item; k < screen->item_count && strcmp(screen->item_ids[k], bitmap->tag_other); k++)
			;
		bitmap->unused = (short)(k < screen->item_count ? k + 1 : 0);
		bitmap->tag_other[0] = 0;
	}
}

/* a string's button icons (U+E100.. - A, B, X, Y - in UTF-8: EE 84 80..)
made the bytes 0x80..0x83 the menu's fonts keep them as; other characters
past ASCII left out */
H2_ALIGN static void h2m_icons(char *text)
{
	unsigned char *in = (unsigned char *)text, *out = (unsigned char *)text;

	while (*in)
	{
		if (in[0] == 0xEE && in[1] == 0x84 && in[2] >= 0x80 && in[2] <= 0x83)
		{
			*out++ = (unsigned char)(H2_MENU_FIRST_ICON + (in[2] - 0x80));
			in += 3;
		}
		else if (*in < 0x80)
			*out++ = *in++;
		else
			in++;
	}
	*out = 0;
}

/* a screen's button key (its widget's at 6: 0 none, else the button key
types' string that less one - "A SELECT B BACK"...) */
H2_ALIGN static void h2m_buttons(struct h2_cache *cache, unsigned long wgit_address, char *out, long out_size)
{
	long strings = h2_cache_tag_find(cache, 'unic', "ui\\global_strings\\button_key_types"), first = 0, count = 0;
	unsigned char const *p = h2_cache_at(cache, wgit_address + H2M_WGIT_BUTTON_KEY, 2);
	short type = p ? (short)read16(p) : 0;
	unsigned long found = 0;

	out[0] = 0;
	if (strings == NONE || type <= 0)
		return;
	h2m_string_list(cache, strings, &first, &count);
	if (type - 1 < count && h2_cache_localized_string(cache, 0, first + type - 1, &found, out, out_size))
		h2m_icons(out);
}

/* the pregame lobby's places for the words this engine fills (h2_menu.h
H2_MENU_LOBBY_...): its first pane's text blocks by their string ids - the
options' lines the unnamed blocks after "gametype_options_format". Only a
lobby whose leader has its own block ("party_leader": the Xbox's, 640x480):
MCC's (Halo 2 Vista's) moved its words to unnamed blocks, and h2_menu.c's
places are those */
H2_ALIGN static void h2m_lobby_texts(struct h2_cache *cache, struct h2_menu_file_screen *screen, unsigned long blocks, long count)
{
	static struct { char const *id; short slot; } const named[] =
	{
		{ "party_leader", H2_MENU_LOBBY_LEADER },
		{ "game_cant_start_no_session", H2_MENU_LOBBY_WAITING },
		{ "open", H2_MENU_LOBBY_OPEN },
		{ "active_protocol", H2_MENU_LOBBY_PROTOCOL },
		{ "view_postgame", H2_MENU_LOBBY_JOIN },
		{ "gametype_format", H2_MENU_LOBBY_GAMETYPE },
		{ "mapname_format", H2_MENU_LOBBY_MAPNAME },
		{ "gametype_options_format", H2_MENU_LOBBY_OPTIONS },
		{ "player_count2", H2_MENU_LOBBY_PLAYER_COUNT },
	};
	long k, j, option = NONE;
	boolean leader = FALSE;

	screen->lobby_set = 0;
	for (k = 0; k < count && !leader; k++)
	{
		unsigned char const *b = h2_cache_at(cache, blocks + H2M_TEXT_SIZE * k, H2M_TEXT_SIZE);
		char name[96];

		name[0] = 0;
		leader = b && h2_cache_string(cache, read32(b + 0x24), name, sizeof(name)) && !strcmp(name, "party_leader");
	}
	if (!leader)
		return;
	for (k = 0; k < count; k++)
	{
		unsigned char const *b = h2_cache_at(cache, blocks + H2M_TEXT_SIZE * k, H2M_TEXT_SIZE);
		unsigned long string_id;
		char name[96];
		short slot = NONE;

		if (!b)
			continue;
		string_id = read32(b + 0x24);
		name[0] = 0;
		if (string_id)
			h2_cache_string(cache, string_id, name, sizeof(name));
		for (j = 0; j < (long)NUMBEROF(named); j++)
		{
			if (!strcmp(name, named[j].id))
				slot = named[j].slot;
		}
		if (slot == H2_MENU_LOBBY_OPTIONS)
			option = 0;
		else if (slot == NONE && !string_id && option != NONE && option < 6)
			slot = (short)(H2_MENU_LOBBY_OPTION + option++);
		else if (slot == NONE)
			option = option != NONE ? 6 : NONE;
		if (slot == NONE || (screen->lobby_set & (1 << slot)) || read16(b + 0x1C) == 9999)
			continue;
		for (j = 0; j < 4; j++)
			screen->lobby_text[slot][j] = read16(b + 0x1C + 2 * j);
		screen->lobby_set |= (unsigned short)(1 << slot);
	}
	platform_log("h2 menu: %s: the lobby's words placed by its own text blocks (%04x)", screen->name, screen->lobby_set);
}

/* a screen widget's first pane into the menu: its bitmaps and texts, its
list (and the list's skin), its header, its items */
/* (MCC's files: XBOX LIVE's screen, xbox_live_main_menu) a screen MCC's
mainmenu.map keeps as the Xbox's: Halo 2 Vista laid out every other game
shell screen again in MCC's units (1280x960, the Xbox's twice), but its
XBOX LIVE screen is the Xbox's tag as it was - its list at -256 95, its
corner piece at -284 153 and its art at 108 194, the very numbers of the
Xbox's mainmenu.map, in the Xbox's 640x480 units -, with MCC's images
(twice the Xbox's texels: the corner 256x512 against 128x256, the art
512x512 against 256x256) and MCC's fonts. Drawn in MCC's units it was a
cluster half its size, its words' box a few words wide. Its own widgets'
places and its words' bounds - not its images' scale nor its fonts, MCC's
already - made MCC's units, when they lie within the Xbox's screen (a
screen laid out again does not) */
H2_ALIGN static void h2m_xbox_laid_out(struct h2_menu_file *menu, struct h2_menu_file_screen *screen, long first_bitmap,
	long first_text)
{
	long k, i;

#define H2M_XBOX_X(v) ((v) == 9999 || ((v) >= -320 && (v) <= 320))
#define H2M_XBOX_Y(v) ((v) == 9999 || ((v) >= -240 && (v) <= 240))
	if (!H2M_XBOX_X(screen->list_x) || !H2M_XBOX_Y(screen->list_y))
		return;
	for (k = first_bitmap; k < menu->bitmap_count && k < H2_MENU_MAXIMUM_BITMAPS; k++)
	{
		if (!H2M_XBOX_X(menu->bitmaps[k].x) || !H2M_XBOX_Y(menu->bitmaps[k].y))
			return;
	}
	for (k = first_text; k < menu->text_count && k < H2_MENU_MAXIMUM_TEXTS; k++)
	{
		short const *b = menu->texts[k].bounds;

		if (!H2M_XBOX_Y(b[0]) || !H2M_XBOX_X(b[1]) || !H2M_XBOX_Y(b[2]) || !H2M_XBOX_X(b[3]))
			return;
	}
#undef H2M_XBOX_X
#undef H2M_XBOX_Y
	screen->list_x = (short)(screen->list_x * 2);
	screen->list_y = (short)(screen->list_y * 2);
	for (k = first_bitmap; k < menu->bitmap_count && k < H2_MENU_MAXIMUM_BITMAPS; k++)
	{
		if (menu->bitmaps[k].x != 9999)
			menu->bitmaps[k].x = (short)(menu->bitmaps[k].x * 2);
		if (menu->bitmaps[k].y != 9999)
			menu->bitmaps[k].y = (short)(menu->bitmaps[k].y * 2);
	}
	for (k = first_text; k < menu->text_count && k < H2_MENU_MAXIMUM_TEXTS; k++)
	{
		for (i = 0; i < 4; i++)
		{
			if (menu->texts[k].bounds[i] != 9999)
				menu->texts[k].bounds[i] = (short)(menu->texts[k].bounds[i] * 2);
		}
	}
	platform_log("h2 menu: %s: the Xbox's layout, in MCC's units (list at %d %d)", screen->name, screen->list_x, screen->list_y);
}

H2_ALIGN static boolean h2m_screen(struct build *build, struct h2_menu_file *menu, char const *fonts, short index)
{
	struct h2_cache *cache = build->cache;
	struct h2_menu_file_screen *screen = &menu->screens[index];
	char const *screen_name;
	long wgit = h2m_screen_tag(cache, index, &screen_name), count, k, first = 0, strings = 0, pane_count;
	struct h2_cache_tag t;
	unsigned long panes, blocks;
	unsigned char const *p;

	long first_bitmap = menu->bitmap_count, first_text = menu->text_count;

	snprintf(screen->name, sizeof(screen->name), "%s", screen_name);
	if (wgit == NONE || !h2_cache_tag_get(cache, wgit, &t) ||
		!h2_cache_block(cache, t.address + H2M_WGIT_PANES, H2M_PANE_SIZE, &count, &panes) || count < 1)
	{
		platform_log("h2 menu: no screen %s", h2m_screen_names[index]);
		return FALSE;
	}
	pane_count = count;
	h2m_string_list(cache, h2_cache_reference(cache, t.address + H2M_WGIT_STRINGS), &first, &strings);
	/* (HALO_H2_DEBUG=2: the screen's string list, id by id - what its items
	may be named, for the item table above) */
	if (getenv("HALO_H2_DEBUG") && atoi(getenv("HALO_H2_DEBUG")) >= 2)
	{
		for (k = 0; k < strings; k++)
		{
			unsigned long found = 0;
			char words[H2_MENU_DESCRIPTION], name[96];

			name[0] = 0;
			if (h2_cache_localized_string(cache, 0, first + k, &found, words, sizeof(words)) &&
				h2_cache_string(cache, found, name, sizeof(name)))
			{
				platform_log("h2 menu: %s: string %ld %s = \"%s\"", h2m_screen_names[index], k, name, words);
			}
		}
	}
	if ((p = h2_cache_at(cache, t.address + H2M_WGIT_TEXT_COLOR, 16)) != NULL)
	{
		for (k = 0; k < 4; k++)
			screen->text_color[k] = readf(p + 4 * k);
	}
	/* (its header: unless its flags say none, bit 2) */
	if ((p = h2_cache_at(cache, t.address, 4)) != NULL && !(read32(p) & 4) && (p = h2_cache_at(cache, t.address + H2M_WGIT_HEADER, 4)))
		h2m_words(cache, first, strings, read32(p), NULL, screen->header, sizeof(screen->header));
	h2m_buttons(cache, t.address, screen->buttons, sizeof(screen->buttons));
	/* (its first pane's buttons: words, bounds and bitmap images - each
	image 0 unfocused, 1 focused where the bitmap has it) */
	screen->tab_count = 0;
	/* (not the virtual keyboard's: its keys, below) */
	if (index != H2_MENU_SCREEN_KEYBOARD && h2_cache_block(cache, panes + H2M_PANE_BUTTONS, H2M_BUTTON_SIZE, &count, &blocks))
	{
		for (k = 0; k < count && screen->tab_count < H2_MENU_MAXIMUM_TABS; k++)
		{
			unsigned char const *b = h2_cache_at(cache, blocks + H2M_BUTTON_SIZE * (unsigned long)k, H2M_BUTTON_SIZE);
			struct h2_menu_file_tab *tab = &screen->tabs[screen->tab_count];
			long tag = h2_cache_reference(cache, blocks + H2M_BUTTON_SIZE * (unsigned long)k + 0x24);
			int j, image;

			if (!b)
				continue;
			memset(tab, 0, sizeof(*tab));
			for (j = 0; j < 4; j++)
				tab->bounds[j] = read16(b + 0x1C + 2 * j);
			tab->offset[0] = read16(b + 0x2C);
			tab->offset[1] = read16(b + 0x2E);
			tab->font = fonts ? h2m_font(build, menu, fonts, read16(b + 0xA)) : 0xFF;
			h2m_words(cache, first, strings, read32(b + 0x30), NULL, tab->words, sizeof(tab->words));
			for (image = 0; image < 2; image++)
			{
				struct h2_menu_file_bitmap *bitmap = &menu->bitmaps[menu->bitmap_count];

				tab->bitmap[image] = NONE;
				if (tag == NONE || menu->bitmap_count >= H2_MENU_MAXIMUM_BITMAPS)
					continue;
				memset(bitmap, 0, sizeof(*bitmap));
				bitmap->owner = H2_MENU_OWNER_NONE;
				bitmap->animation = NONE;
				bitmap->frame = (short)image;
				if (h2m_image(build, tag, (short)image, bitmap->tag, sizeof(bitmap->tag), &bitmap->width, &bitmap->height,
					&bitmap->canvas_width, &bitmap->canvas_height) != NONE)
				{
					tab->bitmap[image] = (short)menu->bitmap_count++;
				}
			}
			if (tab->bitmap[1] == NONE)
				tab->bitmap[1] = tab->bitmap[0];
			screen->tab_count++;
		}
	}
	/* (the Xbox's files: a screen of a pane a focused item -
	Settings, Edit Profile, the layouts, the difficulty: its picture, its
	callouts, the layout's labels - keeps every pane's bitmaps and texts,
	each marked with its pane, its texts' own strings their words) */
	screen->panes = 0;
	if (h2_map_source_layout(cache)->menu_units >= 2 && pane_count > 1 && (index == H2_MENU_SCREEN_SETTINGS ||
		index == H2_MENU_SCREEN_PLAYER || index == H2_MENU_SCREEN_THUMBSTICKS || index == H2_MENU_SCREEN_BUTTONS ||
		index == H2_MENU_SCREEN_DIFFICULTY || index == H2_MENU_SCREEN_PCR))
	{
		long pane;

		screen->panes = (short)MIN(pane_count, H2_MENU_MAXIMUM_ITEMS);
		if (index == H2_MENU_SCREEN_PCR)
			screen->panes = (short)MIN(screen->panes, H2_MENU_MAXIMUM_PANE_SKINS);
		h2m_pane_literal = TRUE;
		for (pane = 0; pane < screen->panes; pane++)
		{
			long first_bitmap = menu->bitmap_count, first_text = menu->text_count;
			unsigned long at = panes + H2M_PANE_SIZE * (unsigned long)pane;

			if (h2_cache_block(cache, at + H2M_PANE_BITMAPS, H2M_BITMAP_SIZE, &count, &blocks))
				h2m_bitmaps(build, menu, blocks, count, (unsigned char)index);
			if (h2_cache_block(cache, at + H2M_PANE_TEXTS, H2M_TEXT_SIZE, &count, &blocks))
				h2m_texts(build, menu, fonts, blocks, count, (unsigned char)index, first, strings);
			for (k = first_bitmap; k < menu->bitmap_count; k++)
				menu->bitmaps[k].unused = (short)(pane + 1);
			for (k = first_text; k < menu->text_count; k++)
				menu->texts[k].pane = (short)(pane + 1);
			/* (the postgame report: each page's own list - its
			rows' bar and columns, its skin -, the first's the screen's) */
			if (index == H2_MENU_SCREEN_PCR)
			{
				screen->pane_skin[pane] = NONE;
				if (h2_cache_block(cache, at + H2M_PANE_LISTS, H2M_LIST_SIZE, &count, &blocks) && count > 0 &&
					(p = h2_cache_at(cache, blocks, H2M_LIST_SIZE)) != NULL)
				{
					screen->pane_skin[pane] = (short)h2m_skin(build, menu, fonts, read16(p + 4));
				}
				platform_log("h2 menu: %s: pane %ld: skin %d, %ld bitmaps, %ld texts", screen->name, pane, screen->pane_skin[pane],
					menu->bitmap_count - first_bitmap, menu->text_count - first_text);
			}
		}
		h2m_pane_literal = FALSE;
		platform_log("h2 menu: %s: %d panes kept, one a focused item", screen->name, screen->panes);
	}
	else
	{
	if (h2_cache_block(cache, panes + H2M_PANE_BITMAPS, H2M_BITMAP_SIZE, &count, &blocks))
		h2m_bitmaps(build, menu, blocks, count, (unsigned char)index);
	if (h2_cache_block(cache, panes + H2M_PANE_TEXTS, H2M_TEXT_SIZE, &count, &blocks))
	{
		h2m_texts(build, menu, fonts, blocks, count, (unsigned char)index, first, strings);
		if (index == H2_MENU_SCREEN_LOBBY)
			h2m_lobby_texts(cache, screen, blocks, count);
	}
	}
	/* (the virtual keyboard's keys: its button widgets) */
	if (index == H2_MENU_SCREEN_KEYBOARD && h2_cache_block(cache, panes + H2M_PANE_BUTTONS, H2M_BUTTON_SIZE, &count, &blocks))
	{
		for (k = 0; k < count && menu->key_count < H2_MENU_MAXIMUM_KEYS; k++)
		{
			unsigned char const *b = h2_cache_at(cache, blocks + H2M_BUTTON_SIZE * k, H2M_BUTTON_SIZE);
			struct h2_menu_file_key *key = &menu->keys[menu->key_count];
			long tag, j;

			if (!b)
				continue;
			memset(key, 0, sizeof(*key));
			for (j = 0; j < 4; j++)
				key->bounds[j] = read16(b + 0x1C + 2 * j);
			h2_cache_string(cache, read32(b + 0x30), key->id, sizeof(key->id));
			if (!key->id[0])
				continue;
			h2m_words(cache, first, strings, read32(b + 0x30), NULL, key->words, sizeof(key->words));
			key->font = h2m_font(build, menu, fonts, read16(b + 0xA));
			key->bitmap = NONE;
			tag = h2_cache_reference(cache, blocks + H2M_BUTTON_SIZE * k + 0x24);
			if (tag != NONE && menu->bitmap_count < H2_MENU_MAXIMUM_BITMAPS)
			{
				struct h2_menu_file_bitmap *bitmap = &menu->bitmaps[menu->bitmap_count];
				unsigned short w, h, cw, ch;

				memset(bitmap, 0, sizeof(*bitmap));
				bitmap->owner = H2_MENU_OWNER_NONE;
				bitmap->x = (short)(key->bounds[1] + read16(b + 0x2C));
				bitmap->y = (short)(key->bounds[0] + read16(b + 0x2E));
				bitmap->animation = NONE;
				if (h2m_image(build, tag, 0, bitmap->tag, sizeof(bitmap->tag), &bitmap->width, &bitmap->height, &bitmap->canvas_width,
					&bitmap->canvas_height) != NONE)
				{
					/* (its focused look: the bitmap's next image, if any) */
					if (h2m_image(build, tag, 1, bitmap->tag_other, sizeof(bitmap->tag_other), &w, &h, &cw, &ch) == NONE)
						bitmap->tag_other[0] = 0;
					key->bitmap = (short)menu->bitmap_count++;
				}
			}
			menu->key_count++;
		}
		platform_log("h2 menu: the virtual keyboard: %ld keys of %ld buttons", menu->key_count, count);
	}
	screen->list_skin = NONE;
	screen->list_animation = NONE;
	screen->player_skin = NONE;
	if (h2_cache_block(cache, panes + H2M_PANE_PLAYERS, H2M_PLAYERS_SIZE, &count, &blocks) && count > 0 &&
		(p = h2_cache_at(cache, blocks, H2M_PLAYERS_SIZE)) != NULL)
	{
		screen->player_skin = (short)h2m_skin_tag(build, menu, fonts, h2_cache_reference(cache, blocks + 4));
		screen->player_x = read16(p + 0xC);
		screen->player_y = read16(p + 0xE);
		screen->player_step = read16(p + 0x14);
		platform_log("h2 menu: %s: its player list skin %d at %d %d, rows %d apart", screen->name, screen->player_skin,
			screen->player_x, screen->player_y, screen->player_step);
	}
	if (h2_cache_block(cache, panes + H2M_PANE_LISTS, H2M_LIST_SIZE, &count, &blocks) && count > 0 &&
		(p = h2_cache_at(cache, blocks, H2M_LIST_SIZE)) != NULL)
	{
		screen->list_flags = read32(p);
		screen->list_visible = read16(p + 6);
		screen->list_x = read16(p + 8);
		screen->list_y = read16(p + 0xA);
		screen->list_animation = read16(p + 0xC);
		screen->list_delay = read16(p + 0xE);
		screen->list_skin = (short)h2m_skin(build, menu, fonts, read16(p + 4));
	}
	/* (MCC's EDIT PLAYER: its list against its bracket, global_bitmaps_bl_01,
	as the Xbox's tag places it - the list's point 32 pixels under the
	bracket's top, 24 in from its left (Xbox: bracket -266 -15, list -242
	-47), in units at the bracket's render scale. MCC's tag has the x so
	(-600 at 1.2, list -540) but the list 210 units down, so its rows hung
	below the bracket's foot) */
	if (index == H2_MENU_SCREEN_PLAYER && h2_map_source_layout(cache)->menu_units < 2)
	{
		for (k = 0; k < menu->bitmap_count; k++)
		{
			struct h2_menu_file_bitmap const *b = &menu->bitmaps[k];

			if (b->owner == (unsigned char)index && strstr(b->tag, "global_bitmaps_bl_01"))
			{
				float scale = b->scale[1] > 0.0f ? b->scale[1] : 1.0f;
				short y = (short)((float)b->y - 64.0f * scale);

				if (screen->list_y < y)
				{
					platform_log("h2 menu: %s: its list at %d %d against its bracket, not %d", screen->name, screen->list_x, y, screen->list_y);
					screen->list_y = y;
				}
				break;
			}
		}
	}
	if (index == H2_MENU_SCREEN_LEVELS || index == H2_MENU_SCREEN_MAP_SELECT)
		h2m_level_items(build, menu, index, screen, index == H2_MENU_SCREEN_MAP_SELECT);
	for (k = 0; k < (long)NUMBEROF(h2m_items) && screen->item_count < H2_MENU_MAXIMUM_ITEMS; k++)
	{
		if (h2m_items[k].screen != index ||
			!h2m_words(cache, first, strings, 0, h2m_items[k].id, screen->items[screen->item_count], H2_MENU_WORDS))
		{
			continue;
		}
		snprintf(screen->item_ids[screen->item_count], 96, "%s", h2m_items[k].id);
		/* (the lobby's words: their button icons the fonts', the game's
		tokens - a name, a count - left out: h2_menu.c fills them) */
		if (index == H2_MENU_SCREEN_LOBBY || index == H2_MENU_SCREEN_SIGNIN)
			h2m_icons(screen->items[screen->item_count]);
		if (h2m_items[k].description)
		{
			h2m_words(cache, first, strings, 0, h2m_items[k].description, screen->descriptions[screen->item_count],
				H2_MENU_DESCRIPTION);
		}
		screen->item_count++;
	}
	/* (the Xbox's files: its own items, then its lists in the
	retail game's order - an item the order does not name left out. MCC's
	files: APPEARANCE's rows too - its screen has their words under the
	same names but no list of them, MCC drawing that screen its own way -
	so EDIT PLAYER's Appearance opens the same screen on both) */
	if (h2_map_source_layout(cache)->menu_units >= 2 || index == H2_MENU_SCREEN_APPEARANCE)
	{
		for (k = 0; k < (long)NUMBEROF(h2m_xbox_items) && screen->item_count < H2_MENU_MAXIMUM_ITEMS; k++)
		{
			if (h2m_xbox_items[k].screen != index ||
				!h2m_words(cache, first, strings, 0, h2m_xbox_items[k].id, screen->items[screen->item_count], H2_MENU_WORDS))
			{
				continue;
			}
			snprintf(screen->item_ids[screen->item_count], 96, "%s", h2m_xbox_items[k].id);
			screen->descriptions[screen->item_count][0] = 0;
			if (h2m_xbox_items[k].description)
			{
				h2m_words(cache, first, strings, 0, h2m_xbox_items[k].description, screen->descriptions[screen->item_count],
					H2_MENU_DESCRIPTION);
			}
			screen->item_count++;
		}
		for (k = 0; k < (long)NUMBEROF(h2m_xbox_orders); k++)
		{
			long placed = 0, j, i;

			if (h2m_xbox_orders[k].screen != index)
				continue;
			for (j = 0; j < 8 && h2m_xbox_orders[k].ids[j]; j++)
			{
				for (i = placed; i < screen->item_count && strcmp(screen->item_ids[i], h2m_xbox_orders[k].ids[j]); i++)
					;
				if (i < screen->item_count)
				{
					char words[H2_MENU_WORDS], id[96], description[H2_MENU_DESCRIPTION];

					memcpy(words, screen->items[i], sizeof(words));
					memcpy(id, screen->item_ids[i], sizeof(id));
					memcpy(description, screen->descriptions[i], sizeof(description));
					for (; i > placed; i--)
					{
						memcpy(screen->items[i], screen->items[i - 1], sizeof(words));
						memcpy(screen->item_ids[i], screen->item_ids[i - 1], sizeof(id));
						memcpy(screen->descriptions[i], screen->descriptions[i - 1], sizeof(description));
					}
					memcpy(screen->items[placed], words, sizeof(words));
					memcpy(screen->item_ids[placed], id, sizeof(id));
					memcpy(screen->descriptions[placed], description, sizeof(description));
					placed++;
				}
			}
			screen->item_count = placed;
		}
		/* (a screen of many panes: no more panes than items - the layouts'
		second four are another controller's) */
		if (screen->panes > screen->item_count && index != H2_MENU_SCREEN_PCR)
			screen->panes = (short)screen->item_count;
	}
	/* (HALO_H2_MENU_STRINGS: a screen's string list's names, its items' ids to be) */
	if (getenv("HALO_H2_MENU_STRINGS"))
	{
		long q;

		for (q = 0; q < strings; q++)
		{
			unsigned long id = 0;
			char words[128], name[96];

			if (h2_cache_localized_string(cache, 0, first + q, &id, words, sizeof(words)) && h2_cache_string(cache, id, name, sizeof(name)))
				platform_log("h2 menu: %s string %s: %s", screen->name, name, words);
		}
	}
	if (h2_map_source_layout(cache)->menu_units < 2 && index == H2_MENU_SCREEN_LIVE)
		h2m_xbox_laid_out(menu, screen, first_bitmap, first_text);
	platform_log("h2 menu: %s: header \"%s\", %ld items, list at %d %d (%d visible, skin %d)", screen->name, screen->header,
		screen->item_count, screen->list_x, screen->list_y, screen->list_visible, screen->list_skin);
	return TRUE;
}

/* the choice dialog's questions (the shared UI globals' dialog groups, wigl
0x88, 0x28 each: their string list 0x8, their default title, message and two
answers' string ids 0x10.., their dialogs 0x20 - 0x18 each: title 0x8,
message 0xC, first answer 0x10, second 0x14, a zero the group's default):
the ones this menu asks, by their message's name */
static char const *const h2m_dialog_names[] =
{
	"error_confirm_restart_level",
	"error_confirm_quit_single_player",
	"confirm_lose_progress",
	"confirm_exit_game_session",
};

H2_ALIGN static void h2m_dialogs(struct build *build, struct h2_menu_file *menu)
{
	struct h2_cache *cache = build->cache;
	long wigl = NONE, group_count, g, k;
	struct h2_cache_tag globals;
	unsigned long groups;

	menu->dialog_count = 0;
	for (k = 0; k < h2_cache_tag_count(cache) && wigl == NONE; k++)
	{
		struct h2_cache_tag c;

		if (h2_cache_tag_get(cache, k, &c) && c.group_tag == 'wigl')
			wigl = k;
	}
	if (wigl == NONE || !h2_cache_tag_get(cache, wigl, &globals) ||
		!h2_cache_block(cache, globals.address + H2M_WIGL_DIALOG_GROUPS, H2M_DIALOG_GROUP_SIZE, &group_count, &groups))
	{
		return;
	}
	for (g = 0; g < group_count; g++)
	{
		unsigned char const *group = h2_cache_at(cache, groups + H2M_DIALOG_GROUP_SIZE * g, H2M_DIALOG_GROUP_SIZE);
		long first = 0, strings = 0, dialog_count, d;
		unsigned long dialogs;

		if (!group || !h2_cache_block(cache, groups + H2M_DIALOG_GROUP_SIZE * g + 0x20, H2M_DIALOG_SIZE, &dialog_count, &dialogs))
			continue;
		h2m_string_list(cache, h2_cache_reference(cache, groups + H2M_DIALOG_GROUP_SIZE * g + 8), &first, &strings);
		for (d = 0; d < dialog_count && menu->dialog_count < H2_MENU_MAXIMUM_DIALOGS; d++)
		{
			unsigned char const *dialog = h2_cache_at(cache, dialogs + H2M_DIALOG_SIZE * d, H2M_DIALOG_SIZE);
			struct h2_menu_file_dialog *made = &menu->dialogs[menu->dialog_count];
			char name[96];
			int word;

			name[0] = 0;
			if (!dialog || !h2_cache_string(cache, read32(dialog + 0xC), name, sizeof(name)))
				continue;
			for (k = 0; k < (long)NUMBEROF(h2m_dialog_names) && strcmp(h2m_dialog_names[k], name); k++)
				;
			if (k >= (long)NUMBEROF(h2m_dialog_names))
				continue;
			memset(made, 0, sizeof(*made));
			snprintf(made->name, sizeof(made->name), "%s", name);
			for (word = 0; word < 4; word++)
			{
				unsigned long id = read32(dialog + 8 + 4 * word);
				char words[H2_MENU_DESCRIPTION];

				if (!id)
					id = read32(group + 0x10 + 4 * word);
				h2m_words(cache, first, strings, id, NULL, words, sizeof(words));
				if (word == 0)
					snprintf(made->title, sizeof(made->title), "%s", words);
				else if (word == 1)
					snprintf(made->message, sizeof(made->message), "%s", words);
				else
					snprintf(made->choices[word - 2], sizeof(made->choices[0]), "%s", words);
			}
			if (!made->message[0] || !made->choices[0][0] || !made->choices[1][0])
				continue;
			platform_log("h2 menu: dialog %s: \"%s\", \"%s\" or \"%s\"", made->name, made->title, made->choices[0], made->choices[1]);
			menu->dialog_count++;
		}
	}
}

/* the menu file made: the main menu's map only */
/* whether the build's map is Halo 2's main menu (mainmenu.map) */
H2_ALIGN static boolean h2m_main_menu(struct build *build)
{
	return !strcmp(h2_cache_scenario_path(build->cache), "scenarios\\ui\\mainmenu\\mainmenu");
}

/* (a map source whose menus are laid out at a fraction of MCC's units - the
Xbox's 640x480 screens and fonts, h2_map_source.h menu_units -) the made
menu's units made MCC's, which h2_menu.c draws in: every position, bound
and offset, each image's render scale and each font's metrics times `units`,
its glyphs drawn that many units a pixel */
H2_ALIGN static void h2m_units(struct h2_menu_file *menu, short units)
{
	long k, i, j;

#define H2M_TIMES(value) ((value) = (short)((value) * units))
	menu->units = units;
	if (units <= 1)
		return;
	for (k = 0; k < menu->bitmap_count && k < H2_MENU_MAXIMUM_BITMAPS; k++)
	{
		struct h2_menu_file_bitmap *b = &menu->bitmaps[k];

		/* (a widget off the screen - 9999 - stays off it) */
		if (b->x != 9999)
			H2M_TIMES(b->x);
		if (b->y != 9999)
			H2M_TIMES(b->y);
		for (i = 0; i < 2; i++)
			b->scale[i] = (b->scale[i] > 0.0f ? b->scale[i] : 1.0f) * (float)units;
	}
	for (k = 0; k < menu->text_count && k < H2_MENU_MAXIMUM_TEXTS; k++)
	{
		for (i = 0; i < 4; i++)
		{
			if (menu->texts[k].bounds[i] != 9999)
				H2M_TIMES(menu->texts[k].bounds[i]);
		}
	}
	for (k = 0; k < menu->font_count && k < H2_MENU_MAXIMUM_FONTS; k++)
	{
		struct h2_menu_file_font *f = &menu->fonts[k];

		H2M_TIMES(f->ascent);
		H2M_TIMES(f->descent);
		H2M_TIMES(f->leading);
		for (i = 0; i < H2_MENU_GLYPHS + H2_MENU_MEDAL_GLYPHS; i++)
		{
			struct h2_menu_file_glyph *g = i < H2_MENU_GLYPHS ? &f->glyphs[i] : &f->medals[i - H2_MENU_GLYPHS];

			H2M_TIMES(g->advance);
			H2M_TIMES(g->origin_x);
			H2M_TIMES(g->origin_y);
			g->scale = units;
		}
	}
	for (k = 0; k < menu->motion_count && k < H2_MENU_MAXIMUM_MOTIONS; k++)
	{
		struct h2_menu_file_motion_keys *m[2] = { &menu->motions[k].in, &menu->motions[k].out };

		for (j = 0; j < 2; j++)
		{
			for (i = 0; i < H2_MENU_MOTION_KEYFRAMES; i++)
			{
				m[j]->x[i] *= (float)units;
				m[j]->y[i] *= (float)units;
			}
		}
	}
	for (k = 0; k < menu->skin_count && k < H2_MENU_MAXIMUM_SKINS; k++)
	{
		H2M_TIMES(menu->skins[k].item_height);
		for (i = 0; i < H2_MENU_MAXIMUM_ANIMATIONS; i++)
		{
			for (j = 0; j < 2; j++)
			{
				menu->skins[k].animations[i].x[j] *= (float)units;
				menu->skins[k].animations[i].y[j] *= (float)units;
			}
		}
		for (i = 0; i < 2; i++)
		{
			H2M_TIMES(menu->skins[k].arrow_offsets[i][0]);
			H2M_TIMES(menu->skins[k].arrow_offsets[i][1]);
		}
	}
	for (k = 0; k < H2_MENU_SCREENS; k++)
	{
		struct h2_menu_file_screen *screen = &menu->screens[k];

		H2M_TIMES(screen->list_x);
		H2M_TIMES(screen->list_y);
		H2M_TIMES(screen->player_x);
		H2M_TIMES(screen->player_y);
		H2M_TIMES(screen->player_step);
		for (i = 0; i < H2_MENU_LOBBY_TEXTS; i++)
		{
			for (j = 0; j < 4; j++)
				H2M_TIMES(screen->lobby_text[i][j]);
		}
		for (i = 0; i < screen->tab_count && i < H2_MENU_MAXIMUM_TABS; i++)
		{
			for (j = 0; j < 4; j++)
				H2M_TIMES(screen->tabs[i].bounds[j]);
			H2M_TIMES(screen->tabs[i].offset[0]);
			H2M_TIMES(screen->tabs[i].offset[1]);
		}
	}
	for (k = 0; k < menu->key_count && k < H2_MENU_MAXIMUM_KEYS; k++)
	{
		for (i = 0; i < 4; i++)
			H2M_TIMES(menu->keys[k].bounds[i]);
	}
#undef H2M_TIMES
}

/* the menu made into `menu` from the build's map, its bitmaps the build's
(bitmap_made: "h2\menu\..."): a level's pause screen and the HUD titles'
fonts, or the main menu's screens (the lobby's art among them), for
h2_menu_make_loaded: the menu and its bitmaps in memory, no file */
H2_ALIGN static void h2_menu_make_into(struct build *build, struct h2_menu_file *menu)
{
	struct h2_cache *cache = build->cache;
	char fonts[1024];
	boolean have_fonts, at_load = h2m.at_load, lobby = h2m.lobby;
	long k;

	boolean main_menu = h2m_main_menu(build);

	/* (HALO_H2_HUD_STRINGS: the HUD's messages' strings logged, by id) */
	if (getenv("HALO_H2_HUD_STRINGS"))
	{
		long first, count, q;

		h2m_string_list(cache, h2_cache_tag_find(cache, 'unic', getenv("HALO_H2_HUD_STRINGS")), &first, &count);
		for (q = 0; q < count; q++)
		{
			unsigned long id = 0;
			char words[256], name[96];

			if (h2_cache_localized_string(cache, 0, first + q, &id, words, sizeof(words)) &&
				h2_cache_string(cache, id, name, sizeof(name)))
				platform_log("hud string %s: %s", name, words);
		}
	}

	memset(&h2m, 0, sizeof(h2m));
	h2m.at_load = at_load;
	h2m.lobby = lobby;
	menu->signature = H2_MENU_FILE_SIGNATURE;
	menu->version = H2_MENU_FILE_VERSION;
	have_fonts = h2m_fonts_directory(build, fonts, sizeof(fonts));
	h2m_motions(build, menu);
	if (!have_fonts)
		platform_log("h2 menu: no h2_fonts folder beside the maps (HALO_H2_FONTS names one): no words drawn");
	/* (another level: its pause only - shared.map's screen, as the level's
	tags list it) */
	if (!main_menu)
	{
		short pause = build->multiplayer ? H2_MENU_SCREEN_MP_PAUSE : H2_MENU_SCREEN_SP_PAUSE;

		if (have_fonts)
		{
			h2m_screen(build, menu, fonts, pause);
			/* (the pause's Settings: Halo 2's in-game controller settings and
			the screens its rows open) */
			{
				static short const settings[] =
				{
					H2_MENU_SCREEN_CONTROLLER, H2_MENU_SCREEN_LOOK_SENSITIVITY, H2_MENU_SCREEN_INVERT_LOOK, H2_MENU_SCREEN_VIBRATION,
					H2_MENU_SCREEN_THUMBSTICKS, H2_MENU_SCREEN_BUTTONS, H2_MENU_SCREEN_RESTORE_CONTROLLER, H2_MENU_SCREEN_AUTO_CENTER,
				};
				char const *name;

				if (h2m_screen_tag(cache, H2_MENU_SCREEN_CONTROLLER, &name) != NONE)
				{
					for (k = 0; k < (long)NUMBEROF(settings); k++)
						h2m_screen(build, menu, fonts, settings[k]);
				}
			}
			/* (the choice dialog, and the questions the pause asks in it) */
			if (h2m_screen(build, menu, fonts, H2_MENU_SCREEN_CONFIRM))
				h2m_dialogs(build, menu);
			/* (the HUD's titles' faces - the location cards' Handel Gothic,
			the chapter titles' Conduit (font table 2 and 9) -, drawn by
			h2_script_text.c through h2_menu_hud_text) */
			h2m_font(build, menu, fonts, 2);
			h2m_font(build, menu, fonts, 9);
		}
		platform_log("h2 menu: the pause %s: %ld items, %ld bitmaps, %ld texts", h2m_screen_names[pause],
			menu->screens[pause].item_count, menu->bitmap_count, menu->text_count);
		h2m_units(menu, h2_map_source_layout(cache)->menu_units);
		return;
	}
	/* (the lobby and the game shell's background first, their images kept
	for the art file as they are made) */
	h2m.keep = TRUE;
	h2m_screen(build, menu, have_fonts ? fonts : NULL, H2_MENU_SCREEN_LOBBY);
	/* (the game shell's background: its frame - the header's bar, the
	panels' edges, the buttons' bar - and its scrolling bands) */
	{
		long wgit = h2_cache_tag_find(cache, 'wgit', "ui\\screens\\game_shell\\main_menu_screen\\game_shell_background");
		struct h2_cache_tag t;
		long count;
		unsigned long panes, blocks;

		if (wgit != NONE && h2_cache_tag_get(cache, wgit, &t) &&
			h2_cache_block(cache, t.address + H2M_WGIT_PANES, H2M_PANE_SIZE, &count, &panes) && count > 0 &&
			h2_cache_block(cache, panes + H2M_PANE_BITMAPS, H2M_BITMAP_SIZE, &count, &blocks))
		{
			h2m_bitmaps(build, menu, blocks, count, H2_MENU_OWNER_BACKGROUND);
		}
	}
	/* (CAMPAIGN OPTIONS' images kept with them - its look is FRIENDS',
	opened over the lobby with its Y -: made before the screens that share
	its frame, which would have made them not kept) */
	h2m_screen(build, menu, have_fonts ? fonts : NULL, H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
	h2m.keep = FALSE;
	for (k = 0; k < H2_MENU_SCREEN_MP_PAUSE; k++)
	{
		if (k != H2_MENU_SCREEN_LOBBY)
			h2m_screen(build, menu, have_fonts ? fonts : NULL, (short)k);
	}
	h2m_screen(build, menu, have_fonts ? fonts : NULL, H2_MENU_SCREEN_SUBTITLES);
	h2m_screen(build, menu, have_fonts ? fonts : NULL, H2_MENU_SCREEN_KEYBOARD);
	h2m_screen(build, menu, have_fonts ? fonts : NULL, H2_MENU_SCREEN_ERROR);
	h2m_screen(build, menu, have_fonts ? fonts : NULL, H2_MENU_SCREEN_BROWSER);
	h2m_screen(build, menu, have_fonts ? fonts : NULL, H2_MENU_SCREEN_START);
	for (k = H2_MENU_SCREEN_VIBRATION; k < H2_MENU_SCREENS; k++)
	{
		/* (the postgame report's images kept with the lobby's
		art - it is drawn over a game's end, as the lobby is) */
		h2m.keep = k == H2_MENU_SCREEN_PCR;
		h2m_screen(build, menu, have_fonts ? fonts : NULL, (short)k);
		h2m.keep = FALSE;
	}
	/* (its music: the main menu's looping sound) */
	for (k = 0; k < h2_cache_tag_count(cache); k++)
	{
		struct h2_cache_tag c;

		if (h2_cache_tag_get(cache, k, &c) && c.group_tag == 'lsnd' && strstr(h2_cache_tag_name(cache, k), "main_menu_music"))
		{
			snprintf(menu->music, sizeof(menu->music), "%s", h2_cache_tag_name(cache, k));
			break;
		}
	}
	/* (the scene's grade: the desaturate screen effect's shader (the
	effect's at 0x44) - its postprocess definition's (0x20) first pixel
	constant (0x0C, a colour as B, G, R, A bytes) */
	{
		long effect = h2_cache_tag_find(cache, 'egor', "effects\\screen_effects\\desaturate"), shader, count;
		struct h2_cache_tag e, sh;
		unsigned long definitions, constants;
		unsigned char const *p;

		if (effect != NONE && h2_cache_tag_get(cache, effect, &e) &&
			(shader = h2_cache_tag_from_handle(cache, h2_cache_read32(cache, e.address + 0x44))) != NONE &&
			h2_cache_tag_get(cache, shader, &sh) &&
			h2_cache_block(cache, sh.address + 0x20, 0x7C, &count, &definitions) && count > 0 &&
			h2_cache_block(cache, definitions + 0x0C, 4, &count, &constants) && count > 0 &&
			(p = h2_cache_at(cache, constants, 4)) != NULL)
		{
			menu->grade[0] = p[2] / 255.0f;
			menu->grade[1] = p[1] / 255.0f;
			menu->grade[2] = p[0] / 255.0f;
			menu->grade[3] = 1.0f;
			platform_log("h2 menu: the scene graded to %.3f %.3f %.3f (the desaturate screen effect)", menu->grade[0],
				menu->grade[1], menu->grade[2]);
		}
	}
	/* (the screens join by code and OptiMatch would take, if the map has
	them: the Xbox's virtual keyboard, Halo 2's PC game browser) */
	{
		static char const *const wanted[] =
		{
			"ui\\screens\\game_shell\\virtual_keyboard\\virtual_keyboard",
			"ui\\screens\\game_shell\\live_game_browser\\live_game_browser",
		};
		long w;

		for (w = 0; w < (long)NUMBEROF(wanted); w++)
			platform_log("h2 menu: %s %s (%s)", wanted[w], h2_cache_tag_find(cache, 'wgit', wanted[w]) != NONE ? "is there" :
				"is not there", h2_cache_name(cache));
	}
	platform_log("h2 menu: %ld bitmaps (%ld images), %ld texts, %ld fonts, %ld skins", menu->bitmap_count, h2m.count,
		menu->text_count, menu->font_count, menu->skin_count);
	h2m_units(menu, h2_map_source_layout(cache)->menu_units);
}

/* (a level being made - the builder's, and the direct make's) nothing of
the menu: it, its bitmaps and the lobby's art are made from the map when
they are wanted (h2_menu_make_loaded), no menu file, art file or bitmaps in
the level */
H2_ALIGN static void h2_menu_make(struct build *build)
{
	(void)build;
}

/* (h2_menu.c, HALO_H2_MENU_AT_LOAD) a loaded level's menu made from its
MCC map as it is wanted, in memory: the menu (as its .h2menu file would
hold it) into `menu`, and each of its bitmaps - the pause menu's dialog
panes and fonts' pages, or the main menu's screens' (mainmenu.map: the main
menu scene's, and the lobby's) - A8R8G8B8 on a power-of-two canvas, linear
(the texture's own order; the level's tags hold them swizzled) - handed to
`texture` as it is made, its pixels let go once it returns (what:
H2_MENU_MADE_TEXTURES every bitmap's; _LAZY the fonts' - the main menu
scene's, whose screens' images are tens of MB: each image handed to `lazy`,
its map, tag and image, to be made when it is first drawn
(h2_menu_image_make); _ART the lobby's: its fonts', and its art's images -
mainmenu.map's lobby screen and the game shell's background, as the art file
holds them, halved past 1024 - to `lazy` as _LAZY's); FALSE when
anything fails (the textures given so far the caller's to let go), and the
level's own file and bitmaps are used */
H2_ALIGN boolean h2_menu_make_loaded(char const *map_name, short what, struct h2_menu_file *menu, h2_menu_texture_proc texture,
	h2_menu_lazy_proc lazy, void *context, long *image_count)
{
	char const *directory = map_name ? h2_maps_directory_of(map_name) : NULL;
	char why[160];
	struct h2_cache *cache;
	struct build *build;
	long i;
	boolean ok;

	*image_count = 0;
	why[0] = 0;
	if (!directory || !h2_level_is_halo2_map(directory, map_name) || !(cache = h2_cache_open(directory, map_name, why, sizeof(why))))
	{
		platform_log("h2 menu: %s: its map can't be read (%s)", map_name ? map_name : "(none)",
			!directory ? "no Halo 2 maps folder" : why[0] ? why : "not a Halo 2 map");
		return FALSE;
	}
	if (!(build = calloc(1, sizeof(*build))))
	{
		h2_cache_close(cache);
		return FALSE;
	}
	build->cache = cache;
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	/* (made during the play: the map's inflated pieces to a budget, in the
	memory window, let go as the cache is closed - the open is the level's
	kept one (h2_cache.h), which would hold them through the play
	otherwise; as h2_hud.c's events' read) */
	h2_cache_segment_memory(cache, h2_level_window_alloc, h2_level_window_free);
	h2_cache_segment_budget(cache, 2048UL * 1024UL);
#endif
	{
		struct h2_cache_tag scenario;
		long netgame = 0;
		unsigned long items;

		build->multiplayer = h2_cache_tag_get(cache, h2_cache_scenario_tag(cache), &scenario) &&
			h2_cache_block(cache, scenario.address + 0x120, 0x90, &netgame, &items) && netgame > 0;
	}
	memset(menu, 0, sizeof(*menu));
	memset(&h2m, 0, sizeof(h2m));
	memset(&h2m_texture, 0, sizeof(h2m_texture));
	h2m_texture.proc = texture;
	h2m_texture.lazy = lazy;
	h2m_texture.context = context;
	h2m_texture.what = what;
	h2m.at_load = TRUE;
	h2m.lobby = what == H2_MENU_MADE_ART;
	h2_menu_make_into(build, menu);
	h2m.at_load = FALSE;
	h2m.lobby = FALSE;
	/* (the lobby's: its images made when first drawn - only its font pages
are textures now, and with no h2_fonts folder there are none) */
	ok = build->bitmap_count > 0 && !h2m_texture.failed && (what == H2_MENU_MADE_TEXTURES ? h2m_texture.given == build->bitmap_count :
		what == H2_MENU_MADE_ART || h2m_texture.given > 0);
	*image_count = h2m_texture.given;
	if (ok)
		platform_log("h2 menu: %s: %ld bitmaps, %lu KB, made at load from the MCC map (no file)", map_name, h2m_texture.given,
			h2m_texture.bytes / 1024);
	else
		platform_log("h2 menu: %s: NOT made at load (%ld of %ld bitmaps made textures): the level's own file and bitmaps are used",
			map_name, h2m_texture.given, build->bitmap_count);
	memset(&h2m_texture, 0, sizeof(h2m_texture));
	for (i = 0; i < build->bitmap_count; i++)
	{
		if (build->bitmaps[i].pixels)
			free(build->bitmaps[i].pixels);
		if (build->bitmaps[i].sidecar_pixels)
			free(build->bitmaps[i].sidecar_pixels);
	}
	if (build->bitmaps)
		free(build->bitmaps);
	free(build);
	h2_cache_close(cache);
	return ok;
}

/* (h2_menu.c) an MCC map opened for menu images made when first drawn,
on the game thread: its inflated pieces to a budget in the memory window,
let go at the close (as h2_menu_make_loaded's); NULL if not */
H2_ALIGN struct h2_cache *h2_menu_image_cache_open(char const *map_name)
{
	char const *directory = map_name ? h2_maps_directory_of(map_name) : NULL;
	char why[160];
	struct h2_cache *cache;

	if (!directory || !(cache = h2_cache_open(directory, map_name, why, sizeof(why))))
		return NULL;
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	h2_cache_segment_memory(cache, h2_level_window_alloc, h2_level_window_free);
	h2_cache_segment_budget(cache, 2048UL * 1024UL);
#endif
	return cache;
}

H2_ALIGN void h2_menu_image_cache_close(struct h2_cache *cache)
{
	h2_cache_close(cache);
}

/* (h2_menu.c) one menu image made as h2_menu_make_loaded would have made it
- the canvas h2m_image makes; halve: as the lobby's art file holds it - and
handed to texture under path: FALSE if not */
H2_ALIGN boolean h2_menu_image_make(struct h2_cache *cache, long bitmap_tag, short image, boolean halve, char const *path,
	h2_menu_texture_proc texture, void *context)
{
	/* (port: the level builder's state, megabytes - on the heap, not the
	game thread's stack, which it ran past at the main menu's first draw) */
	struct build *build = calloc(1, sizeof(*build));
	unsigned long w, h, cw, ch, hw, hh;
	unsigned char *canvas = NULL, *halved = NULL;
	boolean ok;

	if (!build)
		return FALSE;
	build->cache = cache;
	ok = cache && h2m_canvas(build, bitmap_tag, image, &w, &h, &cw, &ch, &canvas);
	free(build);
	if (!ok)
		return FALSE;
	if (halve && !(halved = h2m_halved(canvas, cw, ch, &hw, &hh)))
	{
		free(canvas);
		return FALSE;
	}
	ok = halved ? texture(context, path, (unsigned short)hw, (unsigned short)hh, halved) :
		texture(context, path, (unsigned short)cw, (unsigned short)ch, canvas);
	if (halved)
		free(halved);
	free(canvas);
	return ok;
}

/* a Halo 2 level's own name: a multiplayer map's level data's, a campaign
level's description's "name" (NULL: not a Halo 2 map of that folder);
the last few kept */
char const *h2_level_title(char const *maps_directory, char const *name)
{
	static struct
	{
		char directory[256], name[64], title[H2_MENU_WORDS];
	} kept[8];
	static int next;
	char why[H2_CACHE_WHY_SIZE], description[H2_MENU_DESCRIPTION];
	struct h2_cache *level;
	int i;
	long k;

	if (!maps_directory || !maps_directory[0] || !name || !name[0])
		return NULL;
	for (i = 0; i < (int)NUMBEROF(kept); i++)
	{
		if (kept[i].name[0] && !strcmp(kept[i].directory, maps_directory) && !strcmp(kept[i].name, name))
			return kept[i].title[0] ? kept[i].title : NULL;
	}
	i = next++ % (int)NUMBEROF(kept);
	snprintf(kept[i].directory, sizeof(kept[i].directory), "%s", maps_directory);
	snprintf(kept[i].name, sizeof(kept[i].name), "%s", name);
	kept[i].title[0] = 0;
	if (!h2_level_is_halo2_map(maps_directory, name) || !(level = h2_cache_open(maps_directory, name, why, sizeof(why))))
		return NULL;
	if (!h2m_multiplayer_level(level, kept[i].title, sizeof(kept[i].title), description, sizeof(description), NULL, NULL))
	{
		for (k = 0; k < h2_cache_tag_count(level) && !kept[i].title[0]; k++)
		{
			struct h2_cache_tag t;
			long first, count;

			if (h2_cache_tag_get(level, k, &t) && t.group_tag == 'unic' &&
				!strncmp(h2_cache_tag_name(level, k), "scenarios\\descriptions\\", 23))
			{
				h2m_string_list(level, k, &first, &count);
				h2m_words(level, first, count, 0, "name", kept[i].title, sizeof(kept[i].title));
			}
		}
	}
	h2_cache_close(level);
	return kept[i].title[0] ? kept[i].title : NULL;
}

/* a Halo 2 campaign level's own description (its scenarios\descriptions
string list's "description"), the first line or two of the story it tells:
TRUE with the text in `out`; the last few kept */
boolean h2_level_description(char const *maps_directory, char const *name, char *out, long out_size)
{
	static struct
	{
		char directory[256], name[64], text[H2_MENU_DESCRIPTION];
	} kept[24];
	static int next;
	char why[H2_CACHE_WHY_SIZE];
	struct h2_cache *level;
	int i;
	long k;

	if (out_size > 0)
		out[0] = 0;
	if (!maps_directory || !maps_directory[0] || !name || !name[0] || out_size <= 0)
		return FALSE;
	for (i = 0; i < (int)NUMBEROF(kept); i++)
	{
		if (kept[i].name[0] && !strcmp(kept[i].directory, maps_directory) && !strcmp(kept[i].name, name))
		{
			snprintf(out, (size_t)out_size, "%s", kept[i].text);
			return kept[i].text[0] != 0;
		}
	}
	i = next++ % (int)NUMBEROF(kept);
	snprintf(kept[i].directory, sizeof(kept[i].directory), "%s", maps_directory);
	snprintf(kept[i].name, sizeof(kept[i].name), "%s", name);
	kept[i].text[0] = 0;
	if (h2_level_is_halo2_map(maps_directory, name) && (level = h2_cache_open(maps_directory, name, why, sizeof(why))) != NULL)
	{
		for (k = 0; k < h2_cache_tag_count(level) && !kept[i].text[0]; k++)
		{
			struct h2_cache_tag t;
			long first, count;

			if (h2_cache_tag_get(level, k, &t) && t.group_tag == 'unic' &&
				!strncmp(h2_cache_tag_name(level, k), "scenarios\\descriptions\\", 23))
			{
				h2m_string_list(level, k, &first, &count);
				h2m_words(level, first, count, 0, "description", kept[i].text, sizeof(kept[i].text));
			}
		}
		h2_cache_close(level);
	}
	snprintf(out, (size_t)out_size, "%s", kept[i].text);
	return kept[i].text[0] != 0;
}

/* ---- a map's picture for the other menus (h2_map_picture.c) */

/* the picture of the maps folder's Halo 2 map `name` - a multiplayer map's
own, its level data's bitmap; a campaign level's map shot -, decoded as
h2m_image decodes the menu's images (formats 10 and 11, B8G8R8A8), the
caller frees; NULL when the map, its picture or a decodable image is not
there, `why` saying which */
H2_ALIGN unsigned char *h2_level_map_picture_read(char const *maps_directory, char const *name, boolean campaign, long *width,
	long *height, char *why, long why_size)
{
	char opened[H2_CACHE_WHY_SIZE];
	struct h2_cache *level = h2_cache_open(maps_directory, name, opened, sizeof(opened));
	struct h2_cache_tag t;
	long picture = NONE, count;
	unsigned long images, reference, size, got = 0, w, h, image_size, image_reference, image_bytes;
	unsigned char const *header;
	unsigned short format;
	unsigned char *pixels;

	*width = *height = 0;
	if (!level)
	{
		snprintf(why, (size_t)why_size, "%s", opened);
		return NULL;
	}
	if (campaign)
		picture = h2m_campaign_level_picture(level);
	else
	{
		char words[H2_MENU_WORDS], description[H2_MENU_DESCRIPTION];
		long sort_order = 0;

		h2m_multiplayer_level(level, words, sizeof(words), description, sizeof(description), &picture, &sort_order);
	}
	image_size = h2_map_source_layout(level)->bitmap_data_size;
	image_reference = h2_map_source_layout(level)->bitmap_data_reference;
	image_bytes = h2_map_source_layout(level)->bitmap_data_bytes;
	if (picture == NONE || !h2_cache_tag_get(level, picture, &t) || !h2_cache_block(level, t.address + 0x44, image_size, &count, &images) ||
		count < 1 || !(header = h2_cache_at(level, images, image_size)))
	{
		snprintf(why, (size_t)why_size, "no picture in the map");
		h2_cache_close(level);
		return NULL;
	}
	w = (unsigned short)read16(header + 4);
	h = (unsigned short)read16(header + 6);
	format = (unsigned short)read16(header + 0xC);
	reference = read32(header + image_reference);
	size = read32(header + image_bytes);
	if (!w || !h || w > H2M_MAXIMUM_IMAGE || h > H2M_MAXIMUM_IMAGE || !(format == 10 || format == 11))
	{
		snprintf(why, (size_t)why_size, "%s: image %lux%lu format %d", h2_cache_tag_name(level, picture), w, h, format);
		h2_cache_close(level);
		return NULL;
	}
	/* (an Xbox map's picture: its texels' rows 64 bytes apart - 220 wide -
	or swizzled, made linear by the map source) */
	if (!h2_map_source_has(level, _h2_map_feature_textures_dat))
	{
		struct h2_map_bitmap_image source;

		pixels = h2_map_source_bitmap_image(level, t.address, 0, &source) ? h2_map_source_bitmap_bgra(level, &source) : NULL;
		got = pixels ? w * h * 4 : 0;
	}
	else
		pixels = h2_cache_texture_read(level, reference, size, &got);
	h2_cache_close(level);
	if (!pixels || got < w * h * 4)
	{
		free(pixels);
		snprintf(why, (size_t)why_size, "the picture's pixels not read (%lu of %lu bytes)", got, w * h * 4);
		return NULL;
	}
	*width = (long)w;
	*height = (long)h;
	why[0] = 0;
	return pixels;
}

#else

/* (built alone: nothing - h2_level.c compiles it) */
typedef int h2_menu_make_compiled_in_h2_level;

#endif /* H2_LEVEL_INTERNAL */
