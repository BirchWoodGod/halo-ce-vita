/*
The call trace's driver for rasterizer_xbox_debug.c: debug drawing begun
opaque and not (and off), with z biases of 0 and 3; world-space lines and
triangles with every second and third color given or held; screen-space
lines with the second color given or held, and line strips of 2, 5 and 511
points.
*/

#include "cseries.h"
#include "bitmaps/bitmap_color_conversion.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"

void trace(char const *format, ...);
void d3d8_log_begin(void);
void d3d8_log_end(void);

struct rasterizer_debug_options rasterizer_debug_options;
struct rasterizer_window_begin_parameters global_window_parameters;
struct pixel_shader_definition pixel_shader;

void rasterizer_debug_drawing_begin(boolean opaque);
void _rasterizer_debug_immediate_begin(void);
void _rasterizer_debug_immediate_line(real_point3d const *p0, real_point3d const *p1, real_rgb_color const *color0,
	real_rgb_color const *color1);
void _rasterizer_debug_immediate_triangle(real_point3d const *p0, real_point3d const *p1, real_point3d const *p2,
	real_rgb_color const *color0, real_rgb_color const *color1, real_rgb_color const *color2);
void _rasterizer_debug_immediate_begin_screenspace(void);
void _rasterizer_debug_immediate_line_screenspace(point2d const *p0, point2d const *p1, real_rgb_color const *color0,
	real_rgb_color const *color1);
void _rasterizer_debug_immediate_linestrip_screenspace(point2d const *points, short point_count,
	real_rgb_color const *color);

void rasterizer_set_vertex_shader_permutation(short vertex_shader_index, short vertex_type, short permutation_index)
{
	trace("rasterizer_set_vertex_shader_permutation %d %d %d\n", vertex_shader_index, vertex_type, permutation_index);
}

void rasterizer_set_pixel_shader(struct pixel_shader_definition const *definition)
{
	unsigned int const *words = (unsigned int const *)definition;
	unsigned int index;

	trace("rasterizer_set_pixel_shader");
	for (index = 0; index < sizeof(*definition) / 4; index++)
		trace(" %x", words[index]);
	trace("\n");
}

pixel32 real_rgb_color_to_pixel32(real_rgb_color const *color)
{
	return 0xff000000u | ((pixel32)(color->red * 255.0f) << 16) | ((pixel32)(color->green * 255.0f) << 8) |
		(pixel32)(color->blue * 255.0f);
}

real rasterizer_interface_offset_x(void)
{
	return 0.0f;
}

int main(void)
{
	static real_rgb_color const colors[3] = { { 1.0f, 0.5f, 0.25f }, { 0.0f, 1.0f, 0.75f }, { 0.125f, 0.0f, 1.0f } };
	static real_point3d const points[3] = { { 1.0f, 2.0f, 3.0f }, { -4.0f, 5.5f, 6.0f }, { 7.0f, -8.0f, 9.25f } };
	static point2d strip[511];
	point2d p0 = { 10, 20 }, p1 = { 300, -40 };
	int pass, mask, index;

	d3d8_log_begin();
	for (index = 0; index < 511; index++)
	{
		strip[index].x = (short)(index * 3 - 700);
		strip[index].y = (short)(index * 7 % 480);
	}
	global_window_parameters.camera.viewport_bounds.x0 = 0;
	global_window_parameters.camera.viewport_bounds.y0 = 0;
	global_window_parameters.camera.viewport_bounds.x1 = 640;
	global_window_parameters.camera.viewport_bounds.y1 = 480;
	for (pass = 0; pass < 2; pass++)
	{
		rasterizer_debug_options.zbias = pass ? 3 : 0;
		rasterizer_debug_options.draw_debug_geometry = TRUE;
		trace("== drawing begin, z bias %ld\n", (long)rasterizer_debug_options.zbias);
		rasterizer_debug_drawing_begin(TRUE);
		rasterizer_debug_drawing_begin(FALSE);
		rasterizer_debug_options.draw_debug_geometry = FALSE;
		rasterizer_debug_drawing_begin(TRUE);
		trace("== immediate\n");
		_rasterizer_debug_immediate_begin();
		_rasterizer_debug_immediate_line(&points[0], &points[1], &colors[0], NULL);
		_rasterizer_debug_immediate_line(&points[0], &points[1], &colors[0], &colors[1]);
		_rasterizer_debug_immediate_line(&points[1], &points[2], &colors[2], &colors[2]);
		for (mask = 0; mask < 4; mask++)
		{
			_rasterizer_debug_immediate_triangle(&points[0], &points[1], &points[2], &colors[0],
				mask & 1 ? &colors[1] : NULL, mask & 2 ? &colors[2] : NULL);
		}
		trace("== screen space\n");
		_rasterizer_debug_immediate_begin_screenspace();
		_rasterizer_debug_immediate_line_screenspace(&p0, &p1, &colors[0], NULL);
		_rasterizer_debug_immediate_line_screenspace(&p0, &p1, &colors[0], &colors[2]);
		_rasterizer_debug_immediate_linestrip_screenspace(strip, 2, &colors[1]);
		_rasterizer_debug_immediate_linestrip_screenspace(strip + 7, 5, &colors[2]);
		_rasterizer_debug_immediate_linestrip_screenspace(strip, 511, &colors[0]);
	}
	d3d8_log_end();
	return 0;
}
