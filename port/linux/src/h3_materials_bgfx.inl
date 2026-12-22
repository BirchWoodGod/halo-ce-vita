/*
H3_MATERIALS_BGFX.INL (included at the end of d3d8_bgfx.inl, after
h3_foliage_bgfx.inl, whose texture store it draws from)

Halo 3 mode's material passes drawn by bgfx: a level's texture pass (a
terrain's blend map and layers, a plain material's base and details), its
lightmap pass's relief, and the object materials with their cube maps and
area tables (port/linux/game/halo2/h3_tex4.inc, h3_obj8.inc, h3_cube.inc).
Only OpenGL drew them: the game hands the device a fragment program of its
own with textures past the device's four stages, and bgfx had neither the
textures nor the stages, so under bgfx - on a Mac, by default - a level was
made and drawn without them: brighter and flatter walls, no terrain blends,
objects by the vertex.

How they are drawn here:

- The programs go through bg_h2's path, as Halo 2 mode's passes do: the same
  GLSL, rewritten by bg_vulkan_glsl for each backend.
- The textures. A program names the device's stages tex0 to tex3 and its own
  textures tex4 and up. OpenGL has sixteen of those; a bgfx shader has
  sixteen stages in all (BG_STAGES), which leaves twelve. No pass needs more:
  the level's passes read nine of their own (a blend map and four layers' two
  maps each) and three of the device's, an object material eleven (eight
  maps, the cube, two area tables) and none of the device's. So each texture
  keeps a stage of its own, tex<n> at stage n, and no pass is split and no
  texture packed with another - a material's textures each have their own
  size, format, sampler and transform, which an array or an atlas would have
  to give up. Slots 12 to 15 of OpenGL's sixteen are refused here.
- A texture read through a channel swizzle - OpenGL's texture state, which
  bgfx has not - is made as 8-bit texels with each channel where it is read
  (halo_h3t4_no_swizzle: the store decodes it).
- A stage's texture drawn from the store instead (the make's bitmaps at the
  size the disc stores them: halo_h3t4_stage_set) is looked up as the
  stages are bound (bg_bind_textures).
- An object material reads a model vertex's light transfer, which the
  vertex shader hands on (xVertexExtra): the translated vertex program made
  once more with that output.
- Whether the passes can be drawn at all is asked before a level is made
  (halo_h3t4_passes): their three programs are compiled as the renderer
  starts, and where one fails the level is made without the passes, as
  before, in place of a level whose draws are left out.

Halo 3's water pass (rasterizer_xbox_water.c) fills the same slots with a
copy of the depth buffer, the device's own textures and its ripples' image:
h3_water_bgfx.inl.
*/

/* (the game's: h3_obj8.inc) the passes' fragment programs - 0 the level's
texture pass, 1 its lightmap pass's relief, 2 an object material; NULL past
them */
char const *h3_material_pass_source(int index);

extern void (*halo_custom_fragment_extra)(int slot, int stage, int wrap);
extern void (*halo_custom_vertex_extra)(int on);
extern int nv2a_vertex_extra_output;

enum
{
	BG_H3M_SLOTS = BG_STAGES - D3DTSS_MAXSTAGES,
	BG_H3M_PROGRAMS = 3
};

static struct
{
	/* a pass's textures past the four stages: slot n at stage 4 + n */
	struct
	{
		bgfx_texture_handle_t texture;
		uint32_t flags;
		BOOL set;
	} slots[BG_H3M_SLOTS];
	/* the passes' programs, asked for as the renderer starts */
	struct bg_shader *programs[BG_H3M_PROGRAMS];
	BOOL asked;
} bg_h3m;

/* a material texture entry's sampler (h3_tex4_gl.h: filter x 9 + address u
x 3 + address v; filter 0 trilinear, 1 point - mips too -, 2 bilinear - the
nearest mip; address 0 wrap, 1 clamp, 2 mirror). Trilinear and bilinear take
the player's anisotropy, as OpenGL's samplers do */
static uint32_t bg_h3m_sampler(int code)
{
	static const uint32_t address[3] = { 0, BGFX_SAMPLER_U_CLAMP, BGFX_SAMPLER_U_MIRROR };
	uint32_t flags;
	int filter;

	if (code < 0 || code >= 27)
		code = 0;
	filter = code / 9;
	flags = address[code / 3 % 3] | (address[code % 3] << 2);
	if (filter == 1)
		flags |= BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT;
	else
	{
		if (filter == 2)
			flags |= BGFX_SAMPLER_MIP_POINT;
		if (bg.reset_flags & BGFX_RESET_MAXANISOTROPY)
			flags |= BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC;
	}
	return flags;
}

/* halo_h3t4_texture_bind: store texture id at a pass's slot with a sampler.
1: made (the store keeps it), and bound when the slot is one a bgfx shader
has. The decorators' textures are asked for here too, by a draw that binds
them itself (bg_h3_foliage_draw) */
static int bg_h3m_texture_bind(int slot, int id, unsigned long generation, int sampler)
{
	if (!bg_h3t4_texture_bind(slot, id, generation, sampler))
		return 0;
	if (slot < 0 || slot >= BG_H3M_SLOTS)
	{
		static BOOL told;

		if (!told)
			platform_log("bgfx: a Halo 3 material pass asks for texture slot %d: a shader has %d", slot, BG_H3M_SLOTS);
		told = TRUE;
		return 0;
	}
	bg_h3m.slots[slot].texture = bg_h3t4.textures[id];
	bg_h3m.slots[slot].flags = bg_h3m_sampler(sampler);
	bg_h3m.slots[slot].set = TRUE;
	return 1;
}

/* halo_custom_fragment_extra: slot -1, no texture at any slot. A slot from
one of the device's stages or from the depth buffer is the water pass's
(h3_water_bgfx.inl) */
static void bg_h3w_slot_from(int slot, int stage, int wrap);
static void bg_h3w_install(void);

static void bg_h3m_extra_set(int slot, int stage, int wrap)
{
	if (slot < 0 || slot >= BG_H3M_SLOTS)
	{
		memset(bg_h3m.slots, 0, sizeof(bg_h3m.slots));
		return;
	}
	bg_h3w_slot_from(slot, stage, wrap);
}

/* the slots' textures set on the draw of a pass's program, each stage past
the four given one: a shader's sampler left unbound faults on some drivers
(bg_apply_textures) */
static void bg_h3m_apply_textures(void)
{
	int slot;

	if (!bg_h2.fragment_source || !halo3_mode_active())
		return;
	for (slot = 0; slot < BG_H3M_SLOTS; slot++)
	{
		if (bg_h3m.slots[slot].set)
			bgfx_set_texture((uint8_t)(D3DTSS_MAXSTAGES + slot), bg.material_samplers[slot], bg_h3m.slots[slot].texture,
				bg_h3m.slots[slot].flags);
		else
			bgfx_set_texture((uint8_t)(D3DTSS_MAXSTAGES + slot), bg.material_samplers[slot], bg.blank, UINT32_MAX);
	}
}

/* halo_h3t4_stage_set: a stage's texture header drawn from store texture id
instead, until another texture is set at the stage (D3DDevice_SetTexture
forgets it: d3d8_gl.c's h3t4_stages, whose name here is the id plus one) */
static void bg_h3m_stage_set(int stage, void const *texture, int id, unsigned long generation)
{
	if (stage < 0 || stage >= D3DTSS_MAXSTAGES)
		return;
	h3t4_stages[stage].texture = NULL;
	h3t4_stages[stage].name = 0;
	if (!texture || id < 0 || id >= BG_H3T4_TEXTURES || !bg_h3t4.made[id] || bg_h3t4.generation[id] != generation)
		return;
	h3t4_stages[stage].texture = (D3DBaseTexture *)texture;
	h3t4_stages[stage].name = (GLuint)id + 1;
}

/* (bg_bind_textures) the store's texture for a stage's, if one is set */
static BOOL bg_h3m_stage_texture(int stage, const D3DBaseTexture *texture, bgfx_texture_handle_t *handle)
{
	int id;

	if (h3t4_stages[stage].texture != texture || !h3t4_stages[stage].name)
		return FALSE;
	id = (int)h3t4_stages[stage].name - 1;
	if (id >= BG_H3T4_TEXTURES || !bg_h3t4.made[id])
		return FALSE;
	*handle = bg_h3t4.textures[id];
	return TRUE;
}

/* (the store lets a texture go: no stage draws from it after) */
static void bg_h3m_stages_forget(void)
{
	int stage;

	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		int id = (int)h3t4_stages[stage].name - 1;

		if (h3t4_stages[stage].name && (id >= BG_H3T4_TEXTURES || !bg_h3t4.made[id]))
			h3t4_stages[stage].texture = NULL, h3t4_stages[stage].name = 0;
	}
	memset(bg_h3m.slots, 0, sizeof(bg_h3m.slots));
}

static void bg_h3m_release(unsigned long keep_generation)
{
	bg_h3t4_release(keep_generation);
	bg_h3m_stages_forget();
}

static void bg_h3m_release_id(int id)
{
	bg_h3t4_release_id(id);
	bg_h3m_stages_forget();
}

/* halo_h3t4_vram_mb: the video memory free for the store's budget, MB - the
renderer's count where its backend gives one (Vulkan's memory budget); -1
none, and the store takes its own default */
static long bg_h3m_vram_mb(void)
{
	const bgfx_stats_t *stats = bg.ready ? bgfx_get_stats() : NULL;

	if (!stats || stats->gpuMemoryMax <= 0 || stats->gpuMemoryUsed < 0 || stats->gpuMemoryUsed >= stats->gpuMemoryMax)
		return -1;
	return (long)((stats->gpuMemoryMax - stats->gpuMemoryUsed) >> 20);
}

/* halo_custom_vertex_extra: the draws of a pass's program take the vertex
shader that hands on xVertexExtra */
static void bg_h3m_vertex_extra_set(int on)
{
	bg_h3m_vertex_extra = on != 0;
}

/* a vertex program's shader with xVertexExtra, the lengths of its tangent
and binormal registers (nv2a_vsh.c): kept where the world position's form
without the lighting would be, which is never made (bg_vertex_shader_world) */
static struct bg_shader *bg_h3m_vertex_shader(struct vertex_shader_object *program, BOOL immediate)
{
	void **slot = &program->bg_shader[8 + (immediate ? 1 : 0)];

	if (!*slot)
	{
		char *glsl;

		nv2a_vertex_extra_output = 1;
		glsl = nv2a_vertex_shader_to_glsl(program->instructions, program->instruction_count, 0, NULL, FALSE);
		nv2a_vertex_extra_output = 0;
		*slot = glsl ? bg_shader_get(glsl, FALSE, 0, "Halo 3 object vertex", FALSE) : &bg_failed_shader;
		free(glsl);
	}
	return *slot;
}

/* halo_h3t4_passes: whether the passes' programs compile for this backend -
each waited for where a compiler thread still has it. Asked by the level's
make, on its own thread: only what the compiler threads share is read */
static int bg_h3m_passes(void)
{
	int index, ok = bg_h3m.asked;

	for (index = 0; ok && index < BG_H3M_PROGRAMS; index++)
	{
		struct bg_shader *shader = bg_h3m.programs[index];

		if (!shader || shader->failed)
			ok = 0;
		else if (!BGFX_HANDLE_IS_VALID(shader->shader))
		{
			pthread_mutex_lock(&bg_jobs.lock);
			while (shader->job && !shader->done)
				pthread_cond_wait(&bg_jobs.finished, &bg_jobs.lock);
			/* (done with no code: it did not compile - bg_shader_ready has yet to say so) */
			if (shader->failed || (shader->job && !shader->code))
				ok = 0;
			pthread_mutex_unlock(&bg_jobs.lock);
		}
	}
	return ok;
}

/* (bg_h2_fragment_set) a program of Halo 3 mode's may be set: the passes'
compile. The main menu's characters' program goes the same way */
static BOOL bg_h3m_fragment_allowed(void)
{
	static int allowed = -1;

	if (allowed < 0 && bg_h3m.asked)
		allowed = bg_h3m_passes();
	return allowed > 0;
}

/* as the renderer starts: the programs asked for, and the hooks set.
HALO_H3_BGFX_MATERIALS=0: none of it - the level made and drawn without the
passes, as before */
static void bg_h3m_install(void)
{
	const char *setting = SDL_getenv("HALO_H3_BGFX_MATERIALS");
	const char *source;
	int index;

	if (setting && *setting && !atoi(setting))
		return;
	for (index = 0; index < BG_H3M_PROGRAMS && (source = h3_material_pass_source(index)) != NULL; index++)
		bg_h3m.programs[index] = bg_h2_shader(source, TRUE, 0);
	bg_h3m.asked = index == BG_H3M_PROGRAMS;
	halo_h3t4_no_swizzle = 1;
	halo_h3t4_texture_bind = bg_h3m_texture_bind;
	halo_h3t4_stage_set = bg_h3m_stage_set;
	halo_h3t4_release = bg_h3m_release;
	halo_h3t4_release_id = bg_h3m_release_id;
	halo_h3t4_vram_mb = bg_h3m_vram_mb;
	halo_h3t4_passes = bg_h3m_passes;
	halo_custom_fragment_extra = bg_h3m_extra_set;
	halo_custom_vertex_extra = bg_h3m_vertex_extra_set;
	bg_h3w_install();
}
