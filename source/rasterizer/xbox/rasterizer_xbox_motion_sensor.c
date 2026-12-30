/*
RASTERIZER_XBOX_MOTION_SENSOR.C

symbols in this file:
0015D220 01b0:
	_code_0015d220 (D3DDevice_SetRenderState)
0015D3D0 0050:
	_code_0015d3d0 (D3DDevice_SetTextureStageState)
0015D420 0220:
	_code_0015d420 (IDirect3DDevice8_SetRenderState)
0015D640 0060:
	_code_0015d640 (IDirect3DDevice8_SetTextureStageState)
0015D6A0 0010:
	_code_0015d6a0 (IDirect3DDevice8_SetVertexShaderConstant)
0015D6B0 0020:
	_code_0015d6b0 (IDirect3DDevice8_SetVertexData2f)
0015D6D0 0030:
	_code_0015d6d0 (IDirect3DDevice8_SetVertexData4f)
0015D700 0010:
	_code_0015d700 (IDirect3DDevice8_SetVertexData2s)
0015D710 0010:
	_code_0015d710 (IDirect3DDevice8_Begin)
0015D720 0010:
	_code_0015d720 (IDirect3DDevice8_End)
0015D730 0280:
	__rasterizer_hud_motion_sensor_blip_begin (0000)
0015D9B0 0180:
	__rasterizer_hud_motion_sensor_blip_draw (0000)
0015DB30 0780:
	__rasterizer_hud_motion_sensor_blip_end (0000)
00291ECC 003f:
	??_C@_0DP@DPMIHOMG@c?3?2halo?2SOURCE?2rasterizer?2xbox?2r@ (0000)
00291F0C 0004:
	__real@bd000000 (0000)
00465E27 0001:
	_bss_00465e27 (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cache/texture_cache.h"
#include "cseries/errors.h"
#include "bitmaps/bitmap_group.h"
#include "game/players.h"
#include "interface/interface.h"
#include "math/real_math.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

/* a vertex in frame memory: its color (given at the first vertex and held
after it, as immediate mode's registers hold: render_device.h, 1.6), its
texture coordinates (whole, for a blip and the sensor's face; or not, for
the sweep), and its position */
struct motion_sensor_vertex
{
	real color[4];
	byte color_given;
	byte pad[3];
	short texture_coordinates[2];
	real texture_position[2];
	real position[2];
};

enum
{
	_motion_sensor_layout_blip,
	_motion_sensor_layout_sweep,
	_motion_sensor_layout_face,
	NUMBER_OF_MOTION_SENSOR_LAYOUTS
};

/* ---------- prototypes */

struct bitmap_data *bitmap_group_try_and_get_bitmap(
	long bitmap_group_index,
	short bitmap_index);

#ifdef HALO_64BIT
/* (as defined: an x64 Windows caller leaves the upper bits of an argument
narrower than the definition's parameter as they are) */
void rasterizer_set_target(
	short target,
	short mipmap_index,
	pixel32 clear_color,
	boolean clear,
	boolean zbuffer);

void rasterizer_set_target_as_texture(
	short stage,
	short target,
	short maximum_mipmap_level);
#else
void rasterizer_set_target(
	word target,
	boolean use_depth_buffer,
	boolean clear_color,
	boolean clear_depth,
	boolean clear_stencil);

void rasterizer_set_target_as_texture(
	short stage,
	long target,
	boolean filtered);
#endif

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
	struct pixel_shader_definition const *definition);

void SetRenderStateSmart(
	unsigned long state,
	unsigned long value);

static void motion_sensor_draw(
	short layout_index,
	struct motion_sensor_vertex const *vertices);
static void motion_sensor_sampler(
	unsigned long parts,
	short address,
	unsigned long border,
	short mip);

/* ---------- globals */

extern struct pixel_shader_definition pixel_shader;

static boolean bss_00465e27 = {0};

/* ---------- public code */

void _rasterizer_hud_motion_sensor_blip_begin(
	void)
{
	struct bitmap_data *blip_bitmap;
	struct bitmap_data *large_blip_bitmap;
	real vertex_constants[5][4];

	blip_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_motion_blip),
		0);
	large_blip_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_iface_map1),
		0);

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_motion_sensor.c",
		27,
		global_d3d_device);

	bss_00465e27 = FALSE;
	if (rasterizer_debug_options.draw_hud_motion_sensor &&
		_texture_cache_bitmap_get_hardware_format(blip_bitmap, FALSE, TRUE) &&
		_texture_cache_bitmap_get_hardware_format(large_blip_bitmap, FALSE, TRUE))
	{
		bss_00465e27 = TRUE;
		rasterizer_set_target(4, FALSE, FALSE, TRUE, FALSE);
		rasterizer_set_texture_bitmap_data(0, blip_bitmap);

		motion_sensor_sampler(_rd_sampler_address_u_bit | _rd_sampler_address_v_bit | _rd_sampler_magnify_bit |
			_rd_sampler_minify_bit | _rd_sampler_mip_bit, _rd_address_border, 0, _rd_filter_point);

		rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
		rd_set_color_write(0x7);
		rd_set_blend_parts(_rd_blend_enable_bit | _rd_blend_source_bit | _rd_blend_destination_bit |
			_rd_blend_operation_bit, TRUE, _rd_blend_one, _rd_blend_one, _rd_blend_add);
		rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
		rd_set_depth_parts(_rd_depth_test_bit, FALSE, 0, 0);
		rd_set_z_bias(0);

		rasterizer_set_vertex_shader_permutation(4, 8, FALSE);

		vertex_constants[0][0] = 1.0f;
		vertex_constants[0][1] = 0.0f;
		vertex_constants[0][2] = 0.0f;
		vertex_constants[0][3] = 0.0f;
		vertex_constants[1][0] = 0.0f;
		vertex_constants[1][1] = 1.0f;
		vertex_constants[1][2] = 0.0f;
		vertex_constants[1][3] = 0.0f;
		vertex_constants[2][0] = 0.0f;
		vertex_constants[2][1] = 0.0f;
		vertex_constants[2][2] = 1.0f;
		vertex_constants[2][3] = 0.0f;
		vertex_constants[3][0] = 0.0f;
		vertex_constants[3][1] = 0.0f;
		vertex_constants[3][2] = 0.0f;
		vertex_constants[3][3] = 1.0f;
		vertex_constants[4][0] = 1.0f;
		vertex_constants[4][1] = 1.0f;
		vertex_constants[4][2] = 0.0f;
		vertex_constants[4][3] = 1.0f;
		rd_set_constants(-68, &vertex_constants[0][0], 5);

		csmemset(&pixel_shader, 0, sizeof(pixel_shader));
		pixel_shader.texture_modes = 1;
		pixel_shader.combiner_count = 1;
		pixel_shader.final_combiner_inputs_abcd = 0x08040000;
		rasterizer_set_pixel_shader(&pixel_shader);
	}

	return;
}

void _rasterizer_hud_motion_sensor_blip_draw(
	real_point2d const *position,
	real intensity,
	real size,
	real_rgb_color const *color,
	boolean large_blip)
{
	struct bitmap_data *blip_bitmap;
	struct bitmap_data *large_blip_bitmap;
	real_point2d scaled_position;
	real radius;
	struct motion_sensor_vertex vertices[4];
	short index;

	blip_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_motion_blip),
		0);
	large_blip_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_iface_map1),
		0);

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_motion_sensor.c",
		109,
		global_d3d_device);

	rasterizer_set_texture_bitmap_data(
		0,
		large_blip ? large_blip_bitmap : blip_bitmap);
	if (rasterizer_debug_options.draw_hud_motion_sensor && bss_00465e27)
	{
		radius = size * 0.0625f;
		scaled_position.x = position->x * -0.03125f;
		scaled_position.y = position->y * -0.03125f;

		csmemset(vertices, 0, sizeof(vertices));
		for (index = 0; index < 4; index++)
		{
			vertices[index].color[0] = color->red * intensity;
			vertices[index].color[1] = color->green * intensity;
			vertices[index].color[2] = color->blue * intensity;
			vertices[index].color[3] = 1.0f;
			vertices[index].color_given = index == 0;
			vertices[index].texture_coordinates[0] = index == 1 || index == 2;
			vertices[index].texture_coordinates[1] = index >= 2;
		}
		vertices[0].position[0] = scaled_position.x - radius;
		vertices[0].position[1] = scaled_position.y + radius;
		vertices[1].position[0] = scaled_position.x + radius;
		vertices[1].position[1] = scaled_position.y + radius;
		vertices[2].position[0] = scaled_position.x + radius;
		vertices[2].position[1] = scaled_position.y - radius;
		vertices[3].position[0] = scaled_position.x - radius;
		vertices[3].position[1] = scaled_position.y - radius;
		motion_sensor_draw(_motion_sensor_layout_blip, vertices);
	}

	return;
}

void _rasterizer_hud_motion_sensor_blip_end(
	real_point2d const *center,
	real scale)
{
	struct bitmap_data *sweep_bitmap;
	struct bitmap_data *sweep_mask_bitmap;
	real vertex_constants[5][4];
	real half_scale;
	real high;
	real low;
	real radius;
	short height;
	short width;
	struct motion_sensor_vertex vertices[4];
	short index;
	static real const corners[4][2] =
	{
		{ -1.015625f, 1.046875f },
		{ 1.046875f, 1.046875f },
		{ 1.046875f, -1.015625f },
		{ -1.015625f, -1.015625f },
	};

	sweep_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_motion_sweep),
		0);
	sweep_mask_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_motion_sweep_mask),
		0);

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_motion_sensor.c",
		156,
		global_d3d_device);

	if (rasterizer_debug_options.draw_hud_motion_sensor)
	{
		if (bss_00465e27 &&
			_texture_cache_bitmap_get_hardware_format(sweep_bitmap, FALSE, TRUE) &&
			_texture_cache_bitmap_get_hardware_format(sweep_mask_bitmap, FALSE, TRUE))
		{
			rasterizer_set_texture_bitmap_data(0, sweep_bitmap);
			/* (the border color between the addressing and the filters) */
			motion_sensor_sampler(_rd_sampler_address_u_bit | _rd_sampler_address_v_bit, _rd_address_border, 0, 0);
			motion_sensor_sampler(_rd_sampler_border_bit, 0, 0x46000000, 0);
			motion_sensor_sampler(_rd_sampler_magnify_bit | _rd_sampler_minify_bit | _rd_sampler_mip_bit, 0, 0,
				_rd_filter_point);

			rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
			rd_set_color_write(0x7);
			rd_set_blend_parts(_rd_blend_enable_bit | _rd_blend_source_bit | _rd_blend_destination_bit |
				_rd_blend_operation_bit, TRUE, _rd_blend_one, _rd_blend_source_alpha, _rd_blend_add);
			rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
			rd_set_depth_parts(_rd_depth_test_bit, FALSE, 0, 0);
			rd_set_z_bias(0);
			rasterizer_set_vertex_shader_permutation(4, 8, FALSE);

			vertex_constants[0][0] = 1.0f;
			vertex_constants[0][1] = 0.0f;
			vertex_constants[0][2] = 0.0f;
			vertex_constants[0][3] = 0.0f;
			vertex_constants[1][0] = 0.0f;
			vertex_constants[1][1] = 1.0f;
			vertex_constants[1][2] = 0.0f;
			vertex_constants[1][3] = 0.0f;
			vertex_constants[2][0] = 0.0f;
			vertex_constants[2][1] = 0.0f;
			vertex_constants[2][2] = 1.0f;
			vertex_constants[2][3] = 0.0f;
			vertex_constants[3][0] = 0.0f;
			vertex_constants[3][1] = 0.0f;
			vertex_constants[3][2] = 0.0f;
			vertex_constants[3][3] = 1.0f;
			vertex_constants[4][0] = 1.0f;
			vertex_constants[4][1] = 1.0f;
			vertex_constants[4][2] = 0.0f;
			vertex_constants[4][3] = 1.0f;
			rd_set_constants(-68, &vertex_constants[0][0], 5);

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

			half_scale = scale * 0.5f;
			low = 0.5f - half_scale;
			high = 0.5f + half_scale;
			csmemset(vertices, 0, sizeof(vertices));
			for (index = 0; index < 4; index++)
			{
				vertices[index].color[0] = 0.4588f;
				vertices[index].color[1] = 0.7294f;
				vertices[index].color[2] = 1.0f;
				vertices[index].color[3] = 1.0f;
				vertices[index].color_given = index == 0;
				vertices[index].texture_position[0] = index == 1 || index == 2 ? low : high;
				vertices[index].texture_position[1] = index >= 2 ? high : low;
				vertices[index].position[0] = corners[index][0];
				vertices[index].position[1] = corners[index][1];
			}
			motion_sensor_draw(_motion_sensor_layout_sweep, vertices);

			rasterizer_set_texture_bitmap_data(0, sweep_mask_bitmap);
			rd_set_blend_parts(_rd_blend_enable_bit | _rd_blend_source_bit | _rd_blend_destination_bit, TRUE,
				_rd_blend_zero, _rd_blend_source_alpha, 0);

			csmemset(&pixel_shader, 0, sizeof(pixel_shader));
			pixel_shader.texture_modes = 1;
			pixel_shader.combiner_count = 1;
			pixel_shader.final_combiner_inputs_abcd = 8;
			pixel_shader.final_combiner_inputs_efg = 0x1800;
			rasterizer_set_pixel_shader(&pixel_shader);

			csmemset(vertices, 0, sizeof(vertices));
			for (index = 0; index < 4; index++)
			{
				vertices[index].color[0] = 0.4f;
				vertices[index].color[1] = 0.8f;
				vertices[index].color[2] = 0.4f;
				vertices[index].color[3] = 1.0f;
				vertices[index].color_given = index == 0;
				vertices[index].texture_position[0] = index == 1 || index == 2 ? 0.0f : 1.0f;
				vertices[index].texture_position[1] = index >= 2 ? 1.0f : 0.0f;
				vertices[index].position[0] = corners[index][0];
				vertices[index].position[1] = corners[index][1];
			}
			motion_sensor_draw(_motion_sensor_layout_sweep, vertices);

			rasterizer_set_target(
				global_window_parameters.rasterizer_target,
				FALSE,
				FALSE,
				FALSE,
				TRUE);
			rasterizer_set_target_as_texture(0, 4, FALSE);
			motion_sensor_sampler(_rd_sampler_address_u_bit | _rd_sampler_address_v_bit | _rd_sampler_magnify_bit |
				_rd_sampler_minify_bit | _rd_sampler_mip_bit | _rd_sampler_border_bit, _rd_address_clamp, 0,
				_rd_filter_point);
			rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_counterclockwise, 0);
			rd_set_color_write(0x7);
			SetRenderStateSmart(0x3B, TRUE);
			SetRenderStateSmart(0x3E, TRUE);
			SetRenderStateSmart(0x3F, 0x303);
			SetRenderStateSmart(0x4A, 0x8006);
			SetRenderStateSmart(0x3C, FALSE);
			SetRenderStateSmart(0x7B, FALSE);
			rd_set_z_bias(0);
			rasterizer_set_vertex_shader_permutation(4, 8, FALSE);

			width = global_window_parameters.camera.viewport_bounds.x1 - global_window_parameters.camera.viewport_bounds.x0;
			height = global_window_parameters.camera.viewport_bounds.y1 - global_window_parameters.camera.viewport_bounds.y0;
			vertex_constants[0][0] = 2.0f / width;
			vertex_constants[0][1] = 0.0f;
			vertex_constants[0][2] = 0.0f;
			vertex_constants[0][3] = -1.0f - 1.0f / width;
			vertex_constants[1][0] = 0.0f;
			vertex_constants[1][1] = -2.0f / height;
			vertex_constants[1][2] = 0.0f;
			vertex_constants[1][3] = 1.0f + 1.0f / height;
			vertex_constants[2][0] = 0.0f;
			vertex_constants[2][1] = 0.0f;
			vertex_constants[2][2] = 0.0f;
			vertex_constants[2][3] = 0.5f;
			vertex_constants[3][0] = 0.0f;
			vertex_constants[3][1] = 0.0f;
			vertex_constants[3][2] = 0.0f;
			vertex_constants[3][3] = 1.0f;
			vertex_constants[4][0] = 1.0f;
			vertex_constants[4][1] = 1.0f;
			vertex_constants[4][2] = 0.0f;
			vertex_constants[4][3] = 1.0f;
			rd_set_constants(-68, &vertex_constants[0][0], 5);

			csmemset(&pixel_shader, 0, sizeof(pixel_shader));
			pixel_shader.texture_modes = 1;
			pixel_shader.combiner_count = 1;
			pixel_shader.final_combiner_inputs_abcd = 8;
			pixel_shader.final_combiner_inputs_efg = 0x1800;
			rasterizer_set_pixel_shader(&pixel_shader);

			radius = local_player_count() > 1 ? 32.0f : 42.0f;
			/* port: its blips glow past paper white, with display.hdr
			(port/linux/src/d3d8_gl.c, xgpu_tone_map.h) */
			halo_hdr_draw_kind(HALO_HDR_KIND_HUD_GLOW);
			csmemset(vertices, 0, sizeof(vertices));
			for (index = 0; index < 4; index++)
			{
				vertices[index].texture_coordinates[0] = index == 1 || index == 2;
				vertices[index].texture_coordinates[1] = index >= 2;
			}
			vertices[0].position[0] = center->x - radius;
			vertices[0].position[1] = center->y - radius;
			vertices[1].position[0] = center->x + radius;
			vertices[1].position[1] = center->y - radius;
			vertices[2].position[0] = center->x + radius;
			vertices[2].position[1] = center->y + radius;
			vertices[3].position[0] = center->x - radius;
			vertices[3].position[1] = center->y + radius;
			motion_sensor_draw(_motion_sensor_layout_face, vertices);
			halo_hdr_draw_kind(HALO_HDR_KIND_NONE);
			return;
		}
	}

	if (rasterizer_debug_options.draw_hud_motion_sensor && bss_00465e27)
	{
		rasterizer_set_target(
			global_window_parameters.rasterizer_target,
			FALSE,
			FALSE,
			FALSE,
			TRUE);
	}

	return;
}

/* ---------- private code */

/* stage 0's sampler: only the parts named (_rd_sampler_*_bit), with the
addressing in u and v, the border color, linear filters and the mip filter
given */
static void motion_sensor_sampler(
	unsigned long parts,
	short address,
	unsigned long border,
	short mip)
{
	struct rd_sampler sampler = { RD_SIZE(struct rd_sampler) };

	sampler.address[0] = sampler.address[1] = (uint8_t)address;
	sampler.magnify = sampler.minify = _rd_filter_linear;
	sampler.mip = (uint8_t)mip;
	sampler.border = border;
	rd_set_sampler_parts(0, parts, &sampler);
}

/* four vertices from frame memory as a triangle fan, as immediate mode:
Begin, each vertex's color (register 9) where given, its texture
coordinates (register 4) and its position (register 0), End */
static void motion_sensor_draw(
	short layout_index,
	struct motion_sensor_vertex const *vertices)
{
	static struct rd_vertex_element const elements[NUMBER_OF_MOTION_SENSOR_LAYOUTS][3] =
	{
		{
			{ 9, 0, _rd_vertex_float4, _rd_vertex_element_held_bit, offsetof(struct motion_sensor_vertex, color), 0 },
			{ 4, 0, _rd_vertex_short2, 0, offsetof(struct motion_sensor_vertex, texture_coordinates), 0 },
			{ 0, 0, _rd_vertex_float2, 0, offsetof(struct motion_sensor_vertex, position), 0 },
		},
		{
			{ 9, 0, _rd_vertex_float4, _rd_vertex_element_held_bit, offsetof(struct motion_sensor_vertex, color), 0 },
			{ 4, 0, _rd_vertex_float2, 0, offsetof(struct motion_sensor_vertex, texture_position), 0 },
			{ 0, 0, _rd_vertex_float2, 0, offsetof(struct motion_sensor_vertex, position), 0 },
		},
		{
			{ 4, 0, _rd_vertex_short2, 0, offsetof(struct motion_sensor_vertex, texture_coordinates), 0 },
			{ 0, 0, _rd_vertex_float2, 0, offsetof(struct motion_sensor_vertex, position), 0 },
		},
	};
	static short const element_counts[NUMBER_OF_MOTION_SENSOR_LAYOUTS] = { 3, 3, 2 };
	static rd_layout layouts[NUMBER_OF_MOTION_SENSOR_LAYOUTS];
	struct rd_stream stream;
	uint32_t offset;
	void *memory;

	if (!layouts[layout_index].id)
		layouts[layout_index] = rd_layout_make(elements[layout_index], element_counts[layout_index]);
	memory = rd_frame_alloc(4 * sizeof(*vertices), &offset);
	if (!memory)
	{
		error(_error_silent, "### ERROR motion sensor draw has no frame memory");
		return;
	}
	csmemcpy(memory, vertices, 4 * sizeof(*vertices));
	stream.buffer.id = RD_FRAME_MEMORY;
	stream.offset = offset;
	stream.stride = sizeof(*vertices);
	stream.byte_order = 0;
	stream.pad = 0;
	rd_set_layout(layouts[layout_index]);
	rd_set_streams(&stream, 1);
	rd_draw(_rd_primitive_triangle_fan, 0, 4);
}
