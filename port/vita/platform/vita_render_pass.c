/*
VITA_RENDER_PASS.C

The render pass each draw is recorded in (halo_render_phase: the numbers of
include/vita_render_pass.h), for the Direct3D device's direct draw packets
per pass (d3d8_gxm.c HALO_DIRECT) and its GPU census: the render's passes are
wrapped at the link (port/vita/build.py RENDER_PASS_WRAPPED) and each sets
the phase while it runs, the one it interrupted back after it (the innermost
wins: the decals and the transparent geometry are drawn from inside the
structure's and the objects' passes). Nothing else is changed. A
--vita-frame-split build leaves this file out: its own wrappers of the same
functions set the phase (vita_frame_split.c).
*/

#include "vita_render_pass.h"

typedef unsigned char boolean;

#define PASS_VOID(name, pass, parameters, arguments) \
	void __real_##name parameters; \
	void __wrap_##name parameters \
	{ \
		int saved = halo_render_phase; \
		halo_render_phase = (pass); \
		__real_##name arguments; \
		halo_render_phase = saved; \
	}

PASS_VOID(render_sky, VITA_PASS_SKY, (void), ())
PASS_VOID(structure_render_lightmaps, VITA_PASS_LIGHTMAPS, (void), ())
PASS_VOID(structure_render_diffuse_texture, VITA_PASS_DIFFUSE, (void), ())
PASS_VOID(lights_render_diffuse, VITA_PASS_LIGHTS_DIFFUSE, (void), ())
PASS_VOID(structure_render_specular_lightmaps, VITA_PASS_SPECULAR_LIGHTMAPS, (void), ())
PASS_VOID(lights_render_specular, VITA_PASS_LIGHTS_SPECULAR, (void), ())
PASS_VOID(structure_render_reflections, VITA_PASS_REFLECTIONS, (void), ())
PASS_VOID(structure_render_transparent_geometry, VITA_PASS_STRUCTURE_TRANSPARENT, (void), ())
PASS_VOID(structure_render_fog, VITA_PASS_FOG, (void), ())
PASS_VOID(render_objects, VITA_PASS_OBJECTS, (void), ())
PASS_VOID(render_object_shadows, VITA_PASS_SHADOWS, (void), ())
PASS_VOID(render_particles, VITA_PASS_PARTICLES, (void), ())
PASS_VOID(particle_systems_render, VITA_PASS_PARTICLE_SYSTEMS, (void), ())
PASS_VOID(weather_particle_systems_render, VITA_PASS_WEATHER, (void), ())
PASS_VOID(render_contrails_normal, VITA_PASS_CONTRAILS, (void), ())
PASS_VOID(rasterizer_decals_draw, VITA_PASS_DECALS, (short cluster), (cluster))
PASS_VOID(structure_render_detail_objects, VITA_PASS_DETAIL_OBJECTS, (void), ())
PASS_VOID(rasterizer_lens_flares_draw, VITA_PASS_FLARES, (void), ())
PASS_VOID(interface_draw_screen, VITA_PASS_INTERFACE, (void), ())

/* (the water's pass of the transparent geometry has a phase of its own) */
void __real_rasterizer_transparent_geometry_draw(boolean water);
void __wrap_rasterizer_transparent_geometry_draw(boolean water)
{
	int saved = halo_render_phase;

	halo_render_phase = water ? VITA_PASS_WATER : VITA_PASS_TRANSPARENT;
	__real_rasterizer_transparent_geometry_draw(water);
	halo_render_phase = saved;
}
