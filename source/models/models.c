/*
MODELS.C

symbols in this file:
00112DB0 0430:
	_render_model_parts (0000)
001131E0 0110:
	_model_interpolate_node_orientations (0000)
001132F0 0090:
	_model_get_node_orientations (0000)
00113380 0140:
	_model_get_node_matrices (0000)
001134C0 0110:
	_model_node_matrices_from_orientations (0000)
001135D0 00a0:
	_model_find_marker (0000)
00113670 0030:
	_model_get_default_inverse_matrix (0000)
001136A0 0070:
	_model_find_node (0000)
00113710 0010:
	_model_geometry_part_build_tangent_matrices (0000)
00113720 0860:
	_render_model (0000)
00113F80 01d0:
	_model_get_marker_by_name (0000)
00114150 0070:
	_model_build_tangent_matrices (0000)
0027F98C 000d:
	??_C@_0N@PBHIAIOK@render_model?$AA@ (0000)
0027F9A0 0061:
	??_C@_0GB@CAHPCM@part?9?$DOcentroid_secondary_node_in@ (0000)
0027FA08 005d:
	??_C@_0FN@MLJHGCND@part?9?$DOcentroid_primary_node_inde@ (0000)
0027FA68 002c:
	??_C@_0CM@MBIKHGBC@?$CBTEST_FLAG?$CIflags?0?5_render_model_@ (0000)
0027FA94 001f:
	??_C@_0BP@PJEILNMK@c?3?2halo?2SOURCE?2models?2models?4c?$AA@ (0000)
0027FAB4 001e:
	??_C@_0BO@FFDGBNA@node?9?$DOparent_node_index?$CB?$DNNONE?$AA@ (0000)
0027FAD8 0064:
	??_C@_0GE@EAOMEKOC@?$CIactual_detail_level_index?5?$DO?$DN?50?$CJ@ (0000)
0027FB3C 001e:
	??_C@_0BO@INPHBEBB@actual_detail_level_index?5?$DO?50?$AA@ (0000)
0027FB60 0060:
	??_C@_0GA@CEBIGMGH@geometry_detail_level_index?$DO?$DN0?5?$CG@ (0000)
0027FBC0 0009:
	??_C@_08OEDKDIOB@lighting?$AA@ (0000)
0027FBD0 0073:
	??_C@_0HD@NKPBNIND@object_marker?9?$DOnode_index?$DO?$DN0?5?$CG?$CG?5@ (0000)
0027FC44 0008:
	??_C@_07LGFKJAB@markers?$AA@ (0000)
0027FC4C 000e:
	??_C@_0O@BKFGBDDJ@node_matrices?$AA@ (0000)
0030A390 05f8:
	_render_model_section (0000)
00456650 0088:
	_default_function_values (0000)
	_default_render_model_change_colors (0000)
	_default_render_model_effect (0000)
	_default_render_model_region_permutation_indices (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/errors.h"
#include "cseries/profile.h"
#include "models.h"

#include "model_definitions.h"

#include "game/game.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "stubbs_mode.h" /* port: port/common/modes/stubbs/game/stubbs_mode.c */
#include "stubbs_regions.h" /* port: port/common/modes/stubbs/game/stubbs_regions.c */
#include "stubbs_looks.h" /* port: port/common/modes/stubbs/game/stubbs_looks.c */
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_geometry.h"
#include "render/render.h"
#include "render/render_debug.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "shaders/shader_definitions.h"
#include "shaders/shaders.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/rasterizer_model_types.h"
#include "rasterizer/rasterizer_vertex_byte_order.h" /* port: model_rigid_render_radius */
#include "cache/cache_files.h"
#include "items/equipment_definitions.h"
#include "halo2_mode.h" /* port: port/linux/game/halo2_mode.c (halo3_mode_sky_depth) */
#include <float.h>
#include <xtl.h>
/* port: model tags and static enclosure recognition at map initialization. */
#include "cache/cache_files.h"
#include "rasterizer/rasterizer_transparent_geometry.h"

/* ---------- constants */

enum
{
	NUMBER_OF_DETAIL_LEVELS_PER_MODEL = 5,
	CORTANA_MODEL_NODE_LIST_CHECKSUM = 124371095,
};

enum
{
	_scenario_cortana_hack_bit = 0,
	_scenario_demo_ui_bit,
	NUMBER_OF_SCENARIO_FLAGS
};

enum
{
	_rasterizer_geometry_no_sort_bit = 0,
	_rasterizer_geometry_no_queue_bit,
	_rasterizer_geometry_no_fog_bit,
	_rasterizer_geometry_no_zbuffer_bit,
	_rasterizer_geometry_sky_bit,
	_rasterizer_geometry_viewspace_bit,
	_rasterizer_geometry_atmospheric_fog_but_no_planar_fog_bit,
	_rasterizer_geometry_first_person_bit,
	_rasterizer_geometry_parts_define_local_nodes_bit,
	NUMBER_OF_RASTERIZER_GEOMETRY_FLAGS
};

enum
{
	_render_model_immediate_bit = 0,
	_render_model_shadow_bit,
	_render_model_no_planar_fog_bit,
	_render_model_first_person_bit,
	NUMBER_OF_RENDER_MODEL_FLAGS
};

enum
{
	_render_model_pass_solid = 0,
	_render_model_pass_decal,
	_render_model_pass_transparent,
	NUMBER_OF_RENDER_MODEL_PASSES
};

enum
{
	_model_geometry_part_stripped_bit = 0,
	_model_geometry_part_local_nodes_bit,
	NUMBER_OF_MODEL_GEOMETRY_PART_FLAGS
};

enum
{
	_shader_type_screen = 0,
	_shader_type_effect,
	_shader_type_decal,
	_shader_type_environment,
	_shader_type_model,
	_shader_type_transparent_generic,
	_shader_type_transparent_chicago,
	_shader_type_transparent_water,
	_shader_type_transparent_glass,
	_shader_type_transparent_meter,
	_shader_type_transparent_plasma,
	NUMBER_OF_SHADER_TYPES
};

enum
{
	_shader_model_detail_after_reflection_bit = 0,
	_shader_model_two_sided_bit,
	_shader_model_not_alpha_tested_bit,
	_shader_model_alpha_blended_decal_bit,
	_shader_model_true_atmospheric_fog_bit,
	_shader_model_nocull_two_sided_bit,
	NUMBER_OF_SHADER_MODEL_FLAGS
};

/* ---------- macros */

/* ---------- structures */

struct model_shader_reference
{
	struct tag_reference shader;
	short permutation_index;
	word pad;
	long unused[3];
};

struct model_geometry
{
	byte reserved[0x24];
	struct tag_block parts;
};

struct model_geometry_part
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

typedef char verify_model_shader_reference_size[sizeof(struct model_shader_reference) == 0x20 ? 1 : -1];
typedef char verify_model_geometry_part_size[sizeof(struct model_geometry_part) == 0x68 ? 1 : -1];

struct shader_model_definition
{
	struct shader shader;
	word flags;
	short type;
	byte reserved_before_translucency[0xC];
	real translucency;
};

struct render_sort_filth
{
	short *previous_group_presorted_index_reference;
	short *next_group_presorted_index_reference;
	short group_index;
	short next_part_index;
	short part_index;
	word pad;
};
#ifndef HALO_64BIT

typedef char verify_render_model_effect_size[sizeof(struct render_model_effect) == 0x28 ? 1 : -1];
typedef char verify_rasterizer_model_begin_parameters_size[sizeof(struct rasterizer_model_begin_parameters) == 0xCC ? 1 : -1];
#endif
#include "halo_perf_log.h" /* port: console.perf_log */
#include "console_fast_paths.h" /* port: HALO_CONSOLE_FAST_PATHS */

/* ---------- prototypes */

#include "rasterizer/rasterizer_models.h"
#ifdef HALO_64BIT
#include "rasterizer/rasterizer_model_types.h"
#endif

static void render_model_parts(
	struct model const *model,
	char const *region_permutation_indices,
	short region_permutation_count,
	struct render_skinning const *skinning,
	long object_index,
	short geometry_detail_level_index,
	short forced_shader_permutation_index,
	long flags);
static void model_geometry_part_build_tangent_matrices(
	struct model_geometry_part *part);
static void model_data_error(
	struct model const *model,
	char const *problem);

/* ---------- globals */

extern boolean rasterizer_model_cortana_hack;

extern boolean render_model_nodes;
extern boolean render_model_markers;
extern boolean render_model_vertex_counts;
extern boolean render_model_index_counts;
extern boolean render_model_no_geometry;

static real default_function_values[MAXIMUM_FUNCTION_VALUES_PER_MODEL] = { 0 };
static real_rgb_color default_render_model_change_colors[MAXIMUM_CHANGE_COLORS_PER_MODEL] = { 0 };
static struct render_model_effect default_render_model_effect = { 0 };
static char default_render_model_region_permutation_indices[MAXIMUM_REGIONS_PER_MODEL] = { 0 };

static struct profile_section render_model_section = { "render_model", NONE, TRUE };

#ifdef HALO_CONSOLE_FAST_PATHS
/* port: (console_fast_paths.h's CONSOLE_FAST_PATHS_MODEL_PARTS) the parts
render_model_parts draws for a model at a detail level and permutations,
found by its walk of the regions, permutations, geometries, parts and
shaders once and kept: the walk depends on the map's tag data only, which
stays the same while the map is loaded (model_parts_cache_reset at each
new map). Each pass then draws its parts from the list in the walk's own
order with the same calls. A walk that meets a bad index (model_data_error)
is never kept: such a model keeps the game's walk and its report */
enum
{
	MODEL_PARTS_CACHE_SLOTS = 512,
	MODEL_PARTS_CACHE_PARTS = 8192,
	MODEL_PARTS_CACHE_REGIONS = 16,
	/* a model geometry's parts at most, times the regions */
	MODEL_PARTS_CACHE_LIST = 128
};

struct model_parts_cache_part
{
	struct model_geometry_part *part;
	struct shader *shader;
	short permutation_index;
	short part_index;
	short pass;
	short pad;
};

struct model_parts_cache_slot
{
	struct model const *model;
	short geometry_detail_level_index;
	short region_count;
	short first;
	short count;
	char permutations[MODEL_PARTS_CACHE_REGIONS];
};

static struct model_parts_cache_slot model_parts_cache_slots[MODEL_PARTS_CACHE_SLOTS];
static struct model_parts_cache_part model_parts_cache_parts[MODEL_PARTS_CACHE_PARTS];
static long model_parts_cache_used;

void model_parts_cache_reset(
	void)
{
	csmemset(model_parts_cache_slots, 0, sizeof(model_parts_cache_slots));
	model_parts_cache_used = 0;
}

/* render_model_parts' walk without its draws: the parts each pass draws, in
order, or -1 for a walk the game reports a problem in (or longer than a
list holds) */
static short model_parts_cache_walk(
	struct model const *model,
	char const *region_permutation_indices,
	short region_count,
	short geometry_detail_level_index,
	struct model_parts_cache_part *list)
{
	short count = 0;
	short region_index;

	for (region_index = 0; region_index<region_count; region_index++)
	{
		struct model_region *region = TAG_BLOCK_GET_ELEMENT(&model->regions, region_index, struct model_region);
		char permutation_index = region_permutation_indices[region_index];

		if (permutation_index!=NONE)
		{
			struct model_region_permutation *permutation;
			short geometry_index;

			if (!VALID_INDEX(permutation_index, region->permutations.count))
			{
				return -1;
			}
			permutation = TAG_BLOCK_GET_ELEMENT(&region->permutations, permutation_index, struct model_region_permutation);
			geometry_index = permutation->geometry_indices[geometry_detail_level_index];
			if (geometry_index!=NONE && !VALID_INDEX(geometry_index, model->geometries.count))
			{
				return -1;
			}
			if (geometry_index!=NONE)
			{
				struct model_geometry *geometry = TAG_BLOCK_GET_ELEMENT(&model->geometries, geometry_index, struct model_geometry);
				short part_index;

				for (part_index = 0; part_index<geometry->parts.count; part_index++)
				{
					struct model_geometry_part *part = TAG_BLOCK_GET_ELEMENT(&geometry->parts, part_index, struct model_geometry_part);
					struct model_shader_reference *shader_reference;
					struct shader *shader;

					if (!VALID_INDEX(part->shader_index, model->shaders.count))
					{
						return -1;
					}
					shader_reference = TAG_BLOCK_GET_ELEMENT(&model->shaders, part->shader_index, struct model_shader_reference);
					shader = shader_definition_get(shader_reference->shader.index);
					if (shader_type_is_valid_for_model(shader->base.type) &&
						!TEST_FLAG(part->flags, _model_geometry_part_stripped_bit))
					{
						if (count>=MODEL_PARTS_CACHE_LIST)
						{
							return -1;
						}
						list[count].part = part;
						list[count].shader = shader;
						list[count].permutation_index = shader_reference->permutation_index;
						list[count].part_index = part_index;
						list[count].pad = 0;
						if (shader_type_is_transparent(shader->base.type))
						{
							list[count].pass = _render_model_pass_transparent;
						}
						else if (shader->base.type==_shader_type_model &&
							TEST_FLAG(((struct shader_model_definition *)shader_get_and_verify_type(shader, _shader_type_model))->flags, _shader_model_alpha_blended_decal_bit))
						{
							list[count].pass = _render_model_pass_decal;
						}
						else
						{
							list[count].pass = _render_model_pass_solid;
						}
						count++;
					}
				}
			}
		}
	}

	return count;
}

/* the kept list of a model's parts at this detail level and these
permutations, made now if it isn't kept; NULL for a walk not kept (the game
walks it itself) */
static struct model_parts_cache_part const *model_parts_cache_get(
	struct model const *model,
	char const *region_permutation_indices,
	short region_count,
	short geometry_detail_level_index,
	short *count)
{
	struct model_parts_cache_part list[MODEL_PARTS_CACHE_LIST];
	unsigned long hash = (unsigned long)(unsigned long long)(size_t)model * 2654435761UL;
	struct model_parts_cache_slot *slot = NULL;
	short region_index;
	short probe;
	short found;

	if (region_count<0 || region_count>MODEL_PARTS_CACHE_REGIONS)
	{
		return NULL;
	}
	hash ^= (unsigned long)geometry_detail_level_index * 40503UL;
	for (region_index = 0; region_index<region_count; region_index++)
	{
		hash = (hash ^ (unsigned char)region_permutation_indices[region_index]) * 16777619UL;
	}
	for (probe = 0; probe<8; probe++)
	{
		struct model_parts_cache_slot *candidate = &model_parts_cache_slots[(hash + probe) % MODEL_PARTS_CACHE_SLOTS];

		if (!candidate->model)
		{
			slot = candidate;
			break;
		}
		if (candidate->model==model &&
			candidate->geometry_detail_level_index==geometry_detail_level_index &&
			candidate->region_count==region_count &&
			!csmemcmp(candidate->permutations, region_permutation_indices, region_count))
		{
			*count = candidate->count;
			return &model_parts_cache_parts[candidate->first];
		}
	}

	found = model_parts_cache_walk(model, region_permutation_indices, region_count,
		geometry_detail_level_index, list);
	if (found<0)
	{
		return NULL;
	}
	if (!slot || model_parts_cache_used + found > MODEL_PARTS_CACHE_PARTS)
	{
		/* (full: everything forgotten, the lists made again as they are drawn) */
		model_parts_cache_reset();
		slot = &model_parts_cache_slots[hash % MODEL_PARTS_CACHE_SLOTS];
	}
	slot->model = model;
	slot->geometry_detail_level_index = geometry_detail_level_index;
	slot->region_count = region_count;
	csmemset(slot->permutations, 0, sizeof(slot->permutations));
	csmemcpy(slot->permutations, region_permutation_indices, region_count);
	slot->first = (short)model_parts_cache_used;
	slot->count = found;
	csmemcpy(&model_parts_cache_parts[model_parts_cache_used], list, found * sizeof(list[0]));
	model_parts_cache_used += found;
	*count = found;

	return &model_parts_cache_parts[slot->first];
}

/* render_model_parts from a kept list: the same draws in the same order, or
FALSE (nothing drawn) for a model whose walk isn't kept */
static boolean render_model_parts_cached(
	struct model const *model,
	char const *region_permutation_indices,
	short region_permutation_count,
	struct render_skinning const *skinning,
	long object_index,
	short geometry_detail_level_index,
	short forced_shader_permutation_index,
	long flags)
{
	boolean immediate = TEST_FLAG(flags, _render_model_immediate_bit);
	short last_pass = TEST_FLAG(flags, _render_model_shadow_bit) ? _render_model_pass_solid : _render_model_pass_transparent;
	struct render_sort_filth sort_filth[MAXIMUM_PARTS_PER_MODEL_GEOMETRY];
	real_point3d centroid;
	short region_count = (short)MIN(model->regions.count, region_permutation_count);
	struct model_parts_cache_part const *list;
	short list_count = 0;
	short pass;

	list = model_parts_cache_get(model, region_permutation_indices, region_count, geometry_detail_level_index,
		&list_count);
	if (!list)
	{
		return FALSE;
	}
	if (console_fast_paths() & CONSOLE_FAST_PATHS_VERIFY)
	{
		struct model_parts_cache_part walked[MODEL_PARTS_CACHE_LIST];
		short walked_count = model_parts_cache_walk(model, region_permutation_indices, region_count,
			geometry_detail_level_index, walked);

		console_fast_paths_checked(CONSOLE_FAST_PATHS_MODEL_PARTS, walked_count==list_count &&
			!csmemcmp(walked, list, list_count * sizeof(walked[0])));
	}
#ifdef HALO_HALO2
	/* port: a part whose shader its object picks (a Halo 2 or 3 weapon's
	counter and compass, a hologram, an image the object picks) changes from
	draw to draw, so the kept list's shader is the wrong one for it: such a
	model is drawn by the walk, which asks h2_weapon_counter_shader for each
	part (Halo 2 and 3 levels only) */
	if (HALO2_MODE())
	{
		extern long h2_weapon_counter_shader(long, long);
		short picked;

		for (picked = 0; picked<list_count; picked++)
		{
			long shader_index = TAG_BLOCK_GET_ELEMENT(&model->shaders, list[picked].part->shader_index,
				struct model_shader_reference)->shader.index;

			if (h2_weapon_counter_shader(object_index, shader_index)!=shader_index)
			{
				return FALSE;
			}
		}
	}
#endif

	for (pass = _render_model_pass_solid; pass<=last_pass; pass++)
	{
		short sort_filth_count = 0;
		short entry;
		short i, j;

		for (entry = 0; entry<list_count; entry++)
		{
			struct model_geometry_part *part = list[entry].part;
			struct shader *shader = list[entry].shader;
			short permutation_index = forced_shader_permutation_index ? forced_shader_permutation_index :
				list[entry].permutation_index;

			if (list[entry].pass!=pass)
			{
				continue;
			}
			if (pass==_render_model_pass_transparent)
			{
				short centroid_node_index = VALID_INDEX(part->centroid_primary_node_index, skinning->node_matrix_count) ?
					part->centroid_primary_node_index :
					0;

				matrix4x3_transform_point(
					&skinning->node_matrices[centroid_node_index],
					&part->centroid,
					&centroid);
				rasterizer_model_transparent_geometry_submit(
					shader,
					permutation_index,
					&part->triangle_buffer,
					NONE,
					part->triangle_buffer.count,
					&part->vertex_buffer,
					NONE,
					&centroid,
					sort_filth_count<MAXIMUM_PARTS_PER_MODEL_GEOMETRY ? &sort_filth[sort_filth_count] : NULL);

				if (sort_filth_count<MAXIMUM_PARTS_PER_MODEL_GEOMETRY &&
					sort_filth[sort_filth_count].group_index!=NONE &&
					!immediate &&
					(part->next_part_index>0 || part->previous_part_index>=0))
				{
					sort_filth[sort_filth_count].part_index = list[entry].part_index;
					sort_filth[sort_filth_count].next_part_index = part->next_part_index;
					sort_filth_count++;
				}
			}
			else if (pass==_render_model_pass_decal)
			{
				rasterizer_model_draw(
					shader,
					permutation_index,
					&part->triangle_buffer,
					NONE,
					part->triangle_buffer.count,
					&part->vertex_buffer,
					NONE);
			}
			else if (TEST_FLAG(flags, _render_model_shadow_bit))
			{
				rasterizer_environment_shadow_model_draw(
					shader,
					permutation_index,
					&part->triangle_buffer,
					&part->vertex_buffer);
			}
			else
			{
				rasterizer_model_draw(
					shader,
					permutation_index,
					&part->triangle_buffer,
					NONE,
					part->triangle_buffer.count,
					&part->vertex_buffer,
					NONE);
				rasterizer_debug_model_vertices(object_index, skinning, part);
			}
		}

		for (i = 0; i<sort_filth_count; i++)
		{
			for (j = 0; j<sort_filth_count; j++)
			{
				if (sort_filth[i].next_part_index==sort_filth[j].part_index && sort_filth[i].next_part_index>0)
				{
					*sort_filth[i].next_group_presorted_index_reference = sort_filth[j].group_index;
					*sort_filth[j].previous_group_presorted_index_reference = sort_filth[i].group_index;
					break;
				}
			}
		}
	}

	return TRUE;
}
#endif

/* ---------- private code */

static void render_model_parts(
	struct model const *model,
	char const *region_permutation_indices,
	short region_permutation_count,
	struct render_skinning const *skinning,
	long object_index,
	short geometry_detail_level_index,
	short forced_shader_permutation_index,
	long flags)
{
	boolean immediate = TEST_FLAG(flags, _render_model_immediate_bit);
	short last_pass = TEST_FLAG(flags, _render_model_shadow_bit) ? _render_model_pass_solid : _render_model_pass_transparent;
	struct render_sort_filth sort_filth[MAXIMUM_PARTS_PER_MODEL_GEOMETRY];
	real_point3d centroid;
	short pass;

#ifdef HALO_CONSOLE_FAST_PATHS
	/* port: the same draws from the parts kept for this model (above) */
	if ((console_fast_paths() & CONSOLE_FAST_PATHS_MODEL_PARTS) && !render_model_no_geometry &&
		render_model_parts_cached(model, region_permutation_indices, region_permutation_count, skinning,
			object_index, geometry_detail_level_index, forced_shader_permutation_index, flags))
	{
		return;
	}
#endif

	for (pass = _render_model_pass_solid; pass<=last_pass; pass++)
	{
		short sort_filth_count = 0;
		short region_index;
		short i, j;
		/* port: no more regions than the permutations passed in hold: an
		object's MAXIMUM_REGIONS_PER_OBJECT, or the default's
		MAXIMUM_REGIONS_PER_MODEL (a map's count; retail models have 8 at
		most) */
		short region_count = (short)MIN(model->regions.count, region_permutation_count);

		for (region_index = 0; region_index<region_count; region_index++)
		{
			struct model_region *region = TAG_BLOCK_GET_ELEMENT(&model->regions, region_index, struct model_region);
			char permutation_index = region_permutation_indices[region_index];

			if (permutation_index!=NONE)
			{
				struct model_region_permutation *permutation;
				short geometry_index;

				/* port: a permutation the region has, and a geometry the model
				has (a map's indices); a bad one draws nothing */
				if (!VALID_INDEX(permutation_index, region->permutations.count))
				{
					model_data_error(model, "region permutation");
					continue;
				}
				permutation = TAG_BLOCK_GET_ELEMENT(
					&region->permutations,
					permutation_index,
					struct model_region_permutation);
				geometry_index = permutation->geometry_indices[geometry_detail_level_index];
				if (geometry_index!=NONE && !VALID_INDEX(geometry_index, model->geometries.count))
				{
					model_data_error(model, "geometry");
					continue;
				}

				if (!render_model_no_geometry && geometry_index!=NONE)
				{
					struct model_geometry *geometry = TAG_BLOCK_GET_ELEMENT(&model->geometries, geometry_index, struct model_geometry);
					short part_index;

					for (part_index = 0; part_index<geometry->parts.count; part_index++)
					{
						struct model_geometry_part *part = TAG_BLOCK_GET_ELEMENT(&geometry->parts, part_index, struct model_geometry_part);
						struct model_shader_reference *shader_reference;
						struct shader *shader;

						/* port: a shader the model has (a map's index); a part
						without one isn't drawn */
						if (!VALID_INDEX(part->shader_index, model->shaders.count))
						{
							model_data_error(model, "shader");
							continue;
						}
						shader_reference = TAG_BLOCK_GET_ELEMENT(
							&model->shaders,
							part->shader_index,
							struct model_shader_reference);
						shader = shader_definition_get(HALO2_ELSE(__extension__ ({ extern long h2_weapon_counter_shader(long, long); h2_weapon_counter_shader(object_index, shader_reference->shader.index); }), shader_reference->shader.index));

						if (shader_type_is_valid_for_model(shader->base.type) &&
							!TEST_FLAG(part->flags, _model_geometry_part_stripped_bit))
						{
							if (shader_type_is_transparent(shader->base.type))
							{
								if (pass==_render_model_pass_transparent)
								{
									/* port: the root's matrix for a node the model
									doesn't have (a map's index) */
									short centroid_node_index = VALID_INDEX(part->centroid_primary_node_index, skinning->node_matrix_count) ?
										part->centroid_primary_node_index :
										0;

									match_assert("c:\\halo\\SOURCE\\models\\models.c", 442, !TEST_FLAG(flags, _render_model_shadow_bit));
									match_assert(
										"c:\\halo\\SOURCE\\models\\models.c",
										445,
										part->centroid_primary_node_index>=0 && part->centroid_primary_node_index<model->nodes.count);
									match_assert(
										"c:\\halo\\SOURCE\\models\\models.c",
										446,
										part->centroid_secondary_node_index>=0 && part->centroid_secondary_node_index<model->nodes.count);

									matrix4x3_transform_point(
										&skinning->node_matrices[centroid_node_index],
										&part->centroid,
										&centroid);
									rasterizer_model_transparent_geometry_submit(
										shader,
										forced_shader_permutation_index ? forced_shader_permutation_index : shader_reference->permutation_index,
										&part->triangle_buffer,
										NONE,
										part->triangle_buffer.count,
										&part->vertex_buffer,
										NONE,
										&centroid,
										/* port: no sort record once all of sort_filth is
										used (it wrote one past it) */
										sort_filth_count<MAXIMUM_PARTS_PER_MODEL_GEOMETRY ? &sort_filth[sort_filth_count] : NULL);

									if (sort_filth_count<MAXIMUM_PARTS_PER_MODEL_GEOMETRY &&
										sort_filth[sort_filth_count].group_index!=NONE &&
										!immediate &&
									/* port: part zero can be the head of a link to a nonzero part. */
									(part->next_part_index>0 || part->previous_part_index>=0))
									{
										sort_filth[sort_filth_count].part_index = part_index;
										sort_filth[sort_filth_count].next_part_index = part->next_part_index;
										sort_filth_count++;
									}
								}
							}
							else if (shader->base.type==_shader_type_model &&
								TEST_FLAG(((struct shader_model_definition *)shader_get_and_verify_type(shader, _shader_type_model))->flags, _shader_model_alpha_blended_decal_bit))
							{
								if (pass==_render_model_pass_decal)
								{
									match_assert("c:\\halo\\SOURCE\\models\\models.c", 491, !TEST_FLAG(flags, _render_model_shadow_bit));

									rasterizer_model_draw(
										shader,
										forced_shader_permutation_index ? forced_shader_permutation_index : shader_reference->permutation_index,
										&part->triangle_buffer,
										NONE,
										part->triangle_buffer.count,
										&part->vertex_buffer,
										NONE);
								}
							}
							else if (pass==_render_model_pass_solid)
							{
								if (TEST_FLAG(flags, _render_model_shadow_bit))
								{
									rasterizer_environment_shadow_model_draw(
										shader,
										forced_shader_permutation_index ? forced_shader_permutation_index : shader_reference->permutation_index,
										&part->triangle_buffer,
										&part->vertex_buffer);
								}
								else
								{
									rasterizer_model_draw(
										shader,
										forced_shader_permutation_index ? forced_shader_permutation_index : shader_reference->permutation_index,
										&part->triangle_buffer,
										NONE,
										part->triangle_buffer.count,
										&part->vertex_buffer,
										NONE);
									rasterizer_debug_model_vertices(object_index, skinning, part);
								}
							}
						}
					}
				}
			}
		}

		for (i = 0; i<sort_filth_count; i++)
		{
			for (j = 0; j<sort_filth_count; j++)
			{
				if (sort_filth[i].next_part_index==sort_filth[j].part_index && sort_filth[i].next_part_index>0)
				{
					*sort_filth[i].next_group_presorted_index_reference = sort_filth[j].group_index;
					*sort_filth[j].previous_group_presorted_index_reference = sort_filth[i].group_index;
					break;
				}
			}
		}
	}

	return;
}

/* ---------- public code */

static boolean model_rigid_render_radius(
	struct model const *model,
	real_point3d const *center,
	real *radius)
{
	struct model_node const *root;
	real maximum_squared = 0.0f;
	long geometry_index, vertex_count = 0;
	if (model->nodes.count != 1 || !model->nodes.address ||
		model->geometries.count <= 0 || model->geometries.count > MAXIMUM_GEOMETRIES_PER_MODEL ||
		!model->geometries.address) return FALSE;
	root = TAG_BLOCK_GET_ELEMENT(&model->nodes, 0, struct model_node);
	/* Include every LOD/permutation. A one-node model has a fixed mesh in
	 * root-node space; skeletal animation needs a different bounds policy. */
	for (geometry_index = 0; geometry_index < model->geometries.count; ++geometry_index)
	{
		struct model_geometry const *geometry = TAG_BLOCK_GET_ELEMENT(&model->geometries, geometry_index, struct model_geometry);
		long part_index;
		if (geometry->parts.count < 0 || geometry->parts.count > MAXIMUM_PARTS_PER_MODEL_GEOMETRY ||
			(geometry->parts.count && !geometry->parts.address)) return FALSE;
		for (part_index = 0; part_index < geometry->parts.count; ++part_index)
		{
			struct model_geometry_part const *part = TAG_BLOCK_GET_ELEMENT(&geometry->parts, part_index, struct model_geometry_part);
			struct vertex_buffer const *buffer = &part->vertex_buffer;
			byte *vertices = NULL;
			long stride, i;
			boolean valid = TRUE;
			if (TEST_FLAG(part->flags, _model_geometry_part_stripped_bit)) continue;
			if (TEST_FLAG(part->flags, _model_geometry_part_local_nodes_bit) || !buffer->hardware_format || buffer->offset ||
				buffer->count <= 0 || buffer->count > MAXIMUM_VERTICES_PER_MODEL_GEOMETRY_PART ||
				(buffer->type != _rasterizer_vertex_type_model_compressed && buffer->type != _rasterizer_vertex_type_model_uncompressed)) return FALSE;
			stride = rasterizer_geometry_get_vertex_size(buffer->type);
			IDirect3DVertexBuffer8_Lock(XBOX_POINTER(IDirect3DVertexBuffer8, buffer->hardware_format), 0, 0, &vertices, D3DLOCK_READONLY);
			if (!vertices) valid = FALSE;
			for (i = 0; valid && i < buffer->count; ++i)
			{
				real_point3d position, point;
				real squared;
				/* (the map's little-endian floats on every machine:
				rasterizer_vertex_byte_order.h) */
				vertex_data_read_point(vertices + i * stride, position.n);
				matrix4x3_transform_point(&root->runtime_default_inverse_matrix, &position, &point);
				squared = distance_squared3d(&point, center);
				if (!(squared >= 0.0f && squared < FLT_MAX)) valid = FALSE;
				else maximum_squared = MAX(maximum_squared, squared);
			}
			IDirect3DVertexBuffer8_Unlock(XBOX_POINTER(IDirect3DVertexBuffer8, buffer->hardware_format));
			if (!valid) return FALSE;
			vertex_count += buffer->count;
		}
	}
	if (!vertex_count) return FALSE;
	/* Round outward so the extremal vertex stays inside the sphere. */
	*radius = nextafterf(sqrtf(maximum_squared), FLT_MAX);
	return TRUE;
}

void models_fix_powerup_render_bounds(void)
{
	struct tag_iterator iterator;
	long index;
	tag_iterator_new(&iterator, EQUIPMENT_DEFINITION_TAG);
	while ((index = tag_iterator_next(&iterator)) != NONE)
	{
		struct equipment_definition *equipment = equipment_definition_get(index);
		real radius;
		if ((equipment->equipment.powerup_type == _equipment_powerup_overshield ||
			equipment->equipment.powerup_type == _equipment_powerup_active_camouflage) &&
			equipment->object.model.index != NONE && equipment->object.animation_graph.index == NONE &&
			model_rigid_render_radius(model_definition_get(equipment->object.model.index), &equipment->object.bounding_offset, &radius) &&
			radius > equipment->object.render_bounding_radius)
		{
			/* Derived tag data only: leave physics, pickup radius and saves intact. */
			equipment->object.render_bounding_radius = radius;
		}
	}
}

/* port: use native energy-before-glass links, without changing glass passes.
   Keep authored links and ambiguous/skinned models as they are. */
static void model_geometry_fix_transparent_part_links(
	struct model const *model, struct model_geometry *geometry)
{
	short i, glass = NONE, energy = NONE, transparent_count = 0;
	struct model_geometry_part *parts = XBOX_POINTER(struct model_geometry_part, geometry->parts.address);

	if (model->nodes.count != 1 || geometry->parts.count < 2 ||
		geometry->parts.count > MAXIMUM_PARTS_PER_MODEL_GEOMETRY || !parts)
	{
		return;
	}
	for (i = 0; i < geometry->parts.count; ++i)
	{
		struct shader *shader;
		struct model_shader_reference const *reference;
		if (parts[i].flags || parts[i].previous_part_index != NONE || parts[i].next_part_index != NONE ||
			!VALID_INDEX(parts[i].shader_index, model->shaders.count))
		{
			return;
		}
		reference = TAG_BLOCK_GET_ELEMENT(&model->shaders, parts[i].shader_index, struct model_shader_reference);
		shader = shader_definition_get(reference->shader.index);
		if (shader_type_is_transparent(shader->base.type))
		{
			++transparent_count;
			if (shader->base.type == _shader_type_transparent_glass)
			{
				glass = i;
			}
			else if (shader->base.type == _shader_type_transparent_generic)
			{
				energy = i;
			}
		}
	}
	if (transparent_count == 2 && glass != NONE && energy != NONE &&
		rasterizer_transparent_geometry_is_enclosure(
			shader_definition_get(TAG_BLOCK_GET_ELEMENT(&model->shaders, parts[glass].shader_index, struct model_shader_reference)->shader.index),
			&parts[glass].vertex_buffer, &parts[glass].triangle_buffer,
			shader_definition_get(TAG_BLOCK_GET_ELEMENT(&model->shaders, parts[energy].shader_index, struct model_shader_reference)->shader.index),
			&parts[energy].vertex_buffer))
	{
		/* A native link cannot target part zero. These parts have no authored
		   links; swap their complete descriptors only when glass is part zero. */
		if (glass == 0)
		{
			struct model_geometry_part swap = parts[glass];
			parts[glass] = parts[energy];
			parts[energy] = swap;
			glass = energy;
			energy = 0;
		}
		parts[energy].next_part_index = (char)glass;
		parts[glass].previous_part_index = (char)energy;
	}
}

/* port: the meshes do not change between frames; their links need no cache
   invalidation beyond loading fresh tags for the next map. */
void models_fix_transparent_part_links(void)
{
	struct tag_iterator iterator;
	long index;

	tag_iterator_new(&iterator, MODELS_GROUP_TAG);
	while ((index = tag_iterator_next(&iterator)) != NONE)
	{
		struct model *model = model_definition_get(index);
		long geometry;
		for (geometry = 0; geometry < model->geometries.count; ++geometry)
		{
			model_geometry_fix_transparent_part_links(model,
				TAG_BLOCK_GET_ELEMENT(&model->geometries, geometry, struct model_geometry));
		}
	}
}

void model_interpolate_node_orientations(
	struct model const *model,
	struct real_orientation *original_node_orientations,
	struct real_orientation *target_node_orientations,
	short frame_index,
	short frame_count)
{
	real fraction = (real)(frame_index + 1) / (real)frame_count;
	real inverse_fraction = 1.f - fraction;
	short node_index;
	/* port: no more nodes than the engine's arrays hold (a map's count) */
	short node_count = (short)MIN(model->nodes.count, MAXIMUM_NODES_PER_MODEL);

	match_assert(
		"c:\\halo\\SOURCE\\models\\models.c",
		579,
		frame_count>0);
	match_assert(
		"c:\\halo\\SOURCE\\models\\models.c",
		580,
		frame_index<frame_count);

	for (node_index = 0; node_index < node_count; node_index++)
	{
		struct real_orientation *target = &target_node_orientations[node_index];
		struct real_orientation *original = &original_node_orientations[node_index];

		target->scale = original->scale * inverse_fraction + target->scale * fraction;
		quaternions_interpolate_and_normalize(
			&original->rotation,
			&target->rotation,
			fraction,
			&target->rotation);
		target->translation.x = original->translation.x * inverse_fraction + target->translation.x * fraction;
		target->translation.y = original->translation.y * inverse_fraction + target->translation.y * fraction;
		target->translation.z = original->translation.z * inverse_fraction + target->translation.z * fraction;
	}

	return;
}

void model_get_node_orientations(
	struct model const *model,
	real_orientation *node_orientations)
{
	short node_index;
	/* port: no more nodes than the engine's arrays hold (a map's count) */
	short node_count = (short)MIN(model->nodes.count, MAXIMUM_NODES_PER_MODEL);

	for (node_index = 0; node_index<node_count; node_index++)
	{
		struct model_node *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct model_node);

		node_orientations[node_index].rotation = node->default_rotation;
		node_orientations[node_index].translation = node->default_translation;
		node_orientations[node_index].scale = 1.f;
	}

	return;
}

void model_get_node_matrices(
	struct model const *model,
	real_matrix4x3 *node_matrices,
	real_point3d const *origin,
	real_vector3d const *forward,
	real_vector3d const *up)
{
	short node_queue[MAXIMUM_NODES_PER_MODEL];
	short read_index, write_index;
	/* port: the nodes the queue and the matrices hold (a map's count) */
	short node_count = (short)MIN(model->nodes.count, MAXIMUM_NODES_PER_MODEL);

	/* port: a model without nodes has no matrices */
	if (node_count<=0)
	{
		return;
	}

	node_queue[0] = 0;
	read_index = 0;
	write_index = 1;

	while (read_index!=write_index)
	{
		short node_index = node_queue[read_index++];
		struct model_node *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct model_node);
		real_matrix4x3 node_matrix;

		matrix4x3_from_point_and_quaternion(&node_matrix, &node->default_translation, &node->default_rotation);

		if (node_index == 0)
		{
			matrix4x3_from_point_and_vectors(
				&node_matrices[node_index],
				origin ? origin : global_origin3d,
				forward ? forward : global_forward3d,
				up ? up : global_up3d);
			matrix4x3_multiply(&node_matrices[node_index], &node_matrix, &node_matrices[node_index]);
		}
		else
		{
			short parent_node_index = node->parent_node_index;

			match_assert("c:\\halo\\SOURCE\\models\\models.c", 650, node->parent_node_index!=NONE);
			/* port: a parent the model doesn't have is the root (a map's index) */
			if (!VALID_INDEX(parent_node_index, node_count))
			{
				model_data_error(model, "node's parent");
				parent_node_index = 0;
			}
			matrix4x3_multiply(&node_matrices[parent_node_index], &node_matrix, &node_matrices[node_index]);
		}

		/* port: only nodes the model has, and no more than the queue holds (a
		map's links, which could go in a loop) */
		if (node->next_sibling_node_index!=NONE)
		{
			if (VALID_INDEX(node->next_sibling_node_index, node_count) && write_index<MAXIMUM_NODES_PER_MODEL)
			{
				node_queue[write_index++] = node->next_sibling_node_index;
			}
			else
			{
				model_data_error(model, "node's sibling");
			}
		}
		if (node->first_child_node_index!=NONE)
		{
			if (VALID_INDEX(node->first_child_node_index, node_count) && write_index<MAXIMUM_NODES_PER_MODEL)
			{
				node_queue[write_index++] = node->first_child_node_index;
			}
			else
			{
				model_data_error(model, "node's child");
			}
		}
	}

	return;
}

void model_node_matrices_from_orientations(
	struct model const *model,
	real_matrix4x3 *node_matrices,
	real_orientation const *node_orientations,
	real_point3d const *origin,
	real_vector3d const *forward,
	real_vector3d const *up)
{
	real_matrix4x3 root_matrix;
	/* port: the nodes the queue and the matrices hold (a map's count) */
	short node_count = (short)MIN(model->nodes.count, MAXIMUM_NODES_PER_MODEL);

	matrix4x3_from_point_and_vectors(&root_matrix, origin, forward, up);

	if (node_count>0)
	{
		short node_queue[MAXIMUM_NODES_PER_MODEL];
		short read_index = 0;
		short write_index = 1;

		node_queue[0] = 0;

		do
		{
			short node_index = node_queue[read_index++];
			struct model_node *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct model_node);
			real_matrix4x3 const *parent_matrix = node_index==0 ? &root_matrix : &node_matrices[node->parent_node_index];
			real_matrix4x3 node_matrix;

			/* port: a parent the model doesn't have is the root (a map's index) */
			if (node_index!=0 && !VALID_INDEX(node->parent_node_index, node_count))
			{
				model_data_error(model, "node's parent");
				parent_matrix = &node_matrices[0];
			}

			matrix4x3_from_orientation(&node_matrix, &node_orientations[node_index]);
			matrix4x3_multiply(parent_matrix, &node_matrix, &node_matrices[node_index]);

			/* port: only nodes the model has, and no more than the queue holds
			(a map's links, which could go in a loop) */
			if (node->next_sibling_node_index!=NONE)
			{
				if (VALID_INDEX(node->next_sibling_node_index, node_count) && write_index<MAXIMUM_NODES_PER_MODEL)
				{
					node_queue[write_index++] = node->next_sibling_node_index;
				}
				else
				{
					model_data_error(model, "node's sibling");
				}
			}
			if (node->first_child_node_index!=NONE)
			{
				if (VALID_INDEX(node->first_child_node_index, node_count) && write_index<MAXIMUM_NODES_PER_MODEL)
				{
					node_queue[write_index++] = node->first_child_node_index;
				}
				else
				{
					model_data_error(model, "node's child");
				}
			}
		}
		while (read_index!=write_index);
	}

	return;
}

#ifdef HALO_CONSOLE_MARKER_LOOKUPS
/* port: the last 128 answers of model_find_marker, by model and the name's
address (the callers pass string literals and tag strings, whose addresses
hold). A hit is returned only when the marker it names bears the name asked
for, so an entry that is stale, torn (another thread asking at once: there
is no lock) or shared by two lookups can only miss. Forgotten as a map's
tags go (model_marker_lookups_forget), so a remembered index is always one
this map's own search found */
enum
{
	MODEL_MARKER_LOOKUPS = 128
};
static struct
{
	long model_index;
	char const *name;
	short marker_index;
} model_marker_lookups[MODEL_MARKER_LOOKUPS];

void model_marker_lookups_forget(
	void)
{
	csmemset(model_marker_lookups, 0, sizeof(model_marker_lookups));

	return;
}
#endif

short model_find_marker(
	long model_index,
	char const *name)
{
	if (model_index != NONE && name && *name)
	{
		struct model *model = model_definition_get(model_index);
		short lower_bound = 0;
		short upper_bound = (short)model->markers.count - 1;
#ifdef HALO_CONSOLE_MARKER_LOOKUPS
		unsigned long slot = (((unsigned long)model_index * 2654435761UL) ^
			((unsigned long)(size_t)name >> 2)) % MODEL_MARKER_LOOKUPS;

		if (model_marker_lookups[slot].model_index == model_index && model_marker_lookups[slot].name == name)
		{
			short remembered = model_marker_lookups[slot].marker_index;

			if (remembered >= 0 && remembered < model->markers.count &&
				!_stricmp(name, TAG_BLOCK_GET_ELEMENT(&model->markers, remembered, struct model_marker)->name))
			{
				return remembered;
			}
		}
#endif

		while (lower_bound <= upper_bound)
		{
			short marker_index = (short)((lower_bound + upper_bound) / 2);
			struct model_marker *marker = TAG_BLOCK_GET_ELEMENT(
				&model->markers,
				marker_index,
				struct model_marker);
			long comparison = _stricmp(name, marker->name);

			if (comparison == 0)
			{
#ifdef HALO_CONSOLE_MARKER_LOOKUPS
				model_marker_lookups[slot].model_index = model_index;
				model_marker_lookups[slot].name = name;
				model_marker_lookups[slot].marker_index = marker_index;
#endif
				return marker_index;
			}
			if (comparison < 0)
			{
				upper_bound = marker_index - 1;
			}
			else
			{
				lower_bound = marker_index + 1;
			}
		}
	}

	return NONE;
}

real_matrix4x3 *model_get_default_inverse_matrix(
	struct model *model,
	short node_index)
{
	struct model_node *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct model_node);

	return &node->runtime_default_inverse_matrix;
}

short model_find_node(
	long model_index,
	char const *name)
{
	if (model_index!=NONE)
	{
		short node_index;
		struct model *model = model_definition_get(model_index);

		for (node_index = 0; node_index<model->nodes.count; node_index++)
		{
			struct model_node *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct model_node);

			if (!csstrcmp(node->name, name))
			{
				return node_index;
			}
		}
	}

	return NONE;
}

short model_get_marker_by_name(
	long model_index,
	char const *name,
	byte const *region_permutations,
	short const *node_remapping_table,
	short node_count,
	real_matrix4x3 const *node_matrices,
	boolean mirrored_flag,
	struct object_marker *markers,
	short maximum_marker_count)
{
	short result = 0;
	short marker_index = model_find_marker(model_index, name);

	match_assert("c:\\halo\\SOURCE\\models\\models.c", 760, node_matrices);
	match_assert("c:\\halo\\SOURCE\\models\\models.c", 761, markers);

	if (marker_index!=NONE)
	{
		short i;

		struct model *model = model_definition_get(model_index);
		struct model_marker* marker = TAG_BLOCK_GET_ELEMENT(&model->markers, marker_index, struct model_marker);
		/* port: the nodes the matrices passed in hold (a map's counts) */
		short matrix_count = node_remapping_table ?
			(short)MIN(node_count, MAXIMUM_NODES_PER_MODEL) :
			(short)MIN(model->nodes.count, MAXIMUM_NODES_PER_MODEL);

		for (i =0; i<marker->instances.count; i++)
		{
			struct model_marker_instance* instance = TAG_BLOCK_GET_ELEMENT(&marker->instances, i, struct model_marker_instance);

			/* port: a marker on a region or node the model doesn't have is
			skipped (a map's indices); the permutations passed in are an
			object's (retail's markers are on regions 5 at most) */
			if ((region_permutations && instance->region_index>=(stubbs_mode_active() ? STUBBS_MAXIMUM_REGIONS_PER_OBJECT : MAXIMUM_REGIONS_PER_OBJECT)) ||
				instance->node_index>=MIN(model->nodes.count, MAXIMUM_NODES_PER_MODEL))
			{
				model_data_error(model, "marker");
				continue;
			}

			if (!region_permutations ||
				region_permutations[instance->region_index]==instance->permutation_index HALO2(|| (instance->permutation_index==0xFF && __extension__ ({ boolean h2_model_marker_every_permutation(void); /* port: a made Halo 2 model's marker on every permutation of its region (h2_level.c) */ h2_model_marker_every_permutation(); }))))
			{
				struct object_marker *object_marker;
				short marker_node_index;

				if (result>=maximum_marker_count)
				{
					break;
				}

				marker_node_index = node_remapping_table ? node_remapping_table[instance->node_index] : instance->node_index;
				if (!VALID_INDEX(marker_node_index, matrix_count))
				{
					model_data_error(model, "marker");
					continue;
				}

				object_marker = &markers[result++];
				object_marker->node_index = marker_node_index;
				matrix4x3_from_point_and_quaternion(&object_marker->node_matrix, &instance->translation, &instance->rotation);
				match_assert(
					"c:\\halo\\SOURCE\\models\\models.c",
					785,
					object_marker->node_index>=0 && object_marker->node_index<(node_remapping_table ? node_count : model->nodes.count));
				
				matrix4x3_multiply(&node_matrices[object_marker->node_index], &object_marker->node_matrix, &object_marker->matrix);
				if (mirrored_flag)
				{
					negate_vector3d(&object_marker->matrix.left, &object_marker->matrix.left);
				}
			}
		}
	}

	return result;
}

void model_build_tangent_matrices(
	struct model *model)
{
	short geometry_index;

	for (geometry_index = 0; geometry_index < model->geometries.count; geometry_index++)
	{
		struct model_geometry *geometry = TAG_BLOCK_GET_ELEMENT(
			&model->geometries,
			geometry_index,
			struct model_geometry);
		short part_index;

		for (part_index = 0; part_index < geometry->parts.count; part_index++)
		{
			model_geometry_part_build_tangent_matrices(TAG_BLOCK_GET_ELEMENT(
				&geometry->parts,
				part_index,
				struct model_geometry_part));
		}
	}

	return;
}

static void model_geometry_part_build_tangent_matrices(
	struct model_geometry_part *part)
{
	return;
}

/* port: a map's model with an index past what it has */
static void model_data_error(
	struct model const *model,
	char const *problem)
{
	if (model_data_report_once(model))
	{
		error(
			_error_silent,
			"### ERROR a model (%ld nodes) has a bad %s index; it is skipped",
			model->nodes.count,
			problem);
	}

	return;
}

/* port_config.c's */
int config_boolean(const char *name);
double config_real(const char *name);
unsigned long config_changes(void);

#ifdef HALO_CONSOLE_PERFORMANCE_MODE
/* port: what performance mode multiplies a model's size on the screen by, 1
while it is off (halo_console_features.h) */
real console_performance_model_detail(void);
#endif

/* port: display.full_model_detail, every model drawn with its most detailed
geometry wherever it is, not the coarser ones the game swaps in as it gets
smaller on the screen. Drawing only: the game's state never reads it. */
#define FULL_MODEL_DETAIL_MAXIMUM_PIXELS 1000.0f

static boolean full_model_detail(
	void)
{
	static unsigned long read_at = (unsigned long)-1;
	static boolean full = FALSE;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		full = config_boolean("display.full_model_detail") != 0;
	}

	return full;
}

#ifdef HALO_CONSOLE_HANDHELD_DETAIL
/* port: display.model_detail (halo_console_features.h), Halo CE Vita's
"Model detail" (its HALO_MODEL_LOD_SCALE): a model's detail level is chosen
as if it covered that fraction of its pixels on the screen (0.75, Medium,
picks a coarser level a little sooner; 1 is the game's own). Which models
are drawn at all is the game's choice still (the scale is applied after the
cutoff), a model around the camera keeps the game's level, and a level is
raised again until no region loses a transparent part the game's level has
(a visor, a canopy, a shield). Drawing only: the game's state never reads it */
static real handheld_model_detail(
	void)
{
	static unsigned long read_at = (unsigned long)-1;
	static real scale = 1.0f;

	if (read_at != config_changes())
	{
		double value = config_real("display.model_detail");

		read_at = config_changes();
		scale = value > 0.05 && value < 1.0 ? (real)value : 1.0f;
	}

	return scale;
}

/* each geometry's count of transparent parts, four bits each for the first
64, worked out once per model tag and kept in a small table (the render's
alone) */
#define MODEL_TRANSPARENCY_COUNTED_GEOMETRIES 64

enum
{
	_model_transparency_lost_bit = 0
};

struct model_transparency
{
	long model_index;
	struct model const *model;
	unsigned long flags;
	unsigned char counts[MODEL_TRANSPARENCY_COUNTED_GEOMETRIES / 2];
};

static short model_geometry_transparent_part_count(
	struct model const *model,
	short geometry_index)
{
	struct model_geometry *geometry;
	short part_index, count = 0;

	if (geometry_index < 0 || geometry_index >= model->geometries.count)
		return 0;
	geometry = TAG_BLOCK_GET_ELEMENT(&model->geometries, geometry_index, struct model_geometry);
	for (part_index = 0; part_index < geometry->parts.count; part_index++)
	{
		struct model_geometry_part *part = TAG_BLOCK_GET_ELEMENT(&geometry->parts, part_index, struct model_geometry_part);
		struct model_shader_reference *shader_reference;
		struct shader *shader;

		if (!VALID_INDEX(part->shader_index, model->shaders.count) ||
			TEST_FLAG(part->flags, _model_geometry_part_stripped_bit))
			continue;
		shader_reference = TAG_BLOCK_GET_ELEMENT(&model->shaders, part->shader_index, struct model_shader_reference);
		if (shader_reference->shader.index == NONE)
			continue;
		shader = shader_definition_get(shader_reference->shader.index);
		if (shader_type_is_valid_for_model(shader->base.type) && shader_type_is_transparent(shader->base.type))
			count++;
	}
	return count;
}

static short model_transparent_part_count(
	struct model_transparency const *entry,
	short geometry_index)
{
	if (geometry_index < 0)
		return 0;
	if (geometry_index < MODEL_TRANSPARENCY_COUNTED_GEOMETRIES)
		return (entry->counts[geometry_index / 2] >> (4 * (geometry_index & 1))) & 15;
	return MIN(model_geometry_transparent_part_count(entry->model, geometry_index), 15);
}

static struct model_transparency const *model_transparency_get(
	long model_index,
	struct model const *model)
{
	static struct model_transparency cache[256];
	struct model_transparency *entry = &cache[(unsigned long)model_index & (NUMBEROF(cache) - 1)];
	short geometry_index, region_index, level;

	if (entry->model_index == model_index && entry->model == model)
		return entry;
	csmemset(entry, 0, sizeof(*entry));
	entry->model = model;
	for (geometry_index = 0;
		geometry_index < model->geometries.count && geometry_index < MODEL_TRANSPARENCY_COUNTED_GEOMETRIES;
		geometry_index++)
	{
		short count = model_geometry_transparent_part_count(model, geometry_index);

		entry->counts[geometry_index / 2] |= (unsigned char)(MIN(count, 15) << (4 * (geometry_index & 1)));
	}
	for (region_index = 0; region_index < model->regions.count; region_index++)
	{
		struct model_region *region = TAG_BLOCK_GET_ELEMENT(&model->regions, region_index, struct model_region);
		short permutation_index;

		for (permutation_index = 0; permutation_index < region->permutations.count; permutation_index++)
		{
			struct model_region_permutation *permutation = TAG_BLOCK_GET_ELEMENT(
				&region->permutations, permutation_index, struct model_region_permutation);
			short highest = model_transparent_part_count(entry,
				permutation->geometry_indices[NUMBER_OF_DETAIL_LEVELS_PER_MODEL-1]);

			for (level = 0; level < NUMBER_OF_DETAIL_LEVELS_PER_MODEL; level++)
			{
				if (model_transparent_part_count(entry, permutation->geometry_indices[level]) < highest)
					entry->flags |= FLAG(_model_transparency_lost_bit);
			}
		}
	}
	entry->model_index = model_index;
	return entry;
}

/* the lowered level raised again (to at most the game's) until no region of
the drawn permutations has fewer transparent parts than at the game's level */
static short model_detail_level_keeping_transparency(
	struct model_transparency const *entry,
	struct model const *model,
	char const *region_permutation_indices,
	short region_permutation_count,
	short level,
	short game_level)
{
	for (; level < game_level; level++)
	{
		short region_index;
		boolean lost = FALSE;

		for (region_index = 0; region_index < model->regions.count && region_index < region_permutation_count && !lost;
			region_index++)
		{
			struct model_region *region = TAG_BLOCK_GET_ELEMENT(&model->regions, region_index, struct model_region);
			char permutation_index = region_permutation_indices[region_index];
			struct model_region_permutation *permutation;

			if (permutation_index < 0 || permutation_index >= region->permutations.count)
				continue;
			permutation = TAG_BLOCK_GET_ELEMENT(&region->permutations, permutation_index, struct model_region_permutation);
			lost = model_transparent_part_count(entry, permutation->geometry_indices[level]) <
				model_transparent_part_count(entry, permutation->geometry_indices[game_level]);
		}
		if (!lost)
			break;
	}
	return level;
}

/* the level display.model_detail gives a model the game draws at game_level:
the game's own for a model whose bounding sphere holds the camera (it fills
the view at any level, and its highest level can carry what the lower ones
leave out for the view from inside: a10's cryotube, Halo CE Vita's #29) */
static short handheld_model_detail_level(
	long model_index,
	struct model const *model,
	real level_of_detail_pixels,
	char const *region_permutation_indices,
	short region_permutation_count,
	real_point3d const *centroid,
	real radius,
	short game_level)
{
	real scale = handheld_model_detail();
	short level = game_level;

	if (scale >= 1.0f || game_level <= 0 ||
		(centroid && radius > 0.0f && distance_squared3d(centroid, &render.camera.position) < radius * radius))
	{
		return game_level;
	}
	level_of_detail_pixels *= scale;
	while (level>0 && level_of_detail_pixels<model->detail_cutoff_pixels[level])
	{
		level--;
	}
	if (level < game_level)
	{
		struct model_transparency const *entry = model_transparency_get(model_index, model);

		if (TEST_FLAG(entry->flags, _model_transparency_lost_bit))
		{
			level = model_detail_level_keeping_transparency(entry, model, region_permutation_indices,
				region_permutation_count, level, game_level);
		}
	}
	return level;
}
#endif

#ifdef HALO_CONSOLE_FILL_SAVERS
/* port: render_window's late sky (render.c, #1555): box (x0, y0, x1, y1,
the viewport's -1 to 1, y down) grown by the screen box of a model's parts
as node_matrices skin them (every geometry, whichever detail level is
drawn), seen through frustum at the first-person weapon's view width
(scale: first_person_weapon_projection_scale); its transparent parts only,
unless all_parts. Each vertex as the skinning draws it: its two nodes'
points, weighted. FALSE: no box can be told (a vertex at or behind the
eye, a part without compressed vertices, a node the matrices lack): the
caller takes the whole screen */
boolean model_screen_box_grow(
	long model_definition_index,
	real_matrix4x3 const *node_matrices,
	short node_count,
	struct render_frustum const *frustum,
	real scale,
	boolean all_parts,
	real *box)
{
	struct model *model = model_definition_get(model_definition_index);
	short geometry_index;

	for (geometry_index = 0; geometry_index<model->geometries.count; geometry_index++)
	{
		struct model_geometry *geometry = TAG_BLOCK_GET_ELEMENT(&model->geometries, geometry_index, struct model_geometry);
		short part_index;

		for (part_index = 0; part_index<geometry->parts.count; part_index++)
		{
			struct model_geometry_part *part = TAG_BLOCK_GET_ELEMENT(&geometry->parts, part_index, struct model_geometry_part);
			struct model_vertex_compressed const *vertices;
			long vertex_index;

			if (TEST_FLAG(part->flags, _model_geometry_part_stripped_bit) ||
				!VALID_INDEX(part->shader_index, model->shaders.count))
			{
				continue;
			}
			if (!all_parts)
			{
				struct model_shader_reference *shader_reference = TAG_BLOCK_GET_ELEMENT(
					&model->shaders, part->shader_index, struct model_shader_reference);
				struct shader *shader = shader_definition_get(shader_reference->shader.index);

				if (!shader_type_is_transparent(shader->base.type))
				{
					continue;
				}
			}
			if (part->compressed_vertices.count<=0)
			{
				return FALSE;
			}
			vertices = (struct model_vertex_compressed const *)xbox_pointer(part->compressed_vertices.address);
			for (vertex_index = 0; vertex_index<part->compressed_vertices.count; vertex_index++)
			{
				struct model_vertex_compressed const *vertex = &vertices[vertex_index];
				short node_index0 = (short)(vertex->nodes[0] / 3);
				short node_index1 = (short)(vertex->nodes[1] / 3);
				real weight0 = (real)vertex->node_weight * (1.f / 32767.f);
				real weight1 = 1.f - weight0;
				real_point3d point0 = { 0.f, 0.f, 0.f };
				real_point3d point1 = { 0.f, 0.f, 0.f };
				real_point3d point;
				real_point3d view_point;
				real x, y;

				if (node_index0>=node_count || node_index1>=node_count)
				{
					return FALSE;
				}
				matrix4x3_transform_point(&node_matrices[node_index0], &vertex->position, &point0);
				matrix4x3_transform_point(&node_matrices[node_index1], &vertex->position, &point1);
				point.x = point0.x * weight0 + point1.x * weight1;
				point.y = point0.y * weight0 + point1.y * weight1;
				point.z = point0.z * weight0 + point1.z * weight1;
				matrix4x3_transform_point(&frustum->world_to_view, &point, &view_point);
				if (view_point.z > -0.001f)
				{
					return FALSE;
				}
				x = (frustum->projection_matrix[0][0] * view_point.x + frustum->projection_matrix[2][0] * view_point.z) / -view_point.z;
				y = (frustum->projection_matrix[1][1] * view_point.y + frustum->projection_matrix[2][1] * view_point.z) / -view_point.z;
				x = x * scale - (1.f - scale) * frustum->projection_matrix[2][0];
				y = -(y * scale - (1.f - scale) * frustum->projection_matrix[2][1]);
				if (x<box[0]) box[0] = x;
				if (y<box[1]) box[1] = y;
				if (x>box[2]) box[2] = x;
				if (y>box[3]) box[3] = y;
			}
		}
	}

	return TRUE;
}

#endif
void render_model(
	long model_index,
	real level_of_detail_pixels,
	real_matrix4x3 const *node_matrices,
	char const *region_permutation_indices,
	real_rgb_color const *change_colors,
	real const *function_values,
	struct render_lighting const *lighting,
	real_point3d const *centroid,
	real radius,
	struct render_model_effect const *model_effect,
	long unique_identifier,
	short forced_shader_permutation_index,
	unsigned long flags)
{
	struct model *model = model_definition_get(model_index);

	HALO2(HALO2_DRAW_LABEL_MODEL(model_index, lighting, flags, TEST_FLAG(flags, _render_model_first_person_bit) ? 1 : 0))
	profile_enter(render_model_section);

	match_assert("c:\\halo\\SOURCE\\models\\models.c", 82, lighting);

	if (model->node_list_checksum==CORTANA_MODEL_NODE_LIST_CHECKSUM &&
		TEST_FLAG(global_scenario_get()->flags, _scenario_cortana_hack_bit))
	{
		rasterizer_model_cortana_hack = TRUE;
	}
	else
	{
		rasterizer_model_cortana_hack = FALSE;
	}

#ifdef HALO_CONSOLE_PERFORMANCE_MODE
	/* port: models count as smaller, so that they go to their coarser
	geometry sooner and the smallest are not drawn at all */
	level_of_detail_pixels *= console_performance_model_detail();
#endif

	if (level_of_detail_pixels>=model->detail_cutoff_pixels[0] || TEST_FLAG(flags, _render_model_shadow_bit))
	{
		real_matrix4x3 relative_node_matrices[MAXIMUM_NODES_PER_MODEL];
		struct rasterizer_model_begin_parameters model_parameters;
		short geometry_detail_level_index;
		short node_index;
		/* port: how many regions the permutations passed in hold (an
		object's; the default's otherwise) */
		short region_permutation_count = region_permutation_indices ?
			(stubbs_mode_active() ? STUBBS_MAXIMUM_REGIONS_PER_OBJECT : MAXIMUM_REGIONS_PER_OBJECT) :
			MAXIMUM_REGIONS_PER_MODEL;
		/* port: no more nodes than relative_node_matrices holds (a map's count) */
		short node_count = (short)MIN(model->nodes.count, MAXIMUM_NODES_PER_MODEL);

		if (!region_permutation_indices)
		{
			region_permutation_indices = default_render_model_region_permutation_indices;
		}
		if (!model_effect)
		{
			model_effect = &default_render_model_effect;
		}
		if (!change_colors)
		{
			change_colors = default_render_model_change_colors;
		}
		HALO2({ extern void const *h3_obj8_draw_colours(long, int, void const *); change_colors = (real_rgb_color const *)h3_obj8_draw_colours(unique_identifier, TEST_FLAG(flags, _render_model_first_person_bit) ? 1 : 0, change_colors); })
		if (!function_values)
		{
			function_values = default_function_values;
		}
		if (!centroid)
		{
			centroid = &node_matrices->position;
		}

		if (node_matrices)
		{
#ifdef CONSOLE_FAST_PATHS_NEON
			/* port: the same products in NEON (console_fast_paths.h) */
			unsigned long fast_paths = console_fast_paths();

			if ((fast_paths & CONSOLE_FAST_PATHS_NODE_COMPOSE) && node_count>0)
			{
				/* (the block's elements one after another: node_count is at
				most the block's count, so every one is the macro's) */
				struct model_node *nodes = TAG_BLOCK_GET_ELEMENT(&model->nodes, 0, struct model_node);

				for (node_index = 0; node_index<node_count; node_index++)
				{
					console_neon_matrix4x3_multiply(
						&node_matrices[node_index],
						&nodes[node_index].runtime_default_inverse_matrix,
						&relative_node_matrices[node_index]);
				}
				if (fast_paths & CONSOLE_FAST_PATHS_VERIFY)
				{
					for (node_index = 0; node_index<node_count; node_index++)
					{
						real_matrix4x3 checked;

						matrix4x3_multiply(
							&node_matrices[node_index],
							&TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct model_node)->runtime_default_inverse_matrix,
							&checked);
						console_fast_paths_checked(CONSOLE_FAST_PATHS_NODE_COMPOSE,
							!csmemcmp(&checked, &relative_node_matrices[node_index], sizeof(checked)));
					}
				}
			}
			else
#endif
			for (node_index = 0; node_index<node_count; node_index++)
			{
				struct model_node *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct model_node);

				matrix4x3_multiply(
					&node_matrices[node_index],
					&node->runtime_default_inverse_matrix,
					&relative_node_matrices[node_index]);
			}
		}
		else
		{
			for (node_index = 0; node_index<node_count; node_index++)
			{
				relative_node_matrices[node_index] = render.frustum.world_to_view;
			}
		}

		geometry_detail_level_index = NUMBER_OF_DETAIL_LEVELS_PER_MODEL-1;
		while (geometry_detail_level_index>0 &&
			level_of_detail_pixels<model->detail_cutoff_pixels[geometry_detail_level_index])
		{
			geometry_detail_level_index--;
		}
#ifdef HALO_CONSOLE_HANDHELD_DETAIL
		geometry_detail_level_index = handheld_model_detail_level(model_index, model, level_of_detail_pixels,
			region_permutation_indices, region_permutation_count, centroid, radius, geometry_detail_level_index);
#endif
		if (full_model_detail())
		{
			/* port: the most detailed level a model gets when it is drawn
			whole on the screen, not one the game keeps for a camera that is
			inside or right against it: a cutoff past FULL_MODEL_DETAIL_MAXIMUM_PIXELS
			marks one, as the cryo tube's on The Pillar of Autumn has (its
			super high geometry has no Master Chief's head, so the camera in
			the tube can see out). Such a level is still drawn when the model
			is that big on the screen. */
			short full_detail_level_index = NUMBER_OF_DETAIL_LEVELS_PER_MODEL-1;

			while (full_detail_level_index>geometry_detail_level_index &&
				model->detail_cutoff_pixels[full_detail_level_index]>FULL_MODEL_DETAIL_MAXIMUM_PIXELS)
			{
				full_detail_level_index--;
			}
			geometry_detail_level_index = full_detail_level_index;
		}
		if (rasterizer_debug_options.debug_model_lod!=NONE)
		{
			geometry_detail_level_index = PIN(rasterizer_debug_options.debug_model_lod, 0, NUMBER_OF_DETAIL_LEVELS_PER_MODEL-1);
		}
		match_assert(
			"c:\\halo\\SOURCE\\models\\models.c",
			169,
			geometry_detail_level_index>=0 && geometry_detail_level_index<NUMBER_OF_DETAIL_LEVELS_PER_MODEL);

		if (!TEST_FLAG(flags, _render_model_shadow_bit))
		{
			/* (the two highest of the five levels: high and super high) */
			HALO_PERF_COUNT(_halo_perf_models, 1);
			HALO_PERF_COUNT(_halo_perf_models_high_lod, geometry_detail_level_index>=NUMBER_OF_DETAIL_LEVELS_PER_MODEL-2);

			if (render_model_nodes)
			{
				for (node_index = 0; node_index<node_count; node_index++)
				{
					struct model_node *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct model_node);

					/* port: and the parent is one the model has (a map's index) */
					if (VALID_INDEX(node->parent_node_index, node_count))
					{
						render_debug_line(
							TRUE,
							&node_matrices[node_index].position,
							&node_matrices[node->parent_node_index].position,
							global_real_argb_white);
					}
					render_debug_matrix(TRUE, &node_matrices[node_index], 0.05f);
				}
			}

			if (render_model_markers)
			{
				short marker_index;

				for (marker_index = 0; marker_index<model->markers.count; marker_index++)
				{
					struct model_marker *marker = TAG_BLOCK_GET_ELEMENT(&model->markers, marker_index, struct model_marker);
					short instance_index;

					for (instance_index = 0; instance_index<marker->instances.count; instance_index++)
					{
						struct model_marker_instance *instance = TAG_BLOCK_GET_ELEMENT(
							&marker->instances,
							instance_index,
							struct model_marker_instance);

						/* port: and the region and node are ones the model has room
						for (a map's indices) */
						if (instance->region_index<region_permutation_count &&
							instance->node_index<node_count &&
							region_permutation_indices[instance->region_index]==instance->permutation_index)
						{
							real_matrix4x3 marker_matrix;

							matrix4x3_from_point_and_quaternion(&marker_matrix, &instance->translation, &instance->rotation);
							matrix4x3_multiply(&node_matrices[instance->node_index], &marker_matrix, &marker_matrix);
							render_debug_matrix(FALSE, &marker_matrix, 0.05f);
							render_debug_string_at_point(FALSE, &marker_matrix.position, marker->name, global_real_argb_white);
						}
					}
				}
			}

			if (render_model_vertex_counts || render_model_index_counts)
			{
				short maximum_actual_detail_level_index = geometry_detail_level_index;
				boolean has_unstripped_parts = FALSE;
				short vertex_count = 0;
				short index_count = 0;
				short region_index;
				real distance;

				/* port: the regions and permutations render_model_parts draws (a
				map's counts and indices) */
				for (region_index = 0; region_index<MIN(model->regions.count, region_permutation_count); region_index++)
				{
					struct model_region *region = TAG_BLOCK_GET_ELEMENT(&model->regions, region_index, struct model_region);
					char permutation_index = region_permutation_indices[region_index];

					if (VALID_INDEX(permutation_index, region->permutations.count))
					{
						struct model_region_permutation *permutation = TAG_BLOCK_GET_ELEMENT(
							&region->permutations,
							permutation_index,
							struct model_region_permutation);
						short actual_detail_level_index;
						short geometry_index;

						for (actual_detail_level_index = geometry_detail_level_index+1;
							actual_detail_level_index<NUMBER_OF_DETAIL_LEVELS_PER_MODEL;
							actual_detail_level_index++)
						{
							if (permutation->geometry_indices[actual_detail_level_index]!=
								permutation->geometry_indices[geometry_detail_level_index])
							{
								break;
							}
						}
						match_assert("c:\\halo\\SOURCE\\models\\models.c", 247, actual_detail_level_index > 0);
						actual_detail_level_index--;
						match_assert(
							"c:\\halo\\SOURCE\\models\\models.c",
							249,
							(actual_detail_level_index >= 0) && (actual_detail_level_index < NUMBER_OF_DETAIL_LEVELS_PER_MODEL));
						maximum_actual_detail_level_index = MAX(maximum_actual_detail_level_index, actual_detail_level_index);

						geometry_index = permutation->geometry_indices[geometry_detail_level_index];
						if (VALID_INDEX(geometry_index, model->geometries.count))
						{
							struct model_geometry *geometry = TAG_BLOCK_GET_ELEMENT(&model->geometries, geometry_index, struct model_geometry);
							short part_index;

							for (part_index = 0; part_index<geometry->parts.count; part_index++)
							{
								struct model_geometry_part *part = TAG_BLOCK_GET_ELEMENT(&geometry->parts, part_index, struct model_geometry_part);

								vertex_count+= part->vertex_buffer.count;
								switch (part->triangle_buffer.type)
								{
								case _triangle_buffer_type_triangles:
									index_count+= 3*part->triangle_buffer.count;
									has_unstripped_parts = TRUE;
									break;
								case _triangle_buffer_type_precompiled_strip:
									index_count+= part->triangle_buffer.count+2;
									break;
								default:
									match_assert("c:\\halo\\SOURCE\\models\\models.c", 276, !"unreachable");
								}
							}
						}
					}
				}

				distance = fabs(
					render.frustum.world_to_view.forward.k*centroid->x +
					render.frustum.world_to_view.left.k*centroid->y +
					render.frustum.world_to_view.up.k*centroid->z +
					render.frustum.world_to_view.position.z);
				level_of_detail_pixels = distance/render.frustum.projection_world_to_screen.j*level_of_detail_pixels*0.5f;
				if (level_of_detail_pixels>0.0001f)
				{
					real_argb_color const *detail_level_colors[NUMBER_OF_DETAIL_LEVELS_PER_MODEL];
					real_argb_color const *color;
					char string[256];
					real_point3d point;

					detail_level_colors[0] = global_real_argb_blue;
					detail_level_colors[1] = global_real_argb_green;
					detail_level_colors[2] = global_real_argb_yellow;
					detail_level_colors[3] = global_real_argb_orange;
					detail_level_colors[4] = global_real_argb_red;
					color = detail_level_colors[maximum_actual_detail_level_index];
					if (has_unstripped_parts && (game_time_get()+model_index)%30<15)
					{
						color = global_real_argb_white;
					}

					csstrcpy(string, "");
					if (render_model_vertex_counts)
					{
						_snprintf(string+csstrlen(string), sizeof(string)-csstrlen(string), "%d", vertex_count);
					}
					if (render_model_vertex_counts && render_model_index_counts)
					{
						_snprintf(string+csstrlen(string), sizeof(string)-csstrlen(string), "/");
					}
					if (render_model_index_counts)
					{
						_snprintf(string+csstrlen(string), sizeof(string)-csstrlen(string), "%d", index_count);
					}

					set_real_point3d(&point, centroid->x, centroid->y, centroid->z+level_of_detail_pixels);
					render_debug_string_at_point(FALSE, &point, string, color);
				}
			}
		}

		model_parameters.unique_identifier = unique_identifier;
		model_parameters.lighting = *lighting;
		model_parameters.centroid = *centroid;
		model_parameters.radius = radius;
		model_parameters.effect = *model_effect;
		model_parameters.animation.colors = change_colors;
		model_parameters.animation.values = function_values;
		model_parameters.skinning.node_matrices = relative_node_matrices;
#ifdef HALO_CUSTOM_EDITION
		/* port: no more than the renderer skins (rasterizer_set_model_skinning's
		RASTERIZER_MAXIMUM_NODES_PER_MODEL). A Custom Edition model may have
		more nodes, up to the model's maximum (a first-person weapon's, the
		arms' nodes and its own), whose vertices are checked to be skinned to
		none past them (port/common/content/game/ce_models.c) */
		model_parameters.skinning.node_matrix_count =
			MIN(node_count, RASTERIZER_MAXIMUM_NODES_PER_MODEL - 1);
#else
		model_parameters.skinning.node_matrix_count = node_count;
#endif
		model_parameters.geometry_flags = 0;
		model_parameters.base_map_scale = model->base_map_scale;

		if (TEST_FLAG(flags, _render_model_immediate_bit))
		{
			model_parameters.geometry_flags = FLAG(_rasterizer_geometry_no_sort_bit) |
				FLAG(_rasterizer_geometry_no_queue_bit) |
				FLAG(_rasterizer_geometry_no_fog_bit) |
				FLAG(_rasterizer_geometry_no_zbuffer_bit) |
				FLAG(_rasterizer_geometry_sky_bit);
			/* port: (Halo 3 mode) its sky depth-tested (halo3_mode_sky_depth; render_window clears the
			depth after it) */
			if (halo3_mode_sky_depth())
				SET_FLAG(model_parameters.geometry_flags, _rasterizer_geometry_no_zbuffer_bit, FALSE);
		}
		SET_FLAG(model_parameters.geometry_flags, _rasterizer_geometry_atmospheric_fog_but_no_planar_fog_bit, TEST_FLAG(flags, _render_model_no_planar_fog_bit));
		SET_FLAG(model_parameters.geometry_flags, _rasterizer_geometry_first_person_bit, TEST_FLAG(flags, _render_model_first_person_bit));

		if (TEST_FLAG(flags, _render_model_shadow_bit))
		{
			rasterizer_environment_shadow_model_begin(&model_parameters);
		}
		else
		{
			/* port: Stubbs's model shaders' bump maps are drawn by the
			detail level (stubbs_looks.c) */
			if (stubbs_mode_active())
				stubbs_looks_model_detail_level(geometry_detail_level_index);
			rasterizer_model_begin(&model_parameters, FALSE);
		}
		render_model_parts(
			model,
			region_permutation_indices,
			region_permutation_count,
			&model_parameters.skinning,
			unique_identifier,
			geometry_detail_level_index,
			forced_shader_permutation_index,
			flags);
		if (TEST_FLAG(flags, _render_model_shadow_bit))
		{
			rasterizer_environment_shadow_model_end();
		}
		else
		{
			rasterizer_model_end();
			if (stubbs_mode_active())
				stubbs_looks_model_detail_level(NONE);
		}
	}

	rasterizer_model_cortana_hack = FALSE;

	profile_exit(render_model_section);

	return;
}

/* port: TRUE the first time a map's model, animation or other tag data is
found bad. The checks run every frame; the report goes out once. */
boolean model_data_report_once(
	void const *data)
{
	static void const *reported_data[32];
	static long next_reported_index = 0;
	/* (and no more than this many reports in all: with more bad tags than
	the list holds, each would push another out and be reported again
	every frame) */
	static long report_count = 0;
	long reported_index;

	for (reported_index = 0; reported_index<(long)NUMBEROF(reported_data); reported_index++)
	{
		if (reported_data[reported_index]==data)
		{
			return FALSE;
		}
	}
	if (report_count >= 4 * (long)NUMBEROF(reported_data))
	{
		return FALSE;
	}
	report_count++;
	reported_data[next_reported_index] = data;
	next_reported_index = (next_reported_index+1)%(long)NUMBEROF(reported_data);

	return TRUE;
}
