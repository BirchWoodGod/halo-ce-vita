/*
RASTERIZER_XBOX_DRAW_PRIMITIVES.C

symbols in this file:
0014C870 0020:
	_code_0014c870 (0000)
0014C890 0020:
	_code_0014c890 (0000)
0014C8B0 01e0:
	_rasterizer_dynamic_geometry_initialize (0000)
0014CA90 0100:
	_rasterizer_dynamic_geometry_begin (0000)
0014CB90 0010:
	_rasterizer_dynamic_geometry_end (0000)
0014CBA0 0130:
	__rasterizer_dynamic_triangles_new (0000)
0014CCD0 0030:
	_code_0014ccd0 (0000)
0014CD00 0030:
	_code_0014cd00 (0000)
0014CD30 0010:
	__rasterizer_dynamic_triangles_delete (0000)
0014CD40 0170:
	__rasterizer_dynamic_vertices_new (0000)
0014CEB0 0010:
	_code_0014ceb0 (0000)
0014CEC0 0010:
	_code_0014cec0 (0000)
0014CED0 00b0:
	__rasterizer_dynamic_vertices_get_type (0000)
0014CF80 0050:
	_code_0014cf80 (0000)
0014CFD0 0010:
	__rasterizer_dynamic_vertices_delete (0000)
0014CFE0 0300:
	_rasterizer_draw_dynamic_vertices (0000)
0014D2E0 0360:
	_rasterizer_draw_dynamic_triangles_dynamic_vertices (0000)
0014D640 0250:
	_rasterizer_draw_dynamic_triangles_static_vertices (0000)
0014D890 0290:
	_rasterizer_draw_dynamic_triangles_static_vertices2 (0000)
0014DB20 0340:
	_rasterizer_draw_static_triangles_dynamic_vertices (0000)
0014DE60 0220:
	_rasterizer_draw_static_triangles_static_vertices (0000)
0014E080 0100:
	_rasterizer_draw (0000)
0014E180 0010:
	_code_0014e180 (0000)
0014E190 0010:
	_code_0014e190 (0000)
0014E1A0 0020:
	_code_0014e1a0 (0000)
0014E1C0 0010:
	_code_0014e1c0 (0000)
0014E1D0 0010:
	_code_0014e1d0 (0000)
0014E1E0 0010:
	_code_0014e1e0 (0000)
0014E1F0 0010:
	_code_0014e1f0 (0000)
0014E200 0020:
	_code_0014e200 (0000)
0014E220 0010:
	_code_0014e220 (0000)
0014E230 0090:
	_rasterizer_dynamic_geometry_dispose (0000)
0014E2C0 0120:
	__rasterizer_dynamic_triangles_lock (0000)
0014E3E0 00c0:
	__rasterizer_dynamic_triangles_unlock (0000)
0014E4A0 0230:
	__rasterizer_dynamic_vertices_lock (0000)
0014E6D0 0170:
	__rasterizer_dynamic_vertices_unlock (0000)
0028E5C8 0008:
	_rdata_0028e5c8 (0000)
0028E5D0 003b:
	??_C@_0DL@CELKICBI@?$CD?$CD?$CD?5ERROR?5failed?5to?5initialize?5r@ (0000)
0028E610 0108:
	??_C@_0BAI@KPMMDAFJ@IDirect3DDevice8_CreateVertexBuf@ (0000)
0028E718 0031:
	??_C@_0DB@BDEPEHPB@?$CD?$CD?$CD?5ERROR?5failed?5to?5create?5dynam@ (0000)
0028E750 00ce:
	??_C@_0MO@NNKIDHAK@IDirect3DDevice8_CreateVertexBuf@ (0000)
0028E820 0033:
	??_C@_0DD@DGAAKPDJ@?$CD?$CD?$CD?5ERROR?5failed?5to?5create?5dynam@ (0000)
0028E858 00f5:
	??_C@_0PF@HNDKCKHM@IDirect3DDevice8_CreateIndexBuff@ (0000)
0028E950 0041:
	??_C@_0EB@ELGFMDMN@c?3?2halo?2SOURCE?2rasterizer?2xbox?2r@ (0000)
0028E994 003e:
	??_C@_0DO@JAKNBBDM@global_window_parameters?4window_@ (0000)
0028E9D4 0029:
	??_C@_0CJ@NAALOHDD@global_window_parameters?4window_@ (0000)
0028EA00 003f:
	??_C@_0DP@NDEFKOOC@?$CD?$CD?$CD?5ERROR?5too?5many?5dynamic?5trian@ (0000)
0028EA40 0023:
	??_C@_0CD@BPIHCHPB@dynamic_triangles?4d3d_index_buff@ (0000)
0028EA64 003e:
	??_C@_0DO@NOLGOALP@?$CD?$CD?$CD?5ERROR?5too?5many?5dynamic?5verti@ (0000)
0028EAA4 0030:
	??_C@_0DA@MBLFDOKH@dynamic_vertices?4groups?$FLtype?$FN?4d3@ (0000)
0028EAD4 0032:
	??_C@_0DC@IPENNEHA@type?$DO?$DN0?5?$CG?$CG?5type?$DMNUMBER_OF_RASTER@ (0000)
0028EB08 003c:
	??_C@_0DM@OMAKFPPI@?$CD?$CD?$CD?5WARNING?5tried?5to?5query?5dynam@ (0000)
0028EB44 003a:
	??_C@_0DK@ENLGGOJG@dynamic_vertex_buffer_index?$DMdyna@ (0000)
0028EB80 001f:
	??_C@_0BP@NMOHOGOD@dynamic_vertex_buffer_index?$DO?$DN0?$AA@ (0000)
0028EBA0 0032:
	??_C@_0DC@MPKCLDML@?$CD?$CD?$CD?5ERROR?5rasterizer_draw_dynami@ (0000)
0028EBD8 00b7:
	??_C@_0LH@LEHMDFDB@IDirect3DDevice8_DrawPrimitive?$CIg@ (0000)
0028EC90 0057:
	??_C@_0FH@DGOGOCFO@IDirect3DDevice8_SetStreamSource@ (0000)
0028ECE8 0065:
	??_C@_0GF@IGFCMPHA@dynamic_vertex_buffer?9?$DOvertex_st@ (0000)
0028ED50 002d:
	??_C@_0CN@JAOPPACH@dynamic_vertex_buffer?9?$DOvertex_st@ (0000)
0028ED80 0012:
	??_C@_0BC@ECCKCAEM@d3d_vertex_buffer?$AA@ (0000)
0028ED98 0047:
	??_C@_0EH@BMCFJFIF@vertices_per_primitive?$DM?$DNRASTERIZ@ (0000)
0028EDE0 0019:
	??_C@_0BJ@HJFIBNF@first_primitive_index?$DN?$DN0?$AA@ (0000)
0028EDFC 0013:
	??_C@_0BD@FLKJIAHN@primitive_count?$DN?$DN1?$AA@ (0000)
0028EE10 0044:
	??_C@_0EE@EHIDBKHF@?$CD?$CD?$CD?5ERROR?5rasterizer_draw_dynami@ (0000)
0028EE58 00f3:
	??_C@_0PD@FKLCELCE@IDirect3DDevice8_DrawIndexedPrim@ (0000)
0028EF50 007e:
	??_C@_0HO@GCKEEN@IDirect3DDevice8_SetIndices?$CIglob@ (0000)
0028EFD0 004f:
	??_C@_0EP@GAJKNBBD@triangle_count?$DM?$DNdynamic_triangle@ (0000)
0028F020 0012:
	??_C@_0BC@IKIJOHPO@triangle_count?$DO?$DN0?$AA@ (0000)
0028F034 0031:
	??_C@_0DB@DOCIGMNG@dynamic_triangle_buffer?9?$DOtriangl@ (0000)
0028F068 003d:
	??_C@_0DN@OKLMDHBI@dynamic_triangle_buffer_index?$DMdy@ (0000)
0028F0A8 0021:
	??_C@_0CB@EKNJFJNK@dynamic_triangle_buffer_index?$DO?$DN0@ (0000)
0028F0D0 0043:
	??_C@_0ED@EAFLJMAP@?$CD?$CD?$CD?5ERROR?5rasterizer_draw_dynami@ (0000)
0028F118 00e4:
	??_C@_0OE@NBCLOAD@IDirect3DDevice8_DrawIndexedPrim@ (0000)
0028F200 0056:
	??_C@_0FG@JGGFLPHO@IDirect3DDevice8_SetIndices?$CIglob@ (0000)
0028F258 007d:
	??_C@_0HN@NBKGBBDO@IDirect3DDevice8_SetStreamSource@ (0000)
0028F2D8 0044:
	??_C@_0EE@GBHEFPBN@?$CD?$CD?$CD?5ERROR?5rasterizer_draw_dynami@ (0000)
0028F320 00e5:
	??_C@_0OF@JAHJLHMJ@IDirect3DDevice8_DrawIndexedPrim@ (0000)
0028F408 007f:
	??_C@_0HP@MAAHNDOB@IDirect3DDevice8_SetStreamSource@ (0000)
0028F488 007f:
	??_C@_0HP@BJBJCPHN@IDirect3DDevice8_SetStreamSource@ (0000)
0028F508 0043:
	??_C@_0ED@CBPECNKE@?$CD?$CD?$CD?5ERROR?5rasterizer_draw_static@ (0000)
0028F54C 002b:
	??_C@_0CL@FELLKCJH@?$CD?$CD?$CD?5ERROR?5unsupported?5triangle?5b@ (0000)
0028F578 00ce:
	??_C@_0MO@FMCJIMIE@IDirect3DDevice8_DrawIndexedPrim@ (0000)
0028F648 0094:
	??_C@_0JE@MNLLMNOP@IDirect3DDevice8_SetIndices?$CIglob@ (0000)
0028F6E0 0052:
	??_C@_0FC@DDHAOBEG@triangle_buffer?9?$DOtype?$DO?$DN0?5?$CG?$CG?5tria@ (0000)
0028F734 0018:
	??_C@_0BI@JFHBJMGO@first_triangle_index?$DN?$DN0?$AA@ (0000)
0028F750 0042:
	??_C@_0EC@DBFHIHNF@?$CD?$CD?$CD?5ERROR?5rasterizer_draw_static@ (0000)
0028F798 00bf:
	??_C@_0LP@EAHLBOCI@IDirect3DDevice8_DrawIndexedPrim@ (0000)
0028F858 006c:
	??_C@_0GM@KCNAAGCP@IDirect3DDevice8_SetIndices?$CIglob@ (0000)
0028F8C4 0034:
	??_C@_0DE@KFDCDPDN@?$CBvertex_buffer?5?$HM?$HM?5dynamic_vertex@ (0000)
0028F8F8 0033:
	??_C@_0DD@NMEMNAIC@vertex_buffer?5?$HM?$HM?5dynamic_vertex_@ (0000)
0028F92C 0038:
	??_C@_0DI@CPHBLNOJ@?$CBtriangle_buffer?5?$HM?$HM?5dynamic_tria@ (0000)
0028F964 0037:
	??_C@_0DH@FECJEJOO@triangle_buffer?5?$HM?$HM?5dynamic_trian@ (0000)
0028F99C 003c:
	??_C@_0DM@HAIAHPBC@?$CD?$CD?$CD?5WARNING?5tried?5to?5lock?5dynami@ (0000)
0028F9D8 002a:
	??_C@_0CK@EDKGDKFP@dynamic_triangle_buffer?9?$DOtriangl@ (0000)
0028FA04 003e:
	??_C@_0DO@CLOHIDOP@?$CD?$CD?$CD?5WARNING?5tried?5to?5unlock?5dyna@ (0000)
0028FA44 003b:
	??_C@_0DL@JJHBALOA@?$CD?$CD?$CD?5WARNING?5tried?5to?5lock?5dynami@ (0000)
0028FA80 0026:
	??_C@_0CG@LANOLHLK@dynamic_vertex_buffer?9?$DOvertex_co@ (0000)
0028FAA8 003e:
	??_C@_0DO@NJMFIKPL@dynamic_vertex_buffer?9?$DOtype?$DMNUMB@ (0000)
0028FAE8 001f:
	??_C@_0BP@BIHBIPAP@dynamic_vertex_buffer?9?$DOtype?$DO?$DN0?$AA@ (0000)
0028FB08 0050:
	??_C@_0FA@LIAANCOP@?$CD?$CD?$CD?5WARNING?3?5tried?5to?5lock?5dynam@ (0000)
0028FB58 003d:
	??_C@_0DN@CACDOLFP@?$CD?$CD?$CD?5WARNING?5tried?5to?5unlock?5dyna@ (0000)
0028FB98 0042:
	??_C@_0EC@DAPJAHND@buffer?9?$DOtype?$DO?$DN0?5?$CG?$CG?5buffer?9?$DOtype?$DM@ (0000)
0045E908 710e:
	_bss_0045e908 (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/errors.h"
#include "main/main.h"
#include "rasterizer.h"
#include "rasterizer_console_vars.h"
#include "rasterizer_geometry.h"
#include "rasterizer/xbox/rasterizer_xbox_draw_primitives.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "halo_perf_log.h" /* port: console.perf_log */

/* ---------- constants */

enum
{
	RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND = 10000,
	RASTERIZER_MAXIMUM_DYNAMIC_DEBUG_VERTICES = 24576,
};

enum
{
	_rasterizer_stats_geometry = 2,
};

#define RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE \
	"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_draw_primitives.c"

/* ---------- macros */

/* (one copy of the stream and its layout for every draw, not one in each:
it is the same few calls) */
#if defined(__GNUC__) || defined(__clang__)
#define DRAW_PRIMITIVES_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define DRAW_PRIMITIVES_NOINLINE __declspec(noinline)
#else
#define DRAW_PRIMITIVES_NOINLINE
#endif

#ifdef HALO_64BIT
#define HARDWARE_FORMAT_BITS(hardware_format) (hardware_format)
#else
#define HARDWARE_FORMAT_BITS(hardware_format) ((uintptr_t)(hardware_format))
#endif

/* ---------- structures */

struct rasterizer_triangle
{
	short vertex_indices[NUMBER_OF_VERTICES_PER_TRIANGLE];
};

struct dynamic_vertex_group
{
	long vertex_count;
	long maximum_vertex_count;
	long total_vertex_count;
	/* (a ring: rd_buffer_make, render_device.h) */
	rd_buffer d3d_vertex_buffer;
	boolean first_lock;
	byte pad11[3];
};

struct dynamic_vertex_buffer
{
	short type;
	word pad02;
	long vertex_start_index;
	long vertex_count;
	byte *vertices;
};

struct dynamic_vertices_globals
{
	struct dynamic_vertex_group groups[NUMBER_OF_RASTERIZER_VERTEX_TYPES];
	struct dynamic_vertex_buffer buffers[RASTERIZER_MAXIMUM_DYNAMIC_VERTEX_BUFFERS];
	long buffer_count;
};

struct dynamic_triangle_buffer
{
	long triangle_start_index;
	long triangle_count;
	short *triangles;
};

struct dynamic_triangles_globals
{
	struct dynamic_triangle_buffer buffers[RASTERIZER_MAXIMUM_DYNAMIC_TRIANGLE_BUFFERS];
	long buffer_count;
	long triangle_count;
	rd_buffer d3d_index_buffer;
	boolean first_lock;
	byte pad300d[3];
};

#ifndef HALO_64BIT
typedef char dynamic_vertex_group_size_assert[
	sizeof(struct dynamic_vertex_group) == 0x14 ? 1 : -1];
typedef char dynamic_vertex_buffer_size_assert[
	sizeof(struct dynamic_vertex_buffer) == 0x10 ? 1 : -1];
typedef char dynamic_triangle_buffer_size_assert[
	sizeof(struct dynamic_triangle_buffer) == 0xC ? 1 : -1];
#endif
typedef char rasterizer_triangle_size_assert[
	sizeof(struct rasterizer_triangle) == 0x6 ? 1 : -1];

/* ---------- prototypes */

static rd_buffer dynamic_vertex_group_get_d3d_vertex_buffer(
	struct dynamic_vertex_group const *group);
static rd_buffer draw_primitives_hardware_format_buffer(
	uintptr_t hardware_format_bits);
static DRAW_PRIMITIVES_NOINLINE rd_layout draw_primitives_layout(
	short vertex_type);
static DRAW_PRIMITIVES_NOINLINE void draw_primitives_stream(
	short vertex_type,
	rd_buffer buffer,
	long vertex_size,
	uint32_t byte_order);
static void draw_primitives_data_error(
	char const *problem);
static boolean draw_primitives_vertex_buffer_valid(
	struct vertex_buffer const *vertex_buffer);
static boolean draw_primitives_triangle_buffer_valid(
	struct triangle_buffer const *triangle_buffer,
	long *triangle_count);
static boolean draw_primitives_dynamic_triangle_count_valid(
	struct dynamic_triangle_buffer const *dynamic_triangle_buffer,
	long first_triangle_index,
	long *triangle_count);

/* ---------- globals */

static uint32_t const d3d_primitive_type_table[NUMBER_OF_TRIANGLE_BUFFER_TYPES] =
{
	_rd_primitive_triangles,
	_rd_primitive_triangle_strip
};

/* the indices a count of triangles takes of each kind: three each in a
list, a strip's two more than its triangles (as Direct3D 8's
DrawIndexedPrimitive counts them) */
static uint8_t const index_count_table[NUMBER_OF_TRIANGLE_BUFFER_TYPES][2] =
{
	{ NUMBER_OF_VERTICES_PER_TRIANGLE, 0 },
	{ 1, 2 }
};


static struct dynamic_vertices_globals dynamic_vertices = {0};
static struct dynamic_triangles_globals dynamic_triangles = {0};
static rd_buffer aux_dynamic_unlit_vb = { 0 };
static boolean dynamic_triangles_overflow_warning = FALSE;
static boolean dynamic_vertices_overflow_warning = FALSE;
/* port: the dynamic triangles the index buffer holds: the Xbox's, or more on
a console above its memory baseline (halo_console_memory.h), set as the
buffer is made */
static long dynamic_triangles_maximum = RASTERIZER_MAXIMUM_DYNAMIC_TRIANGLES;


/* ---------- public code */

boolean rasterizer_dynamic_geometry_initialize(
	void)
{
	boolean success;
	short vertex_type;

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		93,
		global_d3d_device);

	dynamic_triangles_maximum = HALO_CONSOLE_MEMORY_EXTRAS(RASTERIZER_MAXIMUM_DYNAMIC_TRIANGLES,
		RASTERIZER_MAXIMUM_DYNAMIC_TRIANGLES_EXTRAS);
	/* (the rings: a failed make's line goes to the log from the backend, and
	a ring made with none fails as before) */
	dynamic_triangles.d3d_index_buffer = rd_buffer_make(
		_rd_buffer_ring,
		_rd_buffer_indices16,
		sizeof(struct rasterizer_triangle)*dynamic_triangles_maximum,
		NULL);
	success = dynamic_triangles.d3d_index_buffer.id ? TRUE : FALSE;
	if (!success)
	{
		error(_error_silent, "### ERROR failed to create dynamic triangle buffer");
	}

	for (vertex_type = 0;
		success && vertex_type<NUMBER_OF_RASTERIZER_VERTEX_TYPES;
		vertex_type++)
	{
		struct dynamic_vertex_group *group = &dynamic_vertices.groups[vertex_type];
		long count;

		switch (vertex_type)
		{
			case _rasterizer_vertex_type_dynamic_unlit:
				count = RASTERIZER_MAXIMUM_DYNAMIC_UNLIT_VERTICES;
				break;

			case _rasterizer_vertex_type_dynamic_lit:
			case _rasterizer_vertex_type_dynamic_screen:
				count = 0;
				break;

			case _rasterizer_vertex_type_debug:
				count = RASTERIZER_MAXIMUM_DYNAMIC_DEBUG_VERTICES;
				break;

			case _rasterizer_vertex_type_model_compressed:
				count = RASTERIZER_MAXIMUM_DYNAMIC_MODEL_VERTICES;
				break;

			default:
				count = 0;
				break;
		}

		if (count>0)
		{
			group->d3d_vertex_buffer = rd_buffer_make(
				_rd_buffer_ring,
				_rd_buffer_vertices,
				rasterizer_geometry_get_vertex_size(vertex_type)*count,
				NULL);
			success = group->d3d_vertex_buffer.id ? TRUE : FALSE;
			if (!success)
			{
				error(_error_silent, "### ERROR failed to create dynamic vertex buffer");
			}
		}
		else
		{
			group->d3d_vertex_buffer.id = 0;
		}

		group->maximum_vertex_count = count;
		group->total_vertex_count = count;
	}

	if (success)
	{
		aux_dynamic_unlit_vb = rd_buffer_make(
			_rd_buffer_ring,
			_rd_buffer_vertices,
			rasterizer_geometry_get_vertex_size(_rasterizer_vertex_type_dynamic_unlit)*
				RASTERIZER_MAXIMUM_DYNAMIC_UNLIT_VERTICES,
			NULL);
		success = aux_dynamic_unlit_vb.id ? TRUE : FALSE;
	}

	if (!success)
	{
		error(_error_silent, "### ERROR failed to initialize rasterizer dynamic geometry");
	}

	return success;
}

void rasterizer_dynamic_geometry_begin(
	void)
{
	long vertex_type;

	if (rasterizer_debug_options.splitscreen_VB_optimization_enabled)
	{
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			198,
			global_window_parameters.window_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			199,
			global_window_parameters.window_index<main_get_window_count());

		for (vertex_type = 0; vertex_type<NUMBER_OF_RASTERIZER_VERTEX_TYPES; vertex_type++)
		{
			if (global_window_parameters.window_index==0)
			{
				dynamic_vertices.groups[vertex_type].vertex_count = 0;
				dynamic_vertices.groups[vertex_type].first_lock = TRUE;
			}
			else
			{
				dynamic_vertices.groups[vertex_type].maximum_vertex_count =
					(global_window_parameters.window_index+1)*
						dynamic_vertices.groups[vertex_type].total_vertex_count/
						main_get_window_count();
			}
		}

		dynamic_triangles.triangle_count = 0;
		dynamic_triangles.first_lock = TRUE;
		if (global_window_parameters.window_index==0)
		{
			dynamic_vertices.buffer_count = 0;
		}
		dynamic_triangles.buffer_count = 0;
	}
	else
	{
		for (vertex_type = 0; vertex_type<NUMBER_OF_RASTERIZER_VERTEX_TYPES; vertex_type++)
		{
			dynamic_vertices.groups[vertex_type].vertex_count = 0;
			dynamic_vertices.groups[vertex_type].first_lock = TRUE;
		}

		dynamic_triangles.triangle_count = 0;
		dynamic_triangles.first_lock = TRUE;
		dynamic_vertices.buffer_count = 0;
		dynamic_triangles.buffer_count = 0;
	}

	return;
}

void rasterizer_dynamic_geometry_end(
	void)
{
	return;
}

void rasterizer_dynamic_geometry_dispose(
	void)
{
	struct dynamic_vertex_group *group;
	long vertex_type;

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		263,
		global_d3d_device);

	for (vertex_type = 0, group = dynamic_vertices.groups;
		vertex_type<NUMBER_OF_RASTERIZER_VERTEX_TYPES;
		vertex_type++, group++)
	{
		if (group->d3d_vertex_buffer.id)
		{
			rd_buffer_free(group->d3d_vertex_buffer);
			group->d3d_vertex_buffer.id = 0;
		}
	}

	if (aux_dynamic_unlit_vb.id)
	{
		rd_buffer_free(aux_dynamic_unlit_vb);
		aux_dynamic_unlit_vb.id = 0;
	}

	if (dynamic_triangles.d3d_index_buffer.id)
	{
		rd_buffer_free(dynamic_triangles.d3d_index_buffer);
		dynamic_triangles.d3d_index_buffer.id = 0;
	}

	return;
}

long _rasterizer_dynamic_triangles_new(
	long count)
{
	long dynamic_triangle_buffer_index = NONE;

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		284,
		count>=0);
	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		285,
		dynamic_triangles.d3d_index_buffer.id);
	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		286,
		global_d3d_device);

	if (count>0)
	{
		if (dynamic_triangles.triangle_count<dynamic_triangles_maximum-count &&
			dynamic_triangles.buffer_count<RASTERIZER_MAXIMUM_DYNAMIC_TRIANGLE_BUFFERS-1)
		{
			struct dynamic_triangle_buffer *dynamic_triangle_buffer;

			dynamic_triangle_buffer_index = dynamic_triangles.buffer_count;
			dynamic_triangle_buffer =
				&dynamic_triangles.buffers[dynamic_triangle_buffer_index];
			dynamic_triangle_buffer->triangle_start_index = dynamic_triangles.triangle_count;
			dynamic_triangle_buffer->triangle_count = count;
			dynamic_triangles.triangle_count += count;
			dynamic_triangles.buffer_count++;

			if (rasterizer_debug_options.statistics_mode==_rasterizer_stats_geometry)
			{
				rasterizer_frame_statistics.dynamic_triangle_count += count;
				rasterizer_frame_statistics.dynamic_triangle_buffer_count++;
			}
		}
		else if (!dynamic_triangles_overflow_warning)
		{
			error(_error_silent, "### ERROR too many dynamic triangles requested from rasterizer");
			dynamic_triangles_overflow_warning = TRUE;
		}
	}

	return dynamic_triangle_buffer_index;
}

short *_rasterizer_dynamic_triangles_lock(
	long dynamic_triangle_buffer_index)
{
	short *triangles = NULL;

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		331,
		global_d3d_device);

	if (dynamic_triangle_buffer_index!=NONE)
	{
		struct dynamic_triangle_buffer *dynamic_triangle_buffer;

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			337,
			dynamic_triangle_buffer_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			338,
			dynamic_triangle_buffer_index<dynamic_triangles.buffer_count);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			340,
			dynamic_triangles.d3d_index_buffer.id);

		dynamic_triangle_buffer = &dynamic_triangles.buffers[dynamic_triangle_buffer_index];

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			344,
			dynamic_triangle_buffer->triangle_count>0);

		{
			void *mapped = NULL;

			/* (the frame's first lock a start; the rest after it) */
			rd_buffer_map_as(
				dynamic_triangles.d3d_index_buffer,
				_rd_buffer_indices16,
				sizeof(struct rasterizer_triangle)*dynamic_triangle_buffer->triangle_start_index,
				sizeof(struct rasterizer_triangle)*dynamic_triangle_buffer->triangle_count,
				dynamic_triangles.first_lock ? _rd_map_discard : _rd_map_no_overwrite,
				&mapped);
			dynamic_triangle_buffer->triangles = mapped;
		}
		dynamic_triangles.first_lock = FALSE;

		triangles = dynamic_triangle_buffer->triangles;
	}
	else
	{
		error(_error_silent, "### WARNING tried to lock dynamic triangles with index=NONE");
	}

	return triangles;
}

void _rasterizer_dynamic_triangles_unlock(
	long dynamic_triangle_buffer_index)
{
	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		373,
		global_d3d_device);

	if (dynamic_triangle_buffer_index!=NONE)
	{
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			377,
			dynamic_triangle_buffer_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			378,
			dynamic_triangle_buffer_index<dynamic_triangles.buffer_count);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			380,
			dynamic_triangles.d3d_index_buffer.id);

		rd_buffer_unmap(dynamic_triangles.d3d_index_buffer, _rd_buffer_indices16);
	}
	else
	{
		error(_error_silent, "### WARNING tried to unlock dynamic triangles with index=NONE");
	}

	return;
}

void _rasterizer_dynamic_triangles_delete(
	long triangle_buffer_index)
{
	return;
}

long _rasterizer_dynamic_vertices_new(
	short type,
	long count)
{
	long dynamic_vertex_buffer_index = NONE;
	struct dynamic_vertex_group *group;

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		426,
		count>=0);
	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		427,
		type>=0 && type<NUMBER_OF_RASTERIZER_VERTEX_TYPES);

	group = &dynamic_vertices.groups[type];

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		429,
		dynamic_vertices.groups[type].d3d_vertex_buffer.id);
	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		430,
		global_d3d_device);

	if (count>0)
	{
		if (group->vertex_count<group->maximum_vertex_count-count &&
			dynamic_vertices.buffer_count<RASTERIZER_MAXIMUM_DYNAMIC_VERTEX_BUFFERS-1)
		{
			struct dynamic_vertex_buffer *dynamic_vertex_buffer;
			long vertex_size = rasterizer_geometry_get_vertex_size(type);

			dynamic_vertex_buffer_index = dynamic_vertices.buffer_count;
			dynamic_vertex_buffer = &dynamic_vertices.buffers[dynamic_vertices.buffer_count];
			dynamic_vertex_buffer->type = type;
			dynamic_vertex_buffer->vertex_start_index = group->vertex_count;
			dynamic_vertex_buffer->vertex_count = count;
			group->vertex_count += count;
			dynamic_vertices.buffer_count++;

			if (rasterizer_debug_options.statistics_mode==_rasterizer_stats_geometry)
			{
				rasterizer_frame_statistics.dynamic_vertex_count += count;
				rasterizer_frame_statistics.dynamic_vertex_buffer_count++;
			}
		}
		else if (!dynamic_vertices_overflow_warning)
		{
			error(_error_silent,
				"### ERROR too many dynamic vertices requested from rasterizer "
				"(type %d: %ld of %ld used, %ld requested; %ld of %d buffers)",
				(int)type, (long)group->vertex_count, (long)group->maximum_vertex_count, (long)count,
				(long)dynamic_vertices.buffer_count, RASTERIZER_MAXIMUM_DYNAMIC_VERTEX_BUFFERS);
			dynamic_vertices_overflow_warning = TRUE;
		}
	}

	return dynamic_vertex_buffer_index;
}

short _rasterizer_dynamic_vertices_get_type(
	long dynamic_vertex_buffer_index)
{
	short type = NONE;

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		478,
		global_d3d_device);

	if (dynamic_vertex_buffer_index!=NONE)
	{
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			484,
			dynamic_vertex_buffer_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			485,
			dynamic_vertex_buffer_index<dynamic_vertices.buffer_count);

		type = dynamic_vertices.buffers[dynamic_vertex_buffer_index].type;
	}
	else
	{
		error(_error_silent, "### WARNING tried to query dynamic vertices with index=NONE");
	}

	return type;
}

void *_rasterizer_dynamic_vertices_lock(
	long dynamic_vertex_buffer_index)
{
	void *vertices = NULL;

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		519,
		global_d3d_device);

	if (!rasterizer_globals.current_lock_operation)
	{
		error(_error_silent, "### WARNING: tried to lock dynamic vertices without specifying a lock operation");
	}

	if (dynamic_vertex_buffer_index!=NONE)
	{
		struct dynamic_vertex_buffer *dynamic_vertex_buffer;
		struct dynamic_vertex_group *group;
		rd_buffer d3d_vertex_buffer;
		long vertex_size;

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			535,
			dynamic_vertex_buffer_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			536,
			dynamic_vertex_buffer_index<dynamic_vertices.buffer_count);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			539,
			dynamic_triangles.d3d_index_buffer.id);

		dynamic_vertex_buffer = &dynamic_vertices.buffers[dynamic_vertex_buffer_index];
		vertex_size = rasterizer_geometry_get_vertex_size(dynamic_vertex_buffer->type);

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			544,
			dynamic_vertex_buffer->type>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			545,
			dynamic_vertex_buffer->type<NUMBER_OF_RASTERIZER_VERTEX_TYPES);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			546,
			dynamic_vertex_buffer->vertex_count>0);

		group = &dynamic_vertices.groups[dynamic_vertex_buffer->type];
		d3d_vertex_buffer = dynamic_vertex_group_get_d3d_vertex_buffer(group);

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			551,
			d3d_vertex_buffer.id);

		{
			void *mapped = NULL;

			/* (the frame's first lock a start; the rest after it) */
			rd_buffer_map_as(
				d3d_vertex_buffer,
				_rd_buffer_vertices,
				vertex_size*dynamic_vertex_buffer->vertex_start_index,
				vertex_size*dynamic_vertex_buffer->vertex_count,
				group->first_lock ? _rd_map_discard : _rd_map_no_overwrite,
				&mapped);
			dynamic_vertex_buffer->vertices = mapped;
		}
		group->first_lock = FALSE;

		vertices = dynamic_vertex_buffer->vertices;
	}
	else
	{
		error(_error_silent, "### WARNING tried to lock dynamic vertices with index=NONE");
	}

	return vertices;
}

void _rasterizer_dynamic_vertices_unlock(
	long dynamic_vertex_buffer_index)
{
	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		582,
		global_d3d_device);

	if (dynamic_vertex_buffer_index!=NONE)
	{
		struct dynamic_vertex_buffer *buffer;
		rd_buffer d3d_vertex_buffer;

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			588,
			dynamic_vertex_buffer_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			589,
			dynamic_vertex_buffer_index<dynamic_vertices.buffer_count);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			591,
			dynamic_triangles.d3d_index_buffer.id);

		buffer = &dynamic_vertices.buffers[dynamic_vertex_buffer_index];

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			595,
			buffer->type>=0 && buffer->type<NUMBER_OF_RASTERIZER_VERTEX_TYPES);

		d3d_vertex_buffer = dynamic_vertex_group_get_d3d_vertex_buffer(
			&dynamic_vertices.groups[buffer->type]);

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			600,
			d3d_vertex_buffer.id);

		rd_buffer_unmap(d3d_vertex_buffer, _rd_buffer_vertices);
	}
	else
	{
		error(_error_silent, "### WARNING tried to unlock dynamic vertices with index=NONE");
	}

	return;
}

void _rasterizer_dynamic_vertices_delete(
	long dynamic_vertex_buffer_index)
{
	return;
}

/* port: the vertices a dynamic vertex buffer was given and did not use,
back to its group for the frame's next buffers: only the buffer the group
gave last has them at the group's end (render_sprite.c's build_sprites_end,
a Halo 2 level's: a run of sprites asks for its most - a particle model's
every triangle for every particle - before it knows how many it draws) */
void rasterizer_dynamic_vertices_give_back(
	long dynamic_vertex_buffer_index,
	long used_vertex_count)
{
	if (dynamic_vertex_buffer_index>=0 && dynamic_vertex_buffer_index<dynamic_vertices.buffer_count)
	{
		struct dynamic_vertex_buffer *buffer = &dynamic_vertices.buffers[dynamic_vertex_buffer_index];
		struct dynamic_vertex_group *group = &dynamic_vertices.groups[buffer->type];

		if (used_vertex_count>0 && used_vertex_count<buffer->vertex_count &&
			buffer->vertex_start_index+buffer->vertex_count==group->vertex_count)
		{
			group->vertex_count = buffer->vertex_start_index+used_vertex_count;
			buffer->vertex_count = used_vertex_count;
		}
	}

	return;
}

/* port: how many more dynamic vertex buffers a frame may have
(_rasterizer_dynamic_vertices_new keeps the last one back): each sprite
group a run of particles makes takes one (render_particles) */
long rasterizer_dynamic_vertex_buffer_free_count(
	void)
{
	long free_count = (RASTERIZER_MAXIMUM_DYNAMIC_VERTEX_BUFFERS - 1) - dynamic_vertices.buffer_count;

	return free_count > 0 ? free_count : 0;
}

void rasterizer_draw_dynamic_vertices(
	long first_primitive_index,
	long primitive_count,
	long dynamic_vertex_buffer_index,
	short vertices_per_primitive)
{

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		651,
		global_d3d_device);

	while (primitive_count>0)
	{
		struct dynamic_vertex_buffer *dynamic_vertex_buffer;
		struct dynamic_vertex_group *group;
		rd_buffer d3d_vertex_buffer;
		uint32_t d3d_primitive_type;
		long vertex_size;
		long local_primitive_count;

		if (dynamic_vertex_buffer_index==NONE)
		{
			break;
		}

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			666,
			dynamic_vertex_buffer_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			667,
			dynamic_vertex_buffer_index<dynamic_vertices.buffer_count);

		switch (vertices_per_primitive)
		{
			case NUMBER_OF_VERTICES_PER_LINE:
				d3d_primitive_type = _rd_primitive_lines;
				break;

			case NUMBER_OF_VERTICES_PER_TRIANGLE:
				d3d_primitive_type = _rd_primitive_triangles;
				break;

			case NUMBER_OF_VERTICES_PER_QUADRILATERAL:
				d3d_primitive_type = _rd_primitive_quads;
				break;

			default:
				match_assert(
					RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
					682,
					primitive_count==1);

				primitive_count = vertices_per_primitive-2;

				match_assert(
					RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
					686,
					first_primitive_index==0);
				match_assert(
					RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
					687,
					vertices_per_primitive<=RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND);

				d3d_primitive_type = _rd_primitive_triangle_strip;
				break;
		}

		dynamic_vertex_buffer = &dynamic_vertices.buffers[dynamic_vertex_buffer_index];
		vertex_size = rasterizer_geometry_get_vertex_size(dynamic_vertex_buffer->type);
		group = &dynamic_vertices.groups[dynamic_vertex_buffer->type];
		d3d_vertex_buffer = dynamic_vertex_group_get_d3d_vertex_buffer(group);

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			701,
			d3d_vertex_buffer.id);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			704,
			dynamic_vertex_buffer->vertex_start_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			705,
			dynamic_vertex_buffer->vertex_start_index<=group->vertex_count - dynamic_vertex_buffer->vertex_count);

		local_primitive_count = primitive_count;
		if (local_primitive_count>RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND)
		{
			local_primitive_count = RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND;
		}

		draw_primitives_stream(dynamic_vertex_buffer->type, d3d_vertex_buffer, vertex_size, 0);

		HALO_PERF_COUNT(_halo_perf_draws, 1);
		rd_draw(
			d3d_primitive_type,
			first_primitive_index*vertices_per_primitive + dynamic_vertex_buffer->vertex_start_index,
			d3d_primitive_type == _rd_primitive_triangle_strip ?
				local_primitive_count + 2 : vertices_per_primitive*local_primitive_count);

		first_primitive_index += local_primitive_count;
		primitive_count -= local_primitive_count;
	}


	return;
}

void rasterizer_draw_dynamic_triangles_dynamic_vertices(
	long dynamic_triangle_buffer_index,
	long first_triangle_index,
	long triangle_count,
	long dynamic_vertex_buffer_index)
{

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		741,
		global_d3d_device);

	while (triangle_count>0)
	{
		struct dynamic_triangle_buffer *dynamic_triangle_buffer;
		struct dynamic_vertex_buffer *dynamic_vertex_buffer;
		struct dynamic_vertex_group *group;
		rd_buffer d3d_vertex_buffer;
		long vertex_size;
		long local_triangle_count;

		if (dynamic_triangle_buffer_index==NONE)
		{
			break;
		}
		if (dynamic_vertex_buffer_index==NONE)
		{
			break;
		}

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			756,
			dynamic_triangles.d3d_index_buffer.id);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			759,
			dynamic_triangle_buffer_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			760,
			dynamic_triangle_buffer_index<dynamic_triangles.buffer_count);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			761,
			dynamic_vertex_buffer_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			762,
			dynamic_vertex_buffer_index<dynamic_vertices.buffer_count);

		dynamic_vertex_buffer = &dynamic_vertices.buffers[dynamic_vertex_buffer_index];
		dynamic_triangle_buffer = &dynamic_triangles.buffers[dynamic_triangle_buffer_index];
		vertex_size = rasterizer_geometry_get_vertex_size(dynamic_vertex_buffer->type);
		group = &dynamic_vertices.groups[dynamic_vertex_buffer->type];
		d3d_vertex_buffer = dynamic_vertex_group_get_d3d_vertex_buffer(group);

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			773,
			d3d_vertex_buffer.id);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			776,
			dynamic_vertex_buffer->vertex_start_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			777,
			dynamic_vertex_buffer->vertex_start_index<=group->vertex_count - dynamic_vertex_buffer->vertex_count);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			780,
			dynamic_triangle_buffer->triangle_start_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			781,
			triangle_count>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			782,
			triangle_count<=dynamic_triangle_buffer->triangle_count - first_triangle_index);

		local_triangle_count = MIN(triangle_count, RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND);

		draw_primitives_stream(dynamic_vertex_buffer->type, d3d_vertex_buffer, vertex_size, 0);

		rd_set_indices(dynamic_triangles.d3d_index_buffer, 0, 0);

		HALO_PERF_COUNT(_halo_perf_draws, 1);
		rd_draw_indexed(
			_rd_primitive_triangles,
			NUMBER_OF_VERTICES_PER_TRIANGLE*(first_triangle_index + dynamic_triangle_buffer->triangle_start_index),
			NUMBER_OF_VERTICES_PER_TRIANGLE*local_triangle_count,
			dynamic_vertex_buffer->vertex_start_index);

		first_triangle_index += local_triangle_count;
		triangle_count -= local_triangle_count;
	}


	return;
}

void rasterizer_draw_dynamic_triangles_static_vertices(
	long dynamic_triangle_buffer_index,
	long first_triangle_index,
	long triangle_count,
	struct vertex_buffer const *vertex_buffer)
{

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		823,
		global_d3d_device);

	while (triangle_count>0)
	{
		struct dynamic_triangle_buffer *dynamic_triangle_buffer;
		long vertex_size;
		long local_triangle_count;

		if (dynamic_triangle_buffer_index==NONE)
		{
			break;
		}
		if (!vertex_buffer)
		{
			break;
		}
		if (!vertex_buffer->hardware_format)
		{
			break;
		}

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			834,
			dynamic_triangles.d3d_index_buffer.id);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			837,
			dynamic_triangle_buffer_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			838,
			dynamic_triangle_buffer_index<dynamic_triangles.buffer_count);

		dynamic_triangle_buffer = &dynamic_triangles.buffers[dynamic_triangle_buffer_index];
		/* port: a vertex type the tables have (a map's), and no more triangles
		than the dynamic buffer was filled with */
		if (!draw_primitives_vertex_buffer_valid(vertex_buffer) ||
			!draw_primitives_dynamic_triangle_count_valid(dynamic_triangle_buffer, first_triangle_index, &triangle_count))
		{
			break;
		}
		vertex_size = rasterizer_geometry_get_vertex_size(vertex_buffer->type);

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			845,
			dynamic_triangle_buffer->triangle_start_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			846,
			triangle_count>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			847,
			triangle_count<=dynamic_triangle_buffer->triangle_count - first_triangle_index);

		local_triangle_count = triangle_count;
		if (local_triangle_count>RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND)
		{
			local_triangle_count = RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND;
		}

		draw_primitives_stream(
			vertex_buffer->type,
			draw_primitives_hardware_format_buffer(HARDWARE_FORMAT_BITS(vertex_buffer->hardware_format)),
			vertex_size,
			RD_LITTLE_ENDIAN);

		rd_set_indices(dynamic_triangles.d3d_index_buffer, 0, 0);

		HALO_PERF_COUNT(_halo_perf_draws, 1);
		rd_draw_indexed(
			_rd_primitive_triangles,
			NUMBER_OF_VERTICES_PER_TRIANGLE*(first_triangle_index + dynamic_triangle_buffer->triangle_start_index),
			NUMBER_OF_VERTICES_PER_TRIANGLE*local_triangle_count,
			0);

		first_triangle_index += local_triangle_count;
		triangle_count -= local_triangle_count;
	}


	return;
}

void rasterizer_draw_dynamic_triangles_static_vertices2(
	long dynamic_triangle_buffer_index,
	long first_triangle_index,
	long triangle_count,
	struct vertex_buffer const *vertex_buffer0,
	struct vertex_buffer const *vertex_buffer1)
{

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		890,
		global_d3d_device);

	while (triangle_count>0)
	{
		struct dynamic_triangle_buffer *dynamic_triangle_buffer;
		long vertex_size0;
		long vertex_size1;
		long local_triangle_count;

		if (dynamic_triangle_buffer_index==NONE)
		{
			break;
		}
		if (!vertex_buffer0)
		{
			break;
		}
		if (!vertex_buffer0->hardware_format)
		{
			break;
		}
		if (!vertex_buffer1)
		{
			break;
		}
		if (!vertex_buffer1->hardware_format)
		{
			break;
		}

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			903,
			dynamic_triangles.d3d_index_buffer.id);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			906,
			dynamic_triangle_buffer_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			907,
			dynamic_triangle_buffer_index<dynamic_triangles.buffer_count);

		dynamic_triangle_buffer = &dynamic_triangles.buffers[dynamic_triangle_buffer_index];
		/* port: vertex types the tables have (a map's), and no more triangles
		than the dynamic buffer was filled with */
		if (!draw_primitives_vertex_buffer_valid(vertex_buffer0) ||
			!draw_primitives_vertex_buffer_valid(vertex_buffer1) ||
			!draw_primitives_dynamic_triangle_count_valid(dynamic_triangle_buffer, first_triangle_index, &triangle_count))
		{
			break;
		}
		vertex_size0 = rasterizer_geometry_get_vertex_size(vertex_buffer0->type);
		vertex_size1 = rasterizer_geometry_get_vertex_size(vertex_buffer1->type);

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			915,
			dynamic_triangle_buffer->triangle_start_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			916,
			triangle_count>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			917,
			triangle_count<=dynamic_triangle_buffer->triangle_count - first_triangle_index);

		local_triangle_count = MIN(triangle_count, RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND);

		{
			struct rd_stream streams[2];

			csmemset(streams, 0, sizeof(streams));
			streams[0].buffer = draw_primitives_hardware_format_buffer(HARDWARE_FORMAT_BITS(vertex_buffer0->hardware_format));
			streams[0].stride = (uint16_t)vertex_size0;
			streams[0].byte_order = RD_LITTLE_ENDIAN;
			streams[1].buffer = draw_primitives_hardware_format_buffer(HARDWARE_FORMAT_BITS(vertex_buffer1->hardware_format));
			streams[1].stride = (uint16_t)vertex_size1;
			streams[1].byte_order = RD_LITTLE_ENDIAN;
			/* (a lightmap's second stream: the two-stream declaration) */
			rd_set_layout(draw_primitives_layout(
				vertex_buffer1->type == _rasterizer_vertex_type_environment_lightmap_uncompressed ||
				vertex_buffer1->type == _rasterizer_vertex_type_environment_lightmap_compressed ?
					NUMBER_OF_RASTERIZER_VERTEX_TYPES : vertex_buffer0->type));
			rd_set_streams(streams, 2);
		}

		rd_set_indices(dynamic_triangles.d3d_index_buffer, 0, 0);

		HALO_PERF_COUNT(_halo_perf_draws, 1);
		rd_draw_indexed(
			_rd_primitive_triangles,
			NUMBER_OF_VERTICES_PER_TRIANGLE*(first_triangle_index + dynamic_triangle_buffer->triangle_start_index),
			NUMBER_OF_VERTICES_PER_TRIANGLE*local_triangle_count,
			0);

		first_triangle_index += local_triangle_count;
		triangle_count -= local_triangle_count;
	}


	return;
}

void rasterizer_draw_static_triangles_dynamic_vertices(
	struct triangle_buffer const *triangle_buffer,
	long first_triangle_index,
	long triangle_count,
	long dynamic_vertex_buffer_index)
{
	long local_triangle_vertex_indices_offset = 0;

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		963,
		global_d3d_device);

	while (triangle_count>0)
	{
		struct dynamic_vertex_buffer *dynamic_vertex_buffer;
		struct dynamic_vertex_group *group;
		rd_buffer d3d_vertex_buffer;
		long vertex_size;
		long local_triangle_count;

		if (!triangle_buffer)
		{
			break;
		}
		if (!triangle_buffer->hardware_format)
		{
			break;
		}
		if (dynamic_vertex_buffer_index==NONE)
		{
			break;
		}
		/* port: a triangle buffer type the table has, and no more triangles
		than the buffer has (a map's) */
		if (!draw_primitives_triangle_buffer_valid(triangle_buffer, &triangle_count))
		{
			break;
		}

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			977,
			dynamic_triangles.d3d_index_buffer.id);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			980,
			dynamic_vertex_buffer_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			981,
			dynamic_vertex_buffer_index<dynamic_vertices.buffer_count);

		dynamic_vertex_buffer = &dynamic_vertices.buffers[dynamic_vertex_buffer_index];
		vertex_size = rasterizer_geometry_get_vertex_size(dynamic_vertex_buffer->type);
		group = &dynamic_vertices.groups[dynamic_vertex_buffer->type];
		d3d_vertex_buffer = dynamic_vertex_group_get_d3d_vertex_buffer(group);

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			991,
			d3d_vertex_buffer.id);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			994,
			dynamic_vertex_buffer->vertex_start_index>=0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			995,
			dynamic_vertex_buffer->vertex_start_index<=group->vertex_count - dynamic_vertex_buffer->vertex_count);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			998,
			first_triangle_index==0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			999,
			triangle_buffer->type>=0 && triangle_buffer->type<NUMBER_OF_TRIANGLE_BUFFER_TYPES);

		local_triangle_count = triangle_count;
		if (local_triangle_count>RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND)
		{
			local_triangle_count = RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND;
		}

		draw_primitives_stream(dynamic_vertex_buffer->type, d3d_vertex_buffer, vertex_size, 0);

		rd_set_indices(
			draw_primitives_hardware_format_buffer(HARDWARE_FORMAT_BITS(triangle_buffer->hardware_format)),
			0,
			RD_LITTLE_ENDIAN);

		HALO_PERF_COUNT(_halo_perf_draws, 1);
		rd_draw_indexed(
			d3d_primitive_type_table[triangle_buffer->type],
			local_triangle_vertex_indices_offset,
			index_count_table[triangle_buffer->type][0]*local_triangle_count + index_count_table[triangle_buffer->type][1],
			dynamic_vertex_buffer->vertex_start_index);

		triangle_count -= local_triangle_count;

		switch (triangle_buffer->type)
		{
			case _triangle_buffer_type_triangles:
				local_triangle_vertex_indices_offset +=
					NUMBER_OF_VERTICES_PER_TRIANGLE*local_triangle_count;
				break;

			case _triangle_buffer_type_precompiled_strip:
				local_triangle_vertex_indices_offset += local_triangle_count;
				break;

			default:
				match_vassert(
					RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
					1030,
					FALSE,
					"### ERROR unsupported triangle buffer type");
				break;
		}
	}


	return;
}

void rasterizer_draw_static_triangles_static_vertices(
	struct triangle_buffer const *triangle_buffer,
	long first_triangle_index,
	long triangle_count,
	struct vertex_buffer const *vertex_buffer)
{
	long local_triangle_vertex_indices_offset = 0;

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		1063,
		global_d3d_device);

	while (triangle_count>0)
	{
		long vertex_size;
		long local_triangle_count;

		if (!triangle_buffer)
		{
			break;
		}
		if (!triangle_buffer->hardware_format)
		{
			break;
		}
		if (!vertex_buffer)
		{
			break;
		}
		if (!vertex_buffer->hardware_format)
		{
			break;
		}
		/* port: a triangle buffer and vertex type the tables have, and no
		more triangles than the buffer has (a map's) */
		if (!draw_primitives_vertex_buffer_valid(vertex_buffer) ||
			!draw_primitives_triangle_buffer_valid(triangle_buffer, &triangle_count))
		{
			break;
		}

		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			1073,
			dynamic_triangles.d3d_index_buffer.id);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			1078,
			first_triangle_index==0);
		match_assert(
			RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
			1079,
			triangle_buffer->type>=0 && triangle_buffer->type<NUMBER_OF_TRIANGLE_BUFFER_TYPES);

		vertex_size = rasterizer_geometry_get_vertex_size(vertex_buffer->type);

		local_triangle_count = triangle_count;
		if (local_triangle_count>RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND)
		{
			local_triangle_count = RASTERIZER_MAXIMUM_PRIMITIVES_PER_DRAW_COMMAND;
		}

		draw_primitives_stream(
			vertex_buffer->type,
			draw_primitives_hardware_format_buffer(HARDWARE_FORMAT_BITS(vertex_buffer->hardware_format)),
			vertex_size,
			RD_LITTLE_ENDIAN);

		rd_set_indices(
			draw_primitives_hardware_format_buffer(HARDWARE_FORMAT_BITS(triangle_buffer->hardware_format)),
			0,
			RD_LITTLE_ENDIAN);

		HALO_PERF_COUNT(_halo_perf_draws, 1);
		rd_draw_indexed(
			d3d_primitive_type_table[triangle_buffer->type],
			local_triangle_vertex_indices_offset,
			index_count_table[triangle_buffer->type][0]*local_triangle_count + index_count_table[triangle_buffer->type][1],
			0);

		triangle_count -= local_triangle_count;

		switch (triangle_buffer->type)
		{
			case _triangle_buffer_type_triangles:
				local_triangle_vertex_indices_offset +=
					NUMBER_OF_VERTICES_PER_TRIANGLE*local_triangle_count;
				break;

			case _triangle_buffer_type_precompiled_strip:
				local_triangle_vertex_indices_offset += local_triangle_count;
				break;

			default:
				match_vassert(
					RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
					1113,
					FALSE,
					"### ERROR unsupported triangle buffer type");
				break;
		}
	}


	return;
}

void rasterizer_draw(
	struct triangle_buffer const *triangle_buffer,
	long dynamic_triangle_buffer_index,
	long first_triangle_index,
	long triangle_count,
	struct vertex_buffer const *vertex_buffer,
	long dynamic_vertex_buffer_index)
{
	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		1145,
		triangle_buffer || dynamic_triangle_buffer_index!=NONE);
	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		1146,
		!triangle_buffer || dynamic_triangle_buffer_index==NONE);
	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		1149,
		vertex_buffer || dynamic_vertex_buffer_index!=NONE);
	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		1150,
		!vertex_buffer || dynamic_vertex_buffer_index==NONE);
	HALO2(unsigned long h2_reflected_draw_begin(boolean); void h2_reflected_draw_end(unsigned long); unsigned long h2_cull = h2_reflected_draw_begin(vertex_buffer && (vertex_buffer->type==_rasterizer_vertex_type_model_compressed || vertex_buffer->type==_rasterizer_vertex_type_model_uncompressed)); /* port: a left hand's reflected gun (h2_dual_fp.c) */)
	if (triangle_buffer)
	{
		if (vertex_buffer)
		{
			rasterizer_draw_static_triangles_static_vertices(
				triangle_buffer,
				first_triangle_index,
				triangle_count,
				vertex_buffer);
		}
		else
		{
			rasterizer_draw_static_triangles_dynamic_vertices(
				triangle_buffer,
				first_triangle_index,
				triangle_count,
				dynamic_vertex_buffer_index);
		}
	}
	else
	{
		if (vertex_buffer)
		{
			rasterizer_draw_dynamic_triangles_static_vertices(
				dynamic_triangle_buffer_index,
				first_triangle_index,
				triangle_count,
				vertex_buffer);
		}
		else
		{
			rasterizer_draw_dynamic_triangles_dynamic_vertices(
				dynamic_triangle_buffer_index,
				first_triangle_index,
				triangle_count,
				dynamic_vertex_buffer_index);
		}
	}

	HALO2(h2_reflected_draw_end(h2_cull);)
	return;
}

/* ---------- private code */

/* a static buffer's handle: what its hardware format holds
(rasterizer_xbox_hardware_geometry.c) */
static rd_buffer draw_primitives_hardware_format_buffer(
	uintptr_t hardware_format_bits)
{
	rd_buffer buffer;

	buffer.id = (uint32_t)hardware_format_bits;

	return buffer;
}

/* the layout a vertex type's vertices are drawn with: its vertex shader
declaration's elements (rasterizer_xbox_vertex_shaders_initialize.c), made
once for each declaration at its first draw; NUMBER_OF_RASTERIZER_VERTEX_TYPES,
an environment's with a lightmap's in a second stream. A lightmap's alone, the
dynamic lit vertices (never drawn) and the uncompressed environment and model
(compressed before they're drawn; no declaration reads them) have none, so a
native backend refuses a stray draw of one rather than misread it.
tools/test_render_device_calltrace.py checks each against its declaration */
static DRAW_PRIMITIVES_NOINLINE rd_layout draw_primitives_layout(
	short vertex_type)
{
	enum
	{
		_layout_environment,
		_layout_environment_lightmap,
		_layout_model,
		_layout_unlit,
		_layout_screen,
		_layout_debug,
		_layout_decal,
		_layout_detail_object,
		NUMBER_OF_DRAW_PRIMITIVES_LAYOUTS
	};
	static struct rd_vertex_element const elements[] =
	{
		/* environment: position, normal, binormal, tangent, texture coordinates */
		{ 0, 0, _rd_vertex_float3, 0, 0, 0 },
		{ 1, 0, _rd_vertex_normpacked3, 0, 12, 0 },
		{ 2, 0, _rd_vertex_normpacked3, 0, 16, 0 },
		{ 3, 0, _rd_vertex_normpacked3, 0, 20, 0 },
		{ 4, 0, _rd_vertex_float2, 0, 24, 0 },
		/* environment, and its lightmap's normal and coordinates in stream 1 */
		{ 0, 0, _rd_vertex_float3, 0, 0, 0 },
		{ 1, 0, _rd_vertex_normpacked3, 0, 12, 0 },
		{ 2, 0, _rd_vertex_normpacked3, 0, 16, 0 },
		{ 3, 0, _rd_vertex_normpacked3, 0, 20, 0 },
		{ 4, 0, _rd_vertex_float2, 0, 24, 0 },
		{ 7, 1, _rd_vertex_normpacked3, 0, 0, 0 },
		{ 8, 1, _rd_vertex_short2n, 0, 4, 0 },
		/* model: position, normal, binormal, tangent, texture coordinates,
		node indices, node weight */
		{ 0, 0, _rd_vertex_float3, 0, 0, 0 },
		{ 1, 0, _rd_vertex_normpacked3, 0, 12, 0 },
		{ 2, 0, _rd_vertex_normpacked3, 0, 16, 0 },
		{ 3, 0, _rd_vertex_normpacked3, 0, 20, 0 },
		{ 4, 0, _rd_vertex_short2n, 0, 24, 0 },
		{ 5, 0, _rd_vertex_ubyte2n, 0, 28, 0 },
		{ 6, 0, _rd_vertex_short1n, 0, 30, 0 },
		/* unlit: position, texture coordinates, color */
		{ 0, 0, _rd_vertex_float3, 0, 0, 0 },
		{ 4, 0, _rd_vertex_float2, 0, 12, 0 },
		{ 9, 0, _rd_vertex_color, 0, 20, 0 },
		/* screen: position, texture coordinates, color */
		{ 0, 0, _rd_vertex_float2, 0, 0, 0 },
		{ 4, 0, _rd_vertex_float2, 0, 8, 0 },
		{ 9, 0, _rd_vertex_color, 0, 16, 0 },
		/* debug: position, color */
		{ 0, 0, _rd_vertex_float3, 0, 0, 0 },
		{ 9, 0, _rd_vertex_color, 0, 12, 0 },
		/* decal: position, texture coordinates */
		{ 0, 0, _rd_vertex_float3, 0, 0, 0 },
		{ 4, 0, _rd_vertex_short2n, 0, 12, 0 },
		/* detail object: position, color, sprite */
		{ 0, 0, _rd_vertex_ubyte3n, 0, 0, 0 },
		{ 9, 0, _rd_vertex_ubyte3n, 0, 3, 0 },
		{ 8, 0, _rd_vertex_short1, 0, 6, 0 },
	};
	static uint8_t const firsts[NUMBER_OF_DRAW_PRIMITIVES_LAYOUTS] = { 0, 5, 12, 19, 22, 25, 27, 29 };
	static uint8_t const counts[NUMBER_OF_DRAW_PRIMITIVES_LAYOUTS] = { 5, 7, 7, 3, 3, 2, 2, 3 };
	/* (each vertex type's; and past them, the environment's with a lightmap) */
	static signed char const vertex_type_layouts[NUMBER_OF_RASTERIZER_VERTEX_TYPES + 1] =
	{
		NONE, _layout_environment, NONE, NONE, NONE, _layout_model,
		_layout_unlit, NONE, _layout_screen, _layout_debug, _layout_decal, _layout_detail_object,
		_layout_environment_lightmap
	};
	static rd_layout layouts[NUMBER_OF_DRAW_PRIMITIVES_LAYOUTS];
	rd_layout none = { 0 };
	short index = VALID_INDEX(vertex_type, NUMBER_OF_RASTERIZER_VERTEX_TYPES + 1) ?
		vertex_type_layouts[vertex_type] : NONE;

	if (index == NONE)
	{
		return none;
	}
	if (!layouts[index].id)
	{
		layouts[index] = rd_layout_make(elements + firsts[index], counts[index]);
	}

	return layouts[index];
}

/* stream 0: a buffer, from its start, with its vertex type's layout */
static DRAW_PRIMITIVES_NOINLINE void draw_primitives_stream(
	short vertex_type,
	rd_buffer buffer,
	long vertex_size,
	uint32_t byte_order)
{
	struct rd_stream stream;

	rd_set_layout(draw_primitives_layout(vertex_type));

	stream.buffer = buffer;
	stream.offset = 0;
	stream.stride = (uint16_t)vertex_size;
	stream.byte_order = (uint8_t)byte_order;
	stream.pad = 0;
	rd_set_streams(&stream, 1);

	return;
}

/* port: a map's buffer with a type past the tables or more triangles than
it has; said once */
static void draw_primitives_data_error(
	char const *problem)
{
	static boolean reported = FALSE;

	if (!reported)
	{
		error(_error_silent, "### ERROR a draw has a bad %s; it is cut short", problem);
		reported = TRUE;
	}

	return;
}

static boolean draw_primitives_vertex_buffer_valid(
	struct vertex_buffer const *vertex_buffer)
{
	if (VALID_INDEX(vertex_buffer->type, NUMBER_OF_RASTERIZER_VERTEX_TYPES))
	{
		return TRUE;
	}
	draw_primitives_data_error("vertex buffer type");

	return FALSE;
}

/* (the static draws start at triangle 0) */
static boolean draw_primitives_triangle_buffer_valid(
	struct triangle_buffer const *triangle_buffer,
	long *triangle_count)
{
	if (!VALID_INDEX(triangle_buffer->type, NUMBER_OF_TRIANGLE_BUFFER_TYPES))
	{
		draw_primitives_data_error("triangle buffer type");
		return FALSE;
	}
	if (*triangle_count>triangle_buffer->count)
	{
		draw_primitives_data_error("triangle count");
		*triangle_count = triangle_buffer->count;
	}

	return *triangle_count>0;
}

static boolean draw_primitives_dynamic_triangle_count_valid(
	struct dynamic_triangle_buffer const *dynamic_triangle_buffer,
	long first_triangle_index,
	long *triangle_count)
{
	long available_count = dynamic_triangle_buffer->triangle_count - first_triangle_index;

	if (first_triangle_index<0 || *triangle_count>available_count)
	{
		draw_primitives_data_error("dynamic triangle count");
		*triangle_count = first_triangle_index<0 ? 0 : available_count;
	}

	return *triangle_count>0;
}

static rd_buffer dynamic_vertex_group_get_d3d_vertex_buffer(
	struct dynamic_vertex_group const *group)
{
	rd_buffer d3d_vertex_buffer;

	match_assert(
		RASTERIZER_XBOX_DRAW_PRIMITIVES_FILE,
		504,
		group);

	if (group==&dynamic_vertices.groups[_rasterizer_vertex_type_dynamic_unlit] &&
		TEST_FLAG(rasterizer_globals.fps_accumulation_frame_index, 0))
	{
		d3d_vertex_buffer = aux_dynamic_unlit_vb;
	}
	else
	{
		d3d_vertex_buffer = group->d3d_vertex_buffer;
	}

	return d3d_vertex_buffer;
}
