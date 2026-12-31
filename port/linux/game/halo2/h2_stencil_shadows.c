/*
H2_STENCIL_SHADOWS.C

halo2.shadows "stencil": objects' shadows as stencil volumes on a Halo 2
level (h2_stencil_shadows.h).

Stencil shadows after V (Scarlet-Noble)'s Halo 2 Enhanced; shadow volume
method after id Software's Doom 3 source (GPL).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "math/real_math.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/rasterizer_model_types.h"
#include "rasterizer/rasterizer_vertex_byte_order.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include "models/model_definitions.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "render/render.h"
#include "render/render_cameras_internal.h"
#include "shaders/shader_definitions.h"
#include "shaders/shaders.h"
#include "tag_files/tag_groups.h"
#include "h2_shadows.h"
#include "h2_stencil_shadows.h"
#include "h2_stencil_volume.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int halo_ml_renderer_bgfx(void);
const char *config_string(const char *name);
void platform_log(const char *format, ...);

/* ---------- constants */

enum
{
	/* (models.c's) */
	H2_STENCIL_DETAIL_LEVELS = 5,
	H2_STENCIL_PART_STRIPPED = 1 << 0,
	H2_STENCIL_PART_LOCAL_NODES = 1 << 1,
	H2_STENCIL_SHADER_TYPE_ENVIRONMENT = 3,
	H2_STENCIL_SHADER_TYPE_MODEL = 4,
	H2_STENCIL_SHADER_MODEL_ALPHA_BLENDED_DECAL = 1 << 3,
	/* (the children followed: a vehicle's riders' weapons and so on) */
	H2_STENCIL_MAXIMUM_DEPTH = 4,
	/* (the vertex ring: about 350,000 points) */
	H2_STENCIL_RING_BYTES = 4 << 20,
	/* (the stencil's bits: 0 to 6 the count, 7 the first-person weapon's
	mark while it is counted; rasterizer_xbox.c's modes use bits 0 and 1) */
	H2_STENCIL_COUNT_BITS = 0x7F,
	H2_STENCIL_KEPT_BIT = 0x80,
	H2_STENCIL_WEAPON_BIT = 0x01,
	/* (a debug vertex's and a screen vertex's shader, as
	rasterizer_xbox_debug.c sets them) */
	H2_STENCIL_DEBUG_SHADER = 0,
	H2_STENCIL_SCREEN_SHADER = 4,
};

/* the share of the radius past the center the far cap is at: where the
Xbox's projected shadow ends (render_object_shadow_end's planes) */
#define H2_STENCIL_REACH_RADII 4.0f
/* (models.c: the shadow is drawn at this share of the object's size on the
screen, a coarser level of detail) */
#define H2_STENCIL_SHADOW_DETAIL 0.3f

/* ---------- structures */

/* models.c's own: a model's geometry, its parts and their shaders */
struct h2_stencil_model_geometry
{
	byte reserved[0x24];
	struct tag_block parts;
};

struct h2_stencil_model_part
{
	unsigned long flags;
	short shader_index;
	char previous_part_index;
	char next_part_index;
	short centroid_primary_node_index;
	short centroid_secondary_node_index;
	real centroid_primary_node_weight;
	real centroid_secondary_node_weight;
	real_point3d centroid;
	struct tag_block uncompressed_vertices;
	struct tag_block compressed_vertices;
	struct tag_block triangles;
	struct triangle_buffer triangle_buffer;
	struct vertex_buffer vertex_buffer;
};

struct h2_stencil_model_shader
{
	struct tag_reference shader;
	short permutation_index;
	word pad;
	long unused[3];
};

struct h2_stencil_shader_model
{
	struct shader shader;
	word flags;
};

typedef char h2_stencil_model_part_size[sizeof(struct h2_stencil_model_part) == 0x68 ? 1 : -1];
typedef char h2_stencil_model_shader_size[sizeof(struct h2_stencil_model_shader) == 0x20 ? 1 : -1];

/* a screen vertex (rasterizer_xbox_debug.c's): its position in pixels and
its color */
struct h2_stencil_screen_vertex
{
	short position[2];
	uint32_t color;
	byte color_given;
	byte pad[3];
};

/* ---------- globals */

static struct
{
	struct h2_stencil_volume volume;
	/* (one mesh's points and triangles, posed) */
	float *points;
	int point_capacity;
	int *triangles;
	int triangle_capacity;
	rd_buffer ring;
	uint32_t ring_used;
	boolean ring_failed;
	boolean other_renderer_said;
	unsigned long casts, triangles_drawn;
} h2_stencil;

/* ---------- settings */

static float h2_stencil_bias(void)
{
	static float bias = -1.0f;

	if (bias < 0.0f)
	{
		char const *setting = getenv("HALO_H2_STENCIL_BIAS");

		bias = setting && atof(setting) >= 0.0 ? (float)atof(setting) : 0.02f;
	}
	return bias;
}

static boolean h2_stencil_debug(void)
{
	static int debug = -1;

	if (debug < 0)
		debug = getenv("HALO_H2_STENCIL_DEBUG") && atoi(getenv("HALO_H2_STENCIL_DEBUG")) != 0;
	return debug != 0;
}

/* ---------- the posed triangles */

static boolean h2_stencil_grow(void **memory, int *capacity, int wanted, size_t size)
{
	int grown;
	void *moved;

	if (wanted <= *capacity)
		return TRUE;
	grown = *capacity ? *capacity : 1024;
	while (grown < wanted)
		grown *= 2;
	moved = realloc(*memory, (size_t)grown * size);
	if (!moved)
		return FALSE;
	*memory = moved;
	*capacity = grown;
	return TRUE;
}

/* whether a part casts: an opaque model or environment shader's (a
transparent one, glass or a shield, casts none) */
static boolean h2_stencil_part_casts(struct model *model, struct h2_stencil_model_part const *part)
{
	struct h2_stencil_model_shader *reference;
	struct shader *shader;

	if ((part->flags & (H2_STENCIL_PART_STRIPPED | H2_STENCIL_PART_LOCAL_NODES)) ||
		!VALID_INDEX(part->shader_index, model->shaders.count))
	{
		return FALSE;
	}
	reference = TAG_BLOCK_GET_ELEMENT(&model->shaders, part->shader_index, struct h2_stencil_model_shader);
	if (reference->shader.index == NONE || !(shader = shader_definition_get(reference->shader.index)))
		return FALSE;
	if (shader->base.type == H2_STENCIL_SHADER_TYPE_MODEL)
		return !(((struct h2_stencil_shader_model const *)shader)->flags & H2_STENCIL_SHADER_MODEL_ALPHA_BLENDED_DECAL);
	return shader->base.type == H2_STENCIL_SHADER_TYPE_ENVIRONMENT;
}

/* a part's points placed by the nodes (render_model's relative matrices:
each node's times its default inverse) and its triangles, added to the
volume */
static void h2_stencil_part_add(struct h2_stencil_model_part const *part, real_matrix4x3 const *nodes, short node_count,
	float const direction[3], float const center[3], float reach, float bias)
{
	struct vertex_buffer const *vertices = &part->vertex_buffer;
	struct triangle_buffer const *indices = &part->triangle_buffer;
	boolean compressed = vertices->type == _rasterizer_vertex_type_model_compressed;
	byte *vertex_data = NULL, *index_data = NULL;
	long stride, v, index_count, triangle_count;

	if (!vertices->hardware_format || !indices->hardware_format || vertices->offset || vertices->count <= 0 ||
		vertices->count > UNSIGNED_SHORT_MAX || indices->count <= 0 ||
		(!compressed && vertices->type != _rasterizer_vertex_type_model_uncompressed))
	{
		return;
	}
	index_count = indices->type == _triangle_buffer_type_precompiled_strip ? indices->count + 2 : indices->count * 3;
	if (!h2_stencil_grow((void **)&h2_stencil.points, &h2_stencil.point_capacity, (int)vertices->count * 3,
			sizeof(float)) ||
		!h2_stencil_grow((void **)&h2_stencil.triangles, &h2_stencil.triangle_capacity, (int)index_count, sizeof(int)))
	{
		return;
	}
	stride = rasterizer_geometry_get_vertex_size(vertices->type);
	IDirect3DVertexBuffer8_Lock(XBOX_POINTER(IDirect3DVertexBuffer8, vertices->hardware_format), 0, 0, &vertex_data,
		D3DLOCK_READONLY);
	IDirect3DIndexBuffer8_Lock(XBOX_POINTER(IDirect3DIndexBuffer8, indices->hardware_format), 0, 0, &index_data,
		D3DLOCK_READONLY);
	if (!vertex_data || !index_data)
		return;
	for (v = 0; v < vertices->count; v++)
	{
		void const *vertex = vertex_data + v * stride;
		real_point3d position, placed, world = { 0.0f, 0.0f, 0.0f };
		short node[2];
		real weight[2];
		short k;

		vertex_data_read_point(vertex, position.n);
		if (compressed)
		{
			struct model_vertex_compressed const *packed = vertex;

			/* (as the draw's declaration reads them: the nodes three
			apart, the first's weight a normalized short) */
			node[0] = (short)(packed->nodes[0] / 3);
			node[1] = (short)(packed->nodes[1] / 3);
			weight[0] = (real)vertex_data_read_short(&packed->node_weight) * (1.0f / 32767.0f);
			weight[1] = 1.0f - weight[0];
		}
		else
		{
			struct model_vertex_uncompressed const *whole = vertex;

			node[0] = vertex_data_read_short(&whole->nodes[0]);
			node[1] = vertex_data_read_short(&whole->nodes[1]);
			weight[0] = vertex_data_read_float(&whole->node_weights[0]);
			weight[1] = vertex_data_read_float(&whole->node_weights[1]);
		}
		if (node_count == 1)
		{
			node[0] = 0;
			weight[0] = 1.0f;
			weight[1] = 0.0f;
		}
		for (k = 0; k < 2; k++)
		{
			if (!(weight[k] > 0.0f) || !VALID_INDEX(node[k], node_count))
				continue;
			matrix4x3_transform_point(&nodes[node[k]], &position, &placed);
			world.x += weight[k] * placed.x;
			world.y += weight[k] * placed.y;
			world.z += weight[k] * placed.z;
		}
		h2_stencil.points[v * 3] = world.x;
		h2_stencil.points[v * 3 + 1] = world.y;
		h2_stencil.points[v * 3 + 2] = world.z;
	}
	if (indices->type == _triangle_buffer_type_precompiled_strip)
		triangle_count = h2_stencil_volume_strip((unsigned short const *)index_data, (int)index_count, h2_stencil.triangles);
	else
	{
		long i;

		for (i = 0; i < index_count; i++)
			h2_stencil.triangles[i] = ((unsigned short const *)index_data)[i];
		triangle_count = indices->count;
	}
	IDirect3DVertexBuffer8_Unlock(XBOX_POINTER(IDirect3DVertexBuffer8, vertices->hardware_format));
	IDirect3DIndexBuffer8_Unlock(XBOX_POINTER(IDirect3DIndexBuffer8, indices->hardware_format));
	h2_stencil_volume_add(&h2_stencil.volume, h2_stencil.points, (int)vertices->count, h2_stencil.triangles,
		(int)triangle_count, direction, center, reach, bias);
}

/* an object's parts as its shadow draws them, then its children's */
static void h2_stencil_object_add(long object_index, short depth, float const direction[3], float const center[3],
	float reach, float bias)
{
	while (object_index != NONE)
	{
		struct object_datum *object = object_get(object_index);
		struct object_definition *definition = object_definition_get(object->definition_index);
		struct model *model = definition && definition->object.model.index != NONE ?
			model_definition_get(definition->object.model.index) : NULL;
		real_matrix4x3 *node_matrices = object_get_node_matrices(object_index);

		if (model && node_matrices && !TEST_FLAG(object->object.flags, _object_invisible_bit))
		{
			static real_matrix4x3 relative[MAXIMUM_NODES_PER_MODEL];
			short node_count = (short)MIN(model->nodes.count, MAXIMUM_NODES_PER_MODEL);
			short region_count = 0, region_index, level = H2_STENCIL_DETAIL_LEVELS - 1, node_index;
			byte *permutations = object_get_region_permutations(object_index, &region_count);
			real pixels = render_frustum_sphere_diameter_in_pixels(&global_window_parameters.frustum,
				&object->object.bounding_sphere_center, object->object.bounding_sphere_radius) * H2_STENCIL_SHADOW_DETAIL;

			node_count = (short)MIN(node_count, (short)(object->object.node_matrices.size / (short)sizeof(real_matrix4x3)));
			for (node_index = 0; node_index < node_count; node_index++)
			{
				struct model_node *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct model_node);

				matrix4x3_multiply(&node_matrices[node_index], &node->runtime_default_inverse_matrix, &relative[node_index]);
			}
			while (level > 0 && pixels < model->detail_cutoff_pixels[level])
				level--;
			for (region_index = 0; permutations && node_count > 0 &&
				region_index < MIN(model->regions.count, MIN(region_count, MAXIMUM_REGIONS_PER_OBJECT)); region_index++)
			{
				struct model_region *region = TAG_BLOCK_GET_ELEMENT(&model->regions, region_index, struct model_region);
				signed char permutation_index = (signed char)permutations[region_index];
				struct model_region_permutation *permutation;
				struct h2_stencil_model_geometry *geometry;
				short geometry_index, part_index;

				if (permutation_index == NONE || !VALID_INDEX(permutation_index, region->permutations.count))
					continue;
				permutation = TAG_BLOCK_GET_ELEMENT(&region->permutations, permutation_index, struct model_region_permutation);
				geometry_index = permutation->geometry_indices[level];
				if (!VALID_INDEX(geometry_index, model->geometries.count))
					continue;
				geometry = TAG_BLOCK_GET_ELEMENT(&model->geometries, geometry_index, struct h2_stencil_model_geometry);
				for (part_index = 0; part_index < geometry->parts.count; part_index++)
				{
					struct h2_stencil_model_part *part =
						TAG_BLOCK_GET_ELEMENT(&geometry->parts, part_index, struct h2_stencil_model_part);

					if (h2_stencil_part_casts(model, part))
						h2_stencil_part_add(part, relative, node_count, direction, center, reach, bias);
				}
			}
		}
		if (object->object.first_child_object_index != NONE && depth < H2_STENCIL_MAXIMUM_DEPTH)
			h2_stencil_object_add(object->object.first_child_object_index, (short)(depth + 1), direction, center, reach, bias);
		/* (the root alone, not its siblings) */
		if (!depth)
			break;
		object_index = object->object.next_object_index;
	}
}

/* ---------- drawing */

static void h2_stencil_pixel_shader(void)
{
	csmemset(&pixel_shader, 0, sizeof(pixel_shader));
	pixel_shader.texture_modes = 0;
	pixel_shader.combiner_count = 1;
	pixel_shader.final_combiner_inputs_abcd = 4;
	rasterizer_set_pixel_shader(&pixel_shader);
}

/* a pass over the whole view, its color multiplied into the pixels the
stencil passes (blend), or nothing written but the stencil (!blend) */
static void h2_stencil_screen_pass(boolean blend, uint32_t color)
{
	static struct rd_vertex_element const elements[2] =
	{
		{ 9, 0, _rd_vertex_color, _rd_vertex_element_held_bit, offsetof(struct h2_stencil_screen_vertex, color), 0 },
		{ 0, 0, _rd_vertex_short2, 0, offsetof(struct h2_stencil_screen_vertex, position), 0 },
	};
	static rd_layout layout;
	struct h2_stencil_screen_vertex *vertices;
	struct rd_stream stream;
	real constants[5][4];
	short width = global_window_parameters.camera.viewport_bounds.x1 - global_window_parameters.camera.viewport_bounds.x0;
	short height = global_window_parameters.camera.viewport_bounds.y1 - global_window_parameters.camera.viewport_bounds.y0;
	uint32_t offset;
	short k;

	if (width <= 0 || height <= 0)
		return;
	if (!layout.id)
		layout = rd_layout_make(elements, 2);
	/* (rasterizer_xbox_debug.c's screen space: pixels to the view) */
	csmemset(constants, 0, sizeof(constants));
	constants[0][0] = 2.0f / width;
	constants[0][3] = -1.0f - 1.0f / width;
	constants[1][1] = -2.0f / height;
	constants[1][3] = 1.0f / height + 1.0f;
	constants[2][3] = 0.5f;
	constants[3][3] = 1.0f;
	constants[4][0] = constants[4][1] = constants[4][3] = 1.0f;
	rasterizer_set_vertex_shader_permutation(H2_STENCIL_SCREEN_SHADER, _rasterizer_vertex_type_dynamic_screen, 0);
	rd_set_constants(-68, &constants[0][0], 5);
	rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_none, 0);
	rd_set_depth_parts(_rd_depth_test_bit | _rd_depth_write_bit, FALSE, FALSE, 0);
	rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
	if (blend)
	{
		rd_set_color_write(0x7);
		rd_set_blend_parts(_rd_blend_enable_bit | _rd_blend_source_bit | _rd_blend_destination_bit | _rd_blend_operation_bit,
			TRUE, _rd_blend_zero, _rd_blend_source_color, _rd_blend_add);
	}
	else
	{
		rd_set_color_write(0);
		rd_set_blend_parts(_rd_blend_enable_bit, FALSE, 0, 0, 0);
	}
	h2_stencil_pixel_shader();
	vertices = rd_frame_alloc(4 * sizeof(*vertices), &offset);
	if (!vertices)
		return;
	csmemset(vertices, 0, 4 * sizeof(*vertices));
	for (k = 0; k < 4; k++)
	{
		vertices[k].position[0] = k == 1 || k == 2 ? width : 0;
		vertices[k].position[1] = k >= 2 ? height : 0;
		vertices[k].color = color;
		vertices[k].color_given = k == 0;
	}
	stream.buffer.id = RD_FRAME_MEMORY;
	stream.offset = offset;
	stream.stride = sizeof(*vertices);
	stream.byte_order = 0;
	stream.pad = 0;
	rd_set_layout(layout);
	rd_set_streams(&stream, 1);
	rd_draw(_rd_primitive_quads, 0, 4);
}

/* the volume's points into the ring; the first one's number there, or -1 */
static long h2_stencil_ring_write(void)
{
	uint32_t bytes = (uint32_t)h2_stencil.volume.triangle_count * 9 * sizeof(float);
	uint32_t how = _rd_map_no_overwrite;
	void *mapped = NULL;
	long first;

	if (h2_stencil.ring_failed || !bytes || bytes > H2_STENCIL_RING_BYTES)
		return -1;
	if (!h2_stencil.ring.id)
	{
		h2_stencil.ring = rd_buffer_make(_rd_buffer_ring, _rd_buffer_vertices, H2_STENCIL_RING_BYTES, NULL);
		if (!h2_stencil.ring.id)
		{
			h2_stencil.ring_failed = TRUE;
			platform_log("halo2.shadows stencil: no vertex buffer; none drawn");
			return -1;
		}
		h2_stencil.ring_used = H2_STENCIL_RING_BYTES;
	}
	/* (each draw after the last in the ring; from its start again, the
	draws made before it reading memory of their own) */
	if (h2_stencil.ring_used + bytes > H2_STENCIL_RING_BYTES)
	{
		h2_stencil.ring_used = 0;
		how = _rd_map_discard;
	}
	if (!rd_buffer_map_as(h2_stencil.ring, _rd_buffer_vertices, h2_stencil.ring_used, bytes, how, &mapped) || !mapped)
		return -1;
	memcpy(mapped, h2_stencil.volume.points, bytes);
	rd_buffer_unmap(h2_stencil.ring, _rd_buffer_vertices);
	first = (long)(h2_stencil.ring_used / (3 * sizeof(float)));
	h2_stencil.ring_used += bytes;
	return first;
}

/* the volume drawn with its faces culled (cull) and the stencil changed by
operation where they are behind what was drawn */
static void h2_stencil_volume_pass(long first, uint32_t cull, uint32_t operation)
{
	rd_set_cull_parts(_rd_cull_mode_bit, cull, 0);
	rd_set_stencil(TRUE, _rd_compare_always, H2_STENCIL_COUNT_BITS, H2_STENCIL_COUNT_BITS, _rd_stencil_keep, operation,
		_rd_stencil_keep);
	rd_draw(_rd_primitive_triangles, (uint32_t)first, (uint32_t)h2_stencil.volume.triangle_count * 3);
}

static void h2_stencil_draw(uint32_t color)
{
	static struct rd_vertex_element const elements[1] =
	{
		{ 0, 0, _rd_vertex_float3, 0, 0, 0 },
	};
	static rd_layout layout;
	static byte const white[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
	struct rd_stream stream;
	long first = h2_stencil_ring_write();

	if (first < 0)
		return;
	if (!layout.id)
		layout = rd_layout_make(elements, 1);
	/* (the stencil as the game's modes leave it: their cache told so) */
	rasterizer_set_stencil_mode(0);
	rd_set_z_bias(0);
	rd_set_depth_bias_amounts(0.0f, 0.0f);

	if (h2_stencil_debug())
	{
		/* (the volumes themselves, faint and added, where they are in front) */
		rasterizer_set_vertex_shader_permutation(H2_STENCIL_DEBUG_SHADER, _rasterizer_vertex_type_debug, 0);
		rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_none, 0);
		rd_set_depth_parts(_rd_depth_test_bit | _rd_depth_write_bit | _rd_depth_compare_bit, TRUE, FALSE,
			_rd_compare_less_equal);
		rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
		rd_set_color_write(0x7);
		rd_set_blend_parts(_rd_blend_enable_bit | _rd_blend_source_bit | _rd_blend_destination_bit | _rd_blend_operation_bit,
			TRUE, _rd_blend_one, _rd_blend_one, _rd_blend_add);
		h2_stencil_pixel_shader();
		{
			static byte const tint[4] = { 0x30, 0x10, 0x00, 0xFF };

			rd_set_vertex_attribute_as(9, _rd_vertex_ubyte4n, tint);
		}
		csmemset(&stream, 0, sizeof(stream));
		stream.buffer = h2_stencil.ring;
		stream.stride = 3 * sizeof(float);
		rd_set_layout(layout);
		rd_set_streams(&stream, 1);
		rd_draw(_rd_primitive_triangles, (uint32_t)first, (uint32_t)h2_stencil.volume.triangle_count * 3);
		return;
	}

	/* the first-person weapon's mark moved up out of the count (bit 0 to 7) */
	rd_set_stencil_reference(H2_STENCIL_KEPT_BIT);
	rd_set_stencil(TRUE, _rd_compare_not_equal, H2_STENCIL_WEAPON_BIT, H2_STENCIL_KEPT_BIT | H2_STENCIL_WEAPON_BIT,
		_rd_stencil_keep, _rd_stencil_keep, _rd_stencil_replace);
	h2_stencil_screen_pass(FALSE, 0);

	/* the count: back faces up and front faces down, where behind */
	rasterizer_set_vertex_shader_permutation(H2_STENCIL_DEBUG_SHADER, _rasterizer_vertex_type_debug, 0);
	rd_set_depth_parts(_rd_depth_test_bit | _rd_depth_write_bit | _rd_depth_compare_bit, TRUE, FALSE, _rd_compare_less);
	rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
	rd_set_blend_parts(_rd_blend_enable_bit, FALSE, 0, 0, 0);
	rd_set_color_write(0);
	h2_stencil_pixel_shader();
	rd_set_vertex_attribute_as(9, _rd_vertex_ubyte4n, white);
	csmemset(&stream, 0, sizeof(stream));
	stream.buffer = h2_stencil.ring;
	stream.stride = 3 * sizeof(float);
	rd_set_layout(layout);
	rd_set_streams(&stream, 1);
	rd_set_stencil_reference(0);
	h2_stencil_volume_pass(first, _rd_cull_counterclockwise, _rd_stencil_increment);
	h2_stencil_volume_pass(first, _rd_cull_clockwise, _rd_stencil_decrement);

	/* the shadow multiplied in where the count is not 0, which clears it */
	rd_set_stencil(TRUE, _rd_compare_not_equal, H2_STENCIL_COUNT_BITS, H2_STENCIL_COUNT_BITS, _rd_stencil_keep,
		_rd_stencil_keep, _rd_stencil_zero);
	h2_stencil_screen_pass(TRUE, color);

	/* the weapon's mark back (bit 7 to 0) */
	rd_set_stencil_reference(H2_STENCIL_WEAPON_BIT);
	rd_set_stencil(TRUE, _rd_compare_not_equal, H2_STENCIL_KEPT_BIT, H2_STENCIL_KEPT_BIT | H2_STENCIL_WEAPON_BIT,
		_rd_stencil_keep, _rd_stencil_keep, _rd_stencil_replace);
	h2_stencil_screen_pass(FALSE, 0);

	rd_set_stencil(FALSE, _rd_compare_always, 0xFF, 0xFF, _rd_stencil_keep, _rd_stencil_keep, _rd_stencil_keep);
	rd_set_stencil_reference(0);
	rd_set_blend_parts(_rd_blend_enable_bit, FALSE, 0, 0, 0);
	rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
	h2_stencil.triangles_drawn += (unsigned long)h2_stencil.volume.triangle_count;
}

/* ---------- public code */

const char *h2_stencil_shadows_unsupported(
	void)
{
#if defined(__ANDROID__)
	/* (computers only: a phone's fill rate isn't made for shadow volumes) */
	return "COMPUTERS ONLY";
#else
	const char *renderer = config_string("display.renderer");

	/* (every renderer but OpenGL is bgfx's: Metal, Vulkan, Direct3D 12,
	bgfx's own OpenGL) */
	return renderer && !strcmp(renderer, "gl") ? "NOT WITH OPENGL" : NULL;
#endif
}

unsigned char h2_stencil_shadows_cast(long object_index, float const center[3], float radius, float const direction[3],
	float const color[3])
{
	uint32_t packed;
	int k;

	if (h2_shadows_active() != _h2_shadows_stencil)
		return FALSE;
	if (h2_stencil_shadows_unsupported() || !halo_ml_renderer_bgfx())
	{
		if (!h2_stencil.other_renderer_said)
		{
			platform_log("halo2.shadows stencil: desktop bgfx only; drawn as \"full\" here");
			h2_stencil.other_renderer_said = TRUE;
		}
		return FALSE;
	}
	/* (as the projected ones: the screen's view alone) */
	if (global_window_parameters.rasterizer_target != 0 || !(radius > 0.0f))
		return TRUE;
	h2_stencil_volume_begin(&h2_stencil.volume);
	h2_stencil_object_add(object_index, 0, direction, center, radius * H2_STENCIL_REACH_RADII,
		radius * h2_stencil_bias());
	if (h2_stencil.volume.failed || h2_stencil.volume.triangle_count <= 0)
		return TRUE;
	packed = 0xFF000000u;
	for (k = 0; k < 3; k++)
	{
		float value = color[k] < 0.0f ? 0.0f : color[k] > 1.0f ? 1.0f : color[k];

		packed |= (uint32_t)(value * 255.0f + 0.5f) << (16 - 8 * k);
	}
	h2_stencil_draw(packed);
	if (!(h2_stencil.casts++ & 0x3FFF))
	{
		platform_log("halo2.shadows stencil: %lu shadows cast, the last %d triangles (%lu drawn in all)", h2_stencil.casts,
			h2_stencil.volume.triangle_count, h2_stencil.triangles_drawn);
	}
	return TRUE;
}
