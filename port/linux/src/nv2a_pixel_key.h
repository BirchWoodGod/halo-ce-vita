/*
NV2A_PIXEL_KEY.H

The pixel shader key (xgpu.h), by itself: what the shader key lists'
reader and writer need of it (xgpu_shader_keys.c), and their host test
(port/linux/tests/shader_keys_test.c) with them. DWORD and D3DRS_PS_MAX
come from the includer.
*/

#ifndef __HALO_LINUX_NV2A_PIXEL_KEY_H
#define __HALO_LINUX_NV2A_PIXEL_KEY_H

/* everything a translated pixel shader depends on; the GLSL program cache
is keyed by these bytes. A field added here needs a slot of its own in the
shader key lists (xgpu_shader_keys.c, port/assets/shaders/README.md) */
struct nv2a_pixel_shader_key
{
	DWORD combiner_state[D3DRS_PS_MAX];
	/* D3DRS_PSTEXTUREMODES lies past D3DRS_PS_MAX */
	DWORD texture_modes;
	unsigned char sampler_type[4];
	unsigned char alpha_kill[4];
	/* D3DTSS_COLORSIGN: channels (bit 0 alpha ... bit 3 blue, as
	D3DTSIGN_*) that hold signed data in an unsigned texture format */
	unsigned char color_sign[4];
	/* D3DCMP_* function for the alpha test, or 0 when disabled */
	unsigned long alpha_test_function;
	unsigned char fog_enable;
	unsigned char fog_table_mode;
	/* inside a visibility test: count the samples that pass (Android) */
	unsigned char count_samples;
	/* a high-res HUD meter (hud_hires.h) drawn with the meter's blend (the
	destination kept by the source's alpha): that alpha is eased to 1 by the
	coverage texture 0's green holds, so that the meter darkens what is
	behind it only where it covers it (the Xbox's point-sampled meters stop
	at their texels' edges; filtered ones have a fringe of faint texels) */
	unsigned char coverage_alpha;
	/* a model lighting program's draw lit for each pixel
	(display.per_pixel_lighting): nv2a_vertex_lighting's lights, or 0 for
	the diffuse color the vertex shader computed */
	unsigned char per_pixel_lighting;
	/* drawn into a multisampled target (display.anti_aliasing's
	multisampling), its samples a pixel: the alpha test covers samples in
	proportion to how far alpha is past the reference, not all of the pixel
	or none of it, so that cut-out edges (foliage, grates) are smoothed too */
	unsigned char alpha_test_samples;
	/* Discrete meter thresholds in texture 0's red are read at level zero,
	without filtering. Coverage/brightness still use the filtered lookup. */
	unsigned char point_threshold;
	/* a model lighting program's draw the Light effects light
	(plasma_model_shader.c): their falloff and walls in model_lighting */
	unsigned char plasma_model;
	/* MCC environment lightmap pass only; part of the compiled shader key. */
	unsigned char mcc_bump_attenuation;
	/* display.hdr: a glow the game draws in [0, 1] though it stands for
	light, brightened past white toward its ceiling (xgpu_tone_map.h's
	_xgpu_hdr_tag_*, 0 for a draw left as it is: d3d8_gl.c's hdr_draw_tag) */
	unsigned char hdr;
	/* texture 0 is the high-res text's atlas of distance fields
	(text_hires.h, text_hires_atlas_fields): its texel is read as white, its
	alpha the coverage of the glyph's edge, the median of red, green and blue
	at 0.5, smoothed over one pixel of the screen (XGPU_TEXT_FIELD_RANGE) */
	unsigned char text_fields;
	/* a model lighting program's draw lit for each pixel with an OpenSauce
	map's model shader extensions (opensauce_shader_extensions.h): its parts
	(_opensauce_model_*_bit), the normal maps bending the normal the lights
	and the reflection see, the specular color map tinting the reflection and
	the specular lighting added (model_lighting) */
	unsigned char opensauce_model;
	/* an environment shader's lightmap draw from a BSP's three directional
	lightmaps (opensauce_shader_extensions.h): bit 4 for them, bit 0 bent by
	the bump map (opensauce_lightmap) */
	unsigned char opensauce_lightmap;
};

#endif
