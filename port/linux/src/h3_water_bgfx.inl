/*
H3_WATER_BGFX.INL (included at the end of d3d8_bgfx.inl, after
h3_materials_bgfx.inl, whose texture slots it fills)

Halo 3 mode's water pass drawn by bgfx (rasterizer_xbox_water.c's
h3_water_pass_draw): a made Halo 3 level's water - Valhalla's river and sea,
the other maps' lakes and pools - drawn by its own fragment program over the
scene, with its ripples, the splashes' sprites over it and the fog seen from
under it. Only OpenGL drew it; under bgfx the water was the engine's older
ripple water, opaque and bright.

The program goes through bg_h2's path, as the material passes' do; what the
pass needs past that is here:

- slots from the device (halo_custom_fragment_extra with a stage): the
  texture bound at one of the device's four stages, as the draw would read
  it (a render target as it was last drawn, else the texture itself - not
  the level's store's, as OpenGL's slots are not), repeating or clamped;
- the depth buffer's copy (the same with stage -1): bgfx samples no target
  a draw goes into, so the depth buffer as it stands is copied into a
  texture of its own, in a view of its own that starts before the next
  draw's (bgfx blits as a view starts). Read unfiltered: 0 near to 1 far;
- the reflection's cube with mips (wrap 3): the engine holds one level of
  it, OpenGL makes the rest once (glGenerateMipmap); bgfx makes no mips of a
  texture it was given, so the six faces are decoded and halved here, once
  for each cube, made again if its pixels change;
- the ripples' image (halo_custom_fragment_image): the caller's RGBA bytes
  in a texture of the slot's, clamped and filtered, until replaced;
- the splashes' sprites and the fog under the water
  (halo_custom_billboards): d3d8_gl.c's program in bgfx's names, drawn
  straight into the frame with the depth copy.

The sprites' corners come in the viewport's -1..1 as OpenGL's billboards
take them, which is bgfx's clip space here too: the translated vertex
programs' own flip of the rows is left out under bgfx (bg_vulkan_glsl), so
the sprites go where the scene is without one of their own.

The pass is drawn only where its program compiles for the backend: until it
is known to, its hooks are set, and once it is known not to they are taken
back, and the water is drawn as before. HALO_H3_BGFX_WATER=0: never.
*/

char const *rasterizer_halo2_water_program_source(int index);
extern void (*halo_custom_fragment_image)(int slot, int width, int height, const unsigned char *rgba);
extern void (*halo_custom_billboards)(const float *vertices, int vertex_count, int stage, int additive, const float *parameters);

enum
{
	/* (rasterizer_halo2_water_program_source's: Halo 3's pass) */
	BG_H3W_WATER_SOURCE = 2,
	BG_H3W_CUBES = 32,
	BG_H3W_IMAGE_SLOT_TEXTURES = BG_H3M_SLOTS
};

/* (d3d8_gl.c's halo2_custom_billboards' program, in bgfx's names: the
vertex's three vec4s handed on as xT0 to xT2) */
static const char bg_h3w_sprite_vertex_source[] =
	"layout(location = 0) in vec4 a_position;\n"
	"layout(location = 1) in vec4 a_normal;\n"
	"layout(location = 2) in vec4 a_tangent;\n"
	"out vec4 xT0;\n"
	"out vec4 xT1;\n"
	"out vec4 xT2;\n"
	"void main()\n"
	"{\n"
	"	xT0 = a_position;\n"
	"	xT1 = a_normal;\n"
	"	xT2 = a_tangent;\n"
	"	gl_Position = vec4(a_position.xy, 0.0, 1.0);\n"
	"}\n";

static const char bg_h3w_sprite_fragment_source[] =
	"in vec4 xT0;\n"
	"in vec4 xT1;\n"
	"in vec4 xT2;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"uniform sampler2D tex0;\n"          /* the sprite */
	"uniform sampler2D tex1;\n"          /* the scene's depth */
	"uniform vec4 h3wp[3];\n"
	"void main()\n"
	"{\n"
	"	float d = texelFetch(tex1, ivec2(gl_FragCoord.xy), 0).r;\n"
	"	float z = h3wp[0].x * h3wp[0].y / (h3wp[0].y - d * (h3wp[0].y - h3wp[0].x));\n"
	"	vec4 c;\n"
	"	if (xT1.w > 0.5)\n"
	"	{\n"
	"		vec3 ray = xT1.xyz;\n"
	"		float t = d >= 1.0 ? 1.0e5 : z;\n"
	"		if (ray.z > 0.0001) t = min(t, (h3wp[1].y - h3wp[1].x) / ray.z);\n"
	"		float fog = 1.0 - exp(-xT2.w * t * length(ray));\n"
	"		fragment_color = vec4(xT2.rgb, clamp(h3wp[1].z + (1.0 - h3wp[1].z) * fog, 0.0, 1.0) * xT0.w);\n"
	"		return;\n"
	"	}\n"
	"	if (xT0.z > z + 0.02) discard;\n"
	"	vec4 t = textureLod(tex0, xT1.xy, 0.0);\n"
	"	float l = max(t.r, max(t.g, t.b));\n"
	"	float alpha = xT2.w > 0.5 ? min(t.a, l) : t.a;\n"
	"	if (xT1.z > 0.0) alpha = clamp((alpha - xT1.z) / max(1.0 - xT1.z, 0.001), 0.0, 1.0);\n"
	"	alpha *= xT0.w * clamp((z - xT0.z) / 0.12, 0.0, 1.0);\n"
	"	c = vec4(xT2.rgb * (0.55 + 0.45 * l), alpha);\n"
	"	if (h3wp[0].z > 1.5) c = vec4(mix(vec3(1.0), c.rgb, alpha), 1.0);\n"
	"	else if (h3wp[0].z > 0.5) c = vec4(c.rgb * alpha, 1.0);\n"
	"	fragment_color = c;\n"
	"}\n";

static struct
{
	BOOL on, given_up;
	struct bg_shader *water;
	/* the depth buffer's copy */
	bgfx_texture_handle_t depth;
	unsigned long depth_width, depth_height;
	/* the ripples' images, by slot */
	bgfx_texture_handle_t images[BG_H3W_IMAGE_SLOT_TEXTURES];
	int image_sizes[BG_H3W_IMAGE_SLOT_TEXTURES][2];
	/* the cubes with mips, by the texture's header words and its pixels' generation */
	struct
	{
		DWORD data, format, size;
		unsigned long generation;
		bgfx_texture_handle_t texture;
	} cubes[BG_H3W_CUBES];
	int cube_next;
	/* the sprites */
	struct bg_shader *sprite_vertex, *sprite_fragment;
	bgfx_program_handle_t sprites;
	bgfx_uniform_handle_t sprite_values, depth_range;
	bgfx_vertex_layout_t layout;
	BOOL sprites_failed;
} bg_h3w;

/* whether a shader compiled, waited for where a compiler thread still has
it (bg_h3m_passes') */
static BOOL bg_h3w_compiled(struct bg_shader *shader)
{
	BOOL ok = TRUE;

	if (!shader || shader->failed)
		return FALSE;
	if (BGFX_HANDLE_IS_VALID(shader->shader))
		return TRUE;
	pthread_mutex_lock(&bg_jobs.lock);
	while (shader->job && !shader->done)
		pthread_cond_wait(&bg_jobs.finished, &bg_jobs.lock);
	if (shader->failed || (shader->job && !shader->code))
		ok = FALSE;
	pthread_mutex_unlock(&bg_jobs.lock);
	return ok;
}

static void bg_h3w_image_set(int slot, int width, int height, const unsigned char *rgba);
static void bg_h3w_billboards(const float *vertices, int vertex_count, int stage, int additive, const float *parameters);

/* whether the pass may be drawn: its program compiles here (asked once, at
the first water drawn); where it does not the hooks are taken back and the
water is drawn as before from the next draw on */
static BOOL bg_h3w_usable(void)
{
	if (!bg_h3w.on)
		return FALSE;
	if (!bg_h3w.given_up && !bg_h3w_compiled(bg_h3w.water))
	{
		platform_log("bgfx: Halo 3's water program does not compile here: the water is drawn as before");
		bg_h3w.given_up = TRUE;
	}
	if (bg_h3w.given_up)
	{
		bg_h3w.on = FALSE;
		halo_custom_fragment_image = NULL;
		halo_custom_billboards = NULL;
		return FALSE;
	}
	return TRUE;
}

/* the texture at one of the device's stages as a draw reads it, whatever
the pixel shader's modes (bg_bind_textures' choices, less the level's
store, the HUD's and the menus' stand-ins); *cube whether it is a cube map */
static bgfx_texture_handle_t bg_h3w_stage_texture(int stage, BOOL *cube)
{
	D3DBaseTexture *texture = device.textures[stage];
	struct xgpu_texture_description description;
	struct bg_target *target;
	bgfx_texture_handle_t handle;
	BOOL mipmapped = FALSE;
	long override = -1;
	int mcc;

	*cube = FALSE;
	if (!texture || !texture->Data)
		return (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	xgpu_texture_describe(texture->Format, texture->Size, &description);
	*cube = description.cube_map != 0;
	if ((target = bg_target_find(texture->Data)) != NULL)
	{
		*cube = FALSE;
		return target->texture;
	}
	mcc = bg_mcc_texture_get((const DWORD *)texture, NULL, &description, &handle, &mipmapped, &override);
	if (mcc > 0)
		return handle;
	if (mcc < 0 && bg_texture_get((const DWORD *)texture, NULL, &description, &handle, &mipmapped, &override) &&
		override < 0)
		return handle;
	return (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
}

/* the cube at a stage with all its mips: its first level's faces decoded
and halved down to 1x1 (OpenGL's glGenerateMipmap's box filter) - made once
for each cube and its pixels */
static bgfx_texture_handle_t bg_h3w_cube_mipped(int stage)
{
	D3DBaseTexture *texture = device.textures[stage];
	struct xgpu_texture_description description;
	unsigned long address, size, generation, face, width, level;
	const unsigned char *base;
	bgfx_texture_handle_t made;
	BOOL cube;
	int index;

	/* (its texture as the draw's, first: the pixels' watch set) */
	if (!BGFX_HANDLE_IS_VALID(bg_h3w_stage_texture(stage, &cube)) || !cube)
		return (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	xgpu_texture_describe(texture->Format, texture->Size, &description);
	description.pc_layout = (texture->Common & D3DCOMMON_PORT_PC_LAYOUT) != 0;
	width = description.width;
	if (!width || width != description.height || width > 4096)
		return (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
#ifdef HALO_64BIT
	address = (unsigned int)texture->Data | PLATFORM_CONTIGUOUS_BASE;
#else
	address = (unsigned long)PLATFORM_PHYSICAL_TO_VIRTUAL(texture->Data);
#endif
	size = xgpu_texture_face_size(&description) * 6;
	generation = memory_watch_generation(address, size);
	for (index = 0; index < BG_H3W_CUBES; index++)
	{
		if (BGFX_HANDLE_IS_VALID(bg_h3w.cubes[index].texture) && bg_h3w.cubes[index].data == texture->Data &&
			bg_h3w.cubes[index].format == texture->Format && bg_h3w.cubes[index].size == texture->Size)
		{
			if (bg_h3w.cubes[index].generation == generation)
				return bg_h3w.cubes[index].texture;
			bgfx_destroy_texture(bg_h3w.cubes[index].texture);
			bg_h3w.cubes[index].texture = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
			break;
		}
	}
	if (index == BG_H3W_CUBES)
	{
		index = bg_h3w.cube_next;
		bg_h3w.cube_next = (bg_h3w.cube_next + 1) % BG_H3W_CUBES;
		if (BGFX_HANDLE_IS_VALID(bg_h3w.cubes[index].texture))
			bgfx_destroy_texture(bg_h3w.cubes[index].texture);
		bg_h3w.cubes[index].texture = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	}
	if (!platform_is_contiguous(xbox_pointer(address)) || !platform_is_contiguous(xbox_pointer(address + size - 1)))
		return (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	base = (const unsigned char *)xbox_pointer(address);
	made = bgfx_create_texture_cube((uint16_t)width, true, 1, BGFX_TEXTURE_FORMAT_BGRA8, BGFX_TEXTURE_NONE, NULL, 0);
	if (!BGFX_HANDLE_IS_VALID(made))
		return made;
	for (face = 0; face < 6; face++)
	{
		/* (Halo PC's cube map: its levels one after another, each the six
		faces', the second and third swapped - bg_texture_upload's) */
		const unsigned char *source = description.pc_layout ?
			base + (face == 1 ? 2 : face == 2 ? 1 : face) * xgpu_texture_level_bytes(&description, 0) :
			base + face * xgpu_texture_face_size(&description);
		unsigned char *pixels = malloc(width * width * 4), *next;
		unsigned long side = width;

		if (!pixels)
			break;
		if (!bg_texture_decode(&description, 0, source, NULL, (unsigned long *)pixels))
			memset(pixels, 0, width * width * 4);
		for (level = 0;; level++)
		{
			bgfx_update_texture_cube(made, 0, (uint8_t)face, (uint8_t)level, 0, 0, (uint16_t)side, (uint16_t)side,
				bgfx_copy(pixels, (uint32_t)(side * side * 4)), UINT16_MAX);
			if (side == 1 || (next = malloc((side / 2) * (side / 2) * 4)) == NULL)
				break;
			bg_downsample(pixels, side, side, next);
			free(pixels);
			pixels = next;
			side /= 2;
		}
		free(pixels);
	}
	bg_h3w.cubes[index].data = texture->Data;
	bg_h3w.cubes[index].format = texture->Format;
	bg_h3w.cubes[index].size = texture->Size;
	bg_h3w.cubes[index].generation = generation;
	bg_h3w.cubes[index].texture = made;
	return made;
}

/* the depth buffer as it stands, copied into bg_h3w.depth: the copy in a
view of its own, which the next draw's view goes on in (bg_view_set) */
static BOOL bg_h3w_depth_copy(void)
{
	struct bg_target *depth = bg_target_get(device.depth_stencil);

	if (!depth || !depth->depth || depth->samples > 1)
	{
		bg_log_once("Halo 3's water: no single-sampled depth buffer to copy");
		return FALSE;
	}
	if (!BGFX_HANDLE_IS_VALID(bg_h3w.depth) || bg_h3w.depth_width != depth->pixel_width ||
		bg_h3w.depth_height != depth->pixel_height)
	{
		if (BGFX_HANDLE_IS_VALID(bg_h3w.depth))
			bgfx_destroy_texture(bg_h3w.depth);
		bg_h3w.depth_width = depth->pixel_width;
		bg_h3w.depth_height = depth->pixel_height;
		bg_h3w.depth = bgfx_create_texture_2d((uint16_t)bg_h3w.depth_width, (uint16_t)bg_h3w.depth_height, false, 1,
			bg.depth_format, BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
			NULL, 0);
		if (!BGFX_HANDLE_IS_VALID(bg_h3w.depth))
		{
			bg_log_once("Halo 3's water: the depth buffer's copy cannot be made");
			return FALSE;
		}
	}
	if (bg.view_used)
	{
		if (bg.view + 4 >= BG_MAXIMUM_VIEWS)
		{
			bg_log_once("more views than a frame has");
			return FALSE;
		}
		bg.view++;
		bg.view_used = FALSE;
		bgfx_set_view_mode(bg.view, BGFX_VIEW_MODE_SEQUENTIAL);
		bgfx_set_view_clear(bg.view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
	}
	bg_blit_2d(bg.view, bg_h3w.depth, 0, depth->texture, (uint16_t)bg_h3w.depth_width, (uint16_t)bg_h3w.depth_height);
	return TRUE;
}

/* (bg_h3m_extra_set) slot from stage - a device stage's texture (wrap 0
repeating, 1 clamped, 3 the cube with its mips) or, stage -1, the depth
buffer's copy. Left empty where there is none */
static void bg_h3w_slot_from(int slot, int stage, int wrap)
{
	bgfx_texture_handle_t handle;
	BOOL cube;

	bg_h3m.slots[slot].set = FALSE;
	if (!bg_h3w_usable())
		return;
	if (stage < 0)
	{
		if (!bg_h3w_depth_copy())
			return;
		handle = bg_h3w.depth;
		bg_h3m.slots[slot].flags = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	}
	else if (stage < D3DTSS_MAXSTAGES)
	{
		handle = wrap == 3 ? bg_h3w_cube_mipped(stage) : bg_h3w_stage_texture(stage, &cube);
		/* (a cube whose mips could not be made: as it is, else a blank cube - the program reads a cube there) */
		if (wrap == 3 && !BGFX_HANDLE_IS_VALID(handle))
		{
			handle = bg_h3w_stage_texture(stage, &cube);
			if (!BGFX_HANDLE_IS_VALID(handle) || !cube)
				handle = bg.blank_cube;
		}
		bg_h3m.slots[slot].flags = wrap == 1 ? BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_W_CLAMP : 0;
	}
	else
		return;
	if (!BGFX_HANDLE_IS_VALID(handle))
		return;
	bg_h3m.slots[slot].texture = handle;
	bg_h3m.slots[slot].set = TRUE;
}

/* halo_custom_fragment_image: slot's texture made from the caller's RGBA
bytes (the ripples' buffer), clamped and filtered */
static void bg_h3w_image_set(int slot, int width, int height, const unsigned char *rgba)
{
	if (slot < 0 || slot >= BG_H3W_IMAGE_SLOT_TEXTURES || !rgba || width <= 0 || height <= 0 || width > 4096 ||
		height > 4096 || !bg.ready)
		return;
	bg_h3m.slots[slot].set = FALSE;
	if (!bg_h3w_usable())
		return;
	if (!BGFX_HANDLE_IS_VALID(bg_h3w.images[slot]) || bg_h3w.image_sizes[slot][0] != width ||
		bg_h3w.image_sizes[slot][1] != height)
	{
		if (BGFX_HANDLE_IS_VALID(bg_h3w.images[slot]))
			bgfx_destroy_texture(bg_h3w.images[slot]);
		bg_h3w.images[slot] = bgfx_create_texture_2d((uint16_t)width, (uint16_t)height, false, 1, BGFX_TEXTURE_FORMAT_RGBA8,
			BGFX_TEXTURE_NONE, NULL, 0);
		bg_h3w.image_sizes[slot][0] = width;
		bg_h3w.image_sizes[slot][1] = height;
		if (!BGFX_HANDLE_IS_VALID(bg_h3w.images[slot]))
			return;
	}
	bgfx_update_texture_2d(bg_h3w.images[slot], 0, 0, 0, 0, (uint16_t)width, (uint16_t)height,
		bgfx_copy(rgba, (uint32_t)width * (uint32_t)height * 4), UINT16_MAX);
	bg_h3m.slots[slot].texture = bg_h3w.images[slot];
	bg_h3m.slots[slot].flags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIP_POINT;
	bg_h3m.slots[slot].set = TRUE;
}

/* the sprites' program, made at their first draw */
static BOOL bg_h3w_sprites_ready(void)
{
	if (bg_h3w.sprites_failed)
		return FALSE;
	if (BGFX_HANDLE_IS_VALID(bg_h3w.sprites))
		return TRUE;
	if (!bg_h3w.sprite_vertex)
	{
		bg_h3w.sprite_vertex = bg_shader_get(bg_h3w_sprite_vertex_source, FALSE, 0, "Halo 3 water sprites vertex", TRUE);
		bg_h3w.sprite_fragment = bg_shader_get(bg_h3w_sprite_fragment_source, TRUE, 0, "Halo 3 water sprites pixel", TRUE);
	}
	if (!bg_h3w_compiled(bg_h3w.sprite_vertex) || !bg_h3w_compiled(bg_h3w.sprite_fragment))
	{
		platform_log("bgfx: Halo 3's water sprites' program does not compile here: no sprites over the water");
		bg_h3w.sprites_failed = TRUE;
		return FALSE;
	}
	if (!bg_shader_ready(bg_h3w.sprite_vertex) || !bg_shader_ready(bg_h3w.sprite_fragment))
		return FALSE;
	bg_h3w.sprites = bgfx_create_program(bg_h3w.sprite_vertex->shader, bg_h3w.sprite_fragment->shader, false);
	if (!BGFX_HANDLE_IS_VALID(bg_h3w.sprites))
	{
		bg_h3w.sprites_failed = TRUE;
		return FALSE;
	}
	bg_h3w.sprite_values = bgfx_create_uniform("h3wp", BGFX_UNIFORM_TYPE_VEC4, 3);
	bg_h3w.depth_range = bgfx_create_uniform("depth_range", BGFX_UNIFORM_TYPE_VEC4, 1);
	bgfx_vertex_layout_begin(&bg_h3w.layout, BGFX_RENDERER_TYPE_NOOP);
	bgfx_vertex_layout_add(&bg_h3w.layout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
	bgfx_vertex_layout_add(&bg_h3w.layout, BGFX_ATTRIB_NORMAL, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
	bgfx_vertex_layout_add(&bg_h3w.layout, BGFX_ATTRIB_TANGENT, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
	bgfx_vertex_layout_end(&bg_h3w.layout);
	return TRUE;
}

/* halo_custom_billboards (d3d8_gl.c's halo2_custom_billboards, which says
what the vertices and parameters hold): the sprites with the texture at
stage (alpha blended, added, or - additive 2 - multiplied), or with stage -1
the fog under the water, drawn into the frame over the viewport with the
depth copy at slot 0 */
static void bg_h3w_billboards(const float *vertices, int vertex_count, int stage, int additive, const float *parameters)
{
	static const float depth_range[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
	bgfx_transient_vertex_buffer_t buffer;
	bgfx_texture_handle_t sprite = bg.blank;
	unsigned short rect[4];
	BOOL has_depth = FALSE, cube;
	uint64_t state;

	if (!bg.ready || !vertices || vertex_count < 3 || stage < -1 || stage >= D3DTSS_MAXSTAGES || !bg_h3m.slots[0].set ||
		!bg_h3w_usable() || !bg_h3w_sprites_ready())
		return;
	if (stage >= 0)
	{
		sprite = bg_h3w_stage_texture(stage, &cube);
		if (!BGFX_HANDLE_IS_VALID(sprite) || cube)
			return;
	}
	if (!bg_bind_targets(&has_depth) || !bg_target_rect((float)device.viewport.X, (float)device.viewport.Y,
		(float)device.viewport.Width, (float)device.viewport.Height, rect))
		return;
	if (bgfx_get_avail_transient_vertex_buffer((uint32_t)vertex_count, &bg_h3w.layout) < (uint32_t)vertex_count)
	{
		bg_log_once("Halo 3's water: no room for its sprites this frame");
		return;
	}
	bgfx_alloc_transient_vertex_buffer(&buffer, (uint32_t)vertex_count, &bg_h3w.layout);
	memcpy(buffer.data, vertices, (size_t)vertex_count * 12 * sizeof(float));
	state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_EQUATION(BGFX_STATE_BLEND_EQUATION_ADD) |
		(additive == 2 ? BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_ZERO) :
		additive ? BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE) :
		BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA)) |
		(bg.target_samples > 1 ? BGFX_STATE_MSAA : 0);
	bg_view_set(bg.framebuffer, rect, FALSE);
	bgfx_set_uniform(bg_h3w.sprite_values, parameters, 3);
	bgfx_set_uniform(bg_h3w.depth_range, depth_range, 1);
	bgfx_set_transient_vertex_buffer(0, &buffer, 0, (uint32_t)vertex_count);
	bgfx_set_texture(0, bg.samplers[0], sprite, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_texture(1, bg.samplers[1], bg_h3m.slots[0].texture,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx_set_state(state, 0);
	bgfx_submit(bg.view, bg_h3w.sprites, 0, BGFX_DISCARD_ALL);
	bg.view_used = TRUE;
}

/* as the renderer starts (bg_h3m_install, with the material passes): the
water's program asked for and its hooks set */
static void bg_h3w_install(void)
{
	const char *setting = SDL_getenv("HALO_H3_BGFX_WATER");
	const char *source = rasterizer_halo2_water_program_source(BG_H3W_WATER_SOURCE);
	int slot;

	bg_h3w.depth = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	bg_h3w.sprites = (bgfx_program_handle_t)BGFX_INVALID_HANDLE;
	for (slot = 0; slot < BG_H3W_IMAGE_SLOT_TEXTURES; slot++)
		bg_h3w.images[slot] = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	for (slot = 0; slot < BG_H3W_CUBES; slot++)
		bg_h3w.cubes[slot].texture = (bgfx_texture_handle_t)BGFX_INVALID_HANDLE;
	if ((setting && *setting && !atoi(setting)) || !source)
		return;
	bg_h3w.water = bg_h2_shader(source, TRUE, 0);
	bg_h3w.on = TRUE;
	halo_custom_fragment_image = bg_h3w_image_set;
	halo_custom_billboards = bg_h3w_billboards;
}
