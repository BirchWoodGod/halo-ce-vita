/*
The call trace's driver for rasterizer_xbox_decals.c: the vertex cache made
(a buffer over the game state's memory), its blocks locked and unlocked
(one lock failing); each of the five layers begun with the decals drawn
another way and turned off, and drawn: the alpha tested layer, the fog hack
on and off, decals through every framebuffer blend function (each changing
the color writes and the pixel shader, and repeated ones not), their
bitmaps changing or not, their colors and intensities; a cluster with no
decals; and the cache disposed.
*/

#include "cseries.h"
#include "memory/data.h"
#include "memory/lruv_cache.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"

void trace(char const *format, ...);
void d3d8_log_begin(void);
void d3d8_log_end(void);
void *d3d8_log_game_memory(unsigned long bytes);
extern int d3d8_log_draw_type;
extern int d3d8_log_fail_lock_at, d3d8_log_lock_count;

struct rasterizer_debug_options rasterizer_debug_options;
struct rasterizer_window_begin_parameters global_window_parameters;
struct rasterizer_frame_statistics_globals rasterizer_frame_statistics;
struct pixel_shader_definition pixel_shader;
struct data_array *global_decal_data;
int halo_perf_log_on;
unsigned long halo_perf_counters[64];

void _rasterizer_decals_initialize(void);
void _rasterizer_decals_dispose(void);
void *_rasterizer_decal_vertices_lock(long cache_index, long cache_size);
void _rasterizer_decal_vertices_unlock(void);
void _rasterizer_decals_begin(short layer);
void _rasterizer_decals_draw(short cluster_index);
void _rasterizer_decals_end(void);

/* (a decal as rasterizer_xbox_decals.c has it) */
struct driver_decal
{
	short identifier;
	unsigned short flags;
	short cluster_index;
	short layer;
	real_point3d position;
	long creation_time;
	byte sequence_index;
	byte unused_was_frames_remaining;
	byte sprite_index;
	byte bitmap_index;
	real lifetime;
	real decay_time;
	pixel32 color;
	byte intensity;
	byte unused;
	short quad_count;
	long definition_index;
	long previous_decal_index;
	long next_decal_index;
};

enum
{
	DRIVER_DECALS = 12,
	DRIVER_DEFINITIONS = 9
};

/* decals 1 to 11, chained in cluster 3 (cluster 4 has none); definitions by
index, each its blend function at 0xc0 and its map at 0xe4 */
static struct driver_decal decals[DRIVER_DECALS];
static unsigned char definitions[DRIVER_DEFINITIONS][0x100];

void *datum_get(struct data_array *data, long index)
{
	(void)data;
	return &decals[index];
}

void *tag_get(unsigned long group_tag, long index)
{
	(void)group_tag;
	return definitions[index];
}

long decal_get_first_decal_index(short cluster_index, short layer)
{
	trace("decal_get_first_decal_index %d %d\n", cluster_index, layer);
	return cluster_index == 3 ? 1 : NONE;
}

void decals_unlock(boolean permanent)
{
	trace("decals_unlock %d\n", permanent);
}

void decal_delete(long decal_index)
{
	trace("decal_delete %ld\n", decal_index);
}

/* the game state's memory and the vertex cache */
void *game_state_gpu_malloc(char const *name, char const *type, long size)
{
	trace("game_state_gpu_malloc %s %ld\n", name, size);
	(void)type;
	return d3d8_log_game_memory((unsigned long)size);
}

static struct lruv_cache *the_cache = (struct lruv_cache *)16;

struct lruv_cache *game_state_lruv_cache_new(char const *name, long page_count, long page_size_bits,
	long maximum_block_count, void (*delete_block_proc)(long), boolean (*locked_block_proc)(long))
{
	trace("game_state_lruv_cache_new %s %ld %ld %ld\n", name, page_count, page_size_bits, maximum_block_count);
	(void)delete_block_proc; (void)locked_block_proc;
	return the_cache;
}

#ifdef HALO_CONSOLE_FEWER_WALKS
void lruv_set_search_window(struct lruv_cache *cache, long blocks)
{
	trace("lruv_set_search_window %ld\n", blocks);
	(void)cache;
}
#endif

void lruv_delete(struct lruv_cache *cache)
{
	trace("lruv_delete\n");
	(void)cache;
}

/* (a block's place in the cache: 96 bytes a decal) */
#ifdef HALO_64BIT
unsigned int lruv_block_get_address(struct lruv_cache *cache, long block_index)
{
	(void)cache;
	return (unsigned int)(block_index * 96);
}
#else
void *lruv_block_get_address(struct lruv_cache *cache, long block_index)
{
	(void)cache;
	return (void *)(block_index * 96);
}
#endif

void rasterizer_profile_begin(short profile)
{
	trace("rasterizer_profile_begin %d\n", profile);
}

void rasterizer_profile_end(short profile)
{
	trace("rasterizer_profile_end %d\n", profile);
}

union point2d *rasterizer_set_texture(short stage, short bitmap_type, short bitmap_usage, long bitmap_definition_index,
	short bitmap_sequence_index)
{
	trace("rasterizer_set_texture %d %d %d %ld %d\n", stage, bitmap_type, bitmap_usage, bitmap_definition_index,
		bitmap_sequence_index);
	return NULL;
}

void rasterizer_set_stencil_mode(long stencil_mode)
{
	trace("rasterizer_set_stencil_mode %ld\n", stencil_mode);
}

void rasterizer_set_vertex_shader_permutation(short vertex_shader_index, short vertex_type, short permutation_index)
{
	trace("rasterizer_set_vertex_shader_permutation %d %d %d\n", vertex_shader_index, vertex_type, permutation_index);
}

void rasterizer_set_framebuffer_blend_function(short framebuffer_blend_function)
{
	trace("rasterizer_set_framebuffer_blend_function %d\n", framebuffer_blend_function);
}

void rasterizer_set_pixel_shader(struct pixel_shader_definition const *definition)
{
	unsigned int const *words = (unsigned int const *)definition;
	unsigned int index;

	trace("rasterizer_set_pixel_shader");
	for (index = 0; index < sizeof(*definition) / 4; index++)
		trace(" %x", words[index]);
	trace("\n");
}

static void decal(long index, long definition, byte bitmap, pixel32 color, byte intensity, short quads)
{
	struct driver_decal *decal = &decals[index];

	decal->definition_index = definition;
	decal->bitmap_index = bitmap;
	decal->color = color;
	decal->intensity = intensity;
	decal->quad_count = quads;
	decal->next_decal_index = index + 1 < DRIVER_DECALS ? index + 1 : NONE;
}

static void layer(char const *what, short layer)
{
	trace("== %s\n", what);
	_rasterizer_decals_begin(layer);
	_rasterizer_decals_draw(3);
	_rasterizer_decals_draw(4);
	_rasterizer_decals_end();
}

int main(void)
{
	static short const blends[DRIVER_DEFINITIONS] = { 0, 1, 2, 3, 4, 5, 6, 7, 1 };
	short index;
	void *vertices;

	d3d8_log_begin();
	/* (every draw's vertex type, for the layout check) */
	d3d8_log_draw_type = _rasterizer_vertex_type_decal;
	for (index = 0; index < DRIVER_DEFINITIONS; index++)
	{
		*(short *)(definitions[index] + 0xc0) = blends[index];
		*(long *)(definitions[index] + 0xe4) = 200 + index / 2;
	}
	/* every blend function, then the multiply again from another
	definition, a repeat of it, and the alpha blend */
	decal(1, 0, 0, 0xff804020u, 255, 1);
	decal(2, 1, 0, 0x80102030u, 128, 2);
	decal(3, 2, 1, 0x00ffffffu, 0, 3);
	decal(4, 3, 1, 0xc0c0c0c0u, 64, 1);
	decal(5, 4, 2, 0x40506070u, 200, 4);
	decal(6, 5, 2, 0xffffffffu, 255, 1);
	decal(7, 6, 3, 0x01020304u, 1, 2);
	decal(8, 7, 3, 0x7f7f7f7fu, 127, 1);
	decal(9, 8, 4, 0x11223344u, 99, 1);
	decal(10, 8, 4, 0x55667788u, 33, 0);
	decal(11, 0, 5, 0x99aabbccu, 250, 6);

	trace("== initialize\n");
	_rasterizer_decals_initialize();

	trace("== a block locked and unlocked\n");
	rasterizer_globals.current_lock_operation = 0;
	vertices = _rasterizer_decal_vertices_lock(5, 192);
	trace("locked %d\n", vertices != NULL);
	_rasterizer_decal_vertices_unlock();
	trace("== a block's lock failing\n");
	d3d8_log_fail_lock_at = d3d8_log_lock_count;
	vertices = _rasterizer_decal_vertices_lock(7, 96);
	trace("locked %d\n", vertices != NULL);
	d3d8_log_fail_lock_at = -1;

	rasterizer_debug_options.draw_environment_decals = TRUE;
	rasterizer_debug_options.drawing_mode = 1;
	layer("drawn another way", 0);
	rasterizer_debug_options.drawing_mode = 0;
	rasterizer_debug_options.draw_environment_decals = FALSE;
	layer("decals off", 0);
	rasterizer_debug_options.draw_environment_decals = TRUE;
	rasterizer_debug_options.zbias = 3;
	rasterizer_debug_options.statistics_mode = 2;
	layer("primary", 0);
	rasterizer_debug_options.statistics_mode = 0;
	rasterizer_debug_options.zbias = 0;
	layer("secondary", 1);
	rasterizer_debug_options.filthy_decal_fog_hack_enabled = TRUE;
	global_window_parameters.fog.atmospheric_maximum_density = 1.0f;
	layer("light, the fog hack", 2);
	global_window_parameters.fog.atmospheric_maximum_density = 0.5f;
	layer("light, the fog hack on but thin fog", 2);
	rasterizer_debug_options.filthy_decal_fog_hack_enabled = FALSE;
	layer("alpha tested", 3);
	layer("water", 4);

	trace("== dispose\n");
	_rasterizer_decals_dispose();
	d3d8_log_end();
	return 0;
}
