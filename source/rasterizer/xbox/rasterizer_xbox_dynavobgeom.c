/*
RASTERIZER_XBOX_DYNAVOBGEOM.C

symbols in this file:
0014E840 01b0:
	_D3DDevice_SetRenderState (0000)
0014E9F0 0050:
	_D3DDevice_SetTextureStageState (0000)
0014EA40 0010:
	__rasterizer_hud_begin (0000)
0014EA50 0010:
	__rasterizer_hud_end (0000)
0014EA60 0010:
	__rasterizer_dynamic_lit_geometry_draw (0000)
0014EA70 0100:
	__rasterizer_dynamic_screen_geometry_add_multitexture_params_to_base (0000)
0014EB70 0220:
	_IDirect3DDevice8_SetRenderState@12 (0000)
0014ED90 0030:
	__rasterizer_dynamic_screen_geometry_draw (0000)
0014EDC0 0060:
	_IDirect3DDevice8_SetTextureStageState@16 (0000)
0014EE20 0010:
	_IDirect3DDevice8_SetVertexShaderConstant@16 (0000)
0014EE30 0020:
	_IDirect3DDevice8_SetVertexData2f@16 (0000)
0014EE50 0010:
	_IDirect3DDevice8_SetVertexDataColor@12 (0000)
0014EE60 0010:
	_IDirect3DDevice8_Begin@8 (0000)
0014EE70 0010:
	_IDirect3DDevice8_End@4 (0000)
0014EE80 0270:
	__rasterizer_dynamic_unlit_geometry_draw (0000)
0014F0F0 0040:
	_submit_screen_vertex (0000)
0014F130 0b90:
	__rasterizer_psuedo_dynamic_screen_quad_draw (0000)
0028FBDC 0010:
	??_C@_0BA@KKBHHCGF@multitex_params?$AA@ (0000)
0028FBEC 0005:
	??_C@_04BHIIPFEC@base?$AA@ (0000)
0028FBF4 003d:
	??_C@_0DN@KLLFPFFH@c?3?2halo?2SOURCE?2rasterizer?2xbox?2r@ (0000)
0028FC34 003e:
	??_C@_0DO@GMEFDNIN@_rasterizer_dynamic_screen_geome@ (0000)
0028FC74 002f:
	??_C@_0CP@PIDBCAKH@?$CD?$CD?$CD?5ERROR?5too?5many?5transparent?5g@ (0000)
0028FCA4 0009:
	??_C@_08JOJIKHG@centroid?$AA@ (0000)
0028FCB0 0027:
	??_C@_0CH@DLHDBKLI@shader?9?$DObase?4type?$DN?$DN_shader_type_@ (0000)
0028FCD8 0069:
	??_C@_0GJ@OKAOIPGM@?$CBTEST_FLAG?$CIgeometry_flags?0?5_rast@ (0000)
0028FD44 0016:
	??_C@_0BG@MMAGMAFI@meter?9?$DOgradient?$DN?$DN1?40f?$AA@ (0000)
0028FD5C 0013:
	??_C@_0BD@BMLFIAIE@meter?9?$DOtint_mode_2?$AA@ (0000)
0028FD70 0035:
	??_C@_0DF@MDAHAMMD@?$CBparameters?9?$DOmap?$FL1?$FN?5?$HM?$HM?5?$CBparamete@ (0000)
0028FDA8 002a:
	??_C@_0CK@NCHEDINN@?$CBparameters?9?$DOmap?$FL2?$FN?5?$HM?$HM?5parameter@ (0000)
0028FDD4 0013:
	??_C@_0BD@LBFDNODJ@parameters?9?$DOmap?$FL0?$FN?$AA@ (0000)
00465A16 0001:
	?warned@?1??_rasterizer_dynamic_unlit_geometry_draw@@9@9 (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/errors.h"
#include "math/real_math.h"
#include "interface/hud_draw.h"
#include "bitmaps/bitmaps_inlines.h"
#include "rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/rasterizer_model_types.h"
#include "rasterizer/rasterizer_transparent_geometry.h"
#include "render/render_cameras.h"
#include "shaders/shader_definitions.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"

#include "rasterizer/render_device_d3d8.h"

#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_dynavobgeom.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"

/* ---------- constants */

enum
{
	_rasterizer_geometry_viewspace_bit = 5,
};

enum
{
	_shader_type_effect = 1,
};

enum
{
	_render_model_effect_type_none = 0,
};

enum
{
	_shader_effect_sort_bias_bit = 0,
};

enum
{
	_rasterizer_statistics_mode_geometry = 2,
};

enum
{
	_rasterizer_target_render_primary = 0,
};

enum
{
	_shader_framebuffer_blend_function_alpha_blend = 0,
	_shader_framebuffer_blend_function_multiply,
	_shader_framebuffer_blend_function_double_multiply,
	_shader_framebuffer_blend_function_add,
	_shader_framebuffer_blend_function_reverse_subtract,
	_shader_framebuffer_blend_function_min,
	_shader_framebuffer_blend_function_max,
	_shader_framebuffer_blend_function_alpha_multiply_add,
	NUMBER_OF_SHADER_FRAMEBUFFER_BLEND_FUNCTIONS
};

enum
{
	NUMBER_OF_SCREEN_GEOMETRY_MAPS = 3,
	SCREEN_GEOMETRY_TRANSFORM_CONSTANT = -68,
	SCREEN_GEOMETRY_MAP_CONSTANT = -63,
	SCREEN_GEOMETRY_VERTEX_SHADER_INDEX = 4,
	SCREEN_GEOMETRY_VERTEX_TYPE = 8,
	SCREEN_GEOMETRY_VERTEX_SHADER_PERMUTATION = 1,
};

enum
{
	_screen_geometry_vertex_register_position = 0,
	_screen_geometry_vertex_register_texcoord = 4,
	_screen_geometry_vertex_register_color = 9,
};

/* a stage's alpha kill (the Xbox's values, which render_device.h's stage
state takes) */
enum
{
	_screen_geometry_alpha_kill_disable = 0,
	_screen_geometry_alpha_kill_enable = 4,
};

/* ---------- macros */

#define SHADER_EFFECT_SORT_BIAS 0.25f

#define SHADER_GET_EFFECT(shader) \
	((struct shader_effect_definition *)shader_get_and_verify_type( \
		(struct shader *)(shader), _shader_type_effect))

/* ---------- structures */
#ifndef HALO_64BIT

struct transparent_geometry_group
{
	unsigned long geometry_flags;
	long object_index;
	long source_object_index;
	struct shader *shader;
	short shader_permutation_index;
	short pad12;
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
	short pad66;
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

typedef char transparent_geometry_group_size_assert[
	sizeof(struct transparent_geometry_group) == 0xA0 ? 1 : -1];
typedef char transparent_geometry_group_model_base_map_scale_offset_assert[
	offsetof(struct transparent_geometry_group, model_base_map_scale) == 0x3C ? 1 : -1];
typedef char transparent_geometry_group_z_sort_offset_assert[
	offsetof(struct transparent_geometry_group, z_sort) == 0x70 ? 1 : -1];
typedef char transparent_geometry_group_plane_offset_assert[
	offsetof(struct transparent_geometry_group, plane) == 0x80 ? 1 : -1];
typedef char transparent_geometry_group_cortana_hack_offset_assert[
	offsetof(struct transparent_geometry_group, cortana_hack) == 0x9D ? 1 : -1];
#endif

struct rasterizer_meter_parameters
{
	pixel32 gradient_min_color;
	pixel32 gradient_max_color;
	pixel32 background_color;
	pixel32 flash_color;
	boolean flash_color_is_negative;
	boolean tint_mode_2;
	/* port: a Custom Edition meter's minimum alpha, as a byte (hud_draw.c,
	hud_meter_custom_edition), or zero */
	byte port_minimum_alpha;
	byte pad13;
	pixel32 tint_color;
	real gradient;
};

typedef char rasterizer_dynamic_geometry_pixel_shader_size_assert[
	sizeof(struct pixel_shader_definition) == 0xF0 ? 1 : -1];

typedef char rasterizer_dynamic_geometry_viewport_bounds_offset_assert[
	offsetof(struct rasterizer_window_begin_parameters, camera.viewport_bounds) == 0x34 ? 1 : -1];

typedef char rasterizer_dynamic_geometry_camera_offset_assert[
	offsetof(struct rasterizer_window_begin_parameters, camera) == 0x8 ? 1 : -1];
/* ---------- prototypes */

static void screen_geometry_alpha_kill(
	unsigned long alpha_kill);
static void screen_geometry_draw_quad(
	struct dynamic_screen_vertex const *vertices);

#ifdef HALO_CONSOLE_SCREEN_QUAD_RUNS
/* port: a run of screen quads that share everything but their vertices (a
HUD sprite's strips along the helmet's curve) drawn with one set-up, one draw
of the device for each quad: rasterizer_psuedo_dynamic_screen_quad_run_draw,
below. The quad draw's own vertices are then the run's first four of four a
quad */
static long screen_quad_run_count;
static void screen_geometry_draw_quad_run(
	struct dynamic_screen_vertex const *vertices,
	long quad_count);
#define SCREEN_GEOMETRY_DRAW_QUADS(vertices) \
	(screen_quad_run_count > 1 ? screen_geometry_draw_quad_run((vertices), screen_quad_run_count) : screen_geometry_draw_quad(vertices))
#else
#define SCREEN_GEOMETRY_DRAW_QUADS(vertices) screen_geometry_draw_quad(vertices)
#endif

#if defined(HALO_CUSTOM_EDITION) && defined(HALO_CONSOLE_CE_BITMAPS)
/* the port's: whether a Custom Edition HUD meter's bitmap still has Halo
PC's channels (halo_port_features.h, HALO_CONSOLE_CE_BITMAPS) */
boolean platform_ce_meter_in_pc_channels(
	struct bitmap_data const *bitmap);
#elif defined(HALO_CUSTOM_EDITION)
/* every other build leaves a Custom Edition meter's bitmap in Halo PC's
channels (ce_hud.c) */
extern boolean ce_hud_bitmap_is_meter(
	void const *bitmap);
#define platform_ce_meter_in_pc_channels(bitmap) ce_hud_bitmap_is_meter(bitmap)
#endif

/* ---------- globals */


/* ---------- public code */

void _rasterizer_hud_begin(
	void)
{
	rasterizer_profile_begin(_rasterizer_profile_hud);
	return;
}

void _rasterizer_hud_end(
	void)
{
	rasterizer_profile_end(_rasterizer_profile_hud);
	return;
}

void _rasterizer_psuedo_dynamic_screen_quad_draw(
	struct rasterizer_dynamic_screen_geometry_parameters *parameters,
	struct dynamic_screen_vertex *vertices)
{
	struct rasterizer_meter_parameters const *meter;
	real_rgb_color const *tint;
	short map_index;
	short combiner_index;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		756,
		global_d3d_device);

	if (!rasterizer_debug_options.draw_dynamic_screen_geometry)
	{
		return;
	}
	if (global_window_parameters.rasterizer_target != _rasterizer_target_render_primary)
	{
		return;
	}

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		761,
		parameters);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		763,
		parameters->map[0]);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		765,
		!parameters->map[2] || parameters->map[1]);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		767,
		!parameters->map[1] || !parameters->meter_parameters);

	rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_none, 0);
	rd_set_color_write(0x7);
	rd_set_blend_parts(_rd_blend_enable_bit, TRUE, 0, 0, 0);
	rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
	rd_set_depth_parts(_rd_depth_test_bit, FALSE, FALSE, 0);
	rd_set_z_bias(0);

	rasterizer_set_framebuffer_blend_function(parameters->framebuffer_blend_function);

	{
		real vertex_constants[20];
		real map_constants[24];
		real_vector2d normalized_offset;
		short width;
		short height;

		width =
			global_window_parameters.camera.viewport_bounds.x1 -
			global_window_parameters.camera.viewport_bounds.x0;
		height =
			global_window_parameters.camera.viewport_bounds.y1 -
			global_window_parameters.camera.viewport_bounds.y0;

		normalized_offset.i = parameters->offset ? 2.0f * parameters->offset->i / width : 0.0f;
		normalized_offset.j = parameters->offset ? -2.0f * parameters->offset->j / height : 0.0f;

		vertex_constants[0] = 2.0f * (1.0f / width);
		vertex_constants[1] = 0.0f;
		vertex_constants[2] = 0.0f;
		vertex_constants[3] = normalized_offset.i - (1.0f / width + 1.0f);
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
		/* port: the menus' columns centered, as their text is
		(rasterizer_interface_begin): the menus' pictures, frames, fades and
		button icons are drawn here, and without it they sat a sixth of the
		screen left of their text */
		vertex_constants[3] += 2.0f * rasterizer_interface_offset_x() / width;
#endif
		vertex_constants[4] = 0.0f;
		vertex_constants[5] = -2.0f * (1.0f / height);
		vertex_constants[6] = 0.0f;
		vertex_constants[7] = 1.0f / height + normalized_offset.j + 1.0f;
		vertex_constants[8] = 0.0f;
		vertex_constants[9] = 0.0f;
		vertex_constants[10] = 0.0f;
		vertex_constants[11] = 0.5f;
		vertex_constants[12] = 0.0f;
		vertex_constants[13] = 0.0f;
		vertex_constants[14] = 0.0f;
		vertex_constants[15] = 1.0f;
		vertex_constants[16] = parameters->map_texture_scale[0].i;
		vertex_constants[17] = parameters->map_texture_scale[0].j;
		vertex_constants[18] = 0.0f;
		vertex_constants[19] = 1.0f;

		map_constants[0] = parameters->map_texture_scale[1].i;
		map_constants[1] = parameters->map_texture_scale[1].j;
		map_constants[2] = parameters->map_texture_scale[2].i;
		map_constants[3] = parameters->map_texture_scale[2].j;
		map_constants[4] = parameters->map_anchor_screen[0] ? 1.0f : 0.0f;
		map_constants[5] = parameters->map_anchor_screen[0] ? 0.0f : 1.0f;
		map_constants[6] = parameters->map_anchor_screen[1] ? 1.0f : 0.0f;
		map_constants[7] = parameters->map_anchor_screen[1] ? 0.0f : 1.0f;
		map_constants[8] = parameters->map_anchor_screen[2] ? 1.0f : 0.0f;
		map_constants[9] = parameters->map_anchor_screen[2] ? 0.0f : 1.0f;
		map_constants[10] = parameters->map_offset[0] ? parameters->map_offset[0]->x : 0.0f;
		map_constants[11] = parameters->map_offset[0] ? parameters->map_offset[0]->y : 0.0f;
		map_constants[12] = parameters->map_offset[1] ? parameters->map_offset[1]->x : 0.0f;
		map_constants[13] = parameters->map_offset[1] ? parameters->map_offset[1]->y : 0.0f;
		map_constants[14] = parameters->map_offset[2] ? parameters->map_offset[2]->x : 0.0f;
		map_constants[15] = parameters->map_offset[2] ? parameters->map_offset[2]->y : 0.0f;
		map_constants[16] = parameters->map_scale[0].i;
		map_constants[17] = parameters->map_scale[0].j;
		map_constants[18] = parameters->map_scale[1].i;
		map_constants[19] = parameters->map_scale[1].j;
		map_constants[20] = parameters->map_scale[2].i;
		map_constants[21] = parameters->map_scale[2].j;
		map_constants[22] = 0.0f;
		map_constants[23] = 0.0f;

		rd_set_constants(SCREEN_GEOMETRY_TRANSFORM_CONSTANT, vertex_constants, 5);
		rd_set_constants(SCREEN_GEOMETRY_MAP_CONSTANT, map_constants, 6);
	}

	for (map_index = 0; map_index < NUMBER_OF_SCREEN_GEOMETRY_MAPS; map_index++)
	{
		if (!parameters->map[map_index])
		{
			break;
		}

		rasterizer_set_texture_bitmap_data(map_index, parameters->map[map_index]);
		{
			struct rd_sampler sampler;

			csmemset(&sampler, 0, sizeof(sampler));
			sampler.size = RD_SIZE(struct rd_sampler);
			/* port: 2, mirrored across (a full-screen HUD bitmap carried
			past its 4:3 edges: hud_draw.c) */
			sampler.address[0] = parameters->map_wrapped[map_index] == 2 ? _rd_address_mirror :
				parameters->map_wrapped[map_index] ? _rd_address_wrap : _rd_address_clamp;
			sampler.address[1] = parameters->map_wrapped[map_index] == 2 ? _rd_address_clamp :
				parameters->map_wrapped[map_index] ? _rd_address_wrap : _rd_address_clamp;
			sampler.magnify = sampler.minify = sampler.mip =
				parameters->point_sampled ? _rd_filter_point : _rd_filter_linear;
			rd_set_sampler_parts(map_index, _rd_sampler_address_u_bit | _rd_sampler_address_v_bit |
				_rd_sampler_magnify_bit | _rd_sampler_minify_bit | _rd_sampler_mip_bit, &sampler);
		}
	}

	rasterizer_set_vertex_shader_permutation(
		SCREEN_GEOMETRY_VERTEX_SHADER_INDEX,
		SCREEN_GEOMETRY_VERTEX_TYPE,
		SCREEN_GEOMETRY_VERTEX_SHADER_PERMUTATION);

	meter = parameters->meter_parameters;
	if (meter)
	{
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
			886,
			meter->tint_mode_2);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
			887,
			meter->gradient==1.0f);

		/* (the blend constant between the blend's factors and its operation) */
		rd_set_blend_parts(_rd_blend_enable_bit | _rd_blend_source_bit | _rd_blend_destination_bit, TRUE,
			_rd_blend_constant_color, _rd_blend_source_alpha, 0);
		rd_set_blend_constant(meter->tint_color);
		rd_set_blend_parts(_rd_blend_operation_bit, 0, 0, 0, _rd_blend_add);
		screen_geometry_alpha_kill(_screen_geometry_alpha_kill_enable);

		csmemset(&pixel_shader, 0, sizeof(pixel_shader));
		pixel_shader.texture_modes = 1;
		pixel_shader.combiner_count = 0x00011104;

		pixel_shader.constant_0[0] = meter->gradient_min_color;
		pixel_shader.constant_1[0] =
			real_alpha_to_pixel32(1.0f / MAX(meter->gradient * 8.0f, 1.0f)) |
			(meter->gradient_max_color & 0x00FFFFFF);
		pixel_shader.alpha_inputs[0] = 0x12081208;
		pixel_shader.rgb_inputs[0] = 0x1120E820;
		pixel_shader.alpha_outputs[0] = 0x00020C00;
		pixel_shader.rgb_outputs[0] = 0x00020C00;

		pixel_shader.constant_0[1] = meter->gradient_min_color;
		pixel_shader.constant_1[1] = meter->gradient_max_color;
		pixel_shader.alpha_inputs[1] = 0x6C200000;
		pixel_shader.alpha_outputs[1] = 0x000000C0;
		pixel_shader.rgb_inputs[1] = 0x3C011C02;
		pixel_shader.rgb_outputs[1] = 0x00000C00;

		pixel_shader.constant_0[2] = meter->gradient_min_color;
		pixel_shader.constant_1[2] = meter->flash_color;
		pixel_shader.alpha_inputs[2] = 0x0820B220;
		pixel_shader.alpha_outputs[2] = 0x00000C00;
		pixel_shader.rgb_inputs[2] =
			0x0C201C00 | (meter->flash_color_is_negative ? 0x000000E2 : 0x00000002);
		pixel_shader.rgb_outputs[2] = 0x00000C00;

		pixel_shader.constant_0[3] = meter->background_color;
		pixel_shader.constant_1[3] = meter->tint_color;
		pixel_shader.alpha_inputs[3] = 0x12201120;
		pixel_shader.alpha_outputs[3] = 0x00004C00;
		pixel_shader.rgb_inputs[3] = 0x0C200120;
		pixel_shader.rgb_outputs[3] = 0x00004C00;

		pixel_shader.final_combiner_inputs_abcd = 0x0C180000;
		pixel_shader.final_combiner_inputs_efg = 0x00001C00;

#ifdef HALO_CUSTOM_EDITION
		/* port: a Custom Edition map's meter whose bitmap is in Halo PC's
		channels (platform_ce_meter_in_pc_channels: every Halo PC order
		meter's on the desktop's builds, whose bitmaps are drawn as they
		are, so a static element drawing the same bitmap keeps its colors;
		on a console that swaps a 32-bit one's channels as it loads, a
		compressed one's, as Custom Edition's own shield and health meters
		are): the fill order is in its alpha and its shape in its color, so
		the meter reads them from there. The fill order is compared where
		the color was (stage 0) and makes the edge (stage 2); the shape,
		where alpha was, darkens the color (the final combiner) and, as the
		alpha kill no longer can, leaves the screen as it was outside the
		meter: the alpha that scales what's behind goes from 1 where there's
		no shape to the meter's where the shape reaches its minimum alpha
		(hud_draw.c, hud_meter_custom_edition: as Chimera's meter shader
		fades it; a fifth stage scales the shape by 1 over that, from a
		quarter's 4 at most, and a sixth fades) */
		if (platform_ce_meter_in_pc_channels(parameters->map[0]))
		{
			real minimum_alpha = meter->port_minimum_alpha ?
				(real)meter->port_minimum_alpha / (real)UNSIGNED_CHAR_MAX : 1.0f;

			screen_geometry_alpha_kill(_screen_geometry_alpha_kill_disable);

			pixel_shader.combiner_count = 0x00011106;
			pixel_shader.alpha_inputs[0] = 0x12181218;
			pixel_shader.rgb_inputs[0] = 0x1120F820;
			pixel_shader.alpha_inputs[2] = 0x1820B220;

			/* r1.a = 4 * t0.b * c0.a (1 / minimum alpha), up to 1 */
			pixel_shader.constant_0[4] =
				real_alpha_to_pixel32(PIN(0.25f / MAX(minimum_alpha, 0.25f), 0.0f, 1.0f));
			pixel_shader.alpha_inputs[4] = 0x08110000;
			pixel_shader.alpha_outputs[4] = 0x000200D0;
			pixel_shader.rgb_inputs[4] = 0x00000000;
			pixel_shader.rgb_outputs[4] = 0x00000000;
			/* r0.a = (1 - r1.a) * 1 + r1.a * r0.a */
			pixel_shader.alpha_inputs[5] = 0x3D201D1C;
			pixel_shader.alpha_outputs[5] = 0x00000C00;
			pixel_shader.rgb_inputs[5] = 0x00000000;
			pixel_shader.rgb_outputs[5] = 0x00000000;

			pixel_shader.final_combiner_inputs_abcd = 0x0C080000;
		}
#endif
#ifndef HALO_CONSOLE_NO_SMOOTH_METER_EDGES
#ifdef HALO_CUSTOM_EDITION
		else
#endif
		/* port: a filtered meter (hud_point_sampled, hud_draw.c: the HUD
		drawn larger than the Xbox's 640x480) samples texels on its shape's
		edges that are partly outside it, whose alpha is above 0, so the
		alpha kill keeps them. The final combiner scales the meter's color by
		that alpha, but the screen behind was scaled by the background's or
		the tint's alpha (darker than 1) as much there as inside, so each
		edge pixel darkened the screen without the color that goes with it,
		and each health unit had a dark outline (#854). Two more stages fade
		that darkening out over the edge: how much of the pixel is in the
		shape is taken as four times its alpha, up to 1 (r1.a), and the screen
		is scaled by 1 where none of it is and by the Xbox's alpha where all
		of it is. A texel inside the shape (alpha a quarter or more) draws as
		before; point sampled, every texel the alpha kill keeps is inside, and
		the meter keeps the Xbox's four stages. A console's build keeps them
		in every case (halo_port_features.h), as retail drew its meters. */
		if (!parameters->point_sampled)
		{
			pixel_shader.combiner_count = 0x00011106;
			/* r1.a = 4 * t0.a, up to 1 */
			pixel_shader.alpha_inputs[4] = 0x18200000;
			pixel_shader.alpha_outputs[4] = 0x000200D0;
			pixel_shader.rgb_inputs[4] = 0x00000000;
			pixel_shader.rgb_outputs[4] = 0x00000000;
			/* r0.a = (1 - r1.a) * 1 + r1.a * r0.a */
			pixel_shader.alpha_inputs[5] = 0x3D201D1C;
			pixel_shader.alpha_outputs[5] = 0x00000C00;
			pixel_shader.rgb_inputs[5] = 0x00000000;
			pixel_shader.rgb_outputs[5] = 0x00000000;
		}
#endif
	}
	else if (parameters->map[0])
	{
		real_argb_color map_color[NUMBER_OF_SCREEN_GEOMETRY_MAPS];

		csmemset(&pixel_shader, 0, sizeof(pixel_shader));
		pixel_shader.texture_modes =
			(((((parameters->map[2] ? 1 : 0) << 5) | (parameters->map[1] ? 1 : 0)) << 5) |
			(parameters->map[0] ? 1 : 0));

		tint = parameters->map_tint[0] ? parameters->map_tint[0] : global_real_rgb_white;
		map_color[0].rgb = *tint;
		tint = parameters->map_tint[1] ? parameters->map_tint[1] : global_real_rgb_white;
		map_color[1].rgb = *tint;
		tint = parameters->map_tint[2] ? parameters->map_tint[2] : global_real_rgb_white;
		map_color[2].rgb = *tint;
		map_color[0].alpha = parameters->map_fade[0] ? *parameters->map_fade[0] : 1.0f;
		map_color[1].alpha = parameters->map_fade[1] ? *parameters->map_fade[1] : 1.0f;
		map_color[2].alpha = parameters->map_fade[2] ? *parameters->map_fade[2] : 1.0f;

		pixel_shader.constant_0[0] = real_argb_color_to_pixel32(&map_color[0]);
		pixel_shader.constant_1[0] = real_argb_color_to_pixel32(&map_color[1]);
		pixel_shader.constant_0[1] = real_argb_color_to_pixel32(&map_color[2]);
		pixel_shader.constant_0[4] = real_argb_color_to_pixel32(&parameters->plasma_fade);
		pixel_shader.constant_0[5] = real_argb_color_to_pixel32(&parameters->plasma_fade);
		pixel_shader.constant_0[6] = real_argb_color_to_pixel32(&parameters->plasma_fade);
		pixel_shader.constant_0[7] = real_argb_color_to_pixel32(&parameters->plasma_fade);

		pixel_shader.rgb_outputs[0] = 0x00000089;
		pixel_shader.alpha_outputs[0] = 0x00000089;
		pixel_shader.rgb_inputs[0] = 0x08010902;
		pixel_shader.alpha_inputs[0] = 0x18111912;
		pixel_shader.rgb_inputs[1] = 0x0A010804;
		pixel_shader.rgb_outputs[1] = 0x000000AC;
		pixel_shader.alpha_inputs[1] = 0x1A111814;
		pixel_shader.alpha_outputs[1] = 0x000000AC;

		combiner_index = 2;
		if (parameters->map[1])
		{
			switch (parameters->map0_to_1_blend_function)
			{
				case _shader_framebuffer_blend_function_alpha_blend:
					pixel_shader.rgb_inputs[2] = 0x0C200920;
					pixel_shader.alpha_inputs[2] = 0x1C201920;
					pixel_shader.alpha_outputs[2] = 0x00000C00;
					pixel_shader.rgb_outputs[2] = 0x00000C00;
					break;

				case _shader_framebuffer_blend_function_multiply:
					pixel_shader.rgb_inputs[2] = 0x0C090000;
					pixel_shader.rgb_outputs[2] = 0x000000C0;
					pixel_shader.alpha_inputs[2] = 0x1C190000;
					pixel_shader.alpha_outputs[2] = 0x000000C0;
					break;

				case _shader_framebuffer_blend_function_double_multiply:
					pixel_shader.rgb_inputs[2] = 0x0C20E920;
					pixel_shader.alpha_inputs[2] = 0x1C20F920;
					pixel_shader.alpha_outputs[2] = 0x00000C00;
					pixel_shader.rgb_outputs[2] = 0x00000C00;
					break;

				case _shader_framebuffer_blend_function_add:
					pixel_shader.rgb_inputs[2] = 0x0C090000;
					pixel_shader.rgb_outputs[2] = 0x000100C0;
					pixel_shader.alpha_inputs[2] = 0x1C190000;
					pixel_shader.alpha_outputs[2] = 0x000100C0;
					break;

				case _shader_framebuffer_blend_function_reverse_subtract:
					pixel_shader.rgb_inputs[2] = 0x0C090000;
					pixel_shader.rgb_outputs[2] = 0x000020C0;
					pixel_shader.alpha_inputs[2] = 0x1C190000;
					pixel_shader.alpha_outputs[2] = 0x000000C0;
					break;

				case _shader_framebuffer_blend_function_min:
					pixel_shader.alpha_inputs[2] = 0x0820A920;
					pixel_shader.rgb_inputs[2] = 0x1920B820;
					pixel_shader.alpha_inputs[3] = 0x1C1C0C0C;
					pixel_shader.alpha_outputs[3] = 0x00024C00;
					pixel_shader.rgb_inputs[3] = 0x00000000;
					pixel_shader.rgb_outputs[3] = 0x00000000;
					pixel_shader.alpha_inputs[4] = 0x00005C5C;
					pixel_shader.alpha_outputs[4] = 0x00004D00;
					pixel_shader.rgb_inputs[4] = 0x00000000;
					pixel_shader.rgb_outputs[4] = 0x00000000;
					combiner_index = 5;
					pixel_shader.alpha_inputs[5] = 0x00000000;
					pixel_shader.alpha_outputs[5] = 0x00000C00;
					pixel_shader.rgb_inputs[5] = 0x1CA01DA0;
					pixel_shader.rgb_outputs[5] = 0x00000C00;
					pixel_shader.alpha_outputs[2] = 0x00000C00;
					pixel_shader.rgb_outputs[2] = 0x00000C00;
					break;
			}

			combiner_index++;
		}

		if (parameters->map[2])
		{
			switch (parameters->map1_to_2_blend_function)
			{
				case _shader_framebuffer_blend_function_alpha_blend:
					if (parameters->map0_to_1_blend_function ==
						_shader_framebuffer_blend_function_min)
					{
						pixel_shader.rgb_inputs[combiner_index] = 0x0C010A00 |
							(parameters->doing_plasma_effect ? 0x00000004 : 0x00000020);
					}
					else
					{
						pixel_shader.rgb_inputs[combiner_index] = 0x0C200A20;
					}
					pixel_shader.rgb_outputs[combiner_index] = 0x00000C00;
					pixel_shader.alpha_inputs[combiner_index] = 0x1C201A20;
					pixel_shader.alpha_outputs[combiner_index] = 0x00000C00;
					break;

				case _shader_framebuffer_blend_function_multiply:
					pixel_shader.rgb_inputs[combiner_index] = 0x0C0A0000;
					pixel_shader.rgb_outputs[combiner_index] = 0x000000C0;
					pixel_shader.alpha_inputs[combiner_index] = 0x1C1A0000;
					pixel_shader.alpha_outputs[combiner_index] = 0x000000C0;
					break;

				case _shader_framebuffer_blend_function_double_multiply:
					pixel_shader.rgb_inputs[combiner_index] = 0x0C20EA20;
					pixel_shader.rgb_outputs[combiner_index] = 0x00000C00;
					pixel_shader.alpha_inputs[combiner_index] = 0x1C20FA20;
					pixel_shader.alpha_outputs[combiner_index] = 0x00000C00;
					break;

				case _shader_framebuffer_blend_function_add:
					pixel_shader.rgb_inputs[combiner_index] = 0x0C0A0000;
					pixel_shader.rgb_outputs[combiner_index] = 0x000100C0;
					pixel_shader.alpha_inputs[combiner_index] = 0x1C1A0000;
					pixel_shader.alpha_outputs[combiner_index] = 0x000100C0;
					break;

				case _shader_framebuffer_blend_function_reverse_subtract:
					pixel_shader.rgb_inputs[combiner_index] = 0x0C0A0000;
					pixel_shader.rgb_outputs[combiner_index] = 0x000020C0;
					pixel_shader.alpha_inputs[combiner_index] = 0x1C1A0000;
					pixel_shader.alpha_outputs[combiner_index] = 0x000000C0;
					break;
			}

			combiner_index++;
		}

		pixel_shader.combiner_count = combiner_index | 0x00011100;
		pixel_shader.final_combiner_inputs_abcd = 0x0000000C;
		pixel_shader.final_combiner_inputs_efg = 0x00001C00;
	}

	rasterizer_set_pixel_shader(&pixel_shader);

	rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
	rasterizer_set_vertex_shader_permutation(
		SCREEN_GEOMETRY_VERTEX_SHADER_INDEX,
		SCREEN_GEOMETRY_VERTEX_TYPE,
		SCREEN_GEOMETRY_VERTEX_SHADER_PERMUTATION);

	/* port: a meter flashing glows past paper white, with display.hdr
	(port/linux/src/d3d8_gl.c, xgpu_tone_map.h) */
	halo_hdr_draw_kind(meter && (meter->flash_color & 0x00FFFFFF) && !meter->flash_color_is_negative ?
		HALO_HDR_KIND_HUD_GLOW : HALO_HDR_KIND_NONE);
	SCREEN_GEOMETRY_DRAW_QUADS(vertices);
	halo_hdr_draw_kind(HALO_HDR_KIND_NONE);

	/* port: a meter's stages past the Xbox's four (the smoothed edges' and a
	Halo PC meter's, above) taken back out of the shared pixel shader, which
	the Xbox's four-stage meter left empty there. The model shader reuses it
	and sets only the color half of stages 4 and 5 (rasterizer_xbox_models.c),
	so a meter's alpha there went on into the next frame's models: r1.a, their
	reflection mask, became four times the base map's alpha, and the models
	were drawn as chrome */
	if (meter)
	{
		for (combiner_index = 4; combiner_index < 6; combiner_index++)
		{
			pixel_shader.alpha_inputs[combiner_index] = 0;
			pixel_shader.alpha_outputs[combiner_index] = 0;
			pixel_shader.rgb_inputs[combiner_index] = 0;
			pixel_shader.rgb_outputs[combiner_index] = 0;
		}
	}

	screen_geometry_alpha_kill(_screen_geometry_alpha_kill_disable);

	return;
}

/* port: the depth the transparent queue sorts a run of sprites of this
shader at, its centroid there (the group's z_sort, below), so that
render_particles can cut a run where the queue's other groups sort */
real rasterizer_dynamic_unlit_geometry_z_sort(
	struct shader const *shader,
	real_point3d const *centroid)
{
	real_vector3d forward;
	real z_sort;

	vector_from_points3d(&global_window_parameters.camera.position, centroid, &forward);
	z_sort = -dot_product3d(&global_window_parameters.camera.forward, &forward);
	if (shader->base.type == _shader_type_effect &&
		TEST_FLAG(SHADER_GET_EFFECT(shader)->flags, _shader_effect_sort_bias_bit))
	{
		z_sort += SHADER_EFFECT_SORT_BIAS;
	}

	return z_sort;
}

void _rasterizer_dynamic_unlit_geometry_draw(
	struct shader const *shader,
	struct bitmap_data const *primary_map,
	struct render_animation const *animation,
	long dynamic_triangle_buffer_index,
	long dynamic_vertex_buffer_index,
	long triangle_count,
	real_point3d const *centroid,
	unsigned long geometry_flags)
{
	struct transparent_geometry_group *group;
	real_plane3d zero_plane;
	static boolean warned = FALSE;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		38,
		global_d3d_device);

	if (!rasterizer_debug_options.draw_dynamic_unlit_geometry)
	{
		return;
	}

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		42,
		!TEST_FLAG(geometry_flags, _rasterizer_geometry_viewspace_bit) ||
			shader->base.type==_shader_type_effect);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		44,
		shader->base.type==_shader_type_effect);

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		52,
		centroid);

	group = rasterizer_transparent_geometry_new_group();
	if (group)
	{
		zero_plane.n.i = 0.0f;
		zero_plane.n.j = 0.0f;
		zero_plane.n.k = 0.0f;
		zero_plane.d = 0.0f;

		group->geometry_flags = geometry_flags;
		group->object_index = 0;
		group->source_object_index = 0;
		group->shader = (struct shader *)shader;
		group->shader_permutation_index = 0;
		group->effect.type = _render_model_effect_type_none;
		group->dynamic_triangle_buffer_index = dynamic_triangle_buffer_index;
		group->triangle_buffer = NULL;
		group->first_triangle_index = 0;
		group->triangle_count = triangle_count;
		group->dynamic_vertex_buffer_index = dynamic_vertex_buffer_index;
		group->vertex_buffer = NULL;
		group->lightmap = primary_map;
		/* port: (rasterizer_dynamic_unlit_geometry_z_sort, the bias below
		with it) */
		group->z_sort = rasterizer_dynamic_unlit_geometry_z_sort(shader, centroid);
		group->centroid = *centroid;
		group->plane = zero_plane;
		group->model_base_map_scale.i = group->model_base_map_scale.j = 1.0f;
		group->previous_group_presorted_index = NONE;
		group->next_group_presorted_index = NONE;
		group->active_camouflage_transparent_source_object_index = 0;
		group->cortana_hack = FALSE;

		group->node_matrices = NULL;
		group->node_matrix_count = 0;
		group->lighting = NULL;
		group->animation = NULL;
		/* port: the radius the shader holds now, its run's (render_particles
		and particle_systems set it before each run; the zsprite draw reads it
		later, when the shader holds the last run's) */
		rasterizer_transparent_geometry_group_set_secondary_map_radius(
			group,
			SHADER_GET_EFFECT(shader)->secondary_map_radius);

		if (rasterizer_debug_options.statistics_mode == _rasterizer_statistics_mode_geometry)
		{
			rasterizer_frame_statistics.dynamic_unlit_draw_count++;
			rasterizer_frame_statistics.dynamic_unlit_triangle_count += triangle_count;
			rasterizer_frame_statistics.largest_dynamic_unlit_triangle_count = MAX(
				triangle_count,
				rasterizer_frame_statistics.largest_dynamic_unlit_triangle_count);
			rasterizer_frame_statistics.dynamic_unlit_vertex_count +=
				rasterizer_frame_statistics_count_dynamic_vertices(
					dynamic_triangle_buffer_index,
					0,
					triangle_count);
		}
	}
	else if (!warned)
	{
		error(
			_error_silent,
			"### ERROR too many transparent geometry groups");
		warned = TRUE;
	}

	return;
}

void _rasterizer_dynamic_lit_geometry_draw(
	void const *vertices,
	void const *parameters)
{
	return;
}

void _rasterizer_dynamic_screen_geometry_draw(
	long primitive_type,
	long vertex_type,
	long dynamic_vertex_buffer_index,
	long vertex_count)
{
	match_vassert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		255,
		FALSE,
		"_rasterizer_dynamic_screen_geometry_draw not supported no mo'");

	return;
}

void _rasterizer_dynamic_screen_geometry_add_multitexture_params_to_base(
	struct rasterizer_dynamic_screen_geometry_parameters *base,
	struct rasterizer_dynamic_screen_geometry_parameters const *multitex_params)
{
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		220,
		base);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_dynavobgeom.c",
		221,
		multitex_params);

	base->offset = multitex_params->offset;
	base->map_anchor_screen[1] = multitex_params->map_anchor_screen[1];
	base->map_anchor_screen[2] = multitex_params->map_anchor_screen[2];
	base->map[1] = multitex_params->map[1];
	base->map[2] = multitex_params->map[2];
	base->map_wrapped[1] = multitex_params->map_wrapped[1];
	base->map_wrapped[2] = multitex_params->map_wrapped[2];
	base->map_offset[1] = multitex_params->map_offset[1];
	base->map_offset[2] = multitex_params->map_offset[2];
	base->map_scale[1] = multitex_params->map_scale[1];
	base->map_scale[2] = multitex_params->map_scale[2];
	base->map_texture_scale[1] = multitex_params->map_texture_scale[1];
	base->map_texture_scale[2] = multitex_params->map_texture_scale[2];
	base->map_tint[1] = multitex_params->map_tint[1];
	base->map_tint[2] = multitex_params->map_tint[2];
	base->map_fade[1] = multitex_params->map_fade[1];
	base->map_fade[2] = multitex_params->map_fade[2];
	base->map0_to_1_blend_function = multitex_params->map0_to_1_blend_function;
	base->map1_to_2_blend_function = multitex_params->map1_to_2_blend_function;

	return;
}

/* ---------- private code */

/* stage 0's alpha kill, the stage's other state as it was */
static void screen_geometry_alpha_kill(
	unsigned long alpha_kill)
{
	struct rd_texture_stage texture_stage;

	csmemset(&texture_stage, 0, sizeof(texture_stage));
	texture_stage.size = RD_SIZE(struct rd_texture_stage);
	texture_stage.alpha_kill = alpha_kill;
	rd_set_texture_stage_parts(0, _rd_stage_alpha_kill_bit, &texture_stage);
}

/* a quad's four vertices from frame memory as a triangle fan, as the
game's immediate mode had them: Begin, each vertex's color, its texture
coordinates and its position, End */
static void screen_geometry_draw_quad(
	struct dynamic_screen_vertex const *vertices)
{
	static struct rd_vertex_element const elements[3] =
	{
		{ _screen_geometry_vertex_register_color, 0, _rd_vertex_color, 0,
			offsetof(struct dynamic_screen_vertex, color), 0 },
		{ _screen_geometry_vertex_register_texcoord, 0, _rd_vertex_float2, 0,
			offsetof(struct dynamic_screen_vertex, texture_coordinates), 0 },
		{ _screen_geometry_vertex_register_position, 0, _rd_vertex_float2, 0,
			offsetof(struct dynamic_screen_vertex, position), 0 },
	};
	static rd_layout layout;
	struct rd_stream stream;
	uint32_t offset;
	void *memory;

	if (!layout.id)
	{
		layout = rd_layout_make(elements, NUMBEROF(elements));
	}
	memory = rd_frame_alloc(NUMBER_OF_VERTICES_PER_QUADRILATERAL * sizeof(*vertices), &offset);
	if (!memory)
	{
		error(_error_silent, "### ERROR screen quad draw has no frame memory");
		return;
	}
	csmemcpy(memory, vertices, NUMBER_OF_VERTICES_PER_QUADRILATERAL * sizeof(*vertices));
	csmemset(&stream, 0, sizeof(stream));
	stream.buffer.id = RD_FRAME_MEMORY;
	stream.offset = offset;
	stream.stride = sizeof(*vertices);
	rd_set_layout(layout);
	rd_set_streams(&stream, 1);
	rd_draw(_rd_primitive_triangle_fan, 0, NUMBER_OF_VERTICES_PER_QUADRILATERAL);

	return;
}

#ifdef HALO_CONSOLE_SCREEN_QUAD_RUNS
/* port: the run's quads one after another with the set-up the first one made
(the frame memory holds one quad's vertices at a time) */
static void screen_geometry_draw_quad_run(
	struct dynamic_screen_vertex const *vertices,
	long quad_count)
{
	long quad_index;

	for (quad_index = 0; quad_index < quad_count; quad_index++)
	{
		screen_geometry_draw_quad(vertices + quad_index * NUMBER_OF_VERTICES_PER_QUADRILATERAL);
	}

	return;
}

void rasterizer_psuedo_dynamic_screen_quad_run_draw(
	struct rasterizer_dynamic_screen_geometry_parameters *parameters,
	struct dynamic_screen_vertex *vertices,
	long quad_count)
{
	screen_quad_run_count = quad_count;
	_rasterizer_psuedo_dynamic_screen_quad_draw(parameters, vertices);
	screen_quad_run_count = 0;

	return;
}
#endif
