/*
H3_HUD_WAYPOINTS.C

Halo 3's waypoints on a Halo 3 multiplayer level: the markers over the
teammates' heads (an arrow and the player's name) and over the game's
objectives (the flag, the ball, the bomb, the hill, the territories, a
carrier), drawn in place of this engine's nav point arrows with what the
player's own map holds:
- the chud globals ('chgd'): the navpoint colours of the bipeds' HUDs (the
  Spartan's first, the Elite's second), and the waypoints bitmap;
- that bitmap ('bitm'): one sheet of two sprite sequences, each sprite a
  window of it (its sprites 0x34, 0x20 each - left 8, right 0xC, top 0x10,
  bottom 0x14 of the image), drawn about its centre.

Which sprite stands for which marker, how far a marker sits over its object,
its size by distance and what is drawn off the screen are this engine's
choices until they are measured on the original (see the table below); the
text is Halo 3's own font where it is installed, the HUD's stroke text where
not.

The colours are written as the rest of the HUD writes its colours
(h3_hud_parts_color): each sheet is made once per colour, the sprite's grey
times the colour, its alpha the sprite's.

PC only (HALO_H3_HUD_WAYPOINTS=0: this engine's nav point arrows as before).
*/

#include "cseries.h"
#include "h3_level.h"
#include "h3_cache.h"
#include "h3_spartan.h"
#include "h3_hud_parts.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "game/player_control.h"
#include "interface/hud_definitions.h"
#include "interface/hud_draw.h"
#include "interface/interface.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "render/render_cameras_internal.h"
#include "objects/objects.h"
#include "units/units.h"
#include "memory/data.h"
#include "h3_font.h"
#include "h3_theater.h"

#undef malloc
#undef free
#undef calloc
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

void platform_log(char const *format, ...);
void render_interpolation_object_point(long object_index, real_point3d *point);
short hud_nav_point_index(char const *name);
long h2_hud_nav_point_tint_get(void);
extern struct game_variant global_variant;

/* ---------- constants */

enum
{
	WAYPOINT_SEQUENCES = 2,
	WAYPOINT_SPRITES = 24,
	/* (sheets made in a colour of their own: the navpoint colours, a few
	territory holders') */
	WAYPOINT_SHEETS = 16,
};

/* the navpoint colours of a biped's HUD, in the order its chud globals keep
them (the dynamic colours from 4: 0 the HUD's primary background) */
enum
{
	_navpoint_color_normal = 0,
	_navpoint_color_neutral,
	_navpoint_color_enemy,
	_navpoint_color_dead,
	_navpoint_color_standing_by,
	_navpoint_color_firing,
	_navpoint_color_taking_damage,
	_navpoint_color_speaking,
	NUMBER_OF_NAVPOINT_COLORS
};

/* where each of them sits among the 28 dynamic colours of a biped's HUD
(chud globals: a biped's HUD, its colours from 4, 4 bytes each, blue,
green, red, alpha) */
static short const navpoint_color_slot[NUMBER_OF_NAVPOINT_COLORS] = { 15, 16, 17, 18, 24, 25, 26, 27 };

/* the markers drawn, and the sprite of the sheet each is (sequence,
sprite), picked by the sheet's shapes: sequence 0 holds the icons (the
numbers 1..9 are sprites 11, 12..19), sequence 1 the filled triangle (0)
and the chevron (2) */
enum
{
	_marker_teammate = 0,
	_marker_chevron,
	_marker_flag,
	_marker_flag_capture,
	_marker_ball,
	_marker_bomb,
	_marker_bomb_plant,
	_marker_hill,
	_marker_territory,
	_marker_carrier,
	_marker_vip,
	_marker_juggernaut,
	_marker_target,
	NUMBER_OF_MARKERS
};

static struct
{
	char const *name;
	short sequence;
	short sprite;
} const marker_sprites[NUMBER_OF_MARKERS] = {
	{ "teammate", 1, 0 },
	{ "chevron", 1, 2 },
	{ "flag", 0, 6 },
	{ "flag capture", 0, 3 },
	{ "ball", 0, 7 },
	{ "bomb", 0, 5 },
	{ "bomb plant", 0, 4 },
	{ "hill", 0, 8 },
	{ "territory", 0, 11 },
	{ "carrier", 0, 7 },
	{ "vip", 0, 9 },
	{ "juggernaut", 0, 7 },
	{ "target", 0, 4 },
};

/* the off-screen clamp: past this radius of the view (its edges 1), or
behind the camera, a marker is a chevron on that ellipse */
#define H3W_CLAMP_RADIUS 0.777f

/* the sheet's numbers 1..9 (a territory's) */
static short const number_sprites[9] = { 11, 12, 13, 14, 15, 16, 17, 18, 19 };

/* ---------- globals */

struct waypoint_sprite
{
	short x0, y0, x1, y1;
};

struct waypoint_sheet
{
	struct bitmap_data *texture;
	unsigned long rgb;
	unsigned long used;
};

static struct
{
	boolean tried;
	boolean loaded;
	unsigned long serial;
	long width, height, texture_width, texture_height;
	unsigned char *pixels;
	short sprite_count[WAYPOINT_SEQUENCES];
	struct waypoint_sprite sprites[WAYPOINT_SEQUENCES][WAYPOINT_SPRITES];
	/* (the Spartan's, the Elite's) */
	float colors[2][NUMBER_OF_NAVPOINT_COLORS][3];
	float distance_scale[2];
	struct waypoint_sheet sheets[WAYPOINT_SHEETS];
	unsigned long frame;
	/* (CTF: where each team's flag stands at home, and when it was last seen) */
	boolean flag_home_known[2];
	real_point3d flag_home[2];
	long flag_home_time[2];
	/* (each player's first and last update with the trigger held, NONE none) */
	struct
	{
		long first, last;
	} fired[16];
} h3w;

/* ---------- private code: settings */

static boolean h3_hud_waypoints_setting(void)
{
	static unsigned long seen = ~0UL;
	static boolean on = TRUE;
	extern volatile unsigned long halo_settings_generation;

	if (seen != halo_settings_generation)
	{
		char const *value = getenv("HALO_H3_HUD_WAYPOINTS");

		seen = halo_settings_generation;
		on = !(value && *value && atoi(value) == 0);
	}
	return on;
}

static boolean h3w_log_on(void)
{
	char const *value = HALO_ENV_TICK("HALO_H3_WAYPOINTS_LOG");

	return value && *value && atoi(value) != 0;
}

/* ---------- private code: reading */

static void h3w_discard(void)
{
	short k;

	for (k = 0; k < WAYPOINT_SHEETS; k++)
	{
		if (h3w.sheets[k].texture)
			h3_hud_parts_texture_free(h3w.sheets[k].texture);
	}
	if (h3w.pixels)
		free(h3w.pixels);
	csmemset(&h3w, 0, sizeof(h3w));
}

static void h3w_colors_read(struct h3_cache *cache, unsigned long bipeds, long biped_count)
{
	static float const fallback[NUMBER_OF_NAVPOINT_COLORS][3] = {
		{ 0.29f, 0.63f, 1.0f }, { 0.37f, 0.37f, 0.37f }, { 0.85f, 0.2f, 0.2f }, { 0.96f, 0.02f, 0.04f },
		{ 0.1f, 0.1f, 1.0f }, { 1.0f, 1.0f, 0.1f }, { 0.83f, 0.24f, 0.02f }, { 1.0f, 1.0f, 1.0f },
	};
	long b, k;

	for (b = 0; b < 2; b++)
	{
		unsigned char const *p = b < biped_count ? h3_cache_at(cache, bipeds + 0x1C8 * (unsigned long)b + 4, 28 * 4) : NULL;

		for (k = 0; k < NUMBER_OF_NAVPOINT_COLORS; k++)
		{
			if (p)
			{
				unsigned char const *c = p + 4 * navpoint_color_slot[k];

				h3w.colors[b][k][0] = (float)c[2] / 255.0f;
				h3w.colors[b][k][1] = (float)c[1] / 255.0f;
				h3w.colors[b][k][2] = (float)c[0] / 255.0f;
			}
			else
			{
				memcpy(h3w.colors[b][k], b > 0 ? h3w.colors[0][k] : fallback[k], sizeof(h3w.colors[b][k]));
			}
		}
		if (p && h3w_log_on())
		{
			char line[28 * 16], *o = line;

			for (k = 0; k < 28; k++)
				o += sprintf(o, " %ld:%d,%d,%d", k, p[4 * k + 2], p[4 * k + 1], p[4 * k]);
			platform_log("h3 waypoints: biped HUD %ld colours%s", b, line);
		}
	}
}

/* the chud globals' waypoints bitmap: the reference in its first part that
names a bitmap called "waypoints" */
static long h3w_bitmap_find(struct h3_cache *cache, unsigned long globals, unsigned long *field)
{
	unsigned long offset;

	for (offset = 0; offset + 0x10 <= 0x600; offset += 4)
	{
		if (h3_cache_read32(cache, globals + offset) == 'bitm')
		{
			long tag = h3_cache_reference(cache, globals + offset);
			char const *name = tag != NONE ? h3_cache_tag_name(cache, tag) : "";
			char const *last = strrchr(name, '\\');

			if (tag != NONE && !strcmp(last ? last + 1 : name, "waypoints"))
			{
				*field = offset;
				return tag;
			}
		}
	}
	return NONE;
}

static void h3w_read(struct h3_cache *cache);

static void h3w_load(void)
{
	struct h3_cache *cache;
	long k;

	if (h3w.tried && h3w.serial == h3_hud_parts_serial())
		return;
	h3w_discard();
	h3w.tried = TRUE;
	h3w.serial = h3_hud_parts_serial();
	h3w.distance_scale[0] = h3w.distance_scale[1] = 1.0f;
	for (k = 0; k < (long)NUMBEROF(h3w.fired); k++)
		h3w.fired[k].first = h3w.fired[k].last = NONE;
	if (!h3_hud_parts_ready() || (cache = h3_hud_parts_cache()) == NULL)
		return;
	/* (the map opened for the read is closed after it: left open, each level of a run kept its map's file and
	tables, and an Xbox 360 map's translated tags, for good) */
	h3w_read(cache);
	h3_cache_close(cache);
}

/* (h3w_load) the waypoints' colours, sheet and sprites from the level's map */
static void h3w_read(struct h3_cache *cache)
{
	struct h3_cache_tag t;
	long globals_tag, bitmap_tag, biped_count = 0, sequence_count = 0, s, k;
	unsigned long bipeds = 0, sequences = 0, field = 0;
	unsigned char *pixels = NULL;
	unsigned long width = 0, height = 0;

	globals_tag = h3_cache_find_tag(cache, 'chgd', NULL);
	if (globals_tag == NONE || !h3_cache_tag_get(cache, globals_tag, &t))
	{
		platform_log("h3 waypoints: no chud globals");
		return;
	}
	if (h3_cache_block(cache, t.address, 0x1C8, &biped_count, &bipeds) && biped_count > 0)
		h3w_colors_read(cache, bipeds, biped_count);
	else
		h3w_colors_read(cache, 0, 0);
	bitmap_tag = h3w_bitmap_find(cache, t.address, &field);
	if (bitmap_tag != NONE)
	{
		/* (the waypoints' size by distance, the two floats after the reference: smallest, largest) */
		float a = h3_cache_readf(cache, t.address + field + 0x10), b = h3_cache_readf(cache, t.address + field + 0x14);

		if (a > 0.1f && a < 10.0f && b >= a && b < 10.0f)
			h3w.distance_scale[0] = a, h3w.distance_scale[1] = b;
		if (h3w_log_on())
		{
			char line[40 * 14], *o = line;

			for (k = 0; k < 40; k++)
				o += sprintf(o, " %g", h3_cache_readf(cache, t.address + field - 0x40 + 4 * (unsigned long)k));
			platform_log("h3 waypoints: bitmap reference at 0x%lX; floats from 0x%lX:%s", field, field - 0x40, line);
		}
	}
	else
	{
		bitmap_tag = h3_cache_find_tag(cache, 'bitm', "ui\\chud\\bitmaps\\waypoints");
	}
	if (bitmap_tag == NONE || !h3_cache_tag_get(cache, bitmap_tag, &t))
	{
		platform_log("h3 waypoints: no waypoints bitmap");
		return;
	}
	h3_bitmaps_read_rgba(cache, &bitmap_tag, 1, &pixels, &width, &height);
	if (!pixels || width < 1 || height < 1 || width > 2048 || height > 2048)
	{
		platform_log("h3 waypoints: the waypoints bitmap could not be read");
		if (pixels)
			h3_bitmap_free(pixels);
		return;
	}
	h3w.width = (long)width, h3w.height = (long)height;
	for (h3w.texture_width = 1; h3w.texture_width < h3w.width; h3w.texture_width <<= 1)
		;
	for (h3w.texture_height = 1; h3w.texture_height < h3w.height; h3w.texture_height <<= 1)
		;
	h3w.pixels = malloc((size_t)h3w.width * (size_t)h3w.height * 4);
	if (!h3w.pixels)
	{
		h3_bitmap_free(pixels);
		return;
	}
	memcpy(h3w.pixels, pixels, (size_t)h3w.width * (size_t)h3w.height * 4);
	h3_bitmap_free(pixels);
	if (h3_cache_block(cache, t.address + 0x54, 0x40, &sequence_count, &sequences))
	{
		for (s = 0; s < sequence_count && s < WAYPOINT_SEQUENCES; s++)
		{
			long sprite_count = 0;
			unsigned long sprites = 0;

			if (!h3_cache_block(cache, sequences + 0x40 * (unsigned long)s + 0x34, 0x20, &sprite_count, &sprites))
				continue;
			for (k = 0; k < sprite_count && k < WAYPOINT_SPRITES; k++)
			{
				unsigned char const *p = h3_cache_at(cache, sprites + 0x20 * (unsigned long)k, 0x20);
				struct waypoint_sprite *sprite = &h3w.sprites[s][k];
				float left, right, top, bottom;

				if (!p)
					break;
				memcpy(&left, p + 8, 4), memcpy(&right, p + 0xC, 4), memcpy(&top, p + 0x10, 4), memcpy(&bottom, p + 0x14, 4);
				sprite->x0 = (short)(left * (float)h3w.width + 0.5f);
				sprite->x1 = (short)(right * (float)h3w.width + 0.5f);
				sprite->y0 = (short)(top * (float)h3w.height + 0.5f);
				sprite->y1 = (short)(bottom * (float)h3w.height + 0.5f);
				if (sprite->x0 < 0 || sprite->y0 < 0 || sprite->x1 > h3w.width || sprite->y1 > h3w.height || sprite->x1 <= sprite->x0 ||
					sprite->y1 <= sprite->y0)
				{
					break;
				}
				h3w.sprite_count[s] = (short)(k + 1);
				if (h3w_log_on())
					platform_log("h3 waypoints: sequence %ld sprite %ld: %d, %d, %d x %d", s, k, sprite->x0, sprite->y0,
						sprite->x1 - sprite->x0, sprite->y1 - sprite->y0);
			}
		}
	}
	/* (a test: HALO_H3_WAYPOINTS_DUMP=folder, the sheet as it was read, a PAM file) */
	if (getenv("HALO_H3_WAYPOINTS_DUMP") && *getenv("HALO_H3_WAYPOINTS_DUMP"))
	{
		char path[512];
		FILE *file;

		snprintf(path, sizeof(path), "%s/waypoints.pam", getenv("HALO_H3_WAYPOINTS_DUMP"));
		if ((file = fopen(path, "wb")) != NULL)
		{
			fprintf(file, "P7\nWIDTH %ld\nHEIGHT %ld\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", h3w.width, h3w.height);
			fwrite(h3w.pixels, 4, (size_t)h3w.width * (size_t)h3w.height, file);
			fclose(file);
		}
		else
		{
			platform_log("h3 waypoints: could not write %s", path);
		}
	}
	h3w.loaded = h3w.sprite_count[0] > 0;
	platform_log("h3 waypoints: %ldx%ld sheet, %d and %d sprites, size by distance %.2f .. %.2f", h3w.width, h3w.height,
		(int)h3w.sprite_count[0], (int)h3w.sprite_count[1], h3w.distance_scale[0], h3w.distance_scale[1]);
}

/* ---------- private code: drawing */

/* the sheet in this colour: made on first use, the one used longest ago
made again in its place when all are taken */
static struct bitmap_data *h3w_sheet(float const *rgb)
{
	unsigned long key = ((unsigned long)(rgb[0] * 255.0f + 0.5f) << 16) | ((unsigned long)(rgb[1] * 255.0f + 0.5f) << 8) |
		(unsigned long)(rgb[2] * 255.0f + 0.5f);
	struct waypoint_sheet *sheet = NULL;
	unsigned char *bgra;
	boolean premultiplied = h3_hud_parts_premultiplied();
	short k;
	long x, y;

	for (k = 0; k < WAYPOINT_SHEETS; k++)
	{
		if (h3w.sheets[k].texture && h3w.sheets[k].rgb == key)
		{
			h3w.sheets[k].used = h3w.frame;
			return h3w.sheets[k].texture;
		}
	}
	for (k = 0; k < WAYPOINT_SHEETS; k++)
	{
		if (!h3w.sheets[k].texture)
		{
			sheet = &h3w.sheets[k];
			break;
		}
		if (!sheet || h3w.sheets[k].used < sheet->used)
			sheet = &h3w.sheets[k];
	}
	bgra = calloc((size_t)h3w.texture_width * (size_t)h3w.texture_height, 4);
	if (!bgra)
		return NULL;
	for (y = 0; y < h3w.height; y++)
	{
		for (x = 0; x < h3w.width; x++)
		{
			unsigned char const *s = h3w.pixels + 4 * (y * h3w.width + x);
			unsigned char *o = bgra + 4 * (y * h3w.texture_width + x);
			/* (the sheet is grey: its red is its brightness) */
			float grey = (float)s[0] / 255.0f, alpha = (float)s[3] / 255.0f;
			float c[3] = { rgb[0] * grey, rgb[1] * grey, rgb[2] * grey };
			pixel32 color = h3_hud_parts_color(c, alpha, premultiplied);

			o[0] = (unsigned char)(color & 0xFF);
			o[1] = (unsigned char)((color >> 8) & 0xFF);
			o[2] = (unsigned char)((color >> 16) & 0xFF);
			o[3] = (unsigned char)((color >> 24) & 0xFF);
		}
	}
	if (sheet->texture)
		h3_hud_parts_texture_free(sheet->texture);
	sheet->texture = h3_hud_parts_texture_new(h3w.texture_width, h3w.texture_height, bgra);
	sheet->rgb = key;
	sheet->used = h3w.frame;
	free(bgra);
	return sheet->texture;
}

/* a sprite of the sheet, its centre at (x, y) of the view (pixels), scale
times its size on the HUD's canvas, in a colour at an alpha */
static void h3w_sprite_index_draw(short sequence, short index, float x, float y, float scale, float angle, float const *rgb, float alpha)
{
	struct waypoint_sprite const *sprite;
	struct bitmap_data *texture;
	float half_wide, half_high, corners[4][2], c = cosf(angle), s = sinf(angle);
	boolean premultiplied = h3_hud_parts_premultiplied();
	pixel32 color;
	pixel32 a;
	short k;

	if (sequence < 0 || sequence >= WAYPOINT_SEQUENCES || index < 0 || index >= h3w.sprite_count[sequence])
		return;
	if ((texture = h3w_sheet(rgb)) == NULL)
		return;
	sprite = &h3w.sprites[sequence][index];
	half_wide = 0.5f * (float)(sprite->x1 - sprite->x0) * scale * h3_hud_parts_scale();
	half_high = 0.5f * (float)(sprite->y1 - sprite->y0) * scale * h3_hud_parts_scale();
	for (k = 0; k < 4; k++)
	{
		float dx = k == 1 || k == 2 ? half_wide : -half_wide, dy = k >= 2 ? half_high : -half_high;

		corners[k][0] = x + dx * c - dy * s;
		corners[k][1] = y + dx * s + dy * c;
	}
	/* (the sheet holds the colour already: a fade of the whole sprite in
	every channel when it is drawn premultiplied) */
	a = (pixel32)(255.0f * (alpha < 0.0f ? 0.0f : alpha > 1.0f ? 1.0f : alpha) + 0.5f);
	color = premultiplied ? (a << 24) | (a << 16) | (a << 8) | a : (a << 24) | 0xFFFFFFUL;
	h3_hud_parts_quad(texture, (float const (*)[2])corners, (float)sprite->x0 / (float)h3w.texture_width,
		(float)sprite->y0 / (float)h3w.texture_height, (float)sprite->x1 / (float)h3w.texture_width,
		(float)sprite->y1 / (float)h3w.texture_height, color, premultiplied);
}

static void h3w_sprite_draw(short marker, float x, float y, float scale, float const *rgb, float alpha)
{
	h3w_sprite_index_draw(marker_sprites[marker].sequence, marker_sprites[marker].sprite, x, y, scale, 0.0f, rgb, alpha);
}

/* a sprite's height on the view at a scale (view pixels) */
static float h3w_sprite_high(short sequence, short index, float scale)
{
	if (sequence < 0 || sequence >= WAYPOINT_SEQUENCES || index < 0 || index >= h3w.sprite_count[sequence])
		return 0.0f;
	return (float)(h3w.sprites[sequence][index].y1 - h3w.sprites[sequence][index].y0) * scale * h3_hud_parts_scale();
}

/* a point of the world on the view: its pixel (the view's top left 0, 0)
and its distance from the camera; FALSE behind the camera or off the view */
static boolean h3w_project(real_point3d const *point, float *x, float *y)
{
	real_point3d view_point;
	real_point2d screen;
	float wide = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	float high = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);

	matrix4x3_transform_point(&render.frustum.world_to_view, point, &view_point);
	if (!render_camera_view_to_screen(&render.camera, &render.frustum, &view_point, &screen))
		return FALSE;
	*x = (float)screen.x - (float)render.camera.viewport_bounds.x0;
	*y = (float)screen.y - (float)render.camera.viewport_bounds.y0;
	return *x >= 0.0f && *y >= 0.0f && *x <= wide && *y <= high;
}

/* a point's place across the view, -1..1 from the middle to each edge (x
right, y down): projected when it is in front of the camera; behind it,
its direction across the view */
static boolean h3w_view_place(real_point3d const *point, float *nx, float *ny)
{
	float wide = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	float high = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	real_point3d view_point;
	real_point2d screen;

	matrix4x3_transform_point(&render.frustum.world_to_view, point, &view_point);
	if (render_camera_view_to_screen(&render.camera, &render.frustum, &view_point, &screen) && wide > 0.0f && high > 0.0f)
	{
		*nx = ((float)screen.x - (float)render.camera.viewport_bounds.x0 - 0.5f * wide) / (0.5f * wide);
		*ny = ((float)screen.y - (float)render.camera.viewport_bounds.y0 - 0.5f * high) / (0.5f * high);
		return TRUE;
	}
	{
		real_vector3d const *f = &render.camera.forward, *u = &render.camera.up;
		float dx = point->x - render.camera.position.x, dy = point->y - render.camera.position.y, dz = point->z - render.camera.position.z;
		/* (left: up x forward) */
		float lx = u->j * f->k - u->k * f->j, ly = u->k * f->i - u->i * f->k, lz = u->i * f->j - u->j * f->i;

		*nx = -(dx * lx + dy * ly + dz * lz);
		*ny = -(dx * u->i + dy * u->j + dz * u->k);
	}
	return FALSE;
}

static float h3w_distance(short local_player_index, real_point3d const *point)
{
	long player_index = local_player_get_player_index(local_player_index);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	real_point3d camera;
	float dx, dy, dz;

	if (!player || player->unit_index == NONE)
		return 0.0f;
	unit_get_camera_position(player->unit_index, &camera);
	dx = point->x - camera.x, dy = point->y - camera.y, dz = point->z - camera.z;
	return sqrtf(dx * dx + dy * dy + dz * dz);
}

/* a waypoint's size by its distance from the camera: the chud globals'
range, its largest (1.75) near, then shrinking as an object of fixed size
in the world would (19.75 over the distance) down to its smallest (1); as
a fraction of the sprite's own size on the sheet, which is the largest */
static float h3w_distance_scale(float distance)
{
	float scale = distance > 0.0f ? 19.75f / distance : 1.75f;

	scale = scale < 1.0f ? 1.0f : scale > 1.75f ? 1.75f : scale;
	return scale / 1.75f;
}

/* the local player's biped HUD's colours (0 the Spartan's, 1 the Elite's) */
static float const *h3w_color(short which)
{
	return h3w.colors[0][which];
}

static boolean h3w_active(void)
{
	if (!h3_hud_waypoints_setting() || !h3_level_direct_loaded() || !h3_hud_parts_ready() || !game_engine_running())
	{
		if (h3w_log_on() && (game_time_get() % 300) == 0)
			platform_log("h3 waypoints: off (setting %d, Halo 3 level %d, HUD read %d, game %d)", (int)h3_hud_waypoints_setting(),
				(int)h3_level_direct_loaded(), (int)h3_hud_parts_ready(), (int)game_engine_running());
		return FALSE;
	}
	h3w_load();
	return h3w.loaded;
}

/* a name over a marker: its middle at x, its bottom at y (view pixels) */
static void h3w_name_draw(wchar_t const *name, float x, float y, float height, float const *rgb, float alpha)
{
	wchar_t text[16];
	long count = 0;
	float scale = h3_font_ready() && h3_font_ascent(1) > 0 ? height / (float)h3_font_ascent(1) : h3_hud_parts_scale();
	pixel32 color = h3_hud_parts_color(rgb, alpha, FALSE);

	while (count < 15 && name[count])
	{
		text[count] = name[count];
		count++;
	}
	text[count] = 0;
	if (!count)
		return;
	/* (Halo 3's body font, at the HUD's canvas size) */
	if (h3_font_ready() && h3_font_has(1, text[0]))
	{
		float width = h3_font_measure(1, text, count) * scale;

		h3_font_draw(1, text, count, x - 0.5f * width, y - (float)h3_font_descent(1) * scale, scale, color, 0);
	}
	else
	{
		char narrow[16];
		long k;

		for (k = 0; k <= count; k++)
			narrow[k] = text[k] < 128 ? (char)text[k] : '?';
		/* (canvas units: the stroke text goes through the helmet's curve, so
		near the middle of the view it lands where it is asked) */
		height /= h3_hud_parts_scale();
		h3_hud_parts_text(narrow, x / h3_hud_parts_scale() - 0.5f * h3_hud_parts_text_width(narrow, height), y / h3_hud_parts_scale() - height,
			height, rgb, alpha);
	}
}

static boolean h3w_team_present(long team_index)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->team_index == team_index)
			return TRUE;
	}
	return FALSE;
}

/* ---------- public code */

/* (game_engine_render_nav_points) a game's goal drawn as Halo 3's
waypoint: TRUE when drawn here (this engine's arrow is not drawn then) */
int h3_hud_waypoints_goal(short local_player_index, long player_index, long goal_index, real_point3d const *position, short nav_index,
	short team_index, long goal_player_index, short render_type)
{
	struct player_datum *viewer;
	short marker = _marker_target;
	float const *rgb;
	float x, y, distance, scale, t;
	long tint;
	char const *engine_name;

	(void)render_type;
	if (!h3w_active())
		return FALSE;
	viewer = player_index != NONE ? player_try_and_get(player_index) : NULL;
	if (!viewer)
		return TRUE;
	h3w.frame++;
	rgb = h3w_color(_navpoint_color_neutral);
	engine_name = game_engine && game_engine->name ? game_engine->name : "";
	if (nav_index == hud_nav_point_index("flag_blue"))
	{
		if (game_engine && game_engine->type == game_engine_ctf)
		{
			/* (a team's flag: the goal is its team's) */
			marker = _marker_flag;
			rgb = h3w_color(_navpoint_color_enemy);
			/* (a team with no players: its flag is not marked) */
			if (goal_index != viewer->team_index && !h3w_team_present(goal_index))
				return TRUE;
			/* (a team's own flag at home has no marker for that team: home is
			where the flag was first seen this game, a flag back on its stand
			is there again) */
			if (goal_index >= 0 && goal_index < 2)
			{
				float dx, dy, dz;

				if (!h3w.flag_home_known[goal_index] || game_time_get() < h3w.flag_home_time[goal_index])
				{
					h3w.flag_home[goal_index] = *position;
					h3w.flag_home_known[goal_index] = TRUE;
				}
				h3w.flag_home_time[goal_index] = game_time_get();
				dx = position->x - h3w.flag_home[goal_index].x, dy = position->y - h3w.flag_home[goal_index].y,
					dz = position->z - h3w.flag_home[goal_index].z;
				if (goal_index == viewer->team_index && dx * dx + dy * dy + dz * dz < 0.25f * 0.25f)
					return TRUE;
			}
		}
		else
		{
			marker = _marker_bomb;
		}
	}
	else if (nav_index == hud_nav_point_index("ball_blue"))
	{
		marker = game_engine && game_engine->type == game_engine_bomb ? _marker_bomb : _marker_ball;
	}
	else if (nav_index == hud_nav_point_index("crown_blue"))
	{
		/* (the active hill: the crown, in the friendly colour) */
		marker = _marker_hill;
		rgb = h3w_color(_navpoint_color_normal);
	}
	else if (nav_index == hud_nav_point_index("target_blue") || nav_index == hud_nav_point_index("target_red"))
	{
		struct player_datum *target = goal_player_index != NONE ? player_try_and_get(goal_player_index) : NULL;

		marker = game_engine && game_engine->type == game_engine_oddball ? _marker_carrier : _marker_target;
		if (target && game_engine_has_teams())
			rgb = h3w_color(target->team_index == viewer->team_index ? _navpoint_color_normal : _navpoint_color_enemy);
		else if (target)
			rgb = h3w_color(_navpoint_color_enemy);
	}
	else if (game_engine && game_engine->type == game_engine_ctf)
	{
		/* (the carrier's way home: his own flag's place) */
		marker = _marker_flag_capture;
		rgb = h3w_color(_navpoint_color_normal);
	}
	else if (!strcmp(engine_name, "territories"))
	{
		marker = _marker_territory;
	}
	else if (!strcmp(engine_name, "assault"))
	{
		marker = _marker_bomb_plant;
		(void)team_index;
	}
	tint = h2_hud_nav_point_tint_get();
	{
		/* (a territory's holder: the friendly colour for the viewer's team, the enemy's for another, grey for none) */
		static float held[3];

		if (tint != NONE)
		{
			held[0] = (float)((tint >> 16) & 255) / 255.0f, held[1] = (float)((tint >> 8) & 255) / 255.0f, held[2] = (float)(tint & 255) / 255.0f;
			rgb = held;
		}
	}
	distance = h3w_distance(local_player_index, position);
	scale = h3w_distance_scale(distance);
	(void)t;
	{
		float wide = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
		float high = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
		float nx, ny, radius;
		boolean in_front = h3w_view_place(position, &nx, &ny);

		radius = sqrtf(nx * nx + ny * ny);
		if (in_front && radius <= H3W_CLAMP_RADIUS)
		{
			/* (on the view: the icon over a down chevron whose tip is on the
			point; drawn over everything, walls too) */
			short sequence = marker_sprites[marker].sequence, index = marker_sprites[marker].sprite;
			float chevron = h3w_sprite_high(marker_sprites[_marker_chevron].sequence, marker_sprites[_marker_chevron].sprite, scale);
			float icon;

			x = 0.5f * wide * (1.0f + nx), y = 0.5f * high * (1.0f + ny);
			if (marker == _marker_territory && goal_index >= 0)
				index = number_sprites[goal_index % (long)NUMBEROF(number_sprites)];
			icon = h3w_sprite_high(sequence, index, scale);
			h3w_sprite_draw(_marker_chevron, x, y - 0.5f * chevron, scale, rgb, 1.0f);
			/* (the icon's foot a third of the way down the chevron: the sprites
			have room around their shapes) */
			h3w_sprite_index_draw(sequence, index, x, y - 0.7f * chevron - 0.5f * icon, scale, 0.0f, rgb, 1.0f);
		}
		else if (radius > 0.0f)
		{
			/* (off the view, near its edge or behind it: one chevron on the
			ellipse at the clamp radius along the point's direction from the
			middle, pointing out along it, dimmer) */
			float ex = nx * H3W_CLAMP_RADIUS / radius, ey = ny * H3W_CLAMP_RADIUS / radius;
			float px = ex * 0.5f * wide, py = ey * 0.5f * high;

			x = 0.5f * wide + px, y = 0.5f * high + py;
			/* (the chevron points down on the sheet: turned to point along the ray) */
			h3w_sprite_index_draw(marker_sprites[_marker_chevron].sequence, marker_sprites[_marker_chevron].sprite, x, y, scale,
				atan2f(py, px) - 1.5707964f, rgb, 0.83f);
		}
	}
	if (h3w_log_on() && (game_time_get() % 30) == 0)
		platform_log("h3 waypoints: goal %ld %s at %.0f %.0f, %.1f away, scale %.2f", goal_index, marker_sprites[marker].name, x, y,
			distance, scale);
	return TRUE;
}

/* (h3_campaign_text.c) a mission's navigation point: a place in the level
marked for the player. As measured: on the view the chevron alone, in the
navpoint normal colour, its tip on the point - no icon, no words, no
distance -, sized by its distance as the other markers; off the view the
same chevron on the clamp ellipse, turned to point outward along the ray to
the point. FALSE: not drawn (no Halo 3 level, the waypoints off or their
sheet not read) */
boolean h3_hud_waypoints_point(short local_player_index, real_point3d const *position)
{
	float wide = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	float high = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	float const *rgb;
	float nx, ny, radius, distance, scale;
	boolean in_front;

	if (!h3_hud_waypoints_setting() || !h3_level_direct_loaded() || !h3_hud_parts_ready() || !position)
		return FALSE;
	h3w_load();
	if (!h3w.loaded)
		return FALSE;
	h3w.frame++;
	rgb = h3w_color(_navpoint_color_normal);
	distance = h3w_distance(local_player_index, position);
	scale = h3w_distance_scale(distance);
	in_front = h3w_view_place(position, &nx, &ny);
	radius = sqrtf(nx * nx + ny * ny);
	if (in_front && radius <= H3W_CLAMP_RADIUS)
	{
		float chevron = h3w_sprite_high(marker_sprites[_marker_chevron].sequence, marker_sprites[_marker_chevron].sprite, scale);
		float x = 0.5f * wide * (1.0f + nx), y = 0.5f * high * (1.0f + ny);

		h3w_sprite_draw(_marker_chevron, x, y - 0.5f * chevron, scale, rgb, 1.0f);
	}
	else if (radius > 0.0f)
	{
		float ex = nx * H3W_CLAMP_RADIUS / radius, ey = ny * H3W_CLAMP_RADIUS / radius;
		float px = ex * 0.5f * wide, py = ey * 0.5f * high;

		h3w_sprite_index_draw(marker_sprites[_marker_chevron].sequence, marker_sprites[_marker_chevron].sprite, 0.5f * wide + px, 0.5f * high + py,
			scale, atan2f(py, px) - 1.5707964f, rgb, 0.83f);
	}
	return TRUE;
}

/* (hud.c) whether a Halo 3 level's waypoints draw the players' markers and
names, in place of this engine's triangles and names over their heads */
/* (h3_warm.c, the loading screen still up) the waypoints' sheet read now, where a game draws them */
void h3_hud_waypoints_read(void)
{
	(void)h3w_active();
}

int h3_hud_waypoints_players_drawn(void)
{
	return h3w_active();
}

/* (hud_render_nav_points) a team game's living teammates: an arrow over
each one's head in the colour of what he is doing, his name over it */
void h3_hud_waypoints_players(short local_player_index)
{
	long player_index = local_player_get_player_index(local_player_index);
	struct player_datum *own, *player;
	struct data_iterator iterator;
	boolean theater;
	long theater_eyes = h3_theater_first_person_unit(local_player_index);

	if (!h3w_active() || player_index == NONE || !(own = player_try_and_get(player_index)))
		return;
	/* (a test: HALO_H3_WAYPOINTS_SHEET=1 shows the whole sheet, white, twice its size, at the view's left) */
	if (HALO_ENV_TICK("HALO_H3_WAYPOINTS_SHEET") && atoi(HALO_ENV_TICK("HALO_H3_WAYPOINTS_SHEET")))
	{
		static float const white[3] = { 1.0f, 1.0f, 1.0f };
		struct bitmap_data *texture = h3w_sheet(white);
		float corners[4][2] = { { 10.0f, 100.0f }, { 10.0f + 2.0f * (float)h3w.width, 100.0f },
			{ 10.0f + 2.0f * (float)h3w.width, 100.0f + 2.0f * (float)h3w.height }, { 10.0f, 100.0f + 2.0f * (float)h3w.height } };

		if (texture)
			h3_hud_parts_quad(texture, (float const (*)[2])corners, 0.0f, 0.0f, (float)h3w.width / (float)h3w.texture_width,
				(float)h3w.height / (float)h3w.texture_height, 0xFFFFFFFFUL, h3_hud_parts_premultiplied());
	}
	/* (a film the Theater plays: every player's name over his head, in his team's colour - not only a team's - and
	not the one whose eyes the view is) */
	theater = h3_theater_names_all();
	if (!game_engine_has_teams() && !theater)
		return;
	h3w.frame++;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long unit_index = *(volatile long *)&player->unit_index;
		struct unit_datum *unit;
		real_point3d head;
		float x, y;
		/* (at rest the triangle is the navpoint normal colour; the player
		navpoint colours are for what he is doing) */
		short state = _navpoint_color_normal;

		if ((!theater && (iterator.datum_index == player_index || player->team_index != own->team_index)) || unit_index == NONE ||
			!object_try_and_get_and_verify_type(unit_index, _object_mask_unit) || (theater && unit_index == theater_eyes))
		{
			continue;
		}
		unit = unit_get(unit_index);
		{
			/* (where he is drawn this frame, not where the last tick left him) */
			real_point3d centre = unit->object.bounding_sphere_center, moved = centre;

			render_interpolation_object_point(unit_index, &moved);
			head = unit->object.position;
			head.x += moved.x - centre.x, head.y += moved.y - centre.y, head.z += moved.z - centre.z;
		}
		/* (the triangle's tip 0.64 world units over his feet: the top of his head) */
		head.z += 0.64f;
		{
			/* (firing: from his first shot, a couple of updates after the
			trigger, until about a second after his last) */
			long slot = iterator.datum_index & 0xFFFF;

			if (slot >= 0 && slot < (long)NUMBEROF(h3w.fired))
			{
				long now = game_time_get();

				if (unit->unit.primary_trigger > 0.0f)
				{
					if (h3w.fired[slot].last == NONE || now - h3w.fired[slot].last > 31 || now < h3w.fired[slot].last)
						h3w.fired[slot].first = now;
					h3w.fired[slot].last = now;
				}
				if (h3w.fired[slot].last != NONE && now >= h3w.fired[slot].first + 2 && now - h3w.fired[slot].last <= 31)
					state = _navpoint_color_firing;
			}
		}
		/* (taking damage: while his recent damage lasts - not measured) */
		if (state == _navpoint_color_normal && (unit->object.recent_body_damage > 0.0f || unit->object.recent_shield_damage > 0.0f))
			state = _navpoint_color_taking_damage;
		if (!h3w_project(&head, &x, &y))
			continue;
		{
			struct waypoint_sprite const *sprite = &h3w.sprites[marker_sprites[_marker_teammate].sequence][marker_sprites[_marker_teammate].sprite];
			float scale = h3w_distance_scale(h3w_distance(local_player_index, &head)), unit_size = h3_hud_parts_scale();
			float high = (float)(sprite->y1 - sprite->y0) * scale * unit_size;

			/* (drawn with its tip on the point; the name centred over it, its
			foot a few pixels over the triangle, its letters the triangle's
			height over 1.1 on the full screen at the largest size) */
			if (theater)
			{
				/* (the team's colour: red and blue in team games, the HUD's white otherwise) */
				static float const team_colors[2][3] = { { 1.0f, 0.35f, 0.3f }, { 0.35f, 0.55f, 1.0f } };
				static float const white[3] = { 1.0f, 1.0f, 1.0f };
				float const *rgb = game_engine_has_teams() && player->team_index >= 0 && player->team_index < 2 ?
					team_colors[player->team_index] : white;

				h3w_name_draw(player->name, x, y - 9.0f * scale * unit_size, 18.75f * scale * unit_size, rgb, 1.0f);
				continue;
			}
			h3w_sprite_draw(_marker_teammate, x, y - 0.5f * high, scale, h3w_color(state), 1.0f);
			h3w_name_draw(player->name, x, y - high - 9.0f * scale * unit_size, 18.75f * scale * unit_size, h3w_color(_navpoint_color_normal), 1.0f);
		}
		if (h3w_log_on() && (game_time_get() % 30) == 0)
			platform_log("h3 waypoints: teammate %ld at %.0f %.0f, colour %d", iterator.datum_index, x, y, (int)state);
	}
}
