/*
The call trace's driver for rasterizer_xbox_hardware_geometry.c: vertex
buffers with and without vertices, triangle buffers of both types, with
no device, a failed and an empty create, a failed lock and a failed
unlock, and inside a lock operation of the caller's, then each deleted.
*/

#include "cseries.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_geometry.h"

extern struct rasterizer_globals_definition rasterizer_globals;

void trace(char const *format, ...);
long d3d8_log_place(void const *pointer);
void d3d8_log_begin(void);
void d3d8_log_end(void);
extern int d3d8_log_fail_create, d3d8_log_create_null, d3d8_log_fail_lock_at, d3d8_log_lock_count;
extern int d3d8_log_fail_unlock_at, d3d8_log_unlock_count;
extern void *global_d3d_device;

boolean rasterizer_vertex_buffer_new(struct vertex_buffer *vertex_buffer, long vertex_type, long count,
	void const *vertices, long buffer_size);
void rasterizer_vertex_buffer_delete(struct vertex_buffer *vertex_buffer);
boolean rasterizer_triangle_buffer_new(struct triangle_buffer *triangle_buffer, short triangle_type, long count,
	void const *triangles);
void rasterizer_triangle_buffer_delete(struct triangle_buffer *triangle_buffer);

long rasterizer_geometry_get_vertex_size(short type)
{
	return 8 + type * 4;
}

/* (the vertices and triangles, in the Xbox window as tag data is) */
static byte *source;

static void geometry_trace(void)
{
	struct vertex_buffer vertex_buffer;
	struct triangle_buffer triangle_buffer;
	boolean success;
	long type;

	trace("== fail_create %d create_null %d fail_lock_at %d fail_unlock_at %d device %d lock operation %d\n",
		d3d8_log_fail_create, d3d8_log_create_null, d3d8_log_fail_lock_at, d3d8_log_fail_unlock_at,
		global_d3d_device != NULL, rasterizer_globals.current_lock_operation);
	for (type = 0; type < 3; type++)
	{
		d3d8_log_lock_count = 0;
		d3d8_log_unlock_count = 0;
		csmemset(&vertex_buffer, 0xcd, sizeof(vertex_buffer));
		success = rasterizer_vertex_buffer_new(&vertex_buffer, type, 4, source,
			4 * rasterizer_geometry_get_vertex_size((short)type));
		trace("vertex %d: %d lock operation %d type %d count %ld offset %ld base %ld hardware format %ld\n", (int)type,
			success, rasterizer_globals.current_lock_operation,
			vertex_buffer.type, (long)vertex_buffer.count, (long)vertex_buffer.offset,
			d3d8_log_place(xbox_pointer(vertex_buffer.base_address)), d3d8_log_place(xbox_pointer(vertex_buffer.hardware_format)));
		rasterizer_vertex_buffer_delete(&vertex_buffer);
		csmemset(&vertex_buffer, 0, sizeof(vertex_buffer));
		success = rasterizer_vertex_buffer_new(&vertex_buffer, type, 4, NULL, 0);
		trace("vertex %d without vertices: %d hardware format %ld lock operation %d\n", (int)type, success,
			d3d8_log_place(xbox_pointer(vertex_buffer.hardware_format)), rasterizer_globals.current_lock_operation);
	}
	d3d8_log_lock_count = 0;
	csmemset(&vertex_buffer, 0, sizeof(vertex_buffer));
	trace("vertex no count: %d\n", rasterizer_vertex_buffer_new(&vertex_buffer, 1, 0, source, 0));
	for (type = 0; type < 2; type++)
	{
		d3d8_log_lock_count = 0;
		d3d8_log_unlock_count = 0;
		csmemset(&triangle_buffer, 0xcd, sizeof(triangle_buffer));
		success = rasterizer_triangle_buffer_new(&triangle_buffer, (short)type, 5, source + 64);
		trace("triangles %d: %d type %d count %ld base %ld hardware format %ld\n", (int)type, success,
			triangle_buffer.type, (long)triangle_buffer.count, d3d8_log_place(xbox_pointer(triangle_buffer.base_address)),
			d3d8_log_place(xbox_pointer(triangle_buffer.hardware_format)));
		rasterizer_triangle_buffer_delete(&triangle_buffer);
	}
}

int main(void)
{
	void *device;
	int index;

	d3d8_log_begin();
	device = global_d3d_device;
	source = (byte *)global_d3d_device + (1 << 21);
	for (index = 0; index < 256; index++)
		source[index] = (byte)(index * 13);
	geometry_trace();
	d3d8_log_fail_create = 1;
	geometry_trace();
	d3d8_log_fail_create = 0;
	d3d8_log_create_null = 1;
	geometry_trace();
	d3d8_log_create_null = 0;
	d3d8_log_fail_lock_at = 0;
	geometry_trace();
	d3d8_log_fail_lock_at = -1;
	d3d8_log_fail_unlock_at = 0;
	geometry_trace();
	d3d8_log_fail_unlock_at = -1;
	/* inside a lock operation of the caller's */
	rasterizer_globals.current_lock_operation = 3;
	geometry_trace();
	d3d8_log_fail_create = 1;
	geometry_trace();
	d3d8_log_fail_create = 0;
	rasterizer_globals.current_lock_operation = 0;
	global_d3d_device = NULL;
	geometry_trace();
	global_d3d_device = device;
	d3d8_log_end();
	return 0;
}
