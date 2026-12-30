/*
The call trace's driver for rasterizer_xbox_active_camouflage.c: the
primary target cached (turned off, not visible, visible once and with
multiple passes, with a first-person depth range to put back and without),
and camouflaged groups drawn: fully cloaked and partly (the model drawn
underneath, with and without its lighting and animation, and skipped with
no node matrices), first person and not, two sided and not, tinting edges
by density and not, hyper-stealth, turned off and on another target.
*/

#include "cseries.h"
#include "bitmaps/bitmaps_inlines.h"
#include "game/game_globals.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_active_camouflage.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/rasterizer_model_types.h"
#include "rasterizer/rasterizer_models.h"
#include "rasterizer/rasterizer_transparent_geometry.h"
#include "rasterizer/common/rasterizer_common.h"
#include "shaders/shader_definitions.h"
#include "shaders/shaders.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_internal.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"

void trace(char const *format, ...);
void d3d8_log_begin(void);
void d3d8_log_end(void);

struct rasterizer_debug_options rasterizer_debug_options;
struct rasterizer_window_begin_parameters global_window_parameters;
struct rasterizer_frame_begin_parameters global_frame_parameters;
struct pixel_shader_definition pixel_shader;
static struct game_globals_rasterizer_data rasterizer_data;
struct game_globals_rasterizer_data *global_rasterizer_data = &rasterizer_data;
int halo_perf_log_on;
unsigned long halo_perf_counters[64];

/* (a model shader, as rasterizer_xbox_active_camouflage.c lays it out) */
struct shader_model_properties
{
	word flags;
	short type;
	byte reserved04[0xC];
	real translucency;
	byte reserved14[0x10];
	short change_color_source;
	byte reserved26[0x1E];
	word self_illumination_flags;
	short pad46;
	short self_illumination_color_source;
	short self_illumination_animation_function;
	real self_illumination_animation_period;
	real_rgb_color self_illumination_animation_color_lower_bound;
	real_rgb_color self_illumination_animation_color_upper_bound;
	byte reserved68[0xC];
	real map_u_scale;
	real map_v_scale;
	struct tag_reference base_map;
	byte reserved8C[8];
	struct tag_reference multipurpose_map;
	byte reservedA4[8];
	short detail_function;
	short detail_mask;
	real detail_map_scale;
	struct tag_reference detail_map;
	real detail_map_v_scale;
	byte reservedC8[0xC];
	struct shader_texture_animation texture_animation;
	byte reserved10C[8];
	real reflection_falloff_distance;
	real reflection_cutoff_distance;
	real perpendicular_brightness;
	real_rgb_color perpendicular_tint_color;
	real parallel_brightness;
	real_rgb_color parallel_tint_color;
	struct tag_reference reflection_cube_map;
};

struct shader_model_definition
{
	struct shader shader;
	struct shader_model_properties model;
};

/* (a transparent geometry group, as the file has it on a 32-bit build; a
64-bit one's header has its own) */
#ifndef HALO_64BIT
struct transparent_geometry_group
{
	unsigned long geometry_flags;
	long object_index;
	long source_object_index;
	struct shader *shader;
	short shader_permutation_index;
	word pad12;
	struct render_model_effect effect;
	real_vector2d model_base_map_scale;
	long dynamic_triangle_buffer_index;
	struct triangle_buffer const *triangle_buffer;
	long first_triangle_index;
	long triangle_count;
	long dynamic_vertex_buffer_index;
	struct vertex_buffer const *vertex_buffer;
	struct bitmap_data const *lightmap;
	real_matrix4x3 const *node_matrices;
	short node_matrix_count;
	word pad66;
	struct render_lighting const *lighting;
	struct render_animation const *animation;
	real z_sort;
	real_point3d centroid;
	real_plane3d plane;
	long sorted_index;
	short previous_group_presorted_index;
	short next_group_presorted_index;
	long active_camouflage_transparent_source_object_index;
	boolean sort_last;
	boolean cortana_hack;
	byte pad9E[2];
};

#endif

/* ---------- the game's functions it calls, logged */

static real depth_minimum = 0.0f, depth_maximum = 1.0f;

void rasterizer_set_target_as_texture(short stage, short target, short maximum_mipmap_level)
{
	trace("rasterizer_set_target_as_texture %d %d %d\n", stage, target, maximum_mipmap_level);
}

void rasterizer_set_vertex_shader_permutation(short vertex_shader_index, short vertex_type, short permutation_index)
{
	trace("rasterizer_set_vertex_shader_permutation %d %d %d\n", vertex_shader_index, vertex_type, permutation_index);
}

void rasterizer_set_pixel_shader(struct pixel_shader_definition const *definition)
{
	unsigned long const *words = (unsigned long const *)definition;
	unsigned long index;

	trace("rasterizer_set_pixel_shader");
	for (index = 0; index < sizeof(*definition) / sizeof(*words); index++)
		trace(" %lx", words[index]);
	trace("\n");
}

void rasterizer_get_depth_range(real *minimum, real *maximum)
{
	trace("rasterizer_get_depth_range\n");
	*minimum = depth_minimum;
	*maximum = depth_maximum;
}

void rasterizer_set_depth_range(real minimum, real maximum)
{
	trace("rasterizer_set_depth_range %a %a\n", (double)minimum, (double)maximum);
}

void rasterizer_set_target(short target, short mipmap_index, pixel32 background_color, boolean clear,
	boolean use_zbuffer)
{
	trace("rasterizer_set_target %d %d %lx %d %d\n", target, mipmap_index, (unsigned long)background_color, clear,
		use_zbuffer);
}

void rasterizer_set_stencil_mode(long mode) { trace("rasterizer_set_stencil_mode %ld\n", mode); }

void rasterizer_secondary_render_target_debug(rectangle2d *bounds)
{
	trace("rasterizer_secondary_render_target_debug %d %d %d %d\n", bounds->x0, bounds->y0, bounds->x1, bounds->y1);
}

struct shader *shader_get_and_verify_type(struct shader *shader, short type)
{
	trace("shader_get_and_verify_type %d %d\n", shader->base.type, type);
	return shader;
}

void rasterizer_set_frustum_z(real near_z, real far_z)
{
	trace("rasterizer_set_frustum_z %a %a\n", (double)near_z, (double)far_z);
}

union point2d *rasterizer_set_texture(short stage, short bitmap_type, short bitmap_usage, long bitmap_definition_index,
	short bitmap_sequence_index)
{
	trace("rasterizer_set_texture %d %d %d %ld %d\n", stage, bitmap_type, bitmap_usage, bitmap_definition_index,
		bitmap_sequence_index);
	return NULL;
}

boolean rasterizer_set_texture_direct(short stage, long bitmap_group_index, short bitmap_index)
{
	trace("rasterizer_set_texture_direct %d %ld %d\n", stage, bitmap_group_index, bitmap_index);
	return TRUE;
}

short rasterizer_transparent_geometry_get_primary_vertex_type(struct transparent_geometry_group const *group)
{
	(void)group;
	trace("rasterizer_transparent_geometry_get_primary_vertex_type\n");
	return _rasterizer_vertex_type_model_compressed;
}

void rasterizer_transparent_geometry_group_draw__internal(struct transparent_geometry_group const *group,
	boolean has_lightmap)
{
	trace("rasterizer_transparent_geometry_group_draw__internal %ld %d\n", group->triangle_count, has_lightmap);
}

void shader_texture_animation_evaluate(struct shader_texture_animation const *animation,
	struct render_animation const *render_animation, real u_scale, real v_scale, real u_offset, real v_offset,
	real rotation, real time, real_vector4d *u_transform, real_vector4d *v_transform)
{
	(void)animation; (void)render_animation; (void)rotation;
	trace("shader_texture_animation_evaluate %a %a %a\n", (double)u_scale, (double)v_scale, (double)time);
	u_transform->n[0] = u_scale; u_transform->n[3] = u_offset;
	v_transform->n[1] = v_scale; v_transform->n[3] = v_offset;
}

void rasterizer_profile_enable(boolean enable) { trace("rasterizer_profile_enable %d\n", enable); }
void rasterizer_models_begin(boolean skip) { trace("rasterizer_models_begin %d\n", skip); }
void rasterizer_models_end(void) { trace("rasterizer_models_end\n"); }
void rasterizer_model_end(void) { trace("rasterizer_model_end\n"); }

void rasterizer_model_begin(struct rasterizer_model_begin_parameters const *parameters, boolean is_dynamic)
{
	trace("rasterizer_model_begin %lx %d %d %a %d %d %d\n", parameters->geometry_flags,
		parameters->skinning.node_matrix_count, parameters->lighting.point_light_count,
		(double)parameters->base_map_scale.i, parameters->animation.colors != NULL, parameters->effect.type,
		is_dynamic);
}

void rasterizer_model_draw(struct shader *shader, short shader_permutation_index,
	struct triangle_buffer const *triangle_buffer, long dynamic_triangle_buffer_index, long triangle_count,
	struct vertex_buffer const *vertex_buffer, long dynamic_vertex_buffer_index)
{
	(void)shader; (void)triangle_buffer; (void)vertex_buffer;
	trace("rasterizer_model_draw %d %ld %ld %ld\n", shader_permutation_index, dynamic_triangle_buffer_index,
		triangle_count, dynamic_vertex_buffer_index);
}

void SetRenderStateSmart(D3DRENDERSTATETYPE state, unsigned long value)
{
	trace("SetRenderStateSmart %d %lu\n", (int)state, value);
	IDirect3DDevice8_SetRenderState(global_d3d_device, state, value);
}

real real_alpha_out_of_range(real alpha)
{
	return alpha < 0.0f ? 0.0f : 1.0f;
}

/* ---------- the driver */

static struct shader_model_definition model;

static void cache(char const *what)
{
	trace("== cache: %s\n", what);
	rasterizer_active_camouflage_cache_primary_render_target();
}

int main(void)
{
	static real_matrix4x3 nodes[2];
	static struct render_lighting lighting;
	static real_rgb_color colors[4];
	static real values[4];
	static struct render_animation animation;
	struct transparent_geometry_group group;

	d3d8_log_begin();
	global_window_parameters.camera.viewport_bounds.x0 = 8;
	global_window_parameters.camera.viewport_bounds.y0 = 16;
	global_window_parameters.camera.viewport_bounds.x1 = 632;
	global_window_parameters.camera.viewport_bounds.y1 = 464;
	global_frame_parameters.game_time_sec = 3.5f;
	rasterizer_globals.first_person_weapon_near_clip_distance = 0.0625f;
	rasterizer_globals.first_person_weapon_far_clip_distance = 4.0f;
	rasterizer_data.active_camouflage_distortion.index = 40;
	rasterizer_data.active_camouflage_refraction_amount = 2.0f;
	rasterizer_data.active_camouflage_distance_falloff = 0.5f;
	rasterizer_data.active_camouflage_tint_color.red = 0.25f;
	rasterizer_data.active_camouflage_hyper_stealth_refraction_amount = 4.0f;
	rasterizer_data.active_camouflage_hyper_stealth_distance_falloff = 0.25f;
	rasterizer_data.active_camouflage_hyper_stealth_tint_color.blue = 0.75f;

	rasterizer_debug_options.active_camouflage_enabled = FALSE;
	rasterizer_active_camouflage_set_visibility(TRUE);
	cache("turned off");
	rasterizer_debug_options.active_camouflage_enabled = TRUE;
	rasterizer_active_camouflage_set_visibility(FALSE);
	cache("not visible");
	rasterizer_active_camouflage_set_visibility(TRUE);
	cache("visible");
	cache("visible, once only");
	rasterizer_debug_options.active_camouflage_multipass_enabled = TRUE;
	depth_maximum = 0.25f;
	rasterizer_active_camouflage_set_visibility(TRUE);
	cache("multiple passes, a first-person depth range");
	cache("multiple passes, again");
	depth_maximum = 1.0f;

	model.shader.base.type = 4;
	model.model.base_map.index = 20;
	model.model.map_u_scale = 2.0f;
	model.model.map_v_scale = 3.0f;
	model.model.detail_map_scale = 8.0f;
	model.model.detail_map_v_scale = 0.5f;
	colors[0].red = 0.5f;
	animation.colors = colors;
	animation.values = values;
	lighting.point_light_count = 2;

	csmemset(&group, 0, sizeof(group));
	group.shader = &model.shader;
	group.shader_permutation_index = 1;
	group.effect.type = 1;
	group.effect.intensity = 1.0f;
	group.model_base_map_scale.i = 1.5f;
	group.model_base_map_scale.j = 2.5f;
	group.triangle_count = 30;
	group.dynamic_triangle_buffer_index = 2;
	group.dynamic_vertex_buffer_index = NONE;
	group.animation = &animation;
	group.centroid.x = 3.0f;

	trace("== fully cloaked\n");
	rasterizer_active_camouflage_draw(&group);
	trace("== fully cloaked, first person, two sided, tinting edges\n");
	group.geometry_flags = 1 << 7;
	model.model.flags = 1 << 1;
	rasterizer_data.active_camouflage_flags = 1;
	rasterizer_active_camouflage_draw(&group);
	model.model.flags = 0;
	rasterizer_data.active_camouflage_flags = 0;
	trace("== partly, with no node matrices\n");
	group.effect.intensity = 0.5f;
	rasterizer_active_camouflage_draw(&group);
	trace("== partly, the model underneath with its lighting and animation, hyper-stealth\n");
	group.node_matrices = nodes;
	group.node_matrix_count = 2;
	group.lighting = &lighting;
	group.effect.parameter = 0.75f;
	rasterizer_active_camouflage_draw(&group);
	trace("== partly, with neither, not first person\n");
	group.geometry_flags = 0;
	group.lighting = NULL;
	group.animation = NULL;
	group.effect.parameter = 0.0f;
	rasterizer_active_camouflage_draw(&group);
	trace("== turned off\n");
	rasterizer_debug_options.active_camouflage_enabled = FALSE;
	rasterizer_active_camouflage_draw(&group);
	rasterizer_debug_options.active_camouflage_enabled = TRUE;
	trace("== another target\n");
	global_window_parameters.rasterizer_target = 1;
	rasterizer_active_camouflage_draw(&group);
	global_window_parameters.rasterizer_target = 0;

	d3d8_log_end();
	return 0;
}
