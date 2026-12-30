/*
RASTERIZER_XBOX_HARDWARE_GEOMETRY.C

symbols in this file:
00158410 0020:
	_IDirect3DDevice8_CreateVertexBuffer@24 (0000)
00158430 0020:
	_IDirect3DDevice8_CreateIndexBuffer@24 (0000)
00158450 0010:
	_code_00158450@8 (0000)
00158460 0010:
	_code_00158460@8 (0000)
00158470 0010:
	_D3DVertexBuffer_Unlock@4 (0000)
00158480 0010:
	_IDirect3DVertexBuffer8_Release@4 (0000)
00158490 0020:
	_IDirect3DVertexBuffer8_Lock@20 (0000)
001584B0 0010:
	_IDirect3DVertexBuffer8_Unlock@4 (0000)
001584C0 0010:
	_D3DIndexBuffer_Lock@20 (0000)
001584D0 0010:
	_D3DIndexBuffer_Unlock@4 (0000)
001584E0 0010:
	_IDirect3DIndexBuffer8_Release@4 (0000)
001584F0 0020:
	_IDirect3DIndexBuffer8_Lock@20 (0000)
00158510 0010:
	_IDirect3DIndexBuffer8_Unlock@4 (0000)
00158520 0170:
	_rasterizer_vertex_buffer_new (0000)
00158690 0030:
	_rasterizer_vertex_buffer_delete (0000)
001586C0 0160:
	_rasterizer_triangle_buffer_new (0000)
00158820 0030:
	_rasterizer_triangle_buffer_delete (0000)
00290F84 0039:
	??_C@_0DJ@PABNNDOA@?$CD?$CD?$CD?5ERROR?5failed?5to?5create?5verte@ (0000)
00290FC0 009a:
	??_C@_0JK@INEJEDKE@IDirect3DDevice8_CreateVertexBuf@ (0000)
0029105C 002c:
	??_C@_0CM@JPLBMMAK@vertex_size?$CKcount?$DN?$DNbuffer_size?5?$HM@ (0000)
00291088 0043:
	??_C@_0ED@PHIGAHC@c?3?2halo?2SOURCE?2rasterizer?2xbox?2r@ (0000)
002910D0 00a5:
	??_C@_0KF@HKLHKIPE@IDirect3DDevice8_CreateIndexBuff@ (0000)
00291178 003b:
	??_C@_0DL@GGBLFLCG@?$CD?$CD?$CD?5ERROR?5failed?5to?5create?5trian@ (0000)
002911B4 000a:
	??_C@_09PNPFALML@triangles?$AA@ (0000)
002911C0 0010:
	??_C@_0BA@LCGOFHFK@triangle_buffer?$AA@ (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/errors.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- prototypes */

/* ---------- globals */

/* ---------- private code */

/* A buffer's hardware format is its Direct3D 8 buffer, which the files not
yet moved draw from (rasterizer_xbox_draw_primitives.c): the transitional
backend's handle is the value the hardware format holds
(render_device_d3d8.h). On a 32-bit build that is the buffer's pointer, which
a vertex buffer keeps as its Xbox address */
static rd_buffer hardware_format_buffer(
	unsigned long hardware_format_bits)
{
	rd_buffer buffer;

	buffer.id = (uint32_t)hardware_format_bits;
	return buffer;
}

#ifdef HALO_64BIT
#define HARDWARE_FORMAT_BITS(hardware_format) (hardware_format)
#else
#define HARDWARE_FORMAT_BITS(hardware_format) ((uintptr_t)(hardware_format))
#endif

/* ---------- public code */

void __stdcall code_00158450(
	void *resource,
	void *data)
{
	return;
}

void __stdcall code_00158460(
	void *resource,
	void *data)
{
	return;
}

boolean rasterizer_vertex_buffer_new(
	struct vertex_buffer *vertex_buffer,
	long vertex_type,
	long count,
	void const *vertices,
	long buffer_size)
{
	rd_buffer d3d_vertex_buffer = { 0 };
	void *locked_vertices = NULL;
	boolean success;
	short vertex_size;

	success = TRUE;
	vertex_size = rasterizer_geometry_get_vertex_size(vertex_type);
	match_assert("c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_geometry.c", 24, vertex_buffer);
	match_assert("c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_geometry.c", 25, vertex_size*count==buffer_size || !vertices);

	if (!count)
		success = FALSE;
	if (!global_d3d_device)
		success = FALSE;
	else if (success)
	{
		/* (a failed create's line logged by the backend, as here before) */
		d3d_vertex_buffer = rd_buffer_make(_rd_buffer_static, _rd_buffer_vertices, buffer_size, NULL);
		if (!d3d_vertex_buffer.id)
			success = FALSE;
	}

	/* (as retail: a buffer made with no vertices isn't kept, and one whose
	lock fails isn't freed; both leak, for a later cleanup to free on
	purpose) */
	if (vertices && success)
	{
		rasterizer_globals.current_lock_operation = _rasterizer_lock_vertexbuffer_new;
		rd_buffer_map(d3d_vertex_buffer, _rd_buffer_vertices, 0, buffer_size, &locked_vertices);
		rasterizer_globals.current_lock_operation = _rasterizer_lock_none;

		if (!locked_vertices)
			success = FALSE;
		if (!success)
		{
			locked_vertices = NULL;
		}
		else
		{
			csmemcpy(locked_vertices, vertices, buffer_size);
			/* (a failed unlock's line logged by the backend) */
			success = rd_buffer_unmap(d3d_vertex_buffer, _rd_buffer_vertices) ? TRUE : FALSE;

			vertex_buffer->count = count;
			vertex_buffer->offset = 0;
#ifdef HALO_64BIT
			vertex_buffer->base_address = xbox_address((void *)vertices);
#else
			vertex_buffer->base_address = (void *)vertices;
#endif
			vertex_buffer->type = (short)vertex_type;
#ifdef HALO_64BIT
			vertex_buffer->hardware_format = d3d_vertex_buffer.id;
#else
			vertex_buffer->hardware_format = xbox_address((void *)(uintptr_t)d3d_vertex_buffer.id);
#endif
		}
	}

	if (!success)
	{
		csmemset(vertex_buffer, 0, sizeof(*vertex_buffer));
		error(_error_silent, "### ERROR failed to create vertex buffer hardware format");
	}

	return success;
}

void rasterizer_vertex_buffer_delete(
	struct vertex_buffer *vertex_buffer)
{
	if (vertex_buffer && vertex_buffer->hardware_format)
	{
		rd_buffer_free(hardware_format_buffer(HARDWARE_FORMAT_BITS(vertex_buffer->hardware_format)));
		vertex_buffer->hardware_format = 0;
	}

	return;
}

boolean rasterizer_triangle_buffer_new(
	struct triangle_buffer *triangle_buffer,
	short triangle_type,
	long count,
	void const *triangles)
{
	rd_buffer d3d_index_buffer = { 0 };
	void *locked_triangles = NULL;
	boolean success;
	long buffer_size;

	success = TRUE;
	buffer_size = 0;
	match_assert("c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_geometry.c", 115, triangle_buffer);
	match_assert("c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_geometry.c", 116, triangles);
	match_assert("c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_geometry.c", 117, count>0);

	switch (triangle_type)
	{
	case 0:
		buffer_size = 6 * count;
		break;
	case 1:
		buffer_size = 2 * count + 4;
		break;
	default:
		display_assert(
			"### ERROR unsupported triangle buffer type",
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_geometry.c",
			128,
			TRUE);
		system_exit(-1);
		break;
	}

	if (!global_d3d_device)
	{
		success = FALSE;
		csmemset(triangle_buffer, 0, sizeof(*triangle_buffer));
		error(_error_silent, "### ERROR failed to create triangle buffer hardware format");
	}
	else
	{
		if (success)
		{
			/* (a failed create's line logged by the backend, as here before) */
			d3d_index_buffer = rd_buffer_make(_rd_buffer_static, _rd_buffer_indices16, buffer_size, NULL);
			if (!d3d_index_buffer.id)
				success = FALSE;
		}

		if (success)
		{
			/* (as retail: a buffer whose lock fails isn't freed, and leaks) */
			rd_buffer_map(d3d_index_buffer, _rd_buffer_indices16, 0, buffer_size, &locked_triangles);
			if (!locked_triangles)
				success = FALSE;
			if (!success)
				locked_triangles = NULL;
		}

		if (success)
		{
			csmemcpy(locked_triangles, triangles, buffer_size);
			/* (a failed unlock's line logged by the backend) */
			success = rd_buffer_unmap(d3d_index_buffer, _rd_buffer_indices16) ? TRUE : FALSE;

			triangle_buffer->type = triangle_type;
			triangle_buffer->count = count;
#ifdef HALO_64BIT
			triangle_buffer->base_address = xbox_address((void *)triangles);
			triangle_buffer->hardware_format = d3d_index_buffer.id;
#else
			triangle_buffer->base_address = (void *)triangles;
			triangle_buffer->hardware_format = (void *)(uintptr_t)d3d_index_buffer.id;
#endif
		}
		else
		{
			csmemset(triangle_buffer, 0, sizeof(*triangle_buffer));
			error(_error_silent, "### ERROR failed to create triangle buffer hardware format");
		}
	}

	return success;
}

void rasterizer_triangle_buffer_delete(
	struct triangle_buffer *triangle_buffer)
{
	if (triangle_buffer && triangle_buffer->hardware_format)
	{
		rd_buffer_free(hardware_format_buffer(HARDWARE_FORMAT_BITS(triangle_buffer->hardware_format)));
		triangle_buffer->hardware_format = 0;
	}

	return;
}

/* ---------- private code */
