/*
RASTERIZER_XBOX_DEBUG.C
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/errors.h"
#include "bitmaps/bitmap_color_conversion.h"
#include "interface/hud_draw.h"
#include "real_math.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/render_device_d3d8.h"

#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

/* a debug vertex in frame memory: its color (where it isn't given, the
one held from the vertex before, as immediate mode's registers hold: the
given byte says which; render_device.h, 1.6), then its position */
struct debug_vertex
{
	real color[4];
	byte color_given;
	byte pad[3];
	real position[4];
};

struct debug_screenspace_vertex
{
	short position[2];
	uint32_t color;
	byte color_given;
	byte pad[3];
};

/* ---------- prototypes */

static void debug_vertex_set(
	struct debug_vertex *vertex,
	struct debug_vertex const *previous,
	real_rgb_color const *color,
	real_point3d const *point);
static void debug_draw(
	short primitive,
	short vertex_count,
	struct debug_vertex const *vertices);
static void debug_draw_screenspace(
	short primitive,
	short vertex_count,
	point2d const *points,
	pixel32 const *colors,
	short color_count);

/* ---------- globals */

/* ---------- public code */

void rasterizer_debug_drawing_begin(
	boolean opaque)
{
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_debug.c",
		19,
		global_d3d_device);

	if (rasterizer_debug_options.draw_debug_geometry)
	{
		rasterizer_set_vertex_shader_permutation(0, 9, 0);
		rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_none, 0);
		rd_set_depth_parts(_rd_depth_compare_bit, 0, 0, _rd_compare_less_equal);
		rd_set_depth_parts(_rd_depth_test_bit, TRUE, 0, 0);
		rd_set_z_bias(rasterizer_debug_options.zbias);

		csmemset(&pixel_shader, 0, sizeof(pixel_shader));
		pixel_shader.texture_modes = 0;
		pixel_shader.combiner_count = 1;
		pixel_shader.final_combiner_inputs_abcd = 4;

		if (opaque)
		{
			rd_set_blend_parts(_rd_blend_enable_bit, FALSE, 0, 0, 0);
			rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
			rd_set_depth_parts(_rd_depth_write_bit, 0, TRUE, 0);
			rasterizer_set_pixel_shader(&pixel_shader);
		}
		else
		{
			rd_set_blend_parts(_rd_blend_enable_bit, TRUE, 0, 0, 0);
			rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
			rd_set_blend_parts(_rd_blend_source_bit | _rd_blend_destination_bit | _rd_blend_operation_bit, 0,
				_rd_blend_source_alpha, _rd_blend_inverse_source_alpha, _rd_blend_add);
			rd_set_depth_parts(_rd_depth_write_bit, 0, FALSE, 0);
			pixel_shader.final_combiner_inputs_efg = 0x1400;
			rasterizer_set_pixel_shader(&pixel_shader);
		}
	}

	return;
}

void rasterizer_debug_drawing_end(
	void)
{
	return;
}

void _rasterizer_debug_immediate_begin(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_debug.c",
		81,
		global_d3d_device);

	rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_none, 0);
	rd_set_blend_parts(_rd_blend_enable_bit, FALSE, 0, 0, 0);
	rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
	rd_set_depth_parts(_rd_depth_compare_bit, 0, 0, _rd_compare_less_equal);
	rd_set_depth_parts(_rd_depth_test_bit | _rd_depth_write_bit, TRUE, TRUE, 0);
	rd_set_z_bias(rasterizer_debug_options.zbias);

	rasterizer_set_vertex_shader_permutation(0, 9, 0);

	csmemset(&pixel_shader, 0, sizeof(pixel_shader));
	pixel_shader.texture_modes = 0;
	pixel_shader.combiner_count = 1;
	pixel_shader.final_combiner_inputs_abcd = 4;
	rasterizer_set_pixel_shader(&pixel_shader);

	return;
}

void _rasterizer_debug_immediate_end(
	void)
{
	return;
}

void _rasterizer_debug_immediate_line(
	real_point3d const *p0,
	real_point3d const *p1,
	real_rgb_color const *color0,
	real_rgb_color const *color1)
{
	struct debug_vertex vertices[2];

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_debug.c",
		116,
		p0 && p1 && color0);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_debug.c",
		117,
		global_d3d_device);

	debug_vertex_set(&vertices[0], NULL, color0, p0);
	debug_vertex_set(&vertices[1], &vertices[0], color1, p1);
	debug_draw(_rd_primitive_lines, 2, vertices);

	return;
}

void _rasterizer_debug_immediate_triangle(
	real_point3d const *p0,
	real_point3d const *p1,
	real_point3d const *p2,
	real_rgb_color const *color0,
	real_rgb_color const *color1,
	real_rgb_color const *color2)
{
	struct debug_vertex vertices[3];

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_debug.c",
		139,
		p0 && p1 && p2 && color0);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_debug.c",
		140,
		global_d3d_device);

	debug_vertex_set(&vertices[0], NULL, color0, p0);
	debug_vertex_set(&vertices[1], &vertices[0], color1, p1);
	debug_vertex_set(&vertices[2], &vertices[1], color2, p2);
	debug_draw(_rd_primitive_triangles, 3, vertices);

	return;
}

void _rasterizer_debug_immediate_begin_screenspace(
	void)
{
	real vertex_constants[5][4];
	short window_height;
	short window_width;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_debug.c",
		167,
		global_d3d_device);

	rd_set_cull_parts(_rd_cull_mode_bit, _rd_cull_none, 0);
	rd_set_blend_parts(_rd_blend_enable_bit, FALSE, 0, 0, 0);
	rd_set_alpha_test_parts(_rd_alpha_test_enable_bit, FALSE, 0, 0);
	rd_set_depth_parts(_rd_depth_test_bit, FALSE, 0, 0);
	rd_set_depth_bias_amounts(0.0f, 0.0f);

	rasterizer_set_vertex_shader_permutation(4, 8, 0);

	window_width = global_window_parameters.camera.viewport_bounds.x1 -
		global_window_parameters.camera.viewport_bounds.x0;
	window_height = global_window_parameters.camera.viewport_bounds.y1 -
		global_window_parameters.camera.viewport_bounds.y0;

	vertex_constants[0][0] = 2.0f / window_width;
	vertex_constants[0][1] = 0.0f;
	vertex_constants[0][2] = 0.0f;
	vertex_constants[0][3] = -1.0f - 1.0f / window_width;
#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
	/* (the menus' columns centered: rasterizer_interface_begin) */
	vertex_constants[0][3] += 2.0f * rasterizer_interface_offset_x() / window_width;
#endif
	vertex_constants[1][0] = 0.0f;
	vertex_constants[1][1] = -2.0f / window_height;
	vertex_constants[1][2] = 0.0f;
	vertex_constants[1][3] = 1.0f / window_height + 1.0f;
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
	pixel_shader.texture_modes = 0;
	pixel_shader.combiner_count = 1;
	pixel_shader.final_combiner_inputs_abcd = 4;
	rasterizer_set_pixel_shader(&pixel_shader);

	return;
}

void _rasterizer_debug_immediate_end_screenspace(
	void)
{
	return;
}

void _rasterizer_debug_immediate_line_screenspace(
	point2d const *p0,
	point2d const *p1,
	real_rgb_color const *color0,
	real_rgb_color const *color1)
{
	pixel32 pixel0;
	pixel32 pixel1 = 0;
	pixel32 colors[2];
	point2d points[2];

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_debug.c",
		221,
		p0 && p1 && color0);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_debug.c",
		222,
		global_d3d_device);

	pixel0 = real_rgb_color_to_pixel32(color0);
	if (color1)
		pixel1 = real_rgb_color_to_pixel32(color1);

	points[0] = *p0;
	points[1] = *p1;
	colors[0] = pixel0;
	colors[1] = pixel1;
	debug_draw_screenspace(_rd_primitive_line_strip, 2, points, colors, color1 ? 2 : 1);

	return;
}

void _rasterizer_debug_immediate_linestrip_screenspace(
	point2d const *points,
	short point_count,
	real_rgb_color const *color)
{
	pixel32 pixel;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_debug.c",
		249,
		points && color && point_count>1);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_debug.c",
		250,
		global_d3d_device);

	pixel = real_rgb_color_to_pixel32(color);

	/* (a failed call no longer logs here: rd_draw's are the backend's) */
	debug_draw_screenspace(_rd_primitive_line_strip, point_count, points, &pixel, 1);

	return;
}

/* ---------- private code */

/* a vertex: its color, if given, or the color held from the vertex before
(the first vertex always gives one), and its position, each with w 1 */
static void debug_vertex_set(
	struct debug_vertex *vertex,
	struct debug_vertex const *previous,
	real_rgb_color const *color,
	real_point3d const *point)
{
	csmemset(vertex, 0, sizeof(*vertex));
	if (color)
	{
		vertex->color[0] = color->red;
		vertex->color[1] = color->green;
		vertex->color[2] = color->blue;
		vertex->color[3] = 1.0f;
		vertex->color_given = TRUE;
	}
	else if (previous)
	{
		csmemcpy(vertex->color, previous->color, sizeof(vertex->color));
	}
	vertex->position[0] = point->x;
	vertex->position[1] = point->y;
	vertex->position[2] = point->z;
	vertex->position[3] = 1.0f;
}

/* the vertices from frame memory, as immediate mode: Begin, each given
color (register 9) and position (register 0), End */
static void debug_draw(
	short primitive,
	short vertex_count,
	struct debug_vertex const *vertices)
{
	static struct rd_vertex_element const elements[2] =
	{
		{ 9, 0, _rd_vertex_float4, _rd_vertex_element_held_bit, offsetof(struct debug_vertex, color), 0 },
		{ 0, 0, _rd_vertex_float4, 0, offsetof(struct debug_vertex, position), 0 },
	};
	static rd_layout layout;
	struct rd_stream stream;
	uint32_t offset;
	void *memory;

	if (!layout.id)
		layout = rd_layout_make(elements, 2);
	memory = rd_frame_alloc(vertex_count * sizeof(*vertices), &offset);
	if (!memory)
	{
		error(_error_silent, "### ERROR debug draw has no frame memory");
		return;
	}
	csmemcpy(memory, vertices, vertex_count * sizeof(*vertices));
	stream.buffer.id = RD_FRAME_MEMORY;
	stream.offset = offset;
	stream.stride = sizeof(*vertices);
	stream.byte_order = 0;
	stream.pad = 0;
	rd_set_layout(layout);
	rd_set_streams(&stream, 1);
	rd_draw(primitive, 0, vertex_count);
}

/* screen-space points, the first color_count of them (at least one) giving
their colors and the rest holding the last, as immediate mode: Begin, the
color (register 9) where given, each position (register 0), End */
static void debug_draw_screenspace(
	short primitive,
	short vertex_count,
	point2d const *points,
	pixel32 const *colors,
	short color_count)
{
	static struct rd_vertex_element const elements[2] =
	{
		{ 9, 0, _rd_vertex_color, _rd_vertex_element_held_bit,
			offsetof(struct debug_screenspace_vertex, color), 0 },
		{ 0, 0, _rd_vertex_short2, 0, offsetof(struct debug_screenspace_vertex, position), 0 },
	};
	static rd_layout layout;
	struct debug_screenspace_vertex *vertices;
	struct rd_stream stream;
	uint32_t offset;
	short index;

	if (!layout.id)
		layout = rd_layout_make(elements, 2);
	vertices = rd_frame_alloc(vertex_count * sizeof(*vertices), &offset);
	if (!vertices)
	{
		error(_error_silent, "### ERROR debug draw has no frame memory");
		return;
	}
	csmemset(vertices, 0, vertex_count * sizeof(*vertices));
	for (index = 0; index < vertex_count; index++)
	{
		vertices[index].position[0] = points[index].x;
		vertices[index].position[1] = points[index].y;
	}
	for (index = 0; index < vertex_count; index++)
	{
		vertices[index].color = colors[index < color_count ? index : color_count - 1];
		vertices[index].color_given = index < color_count;
	}
	stream.buffer.id = RD_FRAME_MEMORY;
	stream.offset = offset;
	stream.stride = sizeof(*vertices);
	stream.byte_order = 0;
	stream.pad = 0;
	rd_set_layout(layout);
	rd_set_streams(&stream, 1);
	rd_draw(primitive, 0, vertex_count);
}

