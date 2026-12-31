/*
H2_PARTICLE_STYLES.C

(port) Halo 2's particles' size, alpha and colour over their lives, in
their tags' reserved bytes: h2_particle_styles.h. The layout (offsets of
the particle tag, struct particle_definition):
0x34  a particle model's mesh's address (h2_particle_mesh), 0 a sprite
0x6C  'h2fx'
0x70  flags (H2_PARTICLE_STYLE_*), a byte; the tint's weight or the layers, a byte; the
      sort bias, a signed byte (world units); a Halo 3 particle's self acceleration's number, a byte (0 none)
0xA0  scale samples, a byte each (255: 1)        (reservedA0[2])
0xE0  colour samples, red, green, blue a byte    (its shader's reserved bytes before the secondary map)
0x150 alpha samples, a byte each                 (its shader's reserved bytes after the zsprite scale)
*/

#include "h2_particle_styles.h"
#include "render_epoch.h"
#include "h2_make_state.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	STYLE_MARK = 0x6C,
	STYLE_FLAGS = 0x70,
	STYLE_SCALE = 0xA0,
	STYLE_COLOR = 0xE0,
	STYLE_ALPHA = 0x150,
	STYLE_GRAVITY = 0x7C,   /* (reserved7C) */
	STYLE_DRAG = 0x94,      /* (reserved94) */
	STYLE_BEAM = 0xAE,      /* (padAE) 1 a piece of a beam: the flags' byte is full */
	STYLE_MOTION_BLUR = 0xAF, /* (padAE's second byte) a Halo 3 particle's motion blur translation scale, 25ths (0 none) */
	STYLE_MESH = 0x34,      /* (reserved34) a particle model's mesh's address, 0 none */
	/* an attached particle system (h2_particle_child): the child's tag
	index after the colour samples; its rate a tick after the distortion
	scale; its velocity (a twentieth of a world unit a second, 0..12.75),
	the lower bound's fraction of it, its cone (of a half turn) and its
	radius (hundredths of a world unit, 0..2.55) bytes; the radius's lower
	bound's fraction of it in the style's spare byte */
	STYLE_CHILD = 0xF8,
	STYLE_CHILD_RATE = 0x15C,
	STYLE_CHILD_BYTES = 0x160,
	STYLE_CHILD_RADIUS_RATIO = 0x73,
	/* a sprite's stretch over its life (one with no child, whose bytes these are): which side of it, and its samples,
	each a stretch of 2 to the (byte - 128) / 24 */
	STYLE_STRETCH_SIDE = 0x73,
	STYLE_STRETCH = 0x15C,
	STYLE_MARK_VALUE = ('h' << 24) | ('2' << 16) | ('f' << 8) | 'x',
};

/* (the desktop's d3d8_gl.c sets it: a draw's fragment program of the
caller's own - rasterizer_xbox_transparent_geometry.c's Halo 2 distortion
particles; NULL elsewhere, and they are not drawn) */
void (*halo_custom_fragment_program)(const char *source, const float *uniforms, int vec4_count) = NULL;
/* (set by bgfx's device, d3d8_bgfx.inl: a pass of Halo 2's that is bgfx's
alone asks it - h2_materials_render.c's lightmap specular) */
int halo_custom_fragment_bgfx = 0;

/* ---------- private code */

static unsigned char style_byte(float value)
{
	return (unsigned char)(value <= 0.0f ? 0 : value >= 1.0f ? 255 : (int)(value * 255.0f + 0.5f));
}

/* (an edge fade's range, degrees, by its number: 0 none) */
static float const edge_ranges[8] = { 0.0f, 10.0f, 15.0f, 20.0f, 25.0f, 30.0f, 35.0f, 55.0f };

/* a sample's value at fraction (0..1) of the samples, linear between */
static float style_sample(unsigned char const *samples, int stride, float fraction, int channel)
{
	float at = fraction * (float)(H2_PARTICLE_STYLE_SAMPLES - 1);
	int k;
	float a, b;

	if (!(at > 0.0f))
		at = 0.0f;
	if (at >= (float)(H2_PARTICLE_STYLE_SAMPLES - 1))
		at = (float)(H2_PARTICLE_STYLE_SAMPLES - 1) - 0.0001f;
	k = (int)at;
	a = samples[k * stride + channel] / 255.0f;
	b = samples[(k + 1) * stride + channel] / 255.0f;
	return a + (b - a) * (at - (float)k);
}

/* ---------- public code */

/* (a test's log of Halo 3's particles' motion is wanted - HALO_H3_FX_ACCEL_LOG=2, h2_particle_draw.c: read once, as
the first self acceleration table is cleared) */
static int halo3_particle_log;

/* (h2_particle_styles.h) */
int h2_particle_children_written;
int h2_particle_styles_written;

void h2_particle_style_write(void *definition, struct h2_particle_style const *style)
{
	unsigned char *p = (unsigned char *)definition;
	unsigned long mark = STYLE_MARK_VALUE;
	int s, c;

	h2_particle_styles_written = 1;
	memcpy(p + STYLE_MARK, &mark, 4);
	p[STYLE_FLAGS] = (unsigned char)style->flags;
	p[STYLE_FLAGS + 1] = (style->flags & H2_PARTICLE_STYLE_TINT) ? style_byte(style->tint_white) : 0;
	{
		float bias = style->sort_bias < -127.0f ? -127.0f : style->sort_bias > 127.0f ? 127.0f : style->sort_bias;

		p[STYLE_FLAGS + 2] = (unsigned char)(signed char)(bias < 0.0f ? bias - 0.5f : bias + 0.5f);
	}
	p[STYLE_FLAGS + 3] = (style->flags & H2_PARTICLE_STYLE_MOTION) ? style->acceleration : 0;
	p[STYLE_BEAM] = (style->flags & H2_PARTICLE_STYLE_BEAM) != 0;
	p[STYLE_MOTION_BLUR] = (unsigned char)(style->motion_blur <= 0.0f ? 0 : style->motion_blur >= 10.2f ? 255 : (int)(style->motion_blur * 25.0f + 0.5f));
	/* (its edge fade in the same byte: the second angle in fives, the first by its place in edge_ranges) */
	if (style->edge_fade[0] > 0.0f)
	{
		int k, nearest = 1, from = (int)(style->edge_fade[1] / 5.0f + 0.5f);

		for (k = 2; k < 8; k++)
		{
			if (fabsf(edge_ranges[k] - style->edge_fade[0]) < fabsf(edge_ranges[nearest] - style->edge_fade[0]))
				nearest = k;
		}
		p[STYLE_STRETCH_SIDE] = (unsigned char)((nearest << 5) | ((from < 0 ? 0 : from > 7 ? 7 : from) << 2));
	}
	if (style->stretch_side)
	{
		p[STYLE_STRETCH_SIDE] |= style->stretch_side;
		for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
		{
			float at = 128.5f + 24.0f * log2f(style->stretch[s] > 0.03f ? style->stretch[s] : 0.03f);

			p[STYLE_STRETCH + s] = (unsigned char)(at < 1.0f ? 1.0f : at > 255.0f ? 255.0f : at);
		}
	}
	for (s = 0; s < H2_PARTICLE_STYLE_SAMPLES; s++)
	{
		p[STYLE_SCALE + s] = style_byte(style->scale[s]);
		p[STYLE_ALPHA + s] = style_byte(style->alpha[s]);
		for (c = 0; c < 3; c++)
			p[STYLE_COLOR + 3 * s + c] = style_byte(style->color[s][c]);
	}
	memcpy(p + STYLE_GRAVITY, &style->gravity, 4);
	memcpy(p + STYLE_DRAG, &style->drag, 4);
}

void h2_particle_style_child_write(void *definition, struct h2_particle_child const *child)
{
	unsigned char *p = (unsigned char *)definition;
	unsigned long index = (unsigned long)child->definition_index;
	float v1 = child->velocity[1] < 0.0f ? 0.0f : child->velocity[1], r1 = child->radius[1] < 0.0f ? 0.0f : child->radius[1];

	h2_particle_children_written = 1;

	memcpy(p + STYLE_CHILD, &index, 4);
	memcpy(p + STYLE_CHILD_RATE, &child->rate, 4);
	p[STYLE_CHILD_BYTES] = (unsigned char)(v1 * 20.0f > 255.0f ? 255 : (int)(v1 * 20.0f + 0.5f));
	p[STYLE_CHILD_BYTES + 1] = style_byte(v1 > 0.0f ? child->velocity[0] / v1 : 1.0f);
	p[STYLE_CHILD_BYTES + 2] = style_byte(child->cone / 3.14159265f);
	p[STYLE_CHILD_BYTES + 3] = (unsigned char)(r1 * 100.0f > 255.0f ? 255 : (int)(r1 * 100.0f + 0.5f));
	p[STYLE_CHILD_RADIUS_RATIO] = style_byte(r1 > 0.0f ? child->radius[0] / r1 : 1.0f);
}

int h2_particle_style_child(void const *definition, struct h2_particle_child *child)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark, index;

	memcpy(&mark, p + STYLE_MARK, 4);
	if (mark != STYLE_MARK_VALUE)
		return 0;
	memcpy(&index, p + STYLE_CHILD, 4);
	if (index == 0 || index == 0xFFFFFFFFUL)
		return 0;
	child->definition_index = (long)index;
	memcpy(&child->rate, p + STYLE_CHILD_RATE, 4);
	child->velocity[1] = p[STYLE_CHILD_BYTES] / 20.0f;
	child->velocity[0] = child->velocity[1] * p[STYLE_CHILD_BYTES + 1] / 255.0f;
	child->cone = p[STYLE_CHILD_BYTES + 2] / 255.0f * 3.14159265f;
	child->radius[1] = p[STYLE_CHILD_BYTES + 3] / 100.0f;
	child->radius[0] = child->radius[1] * p[STYLE_CHILD_RADIUS_RATIO] / 255.0f;
	return child->rate > 0.0f && child->radius[1] > 0.0f;
}

int h2_particle_style_motion(void const *definition, float velocity[3], float dt)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark;
	float gravity, drag, keep;

	memcpy(&mark, p + STYLE_MARK, 4);
	if (mark != STYLE_MARK_VALUE || !(p[STYLE_FLAGS] & H2_PARTICLE_STYLE_MOTION))
		return 0;
	memcpy(&gravity, p + STYLE_GRAVITY, 4);
	memcpy(&drag, p + STYLE_DRAG, 4);
	/* (the world's gravity, this engine's: 0.0035651792 a tick squared) */
	velocity[2] -= gravity * 3.2086613f * dt;
	if (p[STYLE_FLAGS + 3])
		h3_particle_accelerate(p[STYLE_FLAGS + 3], velocity, dt);
	else if (halo3_particle_log)
		h3_particle_motion_log(velocity, dt);
	keep = 1.0f - drag * dt;
	if (keep < 0.0f)
		keep = 0.0f;
	if (keep < 1.0f)
	{
		velocity[0] *= keep;
		velocity[1] *= keep;
		velocity[2] *= keep;
	}
	return 1;
}

/* ---------- Halo 3's self accelerations (h2_particle_styles.h) */

#if defined(HALO_VITA)
void platform_log(char const *format, ...);

/* (the Vita: made on the make's first one, in the Halo 2 modes' heap - this unit's calloc and free, h2_heap.h - and let
go at the next clear: 81 KB less of the program's static memory, held only while a level that has them is up) */
static struct h3_particle_accelerations_table
#else
static struct
#endif
{
	struct h3_particle_acceleration entries[H3_PARTICLE_ACCELERATIONS];
	/* (each entry's ends as a turn: the first end's direction, the direction a quarter turn from it toward the second,
	the angle between them, their lengths) */
	struct { float along[3], aside[3], angle, length[2]; } turns[H3_PARTICLE_ACCELERATIONS];
	int count;
#if defined(HALO_VITA)
} *accelerations_made;
#define accelerations (*accelerations_made)
#define ACCELERATIONS_COUNT (accelerations_made ? accelerations_made->count : 0)
#else
} accelerations;
#define ACCELERATIONS_COUNT accelerations.count
/* (the level's make fills it - h3_particle_acceleration_add -, the particles read it as they move: a kept level brings it
back, h2_make_state.h) */
H2_MAKE_STATE(accelerations);
#endif

void h3_particle_accelerations_clear(void)
{
#if defined(HALO_VITA)
	free(accelerations_made);
	accelerations_made = NULL;
#else
	accelerations.count = 0;
#endif
	halo3_particle_log = getenv("HALO_H3_FX_ACCEL_LOG") && atoi(getenv("HALO_H3_FX_ACCEL_LOG")) >= 2;
}

static float vector_length(float const v[3])
{
	return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

unsigned char h3_particle_acceleration_add(struct h3_particle_acceleration const *acceleration)
{
	float a = vector_length(acceleration->from), b = vector_length(acceleration->to), dot, side;
	float const *first = a > 0.0f ? acceleration->from : acceleration->to;
	float first_length = a > 0.0f ? a : b;
	int i, k;

#if defined(HALO_VITA)
	if (!accelerations_made)
	{
		if (!(accelerations_made = calloc(1, sizeof(*accelerations_made))))
			return 0;
		platform_log("h3 particles: the self accelerations' table made (%lu KB)", (unsigned long)(sizeof(*accelerations_made) >> 10));
	}
#endif
	for (i = 0; i < accelerations.count; i++)
	{
		if (!memcmp(&accelerations.entries[i], acceleration, sizeof(*acceleration)))
			return (unsigned char)(i + 1);
	}
	if (accelerations.count >= H3_PARTICLE_ACCELERATIONS || !(first_length > 0.0f))
		return 0;
	i = accelerations.count++;
	accelerations.entries[i] = *acceleration;
	accelerations.turns[i].length[0] = a;
	accelerations.turns[i].length[1] = b;
	accelerations.turns[i].angle = 0.0f;
	for (k = 0; k < 3; k++)
	{
		accelerations.turns[i].along[k] = first[k] / first_length;
		accelerations.turns[i].aside[k] = 0.0f;
	}
	if (a > 0.0f && b > 0.0f)
	{
		float const *along = accelerations.turns[i].along;
		float aside[3];

		dot = (acceleration->from[0] * acceleration->to[0] + acceleration->from[1] * acceleration->to[1] +
			acceleration->from[2] * acceleration->to[2]) / (a * b);
		dot = dot < -1.0f ? -1.0f : dot > 1.0f ? 1.0f : dot;
		for (k = 0; k < 3; k++)
			aside[k] = acceleration->to[k] / b - dot * along[k];
		side = vector_length(aside);
		if (side > 1e-5f)
		{
			accelerations.turns[i].angle = atan2f(side, dot);
			for (k = 0; k < 3; k++)
				accelerations.turns[i].aside[k] = aside[k] / side;
		}
		else if (dot < 0.0f)
		{
			/* (ends exactly opposite name no plane to turn in: the level one, about the world's up - a stand-in;
			the maps' opposite ends are a little off opposite, in a plane of their own) */
			aside[0] = -along[1], aside[1] = along[0], aside[2] = 0.0f;
			side = vector_length(aside);
			if (!(side > 1e-5f))
				aside[0] = 1.0f, aside[1] = 0.0f, side = 1.0f;
			accelerations.turns[i].angle = 3.14159265f;
			for (k = 0; k < 3; k++)
				accelerations.turns[i].aside[k] = aside[k] / side;
		}
	}
	return (unsigned char)(i + 1);
}

/* a random 0..1 of a particle's seed and an input's number */
static float acceleration_random(unsigned long seed, unsigned char number)
{
	unsigned long h = (seed & 0xFFFFFFFFUL) * 2654435761UL + (unsigned long)(number + 1) * 0x9E3779B9UL;

	h &= 0xFFFFFFFFUL;
	h ^= h >> 15, h = (h * 2246822519UL) & 0xFFFFFFFFUL, h ^= h >> 13, h = (h * 3266489917UL) & 0xFFFFFFFFUL, h ^= h >> 16;
	return (float)(h & 0xFFFFFFUL) / (float)0xFFFFFFUL;
}

static float acceleration_input(unsigned char kind, unsigned char number, float age, unsigned long seed)
{
	float v = kind == H3_PARTICLE_INPUT_AGE ? age : kind == H3_PARTICLE_INPUT_RANDOM ? acceleration_random(seed, number) : 0.5f;

	return !(v > 0.0f) ? 0.0f : v > 1.0f ? 1.0f : v;
}

int h3_particle_acceleration(unsigned char number, float age, unsigned long seed, float acceleration[3], int *local)
{
	struct h3_particle_acceleration const *e;
	float x, r, at, low, high, value, length, turn, c, s;
	int i, k;

	acceleration[0] = acceleration[1] = acceleration[2] = 0.0f;
	if (number < 1 || number > ACCELERATIONS_COUNT)
		return 0;
	i = number - 1;
	e = &accelerations.entries[i];
	if (local)
		*local = e->local;
	x = acceleration_input(e->input, e->input_number, age, seed);
	r = acceleration_input(e->range, e->range_number, age, seed);
	at = x * (float)(H3_PARTICLE_ACCELERATION_SAMPLES - 1);
	k = (int)at;
	if (k > H3_PARTICLE_ACCELERATION_SAMPLES - 2)
		k = H3_PARTICLE_ACCELERATION_SAMPLES - 2;
	at -= (float)k;
	low = e->low[k] + (e->low[k + 1] - e->low[k]) * at;
	high = e->high[k] + (e->high[k + 1] - e->high[k]) * at;
	value = low + (high - low) * r;
	length = accelerations.turns[i].length[0] > 0.0f && accelerations.turns[i].length[1] > 0.0f ?
		accelerations.turns[i].length[0] + (accelerations.turns[i].length[1] - accelerations.turns[i].length[0]) * value :
		accelerations.turns[i].length[0] > 0.0f ? accelerations.turns[i].length[0] * (1.0f - value) : accelerations.turns[i].length[1] * value;
	turn = accelerations.turns[i].angle * value;
	c = cosf(turn), s = sinf(turn);
	for (k = 0; k < 3; k++)
		acceleration[k] = length * (c * accelerations.turns[i].along[k] + s * accelerations.turns[i].aside[k]);
	return 1;
}

/* whether h2_effects.c wrote the particle */
int h2_particle_marked(void const *definition)
{
	unsigned long mark;

	memcpy(&mark, (unsigned char const *)definition + STYLE_MARK, 4);
	return mark == STYLE_MARK_VALUE;
}

int h2_particle_style_vertical(void const *definition)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark;

	memcpy(&mark, p + STYLE_MARK, 4);
	return mark == STYLE_MARK_VALUE && (p[STYLE_FLAGS] & H2_PARTICLE_STYLE_VERTICAL) && !HALO_ENV_ONCE("HALO_H2_NO_VERTICAL");
}

int h2_particle_style_beam(void const *definition, float *along)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark;

	memcpy(&mark, p + STYLE_MARK, 4);
	if (mark != STYLE_MARK_VALUE || !p[STYLE_BEAM])
		return 0;
	if (along)
		memcpy(along, p + STYLE_DRAG, 4);
	return 1;
}

float h2_particle_style_sort_bias(void const *definition)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark;
	static int disabled = -1;

	memcpy(&mark, p + STYLE_MARK, 4);
	if (mark != STYLE_MARK_VALUE)
		return 0.0f;
	/* (HALO_H2_NO_SORT_BIAS: the groups sorted by their centroids alone, as before) */
	if (disabled < 0)
		disabled = getenv("HALO_H2_NO_SORT_BIAS") != NULL;
	return disabled ? 0.0f : (float)(signed char)p[STYLE_FLAGS + 2];
}

struct h2_particle_mesh const *h2_particle_style_mesh(void const *definition)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark, mesh;

	memcpy(&mark, p + STYLE_MARK, 4);
	if (mark != STYLE_MARK_VALUE)
		return NULL;
	memcpy(&mesh, p + STYLE_MESH, 4);
	return (struct h2_particle_mesh const *)H2_XP(mesh);
}

int h2_particle_style_apply(void const *definition, float age_fraction, float *scale, float *fade,
	float color_rgb[3], float pixels, float screen_height)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark;
	unsigned char flags;

	static int disabled = -1;

	memcpy(&mark, p + STYLE_MARK, 4);
	if (mark != STYLE_MARK_VALUE)
		return 0;
	/* (HALO_H2_NO_STYLES: as this engine draws them, tests) */
	if (disabled < 0)
		disabled = getenv("HALO_H2_NO_STYLES") != NULL;
	if (disabled)
		return 0;
	flags = p[STYLE_FLAGS];
	if (!(age_fraction >= 0.0f))
		age_fraction = 0.0f;
	if (age_fraction > 1.0f)
		age_fraction = 1.0f;
	if (flags & H2_PARTICLE_STYLE_SCALE)
		*scale *= style_sample(p + STYLE_SCALE, 1, age_fraction, 0);
	if (flags & H2_PARTICLE_STYLE_ALPHA)
		*fade *= style_sample(p + STYLE_ALPHA, 1, age_fraction, 0);
	if (flags & H2_PARTICLE_STYLE_COLOR)
	{
		int c;

		for (c = 0; c < 3; c++)
			color_rgb[c] *= style_sample(p + STYLE_COLOR, 3, age_fraction, c);
	}
	/* (Halo 2's particle_additive_tint: its pass draws the texel T times
	the colour D plus T^4 times 1 - D - a bright texel white whatever the
	colour, a dim one tinted. One colour a sprite here: D drawn toward
	white by a weight standing for T^3 over the sprite's bright part) */
	if (flags & H2_PARTICLE_STYLE_TINT)
	{
		float w = p[STYLE_FLAGS + 1] / 255.0f;
		int c;

		for (c = 0; c < 3; c++)
			color_rgb[c] += (1.0f - color_rgb[c]) * w;
	}
	/* (capped: no bigger than a share of the screen - the overdraw) */
	if (h2_particle_style_tier() == H2_PARTICLE_STYLE_TIER_CAPPED && screen_height > 0.0f && pixels > 0.0f)
	{
		float limit = H2_PARTICLE_STYLE_CAPPED_SCREEN * screen_height;
		float drawn = pixels * ((flags & H2_PARTICLE_STYLE_SCALE) ? style_sample(p + STYLE_SCALE, 1, age_fraction, 0) : 1.0f);

		if (drawn > limit)
			*scale *= limit / drawn;
	}
	return 1;
}

short h2_particle_style_tier(void)
{
	static short tier = -1;

	if (tier < 0)
	{
		char const *setting = getenv("HALO_H2_EFFECTS");

		/* (every platform full: Halo 2's particles as Halo 2 draws them -
		the Vita's capped tier (no particle over 0.6 of the screen's
		height, every emitter's count halved, no particle models,
		distortion, weather plates or debris) made the plasma rifles' and
		the plasma pistol's flashes small and thin, insider.5 tester; the
		owner's rule: accuracy before the frame rate. HALO_H2_EFFECTS=capped
		keeps the old tier for measurements) */
		tier = H2_PARTICLE_STYLE_TIER_FULL;
		if (setting && !strcmp(setting, "capped"))
			tier = H2_PARTICLE_STYLE_TIER_CAPPED;
		else if (setting && !strcmp(setting, "full"))
			tier = H2_PARTICLE_STYLE_TIER_FULL;
	}
	return tier;
}

float h2_particle_style_size_scale(void)
{
	char const *setting = HALO_ENV_ONCE("HALO_H2_EFFECTS_SIZE");
	float scale = setting ? (float)atof(setting) : 1.0f;

	return scale > 0.0f ? scale : 1.0f;
}

/* a Halo 2 particle drawn with its own
colour, alpha and size over its life - the samples h2_effects.c wrote from
its emitter's and particle's functions of its age (the 03a fires' dark
smoke: dark, fading in and out, where it was drawn white and opaque: this
engine's renderer had never read them). render_particles.c's HALO2 line
asks for each particle drawn: its definition, its shader's framebuffer
blend, its age and life; scale, fade and the colour (a, r, g, b) changed
when it answers 1. A Halo 2 level: every particle, its size too (a grenade's
burst, its fire and its smoke each start small, swell and go: drawn at their
largest and brightest for all of their lives they were white walls that
stayed). A Halo 3 one: the alpha-blended particles (blend 0: smoke, dust,
steam), without the size. HALO_H2_PARTICLE_LIFE: 1 the alpha-blended ones,
"all" every one, 0 none; HALO_H2_PARTICLE_LIFE_SIZE: 1 with the size, 0
without */
unsigned char h2_rules_level(void);
int h2_particle_rules(void);   /* (h2_particle_draw.c) */
#include <strings.h>
int h2_particle_style_grows(void const *definition)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark;
	char const *setting = HALO_ENV_ONCE("HALO_H2_PARTICLE_GROWS");

	memcpy(&mark, p + STYLE_MARK, 4);
	return mark == STYLE_MARK_VALUE && (p[STYLE_FLAGS] & H2_PARTICLE_STYLE_GROWS) && !(setting && !strcmp(setting, "0"));
}


int h2_particle_life_style(void const *definition, short blend, float age, float lifespan, float *scale, float *fade, float *argb)
{
	static int mode = -1, size = -1;
	float unscaled = 1.0f;
	int drawn_whole = h2_particle_rules();

	if (mode < 0)
	{
		char const *v = getenv("HALO_H2_PARTICLE_LIFE");
		char const *z = getenv("HALO_H2_PARTICLE_LIFE_SIZE");

		/* (case and the usual words) */
		if (!v || !*v)
			mode = 3;
		else if (!strcasecmp(v, "all"))
			mode = 2;
		else if (!strcmp(v, "0") || !strcasecmp(v, "off") || !strcasecmp(v, "false") || !strcasecmp(v, "no"))
			mode = 0;
		else
			mode = 1;
		size = !z || !*z ? 2 :
			!(!strcmp(z, "0") || !strcasecmp(z, "off") || !strcasecmp(z, "false") || !strcasecmp(z, "no"));
	}
	if (!mode)
		return 0;
	/* (a particle that grows from little over its life - a muzzle flash, small and bright at its start, large and
	gone at its end - drawn by its size, alpha and colour over its life whatever its blend: drawn at its largest and
	brightest for all of its life, the first-person flashes covered a third of the view. HALO_H2_PARTICLE_GROWS=0: as
	before) */
	if (h2_particle_style_grows(definition))
	{
		int styled = h2_particle_style_apply(definition, lifespan > 0.0f ? age / lifespan : 0.0f, scale, fade, argb + 1, 0.0f, 0.0f);

		/* (on a Halo 3 level, at the frame's exposure - h3_frame.h's h3_frame_particle_scale, k: the pass shows the level
		at it and what the effects drew as drawn. An added one's colour times k; a blended one's alpha times k, which
		shows the blend of the two at the frame's exposure, exactly (its own
		colour against the level's unexposed light, a casing or smoke was dark over a bright ground); a premultiplied
		one's both) */
		if (styled && (blend == 0 || blend == 3 || blend == 7))
		{
			extern float h3_frame_particle_scale(void);
			float k = h3_frame_particle_scale();

			int c;

			/* (held at 1: a colour past it is refused - real_argb_color_to_pixel32 -, and a frame darker than the
			bake's, k over 1, made one so) */
			for (c = 1; c <= 3 && blend != 0; c++)
				argb[c] = argb[c] * k < 1.0f ? argb[c] * k : 1.0f;
			if (blend != 3)
				*fade = *fade * k < 1.0f ? *fade * k : 1.0f;
		}
		return styled;
	}
	/* (a Halo 3 level's particles all are the kind above; any other is drawn so by Halo 2's rules alone) */
	if (!h2_rules_level())
		return 0;
	if ((mode == 1 || (mode == 3 && !drawn_whole)) && blend != 0)
		return 0;
	return h2_particle_style_apply(definition, lifespan > 0.0f ? age / lifespan : 0.0f, (size == 2 ? drawn_whole : size) ? scale : &unscaled, fade, argb + 1, 0.0f, 0.0f);
}

/* (h3_particle_motion_set's, for the next stretch: how many times, along which side) */
static float motion_pending = 1.0f;
static int motion_pending_side;

void h3_particle_motion_set(void const *definition, float const velocity[3], float radius, float drawn, float unscaled)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark;
	float speed, length;

	motion_pending = 1.0f;
	memcpy(&mark, p + STYLE_MARK, 4);
	if (mark != STYLE_MARK_VALUE || !p[STYLE_MOTION_BLUR] || !(radius > 0.0f))
		return;
	speed = sqrtf(velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2]);
	/* (its length as drawn: twice its radius, as large as the minimum pixel size made it) */
	length = 2.0f * radius * (unscaled > 0.0f && drawn > unscaled ? drawn / unscaled : 1.0f);
	if (!(speed > 0.0f) || !(length > 0.0f))
		return;
	/* (a frame: the game's tick) */
	motion_pending = 1.0f + speed / 30.0f * ((float)p[STYLE_MOTION_BLUR] / 25.0f) / length;
	if (motion_pending > 64.0f)
		motion_pending = 64.0f;
	motion_pending_side = (p[STYLE_FLAGS] & H2_PARTICLE_STYLE_VERTICAL) ? 2 : 1;
}

static void style_stretch(void const *definition, float age, float lifespan, float stretch[3]);

void h2_particle_style_stretch(void const *definition, float age, float lifespan, float stretch[3])
{
	float motion = motion_pending;

	motion_pending = 1.0f;
	style_stretch(definition, age, lifespan, stretch);
	/* (its flight in a frame is added to its length, whatever its aspect ratio made that: times it, a spark ten times
	as long as wide was drawn out ten flights long, a hair metres long from a bullet's impact.
	HALO_H3_FX_MOTION_TIMES=1: times it, as before) */
	if (motion != 1.0f)
	{
		int side = motion_pending_side == 2 ? 1 : 0;
		char const *times = HALO_ENV_ONCE("HALO_H3_FX_MOTION_TIMES");

		if (times && atoi(times))
			stretch[side] *= motion;
		else
			stretch[side] += motion - 1.0f;
	}
}

static void style_stretch(void const *definition, float age, float lifespan, float stretch[3])
{
	extern unsigned char halo3_mode_active(void);
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark, child;

	stretch[0] = stretch[1] = 1.0f;
	stretch[2] = 0.0f;
	memcpy(&mark, p + STYLE_MARK, 4);
	if (mark != STYLE_MARK_VALUE)
		return;
	/* (a Halo 3 sprite is as large as its size says, one frame of a sheet of sixteen as a whole image) */
	if (halo3_mode_active() && !HALO_ENV_ONCE("HALO_H3_NO_FRAME_SIZE"))
		stretch[2] = 1.0f;
	memcpy(&child, p + STYLE_CHILD, 4);
	if ((child != 0 && child != 0xFFFFFFFFUL) || ((p[STYLE_STRETCH_SIDE] & 3) != 1 && (p[STYLE_STRETCH_SIDE] & 3) != 2))
		return;
	stretch[(p[STYLE_STRETCH_SIDE] & 3) - 1] = exp2f((255.0f * style_sample(p + STYLE_STRETCH, 1, lifespan > 0.0f ? age / lifespan : 0.0f, 0) - 128.0f) / 24.0f);
}

int h2_particle_style_edge(void const *definition, float *from, float *to)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark, child;

	memcpy(&mark, p + STYLE_MARK, 4);
	memcpy(&child, p + STYLE_CHILD, 4);
	if (mark != STYLE_MARK_VALUE || (child != 0 && child != 0xFFFFFFFFUL) || !(p[STYLE_STRETCH_SIDE] >> 5))
		return 0;
	*from = 5.0f * (float)((p[STYLE_STRETCH_SIDE] >> 2) & 7);
	*to = *from + edge_ranges[p[STYLE_STRETCH_SIDE] >> 5];
	return 1;
}

void h2_particle_style_layers_write(void *definition, long layers, int soft, int both_sides)
{
	unsigned char *p = (unsigned char *)definition;

	/* (the byte is the tint's weight in a particle that has one; its top bit a soft one's, the next a mesh's drawn
	from both its sides) */
	if ((layers > 1 || soft || both_sides) && !(p[STYLE_FLAGS] & H2_PARTICLE_STYLE_TINT))
	{
		p[STYLE_FLAGS] |= H2_PARTICLE_STYLE_LAYERS;
		p[STYLE_FLAGS + 1] = (unsigned char)((layers > 63 ? 63 : layers < 1 ? 1 : layers) | (soft ? 0x80 : 0) | (both_sides ? 0x40 : 0));
	}
}

float h2_particle_style_nearer(void const *definition, float radius, float const *at, float const *eye)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark;
	float share, distance;

	memcpy(&mark, p + STYLE_MARK, 4);
	if (mark != STYLE_MARK_VALUE || !(p[STYLE_FLAGS] & H2_PARTICLE_STYLE_LAYERS) || !(p[STYLE_FLAGS + 1] & 0x80))
		return 0.0f;
	distance = sqrtf((eye[0] - at[0]) * (eye[0] - at[0]) + (eye[1] - at[1]) * (eye[1] - at[1]) + (eye[2] - at[2]) * (eye[2] - at[2]));
	if (!(distance > 0.0f))
		return 0.0f;
	share = radius / distance;
	return h2_particle_nearer_unblocked(share < 0.5f ? share : 0.5f, at, eye);
}

long h2_particle_style_layers(void const *definition)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark;

	memcpy(&mark, p + STYLE_MARK, 4);
	return mark == STYLE_MARK_VALUE && (p[STYLE_FLAGS] & H2_PARTICLE_STYLE_LAYERS) ? p[STYLE_FLAGS + 1] & 0x3F : 1;
}

int h2_particle_style_both_sides(void const *definition)
{
	unsigned char const *p = (unsigned char const *)definition;
	unsigned long mark;

	memcpy(&mark, p + STYLE_MARK, 4);
	return mark == STYLE_MARK_VALUE && (p[STYLE_FLAGS] & H2_PARTICLE_STYLE_LAYERS) && (p[STYLE_FLAGS + 1] & 0x40);
}

/* ---------- the Vita layer (warthog-vita): the bind (made_bind.h) - a level loaded with no make, the Vita's from a
PC-made level - kept at the file's end, apart from main's code */

#include "made_bind.h"

/* the accelerations as the effects' make added them: the made particles' styles name them by number */
void h3_particle_accelerations_bind(struct made_bind *bind)
{
	if (!made_bind_writing(bind))
		h3_particle_accelerations_clear();
#if defined(HALO_VITA)
	/* (its room made to read into, a writer's too when it made none: the bind keeps the table whole) */
	if (!accelerations_made && !(accelerations_made = calloc(1, sizeof(*accelerations_made))))
	{
		made_bind_fail(bind, "the particle accelerations: no room");
		return;
	}
	made_bind_plain(bind, "accelerations", accelerations_made, (unsigned long)sizeof(*accelerations_made));
#else
	MADE_BIND_PLAIN(bind, accelerations);
#endif
}
