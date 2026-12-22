/*
h2_bugfix1.c

port: Halo 2 mode - the B.2 bug hunt's Halo 2 fixes (work/bughunt/bugs.md; round h2-bugfix1, 2026-12-12).
Each fix has its own switch, HALO_H2_<NAME>=0 turns it off; HALO_H2_BUGFIX1=0 turns the round off (every
switch below, unless its own variable says otherwise). Halo 2 levels only; Halo CE never reaches this file
(the engine's hooks are HALO2(...) lines, nothing without the mode).
*/

#include "cseries.h"
#include "objects/objects.h"
#include "units/units.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>

boolean halo2_mode_active(void);
boolean halo3_mode_active(void);
void platform_log(char const *format, ...);

/* a fix's switch: HALO_H2_<name> (0 off, else on), else HALO_H2_BUGFIX1 (0: off), else on */
int h2_bugfix1_switch(char const *name)
{
	char variable[64];
	char const *own, *round;

	snprintf(variable, sizeof(variable), "HALO_H2_%s", name);
	own = getenv(variable);
	if (own && *own)
		return atoi(own) != 0;
	round = getenv("HALO_H2_BUGFIX1");
	if (round && *round && !atoi(round))
		return 0;
	return 1;
}

/* (first_person_weapons.c, the first-person weapon's draw) whose change colours a Halo 2 first-person model is drawn
with. Halo 2's first-person model carries the player's arms (h2_weapons.c joins them into the weapon's model:
_weapon_first_person_model_has_hands_bit) and the arms' shader is a change colour one (masterchief\fp\fp_arms:
tex_bump_env_two_change_color; the dervish's arms tex_bump_env_clamped, none) - drawn with the weapon's colours
they were white (the weapon object's are), so the arms showed the base map's pale grey-white camouflage where the
real game shows the armour's colour (bugs.md R-03, sbs/h2-05a-a.png, sbs/h2-zanzibar-s0.png: olive armour in the
campaign, the player's colours in multiplayer). The unit's colours (its armour's: C the primary, D the secondary,
h2_biped.c / h2_player_models.c) are used for the whole model; the weapons' own first-person shaders are not change
colour ones except the Sentinel beam's (sentinel_gun_two) - INFERRED that it takes the holder's too (no picture).
HALO_H2_FP_ARMS_COLOUR=0: the weapon's, as before */
long halo2_first_person_colour_object(long weapon_index, long unit_index)
{
	static int on = -1;
	struct weapon_datum *weapon;

	if (on < 0)
		on = h2_bugfix1_switch("FP_ARMS_COLOUR");
	if (!on || !halo2_mode_active() || halo3_mode_active() || unit_index == NONE || weapon_index == NONE ||
		!object_try_and_get(unit_index) || !(weapon = weapon_try_and_get(weapon_index)))
	{
		return weapon_index;
	}
	if (!TEST_FLAG(weapon_definition_get(weapon->definition_index)->weapon.flags, _weapon_first_person_model_has_hands_bit))
		return weapon_index;
	return unit_index;
}

/* ---------- PLASMA: Halo 2's plasma passes on the PC's GL device (bugs.md R-04: the energy sword's blade)

h2_level.c makes each Halo 2 plasma shader a transparent chicago shader flagged for "the PC's program that draws the pass
itself" (extra flag 14 plasma_alpha, 15 plasma_mask_offset; plasma_shader_write's layout in the maps' padding), but the
device's side of it was never in this tree: the chicago's combiner multiplied the maps and the blade came to nothing.
- plasma_mask_offset (the sword's blade): spec h2/render.md PL-1..PL-7 (spec round 8, measured in the Xbox referee),
  h2bf_plasma_mask_offset_fragment_source below. (h2-bugfix1's first version, an MCC/H2EK-derived stand-in taken from
  Project Ark, is gone.) Not switchable on its own: HALO_H2_BUGFIX1=0 leaves the multiplied maps, as B.2.
- plasma_alpha (Midship's lift beam grav_beam, the plasma rifle / pistol / needler / beam rifle glows): render.md
  section 3 - not measured yet; the port's rule (H2EK pass text, through Project Ark's code) kept, INFERRED, its own
  switch HALO_H2_PLASMA_ALPHA (=0 the multiplied maps), question 20. It is a different pass from the blade's (three
  maps, the alpha map's coverage) - PL-1's layering applies to it too (added, depth write off, both faces). */

#include "math/periodic_functions.h"
#include "rasterizer/rasterizer.h"
#include "tag_files/tag_groups.h"

extern void (*halo_custom_fragment_program)(const char *source, const float *uniforms, int vec4_count);

/* (plasma_alpha, H2EK shader_passes\plasma\plasma_alpha; the Xbox's register rules: outputs clamped to -1..1,
HALF_BIAS less a half, EXPAND twice less one, INVERT one less, a mux by R0's alpha against a half):
  R0 = T1 - HALF_BIAS(T2); R0a = T2b - HALF_BIAS(T1b)     (noise a, noise b)
  R0a = 4 (R0a^2 mux R0b^2)                                basic plasma
  T1 = R0a; R0a = 0 mux EXPAND(R0a)^2                      sharpened
  R1 = R0a color_medium + INVERT(R0a) color_wide; R0a = 0 mux EXPAND(R0a)^2
  R0a = 0 mux EXPAND(R0a)^2; D1 = ((1 - D0a)^2)^2
  D0a = D0a (1 - fade_bias) + (1 - D1b) fade_bias
  R0 = R1 T1 + R0a color_sharp; T1a = D0a T3a              (the alpha map's alpha)
  SRCCOLOR = T1a R0, SRCALPHA = 0, added.
D0a is the vertex program's (transparent_generic_reflection): the brightness facing the camera times N.V and the one
edge on times 1 - N.V. This engine's vertex programs give both shares, D1b and D1a, each times its fog.
tex0 noise a, tex1 noise b, tex2 the alpha map; h2u[1..3] the colours medium, wide, sharp, h2u[4] fade_bias, the
brightness facing, a debug view, the brightness edge on (h2u[0] the viewport, d3d8_gl.c's) */
static char const h2bf_plasma_fragment_source[] =
	"#version 450 core\n"
	"in vec4 xD0;\n"
	"in vec4 xD1;\n"
	"in vec4 xT0;\n"
	"in vec4 xT1;\n"
	"in vec4 xT2;\n"
	"in vec4 xT3;\n"
	"in float xFog;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"uniform sampler2D tex0;\n"
	"uniform sampler2D tex1;\n"
	"uniform sampler2D tex2;\n"
	"uniform vec4 texture_scale[4];\n"
	"uniform vec4 h2u[5];\n"
	"void main()\n"
	"{\n"
	"	vec4 t1 = texture(tex0, xT0.xy * texture_scale[0].xy);\n"
	"	vec4 t2 = texture(tex1, xT1.xy * texture_scale[1].xy);\n"
	"	vec4 t3 = texture(tex2, xT2.xy * texture_scale[2].xy);\n"
	"	float r0a = clamp(t2.b - (t1.b - 0.5), -1.0, 1.0);\n"
	"	float r0b = clamp(t1.b - (t2.b - 0.5), -1.0, 1.0);\n"
	"	float basic = clamp(4.0 * (r0a < 0.5 ? r0a * r0a : r0b * r0b), -1.0, 1.0);\n"
	"	float e = 2.0 * clamp(basic, 0.0, 1.0) - 1.0;\n"
	"	float s1 = basic < 0.5 ? 0.0 : e * e;\n"
	"	vec3 r1 = clamp(s1 * h2u[1].rgb + (1.0 - s1) * h2u[2].rgb, -1.0, 1.0);\n"
	"	e = 2.0 * s1 - 1.0;\n"
	"	float s2 = s1 < 0.5 ? 0.0 : e * e;\n"
	"	e = 2.0 * s2 - 1.0;\n"
	"	float s3 = s2 < 0.5 ? 0.0 : e * e;\n"
	"	float d0a = h2u[4].y == h2u[4].w ? h2u[4].y : (h2u[4].y * xD1.b + h2u[4].w * xD1.a) / max(xD1.a + xD1.b, 0.001);\n"
	"	float d1 = (1.0 - d0a) * (1.0 - d0a);\n"
	"	d1 *= d1;\n"
	"	d0a = d0a * (1.0 - h2u[4].x) + (1.0 - d1) * h2u[4].x;\n"
	"	vec3 c = clamp(r1 * basic + s3 * h2u[3].rgb, 0.0, 1.0);\n"
	"	float a = clamp(d0a * t3.a, 0.0, 1.0);\n"
	"	if (h2u[4].z > 3.5) { fragment_color = vec4(t3.aaa, 1.0); return; }\n"
	"	if (h2u[4].z > 2.5) { fragment_color = vec4(vec3(s3), 1.0); return; }\n"
	"	if (h2u[4].z > 1.5) { fragment_color = vec4(vec3(basic), 1.0); return; }\n"
	"	if (h2u[4].z > 0.5) { fragment_color = vec4(t1.bbb, 1.0); return; }\n"
	"	fragment_color = vec4(c * a, 0.0);\n"
	"}\n";

/* (plasma_mask_offset, spec h2/render.md PL-2..PL-4) tex0 A = energy_blade_noise1 (alpha), tex1 B = rasterizer\plasma_noise
(alpha), tex2 C = the offset map (alpha: the threshold's offset), tex3 D = the mask (alpha: 1 outside the strokes; colour:
the tint gradient). C and D at the mesh's own coordinates (xT2, xT3, unanimated); A and B at the mesh's coordinates
(xT3's) plus their PL-5 offsets, h2u[4].xy and .zw. h2u[1] = k1, k2, I, debug view; h2u[2] = C0; h2u[3] = C1.
  g = lerp(C.a, A.a, k1); h = lerp(0.5, B.a, k2); g' = lerp(g, 0.5, D.a); h' = lerp(h, 0.5, D.a); x = g' - h' + 0.5;
  e = min(1, 4 m^2), m = min(x, 1 - x); f = (2e - 1)^2 where e >= 0.5, else 0; s = f (2 - f);
  out = (s D.rgb C0 + (1 - D.a) C1) I, added (PL-1). */
static char const h2bf_plasma_mask_offset_fragment_source[] =
	"#version 450 core\n"
	"in vec4 xD0;\n"
	"in vec4 xD1;\n"
	"in vec4 xT0;\n"
	"in vec4 xT1;\n"
	"in vec4 xT2;\n"
	"in vec4 xT3;\n"
	"in float xFog;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"uniform sampler2D tex0;\n"
	"uniform sampler2D tex1;\n"
	"uniform sampler2D tex2;\n"
	"uniform sampler2D tex3;\n"
	"uniform vec4 texture_scale[4];\n"
	"uniform vec4 h2u[5];\n"
	"void main()\n"
	"{\n"
	"	vec2 mesh = xT3.xy;\n"
	"	vec4 a = texture(tex0, mesh + h2u[4].xy);\n"
	"	vec4 b = texture(tex1, mesh + h2u[4].zw);\n"
	"	vec4 c = texture(tex2, xT2.xy);\n"
	"	vec4 d = texture(tex3, xT3.xy);\n"
	"	float g = mix(c.a, a.a, h2u[1].x);\n"
	"	float h = mix(0.5, b.a, h2u[1].y);\n"
	"	g = mix(g, 0.5, d.a);\n"
	"	h = mix(h, 0.5, d.a);\n"
	"	float x = g - h + 0.5;\n"
	"	float m = min(x, 1.0 - x);\n"
	"	float e = min(1.0, 4.0 * m * m);\n"
	"	float f = e >= 0.5 ? (2.0 * e - 1.0) * (2.0 * e - 1.0) : 0.0;\n"
	"	float s = f * (2.0 - f);\n"
	"	vec3 o = (s * d.rgb * h2u[2].rgb + (1.0 - d.a) * h2u[3].rgb) * h2u[1].z;\n"
	"	if (h2u[1].w > 2.5) { fragment_color = vec4(d.rgb, 1.0); return; }\n"
	"	if (h2u[1].w > 1.5) { fragment_color = vec4(vec3(s), 1.0); return; }\n"
	"	if (h2u[1].w > 0.5) { fragment_color = vec4(vec3(x), 1.0); return; }\n"
	"	fragment_color = vec4(o, 0.0);\n"
	"}\n";

/* (a chicago map's 220 bytes, plasma_shader_write's padding read from it) */
struct h2bf_chicago_map { unsigned char bytes[220]; };

static boolean h2bf_plasma_program_set;

/* a plasma shader's live colour: plasma_shader_write's colour at 4, the one its function ends at 16, the one it
passes through 28, the function's shape 40, its colour count 42, period 0x30, rate 0x34 - the periodic function of
time x rate / period between them (a variable-period shape - 3, 5, 7 - at its start: the shader has no input for
it); HALO_H2_PLASMA_STILL holds every function at its start */
static void h2bf_plasma_live_colour(unsigned char const *map, real time, float out[3])
{
	short shape, colours;
	float period, rate, v, a[3], b[3], c[3];
	int k;

	memcpy(out, map + 4, 3 * sizeof(float));
	memcpy(&shape, map + 40, sizeof(short));
	memcpy(&colours, map + 42, sizeof(short));
	memcpy(&period, map + 0x30, sizeof(float));
	memcpy(&rate, map + 0x34, sizeof(float));
	if (shape <= 0 || shape > 11 || period <= 0.0f || rate <= 0.0f || HALO_ENV_TICK("HALO_H2_PLASMA_STILL"))
		return;
	v = (shape & 1) && shape >= 3 && shape <= 7 ? 0.0f : periodic_function_evaluate(shape, time * rate / period);
	v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
	memcpy(a, map + 4, sizeof(a));
	memcpy(b, map + 16, sizeof(b));
	memcpy(c, map + 28, sizeof(c));
	for (k = 0; k < 3; k++)
	{
		if (colours == 3)
			out[k] = v < 0.5f ? a[k] + (c[k] - a[k]) * 2.0f * v : c[k] + (b[k] - c[k]) * (2.0f * v - 1.0f);
		else
			out[k] = a[k] + (b[k] - a[k]) * v;
	}
}

/* (rasterizer_xbox_transparent_geometry.c, a transparent chicago draw about to be made) its extra flags and maps
block: a Halo 2 plasma pass's program set for it */
void halo2_plasma_chicago_program_set(unsigned short extra_flags, struct tag_block const *maps)
{
	static int on = -1;
	boolean mask_offset = (extra_flags & (1 << 15)) != 0;
	float uniforms[4][4];
	real time;
	float debug;
	unsigned char const *map0;
	int k;

	static int alpha_on = -1;

	if (on < 0)
		on = h2_bugfix1_switch("BUGFIX1_ROUND_ON");
	if (alpha_on < 0)
		alpha_on = h2_bugfix1_switch("PLASMA_ALPHA");
	h2bf_plasma_program_set = FALSE;
	if (!on || !(extra_flags & ((1 << 14) | (1 << 15))) || (!mask_offset && !alpha_on) || !halo_custom_fragment_program || !maps ||
		!halo2_mode_active() || halo3_mode_active() || maps->count < (mask_offset ? 4 : 3))
	{
		return;
	}
	time = global_frame_parameters.game_time_sec;
	debug = HALO_ENV_TICK("HALO_H2_PLASMA_DEBUG") ? (float)atoi(HALO_ENV_TICK("HALO_H2_PLASMA_DEBUG")) : 0.0f;
	map0 = TAG_BLOCK_GET_ELEMENT(maps, 0, struct h2bf_chicago_map)->bytes;
	memset(uniforms, 0, sizeof(uniforms));
	if (mask_offset)
	{
		/* (PL-5, time in updates) */
		static float const t_steps[14] = { 0.58f, 0.32f, 0.07f, 0.05f, 0.76f, 0.22f, 0.98f, 0.85f, 0.86f, 1.00f, 0.42f, 0.03f, 0.00f, 0.81f };
		double updates = (double)time * 30.0;
		long update = (long)floor(updates);
		float t = t_steps[(update / 3) % 14], seconds = (float)time;
		unsigned long hash = (unsigned long)update * 2654435761UL;
		float mask_uniforms[4][4];

		memset(mask_uniforms, 0, sizeof(mask_uniforms));
		/* k1: a 1 s wave 0.353..0.494; k2 0.5; I 1 */
		mask_uniforms[0][0] = 0.4235f + 0.0705f * cosf(6.2831853f * (seconds + 0.132f));
		mask_uniforms[0][1] = 0.5f;
		mask_uniforms[0][2] = 1.0f;
		mask_uniforms[0][3] = debug;
		/* C0 pale cyan -> lavender, C1 dark purple -> dark teal, along t */
		mask_uniforms[1][0] = 0.357f + (0.757f - 0.357f) * t;
		mask_uniforms[1][1] = 1.0f + (0.678f - 1.0f) * t;
		mask_uniforms[1][2] = 1.0f;
		mask_uniforms[2][0] = 0.082f + (0.008f - 0.082f) * t;
		mask_uniforms[2][1] = 0.024f + (0.133f - 0.024f) * t;
		mask_uniforms[2][2] = 0.102f + (0.188f - 0.102f) * t;
		/* A: u a new value each update (INFERRED: a hash of the update), v 0.247 / 0.749 alternating; B: u -0.2008, v
		-0.1004 a second, wrapped */
		mask_uniforms[3][0] = (float)((hash >> 8) & 0xFFFF) / 65536.0f;
		mask_uniforms[3][1] = (update & 1) ? 0.749f : 0.247f;
		mask_uniforms[3][2] = (float)(-0.2008 * time - floor(-0.2008 * time));
		mask_uniforms[3][3] = (float)(-0.1004 * time - floor(-0.1004 * time));
		halo_custom_fragment_program(h2bf_plasma_mask_offset_fragment_source, &mask_uniforms[0][0], 4);
	}
	else
	{
		for (k = 0; k < 3; k++)
			h2bf_plasma_live_colour(TAG_BLOCK_GET_ELEMENT(maps, k, struct h2bf_chicago_map)->bytes, time, &uniforms[k][0]);
		memcpy(&uniforms[3][0], map0 + 0x38, 2 * sizeof(float));
		uniforms[3][2] = debug;
		/* (kept as one more than it is; a level made before it was kept: the brightness facing) */
		memcpy(&uniforms[3][3], TAG_BLOCK_GET_ELEMENT(maps, 1, struct h2bf_chicago_map)->bytes + 0x50, sizeof(float));
		uniforms[3][3] = uniforms[3][3] > 0.0f ? uniforms[3][3] - 1.0f : uniforms[3][1];
		halo_custom_fragment_program(h2bf_plasma_fragment_source, &uniforms[0][0], 4);
	}
	h2bf_plasma_program_set = TRUE;
}

/* (the draw made) the program cleared */
void halo2_plasma_chicago_program_clear(void)
{
	if (h2bf_plasma_program_set)
	{
		halo_custom_fragment_program(NULL, NULL, 0);
		h2bf_plasma_program_set = FALSE;
	}
}

/* ---------- GLASS_PASS: Halo 2's glass pass (one_alpha_env, one_alpha_env_illum, two_alpha_env_illum, roadsign_glass_newmombasa)

Halo 2 draws this glass in one pass (default_transparent_one_sided; read from the MCC map's pass, its pixel and vertex
programs and its render states):
  facing = max(N.E, 0); tint = facing (tint colour, brightness) + (1 - facing) (glancing tint colour, glancing brightness)
  cover = alpha blend map's alpha x opacity
  colour = min(1, sat(sat(cube x environment colour) x specular map + illumination map x its colour)
           + cover x alpha blend map x alpha blend colour) x tint colour x brightness
  alpha = cover x brightness; blended one, 1 - alpha; no depth write; one side (a pane seen from both sides is two
  surfaces back to back in the level - drawn two-sided each was drawn twice over).
The facing term is the surface's normal against the direction to the eye. The engine's flat reflection vertex
program hands on the normal (xT2) and the eye vector mirrored in the surface (xT3), whose share along the normal is
the eye vector's own, so N.E = N.xT3 with both made unit vectors. (Its xT1 is not the eye vector: it is a view axis
in the surface's own frame. Taken for the eye vector, a window seen head on came out glancing - Zanzibar's base
windows and Headlong's high-rise windows drew in their glancing tint and brightness, darker - and Lockout's floor
one flat value from every side. HALO_H2_GLASS_FACING=0: that term again, a test.)
The pass takes the vertex program's fog term - what is left of the surface through the fog, 1 where there is
none - into both halves: the reflection and glow times it, and the cover times it. Glass deep in fog thins away to
what is behind it, which has its fog already; without the term a far pane shone through the haze at full strength.
The engine's flat reflection vertex program gives that term in its colour's alpha (xD0.a: one less the atmospheric
density, times one less the planar). HALO_H2_GLASS_FOG=0: without it, a test.
Nothing in it is lit: no lightmap, no vertex light. The level's writer (h2_weapons.c, h2w_shell_shader_write) makes
the glass this engine's glass shader, and that drew it in two passes of its own: the reflection added, then the
alpha blend map as a diffuse map times a detail map - the slot the specular map was kept in - times the lightmap.
Lockout's floor glass has a specular map that is black toward its edges, so its frost ring (the alpha blend map's
alpha) came out black. Here the pass is drawn as Halo 2's, from the fields the writer keeps beside the engine's
(marked H2GL, and H2G2 for the second set). A device with no programs of its own keeps the two passes, less the
detail map (halo2_glass_detail_map). HALO_H2_GLASS_PASS=0: the two passes as before, detail map and all. */

/* tex0 the alpha blend map, tex1 the specular map, tex2 the illumination map, tex3 the cube; xT0 the surface's
coordinates, xT2 the normal, xT3 the eye vector mirrored in the surface (the engine's flat glass reflection
vertex program). h2u[1] environment colour, opacity; h2u[2] alpha blend colour, a debug view; h2u[3] tint and
brightness facing, h2u[4] glancing; h2u[5] the specular map's and the alpha blend map's scales; h2u[6] the
illumination colour, whether the facing term is the earlier one (a test); h2u[7] the illumination map's scale, a
fade (active camouflage), whether the fog term is taken */
static char const h2bf_glass_fragment_source[] =
	"#version 450 core\n"
	"in vec4 xD0;\n"
	"in vec4 xD1;\n"
	"in vec4 xT0;\n"
	"in vec4 xT1;\n"
	"in vec4 xT2;\n"
	"in vec4 xT3;\n"
	"in float xFog;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"uniform sampler2D tex0;\n"
	"uniform sampler2D tex1;\n"
	"uniform sampler2D tex2;\n"
	"uniform samplerCube tex3;\n"
	"uniform vec4 texture_scale[4];\n"
	"uniform vec4 h2u[8];\n"
	"void main()\n"
	"{\n"
	"	vec4 blend = texture(tex0, xT0.xy * h2u[5].zw * texture_scale[0].xy);\n"
	"	vec3 specular = texture(tex1, xT0.xy * h2u[5].xy * texture_scale[1].xy).rgb;\n"
	"	vec3 glow = texture(tex2, xT0.xy * h2u[7].xy * texture_scale[2].xy).rgb * h2u[6].rgb;\n"
	"	vec3 cube = clamp(texture(tex3, xT3.xyz).rgb * h2u[1].rgb, 0.0, 1.0);\n"
	"	float facing = clamp(dot(normalize(h2u[6].a > 0.5 ? xT1.xyz : xT3.xyz), normalize(xT2.xyz)), 0.0, 1.0);\n"
	"	vec4 tint = clamp(mix(h2u[4], h2u[3], facing), 0.0, 1.0);\n"
	"	float fog = mix(1.0, clamp(xD0.a, 0.0, 1.0), h2u[7].w);\n"
	"	float cover = clamp(blend.a * h2u[1].a, 0.0, 1.0) * fog;\n"
	"	vec3 colour = min(clamp(cube * specular + glow, 0.0, 1.0) * fog + cover * clamp(blend.rgb * h2u[2].rgb, 0.0, 1.0), vec3(1.0));\n"
	"	float brightness = tint.a * h2u[7].z;\n"
	"	if (h2u[2].a > 5.5) { fragment_color = vec4(vec3(clamp(xD0.a, 0.0, 1.0)), 1.0); return; }\n"
	"	if (h2u[2].a > 4.5) { fragment_color = gl_FrontFacing ? vec4(0.0, 1.0, 0.0, 1.0) : vec4(1.0, 0.0, 0.0, 1.0); return; }\n"
	"	if (h2u[2].a > 3.5) { fragment_color = vec4(vec3(facing), 1.0); return; }\n"
	"	if (h2u[2].a > 2.5) { fragment_color = vec4(cube, 1.0); return; }\n"
	"	if (h2u[2].a > 1.5) { fragment_color = vec4(specular, 1.0); return; }\n"
	"	if (h2u[2].a > 0.5) { fragment_color = vec4(blend.rgb, 1.0); return; }\n"
	"	fragment_color = vec4(colour * tint.rgb * brightness, cover * brightness);\n"
	"}\n";

enum
{
	/* (the glass shader's tag: h2w_shell_shader_write's fields) */
	GLASS_MARK = 0x2C,              /* "H2GL": Halo 2's pass kept */
	GLASS_ENVIRONMENT = 0x30,       /* r, g, b */
	GLASS_ALPHA_BLEND = 0x3C,       /* r, g, b */
	GLASS_OPACITY = 0x48,
	GLASS_BRIGHTNESS = 0x4C,        /* facing, glancing */
	GLASS_MARK_2 = 0xD0,            /* "H2G2": the fields below kept */
	GLASS_TINT = 0xD4,              /* facing r, g, b, glancing r, g, b */
	GLASS_BLEND_LEFT = 0xEC,        /* r, g, b: the alpha blend colour the diffuse map is not already in */
	GLASS_SCALES = 0xF8,            /* the specular map's u, v, the alpha blend map's, the illumination map's */
	GLASS_ILLUMINATION = 0x110,     /* r, g, b */
	GLASS_ILLUMINATION_MAP = 0x11C, /* its bitmap's tag, NONE */
	GLASS_TWO_SIDED = 0x120         /* whether its pass draws both sides */
};

static boolean h2bf_glass_program_set;

static boolean h2bf_glass_marked(void const *glass)
{
	static int on = -1;

	if (on < 0)
		on = h2_bugfix1_switch("GLASS_PASS");
	return on && glass && halo2_mode_active() && !halo3_mode_active() &&
		!memcmp((unsigned char const *)glass + GLASS_MARK, "H2GL", 4) && !memcmp((unsigned char const *)glass + GLASS_MARK_2, "H2G2", 4);
}

static boolean h2bf_glass_fog(void)
{
	static int on = -1;

	if (on < 0)
		on = !getenv("HALO_H2_GLASS_FOG") || atoi(getenv("HALO_H2_GLASS_FOG")) != 0;
	return on != 0;
}

static boolean h2bf_glass_facing_earlier(void)
{
	static int earlier = -1;

	if (earlier < 0)
		earlier = getenv("HALO_H2_GLASS_FACING") != NULL && atoi(getenv("HALO_H2_GLASS_FACING")) == 0;
	return earlier != 0;
}

/* (rasterizer_xbox_transparent_geometry.c, a glass shader about to be drawn) Halo 2's pass set for it: TRUE where
the device draws it - the caller makes the one draw and clears it -, FALSE: the engine's own passes */
boolean halo2_glass_pass_set(void const *glass, float fade)
{
	unsigned char const *g = glass;
	float uniforms[7][4];
	float brightness[2];
	int k;

	h2bf_glass_program_set = FALSE;
	if (!halo_custom_fragment_program || !h2bf_glass_marked(glass))
		return FALSE;
	memset(uniforms, 0, sizeof(uniforms));
	memcpy(&uniforms[0][0], g + GLASS_ENVIRONMENT, 3 * sizeof(float));
	memcpy(&uniforms[0][3], g + GLASS_OPACITY, sizeof(float));
	memcpy(&uniforms[1][0], g + GLASS_BLEND_LEFT, 3 * sizeof(float));
	uniforms[1][3] = HALO_ENV_TICK("HALO_H2_GLASS_DEBUG") ? (float)atoi(HALO_ENV_TICK("HALO_H2_GLASS_DEBUG")) : 0.0f;
	memcpy(brightness, g + GLASS_BRIGHTNESS, sizeof(brightness));
	for (k = 0; k < 2; k++)
	{
		memcpy(&uniforms[2 + k][0], g + GLASS_TINT + 12 * k, 3 * sizeof(float));
		uniforms[2 + k][3] = brightness[k];
	}
	memcpy(&uniforms[4][0], g + GLASS_SCALES, 4 * sizeof(float));
	memcpy(&uniforms[5][0], g + GLASS_ILLUMINATION, 3 * sizeof(float));
	uniforms[5][3] = h2bf_glass_facing_earlier() ? 1.0f : 0.0f;
	memcpy(&uniforms[6][0], g + GLASS_SCALES + 16, 2 * sizeof(float));
	uniforms[6][2] = fade < 0.0f ? 0.0f : fade > 1.0f ? 1.0f : fade;
	uniforms[6][3] = h2bf_glass_fog() ? 1.0f : 0.0f;
	halo_custom_fragment_program(h2bf_glass_fragment_source, &uniforms[0][0], 7);
	h2bf_glass_program_set = TRUE;
	return TRUE;
}

/* its illumination map's bitmap tag (NONE: the device's default map; its colour is black then) */
long halo2_glass_pass_illumination_map(void const *glass)
{
	int index;

	memcpy(&index, (unsigned char const *)glass + GLASS_ILLUMINATION_MAP, sizeof(index));
	return (long)index;
}

/* whether the pass draws one side only - default_transparent_one_sided: one_alpha_env, one_alpha_env_illum and the
road signs' glass; a pane of theirs seen from both sides is two surfaces back to back in the level - or both,
default_transparent: two_alpha_env_illum (a rail's or a shop window's single sheet). HALO_H2_GLASS_TWO_SIDED=1: both
for every one, a test */
boolean halo2_glass_pass_one_sided(void const *glass)
{
	static int two_sided = -1;
	int sides = 0;

	if (two_sided < 0)
		two_sided = getenv("HALO_H2_GLASS_TWO_SIDED") != NULL && atoi(getenv("HALO_H2_GLASS_TWO_SIDED")) != 0;
	if (glass)
		memcpy(&sides, (unsigned char const *)glass + GLASS_TWO_SIDED, sizeof(sides));
	return !two_sided && sides != 1;
}

/* (the draw made) the program cleared */
void halo2_glass_pass_clear(void)
{
	if (h2bf_glass_program_set)
	{
		halo_custom_fragment_program(NULL, NULL, 0);
		h2bf_glass_program_set = FALSE;
	}
}

/* (the engine's own glass passes, a device with no programs of its own) the diffuse pass's detail map: none for
Halo 2's glass - that slot keeps its specular map, which is the reflection's alone */
long halo2_glass_detail_map(void const *glass, long detail_map)
{
	return h2bf_glass_marked(glass) ? NONE : detail_map;
}

/* (the plasma passes' fragment programs and the glass pass's, for a device's check that each compiles for it; NULL
past them) */
char const *halo2_plasma_chicago_program_source(int index)
{
	return index == 0 ? h2bf_plasma_fragment_source : index == 1 ? h2bf_plasma_mask_offset_fragment_source :
		index == 2 ? h2bf_glass_fragment_source : NULL;
}

/* ---------- PAD_PROMPTS (bugs.md H-02) */

/* (xinput_sdl.c, a pad's poll) whether its look stick counts as the pad used, for the prompts' device: the engine
counts a button, a trigger or the move stick past 16000 - a player who only turns with the look stick, after the mouse
was nudged (8 counts of motion: a gamescope or Steam Deck touch, a desk bump) or a key pressed, kept the keyboard's
prompts ("Press [E] to drive Ghost", "Hold [E] to swap for") with the pad in the hands. The
look stick past the same 16000 counts too - Halo 2 mode only (its audit M-2: not Halo 3, whose round this is not).
Unproven: the hunt's pad runs never showed a prompt. HALO_H2_PAD_LOOK_PROMPTS=0: as before */
int h2_bugfix1_pad_look_used(int x, int y)
{
	static int on = -1;

	if (on < 0)
		on = h2_bugfix1_switch("PAD_LOOK_PROMPTS");
	if (!on || !halo2_mode_active() || halo3_mode_active())
		return 0;
	return x > 16000 || x < -16000 || y > 16000 || y < -16000;
}

/* ---------- GAME_CLOCK (bugs.md H-06) */

#include "game/game.h"
#include "game/game_engine.h"

/* (h2_engine_stubs.c game_engine_time_left_seconds) the running game's time limit in minutes, 0 none */
long h2_bugfix1_time_limit_minutes(void)
{
	if (!game_engine)
		return 0;
#ifndef HALO_RELEASE
	/* (tests: HALO_H2_TEST_TIME_LIMIT=minutes stands for the gametype's - the hosted test games have none) */
	if (getenv("HALO_H2_TEST_TIME_LIMIT") && atol(getenv("HALO_H2_TEST_TIME_LIMIT")) > 0)
		return atol(getenv("HALO_H2_TEST_TIME_LIMIT"));
#endif
	return (long)game_variant_options_get()->time_limit;
}

/* ---------- FP_VIEW: the first-person view's field of view and view pitch (spec h2/render.md RV-1..RV-4) */

#include "render/render.h"
#include "h2_level_fast.h"

boolean main_menu_is_active(void);

static float h2bf_view_pitch[4];
static float h2bf_view_half_tangent[4];

/* (main.c set_window_camera_values, after this engine set the view; its Halo 3 twin is h3_frame.c's) a Halo 2 level's
first-person view as retail draws it: RV-1/RV-2 the world 50.29 deg high at any width (64.08 x 50.29 at 4:3, 79.68 at
16:9 - this engine's Hor+ view of the units' 70 deg x CE's 0.85 was 48.1 deg high: the world and weapon 1.05x too big); RV-3 the arms and
weapon at the same eye in a narrower view (h2_first_person_weapon_view);
RV-4 the view pitched 4.95 deg above the aim - the reticle 0.092 of the height under the middle -, on foot and
unzoomed (zoomed and seated views: not measured, the pitch left out, INFERRED). The field of view's scale is applied
on a first-person view only (cutscene cameras keep their own). HALO_H2_FP_VIEW=0: as before */
void h2_first_person_view(short local_player_index, boolean first_person, boolean on_foot_unzoomed, float aspect,
	real *vertical_field_of_view, real_vector3d *forward, real_vector3d *up)
{
	static int on = -1;
	float half;

	if (local_player_index < 0 || local_player_index >= 4)
		return;
	h2bf_view_pitch[local_player_index] = 0.0f;
	h2bf_view_half_tangent[local_player_index] = 0.0f;
	if (on < 0)
		on = h2_bugfix1_switch("FP_VIEW");
	if (!on || !first_person || !halo2_mode_active() || halo3_mode_active() || main_menu_is_active() ||
		!h2_player_physics_level_fast() || !vertical_field_of_view || !forward || !up || !(aspect > 0.0f))
	{
		return;
	}
	/* (the vertical tangent 0.46947 = tan(25.145 deg) where this engine's is 0.75 x 0.85 x tan(35 deg) = 0.44638 -
	the CE adjustment of the units' 70 deg; display.field_of_view and zoom scale it as before) */
	half = tanf(0.5f * *vertical_field_of_view) * (0.46947f / 0.44638f);
	/* (hud1, spec h2/render.md RZ-2, RZ-3, RZ-8: a zoom's view - its own field of view per level, moved over the
	update after the press, the aim kept 0.092 of the height under the middle; hud1_zoom.c. HALO_H2_HUD1=0: as before,
	the engine's zoom unpitched) */
	{
		boolean hud1_zoom_view(short local_player_index, float unzoomed_half, float aspect, float *half, float *pitch);
		boolean hud1_zoom_first_person_on_foot(short local_player_index);
		float zoom_half, zoom_pitch;

		if (hud1_zoom_first_person_on_foot(local_player_index) &&
			hud1_zoom_view(local_player_index, on_foot_unzoomed ? half : 0.0f, aspect, &zoom_half, &zoom_pitch))
		{
			float c = cosf(zoom_pitch), s = sinf(zoom_pitch);
			real_vector3d f = *forward, u = *up;

			*vertical_field_of_view = 2.0f * atanf(zoom_half);
			h2bf_view_half_tangent[local_player_index] = zoom_half;
			forward->i = f.i * c + u.i * s, forward->j = f.j * c + u.j * s, forward->k = f.k * c + u.k * s;
			up->i = u.i * c - f.i * s, up->j = u.j * c - f.j * s, up->k = u.k * c - f.k * s;
			h2bf_view_pitch[local_player_index] = zoom_pitch;
			return;
		}
	}
	*vertical_field_of_view = 2.0f * atanf(half);
	h2bf_view_half_tangent[local_player_index] = half;
	if (on_foot_unzoomed)
	{
		float pitch = 4.95f * 0.0174532925f, c = cosf(pitch), s = sinf(pitch);
		real_vector3d f = *forward, u = *up;

		forward->i = f.i * c + u.i * s, forward->j = f.j * c + u.j * s, forward->k = f.k * c + u.k * s;
		up->i = u.i * c - f.i * s, up->j = u.j * c - f.j * s, up->k = u.k * c - f.k * s;
		h2bf_view_pitch[local_player_index] = pitch;
	}
	if (getenv("HALO_H2_FP_VIEW_LOG"))
	{
		static long logged;

		if (logged++ < 10)
			platform_log("h2 fp view: player %d aspect %.3f vertical %.2f deg (across %.2f), camera %.2f deg over the aim",
				(int)local_player_index, aspect, *vertical_field_of_view * 57.29578f, 2.0f * atanf(half * aspect) * 57.29578f,
				h2bf_view_pitch[local_player_index] * 57.29578f);
	}
}

/* (h2_dual_fp.c's pose log) how far this frame's first-person camera is pitched over the aim, radians */
float h2_first_person_camera_pitch(short local_player_index)
{
	return local_player_index >= 0 && local_player_index < 4 ? h2bf_view_pitch[local_player_index] : 0.0f;
}

/* (first_person_weapons.c halo2_first_person_offset) how far the weapon's pose is turned back down about the camera this
frame, radians: Halo 3's (h3_frame.c); Halo 2's none */
float halo2_first_person_view_pitch(short local_player_index)
{
	float h3_first_person_view_pitch(short local_player_index);

	/* (Halo 2: 0 - the weapon goes with the pitched view, as a camera-relative pose: with the pose turned back down
	along the aim every RV-5 box came out 0.06-0.12 of the height too low; drawn with the view they land within
	~0.03 of retail's - work/h2-bugfix1/notes.md, runs/fpb-*) */
	if (halo3_mode_active())
		return h3_first_person_view_pitch(local_player_index);
	return 0.0f;
}

/* (first_person_weapons.c halo2_first_person_offset) Halo 2 draws the arms and weapon in a narrower view than the
world's: 1.123 times the size, by the battle rifle, sniper rifle and shotgun of an Xbox at 640x480 (points matched on
each within 2 pixels). This engine has one view for both, so the pose is drawn in along the camera's forward by as much:
the same picture, the muzzle and its effects with it. A Halo 3 level's is left as it is */
void h2_first_person_weapon_view(struct real_matrix4x3 *matrices, long count)
{
	static real const narrower = 1.123f;
	real_vector3d const *forward = &render.camera.forward;
	real back;
	long n;
	short k;

	if (!h2_rules_level_fast() || halo3_mode_active())
		return;
	for (n = 0; n < count; n++)
	{
		struct real_matrix4x3 *m = &matrices[n];
		real_vector3d *axes[3];

		axes[0] = &m->forward, axes[1] = &m->left, axes[2] = &m->up;
		for (k = 0; k < 3; k++)
		{
			back = dot_product3d(axes[k], forward) * (1.0f / narrower - 1.0f);
			axes[k]->i += forward->i * back, axes[k]->j += forward->j * back, axes[k]->k += forward->k * back;
		}
		back = ((m->position.x - render.camera.position.x) * forward->i + (m->position.y - render.camera.position.y) * forward->j +
			(m->position.z - render.camera.position.z) * forward->k) * (1.0f / narrower - 1.0f);
		m->position.x += forward->i * back, m->position.y += forward->j * back, m->position.z += forward->k * back;
	}
}

/* (h2_hud.c) the reticle's drop in pixels for a view half_height pixels high: where the aim falls under the pitched
view's middle (RV-4: 44 of 480 lines at 4:3) */
short h2_first_person_reticle_pixels(short local_player_index, short half_height)
{
	float pitch = local_player_index >= 0 && local_player_index < 4 ? h2bf_view_pitch[local_player_index] : 0.0f;
	float half = local_player_index >= 0 && local_player_index < 4 ? h2bf_view_half_tangent[local_player_index] : 0.0f;

	if (pitch == 0.0f || half <= 0.0f)
		return 0;
	return (short)floorf(half_height * tanf(pitch) / half + 0.5f);
}

/* ---------- CINEMATIC_SKIP (spec h2/answers.md R8-5) */

/* (player_control.c, a new A press while a cinematic can be skipped) whether Halo 2 lets it skip. R8-5: a new A press
skips the level openings that allow it (01b, 04a's first part, 06a, 06b) - this engine's rule, kept -, but 04a's second
cinematic (c04_intro, the drop, after x04) did not answer A presses every 300 updates for 2000 updates. Built as
measured: on 04a one skip a load (the opening's first part); the drop then plays. How retail tells them apart is not
known (INFERRED, question 21). HALO_H2_SKIP_04A_ONCE=0: every skip window answers, as before */
boolean h2_bugfix1_cinematic_skip_allowed(void)
{
	extern unsigned long halo_map_generation;
	static unsigned long generation = (unsigned long)-1;
	static int skips;
	static int on = -1;
	char const *name;

	if (on < 0)
		on = h2_bugfix1_switch("SKIP_04A_ONCE");
	if (!on || !halo2_mode_active() || halo3_mode_active() || global_scenario_index == NONE)
		return TRUE;
	if (generation != halo_map_generation)
		generation = halo_map_generation, skips = 0;
	name = tag_get_name(global_scenario_index);
	if (!name || !strstr(name, "04a_gasgiant"))
		return TRUE;
	if (skips >= 1)
		return FALSE;
	skips++;
	return TRUE;
}
