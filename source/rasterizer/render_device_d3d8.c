/*
RENDER_DEVICE_D3D8.C

The transitional backend's state (render_device_d3d8.h): one frame memory
ring and one layout table for every moved file; the replay of a draw from
frame memory, a draw from a buffer, the SetVertexData writer and a
registered buffer's header, one copy for them all.
*/

#include "cseries.h"
#include "rasterizer/render_device_d3d8.h"

struct rd_d3d8_state rd_d3d8;

void rd_d3d8_unsupported(const char *call)
{
	error(2, "render_device_d3d8.h: %s has no Direct3D 8 form yet", call);
}

/* The layouts ran out: every moved file's are made once, and
tools/test_render_device_calltrace.py checks that they fit between them,
so this is a new layout no one counted. Said once, and a halt where asserts
are built; without them, the draws with no layout are dropped */
static void rd_d3d8_no_layout(void)
{
	static int said;

	if (!said)
	{
		said = 1;
		error(2, "### ERROR render_device_d3d8: no layout: the backend's %d layouts of %d elements in all ran out",
			RD_D3D8_LAYOUTS, RD_D3D8_LAYOUT_ELEMENTS);
	}
	vassert(FALSE, "render_device_d3d8: no layout (RD_D3D8_LAYOUTS, RD_D3D8_LAYOUT_ELEMENTS)");
}

/* ---------- frame memory and layouts */

void *rd_d3d8_frame_alloc(uint32_t bytes, uint32_t *offset)
{
	if (bytes > RD_D3D8_FRAME_BYTES)
		return NULL;
	if (rd_d3d8.frame_used + bytes > RD_D3D8_FRAME_BYTES)
		rd_d3d8.frame_used = 0;
	*offset = rd_d3d8.frame_used;
	rd_d3d8.frame_used += (bytes + 15) & ~15u;
	return rd_d3d8.frame + *offset;
}

rd_layout rd_d3d8_layout_make(const struct rd_vertex_element *elements, uint32_t count)
{
	rd_layout layout = { 0 };

	if (rd_d3d8.layout_count >= RD_D3D8_LAYOUTS || count > RD_VERTEX_REGISTERS ||
		count > RD_D3D8_LAYOUT_ELEMENTS - rd_d3d8.element_count)
	{
		rd_d3d8_no_layout();
		return layout;
	}
	memcpy(rd_d3d8.elements + rd_d3d8.element_count, elements, count * sizeof(*elements));
	rd_d3d8.layout_first[rd_d3d8.layout_count] = (uint8_t)rd_d3d8.element_count;
	rd_d3d8.layout_counts[rd_d3d8.layout_count] = (uint8_t)count;
	rd_d3d8.element_count += count;
	layout.id = ++rd_d3d8.layout_count;
	return layout;
}

/* ---------- buffers */

/* rd_buffer_register: a vertex buffer's Direct3D 8 header in the game's
heap (on a 64-bit build, inside the Xbox's address window, as the handle
needs), its data the memory's address, registered where it is: as
rasterizer_xbox_decals.c made its vertex cache's. None if the header can't
be made */
rd_buffer rd_d3d8_buffer_register(uint32_t use, void *memory)
{
	rd_buffer buffer = { 0 };
	D3DVertexBuffer *header;

	if (use != _rd_buffer_vertices)
	{
		rd_d3d8_unsupported("rd_buffer_register (but vertices)");
		return buffer;
	}
	header = debug_malloc(sizeof(D3DVertexBuffer), FALSE, __FILE__, __LINE__);
	if (!header)
		return buffer;
	header->Common = 1;
#ifdef HALO_64BIT
	header->Data = xbox_address(memory);
#else
	header->Data = (unsigned long)memory;
#endif
	header->Lock = 0;
	IDirect3DVertexBuffer8_Register(header, NULL);
	buffer.id = rd_d3d8_handle(header);
	return buffer;
}

/* ---------- draws */

/* a value in a vertex format as SetVertexData: a register no stream feeds
(rd_set_vertex_attribute_as), or one element of a vertex (the replay) */
static void rd_d3d8_vertex_value(uint32_t reg, uint32_t format, const unsigned char *value)
{
	float values[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	short shorts[2];
	DWORD color;

	switch (format)
	{
	case _rd_vertex_color:
		memcpy(&color, value, sizeof(color));
		IDirect3DDevice8_SetVertexDataColor(global_d3d_device, reg, color);
		return;
	case _rd_vertex_float2:
		memcpy(values, value, 2 * sizeof(float));
		IDirect3DDevice8_SetVertexData2f(global_d3d_device, reg, values[0], values[1]);
		return;
	case _rd_vertex_short2:
		memcpy(shorts, value, 2 * sizeof(short));
		IDirect3DDevice8_SetVertexData2s(global_d3d_device, reg, shorts[0], shorts[1]);
		return;
	case _rd_vertex_ubyte4n:
		IDirect3DDevice8_SetVertexData4ub(global_d3d_device, reg, value[0], value[1], value[2], value[3]);
		return;
	case _rd_vertex_float1:
	case _rd_vertex_float3:
	case _rd_vertex_float4:
		memcpy(values, value, format * sizeof(float));
		IDirect3DDevice8_SetVertexData4f(global_d3d_device, reg, values[0], values[1], values[2], values[3]);
		return;
	default:
		rd_d3d8_unsupported("SetVertexData (a vertex format)");
	}
}

void rd_d3d8_vertex_attribute(uint32_t reg, uint32_t format, const void *value)
{
	rd_d3d8_vertex_value(reg, format, value);
}

/* the bytes of an element's value (the formats rd_d3d8_vertex_value takes) */
static uint32_t rd_d3d8_vertex_bytes(uint32_t format)
{
	switch (format)
	{
	case _rd_vertex_color:
	case _rd_vertex_short2:
	case _rd_vertex_ubyte4n:
		return 4;
	default:
		return format * (uint32_t)sizeof(float);
	}
}

/* whether a vertex gives an element anew: always, but a held one (1.6)
only at the first vertex and where the byte after its value is nonzero */
static int rd_d3d8_vertex_gives(const struct rd_vertex_element *element, const unsigned char *vertex,
	int first)
{
	return first || !(element->flags & _rd_vertex_element_held_bit) ||
		vertex[element->offset + rd_d3d8_vertex_bytes(element->format)] != 0;
}

/* rd_set_streams */
void rd_d3d8_set_streams(const struct rd_stream *streams, uint32_t count)
{
	uint32_t index;

	if (count)
		rd_d3d8.stream = streams[0];
	for (index = 0; index < count; index++)
	{
		if (streams[index].buffer.id == RD_FRAME_MEMORY)
		{
			if (count > 1)
				rd_d3d8_unsupported("rd_set_streams (frame memory and others)");
		}
		else if (streams[index].offset)
			rd_d3d8_unsupported("rd_set_streams (a buffer from an offset)");
		else
			IDirect3DDevice8_SetStreamSource(global_d3d_device, index,
				(D3DVertexBuffer *)xbox_pointer(streams[index].buffer.id), streams[index].stride);
	}
}

/* rd_draw_indexed */
void rd_d3d8_draw_indexed(uint32_t primitive, uint32_t first_index, uint32_t index_count, uint32_t base_vertex)
{
	IDirect3DDevice8_SetIndices(global_d3d_device, (D3DIndexBuffer *)xbox_pointer(rd_d3d8.indices.id), base_vertex);
	IDirect3DDevice8_DrawIndexedPrimitive(global_d3d_device, (D3DPRIMITIVETYPE)primitive, 0, 0, first_index,
		(index_count - D3DPRIMITIVETOVERTEXCOUNT[primitive][1]) / D3DPRIMITIVETOVERTEXCOUNT[primitive][0]);
}

/* rd_draw: from a buffer, DrawVertices; from frame memory, the replay */
void rd_d3d8_replay(uint32_t primitive, uint32_t first_vertex, uint32_t vertex_count)
{
	const struct rd_vertex_element *elements;
	uint32_t count, vertex, index;

	if (rd_d3d8.stream.buffer.id != RD_FRAME_MEMORY)
	{
		IDirect3DDevice8_DrawVertices(global_d3d_device, (D3DPRIMITIVETYPE)primitive, first_vertex, vertex_count);
		return;
	}
	if (!rd_d3d8.layout || rd_d3d8.layout > rd_d3d8.layout_count)
	{
		rd_d3d8_no_layout();
		return;
	}
	if (rd_d3d8.stream.offset > RD_D3D8_FRAME_BYTES || rd_d3d8.stream.stride * (first_vertex + vertex_count) >
		RD_D3D8_FRAME_BYTES - rd_d3d8.stream.offset)
	{
		rd_d3d8_unsupported("rd_draw (a stream past the frame memory)");
		return;
	}
	elements = rd_d3d8.elements + rd_d3d8.layout_first[rd_d3d8.layout - 1];
	count = rd_d3d8.layout_counts[rd_d3d8.layout - 1];
	IDirect3DDevice8_Begin(global_d3d_device, (D3DPRIMITIVETYPE)primitive);
	for (vertex = first_vertex; vertex < first_vertex + vertex_count; vertex++)
	{
		const unsigned char *data = rd_d3d8.frame + rd_d3d8.stream.offset + vertex * rd_d3d8.stream.stride;

		for (index = 0; index < count; index++)
		{
			if (elements[index].reg != 0 && rd_d3d8_vertex_gives(&elements[index], data, vertex == first_vertex))
				rd_d3d8_vertex_value(elements[index].reg, elements[index].format, data + elements[index].offset);
		}
		for (index = 0; index < count; index++)
		{
			if (elements[index].reg == 0 && rd_d3d8_vertex_gives(&elements[index], data, vertex == first_vertex))
				rd_d3d8_vertex_value(elements[index].reg, elements[index].format, data + elements[index].offset);
		}
	}
	IDirect3DDevice8_End(global_d3d_device);
}
