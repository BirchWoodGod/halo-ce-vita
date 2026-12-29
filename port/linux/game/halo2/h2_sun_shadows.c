/*
H2_SUN_SHADOWS.C

display.lighting "max" on a Halo 2 level: the sun's shadow map, its
cascades fitted each frame (h2_sun_shadows.h).
*/

#include "cseries/cseries.h"
#include "math/real_math.h"
#include "render/render.h"
#include "render/render_cameras.h"
#include "objects/objects.h"
#include "networking/network_game_globals.h"
#include "h2_shadows.h"
#include "h2_sun_shadows.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *config_string(const char *name);
double config_real(const char *name);
short main_get_window_count(void);
unsigned char halo3_mode_active(void);
extern int halo_custom_fragment_bgfx;

/* (the device's: h2_sun_shadows_bgfx.inl) the frame's cascades set up, and
whether a draw casts into them; NULL where the device draws none */
int (*halo_sun_shadow_frame)(const float *rows, int cascades, int size, const float *uniforms);
int halo_sun_shadow_casting;
/* (the device's, set while the frame it set up is drawn) */
int halo_sun_shadow_drawn;

#define H2_SUN_SHADOWS_CASCADES 2

static struct
{
	boolean on;                 /* this frame's map is drawn */
	float rows[H2_SUN_SHADOWS_CASCADES][4][4];
	float texel[H2_SUN_SHADOWS_CASCADES];
	real_vector3d sun;          /* toward the sun */
	real_point3d camera;
	float reach;                /* the second cascade's, for the projected shadows' handoff */
} h2_sun_shadows_globals;

static struct
{
	boolean read;
	int size;
	float near_reach, far_reach, back, strength, bias;
} h2_sun_shadows_tuning;

static float h2_sun_shadows_number(char const *name, float fallback, float low, float high)
{
	char const *value = getenv(name);
	double number;

	if (!value || !*value)
		return fallback;
	number = atof(value);
	return number < low ? low : number > high ? high : (float)number;
}

static void h2_sun_shadows_tune(void)
{
	if (h2_sun_shadows_tuning.read)
		return;
	h2_sun_shadows_tuning.read = TRUE;
	h2_sun_shadows_tuning.size = (int)h2_sun_shadows_number("HALO_H2_MAX_SUN_SHADOWS_SIZE", 2048.0f, 512.0f, 8192.0f);
	h2_sun_shadows_tuning.near_reach = h2_sun_shadows_number("HALO_H2_MAX_SUN_SHADOWS_NEAR", 12.0f, 2.0f, 200.0f);
	h2_sun_shadows_tuning.far_reach = h2_sun_shadows_number("HALO_H2_MAX_SUN_SHADOWS_FAR", 56.0f, 4.0f, 600.0f);
	if (h2_sun_shadows_tuning.far_reach < h2_sun_shadows_tuning.near_reach * 1.5f)
		h2_sun_shadows_tuning.far_reach = h2_sun_shadows_tuning.near_reach * 1.5f;
	h2_sun_shadows_tuning.back = h2_sun_shadows_number("HALO_H2_MAX_SUN_SHADOWS_BACK", 80.0f, 0.0f, 1000.0f);
	h2_sun_shadows_tuning.strength = h2_sun_shadows_number("HALO_H2_MAX_SUN_SHADOWS_STRENGTH", 0.6f, 0.0f, 1.0f);
	h2_sun_shadows_tuning.bias = h2_sun_shadows_number("HALO_H2_MAX_SUN_SHADOWS_BIAS", 1.0f, 0.0f, 20.0f);
}

/* whether they are asked for: display.lighting "max", or
HALO_H2_MAX_SUN_SHADOWS (0 none, 1 these whatever it is) */
static boolean h2_sun_shadows_wanted(void)
{
	extern volatile unsigned long halo_settings_generation;
	static unsigned long settings_seen;
	static int setting = -1;

	if (setting < 0 || settings_seen != halo_settings_generation)
	{
		char const *value = getenv("HALO_H2_MAX_SUN_SHADOWS");
		char const *lighting;

		settings_seen = halo_settings_generation;
		if (value && *value)
			setting = atoi(value) != 0;
		else
			setting = (lighting = config_string("display.lighting")) != NULL && !strcmp(lighting, "max");
	}
	return setting != 0;
}

static void h2_sun_shadows_uniforms(float uniforms[H2_SUN_SHADOWS_UNIFORMS][4]);

static float h2_sun_shadows_dot(real_vector3d const *a, float x, float y, float z)
{
	return a->i * x + a->j * y + a->k * z;
}

/* a cascade around the view from near to far: a sphere holding that slice
of the view, its center moved by whole texels across the light so its
edges stay put as the view moves and turns */
static void h2_sun_shadows_fit(
	struct render_camera const *camera,
	float tan_diagonal,
	float slice_near,
	float slice_far,
	real_vector3d const *u,
	real_vector3d const *v,
	real_vector3d const *d,
	int size,
	float back,
	float rows[4][4],
	float *texel)
{
	float t = 0.5f * (slice_near + slice_far) * (1.0f + tan_diagonal * tan_diagonal);
	float radius, center[3], cu, cv, cd, depth;

	if (t > slice_far)
		t = slice_far;
	radius = sqrtf((slice_far - t) * (slice_far - t) + slice_far * tan_diagonal * slice_far * tan_diagonal);
	/* (a little room for the filter at the edge) */
	radius *= 1.04f;
	center[0] = camera->position.x + camera->forward.i * t;
	center[1] = camera->position.y + camera->forward.j * t;
	center[2] = camera->position.z + camera->forward.k * t;
	*texel = 2.0f * radius / (float)size;
	cu = h2_sun_shadows_dot(u, center[0], center[1], center[2]);
	cv = h2_sun_shadows_dot(v, center[0], center[1], center[2]);
	cd = h2_sun_shadows_dot(d, center[0], center[1], center[2]);
	cu = floorf(cu / *texel) * *texel;
	cv = floorf(cv / *texel) * *texel;
	depth = 2.0f * radius + back;
	rows[0][0] = u->i / radius; rows[0][1] = u->j / radius; rows[0][2] = u->k / radius; rows[0][3] = -cu / radius;
	rows[1][0] = v->i / radius; rows[1][1] = v->j / radius; rows[1][2] = v->k / radius; rows[1][3] = -cv / radius;
	rows[2][0] = d->i / depth; rows[2][1] = d->j / depth; rows[2][2] = d->k / depth;
	rows[2][3] = -(cd - radius - back) / depth;
	rows[3][0] = rows[3][1] = rows[3][2] = 0.0f; rows[3][3] = 1.0f;
}

void h2_sun_shadows_begin(
	struct render_camera const *camera,
	int primary)
{
	real_vector3d toward, u, v, d;
	float tan_vertical, tan_horizontal, tan_diagonal, aspect;
	short width, height;

	/* (a mirror's view keeps the frame's map; it casts nothing into it) */
	if (!primary)
		return;
	h2_sun_shadows_globals.on = FALSE;
	if (!halo_sun_shadow_frame || !halo_custom_fragment_bgfx || !camera || camera->mirrored || main_get_window_count() > 1 || !h2_shadows_level() ||
		halo3_mode_active() || h2_shadows_active() == _h2_shadows_off || h2_shadows_active() == _h2_shadows_stencil ||
		!h2_sun_shadows_wanted() ||
		!h2_shadows_level_sun(&toward) || toward.k < 0.05f)
	{
		return;
	}
	h2_sun_shadows_tune();
	width = camera->viewport_bounds.x1 - camera->viewport_bounds.x0;
	height = camera->viewport_bounds.y1 - camera->viewport_bounds.y0;
	aspect = width > 0 && height > 0 ? (float)width / (float)height : 16.0f / 9.0f;
	tan_vertical = tanf(0.5f * (camera->vertical_field_of_view > 0.1f ? camera->vertical_field_of_view : 1.2f));
	tan_horizontal = tan_vertical * aspect;
	tan_diagonal = sqrtf(tan_vertical * tan_vertical + tan_horizontal * tan_horizontal);
	/* (the light's frame: d the way its light goes, u and v across it) */
	d.i = -toward.i; d.j = -toward.j; d.k = -toward.k;
	if (fabsf(d.k) < 0.99f)
	{
		u.i = d.j; u.j = -d.i; u.k = 0.0f;
	}
	else
	{
		u.i = 0.0f; u.j = d.k; u.k = -d.j;
	}
	{
		float length = sqrtf(u.i * u.i + u.j * u.j + u.k * u.k);

		u.i /= length; u.j /= length; u.k /= length;
	}
	v.i = u.j * d.k - u.k * d.j;
	v.j = u.k * d.i - u.i * d.k;
	v.k = u.i * d.j - u.j * d.i;
	h2_sun_shadows_fit(camera, tan_diagonal, 0.0f, h2_sun_shadows_tuning.near_reach, &u, &v, &d,
		h2_sun_shadows_tuning.size, h2_sun_shadows_tuning.back, h2_sun_shadows_globals.rows[0], &h2_sun_shadows_globals.texel[0]);
	h2_sun_shadows_fit(camera, tan_diagonal, h2_sun_shadows_tuning.near_reach * 0.8f, h2_sun_shadows_tuning.far_reach, &u, &v, &d,
		h2_sun_shadows_tuning.size, h2_sun_shadows_tuning.back, h2_sun_shadows_globals.rows[1], &h2_sun_shadows_globals.texel[1]);
	h2_sun_shadows_globals.sun = toward;
	h2_sun_shadows_globals.camera = camera->position;
	{
		float uniforms[H2_SUN_SHADOWS_UNIFORMS][4];

		h2_sun_shadows_uniforms(uniforms);
		if (!halo_sun_shadow_frame(&h2_sun_shadows_globals.rows[0][0][0], H2_SUN_SHADOWS_CASCADES, h2_sun_shadows_tuning.size,
			&uniforms[0][0]))
		{
			return;
		}
	}
	h2_sun_shadows_globals.reach = h2_sun_shadows_tuning.far_reach;
	h2_sun_shadows_globals.on = TRUE;
}

void h2_sun_shadows_cast(
	int kind)
{
	halo_sun_shadow_casting = h2_sun_shadows_globals.on && halo_sun_shadow_drawn ? kind : 0;
}

/* whether the level's sun is what lights the object: its own lighting's
shadow (the lightmap's incident direction under it, turned to fall away
from its light: h2_shadows_retail_direction, from Halo 2's
object_surface_lighting) falls within 60 degrees of the sun's across the
ground. Indoors, under a lamp, the two can be opposite: Lockout's sun is
found from its lightmap (its sky has none), and an object in a room lit
from the other side cast its shadow toward its lamp (#4350). Either
nearly straight down: lit from above, it agrees */
boolean h2_sun_shadows_in_sun(
	struct render_lighting const *lighting)
{
	real shadow_length, sun_length;

	if (!lighting)
		return TRUE;
	shadow_length = sqrtf(lighting->shadow_vector.i * lighting->shadow_vector.i +
		lighting->shadow_vector.j * lighting->shadow_vector.j);
	sun_length = sqrtf(h2_sun_shadows_globals.sun.i * h2_sun_shadows_globals.sun.i +
		h2_sun_shadows_globals.sun.j * h2_sun_shadows_globals.sun.j);
	if (shadow_length < 0.1f || sun_length < 0.1f)
		return TRUE;
	/* (the sun's shadow falls away from it: -sun) */
	return -(lighting->shadow_vector.i * h2_sun_shadows_globals.sun.i +
		lighting->shadow_vector.j * h2_sun_shadows_globals.sun.j) >= 0.5f * shadow_length * sun_length;
}

int h2_sun_shadows_object_begin(
	struct render_lighting const *lighting)
{
	int casting = halo_sun_shadow_casting;

	if (casting == _h2_sun_shadows_objects && !h2_sun_shadows_in_sun(lighting))
		halo_sun_shadow_casting = _h2_sun_shadows_none;
	return casting;
}

void h2_sun_shadows_object_end(
	int casting)
{
	halo_sun_shadow_casting = casting;
}

/* the shade's values (h2_sun_shadows_bgfx.inl's bg_sun_shade_fragment_source) */
static void h2_sun_shadows_uniforms(
	float uniforms[H2_SUN_SHADOWS_UNIFORMS][4])
{
	float strength = h2_sun_shadows_tuning.strength, unit_strength = strength;
	int k, row;

	/* (in a network game no object - a player, a vehicle, what they carry - is shaded below
	display.lighting_unit_floor, as the ray tracing's units are not: nobody hides in a shadow
	only some machines draw. The level's surfaces take the whole shadow, as the projected
	ones they replace did) */
	if (network_game_get_game() != NULL)
	{
		double floor_value = config_real("display.lighting_unit_floor");

		floor_value = floor_value < 0.5 ? 0.5 : floor_value > 1.0 ? 1.0 : floor_value;
		if (unit_strength > 1.0f - (float)floor_value)
			unit_strength = 1.0f - (float)floor_value;
	}
	for (k = 0; k < H2_SUN_SHADOWS_CASCADES; k++)
	{
		for (row = 0; row < 3; row++)
			memcpy(uniforms[k * 3 + row], h2_sun_shadows_globals.rows[k][row], sizeof(float) * 4);
	}
	/* (the texels scaled by the offsets' tuning: they are the offsets' unit) */
	uniforms[6][0] = strength;
	uniforms[6][1] = h2_sun_shadows_globals.texel[0] * h2_sun_shadows_tuning.bias;
	uniforms[6][2] = h2_sun_shadows_globals.texel[1] * h2_sun_shadows_tuning.bias;
	uniforms[6][3] = h2_sun_shadows_number("HALO_H2_MAX_SUN_SHADOWS_FLIP", -1.0f, -1.0f, 1.0f) < 0.0f ? -1.0f : 1.0f;
	uniforms[7][0] = h2_sun_shadows_globals.sun.i;
	uniforms[7][1] = h2_sun_shadows_globals.sun.j;
	uniforms[7][2] = h2_sun_shadows_globals.sun.k;
	uniforms[7][3] = unit_strength;
	uniforms[8][0] = h2_sun_shadows_globals.camera.x;
	uniforms[8][1] = h2_sun_shadows_globals.camera.y;
	uniforms[8][2] = h2_sun_shadows_globals.camera.z;
	uniforms[8][3] = h2_sun_shadows_number("HALO_H2_MAX_SUN_SHADOWS_DEBUG", 0.0f, 0.0f, 9.0f);
}

float h2_sun_shadows_projected_share(
	long object_index,
	struct render_lighting const *lighting)
{
	struct object_datum *object;
	real distance, start;

	if (!h2_sun_shadows_globals.on || !halo_sun_shadow_drawn || !h2_sun_shadows_in_sun(lighting))
		return 1.0f;
	object = object_get(object_index);
	distance = distance3d(&h2_sun_shadows_globals.camera, &object->object.bounding_sphere_center);
	start = h2_sun_shadows_globals.reach * 0.75f;
	if (distance <= start)
		return 0.0f;
	if (distance >= h2_sun_shadows_globals.reach)
		return 1.0f;
	return (distance - start) / (h2_sun_shadows_globals.reach - start);
}
