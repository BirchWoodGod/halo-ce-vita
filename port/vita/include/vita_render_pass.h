/*
VITA_RENDER_PASS.H

The render pass a draw is recorded in: halo_render_phase (vita_glue.c),
which the Direct3D device writes into every record (d3d8_gxm.c: the direct
draw packets per pass, HALO_DIRECT, the GPU census, the fill statistics).
The render's passes (render.c and the rasterizer's) are wrapped at the link
and each sets it while it runs, the innermost winning: by
platform/vita_render_pass.c, or by platform/vita_frame_split.c's wrappers in
a --vita-frame-split build (port/vita/build.py RENDER_PASS_WRAPPED). The
numbers are the frame split's passes' (its _split_visibility first), so the
census's and the frame split's logs name the same passes.
*/

#ifndef __VITA_RENDER_PASS_H
#define __VITA_RENDER_PASS_H

enum
{
	VITA_PASS_OTHER = 0,
	VITA_PASS_VISIBILITY = 1,
	VITA_PASS_SKY,
	VITA_PASS_LIGHTS_PREPROCESS,
	VITA_PASS_STRUCTURE_PREPROCESS,
	VITA_PASS_LIGHTMAPS,
	VITA_PASS_DIFFUSE,
	VITA_PASS_LIGHTS_DIFFUSE,
	VITA_PASS_SPECULAR_LIGHTMAPS,
	VITA_PASS_LIGHTS_SPECULAR,
	VITA_PASS_REFLECTIONS,
	VITA_PASS_STRUCTURE_TRANSPARENT,
	VITA_PASS_FOG,
	VITA_PASS_OBJECTS,
	VITA_PASS_SHADOWS,
	VITA_PASS_PARTICLES,
	VITA_PASS_PARTICLE_SYSTEMS,
	VITA_PASS_WEATHER,
	VITA_PASS_CONTRAILS,
	VITA_PASS_TRANSPARENT,
	VITA_PASS_DECALS,
	VITA_PASS_DETAIL_OBJECTS,
	VITA_PASS_FLARES,
	VITA_PASS_INTERFACE,
	VITA_PASS_UI_WIDGETS,
	/* (the transparent geometry's water pass) */
	VITA_PASS_WATER = 40,
};

extern int halo_render_phase;

#endif
