/*
RASTERIZER_XBOX_TEXT.C

symbols in this file:
00162EA0 01b0:
	_code_00162ea0 (0000)
00163050 0050:
	_code_00163050 (0000)
001630A0 0220:
	_code_001630a0 (0000)
001632C0 0060:
	_code_001632c0 (0000)
00163320 0010:
	_code_00163320 (0000)
00163330 0010:
	_rasterizer_text_end (0000)
00163340 0020:
	_code_00163340 (0000)
00163360 0010:
	_code_00163360 (0000)
00163370 0010:
	_code_00163370 (0000)
00163380 0010:
	_code_00163380 (0000)
00163390 0690:
	_rasterizer_text_begin (0000)
00163A20 0120:
	_rasterizer_text_draw_character (0000)
00292B28 0036:
	??_C@_0DG@NLGEIAMP@c?3?2halo?2SOURCE?2rasterizer?2xbox?2r@ (0000)
00292B60 0030:
	??_C@_0DA@FEBHLDDN@?$CD?$CD?$CD?5ERROR?5rasterizer_text_draw_c@ (0000)
00292B90 0087:
	??_C@_0IH@NAGGOICD@IDirect3DDevice8_SetVertexData2f@ (0000)
00292C18 007d:
	??_C@_0HN@NMADEKEL@IDirect3DDevice8_SetVertexData2f@ (0000)
00292C98 0058:
	??_C@_0FI@KKLBHBJN@IDirect3DDevice8_SetVertexDataCo@ (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "bitmaps/bitmap_color_conversion.h"
#include "cseries/errors.h"
#include "real_math.h"
/* (drawn through the renderer interface, render_device.h: its transitional
backend makes the same Direct3D 8 calls this file made before, so the
retail object's out-of-line copies of the D3D inline wrappers, code_00162ea0
to code_00163380 above, are no longer this file's) */
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

struct rasterizer_text_vertex
{
	real x;
	real y;
	real u;
	real v;
	unsigned long color;
};

struct bitmap_data;

struct rasterizer_text_begin_parameters
{
	void *meter_parameters;
	real_vector2d const *scale;
	boolean map_enabled[3];
	byte pad0B;
	struct bitmap_data const *map[3];
	boolean clamp[3];
	byte pad1B;
	real_vector2d const *texture_offset[3];
	real first_constants[6];
	real second_constants[6];
	real_rgb_color const *constant_color[3];
	real_argb_color color;
	unsigned long reserved74;
	real const *constant_alpha[3];
	unsigned long reserved84;
	short framebuffer_blend_function;
	boolean point_filtering;
	byte pad8B;
};

/* ---------- prototypes */

void rasterizer_error(
	long error_result,
	char const *format,
	...);

void rasterizer_set_framebuffer_blend_function(
	short function);

void rasterizer_set_texture_bitmap_data(
	short stage,
	struct bitmap_data const *bitmap);

#ifdef HALO_64BIT
/* (as defined: an x64 Windows caller leaves the upper bits of an argument
narrower than the definition's parameter as they are) */
void rasterizer_set_vertex_shader_permutation(
	short vertex_shader_index,
	short vertex_type,
	short permutation_index);
#else
void rasterizer_set_vertex_shader_permutation(
	short vertex_type,
	short permutation,
	boolean one_node);
#endif

void rasterizer_set_pixel_shader(
	struct pixel_shader_definition const *pixel_shader_definition);


/* ---------- globals */

/* (global_d3d_device: render_device_d3d8.h) */
extern struct pixel_shader_definition pixel_shader;

/* ---------- public code */

void rasterizer_text_end(
	void)
{
	return;
}

void rasterizer_text_begin(
	struct rasterizer_text_begin_parameters const *parameters)
{
	real vertex_constants[5][4];
	real texture_constants[6][4];
	short window_height;
	short window_width;
	real_vector2d scale;
	short map_index;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_text.c",
		13,
		global_d3d_device);
	if (rasterizer_debug_options.draw_dynamic_screen_geometry &&
		global_window_parameters.rasterizer_target == 0)
	{
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_text.c",
			18,
			parameters);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_text.c",
			20,
			parameters->map[0]);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_text.c",
			22,
			!parameters->map[2] || parameters->map[1]);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_text.c",
			24,
			!parameters->map[1] || !parameters->meter_parameters);

		/* (only the parts this file sets: the front face, depth writes and
		compare are the game's other files', the blend's factors and
		operation the framebuffer blend function's, set next. No z bias:
		the enables off, and amounts of a z bias of 0) */
		rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_none, 0);
		rd_set_color_write(1 | 2 | 4);
		rd_set_blend_parts(_rd_blend_enable_bit, TRUE, 0, 0, 0);
		rd_set_depth_parts(_rd_depth_test_bit, FALSE, FALSE, 0);
		rd_set_depth_bias(FALSE);
		rd_set_depth_bias_amounts(0.0f, 0.0f);
		rasterizer_set_framebuffer_blend_function(
			parameters->framebuffer_blend_function);

		window_width = global_window_parameters.camera.viewport_bounds.x1 -
			global_window_parameters.camera.viewport_bounds.x0;
		window_height = global_window_parameters.camera.viewport_bounds.y1 -
			global_window_parameters.camera.viewport_bounds.y0;
		if (parameters->scale)
			scale.i = 2.0f * parameters->scale->i / window_width;
		else
			scale.i = 0.0f;
		if (parameters->scale)
			scale.j = -2.0f * parameters->scale->j / window_height;
		else
			scale.j = 0.0f;

		vertex_constants[0][0] = 2.0f / window_width;
		vertex_constants[0][1] = 0.0f;
		vertex_constants[0][2] = 0.0f;
		vertex_constants[0][3] = scale.i - (1.0f + 1.0f / window_width);
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
		/* (the menus' columns centered: rasterizer_interface_begin) */
		vertex_constants[0][3] += 2.0f * rasterizer_interface_offset_x() / window_width;
#endif
		vertex_constants[1][0] = 0.0f;
		vertex_constants[1][1] = -2.0f / window_height;
		vertex_constants[1][2] = 0.0f;
		vertex_constants[1][3] = scale.j + 1.0f / window_height + 1.0f;
		vertex_constants[2][0] = 0.0f;
		vertex_constants[2][1] = 0.0f;
		vertex_constants[2][2] = 0.0f;
		vertex_constants[2][3] = 0.5f;
		vertex_constants[3][0] = 0.0f;
		vertex_constants[3][1] = 0.0f;
		vertex_constants[3][2] = 0.0f;
		vertex_constants[3][3] = 1.0f;
		vertex_constants[4][0] = parameters->second_constants[0];
		vertex_constants[4][1] = parameters->second_constants[1];
		vertex_constants[4][2] = 0.0f;
		vertex_constants[4][3] = 1.0f;

		texture_constants[0][0] = parameters->second_constants[2];
		texture_constants[0][1] = parameters->second_constants[3];
		texture_constants[0][2] = parameters->second_constants[4];
		texture_constants[0][3] = parameters->second_constants[5];
		texture_constants[1][0] = parameters->map_enabled[0] ? 1.0f : 0.0f;
		texture_constants[1][1] = parameters->map_enabled[0] ? 0.0f : 1.0f;
		texture_constants[1][2] = parameters->map_enabled[1] ? 1.0f : 0.0f;
		texture_constants[1][3] = parameters->map_enabled[1] ? 0.0f : 1.0f;
		texture_constants[2][0] = parameters->map_enabled[2] ? 1.0f : 0.0f;
		texture_constants[2][1] = parameters->map_enabled[2] ? 0.0f : 1.0f;
		texture_constants[2][2] = parameters->texture_offset[0] ? parameters->texture_offset[0]->i : 0.0f;
		texture_constants[2][3] = parameters->texture_offset[0] ? parameters->texture_offset[0]->j : 0.0f;
		texture_constants[3][0] = parameters->texture_offset[1] ? parameters->texture_offset[1]->i : 0.0f;
		texture_constants[3][1] = parameters->texture_offset[1] ? parameters->texture_offset[1]->j : 0.0f;
		texture_constants[3][2] = parameters->texture_offset[2] ? parameters->texture_offset[2]->i : 0.0f;
		texture_constants[3][3] = parameters->texture_offset[2] ? parameters->texture_offset[2]->j : 0.0f;
		texture_constants[4][0] = parameters->first_constants[0];
		texture_constants[4][1] = parameters->first_constants[1];
		texture_constants[4][2] = parameters->first_constants[2];
		texture_constants[4][3] = parameters->first_constants[3];
		texture_constants[5][0] = parameters->first_constants[4];
		texture_constants[5][1] = parameters->first_constants[5];
		texture_constants[5][2] = 0.0f;
		texture_constants[5][3] = 0.0f;

		rd_set_constants(-68, &vertex_constants[0][0], 5);
		rd_set_constants(-63, &texture_constants[0][0], 6);

		map_index = 0;
map_loop:
		{
			long map_array_index;
			short map_stage;
			struct bitmap_data const *bitmap;

			map_stage = map_index;
			map_array_index = map_stage;
			bitmap = parameters->map[map_array_index];
			/* Texture maps are contiguous; the original exits at the first gap.
			 * Keep the increment on the populated path to preserve that control
			 * flow and VC7's direct signed-index loop shape. */
			if (bitmap)
			{
				struct rd_sampler sampler;

				rasterizer_set_texture_bitmap_data(map_index, bitmap);
				/* (only the parts this file sets: what the game leaves in a
				stage's w addressing differs from draw to draw. The texture
				is rasterizer_set_texture_bitmap_data's) */
				csmemset(&sampler, 0, sizeof(sampler));
				sampler.size = RD_SIZE(struct rd_sampler);
				sampler.address[0] = sampler.address[1] =
					parameters->clamp[map_array_index] ? _rd_address_wrap : _rd_address_clamp;
				sampler.magnify = sampler.minify = sampler.mip =
					parameters->point_filtering ? _rd_filter_point : _rd_filter_linear;
				rd_set_sampler_parts(map_array_index, _rd_sampler_address_u_bit | _rd_sampler_address_v_bit |
					_rd_sampler_magnify_bit | _rd_sampler_minify_bit | _rd_sampler_mip_bit, &sampler);
				map_index++;
			}
			else
			{
				goto maps_done;
			}
			if (map_index < 3)
				goto map_loop;
		}

maps_done:
		rasterizer_set_vertex_shader_permutation(4, 8, TRUE);
		if (parameters->map[0])
		{
			real_argb_color *constant_colors;
			real_rgb_color const *constant_color;

			constant_colors = (real_argb_color *)&vertex_constants[2];
			csmemset(&pixel_shader, 0, sizeof(pixel_shader));
			pixel_shader.texture_modes =
				((((parameters->map[2] != NULL) << 5) |
				(parameters->map[1] != NULL)) << 5) |
				(parameters->map[0] != NULL);
			constant_color = parameters->constant_color[0] ?
				parameters->constant_color[0] : global_real_rgb_white;
			constant_colors[0].rgb = *constant_color;
			constant_color = parameters->constant_color[1] ?
				parameters->constant_color[1] : global_real_rgb_white;
			constant_colors[1].rgb = *constant_color;
			constant_color = parameters->constant_color[2] ?
				parameters->constant_color[2] : global_real_rgb_white;
			constant_colors[2].rgb = *constant_color;
			if (parameters->constant_alpha[0])
				constant_colors[0].alpha = *parameters->constant_alpha[0];
			else
				constant_colors[0].alpha = 1.0f;
			if (parameters->constant_alpha[1])
				constant_colors[1].alpha = *parameters->constant_alpha[1];
			else
				constant_colors[1].alpha = 1.0f;
			if (parameters->constant_alpha[2])
				constant_colors[2].alpha = *parameters->constant_alpha[2];
			else
				constant_colors[2].alpha = 1.0f;
			pixel_shader.constant_0[0] = real_argb_color_to_pixel32(&constant_colors[0]);
			pixel_shader.constant_1[0] = real_argb_color_to_pixel32(&constant_colors[1]);
			pixel_shader.constant_0[1] = real_argb_color_to_pixel32(&constant_colors[2]);
			pixel_shader.constant_0[4] = real_argb_color_to_pixel32(&parameters->color);
			pixel_shader.constant_0[5] = real_argb_color_to_pixel32(&parameters->color);
			pixel_shader.constant_0[6] = real_argb_color_to_pixel32(&parameters->color);
			pixel_shader.constant_0[7] = real_argb_color_to_pixel32(&parameters->color);
			pixel_shader.rgb_outputs[0] = 0x89;
			pixel_shader.alpha_outputs[0] = 0x89;
			pixel_shader.rgb_inputs[0] = 0x08010902;
			pixel_shader.alpha_inputs[0] = 0x18111912;
			pixel_shader.rgb_inputs[1] = 0x0A010804;
			pixel_shader.rgb_outputs[1] = 0xAC;
			pixel_shader.alpha_inputs[1] = 0x1A111814;
			pixel_shader.alpha_outputs[1] = 0xAC;
			pixel_shader.combiner_count = 0x11102;
			pixel_shader.final_combiner_inputs_abcd = 12;
			pixel_shader.final_combiner_inputs_efg = 0x1C00;
		}

		rasterizer_set_pixel_shader(&pixel_shader);
		rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
		rasterizer_set_vertex_shader_permutation(4, 8, FALSE);
		{
			struct rd_texture_stage texture_stage;

			/* (no alpha kill; the stage's other state as it was) */
			csmemset(&texture_stage, 0, sizeof(texture_stage));
			texture_stage.size = RD_SIZE(struct rd_texture_stage);
			rd_set_texture_stage_parts(0, _rd_stage_alpha_kill_bit, &texture_stage);
		}
	}

	return;
}

void rasterizer_text_draw_character(
	struct rasterizer_text_vertex const *vertices)
{
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_text.c",
		216,
		global_d3d_device);

	if (rasterizer_debug_options.draw_dynamic_screen_geometry &&
		global_window_parameters.rasterizer_target == 0)
	{
		/* (the color, the texture coordinates, then the position, as the
		game's immediate mode had them) */
		static struct rd_vertex_element const elements[3] =
		{
			{ 9, 0, _rd_vertex_color, 0, offsetof(struct rasterizer_text_vertex, color), 0 },
			{ 4, 0, _rd_vertex_float2, 0, offsetof(struct rasterizer_text_vertex, u), 0 },
			{ 0, 0, _rd_vertex_float2, 0, offsetof(struct rasterizer_text_vertex, x), 0 },
		};
		static rd_layout layout;
		struct rd_stream stream;
		uint32_t offset;
		void *memory;

		if (!layout.id)
			layout = rd_layout_make(elements, 3);
		memory = rd_frame_alloc(4 * sizeof(*vertices), &offset);
		if (!memory)
		{
			error(2, "### ERROR rasterizer_text_draw_character failed");
			return;
		}
		csmemcpy(memory, vertices, 4 * sizeof(*vertices));
		csmemset(&stream, 0, sizeof(stream));
		stream.buffer.id = RD_FRAME_MEMORY;
		stream.offset = offset;
		stream.stride = sizeof(*vertices);
		rd_set_layout(layout);
		rd_set_streams(&stream, 1);
		rd_draw(_rd_primitive_triangle_fan, 0, 4);
	}

	return;
}

/* ---------- private code */
