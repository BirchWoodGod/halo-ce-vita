/*
H2_PARTICLE_STYLES.H

(port) Halo 2's particles' looks over their lives, which this engine's
particle tags have no fields for: their size, alpha and colour sampled at
H2_PARTICLE_STYLE_SAMPLES points of their lives, kept in the particle tag's
reserved bytes (a 'h2fx' mark at 0x6C - no Halo CE tag has one, so every CE
particle draws exactly as before). Written by the Halo 2 level builder
(h2_effects.c), read by the renderer (render_particles.c) for each particle
it draws. Only drawing: nothing the game state, the network or a save
sees.

The quality tier (HALO_H2_EFFECTS: "full", "capped", "off"; full on every
platform, the Vita too - capped is a measurement's only): capped draws a Halo 2 particle no bigger than
H2_PARTICLE_STYLE_CAPPED_SCREEN of the screen's height across (the
overdraw of a big smoke cloud close up) and the level builder caps each
emitter's count and its sprite sheets' size (h2_effects.c).
*/

#ifndef __H2_PARTICLE_STYLES_H
#define __H2_PARTICLE_STYLES_H
#pragma once

/* ---------- constants */

enum
{
	H2_PARTICLE_STYLE_SAMPLES = 8,

	H2_PARTICLE_STYLE_SCALE = 1 << 0,     /* its size over its life */
	H2_PARTICLE_STYLE_ALPHA = 1 << 1,     /* its alpha over its life */
	H2_PARTICLE_STYLE_COLOR = 1 << 2,     /* its colour over its life */
	H2_PARTICLE_STYLE_MOTION = 1 << 3,    /* Halo 2's particle physics: gravity and drag (not the point physics') */
	H2_PARTICLE_STYLE_TINT = 1 << 4,      /* Halo 2's additive tint: "white stays white" - its colour drawn toward white by the weight */
	H2_PARTICLE_STYLE_VERTICAL = 1 << 5,  /* its bitmap authored vertically: drawn along its direction by its height (an oriented one) */
	H2_PARTICLE_STYLE_GROWS = 1 << 6,     /* its size grows from little over its life (a muzzle flash): drawn by its size, alpha and colour over its life whatever its blend */

	H2_PARTICLE_STYLE_LAYERS = 1 << 7,    /* (a Halo 3 particle brighter than white) drawn several times over itself */
	H2_PARTICLE_STYLE_BEAM = 1 << 8,      /* a piece of a beam: drawn in the level's depth in first person too, so it ends at what it hits */

	H2_PARTICLE_STYLE_TIER_FULL = 0,
	H2_PARTICLE_STYLE_TIER_CAPPED,

	/* an effect's particles entry made from a Halo 2 emitter (h2_effects.c)
	carries the emitter's emission shape at its unused06a and this mark at
	its unused078[0]: effects.c places the particle by the shape */
	H2_EFFECT_SHAPE_MARK = ('h' << 24) | ('2' << 16) | ('s' << 8) | 'h',
	H2_EFFECT_ACCELERATION_MARK = ('h' << 24) | ('2' << 16) | ('a' << 8) | 'c',   /* (an event's unused018: h2_effects.c, effects.c) */
	H3_EFFECT_SCREEN_MARK = ('h' << 24) | ('3' << 16) | ('s' << 8) | 'e',   /* (and with a Halo 3 screen effect: its first and count) */
	H2_EMISSION_SHAPE_SPRAYER = 0,
	H2_EMISSION_SHAPE_DISC = 1,
	H2_EMISSION_SHAPE_GLOBE = 2,
	H2_EMISSION_SHAPE_IMPLODE = 3,
	H2_EMISSION_SHAPE_TUBE = 4,
	H2_EMISSION_SHAPE_HALO = 5,
	H2_EMISSION_SHAPE_IMPACT_CONTOUR = 6,
	H2_EMISSION_SHAPE_IMPACT_AREA = 7,
	H2_EMISSION_SHAPE_DEBRIS = 8,
	H2_EMISSION_SHAPE_LINE = 9,
	H2_EMISSION_SHAPE_CUSTOM_POINTS = 10,
};

/* (capped: the largest a Halo 2 particle is drawn, a fraction of the
screen's height) */
#define H2_PARTICLE_STYLE_CAPPED_SCREEN 0.6f

/* ---------- structures */

struct h2_particle_style
{
	unsigned long flags;
	float scale[H2_PARTICLE_STYLE_SAMPLES];     /* of its radius, 0..1 */
	float alpha[H2_PARTICLE_STYLE_SAMPLES];     /* 0..1 */
	float color[H2_PARTICLE_STYLE_SAMPLES][3];  /* 0..1, times its tint */
	float gravity;                              /* (motion) of the world's: 1 falls, -0.3 rises */
	float drag;                                 /* (motion) its velocity's loss a second; (a beam's piece, which has none) how far along the beam its middle is */
	float tint_white;                           /* (tint) how far its colour goes toward white, 0..1 */
	float sort_bias;                            /* Halo 2's particle system's sort bias (-10..10: negative nearer), world units */
	unsigned char stretch_side;                 /* (Halo 3's) its sprite stretched over its life: 1 along its u, 2 along its v, 0 not */
	float stretch[H2_PARTICLE_STYLE_SAMPLES];   /* (stretch_side) how many times, 1 as it is */
	float edge_fade[2];                         /* (Halo 3's) seen edge on, degrees: nothing of it to the second, whole the first past that; 0 and 0 never faded */
	float motion_blur;                          /* (Halo 3's) drawn out along its direction by its flight in a frame times this (its motion blur
	                                               translation scale); 0 not */
	unsigned char acceleration;                 /* (Halo 3's, motion) its self acceleration: h3_particle_acceleration_add's number; 0 none */
};

/* a Halo 3 particle's self acceleration (its emitter's property: world units a second squared): a vector between
two ends by a function of the particle. The function's value is kept sampled over its input (0..1) at its range
input's 0 and 1 (its value is linear in its range input); what each input is, is one of H3_PARTICLE_INPUT_*.
The level builder (h3_effects.inc) adds each to the level's table and writes its number in the particle's style;
particles.c's motion hook (h2_particle_style_motion) asks for a particle's by its age and its own random numbers.
Only the level's own table: cleared with each level made */
enum
{
	H3_PARTICLE_ACCELERATION_SAMPLES = 32,
	H3_PARTICLE_ACCELERATIONS = 255,

	H3_PARTICLE_INPUT_AGE = 0,      /* the particle's age over its life, 0..1 */
	H3_PARTICLE_INPUT_RANDOM,       /* a random number of the particle's own, 0..1, the same all its life */
	H3_PARTICLE_INPUT_HELD,         /* not known as it flies: held at a half */
};

struct h3_particle_acceleration
{
	float from[3], to[3];
	unsigned char input, range;             /* (H3_PARTICLE_INPUT_*) */
	unsigned char input_number, range_number;   /* (the function's input numbers: two randoms of one number are one) */
	unsigned char local;                    /* its particle system's coordinates are its effect's own, not the world's */
	float low[H3_PARTICLE_ACCELERATION_SAMPLES], high[H3_PARTICLE_ACCELERATION_SAMPLES];
};

void h3_particle_accelerations_clear(void);
/* its number in the table (one like it already there: that one's); 0 when the table is full */
unsigned char h3_particle_acceleration_add(struct h3_particle_acceleration const *acceleration);
/* the acceleration of a particle of that number at age (0..1 of its life), seed its own number (the same all its
life): the first end turned toward the second by the function's value times the angle between them - past the second
for a value over 1 -, its length from the first's to the second's by the value. *local (not NULL): whether it is
in its effect's own coordinates. FALSE none of that number */
int h3_particle_acceleration(unsigned char number, float age, unsigned long seed, float acceleration[3], int *local);
/* (h2_particle_draw.c) the same for the particle whose translational velocity this is, added to it for dt seconds */
void h3_particle_accelerate(unsigned char number, float velocity[3], float dt);
/* (h2_particle_draw.c; a test's, HALO_H3_FX_ACCEL_LOG=2) the log's line for a particle with none */
void h3_particle_motion_log(float const velocity[3], float dt);

/* a Halo 2 particle's attached particle system (its prt3's "attached
particle systems": the rocket's fallout sparks' flint, debris' smoke
trails), made a particle tag of its own by h2_effects.c and kept in the
parent's tag: particles.c emits it from each live particle at rate a tick,
flying from the particle along its velocity within cone at velocity[0..1]
world units a second, radius[0..1] across */
struct h2_particle_child
{
	long definition_index;      /* the child's particle tag, NONE */
	float rate;                 /* children a tick (fractions accumulate) */
	float velocity[2];
	float cone;                 /* radians, the half angle */
	float radius[2];
};

/* ---------- prototypes */

/* the child written into a parent's tag (after its style); read back:
whether it has one, and its values */
void h2_particle_style_child_write(void *definition, struct h2_particle_child const *child);
int h2_particle_style_child(void const *definition, struct h2_particle_child *child);
/* a child was ever written into a definition (a made Halo
2 level's): until then no definition has one - particles.c asks this before
its per-particle child test (a lookup, a definition and this call each) */
extern int h2_particle_children_written;
/* a style (its mark) was ever written into a definition:
until then none has one - particles.c asks this before its per-particle
motion call */
extern int h2_particle_styles_written;

/* a Halo 2 particle model's mesh (its tag's reserved34 points at it, the
level builder's h2_effects.c): drawn for the particle in place of its
sprite (render_sprite.c's build_sprite_mesh). After the header: its models
(index start and count, a short each: a particle draws one), its vertices
(x, y, z, u, v: floats; u and v of its sprite's bounds), its indices
(shorts, a triangle list) */
struct h2_particle_mesh
{
	unsigned short model_count;
	unsigned short vertex_count;
	unsigned short index_count;
	unsigned short pad;
};

/* the particle tag's mesh, NULL none (a sprite) */
struct h2_particle_mesh const *h2_particle_style_mesh(void const *definition);

/* the style packed into a particle tag's reserved bytes (definition: a
struct particle_definition, 0x164 bytes) */
void h2_particle_style_write(void *definition, struct h2_particle_style const *style);
/* (render_particles.c, a Halo 3 level's particle about to be drawn) its motion blur: the next h2_particle_style_stretch
draws it out along its direction by its flight in a frame (velocity world units a second) against its drawn length (its
radius, times drawn over unscaled: what the minimum pixel size made of it) */
void h3_particle_motion_set(void const *definition, float const velocity[3], float radius, float drawn, float unscaled);

/* whether the particle tag has a style; then its scale, fade and colour
for a particle at age_fraction (0..1) of its life: scale and fade
multiplied, colour (in, the particle's) multiplied. pixels: its drawn
diameter in pixels (the cap's), screen_height the view's */
int h2_particle_style_apply(void const *definition, float age_fraction, float *scale, float *fade,
	float color_rgb[3], float pixels, float screen_height);

/* whether a Halo 2 particle's sprite is authored vertically: an oriented
one (parallel or perpendicular to its direction) is turned a quarter, its
height along the direction (render_particles.c) */
int h2_particle_style_vertical(void const *definition);

/* whether it is a piece of a beam (render_particles.c), and how far along
the beam its middle is (along NULL: not asked) */
int h2_particle_style_beam(void const *definition, float *along);

/* whether a Halo 2 particle grows from little over its life (h2_particle_life_style draws it by its life whatever its
blend) */
int h2_particle_style_grows(void const *definition);

/* a particle's sprite's stretch at its age, along its u and its v: 1 and 1 for any but a Halo 3 one with an aspect ratio */
void h2_particle_style_stretch(void const *definition, float age, float lifespan, float stretch[3]);

/* the angles a particle fades between as it is seen edge on (its style's edge_fade), degrees: gone at from, whole at to;
FALSE for one that does not */
int h2_particle_style_edge(void const *definition, float *from, float *to);

/* how many times over itself a particle's sprite is drawn (a Halo 3 flash's light past white, in a frame that holds it):
written into its tag after its style, 1 for any other */
void h2_particle_style_layers_write(void *definition, long layers, int soft, int both_sides);
long h2_particle_style_layers(void const *definition);

/* whether a particle's mesh is drawn from both its sides (Halo 3's bubble shield's hexagons, seen from within as well) */
int h2_particle_style_both_sides(void const *definition);

/* how far towards the eye, a share of the way from at to eye, a soft particle (Halo 3's depth fade) is drawn, as much
smaller: by its radius, so that a wall or floor it touches does not cut it straight across - but never past a surface
between it and the eye. 0 for any other */
float h2_particle_style_nearer(void const *definition, float radius, float const *at, float const *eye);
/* (h2_particle_draw.c) that share of the way from at to eye, or less: short of the first surface of the level or its
still objects on it */
float h2_particle_nearer_unblocked(float share, float const *at, float const *eye);

/* a Halo 2 particle's sort bias (its particle system's: render_particles.c
draws its group as if that much farther from the camera, a negative one
nearer - an explosion's fire over its own smoke); 0 none or not Halo 2's */
float h2_particle_style_sort_bias(void const *definition);

/* (particles.c, a free particle's physics) a Halo 2 particle's own
movement: its velocity (world units a second) changed for dt seconds;
FALSE for a particle without (this engine's point physics alone). velocity
is a particle datum's translational velocity, every caller's: a Halo 3
particle's self acceleration is found from the particle it belongs to */
int h2_particle_style_motion(void const *definition, float velocity[3], float dt);

/* the quality tier (HALO_H2_EFFECTS; the platform's) */
short h2_particle_style_tier(void);

/* (HALO_H2_EFFECTS_SIZE, tests) Halo 2's sizes times this, 1 */
float h2_particle_style_size_scale(void);

#endif /* __H2_PARTICLE_STYLES_H */
