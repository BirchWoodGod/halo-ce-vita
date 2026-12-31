/*
XBOX_TEXTURE_CACHE.C

symbols in this file:
001AE410 0020:
	_texture_cache_delete (0000)
001AE430 0010:
	_texture_cache_open (0000)
001AE440 0010:
	_texture_cache_idle (0000)
001AE450 0090:
	_texture_cache_bitmap_new (0000)
001AE4E0 0040:
	_texture_cache_bitmap_delete (0000)
001AE520 00e0:
	_texture_cache_steal_memory (0000)
001AE600 0060:
	_texture_cache_return_memory (0000)
001AE660 0030:
	_texture_cache_name_block_proc (0000)
001AE690 0090:
	_bitmap_format_to_d3d_format (0000)
001AE720 0090:
	_bitmap_format_to_d3d_linear_format (0000)
001AE7B0 0030:
	_compare (0000)
001AE7E0 0010:
	_IDirect3DDevice8_IsBusy@4 (0000)
001AE7F0 0010:
	_IDirect3DDevice8_KickPushBuffer@4 (0000)
001AE800 0010:
	_IDirect3DBaseTexture8_IsBusy@4 (0000)
001AE810 0010:
	_IDirect3DBaseTexture8_Register@8 (0000)
001AE820 0020:
	_texture_cache_flush (0000)
001AE840 0040:
	_texture_cache_locked_block_proc (0000)
001AE880 00a0:
	_texture_cache_delete_block_proc (0000)
001AE920 0150:
	_texture_cache_initialize_hardware_format (0000)
001AEA70 0100:
	_render_inverse_transform_screen_point (0000)
001AEB70 00b0:
	_texture_cache_new (0000)
001AEC20 0050:
	_texture_cache_close (0000)
001AEC70 00e0:
	_texture_cache_start_loading_bitmap (0000)
001AED50 0310:
	_texture_cache_debug_render (0000)
001AF060 01f0:
	__texture_cache_bitmap_get_hardware_format (0000)
002A7BD0 0090:
	_bitmap_d3d_format_tables (0000)
002A7C60 002e:
	??_C@_0CO@EKKOPCBA@?$CBTEST_FLAG?$CIbitmap?9?$DOflags?0?5_bitma@ (0000)
002A7C90 002a:
	??_C@_0CK@BDDINKJM@c?3?2halo?2SOURCE?2cache?2xbox_textur@ (0000)
002A7CBC 002a:
	??_C@_0CK@MBCIMJKB@?$CBxbox_texture_cache_globals?4stol@ (0000)
002A7CE8 0017:
	??_C@_0BH@KHBOCJGF@remaining_page_count?$DO0?$AA@ (0000)
002A7D00 0029:
	??_C@_0CJ@MMJPDHMC@xbox_texture_cache_globals?4stole@ (0000)
002A7D2C 0014:
	??_C@_0BE@ILIIMHBE@table?$FLformat?$FN?$CB?$DNNONE?$AA@ (0000)
002A7D40 0030:
	??_C@_0DA@KFGIBCJF@texture?9?$DObitmap?9?$DOcache_block_ind@ (0000)
002A7D70 0028:
	??_C@_0CI@OLENPGPB@xbox_texture_cache_globals?4base_@ (0000)
002A7D98 0021:
	??_C@_0CB@NHIMPHNC@xbox_texture_cache_globals?4cache@ (0000)
002A7DBC 0013:
	??_C@_0BD@GPJOJANJ@xbox?5texture?5cache?$AA@ (0000)
002A7DD0 0024:
	??_C@_0CE@IHAAKOAF@xbox_texture_cache_globals?4textu@ (0000)
002A7DF4 000d:
	??_C@_0N@HJPPIHML@xbox?5texture?$AA@ (0000)
002A7E04 0025:
	??_C@_0CF@LJFHGILO@new_texture_index?$DN?$DNcache_block_i@ (0000)
002A7E2C 000b:
	??_C@_0L@PCGBDGNI@?$HMt?$CFd?$HMt?$CFs?$CFs?$AA@ (0000)
002A7E38 0044:
	??_C@_0EE@BCDFBEJK@YOU?5GOT?5STABBED?$CB?$CB?$CB?$CB?5double?9click@ (0000)
004D1198 1618:
	_texture_cache_debug_bitmaps (0000)
	_xbox_texture_cache_globals (1600)
	_texture_cache_debug_options (1610)
	_debug_texture_cache (1612)
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/cseries_windows.h"
#include "cseries/errors.h"
#include "cseries/sort.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "cache/cache_files.h"
#include "cache/texture_cache.h"
#include "cache/physical_memory_map.h"
#include "interface/interface.h"
#include "interface/terminal.h"
#include "main/console.h"
#include "math/integer_math.h"
#include "memory/data.h"
#include "memory/lruv_cache.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_swizzle.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_internal.h"
#include "render/render.h"
#include "render/render_debug.h"
#include "scenario/scenario.h"
#include "sound/sound_manager.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include <xtl.h>
#include "halo_perf_log.h" /* port: console.perf_log */
#include "mcc_cache.h"
#include "mcc_texture_cache.h"
#include "console_fast_paths.h" /* port: HALO_CONSOLE_FAST_PATHS */

/* ---------- constants */

enum
{
#if !defined(HALO_XBOX_CONSOLE) && !defined(HALO_PORT_TEXTURE_CACHE_SIZE_VARIES)
	/* (the native builds' size: halo_port_capacity.h; the Xbox's 0x580
	pages, 0x1600000 bytes) */
	XBOX_TEXTURE_CACHE_PAGE_COUNT = HALO_PORT_TEXTURE_CACHE_SIZE >> 14,
#endif
	XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS = 14,
	XBOX_TEXTURE_CACHE_PAGE_SIZE = 1 << XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS,
	XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE = 0x104000,
#if !defined(HALO_XBOX_CONSOLE) && !defined(HALO_PORT_TEXTURE_CACHE_SIZE_VARIES)
	XBOX_TEXTURE_CACHE_STEALABLE_PAGE_COUNT =
		XBOX_TEXTURE_CACHE_PAGE_COUNT -
		2 * (XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE / XBOX_TEXTURE_CACHE_PAGE_SIZE),
	/* (the arrays of a page each) */
	XBOX_TEXTURE_CACHE_ARRAY_PAGE_COUNT = XBOX_TEXTURE_CACHE_PAGE_COUNT,
#endif
	XBOX_TEXTURE_CACHE_ENTRY_SIZE = 0x20,
#if !defined(HALO_XBOX_CONSOLE) && !defined(HALO_PORT_TEXTURE_CACHE_SIZE_VARIES)
	XBOX_TEXTURE_CACHE_SIZE = HALO_PORT_TEXTURE_CACHE_SIZE,
#endif
	XBOX_TEXTURE_CACHE_PROTECTION = 0x404,
};

/* port: the most blocks (and textures) the cache keeps: one a page, as the
Xbox's, but no more than a data array holds (a short's count, data.c): a
cache of over 512 MB of pages (halo_port_capacity.h) has fewer blocks than
pages */
#define XBOX_TEXTURE_CACHE_BLOCK_COUNT MIN(XBOX_TEXTURE_CACHE_PAGE_COUNT, 0x7FFF)

#ifdef HALO_XBOX_CONSOLE
/* port: the console's cache is the size its memory class gives it
(port/xbox/src/xbox_memory.c: the Xbox's 22 MB on a 64 MB console, more on
a bigger one, halo_console_memory.h's extras), known before the cache is made;
the arrays of a page each are sized for the largest
(HALO_PORT_TEXTURE_CACHE_MAXIMUM_SIZE) */
unsigned long xbox_memory_texture_cache_size(void);

#define XBOX_TEXTURE_CACHE_SIZE ((long)xbox_memory_texture_cache_size())
#define XBOX_TEXTURE_CACHE_PAGE_COUNT (XBOX_TEXTURE_CACHE_SIZE >> XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS)
#define XBOX_TEXTURE_CACHE_STEALABLE_PAGE_COUNT (XBOX_TEXTURE_CACHE_PAGE_COUNT - \
	2 * (XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE / XBOX_TEXTURE_CACHE_PAGE_SIZE))
#define XBOX_TEXTURE_CACHE_ARRAY_PAGE_COUNT (HALO_PORT_TEXTURE_CACHE_MAXIMUM_SIZE >> 14)
#elif defined(HALO_PORT_TEXTURE_CACHE_SIZE_VARIES)
/* port: the Switch's cache follows the size of the window its host found
room for (halo_port_capacity.h), and the 64-bit desktop's whether
OpenSauce's tag window is mapped, known before the cache is made; the arrays
of a page each are sized for the largest, as the console's are */
#define XBOX_TEXTURE_CACHE_SIZE ((long)HALO_PORT_TEXTURE_CACHE_SIZE)
#define XBOX_TEXTURE_CACHE_PAGE_COUNT (XBOX_TEXTURE_CACHE_SIZE >> XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS)
#define XBOX_TEXTURE_CACHE_STEALABLE_PAGE_COUNT (XBOX_TEXTURE_CACHE_PAGE_COUNT - \
	2 * (XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE / XBOX_TEXTURE_CACHE_PAGE_SIZE))
#define XBOX_TEXTURE_CACHE_ARRAY_PAGE_COUNT (HALO_PORT_TEXTURE_CACHE_MAXIMUM_SIZE >> 14)
#endif

enum
{
	_bitmap_type_2d,
	_bitmap_type_3d,
	_bitmap_type_cube_map,
	NUMBER_OF_BITMAP_TYPES,
};

enum
{
	_bitmap_format_a8,
	_bitmap_format_y8,
	_bitmap_format_ay8,
	_bitmap_format_a8y8,
	_bitmap_format_unused1,
	_bitmap_format_unused2,
	_bitmap_format_r5g6b5,
	_bitmap_format_unused3,
	_bitmap_format_a1r5g5b5,
	_bitmap_format_a4r4g4b4,
	_bitmap_format_x8r8g8b8,
	_bitmap_format_a8r8g8b8,
	_bitmap_format_unused4,
	_bitmap_format_unused5,
	_bitmap_format_dxt1,
	_bitmap_format_dxt3,
	_bitmap_format_dxt5,
	_bitmap_format_p8_bump,
	NUMBER_OF_BITMAP_FORMATS,
};

enum
{
	_bitmap_has_power_of_two_dimensions_bit,
	_bitmap_compressed_bit,
	_bitmap_palettized_bit,
	_bitmap_swizzled_bit,
	_bitmap_linear_bit,
	_bitmap_v16u16_bit,
	_bitmap_allocated_bit,
	_bitmap_cached_bit,
	NUMBER_OF_BITMAP_FLAGS,
};

enum
{
	_bitmap_d3d_format_table_regular,
	_bitmap_d3d_format_table_linear,
	NUMBER_OF_BITMAP_D3D_FORMAT_TABLES,
};

/* ---------- macros */

/* ---------- structures */

struct xbox_texture_cache_globals
{
	struct data_array *textures;
	byte *base_address;
	struct lruv_cache *cache;
	boolean stolen_memory;
};

struct xbox_texture_cache_texture
{
	short identifier;
	short read_request_handle;
	boolean loaded;
	boolean used;
	struct bitmap_data *bitmap;
	D3DBaseTexture hardware_format;
};

struct texture_cache_debug_options
{
	boolean graph;
	boolean list;
};

typedef char verify_xbox_texture_cache_textures_offset[
	offsetof(
		struct xbox_texture_cache_globals,
		textures) == 0 ? 1 : -1];
#ifndef HALO_64BIT
typedef char verify_xbox_texture_cache_base_address_offset[
	offsetof(
		struct xbox_texture_cache_globals,
		base_address) == 0x4 ? 1 : -1];
typedef char verify_xbox_texture_cache_cache_offset[
	offsetof(
		struct xbox_texture_cache_globals,
		cache) == 0x8 ? 1 : -1];
typedef char verify_xbox_texture_cache_stolen_memory_offset[
	offsetof(
		struct xbox_texture_cache_globals,
		stolen_memory) == 0xC ? 1 : -1];
typedef char verify_xbox_texture_cache_globals_size[
	sizeof(struct xbox_texture_cache_globals) == 0x10 ? 1 : -1];
#endif
typedef char verify_xbox_texture_cache_texture_loaded_offset[
	offsetof(
		struct xbox_texture_cache_texture,
		loaded) == 0x4 ? 1 : -1];
typedef char verify_xbox_texture_cache_texture_used_offset[
	offsetof(
		struct xbox_texture_cache_texture,
		used) == 0x5 ? 1 : -1];
typedef char verify_xbox_texture_cache_texture_bitmap_offset[
	offsetof(
		struct xbox_texture_cache_texture,
		bitmap) == 0x8 ? 1 : -1];
#ifndef HALO_64BIT
typedef char verify_xbox_texture_cache_texture_hardware_format_offset[
	offsetof(
		struct xbox_texture_cache_texture,
		hardware_format) == 0xC ? 1 : -1];
typedef char verify_xbox_texture_cache_texture_size[
	sizeof(struct xbox_texture_cache_texture) == 0x20 ? 1 : -1];
#endif
/* ---------- prototypes */

static boolean texture_cache_locked_block_proc(
	long block_index);
static void texture_cache_delete_block_proc(
	long block_index);
static const char *texture_cache_name_block_proc(
	long block_index);
long bitmap_format_to_d3d_format(
	short format,
	word flags);
long bitmap_format_to_d3d_linear_format(
	short format,
	word flags);
static boolean compare(
	struct bitmap_data *first,
	struct bitmap_data *second);
static void texture_cache_initialize_hardware_format(
	struct bitmap_data *bitmap,
	D3DBaseTexture *texture);
static void render_inverse_transform_screen_point(
	real_point2d const *screen_position,
	real_point3d *world_position,
	real_vector3d *world_vector);
static boolean texture_cache_start_loading_bitmap(
	struct bitmap_data *bitmap,
	boolean block);
static boolean texture_cache_bitmap_valid(
	struct bitmap_data *bitmap);

/* ---------- globals */

static const long bitmap_d3d_format_tables
	[NUMBER_OF_BITMAP_D3D_FORMAT_TABLES][NUMBER_OF_BITMAP_FORMATS] =
{
	{
		D3DFMT_A8,
		D3DFMT_L8,
		D3DFMT_AL8,
		D3DFMT_A8L8,
		NONE,
		NONE,
		D3DFMT_R5G6B5,
		NONE,
		D3DFMT_A1R5G5B5,
		D3DFMT_A4R4G4B4,
		D3DFMT_X8R8G8B8,
		D3DFMT_A8R8G8B8,
		NONE,
		NONE,
		D3DFMT_DXT1,
		D3DFMT_DXT3,
		D3DFMT_DXT5,
		D3DFMT_P8,
	},
	{
		D3DFMT_LIN_A8,
		D3DFMT_LIN_L8,
		D3DFMT_LIN_AL8,
		D3DFMT_LIN_A8L8,
		NONE,
		NONE,
		D3DFMT_LIN_R5G6B5,
		NONE,
		D3DFMT_LIN_A1R5G5B5,
		D3DFMT_LIN_A4R4G4B4,
		D3DFMT_LIN_X8R8G8B8,
		D3DFMT_LIN_A8R8G8B8,
		NONE,
		NONE,
		NONE,
		NONE,
		NONE,
		NONE,
	},
};
#ifndef HALO_CONSOLE_NO_DEBUG_TOOLS
/* provisional name: the January map leaves this .bss array unnamed; it holds the debug
 * listing's cached bitmaps */
static struct bitmap_data *texture_cache_debug_bitmaps[XBOX_TEXTURE_CACHE_ARRAY_PAGE_COUNT];
#endif
static struct xbox_texture_cache_globals xbox_texture_cache_globals;
#ifdef HALO_XBOX_CONSOLE
/* port: the tag cache's memory an Xbox map leaves free, lent to the cache
for that map (texture_cache_lend): the cache's pages then run from the
lower of the two memories to the end of the upper, and a block kept locked
holds it off what lies between them (the map's structure BSPs, and what
else lies there).
Based on Halo 1 Unlimited by Llama Juice (AnthonyChester3D), CC0, commit
e2990206. */
static struct
{
	byte *start;            /* (NULL: none lent) */
	long size;
	long gap_block_index;   /* the locked block between the two (NONE: none) */
	long page_count;        /* the cache's pages while lent, the gap's too */
	long gap_page_count;
} texture_cache_lent = { NULL, 0, NONE, 0, 0 };

static void texture_cache_unlend(
	void);
void platform_log(char const *format, ...);
#endif
struct texture_cache_debug_options texture_cache_debug_options = {0};
boolean debug_texture_cache = FALSE;
static unsigned long texture_cache_last_failure_time = 0;
#ifdef HALO_CONSOLE_FAST_PATHS
/* port: (CONSOLE_FAST_PATHS_TEXTURE_LOOKUP, texture_cache_bitmap_hardware_format_kept
below) changes when the cache is flushed, made valid or let go: every
entry kept before is forgotten */
static unsigned long texture_memo_generation = 1;
#endif
#ifdef HALO_HALO2
/* port: a Halo 3 level's bitmaps loaded from a smaller level of their own
mipmaps when the cache has no room (texture_cache_lowered_block_new, below):
the level's counts, said every 300 frames; the tick of the last load that
found no room; the pages the frame's loads with no room wanted (each bitmap
once); the bitmaps lowered and by how many levels */
enum
{
	TEXTURE_CACHE_LOWERED_SLOTS = 2048,
	TEXTURE_CACHE_SHORT_SLOTS = 256,
};

static struct
{
	boolean any;
	boolean log;
	long lowered;
	long lowered_by_room;
	long raised;
	long no_room;
	long short_tick;
	long short_count;
	long raise_tick;
	long run_tick;
	long run_pages;
	long idle_pages;
	long logged_short;
	struct bitmap_data *short_bitmaps[TEXTURE_CACHE_SHORT_SLOTS];
	struct
	{
		long above_pages;
		long wanted_pages;
	} shorts[TEXTURE_CACHE_SHORT_SLOTS];
	struct
	{
		struct bitmap_data *bitmap;
		short levels;
	} levels[TEXTURE_CACHE_LOWERED_SLOTS];
} texture_cache_lowering;

static boolean texture_cache_lowering_active(void);
static short texture_cache_texture_lowered_levels(
	struct bitmap_data *bitmap,
	struct xbox_texture_cache_texture *texture);
static boolean texture_cache_lowered_raise_ready(
	struct bitmap_data *bitmap);
static void texture_cache_lowering_frame(void);
#endif

/* ---------- public code */

void texture_cache_delete(
	void)
{
#ifdef HALO_CONSOLE_FAST_PATHS
	texture_memo_generation++;
#endif
	data_dispose(xbox_texture_cache_globals.textures);
	lruv_delete(xbox_texture_cache_globals.cache);

	return;
}

void texture_cache_open(
	void)
{
#ifdef HALO_CONSOLE_FAST_PATHS
	texture_memo_generation++;
#endif
#ifdef HALO_XBOX_CONSOLE
	/* port: (the tag cache is the next map's: nothing of it stays lent) */
	texture_cache_unlend();
#endif
	data_make_valid(xbox_texture_cache_globals.textures);
#ifdef HALO_HALO2
	/* port: (a level's counts, from none; changes no game state) */
	memset(&texture_cache_lowering, 0, sizeof(texture_cache_lowering));
	texture_cache_lowering.log = getenv("HALO_TEXTURE_LOWER_LOG") != NULL;
#endif

	return;
}

#ifdef HALO_CONSOLE_TICK_OVERLAP
static void texture_cache_overlap_lock(void);
static void texture_cache_overlap_unlock(void);
#endif

void texture_cache_idle(
	void)
{
#ifdef HALO_CONSOLE_TICK_OVERLAP
	/* port: (the render's, held while a tick runs: above) */
	if (halo_epoch_active)
	{
		texture_cache_overlap_lock();
		lruv_idle(xbox_texture_cache_globals.cache);
#ifdef HALO_HALO2
		/* port: (below) */
		texture_cache_lowering_frame();
#endif
		texture_cache_overlap_unlock();
		return;
	}
#endif
	lruv_idle(xbox_texture_cache_globals.cache);
#ifdef HALO_HALO2
	/* port: (a Halo 3 level's lowered bitmaps counted: the frame's line) */
	texture_cache_lowering_frame();
#endif

	return;
}

void texture_cache_bitmap_new(
	long bitmap_tag_index,
	struct bitmap_data *bitmap)
{
	struct bitmap_group *bitmap_group;

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		157,
		!TEST_FLAG(bitmap->flags, _bitmap_cached_bit));
	SET_FLAG(bitmap->flags, _bitmap_cached_bit, TRUE);
	bitmap->cache_block_index = NONE;
	bitmap->base_address = XBOX_NULL;
	bitmap->hardware_format = XBOX_NULL;
	bitmap_group = bitmap_group_get(bitmap_tag_index);
	bitmap->pixels_offset += bitmap_group->pixel_data.file_offset;
	bitmap->pixels_size = bitmap_get_pixel_data_size(bitmap);
	bitmap->tag_index = bitmap_tag_index;
	bitmap->base_address = XBOX_NULL;
	bitmap->hardware_format = XBOX_NULL;
	bitmap->cache_block_index = NONE;

	return;
}

void texture_cache_bitmap_delete(
	struct bitmap_data *bitmap)
{
	long cache_block_index;

	if (TEST_FLAG(bitmap->flags, _bitmap_cached_bit))
	{
		cache_block_index = bitmap->cache_block_index;
		if (cache_block_index != NONE)
		{
			lruv_block_delete(
				xbox_texture_cache_globals.cache,
				cache_block_index);
		}
		SET_FLAG(bitmap->flags, _bitmap_cached_bit, FALSE);
		bitmap->cache_block_index = NONE;
		bitmap->base_address = XBOX_NULL;
	}

	return;
}

void *texture_cache_steal_memory(
	long size)
{
	long page_count;
	long remaining_page_count;
	byte *base_address;
	long stolen_size;
	byte *stolen_address;
	byte *end_guard_address;

#ifdef HALO_XBOX_CONSOLE
	/* port: the tag cache's memory given back first: what is taken is the
	end of the cache's own (a movie's, a Custom Edition map's load) */
	texture_cache_unlend();
#endif
	page_count = size / XBOX_TEXTURE_CACHE_PAGE_SIZE + 1;
	remaining_page_count =
		XBOX_TEXTURE_CACHE_STEALABLE_PAGE_COUNT - page_count;
	base_address =
		(byte *)physical_memory_get_texture_cache_base_address() +
		remaining_page_count * XBOX_TEXTURE_CACHE_PAGE_SIZE;
	stolen_size = page_count * XBOX_TEXTURE_CACHE_PAGE_SIZE;
	stolen_address =
		base_address + XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE;
	end_guard_address =
		base_address + XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE + stolen_size;

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		0x13F,
		remaining_page_count>0);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		0x140,
		!xbox_texture_cache_globals.stolen_memory);
	/* port: said in a release build too, where the assert isn't checked: a
	second taker breaks the cache (bink_playback_stop_for_texture_cache) */
	if (xbox_texture_cache_globals.stolen_memory)
		error(_error_silent, "### ERROR texture cache: its memory taken again while taken (%ld bytes)", size);
	lruv_resize(
		xbox_texture_cache_globals.cache,
		remaining_page_count);
	XPhysicalProtect(
		stolen_address,
		stolen_size,
		PAGE_READWRITE);
	XPhysicalProtect(
		base_address,
		XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE,
		PAGE_READONLY);
	XPhysicalProtect(
		end_guard_address,
		XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE,
		PAGE_READONLY);
	xbox_texture_cache_globals.stolen_memory = TRUE;

	return stolen_address;
}

void texture_cache_return_memory(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		345,
		xbox_texture_cache_globals.stolen_memory);
	lruv_resize(
		xbox_texture_cache_globals.cache,
		XBOX_TEXTURE_CACHE_PAGE_COUNT);
	XPhysicalProtect(
		physical_memory_get_texture_cache_base_address(),
		XBOX_TEXTURE_CACHE_SIZE,
		XBOX_TEXTURE_CACHE_PROTECTION);
	xbox_texture_cache_globals.stolen_memory = FALSE;

	return;
}

#if defined(HALO_CUSTOM_EDITION) && defined(HALO_CONSOLE_CE_SHARED_TAG_CACHE)
/* (a 64 MB console's Custom Edition load borrows the cache: port/xbox's
xbox_ce_files.c) */
unsigned char texture_cache_memory_stolen(
	void)
{
	return xbox_texture_cache_globals.stolen_memory;
}

long texture_cache_stealable_size(
	void)
{
	return (XBOX_TEXTURE_CACHE_STEALABLE_PAGE_COUNT - 2) * XBOX_TEXTURE_CACHE_PAGE_SIZE;
}
#endif

static const char *texture_cache_name_block_proc(
	long block_index)
{
	struct xbox_texture_cache_texture *texture = datum_get(
		xbox_texture_cache_globals.textures,
		block_index);

	return tag_get_name(texture->bitmap->tag_index);
}

long bitmap_format_to_d3d_format(
	short format,
	word flags)
{
	const long *table =
		bitmap_d3d_format_tables[_bitmap_d3d_format_table_regular];

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		481,
		format>=0 && format<NUMBER_OF_BITMAP_FORMATS);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		482,
		table[format]!=NONE);
	if (TEST_FLAG(flags, _bitmap_v16u16_bit) &&
		(format == _bitmap_format_x8r8g8b8 || format == _bitmap_format_a8r8g8b8))
	{
		return D3DFMT_V16U16;
	}

	return table[format];
}

long bitmap_format_to_d3d_linear_format(
	short format,
	word flags)
{
	const long *table =
		bitmap_d3d_format_tables[_bitmap_d3d_format_table_linear];

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		518,
		format>=0 && format<NUMBER_OF_BITMAP_FORMATS);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		519,
		table[format]!=NONE);
	if (TEST_FLAG(flags, _bitmap_v16u16_bit) &&
		(format == _bitmap_format_x8r8g8b8 || format == _bitmap_format_a8r8g8b8))
	{
		return D3DFMT_LIN_V16U16;
	}

	return table[format];
}

static boolean compare(
	struct bitmap_data *first,
	struct bitmap_data *second)
{
	long difference = rasterizer_xbox_bitmap_get_pixel_data_size(first) -
		rasterizer_xbox_bitmap_get_pixel_data_size(second);

	return difference > 0;
}

#ifdef HALO_XBOX_CONSOLE
/* port: the cache on its own memory again (the original Xbox: the tag
cache's memory it was lent given back): emptied, waiting for the GPU to be
done with each texture (texture_cache_delete_block_proc), and that memory
cached again, as tag data is read into it.
Based on Halo 1 Unlimited by Llama Juice (AnthonyChester3D), CC0, commit
e2990206. */
static void texture_cache_unlend(
	void)
{
	if (!texture_cache_lent.start)
		return;
	IDirect3DDevice8_KickPushBuffer(global_d3d_device);
	lruv_flush(xbox_texture_cache_globals.cache);
	texture_cache_lent.gap_block_index = NONE;
	XPhysicalProtect(texture_cache_lent.start, texture_cache_lent.size, PAGE_READWRITE);
	lruv_initialize(
		xbox_texture_cache_globals.cache,
		"xbox texture cache",
		XBOX_TEXTURE_CACHE_PAGE_COUNT,
		XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS,
		XBOX_TEXTURE_CACHE_BLOCK_COUNT,
		texture_cache_delete_block_proc,
		texture_cache_locked_block_proc);
	xbox_texture_cache_globals.base_address = physical_memory_get_texture_cache_base_address();
	texture_cache_lent.start = NULL;
	texture_cache_lent.size = 0;
	texture_cache_lent.page_count = 0;
	texture_cache_lent.gap_page_count = 0;
}

/* port: size bytes from start (the tag cache's memory between an Xbox map's
tags and its lowest structure BSP: cache_files.c) lent to the cache until
the map closes (texture_cache_close), the next opens, or the cache's memory
is taken (texture_cache_steal_memory). The two memories are whole pages of
the cache from the lower one's start; the pages between them are one locked
block. Nothing is lent while the cache's memory is taken, or where the two
would overlap, or past the arrays of a page each.
Based on Halo 1 Unlimited by Llama Juice (AnthonyChester3D), CC0, commit
e2990206. */
void texture_cache_lend(
	void *start,
	long size)
{
	byte *own = physical_memory_get_texture_cache_base_address();
	long own_size = XBOX_TEXTURE_CACHE_SIZE;
	byte *lent = (byte *)start;
	byte *low, *high, *first_end, *second_start, *second_end;
	long page_count, gap_first, gap_last;

	texture_cache_unlend();
	if (xbox_texture_cache_globals.stolen_memory || !lent || size < XBOX_TEXTURE_CACHE_PAGE_SIZE ||
		(lent < own + own_size && lent + size > own))
	{
		return;
	}
	low = lent < own ? lent : own;
	high = lent < own ? own : lent;
	first_end = lent < own ? lent + size : own + own_size;
	second_end = lent < own ? own + own_size : lent + size;
	/* (pages counted from low: the first memory's whole pages, then the
	second's from its first whole page) */
	gap_first = (long)(first_end - low) / XBOX_TEXTURE_CACHE_PAGE_SIZE;
	gap_last = (long)((high - low) + XBOX_TEXTURE_CACHE_PAGE_SIZE - 1) / XBOX_TEXTURE_CACHE_PAGE_SIZE;
	second_start = low + gap_last * XBOX_TEXTURE_CACHE_PAGE_SIZE;
	page_count = (long)(second_end - low) / XBOX_TEXTURE_CACHE_PAGE_SIZE;
	if (second_start >= second_end || page_count <= gap_last || page_count > XBOX_TEXTURE_CACHE_ARRAY_PAGE_COUNT)
	{
		platform_log("texture cache: the tag cache's %ld KB free not lent (%ld pages in all, out of reach)",
			size / 1024, page_count);
		return;
	}

	/* (what was written there through the CPU's caches - the tag cache's
	fill as the map loaded - written out now, or later, over textures, once
	the memory is write-combined) */
	__asm__ volatile("wbinvd" : : : "memory");
	IDirect3DDevice8_KickPushBuffer(global_d3d_device);
	lruv_flush(xbox_texture_cache_globals.cache);
	XPhysicalProtect(lent, size, XBOX_TEXTURE_CACHE_PROTECTION);
	lruv_initialize(
		xbox_texture_cache_globals.cache,
		"xbox texture cache",
		page_count,
		XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS,
		XBOX_TEXTURE_CACHE_BLOCK_COUNT,
		texture_cache_delete_block_proc,
		texture_cache_locked_block_proc);
	texture_cache_lent.gap_block_index = gap_last > gap_first ?
		lruv_block_new_at(xbox_texture_cache_globals.cache, gap_first, gap_last - gap_first) : NONE;
	if (gap_last > gap_first && texture_cache_lent.gap_block_index == NONE)
	{
		/* (no block for what lies between: the cache stays on its own) */
		XPhysicalProtect(lent, size, PAGE_READWRITE);
		lruv_initialize(
			xbox_texture_cache_globals.cache,
			"xbox texture cache",
			XBOX_TEXTURE_CACHE_PAGE_COUNT,
			XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS,
			XBOX_TEXTURE_CACHE_BLOCK_COUNT,
			texture_cache_delete_block_proc,
			texture_cache_locked_block_proc);
		return;
	}
	xbox_texture_cache_globals.base_address = low;
	texture_cache_lent.start = lent;
	texture_cache_lent.size = size;
	texture_cache_lent.page_count = page_count;
	texture_cache_lent.gap_page_count = gap_last - gap_first;
	platform_log("texture cache: %ld KB of the tag cache lent for this map: %ld KB in all (its own %ld KB)",
		size / 1024, (page_count - texture_cache_lent.gap_page_count) * (XBOX_TEXTURE_CACHE_PAGE_SIZE / 1024),
		own_size / 1024);
}

/* port: where the memory lent ends (NULL: none lent), which a structure
BSP's load leaves as it is (cache_files.c) */
void *texture_cache_lent_end(
	void)
{
	return texture_cache_lent.start ? texture_cache_lent.start + texture_cache_lent.size : NULL;
}

/* port: the cache's memory in all, lent included (KB) */
long texture_cache_usable_kilobytes(
	void)
{
	return texture_cache_lent.start ?
		(texture_cache_lent.page_count - texture_cache_lent.gap_page_count) * (XBOX_TEXTURE_CACHE_PAGE_SIZE / 1024) :
		XBOX_TEXTURE_CACHE_SIZE / 1024;
}
#endif

void texture_cache_flush(
	void)
{
#ifdef HALO_CONSOLE_FAST_PATHS
	texture_memo_generation++;
#endif
	IDirect3DDevice8_KickPushBuffer(global_d3d_device);
	IDirect3DDevice8_IsBusy(global_d3d_device);
	lruv_flush(xbox_texture_cache_globals.cache);

	return;
}

static boolean texture_cache_locked_block_proc(
	long block_index)
{
	struct xbox_texture_cache_texture *texture;

#ifdef HALO_XBOX_CONSOLE
	/* port: the block between the cache's own memory and the tag cache's
	it is lent is never given up */
	if (texture_cache_lent.start && block_index == texture_cache_lent.gap_block_index)
		return TRUE;
#endif
	texture = datum_get(
		xbox_texture_cache_globals.textures,
		block_index);

	return !texture->loaded ||
		IDirect3DBaseTexture8_IsBusy(&texture->hardware_format);
}

static void texture_cache_delete_block_proc(
	long block_index)
{
	struct xbox_texture_cache_texture *texture;
	struct xbox_texture_cache_texture *cache_entry;

#ifdef HALO_XBOX_CONSOLE
	/* port: that block holds no texture */
	if (texture_cache_lent.gap_block_index != NONE && block_index == texture_cache_lent.gap_block_index)
	{
		texture_cache_lent.gap_block_index = NONE;
		return;
	}
#endif
	texture = datum_get(
		xbox_texture_cache_globals.textures,
		block_index);
	do
	{
		cache_entry = datum_get(
			xbox_texture_cache_globals.textures,
			block_index);
	}
	while (!cache_entry->loaded ||
		IDirect3DBaseTexture8_IsBusy(&cache_entry->hardware_format));

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		0x187,
		texture->bitmap->cache_block_index==block_index);
	texture->bitmap->cache_block_index = NONE;
	texture->bitmap->base_address = XBOX_NULL;
	datum_delete(
		xbox_texture_cache_globals.textures,
		block_index);

	return;
}

static void texture_cache_initialize_hardware_format(
	struct bitmap_data *bitmap,
	D3DBaseTexture *texture)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		532,
		bitmap);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		533,
		texture);

	texture->Data = 0;
	texture->Lock = 0;
	texture->Common = D3DCOMMON_TYPE_TEXTURE | 1;
	if (TEST_FLAG(bitmap->flags, _bitmap_linear_bit))
	{
		texture->Format =
			(bitmap_format_to_d3d_linear_format(bitmap->format, bitmap->flags) << D3DFORMAT_FORMAT_SHIFT) |
			(1 << D3DFORMAT_MIPMAP_SHIFT) |
			(2 << D3DFORMAT_DIMENSION_SHIFT) |
			D3DFORMAT_BORDERSOURCE_COLOR |
			D3DFORMAT_DMACHANNEL_A;
		/* port: (the pitch in whole steps, a Halo PC map's rounded up:
		texture_cache_bitmap_valid; unsigned, since 256 steps shifted into
		the top byte overflow a signed long. Found in chester's GulchCE) */
		texture->Size =
			(((unsigned long)(bitmap_mipmap_get_row_pitch(bitmap, 0) + D3DTEXTURE_PITCH_ALIGNMENT - 1) /
				D3DTEXTURE_PITCH_ALIGNMENT - 1) <<
				D3DSIZE_PITCH_SHIFT) |
			((bitmap->height - 1) << D3DSIZE_HEIGHT_SHIFT) |
			(bitmap->width - 1);
#ifdef HALO_CUSTOM_EDITION
		/* port: a Custom Edition map's linear bitmap has its rows as Halo PC
		lays them out, a row's texels after the last's, whatever the pitch */
		{
			extern boolean cache_file_tags_are_ce(void);

			if (cache_file_tags_are_ce())
				texture->Common |= D3DCOMMON_PORT_PC_LAYOUT;
		}
#endif
	}
	else
	{
		texture->Format =
			(floor_log2(bitmap->depth) << D3DFORMAT_PSIZE_SHIFT) |
			(floor_log2(bitmap->height) << D3DFORMAT_VSIZE_SHIFT) |
			(floor_log2(bitmap->width) << D3DFORMAT_USIZE_SHIFT) |
			(bitmap_format_to_d3d_format(bitmap->format, bitmap->flags) << D3DFORMAT_FORMAT_SHIFT) |
			((bitmap->type == _bitmap_type_3d ? 3 : 2) << D3DFORMAT_DIMENSION_SHIFT) |
			((rasterizer_xbox_bitmap_get_max_mipmap_count(bitmap) + 1) << D3DFORMAT_MIPMAP_SHIFT) |
			(bitmap->type == _bitmap_type_cube_map ? D3DFORMAT_CUBEMAP : 0) |
			D3DFORMAT_BORDERSOURCE_COLOR |
			D3DFORMAT_DMACHANNEL_A;
		texture->Size = 0;
#ifdef HALO_CUSTOM_EDITION
		/* port: a Custom Edition map's bitmap has its pixels as Halo PC lays
		them out: uploaded as they are, not rearranged as the Xbox's */
		{
			extern boolean cache_file_tags_are_ce(void);

			if (cache_file_tags_are_ce())
				texture->Common |= D3DCOMMON_PORT_PC_LAYOUT;
		}
#endif
	}
#ifdef HALO_CUSTOM_EDITION
	/* port: a Custom Edition map's HUD meter, its channels Halo PC's
	(port/common/content/game/ce_hud.c) */
	{
		extern boolean ce_hud_bitmap_is_meter(void const *bitmap);

		if (ce_hud_bitmap_is_meter(bitmap))
			texture->Common |= D3DCOMMON_PORT_PC_METER;
	}
	/* port: a Custom Edition map's bitmap in MCC's high-quality compression,
	made DXT5's format: its blocks BC7's (port/common/content/game/ce_repairs.c) */
	{
		extern boolean cache_file_tags_are_ce(void);
		extern boolean ce_bitmap_is_bc7(void const *bitmap);

		if (!TEST_FLAG(bitmap->flags, _bitmap_linear_bit) && cache_file_tags_are_ce() && ce_bitmap_is_bc7(bitmap))
			texture->Format = (texture->Format & ~D3DFORMAT_FORMAT_MASK) | (D3DFMT_PORT_BC7 << D3DFORMAT_FORMAT_SHIFT);
	}
	/* port: a Custom Edition map's model multipurpose map, its channels
	Halo PC's (port/common/content/game/ce_models.c) */
	{
		extern boolean ce_models_bitmap_is_multipurpose(void const *bitmap);

		if (ce_models_bitmap_is_multipurpose(bitmap))
			texture->Common |= D3DCOMMON_PORT_PC_MULTIPURPOSE;
	}
#endif
	IDirect3DBaseTexture8_Register(texture, xbox_pointer(bitmap->base_address));

	return;
}

static void render_inverse_transform_screen_point(
	real_point2d const *screen_position,
	real_point3d *world_position,
	real_vector3d *world_vector)
{
	real screen_x;
	real screen_y;
	real_vector3d delta0;
	real_vector3d delta1;
	real_point3d point;

	screen_x = screen_position->x * (1.0f / 640.0f);
	screen_y = 1.0f - screen_position->y * (1.0f / 480.0f);
	add_vectors3d(
		(real_vector3d const *)&render.frustum.world_vertices[4],
		global_zero_vector3d,
		(real_vector3d *)world_position);

	delta0.i = render.frustum.world_vertices[1].n[0] - render.frustum.world_vertices[0].n[0];
	delta0.j = render.frustum.world_vertices[1].n[1] - render.frustum.world_vertices[0].n[1];
	delta0.k = render.frustum.world_vertices[1].n[2] - render.frustum.world_vertices[0].n[2];
	delta1.i = render.frustum.world_vertices[2].n[0] - render.frustum.world_vertices[0].n[0];
	delta1.j = render.frustum.world_vertices[2].n[1] - render.frustum.world_vertices[0].n[1];
	delta1.k = render.frustum.world_vertices[2].n[2] - render.frustum.world_vertices[0].n[2];

	point.x = delta0.i * screen_x + render.frustum.world_vertices[0].n[0];
	point.y = delta0.j * screen_x + render.frustum.world_vertices[0].n[1];
	point.z = delta0.k * screen_x + render.frustum.world_vertices[0].n[2];
	point.x = delta1.i * screen_y + point.x;
	point.y = delta1.j * screen_y + point.y;
	point.z = delta1.k * screen_y + point.z;

	world_vector->i = point.x - world_position->x;
	world_vector->j = point.y - world_position->y;
	world_vector->k = point.z - world_position->z;

	return;
}

void texture_cache_new(
	void)
{
	xbox_texture_cache_globals.textures = data_new(
		"xbox texture",
		XBOX_TEXTURE_CACHE_BLOCK_COUNT,
#ifdef HALO_64BIT
		/* the entry holds a native bitmap pointer */
		MAX(XBOX_TEXTURE_CACHE_ENTRY_SIZE, sizeof(struct xbox_texture_cache_texture)));
#else
		XBOX_TEXTURE_CACHE_ENTRY_SIZE);
#endif
	match_vassert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		98,
		xbox_texture_cache_globals.textures != NULL,
		"xbox_texture_cache_globals.textures");
	xbox_texture_cache_globals.cache = lruv_new(
		"xbox texture cache",
		XBOX_TEXTURE_CACHE_PAGE_COUNT,
		XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS,
		XBOX_TEXTURE_CACHE_BLOCK_COUNT,
		texture_cache_delete_block_proc,
		texture_cache_locked_block_proc);
	match_vassert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		102,
		xbox_texture_cache_globals.cache != NULL,
		"xbox_texture_cache_globals.cache");
	xbox_texture_cache_globals.base_address =
		physical_memory_get_texture_cache_base_address();
	match_vassert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		105,
		xbox_texture_cache_globals.base_address != NULL,
		"xbox_texture_cache_globals.base_address");
#ifdef HALO_PORT_TEXTURE_CACHE_SIZE_VARIES
	{
		void platform_log(char const *format, ...);

		/* port: the cache's size follows the window's, or OpenSauce's
		(halo_port_capacity.h), so each run says what it got */
		platform_log("texture cache: %ld MB, %ld pages of 16 KB, at %p",
			XBOX_TEXTURE_CACHE_SIZE / (1024 * 1024), XBOX_TEXTURE_CACHE_PAGE_COUNT,
			xbox_texture_cache_globals.base_address);
	}
#endif

	return;
}

void texture_cache_close(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		133,
		!xbox_texture_cache_globals.stolen_memory);
#ifdef HALO_XBOX_CONSOLE
	/* port: the tag cache's memory given back with the map */
	texture_cache_unlend();
#endif
	texture_cache_flush();
	data_make_invalid(xbox_texture_cache_globals.textures);

	return;
}

#ifdef HALO_XBOX_CONSOLE
/* port: a linear bitmap whose rows are packed, a row's texels after the
last's, though they are not whole steps of the pitch (a map pack's, its tags
converted from Halo PC's: CE+'s ui.map's cex_grad, 10 texels wide): the
hardware reads rows a pitch apart, so once read its rows are spread to the
pitch, in place (its cache block holds the padded size:
rasterizer_xbox_bitmap_get_pixel_data_size). Called on a bitmap whose sizes
texture_cache_bitmap_valid has checked */
static boolean texture_cache_bitmap_rows_packed(
	struct bitmap_data *bitmap)
{
	long row_pitch = bitmap_mipmap_get_row_pitch(bitmap, 0);

	return TEST_FLAG(bitmap->flags, _bitmap_linear_bit) &&
		bitmap->type == _bitmap_type_2d &&
		row_pitch % D3DTEXTURE_PITCH_ALIGNMENT != 0 &&
		bitmap->pixels_size == row_pitch * bitmap->height;
}

static void texture_cache_bitmap_spread_rows(
	struct bitmap_data *bitmap)
{
	long row_pitch = bitmap_mipmap_get_row_pitch(bitmap, 0);
	long pitch = (row_pitch + D3DTEXTURE_PITCH_ALIGNMENT - 1) & ~(D3DTEXTURE_PITCH_ALIGNMENT - 1);
	byte *pixels = xbox_pointer(bitmap->base_address);
	long row;

	for (row = bitmap->height - 1; row > 0; row--)
	{
		memmove(pixels + row * pitch, pixels + row * row_pitch, row_pitch);
	}

	return;
}
#endif

#ifdef HALO_CONSOLE_MAP_BROWSER
/* port: a bitmap of the Map Browser's own, width by height square and a power of
two, its pixels X8R8G8B8 and swizzled in contiguous memory, drawn without the cache
(port/xbox/game/xbox_maps_screen.c) */
void texture_cache_map_browser_bitmap(
	struct bitmap_data *bitmap,
	void *pixels,
	short size)
{
	static D3DBaseTexture texture;

	memset(bitmap, 0, sizeof(*bitmap));
	bitmap->signature = 'bitm';
	bitmap->width = size;
	bitmap->height = size;
	bitmap->depth = 1;
	bitmap->type = _bitmap_type_2d;
	bitmap->format = _bitmap_format_x8r8g8b8;
	bitmap->flags = FLAG(_bitmap_has_power_of_two_dimensions_bit) | FLAG(_bitmap_swizzled_bit);
	bitmap->pixels_size = size * size * 4;
	bitmap->tag_index = NONE;
	bitmap->cache_block_index = NONE;
	bitmap->base_address = pixels;
	texture_cache_initialize_hardware_format(bitmap, &texture);
	bitmap->hardware_format = &texture;
}
#endif

/* port: whether a map's bitmap is one the hardware format can describe and
the texture cache can size: a type and format the tables have, sizes up to
the device's (D3DDevice_GetDeviceCaps: 4096, a volume 512; retail's are 2048
and 32 at most), mipmaps its sizes have, the compressed flag its format's,
and a linear one's rows as Size can hold them. Its pixels are read and its
hardware format built from these; a bad one isn't loaded, said once. */
static boolean texture_cache_bitmap_valid(
	struct bitmap_data *bitmap)
{
	static boolean reported = FALSE;
	boolean linear = TEST_FLAG(bitmap->flags, _bitmap_linear_bit);
	short maximum_dimension = bitmap->type==_bitmap_type_3d ? 512 : 4096;
	boolean valid =
		VALID_INDEX(bitmap->type, NUMBER_OF_BITMAP_TYPES) &&
		VALID_INDEX(bitmap->format, NUMBER_OF_BITMAP_FORMATS) &&
		bitmap->width>0 && bitmap->width<=maximum_dimension &&
		bitmap->height>0 && bitmap->height<=maximum_dimension &&
		bitmap->depth>0 && bitmap->depth<=maximum_dimension &&
		bitmap->mipmap_count>=0 &&
		bitmap->mipmap_count<=floor_log2(MAX(bitmap->width, MAX(bitmap->height, bitmap->depth))) &&
		bitmap->pixels_size>=0;

	/* Only MCC-owned normalized resources take this admission path. Their
	linear rows have already been padded by the MCC bitmap adapter. */
	if (mcc_cache_tags_loaded() && mcc_cache_bitmap_valid(bitmap))
		return TRUE;

	if (valid)
	{
		boolean compressed_format =
			bitmap->format>=_bitmap_format_dxt1 && bitmap->format<=_bitmap_format_dxt5;
		boolean compressed_flag = TEST_FLAG(bitmap->flags, _bitmap_compressed_bit) ? TRUE : FALSE;

		valid =
			bitmap_d3d_format_tables[linear ? _bitmap_d3d_format_table_linear : _bitmap_d3d_format_table_regular][bitmap->format]!=NONE &&
			compressed_flag==compressed_format;
	}
	if (valid && linear)
	{
		long row_pitch = bitmap_mipmap_get_row_pitch(bitmap, 0);
		long steps = (row_pitch+D3DTEXTURE_PITCH_ALIGNMENT-1)/D3DTEXTURE_PITCH_ALIGNMENT;
		boolean any_pitch = FALSE;

#ifdef HALO_CUSTOM_EDITION
		/* port: a Custom Edition map's linear rows need not be whole steps
		of the pitch: Halo PC's are a row's texels long, and are read so
		(texture_cache_initialize_hardware_format). Sanctuary's kill icons
		were never drawn (OpenCE's build-147 found them: xshxdex98) */
		{
			extern boolean cache_file_tags_are_ce(void);

			any_pitch = cache_file_tags_are_ce();
		}
#endif
#ifdef HALO_XBOX_CONSOLE
		/* port: packed rows are spread to the pitch once read (above) */
		any_pitch = any_pitch || texture_cache_bitmap_rows_packed(bitmap);
#endif
		valid =
			row_pitch>0 &&
			(row_pitch%D3DTEXTURE_PITCH_ALIGNMENT==0 || any_pitch) &&
			steps<=(long)((D3DSIZE_PITCH_MASK>>D3DSIZE_PITCH_SHIFT)+1);
	}
	if (!valid && !reported)
	{
		error(
			_error_silent,
			"### ERROR bitmap %s (#%dx#%dx#%d, format #%d, type #%d) can't be cached; it isn't drawn",
			tag_get_name(bitmap->tag_index),
			bitmap->width,
			bitmap->height,
			bitmap->depth,
			bitmap->format,
			bitmap->type);
		reported = TRUE;
	}

	return valid;
}

#ifdef HALO_HALO2
/* port: a Halo 3 level's bitmaps when the cache has no room for all a frame
draws (a level's weapons, armour, lightmaps and surfaces can want more than
the Vita's 22 MB): a bitmap is loaded from a smaller level of its own
mipmaps (a quarter of the bytes a level), no smaller than 64 texels on its
long side, instead of the stand-in the cache draws for one it has no room
for. A load that finds no room at its size is lowered as few levels as fit.
When a frame's loads found no room, the largest bitmaps in the cache are let
go before the next frame, to load again a level lower, until the pages
wanted are free: for a bitmap drawn with the stand-in, by any; for a lowered
one's next level up and a megabyte to spare, only by bitmaps larger than
that level - the largest bitmaps are the ones softened, the fewest for the
room. A Halo 3 map keeps
a bitmap's top levels in a page of their own, apart from the page with its
others, which the bitmap needs. The pixels are the bitmap's own, its levels
from that one down, so the hardware format is the one a bitmap of that
level's size would have; its kind and the port's marks are the bitmap's. A
lowered bitmap goes a level up when the cache has room for it and a
megabyte to spare, for the effects that come and go (blocks no draw has
asked for in a second, or free pages; one a frame, none within two seconds
of a load that found no room), and is loaded at its size when it is next
loaded. Only a 2D swizzled or compressed bitmap with mipmaps, in a Halo 3
level made by this engine: a Halo 1 game's are as before.
HALO_TEXTURE_LOWER_LOG=1 says each one, and each bitmap that found no room
at all */
enum
{
	TEXTURE_CACHE_LOWERED_SMALLEST_SIDE = 64,
	TEXTURE_CACHE_LOWERED_QUIET_TICKS = 60,
	TEXTURE_CACHE_LOWERED_IDLE_TICKS = 30,
	TEXTURE_CACHE_LOWERED_SPARE_PAGES = 64,
	TEXTURE_CACHE_LOWERED_MOST_A_FRAME = 32,
};

static boolean texture_cache_lowering_active(
	void)
{
	extern boolean halo3_mode_active(void);
	extern boolean h3_level_direct_loaded(void);

	return halo3_mode_active() && h3_level_direct_loaded() && !mcc_cache_tags_loaded();
}

/* (the bitmap's slot of the levels it is lowered by; NULL when the table
is full) */
static short *texture_cache_bitmap_lowered_slot(
	struct bitmap_data *bitmap,
	boolean add)
{
	unsigned long key = ((unsigned long)(__SIZE_TYPE__)bitmap >> 2) * 2654435761UL;
	long slot = (long)((key >> 8) & (TEXTURE_CACHE_LOWERED_SLOTS - 1));
	long tries;

	for (tries = 0; tries < TEXTURE_CACHE_LOWERED_SLOTS; tries++, slot = (slot + 1) & (TEXTURE_CACHE_LOWERED_SLOTS - 1))
	{
		if (texture_cache_lowering.levels[slot].bitmap == bitmap)
			return &texture_cache_lowering.levels[slot].levels;
		if (!texture_cache_lowering.levels[slot].bitmap)
		{
			if (!add)
				return NULL;
			texture_cache_lowering.levels[slot].bitmap = bitmap;
			texture_cache_lowering.levels[slot].levels = 0;
			return &texture_cache_lowering.levels[slot].levels;
		}
	}

	return NULL;
}

/* (how many levels down the bitmap's pixels in the cache start: its
hardware format's width against its own) */
static short texture_cache_texture_lowered_levels(
	struct bitmap_data *bitmap,
	struct xbox_texture_cache_texture *texture)
{
	short levels;

	if (TEST_FLAG(bitmap->flags, _bitmap_linear_bit) || bitmap->type != _bitmap_type_2d)
		return 0;
	levels = floor_log2(bitmap->width) -
		(short)((texture->hardware_format.Format & D3DFORMAT_USIZE_MASK) >> D3DFORMAT_USIZE_SHIFT);

	return levels > 0 ? levels : 0;
}

/* (the bitmap as its level levels down would be: its sizes, its levels
from there) */
static void texture_cache_bitmap_lowered(
	struct bitmap_data *bitmap,
	short levels,
	struct bitmap_data *lowered)
{
	*lowered = *bitmap;
	lowered->width = bitmap->width >> levels;
	lowered->height = bitmap->height >> levels;
	lowered->mipmap_count = bitmap->mipmap_count - levels;
}

/* (the most levels down the bitmap may be loaded from: 0, none) */
static short texture_cache_bitmap_lowest_level(
	struct bitmap_data *bitmap)
{
	short levels = 0;
	short top;

	if (bitmap->type != _bitmap_type_2d || bitmap->depth != 1 ||
		TEST_FLAG(bitmap->flags, _bitmap_linear_bit) ||
		!TEST_FLAG(bitmap->flags, _bitmap_has_power_of_two_dimensions_bit))
	{
		return 0;
	}
	top = rasterizer_xbox_bitmap_get_max_mipmap_count(bitmap);
	while (levels < top &&
		MAX(bitmap->width, bitmap->height) >> (levels + 1) >= TEXTURE_CACHE_LOWERED_SMALLEST_SIDE &&
		MIN(bitmap->width, bitmap->height) >> (levels + 1) >= 4)
	{
		levels++;
	}

	return levels;
}

/* (where the level levels down starts in the bitmap's pixels: the levels
above it, each the whole of its blocks - at least 4 texels a side here) */
static long texture_cache_bitmap_level_offset(
	struct bitmap_data *bitmap,
	short levels)
{
	long offset = 0;
	short level;

	for (level = 0; level < levels; level++)
		offset += bitmap_mipmap_get_pixel_data_size(bitmap, level);

	return offset;
}

/* (the bytes of the bitmap's block from levels down) */
static long texture_cache_bitmap_lowered_size(
	struct bitmap_data *bitmap,
	short levels)
{
	struct bitmap_data lowered;

	if (!levels)
		return MAX(rasterizer_xbox_bitmap_get_pixel_data_size(bitmap), bitmap->pixels_size);
	texture_cache_bitmap_lowered(bitmap, levels, &lowered);

	return MAX(rasterizer_xbox_bitmap_get_pixel_data_size(&lowered),
		bitmap->pixels_size - texture_cache_bitmap_level_offset(bitmap, levels));
}

/* (a block for the bitmap from the fewest levels down that fit, from
first; NONE if none does; *levels its levels down) */
static long texture_cache_lowered_block_new(
	struct bitmap_data *bitmap,
	short first,
	short *levels)
{
	short lowest = texture_cache_bitmap_lowest_level(bitmap);
	short level;

	for (level = first; level <= lowest; level++)
	{
		long block_index;

		if (texture_cache_bitmap_level_offset(bitmap, level) >= bitmap->pixels_size)
			break;
		block_index = lruv_block_new(xbox_texture_cache_globals.cache, texture_cache_bitmap_lowered_size(bitmap, level));
		if (block_index != NONE)
		{
			*levels = level;
			return block_index;
		}
	}

	return NONE;
}

/* (the lowered bitmap's hardware format and read, in its new block) */
static void texture_cache_lowered_load(
	struct bitmap_data *bitmap,
	struct xbox_texture_cache_texture *texture,
	short levels,
	byte *base_address,
	boolean block)
{
	void platform_log(char const *format, ...);
	struct bitmap_data lowered;
	long offset = texture_cache_bitmap_level_offset(bitmap, levels);
	unsigned long common;
	unsigned long format;

	/* (the bitmap's own kind and the port's marks on it, the sizes and
	levels the lowered one's) */
	texture_cache_initialize_hardware_format(bitmap, &texture->hardware_format);
	common = texture->hardware_format.Common;
	format = texture->hardware_format.Format & D3DFORMAT_FORMAT_MASK;
	texture_cache_bitmap_lowered(bitmap, levels, &lowered);
	texture_cache_initialize_hardware_format(&lowered, &texture->hardware_format);
	texture->hardware_format.Common = common;
	texture->hardware_format.Format = (texture->hardware_format.Format & ~D3DFORMAT_FORMAT_MASK) | format;
	HALO_PERF_COUNT(_halo_perf_texture_loads, 1);
	texture->read_request_handle = cache_file_read(
		bitmap->tag_index,
		bitmap->pixels_offset + offset,
		bitmap->pixels_size - offset,
		base_address,
		&texture->loaded,
		block);
	texture_cache_lowering.any = TRUE;
	texture_cache_lowering.lowered++;
	if (texture_cache_lowering.log)
	{
		platform_log("texture cache: %s %dx%d loaded %d level%s down, %dx%d (%ld KB, not %ld) (frame %ld)",
			tag_get_name(bitmap->tag_index), bitmap->width, bitmap->height, levels, levels == 1 ? "" : "s",
			lowered.width, lowered.height, (bitmap->pixels_size - offset) / 1024, bitmap->pixels_size / 1024,
			xbox_texture_cache_globals.cache->tick);
	}
}

/* (a load that found no room at its size: what the frame wanted, each
bitmap once - for one lowered, the pages of its next level up, room made
for it only by letting go of a bitmap larger than that; for one that found
no room at all, the stand-in drawn, the pages of its lowest level, room made
by any) */
static void texture_cache_lowering_short(
	struct bitmap_data *bitmap,
	short levels)
{
	void platform_log(char const *format, ...);
	unsigned long key = ((unsigned long)(__SIZE_TYPE__)bitmap >> 2) * 2654435761UL;
	long slot = (long)((key >> 8) & (TEXTURE_CACHE_SHORT_SLOTS - 1));
	long tries;
	short lowest = texture_cache_bitmap_lowest_level(bitmap);
	long above;
	long wanted;

	texture_cache_lowering.any = TRUE;
	if (levels == NONE)
	{
		texture_cache_lowering.no_room++;
		above = 0;
		wanted = texture_cache_bitmap_lowered_size(bitmap, lowest);
	}
	else
	{
		above = texture_cache_bitmap_lowered_size(bitmap, levels - 1);
		wanted = above - texture_cache_bitmap_lowered_size(bitmap, levels);
	}
	for (tries = 0; tries < TEXTURE_CACHE_SHORT_SLOTS; tries++, slot = (slot + 1) & (TEXTURE_CACHE_SHORT_SLOTS - 1))
	{
		if (texture_cache_lowering.short_bitmaps[slot] == bitmap)
			return;
		if (!texture_cache_lowering.short_bitmaps[slot])
			break;
	}
	if (tries == TEXTURE_CACHE_SHORT_SLOTS)
		return;
	texture_cache_lowering.short_bitmaps[slot] = bitmap;
	texture_cache_lowering.shorts[texture_cache_lowering.short_count].above_pages =
		(above + XBOX_TEXTURE_CACHE_PAGE_SIZE - 1) >> XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS;
	texture_cache_lowering.shorts[texture_cache_lowering.short_count].wanted_pages =
		(wanted + XBOX_TEXTURE_CACHE_PAGE_SIZE - 1) >> XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS;
	texture_cache_lowering.short_count++;
	if (levels == NONE && texture_cache_lowering.log && texture_cache_lowering.logged_short < 400)
	{
		texture_cache_lowering.logged_short++;
		platform_log("texture cache: %s %dx%d (%ld KB, %d level%s down at most) found no room (frame %ld)", tag_get_name(bitmap->tag_index),
			bitmap->width, bitmap->height, wanted / 1024, lowest, lowest == 1 ? "" : "s", xbox_texture_cache_globals.cache->tick);
	}
}

/* (the frame's start, after a frame whose loads found no room: the largest
bitmaps in the cache that may go a level lower let go, to load again from
there, while the frame's wants that a bitmap that large may serve are not
met - a lowered bitmap's next level only by a bitmap larger than it) */
static void texture_cache_lowering_make_room(
	void)
{
	void platform_log(char const *format, ...);
	long count = 0;
	long k;
	long smallest_above = 0;

	/* (with lowered bitmaps' wants, a megabyte to spare as well, served as
	theirs are: the room a lowered bitmap goes up a level in, below) */
	for (k = 0; k < texture_cache_lowering.short_count; k++)
	{
		long above = texture_cache_lowering.shorts[k].above_pages;

		if (above && (!smallest_above || above < smallest_above))
			smallest_above = above;
	}
	if (smallest_above && texture_cache_lowering.short_count < TEXTURE_CACHE_SHORT_SLOTS)
	{
		texture_cache_lowering.shorts[texture_cache_lowering.short_count].above_pages = smallest_above;
		texture_cache_lowering.shorts[texture_cache_lowering.short_count].wanted_pages = TEXTURE_CACHE_LOWERED_SPARE_PAGES;
		texture_cache_lowering.short_count++;
	}
	while (count < TEXTURE_CACHE_LOWERED_MOST_A_FRAME)
	{
		struct data_iterator iterator;
		struct xbox_texture_cache_texture *texture;
		long best_index = NONE;
		long best_pages = 0;
		short best_levels = 0;
		long freed;
		long wanted = 0;

		data_iterator_new(&iterator, xbox_texture_cache_globals.textures);
		while ((texture = data_iterator_next(&iterator)) != NULL)
		{
			struct lruv_cache_block *block;
			short levels;

			if (!texture->loaded || !texture->bitmap || texture_cache_locked_block_proc(iterator.datum_index))
				continue;
			levels = texture_cache_texture_lowered_levels(texture->bitmap, texture);
			if (levels >= texture_cache_bitmap_lowest_level(texture->bitmap))
				continue;
			block = datum_get(xbox_texture_cache_globals.cache->blocks, iterator.datum_index);
			if (block->page_count > best_pages)
			{
				best_index = iterator.datum_index;
				best_pages = block->page_count;
				best_levels = levels;
			}
		}
		if (best_index == NONE)
			break;
		for (k = 0; k < texture_cache_lowering.short_count; k++)
		{
			if (texture_cache_lowering.shorts[k].above_pages < best_pages)
				wanted += texture_cache_lowering.shorts[k].wanted_pages;
		}
		if (wanted <= 0)
			break;
		texture = datum_get(xbox_texture_cache_globals.textures, best_index);
		{
			struct bitmap_data *bitmap = texture->bitmap;
			short *slot = texture_cache_bitmap_lowered_slot(bitmap, TRUE);

			if (!slot)
				break;
			*slot = best_levels + 1;
			if (texture_cache_lowering.log)
			{
				platform_log("texture cache: %s %dx%d let go to load %d level%s down: room for the frame's loads (frame %ld)",
					tag_get_name(bitmap->tag_index), bitmap->width, bitmap->height, *slot, *slot == 1 ? "" : "s",
					xbox_texture_cache_globals.cache->tick);
			}
			lruv_block_delete(xbox_texture_cache_globals.cache, best_index);
		}
		/* (a level down: a quarter of the pages, the rest to the wants it may
		serve) */
		freed = best_pages - best_pages / 4;
		for (k = 0; k < texture_cache_lowering.short_count && freed > 0; k++)
		{
			if (texture_cache_lowering.shorts[k].above_pages < best_pages && texture_cache_lowering.shorts[k].wanted_pages > 0)
			{
				long served = MIN(freed, texture_cache_lowering.shorts[k].wanted_pages);

				texture_cache_lowering.shorts[k].wanted_pages -= served;
				freed -= served;
			}
		}
		count++;
		texture_cache_lowering.lowered_by_room++;
	}
}

/* (the most pages in a row the cache could give without letting go of a
block asked for in the last second, nor of one the GPU still reads; *total
all such pages) */
static long texture_cache_idle_run_pages(
	long *total)
{
	struct lruv_cache *cache = xbox_texture_cache_globals.cache;
	long block_index = cache->first_block_index;
	long page_index = 0;
	long run = 0;
	long most = 0;

	*total = 0;
	while (page_index < cache->page_count)
	{
		struct lruv_cache_block *block = block_index != NONE ?
			(struct lruv_cache_block *)datum_get(cache->blocks, block_index) : NULL;
		long free_pages = (block ? block->first_page_index : cache->page_count) - page_index;

		run += free_pages;
		*total += free_pages;
		most = MAX(most, run);
		if (!block)
			break;
		if ((unsigned long)(block->last_used_tick + TEXTURE_CACHE_LOWERED_IDLE_TICKS) < (unsigned long)cache->tick &&
			!texture_cache_locked_block_proc(block_index))
		{
			run += block->page_count;
			*total += block->page_count;
			most = MAX(most, run);
		}
		else
			run = 0;
		page_index = block->first_page_index + block->page_count;
		block_index = block->next_block_index;
	}

	return most;
}

/* (whether the lowered bitmap goes a level up now: its block let go, the
bitmap then loaded from there, or at its size, below) */
static boolean texture_cache_lowered_raise_ready(
	struct bitmap_data *bitmap)
{
	void platform_log(char const *format, ...);
	struct lruv_cache *cache = xbox_texture_cache_globals.cache;
	struct xbox_texture_cache_texture *texture = datum_get(
		xbox_texture_cache_globals.textures,
		bitmap->cache_block_index);
	short *slot;
	short levels;

	if (!texture->loaded || cache->tick == texture_cache_lowering.raise_tick ||
		cache->tick - texture_cache_lowering.short_tick <= TEXTURE_CACHE_LOWERED_QUIET_TICKS)
	{
		return FALSE;
	}
	levels = texture_cache_texture_lowered_levels(bitmap, texture);
	if (!levels || texture_cache_locked_block_proc(bitmap->cache_block_index))
		return FALSE;
	if (texture_cache_lowering.run_tick != cache->tick)
	{
		texture_cache_lowering.run_tick = cache->tick;
		texture_cache_lowering.run_pages = texture_cache_idle_run_pages(&texture_cache_lowering.idle_pages);
	}
	{
		long pages = (texture_cache_bitmap_lowered_size(bitmap, levels - 1) + XBOX_TEXTURE_CACHE_PAGE_SIZE - 1) >>
			XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS;

		if (pages > texture_cache_lowering.run_pages ||
			pages + TEXTURE_CACHE_LOWERED_SPARE_PAGES > texture_cache_lowering.idle_pages)
		{
			return FALSE;
		}
	}
	slot = texture_cache_bitmap_lowered_slot(bitmap, levels > 1);
	if (slot)
		*slot = levels - 1;
	else if (levels > 1)
		return FALSE;
	texture_cache_lowering.raise_tick = cache->tick;
	texture_cache_lowering.run_tick = 0;
	texture_cache_lowering.raised++;
	if (texture_cache_lowering.log)
	{
		if (levels == 1)
			platform_log("texture cache: %s back to %dx%d from 1 level down (frame %ld)", tag_get_name(bitmap->tag_index),
				bitmap->width, bitmap->height, cache->tick);
		else
			platform_log("texture cache: %s %dx%d up to %d level%s down from %d (frame %ld)", tag_get_name(bitmap->tag_index),
				bitmap->width, bitmap->height, levels - 1, levels - 1 == 1 ? "" : "s", levels, cache->tick);
	}

	return TRUE;
}

/* (each frame of a Halo 3 level: room made for the last frame's loads that
found none; every 300 frames, how many bitmaps are lowered now, by how many
levels in all, and the level's counts) */
static void texture_cache_lowering_frame(
	void)
{
	void platform_log(char const *format, ...);
	struct data_iterator iterator;
	struct xbox_texture_cache_texture *texture;
	long now = 0;
	long levels = 0;

	if (!texture_cache_lowering.any || !texture_cache_lowering_active())
		return;
	if (texture_cache_lowering.short_count)
	{
		texture_cache_lowering_make_room();
		texture_cache_lowering.short_count = 0;
		memset(texture_cache_lowering.short_bitmaps, 0, sizeof(texture_cache_lowering.short_bitmaps));
	}
	if (xbox_texture_cache_globals.cache->tick % 300)
		return;
	data_iterator_new(&iterator, xbox_texture_cache_globals.textures);
	while ((texture = data_iterator_next(&iterator)) != NULL)
	{
		short lowered = texture->bitmap ? texture_cache_texture_lowered_levels(texture->bitmap, texture) : 0;

		if (lowered)
		{
			now++;
			levels += lowered;
		}
	}
	platform_log("texture cache: %ld bitmaps lowered now (%ld levels in all); this level: %ld loads lowered, %ld let go to be, "
		"%ld raised a level, %ld draws with no room (the stand-in)", now, levels, texture_cache_lowering.lowered,
		texture_cache_lowering.lowered_by_room, texture_cache_lowering.raised, texture_cache_lowering.no_room);
}
#endif

static boolean texture_cache_start_loading_bitmap(
	struct bitmap_data *bitmap,
	boolean block)
{
	long cache_block_index;
	byte *base_address;
	long size;
#ifdef HALO_HALO2
	short lowered_levels;
	short first_level;
#endif

	/* port: only a bitmap the hardware format and the cache can hold (a
	map's fields) */
	if (!texture_cache_bitmap_valid(bitmap))
	{
		return FALSE;
	}
	size = rasterizer_xbox_bitmap_get_pixel_data_size(bitmap);

	size = MAX(size, bitmap->pixels_size);
#ifdef HALO_HALO2
	/* port: a Halo 3 level's bitmap let go to make room loads from the level
	it was let go for (texture_cache_lowering_make_room); one with no room at
	its size, from a level of its mipmaps further down
	(texture_cache_lowered_block_new) */
	lowered_levels = 0;
	first_level = 0;
	if (texture_cache_lowering.any && texture_cache_lowering_active())
	{
		short *slot = texture_cache_bitmap_lowered_slot(bitmap, FALSE);

		if (slot)
		{
			first_level = *slot;
			*slot = 0;
		}
	}
	cache_block_index = first_level ? NONE : lruv_block_new(
		xbox_texture_cache_globals.cache,
		size);
	if (cache_block_index == NONE && texture_cache_lowering_active())
	{
		cache_block_index = texture_cache_lowered_block_new(bitmap, first_level ? first_level : 1, &lowered_levels);
		if (!first_level || cache_block_index == NONE || lowered_levels != first_level)
			texture_cache_lowering.short_tick = xbox_texture_cache_globals.cache->tick;
		if (cache_block_index == NONE && block)
			texture_cache_lowering_short(bitmap, NONE);
		else if (cache_block_index != NONE && !first_level)
			texture_cache_lowering_short(bitmap, lowered_levels);
	}
#else
	cache_block_index = lruv_block_new(
		xbox_texture_cache_globals.cache,
		size);
#endif
	if (cache_block_index != NONE)
	{
		long new_texture_index;
		struct xbox_texture_cache_texture *texture;

		base_address = xbox_texture_cache_globals.base_address +
#ifdef HALO_64BIT
			lruv_block_get_address(
#else
			(unsigned long)lruv_block_get_address(
#endif
				xbox_texture_cache_globals.cache,
				cache_block_index);
		new_texture_index = datum_new_at_index(
			xbox_texture_cache_globals.textures,
			cache_block_index);
		texture = datum_get(
			xbox_texture_cache_globals.textures,
			cache_block_index);
		match_assert(
			"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
			431,
			new_texture_index==cache_block_index);
		bitmap->cache_block_index = cache_block_index;
		bitmap->base_address = xbox_address(base_address);
		texture->bitmap = bitmap;
#ifdef HALO_HALO2
		/* port: (above; only a Halo 3 level's are lowered) */
		if (lowered_levels)
		{
			texture_cache_lowered_load(bitmap, texture, lowered_levels, base_address, block);
			return TRUE;
		}
#endif
		texture_cache_initialize_hardware_format(bitmap, &texture->hardware_format);
		HALO_PERF_COUNT(_halo_perf_texture_loads, 1);
		texture->read_request_handle = cache_file_read(
			bitmap->tag_index,
			bitmap->pixels_offset,
			bitmap->pixels_size,
			base_address,
			&texture->loaded,
			block);

		return TRUE;
	}

	return FALSE;
}

#ifndef HALO_CONSOLE_NO_DEBUG_TOOLS
void texture_cache_debug_render(
	void)
{
	if (texture_cache_debug_options.graph)
	{
		byte page_usage[XBOX_TEXTURE_CACHE_ARRAY_PAGE_COUNT];
		real_point3d world_positions[2];
		real_point2d screen_positions[2];
		real_point3d *world_position;
		real_point2d *screen_position;
		real_argb_color const *colors[4];
		short window_width;
		real distance;
		real scale;
		short x_offset;
		short y_offset;
		real_vector3d world_vector;
		long page_index;
		long state_index;
		long point_index;

		window_width = render.camera.window_bounds.x1 -
			render.camera.window_bounds.x0;
		colors[0] = global_real_argb_red;
		colors[1] = global_real_argb_green;
		colors[2] = global_real_argb_blue;
		colors[3] = NULL;
		lruv_cache_get_page_usage(xbox_texture_cache_globals.cache, page_usage);

		for (page_index = 0; page_index < XBOX_TEXTURE_CACHE_PAGE_COUNT; page_index++)
		{
			x_offset = render.camera.window_bounds.x0 -
				render.camera.viewport_bounds.x0;
			y_offset = (render.camera.window_bounds.y0 -
				render.camera.viewport_bounds.y0) * 4;

			for (state_index = 0; state_index < 3; state_index++)
			{
				if (page_usage[page_index] & FLAG(state_index))
				{
					screen_positions[0].x = (real)(x_offset + page_index % window_width);
					screen_positions[0].y = (real)(y_offset +
						(state_index + (page_index / window_width) * 4) * 10);
					screen_positions[1].x = (real)(x_offset + page_index % window_width);
					screen_positions[1].y = (real)(y_offset +
						(state_index + (page_index / window_width) * 4) * 10 + 10);
					distance = render.camera.z_near + 0.001f;

					world_position = world_positions;
					screen_position = screen_positions;
					for (point_index = 2; point_index; point_index--)
					{
						render_inverse_transform_screen_point(
							screen_position,
							world_position,
							&world_vector);
						scale = distance /
							dot_product3d(&render.camera.forward, &world_vector);
						world_position->x += world_vector.i * scale;
						world_position->y += world_vector.j * scale;
						world_position->z += world_vector.k * scale;
						screen_position++;
						world_position++;
					}

					render_debug_line(
						TRUE,
						&world_positions[0],
						&world_positions[1],
						colors[state_index]);
				}
			}
		}
	}

	if (texture_cache_debug_options.list)
	{
		char string[1024];
		struct data_iterator iterator;
		short tab_stops[2];
		rectangle2d bounds;
		struct xbox_texture_cache_texture *texture;
		short bitmap_count = 0;
		long font_index;
		long bitmap_index;

		data_iterator_new(&iterator, xbox_texture_cache_globals.textures);
		while ((texture = data_iterator_next(&iterator)) != NULL)
		{
			struct bitmap_data *bitmap = texture->bitmap;

			if (bitmap->tag_index != NONE)
			{
				texture_cache_debug_bitmaps[bitmap_count++] = bitmap;
			}
		}
		qsort_4byte(
			(long *)texture_cache_debug_bitmaps,
			bitmap_count,
			(boolean (*)(long, long))compare);

		font_index = interface_get_tag_index(_interface_font_terminal);
		tab_stops[0] = rasterizer_globals.reserved04.frame_bounds.x0;
		tab_stops[1] = rasterizer_globals.reserved04.frame_bounds.x0 + 110;
		draw_string_set_tab_stops(tab_stops, 2);
		if (font_index != NONE)
		{
			draw_string_set_font(font_index);
		}

		for (bitmap_index = bitmap_count - 1; bitmap_index >= 0; bitmap_index--)
		{
			char const *touched_string = lruv_block_touched(
				xbox_texture_cache_globals.cache,
				texture_cache_debug_bitmaps[bitmap_index]->cache_block_index) ? "" : "*";

			sprintf(
				string,
				"|t%d|t%s%s",
				rasterizer_xbox_bitmap_get_pixel_data_size(texture_cache_debug_bitmaps[bitmap_index]),
				touched_string,
				tag_get_name(texture_cache_debug_bitmaps[bitmap_index]->tag_index));
			bounds.y0 = (bitmap_count - bitmap_index) * 10 + 35;
			bounds.x0 = 10;
			bounds.y1 = bounds.x1 = SHORT_MAX;
			draw_string_set_color(global_real_argb_yellow);
			rasterizer_draw_string(&bounds, NULL, NULL, 0, string);
		}
	}

	return;
}
#else

/* port: the texture cache listing and graph are developer tools
(halo_xbox_prefix.h) */
void texture_cache_debug_render(
	void)
{
	return;
}
#endif

#ifdef HALO_CONSOLE_TICK_OVERLAP
/* port: the texture cache with a tick beside the render
(port/linux/include/tick_overlap.h). The cache is the render's; the tick
asks it for a bitmap now and then. A request that only asks for a bitmap to
be loaded (a decal's, an object's predicted resources: what it is answered
is not used) waits for the join and is asked then. One whose answer the tick
uses (a lightmap a unit's illumination samples) is asked at once, the cache
held by one thread at a time: the render's calls take the same lock while a
tick runs, and a wait for the loading thread lets it go */
#define TEXTURE_CACHE_TICK_REQUESTS 256
static struct bitmap_data *texture_cache_tick_requests[TEXTURE_CACHE_TICK_REQUESTS];
static long texture_cache_tick_request_count;
static volatile int texture_cache_lock_owner;
static int texture_cache_lock_depth;
#ifdef HALO_CONSOLE_FAST_PATHS
/* port: odd while the tick holds the cache, counting each hold
(texture_cache_bitmap_hardware_format_kept) */
static volatile unsigned long texture_cache_tick_serial;
#endif

static void texture_cache_overlap_lock(
	void)
{
	int self = 1 + halo_epoch_on_mutator();
	unsigned long spins = 0;

	if (__atomic_load_n(&texture_cache_lock_owner, __ATOMIC_ACQUIRE) == self)
	{
		texture_cache_lock_depth++;
		return;
	}
	for (;;)
	{
		int expected = 0;

		if (!__atomic_load_n(&texture_cache_lock_owner, __ATOMIC_RELAXED) &&
			__atomic_compare_exchange_n(&texture_cache_lock_owner, &expected, self, FALSE, __ATOMIC_ACQUIRE,
				__ATOMIC_RELAXED))
		{
			break;
		}
		if (++spins > 64)
			SwitchToThread();
	}
	texture_cache_lock_depth = 1;
#ifdef HALO_CONSOLE_FAST_PATHS
	/* (the tick holds the cache: odd until it lets go; the render's kept
	entries are not taken meanwhile, nor across it) */
	if (self == 2)
		__atomic_store_n(&texture_cache_tick_serial, texture_cache_tick_serial + 1, __ATOMIC_SEQ_CST);
#endif
}

static void texture_cache_overlap_unlock(
	void)
{
	if (--texture_cache_lock_depth == 0)
	{
#ifdef HALO_CONSOLE_FAST_PATHS
		if (halo_epoch_on_mutator())
			__atomic_store_n(&texture_cache_tick_serial, texture_cache_tick_serial + 1, __ATOMIC_RELEASE);
#endif
		__atomic_store_n(&texture_cache_lock_owner, 0, __ATOMIC_RELEASE);
	}
}

/* (around a wait for the loading thread: the lock let go, then taken back) */
static int texture_cache_overlap_suspend(
	void)
{
	int depth = texture_cache_lock_depth;

	if (__atomic_load_n(&texture_cache_lock_owner, __ATOMIC_ACQUIRE) != 1 + halo_epoch_on_mutator())
		return 0;
	texture_cache_lock_depth = 0;
#ifdef HALO_CONSOLE_FAST_PATHS
	/* (let go: even again, and odd again at the resume's lock) */
	if (halo_epoch_on_mutator())
		__atomic_store_n(&texture_cache_tick_serial, texture_cache_tick_serial + 1, __ATOMIC_RELEASE);
#endif
	__atomic_store_n(&texture_cache_lock_owner, 0, __ATOMIC_RELEASE);
	return depth;
}

static void texture_cache_overlap_resume(
	int depth)
{
	if (!depth)
		return;
	texture_cache_overlap_lock();
	texture_cache_lock_depth = depth;
}

void texture_cache_port_overlap_requests(
	void)
{
	long index;
	long count = texture_cache_tick_request_count;

	texture_cache_tick_request_count = 0;
	for (index = 0; index < count; index++)
		_texture_cache_bitmap_get_hardware_format(texture_cache_tick_requests[index], FALSE, TRUE);
}

static void *texture_cache_bitmap_get_hardware_format_held(
	struct bitmap_data *bitmap,
	boolean block,
	boolean load);

void *_texture_cache_bitmap_get_hardware_format(
	struct bitmap_data *bitmap,
	boolean block,
	boolean load)
{
	void *hardware_format;

	if (!halo_epoch_active)
		return texture_cache_bitmap_get_hardware_format_held(bitmap, block, load);
	if (halo_epoch_on_mutator() && load && !block)
	{
		long index;

		for (index = 0; index < texture_cache_tick_request_count; index++)
		{
			if (texture_cache_tick_requests[index] == bitmap)
				return NULL;
		}
		if (texture_cache_tick_request_count < TEXTURE_CACHE_TICK_REQUESTS)
			texture_cache_tick_requests[texture_cache_tick_request_count++] = bitmap;
		return NULL;
	}
	texture_cache_overlap_lock();
	hardware_format = texture_cache_bitmap_get_hardware_format_held(bitmap, block, load);
	texture_cache_overlap_unlock();
	return hardware_format;
}

static void *texture_cache_bitmap_get_hardware_format_held(
#else
void *_texture_cache_bitmap_get_hardware_format(
#endif
	struct bitmap_data *bitmap,
	boolean block,
	boolean load)
{
	void *hardware_format = NULL;

	/* MCC owns immutable pixels and independent hardware headers. */
	if (mcc_cache_tags_loaded())
	{
		hardware_format = mcc_texture_cache_get(bitmap, load);
		if (hardware_format || mcc_cache_bitmap_valid(bitmap))
			return hardware_format;
	}

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		210,
		load || !block);
	if (TEST_FLAG(bitmap->flags, _bitmap_cached_bit))
	{
		/* port: a cache block that isn't this bitmap's (a map's stale index)
		is none */
		if (bitmap->cache_block_index != NONE)
		{
			struct xbox_texture_cache_texture *cached_texture = datum_try_and_get(
				xbox_texture_cache_globals.textures,
				bitmap->cache_block_index);

			if (!cached_texture || cached_texture->bitmap != bitmap)
			{
				bitmap->cache_block_index = NONE;
			}
		}
#ifdef HALO_HALO2
		/* port: a Halo 3 level's lowered bitmap with room again for its size:
		its block let go, the bitmap loaded at its size below
		(texture_cache_lowered_raise_ready) */
		if (texture_cache_lowering.any && load && bitmap->cache_block_index != NONE && texture_cache_lowering_active() &&
			texture_cache_lowered_raise_ready(bitmap))
		{
			lruv_block_delete(
				xbox_texture_cache_globals.cache,
				bitmap->cache_block_index);
		}
#endif
		if (bitmap->cache_block_index == NONE && load)
		{
			texture_cache_start_loading_bitmap(bitmap, block);
		}
		if (bitmap->cache_block_index != NONE)
		{
			struct xbox_texture_cache_texture *texture = datum_get(
				xbox_texture_cache_globals.textures,
				bitmap->cache_block_index);
			/* (port: console.perf_log's texture wait) */
			boolean texture_was_loading = FALSE;

			lruv_block_touch(
				xbox_texture_cache_globals.cache,
				bitmap->cache_block_index);
			if (block && !texture->loaded)
			{
				texture_was_loading = TRUE;
				if (debug_texture_cache)
				{
					console_warning(
						"%s",
						tag_get_name(bitmap->tag_index));
				}
				cache_file_promote_read(texture->read_request_handle);
				HALO_PERF_BEGIN(_halo_perf_texture_wait);
			}
			do
			{
				if (texture->loaded)
				{
					/* (port: the cache thread's data, after its flag) */
					CACHE_FILE_READ_SEEN();
					if (!texture->used)
					{
#ifdef HALO_XBOX_CONSOLE
						if (texture_cache_bitmap_rows_packed(bitmap))
						{
							texture_cache_bitmap_spread_rows(bitmap);
						}
#endif
#if defined(HALO_CUSTOM_EDITION) && defined(HALO_CONSOLE_CE_BITMAPS)
						/* port: a Custom Edition map's pixels made the console's, which
						the desktop builds' renderer does as it draws them (the
						console's hook: port/xbox/game/xbox_ce.c on the Xbox) */
						{
							extern boolean cache_file_tags_are_ce(void);
							extern void platform_ce_bitmap_loaded(struct bitmap_data *bitmap);

							if (cache_file_tags_are_ce())
								platform_ce_bitmap_loaded(bitmap);
						}
#endif
#ifdef HALO_DEVELOPER_FLAMES
						/* port: a developer flame's copy of the map's flame sprite,
						its pixels made blue as they load (developer_flames.c) */
						{
							extern void developer_flames_bitmap_loaded(struct bitmap_data *bitmap);

							developer_flames_bitmap_loaded(bitmap);
						}
#endif
						texture->used = TRUE;
					}
					hardware_format = &texture->hardware_format;
				}
				else
				{
					if (system_milliseconds() - sound_render_time() > 132)
					{
						sound_idle();
					}
#ifdef HALO_XBOX_CONSOLE
					{
						extern char const *volatile xbox_main_stage;
						static char waiting[160];

						sprintf(waiting, "texture cache: waiting for %.120s", tag_get_name(bitmap->tag_index));
						xbox_main_stage = waiting;
					}
#endif
#ifdef HALO_CONSOLE_TICK_OVERLAP
					{
						/* port: (the cache let go while the loading thread
						works: the render may need it meanwhile) */
						int lock_depth = texture_cache_overlap_suspend();

						SwitchToThread();
						texture_cache_overlap_resume(lock_depth);
					}
#else
					SwitchToThread();
#endif
				}
			}
			while (!hardware_format && block);
			if (texture_was_loading)
				HALO_PERF_END(_halo_perf_texture_wait);
		}
	}
	else
	{
		hardware_format = xbox_pointer(bitmap->hardware_format);
	}

	if (block && !hardware_format)
	{
		if (system_milliseconds() - texture_cache_last_failure_time > 10000)
		{
			/* (port: chatter, shown as config.toml's game.console_log says) */
			if (terminal_shows(_terminal_message_chatter))
			{
				terminal_printf(
					global_real_argb_purple,
					"!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
			}
			error(
				_error_silent,
				"YOU GOT STABBED!!!! double-click \"GETSTABBED.BAT\" on your PC now!!!");
			/* (port: chatter, shown as config.toml's game.console_log says) */
			if (terminal_shows(_terminal_message_chatter))
			{
				terminal_printf(
					global_real_argb_purple,
					"!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
			}
			lruv_debug_to_file(
				"d:\\stabbed.txt",
				tag_get_name(bitmap->tag_index),
				bitmap->pixels_size,
				xbox_texture_cache_globals.cache,
				scenario_debug_to_file,
				texture_cache_name_block_proc);
			texture_cache_last_failure_time = system_milliseconds();
		}
		hardware_format = rasterizer_get_bitmap_default_hardware_format(bitmap);
		match_assert(
			"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
			295,
			hardware_format);
	}

	return hardware_format;
}

#ifdef HALO_CONSOLE_FAST_PATHS
/* port: CONSOLE_FAST_PATHS_TEXTURE_LOOKUP (console_fast_paths.h): a bitmap's
entry, loaded and used, kept by the render (rasterizer_set_texture_bitmap_data)
for its next asks of the bitmap, in place of
_texture_cache_bitmap_get_hardware_format(bitmap, TRUE, TRUE): the same
hardware format, and the entry's cache block touched as the cache touches it
(its use tick, which orders the evictions). An entry is taken while the
bitmap still has that cache block, the texture and the block keep their
salts (nothing evicted or made again in their place), the cache was not
flushed or let go since, and no tick held the cache since it was looked at
(the tick's holds are counted: a hold during the lookup sends it the long
way). Anything else, and every first ask, is the cache's own way, which
keeps the entry when it finds the bitmap loaded and used */
#define TEXTURE_MEMO_SIZE 2048

struct texture_memo_entry
{
	struct bitmap_data *bitmap;
	long block_index;
	struct xbox_texture_cache_texture *texture;
	struct lruv_cache_block *block;
	short block_identifier;
	unsigned long generation;
};

static struct texture_memo_entry texture_memo[TEXTURE_MEMO_SIZE];
/* (the port's counts: asks, and the ones the kept entry answered) */
unsigned long texture_cache_kept_asks, texture_cache_kept_taken;

static __inline__ struct texture_memo_entry *texture_memo_slot(
	struct bitmap_data const *bitmap)
{
	unsigned long key = (unsigned long)(__SIZE_TYPE__)bitmap;

	key = (key >> 3) * 2654435761UL;
	return &texture_memo[(key >> 16) & (TEXTURE_MEMO_SIZE - 1)];
}

void *texture_cache_bitmap_hardware_format_kept(
	struct bitmap_data *bitmap,
	int verify,
	int *checked_same)
{
	struct texture_memo_entry *entry = texture_memo_slot(bitmap);
	void *hardware_format;
	unsigned long serial;

	*checked_same = -1;
	texture_cache_kept_asks++;
#ifdef HALO_CONSOLE_TICK_OVERLAP
	if (halo_epoch_on_mutator())
		return _texture_cache_bitmap_get_hardware_format(bitmap, TRUE, TRUE);
	serial = __atomic_load_n(&texture_cache_tick_serial, __ATOMIC_ACQUIRE);
#else
	serial = 0;
#endif
	if (entry->bitmap == bitmap && !(serial & 1) && entry->generation == texture_memo_generation &&
		bitmap->cache_block_index == entry->block_index && TEST_FLAG(bitmap->flags, _bitmap_cached_bit) &&
		entry->texture->identifier == (short)(entry->block_index >> 16) && entry->texture->bitmap == bitmap &&
		entry->texture->loaded && entry->texture->used && entry->block->identifier == entry->block_identifier &&
		!mcc_cache_tags_loaded())
	{
		long use_tick = xbox_texture_cache_globals.cache->tick;

		hardware_format = &entry->texture->hardware_format;
		/* (lruv_block_touch) */
		entry->block->last_used_tick = use_tick;
#ifdef HALO_CONSOLE_TICK_OVERLAP
		__atomic_thread_fence(__ATOMIC_SEQ_CST);
		if (__atomic_load_n(&texture_cache_tick_serial, __ATOMIC_ACQUIRE) == serial)
#endif
		{
			texture_cache_kept_taken++;
			if (verify)
			{
				/* (the cache's own way after it: the same answer, the block
				touched at the same tick) */
				void *checked = _texture_cache_bitmap_get_hardware_format(bitmap, TRUE, TRUE);

				*checked_same = checked == hardware_format && entry->block->last_used_tick == use_tick;
			}
			return hardware_format;
		}
	}
	hardware_format = _texture_cache_bitmap_get_hardware_format(bitmap, TRUE, TRUE);
#ifdef HALO_CONSOLE_TICK_OVERLAP
	/* (kept only from a lookup no tick hold came into) */
	if (__atomic_load_n(&texture_cache_tick_serial, __ATOMIC_ACQUIRE) != serial || (serial & 1))
		return hardware_format;
#endif
	if (hardware_format && TEST_FLAG(bitmap->flags, _bitmap_cached_bit) && bitmap->cache_block_index != NONE &&
		!mcc_cache_tags_loaded())
	{
		struct xbox_texture_cache_texture *texture = datum_try_and_get(
			xbox_texture_cache_globals.textures,
			bitmap->cache_block_index);
		struct lruv_cache_block *block = datum_try_and_get(
			xbox_texture_cache_globals.cache->blocks,
			bitmap->cache_block_index);

		if (texture && block && texture->bitmap == bitmap && texture->loaded && texture->used &&
			hardware_format == &texture->hardware_format
#ifdef HALO_HALO2
			/* port: (a Halo 3 level's lowered bitmap is asked the long way,
			which raises it when there is room) */
			&& !(texture_cache_lowering.any && texture_cache_lowering_active() &&
				texture_cache_texture_lowered_levels(bitmap, texture))
#endif
			)
		{
			entry->bitmap = bitmap;
			entry->block_index = bitmap->cache_block_index;
			entry->texture = texture;
			entry->block = block;
			entry->block_identifier = block->identifier;
			entry->generation = texture_memo_generation;
		}
	}
	return hardware_format;
}
#endif
