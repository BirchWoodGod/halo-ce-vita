/*
H3_HUD_SCOREBOARD.C

Halo 3's scoreboard on a Halo 3 multiplayer level, from the map's own tags -
read from the player's map as the level's scoreboard is first drawn, nothing
of them kept in any file:

- the score display in the HUD's bottom right corner is the HUD definition
  ui\chud\scoreboard, which h3_hud.c reads and draws with its other HUDs.
  This file gives it what the game knows: the two scores and the score to
  win (its meters' inputs), the game type's name and the time left (its two
  lines of text), the state words its widgets ask (a team game or not, who
  leads), the two bars' colours;
- the panel shown while Back is held is the screen ui\halox\scoreboard\
  scoreboard (scn3: its header's texts and bitmaps, its list of 18 row
  places) with the row skin ui\halox\scoreboard\scoreboard (skn3: a row's
  bar, its highlight lines, the place, emblem, name, service tag and score),
  the strings ui\halox\scoreboard\scoreboard_strings and
  multiplayer\team_names, the team colours of multiplayer\multiplayer_globals.
  It is drawn in place of this engine's scoreboard (game_engine.c), in a
  full-screen view; a split screen keeps this engine's.

The screen tags are read as h3_forge_ui.c reads Halo 3's Forge screens (the
same layouts - MCC's, as h3_cache.c translates the 360's -, the same 1152 x
640 frame, Halo 3's fonts from maps\fonts, the same linear-light blending of
the interface's colours and texels).

The rows: a team game's teams by score, each team's bar and then its players
by score (a team's players without a place of their own); else the players
by score. A place is shared by equal scores. The viewer's own row - in a team
game the viewer's team's row - has the skin's highlight lines; a dead player's emblem is
under the skin's dead marker. The emblem itself is a stand-in: a square of
the player's armour colour.

HALO_H3_HUD_SCOREBOARD=0: this engine's scoreboard and h3_hud.c's plain
score bars, as before. HALO_H3_HUD_SCOREBOARD_LOG=1: the tags logged as read.
*/

#include "cseries.h"
#include "h3_cache.h"
#include "h3_level.h"
#include "h3_spartan.h"
#include "h3_appearance.h"
#include "h3_hud_parts.h"
#include "h3_hud_scoreboard.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "interface/interface.h"
#include "main/main.h"
#include "memory/data.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "bitmaps/bitmap_group.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "h3_font.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)

boolean h3_hud_scoreboard_enabled(void) { return FALSE; }
boolean h3_hud_scoreboard_values(short local_player_index, struct h3_hud_scoreboard_values *values) { (void)local_player_index; (void)values; return FALSE; }
boolean h3_hud_scoreboard_text(char const *name, wchar_t *out, long size) { (void)name; (void)out; (void)size; return FALSE; }
boolean h3_hud_scoreboard_text_draw(wchar_t const *text, short font, float x, float y, float origin, float scale, float const *rgb, float alpha) { (void)text; (void)font; (void)x; (void)y; (void)origin; (void)scale; (void)rgb; (void)alpha; return FALSE; }
int h3_hud_scoreboard_draw(long player_index, float alpha) { (void)player_index; (void)alpha; return FALSE; }
float h3_hud_scoreboard_panel_shown(void) { return 0.0f; }

#else

#undef malloc
#undef free
#undef calloc
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

void platform_log(char const *format, ...);
extern unsigned long halo_map_generation;
extern struct game_variant global_variant;   /* (game_engine.c) */
int h3_net_score_seconds(void);
boolean h3_gametypes_scored_by_player(void); /* (h3_gametypes.c) */

/* ---------- constants */

enum
{
	H3SB_FRAME_WIDTH = 1152,
	H3SB_FRAME_HEIGHT = 640,
	H3SB_MAXIMUM_BITMAPS = 24,
	H3SB_MAXIMUM_TEXTS = 24,
	H3SB_MAXIMUM_SLOTS = 24,
	H3SB_MAXIMUM_SKIN_TEXTS = 12,
	H3SB_MAXIMUM_SKIN_BITMAPS = 16,
	H3SB_MAXIMUM_TEXTURES = 24,
	H3SB_MAXIMUM_SEQUENCES = 4,
	H3SB_MAXIMUM_FRAMES = 4,
	H3SB_MAXIMUM_STRINGS = 6000,
	H3SB_MAXIMUM_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	H3SB_MAXIMUM_ROWS = H3SB_MAXIMUM_PLAYERS + 8,
	H3SB_TEAMS = 8,
	H3SB_TEXT = 96,
};

/* ---------- definitions */

struct h3sb_texture
{
	long tag;
	struct bitmap_data *bitmap;
	long width, height, texture_width, texture_height;
	short sequence_count;
	short frame_count[H3SB_MAXIMUM_SEQUENCES];
	float frames[H3SB_MAXIMUM_SEQUENCES][H3SB_MAXIMUM_FRAMES][4];   /* (left, right, top, bottom: shares of the image) */
};

struct h3sb_bitmap
{
	short bounds[4];             /* (top, left, bottom, right) */
	short depth, sequence, frame, blend;
	long tag;
	unsigned long flags;
	char name[32];
	char group[32];
};

struct h3sb_text
{
	short bounds[4];
	unsigned long value;
	char value_name[32];
	char name[32];
	float color[3];
	unsigned long flags;         /* (3 left, 4 right justified, 6 uppercase, 16 no shadow) */
	short font;
	char group[32];
};

struct h3sb_string
{
	unsigned long id;
	unsigned long offset;
};

struct h3sb_row
{
	boolean team;                /* (a team's bar; else a player's row) */
	long team_index;
	long player_index;
	long score;
	short place;
	boolean local, dead;
	float color[3];              /* (the bar's: linear) */
};

static struct
{
	boolean tried, loaded;
	long scenario_index;
	unsigned long generation;
	short origin[2];             /* (the screen's top left in the frame: top, left) */
	short bitmap_count, text_count;
	struct h3sb_bitmap bitmaps[H3SB_MAXIMUM_BITMAPS];
	struct h3sb_text texts[H3SB_MAXIMUM_TEXTS];
	/* the row list: its row places, and a row's skin */
	short slot_count;
	short slot_top[H3SB_MAXIMUM_SLOTS], slot_left[H3SB_MAXIMUM_SLOTS];
	short skin_text_count, skin_bitmap_count;
	struct h3sb_text skin_texts[H3SB_MAXIMUM_SKIN_TEXTS];
	struct h3sb_bitmap skin_bitmaps[H3SB_MAXIMUM_SKIN_BITMAPS];
	struct h3sb_texture textures[H3SB_MAXIMUM_TEXTURES];
	long texture_count;
	struct bitmap_data *white;
	/* the interface's text colours (the globals' presets) */
	long color_count;
	unsigned long color_ids[32];
	float colors[32][3];
	float default_color[3];
	/* the map's English strings, and the ranges of them these tags' string lists own */
	struct h3sb_string *strings;
	long string_count;
	char *string_data;
	long screen_strings[2], team_strings[2];
	char const *title_string;   /* (the header's: the screen's string "game") */
	/* the teams' */
	float team_colors[H3SB_TEAMS][3];
	boolean team_colors_read;
	/* the panel's fade: when it was last drawn, when it began to open and to close (milliseconds) */
	unsigned long drawn_at, opened_at, closing_at;
	float last_alpha, shown;
	boolean closing;
} h3sb;

static float h3sb_scale, h3sb_left, h3sb_top;

/* ---------- private code: settings */

static boolean h3sb_log(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H3_HUD_SCOREBOARD_LOG") && atoi(getenv("HALO_H3_HUD_SCOREBOARD_LOG"));
	return on != 0;
}

boolean h3_hud_scoreboard_enabled(void)
{
	static unsigned long seen = ~0UL;
	static boolean on = TRUE;
	extern volatile unsigned long halo_settings_generation;

	if (seen != halo_settings_generation)
	{
		char const *value = getenv("HALO_H3_HUD_SCOREBOARD");

		seen = halo_settings_generation;
		on = !(value && *value && atoi(value) == 0);
	}
	return on;
}

/* ---------- private code: the map file itself (its strings) */

static unsigned long be32(unsigned char const *p)
{
	return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3];
}

static unsigned short be16(unsigned char const *p)
{
	return (unsigned short)((p[0] << 8) | p[1]);
}

struct h3sb_raw
{
	FILE *file;
	unsigned long masks[4], section_address[4], section_size[4];
	unsigned long virtual_base, tag_file;
	long tag_count, group_count;
	unsigned char *tags, *groups, *debug;
	unsigned long debug_file, debug_size;
	long name_count;
	unsigned long names_data, names_index;
};

static boolean raw_at(struct h3sb_raw *raw, unsigned long offset, unsigned long size, void *out)
{
	return fseek(raw->file, (long)offset, SEEK_SET) == 0 && fread(out, 1, size, raw->file) == size;
}

static unsigned long raw_v2f(struct h3sb_raw const *raw, unsigned long address)
{
	return address - raw->virtual_base + raw->tag_file;
}

static void raw_close(struct h3sb_raw *raw)
{
	if (raw->file)
		fclose(raw->file);
	free(raw->tags);
	free(raw->groups);
	free(raw->debug);
	memset(raw, 0, sizeof(*raw));
}

/* an Xbox 360 map's header, tag index and tag names (h3_forge_ui.c's reader) */
static boolean raw_open(struct h3sb_raw *raw, char const *name)
{
	unsigned char header[0x500], index[16];
	char path[512];
	int k;

	memset(raw, 0, sizeof(*raw));
	snprintf(path, sizeof(path), "%s%s.map", h3_maps_directory_of(name), name);
	if (!(raw->file = fopen(path, "rb")) || !raw_at(raw, 0, sizeof(header), header) || memcmp(header, "head", 4) || be32(header + 4) != 11)
	{
		raw_close(raw);
		return FALSE;
	}
	for (k = 0; k < 4; k++)
	{
		raw->masks[k] = be32(header + 0x46C + 4 * k);
		raw->section_address[k] = be32(header + 0x47C + 8 * k);
		raw->section_size[k] = be32(header + 0x480 + 8 * k);
	}
	raw->virtual_base = be32(header + 0x2E8);
	raw->tag_file = raw->section_address[2] + raw->masks[2];
	raw->debug_file = raw->section_address[0] + raw->masks[0];
	raw->debug_size = raw->section_size[0];
	raw->name_count = (long)be32(header + 0x2B4);
	raw->names_data = be32(header + 0x2B8) + raw->masks[0] - raw->debug_file;
	raw->names_index = be32(header + 0x2C0) + raw->masks[0] - raw->debug_file;
	if (!raw_at(raw, raw_v2f(raw, be32(header + 0x10)), 16, index))
	{
		raw_close(raw);
		return FALSE;
	}
	raw->group_count = (long)be32(index);
	raw->tag_count = (long)be32(index + 8);
	if (raw->group_count < 1 || raw->group_count > 1024 || raw->tag_count < 1 || raw->tag_count > 65536 || raw->debug_size > (64UL << 20) ||
		!(raw->groups = malloc((size_t)raw->group_count * 16)) || !(raw->tags = malloc((size_t)raw->tag_count * 8)) ||
		!(raw->debug = malloc(raw->debug_size)) ||
		!raw_at(raw, raw_v2f(raw, be32(index + 4)), (unsigned long)raw->group_count * 16, raw->groups) ||
		!raw_at(raw, raw_v2f(raw, be32(index + 12)), (unsigned long)raw->tag_count * 8, raw->tags) ||
		!raw_at(raw, raw->debug_file, raw->debug_size, raw->debug))
	{
		raw_close(raw);
		return FALSE;
	}
	return TRUE;
}

/* a tag of group (NULL name: the first) its file offset; 0 none */
static unsigned long raw_find(struct h3sb_raw const *raw, unsigned long group, char const *name)
{
	long i;

	for (i = 0; i < raw->tag_count; i++)
	{
		unsigned short g = be16(raw->tags + 8 * i);
		unsigned long at;

		if (g == 0xFFFF || g >= raw->group_count || be32(raw->groups + 16 * g) != group)
			continue;
		if (name)
		{
			if (i >= raw->name_count || raw->names_index + 4 * (unsigned long)i + 4 > raw->debug_size)
				continue;
			at = raw->names_data + be32(raw->debug + raw->names_index + 4 * i);
			if (at + strlen(name) + 1 > raw->debug_size || memcmp(raw->debug + at, name, strlen(name) + 1) != 0)
				continue;
		}
		return raw_v2f(raw, be32(raw->tags + 8 * i + 4));
	}
	return 0;
}

/* the English strings: the globals' locale (its index and data in the locale section) */
static void strings_read(struct h3sb_raw *raw)
{
	unsigned long matg = raw_find(raw, 'matg', NULL);
	unsigned char locale[16], *index = NULL;
	unsigned long count, size;
	long i;

	if (!matg || !raw_at(raw, matg + 0x1C4, 16, locale))
		return;
	count = be32(locale);
	size = be32(locale + 4);
	if (count < 1 || count > H3SB_MAXIMUM_STRINGS || size < 1 || size > (4UL << 20) || !(index = malloc(count * 8)) ||
		!(h3sb.string_data = malloc(size + 1)) || !(h3sb.strings = calloc(count, sizeof(*h3sb.strings))) ||
		!raw_at(raw, be32(locale + 8) + raw->masks[3], count * 8, index) ||
		!raw_at(raw, be32(locale + 12) + raw->masks[3], size, h3sb.string_data))
	{
		free(index);
		free(h3sb.string_data);
		free(h3sb.strings);
		h3sb.string_data = NULL;
		h3sb.strings = NULL;
		return;
	}
	h3sb.string_data[size] = 0;
	for (i = 0; i < (long)count; i++)
	{
		h3sb.strings[i].id = be32(index + 8 * i);
		h3sb.strings[i].offset = be32(index + 8 * i + 4) < size ? be32(index + 8 * i + 4) : size;
	}
	h3sb.string_count = (long)count;
	free(index);
}

/* a string list's English range (unic: its first string and its count) */
static void unic_range(struct h3sb_raw *raw, char const *name, long *range)
{
	unsigned long at = name ? raw_find(raw, 'unic', name) : 0;
	unsigned char bytes[4];

	range[0] = range[1] = 0;
	if (at && raw_at(raw, at + 0x20, 4, bytes))
	{
		range[0] = be16(bytes);
		range[1] = be16(bytes + 2);
	}
}

/* a string id's English text as stored, in a string list's range; NULL */
static char const *string_raw(long const *range, unsigned long id)
{
	long i;

	if (!id || !h3sb.strings)
		return NULL;
	for (i = range[0]; i < range[0] + range[1] && i < h3sb.string_count; i++)
		if (h3sb.strings[i].id == id)
			return h3sb.string_data + h3sb.strings[i].offset;
	return NULL;
}

/* a string list's string by its string id's name ("score"); NULL */
static char const *string_named(struct h3_cache *cache, long const *range, char const *name)
{
	long i;

	if (!h3sb.strings)
		return NULL;
	for (i = range[0]; i < range[0] + range[1] && i < h3sb.string_count; i++)
	{
		char const *id_name = h3_cache_string(cache, h3sb.strings[i].id);

		if (id_name && !strcmp(id_name, name))
			return h3sb.string_data + h3sb.strings[i].offset;
	}
	return NULL;
}

/* UTF-8 as stored to wide characters, its markup (<...>) left out */
static void wide_from_utf8(wchar_t *out, long size, char const *in)
{
	long n = 0;
	unsigned char const *p = (unsigned char const *)in;

	while (*p && n < size - 1)
	{
		unsigned long c = *p++;

		if (c == '<')
		{
			while (*p && *p != '>')
				p++;
			if (*p)
				p++;
			continue;
		}
		if (c >= 0xC0 && c < 0xE0 && (p[0] & 0xC0) == 0x80)
			c = ((c & 0x1F) << 6) | (p[0] & 0x3F), p += 1;
		else if (c >= 0xE0 && c < 0xF0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80)
			c = ((c & 0x0F) << 12) | ((unsigned long)(p[0] & 0x3F) << 6) | (p[1] & 0x3F), p += 2;
		else if (c >= 0x80)
			continue;
		if (c == '\r' || c == '\n')
			c = ' ';
		out[n++] = (wchar_t)c;
	}
	out[n] = 0;
}

static void wide_from_ascii(wchar_t *out, long size, char const *in)
{
	long n = 0;

	while (in[n] && n < size - 1)
	{
		out[n] = (wchar_t)(unsigned char)in[n];
		n++;
	}
	out[n] = 0;
}

/* ---------- private code: the gui tags (h3_cache.c's, MCC's layout: h3_forge_ui.c's readers) */

static void rect_read(struct h3_cache *cache, unsigned long at, short *bounds)
{
	int k;

	for (k = 0; k < 4; k++)
		bounds[k] = h3_cache_read16(cache, at + 2 * k);
}

static void name_of(struct h3_cache *cache, unsigned long id, char *out, unsigned long size)
{
	char const *text = id ? h3_cache_string(cache, id) : NULL;

	snprintf(out, size, "%s", text ? text : "");
}

static void color_of(unsigned long id, float *rgb)
{
	long k;

	memcpy(rgb, h3sb.default_color, sizeof(h3sb.default_color));
	for (k = 0; k < h3sb.color_count; k++)
	{
		if (h3sb.color_ids[k] == id)
		{
			memcpy(rgb, h3sb.colors[k], sizeof(h3sb.colors[k]));
			return;
		}
	}
}

static void texture_want(long tag)
{
	long k;

	if (tag == NONE)
		return;
	for (k = 0; k < h3sb.texture_count; k++)
		if (h3sb.textures[k].tag == tag)
			return;
	if (h3sb.texture_count < H3SB_MAXIMUM_TEXTURES)
	{
		memset(&h3sb.textures[h3sb.texture_count], 0, sizeof(h3sb.textures[0]));
		h3sb.textures[h3sb.texture_count++].tag = tag;
	}
}

/* a text widget (0x4C: flags 0x10, name 0x14, bounds 0x1C, value 0x40, colour 0x44, font 0x48) */
static void text_widget_read(struct h3_cache *cache, unsigned long at, short const *offset, struct h3sb_text *text)
{
	memset(text, 0, sizeof(*text));
	name_of(cache, h3_cache_read32(cache, at + 0x14), text->name, sizeof(text->name));
	rect_read(cache, at + 0x1C, text->bounds);
	text->flags = h3_cache_read32(cache, at + 0x10);
	text->font = h3_cache_read16(cache, at + 0x48);
	text->value = h3_cache_read32(cache, at + 0x40);
	name_of(cache, text->value, text->value_name, sizeof(text->value_name));
	color_of(h3_cache_read32(cache, at + 0x44), text->color);
	text->bounds[0] += offset[0], text->bounds[2] += offset[0];
	text->bounds[1] += offset[1], text->bounds[3] += offset[1];
	if (h3sb_log())
		platform_log("h3 scoreboard:   text %s value %s colour %s (%.2f %.2f %.2f) flags %lx font %d bounds %d %d %d %d", text->name,
			text->value_name, h3_cache_string(cache, h3_cache_read32(cache, at + 0x44)), text->color[0], text->color[1], text->color[2],
			text->flags, (int)text->font, text->bounds[0], text->bounds[1], text->bounds[2], text->bounds[3]);
}

/* a bitmap widget (0x6C: flags 0x10, name 0x14, depth 0x1A, bounds 0x1C, bitmap 0x3C, blend 0x5C, sequence 0x5E, frame 0x60) */
static void bitmap_widget_read(struct h3_cache *cache, unsigned long at, short const *offset, struct h3sb_bitmap *bitmap)
{
	memset(bitmap, 0, sizeof(*bitmap));
	name_of(cache, h3_cache_read32(cache, at + 0x14), bitmap->name, sizeof(bitmap->name));
	bitmap->depth = h3_cache_read16(cache, at + 0x1A);
	rect_read(cache, at + 0x1C, bitmap->bounds);
	bitmap->tag = h3_cache_reference(cache, at + 0x3C);
	bitmap->sequence = h3_cache_read16(cache, at + 0x5E);
	bitmap->frame = h3_cache_read16(cache, at + 0x60);
	bitmap->flags = h3_cache_read32(cache, at + 0x10);
	bitmap->blend = h3_cache_read16(cache, at + 0x5C);
	bitmap->bounds[0] += offset[0], bitmap->bounds[2] += offset[0];
	bitmap->bounds[1] += offset[1], bitmap->bounds[3] += offset[1];
	texture_want(bitmap->tag);
	if (h3sb_log())
		platform_log("h3 scoreboard:   bitmap %s tag %s flags %lx blend %d depth %d bounds %d %d %d %d sequence %d frame %d", bitmap->name,
			bitmap->tag != NONE ? h3_cache_tag_name(cache, bitmap->tag) : "-", bitmap->flags, (int)bitmap->blend, (int)bitmap->depth,
			bitmap->bounds[0], bitmap->bounds[1], bitmap->bounds[2], bitmap->bounds[3], (int)bitmap->sequence, (int)bitmap->frame);
}

/* the row skin (skn3: texts 0x4, bitmaps 0x10): every widget of a row */
static void skin_read(struct h3_cache *cache, long tag)
{
	struct h3_cache_tag t;
	long count, k;
	unsigned long elements;
	static short const zero[2] = { 0, 0 };

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'skn3')
		return;
	if (h3sb_log())
		platform_log("h3 scoreboard:  skin %s", h3_cache_tag_name(cache, tag));
	if (h3_cache_block(cache, t.address + 0x4, 0x4C, &count, &elements))
		for (k = 0; k < count && h3sb.skin_text_count < H3SB_MAXIMUM_SKIN_TEXTS; k++)
			text_widget_read(cache, elements + 0x4C * (unsigned long)k, zero, &h3sb.skin_texts[h3sb.skin_text_count++]);
	if (h3_cache_block(cache, t.address + 0x10, 0x6C, &count, &elements))
		for (k = 0; k < count && h3sb.skin_bitmap_count < H3SB_MAXIMUM_SKIN_BITMAPS; k++)
			bitmap_widget_read(cache, elements + 0x6C * (unsigned long)k, zero, &h3sb.skin_bitmaps[h3sb.skin_bitmap_count++]);
}

/* the row list (a list widget, 0x80: its template lst3 0, bounds 0x1C, skin 0x40, items 0x54 of
0x30 - bounds 0xC; a template: bounds 0xC, skin 0x30, items 0x44): the first with rows is the
scoreboard's */
static void list_widget_read(struct h3_cache *cache, unsigned long at, short const *offset)
{
	short bounds[4], point[2];
	long count, k, skin, parent;
	unsigned long items;
	struct h3_cache_tag t;

	if (h3sb.slot_count)
		return;
	rect_read(cache, at + 0x1C, bounds);
	point[0] = (short)(bounds[0] + offset[0]);
	point[1] = (short)(bounds[1] + offset[1]);
	skin = h3_cache_reference(cache, at + 0x40);
	parent = h3_cache_reference(cache, at);
	if (parent != NONE && !(h3_cache_tag_get(cache, parent, &t) && t.group_tag == 'lst3'))
		parent = NONE;
	if (skin == NONE && parent != NONE)
		skin = h3_cache_reference(cache, t.address + 0x30);
	if (!h3_cache_block(cache, at + 0x54, 0x30, &count, &items) || count < 1)
	{
		if (parent == NONE || !h3_cache_block(cache, t.address + 0x44, 0x30, &count, &items) || count < 1)
			return;
		rect_read(cache, t.address + 0xC, bounds);
		point[0] = (short)(point[0] + bounds[0]);
		point[1] = (short)(point[1] + bounds[1]);
	}
	for (k = 0; k < count && h3sb.slot_count < H3SB_MAXIMUM_SLOTS; k++)
	{
		h3sb.slot_top[h3sb.slot_count] = (short)(point[0] + h3_cache_read16(cache, items + 0x30 * (unsigned long)k + 0xC));
		h3sb.slot_left[h3sb.slot_count++] = (short)(point[1] + h3_cache_read16(cache, items + 0x30 * (unsigned long)k + 0xE));
	}
	if (h3sb_log())
		platform_log("h3 scoreboard:  list at %d %d, %d rows (first %d %d, second %d %d), template %s", (int)point[0], (int)point[1],
			(int)h3sb.slot_count, (int)h3sb.slot_top[0], (int)h3sb.slot_left[0], (int)h3sb.slot_top[h3sb.slot_count > 1],
			(int)h3sb.slot_left[h3sb.slot_count > 1], parent != NONE ? h3_cache_tag_name(cache, parent) : "-");
	skin_read(cache, skin);
}

static void group_contents_read(struct h3_cache *cache, unsigned long lists, unsigned long texts, unsigned long bitmaps, short const *offset,
	char const *group)
{
	long count, k;
	unsigned long elements;

	if (h3_cache_block(cache, lists, 0x80, &count, &elements))
		for (k = 0; k < count; k++)
			list_widget_read(cache, elements + 0x80 * (unsigned long)k, offset);
	if (h3_cache_block(cache, texts, 0x4C, &count, &elements))
	{
		for (k = 0; k < count && h3sb.text_count < H3SB_MAXIMUM_TEXTS; k++)
		{
			struct h3sb_text *text = &h3sb.texts[h3sb.text_count++];

			text_widget_read(cache, elements + 0x4C * (unsigned long)k, offset, text);
			snprintf(text->group, sizeof(text->group), "%s", group);
		}
	}
	if (h3_cache_block(cache, bitmaps, 0x6C, &count, &elements))
	{
		for (k = 0; k < count && h3sb.bitmap_count < H3SB_MAXIMUM_BITMAPS; k++)
		{
			struct h3sb_bitmap *bitmap = &h3sb.bitmaps[h3sb.bitmap_count++];

			bitmap_widget_read(cache, elements + 0x6C * (unsigned long)k, offset, bitmap);
			snprintf(bitmap->group, sizeof(bitmap->group), "%s", group);
		}
	}
}

/* the screen (scn3: bounds 0xC - from the frame's middle -, groups 0x5C of 0x6C - its template
grup 0, name 0x14, bounds 0x1C, lists 0x3C, texts 0x48, bitmaps 0x54; a grup: bounds 0xC, lists
0x2C, texts 0x38, bitmaps 0x44) */
static boolean screen_read(struct h3_cache *cache, long tag)
{
	struct h3_cache_tag t;
	long count, k;
	unsigned long groups;
	short own[4];

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'scn3')
		return FALSE;
	rect_read(cache, t.address + 0xC, own);
	/* (its top edge lies 3 frame units higher on the 360's screen than its bounds from the frame's
	middle put it: the header's line at 60 of 720 lines) */
	h3sb.origin[0] = (short)(H3SB_FRAME_HEIGHT / 2 + own[0] - 3);
	h3sb.origin[1] = (short)(H3SB_FRAME_WIDTH / 2 + own[1]);
	if (h3sb_log())
		platform_log("h3 scoreboard: screen %s: bounds %d %d %d %d", h3_cache_tag_name(cache, tag), own[0], own[1], own[2], own[3]);
	if (!h3_cache_block(cache, t.address + 0x5C, 0x6C, &count, &groups))
		return FALSE;
	for (k = 0; k < count; k++)
	{
		unsigned long at = groups + 0x6C * (unsigned long)k;
		short bounds[4];
		long parent = h3_cache_reference(cache, at);
		struct h3_cache_tag pt;
		char group[32];

		name_of(cache, h3_cache_read32(cache, at + 0x14), group, sizeof(group));
		rect_read(cache, at + 0x1C, bounds);
		if (h3sb_log())
			platform_log("h3 scoreboard:  group %s flags %lx bounds %d %d %d %d template %s", group, h3_cache_read32(cache, at + 0x10), bounds[0],
				bounds[1], bounds[2], bounds[3], parent != NONE ? h3_cache_tag_name(cache, parent) : "-");
		bounds[0] = (short)(bounds[0] + h3sb.origin[0]);
		bounds[1] = (short)(bounds[1] + h3sb.origin[1]);
		group_contents_read(cache, at + 0x3C, at + 0x48, at + 0x54, bounds, group);
		if (parent != NONE && h3_cache_tag_get(cache, parent, &pt) && pt.group_tag == 'grup')
		{
			short parent_bounds[4], offset[2];

			rect_read(cache, pt.address + 0xC, parent_bounds);
			offset[0] = (short)(bounds[0] + parent_bounds[0]);
			offset[1] = (short)(bounds[1] + parent_bounds[1]);
			group_contents_read(cache, pt.address + 0x2C, pt.address + 0x38, pt.address + 0x44, offset, group);
		}
	}
	return h3sb.slot_count > 0;
}

/* the interface's text colours (the user interface globals: the default 0x54, presets 0x74 of 0x14) */
static void colors_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'wigl', NULL), count, k;
	struct h3_cache_tag t;
	unsigned long presets;

	h3sb.default_color[0] = h3sb.default_color[1] = h3sb.default_color[2] = 1.0f;
	h3sb.color_count = 0;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t))
		return;
	for (k = 0; k < 3; k++)
		h3sb.default_color[k] = h3_cache_readf(cache, t.address + 0x54 + 4 + 4 * k);
	if (h3_cache_block(cache, t.address + 0x74, 0x14, &count, &presets))
	{
		for (k = 0; k < count && h3sb.color_count < 32; k++)
		{
			unsigned long at = presets + 0x14 * (unsigned long)k;
			int c;

			h3sb.color_ids[h3sb.color_count] = h3_cache_read32(cache, at);
			for (c = 0; c < 3; c++)
				h3sb.colors[h3sb.color_count][c] = h3_cache_readf(cache, at + 8 + 4 * c);
			h3sb.color_count++;
		}
	}
}

/* the teams' colours: the multiplayer globals' universal block's (0) team colours (0x30, of
0xC: linear red, green, blue), the first eight */
static void team_colors_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'mulg', NULL), count, k;
	struct h3_cache_tag t;
	unsigned long universal, colors;

	h3sb.team_colors_read = FALSE;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address, 4, &count, &universal) || count < 1 ||
		!h3_cache_block(cache, universal + 0x30, 0xC, &count, &colors) || count < H3SB_TEAMS)
	{
		return;
	}
	for (k = 0; k < H3SB_TEAMS; k++)
	{
		int c;

		for (c = 0; c < 3; c++)
		{
			float v = h3_cache_readf(cache, colors + 0xC * (unsigned long)k + 4 * (unsigned long)c);

			h3sb.team_colors[k][c] = v > 0.0f && v <= 1.0f ? v : 0.0f;
		}
	}
	h3sb.team_colors_read = TRUE;
}

/* ---------- private code: textures */

static long power_of_two(long n)
{
	long p = 4;

	while (p < n && p < 4096)
		p <<= 1;
	return p;
}

static struct h3sb_texture *texture_of(long tag)
{
	long k;

	for (k = 0; k < h3sb.texture_count; k++)
		if (h3sb.textures[k].tag == tag)
			return h3sb.textures[k].bitmap ? &h3sb.textures[k] : NULL;
	return NULL;
}

/* Halo 3 draws its interface in linear light into a target the display encodes; this engine
draws into the encoded picture: a colour is drawn as its square root, a blended texel made so
that blending it gives what blending light gives (h3_forge_ui.c's) */
static void ui_linear_texel(unsigned char *t)
{
	float a = t[3] / 255.0f, c = (t[0] > t[1] ? (t[0] > t[2] ? t[0] : t[2]) : (t[1] > t[2] ? t[1] : t[2])) / 255.0f;
	float under = 1.0f - sqrtf(1.0f - a), over = c * sqrtf(a), made = under > over ? under : over;
	int k;

	if (a <= 0.0f || a >= 1.0f || made <= 0.0f)
		return;
	for (k = 0; k < 3; k++)
	{
		float v = t[k] * sqrtf(a) / made;

		t[k] = (unsigned char)(v > 255.0f ? 255.0f : v + 0.5f);
	}
	t[3] = (unsigned char)(made * 255.0f + 0.5f);
}

/* every bitmap wanted read (its first image), made a texture its sides' powers of two; its
sequences' sprites' rectangles (bitm 0x54 of 0x40: sprites 0x34 of 0x20 - left 8, right 0xC, top
0x10, bottom 0x14) */
static void textures_read(struct h3_cache *cache)
{
	long tags[H3SB_MAXIMUM_TEXTURES], k;
	unsigned char *pixels[H3SB_MAXIMUM_TEXTURES];
	unsigned long widths[H3SB_MAXIMUM_TEXTURES], heights[H3SB_MAXIMUM_TEXTURES];

	memset(pixels, 0, sizeof(pixels));
	memset(widths, 0, sizeof(widths));
	memset(heights, 0, sizeof(heights));
	for (k = 0; k < h3sb.texture_count; k++)
		tags[k] = h3sb.textures[k].tag;
	h3_bitmaps_read_rgba(cache, tags, h3sb.texture_count, pixels, widths, heights);
	for (k = 0; k < h3sb.texture_count; k++)
	{
		struct h3sb_texture *texture = &h3sb.textures[k];
		struct h3_cache_tag t;
		long count, s, x, y, tw, th;
		unsigned long sequences, n, i;
		unsigned char *bgra;

		if (!pixels[k])
			continue;
		texture->width = (long)widths[k];
		texture->height = (long)heights[k];
		tw = power_of_two(texture->width);
		th = power_of_two(texture->height);
		n = (unsigned long)(texture->width * texture->height);
		if (h3sb_log() && texture->height == 1)
			for (x = 0; x < texture->width; x += 16)
				platform_log("h3 scoreboard:   %s texel %ld: %d %d %d %d", h3_cache_tag_name(cache, texture->tag), x, pixels[k][4 * x],
					pixels[k][4 * x + 1], pixels[k][4 * x + 2], pixels[k][4 * x + 3]);
		for (i = 0; i < n; i++)
			ui_linear_texel(pixels[k] + 4 * i);
		if ((bgra = calloc((size_t)(tw * th), 4)) != NULL)
		{
			for (y = 0; y < texture->height; y++)
			{
				for (x = 0; x < texture->width; x++)
				{
					unsigned char const *in = pixels[k] + 4 * (y * texture->width + x);
					unsigned char *out = bgra + 4 * (y * tw + x);

					out[0] = in[2], out[1] = in[1], out[2] = in[0], out[3] = in[3];
				}
				/* (the padding to the power of two: the image's last column again, so that a stretched
				image - a 352 x 1 bar - is not filtered towards the empty texels) */
				for (x = texture->width; x < tw; x++)
					memcpy(bgra + 4 * (y * tw + x), bgra + 4 * (y * tw + texture->width - 1), 4);
			}
			for (y = texture->height; y < th; y++)
				memcpy(bgra + 4 * (y * tw), bgra + 4 * ((texture->height - 1) * tw), (size_t)tw * 4);
			texture->bitmap = h3_hud_parts_texture_new(tw, th, bgra);
			texture->texture_width = tw;
			texture->texture_height = th;
			free(bgra);
		}
		h3_bitmap_free(pixels[k]);
		if (h3_cache_tag_get(cache, texture->tag, &t) && h3_cache_block(cache, t.address + 0x54, 0x40, &count, &sequences))
		{
			for (s = 0; s < count && s < H3SB_MAXIMUM_SEQUENCES; s++)
			{
				long sprite_count, f;
				unsigned long sprites;

				if (h3_cache_block(cache, sequences + 0x40 * (unsigned long)s + 0x34, 0x20, &sprite_count, &sprites))
				{
					for (f = 0; f < sprite_count && f < H3SB_MAXIMUM_FRAMES; f++)
					{
						texture->frames[s][f][0] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 8);
						texture->frames[s][f][1] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 0xC);
						texture->frames[s][f][2] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 0x10);
						texture->frames[s][f][3] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 0x14);
						texture->frame_count[s] = (short)(f + 1);
						if (h3sb_log())
							platform_log("h3 scoreboard:   %s sequence %ld frame %ld: %.4f %.4f %.4f %.4f", h3_cache_tag_name(cache, texture->tag), s, f,
								texture->frames[s][f][0], texture->frames[s][f][1], texture->frames[s][f][2], texture->frames[s][f][3]);
					}
				}
				texture->sequence_count = (short)(s + 1);
			}
		}
		if (h3sb_log())
			platform_log("h3 scoreboard: texture %s %ldx%ld, %d sequences", h3_cache_tag_name(cache, texture->tag), texture->width, texture->height,
				(int)texture->sequence_count);
	}
}

/* ---------- private code: the load */

static void h3sb_discard(void)
{
	long k;

	for (k = 0; k < h3sb.texture_count; k++)
		h3_hud_parts_texture_free(h3sb.textures[k].bitmap);
	h3_hud_parts_texture_free(h3sb.white);
	free(h3sb.strings);
	free(h3sb.string_data);
	memset(&h3sb, 0, sizeof(h3sb));
}

static void h3sb_load(void)
{
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	struct h3_cache *cache;
	struct h3sb_raw raw;
	long screen;

	if (h3sb.tried && h3sb.scenario_index == global_scenario_index && h3sb.generation == halo_map_generation)
		return;
	h3sb_discard();
	h3sb.tried = TRUE;
	h3sb.scenario_index = global_scenario_index;
	h3sb.generation = halo_map_generation;
	if (!scenario || strncmp(scenario, "h3\\", 3) || !h3_level_direct_loaded() || h3_level_direct_odst())
		return;
	if (!(cache = h3_hud_parts_cache()))
		return;
	if (h3sb_log())
		platform_log("h3 scoreboard: reading the map's strings");
	if (raw_open(&raw, scenario + 3))
	{
		strings_read(&raw);
		unic_range(&raw, "ui\\halox\\scoreboard\\scoreboard_strings", h3sb.screen_strings);
		unic_range(&raw, "multiplayer\\team_names", h3sb.team_strings);
		raw_close(&raw);
	}
	h3sb.title_string = string_named(cache, h3sb.screen_strings, "game");
	colors_read(cache);
	team_colors_read(cache);
	screen = h3_cache_find_tag(cache, 'scn3', "ui\\halox\\scoreboard\\scoreboard");
	h3sb.loaded = screen_read(cache, screen);
	if (h3sb_log())
		platform_log("h3 scoreboard: %ld strings; reading the screen's bitmaps", h3sb.string_count);
	if (h3sb.loaded)
		textures_read(cache);
	h3_cache_close(cache);
	{
		unsigned char white[4 * 4 * 4];

		memset(white, 255, sizeof(white));
		h3sb.white = h3_hud_parts_texture_new(4, 4, white);
	}
	platform_log("h3 scoreboard: %s: Halo 3's scoreboard screen %s (%d bitmaps, %d texts, %d rows of %d texts and %d bitmaps, %ld textures, %ld strings)",
		scenario + 3, h3sb.loaded ? "read" : "NOT read: this engine's scoreboard", (int)h3sb.bitmap_count, (int)h3sb.text_count,
		(int)h3sb.slot_count, (int)h3sb.skin_text_count, (int)h3sb.skin_bitmap_count, h3sb.texture_count, h3sb.string_count);
}

/* ---------- private code: the game's scores */

/* a score as Halo 3 shows it: King of the Hill's and a timed Oddball's are ticks held, shown in
seconds */
static boolean score_in_ticks(void)
{
	return global_variant.game_engine_index == game_engine_king ||
		(global_variant.game_engine_index == game_engine_oddball &&
			global_variant.game_engine_variant.oddball.oddball_ball_type != 2 /* (the kind scored by kills) */);
}

static long score_shown(long score)
{
	return score_in_ticks() ? score / TICKS_PER_SECOND : score;
}

/* the score to win, in the units shown (0: none): a game of Halo 3's lobby counts a timed
score to win in seconds, any other in this engine's minutes */
static long score_goal(void)
{
	long goal = global_variant.universal_variant.score_to_win;

	if (score_in_ticks() && !h3_net_score_seconds())
		goal *= 60;
	return goal > 0 ? goal : 0;
}

static boolean team_present(long team_index)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (!player->quit_out_of_game && player->team_index == team_index)
			return TRUE;
	}
	return FALSE;
}

/* a team's colour (linear), a player's own armour colour (linear) */
static void team_color(long team_index, float *rgb)
{
	/* (the map's own: the multiplayer globals' team colours, as Halo 3's maps hold them) */
	static float const colors[H3SB_TEAMS][3] =
	{
		{ 0.384f, 0.043f, 0.043f }, { 0.047f, 0.141f, 0.384f }, { 0.125f, 0.216f, 0.012f }, { 0.737f, 0.306f, 0.0f },
		{ 0.118f, 0.063f, 0.325f }, { 0.655f, 0.471f, 0.031f }, { 0.110f, 0.051f, 0.008f }, { 1.0f, 0.306f, 0.545f },
	};
	long k = team_index >= 0 && team_index < H3SB_TEAMS ? team_index : 0;

	memcpy(rgb, h3sb.team_colors_read ? h3sb.team_colors[k] : colors[k], 3 * sizeof(float));
}

static void player_color(long player_index, float *rgb)
{
	struct h3_appearance appearance;
	int k;

	h3_appearance_player(player_index, &appearance);
	for (k = 0; k < 3; k++)
	{
		float c = (float)appearance.colors[0][k] / 255.0f;

		rgb[k] = c * c;
	}
}

/* the rows: a team game's teams by score, each followed by its players by score; else the
players by score. Places from 1, equal scores sharing one */
static short rows_make(long viewer_index, struct h3sb_row *rows)
{
	struct h3sb_row players[H3SB_MAXIMUM_PLAYERS], teams[H3SB_TEAMS];
	short player_count = 0, team_count = 0, count = 0, i, k;
	/* (Infection: its two teams' players listed as a free for all's, in their teams' colours) */
	boolean team_colors = game_engine_has_teams();
	boolean has_teams = team_colors && !h3_gametypes_scored_by_player();
	long viewer_team = NONE;
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL && player_count < H3SB_MAXIMUM_PLAYERS)
	{
		struct h3sb_row *row = &players[player_count];

		if (player->quit_out_of_game)
			continue;
		memset(row, 0, sizeof(*row));
		row->player_index = iterator.datum_index;
		row->team_index = player->team_index;
		row->score = score_shown(game_engine->get_player_score(iterator.datum_index, _get_score_individual));
		row->local = iterator.datum_index == viewer_index && !has_teams;
		if (iterator.datum_index == viewer_index)
			viewer_team = player->team_index;
		row->dead = player->unit_index == NONE;
		if (team_colors)
			team_color(player->team_index, row->color);
		else
			player_color(iterator.datum_index, row->color);
		/* (highest first; equal scores in the players' own order) */
		for (k = player_count; k > 0 && players[k - 1].score < row->score; k--)
			;
		if (k < player_count)
		{
			struct h3sb_row moved = *row;

			memmove(&players[k + 1], &players[k], sizeof(players[0]) * (size_t)(player_count - k));
			players[k] = moved;
		}
		player_count++;
	}
	if (!has_teams)
	{
		for (i = 0; i < player_count && count < H3SB_MAXIMUM_ROWS; i++)
		{
			players[i].place = (short)(i > 0 && players[i].score == players[i - 1].score ? players[i - 1].place : i + 1);
			rows[count++] = players[i];
		}
		return count;
	}
	for (i = 0; i < H3SB_TEAMS; i++)
	{
		struct h3sb_row row;

		if (!team_present(i))
			continue;
		memset(&row, 0, sizeof(row));
		row.team = TRUE;
		row.team_index = i;
		row.player_index = NONE;
		/* (the viewer's team's row carries the highlight lines, not the viewer's own) */
		row.local = viewer_team == i;
		row.score = score_shown(game_engine_get_team_score(i));
		team_color(i, row.color);
		for (k = team_count; k > 0 && teams[k - 1].score < row.score; k--)
			;
		memmove(&teams[k + 1], &teams[k], sizeof(teams[0]) * (size_t)(team_count - k));
		teams[k] = row;
		team_count++;
	}
	for (i = 0; i < team_count; i++)
	{
		teams[i].place = (short)(i > 0 && teams[i].score == teams[i - 1].score ? teams[i - 1].place : i + 1);
		if (count < H3SB_MAXIMUM_ROWS)
			rows[count++] = teams[i];
		for (k = 0; k < player_count && count < H3SB_MAXIMUM_ROWS; k++)
		{
			if (players[k].team_index != teams[i].team_index)
				continue;
			/* (a team's players carry no place of their own: the team row's is theirs) */
			players[k].place = 0;
			rows[count++] = players[k];
		}
	}
	return count;
}

/* ---------- private code: drawing */

static pixel32 argb_of(float const *argb)
{
	pixel32 out = 0;
	int k;

	for (k = 0; k < 4; k++)
	{
		float v = argb[k] < 0.0f ? 0.0f : argb[k] > 1.0f ? 1.0f : argb[k];

		if (k > 0)
			v = sqrtf(v);
		out = (out << 8) | (pixel32)(v * 255.0f + 0.5f);
	}
	return out;
}

static void quad_draw(struct bitmap_data *bitmap, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, pixel32 color)
{
	float corners[4][2];

	corners[0][0] = corners[3][0] = x0;
	corners[1][0] = corners[2][0] = x1;
	corners[0][1] = corners[1][1] = y0;
	corners[2][1] = corners[3][1] = y1;
	if (bitmap)
		h3_hud_parts_quad(bitmap, (float const (*)[2])corners, u0, v0, u1, v1, color, FALSE);
}

/* a plain rectangle of the frame */
static void rectangle_draw(float top, float left, float bottom, float right, float const *argb)
{
	quad_draw(h3sb.white, h3sb_left + h3sb_scale * left, h3sb_top + h3sb_scale * top, h3sb_left + h3sb_scale * right,
		h3sb_top + h3sb_scale * bottom, 0.5f, 0.5f, 0.5f, 0.5f, argb_of(argb));
}

/* a bitmap widget at the frame's (top, left): its bounds' size (its sprite's where it has
none), its sprite stretched over it, tinted by argb */
static void bitmap_draw(struct h3sb_bitmap const *b, float top, float left, float const *argb)
{
	struct h3sb_texture const *texture = texture_of(b->tag);
	float rect[4] = { 0.0f, 1.0f, 0.0f, 1.0f }, wide, high, x0, y0;
	short sequence = b->sequence, frame = b->frame;

	if (!texture || argb[0] <= 0.0f)
		return;
	if (sequence >= 0 && sequence < texture->sequence_count && texture->frame_count[sequence] > 0)
		memcpy(rect, texture->frames[sequence][frame >= 0 && frame < texture->frame_count[sequence] ? frame : 0], sizeof(rect));
	wide = (rect[1] - rect[0]) * (float)texture->width;
	high = (rect[3] - rect[2]) * (float)texture->height;
	if (b->bounds[3] > b->bounds[1] && b->bounds[2] > b->bounds[0])
	{
		wide = (float)(b->bounds[3] - b->bounds[1]);
		high = (float)(b->bounds[2] - b->bounds[0]);
	}
	x0 = h3sb_left + h3sb_scale * left;
	y0 = h3sb_top + h3sb_scale * top;
	quad_draw(texture->bitmap, x0, y0, x0 + h3sb_scale * wide, y0 + h3sb_scale * high,
		rect[0] * (float)texture->width / (float)texture->texture_width, rect[2] * (float)texture->height / (float)texture->texture_height,
		rect[1] * (float)texture->width / (float)texture->texture_width, rect[3] * (float)texture->height / (float)texture->texture_height,
		argb_of(argb));
}

/* a line in this engine's interface font (Halo 3's fonts not installed, or a character they lack) */
static void engine_text_draw(wchar_t const *text, float x0, float y0, float x1, float y1, float const *argb, short justification)
{
	long font = interface_get_tag_index(_interface_font_terminal);
	long system_font = interface_get_tag_index(_interface_font_system);
	real_argb_color color;
	rectangle2d r;
	float unit = 480.0f / (float)render.camera.viewport_bounds.y1;

	if (system_font != NONE)
		font = system_font;
	if (font == NONE || !text[0])
		return;
	color.alpha = argb[0];
	color.red = argb[1];
	color.green = argb[2];
	color.blue = argb[3];
	r.x0 = (short)(x0 * unit);
	r.x1 = (short)(x1 * unit);
	r.y0 = (short)(y0 * unit);
	r.y1 = (short)(y1 * unit);
	/* (justification is Halo 3's - 0 left, 1 centred, 2 right -; the engine's are 0 left, 1 right, 2 centred, so a
	centred text was drawn against its right edge and a right-justified one centred) */
	draw_string_set_draw_mode(font, NONE, (short)(justification == 1 ? 2 : justification == 2 ? 1 : 0), 0, &color);
	rasterizer_draw_unicode_string(&r, NULL, NULL, 0, text);
}

/* whether Halo 3's font has every character of a line */
static boolean font_has_all(short font, wchar_t const *text)
{
	long k;

	if (!h3_font_ready())
		return FALSE;
	for (k = 0; text[k]; k++)
		if (text[k] != ' ' && !h3_font_has(font, text[k]))
			return FALSE;
	return TRUE;
}

/* one line of text in the frame's bounds (top, left, bottom, right), in Halo 3's font of the
widget's (flags: 3 left / 4 right justified, else centred; 6 uppercase; 16 no shadow), argb */
static void text_draw(wchar_t const *source, short const *bounds, float const *argb, unsigned long flags, short font)
{
	wchar_t text[H3SB_TEXT];
	float left = (float)bounds[1], top = (float)bounds[0], right = (float)bounds[3], bottom = (float)bounds[2], x, baseline, wide;
	short justification = (flags & FLAG(3)) ? 0 : (flags & FLAG(4)) ? 2 : 1;
	long n;

	if (argb[0] <= 0.0f || !source[0])
		return;
	for (n = 0; source[n] && n < (long)NUMBEROF(text) - 1; n++)
		text[n] = (flags & FLAG(6)) && source[n] >= 'a' && source[n] <= 'z' ? (wchar_t)(source[n] - 'a' + 'A') : source[n];
	text[n] = 0;
	if (!font_has_all(font, text))
	{
		engine_text_draw(text, h3sb_left + h3sb_scale * left, h3sb_top + h3sb_scale * top, h3sb_left + h3sb_scale * right,
			h3sb_top + h3sb_scale * bottom, argb, justification);
		return;
	}
	/* (a line too long for its bounds: cut, as a long name is) */
	while (n > 1 && h3_font_measure(font, text, n) > right - left)
		text[--n] = 0;
	wide = h3_font_measure(font, text, n);
	x = justification == 0 ? left : justification == 2 ? right - wide : left + 0.5f * (right - left - wide);
	baseline = top + (float)h3_font_ascent(font);
	if (!(flags & FLAG(16)))
	{
		float shadow[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

		shadow[0] = argb[0] * 0.75f;
		h3_font_draw(font, text, n, h3sb_left + h3sb_scale * (x + 1.0f), h3sb_top + h3sb_scale * (baseline + 1.0f), h3sb_scale, argb_of(shadow), 0);
	}
	h3_font_draw(font, text, n, h3sb_left + h3sb_scale * x, h3sb_top + h3sb_scale * baseline, h3sb_scale, argb_of(argb), 0);
}

static struct h3sb_text const *skin_text(char const *name)
{
	short k;

	for (k = 0; k < h3sb.skin_text_count; k++)
		if (!strcmp(h3sb.skin_texts[k].name, name))
			return &h3sb.skin_texts[k];
	return NULL;
}

/* a cell of a row: text in the skin's text of that name, from the row's corner */
static void cell_draw(char const *name, float top, float left, wchar_t const *text, float alpha)
{
	struct h3sb_text const *t = skin_text(name);
	short bounds[4];
	float argb[4];

	if (!t || !text[0])
		return;
	bounds[0] = (short)(top + t->bounds[0]);
	bounds[1] = (short)(left + t->bounds[1]);
	bounds[2] = (short)(top + t->bounds[2]);
	bounds[3] = (short)(left + t->bounds[3]);
	argb[0] = alpha;
	memcpy(argb + 1, t->color, sizeof(t->color));
	text_draw(text, bounds, argb, t->flags, t->font);
}

/* a team's name: the map's ("Red Team"), by the team names' order */
static void team_name(long team_index, wchar_t *out, long size)
{
	static char const *const fallback[H3SB_TEAMS] = { "Red Team", "Blue Team", "Green Team", "Orange Team", "Purple Team", "Gold Team",
		"Brown Team", "Pink Team" };
	long k = team_index >= 0 && team_index < H3SB_TEAMS ? team_index : 0;

	if (h3sb.strings && k < h3sb.team_strings[1] && h3sb.team_strings[0] + k < h3sb.string_count)
		wide_from_utf8(out, size, h3sb.string_data + h3sb.strings[h3sb.team_strings[0] + k].offset);
	else
		wide_from_ascii(out, size, fallback[k]);
}

/* the game type's name as the header shows it: the variant's own name, else the game type's */
static void variant_name(wchar_t *out, long size)
{
	static char const *const names[] = { "", "CTF", "Slayer", "Oddball", "King of the Hill", "Race" };
	long k, engine = global_variant.game_engine_index;

	for (k = 0; k < (long)NUMBEROF(global_variant.human_readable_game_description) && k < size - 1 &&
		global_variant.human_readable_game_description[k]; k++)
		out[k] = global_variant.human_readable_game_description[k];
	out[k] = 0;
	/* (by the name Halo 3's lobby gives the game type: Juggernaut is an Oddball variant with no name of its own - it
	read "Oddball" -, and Assault is this engine's Bomb, whose stock variant is named so) */
	{
		char const *h3_gametypes_variant_name(struct game_variant const *variant);
		char const *played = h3_gametypes_variant_name(&global_variant);
		static wchar_t const bomb[] = L"Bomb";

		if (played && !strcmp(played, "juggernaut") && !k)
		{
			wide_from_ascii(out, size, "Juggernaut");
			k = 1;
		}
#ifdef HALO_GAME_BROWSER
		else if (engine == game_engine_bomb && !memcmp(out, bomb, sizeof(bomb)))
			wide_from_ascii(out, size, "Assault");
#endif
	}
	if (!k)
		wide_from_ascii(out, size, engine > 0 && engine < (long)NUMBEROF(names) ? names[engine] : "");
}

static void row_draw(struct h3sb_row const *row, float top, float left, float alpha)
{
	wchar_t text[H3SB_TEXT];
	char number[16];
	short b;

	for (b = 0; b < h3sb.skin_bitmap_count; b++)
	{
		struct h3sb_bitmap const *bitmap = &h3sb.skin_bitmaps[b];
		float argb[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		boolean bar = !strcmp(bitmap->name, row->team ? "team_bar" : "base_color");

		argb[0] = alpha;
		if (bar)
			memcpy(argb + 1, row->color, sizeof(row->color));
		else if (!strcmp(bitmap->name, "top_hilite") || !strcmp(bitmap->name, "bottom_hilite"))
		{
			struct h3sb_texture const *texture = texture_of(bitmap->tag);
			boolean top_line = !strcmp(bitmap->name, "top_hilite");
			float edge[4] = { 0.0f, 0.83f, 0.86f, 0.77f }, inner[4] = { 0.0f, 0.83f, 0.86f, 0.77f };
			float y0 = top + (float)bitmap->bounds[0], y1 = top + (float)bitmap->bounds[2];

			if (!row->local)
				continue;
			/* (the skin's highlight is a frame of the list's focus sprite the map's bitmap keeps no
			sprite table for here: drawn as the 360 shows it - a near-white line at the row's edge and a
			softer one inside it) */
			if (!texture || texture->sequence_count <= bitmap->sequence || y1 - y0 < 2.0f)
			{
				edge[0] = alpha;
				inner[0] = 0.7f * alpha;
				rectangle_draw(top_line ? y0 : y1 - 1.0f, left + (float)bitmap->bounds[1], top_line ? y0 + 1.0f : y1,
					left + (float)bitmap->bounds[3], edge);
				rectangle_draw(top_line ? y0 + 1.0f : y1 - 2.0f, left + (float)bitmap->bounds[1], top_line ? y0 + 2.0f : y1 - 1.0f,
					left + (float)bitmap->bounds[3], inner);
				continue;
			}
		}
		else if (!strcmp(bitmap->name, "ring_of_light"))
		{
			/* (the talking ring left of a player's row: its resting frame - nobody talks here) */
			if (row->team)
				continue;
		}
		else if (!strcmp(bitmap->name, "dead"))
		{
			if (row->team || !row->dead)
				continue;
		}
		else if (!strcmp(bitmap->name, "player_emblem"))
		{
			/* (the emblem's stand-in: a square of the player's armour colour, a dark edge round it) */
			float edge[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, fill[4];

			if (row->team)
				continue;
			edge[0] = 0.6f * alpha;
			fill[0] = alpha;
			player_color(row->player_index, fill + 1);
			rectangle_draw(top + (float)bitmap->bounds[0], left + (float)bitmap->bounds[1], top + (float)bitmap->bounds[2],
				left + (float)bitmap->bounds[3], edge);
			rectangle_draw(top + (float)bitmap->bounds[0] + 1.0f, left + (float)bitmap->bounds[1] + 1.0f, top + (float)bitmap->bounds[2] - 1.0f,
				left + (float)bitmap->bounds[3] - 1.0f, fill);
			continue;
		}
		else
			continue;
		bitmap_draw(bitmap, top + (float)bitmap->bounds[0], left + (float)bitmap->bounds[1], argb);
	}
	if (row->place > 0)
	{
		snprintf(number, sizeof(number), "%d", (int)row->place);
		wide_from_ascii(text, H3SB_TEXT, number);
		cell_draw("place", top, left, text, alpha);
	}
	if (row->team)
	{
		team_name(row->team_index, text, H3SB_TEXT);
		cell_draw("team_bar", top, left, text, alpha);
	}
	else
	{
		wchar_t buffer[GAME_ENGINE_SHOWN_NAME_LENGTH + 2];
		wchar_t const *name = game_engine_player_shown_name(row->player_index, buffer, (long)NUMBEROF(buffer));
		long k;

		for (k = 0; name && name[k] && k < H3SB_TEXT - 1; k++)
			text[k] = name[k];
		text[k] = 0;
		cell_draw("name", top, left, text, alpha);
	}
	snprintf(number, sizeof(number), "%ld", row->score);
	wide_from_ascii(text, H3SB_TEXT, number);
	cell_draw("score", top, left, text, alpha);
}

/* the panel's alpha, as the 360 times it: nothing for the first 187 ms Back is held, then a
straight rise to full over 133 ms; let go, full for one more update and a straight fall over
133 ms. This engine's scoreboard alpha rises while Back is held and falls after: when it was
first seen and when it began to fall time the two */
static float panel_alpha(float alpha)
{
	unsigned long now = system_milliseconds();
	float shown;

	if (!h3sb.drawn_at || now - h3sb.drawn_at > 200)
	{
		h3sb.opened_at = now;
		h3sb.closing = FALSE;
	}
	else if (alpha < h3sb.last_alpha - 1.0e-4f && !h3sb.closing)
	{
		h3sb.closing = TRUE;
		h3sb.closing_at = now;
	}
	else if (alpha > h3sb.last_alpha + 1.0e-4f && h3sb.closing)
	{
		/* (pressed again while it fell: open at once) */
		h3sb.closing = FALSE;
		h3sb.opened_at = now - 330;
	}
	h3sb.drawn_at = now ? now : 1;
	h3sb.last_alpha = alpha;
	/* (a quick tap - let go before the panel shows -: it shows from the fourth update on, already
	part way down the fall) */
	if (h3sb.closing && now - h3sb.opened_at < 120)
		shown = 0.0f;
	else if (h3sb.closing)
		shown = 1.0f - ((float)(now - h3sb.closing_at) - 33.0f) / 133.0f;
	else
		shown = ((float)(now - h3sb.opened_at) - 187.0f) / 133.0f;
	h3sb.shown = shown < 0.0f ? 0.0f : shown > 1.0f ? 1.0f : shown;
	return h3sb.shown;
}

/* ---------- public code */

/* (h3_warm.c, the loading screen still up) a game's score display and scoreboard read now, as their first draw reads them */
void h3_hud_scoreboard_read(void)
{
	if (h3_hud_scoreboard_enabled() && game_engine && game_engine->get_player_score && game_engine_running())
		h3sb_load();
}

int h3_hud_scoreboard_draw(long player_index, float alpha)
{
	struct h3sb_row rows[H3SB_MAXIMUM_ROWS];
	short count, k;
	float width, height, faded;

	if (!h3_hud_scoreboard_enabled() || !game_engine || local_player_count() > 1)
		return FALSE;
	h3sb_load();
	if (!h3sb.loaded)
		return FALSE;
	width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	if (width < 16.0f || height < 16.0f)
		return FALSE;
	h3sb_scale = width / (float)H3SB_FRAME_WIDTH < height / (float)H3SB_FRAME_HEIGHT ? width / (float)H3SB_FRAME_WIDTH : height / (float)H3SB_FRAME_HEIGHT;
	h3sb_left = 0.5f * (width - h3sb_scale * (float)H3SB_FRAME_WIDTH);
	h3sb_top = 0.5f * (height - h3sb_scale * (float)H3SB_FRAME_HEIGHT);
	alpha = panel_alpha(alpha);
	if (alpha <= 0.0f)
		return TRUE;
	count = rows_make(player_index, rows);
	faded = h3_hud_fade_set(1.0f);
	/* the header: its backing and line, the game type's name, the score column's title */
	for (k = 0; k < h3sb.bitmap_count; k++)
	{
		float argb[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

		argb[0] = alpha;
		if (!strcmp(h3sb.bitmaps[k].group, "round_score"))
			continue;
		bitmap_draw(&h3sb.bitmaps[k], (float)h3sb.bitmaps[k].bounds[0], (float)h3sb.bitmaps[k].bounds[1], argb);
	}
	for (k = 0; k < h3sb.text_count; k++)
	{
		struct h3sb_text const *t = &h3sb.texts[k];
		wchar_t text[H3SB_TEXT];
		float argb[4];
		char const *raw = string_raw(h3sb.screen_strings, t->value);

		if (!strcmp(t->group, "round_score") || !strcmp(t->name, "message"))
			continue;
		text[0] = 0;
		if (raw)
			wide_from_utf8(text, H3SB_TEXT, raw);
		else if (!strcmp(t->name, "title") && (raw = h3sb.title_string) != NULL)
			wide_from_utf8(text, H3SB_TEXT, raw);
		else
			wide_from_ascii(text, H3SB_TEXT, !strcmp(t->name, "score") ? "Score" : !strcmp(t->name, "title") ? "Players" : "");
		argb[0] = alpha;
		memcpy(argb + 1, t->color, sizeof(t->color));
		text_draw(text, t->bounds, argb, t->flags, t->font);
	}
	for (k = 0; k < count && k < h3sb.slot_count; k++)
		row_draw(&rows[k], (float)h3sb.slot_top[k], (float)h3sb.slot_left[k], alpha);
	h3_hud_fade_set(faded);
	return TRUE;
}

float h3_hud_scoreboard_panel_shown(void)
{
	/* (not drawn for a tenth of a second: closed) */
	if (!h3sb.drawn_at || system_milliseconds() - h3sb.drawn_at > 100)
		return 0.0f;
	return h3sb.shown;
}

boolean h3_hud_scoreboard_values(short local_player_index, struct h3_hud_scoreboard_values *values)
{
	long player_index = local_player_get_player_index(local_player_index), best = NONE;
	struct player_datum *me = player_index != NONE ? player_try_and_get(player_index) : NULL;

	memset(values, 0, sizeof(*values));
	if (!me || !game_engine || !game_engine->get_player_score || !game_engine_running())
		return FALSE;
	/* (the map's team colours and strings) */
	h3sb_load();
	values->teams = game_engine_has_teams() && !h3_gametypes_scored_by_player();
	values->goal = score_goal();
	if (values->teams)
	{
		long team;

		values->friendly = score_shown(game_engine_get_team_score(me->team_index));
		team_color(me->team_index, values->friendly_color);
		for (team = 0; team < H3SB_TEAMS; team++)
		{
			long s;

			if (team == me->team_index || !team_present(team))
				continue;
			s = score_shown(game_engine_get_team_score(team));
			if (best == NONE || s > values->enemy)
				values->enemy = s, best = team;
		}
		if (best != NONE)
			team_color(best, values->enemy_color);
	}
	else
	{
		struct data_iterator iterator;
		struct player_datum *other;

		values->friendly = score_shown(game_engine->get_player_score(player_index, _get_score_individual));
		player_color(player_index, values->friendly_color);
		data_iterator_new(&iterator, player_data);
		while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			long s;

			if (iterator.datum_index == player_index || other->quit_out_of_game)
				continue;
			s = score_shown(game_engine->get_player_score(iterator.datum_index, _get_score_individual));
			if (best == NONE || s > values->enemy)
				values->enemy = s, best = iterator.datum_index;
		}
		if (best != NONE)
			player_color(best, values->enemy_color);
	}
	values->enemy_present = best != NONE;
	{
		struct data_iterator iterator;
		struct player_datum *other;

		data_iterator_new(&iterator, player_data);
		while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			boolean friendly = values->teams ? other->team_index == me->team_index : iterator.datum_index == player_index;

			if (other->quit_out_of_game || other->unit_index == NONE || !game_engine_player_has_flag(iterator.datum_index))
				continue;
			if (friendly)
				values->friendly_holds = TRUE;
			else
				values->enemy_holds = TRUE;
		}
	}
	return TRUE;
}

boolean h3_hud_scoreboard_text(char const *name, wchar_t *out, long size)
{
	if (size < 1)
		return FALSE;
	out[0] = 0;
	if (!game_engine || !game_engine_running())
		return FALSE;
	if (!strcmp(name, "chud_variant_name"))
		variant_name(out, size);
	else if (!strcmp(name, "chud_time_left"))
	{
		long limit = game_variant_options_get()->time_limit, ticks;
		long seconds;
		char text[16];

		/* (no time limit: no line) */
		if (limit <= 0)
			return FALSE;
		ticks = limit * 60L * TICKS_PER_SECOND - game_time_get();
		seconds = (MAX(ticks, 0) + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND;
		/* (the 360's built-in games, ten minutes long, show no time-left line in their first minutes: shown
		here in the last one) */
		if (seconds > 60)
			return FALSE;
		snprintf(text, sizeof(text), "%ld:%02ld", seconds / 60, seconds % 60);
		wide_from_ascii(out, size, text);
	}
	return out[0] != 0;
}

boolean h3_hud_scoreboard_text_draw(wchar_t const *text, short font, float x, float y, float origin, float scale, float const *rgb, float alpha)
{
	long n;
	float wide, sx, sy, argb[4];

	if (!text || !text[0] || alpha <= 0.0f || !font_has_all(font, text))
		return FALSE;
	for (n = 0; text[n]; n++)
		;
	wide = h3_font_measure(font, text, n) * scale;
	/* (its point on the screen through the helmet's curve; the line itself drawn flat from there) */
	h3_hud_parts_point(x - 0.5f * (origin + 1.0f) * wide, y, TRUE, &sx, &sy);
	argb[0] = alpha;
	memcpy(argb + 1, rgb, 3 * sizeof(float));
	return h3_font_draw(font, text, n, sx, sy, scale * h3_hud_parts_scale(), argb_of(argb), 0);
}

#endif
