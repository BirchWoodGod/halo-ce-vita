/*
H2_SUN_SHADOWS_BGFX.INL

display.lighting "max" on a Halo 2 level, bgfx's device: the sun's shadow
map (port/linux/game/halo2/h2_sun_shadows.c sets it up each frame).

- halo_sun_shadow_frame: the frame's two cascades, each with two depth
  textures - the level's surfaces in one, the objects in the other - each
  drawn in a view of its own (BG_SUN_VIEW on), which bgfx draws before every
  other view of the frame (bgfx_set_view_order), so the draws later in the
  frame read the shadows of this frame's casters.
- each draw while halo_sun_shadow_casting is set (1 the objects' passes, 2
  the level's lightmap pass), opaque and writing depth, is drawn again into
  each cascade's texture of its kind: its own vertex program with the
  world-to-clip rows (c[-96] to c[-93]) the cascade's and the screen
  conversion (c[-38], c[-37]) none, a program that writes nothing but depth.
- the same draws are shaded after they are drawn: drawn again over
  themselves (depth less or equal, the color multiplied) by a program that
  finds where the world position (nv2a_world_output) falls in the cascades
  and darkens the sun's share of the light where an object's shadow covers
  it and the level's does not: the level's own shade is the lightmap's
  already, so it is not darkened twice (bg_sun_shade_fragment_source).

Included by d3d8_bgfx.inl, in a Halo 2 build.
*/

#define BG_SUN_VIEW 3990
#define BG_SUN_CASCADES 2
#define BG_SUN_KINDS 2
#define BG_SUN_UNIFORMS 9

extern int halo_sun_shadow_casting, halo_sun_shadow_drawn;

static struct
{
	BOOL frame;
	BOOL failed;
	BOOL order_set;
	int size;
	int cascades;
	/* [kind: 0 the objects, 1 the level][cascade] */
	bgfx_texture_handle_t depth[BG_SUN_KINDS][BG_SUN_CASCADES];
	bgfx_frame_buffer_handle_t framebuffer[BG_SUN_KINDS][BG_SUN_CASCADES];
	float rows[BG_SUN_CASCADES][4][4];
	float shade_uniforms[BG_SUN_UNIFORMS][4];
	struct bg_shader *fragment, *shade_fragment;
	unsigned long casts, shades, frames;
} bg_sun = { FALSE, FALSE, FALSE, 0, 0,
	{ { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE }, { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE } },
	{ { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE }, { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE } } };

static const char bg_sun_fragment_source[] =
	"#version 450 core\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"void main()\n"
	"{\n"
	"\tfragment_color = vec4(0.0);\n"
	"}\n";

/* the shade: h2u[0..5] the two cascades' rows (x, y, z), h2u[6] (strength,
each cascade's texel in world units times the offsets' scale, the rows'
direction on the texture), h2u[7] (toward the sun, an object's strength),
h2u[8] (the camera, a test view); tex12 and tex13 the level's cascades, tex14 and tex15 the objects'.
The objects' shadow is filtered over 4 by 4 texels (a tent over 3), the
level's tested only under it; a face turned from the sun takes none (its
light is not the sun's) */
static const char bg_sun_shade_fragment_source[] =
	"#version 450 core\n"
	"in vec3 xWorldPosition;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"uniform sampler2D tex12;\n"
	"uniform sampler2D tex13;\n"
	"uniform sampler2D tex14;\n"
	"uniform sampler2D tex15;\n"
	"uniform vec4 h2u[9];\n"
	"float sun_visible(sampler2D map, vec3 at)\n"
	"{\n"
	"\tvec2 size = vec2(textureSize(map, 0));\n"
	"\tvec2 t = at.xy * size - 0.5;\n"
	"\tvec2 f = fract(t);\n"
	"\tivec2 base = ivec2(floor(t)) - 1;\n"
	"\tivec2 top = ivec2(size) - 1;\n"
	"\tfloat sum = 0.0;\n"
	"\tfor (int y = 0; y < 4; y++)\n"
	"\t{\n"
	"\t\tfloat wy = y == 0 ? 1.0 - f.y : y == 3 ? f.y : 1.0;\n"
	"\t\tfor (int x = 0; x < 4; x++)\n"
	"\t\t{\n"
	"\t\t\tfloat wx = x == 0 ? 1.0 - f.x : x == 3 ? f.x : 1.0;\n"
	"\t\t\tfloat d = texelFetch(map, clamp(base + ivec2(x, y), ivec2(0), top), 0).r;\n"
	"\t\t\tsum += (at.z <= d ? 1.0 : 0.0) * wx * wy;\n"
	"\t\t}\n"
	"\t}\n"
	"\treturn sum / 9.0;\n"
	"}\n"
	"vec3 sun_at(int k, vec3 p)\n"
	"{\n"
	"\tvec4 w = vec4(p, 1.0);\n"
	"\tvec3 q = vec3(dot(h2u[k * 3], w), dot(h2u[k * 3 + 1], w), dot(h2u[k * 3 + 2], w));\n"
	"\treturn vec3(q.x * 0.5 + 0.5, q.y * h2u[6].w * 0.5 + 0.5, q.z);\n"
	"}\n"
	"void main()\n"
	"{\n"
	"\tvec3 p = xWorldPosition;\n"
	"\tvec3 face = cross(dFdx(p), dFdy(p));\n"
	"\tface *= inversesqrt(max(dot(face, face), 1e-12));\n"
	"\tif (dot(face, h2u[8].xyz - p) < 0.0) face = -face;\n"
	"\tfloat facing = dot(face, h2u[7].xyz);\n"
	"\tfloat share = smoothstep(0.0, 0.15, facing);\n"
	"\tfloat shade = 1.0;\n"
	"\tvec3 near_at = sun_at(0, p);\n"
	"\tint k = max(abs(near_at.x - 0.5), abs(near_at.y - 0.5)) < 0.47 ? 0 : 1;\n"
	"\tfloat texel = k == 0 ? h2u[6].y : h2u[6].z;\n"
	"\tfloat slope = sqrt(max(1.0 - facing * facing, 0.0)) / max(facing, 0.25);\n"
	"\tvec3 at = sun_at(k, p + face * texel * 1.5);\n"
	"\tat.z -= texel * (0.5 + slope) * length(h2u[k * 3 + 2].xyz);\n"
	"\tfloat edge = max(abs(at.x - 0.5), abs(at.y - 0.5)) * 2.0;\n"
	"\tfloat lit = 1.0;\n"
	"\tif (share > 0.0 && edge < 1.0 && at.z < 1.0)\n"
	"\t{\n"
	"\t\tlit = k == 0 ? sun_visible(tex14, at) : sun_visible(tex15, at);\n"
	"\t\tif (k == 1) lit = mix(lit, 1.0, smoothstep(0.8, 1.0, edge));\n"
	"\t\tif (lit < 1.0)\n"
	"\t\t{\n"
	"\t\t\tfloat level = k == 0 ? sun_visible(tex12, at) : sun_visible(tex13, at);\n"
	"\t\t\tlit = mix(1.0, lit, level);\n"
	"\t\t}\n"
	"\t\tshade = 1.0 - h2u[6].x * share * (1.0 - lit);\n"
	"\t}\n"
	"\tif (h2u[8].w > 0.5)\n"
	"\t{\n"
	"\t\tfragment_color = vec4(lit, share, float(k), 1.0);\n"
	"\t\treturn;\n"
	"\t}\n"
	"\tfragment_color = vec4(vec3(shade), 1.0);\n"
	"}\n";

static void bg_sun_free(void)
{
	int kind, index;

	for (kind = 0; kind < BG_SUN_KINDS; kind++)
	{
		for (index = 0; index < BG_SUN_CASCADES; index++)
		{
			if (BGFX_HANDLE_IS_VALID(bg_sun.framebuffer[kind][index]))
				bgfx_destroy_frame_buffer(bg_sun.framebuffer[kind][index]);
			if (BGFX_HANDLE_IS_VALID(bg_sun.depth[kind][index]))
				bgfx_destroy_texture(bg_sun.depth[kind][index]);
			bg_sun.framebuffer[kind][index] = (bgfx_frame_buffer_handle_t)BGFX_INVALID_HANDLE;
			bg_sun.depth[kind][index] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
		}
	}
	bg_sun.size = 0;
}

static BOOL bg_sun_programs(void)
{
	if (!bg_sun.fragment)
		bg_sun.fragment = bg_shader_get(bg_sun_fragment_source, TRUE, 0, "Halo 2 sun shadow pixel", FALSE);
	if (!bg_sun.shade_fragment)
		bg_sun.shade_fragment = bg_shader_get(bg_sun_shade_fragment_source, TRUE, 0, "Halo 2 sun shade pixel", FALSE);
	if (bg_sun.fragment->failed || bg_sun.shade_fragment->failed)
	{
		bg_sun.failed = TRUE;
		bg_log_once("LIGHTING max: the sun shadows' programs failed; none drawn");
		return FALSE;
	}
	if (!bg_shader_ready(bg_sun.fragment) || !bg_shader_ready(bg_sun.shade_fragment))
	{
		bg_shader_hurry(bg_sun.fragment);
		bg_shader_hurry(bg_sun.shade_fragment);
		return FALSE;
	}
	return TRUE;
}

/* (game side: h2_sun_shadows.c) the frame's cascades: rows, cascades * 16
floats, each cascade's world-to-light rows (x and y -1 to 1 across it, z 0
to 1 along the light, w 1); size their textures' side; uniforms the shade's
(BG_SUN_UNIFORMS of them). FALSE: none drawn this frame */
static int bg_sun_frame(const float *rows, int cascades, int size, const float *uniforms)
{
	const bgfx_caps_t *caps = bgfx_get_caps();
	int kind, index;

	bg_sun.frame = FALSE;
	halo_sun_shadow_drawn = 0;
	if (bg_sun.failed || !rows || !uniforms || cascades < 1 || size < 256 || !caps ||
		caps->limits.maxViews <= BG_SUN_VIEW + BG_SUN_KINDS * BG_SUN_CASCADES ||
		strcmp(bg_uniform_sources[BG_SUN_UNIFORM_DEPTH_RANGE].name, "depth_range") != 0)
	{
		return FALSE;
	}
	if (cascades > BG_SUN_CASCADES)
		cascades = BG_SUN_CASCADES;
	if ((uint32_t)size > caps->limits.maxTextureSize)
		size = (int)caps->limits.maxTextureSize;
	if (!bg_sun_programs())
		return FALSE;
	if (bg_sun.size != size)
	{
		bgfx_texture_format_t format = (caps->formats[BGFX_TEXTURE_FORMAT_D32F] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) ?
			BGFX_TEXTURE_FORMAT_D32F : bg.depth_format;
		BOOL made = TRUE;

		bg_sun_free();
		for (kind = 0; kind < BG_SUN_KINDS && made; kind++)
		{
			for (index = 0; index < BG_SUN_CASCADES && made; index++)
			{
				bg_sun.depth[kind][index] = bgfx_create_texture_2d((uint16_t)size, (uint16_t)size, false, 1, format,
					BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
				made = BGFX_HANDLE_IS_VALID(bg_sun.depth[kind][index]);
				if (made)
				{
					bg_sun.framebuffer[kind][index] = bgfx_create_frame_buffer_from_handles(1, &bg_sun.depth[kind][index], false);
					made = BGFX_HANDLE_IS_VALID(bg_sun.framebuffer[kind][index]);
				}
			}
		}
		if (!made)
		{
			bg_sun_free();
			bg_sun.failed = TRUE;
			bg_log_once("LIGHTING max: no depth texture for the sun shadows; none drawn");
			return FALSE;
		}
		bg_sun.size = size;
	}
	/* (once: the cascades' views drawn before the frame's own, which keep their order) */
	if (!bg_sun.order_set)
	{
		static bgfx_view_id_t order[4096];
		uint16_t count = caps->limits.maxViews > 4096 ? 4096 : (uint16_t)caps->limits.maxViews;
		uint16_t view, at = 0;

		for (view = 0; view < BG_SUN_KINDS * BG_SUN_CASCADES; view++)
			order[at++] = (bgfx_view_id_t)(BG_SUN_VIEW + view);
		for (view = 0; view < count; view++)
		{
			if (view < BG_SUN_VIEW || view >= BG_SUN_VIEW + BG_SUN_KINDS * BG_SUN_CASCADES)
				order[at++] = view;
		}
		bgfx_set_view_order(0, count, order);
		bg_sun.order_set = TRUE;
	}
	bg_sun.cascades = cascades;
	memcpy(bg_sun.rows, rows, sizeof(float) * 16 * (size_t)cascades);
	memcpy(bg_sun.shade_uniforms, uniforms, sizeof(bg_sun.shade_uniforms));
	for (kind = 0; kind < BG_SUN_KINDS; kind++)
	{
		for (index = 0; index < cascades; index++)
		{
			bgfx_view_id_t view = (bgfx_view_id_t)(BG_SUN_VIEW + kind * BG_SUN_CASCADES + index);

			bgfx_set_view_mode(view, BGFX_VIEW_MODE_SEQUENTIAL);
			bgfx_set_view_frame_buffer(view, bg_sun.framebuffer[kind][index]);
			bgfx_set_view_rect(view, 0, 0, (uint16_t)size, (uint16_t)size, 0.0f, 1.0f);
			bgfx_set_view_clear(view, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);
			bgfx_touch(view);
		}
	}
	bg_sun.frame = TRUE;
	halo_sun_shadow_drawn = 1;
	bg_sun.frames++;
	return TRUE;
}

/* (the frame presented) none until the next is set up */
static void bg_sun_frame_end(void)
{
	bg_sun.frame = FALSE;
	halo_sun_shadow_drawn = 0;
}

/* whether the draw is one of the frame's opaque ones the map takes: into
the device's back buffer, depth tested and written, not blended nor alpha
tested, triangles */
static BOOL bg_sun_opaque(uint64_t topology)
{
	uint64_t primitive = topology & BGFX_STATE_PT_MASK;

	return bg_sun.frame && halo_sun_shadow_casting > 0 && device.render_target &&
		device.render_target->Data == device.back_buffer.Data && D3D__RenderState[D3DRS_ZENABLE] &&
		D3D__RenderState[D3DRS_ZWRITEENABLE] && !D3D__RenderState[D3DRS_ALPHABLENDENABLE] &&
		!D3D__RenderState[D3DRS_ALPHATESTENABLE] && primitive != BGFX_STATE_PT_LINES &&
		primitive != BGFX_STATE_PT_POINTS && primitive != BGFX_STATE_PT_LINESTRIP;
}

/* a receiver's vertex program: the draw's, handing on the world position
(kept where the world form without the lighting and with the Light
effects' would be, which is never made: bg_vertex_shader_world) */
static struct bg_shader *bg_sun_vertex_shader(struct vertex_shader_object *program, BOOL immediate)
{
	void **slot = &program->bg_shader[12 + (immediate ? 1 : 0)];

	if (!*slot)
	{
		char *glsl;

		nv2a_world_output = 1;
		glsl = nv2a_vertex_shader_to_glsl(program->instructions, program->instruction_count, 0, NULL, FALSE);
		nv2a_world_output = 0;
		*slot = glsl ? bg_shader_get(glsl, FALSE, 0, "Halo 2 sun shadow vertex", FALSE) : &bg_failed_shader;
		free(glsl);
	}
	return *slot;
}

/* (bg_draw, just before its submit; its state, stencil and buffers set) the
draw again into each cascade of its kind, if it casts */
static void bg_sun_cast(struct vertex_shader_object *program, BOOL immediate, uint64_t topology, uint64_t state,
	uint32_t rgba, uint32_t stencil, uint32_t back_stencil)
{
	static const int rows_at[4] = { XGPU_VERTEX_CONSTANT_BIAS - 96, XGPU_VERTEX_CONSTANT_BIAS - 95,
		XGPU_VERTEX_CONSTANT_BIAS - 94, XGPU_VERTEX_CONSTANT_BIAS - 93 };
	const int scale_at = XGPU_VERTEX_CONSTANT_BIAS - 38, offset_at = XGPU_VERTEX_CONSTANT_BIAS - 37;
	float saved_rows[4][4], saved_scale[4], saved_offset[4], saved_viewport[2][4], saved_range[4];
	struct bg_shader *vertex;
	struct bg_program *entry;
	int cascade, row, kind;

	if (!bg_sun_opaque(topology))
		return;
	kind = halo_sun_shadow_casting == 2 ? 1 : 0;
	vertex = bg_vertex_shader_world(program, immediate, FALSE, FALSE, FALSE);
	if (!bg_shader_ready(vertex))
	{
		bg_shader_hurry(vertex);
		return;
	}
	entry = bg_program_entry(vertex, bg_sun.fragment);
	if (!entry || !BGFX_HANDLE_IS_VALID(entry->program))
		return;
	/* (all of the draw's uniforms with the casts: they are drawn in the shadow maps' views, in an order of
	their own, so none can count on an earlier draw's: bg_uniforms_sent) */
	bg_uniforms_send(TRUE);
	memcpy(saved_scale, device.constants[scale_at], sizeof(saved_scale));
	memcpy(saved_offset, device.constants[offset_at], sizeof(saved_offset));
	for (row = 0; row < 4; row++)
		memcpy(saved_rows[row], device.constants[rows_at[row]], sizeof(saved_rows[row]));
	memcpy(saved_viewport[0], bg_uniforms.viewport_scale, sizeof(saved_viewport[0]));
	memcpy(saved_viewport[1], bg_uniforms.viewport_offset, sizeof(saved_viewport[1]));
	memcpy(saved_range, bg_depth_range, sizeof(saved_range));
	/* (the screen conversion undone to nothing: the position written is the clip position the rows make) */
	device.constants[scale_at][0] = device.constants[scale_at][1] = device.constants[scale_at][2] = 1.0f;
	device.constants[scale_at][3] = 1.0f;
	device.constants[offset_at][0] = device.constants[offset_at][1] = device.constants[offset_at][2] = 0.0f;
	device.constants[offset_at][3] = 0.0f;
	bg_uniforms.viewport_scale[0] = bg_uniforms.viewport_scale[1] = bg_uniforms.viewport_scale[2] = 1.0f;
	bg_uniforms.viewport_scale[3] = 1.0f;
	bg_uniforms.viewport_offset[0] = 0.5f + bg_uniforms.screen_offset;
	bg_uniforms.viewport_offset[1] = 0.5f;
	bg_uniforms.viewport_offset[2] = bg_uniforms.viewport_offset[3] = 0.0f;
	bg_depth_range[0] = 0.0f;
	bg_depth_range[1] = 1.0f;
	bg_depth_range[2] = bg_depth_range[3] = 0.0f;
	bgfx_set_uniform(bg.uniforms[1], bg_uniforms.viewport_scale, 1);
	bgfx_set_uniform(bg.uniforms[2], bg_uniforms.viewport_offset, 1);
	bgfx_set_uniform(bg.uniforms[BG_SUN_UNIFORM_DEPTH_RANGE], bg_depth_range, 1);
	for (cascade = 0; cascade < bg_sun.cascades; cascade++)
	{
		for (row = 0; row < 4; row++)
			memcpy(device.constants[rows_at[row]], bg_sun.rows[cascade][row], sizeof(float) * 4);
		bgfx_set_uniform(bg.uniforms[0], &device.constants[0][0], XGPU_VERTEX_CONSTANT_COUNT);
		bgfx_set_state(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | (topology & BGFX_STATE_PT_MASK), 0);
		bgfx_set_stencil(BGFX_STENCIL_NONE, BGFX_STENCIL_NONE);
		bgfx_submit((bgfx_view_id_t)(BG_SUN_VIEW + kind * BG_SUN_CASCADES + cascade), entry->program, 0, BGFX_DISCARD_NONE);
		bg_sun.casts++;
	}
	/* (the draw's own again, for its submit) */
	memcpy(device.constants[scale_at], saved_scale, sizeof(saved_scale));
	memcpy(device.constants[offset_at], saved_offset, sizeof(saved_offset));
	for (row = 0; row < 4; row++)
		memcpy(device.constants[rows_at[row]], saved_rows[row], sizeof(saved_rows[row]));
	memcpy(bg_uniforms.viewport_scale, saved_viewport[0], sizeof(saved_viewport[0]));
	memcpy(bg_uniforms.viewport_offset, saved_viewport[1], sizeof(saved_viewport[1]));
	memcpy(bg_depth_range, saved_range, sizeof(saved_range));
	bgfx_set_uniform(bg.uniforms[0], &device.constants[0][0], XGPU_VERTEX_CONSTANT_COUNT);
	bgfx_set_uniform(bg.uniforms[1], bg_uniforms.viewport_scale, 1);
	bgfx_set_uniform(bg.uniforms[2], bg_uniforms.viewport_offset, 1);
	bgfx_set_uniform(bg.uniforms[BG_SUN_UNIFORM_DEPTH_RANGE], bg_depth_range, 1);
	bgfx_set_state(state, rgba);
	bgfx_set_stencil(stencil, back_stencil);
}

/* (bg_draw, before its submit) whether it is shaded after it: a draw that
casts, its color written */
static BOOL bg_sun_receives(uint64_t state)
{
	return bg_sun_opaque(state) && (state & BGFX_STATE_WRITE_RGB) != 0;
}

/* (bg_draw, after its submit, which kept its buffers) the sun's shadow over
it: multiplied into what it drew, where it is the nearest */
static void bg_sun_shade(struct vertex_shader_object *program, BOOL immediate, uint64_t topology, uint32_t stencil,
	uint32_t back_stencil)
{
	struct bg_shader *vertex = bg_sun_vertex_shader(program, immediate);
	struct bg_program *entry;
	int kind, cascade;

	if (!bg_shader_ready(vertex) || !(entry = bg_program_entry(vertex, bg_sun.shade_fragment)) ||
		!BGFX_HANDLE_IS_VALID(entry->program))
	{
		bg_shader_hurry(vertex);
		bgfx_discard(BGFX_DISCARD_ALL);
		return;
	}
	for (kind = 0; kind < BG_SUN_KINDS; kind++)
	{
		for (cascade = 0; cascade < BG_SUN_CASCADES; cascade++)
		{
			/* (the level's at 12 and 13, the objects' at 14 and 15) */
			uint8_t stage = (uint8_t)(12 + (1 - kind) * BG_SUN_CASCADES + cascade);
			bgfx_texture_handle_t texture = cascade < bg_sun.cascades ? bg_sun.depth[kind][cascade] : bg_sun.depth[kind][0];

			bgfx_set_texture(stage, bg.material_samplers[stage - 4], texture,
				BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		}
	}
	/* (an object's: the strength a unit's, h2u[7].w) */
	{
		float uniforms[BG_SUN_UNIFORMS][4];

		memcpy(uniforms, bg_sun.shade_uniforms, sizeof(uniforms));
		if (halo_sun_shadow_casting != 2)
			uniforms[6][0] = uniforms[7][3];
		bgfx_set_uniform(bg.h2u, &uniforms[0][0], BG_SUN_UNIFORMS);
	}
	bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | (topology & BGFX_STATE_PT_MASK) |
		BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_SRC_COLOR), 0);
	bgfx_set_stencil(stencil, back_stencil);
	bgfx_submit(bg.view, entry->program, 0, BGFX_DISCARD_ALL);
	bg_sun.shades++;
}

static void bg_sun_install(void)
{
	extern int (*halo_sun_shadow_frame)(const float *rows, int cascades, int size, const float *uniforms);

	halo_sun_shadow_frame = bg_sun_frame;
}
