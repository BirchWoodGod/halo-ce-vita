/*
H3_WATER.H

port: Halo 3's water volumes on a Halo 3 level (the structure design tag's
water instances: Valhalla's river and pools). Halo CE's water is a fog plane
a cluster names (scenario.c); Halo 3's is a list of convex volumes, each a
set of planes with one or more facing up (its surface), a flow direction and
a slope angle. h3_level.c reads them when it makes the level; the engine's
own water queries (scenario_location_water_depth, _underwater, the media
test of collisions.c) ask here first on a Halo 3 level, so everything that
already reacts to Halo CE's water - a vehicle's mass points' buoyancy and
drag (physics.c), a grenade's water gravity (projectiles.c), an underwater
sound or effect, an actor's "underwater" - reacts to Halo 3's.

Switches: HALO_H3_WATER=0 (no water: before), HALO_H3_WATER_LOG=1 (the
volumes read, and each biped's wading every second), HALO_H3_WATER_WADE=k (a
wading biped's speed scale at full depth: 1 - k; default 0.35, 0 none),
HALO_H3_WATER_SINK=v (a biped under the water sinks at most v world units
a second; default 1, 0 none). The wade and the sink are choices, not values
from the map.

The current (h3_water_current): each volume's flow direction times
HALO_H3_WATER_CURRENT (0.5 wu/s), times 1 + HALO_H3_WATER_RAPID (4) x the
sine of its slope angle (Valhalla's rapid: 1.9 wu/s) - speeds are choices:
the map has a direction and an angle only. A biped wading takes up to
HALO_H3_WATER_BIPED_CURRENT (0.6) of it by its depth; a vehicle is dragged
toward it by its own water friction; a loose item by its drag.
Vehicles (HALO_H3_WATER_VEHICLES=0: the stand-in's values): each kind's
buoyancy and water drag from Halo 3's data - its physics model's hull
(mass, the shapes' volume and size: its density against the water
material's 1000 kg/m^3, or its own water density's flotation ratio) and the
water material's drag k and e - written into its made physics tag.
Items: flotation by their Halo 3 water density (the flotation ratios), drag
HALO_H3_WATER_ITEM_DRAG (0.06 a tick, a choice) and the current.
Ripples: rings for steps, wakes and splashes, drawn by the water pass.
Splashes: Halo 3's own (below); HALO_H3_WATER_SPLASHES=0 none,
HALO_H3_WATER_ROLL_SPEED (6) the tyre speed that is effect A 1,
HALO_H3_WATER_SPRAY_GAIN (1, rasterizer_xbox_water.c) the intensities'
share. Under the water: HALO_H3_WATER_UNDER_FOG (0.5), _UNDER_TINT (0.25).
Tests: HALO_H3_WATER_PLACE, _ITEM, _PITCH, HALO_H3_WATER_SHOTS (h3_water.c).
*/

#ifndef __H3_WATER_H
#define __H3_WATER_H

#include "cseries.h"

enum
{
	H3_WATER_MAXIMUM_VOLUMES = 64,
	H3_WATER_MAXIMUM_PLANES = 12,
};

/* (the level's make) no volumes: a new level's list begun */
void h3_water_begin(void);

/* (the level's make) a volume: its planes (i j k d: inside where i x + j y +
k z <= d), its debug triangles' bounds (lo, hi; NULL: none), its flow
direction and slope angle (radians); FALSE if the list is full */
boolean h3_water_add(
	float const (*planes)[4],
	long plane_count,
	float const *lo,
	float const *hi,
	float const flow[3],
	float angle);

/* (the level's make, it made) the list begun is the level's */
void h3_water_commit(void);

/* the volumes the level has (0: none, or not a Halo 3 level) */
long h3_water_volume_count(void);

/* the water's depth at a point (positive under the surface, negative above
it, over a volume's footprint); FALSE if it is over none (and no Halo 3
water: not a Halo 3 level, HALO_H3_WATER=0) */
boolean h3_water_depth(
	float const point[3],
	float *depth);

/* (scenario.c) Halo CE's answers made Halo 3's on a Halo 3 level with
water: the depth (REAL_MIN outside every volume) and underwater */
real h3_water_depth_override(
	void const *point,
	real ce_depth);
boolean h3_water_underwater_override(
	void const *point,
	boolean ce_underwater);

/* (collisions.c) a vector from point through the water's surface: its t
(0..1 along vector, before *t), the surface's plane facing where it came
from; FALSE if it does not cross one (or is not a Halo 3 level) */
boolean h3_water_surface_crossing(
	void const *point,
	void const *vector,
	real *t,
	void *plane);

/* (bipeds.c) a player-physics biped's desired movement in a tick, slowed
when it wades (real_vector3d) */
void h3_water_biped_movement(
	long biped_index,
	void *movement);

/* (the level's make) an object's Halo 3 water density (its object
definition's 0x1B: 0 default, 1 super floater .. 5 super sinker, 6 none) by
its tag's name; the globals' water material's flotation ratios (super
floater .. super sinker) and drag (k, q, e) */
void h3_water_density_add(
	char const *name,
	int density);
void h3_water_material_set(
	float const flotation[5],
	float const drag[3]);

/* the current at a point: its velocity (world units a second; the volume's
flow direction times HALO_H3_WATER_CURRENT, more on a sloping volume) and
the depth there; FALSE over no volume */
boolean h3_water_current(
	float const point[3],
	float current[3],
	float *depth);

/* (rasterizer_xbox_water.c) the ripples nearest the camera, at most
maximum (16): x y, age in seconds, strength each (zeros past the count);
parameters their speed, width, fade a second and wave number. The count */
long h3_water_ripples(
	real camera_x,
	real camera_y,
	float ripples[][4],
	long maximum,
	float parameters[4]);

/* Halo 3's water splashes, read when the level is made from the map's own
tags: the material effects' water entries (the "water" material's effect for
a footstep, a tyre rolling, a bullet's impact, ...) - each a render water
ripple (rwrd: Halo 3's ripple buffer's stamp) and particle systems (their
emitters' properties as Halo 3's functions, their movement, their particle's
sprite, billboard and functions) - the globals' moving-object ripples
(fx\water\default_small/medium/large), and the grenades' detonations under
the water (their effect's parts not "air only", the explosion's water
splash and ripple).
(Particle code: water-scoped. The functions, emitters and movement are the
general Halo 3 particle data - h3_water_function_value could be shared with
a general Halo 3 particle port later; see the notes) */
enum
{
	H3_WATER_SPLASH_STEP_WALK,
	H3_WATER_SPLASH_STEP_RUN,
	H3_WATER_SPLASH_LAND,
	H3_WATER_SPLASH_BODY,
	H3_WATER_SPLASH_ROLL,
	H3_WATER_SPLASH_ROLL_SMALL,
	H3_WATER_SPLASH_VEHICLE_HIT,
	H3_WATER_SPLASH_VEHICLE_HIT_SMALL,
	H3_WATER_SPLASH_BULLET_SMALL,
	H3_WATER_SPLASH_BULLET_MEDIUM,
	H3_WATER_SPLASH_BULLET_LARGE,
	H3_WATER_SPLASH_PLASMA_MEDIUM,
	H3_WATER_SPLASH_PLASMA_LARGE,
	H3_WATER_SPLASH_EXPLOSION_SMALL,
	H3_WATER_SPLASH_EXPLOSION_MEDIUM,
	H3_WATER_SPLASH_EXPLOSION_LARGE,
	H3_WATER_SPLASH_TINY,
	H3_WATER_SPLASH_MOVE_SMALL,
	H3_WATER_SPLASH_MOVE_MEDIUM,
	H3_WATER_SPLASH_MOVE_LARGE,
	H3_WATER_SPLASH_FRAG_DETONATION,       /* the frag grenade's detonation, its parts that are not "air only" */
	H3_WATER_SPLASH_PLASMA_DETONATION,     /* the plasma grenade's */
	H3_WATER_SPLASH_EXPLOSION_RIPPLE,      /* fx\water\explosion_medium (rwrd) */
	H3_WATER_SPLASH_KINDS,
	H3_WATER_SPLASH_EMITTERS = 12,
	H3_WATER_FUNCTION_SEGMENTS = 4,
	H3_WATER_SPRITES = 16
};

/* a render water ripple (rwrd, 0x4C: Assembly's Halo 3 plugin) */
struct h3_water_ripple_definition
{
	unsigned long flags;             /* 0 drifted by flow, 1 pendulum, 2 flash foam, 3 foam size in world units */
	float radius, amplitude, spread, bias, random;
	float duration[2];               /* (minimum, maximum) */
	float rise;                      /* rise period ratio */
	short rise_function, descend_function;
	float phase_speed, phase_repeat;
	float pattern[2];                /* the ripple pattern array's slices: start, end */
	short pattern_function;
	float foam_radius, foam_fade, foam_duration;
	short foam_function;
};

/* a Halo 3 particle property's function (0x20: its input, range input,
output modifier and its input; its data: byte 0 the type - 1 basic, 8 a
curve -, byte 1 its flags - bit 0 ranged -, byte 2 a colour's, 4 and 8 the
least and most (a colour's: A R G B at 4 and 0x10), from 0x20 its curves:
each a count, then segments - a kind byte (4 linear: 2 terms, 7 cubic: 4),
the end of its input, its terms -; all big-endian as the 360 stores them).
Its inputs (h3_water.c H3_WATER_INPUT_*): Halo 3's particle age, system
age, randoms, correlations, effect scales A and B ... */
struct h3_water_function
{
	unsigned char input, range, modifier, modifier_input;
	unsigned char type, ranged, colour, curve_count;
	float lo, hi;
	float colours[2][3];
	unsigned char segment_count[2];
	struct
	{
		unsigned char kind;              /* 4 a x + b, 7 a cubic of x, 10 a cubic of (x - start) / width */
		float end, terms[4], start, width;
	} segments[2][H3_WATER_FUNCTION_SEGMENTS];
};

/* a particle system's emitter: its particle's sprite and look, its
properties, its movement (the physics movement's gravity and drag: its own
movement's, else its template's) */
struct h3_water_emitter
{
	long bitmap;                     /* the sprite: a made bitmap's tag index, NONE none */
	short shape;                     /* sprayer, disc, globe, implode, tube, halo, impact contour, impact area, ... */
	short billboard;                 /* the particle's billboard style: 0 screen facing, 2 along its motion, 4/6 vertical */
	short environment;               /* its system's: 0 any, 1 air only, 2 water only */
	short sprite_count;              /* its bitmap's sequence's sprites (u0 u1 v0 v1 each); 0 the whole image */
	float sprites[H3_WATER_SPRITES][4];
	boolean additive, multiply, black_point, inherit_velocity, random_rotation;
	boolean grey;                    /* its sprite y8 or ay8: its alpha its grey */
	float gravity, drag;
	float delay;                     /* its event's delay (seconds) */
	struct h3_water_function radius, angle, start, rate, maximum, life, velocity, rotation, spin, size, scale, tint, alpha,
		alpha_black, colour, intensity, particle_alpha, frame;
};

struct h3_water_splash
{
	char name[96];
	boolean has_ripple;
	struct h3_water_ripple_definition ripple;
	long emitter_count;
	struct h3_water_emitter emitters[H3_WATER_SPLASH_EMITTERS];
};

/* a function's value at its inputs (inputs: H3_WATER_INPUTS values) */
float h3_water_function_value(
	struct h3_water_function const *f,
	float const *inputs,
	float rgb[3]);

/* (the level's make, its tags laid) the splashes' sprites made the made
bitmaps' tag datums: map(first + their index in the made bitmaps) */
void h3_water_splash_bitmaps_map(
	unsigned long (*map)(long index),
	long first);

/* (merge of the campaign and the water: a mission made in parts) the
splashes' sprites' datums are not their made bitmaps' there (010 halted
at once: 'expected tag group bitm but got jpt!'): left out (FALSE) as each
part is put in, the ripples kept; TRUE puts them back. A new level's
commit starts with them on */
void h3_water_splash_sprites_enable(
	boolean on);

/* (the level's make) a kind's splash */
void h3_water_splash_set(
	int kind,
	struct h3_water_splash const *splash);

/* (the level's make) the ripple pattern array (the rasterizer globals'
default bitmap 11, levels\shared\bitmaps\nature\water\water_ripples: 3
slices of 256x256 A8R8G8B8 on the owner's disc), made side x side a slice:
its height at each texel (signed, -1..1) */
void h3_water_pattern_set(
	long slices,
	long side,
	float const *heights);

/* (rasterizer_xbox_water.c) the ripple buffer - Halo 3's ripple height
field: every live ripple stamped into a square of side world units around
the camera, then its slopes and foam - as RGBA bytes (slope x, slope y,
height, foam; 128 flat); NULL when there is no water. origin_and_size: x y
of its corner, its side. Made once a frame */
unsigned char const *h3_water_ripple_buffer(
	real camera_x,
	real camera_y,
	float now,
	long *side_texels,
	float origin_and_size[3]);

/* (rasterizer_xbox_water.c) the splashes' particles to draw: up to maximum
of them - x y z, size (half its width), alpha, its bitmap's sprite (u0 u1 v0
v1), colour (light not yet applied), black point, its billboard and, for
one along its motion, its velocity -; the count */
struct h3_water_particle_draw
{
	float x, y, z, size, alpha, rotation;
	float uv[4], rgb[3], black_point, velocity[3];
	long bitmap;
	short billboard;
	boolean additive, multiply, lit, grey;
};
long h3_water_particles(
	struct h3_water_particle_draw *out,
	long maximum);

/* (rasterizer_xbox_water.c) whether the camera is under the water: the
depth there and the surface's height over it */
boolean h3_water_camera_under(
	float const camera[3],
	float *depth,
	float *surface);

/* (halo2_mode.c) a tick: HALO_H3_WATER_LOG's objects in the water */
void h3_water_update(void);

#endif
