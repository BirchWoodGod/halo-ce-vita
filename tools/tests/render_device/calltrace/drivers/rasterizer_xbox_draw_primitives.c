/*
The call trace's driver for rasterizer_xbox_draw_primitives.c, the dynamic
rings: made with each of their makes failing in turn (the triangles', the
first vertex group's, the spare unlit one's) and then all made; two frames
(and a split screen's second window) of triangles and vertices asked for,
too many of each, locked (the frame's first lock and the ones after it, a
lock failing, with no lock operation, with none) and unlocked; and every
draw: dynamic vertices as lines, triangles, quads and a strip, past the
most a draw takes; dynamic and static triangles with dynamic and static
vertices (from a ring's middle, a static strip, two static streams, the spare unlit ring on an
odd frame, an environment with its lightmap, each vertex type's
layout, the uncompressed environment and model, which have none), with too
many triangles, a vertex type past the tables, and none; and the rings
disposed. Each draw names its vertex type (d3d8_log_draw_type) for the
layout check, outside the trace.
*/

#include "cseries.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/render_device_d3d8.h"

void trace(char const *format, ...);
void d3d8_log_begin(void);
void d3d8_log_end(void);
extern int d3d8_log_fail_lock_at, d3d8_log_lock_count, d3d8_log_fail_create, d3d8_log_create_null;
extern int d3d8_log_fail_create_at, d3d8_log_create_count, d3d8_log_draw_type;

/* the vertex type the draw after it draws (the layout check's) */
#define AS(type, draw) (d3d8_log_draw_type = (type), (draw))
/* an environment with its lightmap in a second stream */
#define ENVIRONMENT_LIGHTMAP NUMBER_OF_RASTERIZER_VERTEX_TYPES

struct rasterizer_debug_options rasterizer_debug_options;
struct rasterizer_window_begin_parameters global_window_parameters;
struct rasterizer_frame_statistics_globals rasterizer_frame_statistics;
int halo_perf_log_on;
unsigned long halo_perf_counters[64];

static short window_count = 1;

boolean rasterizer_dynamic_geometry_initialize(void);
void rasterizer_dynamic_geometry_begin(void);
void rasterizer_dynamic_geometry_dispose(void);
long _rasterizer_dynamic_triangles_new(long count);
short *_rasterizer_dynamic_triangles_lock(long index);
void _rasterizer_dynamic_triangles_unlock(long index);
long _rasterizer_dynamic_vertices_new(short type, long count);
void *_rasterizer_dynamic_vertices_lock(long index);
void _rasterizer_dynamic_vertices_unlock(long index);
void rasterizer_draw_dynamic_vertices(long first_primitive_index, long primitive_count, long dynamic_vertex_buffer_index,
	short vertices_per_primitive);
void rasterizer_draw_dynamic_triangles_static_vertices2(long dynamic_triangle_buffer_index, long first_triangle_index,
	long triangle_count, struct vertex_buffer const *vertex_buffer0, struct vertex_buffer const *vertex_buffer1);
void rasterizer_draw(struct triangle_buffer const *triangle_buffer, long dynamic_triangle_buffer_index,
	long first_triangle_index, long triangle_count, struct vertex_buffer const *vertex_buffer,
	long dynamic_vertex_buffer_index);

short main_get_window_count(void)
{
	return window_count;
}

/* rasterizer_geometry.c's sizes (the layout check reads them from there and
compares each stride) */
long rasterizer_geometry_get_vertex_size(short type)
{
	static short const sizes[NUMBER_OF_RASTERIZER_VERTEX_TYPES] = { 56, 32, 20, 8, 68, 32, 24, 36, 20, 16, 16, 8 };

	return type >= 0 && type < NUMBER_OF_RASTERIZER_VERTEX_TYPES ? sizes[type] : 12 + 4 * type;
}

/* a static buffer as rasterizer_xbox_hardware_geometry.c makes one: its
handle the hardware format */
static void static_vertices(struct vertex_buffer *buffer, short type, long count)
{
	rd_buffer made = rd_buffer_make(_rd_buffer_static, _rd_buffer_vertices, (uint32_t)(count * 16), NULL);

	csmemset(buffer, 0, sizeof(*buffer));
	buffer->type = type;
	buffer->count = count;
#ifdef HALO_64BIT
	buffer->hardware_format = made.id;
#else
	buffer->hardware_format = (void *)(uintptr_t)made.id;
#endif
}

static void static_triangles(struct triangle_buffer *buffer, short type, long count)
{
	rd_buffer made = rd_buffer_make(_rd_buffer_static, _rd_buffer_indices16, (uint32_t)(count * 6 + 16), NULL);

	csmemset(buffer, 0, sizeof(*buffer));
	buffer->type = type;
	buffer->count = count;
#ifdef HALO_64BIT
	buffer->hardware_format = made.id;
#else
	buffer->hardware_format = (void *)(uintptr_t)made.id;
#endif
}

static void triangles(long index, char const *what)
{
	short *locked = _rasterizer_dynamic_triangles_lock(index);

	trace("triangles %ld (%s) locked %d\n", index, what, locked != NULL);
	_rasterizer_dynamic_triangles_unlock(index);
}

static void vertices(long index, char const *what)
{
	void *locked = _rasterizer_dynamic_vertices_lock(index);

	trace("vertices %ld (%s) locked %d\n", index, what, locked != NULL);
	_rasterizer_dynamic_vertices_unlock(index);
}

int main(void)
{
	struct vertex_buffer static_vertex_buffers[9];
	struct triangle_buffer static_triangle_buffers[2];
	long triangle_indices[4], vertex_indices[6];
	short window;

	d3d8_log_begin();

	trace("== the triangles' ring failing\n");
	d3d8_log_fail_create = 1;
	trace("initialize %d\n", rasterizer_dynamic_geometry_initialize());
	d3d8_log_fail_create = 0;
	rasterizer_dynamic_geometry_dispose();
	trace("== the triangles' ring made as none\n");
	d3d8_log_create_null = 1;
	trace("initialize %d\n", rasterizer_dynamic_geometry_initialize());
	d3d8_log_create_null = 0;
	rasterizer_dynamic_geometry_dispose();
	trace("== the first vertex ring failing\n");
	d3d8_log_fail_create_at = d3d8_log_create_count + 1;
	trace("initialize %d\n", rasterizer_dynamic_geometry_initialize());
	rasterizer_dynamic_geometry_dispose();
	trace("== the spare unlit ring failing\n");
	d3d8_log_fail_create_at = d3d8_log_create_count + 4;
	trace("initialize %d\n", rasterizer_dynamic_geometry_initialize());
	rasterizer_dynamic_geometry_dispose();
	d3d8_log_fail_create_at = -1;
	trace("== the rings made\n");
	trace("initialize %d\n", rasterizer_dynamic_geometry_initialize());

	static_vertices(&static_vertex_buffers[0], _rasterizer_vertex_type_environment_compressed, 300);
	static_vertices(&static_vertex_buffers[1], _rasterizer_vertex_type_model_compressed, 300);
	static_vertices(&static_vertex_buffers[2], 40, 10);
	static_vertices(&static_vertex_buffers[3], _rasterizer_vertex_type_environment_lightmap_compressed, 300);
	static_vertices(&static_vertex_buffers[4], _rasterizer_vertex_type_dynamic_screen, 40);
	static_vertices(&static_vertex_buffers[5], _rasterizer_vertex_type_decal, 40);
	static_vertices(&static_vertex_buffers[6], _rasterizer_vertex_type_detail_object, 40);
	static_vertices(&static_vertex_buffers[7], _rasterizer_vertex_type_environment_uncompressed, 40);
	static_vertices(&static_vertex_buffers[8], _rasterizer_vertex_type_model_uncompressed, 40);
	static_triangles(&static_triangle_buffers[0], _triangle_buffer_type_triangles, 12000);
	static_triangles(&static_triangle_buffers[1], _triangle_buffer_type_precompiled_strip, 50);

	for (window = 0; window < 3; window++)
	{
		trace("== frame %d\n", window);
		rasterizer_debug_options.splitscreen_VB_optimization_enabled = window == 2;
		window_count = window == 2 ? 2 : 1;
		global_window_parameters.window_index = window == 2 ? 1 : 0;
		rasterizer_globals.fps_accumulation_frame_index = window;
		rasterizer_dynamic_geometry_begin();

		trace("triangles new %ld\n", _rasterizer_dynamic_triangles_new(0));
		trace("triangles new %ld\n", _rasterizer_dynamic_triangles_new(1 << 30));
		triangle_indices[0] = _rasterizer_dynamic_triangles_new(20);
		triangle_indices[1] = _rasterizer_dynamic_triangles_new(10500);
		triangle_indices[2] = _rasterizer_dynamic_triangles_new(7);
		trace("triangles new %ld %ld %ld\n", triangle_indices[0], triangle_indices[1], triangle_indices[2]);
		triangles(triangle_indices[0], "the frame's first");
		triangles(triangle_indices[1], "after it");
		d3d8_log_fail_lock_at = d3d8_log_lock_count;
		triangles(triangle_indices[2], "its lock failing");
		d3d8_log_fail_lock_at = -1;
		triangles(NONE, "none");

		trace("vertices new %ld\n", _rasterizer_dynamic_vertices_new(_rasterizer_vertex_type_dynamic_unlit, 0));
		trace("vertices new %ld\n", _rasterizer_dynamic_vertices_new(_rasterizer_vertex_type_debug, 1 << 30));
		vertex_indices[0] = _rasterizer_dynamic_vertices_new(_rasterizer_vertex_type_dynamic_unlit, 400);
		vertex_indices[1] = _rasterizer_dynamic_vertices_new(_rasterizer_vertex_type_dynamic_unlit, 12);
		vertex_indices[2] = _rasterizer_dynamic_vertices_new(_rasterizer_vertex_type_debug, 24000);
		vertex_indices[3] = _rasterizer_dynamic_vertices_new(_rasterizer_vertex_type_model_compressed, 40);
		trace("vertices new %ld %ld %ld %ld\n", vertex_indices[0], vertex_indices[1], vertex_indices[2],
			vertex_indices[3]);
		trace("vertex type %d\n", _rasterizer_dynamic_vertices_get_type(vertex_indices[3]));
		rasterizer_globals.current_lock_operation = 7;
		vertices(vertex_indices[0], "the frame's first");
		vertices(vertex_indices[1], "after it");
		vertices(vertex_indices[2], "another ring's first");
		rasterizer_globals.current_lock_operation = 0;
		vertices(vertex_indices[3], "no lock operation");
		rasterizer_globals.current_lock_operation = 7;
		d3d8_log_fail_lock_at = d3d8_log_lock_count;
		vertices(vertex_indices[1], "its lock failing");
		d3d8_log_fail_lock_at = -1;
		vertices(NONE, "none");
		rasterizer_globals.current_lock_operation = 0;

		trace("== draws, frame %d\n", window);
		AS(_rasterizer_vertex_type_dynamic_unlit, rasterizer_draw_dynamic_vertices(0, 200, vertex_indices[0], 2));
		AS(_rasterizer_vertex_type_dynamic_unlit, rasterizer_draw_dynamic_vertices(1, 3, vertex_indices[1], 3));
		AS(_rasterizer_vertex_type_dynamic_unlit, rasterizer_draw_dynamic_vertices(5, 100, vertex_indices[0], 4));
		AS(_rasterizer_vertex_type_dynamic_unlit, rasterizer_draw_dynamic_vertices(0, 1, vertex_indices[1], 6));
		AS(_rasterizer_vertex_type_debug, rasterizer_draw_dynamic_vertices(0, 12000, vertex_indices[2], 2));
		AS(NONE, rasterizer_draw_dynamic_vertices(0, 5, NONE, 3));
		AS(_rasterizer_vertex_type_dynamic_unlit, rasterizer_draw(NULL, triangle_indices[0], 2, 18, NULL, vertex_indices[0]));
		AS(_rasterizer_vertex_type_debug, rasterizer_draw(NULL, triangle_indices[1], 0, 10500, NULL, vertex_indices[2]));
		AS(_rasterizer_vertex_type_dynamic_unlit, rasterizer_draw(NULL, triangle_indices[2], 0, 7, NULL, vertex_indices[1]));
		AS(_rasterizer_vertex_type_dynamic_unlit, rasterizer_draw(&static_triangle_buffers[1], NONE, 0, 9, NULL, vertex_indices[1]));
		AS(_rasterizer_vertex_type_environment_compressed, rasterizer_draw(NULL, triangle_indices[0], 0, 20, &static_vertex_buffers[0], NONE));
		AS(_rasterizer_vertex_type_model_compressed, rasterizer_draw(NULL, triangle_indices[0], 5, 40, &static_vertex_buffers[1], NONE));
		AS(40, rasterizer_draw(NULL, triangle_indices[0], 0, 4, &static_vertex_buffers[2], NONE));
		AS(_rasterizer_vertex_type_environment_compressed, rasterizer_draw(NULL, triangle_indices[1], 0, 10500, &static_vertex_buffers[0], NONE));
		AS(_rasterizer_vertex_type_model_compressed, rasterizer_draw(&static_triangle_buffers[0], NONE, 0, 11000, NULL, vertex_indices[3]));
		AS(_rasterizer_vertex_type_dynamic_unlit, rasterizer_draw(&static_triangle_buffers[1], NONE, 0, 60, NULL, vertex_indices[0]));
		AS(_rasterizer_vertex_type_model_compressed, rasterizer_draw(&static_triangle_buffers[0], NONE, 0, 10001, &static_vertex_buffers[1], NONE));
		AS(_rasterizer_vertex_type_environment_compressed, rasterizer_draw(&static_triangle_buffers[1], NONE, 0, 40, &static_vertex_buffers[0], NONE));
		AS(40, rasterizer_draw(&static_triangle_buffers[1], NONE, 0, 4, &static_vertex_buffers[2], NONE));
		AS(_rasterizer_vertex_type_environment_compressed, rasterizer_draw_dynamic_triangles_static_vertices2(triangle_indices[0], 1, 12, &static_vertex_buffers[0],
			&static_vertex_buffers[1]));
		AS(_rasterizer_vertex_type_model_compressed, rasterizer_draw_dynamic_triangles_static_vertices2(triangle_indices[1], 0, 10500, &static_vertex_buffers[1],
			&static_vertex_buffers[0]));
		AS(_rasterizer_vertex_type_environment_compressed, rasterizer_draw_dynamic_triangles_static_vertices2(triangle_indices[0], 0, 4, &static_vertex_buffers[0],
			&static_vertex_buffers[2]));
		AS(_rasterizer_vertex_type_environment_compressed, rasterizer_draw_dynamic_triangles_static_vertices2(NONE, 0, 4, &static_vertex_buffers[0],
			&static_vertex_buffers[1]));
		/* (an environment with its lightmap: the two-stream layout; and each
		other vertex type's, the uncompressed ones with none) */
		AS(ENVIRONMENT_LIGHTMAP, rasterizer_draw_dynamic_triangles_static_vertices2(triangle_indices[0], 0, 6,
			&static_vertex_buffers[0], &static_vertex_buffers[3]));
		AS(_rasterizer_vertex_type_dynamic_screen, rasterizer_draw(NULL, triangle_indices[0], 0, 3, &static_vertex_buffers[4], NONE));
		AS(_rasterizer_vertex_type_decal, rasterizer_draw(&static_triangle_buffers[0], NONE, 0, 5, &static_vertex_buffers[5], NONE));
		AS(_rasterizer_vertex_type_detail_object, rasterizer_draw(&static_triangle_buffers[1], NONE, 0, 7, &static_vertex_buffers[6], NONE));
		AS(_rasterizer_vertex_type_environment_lightmap_compressed, rasterizer_draw(NULL, triangle_indices[0], 0, 2, &static_vertex_buffers[3], NONE));
		AS(_rasterizer_vertex_type_environment_uncompressed, rasterizer_draw(NULL, triangle_indices[0], 0, 2, &static_vertex_buffers[7], NONE));
		AS(_rasterizer_vertex_type_model_uncompressed, rasterizer_draw(&static_triangle_buffers[0], NONE, 0, 3, &static_vertex_buffers[8], NONE));
		d3d8_log_draw_type = -1;
	}

	trace("== dispose\n");
	rasterizer_dynamic_geometry_dispose();
	d3d8_log_end();
	return 0;
}
