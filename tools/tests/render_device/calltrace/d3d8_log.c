/*
D3D8_LOG.C

A logging stand-in for the Direct3D 8 layer under the game's files
(port/include/xdk/xdk_pdb.h's functions; the header's inline ones run as
they are), for the call trace (tools/test_render_device_calltrace.py): each
call a line with its arguments, resources made in one block of memory
inside the Xbox address window and named by their place in it, so two
builds of a file give the same lines for the same calls.
*/

#include "cseries.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/render_device_d3d8.h"

void trace(char const *format, ...);
void trace_note(char const *format, ...);
void *trace_map(unsigned long long at, unsigned long bytes);

/* ---------- the block resources and their memory are made in */

#define D3D8_LOG_BYTES (1 << 26)

static unsigned char *d3d8_log_block;
static unsigned long d3d8_log_used;
/* what a test sets: the next create fails, or makes nothing; the lock or
unlock at this count fails (none: -1) */
int d3d8_log_fail_create, d3d8_log_create_null, d3d8_log_fail_lock_at = -1, d3d8_log_lock_count;
int d3d8_log_fail_unlock_at = -1, d3d8_log_unlock_count;
/* (and the create at this count fails, none: -1) */
int d3d8_log_fail_create_at = -1, d3d8_log_create_count;

static long d3d8_log_create_result(void)
{
	int fails = d3d8_log_fail_create || d3d8_log_create_count == d3d8_log_fail_create_at;

	d3d8_log_create_count++;
	return fails ? -1 : 0;
}

/* (each create, lock and unlock line ends with the game's lock operation
then, rasterizer_globals.current_lock_operation) */
#define D3D8_LOG_OPERATION ((int)rasterizer_globals.current_lock_operation)

DWORD D3D__RenderState[D3DRS_MAX];
D3DDevice *global_d3d_device;

void d3d8_log_begin(void)
{
#ifdef HALO_64BIT
	d3d8_log_block = trace_map(XBOX_ADDRESS_SPACE_BASE + 0x80000000ULL, D3D8_LOG_BYTES);
#else
	d3d8_log_block = trace_map(0x80000000ULL, D3D8_LOG_BYTES);
#endif
	d3d8_log_used = 64;
	global_d3d_device = (D3DDevice *)d3d8_log_block;
}

static unsigned char d3d8_log_locked[1 << 16];

/* a pointer by its place: in the block, in the lock memory (from the
block's size on), or elsewhere (-2); none, -1 */
long d3d8_log_place(void const *pointer)
{
	unsigned char const *at = pointer;

	if (!at)
		return -1;
	if (at >= d3d8_log_block && at < d3d8_log_block + D3D8_LOG_BYTES)
		return (long)(at - d3d8_log_block);
	if (at >= d3d8_log_locked && at < d3d8_log_locked + sizeof(d3d8_log_locked))
		return (long)D3D8_LOG_BYTES + (long)(at - d3d8_log_locked);
	return -2;
}

static void *d3d8_log_alloc(unsigned long bytes)
{
	void *memory = d3d8_log_block + d3d8_log_used;

	d3d8_log_used += (bytes + 63) & ~63ul;
	return memory;
}

/* the game's own memory, apart from the resources': its heap (debug_malloc,
a registered buffer's header) and the memory a driver hands the file as
the game's (game state, caches), each in a place of its own in the block,
so that which of the two is asked first doesn't move the other */
static unsigned long d3d8_log_heap_used = D3D8_LOG_BYTES / 8 * 7, d3d8_log_game_used = D3D8_LOG_BYTES / 4 * 3;

void *debug_malloc(unsigned int size, boolean clear, char const *file, long line)
{
	void *memory = d3d8_log_block + d3d8_log_heap_used;

	(void)clear; (void)file; (void)line;
	d3d8_log_heap_used += (size + 63) & ~63ul;
	return memory;
}

void *d3d8_log_game_memory(unsigned long bytes)
{
	void *memory = d3d8_log_block + d3d8_log_game_used;

	d3d8_log_game_used += (bytes + 63) & ~63ul;
	return memory;
}

/* a resource with its data after it */
static void *d3d8_log_resource(unsigned long bytes)
{
	struct D3DResource *resource;

	if (d3d8_log_create_null)
		return NULL;
	resource = d3d8_log_alloc(64);
	resource->Data = (unsigned int)(unsigned long)xbox_address(d3d8_log_alloc(bytes ? bytes : 64));
	return resource;
}

static int d3d8_log_lock_fails(void)
{
	return d3d8_log_lock_count++ == d3d8_log_fail_lock_at;
}

/* ---------- resources */

long __stdcall D3DDevice_CreateTexture(unsigned int width, unsigned int height, unsigned int levels,
	unsigned long usage, D3DFORMAT format, unsigned long pool, D3DTexture **texture)
{
	*texture = d3d8_log_resource(0);
	trace("CreateTexture %u %u %u %u %d %u -> %ld op %d\n", width, height, levels, usage, format, pool,
		d3d8_log_place(*texture), D3D8_LOG_OPERATION);
	return d3d8_log_create_result();
}

long __stdcall D3DDevice_CreateVolumeTexture(unsigned int width, unsigned int height, unsigned int depth,
	unsigned int levels, unsigned long usage, D3DFORMAT format, unsigned long pool, D3DVolumeTexture **texture)
{
	*texture = d3d8_log_resource(0);
	trace("CreateVolumeTexture %u %u %u %u %u %d %u -> %ld op %d\n", width, height, depth, levels, usage, format, pool,
		d3d8_log_place(*texture), D3D8_LOG_OPERATION);
	return d3d8_log_create_result();
}

long __stdcall D3DDevice_CreateCubeTexture(unsigned int edge, unsigned int levels, unsigned long usage,
	D3DFORMAT format, unsigned long pool, D3DCubeTexture **texture)
{
	*texture = d3d8_log_resource(0);
	trace("CreateCubeTexture %u %u %u %d %u -> %ld op %d\n", edge, levels, usage, format, pool, d3d8_log_place(*texture),
		D3D8_LOG_OPERATION);
	return d3d8_log_create_result();
}

long __stdcall D3DDevice_CreateVertexBuffer(unsigned int length, unsigned long usage, unsigned long fvf,
	unsigned long pool, D3DVertexBuffer **buffer)
{
	*buffer = d3d8_log_resource(length);
	trace("CreateVertexBuffer %u %u %u %u -> %ld op %d\n", length, usage, fvf, pool, d3d8_log_place(*buffer),
		D3D8_LOG_OPERATION);
	return d3d8_log_create_result();
}

long __stdcall D3DDevice_CreateIndexBuffer(unsigned int length, unsigned long usage, D3DFORMAT format,
	unsigned long pool, D3DIndexBuffer **buffer)
{
	*buffer = d3d8_log_resource(length);
	trace("CreateIndexBuffer %u %u %d %u -> %ld op %d\n", length, usage, format, pool, d3d8_log_place(*buffer),
		D3D8_LOG_OPERATION);
	return d3d8_log_create_result();
}

/* (the lock memory: a level's, a face's or a slice's own place in it) */

void __stdcall D3DTexture_LockRect(D3DTexture *texture, UINT level, D3DLOCKED_RECT *locked, const RECT *rectangle,
	DWORD flags)
{
	trace("LockRect %ld %u %d %u op %d\n", d3d8_log_place(texture), level, rectangle != NULL, (unsigned)flags,
		D3D8_LOG_OPERATION);
	locked->pBits = d3d8_log_lock_fails() ? NULL : d3d8_log_locked + level * 1024;
	locked->Pitch = 77;
}

void __stdcall D3DCubeTexture_LockRect(D3DCubeTexture *texture, D3DCUBEMAP_FACES face, UINT level,
	D3DLOCKED_RECT *locked, const RECT *rectangle, DWORD flags)
{
	trace("CubeLockRect %ld %d %u %d %u op %d\n", d3d8_log_place(texture), face, level, rectangle != NULL,
		(unsigned)flags, D3D8_LOG_OPERATION);
	locked->pBits = d3d8_log_lock_fails() ? NULL : d3d8_log_locked + level * 1024 + face * 128;
	locked->Pitch = 77;
}

void __stdcall D3DVolumeTexture_LockBox(D3DVolumeTexture *texture, UINT level, D3DLOCKED_BOX *locked,
	const D3DBOX *box, DWORD flags)
{
	trace("LockBox %ld %u %d %u op %d\n", d3d8_log_place(texture), level, box != NULL, (unsigned)flags,
		D3D8_LOG_OPERATION);
	locked->pBits = d3d8_log_lock_fails() ? NULL : d3d8_log_locked + level * 8192;
	locked->RowPitch = 77;
	locked->SlicePitch = 1000;
}

void __stdcall D3DVertexBuffer_Lock(D3DVertexBuffer *buffer, UINT offset, UINT size, BYTE **data, DWORD flags)
{
	trace("VertexBufferLock %ld %u %u %u op %d\n", d3d8_log_place(buffer), offset, size, (unsigned)flags,
		D3D8_LOG_OPERATION);
	*data = d3d8_log_lock_fails() ? NULL : (BYTE *)xbox_pointer(((struct D3DResource *)buffer)->Data) + offset;
}

/* the header's inline index lock and unlocks (D3D8_CALLTRACE) */
void d3d8_calltrace_index_lock(void const *buffer, UINT offset, UINT size, DWORD flags, BYTE **data)
{
	trace("IndexBufferLock %ld %u %u %u op %d\n", d3d8_log_place(buffer), offset, size, (unsigned)flags,
		D3D8_LOG_OPERATION);
	if (d3d8_log_lock_fails())
		*data = NULL;
}

HRESULT d3d8_calltrace_unlock(char const *call, void const *resource, UINT face, UINT level)
{
	trace("%s %ld %u %u op %d\n", call, d3d8_log_place(resource), face, level, D3D8_LOG_OPERATION);
	return d3d8_log_unlock_count++ == d3d8_log_fail_unlock_at ? E_FAIL : S_OK;
}

/* (a resource registered where its data is: the data's place, after base) */
void __stdcall D3DResource_Register(D3DResource *resource, void *base)
{
	trace("Register %ld %ld data %ld\n", d3d8_log_place(resource), d3d8_log_place(base),
		d3d8_log_place(xbox_pointer(((struct D3DResource *)resource)->Data)));
}

unsigned long __stdcall D3DResource_Release(D3DResource *resource)
{
	trace("Release %ld\n", d3d8_log_place(resource));
	return 0;
}

/* ---------- state */

#define D3D8_LOG_STATE(name) void __stdcall name(unsigned long value) { trace(#name " %u\n", (unsigned)value); }

D3D8_LOG_STATE(D3DDevice_SetRenderState_BackFillMode)
D3D8_LOG_STATE(D3DDevice_SetRenderState_CullMode)
D3D8_LOG_STATE(D3DDevice_SetRenderState_DoNotCullUncompressed)
D3D8_LOG_STATE(D3DDevice_SetRenderState_Dxt1NoiseEnable)
D3D8_LOG_STATE(D3DDevice_SetRenderState_EdgeAntiAlias)
D3D8_LOG_STATE(D3DDevice_SetRenderState_FillMode)
D3D8_LOG_STATE(D3DDevice_SetRenderState_FogColor)
D3D8_LOG_STATE(D3DDevice_SetRenderState_FrontFace)
D3D8_LOG_STATE(D3DDevice_SetRenderState_LineWidth)
D3D8_LOG_STATE(D3DDevice_SetRenderState_LogicOp)
D3D8_LOG_STATE(D3DDevice_SetRenderState_MultiSampleAntiAlias)
D3D8_LOG_STATE(D3DDevice_SetRenderState_MultiSampleMask)
D3D8_LOG_STATE(D3DDevice_SetRenderState_MultiSampleType)
D3D8_LOG_STATE(D3DDevice_SetRenderState_NormalizeNormals)
D3D8_LOG_STATE(D3DDevice_SetRenderState_OcclusionCullEnable)
D3D8_LOG_STATE(D3DDevice_SetRenderState_PSTextureModes)
D3D8_LOG_STATE(D3DDevice_SetRenderState_RopZCmpAlwaysRead)
D3D8_LOG_STATE(D3DDevice_SetRenderState_RopZRead)
D3D8_LOG_STATE(D3DDevice_SetRenderState_ShadowFunc)
D3D8_LOG_STATE(D3DDevice_SetRenderState_StencilCullEnable)
D3D8_LOG_STATE(D3DDevice_SetRenderState_StencilEnable)
D3D8_LOG_STATE(D3DDevice_SetRenderState_StencilFail)
D3D8_LOG_STATE(D3DDevice_SetRenderState_TextureFactor)
D3D8_LOG_STATE(D3DDevice_SetRenderState_TwoSidedLighting)
D3D8_LOG_STATE(D3DDevice_SetRenderState_VertexBlend)
D3D8_LOG_STATE(D3DDevice_SetRenderState_YuvEnable)
D3D8_LOG_STATE(D3DDevice_SetRenderState_ZBias)
D3D8_LOG_STATE(D3DDevice_SetRenderState_ZEnable)

void __fastcall D3DDevice_SetRenderState_Simple(unsigned long method, unsigned long value)
{
	trace("SetRenderState_Simple %u %u\n", (unsigned)method, (unsigned)value);
}

void __fastcall D3DDevice_SetRenderState_Deferred(D3DRENDERSTATETYPE state, unsigned long value)
{
	trace("SetRenderState_Deferred %d %u\n", state, (unsigned)value);
}

void __fastcall D3DDevice_SetTextureState_Deferred(unsigned long stage, D3DTEXTURESTAGESTATETYPE type,
	unsigned long value)
{
	trace("SetTextureState_Deferred %u %d %u\n", (unsigned)stage, type, (unsigned)value);
}

void __stdcall D3DDevice_SetTextureState_BorderColor(unsigned long stage, unsigned long value)
{
	trace("SetTextureState_BorderColor %u %08x\n", (unsigned)stage, (unsigned)value);
}

void __stdcall D3DDevice_SetVertexShaderConstant(int first, const void *data, unsigned long count)
{
	const float *values = data;
	unsigned int index;

	trace("SetVertexShaderConstant %d %u", first, (unsigned)count);
	for (index = 0; index < count * 4; index++)
		trace(" %a", (double)values[index]);
	trace("\n");
}

/* ---------- streams and draws */

/* the vertex type a driver says it draws next (none: -1), and each stream's
stride: for the layout check, outside the trace */
int d3d8_log_draw_type = -1;
static unsigned int d3d8_log_strides[2];

/* outside the trace: a draw from a buffer, its vertex type (as the driver
said), the layout it set and its streams' strides (the harness checks the
layout against the vertex shader declarations) */
static void d3d8_log_note_layout(void)
{
	uint32_t index;

	trace_note("draw type %d strides %u %u layout", d3d8_log_draw_type, d3d8_log_strides[0], d3d8_log_strides[1]);
	if (rd_d3d8.layout && rd_d3d8.layout <= rd_d3d8.layout_count)
	{
		for (index = 0; index < rd_d3d8.layout_counts[rd_d3d8.layout - 1]; index++)
		{
			struct rd_vertex_element const *element =
				&rd_d3d8.elements[rd_d3d8.layout_first[rd_d3d8.layout - 1] + index];

			trace_note(" %u:%u:%u:%u", (unsigned)element->reg, (unsigned)element->stream,
				(unsigned)element->format, (unsigned)element->offset);
		}
	}
	else
	{
		trace_note(" none");
	}
	trace_note("\n");
}

void __stdcall D3DDevice_SetStreamSource(unsigned int stream, D3DVertexBuffer *buffer, unsigned int stride)
{
	if (stream < 2)
		d3d8_log_strides[stream] = stride;
	trace("SetStreamSource %u %ld %u\n", stream, d3d8_log_place(buffer), stride);
}

void __stdcall D3DDevice_DrawVertices(D3DPRIMITIVETYPE type, unsigned int first, unsigned int count)
{
	d3d8_log_note_layout();
	trace("DrawVertices %d %u %u\n", type, first, count);
}

/* (the indices' data where the device draws them from: D3D__IndexData, as
the Xbox's SetIndices leaves it) */
WORD *D3D__IndexData;

void __stdcall D3DDevice_SetIndices(D3DIndexBuffer *buffer, unsigned int base_vertex)
{
	D3D__IndexData = buffer ? (WORD *)xbox_pointer(((struct D3DResource *)buffer)->Data) : NULL;
	trace("SetIndices %ld %u\n", d3d8_log_place(buffer), base_vertex);
}

void __stdcall D3DDevice_DrawIndexedVertices(D3DPRIMITIVETYPE type, unsigned int count, const unsigned short *indices)
{
	d3d8_log_note_layout();
	trace("DrawIndexedVertices %d %u %ld\n", type, count, d3d8_log_place(indices));
}

/* ---------- immediate mode */

void __stdcall D3DDevice_Begin(D3DPRIMITIVETYPE type)
{
	trace("Begin %d\n", type);
}

void __stdcall D3DDevice_End(void)
{
	trace("End\n");
}

void __stdcall D3DDevice_SetVertexData2f(int reg, float a, float b)
{
	trace("SetVertexData2f %d %a %a\n", reg, (double)a, (double)b);
}

void __stdcall D3DDevice_SetVertexData2s(int reg, short a, short b)
{
	trace("SetVertexData2s %d %d %d\n", reg, a, b);
}

void __stdcall D3DDevice_SetVertexData4f(int reg, float a, float b, float c, float d)
{
	trace("SetVertexData4f %d %a %a %a %a\n", reg, (double)a, (double)b, (double)c, (double)d);
}

void __stdcall D3DDevice_SetVertexData4ub(int reg, unsigned char a, unsigned char b, unsigned char c,
	unsigned char d)
{
	trace("SetVertexData4ub %d %u %u %u %u\n", reg, a, b, c, d);
}

void __stdcall D3DDevice_SetVertexDataColor(int reg, D3DCOLOR color)
{
	trace("SetVertexDataColor %d %08x\n", reg, (unsigned)color);
}

/* ---------- visibility tests */

/* what a test sets: the end at this count fails (none: -1); each read is
incomplete this many times before it gives its count, and then fails if
d3d8_log_fail_read is set. Every read writes a count and a stamp */
int d3d8_log_fail_end_at = -1, d3d8_log_end_count, d3d8_log_incomplete_reads, d3d8_log_fail_read;
static unsigned int d3d8_log_read_count;

/* (a failure's code negative on every word size: D3DERR_INVALIDCALL's) */
#define D3D8_LOG_FAILED ((long)(int)0x8876086c)

void __stdcall D3DDevice_BeginVisibilityTest(void)
{
	trace("BeginVisibilityTest\n");
}

long __stdcall D3DDevice_EndVisibilityTest(unsigned long index)
{
	int fails = d3d8_log_end_count++ == d3d8_log_fail_end_at;

	trace("EndVisibilityTest %lu%s\n", index, fails ? " (fails)" : "");
	return fails ? D3D8_LOG_FAILED : S_OK;
}

long __stdcall D3DDevice_GetVisibilityTestResult(unsigned long index, unsigned int *result,
	unsigned long long *stamp)
{
	d3d8_log_read_count++;
	*result = 100 + (unsigned int)index * 10 + d3d8_log_read_count;
	*stamp = 7000 + d3d8_log_read_count;
	if (d3d8_log_incomplete_reads > 0)
	{
		d3d8_log_incomplete_reads--;
		trace("GetVisibilityTestResult %lu (incomplete)\n", index);
		return D3DERR_TESTINCOMPLETE;
	}
	trace("GetVisibilityTestResult %lu -> %u at %llu%s\n", index, *result, *stamp,
		d3d8_log_fail_read ? " (fails)" : "");
	return d3d8_log_fail_read ? D3D8_LOG_FAILED : S_OK;
}

/* the simple render states' values at the end; and, outside the trace, the
layouts the file made (the harness sums every moved file's against the
backend's room) */
void d3d8_log_end(void)
{
	int state;

	trace_note("layouts %u elements %u\n", (unsigned)rd_d3d8.layout_count, (unsigned)rd_d3d8.element_count);

	trace("render states:");
	for (state = 0; state < D3DRS_MAX; state++)
	{
		if (D3D__RenderState[state])
			trace(" %d=%u", state, (unsigned)D3D__RenderState[state]);
	}
	trace("\n");
}
