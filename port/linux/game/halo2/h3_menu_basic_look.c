/*
H3_MENU_BASIC_LOOK.C

The basic front end's Halo 3 look (h3_menu_basic.c draws the screens; this
draws what is behind and around them). MCC's Halo 3 ships no mainmenu.map,
so none of the Xbox 360's menu scene or screens are there; what the
multiplayer maps still hold of Halo 3's interface is used instead, read
from the player's own files when the front end first shows, nothing kept
in any file:

- the background: a space scene made of a multiplayer level's sky
  pictures - Snowbound's stars and its great planet, Valhalla's (construct)
  nebula -, drifting slowly as the 360's menu camera does, under
  start_menu_background's dark wash;
- the highlight band of a focused row: ui\halox\common\common_bitmaps\
  selection_bkd, tinted Halo 3's menu blue;
- the lobby: ui\halox\pregame_lobby's line between the options and the
  roster, and the player's emblem (common_bitmaps\emblems: the profile's
  icon and background, h3_appearance.h) in the profile's colors - its
  background the armor's primary color, its icon white over the armor's
  secondary color.

The text stays the overlay's (MCC's maps\fonts hold only the button icons,
not Halo 3's text faces), the Halo 3 logo is the title face's (no logo
picture is in MCC's files). What is drawn where, and what the screens do,
is the basic front end's as before.

HALO_H3_BASIC_PLAIN=1: none of it, the plain panel as before.
HALO_H3_BASIC_LOOK_LOG=1: each picture read, logged.
*/

#include "cseries.h"
#include "h3_cache.h"
#include "h3_level.h"
#include "h3_appearance.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(HALO_GAME_BROWSER) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
#include "../../src/ui_overlay.h"
#define H3BL_DRAWN 1
#else
#define H3BL_DRAWN 0
#endif

#include "h3_menu_basic_look.h"
#include "halo2_mode.h"

#if !H3BL_DRAWN

boolean h3_menu_basic_look_on(void) { return FALSE; }
void h3_menu_basic_look_backdrop(void) {}
void h3_menu_basic_look_panel(float x, float y, float width, float height, float header) { (void)x; (void)y; (void)width; (void)height; (void)header; }
boolean h3_menu_basic_look_band(float x, float y, float width, float height) { (void)x; (void)y; (void)width; (void)height; return FALSE; }
boolean h3_menu_basic_look_line(float x, float y, float width) { (void)x; (void)y; (void)width; return FALSE; }
void h3_menu_basic_look_title(float x, float y, float size, char const *text) { (void)x; (void)y; (void)size; (void)text; }
float h3_menu_basic_look_roster_own(float x, float y, float width, float height) { (void)x; (void)y; (void)width; (void)height; return 0.0f; }
void h3_menu_basic_look_card(float x, float y, float size) { (void)x; (void)y; (void)size; }

#else

/* (the dump's file is the host's, not Halo 2 mode's kept-in-memory files: h2_port.h) */
#undef fopen
/* (the C library's heap, as h3_menu_scene.c's: this engine's free halts on NULL) */
#undef malloc
#undef free
#undef calloc
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
void h3_bitmaps_read_rgba(struct h3_cache *cache, long const *tags, long count, unsigned char **pixels, unsigned long *widths,
	unsigned long *heights);
void h3_bitmap_image_read_rgba(struct h3_cache *cache, long tag, long image, unsigned char **pixels, unsigned long *width,
	unsigned long *height);
void h3_bitmap_free(unsigned char *pixels);
long halo_screen_width(void);

/* ---------- constants */

enum
{
	/* the pictures read */
	_look_stars = 0,
	_look_planet,
	_look_nebula,
	_look_wash,
	_look_top,
	_look_band,
	_look_line,
	_look_stripes,
	NUMBER_OF_LOOK_PICTURES,

	/* (the most texels a picture is kept with, a side: larger ones halved) */
	LOOK_LARGEST = 1024,
	/* the overlay's art keys (ui_overlay_art), one a picture, and the emblem's */
	LOOK_ART_KEY = 0x48334C00,
	LOOK_EMBLEM_KEY = 0x48334C40,
	LOOK_FADE_KEY = 0x48334C3F,
	/* (the wash's fade to the right: its texels across) */
	LOOK_FADE_WIDTH = 64,
};

/* where each picture is read from: a multiplayer map (the first of its list in the player's files) and the tag */
static struct
{
	char const *maps[3];
	char const *tag;
} const look_sources[NUMBER_OF_LOOK_PICTURES] =
{
	{ { "snowbound", "riverworld", NULL }, "levels\\multi\\snowbound\\sky\\bitmaps\\stars" },
	{ { "snowbound", NULL, NULL }, "levels\\multi\\snowbound\\sky\\bitmaps\\planet_huge" },
	{ { "construct", NULL, NULL }, "levels\\solo\\070_waste\\sky\\bitmaps\\nebula_far" },
	{ { "snowbound", "construct", "guardian" }, "ui\\halox\\start_menu\\start_menu_background" },
	{ { "snowbound", "construct", "guardian" }, "ui\\halox\\start_menu\\start_menu_top" },
	{ { "snowbound", "construct", "guardian" }, "ui\\halox\\game_details\\list_hilite_ui" },
	{ { "snowbound", "construct", "guardian" }, "ui\\halox\\pregame_lobby\\line_ui" },
	{ { "snowbound", "construct", "guardian" }, "ui\\halox\\common\\roster\\roster_flashy_ui" },
};

/* whether a look's map is the stock map of its name: a custom map whose file
has that name (an MCC Workshop item's) has its own pictures, not the stock
map's (halo2_mode_map_custom) */
static boolean look_map_stock(char const *name)
{
	return !halo2_mode_map_custom(name);
}

/* ---------- globals */

static struct
{
	boolean read;
	boolean plain;
	unsigned char *pixels[NUMBER_OF_LOOK_PICTURES];
	unsigned long width[NUMBER_OF_LOOK_PICTURES], height[NUMBER_OF_LOOK_PICTURES];
	unsigned long shown_at;
	/* the wash made to fade out to the right (its alpha falling across) */
	unsigned char *fade;
	unsigned long fade_height;
	/* the emblem's sheet images read (fg, bg) and the emblem made from them in the profile's colors */
	struct h3_appearance emblem_of;
	boolean emblem_known;
	unsigned char *emblem;
	unsigned long emblem_side;
	int emblem_key;
	long emblem_serial;
} look;

/* ---------- private code */

static boolean look_logging(void)
{
	char const *v = getenv("HALO_H3_BASIC_LOOK_LOG");

	return v && v[0] == '1';
}

/* a picture halved (a box filter) until its sides are at most LOOK_LARGEST */
static unsigned char *look_fit(unsigned char *pixels, unsigned long *width, unsigned long *height)
{
	while (pixels && (*width > LOOK_LARGEST || *height > LOOK_LARGEST) && *width >= 2 && *height >= 2)
	{
		unsigned long w = *width / 2, h = *height / 2, x, y;
		unsigned char *half = malloc(w * h * 4);

		if (!half)
			return pixels;
		for (y = 0; y < h; y++)
		{
			for (x = 0; x < w; x++)
			{
				unsigned char const *a = pixels + 4 * ((2 * y) * *width + 2 * x), *b = a + 4 * *width;
				int c;

				for (c = 0; c < 4; c++)
					half[4 * (y * w + x) + c] = (unsigned char)((a[c] + a[4 + c] + b[c] + b[4 + c] + 2) / 4);
			}
		}
		if (pixels != half)
			free(pixels);
		pixels = half;
		*width = w;
		*height = h;
	}
	return pixels;
}

/* (tests: HALO_H3_BASIC_LOOK_DUMP=folder: each picture read written there as <name>_<w>x<h>.rgba) */
static void look_dump(char const *name, unsigned char const *pixels, unsigned long width, unsigned long height)
{
	char const *folder = getenv("HALO_H3_BASIC_LOOK_DUMP");
	char path[512], file[96];
	char const *base = strrchr(name, '\\');
	FILE *out;

	if (!folder || !folder[0] || !pixels)
		return;
	snprintf(file, sizeof(file), "%s", base ? base + 1 : name);
	snprintf(path, sizeof(path), "%s/%s_%lux%lu.rgba", folder, file, width, height);
	if ((out = fopen(path, "wb")) != NULL)
	{
		fwrite(pixels, 1, width * height * 4, out);
		fclose(out);
	}
}

/* one picture copied into the C library's heap (h3_bitmaps_read_rgba's are the reader's, freed by it) */
static unsigned char *look_keep(unsigned char const *pixels, unsigned long width, unsigned long height)
{
	unsigned char *kept = pixels && width && height ? malloc(width * height * 4) : NULL;

	if (kept)
		memcpy(kept, pixels, width * height * 4);
	return kept;
}

static void look_read(void)
{
	unsigned long started = system_milliseconds();
	long k, opened = 0, got = 0;

	look.read = TRUE;
	for (k = 0; k < NUMBER_OF_LOOK_PICTURES; k++)
	{
		long m;

		if (look.pixels[k])
			continue;
		for (m = 0; m < 3 && look_sources[k].maps[m] && !look.pixels[k]; m++)
		{
			char const *name = look_sources[k].maps[m];
			char why[H3_CACHE_WHY_SIZE] = "a custom map";
			struct h3_cache *cache = look_map_stock(name) ? h3_cache_open(h3_maps_directory_of(name), name, why, sizeof(why)) :
				NULL;
			long j;

			if (!cache)
			{
				if (look_logging())
					platform_log("h3 menu: basic look: %s not read: %s", name, why);
				continue;
			}
			opened++;
			/* (every picture this map is the first found for, read while it is open) */
			for (j = k; j < NUMBER_OF_LOOK_PICTURES; j++)
			{
				long tag, n;
				unsigned char *pixels = NULL;
				unsigned long width = 0, height = 0;
				boolean here = FALSE;

				if (look.pixels[j])
					continue;
				for (n = 0; n < 3 && look_sources[j].maps[n]; n++)
					here |= !strcmp(look_sources[j].maps[n], name);
				if (!here || (tag = h3_cache_find_tag(cache, 'bitm', look_sources[j].tag)) == NONE)
					continue;
				h3_bitmaps_read_rgba(cache, &tag, 1, &pixels, &width, &height);
				if (pixels)
				{
					look.pixels[j] = look_keep(pixels, width, height);
					h3_bitmap_free(pixels);
					look.pixels[j] = look_fit(look.pixels[j], &width, &height);
					look.width[j] = look.pixels[j] ? width : 0;
					look.height[j] = look.pixels[j] ? height : 0;
					got += look.pixels[j] != NULL;
					look_dump(look_sources[j].tag, look.pixels[j], width, height);
				}
				if (look_logging())
					platform_log("h3 menu: basic look: %s from %s: %lux%lu%s", look_sources[j].tag, name, width, height,
						look.pixels[j] ? "" : " (not read)");
			}
			h3_cache_close(cache);
		}
	}
	platform_log("h3 menu: basic look: %ld of %d pictures read from %ld maps in %lu ms", got, (int)NUMBER_OF_LOOK_PICTURES, opened,
		system_milliseconds() - started);
	/* (tests: HALO_H3_BASIC_LOOK_PROBE="map:tag|map:tag": more pictures read and dumped, to choose from) */
	if (getenv("HALO_H3_BASIC_LOOK_PROBE"))
	{
		char list[2048], *entry, *rest;

		snprintf(list, sizeof(list), "%s", getenv("HALO_H3_BASIC_LOOK_PROBE"));
		for (entry = strtok_r(list, "|", &rest); entry; entry = strtok_r(NULL, "|", &rest))
		{
			char *colon = strchr(entry, ':');
			char why[H3_CACHE_WHY_SIZE];
			struct h3_cache *cache;
			long tag;

			if (!colon)
				continue;
			*colon = 0;
			if (!(cache = h3_cache_open(h3_maps_directory_of(entry), entry, why, sizeof(why))))
				continue;
			if ((tag = h3_cache_find_tag(cache, 'bitm', colon + 1)) != NONE)
			{
				unsigned char *pixels = NULL;
				unsigned long width = 0, height = 0;

				h3_bitmaps_read_rgba(cache, &tag, 1, &pixels, &width, &height);
				look_dump(colon + 1, pixels, width, height);
				platform_log("h3 menu: basic look: probe %s: %lux%lu", colon + 1, width, height);
				if (pixels)
					h3_bitmap_free(pixels);
			}
			h3_cache_close(cache);
		}
	}
}

/* the layout's left and right edges as the window shows them (the overlay's 640 x 480 is the picture's middle; the
picture is halo_screen_width wide in its 480 lines) */
static void look_edges(float *left, float *right)
{
	long width = halo_screen_width();
	float half = width > 640 && width < 4000 ? 0.5f * (float)width : 320.0f;

	*left = 320.0f - half;
	*right = 320.0f + half;
}

/* a sky picture made one to draw over the scene as light is added: its alpha its brightness (the stars' and the
nebula's black is the sky's, drawn over the scene's own) */
static void look_as_light(unsigned char *pixels, unsigned long width, unsigned long height, float gain)
{
	unsigned long i, n = width * height;

	for (i = 0; pixels && i < n; i++)
	{
		unsigned char *p = pixels + 4 * i;
		int most = p[0] > p[1] ? p[0] : p[1], c;
		float a;

		most = most > p[2] ? most : p[2];
		a = (float)most * gain * (float)p[3] / 255.0f;
		a = a > 255.0f ? 255.0f : a;
		/* (the colour as it is at full light, the alpha how much of it) */
		for (c = 0; c < 3; c++)
			p[c] = most ? (unsigned char)((int)p[c] * 255 / most) : 0;
		p[3] = (unsigned char)a;
	}
}

static int look_art(int picture, float x, float y, float width, float height, unsigned int color)
{
	if (!look.pixels[picture])
		return 0;
	return ui_overlay_art(LOOK_ART_KEY + picture, look.pixels[picture], (int)look.width[picture], (int)look.height[picture], x, y,
		width, height, color);
}

/* a colour of the profile's armour as the overlay's 0xRRGGBBAA */
static unsigned int look_armor_colour(int which, unsigned int alpha)
{
	unsigned char const *c = look.emblem_of.colors[which];

	return ((unsigned int)c[0] << 24) | ((unsigned int)c[1] << 16) | ((unsigned int)c[2] << 8) | alpha;
}

/* the profile's emblem made again when the profile's look changes (looked at once a second) */
static void look_emblem_update(void)
{
	unsigned long now = system_milliseconds();
	static unsigned long looked_at;
	struct h3_appearance a;
	long layer;
	unsigned char *masks[2] = { NULL, NULL };
	unsigned long side = 0;

	if (look.emblem_known && now - looked_at < 1000)
		return;
	looked_at = now;
	h3_appearance_local(0, &a);
	if (look.emblem_known && !memcmp(&a, &look.emblem_of, sizeof(a)))
		return;
	look.emblem_of = a;
	look.emblem_known = TRUE;
	if (look.emblem)
		free(look.emblem);
	look.emblem = NULL;
	look.emblem_side = 0;
	{
		long m;

		for (m = 0; m < 3 && look_sources[_look_band].maps[m] && !side; m++)
		{
			char const *name = look_sources[_look_band].maps[m];
			char why[H3_CACHE_WHY_SIZE];
			struct h3_cache *cache = look_map_stock(name) ? h3_cache_open(h3_maps_directory_of(name), name, why, sizeof(why)) :
				NULL;
			long tag;

			if (!cache)
				continue;
			if ((tag = h3_cache_find_tag(cache, 'bitm', "ui\\halox\\common\\common_bitmaps\\emblems")) != NONE)
			{
				for (layer = 0; layer < 2; layer++)
				{
					unsigned long w = 0, h = 0;

					h3_bitmap_image_read_rgba(cache, tag, a.emblem[layer], &masks[layer], &w, &h);
					if (masks[layer] && (!w || w != h || w > 256 || (side && w != side)))
					{
						h3_bitmap_free(masks[layer]);
						masks[layer] = NULL;
					}
					if (masks[layer])
						side = w;
				}
			}
			h3_cache_close(cache);
		}
	}
	/* (as the full front end's lobby makes it, h3_level.c's emblem_compose: the icon's red mask in its first colour,
	its green in its second, over the background image's masks in the background colour; none: see-through. Its
	colours here are the profile's: its icon white over the armour's secondary colour, its background the armour's
	primary - the profile keeps no colours of the emblem's own) */
	if (side && (look.emblem = malloc(side * side * 4)) != NULL)
	{
		unsigned long n = side * side, i;
		unsigned long colours[3];

		colours[0] = 0xF2F2F2;
		colours[1] = ((unsigned long)a.colors[1][0] << 16) | ((unsigned long)a.colors[1][1] << 8) | a.colors[1][2];
		colours[2] = ((unsigned long)a.colors[0][0] << 16) | ((unsigned long)a.colors[0][1] << 8) | a.colors[0][2];
		for (i = 0; i < n; i++)
		{
			unsigned char const *fg = masks[0] ? masks[0] + 4 * i : NULL, *bg = masks[1] ? masks[1] + 4 * i : NULL;
			float a1 = fg ? fg[0] / 255.0f : 0.0f, a2 = fg ? fg[1] / 255.0f : 0.0f, a0 = 0.0f, alpha, o[3];
			int c;

			if (bg)
			{
				int most = bg[0] > bg[1] ? bg[0] : bg[1];

				a0 = (float)(most > bg[2] ? most : bg[2]) / 255.0f;
			}
			for (c = 0; c < 3; c++)
			{
				float v = (float)((colours[2] >> (16 - 8 * c)) & 0xFF) * a0;

				v = v * (1.0f - a2) + (float)((colours[1] >> (16 - 8 * c)) & 0xFF) * a2;
				v = v * (1.0f - a1) + (float)((colours[0] >> (16 - 8 * c)) & 0xFF) * a1;
				o[c] = v;
			}
			alpha = 1.0f - (1.0f - a0) * (1.0f - a1) * (1.0f - a2);
			for (c = 0; c < 3; c++)
			{
				float v = alpha > 0.001f ? o[c] / alpha : 0.0f;

				look.emblem[4 * i + c] = (unsigned char)(v > 255.0f ? 255.0f : v);
			}
			look.emblem[4 * i + 3] = (unsigned char)(alpha * 255.0f + 0.5f);
		}
		look.emblem_side = side;
	}
	if (masks[0])
		h3_bitmap_free(masks[0]);
	if (masks[1])
		h3_bitmap_free(masks[1]);
	/* (a new key for each emblem made: the overlay keeps a key's first pixels) */
	look.emblem_serial++;
	look.emblem_key = LOOK_EMBLEM_KEY + look.emblem_serial % 32;
	if (look_logging())
		platform_log("h3 menu: basic look: the profile's emblem %d over %d: %lux%lu", (int)a.emblem[0], (int)a.emblem[1], side, side);
}

/* ---------- public code */

boolean h3_menu_basic_look_on(void)
{
	char const *plain = getenv("HALO_H3_BASIC_PLAIN");

	if (plain && plain[0] == '1')
		return FALSE;
	if (!ui_overlay_available())
		return FALSE;
	if (!look.read)
	{
		look_read();
		look_as_light(look.pixels[_look_stars], look.width[_look_stars], look.height[_look_stars], 1.6f);
		look_as_light(look.pixels[_look_nebula], look.width[_look_nebula], look.height[_look_nebula], 1.3f);
		/* (the wash's column, its alpha falling to none across) */
		if (look.pixels[_look_wash] && (look.fade = malloc(LOOK_FADE_WIDTH * look.height[_look_wash] * 4)) != NULL)
		{
			unsigned long x, y;

			look.fade_height = look.height[_look_wash];
			for (y = 0; y < look.fade_height; y++)
			{
				unsigned char const *from = look.pixels[_look_wash] + 4 * y * look.width[_look_wash];

				for (x = 0; x < LOOK_FADE_WIDTH; x++)
				{
					unsigned char *to = look.fade + 4 * (y * LOOK_FADE_WIDTH + x);

					memcpy(to, from, 3);
					to[3] = (unsigned char)((float)from[3] * (1.0f - ((float)x + 0.5f) / (float)LOOK_FADE_WIDTH));
				}
			}
		}
	}
	return look.pixels[_look_stars] && look.pixels[_look_band];
}

/* the space behind the menu: the stars drifting, the nebula across, the planet low on the right turning into view
(a slow camera: each a little more each second, back and forth over minutes) */
void h3_menu_basic_look_backdrop(void)
{
	float left, right, width, t, tile = 256.0f, drift, x, y;
	unsigned long now = system_milliseconds();

	if (!look.shown_at)
		look.shown_at = now | 1;
	t = (float)(now - look.shown_at) / 1000.0f;
	look_edges(&left, &right);
	width = right - left;
	ui_overlay_gradient(left, 0.0f, width, 480.0f, 0.0f, 0x060B1CFFu, 0x010207FFu);
	/* (the stars: tiles of the sky's, drifting left) */
	drift = fmodf(t * 2.5f, tile);
	for (y = -32.0f; y < 480.0f; y += tile)
	{
		for (x = left - drift; x < right; x += tile)
			look_art(_look_stars, x, y, tile, tile, 0xFFFFFFFFu);
	}
	/* (the nebula: across the upper half, swaying) */
	look_art(_look_nebula, left - 60.0f + 30.0f * sinf(t / 47.0f), 10.0f + 8.0f * sinf(t / 61.0f), width + 120.0f, 0.375f * (width + 120.0f),
		0xFFFFFFB0u);
	/* (the planet: its lit edge on the right, coming nearer and going back) */
	{
		float size = 430.0f + 18.0f * sinf(t / 53.0f);

		look_art(_look_planet, right - 0.97f * size + 14.0f * sinf(t / 41.0f), 486.0f - size + 9.0f * sinf(t / 67.0f), size, size,
			0xFFFFFFFFu);
	}
}

/* the menu's own field, see-through over the space: start_menu's header strip and the prompts' strip across the
window, and between them its blue wash from the window's left, fading out past the panel's right (no box: the 360's
menus stand in their scene) */
void h3_menu_basic_look_panel(float x, float y, float width, float height, float header)
{
	float left, right, fade = 200.0f, solid;
	look_edges(&left, &right);
	if (!look_art(_look_top, left, y, right - left, header, 0xFFFFFFB4u))
		ui_overlay_rect(left, y, right - left, header, 0.0f, 0x0A0E15B4u);
	if (!look_art(_look_top, left, y + height - 34.0f, right - left, 34.0f, 0xFFFFFFB4u))
		ui_overlay_rect(left, y + height - 34.0f, right - left, 34.0f, 0.0f, 0x0A0E15B4u);
	solid = x + width - fade - left;
	look_art(_look_wash, left, y + header, solid, height - header - 34.0f, 0xFFFFFF8Cu);
	if (look.fade)
	{
		ui_overlay_art(LOOK_FADE_KEY, look.fade, LOOK_FADE_WIDTH, (int)look.fade_height, left + solid, y + header, fade,
			height - header - 34.0f, 0xFFFFFF8Cu);
	}
}

/* a focused row's band (the game details list's highlight, its bright line at the top, in Halo 3's menu blue) */
boolean h3_menu_basic_look_band(float x, float y, float width, float height)
{
	ui_overlay_rect(x, y, width, height, 0.0f, 0x2B5C9EB0u);
	look_art(_look_band, x, y, width, height, 0x9CC8FFFFu);
	return TRUE;
}

/* a rule: across the window, as the strips it edges (x and width: the plain look's) */
boolean h3_menu_basic_look_line(float x, float y, float width)
{
	float left, right;

	(void)x;
	(void)width;
	look_edges(&left, &right);
	return look_art(_look_line, left, y, right - left, 1.0f, 0xA9CBFFFFu) != 0;
}

/* the logo: the title face, as the 360's white with its blue glow (no picture of it in MCC's files) */
void h3_menu_basic_look_title(float x, float y, float size, char const *text)
{
	ui_overlay_text_glow(UI_FONT_TITLE, size, x, y, UI_ALIGN_LEFT, 0xFFFFFFFFu, 0x4F8FFF90u, text);
}

/* a roster row of the player's own: the roster's stripes over it and the profile's emblem at its left on its primary
colour (the emblem's size the row's height); the emblem's width */
float h3_menu_basic_look_roster_own(float x, float y, float width, float height)
{
	look_art(_look_stripes, x, y, width, height, 0xFFFFFF90u);
	look_emblem_update();
	ui_overlay_rect(x, y, height, height, 0.0f, look_armor_colour(0, 0xFF));
	if (look.emblem)
		ui_overlay_art(look.emblem_key, look.emblem, (int)look.emblem_side, (int)look.emblem_side, x + 1.0f, y + 1.0f, height - 2.0f,
			height - 2.0f, 0xFFFFFFFFu);
	return height;
}

/* the main screen's card of the player: the emblem large on a plate of the armour's primary colour, the Spartan or
the Elite the profile plays as, and its three armour colours */
void h3_menu_basic_look_card(float x, float y, float size)
{
	int k;

	look_emblem_update();
	ui_overlay_rect(x - 3.0f, y - 3.0f, size + 6.0f, size + 6.0f, 0.0f, 0x0A1426D0u);
	ui_overlay_rect(x, y, size, size, 0.0f, look_armor_colour(0, 0xFF));
	if (look.emblem)
		ui_overlay_art(look.emblem_key, look.emblem, (int)look.emblem_side, (int)look.emblem_side, x + 4.0f, y + 4.0f, size - 8.0f,
			size - 8.0f, 0xFFFFFFFFu);
	ui_overlay_text(UI_FONT_MENU, 10.0f, x + 0.5f * size, y + size + 8.0f, UI_ALIGN_CENTER, 0xC9DCF5FFu,
		look.emblem_of.model == 1 ? "ELITE" : "SPARTAN");
	for (k = 0; k < 3; k++)
	{
		float w = (size - 8.0f) / 3.0f;

		ui_overlay_rect(x + (w + 4.0f) * (float)k, y + size + 24.0f, w, 5.0f, 0.0f, look_armor_colour(k, 0xFF));
	}
}

#endif
