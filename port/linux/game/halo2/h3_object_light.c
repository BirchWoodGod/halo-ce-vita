/*
H3_OBJECT_LIGHT.C

A Halo 3 level's objects lit by Halo 3's own light probes.

Halo 3 lights an object with spherical harmonics (the kit's entry_points.fx
static_sh: the diffuse light ravi_order_3 of the object's coefficients at
each normal - spherical_harmonics.fx, read for its rule). Where the
coefficients come from:

- a placed scenery: its own probe, baked with the lightmap - the scenario
  lightmap's (sLdT) scenery probes, each named by its placement's object id
  (h3_level.c reads them and gives each its placement's position; the
  object here is found by that position);
- anything else: the level's lightprobe texture at the lightmapped surface
  under it (the coefficients the level's own surfaces are lit by, order 2
  with the dominant light - ravi_order_2_with_dominant_light), and, with no
  such surface under it, the scenario lightmap's air probes nearest it
  (the two nearest, by distance). Which of these Halo 3 picks for a moving
  object is its engine's, not in the kit's text: assumed.

This engine lights an object by an ambient color and two distant lights
that multiply its maps as they are on the screen, so the probe's light E(n)
is fitted in that space, as the level's lightmap texels are
(h3_level.c light_texel): D(n) = sqrt(E(n) x exposure), the first light
along the probe's dominant light, the second from behind it, the ambient
the light at the directions square to it. An object's light stops at 1
(the model path has no overbright pass): not worked around.

HALO_H3_OBJECT_LIGHT=0: the lighting as before (the lightmap texel under
the object through Halo 2's object terms). HALO_H3_OBJECT_LIGHT_LOG=1: each
object's probe and lights logged. HALO_H3_OBJECT_LIGHT_GAIN: times the
fitted lights (1). HALO_H3_OBJECT_LIGHT_TEST=v: every object's ambient v,
no lights (a test of the model path's scale).
*/

#include "cseries.h"
#include "h3_object_light.h"

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(HALO_GXM_NULL)

#include "math/real_math.h"
#include "objects/objects.h"
#include "units/units.h"
#include "render/render.h"
#include "render/render_cameras.h"
#include "render/render_cameras_internal.h"
#include "tag_files/tag_groups.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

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
	boolean ready;
} globals;

void h3_object_light_begin(void)
{
	globals.count = 0;
	globals.ready = FALSE;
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
	globals.ready = TRUE;
}

/* Halo 3's diffuse light at a normal from nine coefficients a channel
(ravi_order_3 over pack_constants_texture_array's packing) */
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

/* the level's surfaces' light at a normal: order 2 less the dominant light,
and the dominant light's lobe (ravi_order_2_with_dominant_light) */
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
(lightmap_sampling.fx) */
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

static float env_value(char const *name, float fallback)
{
	char const *value = getenv(name);

	return value && *value ? (float)atof(value) : fallback;
}

/* (first_person_weapons.c, animation round 3: fix1's black first-person
weapon at the spawns it missed) the first-person weapon and arms are lit by
the player's cached render light - a render state is refreshed only when
its object is drawn, and in first person the player's body is not: a player
who spawned and stood still kept the light of the frame his state was made
in (Construct, Last Resort: the weapon 82-86 % pure black at a spawn, 5-11 %
at the same spot once moved - runs lt9, lz, the 4bcd92c05 sweep). On a Halo 3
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
	0.35 (runs lhg-*). The first-person view keeps an ambient of at least
	HALO_H3_FIRST_PERSON_AMBIENT (0.35; 0 none) - a STAND-IN with no spec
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

/* (rfix7) HALO_H3_OBJ_MATERIALS (on): Halo 3's object and instance materials drawn per pixel and their light found
(h3_obj8.inc, h3_level.c); 0: all of it off, as rfix6. h3_obj8_on(name): that and the part's own switch name (on unless
0) */
int h3_obj8_on(char const *name)
{
	static int master = -1;
	char const *setting;

	if (master < 0)
		master = !(getenv("HALO_H3_OBJ_MATERIALS") && !atoi(getenv("HALO_H3_OBJ_MATERIALS")));
	if (!master)
		return 0;
	setting = name ? getenv(name) : NULL;
	return !(setting && *setting && !atoi(setting));
}

static int model_scale_active;

/* (rfix7, h3_obj8.inc) the view's rays at the screen's centre, right edge and top, from the camera, world space */
void h3_obj8_view(void const *camera, void const *frustum, float rays[3][3])
{
	real_point2d screen;
	real_point3d origin;
	real_vector3d centre, right, up;
	int k;

	screen.x = 0.0f, screen.y = 0.0f;
	render_camera_screen_to_world(camera, frustum, &screen, &origin, &centre);
	screen.x = 1.0f, screen.y = 0.0f;
	render_camera_screen_to_world(camera, frustum, &screen, &origin, &right);
	screen.x = 0.0f, screen.y = -1.0f;
	render_camera_screen_to_world(camera, frustum, &screen, &origin, &up);
	for (k = 0; k < 3; k++)
	{
		rays[0][k] = centre.n[k];
		rays[1][k] = right.n[k] - centre.n[k];
		rays[2][k] = up.n[k] - centre.n[k];
	}
}

/* (rfix7, h3_obj8.inc) a model draw's light: its ambient, its first distant light's travel and colour, its second's */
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

/* (rfix7) whether this model draw is one rfix6 lights uncapped (a Halo 3 level's, not the sky's, menu's or an effect's) */
int h3_model_scale_is_active(void)
{
	return model_scale_active;
}

/* (rfix6, RL-4) HALO_H3_OBJECT_UNCAPPED: an object's light past 1 (on) */
static int uncapped_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_OBJECT_UNCAPPED") && !atoi(getenv("HALO_H3_OBJECT_UNCAPPED")));
	return on;
}

/* (rfix6, RL-4) a model's draws: on a Halo 3 level whose frame pass draws (a float frame), not the sky's, not the main
menu's (its lights were fitted capped - a STAND-IN kept), without an effect - its lights, reflection and
self-illumination at a quarter (rasterizer_set_model_lighting, _rasterizer_model_draw) and the draw's colour times 4
(d3d8_gl.c): the light reaches 4 where the NV2A's vertex colours and combiners stop at 1 (model_scale_active above) */
extern int halo_h3_model_scale_draw;

/* whether this level's objects may take light past 1 now */
static int model_scale_on(void)
{
	int h3_frame_pass_drawing(void);
	boolean h3_menu_scene(void);

	return uncapped_on() && globals.ready && h3_frame_pass_drawing() && !h3_menu_scene();
}

void h3_model_scale_begin(int sky, int effect_type, int first_person)
{
	int halo2_mode_game(void);

	(void)first_person;
	model_scale_active = !sky && effect_type == 0 && halo2_mode_game() == 3 && model_scale_on();
	halo_h3_model_scale_draw = 0;
}

void h3_model_scale_end(void)
{
	model_scale_active = 0;
	halo_h3_model_scale_draw = 0;
}

float h3_model_scale_light(void)
{
	return model_scale_active ? 0.25f : 1.0f;
}

void h3_model_scale_draw(int on)
{
	halo_h3_model_scale_draw = model_scale_active && on;
}

boolean h3_object_light(long object_index, struct render_lighting *lighting, boolean sampled, short lightmap_bitmap,
	float u, float v)
{
	static int on = -1, log_on, test_on;
	static float gain, test;
	struct object_datum *object;
	struct probe blended;
	float sh[4][3], intensity[3], d[3], side[2][3], drawn[6][3];
	char const *source = NULL;
	boolean order_3 = TRUE;
	long i, nearest[2] = { NONE, NONE };
	float nearest_distance[2] = { 1e30f, 1e30f }, scenery_nearest = 1e30f, menu_gain = 1.0f;
	int k, s;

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
		/* (round 8: with the characters lit per pixel - h3_menu_characters.c, the default - this
		lights only what the pass does not draw: the plasma rifles and pistol they hold; the
		light's way is its placement's up axis now, h3_level.c) */
		/* (a lobby's characters and what they hold - round 7: lit by their lobby's light as the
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
				/* (round 23: the custom games lobby's banner - the flag's cloth, both faces - hangs between the light and the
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
	/* a placed scenery's own probe (rfix7: and an instance placed as an object of another type - the level's makes
	place some as machines, The Storm's cage crates among them - its own instance probe: h3_level.c gives every one
	placed as an object its light, per vertex or by its own lightmap coordinates; HALO_H3_INSTANCE_OWN_PROBE=0 or
	HALO_H3_OBJ_MATERIALS=0: scenery only, as rfix6) */
	if (object->object.type == _object_type_scenery || h3_obj8_on("HALO_H3_INSTANCE_OWN_PROBE"))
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
	if (!source && sampled && lightmap_bitmap == globals.atlas && h3_level_lightprobe_at(u, v, sh, intensity) &&
		sh[0][0] + sh[0][1] + sh[0][2] > 1e-5f)
	{
		order_3 = FALSE;
		source = "lightprobe under it";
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
	/* (round 11, the main menu's objects - the wreck, the tether's debris, the rocks, the spire: its level has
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
			/* (round 12: 1 - the stand-in is gone. What it was fitted against was not an object: the tether's wreck
			is level geometry in instances, each piece one colour of the fake lightmap - level ground's - whichever
			way it faced, and this gain never reached it. The wreck's albedo is 0.42 against the terrain's 0.20
			(their maps are linear, curve 3), so lit as flat ground it stood twice the ground; it is lit by its
			normals now (h3_level.c, menu_normal_light) and the objects here keep the light as it is) */
			menu_gain = env_value("HALO_H3_MENU_OBJECT_GAIN", 1.0f);
		}
	}
	if (!source)
	{
		if (log_on && getenv("HALO_H3_OBJECT_LIGHT_LOG") && atoi(getenv("HALO_H3_OBJECT_LIGHT_LOG")) >= 2)
			platform_log("h3 object light: %s at %.2f %.2f %.2f: no source (sampled %d, bitmap %d, atlas %d, uv %.3f %.3f, %ld probes); engine's ambient %.3f %.3f %.3f, lights %.3f %.3f %.3f | %.3f %.3f %.3f",
				tag_get_name(object->definition_index), object->object.position.x, object->object.position.y, object->object.position.z,
				(int)sampled, (int)lightmap_bitmap, (int)globals.atlas, u, v, globals.count, lighting->ambient_color.red,
				lighting->ambient_color.green, lighting->ambient_color.blue, lighting->distant_lights[0].color.red,
				lighting->distant_lights[0].color.green, lighting->distant_lights[0].color.blue, lighting->distant_lights[1].color.red,
				lighting->distant_lights[1].color.green, lighting->distant_lights[1].color.blue);
		return FALSE;
	}
	/* (rfix2) the first-person weapon's and arms' constant term: the original's probe L0 constant on the
	first-person assault rifle is 1.83x the L0 this probe gives at the same spot (render-frame.md RF-6,
	Valhalla's spawn by the river base: 0.251 0.270 0.342 against 0.137 0.146 0.190; the dominant light's
	direction and intensity the same). Where the factor comes from is not found (the Lbsp ranges, the decode
	and a dominant-light share were checked; The Ark's one pair is not a constant factor - possibly another
	sample place for a moving object). OFF by default (1): applied here it made the weapon BRIGHTER than the
	original's at that very spot (weapon block median +0.50 -> +0.92 stops over the referee's, near-black
	share 59 -> 39 % against its 69 %): the original's constant feeds its PRT shader, which multiplies it by
	each vertex's precomputed transfer (an occlusion share - 1 / 1.83 = 0.55 would square the two), a term
	this model path does not have. HALO_H3_FP_L0_SCALE=x: try a factor. The 0.35 ambient floor below stays
	(Guardian's spawn without it: the weapon block 79 % black against the original's 16 %) */
	if (h3_first_person_light_pass)
	{
		static float scale = -1.0f;


		if (scale < 0.0f)
			scale = env_value("HALO_H3_FP_L0_SCALE", 1.0f);
		for (k = 0; k < 3; k++)
		{
			sh[0][k] *= scale;
			blended.terms[0][k] *= scale;
		}
	}
	/* the directions fitted: the dominant light's, behind it, four square to it */
	if (order_3)
	{
		dominant_direction(blended.terms, d);
	}
	else
		dominant_direction(sh, d);
	{
		float axis[3] = { 0.0f, 0.0f, 1.0f }, length;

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
	for (s = 0; s < 6; s++)
	{
		float n[3], light[3];

		for (k = 0; k < 3; k++)
			n[k] = s == 0 ? d[k] : s == 1 ? -d[k] : s == 2 ? side[0][k] : s == 3 ? -side[0][k] : s == 4 ? side[1][k] : -side[1][k];
		if (order_3)
			order_3_light(blended.terms, n, light);
		else
			order_2_dominant_light(sh, d, intensity, n, light);
		for (k = 0; k < 3; k++)
			drawn[s][k] = light[k] > 0.0f ? sqrtf(light[k] * globals.exposure) * gain * menu_gain : 0.0f;
	}
	lighting->distant_light_count = 2;
	for (k = 0; k < 3; k++)
	{
		float square = 0.25f * (drawn[2][k] + drawn[3][k] + drawn[4][k] + drawn[5][k]);
		float ambient = drawn[1][k] < square ? 0.5f * (square + drawn[1][k]) : square;
		float front = drawn[0][k] - ambient, back = drawn[1][k] - ambient;

		/* (rfix6, render-lighting.md RL-4: not capped at 1 - the model draws take a quarter of these and give the
		colour back times 4 into the float frame, h3_model_scale_begin; HALO_H3_OBJECT_UNCAPPED=0: capped, as rfix5) */
		float most = model_scale_on() ? 4.0f : 1.0f;

		lighting->ambient_color.n[k] = PIN(ambient, 0.0f, most);
		lighting->distant_lights[0].color.n[k] = PIN(front, 0.0f, most);
		lighting->distant_lights[1].color.n[k] = PIN(back, 0.0f, most);
		/* (a distant light's direction is the way its light travels) */
		lighting->distant_lights[0].direction.n[k] = -d[k];
		lighting->distant_lights[1].direction.n[k] = d[k];
	}
	if (log_on)
	{
		platform_log("h3 object light: %s at %.2f %.2f %.2f: %s, dominant %.2f %.2f %.2f; drawn toward it %.3f %.3f %.3f, behind %.3f %.3f %.3f, square %.3f %.3f %.3f; ambient %.3f %.3f %.3f, lights %.3f %.3f %.3f | %.3f %.3f %.3f (exposure %.2f; nearest scenery probe %.2f)",
			tag_get_name(object->definition_index), object->object.position.x, object->object.position.y, object->object.position.z,
			source, d[0], d[1], d[2], drawn[0][0], drawn[0][1], drawn[0][2], drawn[1][0], drawn[1][1], drawn[1][2],
			drawn[2][0], drawn[2][1], drawn[2][2], lighting->ambient_color.red, lighting->ambient_color.green,
			lighting->ambient_color.blue, lighting->distant_lights[0].color.red, lighting->distant_lights[0].color.green,
			lighting->distant_lights[0].color.blue, lighting->distant_lights[1].color.red, lighting->distant_lights[1].color.green,
			lighting->distant_lights[1].color.blue, globals.exposure, scenery_nearest < 1e29f ? sqrtf(scenery_nearest) : -1.0f);
		/* (round 23: the probe as read - L00 and the dominant light's intensity - to set beside the 360's object constants) */
		if (!order_3)
			platform_log("h3 object light: %s raw: L00 %.4f %.4f %.4f, dominant intensity %.4f %.4f %.4f, direction %.3f %.3f %.3f",
				tag_get_name(object->definition_index), sh[0][0], sh[0][1], sh[0][2], intensity[0], intensity[1], intensity[2], d[0], d[1], d[2]);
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

struct render_lighting *h3_first_person_lighting(long unit_index, struct render_lighting *cached) { (void)unit_index; return cached; }
boolean h3_object_light(long object_index, struct render_lighting *lighting, boolean sampled, short lightmap_bitmap,
	float u, float v)
{
	(void)object_index; (void)lighting; (void)sampled; (void)lightmap_bitmap; (void)u; (void)v;
	return FALSE;
}
void h3_model_scale_begin(int sky, int effect_type, int first_person) { (void)sky; (void)effect_type; (void)first_person; }
void h3_model_scale_end(void) { }
int h3_obj8_on(char const *name) { (void)name; return 0; }
void h3_obj8_view(void const *camera, void const *frustum, float rays[3][3]) { (void)camera; (void)frustum; memset(rays, 0, sizeof(float[3][3])); }
void h3_obj8_lighting(void const *lighting, float out[5][3]) { (void)lighting; memset(out, 0, sizeof(float[5][3])); }
int h3_model_scale_is_active(void) { return 0; }
float h3_model_scale_light(void) { return 1.0f; }
void h3_model_scale_draw(int on) { (void)on; }

#endif
