/*
RASTERIZER_XBOX_DETAIL_OBJECTS.C

symbols in this file:
0014B7E0 01b0:
	_code_0014b7e0 (0000)
0014B990 0050:
	_code_0014b990 (0000)
0014B9E0 0020:
	_code_0014b9e0 (0000)
0014BA00 0120:
	_code_0014ba00 (0000)
0014BB20 0070:
	_rasterizer_detail_objects_initialize (0000)
0014BB90 0220:
	_code_0014bb90 (0000)
0014BDB0 0060:
	_code_0014bdb0 (0000)
0014BE10 0010:
	_code_0014be10 (0000)
0014BE20 0010:
	_code_0014be20 (0000)
0014BE30 0010:
	_code_0014be30 (0000)
0014BE40 0010:
	__rasterizer_detail_objects_end (0000)
0014BE50 0030:
	_code_0014be50 (0000)
0014BE80 0010:
	_code_0014be80 (0000)
0014BE90 0010:
	_code_0014be90 (0000)
0014BEA0 0020:
	_code_0014bea0 (0000)
0014BEC0 0010:
	_code_0014bec0 (0000)
0014BED0 0070:
	_rasterizer_detail_objects_dispose (0000)
0014BF40 0290:
	__rasterizer_detail_objects_begin (0000)
0014C1D0 0230:
	__rasterizer_detail_objects_rebuild_vertices (0000)
0014C400 0470:
	__rasterizer_detail_objects_draw (0000)
0028E028 0036:
	??_C@_0DG@OJLPBMH@?$CD?$CD?$CD?5ERROR?5rasterizer_detail_obje@ (0000)
0028E060 010b:
	??_C@_0BAL@NENAACKL@IDirect3DDevice8_CreateVertexBuf@ (0000)
0028E170 0040:
	??_C@_0EA@LGHKKBIM@c?3?2halo?2SOURCE?2rasterizer?2xbox?2r@ (0000)
0028E1B0 003f:
	??_C@_0DP@PFBAPIPD@?$CD?$CD?$CD?5ERROR?5too?5many?5detail?5object@ (0000)
0028E1F0 0018:
	??_C@_0BI@NKKNLOHO@detail_object_view_data?$AA@ (0000)
0028E208 0030:
	??_C@_0DA@LEHODDDN@?$CD?$CD?$CD?5ERROR?5rasterizer_detail_obje@ (0000)
0028E238 00a5:
	??_C@_0KF@HFCLJJLO@IDirect3DDevice8_DrawVertices?$CIgl@ (0000)
0028E2E0 00ab:
	??_C@_0KL@CKHIIGPN@IDirect3DDevice8_SetVertexData4f@ (0000)
0028E390 00c7:
	??_C@_0MH@KOGEPMP@IDirect3DDevice8_SetVertexData4f@ (0000)
0028E458 0019:
	??_C@_0BJ@ODGAOKJE@cell?9?$DOz_reference_vector?$AA@ (0000)
0028E478 0098:
	??_C@_0JI@PJJHOGAJ@IDirect3DDevice8_SetVertexShader@ (0000)
0028E510 00b8:
	??_C@_0LI@CELBHMPB@IDirect3DDevice8_SetVertexShader@ (0000)
0045E904 0004:
	_bss_0045e904 (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "cseries/errors.h"
#include "main/main.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "tag_files/tag_groups.h"
#include "rasterizer/render_device_d3d8.h"

#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include "halo_perf_log.h" /* port: console.perf_log */

/* ---------- constants */

enum
{
	DETAIL_OBJECT_VERTEX_BUFFER_SIZE = 0x20000,
	MAXIMUM_DETAIL_OBJECTS_PER_FRAME = 0x1000,
	MAXIMUM_DETAIL_OBJECT_TYPES_PER_COLLECTION = 16,
	MAXIMUM_DETAIL_OBJECT_SPRITES_PER_COLLECTION = 128,
	DETAIL_OBJECT_CELL_SIZE = 8,
};

/* ---------- macros */

#define detail_object_collection_definition_get(index) \
	((struct detail_object_collection_definition *)tag_get('dobc', (index)))

/* ---------- structures */

struct detail_object
{
	byte position[3];
	byte data;
	word color;
};

struct detail_object_vertex
{
	byte position[3];
	byte color[3];
	word sprite;
};

struct detail_object_type_definition
{
	char name[32];
	byte sequence_index;
	byte flags;
	byte first_sprite_index;
	byte sprite_count;
	real color_override_factor;
	long unused28[2];
	real near_fade_distance;
	real far_fade_distance;
	real size_min;
	real size_max;
	byte reserved40[0x20];
};

struct detail_object_collection_definition
{
	short collection_type;
	word pad02;
	real global_z_offset;
	long unused08[11];
	struct tag_reference map;
	struct tag_block type_definitions;
	long unused50[12];
};

struct detail_object_bitmap_group_sprite
{
	short bitmap_index;
	word pad02;
	long unknown004;
	real_rectangle2d bounds;
	real_point2d registration_point;
};

struct detail_object_bitmap_group_sequence
{
	char name[32];
	short first_bitmap_index;
	short bitmap_count;
	long unknown024[4];
	struct tag_block sprites;
};

struct scenario_detail_object_collection_palette_entry
{
	struct tag_reference collection;
	byte reserved10[0x20];
};

struct structure_detail_object_data
{
	byte reserved00[0xC];
	struct tag_block detail_objects;
	byte reserved18[0x28];
};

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

typedef char detail_objects_pixel_shader_size_assert[
	sizeof(struct pixel_shader_definition) == 0xF0 ? 1 : -1];
typedef char detail_object_size_assert[
	sizeof(struct detail_object) == 0x6 ? 1 : -1];
typedef char detail_object_vertex_size_assert[
	sizeof(struct detail_object_vertex) == 0x8 ? 1 : -1];
typedef char detail_object_type_definition_size_assert[
	sizeof(struct detail_object_type_definition) == 0x60 ? 1 : -1];
typedef char detail_object_collection_definition_size_assert[
	sizeof(struct detail_object_collection_definition) == 0x80 ? 1 : -1];
typedef char detail_object_bitmap_group_sprite_size_assert[
	sizeof(struct detail_object_bitmap_group_sprite) == 0x20 ? 1 : -1];
typedef char detail_object_bitmap_group_sequence_size_assert[
	sizeof(struct detail_object_bitmap_group_sequence) == 0x40 ? 1 : -1];
typedef char detail_object_palette_entry_size_assert[
	sizeof(struct scenario_detail_object_collection_palette_entry) == 0x30 ? 1 : -1];
typedef char structure_detail_object_data_size_assert[
	sizeof(struct structure_detail_object_data) == 0x40 ? 1 : -1];
#ifndef HALO_64BIT
typedef char detail_object_cell_data_size_assert[
	sizeof(struct detail_object_cell_data) == 0x18 ? 1 : -1];
typedef char detail_object_layer_data_size_assert[
	sizeof(struct detail_object_layer_data) == 0x8 ? 1 : -1];
typedef char detail_object_view_data_size_assert[
	sizeof(struct detail_object_view_data) == 0x8 ? 1 : -1];

#endif
/* ---------- prototypes */

static void detail_object_data_error(
	char const *problem);

/* ---------- globals */

/* (a ring: rebuilt whole from a start at each new cell, and drawn from
until the next) */
static rd_buffer local_vertex_buffer = { 0 };

/* ---------- private code */

/* port: a map's detail objects past what the draw has room for; said once */
static void detail_object_data_error(
	char const *problem)
{
	static boolean reported = FALSE;

	if (!reported)
	{
		error(_error_silent, "### ERROR detail objects have a bad %s; the rest are left out", problem);
		reported = TRUE;
	}

	return;
}

static void detail_object_build_vertices(
	long detail_object_count,
	struct detail_object_collection_definition const *collection,
	struct detail_object const *detail_objects,
	struct detail_object_vertex *vertices)
{
	struct detail_object_vertex vertex;
	struct detail_object_type_definition const *type_definition;
	long type_index;
	word color;
	byte color_low;
	byte color_high;

	/* port: a collection without types (a map's) has none to pick (it
	divided by zero) */
	if (detail_object_count > 0 && collection->type_definitions.count <= 0)
	{
		detail_object_data_error("type count");
		detail_object_count = 0;
	}

	if (detail_object_count > 0)
	{
		struct tag_block const *type_definitions = &collection->type_definitions;
		long remaining_count;
		struct detail_object const *detail_object = detail_objects;

		for (
			remaining_count = detail_object_count;
			remaining_count != 0;
			remaining_count--)
		{
			vertex.position[0] = detail_object->position[0];
			vertex.position[1] = detail_object->position[1];
			vertex.position[2] = detail_object->position[2];
			color = detail_object->color;
			color_high = (byte)(color >> 8);
			color_low = (byte)color;
			vertex.color[0] = (byte)((color_high & ~7) | ((color >> 13) & 7));
			vertex.color[1] = (byte)((((color >> 9) ^ (color_low >> 3)) & 3) ^ (color >> 3));
			vertex.color[2] = (byte)(((color_low >> 2) & 7) | (color_low << 3));

			type_index = (detail_object->data >> 4) % type_definitions->count;
			type_definition = TAG_BLOCK_GET_ELEMENT(
				type_definitions,
				(short)type_index,
				struct detail_object_type_definition);
			/* port: a type without sprites (a map's) draws its first (it
			divided by zero) */
			vertex.sprite = (word)(
				(type_index << 4) |
				((type_definition->first_sprite_index +
					(type_definition->sprite_count ? (detail_object->data & 0xF) % type_definition->sprite_count : 0)) << 8));

			*vertices++ = vertex;
			vertex.sprite++;
			*vertices++ = vertex;
			vertex.sprite++;
			*vertices++ = vertex;
			vertex.sprite++;
			*vertices++ = vertex;

			detail_object++;
		}
	}

	return;
}

/* ---------- public code */

boolean rasterizer_detail_objects_initialize(
	void)
{
	boolean success;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_detail_objects.c",
		0x62,
		global_d3d_device);
	/* (the failed call's line goes to the log from the backend) */
	local_vertex_buffer = rd_buffer_make(
		_rd_buffer_ring,
		_rd_buffer_vertices,
		DETAIL_OBJECT_VERTEX_BUFFER_SIZE,
		NULL);
	if (local_vertex_buffer.id)
	{
		success = TRUE;
	}
	else
	{
		success = FALSE;
		error(
			_error_silent,
			"### ERROR rasterizer_detail_objects_initialize failed");
	}

	return success;
}

void _rasterizer_detail_objects_begin(
	void)
{
	rasterizer_profile_begin(_rasterizer_profile_detail_objects);
	if (!rasterizer_debug_options.draw_detail_objects)
	{
		return;
	}
	if (main_get_window_count() > 1)
	{
		return;
	}

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_detail_objects.c",
		0x88,
		local_vertex_buffer.id);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_detail_objects.c",
		0x89,
		global_d3d_device);

	rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_none, 0);
	rd_set_color_write(0x7);
	rd_set_blend_parts(_rd_blend_enable_bit | _rd_blend_source_bit | _rd_blend_destination_bit |
		_rd_blend_operation_bit, TRUE, _rd_blend_source_alpha, _rd_blend_inverse_source_alpha, _rd_blend_add);
	rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
	/* (the compare before the writes, as before) */
	rd_set_depth_parts(_rd_depth_test_bit | _rd_depth_compare_bit, TRUE, FALSE, _rd_compare_less_equal);
	rd_set_depth_parts(_rd_depth_write_bit, TRUE, FALSE, _rd_compare_less_equal);
	rd_set_z_bias(0);

	{
		float vertex_constants[24] =
		{
			0.00390625f,
			16.0f,
			541.0f,
			659.0f,
			8.0f,
			8.0f,
			8.0f,
			rasterizer_debug_options.detail_object_screen_facing_offset_multiplier,
			1.0f,
			1.0f,
			0.5f,
			0.0f,
			0.0f,
			1.0f,
			-0.5f,
			0.0f,
			0.0f,
			0.0f,
			-0.5f,
			1.0f,
			1.0f,
			0.0f,
			0.5f,
			1.0f,
		};
		rd_set_constants(-0x51, vertex_constants, 6);
	}

	csmemset(&pixel_shader, 0, sizeof(pixel_shader));
	pixel_shader.texture_modes = 1;
	pixel_shader.combiner_count = 1;
	pixel_shader.rgb_inputs[0] = 0x08040000;
	pixel_shader.rgb_outputs[0] = 0xC0;
	pixel_shader.alpha_inputs[0] = 0x18140000;
	pixel_shader.alpha_outputs[0] = 0xC0;
	pixel_shader.final_combiner_inputs_abcd = 0xC;
	pixel_shader.final_combiner_inputs_efg = 0x1C00;
	rasterizer_set_pixel_shader(&pixel_shader);

	{
		/* (a detail object's vertex: its position and color as three
		normalized bytes each, and its sprite, as the vertex shader's
		declaration reads them) */
		static struct rd_vertex_element const elements[3] =
		{
			{ 0, 0, _rd_vertex_ubyte3n, 0, offsetof(struct detail_object_vertex, position), 0 },
			{ 9, 0, _rd_vertex_ubyte3n, 0, offsetof(struct detail_object_vertex, color), 0 },
			{ 8, 0, _rd_vertex_short1, 0, offsetof(struct detail_object_vertex, sprite), 0 },
		};
		static rd_layout layout;
		struct rd_stream stream;

		if (!layout.id)
		{
			layout = rd_layout_make(elements, NUMBEROF(elements));
		}
		csmemset(&stream, 0, sizeof(stream));
		stream.buffer = local_vertex_buffer;
		stream.stride = sizeof(struct detail_object_vertex);
		rd_set_layout(layout);
		rd_set_streams(&stream, 1);
	}

	return;
}

void _rasterizer_detail_objects_rebuild_vertices(
	struct detail_object_view_data const *detail_object_view_data)
{
	struct scenario *scenario;
	struct structure_detail_object_data *detail_object_data;
	struct detail_object *detail_objects;
	struct detail_object_layer_data *layer;
	struct detail_object_cell_data *cell;
	struct scenario_detail_object_collection_palette_entry *palette_entry;
	struct detail_object_collection_definition *collection;
	void *locked_vertices;
	long vertex_index;
	long submitted_count;
	long detail_object_count;
	long layer_index;
	long cell_index;
	boolean warned;

	if (!rasterizer_debug_options.draw_detail_objects)
	{
		return;
	}
	if (main_get_window_count() > 1)
	{
		return;
	}

	scenario = global_scenario_get();
	locked_vertices = NULL;
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_detail_objects.c",
		0xD7,
		detail_object_view_data);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_detail_objects.c",
		0xD8,
		local_vertex_buffer.id);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_detail_objects.c",
		0xD9,
		global_d3d_device);

	rasterizer_globals.current_lock_operation = _rasterizer_lock_detail_objects;
	/* (rebuilt whole: a start) */
	rd_buffer_map_as(
		local_vertex_buffer,
		_rd_buffer_vertices,
		0,
		DETAIL_OBJECT_VERTEX_BUFFER_SIZE,
		_rd_map_discard,
		&locked_vertices);
	rasterizer_globals.current_lock_operation = _rasterizer_lock_none;
	if (!locked_vertices)
	{
		return;
	}
	if (global_structure_bsp_get()->detail_object_data.count)
	{
		detail_object_data = TAG_BLOCK_GET_ELEMENT(
			&global_structure_bsp_get()->detail_object_data,
			0,
			struct structure_detail_object_data);
	}
	else
	{
		detail_object_data = NULL;
	}
	/* port: a BSP without detail object data has no objects to build */
	if (!detail_object_data)
	{
		rd_buffer_unmap(local_vertex_buffer, _rd_buffer_vertices);
		return;
	}
	detail_objects = TAG_BLOCK_GET_ELEMENT(
		&detail_object_data->detail_objects,
		0,
		struct detail_object);

	vertex_index = 0;
	submitted_count = 0;
	warned = FALSE;
	layer_index = 0;
	if (detail_object_view_data->layer_count > 0)
	{
		do
		{
			layer = &detail_object_view_data->layers[(short)layer_index];
			palette_entry = TAG_BLOCK_GET_ELEMENT(
				&scenario->detail_object_collection_palette,
				layer->collection_definition_index,
				struct scenario_detail_object_collection_palette_entry);
			collection = detail_object_collection_definition_get(
				palette_entry->collection.index);

			cell_index = 0;
			if (layer->cell_count > 0)
			{
				do
				{
					cell = &layer->cells[(short)cell_index];
					/* port: only objects the BSP has (a map's range) */
					if (cell->detail_object_count < 0 ||
						cell->first_detail_object_index < 0 ||
						cell->detail_object_count > detail_object_data->detail_objects.count - cell->first_detail_object_index)
					{
						detail_object_data_error("cell range");
						cell->detail_object_count = 0;
					}
					detail_object_count = cell->detail_object_count;
					if (detail_object_count > MAXIMUM_DETAIL_OBJECTS_PER_FRAME - submitted_count)
					{
						detail_object_count = MAXIMUM_DETAIL_OBJECTS_PER_FRAME - submitted_count;
					}

					detail_object_build_vertices(
						detail_object_count,
						collection,
						&detail_objects[cell->first_detail_object_index],
						&((struct detail_object_vertex *)locked_vertices)[vertex_index]);
					cell->first_vertex_index = vertex_index;
					vertex_index += cell->detail_object_count * 4;
					if (cell->detail_object_count > detail_object_count)
					{
						cell->detail_object_count = detail_object_count;
						if (!warned)
						{
							warned = TRUE;
							error(
								_error_silent,
								"### ERROR too many detail object submitted for frame (max=#%d)",
								MAXIMUM_DETAIL_OBJECTS_PER_FRAME);
						}
					}
					submitted_count += detail_object_count;
					cell_index++;
				}
				while ((short)cell_index < layer->cell_count);
			}

			layer_index++;
		}
		while ((short)layer_index < detail_object_view_data->layer_count);
	}

	rd_buffer_unmap(local_vertex_buffer, _rd_buffer_vertices);

	return;
}

void _rasterizer_detail_objects_draw(
	struct detail_object_view_data const *detail_object_view_data)
{
	HALO2(HALO2_DRAW_LABEL("decorator", NULL))
	real frame_data[MAXIMUM_DETAIL_OBJECT_SPRITES_PER_COLLECTION][4];
	real type_data[MAXIMUM_DETAIL_OBJECT_TYPES_PER_COLLECTION][4];
	struct scenario *scenario;
	struct tag_block *palette;
	struct detail_object_layer_data *layer;
	struct scenario_detail_object_collection_palette_entry *palette_entry;
	struct detail_object_collection_definition *collection;
	struct detail_object_type_definition *type_definition;
	struct detail_object_bitmap_group_sprite *sprite;
	struct detail_object_cell_data *cell;
	struct bitmap_data *bitmap_data;
	real *constants;
	real_vector4d const *z_reference_vector;
	struct tag_block *type_definitions;
	real range;
	real frame_scale;
	long layer_index;
	long sprite_index;
	long frame_count;
	long cell_index;
	long type_count;

	if (!rasterizer_debug_options.draw_detail_objects)
	{
		return;
	}
	if (main_get_window_count() > 1)
	{
		return;
	}

	scenario = global_scenario_get();
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_detail_objects.c",
		0x132,
		detail_object_view_data);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_detail_objects.c",
		0x133,
		global_d3d_device);

	layer_index = 0;
	if (detail_object_view_data->layer_count > 0)
	{
		palette = &scenario->detail_object_collection_palette;
		do
		{
			struct
			{
				long counter;
				struct bitmap_group *bitmap;
			} state;

			layer = &detail_object_view_data->layers[(short)layer_index];
			palette_entry = TAG_BLOCK_GET_ELEMENT(
				palette,
				layer->collection_definition_index,
				struct scenario_detail_object_collection_palette_entry);
			collection = detail_object_collection_definition_get(
				palette_entry->collection.index);
			state.bitmap = bitmap_group_get(collection->map.index);
			rasterizer_set_texture(
				0,
				0,
				1,
				collection->map.index,
				0);
			{
				/* (clamped, linear) */
				static struct rd_sampler const sampler =
				{
					RD_SIZE(struct rd_sampler), { 0 }, { _rd_address_clamp, _rd_address_clamp, 0 },
					_rd_filter_linear, _rd_filter_linear, _rd_filter_linear, 0, 0, 0, 0.0f, 0
				};

				rd_set_sampler_parts(0, _rd_sampler_address_u_bit | _rd_sampler_address_v_bit |
					_rd_sampler_magnify_bit | _rd_sampler_minify_bit | _rd_sampler_mip_bit, &sampler);
			}
			if (collection->collection_type != NONE)
			{
				rasterizer_set_vertex_shader_permutation(
					0x21,
					0xB,
					collection->collection_type);
			}

			frame_count = 0;
			state.counter = 0;
			type_definitions = &collection->type_definitions;
			/* port: no more types than type_data holds (a map's count) */
			type_count = MIN(type_definitions->count, MAXIMUM_DETAIL_OBJECT_TYPES_PER_COLLECTION);
			if (type_definitions->count > type_count)
			{
				detail_object_data_error("type count");
			}
			if (type_count > 0)
			{
				long type_index = 0;
				struct detail_object_bitmap_group_sequence *type_sequence;

				do
				{
					type_definition = TAG_BLOCK_GET_ELEMENT(
						type_definitions,
						type_index,
						struct detail_object_type_definition);
					type_sequence = TAG_BLOCK_GET_ELEMENT(
						&state.bitmap->sequences,
						type_definition->sequence_index,
						struct detail_object_bitmap_group_sequence);
					bitmap_data = TAG_BLOCK_GET_ELEMENT(
						&state.bitmap->bitmaps,
						type_sequence->first_bitmap_index,
						struct bitmap_data);
					range = type_definition->far_fade_distance -
						type_definition->near_fade_distance;
					frame_scale = type_definition->size_min;
					if (range > 0.0f)
					{
						range = 1.0f / range;
					}
					constants = type_data[type_index];
					constants[0] = range * type_definition->far_fade_distance;
					constants[1] = -range;
					constants[2] = (real)bitmap_data->width * frame_scale;
					constants[3] = (real)bitmap_data->height * frame_scale;
					state.counter++;
					type_index = (short)state.counter;
				}
				while (type_index < type_count);
			}

			state.counter = 0;
			if (state.bitmap->sequences.count > 0)
			{
				long sequence_index = 0;

				do
				{
					{
						struct detail_object_bitmap_group_sequence *sequence =
							TAG_BLOCK_GET_ELEMENT(
							&state.bitmap->sequences,
							sequence_index,
							struct detail_object_bitmap_group_sequence);

						sprite_index = 0;
						if (sequence->sprites.count > 0)
						{
							do
							{
								/* port: no more sprites than frame_data holds (a
								map's counts) */
								if (frame_count >= MAXIMUM_DETAIL_OBJECT_SPRITES_PER_COLLECTION)
								{
									detail_object_data_error("sprite count");
									break;
								}
								sprite = TAG_BLOCK_GET_ELEMENT(
									&sequence->sprites,
									(short)sprite_index,
									struct detail_object_bitmap_group_sprite);
								TAG_BLOCK_GET_ELEMENT(
									&state.bitmap->bitmaps,
									sprite->bitmap_index,
									struct bitmap_data);
								constants = frame_data[(short)frame_count];
								frame_count++;
								constants[0] = sprite->bounds.x0;
								constants[1] = sprite->bounds.y0;
								constants[2] = sprite->bounds.x1 - sprite->bounds.x0;
								constants[3] = sprite->bounds.y1 - sprite->bounds.y0;
								sprite_index++;
							}
							while ((short)sprite_index < sequence->sprites.count);
						}
					}
					state.counter++;
					sequence_index = (short)state.counter;
				}
				while (sequence_index < state.bitmap->sequences.count);
			}

			/* (Direct3D 8's constants, vertex data and draws gave S_OK
			whatever happened, so the checks that followed each never
			failed: the interface's calls give nothing back) */
			rd_set_constants(-0x4B, &type_data[0][0], type_count);
			rd_set_constants(-0x24, &frame_data[0][0], (short)frame_count);

			cell_index = 0;
			if (layer->cell_count > 0)
			{
				do
				{
					cell = &layer->cells[(short)cell_index];
					match_assert(
						"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_detail_objects.c",
						0x18A,
						cell->z_reference_vector);
					{
						/* (four values, as the game gave them: SetVertexData4f) */
						real cell_position[4];

						cell_position[0] = (real)(cell->cell_x * DETAIL_OBJECT_CELL_SIZE);
						cell_position[1] = (real)(cell->cell_y * DETAIL_OBJECT_CELL_SIZE);
						cell_position[2] = cell->cell_z * (real)DETAIL_OBJECT_CELL_SIZE;
						cell_position[3] = 1.0f;
						rd_set_vertex_attribute_as(2, _rd_vertex_float4, cell_position);
					}
					z_reference_vector = cell->z_reference_vector;
					rd_set_vertex_attribute_as(3, _rd_vertex_float4, z_reference_vector);
					HALO_PERF_COUNT(_halo_perf_draws, 1);
					rd_draw(
						_rd_primitive_quads,
						cell->first_vertex_index,
						cell->detail_object_count * NUMBER_OF_VERTICES_PER_QUADRILATERAL);
					cell_index++;
				}
				while ((short)cell_index < layer->cell_count);
			}

			layer_index++;
		}
		while ((short)layer_index < detail_object_view_data->layer_count);
	}

	return;
}

void _rasterizer_detail_objects_end(
	void)
{
	rasterizer_profile_end(_rasterizer_profile_detail_objects);
	return;
}

void rasterizer_detail_objects_dispose(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_detail_objects.c",
		0x77,
		local_vertex_buffer.id);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_detail_objects.c",
		0x78,
		global_d3d_device);
	if (local_vertex_buffer.id)
	{
		rd_buffer_free(local_vertex_buffer);
		local_vertex_buffer.id = 0;
	}

	return;
}

/* ---------- private code */
