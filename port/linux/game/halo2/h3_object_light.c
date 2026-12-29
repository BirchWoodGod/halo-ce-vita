/*
H3_OBJECT_LIGHT.C

A Halo 3 level's objects lit by Halo 3's own light probes.

Halo 3 lights an object with spherical harmonics (the
original game: the diffuse light of the object's nine coefficients at
each normal). Where the
coefficients come from:

- a placed scenery: its own probe, baked with the lightmap - the scenario
  lightmap's (sLdT) scenery probes, each named by its placement's object id
  (h3_level.c reads them and gives each its placement's position; the
  object here is found by that position);
- anything else: the level's lightprobe texture at the lightmapped surface
  under it (the coefficients the level's own surfaces are lit by, order 2
  with the dominant light), and, with no
  such surface under it, the scenario lightmap's air probes nearest it
  (the two nearest, by distance). Which of these Halo 3 picks for a moving
  object is its engine's, not measured: assumed (inferred).

An object lit from the lightprobe texture gets more than the texel
(measured on the 360's object constants, see object_probe_light below):
the dominant light enters as a light from its direction in all three
bands, and the ground under the object sends its own light back up - the
texel's light on a surface facing up, times the ground's albedo at that
place, times pi - as a light from straight below.

This engine lights an object by an ambient color and two distant lights
that multiply its maps as they are on the screen, so the probe's light E(n)
is fitted in that space, as the level's lightmap texels are
(h3_level.c light_texel): D(n) = sqrt(E(n) x exposure), the first light
along the probe's dominant light, the second from behind it, the ambient
the light at the directions square to it. An object's light stops at 1
(the model path has no overbright pass): not worked around.

HALO_H3_OBJECT_LIGHT=0: the lighting as before (the lightmap texel under
the object through Halo 2's object terms). The Vita lights only the
instances placed as objects this way (their per-vertex lighting's mean, from
the made level), the rest by the lightmap under them. HALO_H3_OBJECT_LIGHT_LOG=1: each
object's probe and lights logged. HALO_H3_OBJECT_LIGHT_GAIN: times the
fitted lights (1). HALO_H3_OBJECT_LIGHT_TEST=v: every object's ambient v,
no lights (a test of the model path's scale).
*/

#include "cseries.h"
#include "h3_object_light.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "objects/objects.h"
#include "render/render.h"

void platform_log(char const *format, ...);

/* ---------- every build's: the light of an order-2 probe with its dominant light, and the lights an object is drawn by
fitted to it */

/* the level's surfaces' light at a normal: order 2 less the dominant light,
and the dominant light's lobe (as the original game does) */
static void order_2_dominant_light(float const sh[4][3], float const direction[3], float const intensity[3], float const n[3],
	float light[3])
{
	float cosine = direction[0] * n[0] + direction[1] * n[1] + direction[2] * n[2];
	int k;

	if (cosine < 0.0f)
		cosine = 0.0f;
	for (k = 0; k < 3; k++)
	{
		float lx = sh[3][k] + 0.4886025f * direction[0] * intensity[k];
		float ly = sh[1][k] + 0.4886025f * direction[1] * intensity[k];
		float lz = -sh[2][k] + 0.4886025f * direction[2] * intensity[k];
		float constant = sh[0][k] - 0.2820948f * intensity[k];

		light[k] = (0.886227f * constant - 2.0f * 0.511664f * (n[0] * lx + n[1] * ly + n[2] * lz)) / 3.1415926535f +
			cosine * intensity[k] * 0.281f;
	}
}

/* a probe's dominant light's direction: the linear coefficients' luminance
(the original game's first step) */
static boolean dominant_direction(float const terms[][3], float d[3])
{
	float length;

	d[0] = -(terms[3][0] * 0.212656f + terms[3][1] * 0.715158f + terms[3][2] * 0.0721856f);
	d[1] = -(terms[1][0] * 0.212656f + terms[1][1] * 0.715158f + terms[1][2] * 0.0721856f);
	d[2] = terms[2][0] * 0.212656f + terms[2][1] * 0.715158f + terms[2][2] * 0.0721856f;
	length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	if (length < 1e-6f)
	{
		d[0] = d[1] = 0.0f;
		d[2] = 1.0f;
		return FALSE;
	}
	d[0] /= length;
	d[1] /= length;
	d[2] /= length;
	return TRUE;
}

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
static float env_value_of(char const *value, float fallback)
{
	return value && *value ? (float)atof(value) : fallback;
}

/* (a setting's text is read from the environment once, and again when the
settings change, by the line that asks: HALO_ENV_TICK. The name is a string
literal) */
#define env_value(name, fallback) env_value_of(HALO_ENV_TICK("" name), (fallback))
#else
static float env_value(char const *name, float fallback)
{
	char const *value = getenv(name);

	return value && *value ? (float)atof(value) : fallback;
}
#endif

/* the directions an object's light is fitted at: its dominant light's d, behind it, and side, two square to it and to
each other */
static void fit_sides(float const d[3], float side[2][3])
{
	float axis[3] = { 0.0f, 0.0f, 1.0f }, length;
	int k;

	if (fabsf(d[2]) > 0.9f)
	{
		axis[0] = 1.0f;
		axis[2] = 0.0f;
	}
	side[0][0] = d[1] * axis[2] - d[2] * axis[1];
	side[0][1] = d[2] * axis[0] - d[0] * axis[2];
	side[0][2] = d[0] * axis[1] - d[1] * axis[0];
	length = sqrtf(side[0][0] * side[0][0] + side[0][1] * side[0][1] + side[0][2] * side[0][2]);
	for (k = 0; k < 3; k++)
		side[0][k] /= length;
	side[1][0] = d[1] * side[0][2] - d[2] * side[0][1];
	side[1][1] = d[2] * side[0][0] - d[0] * side[0][2];
	side[1][2] = d[0] * side[0][1] - d[1] * side[0][0];
}

/* the six directions fitted, s: toward the dominant light, behind it, then the sides both ways */
static void fit_direction(float const d[3], float const side[2][3], int s, float n[3])
{
	int k;

	for (k = 0; k < 3; k++)
		n[k] = s == 0 ? d[k] : s == 1 ? -d[k] : s == 2 ? side[0][k] : s == 3 ? -side[0][k] : s == 4 ? side[1][k] : -side[1][k];
}

/* the lights an object is drawn by, from its drawn light at the six directions (fit_direction's order; the screen's
units, the light's root x the exposure): the first distant light toward the dominant light d, the second from behind
it, the ambient the light square to it - each stopped at most */
static void fit_lights(float const drawn[6][3], float const d[3], float most, struct render_lighting *lighting)
{
	int k;

	lighting->distant_light_count = 2;
	for (k = 0; k < 3; k++)
	{
		float square = 0.25f * (drawn[2][k] + drawn[3][k] + drawn[4][k] + drawn[5][k]);
		float ambient = drawn[1][k] < square ? 0.5f * (square + drawn[1][k]) : square;
		float front = drawn[0][k] - ambient, back = drawn[1][k] - ambient;

		lighting->ambient_color.n[k] = PIN(ambient, 0.0f, most);
		lighting->distant_lights[0].color.n[k] = PIN(front, 0.0f, most);
		lighting->distant_lights[1].color.n[k] = PIN(back, 0.0f, most);
		/* (a distant light's direction is the way its light travels) */
		lighting->distant_lights[0].direction.n[k] = -d[k];
		lighting->distant_lights[1].direction.n[k] = d[k];
	}
}

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include "math/real_math.h"
#include "units/units.h"
#include "ai/actors.h"
#include "ai/actor_definitions.h"
#include "objects/object_definitions.h"
#include "scenario/scenario.h"
#include "render/render_cameras.h"
#include "render/render_cameras_internal.h"
#include "tag_files/tag_groups.h"
#include "game/players.h"
#include "game/game_engine.h"
#include "game/game_allegiance.h"
#include "h3_frame.h"

struct probe
{
	int kind;
	float position[3];
	float direction[3], intensity[3];
	float terms[9][3];
};

static struct
{
	struct probe *probes;
	long count, capacity;
	float exposure;
	short atlas;
	/* (the structure BSP the lightprobe texture kept is of: the first one in after the make, NONE until then) */
	short lightprobe_structure;
	boolean ready;
} globals;

static void dominants_clear(void);

void h3_object_light_begin(void)
{
	globals.count = 0;
	globals.ready = FALSE;
	/* (no probe entry carried from the last level) */
	dominants_clear();
}

void h3_object_light_probe_add(int kind, float const position[3], float const direction[3], float const intensity[3],
	float const terms[9][3])
{
	struct probe *p;

	if (globals.count >= globals.capacity)
	{
		long capacity = globals.capacity ? 2 * globals.capacity : 256;
		struct probe *grown = realloc(globals.probes, (size_t)capacity * sizeof(*grown));

		if (!grown)
			return;
		globals.probes = grown;
		globals.capacity = capacity;
	}
	p = &globals.probes[globals.count++];
	p->kind = kind;
	memcpy(p->position, position, sizeof(p->position));
	memcpy(p->direction, direction, sizeof(p->direction));
	memcpy(p->intensity, intensity, sizeof(p->intensity));
	memcpy(p->terms, terms, sizeof(p->terms));
}

void h3_object_light_end(float exposure, short lightprobe_atlas)
{
	globals.exposure = exposure > 0.0f ? exposure : 1.0f;
	globals.atlas = lightprobe_atlas;
	globals.lightprobe_structure = NONE;
	globals.ready = TRUE;
}

/* A mission made in parts (h3_level_parts.inc) keeps one lightprobe texture,
that of the structure BSP the level was made on; a part put in later draws
with its own, of which there is no copy here. A lightmap coordinate under an
object in such a part read from the first structure's texture gave it
another place's light: on Halo, of the samples taken in the two structures
after the first, 18% had their light from below and 11% an ambient under
0.04 (none in the first) - the Flood, the held weapon and the arms drawn
black on lit snow. The texture is read only in the structure it is of; in
the others an object takes the air probes nearest it, the scenario's. */
void h3_object_light_structure_loaded(void)
{
	if (globals.ready && globals.lightprobe_structure == NONE)
		globals.lightprobe_structure = global_structure_bsp_index_get();
}

static boolean lightprobe_is_this_structure(void)
{
	boolean h3_level_parts_on(void);

	return !h3_level_parts_on() || globals.lightprobe_structure == NONE || globals.lightprobe_structure == global_structure_bsp_index_get();
}

/* Halo 3's diffuse light at a normal from nine coefficients a channel
(the coefficients' order and signs: inferred, the measurements have not separated them) */
static void order_3_light(float const terms[9][3], float const n[3], float light[3])
{
	static const float c1 = 0.429043f, c2 = 0.511664f, c4 = 0.886227f;
	int k;

	for (k = 0; k < 3; k++)
	{
		float x1 = n[0] * terms[3][k] + n[1] * terms[1][k] - n[2] * terms[2][k];
		float x2 = -n[0] * n[1] * terms[4][k] + n[1] * n[2] * terms[5][k] + n[2] * n[0] * terms[7][k];
		float x3 = (n[1] * n[1] - n[0] * n[0]) * terms[8][k] + (1.0f / 3.0f - n[2] * n[2]) * 1.73205080756f * terms[6][k];

		light[k] = (c4 * terms[0][k] - 2.0f * c2 * x1 - 2.0f * c1 * x2 - c1 * x3) / 3.1415926535f;
	}
}

/* an object's light at a normal from the lightprobe texel under it, as the
360's object constants hold it: the texel's constant and linear terms (the
ground's light from below already added to them, ground_light), and in the
quadratic band the dominant light and the light from below, each a light from
one direction: colour / (4 pi) x (1 + 2 c + 5/8 (3 c c - 1)), c the cosine
between the normal and the light. Read on the 360: the quadratic constants of
an object over a lightmapped floor are the dominant light's own (colour x the
band's functions at its direction) plus a term about the up axis alone, whose
size goes with the same object's constant and vertical linear terms as a light
from straight below does (1 : -1.732 : 2.236) */
static void object_probe_light(float const sh[4][3], float const direction[3], float const intensity[3], float const bounce[3],
	float const n[3], float light[3])
{
	float c = direction[0] * n[0] + direction[1] * n[1] + direction[2] * n[2];
	int k;

	for (k = 0; k < 3; k++)
	{
		float lx = sh[3][k] + 0.4886025f * direction[0] * intensity[k];
		float ly = sh[1][k] + 0.4886025f * direction[1] * intensity[k];
		float lz = -sh[2][k] + 0.4886025f * direction[2] * intensity[k];
		float constant = sh[0][k] - 0.2820948f * intensity[k];
		float rest = (0.886227f * constant - 2.0f * 0.511664f * (n[0] * lx + n[1] * ly + n[2] * lz)) / 3.1415926535f +
			bounce[k] * 0.625f * (3.0f * n[2] * n[2] - 1.0f) / (4.0f * 3.1415926535f);
		float lobe = intensity[k] * (1.0f + 2.0f * c + 0.625f * (3.0f * c * c - 1.0f)) / (4.0f * 3.1415926535f);

		light[k] = (rest > 0.0f ? rest : 0.0f) + (lobe > 0.0f ? lobe : 0.0f);
	}
}

/* (first_person_weapons.c: the black first-person
weapon at the spawns it missed) the first-person weapon and arms are lit by
the player's cached render light - a render state is refreshed only when
its object is drawn, and in first person the player's body is not: a player
who spawned and stood still kept the light of the frame his state was made
in (Construct, Last Resort: the weapon 82-86 % pure black at a spawn, 5-11 %
at the same spot once moved - measured). On a Halo 3
level the first-person view takes the player's light computed this frame.
HALO_H3_FIRST_PERSON_LIGHT=0: the cached one, as before */
static boolean h3_first_person_light_pass;
#ifndef H3_FIRST_PERSON_AMBIENT_DEFAULT
#define H3_FIRST_PERSON_AMBIENT_DEFAULT 0.35f
#endif

struct render_lighting *h3_first_person_lighting(long unit_index, struct render_lighting *cached)
{
	static int fresh = -1;
	static struct render_lighting lighting;
	void lights_prepare_for_object_static(long object_index, struct render_lighting *lighting);
	void lights_prepare_for_object_dynamic(long object_index, struct render_lighting *lighting);

	if (fresh < 0)
		fresh = !(getenv("HALO_H3_FIRST_PERSON_LIGHT") && !atoi(getenv("HALO_H3_FIRST_PERSON_LIGHT")));
	if (!fresh || !h3_level_direct_loaded() || unit_index == NONE || !object_try_and_get(unit_index))
		return cached;
	h3_first_person_light_pass = TRUE;
	lights_prepare_for_object_static(unit_index, &lighting);
	h3_first_person_light_pass = FALSE;
	lights_prepare_for_object_dynamic(unit_index, &lighting);
	/* (and where the lightprobe under the player is dark - High Ground's
	shaded spawn (L00 0.03-0.13), Construct's - the first-person weapon, a
	dark model, drew 56-82 % pure black at an ambient of 0.15-0.25, 7 % at
	0.35 (measured). The first-person view keeps an ambient of at least
	HALO_H3_FIRST_PERSON_AMBIENT (0.35; 0 none) - a STAND-IN with no measured
	rule behind it (none measures the first-person weapon's brightness at a
	dark spot yet), tuned only to this build's own sweep check that the
	weapon is not drawn pure black; the player's body as others see it is
	untouched) */
	{
		static float floor = -1.0f;
		int k;

		if (floor < 0.0f)
			floor = env_value("HALO_H3_FIRST_PERSON_AMBIENT", H3_FIRST_PERSON_AMBIENT_DEFAULT);
		for (k = 0; k < 3; k++)
			if (lighting.ambient_color.n[k] < floor)
				lighting.ambient_color.n[k] = floor;
	}
	return &lighting;
}

/* HALO_H3_OBJ_MATERIALS (on): Halo 3's object and instance materials drawn per pixel and their light found
(h3_obj8.inc, h3_level.c); 0: all of it off, as before. h3_obj8_on(name): that and the part's own switch name (on unless
0) */
int h3_obj8_on(char const *name)
{
	/* (each name's setting read once - the names are the callers' constants, so known by
	their address; called for every object light and every model draw) */
	static int master = -1;
	static struct { char const *name; int on; } known[32];
	static int known_count;
	char const *setting;
	int i, on;

	if (master < 0)
		master = !(getenv("HALO_H3_OBJ_MATERIALS") && !atoi(getenv("HALO_H3_OBJ_MATERIALS")));
	if (!master)
		return 0;
	if (!name)
		return 1;
	for (i = 0; i < known_count; i++)
		if (known[i].name == name)
			return known[i].on;
	setting = getenv(name);
	on = !(setting && *setting && !atoi(setting));
	if (known_count < 32)
	{
		known[known_count].name = name;
		known[known_count++].on = on;
	}
	return on;
}

static int model_scale_active;
/* whether this model draw may take the per-pixel object program (h3_obj8.inc): a Halo 3 level's, not the
sky's, the menu's or an effect's, the frame pass drawing - apart from HALO_H3_OBJECT_UNCAPPED, which no longer turns the
program off (=0: the lights capped at 1, the translated draws not scaled, the program still drawn) */
static int model_obj8_active;

/* the model being drawn (HALO3_HOOK_MODEL_BEGIN): its object (the model draw's unique identifier - the object's
index; a first-person draw's is its weapon's) and whether first person. (a datum index has its
identifier's top bit set, so every object's is negative: tested against NONE, never by sign) */
static long model_object = NONE;
static int model_first_person;

/* (the original game's "analytic specular from the dominant light") each object's probe's
dominant light as h3_object_light found it - its direction (toward the light) and intensity x the exposure, light units -
by the object's index (its slot; the whole index checked); the first-person view's (the player's probe) apart */
#define H3_DOMINANT_SLOTS 4096
static struct h3_dominant
{
	long object;
	float direction[3], intensity[3];
	/* (the probe itself where it is order 2 with the dominant light - its four terms x the exposure - for
	the per-pixel object program to light each pixel by it; has_sh FALSE: an order 3 probe, the fit's lights used) */
	boolean has_sh;
	float sh[4][3];
	float scale;            /* (what the probe's light was multiplied by: the exposure and the gains) */
	/* (an object over a lightmapped surface: the light the ground sends up, x the exposure; object_form: the probe is
	such an object's - the dominant light and the ground's light in all three bands, object_probe_light) */
	boolean object_form;
	float bounce[3];
} dominants[H3_DOMINANT_SLOTS], dominant_first_person;

static void dominant_keep(long object_index, float const d[3], float const intensity[3], float exposure, float const (*sh)[3],
	float const *bounce)
{
	struct h3_dominant *k = h3_first_person_light_pass ? &dominant_first_person : &dominants[object_index & (H3_DOMINANT_SLOTS - 1)];
	int i, c;

	k->object = h3_first_person_light_pass ? -2 : object_index;
	for (i = 0; i < 3; i++)
	{
		k->direction[i] = d[i];
		k->intensity[i] = intensity[i] > 0.0f ? intensity[i] * exposure : 0.0f;
	}
	k->has_sh = sh != NULL;
	k->scale = exposure;
	k->object_form = sh != NULL && bounce != NULL;
	for (i = 0; i < 3; i++)
		k->bounce[i] = k->object_form && bounce[i] > 0.0f ? bounce[i] * exposure : 0.0f;
	for (c = 0; sh && c < 4; c++)
		for (i = 0; i < 3; i++)
			k->sh[c][i] = sh[c][i] * exposure;
}

static void dominants_clear(void)
{
	int i;

	for (i = 0; i < H3_DOMINANT_SLOTS; i++)
		dominants[i].object = NONE;
	dominant_first_person.object = NONE;
}

/* an object's (or the first-person view's) entry dropped: every h3_object_light call starts
with it, so an early return (no source, a lobby's light, the test light) leaves no stale probe from an earlier call or
level; dominant_keep fills it again on the full path */
static void dominant_forget(long object_index)
{
	struct h3_dominant *k = h3_first_person_light_pass ? &dominant_first_person : &dominants[object_index & (H3_DOMINANT_SLOTS - 1)];

	if (h3_first_person_light_pass || k->object == object_index)
		k->object = NONE;
}

/* (h3_obj8.inc) the model being drawn's order-2 probe (x the exposure, light units) and its dominant direction and
intensity: TRUE when known */
int h3_obj8_probe(float sh[4][3], float direction[3], float intensity[3])
{
	struct h3_dominant const *k;

	if (model_first_person)
		k = &dominant_first_person;
	else if (model_object != NONE)
		k = &dominants[model_object & (H3_DOMINANT_SLOTS - 1)];
	else
		return 0;
	if (k->object != (model_first_person ? -2 : model_object) || !k->has_sh)
		return 0;
	memcpy(sh, k->sh, sizeof(k->sh));
	memcpy(direction, k->direction, sizeof(k->direction));
	memcpy(intensity, k->intensity, sizeof(k->intensity));
	return 1;
}

/* (h3_obj8.inc) whether the probe of the model being drawn is an object's over a lightmapped surface (object_probe_light),
and the ground's light from below (x the exposure, light units) */
int h3_obj8_probe_bounce(float bounce[3])
{
	struct h3_dominant const *k;

	if (model_first_person)
		k = &dominant_first_person;
	else if (model_object != NONE)
		k = &dominants[model_object & (H3_DOMINANT_SLOTS - 1)];
	else
		return 0;
	if (k->object != (model_first_person ? -2 : model_object) || !k->has_sh || !k->object_form)
		return 0;
	memcpy(bounce, k->bounce, sizeof(k->bounce));
	return 1;
}

/* (h3_obj8.inc) what the probe of the model being drawn was multiplied by (the exposure and the gains): one unit of the
probe's light in the frame's light units; 1 where no probe is kept */
float h3_obj8_light_scale(void)
{
	struct h3_dominant const *k;

	if (model_first_person)
		k = &dominant_first_person;
	else if (model_object != NONE)
		k = &dominants[model_object & (H3_DOMINANT_SLOTS - 1)];
	else
		return 1.0f;
	return k->object == (model_first_person ? -2 : model_object) && k->scale > 0.0f ? k->scale : 1.0f;
}

/* (h3_obj8.inc) the dominant light of the model being drawn: TRUE and its direction (toward the light) and intensity */
int h3_obj8_dominant(float direction[3], float intensity[3])
{
	struct h3_dominant const *k;

	if (model_first_person)
		k = &dominant_first_person;
	else if (model_object != NONE)
		k = &dominants[model_object & (H3_DOMINANT_SLOTS - 1)];
	else
		return 0;
	if (k->object != (model_first_person ? -2 : model_object))
		return 0;
	memcpy(direction, k->direction, sizeof(k->direction));
	memcpy(intensity, k->intensity, sizeof(k->intensity));
	return 1;
}

/* the model draw's two point lights as rasterizer_set_model_lighting gave them to
the vertex programs, before HALO3_HOOK_MODEL_LIGHTING scales them (position, 1 / radius squared; cone axis, falloff
scale; colour, falloff offset: rasterizer_xbox.c's rasterizer_point_light_constants), for the per-pixel object program */
static float model_point_lights[2][12];

void h3_obj8_point_lights(void const *constants)
{
	memcpy(model_point_lights, constants, sizeof(model_point_lights));
}

void h3_obj8_point_lights_get(float out[2][12])
{
	memcpy(out, model_point_lights, sizeof(model_point_lights));
}

/* the object whose model is being drawn, NONE none */
long h3_obj8_model_object(void)
{
	return model_object;
}

/* (render11, the rfix10 audit's M3) the definition (its tag datum) of the object whose model is being drawn - a
first-person draw's none -, NONE: h3_obj8.inc's per-object change colours (RT-3b) */
long h3_obj8_model_definition(void)
{
	struct object_datum *object;

	if (model_first_person || model_object == NONE || !(object = object_try_and_get(model_object)))
		return NONE;
	return object->definition_index;
}

/* the model being drawn's origin - its object's place (node 0's; a first-person
draw's: the player's, its weapon's holder): TRUE and out, FALSE none */
int h3_obj8_model_centre(float out[3])
{
	struct object_datum *object;
	long index = model_object;
	real_point3d origin;
	int k;

	if (index == NONE || !(object = object_try_and_get(index)))
		return 0;
	if (model_first_person && object->object.parent_object_index != NONE && object_try_and_get(object->object.parent_object_index))
		index = object->object.parent_object_index;
	/* (the world origin: an attached object's place is its parent's frame's) */
	object_get_origin(index, &origin);
	for (k = 0; k < 3; k++)
		out[k] = origin.n[k];
	return 1;
}

/* (rfix9, the rfix8 audit's M5) which change colours the model being drawn has, from what it is rather than its colours'
values - 0 none (the material's own), 1 the object's A..D (a vehicle, a weapon, a unit with a definition that names
them), 2 its C and D (an AI's unit: h3_characters.c gives its actor variant the biped's colours as C and D, A and B white).
colours: the draw's (a first-person draw's are its weapon's or, the arms', its unit's) */
int h3_obj8_colour_mode(void const *colours)
{
	long index = model_object, owner;
	struct object_datum *object;
	struct object_definition const *definition;

	if (!colours || index == NONE || !(object = object_try_and_get(index)))
		return 0;
	/* (a first-person draw whose colours are not its weapon's: the arms', its unit's - the weapon's owner) */
	if (model_first_person && colours != (void const *)object_get_change_colors(index))
	{
		owner = object->object.parent_object_index;
		if (owner == NONE || !(object = object_try_and_get(owner)) || colours != (void const *)object_get_change_colors(owner))
			return 0;
		index = owner;
	}
	if (TEST_FLAG(_object_mask_unit, object->object.type))
	{
		struct unit_datum *unit = unit_get(index);
		struct actor_datum *actor = unit->unit.actor_index != NONE ? actor_try_and_get(unit->unit.actor_index) : NULL;

		if (actor && actor->meta.variant_definition_index != NONE &&
			actor_variant_definition_get(actor->meta.variant_definition_index)->change_colors.count > 0)
		{
			return 2;
		}
	}
	definition = object_definition_get(object->definition_index);
	return definition && definition->object.change_colors.count > 0 ? 1 : 0;
}

/* (a multiplayer player's primary and secondary colours are the player's own, on body, arms and helmet materials alike;
in a team game the primary is the team's from the colour table) the change colours of the model being drawnprimary) the change colours of the model being drawn when it is a player's unit - or its first-person arms and weapon
view, whose colours are the player's unit's: TRUE and out (four rgb, as stored: no curve). Before, a player's Spartan
(its definition names no change colours: h3_obj8_colour_mode 0) fell back to the material's white. Colours: the
profile's look where the front end set one (h3_menu_appearance_set), else HALO_H3_PLAYER_COLOR / _COLOR2 (RRGGBB), else
a default olive 546E26 for both; in a team game the primary is the team's from the table. The tertiary is
the profile's detail colour (else the secondary) and the quaternary the secondary: INFERRED: only two are known.
A biped with no player and no actor (a script's - the range's target dummy) takes its own tag's colours, not the
profile's: mp_masterchief's change colour blocks 0 and 1, variant
`default` (0.2275 0.2471 0.1373 / 0.1647 0.1765 0.1216 measured), read at the make (h3_obj8_dummy_colours_set);
HALO_H3_PLAYER_COLOURS_DUMMY=0 off. HALO_H3_PLAYER_COLOURS=0: as before */
int h3_menu_appearance_colours(unsigned long *primary, unsigned long *secondary, unsigned long *detail);

static unsigned long player_colour_setting(char const *name, unsigned long fallback)
{
	char const *v = getenv(name);

	return v && *v ? strtoul(v, NULL, 16) & 0xFFFFFFUL : fallback;
}

static float dummy_colours[2][3];
static int dummy_known;

void h3_obj8_dummy_colours_set(float const colours[2][3], int known)
{
	memcpy(dummy_colours, colours, sizeof(dummy_colours));
	dummy_known = known;
}

static int player_colours_of(long index, int first_person, float out[4][3]);

int h3_obj8_player_colours(float out[4][3])
{
	return player_colours_of(model_object, model_first_person, out);
}

/* (models.c render_model through HALO2: the draw's change colours) a player's unit's - or a
biped's with no player's - colours as the old model path takes them (its change colour C the primary, D the secondary:
scene_pack_blocks.c's model shaders): A..D = primary, secondary, primary, secondary; colors itself otherwise. The third
person Spartan's armour is drawn by that path (its materials have no record), so it took the object's own C - white: its
definition names no change colours */
void const *h3_obj8_draw_colours(long object_index, int first_person, void const *colors)
{
	static float ring[64][4][3];
	static int next;
	float c[4][3];
	float (*o)[3];
	int k;

	if (first_person || object_index == NONE || !h3_level_direct_loaded() || !player_colours_of(object_index, 0, c))
		return colors;
	o = ring[next++ & 63];
	/* ("the colours themselves are used exactly as stored, with no curve, as
	multipliers on the linear albedo". The old model path multiplies the base map by the colour in the frame's
	square-root units (h3_frame.c), so a colour handed on as stored multiplied the linear albedo by its square - the kit's
	cyborg in the default olive drew about a stop darker than the same colour does through the per-pixel program. Its
	square root handed on: the linear albedo x the colour. HALO_H3_SPARTAN_COLOUR_LINEAR=0: as before) */
	{
		static int linear = -1;

		if (linear < 0)
		{
			char const *e = getenv("HALO_H3_SPARTAN_COLOUR_LINEAR");

			linear = !(e && e[0] == '0');
		}
		for (k = 0; k < 3; k++)
		{
			o[0][k] = o[2][k] = linear ? sqrtf(c[0][k] > 0.0f ? c[0][k] : 0.0f) : c[0][k];
			o[1][k] = o[3][k] = linear ? sqrtf(c[1][k] > 0.0f ? c[1][k] : 0.0f) : c[1][k];
		}
	}
	return o;
}

static int player_colours_of(long index, int first_person, float out[4][3])
{
	static unsigned char const team_colours[11][3] = { { 98, 11, 11 }, { 12, 36, 98 }, { 32, 55, 3 }, { 188, 78, 0 }, { 30, 16, 83 },
		{ 167, 120, 8 }, { 28, 13, 2 }, { 255, 78, 139 }, { 217, 217, 217 }, { 11, 11, 11 }, { 118, 122, 63 } };
	static int on = -1, dummy = -1;
	struct object_datum *object;
	struct unit_datum *unit;
	unsigned long colours[4];
	int i, k, team = -1;

	if (on < 0)
	{
		on = h3_obj8_on("HALO_H3_PLAYER_COLOURS");
		dummy = !(getenv("HALO_H3_PLAYER_COLOURS_DUMMY") && !atoi(getenv("HALO_H3_PLAYER_COLOURS_DUMMY")));
	}
	if (!on || index == NONE || !(object = object_try_and_get(index)))
		return 0;
	/* (first person: the weapon's owner, the player's unit) */
	if (!TEST_FLAG(_object_mask_unit, object->object.type))
	{
		if (!first_person || object->object.parent_object_index == NONE)
			return 0;
		index = object->object.parent_object_index;
		if (!(object = object_try_and_get(index)) || !TEST_FLAG(_object_mask_unit, object->object.type))
			return 0;
	}
	unit = unit_get(index);
	/* (a player's own Halo 3 model: its colours as h3_appearance.c puts them on the unit - the change colours C, D and B
	its primary, secondary and detail, the primary its team's in a team game -, on its body too once it is dead. All
	white: a unit no player had, as below) */
	{
		boolean h3_appearance_player_model(long definition_index);
		static int const slots[4] = { 2, 3, 1, 3 };
		real_rgb_color const *c = object->object.base_change_colors;
		boolean set = unit->unit.player_index != NONE;

		for (i = 1; i < 4; i++)
			set |= c[i].red != 1.0f || c[i].green != 1.0f || c[i].blue != 1.0f;
		if (set && h3_appearance_player_model(object->definition_index))
		{
			for (i = 0; i < 4; i++)
			{
				out[i][0] = c[slots[i]].red;
				out[i][1] = c[slots[i]].green;
				out[i][2] = c[slots[i]].blue;
			}
			return 1;
		}
	}
	if (unit->unit.player_index != NONE)
	{
		struct player_datum *player = player_get(unit->unit.player_index);

		if (game_engine_has_teams() && player->team_index >= 0 && player->team_index < 11)
			team = (int)player->team_index;
	}
	else
	{
		if (!dummy || !dummy_known || unit->unit.actor_index != NONE || object->object.type != _object_type_biped)
			return 0;
		/* (the tag's own two colours; the third and fourth black - the tag has two blocks) */
		for (k = 0; k < 3; k++)
		{
			out[0][k] = dummy_colours[0][k];
			out[1][k] = dummy_colours[1][k];
			out[2][k] = out[3][k] = 0.0f;
		}
		return 1;
	}
	if (!h3_menu_appearance_colours(&colours[0], &colours[1], &colours[2]))
	{
		colours[0] = player_colour_setting("HALO_H3_PLAYER_COLOR", 0x546E26UL);
		colours[1] = player_colour_setting("HALO_H3_PLAYER_COLOR2", colours[0]);
		colours[2] = player_colour_setting("HALO_H3_PLAYER_COLOR3", colours[1]);
	}
	colours[3] = colours[1];
	for (i = 0; i < 4; i++)
		for (k = 0; k < 3; k++)
			out[i][k] = (float)((colours[i] >> (16 - 8 * k)) & 0xFF) / 255.0f;
	if (team >= 0)
		for (k = 0; k < 3; k++)
			out[0][k] = (float)team_colours[team][k] / 255.0f;
	return 1;
}

/* (rfix7, h3_obj8.inc) the view's rays at the screen's centre, right edge and top, from the camera, world space; (rfix9)
and the camera's place. Kept while the camera and frustum stay as they were (M8: once a window a frame, not three
render_camera_screen_to_world a draw) */
void h3_obj8_view(void const *camera, void const *frustum, float rays[3][3], float origin[3])
{
	static struct render_camera last_camera;
	static struct render_frustum last_frustum;
	static float last_rays[3][3], last_origin[3];
	static boolean known;
	real_point2d screen;
	real_point3d place;
	real_vector3d centre, right, up;
	int k;

	if (known && !memcmp(&last_camera, camera, sizeof(last_camera)) && !memcmp(&last_frustum, frustum, sizeof(last_frustum)))
	{
		memcpy(rays, last_rays, sizeof(last_rays));
		memcpy(origin, last_origin, sizeof(last_origin));
		return;
	}
	screen.x = 0.0f, screen.y = 0.0f;
	render_camera_screen_to_world(camera, frustum, &screen, &place, &centre);
	screen.x = 1.0f, screen.y = 0.0f;
	render_camera_screen_to_world(camera, frustum, &screen, &place, &right);
	screen.x = 0.0f, screen.y = -1.0f;
	render_camera_screen_to_world(camera, frustum, &screen, &place, &up);
	for (k = 0; k < 3; k++)
	{
		rays[0][k] = centre.n[k];
		rays[1][k] = right.n[k] - centre.n[k];
		rays[2][k] = up.n[k] - centre.n[k];
		origin[k] = ((struct render_camera const *)camera)->position.n[k];
	}
	memcpy(&last_camera, camera, sizeof(last_camera));
	memcpy(&last_frustum, frustum, sizeof(last_frustum));
	memcpy(last_rays, rays, sizeof(last_rays));
	memcpy(last_origin, origin, sizeof(last_origin));
	known = TRUE;
}

/* (h3_obj8.inc) a model draw's light: its ambient, its first distant light's travel and colour, its second's */
void h3_obj8_lighting(void const *lighting_data, float out[5][3])
{
	struct render_lighting const *lighting = lighting_data;
	int k;

	for (k = 0; k < 3; k++)
	{
		out[0][k] = lighting->ambient_color.n[k];
		out[1][k] = lighting->distant_light_count > 0 ? lighting->distant_lights[0].direction.n[k] : 0.0f;
		out[2][k] = lighting->distant_light_count > 0 ? lighting->distant_lights[0].color.n[k] : 0.0f;
		out[3][k] = lighting->distant_light_count > 1 ? lighting->distant_lights[1].direction.n[k] : 0.0f;
		out[4][k] = lighting->distant_light_count > 1 ? lighting->distant_lights[1].color.n[k] : 0.0f;
	}
}

/* whether this model draw is one lit uncapped (a Halo 3 level's, not the sky's, menu's or an effect's) */
int h3_model_scale_is_active(void)
{
	return model_scale_active;
}

/* HALO_H3_OBJECT_UNCAPPED: an object's light past 1 (on) */
static int uncapped_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_OBJECT_UNCAPPED") && !atoi(getenv("HALO_H3_OBJECT_UNCAPPED")));
	return on;
}

/* a model's draws: on a Halo 3 level whose frame pass draws (a float frame), not the sky's, not the main
menu's (its lights were fitted capped - a STAND-IN kept), without an effect - its lights, reflection and
self-illumination at a quarter (rasterizer_set_model_lighting, _rasterizer_model_draw) and the draw's colour times 4
(d3d8_gl.c): the light reaches 4 where the NV2A's vertex colours and combiners stop at 1 (model_scale_active above) */
extern int halo_h3_model_scale_draw;
/* (h3_frame.c: the sky's layers' own atmospheres) */
void h3_sky_layer_begin(int sky);

/* whether this level's objects may take light past 1 now */
static int model_scale_on(void)
{
	int h3_frame_pass_drawing(void);
	boolean h3_menu_scene(void);

	return uncapped_on() && globals.ready && h3_frame_pass_drawing() && !h3_menu_scene();
}

void h3_model_scale_begin(int sky, int effect_type, int first_person, long unique_identifier)
{
	int halo2_mode_game(void);
	int h3_frame_pass_drawing(void);
	boolean h3_menu_scene(void);

	model_scale_active = !sky && effect_type == 0 && halo2_mode_game() == 3 && model_scale_on();
	model_obj8_active = !sky && effect_type == 0 && halo2_mode_game() == 3 && globals.ready && h3_frame_pass_drawing() &&
		!h3_menu_scene();
	model_object = unique_identifier;
	model_first_person = first_person;
	halo_h3_model_scale_draw = 0;
	h3_sky_layer_begin(sky && effect_type == 0 && halo2_mode_game() == 3);
}

void h3_model_scale_end(void)
{
	model_scale_active = 0;
	model_obj8_active = 0;
	model_object = NONE;
	model_first_person = 0;
	halo_h3_model_scale_draw = 0;
	h3_sky_layer_begin(0);
}

int h3_model_obj8_is_active(void)
{
	return model_obj8_active;
}

int h3_model_first_person(void)
{
	return model_first_person;
}

float h3_model_scale_light(void)
{
	return model_scale_active ? 0.25f : 1.0f;
}

void h3_model_scale_draw(int on)
{
	halo_h3_model_scale_draw = model_scale_active && on;
}

/* the light the ground under an object sends back up, from the lightprobe texel there (sh, intensity) and the ground's
own colour at that place (its base map's texel as the level holds it: the square root of its albedo): the texel's light
on a level surface facing up x the albedo, x pi - a floor of that brightness all round below the object, gathered into
one light from straight below. It joins the texel's terms as such a light - the constant term gains 0.2821 x it, the
vertical linear term loses 0.4886 x it - and d is the dominant light's direction as the texel alone gives it.
Measured on the 360: an object's constants over a lightmapped floor hold exactly such a light (what is left of its
quadratic band after the dominant light's is about the up axis alone, and matches the constant and vertical terms'
excess over the texel's), and it is the upward light x a colour that changes from floor to floor: 1.03 on Sandtrap's
sand, 0.9 on The Pit's concrete, 0.2 on Guardian's dark floor. The x pi is INFERRED (those three read 0.8, 0.4 and 0.3
with it: which of the floor's maps the 360 takes its colour from is not known).
HALO_H3_OBJECT_GROUND_LIGHT=0: none, the texel alone lit as a level surface (as before) */
static boolean ground_light(float sh[4][3], float const intensity[3], float const ground[3], float d[3], float bounce[3])
{
	static int on = -1;
	static const float up[3] = { 0.0f, 0.0f, 1.0f };
	float light[3];
	int k;

	if (on < 0)
		on = !(getenv("HALO_H3_OBJECT_GROUND_LIGHT") && !atoi(getenv("HALO_H3_OBJECT_GROUND_LIGHT")));
	if (!on || !ground)
		return FALSE;
	dominant_direction(sh, d);
	order_2_dominant_light(sh, d, intensity, up, light);
	for (k = 0; k < 3; k++)
	{
		bounce[k] = light[k] > 0.0f && ground[k] > 0.0f ? 3.1415926535f * light[k] * ground[k] * ground[k] : 0.0f;
		sh[0][k] += 0.2820948f * bounce[k];
		sh[2][k] -= 0.4886025f * bounce[k];
	}
	return TRUE;
}

static boolean h3_object_light_own(long object_index, struct render_lighting *lighting, boolean sampled, short lightmap_bitmap,
	float u, float v, float const ground[3]);

/* (Halo 3: ODST's VISR: what the vision mode marks by its classes - an enemy, an ally, an item - in that class's
color. ODST draws each class's outline from its stencil marks over the finished frame; this engine writes no such
marks, so here the class's color is the object's own light (its ambient) while VISR is on: an enemy lit red, an
ally green, a weapon blue, standing out of the environment's yellow outlines. Its strength HALO_ODST_VISR_MARK
(0.6 of the class's color, its brightest part 1), a STAND-IN fitted by eye. The classes as the vision mode tag
orders them, read from their colors (Tayari Plaza's): 0 items (blue), 1 allies (green), 2 enemies (red), 3 the
environment (yellow), 4 the rest, left alone.
The dead are not marked. HALO_ODST_VISR_MARK=0: none) */
static int visr_class_of(long object_index)
{
	struct object_datum *object = object_try_and_get(object_index);
	long player = local_player_get_player_index(0);
	struct player_datum *p = player != NONE ? player_get(player) : NULL;
	struct object_datum *own = p && p->unit_index != NONE ? object_try_and_get(p->unit_index) : NULL;

	if (!object || object_index == (p ? p->unit_index : NONE))
		return -1;
	switch (object->object.type)
	{
		case _object_type_biped:
		case _object_type_vehicle:
			if (TEST_FLAG(object->object.damage_flags, _object_dead_bit) || !own)
				return -1;
			/* (an empty vehicle: an item's) */
			if (object->object.type == _object_type_vehicle && object->object.owner_team_index == NONE)
				return 0;
			if (game_team_is_enemy(own->object.owner_team_index, object->object.owner_team_index))
				return 2;
			return 1;
		case _object_type_weapon:
		case _object_type_equipment:
			return object->object.parent_object_index == NONE ? 0 : -1;
		default:
			return -1;
	}
}

boolean h3_object_light(long object_index, struct render_lighting *lighting, boolean sampled, short lightmap_bitmap,
	float u, float v, float const ground[3])
{
	boolean lit = h3_object_light_own(object_index, lighting, sampled, lightmap_bitmap, u, v, ground);
	static float mark = -1.0f;
	float color[3];
	int cls;

	if (mark < 0.0f)
		mark = env_value("HALO_ODST_VISR_MARK", 0.6f);
	if (mark > 0.0f && h3_frame_visr_on() && (cls = visr_class_of(object_index)) >= 0 && h3_frame_visr_class(cls, color))
	{
		float most = color[0] > color[1] ? (color[0] > color[2] ? color[0] : color[2]) : (color[1] > color[2] ? color[1] : color[2]);
		int k;

		if (most > 0.0f)
			for (k = 0; k < 3; k++)
				lighting->ambient_color.n[k] += mark * color[k] / most;
		lit = TRUE;
	}
	return lit;
}

static boolean h3_object_light_own(long object_index, struct render_lighting *lighting, boolean sampled, short lightmap_bitmap,
	float u, float v, float const ground[3])
{
	static int on = -1, log_on, test_on;
	static float gain, test;
	struct object_datum *object;
	struct probe blended;
	float sh[4][3], intensity[3], d[3], side[2][3], drawn[6][3], bounce[3] = { 0.0f, 0.0f, 0.0f }, ground_d[3];
	char const *source = NULL;
	boolean order_3 = TRUE, object_form = FALSE;
	long i, nearest[2] = { NONE, NONE };
	float nearest_distance[2] = { 1e30f, 1e30f }, scenery_nearest = 1e30f, menu_gain = 1.0f;
	int k, s;

	dominant_forget(object_index);
	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_OBJECT_LIGHT");

		on = !(setting && !atoi(setting));
		log_on = getenv("HALO_H3_OBJECT_LIGHT_LOG") != NULL;
		gain = env_value("HALO_H3_OBJECT_LIGHT_GAIN", 1.0f);
		test_on = getenv("HALO_H3_OBJECT_LIGHT_TEST") != NULL;
		test = env_value("HALO_H3_OBJECT_LIGHT_TEST", 1.0f);
	}
	/* (the main menu's scene: an object in one of its lobbies' lights - h3_menu.c reads the
	scenario's light placements - is lit by that light too; the level has no probes) */
	if (on && !test_on)
	{
		boolean h3_menu_object_light(real_point3d const *position, real_vector3d *direction, float *light, float *ambient);
		boolean h3_menu_scene(void);
		short h3_menu_character_light_at(float x, float y, float z, float travel[3]);
		real_vector3d direction;
		float light, ambient;

		object = object_get(object_index);
		/* (with the characters lit per pixel - h3_menu_characters.c, the default - this
		lights only what the pass does not draw: the plasma rifles and pistol they hold; the
		light's way is its placement's up axis now, h3_level.c) */
		/* (a lobby's characters and what they hold - lit by their lobby's light as the
		scenario places it, by its direction alone (h3_menu_characters.c keeps the placements; the
		campaign's cone as read does not reach its Chief, its direction is a key light on him
		from the camera's side; the custom games' comes from behind its Spartans, a rim): the
		first distant light the lobby's (HALO_H3_MENU_KEY, 0.5 - the custom games' rim
		HALO_H3_MENU_KEY_RIM, 0.9), the second the storm sky's from overhead (HALO_H3_MENU_SKY_LIGHT,
		0.85), the ambient HALO_H3_MENU_FILL (0.2) - STAND-INS for the lights' strengths in Halo
		3's units and for its light probes, fitted to the 360's custom games lobby capture; the
		armour's highlights are its reflection cube's (h3_level.c). HALO_H3_MENU_LIGHTS=0 or 2:
		as before) */
		if (h3_menu_scene() && !(getenv("HALO_H3_MENU_LIGHTS") && atoi(getenv("HALO_H3_MENU_LIGHTS")) != 1))
		{
			static float key = -1.0f, key_rim, sky, fill, sign;
			float travel[3];
			short set = h3_menu_character_light_at(object->object.bounding_sphere_center.x, object->object.bounding_sphere_center.y,
				object->object.bounding_sphere_center.z, travel);

			if (key < 0.0f)
			{
				key = env_value("HALO_H3_MENU_KEY", 0.5f);
				key_rim = env_value("HALO_H3_MENU_KEY_RIM", 0.9f);
				sky = env_value("HALO_H3_MENU_SKY_LIGHT", 0.85f);
				fill = env_value("HALO_H3_MENU_FILL", 0.2f);
				sign = env_value("HALO_H3_MENU_LIGHT_SIGN", 1.0f);
			}
			if (set)
			{
				float strength = set == 1 ? key_rim : key;
				/* (the custom games lobby's banner - the flag's cloth, both faces - hangs between the light and the
				camera: lit from behind it was a dark sheet where Xenia shows it pale, its light through the cloth. Its face
				toward the camera is lit as the one toward the light. HALO_H3_MENU_FLAG_BACKLIT=0: as before) */
				float way = sign;
				boolean h3_menu_flag_at(real_point3d const *position);

				if (h3_menu_flag_at(&object->object.position) && env_value("HALO_H3_MENU_FLAG_BACKLIT", 1.0f) != 0.0f)
					way = -sign;

				lighting->ambient_color.red = lighting->ambient_color.green = lighting->ambient_color.blue = fill;
				lighting->distant_light_count = 2;
				lighting->distant_lights[0].direction.i = way * travel[0];
				lighting->distant_lights[0].direction.j = way * travel[1];
				lighting->distant_lights[0].direction.k = way * travel[2];
				lighting->distant_lights[1].direction.i = lighting->distant_lights[1].direction.j = 0.0f;
				lighting->distant_lights[1].direction.k = -sign;
				for (k = 0; k < 3; k++)
				{
					lighting->distant_lights[0].color.n[k] = strength;
					lighting->distant_lights[1].color.n[k] = sky;
				}
				lighting->point_light_count = 0;
				lighting->reflection_tint_color.alpha = lighting->reflection_tint_color.red = lighting->reflection_tint_color.green =
					lighting->reflection_tint_color.blue = 1.0f;
				if (log_on)
					platform_log("h3 object light: %s at %.2f %.2f %.2f: lobby light set %d, travelling %.2f %.2f %.2f",
						tag_get_name(object->definition_index), object->object.position.x, object->object.position.y, object->object.position.z,
						(int)set, travel[0], travel[1], travel[2]);
				return TRUE;
			}
		}
		if (h3_menu_object_light(&object->object.bounding_sphere_center, &direction, &light, &ambient))
		{
			/* (over the light this engine gave it - the ground's under it. The lobby's light
			itself - the custom games' shines from behind its Spartans towards the camera, their
			rim on the 360 - is given as the second distant light only with HALO_H3_MENU_LIGHTS=2:
			tried, it made them darker here (it takes the place of a light the engine had found,
			and the posed meshes keep their rest normals). By default an object in a lobby's light
			gets a fill instead: its ambient no less than HALO_H3_MENU_LIGHT_AMBIENT - a STAND-IN
			for the light Halo 3 gives them, fitted to the reference lobby's Spartans, which
			stood near black against the storm) */
			for (k = 0; k < 3; k++)
				if (lighting->ambient_color.n[k] < ambient)
					lighting->ambient_color.n[k] = ambient;
			if (getenv("HALO_H3_MENU_LIGHTS") && atoi(getenv("HALO_H3_MENU_LIGHTS")) == 2)
			{
				if (lighting->distant_light_count < 1)
				{
					lighting->distant_lights[0].color.red = lighting->distant_lights[0].color.green = lighting->distant_lights[0].color.blue = 0.0f;
					lighting->distant_lights[0].direction = direction;
				}
				lighting->distant_light_count = 2;
				for (k = 0; k < 3; k++)
					lighting->distant_lights[1].color.n[k] = PIN(light, 0.0f, 1.0f);
				lighting->distant_lights[1].direction = direction;
			}
			if (log_on)
				platform_log("h3 object light: %s at %.2f %.2f %.2f: a lobby's light %.2f from %.2f %.2f %.2f, ambient %.2f",
					tag_get_name(object->definition_index), object->object.position.x, object->object.position.y, object->object.position.z,
					light, direction.i, direction.j, direction.k, ambient);
			return TRUE;
		}
	}
	if (!on || !globals.ready)
		return FALSE;
	object = object_get(object_index);
	if (test_on)
	{
		lighting->ambient_color.red = lighting->ambient_color.green = lighting->ambient_color.blue = test;
		lighting->distant_light_count = 2;
		for (k = 0; k < 3; k++)
			lighting->distant_lights[0].color.n[k] = lighting->distant_lights[1].color.n[k] = 0.0f;
		return TRUE;
	}
	/* a placed scenery's own probe (and an instance placed as an object of another type - the level's makes
	place some as machines, The Storm's cage crates among them - its own instance probe: h3_level.c gives every one
	placed as an object its light, per vertex or by its own lightmap coordinates; HALO_H3_INSTANCE_OWN_PROBE=0 or
	HALO_H3_OBJ_MATERIALS=0: scenery only, as before) */
	/* (the level places its instances as scenery and machines only - the other types no longer
	search the instance probes, a cost of objects x probes on every light call) */
	if (object->object.type == _object_type_scenery || (object->object.type == _object_type_machine &&
		h3_obj8_on("HALO_H3_INSTANCE_OWN_PROBE")))
	{
		boolean scenery_type = object->object.type == _object_type_scenery;

		for (i = 0; i < globals.count; i++)
		{
			struct probe const *p = &globals.probes[i];
			float dx, dy, dz;

			if ((p->kind != _h3_object_light_probe_scenery || !scenery_type) && p->kind != _h3_object_light_probe_instance)
				continue;
			dx = p->position[0] - object->object.position.x;
			dy = p->position[1] - object->object.position.y;
			dz = p->position[2] - object->object.position.z;
			if (dx * dx + dy * dy + dz * dz < scenery_nearest)
				scenery_nearest = dx * dx + dy * dy + dz * dz;
			if (dx * dx + dy * dy + dz * dz < 0.05f * 0.05f)
			{
				blended = *p;
				source = "scenery probe";
				if (p->kind == _h3_object_light_probe_instance)
				{
					memcpy(sh, p->terms, sizeof(sh));
					memcpy(intensity, p->intensity, sizeof(intensity));
					order_3 = FALSE;
					source = "its per-vertex lighting";
				}
				break;
			}
		}
	}
	/* the lightprobe texture under it */
	if (!source && sampled && lightmap_bitmap == globals.atlas && lightprobe_is_this_structure() &&
		h3_level_lightprobe_at(u, v, sh, intensity) && sh[0][0] + sh[0][1] + sh[0][2] > 1e-5f)
	{
		order_3 = FALSE;
		source = "lightprobe under it";
		object_form = ground_light(sh, intensity, ground, ground_d, bounce);
	}
	/* the air probes nearest it */
	if (!source)
	{
		for (i = 0; i < globals.count; i++)
		{
			struct probe const *p = &globals.probes[i];
			float dx, dy, dz, distance;

			if (p->kind != _h3_object_light_probe_air)
				continue;
			dx = p->position[0] - object->object.bounding_sphere_center.x;
			dy = p->position[1] - object->object.bounding_sphere_center.y;
			dz = p->position[2] - object->object.bounding_sphere_center.z;
			distance = sqrtf(dx * dx + dy * dy + dz * dz);
			if (distance < nearest_distance[0])
			{
				nearest[1] = nearest[0];
				nearest_distance[1] = nearest_distance[0];
				nearest[0] = i;
				nearest_distance[0] = distance;
			}
			else if (distance < nearest_distance[1])
			{
				nearest[1] = i;
				nearest_distance[1] = distance;
			}
		}
		if (nearest[0] != NONE)
		{
			blended = globals.probes[nearest[0]];
			if (nearest[1] != NONE && nearest_distance[0] + nearest_distance[1] > 1e-4f)
			{
				struct probe const *other = &globals.probes[nearest[1]];
				float w = nearest_distance[0] / (nearest_distance[0] + nearest_distance[1]);
				int c;

				for (c = 0; c < 9; c++)
					for (k = 0; k < 3; k++)
						blended.terms[c][k] += (other->terms[c][k] - blended.terms[c][k]) * w;
			}
			source = "air probes";
		}
	}
	/* (the main menu's objects - the wreck, the tether's debris, the rocks, the spire: its level has
	no probes and its objects found no lightprobe under them (most stand outside the level's leaves), so each
	fell to this engine's own light for an object with none - bright all round: a pale wreck against the storm
	where the 360 shows it the darkest thing in the picture, and rocks glowing on the ground. The menu's fake
	lightmap is ONE light for the whole level: an object with no other source takes it, at its own normals -
	lit from the low light's side, dark behind. HALO_H3_MENU_OBJECT_PROBE=0: as before) */
	if (!source)
	{
		boolean h3_menu_scene(void);
		static int menu_probe = -1;

		if (menu_probe < 0)
			menu_probe = !(getenv("HALO_H3_MENU_OBJECT_PROBE") && !atoi(getenv("HALO_H3_MENU_OBJECT_PROBE")));
		if (menu_probe && h3_menu_scene() && h3_level_lightprobe_at(0.5f, 0.5f, sh, intensity) && sh[0][0] + sh[0][1] + sh[0][2] > 1e-5f)
		{
			order_3 = FALSE;
			source = "the menu's fake lightmap";
			/* (a STAND-IN: drawn at half - a quarter of the light. Under ONE known light (HALO_H3_OBJECT_LIGHT_TEST)
			the menu's wreck (albedo 0.14) is drawn 9 times the road beside it (albedo about 0.07 with its detail):
			4.5 times more than their albedos say - why this level's objects come out so against its fake lightmap's
			ground is not found (the levels with real lightmaps were measured right). The 360's captures all show
			the wreck darker than the ground. HALO_H3_MENU_OBJECT_GAIN: the drawn light's scale, 1 none) */
			/* (default 1 - the stand-in is gone. What it was fitted against was not an object: the tether's wreck
			is level geometry in instances, each piece one colour of the fake lightmap - level ground's - whichever
			way it faced, and this gain never reached it. The wreck's albedo is 0.42 against the terrain's 0.20
			(their maps are linear, curve 3), so lit as flat ground it stood twice the ground; it is lit by its
			normals now (h3_level.c, menu_normal_light) and the objects here keep the light as it is) */
			menu_gain = env_value("HALO_H3_MENU_OBJECT_GAIN", 1.0f);
		}
	}
	if (!source)
	{
		char const *log_level = log_on ? getenv("HALO_H3_OBJECT_LIGHT_LOG") : NULL;

		if (log_level && atoi(log_level) >= 2)
			platform_log("h3 object light: %s at %.2f %.2f %.2f: no source (sampled %d, bitmap %d, atlas %d, uv %.3f %.3f, %ld probes); engine's ambient %.3f %.3f %.3f, lights %.3f %.3f %.3f | %.3f %.3f %.3f",
				tag_get_name(object->definition_index), object->object.position.x, object->object.position.y, object->object.position.z,
				(int)sampled, (int)lightmap_bitmap, (int)globals.atlas, u, v, globals.count, lighting->ambient_color.red,
				lighting->ambient_color.green, lighting->ambient_color.blue, lighting->distant_lights[0].color.red,
				lighting->distant_lights[0].color.green, lighting->distant_lights[0].color.blue, lighting->distant_lights[1].color.red,
				lighting->distant_lights[1].color.green, lighting->distant_lights[1].color.blue);
		return FALSE;
	}
	/* the directions fitted: the dominant light's, behind it, four square to it */
	if (order_3)
	{
		dominant_direction(blended.terms, d);
	}
	else if (object_form)
		memcpy(d, ground_d, sizeof(d));
	else
		dominant_direction(sh, d);
	fit_sides(d, side);
	for (s = 0; s < 6; s++)
	{
		float n[3], light[3];

		fit_direction(d, side, s, n);
		if (order_3)
			order_3_light(blended.terms, n, light);
		else if (object_form)
			object_probe_light(sh, d, intensity, bounce, n, light);
		else
			order_2_dominant_light(sh, d, intensity, n, light);
		for (k = 0; k < 3; k++)
			drawn[s][k] = light[k] > 0.0f ? sqrtf(light[k] * globals.exposure) * gain * menu_gain : 0.0f;
	}
	/* (the dominant light kept for the per-pixel program's analytic specular - the probe's own intensity: the scenery and air
	probes' as baked, the lightprobe's and the per-vertex mean's as read) */
	dominant_keep(object_index, d, order_3 ? blended.intensity : intensity, globals.exposure * gain * gain * menu_gain * menu_gain,
		order_3 ? NULL : (float const (*)[3])sh, object_form ? bounce : NULL);
	/* (not capped at 1 - the model draws take a quarter of these and give the
	colour back times 4 into the float frame, h3_model_scale_begin; HALO_H3_OBJECT_UNCAPPED=0: capped, as before) */
	fit_lights(drawn, d, model_scale_on() ? 4.0f : 1.0f, lighting);
	if (log_on)
	{
		platform_log("h3 object light: %s at %.2f %.2f %.2f: %s, dominant %.2f %.2f %.2f; drawn toward it %.3f %.3f %.3f, behind %.3f %.3f %.3f, square %.3f %.3f %.3f; ambient %.3f %.3f %.3f, lights %.3f %.3f %.3f | %.3f %.3f %.3f (exposure %.2f; nearest scenery probe %.2f)",
			tag_get_name(object->definition_index), object->object.position.x, object->object.position.y, object->object.position.z,
			source, d[0], d[1], d[2], drawn[0][0], drawn[0][1], drawn[0][2], drawn[1][0], drawn[1][1], drawn[1][2],
			drawn[2][0], drawn[2][1], drawn[2][2], lighting->ambient_color.red, lighting->ambient_color.green,
			lighting->ambient_color.blue, lighting->distant_lights[0].color.red, lighting->distant_lights[0].color.green,
			lighting->distant_lights[0].color.blue, lighting->distant_lights[1].color.red, lighting->distant_lights[1].color.green,
			lighting->distant_lights[1].color.blue, globals.exposure, scenery_nearest < 1e29f ? sqrtf(scenery_nearest) : -1.0f);
		/* (the probe as read - L00 and the dominant light's intensity - to set beside the 360's object constants) */
		if (!order_3)
			platform_log("h3 object light: %s raw: L00 %.4f %.4f %.4f, dominant intensity %.4f %.4f %.4f, direction %.3f %.3f %.3f; linear y %.4f %.4f %.4f z %.4f %.4f %.4f x %.4f %.4f %.4f; ground %.3f %.3f %.3f, its light from below %.4f %.4f %.4f%s; at %.3f %.3f%s",
				tag_get_name(object->definition_index), sh[0][0], sh[0][1], sh[0][2], intensity[0], intensity[1], intensity[2], d[0], d[1], d[2],
				sh[1][0], sh[1][1], sh[1][2], sh[2][0], sh[2][1], sh[2][2], sh[3][0], sh[3][1], sh[3][2],
				ground ? ground[0] : 0.0f, ground ? ground[1] : 0.0f, ground ? ground[2] : 0.0f, bounce[0], bounce[1], bounce[2],
				object_form ? "" : " (none)", u, v, h3_first_person_light_pass ? ", first person" : "");
	}
	return TRUE;
}

#else

void h3_object_light_begin(void)
{
}

void h3_object_light_probe_add(int kind, float const position[3], float const direction[3], float const intensity[3],
	float const terms[9][3])
{
	(void)kind; (void)position; (void)direction; (void)intensity; (void)terms;
}

void h3_object_light_end(float exposure, short lightprobe_atlas)
{
	(void)exposure; (void)lightprobe_atlas;
}

void h3_object_light_structure_loaded(void)
{
}

struct render_lighting *h3_first_person_lighting(long unit_index, struct render_lighting *cached) { (void)unit_index; return cached; }

/* (the Vita) an instance placed as an object - a definition placed twice or more, made a model (h3_level.c) - lit by its
own per-vertex lighting's mean, as the desktop lights it (the made level keeps each one's place and mean, the bind
carries them: h3_level_instance_light_at), fitted to the ambient and two distant lights as above and stopped at 1 (no
overbright model pass here). Everything else keeps the Vita's own light (the lightmap under it): the desktop's scenery
and air probes and its lightprobe texture are not made for the Vita. HALO_H3_VITA_INSTANCE_LIGHT=0 or
HALO_H3_OBJECT_LIGHT=0: none, as before; HALO_H3_OBJECT_LIGHT_LOG=1: each one logged */
boolean h3_object_light(long object_index, struct render_lighting *lighting, boolean sampled, short lightmap_bitmap,
	float u, float v, float const ground[3])
{
	static int on = -1, log_on, machines;
	static float gain;
	struct object_datum *object;
	float sh[4][3], intensity[3], exposure, d[3], side[2][3], drawn[6][3];
	int k, s;

	(void)sampled; (void)lightmap_bitmap; (void)u; (void)v; (void)ground;
	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_OBJECT_LIGHT"), *vita = getenv("HALO_H3_VITA_INSTANCE_LIGHT");
		char const *own = getenv("HALO_H3_INSTANCE_OWN_PROBE");

		on = !(setting && !atoi(setting)) && !(vita && *vita && !atoi(vita));
		log_on = getenv("HALO_H3_OBJECT_LIGHT_LOG") != NULL;
		gain = env_value("HALO_H3_OBJECT_LIGHT_GAIN", 1.0f);
		machines = !(own && *own && !atoi(own));
	}
	if (!on || !(object = object_try_and_get(object_index)))
		return FALSE;
	/* (the level places its instances as scenery and machines only) */
	if (object->object.type != _object_type_scenery && !(machines && object->object.type == _object_type_machine))
		return FALSE;
	if (!h3_level_instance_light_at(object->object.position.n, sh, intensity, &exposure))
		return FALSE;
	dominant_direction(sh, d);
	fit_sides(d, side);
	for (s = 0; s < 6; s++)
	{
		float n[3], light[3];

		fit_direction(d, side, s, n);
		order_2_dominant_light(sh, d, intensity, n, light);
		for (k = 0; k < 3; k++)
			drawn[s][k] = light[k] > 0.0f ? sqrtf(light[k] * exposure) * gain : 0.0f;
	}
	fit_lights(drawn, d, 1.0f, lighting);
	if (log_on)
		platform_log("h3 object light: object %08lx at %.2f %.2f %.2f: its per-vertex lighting, dominant %.2f %.2f %.2f; ambient %.3f %.3f %.3f, lights %.3f %.3f %.3f | %.3f %.3f %.3f (exposure %.2f)",
			(unsigned long)object_index, object->object.position.x, object->object.position.y, object->object.position.z, d[0], d[1], d[2],
			lighting->ambient_color.red, lighting->ambient_color.green, lighting->ambient_color.blue,
			lighting->distant_lights[0].color.red, lighting->distant_lights[0].color.green, lighting->distant_lights[0].color.blue,
			lighting->distant_lights[1].color.red, lighting->distant_lights[1].color.green, lighting->distant_lights[1].color.blue, exposure);
	return TRUE;
}
void h3_model_scale_begin(int sky, int effect_type, int first_person, long unique_identifier) { (void)sky; (void)effect_type; (void)first_person; (void)unique_identifier; }
void h3_model_scale_end(void) { }
int h3_model_obj8_is_active(void) { return 0; }
int h3_model_first_person(void) { return 0; }
int h3_obj8_dominant(float direction[3], float intensity[3]) { (void)direction; (void)intensity; return 0; }
int h3_obj8_probe(float sh[4][3], float direction[3], float intensity[3]) { (void)sh; (void)direction; (void)intensity; return 0; }
int h3_obj8_probe_bounce(float bounce[3]) { (void)bounce; return 0; }
float h3_obj8_light_scale(void) { return 1.0f; }
void h3_obj8_point_lights(void const *constants) { (void)constants; }
void h3_obj8_point_lights_get(float out[2][12]) { memset(out, 0, sizeof(float[2][12])); }
int h3_obj8_colour_mode(void const *colours) { (void)colours; return 0; }
int h3_obj8_player_colours(float out[4][3]) { (void)out; return 0; }
void const *h3_obj8_draw_colours(long object_index, int first_person, void const *colors) { (void)object_index; (void)first_person; return colors; }
void h3_obj8_dummy_colours_set(float const colours[2][3], int known) { (void)colours; (void)known; }
int h3_obj8_model_centre(float out[3]) { (void)out; return 0; }
long h3_obj8_model_definition(void) { return -1; }
long h3_obj8_model_object(void) { return -1; }
int h3_obj8_on(char const *name) { (void)name; return 0; }
void h3_obj8_view(void const *camera, void const *frustum, float rays[3][3], float origin[3]) { (void)camera; (void)frustum; memset(rays, 0, sizeof(float[3][3])); memset(origin, 0, sizeof(float[3])); }
void h3_obj8_lighting(void const *lighting, float out[5][3]) { (void)lighting; memset(out, 0, sizeof(float[5][3])); }
int h3_model_scale_is_active(void) { return 0; }
float h3_model_scale_light(void) { return 1.0f; }
void h3_model_scale_draw(int on) { (void)on; }

#endif
