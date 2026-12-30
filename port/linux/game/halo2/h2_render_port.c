/*
H2_RENDER_PORT.C

(port) Halo 2 mode's render hooks that need this engine's shader and
render structures: what Project Ark's rasterizer_xbox_environment.c asks
of h2_materials_render.c on a Halo 2 level, called from the fork's own
(port/linux/include/halo2_hooks.h). Nothing here runs on a Halo CE map: no
Halo CE shader carries a Halo 2 material's extension.
*/

#include "cseries.h"
#include "h2_materials.h"
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"
#include <xdk_d3d8.h>
#include <stdlib.h>

boolean halo2_mode_active(void);

/* the environment's lightmap pass on a Halo 2 level: the lightmap as Halo
2's - its bump relative to the flat surface (h2_material_lightmap_program);
with a self-illumination map, the lightmap unbumped, unless its glow is
added after the texture pass as Halo 2 adds it (Ark's h2_glow_added: an
opaque shader of the builder's _h2_material_glow_added_bit). lightmap_ok:
the pass draws the lightmap normally (none missing, the normal modes) */
void halo2_mode_material_lightmap(void const *shader, void *pixel_shader, short self_illumination_map, int alpha_tested,
	int lightmap_ok)
{
	struct pixel_shader_definition *ps = pixel_shader;
	struct h2_material_extension const *extension;
	boolean glow_added;

	if (!halo2_mode_active() || !(extension = h2_material_extension_get(shader)))
		return;
	glow_added = (extension->flags & _h2_material_glow_added_bit) && self_illumination_map != NONE && !alpha_tested;
	if (self_illumination_map != NONE && !glow_added)
		ps->alpha_inputs[4] = 0x20200000;
	if ((self_illumination_map == NONE || glow_added) && lightmap_ok)
		h2_material_lightmap_program(extension, ps, ps->final_combiner_constant_0, alpha_tested ? TRUE : FALSE);
}

/* (rasterizer_xbox_environment.c, the lightmap pass, just before its draw)
display.lighting "max": the lightmap pass's program of its own for the
draws whose pass is Halo 2's bumped one (h2_material_max_lightmap_begin);
a Halo 2 level's alone, not a Halo 3 level's. halo2_mode_material_lightmap_end
after the draw */
void halo2_mode_material_lightmap_max(void const *shader, unsigned long material_color, short self_illumination_map,
	int alpha_tested, int lightmap_ok)
{
	boolean halo3_mode_active(void);
	struct h2_material_extension const *extension;
	boolean glow_added;

	if (!lightmap_ok || !halo2_mode_active() || halo3_mode_active() || !(extension = h2_material_extension_get(shader)))
		return;
	glow_added = (extension->flags & _h2_material_glow_added_bit) && self_illumination_map != NONE && !alpha_tested;
	if (self_illumination_map != NONE && !glow_added)
		return;
	(void)h2_material_max_lightmap_begin(extension, material_color, alpha_tested ? TRUE : FALSE);
}

void halo2_mode_material_lightmap_end(void)
{
	h2_material_max_lightmap_end();
}

/* (rasterizer_xbox_environment.c, the reflection pass) a Halo 2 level's
shader's reflection as Halo 2's (h2_material_reflection_program); FALSE: not
drawn */
boolean halo2_mode_material_reflection(void const *shader, void *pixel_shader)
{
	if (!halo2_mode_active())
		return TRUE;
	return h2_material_reflection_program(h2_material_extension_get(shader), pixel_shader);
}

/* (Halo 2 mode) whether the glow pass after the texture pass runs: Halo 2's
self-illumination passes add the glow map times its colour after the lit
passes, unlit and not times the base map (the template's
multichannel_self_illumination: its channels times their colours, summed,
alpha 1). HALO_H2_GLOW_OLD=1: none, as before (a glow-added material then
shows no glow at all) */
boolean halo2_mode_glow_pass(void)
{
	static int setting = -1;
	boolean halo3_mode_active(void);
	unsigned char h2_rules_level(void);

	if (setting < 0)
		setting = getenv("HALO_H2_GLOW_OLD") == NULL;
	return setting && halo2_mode_active() && !halo3_mode_active() && h2_rules_level();
}

/* (Halo 2 mode) whether a level's material has its glow added by that pass:
the builder's _h2_material_glow_added_bit on an opaque shader that is not
alpha tested - the ones whose lightmap pass leaves the glow out (above) */
boolean halo2_mode_material_glow(void const *shader)
{
	struct h2_material_extension const *extension;

	if (!halo2_mode_glow_pass() || !(extension = h2_material_extension_get(shader)) ||
		!(extension->flags & _h2_material_glow_added_bit))
	{
		return FALSE;
	}
	/* (senv flags at 0x28: alpha tested 1) */
	return !(*(unsigned short const *)((unsigned char const *)shader + 0x28) & 1);
}

/* the environment's specular lightmap pass on a Halo 2 level
(rasterizer_xbox_environment.c's rasterizer_environment_halo2_specular_
lightmap_draw): Halo 2's lightmap specular, a fragment program of its own
(h2_material_specular_program) set for the draw - 0 none (the engine's own
pass, which draws none for a Halo 2 shader), 1 masked by the blend, 2 its
mask in the program, the base map wanted in stage 2 and the blend whole;
and that program taken away after the draw. Halo 2's levels alone: a Halo 3
level's materials carry the same specular flag, and with this pass over them
bgfx drew sunlit metal one to three stops brighter than OpenGL, which never
draws it */
int halo2_mode_material_specular(void const *shader, float bump_scale_u, float bump_scale_v)
{
	boolean halo3_mode_active(void);
	struct h2_material_extension const *extension;

	if (!halo2_mode_active() || halo3_mode_active() || !(extension = h2_material_extension_get(shader)) ||
		!h2_material_specular_wanted(extension))
	{
		return 0;
	}
	return h2_material_specular_program(extension, bump_scale_u, bump_scale_v);
}

void halo2_mode_material_specular_end(void)
{
	(void)h2_material_specular_program(NULL, 1.0f, 1.0f);
}

/* (Halo 3 mode) whether a level's material has its self-illumination added
after the texture pass (rasterizer_xbox_environment.c rasterizer_environment_glow_*):
h3_level.c's opaque materials of _h2_material_glow_added_bit, not alpha
tested - their lightmap pass leaves it out (above). Halo 2 levels' glow_added
materials keep this fork's way (their glow left out of the lightmap pass) */
boolean halo3_mode_material_glow(void const *shader)
{
	boolean halo3_mode_active(void);
	struct h2_material_extension const *extension;
	unsigned short flags;

	if (!halo3_mode_active() || !(extension = h2_material_extension_get(shader)) ||
		!(extension->flags & _h2_material_glow_added_bit))
	{
		return FALSE;
	}
	/* (senv flags at 0x28: alpha tested 1) */
	flags = *(unsigned short const *)((unsigned char const *)shader + 0x28);
	return !(flags & 1);
}

/* the environment's texture pass on a Halo 2 level: its detail maps scaled
along v apart from u (_h2_material_detail_aspect_bit: Halo 2's scales are
two, the beach's sand 128 x 64) - the detail transform's v terms */
void halo2_mode_material_detail_aspect(void const *shader, float *detail_v_scale, float *detail_v_offset)
{
	struct h2_material_extension const *extension;

	if (!halo2_mode_active() || !(extension = h2_material_extension_get(shader)) ||
		!(extension->flags & _h2_material_detail_aspect_bit))
	{
		return;
	}
	*detail_v_scale *= extension->detail_aspect[0];
	*detail_v_offset *= extension->detail_aspect[1];
}

/* and its three details blended by the base map's alpha, as Halo 2's PC
pass does (H2EK lightmap_tex_three_detail_blend: x1 = sat(2 a), x2 = sat(2 a
- 1); d = lerp(lerp(a, b, x1), c, x2); colour 2 base d; alpha the details'
alphas so blended - _h2_material_three_detail_bit), in the normal drawing
mode: Project Ark's own combiners */
void halo2_mode_material_texture_pass(void const *shader, void *pixel_shader, int normal_mode)
{
	struct pixel_shader_definition *ps = pixel_shader;
	struct h2_material_extension const *extension;

	if (!halo2_mode_active() || !normal_mode || !(extension = h2_material_extension_get(shader)) ||
		!(extension->flags & _h2_material_three_detail_bit))
	{
		return;
	}
		ps->combiner_count = 4;
		/* r0.a = sat(2 a), r1.a = sat(2 (a - 1/2)) */
		ps->rgb_inputs[0] = 0;
		ps->rgb_outputs[0] = 0;
		ps->alpha_inputs[0] = PS_COMBINERINPUTS(
			PS_REGISTER_T0 | PS_CHANNEL_ALPHA,
			PS_REGISTER_ONE | PS_CHANNEL_ALPHA,
			PS_REGISTER_T0 | PS_CHANNEL_ALPHA | PS_INPUTMAPPING_HALFBIAS_NORMAL,
			PS_REGISTER_ONE | PS_CHANNEL_ALPHA);
		ps->alpha_outputs[0] = PS_COMBINEROUTPUTS(PS_REGISTER_R0, PS_REGISTER_R1, PS_REGISTER_DISCARD,
			PS_COMBINEROUTPUT_SHIFTLEFT_1);
		/* r0 = lerp(a, b, x1) */
		ps->rgb_inputs[1] = PS_COMBINERINPUTS(
			PS_REGISTER_T2,
			PS_REGISTER_R0 | PS_CHANNEL_ALPHA,
			PS_REGISTER_T1,
			PS_REGISTER_R0 | PS_CHANNEL_ALPHA | PS_INPUTMAPPING_UNSIGNED_INVERT);
		ps->rgb_outputs[1] = PS_COMBINEROUTPUTS(PS_REGISTER_DISCARD, PS_REGISTER_DISCARD, PS_REGISTER_R0,
			PS_COMBINEROUTPUT_IDENTITY);
		ps->alpha_inputs[1] = PS_COMBINERINPUTS(
			PS_REGISTER_T2 | PS_CHANNEL_ALPHA,
			PS_REGISTER_R0 | PS_CHANNEL_ALPHA,
			PS_REGISTER_T1 | PS_CHANNEL_ALPHA,
			PS_REGISTER_R0 | PS_CHANNEL_ALPHA | PS_INPUTMAPPING_UNSIGNED_INVERT);
		ps->alpha_outputs[1] = PS_COMBINEROUTPUTS(PS_REGISTER_DISCARD, PS_REGISTER_DISCARD, PS_REGISTER_R0,
			PS_COMBINEROUTPUT_IDENTITY);
		/* r0 = lerp(r0, c, x2) */
		ps->rgb_inputs[2] = PS_COMBINERINPUTS(
			PS_REGISTER_T3,
			PS_REGISTER_R1 | PS_CHANNEL_ALPHA,
			PS_REGISTER_R0,
			PS_REGISTER_R1 | PS_CHANNEL_ALPHA | PS_INPUTMAPPING_UNSIGNED_INVERT);
		ps->rgb_outputs[2] = PS_COMBINEROUTPUTS(PS_REGISTER_DISCARD, PS_REGISTER_DISCARD, PS_REGISTER_R0,
			PS_COMBINEROUTPUT_IDENTITY);
		ps->alpha_inputs[2] = PS_COMBINERINPUTS(
			PS_REGISTER_T3 | PS_CHANNEL_ALPHA,
			PS_REGISTER_R1 | PS_CHANNEL_ALPHA,
			PS_REGISTER_R0 | PS_CHANNEL_ALPHA,
			PS_REGISTER_R1 | PS_CHANNEL_ALPHA | PS_INPUTMAPPING_UNSIGNED_INVERT);
		ps->alpha_outputs[2] = PS_COMBINEROUTPUTS(PS_REGISTER_DISCARD, PS_REGISTER_DISCARD, PS_REGISTER_R0,
			PS_COMBINEROUTPUT_IDENTITY);
		/* r0 = 2 base d (Halo 2's T0 = 2 T0 R0) */
		ps->rgb_inputs[3] = PS_COMBINERINPUTS(PS_REGISTER_T0, PS_REGISTER_R0, PS_REGISTER_T0, PS_REGISTER_R0);
		ps->rgb_outputs[3] = PS_COMBINEROUTPUTS(PS_REGISTER_DISCARD, PS_REGISTER_DISCARD, PS_REGISTER_R0,
			PS_COMBINEROUTPUT_IDENTITY);
		ps->alpha_inputs[3] = 0;
		ps->alpha_outputs[3] = 0;
		ps->final_combiner_inputs_abcd = 0x0000000C;
		ps->final_combiner_inputs_efg = 0x00001C00;
}

/* (Ark's d3d8_gl.c) the least anisotropy a level's textures are sampled
with: h2_texture_sidecar.c sets it as a Halo 2 level's bitmaps are read full
size (the PC tier, 8; HALO_H2_ANISOTROPY), 0 otherwise; d3d8_gl.c's sampler
takes the larger of it and the player's own (halo2_hooks.h) */
int halo_texture_anisotropy_floor;
