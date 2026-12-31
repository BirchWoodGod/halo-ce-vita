/*
H2_SUN_SHADOWS.H

display.lighting "max" on a Halo 2 level, with bgfx's device: the sun's
shadow map (the device's half: port/linux/src/h2_sun_shadows_bgfx.inl).

Each frame of one view, two cascades are fitted around the camera's view
(spheres, steady as the view turns, moved by whole texels), from the
level's sun (h2_shadows_level_sun: its sky's light, or the lightmap's
incident directions averaged where they are most directional). The
objects in view (vehicles, bipeds, scenery) are drawn into one depth
texture of each, the level's surfaces into another. Each opaque object
and level draw is then shaded where an object's shadow falls and the
level's does not: the level's own shade from the sun is the lightmap's
already, so it is not darkened twice; a face turned from the sun takes
none. Halo 2's projected object shadows stay at the default; at Max an
object the map covers casts none (faded at its edge). An object the sun
does not light (its own lighting's shadow more than 60 degrees from the
sun's: indoors, under a lamp) stays out of the map and keeps its
projected shadow, in its own direction. In a network game
no object is shaded below display.lighting_unit_floor. Not in split
screen, on a Halo 3 level, with OpenGL or with halo2.shadows "stencil". Drawing only: nothing the game
keeps or sends changes.

HALO_H2_MAX_SUN_SHADOWS=0: none at "max" (Halo 2's projected ones there);
1: these whatever display.lighting is. Tuning:
HALO_H2_MAX_SUN_SHADOWS_SIZE (2048, each cascade's side),
HALO_H2_MAX_SUN_SHADOWS_NEAR (12, the first cascade's reach, world units),
HALO_H2_MAX_SUN_SHADOWS_FAR (56, the second's), HALO_H2_MAX_SUN_SHADOWS_BACK
(80, how far toward the sun casters are taken), HALO_H2_MAX_SUN_SHADOWS_STRENGTH
(0.6, the share of the light taken) and HALO_H2_MAX_SUN_SHADOWS_BIAS (1,
the offsets' scale against acne); HALO_H2_MAX_SUN_SHADOWS_DEBUG=1 draws the
shade's terms in color.
*/

#ifndef __H2_SUN_SHADOWS_H
#define __H2_SUN_SHADOWS_H

#include "cseries.h"

struct render_camera;
struct render_lighting;

/* (render.c, a view begun, before its objects) the frame's cascades set up
for the primary view of one window, if they are wanted */
void h2_sun_shadows_begin(struct render_camera const *camera, int primary);

/* (render.c and render_objects.c) the opaque passes cast into the map, and
take its shade, while kind is set: 1 the objects' (the first-person
weapon's not), 2 the level's lightmap pass; 0 none */
enum
{
	_h2_sun_shadows_none,
	_h2_sun_shadows_objects,
	_h2_sun_shadows_level,

	/* (the shade's values handed to the device) */
	H2_SUN_SHADOWS_UNIFORMS = 9
};
void h2_sun_shadows_cast(int kind);

/* (render_objects.c, around an object's draw in the objects' pass, its
lighting) an object the level's sun does not light (its own lighting's shadow falls
another way: a room lit by a lamp) neither casts into the map nor takes
its shade; begin hands back the pass's kind for end. Its projected shadow,
in its own direction, is drawn instead */
boolean h2_sun_shadows_in_sun(struct render_lighting const *lighting);
int h2_sun_shadows_object_begin(struct render_lighting const *lighting);
void h2_sun_shadows_object_end(int casting);

/* (h2_shadows.c) an object's projected shadow's share, 0 where the map
covers it to 1 past it (1 for an object the sun does not light) */
float h2_sun_shadows_projected_share(long object_index, struct render_lighting const *lighting);

#endif
