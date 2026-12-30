/*
The call trace's driver for rasterizer_xbox_widgets.c: both widget types
begun (the occlusion test with its debug view off and on, z biases of 0 and
-3; sprites with each z buffer flag) and an unknown one; textures set with a
bitmap group and the glow, each found and not; tint factors; the z buffer
on and off; screen sprites with and without a rotation, a scale and a
texture scale, and with no radius; world sprites the same, and behind the
camera; occlusion tests submitted with the tests off, behind the camera,
with no pixels (off the screen), drawn, and with a failed end; their results read with the
tests off, at once, after incomplete reads (the wait), and failed; and the
port's counts read, and failed.
*/

#include "cseries.h"
#include "game/game_globals.h"
#include "math/real_math.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include "halo_perf_log.h"

void trace(char const *format, ...);
void d3d8_log_begin(void);
void d3d8_log_end(void);
extern int d3d8_log_fail_end_at, d3d8_log_incomplete_reads, d3d8_log_fail_read;

struct rasterizer_debug_options rasterizer_debug_options;
struct rasterizer_window_begin_parameters global_window_parameters;
struct pixel_shader_definition pixel_shader;
static struct game_globals_rasterizer_data rasterizer_data;
struct game_globals_rasterizer_data *global_rasterizer_data = &rasterizer_data;

void _rasterizer_widget_begin(short type, word flags);
boolean _rasterizer_widget_set_texture(short stage_index, long bitmap_group_index, short sequence_index);
void _rasterizer_widget_set_tint_factor(real tint_factor);
void _rasterizer_widget_set_zbuffer_enable(boolean zbuffer_enable);
void _rasterizer_widget_draw_sprite2d(real_point2d const *point, real radius, real_vector2d const *scale,
	real_vector2d const *texture_scale, real rotation, unsigned long color);
void _rasterizer_widget_draw_sprite3d(real_point3d const *point, real radius, real_vector2d const *scale,
	real rotation, unsigned long color);
long _rasterizer_widget_submit_occlusion_test(real_point3d const *point, real radius, long index);
long _rasterizer_widget_get_occlusion_test_result(long occlusion_test_index);
#ifndef HALO_CONSOLE_WAITED_VISIBILITY_TESTS
long rasterizer_widget_port_occlusion_test_count(long index, unsigned long *test);
#endif

/* (the file's own widget types) */
enum { widget_sprite = 5, widget_occlusion_test };

static boolean texture_found;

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

boolean rasterizer_set_texture_non_blocking(short stage, short bitmap_type, short bitmap_usage,
	long bitmap_definition_index, short bitmap_sequence_index)
{
	trace("rasterizer_set_texture_non_blocking %d %d %d %ld %d -> %d\n", stage, bitmap_type, bitmap_usage,
		bitmap_definition_index, bitmap_sequence_index, texture_found);
	return texture_found;
}

boolean rasterizer_set_texture_direct_non_blocking(short stage, long bitmap_group_index, short bitmap_index)
{
	trace("rasterizer_set_texture_direct_non_blocking %d %ld %d -> %d\n", stage, bitmap_group_index, bitmap_index,
		texture_found);
	return texture_found;
}

void rasterizer_spin_begin(short profile)
{
	trace("rasterizer_spin_begin %d\n", profile);
}

void rasterizer_spin_end(void)
{
	trace("rasterizer_spin_end\n");
}

void rasterizer_widget_set_tint_factor(real tint_factor)
{
	_rasterizer_widget_set_tint_factor(tint_factor);
}

double halo_cos(double angle)
{
	extern double trace_cos(double);

	return trace_cos(angle);
}

double halo_sin(double angle)
{
	extern double trace_sin(double);

	return trace_sin(angle);
}

real rasterizer_interface_offset_x(void)
{
	return 0.0f;
}

#ifdef HALO_CONSOLE_ANAMORPHIC_SCREEN
real rasterizer_screen_pixel_aspect(void)
{
	return 0.75f;
}
#endif

real_point3d *matrix4x3_transform_point(real_matrix4x3 const *matrix, real_point3d const *point,
	real_point3d *result)
{
	result->x = matrix->forward.i * point->x + matrix->position.x;
	result->y = matrix->left.j * point->y + matrix->position.y;
	result->z = matrix->up.k * point->z + matrix->position.z;
	return result;
}

#ifdef HALO_PERF_LOG
int halo_perf_log_on = 1;
unsigned long halo_perf_counters[NUMBER_OF_HALO_PERF_COUNTERS];

void halo_perf_begin(int phase)
{
	trace("halo_perf_begin %d\n", phase);
}

void halo_perf_end(int phase)
{
	trace("halo_perf_end %d\n", phase);
}
#endif

static void sprites(void)
{
	static real_point2d const point2d = { 320.0f, 240.0f };
	static real_point3d const ahead = { 0.25f, -0.5f, 6.0f }, behind = { 0.25f, -0.5f, -2.0f };
	static real_vector2d const scale = { 1.5f, 0.75f }, texture_scale = { 3.0f, 2.0f };

	trace("== screen sprites\n");
	_rasterizer_widget_draw_sprite2d(&point2d, 0.0f, NULL, NULL, 0.0f, 0x11223344);
	_rasterizer_widget_draw_sprite2d(&point2d, 8.0f, NULL, NULL, 0.0f, 0x11223344);
	_rasterizer_widget_draw_sprite2d(&point2d, 8.0f, &scale, &texture_scale, 0.5f, 0x80ff4020);
	_rasterizer_widget_draw_sprite2d(&point2d, 8.0f, &scale, NULL, -1.25f, 0xffffffff);
	trace("== world sprites\n");
	_rasterizer_widget_draw_sprite3d(&ahead, 0.0f, NULL, 0.0f, 0x11223344);
	_rasterizer_widget_draw_sprite3d(&behind, 1.0f, NULL, 0.0f, 0x11223344);
	_rasterizer_widget_draw_sprite3d(&ahead, 1.0f, NULL, 0.0f, 0x11223344);
	_rasterizer_widget_draw_sprite3d(&ahead, 2.5f, &scale, 30.0f, 0x7f00ff80);
	_rasterizer_widget_draw_sprite3d(&ahead, 0.5f, &scale, -200.0f, 0xff000000);
}

static void occlusion_tests(void)
{
	static real_point3d const ahead = { 0.25f, -0.5f, 6.0f }, behind = { 0.25f, -0.5f, -2.0f },
		far = { 0.0f, 0.0f, 4000.0f }, off_screen = { 1000.0f, 0.0f, 6.0f };
	unsigned long test;
	long count;

	trace("== occlusion tests\n");
	rasterizer_debug_options.lens_flare_occlusion_enabled = FALSE;
	trace("-> %ld\n", _rasterizer_widget_submit_occlusion_test(&ahead, 1.0f, 3));
	trace("-> %ld\n", _rasterizer_widget_get_occlusion_test_result(3));
	rasterizer_debug_options.lens_flare_occlusion_enabled = TRUE;
	trace("-> %ld\n", _rasterizer_widget_submit_occlusion_test(&behind, 1.0f, 3));
	trace("-> %ld\n", _rasterizer_widget_submit_occlusion_test(&off_screen, 1.0f, 4));
	trace("-> %ld\n", _rasterizer_widget_submit_occlusion_test(&far, 0.001f, 4));
	trace("-> %ld\n", _rasterizer_widget_submit_occlusion_test(&ahead, 1.0f, 5));
	trace("-> %ld\n", _rasterizer_widget_submit_occlusion_test(&ahead, 0.25f, 0));
	d3d8_log_fail_end_at = 3;
	trace("-> %ld\n", _rasterizer_widget_submit_occlusion_test(&ahead, 1.0f, 6));
	d3d8_log_fail_end_at = -1;

	trace("== occlusion results\n");
	trace("-> %ld\n", _rasterizer_widget_get_occlusion_test_result(5));
	d3d8_log_incomplete_reads = 3;
	trace("-> %ld\n", _rasterizer_widget_get_occlusion_test_result(0));
	d3d8_log_fail_read = TRUE;
	trace("-> %ld\n", _rasterizer_widget_get_occlusion_test_result(6));
	d3d8_log_incomplete_reads = 1;
	trace("-> %ld\n", _rasterizer_widget_get_occlusion_test_result(6));
	d3d8_log_fail_read = FALSE;
#ifndef HALO_CONSOLE_WAITED_VISIBILITY_TESTS
	trace("== the port's counts\n");
	test = 0;
	count = rasterizer_widget_port_occlusion_test_count(5, &test);
	trace("-> %ld test %lu\n", count, test);
	d3d8_log_incomplete_reads = 1;
	count = rasterizer_widget_port_occlusion_test_count(7, &test);
	trace("-> %ld test %lu\n", count, test);
	d3d8_log_fail_read = TRUE;
	count = rasterizer_widget_port_occlusion_test_count(8, &test);
	trace("-> %ld test %lu\n", count, test);
	d3d8_log_fail_read = FALSE;
#else
	(void)test;
	(void)count;
#endif
}

int main(void)
{
	int pass, flags;

	d3d8_log_begin();
	global_window_parameters.camera.viewport_bounds.x0 = 0;
	global_window_parameters.camera.viewport_bounds.y0 = 0;
	global_window_parameters.camera.viewport_bounds.x1 = 640;
	global_window_parameters.camera.viewport_bounds.y1 = 480;
	global_window_parameters.frustum.world_to_view.scale = 1.0f;
	global_window_parameters.frustum.world_to_view.forward.i = 1.0f;
	global_window_parameters.frustum.world_to_view.left.j = 1.0f;
	global_window_parameters.frustum.world_to_view.up.k = 1.0f;
	global_window_parameters.frustum.projection_matrix[0][0] = 1.5f;
	global_window_parameters.frustum.projection_matrix[1][1] = 2.0f;
	global_window_parameters.frustum.projection_matrix[2][2] = 1.0f;
	global_window_parameters.frustum.projection_matrix[3][2] = -0.125f;
	global_window_parameters.frustum.projection_matrix[2][3] = 1.0f;
	rasterizer_data.glow.index = 42;

	for (pass = 0; pass < 2; pass++)
	{
		rasterizer_debug_options.lens_flare_occlusion_debug = (boolean)pass;
		rasterizer_debug_options.zbias = pass ? -3 : 0;
		trace("== occlusion test begun, debug view %d, z bias %ld\n", pass, (long)rasterizer_debug_options.zbias);
		_rasterizer_widget_begin(widget_occlusion_test, 0);
	}
	for (flags = 0; flags < 4; flags++)
	{
		trace("== sprites begun, flags %d\n", flags);
		_rasterizer_widget_begin(widget_sprite, (word)flags);
	}
	trace("== an unknown widget type\n");
	_rasterizer_widget_begin(0, 0);

	trace("== textures\n");
	for (pass = 0; pass < 2; pass++)
	{
		texture_found = (boolean)pass;
		trace("-> %d\n", _rasterizer_widget_set_texture(0, 17, 2));
		trace("-> %d\n", _rasterizer_widget_set_texture(1, NONE, 3));
	}

	trace("== tint and z buffer\n");
	_rasterizer_widget_set_tint_factor(1.0f);
	_rasterizer_widget_set_tint_factor(0.375f);
	_rasterizer_widget_set_tint_factor(-0.0f);
	_rasterizer_widget_set_zbuffer_enable(TRUE);
	_rasterizer_widget_set_zbuffer_enable(FALSE);

	sprites();
	occlusion_tests();
	d3d8_log_end();
	return 0;
}
