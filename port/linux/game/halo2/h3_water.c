/*
H3_WATER.C

port: Halo 3's water volumes on a Halo 3 level (h3_water.h).

What the map has (the structure design tag, sddt, each structure BSP
reference's 0x10; Assembly's Halo 3 plugin, checked on the owner's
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
#include "physics/physics.h"
#include "h2_vehicle_physics.h"
#include "text/text_group.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean halo3_mode_active(void);
void h2_object_sleep_wake(long object_index);
void player_control_set_facing(short local_player_index, real_vector3d const *facing_direction);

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

/* a live ripple (Halo 3's ripple buffer's stamps): where, when, how long,
its definition, scaled */
enum
{
	H3_WATER_RIPPLES = 160,
	H3_WATER_PARTICLES = 768,
	H3_WATER_BUFFER_SIDE = 256
};
#define H3_WATER_BUFFER_WORLD 40.0f
static struct
{
	float x, y, start, duration, scale;
	int kind;
} h3_water_ripple[H3_WATER_RIPPLES];
static long h3_water_ripple_next;
static struct
{
	float p[3], v[3], start, life, size, scale[2], alpha, surface, rotation;
	long bitmap;
	boolean additive;
} h3_water_particle[H3_WATER_PARTICLES];
static long h3_water_particle_next;
static unsigned long h3_water_random_seed = 0x2545F491UL;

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

static boolean h3_water_splashes_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_WATER_SPLASHES") && getenv("HALO_H3_WATER_SPLASHES")[0] == '0');
	return on;
}

/* a kind's splash at x y on the surface (z), scaled: its ripple stamped,
its emitters' particles born */
static void h3_water_splash(int kind, float x, float y, float surface, float scale)
{
	struct h3_water_splash const *s;
	long e;
	float now = h3_water_now();

	if (kind < 0 || kind >= H3_WATER_SPLASH_KINDS || !h3_water_splash_live_valid[kind] || !h3_water_splashes_on())
		return;
	s = &h3_water_splash_live[kind];
	if (s->has_ripple)
	{
		long n = h3_water_ripple_next++ % H3_WATER_RIPPLES;
		struct h3_water_ripple_definition const *r = &s->ripple;
		float spread = r->random * (2.0f * h3_water_random() - 1.0f);

		h3_water_ripple[n].x = x + spread;
		h3_water_ripple[n].y = y + r->random * (2.0f * h3_water_random() - 1.0f);
		h3_water_ripple[n].start = now;
		h3_water_ripple[n].duration = r->duration[0] + (r->duration[1] - r->duration[0]) * h3_water_random();
		h3_water_ripple[n].scale = scale;
		h3_water_ripple[n].kind = kind;
	}
	for (e = 0; e < s->emitter_count; e++)
	{
		struct h3_water_emitter const *m = &s->emitters[e];
		long count = (long)(m->start_count[0] + (m->start_count[1] - m->start_count[0]) * h3_water_random() + 0.5f), k;

		/* (a continuing emitter - a rate, no starting count -: what it makes
		in a tick's emission) */
		if (count <= 0 && m->rate[1] > 0.0f)
			count = (long)(m->rate[1] * 0.25f + h3_water_random());
		/* (a rate this reads as none - a curve of the effect's own inputs,
		the tyres' rolling sprays -: a few each time the splash is made) */
		if (count <= 0)
			count = 2 + (long)(3.0f * h3_water_random());
		if (count > 24)
			count = 24;
		for (k = 0; k < count; k++)
		{
			long n = h3_water_particle_next++ % H3_WATER_PARTICLES;
			float a = 6.2831853f * h3_water_random(), d = m->radius * sqrtf(h3_water_random()) * scale;
			float cone = m->angle * 0.0174533f * h3_water_random(), around = 6.2831853f * h3_water_random();
			float speed = (m->velocity[0] + (m->velocity[1] - m->velocity[0]) * h3_water_random()) * sqrtf(scale);

			/* (no speed read - a curve of the effect's inputs -: a little up) */
			if (speed < 0.15f)
				speed = 0.2f + 0.5f * h3_water_random();

			h3_water_particle[n].p[0] = x + d * (float)cos(a);
			h3_water_particle[n].p[1] = y + d * (float)sin(a);
			h3_water_particle[n].p[2] = surface + 0.01f;
			/* (out along the surface's up, within the emission angle) */
			h3_water_particle[n].v[0] = speed * (float)sin(cone) * (float)cos(around);
			h3_water_particle[n].v[1] = speed * (float)sin(cone) * (float)sin(around);
			h3_water_particle[n].v[2] = speed * (float)cos(cone);
			h3_water_particle[n].start = now;
			h3_water_particle[n].life = m->lifespan[0] + (m->lifespan[1] - m->lifespan[0]) * h3_water_random();
			h3_water_particle[n].size = (m->size[0] + (m->size[1] - m->size[0]) * h3_water_random()) * scale;
			h3_water_particle[n].scale[0] = m->scale[0] > 0.0f ? m->scale[0] : 1.0f;
			h3_water_particle[n].scale[1] = m->scale[1] > 0.0f ? m->scale[1] : 1.0f;
			/* (its alpha: a curve over its life, most of them from 0 up and
			back - the curve's shape is not read: its largest end, or 0.8) */
			h3_water_particle[n].alpha = MAX(m->alpha[0], m->alpha[1]) > 0.05f ? MAX(m->alpha[0], m->alpha[1]) : 0.8f;
			h3_water_particle[n].surface = surface;
			h3_water_particle[n].rotation = 6.2831853f * h3_water_random();
			h3_water_particle[n].bitmap = m->bitmap;
			h3_water_particle[n].additive = m->additive;
		}
	}
	if (h3_water_logging())
		platform_log("h3 water: t %ld splash %s at %.2f %.2f %.2f x%.2f", game_time_get(), s->name, x, y, surface, scale);
}

/* (a tick) the particles moved: gravity, a little drag, gone when their
life ends or they fall back under the surface */
static void h3_water_particles_update(void)
{
	long i;
	float now = h3_water_now(), g = global_gravity * 900.0f;

	for (i = 0; i < H3_WATER_PARTICLES; i++)
	{
		float *p = h3_water_particle[i].p, *v = h3_water_particle[i].v;

		if (h3_water_particle[i].life <= 0.0f)
			continue;
		if (now - h3_water_particle[i].start > h3_water_particle[i].life || (p[2] < h3_water_particle[i].surface - 0.02f && v[2] < 0.0f))
		{
			h3_water_particle[i].life = 0.0f;
			continue;
		}
		v[2] -= g / 30.0f;
		v[0] *= 0.98f, v[1] *= 0.98f;
		p[0] += v[0] / 30.0f, p[1] += v[1] / 30.0f, p[2] += v[2] / 30.0f;
	}
}

long h3_water_particles(
	struct h3_water_particle_draw *out,
	long maximum)
{
	long i, count = 0;
	float now = h3_water_now() + 0.0f;

	for (i = 0; i < H3_WATER_PARTICLES && count < maximum; i++)
	{
		float u;

		if (h3_water_particle[i].life <= 0.0f || h3_water_particle[i].bitmap == NONE)
			continue;
		u = (now - h3_water_particle[i].start) / h3_water_particle[i].life;
		if (u < 0.0f)
			u = 0.0f;
		out[count].x = h3_water_particle[i].p[0];
		out[count].y = h3_water_particle[i].p[1];
		out[count].z = h3_water_particle[i].p[2];
		out[count].size = h3_water_particle[i].size *
			(h3_water_particle[i].scale[0] + (h3_water_particle[i].scale[1] - h3_water_particle[i].scale[0]) * u);
		/* (in fast, out over its life) */
		out[count].alpha = h3_water_particle[i].alpha * MIN(1.0f, u * 8.0f) * (1.0f - u);
		out[count].rotation = h3_water_particle[i].rotation;
		out[count].bitmap = h3_water_particle[i].bitmap;
		out[count].additive = h3_water_particle[i].additive;
		count++;
	}
	return count;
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
	made_at = now, made_x = x0, made_y = y0;
	memset(height, 0, sizeof(height));
	memset(foam, 0, sizeof(foam));
	for (i = 0; i < H3_WATER_RIPPLES; i++)
	{
		struct h3_water_ripple_definition const *r;
		float age = now - h3_water_ripple[i].start, u, amplitude, radius, reach, foam_reach, foam_amount, rx, ry;
		int ax, bx, ay, by, tx, ty;

		if (h3_water_ripple[i].duration <= 0.0f || age < 0.0f || age > h3_water_ripple[i].duration)
			continue;
		r = &h3_water_splash_live[h3_water_ripple[i].kind].ripple;
		u = age / h3_water_ripple[i].duration;
		amplitude = r->amplitude * h3_water_ripple[i].scale *
			(u < r->rise && r->rise > 0.0f ? h3_water_transition(r->rise_function, u / r->rise) :
			1.0f - h3_water_transition(r->descend_function, r->rise < 1.0f ? (u - r->rise) / (1.0f - r->rise) : 1.0f));
		radius = (r->radius + r->spread * (1.0f + r->bias) * age) * sqrtf(h3_water_ripple[i].scale);
		foam_reach = TEST_FLAG(r->flags, 2) && r->foam_duration > age ? r->foam_radius + r->foam_fade : 0.0f;
		foam_amount = foam_reach > 0.0f ? 1.0f - h3_water_transition(r->foam_function, age / r->foam_duration) : 0.0f;
		reach = MAX(radius, foam_reach);
		rx = h3_water_ripple[i].x - x0, ry = h3_water_ripple[i].y - y0;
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
					/* (the pendulum's rings, turning; else one swell out to the
					radius - the pattern array's shapes are not read) */
					if (TEST_FLAG(r->flags, 1))
						height[ty * n + tx] += amplitude * (1.0f - w) *
							(float)cos(6.2831853f * (r->phase_repeat * w - r->phase_speed * age));
					else
						height[ty * n + tx] += amplitude * (float)sin(3.14159265f * w) * (1.0f - w);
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
	h3_water_ripples_clear();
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
				struct h2vp_definition const *candidate = (struct h2vp_definition const *)entry->string.address;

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

/* (once a level, with Halo 3's splashes read) the stand-in kit's water
effects taken out: every material effects tag's water slot (material 28,
_material_water - the white spray of a footstep, a tyre, an impact) keeps
its sound, its effect none; Halo 3's own splashes are made here */
static void h3_water_ce_effects_off(void)
{
	static long done_for = -1;
	struct tag_iterator tags;
	long tag_index, cleared = 0;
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
		}
	}
	platform_log("h3 water: the stand-in kit's water effects off (%ld), Halo 3's splashes on", cleared);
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
				h3_water_splash(strstr(name, "grenade") ? H3_WATER_SPLASH_TINY : strstr(name, "rocket") ? H3_WATER_SPLASH_EXPLOSION_MEDIUM :
					strstr(name, "plasma") || strstr(name, "needle") ? H3_WATER_SPLASH_PLASMA_MEDIUM :
					strstr(name, "sniper") || strstr(name, "laser") || strstr(name, "gauss") ? H3_WATER_SPLASH_BULLET_LARGE :
					H3_WATER_SPLASH_BULLET_MEDIUM, at[0], at[1], at[2] + depth, 1.0f);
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
			if (wet <= 0.0f)
				break;
			if (wet > 1.0f)
				wet = 1.0f;
			if (w && (current[0] != 0.0f || current[1] != 0.0f))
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
			/* (Halo 3's: going in hard, its collision's; moving through, its
			tyres' rolling in water - the small one for a light vehicle, the
			Mongoose's - and the moving object's ripple) */
			{
				boolean small = w && w->mass < 1000.0f;

				if (depth + v->k <= -0.05f * height && v->k < -1.5f / 30.0f)
					h3_water_splash(small ? H3_WATER_SPLASH_VEHICLE_HIT_SMALL : H3_WATER_SPLASH_VEHICLE_HIT, at[0], at[1], at[2] + depth, 1.0f);
				if (speed > 0.5f && now % 5 == 0)
					h3_water_splash(small ? H3_WATER_SPLASH_ROLL_SMALL : H3_WATER_SPLASH_ROLL, at[0], at[1], at[2] + depth, MIN(1.5f, 0.5f + 0.15f * speed));
				if (speed > 0.3f && now % 3 == 0)
					h3_water_splash(H3_WATER_SPLASH_MOVE_LARGE, at[0] - v->i * 15.0f, at[1] - v->j * 15.0f, at[2] + depth, 1.0f);
			}
			break;
		}
		case _object_type_biped:
		{
			/* (Halo 3's: landing in it, the jump land's; falling in deep, the
			body's collision; wading, the footsteps' - walk or run - each step,
			and the moving object's ripple; standing, a small one now and
			then) */
			if (depth > 0.0f && depth + v->k <= 0.0f && v->k < -2.0f / 30.0f)
				h3_water_splash(depth > 0.5f ? H3_WATER_SPLASH_BODY : H3_WATER_SPLASH_LAND, at[0], at[1], at[2] + depth, 1.0f);
			if (depth > 0.0f && depth < 0.75f)
			{
				if (speed > 0.3f && now % (speed > 1.6f ? 9 : 12) == 0)
					h3_water_splash(speed > 1.6f ? H3_WATER_SPLASH_STEP_RUN : H3_WATER_SPLASH_STEP_WALK, at[0], at[1], at[2] + depth, 1.0f);
				if (speed > 0.3f && now % 4 == 0)
					h3_water_splash(H3_WATER_SPLASH_MOVE_MEDIUM, at[0], at[1], at[2] + depth, 1.0f);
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

	/* (a test's: HALO_H3_WATER_PLACE="tick:x:y:z:yaw[:vehicle[:speed]];..."
	- at that tick the first local player's unit, or the vehicle it is in,
	put there facing yaw degrees, at rest (or sent off forward at speed
	world units a second); with a vehicle's name, the player first put in
	the nearest such vehicle's driver's seat; HALO_H3_WATER=0 too, for a run
	without water) */
	{
		char const *place = getenv("HALO_H3_WATER_PLACE");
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
					float pitch = getenv("HALO_H3_WATER_PITCH") ? (float)atof(getenv("HALO_H3_WATER_PITCH")) * 3.14159265f / 180.0f : 0.0f;
					real_vector3d facing;

					facing.i = forward.i * (real)cos(pitch), facing.j = forward.j * (real)cos(pitch), facing.k = (real)sin(pitch);
					player_control_set_facing(0, &facing);
				}
				platform_log("h3 water: placed %s at %.2f %.2f %.2f yaw %.0f speed %.1f", tag_get_name(placed->definition_index), x, y, z, yaw, speed);
			}
		}
		}
	}
	/* (a test's: HALO_H3_WATER_ITEM="tick:x:y:z[:name];..." - at that tick
	the loose weapon or equipment nearest there whose tag's name has name
	put there, at rest no more: a dropped weapon) */
	{
		char const *place = getenv("HALO_H3_WATER_ITEM");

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
