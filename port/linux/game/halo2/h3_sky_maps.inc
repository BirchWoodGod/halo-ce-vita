/*
H3_SKY_MAPS.INC (included by h3_level.c after h3_obj8.inc: it shares h3_tex4.inc's store and records)

A Halo 3 sky's layers of more than one map, drawn per pixel with each map's own transform and animation.

A cloud layer's render method is a still base map - the layer's shape, in its alpha - times one or two detail maps,
each with its own scale and its own translation functions: the details slide over the shape, a repeat every few hundred
seconds, at different speeds and directions. The make drew such a layer as one map (bitmap_product: the albedo's rule
worked out texel by texel when the level is made), so:
- nothing moved: the functions were never read;
- the shape was drawn in steps: the product is made at the details' size (up to 1024) and the base, often a small
  map, was read into it without filtering;
- seams crossed the layer: details whose repeats do not divide each other's (2 and 3, 8 and 10 over a base of 1...)
  cannot repeat inside one map, so they were cut at its edge.

Here the make keeps the base alone (bitmap_product_base: at its own size, with the light the sky's make gives a
layer's map), and the draw multiplies the other maps in: read from the store at the size and format the files hold
them, through the texture entry's sampler, at the entry's scale and offset, the offset moved by its translation
functions of game time (h3t4_slot_animation) - the albedo's rule the product's own (bitmap_product_write), per pixel:
  default (0)                 base x detail x 4.59; alpha base x detail
  detail blend (1)            base x mix(detail, detail 2, base alpha) x 4.59; alpha the mix's
  two detail (7)              base x detail x detail 2 x 4.59 x 4.59; alpha the three's product
  two detail black point (9)  as two detail; the base's alpha the black point of the details' alpha
  (100, ODST's self-lit layers) the self-illumination map x its detail x 4.59; alpha 1
then the layer's own atmosphere, as the translated programs of the sky's other draws end (h3_sky_layer.h).

A layer's base map that slides too (a translation function on base_map) slides here as well; the light the make
put in its map slides with it.

Not here: the main menu's sky (fitted to captures as it is); a layer whose albedo has other rules; a self-lit layer's
colour and intensity functions (drawn at the make's value).

The make's bitmaps are the same whether or not a layer is drawn here: the base alone takes the one map's place, and
the details' own bitmaps are still made (not drawn). A dedicated server, a device without the material passes and
HALO_H3_SKY_MAPS=0 make the one map, and every tag numbered after the bitmaps - the sandbox's weapons and the other
items a network game creates by tag number - must be the same on all of them.

HALO_H3_SKY_MAPS=0: one map a layer, as before. HALO_H3_SKY_MAPS_STILL=1: the maps drawn here, not moved.
HALO_H3_SKY_MAPS_LOG=1: the records made.
*/

#include "../../src/h3_sky_layer.h"

enum
{
	H3SM_MAGIC = 0x6D73,                /* 'sm' */
	H3SM_SCHI_OFFSET = 0x64,            /* (shader_transparent_chicago's last 8 bytes: no reader uses them) */
	H3SM_SCHI_TYPE = 6,                 /* (its runtime shader type: transparent_shader_write) */
	H3SM_UNIFORMS = 22,
};

static float h3sm_uniforms[H3SM_UNIFORMS][4];
static boolean h3sm_on_now;

H3_ALIGN static boolean h3sm_wanted(void)
{
	static int on = -1;

	if (on < 0)
		on = h3t4_switch("HALO_H3_SKY_MAPS", TRUE);
	return on != 0 && h3t4_wanted() && h3t4.records != NULL;
}

/* a render method's texture named name: its transform (scale, offset) and its entry's address byte (0x12: u in the
low nibble, v in the high - 0 repeated, 1 clamped, 2 mirrored); FALSE: it has none */
H3_ALIGN static boolean h3sm_entry(struct build *build, unsigned long postprocess, long template_tag, char const *name, float transform[4],
	unsigned char *address)
{
	struct h3_cache *cache = build->cache;
	struct h3_cache_tag template_info;
	long name_count, texture_count, constant_count, i;
	unsigned long names, textures, constants;
	int k;

	transform[0] = transform[1] = 1.0f;
	transform[2] = transform[3] = 0.0f;
	*address = 0;
	if (!h3_cache_tag_get(cache, template_tag, &template_info) ||
		!h3_cache_block(cache, template_info.address + 0x6C, 4, &name_count, &names) ||
		!h3_cache_block(cache, postprocess + 0x10, H3_TEXTURE_SIZE, &texture_count, &textures) ||
		!h3_cache_block(cache, postprocess + 0x1C, 0x10, &constant_count, &constants))
	{
		return FALSE;
	}
	for (i = 0; i < name_count && i < texture_count; i++)
	{
		unsigned char const *texture;
		signed char index;

		if (strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * i)), name))
			continue;
		texture = h3_cache_at(cache, textures + H3_TEXTURE_SIZE * i, H3_TEXTURE_SIZE);
		if (!texture)
			return FALSE;
		index = (signed char)texture[H3_TEXTURE_TRANSFORM];
		if (index >= 0 && index < constant_count)
		{
			for (k = 0; k < 4; k++)
				transform[k] = h3_cache_readf(cache, constants + 0x10 * index + 4 * k);
			for (k = 0; k < 2; k++)
				if (!(fabsf(transform[k]) > 0.0001f && fabsf(transform[k]) < 10000.0f))
					transform[k] = 1.0f;
			for (k = 2; k < 4; k++)
				if (!(fabsf(transform[k]) < 10000.0f))
					transform[k] = 0.0f;
		}
		*address = texture[0x12];
		return TRUE;
	}
	return FALSE;
}

/* (the make) a sky layer's record: its maps past the base (detail_name, detail2_name: NULL none) in the store, each
with its transform over the base's (base_scale: what the make puts in the vertices' coordinates), its sampler and
its offset's animation; the base's own offset and animation. option: the albedo's rule made. Its index; NONE: not
drawn here (the layer is made one map) */
H3_ALIGN static long h3sm_layer(struct build *build, unsigned long postprocess, long template_tag, char const *name, int option,
	char const *base_name, char const *detail_name, char const *detail2_name, float const *base_scale, long blend_mode, boolean added)
{
	char const *names[3];
	struct h3t4_record *r;
	float transform[4];
	unsigned char sampler, address;
	long found, index;
	int k;

	names[0] = base_name;
	names[1] = detail_name;
	names[2] = detail2_name;
	if (!h3sm_wanted() || !detail_name)
		return NONE;
	found = h3t4_record_find(_h3t4_sky, name);
	if (found != NONE)
		return found;
	if (!(r = h3t4_record_new(NULL, _h3t4_sky, name)))
		return NONE;
	/* (the base: its offset alone - its scale is in the vertices) */
	h3sm_entry(build, postprocess, template_tag, base_name, transform, &address);
	r->transform[0][2] = transform[2];
	r->transform[0][3] = transform[3];
	h3t4_slot_animation(build, postprocess, template_tag, base_name, r->animation[0]);
	for (k = 1; k < 3; k++)
	{
		long texture;

		if (!names[k])
			continue;
		texture = h3t4_slot(build, postprocess, template_tag, names[k], FALSE, transform, &sampler);
		if (texture == NONE)
			return NONE;
		/* (ODST's entries: the store reads no sampler from them; the address byte is where Halo 3's is) */
		if (h3_odst && h3sm_entry(build, postprocess, template_tag, names[k], transform, &address))
		{
			int u = address & 15, v = address >> 4;

			sampler = (unsigned char)((u <= 2 ? u : 0) * 3 + (v <= 2 ? v : 0));
		}
		r->texture[k] = (short)texture;
		r->transform[k][0] = transform[0] / (base_scale[0] > 0.0f ? base_scale[0] : 1.0f);
		r->transform[k][1] = transform[1] / (base_scale[1] > 0.0f ? base_scale[1] : 1.0f);
		r->transform[k][2] = transform[2];
		r->transform[k][3] = transform[3];
		r->sampler[k] = sampler;
		h3t4_slot_animation(build, postprocess, template_tag, names[k], r->animation[k]);
	}
	r->albedo = (unsigned char)option;
	r->sky_added = added;
	/* (its air as the translated programs take it by the draw's blend: laid over 1, added 2; another blend none) */
	r->sky_air = (unsigned char)(blend_mode == 1 ? 2 : blend_mode == 0 || blend_mode == 3 ? 1 : 0);
	index = h3t4.record_count;
	pthread_mutex_lock(&h3t4.lock);
	h3t4.record_count++;
	pthread_mutex_unlock(&h3t4.lock);
	if (getenv("HALO_H3_SKY_MAPS_LOG"))
	{
		platform_log("h3 sky maps: %s: record %ld, albedo %d, blend %ld%s; base offset %.3f %.3f (animated %g %g)", name, index, option, blend_mode,
			added ? " added by its alpha" : "", r->transform[0][2], r->transform[0][3], r->animation[0][0][3], r->animation[0][1][3]);
		for (k = 1; k < 3; k++)
			if (r->texture[k] != NONE)
				platform_log("h3 sky maps:   %s: x %.3f %.3f + %.3f %.3f, sampler %d; x %g to %g in %g s (kind %g), y %g to %g in %g s (kind %g)", names[k],
					r->transform[k][0], r->transform[k][1], r->transform[k][2], r->transform[k][3], (int)r->sampler[k], r->animation[k][0][0],
					r->animation[k][0][1], r->animation[k][0][2], r->animation[k][0][3], r->animation[k][1][0], r->animation[k][1][1],
					r->animation[k][1][2], r->animation[k][1][3]);
	}
	return index;
}

/* (the make, the base's map written) whether the base's alpha holds nothing: the layer's alpha is then 1, as the one
map's was (bitmap_product_write's sky_alpha_empty) */
H3_ALIGN static void h3sm_alpha_one(long record, boolean alpha_one)
{
	if (h3t4.records && record >= 0 && record < h3t4.record_count && h3t4.records[record].kind == _h3t4_sky)
		h3t4.records[record].sky_alpha_one = alpha_one;
}

/* (the transparent shader's writer) its record named in its last 8 bytes */
H3_ALIGN static void h3sm_shader_write(unsigned char *schi, struct shader const *s)
{
	if (!schi || !s->sky_maps_plus_one || !h3sm_wanted())
		return;
	write16(schi + H3SM_SCHI_OFFSET, H3SM_MAGIC);
	write16(schi + H3SM_SCHI_OFFSET + 2, (unsigned short)(s->sky_maps_plus_one - 1));
	write32(schi + H3SM_SCHI_OFFSET + 4, h3t4.generation);
}

/* ---------- where they are drawn (the render thread) */

/* h2u (the caller's u[k] is h2u[k + 1]): 0 the viewport; 1..17 the layer's atmosphere (h3_sky_layer.h); 18 the
albedo's rule, the detail multiplier, the alpha 1 (the base holds none), the colour by the alpha (an added layer);
19 the air (0 none, 1 laid over, 2 added), the black point's value where the base's alpha is 1, the base's offset;
20 21 the two maps' transforms over the base's coordinates (scale, offset); 22 each map present (1; 0.25: it could
not be bound - drawn as a detail that changes nothing), their curves (0 about gamma 2, 1 linear, 2 sRGB).
tex0 the draw's own map (the base, as the make made it: the root of its light); tex4 tex5 the two maps */
static char const h3sm_source[] =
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
	"uniform vec4 h2u[23];\n"
	"uniform sampler2D tex0;\n"
	"uniform sampler2D tex4;\n"
	"uniform sampler2D tex5;\n"
	H3_SKY_LAYER_FUNCTIONS_BODY
	"vec3 lin(vec3 v, float c)\n"
	"{\n"
	"	if (c < 0.5) { vec3 k = v * 255.0; vec3 s = mix(mix(vec3(1.0), vec3(2.0), step(vec3(64.0), k)), mix(vec3(4.0), vec3(8.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"		vec3 l = s * k - mix(mix(vec3(0.0), vec3(64.0), step(vec3(64.0), k)), mix(vec3(256.0), vec3(1024.0), step(vec3(192.0), k)), step(vec3(96.0), k));\n"
	"		return (l + l * s / 1024.0) / 1023.0; }\n"
	"	if (c < 1.5) return v;\n"
	"	return mix(v / 12.92, pow((v + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), v));\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	vec2 uv = xT0.xy * texture_scale[0].xy;\n"
	"	vec4 c = texture(tex0, uv + h2u[19].zw);\n"
	"	vec3 base = c.rgb * c.rgb;\n"
	"	float m = h2u[18].y, rule = h2u[18].x;\n"
	"	vec4 t1 = h2u[22].x > 0.5 ? texture(tex4, uv * h2u[20].xy + h2u[20].zw) : vec4(1.0);\n"
	"	vec4 t2 = h2u[22].y > 0.5 ? texture(tex5, uv * h2u[21].xy + h2u[21].zw) : vec4(1.0);\n"
	"	vec4 d1 = vec4(h2u[22].x > 0.5 ? lin(t1.rgb, h2u[22].z) : vec3(h2u[22].x > 0.1 ? 1.0 / m : 1.0), t1.a);\n"
	"	vec4 d2 = vec4(h2u[22].y > 0.5 ? lin(t2.rgb, h2u[22].w) : vec3(h2u[22].y > 0.1 ? 1.0 / m : 1.0), t2.a);\n"
	"	vec3 light;\n"
	"	float alpha;\n"
	"	if (rule < 0.5 || rule > 50.0)\n"
	"	{\n"
	"		light = base * d1.rgb * m;\n"
	"		alpha = rule > 50.0 ? 1.0 : c.a * d1.a;\n"
	"	}\n"
	"	else if (rule < 1.5)\n"
	"	{\n"
	"		vec4 mixed = mix(d1, d2, c.a);\n"
	"		light = base * mixed.rgb * m;\n"
	"		alpha = mixed.a;\n"
	"	}\n"
	"	else\n"
	"	{\n"
	"		light = base * d1.rgb * d2.rgb * m * m;\n"
	"		alpha = c.a * d1.a * d2.a;\n"
	"		if (rule > 8.5)\n"
	"		{\n"
	"			float black = c.a, a = d1.a * d2.a, middle = (black + 1.0) * 0.5;\n"
	"			float t = middle - black > 1e-4 ? clamp((a - black) / (middle - black), 0.0, 1.0) : h2u[19].y;\n"
	"			alpha = middle * t + clamp(a - middle, 0.0, 1.0);\n"
	"		}\n"
	"	}\n"
	"	if (h2u[18].z > 0.5)\n"
	"		alpha = 1.0;\n"
	"	else if (h2u[18].w > 0.5)\n"
	"		light *= clamp(alpha, 0.0, 1.0);\n"
	"	vec3 drawn = sqrt(clamp(light, 0.0, 1.0));\n"
	"	if (h2u[19].x > 1.5)\n"
	"		drawn = h3_sky_layer(drawn, false);\n"
	"	else if (h2u[19].x > 0.5)\n"
	"		drawn = h3_sky_layer(drawn, true);\n"
	"	fragment_color = vec4(drawn, clamp(alpha, 0.0, 1.0));\n"
	"}\n";

/* (the device's shader check, and a renderer that compiles the passes before a level is made) */
H3_ALIGN static char const *h3sm_pass_source(void)
{
	return h3sm_source;
}

/* (after the layer's draws) the translated programs again */
void h3_sky_maps_end(void)
{
	if (!h3sm_on_now)
		return;
	h3sm_on_now = FALSE;
	halo_custom_fragment_program(NULL, NULL, 0);
	halo_custom_fragment_extra(-1, 0, 0);
}

/* (a Halo 3 sky's draws of one shader begin: h3_frame.c h3_sky_layer_shader) a layer with a record: its maps bound
and its program set for the draws, until h3_sky_maps_end. air: the layer's atmosphere (h3_sky_layer.h's 18 values;
NULL: none taken here). time: game seconds. 1: set */
int h3_sky_maps_begin(void const *shader, float time, float const (*air)[4])
{
	unsigned char const *schi = shader;
	struct h3t4_record const *r;
	float (*u)[4] = h3sm_uniforms;
	unsigned long index;
	static int still = -1;
	static float multiplier;
	int k;

	h3_sky_maps_end();
	if (!schi || !h3t4_halo3() || !h3t4.records || !halo_custom_fragment_program || !halo_custom_fragment_extra ||
		read16(schi + 0x24) != H3SM_SCHI_TYPE || read16(schi + H3SM_SCHI_OFFSET) != H3SM_MAGIC ||
		read32(schi + H3SM_SCHI_OFFSET + 4) != h3t4.generation || !h3sm_wanted())
	{
		return 0;
	}
	index = read16(schi + H3SM_SCHI_OFFSET + 2);
	if (index >= (unsigned long)h3t4.record_count || (r = &h3t4.records[index])->kind != _h3t4_sky)
		return 0;
	if (still < 0)
	{
		still = h3t4_switch("HALO_H3_SKY_MAPS_STILL", FALSE);
		multiplier = env_float("HALO_H3_DETAIL_MULTIPLIER", 4.59479f);
	}
	h3t4_render_tick();
	memset(h3sm_uniforms, 0, sizeof(h3sm_uniforms));
	halo_custom_fragment_extra(-1, 0, 0);
	if (air)
		memcpy(u, air + 1, 17 * sizeof(*u));
	u[17][0] = (float)r->albedo;
	u[17][1] = multiplier;
	u[17][2] = r->sky_alpha_one ? 1.0f : 0.0f;
	u[17][3] = r->sky_added ? 1.0f : 0.0f;
	u[18][0] = air ? (float)r->sky_air : 0.0f;
	u[18][1] = h3_pv1_enabled() ? 0.0f : 1.0f;
	for (k = 0; k < 3; k++)
	{
		float offset[2];
		int axis;

		for (axis = 0; axis < 2; axis++)
		{
			float const *a = r->animation[k][axis];
			int kind = (int)(a[3] + 0.5f);

			offset[axis] = r->transform[k][2 + axis];
			if (kind)
			{
				float x = a[2] > 0.0f && !still ? time / a[2] - floorf(time / a[2]) : 0.0f, f;

				if (kind == 1)
					f = 0.0f;
				else if (kind == 2)
					f = x;
				else
				{
					real periodic_function_evaluate(short function_type, real input);
					float frequency = a[5] != 0.0f ? a[5] : 1.0f;

					f = (float)periodic_function_evaluate((short)a[4], x * frequency + a[6]);
				}
				offset[axis] = a[0] + (a[1] - a[0]) * f;
			}
		}
		if (!k)
		{
			u[18][2] = offset[0];
			u[18][3] = offset[1];
			continue;
		}
		u[18 + k][0] = r->transform[k][0];
		u[18 + k][1] = r->transform[k][1];
		u[18 + k][2] = offset[0];
		u[18 + k][3] = offset[1];
		if (r->texture[k] == NONE)
			continue;
		/* (a map that cannot be bound - its bytes not read yet, the device refuses it: a detail that changes nothing) */
		u[21][k - 1] = h3t4_bind(k - 1, r->texture[k], r->sampler[k]) ? 1.0f : 0.25f;
		u[21][k + 1] = h3t4_curve(r->texture[k]);
	}
	halo_custom_fragment_program(h3sm_source, &h3sm_uniforms[0][0], H3SM_UNIFORMS);
	h3sm_on_now = TRUE;
	return 1;
}
