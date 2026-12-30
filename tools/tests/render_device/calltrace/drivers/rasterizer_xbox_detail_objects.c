/*
The call trace's driver for rasterizer_xbox_detail_objects.c: the vertex
ring made, its make failing; detail objects begun turned off and in split
screen; the vertices rebuilt with the lock failing, with a BSP that has no
detail object data, and in full: three layers, a cell past the BSP's
objects, a collection with no types and one with more than the draw holds;
each layer drawn (a collection type of none and of one, a bitmap with more
sprites than the draw holds); and the ring disposed.
*/

#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "tag_files/tag_groups.h"

void trace(char const *format, ...);
void d3d8_log_begin(void);
void d3d8_log_end(void);
void *d3d8_log_game_memory(unsigned long bytes);
extern int d3d8_log_draw_type;
extern int d3d8_log_fail_lock_at, d3d8_log_lock_count, d3d8_log_fail_create;

struct rasterizer_debug_options rasterizer_debug_options;
struct pixel_shader_definition pixel_shader;
int halo_perf_log_on;
unsigned long halo_perf_counters[64];

boolean rasterizer_detail_objects_initialize(void);
void rasterizer_detail_objects_dispose(void);
void _rasterizer_detail_objects_begin(void);
void _rasterizer_detail_objects_end(void);

/* (the view's data, as rasterizer_xbox_detail_objects.c has it) */
struct detail_object_cell_data
{
	long first_detail_object_index;
	long detail_object_count;
	short cell_x;
	short cell_y;
	float cell_z;
	long first_vertex_index;
	void const *z_reference_vector;
};

struct detail_object_layer_data
{
	struct detail_object_cell_data *cells;
	short cell_count;
	short collection_definition_index;
};

struct detail_object_view_data
{
	struct detail_object_layer_data *layers;
	short layer_count;
	word pad;
};

void _rasterizer_detail_objects_rebuild_vertices(struct detail_object_view_data const *view);
void _rasterizer_detail_objects_draw(struct detail_object_view_data const *view);

static struct scenario the_scenario;
static struct structure_bsp the_bsp;
static short window_count = 1;
/* collections (tag indices 10 to 12) and bitmap groups (20 to 22) */
static unsigned char *collections[3];
static struct bitmap_group bitmap_groups[3];

struct scenario *global_scenario_get(void)
{
	return &the_scenario;
}

struct structure_bsp *global_structure_bsp_get(void)
{
	return &the_bsp;
}

short main_get_window_count(void)
{
	return window_count;
}

void *tag_get(long group_tag, long tag_index)
{
	if (tag_index >= 10 && tag_index < 13)
		return collections[tag_index - 10];
	if (tag_index >= 20 && tag_index < 23)
		return &bitmap_groups[tag_index - 20];
	trace("tag_get %lx %ld (none)\n", (unsigned long)group_tag, tag_index);
	return NULL;
}

void *tag_block_get_element_with_size(struct tag_block const *block, long index, long element_size)
{
	return XBOX_POINTER(char, block->address) + index * element_size;
}

/* a block of count elements of size bytes, zeroed, in the game's memory */
static void *block(struct tag_block *block, long count, long size)
{
	void *elements = d3d8_log_game_memory((unsigned long)(count * size + 1));

	csmemset(elements, 0, count * size + 1);
	block->count = count;
	block->address = XBOX_ADDRESS(elements);
	return elements;
}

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

void rasterizer_set_vertex_shader_permutation(short vertex_shader_index, short vertex_type, short permutation_index)
{
	trace("rasterizer_set_vertex_shader_permutation %d %d %d\n", vertex_shader_index, vertex_type, permutation_index);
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

/* a collection: its type, its bitmap group, and its types (each with a
sequence, sprites and fade distances) */
static void collection(short index, short type, long map, long type_count)
{
	unsigned char *definition = d3d8_log_game_memory(0x80);
	unsigned char *types;
	long type_index;

	csmemset(definition, 0, 0x80);
	*(short *)definition = type;
	*(long *)(definition + 0x40) = map;
	types = block((struct tag_block *)(definition + 0x44), type_count, 0x60);
	for (type_index = 0; type_index < type_count; type_index++)
	{
		unsigned char *element = types + type_index * 0x60;

		element[32] = (byte)(type_index % 2);
		element[34] = (byte)type_index;
		element[35] = (byte)(type_index % 3);
		*(real *)(element + 48) = 2.0f + type_index;
		*(real *)(element + 52) = type_index == 1 ? 2.0f + type_index : 20.0f + type_index;
		*(real *)(element + 56) = 0.25f * (type_index + 1);
	}
	collections[index] = definition;
}

/* a bitmap group: sequences of sprites, and bitmaps */
static void bitmap_group(short index, long sequence_count, long sprites_per_sequence)
{
	struct bitmap_group *group = &bitmap_groups[index];
	unsigned char *sequences = block(&group->sequences, sequence_count, 0x40);
	struct bitmap_data *bitmaps = block(&group->bitmaps, 2, sizeof(struct bitmap_data));
	long sequence_index, sprite_index;

	bitmaps[0].width = 64;
	bitmaps[0].height = 32;
	bitmaps[1].width = 128;
	bitmaps[1].height = 256;
	for (sequence_index = 0; sequence_index < sequence_count; sequence_index++)
	{
		unsigned char *sequence = sequences + sequence_index * 0x40;
		unsigned char *sprites = block((struct tag_block *)(sequence + 52), sprites_per_sequence, 0x20);

		*(short *)(sequence + 32) = (short)(sequence_index % 2);
		for (sprite_index = 0; sprite_index < sprites_per_sequence; sprite_index++)
		{
			real *bounds = (real *)(sprites + sprite_index * 0x20 + 8);

			bounds[0] = 0.125f * sprite_index;
			bounds[1] = 0.125f * sprite_index + 0.0625f;
			bounds[2] = 0.5f * sequence_index;
			bounds[3] = 0.5f * sequence_index + 0.25f;
		}
	}
}

int main(void)
{
	static real const z_references[2][4] = { { 0.0f, 0.0f, 1.0f, -3.5f }, { 0.25f, -0.5f, 0.75f, 2.0f } };
	static struct detail_object_cell_data cells[3][3];
	static struct detail_object_layer_data layers[3];
	struct detail_object_view_data view;
	unsigned char *palette;
	unsigned char *objects;
	unsigned char *data;
	long index;

	d3d8_log_begin();
	/* (every draw's vertex type, for the layout check) */
	d3d8_log_draw_type = _rasterizer_vertex_type_detail_object;

	/* the scenario's palette: collections 10, 11 and 12 */
	palette = block(&the_scenario.detail_object_collection_palette, 3, 0x30);
	for (index = 0; index < 3; index++)
		*(long *)(palette + index * 0x30 + 0xC) = 10 + index;
	collection(0, NONE, 20, 3);
	collection(1, 2, 21, 17);
	collection(2, 1, 22, 0);
	bitmap_group(0, 2, 3);
	bitmap_group(1, 1, 2);
	bitmap_group(2, 2, 70);

	/* the BSP's detail objects */
	data = block(&the_bsp.detail_object_data, 1, 0x40);
	objects = block((struct tag_block *)(data + 0xC), 40, 6);
	for (index = 0; index < 40; index++)
	{
		objects[index * 6 + 0] = (byte)(index * 3);
		objects[index * 6 + 1] = (byte)(index * 5);
		objects[index * 6 + 2] = (byte)(index * 7);
		objects[index * 6 + 3] = (byte)(index * 37);
		*(word *)(objects + index * 6 + 4) = (word)(0x1234 + index * 0x0f1f);
	}

	/* three layers of cells (one past the BSP's objects) */
	for (index = 0; index < 3; index++)
	{
		short cell;

		for (cell = 0; cell < 3; cell++)
		{
			cells[index][cell].first_detail_object_index = index * 10 + cell * 3;
			cells[index][cell].detail_object_count = cell + 2;
			cells[index][cell].cell_x = (short)(index - 1);
			cells[index][cell].cell_y = cell;
			cells[index][cell].cell_z = index == 1 ? 0.0f : 1.5f * cell;
			cells[index][cell].z_reference_vector = z_references[cell % 2];
		}
		layers[index].cells = cells[index];
		layers[index].cell_count = 3;
		layers[index].collection_definition_index = (short)index;
	}
	cells[2][2].detail_object_count = 30;
	view.layers = layers;
	view.layer_count = 3;
	view.pad = 0;

	trace("== the ring's make failing\n");
	d3d8_log_fail_create = 1;
	trace("initialize %d\n", rasterizer_detail_objects_initialize());
	d3d8_log_fail_create = 0;
	trace("== the ring made\n");
	trace("initialize %d\n", rasterizer_detail_objects_initialize());

	trace("== turned off\n");
	_rasterizer_detail_objects_begin();
	_rasterizer_detail_objects_rebuild_vertices(&view);
	_rasterizer_detail_objects_draw(&view);
	_rasterizer_detail_objects_end();
	rasterizer_debug_options.draw_detail_objects = TRUE;
	trace("== split screen\n");
	window_count = 2;
	_rasterizer_detail_objects_begin();
	_rasterizer_detail_objects_rebuild_vertices(&view);
	_rasterizer_detail_objects_draw(&view);
	_rasterizer_detail_objects_end();
	window_count = 1;

	trace("== the lock failing\n");
	d3d8_log_fail_lock_at = d3d8_log_lock_count;
	_rasterizer_detail_objects_rebuild_vertices(&view);
	d3d8_log_fail_lock_at = -1;
	trace("== a BSP with no detail object data\n");
	the_bsp.detail_object_data.count = 0;
	_rasterizer_detail_objects_rebuild_vertices(&view);
	the_bsp.detail_object_data.count = 1;

	trace("== drawn\n");
	rasterizer_debug_options.detail_object_screen_facing_offset_multiplier = 0.75f;
	_rasterizer_detail_objects_begin();
	_rasterizer_detail_objects_rebuild_vertices(&view);
	for (index = 0; index < 3; index++)
	{
		short cell;

		for (cell = 0; cell < 3; cell++)
			trace("cell %ld %d: first vertex %ld, %ld objects\n", index, cell, cells[index][cell].first_vertex_index,
				cells[index][cell].detail_object_count);
	}
	_rasterizer_detail_objects_draw(&view);
	_rasterizer_detail_objects_end();

	trace("== dispose\n");
	rasterizer_detail_objects_dispose();
	d3d8_log_end();
	return 0;
}
