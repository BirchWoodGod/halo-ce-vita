/*
CE_MODELS.C

Custom Edition maps' models (cache_files.c, Custom Edition maps). Halo PC's
models are gbxmodels (mod2): the Xbox's models (mode) in all but their
geometry, whose parts are larger (local nodes at their end) and whose
vertices and triangle strips are in one block of the map's file, the
vertices uncompressed. When the map's tags load, each gbxmodel becomes a
model as the Xbox's renderer draws it:

  - its geometries' parts are copied into the Xbox's part layout (in the
    map's tag cache, after its resources: ce_resources_allocate);
  - each part's vertices are read from the map, compressed as the Xbox's
    tools compress them (rasterizer.c's rasterizer_model_vertex_compressed:
    normals, binormals and tangents 11:11:10, texture coordinates as 16-bit
    fractions of the model's base map scale, node indices times three, the
    first node's weight a 16-bit fraction; a part with local nodes has its
    vertices' nodes looked up in them), and put in contiguous memory behind
    a Direct3D vertex buffer, as the Xbox's maps' are;
  - its triangle strip is copied into the tag cache behind a Direct3D index
    buffer;
  - its tag becomes a model's (mode).

A part with local nodes names its centroid's nodes by their local index too;
they are looked up in its local nodes, as its vertices' are (the renderer
places a transparent part by its centroid's primary node).

Halo PC's model shaders keep a multipurpose map's masks in other channels
than the Xbox's: the auxiliary (detail) mask, self-illumination, specular and
color change in red, green, blue and alpha, where the Xbox's model shaders
read specular from red, self-illumination from green, color change from blue
and the auxiliary mask from alpha (the cyborg's first-person arms' map,
decoded from both Blood Gulches: the Xbox's red is Halo PC's blue, its blue
Halo PC's alpha). Drawn as they are, the arms' armor took its specular
highlight from the detail mask and its color change from the specular mask,
the plates pale and untinted. Every bitmap a model shader draws as its
multipurpose map is listed (ce_models_bitmap_is_multipurpose), and the
texture cache has the renderer sample its channels from where Halo PC keeps
them (xbox_texture_cache.c, D3DCOMMON_PORT_PC_MULTIPURPOSE; xbox_textures.c,
a texture swizzle). A bitmap a model shader also draws as its base or detail
map keeps its channels, which the renderer has one order of. So does the
multipurpose map of a model shader with MCC's flag for the Xbox's channel
order (bit 6 of its flags, "multipurpose map uses og xbox channel order",
which Halo PC leaves unused): tags made from the Xbox's carry it, their
masks already where the Xbox's model shaders read them. A model shader
drawing such a bitmap as a multipurpose map in Halo PC's order (the fuel rod
gun's first-person metal and the flamethrower's screen use their base map as
their multipurpose map too) draws it from a copy of its bitmap_data that is
listed, with a cache block, a texture and channels of its own
(ce_models_multipurpose_bitmap, rasterizer_xbox_models.c).
*/

#ifdef HALO_CUSTOM_EDITION

#include "cseries.h"
#include "cseries_windows.h"
#include "errors.h"
#include "math/real_math.h"
#include "bitmaps/bitmap_group.h"
#include "rasterizer/rasterizer_geometry.h"
#include "../../../linux/game/ce_map_checks.h"
#include "../../../linux/game/content_sha256.h"

#include <xtl.h>
#include <stdlib.h>
#include <string.h>
#include "../../../linux/game/content_bytes.h"

/* ---------- constants */

enum
{
	/* a model's nodes and geometries, a geometry's parts; the most nodes a
	model has (model_definitions.h's) */
	MODEL_NODES_OFFSET = 0xb8,
	CE_MAXIMUM_MODEL_NODES = 64,
	MODEL_GEOMETRIES_OFFSET = 0xd0,
	GEOMETRY_SIZE = 0x30,
	GEOMETRY_PARTS_OFFSET = 0x24,

	/* a gbxmodel's part, and the Xbox's */
	CE_PART_SIZE = 0x84,
	XBOX_PART_SIZE = 0x68,
	PART_HEADER_SIZE = 0x44, /* flags to the blocks, the same in both */
	PART_CENTROID_PRIMARY_NODE_OFFSET = 0x08,
	PART_CENTROID_SECONDARY_NODE_OFFSET = 0x0a,
	PART_TRIANGLE_BUFFER_OFFSET = 0x44,
	PART_VERTEX_BUFFER_OFFSET = 0x54,
	CE_PART_LOCAL_NODE_COUNT_OFFSET = 0x6b,
	CE_PART_LOCAL_NODES_OFFSET = 0x6c,
	CE_PART_LOCAL_NODES_FLAG = 2,
	/* (model_definitions.h's MAXIMUM_NODES_PER_MODEL_GEOMETRY_PART) */
	CE_PART_MAXIMUM_LOCAL_NODES = 22,
	/* a part's blocks of vertices and triangles, which the Xbox's tools
	leave empty, as Halo PC's do */
	PART_BLOCKS_OFFSET = 0x20,
	PART_BLOCKS_SIZE = 0x24,

	/* shaders (shader_definitions.h's shader_base: its type), and a
	transparent chicago shader's extra flags (rasterizer_xbox_transparent_geometry.c),
	and an extended one's (after its two-stage maps) */
	SHADER_TYPE_OFFSET = 0x24,
	CHICAGO_MAPS_OFFSET = 0x54,
	CHICAGO_EXTRA_FLAGS_OFFSET = 0x60,
	CHICAGO_EXTENDED_TWO_STAGE_MAPS_OFFSET = 0x60,
	CHICAGO_EXTENDED_EXTRA_FLAGS_OFFSET = 0x6c,
	CHICAGO_BLOCK_SIZE = 12,
	CE_SHADER_TYPE_TRANSPARENT_CHICAGO = 6,
	CE_SHADER_TYPE_TRANSPARENT_CHICAGO_EXTENDED = 7,

	/* a model shader's (rasterizer_xbox_models.c) flags, and MCC's flag
	there for a multipurpose map whose channels are the Xbox's (Halo PC
	leaves the bit unused) */
	MODEL_SHADER_FLAGS_OFFSET = 0x28,
	MODEL_SHADER_XBOX_MULTIPURPOSE_FLAG = 0x40,
	/* a model shader's base, multipurpose and detail maps: their tag
	indices */
	MODEL_SHADER_BASE_MAP_INDEX_OFFSET = 0xb0,
	MODEL_SHADER_MULTIPURPOSE_MAP_INDEX_OFFSET = 0xc8,
	MODEL_SHADER_DETAIL_MAP_INDEX_OFFSET = 0xe8,
	/* a bitmap group's bitmaps (bitmap_data) */
	BITMAP_GROUP_BITMAPS_OFFSET = 0x60,
	BITMAP_SIZE = 0x30,

	CE_VERTEX_SIZE = 0x44,
	/* (as many as a window of the model data holds: ce_map_checks.h) */
	CE_WINDOW_VERTICES = CE_MODEL_DATA_WINDOW_SIZE / CE_VERTEX_SIZE,
	CE_WINDOW_INDICES = CE_MODEL_DATA_WINDOW_SIZE / 2,
	XBOX_VERTEX_SIZE = 0x20,
	XBOX_MODEL_VERTEX_TYPE = 5, /* (_rasterizer_vertex_type_model_compressed) */

	/* (the most elements of a block read as the map loads, more than any
	holds: the checks hold them to fewer) */
	CE_LOADED_MAXIMUM_ELEMENTS = 0x10000,
	/* a part's most vertices and triangles (ce_part_check; the conversion
	holds a part to them again, as what loading writes before it may share
	the part's bytes) */
	CE_MAXIMUM_PART_VERTICES = 0xffff,
	CE_MAXIMUM_PART_TRIANGLES = 0xffff - 2,
};

/* ---------- structures */

struct ce_vertex
{
	real position[3];
	real normal[3];
	real binormal[3];
	real tangent[3];
	real texture_coordinates[2];
	short node_indices[2];
	real node_weights[2];
};

struct xbox_vertex
{
	real position[3];
	unsigned long normal;
	unsigned long binormal;
	unsigned long tangent;
	short texture_coordinates[2];
	char node_indices[2];
	short node_weight;
};

/* ---------- prototypes */

unsigned long ce_resources_allocate(unsigned long size);
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
extern int platform_ce_alias;
void *platform_ce_scratch_malloc(size_t size);
void platform_ce_scratch_free(void *address);
#endif
unsigned long ce_resources_free_mark(void);
unsigned long compress_real_vector3d_to_int32_clamp(union real_vector3d const *v);
short compress_real_to_int16_clamp(real z);

/* ---------- globals */

/* the contiguous memory of the map's vertices, freed with it */
static void **ce_vertex_memory;
static long ce_vertex_memory_count;

/* the bitmaps (bitmap_data) model shaders draw as multipurpose maps, whose
channels are Halo PC's */
static void const **ce_multipurpose_bitmaps;
static long ce_multipurpose_bitmap_count;

/* the bitmaps drawn both in Halo PC's multipurpose order and in another
way, each with the copy drawn as the multipurpose map (listed above) */
static struct ce_multipurpose_copy
{
	void const *bitmap;
	void *copy;
} *ce_multipurpose_copies;
static long ce_multipurpose_copy_count;

/* ---------- private code */

/* a component of a unit vector, within [-1, 1] (not a number: 0), as the
compressor asserts it is within a hundredth of */
static real ce_unit_component(
	real value)
{
	if (value != value)
		return 0.0f;
	return value < -1.0f ? -1.0f : value > 1.0f ? 1.0f : value;
}

static unsigned long ce_compress_vector(
	real const *vector)
{
	union real_vector3d v;

	v.i = ce_unit_component(vector[0]);
	v.j = ce_unit_component(vector[1]);
	v.k = ce_unit_component(vector[2]);
	return compress_real_vector3d_to_int32_clamp(&v);
}

/* the vertices of a part's (count of them, at vertex_offset in the model
data) from first on, as many as a window holds: NULL if they could not be
read */
static byte const *ce_model_data_vertices(
	struct ce_model_data *data,
	unsigned long vertex_offset,
	long first,
	long count)
{
	long batch = count - first < CE_WINDOW_VERTICES ? count - first : CE_WINDOW_VERTICES;

	return ce_model_data_at(data, vertex_offset + (unsigned long)first * CE_VERTEX_SIZE,
		(unsigned long)batch * CE_VERTEX_SIZE);
}

/* a vertex's node (its first or its second) as the model's index, as
ce_part_check checks it and ce_part_vertices converts it: none is its first's
(the first none too, the model's first node), then looked up in the part's
local nodes if it has them. One past the model's nodes (an old Halo PC mod's,
which Halo PC's engine skinned to whatever it found there: DehCure's has a
vertex of node 27520 of 38) is its first's again, or the first's the model's
first node, and *repaired is set */
static short ce_vertex_node(
	short const node_indices[2],
	short node,
	byte const *local_nodes,
	byte local_node_count,
	long node_count,
	boolean *repaired)
{
	short node_index = node_indices[node];

	if (node_index < 0)
		node_index = node_indices[0] < 0 ? 0 : node_indices[0];
	if (local_nodes && node_index < local_node_count && node_index < CE_PART_MAXIMUM_LOCAL_NODES)
		node_index = local_nodes[node_index];
	if (node_index >= node_count)
	{
		*repaired = TRUE;
		node_index = node ? ce_vertex_node(node_indices, 0, local_nodes, local_node_count, node_count, repaired) : 0;
	}
	return node_index;
}

/* a part's vertices compressed into contiguous memory behind a new vertex
buffer: the buffer's address, or 0; each vertex with a node past the model's
node_count (ce_vertex_node) counted in *repaired */
static unsigned long ce_part_vertices(
	struct ce_model_data *data,
	unsigned long vertex_offset,
	long count,
	byte const *part,
	long node_count,
	long *repaired)
{
	struct xbox_vertex *vertices;
	unsigned long *buffer = NULL;
	unsigned long buffer_address = ce_resources_allocate(3 * sizeof(unsigned long));
	byte local_node_count = part[CE_PART_LOCAL_NODE_COUNT_OFFSET];
	boolean local_nodes = (*(unsigned long const *)part & CE_PART_LOCAL_NODES_FLAG) && local_node_count;
	byte const *span = NULL;
	long index;

	if (!buffer_address || count <= 0 || count > CE_MAXIMUM_PART_VERTICES)
		return 0;
	vertices = XPhysicalAlloc(count * XBOX_VERTEX_SIZE, -1, 0, PAGE_READWRITE);
	if (!vertices)
		return 0;
	{
		/* (kept, to be freed with the map: a failed realloc keeps the list as
		it was) */
		void **grown = realloc(ce_vertex_memory, (ce_vertex_memory_count + 1) * sizeof(void *));

		if (!grown)
		{
			XPhysicalFree(vertices);
			return 0;
		}
		ce_vertex_memory = grown;
		ce_vertex_memory[ce_vertex_memory_count++] = vertices;
	}
	for (index = 0; index < count; index++)
	{
		/* (copied out: the map's offset need not be aligned, as ce_models_check
		reads it) */
		struct ce_vertex vertex;
		struct ce_vertex const *in = &vertex;
		struct xbox_vertex *out = &vertices[index];
		boolean vertex_repaired = FALSE;
		short node;

		/* (a window's worth of them at a time: ce_map_checks.h) */
		if (index % CE_WINDOW_VERTICES == 0)
		{
			span = ce_model_data_vertices(data, vertex_offset, index, count);
			if (!span)
				return 0;
		}
		csmemcpy(&vertex, span + (index % CE_WINDOW_VERTICES) * CE_VERTEX_SIZE, sizeof(vertex));

		out->position[0] = in->position[0];
		out->position[1] = in->position[1];
		out->position[2] = in->position[2];
		out->normal = ce_compress_vector(in->normal);
		out->binormal = ce_compress_vector(in->binormal);
		out->tangent = ce_compress_vector(in->tangent);
		/* (fractions of the base map scale in both: Halo PC's are not
		multiplied by it, the renderer multiplies both by it; the warthog's
		scale is 2 by 3, its coordinates 0.33 to 1) */
		out->texture_coordinates[0] = compress_real_to_int16_clamp(in->texture_coordinates[0]);
		out->texture_coordinates[1] = compress_real_to_int16_clamp(in->texture_coordinates[1]);
		for (node = 0; node < 2; node++)
		{
			short node_index = ce_vertex_node(in->node_indices, node,
				local_nodes ? part + CE_PART_LOCAL_NODES_OFFSET : NULL, local_node_count, node_count, &vertex_repaired);

			out->node_indices[node] = (char)(node_index * 3);
		}
		if (vertex_repaired)
			(*repaired)++;
		out->node_weight = compress_real_to_int16_clamp(in->node_weights[0]);
	}
	buffer = xbox_pointer(buffer_address);
	buffer[0] = D3DCOMMON_TYPE_VERTEXBUFFER | 1;
	buffer[1] = xbox_address(vertices);
	buffer[2] = 0;
	IDirect3DVertexBuffer8_Register((D3DVertexBuffer *)buffer, NULL);
	return buffer_address;
}

/* a part's triangle strip (count + 2 indices) copied into the tag cache
behind a new index buffer: the buffer's address, or 0. An index past the
part's vertex_count (an old Halo PC mod's, which Halo PC's engine drew with
whatever it found past them: acrophobia's flamethrower has one of vertex 1416
of 985) is made the index before it, or the first vertex at the strip's
start, so that the triangles ending with it repeat a vertex and draw
nothing; each counted in *repaired */
static unsigned long ce_part_triangles(
	struct ce_model_data *data,
	unsigned long index_offset,
	long count,
	long vertex_count,
	unsigned long *strip_address,
	long *repaired)
{
	unsigned long size = (count + 2) * sizeof(word);
	unsigned long indices = ce_resources_allocate(size);
	unsigned long buffer_address = ce_resources_allocate(3 * sizeof(unsigned long));
	unsigned long *buffer;
	unsigned long copied;

	if (!indices || !buffer_address || count < 0 || count > CE_MAXIMUM_PART_TRIANGLES)
		return 0;
	/* (a window's worth at a time: ce_map_checks.h) */
	for (copied = 0; copied < size; copied += CE_MODEL_DATA_WINDOW_SIZE)
	{
		unsigned long chunk = size - copied < CE_MODEL_DATA_WINDOW_SIZE ? size - copied : CE_MODEL_DATA_WINDOW_SIZE;
		byte const *at = ce_model_data_at(data, index_offset + copied, chunk);

		if (!at)
			return 0;
		csmemcpy((byte *)xbox_pointer(indices) + copied, at, chunk);
	}
	{
		byte *strip = (byte *)xbox_pointer(indices);
		long index;

		for (index = 0; index < count + 2; index++)
		{
			word vertex_index;

			memcpy(&vertex_index, strip + index * sizeof(word), sizeof(vertex_index));
			if (vertex_index < vertex_count)
				continue;
			if (index)
				memcpy(&vertex_index, strip + (index - 1) * sizeof(word), sizeof(vertex_index));
			else
				vertex_index = 0;
			memcpy(strip + index * sizeof(word), &vertex_index, sizeof(vertex_index));
			(*repaired)++;
		}
	}
	buffer = xbox_pointer(buffer_address);
	buffer[0] = D3DCOMMON_TYPE_INDEXBUFFER | 1;
	buffer[1] = indices;
	buffer[2] = 0;
	*strip_address = indices;
	return buffer_address;
}

/* a part's centroid node: a local node's index made the model's */
static void ce_part_centroid_node(
	byte *node_index,
	byte const *part)
{
	byte local_node_count = part[CE_PART_LOCAL_NODE_COUNT_OFFSET];
	short index = *(short *)node_index;

	if ((*(unsigned long const *)part & CE_PART_LOCAL_NODES_FLAG) && index >= 0 && index < local_node_count)
		*(short *)node_index = part[CE_PART_LOCAL_NODES_OFFSET + index];
}

/* the bitmap group a tag index names, or NULL */
static byte *ce_bitmap_group(
	void *tag_instances,
	long tag_count,
	long tag_index)
{
	struct ce_tag_instance *instance;

	if (tag_index == -1 || (tag_index & 0xffff) >= tag_count)
		return NULL;
	instance = (struct ce_tag_instance *)((byte *)tag_instances + (tag_index & 0xffff) * CE_TAG_INSTANCE_SIZE);
	if (instance->group_tag != 'bitm' || instance->tag_index != (unsigned long)tag_index || !instance->base_address)
		return NULL;
	return ce_loaded_pointer(instance->base_address, BITMAP_GROUP_BITMAPS_OFFSET + 8);
}

static boolean ce_multipurpose_bitmap_listed(
	void const *bitmap)
{
	long index;

	for (index = 0; index < ce_multipurpose_bitmap_count; index++)
	{
		if (ce_multipurpose_bitmaps[index] == bitmap)
			return TRUE;
	}
	return FALSE;
}

/* a copy of a bitmap a model shader draws as its multipurpose map in Halo
PC's order, which is also drawn another way and so keeps its channels: the
copy has no cache block (it is loaded into one of its own, as a texture of
its own) and is listed once the shaders have all been looked at
(ce_multipurpose_bitmaps_find) */
static void ce_multipurpose_copy_make(
	void const *bitmap)
{
	struct ce_multipurpose_copy *copies;
	struct bitmap_data *copy;

	copies = realloc(ce_multipurpose_copies, (ce_multipurpose_copy_count + 1) * sizeof(*copies));
	if (!copies)
		return;
	ce_multipurpose_copies = copies;
	copy = malloc(sizeof(*copy));
	if (!copy)
		return;
	memcpy(copy, bitmap, sizeof(*copy));
	copy->cache_block_index = NONE;
	copy->base_address = XBOX_NULL;
	copies[ce_multipurpose_copy_count].bitmap = bitmap;
	copies[ce_multipurpose_copy_count].copy = copy;
	ce_multipurpose_copy_count++;
}

/* a bitmap group's bitmaps listed as multipurpose maps (once), or, with
remove, taken off the list: the number listed or taken off */
static long ce_multipurpose_bitmaps_list(
	byte const *bitmap_group,
	boolean remove)
{
	long count = *(long const *)(bitmap_group + BITMAP_GROUP_BITMAPS_OFFSET);
	unsigned long address = *(unsigned long const *)(bitmap_group + BITMAP_GROUP_BITMAPS_OFFSET + 4);
	byte const *bitmaps;
	long changed = 0;
	long index;

	if (count <= 0 || !address)
		return 0;
	bitmaps = count <= CE_LOADED_MAXIMUM_ELEMENTS ? ce_loaded_pointer(address, (unsigned long)count * BITMAP_SIZE) :
		NULL;
	if (!bitmaps)
	{
		ce_contained("a bitmap's %ld bitmaps at %08lx are outside its tag cache", count, address);
		return 0;
	}
	for (index = 0; index < count; index++)
	{
		void const *bitmap = bitmaps + index * BITMAP_SIZE;
		long listed;

		if (remove)
		{
			for (listed = 0; listed < ce_multipurpose_bitmap_count; listed++)
			{
				if (ce_multipurpose_bitmaps[listed] == bitmap)
				{
					ce_multipurpose_bitmaps[listed] = ce_multipurpose_bitmaps[--ce_multipurpose_bitmap_count];
					ce_multipurpose_copy_make(bitmap);
					changed++;
					break;
				}
			}
		}
		else if (!ce_multipurpose_bitmap_listed(bitmap))
		{
			void const **bitmaps = realloc((void *)ce_multipurpose_bitmaps,
				(ce_multipurpose_bitmap_count + 1) * sizeof(void const *));

			if (!bitmaps)
				return changed;
			ce_multipurpose_bitmaps = bitmaps;
			ce_multipurpose_bitmaps[ce_multipurpose_bitmap_count++] = bitmap;
			changed++;
		}
	}
	return changed;
}

/* whether a model shader's multipurpose map is in the Xbox's channel order:
MCC's flag for tags made from the Xbox's */
static boolean ce_model_shader_multipurpose_is_xbox(
	byte const *shader)
{
	return (*(unsigned short const *)(shader + MODEL_SHADER_FLAGS_OFFSET) & MODEL_SHADER_XBOX_MULTIPURPOSE_FLAG) != 0;
}

/* the multipurpose maps of the map's model shaders listed, but for those a
model shader also draws as its base or detail map, or as a multipurpose map
in the Xbox's order: the number listed */
static long ce_multipurpose_bitmaps_find(
	void *tag_instances,
	long tag_count)
{
	long pass, index;
	long kept = 0, xbox_order = 0, xbox_kept = 0;

	/* (the multipurpose maps in Halo PC's order, then the base and detail
	maps and those in the Xbox's order taken off) */
	for (pass = 0; pass < 2; pass++)
	{
		for (index = 0; index < tag_count; index++)
		{
			struct ce_tag_instance *instance = (struct ce_tag_instance *)((byte *)tag_instances +
				index * CE_TAG_INSTANCE_SIZE);
			byte const *shader;
			byte *group;

			if (instance->group_tag != 'soso' || !instance->base_address)
				continue;
			shader = ce_loaded_pointer(instance->base_address, MODEL_SHADER_DETAIL_MAP_INDEX_OFFSET + 4);
			if (!shader)
			{
				ce_contained("model shader %08lx is outside its tag cache", instance->base_address);
				continue;
			}
			if (!pass)
			{
				if (ce_model_shader_multipurpose_is_xbox(shader))
				{
					xbox_order++;
					continue;
				}
				group = ce_bitmap_group(tag_instances, tag_count,
					*(long const *)(shader + MODEL_SHADER_MULTIPURPOSE_MAP_INDEX_OFFSET));
				if (group)
					ce_multipurpose_bitmaps_list(group, FALSE);
				continue;
			}
			if (ce_model_shader_multipurpose_is_xbox(shader))
			{
				group = ce_bitmap_group(tag_instances, tag_count,
					*(long const *)(shader + MODEL_SHADER_MULTIPURPOSE_MAP_INDEX_OFFSET));
				if (group)
					xbox_kept += ce_multipurpose_bitmaps_list(group, TRUE);
			}
			group = ce_bitmap_group(tag_instances, tag_count, *(long const *)(shader + MODEL_SHADER_BASE_MAP_INDEX_OFFSET));
			if (group)
				kept += ce_multipurpose_bitmaps_list(group, TRUE);
			group = ce_bitmap_group(tag_instances, tag_count,
				*(long const *)(shader + MODEL_SHADER_DETAIL_MAP_INDEX_OFFSET));
			if (group)
				kept += ce_multipurpose_bitmaps_list(group, TRUE);
		}
	}
	/* (the copies listed: their bitmaps' addresses are no tag's, so the
	second pass took none of them off) */
	for (index = 0; index < ce_multipurpose_copy_count; index++)
	{
		void const **bitmaps = realloc((void *)ce_multipurpose_bitmaps,
			(ce_multipurpose_bitmap_count + 1) * sizeof(void const *));

		if (!bitmaps)
			break;
		ce_multipurpose_bitmaps = bitmaps;
		ce_multipurpose_bitmaps[ce_multipurpose_bitmap_count++] = ce_multipurpose_copies[index].copy;
	}
	if (kept)
	{
		error(_error_silent, "Custom Edition maps: %ld multipurpose bitmaps also drawn as base or detail maps keep "
			"their channels there (%ld drawn as multipurpose maps from a copy)", kept, ce_multipurpose_copy_count);
	}
	if (xbox_order)
	{
		error(_error_silent, "Custom Edition maps: %ld model shaders flagged with the Xbox's multipurpose order "
			"(%ld of their bitmaps also drawn in Halo PC's keep the Xbox's)", xbox_order, xbox_kept);
	}
	return ce_multipurpose_bitmap_count;
}

/* a map's gbxmodels made models, from its model data (ce_models_tags_loaded) */
static boolean ce_models_convert(
	void *tag_instances,
	long tag_count,
	struct ce_model_data *data)
{
	long models = 0, parts_converted = 0, vertices_repaired = 0, indices_repaired = 0;
	long index;
	/* (the parts made here are all at or above it: a geometry whose parts
	are there was converted already, through another tag of the same model
	or a geometries block two models share, and is not converted again) */
	unsigned long converted = ce_resources_free_mark();

	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance *instance = (struct ce_tag_instance *)((byte *)tag_instances +
			index * CE_TAG_INSTANCE_SIZE);
		byte *model;
		long node_count;
		unsigned long geometry_count, geometries;
		unsigned long geometry;
		byte *geometries_data;

		if (instance->group_tag != 'mod2')
			continue;
		model = ce_loaded_pointer(instance->base_address, MODEL_GEOMETRIES_OFFSET + 8);
		geometry_count = model ? *(unsigned long *)(model + MODEL_GEOMETRIES_OFFSET) : 0;
		geometries = model ? *(unsigned long *)(model + MODEL_GEOMETRIES_OFFSET + 4) : 0;
		/* (its nodes, 1 to CE_MAXIMUM_MODEL_NODES as checked) */
		node_count = model ? *(long *)(model + MODEL_NODES_OFFSET) : 0;
		if (node_count <= 0 || node_count > CE_MAXIMUM_MODEL_NODES)
			node_count = CE_MAXIMUM_MODEL_NODES;
		/* (its geometries, each one's parts written: in the tag cache, and
		none over its tag header or tag index, ce_map_checks.h) */
		geometries_data = geometry_count <= CE_LOADED_MAXIMUM_ELEMENTS ?
			ce_loaded_pointer(geometries, geometry_count * GEOMETRY_SIZE) : NULL;
		if (!model || (geometry_count && (!geometries_data ||
			!ce_tags_writable(geometries_data, geometry_count * GEOMETRY_SIZE))))
		{
			ce_contained("model %08lx's %lu geometries at %08lx are outside its tag cache", instance->base_address,
				geometry_count, geometries);
			continue;
		}
		for (geometry = 0; geometry < geometry_count; geometry++)
		{
			byte *geometry_data = geometries_data + geometry * GEOMETRY_SIZE;
			unsigned long part_count = *(unsigned long *)(geometry_data + GEOMETRY_PARTS_OFFSET);
			unsigned long ce_parts_address = *(unsigned long *)(geometry_data + GEOMETRY_PARTS_OFFSET + 4);
			byte const *ce_parts;
			unsigned long xbox_parts_address;
			unsigned long part;

			if (part_count && converted && ce_parts_address >= converted)
				continue;
			ce_parts = part_count <= CE_LOADED_MAXIMUM_ELEMENTS ?
				ce_loaded_pointer(ce_parts_address, part_count * CE_PART_SIZE) : NULL;
			if (part_count && !ce_parts)
			{
				ce_contained("a geometry's %lu parts at %08lx are outside its tag cache", part_count,
					ce_parts_address);
				continue;
			}
			xbox_parts_address = part_count ? ce_resources_allocate(part_count * XBOX_PART_SIZE) : 0;
			if (part_count && !xbox_parts_address)
			{
				error(_error_silent, "Custom Edition maps: no room for the models' parts");
				return FALSE;
			}
			for (part = 0; part < part_count; part++)
			{
				byte const *ce_part = ce_parts + part * CE_PART_SIZE;
				byte *xbox_part = (byte *)xbox_pointer(xbox_parts_address) + part * XBOX_PART_SIZE;
				short triangle_type = *(short const *)(ce_part + PART_TRIANGLE_BUFFER_OFFSET);
				long triangle_count = *(long const *)(ce_part + PART_TRIANGLE_BUFFER_OFFSET + 4);
				unsigned long triangle_offset = *(unsigned long const *)(ce_part + PART_TRIANGLE_BUFFER_OFFSET + 8);
				long vertex_count = *(long const *)(ce_part + PART_VERTEX_BUFFER_OFFSET + 4);
				unsigned long vertex_offset = *(unsigned long const *)(ce_part + PART_VERTEX_BUFFER_OFFSET + 16);
				unsigned long strip = 0;

				csmemset(xbox_part, 0, XBOX_PART_SIZE);
				csmemcpy(xbox_part, ce_part, PART_HEADER_SIZE);
				csmemset(xbox_part + PART_BLOCKS_OFFSET, 0, PART_BLOCKS_SIZE);
				ce_part_centroid_node(xbox_part + PART_CENTROID_PRIMARY_NODE_OFFSET, ce_part);
				ce_part_centroid_node(xbox_part + PART_CENTROID_SECONDARY_NODE_OFFSET, ce_part);
				/* the triangle buffer: type, count, the strip, its index buffer */
				*(short *)(xbox_part + PART_TRIANGLE_BUFFER_OFFSET) = triangle_type;
				*(long *)(xbox_part + PART_TRIANGLE_BUFFER_OFFSET + 4) = triangle_count;
				*(unsigned long *)(xbox_part + PART_TRIANGLE_BUFFER_OFFSET + 12) =
					ce_part_triangles(data, data->vertex_data_size + triangle_offset, triangle_count, vertex_count, &strip,
						&indices_repaired);
				*(unsigned long *)(xbox_part + PART_TRIANGLE_BUFFER_OFFSET + 8) = strip;
				/* the vertex buffer: type, count, its vertices */
				*(short *)(xbox_part + PART_VERTEX_BUFFER_OFFSET) = XBOX_MODEL_VERTEX_TYPE;
				*(long *)(xbox_part + PART_VERTEX_BUFFER_OFFSET + 4) = vertex_count;
				*(unsigned long *)(xbox_part + PART_VERTEX_BUFFER_OFFSET + 16) =
					ce_part_vertices(data, vertex_offset, vertex_count, ce_part, node_count, &vertices_repaired);
				parts_converted++;
			}
			*(unsigned long *)(geometry_data + GEOMETRY_PARTS_OFFSET + 4) = xbox_parts_address;
		}
		instance->group_tag = 'mode';
		models++;
	}
	/* (an old Halo PC mod's repairs alone, so that other maps' line is as it
	was) */
	if (vertices_repaired | indices_repaired)
	{
		error(_error_silent, "Custom Edition maps: %ld gbxmodels made models (%ld parts); %ld vertices skinned past "
			"their model's nodes given their first node, %ld strip indices past their part's vertices made the one "
			"before", models, parts_converted, vertices_repaired, indices_repaired);
	}
	else
		error(_error_silent, "Custom Edition maps: %ld gbxmodels made models (%ld parts)", models, parts_converted);
	return TRUE;
}

/* the same, writing nothing over the map's tag header or tag index
(ce_map_checks.h) */
static boolean ce_models_convert_guarded(
	void *tag_instances,
	long tag_count,
	struct ce_model_data *data)
{
	boolean converted;

	ce_tags_guard_begin_loaded(tag_instances, tag_count);
	converted = ce_models_convert(tag_instances, tag_count, data);
	ce_tags_guard_end();
	return converted;
}

/* the model data's memory (ce_model_data_begin): on a 64 MB console, while a
map loads, of what the load borrows */
static void *ce_model_data_malloc(
	unsigned long size)
{
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
	if (platform_ce_alias)
		return platform_ce_scratch_malloc(size);
#endif
	return system_malloc(size);
}

static void ce_model_data_free(
	void *address)
{
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
	if (platform_ce_alias)
	{
		platform_ce_scratch_free(address);
		return;
	}
#endif
	system_free(address);
}

#ifdef HALO_CONSOLE_CE_MODEL_DATA_WINDOWS
short cache_file_read(long tag_index, long offset, long size, void *buffer, boolean *completion_flag_reference,
	boolean blocking);

/* a window of the model data read from the map, as cache_files.c reads the
rest of it (context: the model data's offset in the file) */
static boolean ce_model_data_cache_read(
	void *context,
	unsigned long offset,
	void *buffer,
	unsigned long size)
{
	boolean read_complete = FALSE;

	cache_file_read(NONE, (long)(*(unsigned long const *)context + offset), (long)size, buffer, &read_complete,
		TRUE);
	while (!*(volatile boolean *)&read_complete)
		SwitchToThread();
	/* (the cache thread's data, after its flag: cache_files.h's
	CACHE_FILE_READ_SEEN) */
	__atomic_thread_fence(__ATOMIC_ACQUIRE);
	return TRUE;
}
#endif

/* ---------- public code */

byte const *ce_model_data_at(
	struct ce_model_data *data,
	unsigned long offset,
	unsigned long size)
{
	short which;
	unsigned long length;

	/* (the model data whole: only within it) */
	if (data->whole)
		return offset <= data->size && size <= data->size - offset ? data->whole + offset : NULL;
	/* (the vertices' window, or the strips') */
	which = offset >= data->vertex_data_size;
	if (offset >= data->window_offsets[which] && offset - data->window_offsets[which] <= data->window_sizes[which] &&
		size <= data->window_sizes[which] - (offset - data->window_offsets[which]))
	{
		return data->windows + which * CE_MODEL_DATA_WINDOW_SIZE + (offset - data->window_offsets[which]);
	}
	/* (moved on, to just what was asked for: the parts are checked and made
	in the order of their tags, not of the file, so reading on past it gains
	nothing; the Halo 2 maps' 1500 reads are their 16 MB) */
	data->window_sizes[which] = 0;
	if (offset > data->size || size > CE_MODEL_DATA_WINDOW_SIZE || size > data->size - offset)
		return NULL;
	length = size;
	if (!data->read(data->context, offset, data->windows + which * CE_MODEL_DATA_WINDOW_SIZE, length))
		return NULL;
	data->window_offsets[which] = offset;
	data->window_sizes[which] = length;
	return data->windows + which * CE_MODEL_DATA_WINDOW_SIZE;
}

boolean ce_model_data_begin(
	struct ce_model_data *data)
{
	if (data->whole)
		return TRUE;
	data->window_sizes[0] = data->window_sizes[1] = 0;
	/* (whole, in one read, if there is room for it) */
	data->held = ce_model_data_malloc(data->size ? data->size : 1);
	if (data->held)
	{
		if (data->read(data->context, 0, data->held, data->size))
		{
			data->whole = data->held;
			return TRUE;
		}
		ce_model_data_free(data->held);
		data->held = NULL;
	}
	else
	{
		error(_error_silent, "Custom Edition maps: no room for the model data whole (%lu bytes): read in parts",
			data->size);
	}
	data->windows = ce_model_data_malloc(2 * CE_MODEL_DATA_WINDOW_SIZE);
	return data->windows != NULL;
}

boolean ce_model_data_digest(
	struct ce_model_data *data,
	byte digest[CE_DIGEST_SIZE],
	unsigned long *crc)
{
	struct content_sha256 context;
	unsigned long offset = 0;

	content_sha256_begin(&context);
	while (offset < data->size)
	{
		unsigned long chunk = MIN(data->size - offset, (unsigned long)CE_MODEL_DATA_WINDOW_SIZE);
		byte const *at;

		if (data->whole)
			at = data->whole + offset;
		else
		{
			/* (the first window's, which is then moved on) */
			data->window_sizes[0] = 0;
			if (!data->read(data->context, offset, data->windows, chunk))
				return FALSE;
			at = data->windows;
		}
		content_sha256_add(&context, at, chunk);
		if (crc)
			*crc = ce_map_crc32_add(*crc, at, chunk);
		offset += chunk;
	}
	content_sha256_end(&context, digest);
	return TRUE;
}

void ce_model_data_end(
	struct ce_model_data *data)
{
	if (data->held)
	{
		ce_model_data_free(data->held);
		data->held = NULL;
		data->whole = NULL;
	}
	if (data->windows)
	{
		ce_model_data_free(data->windows);
		data->windows = NULL;
	}
}

/* a Custom Edition map's tags and resources loaded (cache_files.c): its
gbxmodels made models; model_data its model data block (the vertices,
vertex_data_size bytes, then the triangles), model_data_size bytes */
boolean ce_models_tags_loaded(
	void *tag_instances,
	long tag_count,
	byte const *model_data,
	unsigned long vertex_data_size,
	unsigned long model_data_size)
{
	struct ce_model_data data;

	memset(&data, 0, sizeof(data));
	data.whole = model_data;
	data.size = model_data_size;
	data.vertex_data_size = vertex_data_size;
	/* (only as it was checked: ce_map_checks.c) */
	{
		byte digest[CE_DIGEST_SIZE];

		if (CE_MAP_HASHED &&
			(!ce_model_data_digest(&data, digest, NULL) || !ce_map_loaded_model_data_unchanged(digest)))
		{
			return FALSE;
		}
	}
	return ce_models_convert_guarded(tag_instances, tag_count, &data);
}

#ifdef HALO_CONSOLE_CE_MODEL_DATA_WINDOWS
/* the same, the model data (size bytes at file_offset in the map) read as
it is used (whole, or through windows: ce_map_checks.h); FALSE if there was
no memory even for the windows */
boolean ce_models_tags_loaded_read(
	void *tag_instances,
	long tag_count,
	unsigned long file_offset,
	unsigned long size,
	unsigned long vertex_data_size)
{
	struct ce_model_data data;
	boolean converted;

	memset(&data, 0, sizeof(data));
	data.size = size;
	data.vertex_data_size = vertex_data_size;
	data.read = ce_model_data_cache_read;
	data.context = &file_offset;
	if (!ce_model_data_begin(&data))
		return FALSE;
	/* (only as it was checked: ce_map_checks.c) */
	{
		byte digest[CE_DIGEST_SIZE];

		if (CE_MAP_HASHED &&
			(!ce_model_data_digest(&data, digest, NULL) || !ce_map_loaded_model_data_unchanged(digest)))
		{
			ce_model_data_end(&data);
			return FALSE;
		}
	}
	converted = ce_models_convert_guarded(tag_instances, tag_count, &data);
	ce_model_data_end(&data);
	return converted;
}
#endif

/* a Custom Edition map's shaders made the Xbox's (cache_files.c): Halo PC
added a shader type after transparent chicago (7, transparent chicago
extended, scex), so its later types are one more than the Xbox's (water 8,
glass 9, meter 10, plasma 11; the Xbox's 7 to 10). Each type is put back;
each extended chicago shader becomes a chicago one (schi): its four-stage
maps are where a chicago shader's maps are, and its extra flags move up to
where a chicago shader's are. Its two-stage maps are what Halo PC drew on
graphics cards of two texture stages, and where it has no four-stage maps,
on every card: there, they are its maps (as MCC's are, mcc_tags.c), not
nothing drawn. Elsewhere they are not needed, and are let go */
void ce_shaders_tags_loaded(
	void *tag_instances,
	long tag_count)
{
	long extended = 0, shifted = 0, two_stage = 0;
	long index;

	ce_tags_guard_begin_loaded(tag_instances, tag_count);
	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance *instance = (struct ce_tag_instance *)((byte *)tag_instances +
			index * CE_TAG_INSTANCE_SIZE);
		byte *shader;
		short *type;

		if (instance->group_tag != 'scex' && instance->parent_group_tags[0] != 'shdr' &&
			instance->parent_group_tags[1] != 'shdr')
		{
			continue;
		}
		/* (in the tag cache, and written nowhere over its tag header or
		tag index: ce_map_checks.h) */
		shader = ce_loaded_pointer(instance->base_address, CHICAGO_EXTENDED_EXTRA_FLAGS_OFFSET + 4);
		if (!shader)
		{
			ce_contained("shader %08lx is outside its tag cache", instance->base_address);
			continue;
		}
		if (!ce_tags_writable(shader + SHADER_TYPE_OFFSET, sizeof(short)) ||
			(instance->group_tag == 'scex' &&
				!ce_tags_writable(shader + CHICAGO_MAPS_OFFSET,
					CHICAGO_EXTENDED_EXTRA_FLAGS_OFFSET - CHICAGO_MAPS_OFFSET)))
		{
			continue;
		}
		type = (short *)(shader + SHADER_TYPE_OFFSET);
		if (instance->group_tag == 'scex')
		{
			unsigned long extra_flags = *(unsigned long *)(shader + CHICAGO_EXTENDED_EXTRA_FLAGS_OFFSET);

			/* (its two-stage maps where it has no four-stage ones: a block
			of the same maps, checked as its own by Halo PC's tag schema,
			tag_schema_render.c) */
			if (*(long *)(shader + CHICAGO_MAPS_OFFSET) <= 0 &&
				*(long *)(shader + CHICAGO_EXTENDED_TWO_STAGE_MAPS_OFFSET) > 0)
			{
				memcpy(shader + CHICAGO_MAPS_OFFSET, shader + CHICAGO_EXTENDED_TWO_STAGE_MAPS_OFFSET,
					CHICAGO_BLOCK_SIZE);
				two_stage++;
			}
			/* (and where a chicago shader's flags and padding are, its flags
			and nothing of its two-stage maps' block) */
			memset(shader + CHICAGO_EXTRA_FLAGS_OFFSET, 0,
				CHICAGO_EXTENDED_EXTRA_FLAGS_OFFSET - CHICAGO_EXTRA_FLAGS_OFFSET);
			*(unsigned long *)(shader + CHICAGO_EXTRA_FLAGS_OFFSET) = extra_flags;
			*type = CE_SHADER_TYPE_TRANSPARENT_CHICAGO;
			instance->group_tag = 'schi';
			instance->parent_group_tags[0] = 'shdr';
			instance->parent_group_tags[1] = 0xffffffff;
			extended++;
		}
		else if (*type > CE_SHADER_TYPE_TRANSPARENT_CHICAGO_EXTENDED)
		{
			(*type)--;
			shifted++;
		}
	}
	ce_tags_guard_end();
	error(_error_silent, "Custom Edition maps: %ld extended chicago shaders made chicago ones, %ld shader types moved",
		extended, shifted);
	error(_error_silent, "Custom Edition maps: %ld extended chicago shaders with no four-stage maps drawn with their "
		"two-stage maps", two_stage);
	error(_error_silent, "Custom Edition maps: %ld multipurpose bitmaps sampled in Halo PC's channels",
		ce_multipurpose_bitmaps_find(tag_instances, tag_count));
}

/* the map unloaded (cache_files.c): its models' vertices freed, no bitmaps
multipurpose maps */
void ce_models_tags_unloaded(
	void)
{
	long index;

	for (index = 0; index < ce_vertex_memory_count; index++)
		XPhysicalFree(ce_vertex_memory[index]);
	if (ce_vertex_memory)
		free(ce_vertex_memory);
	ce_vertex_memory = NULL;
	ce_vertex_memory_count = 0;
	if ((void *)ce_multipurpose_bitmaps)
		free((void *)ce_multipurpose_bitmaps);
	ce_multipurpose_bitmaps = NULL;
	ce_multipurpose_bitmap_count = 0;
	/* (after the texture cache closed, which wrote to the copies it had
	loaded: scenario_tags_unload) */
	for (index = 0; index < ce_multipurpose_copy_count; index++)
		free(ce_multipurpose_copies[index].copy);
	/* (none made: the debug allocator refuses a NULL) */
	if (ce_multipurpose_copies)
		free(ce_multipurpose_copies);
	ce_multipurpose_copies = NULL;
	ce_multipurpose_copy_count = 0;
}

/* whether a bitmap (bitmap_data) of the map loaded is a Custom Edition model
shader's multipurpose map, its channels Halo PC's (xbox_texture_cache.c) */
boolean ce_models_bitmap_is_multipurpose(
	void const *bitmap)
{
	return ce_multipurpose_bitmap_listed(bitmap);
}

/* the copy of a bitmap to draw as a model shader's multipurpose map in Halo
PC's order (rasterizer_xbox_models.c), or NULL to draw the bitmap itself: a
copy for each bitmap also drawn another way (ce_multipurpose_copy_make) */
void const *ce_models_multipurpose_bitmap(
	void const *bitmap)
{
	long index;

	for (index = 0; index < ce_multipurpose_copy_count; index++)
	{
		if (ce_multipurpose_copies[index].bitmap == bitmap)
			return ce_multipurpose_copies[index].copy;
	}
	return NULL;
}

/* ---------- checks (ce_map_checks.c) */

enum
{
	/* a gbxmodel (model_definitions.h's model: the Xbox's, but for its parts) */
	MODEL_HEADER_SIZE = 0xe8,
	MODEL_MARKERS_OFFSET = 0xac,
	MODEL_REGIONS_OFFSET = 0xc4,
	MODEL_SHADERS_OFFSET = 0xdc,
	MODEL_MARKER_SIZE = 0x40,
	MODEL_MARKER_INSTANCES_OFFSET = 0x34,
	MODEL_MARKER_INSTANCE_SIZE = 0x20,
	MODEL_NODE_SIZE = 0x9c,
	MODEL_NODE_LINKS_OFFSET = 0x20,
	MODEL_REGION_SIZE = 0x4c,
	MODEL_REGION_PERMUTATIONS_OFFSET = 0x40,
	MODEL_PERMUTATION_SIZE = 0x58,
	MODEL_PERMUTATION_GEOMETRIES_OFFSET = 0x40,
	MODEL_SHADER_SIZE = 0x20,
	/* (model_definitions.h's maximums; the renderer skins a model's first
	43 nodes: rasterizer.h's RASTERIZER_MAXIMUM_NODES_PER_MODEL, models.c) */
	CE_MAXIMUM_SKINNED_NODES = 43,
	CE_MAXIMUM_MODEL_MARKERS = 256,
	CE_MAXIMUM_MARKER_INSTANCES = 32,
	CE_MAXIMUM_MODEL_REGIONS = 32,
	CE_MAXIMUM_REGION_PERMUTATIONS = 32,
	CE_MAXIMUM_MODEL_GEOMETRIES = 256,
	CE_MAXIMUM_GEOMETRY_PARTS = 32,
	/* (the tools' 32, but the game reads a model's shaders only through
	their block, by its parts' shader indices, checked below: Halo PC's
	engine took more, h3_foundry's spartan has 56; a part's index is a short) */
	CE_MAXIMUM_MODEL_SHADERS = 0x7fff,
	CE_PART_SHADER_INDEX_OFFSET = 0x04,
	CE_PART_PREVIOUS_PART_OFFSET = 0x06,
	CE_PART_NEXT_PART_OFFSET = 0x07,
	CE_PART_CENTROID_NODES_OFFSET = 0x08,
	CE_TRIANGLE_BUFFER_PRECOMPILED_STRIP = 1,
	/* (the room ce_models_tags_loaded takes of the tag cache: 16-byte
	aligned) */
	CE_BUFFER_HEADER_ROOM = 16,
	/* shaders' groups and types, Halo PC's (shader_definitions.h, with
	transparent chicago extended at 7) */
	CE_SHADER_GROUP = 'shdr',
	CE_SHADER_SIZE = 0x70,
};

#define CE_ALIGNED(size) (((size) + 15) & ~15UL)

/* (the most one allocation of a model's conversion takes, which the check
leaves room for: ce_map_checks.h) */
typedef char verify_ce_largest_conversion_allocation[
	CE_ALIGNED((CE_MAXIMUM_PART_TRIANGLES + 2) * 2) <= CE_LARGEST_CONVERSION_ALLOCATION &&
	CE_ALIGNED(CE_MAXIMUM_GEOMETRY_PARTS * XBOX_PART_SIZE) <= CE_LARGEST_CONVERSION_ALLOCATION ? 1 : -1];

static boolean ce_is_shader(
	struct ce_tag_instance const *instance)
{
	return instance->group_tag == 'scex' || instance->group_tag == CE_SHADER_GROUP ||
		instance->parent_group_tags[0] == CE_SHADER_GROUP || instance->parent_group_tags[1] == CE_SHADER_GROUP;
}

/* a model's nodes: few enough to skin, and a tree, each node's parent
before it and its child and next sibling after it (so that walking it ends) */
static boolean ce_model_nodes_check(
	struct ce_image const *image,
	byte const *model,
	char const *name,
	long *node_count)
{
	byte *nodes;
	long index;

	if (!ce_image_block(image, model + MODEL_NODES_OFFSET, MODEL_NODE_SIZE, CE_MAXIMUM_MODEL_NODES, name,
		node_count, &nodes))
	{
		return FALSE;
	}
	if (!*node_count)
		return ce_refuse("model %s has no nodes", name);
	for (index = 0; index < *node_count; index++)
	{
		byte const *node = nodes + index * MODEL_NODE_SIZE;
		short link;

		for (link = 0; link < 3; link++)
		{
			short linked = ce_read_short(node + MODEL_NODE_LINKS_OFFSET + link * sizeof(short));

			if (linked != NONE && (linked < 0 || linked >= *node_count))
				return ce_refuse("model %s: node %ld is linked to node %d of %ld", name, index, linked, *node_count);
		}
	}
	/* (from the first node, by children and siblings, no node reached
	twice: walking the nodes ends) */
	{
		boolean reached[CE_MAXIMUM_MODEL_NODES] = { 0 };
		short stack[2 * CE_MAXIMUM_MODEL_NODES + 1];
		long stack_count = 0;

		stack[stack_count++] = 0;
		while (stack_count)
		{
			short node_index = stack[--stack_count];
			byte const *node = nodes + node_index * MODEL_NODE_SIZE;
			short next_sibling = ce_read_short(node + MODEL_NODE_LINKS_OFFSET);
			short first_child = ce_read_short(node + MODEL_NODE_LINKS_OFFSET + 2);

			if (reached[node_index])
				return ce_refuse("model %s: node %d is reached twice from the first", name, node_index);
			reached[node_index] = TRUE;
			if (next_sibling != NONE)
				stack[stack_count++] = next_sibling;
			if (first_child != NONE)
				stack[stack_count++] = first_child;
		}
	}
	return TRUE;
}

/* a part's strip and vertices: in the model data, each index one of its
vertices, each vertex's nodes the model's and among those the renderer skins
(a model of more nodes, a first-person weapon's with the arms' and its own,
is drawn with its first CE_MAXIMUM_SKINNED_NODES: models.c); the room its
conversion takes */
static boolean ce_part_check(
	byte const *part,
	char const *name,
	long node_count,
	struct ce_model_data *data,
	unsigned long *bytes)
{
	unsigned long model_data_size = data->size;
	unsigned long vertex_data_size = data->vertex_data_size;
	short triangle_type = ce_read_short(part + PART_TRIANGLE_BUFFER_OFFSET);
	long triangle_count = content_s32(part + PART_TRIANGLE_BUFFER_OFFSET + 4);
	unsigned long triangle_offset = (unsigned long)content_s32(part + PART_TRIANGLE_BUFFER_OFFSET + 8);
	long vertex_count = content_s32(part + PART_VERTEX_BUFFER_OFFSET + 4);
	unsigned long vertex_offset = (unsigned long)content_s32(part + PART_VERTEX_BUFFER_OFFSET + 16);
	byte local_node_count = part[CE_PART_LOCAL_NODE_COUNT_OFFSET];
	boolean local_nodes = (content_s32(part) & CE_PART_LOCAL_NODES_FLAG) && local_node_count;
	unsigned long index_count;
	byte const *span = NULL;
	long index;

	if (triangle_type != CE_TRIANGLE_BUFFER_PRECOMPILED_STRIP || triangle_count < 0 ||
		triangle_count > CE_MAXIMUM_PART_TRIANGLES)
	{
		return ce_refuse("model %s: a part's triangles (%ld, of type %d) are not a strip", name, triangle_count,
			triangle_type);
	}
	if (vertex_count < 0 || vertex_count > CE_MAXIMUM_PART_VERTICES)
		return ce_refuse("model %s: a part has %ld vertices", name, vertex_count);
	index_count = (unsigned long)triangle_count + 2;
	if (!ce_range_within(vertex_offset, (unsigned long)vertex_count * CE_VERTEX_SIZE, vertex_data_size) ||
		triangle_offset > model_data_size ||
		!ce_range_within(vertex_data_size, index_count * sizeof(word), model_data_size) ||
		!ce_range_within(triangle_offset, index_count * sizeof(word), model_data_size - vertex_data_size))
	{
		return ce_refuse("model %s: a part's vertices or strip are not in the model data", name);
	}
	if (local_nodes && local_node_count > CE_PART_MAXIMUM_LOCAL_NODES)
		return ce_refuse("model %s: a part has %d local nodes", name, local_node_count);
	for (index = 0; local_nodes && index < local_node_count; index++)
	{
		if (part[CE_PART_LOCAL_NODES_OFFSET + index] >= node_count)
			return ce_refuse("model %s: a part's local node %ld is node %d", name, index,
				part[CE_PART_LOCAL_NODES_OFFSET + index]);
	}
	/* (the strip, used whole by the renderer: every index one of the
	part's vertices) */
	for (index = 0; index < (long)index_count; index++)
	{
		word vertex_index;

		/* (a window's worth of them at a time: ce_map_checks.h) */
		if (index % CE_WINDOW_INDICES == 0)
		{
			long batch = (long)index_count - index < CE_WINDOW_INDICES ? (long)index_count - index : CE_WINDOW_INDICES;

			span = ce_model_data_at(data, vertex_data_size + triangle_offset + index * sizeof(word),
				(unsigned long)batch * sizeof(word));
			if (!span)
				return ce_refuse("model %s: its model data could not be read", name);
		}
		memcpy(&vertex_index, span + (index % CE_WINDOW_INDICES) * sizeof(word), sizeof(vertex_index));
		/* (one past the part's vertices is repaired as the strip is
		converted, ce_part_triangles: a part of none, which has no vertex to
		make it, is dropped before this, ce_repairs.c, unless it could not
		be written) */
		if (!vertex_count)
			return ce_refuse("model %s: a part's strip names vertex %u of %ld", name, vertex_index, vertex_count);
	}
	/* (each vertex's nodes, as ce_part_vertices finds them) */
	for (index = 0; index < vertex_count; index++)
	{
		struct ce_vertex vertex;
		short node;

		if (index % CE_WINDOW_VERTICES == 0)
		{
			span = ce_model_data_vertices(data, vertex_offset, index, vertex_count);
			if (!span)
				return ce_refuse("model %s: its model data could not be read", name);
		}
		memcpy(&vertex, span + (index % CE_WINDOW_VERTICES) * CE_VERTEX_SIZE, sizeof(vertex));
		for (node = 0; node < 2; node++)
		{
			/* (one past the model's nodes is repaired, as ce_part_vertices
			repairs it) */
			boolean repaired = FALSE;
			short node_index = ce_vertex_node(vertex.node_indices, node,
				local_nodes ? part + CE_PART_LOCAL_NODES_OFFSET : NULL, local_node_count, node_count, &repaired);

			if (node_index >= CE_MAXIMUM_SKINNED_NODES)
			{
				return ce_refuse("model %s: a vertex is skinned to node %d, past the %d nodes the renderer skins "
					"(not supported)", name, node_index, CE_MAXIMUM_SKINNED_NODES);
			}
		}
	}
	if (!ce_room_add(bytes, CE_ALIGNED(index_count * sizeof(word)) + 2 * CE_BUFFER_HEADER_ROOM, "its models"))
		return FALSE;
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
	/* (on a 64 MB console its vertices are in the tag cache too: port/xbox's
	xbox_ce_files.c) */
	if (platform_ce_alias && !ce_room_add(bytes, CE_ALIGNED((unsigned long)vertex_count * XBOX_VERTEX_SIZE),
		"its models"))
	{
		return FALSE;
	}
#endif
	return TRUE;
}

/* every gbxmodel of a map being checked: its blocks in the tags, its
indices each naming one of what it indexes, its parts' strips and vertices
in the model data; the room their conversion takes of the tag cache in
*bytes (ce_models_tags_loaded) */
boolean ce_models_check(
	struct ce_image const *image,
	void const *tag_instances,
	long tag_count,
	struct ce_model_data *data,
	unsigned long *bytes)
{
	long index;

	*bytes = 0;
	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance const *instance = (struct ce_tag_instance const *)((byte const *)tag_instances +
			index * CE_TAG_INSTANCE_SIZE);
		char const *name;
		byte *model, *markers, *regions, *geometries, *shaders;
		long node_count, marker_count, region_count, geometry_count, shader_count, item;

		if (instance->group_tag != 'mod2')
			continue;
		name = ce_image_tag_name(image, instance);
		model = ce_image_pointer(image, instance->base_address, MODEL_HEADER_SIZE);
		if (!model)
			return ce_refuse("model %s is not in the tags", name);
		if (!ce_model_nodes_check(image, model, name, &node_count) ||
			!ce_image_block(image, model + MODEL_MARKERS_OFFSET, MODEL_MARKER_SIZE, CE_MAXIMUM_MODEL_MARKERS, name,
				&marker_count, &markers) ||
			!ce_image_block(image, model + MODEL_REGIONS_OFFSET, MODEL_REGION_SIZE, CE_MAXIMUM_MODEL_REGIONS, name,
				&region_count, &regions) ||
			!ce_image_block(image, model + MODEL_GEOMETRIES_OFFSET, GEOMETRY_SIZE, CE_MAXIMUM_MODEL_GEOMETRIES, name,
				&geometry_count, &geometries) ||
			!ce_image_block(image, model + MODEL_SHADERS_OFFSET, MODEL_SHADER_SIZE, CE_MAXIMUM_MODEL_SHADERS, name,
				&shader_count, &shaders))
		{
			return FALSE;
		}
		/* (the shaders: each a shader's tag, as tag_get asserts) */
		for (item = 0; item < shader_count; item++)
		{
			unsigned long shader_index = (unsigned long)content_s32(shaders + item * MODEL_SHADER_SIZE + 0xc);
			struct ce_tag_instance const *shader = (struct ce_tag_instance const *)((byte const *)tag_instances +
				(shader_index & 0xffff) * CE_TAG_INSTANCE_SIZE);

			if ((shader_index & 0xffff) >= (unsigned long)tag_count || shader->tag_index != shader_index ||
				!ce_is_shader(shader))
			{
				return ce_refuse("model %s: shader %ld is not a shader (%08lx)", name, item, shader_index);
			}
		}
		/* (the markers' instances: of the model's nodes and regions) */
		for (item = 0; item < marker_count; item++)
		{
			byte *instances;
			long instance_count, instance_index;

			if (!ce_image_block(image, markers + item * MODEL_MARKER_SIZE + MODEL_MARKER_INSTANCES_OFFSET,
				MODEL_MARKER_INSTANCE_SIZE, CE_MAXIMUM_MARKER_INSTANCES, name, &instance_count, &instances))
			{
				return FALSE;
			}
			for (instance_index = 0; instance_index < instance_count; instance_index++)
			{
				byte const *marker = instances + instance_index * MODEL_MARKER_INSTANCE_SIZE;

				if (marker[0] >= region_count || marker[2] >= node_count)
					return ce_refuse("model %s: a marker is on region %d, node %d", name, marker[0], marker[2]);
			}
		}
		/* (the regions' permutations: each level of detail one of the
		model's geometries, or none) */
		for (item = 0; item < region_count; item++)
		{
			byte *permutations;
			long permutation_count, permutation;

			if (!ce_image_block(image, regions + item * MODEL_REGION_SIZE + MODEL_REGION_PERMUTATIONS_OFFSET,
				MODEL_PERMUTATION_SIZE, CE_MAXIMUM_REGION_PERMUTATIONS, name, &permutation_count, &permutations))
			{
				return FALSE;
			}
			for (permutation = 0; permutation < permutation_count; permutation++)
			{
				short level;

				for (level = 0; level < 5; level++)
				{
					short geometry = ce_read_short(permutations + permutation * MODEL_PERMUTATION_SIZE +
						MODEL_PERMUTATION_GEOMETRIES_OFFSET + level * sizeof(short));

					if (geometry != NONE && (geometry < 0 || geometry >= geometry_count))
						return ce_refuse("model %s: a permutation draws geometry %d of %ld", name, geometry,
							geometry_count);
				}
			}
		}
		/* (the geometries' parts) */
		for (item = 0; item < geometry_count; item++)
		{
			byte *parts;
			long part_count, part;

			if (!ce_image_block(image, geometries + item * GEOMETRY_SIZE + GEOMETRY_PARTS_OFFSET, CE_PART_SIZE,
				CE_MAXIMUM_GEOMETRY_PARTS, name, &part_count, &parts))
			{
				return FALSE;
			}
			if (!ce_room_add(bytes, CE_ALIGNED((unsigned long)part_count * XBOX_PART_SIZE), "its models"))
				return FALSE;
			for (part = 0; part < part_count; part++)
			{
				byte const *at = parts + part * CE_PART_SIZE;
				signed char previous = (signed char)at[CE_PART_PREVIOUS_PART_OFFSET];
				signed char next = (signed char)at[CE_PART_NEXT_PART_OFFSET];
				short primary = ce_read_short(at + CE_PART_CENTROID_NODES_OFFSET);
				short secondary = ce_read_short(at + CE_PART_CENTROID_NODES_OFFSET + 2);

				/* (a part's shader past the model's is let be: Halo PC's engine
				read past the block, and the game does not draw such a part,
				models.c. cmt_snow_grove_v2 has a part of shader 15 of 15) */
				if ((previous != NONE && (previous < 0 || previous >= part_count)) ||
					(next != NONE && (next < 0 || next >= part_count)))
				{
					return ce_refuse("model %s: a part's neighbours are parts %d and %d of %ld", name, previous, next,
						part_count);
				}
				if (primary < 0 || primary >= node_count || secondary < 0 || secondary >= node_count)
					return ce_refuse("model %s: a part's centroid is on nodes %d and %d", name, primary, secondary);
				if (!ce_part_check(at, name, node_count, data, bytes))
					return FALSE;
			}
		}
	}
	return TRUE;
}

enum
{
	/* an animation graph (model_animation_definitions.h's animation_graph),
	its nodes and animations */
	ANIMATION_GRAPH_SIZE = 0x80,
	ANIMATION_GRAPH_NODES_OFFSET = 0x68,
	ANIMATION_GRAPH_ANIMATIONS_OFFSET = 0x74,
	ANIMATION_GRAPH_NODE_SIZE = 0x40,
	ANIMATION_GRAPH_NODE_LINKS_OFFSET = 0x20,
	ANIMATION_SIZE = 0xb4,
	ANIMATION_NODE_COUNT_OFFSET = 0x2c,
	ANIMATION_FRAME_INFO_OFFSET = 0x48,
	ANIMATION_DEFAULT_DATA_OFFSET = 0x8c,
	ANIMATION_DATA_OFFSET = 0xa0,
	/* (model_animation_definitions.h's MAXIMUM_NODES_PER_ANIMATION and
	MAXIMUM_ANIMATIONS_PER_GRAPH's tag maximum: the arrays the game poses
	an animation's nodes in are of this many) */
	CE_MAXIMUM_ANIMATION_NODES = 64,
	CE_MAXIMUM_GRAPH_ANIMATIONS = 0x10000,
};

/* an animation graph's nodes: no more than the game poses, linked to each
other, and a tree (from the first, by siblings and children, no node reached
twice: the game walks it into an array of as many); its animations of no more
nodes, their data in the tags */
static boolean ce_animation_graph_check(
	struct ce_image const *image,
	struct ce_tag_instance const *instance,
	long *node_count)
{
	char const *name = ce_image_tag_name(image, instance);
	byte const *graph = ce_image_pointer(image, instance->base_address, ANIMATION_GRAPH_SIZE);
	byte *nodes, *animations;
	long animation_count, index;

	if (!graph)
		return ce_refuse("animation graph %s is not in the tags", name);
	if (!ce_image_block(image, graph + ANIMATION_GRAPH_NODES_OFFSET, ANIMATION_GRAPH_NODE_SIZE,
		CE_MAXIMUM_ANIMATION_NODES, name, node_count, &nodes) ||
		!ce_image_block(image, graph + ANIMATION_GRAPH_ANIMATIONS_OFFSET, ANIMATION_SIZE, CE_MAXIMUM_GRAPH_ANIMATIONS,
			name, &animation_count, &animations))
	{
		return FALSE;
	}
	for (index = 0; index < *node_count; index++)
	{
		short link;

		for (link = 0; link < 3; link++)
		{
			short linked = ce_read_short(nodes + index * ANIMATION_GRAPH_NODE_SIZE + ANIMATION_GRAPH_NODE_LINKS_OFFSET +
				link * sizeof(short));

			if (linked != NONE && (linked < 0 || linked >= *node_count))
			{
				return ce_refuse("animation graph %s: node %ld is linked to node %d of %ld", name, index, linked,
					*node_count);
			}
		}
	}
	if (*node_count)
	{
		boolean reached[CE_MAXIMUM_ANIMATION_NODES] = { 0 };
		short queue[2 * CE_MAXIMUM_ANIMATION_NODES + 1];
		long read_index = 0, write_index = 0;

		queue[write_index++] = 0;
		while (read_index < write_index)
		{
			short node_index = queue[read_index++];
			byte const *node = nodes + node_index * ANIMATION_GRAPH_NODE_SIZE;
			short next_sibling = ce_read_short(node + ANIMATION_GRAPH_NODE_LINKS_OFFSET);
			short first_child = ce_read_short(node + ANIMATION_GRAPH_NODE_LINKS_OFFSET + 2);

			if (reached[node_index])
				return ce_refuse("animation graph %s: node %d is reached twice from the first", name, node_index);
			reached[node_index] = TRUE;
			if (next_sibling != NONE)
				queue[write_index++] = next_sibling;
			if (first_child != NONE)
				queue[write_index++] = first_child;
		}
	}
	for (index = 0; index < animation_count; index++)
	{
		byte const *animation = animations + index * ANIMATION_SIZE;
		short animation_node_count = ce_read_short(animation + ANIMATION_NODE_COUNT_OFFSET);
		unsigned long ignored_size;
		byte *ignored;

		if (animation_node_count < 0 || animation_node_count > CE_MAXIMUM_ANIMATION_NODES)
			return ce_refuse("animation graph %s: animation %ld has %d nodes", name, index, animation_node_count);
		if (!ce_image_data(image, animation + ANIMATION_FRAME_INFO_OFFSET, name, &ignored_size, &ignored) ||
			!ce_image_data(image, animation + ANIMATION_DEFAULT_DATA_OFFSET, name, &ignored_size, &ignored) ||
			!ce_image_data(image, animation + ANIMATION_DATA_OFFSET, name, &ignored_size, &ignored))
		{
			return FALSE;
		}
	}
	return TRUE;
}

/* every animation graph of a map being checked (ce_animation_graph_check).
An object's graph may pose more nodes than its model has, as Halo PC's
engine let it (beavercreek_rev_beta's DMR has a pistol's graph of 7 nodes and
a model of 1; tactics has a weapon without a model whose overlays are of 4):
an object without a model's nodes is never posed (objects.c), a base
animation poses an object only when it is of its model's nodes
(model_animations.c), an overlay or replacement of more nodes is skipped
(objects.c, units.c, devices.c), and a limp body of more is posed in a copy
of the biped's nodes (biped_limp_noodle.c) */
boolean ce_animations_check(
	struct ce_image const *image,
	void const *tag_instances,
	long tag_count)
{
	long index;

	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance const *instance = (struct ce_tag_instance const *)((byte const *)tag_instances +
			index * CE_TAG_INSTANCE_SIZE);
		long node_count;

		if (instance->group_tag == 'antr' && !ce_animation_graph_check(image, instance, &node_count))
			return FALSE;
	}
	return TRUE;
}

/* every shader of a map being checked: in the tags, and of its group's type
(Halo PC's numbering, which ce_shaders_tags_loaded makes the Xbox's) */
boolean ce_shaders_check(
	struct ce_image const *image,
	void const *tag_instances,
	long tag_count)
{
	static struct
	{
		unsigned long group_tag;
		short type;
	} const types[] =
	{
		{ 'senv', 3 }, { 'soso', 4 }, { 'sotr', 5 }, { 'schi', 6 }, { 'scex', 7 },
		{ 'swat', 8 }, { 'sgla', 9 }, { 'smet', 10 }, { 'spla', 11 },
	};
	long index;

	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance const *instance = (struct ce_tag_instance const *)((byte const *)tag_instances +
			index * CE_TAG_INSTANCE_SIZE);
		byte const *shader;
		short type;
		long type_index;

		if (!ce_is_shader(instance))
			continue;
		shader = ce_image_pointer(image, instance->base_address, CE_SHADER_SIZE);
		if (!shader)
			return ce_refuse("shader %s is not in the tags", ce_image_tag_name(image, instance));
		type = ce_read_short(shader + SHADER_TYPE_OFFSET);
		for (type_index = 0; type_index < (long)NUMBEROF(types); type_index++)
		{
			if (types[type_index].group_tag == instance->group_tag)
				break;
		}
		if (type_index < (long)NUMBEROF(types) ? type != types[type_index].type : (type < 0 || type > 11))
		{
			return ce_refuse("shader %s is of type %d, not its group's", ce_image_tag_name(image, instance), type);
		}
	}
	return TRUE;
}

#endif
