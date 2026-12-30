/*
H3_OBJ8.INC (included by h3_level.c after h3_tex4.inc: it shares its store and records)

Halo 3's object and instance materials drawn per pixel (as the 360 game draws them: its textures
and its lighting). Before: a Halo 3 material drawn through this engine's model path - an instance
placed as an object (h3\instances\object N, its shader_model made from the level material: part_tags_write_b), an
object whose shaders are the level's environment materials (the Scarab: rasterizer_model_draw_environment_shader) - was
the NV2A's model combiners: the make's base map (re-encoded, a tint baked in, its alpha - the specular mask - dropped)
times the per-vertex light, no bump map, no specular but the engine's reflection tint, no self-illumination.

Now, where the material has a record of h3_tex4.inc's (albedo default / two_detail, opaque) and the draw is a Halo 3
level's model draw lit as h3_object_light.c lights it (h3_model_scale_begin: not the sky's, the menu's or an effect's, the frame pass
drawing), the draw takes this file's fragment program (d3d8_gl.c's halo_custom_fragment_program: the engine's model
vertex program, its reflection permutation - xT0 the base map's coordinates, xT3 the eye vector reflected about the
vertex normal):
- albedo: base x detail (x detail 2) x 4.59479 x albedo_color (the record's tint: albedo colour x diffuse coefficient),
  each map through its curve, from the disc's textures at their stored size, each with its own
  transform and sampler (the Scarab's detail bump point-sampled by its entry's filter byte); clipped at 1;
  alpha (the specular mask) base.a x detail.a x albedo_color.a where the template takes the mask from the diffuse;
- normal: the vertex normal (from xT3 and the view ray), bent by the bump map plus the detail bump (slopes added, z
  rebuilt) in a tangent frame from the screen derivatives of the place and the bump map's coordinates;
- diffuse light: the object's light as h3_object_light.c fits it from its probe (an ambient and two distant lights, in
  the frame's square-root units) evaluated at the bumped normal and squared back to light (the same light the vertex
  path gives a flat surface), times the albedo;
- specular, per the template's material model (category 4) with the material's own constants: the analytical lobe
  of the dominant light - cook_torrance (1): specular_coefficient x analytical_specular_contribution x a Beckmann /
  Cook-Torrance lobe of its roughness x a Schlick fresnel from specular_tint (blended toward the albedo by
  albedo_specular_tint_blend) to fresnel_color; two_lobe_phong (2): normal_specular_tint / normal_specular_power to
  glancing_specular_tint / glancing_specular_power by (1 - N.V)^fresnel_curve_steepness -; the area and environment
  specular as the level's own draws of the material add them (h3_level.c material_env_share, the record's add: Halo
  3's dynamic environment map is not drawn by this engine, its share folded as light - so a material looks the same
  on the level and on an instance); the specular mask over both;
- self-illumination where the template has it (simple 1, illum detail 5, times diffuse 7): self_illum_map x
  self_illum_color x self_illum_intensity, added unlit;
- written as the square root of the light (this engine's frame: h3_frame.c), into the float frame uncapped.

The shading's numbers not confirmed against the game (INFERRED): the phong lobe unnormalised (N.H^power x N.L), the
environment and area folded as the level folds them, the dominant light's share of the fitted lights ((ambient +
front)^2 - ambient^2, the fit's own split). HALO_H3_OBJ_MATERIALS=0: none of this (the old path). HALO_H3_OBJ8_DRAW=0: this program not used (the rest of
this kept). HALO_H3_OBJ8_DEBUG=n a value drawn: 1 the vertex normal, 2 the bumped normal, 3 the albedo, 4 the diffuse
light / 4, 5 the specular, 6 the mask, 7 the view ray. HALO_H3_OBJ8_SPECULAR (the analytical lobe) / _ENV (the folded share) / _BUMP: gains (1). HALO_H3_OBJ8_LOG=1.
*/

enum
{
	H3O8_MAGIC = 0x68336F38,            /* 'h3o8' */
	H3O8_SOSO_OFFSET = 0x1AC,           /* (shader_model's reserved174: 0x44 bytes no reader uses; its last 12) */
	H3O8_UNIFORMS = 56,                 /* (52 -> 56, d3d8_gl.c takes 55 past the viewport) */
	H3O8_SLOTS = 8,                     /* base, detail, detail 2, bump, detail bump, self-illumination, change colour map,
	                                       self-illumination detail */
};

/* a record's material (h3t4.records' index) */
struct h3o8_material
{
	boolean valid;
	unsigned char model, environment, illumination, bump;
	float diffuse, specular, roughness, analytical, area, environment_share, albedo_blend, steepness;
	float specular_tint[3], fresnel_colour[3], env_tint[3];
	float normal_tint[3], normal_power, glancing_tint[3], glancing_power;
	float illum_colour[3];
	float env_roughness_scale;          /* (the cube's mip = 4 x it x roughness) */
	/* (environment 1: the material's own static cube - h3_cube.inc h3cube_static; NONE: none read) */
	long static_cube;
	int static_side;
	boolean static_alpha;
};

static struct h3o8_material *h3o8_materials;
static float h3o8_uniforms[H3O8_UNIFORMS][4];
static boolean h3o8_on_now;
/* the draw's permutation is planar fog's (not drawn here); the last draw was drawn here */
static boolean h3o8_planar, h3o8_drew;

void h3_obj8_planar_fog(int planar)
{
	h3o8_planar = planar != 0;
}

int h3_obj8_drew(void)
{
	return h3o8_drew;
}
/* (HALO3_HOOK_OBJ8_COLOURS: the model draw's change colours, four rgb, before its begin; NULL none) */
static void const *h3o8_colours;
static boolean h3o8_colours_set;
/* a sandbox object's per-view area/environment term's most (linear luminance): HALO_H3_OBJ8_ENV_BOUND */
#ifndef H3O8_ENV_REFLECT_DEFAULT
#define H3O8_ENV_REFLECT_DEFAULT 1.0f
#endif
#ifndef H3O8_VIEW_SHARE_PROPS_DEFAULT
#define H3O8_VIEW_SHARE_PROPS_DEFAULT 0
#endif
/* (the area tables' linear terms: 1 the whole probe's, 0 less its dominant light) */
#ifndef H3O8_AREA_WHOLE_PROBE_DEFAULT
#define H3O8_AREA_WHOLE_PROBE_DEFAULT 0.0f
#endif
#ifndef H3O8_ENV_BOUND_DEFAULT
#define H3O8_ENV_BOUND_DEFAULT 0.08f
#endif

void h3_obj8_colours(void const *colours)
{
	h3o8_colours = colours;
	h3o8_colours_set = colours != NULL;
}

/* (h3_object_light.c) the model being drawn: its change colours' mode, its dominant light, its point
lights, whether the per-pixel program may draw it */
int h3_obj8_colour_mode(void const *colours);
int h3_obj8_player_colours(float out[4][3]);
long h3_obj8_model_definition(void);
long h3_obj8_model_object(void);
int h3_obj8_dominant(float direction[3], float intensity[3]);
int h3_obj8_probe(float sh[4][3], float direction[3], float intensity[3]);
int h3_obj8_probe_bounce(float bounce[3]);
float h3_obj8_light_scale(void);
void h3_obj8_point_lights_get(float out[2][12]);
int h3_model_obj8_is_active(void);
int h3_obj8_model_centre(float out[3]);
H3_ALIGN static boolean h3cube_nearest(float const point[3], long *texture, int *side);
H3_ALIGN static boolean h3cube_tables_bind(void);
H3_ALIGN static boolean h3cube_static(struct build *build, long tag, long *texture, int *side, boolean *alpha);

/* the materials' table made (h3o8_read makes it with the first record) */
H3_ALIGN static boolean h3o8_materials_ready(void)
{
	if (!h3o8_materials)
		h3o8_materials = calloc(H3T4_MAXIMUM_RECORDS, sizeof(*h3o8_materials));
	return h3o8_materials != NULL && h3t4.record_count < H3T4_MAXIMUM_RECORDS;
}

/* a constant's first value, else the fallback */
H3_ALIGN static float h3o8_constant(struct build *build, unsigned long postprocess, long template_tag, char const *name, float fallback)
{
	float v[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

	if (!shader_constant(build, postprocess, template_tag, name, v) || !(v[0] > -1000.0f && v[0] < 1000.0f))
		return fallback;
	return v[0];
}

H3_ALIGN static void h3o8_colour(struct build *build, unsigned long postprocess, long template_tag, char const *name, float fallback,
	float out[3])
{
	float v[4];
	int k;

	if (!shader_constant(build, postprocess, template_tag, name, v))
		v[0] = v[1] = v[2] = fallback;
	for (k = 0; k < 3; k++)
		out[k] = v[k] >= 0.0f && v[k] < 1000.0f ? v[k] : fallback;
}

/* the bitmap tag of a render method's texture named name, NONE none */
H3_ALIGN static long h3o8_texture_tag(struct build *build, unsigned long postprocess, long template_tag, char const *name)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag template_info;
	long name_count, texture_count, i;
	unsigned long names, textures;

	if (!h3_cache_tag_get(cache, template_tag, &template_info) ||
		!h3_cache_block(cache, template_info.address + 0x6C, 4, &name_count, &names) ||
		!h3_cache_block(cache, postprocess + 0x10, H3_TEXTURE_SIZE, &texture_count, &textures))
	{
		return NONE;
	}
	for (i = 0; i < name_count && i < texture_count; i++)
	{
		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * i)), name))
		{
			unsigned char const *texture = h3_cache_at(cache, textures + H3_TEXTURE_SIZE * i, H3_TEXTURE_SIZE);

			return texture ? h3_cache_tag_from_datum(cache, read32(texture + 0xC)) : NONE;
		}
	}
	return NONE;
}

/* (h3t4_plain, a plain record made) its material's model and constants read, its self-illumination map in slot 5 */
H3_ALIGN static void h3o8_read(struct build *build, struct h3t4_record *r, long index, unsigned long postprocess, long template_tag)
{
	struct h3o8_material *m;
	float transform[4];
	unsigned char sampler;

	if (!h3_obj8_on("HALO_H3_OBJ8_DRAW") || index < 0 || index >= H3T4_MAXIMUM_RECORDS)
		return;
	if (!h3o8_materials)
		h3o8_materials = calloc(H3T4_MAXIMUM_RECORDS, sizeof(*h3o8_materials));
	if (!h3o8_materials)
		return;
	m = &h3o8_materials[index];
	memset(m, 0, sizeof(*m));
	m->bump = (unsigned char)template_option(build, template_tag, 1);
	m->model = (unsigned char)template_option(build, template_tag, 4);
	m->environment = (unsigned char)template_option(build, template_tag, 5);
	m->illumination = (unsigned char)template_option(build, template_tag, 6);
	/* (a terrain's one layer: its template names layers there, not these options; its share is folded) */
	if (r->one_layer)
		m->bump = m->model = m->environment = m->illumination = 0;
	m->diffuse = h3o8_constant(build, postprocess, template_tag, "diffuse_coefficient", 1.0f);
	m->specular = h3o8_constant(build, postprocess, template_tag, "specular_coefficient", 0.0f);
	m->roughness = h3o8_constant(build, postprocess, template_tag, "roughness", 0.4f);
	m->analytical = h3o8_constant(build, postprocess, template_tag, "analytical_specular_contribution", 0.0f);
	m->area = h3o8_constant(build, postprocess, template_tag, "area_specular_contribution", 0.0f);
	m->environment_share = h3o8_constant(build, postprocess, template_tag, "environment_map_specular_contribution", 0.0f);
	/* (the disc's templates name it albedo_blend - the assault rifle's 0.75; the old name read
	0 on every material) */
	m->albedo_blend = h3o8_constant(build, postprocess, template_tag, "albedo_blend",
		h3o8_constant(build, postprocess, template_tag, "albedo_specular_tint_blend", 0.0f));
	m->steepness = h3o8_constant(build, postprocess, template_tag, "fresnel_curve_steepness", 5.0f);
	m->normal_power = h3o8_constant(build, postprocess, template_tag, "normal_specular_power", 10.0f);
	m->glancing_power = h3o8_constant(build, postprocess, template_tag, "glancing_specular_power", 10.0f);
	m->env_roughness_scale = h3o8_constant(build, postprocess, template_tag, "env_roughness_scale", 1.0f);
	h3o8_colour(build, postprocess, template_tag, "specular_tint", 1.0f, m->specular_tint);
	h3o8_colour(build, postprocess, template_tag, "fresnel_color", 1.0f, m->fresnel_colour);
	h3o8_colour(build, postprocess, template_tag, "env_tint_color", 1.0f, m->env_tint);
	h3o8_colour(build, postprocess, template_tag, "normal_specular_tint", 1.0f, m->normal_tint);
	h3o8_colour(build, postprocess, template_tag, "glancing_specular_tint", 1.0f, m->glancing_tint);
	/* (its specular values a material texture's, not read: its diffuse alone - material_texture_unread) */
	if (material_texture_unread(build, postprocess, template_tag))
	{
		m->specular = m->analytical = m->area = m->environment_share = 0.0f;
		platform_log("h3 obj8: %s: its specular values are a material texture's: drawn by its diffuse alone", r->name);
	}
	/* (no environment map: none of its share) */
	if (m->environment == 0)
		m->environment_share = 0.0f;
	/* (its own static cube) */
	m->static_cube = NONE;
	if (m->environment == 1)
	{
		long cube_tag = h3o8_texture_tag(build, postprocess, template_tag, "environment_map");

		if (!h3cube_static(build, cube_tag, &m->static_cube, &m->static_side, &m->static_alpha))
			m->static_cube = NONE;
		if (getenv("HALO_H3_OBJ8_LOG"))
			platform_log("h3 obj8: %s: static cube %s (%s)", r->name, cube_tag != NONE ? h3_cache_tag_name(build->cache, cube_tag) : "none named",
				m->static_cube != NONE ? "read" : "not read");
	}
	/* (self-illumination: simple, illum detail, times diffuse - its map at slot 5, its colour times its intensity) */
	if (m->illumination == 1 || m->illumination == 5 || m->illumination == 7)
	{
		long t = h3t4_slot(build, postprocess, template_tag, "self_illum_map", FALSE, transform, &sampler);
		float intensity = h3o8_constant(build, postprocess, template_tag, "self_illum_intensity", 1.0f);
		int k;

		h3o8_colour(build, postprocess, template_tag, "self_illum_color", 1.0f, m->illum_colour);
		for (k = 0; k < 3; k++)
			m->illum_colour[k] *= intensity;
		r->texture[5] = (short)t;
		memcpy(r->transform[5], transform, sizeof(transform));
		r->sampler[5] = sampler;
		if (t == NONE)
			m->illumination = 0;
		/* (illum detail (5) - its detail map in slot 7; with none it draws as simple) */
		if (m->illumination == 5)
		{
			long dt = h3t4_slot(build, postprocess, template_tag, "self_illum_detail_map", FALSE, transform, &sampler);

			r->texture[7] = (short)dt;
			memcpy(r->transform[7], transform, sizeof(transform));
			r->sampler[7] = sampler;
		}
	}
	else
		m->illumination = 0;
	m->valid = TRUE;
	/* (a test: HALO_H3_OBJ8_NAMES=<material name part> - every constant the template names, with its value) */
	if (getenv("HALO_H3_OBJ8_NAMES") && strstr(r->name, getenv("HALO_H3_OBJ8_NAMES")))
	{
		struct h3_cache *cache = build->cache;
		struct h3_cache_tag ti;
		long name_count = 0, constant_count = 0, n;
		unsigned long names = 0, constants = 0;

		if (h3_cache_tag_get(cache, template_tag, &ti) && h3_cache_block(cache, ti.address + 0x48, 4, &name_count, &names) &&
			h3_cache_block(cache, postprocess + 0x1C, 0x10, &constant_count, &constants))
			for (n = 0; n < name_count; n++)
				platform_log("h3 obj8 names: %s: %ld %s = %.3f %.3f %.3f %.3f", r->name, n,
					h3_cache_string(cache, h3_cache_read32(cache, names + 4 * n)),
					n < constant_count ? h3_cache_readf(cache, constants + 0x10 * n) : -999.0f,
					n < constant_count ? h3_cache_readf(cache, constants + 0x10 * n + 4) : -999.0f,
					n < constant_count ? h3_cache_readf(cache, constants + 0x10 * n + 8) : -999.0f,
					n < constant_count ? h3_cache_readf(cache, constants + 0x10 * n + 12) : -999.0f);
	}
	if (getenv("HALO_H3_OBJ8_LOG"))
		platform_log("h3 obj8: %s: model %d environment %d illumination %d bump %d; diffuse %.3f specular %.3f roughness %.3f analytical %.3f "
			"area %.3f environment %.3f (tint %.3f %.3f %.3f), specular tint %.3f %.3f %.3f, fresnel %.3f %.3f %.3f steepness %.2f, "
			"albedo blend %.2f, normal %.3f %.3f %.3f ^%.1f, glancing %.3f %.3f %.3f ^%.1f, illum %.2f %.2f %.2f", r->name,
			(int)m->model, (int)m->environment, (int)m->illumination, (int)m->bump, m->diffuse, m->specular, m->roughness, m->analytical,
			m->area, m->environment_share, m->env_tint[0], m->env_tint[1], m->env_tint[2], m->specular_tint[0], m->specular_tint[1],
			m->specular_tint[2], m->fresnel_colour[0], m->fresnel_colour[1], m->fresnel_colour[2], m->steepness, m->albedo_blend,
			m->normal_tint[0], m->normal_tint[1], m->normal_tint[2], m->normal_power, m->glancing_tint[0], m->glancing_tint[1],
			m->glancing_tint[2], m->glancing_power, m->illum_colour[0], m->illum_colour[1], m->illum_colour[2]);
}

/* (part_tags_write_b) an instance's model shader names its material's record */
H3_ALIGN static void h3o8_soso_write(unsigned char *soso, struct shader const *s)
{
	if (!soso || !s->t4_record_plus_one || !h3t4_wanted() || !h3_obj8_on("HALO_H3_OBJ8_DRAW"))
		return;
	write32(soso + H3O8_SOSO_OFFSET, H3O8_MAGIC);
	write32(soso + H3O8_SOSO_OFFSET + 4, (unsigned long)(s->t4_record_plus_one - 1));
	write32(soso + H3O8_SOSO_OFFSET + 8, h3t4.generation);
}

/* ---------- the sandbox's objects: vehicles, characters, weapons

A Halo 3 level's sandbox (h3_sandbox.c: h3_weapons.c, h3_vehicles.c, h3_characters.c) reads its models from the level's
own map - on the PC our Halo 3 levels are the 360 disc's maps (h3_cache.c reads them through h3_x360.h), so a vehicle's,
a character's or a weapon's render model, its geometry and its materials' render methods (rmsh) are the disc's own. What
it did not keep before was the material itself: h3_spartan.c's material_for made each render method this engine's
plain model shader (base map re-made with a tint, a multipurpose mask, a Halo 2 highlight). Now each model shader (soso)
the sandbox writes names a record of its render method made here as a level material's is (h3t4_plain): its textures at
the disc's size with their transforms and samplers, its albedo colour x diffuse coefficient, its environment/area share,
its material model's constants (h3o8_read) - and the model draw takes the per-pixel program (as the level's own
materials do). Change colour albedo (3 two_change_color, 4 four_change_color) adds the change
colour map (slot 6) and the object's change colours (INFERRED). Alpha-blended materials keep the old path.
HALO_H3_OBJ_DISC_MATERIALS=0: none of this (the old path). HALO_H3_OBJ8_LOG=1 logs each record. */

/* (rfix9) a Halo 3 object's own change colours (obje 0xD4, 0x18 each; the first initial permutation's colour, 0x20 each:
a weight, then the colour at 4) into own, how many (0..4). INFERRED as Q-R8-1 (which permutation, which bound) */
H3_ALIGN static int h3o8_object_colours_bounds(struct h3_cache *cache, long object_tag, float own[4][3], float upper[4][3]);

H3_ALIGN static int h3o8_object_colours(struct h3_cache *cache, long object_tag, float own[4][3])
{
	float upper[4][3];

	return h3o8_object_colours_bounds(cache, object_tag, own, upper);
}

/* the same, with each colour's upper bound (the entry's 0x10) */
H3_ALIGN static int h3o8_object_colours_bounds(struct h3_cache *cache, long object_tag, float own[4][3], float upper[4][3])
{
	long colour_count = 0;
	unsigned long colours_at = 0;
	struct h3_cache_tag ot;
	int i, k, own_count = 0;

	if (object_tag == NONE || !h3_cache_tag_get(cache, object_tag, &ot) ||
		!h3_cache_block(cache, ot.address + 0xD4, 0x18, &colour_count, &colours_at))
		return 0;
	for (i = 0; i < 4 && i < colour_count; i++)
	{
		long permutation_count = 0;
		unsigned long permutations_at = 0;

		if (!h3_cache_block(cache, colours_at + 0x18 * (unsigned long)i, 0x20, &permutation_count, &permutations_at) ||
			permutation_count < 1)
			break;
		for (k = 0; k < 3; k++)
		{
			float c = h3_cache_readf(cache, permutations_at + 4 + 4 * (unsigned long)k);
			float u = h3_cache_readf(cache, permutations_at + 0x10 + 4 * (unsigned long)k);

			own[i][k] = c >= 0.0f && c <= 4.0f ? c : 1.0f;
			upper[i][k] = u >= 0.0f && u <= 4.0f ? u : own[i][k];
		}
		own_count = i + 1;
	}
	return own_count;
}

/* (per object, not per material) every level object's (a
prop's slot: its made object definition's tag datum) own change colours and their count, filled at the make
(h3o8_props_made) and read at each draw of a change colour material by an object that has no engine change colours
(h3_obj8_colour_mode 0): its colours, black past its count - the material's record (one per material, its first
asking prop's) gave a second prop sharing the material the first one's colours, or black where the first had more.
A part's make (campaign zones) replaces its tag room's entries; the lock: a part is made on the worker while the
level draws. HALO_H3_OBJ8_PER_OBJECT=0: the record's, as before */
static struct
{
	pthread_mutex_t lock;
	boolean lock_made;
	struct h3o8_prop_colours { unsigned long definition; long object_tag; int count; float colour[4][3]; float upper[4][3]; boolean logged; char name[64]; } *entries;
	long count, capacity;
	long added, none;           /* (the level's objects added, those naming no colours) */
} h3o8_props = { PTHREAD_MUTEX_INITIALIZER, TRUE };

H3_ALIGN static void h3o8_props_lock(void)
{
	if (!h3o8_props.lock_made)
	{
		pthread_mutex_init(&h3o8_props.lock, NULL);
		h3o8_props.lock_made = TRUE;
	}
	pthread_mutex_lock(&h3o8_props.lock);
}

/* (the make: before a level's objects - first_index 0 - or a part's, from its tag room's first) the entries from that
tag index on dropped */
H3_ALIGN static void h3o8_props_forget(long first_index)
{
	long i, kept = 0;

	h3o8_props_lock();
	for (i = 0; i < h3o8_props.count; i++)
	{
		if ((long)(h3o8_props.entries[i].definition & 0xFFFF) < first_index)
			h3o8_props.entries[kept++] = h3o8_props.entries[i];
	}
	h3o8_props.count = kept;
	h3o8_props.added = h3o8_props.none = 0;
	pthread_mutex_unlock(&h3o8_props.lock);
}

H3_ALIGN static void h3o8_props_add(struct build *build, unsigned long definition, long object_tag)
{
	struct h3o8_prop_colours e;

	memset(&e, 0, sizeof(e));
	e.definition = definition;
	e.object_tag = object_tag;
	e.count = h3o8_object_colours_bounds(build->cache, object_tag, e.colour, e.upper);
	snprintf(e.name, sizeof(e.name), "%s", object_tag != NONE && h3_cache_tag_name(build->cache, object_tag) ?
		tag_short_name(h3_cache_tag_name(build->cache, object_tag)) : "none");
	h3o8_props_lock();
	if (h3o8_props.count >= h3o8_props.capacity)
	{
		long capacity = h3o8_props.capacity ? h3o8_props.capacity * 2 : 256;
		struct h3o8_prop_colours *grown = realloc(h3o8_props.entries, (size_t)capacity * sizeof(*grown));

		if (grown)
			h3o8_props.entries = grown, h3o8_props.capacity = capacity;
	}
	if (h3o8_props.count < h3o8_props.capacity)
	{
		h3o8_props.entries[h3o8_props.count++] = e;
		h3o8_props.added++;
		h3o8_props.none += e.count == 0;
	}
	pthread_mutex_unlock(&h3o8_props.lock);
}

/* (h3_sound1.c) the Halo 3 object tag (the map's tag index) a level object's made definition was made from, NONE none:
what a round hitting it reads its surface's material from */
long h3_level_object_h3_tag(long definition_index)
{
	long i, tag = NONE;

	if (definition_index == NONE)
		return NONE;
	h3o8_props_lock();
	for (i = 0; i < h3o8_props.count && tag == NONE; i++)
	{
		if ((h3o8_props.entries[i].definition & 0xFFFF) == ((unsigned long)definition_index & 0xFFFF))
			tag = h3o8_props.entries[i].object_tag;
	}
	pthread_mutex_unlock(&h3o8_props.lock);
	return tag;
}

/* a point t of the way from a to b in hue / saturation / value (hue the short way round), each
channel truncated to 8 bits */
H3_ALIGN static void h3o8_rgb_hsv(float const c[3], float hsv[3])
{
	float mx = c[0] > c[1] ? (c[0] > c[2] ? c[0] : c[2]) : (c[1] > c[2] ? c[1] : c[2]);
	float mn = c[0] < c[1] ? (c[0] < c[2] ? c[0] : c[2]) : (c[1] < c[2] ? c[1] : c[2]), d = mx - mn, h = 0.0f;

	if (d > 1e-6f)
	{
		if (mx == c[0])
			h = (c[1] - c[2]) / d;
		else if (mx == c[1])
			h = 2.0f + (c[2] - c[0]) / d;
		else
			h = 4.0f + (c[0] - c[1]) / d;
		h /= 6.0f;
		if (h < 0.0f)
			h += 1.0f;
	}
	hsv[0] = h;
	hsv[1] = mx > 1e-6f ? d / mx : 0.0f;
	hsv[2] = mx;
}

H3_ALIGN static void h3o8_hsv_point(float const a[3], float const b[3], float t, float out[3])
{
	float ha[3], hb[3], h, sat, v, f, p, q, w, rgb[3];
	int k, sector;

	h3o8_rgb_hsv(a, ha);
	h3o8_rgb_hsv(b, hb);
	if (hb[0] - ha[0] > 0.5f)
		hb[0] -= 1.0f;
	else if (ha[0] - hb[0] > 0.5f)
		hb[0] += 1.0f;
	h = ha[0] + (hb[0] - ha[0]) * t;
	h -= floorf(h);
	sat = ha[1] + (hb[1] - ha[1]) * t;
	v = ha[2] + (hb[2] - ha[2]) * t;
	sector = (int)(h * 6.0f) % 6;
	f = h * 6.0f - floorf(h * 6.0f);
	p = v * (1.0f - sat);
	q = v * (1.0f - sat * f);
	w = v * (1.0f - sat * (1.0f - f));
	switch (sector)
	{
		case 0: rgb[0] = v, rgb[1] = w, rgb[2] = p; break;
		case 1: rgb[0] = q, rgb[1] = v, rgb[2] = p; break;
		case 2: rgb[0] = p, rgb[1] = v, rgb[2] = w; break;
		case 3: rgb[0] = p, rgb[1] = q, rgb[2] = v; break;
		case 4: rgb[0] = w, rgb[1] = p, rgb[2] = v; break;
		default: rgb[0] = v, rgb[1] = p, rgb[2] = q; break;
	}
	for (k = 0; k < 3; k++)
	{
		float c = rgb[k] < 0.0f ? 0.0f : rgb[k] > 1.0f ? 1.0f : rgb[k];

		out[k] = floorf(c * 255.0f) / 255.0f;
	}
}

/* the drawn object's own colours (its definition's tag datum), their count; -1 not a level object's */
H3_ALIGN static int h3o8_props_find(unsigned long definition, float out[4][3], float upper[4][3], char const *material)
{
	long i;
	int count = -1;

	if (!h3o8_props.lock_made)
		return -1;
	pthread_mutex_lock(&h3o8_props.lock);
	for (i = 0; i < h3o8_props.count; i++)
	{
		if (h3o8_props.entries[i].definition == definition)
		{
			memcpy(out, h3o8_props.entries[i].colour, sizeof(float[4][3]));
			memcpy(upper, h3o8_props.entries[i].upper, sizeof(float[4][3]));
			count = h3o8_props.entries[i].count;
			/* (each level object's first change-colour draw logged - the per-object colours at work) */
			if (!h3o8_props.entries[i].logged)
			{
				h3o8_props.entries[i].logged = TRUE;
				platform_log("h3 obj8: RT-3b: %s (definition %08lx) drawn with %s: %d colours of its own, %d black", h3o8_props.entries[i].name,
					definition, material, count, 4 - count);
			}
			break;
		}
	}
	pthread_mutex_unlock(&h3o8_props.lock);
	return count;
}

/* a change colour material's (albedo 3, 4) map in slot 6 and its own change colours (white where it names none) */
H3_ALIGN static void h3o8_change_read(struct build *build, struct h3t4_record *r, unsigned long postprocess, long template_tag,
	long object_tag)
{
	static char const *const colour_names[4] = { "primary_change_color", "secondary_change_color", "tertiary_change_color",
		"quaternary_change_color" };
	float transform[4], value[4];
	unsigned char sampler;
	int i, k;

	for (i = 0; i < 4; i++)
	{
		r->change_default[i][0] = r->change_default[i][1] = r->change_default[i][2] = 1.0f;
		r->change_from_material[i] = 0;
	}
	if (r->albedo != 3 && r->albedo != 4)
		return;
	r->texture[6] = (short)h3t4_slot(build, postprocess, template_tag, "change_color_map", FALSE, transform, &sampler);
	memcpy(r->transform[6], transform, sizeof(transform));
	r->sampler[6] = sampler;
	{
		/* (a material that names no change colours of its own - The Ark's Covenant storage cases' cov_storage_shell /
		_metal, white - takes those of the object whose model asked it (object_tag): its change colours block (obje
		0xD4, 0x18 each), the first initial permutation's colour (0x20 each: a weight, then the colour at 4) - so a level
		object drawn as one keeps the colour it is placed in. Before: white, the crate grey and the folded environment's
		desert orange over it. INFERRED (which permutation, and whether the lower or upper bound) */
		float own[4][3];
		int own_count = h3o8_object_colours(build->cache, object_tag, own);

		for (i = 0; i < 4; i++)
		{
			if (shader_constant(build, postprocess, template_tag, colour_names[i], value))
			{
				for (k = 0; k < 3; k++)
					r->change_default[i][k] = value[k] >= 0.0f && value[k] <= 4.0f ? value[k] : 1.0f;
				r->change_from_material[i] = 1;
			}
			else if (i < own_count && h3_obj8_on("HALO_H3_OBJ8_PROP_COLOURS"))
				for (k = 0; k < 3; k++)
					r->change_default[i][k] = own[i][k];
			/* (the original game's rule: "an object that defines fewer colours than the template reads gets black
			(0,0,0) for the missing ones ... do not substitute white" - for a prop's material whose object is known and
			names some colours; HALO_H3_OBJ8_MISSING_BLACK=0: white, as before) */
			else if (object_tag != NONE && own_count > 0 && h3_obj8_on("HALO_H3_OBJ8_PROP_COLOURS") &&
				h3_obj8_on("HALO_H3_OBJ8_MISSING_BLACK"))
				for (k = 0; k < 3; k++)
					r->change_default[i][k] = 0.0f;
		}
		if (own_count && getenv("HALO_H3_OBJ8_LOG"))
			platform_log("h3 obj8: %s: its object %s's own change colours (%d)", r->name,
				h3_cache_tag_name(build->cache, object_tag), own_count);
	}
	if (getenv("HALO_H3_OBJ8_LOG"))
		platform_log("h3 obj8: %s: change colour map %d, own colours %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f", r->name,
			(int)r->texture[6], r->change_default[0][0], r->change_default[0][1], r->change_default[0][2], r->change_default[1][0],
			r->change_default[1][1], r->change_default[1][2], r->change_default[2][0], r->change_default[2][1], r->change_default[2][2],
			r->change_default[3][0], r->change_default[3][1], r->change_default[3][2]);
}

static long *h3o8_sandbox_records;
static long h3o8_sandbox_record_count;

H3_ALIGN static boolean h3o8_objects_on(void)
{
	return h3_obj8_on("HALO_H3_OBJ_DISC_MATERIALS") && h3_obj8_on("HALO_H3_OBJ8_DRAW");
}

/* whether a blended sandbox material (its short name) is hidden: HALO_H3_SANDBOX_BLENDED unset/0 the wheel
blurs only, 1 none, 2 all */
H3_ALIGN static boolean h3o8_blended_hidden(char const *name)
{
	char const *setting = getenv("HALO_H3_SANDBOX_BLENDED");
	int mode = setting && *setting ? atoi(setting) : 0;

	if (mode == 1)
		return FALSE;
	if (mode == 2)
		return TRUE;
	return name && strstr(name, "blur") != NULL;
}

/* a render method of the level's map made a record (as h3t4_plain makes a level material's, its own tint and share
computed here: the sandbox's model shader has no level bitmap of it); its index, NONE none */
H3_ALIGN static long h3o8_object_record(struct build *build, long method)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag t;
	struct h3t4_record *r;
	long count = 0, template_tag, base, i;
	unsigned long postprocess = 0;
	char const *name;
	int albedo, blend, k;
	float transform[4], value[4], share;
	unsigned char sampler;

	if (!h3t4_wanted() || !h3o8_objects_on() || build->menu_level || h3_odst || method == NONE || !h3t4.records)
		return NONE;
	for (i = 0; i < h3t4.record_count; i++)
		if (h3t4.records[i].object_tag_plus_one == method + 1)
			return i;
	if (!h3_cache_tag_get(cache, method, &t) || t.group_tag != 'rmsh' || !h3_cache_block(cache, t.address + 0x28, 0x8C, &count, &postprocess) ||
		count < 1)
	{
		return NONE;
	}
	template_tag = h3_cache_reference(cache, postprocess);
	name = tag_short_name(h3_cache_tag_name(cache, method));
	albedo = template_option(build, template_tag, 0);
	blend = (int)h3_cache_read32(cache, postprocess + 0x68);
	if (getenv("HALO_H3_OBJ8_LOG"))
		platform_log("h3 obj8: object material %s: template %s, albedo %d, blend %d", h3_cache_tag_name(cache, method),
			tag_short_name(h3_cache_tag_name(cache, template_tag)), albedo, blend);
	/* (a multiplied (2) or alpha-blended (3) material - a vehicle's wheel blur, a weapon's decal - the sandbox writes
	as an opaque model shader: the Mongoose's, the Warthog's, the Chopper's wheels hidden under solid dark discs. Halo 3
	blends them by alpha its functions drive (a wheel blur shows only at speed); this engine draws no blended sandbox
	material yet, so their draws are discarded here - the geometry and the level's tags kept as they were (the replays'
	object hashes). A STAND-IN. HALO_H3_SANDBOX_BLENDED=1: drawn as before.
	Now only the wheel blurs - the materials named *blur* (mongoose_blur, blur,
	brute_chopper_blur, hornet_blur) - are hidden: a vehicle's glass, a scope's lens, a weapon's
	decal are blended too and were hidden with them; they draw as they did before until the blended sandbox path exists.
	HALO_H3_SANDBOX_BLENDED=2: every blended material hidden, as at first) */
	if ((blend == 2 || blend == 3) && h3o8_blended_hidden(name) && h3o8_materials_ready() &&
		(r = h3t4_record_new(NULL, _h3t4_plain, name)))
	{
		r->object_tag_plus_one = method + 1;
		r->hidden = TRUE;
		h3o8_materials[h3t4.record_count].valid = TRUE;
		pthread_mutex_lock(&h3t4.lock);
		i = h3t4.record_count++;
		pthread_mutex_unlock(&h3t4.lock);
		return i;
	}
	/* (a scope's lens - alpha-blended (3), which the sandbox writes as an opaque model
	shader and the old pass drew with a fixed reflection (6.0 = its environment contribution x specular coefficient, the
	engine's own cube) - takes a record: still drawn opaque (as before; the blended sandbox path does not exist yet), but
	lit as any dynamic-environment material - the level's cube x env tint x contribution x mask x coefficient x the probe's area light.
	HALO_H3_OBJ8_LENS=0: as before) */
	if (blend == 3 && name && strstr(name, "lens") && h3_obj8_on("HALO_H3_OBJ8_LENS"))
		blend = 0;
	if (blend != 0 || (albedo != 0 && albedo != 7 && albedo != 3 && albedo != 4))
		return NONE;
	base = h3t4_slot(build, postprocess, template_tag, "base_map", FALSE, transform, &sampler);
	if (base == NONE || !(r = h3t4_record_new(NULL, _h3t4_plain, name)))
		return NONE;
	r->object_tag_plus_one = method + 1;
	r->albedo = (unsigned char)albedo;
	r->texture[0] = (short)base;
	memcpy(r->transform[0], transform, sizeof(transform));
	r->sampler[0] = sampler;
	h3t4_slot_animation(build, postprocess, template_tag, "base_map", r->animation[0]);
	{
		static char const *const names[4] = { "detail_map", "detail_map2", "bump_map", "bump_detail_map" };

		for (k = 0; k < 4; k++)
		{
			long tx = h3t4_slot(build, postprocess, template_tag, names[k], k >= 2, transform, &sampler);

			if (k == 1 && albedo != 7)
				tx = NONE;
			r->texture[1 + k] = (short)tx;
			memcpy(r->transform[1 + k], transform, sizeof(transform));
			r->sampler[1 + k] = sampler;
			if (tx != NONE)
				h3t4_slot_animation(build, postprocess, template_tag, names[k], r->animation[1 + k]);
		}
	}
	/* (a sandbox record has no asking object) */
	h3o8_change_read(build, r, postprocess, template_tag, NONE);
	/* (the tint: albedo_color (default albedo only, as shader_index) x the diffuse coefficient) */
	if (albedo == 0 && shader_constant(build, postprocess, template_tag, "albedo_color", value))
		for (k = 0; k < 3; k++)
			r->tint[k] = value[k] >= 0.0f && value[k] < 100.0f ? value[k] : 1.0f;
	if (shader_constant(build, postprocess, template_tag, "diffuse_coefficient", value) && value[0] >= 0.0f && value[0] < 100.0f)
		for (k = 0; k < 3; k++)
			r->tint[k] *= value[0];
	/* (the environment and area share as the level folds them: material_env_share; its static cube not taken) */
	share = material_env_share(build, postprocess, template_tag);
	material_env_reflection_tag = NONE;
	r->add_by_alpha = share < 0.0f;
	r->add = share < 0.0f ? -share : share;
	if (r->add > 0.0f)
		for (k = 0; k < 3; k++)
			r->add_colour[k] = (float)(int)(material_share_colour[k] * 100.0f + 0.5f) / 100.0f;
	{
		float colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

		r->mask_from_diffuse = template_option(build, template_tag, 3) == 1;
		r->albedo_alpha = albedo == 0 && shader_constant(build, postprocess, template_tag, "albedo_color", colour) ? colour[3] : 1.0f;
		if (!(r->albedo_alpha >= 0.0f && r->albedo_alpha <= 1.0f))
			r->albedo_alpha = 1.0f;
	}
	h3o8_read(build, r, h3t4.record_count, postprocess, template_tag);
	if (!h3o8_materials || !h3o8_materials[h3t4.record_count].valid)
		return NONE;
	if (getenv("HALO_H3_OBJ8_LOG"))
		platform_log("h3 obj8: object record %ld %s: tint %.3f %.3f %.3f add %.3f%s, mask %s x %.2f, textures %d %d %d %d %d %d %d", h3t4.record_count,
			name, r->tint[0], r->tint[1], r->tint[2], r->add, r->add_by_alpha ? " by alpha" : "", r->mask_from_diffuse ? "diffuse" : "none",
			r->albedo_alpha, (int)r->texture[0], (int)r->texture[1], (int)r->texture[2], (int)r->texture[3], (int)r->texture[4],
			(int)r->texture[5], (int)r->texture[6]);
	pthread_mutex_lock(&h3t4.lock);
	i = h3t4.record_count++;
	pthread_mutex_unlock(&h3t4.lock);
	return i;
}

/* (the make, after the sandbox's gather) each of its model shaders' render methods made a record, then the store's
textures they asked for read (the level's own read pass is done by now) */
H3_ALIGN static void h3o8_sandbox_records_make(struct build *build, struct h3_sandbox const *sandbox)
{
	long i, n = 0, made = 0;
	struct h3_page_request *q;
	long *which;
	char why[160];

	free(h3o8_sandbox_records);
	h3o8_sandbox_records = NULL;
	h3o8_sandbox_record_count = 0;
	if (!sandbox || !h3o8_objects_on() || !h3t4_wanted())
		return;
	h3o8_sandbox_record_count = h3_sandbox_soso_count(sandbox);
	if (h3o8_sandbox_record_count <= 0 || !(h3o8_sandbox_records = malloc(sizeof(long) * (size_t)h3o8_sandbox_record_count)))
	{
		h3o8_sandbox_record_count = 0;
		return;
	}
	for (i = 0; i < h3o8_sandbox_record_count; i++)
	{
		h3o8_sandbox_records[i] = h3o8_object_record(build, h3_sandbox_soso_method(sandbox, i));
		made += h3o8_sandbox_records[i] != NONE;
	}
	q = calloc((size_t)h3t4.texture_count + 1, sizeof(*q));
	which = calloc((size_t)h3t4.texture_count + 1, sizeof(*which));
	for (i = 0; q && which && i < h3t4.texture_count; i++)
	{
		struct h3t4_texture const *t = &h3t4.textures[i];

		if (t->raw || t->resident || t->failed || t->read_done || t->source.page == NONE || !t->source.size)
			continue;
		q[n].page = t->source.page;
		q[n].offset = t->source.offset;
		q[n].size = t->source.size;
		which[n++] = i;
	}
	if (n && !h3_cache_pages_read(build->cache, q, n, why, sizeof(why), NULL))
		platform_log("h3 obj8: the sandbox's textures not read: %s", why);
	else
		for (i = 0; i < n; i++)
			if (q[i].got && q[i].out)
				h3t4_texture_read(which[i], q[i].out);
	for (i = 0; q && i < n; i++)
		free(q[i].out);
	free(q);
	free(which);
	platform_log("h3 obj8: the sandbox's %ld model shaders: %ld drawn with their render method's record, %ld textures read", h3o8_sandbox_record_count,
		made, n);
}

/* (the make, after h3_sandbox_write) each of its model shaders that has a record names it, as h3o8_soso_write does */
H3_ALIGN static void h3o8_sandbox_mark(struct region *tags, unsigned long instances, long sandbox_first, struct h3_sandbox const *sandbox)
{
	long i;

	for (i = 0; h3o8_sandbox_records && i < h3o8_sandbox_record_count; i++)
	{
		long tag = h3_sandbox_soso_tag(sandbox, i);
		unsigned long address;
		unsigned char *soso;

		if (h3o8_sandbox_records[i] == NONE || tag == NONE)
			continue;
		address = read32(region_at(tags, instances + XBOX_TAG_INSTANCE_SIZE * (unsigned long)(sandbox_first + tag) + 20));
		if (address < tags->link)
			continue;
		soso = region_at(tags, address - tags->link);
		write32(soso + H3O8_SOSO_OFFSET, H3O8_MAGIC);
		write32(soso + H3O8_SOSO_OFFSET + 4, (unsigned long)h3o8_sandbox_records[i]);
		write32(soso + H3O8_SOSO_OFFSET + 8, h3t4.generation);
	}
	free(h3o8_sandbox_records);
	h3o8_sandbox_records = NULL;
	h3o8_sandbox_record_count = 0;
}

/* ---------- where they are drawn (the render thread) */

/* a model draw's shader's record (environment: the senv's own, else the model shader's), its material read; NULL none */
H3_ALIGN static struct h3t4_record const *h3o8_record_of(void const *shader, int environment)
{
	unsigned char const *p = shader;
	unsigned long index;
	struct h3t4_record const *r;

	if (!p || !h3t4.records || !h3o8_materials)
		return NULL;
	if (environment)
		r = h3t4_record_of(shader);
	else
	{
		if (read32(p + H3O8_SOSO_OFFSET) != H3O8_MAGIC || read32(p + H3O8_SOSO_OFFSET + 8) != h3t4.generation)
			return NULL;
		index = read32(p + H3O8_SOSO_OFFSET + 4);
		r = index < (unsigned long)h3t4.record_count ? &h3t4.records[index] : NULL;
	}
	if (!r || r->kind != _h3t4_plain || !h3o8_materials[r - h3t4.records].valid)
		return NULL;
	return r;
}

/* (the model draw, before its vertex program is chosen: HALO3_HOOK_OBJ8_PERMUTATION) TRUE: this draw is drawn here -
its vertex program the reflection permutation (xT3) */
int h3_obj8_wanted(void const *shader, int environment)
{
	if (!h3t4_halo3() || !h3_model_obj8_is_active() || !halo_custom_fragment_program || !halo_custom_fragment_extra)
		return 0;
	return h3o8_record_of(shader, environment) != NULL;
}

/* (an area table's two functions, written out for each table's sampler: a program for bgfx may not hand a sampler to a
function) */
#define H3O8_TABLE_SOURCE(n) \
	"vec3 table" #n "_texel(ivec2 p) { return (texelFetch(tex" #n ", p, 0).rgb * 65280.0 + texelFetch(tex" #n ", p + ivec2(0, 32), 0).rgb * 255.0) / 65535.0 * 32.0 - 1.0; }\n" \
	"vec3 table" #n "_at(vec2 uv)\n" \
	"{\n" \
	"	vec2 p = clamp(uv * 32.0 - 0.5, 0.0, 31.0);\n" \
	"	ivec2 i = ivec2(floor(p)), j = min(i + 1, ivec2(31));\n" \
	"	vec2 f = p - vec2(i);\n" \
	"	return mix(mix(table" #n "_texel(i), table" #n "_texel(ivec2(j.x, i.y)), f.x), mix(table" #n "_texel(ivec2(i.x, j.y)), table" #n "_texel(j), f.x), f.y);\n" \
	"}\n"

static char const h3o8_source[] =
	"#version 450 core\n"
	"in vec4 xD0;\n"
	"in vec4 xD1;\n"
	"in vec4 xT0;\n"
	"in vec4 xT1;\n"
	"in vec4 xT2;\n"
	"in vec4 xT3;\n"
	"in float xFog;\n"
	/* (the vertex's light transfer, handed on by this program's vertex stage - d3d8_gl.c halo_custom_vertex_extra - as the
	lengths of the model vertex's tangent (x) and binormal (y): h3_spartan.c prt_vertex. x: 0.10 + 0.25 x AO on a
	PRT-ambient mesh, 0.55 + 0.25 x AO on a linear or quadratic one, 1 (or 0: no tangent) where the mesh has no stream;
	y: 0.10 + 0.5 x (0.55 + the linear transfer along the vertex normal), 1 where it is not carried) */
	"in vec2 xVertexExtra;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"uniform vec4 texture_scale[4];\n"
	"uniform vec4 fog_color;\n"
	"uniform vec4 fog_parameters;\n"
	"uniform vec4 ps_c0[8];\n"
	"uniform vec4 ps_c1[8];\n"
	"uniform vec4 ps_final_c0;\n"
	"uniform vec4 h2u[56];\n"
	"uniform sampler2D tex4;\nuniform sampler2D tex5;\nuniform sampler2D tex6;\nuniform sampler2D tex7;\nuniform sampler2D tex8;\n"
	"uniform sampler2D tex9;\nuniform sampler2D tex10;\nuniform sampler2D tex11;\nuniform sampler2D tex12;\nuniform sampler2D tex13;\nuniform sampler2D tex14;\n"
	/* 52 the vertex occlusion on the specular terms (x), on the diffuse light - the visibility ratio - (y), a linear or
	quadratic part's ratio from its transfer (z), the two-lobe area light from the probe (w); 53 the change mask's curve
	(x), the cube path (y: on), the bound cube's side (z: 0 none, black), its curve (w: 0 the 360's); 54 the cube's mip
	(x), an occlusion factor (y), the highlight cap (z), the area term (w); 55 the cap's small term (x), the two-lobe
	specular colour (y), the tables' linear terms from the whole probe (z), the cube's texels as light without the alpha
	scale (w) */
	/* h2u: 0 the viewport; 1 debug, flip, -, alpha test; 2 3 4 the view's centre, right and up rays (w: detail multiplier,
	mask from the diffuse, albedo_color's alpha); 5 the base scale (xy); 6 the albedo colour, material model; 7 the
	ambient, environment kind; 8 9 the first distant light's travel and colour; 10 11 the second's; 12 specular
	coefficient, roughness, analytical, area; 13 environment, albedo blend, fresnel steepness, normal power; 14 specular
	tint, glancing power; 15 fresnel colour, self-illumination; 16 the level's environment and area share (rgb; w: by the
	mask); 17 normal tint; 18 glancing tint; 19 the
	self-illumination's colour; 20..25 the slots' transforms; 26 27 their curves; 28 29 their present flags; 30 gains:
	specular, environment, bump, bump green; 31 the albedo option; 32..35 the change colours (primary, secondary,
	tertiary, quaternary); 36 the change colour map's transform; 37 the env tint; 31.z the change colour mode (0
	the material's own, 1 the object's A..D, 2 its C and D), 31.w the point lights' count, 15.w the self-illumination
	option; 38 the environment bound (x), the dominant-light switch (y); 39 the dominant light's intensity (w: known);
	40..45 the two point lights (place from the camera, 1 / radius squared; cone axis, falloff scale; colour, falloff
	offset); 46 the self-illumination detail's transform */
	"vec2 xf(int i, vec2 uv) { return i == 6 ? uv * h2u[36].xy + h2u[36].zw : i == 7 ? uv * h2u[46].xy + h2u[46].zw : uv * h2u[20 + i].xy + h2u[20 + i].zw; }\n"
	"float curve_of(int i) { return h2u[26 + i / 4][i % 4]; }\n"
	"float has(int i) { return h2u[28 + i / 4][i % 4]; }\n"
	"vec3 g360(vec3 v) { vec3 k = v * 255.0; vec3 s = mix(mix(vec3(1.0), vec3(2.0), step(vec3(64.0), k)), mix(vec3(4.0), vec3(8.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"	vec3 l = s * k - mix(mix(vec3(0.0), vec3(64.0), step(vec3(64.0), k)), mix(vec3(256.0), vec3(1024.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"	return (l + l * s / 1024.0) / 1023.0; }\n"
	/* (the level's cube along d - its y negated -, the faces side by side in D3D's order in tex12,
	at a fixed mip; radiance = rgb (through the 360 curve) x alpha x 256) */
	"vec3 cube_at(vec3 d, float lod)\n"
	"{\n"
	"	if (h2u[53].z < 0.5) return vec3(0.0);\n"
	"	d.y = -d.y;\n"
	"	vec3 a = abs(d); float face, ma; vec2 st;\n"
	"	if (a.x >= a.y && a.x >= a.z) { ma = a.x; face = d.x > 0.0 ? 0.0 : 1.0; st = vec2(d.x > 0.0 ? -d.z : d.z, -d.y); }\n"
	"	else if (a.y >= a.z) { ma = a.y; face = d.y > 0.0 ? 2.0 : 3.0; st = vec2(d.x, d.y > 0.0 ? d.z : -d.z); }\n"
	"	else { ma = a.z; face = d.z > 0.0 ? 4.0 : 5.0; st = vec2(d.z > 0.0 ? d.x : -d.x, -d.y); }\n"
	"	vec2 uv = st / max(ma, 1e-6) * 0.5 + 0.5;\n"
	"	float ls = max(h2u[53].z / exp2(lod), 1.0);\n"
	"	uv = clamp(uv, vec2(0.5 / ls), vec2(1.0 - 0.5 / ls));\n"
	"	vec4 c = textureLod(tex12, vec2((face + uv.x) / 6.0, uv.y), lod);\n"
	"	vec3 rgb = h2u[53].w < 0.5 ? g360(c.rgb) : c.rgb;\n"
	"	return h2u[55].w > 0.5 ? rgb : rgb * c.a * 256.0;\n"
	"}\n"
	/* (an area table's texel - 16 bits a value over two rows, h3_cube.inc - and the table at a point: the four texels
	round it blended, the edges clamped; texel (column, row) sits at ((column + 0.5) / 32, (row + 0.5) / 32)) */
	H3O8_TABLE_SOURCE(13)
	H3O8_TABLE_SOURCE(14)
	"vec3 lin(vec3 v, int i)\n"
	"{\n"
	"	float c = curve_of(i);\n"
	"	if (c < 0.5) { vec3 k = v * 255.0; vec3 s = mix(mix(vec3(1.0), vec3(2.0), step(vec3(64.0), k)), mix(vec3(4.0), vec3(8.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"		vec3 l = s * k - mix(mix(vec3(0.0), vec3(64.0), step(vec3(64.0), k)), mix(vec3(256.0), vec3(1024.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"		return (l + l * s / 1024.0) / 1023.0; }\n"
	"	if (c < 1.5) return v;\n"
	"	return mix(v / 12.92, pow((v + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), v));\n"
	"}\n"
	/* (the object's fitted light - square-root units - at a normal, and as light; plus the draw's point lights as
	the model lighting programs light by them (nv2a_psh.c model_lighting: falloff 1 - d^2/r^2, N.L, the cone), at the
	pixel's place) */
	"vec3 place;\n"
	"vec3 points(vec3 n)\n"
	"{\n"
	"	vec3 sum = vec3(0.0);\n"
	"	for (int j = 0; j < 2; j++)\n"
	"	{\n"
	"		if (float(j) + 0.5 > h2u[31].w) break;\n"
	"		vec3 to_light = h2u[40 + 3 * j].xyz - place;\n"
	"		float d2 = dot(to_light, to_light);\n"
	"		vec3 l = to_light * inversesqrt(max(d2, 1e-12));\n"
	"		sum += max(1.0 - d2 * h2u[40 + 3 * j].w, 0.0) * clamp(dot(l, n), 0.0, 1.0) *\n"
	"			clamp(dot(l, -h2u[41 + 3 * j].xyz) * h2u[41 + 3 * j].w + h2u[42 + 3 * j].w, 0.0, 1.0) * h2u[42 + 3 * j].rgb;\n"
	"	}\n"
	"	return sum;\n"
	"}\n"
	"vec3 drawn(vec3 n) { return max(h2u[7].rgb + h2u[9].rgb * max(dot(n, -h2u[8].xyz), 0.0) + h2u[11].rgb * max(dot(n, -h2u[10].xyz), 0.0) + points(n), vec3(0.0)); }\n"
	/* (where the object's probe is order 2 with the dominant light (h2u[51].w), the diffuse light is that probe's
	irradiance at the pixel's normal - h3_object_light.c's order_2_dominant_light, h2u[47..50] its terms x the exposure,
	h2u[51] its dominant direction, h2u[39] its intensity - with the point lights added in the frame's square-root units as
	the vertex programs add them; else the fit's lights squared as before (they darken the half-tones: the square of a sum) */
	/* (vis: the vertex's visibility ratio, on the probe's light less its dominant light (x) and on the dominant light (y)) */
	"vec2 vis = vec2(1.0);\n"
	/* (h2u[47].w: the probe is an object's over a lightmapped surface, h3_object_light.c object_probe_light - the
	dominant light a light from its direction in all three bands, colour / (4 pi) x (1 + 2 c + 5/8 (3 c c - 1)), and the
	ground's light from below (h2u[48].w, h2u[49].w, h2u[50].w its red, green and blue; its constant and linear parts are
	in the terms already) adding its quadratic part about the up axis. Else a level surface's form: the dominant light x
	0.281 x the cosine) */
	"vec3 sh_parts(vec3 n, vec2 w)\n"
	"{\n"
	"	vec3 d = h2u[51].xyz, I = h2u[39].rgb;\n"
	"	vec3 lx = h2u[50].rgb + 0.4886025 * d.x * I, ly = h2u[48].rgb + 0.4886025 * d.y * I, lz = -h2u[49].rgb + 0.4886025 * d.z * I;\n"
	"	vec3 rest = (0.886227 * (h2u[47].rgb - 0.2820948 * I) - 1.023328 * (n.x * lx + n.y * ly + n.z * lz)) / 3.1415926535;\n"
	"	float c = dot(d, n);\n"
	"	vec3 lobe = max(c, 0.0) * I * 0.281;\n"
	"	if (h2u[47].w > 0.5)\n"
	"	{\n"
	"		rest += vec3(h2u[48].w, h2u[49].w, h2u[50].w) * (0.625 * (3.0 * n.z * n.z - 1.0) / 12.566370614);\n"
	"		lobe = max(I * ((1.0 + 2.0 * c + 0.625 * (3.0 * c * c - 1.0)) / 12.566370614), vec3(0.0));\n"
	"	}\n"
	"	vec3 e = max(rest, vec3(0.0)) * w.x + lobe * w.y;\n"
	"	return max(e, vec3(0.0));\n"
	"}\n"
	"vec3 sh_light(vec3 n) { return sh_parts(n, vec2(1.0)); }\n"
	"vec3 light(vec3 n)\n"
	"{\n"
	"	if (h2u[51].w > 0.5) { vec3 r = sqrt(sh_parts(n, vis)); if (h2u[51].w > 1.5) r = max(r, h2u[7].rgb); r += points(n); return r * r; }\n"
	"	vec3 d = drawn(n); return d * d * vis.x;\n"
	"}\n"
	/* (the analytic highlight's cap 1 + min(n . the probe's linear direction, p x mean(L0)) - p the PRT
	ambient byte this path does not have: h2u[55].x stands in (0.282, open, x the probe's mean L0); with no probe, 1) */
	"float vao = 1.0;\n"
	"vec3 shown_area = vec3(0.0), shown_env = vec3(0.0);\n"
	"float highlight_cap(vec3 n)\n"
	"{\n"
	"	if (h2u[54].z < 0.5 || h2u[51].w < 0.5) return 1.0;\n"
	"	vec3 d = h2u[51].xyz, I = h2u[39].rgb, w = vec3(0.2126, 0.7152, 0.0722);\n"
	"	vec3 L = vec3(dot(h2u[50].rgb + 0.4886025 * d.x * I, w), dot(h2u[48].rgb + 0.4886025 * d.y * I, w), dot(-h2u[49].rgb + 0.4886025 * d.z * I, w));\n"
	"	vec3 ld = dot(L, L) > 1e-12 ? -normalize(L) : d;\n"
	"	return max(1.0 + min(dot(n, ld), max(h2u[55].x * vao / max(h2u[1].z, 1e-6), 0.001)), 0.0);\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	if (h2u[1].x < -0.5) discard;\n"
	"	vec2 ndc = (gl_FragCoord.xy - h2u[0].xy) / max(h2u[0].zw, vec2(1.0)) * 2.0 - 1.0;\n"
	"	if (h2u[1].y > 0.5) ndc.y = -ndc.y;\n"
	"	vec3 ray = normalize(h2u[2].xyz + ndc.x * h2u[3].xyz + ndc.y * h2u[4].xyz);\n"
	"	vec3 v = -ray;\n"
	/* (the vertex's occlusion AO = coefficient 0 x 3.54491: on every specular term - the area and environment terms and
	the highlight - and in the highlight cap's small term p x mean(L0). The diffuse light's visibility ratio is set below,
	once the vertex normal is known. HALO_H3_OBJ8_VERTEX_AO=0 / HALO_H3_OBJ8_VERTEX_VIS=0: 1) */
	"	bool has_ao = xVertexExtra.x > 0.05 && xVertexExtra.x < 0.97;\n"
	"	bool directional = xVertexExtra.x > 0.525;\n"
	"	float ao_v = max((xVertexExtra.x - (directional ? 0.55 : 0.10)) / 0.25, 0.0);\n"
	"	vao = has_ao && h2u[52].x > 0.5 ? ao_v : 1.0;\n"

	"	place = ray * (1.0 / gl_FragCoord.w) / max(dot(ray, normalize(h2u[2].xyz)), 0.01);\n"
	"	float rl = length(xT3.xyz);\n"
	/* (at a silhouette the reflection is near -v and the sum near 0: the view ray then) */
	"	vec3 rv = rl > 1e-6 ? xT3.xyz / rl + v : vec3(0.0);\n"
	"	vec3 n = dot(rv, rv) > 1e-6 ? normalize(rv) : v;\n"
	"	vec3 n0 = n;\n"
	/* (the diffuse light's visibility ratio. A PRT-ambient part: the occlusion itself. A linear or quadratic part: the
	probe's luminance through the vertex's transfer over the same probe's unshadowed light at the vertex normal -
	(c0 L0 + c_linear . L_linear) / light(n0). A STAND-IN where the data is short: the linear transfer is carried along
	the vertex normal only (its part across the normal dropped) and a quadratic stream's second band not at all; the
	unshadowed light is this program's own diffuse light at the vertex normal, so the product at an unbumped pixel is the
	transfer's light itself. h2u[52].z 0: such a part's ratio 1. With no probe: 1) */
	"	if (has_ao && h2u[52].y > 0.5)\n"
	"	{\n"
	"		if (!directional) vis = vec2(ao_v);\n"
	"		else if (h2u[52].z > 0.5 && xVertexExtra.y < 0.9 && h2u[51].w > 0.5)\n"
	"		{\n"
	"			vec3 lw = vec3(0.2126, 0.7152, 0.0722);\n"
	"			float along = (xVertexExtra.y - 0.10) / 0.5 - 0.55;\n"
	"			float l0 = dot(h2u[47].rgb, lw);\n"
	"			float ln = n0.x * dot(h2u[50].rgb, lw) + n0.y * dot(h2u[48].rgb, lw) - n0.z * dot(h2u[49].rgb, lw);\n"
	"			float open = max(dot(sh_light(n0), lw), 0.02 * l0 + 1e-6);\n"
	"			vis = vec2(clamp(max(ao_v * 0.2820948 * l0 - along * ln, 0.0) / open, 0.0, 4.0));\n"
	"		}\n"
	"	}\n"
	"	vec2 uv = xT0.xy / h2u[5].xy;\n"
	"	vec4 bt = texture(tex4, xf(0, uv));\n"
	"	if (h2u[1].w > 0.5 && bt.a < 0.5) discard;\n"
	"	vec4 dt = has(1) > 0.5 ? texture(tex5, xf(1, uv)) : vec4(1.0);\n"
	"	vec4 d2 = has(2) > 0.5 ? texture(tex6, xf(2, uv)) : vec4(1.0);\n"
	"	vec3 detail = (has(1) > 0.5 ? lin(dt.rgb, 1) : vec3(has(1) > 0.1 ? 1.0 / h2u[2].w : 1.0)) * (has(2) > 0.5 ? lin(d2.rgb, 2) * h2u[2].w : vec3(1.0));\n"
	"	vec3 change = vec3(1.0);\n"
	/* (two / four change colours - INFERRED: each change colour map channel blends white
	toward its colour, the products multiplied in: red the primary, green the secondary, blue the tertiary, alpha the
	quaternary) */
	"	if (h2u[31].x > 2.5 && has(6) > 0.5)\n"
	"	{\n"
	"		vec4 cc = texture(tex10, xf(6, uv));\n"
	/* (the change colour map's R, G, B read through the 360's curve -
	a mask code of 128 weights its colour by 0.251, not 0.5 -, its alpha straight. The upload does not apply it (h3t4_bind:
	the map's GL texture holds the codes as stored; only an sRGB-curve map is an sRGB texture, and lin() then leaves it).
	h2u[53].x: HALO_H3_CHANGE_MASK_CURVE, on) */
	"		if (h2u[53].x > 0.5) cc.rgb = lin(cc.rgb, 6);\n"
	"		change = mix(vec3(1.0), h2u[32].rgb, cc.r) * mix(vec3(1.0), h2u[33].rgb, cc.g);\n"
	"		if (h2u[31].x > 3.5) change *= mix(vec3(1.0), h2u[34].rgb, cc.b) * mix(vec3(1.0), h2u[35].rgb, cc.a);\n"
	"	}\n"
	"	vec3 albedo = clamp(lin(bt.rgb, 0) * detail * h2u[2].w * h2u[6].rgb * change, 0.0, 1.0);\n"
	"	float mask = h2u[3].w > 0.5 ? clamp(bt.a * dt.a * d2.a * h2u[4].w, 0.0, 1.0) : 1.0;\n"
	/* (the bump map and the detail bump: slopes added, z rebuilt from the bump's, in a frame from the screen derivatives) */
	"	if (has(3) > 0.5 && h2u[30].z > 0.0)\n"
	"	{\n"
	"		vec3 dp1 = dFdx(place), dp2 = dFdy(place);\n"
	"		vec2 buv = xf(3, uv);\n"
	"		vec2 e1 = dFdx(buv), e2 = dFdy(buv);\n"
	"		vec3 p2 = cross(dp2, n), p1 = cross(n, dp1);\n"
	"		vec3 t = p2 * e1.x + p1 * e2.x, b = p2 * e1.y + p1 * e2.y;\n"
	"		float scale = inversesqrt(max(max(dot(t, t), dot(b, b)), 1e-20));\n"
	"		vec2 s = texture(tex7, buv).rg * 2.0 - 1.0;\n"
	"		float bz = sqrt(max(1.0 - dot(s, s), 0.0));\n"
	"		if (has(4) > 0.5) s += texture(tex8, xf(4, uv)).rg * 2.0 - 1.0;\n"
	"		s *= h2u[30].z;\n"
	"		n = normalize(t * scale * s.x + b * scale * s.y * h2u[30].w + n * max(bz, 0.05));\n"
	"	}\n"
	"	vec3 diffuse_light = light(n);\n"
	/* (the area and environment specular: the share of the light the level's own draws of the material add -
	h3_level.c material_env_share, the record's add: its environment and area specular folded as light, by the
	specular mask where the template takes it from the diffuse - the same material looks the same on the level and
	on an instance) */
	"	vec3 added = h2u[16].rgb * h2u[30].y * (h2u[16].w > 0.5 ? mask : 1.0);\n"
	"	vec3 colour = (albedo + added) * diffuse_light;\n"
	/* (the analytical specular: the dominant light - its direction the fit's first light's; its colour the
	probe's dominant intensity (x the exposure, h3_object_light.c), where known and h2u[38].y; else the fit's share
	(ambient + front)^2 - ambient^2 as before) */
	"	vec3 l = -h2u[8].xyz;\n"
	"	vec3 a = h2u[7].rgb, c = h2u[9].rgb;\n"
	"	vec3 fitted = max((a + c) * (a + c) - a * a, vec3(0.0));\n"
	"	vec3 dominant = h2u[39].w > 0.5 && h2u[38].y > 0.5 ? h2u[39].rgb : fitted;\n"
	"	float nv = max(dot(n, v), 0.0), nl = max(dot(n, l), 0.0);\n"
	"	int model = int(h2u[6].w + 0.5);\n"
	"	vec3 specular = vec3(0.0);\n"
	"	float steep = h2u[13].z >= 0.0 ? h2u[13].z : 5.0;\n"
	"	float edge = pow(1.0 - nv, steep);\n"
	"	vec3 h = normalize(v + l);\n"
	"	float nh = max(dot(n, h), 0.001), vh = max(dot(v, h), 0.001);\n"
	/* (the game's analytic lobe, measured 12-14 - live on every object:
	F0 = (1 - albedo_blend) fresnel_color + albedo_blend albedo, the full dielectric Fresnel at v.h with eta from F0, Beckmann
	exp(-tan^2/m^2) / (m^2 cos^4) with m = max(roughness, 0.05), G = min(1, 2 n.h min(n.v, n.l) / v.h), all / (pi n.v), capped
	at 1 (the game's 1 + a per-vertex PRT value this path does not have), then x the dominant colour, the specular tint, the
	analytical contribution (and below the coefficient and the mask). h2u[38].y 2 (HALO_H3_OBJ8_RL7A, on); 1 the older lobe) */
	"	if (model == 1 && h2u[38].y > 1.5)\n"
	"	{\n"
	"		vec3 f0 = clamp(mix(h2u[15].rgb, albedo, h2u[13].y), vec3(0.0), vec3(0.999));\n"
	"		vec3 sf = sqrt(f0), eta = (1.0 + sf) / max(1.0 - sf, vec3(0.001));\n"
	"		vec3 gg = sqrt(max(eta * eta - 1.0 + vh * vh, vec3(0.0)));\n"
	"		vec3 fa = (gg - vh) / max(gg + vh, vec3(1e-4)), fb = (vh * (gg + vh) - 1.0) / max(vh * (gg - vh) + 1.0, vec3(1e-4));\n"
	"		vec3 fresnel = 0.5 * fa * fa * (1.0 + fb * fb);\n"
	"		float m = max(h2u[12].y, 0.05), m2 = m * m, c2 = nh * nh;\n"
	"		float d = exp((c2 - 1.0) / (m2 * c2)) / (m2 * c2 * c2);\n"
	"		float nvr = dot(n, v), nlr = dot(n, l);\n"
	"		float g = min(1.0, 2.0 * nh * min(max(nvr, 0.0), max(nlr, 0.0)) / vh);\n"
	/* (the cap. h2u[54].z 1: on the lobe alone, before the dominant light's colour - the sun's glint stays a small bright
	point, as on the battle rifle's bolt. 2, a test: on the lobe x the colour, in the probe's light units (h2u[1].z: one
	such unit in the frame's)) */
	"		vec3 lobe = nlr > 0.0 && nvr > 0.0 ? fresnel * d * g / (3.14159 * nvr) : vec3(0.0);\n"
	"		vec3 lit = h2u[54].z > 1.5 ? min(lobe * dominant, vec3(highlight_cap(n) * h2u[1].z)) : min(lobe, vec3(highlight_cap(n))) * dominant;\n"
	"		specular = lit * h2u[14].rgb * h2u[12].z;\n"
	"	}\n"
	"	else if (model == 1)\n"
	"	{\n"
	"		vec3 f0 = mix(h2u[14].rgb, albedo, h2u[13].y);\n"
	"		vec3 fresnel = f0 + (h2u[15].rgb - f0) * pow(1.0 - vh, 5.0);\n"
	"		float m = clamp(h2u[12].y, 0.03, 1.0), m2 = m * m, c2 = nh * nh;\n"
	"		float d = exp((c2 - 1.0) / (m2 * c2)) / (3.14159 * m2 * c2 * c2);\n"
	"		float g = min(1.0, min(2.0 * nh * max(nv, 0.05) / vh, 2.0 * nh * nl / vh));\n"
	"		float lobe = nl > 0.0 ? min(d * g / (4.0 * max(nv, 0.05)), 50.0) : 0.0;\n"
	"		specular = fresnel * h2u[12].z * dominant * lobe;\n"
	"	}\n"
	/* (MEASURED shares: two-lobe phong's dominant-light lobes are
	driven by the surface's own light - the same light the reflection and the diffuse take (here diffuse_light, the
	probe's light at the pixel: this path's stand-in for the game's per-vertex light) - not by a full-strength dominant
	light: at con-s90 they are about a tenth of the panel's light. The lobe shape (two powers, normal -> glancing tint)
	is INFERRED from the parameter names, the second lobe's 0.5 share not separated. HALO_H3_OBJ8_PHONG_DOMINANT=1: the
	probe's dominant intensity, as before (h2u[38].y's fraction 0.25); =2: the older fitted share (0.5)) */
	"	else if (model == 2)\n"
	"	{\n"
	"		vec3 tint = mix(h2u[17].rgb, h2u[18].rgb, edge);\n"
	"		float power = max(mix(h2u[13].w, h2u[14].w, edge), 1.0);\n"
	"		float lobe = nl > 0.0 ? min(pow(nh, power) * nl, highlight_cap(n)) : 0.0;\n"
	"		float pf = fract(h2u[38].y);\n"
	"		vec3 phong_light = pf > 0.4 ? fitted : pf > 0.1 ? dominant : diffuse_light;\n"
	/* (an object lit by its own probe - the cube path - takes the probe's dominant light for the highlight: on a Wraith's
	hull the highlight is a third or more of the mean light and all of its bright glint. h2u[52].w 1; 2: the surface's
	own light there too) */
	"		if (h2u[31].y > 0.5 && h2u[53].y > 0.5 && h2u[51].w > 0.5 && h2u[39].w > 0.5 && h2u[52].w > 0.5 && h2u[52].w < 1.5) phong_light = h2u[39].rgb;\n"
	/* (one specular colour = (1 - b) x the normal->glancing tint + b x albedo,
	b = albedo_specular_tint_blend - on the highlight, the area term and the reflection alike; h2u[55].y 1, else the earlier
	tint x mix(1, albedo, b): HALO_H3_OBJ8_RL15=0) */
	"		vec3 sc = h2u[55].y > 0.5 ? mix(tint, albedo, h2u[13].y) : mix(tint, tint * albedo, h2u[13].y);\n"
	"		specular = sc * h2u[12].z * phong_light * lobe;\n"
	"	}\n"
"	specular *= h2u[12].x * mask * h2u[30].x;\n"
	/* (a sandbox object's area and environment specular per pixel - its reflectance at this view (two-lobe phong:
	normal to glancing tint by the edge; cook-torrance: specular tint to fresnel colour, Schlick) x specular coefficient x
	(area + environment x env tint), the environment's light taken as the light on the surface (INFERRED, as the level
	folds it; Q-R8-2) - not the level's mean over the views: the Wraith's violet is its glancing tint) */
	/* (with the level's cube (h2u[53].y): F0 = (1 - albedo_blend) fresnel_color
	+ albedo_blend albedo (two-lobe phong: the normal-to-glancing tint); area specular = F0 x the probe's light
	along the reflection (a STAND-IN for the disc's two area tables, INFERRED); env = cube(R) x env_tint x env contribution
	x mask x specular coefficient x max(area x AO x specular tint, 0.001) - so an object in shade reflects a darker cube; the
	area term added as AO x mask x coefficient x tint x area contribution x area; AO h2u[54].y (no PRT here: 1, open).
	Before: the per-view share bounded at 0.08 and the probe's light at the reflection as the environment) */
	"	if (h2u[31].y > 0.5 && h2u[53].y > 0.5 && h2u[51].w > 0.5)\n"
	"	{\n"
	"		vec3 tm = mix(h2u[17].rgb, h2u[18].rgb, edge);\n"
	"		vec3 f0 = model == 2 ? (h2u[55].y > 0.5 ? mix(tm, albedo, h2u[13].y) : mix(tm, tm * albedo, h2u[13].y)) : mix(h2u[15].rgb, albedo, h2u[13].y);\n"
	"		vec3 rd = reflect(-v, n);\n"
	/* (the probe's linear terms as the area tables take them: h2u[55].z 1 the whole probe's, 0 less its dominant light -
	which of the two the game means is INFERRED. h2u[54].w: 1 area = F0 x the probe's light along R; 2 the tables' form
	with every entry 1; 3 the disc's two tables) */
	"		vec3 dl = h2u[55].z > 0.5 ? vec3(0.0) : 0.4886025 * h2u[39].rgb;\n"
	"		vec3 Lx = h2u[50].rgb + h2u[51].x * dl, Ly = h2u[48].rgb + h2u[51].y * dl, Lz = -h2u[49].rgb + h2u[51].z * dl;\n"
	"		float ww = 0.35 + 0.65 * max(dot(rd, h2u[51].xyz), 0.0);\n"
	"		vec3 S = max(h2u[47].rgb - ww * (n.x * Lx + n.y * Ly + n.z * Lz), vec3(0.0));\n"
	"		vec3 area = h2u[54].w > 1.5 ? f0 * S : h2u[54].w > 0.5 ? f0 * sh_light(rd) : vec3(0.0);\n"
	/* (cook_torrance, the disc's two tables - tex13 the first, tex14 the second - looked up across by the sine of the
	angle between the view and the normal + 1/64 and down by the roughness, at least 0.05: S = T.x L0 + w (T.y x the
	linear term along n + T.z x along the view's tangent), w = 0.35 + 0.65 max(0, R . dominant);
	area = F0 S(first) + (1 - F0) 0.01 S(second). The linear part's form is INFERRED) */
	"		if (h2u[54].w > 2.5 && (model != 2 || h2u[52].w < 0.5))\n"
	"		{\n"
	"			float sv = sqrt(max(1.0 - nv * nv, 0.0));\n"
	"			vec2 tuv = vec2(sv + 1.0 / 64.0, max(h2u[12].y, 0.05));\n"
	"			vec3 Tc = table13_at(tuv), Td = table14_at(tuv);\n"
	"			vec3 tg = v - n * dot(n, v); tg = dot(tg, tg) > 1e-8 ? normalize(tg) : vec3(0.0);\n"
	"			vec3 ln = -(n.x * Lx + n.y * Ly + n.z * Lz), lt = -(tg.x * Lx + tg.y * Ly + tg.z * Lz);\n"
	"			vec3 Sc = max(Tc.x * h2u[47].rgb + ww * (Tc.y * ln + Tc.z * lt), vec3(0.0));\n"
	"			vec3 Sd = max(Td.x * h2u[47].rgb + ww * (Td.y * ln + Td.z * lt), vec3(0.0));\n"
	"			area = f0 * Sc + (1.0 - f0) * 0.01 * Sd;\n"
	"		}\n"
	/* (two-lobe: no table. Its area light is one grey number from the probe's red channel along the mirror direction,
	A = 0.443 x (L0 + 0.89 x the linear term along R), the same at every view angle; the colour comes from the tints
	alone. Both its area term and its cube reflection are x A. h2u[52].w 0: the tables, as cook_torrance) */
	"		if (model == 2 && h2u[52].w > 0.5)\n"
	"			area = f0 * 0.443 * max(h2u[47].r - 0.89 * (rd.x * h2u[50].r + rd.y * h2u[48].r - rd.z * h2u[49].r), 0.0);\n"
	"		float ao = h2u[54].y * vao;\n"
	"		vec3 st = model == 2 ? vec3(1.0) : h2u[14].rgb;\n"
	"		vec3 env = cube_at(rd, h2u[54].x) * h2u[37].rgb * h2u[13].x * mask * h2u[12].x * max(area * ao * st, vec3(0.001)) * h2u[30].y;\n"
	"		shown_env = env;\n"
	"		shown_area = ao * mask * h2u[12].x * st * h2u[12].w * max(area, vec3(0.0)) * h2u[30].y;\n"
	"		colour = albedo * diffuse_light + env + shown_area;\n"
	"		specular *= ao;\n"
	"	}\n"
	"	else if (h2u[31].y > 0.5)\n"
	"	{\n"
	"		vec3 refl = vec3(0.0);\n"
	"		if (model == 2) refl = mix(mix(h2u[17].rgb, h2u[18].rgb, edge), mix(h2u[17].rgb, h2u[18].rgb, edge) * albedo, h2u[13].y);\n"
	"		else if (model == 1) { vec3 f1 = mix(h2u[14].rgb, albedo, h2u[13].y); refl = f1 + (h2u[15].rgb - f1) * pow(1.0 - nv, 5.0); }\n"
	"		vec3 add2 = h2u[12].x * refl * (h2u[12].w + h2u[13].x * h2u[37].rgb) * h2u[30].y * (h2u[16].w > 0.5 ? mask : 1.0);\n"
	/* (bounded - the term's luminance no more than h2u[38].x (HALO_H3_OBJ8_ENV_BOUND), its hue kept: Halo 3's
	area and environment terms are x the vertex's occlusion, which this path does not have; INFERRED) */
	"		float al = dot(add2, vec3(0.2126, 0.7152, 0.0722));\n"
	"		if (h2u[38].x > 0.0 && al > h2u[38].x) add2 *= h2u[38].x / al;\n"
	"		colour = (albedo + add2) * diffuse_light;\n"
	/* (INFERRED: with the object's own probe known (h2u[51].w) and h2u[38].z > 2.5 (HALO_H3_OBJ8_ENV_REFLECT):
	the reflection as light of its own - the area term lit by the probe at the normal, the environment term by the probe at
	the reflection (a blurred stand-in for Halo 3's dynamic environment map: the first-person rifle's worn edges show the
	desert's light), x the reflectance and the mask, added, not bounded) */
	"		if (h2u[51].w > 0.5 && h2u[38].z > 2.5)\n"
	"		{\n"
	"			vec3 rd = reflect(-v, n);\n"
	"			vec3 reflected = h2u[12].x * refl * (h2u[12].w * diffuse_light + h2u[13].x * h2u[37].rgb * sh_light(rd)) * h2u[30].y * (h2u[16].w > 0.5 ? mask : 1.0);\n"
	"			colour = albedo * diffuse_light + reflected;\n"
	"		}\n"
	"	}\n"
	"	if (!(h2u[31].y > 0.5 && h2u[53].y > 0.5 && h2u[51].w > 0.5)) specular *= vao;\n"
	"	colour += specular;\n"
	/* (self-illumination: 1 simple - map x colour x intensity; (INFERRED, no confirmed rule for these): 5 illum
	detail - x its detail map through its curve x the detail multiplier, as an albedo detail; 7 times diffuse - x the
	albedo) */
	"	if (h2u[15].w > 0.5 && has(5) > 0.5)\n"
	"	{\n"
	"		vec3 illum = lin(texture(tex9, xf(5, uv)).rgb, 5) * h2u[19].rgb;\n"
	"		if (h2u[15].w > 4.5 && h2u[15].w < 5.5 && has(7) > 0.5) illum *= lin(texture(tex11, xf(7, uv)).rgb, 7) * h2u[2].w;\n"
	"		if (h2u[15].w > 6.5) illum *= albedo;\n"
	"		colour += illum;\n"
	"	}\n"
	"	float dbg = h2u[1].x;\n"
	"	if (dbg > 0.5)\n"
	"	{\n"
	"		vec3 o = dbg < 1.5 ? n0 * 0.5 + 0.5 : dbg < 2.5 ? n * 0.5 + 0.5 : dbg < 3.5 ? albedo : dbg < 4.5 ? diffuse_light * 0.25 :\n"
	"			dbg < 5.5 ? specular : dbg < 6.5 ? vec3(mask) : dbg < 7.5 ? ray * 0.5 + 0.5 :\n"
	/* (8 the base map as fetched, 9 the detail, 10 the bump, 11 the base map's coordinates (fract), 12 base alpha) */
	"			dbg < 8.5 ? bt.rgb * bt.rgb : dbg < 9.5 ? dt.rgb * dt.rgb : dbg < 10.5 ? texture(tex7, xf(3, uv)).rgb * texture(tex7, xf(3, uv)).rgb :\n"
	"			dbg < 11.5 ? vec3(fract(xf(0, uv)), 0.0) * vec3(fract(xf(0, uv)), 0.0) : dbg < 12.5 ? vec3(bt.a * bt.a) : dbg < 13.5 ? cube_at(reflect(-v, n), 0.0) * 0.25 :\n"
	/* (14 the vertex occlusion - red where the mesh has none; 15 the area term, 16 the reflection, 17 the visibility
	ratio / 2, 18 the diffuse term) */
	"			dbg < 14.5 ? (has_ao ? vec3(ao_v) * (directional ? vec3(0.4, 0.5, 0.6) : vec3(0.5)) : vec3(1.0, 0.0, 0.0)) :\n"
	"			dbg < 15.5 ? shown_area : dbg < 16.5 ? shown_env : dbg < 17.5 ? vec3(vis * 0.5, 0.0) : albedo * diffuse_light;\n"
	"		fragment_color = vec4(sqrt(max(o, vec3(0.0))), 1.0);\n"
	"		return;\n"
	"	}\n"
	/* (the fog as the model final combiner blends it, in the frame's units, so both model
	paths agree - h2u[38].z 1: the model shader's (rasterizer_xbox_models.c: out = (1 - v0.a) r0 c0.a + v0.a c0 + c1[5] -
	v0.a c0[5], the per-object atmospheric density and colour and the vertex's planar fog), its constants given at the
	quarter of a scaled draw (HALO3_HOOK_MODEL_FOG) and taken back x h2u[38].w; 2: the true atmospheric fog's (the fog
	register: (1 - f) r0 + f fog, f the vertex's fog through the table mode - d3d8_gl.c's fog_parameters.w = 1 + it) */
	"	vec3 shown = sqrt(max(colour, vec3(0.0)));\n"
	"	float fk = mod(h2u[38].z, 3.0), s = h2u[38].w;\n"
	"	if (fk > 0.5 && fk < 1.5)\n"
	"	{\n"
	"		float pa = clamp(xD0.a, 0.0, 1.0);\n"
	"		shown = (1.0 - pa) * shown * ps_final_c0.a + s * (pa * ps_final_c0.rgb + ps_c1[5].rgb - pa * ps_c0[5].rgb);\n"
	"	}\n"
	"	else if (fk > 1.5)\n"
	"	{\n"
	"		float fm = fog_parameters.w, ff = 0.0;\n"
	"		if (fm > 0.5) ff = fm < 1.5 ? xFog : fm < 2.5 ? exp(-fog_parameters.z * xFog) : fm < 3.5 ? exp(-(fog_parameters.z * xFog) * (fog_parameters.z * xFog)) :\n"
	"			(fog_parameters.y - xFog) / max(fog_parameters.y - fog_parameters.x, 1.0e-6);\n"
	"		ff = clamp(ff, 0.0, 1.0);\n"
	"		shown = (1.0 - ff) * shown + ff * fog_color.rgb;\n"
	"	}\n"
	"	fragment_color = vec4(shown, 1.0);\n"
	"}\n";

/* (h3_object_light.c: the view's rays for a camera and frustum; a render_lighting's ambient, first distant light's
travel and colour, second's) */
/* (the device's: its shader check, and a renderer that compiles them before a level is made) the material passes'
fragment programs - 0 the level's texture pass, 1 its lightmap pass's relief, 2 an object material, 3 a sky layer's
maps (h3_sky_maps.inc); NULL past them */
H3_ALIGN static char const *h3sm_pass_source(void);
char const *h3_material_pass_source(int index)
{
	return index == 0 ? h3t4_texture_source : index == 1 ? h3t4_lightmap_source : index == 2 ? h3o8_source : index == 3 ? h3sm_pass_source() : NULL;
}

void h3_obj8_view(void const *camera, void const *frustum, float rays[3][3], float origin[3]);
void h3_obj8_lighting(void const *lighting, float out[5][3]);

H3_ALIGN static float h3o8_setting_of(char const *value, float fallback)
{
	return value && *value ? (float)atof(value) : fallback;
}

/* (a setting's text is read from the environment once, and again when the
settings change, by the line that asks: HALO_ENV_TICK. The name is a string
literal) */
#define h3o8_setting(name, fallback) h3o8_setting_of(HALO_ENV_TICK("" name), (fallback))

/* (HALO3_HOOK_OBJ8_BEGIN, the model draw's textures set, before it draws) its program set and its record's textures
bound, when h3_obj8_wanted said so and the draw is opaque. lighting: the object's render_lighting (ambient, two
distant lights) */
void h3_obj8_begin(void const *shader, int environment, void const *lighting_data, void const *camera, void const *frustum,
	int alpha_tested, int blended, int true_fog)
{
	struct h3t4_record const *r;
	struct h3o8_material const *m;
	float (*u)[4] = h3o8_uniforms;
	float rays[3][3], lights[5][3], origin[3], points[2][12], dominant_direction[3], dominant[3];
	int i, unit;
	static float gains[4] = { -1.0f, 0.0f, 0.0f, 0.0f }, debug, flip;
	static float multiplier, env_bound, dominant_on, fog_on, env_reflect;

	void const *colours = h3o8_colours_set ? h3o8_colours : NULL;

	boolean planar = h3o8_planar;

	h3o8_colours = NULL;
	h3o8_colours_set = FALSE;
	h3o8_on_now = FALSE;
	h3o8_drew = FALSE;
	h3o8_planar = FALSE;
	if (blended || planar || !lighting_data || !h3_obj8_wanted(shader, environment) || !(r = h3o8_record_of(shader, environment)))
	{
		/* (HALO_H3_OBJ8_COLOUR_LOG=1: why a model shader's draw is not drawn here, the first few hundred) */
		static int log = -1, said;

		if (log < 0)
			log = getenv("HALO_H3_OBJ8_COLOUR_LOG") != NULL;
		if (log && said < 300 && !environment && shader && h3_model_obj8_is_active() && colours)
		{
			unsigned char const *p = shader;

			said++;
			platform_log("h3 obj8: a model shader's draw not drawn here: blended %d planar %d lighting %d magic %d generation %d record %ld of %ld",
				blended, (int)planar, lighting_data != NULL, read32(p + H3O8_SOSO_OFFSET) == H3O8_MAGIC,
				read32(p + H3O8_SOSO_OFFSET + 8) == h3t4.generation, (long)read32(p + H3O8_SOSO_OFFSET + 4), (long)h3t4.record_count);
		}
		return;
	}
	m = &h3o8_materials[r - h3t4.records];
	/* (a hidden record - every pixel discarded) */
	if (r->hidden)
	{
		memset(h3o8_uniforms, 0, sizeof(h3o8_uniforms));
		h3o8_uniforms[0][0] = -1.0f;
		halo_custom_fragment_extra(-1, 0, 0);
		if (halo_custom_vertex_extra)
			halo_custom_vertex_extra(1);
		halo_custom_fragment_program(h3o8_source, &h3o8_uniforms[0][0], H3O8_UNIFORMS - 1);
		h3t4.in_record_draw = TRUE;
		h3o8_on_now = TRUE;
		return;
	}
	if (gains[0] < 0.0f)
	{
		gains[0] = h3o8_setting("HALO_H3_OBJ8_SPECULAR", 1.0f);
		gains[1] = h3o8_setting("HALO_H3_OBJ8_ENV", 1.0f);
		gains[2] = h3o8_setting("HALO_H3_OBJ8_BUMP", 1.0f);
		gains[3] = h3o8_setting("HALO_H3_OBJ8_BUMP_GREEN", 1.0f);
		debug = h3o8_setting("HALO_H3_OBJ8_DEBUG", 0.0f);
		flip = h3o8_setting("HALO_H3_OBJ8_FLIP", 0.0f);
		multiplier = env_float("HALO_H3_DETAIL_MULTIPLIER", 4.59479f);
		/* (the bound on a sandbox object's per-view area/environment term, linear luminance - 0 none; the dominant
		light from the probe, 0: the fit's share as before) */
		env_bound = h3o8_setting("HALO_H3_OBJ8_ENV_BOUND", H3O8_ENV_BOUND_DEFAULT);
		dominant_on = h3o8_setting("HALO_H3_OBJ8_DOMINANT", 1.0f);
		/* (the analytic lobe, h2u[38].y 2) */
		if (dominant_on > 0.5f && h3o8_setting("HALO_H3_OBJ8_RL7A", 1.0f) > 0.5f)
			dominant_on = 2.0f;
		/* (two-lobe phong lit by the dominant intensity too - the older way - as a fraction: every reader of h2u[38].y
		tests > 0.5 or > 1.5) */
		if (dominant_on > 0.5f && h3o8_setting("HALO_H3_OBJ8_PHONG_DOMINANT", 0.0f) > 1.5f)
			dominant_on += 0.5f;
		else if (dominant_on > 0.5f && h3o8_setting("HALO_H3_OBJ8_PHONG_DOMINANT", 0.0f) > 0.5f)
			dominant_on += 0.25f;
		fog_on = h3o8_setting("HALO_H3_OBJ8_FOG", 1.0f);
		env_reflect = h3o8_setting("HALO_H3_OBJ8_ENV_REFLECT", H3O8_ENV_REFLECT_DEFAULT);
	}
	memset(h3o8_uniforms, 0, sizeof(h3o8_uniforms));
	halo_custom_fragment_extra(-1, 0, 0);
	/* (the slots: a missing detail as the default detail would be, as the level's texture pass; any other map missing -
	the base - not drawn here) */
	for (i = 0, unit = 0; i < H3O8_SLOTS; i++, unit++)
	{
		if (r->texture[i] == NONE)
			continue;
		if (!h3t4_bind(unit, r->texture[i], r->sampler[i]))
		{
			if (i >= 1 && i <= 2)
			{
				u[27 + i / 4][i % 4] = 0.25f;
				continue;
			}
			if (i >= 3)
				continue;
			halo_custom_fragment_extra(-1, 0, 0);
			return;
		}
		u[27 + i / 4][i % 4] = 1.0f;
		u[25 + i / 4][i % 4] = h3t4_curve(r->texture[i]);
		memcpy(u[i == 6 ? 35 : i == 7 ? 45 : 19 + i], r->transform[i], sizeof(u[19 + i]));
	}
	h3_obj8_view(camera, frustum, rays, origin);
	h3_obj8_lighting(lighting_data, lights);
	u[0][0] = debug;
	u[0][1] = flip;
	u[0][2] = h3_obj8_light_scale();
	u[0][3] = alpha_tested ? 1.0f : 0.0f;
	for (i = 0; i < 3; i++)
	{
		u[1][i] = rays[0][i];
		u[2][i] = rays[1][i];
		u[3][i] = rays[2][i];
	}
	u[1][3] = multiplier;
	u[2][3] = r->mask_from_diffuse ? 1.0f : 0.0f;
	u[3][3] = r->albedo_alpha;
	u[4][0] = r->base_scale[0];
	u[4][1] = r->base_scale[1];
	for (i = 0; i < 3; i++)
	{
		u[5][i] = r->tint[i];
		u[6][i] = lights[0][i];
		u[7][i] = lights[1][i];
		u[8][i] = lights[2][i];
		u[9][i] = lights[3][i];
		u[10][i] = lights[4][i];
		u[13][i] = m->specular_tint[i];
		u[14][i] = m->fresnel_colour[i];
		u[16][i] = m->normal_tint[i];
		u[17][i] = m->glancing_tint[i];
		u[18][i] = m->illum_colour[i];
	}
	u[5][3] = (float)m->model;
	u[6][3] = (float)m->environment;
	u[11][0] = m->specular;
	u[11][1] = m->roughness;
	u[11][2] = m->analytical;
	u[11][3] = m->area;
	u[12][0] = m->environment_share;
	u[12][1] = m->albedo_blend;
	u[12][2] = m->steepness;
	u[12][3] = m->normal_power;
	u[13][3] = m->glancing_power;
	/* (the record's environment and area share, as the level's texture pass adds it) */
	for (i = 0; i < 3; i++)
		u[15][i] = r->add * r->add_colour[i];
	u[15][3] = r->add_by_alpha ? 1.0f : 0.0f;
	u[14][3] = (float)m->illumination;
	u[29][0] = gains[0];
	u[29][1] = gains[1];
	u[29][2] = gains[2];
	u[29][3] = gains[3];
	/* (the change colours - the object's own as this engine's model draw has them (A..D), or, a character's - its
	actor gives C and D, A and B white (h3_characters.c) - C and D; the material's own where the object has none) */
	u[30][0] = (float)r->albedo;
	/* (HALO_H3_OBJ8_VIEW_SHARE_PROPS=1 - a level material drawn as an object (a scenery prop, an instance placed as
	one) takes the per-view term too, its bound with it) */
	{
		static int props = -1;

		if (props < 0)
			props = getenv("HALO_H3_OBJ8_VIEW_SHARE_PROPS") ? atoi(getenv("HALO_H3_OBJ8_VIEW_SHARE_PROPS")) : H3O8_VIEW_SHARE_PROPS_DEFAULT;
		u[30][1] = (r->object_tag_plus_one || (props && !environment)) && h3_obj8_on("HALO_H3_OBJ8_VIEW_SHARE") ? 1.0f : 0.0f;
	}
	for (i = 0; i < 3; i++)
		u[36][i] = m->env_tint[i];
	/* (the caller says which colours the object has - h3_obj8_colour_mode: 0 none, the material's own; 1 A..D;
	2 an AI's C and D - instead of comparing the values to white: an all-white object is drawn white) */
	if (r->albedo == 3 || r->albedo == 4)
	{
		float const (*c)[3] = (float const (*)[3])colours;
		int mode = c ? h3_obj8_colour_mode(colours) : 0, first = mode == 2 ? 2 : 0, k;
		static int mask_curve = -1;

		if (mask_curve < 0)
			mask_curve = h3_obj8_on("HALO_H3_CHANGE_MASK_CURVE");
		u[52][0] = mask_curve ? 1.0f : 0.0f;
		if (HALO_ENV_TICK("HALO_H3_OBJ8_LOG") && r->texture[6] != NONE)
		{
			static long logged[64];
			static int logged_count;
			int j;

			for (j = 0; j < logged_count && logged[j] != r->texture[6]; j++)
				;
			if (j == logged_count && logged_count < 64)
			{
				logged[logged_count++] = r->texture[6];
				platform_log("h3 obj8: %s: change colour map %d curve code %d (read %s)", r->name, (int)r->texture[6],
					(int)h3t4.textures[r->texture[6]].curve, h3t4_curve(r->texture[6]) < 0.5f ? "through the 360 curve" : "as fetched");
			}
		}

		float own[4][3], player[4][3];
		int own_count = -1;

		/* (a player's unit - its armour, its first-person arms - takes the player's colours, not the
		material's white: h3_object_light.c h3_obj8_player_colours) */
		if (h3_obj8_player_colours(player))
		{
			c = (float const (*)[3])player;
			mode = 1;
			first = 0;
		}
		u[30][2] = (float)mode;
		/* (HALO_H3_OBJ8_COLOUR_LOG=1: a change colour draw's mode and colours, the first few hundred) */
		{
			static int log = -1, said;

			if (log < 0)
				log = getenv("HALO_H3_OBJ8_COLOUR_LOG") != NULL;
			if (log && said < 300 && c && strncmp(r->name, "efp_", 4))
			{
				said++;
				platform_log("h3 obj8: %s drawn: colour mode %d, A %.2f %.2f %.2f B %.2f %.2f %.2f C %.2f %.2f %.2f D %.2f %.2f %.2f", r->name, mode,
					c[0][0], c[0][1], c[0][2], c[1][0], c[1][1], c[1][2], c[2][0], c[2][1], c[2][2], c[3][0], c[3][1], c[3][2]);
			}
		}
		/* (render11, M3: a level object with no engine change colours - a prop - takes its own, black past its count) */
		if (!mode && h3_obj8_on("HALO_H3_OBJ8_PROP_COLOURS") && h3_obj8_on("HALO_H3_OBJ8_PER_OBJECT") && h3_obj8_model_definition() != NONE)
		{
			float upper[4][3];

			own_count = h3o8_props_find((unsigned long)h3_obj8_model_definition(), own, upper, r->name);
			/* (each object its own point between its entry's bounds, on the line in
			hue / saturation / value (hue the short way), one fraction t for the object, truncated to 8 bits; t from the
			object's index - INFERRED: the original takes it from the object's random seed. HALO_H3_PROP_COLOUR_POINT=0:
			the lower bound, as before) */
			if (own_count > 0 && h3_obj8_on("HALO_H3_PROP_COLOUR_POINT"))
			{
				long object = h3_obj8_model_object();
				unsigned long hash = (unsigned long)(object & 0xFFFF) * 2654435761UL;
				float t = (float)((hash >> 8) & 0xFFFF) / 65535.0f;
				int j;

				for (j = 0; j < own_count && j < 4; j++)
					h3o8_hsv_point(own[j], upper[j], t, own[j]);
			}
		}
		for (i = 0; i < 4; i++)
			for (k = 0; k < 3; k++)
				u[31 + i][k] = mode && first + i < 4 ? c[first + i][k] : own_count < 0 || r->change_from_material[i] ? r->change_default[i][k] :
					i < own_count ? own[i][k] : h3_obj8_on("HALO_H3_OBJ8_MISSING_BLACK") ? 0.0f : 1.0f;
	}
	/* (the draw's point lights, their places from the camera - the program's place is the pixel's from the
	camera - in the fitted light's units: the model lighting programs add them to the vertex colour as they are) */
	h3_obj8_point_lights_get(points);
	{
		int count = 0, k;

		for (i = 0; i < 2; i++)
		{
			if (!(points[i][8] > 0.0f || points[i][9] > 0.0f || points[i][10] > 0.0f) || !(points[i][3] > 0.0f))
				continue;
			for (k = 0; k < 3; k++)
			{
				u[39 + 3 * count][k] = points[i][k] - origin[k];
				u[40 + 3 * count][k] = points[i][4 + k];
				u[41 + 3 * count][k] = points[i][8 + k];
			}
			u[39 + 3 * count][3] = points[i][3];
			u[40 + 3 * count][3] = points[i][7];
			u[41 + 3 * count][3] = points[i][11];
			count++;
		}
		u[30][3] = h3_obj8_on("HALO_H3_OBJ8_POINT_LIGHTS") ? (float)count : 0.0f;
	}
	/* (the probe itself, order 2 - HALO_H3_OBJ8_SH=0: the fit's lights as before) */
	{
		float sh[4][3], sd[3], si[3];
		int c;

		if (h3_obj8_on("HALO_H3_OBJ8_SH") && h3_obj8_probe(sh, sd, si))
		{
			for (c = 0; c < 4; c++)
				for (i = 0; i < 3; i++)
					u[46 + c][i] = sh[c][i];
			for (i = 0; i < 3; i++)
				u[50][i] = sd[i];
			/* (an object's probe over a lightmapped surface: its form, and the ground's light from below) */
			{
				float ground[3];

				if (h3_obj8_probe_bounce(ground))
				{
					u[46][3] = 1.0f;
					for (i = 0; i < 3; i++)
						u[47 + i][3] = ground[i];
				}
			}
			/* (2: first person - its ambient floor kept, h3_first_person_lighting's stand-in) */
			{
				int h3_model_first_person(void);

				/* (the first-person weapon and arms take the player's probe's full SH
				sum - no ambient floor in this per-pixel path; HALO_H3_FP_FULL_SH=0: the floor, as before) */
				static int full = -1;

				if (full < 0)
					full = h3_obj8_on("HALO_H3_FP_FULL_SH");
				u[50][3] = h3_model_first_person() && !full ? 2.0f : 1.0f;
			}
		}
	}
	/* (the dominant light's intensity, the probe's) */
	u[37][0] = u[30][1] > 0.5f ? env_bound : 0.0f;
	u[37][1] = dominant_on;
	/* (the fog kind - 1 the model shader's constants, 2 the true atmospheric fog's register; 0 none - and the
	scale its constants were quartered by) */
	{
		float h3_model_scale_light(void);

		u[37][2] = fog_on ? (true_fog ? 2.0f : 1.0f) : 0.0f;
		/* (+3: the reflection as light of its own - HALO_H3_OBJ8_ENV_REFLECT) */
		if (env_reflect > 0.5f)
			u[37][2] += 3.0f;
		u[37][3] = 1.0f / h3_model_scale_light();
	}
	if (h3_obj8_dominant(dominant_direction, dominant))
	{
		for (i = 0; i < 3; i++)
			u[38][i] = dominant[i];
		u[38][3] = 1.0f;
	}
	/* (the reflection's cube at extra slot 8 (tex12), its mip 4 x env_roughness_scale x roughness: a dynamic-environment
	material's is the level cube chosen for the object; a static-environment material's is its own cube alone - no level
	cube, no second cube - or none, black, where it names none. Both are scaled by the area light in the program.
	HALO_H3_OBJ8_LEVEL_CUBE=0: neither (the folded share), HALO_H3_OBJ8_STATIC_CUBE=0: a static-environment material
	keeps its folded share, HALO_H3_OBJ8_CAP=0: the lobe capped at 1, HALO_H3_OBJ8_AREA=0: no area term with the cube,
	HALO_H3_OBJ8_AO=x: a factor on the occlusion (1)) */
	{
		static int level_cube = -1, cap = -1, area = -1, vertex_ao, vertex_vis, vertex_transfer, static_cube, two_lobe_probe, area_no_cube;
		static float ao = 1.0f, area_mode = 3.0f, whole_probe = 0.0f, cap_mode = 1.0f;
		float centre[3];
		long cube;
		int side;

		if (level_cube < 0)
		{
			level_cube = h3_obj8_on("HALO_H3_OBJ8_LEVEL_CUBE");
			cap = h3_obj8_on("HALO_H3_OBJ8_CAP");
			/* (HALO_H3_OBJ8_CAP_MODE=2: a cook_torrance highlight capped after the dominant light's colour) */
			cap_mode = h3o8_setting("HALO_H3_OBJ8_CAP_MODE", 1.0f) > 1.5f ? 2.0f : 1.0f;
			area = h3_obj8_on("HALO_H3_OBJ8_AREA");
			ao = h3o8_setting("HALO_H3_OBJ8_AO", 1.0f);
			/* (the vertex's occlusion on the specular terms, and the diffuse light's visibility ratio; a linear or
			quadratic part's ratio from its transfer: HALO_H3_OBJ8_VERTEX_TRANSFER=0 leaves that ratio 1) */
			vertex_ao = h3_obj8_on("HALO_H3_OBJ8_VERTEX_AO");
			vertex_vis = h3_obj8_on("HALO_H3_OBJ8_VERTEX_VIS");
			vertex_transfer = h3_obj8_on("HALO_H3_OBJ8_VERTEX_TRANSFER");
			static_cube = h3_obj8_on("HALO_H3_OBJ8_STATIC_CUBE");
			area_no_cube = h3_obj8_on("HALO_H3_OBJ8_AREA_NO_CUBE");
			/* (HALO_H3_OBJ8_TWO_LOBE_PROBE=0: a two-lobe material's area light from the tables, as cook_torrance's, and
			its highlight lit by the surface's own light; 2: the area light from the probe, the highlight as 0) */
			two_lobe_probe = (int)h3o8_setting("HALO_H3_OBJ8_TWO_LOBE_PROBE", 1.0f);
			/* (the area term: 3 the disc's tables (h3_cube.inc), else 1 - HALO_H3_OBJ8_AREA_MODE=1 / 2 to choose) */
			area_mode = h3o8_setting("HALO_H3_OBJ8_AREA_MODE", 3.0f);
			whole_probe = h3o8_setting("HALO_H3_OBJ8_AREA_WHOLE_PROBE", H3O8_AREA_WHOLE_PROBE_DEFAULT);
		}
		u[51][0] = vertex_ao ? 1.0f : 0.0f;
		u[51][1] = vertex_vis ? 1.0f : 0.0f;
		u[51][2] = vertex_transfer ? 1.0f : 0.0f;
		u[51][3] = (float)two_lobe_probe;
		u[53][1] = ao;
		u[53][2] = cap ? cap_mode : 0.0f;
		u[53][3] = area ? area_mode : 0.0f;
		/* (the cap's small term: 0.282 - an open vertex - x the probe's mean L0) */
		u[54][0] = 0.282f * (u[46][0] + u[46][1] + u[46][2]) / 3.0f;
		if (u[54][0] < 0.001f)
			u[54][0] = 0.001f;
		{
			static int rl15 = -1;

			if (rl15 < 0)
				rl15 = h3_obj8_on("HALO_H3_OBJ8_RL15");
			u[54][1] = rl15 ? 1.0f : 0.0f;
		}
		u[54][2] = whole_probe;
		if (level_cube && u[30][1] > 0.5f && m->environment == 1 && static_cube)
		{
			u[52][1] = 1.0f;
			if (m->static_cube != NONE && h3t4_bind(8, m->static_cube, 4))
			{
				u[52][2] = (float)m->static_side;
				u[52][3] = h3t4_curve(m->static_cube);
				u[54][3] = m->static_alpha ? 0.0f : 1.0f;
			}
			u[53][0] = 4.0f * m->env_roughness_scale * m->roughness;
		}
		else if (level_cube && u[30][1] > 0.5f && m->environment == 2 && h3_obj8_model_centre(centre) && h3cube_nearest(centre, &cube, &side) &&
			h3t4_bind(8, cube, 4))
		{
			u[52][1] = 1.0f;
			u[52][2] = (float)side;
			u[52][3] = h3t4_curve(cube);
			u[53][0] = 4.0f * m->env_roughness_scale * m->roughness;
		}
		/* (a material with no environment map, or one whose object has no level cube: the same terms with no reflection -
		its area light still comes from the probe and the tables, whatever the environment option. Before, such a
		material's area light was its share times the diffuse light at the pixel, which is near nothing on a face turned
		from the dominant light: a rifle's rubber stock, lit mostly by its area light on the 360, was near black.
		HALO_H3_OBJ8_AREA_NO_CUBE=0: as before) */
		else if (level_cube && u[30][1] > 0.5f && (m->environment == 0 || m->environment == 2) && area_no_cube)
			u[52][1] = 1.0f;
		/* (the tables: a cook_torrance material's; a two-lobe one binds none unless its area light is switched to them) */
		if (u[53][3] > 2.5f && (m->model != 2 || !two_lobe_probe) && !(u[52][1] > 0.5f && h3cube_tables_bind()))
			u[53][3] = 1.0f;
	}
	if (halo_custom_vertex_extra)
		halo_custom_vertex_extra(1);
	halo_custom_fragment_program(h3o8_source, &h3o8_uniforms[0][0], H3O8_UNIFORMS - 1);
	h3t4.in_record_draw = TRUE;
	h3o8_on_now = TRUE;
}

/* (HALO3_HOOK_OBJ8_END, after the draw) the translated programs again */
void h3_obj8_end(void)
{
	if (!h3o8_on_now)
		return;
	h3o8_on_now = FALSE;
	h3o8_drew = TRUE;
	h3t4.in_record_draw = FALSE;
	halo_custom_fragment_program(NULL, NULL, 0);
	halo_custom_fragment_extra(-1, 0, 0);
	if (halo_custom_vertex_extra)
		halo_custom_vertex_extra(0);
}
