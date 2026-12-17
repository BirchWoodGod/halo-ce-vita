/*
RASTERIZER_XBOX_WIDGETS.C

symbols in this file:
00169EF0 01b0:
	_D3DDevice_SetRenderState (0000)
0016A0A0 0050:
	_D3DDevice_SetTextureStageState (0000)
0016A0F0 01c0:
	_rasterizer_widget_project_billboard (0000)
0016A2B0 0220:
	_IDirect3DDevice8_SetRenderState@12 (0000)
0016A4D0 0060:
	_IDirect3DDevice8_SetTextureStageState@16 (0000)
0016A530 0010:
	_IDirect3DDevice8_SetVertexShaderConstant@16 (0000)
0016A540 0010:
	_IDirect3DDevice8_BeginVisibilityTest@4 (0000)
0016A550 0010:
	_IDirect3DDevice8_EndVisibilityTest@8 (0000)
0016A560 0010:
	_IDirect3DDevice8_GetVisibilityTestResult@16 (0000)
0016A570 0020:
	_IDirect3DDevice8_SetVertexData2f@16 (0000)
0016A590 0030:
	_IDirect3DDevice8_SetVertexData4f@24 (0000)
0016A5C0 0010:
	_IDirect3DDevice8_SetVertexData2s@16 (0000)
0016A5D0 0010:
	_IDirect3DDevice8_SetVertexDataColor@12 (0000)
0016A5E0 0010:
	_IDirect3DDevice8_Begin@8 (0000)
0016A5F0 0010:
	_IDirect3DDevice8_End@4 (0000)
0016A600 0010:
	__rasterizer_widget_end (0000)
0016A610 00d0:
	__rasterizer_widget_get_occlusion_test_result (0000)
0016A6E0 0170:
	__rasterizer_widget_submit (0000)
0016A850 0480:
	__rasterizer_widget_begin (0000)
0016ACD0 00c0:
	__rasterizer_widget_set_texture (0000)
0016AD90 0040:
	__rasterizer_widget_set_tint_factor (0000)
0016ADD0 0040:
	__rasterizer_widget_set_zbuffer_enable (0000)
0016AE10 0210:
	__rasterizer_widget_draw_sprite2d (0000)
0016B020 0240:
	__rasterizer_widget_draw_sprite3d (0000)
0016B260 0280:
	__rasterizer_widget_submit_occlusion_test (0000)
0029CCB8 003d:
	??_C@_0DN@BOAOHHMH@?$CD?$CD?$CD?5ERROR?5rasterizer_widget_get_@ (0000)
0029CCF8 0026:
	??_C@_0CG@BMNNONEP@?$CIocclusion_test_result?$CG0x8000000@ (0000)
0029CD20 0039:
	??_C@_0DJ@CJFIOLEN@c?3?2halo?2SOURCE?2rasterizer?2xbox?2r@ (0000)
0029CD5C 0022:
	??_C@_0CC@GCBGNNKG@?$CD?$CD?$CD?5ERROR?5unsupported?5widget?5typ@ (0000)
0029CD80 0045:
	??_C@_0EF@KIEIHHAH@fabs?$CIcos_theta?$CKcos_theta?5?$CL?5sin_t@ (0000)
0029CDC8 0039:
	??_C@_0DJ@DLLMHNIO@?$CD?$CD?$CD?5ERROR?5rasterizer_widget_subm@ (0000)
0029CE04 0004:
	__real@c6fffe00 (0000)
004662EA 0001:
	_warned_about_too_many_transparent_geometry_groups (0000)
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "game/game_globals.h"
#include "math/real_math.h"
#include "rasterizer/common/rasterizer_common.h"
#include "rasterizer/rasterizer_geometry.h"

#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include "rasterizer/rasterizer_widgets.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_transparent_geometry.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "halo_perf_log.h" /* port: console.perf_log */

/* ---------- constants */

enum widget_type
{
	_widget_type_internal_sprite = 5,
	_widget_type_internal_occlusion_test,
	NUMBER_OF_INTERNAL_WIDGET_TYPES
};

enum widget_flags
{
	_widget_zbuffer_enable_bit = 0,
	_widget_zbuffer_write_enable_bit
};

/* ---------- macros */

/* ---------- structures */

struct bitmap_data;
struct shader;
struct vertex_buffer;

#ifdef HALO_64BIT
struct rasterizer_widget_window_parameters
#else
struct transparent_geometry_group
#endif
{
#ifdef HALO_64BIT
	byte reserved00[8];
	real_point3d camera_position;
	real_vector3d camera_forward;
	byte reserved20[0x14];
	rectangle2d viewport_bounds;
	byte reserved3C[0x30];
	real_matrix4x3 world_to_view;
	byte reservedA0[0x100];
	real projection_matrix[4][4];
#else
	unsigned long geometry_flags;
	long object_index;
	long source_object_index;
	struct shader const *shader;
	short shader_permutation_index;
	short pad12;
	short effect_type;
	byte reserved16[0x26];
	real_vector2d model_base_map_scale;
	long dynamic_triangle_buffer_index;
	void (*render_proc)(
		long object_index,
		long widget_index);
	long first_triangle_index;
	long triangle_count;
	long dynamic_vertex_buffer_index;
	struct vertex_buffer const *vertex_buffers;
	struct bitmap_data const *lightmap;
	void const *node_matrices;
	short node_matrix_count;
	word pad66;
	void const *lighting;
	void const *animation;
	real z_sort;
	real_point3d centroid;
	real_plane3d plane;
	long sorted_index;
	short previous_group_presorted_index;
	short next_group_presorted_index;
	long active_camouflage_transparent_source_object_index;
	byte reserved9C;
	boolean cortana_hack;
	byte reserved9E[2];
#endif
};

/* a sprite's vertex in frame memory: its color (given at the first vertex
and held after it, as immediate mode's registers hold: render_device.h,
1.6), its texture coordinates, and its position (x and y on the screen, and
for a sprite in the world its depth and w) */
struct widget_sprite_vertex
{
	uint32_t color;
	byte color_given;
	byte pad[3];
	short texture_coordinates[2];
	real position[4];
};

#ifdef HALO_64BIT
typedef char rasterizer_widget_window_parameters_offset_assert[
	offsetof(
		struct rasterizer_widget_window_parameters,
		projection_matrix) == 0x1A0 ? 1 : -1];
#else
typedef char transparent_geometry_group_size_assert[
	sizeof(struct transparent_geometry_group) == 0xA0 ? 1 : -1];

#endif

/* ---------- prototypes */

static boolean rasterizer_widget_project_billboard(
	real_point3d const *point,
	real radius,
	real_point3d *projected_center,
	real_vector2d *projected_axes);
static void widget_draw(
	rd_layout *layout,
	struct rd_vertex_element const *elements,
	short element_count,
	void const *vertices,
	short vertex_size,
	short vertex_count);
static void widget_draw_sprite(
	boolean world,
	unsigned long color,
	short const texture_coordinates[4][2],
	real const positions[4][4]);

/* ---------- globals */

extern D3DDevice *global_d3d_device;
extern struct pixel_shader_definition pixel_shader;

static boolean warned_about_too_many_transparent_geometry_groups;

/* ---------- public code */

void _rasterizer_widget_end(
	void)
{
	return;
}

long _rasterizer_widget_get_occlusion_test_result(
	long occlusion_test_index)
{
	long occlusion_test_result = NONE;

	if (rasterizer_debug_options.lens_flare_occlusion_enabled)
	{
		boolean success;
		int result;
		uint32_t test;

		/* (the count into the result's first 32 bits, as before) */
		result = rd_query_poll(
			occlusion_test_index,
			(uint32_t *)&occlusion_test_result,
			&test);
		if (result == 0)
		{
			HALO_PERF_BEGIN(_halo_perf_occlusion_wait);
			rasterizer_spin_begin(_rasterizer_profile_screen_effect);
			do
			{
				result = rd_query_poll(
					occlusion_test_index,
					(uint32_t *)&occlusion_test_result,
					&test);
			}
			while (result == 0);
			rasterizer_spin_end();
			HALO_PERF_END(_halo_perf_occlusion_wait);
		}

		if (result > 0)
		{
			success = TRUE;
		}
		else
		{
			success = FALSE;
			rasterizer_error(
				result,
				"hr");
		}

		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
			574,
			(occlusion_test_result&0x80000000)==0);
		if (!success)
			error(
				_error_silent,
				"### ERROR rasterizer_widget_get_occlusion_test_result failed");
	}
	else
	{
		return 1;
	}

	return occlusion_test_result;
}

#ifndef HALO_CONSOLE_WAITED_VISIBILITY_TESTS
/* port: (rasterizer_widgets.h) the count as the device has it now, a frame
or more after its test. Never waited for, as the Xbox's was above */
long rasterizer_widget_port_occlusion_test_count(
	long index,
	unsigned long *test)
{
	uint32_t count = 0;
	uint32_t stamp = 0;

	rd_query_poll(index, &count, &stamp);
	*test = stamp;

	return (long)MIN(count, (uint32_t)LONG_MAX);
}
#endif

void _rasterizer_widget_submit(
	long object_index,
	long widget_index,
	real_point3d const *centroid,
	void (*render_proc)(
		long object_index,
		long widget_index))
{
	real_vector3d camera_to_centroid;
	real_plane3d null_plane;
	struct transparent_geometry_group *group;

	if (render_proc)
	{
		group = rasterizer_transparent_geometry_new_group();
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
			88,
			centroid);
		if (group)
		{
			camera_to_centroid.i = centroid->x - global_window_parameters.camera.position.x;
			camera_to_centroid.j = centroid->y - global_window_parameters.camera.position.y;
			camera_to_centroid.k = centroid->z - global_window_parameters.camera.position.z;
			group->geometry_flags = 0;
			group->object_index = 0;
			group->source_object_index = 0;
			group->shader = NULL;
			group->shader_permutation_index = 0;
			group->effect_type = 0;
			group->dynamic_triangle_buffer_index = NONE;
			group->render_proc = render_proc;
			group->first_triangle_index = object_index;
			group->triangle_count = widget_index;
			group->dynamic_vertex_buffer_index = NONE;
			group->vertex_buffers = NULL;
			group->lightmap = NULL;
			null_plane.n.i = 0.0f;
			null_plane.n.j = 0.0f;
			null_plane.n.k = 0.0f;
			null_plane.d = 0.0f;
			group->z_sort = -(
				global_window_parameters.camera.forward.i * camera_to_centroid.i +
				global_window_parameters.camera.forward.j * camera_to_centroid.j +
				global_window_parameters.camera.forward.k * camera_to_centroid.k);
			group->centroid = *centroid;
			group->plane = null_plane;
			group->model_base_map_scale.i = group->model_base_map_scale.j = 1.0f;
			group->next_group_presorted_index = group->previous_group_presorted_index = NONE;
			group->active_camouflage_transparent_source_object_index = 0;
			group->cortana_hack = FALSE;
			group->node_matrices = NULL;
			group->node_matrix_count = 0;
			group->lighting = NULL;
			group->animation = NULL;
		}
		else if (!warned_about_too_many_transparent_geometry_groups)
		{
			error(_error_silent, "### ERROR too many transparent geometry groups");
			warned_about_too_many_transparent_geometry_groups = TRUE;
		}
	}

	return;
}

void _rasterizer_widget_begin(
	short type,
	word flags)
{
	real vertex_constants[5][4];
	short viewport_width;
	short viewport_height;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
		154,
		global_d3d_device);

	switch (type)
	{
		case _widget_type_internal_occlusion_test:
			rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
			rd_set_color_write(rasterizer_debug_options.lens_flare_occlusion_debug ? 0x7 : 0);
			rd_set_blend_parts(_rd_blend_enable_bit, FALSE, 0, 0, 0);
			rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
			rd_set_depth_parts(_rd_depth_test_bit, TRUE, 0, 0);
			rd_set_depth_parts(_rd_depth_compare_bit, 0, 0, _rd_compare_less_equal);
			rd_set_depth_parts(_rd_depth_write_bit, 0, rasterizer_debug_options.lens_flare_occlusion_debug, 0);
			rd_set_z_bias(rasterizer_debug_options.zbias);
			rasterizer_set_vertex_shader_permutation(
				0x38,
				_rasterizer_vertex_type_dynamic_unlit,
				0);
			viewport_width = global_window_parameters.camera.viewport_bounds.x1 -
				global_window_parameters.camera.viewport_bounds.x0;
			viewport_height = global_window_parameters.camera.viewport_bounds.y1 -
				global_window_parameters.camera.viewport_bounds.y0;
			vertex_constants[0][0] = 1.0f / viewport_width * 2.0f;
			vertex_constants[0][1] = 0.0f;
			vertex_constants[0][2] = 0.0f;
			vertex_constants[0][3] = -1.0f - 1.0f / viewport_width;
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
			/* (the menus' columns centered: rasterizer_interface_begin) */
			vertex_constants[0][3] += 2.0f * rasterizer_interface_offset_x() / viewport_width;
#endif
			vertex_constants[1][0] = 0.0f;
			vertex_constants[1][1] = 1.0f / viewport_height * -2.0f;
			vertex_constants[1][2] = 0.0f;
			vertex_constants[1][3] = 1.0f / viewport_height + 1.0f;
			vertex_constants[2][0] = 0.0f;
			vertex_constants[2][1] = 0.0f;
			vertex_constants[2][2] = 1.0f;
			vertex_constants[2][3] = 0.0f;
			vertex_constants[3][0] = 0.0f;
			vertex_constants[3][1] = 0.0f;
			vertex_constants[3][2] = 0.0f;
			vertex_constants[3][3] = 1.0f;
			vertex_constants[4][0] = 0.0f;
			vertex_constants[4][1] = 0.0f;
			vertex_constants[4][2] = 0.0f;
			vertex_constants[4][3] = 1.0f;
			rd_set_constants(-68, &vertex_constants[0][0], 5);
			csmemset(&pixel_shader, 0, sizeof(pixel_shader));
			pixel_shader.combiner_count = PS_COMBINERCOUNT(1, 0);
			pixel_shader.final_combiner_inputs_abcd = PS_COMBINERINPUTS(
				PS_REGISTER_ZERO,
				PS_REGISTER_ZERO,
				PS_REGISTER_ZERO,
				PS_REGISTER_ONE);
			rasterizer_set_pixel_shader(&pixel_shader);
			break;

		case _widget_type_internal_sprite:
			rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
			rd_set_color_write(0x7);
			rd_set_blend_parts(_rd_blend_enable_bit | _rd_blend_source_bit | _rd_blend_destination_bit |
				_rd_blend_operation_bit, TRUE, _rd_blend_source_alpha, _rd_blend_one, _rd_blend_add);
			rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
			rd_set_depth_parts(_rd_depth_test_bit, TEST_FLAG(flags, _widget_zbuffer_enable_bit), 0, 0);
			rd_set_depth_parts(_rd_depth_compare_bit, 0, 0, _rd_compare_less_equal);
			rd_set_depth_parts(_rd_depth_write_bit, 0, TEST_FLAG(flags, _widget_zbuffer_write_enable_bit), 0);
			rd_set_z_bias(0);
			rasterizer_widget_set_tint_factor(1.0f);
			rasterizer_set_vertex_shader_permutation(
				0x38,
				_rasterizer_vertex_type_dynamic_unlit,
				0);
			viewport_width = global_window_parameters.camera.viewport_bounds.x1 -
				global_window_parameters.camera.viewport_bounds.x0;
			viewport_height = global_window_parameters.camera.viewport_bounds.y1 -
				global_window_parameters.camera.viewport_bounds.y0;
			vertex_constants[0][0] = 1.0f / viewport_width * 2.0f;
			vertex_constants[0][1] = 0.0f;
			vertex_constants[0][2] = 0.0f;
			vertex_constants[0][3] = -1.0f - 1.0f / viewport_width;
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
			/* (the menus' columns centered: rasterizer_interface_begin) */
			vertex_constants[0][3] += 2.0f * rasterizer_interface_offset_x() / viewport_width;
#endif
			vertex_constants[1][0] = 0.0f;
			vertex_constants[1][1] = 1.0f / viewport_height * -2.0f;
			vertex_constants[1][2] = 0.0f;
			vertex_constants[1][3] = 1.0f / viewport_height + 1.0f;
			vertex_constants[2][0] = 0.0f;
			vertex_constants[2][1] = 0.0f;
			vertex_constants[2][2] = 1.0f;
			vertex_constants[2][3] = 0.0f;
			vertex_constants[3][0] = 0.0f;
			vertex_constants[3][1] = 0.0f;
			vertex_constants[3][2] = 0.0f;
			vertex_constants[3][3] = 1.0f;
			vertex_constants[4][0] = 0.0f;
			vertex_constants[4][1] = 0.0f;
			vertex_constants[4][2] = 0.0f;
			vertex_constants[4][3] = 1.0f;
			rd_set_constants(-68, &vertex_constants[0][0], 5);
			csmemset(&pixel_shader, 0, sizeof(pixel_shader));
			pixel_shader.texture_modes = PS_TEXTUREMODES(
				PS_TEXTUREMODES_PROJECT2D,
				PS_TEXTUREMODES_NONE,
				PS_TEXTUREMODES_NONE,
				PS_TEXTUREMODES_NONE);
			pixel_shader.combiner_count = PS_COMBINERCOUNT(3, 0);
			pixel_shader.rgb_inputs[0] = PS_COMBINERINPUTS(
				PS_REGISTER_T0,
				PS_REGISTER_T0,
				PS_REGISTER_ZERO,
				PS_REGISTER_ZERO);
			pixel_shader.rgb_outputs[0] = PS_COMBINEROUTPUTS(
				PS_REGISTER_R0,
				PS_REGISTER_DISCARD,
				PS_REGISTER_DISCARD,
				PS_COMBINEROUTPUT_IDENTITY);
			pixel_shader.rgb_inputs[1] = PS_COMBINERINPUTS(
				PS_REGISTER_R0,
				PS_REGISTER_R0,
				PS_REGISTER_ZERO,
				PS_REGISTER_ZERO);
			pixel_shader.rgb_outputs[1] = PS_COMBINEROUTPUTS(
				PS_REGISTER_R1,
				PS_REGISTER_DISCARD,
				PS_REGISTER_DISCARD,
				PS_COMBINEROUTPUT_IDENTITY);
			pixel_shader.rgb_inputs[2] = PS_COMBINERINPUTS(
				PS_REGISTER_V0,
				PS_REGISTER_T0,
				PS_REGISTER_V0 | PS_INPUTMAPPING_UNSIGNED_INVERT,
				PS_REGISTER_V1 | PS_CHANNEL_ALPHA);
			pixel_shader.rgb_outputs[2] = PS_COMBINEROUTPUTS(
				PS_REGISTER_V0,
				PS_REGISTER_V1,
				PS_REGISTER_DISCARD,
				PS_COMBINEROUTPUT_IDENTITY);
			pixel_shader.final_combiner_inputs_abcd = PS_COMBINERINPUTS(
				PS_REGISTER_V1,
				PS_REGISTER_EF_PROD,
				PS_REGISTER_ZERO,
				PS_REGISTER_V0);
			pixel_shader.final_combiner_inputs_efg = PS_COMBINERINPUTS(
				PS_REGISTER_R0,
				PS_REGISTER_R1,
				PS_REGISTER_V0 | PS_CHANNEL_ALPHA,
				0);
			rasterizer_set_pixel_shader(&pixel_shader);
			break;

		default:
			match_vassert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
				266,
				FALSE,
				"### ERROR unsupported widget type");
			break;
	}

	return;
}

boolean _rasterizer_widget_set_texture(
	short stage_index,
	long bitmap_group_index,
	short sequence_index)
{
	boolean success;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
		285,
		global_d3d_device);
	if (bitmap_group_index != NONE)
		success = rasterizer_set_texture_non_blocking(
			stage_index,
			0,
			1,
			bitmap_group_index,
			sequence_index);
	else
		success = rasterizer_set_texture_direct_non_blocking(
			stage_index,
			global_rasterizer_data->glow.index,
			sequence_index);

	if (!success)
	{
		struct rd_sampler sampler = { RD_SIZE(struct rd_sampler) };

		sampler.address[0] = sampler.address[1] = _rd_address_border;
		sampler.magnify = sampler.minify = sampler.mip = _rd_filter_linear;
		rd_set_sampler_parts(0, _rd_sampler_address_u_bit | _rd_sampler_address_v_bit | _rd_sampler_magnify_bit |
			_rd_sampler_minify_bit | _rd_sampler_mip_bit, &sampler);
	}

	return success;
}

void _rasterizer_widget_set_tint_factor(
	real tint_factor)
{
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
		318,
		global_d3d_device);
	real tint[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

	tint[0] = tint_factor;
	rd_set_vertex_attribute(10, tint);

	return;
}

void _rasterizer_widget_set_zbuffer_enable(
	boolean zbuffer_enable)
{
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
		334,
		global_d3d_device);
	rd_set_depth_parts(_rd_depth_test_bit, zbuffer_enable, 0, 0);

	return;
}

void _rasterizer_widget_draw_sprite2d(
	real_point2d const *point,
	real radius,
	real_vector2d const *scale,
	real_vector2d const *texture_scale,
	real rotation,
	unsigned long color)
{
	real cos_theta;
	real sin_theta;
	real axis_x;
	real axis_y;
	real scale_x;
	real scale_y;
	long texture_u;
	long texture_v;
	short texture_coordinates[4][2];
	real positions[4][4];

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
		356,
		point);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
		357,
		global_d3d_device);

	if (radius > 0.0f)
	{
		if (rotation != 0.0f)
		{
			cos_theta = (real)cos(rotation);
			sin_theta = (real)sin(rotation);
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
				369,
				fabs(cos_theta*cos_theta + sin_theta*sin_theta - 1.0f)<_real_epsilon);
			axis_x = cos_theta - sin_theta;
			axis_y = sin_theta + cos_theta;
		}
		else
		{
			axis_x = axis_y = 1.0f;
		}

		if (scale)
		{
			scale_x = scale->i;
			scale_y = scale->j;
		}
		else
		{
			scale_x = scale_y = 1.0f;
		}

		texture_u = texture_scale ? (long)texture_scale->i : 1;
		texture_v = texture_scale ? (long)texture_scale->j : 1;

		csmemset(positions, 0, sizeof(positions));
		texture_coordinates[0][0] = 0;
		texture_coordinates[0][1] = 0;
		positions[0][0] = point->x - scale_x * axis_x;
		positions[0][1] = point->y - scale_y * axis_y;
		texture_coordinates[1][0] = (short)texture_u;
		texture_coordinates[1][1] = 0;
		positions[1][0] = point->x + scale_x * axis_y;
		positions[1][1] = point->y - scale_y * axis_x;
		texture_coordinates[2][0] = (short)texture_u;
		texture_coordinates[2][1] = (short)texture_v;
		positions[2][0] = point->x + scale_x * axis_x;
		positions[2][1] = point->y + scale_y * axis_y;
		texture_coordinates[3][0] = 0;
		texture_coordinates[3][1] = (short)texture_v;
		positions[3][0] = point->x - scale_x * axis_y;
		positions[3][1] = point->y + scale_y * axis_x;
		widget_draw_sprite(FALSE, color, texture_coordinates, positions);
	}

	return;
}

void _rasterizer_widget_draw_sprite3d(
	real_point3d const *point,
	real radius,
	real_vector2d const *scale,
	real rotation,
	unsigned long color)
{
	real_point3d projected_center;
	real_vector2d projected_axes;
	real cos_theta;
	real sin_theta;
	real axis_x;
	real axis_y;
	real scale_x;
	real scale_y;
	real positions[4][4];
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
	real pixel_aspect;
#endif
	static short const texture_coordinates[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
		425,
		point);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
		426,
		global_d3d_device);

	if (radius > 0.0f &&
		rasterizer_widget_project_billboard(
			point,
			radius,
			&projected_center,
			&projected_axes))
	{
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
		/* port: the quad's corners mix its two axes (a square turned), so
		they must be as long as each other. A 16:9 television stretches the
		640 pixels, which makes the projected axis across that much shorter
		in them: the square is made in the television's units, then drawn
		narrower across the pixels by as much as the television widens them,
		so a lens flare is round once stretched */
		pixel_aspect = rasterizer_screen_pixel_aspect();
		projected_axes.i *= pixel_aspect;
#endif
		if (rotation != 0.0f)
		{
			cos_theta = (real)cos(DEGREES_TO_RADIANS(rotation));
			sin_theta = (real)sin(DEGREES_TO_RADIANS(rotation));
			match_assert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_widgets.c",
				437,
				fabs(cos_theta*cos_theta + sin_theta*sin_theta - 1.0f)<_real_epsilon);
			axis_x = projected_axes.i * cos_theta - projected_axes.j * sin_theta;
			axis_y = projected_axes.i * sin_theta + projected_axes.j * cos_theta;
		}
		else
		{
			axis_x = projected_axes.i;
			axis_y = projected_axes.j;
		}

		if (scale)
		{
			scale_x = scale->i;
			scale_y = scale->j;
		}
		else
		{
			scale_x = scale_y = 1.0f;
		}
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
		scale_x /= pixel_aspect;
#endif

		positions[0][0] = projected_center.x - scale_x * axis_x;
		positions[0][1] = projected_center.y - scale_y * axis_y;
		positions[1][0] = projected_center.x + scale_x * axis_y;
		positions[1][1] = projected_center.y - scale_y * axis_x;
		positions[2][0] = projected_center.x + scale_x * axis_x;
		positions[2][1] = projected_center.y + scale_y * axis_y;
		positions[3][0] = projected_center.x - scale_x * axis_y;
		positions[3][1] = projected_center.y + scale_y * axis_x;
		positions[0][2] = positions[1][2] = positions[2][2] = positions[3][2] = projected_center.z;
		positions[0][3] = positions[1][3] = positions[2][3] = positions[3][3] = 1.0f;
		widget_draw_sprite(TRUE, color, texture_coordinates, positions);
	}

	return;
}

long _rasterizer_widget_submit_occlusion_test(
	real_point3d const *point,
	real radius,
	long index)
{
	real_point3d projected_center;
	real_vector2d projected_axes;
	short x0;
	short y0;
	short x1;
	short y1;
	long pixel_count;
	boolean success = TRUE;
	real corners[4][4];
	static struct rd_vertex_element const elements[1] =
	{
		{ 0, 0, _rd_vertex_float4, 0, 0, 0 },
	};
	static rd_layout layout;

	if (rasterizer_debug_options.lens_flare_occlusion_enabled)
	{
		if (rasterizer_widget_project_billboard(
			point,
			radius,
			&projected_center,
			&projected_axes))
		{
			projected_axes.i = MAX(1.0f, projected_axes.i);
			projected_axes.j = MAX(1.0f, projected_axes.j);

			x0 = (short)fast_ftol((real)floor(PIN(
				projected_center.x - projected_axes.i,
				-32767.0f,
				32767.0f)));
			y0 = (short)fast_ftol((real)floor(PIN(
				projected_center.y - projected_axes.j,
				-32767.0f,
				32767.0f)));
			x1 = (short)fast_ftol((real)floor(PIN(
				projected_center.x + projected_axes.i,
				-32767.0f,
				32767.0f)));
			y1 = (short)fast_ftol((real)floor(PIN(
				projected_center.y + projected_axes.j,
				-32767.0f,
				32767.0f)));

			pixel_count = MAX(0, (x1 - x0) * (y1 - y0));
			if (pixel_count > 0)
			{
				HALO_PERF_COUNT(_halo_perf_visibility_tests, 1);
				rd_query_begin(index);
				corners[0][0] = (real)x0;
				corners[0][1] = (real)y0;
				corners[1][0] = (real)x1;
				corners[1][1] = (real)y0;
				corners[2][0] = (real)x1;
				corners[2][1] = (real)y1;
				corners[3][0] = (real)x0;
				corners[3][1] = (real)y1;
				corners[0][2] = corners[1][2] = corners[2][2] = corners[3][2] = projected_center.z;
				corners[0][3] = corners[1][3] = corners[2][3] = corners[3][3] = 1.0f;
				widget_draw(&layout, elements, 1, corners, sizeof(corners[0]), 4);

				/* (a failed end's line is the backend's) */
				if (!rd_query_finish(index))
					success = FALSE;
			}
		}
		else
		{
			pixel_count = 0;
		}
	}
	else
	{
		pixel_count = 1;
	}

	if (!success)
		error(
			_error_silent,
			"### ERROR rasterizer_widget_submit_occlusion_test failed");

	return pixel_count;
}

/* ---------- private code */

static boolean rasterizer_widget_project_billboard(
	real_point3d const *point,
	real radius,
	real_point3d *projected_center,
	real_vector2d *projected_axes)
{
	real_point3d view_point;
	real clip_y;
	real clip_z;
	real projected_radius_x;
	real projected_radius_y;
	real inverse_w;
	short viewport_width;
	short viewport_height;
	boolean projected = FALSE;

	if (radius > 0.0f)
	{
		viewport_width = global_window_parameters.camera.viewport_bounds.x1 -
			global_window_parameters.camera.viewport_bounds.x0;
		viewport_height = global_window_parameters.camera.viewport_bounds.y1 -
			global_window_parameters.camera.viewport_bounds.y0;
		matrix4x3_transform_point(
			&global_window_parameters.frustum.world_to_view,
			point,
			&view_point);

		clip_y =
			global_window_parameters.frustum.projection_matrix[0][1] * view_point.x +
			global_window_parameters.frustum.projection_matrix[1][1] * view_point.y +
			global_window_parameters.frustum.projection_matrix[2][1] * view_point.z +
			global_window_parameters.frustum.projection_matrix[3][1];
		clip_z =
			global_window_parameters.frustum.projection_matrix[0][2] * view_point.x +
			global_window_parameters.frustum.projection_matrix[1][2] * view_point.y +
			global_window_parameters.frustum.projection_matrix[2][2] * view_point.z +
			global_window_parameters.frustum.projection_matrix[3][2];
		projected_radius_x =
			global_window_parameters.frustum.projection_matrix[0][0] * radius;
		projected_radius_y =
			global_window_parameters.frustum.projection_matrix[1][1] * radius;
		if (clip_z > 0.0f)
		{
			inverse_w = 1.0f / (
				global_window_parameters.frustum.projection_matrix[0][3] * view_point.x +
				global_window_parameters.frustum.projection_matrix[1][3] * view_point.y +
				global_window_parameters.frustum.projection_matrix[2][3] * view_point.z +
				global_window_parameters.frustum.projection_matrix[3][3]);
			projected_center->x = (((
				global_window_parameters.frustum.projection_matrix[0][0] * view_point.x +
				global_window_parameters.frustum.projection_matrix[1][0] * view_point.y +
				global_window_parameters.frustum.projection_matrix[2][0] * view_point.z +
				global_window_parameters.frustum.projection_matrix[3][0]) *
				inverse_w + 1.0f) * viewport_width - 1.0f) * 0.5f;
			projected_center->y =
				((1.0f - clip_y * inverse_w) * viewport_height - 1.0f) * 0.5f;
			projected_center->z = MIN(1.0f, clip_z * inverse_w);
			projected_axes->i =
				viewport_width * inverse_w * projected_radius_x * 0.5f;
			projected_axes->j =
				viewport_height * inverse_w * projected_radius_y * 0.5f;
			projected = TRUE;
		}
	}

	return projected;
}

/* vertices from frame memory as a triangle fan, as immediate mode: Begin,
each vertex's elements (its position, register 0, last), End */
static void widget_draw(
	rd_layout *layout,
	struct rd_vertex_element const *elements,
	short element_count,
	void const *vertices,
	short vertex_size,
	short vertex_count)
{
	struct rd_stream stream;
	uint32_t offset;
	void *memory;

	if (!layout->id)
		*layout = rd_layout_make(elements, element_count);
	memory = rd_frame_alloc(vertex_count * vertex_size, &offset);
	if (!memory)
	{
		error(_error_silent, "### ERROR widget draw has no frame memory");
		return;
	}
	csmemcpy(memory, vertices, vertex_count * vertex_size);
	stream.buffer.id = RD_FRAME_MEMORY;
	stream.offset = offset;
	stream.stride = vertex_size;
	stream.byte_order = 0;
	stream.pad = 0;
	rd_set_layout(*layout);
	rd_set_streams(&stream, 1);
	rd_draw(_rd_primitive_triangle_fan, 0, vertex_count);
}

/* a sprite's four corners: the color (register 9) given at the first and
held, each corner's texture coordinates (register 4) and position (register
0: x and y on the screen, or for a sprite in the world, x, y, z and w) */
static void widget_draw_sprite(
	boolean world,
	unsigned long color,
	short const texture_coordinates[4][2],
	real const positions[4][4])
{
	static struct rd_vertex_element const elements[2][3] =
	{
		{
			{ 9, 0, _rd_vertex_color, _rd_vertex_element_held_bit, offsetof(struct widget_sprite_vertex, color), 0 },
			{ 4, 0, _rd_vertex_short2, 0, offsetof(struct widget_sprite_vertex, texture_coordinates), 0 },
			{ 0, 0, _rd_vertex_float2, 0, offsetof(struct widget_sprite_vertex, position), 0 },
		},
		{
			{ 9, 0, _rd_vertex_color, _rd_vertex_element_held_bit, offsetof(struct widget_sprite_vertex, color), 0 },
			{ 4, 0, _rd_vertex_short2, 0, offsetof(struct widget_sprite_vertex, texture_coordinates), 0 },
			{ 0, 0, _rd_vertex_float4, 0, offsetof(struct widget_sprite_vertex, position), 0 },
		},
	};
	static rd_layout layouts[2];
	struct widget_sprite_vertex vertices[4];
	short index;

	csmemset(vertices, 0, sizeof(vertices));
	for (index = 0; index < 4; index++)
	{
		vertices[index].color = (uint32_t)color;
		vertices[index].color_given = index == 0;
		vertices[index].texture_coordinates[0] = texture_coordinates[index][0];
		vertices[index].texture_coordinates[1] = texture_coordinates[index][1];
		csmemcpy(vertices[index].position, positions[index], sizeof(vertices[index].position));
	}
	widget_draw(&layouts[world ? 1 : 0], elements[world ? 1 : 0], 3, vertices, sizeof(vertices[0]), 4);
}
