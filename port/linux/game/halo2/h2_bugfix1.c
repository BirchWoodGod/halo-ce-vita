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

#include <stdlib.h>
#include <string.h>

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

/* ---------- PLASMA_PASS: Halo 2's plasma passes on the PC's GL device (bugs.md R-04: the energy sword's blade)

MCC/H2EK-DERIVED STAND-IN (the coordinator's ruling on the h2-bugfix1 audit): these programs are the owner's own
Project Ark code (0ee6e75e0 / 60f6009cd, October 2026), whose rules were read from the H2EK shader-pass text AND MCC's
shared.map shader blocks - MCC is not an allowed reference for this project's clean-room rounds. Kept as a stand-in,
its own switch HALO_H2_PLASMA_PASS (default on, =0 the multiplied maps as B.2), until the spec writer derives the
plasma pass rules from the Xbox referee (work/spec/h2/questions.md 19). */

/* (h2-bugfix1) h2_level.c makes each Halo 2 plasma shader (plasma_pass_fill, plasma_mask_offset_fill) a transparent
chicago shader flagged for "the PC's program that draws the pass itself" (extra flag 14 plasma_alpha, 15
plasma_mask_offset; plasma_shader_write's layout in the maps' padding) - but the device's side of it, the two
fragment programs and their uniforms, was never brought into this tree (it lives on the Project Ark line,
b2e0f4e4d / 60f6009cd, written for this port in October): the chicago's own combiner drew the maps multiplied,
the "dim glow" plasma_shader_write warns of - and the sword's blade, whose noises multiplied come to almost
nothing, was not seen at all (04a/04b: the hilt in an empty hand; with HALO_H2_PLASMA_GLOW=1, the Vita's
stand-in glow, the blade is where it should be). The programs below are those passes' combiner texts (H2EK
shader_passes\transparent\plasma_alpha, plasma_mask_offset) as that commit wrote them, set for one chicago draw
(halo2_plasma_chicago_program_set, from the chicago case of rasterizer_xbox_transparent_geometry.c) and cleared
after it (halo2_plasma_chicago_program_clear). HALO_H2_PLASMA_PASS=0 (or HALO_H2_PLASMA_PASS_OFF=1, the old
name): the multiplied maps, as before. HALO_H2_PLASMA_DEBUG=n: the programs' debug views */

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
tex0 noise a, tex1 noise b, tex2 the alpha map; h2u[1..3] the colours medium, wide, sharp, h2u[4] fade_bias, the
perpendicular brightness, a debug view (h2u[0] the viewport, d3d8_gl.c's) */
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
	"	float d0a = h2u[4].y;\n"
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

/* (plasma_mask_offset, H2EK shader_passes\transparent\plasma_mask_offset; the energy sword's blade, the Jackal shield,
the Spectre's window shield; its reads unsigned):
  C0 = {0, 0, factor2}, C0a = factor1
  R0 = INVERT(C0a) T2a + C0a T0a; R0a = INVERT(C0b) 1/2 + C0b T1a
  R0 = T3a 1/2 + INVERT(T3a) R0; R0a = T3a 1/2 + INVERT(T3a) R0a   (no plasma where the mask's alpha is)
  R0 = R0 - HALF_BIAS(R0a); R0a = R0a - HALF_BIAS(R0b)
  R0a = 4 (R0a^2 mux R0b^2)                                        basic plasma
  R0a = 0 mux EXPAND(R0a)^2                                        sharpened
  T3 = T3 tint; R0 = INVERT(T3a) glow; R0a = R0a + R0a INVERT(R0a)   dulled, the mask's colour tinted
  R0 = R0a T3 + R0
  SRCCOLOR = R0 brightness, SRCALPHA = 0, added.
tex0 noise 1, tex1 noise 2, tex2 the offset map, tex3 the mask; h2u[1] the tint, h2u[2] the glow, h2u[3] factor1,
factor2, the brightness, a debug view */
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
	"uniform vec4 h2u[4];\n"
	"void main()\n"
	"{\n"
	"	vec4 t0 = texture(tex0, xT0.xy * texture_scale[0].xy);\n"
	"	vec4 t1 = texture(tex1, xT1.xy * texture_scale[1].xy);\n"
	"	vec4 t2 = texture(tex2, xT2.xy * texture_scale[2].xy);\n"
	"	vec4 t3 = texture(tex3, xT3.xy * texture_scale[3].xy);\n"
	"	float f1 = h2u[3].x, f2 = h2u[3].y;\n"
	"	vec3 r0 = vec3((1.0 - f1) * t2.a + f1 * t0.a);\n"
	"	float r0a = (1.0 - f2) * 0.5 + f2 * t1.a;\n"
	"	r0 = vec3(t3.a * 0.5) + (1.0 - t3.a) * r0;\n"
	"	r0a = t3.a * 0.5 + (1.0 - t3.a) * r0a;\n"
	"	vec3 n0 = clamp(r0 - (r0a - 0.5), -1.0, 1.0);\n"
	"	float n0a = clamp(r0a - (r0.b - 0.5), -1.0, 1.0);\n"
	"	float ua = clamp(n0a, 0.0, 1.0), ub = clamp(n0.b, 0.0, 1.0);\n"
	"	float basic = clamp(4.0 * (ua < 0.5 ? ua * ua : ub * ub), -1.0, 1.0);\n"
	"	float e = 2.0 * clamp(basic, 0.0, 1.0) - 1.0;\n"
	"	float s1 = basic < 0.5 ? 0.0 : e * e;\n"
	"	vec3 tinted = t3.rgb * h2u[1].rgb;\n"
	"	vec3 glow = (1.0 - t3.a) * h2u[2].rgb;\n"
	"	float dull = clamp(s1 + s1 * (1.0 - s1), 0.0, 1.0);\n"
	"	vec3 c = clamp(dull * tinted + glow, 0.0, 1.0) * h2u[3].z;\n"
	"	if (h2u[3].w > 4.5) { fragment_color = vec4(t3.rgb, 1.0); return; }\n"
	"	if (h2u[3].w > 3.5) { fragment_color = vec4(t3.aaa, 1.0); return; }\n"
	"	if (h2u[3].w > 2.5) { fragment_color = vec4(t2.aaa, 1.0); return; }\n"
	"	if (h2u[3].w > 1.5) { fragment_color = vec4(vec3(basic), 1.0); return; }\n"
	"	if (h2u[3].w > 0.5) { fragment_color = vec4(t0.aaa, 1.0); return; }\n"
	"	fragment_color = vec4(c, 0.0);\n"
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
	if (shape <= 0 || shape > 11 || period <= 0.0f || rate <= 0.0f || getenv("HALO_H2_PLASMA_STILL"))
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

/* a live value: low to high by the periodic function of time */
static float h2bf_plasma_live_value(float low, float high, float shape, float period, float rate, real time)
{
	short type = (short)(shape + 0.5f);
	float v;

	if (type <= 0 || type > 11 || period <= 0.0f || rate <= 0.0f || getenv("HALO_H2_PLASMA_STILL"))
		return low;
	v = (type & 1) && type >= 3 && type <= 7 ? 0.0f : periodic_function_evaluate(type, time * rate / period);
	v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
	return low + (high - low) * v;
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
	unsigned char const *map0, *map1;
	int k;

	if (on < 0)
		on = h2_bugfix1_switch("PLASMA_PASS") && !getenv("HALO_H2_PLASMA_PASS_OFF");
	h2bf_plasma_program_set = FALSE;
	if (!on || !(extra_flags & ((1 << 14) | (1 << 15))) || !halo_custom_fragment_program || !maps ||
		!halo2_mode_active() || halo3_mode_active() || maps->count < (mask_offset ? 4 : 3))
	{
		return;
	}
	time = global_frame_parameters.game_time_sec;
	debug = getenv("HALO_H2_PLASMA_DEBUG") ? (float)atoi(getenv("HALO_H2_PLASMA_DEBUG")) : 0.0f;
	map0 = TAG_BLOCK_GET_ELEMENT(maps, 0, struct h2bf_chicago_map)->bytes;
	map1 = TAG_BLOCK_GET_ELEMENT(maps, 1, struct h2bf_chicago_map)->bytes;
	memset(uniforms, 0, sizeof(uniforms));
	if (mask_offset)
	{
		float factor[2][5], brightness;

		memcpy(&factor[0][0], map0 + 0x44, 4 * sizeof(float));
		memcpy(&factor[0][4], map1 + 0x38, sizeof(float));
		memcpy(&factor[1][0], map1 + 0x3C, 5 * sizeof(float));
		memcpy(&brightness, map1 + 0x50, sizeof(float));
		h2bf_plasma_live_colour(TAG_BLOCK_GET_ELEMENT(maps, 2, struct h2bf_chicago_map)->bytes, time, &uniforms[0][0]);
		h2bf_plasma_live_colour(TAG_BLOCK_GET_ELEMENT(maps, 3, struct h2bf_chicago_map)->bytes, time, &uniforms[1][0]);
		uniforms[2][0] = h2bf_plasma_live_value(factor[0][0], factor[0][1], factor[0][2], factor[0][3], factor[0][4], time);
		uniforms[2][1] = h2bf_plasma_live_value(factor[1][0], factor[1][1], factor[1][2], factor[1][3], factor[1][4], time);
		uniforms[2][2] = brightness;
		uniforms[2][3] = debug;
		halo_custom_fragment_program(h2bf_plasma_mask_offset_fragment_source, &uniforms[0][0], 3);
	}
	else
	{
		for (k = 0; k < 3; k++)
			h2bf_plasma_live_colour(TAG_BLOCK_GET_ELEMENT(maps, k, struct h2bf_chicago_map)->bytes, time, &uniforms[k][0]);
		memcpy(&uniforms[3][0], map0 + 0x38, 2 * sizeof(float));
		uniforms[3][2] = debug;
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
