/*
H3_FORGE_UI.C

Halo 3's own Forge interface (h3_forge_ui.h). On a
Halo 3 multiplayer map the Forge menu the monitor opens (X) is drawn with
the map's own sandbox screens - read from the game's map as it is first
opened, nothing kept in any file:
- ui\halox\sandbox_ui\sandbox_object_creation_menu (the categories and a
  category's objects, their prices and counts),
- ui\halox\sandbox_ui\sandbox_object_properties_menu (the object held's
  options),
- ui\halox\sandbox_ui\sandbox_budget_screen (the money each category spent),
each screen's groups, bitmaps, texts, lists (lst3, skn3), datasources
(dsrc: the categories' names, the properties' names), button keys (bkey:
"A Select B Done") and strings (unic: the map's English locale, matg's).

How it is read and drawn is the main menu's (h3_menu.c:
the same layouts - MCC's, as h3_cache.c translates the 360's -, the same
1152 x 640 frame, Halo 3's fonts from maps\fonts, the same linear-light
blending of the interface's colours and texels); the code is a port of the
parts the Forge screens need (no animations: a widget stands as its first
frame; the focused row's bar is the skin's).

What each row says is the port's Forge (forge_menu.c fills a view: the
palette's categories and objects, Halo 3's palette's prices and maxima,
the properties forge.c has). The other tabs of the port's Forge menu
(LAYOUTS, SKY AND FOG, OPTIONS) have no Halo 3 screen and stay the port's.

HALO_H3_FORGE_UI=0: the port's Forge panel on Halo 3 maps too.
HALO_H3_FORGE_UI_LOG=1: every screen's widgets logged as read.
*/

#include "cseries.h"
#include "h3_cache.h"
#include "h3_level.h"
#include "h3_forge_ui.h"
#include "h3_pause.h"
#include "h3_menu_pointer.h"
#include "h3_report.h"
#include "h3_medals.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "input/input.h"
#include "interface/interface.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "render/render.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "bitmaps/bitmap_group.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "h3_font.h"
#include "h3_theater.h"
#include "h3_hud_parts.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)

boolean h3_forge_ui_available(void) { return FALSE; }
boolean h3_theater_ui_bar_draw(struct h3_theater_view const *view) { (void)view; return FALSE; }
boolean h3_theater_ui_pad_draw(struct h3_theater_view const *view) { (void)view; return FALSE; }
boolean h3_forge_ui_draw(struct h3_forge_ui_view const *view) { (void)view; return FALSE; }
short h3_forge_ui_category_count(void) { return 0; }
boolean h3_forge_ui_category(short index, char *name, int name_size, char *header, int header_size) { (void)index; (void)name; (void)name_size; (void)header; (void)header_size; return FALSE; }
boolean h3_forge_ui_hints_draw(wchar_t const *line) { (void)line; return FALSE; }
boolean h3_forge_ui_editor_item(short index, char *name, int name_size, char *text, int text_size) { (void)index; (void)name; (void)name_size; (void)text; (void)text_size; return FALSE; }
boolean h3_forge_ui_property(short index, char *name, int name_size, char *text, int text_size, char *help, int help_size) { (void)index; (void)name; (void)name_size; (void)text; (void)text_size; (void)help; (void)help_size; return FALSE; }
boolean h3_forge_ui_property_value(char const *name, long value, char *out, int size) { (void)name; (void)value; if (size > 0) out[0] = 0; return FALSE; }
boolean h3_forge_ui_property_step(char const *name, long value, short step, long *next) { (void)name; (void)value; (void)step; (void)next; return FALSE; }
boolean h3_forge_ui_property_range(char const *name, float *minimum, float *maximum) { (void)name; (void)minimum; (void)maximum; return FALSE; }
boolean h3_forge_ui_string(unsigned long id, char *out, int size) { (void)id; if (size > 0) out[0] = 0; return FALSE; }
boolean h3_forge_ui_words(char const *text, char *out, int size) { (void)text; if (size > 0) out[0] = 0; return FALSE; }
boolean h3_forge_ui_name_draw(char const *title, char const *description, char const *name, boolean caret) { (void)title; (void)description; (void)name; (void)caret; return FALSE; }
boolean h3_forge_ui_keyboard_draw(char const *title, char const *description, char const *name, boolean caret, struct h3_forge_ui_keyboard const *keyboard) { (void)title; (void)description; (void)name; (void)caret; (void)keyboard; return FALSE; }
boolean h3_forge_ui_weapon_line(char const *weapon, long count, boolean ammunition, wchar_t *out, int size) { (void)weapon; (void)count; (void)ammunition; (void)out; (void)size; return FALSE; }
unsigned short h3_forge_ui_weapon_picture(char const *weapon) { (void)weapon; return 0; }
boolean h3_forge_ui_pickup_text(struct h3_cache *cache, char const *name, wchar_t *one, int one_size, wchar_t *many, int many_size) { (void)cache; (void)name; (void)one; (void)one_size; (void)many; (void)many_size; return FALSE; }

boolean h3_pause_ui_available(boolean campaign) { (void)campaign; return FALSE; }
boolean h3_pause_ui_words(char const *id, char *out, int size) { (void)id; if (size > 0) out[0] = 0; return FALSE; }
boolean h3_pause_ui_draw(struct h3_pause_ui_view const *view) { (void)view; return FALSE; }
struct h3_pointer *h3_pause_ui_pointer(void) { return NULL; }
boolean h3_report_ui_available(void) { return FALSE; }
boolean h3_report_ui_draw(struct h3_report_ui_view const *view) { (void)view; return FALSE; }

#else

#undef malloc
#undef free
#undef calloc
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

void platform_log(char const *format, ...);
void platform_contiguous_side_begin(void);
void platform_contiguous_side_end(void);
void h3_bitmaps_read_rgba(struct h3_cache *cache, long const *tags, long count, unsigned char **pixels, unsigned long *widths,
	unsigned long *heights);
void h3_bitmap_free(unsigned char *pixels);
extern unsigned long halo_map_generation;

/* ---------- constants */

enum
{
	H3FU_FRAME_WIDTH = 1152,
	H3FU_FRAME_HEIGHT = 640,
	/* (the carnage report's: each of its pages' columns and headings) */
	H3FU_MAXIMUM_BITMAPS = 96,
	H3FU_MAXIMUM_TEXTS = 96,
	H3FU_MAXIMUM_LISTS = 12,
	H3FU_MAXIMUM_ROWS = 24,
	H3FU_MAXIMUM_TEXTURES = 64,
	H3FU_MAXIMUM_SEQUENCES = 12,
	H3FU_MAXIMUM_STRINGS = 0x10000,
	H3FU_MAXIMUM_CATEGORIES = 24,
	H3FU_TEXT = 160,
	H3FU_NAME_BYTES = 96,
	/* (a set's screens: the Forge's, or the pause menu's frame, panes and dialog) */
	H3FU_MAXIMUM_SCREENS = 4,
};

enum
{
	H3FU_SET_FORGE,
	H3FU_SET_PAUSE,
	H3FU_SET_REPORT,
	H3FU_SET_THEATER,
	NUMBER_OF_H3FU_SETS
};

static char const *const h3fu_screen_names[NUMBER_OF_H3_FORGE_UI_SCREENS] =
{
	"ui\\halox\\sandbox_ui\\sandbox_object_creation_menu",
	"ui\\halox\\sandbox_ui\\sandbox_object_properties_menu",
	"ui\\halox\\sandbox_ui\\sandbox_budget_screen",
	"ui\\halox\\start_menu\\panes\\game_editor\\start_menu_game_editor",
};

/* ---------- definitions */

struct h3fu_texture
{
	long tag;
	struct bitmap_data *bitmap;
	long width, height, texture_width, texture_height;
	short sequence_count;
	float sequences[H3FU_MAXIMUM_SEQUENCES][4];
	short frame_count;
	float frames[8][4];
};

struct h3fu_bitmap
{
	short bounds[4];             /* (top, left, bottom, right: the frame's) */
	short depth, sequence, frame, blend;
	long tag;
	boolean shader;
	unsigned long flags;
	char name[48];
	char group[32];
	boolean flip;                /* (drawn upside down: a down arrow whose frame - the bitmap's second image - is not read) */
};

struct h3fu_text
{
	short bounds[4];
	short depth;
	unsigned long value;
	char value_name[48];
	char name[48];
	float color[3];
	unsigned long flags;         /* (3 left, 4 right justified, 6 uppercase, 16 no shadow, 18 not wrapped) */
	short font;
	char group[32];
};

struct h3fu_list
{
	short point[2];              /* (top, left) */
	short rows;
	short row_top[H3FU_MAXIMUM_ROWS], row_left[H3FU_MAXIMUM_ROWS];
	char datasource[48];
	char name[48];
	char group[48];              /* (the group it is in: "~name" a hidden one) */
	boolean skin_read;
	short skin_text_count, skin_bitmap_count;
	struct h3fu_text skin_texts[6];
	struct h3fu_bitmap skin_bitmaps[16];
	/* (its template's scroll arrows - lst3 0x50 up, 0x60 down: bmp3 -, from the list's corner) */
	boolean arrows[2];
	struct h3fu_bitmap arrow[2];
};

struct h3fu_screen
{
	boolean read;
	short origin[2];
	short bitmap_count, text_count, list_count;
	struct h3fu_bitmap bitmaps[H3FU_MAXIMUM_BITMAPS];
	struct h3fu_text texts[H3FU_MAXIMUM_TEXTS];
	struct h3fu_list lists[H3FU_MAXIMUM_LISTS];
	long string_first, string_count;
	boolean legend_present, legend_read;
	struct h3fu_text legend;
	wchar_t legend_text[H3FU_TEXT];
};

struct h3fu_string
{
	unsigned long id;
	unsigned long offset;
};

enum { H3FU_MAXIMUM_WEAPONS = 64 };

struct h3fu_weapon
{
	char name[40];
	unsigned long picked_up;     /* (a string id) */
	unsigned short picture;      /* (its picture in its prompts: the HUD font's character, 0 none) */
};

struct h3fu_category
{
	char name[32];               /* (its datasource name: "weapons") */
	char text[96];               /* (Halo 3's header, as stored: "WEAPONS <color argb=#55ffffff>(1 of 7)</color>") */
};

enum { H3FU_MAXIMUM_PROPERTIES = 20, H3FU_MAXIMUM_PROPERTY_VALUES = 32 };

struct h3fu_property
{
	char name[32];
	char text[48];
	char help[128];
	short value_count;
	long values[H3FU_MAXIMUM_PROPERTY_VALUES];
	char value_text[H3FU_MAXIMUM_PROPERTY_VALUES][24];
	/* (its two values a real range's least and most, stepped by a half: the shapes' sizes) */
	boolean real_range;
};

static struct
{
	boolean tried, loaded;
	long scenario_index;
	unsigned long generation;
	struct h3fu_screen screens[H3FU_MAXIMUM_SCREENS];
	struct h3fu_texture textures[H3FU_MAXIMUM_TEXTURES];
	long texture_count;
	long color_count;
	unsigned long color_ids[32];
	float colors[32][3];
	float default_color[3];
	struct h3fu_category categories[H3FU_MAXIMUM_CATEGORIES];
	short category_count;
	/* the start menu's FORGE pane's sidebar (game_editor\sidebar_items: "save_changes" "SAVE CHANGES", ...) */
	struct h3fu_category editor_items[H3FU_MAXIMUM_CATEGORIES];
	short editor_item_count;
	/* the object properties screen's rows (its datasource's, in its order: "respawn_rate" "Respawn Rate"), and
	each one's values as the multiplayer globals give them (a value, its words: 30 "30 Sec") */
	struct h3fu_property properties[H3FU_MAXIMUM_PROPERTIES];
	short property_count;
	struct bitmap_data *white;
} h3fu_sets[NUMBER_OF_H3FU_SETS], *h3fu_set = &h3fu_sets[H3FU_SET_FORGE];

/* (the set being read or drawn: the Forge screens', the pause menu's while h3_pause_ui.inc has it, or the carnage report's: h3_report_ui.inc) */
#define h3fu (*h3fu_set)

/* the map's English strings, kept apart from the screens (palette names are asked for as the
Forge game starts, before any screen is drawn) */
static struct
{
	boolean tried;
	long scenario_index;
	unsigned long generation;
	struct h3fu_string *strings;
	long string_count;
	char *string_data;
	unsigned long string_data_size;
	struct h3fu_weapon weapons[H3FU_MAXIMUM_WEAPONS];
	long weapon_count;
} h3fs_sets[3], *h3fs_set = &h3fs_sets[0];

/* (the level's; the second mainmenu.map's, for the carnage report; the
third the level's read through its cache where the first could not be -
MCC's maps -, for the weapons' pickup lines alone) */
#define H3FS_PICKUP_SET (&h3fs_sets[2])
#define h3fs (*h3fs_set)

static float h3fu_scale, h3fu_left, h3fu_top;

static boolean h3fu_log(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H3_FORGE_UI_LOG") && atoi(getenv("HALO_H3_FORGE_UI_LOG"));
	return on != 0;
}

/* ---------- private code: the map's strings (h3_cache.c's: the Xbox 360's maps and MCC's alike) */

static unsigned long be32(unsigned char const *p)
{
	return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3];
}

/* the map whose strings are read: a cache of its own, or one the caller has open */
struct h3fu_raw
{
	struct h3_cache *cache;
	boolean owned;
};

static void raw_close(struct h3fu_raw *raw)
{
	if (raw->cache && raw->owned)
		h3_cache_close(raw->cache);
	memset(raw, 0, sizeof(*raw));
}

static boolean raw_open(struct h3fu_raw *raw, char const *name)
{
	char why[H3_CACHE_WHY_SIZE];

	memset(raw, 0, sizeof(*raw));
	why[0] = 0;
	raw->cache = h3_cache_open(h3_maps_directory_of(name), name, why, sizeof(why));
	raw->owned = TRUE;
	return raw->cache != NULL;
}

/* the English strings: the map's locale, each with its string id, in the map's order (a string
list's range counts in it) */
static void strings_read(struct h3fu_raw *raw)
{
	long count = h3_cache_locale_count(raw->cache), i;
	unsigned long size = 0, at = 0;

	if (count > H3FU_MAXIMUM_STRINGS)
		count = H3FU_MAXIMUM_STRINGS;
	for (i = 0; i < count; i++)
	{
		char const *text = h3_cache_locale_text_at(raw->cache, i, NULL);

		size += text ? (unsigned long)strlen(text) + 1 : 0;
	}
	if (count < 1 || size > (4UL << 20) || !(h3fs.string_data = malloc(size + 1)) || !(h3fs.strings = calloc((size_t)count, sizeof(*h3fs.strings))))
	{
		free(h3fs.string_data);
		free(h3fs.strings);
		h3fs.string_data = NULL;
		h3fs.strings = NULL;
		return;
	}
	for (i = 0; i < count; i++)
	{
		unsigned long id = 0;
		char const *text = h3_cache_locale_text_at(raw->cache, i, &id);
		unsigned long length = text ? (unsigned long)strlen(text) + 1 : 0;

		h3fs.strings[i].id = id;
		h3fs.strings[i].offset = at;
		if (text && at + length <= size)
		{
			memcpy(h3fs.string_data + at, text, length);
			at += length;
		}
		else
			h3fs.strings[i].offset = size;
	}
	h3fs.string_data[size] = 0;
	h3fs.string_data_size = size;
	h3fs.string_count = count;
}

/* (a map whose strings are read through its cache while the reader is left empty - MCC's, in the pause menu -:
that cache, while its screens are read; NULL else) */
static struct h3_cache *unic_cache;

/* a string list's (unic) English range */
static void unic_range(struct h3fu_raw *raw, char const *name, long *first, long *count)
{
	struct h3_cache *cache = raw->cache ? raw->cache : unic_cache;
	long tag = name && cache ? h3_cache_find_tag(cache, 'unic', name) : NONE;

	*first = *count = 0;
	if (tag != NONE && !h3_cache_unic_range(cache, tag, first, count))
		*first = *count = 0;
}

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
	while (out[0] == ' ')
		memmove(out, out + 1, sizeof(wchar_t) * (size_t)n--);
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

/* a string id's English text as stored (in the screen's range first, else anywhere), NULL */
static char const *string_raw(struct h3fu_screen const *screen, unsigned long id)
{
	long i;

	if (!id || !h3fs.strings)
		return NULL;
	if (screen)
	{
		for (i = screen->string_first; i < screen->string_first + screen->string_count && i < h3fs.string_count; i++)
			if (h3fs.strings[i].id == id)
				return h3fs.string_data + h3fs.strings[i].offset;
	}
	for (i = 0; i < h3fs.string_count; i++)
		if (h3fs.strings[i].id == id)
			return h3fs.string_data + h3fs.strings[i].offset;
	return NULL;
}

/* a weapon's picture: the first character U+E000..U+E3FF (the buttons' tokens are U+E4xx) of a prompt of its ("Hold <button> to pick up" and, on the
next line, its picture, a character of the HUD's font: U+E116 the Brute Shot's); 0 none */
static unsigned short prompt_picture(char const *text)
{
	unsigned char const *p = (unsigned char const *)text;

	for (; p && *p; p++)
	{
		if (p[0] == 0xEE && p[1] >= 0x80 && p[1] <= 0x8F && (p[2] & 0xC0) == 0x80)
			return (unsigned short)(0xE000 | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F));
	}
	return 0;
}

/* the weapons' "picked up" message string ids (among a weapon's item messages), by the last part
of their tags' names. The message is found by what it says, not by its place in the tag: the first
string id in the tag's first bytes whose English text begins "Picked up " */
static void weapon_lines_read(struct h3fu_raw *raw)
{
	long i, tag_count = h3_cache_tag_count(raw->cache);

	for (i = 0; i < tag_count && h3fs.weapon_count < H3FU_MAXIMUM_WEAPONS; i++)
	{
		struct h3_cache_tag tag;
		unsigned char ids[0x200];
		unsigned long k;
		char const *name, *slash;

		if (!h3_cache_tag_get(raw->cache, i, &tag) || tag.group_tag != 'weap' || !tag.address ||
			!h3_cache_read(raw->cache, tag.address, sizeof(ids), ids))
			continue;
		name = h3_cache_tag_name(raw->cache, i);
		if (!name || !name[0])
			continue;
		slash = strrchr(name, '\\');
		for (k = 0x80; k + 4 <= sizeof(ids); k += 4)
		{
			unsigned long id = (unsigned long)ids[k] | ((unsigned long)ids[k + 1] << 8) | ((unsigned long)ids[k + 2] << 16) | ((unsigned long)ids[k + 3] << 24);
			char const *text = id && id != 0xFFFFFFFFUL ? string_raw(NULL, id) : NULL;

			if (text && !strncmp(text, "Picked up ", 10))
			{
				struct h3fu_weapon *w = &h3fs.weapons[h3fs.weapon_count++];

				snprintf(w->name, sizeof(w->name), "%s", slash ? slash + 1 : name);
				w->picked_up = id;
				/* (its pick up prompt, the first of its item messages: 0x10 before its "picked up" line, as
				cache_lines_read takes it) */
				if (k >= 0x90)
				{
					unsigned long prompt = (unsigned long)ids[k - 0x10] | ((unsigned long)ids[k - 0x0F] << 8) |
						((unsigned long)ids[k - 0x0E] << 16) | ((unsigned long)ids[k - 0x0D] << 24);

					w->picture = prompt && prompt != 0xFFFFFFFFUL ? prompt_picture(string_raw(NULL, prompt)) : 0;
				}
				break;
			}
		}
	}
}

/* (h3fs_load) the English strings and the weapons' "picked up" lines of a
map read through its cache (MCC's maps: the reader above takes the Xbox
360's alone) - the globals' English table, and of each weapon's item
messages (string ids from 0xFC in the cache's layout: pick up, swap, dual
wield, dual swap, picked up at 0x10C, ...; 0x10 later in an ODST map's) the
first whose English text begins "Picked up ". Without them each Halo 3
weapon's pickup line was its stand-in's ("Picked up a rocket launcher" for
the Brute Shot). HALO_H3_MCC_PICKUP_LINES=0: not read, as before */
static void cache_lines_read(char const *name)
{
	struct h3_cache *cache;
	char why[H3_CACHE_WHY_SIZE];
	unsigned long id, size = 0;
	char const *text;
	long count, i;

	if (getenv("HALO_H3_MCC_PICKUP_LINES") && !atoi(getenv("HALO_H3_MCC_PICKUP_LINES")))
		return;
	why[0] = 0;
	if (!(cache = h3_level_map_open(name, why, sizeof(why))))
	{
		platform_log("h3 forge ui: %s: %s: no strings", name, why);
		return;
	}
	for (count = 0; count < 65536 && (text = h3_cache_locale_text_at(cache, count, NULL)) != NULL; count++)
		size += (unsigned long)strlen(text) + 1;
	if (count > 0 && (h3fs.strings = calloc((size_t)count, sizeof(*h3fs.strings))) != NULL &&
		(h3fs.string_data = malloc(size + 1)) != NULL)
	{
		unsigned long at = 0;

		for (i = 0; i < count && (text = h3_cache_locale_text_at(cache, i, &id)) != NULL; i++)
		{
			size_t length = strlen(text) + 1;

			memcpy(h3fs.string_data + at, text, length);
			h3fs.strings[i].id = id;
			h3fs.strings[i].offset = at;
			at += (unsigned long)length;
		}
		h3fs.string_data[at] = 0;
		h3fs.string_data_size = at;
		h3fs.string_count = i;
	}
	else
	{
		free(h3fs.strings);
		h3fs.strings = NULL;
	}
	for (i = 0; h3fs.strings && i < h3_cache_tag_count(cache) && h3fs.weapon_count < H3FU_MAXIMUM_WEAPONS; i++)
	{
		struct h3_cache_tag t;
		char const *tag_name, *slash;
		unsigned long k;

		if (!h3_cache_tag_get(cache, i, &t) || t.group_tag != 'weap' || !t.address)
			continue;
		tag_name = h3_cache_tag_name(cache, i);
		slash = strrchr(tag_name, '\\');
		for (k = 0xFC; k <= 0x12C; k += 4)
		{
			unsigned long line = h3_cache_read32(cache, t.address + k);

			text = string_raw(NULL, line);
			if (text && !strncmp(text, "Picked up ", 10))
			{
				struct h3fu_weapon *w = &h3fs.weapons[h3fs.weapon_count++];

				unsigned long first;

				snprintf(w->name, sizeof(w->name), "%s", slash ? slash + 1 : tag_name);
				w->picked_up = line;
				/* (its pick up prompt: 0x10 before its "picked up" line; else any of its messages') */
				w->picture = prompt_picture(string_raw(NULL, h3_cache_read32(cache, t.address + k - 0x10)));
				for (first = 0xFC; !w->picture && first <= 0x12C; first += 4)
					w->picture = prompt_picture(string_raw(NULL, h3_cache_read32(cache, t.address + first)));
				break;
			}
		}
	}
	h3_cache_close(cache);
	platform_log("h3 forge ui: %s (its cache): %ld English strings, %ld weapons' pickup lines", name, h3fs.string_count, h3fs.weapon_count);
}

/* (a string with a token this does not fill - <budget-spent/> -: FALSE) */
static boolean string_has_token(char const *text)
{
	char const *p = text;

	while ((p = strchr(p, '<')) != NULL)
	{
		char const *end = strchr(p, '>');

		if (!end)
			return FALSE;
		if (end > p && end[-1] == '/')
			return TRUE;
		p = end;
	}
	return FALSE;
}

/* ---------- private code: the gui tags (h3_cache.c's, MCC's layout: h3_menu.c's readers) */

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

	memcpy(rgb, h3fu.default_color, sizeof(h3fu.default_color));
	for (k = 0; k < h3fu.color_count; k++)
	{
		if (h3fu.color_ids[k] == id)
		{
			memcpy(rgb, h3fu.colors[k], sizeof(h3fu.colors[k]));
			return;
		}
	}
}

static void texture_want(long tag)
{
	long k;

	if (tag == NONE)
		return;
	for (k = 0; k < h3fu.texture_count; k++)
		if (h3fu.textures[k].tag == tag)
			return;
	if (h3fu.texture_count < H3FU_MAXIMUM_TEXTURES)
	{
		memset(&h3fu.textures[h3fu.texture_count], 0, sizeof(h3fu.textures[0]));
		h3fu.textures[h3fu.texture_count++].tag = tag;
	}
}

/* a text widget (0x4C: flags 0x10, name 0x14, depth 0x1A, bounds 0x1C, value 0x40, colour 0x44, font 0x48) */
static void text_widget_read(struct h3_cache *cache, unsigned long at, short const *offset, struct h3fu_text *text)
{
	memset(text, 0, sizeof(*text));
	name_of(cache, h3_cache_read32(cache, at + 0x14), text->name, sizeof(text->name));
	text->depth = h3_cache_read16(cache, at + 0x1A);
	rect_read(cache, at + 0x1C, text->bounds);
	text->flags = h3_cache_read32(cache, at + 0x10);
	text->font = h3_cache_read16(cache, at + 0x48);
	text->value = h3_cache_read32(cache, at + 0x40);
	name_of(cache, text->value, text->value_name, sizeof(text->value_name));
	color_of(h3_cache_read32(cache, at + 0x44), text->color);
	text->bounds[0] += offset[0], text->bounds[2] += offset[0];
	text->bounds[1] += offset[1], text->bounds[3] += offset[1];
}

/* a bitmap widget (0x6C: flags 0x10, name 0x14, depth 0x1A, bounds 0x1C, bitmap 0x3C, shader 0x4C, blend 0x5C, sequence 0x5E, frame 0x60) */
static void bitmap_widget_read(struct h3_cache *cache, unsigned long at, short const *offset, struct h3fu_bitmap *bitmap)
{
	memset(bitmap, 0, sizeof(*bitmap));
	name_of(cache, h3_cache_read32(cache, at + 0x14), bitmap->name, sizeof(bitmap->name));
	bitmap->depth = h3_cache_read16(cache, at + 0x1A);
	rect_read(cache, at + 0x1C, bitmap->bounds);
	bitmap->tag = h3_cache_reference(cache, at + 0x3C);
	bitmap->shader = h3_cache_reference(cache, at + 0x4C) != NONE;
	bitmap->sequence = h3_cache_read16(cache, at + 0x5E);
	bitmap->frame = h3_cache_read16(cache, at + 0x60);
	bitmap->flags = h3_cache_read32(cache, at + 0x10);
	bitmap->blend = h3_cache_read16(cache, at + 0x5C);
	bitmap->bounds[0] += offset[0], bitmap->bounds[2] += offset[0];
	bitmap->bounds[1] += offset[1], bitmap->bounds[3] += offset[1];
	texture_want(bitmap->tag);
}

/* a skin (skn3: texts 0x4, bitmaps 0x10): all its widgets (a row's: its name, its value, its bar) */
static void skin_read(struct h3_cache *cache, long tag, struct h3fu_list *list)
{
	struct h3_cache_tag t;
	long count, k;
	unsigned long elements;
	static short const zero[2] = { 0, 0 };

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'skn3')
		return;
	list->skin_read = TRUE;
	if (h3_cache_block(cache, t.address + 0x4, 0x4C, &count, &elements))
		for (k = 0; k < count && list->skin_text_count < (short)NUMBEROF(list->skin_texts); k++)
			text_widget_read(cache, elements + 0x4C * (unsigned long)k, zero, &list->skin_texts[list->skin_text_count++]);
	if (h3_cache_block(cache, t.address + 0x10, 0x6C, &count, &elements))
		for (k = 0; k < count && list->skin_bitmap_count < (short)NUMBEROF(list->skin_bitmaps); k++)
			bitmap_widget_read(cache, elements + 0x6C * (unsigned long)k, zero, &list->skin_bitmaps[list->skin_bitmap_count++]);
}

/* a list widget (0x80: parent lst3 0, name 0x14, bounds 0x1C, datasource 0x3C, skin 0x40, items 0x54 of 0x30 - bounds 0xC) */
static void list_widget_read(struct h3_cache *cache, unsigned long at, short const *offset, struct h3fu_screen *screen)
{
	struct h3fu_list *list;
	short bounds[4];
	long count, k, skin, parent;
	unsigned long items;
	struct h3_cache_tag t;

	if (screen->list_count >= H3FU_MAXIMUM_LISTS)
		return;
	list = &screen->lists[screen->list_count++];
	memset(list, 0, sizeof(*list));
	rect_read(cache, at + 0x1C, bounds);
	list->point[0] = (short)(bounds[0] + offset[0]);
	list->point[1] = (short)(bounds[1] + offset[1]);
	name_of(cache, h3_cache_read32(cache, at + 0x14), list->name, sizeof(list->name));
	name_of(cache, h3_cache_read32(cache, at + 0x3C), list->datasource, sizeof(list->datasource));
	skin = h3_cache_reference(cache, at + 0x40);
	parent = h3_cache_reference(cache, at);
	if (skin == NONE && parent != NONE && h3_cache_tag_get(cache, parent, &t) && t.group_tag == 'lst3')
		skin = h3_cache_reference(cache, t.address + 0x30);
	skin_read(cache, skin, list);
	if (h3_cache_block(cache, at + 0x54, 0x30, &count, &items))
	{
		for (k = 0; k < count && list->rows < H3FU_MAXIMUM_ROWS; k++)
		{
			list->row_left[list->rows] = h3_cache_read16(cache, items + 0x30 * (unsigned long)k + 0xE);
			list->row_top[list->rows++] = h3_cache_read16(cache, items + 0x30 * (unsigned long)k + 0xC);
		}
	}
	/* (its template's scroll arrows: lst3 0x50 / 0x60, bmp3 tags - a bitmap widget without the
	scn3 element's first 0x10 bytes) */
	if (parent != NONE && h3_cache_tag_get(cache, parent, &t) && t.group_tag == 'lst3')
	{
		short a;
		static short const zero2[2] = { 0, 0 };

		for (a = 0; a < 2; a++)
		{
			long arrow = h3_cache_reference(cache, t.address + (a ? 0x60 : 0x50));
			struct h3_cache_tag at_tag;

			if (arrow != NONE && h3_cache_tag_get(cache, arrow, &at_tag) && at_tag.group_tag == 'bmp3' && at_tag.address > 0x10)
			{
				bitmap_widget_read(cache, at_tag.address - 0x10, zero2, &list->arrow[a]);
				/* (a spinner's left/right arrows - empty bounds - are not scroll arrows) */
				list->arrows[a] = list->arrow[a].tag != NONE && list->arrow[a].bounds[2] > list->arrow[a].bounds[0];
				if (h3fu_log())
					platform_log("h3 forge ui:     %s arrow %s bounds %d %d %d %d seq %d frame %d", a ? "down" : "up",
						h3_cache_tag_name(cache, arrow), list->arrow[a].bounds[0], list->arrow[a].bounds[1], list->arrow[a].bounds[2],
						list->arrow[a].bounds[3], (int)list->arrow[a].sequence, (int)list->arrow[a].frame);
			}
		}
	}
	/* (no items of its own: its parent list's - lst3: bounds 0xC, skin 0x30, items 0x44 of 0x30, bounds 0xC -,
	from the parent's place: the creation menu's category lists, object_list_template) */
	if (!list->rows && parent != NONE && h3_cache_tag_get(cache, parent, &t) && t.group_tag == 'lst3' &&
		h3_cache_block(cache, t.address + 0x44, 0x30, &count, &items))
	{
		short parent_bounds[4];

		rect_read(cache, t.address + 0xC, parent_bounds);
		list->point[0] = (short)(list->point[0] + parent_bounds[0]);
		list->point[1] = (short)(list->point[1] + parent_bounds[1]);
		for (k = 0; k < count && list->rows < H3FU_MAXIMUM_ROWS; k++)
		{
			list->row_left[list->rows] = h3_cache_read16(cache, items + 0x30 * (unsigned long)k + 0xE);
			list->row_top[list->rows++] = h3_cache_read16(cache, items + 0x30 * (unsigned long)k + 0xC);
		}
	}
	if (h3fu_log())
	{
		platform_log("h3 forge ui:   list %s (datasource %s, parent %s, skin %s) at %d %d, %d rows, skin %d texts %d bitmaps", list->name,
			list->datasource, parent != NONE ? h3_cache_tag_name(cache, parent) : "-", skin != NONE ? h3_cache_tag_name(cache, skin) : "-",
			(int)list->point[0], (int)list->point[1], (int)list->rows, (int)list->skin_text_count, (int)list->skin_bitmap_count);
		for (k = 0; k < list->rows; k++)
			platform_log("h3 forge ui:     row %ld at %d %d", k, (int)list->row_top[k], (int)list->row_left[k]);
		for (k = 0; k < list->skin_text_count; k++)
			platform_log("h3 forge ui:     skin text %s value %s flags %lx font %d bounds %d %d %d %d", list->skin_texts[k].name,
				list->skin_texts[k].value_name, list->skin_texts[k].flags, (int)list->skin_texts[k].font, list->skin_texts[k].bounds[0],
				list->skin_texts[k].bounds[1], list->skin_texts[k].bounds[2], list->skin_texts[k].bounds[3]);
		for (k = 0; k < list->skin_bitmap_count; k++)
			platform_log("h3 forge ui:     skin bitmap %s tag %s flags %lx blend %d bounds %d %d %d %d seq %d", list->skin_bitmaps[k].name,
				list->skin_bitmaps[k].tag != NONE ? h3_cache_tag_name(cache, list->skin_bitmaps[k].tag) : "-", list->skin_bitmaps[k].flags,
				(int)list->skin_bitmaps[k].blend, list->skin_bitmaps[k].bounds[0], list->skin_bitmaps[k].bounds[1], list->skin_bitmaps[k].bounds[2],
				list->skin_bitmaps[k].bounds[3], (int)list->skin_bitmaps[k].sequence);
	}
}

static void group_contents_read(struct h3_cache *cache, unsigned long lists, unsigned long texts, unsigned long bitmaps, short const *offset,
	char const *group, struct h3fu_screen *screen)
{
	long count, k;
	unsigned long elements;

	if (h3_cache_block(cache, lists, 0x80, &count, &elements))
	{
		for (k = 0; k < count; k++)
		{
			short before = screen->list_count;

			list_widget_read(cache, elements + 0x80 * (unsigned long)k, offset, screen);
			if (screen->list_count > before)
				snprintf(screen->lists[before].group, sizeof(screen->lists[before].group), "%s", group);
		}
	}
	if (h3_cache_block(cache, texts, 0x4C, &count, &elements))
	{
		for (k = 0; k < count && screen->text_count < H3FU_MAXIMUM_TEXTS; k++)
		{
			struct h3fu_text *text = &screen->texts[screen->text_count++];

			text_widget_read(cache, elements + 0x4C * (unsigned long)k, offset, text);
			snprintf(text->group, sizeof(text->group), "%s", group);
			if (h3fu_log())
			{
				char const *raw = string_raw(screen, text->value);

				platform_log("h3 forge ui:   text %s value %s (\"%s\") flags %lx font %d bounds %d %d %d %d (group %s)", text->name,
					text->value_name, raw ? raw : "-", text->flags, (int)text->font, text->bounds[0], text->bounds[1], text->bounds[2],
					text->bounds[3], group);
			}
		}
	}
	if (h3_cache_block(cache, bitmaps, 0x6C, &count, &elements))
	{
		for (k = 0; k < count && screen->bitmap_count < H3FU_MAXIMUM_BITMAPS; k++)
		{
			struct h3fu_bitmap *bitmap = &screen->bitmaps[screen->bitmap_count++];

			bitmap_widget_read(cache, elements + 0x6C * (unsigned long)k, offset, bitmap);
			snprintf(bitmap->group, sizeof(bitmap->group), "%s", group);
			if (h3fu_log())
				platform_log("h3 forge ui:   bitmap %s tag %s flags %lx shader %d blend %d depth %d bounds %d %d %d %d seq %d (group %s)",
					bitmap->name, bitmap->tag != NONE ? h3_cache_tag_name(cache, bitmap->tag) : "-", bitmap->flags, (int)bitmap->shader,
					(int)bitmap->blend, (int)bitmap->depth, bitmap->bounds[0], bitmap->bounds[1], bitmap->bounds[2], bitmap->bounds[3],
					(int)bitmap->sequence, group);
		}
	}
}

/* a screen's legend: its first button key (scn3 0x68, 0x10 each; bkey: bounds 0xC, strings 0x2C, text widgets 0x3C) */
static void legend_read(struct h3_cache *cache, struct h3fu_raw *raw, unsigned long keys, struct h3fu_screen *screen)
{
	long count, k, chosen = NONE, first, strings;
	unsigned long elements, texts;
	struct h3_cache_tag t;
	short bounds[4];

	if (!h3_cache_block(cache, keys, 0x10, &count, &elements))
		return;
	for (k = 0; k < count; k++)
	{
		long key = h3_cache_reference(cache, elements + 0x10 * (unsigned long)k);

		if (h3fu_log() && key != NONE)
		{
			long n, j;
			unsigned long kt;
			struct h3_cache_tag kt_tag;

			if (h3_cache_tag_get(cache, key, &kt_tag) && h3_cache_block(cache, kt_tag.address + 0x3C, 0x4C, &n, &kt))
				for (j = 0; j < n; j++)
				{
					char const *raw = string_raw(screen, h3_cache_read32(cache, kt + 0x4C * (unsigned long)j + 0x40));

					platform_log("h3 forge ui:   button key %ld %s: text %ld \"%s\"", k, h3_cache_tag_name(cache, key), j, raw ? raw : "-");
				}
		}
		if (chosen == NONE)
			chosen = key;
	}
	if (chosen == NONE || !h3_cache_tag_get(cache, chosen, &t) || !h3_cache_block(cache, t.address + 0x3C, 0x4C, &count, &texts) || count < 1)
		return;
	rect_read(cache, t.address + 0xC, bounds);
	bounds[0] = (short)(bounds[0] + screen->origin[0]);
	bounds[1] = (short)(bounds[1] + screen->origin[1]);
	text_widget_read(cache, texts, bounds, &screen->legend);
	screen->legend_read = TRUE;
	strings = h3_cache_reference(cache, t.address + 0x2C);
	unic_range(raw, strings != NONE ? h3_cache_tag_name(cache, strings) : NULL, &first, &count);
	/* (its own strings' range, else - the Xbox 360's, whose button keys' string tag is not in
	that range - any English string of its id) */
	for (k = first; k < first + count && k < h3fs.string_count && !screen->legend_present; k++)
		if (h3fs.strings[k].id == screen->legend.value)
		{
			wide_from_utf8(screen->legend_text, H3FU_TEXT, h3fs.string_data + h3fs.strings[k].offset);
			screen->legend_present = TRUE;
		}
	for (k = 0; k < h3fs.string_count && !screen->legend_present && screen->legend.value; k++)
		if (h3fs.strings[k].id == screen->legend.value)
		{
			wide_from_utf8(screen->legend_text, H3FU_TEXT, h3fs.string_data + h3fs.strings[k].offset);
			screen->legend_present = TRUE;
		}
	if (h3fu_log())
		platform_log("h3 forge ui:   legend %s: %s at %d %d", h3_cache_tag_name(cache, chosen), screen->legend_present ? "read" : "no text",
			screen->legend.bounds[0], screen->legend.bounds[1]);
}

/* a screen (scn3: bounds 0xC, strings 0x2C, template 0x3C, groups 0x5C of 0x6C - parent grup 0, flags 0x10,
name 0x14, bounds 0x1C, lists 0x3C, texts 0x48, bitmaps 0x54; button keys 0x68; a grup: bounds 0xC, lists 0x2C,
texts 0x38, bitmaps 0x44). Its hidden groups (flag 3) are read too, marked with their names */
static void screen_read(struct h3_cache *cache, struct h3fu_raw *raw, long tag, struct h3fu_screen *screen, int depth)
{
	struct h3_cache_tag t;
	long count, k, strings, template_tag;
	unsigned long groups;
	short own[4], origin[2] = { 0, 0 };

	if (tag == NONE || depth > 2 || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'scn3')
		return;
	template_tag = h3_cache_reference(cache, t.address + 0x3C);
	if (template_tag != NONE)
		screen_read(cache, raw, template_tag, screen, depth + 1);
	rect_read(cache, t.address + 0xC, own);
	if (own[0] || own[1] || own[2] || own[3])
	{
		origin[0] = (short)(H3FU_FRAME_HEIGHT / 2 + own[0]);
		origin[1] = (short)(H3FU_FRAME_WIDTH / 2 + own[1]);
	}
	else if (template_tag != NONE)
	{
		origin[0] = screen->origin[0];
		origin[1] = screen->origin[1];
	}
	screen->origin[0] = origin[0];
	screen->origin[1] = origin[1];
	if (h3fu_log())
		platform_log("h3 forge ui: screen %s: bounds %d %d %d %d, origin %d %d, template %s", h3_cache_tag_name(cache, tag), own[0], own[1], own[2],
			own[3], origin[0], origin[1], template_tag != NONE ? h3_cache_tag_name(cache, template_tag) : "-");
	strings = h3_cache_reference(cache, t.address + 0x2C);
	if (strings != NONE && !screen->string_count)
		unic_range(raw, h3_cache_tag_name(cache, strings), &screen->string_first, &screen->string_count);
	if (h3_cache_block(cache, t.address + 0x5C, 0x6C, &count, &groups))
	{
		for (k = 0; k < count; k++)
		{
			unsigned long at = groups + 0x6C * (unsigned long)k;
			short bounds[4];
			long parent = h3_cache_reference(cache, at);
			struct h3_cache_tag pt;
			char group_name[48], shown[48];
			boolean hidden = (h3_cache_read32(cache, at + 0x10) & 8) != 0;

			name_of(cache, h3_cache_read32(cache, at + 0x14), group_name, sizeof(group_name));
			snprintf(shown, sizeof(shown), "%s%s", hidden ? "~" : "", group_name);
			rect_read(cache, at + 0x1C, bounds);
			if (h3fu_log())
				platform_log("h3 forge ui:  group %s%s bounds %d %d %d %d parent %s", group_name, hidden ? " (hidden)" : "", bounds[0], bounds[1],
					bounds[2], bounds[3], parent != NONE ? h3_cache_tag_name(cache, parent) : "-");
			bounds[0] = (short)(bounds[0] + origin[0]);
			bounds[1] = (short)(bounds[1] + origin[1]);
			group_contents_read(cache, at + 0x3C, at + 0x48, at + 0x54, bounds, shown, screen);
			if (parent != NONE && h3_cache_tag_get(cache, parent, &pt) && pt.group_tag == 'grup')
			{
				short parent_bounds[4], offset[2];

				rect_read(cache, pt.address + 0xC, parent_bounds);
				offset[0] = (short)(bounds[0] + parent_bounds[0]);
				offset[1] = (short)(bounds[1] + parent_bounds[1]);
				group_contents_read(cache, pt.address + 0x2C, pt.address + 0x38, pt.address + 0x44, offset, shown, screen);
			}
		}
	}
	if (!screen->legend_present)
		legend_read(cache, raw, t.address + 0x68, screen);
	screen->read = TRUE;
}

/* the creation menu's categories: its datasource ui\halox\sandbox_ui\categories (dsrc: elements 0x10 of 0x28,
each one's values 0x18 of 8 - a string id name and its value) */
static void categories_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'dsrc', "ui\\halox\\sandbox_ui\\categories"), count, k;
	unsigned long elements;
	struct h3_cache_tag t;

	h3fu.category_count = 0;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x10, 0x28, &count, &elements))
		return;
	for (k = 0; k < count && h3fu.category_count < H3FU_MAXIMUM_CATEGORIES; k++)
	{
		struct h3fu_category *category = &h3fu.categories[h3fu.category_count];
		long values, j;
		unsigned long pairs;

		memset(category, 0, sizeof(*category));
		if (!h3_cache_block(cache, elements + 0x28 * (unsigned long)k + 0x18, 8, &values, &pairs))
			continue;
		for (j = 0; j < values; j++)
		{
			unsigned long name = h3_cache_read32(cache, pairs + 8 * (unsigned long)j), value = h3_cache_read32(cache, pairs + 8 * (unsigned long)j + 4);
			char key[48], value_name[48];
			char const *text = string_raw(&h3fu.screens[H3_FORGE_UI_CREATE], value);

			name_of(cache, name, key, sizeof(key));
			name_of(cache, value, value_name, sizeof(value_name));
			if (h3fu_log())
				platform_log("h3 forge ui: category %ld: %s = %s (\"%s\")", k, key, value_name, text ? text : "-");
			if (!category->name[0])
				snprintf(category->name, sizeof(category->name), "%s", value_name);
			if (!category->text[0] && text && !string_has_token(text))
				snprintf(category->text, sizeof(category->text), "%s", text);
			(void)key;
		}
		if (category->name[0])
			h3fu.category_count++;
	}
}

/* the start menu's FORGE pane's sidebar items (dsrc game_editor\sidebar_items: elements 0x10 of
0x28, each one's string pairs 0x18 of 8 - the item's name, its words in the pane's strings) */
static void editor_items_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'dsrc', "ui\\halox\\start_menu\\panes\\game_editor\\sidebar_items"), count, k;
	unsigned long elements;
	struct h3_cache_tag t;

	h3fu.editor_item_count = 0;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x10, 0x28, &count, &elements))
		return;
	for (k = 0; k < count && h3fu.editor_item_count < H3FU_MAXIMUM_CATEGORIES; k++)
	{
		struct h3fu_category *item = &h3fu.editor_items[h3fu.editor_item_count];
		long values, j;
		unsigned long pairs;

		memset(item, 0, sizeof(*item));
		if (!h3_cache_block(cache, elements + 0x28 * (unsigned long)k + 0x18, 8, &values, &pairs))
			continue;
		for (j = 0; j < values; j++)
		{
			unsigned long name = h3_cache_read32(cache, pairs + 8 * (unsigned long)j), value = h3_cache_read32(cache, pairs + 8 * (unsigned long)j + 4);
			char key[48], value_name[48];
			char const *text = string_raw(&h3fu.screens[H3_FORGE_UI_EDITOR], value);

			name_of(cache, name, key, sizeof(key));
			name_of(cache, value, value_name, sizeof(value_name));
			if (h3fu_log())
				platform_log("h3 forge ui: editor item %ld: %s = %s (\"%s\")", k, key, value_name, text ? text : "-");
			if (!item->name[0])
				snprintf(item->name, sizeof(item->name), "%s", value_name);
			if (!item->text[0] && text && !string_has_token(text))
				snprintf(item->text, sizeof(item->text), "%s", text);
		}
		if (item->name[0])
			h3fu.editor_item_count++;
	}
}

/* the object properties screen's rows: the datasource whose tag name ends "object_properties" (dsrc:
elements 0x10 of 0x28, each one's string pairs 0x18 of 8 - its name, its words; a second pair's words its
help), then each one's values from the sandbox's property values tag the multiplayer globals name (jmrq:
its first block, 16 bytes a property - its name, its values 4 of 20 bytes: a value at 4, its words' string
id at 12). Halo 3's object properties menu reads
the same two (summers-aaron/halo-3, interface/gui_screens/sandbox_editor/gui_screen_object_properties_menu.cpp,
c_gui_property_value_datasource::initialize) */
static void properties_read(struct h3_cache *cache)
{
	long tags = h3_cache_tag_count(cache), tag = NONE, count, k, i;
	unsigned long elements, values_block = 0;
	struct h3_cache_tag t;

	h3fu.property_count = 0;
	for (i = 0; i < tags && tag == NONE; i++)
	{
		char const *name;
		size_t length;

		if (!h3_cache_tag_get(cache, i, &t) || t.group_tag != 'dsrc' || !(name = h3_cache_tag_name(cache, i)))
			continue;
		length = strlen(name);
		if (length >= 17 && !strcmp(name + length - 17, "object_properties"))
			tag = i;
	}
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x10, 0x28, &count, &elements))
	{
		if (h3fu_log())
			platform_log("h3 forge ui: no object properties datasource");
		return;
	}
	for (k = 0; k < count && h3fu.property_count < H3FU_MAXIMUM_PROPERTIES; k++)
	{
		struct h3fu_property *property = &h3fu.properties[h3fu.property_count];
		long pair_count, j;
		unsigned long pairs;

		memset(property, 0, sizeof(*property));
		if (!h3_cache_block(cache, elements + 0x28 * (unsigned long)k + 0x18, 8, &pair_count, &pairs))
			continue;
		for (j = 0; j < pair_count; j++)
		{
			unsigned long value = h3_cache_read32(cache, pairs + 8 * (unsigned long)j + 4);
			char const *text = string_raw(&h3fu.screens[H3_FORGE_UI_PROPERTIES], value);

			if (!property->name[0])
				name_of(cache, value, property->name, sizeof(property->name));
			if (!text || string_has_token(text))
				continue;
			if (!property->text[0])
				snprintf(property->text, sizeof(property->text), "%s", text);
			else if (!property->help[0])
				snprintf(property->help, sizeof(property->help), "%s", text);
		}
		if (property->name[0])
			h3fu.property_count++;
	}
	/* (the values: the multiplayer globals' sandbox property values tag - its one jmrq, the
	globals' universal block's reference to it at an offset MCC's layout and the 360's differ in) */
	tag = h3_cache_find_tag(cache, 'jmrq', NULL);
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address, 16, &count, &values_block))
	{
		if (h3fu_log())
			platform_log("h3 forge ui: no sandbox property values tag");
		count = 0;
	}
	for (k = 0; k < count; k++)
	{
		char name[32];
		long value_count, j;
		unsigned long pairs;
		short p;

		name_of(cache, h3_cache_read32(cache, values_block + 16 * (unsigned long)k), name, sizeof(name));
		if (!h3_cache_block(cache, values_block + 16 * (unsigned long)k + 4, 20, &value_count, &pairs))
			continue;
		for (p = 0; p < h3fu.property_count; p++)
		{
			struct h3fu_property *property = &h3fu.properties[p];

			if (strcmp(property->name, name))
				continue;
			for (j = 0; j < value_count && property->value_count < H3FU_MAXIMUM_PROPERTY_VALUES; j++)
			{
				unsigned long at = pairs + 20 * (unsigned long)j;
				char const *text = string_raw(NULL, h3_cache_read32(cache, at + 12));

				/* (the pair's type at 1: 2 a real parameter) */
				if (j == 0 && value_count == 2)
				{
					unsigned char head[2];

					property->real_range = h3_cache_read(cache, at, sizeof(head), head) && head[1] == 2;
				}
				property->values[property->value_count] = (long)h3_cache_read32(cache, at + 4);
				snprintf(property->value_text[property->value_count], sizeof(property->value_text[0]), "%s",
					text && !string_has_token(text) ? text : "");
				property->value_count++;
			}
		}
	}
	if (h3fu_log())
	{
		short p;

		for (p = 0; p < h3fu.property_count; p++)
		{
			struct h3fu_property const *property = &h3fu.properties[p];

			platform_log("h3 forge ui: property %d %s \"%s\" (%s): %d values%s%s%s%s", (int)p, property->name, property->text,
				property->help, (int)property->value_count, property->value_count ? ", first " : "",
				property->value_count ? property->value_text[0] : "", property->value_count > 1 ? ", last " : "",
				property->value_count > 1 ? property->value_text[property->value_count - 1] : "");
		}
	}
}

static void colors_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'wigl', NULL), count, k;
	struct h3_cache_tag t;
	unsigned long presets;

	h3fu.default_color[0] = h3fu.default_color[1] = h3fu.default_color[2] = 1.0f;
	h3fu.color_count = 0;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t))
		return;
	for (k = 0; k < 3; k++)
		h3fu.default_color[k] = h3_cache_readf(cache, t.address + 0x54 + 4 + 4 * k);
	if (h3_cache_block(cache, t.address + 0x74, 0x14, &count, &presets))
	{
		for (k = 0; k < count && h3fu.color_count < 32; k++)
		{
			unsigned long at = presets + 0x14 * (unsigned long)k;
			int c;

			h3fu.color_ids[h3fu.color_count] = h3_cache_read32(cache, at);
			for (c = 0; c < 3; c++)
				h3fu.colors[h3fu.color_count][c] = h3_cache_readf(cache, at + 8 + 4 * c);
			h3fu.color_count++;
		}
	}
}

/* ---------- private code: textures */

static struct bitmap_data *texture_new(long width, long height, unsigned char const *bgra)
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

static void texture_delete(struct bitmap_data *bitmap)
{
	if (!bitmap)
		return;
	if (bitmap->hardware_format)
		rasterizer_bitmap_delete(bitmap);
	free(bitmap);
}

static long power_of_two(long n)
{
	long p = 1;

	while (p < n && p < 4096)
		p <<= 1;
	return p;
}

static struct h3fu_texture *texture_of(long tag)
{
	long k;

	for (k = 0; k < h3fu.texture_count; k++)
		if (h3fu.textures[k].tag == tag)
			return h3fu.textures[k].bitmap ? &h3fu.textures[k] : NULL;
	return NULL;
}

/* Halo 3 draws its interface in linear light into a target the display encodes; this engine
draws into the encoded picture: a colour is drawn as its square root, a blended texel made so
that blending it gives what blending light gives (h3_menu.c's ui_linear_texel).
HALO_H3_MENU_LINEAR=0: as stored, as the main menu's */
static boolean ui_linear(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H3_MENU_LINEAR") ? atoi(getenv("HALO_H3_MENU_LINEAR")) != 0 : 1;
	return on != 0;
}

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

/* every bitmap wanted read (its first image), made a texture its sides' powers of two, its
sequences' first sprites' rectangles (bitm 0x54 of 0x40: sprites 0x34 of 0x20 - left 8, right 0xC,
top 0x10, bottom 0x14) */
static void textures_read(struct h3_cache *cache)
{
	long tags[H3FU_MAXIMUM_TEXTURES], k;
	unsigned char *pixels[H3FU_MAXIMUM_TEXTURES];
	unsigned long widths[H3FU_MAXIMUM_TEXTURES], heights[H3FU_MAXIMUM_TEXTURES];

	memset(pixels, 0, sizeof(pixels));
	memset(widths, 0, sizeof(widths));
	memset(heights, 0, sizeof(heights));
	for (k = 0; k < h3fu.texture_count; k++)
		tags[k] = h3fu.textures[k].tag;
	h3_bitmaps_read_rgba(cache, tags, h3fu.texture_count, pixels, widths, heights);
	for (k = 0; k < h3fu.texture_count; k++)
	{
		struct h3fu_texture *texture = &h3fu.textures[k];
		struct h3_cache_tag t;
		long count, s, x, y, tw, th;
		unsigned long sequences;
		unsigned char *bgra;

		if (!pixels[k])
			continue;
		texture->width = (long)widths[k];
		texture->height = (long)heights[k];
		tw = power_of_two(texture->width);
		th = power_of_two(texture->height);
		if (ui_linear())
		{
			unsigned long n = (unsigned long)(texture->width * texture->height), i;

			for (i = 0; i < n; i++)
				ui_linear_texel(pixels[k] + 4 * i);
		}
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
			}
			texture->bitmap = texture_new(tw, th, bgra);
			texture->texture_width = tw;
			texture->texture_height = th;
			free(bgra);
		}
		h3_bitmap_free(pixels[k]);
		if (h3_cache_tag_get(cache, texture->tag, &t) && h3_cache_block(cache, t.address + 0x54, 0x40, &count, &sequences))
		{
			for (s = 0; s < count && s < H3FU_MAXIMUM_SEQUENCES; s++)
			{
				long sprite_count;
				unsigned long sprites;

				texture->sequences[s][0] = 0.0f, texture->sequences[s][1] = 1.0f;
				texture->sequences[s][2] = 0.0f, texture->sequences[s][3] = 1.0f;
				if (h3_cache_block(cache, sequences + 0x40 * (unsigned long)s + 0x34, 0x20, &sprite_count, &sprites) && sprite_count > 0)
				{
					long f;

					for (f = 0; s == 0 && f < sprite_count && f < 8; f++)
					{
						texture->frames[f][0] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 8);
						texture->frames[f][1] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 0xC);
						texture->frames[f][2] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 0x10);
						texture->frames[f][3] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 0x14);
						texture->frame_count = (short)(f + 1);
					}
					texture->sequences[s][0] = h3_cache_readf(cache, sprites + 8);
					texture->sequences[s][1] = h3_cache_readf(cache, sprites + 0xC);
					texture->sequences[s][2] = h3_cache_readf(cache, sprites + 0x10);
					texture->sequences[s][3] = h3_cache_readf(cache, sprites + 0x14);
				}
				texture->sequence_count = (short)(s + 1);
			}
		}
		if (h3fu_log())
			platform_log("h3 forge ui: texture %s %ldx%ld, %d sequences", h3_cache_tag_name(cache, texture->tag), texture->width, texture->height,
				(int)texture->sequence_count);
	}
}

/* ---------- private code: the load */

static void h3fu_discard(void)
{
	long k;

	for (k = 0; k < h3fu.texture_count; k++)
		texture_delete(h3fu.textures[k].bitmap);
	texture_delete(h3fu.white);
	memset(&h3fu, 0, sizeof(h3fu));
}

/* the level's map's name (h3\<map>), FALSE when the level is not a Halo 3 one */
static boolean level_map_name(char *name, int size)
{
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;

	if (!scenario || strncmp(scenario, "h3\\", 3) || !h3_level_direct_loaded())
		return FALSE;
	snprintf(name, (size_t)size, "%s", scenario + 3);
	return TRUE;
}

static void h3fs_load(void)
{
	struct h3fu_raw raw;
	char name[64];

	if (h3fs.tried && h3fs.scenario_index == global_scenario_index && h3fs.generation == halo_map_generation)
		return;
	free(h3fs.strings);
	free(h3fs.string_data);
	memset(&h3fs, 0, sizeof(h3fs));
	h3fs.tried = TRUE;
	h3fs.scenario_index = global_scenario_index;
	h3fs.generation = halo_map_generation;
	if (h3fs_set == &h3fs_sets[0])
	{
		free(H3FS_PICKUP_SET->strings);
		free(H3FS_PICKUP_SET->string_data);
		memset(H3FS_PICKUP_SET, 0, sizeof(*H3FS_PICKUP_SET));
	}
	if (!level_map_name(name, sizeof(name)))
		return;
	if (!raw_open(&raw, name))
	{
		/* (not an Xbox 360 map - MCC's: the same strings and lines read
		through the map's cache, which reads either) */
		if (h3fs_set == &h3fs_sets[0])
		{
			h3fs_set = H3FS_PICKUP_SET;
			cache_lines_read(name);
			h3fs_set = &h3fs_sets[0];
		}
		return;
	}
	strings_read(&raw);
	weapon_lines_read(&raw);
	raw_close(&raw);
	platform_log("h3 forge ui: %s: %ld English strings, %ld weapons' pickup lines", name, h3fs.string_count, h3fs.weapon_count);
}

static void h3fu_load(void)
{
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	char const *setting = getenv("HALO_H3_FORGE_UI");
	struct h3_cache *cache;
	struct h3fu_raw raw;
	char why[H3_CACHE_WHY_SIZE], name[64];
	short s;

	if (h3fu.tried && h3fu.scenario_index == global_scenario_index && h3fu.generation == halo_map_generation)
		return;
	h3fu_discard();
	h3fu.tried = TRUE;
	h3fu.scenario_index = global_scenario_index;
	h3fu.generation = halo_map_generation;
	if (!scenario || strncmp(scenario, "h3\\", 3) || !h3_level_direct_loaded() || (setting && !atoi(setting)))
		return;
	/* (the map's file: h3\<map>, its last part) */
	snprintf(name, sizeof(name), "%s", scenario + 3);
	why[0] = 0;
	cache = h3_level_map_open(name, why, sizeof(why));
	if (!cache)
	{
		platform_log("h3 forge ui: %s: %s: the port's Forge menu", name, why);
		return;
	}
	raw.cache = cache;
	raw.owned = FALSE;
	h3fs_load();
	colors_read(cache);
	for (s = 0; s < NUMBER_OF_H3_FORGE_UI_SCREENS; s++)
	{
		long tag = h3_cache_find_tag(cache, 'scn3', h3fu_screen_names[s]);

		if (tag != NONE)
			screen_read(cache, &raw, tag, &h3fu.screens[s], 0);
		else
			platform_log("h3 forge ui: %s: no %s", name, h3fu_screen_names[s]);
	}
	categories_read(cache);
	editor_items_read(cache);
	properties_read(cache);
	textures_read(cache);
	raw_close(&raw);
	h3_cache_close(cache);
	{
		static unsigned char const white[4 * 4 * 4] =
		{
			255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
			255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		};
		/* (its pixels from a copy in the heap: the bitmap's pixel field is an
		Xbox address, which the program's own data has none of on 64-bit) */
		unsigned char *pixels = malloc(sizeof(white));

		h3fu.white = NULL;
		if (pixels)
		{
			memcpy(pixels, white, sizeof(white));
			h3fu.white = texture_new(4, 4, pixels);
			free(pixels);
		}
	}
	h3fu.loaded = h3fu.screens[H3_FORGE_UI_CREATE].read && h3fs.string_count > 0;
	platform_log("h3 forge ui: %s: Halo 3's Forge screens %s (creation %d widgets, properties %d, budget %d; %ld strings, %d categories, %ld textures)",
		name, h3fu.loaded ? "read" : "NOT read: the port's Forge menu",
		h3fu.screens[0].bitmap_count + h3fu.screens[0].text_count + h3fu.screens[0].list_count,
		h3fu.screens[1].bitmap_count + h3fu.screens[1].text_count + h3fu.screens[1].list_count,
		h3fu.screens[2].bitmap_count + h3fu.screens[2].text_count + h3fu.screens[2].list_count, h3fs.string_count, (int)h3fu.category_count,
		h3fu.texture_count);
}

/* ---------- private code: drawing */

static short blend_function_of(short method)
{
	static short const functions[8] = { 0, 3, 1, 0, 2, 0, 6, 7 };

	return method >= 0 && method < 8 ? functions[method] : 0;
}

static pixel32 argb_of(float const *argb)
{
	pixel32 out = 0;
	int k;

	for (k = 0; k < 4; k++)
	{
		float v = argb[k] < 0.0f ? 0.0f : argb[k] > 1.0f ? 1.0f : argb[k];

		if (k > 0 && ui_linear())
			v = sqrtf(v);
		out = (out << 8) | (pixel32)(v * 255.0f + 0.5f);
	}
	return out;
}

static void quad_draw(struct bitmap_data *bitmap, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, pixel32 color,
	short blend)
{
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
	short k;

	if (!bitmap)
		return;
	for (k = 0; k < 4; k++)
	{
		vertices[k].position.x = xs[k];
		vertices[k].position.y = ys[k];
		vertices[k].texture_coordinates.x = k == 1 || k == 2 ? u1 : u0;
		vertices[k].texture_coordinates.y = k >= 2 ? v1 : v0;
		vertices[k].color = color;
	}
	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
	parameters.framebuffer_blend_function = blend;
	parameters.map[0] = bitmap;
	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
}

/* a plain rectangle of the frame (top, left, bottom, right), argb */
static void rectangle_draw(float top, float left, float bottom, float right, float const *argb)
{
	quad_draw(h3fu.white, h3fu_left + h3fu_scale * left, h3fu_top + h3fu_scale * top, h3fu_left + h3fu_scale * right,
		h3fu_top + h3fu_scale * bottom, 0.0f, 0.0f, 1.0f, 1.0f, argb_of(argb), 0);
}

/* a bitmap widget at the frame's (top, left), its size its bounds' or its sprite's, tinted by argb;
wide > 0: that width (a bar stretched) */
static void bitmap_draw(struct h3fu_bitmap const *b, float top, float left, float const *argb, float wide_given)
{
	struct h3fu_texture const *texture = texture_of(b->tag);
	float rect[4] = { 0.0f, 1.0f, 0.0f, 1.0f }, wide, high, x0, y0;

	if (!texture || argb[0] <= 0.0f || b->shader)
		return;
	if (texture->sequence_count > 0 && b->sequence >= 0 && b->sequence < texture->sequence_count)
		memcpy(rect, texture->sequences[b->sequence], sizeof(rect));
	if (b->frame > 0 && b->frame < texture->frame_count)
		memcpy(rect, texture->frames[b->frame], sizeof(rect));
	wide = (rect[1] - rect[0]) * (float)texture->width;
	high = (rect[3] - rect[2]) * (float)texture->height;
	if (b->bounds[3] > b->bounds[1] && b->bounds[2] > b->bounds[0])
	{
		wide = (float)(b->bounds[3] - b->bounds[1]);
		high = (float)(b->bounds[2] - b->bounds[0]);
	}
	if (wide_given > 0.0f)
		wide = wide_given;
	x0 = h3fu_left + h3fu_scale * left;
	y0 = h3fu_top + h3fu_scale * top;
	if (b->flip)
	{
		float swap = rect[2];

		rect[2] = rect[3];
		rect[3] = swap;
	}
	quad_draw(texture->bitmap, x0, y0, x0 + h3fu_scale * wide, y0 + h3fu_scale * high,
		rect[0] * (float)texture->width / (float)texture->texture_width, rect[2] * (float)texture->height / (float)texture->texture_height,
		rect[1] * (float)texture->width / (float)texture->texture_width, rect[3] * (float)texture->height / (float)texture->texture_height,
		argb_of(argb), blend_function_of(b->blend));
}

/* (engine_text_draw, its draw mode set) breaks text into lines no wider than width, each at its last space that fits:
draw_string.c looks for no words in a wide string, so its own wrap cuts them */
static void engine_text_wrap(wchar_t const *text, short width, wchar_t *wrapped)
{
	rectangle2d open = { 0, 0, 480, 16000 }, bounds, cursor;
	long i, start = 0, last_space = NONE;

	for (i = 0; text[i] && i < H3FU_TEXT - 1; i++)
	{
		wrapped[i] = text[i] == '\n' ? '\r' : text[i];
		wrapped[i + 1] = 0;
		if (wrapped[i] == '\r')
			start = i + 1, last_space = NONE;
		else if (wrapped[i] == ' ')
			last_space = i;
		else if (last_space != NONE)
		{
			draw_unicode_string_compute_bounds(&open, wrapped + start, &bounds, &cursor);
			if (bounds.x1 - bounds.x0 >= width)
			{
				wrapped[last_space] = '\r';
				start = last_space + 1;
				last_space = NONE;
			}
		}
	}
	wrapped[i] = 0;
}

/* (engine_text_draw) one line in this engine's interface font with Halo 3's button pictures in it ("\xE100
Place   \xE101 Done") where that font has none: the words in the engine's font, each picture from MCC's
icon package (h3_font.c's H3_FONT_ICONS: MCC's files have no font package, so no Halo 3 font to draw the
words, but their icon package has the buttons), as tall as the line and a half, its middle on the line's;
the run justified as a whole in r (interface units, unit of them a view pixel). FALSE when text has no
picture or there is no icon package (the line as it is) */
static boolean engine_text_pictures(wchar_t const *text, long font, rectangle2d const *r, real_argb_color const *color, float const *argb,
	short justification, float unit)
{
	rectangle2d open = { 0, 0, 480, 16000 }, bounds, cursor, at;
	wchar_t run[H3FU_TEXT];
	float line, scale, x, cy, total = 0.0f;
	long k, n;
	int pass;

	for (k = 0; text[k] && !(text[k] >= 0xE000 && text[k] < 0xF900); k++)
		;
	if (!text[k] || !h3_font_has(H3_FONT_ICONS, 0xE100))
		return FALSE;
	draw_string_set_draw_mode(font, NONE, 0, 0, color);
	draw_unicode_string_compute_bounds(&open, L"A", &bounds, &cursor);
	line = (float)(cursor.y1 - cursor.y0) / unit;
	scale = line / (float)(h3_font_ascent(H3_FONT_ICONS) + h3_font_descent(H3_FONT_ICONS));
	cy = (float)r->y0 / unit + 0.5f * line;
	/* (twice: measured, then drawn from the start the justification gives) */
	for (pass = 0; pass < 2; pass++)
	{
		x = pass == 0 ? 0.0f : justification == 0 ? (float)r->x0 / unit : justification == 2 ? (float)r->x1 / unit - total :
			0.5f * ((float)r->x0 / unit + (float)r->x1 / unit - total);
		/* (a run longer than the room after its start - this engine's font is wider than Halo 3's -: ended at r's right) */
		if (pass && x + total > (float)r->x1 / unit)
			x = (float)r->x1 / unit - total;
		for (k = 0; text[k];)
		{
			if (text[k] >= 0xE000 && text[k] < 0xF900)
			{
				if (pass)
				{
					/* (the picture's middle 1.5 of its pixels above the baseline: its bitmap is 21 high, 12 of them above) */
					h3_font_draw(H3_FONT_ICONS, text + k, 1, x, cy + 1.5f * scale, scale, argb_of(argb), 0);
				}
				x += h3_font_measure(H3_FONT_ICONS, text + k, 1) * scale;
				k++;
				continue;
			}
			for (n = 0; text[k] && !(text[k] >= 0xE000 && text[k] < 0xF900) && n < H3FU_TEXT - 1; k++)
				run[n++] = text[k];
			run[n] = 0;
			draw_unicode_string_compute_bounds(&open, run, &bounds, &cursor);
			if (pass)
			{
				at.x0 = (short)(x * unit);
				at.x1 = (short)(at.x0 + (cursor.x0 - open.x0) + 8);
				at.y0 = r->y0;
				at.y1 = r->y1;
				rasterizer_draw_unicode_string(&at, NULL, NULL, 0, run);
			}
			x += (float)(cursor.x0 - open.x0) / unit;
		}
		total = x;
	}
	return TRUE;
}

/* (a list's row being drawn: its bar's top and height in the view's pixels; no height outside a row with a bar) */
static float engine_row_bar[2];

/* a line in this engine's interface font (a character Halo 3's fonts lack) */
static void engine_text_draw(wchar_t const *text, float x0, float y0, float x1, float y1, float const *argb, short justification, boolean one_line)
{
	long font = interface_get_tag_index(_interface_font_terminal);
	long system_font = interface_get_tag_index(_interface_font_system);
	real_argb_color color;
	rectangle2d r;
	wchar_t wrapped[H3FU_TEXT];
	float unit = 480.0f / (float)render.camera.viewport_bounds.y1;
	short fitted = NONE;

	/* (a list's row without Halo 3's font package - MCC's files -: the system font's line is taller than the row's
	bar, so the rows ran into each other and their words sat off their bars. Of this engine's interface fonts, the
	tallest whose line fits the bar is used, the shortest if none does, its line in the middle of the bar, as the front
	end's lists have it: h3_menu.c) */
	if (engine_row_bar[1] > 0.0f)
	{
		long fonts[3], chosen = NONE;
		short k, line, chosen_line = 0;

		fonts[0] = system_font;
		fonts[1] = font;
		fonts[2] = tag_loaded(FONT_GROUP_TAG, "ui\\small_ui");
		for (k = 0; k < 3; k++)
		{
			if (fonts[k] == NONE)
				continue;
			line = (short)(font_definition_get(fonts[k])->ascending_height + font_definition_get(fonts[k])->descending_height);
			if (chosen == NONE || ((float)line <= engine_row_bar[1] * unit ? (float)chosen_line > engine_row_bar[1] * unit || line > chosen_line :
				line < chosen_line))
			{
				chosen = fonts[k];
				chosen_line = line;
			}
		}
		if (chosen != NONE)
		{
			font = chosen;
			fitted = chosen_line;
		}
	}
	else if (system_font != NONE)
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
	if (fitted != NONE)
	{
		r.y0 = (short)((engine_row_bar[0] + 0.5f * engine_row_bar[1]) * unit - 0.5f * (float)fitted);
		r.y1 = (short)(r.y0 + 2 * fitted);
		one_line = TRUE;
	}
	/* (justification here is draw_string's - 0 left, 1 right, 2 centred -; the pictures' line takes text_draw's: left, centred, right) */
	if (engine_text_pictures(text, font, &r, &color, argb, (short)(justification == 1 ? 2 : justification == 2 ? 1 : 0), unit))
		return;
	/* (one line wider than its room - this engine's font is wider than Halo 3's: MCC's FORGE pane's "CHANGE GAME TYPE:
	FORGE" ran into the controls picture -: in the engine's narrower terminal font where that fits) */
	if (fitted == NONE && one_line && system_font != NONE && interface_get_tag_index(_interface_font_terminal) != NONE)
	{
		rectangle2d open = { 0, 0, 480, 16000 }, bounds, cursor;

		draw_string_set_draw_mode(font, NONE, 0, 0, &color);
		draw_unicode_string_compute_bounds(&open, text, &bounds, &cursor);
		if (cursor.x0 - open.x0 > r.x1 - r.x0)
		{
			long n;

			font = interface_get_tag_index(_interface_font_terminal);
			/* (still too wide: its end cut, "..." in its place) */
			draw_string_set_draw_mode(font, NONE, 0, 0, &color);
			for (n = 0; text[n] && n < H3FU_TEXT - 4; n++)
				wrapped[n] = text[n];
			wrapped[n] = 0;
			draw_unicode_string_compute_bounds(&open, wrapped, &bounds, &cursor);
			while (n > 1 && cursor.x0 - open.x0 > r.x1 - r.x0)
			{
				n--;
				wrapped[n] = '.', wrapped[n + 1] = '.', wrapped[n + 2] = '.', wrapped[n + 3] = 0;
				draw_unicode_string_compute_bounds(&open, wrapped, &bounds, &cursor);
			}
			text = wrapped;
		}
	}
	draw_string_set_draw_mode(font, NONE, justification, 0, &color);
	if (!one_line)
	{
		engine_text_wrap(text, (short)(r.x1 - r.x0), wrapped);
		text = wrapped;
	}
	rasterizer_draw_unicode_string(&r, NULL, NULL, 0, text);
}

static short text_font(short font, wchar_t const *text)
{
	short tries[2], t;
	long k;

	tries[0] = font;
	tries[1] = 1;
	/* (no font package - MCC's files -: this engine's font, but a text with a button's picture in our own one, which
	draws the buttons from MCC's icon package: the engine's has no such characters) */
	if (!h3_font_ready())
	{
		boolean button = FALSE;

		for (k = 0; text[k]; k++)
		{
			if (text[k] != ' ' && text[k] != '\n' && !h3_font_has(H3_FONT_OURS, text[k]))
				return NONE;
			if (text[k] >= 0xE000 && text[k] < 0xF900)
				button = TRUE;
		}
		return button ? H3_FONT_OURS : NONE;
	}
	for (t = 0; t < 2; t++)
	{
		for (k = 0; text[k]; k++)
			if (text[k] != ' ' && !h3_font_has(tries[t], text[k]))
				break;
		if (!text[k])
			return tries[t];
	}
	return NONE;
}

/* text in the frame's bounds (top, left, bottom, right): Halo 3's font of the widget's (flags:
justification 3 left / 4 right / else centred, 6 uppercase, 16 no shadow, 18 one line), argb */
static void text_draw(wchar_t const *source, short const *bounds, float const *argb, unsigned long flags, short font_id)
{
	wchar_t text[H3FU_TEXT];
	short font;
	/* (no right edge - a legend's -: 600 on, inside the frame) */
	float right = bounds[3] > bounds[1] ? (float)bounds[3] : MIN((float)bounds[1] + 600.0f, (float)H3FU_FRAME_WIDTH - 16.0f);
	float bottom = bounds[2] > bounds[0] ? (float)bounds[2] : (float)bounds[0] + 40.0f;
	float left = (float)bounds[1], top = (float)bounds[0], width = right - left;
	long n, start, line = 0;
	short justification = (flags & FLAG(3)) ? 0 : (flags & FLAG(4)) ? 2 : 1;

	if (argb[0] <= 0.0f || !source[0])
		return;
	for (n = 0; source[n] && n < (long)NUMBEROF(text) - 1; n++)
		text[n] = (flags & FLAG(6)) && source[n] >= 'a' && source[n] <= 'z' ? (wchar_t)(source[n] - 'a' + 'A') : source[n];
	text[n] = 0;
	font = text_font(font_id, text);
	if (font == NONE)
	{
		/* (the engine's justifications: 0 left, 1 right, 2 centred - a centred text was drawn against its right edge) */
		engine_text_draw(text, h3fu_left + h3fu_scale * left, h3fu_top + h3fu_scale * top, h3fu_left + h3fu_scale * right,
			h3fu_top + h3fu_scale * bottom, argb, (short)(justification == 1 ? 2 : justification == 2 ? 1 : 0), (flags & FLAG(18)) != 0);
		return;
	}
	for (start = 0; start < n; line++)
	{
		long end = n, k, last_space = NONE;
		float x, baseline, line_width, height = (float)(h3_font_ascent(font) + h3_font_descent(font));
		float shadow[4];

		for (k = start; k < n && text[k] != '\n'; k++)
			;
		end = k;
		if (!(flags & FLAG(18)))
		{
			for (k = start; k < end; k++)
			{
				if (text[k] == ' ')
					last_space = k;
				if (k > start && h3_font_measure(font, text + start, k - start + 1) > width)
				{
					end = last_space != NONE && last_space > start ? last_space : k;
					break;
				}
			}
		}
		baseline = top + (float)line * height + (float)h3_font_ascent(font);
		if (baseline - (float)h3_font_ascent(font) > bottom + 2.0f && line > 0)
			break;
		line_width = h3_font_measure(font, text + start, end - start);
		x = justification == 0 ? left : justification == 2 ? right - line_width : left + 0.5f * (width - line_width);
		if (!(flags & FLAG(16)))
		{
			shadow[0] = argb[0] * 0.75f;
			shadow[1] = shadow[2] = shadow[3] = 0.0f;
			h3_font_draw(font, text + start, end - start, h3fu_left + h3fu_scale * (x + 1.0f), h3fu_top + h3fu_scale * (baseline + 1.0f), h3fu_scale,
				argb_of(shadow), 0);
		}
		h3_font_draw(font, text + start, end - start, h3fu_left + h3fu_scale * x, h3fu_top + h3fu_scale * baseline, h3fu_scale, argb_of(argb), 0);
		start = end;
		if (start < n && text[start] == '\n')
			start++;
		else
			while (start < n && text[start] == ' ')
				start++;
	}
}

static void text_draw_ascii(char const *source, short const *bounds, float const *argb, unsigned long flags, short font_id)
{
	wchar_t text[H3FU_TEXT];

	wide_from_ascii(text, H3FU_TEXT, source);
	text_draw(text, bounds, argb, flags, font_id);
}

static void text_color(struct h3fu_text const *t, float alpha, float *argb)
{
	argb[0] = alpha;
	argb[1] = t->color[0];
	argb[2] = t->color[1];
	argb[3] = t->color[2];
}

static int depth_compare(void const *a, void const *b)
{
	short da = (*(struct h3fu_bitmap const *const *)a)->depth, db = (*(struct h3fu_bitmap const *const *)b)->depth;

	return (int)da - (int)db;
}

/* a skin's text by its value's name ("name", "items_left", "item_cost", "value"), NULL */
static struct h3fu_text const *skin_text(struct h3fu_list const *list, char const *value_name)
{
	short k;

	for (k = 0; k < list->skin_text_count; k++)
		if (!strcmp(list->skin_texts[k].value_name, value_name))
			return &list->skin_texts[k];
	return NULL;
}

/* a cell of a row: text in the skin's text's bounds from the row's corner, its colour (dimmer
off the focused row) */
static void cell_draw(struct h3fu_text const *t, float top, float left, char const *text, boolean focused, unsigned long extra)
{
	short bounds[4];
	float argb[4];
	unsigned long flags;

	if (!t || !text || !text[0])
		return;
	bounds[0] = (short)(top + t->bounds[0]);
	bounds[1] = (short)(left + t->bounds[1]);
	bounds[2] = (short)(top + t->bounds[2]);
	bounds[3] = (short)(left + t->bounds[3]);
	text_color(t, 1.0f, argb);
	/* (a row of which no more may be placed: grey, as Halo 3's "BARREL, SMALL  0") */
	if (extra & FLAG(31))
		argb[1] = argb[2] = argb[3] = 0.35f;
	(void)focused;
	flags = t->flags | FLAG(18) | (extra & ~(FLAG(30) | FLAG(31)));
	/* (FLAG(30), a value's column: right justified in it when this engine's font draws the row - MCC's
	files, no Halo 3 font -, its wider words otherwise running into the value) */
	if ((extra & FLAG(30)) && !h3_font_ready())
		flags = (flags & ~FLAG(3)) | FLAG(4);
	text_draw_ascii(text, bounds, argb, flags, t->font);
}

/* a list's focus bar's right edge, from its row's left (its skin's bitmaps'); 0 none */
static short list_bar_right(struct h3fu_list const *list)
{
	short right = 0, b;

	for (b = 0; b < list->skin_bitmap_count; b++)
		right = MAX(right, list->skin_bitmaps[b].bounds[3]);
	return right;
}

/* a row's name, kept within its bar (right, from the row's left; 0 none): this engine's font, wider than Halo 3's
(MCC's files have no Halo 3 font), ran past it into what is beside the list - the FORGE pane's controls picture */
static void cell_draw_within(struct h3fu_text const *t, float top, float left, char const *text, boolean focused,
	unsigned long extra, short right)
{
	struct h3fu_text within;

	if (!t)
		return;
	within = *t;
	if (right > within.bounds[1] + 8 && within.bounds[3] > right - 4)
		within.bounds[3] = (short)(right - 4);
	cell_draw(&within, top, left, text, focused, extra);
}

/* a list's rows, the view's: each cell in the skin's text of its kind - the name in "name", the
count in "items_left" (the creation menu's #), the value in "item_cost" or "value" -, the focused
row's bar the skin's bitmaps. The header list (the creation menu's "category": one row) the view's
title */
static void list_draw(struct h3fu_list const *list, struct h3_forge_ui_view const *view)
{
	short first = 0, visible = list->rows, k;
	struct h3fu_text const *name_text = skin_text(list, "name"), *count_text = skin_text(list, "items_left");
	struct h3fu_text const *value_text = skin_text(list, "item_cost");

	if (!value_text)
		value_text = skin_text(list, "value");
	if (!name_text && list->skin_text_count > 0)
		name_text = &list->skin_texts[0];
	/* (a list of no rows: the spinners', drawn by their rows; and the properties screen's
	common_spinner - one row above the frame, which Halo 3 moves onto the focused row's value -
	not drawn where it is kept) */
	if (!list->rows || list->point[0] < 0)
		return;
	/* (the header: the category's name, Halo 3's own words - "WEAPONS <color argb=#55ffffff>(1 of 7)</color>":
	its coloured part in that colour's alpha) */
	if (!strcmp(list->name, "category") && list->rows == 1)
	{
		wchar_t text[H3FU_TEXT], tail[H3FU_TEXT];
		short bounds[4], font;
		float argb[4], tail_alpha = 1.0f;
		char head[H3FU_NAME_BYTES];
		char const *open, *close;

		if (!name_text || !view->title[0])
			return;
		snprintf(head, sizeof(head), "%s", view->title);
		tail[0] = 0;
		if ((open = strstr(view->title, "<color argb=#")) != NULL && (close = strchr(open, '>')) != NULL)
		{
			unsigned long colour = strtoul(open + 13, NULL, 16);

			head[open - view->title] = 0;
			tail_alpha = (float)((colour >> 24) & 0xFF) / 255.0f;
			wide_from_utf8(tail, H3FU_TEXT, close + 1);
		}
		wide_from_utf8(text, H3FU_TEXT, head);
		bounds[0] = (short)(list->point[0] + list->row_top[0] + name_text->bounds[0]);
		bounds[1] = (short)(list->point[1] + list->row_left[0] + name_text->bounds[1]);
		bounds[2] = (short)(list->point[0] + list->row_top[0] + name_text->bounds[2]);
		bounds[3] = (short)(list->point[1] + list->row_left[0] + name_text->bounds[3]);
		text_color(name_text, 1.0f, argb);
		font = text_font(name_text->font, text);
		if (tail[0] && font != NONE && text_font(name_text->font, tail) == font)
		{
			/* (both parts in one line, centred as one) */
			long n = 0, m = 0, k;
			float space, whole, x;
			wchar_t upper[H3FU_TEXT];

			while (text[n])
				n++;
			while (n > 0 && text[n - 1] == ' ')
				text[--n] = 0;
			while (tail[m])
				m++;
			space = h3_font_measure(font, L" ", 1);
			whole = h3_font_measure(font, text, n) + space + h3_font_measure(font, tail, m);
			x = (float)bounds[1] + 0.5f * ((float)(bounds[3] - bounds[1]) - whole);
			bounds[1] = (short)x;
			bounds[3] = (short)(x + h3_font_measure(font, text, n) + 2.0f);
			text_draw(text, bounds, argb, (name_text->flags & ~FLAG(4)) | FLAG(3) | FLAG(18), name_text->font);
			for (k = 0; k < m; k++)
				upper[k] = (name_text->flags & FLAG(6)) && tail[k] >= 'a' && tail[k] <= 'z' ? (wchar_t)(tail[k] - 'a' + 'A') : tail[k];
			upper[m] = 0;
			bounds[1] = (short)(x + h3_font_measure(font, text, n) + space);
			bounds[3] = (short)(bounds[1] + h3_font_measure(font, tail, m) + 2.0f);
			argb[0] = tail_alpha;
			text_draw(upper, bounds, argb, (name_text->flags & ~FLAG(4)) | FLAG(3) | FLAG(18), name_text->font);
			return;
		}
		text_draw(text, bounds, argb, name_text->flags | FLAG(18), name_text->font);
		return;
	}
	if (visible > view->row_count)
		visible = view->row_count;
	if (view->focus >= visible && visible > 0)
		first = (short)(view->focus - visible + 1);
	for (k = 0; k < visible; k++)
	{
		short row = (short)(first + k), b;
		float top = (float)(list->point[0] + list->row_top[k]), left = (float)(list->point[1] + list->row_left[k]);
		boolean focused = row == view->focus;

		if (row >= view->row_count)
			break;
		for (b = 0; focused && b < list->skin_bitmap_count; b++)
		{
			float bar[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

			bitmap_draw(&list->skin_bitmaps[b], top + (float)list->skin_bitmaps[b].bounds[0], left + (float)list->skin_bitmaps[b].bounds[1], bar, 0.0f);
		}
		{
			unsigned long spent = !focused && !strcmp(view->counts[row], "0") ? FLAG(31) : 0;

			cell_draw_within(name_text, top, left, view->rows[row], focused, spent, list_bar_right(list));
			cell_draw(count_text, top, left, view->counts[row], focused, spent);
			cell_draw(value_text, top, left, view->values[row], focused, spent | FLAG(30));
		}
		if (view->editing && focused && value_text)
		{
			/* (the value being changed: between arrows, as a spinner's) */
			char arrows[48];

			snprintf(arrows, sizeof(arrows), "<   %s   >", view->values[row]);
			cell_draw(value_text, top, left, arrows, TRUE, FLAG(30));
		}
	}
	/* (more rows than shown: the list's arrows, up and down - Halo 3's, from its template) */
	{
		float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

		if (list->arrows[0] && first > 0)
			bitmap_draw(&list->arrow[0], (float)(list->point[0] + list->arrow[0].bounds[0]), (float)(list->point[1] + list->arrow[0].bounds[1]), white, 0.0f);
		if (list->arrows[1] && first + visible < view->row_count)
		{
			/* (its frame 1 is the arrows bitmap's second image, which is not read: the first, the
			up arrow, upside down) */
			struct h3fu_bitmap down = list->arrow[1];
			struct h3fu_texture const *texture = texture_of(down.tag);

			down.flip = texture && down.frame >= texture->frame_count;
			bitmap_draw(&down, (float)(list->point[0] + down.bounds[0]), (float)(list->point[1] + down.bounds[1]), white, 0.0f);
		}
	}
}

static void screen_draw(short which, struct h3_forge_ui_view const *view)
{
	struct h3fu_screen const *screen = &h3fu.screens[which];
	struct h3fu_bitmap const *order[H3FU_MAXIMUM_BITMAPS];
	short count = 0, k;
	char shown[52];

	snprintf(shown, sizeof(shown), "~%s", view->group);
	for (k = 0; k < screen->bitmap_count; k++)
		if (screen->bitmaps[k].group[0] != '~' || (view->group[0] && !strcmp(screen->bitmaps[k].group, shown)))
			order[count++] = &screen->bitmaps[k];
	qsort((void *)order, (size_t)count, sizeof(order[0]), depth_compare);
	for (k = 0; k < count; k++)
	{
		float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

		bitmap_draw(order[k], (float)order[k]->bounds[0], (float)order[k]->bounds[1], white, 0.0f);
	}
	for (k = 0; k < screen->text_count; k++)
	{
		struct h3fu_text const *t = &screen->texts[k];
		wchar_t text[H3FU_TEXT];
		char const *raw = string_raw(screen, t->value);
		float argb[4];

		if (t->group[0] == '~' && (!view->group[0] || strcmp(t->group, shown)))
			continue;
		/* (a text of no size: placed by its animations - the start menu's tab names -, not drawn) */
		if (t->bounds[2] <= t->bounds[0] || t->bounds[3] <= t->bounds[1])
			continue;
		text_color(t, 1.0f, argb);
		/* (texts the game fills: the budget box's item and its description, the properties' help) */
		if (!strcmp(t->value_name, "item"))
		{
			text_draw_ascii(view->item, t->bounds, argb, t->flags, t->font);
			continue;
		}
		if (!strcmp(t->value_name, "description"))
		{
			text_draw_ascii(view->description, t->bounds, argb, t->flags, t->font);
			continue;
		}
		if (!raw || string_has_token(raw))
			continue;
		wide_from_utf8(text, H3FU_TEXT, raw);
		text_draw(text, t->bounds, argb, t->flags, t->font);
	}
	for (k = 0; k < screen->list_count; k++)
	{
		struct h3fu_list const *list = &screen->lists[k];

		if (list->group[0] == '~' && (!view->group[0] || strcmp(list->group, shown)))
			continue;
		/* (the FORGE pane: its sidebar alone - the template's and the pane's are one list -, not its
		spinners (change game type, change teams: other panes of it)) */
		if (which == H3_FORGE_UI_EDITOR)
		{
			short j;

			if (strcmp(list->name, "sidebar"))
				continue;
			for (j = 0; j < k && strcmp(screen->lists[j].name, "sidebar"); j++)
				;
			if (j < k)
				continue;
		}
		list_draw(list, view);
	}
	if (screen->legend_present)
	{
		float argb[4];

		text_color(&screen->legend, 1.0f, argb);
		text_draw(screen->legend_text, screen->legend.bounds, argb, screen->legend.flags, screen->legend.font);
	}
}

/* ---------- public code */

boolean h3_forge_ui_available(void)
{
	h3fu_load();
	return h3fu.loaded;
}

short h3_forge_ui_category_count(void)
{
	h3fu_load();
	return h3fu.category_count;
}

boolean h3_forge_ui_category(short index, char *name, int name_size, char *header, int header_size)
{
	h3fu_load();
	if (index < 0 || index >= h3fu.category_count)
		return FALSE;
	snprintf(name, (size_t)name_size, "%s", h3fu.categories[index].name);
	snprintf(header, (size_t)header_size, "%s", h3fu.categories[index].text);
	return TRUE;
}

boolean h3_forge_ui_editor_item(short index, char *name, int name_size, char *text, int text_size)
{
	h3fu_load();
	if (!h3fu.loaded || index < 0 || index >= h3fu.editor_item_count)
		return FALSE;
	snprintf(name, (size_t)name_size, "%s", h3fu.editor_items[index].name);
	snprintf(text, (size_t)text_size, "%s", h3fu.editor_items[index].text);
	return TRUE;
}

boolean h3_forge_ui_property(short index, char *name, int name_size, char *text, int text_size, char *help, int help_size)
{
	struct h3fu_property const *property;

	h3fu_load();
	if (!h3fu.loaded || index < 0 || index >= h3fu.property_count)
		return FALSE;
	property = &h3fu.properties[index];
	snprintf(name, (size_t)name_size, "%s", property->name);
	snprintf(text, (size_t)text_size, "%s", property->text);
	snprintf(help, (size_t)help_size, "%s", property->help);
	return TRUE;
}

static struct h3fu_property const *property_named(char const *name)
{
	short p;

	h3fu_load();
	for (p = 0; h3fu.loaded && p < h3fu.property_count; p++)
		if (!strcmp(h3fu.properties[p].name, name))
			return &h3fu.properties[p];
	return NULL;
}

boolean h3_forge_ui_property_value(char const *name, long value, char *out, int size)
{
	struct h3fu_property const *property = property_named(name);
	short v;

	if (size > 0)
		out[0] = 0;
	for (v = 0; property && v < property->value_count; v++)
	{
		if (property->values[v] == value && property->value_text[v][0])
		{
			snprintf(out, (size_t)size, "%s", property->value_text[v]);
			return TRUE;
		}
	}
	return FALSE;
}

boolean h3_forge_ui_property_step(char const *name, long value, short step, long *next)
{
	struct h3fu_property const *property = property_named(name);
	short v, at = NONE;

	if (!property || property->real_range || property->value_count <= 0)
		return FALSE;
	/* (a value not in the list: the nearest) */
	for (v = 0; v < property->value_count; v++)
		if (at == NONE || labs(property->values[v] - value) < labs(property->values[at] - value))
			at = v;
	if (property->values[at] == value)
		at = (short)((at + (step < 0 ? property->value_count - 1 : 1)) % property->value_count);
	*next = property->values[at];
	return TRUE;
}

boolean h3_forge_ui_property_range(char const *name, float *minimum, float *maximum)
{
	struct h3fu_property const *property = property_named(name);

	if (!property || !property->real_range)
		return FALSE;
	*minimum = (float)property->values[0];
	*maximum = (float)property->values[1];
	return TRUE;
}

boolean h3_forge_ui_draw(struct h3_forge_ui_view const *view)
{
	float width, height;

	h3fu_load();
	if (!h3fu.loaded || !view || view->screen < 0 || view->screen >= NUMBER_OF_H3_FORGE_UI_SCREENS || !h3fu.screens[view->screen].read)
		return FALSE;
	width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	if (width < 16.0f || height < 16.0f)
		return FALSE;
	h3fu_scale = width / (float)H3FU_FRAME_WIDTH < height / (float)H3FU_FRAME_HEIGHT ? width / (float)H3FU_FRAME_WIDTH : height / (float)H3FU_FRAME_HEIGHT;
	h3fu_left = 0.5f * (width - h3fu_scale * (float)H3FU_FRAME_WIDTH);
	h3fu_top = 0.5f * (height - h3fu_scale * (float)H3FU_FRAME_HEIGHT);
	screen_draw(view->screen, view);
	return TRUE;
}

boolean h3_forge_ui_string(unsigned long id, char *out, int size)
{
	char const *raw;
	wchar_t text[H3FU_TEXT];
	long k;

	if (size > 0)
		out[0] = 0;
	h3fs_load();
	raw = string_raw(NULL, id);
	if (!raw || string_has_token(raw) || !raw[0])
		return FALSE;
	wide_from_utf8(text, H3FU_TEXT, raw);
	for (k = 0; text[k] && k < size - 1; k++)
		out[k] = text[k] < 0x80 ? (char)text[k] : '?';
	out[k] = 0;
	return out[0] != 0;
}

/* (h3_forge_ui_pickup_text) a locale string as wide text, Halo 3's count
token (U+E425) made "%d"; FALSE when it does not fit */
static boolean pickup_wide(char const *raw, wchar_t *out, int size)
{
	wchar_t text[H3FU_TEXT];
	long k, n = 0;

	wide_from_utf8(text, H3FU_TEXT, raw);
	for (k = 0; text[k]; k++)
	{
		if (n + 3 >= size)
			return FALSE;
		if (text[k] == 0xE425)
			out[n++] = L'%', out[n++] = L'd';
		else
			out[n++] = text[k];
	}
	out[n] = 0;
	return n > 0;
}

boolean h3_forge_ui_pickup_text(struct h3_cache *cache, char const *name, wchar_t *one, int one_size, wchar_t *many, int many_size)
{
	struct h3fu_raw raw;
	char display[96], want[128];
	char const *found_one = NULL, *found_many = NULL;
	boolean done = FALSE;
	long i;
	/* (the map's English strings read apart: h3fs is the level's, kept) */
	struct h3fu_string *kept_strings = h3fs.strings;
	long kept_count = h3fs.string_count;
	char *kept_data = h3fs.string_data;
	unsigned long kept_size = h3fs.string_data_size;

	if (one_size > 0)
		one[0] = 0;
	if (many_size > 0)
		many[0] = 0;
	if (!cache || !name || !name[0])
		return FALSE;
	raw.cache = cache;
	raw.owned = FALSE;
	h3fs.strings = NULL;
	h3fs.string_data = NULL;
	h3fs.string_count = 0;
	strings_read(&raw);
	raw_close(&raw);
	/* its display name: the string id named as its tag ("claymore_grenade":
	"Spike Grenade"; the longer of two, "Firebomb Grenade" over "Firebomb") */
	display[0] = 0;
	for (i = 0; i < h3fs.string_count; i++)
	{
		char const *id_name = h3_cache_string(cache, h3fs.strings[i].id);
		char const *text = h3fs.string_data + h3fs.strings[i].offset;

		if (id_name && !strcmp(id_name, name) && !string_has_token(text) && strlen(text) > strlen(display) && strlen(text) < sizeof(display))
			snprintf(display, sizeof(display), "%s", text);
	}
	if (display[0])
	{
		/* its pickup lines as Halo 3 words them ("Picked up a Spike Grenade",
		"Picked up <count> Spike Grenades"), else made in their pattern (the
		firebomb has none) */
		size_t length = strlen(display);

		for (i = 0; i < h3fs.string_count; i++)
		{
			char const *text = h3fs.string_data + h3fs.strings[i].offset;

			if (strncmp(text, "Picked up ", 10))
				continue;
			if (!found_one && (!strncmp(text + 10, "a ", 2) || !strncmp(text + 10, "an ", 3)) &&
				!strcmp(text + 10 + (text[11] == ' ' ? 2 : 3), display))
				found_one = text;
			if (!found_many && !strncmp(text + 10, "\xEE\x90\xA5 ", 4) && !strncmp(text + 14, display, length) &&
				!strcmp(text + 14 + length, "s"))
				found_many = text;
		}
		if (found_one)
			done = pickup_wide(found_one, one, one_size);
		else
		{
			snprintf(want, sizeof(want), "Picked up %s %s", strchr("AEIOU", display[0]) ? "an" : "a", display);
			done = pickup_wide(want, one, one_size);
		}
		if (found_many)
			done = pickup_wide(found_many, many, many_size) && done;
		else
		{
			snprintf(want, sizeof(want), "Picked up \xEE\x90\xA5 %ss", display);
			done = pickup_wide(want, many, many_size) && done;
		}
		platform_log("h3 forge ui: %s's pickup text: \"%s\" (%s), %s", name, display, found_one ? "Halo 3's words" : "made in their pattern",
			found_many ? "its count line Halo 3's" : "its count line made");
	}
	free(h3fs.strings);
	free(h3fs.string_data);
	h3fs.strings = kept_strings;
	h3fs.string_count = kept_count;
	h3fs.string_data = kept_data;
	h3fs.string_data_size = kept_size;
	return done;
}

/* a string's words with its count token (a private-use letter) the count */
static boolean weapon_line_wide(char const *raw, long count, wchar_t *out, int size)
{
	wchar_t text[H3FU_TEXT];
	char number[16];
	long k, d, n = 0;

	wide_from_utf8(text, H3FU_TEXT, raw);
	snprintf(number, sizeof(number), "%ld", count);
	for (k = 0; text[k]; k++)
	{
		if (n + (long)sizeof(number) >= size)
			return FALSE;
		if (text[k] >= 0xE000 && text[k] < 0xF900)
		{
			for (d = 0; number[d]; d++)
				out[n++] = (wchar_t)number[d];
		}
		else
			out[n++] = text[k];
	}
	out[n] = 0;
	return n > 0;
}

static boolean weapon_line_of(char const *weapon, long count, boolean ammunition, wchar_t *out, int size);

boolean h3_forge_ui_weapon_line(char const *weapon, long count, boolean ammunition, wchar_t *out, int size)
{

	if (!weapon || size < 32)
		return FALSE;
	h3fs_load();
	/* (none read from the map itself - MCC's -: those read through its cache) */
	if (!h3fs.weapon_count && h3fs_set == &h3fs_sets[0] && H3FS_PICKUP_SET->weapon_count)
	{
		boolean done;

		h3fs_set = H3FS_PICKUP_SET;
		done = weapon_line_of(weapon, count, ammunition, out, size);
		h3fs_set = &h3fs_sets[0];
		return done;
	}
	return weapon_line_of(weapon, count, ammunition, out, size);
}

/* the name a made weapon's tag has after "h2\\weapons\\h3_" as Halo 3's own tag's last part, where they differ
(h3_weapons.c's collections) */
static char const *weapon_tag_part(char const *weapon)
{
	static struct { char const *made, *h3; } const parts[] =
	{
		{ "carbine", "covenant_carbine" }, { "energy_sword", "energy_blade" }, { "brute_plasma_rifle", "plasma_rifle_red" },
		{ "sentinel_beam", "sentinel_gun" },
	};
	unsigned k;

	for (k = 0; k < sizeof(parts) / sizeof(parts[0]); k++)
	{
		if (!strcmp(weapon, parts[k].made))
			return parts[k].h3;
	}
	return weapon;
}

static unsigned short weapon_picture_of(char const *weapon)
{
	long i;

	for (i = 0; i < h3fs.weapon_count; i++)
	{
		if (!strcmp(h3fs.weapons[i].name, weapon) || !strcmp(h3fs.weapons[i].name, weapon_tag_part(weapon)))
			return h3fs.weapons[i].picture;
	}
	return 0;
}

/* (h3_hud_messages.c) a Halo 3 weapon's picture in its pick up and swap prompts: the character of the HUD's font the
map's own prompt names; weapon as h3_forge_ui_weapon_line's. 0: none read */
unsigned short h3_forge_ui_weapon_picture(char const *weapon)
{
	unsigned short picture;

	if (!weapon)
		return 0;
	h3fs_load();
	if (!h3fs.weapon_count && h3fs_set == &h3fs_sets[0] && H3FS_PICKUP_SET->weapon_count)
	{
		h3fs_set = H3FS_PICKUP_SET;
		picture = weapon_picture_of(weapon);
		h3fs_set = &h3fs_sets[0];
		return picture;
	}
	return weapon_picture_of(weapon);
}

/* (h3_forge_ui_weapon_line) the line from h3fs' strings */
static boolean weapon_line_of(char const *weapon, long count, boolean ammunition, wchar_t *out, int size)
{
	char const *line = NULL, *name, *found = NULL;
	long i;

	for (i = 0; i < h3fs.weapon_count && !line; i++)
	{
		if (!strcmp(h3fs.weapons[i].name, weapon) || !strcmp(h3fs.weapons[i].name, weapon_tag_part(weapon)))
			line = string_raw(NULL, h3fs.weapons[i].picked_up);
	}
	if (!line)
		return FALSE;
	if (!ammunition)
		return weapon_line_wide(line, count, out, size);
	/* (its rounds' lines, one and several, name it at their end: "Picked up
	<count> shells for Shotgun", after the article of its own line) */
	name = line + 10;
	name += !strncmp(name, "a ", 2) ? 2 : !strncmp(name, "an ", 3) ? 3 : !strncmp(name, "the ", 4) ? 4 : 0;
	for (i = 0; i < h3fs.string_count; i++)
	{
		char const *text = h3fs.string_data + h3fs.strings[i].offset;
		size_t length = strlen(text), tail = strlen(name);

		if (length <= tail + 15 || strncmp(text, "Picked up ", 10) || (unsigned char)text[10] < 0xE0 || strcmp(text + length - tail, name) ||
			strncmp(text + length - tail - 5, " for ", 5))
			continue;
		/* (the shorter is the one round's) */
		if (!found || (count == 1) == (length < strlen(found)))
			found = text;
	}
	return found && weapon_line_wide(found, count, out, size);
}

boolean h3_forge_ui_hints_draw(wchar_t const *line)
{
	struct h3fu_screen const *screen;
	float width, height, argb[4];
	short bounds[4];

	h3fu_load();
	if (!h3fu.loaded || !line || !line[0])
		return FALSE;
	screen = &h3fu.screens[H3_FORGE_UI_CREATE];
	width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	if (width < 16.0f || height < 16.0f || !screen->legend_read)
		return FALSE;
	h3fu_scale = width / (float)H3FU_FRAME_WIDTH < height / (float)H3FU_FRAME_HEIGHT ? width / (float)H3FU_FRAME_WIDTH : height / (float)H3FU_FRAME_HEIGHT;
	h3fu_left = 0.5f * (width - h3fu_scale * (float)H3FU_FRAME_WIDTH);
	h3fu_top = 0.5f * (height - h3fu_scale * (float)H3FU_FRAME_HEIGHT);
	/* (the creation menu's legend's font and colour - " Place   Done   Summary" -, one line
	centred in the frame's bottom band, nearly its width - the keyboard's key names are long -, over its shadow) */
	bounds[0] = (short)(H3FU_FRAME_HEIGHT - 66);
	bounds[1] = 16;
	bounds[2] = (short)(H3FU_FRAME_HEIGHT - 36);
	bounds[3] = (short)(H3FU_FRAME_WIDTH - 16);
	text_color(&screen->legend, 1.0f, argb);
	text_draw(line, bounds, argb, (screen->legend.flags & ~(FLAG(3) | FLAG(4) | FLAG(6) | FLAG(16))) | FLAG(18), screen->legend.font);
	return TRUE;
}

/* the level's map's English string that is text (case aside), or - text ending in "..." -
that starts with it, as stored (tokens left in) */
boolean h3_forge_ui_words(char const *text, char *out, int size)
{
	size_t length = text ? strlen(text) : 0;
	boolean prefix = length > 3 && !strcmp(text + length - 3, "...");
	long i;

	if (size > 0)
		out[0] = 0;
	h3fs_load();
	if (!length || !h3fs.strings)
		return FALSE;
	if (prefix)
		length -= 3;
	for (i = 0; i < h3fs.string_count; i++)
	{
		char const *raw = h3fs.string_data + h3fs.strings[i].offset;

		if (prefix ? !strncasecmp(raw, text, length) : !strcasecmp(raw, text))
		{
			snprintf(out, (size_t)size, "%s", raw);
			return TRUE;
		}
	}
	return FALSE;
}

/* the save-as name screen in Halo 3's words: the budget screen's panel (its bitmaps), its
item text's place the title ("MAP VARIANT NAME"), its description's the line ("Enter a name for your map
variant."), the name typed in a focus bar under them, and a legend of Halo 3's glyphs */
boolean h3_forge_ui_name_draw(char const *title, char const *description, char const *name, boolean caret)
{
	return h3_forge_ui_keyboard_draw(title, description, name, caret, NULL);
}

/* the name screen, and under the name an on-screen keyboard (keyboard, NULL none): a grid
of keys in the panel's width, the focused one on the focus bar's colour, the legend the keyboard's
buttons. Not Halo 3's own (its keyboard is the Xbox 360's system one, not on the disc): its look is
this screen's (the panel, the bar, the font) */
boolean h3_forge_ui_keyboard_draw(char const *title, char const *description, char const *name, boolean caret,
	struct h3_forge_ui_keyboard const *keyboard)
{
	struct h3fu_screen const *screen;
	struct h3fu_text const *item = NULL, *line = NULL;
	float width, height, argb[4], bar[4] = { 0.55f, 0.79f, 0.55f, 0.12f };
	short bounds[4], k;
	char shown[96];
	wchar_t legend[64];

	h3fu_load();
	if (!h3fu.loaded || !h3fu.screens[H3_FORGE_UI_BUDGET].read)
		return FALSE;
	screen = &h3fu.screens[H3_FORGE_UI_BUDGET];
	width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	if (width < 16.0f || height < 16.0f)
		return FALSE;
	h3fu_scale = width / (float)H3FU_FRAME_WIDTH < height / (float)H3FU_FRAME_HEIGHT ? width / (float)H3FU_FRAME_WIDTH : height / (float)H3FU_FRAME_HEIGHT;
	h3fu_left = 0.5f * (width - h3fu_scale * (float)H3FU_FRAME_WIDTH);
	h3fu_top = 0.5f * (height - h3fu_scale * (float)H3FU_FRAME_HEIGHT);
	for (k = 0; k < screen->bitmap_count; k++)
	{
		float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

		if (screen->bitmaps[k].group[0] != '~')
			bitmap_draw(&screen->bitmaps[k], (float)screen->bitmaps[k].bounds[0], (float)screen->bitmaps[k].bounds[1], white, 0.0f);
	}
	for (k = 0; k < screen->text_count; k++)
	{
		if (!strcmp(screen->texts[k].value_name, "item"))
			item = &screen->texts[k];
		else if (!strcmp(screen->texts[k].value_name, "description"))
			line = &screen->texts[k];
	}
	if (!item || !line)
		return FALSE;
	text_color(item, 1.0f, argb);
	text_draw_ascii(title, item->bounds, argb, item->flags, item->font);
	text_color(line, 1.0f, argb);
	text_draw_ascii(description, line->bounds, argb, line->flags, line->font);
	/* (the name: a focus bar where the list's first row is, the name on it) */
	bounds[0] = (short)(line->bounds[0] + 150);
	bounds[1] = line->bounds[1];
	bounds[2] = (short)(bounds[0] + 28);
	bounds[3] = line->bounds[3];
	rectangle_draw((float)bounds[0] - 2.0f, (float)bounds[1] - 6.0f, (float)bounds[2] + 2.0f, (float)bounds[3] + 6.0f, bar);
	snprintf(shown, sizeof(shown), "%s%s", name, caret ? "_" : "");
	text_color(item, 1.0f, argb);
	text_draw_ascii(shown, bounds, argb, (item->flags & ~(FLAG(4) | FLAG(6))) | FLAG(3) | FLAG(18), item->font);
	if (keyboard)
	{
		/* (the keys: rows under the name, as wide as the name's bar) */
		float key_width = (float)(bounds[3] - bounds[1]) / (float)H3_FORGE_UI_KEY_COLUMNS, key_height = 30.0f;
		float grid_top = (float)bounds[2] + 22.0f;
		float plain[4] = { 0.35f, 0.30f, 0.33f, 0.38f }, edge[4] = { 0.5f, 0.55f, 0.62f, 0.70f };
		short r, c;

		for (r = 0; r < keyboard->row_count && r < H3_FORGE_UI_KEY_ROWS; r++)
		{
			float left = (float)bounds[1];

			for (c = 0; c < H3_FORGE_UI_KEY_COLUMNS; c = (short)(c + (keyboard->span[r][c] ? keyboard->span[r][c] : 1)))
			{
				float span = (float)(keyboard->span[r][c] ? keyboard->span[r][c] : 1);
				float top = grid_top + (float)r * (key_height + 4.0f), right = left + span * key_width;
				boolean focused = r == keyboard->focus_row && c == keyboard->focus_column;
				short key_bounds[4];

				if (!keyboard->keys[r][c][0])
				{
					left = right;
					continue;
				}
				rectangle_draw(top - 1.0f, left + 1.0f, top + key_height + 1.0f, right - 1.0f, focused ? bar : edge);
				rectangle_draw(top, left + 2.0f, top + key_height, right - 2.0f, focused ? bar : plain);
				key_bounds[0] = (short)(top + 3.0f);
				key_bounds[1] = (short)left;
				key_bounds[2] = (short)(top + key_height);
				key_bounds[3] = (short)right;
				text_color(item, 1.0f, argb);
				text_draw_ascii(keyboard->keys[r][c], key_bounds, argb, (item->flags & ~(FLAG(3) | FLAG(4) | FLAG(6))) | FLAG(18), item->font);
				left = right;
			}
		}
	}
	if (screen->legend_present)
	{
		/* (A and B as Halo 3's glyphs, U+E100 and U+E101; the keyboard's: A, X, Y, B, Start - U+E100,
		E102, E103, E101, E10C) */
		static wchar_t const glyphs[5] = { 0xE100, 0xE102, 0xE103, 0xE101, 0xE10C };
		short n = 0, k;

		if (!keyboard)
		{
			static char const words[] = "A Done   B Cancel";

			for (n = 0; words[n] && n < (short)NUMBEROF(legend) - 1; n++)
				legend[n] = (wchar_t)(n == 0 ? 0xE100 : n == 9 ? 0xE101 : (unsigned char)words[n]);
		}
		else
		{
			for (k = 0; k < 5; k++)
			{
				char const *w = keyboard->legend[k];

				if (!w[0] || n + 4 + (short)strlen(w) >= (short)NUMBEROF(legend) - 1)
					continue;
				if (n)
					legend[n++] = ' ', legend[n++] = ' ';
				legend[n++] = glyphs[k];
				legend[n++] = ' ';
				for (; *w; w++)
					legend[n++] = (wchar_t)(unsigned char)*w;
			}
		}
		legend[n] = 0;
		text_color(&screen->legend, 1.0f, argb);
		text_draw(legend, screen->legend.bounds, argb, screen->legend.flags, screen->legend.font);
	}
	return TRUE;
}

#include "h3_pause_ui.inc"
#include "h3_report_ui.inc"
#include "h3_theater_ui.inc"

#endif
