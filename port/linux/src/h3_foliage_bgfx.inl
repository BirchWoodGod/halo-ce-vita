/*
H3_FOLIAGE_BGFX.INL (included at the end of d3d8_bgfx.inl, after
h3_frame_bgfx.inl)

A Halo 3 level's decorators - its grass, ferns, hanging vines and leaves -
drawn by bgfx (port/linux/game/halo2/h3_foliage.h): what h3_foliage_gl.inc
draws with OpenGL's instanced draws. Only OpenGL drew them, and a level made
for the instanced draw has no other decorators, so under bgfx a level had
none.

OpenGL draws a set's variant's run of placements as one instanced draw. The
shaders bgfx is given here are made from GLSL for four backends, and bgfx
hands instance data to each in its own way, so the placements are not
instance data: the vertex program pulls what it draws out of textures.

- The slot's meshes are in a float texture, two texels a vertex (position
  and u; v and the normal), 512 vertices a row.
- Its placements are in another, four texels a placement (position and
  size; the quaternion; white and its weight; one to spare), 256 a row, and
  each placement's baked light in a third, a texel each, 256 a row.
- The one vertex buffer holds the numbers 0 .. 65535. A draw of a run is
  placements x the variant's vertices of them: vertex n is the variant's
  vertex n mod its count, of placement n / its count past the run's first.
  A run of more than 65536 vertices is several draws.

The set's texture is the level's texture store's (h3_tex4.inc), made as a
bgfx texture: bg_h3t4. bgfx sets the store's make and bind but not its
stages' hook, so the store holds the decorators' textures alone - its
material passes' own programs are OpenGL's.

The colour written is the frame's (h3_frame_bgfx.inl): the root of albedo x
light x the bake's exposure. Opaque, depth tested and written, alpha tested
at 0.5 on the texture's alpha x the placement's fade.
*/

#include "../game/halo2/h3_foliage.h"
#include "../game/halo2/h3_tex4_gl.h"

/* ---------- the level's texture store's textures */

/* (h3_tex4.inc's H3T4_MAXIMUM_TEXTURES) */
#define BG_H3T4_TEXTURES 8192

static struct
{
	bgfx_texture_handle_t textures[BG_H3T4_TEXTURES];
	unsigned long generation[BG_H3T4_TEXTURES];
	unsigned long bytes_of[BG_H3T4_TEXTURES];
	BOOL made[BG_H3T4_TEXTURES];
	unsigned long long bytes;
	long count;
} bg_h3t4;

static void bg_h3t4_forget(int id)
{
	if (!bg_h3t4.made[id])
		return;
	if (BGFX_HANDLE_IS_VALID(bg_h3t4.textures[id]))
		bgfx_destroy_texture(bg_h3t4.textures[id]);
	bg_h3t4.made[id] = FALSE;
	bg_h3t4.bytes -= bg_h3t4.bytes_of[id];
	bg_h3t4.bytes_of[id] = 0;
	bg_h3t4.count--;
}

/* texture id of the store made from the caller's levels, in the disc's
blocks or 8-bit texels: 1 made, 0 not */
static int bg_h3t4_texture_make(int id, unsigned long generation, const struct h3t4_gl_upload *upload)
{
	bgfx_texture_format_t format;
	bgfx_texture_handle_t texture;
	unsigned long bytes = 0;
	int base, level, levels, full = 1, size;
	BOOL srgb;

	if (id < 0 || id >= BG_H3T4_TEXTURES || !bg.ready || !upload || upload->level_count < 1)
		return 0;
	/* (a channel swizzle is OpenGL's texture state; no decorator's texture
	has one) */
	if (upload->swizzle)
		return 0;
	base = upload->format % _h3t4_gl_srgb_offset;
	srgb = upload->format >= _h3t4_gl_srgb_offset;
	switch (base)
	{
	case _h3t4_gl_rgba8: format = BGFX_TEXTURE_FORMAT_RGBA8; break;
	case _h3t4_gl_rg8: format = BGFX_TEXTURE_FORMAT_RG8; break;
	case _h3t4_gl_bc1: case _h3t4_gl_bc1a: format = BGFX_TEXTURE_FORMAT_BC1; break;
	case _h3t4_gl_bc2: format = BGFX_TEXTURE_FORMAT_BC2; break;
	case _h3t4_gl_bc3: format = BGFX_TEXTURE_FORMAT_BC3; break;
	case _h3t4_gl_bc4: format = BGFX_TEXTURE_FORMAT_BC4; break;
	case _h3t4_gl_bc5: format = BGFX_TEXTURE_FORMAT_BC5; break;
	default: return 0;
	}
	/* (bgfx's mipmapped texture has every level down to 1 x 1: the levels
	given when they are those, else the first alone) */
	for (size = upload->levels[0].width > upload->levels[0].height ? upload->levels[0].width : upload->levels[0].height;
		size > 1; size >>= 1)
		full++;
	levels = upload->level_count == full ? full : 1;
	for (level = 1; level < levels; level++)
	{
		int width = upload->levels[0].width >> level, height = upload->levels[0].height >> level;

		if (upload->levels[level].width != (width > 0 ? width : 1) || upload->levels[level].height != (height > 0 ? height : 1))
			levels = 1;
	}
	if (upload->levels[0].width < 1 || upload->levels[0].height < 1 || upload->levels[0].width > 16384 ||
		upload->levels[0].height > 16384 ||
		!bgfx_is_texture_valid(0, false, 1, format, srgb ? BGFX_TEXTURE_SRGB : BGFX_TEXTURE_NONE))
		return 0;
	texture = bgfx_create_texture_2d((uint16_t)upload->levels[0].width, (uint16_t)upload->levels[0].height, levels > 1, 1,
		format, srgb ? BGFX_TEXTURE_SRGB : BGFX_TEXTURE_NONE, NULL, 0);
	if (!BGFX_HANDLE_IS_VALID(texture))
		return 0;
	for (level = 0; level < levels; level++)
	{
		const struct h3t4_gl_level *l = &upload->levels[level];

		bgfx_update_texture_2d(texture, 0, (uint8_t)level, 0, 0, (uint16_t)l->width, (uint16_t)l->height,
			bgfx_copy(l->data, (uint32_t)l->size), UINT16_MAX);
		bytes += l->size;
	}
	bg_h3t4_forget(id);
	bg_h3t4.textures[id] = texture;
	bg_h3t4.generation[id] = generation;
	bg_h3t4.made[id] = TRUE;
	bg_h3t4.bytes_of[id] = bytes;
	bg_h3t4.bytes += bytes;
	bg_h3t4.count++;
	return 1;
}

/* (no custom program's slot here: the draw that reads the texture binds it,
bg_h3_foliage_draw; 1 when it is made, so the store keeps it) */
static int bg_h3t4_texture_bind(int slot, int id, unsigned long generation, int sampler)
{
	(void)slot;
	(void)sampler;
	return id >= 0 && id < BG_H3T4_TEXTURES && bg_h3t4.made[id] && bg_h3t4.generation[id] == generation;
}

static void bg_h3t4_release(unsigned long keep_generation)
{
	int id;

	for (id = 0; id < BG_H3T4_TEXTURES; id++)
	{
		if (bg_h3t4.made[id] && (!keep_generation || bg_h3t4.generation[id] != keep_generation))
			bg_h3t4_forget(id);
	}
}

static void bg_h3t4_release_id(int id)
{
	if (id >= 0 && id < BG_H3T4_TEXTURES)
		bg_h3t4_forget(id);
}

static void bg_h3t4_texture_stats(long *count, unsigned long long *bytes)
{
	*count = bg_h3t4.count;
	*bytes = bg_h3t4.bytes;
}

/* the store's hooks, bgfx's (OpenGL's are set only once OpenGL is ready):
the make and the bind, and not the stages' - the level's make then keeps
the store for its decorators' textures alone (h3_tex4_gl.h) */
static void bg_h3t4_install(void)
{
	halo_h3t4_texture_make = bg_h3t4_texture_make;
	halo_h3t4_texture_bind = bg_h3t4_texture_bind;
	halo_h3t4_texture_stats = bg_h3t4_texture_stats;
	halo_h3t4_release = bg_h3t4_release;
	halo_h3t4_release_id = bg_h3t4_release_id;
}

/* ---------- the decorators */

enum
{
	BG_H3FO_UNIFORMS = 14,
	BG_H3FO_NUMBERS = 65536,
	BG_H3FO_MESH_ROW = 512,       /* vertices a row of the meshes' texture, two texels each */
	BG_H3FO_PLACEMENT_ROW = 256   /* placements a row of theirs, four texels each, and of their light's */
};

static const char bg_h3fo_vertex_source[] =
	"layout(location = 0) in vec4 a_position;\n"   /* x: the vertex's number in the draw */
	"uniform sampler2D tex1;\n"          /* the meshes */
	"uniform sampler2D tex2;\n"          /* the placements */
	"uniform sampler2D tex3;\n"          /* their baked light */
	"uniform sampler2D tex4;\n"          /* the wind's gust noise */
	"uniform vec4 h3fo[14];\n"
	"#define to_clip(i) h3fo[i]\n"       /* the world to clip space, its rows */
	"#define camera h3fo[4]\n"           /* xyz, the fade's distance factor */
	"#define fade h3fo[5]\n"             /* start, end */
	"#define params h3fo[6]\n"           /* x the map linear; y shader; z shaded dark; w shaded bright */
	"#define sun h3fo[7]\n"              /* xyz toward the sun; w debug */
	"#define sun_colour h3fo[8]\n"
	"#define run h3fo[9]\n"              /* the variant's first vertex, its vertices, the run's first placement */
	"#define wind(i) h3fo[11 + i]\n"    /* bend x y, oscillation, 1 on; 1 / gust size, the noise's offset x y, 1 noise bound; phase, frequency, 1 the original's program */
	"out vec4 xD0;\n"
	"out vec4 xT0;\n"
	"vec3 turned(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }\n"
	"void main()\n"
	"{\n"
	"	float number = floor(a_position.x + 0.5);\n"
	"	float placement = floor((number + 0.5) / run.y);\n"
	"	int m = int(run.x + number - placement * run.y + 0.5);\n"
	"	int p = int(run.z + placement + 0.5);\n"
	"	ivec2 mesh_at = ivec2((m % 512) * 2, m / 512);\n"
	"	ivec2 placed_at = ivec2((p % 256) * 4, p / 256);\n"
	"	vec4 mesh0 = texelFetch(tex1, mesh_at, 0);\n"
	"	vec4 mesh1 = texelFetch(tex1, mesh_at + ivec2(1, 0), 0);\n"
	"	vec4 at = texelFetch(tex2, placed_at, 0);\n"
	"	vec4 turn = texelFetch(tex2, placed_at + ivec2(1, 0), 0);\n"
	"	vec4 colour = texelFetch(tex2, placed_at + ivec2(2, 0), 0);\n"
	"	vec3 l = texelFetch(tex3, ivec2(p % 256, p / 256), 0).rgb;\n"
	"	vec3 normal = mesh1.yzw;\n"
	"	vec3 offset = turned(turn, mesh0.xyz * at.w);\n"
	"	vec3 world = at.xyz + offset;\n"
	/* (the "wind" sets: h3_foliage_gl.inc's sway, the same) */
	"	if (params.y < 0.5 && wind(0).w > 0.5 && wind(2).z > 0.5)\n"
	"	{\n"
	"		vec2 n = wind(1).w > 0.5 ? textureLod(tex4, at.xy * wind(1).x + wind(1).yz, 0.0).rg * 2.0 - 1.0 : vec2(0.0, 0.0);\n"
	"		vec2 push = (wind(0).xy + wind(0).z * n) * (colour.w * clamp(mesh0.z, 0.0, 1.0));\n"
	"		float h = 0.01 + at.w * mesh0.z;\n"
	"		float k = sqrt(abs(h / (h + dot(push, push))));\n"
	"		offset = turned(turn, vec3(mesh0.xy, mesh0.z * k) * at.w);\n"
	"		world = at.xyz + offset + vec3(push * k, 0.0);\n"
	"	}\n"
	"	else if (params.y < 0.5 && wind(0).w > 0.5)\n"
	"	{\n"
	"		float gust = wind(1).w > 0.5 ? textureLod(tex4, at.xy * wind(1).x + wind(1).yz, 0.0).r : 1.0;\n"
	"		float wave = sin(6.2831853 * (wind(2).x * wind(2).y + gust));\n"
	"		world.xy += wind(0).xy * (gust * (1.0 + wind(0).z * wave) * colour.w * clamp(mesh0.z, 0.0, 1.0));\n"
	"	}\n"
	"	float d = distance(camera.xyz, at.xyz);\n"
	"	float f = clamp(0.3 + 0.7 * (fade.y - d / camera.w) / max(fade.y - fade.x, 0.001), 0.0, 1.0);\n"
	/* (shaded sets: light x (dark + bright x saturate(cos)), cos between
	the sun and the vertex's turned offset from the placement's origin) */
	"	if (params.y > 4.5)\n"
	"	{\n"
	"		float c = dot(sun.xyz, offset) / max(length(offset), 1e-6);\n"
	"		l *= params.z + params.w * clamp(c, 0.0, 1.0);\n"
	"	}\n"
	/* (the sun sets: light += sun colour x weight x saturate(n . sun)) */
	"	if (abs(params.y - 3.0) < 0.5 && dot(normal, normal) > 0.5)\n"
	"		l += sun_colour.rgb * colour.w * clamp(dot(normalize(turned(turn, normal)), sun.xyz), 0.0, 1.0);\n"
	"	xT0 = vec4(mesh0.w, mesh1.x, f, 0.0);\n"
	"	xD0 = vec4(l, 1.0);\n"
	/* (fade <= 0.3: the placement is not drawn - past its set's end fade) */
	"	vec4 w1 = vec4(world, 1.0);\n"
	"	gl_Position = f <= 0.3 ? vec4(2.0, 2.0, 2.0, 1.0) : vec4(dot(to_clip(0), w1), dot(to_clip(1), w1), dot(to_clip(2), w1), dot(to_clip(3), w1));\n"
	"}\n";

static const char bg_h3fo_fragment_source[] =
	"in vec4 xD0;\n"
	"in vec4 xT0;\n"
	"uniform sampler2D tex0;\n"
	"uniform vec4 h3fo[14];\n"
	"#define params h3fo[6]\n"
	"#define sun h3fo[7]\n"
	"#define bake h3fo[10]\n"            /* x the bake's exposure, y the display scale (0.5 split screen) */
	"layout(location = 0) out vec4 fragment_color;\n"
	/* (the Xbox 360's piecewise gamma curve, 10-bit: h3_tex4.inc's) */
	"vec3 lin(vec3 v)\n"
	"{\n"
	"	if (params.x > 0.5) return v;\n"
	"	vec3 k = v * 255.0;\n"
	"	vec3 s = mix(mix(vec3(1.0), vec3(2.0), step(vec3(64.0), k)), mix(vec3(4.0), vec3(8.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"	vec3 l = s * k - mix(mix(vec3(0.0), vec3(64.0), step(vec3(64.0), k)), mix(vec3(256.0), vec3(1024.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"	return (l + l * s / 1024.0) / 1023.0;\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	vec4 t = texture(tex0, xT0.xy);\n"
	"	if (t.a * xT0.z < 0.5) discard;\n"
	"	vec3 shone = max(xD0.rgb, vec3(0.0)) * bake.x;\n"
	"	vec4 result = vec4(sqrt(max(lin(t.rgb), vec3(0.0)) * shone) * bake.y, 1.0);\n"
	/* (HALO_H3_FOLIAGE_DEBUG's views: the light, the albedo, the fade) */
	"	if (sun.w > 0.5 && sun.w < 1.5) result = vec4(sqrt(shone) * 0.5, 1.0);\n"
	"	if (sun.w > 1.5 && sun.w < 2.5) result = vec4(sqrt(lin(t.rgb)), 1.0);\n"
	"	if (sun.w > 2.5 && sun.w < 3.5) result = vec4(xT0.z, 1.0 - xT0.z, 0.0, 1.0);\n"
	"	fragment_color = result;\n"
	"}\n";

static struct
{
	bgfx_uniform_handle_t values, depth_range;
	bgfx_program_handle_t program;
	bgfx_vertex_layout_t layout;
	bgfx_vertex_buffer_handle_t numbers;
	BOOL made, failed;
	/* the slot's data in textures */
	bgfx_texture_handle_t meshes, placements, light;
	int slot;
	unsigned long generation, light_serial;
	long vertex_count, instance_count;
	uint16_t light_rows;
	long drawn, skipped, instances_drawn, frames;
} bg_h3fo = { .slot = -1 };

/* the decorators' program and its numbers, made as the renderer starts
(bg_initialize): a level is made for this draw or with its decorators baked
into its own geometry, so whether it can draw is known before */
static void bg_h3fo_make(void)
{
	struct bg_shader *vertex, *fragment;
	const bgfx_memory_t *memory;
	float *numbers;
	long index;

	bg_h3fo.program = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	bg_h3fo.numbers = (bgfx_vertex_buffer_handle_t)BGFX_INVALID_HANDLE;
	bg_h3fo.meshes = bg_h3fo.placements = bg_h3fo.light = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bg_h3fo.values = bgfx_create_uniform("h3fo", BGFX_UNIFORM_TYPE_VEC4, BG_H3FO_UNIFORMS);
	bg_h3fo.depth_range = bgfx_create_uniform("depth_range", BGFX_UNIFORM_TYPE_VEC4, 1);
	/* (the textures its vertex program reads are float ones) */
	if (!bgfx_is_texture_valid(0, false, 1, BGFX_TEXTURE_FORMAT_RGBA32F, BGFX_TEXTURE_NONE))
	{
		bg_h3fo.failed = TRUE;
		platform_log("bgfx: no RGBA32F textures here: a Halo 3 level's decorators are not drawn instanced");
		return;
	}
	vertex = bg_shader_get(bg_h3fo_vertex_source, FALSE, 0, "Halo 3 decorators vertex", TRUE);
	fragment = bg_shader_get(bg_h3fo_fragment_source, TRUE, 0, "Halo 3 decorators pixel", TRUE);
	if (!vertex->failed && !fragment->failed)
		bg_h3fo.program = bgfx_create_program(vertex->shader, fragment->shader, false);
	bgfx_vertex_layout_begin(&bg_h3fo.layout, BGFX_RENDERER_TYPE_NOOP);
	bgfx_vertex_layout_add(&bg_h3fo.layout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
	bgfx_vertex_layout_end(&bg_h3fo.layout);
	memory = bgfx_alloc(BG_H3FO_NUMBERS * 4 * sizeof(float));
	numbers = (float *)memory->data;
	for (index = 0; index < BG_H3FO_NUMBERS; index++)
	{
		numbers[index * 4] = (float)index;
		numbers[index * 4 + 1] = numbers[index * 4 + 2] = 0.0f;
		numbers[index * 4 + 3] = 1.0f;
	}
	bg_h3fo.numbers = bgfx_create_vertex_buffer(memory, &bg_h3fo.layout, BGFX_BUFFER_NONE);
	if (!BGFX_HANDLE_IS_VALID(bg_h3fo.program) || !BGFX_HANDLE_IS_VALID(bg_h3fo.numbers))
	{
		bg_h3fo.failed = TRUE;
		platform_log("bgfx: the Halo 3 decorators' program was not made: a level's decorators are not drawn instanced");
		return;
	}
	bg_h3fo.made = TRUE;
	bg_h3t4_install();
}

/* whether bgfx can draw the decorators (h3_foliage.c asks as a level is
made): with the frame pass, which their colour is written for */
static int bg_h3_foliage_capable(void)
{
	return bg_h3fo.made && !bg_h3fo.failed && bg_h3_frame_capable();
}

static void bg_h3_foliage_release(void)
{
	bg_h3fo.slot = -1;
	bg_h3fo.generation = 0;
	bg_h3fo.light_serial = 0;
	bg_h3fo.vertex_count = bg_h3fo.instance_count = 0;
	if (!bg.ready)
		return;
	if (BGFX_HANDLE_IS_VALID(bg_h3fo.meshes))
		bgfx_destroy_texture(bg_h3fo.meshes);
	if (BGFX_HANDLE_IS_VALID(bg_h3fo.placements))
		bgfx_destroy_texture(bg_h3fo.placements);
	if (BGFX_HANDLE_IS_VALID(bg_h3fo.light))
		bgfx_destroy_texture(bg_h3fo.light);
	bg_h3fo.meshes = bg_h3fo.placements = bg_h3fo.light = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
}

/* a float texture of rows of row_texels, holding count items of
item_texels texels each (zero past them); its memory to fill, and its rows */
static const bgfx_memory_t *bg_h3fo_texels(long count, int item_texels, int row_texels, uint16_t *rows)
{
	long needed = (count * item_texels + row_texels - 1) / row_texels;
	const bgfx_memory_t *memory;

	*rows = (uint16_t)(needed > 0 ? needed : 1);
	memory = bgfx_alloc((uint32_t)*rows * (uint32_t)row_texels * 4 * sizeof(float));
	memset(memory->data, 0, memory->size);
	return memory;
}

/* each placement's baked light, a texel each */
static const bgfx_memory_t *bg_h3fo_light(const struct halo_h3_foliage_frame *frame, uint16_t *rows)
{
	const bgfx_memory_t *memory = bg_h3fo_texels(frame->instance_count, 1, BG_H3FO_PLACEMENT_ROW, rows);
	float *out = (float *)memory->data;
	long index;

	for (index = 0; index < frame->instance_count; index++)
	{
		memcpy(out + index * 4, frame->light + index * 3, 3 * sizeof(float));
		out[index * 4 + 3] = 1.0f;
	}
	return memory;
}

/* the slot's meshes, placements and light as textures; FALSE if bgfx would
not make one (the slot is then not drawn, and tried again when its data
changes) */
static BOOL bg_h3fo_upload(const struct halo_h3_foliage_frame *frame)
{
	uint64_t flags = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	const bgfx_memory_t *memory;
	uint16_t rows;
	float *out;
	long index;

	bg_h3_foliage_release();
	bg_h3fo.slot = frame->slot;
	bg_h3fo.generation = frame->generation;
	bg_h3fo.light_serial = frame->light_serial;
	if (frame->vertex_count < 1 || frame->instance_count < 1 || !frame->vertices || !frame->instances || !frame->light ||
		frame->vertex_count > 16384L * BG_H3FO_MESH_ROW || frame->instance_count > 16384L * BG_H3FO_PLACEMENT_ROW)
		return FALSE;
	memory = bg_h3fo_texels(frame->vertex_count, 2, BG_H3FO_MESH_ROW * 2, &rows);
	out = (float *)memory->data;
	for (index = 0; index < frame->vertex_count; index++)
		memcpy(out + index * 8, frame->vertices + index * H3_FOLIAGE_VERTEX_FLOATS, 8 * sizeof(float));
	bg_h3fo.meshes = bgfx_create_texture_2d(BG_H3FO_MESH_ROW * 2, rows, false, 1, BGFX_TEXTURE_FORMAT_RGBA32F, flags, memory, 0);
	memory = bg_h3fo_texels(frame->instance_count, 4, BG_H3FO_PLACEMENT_ROW * 4, &rows);
	out = (float *)memory->data;
	for (index = 0; index < frame->instance_count; index++)
		memcpy(out + index * 16, frame->instances + index * H3_FOLIAGE_INSTANCE_FLOATS, H3_FOLIAGE_INSTANCE_FLOATS * sizeof(float));
	bg_h3fo.placements = bgfx_create_texture_2d(BG_H3FO_PLACEMENT_ROW * 4, rows, false, 1, BGFX_TEXTURE_FORMAT_RGBA32F, flags,
		memory, 0);
	/* (the light's is filled again as the level samples more of it) */
	memory = bg_h3fo_light(frame, &bg_h3fo.light_rows);
	bg_h3fo.light = bgfx_create_texture_2d(BG_H3FO_PLACEMENT_ROW, bg_h3fo.light_rows, false, 1, BGFX_TEXTURE_FORMAT_RGBA32F,
		flags, NULL, 0);
	if (BGFX_HANDLE_IS_VALID(bg_h3fo.light))
		bgfx_update_texture_2d(bg_h3fo.light, 0, 0, 0, 0, BG_H3FO_PLACEMENT_ROW, bg_h3fo.light_rows, memory, UINT16_MAX);
	if (!BGFX_HANDLE_IS_VALID(bg_h3fo.meshes) || !BGFX_HANDLE_IS_VALID(bg_h3fo.placements) ||
		!BGFX_HANDLE_IS_VALID(bg_h3fo.light))
	{
		bg_log_once("a Halo 3 level's decorators' textures could not be made: they are not drawn");
		return FALSE;
	}
	bg_h3fo.vertex_count = frame->vertex_count;
	bg_h3fo.instance_count = frame->instance_count;
	platform_log("h3 foliage: slot %d uploaded: %ld vertices, %ld placements (%.1f MB)", frame->slot, frame->vertex_count,
		frame->instance_count, ((double)frame->vertex_count * 32 + (double)frame->instance_count * 80) / 1048576.0);
	return TRUE;
}

static void bg_h3_foliage_draw(const struct halo_h3_foliage_frame *frame)
{
	static const float depth_range[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
	uint64_t point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	float values[BG_H3FO_UNIFORMS][4];
	unsigned short rect[4];
	BOOL has_depth = FALSE, wind_noise;
	int index;

	if (!bg.ready || !frame || !frame->draw_count || !bg_h3_foliage_capable())
		return;
	if (bg_h3fo.slot != frame->slot || bg_h3fo.generation != frame->generation)
		bg_h3fo_upload(frame);
	else if (bg_h3fo.light_serial != frame->light_serial && BGFX_HANDLE_IS_VALID(bg_h3fo.light) &&
		frame->instance_count == bg_h3fo.instance_count && frame->light)
	{
		uint16_t rows;
		const bgfx_memory_t *memory = bg_h3fo_light(frame, &rows);

		bgfx_update_texture_2d(bg_h3fo.light, 0, 0, 0, 0, BG_H3FO_PLACEMENT_ROW, rows, memory, UINT16_MAX);
		bg_h3fo.light_serial = frame->light_serial;
	}
	if (!BGFX_HANDLE_IS_VALID(bg_h3fo.meshes) || !BGFX_HANDLE_IS_VALID(bg_h3fo.placements) ||
		!BGFX_HANDLE_IS_VALID(bg_h3fo.light))
		return;
	if (!bg_bind_targets(&has_depth) ||
		!bg_target_rect((float)device.viewport.X, (float)device.viewport.Y, (float)device.viewport.Width,
			(float)device.viewport.Height, rect))
		return;
	memset(values, 0, sizeof(values));
	memcpy(values[0], frame->world_to_clip, 16 * sizeof(float));
	memcpy(values[4], frame->camera, 3 * sizeof(float));
	values[4][3] = frame->fade_factor;
	memcpy(values[7], frame->sun, 3 * sizeof(float));
	values[7][3] = (float)(frame->debug > 0 ? frame->debug : 0);
	memcpy(values[8], frame->sun_colour, 3 * sizeof(float));
	wind_noise = frame->wind_texture_id >= 0 && frame->wind_texture_id < BG_H3T4_TEXTURES && bg_h3t4.made[frame->wind_texture_id] &&
		bg_h3t4.generation[frame->wind_texture_id] == frame->texture_generation;
	values[11][0] = frame->wind_bend[0];
	values[11][1] = frame->wind_bend[1];
	values[11][2] = frame->wind_oscillation;
	values[11][3] = frame->wind_bend[0] != 0.0f || frame->wind_bend[1] != 0.0f || (frame->wind_measured && frame->wind_oscillation != 0.0f) ? 1.0f : 0.0f;
	values[12][0] = frame->wind_gust;
	values[12][1] = frame->wind_scroll[0];
	values[12][2] = frame->wind_scroll[1];
	values[12][3] = wind_noise ? 1.0f : 0.0f;
	values[13][0] = frame->wind_phase;
	values[13][1] = frame->wind_frequency;
	values[13][2] = frame->wind_measured ? 1.0f : 0.0f;
	values[13][3] = 0.0f;
	values[10][0] = frame->bake_exposure > 0.0f ? frame->bake_exposure : 1.0f;
	values[10][1] = frame->display_scale > 0.0f ? frame->display_scale : 1.0f;
	for (index = 0; index < frame->draw_count; index++)
	{
		const struct halo_h3_foliage_draw *draw = &frame->draws[index];
		const struct halo_h3_foliage_set *set;
		long per, each, first, left;
		uint64_t state;

		if (draw->set < 0 || draw->set >= frame->set_count || draw->variant < 0 || draw->variant >= H3_FOLIAGE_MAXIMUM_VARIANTS ||
			draw->count <= 0)
			continue;
		set = &frame->sets[draw->set];
		per = set->variant_count[draw->variant];
		if (set->texture_id < 0 || set->texture_id >= BG_H3T4_TEXTURES || !bg_h3t4.made[set->texture_id] ||
			bg_h3t4.generation[set->texture_id] != frame->texture_generation || per <= 0 || per > BG_H3FO_NUMBERS ||
			draw->first < 0 || draw->first + draw->count > bg_h3fo.instance_count ||
			set->variant_first[draw->variant] < 0 || set->variant_first[draw->variant] + per > bg_h3fo.vertex_count)
		{
			bg_h3fo.skipped++;
			continue;
		}
		bg_h3fo.drawn++;
		bg_h3fo.instances_drawn += draw->count;
		values[5][0] = set->fade_start;
		values[5][1] = set->fade_end;
		values[6][0] = (float)set->texture_linear;
		values[6][1] = (float)set->shader;
		values[6][2] = set->shaded_dark;
		values[6][3] = set->shaded_bright;
		state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | (has_depth ? BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL : 0) |
			(bg.target_samples > 1 ? BGFX_STATE_MSAA : 0);
		if (!set->two_sided)
			state |= frame->front_clockwise ? BGFX_STATE_CULL_CCW : BGFX_STATE_CULL_CW;
		/* (the placements a draw's numbers reach) */
		each = BG_H3FO_NUMBERS / per;
		for (first = draw->first, left = draw->count; left > 0; first += each, left -= each)
		{
			long count = left < each ? left : each;

			values[9][0] = (float)set->variant_first[draw->variant];
			values[9][1] = (float)per;
			values[9][2] = (float)first;
			bg_view_set(bg.framebuffer, rect, FALSE);
			bgfx_set_uniform(bg_h3fo.values, values, BG_H3FO_UNIFORMS);
			bgfx_set_uniform(bg_h3fo.depth_range, depth_range, 1);
			bgfx_set_vertex_buffer(0, bg_h3fo.numbers, 0, (uint32_t)(count * per));
			bgfx_set_texture(0, bg.samplers[0], bg_h3t4.textures[set->texture_id], 0);
			bgfx_set_texture(1, bg.samplers[1], bg_h3fo.meshes, point);
			bgfx_set_texture(2, bg.samplers[2], bg_h3fo.placements, point);
			bgfx_set_texture(3, bg.samplers[3], bg_h3fo.light, point);
			/* (the gust noise, repeating; none: the set's own texture bound and not read) */
			bgfx_set_texture(4, bg.material_samplers[0], bg_h3t4.textures[wind_noise ? frame->wind_texture_id : set->texture_id], 0);
			bgfx_set_state(state, 0);
			bgfx_submit(bg.view, bg_h3fo.program, 0, BGFX_DISCARD_ALL);
			bg.view_used = TRUE;
		}
	}
	/* (HALO_H3_FOLIAGE_LOG: what was drawn, now and then) */
	if (frame->debug < 0 && ++bg_h3fo.frames >= 120)
	{
		platform_log("h3 foliage: draws %.1f a frame, %.1f skipped (no texture), %.0f placements",
			(double)bg_h3fo.drawn / bg_h3fo.frames, (double)bg_h3fo.skipped / bg_h3fo.frames,
			(double)bg_h3fo.instances_drawn / bg_h3fo.frames);
		bg_h3fo.frames = bg_h3fo.drawn = bg_h3fo.skipped = bg_h3fo.instances_drawn = 0;
	}
}
