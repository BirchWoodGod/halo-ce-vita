/*
H2_SHADOWS.H

Objects' shadows on a converted Halo 2 level (h2_level.c builds the level).

This engine's own shadows (the Xbox's): each object big enough on screen is
drawn from its shadow direction into a small texture (render_objects.c
render_object_shadow_begin, rasterizer_xbox_shadows.c), which is then laid
over the level's surfaces under it (structure_render_shadow), darkening
them by the object's shadow colour - its lighting's: the lightmap's light
under it, its incident direction (the sun's side, in sun) the shadow's.

On a Halo 2 level none were drawn, for two reasons:
- the surfaces under a small object were looked for through the collision
  leaves' surface references, and a converted level's leaves have none
  (structure_visibility.c now looks through the clusters there);
- Halo 2's object shaders are converted as model shaders that are not
  alpha tested, whose shadow draw (rasterizer_xbox_shadows.c) reads no
  texture, its alpha 0: the alpha test the shadow texture keeps dropped
  every pixel (here the test is off for them).

Tiers (HALO_H2_SHADOWS, config.toml's halo2.shadows; live):
- off: no objects' shadows on a Halo 2 level;
- cheap: this engine's shadows as the Xbox draws them (the shadow's
  direction the lightmap's incident one, at least 45 degrees up, softened
  once): the Vita's, when it takes them;
- full (the desktop's default): as Halo 2 casts them - from the level's
  sun (its direction found once a level, the lightmap's incident
  directions averaged where they are most directional), as long as the
  sun's height makes them, softer and darker in sun, fading in shade;
- stencil: the full tier's casters, directions and colors, each shadow a
  volume counted in the stencil instead of a projected texture: a look to
  try, never the default (h2_stencil_shadows.h; computers with bgfx only,
  "full" elsewhere).
The Vita, its null build and Android default to off.
*/

#ifndef __H2_SHADOWS_H
#define __H2_SHADOWS_H

#include "cseries.h"

struct render_lighting;

enum
{
	_h2_shadows_off,
	_h2_shadows_cheap,
	_h2_shadows_full,
	_h2_shadows_stencil,
	NUMBER_OF_H2_SHADOWS_TIERS
};

/* the tier the setting asks for (whatever the level) */
short h2_shadows_tier(void);

/* whether the level loaded is a converted Halo 2 level */
boolean h2_shadows_level(void);

/* the tier in force: off on a Halo CE map (its shadows its own) */
short h2_shadows_active(void);

/* (render_objects.c, a Halo 2 level) a view's shadows begun: the objects
drawn in it ranked, four at most to cast one (h2_shadows.c); then each
object's share of its shadow, 0 none to 1 whole - its place among the four
and its distance's fade; in split screen too (HALO_H2_SPLIT_SCREEN_SHADOWS=0: none, as the Xbox) */
void h2_shadows_view_begin(long const *object_indices, short object_count, float (*object_pixels)(long object_index),
	unsigned char (*object_is_first_person)(long object_index));
float h2_shadows_view_alpha(long object_index, struct render_lighting const *lighting);

/* (h2_weapons.c, as a level loads) the distance a loaded definition's
shadow begins to fade at, from its Halo 2 model's tag; none below 0 */
void h2_shadows_fade_set(long definition_index, float start);

/* whether Halo 2's own rules for its objects' shadows are in force: four
a view, faded by distance (the full and stencil tiers) */
boolean h2_shadows_retail_rules(void);

/* (object_lights.c, an object's lighting made) on a Halo 2 level with
Halo 2's rules, its shadow's direction as Halo 2's: the lightmap's
incident direction at it (toward the light) turned down, z at most -0.75 */
void h2_shadows_retail_direction(float shadow_vector[3], float const incident[3]);

/* whether a Halo 2 level's shadows are the sun's, darker and softer:
display.lighting "max" (the LIGHTING row's), or HALO_H2_SUN_SHADOWS=1, with
the full tier in force. Their direction stays Halo 2's (the lightmap's under
each object) unless HALO_H2_SHADOW_DIRECTION_OLD=1, which casts them from
the level's sun as before. Off by default */
boolean h2_shadows_sun(void);

/* (rasterizer_xbox_shadows.c) the sun shadows' extra softening: the scale
of the two wider passes, 0 for none (h2_shadows_softness where they are on) */
float h2_shadows_sun_softness(void);

/* (render_objects.c, full tier) an object's shadow: its direction (unit,
down) and its colour, given its lighting's (shadow_vector, shadow_color:
the lightmap's light under it); FALSE: left as they are */
boolean h2_shadows_object(float shadow_vector[3], float shadow_color[3]);

/* (h2_level.c, as a level is built) the level's sun from its Halo 2 map:
its scenario's first sky's first light's direction (yaw and pitch, in
radians: Zanzibar's 168 and 36 degrees); FALSE if it has none */
struct h2_cache;
boolean h2_shadows_sun_from_cache(struct h2_cache *cache, float *yaw, float *pitch);
boolean h2_shadows_sun_get(real_vector3d *toward);
/* (h2_sun_shadows.c) the level's sun, toward it, unit: its sky's light,
else the lightmap's incident directions averaged (found once a structure);
FALSE: neither */
boolean h2_shadows_level_sun(real_vector3d *toward);

/* the level cache's header words the sun is kept in (h2_level.c writes
them; a level made before they were is given them from its map once, by
h2_shadows_level_resolved) */
enum
{
	H2_SHADOWS_HEADER_SUN = 0x720,  /* 'sun ' (yaw, pitch follow) or 'none' */
	H2_SHADOWS_HEADER_YAW = 0x724,
	H2_SHADOWS_HEADER_PITCH = 0x728,
	/* (0x730: the tag cache room the level needs, 0x734 its sceneries' model
	detail - h2_level.c) */
};

/* (h2_level.c, as a level is resolved for loading - a level file or one with
none) the level's sun, read from its MCC map's sky (level_path, the level
file, is not read: a level with no file passes NULL) */
void h2_shadows_level_resolved(char const *maps_directory, char const *name, char const *level_path);

/* (rasterizer_xbox_shadows.c, full tier) the softening's width, a scale
of its own (HALO_H2_SHADOW_SOFTNESS, 1 the default) */
float h2_shadows_softness(void);

/* (full tier) how much darker than this engine's a shadow is: its colour's
darkening scaled (HALO_H2_SHADOW_DARKNESS, 1.35 the default) */
float h2_shadows_darkness(void);


#endif
