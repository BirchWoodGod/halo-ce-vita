/*
H3_FOLIAGE_GL.INC (included at the end of d3d8_gl.c) - a Halo 3 level's decorators drawn (h3_foliage.h).

One slot's meshes (every set's variants, triangles) and placements in GL buffers, made again when the slot or its data
changes; each placement's light in a buffer of its own (refilled as h3_foliage_make.inc samples more of them). A draw
is a set's variant's run of placements, instanced (one vertex buffer of the meshes, one of the placements, base
instance its first). Into the frame's targets as the level's own draws go (bind_targets, apply_raster_state: the
frame's viewport, its float colour target and its depth), depth tested and written, opaque, alpha tested at 0.5 on the
texture's alpha x the placement's fade (as Halo 3 does): no blending, no alpha to coverage; the two-sided
sets not culled, the others' back faces culled.

The colour written is the frame's (h3_frame.c): the root of (albedo x light x the bake's exposure) - the texture's albedo
in linear light, the placement's baked light (as Halo 3 lights its decorators: its
own bytes, no lightmap), x the shaded sets' dark + bright x saturate(cos), cos per vertex between the sun and the
vertex's turned offset from the placement's origin (no mesh normal). The frame pass hazes it by its depth and
exposes it as every level surface.
*/

#include "../game/halo2/h3_foliage.h"

/* (GL 4.2's instancing, not in gl.h's table: looked up once here, through SDL as gl_functions.c does) */
extern void (*SDL_GL_GetProcAddress(char const *proc))(void);
static void (*h3_foliage_glVertexAttribDivisor)(GLuint index, GLuint divisor);
static void (*h3_foliage_glDrawArraysInstancedBaseInstance)(GLenum mode, GLint first, GLsizei count, GLsizei instances, GLuint base);
/* (a context without base instances - macOS's 4.1, an older driver's 3.3: the instance attributes are pointed at the
first instance before each plain instanced draw instead) */
static void (*h3_foliage_glDrawArraysInstanced)(GLenum mode, GLint first, GLsizei count, GLsizei instances);

static struct
{
	GLuint program, vertex_array, vertices, instances, light;
	BOOL failed;
	int slot;
	unsigned long generation, light_serial;
	long vertex_count, instance_count;
	GLint to_clip, camera, fade, params, sun, sun_colour, map, bake, wind, gust_noise;
	GLuint query;
	BOOL query_pending;
	double gpu_ms_sum;
	long gpu_frames;
	long drawn, skipped, instances_drawn;
} h3_foliage_gl = { 0, 0, 0, 0, 0, FALSE, -1, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, FALSE, 0.0, 0, 0, 0, 0 };

static const char h3_foliage_vertex_source[] =
	"#version 450 core\n"
	"layout(location = 0) in vec3 position;\n"
	"layout(location = 1) in vec2 coordinate;\n"
	"layout(location = 2) in vec4 at;\n"          /* the placement: position, size (|q|^2) */
	"layout(location = 3) in vec4 turn;\n"        /* its quaternion, of unit length */
	"layout(location = 4) in vec4 colour;\n"      /* white; w its weight (the wind sets' sway, the sun sets' sun) */
	"layout(location = 5) in vec3 light;\n"       /* its baked light, linear */
	"layout(location = 6) in vec3 normal;\n"      /* the mesh normal, 0 unknown */
	"uniform vec4 to_clip[4];\n"
	"uniform vec4 camera;\n"                     /* xyz, the fade's distance factor */
	"uniform vec4 fade;\n"                       /* start, end */
	"uniform vec4 params;\n"                     /* x the map linear; y shader; z shaded dark; w shaded bright */
	"uniform vec4 sun;\n"                        /* xyz toward the sun; w debug */
	"uniform vec4 sun_colour;\n"                 /* the sun sets' sun colour */
	"uniform vec4 wind[3];\n"                    /* bend x y, oscillation, 1 on; 1 / gust size, the noise's offset x y, 1 noise bound; phase, frequency, 1 the original's program */
	"uniform sampler2D gust_noise;\n"
	"out vec2 v_coordinate;\n"
	"out vec3 v_light;\n"
	"out float v_fade;\n"
	"vec3 turned(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }\n"
	"void main()\n"
	"{\n"
	"	vec3 offset = turned(turn, position * at.w);\n"
	"	vec3 world = at.xyz + offset;\n"
	/* (the "wind" sets, shader 0, as the original's decorator wind program: the gust noise at the placement (world
	x, y over the gust size plus its offset carried along the wind; two channels, each read -1..1) times the
	oscillation, plus the bend vector, times the placement's weight and the mesh vertex's height held to 0..1 (the foot
	stays planted) is how far the vertex goes across; the bent vertex's height and that push are both shortened by
	sqrt(h / (h + push^2)), h = 0.01 + the vertex's height times the placement's size, so a blade leans rather than
	stretches. wind[2].z 0: the earlier stand-in, bend x noise x (1 + oscillation x a wave)) */
	"	if (params.y < 0.5 && wind[0].w > 0.5 && wind[2].z > 0.5)\n"
	"	{\n"
	"		vec2 n = wind[1].w > 0.5 ? textureLod(gust_noise, at.xy * wind[1].x + wind[1].yz, 0.0).rg * 2.0 - 1.0 : vec2(0.0);\n"
	"		vec2 push = (wind[0].xy + wind[0].z * n) * (colour.w * clamp(position.z, 0.0, 1.0));\n"
	"		float h = 0.01 + at.w * position.z;\n"
	"		float k = sqrt(abs(h / (h + dot(push, push))));\n"
	"		offset = turned(turn, vec3(position.xy, position.z * k) * at.w);\n"
	"		world = at.xyz + offset + vec3(push * k, 0.0);\n"
	"	}\n"
	"	else if (params.y < 0.5 && wind[0].w > 0.5)\n"
	"	{\n"
	"		float gust = wind[1].w > 0.5 ? textureLod(gust_noise, at.xy * wind[1].x + wind[1].yz, 0.0).r : 1.0;\n"
	"		float wave = sin(6.2831853 * (wind[2].x * wind[2].y + gust));\n"
	"		world.xy += wind[0].xy * (gust * (1.0 + wind[0].z * wave) * colour.w * clamp(position.z, 0.0, 1.0));\n"
	"	}\n"
	"	float d = distance(camera.xyz, at.xyz);\n"
	"	float f = clamp(0.3 + 0.7 * (fade.y - d / camera.w) / max(fade.y - fade.x, 0.001), 0.0, 1.0);\n"
	"	vec3 l = light;\n"
	/* (shaded sets: light x (dark + bright x saturate(cos)), cos = the sun's direction . the vertex's offset from the
	placement's origin, turned, normalised - per vertex, as Halo 3's shader does) */
	"	if (params.y > 4.5)\n"
	"	{\n"
	"		float c = dot(sun.xyz, offset) / max(length(offset), 1e-6);\n"
	"		l *= params.z + params.w * clamp(c, 0.0, 1.0);\n"
	"	}\n"
	/* (the "sun" sets (still + sun, shader 3): light += sun colour x weight x saturate(n . sun),
	n the mesh normal turned by the placement, no wrap) */
	"	if (abs(params.y - 3.0) < 0.5 && dot(normal, normal) > 0.5)\n"
	"		l += sun_colour.rgb * colour.w * clamp(dot(normalize(turned(turn, normal)), sun.xyz), 0.0, 1.0);\n"
	"	v_coordinate = coordinate;\n"
	"	v_light = l;\n"
	"	v_fade = f;\n"
	/* (fade <= 0.3: the placement is not drawn - past 1.274 x its set's end fade) */
	"	gl_Position = f <= 0.3 ? vec4(2.0, 2.0, 2.0, 1.0) : vec4(dot(to_clip[0], vec4(world, 1.0)), dot(to_clip[1], vec4(world, 1.0)), dot(to_clip[2], vec4(world, 1.0)), dot(to_clip[3], vec4(world, 1.0)));\n"
	"}\n";

static const char h3_foliage_fragment_source[] =
	"#version 450 core\n"
	"uniform sampler2D map;\n"
	"uniform vec4 params;\n"                     /* x 1: the map linear, 0: the 360's gamma curve; y shader; z shaded dark; w shaded bright */
	"uniform vec4 sun;\n"                        /* xyz toward the sun; w debug */
	"uniform vec4 bake;\n"                       /* x the bake's exposure, y the display scale (0.5 split screen) */
	"in vec2 v_coordinate;\n"
	"in vec3 v_light;\n"
	"in float v_fade;\n"
	"out vec4 color;\n"
	/* (h3_tex4.inc's: the 360's piecewise gamma curve, 10-bit) */
	"vec3 lin(vec3 v)\n"
	"{\n"
	"	if (params.x > 0.5) return v;\n"
	"	vec3 k = v * 255.0; vec3 s = mix(mix(vec3(1.0), vec3(2.0), step(vec3(64.0), k)), mix(vec3(4.0), vec3(8.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"	vec3 l = s * k - mix(mix(vec3(0.0), vec3(64.0), step(vec3(64.0), k)), mix(vec3(256.0), vec3(1024.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"	return (l + l * s / 1024.0) / 1023.0;\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	vec4 t = texture(map, v_coordinate);\n"
	"	if (t.a * v_fade < 0.5) discard;\n"
	"	vec3 lit = max(v_light, vec3(0.0)) * bake.x;\n"
	"	if (sun.w > 0.5 && sun.w < 1.5) { color = vec4(sqrt(lit) * 0.5, 1.0); return; }\n"
	"	if (sun.w > 1.5 && sun.w < 2.5) { color = vec4(sqrt(lin(t.rgb)), 1.0); return; }\n"
	"	if (sun.w > 2.5 && sun.w < 3.5) { color = vec4(v_fade, 1.0 - v_fade, 0.0, 1.0); return; }\n"
	"	color = vec4(sqrt(max(lin(t.rgb), vec3(0.0)) * lit) * bake.y, 1.0);\n"
	"}\n";

/* (rfix10, the rfix9 audit's M2) whether this GL can draw the decorators: a 4.5 core context, or the legacy (3.3/4.1)
desktop path with its own version line, rows and depth (h3_foliage_vertex_text) and no base instances (GL ES has none of
this file); the make keeps rfix6's baked decorators where it can't */
static int h3_foliage_gl_capable(void)
{
#ifdef HALO_BGFX
	/* (bgfx's: its own draw, h3_foliage_bgfx.inl) */
	if (bg_active())
		return bg_h3_foliage_capable();
#endif
	return !h3_foliage_gl.failed;
}

/* the vertex program's text for this context: on the legacy path its version line, and gl_Position's rows from the
bottom and depth -1..1, as the translated programs make them there (nv2a_vsh.c) */
static const char *h3_foliage_vertex_text(void)
{
	static char text[sizeof(h3_foliage_vertex_source) + 256];
	static const char version[] = "#version 450 core\n";

	if (!XGPU_GL_LEGACY)
		return h3_foliage_vertex_source;
	snprintf(text, sizeof(text), "%s#define main h3_foliage_main\n%s\n#undef main\nvoid main()\n{\n\th3_foliage_main();\n"
		"\tgl_Position.y = -gl_Position.y;\n\tgl_Position.z = 2.0 * gl_Position.z - gl_Position.w;\n}\n",
		XGPU_GL_VERSION_LINE, h3_foliage_vertex_source + sizeof(version) - 1);
	return text;
}

/* the fragment program's: on the legacy path its version line */
static const char *h3_foliage_fragment_text(void)
{
	static char text[sizeof(h3_foliage_fragment_source) + 32];
	static const char version[] = "#version 450 core\n";

	if (!XGPU_GL_LEGACY)
		return h3_foliage_fragment_source;
	snprintf(text, sizeof(text), "%s%s", XGPU_GL_VERSION_LINE, h3_foliage_fragment_source + sizeof(version) - 1);
	return text;
}

/* (a context without base instances) the instance attributes - placements and their baked light - pointed at the
placement first, as glDrawArraysInstancedBaseInstance's base would; the vertex array is bound */
static void h3_foliage_instances_point(size_t first)
{
	size_t at = first * H3_FOLIAGE_INSTANCE_FLOATS * 4;

	glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.instances);
	glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, H3_FOLIAGE_INSTANCE_FLOATS * 4, (const void *)(at + 0));
	glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, H3_FOLIAGE_INSTANCE_FLOATS * 4, (const void *)(at + 16));
	glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, H3_FOLIAGE_INSTANCE_FLOATS * 4, (const void *)(at + 32));
	glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.light);
	glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, 12, (const void *)(first * 12));
	glBindBuffer(GL_ARRAY_BUFFER, 0);
}

static BOOL h3_foliage_gl_ready(void)
{
	GLuint vertex_shader, fragment_shader;
	GLint linked = 0;

	if (h3_foliage_gl.program || h3_foliage_gl.failed)
		return h3_foliage_gl.program != 0;
	h3_foliage_glVertexAttribDivisor = (__typeof__(h3_foliage_glVertexAttribDivisor))SDL_GL_GetProcAddress("glVertexAttribDivisor");
	h3_foliage_glDrawArraysInstancedBaseInstance = XGPU_GL_LEGACY ? NULL :
		(__typeof__(h3_foliage_glDrawArraysInstancedBaseInstance))SDL_GL_GetProcAddress("glDrawArraysInstancedBaseInstance");
	h3_foliage_glDrawArraysInstanced =
		(__typeof__(h3_foliage_glDrawArraysInstanced))SDL_GL_GetProcAddress("glDrawArraysInstanced");
	if (!h3_foliage_glVertexAttribDivisor || (!h3_foliage_glDrawArraysInstancedBaseInstance && !h3_foliage_glDrawArraysInstanced))
	{
		h3_foliage_gl.failed = TRUE;
		platform_log("h3 foliage: GL has no instanced drawing: no decorators drawn");
		return FALSE;
	}
	vertex_shader = xgpu_compile_shader(GL_VERTEX_SHADER, h3_foliage_vertex_text(), "h3 foliage vertex");
	fragment_shader = xgpu_compile_shader(GL_FRAGMENT_SHADER, h3_foliage_fragment_text(), "h3 foliage fragment");
	if (vertex_shader && fragment_shader)
	{
		GLuint program = glCreateProgram();

		glAttachShader(program, vertex_shader);
		glAttachShader(program, fragment_shader);
		glLinkProgram(program);
		glGetProgramiv(program, GL_LINK_STATUS, &linked);
		if (linked)
			h3_foliage_gl.program = program;
		else
			glDeleteProgram(program);
	}
	if (vertex_shader)
		glDeleteShader(vertex_shader);
	if (fragment_shader)
		glDeleteShader(fragment_shader);
	if (!h3_foliage_gl.program)
	{
		h3_foliage_gl.failed = TRUE;
		platform_log("h3 foliage: the program was not made: no decorators drawn");
		return FALSE;
	}
	h3_foliage_gl.to_clip = glGetUniformLocation(h3_foliage_gl.program, "to_clip");
	h3_foliage_gl.camera = glGetUniformLocation(h3_foliage_gl.program, "camera");
	h3_foliage_gl.fade = glGetUniformLocation(h3_foliage_gl.program, "fade");
	h3_foliage_gl.params = glGetUniformLocation(h3_foliage_gl.program, "params");
	h3_foliage_gl.sun = glGetUniformLocation(h3_foliage_gl.program, "sun");
	h3_foliage_gl.sun_colour = glGetUniformLocation(h3_foliage_gl.program, "sun_colour");
	h3_foliage_gl.map = glGetUniformLocation(h3_foliage_gl.program, "map");
	h3_foliage_gl.bake = glGetUniformLocation(h3_foliage_gl.program, "bake");
	h3_foliage_gl.wind = glGetUniformLocation(h3_foliage_gl.program, "wind");
	h3_foliage_gl.gust_noise = glGetUniformLocation(h3_foliage_gl.program, "gust_noise");
	glGenVertexArrays(1, &h3_foliage_gl.vertex_array);
	glGenBuffers(1, &h3_foliage_gl.vertices);
	glGenBuffers(1, &h3_foliage_gl.instances);
	glGenBuffers(1, &h3_foliage_gl.light);
	glBindVertexArray(h3_foliage_gl.vertex_array);
	glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.vertices);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, H3_FOLIAGE_VERTEX_FLOATS * 4, (void *)0);
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, H3_FOLIAGE_VERTEX_FLOATS * 4, (void *)12);
	glEnableVertexAttribArray(6);
	glVertexAttribPointer(6, 3, GL_FLOAT, GL_FALSE, H3_FOLIAGE_VERTEX_FLOATS * 4, (void *)20);
	glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.instances);
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, H3_FOLIAGE_INSTANCE_FLOATS * 4, (void *)0);
	h3_foliage_glVertexAttribDivisor(2, 1);
	glEnableVertexAttribArray(3);
	glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, H3_FOLIAGE_INSTANCE_FLOATS * 4, (void *)16);
	h3_foliage_glVertexAttribDivisor(3, 1);
	glEnableVertexAttribArray(4);
	glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, H3_FOLIAGE_INSTANCE_FLOATS * 4, (void *)32);
	h3_foliage_glVertexAttribDivisor(4, 1);
	glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.light);
	glEnableVertexAttribArray(5);
	glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, 12, (void *)0);
	h3_foliage_glVertexAttribDivisor(5, 1);
	glBindVertexArray(device.vertex_array);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	xgpu_gl_state_invalidate();
	return TRUE;
}

static void h3_foliage_gl_release(void)
{
#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_h3_foliage_release();
		return;
	}
#endif
	h3_foliage_gl.slot = -1;
	h3_foliage_gl.generation = 0;
	h3_foliage_gl.light_serial = 0;
	if (!device.gl_ready || !h3_foliage_gl.program)
		return;
	/* (the buffers emptied: their storage let go, the names kept) */
	glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.vertices);
	glBufferData(GL_ARRAY_BUFFER, 0, NULL, GL_STATIC_DRAW);
	glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.instances);
	glBufferData(GL_ARRAY_BUFFER, 0, NULL, GL_STATIC_DRAW);
	glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.light);
	glBufferData(GL_ARRAY_BUFFER, 0, NULL, GL_DYNAMIC_DRAW);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	h3_foliage_gl.vertex_count = h3_foliage_gl.instance_count = 0;
	xgpu_gl_state_invalidate();
}

static void h3_foliage_gl_draw(struct halo_h3_foliage_frame const *frame)
{
	BOOL has_depth = FALSE;
	int i, last_set = -1;
	GLuint sampler;

#ifdef HALO_BGFX
	if (bg_active())
	{
		bg_h3_foliage_draw(frame);
		return;
	}
#endif
	if (!device.gl_ready || !frame || !frame->draw_count || !h3_foliage_gl_ready())
		return;
	/* (the slot's data: uploaded again when it is another's or new) */
	if (h3_foliage_gl.slot != frame->slot || h3_foliage_gl.generation != frame->generation)
	{
		glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.vertices);
		glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)frame->vertex_count * H3_FOLIAGE_VERTEX_FLOATS * 4, frame->vertices, GL_STATIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.instances);
		glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)frame->instance_count * H3_FOLIAGE_INSTANCE_FLOATS * 4, frame->instances, GL_STATIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.light);
		glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)frame->instance_count * 12, frame->light, GL_DYNAMIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
		h3_foliage_gl.slot = frame->slot;
		h3_foliage_gl.generation = frame->generation;
		h3_foliage_gl.light_serial = frame->light_serial;
		h3_foliage_gl.vertex_count = frame->vertex_count;
		h3_foliage_gl.instance_count = frame->instance_count;
		platform_log("h3 foliage: slot %d uploaded: %ld vertices, %ld placements (%.1f MB)", frame->slot, frame->vertex_count,
			frame->instance_count, ((double)frame->vertex_count * H3_FOLIAGE_VERTEX_FLOATS * 4 +
			(double)frame->instance_count * (H3_FOLIAGE_INSTANCE_FLOATS * 4 + 12)) / 1048576.0);
	}
	else if (h3_foliage_gl.light_serial != frame->light_serial)
	{
		glBindBuffer(GL_ARRAY_BUFFER, h3_foliage_gl.light);
		glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)frame->instance_count * 12, frame->light);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
		h3_foliage_gl.light_serial = frame->light_serial;
	}
	if (!bind_targets(&has_depth))
		return;
	apply_raster_state(has_depth);
	/* (the GPU's time for the draws, read a frame later: HALO_H3_FOLIAGE_LOG) */
	if (frame->debug < 0)
	{
		if (!h3_foliage_gl.query)
			glGenQueries(1, &h3_foliage_gl.query);
		if (h3_foliage_gl.query_pending)
		{
			GLuint ns = 0;

			glGetQueryObjectuiv(h3_foliage_gl.query, GL_QUERY_RESULT, &ns);
			h3_foliage_gl.gpu_ms_sum += (double)ns / 1e6;
			if (++h3_foliage_gl.gpu_frames >= 120)
			{
				platform_log("h3 foliage: GPU %.3f ms a frame (mean of %ld); draws %.1f a frame, %.1f skipped (no texture), %.0f placements",
					h3_foliage_gl.gpu_ms_sum / h3_foliage_gl.gpu_frames, h3_foliage_gl.gpu_frames, (double)h3_foliage_gl.drawn / h3_foliage_gl.gpu_frames,
					(double)h3_foliage_gl.skipped / h3_foliage_gl.gpu_frames, (double)h3_foliage_gl.instances_drawn / h3_foliage_gl.gpu_frames);
				h3_foliage_gl.gpu_ms_sum = 0.0;
				h3_foliage_gl.gpu_frames = 0;
				h3_foliage_gl.drawn = h3_foliage_gl.skipped = h3_foliage_gl.instances_drawn = 0;
			}
		}
		glBeginQuery(GL_TIME_ELAPSED, h3_foliage_gl.query);
	}
	glUseProgram(h3_foliage_gl.program);
	glBindVertexArray(h3_foliage_gl.vertex_array);
	glDisable(GL_BLEND);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LEQUAL);
	glDepthMask(GL_TRUE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	/* (the legacy path's row flip turns the winding round, as for the translated draws) */
	glFrontFace((frame->front_clockwise != 0) != (XGPU_GL_LEGACY != 0) ? GL_CW : GL_CCW);
	glUniform4fv(h3_foliage_gl.to_clip, 4, frame->world_to_clip);   /* (its rows, one after another) */
	{ float h3_v_[4] = { frame->camera[0], frame->camera[1], frame->camera[2], frame->fade_factor }; glUniform4fv(h3_foliage_gl.camera, 1, h3_v_); }
	{ float h3_v_[4] = { frame->sun[0], frame->sun[1], frame->sun[2], (float)(frame->debug > 0 ? frame->debug : 0) }; glUniform4fv(h3_foliage_gl.sun, 1, h3_v_); }
	{ float h3_c_[4] = { frame->sun_colour[0], frame->sun_colour[1], frame->sun_colour[2], 0.0f }; glUniform4fv(h3_foliage_gl.sun_colour, 1, h3_c_); }
	{ float h3_v_[4] = { frame->bake_exposure > 0.0f ? frame->bake_exposure : 1.0f, frame->display_scale > 0.0f ? frame->display_scale : 1.0f, 0.0f, 0.0f }; glUniform4fv(h3_foliage_gl.bake, 1, h3_v_); }
	glUniform1i(h3_foliage_gl.map, 0);
	/* (the wind: its values, and the gust noise at unit 1, repeating) */
	{
		BOOL noise = frame->wind_texture_id >= 0 && frame->wind_texture_id < H3T4_GL_TEXTURES && h3t4_gl.names[frame->wind_texture_id] &&
			h3t4_gl.generation[frame->wind_texture_id] == frame->texture_generation;
		BOOL on = frame->wind_bend[0] != 0.0f || frame->wind_bend[1] != 0.0f || (frame->wind_measured && frame->wind_oscillation != 0.0f);
		float h3_w_[12] = { frame->wind_bend[0], frame->wind_bend[1], frame->wind_oscillation, on ? 1.0f : 0.0f,
			frame->wind_gust, frame->wind_scroll[0], frame->wind_scroll[1], noise ? 1.0f : 0.0f,
			frame->wind_phase, frame->wind_frequency, frame->wind_measured ? 1.0f : 0.0f, 0.0f };

		glUniform4fv(h3_foliage_gl.wind, 3, h3_w_);
		glUniform1i(h3_foliage_gl.gust_noise, 1);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, noise ? h3t4_gl.names[frame->wind_texture_id] : 0);
		glBindSampler(1, h3t4_sampler_get(0));
	}
	glActiveTexture(GL_TEXTURE0);
	sampler = h3t4_sampler_get(0);
	glBindSampler(0, sampler);
	for (i = 0; i < frame->draw_count; i++)
	{
		struct halo_h3_foliage_draw const *d = &frame->draws[i];
		struct halo_h3_foliage_set const *s;

		if (d->set < 0 || d->set >= frame->set_count || d->variant < 0 || d->variant >= H3_FOLIAGE_MAXIMUM_VARIANTS || d->count <= 0)
			continue;
		s = &frame->sets[d->set];
		if (s->texture_id < 0 || s->texture_id >= H3T4_GL_TEXTURES || !h3t4_gl.names[s->texture_id] ||
			h3t4_gl.generation[s->texture_id] != frame->texture_generation || s->variant_count[d->variant] <= 0)
		{
			h3_foliage_gl.skipped++;
			continue;
		}
		h3_foliage_gl.drawn++;
		h3_foliage_gl.instances_drawn += d->count;
		if (d->set != last_set)
		{
			glBindTexture(GL_TEXTURE_2D, h3t4_gl.names[s->texture_id]);
			if (s->two_sided)
				glDisable(GL_CULL_FACE);
			else
			{
				glEnable(GL_CULL_FACE);
				glCullFace(GL_BACK);
			}
			{ float h3_v_[4] = { s->fade_start, s->fade_end, 0.0f, 0.0f }; glUniform4fv(h3_foliage_gl.fade, 1, h3_v_); }
			{ float h3_v_[4] = { (float)s->texture_linear, (float)s->shader, s->shaded_dark, s->shaded_bright }; glUniform4fv(h3_foliage_gl.params, 1, h3_v_); }
			last_set = d->set;
		}
		if (h3_foliage_glDrawArraysInstancedBaseInstance)
		{
			h3_foliage_glDrawArraysInstancedBaseInstance(GL_TRIANGLES, (GLint)s->variant_first[d->variant],
				(GLsizei)s->variant_count[d->variant], (GLsizei)d->count, (GLuint)d->first);
		}
		else
		{
			h3_foliage_instances_point((size_t)d->first);
			h3_foliage_glDrawArraysInstanced(GL_TRIANGLES, (GLint)s->variant_first[d->variant], (GLsizei)s->variant_count[d->variant],
				(GLsizei)d->count);
		}
	}
	if (!h3_foliage_glDrawArraysInstancedBaseInstance)
		h3_foliage_instances_point(0);
	if (frame->debug < 0)
	{
		glEndQuery(GL_TIME_ELAPSED);
		h3_foliage_gl.query_pending = TRUE;
	}
	glBindSampler(0, 0);
	glBindSampler(1, 0);
	glDisable(GL_CULL_FACE);
	glFrontFace(GL_CCW);
	glBindVertexArray(device.vertex_array);
	xgpu_gl_state_invalidate();
}

__attribute__((constructor)) static void halo3_foliage_install(void)
{
	halo_h3_foliage_draw = h3_foliage_gl_draw;
	halo_h3_foliage_release = h3_foliage_gl_release;
	halo_h3_foliage_capable = h3_foliage_gl_capable;
}
