/* The motion sensor's moving rule here is checked against Kirk's Halo 2
decompilation (Halo 2: kirklandsig/halo2-decompiled, src/ paths; credit KirkLazarus
and contributors) and matches it: menus_and_screens/hud/radar_blips.cpp:228
motion_sensor_object_moving @0x1a1d55 (vertical speed x0.33, a player's unit
at 1.05 x the globals' crouched forward speed, others the HUD's minimum;
radar_blips.cpp:52-53). The other rules listed here are not yet checked
against it; each is kept as it is until it is, or until it is observed -
the real game (MCC, or the H2EK's tag test run as a program) against this
port on the retail maps.
  - the score display: the charge meter ("player is arming bomb": the
        bomb's arming or a territory's taking) and the Territories bars,
        each in its holder's (else contender's) team colour, filled to its
        fraction. Observe: MCC Territories frames while a territory is taken
        and held (the bars' spacing is the image's own width here,
        unobserved).
  - a score bar's fill: the owner's score over the score to win, or over
        the higher score when there is none. Observe: MCC Slayer frames with
        and without a score limit.
  - time and timed scores written m:ss, " :ss" under a minute. Observe:
        MCC King and Oddball HUD frames under and over a minute.
  - the motion sensor shows a player's unit moving faster than 1.05 x
        the globals' sneak forward speed (a crouched walk does not show);
        others by the HUD globals' minimum. Observe: a crouch-walking and a
        walking player on another player's motion sensor in MCC.
  - the rows' colours: a free for all's each player's armour primary, a
        team game's the multiplayer globals' team colours; the leader's row
        on top, a tie keeps the player's own on top. Observe: MCC
        free-for-all and team frames, a tied score. */

/*
H2_HUD.C

Halo 2's HUD drawn on a Halo 2 level (h2_hud.h): its widgets, as the
level's HUD file has them (h2_hud_make.c), drawn with this engine's HUD
drawing (hud_draw.c: the HUD's 640x480 placement, its corners and scale) in
place of this engine's unit and weapon HUD: the grenades (top left), the
weapon's panel, ammunition meter and count (top right), the shield meter
over the motion sensor (bottom left; this engine's blips on it), the
reticle and scope. A widget is drawn when Halo 2's "draw if" flags hold of
the player's state and its "don't draw if" flags do not; its shader's kind
decides how (a meter filled by its input, the scope's mask stretched over
the screen in four mirrored quarters, dim, red).
*/

#include "cseries.h"
#include "h3_forge_ui.h"
#include "h2_hud.h"
#include "h2_medals.h"
#include "render_epoch.h"
#include "h2_emblem.h"
#include "h2_player_models.h"
#include "h2_level.h"
#include "h2_font.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "game/aim_assist.h"
#include "game/game_allegiance.h"
#include "interface/hud_definitions.h"
#include "interface/interface.h"
#include "interface/hud_draw.h"
#include "interface/motion_sensor.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "shaders/shader_definitions.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "render/render.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/dual_wield.h"
#include "bitmaps/bitmap_group.h"
#include "text/draw_string.h"
#include "memory/data.h"
#include "render/render_cameras_internal.h"
#include "h2_projectiles.h"
#include "h2_territories.h"
#include "h2_assault.h"
#include "h2_cache.h"
#include "h2_build_heap.h"
#include "cutscene/cinematics.h"
#include "interface/hud_messaging.h"
#include "h2_font.h"
#include "h2_rules.h"
#include "h2_heap.h"
#include "../host_rules.h"
#include "../late_join.h"

#include <math.h>
#include <wchar.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* (perf/cairo-30fps-2) the HUD's settings and log switches read once until
the settings change ("@set", the settings panel: halo_settings_generation),
not each frame and widget - getenv walks the whole environment (HALO_HUD_GETENV=0:
every time, as before) */
extern volatile unsigned long halo_settings_generation;

static char const *h2_hud_getenv(char const *name)
{
	static struct
	{
		char const *name;
		char const *value;
		unsigned long generation;
	} kept[48];
	static int count, on = -1;
	int k;

	if (on < 0)
		on = !(getenv("HALO_HUD_GETENV") && atoi(getenv("HALO_HUD_GETENV")) == 0);
	if (!on)
		return getenv(name);
	for (k = 0; k < count; k++)
	{
		if (kept[k].name == name)
		{
			if (kept[k].generation != halo_settings_generation)
			{
				kept[k].value = getenv(name);
				kept[k].generation = halo_settings_generation;
			}
			return kept[k].value;
		}
	}
	if (count < (int)(sizeof(kept) / sizeof(kept[0])))
	{
		kept[count].name = name;
		kept[count].value = getenv(name);
		kept[count].generation = halo_settings_generation;
		return kept[count++].value;
	}
	return getenv(name);
}
#define getenv(name) h2_hud_getenv(name)

/* (the scopes and the zoom - its
levels' views, timing, aim point; HALO_H2_HUD1=0 leaves all of it as before) */
boolean h2_hud1_enabled(void)
{
	char const *value = h2_hud_getenv("HALO_H2_HUD1");

	return !(value && *value && atoi(value) == 0);
}

/* while a zoomed weapon's scope is drawn: the middle's widgets laid out in Halo 2's own 640x480
HUD - a unit of the HUD file h2_hud1_scope_unit pixels, a 4:3 frame the view's height, centred. Not stretched
across a wider view: Halo 2 draws a widget's image the same number of pixels wide and high (new_hud_draw_bitmap_widget,
its axes (1, 0) and (0, 1), no term for the screen's shape), so the scope stays round at any window shape, as on a
4:3 screen and in MCC (#4349). 0: not (the classic HUD's own layout) */
static real h2_hud1_scope_unit;
/* the update after a zoom's press, before its scope: the motion tracker and its shield already gone */
static boolean h2_hud1_tracker_hidden;

/* (perf/cairo-30fps-2) floor of a screen coordinate: below 2^23 a float
at or above 0 is floored by truncation (and is an integer from there on), the
same value as the library's floor, without its call (NaN and the negative
ones: the library's) */
static __inline real h2_hud_floor(real value)
{
	return value >= 0.0f && value < 8388608.0f ? (real)(long)value : (real)floor(value);
}

/* (the textures a level's HUD makes at most: Relic's 25 HUDs come to 257
images, 06b's and 07b's more - every HUD's images and the white texel -; at
256 the last was refused and the whole HUD with it, the Halo 1 HUD drawn on a
Halo 2 map, insider.6) */
enum { H2_HUD_LOADED_MAXIMUM = 512 };

/* ---------- constants */

enum
{
	H2_HUD_MESSAGE_TOP = 162,
	H2_HUD_MAXIMUM_HUDS = 32,
	H2_HUD_MAXIMUM_WIDGETS = 640,
	/* (a text's digits: this engine's HUD digits) */
	H2_HUD_TEXT_DIGITS = 3,
};

/* ---------- structures */

struct h2_hud_widget
{
	struct h2_hud_file_widget file;
	long bitmap_tag;            /* the image's bitmap tag (NONE: none) */
	long bitmap_fg_tag;         /* (a panel's) its foreground image's */
	long bitmap_alt_tag, bitmap_alt_fg_tag;   /* (the Elite's image of it, and its foreground) */
};

struct h2_hud_loaded
{
	char owner[64];
	long owner_tag;             /* (a weapon's) its tag (NONE: the unit's) */
	short low_clip, low_total;
	long first, count;          /* its widgets */
};

/* (this engine's, hud_nav_points.c's: a number element of a HUD) */
struct h2_hud_number_element
{
	struct hud_placement_definition placement;
	struct hud_color_definition colors;
	byte digits;
	byte number_flags;
	byte fractional_digits;
	byte pad;
	long unused[3];
};

/* ---------- globals */

static struct
{
	char level[64];             /* the level loaded ("" none tried) */
	long scenario_index;
	boolean loaded;
	/* (the HUD globals' motion sensor: 0 none read) */
	float motion_range, motion_minimum_speed;
	long hud_count;
	struct h2_hud_loaded huds[H2_HUD_MAXIMUM_HUDS];
	long widget_count;
	struct h2_hud_widget widgets[H2_HUD_MAXIMUM_WIDGETS];
	/* the waypoint arrows (the nav points' looks) and their images' tags */
	short waypoint_count;
	struct h2_hud_file_waypoint waypoints[H2_HUD_MAXIMUM_WAYPOINTS];
	long waypoint_tags[H2_HUD_MAXIMUM_WAYPOINTS][H2_HUD_WAYPOINT_IMAGES];
	/* the meters' rounds (h2_hud_file_cell) */
	long cell_count;
	struct h2_hud_file_cell cells[H2_HUD_MAXIMUM_CELLS];
	/* the postgame strings (h2_hud_file_word) */
	long word_count;
	struct h2_hud_file_word words[H2_HUD_MAXIMUM_WORDS];
} h2_hud;

void platform_log(char const *format, ...);
unsigned long long vita_host_time_us(void);
void platform_heap_usage(unsigned long *in_use, unsigned long *capacity);
void platform_memory_log(const char *when, const char *map_name);
void platform_contiguous_side_begin(void);
void platform_contiguous_side_end(void);

/* ---------- private code */

/* ---------- the HUD's images made at load (HALO_H2_HUD_AT_LOAD, h2_hud_make_loaded) */

/* an image's stand-in tag: a salt no tag has (the menu's is 0x7FFF0000) and its place in the table */
#define H2_HUD_LOADED_TAG 0x7FFE0000L

static struct
{
	long count;
	char paths[H2_HUD_LOADED_MAXIMUM][256];
	struct bitmap_data *bitmaps[H2_HUD_LOADED_MAXIMUM];
	unsigned long bytes;   /* (their pixels', DXT5) */
} h2_hud_loaded;
/* (h2_hud_tag's memo: bumped as the table above changes) */
static unsigned long h2_hud_loaded_serial = 1;

/* (the textures made for a level let go with it: the next level's are made afresh) */
static void h2_hud_loaded_discard(void)
{
	long k;

	for (k = 0; k < h2_hud_loaded.count; k++)
	{
		if (h2_hud_loaded.bitmaps[k])
		{
			rasterizer_bitmap_delete(h2_hud_loaded.bitmaps[k]);
			free(h2_hud_loaded.bitmaps[k]);
			h2_hud_loaded.bitmaps[k] = NULL;
		}
	}
	h2_hud_loaded.count = 0;
	h2_hud_loaded.bytes = 0;
	h2_hud_loaded_serial++;
}

/* (cache_files.c, as a map's tags go) the level's HUD textures let go with
it, not held until the next Halo 2 level's HUD is made: their user RAM (the
side blocks) the next level's make's (an insider.5 tester's Vita: Turf's
held into Zanzibar's make, which ran the system out of user RAM) */
static void h2_hud_pictures_let_go(void);

void h2_hud_map_unloaded(void)
{
	h2_hud_pictures_let_go();
	h2_font_atlases_let_go();
	if (h2_hud_loaded.count)
		platform_log("h2 hud: %ld textures (%lu KB) let go with the map", h2_hud_loaded.count, h2_hud_loaded.bytes / 1024);
	h2_hud_loaded_discard();
}

/* the widgets made at load read (the HUD file's bytes, h2_hud.h's structures one after another) */
struct h2_hud_reader
{
	unsigned char const *data;
	unsigned long size, at;
};

static boolean h2_hud_read(struct h2_hud_reader *reader, void *out, unsigned long count)
{
	if (reader->at + count > reader->size)
		return FALSE;
	memcpy(out, reader->data + reader->at, count);
	reader->at += count;
	return TRUE;
}

/* (perf/vita-draw-cost) h2_hud_tag's answers kept: the made-at-load
images' table (256-byte paths, each compare a cache line of its own) and the
tags are the same until an image is made or let go, or the map changes; the
HUD asks for its white texel's tag every string and widget. The made-at-load
table's changes bump h2_hud_loaded_serial. HALO_HUD_TAG_MEMO=0 off (@set). */
static long h2_hud_tag_lookup(char const *name)
{
	long k;

	for (k = 0; k < h2_hud_loaded.count; k++)
	{
		if (!strcmp(h2_hud_loaded.paths[k], name))
			return H2_HUD_LOADED_TAG + k;
	}
	return tag_loaded('bitm', name);
}

/* a HUD image's tag: the made-at-load one named so, else the level's */
static long h2_hud_tag(char const *name)
{
	extern unsigned long halo_map_generation;
	enum { H2_HUD_TAG_MEMO = 8, H2_HUD_TAG_MEMO_NAME = 96 };
	static struct { char name[H2_HUD_TAG_MEMO_NAME]; unsigned long serial, generation; long tag; } memo[H2_HUD_TAG_MEMO];
	static unsigned long memo_next;
	char const *setting = HALO_ENV_ONCE("HALO_HUD_TAG_MEMO");
	unsigned long k;
	long tag;

	if ((setting && atoi(setting) == 0) || strlen(name) >= H2_HUD_TAG_MEMO_NAME || halo_epoch_on_mutator())
		return h2_hud_tag_lookup(name);
	for (k = 0; k < H2_HUD_TAG_MEMO; k++)
	{
		if (memo[k].serial == h2_hud_loaded_serial && memo[k].generation == halo_map_generation && !strcmp(memo[k].name, name))
		{
			if (atoi(setting ? setting : "1") == 2)
			{
				/* (the check: the lookup made too) */
				static unsigned long checked, differed;

				if (h2_hud_tag_lookup(name) != memo[k].tag)
					differed++;
				if (!(++checked & 0x3fff))
					platform_log("h2 hud: tag memo checked %lu, %lu different", checked, differed);
			}
			return memo[k].tag;
		}
	}
	tag = h2_hud_tag_lookup(name);
	k = memo_next++ % H2_HUD_TAG_MEMO;
	strcpy(memo[k].name, name);
	memo[k].serial = h2_hud_loaded_serial;
	memo[k].generation = halo_map_generation;
	memo[k].tag = tag;
	return tag;
}

/* a HUD image's bitmap: a made-at-load one's, else the tag's first */
static struct bitmap_data *h2_hud_bitmap(long tag)
{
	if (tag >= H2_HUD_LOADED_TAG && tag < H2_HUD_LOADED_TAG + h2_hud_loaded.count)
		return h2_hud_loaded.bitmaps[tag - H2_HUD_LOADED_TAG];
	return tag == NONE ? NULL : bitmap_group_get_bitmap_from_sequence(tag, 0, 0);
}

/* (h2_hud_make_loaded) one image made a texture, as it is made: DXT5, its
memory the side blocks' (xbox_memory.c: user RAM on the Vita, outside the
memory window and the C heap; the window on the PC tiers) */
static boolean h2_hud_loaded_texture(void *context, char const *path, unsigned short width, unsigned short height,
	unsigned char const *pixels, unsigned long size)
{
	struct bitmap_data *bitmap;
	boolean made;

	(void)context;
	/* (malloc'd: cseries.h's free takes what its malloc gives, not calloc's) */
	if (h2_hud_loaded.count >= H2_HUD_LOADED_MAXIMUM || !(bitmap = malloc(sizeof(*bitmap))))
		return FALSE;
	memset(bitmap, 0, sizeof(*bitmap));
	bitmap->signature = BITMAP_GROUP_TAG;
	bitmap->width = (short)width;
	bitmap->height = (short)height;
	bitmap->depth = 1;
	bitmap->type = 0;
	bitmap->format = 16;
	bitmap->flags = FLAG(0) | FLAG(1);   /* (power of two, compressed) */
	bitmap->tag_index = NONE;
	bitmap->cache_block_index = NONE;
	bitmap->base_address = H2_XA(pixels);
	platform_contiguous_side_begin();
	made = rasterizer_bitmap_new(bitmap) && bitmap->hardware_format;
	if (made)
		rasterizer_bitmap_changed(bitmap);
	platform_contiguous_side_end();
	bitmap->base_address = XBOX_NULL;
	if (!made)
	{
		free(bitmap);
		return FALSE;
	}
	snprintf(h2_hud_loaded.paths[h2_hud_loaded.count], 256, "%s", path);
	h2_hud_loaded.bitmaps[h2_hud_loaded.count++] = bitmap;
	h2_hud_loaded_serial++;
	h2_hud_loaded.bytes += size;
	return TRUE;
}

/* (h2_menu.c's postgame report) the white texel's bitmap of the level's
HUD: made at load, or the level's own; NULL none */
struct bitmap_data *h2_hud_white_bitmap(void)
{
	return h2_hud_bitmap(h2_hud_tag("h2\\hud\\white"));
}

/* the level's HUD made from its MCC map, in memory: its widgets (the HUD
file's bytes, the caller's to read and h2_hud_loaded_free) and its images
made textures as they are made (FALSE: the level's own file and bitmaps are
used). The make's own memory is the builder's heap (user RAM, not the C
heap: h2_build_heap.h) - the caller ends it (*heap TRUE) once the widgets
are read and let go */
static boolean h2_hud_make_at_load(char const *level, unsigned char **widgets, unsigned long *widgets_size, boolean *heap)
{
	long count;
	unsigned long long started = vita_host_time_us();
	unsigned long heap_before, heap_after, capacity;

	*widgets = NULL;
	*widgets_size = 0;
	*heap = FALSE;
	h2_hud_loaded_discard();
	platform_heap_usage(&heap_before, &capacity);
	if (!h2_build_heap_active())
	{
		h2_build_heap_begin();
		*heap = TRUE;
	}
	if (!h2_hud_make_loaded(level, widgets, widgets_size, h2_hud_loaded_texture, NULL, &count))
	{
		platform_log("h2 hud: %s: not made at load: the level's own HUD file and bitmaps are used", level);
		h2_hud_loaded_discard();
		h2_hud_loaded_free(*widgets);
		*widgets = NULL;
		*widgets_size = 0;
		if (*heap)
			h2_build_heap_end();
		*heap = FALSE;
		return FALSE;
	}
	platform_heap_usage(&heap_after, &capacity);
	platform_log("h2 hud: %ld images made textures (%lu KB) and %lu bytes of widgets made at load from the MCC map in %.0f ms (no file; "
		"C heap %+ld KB)", count, h2_hud_loaded.bytes / 1024, *widgets_size, (vita_host_time_us() - started) / 1000.0,
		((long)heap_after - (long)heap_before) / 1024);
	return TRUE;
}

/* the level's HUD file read (once a level) */
static void h2_hud_load(void)
{
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	struct h2_hud_reader reader;
	unsigned char *widgets = NULL;
	unsigned long widgets_size = 0;
	boolean heap = FALSE;
	struct h2_hud_file_header header;
	long h;

	if (!scenario || strncmp(scenario, "h2\\", 3))
	{
		h2_hud.loaded = FALSE;
		h2_hud.level[0] = 0;
		return;
	}
	if (h2_hud.scenario_index == global_scenario_index && !strcmp(h2_hud.level, scenario + 3))
		return;
	h2_hud.scenario_index = global_scenario_index;
	snprintf(h2_hud.level, sizeof(h2_hud.level), "%s", scenario + 3);
	h2_hud.loaded = FALSE;
	h2_hud.hud_count = 0;
	h2_hud.widget_count = 0;
	h2_hud.motion_range = h2_hud.motion_minimum_speed = 0.0f;
	h2_hud.waypoint_count = 0;
	h2_hud.cell_count = 0;
	h2_hud.word_count = 0;
	memset(&reader, 0, sizeof(reader));
	/* (made from the MCC map now, in memory: no HUD file, the level builder's, any more) */
	if (h2_hud_make_at_load(h2_hud.level, &widgets, &widgets_size, &heap))
	{
		reader.data = widgets;
		reader.size = widgets_size;
		/* (a test: HALO_H2_HUD_WIDGETS_DUMP=path writes the widgets made, to compare with the level's .h2hud) */
		if (getenv("HALO_H2_HUD_WIDGETS_DUMP"))
		{
			FILE *dump = fopen(getenv("HALO_H2_HUD_WIDGETS_DUMP"), "wb");

			if (dump)
			{
				fwrite(widgets, 1, (size_t)widgets_size, dump);
				fclose(dump);
			}
		}
	}
	else
	{
		platform_log("h2 hud: %s: its HUD could not be made from the map: no HUD", h2_hud.level);
		h2_hud_loaded_discard();
		return;
	}
	if (!h2_hud_read(&reader, &header, sizeof(header)) || header.signature != H2_HUD_FILE_SIGNATURE ||
		header.version != H2_HUD_FILE_VERSION || header.hud_count < 1 || header.hud_count > H2_HUD_MAXIMUM_HUDS)
	{
		h2_hud_loaded_free(widgets);
		if (heap)
			h2_build_heap_end();
		h2_hud_loaded_discard();
		return;
	}
	h2_hud.motion_range = header.motion_sensor_range;
	h2_hud.motion_minimum_speed = header.motion_sensor_minimum_speed;
	for (h = 0; h < header.hud_count; h++)
	{
		struct h2_hud_file_hud hud;
		struct h2_hud_loaded *loaded = &h2_hud.huds[h2_hud.hud_count];
		long w;

		if (!h2_hud_read(&reader, &hud, sizeof(hud)) || hud.widget_count < 0 ||
			h2_hud.widget_count + hud.widget_count > H2_HUD_MAXIMUM_WIDGETS)
		{
			break;
		}
		hud.owner[sizeof(hud.owner) - 1] = 0;
		snprintf(loaded->owner, sizeof(loaded->owner), "%s", hud.owner);
		loaded->owner_tag = hud.owner[0] && strncmp(hud.owner, "unit:", 5) ? tag_loaded('weap', hud.owner) : NONE;
		loaded->low_clip = hud.low_clip;
		loaded->low_total = hud.low_total;
		loaded->first = h2_hud.widget_count;
		loaded->count = 0;
		for (w = 0; w < hud.widget_count; w++)
		{
			struct h2_hud_widget *widget = &h2_hud.widgets[h2_hud.widget_count];

			if (!h2_hud_read(&reader, &widget->file, sizeof(widget->file)))
				break;
			widget->file.bitmap[sizeof(widget->file.bitmap) - 1] = 0;
			widget->file.bitmap_fg[sizeof(widget->file.bitmap_fg) - 1] = 0;
			widget->bitmap_tag = widget->file.bitmap[0] ? h2_hud_tag(widget->file.bitmap) : NONE;
			widget->bitmap_fg_tag = widget->file.bitmap_fg[0] ? h2_hud_tag(widget->file.bitmap_fg) : NONE;
			widget->file.bitmap_alt[sizeof(widget->file.bitmap_alt) - 1] = 0;
			widget->file.bitmap_alt_fg[sizeof(widget->file.bitmap_alt_fg) - 1] = 0;
			widget->bitmap_alt_tag = widget->file.bitmap_alt[0] ? h2_hud_tag(widget->file.bitmap_alt) : NONE;
			widget->bitmap_alt_fg_tag = widget->file.bitmap_alt_fg[0] ? h2_hud_tag(widget->file.bitmap_alt_fg) : NONE;
			if (getenv("HALO_H2_HUD_LOG") && widget->file.bitmap[0] && widget->bitmap_tag == NONE)
				platform_log("h2 hud: %s %s: image %s is not in the level", hud.owner, widget->file.name, widget->file.bitmap);
			h2_hud.widget_count++;
			loaded->count++;
		}
		h2_hud.hud_count++;
	}
	/* the waypoint arrows */
	if (h2_hud.hud_count == header.hud_count)
	{
		for (h = 0; h < header.waypoint_count && h < H2_HUD_MAXIMUM_WAYPOINTS; h++)
		{
			struct h2_hud_file_waypoint *waypoint = &h2_hud.waypoints[h];
			short k;

			if (!h2_hud_read(&reader, waypoint, sizeof(*waypoint)))
				break;
			waypoint->name[sizeof(waypoint->name) - 1] = 0;
			for (k = 0; k < H2_HUD_WAYPOINT_IMAGES; k++)
			{
				waypoint->bitmap[k][sizeof(waypoint->bitmap[k]) - 1] = 0;
				h2_hud.waypoint_tags[h][k] = waypoint->bitmap[k][0] ? h2_hud_tag(waypoint->bitmap[k]) : NONE;
			}
			h2_hud.waypoint_count++;
		}
		/* the meters' rounds (after every waypoint arrow of the file) */
		if (h2_hud.waypoint_count == header.waypoint_count && header.cell_count > 0 && header.cell_count <= H2_HUD_MAXIMUM_CELLS &&
			h2_hud_read(&reader, h2_hud.cells, sizeof(h2_hud.cells[0]) * (unsigned long)header.cell_count))
		{
			h2_hud.cell_count = header.cell_count;
		}
		/* the postgame strings (after the cells) */
		if (h2_hud.cell_count == header.cell_count && header.word_count > 0 && header.word_count <= H2_HUD_MAXIMUM_WORDS &&
			h2_hud_read(&reader, h2_hud.words, sizeof(h2_hud.words[0]) * (unsigned long)header.word_count))
		{
			h2_hud.word_count = header.word_count;
			for (h = 0; h < h2_hud.word_count; h++)
			{
				h2_hud.words[h].id[sizeof(h2_hud.words[h].id) - 1] = 0;
				h2_hud.words[h].text[sizeof(h2_hud.words[h].text) - 1] = 0;
			}
		}
	}
	/* (a widget's rounds within the file's) */
	for (h = 0; h < h2_hud.widget_count; h++)
	{
		struct h2_hud_file_widget *f = &h2_hud.widgets[h].file;

		if (f->cell_count && (f->cell_first < 0 || f->cell_first + f->cell_count > h2_hud.cell_count))
			f->cell_count = 0;
	}
	h2_hud_loaded_free(widgets);
	if (heap)
		h2_build_heap_end();
	h2_hud.loaded = h2_hud.hud_count > 0;
	platform_log("h2 hud: %s: %ld HUDs, %ld widgets, %d waypoint arrows (%s)", h2_hud.level, h2_hud.hud_count, h2_hud.widget_count,
		(int)h2_hud.waypoint_count, "made at load, no file");
	/* (the C heap and the window with the level's HUD up: file and made at load compared) */
	platform_memory_log("h2 hud loaded", h2_hud.level);
	/* (a campaign level's: the difficulty played and its scales, Halo 2's
	globals' - h2_biped.c) */
	if (!game_engine_running())
		platform_log("h2 difficulty: %s on difficulty %d: enemy damage x%.2f, enemy recharge x%.2f, rate of fire x%.2f", h2_hud.level,
			(int)game_difficulty_level_get(), game_difficulty_get_value(_game_difficulty_value_enemy_damage),
			game_difficulty_get_value(_game_difficulty_value_enemy_recharge), game_difficulty_get_value(_game_difficulty_value_rate_of_fire));
}

/* (motion_sensor.c) a Halo 2 level's motion sensor: its range and the slowest
speed a unit moves at to show on it, Halo 2's HUD globals' (FALSE: not a Halo 2
level, or none read - this engine's HUD globals' are the sensor's) */
int h2_hud_motion_sensor(real *range, real *minimum_speed)
{
	h2_hud_load();
	if (!h2_hud.loaded || h2_hud.motion_range <= 0.0f)
		return FALSE;
	if (range)
		*range = h2_hud.motion_range;
	if (minimum_speed)
		*minimum_speed = h2_hud.motion_minimum_speed;
	return TRUE;
}

/* (game_engine.c) the seconds left of the game's time limit, NONE where it has none */
long game_engine_time_left_seconds(void);

/* whether the local player's reticle is on a unit's head: the line from his
eye along his facing passes within a head's width of it */
static boolean h2_hud_reticle_on_head(short local_player_index, long unit_index, long target_index)
{
	real_point3d eye, head;
	real_vector3d facing, to_head;
	real along, across_squared;

	if (target_index == NONE || !object_try_and_get(target_index) || object_get_type(target_index) != _object_type_biped)
		return FALSE;
	unit_get_camera_position(unit_index, &eye);
	player_control_get_facing_direction(local_player_index, &facing);
	unit_get_head_position(target_index, &head);
	vector_from_points3d(&eye, &head, &to_head);
	along = dot_product3d(&to_head, &facing);
	if (along <= 0.0f)
		return FALSE;
	across_squared = dot_product3d(&to_head, &to_head) - along * along;
	return across_squared < 0.12f * 0.12f;
}

/* whether the unit's weapon tracks its target as plasma does: its first
trigger's tracking, Halo 2's weapon tag's, and a biped aimed at (a vehicle
is not tracked by plasma, h2_projectiles.c) */
static boolean h2_hud_plasma_tracks(long unit_index, long target_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	long weapon_index = unit->unit.current_weapon_index != NONE ? unit->unit.weapon_object_indices[unit->unit.current_weapon_index] : NONE;
	struct weapon_definition const *definition;

	if (weapon_index == NONE || !object_try_and_get(weapon_index) || target_index == NONE ||
		!object_try_and_get_and_verify_type(target_index, _object_mask_biped))
	{
		return FALSE;
	}
	definition = weapon_definition_get(object_get(weapon_index)->definition_index);
	return definition->weapon.triggers.count > 0 &&
		h2_trigger_tracking(TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, 0, struct weapon_trigger_definition)) == _h2_tracking_plasma;
}

/* whether a friendly unit is under the local player's reticle: in his weapon's
autoaim range and angle (this engine's aim assist parameters, Halo 2's
weapon tag's) and in sight. Aim assist itself looks for enemies only. */
static boolean h2_hud_friend_in_reticle(short local_player_index, long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	long weapon_index = unit->unit.current_weapon_index != NONE ? unit->unit.weapon_object_indices[unit->unit.current_weapon_index] : NONE;
	struct weapon_definition const *definition;
	struct object_iterator iterator;
	struct object_datum *object;
	real_point3d eye;
	real_vector3d facing;
	real range, angle;

	if (weapon_index == NONE || !object_try_and_get(weapon_index))
		return FALSE;
	definition = weapon_definition_get(object_get(weapon_index)->definition_index);
	range = definition->weapon.aim_assist_parameters.autoaim_distance;
	angle = definition->weapon.aim_assist_parameters.autoaim_angle;
	if (range <= 0.0f || angle <= 0.0f)
		return FALSE;
	unit_get_camera_position(unit_index, &eye);
	player_control_get_facing_direction(local_player_index, &facing);
	object_iterator_new(&iterator, _object_mask_biped | _object_mask_vehicle, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		long index = iterator.index;
		struct unit_datum *other;

		if (index == unit_index || object->object.parent_object_index == unit_index ||
			TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
			distance_squared3d(&eye, &object->object.bounding_sphere_center) > range * range)
		{
			continue;
		}
		other = unit_get(index);
		/* (a vehicle by its driver's side; an empty one is no one's friend. The aim test is the driver's: it takes a
		biped's aim pill, and a vehicle given to it halts the game - 03b's opening, a Warthog driven by a Marine) */
		if (object_get_type(index) == _object_type_vehicle)
		{
			long driver = other->unit.driver_object_index;

			if (driver == NONE || driver == unit_index)
				continue;
			other = unit_get(driver);
			index = driver;
		}
		if (object_get_type(index) != _object_type_biped)
			continue;
		if (game_team_is_enemy(unit->object.owner_team_index, other->object.owner_team_index) ||
			(other->unit.player_index == NONE && other->unit.actor_index == NONE))
		{
			continue;
		}
		if (autoaim_target_within_angle(index, &eye, &facing, unit_index, (double)angle))
			return TRUE;
	}
	return FALSE;
}

/* the player's state, as Halo 2's flags have it */
struct h2_hud_state
{
	unsigned short unit;        /* draw flags' unit bits */
	real camo;                  /* (the camouflage meter's: 1 full) */
	unsigned char extra;
	/* (its bits 0x100 a lockable target in the reticle, 0x200 locking,
	0x400 locked: the rocket launcher's lock, h2_projectiles.c) */
	unsigned short weapon;
	unsigned short engine;
	real shield, body;
	short frag_count, plasma_count;
	short clip, total, clip_maximum;
	real heat, battery;
	/* (the scoreboard's) the player's (team's) score, the best other's, the
	game's score to win */
	long score, other_score, score_limit;
	boolean other_score_valid;
	/* (the score panel's rows, Halo 2's: the leader's - this player while
	he leads or ties - on top, the other below; each row's bar and emblem
	in its owner's colour - a free for all's player colour, a team game's
	team colour -, the number in the HUD's) */
	boolean leading;
	long player_index, rival_player_index;
	real self_rgb[3], rival_rgb[3];
	/* (King's, Oddball's and Territories' scores are times: Halo 2 writes
	them m:ss, ":05" under a minute - not yet confirmed, modes 3, 4, 8) */
	boolean time_scores;
	/* (Halo 2's score display, not yet confirmed:)
	the charge - the bomb's arming, or the player's taking of the territory
	he stands in - the "player is arming bomb" flag's meter shows (its
	fraction), and a Territories game's territories' bars: each one's colour
	(its holder's or contender's side's) and fill */
	boolean charge;
	real charge_fraction;
	long zone_count;
	real zone_rgb[8][3];
	real zone_fraction[8];
	/* (the time left, seconds, where the game has a time limit: the "timed
	game" flag's text; NONE untimed) */
	long time_left;
	/* (the flashes: the shield's - 1 damaged, 2 recharging -, the weapon's
	panel when its clip is low) */
	short shield_flash;
	boolean weapon_hud;
	/* (the lock: its fraction done, its target's place on the screen -
	the viewport's pixels -, if it is on it) */
	real lock_fraction;
	boolean lock_on_screen;
	real lock_point[2];
	/* (an enemy in the weapon's autoaim range and cone: its reticle red) */
	boolean target;
};

/* the HUD's colours, the local player's species' (Halo 2's: the Spartan's
blue, the Elite's purple; sampled from MCC captures): [0] its
panels' fill (the fill image's grey is 0.62 to 1 of it), [1] its marks' -
outlines, icons, the reticle -, [2] the meters' lit marks, [3] the shield
bar, [4] the motion sensor's disc */
static real h2_hud_tint[5][3];
static boolean h2_hud_elite;

static void h2_hud_tint_for(long unit_index)
{
	/* (the motion sensor's disc: MCC's 3,54,101 at 0.23 - h2_hud_make.c) */
	static real const spartan[5][3] = { { 0.020f, 0.486f, 0.941f }, { 0.424f, 0.698f, 0.973f }, { 0.250f, 0.590f, 0.920f }, { 0.094f, 0.550f, 1.000f }, { 0.012f, 0.212f, 0.396f } };
	static real const elite[5][3] = { { 0.643f, 0.341f, 0.824f }, { 0.737f, 0.502f, 0.816f }, { 0.700f, 0.430f, 0.860f }, { 0.690f, 0.375f, 0.840f }, { 0.250f, 0.090f, 0.290f } };
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	char const *name = unit ? tag_get_name(unit->definition_index) : "";
	boolean is_elite = (name && (strstr(name, "elite") || strstr(name, "dervish"))) || getenv("HALO_H2_HUD_ELITE") ||
		/* (no unit yet: the species the local player plays, h2_player_models.h) */
		(!unit && h2_player_models_local_species(0) == H2_PLAYER_MODEL_ELITE);

	memcpy(h2_hud_tint, is_elite ? elite : spartan, sizeof(h2_hud_tint));
	h2_hud_elite = is_elite;
}

/* a colour (its alpha kept) times one of the HUD's tints */
static pixel32 h2_hud_tinted(pixel32 color, int tint)
{
	unsigned long r = (color >> 16) & 255, g = (color >> 8) & 255, b = color & 255;

	r = (unsigned long)(r * h2_hud_tint[tint][0] + 0.5f);
	g = (unsigned long)(g * h2_hud_tint[tint][1] + 0.5f);
	b = (unsigned long)(b * h2_hud_tint[tint][2] + 0.5f);
	return (color & 0xFF000000UL) | (r << 16) | (g << 8) | b;
}

static boolean h2_hud_shown(struct h2_hud_file_widget const *widget, struct h2_hud_state const *state)
{
	/* (Halo 2's Blind skull, h2_skulls.c: no HUD) */
	{
		extern boolean h2_skull_on(short skull);

		if (h2_skull_on(6))
			return FALSE;
	}

	unsigned char const *f = widget->draw_flags;
	unsigned short do_unit = (unsigned short)(f[0] | (f[1] << 8));
	unsigned short do_extra = (unsigned short)(f[2] | (f[3] << 8));
	unsigned short do_weapon = (unsigned short)(f[4] | (f[5] << 8));
	unsigned short do_engine = (unsigned short)(f[6] | (f[7] << 8));
	unsigned short dont_unit = (unsigned short)(f[8] | (f[9] << 8));
	unsigned short dont_extra = (unsigned short)(f[10] | (f[11] << 8));
	unsigned short dont_weapon = (unsigned short)(f[12] | (f[13] << 8));
	unsigned short dont_engine = (unsigned short)(f[14] | (f[15] << 8));

	if ((do_unit && !(do_unit & state->unit)) || (do_extra && !(do_extra & state->extra)) ||
		(do_weapon && !(do_weapon & state->weapon)) || (do_engine && !(do_engine & state->engine)))
	{
		return FALSE;
	}
	return !(dont_unit & state->unit) && !(dont_extra & state->extra) && !(dont_weapon & state->weapon) &&
		!(dont_engine & state->engine);
}

/* an input's value (Halo 2's input numbers as its HUD files use them) */
static real h2_hud_input(unsigned char input, struct h2_hud_state const *state)
{
	switch (input)
	{
		case 0x01: return 1.0f;
		case 0x10: case 0x16: return state->shield;
		case 0x11: return state->body;
		/* (the Arbiter's camouflage meter, "unit camo value": its energy -
		full while he is seen; this engine's camouflage drawing it down) */
		case 0x18: return state->camo;
		case 0x14: return (real)state->frag_count;
		case 0x15: return (real)state->plasma_count;
		/* (Halo 2's weapon inputs: 0x30 clip ammo, 0x31 heat - the plasma
		rifle's heat meter's -, 0x32 battery, 0x33 total ammo, 0x36 clip
		ammo fraction, 0x37 time on overheat, 0x38 battery fraction, 0x39
		locking fraction) */
		case 0x30: return (real)state->clip;
		case 0x31: return state->heat;
		/* (a battery weapon's charge, a percent) */
		case 0x32: return 100.0f * state->battery;
		case 0x33: return (real)state->total;
		case 0x34: return (real)state->total;
		case 0x28: return state->heat;
		case 0x36: return state->clip_maximum > 0 ? (real)state->clip / (real)state->clip_maximum : 0.0f;
		case 0x38: return state->battery;
		/* (the lock's progress) */
		case 0x39: return state->lock_fraction;
		case 0x40: return state->score_limit > 0 ? PIN((real)state->score / (real)state->score_limit, 0.0f, 1.0f) : 0.0f;
		case 0x41: return state->score_limit > 0 ? PIN((real)state->other_score / (real)state->score_limit, 0.0f, 1.0f) : 0.0f;
		/* (the scoreboard's bomb_defusal meter's input, 67: the charge's
		fraction - the bomb's arming, a territory's taking) */
		case 0x43: return state->charge ? state->charge_fraction : 0.0f;
		default: return 0.0f;
	}
}

/* this engine's corner of one of Halo 2's anchors, and the placement of
an offset from it */
static short h2_hud_corner(unsigned char anchor)
{
	switch (anchor)
	{
		case H2_HUD_ANCHOR_TOP_RIGHT: return _hud_anchor_top_right;
		case H2_HUD_ANCHOR_TOP_LEFT: return _hud_anchor_top_left;
		case H2_HUD_ANCHOR_BOTTOM_LEFT: return _hud_anchor_bottom_left;
		case H2_HUD_ANCHOR_BOTTOM_RIGHT: return _hud_anchor_bottom_right;
		default: return _hud_anchor_center;
	}
}

/* a widget's anchor point on the screen (the viewport's pixels from its
corner) and the HUD's scale: Halo 2's 640x480 layout over the screen's
height, its corners a small margin in from the screen's (Halo 2's own,
narrower than this engine's title-safe one) */
double config_real(const char *name);
extern volatile unsigned long halo_settings_generation;

/* the player's HUD size (display.hud_scale, HALO_HUD_SCALE: 1 Halo 2's own;
the menu's HUD SIZE 1.2, 1 or 0.8), read again as the settings change */
static real h2_hud_user_scale(void)
{
	static real value = -1.0f;
	static unsigned long settings_seen;

	if (value < 0.0f || settings_seen != halo_settings_generation)
	{
		settings_seen = halo_settings_generation;
		value = (real)config_real("display.hud_scale");
		if (!(value >= 0.5f && value <= 2.0f))
			value = 1.0f;
	}
	return value;
}

/* the HUD's scale (the view's units a unit of Halo 2's 640x480 layout, the
player's size times) on a view so tall: MCC's classic HUD is the display's
height over 960 display pixels a unit on a display 960 lines or more (the
MCC's 1080-line captures: 1.125, the weapon panel 231 pixels of its 206
units) and one pixel a unit on a shorter one - not made smaller (MCC in a
1280x720 window, 696 lines: the panel 204 pixels, the motion sensor and the
reticle as big against 1080 lines' as 1/1.125). A view shared by players'
(a split screen) keeps its height's, and so does the Vita's 544-line screen
(MCC has no such small screen: there it would be 1.76 times its size now) */
float halo_ui_pixel_scale(void);

static real h2_hud_view_scale(real height)
{
	real s = height / 960.0f, pixels = (real)halo_ui_pixel_scale();

#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
	if (pixels > 0.0f && s * pixels < 1.0f && local_player_count() <= 1)
		s = 1.0f / pixels;
#else
	(void)pixels;
#endif
	return s * h2_hud_user_scale();
}

static void h2_hud_point(short local_player_index, struct h2_hud_file_widget const *widget, point2d *point, real *scale)
{
	/* (the whole view, not this engine's title-safe window: Halo 2's HUD
	sits about 5% of the view's height in from its edges, at any shape -
	MCC captures, 16:9 and 4:3 alike) */
	real x0 = 0.0f, y0 = 0.0f;
	real width = (real)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	real height = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	/* (MCC's classic HUD: h2_hud_view_scale; its corners 5% of the view's
	height in at any size - MCC's 696 and 1080-line frames) */
	real s = h2_hud_view_scale(height), margin = 0.05f * height, x, y;

	/* (a scope's middle - Halo 2's 640x480 units, about the aim) */
	if (h2_hud1_scope_unit > 0.0f && widget->anchor != H2_HUD_ANCHOR_TOP_RIGHT && widget->anchor != H2_HUD_ANCHOR_TOP_LEFT &&
		widget->anchor != H2_HUD_ANCHOR_BOTTOM_LEFT && widget->anchor != H2_HUD_ANCHOR_BOTTOM_RIGHT)
	{
		short h2_first_person_reticle_pixels(short local_player_index, short half_height);

		s = h2_hud1_scope_unit;
		x = x0 + 0.5f * width;
		y = y0 + 0.5f * height + (real)h2_first_person_reticle_pixels(local_player_index, (short)(0.5f * height));
		point->x = (short)h2_hud_floor(x + widget->offset[0] * s + 0.5f);
		point->y = (short)h2_hud_floor(y + widget->offset[1] * s + 0.5f);
		*scale = s;
		return;
	}
	switch (widget->anchor)
	{
		case H2_HUD_ANCHOR_TOP_RIGHT: x = x0 + width - margin; y = y0 + margin; break;
		case H2_HUD_ANCHOR_TOP_LEFT: x = x0 + margin; y = y0 + margin; break;
		case H2_HUD_ANCHOR_BOTTOM_LEFT: x = x0 + margin; y = y0 + height - margin; break;
		case H2_HUD_ANCHOR_BOTTOM_RIGHT: x = x0 + width - margin; y = y0 + height - margin; break;
		default:
		{
			/* (the view pitched over the aim, the reticle - the middle's
			widgets - on the aim, under the middle) */
			short h2_first_person_reticle_pixels(short local_player_index, short half_height);

			x = x0 + 0.5f * width;
			y = y0 + 0.5f * height + (real)h2_first_person_reticle_pixels(local_player_index, (short)(0.5f * height));
			break;
		}
	}
	point->x = (short)(x + widget->offset[0] * s);
	point->y = (short)(y + widget->offset[1] * s);
	*scale = s;
}

/* (hud_messaging.c) a Halo 2 level's printed lines (the kill feed, the
pickups) as Halo 2 writes them, Kirk's Halo 2 decompilation's HUD
messages: from its HUD's top left (this HUD's corner, h2_hud_point), 60 of
the Xbox's pixels down (35 split), in its HUD globals' light blue, solid
(the line's alpha the player's HUD's), kept for its up time and faded
over its fade time, each line its spacing times a line's height below the
last; FALSE on a Halo CE level or with no HUD globals read */
boolean h2_hud_messages_style(short local_player_index, struct hud_messaging_parameters_definition *style, point2d *point)
{
	real_argb_color color;
	real up, fade, spacing;
	real height = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	real s = h2_hud_view_scale(height), margin = 0.05f * height;

	if (!h2_rules_hud_message_style(&color, &up, &fade, &spacing))
	{
		/* (Halo 3: ODST: its lines - "Checkpoint... done" - stood the kit's 8 s, Halo CE's up and fade times; ODST
		shows one about 3 s: 2.5 up, 0.5 to fade (INFERRED from play, not read from its tags). Its place and colour stay.
		HALO_ODST_MESSAGE_TIMES=0: as before) */
		boolean h3_level_odst(void);
		boolean h3_level_direct_loaded(void);

		if (!h3_level_direct_loaded() || !h3_level_odst() || (h2_hud_getenv("HALO_ODST_MESSAGE_TIMES") && !atoi(h2_hud_getenv("HALO_ODST_MESSAGE_TIMES"))))
			return FALSE;
		style->up_time = 2.5f;
		style->fade_time = 0.5f;
		return TRUE;
	}
	/* (none while the scoreboard is fully open: Halo 2 draws no HUD messages then) */
	{
		real game_engine_scores_open_fraction(short local_player_index);

		style->text_color.alpha = game_engine && game_engine_scores_open_fraction(local_player_index) >= 1.0f ? 0.0f : 1.0f;
	}
	style->text_color.red = color.red;
	style->text_color.green = color.green;
	style->text_color.blue = color.blue;
	style->up_time = up;
	style->fade_time = fade;
	style->spacing = spacing;
	/* (Halo 2's units twice the Xbox's pixels: h2_hud_view_scale) */
	point->x = (short)h2_hud_floor(margin + 0.5f);
	point->y = (short)h2_hud_floor(margin + (local_player_count() > 1 ? 70.0f : 120.0f) * s + 0.5f);
	return TRUE;
}

/* a bitmap's rectangle (texture coordinates u0..u1, v0..v1: reversed ones
mirror it) drawn over the screen's x0..x1, y0..y1 (hud_draw.c's
hud_draw_bitmap_internal, with any texture rectangle) */
static void h2_hud_quad_shaded(struct bitmap_data *bitmap, real x0, real y0, real x1, real y1, real u0, real v0, real u1, real v1,
	pixel32 left, pixel32 right, short blend)
{
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	short k;

	for (k = 0; k < 4; k++)
	{
		boolean right_side = ((k + 1) & 2) != 0, bottom = k > 1;

		vertices[k].position.x = right_side ? x1 : x0;
		vertices[k].position.y = bottom ? y1 : y0;
		vertices[k].texture_coordinates.x = right_side ? u1 : u0;
		vertices[k].texture_coordinates.y = bottom ? v1 : v0;
		vertices[k].color = right_side ? right : left;
	}
	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
	parameters.framebuffer_blend_function = blend; /* (7 alpha multiply add: hud_draw.c's; 0 alpha blend) */
	parameters.map[0] = bitmap;
	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
}

static void h2_hud_quad_blend(struct bitmap_data *bitmap, real x0, real y0, real x1, real y1, real u0, real v0, real u1, real v1,
	pixel32 color, short blend)
{
	h2_hud_quad_shaded(bitmap, x0, y0, x1, y1, u0, v0, u1, v1, color, color, blend);
}

static void h2_hud_quad(struct bitmap_data *bitmap, real x0, real y0, real x1, real y1, real u0, real v0, real u1, real v1,
	pixel32 color)
{
	h2_hud_quad_blend(bitmap, x0, y0, x1, y1, u0, v0, u1, v1, color, 7);
}

/* an image (the part of it clip says) drawn alpha blended - Halo 2's HUD
blends, it does not add - over the rectangle from the point, the image's
own size (the widget's, the scale) a rectangle of the canvas; its edges on
whole pixels */
static void h2_hud_image(struct bitmap_data *bitmap, struct h2_hud_file_widget const *f, point2d const *point, real scale,
	real_rectangle2d const *clip, pixel32 color)
{
	real x0 = (real)point->x, y0 = (real)point->y;
	real wide = (real)fabs(clip->x1 - clip->x0) * (real)f->canvas_width * scale;
	real high = (real)fabs(clip->y1 - clip->y0) * (real)f->canvas_height * scale;

	h2_hud_quad_blend(bitmap, x0, y0, h2_hud_floor(x0 + wide + 0.5f), h2_hud_floor(y0 + high + 0.5f), clip->x0, clip->y0, clip->x1,
		clip->y1, color, 0);
}

/* this engine's HUD bitmap draws a bitmap's texels at the scale: an image
the PC tier's sidecar made full size (h2_texture_sidecar.c: its canvas the
file's times its halvings) has more texels than the widget's canvas - drawn
at the canvas' size, not twice or four times it */
static real h2_hud_texel_scale(struct h2_hud_file_widget const *f, struct bitmap_data const *bitmap)
{
	return bitmap->width > 0 && f->canvas_width > 0 && bitmap->width != f->canvas_width ?
		(real)f->canvas_width / (real)bitmap->width : 1.0f;
}

/* a meter of rounds (its image's marks, h2_hud_file_cell) drawn from the
point: each round lit while the meter's fraction is at least its place in
the order they empty in (Halo 2's meter gradient: the SMG's top row from
the left first), else dim - MCC's frames: a spent round a darker shade of
the lit one's, about half over the view (0.55 of 0.65 of it) */
static void h2_hud_draw_rounds(struct bitmap_data *bitmap, struct h2_hud_file_widget const *f, point2d const *point, real scale,
	real fraction, pixel32 color)
{
	real lit = fraction * 255.0f + 0.5f;
	pixel32 dim = h2_hud_tinted(0x8CA6A6A6UL, 2);
	long c;

	/* (a flash - the reticle's red and the like - lights the spent ones as
	the rest) */
	if ((color & 0x00FFFFFFUL) != (h2_hud_tinted(0xFFFFFFFFUL, 2) & 0x00FFFFFFUL))
		dim = (color & 0x00FFFFFFUL) | 0x8C000000UL;
	for (c = f->cell_first; c < f->cell_first + f->cell_count; c++)
	{
		struct h2_hud_file_cell const *cell = &h2_hud.cells[c];
		real x0 = (real)cell->x0, x1 = (real)cell->x1 + 1.0f, y0 = (real)cell->y0, y1 = (real)cell->y1 + 1.0f;
		real u0 = x0 / (real)f->canvas_width, u1 = x1 / (real)f->canvas_width;
		real v0 = y0 / (real)f->canvas_height, v1 = y1 / (real)f->canvas_height;
		real sx0, sx1, sy0, sy1;

		/* (flipped: mirrored in the image's own rectangle) */
		if (f->flags & 1)
		{
			real t = u0;

			x0 = (real)f->width - ((real)cell->x1 + 1.0f), x1 = (real)f->width - (real)cell->x0;
			u0 = u1, u1 = t;
		}
		if (f->flags & 2)
		{
			real t = v0;

			y0 = (real)f->height - ((real)cell->y1 + 1.0f), y1 = (real)f->height - (real)cell->y0;
			v0 = v1, v1 = t;
		}
		sx0 = h2_hud_floor(point->x + x0 * scale + 0.5f), sx1 = h2_hud_floor(point->x + x1 * scale + 0.5f);
		sy0 = h2_hud_floor(point->y + y0 * scale + 0.5f), sy1 = h2_hud_floor(point->y + y1 * scale + 0.5f);
		h2_hud_quad_blend(bitmap, sx0, sy0, sx1, sy1, u0, v0, u1, v1, (real)cell->threshold <= lit ? color : dim, 0);
	}
}

/* a scoreboard row's emblem, left of its meter (Halo 2's scoreboard: the
top row -68, the second -32 - what the widgets' offsets and their effects come
to with hud_input2);
a free for all's the emblem (waypoint_emblem), a team game's a plain square
of the player's team's colour */
static void h2_hud_draw_emblem(short local_player_index, struct h2_hud_file_widget const *f, struct h2_hud_state const *state)
{
	long player_index = f->special == 2 ? state->rival_player_index : state->player_index;
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct h2_hud_file_widget at = *f;
	point2d point;
	real scale, size;

	if (!player)
		return;
	/* (the rows swap with the lead, as the score bars' rows: the leader's on
	top, the player's while it leads or ties) */
	at.offset[1] = (f->special == 2) == state->leading ? -32 : -68;
	h2_hud_point(local_player_index, &at, &point, &scale);
	size = (real)f->width * scale;
	if (f->justification)
	{
		long white = h2_hud_tag("h2\\hud\\white");
		struct bitmap_data *bitmap = white != NONE ? h2_hud_bitmap(white) : NULL;

		if (bitmap)
			h2_hud_quad(bitmap, (real)point.x, (real)point.y, (real)point.x + size, (real)point.y + size, 0.0f, 0.0f, 0.0f, 0.0f,
				0xFF000000UL | h2_emblem_team_rgb((short)player->team_index));
	}
	else
	{
		struct h2_emblem emblem;
		struct bitmap_data *bitmap;

		h2_emblem_player(player_index, &emblem);
		if ((bitmap = h2_emblem_bitmap(&emblem, H2_EMBLEM_WHOLE)) != NULL)
			h2_hud_quad(bitmap, (real)point.x, (real)point.y, (real)point.x + size, (real)point.y + size, 0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFFUL);
	}
}

static void h2_hud_draw_bitmap(short local_player_index, struct h2_hud_widget const *widget, struct h2_hud_state const *state)
{
	struct h2_hud_file_widget const *f = &widget->file;
	struct h2_hud_file_widget elite;
	long tag = widget->bitmap_tag, foreground_tag = widget->bitmap_fg_tag;
	struct bitmap_data *bitmap;
	point2d point;
	real scale, u1, v1;
	real_rectangle2d clip;
	pixel32 color = 0xFFFFFFFF;
	boolean flashing = FALSE, rounds = FALSE;
	real rounds_fraction = 0.0f;

	/* (the Elite's panels: the sequence's second image, its own size) */
	if (h2_hud_elite && widget->bitmap_alt_tag != NONE && widget->file.alt_canvas_width)
	{
		elite = widget->file;
		elite.width = elite.alt_width, elite.height = elite.alt_height;
		elite.canvas_width = elite.alt_canvas_width, elite.canvas_height = elite.alt_canvas_height;
		elite.unused[0] = elite.alt_shift;
		f = &elite;
		tag = widget->bitmap_alt_tag;
		foreground_tag = widget->bitmap_alt_fg_tag;
	}
	if (tag == NONE || !f->canvas_width || !f->canvas_height ||
		!(bitmap = h2_hud_bitmap(tag)))
	{
		return;
	}
	u1 = (real)f->width / (real)f->canvas_width;
	v1 = (real)f->height / (real)f->canvas_height;
	if (getenv("HALO_H2_HUD_LOG"))
	{
		static int logged;

		if (logged++ < 40)
			platform_log("h2 hud: %s: %dx%d of %dx%d, shift %d, anchor %d, offset %d %d; bitmap %dx%d", f->bitmap, (int)f->width, (int)f->height,
				(int)f->canvas_width, (int)f->canvas_height, (int)f->unused[0], (int)f->anchor, (int)f->offset[0], (int)f->offset[1],
				(int)bitmap->width, (int)bitmap->height);
	}
	/* (tests only: HALO_HUD1_NO_MASK=1 the scope's mask not drawn - its darkening measured against it) */
	if (f->shader == H2_HUD_SHADER_SCOPE && getenv("HALO_HUD1_NO_MASK"))
		return;
	if (f->shader == H2_HUD_SHADER_SCOPE)
	{
		/* the scope's mask: its quarter (registered at its far corner) at
		the middle of the screen, mirrored about it into the four quarters,
		its outermost texel stretched over the rest of the screen (Halo 2's
		"scope stretch"); drawn at the HUD's own size (MCC captures:
		the sniper's 392 unit quarter 437 pixels wide at 1080 lines) */
		rectangle2d window = render.camera.window_bounds;
		/* (the whole view, past the window's safe area) */
		real x0 = 0.0f, y0 = 0.0f;
		real x1 = (real)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
		real y1 = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
		real cx = (real)(window.x0 - render.camera.viewport_bounds.x0) + 0.5f * (real)(window.x1 - window.x0);
		real cy = (real)(window.y0 - render.camera.viewport_bounds.y0) + 0.5f * (real)(window.y1 - window.y0);
		real w, h, e = 0.5f / (real)f->canvas_width, ev = 0.5f / (real)f->canvas_height;

		h2_hud_point(local_player_index, f, &point, &scale);
		scale *= (real)(1 << (f->unused[0] < 4 ? f->unused[0] : 0));
		w = (real)f->width * scale;
		h = (real)f->height * scale;
		/* (on the aim point - the middle's widget point -, one bitmap texel a unit of the 640x480 HUD
		(h2_hud1_scope_unit: the scale above is it) across and down alike, so the scope is round; the edge texel
		out past the screen (retail's quads: flag 0x10 extends the image ten widths left and ten heights up,
		new_hud_draw_bitmap_widget); alpha blended in the bitmap's own colour - black, its alpha 0x7D-0x84 past
		the ring in the battle rifle's, sniper's, beam rifle's and carbine's masks, about half the view's light
		kept around the scope) */
		if (h2_hud1_scope_unit > 0.0f)
		{
			real far = 4.0f * (x1 > y1 ? x1 : y1);

			cx = (real)point.x - (real)f->offset[0] * h2_hud1_scope_unit;
			cy = (real)point.y - (real)f->offset[1] * h2_hud1_scope_unit;
			x0 = cx - far, x1 = cx + far, y0 = cy - far, y1 = cy + far;
		}
		h2_hud_quad(bitmap, cx - w, cy - h, cx, cy, 0.0f, 0.0f, u1, v1, color);
		h2_hud_quad(bitmap, cx, cy - h, cx + w, cy, u1, 0.0f, 0.0f, v1, color);
		h2_hud_quad(bitmap, cx - w, cy, cx, cy + h, 0.0f, v1, u1, 0.0f, color);
		h2_hud_quad(bitmap, cx, cy, cx + w, cy + h, u1, v1, 0.0f, 0.0f, color);
		if (cy - h > y0)
			h2_hud_quad(bitmap, x0, y0, x1, cy - h, e, ev, e, ev, color);
		if (cy + h < y1)
			h2_hud_quad(bitmap, x0, cy + h, x1, y1, e, ev, e, ev, color);
		if (cx - w > x0)
			h2_hud_quad(bitmap, x0, cy - h, cx - w, cy + h, e, ev, e, ev, color);
		if (cx + w < x1)
			h2_hud_quad(bitmap, cx + w, cy - h, x1, cy + h, e, ev, e, ev, color);
		return;
	}
	h2_hud_point(local_player_index, f, &point, &scale);
	/* (the lock's marks: on the target, as Halo 2 draws them) */
	if (state->lock_on_screen && (!strcmp(f->name, "locking") || !strcmp(f->name, "locked") || !strcmp(f->name, "lockable")))
	{
		point.x = (short)(state->lock_point[0] + 0.5f);
		point.y = (short)(state->lock_point[1] + 0.5f);
	}
	/* (its image halved: drawn bigger) */
	if (f->unused[0] && f->unused[0] < 4)
		scale *= (real)(1 << f->unused[0]);
	/* (the reticles' images: drawn at half the size of the rest - the
	MCC captures: the ring 104 pixels across on a 220 pixel image) */
	if (strstr(f->bitmap, "hud_reticles"))
		scale *= 0.5f;
	/* (an enemy in the weapon's autoaim range - Halo 2's weapon tag's, in
	the weapon this engine aims with - and cone: the reticle red, and the
	headshot dot in it with it) */
	if ((strstr(f->bitmap, "hud_reticles") || strstr(f->bitmap, "weak_spot_reticles")) && state->target)
		color = 0xFFFF3B30UL, flashing = TRUE;
	/* (a friend under it - the friendly reticle, its shader Halo 2's green
	one -: the reticle green) */
	else if (strstr(f->bitmap, "hud_reticles") && f->shader == H2_HUD_SHADER_GREEN)
		color = 0xFF3BE03BUL, flashing = TRUE;
	clip.x0 = 0.0f;
	clip.x1 = u1;
	clip.y0 = 0.0f;
	clip.y1 = v1;
	/* flips */
	if (f->flags & 1)
		clip.x0 = u1, clip.x1 = 0.0f;
	if (f->flags & 2)
		clip.y0 = v1, clip.y1 = 0.0f;
	/* Halo 2's Territories bars (the scoreboard's territory meter, special
	type 7, at the crosshair anchor under the reticle): a bar a territory in
	play, side by side about the widget's point, each the image dim and
	filled from the left to its fraction in its holder's (or contender's)
	side's colour - not yet confirmed. (The bars' spacing is not observed: the image's
	own width here) */
	if (f->special == 7)
	{
		real w = (real)f->width * scale, h = (real)f->height * scale;
		real x = (real)point.x - 0.5f * w * (real)state->zone_count, y = (real)point.y - f->registration[1] * h;
		long z;

		for (z = 0; z < state->zone_count; z++)
		{
			point2d at;
			real_rectangle2d part = clip;
			real fraction = PIN(state->zone_fraction[z], 0.0f, 1.0f);
			real const *rgb = state->zone_rgb[z];
			unsigned long r = (unsigned long)(rgb[0] * 255.0f + 0.5f), g = (unsigned long)(rgb[1] * 255.0f + 0.5f), b = (unsigned long)(rgb[2] * 255.0f + 0.5f);

			at.x = (short)(x + (real)z * w + 0.5f);
			at.y = (short)(y + 0.5f);
			h2_hud_image(bitmap, f, &at, scale, &clip, h2_hud_tinted(0x60FFFFFFUL, 1));
			if (fraction > 0.0f && (r | g | b))
			{
				part.x1 = part.x0 + (part.x1 - part.x0) * fraction;
				h2_hud_image(bitmap, f, &at, scale, &part, 0xFF000000UL | (r << 16) | (g << 8) | b);
			}
		}
		return;
	}
	/* a meter: filled by its input from the left - or, a meter of rounds
(a magazine's), each round lit or dim by its input */
	if (f->shader == H2_HUD_SHADER_METER || f->shader == H2_HUD_SHADER_SHIELD || f->special == 5)
	{
		real fraction = f->special == 5 || f->shader == H2_HUD_SHADER_SHIELD ? state->shield : h2_hud_input(f->inputs[0], state);

		if (fraction < 0.0f)
			fraction = 0.0f;
		if (fraction > 1.0f)
			fraction = 1.0f;
		if (f->cell_count && f->shader == H2_HUD_SHADER_METER)
		{
			rounds = TRUE;
			rounds_fraction = fraction;
		}
		/* the score panel's bars (Halo 2's scoreboard: player_score the top
		row, other_player_score the one under it; the MCC Vista footage at
		0-0, 6-0, 1-0: the leader's row on top - this player's while he
		leads or ties -, each bar outlined in its owner's colour over a dark
		translucent inside, filled from the left in that colour to the
		owner's score over the score to win - or the higher score where
		there is none to win, not yet confirmed -; the number in the HUD's
		own colour) */
		if (f->inputs[0] == 0x40 || f->inputs[0] == 0x41)
		{
			point2d at = point;
			boolean top = f->inputs[0] == 0x40;
			boolean self_row = top == state->leading;
			real const *rgb = self_row ? state->self_rgb : state->rival_rgb;
			long owner_score = self_row ? state->score : state->other_score;
			long limit = state->score_limit;
			unsigned long r = (unsigned long)(rgb[0] * 255.0f + 0.5f), g = (unsigned long)(rgb[1] * 255.0f + 0.5f), b = (unsigned long)(rgb[2] * 255.0f + 0.5f);

			if (limit <= 0)
				limit = MAX(MAX(state->score, state->other_score), 1);
			fraction = PIN((real)owner_score / (real)limit, 0.0f, 1.0f);
			at.x = (short)(at.x - f->registration[0] * f->width * scale);
			at.y = (short)(at.y - f->registration[1] * f->height * scale);
			/* (the outline and the inside: the owner's colour, darkened and
			translucent - one image here, not Halo 2's outline over a dark
			inside) */
			h2_hud_image(bitmap, f, &at, scale, &clip, 0x90000000UL | ((r * 5 / 8) << 16) | ((g * 5 / 8) << 8) | (b * 5 / 8));
			/* (the fill: flat, the owner's colour, inside the outline - the
			footage's; the image's gradient is Halo 2's threshold, not a shade) */
			if (fraction > 0.0f)
			{
				long white_tag = h2_hud_tag("h2\\hud\\white");
				struct bitmap_data *white = white_tag != NONE ? h2_hud_bitmap(white_tag) : NULL;
				real inset = 2.0f * scale;
				real x0 = (real)at.x + inset, y0 = (real)at.y + inset;
				real x1 = (real)at.x + ((real)f->width * scale - inset) * fraction + (fraction < 1.0f ? inset * fraction : 0.0f);
				real y1 = (real)at.y + (real)f->height * scale - inset;

				if (white && x1 > x0 + 1.0f)
					h2_hud_quad_blend(white, x0, y0, h2_hud_floor(x1 + 0.5f), h2_hud_floor(y1 + 0.5f), 0.0f, 0.0f, 1.0f, 1.0f,
						0xD0000000UL | (r << 16) | (g << 8) | b, 0);
			}
			return;
		}
		if (!rounds)
		{
			if (fraction <= 0.0f)
				return;
			clip.x1 = clip.x0 + (clip.x1 - clip.x0) * fraction;
		}
	}
	if (f->shader == H2_HUD_SHADER_DIM)
		color = 0x80FFFFFF;   /* (half) */
	/* the flashes (Halo 2's HUD shaders' flash colours, approximated): the
	shield meter red while it is hit, brightening as it recharges. (A
	weapon's panel and meter do not flash with its clip low: their shaders'
	flash amount is their input 1, zero in every weapon's HUD - MCC's
	frames, a battle rifle's last rounds and none left to load) */
	{
		real t = (real)game_time_get() / (real)TICKS_PER_SECOND;
		boolean shield = f->shader == H2_HUD_SHADER_SHIELD || f->special == 5;

		if (shield && state->shield_flash == 1)
			color = (fmod(t * 6.0f, 1.0f) < 0.5f) ? 0xFFFF6060 : 0xFFFFA0A0, flashing = TRUE;
		else if (shield && state->shield_flash == 2)
			color = 0xFF000000 | (0x010101 * (unsigned long)(0xC0 + 0x3F * (0.5f + 0.5f * (real)sin(t * 12.0f))));
	}
	/* (the registration point: its place in the bitmap) */
	point.x = (short)(point.x - f->registration[0] * f->width * scale + 0.5f);
	point.y = (short)(point.y - f->registration[1] * f->height * scale + 0.5f);
	/* (the species' colour: a panel's fill its fill colour, then its
	foreground image - outline and icons - the marks' colour; meters, the
	reticle and the like the marks') */
	/* (a scope's marks: dark, as the mask they are drawn with) */
	if (f->shader == H2_HUD_SHADER_LIGHT)
		color = 0xF0202020UL;
	else if (!flashing)
	{
		boolean panel = f->shader == H2_HUD_SHADER_NORMAL || f->shader == H2_HUD_SHADER_DIM;

		color = h2_hud_tinted(color, strstr(f->bitmap, "motion_sensor") ? 4 : f->shader == H2_HUD_SHADER_SHIELD ? 3 : panel ? 0 : f->shader == H2_HUD_SHADER_METER ? 2 : 1);
	}
	if (rounds)
	{
		h2_hud_draw_rounds(bitmap, f, &point, scale, rounds_fraction, color);
		return;
	}
	/* (a heat meter - the plasma rifle's, input 0x31 -: its gradient's
	colour from a light blue at none to red at full, as far as it is filled
	- MCC's frames: about 100,162,226 at its left end, 145,130,170 at a
	third) */
	if (f->shader == H2_HUD_SHADER_METER && f->inputs[0] == 0x31 && !flashing && clip.x1 != clip.x0)
	{
		real fraction = (real)fabs(clip.x1 - clip.x0) * (real)f->canvas_width / (real)(f->width ? f->width : 1);
		real x0 = (real)point.x, y0 = (real)point.y;
		real wide = (real)fabs(clip.x1 - clip.x0) * (real)f->canvas_width * scale;
		real high = (real)fabs(clip.y1 - clip.y0) * (real)f->canvas_height * scale;
		unsigned long r = (unsigned long)(100.0f + 129.0f * fraction + 0.5f), g = (unsigned long)(162.0f - 91.0f * fraction + 0.5f),
			b = (unsigned long)(226.0f - 160.0f * fraction + 0.5f);

		h2_hud_quad_shaded(bitmap, x0, y0, h2_hud_floor(x0 + wide + 0.5f), h2_hud_floor(y0 + high + 0.5f), clip.x0, clip.y0, clip.x1, clip.y1,
			0xFF64A2E2UL, 0xFF000000UL | (r << 16) | (g << 8) | b, 0);
		return;
	}
	h2_hud_image(bitmap, f, &point, scale, &clip, color);
	if (foreground_tag != NONE)
	{
		struct bitmap_data *foreground = h2_hud_bitmap(foreground_tag);

		if (foreground)
			h2_hud_image(foreground, f, &point, scale, &clip, h2_hud_tinted((color & 0xFF000000UL) | 0xFFFFFFUL, 1));
	}
}

/* (this engine's HUD digits: hud_draw.c's struct) */
struct h2_hud_digits
{
	struct tag_reference number_bitmap;
	char character_width;
	char screen_width;
	char x_offset;
	char y_offset;
	char decimal_point_width;
	char colon_width;
	short pad;
	long unused[19];
};

/* (rasterizer's) */
void rasterizer_draw_unicode_string(rectangle2d const *bounds, rectangle2d const *clip, point2d *cursor_reference, short height_adjust,
	wchar_t const *string);
/* (game_engine.c's: the score held open, its title) */

/* (hud_messaging.c's) */
long hud_get_font_index(void);
extern struct game_variant global_variant;
enum { H2_HUD_JUSTIFY_LEFT = 0, H2_HUD_JUSTIFY_RIGHT = 1, H2_HUD_JUSTIFY_CENTER = 2 };

#include "h2_hud_font.inc"

/* the stroke font's glyph of a character (capitals for lower case; NULL: none) */
static long h2_hud_font_glyph(int c)
{
	long i;

	if (c >= 'a' && c <= 'z')
		c -= 32;
	for (i = 0; i < (long)NUMBEROF(h2_font_glyphs); i++)
	{
		if (h2_font_glyphs[i].ch == c)
			return i;
	}
	return NONE;
}

/* a text's width at a cap height (pixels) */
static real h2_hud_font_width(char const *text, real height, real tracking)
{
	real width = 0.0f;
	long glyph;

	for (; *text; text++)
	{
		if ((glyph = h2_hud_font_glyph((unsigned char)*text)) != NONE)
			width += h2_font_glyphs[glyph].advance + tracking;
	}
	return (width > 0.11f + tracking ? width - 0.11f - tracking : width) * height;
}

/* (HALO_GPU_STATS: the HUD's stroke text a frame - the scoreboard, the
time left -, d3d8_gxm.c's "text a frame" line) */
unsigned long h2_hud_text_stats_strings, h2_hud_text_stats_quads, h2_hud_text_stats_draws;

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
enum { H2_HUD_FONT_QUADS = 256 };
/* (the batches drawn so far: h2_hud_font_draw's cache keeps a string only
if none was drawn while its quads were worked out) */
static unsigned long h2_hud_font_flush_count;
static struct
{
	struct bitmap_data *white;
	long count;
	struct dynamic_screen_vertex vertices[H2_HUD_FONT_QUADS * 4];
} h2_hud_font_quads;

/* the strokes gathered so far, drawn */
static void h2_hud_font_flush(void)
{
	if (h2_hud_font_quads.count)
	{
		struct rasterizer_dynamic_screen_geometry_parameters parameters;

		csmemset(&parameters, 0, sizeof(parameters));
		parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
		parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
		parameters.framebuffer_blend_function = 0;
		parameters.map[0] = h2_hud_font_quads.white;
		rasterizer_psuedo_dynamic_screen_quads_draw(&parameters, h2_hud_font_quads.vertices, h2_hud_font_quads.count);
		h2_hud_font_flush_count++;
		h2_hud_text_stats_quads += h2_hud_font_quads.count;
		h2_hud_text_stats_draws++;
	}
	h2_hud_font_quads.white = NULL;
	h2_hud_font_quads.count = 0;
}
#else
#define h2_hud_font_flush()
#endif

/* a stroke drawn as quads that meet along their joins' miters (alpha
blended, so no overlap but a stroke's crossings): the points in pixels */
static void h2_hud_font_stroke(struct bitmap_data *white, real const (*points)[2], long count, boolean closed, real width, pixel32 color)
{
	real left[64][2], right[64][2];
	long i, n = count;

	if (count < 2 || count > 64)
		return;
	for (i = 0; i < n; i++)
	{
		real px = points[(i + n - 1) % n][0], py = points[(i + n - 1) % n][1];
		real cx = points[i][0], cy = points[i][1];
		real nx = points[(i + 1) % n][0], ny = points[(i + 1) % n][1];
		real ax = cx - px, ay = cy - py, bx = nx - cx, by = ny - cy;
		real la, lb, n1x, n1y, n2x, n2y, mx, my, ml, scale;

		if (!closed && i == 0)
			ax = bx, ay = by;
		if (!closed && i == n - 1)
			bx = ax, by = ay;
		la = (real)sqrt(ax * ax + ay * ay), lb = (real)sqrt(bx * bx + by * by);
		if (la < 1e-6f || lb < 1e-6f)
		{
			la = lb = 1.0f, ax = bx = 1.0f, ay = by = 0.0f;
		}
		n1x = -ay / la, n1y = ax / la, n2x = -by / lb, n2y = bx / lb;
		mx = n1x + n2x, my = n1y + n2y;
		ml = (real)sqrt(mx * mx + my * my);
		if (ml < 1e-3f)
			mx = n1x, my = n1y, ml = 1.0f;
		mx /= ml, my /= ml;
		scale = 0.5f * width / (mx * n1x + my * n1y > 0.55f ? mx * n1x + my * n1y : 0.55f);
		left[i][0] = cx + mx * scale, left[i][1] = cy + my * scale;
		right[i][0] = cx - mx * scale, right[i][1] = cy - my * scale;
	}
	for (i = 0; i < (closed ? n : n - 1); i++)
	{
		struct dynamic_screen_vertex vertices[4];
		struct rasterizer_dynamic_screen_geometry_parameters parameters;
		long j = (i + 1) % n, k;
		real const *quad[4] = { left[i], left[j], right[j], right[i] };
		real const *swapped[4] = { right[i], right[j], left[j], left[i] };
		real cross = (quad[1][0] - quad[0][0]) * (quad[2][1] - quad[0][1]) - (quad[1][1] - quad[0][1]) * (quad[2][0] - quad[0][0]);

		/* (clockwise on the screen: the rasterizer culls the other way round) */
		if (cross < 0.0f)
			memcpy(quad, swapped, sizeof(quad));

		for (k = 0; k < 4; k++)
		{
			vertices[k].position.x = quad[k][0];
			vertices[k].position.y = quad[k][1];
			vertices[k].texture_coordinates.x = vertices[k].texture_coordinates.y = 0.5f;
			vertices[k].color = color;
		}
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
		/* (one state, one draw: h2_hud_font_flush. Each quad its own draw
		was 11 ms of the Vita's frame: 330 of them a frame) */
		if (h2_hud_font_quads.white && (h2_hud_font_quads.white != white || h2_hud_font_quads.count >= H2_HUD_FONT_QUADS))
			h2_hud_font_flush();
		h2_hud_font_quads.white = white;
		memcpy(&h2_hud_font_quads.vertices[h2_hud_font_quads.count++ * 4], vertices, sizeof(vertices));
#else
		csmemset(&parameters, 0, sizeof(parameters));
		parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
		parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
		parameters.framebuffer_blend_function = 0;
		parameters.map[0] = white;
		rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
#endif
	}
}

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
/* (perf/vita-draw-cost) a string's stroke quads kept while it is drawn the
same: the same text, point, height, justification, colour, tracking and
white bitmap make the same quads (h2_hud_font_draw is a pure function of
them), so they are copied into the batch instead of worked out again (the
miters' square roots and divides, ~250 quads a frame in a game's HUD).
Only a string whose quads fit one batch is kept: drawn from the copy it is
the one draw it was. HALO_HUD_TEXT_CACHE=0 works every string out as
before (re-read at @set); =2 works it out and compares it with the copy
(logged when they differ, then the worked-out quads are drawn). */
enum { H2_HUD_TEXT_CACHE_ENTRIES = 8, H2_HUD_TEXT_CACHE_QUADS = 128, H2_HUD_TEXT_CACHE_TEXT = 32 };
struct h2_hud_text_cache_entry
{
	char text[H2_HUD_TEXT_CACHE_TEXT];
	unsigned long x, y, height, tracking;    /* (the reals' bits) */
	long justification;
	pixel32 color;
	struct bitmap_data *white;
	unsigned long generation;               /* (the map's: h2_hud_text_cache_generation) */
	unsigned long used;                     /* (LRU clock; 0 = empty) */
	long count;
	struct dynamic_screen_vertex vertices[H2_HUD_TEXT_CACHE_QUADS * 4];
};
static struct h2_hud_text_cache_entry *h2_hud_text_cache;
static unsigned long h2_hud_text_cache_clock;
/* (HALO_GPU_STATS's "text a frame": strings drawn from the copy, and the
check mode's strings compared / different) */
unsigned long h2_hud_text_cache_hits, h2_hud_text_cache_checked, h2_hud_text_cache_differed;
/* (HALO_GPU_STATS: the stroke font's time, h2_hud_font_draw's calls) */
unsigned long long h2_hud_text_stats_us;
unsigned long h2_hud_text_profile_strings, h2_hud_text_profile_kept;
unsigned long long vita_host_time_us(void);

static unsigned long h2_hud_real_bits(real value)
{
	unsigned long bits;

	memcpy(&bits, &value, sizeof(bits));
	return bits;
}

static int h2_hud_text_cache_mode(void)
{
	char const *setting = HALO_ENV_ONCE("HALO_HUD_TEXT_CACHE");

	return setting ? atoi(setting) : 1;
}

static struct h2_hud_text_cache_entry *h2_hud_text_cache_find(char const *text, real x, real y, real height, long justification,
	pixel32 color, real tracking, struct bitmap_data *white, boolean *found)
{
	extern unsigned long halo_map_generation;
	struct h2_hud_text_cache_entry *entry, *oldest = NULL;
	unsigned long bx = h2_hud_real_bits(x), by = h2_hud_real_bits(y), bh = h2_hud_real_bits(height), bt = h2_hud_real_bits(tracking);
	long i;

	*found = FALSE;
	if (strlen(text) >= H2_HUD_TEXT_CACHE_TEXT)
		return NULL;
	if (!h2_hud_text_cache && !(h2_hud_text_cache = calloc(H2_HUD_TEXT_CACHE_ENTRIES, sizeof(*h2_hud_text_cache))))
		return NULL;
	for (i = 0; i < H2_HUD_TEXT_CACHE_ENTRIES; i++)
	{
		entry = &h2_hud_text_cache[i];
		if (entry->used && entry->generation == halo_map_generation && entry->white == white && entry->x == bx &&
			entry->y == by && entry->height == bh && entry->tracking == bt && entry->justification == justification &&
			entry->color == color && !strcmp(entry->text, text))
		{
			entry->used = ++h2_hud_text_cache_clock;
			*found = TRUE;
			return entry;
		}
		if (!oldest || entry->used < oldest->used)
			oldest = entry;
	}
	/* (the oldest is made this string's: filled as its quads are worked out) */
	strcpy(oldest->text, text);
	oldest->x = bx, oldest->y = by, oldest->height = bh, oldest->tracking = bt;
	oldest->justification = justification;
	oldest->color = color;
	oldest->white = white;
	oldest->generation = halo_map_generation;
	oldest->used = 0;
	oldest->count = 0;
	return oldest;
}
#endif

/* a text in the stroke font (tracking: more space between letters, in cap heights): its cap top at y, its cap height in pixels, justified
(0 left, 1 centred, 2 right) about x; color's alpha its */
static void h2_hud_font_draw_timed(char const *text, real x, real y, real height, long justification, pixel32 color, real tracking);

static void h2_hud_font_draw(char const *text, real x, real y, real height, long justification, pixel32 color, real tracking)
{
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	if (HALO_ENV_ONCE("HALO_GPU_STATS") || HALO_ENV_ONCE("HALO_RENDER_PROFILE"))
	{
		unsigned long long from = vita_host_time_us();
		unsigned long hits = h2_hud_text_cache_hits;

		h2_hud_font_draw_timed(text, x, y, height, justification, color, tracking);
		h2_hud_text_stats_us += vita_host_time_us() - from;
		h2_hud_text_profile_strings++;
		h2_hud_text_profile_kept += h2_hud_text_cache_hits - hits;
		return;
	}
#endif
	h2_hud_font_draw_timed(text, x, y, height, justification, color, tracking);
}

static void h2_hud_font_draw_timed(char const *text, real x, real y, real height, long justification, pixel32 color, real tracking)
{
	long white_tag = h2_hud_tag("h2\\hud\\white");
	struct bitmap_data *white = white_tag != NONE ? h2_hud_bitmap(white_tag) : NULL;
	real width;
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	int cache_mode = white ? h2_hud_text_cache_mode() : 0;
	boolean cached = FALSE;
	struct h2_hud_text_cache_entry *entry = cache_mode ?
		h2_hud_text_cache_find(text, x, y, height, justification, color, tracking, white, &cached) : NULL;

	if (entry && cached && cache_mode != 2)
	{
		/* (the batch is empty here: every drawer of strokes flushes after) */
		h2_hud_font_flush();
		h2_hud_text_stats_strings++;
		h2_hud_text_cache_hits++;
		h2_hud_font_quads.white = white;
		memcpy(h2_hud_font_quads.vertices, entry->vertices, (size_t)entry->count * 4 * sizeof(struct dynamic_screen_vertex));
		h2_hud_font_quads.count = entry->count;
		h2_hud_font_flush();
		return;
	}
	unsigned long flushes_from;

	if (entry)
		h2_hud_font_flush();
	flushes_from = h2_hud_font_flush_count;
#endif
	width = h2_hud_font_width(text, height, tracking);

	if (getenv("HALO_H2_HUD_LOG") && (game_time_get() % 30) == 0)
		platform_log("h2 hud font: \"%s\" at %.1f %.1f height %.1f width %.1f white %ld %s", text, x, y, height, width, white_tag, white ? "ok" : "NO BITMAP");
	if (!white)
		return;
	h2_hud_text_stats_strings++;
	if (justification == 2)
		x -= width;
	else if (justification == 1)
		x -= 0.5f * width;
	for (; *text; text++)
	{
		long glyph = h2_hud_font_glyph((unsigned char)*text), s;

		if (glyph == NONE)
			continue;
		for (s = h2_font_glyphs[glyph].first_stroke; s < h2_font_glyphs[glyph].first_stroke + h2_font_glyphs[glyph].stroke_count; s++)
		{
			real points[64][2];
			long p;

			for (p = 0; p < h2_font_strokes[s].count && p < 64; p++)
			{
				points[p][0] = x + h2_font_points[h2_font_strokes[s].first + p][0] * height;
				points[p][1] = y + h2_font_points[h2_font_strokes[s].first + p][1] * height;
			}
			h2_hud_font_stroke(white, (real const (*)[2])points, h2_font_strokes[s].count, h2_font_strokes[s].closed, H2_FONT_STROKE * height, color);
		}
		x += (h2_font_glyphs[glyph].advance + tracking) * height;
	}
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	/* (the quads worked out: kept while they are the one batch they began
	as - none flushed on the way, so the batch holds them all) */
	if (entry && h2_hud_font_flush_count == flushes_from && h2_hud_font_quads.count <= H2_HUD_TEXT_CACHE_QUADS)
	{
		if (cached)
		{
			h2_hud_text_cache_checked++;
			if (entry->count != h2_hud_font_quads.count || memcmp(entry->vertices, h2_hud_font_quads.vertices,
				(size_t)entry->count * 4 * sizeof(struct dynamic_screen_vertex)))
			{
				if (h2_hud_text_cache_differed++ < 8)
					platform_log("h2 hud text cache: \"%s\" differs from its copy (%ld quads, kept %ld)", entry->text,
						h2_hud_font_quads.count, entry->count);
			}
		}
		else
		{
			memcpy(entry->vertices, h2_hud_font_quads.vertices, (size_t)h2_hud_font_quads.count * 4 * sizeof(struct dynamic_screen_vertex));
			entry->count = h2_hud_font_quads.count;
			entry->used = ++h2_hud_text_cache_clock;
		}
	}
#endif
	h2_hud_font_flush();
}

/* ---------- the text widgets in Halo 2's own fonts

The text widgets of Halo 2's HUDs all name the default font (their font
fields 0, every nhdt of the MCC files read): the HUD message font, Conduit.
Their text is drawn in it from the player's font files at the display's
pixels (h2_font_atlas_get: the family's size nearest the screen's, a texel
a pixel), every glyph on whole pixels. Without the font files: the stroke
font. */
enum
{
	/* (font_table.txt's lines: Halo 2's font ids) */
	H2_HUD_FONT_SPLIT_SCREEN_MESSAGE = 5,
	H2_HUD_FONT_FULL_SCREEN_MESSAGE = 6,
};

/* a text in font `table_index` (its baseline at y, justified at x: 0
left, 1 centred, 2 right) at the HUD's scale: FALSE not drawn (no font).
(The HUD's units are the 480 lines' (h2_hud_view_scale); the font is made
at the display's pixels, halo_screen_pixel_scale, and each glyph put on
the display's whole pixels) */
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
float halo_screen_pixel_scale(void);
#else
#define halo_screen_pixel_scale() 1.0f
#endif

static boolean h2_hud_text_draw(long table_index, char const *text, real x, real baseline, real scale, long justification, pixel32 color)
{
	struct bitmap_data *page = NULL;
	real pixels = (real)halo_screen_pixel_scale(), unit;
	struct h2_font_atlas const *atlas;
	char const *c;
	real width = 0.0f, pen, line;
	boolean origin_steps;

	if (!(pixels > 0.0f && pixels < 16.0f))
		pixels = 1.0f;
	unit = 1.0f / pixels;
	if (!(atlas = h2_font_atlas_get(table_index, scale * pixels, &page)))
		return FALSE;
	/* (the Xbox disc's Conduit: a glyph steps on by its origin too, as the
	menus' words do - h2_menu.c's line, h2_menu_make.c's font) */
	origin_steps = h2_font_files_xbox() && !strncmp(atlas->file, "conduit", 7);
	for (c = text; *c; c++)
	{
		long k = (long)(unsigned char)*c - 32;

		if (k >= 0 && k < H2_FONT_ATLAS_GLYPHS)
			width += atlas->glyphs[k].advance + (origin_steps ? atlas->glyphs[k].origin_step : 0.0f);
	}
	/* (the display's pixels from here on) */
	x *= pixels;
	if (justification == 2)
		x -= width;
	else if (justification == 1)
		x -= 0.5f * width;
	pen = h2_hud_floor(x + 0.5f);
	line = h2_hud_floor(baseline * pixels + 0.5f);
	for (c = text; *c; c++)
	{
		long k = (long)(unsigned char)*c - 32;
		struct h2_font_atlas_glyph const *g;
		real gx, gy;

		if (k < 0 || k >= H2_FONT_ATLAS_GLYPHS)
			continue;
		g = &atlas->glyphs[k];
		if (g->width)
		{
			gx = h2_hud_floor(pen + g->origin_x + 0.5f);
			gy = line - h2_hud_floor(g->origin_y + 0.5f);
			h2_hud_quad_blend(page, gx * unit, gy * unit, (gx + (real)g->width) * unit, (gy + (real)g->height) * unit,
				(real)g->x / (real)atlas->width, (real)g->y / (real)atlas->height, (real)(g->x + g->width) / (real)atlas->width,
				(real)(g->y + g->height) / (real)atlas->height, color, 0);
		}
		pen += g->advance + (origin_steps ? g->origin_step : 0.0f);
	}
	return TRUE;
}

/* (the stroke font's places and sizes, measured on MCC's frames) a text
widget's text in Halo 2's HUD font - its widgets' "default", the font
table's full screen HUD message font (its split screen one for a split
screen) - its capitals `cap` units tall, their top at `cap_top`: FALSE not
drawn */
static boolean h2_hud_text_draw_capped(char const *text, real x, real cap_top, real cap, real scale, long justification, pixel32 color)
{
	long font = local_player_count() > 1 ? H2_HUD_FONT_SPLIT_SCREEN_MESSAGE : H2_HUD_FONT_FULL_SCREEN_MESSAGE;
	static real caps[2] = { -1.0f, -1.0f };
	real *font_cap = &caps[font == H2_HUD_FONT_FULL_SCREEN_MESSAGE];

	/* (the font at the size whose capitals are `cap`: its own capitals'
	height read once) */
	if (*font_cap < 0.0f)
		*font_cap = h2_font_cap_height(font);
	if (*font_cap <= 0.0f)
		return FALSE;
	return h2_hud_text_draw(font, text, x, cap_top + cap * scale, scale * cap / *font_cap, justification, color);
}

/* a scoreboard's string (the variant's name, the time left) in this
engine's HUD font, justified at the widget's point */
static void h2_hud_draw_string(short local_player_index, struct h2_hud_file_widget const *f, struct h2_hud_state const *state)
{
	char text[64];
	point2d point;
	real scale;
	long i;

	text[0] = 0;
	/* (the time left of a timed game: not yet confirmed - m:ss, under a minute " :ss") */
	if (f->text_input == H2_HUD_TEXT_TIME_LEFT)
	{
		if (state->time_left == NONE)
			return;
		if (state->time_left >= 60)
			snprintf(text, sizeof(text), "%ld:%02ld", state->time_left / 60, state->time_left % 60);
		else
			snprintf(text, sizeof(text), ":%02ld", state->time_left);
	}
	if (f->text_input == H2_HUD_TEXT_VARIANT_NAME)
	{
		for (i = 0; i < (long)NUMBEROF(global_variant.human_readable_game_description) && i < (long)sizeof(text) - 1 &&
			global_variant.human_readable_game_description[i]; i++)
		{
			wchar_t c = global_variant.human_readable_game_description[i];

			text[i] = c < 0x80 ? (char)c : '?';
		}
		text[i] = 0;
		/* (Assault's: its mode's whole name, the variant's cut short) */
		h2_assault_display_name(&global_variant, text, sizeof(text));
		/* (a variant without a name: its game's, as Halo 2 names them) */
		if (!text[0])
		{
			static char const *const names[] = { "", "CTF", "Slayer", "Oddball", "King of the Hill", "Race" };
			long engine = global_variant.game_engine_index;

			snprintf(text, sizeof(text), "%s", engine >= 0 && engine < (long)NUMBEROF(names) ? names[engine] : "");
			if (global_variant.universal_variant.teams && text[0])
				snprintf(text, sizeof(text), "Team %s", names[engine]);
		}
	}
	if (getenv("HALO_H2_HUD_LOG") && (game_time_get() % 30) == 0)
		platform_log("h2 hud: %s \"%s\"", f->name, text);
	if (!text[0])
		return;
	h2_hud_point(local_player_index, f, &point, &scale);
	/* (the scoreboard's: 20 units of cap height, its top about 11 units
	under the widget's point, its right edge 3.5 in - the reference frames) */
	if (h2_hud_text_draw_capped(text, (real)point.x - (f->justification == 2 ? 3.5f * scale : 0.0f), (real)point.y + 10.1f * scale,
		20.0f, scale, f->justification, h2_hud_tinted(0xCCFFFFFFUL, 1)))
	{
		return;
	}
	h2_hud_font_draw(text, (real)point.x - (f->justification == 2 ? 3.5f * scale : 0.0f), (real)point.y + 10.1f * scale, 20.0f * scale,
		f->justification, h2_hud_tinted(0xCCFFFFFFUL, 1), 0.14f);
}

static void h2_hud_draw_text(short local_player_index, struct h2_hud_widget const *widget, struct h2_hud_state const *state)
{
	struct h2_hud_file_widget const *f = &widget->file;
	point2d point;
	real scale;
	char text[16];
	long value;

	if (!f->text_input || f->text_input > H2_HUD_TEXT_TIME_LEFT)
		return;
	/* (the variant's name: in this engine's HUD font - Halo 2's fonts are
	not read) */
	if (f->text_input == H2_HUD_TEXT_VARIANT_NAME || f->text_input == H2_HUD_TEXT_TIME_LEFT)
	{
		h2_hud_draw_string(local_player_index, f, state);
		return;
	}
	/* (the score panel's numbers: the top row's the leader's - Halo 2's
	rows, h2_hud_draw_bitmap -, the second row 36 units under the first: its
	bar's) */
	value = f->text_input == H2_HUD_TEXT_PLAYER_SCORE ? (state->leading ? state->score : state->other_score) :
		f->text_input == H2_HUD_TEXT_OTHER_SCORE ? (state->leading ? state->other_score : state->score) :
		(long)h2_hud_input(f->inputs[f->text_input - 1], state);
	if (value < 0)
		value = 0;
	if (state->time_scores && (f->text_input == H2_HUD_TEXT_PLAYER_SCORE || f->text_input == H2_HUD_TEXT_OTHER_SCORE))
	{
		/* (Halo 2's time: ":05", "1:05" - the walkthroughs' Oddball ":00",
		the Vista footage's ":05") */
		if (value >= 60)
			snprintf(text, sizeof(text), "%ld:%02ld", value / 60, value % 60);
		else
			snprintf(text, sizeof(text), ":%02ld", value);
	}
	else
	snprintf(text, sizeof(text), "%ld", value);
	h2_hud_point(local_player_index, f, &point, &scale);
	/* (the stroke font, h2_hud_font.inc: a counter's digits 21.8 units tall,
	the scoreboard's 20, their tops 10.2 and 11.6 under the widget's point -
	MCC captures; a score's right edge 8 units in) */
	{
		boolean score = f->text_input == H2_HUD_TEXT_PLAYER_SCORE || f->text_input == H2_HUD_TEXT_OTHER_SCORE;
		pixel32 color = h2_hud_tinted(f->shader == H2_HUD_SHADER_DIM ? 0x73FFFFFFUL : 0xFFFFFFFFUL, 1);

		real row = f->text_input == H2_HUD_TEXT_OTHER_SCORE ? 36.0f : 0.0f;

		if (h2_hud_text_draw_capped(text, (real)point.x - (score && f->justification == 2 ? 8.0f * scale : 0.0f),
			(real)point.y + ((score ? 11.6f : 10.2f) + row) * scale, score ? 20.0f : 22.4f, scale, f->justification, color))
		{
			return;
		}
		h2_hud_font_draw(text, (real)point.x - (score && f->justification == 2 ? 8.0f * scale : 0.0f),
			(real)point.y + ((score ? 11.6f : 10.2f) + row) * scale, (score ? 20.0f : 22.4f) * scale, f->justification, color, 0.0f);
	}
}

/* the motion sensor's ping: a ring from its middle to its edge, fading,
each sweep of the sensor (motion_sensor.c's: 2.1 seconds, as MCC's frames -
the ring out to the edge in about 0.9 of them, soft-edged, then nothing),
drawn as three strokes of the HUD's mark colour about the point, the disc's
radius (pixels) */
static void h2_hud_motion_ping(point2d const *center, real radius)
{
	long white_tag = h2_hud_tag("h2\\hud\\white");
	struct bitmap_data *white = white_tag != NONE ? h2_hud_bitmap(white_tag) : NULL;
	real t = (real)fmod((real)game_time_get() / (real)TICKS_PER_SECOND, 2.1f) / 0.9f;
	real points[48][2];
	/* (perf) the ring's 48 directions once, not 288 double sines and
	cosines a frame (the same expression: the same values) */
	static real unit[48][2];
	static boolean unit_made;
	long band, k;

	if (!white || t >= 1.0f || radius <= 2.0f)
		return;
	if (!unit_made)
	{
		for (k = 0; k < 48; k++)
		{
			unit[k][0] = (real)cos(k * 2.0 * 3.14159265 / 48.0);
			unit[k][1] = (real)sin(k * 2.0 * 3.14159265 / 48.0);
		}
		unit_made = TRUE;
	}
	for (band = 0; band < 3; band++)
	{
		real r = radius * (0.06f + 0.88f * t) + (real)(band - 1) * radius * 0.035f;
		real opacity = (1.0f - t) * (band == 1 ? 0.55f : 0.25f);
		pixel32 color = h2_hud_tinted(((unsigned long)(255.0f * opacity + 0.5f) << 24) | 0xFFFFFFUL, 1);

		if (r <= 0.0f)
			continue;
		for (k = 0; k < 48; k++)
		{
			points[k][0] = (real)center->x + r * unit[k][0];
			points[k][1] = (real)center->y + r * unit[k][1];
		}
		h2_hud_font_stroke(white, (real const (*)[2])points, 48, TRUE, radius * 0.04f, color);
	}
	h2_hud_font_flush();
}

/* ---------- public code */

/* (hud_messaging.c) a Halo 2 level's pickup prompt and messages: where Halo
2 puts them - 58 of 1080 lines in from the left, the first line's text
centred 190 lines down (MCC captures; the point is the first line's top) */
int h2_hud_message_point(point2d *point)
{
	real height = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);

	if (!h2_hud.loaded || local_player_count() > 1)
		return FALSE;
	point->x = (short)(51.0f / 1080.0f * height + 0.5f);
	point->y = (short)(H2_HUD_MESSAGE_TOP / 1080.0f * height + 0.5f);
	return TRUE;
}

/* the words of Halo 2's dual wield prompt after its button ("Hold [Y] to
dual-wield"), read from the player's own Halo: The Master Chief Collection
files each run (Data/UI/Localization/EN_Halo2.bin beside the maps' folder;
its prompts are a button glyph or two and a line, and the second line of the
swap prompt is the one: "<glyphs> <words>"), as nothing of Halo 2's text is
kept here; our own words when the file is not there or has no such line.
(hud_messaging.c: the second line of a pickup prompt) */
#ifdef __linux__
char *realpath(char const *path, char *resolved);
#endif
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);

/* the collection's folder three names up from a file in its maps folder
(maps folder/file <- halo2 <- the collection): its localization file's path */
static boolean h2_hud_localization_path(char *file, char *path, long path_size)
{
	char *slash = strrchr(file, '/');
	long up;

	for (up = 0; up < 3 && slash; up++)
	{
		*slash = 0;
		slash = strrchr(file, '/');
	}
	if (up < 3)
		return FALSE;
	snprintf(path, (size_t)path_size, "%s/Data/UI/Localization/EN_Halo2.bin", file);
	return TRUE;
}

/* (the collection's files are the host's: fopen here is the host's, not the
game's d:\ files') */
#pragma push_macro("fopen")
#undef fopen

/* Halo 2's weapons' words (their tags h2\weapons\<name>, h2_weapons.c):
our own name for each, Halo 2's own spelling and its "Picked up a ..." lines
taken from the player's localization file when it has them */
#define H2_HUD_WEAPON_WORDS 48

static struct
{
	char const *tag;            /* (after h2\weapons\) */
	char const *ours;
	wchar_t name[H2_HUD_WEAPON_WORDS];
	wchar_t picked_up[H2_HUD_WEAPON_WORDS];
	/* "Picked up <count> rounds for ..." (one, several): the words before
	the count and after it ("" none read) */
	wchar_t ammo_before[2][16], ammo_after[2][H2_HUD_WEAPON_WORDS];
	/* (its pickup line Halo 2's: read from the file) */
	boolean read;
} h2_hud_weapon_words[] =
{
	{ "battle_rifle", "Battle Rifle" },
	{ "smg", "SMG" },
	{ "plasma_rifle", "Plasma Rifle" },
	{ "needler", "Needler" },
	{ "shotgun", "Shotgun" },
	{ "sniper_rifle", "Sniper Rifle" },
	{ "rocket_launcher", "Rocket Launcher" },
	{ "magnum", "Magnum" },
	{ "plasma_pistol", "Plasma Pistol" },
	{ "brute_shot", "Brute Shot" },
	{ "energy_blade", "Energy Sword" },
	{ "covenant_carbine", "Covenant Carbine" },
	{ "beam_rifle", "Beam Rifle" },
	{ "brute_plasma_rifle", "Brute Plasma Rifle" },
	{ "sentinel_aggressor_beam", "Sentinel Beam" },
};
#define H2_HUD_WEAPON_WORD_COUNT ((long)(sizeof(h2_hud_weapon_words) / sizeof(h2_hud_weapon_words[0])))

static wchar_t h2_hud_dual_words[48];
static wchar_t h2_hud_ally_words[48];      /* (h2_hud_ally_swap_words) */

/* an ASCII run of the file as wide characters (FALSE: not all ASCII, or
too long) */
static boolean h2_hud_ascii(unsigned char const *from, long length, wchar_t *out, long out_count)
{
	long i;

	if (length < 0 || length >= out_count)
		return FALSE;
	for (i = 0; i < length; i++)
	{
		if (from[i] < ' ' || from[i] >= 0x7F)
			return FALSE;
		out[i] = (wchar_t)from[i];
	}
	out[length] = 0;
	return TRUE;
}

static boolean h2_hud_same_words(unsigned char const *a, long length, char const *b)
{
	long i;

	for (i = 0; i < length && b[i]; i++)
	{
		int x = a[i] >= 'A' && a[i] <= 'Z' ? a[i] + 32 : a[i], y = b[i] >= 'A' && b[i] <= 'Z' ? b[i] + 32 : b[i];

		if (x != y)
			return FALSE;
	}
	return i == length && !b[i];
}

/* Halo 2's multiplayer event lines (its game's text, read from the same file
each run; none of it is kept here): what the local player is told of a kill.
Each is a template with the players' names in it (#cause_player,
#effect_player) and sometimes a medal's glyph before it (not drawn: this
engine's font has none) */
#define H2_HUD_EVENT_WORDS 96

enum
{
	H2_HUD_EVENT_YOU_KILLED,        /* (effect: the dead) */
	H2_HUD_EVENT_KILLED_BY,         /* (cause: the killer) */
	H2_HUD_EVENT_BETRAYED_YOU,      /* (cause) */
	H2_HUD_EVENT_YOU_BETRAYED,      /* (effect) */
	H2_HUD_EVENT_SUICIDE,
	H2_HUD_EVENT_DOUBLE_KILL,
	H2_HUD_EVENT_TRIPLE_KILL,
	H2_HUD_EVENT_KILLTACULAR,
	H2_HUD_EVENT_KILLING_SPREE,
	H2_HUD_EVENT_RUNNING_RIOT,
	H2_HUD_EVENT_COUNT
};

static char h2_hud_event_text_read[H2_HUD_EVENT_COUNT][H2_HUD_EVENT_WORDS];

/* a string of the file without its leading glyphs and spaces ("" if it is
not plain ASCII) */
static char const *h2_hud_event_strip(unsigned char const *string, long length)
{
	long from = 0, i;

	while (from < length && (string[from] == 0xEE || string[from] == ' '))
		from += string[from] == 0xEE ? 3 : 1;
	if (from >= length)
		return "";
	for (i = from; i < length; i++)
	{
		if (string[i] < ' ' || string[i] >= 0x7F)
			return "";
	}
	return (char const *)string + from;
}

static boolean h2_hud_event_starts(char const *text, char const *prefix)
{
	return !strncmp(text, prefix, strlen(prefix));
}

static void h2_hud_event_scan(unsigned char const *data, long size)
{
	static char const *const medals[5] = { "double kill", "triple kill", "killtacular", "killing spree", "running riot" };
	long at = 0;

	while (at < size)
	{
		long length = (long)strnlen((char const *)data + at, (size_t)(size - at));
		char const *text = length > 0 && length < H2_HUD_EVENT_WORDS ? h2_hud_event_strip(data + at, length) : "";
		long event = NONE;

		if (text[0])
		{
			boolean cause = strstr(text, "#cause_player") != NULL, effect = strstr(text, "#effect_player") != NULL;

			if (h2_hud_event_starts(text, "You killed ") && effect && !cause)
				event = H2_HUD_EVENT_YOU_KILLED;
			else if (h2_hud_event_starts(text, "You were killed") && cause && !effect)
				event = H2_HUD_EVENT_KILLED_BY;
			else if (cause && !effect && strstr(text, " betrayed you"))
				event = H2_HUD_EVENT_BETRAYED_YOU;
			else if (h2_hud_event_starts(text, "You betrayed ") && effect && !cause)
				event = H2_HUD_EVENT_YOU_BETRAYED;
			else if (!strcmp(text, "You committed suicide"))
				event = H2_HUD_EVENT_SUICIDE;
			else
			{
				char plain[H2_HUD_EVENT_WORDS];
				long k, n = (long)strlen(text);

				/* (a medal's name: its words, a "!" after them or not) */
				if (n > 0 && text[n - 1] == '!')
					n--;
				for (k = 0; k < n && k < H2_HUD_EVENT_WORDS - 1; k++)
					plain[k] = text[k] >= 'A' && text[k] <= 'Z' ? text[k] + 32 : text[k];
				plain[k] = 0;
				for (k = 0; k < 5; k++)
				{
					if (!strcmp(plain, medals[k]))
					{
						/* (the ones without a "!" are the medals' own lines) */
						if (text[strlen(text) - 1] != '!' || !h2_hud_event_text_read[H2_HUD_EVENT_DOUBLE_KILL + k][0])
						{
							snprintf(h2_hud_event_text_read[H2_HUD_EVENT_DOUBLE_KILL + k], H2_HUD_EVENT_WORDS, "%.*s", (int)n, text);
						}
						break;
					}
				}
			}
			if (event != NONE && !h2_hud_event_text_read[event][0])
				snprintf(h2_hud_event_text_read[event], H2_HUD_EVENT_WORDS, "%s", text);
		}
		at += length + 1;
	}
}

/* the localization file's lines this file uses: the dual wield prompt's
words, the weapons' names and pickup lines */
static void h2_hud_localization_scan(unsigned char const *data, long size)
{
	long at;
	boolean dual_found = FALSE;
	static unsigned char const count_glyph[3] = { 0xEE, 0x90, 0xA2 };

	for (at = 2; at + 12 < size; at++)
	{
		/* (the dual wield prompt: a line after a line break - glyphs and
		spaces, then words with the word "dual" in them, then the string's
		end) */
		if (!dual_found && data[at - 2] == '\r' && data[at - 1] == '\n')
		{
			long from = at, length;

			while (from < size && (data[from] == 0xEE || data[from] == ' '))
				from += data[from] == 0xEE ? 3 : 1;
			length = from < size ? (long)strlen((char const *)data + from) : 0;
			if (from > at && length > 0 && length < 40 && strstr((char const *)data + from, "dual") &&
				h2_hud_ascii(data + from, length, h2_hud_dual_words, NUMBEROF(h2_hud_dual_words)))
			{
				dual_found = TRUE;
			}
		}
		/* (the take ally's weapon prompt: glyphs, then "to take ally's") */
		if (!h2_hud_ally_words[0] && data[at - 1] == ' ' && !memcmp(data + at, "to take ally", 12))
		{
			long length = 0;

			while (at + length < size && data[at + length] >= ' ' && data[at + length] < 0x7F && length < 40)
				length++;
			while (length > 0 && data[at + length - 1] == ' ')
				length--;
			h2_hud_ascii(data + at, length, h2_hud_ally_words, NUMBEROF(h2_hud_ally_words));
		}
		/* (a string's start: "Picked up a(n) <weapon>", "Picked up <count>
		<rounds> for <weapon>") */
		if (data[at - 1] == 0 && !memcmp(data + at, "Picked up ", 10))
		{
			unsigned char const *line = data + at;
			long length = (long)strlen((char const *)line), k;

			for (k = 0; k < H2_HUD_WEAPON_WORD_COUNT; k++)
			{
				long article = !memcmp(line + 10, "a ", 2) ? 12 : !memcmp(line + 10, "an ", 3) ? 13 : 0;

				if (article && !h2_hud_weapon_words[k].read &&
					h2_hud_same_words(line + article, length - article, h2_hud_weapon_words[k].ours) &&
					h2_hud_ascii(line, length, h2_hud_weapon_words[k].picked_up, H2_HUD_WEAPON_WORDS))
				{
					h2_hud_weapon_words[k].read = TRUE;
					h2_hud_ascii(line + article, length - article, h2_hud_weapon_words[k].name, H2_HUD_WEAPON_WORDS);
				}
				else if (!memcmp(line + 10, count_glyph, 3) && length > 20)
				{
					char const *for_word = strstr((char const *)line + 13, " for ");
					long weapon_at = for_word ? (long)(for_word - (char const *)line) + 5 : 0;

					if (weapon_at && h2_hud_same_words(line + weapon_at, length - weapon_at, h2_hud_weapon_words[k].ours))
					{
						/* (several: its unit's word ends in s) */
						int plural = for_word[-1] == 's';

						if (!h2_hud_weapon_words[k].ammo_after[plural][0] &&
							h2_hud_ascii(line, 10, h2_hud_weapon_words[k].ammo_before[plural], 16))
						{
							h2_hud_ascii(line + 13, length - 13, h2_hud_weapon_words[k].ammo_after[plural], H2_HUD_WEAPON_WORDS);
						}
					}
				}
			}
		}
	}
}

/* the words read (once): ours first, Halo 2's from the file where it has them */
static void h2_hud_localization_read(void)
{
	static boolean tried = FALSE;
	char path[1100];
	char const *maps;
	char const *override = getenv("HALO_H2_LOCALIZATION");
	FILE *file = NULL;
	long attempt, k;

	if (tried)
		return;
	tried = TRUE;
	{
		/* (ours) */
		char const *own = "to dual wield";
		long i;

		for (i = 0; own[i]; i++)
			h2_hud_dual_words[i] = (wchar_t)own[i];
		h2_hud_dual_words[i] = 0;
	}
	for (k = 0; k < H2_HUD_WEAPON_WORD_COUNT; k++)
	{
		char text[H2_HUD_WEAPON_WORDS];
		char const *ours = h2_hud_weapon_words[k].ours;

		h2_hud_ascii((unsigned char const *)ours, (long)strlen(ours), h2_hud_weapon_words[k].name, H2_HUD_WEAPON_WORDS);
		snprintf(text, sizeof(text), "Picked up %s %s", strchr("AEIOU", ours[0]) || !strcmp(ours, "SMG") ? "an" : "a", ours);
		h2_hud_ascii((unsigned char const *)text, (long)strlen(text), h2_hud_weapon_words[k].picked_up, H2_HUD_WEAPON_WORDS);
		h2_hud_weapon_words[k].ammo_before[0][0] = h2_hud_weapon_words[k].ammo_before[1][0] = 0;
		h2_hud_weapon_words[k].ammo_after[0][0] = h2_hud_weapon_words[k].ammo_after[1][0] = 0;
	}
	maps = h2_level_maps_directory();
	for (attempt = 0; attempt < 3 && !file; attempt++)
	{
		char host[1024];

		path[0] = 0;
		if (attempt == 0 && override)
			snprintf(path, sizeof(path), "%s", override);
		else if (attempt >= 1 && maps[0])
		{
			char guest[600];

			snprintf(guest, sizeof(guest), "%sshared.map", maps);
			host[0] = 0;
			platform_translate_path(guest, host, sizeof(host));
			if (host[0])
			{
				char resolved[1024];

				/* (attempt 2: the file the maps folder links to) */
#ifdef __linux__
				if (attempt == 2 && realpath(host, resolved))
					h2_hud_localization_path(resolved, path, sizeof(path));
				else
#endif
				if (attempt == 1)
					h2_hud_localization_path(host, path, sizeof(path));
			}
		}
		if (path[0])
			file = fopen(path, "rb");
		if ((getenv("HALO_LOG_DUAL_WIELD") || getenv("HALO_LOG_H2_WORDS")) && path[0])
			platform_log("h2 words: from %s: %s", path, file ? "opened" : "no");
	}
	if (file)
	{
		long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : 0;
		unsigned char *data = size > 0 && size < 8 * 1024 * 1024 && fseek(file, 0, SEEK_SET) == 0 ? malloc((size_t)size + 1) : NULL;

		if (data && fread(data, 1, (size_t)size, file) == (size_t)size)
		{
			data[size] = 0;
			h2_hud_localization_scan(data, size);
			h2_hud_event_scan(data, size);
		}
		free(data);
		fclose(file);
	}
	if (getenv("HALO_LOG_H2_WORDS"))
	{
		for (k = 0; k < H2_HUD_WEAPON_WORD_COUNT; k++)
		{
			char a[H2_HUD_WEAPON_WORDS], b[H2_HUD_WEAPON_WORDS], c[H2_HUD_WEAPON_WORDS];
			long i;

			for (i = 0; i < H2_HUD_WEAPON_WORDS; i++)
			{
				a[i] = (char)h2_hud_weapon_words[k].picked_up[i];
				b[i] = (char)h2_hud_weapon_words[k].ammo_after[0][i];
				c[i] = (char)h2_hud_weapon_words[k].ammo_after[1][i];
			}
			platform_log("h2 words: %s: \"%s\", ammo \"<n>%s\" / \"<n>%s\"", h2_hud_weapon_words[k].tag, a, b, c);
		}
	}
}

/* Halo 2's "take ally's weapon" prompt's words (HUD string ps_swap_ai:
"<button> to take ally's <weapon>"): Halo 2's own from the localization
file when it has them, else ours */
wchar_t const *h2_hud_ally_swap_words(void)
{
	h2_hud_localization_read();
	if (!h2_hud_ally_words[0])
	{
		char const *own = "to take ally's";
		long i;

		for (i = 0; own[i]; i++)
			h2_hud_ally_words[i] = (wchar_t)own[i];
		h2_hud_ally_words[i] = 0;
	}
	return h2_hud_ally_words;
}

wchar_t const *h2_hud_dual_wield_words(void)
{
	h2_hud_localization_read();
	return h2_hud_dual_words;
}

/* (game_engine.c) a Halo 2 level's multiplayer event line, Halo 2's words
from the player's localization file with the players' names put in (cause,
effect: NULL where it takes none); FALSE if this is not a Halo 2 level, or
the file has no such line (this engine's line is then used). event: one of
H2_HUD_EVENT_... as game_engine.c numbers them (0 you killed, 1 killed by,
2 betrayed you, 3 you betrayed, 4 suicide, 5 double kill, 6 triple kill,
7 killtacular, 8 killing spree, 9 running riot) */
int h2_hud_event_text(int event, wchar_t const *cause, wchar_t const *effect, wchar_t *out, long out_count)
{
	char const *template_text;
	long length = 0;

	h2_hud_load();
	if (!h2_hud.loaded || event < 0 || event >= H2_HUD_EVENT_COUNT || out_count < 2)
		return FALSE;
	h2_hud_localization_read();
	template_text = h2_hud_event_text_read[event];
	if (!template_text[0])
		return FALSE;
	while (*template_text && length < out_count - 1)
	{
		wchar_t const *name = NULL;
		long skip = 0;

		if (!strncmp(template_text, "#cause_player", 13))
			name = cause ? cause : L"", skip = 13;
		else if (!strncmp(template_text, "#effect_player", 14))
			name = effect ? effect : L"", skip = 14;
		if (name)
		{
			while (*name && length < out_count - 1)
				out[length++] = *name++;
			template_text += skip;
		}
		else
			out[length++] = (wchar_t)(unsigned char)*template_text++;
	}
	out[length] = 0;
	return TRUE;
}

/* ---------- the aimed player's name */

/* Halo 2 fades the name over the player its viewer aims at: in over a quarter
second (256 steps, 34 a tick); when the aim leaves him for no one, out over a
second (9 a tick), and when it moves to another player, out over a quarter
second before the new name fades in. The name's opacity is that share to the
power 1.9, dimmed by the target's camouflage. This engine drew it whole at once
(and Halo CE's own count fades only the old centre-screen line).
Halo 2: kirklandsig/halo2-decompiled menus_and_screens/hud/player_marker_activity.cpp:91
player_name_update_target_fade @0x161f30 (k_name_switch_seconds 0.25,
k_name_fade_full 256), game_rules/game_engine_shared_rules.cpp:3512
player_name_get_opacity @0x159690 (k_label_fade_exponent 1.9); unchanged in the
title updates (TU1 @0x161ec0 / @0x159620, TU2 @0x162140 / @0x1598a0, TU3
@0x1635d0 / @0x15acd0). Not here: the name a dead viewer or a seated rider sees
(Halo 2's death and seat timers). */

#define H2_NAME_FADE_FULL 256

static struct
{
	long viewer;
	long target;
	long opacity;
} h2_name_fade[MAXIMUM_LOCAL_PLAYERS];

static long h2_hud_name_slot(long viewer_player_index)
{
	struct player_datum *viewer = player_try_and_get(viewer_player_index);
	long slot = viewer ? viewer->local_player_index : NONE;

	if (slot < 0 || slot >= MAXIMUM_LOCAL_PLAYERS)
		return NONE;
	if (h2_name_fade[slot].viewer != viewer_player_index)
	{
		h2_name_fade[slot].viewer = viewer_player_index;
		h2_name_fade[slot].target = NONE;
		h2_name_fade[slot].opacity = 0;
	}
	return slot;
}

/* (game_engine.c internal_rasterize_target_name, on the frame that counts a tick) */
void h2_hud_aimed_name_tick(long viewer_player_index, long target_player_index)
{
	extern boolean h2_rules_level(void);
	long slot, fast = (long)lroundf((real)H2_NAME_FADE_FULL / ((real)TICKS_PER_SECOND * 0.25f)),
		slow = (long)lroundf((real)H2_NAME_FADE_FULL / (real)TICKS_PER_SECOND);

	if (!h2_rules_level() || (slot = h2_hud_name_slot(viewer_player_index)) == NONE)
		return;
	if (h2_name_fade[slot].target != target_player_index)
	{
		if (h2_name_fade[slot].opacity > 0)
			h2_name_fade[slot].opacity = MAX(h2_name_fade[slot].opacity - (target_player_index == NONE ? slow : fast), 0);
		if (h2_name_fade[slot].opacity == 0)
			h2_name_fade[slot].target = target_player_index;
	}
	else
		h2_name_fade[slot].opacity = MIN(h2_name_fade[slot].opacity + fast, H2_NAME_FADE_FULL);
	if (getenv("HALO_H2_NAME_FADE_LOG"))
		platform_log("h2 name fade: tick %ld aimed %ld shown %ld opacity %ld/256 (drawn %.3f)", (long)game_time_get(),
			target_player_index == NONE ? -1L : (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(target_player_index),
			h2_name_fade[slot].target == NONE ? -1L : (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(h2_name_fade[slot].target),
			h2_name_fade[slot].opacity, powf((real)h2_name_fade[slot].opacity * (1.0f / H2_NAME_FADE_FULL), 1.9f));
}

/* (game_engine.c, each frame) TRUE on a Halo 2 level: its aimed name drawn
here, faded (or none) */
boolean h2_hud_aimed_name_draw(long viewer_player_index)
{
	extern boolean h2_rules_level(void);
	extern boolean hud_h2_draw_aimed_player_name_faded(long player_index, real opacity);
	struct player_datum *target;
	long slot;
	real opacity;

	if (!h2_rules_level())
		return FALSE;
	if ((slot = h2_hud_name_slot(viewer_player_index)) == NONE || h2_name_fade[slot].target == NONE ||
		h2_name_fade[slot].opacity <= 0 || !(target = player_try_and_get(h2_name_fade[slot].target)) || target->unit_index == NONE)
	{
		return TRUE;
	}
	opacity = powf((real)h2_name_fade[slot].opacity * (1.0f / H2_NAME_FADE_FULL), 1.9f);
	opacity *= 1.0f - PIN(unit_get(target->unit_index)->unit.active_camouflage, 0.0f, 1.0f);
	if (opacity > 0.0f)
		hud_h2_draw_aimed_player_name_faded(h2_name_fade[slot].target, opacity);
	return TRUE;
}

/* ---------- Halo 2's multiplayer events */

/* Halo 2's multiplayer events, as its multiplayer globals list them (mulg,
the runtime block's general, flavor and game type event blocks): each an
event of its kind told to an audience - the cause player, his team, the
effect player, his team, or everyone - as a line of its display string
(the players' names put in for #cause_player and #effect_player, the teams'
for #cause_team and #effect_team) and the announcer's line. Read from the
player's own map when a Halo 2 level's first event comes (MCC's shared.map:
the runtime block at mulg 0x8, its event blocks at 0x98 on, 0xA8 bytes an
event - event at 4, audience at 6, display string at 0xC, the English
sound's reference at 0x44 (the sound flags at 0x40); the texts the globals' language pack,
h2_cache_localized_string); nothing of Halo 2's is kept here. The event
numbers below are the tag's own (each entry's display string id names it:
gen_kill_melee_cause_player is general event 36; checked on the Xbox
shared.map and MCC's). Which a kill tells: h2_hud_player_killed. */
enum
{
	H2_HUD_EVENTS_GENERAL = 0,
	H2_HUD_EVENTS_FLAVOR,
	H2_HUD_EVENTS_SLAYER,
	H2_HUD_EVENTS_CTF,
	H2_HUD_EVENTS_ODDBALL,
	H2_HUD_EVENTS_KING,
	H2_HUD_EVENTS_JUGGERNAUT,
	H2_HUD_EVENTS_TERRITORIES,
	H2_HUD_EVENTS_ASSAULT,
	H2_HUD_EVENTS_KINDS,

	/* Halo 2's audiences */
	H2_HUD_AUDIENCE_CAUSE_PLAYER = 0,
	H2_HUD_AUDIENCE_CAUSE_TEAM,
	H2_HUD_AUDIENCE_EFFECT_PLAYER,
	H2_HUD_AUDIENCE_EFFECT_TEAM,
	H2_HUD_AUDIENCE_ALL,

	/* Halo 2's general events used here */
	H2_HUD_GENERAL_KILL = 0,
	H2_HUD_GENERAL_SUICIDE = 1,
	H2_HUD_GENERAL_KILL_TEAMMATE = 2,
	H2_HUD_GENERAL_KILLED_BY_UNKNOWN = 13,
	H2_HUD_GENERAL_KILL_FALLING = 34,
	H2_HUD_GENERAL_KILL_COLLISION = 35,
	H2_HUD_GENERAL_KILL_MELEE = 36,
	H2_HUD_GENERAL_KILL_STICKY = 41,
	H2_HUD_GENERAL_KILL_SNIPER = 42,
	H2_HUD_GENERAL_KILL_SNEAK_MELEE = 43,
	/* its flavor events */
	H2_HUD_FLAVOR_DOUBLE_KILL = 0,
	H2_HUD_FLAVOR_TRIPLE_KILL = 1,
	H2_HUD_FLAVOR_KILLTACULAR = 2,
	H2_HUD_FLAVOR_KILLING_SPREE = 3,
	H2_HUD_FLAVOR_RUNNING_RIOT = 4,
	H2_HUD_FLAVOR_BROKE_SPREE = 6,
	H2_HUD_FLAVOR_KILL_FRENZY = 7,
	H2_HUD_FLAVOR_KILLTROCITY = 8,
	H2_HUD_FLAVOR_KILLIMANJARO = 9,
	H2_HUD_FLAVOR_15_IN_A_ROW = 10,
	H2_HUD_FLAVOR_20_IN_A_ROW = 11,
	H2_HUD_FLAVOR_25_IN_A_ROW = 12,

	H2_HUD_MP_EVENTS = 192,
	H2_HUD_MP_EVENT_TEXT = 96,
	H2_HUD_MP_EVENT_SOUND = 96,
	H2_HUD_MP_STRING_IDS = 640,
	/* the weapons' prompts (a weap tag's ten message string ids, 0xCC on:
	h2_hud_weapon_message's H2_HUD_PROMPT_...) */
	H2_HUD_MP_WEAPONS = 40,
	H2_HUD_MP_WEAPON_MESSAGES = 10,
	H2_HUD_MP_PROMPT_TEXT = 96,

};

static void h2_hud_wide_append(wchar_t *out, long out_count, wchar_t const *text);
static void h2_hud_prompt_plain(wchar_t const *text, long count, wchar_t *out, long out_count);

struct h2_hud_mp_event
{
	unsigned char kind, audience;
	short event;
	unsigned long string_id;                /* (its display string, while read) */
	wchar_t text[H2_HUD_MP_EVENT_TEXT];     /* ("" none: a sound alone) */
	char sound[H2_HUD_MP_EVENT_SOUND];      /* (the English sound's tag name; "" none) */
};

static struct
{
	char level[64];             /* (the level read for; "" none) */
	long count;
	struct h2_hud_mp_event events[H2_HUD_MP_EVENTS];
	/* (the teams' names, "Red Team" and "Blue Team": the pack's "red" and "blue") */
	wchar_t team_names[2][32];
	/* the globals' player information's sneak forward speed (world units a
	second; 0 none read): a player's unit shows on the motion sensor moving
	1.05 times it or faster */
	float sneak_forward;
	/* the multiplayer globals' team colours (the universal block's, 0x10:
	red, blue, yellow, green, purple, orange, brown, pink, grey) */
	long team_color_count;
	float team_colors[16][3];
	/* the weapons' prompts: each weap tag of the map (its name's last part,
	"battle_rifle") and the pack's texts of its ten message string ids
	(0xCC: pickup, swap, pickup or dual, swap or dual, dual-only, picked
	up, singular quantity, plural quantity, switch-to, switch-to from ai),
	their glyphs kept (the private-use characters MCC's font draws as the
	buttons and the weapons' pictures); "" none */
	/* the dead player's state lines (the pack's strings of the names in
	h2_hud_state_names: "Respawn in #local_spawn_time", the lives left);
	"" none */
	wchar_t state_text[6][64];
	long weapon_count;
	struct h2_hud_mp_weapon
	{
		char name[32];
		unsigned long ids[H2_HUD_MP_WEAPON_MESSAGES];
		wchar_t text[H2_HUD_MP_WEAPON_MESSAGES][H2_HUD_MP_PROMPT_TEXT];
	} weapons[H2_HUD_MP_WEAPONS];
} h2_hud_mp;

/* (h2_hud_draw) a team's colour of Halo 2's multiplayer globals (FALSE: none read) */
static boolean h2_hud_mp_team_rgb(long team, real rgb[3])
{
	if (team < 0 || team >= h2_hud_mp.team_color_count)
		return FALSE;
	rgb[0] = h2_hud_mp.team_colors[team][0];
	rgb[1] = h2_hud_mp.team_colors[team][1];
	rgb[2] = h2_hud_mp.team_colors[team][2];
	return TRUE;
}

char const *cache_files_map_directory(void);
void game_engine_play_h2_announcement(char const *h2_name);

/* the announcer's lines of Halo 2's multiplayer events (flag taken, hill
moved, bomb armed...): the level's vessel of each (h2_sound.c), played
unspatialized one after another as the engine's own multiplayer sounds
are queued (game_engine_multiplayer_sounds.c: a line waits for the one
before, five at most). It was a stub here: every such line was silent */
long unspatialized_impulse_sound_new(long definition_index, real scale);
boolean h2_sound_script_sound(char const *h2_name, long *tag_index, real *seconds);

static struct
{
	char names[5][96];
	long count;
	long busy_until;
} h2_announcer;

static void h2_hud_spree_update(void);

void h2_hud_announcer_update(void)
{
	long now = game_time_get(), tag_index;
	real seconds;

	h2_hud_spree_update();
	/* (a new game or map: the game time went back) */
	if (h2_announcer.busy_until > now + 60 * 30)
		h2_announcer.busy_until = 0;
	while (h2_announcer.count > 0 && now >= h2_announcer.busy_until)
	{
		char name[96];

		memcpy(name, h2_announcer.names[0], sizeof(name));
		memmove(h2_announcer.names[0], h2_announcer.names[1], sizeof(h2_announcer.names[0]) * (size_t)(h2_announcer.count - 1));
		h2_announcer.count--;
		if (!h2_sound_script_sound(name, &tag_index, &seconds) || tag_index == NONE)
			continue;
		unspatialized_impulse_sound_new(tag_index, 1.0f);
		h2_announcer.busy_until = now + (long)(seconds * 30.0f) + 5;
		if (getenv("HALO_H2_EVENT_LOG"))
			platform_log("h2 hud: announcer line %s played (%.2f s)", name, seconds);
	}
}

void game_engine_play_h2_announcement(char const *h2_name)
{
	if (!h2_name || !h2_name[0])
		return;
	if (h2_announcer.count < (long)NUMBEROF(h2_announcer.names))
		snprintf(h2_announcer.names[h2_announcer.count++], sizeof(h2_announcer.names[0]), "%s", h2_name);
	h2_hud_announcer_update();
}

/* a pack string's UTF-8 as the game's characters, without Halo 2's medal
glyphs (its private-use characters, a font this engine has not) and the
spaces before the words */
static void h2_hud_mp_text(char const *words, wchar_t *out, long out_count)
{
	unsigned char const *in = (unsigned char const *)words;
	long length = 0;

	for (; *in && length < out_count - 1; in++)
	{
		unsigned long c = *in;

		if (c >= 0xE0 && in[1] && in[2])
			c = (c & 0x0F) << 12 | (in[1] & 0x3F) << 6 | (in[2] & 0x3F), in += 2;
		else if (c >= 0xC0 && in[1])
			c = (c & 0x1F) << 6 | (in[1] & 0x3F), in++;
		if (c >= 0xE000 && c <= 0xF8FF)
			continue;
		if (c == ' ' && length == 0)
			continue;
		out[length++] = (wchar_t)c;
	}
	out[length] = 0;
}

/* a pack string as wide characters, its glyphs kept (a prompt's) */
static void h2_hud_mp_text_glyphs(char const *words, wchar_t *out, long out_count)
{
	unsigned char const *in = (unsigned char const *)words;
	long length = 0;

	for (; *in && length < out_count - 1; in++)
	{
		unsigned long c = *in;

		if (c >= 0xE0 && in[1] && in[2])
			c = (c & 0x0F) << 12 | (in[1] & 0x3F) << 6 | (in[2] & 0x3F), in += 2;
		else if (c >= 0xC0 && in[1])
			c = (c & 0x1F) << 6 | (in[1] & 0x3F), in++;
		out[length++] = (wchar_t)c;
	}
	out[length] = 0;
}

/* the events read from a cache that has the multiplayer globals (FALSE: it
has not) */
/* the names of the dead player's state lines read (h2_hud_mp.state_text) */
static char const *const h2_hud_state_names[] = { "state_respawning_soon", "state_limited_lives_multiple", "state_limited_lives_single",
	/* (the game over: 3 won, 4 tied, 5 lost) */
	"state_game_over_won", "state_game_over_tied", "state_game_over_lost" };

static boolean h2_hud_mp_read(struct h2_cache *cache)
{
	static unsigned long const block_offsets[H2_HUD_EVENTS_KINDS] = { 0x98, 0xA0, 0xA8, 0xB0, 0xB8, 0xC8, 0xD8, 0xE0, 0xE8 };
	long tag = h2_cache_tag_find(cache, 'mulg', "multiplayer\\multiplayer_globals");
	struct h2_cache_tag mulg;
	unsigned long runtime, elements;
	long count, kind, k, index, left, misses;
	unsigned long wanted[H2_HUD_MP_STRING_IDS];
	long wanted_count = 0;

	if (tag == NONE || !h2_cache_tag_get(cache, tag, &mulg) || mulg.group_tag != 'mulg' ||
		!h2_cache_block(cache, mulg.address + 8, 0x540, &count, &runtime) || count < 1)
	{
		return FALSE;
	}
	h2_hud_mp.count = 0;
	/* the team colours */
	h2_hud_mp.team_color_count = 0;
	{
		unsigned long universal, colors;
		long count2, k;

		if (h2_cache_block(cache, mulg.address, 0x1C, &count2, &universal) && count2 > 0 &&
			h2_cache_block(cache, universal + 0x10, 12, &count2, &colors) && count2 > 0)
		{
			for (k = 0; k < count2 && k < 16; k++)
			{
				unsigned char const *p = h2_cache_at(cache, colors + 12 * (unsigned long)k, 12);

				if (!p)
					break;
				memcpy(h2_hud_mp.team_colors[k], p, 12);
				h2_hud_mp.team_color_count = k + 1;
			}
		}
	}
	/* (the globals' player information, matg 0x130: sneak forward at 0x3C
	- the player's crouched walk, 0.9 - after walking 0x24, run forward
	0x2C, run backward, run sideways, run acceleration) */
	{
		long i;

		for (i = 0; i < h2_cache_tag_count(cache); i++)
		{
			struct h2_cache_tag matg;
			long count2;
			unsigned long element;
			unsigned char const *p;

			if (!h2_cache_tag_get(cache, i, &matg) || matg.group_tag != 'matg')
				continue;
			if (h2_cache_block(cache, matg.address + 0x130, 0x50, &count2, &element) && count2 > 0 && (p = h2_cache_at(cache, element + 0x3C, 4)) != NULL)
			{
				float speed;

				memcpy(&speed, p, 4);
				if (speed > 0.0f && speed < 10.0f)
					h2_hud_mp.sneak_forward = speed;
			}
			break;
		}
	}
	for (kind = 0; kind < H2_HUD_EVENTS_KINDS; kind++)
	{
		if (!h2_cache_block(cache, runtime + block_offsets[kind], 0xA8, &count, &elements))
			continue;
		for (k = 0; k < count && h2_hud_mp.count < H2_HUD_MP_EVENTS; k++)
		{
			unsigned char const *e = h2_cache_at(cache, elements + 0xA8 * (unsigned long)k, 0xA8);
			struct h2_hud_mp_event *event = &h2_hud_mp.events[h2_hud_mp.count];
			long sound;

			if (!e)
				break;
			memset(event, 0, sizeof(*event));
			event->kind = (unsigned char)kind;
			event->event = (short)(e[4] | (e[5] << 8));
			event->audience = e[6];
			event->string_id = (unsigned long)e[0xC] | (unsigned long)e[0xD] << 8 | (unsigned long)e[0xE] << 16 | (unsigned long)e[0xF] << 24;
			sound = h2_cache_reference(cache, elements + 0xA8 * (unsigned long)k + 0x44);
			if (sound != NONE)
			{
				char const *name = h2_cache_tag_name(cache, sound);

				snprintf(event->sound, sizeof(event->sound), "%s", !strncmp(name, "sound\\", 6) ? name + 6 : name);
			}
			if (event->string_id && event->string_id != 0xFFFFFFFFUL && wanted_count < H2_HUD_MP_STRING_IDS)
				wanted[wanted_count++] = event->string_id;
			h2_hud_mp.count++;
		}
	}
	/* the weapons' prompts' string ids (weap 0xCC: the ten messages after
	the on-ground scales at 0xC4, 0xC8 - H2EK's item block, checked against
	shared.map's battle rifle: br_pickup, br_swap, -, -, -, br_picked_up,
	br_ammo_singular, br_ammo_plural, br_switch_to, br_swap_ai) */
	h2_hud_mp.weapon_count = 0;
	for (index = 0; index < h2_cache_tag_count(cache) && h2_hud_mp.weapon_count < H2_HUD_MP_WEAPONS; index++)
	{
		struct h2_cache_tag weap;
		struct h2_hud_mp_weapon *w = &h2_hud_mp.weapons[h2_hud_mp.weapon_count];
		char const *name, *slash;
		unsigned char const *p;
		long m;

		if (!h2_cache_tag_get(cache, index, &weap) || weap.group_tag != 'weap' || !(p = h2_cache_at(cache, weap.address + 0xCC, 4 * H2_HUD_MP_WEAPON_MESSAGES)))
			continue;
		name = h2_cache_tag_name(cache, index);
		slash = name ? strrchr(name, '\\') : NULL;
		if (!slash)
			continue;
		memset(w, 0, sizeof(*w));
		snprintf(w->name, sizeof(w->name), "%s", slash + 1);
		for (m = 0; m < H2_HUD_MP_WEAPON_MESSAGES; m++)
		{
			w->ids[m] = (unsigned long)p[4 * m] | (unsigned long)p[4 * m + 1] << 8 | (unsigned long)p[4 * m + 2] << 16 | (unsigned long)p[4 * m + 3] << 24;
			if (w->ids[m] && w->ids[m] != 0xFFFFFFFFUL && wanted_count < H2_HUD_MP_STRING_IDS)
				wanted[wanted_count++] = w->ids[m];
			else
				w->ids[m] = 0;
		}
		h2_hud_mp.weapon_count++;
	}
	/* their texts (the pack's strings with their ids), and the teams' names */
	h2_hud_mp.team_names[0][0] = h2_hud_mp.team_names[1][0] = 0;
	memset(h2_hud_mp.state_text, 0, sizeof(h2_hud_mp.state_text));
	left = wanted_count + 2 + (long)NUMBEROF(h2_hud_state_names);
	for (index = 0, misses = 0; left > 0 && index < 8192 && misses < 64; index++)
	{
		unsigned long id = 0xFFFFFFFFUL;
		char words[4 * H2_HUD_MP_EVENT_TEXT];
		boolean ok = h2_cache_localized_string(cache, 0, index, &id, words, sizeof(words));

		if (!ok)
		{
			/* (past the pack's end: no id read) */
			if (id == 0xFFFFFFFFUL)
				misses++;
			continue;
		}
		misses = 0;
		/* (the dead player's state lines, by their string ids' names) */
		{
			char name[48];
			long n;

			if (id != 0xFFFFFFFFUL && h2_cache_string(cache, id, name, sizeof(name)) && !strncmp(name, "state_", 6))
			{
				for (n = 0; n < (long)NUMBEROF(h2_hud_state_names); n++)
				{
					if (!strcmp(name, h2_hud_state_names[n]) && !h2_hud_mp.state_text[n][0])
						h2_hud_mp_text(words, h2_hud_mp.state_text[n], NUMBEROF(h2_hud_mp.state_text[n])), left--;
				}
			}
		}
		/* (the teams' names: the strings named red and blue) */
		if (!strcmp(words, "Red Team") && !h2_hud_mp.team_names[0][0])
			h2_hud_mp_text(words, h2_hud_mp.team_names[0], NUMBEROF(h2_hud_mp.team_names[0])), left--;
		else if (!strcmp(words, "Blue Team") && !h2_hud_mp.team_names[1][0])
			h2_hud_mp_text(words, h2_hud_mp.team_names[1], NUMBEROF(h2_hud_mp.team_names[1])), left--;
		for (k = 0; k < h2_hud_mp.count; k++)
		{
			if (h2_hud_mp.events[k].string_id == id && !h2_hud_mp.events[k].text[0])
			{
				/* (its picture kept: drawn at the line's start, the pictures above) */
				h2_hud_mp_text_glyphs(words, h2_hud_mp.events[k].text, H2_HUD_MP_EVENT_TEXT);
				left--;
			}
		}
		for (k = 0; k < h2_hud_mp.weapon_count; k++)
		{
			long m;

			for (m = 0; m < H2_HUD_MP_WEAPON_MESSAGES; m++)
			{
				if (h2_hud_mp.weapons[k].ids[m] == id && !h2_hud_mp.weapons[k].text[m][0])
				{
					h2_hud_mp_text_glyphs(words, h2_hud_mp.weapons[k].text[m], H2_HUD_MP_PROMPT_TEXT);
					left--;
				}
			}
		}
	}
	return h2_hud_mp.count > 0;
}

/* the level's events read once (shared.map, else the level's map) */
static void h2_hud_mp_load(void)
{
	char const *directory;
	struct h2_cache *cache;
	char why[160];
	boolean read = FALSE;
	long k, with_text = 0, with_sound = 0;
	short attempt;

	h2_hud_load();
	if (!h2_hud.loaded || !strcmp(h2_hud_mp.level, h2_hud.level))
		return;
	snprintf(h2_hud_mp.level, sizeof(h2_hud_mp.level), "%s", h2_hud.level);
	h2_hud_mp.count = 0;
	h2_hud_mp.sneak_forward = 0.0f;
	/* (perf: the maps folder found - a file opened to see - only when the
	level's events are read, not at every HUD draw) */
	directory = h2_maps_directory();
	if (!directory)
		return;
	/* (a multiplayer map's globals are shared.map's, read there: its sounds'
	references are that file's handles; a level's own otherwise) */
	for (attempt = 0; attempt < 2 && !read; attempt++)
	{
		if ((cache = h2_cache_open(directory, attempt == 0 ? "shared" : h2_hud.level, why, sizeof(why))) == NULL)
		{
			platform_log("h2 hud: %s: %s%s.map not read for the events: %s", h2_hud.level, directory,
				attempt == 0 ? "shared" : h2_hud.level, why);
			continue;
		}
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
		/* (the Vita, as the sound loader's reads, h2_sound.c: the map's
		inflated pieces to a budget, in the memory window - kept whole in
		the C heap, the walk over shared.map's tags and its strings ran out
		of it with a level loaded: insider.2's events had no text, 27 of
		the 40 weapons' prompts and none of their lines, and the pause
		screen's boxes were empty) */
		h2_cache_segment_memory(cache, h2_level_window_alloc, h2_level_window_free);
		h2_cache_segment_budget(cache, 2048UL * 1024UL);
#endif
		read = h2_hud_mp_read(cache);
		h2_cache_close(cache);
	}
	for (k = 0; k < h2_hud_mp.count; k++)
	{
		with_text += h2_hud_mp.events[k].text[0] != 0;
		with_sound += h2_hud_mp.events[k].sound[0] != 0;
	}
	platform_log("h2 hud: %s: %ld multiplayer events read (%ld with text, %ld with a sound); players show on the motion sensor from %.3f wu/s", h2_hud.level, h2_hud_mp.count, with_text, with_sound, 1.05f * h2_hud_mp.sneak_forward);
	{
		long w, m, with_prompt = 0;

		for (w = 0; w < h2_hud_mp.weapon_count; w++)
		{
			for (m = 0; m < H2_HUD_MP_WEAPON_MESSAGES; m++)
				with_prompt += h2_hud_mp.weapons[w].text[m][0] != 0;
		}
		platform_log("h2 hud: %s: %ld weapons' prompts read from the map's pack (%ld lines)", h2_hud.level, h2_hud_mp.weapon_count, with_prompt);
	}
	if (getenv("HALO_H2_EVENT_LOG"))
	{
		for (k = 0; k < h2_hud_mp.count; k++)
		{
			struct h2_hud_mp_event const *event = &h2_hud_mp.events[k];
			char text[6 * H2_HUD_MP_EVENT_TEXT];
			long i, n = 0;

			/* (other than ASCII as \uXXXX: the font's private-use glyphs seen) */
			for (i = 0; i < H2_HUD_MP_EVENT_TEXT && event->text[i]; i++)
				n += event->text[i] < 0x80 ? snprintf(text + n, sizeof(text) - n, "%c", (char)event->text[i]) :
					snprintf(text + n, sizeof(text) - n, "\\u%04X", (unsigned)event->text[i]);
			text[n] = 0;
			platform_log("h2 hud: event kind %d event %d audience %d: \"%s\" sound %s", event->kind, event->event, event->audience, text,
				event->sound[0] ? event->sound : "-");
		}
	}
}

/* (game_engine.c) a dead player's line on a Halo 2 level, as Halo 2 writes
it: "Respawn in 3" (its pack's state_respawning_soon, #local_spawn_time the
seconds left; Halo 2's own words where the pack has none, the Xbox's files).
FALSE: not a Halo 2 level (the engine's line then) */
boolean h2_hud_respawn_line(long seconds, wchar_t *out, long out_count)
{
	wchar_t number[16];
	wchar_t const *text;
	long i, n = 0;

	if (!h2_hud_motion_sensor(NULL, NULL) || out_count < 2)
		return FALSE;
	h2_hud_mp_load();
	text = h2_hud_mp.state_text[0][0] ? h2_hud_mp.state_text[0] : L"Respawn in #local_spawn_time";
	{
		char digits[16];
		long k;

		snprintf(digits, sizeof(digits), "%ld", seconds < 0 ? 0 : seconds);
		for (k = 0; digits[k] && k < (long)NUMBEROF(number) - 1; k++)
			number[k] = (wchar_t)digits[k];
		number[k] = 0;
	}
	for (i = 0; text[i] && n < out_count - 1; i++)
	{
		static wchar_t const token[] = L"#local_spawn_time";

		if (!wcsncmp(text + i, token, NUMBEROF(token) - 1))
		{
			long k;

			for (k = 0; number[k] && n < out_count - 1; k++)
				out[n++] = number[k];
			i += (long)NUMBEROF(token) - 2;
		}
		else
			out[n++] = text[i];
	}
	out[n] = 0;
	return TRUE;
}

/* (a level's load) the events read now: at the game's first event they cost
the game thread a second at the start of every game */
void h2_hud_mp_preload(void)
{
	h2_hud_mp_load();
}

static void h2_hud_mp_append(wchar_t *out, long out_count, wchar_t const *text)
{
	h2_hud_wide_append(out, out_count, text);
}

/* an event's line with its names put in */
/* (effect_team: the team #effect_team names - a flag's -; NONE the effect player's) */
/* (h2_hud_mp_event_named) the name an event's "#territory_name" stands for
while it is told ("" none) */
static wchar_t h2_hud_mp_extra_name[32];

static void h2_hud_mp_line(struct h2_hud_mp_event const *event, long cause_player_index, long effect_player_index, long effect_team, wchar_t *out, long out_count)
{
	wchar_t const *text = event->text;
	struct player_datum *cause = cause_player_index != NONE ? player_try_and_get(cause_player_index) : NULL;
	struct player_datum *effect = effect_player_index != NONE ? player_try_and_get(effect_player_index) : NULL;
	long length = 0;

	if (effect_team == NONE && effect)
		effect_team = effect->team_index;

	out[0] = 0;
	while (*text && length < out_count - 1)
	{
		wchar_t const *name = NULL;
		long skip = 0;

		if (!wcsncmp(text, L"#cause_player", 13))
			name = cause ? cause->name : L"", skip = 13;
		else if (!wcsncmp(text, L"#effect_player", 14))
			name = effect ? effect->name : L"", skip = 14;
		else if (!wcsncmp(text, L"#cause_team", 11))
			name = cause && cause->team_index >= 0 && cause->team_index < 2 ? h2_hud_mp.team_names[cause->team_index] : L"", skip = 11;
		else if (!wcsncmp(text, L"#effect_team", 12))
			name = effect_team >= 0 && effect_team < 2 ? h2_hud_mp.team_names[effect_team] : L"", skip = 12;
		else if (!wcsncmp(text, L"#territory_name", 15))
			name = h2_hud_mp_extra_name, skip = 15;
		if (name)
		{
			out[length] = 0;
			h2_hud_mp_append(out, out_count, name);
			length = (long)wcslen(out);
			text += skip;
		}
		else
			out[length++] = *text++;
	}
	out[length] = 0;
}

/* (motion_sensor.c) the slowest speed a player's unit moves at to show on
a Halo 2 level's motion sensor, world units a tick: 1.05 times the globals'
player information's sneak forward speed (a crouched walk shows not; a
unit with a player against the globals' 0x134 block's +0x3C times 1.05,
others against the HUD globals' minimum: Halo 2: kirklandsig/halo2-decompiled
menus_and_screens/hud/radar_blips.cpp:228 motion_sensor_object_moving @0x1a1d55). FALSE: not a Halo 2 level or none
read */
int h2_hud_motion_sensor_player_speed(real *per_tick)
{
	h2_hud_load();
	if (!h2_hud.loaded)
		return FALSE;
	h2_hud_mp_load();
	if (h2_hud_mp.sneak_forward <= 0.0f)
		return FALSE;
	if (per_tick)
		*per_tick = 1.05f * h2_hud_mp.sneak_forward / (real)TICKS_PER_SECOND;
	return TRUE;
}

/* (motion_sensor.c) whether a unit moves fast enough to show on a Halo 2
level's motion sensor, as Halo 2 decides it (Kirk's Halo 2 decompilation's
motion sensor): its speed a tick, a climb or fall counted a third, against
1.05 times the sneak speed for a player's unit (a crouched walk shows not)
and the HUD globals' slowest speed for others. FALSE: not a Halo 2 level
(this engine's test then) */
int h2_hud_motion_sensor_moving(long unit_index, real_vector3d const *velocity, boolean *moving)
{
	struct unit_datum *unit = unit_try_and_get(unit_index) ? unit_get(unit_index) : NULL;
	real minimum, speed;
	real_vector3d v;

	if (!unit || !h2_hud_motion_sensor(NULL, &minimum))
		return FALSE;
	if (unit->unit.player_index != NONE)
		h2_hud_motion_sensor_player_speed(&minimum);
	v = *velocity;
	v.k *= 0.33f;
	speed = magnitude3d(&v);
	*moving = (boolean)(speed >= minimum);
	return TRUE;
}

/* (game_engine.c) the line of one of Halo 2's events for one audience
(H2_HUD_AUDIENCE_...) - the game types' events this engine's own game
engines raise as their messages (a flag taken, a hill moved, the ball
picked up), each told to a player as this engine routes it; effect_team the
flag's team (NONE: the effect player's). FALSE: no such line (this engine's
text stands) */
int h2_hud_mp_event_line(int kind, int event, int audience, long cause_player_index, long effect_player_index, long effect_team,
	wchar_t *out, long out_count)
{
	long k;

	h2_hud_mp_load();
	for (k = 0; k < h2_hud_mp.count; k++)
	{
		struct h2_hud_mp_event const *e = &h2_hud_mp.events[k];

		if (e->kind == kind && e->event == event && e->audience == audience)
		{
			h2_hud_mp_line(e, cause_player_index, effect_player_index, effect_team, out, out_count);
			return TRUE;
		}
	}
	return FALSE;
}

/* (h2_assault.c) the announcer's line of one of Halo 2's events for one
audience (NULL: none) */
char const *h2_hud_mp_event_audience_sound(int kind, int event, int audience)
{
	long k;

	h2_hud_mp_load();
	for (k = 0; k < h2_hud_mp.count; k++)
	{
		struct h2_hud_mp_event const *e = &h2_hud_mp.events[k];

		if (e->kind == kind && e->event == event && e->audience == audience)
			return e->sound[0] ? e->sound : NULL;
	}
	return NULL;
}

/* (game_engine_multiplayer_sounds.c) the announcer's line of one of Halo
2's events, any audience's (NULL: none) */
char const *h2_hud_mp_event_sound(int kind, int event)
{
	long k;

	h2_hud_mp_load();
	for (k = 0; k < h2_hud_mp.count; k++)
	{
		struct h2_hud_mp_event const *e = &h2_hud_mp.events[k];

		if (e->kind == kind && e->event == event && e->sound[0])
			return e->sound;
	}
	return NULL;
}

/* (game_engine.c) a Halo 2 multiplayer event (kind H2_HUD_EVENTS_..., the
block's event number) told as Halo 2 tells it: each local player the line
of the most particular audience he is in - his own as the cause or effect
player, else his team's (a team game's, not as the player it names), else
everyone's -, and the announcer's line of the audience's event once if a
local player is in it. cause/effect NONE where the event has none. */
void h2_hud_mp_event(int kind, int event, long cause_player_index, long effect_player_index)
{
	short local;
	char const *sound = NULL;
	boolean teams = game_engine_has_teams();
	struct player_datum *cause = cause_player_index != NONE ? player_try_and_get(cause_player_index) : NULL;
	struct player_datum *effect = effect_player_index != NONE ? player_try_and_get(effect_player_index) : NULL;

	h2_hud_mp_load();
	if (!h2_hud_mp.count)
		return;
	for (local = 0; local < 4; local++)
	{
		long player_index = local_player_get_player_index(local);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		unsigned char audiences[5];
		long audience_count = 0, a, k;
		struct h2_hud_mp_event const *found = NULL;

		if (!player)
			continue;
		if (cause && player_index == cause_player_index)
			audiences[audience_count++] = H2_HUD_AUDIENCE_CAUSE_PLAYER;
		if (effect && player_index == effect_player_index)
			audiences[audience_count++] = H2_HUD_AUDIENCE_EFFECT_PLAYER;
		if (teams && cause && player_index != cause_player_index && player_index != effect_player_index && player->team_index == cause->team_index)
			audiences[audience_count++] = H2_HUD_AUDIENCE_CAUSE_TEAM;
		if (teams && effect && player_index != cause_player_index && player_index != effect_player_index && player->team_index == effect->team_index)
			audiences[audience_count++] = H2_HUD_AUDIENCE_EFFECT_TEAM;
		audiences[audience_count++] = H2_HUD_AUDIENCE_ALL;
		for (a = 0; a < audience_count && !found; a++)
		{
			for (k = 0; k < h2_hud_mp.count && !found; k++)
			{
				struct h2_hud_mp_event const *e = &h2_hud_mp.events[k];

				if (e->kind == kind && e->event == event && e->audience == audiences[a])
					found = e;
			}
		}
		if (!found)
			continue;
		if (found->text[0])
		{
			wchar_t line[256];

			h2_hud_mp_line(found, cause_player_index, effect_player_index, NONE, line, NUMBEROF(line));
			if (line[0])
				hud_print_message(local, line);
			if (getenv("HALO_H2_EVENT_LOG"))
			{
				char text[256];
				long i;

				for (i = 0; i < 255 && line[i]; i++)
					text[i] = line[i] < 0x80 ? (char)line[i] : '?';
				text[i] = 0;
				platform_log("h2 hud: event kind %d event %d to local player %d (audience %d): \"%s\"%s%s", kind, event, (int)local,
					(int)found->audience, text, found->sound[0] ? " sound " : "", found->sound[0] ? found->sound : "");
			}
		}
		if (found->sound[0] && !sound)
			sound = found->sound;
	}
	if (sound)
	{
		if (getenv("HALO_H2_EVENT_LOG"))
		{
			extern long h2_sound_vessel(char const *h2_name);

			platform_log("h2 hud: event kind %d event %d: announcer %s (%s)", kind, event, sound, h2_sound_vessel(sound) != NONE ? "in the level" : "NOT IN THE LEVEL");
		}
		game_engine_play_h2_announcement(sound);
	}
}

/* (h2_territories.c) the number of Halo 2's multiplayer events read for
the level (0: none - not a Halo 2 level, or no multiplayer globals) */
long h2_hud_mp_event_count(void)
{
	h2_hud_mp_load();
	return h2_hud_mp.count;
}

/* (h2_territories.c) a Halo 2 multiplayer event told as above, its
"#territory_name" the name given (the territories' events) */
void h2_hud_mp_event_named(int kind, int event, long cause_player_index, long effect_player_index, wchar_t const *name)
{
	long i;

	for (i = 0; name && name[i] && i < (long)NUMBEROF(h2_hud_mp_extra_name) - 1; i++)
		h2_hud_mp_extra_name[i] = name[i];
	h2_hud_mp_extra_name[i] = 0;
	h2_hud_mp_event(kind, event, cause_player_index, effect_player_index);
	h2_hud_mp_extra_name[0] = 0;
}

/* each player's kills in a row at the last tick (game_statistics.c has the
dead player's at 0 by the time game_engine_player_killed runs; his broken
spree is told from this): h2_hud_announcer_update keeps it */
static short h2_hud_spree_last[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];

static void h2_hud_spree_update(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (!player_data)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

		if (absolute >= 0 && absolute < (long)NUMBEROF(h2_hud_spree_last))
			h2_hud_spree_last[absolute] = player->statistics.kills_in_a_row;
	}
}

/* (h2_hud_kill_told) a Halo 2 level's kill told as Halo 2 tells it, from
the events the multiplayer globals list (read from the retail maps: the
general list's gen_kill_*, gen_killed_by_falling, gen_killed_by_unknown,
gen_suicide, gen_kill_teammate; the flavor list's double_kill ..
killimanjaro, killing_spree, running_riot, 15_kills, 20_kills, 25_kills,
broke_killing_spree) and Halo 2's published medal rules (a chain of kills
each within 4 s of the last: 2 a Double Kill up to 7 and more a
Killimanjaro; kills without dying: 5, 10, 15, 20 and 25). The kill's own
line by the dead unit's last damage (units.c's marks: the category in the
low byte, bit 8 a stuck grenade's detonation, bit 9 a melee from behind):
a melee's, a vehicle's (a splatter), a sniper's, a stick's, a fall's, no
one's. Then each flavor that applies - the chain's, the spree's, the dead
player's spree of 5 or more broken - in that order; the announcer queues
their lines. */
/* ---------- the pictures at the start of the lines

Halo 2's kill and flavor lines start with a picture: its multiplayer
globals' strings do (the text of "You stuck #effect_player" its first
character U+E048, "Double kill!" U+E038, a beat down U+E046...: the
private-use characters of its HUD font file from U+E030, each medal's
own picture in its colours). Kirk's Halo 2 decompilation's HUD draws no
medals of its own: the messages' line is where they are seen, the line's
picture then its words. Each drawn here from the font file in its own
colours at the line's size (hud_messaging.c, before the words); a line's
picture with no font file is left out. */
enum
{
	H2_HUD_PICTURE_FIRST = 0xE030,
	H2_HUD_PICTURES = 0x80,
	H2_HUD_PICTURE_PAGE = 1024,
	/* (a full screen's lines and a split screen's are two sizes) */
	H2_HUD_PICTURE_PAGES = 2,
};

/* The pictures are made at the display's pixels, as the words beside them
are (h2_font.c's atlas): each resampled once to the size it is
drawn at there - `scale` of the display's pixels a pixel of the file -, on
a page of that size, and drawn a texel a pixel on whole pixels. (The file
has them at one size, whatever the font's.) */
static struct h2_hud_picture_page
{
	char level[64];                     /* (the level the page was made for) */
	boolean tried;
	real scale;                         /* (the display's pixels a pixel of the file) */
	unsigned long used;
	struct bitmap_data *page;
	unsigned short page_width, page_height;
	/* (on the page, the display's pixels) */
	short x[H2_HUD_PICTURES], y[H2_HUD_PICTURES], width[H2_HUD_PICTURES], height[H2_HUD_PICTURES];
} h2_hud_pictures[H2_HUD_PICTURE_PAGES];

static void h2_hud_picture_page_let_go(struct h2_hud_picture_page *pictures)
{
	if (pictures->page)
	{
		rasterizer_bitmap_delete(pictures->page);
		free(pictures->page);
	}
	pictures->page = NULL;
	pictures->tried = FALSE;
	pictures->level[0] = 0;
}

static void h2_hud_pictures_let_go(void)
{
	long k;

	for (k = 0; k < H2_HUD_PICTURE_PAGES; k++)
		h2_hud_picture_page_let_go(&h2_hud_pictures[k]);
}

/* the pictures at `scale` on one page (made once a level and size, the
page least lately drawn from let go for a new size): NULL none */
static struct h2_hud_picture_page const *h2_hud_pictures_page(real scale)
{
	static unsigned long uses;
	struct h2_hud_picture_page *pictures = NULL;
	unsigned char *page;
	long k, x = 1, y = 1, row = 0, made = 0;
	/* (a page for the largest sizes - a 2160-line display's from the Xbox
	disc's file - is twice as wide) */
	unsigned short width = scale > 2.6f ? 2 * H2_HUD_PICTURE_PAGE : H2_HUD_PICTURE_PAGE, height;

	for (k = 0; k < H2_HUD_PICTURE_PAGES; k++)
	{
		if (h2_hud_pictures[k].tried && strcmp(h2_hud_pictures[k].level, h2_hud.level))
			h2_hud_picture_page_let_go(&h2_hud_pictures[k]);
		if (h2_hud_pictures[k].tried && fabs(h2_hud_pictures[k].scale - scale) < 0.001f)
			pictures = &h2_hud_pictures[k];
	}
	if (pictures)
	{
		pictures->used = ++uses;
		return pictures->page ? pictures : NULL;
	}
	pictures = &h2_hud_pictures[0];
	for (k = 1; k < H2_HUD_PICTURE_PAGES; k++)
	{
		if (pictures->tried && (!h2_hud_pictures[k].tried || h2_hud_pictures[k].used < pictures->used))
			pictures = &h2_hud_pictures[k];
	}
	h2_hud_picture_page_let_go(pictures);
	pictures->tried = TRUE;
	pictures->scale = scale;
	pictures->used = ++uses;
	snprintf(pictures->level, sizeof(pictures->level), "%s", h2_hud.level);
	if (!(page = calloc((size_t)width * width, 4)))
		return NULL;
	for (k = 0; k < H2_HUD_PICTURES; k++)
	{
		short w = 0, h = 0, line;
		unsigned char *glyph = h2_font_glyph_bgra_scaled(H2_HUD_PICTURE_FIRST + k, scale, &w, &h);

		pictures->width[k] = 0;
		if (!glyph)
			continue;
		if (x + w + 1 > width)
		{
			x = 1;
			y += row + 1;
			row = 0;
		}
		if (w + 2 > width || y + h + 1 > width)
		{
			free(glyph);
			continue;
		}
		for (line = 0; line < h; line++)
			memcpy(page + 4 * ((y + line) * width + x), glyph + 4 * line * w, (size_t)w * 4);
		free(glyph);
		pictures->x[k] = (short)x;
		pictures->y[k] = (short)y;
		pictures->width[k] = w;
		pictures->height[k] = h;
		x += w + 1;
		row = h > row ? h : row;
		made++;
	}
	for (height = 1; height < y + row + 1; height *= 2)
		;
	if (made)
	{
		struct bitmap_data *bitmap = malloc(sizeof(*bitmap));
		void *copy = NULL;
		boolean ok = FALSE;

		if (bitmap)
		{
			memset(bitmap, 0, sizeof(*bitmap));
			bitmap->signature = BITMAP_GROUP_TAG;
			bitmap->width = (short)width;
			bitmap->height = (short)height;
			bitmap->depth = 1;
			bitmap->type = 0;
			bitmap->format = 11;                /* (A8R8G8B8, linear) */
			bitmap->flags = FLAG(0);            /* (power of two) */
			bitmap->tag_index = NONE;
			bitmap->cache_block_index = NONE;
			bitmap->base_address = (unsigned long)(__UINTPTR_TYPE__)h2_heap_address_for(page, (size_t)width * height * 4, &copy);
			platform_contiguous_side_begin();
			ok = bitmap->base_address && rasterizer_bitmap_new(bitmap) && bitmap->hardware_format;
			if (ok)
				rasterizer_bitmap_changed(bitmap);
			platform_contiguous_side_end();
			bitmap->base_address = XBOX_NULL;
			if (copy)
				h2_heap_free(copy);
			if (!ok)
				free(bitmap);
			else
			{
				pictures->page = bitmap;
				pictures->page_width = width;
				pictures->page_height = height;
			}
		}
	}
	free(page);
	platform_log("h2 hud: %s: %ld of the lines' pictures made from Halo 2's font file at %.3f of its size (%s)", h2_hud.level, made,
		scale, pictures->page ? "drawn at the lines' starts" : "none drawn");
	return pictures->page ? pictures : NULL;
}

/* (hud_messaging.c) a line's picture (c: its first character) drawn from
x, its line's top `top`, in font `font_index`, at alpha: the pixels it
takes across (the words go on after them); 0 if c is no picture or none is
drawn (-1: c a picture with none to draw - left out) */
short h2_hud_message_picture(wchar_t c, long font_index, short x, short top, short line_height, real alpha)
{
	long k = (long)c - H2_HUD_PICTURE_FIRST;
	struct h2_hud_picture_page const *pictures;
	real pixels = (real)halo_screen_pixel_scale(), scale, unit, w, h, x0, y0;

	if (c < 0xE000 || c > 0xF8FF)
		return 0;
	if (!(pixels > 0.0f && pixels < 16.0f))
		pixels = 1.0f;
	unit = 1.0f / pixels;
	if (k < 0 || k >= H2_HUD_PICTURES || (scale = h2_font_file_scale(font_index)) <= 0.0f ||
		!(pictures = h2_hud_pictures_page(scale * pixels)) || !pictures->width[k])
	{
		return -1;
	}
	/* (the display's pixels: the picture's own there, from a whole one,
	in the middle of the line's height) */
	w = (real)pictures->width[k];
	h = (real)pictures->height[k];
	x0 = h2_hud_floor((real)x * pixels + 0.5f);
	y0 = h2_hud_floor(((real)top + 0.5f * (real)line_height) * pixels - 0.5f * h + 0.5f);
	h2_hud_quad_blend(pictures->page, x0 * unit, y0 * unit, (x0 + w) * unit, (y0 + h) * unit,
		(real)pictures->x[k] / (real)pictures->page_width, (real)pictures->y[k] / (real)pictures->page_height,
		(real)(pictures->x[k] + pictures->width[k]) / (real)pictures->page_width,
		(real)(pictures->y[k] + pictures->height[k]) / (real)pictures->page_height,
		(pixel32)((unsigned long)(PIN(alpha, 0.0f, 1.0f) * 255.0f + 0.5f) << 24 | 0xFFFFFFUL), 0);
	/* (the words go on after it, the 480 lines' units) */
	return (short)(w * unit + 0.5f);
}

void h2_hud_player_killed(long killing_player_index, long killing_object_index, long dead_player_index, int friendly_fire,
	short multiple_kills, short kills_in_a_row, short victim_kills_in_a_row)
{
	struct player_datum *dead = dead_player_index != NONE ? player_try_and_get(dead_player_index) : NULL;
	struct unit_datum *dead_unit = dead && dead->unit_index != NONE ? unit_try_and_get(dead->unit_index) : NULL;
	short marks = dead_unit ? dead_unit->unit.last_damage_category : 0;
	short category = (short)(marks & 0xFF);
	int event = H2_HUD_GENERAL_KILL;

	(void)killing_object_index;
	if (!dead)
		return;
	if (killing_player_index == NONE)
	{
		event = category == H2_HUD_DAMAGE_FALLING ? H2_HUD_GENERAL_KILL_FALLING : H2_HUD_GENERAL_KILLED_BY_UNKNOWN;
		h2_hud_mp_event(H2_HUD_EVENTS_GENERAL, event, NONE, dead_player_index);
		return;
	}
	if (killing_player_index == dead_player_index)
	{
		h2_hud_mp_event(H2_HUD_EVENTS_GENERAL, H2_HUD_GENERAL_SUICIDE, dead_player_index, dead_player_index);
		return;
	}
	if (friendly_fire)
	{
		h2_hud_mp_event(H2_HUD_EVENTS_GENERAL, H2_HUD_GENERAL_KILL_TEAMMATE, killing_player_index, dead_player_index);
		return;
	}
	if (marks & 0x100)
		event = H2_HUD_GENERAL_KILL_STICKY;
	else if (category == H2_HUD_DAMAGE_MELEE)
		event = (marks & 0x200) ? H2_HUD_GENERAL_KILL_SNEAK_MELEE : H2_HUD_GENERAL_KILL_MELEE;
	else if (category == H2_HUD_DAMAGE_VEHICLE)
		event = H2_HUD_GENERAL_KILL_COLLISION;
	else if (category == H2_HUD_DAMAGE_SNIPER)
		event = H2_HUD_GENERAL_KILL_SNIPER;
	h2_hud_mp_event(H2_HUD_EVENTS_GENERAL, event, killing_player_index, dead_player_index);
	if (getenv("HALO_H2_EVENT_LOG"))
		platform_log("h2 hud: kill by %08lx of %08lx: category %d marks %x -> event %d, chain %d streak %d victim's %d",
			(unsigned long)killing_player_index, (unsigned long)dead_player_index, (int)category, (unsigned)marks, event,
			(int)multiple_kills, (int)kills_in_a_row, (int)victim_kills_in_a_row);
	/* (one flavor a kill, as Kirk's Halo 2 decompilation has its kill tell
	one: the chain's if there is one, else the spree's - 5, 10, 15, 20 and
	every 5 after -, else the dead player's broken spree) */
	{
		static int const chain[] = { H2_HUD_FLAVOR_DOUBLE_KILL, H2_HUD_FLAVOR_TRIPLE_KILL, H2_HUD_FLAVOR_KILLTACULAR,
			H2_HUD_FLAVOR_KILL_FRENZY, H2_HUD_FLAVOR_KILLTROCITY, H2_HUD_FLAVOR_KILLIMANJARO };
		int flavor = NONE;

		if (multiple_kills >= 2)
			flavor = chain[MIN(multiple_kills, 7) - 2];
		else if (kills_in_a_row == 5)
			flavor = H2_HUD_FLAVOR_KILLING_SPREE;
		else if (kills_in_a_row == 10)
			flavor = H2_HUD_FLAVOR_RUNNING_RIOT;
		else if (kills_in_a_row == 15)
			flavor = H2_HUD_FLAVOR_15_IN_A_ROW;
		else if (kills_in_a_row == 20)
			flavor = H2_HUD_FLAVOR_20_IN_A_ROW;
		else if (kills_in_a_row > 20 && kills_in_a_row % 5 == 0)
			flavor = H2_HUD_FLAVOR_25_IN_A_ROW;
		else if (victim_kills_in_a_row >= 5)
			flavor = H2_HUD_FLAVOR_BROKE_SPREE;
		if (flavor != NONE)
			h2_hud_mp_event(H2_HUD_EVENTS_FLAVOR, flavor, killing_player_index, dead_player_index);
	}
}

/* (game_engine.c game_engine_player_killed) a player's death on a Halo 2
level is told Halo 2's way instead of the engine's Halo CE lines, medal
icons and announcer (TRUE: told, the caller says nothing more); on a Halo
CE level FALSE and the engine's own stand. The killer's chain and spree
are game_statistics.c's, this kill counted; the dead player's spree the
last tick's. */
boolean h2_hud_kill_told(long killing_player_index, long killing_object_index, long dead_player_index, boolean friendly_fire)
{
	extern boolean h2_rules_level(void);
	struct player_datum *killer = killing_player_index != NONE ? player_try_and_get(killing_player_index) : NULL;
	long dead_absolute = dead_player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(dead_player_index) : NONE;
	short victim_spree = dead_absolute >= 0 && dead_absolute < (long)NUMBEROF(h2_hud_spree_last) ? h2_hud_spree_last[dead_absolute] : 0;

	/* (a Halo 3 level's: its own events, medals and announcer, h3_medals.c) */
	{
		extern boolean h3_medals_level(void);
		extern boolean h3_medals_kill_told(long, long, long, boolean);

		if (game_engine && !h2_rules_level() && h3_medals_level())
			return h3_medals_kill_told(killing_player_index, killing_object_index, dead_player_index, friendly_fire);
	}
	if (!h2_rules_level() || !game_engine)
		return FALSE;
	if (dead_absolute >= 0 && dead_absolute < (long)NUMBEROF(h2_hud_spree_last))
		h2_hud_spree_last[dead_absolute] = 0;
	/* (the carnage report's medal counts, by the same rules: h2_medals.c;
	the dead unit's marks read before the kill is told) */
	{
		struct player_datum *dead = dead_player_index != NONE ? player_try_and_get(dead_player_index) : NULL;
		struct unit_datum *dead_unit = dead && dead->unit_index != NONE ? unit_try_and_get(dead->unit_index) : NULL;

		if (!getenv("HALO_H2_NO_MEDAL_COUNTS"))
			h2_medals_player_killed(killing_player_index, dead_player_index, friendly_fire,
				killer ? killer->statistics.multiple_kills : 0, killer ? killer->statistics.kills_in_a_row : 0,
				dead_unit ? dead_unit->unit.last_damage_category : 0);
		if (!getenv("HALO_H2_NO_MEDAL_COUNTS"))
			h2_medals_kill_extras(killing_player_index, dead_player_index, friendly_fire, victim_spree);
	}
	/* (Halo 2's betrayal boot, the host's: h2_betrayal.c) */
	{
		extern void h2_betrayal_player_killed(long, long, boolean);

		h2_betrayal_player_killed(killing_player_index, dead_player_index, friendly_fire);
	}
	h2_hud_player_killed(killing_player_index, killing_object_index, dead_player_index, friendly_fire,
		killer ? killer->statistics.multiple_kills : 0, killer ? killer->statistics.kills_in_a_row : 0, victim_spree);
	return TRUE;
}

/* the words' entry of a weapon definition (NONE: not Halo 2's) */
static long h2_hud_weapon_entry(long definition_index)
{
	static char const prefix[] = "h2\\weapons\\";
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;
	long k;

	if (!name || strncmp(name, prefix, sizeof(prefix) - 1))
		return NONE;
	for (k = 0; k < H2_HUD_WEAPON_WORD_COUNT; k++)
	{
		if (!strcmp(name + sizeof(prefix) - 1, h2_hud_weapon_words[k].tag))
			return k;
	}
	return NONE;
}

/* (hud.c, hud_messaging.c) a Halo 2 weapon's name in its prompts ("Battle
Rifle"; NULL: not one of Halo 2's) */
wchar_t const *h2_hud_weapon_name(long definition_index)
{
	long k = h2_hud_weapon_entry(definition_index);

	if (k == NONE)
		return NULL;
	h2_hud_localization_read();
	return h2_hud_weapon_words[k].name;
}

/* (wide strings joined: no wide printf's conversions to trust) */
static void h2_hud_wide_append(wchar_t *out, long out_count, wchar_t const *text)
{
	long length = 0;

	while (length < out_count - 1 && out[length])
		length++;
	while (length < out_count - 1 && text && *text)
		out[length++] = *text++;
	out[length] = 0;
}

static void h2_hud_ascii_append(wchar_t *out, long out_count, char const *text)
{
	wchar_t wide[64];
	long i;

	for (i = 0; i < (long)NUMBEROF(wide) - 1 && text[i]; i++)
		wide[i] = (wchar_t)(unsigned char)text[i];
	wide[i] = 0;
	h2_hud_wide_append(out, out_count, wide);
}

/* (hud_messaging.c) a Halo 2 weapon's pickup line: "Picked up a Battle
Rifle", or with ammunition "Picked up 12 rounds for Battle Rifle"; FALSE if
it is not one of Halo 2's */
int h2_hud_weapon_pickup_text(long definition_index, long count, int ammunition, wchar_t *out, long out_count)
{
	long k = h2_hud_weapon_entry(definition_index);
	wchar_t const *pack;
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;

	/* (a Halo 3 level's weapon: the map's own line for it, not its
	stand-in's) */
	if (name && !strncmp(name, "h2\\weapons\\h3_", 14))
		return h3_forge_ui_weapon_line(name + 14, count, ammunition != 0, out, (int)out_count);
	if (k == NONE || out_count < 2)
		return FALSE;
	/* (the map's own lines first: picked up, the singular and plural
	quantity messages - "Picked up \ue422 rounds for Battle Rifle") */
	if ((pack = h2_hud_weapon_message(definition_index, !ammunition ? H2_HUD_PROMPT_PICKED_UP :
		count == 1 ? H2_HUD_PROMPT_AMMO_SINGULAR : H2_HUD_PROMPT_AMMO_PLURAL)) != NULL)
	{
		h2_hud_prompt_plain(pack, count, out, out_count);
		if (getenv("HALO_H2_EVENT_LOG"))
		{
			char text[128];
			long i;

			for (i = 0; i < 127 && out[i]; i++)
				text[i] = out[i] < 0x80 ? (char)out[i] : '?';
			text[i] = 0;
			platform_log("h2 hud: pickup line from the map's pack: \"%s\"", text);
		}
		return TRUE;
	}
	h2_hud_localization_read();
	out[0] = 0;
	if (!ammunition)
		h2_hud_wide_append(out, out_count, h2_hud_weapon_words[k].picked_up);
	else
	{
		int plural = count != 1;
		char number[16];

		snprintf(number, sizeof(number), "%ld", count);
		if (h2_hud_weapon_words[k].ammo_after[plural][0])
		{
			h2_hud_wide_append(out, out_count, h2_hud_weapon_words[k].ammo_before[plural]);
			h2_hud_ascii_append(out, out_count, number);
			h2_hud_wide_append(out, out_count, h2_hud_weapon_words[k].ammo_after[plural]);
		}
		else
		{
			h2_hud_ascii_append(out, out_count, "Picked up ");
			h2_hud_ascii_append(out, out_count, number);
			h2_hud_ascii_append(out, out_count, plural ? " rounds for " : " round for ");
			h2_hud_wide_append(out, out_count, h2_hud_weapon_words[k].name);
		}
	}
	return TRUE;
}

/* (hud.c, hud_messaging.c) one of a Halo 2 weapon's prompts as the player's
own map has it (the weap tag's message string ids, the globals' language
pack's texts: "\ue47c \ue45a to swap for \ue112" - MCC's font draws
U+E47C as the hold verb, U+E448..U+E46A as the buttons, U+E1xx as the
weapon's picture, U+E422 a count): which H2_HUD_PROMPT_...; NULL where the
weapon is not Halo 2's or the map has no such line */
wchar_t const *h2_hud_weapon_message(long definition_index, int which)
{
	long k = h2_hud_weapon_entry(definition_index), w;

	if (k == NONE || which < 0 || which >= H2_HUD_MP_WEAPON_MESSAGES)
		return NULL;
	h2_hud_mp_load();
	for (w = 0; w < h2_hud_mp.weapon_count; w++)
	{
		if (!strcmp(h2_hud_mp.weapons[w].name, h2_hud_weapon_words[k].tag))
			return h2_hud_mp.weapons[w].text[which][0] ? h2_hud_mp.weapons[w].text[which] : NULL;
	}
	return NULL;
}

/* (hud_messaging.c) a weapon object's definition (NONE: no such weapon) */
long h2_hud_weapon_object_definition(long weapon_index)
{
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;

	return weapon ? weapon->definition_index : NONE;
}

/* a Halo 2 weapon's prompt line or lines in this engine's custom message
form: the hold verb "Hold", the action button "%action", the switch weapon
button "%rotate-weapons" (drawn as the player's own button or key), the
weapon's picture Halo 2's font's (its name where that font has none), a new line "|n"; buttons=FALSE: the words after
the first button only (a line that follows this engine's own button) */
/* (HALO_H2_PROMPT_NAMES=1: the weapon's name in its prompt, not its
picture) */
static boolean h2_hud_prompt_names(void)
{
	char const *value = getenv("HALO_H2_PROMPT_NAMES");

	return value && atoi(value) != 0;
}

/* the dual wield line's button: the switch weapon button, drawn as the
player's own, or the keyboard's own left hand key while the prompts show
keys (halo2_mode.c) */
static short h2_hud_prompt_player;

static wchar_t const *h2_hud_dual_button(short local_player_index)
{
	boolean halo2_mode_controls_dual_prompt(short local_player_index, wchar_t *text, long count);
	static wchar_t key[40];

	return halo2_mode_controls_dual_prompt(local_player_index, key, NUMBEROF(key)) ? key : L"%rotate-weapons";
}

/* the prompt's buttons ("%action", "%rotate-weapons") as the player's own
keys ("[E]") while his prompts show the keyboard's, as the dual wield line's
key (input_abstraction_port_icon_key, for the prompt's own player: a custom
message's icons are drawn for the player whose menus were drawn last, the
second player's in split screen, whose prompts never show keys) */
static void h2_hud_prompt_keys(short local_player_index, wchar_t *text, long count)
{
	boolean input_abstraction_port_icon_key(short local_player_index, short icon_type, boolean menus, wchar_t *text, long count);
	static struct { wchar_t const *name; short icon; } const buttons[] =
	{
		{ L"%action", 18 }, /* (the action icon) */
		{ L"%rotate-weapons", 24 }, /* (the switch weapon icon) */
	};
	wchar_t result[256], key[48];
	long in = 0, length = 0, b, n;

	for (b = 0; b < (long)NUMBEROF(buttons); b++)
	{
		if (wcsstr(text, buttons[b].name))
			break;
	}
	if (b == (long)NUMBEROF(buttons))
		return;
	while (text[in] && length < (long)NUMBEROF(result) - 1)
	{
		for (b = 0; b < (long)NUMBEROF(buttons); b++)
		{
			n = (long)wcslen(buttons[b].name);
			if (!wcsncmp(text + in, buttons[b].name, (size_t)n) &&
				input_abstraction_port_icon_key(local_player_index, buttons[b].icon, FALSE, key, NUMBEROF(key)))
			{
				long k;

				for (k = 0; key[k] && length < (long)NUMBEROF(result) - 1; k++)
					result[length++] = key[k];
				in += n;
				break;
			}
		}
		if (b == (long)NUMBEROF(buttons))
			result[length++] = text[in++];
	}
	result[length] = 0;
	for (n = 0; n < count - 1 && result[n]; n++)
		text[n] = result[n];
	text[n] = 0;
}

static void h2_hud_prompt_words(wchar_t const *text, wchar_t const *name, boolean buttons, wchar_t *out, long out_count)
{
	boolean after_button = buttons;

	out[0] = 0;
	for (; *text; text++)
	{
		wchar_t c = *text;

		if (c == L'\r')
			continue;
		if (c >= 0xE440 && c < 0xE470)
		{
			if (!after_button)
				after_button = TRUE;
			else
			{
				if (c == 0xE449 || c == 0xE46A)
					h2_hud_wide_append(out, out_count, h2_hud_dual_button(h2_hud_prompt_player));
				else
					h2_hud_ascii_append(out, out_count, "%action");
			}
			continue;
		}
		if (!after_button)
			continue;
		if (c == L'\n')
		{
			if (!buttons)
				break;
			h2_hud_ascii_append(out, out_count, "|n");
		}
		else if (c == 0xE47C || c == 0xE47D)
			h2_hud_ascii_append(out, out_count, "Hold");
		else if (c >= 0xE100 && c < 0xE200)
		{
			/* (the weapon's picture, as Halo 2 draws it, where the font
			made from Halo 2's has it; its name where not) */
			wchar_t picture[2] = { h2_font_picture_character(hud_get_font_index(), c), 0 };

			h2_hud_wide_append(out, out_count, picture[0] && !h2_hud_prompt_names() ? picture : name);
		}
		else if (c >= 0xE000 && c <= 0xF8FF)
			continue;
		else
		{
			wchar_t one[2] = { c, 0 };

			h2_hud_wide_append(out, out_count, one);
		}
	}
	/* (no trailing spaces: the picture's own space before nothing) */
	{
		long length = 0;

		while (out[length])
			length++;
		while (length > 0 && out[length - 1] == L' ')
			out[--length] = 0;
	}
}

/* (hud.c hud_show_action_response) a Halo 2 weapon's pickup or swap
prompt, and the dual wield prompt under it, in Halo 2's words with the
weapon's own name: before, the name was the text of the kit weapon it is
made from ("plasma pistol" for every one). The map's own prompt lines first
(h2_hud_weapon_message), ours where it has none. In a game the prompt is a
custom message with the player's buttons in it; out of one (a campaign
level) this engine's pickup or swap message, its words after the button
Halo 2's (no dual wield line). TRUE: the prompt is set.
HALO_H2_WEAPON_PROMPT_OLD=1: as before */
long h2_dual_wield_candidate(long unit_index);
void hud_h2_prompt_tail_set(short local_player_index, wchar_t const *tail);

boolean h2_hud_weapon_prompt_show(short local_player_index, long player_index)
{
	static wchar_t tails[4][256];
	struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
	long object_index, definition_index, dual = NONE, k;
	int which, which_dual = NONE;
	char const *ours, *ours_dual = NULL;
	wchar_t const *line, *name;
	wchar_t *out;
	wchar_t dual_words[64];
	boolean in_game = game_engine_running();

	if (!player || player->unit_index == NONE || local_player_index < 0 || local_player_index >= 4 ||
		(getenv("HALO_H2_WEAPON_PROMPT_OLD") && atoi(getenv("HALO_H2_WEAPON_PROMPT_OLD"))))
	{
		return FALSE;
	}
	h2_hud_prompt_player = local_player_index;
	/* (a Halo 3 level: the switch the player stands at, with nothing else to take - its control's own words, its button
	token, U+E445, the action button's key) */
	if (player->action_object_index == NONE)
	{
		boolean h3_level_direct_loaded(void);
		boolean h3_campaign_control_prompt(long unit_index, char *out, long size);
		char words[96];

		if (h3_level_direct_loaded() && h3_campaign_control_prompt(player->unit_index, words, sizeof(words)))
		{
			unsigned char const *p = (unsigned char const *)words;
			long n = 0;

			out = tails[local_player_index];
			while (*p && n < 240)
			{
				unsigned long c = *p++;

				if (c >= 0xE0 && p[0] && p[1])
					c = ((c & 0x0F) << 12) | ((unsigned long)(p[0] & 0x3F) << 6) | (p[1] & 0x3F), p += 2;
				else if (c >= 0xC0 && p[0])
					c = ((c & 0x1F) << 6) | (p[0] & 0x3F), p += 1;
				if (c == 0xE445)
				{
					out[n] = 0;
					h2_hud_ascii_append(out, 256, "%action");
					while (out[n])
						n++;
				}
				else
					out[n++] = (wchar_t)c;
			}
			out[n] = 0;
			h2_hud_prompt_keys(local_player_index, out, 256);
			hud_enable_custom_state_message(local_player_index, TRUE);
			hud_set_state_text(local_player_index, out);
			return TRUE;
		}
	}
	object_index = player->action_object_index;
	switch (player->action_result)
	{
	case _player_action_result_pickup_weapon:
	case _player_action_result_add_weapon_to_inventory:
		which = H2_HUD_PROMPT_PICKUP, which_dual = H2_HUD_PROMPT_PICKUP_OR_DUAL;
		ours = "Press %action to pick up ";
		break;
	case _player_action_result_swap_for_weapon:
		which = H2_HUD_PROMPT_SWAP, which_dual = H2_HUD_PROMPT_SWAP_OR_DUAL;
		ours = "Hold %action to swap for ";
		break;
	default:
		object_index = NONE;
		which = H2_HUD_PROMPT_DUAL;
		ours = NULL;
		break;
	}
	if (in_game)
		dual = h2_dual_wield_candidate(player->unit_index);
	if (object_index == NONE)
		object_index = dual;
	else if (dual != object_index)
		dual = NONE;
	definition_index = h2_hud_weapon_object_definition(object_index);
	if (object_index == NONE || (k = h2_hud_weapon_entry(definition_index)) == NONE)
		return FALSE;
	h2_hud_localization_read();
	name = h2_hud_weapon_words[k].name;
	out = tails[local_player_index];
	/* (our dual wield line: "Hold <switch weapon> to dual wield <name>") */
	dual_words[0] = 0;
	h2_hud_ascii_append(dual_words, NUMBEROF(dual_words), "Hold ");
	h2_hud_wide_append(dual_words, NUMBEROF(dual_words), h2_hud_dual_button(local_player_index));
	h2_hud_ascii_append(dual_words, NUMBEROF(dual_words), " ");
	h2_hud_wide_append(dual_words, NUMBEROF(dual_words), h2_hud_dual_wield_words());
	h2_hud_ascii_append(dual_words, NUMBEROF(dual_words), " ");
	/* (the map's line: with a weapon the left hand could take, its
	pickup-or-dual or swap-or-dual line; without one, its own line and ours
	for the dual wield under it) */
	line = NULL;
	if (dual != NONE && which_dual != NONE)
	{
		line = h2_hud_weapon_message(definition_index, which_dual);
		if (!line)
			ours_dual = "";
	}
	if (!line)
		line = h2_hud_weapon_message(definition_index, which);
	if (!in_game)
	{
		/* (this engine's message, the words after its button ours) */
		if (!ours)
			return FALSE;
		if (line)
			h2_hud_prompt_words(line, name, FALSE, out, 256);
		else
		{
			out[0] = 0;
			h2_hud_ascii_append(out, 256, strstr(ours, "to ") - 1);
			h2_hud_wide_append(out, 256, name);
		}
		hud_set_state_message(local_player_index, which == H2_HUD_PROMPT_SWAP ? 4 : 0);
		hud_h2_prompt_tail_set(local_player_index, out);
		return TRUE;
	}
	if (line)
		h2_hud_prompt_words(line, name, TRUE, out, 256);
	else
	{
		out[0] = 0;
		if (ours)
		{
			h2_hud_ascii_append(out, 256, ours);
			h2_hud_wide_append(out, 256, name);
		}
		else
		{
			h2_hud_wide_append(out, 256, dual_words);
			h2_hud_wide_append(out, 256, name);
		}
	}
	/* (the map's swap line without its dual wield line: ours under it) */
	if (ours_dual)
	{
		h2_hud_ascii_append(out, 256, "|n");
		h2_hud_wide_append(out, 256, dual_words);
		h2_hud_wide_append(out, 256, name);
	}
	h2_hud_prompt_keys(local_player_index, out, 256);
	hud_enable_custom_state_message(local_player_index, TRUE);
	hud_set_state_text(local_player_index, out);
	if (getenv("HALO_H2_EVENT_LOG"))
	{
		char text[256];
		long i;

		for (i = 0; i < 255 && out[i]; i++)
			text[i] = out[i] < 0x80 ? (char)out[i] : '?';
		text[i] = 0;
		platform_log("h2 hud: weapon prompt: \"%s\"", text);
	}
	return TRUE;
}

/* a prompt's text with a count put in for U+E422 and its other glyphs
left out (the "Picked up ..." lines) */
static void h2_hud_prompt_plain(wchar_t const *text, long count, wchar_t *out, long out_count)
{
	long length = 0;

	for (; *text && length < out_count - 1; text++)
	{
		if (*text == 0xE422)
		{
			char number[16];
			long i;

			snprintf(number, sizeof(number), "%ld", count);
			for (i = 0; number[i] && length < out_count - 1; i++)
				out[length++] = (wchar_t)number[i];
		}
		else if (*text >= 0xE000 && *text <= 0xF8FF)
			continue;
		else
			out[length++] = *text;
	}
	out[length] = 0;
}

#pragma pop_macro("fopen")

/* a Halo 2 weapon's icon: its HUD's panel (the single weapon's, else the
right hand's) - its foreground image, the outline and the weapon's
picture; NULL if it has none */
static struct h2_hud_widget const *h2_hud_weapon_panel(long definition_index)
{
	long h, w;

	h2_hud_load();
	if (!h2_hud.loaded || definition_index == NONE)
		return NULL;
	for (h = 0; h < h2_hud.hud_count; h++)
	{
		struct h2_hud_loaded const *hud = &h2_hud.huds[h];

		if (hud->owner_tag != definition_index)
			continue;
		for (w = hud->first; w < hud->first + hud->count; w++)
		{
			struct h2_hud_widget const *widget = &h2_hud.widgets[w];
			char const *name = widget->file.name;

			if (!strncmp(name, "weapon_background", 17) && !strstr(name, "left") && !strstr(name, "out") &&
				widget->bitmap_fg_tag != NONE && widget->file.canvas_width && widget->file.canvas_height)
			{
				return widget;
			}
		}
	}
	return NULL;
}

/* the part of a panel's foreground that is the weapon's picture (of the
panel's own size: the count's box, its left 0.4, and the outline's edges
out - the battle rifle's panel; HALO_H2_ICON_PART="u0 v0 u1 v1" another, a
test's) */
static void h2_hud_weapon_icon_part(real part[4])
{
	char const *setting = getenv("HALO_H2_ICON_PART");

	part[0] = 0.42f, part[1] = 0.06f, part[2] = 0.975f, part[3] = 0.94f;
	if (setting)
		sscanf(setting, "%f %f %f %f", &part[0], &part[1], &part[2], &part[3]);
}

int h2_hud_weapon_has_icon(long definition_index)
{
	return h2_hud_weapon_panel(definition_index) != NULL;
}

/* (hud_messaging.c) a Halo 2 weapon's icon in its prompts (Halo 2's own
prompts show a glyph of its font, the same picture) drawn alpha blended, its
bottom left at x, bottom, height pixels high: its right edge (x if none is
drawn) */
real h2_hud_weapon_icon_draw(long definition_index, real x, real bottom, real height, pixel32 color)
{
	struct h2_hud_widget const *widget = h2_hud_weapon_panel(definition_index);
	struct h2_hud_file_widget const *f;
	struct bitmap_data *bitmap;
	real part[4], u0, v0, u1, v1, wide;

	if (!widget || !(bitmap = h2_hud_bitmap(widget->bitmap_fg_tag)))
		return x;
	f = &widget->file;
	h2_hud_weapon_icon_part(part);
	/* (a taller panel - the plasma rifle's, the sword's, 32 high: its
	heat or battery bar under the panel's 19 - its picture in its top) */
	if (f->height > 24 && !getenv("HALO_H2_ICON_PART"))
	{
		part[1] *= 19.0f / (real)f->height;
		part[3] *= 19.0f / (real)f->height;
	}
	u0 = part[0] * (real)f->width / (real)f->canvas_width;
	u1 = part[2] * (real)f->width / (real)f->canvas_width;
	v0 = part[1] * (real)f->height / (real)f->canvas_height;
	v1 = part[3] * (real)f->height / (real)f->canvas_height;
	if (part[3] <= part[1] || part[2] <= part[0])
		return x;
	wide = height * ((part[2] - part[0]) * (real)f->width) / ((part[3] - part[1]) * (real)f->height);
	h2_hud_quad_blend(bitmap, x, bottom - height, h2_hud_floor(x + wide + 0.5f), bottom, u0, v0, u1, v1, color, 0);
	return h2_hud_floor(x + wide + 0.5f);
}


/* the HUDs of the unit (unit TRUE) or of the weapon: a weapon's state its
own, the primary weapon's if it is the unit's right weapon, the
secondary's if its left */
/* (the holstered weapon's HUD being drawn: weapon state "backpack") */
static boolean h2_hud_backpack;

/* whether a HUD is the player's unit's: the Arbiter's (the file's "unit:elite")
while the player is an Elite and the level has it, else the Chief's ("") */
static boolean h2_hud_unit_hud(struct h2_hud_loaded const *hud)
{
	static long checked_count = -1;
	static boolean have_elite;
	long h;

	if (checked_count != h2_hud.hud_count)
	{
		checked_count = h2_hud.hud_count;
		have_elite = FALSE;
		for (h = 0; h < h2_hud.hud_count; h++)
			have_elite = have_elite || !strcmp(h2_hud.huds[h].owner, H2_HUD_OWNER_ELITE);
	}
	if (h2_hud_elite && have_elite)
		return !strcmp(hud->owner, H2_HUD_OWNER_ELITE);
	return !hud->owner[0];
}

static void h2_hud_draw_huds(short local_player_index, struct h2_hud_state *state, long weapon_index, boolean unit, char const *vehicle_owner)
{
	long weapon_definition_index = NONE;
	long h, w;

	if (!unit)
	{
		struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;
		struct weapon_definition *definition;

		if (!weapon && !vehicle_owner)
			return;
		state->weapon_hud = TRUE;
		if (!weapon)
			goto hud_list;
		definition = weapon_definition_get(weapon->definition_index);
		weapon_definition_index = weapon->definition_index;
		state->weapon = (unsigned short)(h2_hud_backpack ? 1 << 2 : weapon->object.parent_object_index != NONE &&
			dual_wield_left_weapon(weapon->object.parent_object_index) == weapon_index ? 1 << 1 : 1 << 0);
		state->clip = weapon->weapon.magazines[0].rounds_loaded;
		state->total = weapon->weapon.magazines[0].rounds_total;
		state->clip_maximum = 0;
		if (definition->weapon.magazines.count > 0)
			state->clip_maximum = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition)->rounds_loaded_maximum;
		state->heat = weapon->weapon.heat;
		state->battery = 1.0f - weapon->weapon.age;
		if (TEST_FLAG(weapon->weapon.flags, 0))
			state->weapon |= 1 << 6;
		/* (a heat or battery weapon - the plasma rifle - has no rounds to run out of) */
		if (!state->clip && !state->total && definition->weapon.magazines.count > 0 && definition->weapon.heat_loss_per_second <= 0.0f)
			state->weapon |= 1 << 7;
		/* the rocket launcher's lock (h2_projectiles.c) */
		{
			boolean lockable, locking, locked;
			long target_index;
			struct object_datum *target;

			state->weapon &= ~(0x100 | 0x200 | 0x400);
			state->lock_on_screen = FALSE;
			if (h2_lock_on_hud(weapon_index, &lockable, &locking, &locked, &state->lock_fraction, &target_index))
			{
				state->weapon |= (lockable ? 0x100 : 0) | (locking ? 0x200 : 0) | (locked ? 0x400 : 0);
				if (target_index != NONE && (target = object_try_and_get_and_verify_type(target_index, _object_mask_all)) != NULL)
				{
					real_point2d screen;

					if (render_camera_world_to_screen(&render.camera, &render.frustum, &target->object.bounding_sphere_center, &screen))
					{
						state->lock_on_screen = TRUE;
						state->lock_point[0] = screen.x - (real)render.camera.viewport_bounds.x0;
						state->lock_point[1] = screen.y - (real)render.camera.viewport_bounds.y0;
					}
				}
				if (getenv("HALO_H2_LOCK_LOG") && (lockable || locking || locked) && (game_time_get() % 10) == 0)
					platform_log("h2 hud: lock %s%s%s %.2f, target %08lx %s (%.0f, %.0f)", lockable ? "lockable" : "", locking ? "locking" : "",
						locked ? "locked" : "", state->lock_fraction, (unsigned long)target_index, state->lock_on_screen ? "on screen" : "off screen",
						state->lock_point[0], state->lock_point[1]);
			}
		}
	}
hud_list:
	for (h = 0; h < h2_hud.hud_count; h++)
	{
		struct h2_hud_loaded const *hud = &h2_hud.huds[h];

		if (vehicle_owner)
		{
			/* (a vehicle's gun: its HUD by the vehicle's kind) */
			if (unit || strcmp(hud->owner, vehicle_owner))
				continue;
		}
		else if (unit ? !h2_hud_unit_hud(hud) : (!hud->owner[0] || hud->owner_tag == NONE || hud->owner_tag != weapon_definition_index ||
			!strcmp(hud->owner, H2_HUD_OWNER_ELITE)))
			continue;
		if (hud->owner[0] && strcmp(hud->owner, H2_HUD_OWNER_ELITE))
		{
			state->weapon &= ~((1 << 4) | (1 << 5));
			if (hud->low_clip > 0 && state->clip < hud->low_clip)
				state->weapon |= 1 << 4;
			if (hud->low_total > 0 && state->total < hud->low_total)
				state->weapon |= 1 << 5;
		}
		for (w = hud->first; w < hud->first + hud->count; w++)
		{
			struct h2_hud_widget const *widget = &h2_hud.widgets[w];

			if (!h2_hud_shown(&widget->file, state))
			{
				/* (tests: HALO_H2_HUD_LOG=2 the widgets not shown too, their draw flags) */
				if (getenv("HALO_H2_HUD_LOG") && !strcmp(getenv("HALO_H2_HUD_LOG"), "2") && (game_time_get() % 30) == 0)
				{
					unsigned char const *d = widget->file.draw_flags;

					platform_log("h2 hud: %s not shown (do %02x%02x %02x%02x %02x%02x %02x%02x, not %02x%02x %02x%02x %02x%02x %02x%02x; unit %04x extra %04x weapon %04x engine %04x)",
						widget->file.name, d[1], d[0], d[3], d[2], d[5], d[4], d[7], d[6], d[9], d[8], d[11], d[10], d[13], d[12], d[15], d[14],
						state->unit, state->extra, state->weapon, state->engine);
				}
				continue;
			}
			/* (the holstered weapon's HUD: its backpack widgets alone - its
			icon beside the weapon panel) */
			if (h2_hud_backpack && !((widget->file.draw_flags[4] | (widget->file.draw_flags[5] << 8)) & (1 << 2)))
				continue;
			/* (the update between a zoom's press and its scope - the motion tracker and the shield over it
			gone already) */
			if (h2_hud1_tracker_hidden && (!strncmp(widget->file.name, "motion_tracker", 14) || !strncmp(widget->file.name, "shield", 6)))
				continue;
			if (getenv("HALO_H2_HUD_LOG") && (game_time_get() % 10) == 0)
				platform_log("h2 hud: %s drawn (unit %04x weapon %04x; type %d shader %d inputs %02x %02x %02x %02x special %ld)", widget->file.name,
					state->unit, state->weapon, widget->file.type, widget->file.shader, widget->file.inputs[0], widget->file.inputs[1],
					widget->file.inputs[2], widget->file.inputs[3], (long)widget->file.special);
			if (widget->file.type == H2_HUD_WIDGET_TEXT)
				h2_hud_draw_text(local_player_index, widget, state);
			else if (widget->file.type == H2_HUD_WIDGET_EMBLEM)
				h2_hud_draw_emblem(local_player_index, &widget->file, state);
			else
			{
				h2_hud_draw_bitmap(local_player_index, widget, state);
				/* this engine's blips on Halo 2's motion sensor (its middle;
				a campaign level's enemies and allies too) */
				if (h2_hud_unit_hud(hud) && !strcmp(widget->file.name, "motion_tracker_background"))
				{
					point2d point;
					real scale;

					h2_hud_point(local_player_index, &widget->file, &point, &scale);
					if (widget->file.unused[0] && widget->file.unused[0] < 4)
						scale *= (real)(1 << widget->file.unused[0]);
					point.x = (short)(point.x + 0.5f * widget->file.width * scale);
					point.y = (short)(point.y + 0.5f * widget->file.height * scale);
					h2_hud_motion_ping(&point, 0.5f * widget->file.width * scale);
					motion_sensor_draw_screen(local_player_index, local_player_count() > 1, &point);
				}
			}
		}
	}
}

short h2_hud_waypoint_count(void)
{
	h2_hud_load();
	return h2_hud.loaded ? h2_hud.waypoint_count : 0;
}

short h2_hud_waypoint_index(char const *name)
{
	short i;

	h2_hud_load();
	for (i = 0; name && h2_hud.loaded && i < h2_hud.waypoint_count; i++)
	{
		if (!strcasecmp(h2_hud.waypoints[i].name, name))
			return i;
	}
	return NONE;
}

/* (game_engine_render_nav_points) the next nav points' colour (0xRRGGBB:
a Territories territory's, its holder's; NONE the waypoint's own) */
static long h2_hud_nav_tint = NONE;

void h2_hud_nav_point_tint(long rgb)
{
	h2_hud_nav_tint = rgb;
}

long h2_hud_nav_point_tint_get(void)
{
	return h2_hud_nav_tint;
}

/* (game_engine_render_nav_points) the next nav points a multiplayer
game's: the player they are drawn for, and the player the goal is about (a
carrier, the ball's holder; NONE none) */
static struct
{
	boolean on;
	long viewer_player_index;
	long subject_player_index;
} h2_hud_nav_goal;

void h2_hud_nav_point_goal(long viewer_player_index, long subject_player_index)
{
	h2_hud_nav_goal.on = viewer_player_index != NONE;
	h2_hud_nav_goal.viewer_player_index = viewer_player_index;
	h2_hud_nav_goal.subject_player_index = subject_player_index;
}

/* whether the goal's player is the viewer's enemy: on another team, or
anyone else in a free for all */
static boolean h2_hud_nav_goal_hostile(void)
{
	struct player_datum *viewer, *subject;

	if (!h2_hud_nav_goal.on || h2_hud_nav_goal.subject_player_index == NONE ||
		h2_hud_nav_goal.subject_player_index == h2_hud_nav_goal.viewer_player_index ||
		!(viewer = player_try_and_get(h2_hud_nav_goal.viewer_player_index)) ||
		!(subject = player_try_and_get(h2_hud_nav_goal.subject_player_index)))
	{
		return FALSE;
	}
	return !game_engine_has_teams() || viewer->team_index != subject->team_index;
}

/* (hud_nav_points.c) the level's Halo 2 waypoint arrow for a nav point
this engine names (its HUD globals' arrow's name: "flag_blue", "ball_blue",
"target_blue", "crown_blue", "default"): NONE on a level with no Halo 2
HUD. Halo 2's HUD globals have each kind twice - "_blue" in the HUD's own
blue, the colour of its campaign's nav points, and "_red" -, and kinds of
its own (bomb, territories); a goal is drawn red when it is the enemy's:
the flag a CTF goal shows (only the other team sees it), a carrier or ball
holder of another team (anyone else in a free for all) */
short h2_hud_nav_point_arrow(char const *name)
{
	extern boolean assault_active(void);
	char kind[32], arrow[40];
	char const *end;
	boolean hostile;
	short index;

	h2_hud_load();
	if (!name || !h2_hud.loaded || !h2_hud.waypoint_count)
		return NONE;
	/* (a campaign script's: the level's own arrow, by its index) */
	if (!h2_hud_nav_goal.on)
		return NONE;
	end = strrchr(name, '_');
	snprintf(kind, sizeof(kind), "%.*s", end && (!strcmp(end, "_blue") || !strcmp(end, "_red")) ? (int)(end - name) : (int)strlen(name),
		name);
	hostile = h2_hud_nav_goal_hostile();
	if (h2_hud_nav_tint != NONE)
		snprintf(kind, sizeof(kind), "%s", "territories");
	else if (assault_active() && (!strcmp(kind, "flag") || !strcmp(kind, "target")))
		snprintf(kind, sizeof(kind), "%s", "bomb");
	else if (!strcmp(kind, "flag"))
		hostile = TRUE;
	if (!strcmp(kind, "territories"))
		snprintf(arrow, sizeof(arrow), "%s", kind);
	else if (!strcmp(kind, "default"))
		snprintf(arrow, sizeof(arrow), "%s", hostile ? "default_red" : "default");
	else
		snprintf(arrow, sizeof(arrow), "%s_%s", kind, hostile ? "red" : "blue");
	index = h2_hud_waypoint_index(arrow);
	if (index == NONE)
		index = h2_hud_waypoint_index(name);
	return index;
}

/* (h2_hud_ally_nav_points) the ally whose emblem the next nav point is */
static long h2_hud_nav_emblem_player = NONE;

long h2_hud_nav_emblem_player_get(void)
{
	return h2_hud_nav_emblem_player;
}

int h2_hud_nav_point_draw(short local_player_index, short nav_index, short screen_type, real x, real y, real theta,
	real distance)
{
	struct h2_hud_file_waypoint const *waypoint;
	struct bitmap_data *bitmap;
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	real height = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	real scale, half_wide, half_high, c, s, opacity;
	unsigned long r, g, b, a;
	long tag;
	short k, image = screen_type;

	(void)distance;
	/* (none while the scoreboard is fully open: Halo 2 draws no HUD then) */
	{
		real game_engine_scores_open_fraction(short local_player_index);

		if (game_engine && game_engine_scores_open_fraction(local_player_index) >= 1.0f)
			return TRUE;
	}
	h2_hud_load();
	if (!h2_hud.loaded || !h2_hud.waypoint_count)
		return FALSE;
	/* (an ally: Halo 2's HUD globals' "ally" waypoint, waypoint_emblem over
	emblem_dummy: its emblem, on screen or hidden) */
	if (h2_hud_nav_emblem_player != NONE)
	{
		struct h2_emblem emblem;
		real half = 0.5f * H2_HUD_ALLY_EMBLEM_SIZE * h2_hud_view_scale(height);

		h2_emblem_player(h2_hud_nav_emblem_player, &emblem);
		if ((bitmap = h2_emblem_bitmap(&emblem, H2_EMBLEM_WHOLE)) != NULL)
			h2_hud_quad(bitmap, x - half, y - half, x + half, y + half, 0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFFUL);
		return TRUE;
	}
	/* (a navpoint not of the file's: its first, "default") */
	if (nav_index < 0 || nav_index >= h2_hud.waypoint_count)
		nav_index = 0;
	waypoint = &h2_hud.waypoints[nav_index];
	if (image < 0 || image >= H2_HUD_WAYPOINT_IMAGES)
		image = 0;
	/* (occluded with no image of its own: the on screen one) */
	if (h2_hud.waypoint_tags[nav_index][image] == NONE)
		image = 0;
	tag = h2_hud.waypoint_tags[nav_index][image];
	if (tag == NONE || !waypoint->canvas_width[image] || !waypoint->canvas_height[image] ||
		!(bitmap = h2_hud_bitmap(tag)))
	{
		/* (drawn as nothing: Halo 2's HUD has it, this engine's arrow is not
		drawn over it) */
		return TRUE;
	}
	/* (Halo 2's HUD size: its 640x480 layout over the view's height, as
	the widgets; an image halved shift times drawn as many times twice) */
	scale = h2_hud_view_scale(height) * (real)(1 << waypoint->shift[image]);
	half_wide = 0.5f * (real)waypoint->width[image] * scale;
	half_high = 0.5f * (real)waypoint->height[image] * scale;
	c = (real)cos(theta);
	s = (real)sin(theta);
	opacity = waypoint->opacity > 0.0f && waypoint->opacity <= 1.0f ? waypoint->opacity : 1.0f;
	r = (waypoint->color >> 16) & 255, g = (waypoint->color >> 8) & 255, b = waypoint->color & 255;
	if (h2_hud_nav_tint != NONE)
		r = ((unsigned long)h2_hud_nav_tint >> 16) & 255, g = ((unsigned long)h2_hud_nav_tint >> 8) & 255, b = (unsigned long)h2_hud_nav_tint & 255;
	a = (unsigned long)(255.0f * opacity + 0.5f);
	for (k = 0; k < 4; k++)
	{
		boolean right = ((k + 1) & 2) != 0, bottom = k > 1;
		real dx = right ? half_wide : -half_wide, dy = bottom ? half_high : -half_high;

		vertices[k].position.x = x + dx * c - dy * s;
		vertices[k].position.y = y + dx * s + dy * c;
		vertices[k].texture_coordinates.x = right ? (real)waypoint->width[image] / (real)waypoint->canvas_width[image] : 0.0f;
		vertices[k].texture_coordinates.y = bottom ? (real)waypoint->height[image] / (real)waypoint->canvas_height[image] : 0.0f;
		vertices[k].color = (a << 24) | (r << 16) | (g << 8) | b;
	}
	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
	parameters.framebuffer_blend_function = 0;
	parameters.map[0] = bitmap;
	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
	if (getenv("HALO_H2_HUD_LOG") && (game_time_get() % 30) == 0)
		platform_log("h2 hud: nav point '%s' %s at %.0f %.0f turned %.2f, %.1f away", waypoint->name,
			image == 0 ? "on screen" : image == 1 ? "off screen" : "occluded", x, y, theta, distance);
	return TRUE;
}

/* (hud_render_nav_points) a team game's living allies' emblems over their
heads (Halo 2's HUD globals: "ally", shown on screen and occluded, never off
it); FALSE-free: nothing on another level */
void h2_hud_ally_nav_points(short local_player_index)
{
	long player_index = local_player_get_player_index(local_player_index), unit_index;
	struct data_iterator iterator;
	struct player_datum *player, *own;
	real_point3d head;

	h2_hud_load();
	if (!h2_hud.loaded || !game_engine_running() || !game_engine_has_teams() || player_index == NONE ||
		!(own = player_try_and_get(player_index)))
	{
		return;
	}
	unit_index = *(volatile long *)&own->unit_index;
	if (unit_index == NONE || !object_try_and_get_and_verify_type(unit_index, _object_mask_unit))
		return;
	unit_get_head_position(unit_index, &head);
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long ally_unit = *(volatile long *)&player->unit_index;
		real_point3d position;

		if (iterator.datum_index == player_index || player->team_index != own->team_index || ally_unit == NONE ||
			!object_try_and_get_and_verify_type(ally_unit, _object_mask_unit))
		{
			continue;
		}
		unit_get_head_position(ally_unit, &position);
		position.z += 0.2f;
		{
			static int said;

			if (!said++)
				platform_log("h2 hud: ally emblems drawn");
		}
		h2_hud_nav_emblem_player = iterator.datum_index;
		custom_render_nav_point(local_player_index, &position, 0,
			hud_get_nav_point_render_type(local_player_index, &head, &position, NONE));
		h2_hud_nav_emblem_player = NONE;
	}
}

/* (game_engine.c) Halo 2's scoreboard opens by itself (Kirk's Halo 2
decompilation's player update): for a dead player whose countdown says 1
or 0 (its seconds the ticks left over a second's, as "Respawn in 1"
writes them: the last two seconds), once the game is 3 seconds old -
besides the back button and the game's end, as here. Not for a player
held from spawning or out of lives (Halo 2's respawn hold flag and
player_is_out_of_lives, game_engine_update_player_timers): here the host
who spectates (network.host_spectates) and a late joiner waiting for the
next game, who would otherwise have it open the whole game. FALSE: not a
Halo 2 level */
int h2_hud_scores_open(long player_index)
{
	struct player_datum *player;

	if (!h2_rules_level() || !game_engine || player_index == NONE || !(player = player_try_and_get(player_index)))
		return FALSE;
	if (player->unit_index != NONE || host_rules_host_spectates(player_index) || late_join_waiting(player_index) ||
		game_engine_player_is_out_of_lives(player_index))
		return FALSE;
	return player->respawn_timer >= 0 && player->respawn_timer / TICKS_PER_SECOND <= 1 &&
		game_time_get() > 3 * TICKS_PER_SECOND;
}

/* (game_engine.c) how fast the scoreboard opens and closes, times this
engine's half second: Halo 2's takes a quarter of a second */
real h2_hud_scores_rate(void)
{
	return h2_rules_level() ? 2.0f : 1.0f;
}

int h2_hud_draw(
	short local_player_index,
	long unit_index)
{
	struct unit_datum *unit;
	struct h2_hud_state state;
	long weapon_index = NONE, left_weapon_index;

	h2_hud_load();
	if (!h2_hud.loaded || unit_index == NONE || !(unit = unit_try_and_get(unit_index)))
		return FALSE;
	/* (Halo 2 draws no HUD while the scoreboard is fully open - Kirk's Halo 2
	decompilation's game_engine_can_draw_hud) */
	{
		real game_engine_scores_open_fraction(short local_player_index);

		if (game_engine && game_engine_scores_open_fraction(local_player_index) >= 1.0f)
			return TRUE;
	}
	/* the player's state */
	csmemset(&state, 0, sizeof(state));
	h2_hud_tint_for(unit_index);
	state.unit = (1 << 0) | (1 << 4) | (1 << 11) | (1 << 12);
	/* (Halo 2's unit flag 13, "dervish": the Arbiter's - his camouflage meter) */
	if (h2_hud_elite)
		state.unit |= 1 << 13;
	{
		/* (the scope's level as the press's timing has it - hud1_zoom.c; the tracker gone an update before) */
		boolean hud1_zoom_scope_level(short local_player_index, short *level);
		boolean hud1_zoom_hud_zoomed(short local_player_index, boolean *zoomed);
		short level = unit->unit.current_zoom_level;
		boolean zoomed = FALSE;

		h2_hud1_tracker_hidden = FALSE;
		if (h2_hud1_enabled() && hud1_zoom_scope_level(local_player_index, &level) && hud1_zoom_hud_zoomed(local_player_index, &zoomed))
			h2_hud1_tracker_hidden = zoomed && level == NONE;
		state.unit |= level == NONE ? 1 << 6 : level == 0 ? 1 << 7 : 1 << 8;
		/* (the scope's layout while its level is drawn) */
		h2_hud1_scope_unit = 0.0f;
		if (h2_hud1_enabled() && level != NONE)
		{
			real height = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);

			if (height > 0.0f)
			{
				/* (the HUD file's units are MCC's 1280x960 - twice Halo 2's 640x480 -, its images drawn twice their
				size (unused[0], the shift): one bitmap texel a 640x480 pixel) */
				h2_hud1_scope_unit = height / 960.0f;
			}
		}
	}
	state.frag_count = unit->unit.grenade_counts[0];
	state.plasma_count = unit->unit.grenade_counts[1];
	state.unit |= unit->unit.current_grenade_index == 0 ? 1 << 2 : unit->unit.current_grenade_index == 1 ? 1 << 3 : 1 << 1;
	state.shield = unit->object.shield_vitality;
	if (unit->object.recent_shield_damage > 0.0f || unit->object.recent_body_damage > 0.0f)
		state.shield_flash = 1;
	else if (TEST_FLAG(unit->object.damage_flags, _object_shield_charging_bit) ||
		(unit->object.shield_stun_ticks == 0 && unit->object.shield_vitality < 1.0f))
		state.shield_flash = 2;
	state.body = unit->object.body_vitality;
	state.camo = 1.0f - PIN(unit->unit.active_camouflage, 0.0f, 1.0f);
	/* (the Arbiter's camouflage meter as it drains and recharges, units.c) */
	{
		real h2_arbiter_camo_energy(long player_index);
		real energy = unit->unit.player_index != NONE ? h2_arbiter_camo_energy(unit->unit.player_index) : -1.0f;

		if (energy >= 0.0f)
			state.camo = energy;
	}
	/* (tests: HALO_H2_VITALITY_LOG, the player's shield and body each 2 s) */
	if (getenv("HALO_H2_VITALITY_LOG") && (game_time_get() % 60) == 0)
		platform_log("h2 hud: tick %ld shield %.3f body %.3f (stun %d)", (long)game_time_get(), unit->object.shield_vitality,
			unit->object.body_vitality, (int)unit->object.shield_stun_ticks);
	state.target = player_control_get_target_object_index(local_player_index) != NONE &&
		player_control_get_autoaim_level(local_player_index) > 0.0f;
	/* (Halo 2's extra flag 0, "autoaim - friendly": a friend - a teammate,
	an allied marine - in the weapon's autoaim range and cone and in sight;
	the HUD then draws its friendly reticle in place of the plain one) */
	if (!state.target && h2_hud_friend_in_reticle(local_player_index, unit_index))
		state.extra |= 1 << 0;
	/* (flag 2, "autoaim - headshot": the reticle on the head of the enemy
	it is red for; only a precision weapon's HUD has a widget for it) */
	if (state.target && h2_hud_reticle_on_head(local_player_index, unit_index, player_control_get_target_object_index(local_player_index)))
		state.extra |= 1 << 2;
	/* (flag 1, "autoaim - plasma": a weapon whose shots track as plasma
	does - the plasma pistol's - with the enemy it is red for one they can
	track, a biped: its HUD's tracking reticle then) */
	if (state.target && h2_hud_plasma_tracks(unit_index, player_control_get_target_object_index(local_player_index)))
		state.extra |= 1 << 1;
	/* (Halo 2's engine flags: 0 the campaign alone, 1 the campaign in
	co-op, 2 a free for all, 3 a team game) */
	state.engine = game_engine_running() ? (game_engine_has_teams() ? 1 << 3 : 1 << 2) : game_is_cooperative() ? 1 << 1 : 1 << 0;
	/* (6 a timed game - the scoreboard's time left -, 7 an untimed one:
	Halo 2's display->timer, the engine options' time limit) */
	state.time_left = game_engine_running() ? game_engine_time_left_seconds() : NONE;
	state.engine |= state.time_left != NONE ? 1 << 6 : 1 << 7;
	/* (the scoreboard's: the player's or its team's score, the best other
	player's or team's) */
	if (game_engine_running() && game_engine)
	{
		long player_index = unit->unit.player_index;
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		boolean teams = game_engine_has_teams();
		struct data_iterator iterator;
		struct player_datum *other;

		state.score_limit = global_variant.universal_variant.score_to_win;
		state.other_score = 0;
		state.player_index = player_index;
		state.rival_player_index = NONE;
		state.leading = TRUE;
		h2_hud_mp_load();   /* (the team colours) */
		if (player)
		{
			state.score = teams ? game_engine_get_team_score(player->team_index) :
				game_engine->get_player_score(player_index, _get_score_individual);
			data_iterator_new(&iterator, player_data);
			while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
			{
				long other_score;

				if (iterator.datum_index == player_index || (teams && other->team_index == player->team_index))
					continue;
				other_score = teams ? game_engine_get_team_score(other->team_index) :
					game_engine->get_player_score(iterator.datum_index, _get_score_individual);
				if (!state.other_score_valid || other_score > state.other_score)
				{
					state.other_score = other_score;
					state.rival_player_index = iterator.datum_index;
				}
				state.other_score_valid = TRUE;
			}
		}
		/* the rows' colours: a free for all's the players' own (the armour's
		primary), a team game's the multiplayer globals' team colours
		(not yet confirmed) */
		{
			extern union real_rgb_color *game_engine_player_get_change_color(union real_rgb_color *change_color, long player_index);
			real_rgb_color rgb;
			long k;

			for (k = 0; k < 2; k++)
			{
				long index = k == 0 ? player_index : state.rival_player_index;
				real *out = k == 0 ? state.self_rgb : state.rival_rgb;
				struct player_datum *p = index != NONE ? player_try_and_get(index) : NULL;

				out[0] = out[1] = out[2] = 0.6f;
				if (!p)
					continue;
				if (teams && h2_hud_mp_team_rgb(p->team_index, out))
					continue;
				/* (the armor's own primary, as h2_emblem.c gives it) */
				{
					unsigned long worn;

					if (h2_emblem_player_primary_rgb(index, &worn))
					{
						out[0] = (real)((worn >> 16) & 0xFF) / 255.0f;
						out[1] = (real)((worn >> 8) & 0xFF) / 255.0f;
						out[2] = (real)(worn & 0xFF) / 255.0f;
						continue;
					}
				}
				game_engine_player_get_change_color(&rgb, index);
				out[0] = rgb.red, out[1] = rgb.green, out[2] = rgb.blue;
			}
		}
		/* (King's and Territories' scores are ticks and their score to win
		minutes: both in seconds, as Halo 2 counts them) */
		if (global_variant.game_engine_index == game_engine_king || global_variant.game_engine_index == game_engine_oddball)
		{
			state.score /= TICKS_PER_SECOND;
			state.other_score /= TICKS_PER_SECOND;
			state.score_limit *= 60;
			state.time_scores = TRUE;
		}
		/* (leading while no one has more, not yet confirmed; a tie keeps
		this player's row on top) */
		state.leading = state.score >= state.other_score;
		state.engine |= state.leading ? 1 << 4 : 1 << 5;
		state.engine |= state.other_score_valid ? 1 << 8 : 1 << 9;
		/* a Territories game's bars and the player's charge (Halo 2's
		score display, not yet confirmed: each territory's bar in its holder's - or,
		neutral, its contender's - team colour; a free for all's one default
		colour, not read: the HUD's own mark colour here; a player taking
		a territory has a charge, and the "player is arming bomb" flag's meter
		shows it - as it shows an Assault carrier's arming, h2_assault.c) */
		{
			long holders[8], contenders[8], k;
			real fractions[8], charge = 0.0f;

			state.zone_count = h2_territories_hud(player_index, holders, contenders, fractions, 8, &charge);
			if (charge <= 0.0f)
				h2_assault_hud_charge(player_index, &charge);
			for (k = 0; k < state.zone_count; k++)
			{
				long owner = holders[k] != NONE ? holders[k] : contenders[k];
				struct player_datum *p = owner != NONE ? player_try_and_get(owner) : NULL;

				state.zone_fraction[k] = fractions[k];
				state.zone_rgb[k][0] = state.zone_rgb[k][1] = state.zone_rgb[k][2] = 0.0f;
				if (!p)
					continue;
				if (!teams || !h2_hud_mp_team_rgb(p->team_index, state.zone_rgb[k]))
					memcpy(state.zone_rgb[k], h2_hud_tint[1], sizeof(state.zone_rgb[k]));
			}
			if (charge > 0.0f)
			{
				state.charge = TRUE;
				state.charge_fraction = charge;
				state.engine |= 1 << 10;
			}
		}
	}
	if (unit->unit.current_weapon_index != NONE)
		weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
	/* (dual wielding, units/dual_wield.h: the right weapon's HUD as the
	primary weapon's, the left's as the secondary's) */
	left_weapon_index = dual_wield_left_weapon(unit_index);
	if (left_weapon_index != NONE)
		state.unit = (unsigned short)((state.unit & ~(1 << 4)) | (1 << 5));
	/* the unit's HUD, then its weapons' */
	state.weapon_hud = FALSE;
	h2_hud_draw_huds(local_player_index, &state, NONE, TRUE, NULL);
	h2_hud_draw_huds(local_player_index, &state, weapon_index, FALSE, NULL);
	if (left_weapon_index != NONE)
		h2_hud_draw_huds(local_player_index, &state, left_weapon_index, FALSE, NULL);
	/* the holstered weapon's icon (its HUD's backpack widget: MCC's small
	icon beside the weapon panel) - while dual wielding too, the weapon on
	the back (its "draw if backpack weapon" alone: MCC's frames, the SMG's
	icon beside a pair of needlers') */
	{
		short slot;

		for (slot = 0; slot < (short)NUMBEROF(unit->unit.weapon_object_indices); slot++)
		{
			long holstered = unit->unit.weapon_object_indices[slot];

			if (holstered != NONE && holstered != weapon_index && holstered != left_weapon_index)
			{
				h2_hud_backpack = TRUE;
				h2_hud_draw_huds(local_player_index, &state, holstered, FALSE, NULL);
				h2_hud_backpack = FALSE;
				break;
			}
		}
	}
	/* the gun of the vehicle this unit aims (a Ghost's driver, a Warthog's
	gunner, a turret's): Halo 2's vehicle HUD, its reticle and meters */
	{
		long aiming_index = player_control_get_aiming_unit_index(local_player_index);
		struct unit_datum *aiming = aiming_index != NONE && aiming_index != unit_index ? unit_try_and_get(aiming_index) : NULL;

		if (aiming)
		{
			char const *name = tag_get_name(aiming->definition_index);
			char const *owner = !name ? NULL : strstr(name, "ghost") ? "vehicle:ghost" : strstr(name, "gauss") ? "vehicle:gauss" :
				strstr(name, "warthog") ? "vehicle:chaingun" : strstr(name, "banshee") ? "vehicle:banshee" :
				strstr(name, "scorpion") ? "vehicle:scorpion" : strstr(name, "wraith") ? "vehicle:wraith" :
				strstr(name, "c_turret") ? "vehicle:c_turret" : strstr(name, "creep") ? "vehicle:creep" :
				strstr(name, "turret") ? "vehicle:turret" : NULL;
			long vehicle_weapon = aiming->unit.current_weapon_index != NONE ? aiming->unit.weapon_object_indices[aiming->unit.current_weapon_index] : NONE;

			if (getenv("HALO_H2_HUD_LOG") && (game_time_get() % 60) == 0)
				platform_log("h2 hud: aiming %s -> %s (weapon %ld)", name ? name : "?", owner ? owner : "none", vehicle_weapon);
			if (owner)
			{
				/* (the vehicle's own weapon's state where it has one) */
				if (vehicle_weapon == NONE)
					state.weapon = 1 << 0;
				h2_hud_draw_huds(local_player_index, &state, vehicle_weapon, FALSE, owner);
			}
		}
	}
	/* (the scope's layout for this HUD's widgets alone) */
	h2_hud1_scope_unit = 0.0f;
	return TRUE;
}


/* a player's standing in the game: 1 ahead, 0 tied, -1 behind - his score
(his team's in a team game) against the best of the rest; *own his score */
static long h2_hud_standing(long player_index, long *own)
{
	boolean teams = game_engine_has_teams();
	struct data_iterator iterator;
	struct player_datum *player;
	long best_other = NONE;

	*own = NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		boolean mine = iterator.datum_index == player_index ||
			(teams && player_index != NONE && player->team_index == player_get(player_index)->team_index);
		long score = teams ? game_engine_get_team_score(player->team_index) :
			game_engine->get_player_score(iterator.datum_index, _get_score_individual);

		if (player->quit_out_of_game)
			continue;
		if (mine)
			*own = *own == NONE || score > *own ? score : *own;
		else
			best_other = best_other == NONE || score > best_other ? score : best_other;
	}
	if (*own == NONE)
		*own = 0;
	return best_other == NONE || *own > best_other ? 1 : *own == best_other ? 0 : -1;
}

/* the scoreboard's line once the game is over, the pack's
state_game_over_won/tied/lost: "You win!", "Tie game!", "You lose!"
(Halo 2's own words where the pack has none). FALSE: not a Halo 2 level */
static boolean h2_hud_game_over_line(long player_index, wchar_t *out, long out_count)
{
	extern boolean h2_rules_level(void);
	wchar_t const *text;
	long own, standing;

	if (!h2_rules_level() || !game_engine || player_index == NONE || out_count < 2)
		return FALSE;
	standing = h2_hud_standing(player_index, &own);
	h2_hud_mp_load();
	text = h2_hud_mp.state_text[standing > 0 ? 3 : standing == 0 ? 4 : 5];
	if (!text[0])
		text = standing > 0 ? L"You win!" : standing == 0 ? L"Tie game!" : L"You lose!";
	out[0] = 0;
	h2_hud_wide_append(out, out_count, text);
	return TRUE;
}

/* (game_engine.c, a Halo 2 level's) the score held open as Halo 2 draws it
(Kirk's Halo 2 decompilation's scoreboard, its layout in the Xbox's pixels
of a 480-line view - this engine's units of a view): the player's line
("Winning with 5 of 25") over a header (Name, Score), a team game's team
rows, then a row for each player, ranked, each row's cells over its owner's
colour at a quarter opacity, its text that colour lightened, the player's
own row outlined in a slow pulse. Cells: the place 25 wide, the emblem 20,
the name, the score 54, each row 20 tall; centred, 134 left of the middle.
MCC's is wider (its captures: 0.8 of the view's height, 0.48 of it left
of the middle - the same place and score columns): its name column takes
the rest. Rows fade in from the top as alpha rises. TRUE if drawn */
enum
{
	H2_SCORES_ROW = 20,
	H2_SCORES_PLACE = 25,
	H2_SCORES_ICON = 20,
	H2_SCORES_SCORE = 54,
	/* (the header's top under the line's) */
	H2_SCORES_HEADER = 24,
	/* (between the teams' rows and the players') */
	H2_SCORES_TEAM_GAP = 21,
	H2_SCORES_XBOX_WIDTH = 261,
	H2_SCORES_XBOX_LEFT = 134,
	H2_SCORES_MAXIMUM_ROWS = 16,
};

/* a cell's background, alpha blended: Halo 2's cell is its rectangle less
its last row and column, so a row's cells stand a unit apart */
static void h2_hud_scores_cell(struct bitmap_data *white, real x0, real y0, real x1, real y1, real const rgb[3], real alpha)
{
	unsigned long a = (unsigned long)(PIN(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);

	if (a == 0)
		return;
	h2_hud_quad_blend(white, x0, y0, x1 - 1.0f, y1 - 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, (a << 24) |
		((unsigned long)(PIN(rgb[0], 0.0f, 1.0f) * 255.0f + 0.5f) << 16) |
		((unsigned long)(PIN(rgb[1], 0.0f, 1.0f) * 255.0f + 0.5f) << 8) |
		(unsigned long)(PIN(rgb[2], 0.0f, 1.0f) * 255.0f + 0.5f), 0);
}

/* a cell's text in Halo 2's HUD message font with its black shadow: its box
the cell's, a unit higher, two in from each side; centred or from the left */
static void h2_hud_scores_text(real x0, real y0, real x1, real y1, wchar_t const *text, real const rgb[3], real alpha, boolean centred)
{
	real_argb_color color;
	rectangle2d bounds;

	if (alpha <= 0.0f || !text || !text[0])
		return;
	color.alpha = PIN(alpha, 0.0f, 1.0f);
	color.red = rgb[0], color.green = rgb[1], color.blue = rgb[2];
	bounds.x0 = (short)h2_hud_floor(x0 + 2.0f + 0.5f);
	bounds.x1 = (short)h2_hud_floor(x1 - 1.0f - 2.0f + 0.5f);
	bounds.y0 = (short)h2_hud_floor(y0 - 1.0f + 0.5f);
	bounds.y1 = (short)h2_hud_floor(y1 - 1.0f + 0.5f);
	rasterizer_text_set_shadow_color(((unsigned long)(color.alpha * 255.0f + 0.5f) << 24));
	draw_string_set_draw_mode(hud_get_font_index(), NONE, centred ? H2_HUD_JUSTIFY_CENTER : H2_HUD_JUSTIFY_LEFT, 0, &color);
	rasterizer_draw_unicode_string(&bounds, NULL, NULL, 0, text);
	rasterizer_text_set_shadow_color(0);
}

/* a score as Halo 2's scoreboard writes it: a timed game's (King, Oddball)
as minutes and seconds, a space for no minutes (" :05", "1:05") */
static void h2_hud_scores_number(long score, boolean time, wchar_t *out, long out_count)
{
	if (time)
	{
		long seconds = MAX(score, 0) / TICKS_PER_SECOND;

		if (seconds >= 60)
			usnprintf(out, out_count, L"%ld:%02ld", seconds / 60, seconds % 60);
		else
			usnprintf(out, out_count, L" :%02ld", seconds);
	}
	else
		usnprintf(out, out_count, L"%ld", score);
}

int h2_hud_draw_scores(long player_index, real alpha)
{
	extern union real_rgb_color *game_engine_player_get_change_color(union real_rgb_color *change_color, long player_index);
	struct { long player; long score; long place; boolean dim; } rows[H2_SCORES_MAXIMUM_ROWS];
	struct { long team; long score; long place; boolean dim; } teams_rows[2];
	long count = 0, team_count = 0, i, k, white, limit, total_rows, row_number = 0;
	struct data_iterator iterator;
	struct player_datum *player;
	rectangle2d window = render.camera.window_bounds;
	real cx = (real)(window.x0 - render.camera.viewport_bounds.x0) + 0.5f * (real)(window.x1 - window.x0);
	real top = (real)(window.y0 - render.camera.viewport_bounds.y0);
	real height = (real)(window.y1 - window.y0);
	real x0, width, name_width, y;
	struct bitmap_data *bitmap;
	wchar_t title[96];
	boolean teams = game_engine_has_teams();
	boolean mcc = !h2_font_files_xbox();
	boolean time = global_variant.game_engine_index == game_engine_king || global_variant.game_engine_index == game_engine_oddball;
	static real const white_rgb[3] = { 1.0f, 1.0f, 1.0f }, header_rgb[3] = { 0.125f, 0.125f, 0.125f };

	h2_hud_load();
	draw_string_set_tab_stops(NULL, 0);
	if (!h2_hud.loaded || !game_engine || (white = h2_hud_tag("h2\\hud\\white")) == NONE ||
		!(bitmap = h2_hud_bitmap(white)))
	{
		return FALSE;
	}
	h2_hud_mp_load();   /* (the team colours and names) */
	h2_hud_tint_for(player_index != NONE && player_try_and_get(player_index) ? player_get(player_index)->unit_index : NONE);
	/* the players, a player who left kept and dimmed */
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL && count < (long)NUMBEROF(rows))
	{
		rows[count].player = iterator.datum_index;
		rows[count].score = game_engine->get_player_score(iterator.datum_index, _get_score_individual);
		rows[count].place = NONE;
		rows[count].dim = player->quit_out_of_game || (teams && player->team_index == NONE);
		count++;
	}
	/* the teams with players, a team whose players all left dimmed */
	if (teams)
	{
		for (k = 0; k < (long)NUMBEROF(teams_rows); k++)
		{
			boolean any = FALSE, active = FALSE;

			for (i = 0; i < count; i++)
			{
				if (player_get(rows[i].player)->team_index == k)
				{
					any = TRUE;
					active |= !rows[i].dim;
				}
			}
			if (!any)
				continue;
			teams_rows[team_count].team = k;
			teams_rows[team_count].score = game_engine_get_team_score(k);
			teams_rows[team_count].place = NONE;
			teams_rows[team_count].dim = !active;
			team_count++;
		}
		if (team_count == 2 && teams_rows[1].score > teams_rows[0].score)
		{
			long t = teams_rows[0].team, s = teams_rows[0].score;
			boolean d = teams_rows[0].dim;

			teams_rows[0].team = teams_rows[1].team, teams_rows[0].score = teams_rows[1].score, teams_rows[0].dim = teams_rows[1].dim;
			teams_rows[1].team = t, teams_rows[1].score = s, teams_rows[1].dim = d;
		}
		for (k = 0; k < team_count; k++)
			teams_rows[k].place = k > 0 && teams_rows[k].score == teams_rows[k - 1].score ? teams_rows[k - 1].place : k;
	}
	/* (highest first; in a team game by team, then score) */
	for (i = 1; i < count; i++)
	{
		for (k = i; k > 0; k--)
		{
			long a = rows[k].score, b = rows[k - 1].score;

			if (teams)
			{
				long ta = NONE, tb = NONE, t;

				for (t = 0; t < team_count; t++)
				{
					if (teams_rows[t].team == player_get(rows[k].player)->team_index)
						ta = t;
					if (teams_rows[t].team == player_get(rows[k - 1].player)->team_index)
						tb = t;
				}
				if (ta != tb)
				{
					if (ta == NONE || (tb != NONE && ta > tb))
						break;
					a = 1, b = 0;
				}
			}
			if (a <= b)
				break;
			{
				long p = rows[k].player, sc = rows[k].score;
				boolean d = rows[k].dim;

				rows[k].player = rows[k - 1].player, rows[k].score = rows[k - 1].score, rows[k].dim = rows[k - 1].dim;
				rows[k - 1].player = p, rows[k - 1].score = sc, rows[k - 1].dim = d;
			}
		}
	}
	/* (a player's place, from the top: a tie sharing it; a team game's his team's) */
	for (i = 0; i < count; i++)
	{
		rows[i].place = i > 0 && rows[i].score == rows[i - 1].score ? rows[i - 1].place : i;
		if (teams)
		{
			for (k = 0; k < team_count; k++)
				if (teams_rows[k].team == player_get(rows[i].player)->team_index)
					rows[i].place = teams_rows[k].place;
		}
	}
	/* (the layout: Halo 2's, in a view's units - 480 to its height) */
	(void)height;
	width = mcc ? 384.0f : (real)H2_SCORES_XBOX_WIDTH;
	x0 = h2_hud_floor(cx - (mcc ? 230.0f : (real)H2_SCORES_XBOX_LEFT) + 0.5f);
	name_width = width - H2_SCORES_PLACE - H2_SCORES_ICON - H2_SCORES_SCORE;
	y = h2_hud_floor(top + 24.0f + 0.5f);
	total_rows = team_count + count + 2;
	limit = global_variant.universal_variant.score_to_win;
#define H2_SCORES_ROW_ALPHA(n) PIN((alpha - (real)(n) / (real)total_rows * 0.5f) * 2.0f, 0.0f, 1.0f)
	/* the line: Halo 2's playing_winning/tied/losing strings ("Winning with
	5 of 25", "Tied with ...", "Losing with ..." - the player's own score, or
	his team's, against the best of the rest; no "of" with no limit), and
	once the game is over who won */
	{
		long own, standing = h2_hud_standing(player_index, &own);
		char const *state = standing > 0 ? "Winning" : standing == 0 ? "Tied" : "Losing";
		char line[96];
		long game_engine_postgame_mode(void);

		if (time)
			own /= TICKS_PER_SECOND;
		if (limit > 0 && !time)
			snprintf(line, sizeof(line), "%s with %ld of %ld", state, own, limit);
		else
			snprintf(line, sizeof(line), "%s with %ld", state, own);
		for (i = 0; line[i] && i < (long)NUMBEROF(title) - 1; i++)
			title[i] = (wchar_t)line[i];
		title[i] = 0;
		if (game_engine_postgame_mode() != 0)
			h2_hud_game_over_line(player_index, title, NUMBEROF(title));
		h2_hud_scores_text(x0, y, x0 + width + 7.0f, y + H2_SCORES_ROW, title, white_rgb, H2_SCORES_ROW_ALPHA(row_number), FALSE);
		row_number++;
	}
	y += H2_SCORES_HEADER;
	/* the header: the place's cell empty, Name, Score - dark grey, white words */
	{
		real a = H2_SCORES_ROW_ALPHA(row_number);
		real name_x = x0 + H2_SCORES_PLACE, score_x = x0 + width - H2_SCORES_SCORE;

		row_number++;
		h2_hud_scores_cell(bitmap, x0, y, name_x, y + H2_SCORES_ROW, header_rgb, a);
		h2_hud_scores_cell(bitmap, name_x, y, score_x, y + H2_SCORES_ROW, header_rgb, a);
		h2_hud_scores_cell(bitmap, score_x, y, x0 + width, y + H2_SCORES_ROW, header_rgb, a);
		h2_hud_scores_text(name_x, y, score_x, y + H2_SCORES_ROW, L"Name", white_rgb, a, FALSE);
		h2_hud_scores_text(score_x, y, x0 + width, y + H2_SCORES_ROW, L"Score", white_rgb, a, TRUE);
	}
	/* the teams' rows: the place, the team's name, its score */
	for (k = 0; k < team_count; k++)
	{
		real a = H2_SCORES_ROW_ALPHA(row_number);
		real rgb[3] = { 0.6f, 0.6f, 0.6f }, text_rgb[3];
		real name_x = x0 + H2_SCORES_PLACE, score_x = x0 + width - H2_SCORES_SCORE;
		wchar_t text[32];
		long c;

		row_number++;
		y += H2_SCORES_ROW;
		h2_hud_mp_team_rgb(teams_rows[k].team, rgb);
		for (c = 0; c < 3; c++)
			text_rgb[c] = (rgb[c] * 0.3f + 0.7f) * (teams_rows[k].dim ? 0.4f : 1.0f);
		h2_hud_scores_cell(bitmap, x0, y, name_x, y + H2_SCORES_ROW, rgb, a * 0.25f);
		h2_hud_scores_cell(bitmap, name_x, y, score_x, y + H2_SCORES_ROW, rgb, a * 0.25f);
		h2_hud_scores_cell(bitmap, score_x, y, x0 + width, y + H2_SCORES_ROW, rgb, a * 0.25f);
		usnprintf(text, NUMBEROF(text), L"%ld", teams_rows[k].place + 1);
		h2_hud_scores_text(x0, y, name_x, y + H2_SCORES_ROW, text, text_rgb, a, TRUE);
		h2_hud_scores_text(name_x, y, score_x, y + H2_SCORES_ROW,
			h2_hud_mp.team_names[teams_rows[k].team][0] ? h2_hud_mp.team_names[teams_rows[k].team] :
			teams_rows[k].team == 0 ? L"Red Team" : L"Blue Team", text_rgb, a, FALSE);
		h2_hud_scores_number(teams_rows[k].score, time, text, NUMBEROF(text));
		h2_hud_scores_text(score_x, y, x0 + width, y + H2_SCORES_ROW, text, text_rgb, a, TRUE);
	}
	if (team_count)
		y += H2_SCORES_TEAM_GAP;
	/* the players' rows: the place, the emblem, the name, the score */
	for (i = 0; i < count; i++)
	{
		struct player_datum *p = player_get(rows[i].player);
		real a = H2_SCORES_ROW_ALPHA(row_number);
		real rgb[3] = { 0.6f, 0.6f, 0.6f }, text_rgb[3];
		real icon_x = x0 + H2_SCORES_PLACE, name_x = icon_x + H2_SCORES_ICON, score_x = x0 + width - H2_SCORES_SCORE;
		wchar_t text[32];
		long c;

		row_number++;
		y += H2_SCORES_ROW;
		/* (each player's colour: a team game's his team's, a free for all's
		his armour's primary) */
		if (!teams || !h2_hud_mp_team_rgb(p->team_index, rgb))
		{
			real_rgb_color change;
			unsigned long worn;

			if (h2_emblem_player_primary_rgb(rows[i].player, &worn))
			{
				rgb[0] = (real)((worn >> 16) & 0xFF) / 255.0f;
				rgb[1] = (real)((worn >> 8) & 0xFF) / 255.0f;
				rgb[2] = (real)(worn & 0xFF) / 255.0f;
			}
			else
			{
				game_engine_player_get_change_color(&change, rows[i].player);
				rgb[0] = change.red, rgb[1] = change.green, rgb[2] = change.blue;
			}
		}
		for (c = 0; c < 3; c++)
			text_rgb[c] = (rgb[c] * 0.3f + 0.7f) * (rows[i].dim ? 0.4f : 1.0f);
		h2_hud_scores_cell(bitmap, x0, y, icon_x, y + H2_SCORES_ROW, rgb, a * 0.25f);
		h2_hud_scores_cell(bitmap, name_x, y, score_x, y + H2_SCORES_ROW, rgb, a * 0.25f);
		h2_hud_scores_cell(bitmap, score_x, y, x0 + width, y + H2_SCORES_ROW, rgb, a * 0.25f);
		/* the emblem in its cell (h2_emblem.c: the player's, a joiner's as
		the host told it, Halo 2's default for a bot); a dimmed row's cell
		has its background and no emblem, as Halo 2's */
		if (rows[i].dim)
			h2_hud_scores_cell(bitmap, icon_x, y, name_x, y + H2_SCORES_ROW, rgb, a * 0.25f);
		else if (h2_emblem_ready())
		{
			struct h2_emblem emblem;
			struct bitmap_data *picture;

			h2_emblem_player(rows[i].player, &emblem);
			if ((picture = h2_emblem_bitmap(&emblem, H2_EMBLEM_WHOLE)) != NULL && a > 0.0f)
				h2_hud_quad(picture, icon_x, y, icon_x + H2_SCORES_ICON - 1.0f, y + H2_SCORES_ROW - 1.0f, 0.0f, 0.0f, 1.0f, 1.0f,
					((unsigned long)(a * 255.0f + 0.5f) << 24) | 0xFFFFFFUL);
		}
		usnprintf(text, NUMBEROF(text), L"%ld", rows[i].place + 1);
		h2_hud_scores_text(x0, y, icon_x, y + H2_SCORES_ROW, text, text_rgb, a, TRUE);
		h2_hud_scores_text(name_x, y, score_x, y + H2_SCORES_ROW, p->name, text_rgb, a, FALSE);
		h2_hud_scores_number(rows[i].score, time, text, NUMBEROF(text));
		h2_hud_scores_text(score_x, y, x0 + width, y + H2_SCORES_ROW, text, text_rgb, a, TRUE);
		/* the player's own row outlined in its text's colour, a unit wide,
		its opacity pulsing once in two seconds */
		if (rows[i].player == player_index && a > 0.0f)
		{
			real pulse = 0.5f * ((real)sin((real)game_time_get() * 3.14159265f / (real)TICKS_PER_SECOND) + 1.0f) * a;
			real x1 = x0 + width - 1.0f, y1 = y + H2_SCORES_ROW - 1.0f;
			real line[3];

			line[0] = text_rgb[0], line[1] = text_rgb[1], line[2] = text_rgb[2];
			h2_hud_scores_cell(bitmap, x0, y - 1.0f, x1 + 1.0f, y + 1.0f, line, pulse);
			h2_hud_scores_cell(bitmap, x1, y - 1.0f, x1 + 2.0f, y1 + 2.0f, line, pulse);
			h2_hud_scores_cell(bitmap, x0, y1, x1 + 1.0f, y1 + 2.0f, line, pulse);
			h2_hud_scores_cell(bitmap, x0 - 1.0f, y - 1.0f, x0 + 1.0f, y1 + 2.0f, line, pulse);
		}
	}
#undef H2_SCORES_ROW_ALPHA
	return TRUE;
}

/* (game_engine.c, each view) a dead player's line on a Halo 2 level ("Respawn
in 3", "Waiting for space to clear"...) where Halo 2 writes its game status
(Kirk's Halo 2 decompilation's HUD messages): centred across the view, its
top 22 units above the view's bottom, in the HUD's own colour with a black
shadow - not with the printed lines at the top left. Not while the
scoreboard is fully open (Halo 2 draws no HUD then). TRUE: a Halo 2 level's,
drawn or not */
boolean game_engine_get_state_message(long player_index, wchar_t *message, long message_character_count);

int h2_hud_draw_status(short local_player_index, long player_index)
{
	real game_engine_scores_open_fraction(short local_player_index);
	struct player_datum *player;
	rectangle2d window = render.camera.window_bounds;
	rectangle2d bounds;
	real_argb_color color;
	wchar_t text[256];

	if (!h2_rules_level() || !game_engine || player_index == NONE || !(player = player_try_and_get(player_index)))
		return FALSE;
	if (player->unit_index != NONE || game_engine_scores_open_fraction(local_player_index) >= 1.0f ||
		!game_engine_get_state_message(player_index, text, NUMBEROF(text)) || !text[0])
	{
		return TRUE;
	}
	h2_hud_tint_for(NONE);
	color.alpha = 1.0f;
	color.red = h2_hud_tint[1][0], color.green = h2_hud_tint[1][1], color.blue = h2_hud_tint[1][2];
	bounds.x0 = (short)(window.x0 - render.camera.viewport_bounds.x0);
	bounds.x1 = (short)(window.x1 - render.camera.viewport_bounds.x0);
	bounds.y0 = (short)(window.y1 - render.camera.viewport_bounds.y0 - 22);
	bounds.y1 = (short)(window.y1 - render.camera.viewport_bounds.y0);
	draw_string_set_tab_stops(NULL, 0);
	rasterizer_text_set_shadow_color(0xFF000000UL);
	draw_string_set_draw_mode(hud_get_font_index(), NONE, H2_HUD_JUSTIFY_CENTER, 0, &color);
	rasterizer_draw_unicode_string(&bounds, NULL, NULL, 0, text);
	rasterizer_text_set_shadow_color(0);
	return TRUE;
}

/* (h2_medals.c, h2_menu.c, carnage_report.c) a string of Halo 2's postgame
string list by its string id's name, from the level's HUD file (the
player's own main menu map's words); NULL when the level has none */
char const *h2_hud_word(char const *id)
{
	long k;

	h2_hud_load();
	if (!id || !h2_hud.loaded)
		return NULL;
	for (k = 0; k < h2_hud.word_count; k++)
	{
		if (!strcmp(h2_hud.words[k].id, id))
			return h2_hud.words[k].text;
	}
	return NULL;
}

/* ---------- the motion sensor's samples */

extern unsigned long halo_scenario_generation;

/* Halo 2 samples its motion sensor every tick: each tick its list of the
players' units is made again and a new sample taken of every listed object
that shows (its place, its moving test), so a blip moves each tick. Its list
of the other units (the AI, a vehicle no player drives), alive and within 1.5
times the sensor's range of a local player's eye, not counting height, is made
again only when its half second's count runs out (15 ticks, then a 16th tick's
remake). This engine took a whole new scan only every 15 ticks and showed the
last one between them: a moving blip stepped every half second.
Halo 2: kirklandsig/halo2-decompiled menus_and_screens/hud/radar_blips.cpp:859
motion_sensor_sample_players @0x1a22b4, motion_sensor_update_player_units
@0x1a2336, motion_sensor_update_other_objects @0x1a2505 (k_sensor_search_interval_seconds
0.5, k_sensor_search_range_scale 1.5), motion_sensor_object_valid @0x1a2084,
motion_sensor_build_sample @0x1a264e; unchanged in the title updates (TU1
@0x1a22a4, TU2 @0x1a3e64, TU3 @0x1a5c14). */

#define H2_SENSOR_OTHER_MAXIMUM 256

static struct
{
	long generation;
	long scenario;
	long countdown;
	long count;
	long objects[H2_SENSOR_OTHER_MAXIMUM];
} h2_sensor_list = { -1, NONE, 0, 0 };

static boolean h2_hud_sensor_level(void)
{
	extern boolean h2_rules_level(void);

	return h2_rules_level() && h2_hud_motion_sensor(NULL, NULL);
}

/* the other units' list made again: every living unit without a player within
1.5 times the range of a local player's eye, height not counted */
static void h2_hud_sensor_list_make(void)
{
	real_point3d eyes[MAXIMUM_LOCAL_PLAYERS];
	short eye_count = 0, local_player_index, k;
	real range = 0.0f, reach_squared;
	struct object_iterator iterator;

	h2_hud_motion_sensor(&range, NULL);
	reach_squared = range * 1.5f * range * 1.5f;
	for (local_player_index = local_player_get_next(NONE); local_player_index != NONE;
		local_player_index = local_player_get_next(local_player_index))
	{
		long player_index = local_player_get_player_index(local_player_index);
		long unit_index = player_index != NONE ? player_get(player_index)->unit_index : NONE;

		if (unit_index != NONE && eye_count < MAXIMUM_LOCAL_PLAYERS)
			unit_get_camera_position(unit_index, &eyes[eye_count++]);
	}
	h2_sensor_list.count = 0;
	object_iterator_new(&iterator, _object_mask_unit, TRUE);
	while (object_iterator_next(&iterator) && h2_sensor_list.count < H2_SENSOR_OTHER_MAXIMUM)
	{
		struct unit_datum *unit = unit_get(iterator.index);
		real_point3d center;
		real radius;

		if (unit->unit.player_index != NONE || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			continue;
		object_get_bounding_sphere(iterator.index, &center, &radius);
		for (k = 0; k < eye_count; k++)
		{
			real di = center.x - eyes[k].x, dj = center.y - eyes[k].y;

			if (di * di + dj * dj <= reach_squared)
			{
				h2_sensor_list.objects[h2_sensor_list.count++] = iterator.index;
				break;
			}
		}
	}
}

/* (motion_sensor.c motion_sensor_update, each tick) TRUE on a Halo 2 level: a
new sample this tick; the other units' list made again when its count runs out */
boolean h2_hud_motion_sensor_every_tick(long game_time)
{
	(void)game_time;
	if (!h2_hud_sensor_level())
		return FALSE;
	if (h2_sensor_list.generation != (long)halo_scenario_generation || h2_sensor_list.scenario != global_scenario_index)
	{
		h2_sensor_list.generation = (long)halo_scenario_generation;
		h2_sensor_list.scenario = global_scenario_index;
		h2_sensor_list.countdown = 0;
	}
	if (h2_sensor_list.countdown == 0)
	{
		h2_hud_sensor_list_make();
		h2_sensor_list.countdown = 15;
	}
	else
		h2_sensor_list.countdown--;
	if (getenv("HALO_H2_SENSOR_LOG"))
		platform_log("h2 sensor: tick %ld sample; other units listed %ld (next list in %ld ticks)", game_time,
			(long)h2_sensor_list.count, (long)h2_sensor_list.countdown);
	return TRUE;
}

/* (motion_sensor.c's scan) whether a unit may take a blip: a player's unit
always (its list is made each tick), any other only when the last half
second's list has it. TRUE off a Halo 2 level */
boolean h2_hud_motion_sensor_listed(long object_index)
{
	struct unit_datum *unit;
	long k;

	if (!h2_hud_sensor_level())
		return TRUE;
	unit = unit_get(object_index);
	if (unit->unit.player_index != NONE)
		return TRUE;
	for (k = 0; k < h2_sensor_list.count; k++)
	{
		if (h2_sensor_list.objects[k] == object_index)
			return TRUE;
	}
	return FALSE;
}

/* (motion_sensor.c's should_draw_object) a unit firing the weapon in its left
hand shows on a Halo 2 level's sensor standing still, as one firing its right
one does: Halo 2 shows a unit holding its primary or its offhand fire. Here a
dual wielder's left trigger is its grenade button (h2_dual_wield.c), which
starts no throw, so it showed not.
Halo 2: kirklandsig/halo2-decompiled menus_and_screens/hud/radar_blips.cpp:443
motion_sensor_object_visible @0x1a20e6 (k_sensor_fire_mask: primary fire held
and offhand primary fire); unchanged in TU1 @0x1a20d6, TU2 @0x1a3c96, TU3
@0x1a5a46 */
boolean h2_hud_motion_sensor_offhand_fire(long object_index)
{
	struct unit_datum *unit;

	if (!h2_hud_sensor_level())
		return FALSE;
	unit = unit_get(object_index);
	return TEST_FLAG(unit->unit.control_flags, _unit_control_throw_grenade_bit) && dual_wield_left_weapon(object_index) != NONE;
}
