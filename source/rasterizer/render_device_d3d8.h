/*
RENDER_DEVICE_D3D8.H

The transitional backend of render_device.h (docs/renderer/DESIGN.md,
Migration): its calls made as the game's own Direct3D 8 calls. A calling
file that has moved onto the interface includes this instead of
render_device.h, and its draws go where they went before:

- on the original Xbox, to the Xbox's Direct3D 8, every call static inline:
  the same calls the file made before, at no cost, and no memory but one
  small frame memory ring and layout table for all moved files
  (render_device_d3d8.c);
- everywhere else, to the Direct3D 8 front end (d3d8_gl.c) and the backend
  under it (bgfx, OpenGL, a console's), as the files not yet moved draw.

So a moved file's state and the state the game's other files set (the
blend function, textures, vertex and pixel shaders, all in
rasterizer_xbox.c until it moves) meet on one device, as they did. A moved
file writes exactly the states it wrote before: the parts setters (1.1,
1.2 and 1.4) write only the parts named, so nothing it didn't set is changed for
the draws after it. The
native backends, with the Direct3D 8 front end turned around onto them,
come once rasterizer_xbox.c has moved.

A call this backend has no Direct3D 8 form for yet logs an error and does
nothing (targets, passes, programs, ring buffers, textures where they
are): the files that need them move later, with them. A visibility test is
the Xbox's, its slot the test's index.

A texture is the Direct3D 8 texture the game's files not yet moved bind
(rasterizer_xbox.c, a bitmap's hardware format): its handle is the value a
bitmap's hardware format holds, the texture's Xbox address (xbox_pointer
reads it), and only the textures the backend keeps the texels of (the
Xbox's managed ones) are made here.

Included before render_device.h, and before anything that includes it.
*/

#ifndef RENDER_DEVICE_H

#define RD_BACKEND_HEADER "rasterizer/render_device_d3d8.h"
#define RD_BACKEND_MINOR 9
#include "rasterizer/render_device.h"

#elif !defined(RENDER_DEVICE_D3D8_H)
#define RENDER_DEVICE_D3D8_H

#ifndef RD_BACKEND_HEADER
#error "render_device_d3d8.h goes before render_device.h"
#endif

#include <string.h>
#include <xtl.h>
#include "cseries/errors.h"
#include "cseries/xbox_address.h"

_Static_assert(RD_INTERFACE_MAJOR == 1 && RD_INTERFACE_MINOR >= 9, "render_device.h changed: see its history");
_Static_assert(D3DRS_PSALPHAINPUTS0 == 0 && D3DRS_PS_MAX == RD_PIXEL_WORDS, "the pixel words are the pixel shader render states");
/* (54, the texture modes' word, is the one number in that range that is no
pixel shader state: the Xbox's is D3DRS_PSTEXTUREMODES, further on) */
_Static_assert(D3DRS_PSCOMBINERCOUNT == RD_PIXEL_WORD_TEXTURE_MODES - 1 &&
	D3DRS_PSDOTMAPPING == RD_PIXEL_WORD_TEXTURE_MODES + 1 && D3DRS_PSTEXTUREMODES >= RD_PIXEL_WORDS,
	"the texture modes' word is D3DRS_PSTEXTUREMODES");
_Static_assert(D3DCUBEMAP_FACE_POSITIVE_X == _rd_cube_face_positive_x && D3DCUBEMAP_FACE_NEGATIVE_X == _rd_cube_face_negative_x &&
	D3DCUBEMAP_FACE_POSITIVE_Y == _rd_cube_face_positive_y && D3DCUBEMAP_FACE_NEGATIVE_Y == _rd_cube_face_negative_y &&
	D3DCUBEMAP_FACE_POSITIVE_Z == _rd_cube_face_positive_z && D3DCUBEMAP_FACE_NEGATIVE_Z == _rd_cube_face_negative_z,
	"the cube faces are the Xbox's");

extern D3DDevice *global_d3d_device;

/* (the game's, in rasterizer_xbox_errors.c: a failed call's line in the log) */
void rasterizer_error(long error_result, char const *format, ...);

/* frame memory: a ring the size of the largest draw a moved file makes from
it. Every draw from it is made at once (rd_draw replays it as the game's
immediate mode), so it only has to hold one draw, and it wraps: unlike the
interface's frame memory, what rd_frame_alloc gives is valid only until the
next allocation, not for RD_FRAMES_IN_FLIGHT frames. The largest: a text
character (four vertices, 96 bytes on a 64-bit build), and with the
developer's debug tools, a debug line strip (rasterizer_xbox_debug.c, 12
bytes a point: the profile graph's, up to 512 points), with room to spare.
A console's build leaves the debug tools out, profile graph included, and
its ring holds a strip of 21 points; a longer one isn't drawn (and logs) */
#ifdef HALO_CONSOLE_NO_DEBUG_TOOLS
#define RD_D3D8_FRAME_BYTES 256
#else
#define RD_D3D8_FRAME_BYTES 8192
#endif
/* the layouts the moved files make, their elements one after another: as
many as they make between them (each makes its own once; the dynamic
geometry one for each vertex declaration it draws), with room to spare,
sized once for the groups still to move (tools/test_render_device_calltrace.py
sums them) */
#define RD_D3D8_LAYOUTS 32
#define RD_D3D8_LAYOUT_ELEMENTS 128

struct rd_d3d8_state
{
	unsigned char frame[RD_D3D8_FRAME_BYTES];
	uint32_t frame_used;
	struct rd_vertex_element elements[RD_D3D8_LAYOUT_ELEMENTS];
	uint8_t layout_first[RD_D3D8_LAYOUTS], layout_counts[RD_D3D8_LAYOUTS];
	uint32_t layout_count, element_count, layout;
	struct rd_stream stream;
	/* (the indices rd_set_indices named, set with the draw's base) */
	rd_buffer indices;
};

/* (one for every moved file: render_device_d3d8.c) */
extern struct rd_d3d8_state rd_d3d8;

/* (render_device_d3d8.c: one copy of its line for every moved file) */
void rd_d3d8_unsupported(const char *call);

static inline DWORD rd_d3d8_float_word(float value)
{
	DWORD word;

	memcpy(&word, &value, sizeof(word));
	return word;
}

static inline void rd_d3d8_state(D3DRENDERSTATETYPE state, DWORD value)
{
	IDirect3DDevice8_SetRenderState(global_d3d_device, state, value);
}

static inline void rd_d3d8_stage_state(uint32_t stage, D3DTEXTURESTAGESTATETYPE state, DWORD value)
{
	IDirect3DDevice8_SetTextureStageState(global_d3d_device, stage, state, value);
}

/* ---------- the frame */

RD_API void rd_capabilities_get(struct rd_capabilities *capabilities)
{
	memset(capabilities, 0, sizeof(*capabilities));
	capabilities->size = RD_SIZE(struct rd_capabilities);
}

RD_API void rd_frame_begin(void)
{
	rd_d3d8.frame_used = 0;
}

RD_API void rd_frame_end(rd_target picture, uint32_t output)
{
	(void)picture;
	(void)output;
	rd_d3d8_unsupported("rd_frame_end");
}

/* (render_device_d3d8.c, one copy for every moved file) */
void *rd_d3d8_frame_alloc(uint32_t bytes, uint32_t *offset);
rd_layout rd_d3d8_layout_make(const struct rd_vertex_element *elements, uint32_t count);

RD_API void *rd_frame_alloc(uint32_t bytes, uint32_t *offset)
{
	return rd_d3d8_frame_alloc(bytes, offset);
}

/* ---------- buffers, layouts, textures, targets, programs */

/* A handle: what a Direct3D 8 resource's Xbox-layout field holds for it
(a bitmap's or a buffer's hardware format), the resource's Xbox address on
a 64-bit build and its pointer on a 32-bit one; xbox_pointer reads it */
static inline uint32_t rd_d3d8_handle(void *pointer)
{
#ifdef HALO_64BIT
	return xbox_address(pointer);
#else
	return (uint32_t)(uintptr_t)pointer;
#endif
}

/* A static buffer: made write-only in the managed pool (16-bit indices), as
rasterizer_vertex_buffer_new and rasterizer_triangle_buffer_new made them,
none if that fails; its data, if given, written through rd_buffer_map and
rd_buffer_unmap. A ring: made dynamic and write-only in the default pool,
as the game's dynamic buffers were (rasterizer_xbox_draw_primitives.c, the
detail objects'), and written through rd_buffer_map_as. A failed call's
line goes to the log, as it did */
RD_API rd_buffer rd_buffer_make(uint32_t kind, uint32_t use, uint32_t bytes, const void *data)
{
	rd_buffer buffer = { 0 };
	void *made = NULL;
	void *mapped;
	long result;

	if (kind != _rd_buffer_static && kind != _rd_buffer_ring)
	{
		rd_d3d8_unsupported("rd_buffer_make (a buffer kind)");
		return buffer;
	}
	switch (use)
	{
	case _rd_buffer_vertices:
		if (kind == _rd_buffer_ring)
		{
			result = IDirect3DDevice8_CreateVertexBuffer(global_d3d_device, bytes, D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY,
				0, D3DPOOL_DEFAULT, (D3DVertexBuffer **)&made);
			if (result < 0)
				rasterizer_error(result, "IDirect3DDevice8_CreateVertexBuffer(global_d3d_device, bytes, RASTERIZER_DYNAMIC_BUFFER_USAGE, 0, RASTERIZER_DYNAMIC_BUFFER_POOL, &d3d_vertex_buffer)");
			break;
		}
		result = IDirect3DDevice8_CreateVertexBuffer(global_d3d_device, bytes, D3DUSAGE_WRITEONLY, 0,
			D3DPOOL_MANAGED, (D3DVertexBuffer **)&made);
		if (result < 0)
			rasterizer_error(result, "IDirect3DDevice8_CreateVertexBuffer(global_d3d_device, buffer_size, RASTERIZER_STATIC_BUFFER_USAGE, 0, RASTERIZER_STATIC_BUFFER_POOL, &d3d_vertex_buffer)");
		break;
	case _rd_buffer_indices16:
		if (kind == _rd_buffer_ring)
		{
			result = IDirect3DDevice8_CreateIndexBuffer(global_d3d_device, bytes, D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY,
				D3DFMT_INDEX16, D3DPOOL_DEFAULT, (D3DIndexBuffer **)&made);
			if (result < 0)
				rasterizer_error(result, "IDirect3DDevice8_CreateIndexBuffer(global_d3d_device, bytes, RASTERIZER_DYNAMIC_BUFFER_USAGE, D3DFMT_INDEX16, RASTERIZER_DYNAMIC_BUFFER_POOL, &d3d_index_buffer)");
			break;
		}
		result = IDirect3DDevice8_CreateIndexBuffer(global_d3d_device, bytes, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16,
			D3DPOOL_MANAGED, (D3DIndexBuffer **)&made);
		if (result < 0)
			rasterizer_error(result, "IDirect3DDevice8_CreateIndexBuffer(global_d3d_device, buffer_size, RASTERIZER_STATIC_BUFFER_USAGE, D3DFMT_INDEX16, RASTERIZER_STATIC_BUFFER_POOL, &d3d_index_buffer)");
		break;
	default:
		rd_d3d8_unsupported("rd_buffer_make (a buffer use)");
		return buffer;
	}
	buffer.id = rd_d3d8_handle(result < 0 ? NULL : made);
	if (buffer.id && data)
	{
		if (!rd_buffer_map(buffer, use, 0, bytes, &mapped))
			return buffer;
		memcpy(mapped, data, bytes);
		rd_buffer_unmap(buffer, use);
	}
	return buffer;
}

RD_API void rd_buffer_update(rd_buffer buffer, uint32_t offset, uint32_t bytes, const void *data)
{
	(void)buffer; (void)offset; (void)bytes; (void)data;
	rd_d3d8_unsupported("rd_buffer_update");
}

/* (a vertex or index buffer's Release, which both are) */
RD_API void rd_buffer_free(rd_buffer buffer)
{
	if (buffer.id)
		D3DResource_Release((D3DResource *)xbox_pointer(buffer.id));
}

/* The buffer locked from offset with how as its lock flags (the interface's
_rd_map_* are the Xbox's: no flags, which waits, or D3DLOCK_READONLY, which
doesn't): its pointer is what the lock gave. Unlocked by rd_buffer_unmap */
RD_API int rd_buffer_map_as(rd_buffer buffer, uint32_t use, uint32_t offset, uint32_t bytes, uint32_t how,
	void **data)
{
	BYTE *locked = NULL;

	switch (use)
	{
	case _rd_buffer_vertices:
		IDirect3DVertexBuffer8_Lock((D3DVertexBuffer *)xbox_pointer(buffer.id), offset, bytes, &locked, how);
		break;
	case _rd_buffer_indices16:
		IDirect3DIndexBuffer8_Lock((D3DIndexBuffer *)xbox_pointer(buffer.id), offset, bytes, &locked, how);
		break;
	default:
		rd_d3d8_unsupported("rd_buffer_map (a buffer use)");
		break;
	}
	*data = locked;
	return locked != NULL;
}

/* (with no flags, as the game's static buffers were locked) */
RD_API int rd_buffer_map(rd_buffer buffer, uint32_t use, uint32_t offset, uint32_t bytes, void **data)
{
	return rd_buffer_map_as(buffer, use, offset, bytes, _rd_map_discard, data);
}

/* (render_device_d3d8.c: its header made once for every moved file) */
rd_buffer rd_d3d8_buffer_register(uint32_t use, void *memory);

/* A vertex buffer over the caller's memory: a Direct3D 8 header made in
the game's heap, its data the memory's address, and registered there, as
rasterizer_xbox_decals.c made its vertex cache's. Its handle is the
header's, which rd_buffer_free releases: the header itself is never freed
(Direct3D 8 frees only what it made), as the decals' never was, and the
memory stays the game's */
RD_API rd_buffer rd_buffer_register(uint32_t use, void *memory, uint32_t bytes)
{
	(void)bytes;
	return rd_d3d8_buffer_register(use, memory);
}

/* (a failed unlock's line goes to the log as it did) */
RD_API int rd_buffer_unmap(rd_buffer buffer, uint32_t use)
{
	long result;

	switch (use)
	{
	case _rd_buffer_vertices:
		result = IDirect3DVertexBuffer8_Unlock((D3DVertexBuffer *)xbox_pointer(buffer.id));
		if (result < 0)
			rasterizer_error(result, "IDirect3DVertexBuffer8_Unlock(d3d_vertex_buffer)");
		break;
	case _rd_buffer_indices16:
		result = IDirect3DIndexBuffer8_Unlock((D3DIndexBuffer *)xbox_pointer(buffer.id));
		if (result < 0)
			rasterizer_error(result, "IDirect3DIndexBuffer8_Unlock(d3d_index_buffer)");
		break;
	default:
		rd_d3d8_unsupported("rd_buffer_unmap (a buffer use)");
		return 0;
	}
	return result >= 0;
}

RD_API int rd_ring_write(rd_buffer ring, uint32_t bytes, struct rd_ring_space *space)
{
	(void)ring; (void)bytes; (void)space;
	return 0;
}

RD_API rd_layout rd_layout_make(const struct rd_vertex_element *elements, uint32_t count)
{
	return rd_d3d8_layout_make(elements, count);
}

static inline rd_texture rd_d3d8_texture(void *pointer)
{
	rd_texture texture;

	texture.id = rd_d3d8_handle(pointer);
	return texture;
}

/* Only a texture the backend keeps the texels of (texels NULL): made in the
managed pool, with the Halo bitmap format's Direct3D 8 format, as
rasterizer_bitmap_new made them. A failed call's line goes to the log as it
did */
RD_API rd_texture rd_texture_register(const struct rd_texture_source *source)
{
	static D3DFORMAT const formats[NUMBER_OF_RD_TEXTURE_FORMATS - 1] =
	{
		D3DFMT_A8, D3DFMT_L8, D3DFMT_AL8, D3DFMT_A8L8, D3DFMT_UNKNOWN, D3DFMT_UNKNOWN, D3DFMT_R5G6B5,
		D3DFMT_UNKNOWN, D3DFMT_A1R5G5B5, D3DFMT_A4R4G4B4, D3DFMT_X8R8G8B8, D3DFMT_A8R8G8B8, D3DFMT_UNKNOWN,
		D3DFMT_UNKNOWN, D3DFMT_DXT1, D3DFMT_DXT3, D3DFMT_DXT5, D3DFMT_P8,
	};
	void *made = NULL;
	long result;

	if (source->texels || source->format >= NUMBER_OF_RD_TEXTURE_FORMATS - 1)
	{
		rd_d3d8_unsupported("rd_texture_register (but one it keeps the texels of, in a Halo bitmap format)");
		return rd_d3d8_texture(NULL);
	}
	switch (source->kind)
	{
	case _rd_texture_2d:
		result = IDirect3DDevice8_CreateTexture(global_d3d_device, source->width, source->height, source->levels,
			0, formats[source->format], D3DPOOL_MANAGED, (IDirect3DTexture8 **)&made);
		if (result < 0)
			rasterizer_error(result, "IDirect3DDevice8_CreateTexture(global_d3d_device, bitmap->width, bitmap->height, bitmap->mipmap_count+1, 0, rasterizer_bitmap_format_table[bitmap->format], D3DPOOL_MANAGED, &(IDirect3DTexture8*)bitmap->hardware_format)");
		break;
	case _rd_texture_volume:
		result = IDirect3DDevice8_CreateVolumeTexture(global_d3d_device, source->width, source->height,
			source->depth, source->levels, 0, formats[source->format], D3DPOOL_MANAGED,
			(IDirect3DVolumeTexture8 **)&made);
		if (result < 0)
			rasterizer_error(result, "IDirect3DDevice8_CreateVolumeTexture(global_d3d_device, bitmap->width, bitmap->height, bitmap->depth, bitmap->mipmap_count+1, 0, rasterizer_bitmap_format_table[bitmap->format], D3DPOOL_MANAGED, &(IDirect3DVolumeTexture8*)bitmap->hardware_format)");
		break;
	case _rd_texture_cube:
		result = IDirect3DDevice8_CreateCubeTexture(global_d3d_device, source->width, source->levels, 0,
			formats[source->format], D3DPOOL_MANAGED, (IDirect3DCubeTexture8 **)&made);
		if (result < 0)
			rasterizer_error(result, "IDirect3DDevice8_CreateCubeTexture(global_d3d_device, bitmap->width, bitmap->mipmap_count+1, 0, rasterizer_bitmap_format_table[bitmap->format], D3DPOOL_MANAGED, &(IDirect3DCubeTexture8*)bitmap->hardware_format)");
		break;
	default:
		rd_d3d8_unsupported("rd_texture_register (a texture kind)");
		return rd_d3d8_texture(NULL);
	}
	return rd_d3d8_texture(result < 0 ? NULL : made);
}

RD_API void rd_texture_written(rd_texture texture, uint32_t level, uint32_t first_row, uint32_t last_row)
{
	(void)texture; (void)level; (void)first_row; (void)last_row;
	rd_d3d8_unsupported("rd_texture_written");
}

RD_API void rd_texture_free(rd_texture texture)
{
	if (texture.id)
		IDirect3DBaseTexture8_Release((IDirect3DBaseTexture8 *)xbox_pointer(texture.id));
}

/* A level locked and unlocked as rasterizer_bitmap_changed did: the whole
level, D3DLOCK_NOOVERWRITE */
RD_API int rd_texture_map(rd_texture texture, uint32_t kind, uint32_t face, uint32_t level,
	struct rd_texture_mapping *mapping)
{
	D3DLOCKED_RECT rectangle;
	D3DLOCKED_BOX box;
	long result;

	switch (kind)
	{
	case _rd_texture_2d:
		result = IDirect3DTexture8_LockRect((IDirect3DTexture8 *)xbox_pointer(texture.id), level, &rectangle, NULL,
			D3DLOCK_NOOVERWRITE);
		break;
	case _rd_texture_cube:
		result = IDirect3DCubeTexture8_LockRect((IDirect3DCubeTexture8 *)xbox_pointer(texture.id),
			(D3DCUBEMAP_FACES)face, level, &rectangle, NULL, D3DLOCK_NOOVERWRITE);
		break;
	case _rd_texture_volume:
		result = IDirect3DVolumeTexture8_LockBox((IDirect3DVolumeTexture8 *)xbox_pointer(texture.id), level, &box,
			NULL, D3DLOCK_NOOVERWRITE);
		if (result >= 0)
		{
			mapping->row_bytes = box.RowPitch;
			mapping->slice_bytes = box.SlicePitch;
			mapping->texels = box.pBits;
		}
		return result >= 0;
	default:
		rd_d3d8_unsupported("rd_texture_map (a texture kind)");
		return 0;
	}
	if (result >= 0)
	{
		mapping->row_bytes = rectangle.Pitch;
		mapping->slice_bytes = 0;
		mapping->texels = rectangle.pBits;
	}
	return result >= 0;
}

RD_API int rd_texture_unmap(rd_texture texture, uint32_t kind, uint32_t face, uint32_t level)
{
	switch (kind)
	{
	case _rd_texture_2d:
		return IDirect3DTexture8_UnlockRect((IDirect3DTexture8 *)xbox_pointer(texture.id), level) >= 0;
	case _rd_texture_cube:
		return IDirect3DCubeTexture8_UnlockRect((IDirect3DCubeTexture8 *)xbox_pointer(texture.id),
			(D3DCUBEMAP_FACES)face, level) >= 0;
	case _rd_texture_volume:
		return IDirect3DVolumeTexture8_UnlockBox((IDirect3DVolumeTexture8 *)xbox_pointer(texture.id), level) >= 0;
	default:
		rd_d3d8_unsupported("rd_texture_unmap (a texture kind)");
		return 0;
	}
}

RD_API rd_target rd_target_make(const struct rd_target_description *description)
{
	rd_target none = { 0 };

	(void)description;
	rd_d3d8_unsupported("rd_target_make");
	return none;
}

RD_API rd_texture rd_target_texture(rd_target target)
{
	rd_texture none = { 0 };

	(void)target;
	rd_d3d8_unsupported("rd_target_texture");
	return none;
}

RD_API void rd_target_resolve(rd_target target, const struct rd_resolve *resolve)
{
	(void)target; (void)resolve;
	rd_d3d8_unsupported("rd_target_resolve");
}

RD_API void rd_target_copy(rd_target from, rd_target to, const uint16_t rectangle[4], const uint16_t at[2])
{
	(void)from; (void)to; (void)rectangle; (void)at;
	rd_d3d8_unsupported("rd_target_copy");
}

RD_API void rd_target_read(rd_target target, const uint16_t rectangle[4], uint32_t slot)
{
	(void)target; (void)rectangle; (void)slot;
	rd_d3d8_unsupported("rd_target_read");
}

RD_API int rd_target_read_result(uint32_t slot, void *pixels, uint32_t bytes)
{
	(void)slot; (void)pixels; (void)bytes;
	return 0;
}

RD_API void rd_target_free(rd_target target)
{
	(void)target;
	rd_d3d8_unsupported("rd_target_free");
}

RD_API rd_vertex_program rd_vertex_program_make(const struct rd_vertex_program_source *source)
{
	rd_vertex_program none = { 0 };

	(void)source;
	rd_d3d8_unsupported("rd_vertex_program_make");
	return none;
}

RD_API void rd_vertex_program_free(rd_vertex_program program)
{
	(void)program;
	rd_d3d8_unsupported("rd_vertex_program_free");
}

RD_API rd_pixel_program rd_pixel_program_make(const uint32_t *words)
{
	rd_pixel_program none = { 0 };

	(void)words;
	rd_d3d8_unsupported("rd_pixel_program_make");
	return none;
}

RD_API void rd_pixel_program_free(rd_pixel_program program)
{
	(void)program;
	rd_d3d8_unsupported("rd_pixel_program_free");
}

/* ---------- passes */

RD_API void rd_pass_begin(const struct rd_pass_description *description)
{
	(void)description;
	rd_d3d8_unsupported("rd_pass_begin");
}

RD_API void rd_pass_end(void)
{
	rd_d3d8_unsupported("rd_pass_end");
}

RD_API void rd_clear(uint32_t flags, const uint16_t *rectangles, uint32_t rectangle_count, uint32_t color,
	float depth, uint32_t stencil)
{
	(void)flags; (void)rectangles; (void)rectangle_count; (void)color; (void)depth; (void)stencil;
	rd_d3d8_unsupported("rd_clear");
}

RD_API void rd_set_viewport(uint16_t x, uint16_t y, uint16_t width, uint16_t height, float minimum_z,
	float maximum_z)
{
	D3DVIEWPORT8 viewport;

	viewport.X = x;
	viewport.Y = y;
	viewport.Width = width;
	viewport.Height = height;
	viewport.MinZ = minimum_z;
	viewport.MaxZ = maximum_z;
	IDirect3DDevice8_SetViewport(global_d3d_device, &viewport);
}

RD_API void rd_set_scissor(int enabled, const uint16_t rectangle[4])
{
	(void)enabled; (void)rectangle;
	rd_d3d8_unsupported("rd_set_scissor");
}

RD_API void rd_post(uint32_t step, rd_target target)
{
	(void)step; (void)target;
	rd_d3d8_unsupported("rd_post");
}

/* ---------- the pipeline's state, as the game's render and texture stage
states (the interface's values are the Xbox's) */

RD_API void rd_set_vertex_program(rd_vertex_program program)
{
	(void)program;
	rd_d3d8_unsupported("rd_set_vertex_program");
}

RD_API void rd_set_pixel_program(rd_pixel_program program)
{
	(void)program;
	rd_d3d8_unsupported("rd_set_pixel_program");
}

/* A word is the Xbox's pixel shader render state of its number (D3DRS_PS*,
D3DPIXELSHADERDEF's order), written as the game wrote it over the pixel
shader it set; the texture modes' is D3DRS_PSTEXTUREMODES */
RD_API void rd_set_pixel_word(uint32_t word, uint32_t value)
{
	if (word == RD_PIXEL_WORD_TEXTURE_MODES)
		rd_d3d8_state(D3DRS_PSTEXTUREMODES, value);
	else if (word < RD_PIXEL_WORDS)
		rd_d3d8_state((D3DRENDERSTATETYPE)(D3DRS_PSALPHAINPUTS0 + word), value);
	else
		rd_d3d8_unsupported("rd_set_pixel_word (past the pixel shader's words)");
}

RD_API void rd_set_layout(rd_layout layout)
{
	rd_d3d8.layout = layout.id;
}

RD_API void rd_set_blend_parts(uint32_t parts, int enabled, uint32_t source, uint32_t destination,
	uint32_t operation)
{
	if (parts & _rd_blend_enable_bit)
		rd_d3d8_state(D3DRS_ALPHABLENDENABLE, enabled != 0);
	if (parts & _rd_blend_source_bit)
		rd_d3d8_state(D3DRS_SRCBLEND, source);
	if (parts & _rd_blend_destination_bit)
		rd_d3d8_state(D3DRS_DESTBLEND, destination);
	if (parts & _rd_blend_operation_bit)
		rd_d3d8_state(D3DRS_BLENDOP, operation);
}

RD_API void rd_set_blend(int enabled, uint32_t source, uint32_t destination, uint32_t operation)
{
	rd_set_blend_parts(_rd_blend_enable_bit | _rd_blend_source_bit | _rd_blend_destination_bit |
		_rd_blend_operation_bit, enabled, source, destination, operation);
}

/* (the Xbox's Direct3D 8 blends alpha as it blends color) */
RD_API void rd_set_alpha_blend(uint32_t source, uint32_t destination, uint32_t operation)
{
	(void)source; (void)destination; (void)operation;
	rd_d3d8_unsupported("rd_set_alpha_blend");
}

RD_API void rd_set_color_write(uint32_t channels)
{
	rd_d3d8_state(D3DRS_COLORWRITEENABLE, (channels & 1 ? D3DCOLORWRITEENABLE_RED : 0) |
		(channels & 2 ? D3DCOLORWRITEENABLE_GREEN : 0) | (channels & 4 ? D3DCOLORWRITEENABLE_BLUE : 0) |
		(channels & 8 ? D3DCOLORWRITEENABLE_ALPHA : 0));
}

RD_API void rd_set_depth_parts(uint32_t parts, int test, int write, uint32_t compare)
{
	if (parts & _rd_depth_test_bit)
		rd_d3d8_state(D3DRS_ZENABLE, test != 0);
	if (parts & _rd_depth_write_bit)
		rd_d3d8_state(D3DRS_ZWRITEENABLE, write != 0);
	if (parts & _rd_depth_compare_bit)
		rd_d3d8_state(D3DRS_ZFUNC, compare);
}

RD_API void rd_set_depth(int test, int write, uint32_t compare)
{
	rd_set_depth_parts(_rd_depth_test_bit | _rd_depth_write_bit | _rd_depth_compare_bit, test, write, compare);
}

RD_API void rd_set_depth_bias(int enabled)
{
	rd_d3d8_state(D3DRS_SOLIDOFFSETENABLE, enabled != 0);
	rd_d3d8_state(D3DRS_WIREFRAMEOFFSETENABLE, enabled != 0);
	rd_d3d8_state(D3DRS_POINTOFFSETENABLE, enabled != 0);
}

RD_API void rd_set_stencil(int enabled, uint32_t compare, uint32_t read_mask, uint32_t write_mask, uint32_t fail,
	uint32_t depth_fail, uint32_t pass)
{
	rd_d3d8_state(D3DRS_STENCILENABLE, enabled != 0);
	rd_d3d8_state(D3DRS_STENCILFUNC, compare);
	rd_d3d8_state(D3DRS_STENCILMASK, read_mask);
	rd_d3d8_state(D3DRS_STENCILWRITEMASK, write_mask);
	rd_d3d8_state(D3DRS_STENCILFAIL, fail);
	rd_d3d8_state(D3DRS_STENCILZFAIL, depth_fail);
	rd_d3d8_state(D3DRS_STENCILPASS, pass);
}

/* (one-sided stencil only, as the Xbox's Direct3D 8 has it) */
RD_API void rd_set_back_stencil(int two_sided, uint32_t compare, uint32_t fail, uint32_t depth_fail, uint32_t pass)
{
	(void)compare; (void)fail; (void)depth_fail; (void)pass;
	if (two_sided)
		rd_d3d8_unsupported("rd_set_back_stencil (two-sided)");
}

RD_API void rd_set_cull_parts(uint32_t parts, uint32_t cull, uint32_t front_face)
{
	if (parts & _rd_cull_mode_bit)
		rd_d3d8_state(D3DRS_CULLMODE, cull);
	if (parts & _rd_cull_front_face_bit)
		rd_d3d8_state(D3DRS_FRONTFACE, front_face);
}

RD_API void rd_set_cull(uint32_t cull, uint32_t front_face)
{
	rd_set_cull_parts(_rd_cull_mode_bit | _rd_cull_front_face_bit, cull, front_face);
}

RD_API void rd_set_fill(uint32_t fill)
{
	rd_d3d8_state(D3DRS_FILLMODE, fill);
}

RD_API void rd_set_line_width(float width)
{
	rd_d3d8_state(D3DRS_LINEWIDTH, rd_d3d8_float_word(width));
}

RD_API void rd_set_alpha_to_coverage(int enabled)
{
	if (enabled)
		rd_d3d8_unsupported("rd_set_alpha_to_coverage");
}

RD_API void rd_set_alpha_test_parts(uint32_t parts, int enabled, uint32_t compare, uint32_t reference)
{
	if (parts & _rd_alpha_test_enable_bit)
		rd_d3d8_state(D3DRS_ALPHATESTENABLE, enabled != 0);
	if (parts & _rd_alpha_test_compare_bit)
		rd_d3d8_state(D3DRS_ALPHAFUNC, compare);
	if (parts & _rd_alpha_test_reference_bit)
		rd_d3d8_state(D3DRS_ALPHAREF, reference);
}

RD_API void rd_set_alpha_test(int enabled, uint32_t compare, uint32_t reference)
{
	rd_set_alpha_test_parts(_rd_alpha_test_enable_bit | _rd_alpha_test_compare_bit | _rd_alpha_test_reference_bit,
		enabled, compare, reference);
}

RD_API void rd_set_fog(int enabled, uint32_t mode, uint32_t color, float start, float end, float density)
{
	rd_d3d8_state(D3DRS_FOGENABLE, enabled != 0);
	rd_d3d8_state(D3DRS_FOGTABLEMODE, mode);
	rd_d3d8_state(D3DRS_FOGCOLOR, color);
	rd_d3d8_state(D3DRS_FOGSTART, rd_d3d8_float_word(start));
	rd_d3d8_state(D3DRS_FOGEND, rd_d3d8_float_word(end));
	rd_d3d8_state(D3DRS_FOGDENSITY, rd_d3d8_float_word(density));
}

RD_API void rd_set_pixel_modes(uint32_t texture_modes, uint32_t dot_mapping, uint32_t input_texture)
{
	rd_d3d8_state(D3DRS_PSTEXTUREMODES, texture_modes);
	rd_d3d8_state(D3DRS_PSDOTMAPPING, dot_mapping);
	rd_d3d8_state(D3DRS_PSINPUTTEXTURE, input_texture);
}

RD_API void rd_set_texture_stage_parts(uint32_t stage, uint32_t parts, const struct rd_texture_stage *texture_stage)
{
	if (parts & _rd_stage_alpha_kill_bit)
		rd_d3d8_stage_state(stage, D3DTSS_ALPHAKILL, texture_stage->alpha_kill);
	if (parts & _rd_stage_color_key_operation_bit)
		rd_d3d8_stage_state(stage, D3DTSS_COLORKEYOP, texture_stage->color_key_operation);
	if (parts & _rd_stage_color_key_color_bit)
		rd_d3d8_stage_state(stage, D3DTSS_COLORKEYCOLOR, texture_stage->color_key_color);
	if (parts & _rd_stage_color_sign_bit)
		rd_d3d8_stage_state(stage, D3DTSS_COLORSIGN, texture_stage->color_sign);
	if (parts & _rd_stage_texture_coordinate_index_bit)
		rd_d3d8_stage_state(stage, D3DTSS_TEXCOORDINDEX, texture_stage->texture_coordinate_index);
	if (parts & _rd_stage_bump_matrix_bit)
	{
		rd_d3d8_stage_state(stage, D3DTSS_BUMPENVMAT00, rd_d3d8_float_word(texture_stage->bump_matrix[0]));
		rd_d3d8_stage_state(stage, D3DTSS_BUMPENVMAT01, rd_d3d8_float_word(texture_stage->bump_matrix[1]));
		rd_d3d8_stage_state(stage, D3DTSS_BUMPENVMAT10, rd_d3d8_float_word(texture_stage->bump_matrix[2]));
		rd_d3d8_stage_state(stage, D3DTSS_BUMPENVMAT11, rd_d3d8_float_word(texture_stage->bump_matrix[3]));
	}
	if (parts & _rd_stage_bump_scale_bit)
		rd_d3d8_stage_state(stage, D3DTSS_BUMPENVLSCALE, rd_d3d8_float_word(texture_stage->bump_scale));
	if (parts & _rd_stage_bump_offset_bit)
		rd_d3d8_stage_state(stage, D3DTSS_BUMPENVLOFFSET, rd_d3d8_float_word(texture_stage->bump_offset));
}

RD_API void rd_set_texture_stage(uint32_t stage, const struct rd_texture_stage *texture_stage)
{
	rd_set_texture_stage_parts(stage, _rd_stage_all, texture_stage);
}

/* (the Direct3D 8 front end works the extensions out from the game's state
itself) */
RD_API void rd_set_pixel_extensions(uint32_t extensions)
{
	(void)extensions;
}

/* ---------- what goes with each draw */

RD_API void rd_set_stencil_reference(uint32_t reference)
{
	rd_d3d8_state(D3DRS_STENCILREF, reference);
}

RD_API void rd_set_blend_constant(uint32_t argb)
{
	rd_d3d8_state(D3DRS_BLENDCOLOR, argb);
}

/* The Direct3D 8 way to set them is the game's z bias: amounts that are one
(a constant of -bias, a slope of a quarter of that, as
D3DDevice_SetRenderState_ZBias makes them) go through D3DRS_ZBIAS, which
leaves the device's state as the game's own call did; others are written as
they are, which leaves D3DRS_ZBIAS's slot as it was (stale: a moved file passes
amounts shaped like a z bias, as the game's z biases all are).
(The z bias also sets the enables, as rd_set_depth_bias does) */
RD_API void rd_set_depth_bias_amounts(float constant, float slope)
{
	float bias = -constant;

	if (bias >= 0.0f && bias < 65536.0f && (float)(DWORD)bias == bias && slope == constant * 0.25f)
		rd_d3d8_state(D3DRS_ZBIAS, (DWORD)bias);
	else
	{
		rd_d3d8_state(D3DRS_POLYGONOFFSETZOFFSET, rd_d3d8_float_word(constant));
		rd_d3d8_state(D3DRS_POLYGONOFFSETZSLOPESCALE, rd_d3d8_float_word(slope));
	}
}

RD_API void rd_set_z_bias(uint32_t bias)
{
	rd_d3d8_state(D3DRS_ZBIAS, bias);
}

RD_API void rd_set_texture_factor(uint32_t argb)
{
	rd_d3d8_state(D3DRS_TEXTUREFACTOR, argb);
}

RD_API void rd_set_pixel_constants(uint32_t stage, uint32_t constant0, uint32_t constant1)
{
	rd_d3d8_state((D3DRENDERSTATETYPE)(D3DRS_PSCONSTANT0_0 + stage), constant0);
	rd_d3d8_state((D3DRENDERSTATETYPE)(D3DRS_PSCONSTANT1_0 + stage), constant1);
}

RD_API void rd_set_final_constants(uint32_t constant0, uint32_t constant1)
{
	rd_d3d8_state(D3DRS_PSFINALCOMBINERCONSTANT0, constant0);
	rd_d3d8_state(D3DRS_PSFINALCOMBINERCONSTANT1, constant1);
}

RD_API void rd_set_sampler_parts(uint32_t stage, uint32_t parts, const struct rd_sampler *sampler)
{
	if ((parts & _rd_sampler_texture_bit) && sampler->texture.id)
		rd_d3d8_unsupported("rd_set_sampler_parts (a texture)");
	if (parts & _rd_sampler_address_u_bit)
		rd_d3d8_stage_state(stage, D3DTSS_ADDRESSU, sampler->address[0]);
	if (parts & _rd_sampler_address_v_bit)
		rd_d3d8_stage_state(stage, D3DTSS_ADDRESSV, sampler->address[1]);
	if (parts & _rd_sampler_address_w_bit)
		rd_d3d8_stage_state(stage, D3DTSS_ADDRESSW, sampler->address[2]);
	if (parts & _rd_sampler_magnify_bit)
		rd_d3d8_stage_state(stage, D3DTSS_MAGFILTER, sampler->magnify);
	if (parts & _rd_sampler_minify_bit)
		rd_d3d8_stage_state(stage, D3DTSS_MINFILTER, sampler->minify);
	if (parts & _rd_sampler_mip_bit)
		rd_d3d8_stage_state(stage, D3DTSS_MIPFILTER, sampler->mip);
	if (parts & _rd_sampler_anisotropy_bit)
		rd_d3d8_stage_state(stage, D3DTSS_MAXANISOTROPY, sampler->anisotropy);
	if (parts & _rd_sampler_border_bit)
		rd_d3d8_stage_state(stage, D3DTSS_BORDERCOLOR, sampler->border);
	if (parts & _rd_sampler_lod_bias_bit)
		rd_d3d8_stage_state(stage, D3DTSS_MIPMAPLODBIAS, rd_d3d8_float_word(sampler->lod_bias));
	if (parts & _rd_sampler_top_level_bit)
		rd_d3d8_stage_state(stage, D3DTSS_MAXMIPLEVEL, sampler->top_level);
}

/* (the texture, while the game's files not yet moved bind them, only as
none) */
RD_API void rd_set_sampler(uint32_t stage, const struct rd_sampler *sampler)
{
	rd_set_sampler_parts(stage, _rd_sampler_all & ~(sampler->texture.id ? 0 : _rd_sampler_texture_bit), sampler);
}

RD_API void rd_set_constants(int32_t first, const float *vectors, uint32_t count)
{
	IDirect3DDevice8_SetVertexShaderConstant(global_d3d_device, first, vectors, count);
}

/* (a value whose last two are 0 and 1 as the two-value form, which gives
the register those: the game's own call for a pair. It goes by the value,
so a four-value call of (x, y, 0, 1) a moved file made before comes out as
the pair in its call trace, with the same register; and a z of -0 as +0) */
RD_API void rd_set_vertex_attribute(uint32_t reg, const float value[4])
{
	if (value[2] == 0.0f && value[3] == 1.0f)
		IDirect3DDevice8_SetVertexData2f(global_d3d_device, reg, value[0], value[1]);
	else
		IDirect3DDevice8_SetVertexData4f(global_d3d_device, reg, value[0], value[1], value[2], value[3]);
}

/* (render_device_d3d8.c: one copy for every moved file) */
void rd_d3d8_set_streams(const struct rd_stream *streams, uint32_t count);

/* A stream from frame memory is kept for the draw's replay (one stream);
one from a buffer is SetStreamSource at once, as the game set its buffers.
Direct3D 8 has no stream offset: a buffer's is 0, and the draw's first
vertex (or its indices' base) says where */
RD_API void rd_set_streams(const struct rd_stream *streams, uint32_t count)
{
	rd_d3d8_set_streams(streams, count);
}

/* (render_device_d3d8.c: one copy of the writer for every moved file) */
void rd_d3d8_vertex_attribute(uint32_t reg, uint32_t format, const void *value);

/* As the SetVertexData call of the format: 4f (a pair of floats, 2f), 4ub,
2s, Color */
RD_API void rd_set_vertex_attribute_as(uint32_t reg, uint32_t format, const void *value)
{
	rd_d3d8_vertex_attribute(reg, format, value);
}

/* Kept for the draw: Direct3D 8 takes the indices with the base vertex,
which comes with the draw (SetIndices, then the draw, as the game made
them). Direct3D 8 has no index offset: it is 0, and the draw's first index
says where */
RD_API void rd_set_indices(rd_buffer buffer, uint32_t offset, uint32_t byte_order)
{
	(void)byte_order;
	if (offset)
		rd_d3d8_unsupported("rd_set_indices (from an offset)");
	rd_d3d8.indices = buffer;
}

/* ---------- draws */

/* (the replay: render_device_d3d8.c, one copy for every moved file) */
void rd_d3d8_replay(uint32_t primitive, uint32_t first_vertex, uint32_t vertex_count);

/* A draw from a buffer is DrawVertices, the call DrawPrimitive makes (the
vertex count from the primitives'); its layout is the vertex shader's
declaration, which the game's helpers set (rasterizer_xbox.c, until it
moves). A draw from frame memory is made as the game's immediate mode:
Begin, each vertex's elements as SetVertexData (register 0, the position,
last: writing it ends a vertex), End. The layouts are made at run time, so
the replay can't fold into its callers: it is one function, not an inline
in each */
RD_API void rd_draw(uint32_t primitive, uint32_t first_vertex, uint32_t vertex_count)
{
	rd_d3d8_replay(primitive, first_vertex, vertex_count);
}

/* (render_device_d3d8.c: one copy for every moved file) */
void rd_d3d8_draw_indexed(uint32_t primitive, uint32_t first_index, uint32_t index_count, uint32_t base_vertex);

/* SetIndices with the draw's base vertex, then DrawIndexedPrimitive with the
primitives the indices make (the count it turns back into indices), as
the game drew: the vertex range it takes is unused, as on the Xbox */
RD_API void rd_draw_indexed(uint32_t primitive, uint32_t first_index, uint32_t index_count, uint32_t base_vertex)
{
	rd_d3d8_draw_indexed(primitive, first_index, index_count, base_vertex);
}

RD_API void rd_pipeline_prepare(const struct rd_pipeline_key *key, const struct rd_pixel_variant *variant)
{
	(void)key; (void)variant;
}

/* ---------- queries, timers, markers */

/* A visibility test: the Xbox's (its index the slot) */
RD_API void rd_query_begin(uint32_t slot)
{
	(void)slot;
	IDirect3DDevice8_BeginVisibilityTest(global_d3d_device);
}

RD_API void rd_query_end(uint32_t slot)
{
	IDirect3DDevice8_EndVisibilityTest(global_d3d_device, slot);
}

/* (a failed end's line goes to the log as rasterizer_xbox_widgets.c's did) */
RD_API int rd_query_finish(uint32_t slot)
{
	HRESULT result = IDirect3DDevice8_EndVisibilityTest(global_d3d_device, slot);

	if (result < 0)
		rasterizer_error(result, "IDirect3DDevice8_EndVisibilityTest(global_d3d_device, index)");
	return result >= 0;
}

/* The count and its time stamp as GetVisibilityTestResult gives them (the
Direct3D 8 front end's stamp is the test's number); pending while it says
the test is incomplete, and its code if it failed */
RD_API int rd_query_poll(uint32_t slot, uint32_t *samples, uint32_t *test)
{
	ULONGLONG stamp = 0;
	HRESULT result = IDirect3DDevice8_GetVisibilityTestResult(global_d3d_device, slot, (UINT *)samples, &stamp);

	*test = (uint32_t)stamp;
	if (result == D3DERR_TESTINCOMPLETE)
		return 0;
	return result >= 0 ? 1 : (int)result;
}

RD_API int rd_query_result(uint32_t slot, uint32_t *samples)
{
	uint32_t test;

	return rd_query_poll(slot, samples, &test) > 0;
}

RD_API void rd_timer_begin(uint32_t slot)
{
	(void)slot;
}

RD_API void rd_timer_end(uint32_t slot)
{
	(void)slot;
}

RD_API int rd_timer_result(uint32_t slot, uint32_t *microseconds)
{
	(void)slot; (void)microseconds;
	return 0;
}

RD_API void rd_marker_push(const char *name)
{
	(void)name;
}

RD_API void rd_marker_pop(void)
{
}

#endif
