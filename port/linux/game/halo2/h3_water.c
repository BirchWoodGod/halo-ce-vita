/*
H3_WATER.C

port: Halo 3's water volumes on a Halo 3 level (h3_water.h).

What the map has (the structure design tag, sddt, each structure BSP
reference's 0x10; Assembly's Halo 3 plugin, checked on the retail
riverworld.map): water groups (0x28, a name each), water instances (0x34,
0x2C bytes: 0 group, 4 flow direction, 0x10 angle, 0x14 planes of 16 bytes,
0x20 debug triangles of 0x24) and a MOPP code over them (0x1C, Havok's: not
used here). Valhalla has 14 instances down its river: boxes of 6 planes (5
on the upper reach's one with two surface planes, its rapid, angle 0.355),
from z -3 to the surface at 0.758 upstream and -0.369 below the rapid.

How it acts here: a point is in a volume's footprint when it is inside
every plane that does not face up (its sides, its bottom); its depth is the
least vertical distance under the planes that face up (k > 0.3). That is
the engine's water depth (positive under, negative above), so Halo CE's
mass point water (physics.c: a vehicle's hull points' buoyancy, water
friction and powered water lift, by its physics tag's water values), the
projectiles' water gravity and the media hits (a grenade's or a bullet's
entry: its water material response, the splash), the sound's and the
effects' "underwater" and the actors' all follow it. Halo 3's own per
object flotation (the objects' water density, the globals' materials'
water drag and flotation ratios, the physics models' water boxes) are
Havok's and not read: the stand-in physics tags' water values stand.

Bipeds: Halo CE's bipeds have no water. Halo 3's walk on the bottom; here a
player-physics biped wading is slowed by its depth over its standing height
(at most HALO_H3_WATER_WADE, 0.35: a choice, not a value from the map).
*/

#include "cseries.h"
#include "h3_water.h"

#include "game/game.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "units/bipeds.h"
#include "units/biped_definitions.h"
#include "objects/object_types.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "objects/object_definitions.h"
#include "physics/physics_definitions.h"
#include "game/players.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "cache/cache_files.h"
#include "effects/material_effect_definitions.h"
#include "effects/effect_definitions.h"
#include "items/projectile_definitions.h"
#include "physics/physics.h"
#include "h2_vehicle_physics.h"
#include "text/text_group.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "h2_make_state.h"

void platform_log(char const *format, ...);
boolean halo3_mode_active(void);
void h2_object_sleep_wake(long object_index);
void player_control_set_facing(short local_player_index, real_vector3d const *facing_direction);
boolean h3_spec_vehicle_water_current(void);

/* ---------- constants */

/* (a plane facing up at least this much is a surface) */
#define H3_WATER_SURFACE_K 0.3f

/* ---------- structures */

struct h3_water_volume
{
	short plane_count;
	float planes[H3_WATER_MAXIMUM_PLANES][4];
	float lo[3], hi[3];          /* (its bounds, a little grown; lo > hi: none) */
	float flow[3];
	float angle;
};

/* ---------- globals */

static struct h3_water_volume h3_water_staged[H3_WATER_MAXIMUM_VOLUMES];
static long h3_water_staged_count;
static struct h3_water_volume h3_water_live[H3_WATER_MAXIMUM_VOLUMES];
static long h3_water_live_count;

/* (the objects' water densities and the water material's values; the
ripples; the vehicles' water values: below) */
enum
{
	H3_WATER_DENSITIES = 128
};
struct h3_water_density
{
	char name[40];
	int density;
};
static struct h3_water_density h3_water_density_staged[H3_WATER_DENSITIES], h3_water_density_live[H3_WATER_DENSITIES];
static long h3_water_density_staged_count, h3_water_density_live_count;
static float h3_water_flotation_staged[5] = { 0.3f, 0.7f, 1.0f, 1.3f, 1.7f }, h3_water_flotation_live[5] = { 0.3f, 0.7f, 1.0f, 1.3f, 1.7f };
static float h3_water_drag_staged[3] = { 0.5f, 2.0f, 1.65f }, h3_water_drag_live[3] = { 0.5f, 2.0f, 1.65f };
/* (what a level's make stages: a dedicated server's kept level brings it
back, and its load commits it as the make does - h2_make_state.h) */
H2_MAKE_STATE(h3_water_staged);
H2_MAKE_STATE(h3_water_staged_count);
H2_MAKE_STATE(h3_water_density_staged);
H2_MAKE_STATE(h3_water_density_staged_count);
H2_MAKE_STATE(h3_water_flotation_staged);
H2_MAKE_STATE(h3_water_drag_staged);

struct h3_water_vehicle
{
	long definition_index;
	float mass, volume, height, area, density, ratio, friction;
};
enum
{
	H3_WATER_VEHICLES = 24
};
static struct h3_water_vehicle h3_water_vehicles[H3_WATER_VEHICLES];
static long h3_water_vehicle_count;
static long h3_water_generation;   /* (a level's commit: the next) */

/* ---------- private code */

static boolean h3_water_enabled(void)
{
	static int enabled = -1;

	if (enabled < 0)
	{
		char const *setting = getenv("HALO_H3_WATER");

		enabled = !(setting && setting[0] == '0');
	}
	return enabled && h3_water_live_count > 0 && halo3_mode_active();
}

static boolean h3_water_logging(void)
{
	static int logging = -1;

	if (logging < 0)
		logging = getenv("HALO_H3_WATER_LOG") && getenv("HALO_H3_WATER_LOG")[0] != '0';
	return logging;
}

/* ---------- Halo 3's splashes: ripples in the ripple buffer, particles */

/* (the kinds' splashes read when the level was made) */
static struct h3_water_splash h3_water_splash_staged[H3_WATER_SPLASH_KINDS], h3_water_splash_live[H3_WATER_SPLASH_KINDS];
static boolean h3_water_splash_staged_valid[H3_WATER_SPLASH_KINDS], h3_water_splash_live_valid[H3_WATER_SPLASH_KINDS];

/* Halo 3's particle inputs (a property's input, range input and output
modifier input: Assembly's effe plugin) */
enum
{
	H3_WATER_INPUT_PARTICLE_AGE,
	H3_WATER_INPUT_SYSTEM_AGE,
	H3_WATER_INPUT_PARTICLE_RANDOM,
	H3_WATER_INPUT_SYSTEM_RANDOM,
	H3_WATER_INPUT_PARTICLE_CORRELATION_1,
	H3_WATER_INPUT_PARTICLE_CORRELATION_2,
	H3_WATER_INPUT_PARTICLE_CORRELATION_3,
	H3_WATER_INPUT_PARTICLE_CORRELATION_4,
	H3_WATER_INPUT_SYSTEM_CORRELATION_1,
	H3_WATER_INPUT_SYSTEM_CORRELATION_2,
	H3_WATER_INPUT_EMISSION_TIME,
	H3_WATER_INPUT_LOCATION_LOD,
	H3_WATER_INPUT_GAME_TIME,
	H3_WATER_INPUT_EFFECT_A,
	H3_WATER_INPUT_EFFECT_B,
	H3_WATER_INPUT_PARTICLE_ROTATION,
	H3_WATER_INPUT_LOCATION_RANDOM,
	H3_WATER_INPUT_DISTANCE,
	H3_WATER_INPUTS = 24
};

/* a live ripple (Halo 3's ripple buffer's stamps): where, its drift (the
current where it was made, "drifted by flow" ripples), when, how long, its
definition, scaled */
enum
{
	H3_WATER_RIPPLES = 384,
	H3_WATER_PARTICLES = 3072,
	H3_WATER_SOURCES = 48,
	H3_WATER_BUFFER_SIDE = 256,
	H3_WATER_PATTERN_SIDE = 64,
	H3_WATER_PATTERN_SLICES = 8
};
#define H3_WATER_BUFFER_WORLD 40.0f
static struct
{
	float x, y, drift[2], direction[2], start, duration, scale;
	int kind;
} h3_water_ripple[H3_WATER_RIPPLES];
/* (the direction the next ripples' moving object goes: the pattern array's
second slice is one-sided - its far half flat -, turned so that half is
behind it; 0 0 none) */
static float h3_water_ripple_heading[2];
/* (tests: the ticks things happened - the placement, the first grenade
flying, its detonation in the water - for HALO_H3_WATER_SHOTS) */
static long h3_water_event_tick[3] = { -1, -1, -1 };
static long h3_water_ripple_next;
/* a live particle: where, its velocity, when it was born and its life, its
splash and emitter, its randoms (its inputs that do not change), whether it
dies falling back through the surface (born above it) */
static struct
{
	float p[3], v[3], start, life, surface;
	float inputs[H3_WATER_INPUTS];
	short kind, emitter;
	boolean alive, under;
} h3_water_particle[H3_WATER_PARTICLES];
static long h3_water_particle_next;
static unsigned long h3_water_random_seed = 0x2545F491UL;
/* a continuing emission's (a tyre rolling: its emitters' rates) particles
owed, by its source */
static struct
{
	long source, tick;
	int kind;
	float owed[H3_WATER_SPLASH_EMITTERS];
	float system[3];
} h3_water_source[H3_WATER_SOURCES];
/* the ripple pattern array: each slice's heights */
static float h3_water_pattern_staged[H3_WATER_PATTERN_SLICES * H3_WATER_PATTERN_SIDE * H3_WATER_PATTERN_SIDE];
static float h3_water_pattern_live[H3_WATER_PATTERN_SLICES * H3_WATER_PATTERN_SIDE * H3_WATER_PATTERN_SIDE];
static long h3_water_pattern_staged_slices, h3_water_pattern_live_slices;
H2_MAKE_STATE(h3_water_splash_staged);
H2_MAKE_STATE(h3_water_splash_staged_valid);
H2_MAKE_STATE(h3_water_pattern_staged);
H2_MAKE_STATE(h3_water_pattern_staged_slices);

static float h3_water_random(void)
{
	h3_water_random_seed = h3_water_random_seed * 1664525UL + 1013904223UL;
	return (float)((h3_water_random_seed >> 8) & 0xFFFFFF) / 16777216.0f;
}

static float h3_water_now(void)
{
	return (float)game_time_get() / 30.0f;
}

static void h3_water_ripples_clear(void)
{
	h3_water_ripple_next = h3_water_particle_next = 0;
	memset(h3_water_ripple, 0, sizeof(h3_water_ripple));
	memset(h3_water_particle, 0, sizeof(h3_water_particle));
	memset(h3_water_source, 0, sizeof(h3_water_source));
}

void h3_water_splash_set(
	int kind,
	struct h3_water_splash const *splash)
{
	if (kind < 0 || kind >= H3_WATER_SPLASH_KINDS || !splash)
		return;
	h3_water_splash_staged[kind] = *splash;
	h3_water_splash_staged_valid[kind] = TRUE;
}

void h3_water_pattern_set(
	long slices,
	long side,
	float const *heights)
{
	if (side != H3_WATER_PATTERN_SIDE || slices < 1 || slices > H3_WATER_PATTERN_SLICES || !heights)
		return;
	memcpy(h3_water_pattern_staged, heights, sizeof(float) * slices * side * side);
	h3_water_pattern_staged_slices = slices;
}

void h3_water_splash_bitmaps_map(
	unsigned long (*map)(long index),
	long first)
{
	int kind;
	long e;

	for (kind = 0; kind < H3_WATER_SPLASH_KINDS; kind++)
	{
		for (e = 0; h3_water_splash_staged_valid[kind] && e < h3_water_splash_staged[kind].emitter_count; e++)
		{
			struct h3_water_emitter *m = &h3_water_splash_staged[kind].emitters[e];

			if (m->bitmap != NONE)
				m->bitmap = (long)map(first + m->bitmap);
		}
	}
}

static long h3_water_sprites_saved[H3_WATER_SPLASH_KINDS][H3_WATER_SPLASH_EMITTERS];
static boolean h3_water_sprites_off;

void h3_water_splash_sprites_enable(
	boolean on)
{
	int kind;
	long e;

	if (on == !h3_water_sprites_off)
		return;
	for (kind = 0; kind < H3_WATER_SPLASH_KINDS; kind++)
	{
		for (e = 0; e < h3_water_splash_live[kind].emitter_count &&
			e < H3_WATER_SPLASH_EMITTERS; e++)
		{
			struct h3_water_emitter *m = &h3_water_splash_live[kind].emitters[e];

			if (on)
				m->bitmap = h3_water_sprites_saved[kind][e];
			else
			{
				h3_water_sprites_saved[kind][e] = m->bitmap;
				m->bitmap = NONE;
			}
		}
	}
	h3_water_sprites_off = !on;
}

static boolean h3_water_splashes_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_WATER_SPLASHES") && getenv("HALO_H3_WATER_SPLASHES")[0] == '0');
	return on;
}

/* a function's value (and its colour) at its inputs: the shared evaluator
(h3_fx_tags.c) under the water's rules (H3FXT_RULES_WATER) - its fraction
not held to 0..1, the output modifier, a colour from its first to its last,
the constant when there is no data, an input past the inputs 0 (the range
0.5); each needed for its splashes to stay as they were */
float h3_water_function_value(
	struct h3_water_function const *f,
	float const *inputs,
	float rgb[3])
{
	if (rgb)
		h3fxt_color(&f->f, inputs, H3_WATER_INPUTS, 0, H3FXT_RULES_WATER, rgb);
	return h3fxt_value(&f->f, inputs, H3_WATER_INPUTS, 0, H3FXT_RULES_WATER);
}

/* a ripple of a kind stamped at x y (scaled) */
static void h3_water_ripple_add(int kind, float x, float y, float surface, float scale)
{
	struct h3_water_ripple_definition const *r = &h3_water_splash_live[kind].ripple;
	long n = h3_water_ripple_next++ % H3_WATER_RIPPLES;
	float at[3], current[3], depth;

	h3_water_ripple[n].x = x + r->random * (2.0f * h3_water_random() - 1.0f);
	h3_water_ripple[n].y = y + r->random * (2.0f * h3_water_random() - 1.0f);
	h3_water_ripple[n].drift[0] = h3_water_ripple[n].drift[1] = 0.0f;
	/* (drifted by flow: carried by the current where it was made) */
	at[0] = x, at[1] = y, at[2] = surface - 0.05f;
	if (TEST_FLAG(r->flags, 0) && h3_water_current(at, current, &depth))
		h3_water_ripple[n].drift[0] = current[0], h3_water_ripple[n].drift[1] = current[1];
	h3_water_ripple[n].direction[0] = h3_water_ripple_heading[0], h3_water_ripple[n].direction[1] = h3_water_ripple_heading[1];
	h3_water_ripple[n].start = h3_water_now();
	h3_water_ripple[n].duration = r->duration[0] + (r->duration[1] - r->duration[0]) * h3_water_random();
	h3_water_ripple[n].scale = scale;
	h3_water_ripple[n].kind = kind;
}

/* an emitter's particle born: at the effect's place (on the surface, or
under it), along up (the surface's normal), its emitter's shape, angle and
speed, plus the velocity it inherits */
static void h3_water_particle_birth(int kind, int e, float const at[3], float surface, float const system[3], float a_scale,
	float const inherit[3], float delay)
{
	struct h3_water_emitter const *m = &h3_water_splash_live[kind].emitters[e];
	long n = h3_water_particle_next++ % H3_WATER_PARTICLES;
	float *in = h3_water_particle[n].inputs, radius, angle, speed, azimuth, tilt, d;
	int k;

	memset(in, 0, sizeof(h3_water_particle[n].inputs));
	in[H3_WATER_INPUT_PARTICLE_RANDOM] = h3_water_random();
	for (k = 0; k < 4; k++)
		in[H3_WATER_INPUT_PARTICLE_CORRELATION_1 + k] = h3_water_random();
	in[H3_WATER_INPUT_SYSTEM_RANDOM] = system[0];
	in[H3_WATER_INPUT_SYSTEM_CORRELATION_1] = system[1];
	in[H3_WATER_INPUT_SYSTEM_CORRELATION_2] = system[2];
	in[H3_WATER_INPUT_LOCATION_LOD] = 1.0f;
	in[H3_WATER_INPUT_EFFECT_A] = a_scale;
	in[H3_WATER_INPUT_EFFECT_B] = 1.0f;
	in[H3_WATER_INPUT_PARTICLE_ROTATION] = h3_water_random();
	in[H3_WATER_INPUT_LOCATION_RANDOM] = system[0];
	for (k = H3_WATER_INPUT_DISTANCE + 1; k < H3_WATER_INPUTS; k++)
		in[k] = 0.5f;
	radius = h3_water_function_value(&m->radius, in, NULL);
	angle = h3_water_function_value(&m->angle, in, NULL) * 0.0174533f;
	speed = h3_water_function_value(&m->velocity, in, NULL);
	azimuth = 6.2831853f * h3_water_random();
	/* (its place: a disc's, sprayer's or impact area's anywhere within its
	radius; a tube's and halo's on its rim; a globe's within its sphere) */
	d = m->shape == 4 || m->shape == 5 ? radius : radius * sqrtf(h3_water_random());
	h3_water_particle[n].p[0] = at[0] + d * (float)cos(azimuth);
	h3_water_particle[n].p[1] = at[1] + d * (float)sin(azimuth);
	h3_water_particle[n].p[2] = at[2] + (m->shape == 2 ? radius * (2.0f * h3_water_random() - 1.0f) : 0.0f);
	/* (its direction: a tube's and halo's out from its rim at its angle from
	up; a globe's anywhere; else within its angle of up) */
	if (m->shape == 2 || m->shape == 3)
	{
		float z = 2.0f * h3_water_random() - 1.0f, w = sqrtf(MAX(1.0f - z * z, 0.0f));

		h3_water_particle[n].v[0] = w * (float)cos(azimuth), h3_water_particle[n].v[1] = w * (float)sin(azimuth), h3_water_particle[n].v[2] = z;
		if (m->shape == 3)
			h3_water_particle[n].v[0] *= -1.0f, h3_water_particle[n].v[1] *= -1.0f, h3_water_particle[n].v[2] *= -1.0f;
	}
	else
	{
		tilt = m->shape == 4 || m->shape == 5 ? angle : angle * h3_water_random();
		h3_water_particle[n].v[0] = (float)sin(tilt) * (float)cos(azimuth);
		h3_water_particle[n].v[1] = (float)sin(tilt) * (float)sin(azimuth);
		h3_water_particle[n].v[2] = (float)cos(tilt);
	}
	for (k = 0; k < 3; k++)
		h3_water_particle[n].v[k] = h3_water_particle[n].v[k] * speed + (m->inherit_velocity && inherit ? inherit[k] : 0.0f);
	h3_water_particle[n].start = h3_water_now() + delay;
	h3_water_particle[n].life = h3_water_function_value(&m->life, in, NULL);
	if (h3_water_particle[n].life < 0.05f)
		h3_water_particle[n].life = 0.05f;
	h3_water_particle[n].surface = surface;
	h3_water_particle[n].under = at[2] < surface - 0.05f;
	h3_water_particle[n].kind = (short)kind;
	h3_water_particle[n].emitter = (short)e;
	h3_water_particle[n].alive = TRUE;
}

/* a kind's splash at x y z (on the surface: z its height; under it: deeper),
scaled: its ripple stamped (at the surface), its emitters' starting
particles born. a_scale the effect's A input (1: an impact's), inherit the
velocity its particles may inherit (NULL none) */
static void h3_water_splash_at(int kind, float x, float y, float z, float surface, float scale, float a_scale, float const *inherit)
{
	struct h3_water_splash const *s;
	long e;
	float system[3], at[3];

	if (kind < 0 || kind >= H3_WATER_SPLASH_KINDS || !h3_water_splash_live_valid[kind] || !h3_water_splashes_on())
		return;
	s = &h3_water_splash_live[kind];
	if (s->has_ripple)
		h3_water_ripple_add(kind, x, y, surface, scale);
	system[0] = h3_water_random(), system[1] = h3_water_random(), system[2] = h3_water_random();
	at[0] = x, at[1] = y, at[2] = z + 0.01f;
	for (e = 0; e < s->emitter_count; e++)
	{
		struct h3_water_emitter const *m = &s->emitters[e];
		float in[H3_WATER_INPUTS];
		long count, k;

		/* (a detonation's under the water: its "air only" systems were left
		out when read; its "water only" ones only there) */
		if (m->environment == 2 && z >= surface - 0.05f)
			continue;
		memset(in, 0, sizeof(in));
		in[H3_WATER_INPUT_SYSTEM_RANDOM] = system[0];
		in[H3_WATER_INPUT_SYSTEM_CORRELATION_1] = system[1];
		in[H3_WATER_INPUT_SYSTEM_CORRELATION_2] = system[2];
		in[H3_WATER_INPUT_PARTICLE_RANDOM] = h3_water_random();
		in[H3_WATER_INPUT_LOCATION_LOD] = 1.0f;
		in[H3_WATER_INPUT_EFFECT_A] = a_scale;
		in[H3_WATER_INPUT_EFFECT_B] = 1.0f;
		count = (long)(h3_water_function_value(&m->start, in, NULL) * scale + h3_water_random());
		if (count > 48)
			count = 48;
		for (k = 0; k < count; k++)
			h3_water_particle_birth(kind, (int)e, at, surface, system, a_scale, inherit, m->delay);
	}
	if (h3_water_logging())
		platform_log("h3 water: t %ld splash %s at %.2f %.2f %.2f (surface %.2f) x%.2f A %.2f", game_time_get(), s->name, x, y, z, surface, scale,
			a_scale);
}

static void h3_water_splash(int kind, float x, float y, float surface, float scale)
{
	h3_water_splash_at(kind, x, y, surface, surface, scale, 1.0f, NULL);
}

/* (the sandbox's Halo 3 effects, h3_effects.inc: TRUE when a projectile's
impact on water already plays Halo 3's own splash - its material response
for water) */
extern boolean h3_effects_water_impacts;

/* a projectile going in or skipping: its kind's ripple only when the
engine's impact already plays Halo 3's splash there (no second spray),
else the whole splash. HALO_H3_WATER_PROJECTILE_SPRAY=1: the spray too */
static void h3_water_projectile_splash(int kind, float x, float y, float surface)
{
	static int spray = -1;

	if (spray < 0)
		spray = getenv("HALO_H3_WATER_PROJECTILE_SPRAY") && getenv("HALO_H3_WATER_PROJECTILE_SPRAY")[0] == '1';
	if (h3_effects_water_impacts && !spray)
	{
		if (kind >= 0 && kind < H3_WATER_SPLASH_KINDS && h3_water_splash_live_valid[kind] && h3_water_splashes_on() &&
			h3_water_splash_live[kind].has_ripple)
		{
			h3_water_ripple_add(kind, x, y, surface, 1.0f);
		}
		return;
	}
	h3_water_splash(kind, x, y, surface, 1.0f);
}

/* a continuing emission (a source: a tyre rolling in the water) this tick:
each emitter's rate (particles a second, of the effect's A - the tyre's
speed) made particles, the fraction owed to the next tick */
static void h3_water_emission(int kind, long source, float x, float y, float surface, float a_scale, float const *inherit)
{
	struct h3_water_splash const *s;
	long i, slot = NONE, now = game_time_get(), e;
	float at[3];

	if (kind < 0 || kind >= H3_WATER_SPLASH_KINDS || !h3_water_splash_live_valid[kind] || !h3_water_splashes_on())
		return;
	s = &h3_water_splash_live[kind];
	for (i = 0; i < H3_WATER_SOURCES && slot == NONE; i++)
	{
		if (h3_water_source[i].source == source && h3_water_source[i].kind == kind && now - h3_water_source[i].tick <= 2)
			slot = i;
	}
	for (i = 0; i < H3_WATER_SOURCES && slot == NONE; i++)
	{
		if (now - h3_water_source[i].tick > 2 || h3_water_source[i].tick == 0)
		{
			slot = i;
			memset(&h3_water_source[i], 0, sizeof(h3_water_source[i]));
			h3_water_source[i].source = source, h3_water_source[i].kind = kind;
			h3_water_source[i].system[0] = h3_water_random(), h3_water_source[i].system[1] = h3_water_random();
			h3_water_source[i].system[2] = h3_water_random();
		}
	}
	if (slot == NONE)
		return;
	h3_water_source[slot].tick = now;
	at[0] = x, at[1] = y, at[2] = surface + 0.01f;
	for (e = 0; e < s->emitter_count; e++)
	{
		struct h3_water_emitter const *m = &s->emitters[e];
		float in[H3_WATER_INPUTS], rate;

		memset(in, 0, sizeof(in));
		in[H3_WATER_INPUT_SYSTEM_RANDOM] = h3_water_source[slot].system[0];
		in[H3_WATER_INPUT_SYSTEM_CORRELATION_1] = h3_water_source[slot].system[1];
		in[H3_WATER_INPUT_SYSTEM_CORRELATION_2] = h3_water_source[slot].system[2];
		in[H3_WATER_INPUT_LOCATION_LOD] = 1.0f;
		in[H3_WATER_INPUT_EFFECT_A] = a_scale;
		in[H3_WATER_INPUT_EFFECT_B] = 1.0f;
		rate = h3_water_function_value(&m->rate, in, NULL);
		if (rate <= 0.0f)
			continue;
		h3_water_source[slot].owed[e] += rate / 30.0f;
		while (h3_water_source[slot].owed[e] >= 1.0f)
		{
			h3_water_source[slot].owed[e] -= 1.0f;
			h3_water_particle_birth(kind, (int)e, at, surface, h3_water_source[slot].system, a_scale, inherit, 0.0f);
		}
	}
	if (s->has_ripple && now % 4 == 0)
		h3_water_ripple_add(kind, x, y, surface, 1.0f);
}

/* (a tick) the particles moved: their physics movement's gravity and drag
(an exponential slowing, drag a second); gone when their life ends or, born
above the surface, they fall back under it. Under the water nothing falls
(a detonation's smoke there): gravity off, drag at least 2 */
static void h3_water_particles_update(void)
{
	long i;
	float now = h3_water_now(), g = global_gravity * 900.0f;

	for (i = 0; i < H3_WATER_PARTICLES; i++)
	{
		struct h3_water_emitter const *m;
		float *p = h3_water_particle[i].p, *v = h3_water_particle[i].v, keep, gravity;

		if (!h3_water_particle[i].alive)
			continue;
		if (now < h3_water_particle[i].start)
			continue;
		m = &h3_water_splash_live[h3_water_particle[i].kind].emitters[h3_water_particle[i].emitter];
		if (now - h3_water_particle[i].start > h3_water_particle[i].life ||
			(!h3_water_particle[i].under && p[2] < h3_water_particle[i].surface - 0.03f && v[2] < 0.0f))
		{
			h3_water_particle[i].alive = FALSE;
			continue;
		}
		gravity = h3_water_particle[i].under ? 0.0f : m->gravity;
		keep = (float)exp(-(h3_water_particle[i].under ? MAX(m->drag, 2.0f) : m->drag) / 30.0f);
		v[2] -= g * gravity / 30.0f;
		v[0] *= keep, v[1] *= keep, v[2] *= keep;
		p[0] += v[0] / 30.0f, p[1] += v[1] / 30.0f, p[2] += v[2] / 30.0f;
		if (h3_water_particle[i].under && p[2] > h3_water_particle[i].surface - 0.02f)
			p[2] = h3_water_particle[i].surface - 0.02f, v[2] = 0.0f;
	}
}

long h3_water_particles(
	struct h3_water_particle_draw *out,
	long maximum)
{
	long i, count = 0;
	/* (between ticks: the frame's own time) */
	float now = h3_water_now();

	for (i = 0; i < H3_WATER_PARTICLES && count < maximum; i++)
	{
		struct h3_water_emitter const *m;
		struct h3_water_particle_draw *o = &out[count];
		float *in = h3_water_particle[i].inputs, age, size, scale, alpha, tint[3], colour[3], intensity, turns;
		int c;

		if (!h3_water_particle[i].alive || now < h3_water_particle[i].start)
			continue;
		m = &h3_water_splash_live[h3_water_particle[i].kind].emitters[h3_water_particle[i].emitter];
		if (m->bitmap == NONE)
			continue;
		age = now - h3_water_particle[i].start;
		in[H3_WATER_INPUT_PARTICLE_AGE] = MIN(age / h3_water_particle[i].life, 1.0f);
		in[H3_WATER_INPUT_SYSTEM_AGE] = in[H3_WATER_INPUT_PARTICLE_AGE];
		in[H3_WATER_INPUT_GAME_TIME] = (float)fmod(now, 1.0);
		size = h3_water_function_value(&m->size, in, NULL);
		scale = h3_water_function_value(&m->scale, in, NULL);
		alpha = h3_water_function_value(&m->alpha, in, NULL) * h3_water_function_value(&m->particle_alpha, in, NULL);
		h3_water_function_value(&m->tint, in, tint);
		h3_water_function_value(&m->colour, in, colour);
		intensity = h3_water_function_value(&m->intensity, in, NULL);
		if (alpha <= 0.003f || size * scale <= 0.0f)
			continue;
		o->x = h3_water_particle[i].p[0];
		o->y = h3_water_particle[i].p[1];
		o->z = h3_water_particle[i].p[2];
		/* (its size: Halo 3's - half the sprite's width -, times its scale) */
		o->size = size * scale;
		o->alpha = MIN(alpha, 1.0f);
		for (c = 0; c < 3; c++)
			o->rgb[c] = tint[c] * colour[c] * (intensity > 0.0f ? intensity : 1.0f);
		o->black_point = m->black_point ? h3_water_function_value(&m->alpha_black, in, NULL) : 0.0f;
		/* (its rotation: .25 a quarter turn, plus its spin, turns a second) */
		turns = h3_water_function_value(&m->rotation, in, NULL) + h3_water_function_value(&m->spin, in, NULL) * age;
		o->rotation = 6.2831853f * (turns + (m->random_rotation ? in[H3_WATER_INPUT_PARTICLE_ROTATION] : 0.0f));
		/* (its sprite: its frame index's of its sequence) */
		if (m->sprite_count > 0)
		{
			float frame = h3_water_function_value(&m->frame, in, NULL);
			int k = frame <= 1.0f ? (int)(frame * m->sprite_count) : (int)frame;

			k = k < 0 ? 0 : k >= m->sprite_count ? m->sprite_count - 1 : k;
			memcpy(o->uv, m->sprites[k], sizeof(o->uv));
		}
		else
			o->uv[0] = 0.0f, o->uv[1] = 1.0f, o->uv[2] = 0.0f, o->uv[3] = 1.0f;
		memcpy(o->velocity, h3_water_particle[i].v, sizeof(o->velocity));
		o->billboard = m->billboard;
		o->bitmap = m->bitmap;
		o->additive = m->additive;
		o->multiply = m->multiply;
		o->grey = m->grey;
		o->lit = !m->additive && !m->multiply;
		count++;
	}
	return count;
}

boolean h3_water_camera_under(
	float const camera[3],
	float *depth,
	float *surface)
{
	float d;

	if (!h3_water_enabled() || !h3_water_depth(camera, &d) || d <= 0.0f)
		return FALSE;
	*depth = d;
	*surface = camera[2] + d;
	return TRUE;
}

/* a transition function (rwrd's: linear, early, very early, late, very
late, cosine, one, zero) at x in 0..1 */
static float h3_water_transition(short function, float x)
{
	x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
	switch (function)
	{
	case 1: return 1.0f - (1.0f - x) * (1.0f - x);
	case 2: return 1.0f - (1.0f - x) * (1.0f - x) * (1.0f - x) * (1.0f - x);
	case 3: return x * x;
	case 4: return x * x * x * x;
	case 5: return 0.5f - 0.5f * (float)cos(3.14159265f * x);
	case 6: return 1.0f;
	case 7: return 0.0f;
	}
	return x;
}

/* the ripple pattern array's height at slice (fractional: between two
slices) and x y (-1..1 across the ripple), bilinear */
static float h3_water_pattern(float slice, float x, float y)
{
	int n = H3_WATER_PATTERN_SIDE, s0, s1, ix, iy, k;
	float fx = (0.5f + 0.5f * x) * (n - 1), fy = (0.5f + 0.5f * y) * (n - 1), fs, h[2];

	if (slice < 0.0f)
		slice = 0.0f;
	if (slice > (float)(h3_water_pattern_live_slices - 1))
		slice = (float)(h3_water_pattern_live_slices - 1);
	s0 = (int)slice, s1 = MIN(s0 + 1, (int)h3_water_pattern_live_slices - 1), fs = slice - s0;
	if (fx < 0.0f || fy < 0.0f || fx > n - 1 || fy > n - 1)
		return 0.0f;
	ix = MIN((int)fx, n - 2), iy = MIN((int)fy, n - 2);
	fx -= ix, fy -= iy;
	for (k = 0; k < 2; k++)
	{
		float const *t = &h3_water_pattern_live[(k ? s1 : s0) * n * n];

		h[k] = (t[iy * n + ix] * (1.0f - fx) + t[iy * n + ix + 1] * fx) * (1.0f - fy) +
			(t[(iy + 1) * n + ix] * (1.0f - fx) + t[(iy + 1) * n + ix + 1] * fx) * fy;
	}
	return h[0] + (h[1] - h[0]) * fs;
}

/* the ripple buffer: each live ripple stamped (Halo 3's rwrd: a ring of
its initial radius spreading at its spread speed, its amplitude rising for
its rise ratio of its life and falling by its functions; with the pendulum
flag its phase turning at its revolution speed and repeating along its
radius - else one swell; its flashed foam out to its foam radius, fading
over the foam's fade distance and duration), then its slopes */
unsigned char const *h3_water_ripple_buffer(
	real camera_x,
	real camera_y,
	float now,
	long *side_texels,
	float origin_and_size[3])
{
	static float height[H3_WATER_BUFFER_SIDE * H3_WATER_BUFFER_SIDE], foam[H3_WATER_BUFFER_SIDE * H3_WATER_BUFFER_SIDE];
	static unsigned char image[H3_WATER_BUFFER_SIDE * H3_WATER_BUFFER_SIDE * 4];
	static float made_at = -1.0f, made_x, made_y;
	/* (the image made last had no ripple in it: flat - every texel the same
	level slope, wherever its corner) */
	static boolean made_flat;
	float texel = H3_WATER_BUFFER_WORLD / (float)H3_WATER_BUFFER_SIDE, x0, y0;
	long i, live = 0;
	int n = H3_WATER_BUFFER_SIDE;

	*side_texels = n;
	if (!h3_water_enabled())
		return NULL;
	/* (snapped to a texel: the stamps do not swim as the camera moves) */
	x0 = (float)floor((camera_x - 0.5f * H3_WATER_BUFFER_WORLD) / texel) * texel;
	y0 = (float)floor((camera_y - 0.5f * H3_WATER_BUFFER_WORLD) / texel) * texel;
	origin_and_size[0] = x0, origin_and_size[1] = y0, origin_and_size[2] = H3_WATER_BUFFER_WORLD;
	if (made_at == now && made_x == x0 && made_y == y0)
		return image;
	/* (still flat with no ripple alive anywhere - calm water, most of a
	game: the same image again, not 65,536 texels made over each frame) */
	if (made_flat && made_at >= 0.0f)
	{
		for (i = 0; i < H3_WATER_RIPPLES; i++)
		{
			float age = now - h3_water_ripple[i].start;

			if (h3_water_ripple[i].duration > 0.0f && age >= 0.0f && age <= h3_water_ripple[i].duration)
				break;
		}
		if (i >= H3_WATER_RIPPLES)
		{
			made_at = now, made_x = x0, made_y = y0;
			return image;
		}
	}
	made_at = now, made_x = x0, made_y = y0;
	memset(height, 0, sizeof(height));
	memset(foam, 0, sizeof(foam));
	for (i = 0; i < H3_WATER_RIPPLES; i++)
	{
		struct h3_water_ripple_definition const *r;
		float age = now - h3_water_ripple[i].start, u, amplitude, radius, reach, foam_reach, foam_amount, rx, ry, slice;
		int ax, bx, ay, by, tx, ty;

		if (h3_water_ripple[i].duration <= 0.0f || age < 0.0f || age > h3_water_ripple[i].duration)
			continue;
		r = &h3_water_splash_live[h3_water_ripple[i].kind].ripple;
		u = age / h3_water_ripple[i].duration;
		amplitude = r->amplitude * h3_water_ripple[i].scale *
			(u < r->rise && r->rise > 0.0f ? h3_water_transition(r->rise_function, u / r->rise) :
			1.0f - h3_water_transition(r->descend_function, r->rise < 1.0f ? (u - r->rise) / (1.0f - r->rise) : 1.0f));
		radius = (r->radius + r->spread * age) * sqrtf(h3_water_ripple[i].scale);
		foam_reach = TEST_FLAG(r->flags, 2) && r->foam_duration > age ? r->foam_radius + r->foam_fade : 0.0f;
		foam_amount = foam_reach > 0.0f ? 1.0f - h3_water_transition(r->foam_function, age / r->foam_duration) : 0.0f;
		reach = MAX(radius, foam_reach);
		/* (drifted by flow: carried along by the current) */
		rx = h3_water_ripple[i].x + h3_water_ripple[i].drift[0] * age - x0, ry = h3_water_ripple[i].y + h3_water_ripple[i].drift[1] * age - y0;
		/* (its shape: the pattern array's, from its start slice to its end
		over its life by its transition) */
		slice = r->pattern[0] + (r->pattern[1] - r->pattern[0]) * h3_water_transition(r->pattern_function, u);
		ax = (int)floor((rx - reach) / texel), bx = (int)ceil((rx + reach) / texel);
		ay = (int)floor((ry - reach) / texel), by = (int)ceil((ry + reach) / texel);
		if (bx < 0 || by < 0 || ax >= n || ay >= n || radius <= 0.0f)
			continue;
		live++;
		ax = MAX(ax, 0), ay = MAX(ay, 0), bx = MIN(bx, n - 1), by = MIN(by, n - 1);
		for (ty = ay; ty <= by; ty++)
		{
			for (tx = ax; tx <= bx; tx++)
			{
				float dx = (tx + 0.5f) * texel - rx, dy = (ty + 0.5f) * texel - ry, d = sqrtf(dx * dx + dy * dy), w;

				if (d < radius)
				{
					w = d / radius;
					/* (its shape the pattern array's - else one swell out to the
					radius -, its amplitude turned by the pendulum: its phase
					turning at its speed, repeating along its radius) */
					float const *f = h3_water_ripple[i].direction;
					float px = f[0] != 0.0f || f[1] != 0.0f ? (dx * f[1] - dy * f[0]) : dx, py = f[0] != 0.0f || f[1] != 0.0f ? -(dx * f[0] + dy * f[1]) : dy;
					float shape = h3_water_pattern_live_slices > 0 ? h3_water_pattern(slice, px / radius, py / radius) :
						(float)sin(3.14159265f * w) * (1.0f - w);

					if (TEST_FLAG(r->flags, 1))
						shape *= (float)cos(6.2831853f * (r->phase_repeat * w - r->phase_speed * age));
					height[ty * n + tx] += amplitude * shape;
				}
				if (foam_reach > 0.0f && d < foam_reach)
				{
					w = d <= r->foam_radius ? 1.0f : 1.0f - (d - r->foam_radius) / MAX(r->foam_fade, 0.001f);
					foam[ty * n + tx] = MAX(foam[ty * n + tx], w * foam_amount);
				}
			}
		}
	}
	/* (slopes by central differences, x 8 into the bytes: a slope of +-1 is
	+-8 x 1/... - encoded 128 + 64 x slope, clamped) */
	for (i = 0; i < n * n; i++)
	{
		int tx = (int)(i % n), ty = (int)(i / n);
		float sx = (height[ty * n + MIN(tx + 1, n - 1)] - height[ty * n + MAX(tx - 1, 0)]) / (2.0f * texel);
		float sy = (height[MIN(ty + 1, n - 1) * n + tx] - height[MAX(ty - 1, 0) * n + tx]) / (2.0f * texel);
		int a = (int)(128.0f + 64.0f * sx), b = (int)(128.0f + 64.0f * sy), h = (int)(128.0f + 127.0f * height[i]), f = (int)(255.0f * foam[i]);

		image[4 * i] = (unsigned char)(a < 0 ? 0 : a > 255 ? 255 : a);
		image[4 * i + 1] = (unsigned char)(b < 0 ? 0 : b > 255 ? 255 : b);
		image[4 * i + 2] = (unsigned char)(h < 0 ? 0 : h > 255 ? 255 : h);
		image[4 * i + 3] = (unsigned char)(f < 0 ? 0 : f > 255 ? 255 : f);
	}
	made_flat = live == 0;
	return image;
}

static float h3_water_side_distance(struct h3_water_volume const *v, float const p[3])
{
	float worst = -1e30f;
	short i;

	for (i = 0; i < v->plane_count; i++)
	{
		float const *n = v->planes[i];

		if (n[2] <= H3_WATER_SURFACE_K)
		{
			float distance = n[0] * p[0] + n[1] * p[1] + n[2] * p[2] - n[3];

			if (distance > worst)
				worst = distance;
		}
	}
	return worst;
}

/* (the depth under v's surface planes at p: the least) */
static float h3_water_volume_depth(struct h3_water_volume const *v, float const p[3])
{
	float depth = 1e30f;
	short i;

	for (i = 0; i < v->plane_count; i++)
	{
		float const *n = v->planes[i];

		if (n[2] > H3_WATER_SURFACE_K)
		{
			float below = (n[3] - (n[0] * p[0] + n[1] * p[1] + n[2] * p[2])) / n[2];

			if (below < depth)
				depth = below;
		}
	}
	return depth;
}

static boolean h3_water_in_bounds(struct h3_water_volume const *v, float const p[3], float above)
{
	if (v->lo[0] > v->hi[0])
		return TRUE;
	return p[0] >= v->lo[0] && p[0] <= v->hi[0] && p[1] >= v->lo[1] && p[1] <= v->hi[1] && p[2] >= v->lo[2] &&
		p[2] <= v->hi[2] + above;
}

/* ---------- public code */

void h3_water_begin(
	void)
{
	h3_water_staged_count = 0;
	h3_water_density_staged_count = 0;
	memset(h3_water_splash_staged_valid, 0, sizeof(h3_water_splash_staged_valid));
	h3_water_pattern_staged_slices = 0;
}

boolean h3_water_add(
	float const (*planes)[4],
	long plane_count,
	float const *lo,
	float const *hi,
	float const flow[3],
	float angle)
{
	struct h3_water_volume *v;
	long i, surfaces = 0;

	if (h3_water_staged_count >= H3_WATER_MAXIMUM_VOLUMES || plane_count < 1 || plane_count > H3_WATER_MAXIMUM_PLANES)
		return FALSE;
	for (i = 0; i < plane_count; i++)
	{
		if (planes[i][2] > H3_WATER_SURFACE_K)
			surfaces++;
	}
	if (surfaces == 0)
		return FALSE;
	v = &h3_water_staged[h3_water_staged_count];
	memset(v, 0, sizeof(*v));
	v->plane_count = (short)plane_count;
	memcpy(v->planes, planes, sizeof(float) * 4 * (size_t)plane_count);
	for (i = 0; i < 3; i++)
	{
		/* (the bounds a little grown: a point on a side is in) */
		v->lo[i] = lo && hi ? lo[i] - 0.05f : 1.0f;
		v->hi[i] = lo && hi ? hi[i] + 0.05f : 0.0f;
		v->flow[i] = flow ? flow[i] : 0.0f;
	}
	v->angle = angle;
	h3_water_staged_count++;
	return TRUE;
}

void h3_water_commit(
	void)
{
	long i;

	memcpy(h3_water_live, h3_water_staged, sizeof(h3_water_live));
	h3_water_live_count = h3_water_staged_count;
	memcpy(h3_water_density_live, h3_water_density_staged, sizeof(h3_water_density_live));
	h3_water_density_live_count = h3_water_density_staged_count;
	memcpy(h3_water_flotation_live, h3_water_flotation_staged, sizeof(h3_water_flotation_live));
	memcpy(h3_water_drag_live, h3_water_drag_staged, sizeof(h3_water_drag_live));
	/* (a new level's vehicles worked again; its splashes) */
	h3_water_vehicle_count = 0;
	memcpy(h3_water_splash_live, h3_water_splash_staged, sizeof(h3_water_splash_live));
	memcpy(h3_water_splash_live_valid, h3_water_splash_staged_valid, sizeof(h3_water_splash_live_valid));
	h3_water_sprites_off = FALSE;
	memcpy(h3_water_pattern_live, h3_water_pattern_staged, sizeof(h3_water_pattern_live));
	h3_water_pattern_live_slices = h3_water_pattern_staged_slices;
	h3_water_ripples_clear();
	h3_water_event_tick[0] = h3_water_event_tick[1] = h3_water_event_tick[2] = -1;
	h3_water_generation++;
	if (h3_water_live_count > 0)
		platform_log("h3 water: %ld volumes", h3_water_live_count);
	for (i = 0; i < h3_water_live_count && h3_water_logging(); i++)
	{
		struct h3_water_volume const *v = &h3_water_live[i];
		float centre[3] = { (v->lo[0] + v->hi[0]) / 2, (v->lo[1] + v->hi[1]) / 2, 0.0f };

		centre[2] = v->hi[2];
		platform_log("h3 water: volume %ld: %d planes, x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f, surface at the centre %.3f, "
			"flow %.3f %.3f %.3f angle %.3f", i, (int)v->plane_count, v->lo[0], v->hi[0], v->lo[1], v->hi[1], v->lo[2], v->hi[2],
			v->hi[2] - h3_water_volume_depth(v, centre), v->flow[0], v->flow[1], v->flow[2], v->angle);
	}
}

long h3_water_volume_count(
	void)
{
	return h3_water_enabled() ? h3_water_live_count : 0;
}

static boolean h3_water_depth_raw(float const point[3], float *depth);

boolean h3_water_depth(
	float const point[3],
	float *depth)
{
	return h3_water_enabled() && h3_water_depth_raw(point, depth);
}

/* (the volumes' depth, HALO_H3_WATER=0 or not: the log's) */
static boolean h3_water_depth_raw(
	float const point[3],
	float *depth)
{
	boolean found = FALSE;
	float best = -1e30f;
	long i;

	if (h3_water_live_count == 0 || !halo3_mode_active())
		return FALSE;
	for (i = 0; i < h3_water_live_count; i++)
	{
		struct h3_water_volume const *v = &h3_water_live[i];

		/* (over its footprint, up to 50 units above it) */
		if (h3_water_in_bounds(v, point, 50.0f) && h3_water_side_distance(v, point) <= 0.0f)
		{
			float d = h3_water_volume_depth(v, point);

			if (!found || d > best)
				best = d;
			found = TRUE;
		}
	}
	if (found)
		*depth = best;
	return found;
}

real h3_water_depth_override(
	void const *point,
	real ce_depth)
{
	real_point3d const *p = (real_point3d const *)point;
	float at[3], depth;

	if (!p || !h3_water_enabled())
		return ce_depth;
	at[0] = p->x;
	at[1] = p->y;
	at[2] = p->z;
	return h3_water_depth(at, &depth) ? depth : ce_depth;
}

boolean h3_water_underwater_override(
	void const *point,
	boolean ce_underwater)
{
	real_point3d const *p = (real_point3d const *)point;
	float at[3], depth;

	if (!p || !h3_water_enabled())
		return ce_underwater;
	at[0] = p->x;
	at[1] = p->y;
	at[2] = p->z;
	return h3_water_depth(at, &depth) ? depth > 0.0f : ce_underwater;
}

boolean h3_water_surface_crossing(
	void const *point,
	void const *vector,
	real *t,
	void *plane)
{
	real_point3d const *p = (real_point3d const *)point;
	real_vector3d const *d = (real_vector3d const *)vector;
	real_plane3d *out = (real_plane3d *)plane;
	boolean hit = FALSE;
	long i;

	if (!p || !d || !h3_water_enabled())
		return FALSE;
	for (i = 0; i < h3_water_live_count; i++)
	{
		struct h3_water_volume const *v = &h3_water_live[i];
		short k;

		/* (the vector's box against the volume's) */
		if (v->lo[0] <= v->hi[0] &&
			(MAX(p->x, p->x + d->i) < v->lo[0] || MIN(p->x, p->x + d->i) > v->hi[0] ||
			MAX(p->y, p->y + d->j) < v->lo[1] || MIN(p->y, p->y + d->j) > v->hi[1] ||
			MAX(p->z, p->z + d->k) < v->lo[2] || MIN(p->z, p->z + d->k) > v->hi[2]))
		{
			continue;
		}
		for (k = 0; k < v->plane_count; k++)
		{
			float const *n = v->planes[k];
			float start, along, s, at[3];

			if (n[2] <= H3_WATER_SURFACE_K)
				continue;
			start = n[0] * p->x + n[1] * p->y + n[2] * p->z - n[3];
			along = n[0] * d->i + n[1] * d->j + n[2] * d->k;
			if ((start > 0.0f) == (start + along > 0.0f) || fabsf(along) < 1e-6f)
				continue;
			s = -start / along;
			if (s < 0.0f || s > 1.0f || s >= *t)
				continue;
			at[0] = p->x + d->i * s;
			at[1] = p->y + d->j * s;
			at[2] = p->z + d->k * s;
			/* (the crossing on the volume's surface: inside its sides, not
			above another of its surface planes) */
			if (h3_water_side_distance(v, at) > 0.0f || h3_water_volume_depth(v, at) < -0.001f)
				continue;
			*t = s;
			if (out)
			{
				out->n.i = start > 0.0f ? n[0] : -n[0];
				out->n.j = start > 0.0f ? n[1] : -n[1];
				out->n.k = start > 0.0f ? n[2] : -n[2];
				out->d = start > 0.0f ? n[3] : -n[3];
			}
			hit = TRUE;
		}
	}
	return hit;
}

/* ---------- the current, ripples, flotation (h3_water.h) */

/* (the current's speed - a volume's flow direction is all the map has: a
unit vector, and its slope angle - world units a second: a choice, not a
value from the map. HALO_H3_WATER_CURRENT the level water's (0.5), and on a
sloping volume (Valhalla's rapid, angle 0.355) HALO_H3_WATER_RAPID x the
slope's sine more (4: 1.9 there)) */
static float h3_water_current_base = -1.0f, h3_water_current_rapid;

static void h3_water_current_settings(void)
{
	char const *setting;

	if (h3_water_current_base >= 0.0f)
		return;
	setting = getenv("HALO_H3_WATER_CURRENT");
	h3_water_current_base = setting && setting[0] ? (float)atof(setting) : 0.5f;
	if (h3_water_current_base < 0.0f)
		h3_water_current_base = 0.0f;
	setting = getenv("HALO_H3_WATER_RAPID");
	h3_water_current_rapid = setting && setting[0] ? (float)atof(setting) : 4.0f;
}

boolean h3_water_current(
	float const point[3],
	float current[3],
	float *depth)
{
	long i, best = NONE;
	float best_depth = -1e30f, speed;
	struct h3_water_volume const *v;

	current[0] = current[1] = current[2] = 0.0f;
	if (!h3_water_enabled())
		return FALSE;
	h3_water_current_settings();
	for (i = 0; i < h3_water_live_count; i++)
	{
		v = &h3_water_live[i];
		if (h3_water_in_bounds(v, point, 50.0f) && h3_water_side_distance(v, point) <= 0.0f)
		{
			float d = h3_water_volume_depth(v, point);

			if (best == NONE || d > best_depth)
				best = i, best_depth = d;
		}
	}
	if (best == NONE)
		return FALSE;
	v = &h3_water_live[best];
	speed = h3_water_current_base * (1.0f + h3_water_current_rapid * (float)sin(v->angle));
	current[0] = v->flow[0] * speed;
	current[1] = v->flow[1] * speed;
	current[2] = v->flow[2] * speed;
	if (depth)
		*depth = best_depth;
	return TRUE;
}

/* the objects' water density (Halo 3's object definition 0x1B: 0 default -
its physics model's -, 1 super floater ... 5 super sinker, 6 none) by the
last part of its tag's name, read when the level is made; the globals'
water material's flotation ratios (Valhalla's: 0.3 0.7 1.0 1.3 1.7) */
void h3_water_density_add(
	char const *name,
	int density)
{
	char const *last = name ? strrchr(name, '\\') : NULL;
	struct h3_water_density *d;

	if (!name || h3_water_density_staged_count >= H3_WATER_DENSITIES)
		return;
	d = &h3_water_density_staged[h3_water_density_staged_count++];
	snprintf(d->name, sizeof(d->name), "%s", last ? last + 1 : name);
	d->density = density;
}

void h3_water_material_set(
	float const flotation[5],
	float const drag[3])
{
	if (flotation)
		memcpy(h3_water_flotation_staged, flotation, sizeof(h3_water_flotation_staged));
	if (drag)
		memcpy(h3_water_drag_staged, drag, sizeof(h3_water_drag_staged));
}

/* (a made object's tag - h2\weapons\h3_battle_rifle -: Halo 3's density of
battle_rifle; -1 none read) */
static int h3_water_density_of(long definition_index)
{
	char const *name = tag_get_name(definition_index), *last;
	long i;

	if (!name)
		return -1;
	last = strrchr(name, '\\');
	last = last ? last + 1 : name;
	if (!strncmp(last, "h3_", 3))
		last += 3;
	for (i = 0; i < h3_water_density_live_count; i++)
		if (!strcmp(h3_water_density_live[i].name, last))
			return h3_water_density_live[i].density;
	return -1;
}

/* a vehicle's own water values from Halo 3's data, worked once a kind:
its hull's (the physics model's living shapes', h2_vehicle_physics.h)
volume, height and wetted area, its mass and density - and, written into
its made physics tag (each vehicle's own: h2\vehicles\<name> body), the
buoyancy of a body that density (physics.c: a mass point's lift is mass /
density x the tag's water density; the stand-in's points sum to 1000 of its
5000) and Halo 3's water drag made linear at 1 wu/s (k rho A v^e / m,
the globals' k 0.5 and e 1.65; q not used) as the tag's water friction */
#define H3_WATER_METRES 3.048f   /* a world unit (10 feet) */
#define H3_WATER_RHO 1000.0f     /* the globals' water material's density, kg/m^3 */

static struct h3_water_vehicle const *h3_water_vehicle_values(long definition_index)
{
	struct h3_water_vehicle *w;
	struct object_definition const *definition;
	struct h2vp_definition const *hull;
	long i;
	static int enabled = -1;

	for (i = 0; i < h3_water_vehicle_count; i++)
		if (h3_water_vehicles[i].definition_index == definition_index)
			return h3_water_vehicles[i].mass > 0.0f ? &h3_water_vehicles[i] : NULL;
	if (h3_water_vehicle_count >= H3_WATER_VEHICLES)
		return NULL;
	if (enabled < 0)
		enabled = !(getenv("HALO_H3_WATER_VEHICLES") && getenv("HALO_H3_WATER_VEHICLES")[0] == '0');
	w = &h3_water_vehicles[h3_water_vehicle_count++];
	memset(w, 0, sizeof(*w));
	w->definition_index = definition_index;
	definition = object_definition_get(definition_index);
	hull = h2_vehicle_physics_definition(definition_index);
	/* (a Halo 3 level's vehicles keep their force model's values - the
	physics model's mass and hull among them - in "<name> physics" as a Halo
	2 level's do, but h2_vehicle_physics.c reads them on Halo 2 levels only) */
	if (!hull)
	{
		char name[256];
		long list;

		snprintf(name, sizeof(name), "%s physics", tag_get_name(definition_index));
		list = tag_loaded('str#', name);
		if (list != NONE)
		{
			struct string_list *strings = (struct string_list *)tag_get('str#', list);

			if (strings->strings.count >= 1)
			{
				struct string_list_entry *entry = TAG_BLOCK_GET_ELEMENT(&strings->strings, 0, struct string_list_entry);
				struct h2vp_definition const *candidate = (struct h2vp_definition const *)xbox_pointer(entry->string.address);

				if (entry->string.size >= (long)sizeof(struct h2vp_definition) && candidate && candidate->magic == H2VP_MAGIC &&
					candidate->version == H2VP_VERSION && candidate->hull_shape_count >= 0 &&
					candidate->hull_shape_count <= H2VP_MAXIMUM_HULL_SHAPES)
				{
					hull = candidate;
				}
			}
		}
	}
	if (!enabled || !definition || definition->object.physics.index == NONE || !hull || hull->hull_shape_count <= 0 || hull->hull_mass <= 0.0f)
	{
		platform_log("h3 water: vehicle %s: no Halo 3 water values (physics tag %s, force model %s, %ld hull shapes, hull mass %.1f, mass %.1f)",
			tag_get_name(definition_index), definition && definition->object.physics.index != NONE ? "yes" : "no", hull ? "yes" : "no",
			hull ? hull->hull_shape_count : 0L, hull ? hull->hull_mass : 0.0f, hull ? hull->mass : 0.0f);
		return NULL;
	}
	{
		float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, volume = 0.0f;
		long s, k;
		int c;

		/* (each shape's box - a box's own, a polyhedron's about 0.65 of its
		box -, summed; the hull's box for its height and area) */
		for (s = 0; s < hull->hull_shape_count; s++)
		{
			struct h2vp_hull_shape const *shape = &hull->hull_shapes[s];
			float slo[3] = { 1e30f, 1e30f, 1e30f }, shi[3] = { -1e30f, -1e30f, -1e30f };

			for (k = 0; k < shape->vertex_count; k++)
			{
				float const *p = hull->hull_vertices[shape->first_vertex + k];

				for (c = 0; c < 3; c++)
				{
					slo[c] = MIN(slo[c], p[c]), shi[c] = MAX(shi[c], p[c]);
					lo[c] = MIN(lo[c], p[c]), hi[c] = MAX(hi[c], p[c]);
				}
			}
			if (shape->vertex_count >= 4)
				volume += (shi[0] - slo[0]) * (shi[1] - slo[1]) * (shi[2] - slo[2]) * (shape->vertex_count == 8 ? 1.0f : 0.65f);
		}
		if (volume <= 0.0f || hi[2] <= lo[2])
			return NULL;
		w->mass = hull->hull_mass;
		w->volume = volume;
		w->height = hi[2] - lo[2];
		/* (the area the water meets moving: the hull's box seen from ahead
		and the side, their mean) */
		w->area = 0.5f * ((hi[1] - lo[1]) + (hi[0] - lo[0])) * w->height;
	}
	w->density = w->mass / (w->volume * H3_WATER_METRES * H3_WATER_METRES * H3_WATER_METRES);
	{
		int density = h3_water_density_of(definition_index);

		/* (its own water density, when the tag gives one: the flotation
		ratio is its density over the water's) */
		w->ratio = density >= 1 && density <= 5 ? h3_water_flotation_live[density - 1] : w->density / H3_WATER_RHO;
	}
	{
		float v = H3_WATER_METRES;   /* (1 wu/s, in m/s) */
		float k = h3_water_drag_live[0], e = h3_water_drag_live[2];
		float area = w->area * H3_WATER_METRES * H3_WATER_METRES;
		float rate = k * H3_WATER_RHO * area * (float)pow(v, e - 1.0f) / w->mass;   /* (a second's, at 1 wu/s) */

		w->friction = rate / 30.0f;
		if (w->friction > 0.2f)
			w->friction = 0.2f;
	}
	{
		struct physics_definition *physics = physics_definition_get(definition->object.physics.index);
		real volume = 0.0f;
		short m;

		for (m = 0; m < physics->mass_points.count; m++)
		{
			struct mass_point_definition const *point = TAG_BLOCK_GET_ELEMENT(&physics->mass_points, m, struct mass_point_definition);

			if (point->density > 0.0f)
				volume += point->mass / point->density;
		}
		platform_log("h3 water: vehicle %s: Halo 3 hull mass %.1f kg, volume %.3f wu^3 (%.2f m^3), height %.2f wu, area %.3f wu^2 -> "
			"density %.0f kg/m^3, flotation ratio %.3f, drag rate %.2f/s at 1 wu/s; its physics tag: water density %.3f -> %.3f, "
			"depth %.3f -> %.3f, friction %.3f -> %.4f", tag_get_name(definition_index), w->mass, w->volume,
			w->volume * H3_WATER_METRES * H3_WATER_METRES * H3_WATER_METRES, w->height, w->area, w->density, w->ratio, w->friction * 30.0f,
			physics->water_density, volume > 0.0f ? physics->mass / (volume * w->ratio) : physics->water_density, physics->water_depth,
			0.5f * w->height, physics->water_friction, w->friction);
		if (volume > 0.0f)
		{
			/* (lift at full depth = sum mass / density x water density x g:
			the body's weight / its flotation ratio) */
			physics->water_density = physics->mass / (volume * w->ratio);
			physics->water_depth = 0.5f * w->height;
			physics->water_friction = w->friction;
		}
	}
	return w;
}

/* an effect's parts but sounds and damage, and its particles, made "air
only" (those anywhere): how many. Its damage stays as it is: Halo 3 deals a
projectile's detonation damage itself wherever it detonates, in water too
(its projectile code calls the area damage with the projectile's detonation
damage effect, no test of the surroundings); made "air only" here, a grenade
that went off in the water - Valhalla's river is a few centimetres deep at
its banks - hurt nobody. HALO_H3_WATER_DAMAGE_AIR_ONLY=1: the damage too, as
before */
static boolean h3_water_damage_air_only(void)
{
	static int air_only = -1;

	if (air_only < 0)
	{
		char const *e = getenv("HALO_H3_WATER_DAMAGE_AIR_ONLY");

		air_only = e && atoi(e);
	}
	return air_only != 0;
}

static long h3_water_effect_air_only(long effect)
{
	struct effect_definition *definition;
	long made = 0;
	short e, k;

	if (effect == NONE)
		return 0;
	definition = tag_get(EFFECT_DEFINITION_TAG, effect);
	for (e = 0; e < definition->events.count; e++)
	{
		struct effect_event_definition *event = TAG_BLOCK_GET_ELEMENT(&definition->events, e, struct effect_event_definition);
		struct h3_water_effect_particles { short environment; char rest[0xE8 - 2]; };

		for (k = 0; k < event->parts.count; k++)
		{
			struct effect_part_definition *part = TAG_BLOCK_GET_ELEMENT(&event->parts, k, struct effect_part_definition);

			if (part->reference.group_tag != 'snd!' && part->environment == 0 &&
				(part->reference.group_tag != 'jpt!' || h3_water_damage_air_only()))
			{
				part->environment = 1, made++;
			}
		}
		for (k = 0; k < event->particles.count; k++)
		{
			struct h3_water_effect_particles *particles = TAG_BLOCK_GET_ELEMENT(&event->particles, k, struct h3_water_effect_particles);

			if (particles->environment == 0)
				particles->environment = 1, made++;
		}
	}
	return made;
}

/* (once a level, with Halo 3's splashes read) the stand-in kit's water
effects taken out: every material effects tag's water slot (material 28,
_material_water - the white spray of a footstep, a tyre, an impact) keeps
its sound, its effect none; Halo 3's own splashes are made here */
static void h3_water_ce_effects_off(void)
{
	static long done_for = -1;
	struct tag_iterator tags;
	long tag_index, cleared = 0, under_water_off = 0;
	int kind, any = FALSE;

	if (done_for == h3_water_generation || !h3_water_splashes_on())
		return;
	for (kind = 0; kind < H3_WATER_SPLASH_KINDS; kind++)
		any |= h3_water_splash_live_valid[kind];
	if (!any)
		return;
	done_for = h3_water_generation;
	tag_iterator_new(&tags, MATERIAL_EFFECTS_TAG);
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
	{
		struct material_effects_definition *definition = material_effects_definition_get(tag_index);
		short e;

		for (e = 0; e < definition->effects.count; e++)
		{
			struct material_effect *effect = TAG_BLOCK_GET_ELEMENT(&definition->effects, e, struct material_effect);
			struct material_effect_material *water = effect->materials.count > 28 ?
				TAG_BLOCK_GET_ELEMENT(&effect->materials, 28, struct material_effect_material) : NULL;

			if (water && water->effect.index != NONE)
			{
				water->effect.index = NONE;
				cleared++;
			}
			/* (every other material's effect - a tyre's dirt, a foot's
			gravel, a bullet's chips - "air only": a contact on the bed under
			the water makes none of it; Halo 3's water splash is made here) */
			{
				short m;

				for (m = 0; m < effect->materials.count; m++)
				{
					struct material_effect_material *material = TAG_BLOCK_GET_ELEMENT(&effect->materials, m, struct material_effect_material);

					if (m != 28)
						under_water_off += h3_water_effect_air_only(material->effect.index);
				}
			}
		}
	}
	platform_log("h3 water: the material effects' other materials' effects: %ld parts air only", under_water_off);
	/* (the grenades' detonations - this port's made explosion, and their
	detonation on the material under them -: their parts but sounds and
	their particles "air only", as Halo 3's own air-only parts; under the
	water Halo 3's detonation is made here, h3_water_detonations) */
	{
		struct tag_iterator projectiles;
		long made = 0;

		tag_iterator_new(&projectiles, PROJECTILE_DEFINITION_TAG);
		while ((tag_index = tag_iterator_next(&projectiles)) != NONE)
		{
			struct projectile_definition const *projectile = projectile_definition_get(tag_index);
			short r;

			if (!strstr(tag_get_name(tag_index), "grenade"))
				continue;
			made += h3_water_effect_air_only(projectile->projectile.effect.index);
			made += h3_water_effect_air_only(projectile->projectile.super_detonation.index);
			for (r = 0; r < projectile->projectile.material_responses.count; r++)
			{
				struct projectile_material_response_definition const *response =
					TAG_BLOCK_GET_ELEMENT(&projectile->projectile.material_responses, r, struct projectile_material_response_definition);

				made += h3_water_effect_air_only(response->detonation_effect.index);
			}
		}
		platform_log("h3 water: the stand-in kit's water effects off (%ld), Halo 3's splashes on; the grenades' made detonations' %ld parts air "
			"only", cleared, made);
	}
}

/* (a tick) the grenades: where each was, its depth; one gone (detonated)
in or at the water - Halo 3's detonation there: its effect's parts that are
not "air only" (under the water; at the surface all of it but the made
one's), the explosion's water splash (impact_explosion_medium\bounce_water)
and its ripple (fx\water\explosion_medium) */
static void h3_water_detonations(void)
{
	enum { GRENADES = 16 };
	static struct { long index, definition; float at[3], depth; boolean plasma; } grenade[GRENADES];
	static long count, generation = -1;
	struct object_iterator iterator;
	struct object_datum *object;
	long i, k;

	if (generation != h3_water_generation)
		count = 0, generation = h3_water_generation;
	/* (those gone) */
	for (i = 0; i < count; i++)
	{
		struct object_datum *still = object_try_and_get(grenade[i].index);

		if (still && still->definition_index == grenade[i].definition)
			continue;
		if (grenade[i].depth > -0.2f)
		{
			float surface = grenade[i].at[2] + grenade[i].depth, at[3];

			at[0] = grenade[i].at[0], at[1] = grenade[i].at[1], at[2] = grenade[i].at[2];
			h3_water_splash_at(grenade[i].plasma ? H3_WATER_SPLASH_PLASMA_DETONATION : H3_WATER_SPLASH_FRAG_DETONATION, at[0], at[1],
				MIN(at[2], surface), surface, 1.0f, 1.0f, NULL);
			h3_water_splash_at(H3_WATER_SPLASH_EXPLOSION_MEDIUM, at[0], at[1], surface, surface, 1.0f, 1.0f, NULL);
			h3_water_splash_at(H3_WATER_SPLASH_EXPLOSION_RIPPLE, at[0], at[1], surface, surface, 1.0f, 1.0f, NULL);
			if (h3_water_event_tick[2] < 0)
				h3_water_event_tick[2] = game_time_get();
			if (h3_water_logging())
				platform_log("h3 water: t %ld %s grenade detonated in the water at %.2f %.2f %.2f, depth %.2f", game_time_get(),
					grenade[i].plasma ? "plasma" : "frag", at[0], at[1], at[2], grenade[i].depth);
		}
		grenade[i--] = grenade[--count];
	}
	/* (those flying: where they are) */
	object_iterator_new(&iterator, _object_mask_projectile, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		char const *name = tag_get_name(object->definition_index);
		float at[3], depth;

		if (!strstr(name, "grenade"))
			continue;
		if (h3_water_event_tick[1] < 0)
			h3_water_event_tick[1] = game_time_get();
		for (k = 0; k < count && grenade[k].index != iterator.index; k++)
			;
		if (k == count)
		{
			if (count == GRENADES)
				continue;
			count++;
			grenade[k].index = iterator.index;
			grenade[k].definition = object->definition_index;
			grenade[k].plasma = strstr(name, "plasma") != NULL;
		}
		at[0] = object->object.position.x, at[1] = object->object.position.y, at[2] = object->object.position.z;
		memcpy(grenade[k].at, at, sizeof(at));
		grenade[k].depth = h3_water_depth(at, &depth) ? depth : -100.0f;
	}
}

/* (h3_water_update, a tick) each object in the water: a vehicle's own
water values (once a kind) and the current's pull (the drag toward the
water's velocity: physics.c's friction drags a mass point toward rest, this
adds friction x the current); a loose item's flotation, drag and current
(items have no water of their own: item_update gives them gravity alone);
the ripples of what moves through it; a projectile's splash */
static void h3_water_objects_update(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long now = game_time_get();
	static float item_drag = -1.0f;

	if (item_drag < 0.0f)
	{
		char const *setting = getenv("HALO_H3_WATER_ITEM_DRAG");

		/* (a submerged item's velocity kept each tick: 1 - this; a choice) */
		item_drag = setting && setting[0] ? (float)atof(setting) : 0.06f;
	}
	object_iterator_new(&iterator, _object_mask_vehicle | _object_mask_biped | _object_mask_item | _object_mask_projectile, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		float at[3], current[3], depth, speed;
		real_vector3d *v = &object->object.translational_velocity;

		if (object->object.parent_object_index != NONE)
			continue;
		at[0] = object->object.position.x;
		at[1] = object->object.position.y;
		at[2] = object->object.position.z;
		if ((at[0] == 0.0f && at[1] == 0.0f && at[2] == 0.0f) || !h3_water_current(at, current, &depth))
			continue;
		speed = sqrtf(v->i * v->i + v->j * v->j) * 30.0f;
		switch (object->object.type)
		{
		case _object_type_projectile:
		{
			/* (a splash where one goes in - its depth a tick ago, by its
			vertical speed, above the surface - or skips off it: at the
			surface, going up. The under-water flag is no guide: the media
			hit has set it already) */
			float before = depth + v->k;

			if ((depth > 0.0f && before <= 0.0f) || (depth > -0.06f && depth <= 0.02f && v->k > 0.0f && speed > 1.0f && now % 2 == 0))
			{
				char const *name = tag_get_name(object->definition_index);

				/* (Halo 3's material effects' water entry for what it is: a
				grenade's or a bounced object's the havok tiny collision, a
				rocket's the explosion's bounce, a bullet's its size's impact) */
				h3_water_projectile_splash(strstr(name, "grenade") ? H3_WATER_SPLASH_TINY : strstr(name, "rocket") ? H3_WATER_SPLASH_EXPLOSION_MEDIUM :
					strstr(name, "plasma") || strstr(name, "needle") ? H3_WATER_SPLASH_PLASMA_MEDIUM :
					strstr(name, "sniper") || strstr(name, "laser") || strstr(name, "gauss") ? H3_WATER_SPLASH_BULLET_LARGE :
					H3_WATER_SPLASH_BULLET_MEDIUM, at[0], at[1], at[2] + depth);
				if (h3_water_logging())
					platform_log("h3 water: t %ld splash: %s at %.2f %.2f %.2f (%.1f wu/s)", now, tag_get_name(object->definition_index), at[0],
						at[1], at[2], magnitude3d(v) * 30.0f);
			}
			break;
		}
		case _object_type_vehicle:
		{
			struct h3_water_vehicle const *w = h3_water_vehicle_values(object->definition_index);
			float wet, height = w ? w->height : 0.5f;

			/* (how much of its hull is under: its origin is near its bottom) */
			wet = (depth + 0.1f * height) / height;
			/* (its tyres may be in the water with its hull out: ankle-deep -
			below 0.4 out of it, nothing) */
			if (depth < -0.4f)
				break;
			if (wet > 1.0f)
				wet = 1.0f;
			if (w && wet > 0.0f && (current[0] != 0.0f || current[1] != 0.0f) && h3_spec_vehicle_water_current())
			{
				float pull = w->friction * wet;

				v->i += current[0] / 30.0f * pull;
				v->j += current[1] / 30.0f * pull;
				if (TEST_FLAG(object->object.flags, _object_at_rest_bit))
				{
					SET_FLAG(object->object.flags, _object_at_rest_bit, FALSE);
					h2_object_sleep_wake(iterator.index);
				}
			}
			/* (Halo 3's: going in hard, its collision's; moving through, each
			tyre in the water its rolling in water - a continuing emission,
			the rate by the effect's A: the tyre's speed over
			HALO_H3_WATER_ROLL_SPEED (6 wu/s, a choice), its particles
			inheriting a quarter of the vehicle's velocity, backwards -, the small one for a light
			vehicle (the Mongoose's); behind it the moving object's ripples,
			a wake drifting with the current) */
			{
				boolean small = w && w->mass < 1000.0f;
				float radius = object_definition_get(object->definition_index)->object.bounding_radius;
				real_vector3d forward, up;
				float velocity[3], a_scale;
				int k;
				static float roll_speed = -1.0f;

				if (roll_speed < 0.0f)
					roll_speed = getenv("HALO_H3_WATER_ROLL_SPEED") ? (float)atof(getenv("HALO_H3_WATER_ROLL_SPEED")) : 6.0f;
				if (radius < 0.3f)
					radius = 0.3f;
				object_get_orientation(iterator.index, &forward, &up);
				/* (the velocity its sprays inherit: a rolling tyre's contact is
				at rest on the ground - not the vehicle's -; a quarter of it
				backwards, the spray thrown off the tread behind (a choice)) */
				velocity[0] = -0.25f * v->i * 30.0f, velocity[1] = -0.25f * v->j * 30.0f, velocity[2] = 0.0f;
				a_scale = roll_speed > 0.0f ? MIN(speed / roll_speed, 1.0f) : 1.0f;
				if (depth + v->k <= -0.05f * height && v->k < -1.5f / 30.0f)
					h3_water_splash(small ? H3_WATER_SPLASH_VEHICLE_HIT_SMALL : H3_WATER_SPLASH_VEHICLE_HIT, at[0], at[1], at[2] + depth, 1.0f);
				for (k = 0; k < 4 && speed > 0.3f; k++)
				{
					/* (its tyres: at its corners, half its radius ahead and
					behind, two fifths to each side, at its bottom) */
					float along = (k < 2 ? 0.5f : -0.5f) * radius, side = (k & 1 ? 0.4f : -0.4f) * radius;
					float tyre[3], tyre_depth;

					tyre[0] = at[0] + forward.i * along - forward.j * side;
					tyre[1] = at[1] + forward.j * along + forward.i * side;
					/* (its contact well under its origin - the origin rides 0.1
					above the water on Valhalla's ankle-deep channel -: in the
					water if that is under the surface) */
					tyre[2] = at[2] - 0.3f;
					if (!h3_water_depth(tyre, &tyre_depth) || tyre_depth <= 0.0f)
						continue;
					h3_water_emission(small ? H3_WATER_SPLASH_ROLL_SMALL : H3_WATER_SPLASH_ROLL, iterator.index * 4 + k, tyre[0], tyre[1],
						tyre[2] + tyre_depth, a_scale, velocity);
				}
				/* (the wake: the large moving-object ripple at its tail every
				other tick, the medium one at its sides) */
				h3_water_ripple_heading[0] = speed > 0.3f ? v->i * 30.0f / speed : 0.0f;
				h3_water_ripple_heading[1] = speed > 0.3f ? v->j * 30.0f / speed : 0.0f;
				if (speed > 0.3f && now % 2 == 0)
				{
					float tail[3], tail_depth;

					tail[0] = at[0] - forward.i * 0.6f * radius, tail[1] = at[1] - forward.j * 0.6f * radius, tail[2] = at[2] - 0.3f;
					if (h3_water_depth(tail, &tail_depth) && tail_depth > 0.0f)
						h3_water_splash(H3_WATER_SPLASH_MOVE_LARGE, tail[0], tail[1], tail[2] + tail_depth, MIN(1.0f + 0.1f * speed, 1.6f));
				}
				if (speed > 0.3f && now % 4 == 1)
				{
					int side;

					for (side = -1; side <= 1; side += 2)
						h3_water_splash(H3_WATER_SPLASH_MOVE_MEDIUM, at[0] - forward.j * side * 0.45f * radius,
							at[1] + forward.i * side * 0.45f * radius, at[2] + depth, 1.0f);
				}
				h3_water_ripple_heading[0] = h3_water_ripple_heading[1] = 0.0f;
			}
			break;
		}
		case _object_type_biped:
		{
			/* (Halo 3's: landing in it, the jump land's; falling in deep, the
			body's collision; wading, the footsteps' - walk or run - each step
			at the foot coming down (ahead of it, a side in turn), and the
			moving object's ripples about it; standing, a small one now and
			then) */
			if (depth > 0.0f && depth + v->k <= 0.0f && v->k < -2.0f / 30.0f)
				h3_water_splash(depth > 0.5f ? H3_WATER_SPLASH_BODY : H3_WATER_SPLASH_LAND, at[0], at[1], at[2] + depth, 1.0f);
			if (depth > 0.0f && depth < 0.75f)
			{
				int period = speed > 1.6f ? 9 : 12;

				if (speed > 0.3f && now % period == 0)
				{
					float dx = v->i * 30.0f / speed, dy = v->j * 30.0f / speed, side = (now / period) % 2 ? 0.09f : -0.09f;
					float ahead = 0.12f + 0.1f * speed;

					h3_water_splash(speed > 1.6f ? H3_WATER_SPLASH_STEP_RUN : H3_WATER_SPLASH_STEP_WALK, at[0] + dx * ahead - dy * side,
						at[1] + dy * ahead + dx * side, at[2] + depth, 1.0f);
				}
				if (speed > 0.3f && now % 3 == 0)
				{
					h3_water_ripple_heading[0] = v->i * 30.0f / speed, h3_water_ripple_heading[1] = v->j * 30.0f / speed;
					h3_water_splash(H3_WATER_SPLASH_MOVE_MEDIUM, at[0], at[1], at[2] + depth, 1.0f);
					h3_water_ripple_heading[0] = h3_water_ripple_heading[1] = 0.0f;
				}
				else if (speed <= 0.3f && now % 40 == 0)
					h3_water_splash(H3_WATER_SPLASH_MOVE_SMALL, at[0], at[1], at[2] + depth, 1.0f);
			}
			break;
		}
		default:
		{
			int density = h3_water_density_of(object->definition_index);
			/* (its flotation ratio by its Halo 3 water density - Valhalla's
			weapons are neutral (1.0), its powerups default -; none read or
			default: neutral) */
			float ratio = density >= 1 && density <= 5 ? h3_water_flotation_live[density - 1] : density == 6 ? 0.0f : 1.0f;
			float radius = object_definition_get(object->definition_index)->object.bounding_radius;
			float under;

			if (!TEST_FLAG(_object_mask_item, object->object.type) || ratio <= 0.0f)
				break;
			radius = radius < 0.05f ? 0.05f : radius > 0.3f ? 0.3f : radius;
			under = (depth + radius) / (2.0f * radius);
			if (under <= 0.0f)
				break;
			if (under > 1.0f)
				under = 1.0f;
			/* (one going in: a splash) */
			if (depth > -radius && depth + v->k <= -radius && v->k < -0.02f)
				h3_water_splash(H3_WATER_SPLASH_TINY, at[0], at[1], at[2] + depth, 1.0f);
			else if (speed > 0.2f && now % 6 == 0 && depth < 2.0f * radius)
				h3_water_splash(H3_WATER_SPLASH_MOVE_SMALL, at[0], at[1], at[2] + depth, 1.0f);
			/* (at rest under the water - on the bed -: loose again while the
			current or its lift would move it) */
			if (TEST_FLAG(object->object.flags, _object_at_rest_bit))
			{
				float current_speed = sqrtf(current[0] * current[0] + current[1] * current[1]);

				if (current_speed * under < 0.05f && ratio >= 1.0f)
					break;
				SET_FLAG(object->object.flags, _object_at_rest_bit, FALSE);
			}
			/* (its lift - item_update takes gravity off each tick -, its drag,
			the current) */
			v->k += global_gravity * under / ratio;
			v->i += (current[0] / 30.0f - v->i) * item_drag * under;
			v->j += (current[1] / 30.0f - v->j) * item_drag * under;
			v->k -= v->k * item_drag * under;
			if (h3_water_logging() && now % 15 == 0)
				platform_log("h3 water: t %ld item %s density %d ratio %.2f at %.3f %.3f %.3f depth %.3f under %.2f v %.3f %.3f %.3f wu/s",
					now, tag_get_name(object->definition_index), density, ratio, at[0], at[1], at[2], depth, under, v->i * 30.0f,
					v->j * 30.0f, v->k * 30.0f);
			break;
		}
		}
	}
}

void h3_water_biped_movement(
	long biped_index,
	void *movement)
{
	real_vector3d *m = (real_vector3d *)movement;
	struct biped_datum *biped;
	struct biped_definition *definition;
	static float wade = -1.0f;
	float at[3], depth, height, fraction, scale;

	if (!m || !h3_water_enabled())
		return;
	if (wade < 0.0f)
	{
		char const *setting = getenv("HALO_H3_WATER_WADE");

		wade = setting && setting[0] ? (float)atof(setting) : 0.35f;
		if (wade < 0.0f || wade > 1.0f)
			wade = 0.35f;
	}
	biped = biped_get(biped_index);
	definition = biped_definition_get(biped->definition_index);
	at[0] = biped->object.position.x;
	at[1] = biped->object.position.y;
	at[2] = biped->object.position.z;
	if (!h3_water_depth(at, &depth) || depth <= 0.0f)
		return;
	height = definition->biped.collision_height_standing > 0.1f ? definition->biped.collision_height_standing : 0.7f;
	fraction = depth / height;
	if (fraction > 1.0f)
		fraction = 1.0f;
	scale = 1.0f - wade * fraction;
	m->i *= scale;
	m->j *= scale;
	/* (the current: its pull added to what the biped wants, by how deep it
	stands, at most HALO_H3_WATER_BIPED_CURRENT (0.6) of it: a choice) */
	{
		static float share = -1.0f;
		float current[3], forward[2], length;

		if (share < 0.0f)
		{
			char const *setting = getenv("HALO_H3_WATER_BIPED_CURRENT");

			share = setting && setting[0] ? (float)atof(setting) : 0.6f;
		}
		forward[0] = biped->unit.desired_facing_vector.i, forward[1] = biped->unit.desired_facing_vector.j;
		length = sqrtf(forward[0] * forward[0] + forward[1] * forward[1]);
		if (share > 0.0f && length > 0.01f && h3_water_current(at, current, NULL))
		{
			float push = share * fraction / 30.0f;

			forward[0] /= length, forward[1] /= length;
			m->i += (current[0] * forward[0] + current[1] * forward[1]) * push;
			m->j += (current[1] * forward[0] - current[0] * forward[1]) * push;
		}
	}
	if (h3_water_logging() && game_time_get() % 30 == 0)
		platform_log("h3 water: biped %lx at %.2f %.2f %.2f depth %.3f (%.0f%% of %.2f) speed x%.3f", (unsigned long)biped_index,
			at[0], at[1], at[2], depth, 100.0f * fraction, height, scale);
}

/* (halo2_mode.c, a tick) HALO_H3_WATER_LOG=1: every object in a volume's
footprint, every 10 ticks: its kind, tag, position, velocity, depth and
whether it is in the water (physics.c's media flags) */
void h3_water_update(
	void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	static float sink = -1.0f;

	/* (a test's frame sequence: HALO_H3_WATER_SHOTS="event:delay:count:step"
	- event placed, grenade (the first flying) or detonation (in the water) -,
	count frames step ticks apart from delay ticks after it, saved by the
	device to debug.screenshot_directory (HALO_SCREENSHOT_DIR) as
	w<tick>_<frame>.bmp) */
	{
		char const *shots = HALO_ENV_TICK("HALO_H3_WATER_SHOTS");
		char event[16];
		long delay, count, step;

		if (shots && sscanf(shots, "%15[a-z]:%ld:%ld:%ld", event, &delay, &count, &step) == 4 && step > 0)
		{
			int which = !strcmp(event, "grenade") ? 1 : !strcmp(event, "detonation") ? 2 : 0;
			long since = h3_water_event_tick[which] >= 0 ? game_time_get() - h3_water_event_tick[which] - delay : -1;

			if (since >= 0 && since % step == 0 && since / step < count)
			{
				extern char halo_screenshot_name[64];

				snprintf(halo_screenshot_name, sizeof(halo_screenshot_name), "w%05ld", game_time_get());
			}
		}
	}

	/* (a test's: HALO_H3_WATER_PLACE="tick:x:y:z:yaw[:vehicle[:speed]];..."
	- at that tick the first local player's unit, or the vehicle it is in,
	put there facing yaw degrees, at rest (or sent off forward at speed
	world units a second); with a vehicle's name, the player first put in
	the nearest such vehicle's driver's seat; HALO_H3_WATER=0 too, for a run
	without water) */
	{
		char const *place = HALO_ENV_TICK("HALO_H3_WATER_PLACE");
		long tick;
		float x, y, z, yaw;

		/* (several: "tick:x:y:z:yaw;tick:...") */
		for (; place && halo3_mode_active(); place = strchr(place, ';') ? strchr(place, ';') + 1 : NULL)
		{
		char vehicle_name[32];
		float speed = 0.0f;
		int fields = sscanf(place, "%ld:%f:%f:%f:%f:%31[a-z_]:%f", &tick, &x, &y, &z, &yaw, vehicle_name, &speed);

		if (fields >= 5 && game_time_get() == tick)
		{
			long unit = player_control_get_unit_index(0);
			int depth = 0;

			/* (a sixth field: the vehicle nearest the player whose tag's name
			has it, the player put in its driver's seat, it placed) */
			if (fields >= 6 && unit != NONE && object_get(unit)->object.parent_object_index == NONE)
			{
				struct object_iterator vehicles;
				long nearest = NONE;
				real nearest_distance = 0.0f;
				short seat;

				object_iterator_new(&vehicles, _object_mask_vehicle, 0);
				while (object_iterator_next(&vehicles))
				{
					real distance = distance_squared3d(&object_get(unit)->object.position, &object_get(vehicles.index)->object.position);

					if (!strstr(tag_get_name(object_get(vehicles.index)->definition_index), vehicle_name))
						continue;
					if (nearest == NONE || distance < nearest_distance)
						nearest = vehicles.index, nearest_distance = distance;
				}
				for (seat = 0; nearest != NONE && seat < unit_definition_get(object_get(nearest)->definition_index)->unit.seats.count; seat++)
				{
					if (unit_seat_is_driver(nearest, seat) && unit_enter_seat(unit, nearest, seat))
					{
						platform_log("h3 water: the player drives %s", tag_get_name(object_get(nearest)->definition_index));
						break;
					}
				}
			}

			while (unit != NONE && depth++ < 4 && object_get(unit)->object.parent_object_index != NONE)
				unit = object_get(unit)->object.parent_object_index;
			if (unit != NONE)
			{
				struct object_datum *placed = object_get(unit);
				real_point3d at;
				real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };

				at.x = x, at.y = y, at.z = z;
				forward.i = (real)cos(yaw * 3.14159265f / 180.0f), forward.j = (real)sin(yaw * 3.14159265f / 180.0f), forward.k = 0.0f;
				object_set_position(unit, &at, &forward, &up);
				placed->object.translational_velocity.i = placed->object.translational_velocity.j =
					placed->object.translational_velocity.k = 0.0f;
				placed->object.angular_velocity.i = placed->object.angular_velocity.j = placed->object.angular_velocity.k = 0.0f;
				/* (a seventh: sent off forward at that many world units a second) */
				if (fields == 7)
				{
					placed->object.translational_velocity.i = forward.i * speed / 30.0f;
					placed->object.translational_velocity.j = forward.j * speed / 30.0f;
				}
				/* (awake: it falls and floats at once, no input needed) */
				SET_FLAG(placed->object.flags, _object_at_rest_bit, FALSE);
				h2_object_sleep_wake(unit);
				/* (the player's view turned that way too - pitched by
				HALO_H3_WATER_PITCH degrees, a shot's -: a biped placed is
				turned by its player's facing, not its object's) */
				if (placed->object.type == _object_type_biped)
				{
					float pitch = HALO_ENV_TICK("HALO_H3_WATER_PITCH") ? (float)atof(HALO_ENV_TICK("HALO_H3_WATER_PITCH")) * 3.14159265f / 180.0f : 0.0f;
					real_vector3d facing;

					facing.i = forward.i * (real)cos(pitch), facing.j = forward.j * (real)cos(pitch), facing.k = (real)sin(pitch);
					player_control_set_facing(0, &facing);
				}
				h3_water_event_tick[0] = game_time_get();
				platform_log("h3 water: placed %s at %.2f %.2f %.2f yaw %.0f speed %.1f", tag_get_name(placed->definition_index), x, y, z, yaw, speed);
			}
		}
		}
	}
	/* (a test's, for views matched with a 360 capture: HALO_H3_VIEW="tick:x:y:z:yaw:pitch[:fov];..." - from that
	tick on, the camera held at x y z (the eye, as Xenia's camera block holds it) facing yaw/pitch degrees, the
	view fov degrees across as this engine counts it (default 55.4: Halo 3's 70 across 16:9), until the next
	entry's tick; the HUD and the first-person weapon go with the scripted camera) */
	{
		char const *view = HALO_ENV_TICK("HALO_H3_VIEW"), *entry;
		long tick = NONE, at_tick;
		float x = 0.0f, y = 0.0f, z = 0.0f, yaw = 0.0f, pitch = 0.0f, fov = 55.4f;

		for (entry = halo3_mode_active() ? view : NULL; entry; entry = strchr(entry, ';') ? strchr(entry, ';') + 1 : NULL)
		{
			float ex, ey, ez, eyaw, epitch, efov = 55.4f;

			if (sscanf(entry, "%ld:%f:%f:%f:%f:%f:%f", &at_tick, &ex, &ey, &ez, &eyaw, &epitch, &efov) >= 6 && game_time_get() >= at_tick)
				tick = at_tick, x = ex, y = ey, z = ez, yaw = eyaw, pitch = epitch, fov = efov;
		}
		if (tick != NONE)
		{
			void director_script_camera(boolean scripted);
			void scripted_camera_set_camera_point_absolute(real_point3d const *position, real_vector3d const *forward,
				real_vector3d const *up, real field_of_view, word transition_time);
			real_point3d at;
			real_vector3d forward, up;
			float a = yaw * 0.01745329f, p = pitch * 0.01745329f;

			at.x = x, at.y = y, at.z = z;
			forward.i = cosf(a) * cosf(p), forward.j = sinf(a) * cosf(p), forward.k = sinf(p);
			up.i = -cosf(a) * sinf(p), up.j = -sinf(a) * sinf(p), up.k = cosf(p);
			if (game_time_get() == tick)
				platform_log("h3 view: camera at %.3f %.3f %.3f yaw %.2f pitch %.2f fov %.1f", x, y, z, yaw, pitch, fov);
			director_script_camera(TRUE);
			scripted_camera_set_camera_point_absolute(&at, &forward, &up, fov * 0.01745329f, 0);
		}
	}
	/* (a test's: HALO_H3_WATER_ITEM="tick:x:y:z[:name];..." - at that tick
	the loose weapon or equipment nearest there whose tag's name has name
	put there, at rest no more: a dropped weapon) */
	{
		char const *place = HALO_ENV_TICK("HALO_H3_WATER_ITEM");

		for (; place && halo3_mode_active(); place = strchr(place, ';') ? strchr(place, ';') + 1 : NULL)
		{
			long tick, nearest = NONE;
			float x, y, z, nearest_distance = 0.0f;
			char item_name[32] = "";
			struct object_iterator items;
			struct object_datum *item;

			if (sscanf(place, "%ld:%f:%f:%f:%31[a-z_0-9]", &tick, &x, &y, &z, item_name) < 4 || game_time_get() != tick)
				continue;
			object_iterator_new(&items, _object_mask_item, 0);
			while ((item = object_iterator_next(&items)) != NULL)
			{
				float dx = item->object.position.x - x, dy = item->object.position.y - y, dz = item->object.position.z - z;

				if (item->object.parent_object_index != NONE || (item_name[0] && !strstr(tag_get_name(item->definition_index), item_name)))
					continue;
				if (nearest == NONE || dx * dx + dy * dy + dz * dz < nearest_distance)
					nearest = items.index, nearest_distance = dx * dx + dy * dy + dz * dz;
			}
			if (nearest != NONE)
			{
				struct object_datum *moved = object_get(nearest);
				real_point3d at;

				at.x = x, at.y = y, at.z = z;
				object_set_position(nearest, &at, NULL, NULL);
				moved->object.translational_velocity.i = moved->object.translational_velocity.j = moved->object.translational_velocity.k = 0.0f;
				SET_FLAG(moved->object.flags, _object_at_rest_bit, FALSE);
				platform_log("h3 water: item %s put at %.2f %.2f %.2f", tag_get_name(moved->definition_index), x, y, z);
			}
		}
	}
	if (!h3_water_enabled() && !h3_water_logging())
		return;
	if (sink < 0.0f)
	{
		char const *setting = getenv("HALO_H3_WATER_SINK");

		sink = setting && setting[0] ? (float)atof(setting) : 1.0f;
		if (sink < 0.0f)
			sink = 1.0f;
	}
	/* (a biped under the water - deeper than half its height - sinks at
	most HALO_H3_WATER_SINK world units a second: not a fall at full
	gravity; 0 none) */
	if (sink > 0.0f && h3_water_enabled())
	{
		struct biped_datum *biped;

		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((biped = object_iterator_next(&iterator)) != NULL)
		{
			struct biped_definition const *definition;
			float at[3], depth, height;

			if (biped->object.parent_object_index != NONE || biped->object.translational_velocity.k >= -sink / 30.0f)
				continue;
			at[0] = biped->object.position.x;
			at[1] = biped->object.position.y;
			at[2] = biped->object.position.z;
			definition = biped_definition_get(biped->definition_index);
			height = definition->biped.collision_height_standing > 0.1f ? definition->biped.collision_height_standing : 0.7f;
			if (h3_water_depth(at, &depth) && depth > 0.5f * height)
				biped->object.translational_velocity.k = -sink / 30.0f;
		}
	}
	/* the current, ripples and flotation, every tick */
	if (h3_water_enabled())
	{
		h3_water_objects_update();
		h3_water_detonations();
		h3_water_particles_update();
		h3_water_ce_effects_off();
	}
	/* (every 10 ticks; a projectile every 2) */
	/* (a projectile's "under the water" is the water's depth where it is:
	the media hits only toggle it, and a grenade that skips off the surface
	and comes down again had it backwards - air gravity under the water) */
	if (h3_water_enabled())
	{
		object_iterator_new(&iterator, _object_mask_projectile, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			float at[3], depth;

			at[0] = object->object.position.x;
			at[1] = object->object.position.y;
			at[2] = object->object.position.z;
			if (object->object.parent_object_index == NONE && h3_water_depth(at, &depth))
				SET_FLAG(object->object.flags, _object_wholly_under_media_bit, depth > 0.0f);
		}
	}
	if (!h3_water_logging() || game_time_get() % 2 != 0)
		return;
	/* (once: the level's material effects' water slot - material 28,
	_material_water, the slot material_effects.c gives a contact under the
	water - its effect and sound, event by event) */
	if (game_time_get() == 30)
	{
		struct tag_iterator tags;
		long tag_index;

		tag_iterator_new(&tags, MATERIAL_EFFECTS_TAG);
		while ((tag_index = tag_iterator_next(&tags)) != NONE)
		{
			struct material_effects_definition const *definition = material_effects_definition_get(tag_index);
			short e;

			for (e = 0; e < definition->effects.count; e++)
			{
				struct material_effect const *effect = TAG_BLOCK_GET_ELEMENT(&definition->effects, e, struct material_effect);
				struct material_effect_material const *water = effect->materials.count > 28 ?
					TAG_BLOCK_GET_ELEMENT(&effect->materials, 28, struct material_effect_material) : NULL;

				platform_log("h3 water: material effects %s event %d: %ld materials, water effect %s sound %s", tag_get_name(tag_index), (int)e,
					(long)effect->materials.count, water && water->effect.index != NONE ? tag_get_name(water->effect.index) : "none",
					water && water->sound.index != NONE ? tag_get_name(water->sound.index) : "none");
			}
		}
	}
	object_iterator_new(&iterator, _object_mask_vehicle | _object_mask_biped | _object_mask_projectile | _object_mask_item, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		float at[3], depth;
		char const *name;

		if (object->object.parent_object_index != NONE ||
			(object->object.type != _object_type_projectile && game_time_get() % 10 != 0))
		{
			continue;
		}
		at[0] = object->object.position.x;
		at[1] = object->object.position.y;
		at[2] = object->object.position.z;
		/* (not a held or hidden object's place, the world's origin) */
		if ((at[0] == 0.0f && at[1] == 0.0f && at[2] == 0.0f) || !h3_water_depth_raw(at, &depth) || depth < -2.0f)
			continue;
		name = tag_get_name(object->definition_index);
		/* (a vehicle's physics tag's water values, once each) */
		if (object->object.type == _object_type_vehicle)
		{
			static long seen[16];
			static int seen_count;
			struct object_definition const *definition = object_definition_get(object->definition_index);
			int k;

			for (k = 0; k < seen_count && seen[k] != object->definition_index; k++)
				;
			if (k == seen_count && seen_count < 16 && definition && definition->object.physics.index != NONE)
			{
				struct physics_definition const *physics = physics_definition_get(definition->object.physics.index);
				real volume = 0.0f;
				short m;

				seen[seen_count++] = object->definition_index;
				for (m = 0; m < physics->mass_points.count; m++)
				{
					struct mass_point_definition const *point = TAG_BLOCK_GET_ELEMENT(&physics->mass_points, m, struct mass_point_definition);

					if (point->density > 0.0f)
						volume += point->mass / point->density;
				}
				platform_log("h3 water: %s physics %s: mass %.2f density %.3f, water friction %.3f depth %.3f density %.3f, "
					"%ld mass points (sum mass/density %.3f: floats when x water density > mass), air friction %.4f, gravity scale %.2f",
					name ? name : "?", tag_get_name(definition->object.physics.index), physics->mass, physics->density, physics->water_friction,
					physics->water_depth, physics->water_density, (long)physics->mass_points.count, volume, physics->air_friction,
					physics->gravity_scale);
			}
		}
		platform_log("h3 water: t %ld %s %lx %s at %.3f %.3f %.3f v %.3f %.3f %.3f (%.2f wu/s) depth %.3f flags%s%s%s",
			game_time_get(), object->object.type == _object_type_vehicle ? "vehicle" : object->object.type == _object_type_biped ? "biped" :
			object->object.type == _object_type_projectile ? "projectile" : "item", (unsigned long)iterator.index,
			name ? name : "?", at[0], at[1], at[2], object->object.translational_velocity.i * 30.0f,
			object->object.translational_velocity.j * 30.0f, object->object.translational_velocity.k * 30.0f,
			magnitude3d(&object->object.translational_velocity) * 30.0f, depth,
			TEST_FLAG(object->object.flags, _object_on_media_bit) ? " on" : "",
			TEST_FLAG(object->object.flags, _object_partially_under_media_bit) ? " partly" : "",
			TEST_FLAG(object->object.flags, _object_wholly_under_media_bit) ? " wholly" : "");
	}
}
