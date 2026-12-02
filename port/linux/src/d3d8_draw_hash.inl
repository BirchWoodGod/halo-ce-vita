/*
D3D8_DRAW_HASH.INL (included by d3d8_gl.c)

debug.draw_hash (HALO_DRAW_HASH, #1553): every draw and clear the game hands
this Direct3D layer, hashed as it arrives, before the layer gives it to
OpenGL, bgfx, Vulkan or a console's own renderer; at each present a line in
the log:

    draw hash: frame <n> tick <t> draws <d> clears <c> stream <hex> set <hex> picture <hex or ->

stream, set and picture are draw_hash.h's: the draws in order, the draws in
any order, and the frame's pixels (the game's back buffer, HUD included,
before the window's scaling and the port's overlay; OpenGL only, "-" on the
others). A draw's hash covers what decides its pixels:
- its kind, primitive and vertex count;
- the render target's and the depth buffer's address, format and size, the
  viewport and its scale;
- the vertex program's instructions and the declaration (each input's
  stream, offset, type and stride);
- the vertex constants the program reads (draw_hash_program_reads), NaNs as
  one: the others hold whatever the last draw left;
- every render state (the pixel shader's among them) as it decides the draw:
  the combiner stages past the count, a constant no input reads, and the
  states of a test or blend that is off are hashed as zeros
  (draw_hash_canonical_combiners); the texture stage states of each stage a
  texture is read in (the third coordinate's addressing for a cube or volume
  texture only);
- each such stage's texture: its format, size and pixels (a palette's
  colours too) or, for a render target, its address;
- the indices, and the bytes each input reads of each vertex drawn; the
  current value of an input the program reads that no stream feeds.
Addresses of the game's own memory (vertex buffers, textures) are left out,
their contents hashed instead: a texture loaded in another place or order
hashes the same.

For two runs to repeat frame for frame, make every frame one tick
(debug.fixed_step, xbox_kernel.c, with display.interpolation on):
tools/draw_hash.py runs two settings of one build that way and compares
each tick's frame. debug.draw_hash_trace (HALO_DRAW_HASH_TRACE) logs every
draw of that tick's first frame with its parts' hashes, to find which draw
and part two runs disagree on.

A developer's tool: a console's build has it with its developer tools only
(HALO_CONSOLE_NO_DRAW_HASH). Nothing is hashed, read back or logged unless
the setting is on. From Lord BirchWood's Vita port, with his permission.
*/

#include "draw_hash.h"

/* (the game's: the log line's tick) */
unsigned char game_time_initialized(void);
long game_time_get(void);

/* (all zeros to start, so that it sits in bss: a starting value here
would put its 96 KB in every build's executable) */
static struct
{
	BOOL read; /* the settings read */
	int on;
	/* debug.draw_hash_trace: the tick whose first frame is traced (-1:
	none), and whether this frame is (-1 until its first operation) */
	long trace_tick;
	int tracing;
	BOOL traced;
	struct draw_hash_frame frame;
	unsigned long operations;
	/* each texture's pixels hashed once a frame: (data, format, size) to
	the hash, for the frame it was made in */
	struct
	{
		unsigned long data, format, size, frame;
		uint64_t hash;
	} textures[4096];
} draw_hash;

static int draw_hash_enabled(void)
{
	if (!draw_hash.read)
	{
		draw_hash.read = TRUE;
		draw_hash.on = config_boolean("debug.draw_hash") ? 1 : 0;
		draw_hash.trace_tick = config_integer("debug.draw_hash_trace");
		draw_hash.tracing = -1;
		draw_hash_frame_begin(&draw_hash.frame);
		if (draw_hash.on)
			platform_log("draw hash: on (debug.draw_hash): a line each frame");
	}
	return draw_hash.on;
}

static uint64_t draw_hash_surface(uint64_t hash, const D3DSurface *surface)
{
	if (!surface)
		return draw_hash_word(hash, 0);
	hash = draw_hash_word(hash, (uint64_t)surface->Data);
	hash = draw_hash_word(hash, (uint64_t)surface->Format);
	return draw_hash_word(hash, (uint64_t)surface->Size);
}

static uint64_t draw_hash_targets(void)
{
	uint64_t hash = DRAW_HASH_SEED;
	float viewport[2] = { device.viewport.MinZ, device.viewport.MaxZ };

	hash = draw_hash_surface(hash, device.render_target);
	hash = draw_hash_surface(hash, device.depth_stencil);
	hash = draw_hash_word(hash, (uint64_t)device.viewport.X);
	hash = draw_hash_word(hash, (uint64_t)device.viewport.Y);
	hash = draw_hash_word(hash, (uint64_t)device.viewport.Width);
	hash = draw_hash_word(hash, (uint64_t)device.viewport.Height);
	hash = draw_hash_floats(hash, viewport, 2);
	hash = draw_hash_floats(hash, device.viewport_scale, 4);
	return draw_hash_floats(hash, device.viewport_offset, 4);
}

/* a texture's pixels, once a frame (a texture still loading changes) */
static uint64_t draw_hash_texture_pixels(const D3DBaseTexture *texture)
{
	unsigned long slot = (unsigned long)(((uint64_t)texture->Data * 0x9e3779b1u ^ texture->Format ^
		(uint64_t)texture->Size * 31u) % (sizeof(draw_hash.textures) / sizeof(draw_hash.textures[0])));
	struct xgpu_texture_description description;
	unsigned long size;
	uint64_t hash;

	if (draw_hash.textures[slot].frame == device.frame + 1 && draw_hash.textures[slot].data == texture->Data &&
		draw_hash.textures[slot].format == texture->Format && draw_hash.textures[slot].size == texture->Size)
	{
		return draw_hash.textures[slot].hash;
	}
	xgpu_texture_describe(texture->Format, texture->Size, &description);
	/* (as xgpu_texture_get: no larger than the device takes) */
	if (description.depth > 1 ? description.width > 512 || description.height > 512 || description.depth > 512 :
		description.width > 4096 || description.height > 4096)
	{
		size = 0;
	}
	else
		size = xgpu_texture_face_size(&description) * (description.cube_map ? 6 : 1);
	hash = draw_hash_bytes(DRAW_HASH_SEED, PLATFORM_PHYSICAL_TO_VIRTUAL(texture->Data), size);
	draw_hash.textures[slot].data = texture->Data;
	draw_hash.textures[slot].format = texture->Format;
	draw_hash.textures[slot].size = texture->Size;
	draw_hash.textures[slot].frame = device.frame + 1;
	draw_hash.textures[slot].hash = hash;
	return hash;
}

static uint64_t draw_hash_textures(void)
{
	uint64_t hash = DRAW_HASH_SEED;
	int stage;

	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		const D3DBaseTexture *texture = device.textures[stage];
		unsigned long mode = stage_texture_mode(stage);

		hash = draw_hash_word(hash, mode);
		/* (no texture read: as bind_textures) */
		if (!texture || !texture->Data || mode == 0 || mode == 0x04 || mode == 0x05 || mode == 0x11)
		{
			hash = draw_hash_word(hash, 0);
			continue;
		}
		hash = draw_hash_word(hash, (uint64_t)texture->Format);
		hash = draw_hash_word(hash, (uint64_t)texture->Size);
		hash = draw_hash_word(hash, (uint64_t)(texture->Common &
			(D3DCOMMON_PORT_PC_LAYOUT | D3DCOMMON_PORT_PC_METER | D3DCOMMON_PORT_PC_MULTIPURPOSE)));
		if (xgpu_render_target_find(texture->Data))
		{
			/* a render target: what was drawn into it is hashed with those
			draws */
			hash = draw_hash_word(hash, 0x7267ULL);
			hash = draw_hash_word(hash, (uint64_t)texture->Data);
		}
		else if (texture->Data == 0xffffffffUL)
		{
			/* an MCC texture, outside the game's memory (mcc_texture_bridge.c):
			its format and size */
			hash = draw_hash_word(hash, 0x6d6363ULL);
		}
		else
			hash = draw_hash_word(hash, draw_hash_texture_pixels(texture));
		if (device.palettes[stage] && device.palettes[stage]->Data)
			hash = draw_hash_bytes(hash, PLATFORM_PHYSICAL_TO_VIRTUAL(device.palettes[stage]->Data),
				256 * sizeof(D3DCOLOR));
	}
	return hash;
}

/* (draw_hash.h's numbers are the Xbox's) */
typedef char draw_hash_combiner_states_check[(D3DRS_PSALPHAINPUTS0 == DRAW_HASH_PS_ALPHA_INPUTS &&
	D3DRS_PSFINALCOMBINERINPUTSEFG == DRAW_HASH_PS_FINAL_EFG && D3DRS_PSCONSTANT1_0 == DRAW_HASH_PS_CONSTANT1 &&
	D3DRS_PSALPHAOUTPUTS0 == DRAW_HASH_PS_ALPHA_OUTPUTS && D3DRS_PSRGBINPUTS0 == DRAW_HASH_PS_RGB_INPUTS &&
	D3DRS_PSFINALCOMBINERCONSTANT1 == DRAW_HASH_PS_FINAL_CONSTANT1 && D3DRS_PSRGBOUTPUTS0 == DRAW_HASH_PS_RGB_OUTPUTS &&
	D3DRS_PSCOMBINERCOUNT == DRAW_HASH_PS_COMBINER_COUNT && D3DRS_PS_MAX == DRAW_HASH_PS_STATES &&
	sizeof(DWORD) == sizeof(uint32_t)) ? 1 : -1];

static uint64_t draw_hash_states(void)
{
	uint64_t hash = DRAW_HASH_SEED;
	int stage;

	DWORD states[D3DRS_MAX];

	/* (as the draw is decided by them: draw_hash_canonical_combiners for the
	pixel shader's; a test or blend that is off leaves its other states
	deciding nothing) */
	memcpy(states, D3D__RenderState, sizeof(states));
	draw_hash_canonical_combiners((const uint32_t *)D3D__RenderState, (uint32_t *)states);
	if (!states[D3DRS_ZENABLE])
		states[D3DRS_ZFUNC] = states[D3DRS_ZWRITEENABLE] = 0;
	if (!states[D3DRS_ALPHABLENDENABLE])
		states[D3DRS_SRCBLEND] = states[D3DRS_DESTBLEND] = states[D3DRS_BLENDOP] = states[D3DRS_BLENDCOLOR] = 0;
	if (!states[D3DRS_ALPHATESTENABLE])
		states[D3DRS_ALPHAREF] = states[D3DRS_ALPHAFUNC] = 0;
	if (!states[D3DRS_STENCILENABLE])
	{
		states[D3DRS_STENCILZFAIL] = states[D3DRS_STENCILPASS] = states[D3DRS_STENCILFUNC] = 0;
		states[D3DRS_STENCILREF] = states[D3DRS_STENCILMASK] = states[D3DRS_STENCILWRITEMASK] = 0;
		states[D3DRS_STENCILFAIL] = 0;
	}
	if (!states[D3DRS_FOGENABLE])
	{
		states[D3DRS_FOGTABLEMODE] = states[D3DRS_FOGSTART] = states[D3DRS_FOGEND] = 0;
		states[D3DRS_FOGDENSITY] = states[D3DRS_FOGCOLOR] = 0;
	}
	hash = draw_hash_bytes(hash, states, sizeof(states));
	hash = draw_hash_word(hash, (uint64_t)device.shader_constant_mode);
	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		unsigned long mode = stage_texture_mode(stage);
		const D3DBaseTexture *texture = device.textures[stage];
		DWORD texture_states[D3DTSS_MAX];

		if (mode == 0)
			continue;
		/* (the third coordinate's addressing is a cube's or a volume's: a
		flat texture's stage keeps what the last cube left there) */
		memcpy(texture_states, D3D__TextureState[stage], sizeof(texture_states));
		if (texture && texture->Data)
		{
			struct xgpu_texture_description description;

			xgpu_texture_describe(texture->Format, texture->Size, &description);
			if (!description.cube_map && description.depth <= 1)
				texture_states[D3DTSS_ADDRESSW] = 0;
		}
		hash = draw_hash_bytes(hash, texture_states, sizeof(texture_states));
	}
	return hash;
}

/* the inputs the streams feed (the declaration's) */
static uint32_t draw_hash_streamed_inputs(const struct vertex_shader_object *declaration)
{
	uint32_t inputs = 0;
	unsigned long index;

	for (index = 0; declaration && index < declaration->element_count; index++)
	{
		const struct vertex_element *element = &declaration->elements[index];

		if (device.streams[element->stream].data && element->type != D3DVSDT_NONE)
			inputs |= 1u << element->reg;
	}
	return inputs;
}

/* the bytes each streamed input reads of vertices first to last */
static uint64_t draw_hash_vertices(uint64_t hash, const struct vertex_shader_object *declaration,
	const struct draw_hash_reads *reads, unsigned long first, unsigned long last)
{
	unsigned long index, vertex;

	for (index = 0; declaration && index < declaration->element_count; index++)
	{
		const struct vertex_element *element = &declaration->elements[index];
		unsigned long stride = device.streams[element->stream].stride;
		const unsigned char *base;

		if (!device.streams[element->stream].data || element->type == D3DVSDT_NONE ||
			!(reads->inputs & (1u << element->reg)))
		{
			continue;
		}
		base = PLATFORM_PHYSICAL_TO_VIRTUAL(device.streams[element->stream].data);
		hash = draw_hash_word(hash, element->reg);
		if (!stride)
		{
			/* (one vertex for all) */
			hash = draw_hash_bytes(hash, base + element->offset, element->bytes);
			continue;
		}
		for (vertex = first; vertex <= last; vertex++)
			hash = draw_hash_bytes(hash, base + vertex * stride + element->offset, element->bytes);
	}
	return hash;
}

/* whether this frame's draws are logged: the first frame drawn at the
tick debug.draw_hash_trace names (with debug.fixed_step, the same moment in
every run, whatever frame number it is) */
static int draw_hash_tracing(void)
{
	if (draw_hash.tracing < 0)
	{
		long tick = game_time_initialized() ? game_time_get() : -1;

		draw_hash.tracing = draw_hash.trace_tick >= 0 && tick == draw_hash.trace_tick && !draw_hash.traced;
		if (draw_hash.tracing)
			draw_hash.traced = TRUE;
	}
	return draw_hash.tracing;
}

static void draw_hash_log_operation(const char *kind, uint64_t draw, const uint64_t parts[NUMBER_OF_DRAW_HASH_PARTS])
{
	platform_log("draw hash trace: frame %lu op %lu %s %016llx parts %016llx %016llx %016llx %016llx %016llx %016llx %016llx",
		device.frame, draw_hash.operations, kind, (unsigned long long)draw, (unsigned long long)parts[0],
		(unsigned long long)parts[1], (unsigned long long)parts[2], (unsigned long long)parts[3],
		(unsigned long long)parts[4], (unsigned long long)parts[5], (unsigned long long)parts[6]);
}

/* a draw: kind 0 vertices (first..first+count-1), 1 indexed (indices), 2
immediate (device.immediate_vertices) */
static void draw_hash_draw(int kind, D3DPRIMITIVETYPE primitive_type, unsigned long first, unsigned long count,
	const WORD *indices)
{
	static const char *const kinds[] = { "draw", "indexed", "immediate" };
	const struct vertex_shader_object *program = current_program();
	const struct vertex_shader_object *declaration = device.vertex_shader;
	struct draw_hash_reads reads;
	uint64_t parts[NUMBER_OF_DRAW_HASH_PARTS];
	uint64_t hash, draw;
	unsigned long index;
	uint32_t streamed;
	int reg;

	if (program && program->instructions)
		draw_hash_program_reads((const uint32_t *)program->instructions, program->instruction_count, &reads);
	else
	{
		memset(&reads, 0, sizeof(reads));
		reads.inputs = 0xffff;
	}
	streamed = kind == 2 ? 0 : draw_hash_streamed_inputs(declaration);

	parts[_draw_hash_part_kind] = draw_hash_word(draw_hash_word(draw_hash_word(DRAW_HASH_SEED, (uint64_t)kind),
		(uint64_t)primitive_type), count);
	parts[_draw_hash_part_targets] = draw_hash_targets();

	hash = DRAW_HASH_SEED;
	if (program && program->instructions)
		hash = draw_hash_bytes(hash, program->instructions, program->instruction_count * 4 * sizeof(DWORD));
	for (index = 0; declaration && kind != 2 && index < declaration->element_count; index++)
	{
		const struct vertex_element *element = &declaration->elements[index];

		hash = draw_hash_word(hash, (uint64_t)element->reg | (uint64_t)element->stream << 8 |
			(uint64_t)element->type << 16 | (uint64_t)element->bytes << 24 | (uint64_t)element->offset << 32);
		hash = draw_hash_word(hash, device.streams[element->stream].data ? device.streams[element->stream].stride :
			0xffffffffULL);
	}
	parts[_draw_hash_part_program] = hash;

	hash = DRAW_HASH_SEED;
	for (index = 0; index < DRAW_HASH_CONSTANT_COUNT; index++)
	{
		if (reads.constants[index / 32] & (1u << (index % 32)))
		{
			hash = draw_hash_word(hash, index);
			hash = draw_hash_floats(hash, device.constants[index], 4);
		}
	}
	parts[_draw_hash_part_constants] = hash;
	parts[_draw_hash_part_states] = draw_hash_states();
	parts[_draw_hash_part_textures] = draw_hash_textures();

	hash = DRAW_HASH_SEED;
	if (kind == 2)
	{
		/* (every vertex holds all sixteen inputs) */
		for (index = 0; index < count; index++)
		{
			for (reg = 0; reg < XGPU_VERTEX_ATTRIBUTE_COUNT; reg++)
			{
				if (reads.inputs & (1u << reg))
					hash = draw_hash_floats(hash,
						device.immediate_vertices + (index * XGPU_VERTEX_ATTRIBUTE_COUNT + reg) * 4, 4);
			}
		}
	}
	else if (kind == 1)
	{
		unsigned long low = 0xffffffffUL, high = 0;

		hash = draw_hash_bytes(hash, indices, count * sizeof(WORD));
		for (index = 0; indices && index < count; index++)
		{
			if (indices[index] < low)
				low = indices[index];
			if (indices[index] > high)
				high = indices[index];
		}
		if (indices && count)
			hash = draw_hash_vertices(hash, declaration, &reads, device.base_vertex_index + low,
				device.base_vertex_index + high);
	}
	else if (count)
		hash = draw_hash_vertices(hash, declaration, &reads, first, first + count - 1);
	/* the inputs read that no stream feeds: their current values */
	for (reg = 0; reg < XGPU_VERTEX_ATTRIBUTE_COUNT; reg++)
	{
		if (kind != 2 && (reads.inputs & ~streamed & (1u << reg)))
			hash = draw_hash_floats(hash, device.attributes[reg], 4);
	}
	parts[_draw_hash_part_vertices] = hash;

	draw = draw_hash_of_parts(parts);
	draw_hash_frame_add(&draw_hash.frame, draw, 0);
	if (draw_hash_tracing())
		draw_hash_log_operation(kinds[kind], draw, parts);
	draw_hash.operations++;
}

static void draw_hash_clear(DWORD count, CONST D3DRECT *rectangles, DWORD flags, D3DCOLOR color, float z,
	DWORD stencil)
{
	uint64_t parts[NUMBER_OF_DRAW_HASH_PARTS] = { 0 };
	uint64_t hash = DRAW_HASH_SEED;
	uint64_t draw;
	DWORD index;

	hash = draw_hash_word(hash, 0xc1ea);
	hash = draw_hash_word(hash, flags);
	hash = draw_hash_word(hash, color);
	hash = draw_hash_floats(hash, &z, 1);
	hash = draw_hash_word(hash, stencil);
	hash = draw_hash_word(hash, rectangles ? count : 0);
	for (index = 0; rectangles && index < count; index++)
	{
		hash = draw_hash_word(hash, (uint64_t)(int64_t)rectangles[index].x1);
		hash = draw_hash_word(hash, (uint64_t)(int64_t)rectangles[index].y1);
		hash = draw_hash_word(hash, (uint64_t)(int64_t)rectangles[index].x2);
		hash = draw_hash_word(hash, (uint64_t)(int64_t)rectangles[index].y2);
	}
	parts[_draw_hash_part_kind] = hash;
	parts[_draw_hash_part_targets] = draw_hash_targets();
	draw = draw_hash_of_parts(parts);
	draw_hash_frame_add(&draw_hash.frame, draw, 1);
	if (draw_hash_tracing())
		draw_hash_log_operation("clear", draw, parts);
	draw_hash.operations++;
}

/* the frame's line; picture is the frame's pixels when known */
static void draw_hash_present(const uint64_t *picture)
{
	long tick = game_time_initialized() ? game_time_get() : -1;
	char picture_text[24] = "-";

	if (picture)
		snprintf(picture_text, sizeof(picture_text), "%016llx", (unsigned long long)*picture);
	platform_log("draw hash: frame %lu tick %ld draws %lu clears %lu stream %016llx set %016llx picture %s",
		device.frame, tick, draw_hash.frame.draws, draw_hash.frame.clears,
		(unsigned long long)draw_hash.frame.stream, (unsigned long long)draw_hash.frame.set, picture_text);
	draw_hash_frame_begin(&draw_hash.frame);
	draw_hash.operations = 0;
	draw_hash.tracing = -1;
}

/* the back buffer's colours as shown (read as 8-bit RGBA: a half-float one
is converted), without its alpha, which the game uses as scratch and the
window ignores (write_screenshot_from); the read framebuffer left bound to
it */
static uint64_t draw_hash_picture(const struct render_target_entry *back_buffer)
{
	unsigned long width = back_buffer->target.gl_width, height = back_buffer->target.gl_height;
	unsigned char *pixels = malloc(width * height * 4);
	unsigned long pixel;
	uint64_t hash;

	glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_get(back_buffer->target.texture, 0));
	if (!pixels)
		return 0;
	glReadPixels(0, 0, (GLsizei)width, (GLsizei)height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	for (pixel = 0; pixel < width * height; pixel++)
		pixels[pixel * 4 + 3] = 0;
	hash = draw_hash_bytes(draw_hash_word(DRAW_HASH_SEED, width << 16 | height), pixels, width * height * 4);
	free(pixels);
	return hash;
}
