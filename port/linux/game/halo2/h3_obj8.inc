/*
H3_OBJ8.INC (rfix7, included by h3_level.c after h3_tex4.inc: it shares its store and records)

Halo 3's object and instance materials drawn per pixel (work/spec/h3/render-textures.md RT-8, RT-3, RT-2, RT-7;
render-lighting.md RL-4, RL-7). Before (rfix6): a Halo 3 material drawn through this engine's model path - an instance
placed as an object (h3\instances\object N, its shader_model made from the level material: part_tags_write_b), an
object whose shaders are the level's environment materials (the Scarab: rasterizer_model_draw_environment_shader) - was
the NV2A's model combiners: the make's base map (re-encoded, a tint baked in, its alpha - the specular mask - dropped)
times the per-vertex light, no bump map, no specular but the engine's reflection tint, no self-illumination.

Now, where the material has a record of h3_tex4.inc's (albedo default / two_detail, opaque) and the draw is a Halo 3
level's model draw lit as rfix6 lights it (h3_model_scale_begin: not the sky's, the menu's or an effect's, the frame pass
drawing), the draw takes this file's fragment program (d3d8_gl.c's halo_custom_fragment_program: the engine's model
vertex program, its reflection permutation - xT0 the base map's coordinates, xT3 the eye vector reflected about the
vertex normal):
- albedo: base x detail (x detail 2) x 4.59479 x albedo_color (the record's tint: albedo colour x diffuse coefficient),
  each map through its curve (RL-1, RT-5a), from the disc's textures at their stored size (RT-4), each with its own
  transform and sampler (RT-6, RT-7: the Scarab's detail bump point-sampled by its entry's filter byte); clipped at 1;
  alpha (the specular mask, RT-3) base.a x detail.a x albedo_color.a where the template takes the mask from the diffuse;
- normal: the vertex normal (from xT3 and the view ray), bent by the bump map plus the detail bump (slopes added, z
  rebuilt: RT-2) in a tangent frame from the screen derivatives of the place and the bump map's coordinates;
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
- written as the square root of the light (this engine's frame: h3_frame.c), into the float frame uncapped (RL-4).

The shading's numbers that are not the spec's (INFERRED): the phong lobe unnormalised (N.H^power x N.L), the
environment and area folded as the level folds them, the dominant light's share of the fitted lights ((ambient +
front)^2 - ambient^2, the fit's own split). HALO_H3_OBJ_MATERIALS=0: none of rfix7 (as rfix6). HALO_H3_OBJ8_DRAW=0: this program not used (the rest of
rfix7 kept). HALO_H3_OBJ8_DEBUG=n a value drawn: 1 the vertex normal, 2 the bumped normal, 3 the albedo, 4 the diffuse
light / 4, 5 the specular, 6 the mask, 7 the view ray. HALO_H3_OBJ8_SPECULAR (the analytical lobe) / _ENV (the folded share) / _BUMP: gains (1). HALO_H3_OBJ8_LOG=1.
*/

enum
{
	H3O8_MAGIC = 0x68336F38,            /* 'h3o8' */
	H3O8_SOSO_OFFSET = 0x1AC,           /* (shader_model's reserved174: 0x44 bytes no reader uses; its last 12) */
	H3O8_UNIFORMS = 31,
	H3O8_SLOTS = 6,                     /* base, detail, detail 2, bump, detail bump, self-illumination */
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
};

static struct h3o8_material *h3o8_materials;
static float h3o8_uniforms[H3O8_UNIFORMS][4];
static boolean h3o8_on_now;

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
	m->diffuse = h3o8_constant(build, postprocess, template_tag, "diffuse_coefficient", 1.0f);
	m->specular = h3o8_constant(build, postprocess, template_tag, "specular_coefficient", 0.0f);
	m->roughness = h3o8_constant(build, postprocess, template_tag, "roughness", 0.4f);
	m->analytical = h3o8_constant(build, postprocess, template_tag, "analytical_specular_contribution", 0.0f);
	m->area = h3o8_constant(build, postprocess, template_tag, "area_specular_contribution", 0.0f);
	m->environment_share = h3o8_constant(build, postprocess, template_tag, "environment_map_specular_contribution", 0.0f);
	m->albedo_blend = h3o8_constant(build, postprocess, template_tag, "albedo_specular_tint_blend", 0.0f);
	m->steepness = h3o8_constant(build, postprocess, template_tag, "fresnel_curve_steepness", 5.0f);
	m->normal_power = h3o8_constant(build, postprocess, template_tag, "normal_specular_power", 10.0f);
	m->glancing_power = h3o8_constant(build, postprocess, template_tag, "glancing_specular_power", 10.0f);
	h3o8_colour(build, postprocess, template_tag, "specular_tint", 1.0f, m->specular_tint);
	h3o8_colour(build, postprocess, template_tag, "fresnel_color", 1.0f, m->fresnel_colour);
	h3o8_colour(build, postprocess, template_tag, "env_tint_color", 1.0f, m->env_tint);
	h3o8_colour(build, postprocess, template_tag, "normal_specular_tint", 1.0f, m->normal_tint);
	h3o8_colour(build, postprocess, template_tag, "glancing_specular_tint", 1.0f, m->glancing_tint);
	/* (no environment map: none of its share) */
	if (m->environment == 0)
		m->environment_share = 0.0f;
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
	}
	else
		m->illumination = 0;
	m->valid = TRUE;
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
	int h3_model_scale_is_active(void);

	if (!h3t4_halo3() || !h3_model_scale_is_active() || !halo_custom_fragment_program || !halo_custom_fragment_extra)
		return 0;
	return h3o8_record_of(shader, environment) != NULL;
}

static char const h3o8_source[] =
	"#version 450 core\n"
	"in vec4 xD0;\n"
	"in vec4 xD1;\n"
	"in vec4 xT0;\n"
	"in vec4 xT1;\n"
	"in vec4 xT2;\n"
	"in vec4 xT3;\n"
	"in float xFog;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"uniform vec4 texture_scale[4];\n"
	"uniform vec4 h2u[32];\n"
	"uniform sampler2D tex4;\nuniform sampler2D tex5;\nuniform sampler2D tex6;\nuniform sampler2D tex7;\nuniform sampler2D tex8;\n"
	"uniform sampler2D tex9;\n"
	/* h2u: 0 the viewport; 1 debug, flip, -, alpha test; 2 3 4 the view's centre, right and up rays (w: detail multiplier,
	mask from the diffuse, albedo_color's alpha); 5 the base scale (xy); 6 the albedo colour, material model; 7 the
	ambient, environment kind; 8 9 the first distant light's travel and colour; 10 11 the second's; 12 specular
	coefficient, roughness, analytical, area; 13 environment, albedo blend, fresnel steepness, normal power; 14 specular
	tint, glancing power; 15 fresnel colour, self-illumination; 16 the level's environment and area share (rgb; w: by the
	mask); 17 normal tint; 18 glancing tint; 19 the
	self-illumination's colour; 20..25 the slots' transforms; 26 27 their curves; 28 29 their present flags; 30 gains:
	specular, environment, bump, bump green */
	"vec2 xf(int i, vec2 uv) { return uv * h2u[20 + i].xy + h2u[20 + i].zw; }\n"
	"float curve_of(int i) { return h2u[26 + i / 4][i % 4]; }\n"
	"float has(int i) { return h2u[28 + i / 4][i % 4]; }\n"
	"vec3 lin(vec3 v, int i)\n"
	"{\n"
	"	float c = curve_of(i);\n"
	"	if (c < 0.5) { vec3 k = v * 255.0; vec3 s = mix(mix(vec3(1.0), vec3(2.0), step(vec3(64.0), k)), mix(vec3(4.0), vec3(8.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"		vec3 l = s * k - mix(mix(vec3(0.0), vec3(64.0), step(vec3(64.0), k)), mix(vec3(256.0), vec3(1024.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"		return (l + l * s / 1024.0) / 1023.0; }\n"
	"	if (c < 1.5) return v;\n"
	"	return mix(v / 12.92, pow((v + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), v));\n"
	"}\n"
	/* (the object's fitted light - square-root units - at a normal, and as light) */
	"vec3 drawn(vec3 n) { return max(h2u[7].rgb + h2u[9].rgb * max(dot(n, -h2u[8].xyz), 0.0) + h2u[11].rgb * max(dot(n, -h2u[10].xyz), 0.0), vec3(0.0)); }\n"
	"vec3 light(vec3 n) { vec3 d = drawn(n); return d * d; }\n"
	"void main()\n"
	"{\n"
	"	vec2 ndc = (gl_FragCoord.xy - h2u[0].xy) / max(h2u[0].zw, vec2(1.0)) * 2.0 - 1.0;\n"
	"	if (h2u[1].y > 0.5) ndc.y = -ndc.y;\n"
	"	vec3 ray = normalize(h2u[2].xyz + ndc.x * h2u[3].xyz + ndc.y * h2u[4].xyz);\n"
	"	vec3 v = -ray;\n"
	"	float rl = length(xT3.xyz);\n"
	"	vec3 n = rl > 1e-6 ? normalize(xT3.xyz / rl + v) : v;\n"
	"	vec3 n0 = n;\n"
	"	vec2 uv = xT0.xy / h2u[5].xy;\n"
	"	vec4 bt = texture(tex4, xf(0, uv));\n"
	"	if (h2u[1].w > 0.5 && bt.a < 0.5) discard;\n"
	"	vec4 dt = has(1) > 0.5 ? texture(tex5, xf(1, uv)) : vec4(1.0);\n"
	"	vec4 d2 = has(2) > 0.5 ? texture(tex6, xf(2, uv)) : vec4(1.0);\n"
	"	vec3 detail = (has(1) > 0.5 ? lin(dt.rgb, 1) : vec3(has(1) > 0.1 ? 1.0 / h2u[2].w : 1.0)) * (has(2) > 0.5 ? lin(d2.rgb, 2) * h2u[2].w : vec3(1.0));\n"
	"	vec3 albedo = clamp(lin(bt.rgb, 0) * detail * h2u[2].w * h2u[6].rgb, 0.0, 1.0);\n"
	"	float mask = h2u[3].w > 0.5 ? clamp(bt.a * dt.a * d2.a * h2u[4].w, 0.0, 1.0) : 1.0;\n"
	/* (the bump map and the detail bump: slopes added, z rebuilt from the bump's, in a frame from the screen derivatives) */
	"	if (has(3) > 0.5 && h2u[30].z > 0.0)\n"
	"	{\n"
	"		vec3 place = ray * (1.0 / gl_FragCoord.w) / max(dot(ray, normalize(h2u[2].xyz)), 0.01);\n"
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
	/* (the analytical specular: the dominant light - the fit's first light - its share (ambient + front)^2 - ambient^2) */
	"	vec3 l = -h2u[8].xyz;\n"
	"	vec3 a = h2u[7].rgb, c = h2u[9].rgb;\n"
	"	vec3 dominant = max((a + c) * (a + c) - a * a, vec3(0.0));\n"
	"	float nv = max(dot(n, v), 0.0), nl = max(dot(n, l), 0.0);\n"
	"	int model = int(h2u[6].w + 0.5);\n"
	"	vec3 specular = vec3(0.0);\n"
	"	float steep = h2u[13].z >= 0.0 ? h2u[13].z : 5.0;\n"
	"	float edge = pow(1.0 - nv, steep);\n"
	"	vec3 h = normalize(v + l);\n"
	"	float nh = max(dot(n, h), 0.001), vh = max(dot(v, h), 0.001);\n"
	"	if (model == 1)\n"
	"	{\n"
	"		vec3 f0 = mix(h2u[14].rgb, albedo, h2u[13].y);\n"
	"		vec3 fresnel = f0 + (h2u[15].rgb - f0) * pow(1.0 - vh, 5.0);\n"
	"		float m = clamp(h2u[12].y, 0.03, 1.0), m2 = m * m, c2 = nh * nh;\n"
	"		float d = exp((c2 - 1.0) / (m2 * c2)) / (3.14159 * m2 * c2 * c2);\n"
	"		float g = min(1.0, min(2.0 * nh * max(nv, 0.05) / vh, 2.0 * nh * nl / vh));\n"
	"		float lobe = nl > 0.0 ? min(d * g / (4.0 * max(nv, 0.05)), 50.0) : 0.0;\n"
	"		specular = fresnel * h2u[12].z * dominant * lobe;\n"
	"	}\n"
	"	else if (model == 2)\n"
	"	{\n"
	"		vec3 tint = mix(h2u[17].rgb, h2u[18].rgb, edge);\n"
	"		float power = max(mix(h2u[13].w, h2u[14].w, edge), 1.0);\n"
	"		float lobe = nl > 0.0 ? pow(nh, power) * nl : 0.0;\n"
	"		specular = mix(tint, tint * albedo, h2u[13].y) * h2u[12].z * dominant * lobe;\n"
	"	}\n"
"	specular *= h2u[12].x * mask * h2u[30].x;\n"
	"	colour += specular;\n"
	"	if (h2u[15].w > 0.5 && has(5) > 0.5) colour += lin(texture(tex9, xf(5, uv)).rgb, 5) * h2u[19].rgb;\n"
	"	float dbg = h2u[1].x;\n"
	"	if (dbg > 0.5)\n"
	"	{\n"
	"		vec3 o = dbg < 1.5 ? n0 * 0.5 + 0.5 : dbg < 2.5 ? n * 0.5 + 0.5 : dbg < 3.5 ? albedo : dbg < 4.5 ? diffuse_light * 0.25 :\n"
	"			dbg < 5.5 ? specular : dbg < 6.5 ? vec3(mask) : ray * 0.5 + 0.5;\n"
	"		fragment_color = vec4(sqrt(max(o, vec3(0.0))), 1.0);\n"
	"		return;\n"
	"	}\n"
	"	fragment_color = vec4(sqrt(max(colour, vec3(0.0))), 1.0);\n"
	"}\n";

/* (h3_object_light.c: the view's rays for a camera and frustum; a render_lighting's ambient, first distant light's
travel and colour, second's) */
void h3_obj8_view(void const *camera, void const *frustum, float rays[3][3]);
void h3_obj8_lighting(void const *lighting, float out[5][3]);

H3_ALIGN static float h3o8_setting(char const *name, float fallback)
{
	char const *value = getenv(name);

	return value && *value ? (float)atof(value) : fallback;
}

/* (HALO3_HOOK_OBJ8_BEGIN, the model draw's textures set, before it draws) its program set and its record's textures
bound, when h3_obj8_wanted said so and the draw is opaque. lighting: the object's render_lighting (ambient, two
distant lights) */
void h3_obj8_begin(void const *shader, int environment, void const *lighting_data, void const *camera, void const *frustum,
	int alpha_tested, int blended)
{
	struct h3t4_record const *r;
	struct h3o8_material const *m;
	float (*u)[4] = h3o8_uniforms;
	float rays[3][3], lights[5][3];
	int i, unit;
	static float gains[4] = { -1.0f, 0.0f, 0.0f, 0.0f }, debug, flip;
	static float multiplier;

	h3o8_on_now = FALSE;
	if (blended || !lighting_data || !h3_obj8_wanted(shader, environment) || !(r = h3o8_record_of(shader, environment)))
		return;
	m = &h3o8_materials[r - h3t4.records];
	if (gains[0] < 0.0f)
	{
		gains[0] = h3o8_setting("HALO_H3_OBJ8_SPECULAR", 1.0f);
		gains[1] = h3o8_setting("HALO_H3_OBJ8_ENV", 1.0f);
		gains[2] = h3o8_setting("HALO_H3_OBJ8_BUMP", 1.0f);
		gains[3] = h3o8_setting("HALO_H3_OBJ8_BUMP_GREEN", 1.0f);
		debug = h3o8_setting("HALO_H3_OBJ8_DEBUG", 0.0f);
		flip = h3o8_setting("HALO_H3_OBJ8_FLIP", 0.0f);
		multiplier = env_float("HALO_H3_DETAIL_MULTIPLIER", 4.59479f);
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
		memcpy(u[19 + i], r->transform[i], sizeof(u[19 + i]));
	}
	h3_obj8_view(camera, frustum, rays);
	h3_obj8_lighting(lighting_data, lights);
	u[0][0] = debug;
	u[0][1] = flip;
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
	u[14][3] = m->illumination ? 1.0f : 0.0f;
	u[29][0] = gains[0];
	u[29][1] = gains[1];
	u[29][2] = gains[2];
	u[29][3] = gains[3];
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
	h3t4.in_record_draw = FALSE;
	halo_custom_fragment_program(NULL, NULL, 0);
	halo_custom_fragment_extra(-1, 0, 0);
}
